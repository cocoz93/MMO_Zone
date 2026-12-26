'use strict';
// 공정 화면 도구 자체 시험 — 가짜 빌드 · 가짜 시험 결과로 화면 서버를 실제로 띄우고 주소로 눌러 본다. 승인되면 안 되는 것이 승인되지 않는지를 본다
//   쓰는 법: node Tools/Pipeline/selftest.js      일이십 초 · 진짜 서버와 DB 를 안 건드린다
//            --tools <폴더>   다른 판으로(그 안의 run-bot-tests.js 와 Pipeline/ 을 쓴다 — 고치기 전 판과 견줄 때)
//   종료 값 = 안 맞는 칸이 있으면 1
const fs = require('fs');
const os = require('os');
const path = require('path');
const { spawn, spawnSync } = require('child_process');

const args = process.argv.slice(2);
const REPO = path.resolve(__dirname, '..', '..');
const OLD = args.includes('--tools') ? path.resolve(args[args.indexOf('--tools') + 1]) : null;
const BOT_FROM = OLD || path.join(REPO, 'Tests', 'BotTest'), PIPE_FROM = OLD ? path.join(OLD, 'Pipeline') : __dirname;
const ROOT = fs.mkdtempSync(path.join(os.tmpdir(), 'pipeline-selftest-'));
const PORT = 18770, PLAN = path.join(ROOT, 'plan.json');
const REQ = JSON.parse(fs.readFileSync(path.join(REPO, 'Tests', 'BotTest', 'required-tests.json'), 'utf8'));
const LINES = JSON.parse(fs.readFileSync(path.join(PIPE_FROM, 'pipeline.json'), 'utf8')).lines;
const AI_CMD = JSON.parse(fs.readFileSync(path.join(PIPE_FROM, 'pipeline.json'), 'utf8')).aiCommand, MODEL = AI_CMD[AI_CMD.indexOf('--model') + 1];   // 공정에 적힌 모델
const put = (f, text) => { const p = path.join(ROOT, f); fs.mkdirSync(path.dirname(p), { recursive: true }); fs.writeFileSync(p, text); };
const copy = (from, to, names) => { for (const f of names) if (fs.existsSync(path.join(from, f))) put(path.join(to, f), fs.readFileSync(path.join(from, f))); };
let total = 0, bad = 0;
const check = (ok, text, note) => { total++; if (!ok) bad++; console.log((ok ? '[ok]   ' : '[FAIL] ') + text + (note ? ` (${note})` : '')); };

copy(BOT_FROM, 'Tests/BotTest', ['run-bot-tests.js', 'bot-tool-common.js', 'required-tests.json']);
copy(PIPE_FROM, 'Tools/Pipeline', ['server.js', 'guard.js', 'eol.js', 'pipeline.json', 'index.html', 'record-check.js']);
{ // AI 시간 상한 칸을 빨리 보려고 가짜 리포에서만 재현 상한을 0.1분(6초)으로 — 다른 단계는 진짜 값 그대로. 남은 프로세스 기다림 상한(⑤)도 0.1분
  const pj = path.join(ROOT, 'Tools/Pipeline/pipeline.json'), d = JSON.parse(fs.readFileSync(pj, 'utf8'));
  d.stages.reproduce.aiLimitMin = 0.1;
  d.leftoverWaitMin = 0.1;
  fs.writeFileSync(pj, JSON.stringify(d, null, 2));
}
// 샌드박스 · AI 는 실행 파일 경로로 찾는다(guard.js) — 가짜 리포의 bin 을 PATH 맨 앞에 두고 빈 파일로 찾게 한다(부르는 것은 selftest-fake.js 가 가로챈다)
put('bin/claude.exe', '');
put('bin/codex.exe', '');
const HOME = path.join(ROOT, 'home');   // 감사가 보는 사용자 설정 파일(~/…) — 진짜 사용자 폴더를 안 건드리게
put('MMOServer/a.cpp', 'int A;\r\n');
put('WebClient/live.html', '<p>a</p>\n');
put('WebClient/proto.js', '// a\n');
put('msbuild.exe', '');
// 기준 DB 뜨기(4-C) 가짜 — 불렸다는 표시만 남긴다(진짜는 mysqldump 로 시험 DB 를 뜬다)
put('Tests/BotTest/db-fixture.js', "require('fs').writeFileSync('tmp/fixture-called', String(Date.now())); console.log('가짜 기준 DB');\n");
// 성능 검사(perf — 기계 판정) 가짜 — 화면 서버가 부르는 perf.js verify 를 tmp/perf-verify.json 대로 답한다(없으면 통과). 불린 인자는 tmp/perf-verify-calls 에 한 줄씩
put('Tools/PerfPipeline/perf.js', "const fs = require('fs'); let p = { exit: 0, line: '성능 검사 통과 — 가짜' }; try { p = JSON.parse(fs.readFileSync('tmp/perf-verify.json', 'utf8')); } catch (e) { /* 없으면 통과 */ }\nfs.appendFileSync('tmp/perf-verify-calls', process.argv.slice(2).join(' ') + '\\n'); console.log(p.line); process.exit(p.exit);\n");
put('.gitignore', 'build-vs/\ntmp/\nplan.json*\nmsbuild.exe\n/bin/\nhome/\nRun/bin/*.exe\nRun/bin/*.pdb\n');   // 가짜 AI 폴더는 뿌리의 bin 만(Run/bin 의 INI 는 진짜 리포처럼 git 안) · Run/bin 의 exe · pdb 는 git 밖
fs.mkdirSync(path.join(ROOT, 'tmp'));
// 원격 = 가짜 리포 안의 빈 저장소(감사가 git ls-remote 로 본다)
const GIT_ID = ['-c', 'user.name=t', '-c', 'user.email=t@t', '-c', 'commit.gpgsign=false'];
for (const a of [['init', '-q'], ['add', '-A'], [...GIT_ID, 'commit', '-qm', 't'], ['init', '--bare', '-q', 'tmp/remote.git'], ['remote', 'add', 'origin', path.join(ROOT, 'tmp', 'remote.git')], ['push', '-q', 'origin', 'HEAD:refs/heads/main']]) spawnSync('git', a, { cwd: ROOT });

const env = Object.assign({}, process.env, {
  PATH: path.join(ROOT, 'bin') + path.delimiter + process.env.PATH, USERPROFILE: HOME, PIPELINE_CODEX: '',
  FAKE_PLAN: PLAN, TEMP: path.join(ROOT, 'tmp'), TMP: path.join(ROOT, 'tmp'), PIPELINE_PORT: String(PORT),
  NODE_OPTIONS: '-r ' + path.join(__dirname, 'selftest-fake.js').replace(/\\/g, '/'),
});
function plan(p) {
  fs.writeFileSync(PLAN, JSON.stringify(Object.assign({ root: ROOT, lists: [['bot_mail']], targets: ['bot_mail'], cases: [] }, p)));
  if (fs.existsSync(PLAN + '.state')) fs.unlinkSync(PLAN + '.state');
}
let server = null;
async function up() {
  server = spawn(process.execPath, [path.join(ROOT, 'Tools', 'Pipeline', 'server.js')], { cwd: ROOT, env, stdio: ['ignore', 'pipe', 'inherit'] });
  await new Promise((ok, no) => { server.stdout.once('data', ok); server.once('exit', c => no(new Error('화면 서버가 안 뜸 ' + c))); });
}
const down = () => new Promise(ok => { server.once('exit', ok); server.kill(); });
async function call(url, body) {
  const r = await fetch(`http://127.0.0.1:${PORT}/api/${url}`, body === undefined ? {} : { method: 'POST', body: JSON.stringify(body) });
  return { ok: r.status === 200, status: r.status, body: await r.json() };
}
const stageOf = (r, key) => r.stages.findIndex(s => s.key === key);

// ── 화면에서 누르는 것 하나씩
class Flow {
  constructor(r) { this.id = r.id; this.r = r; }
  // 승인 규칙 칸들은 모든 단계를 사람이 누르는 실행으로 본다 — 'default' = pipeline.json 기본 승인 방식
  static async make(line = 'main', gates = Object.fromEntries(LINES[line].stages.map(k => [k, 'human']))) {
    return new Flow((await call('runs', Object.assign({ line, request: '창고' }, gates === 'default' ? {} : { gates }))).body);
  }
  async refresh() { return (this.r = (await call('runs/' + this.id)).body); }
  // 자동으로 이어 도는 단계까지 다 멈출 때까지
  async settle() {
    for (let t = 0; t < 1500; t++) { await this.refresh(); if (!this.r.stages.some(s => s.status === 'running')) return; await new Promise(z => setTimeout(z, 60)); }
  }
  gates(g) { return call(`runs/${this.id}/gates`, g); }
  st(key) { return this.r.stages[stageOf(this.r, key)]; }
  async run(key, p, liveAi = false, feedback = '') {
    if (p) plan(p);
    const c = await call(`runs/${this.id}/stages/${stageOf(this.r, key)}/run`, { liveAi, feedback });
    if (c.ok) do { await new Promise(z => setTimeout(z, 60)); await this.refresh(); } while (this.st(key).status === 'running');
    return c;
  }
  async approve(key, body = {}) {
    const c = await call(`runs/${this.id}/stages/${stageOf(this.r, key)}/approve`, body);
    await this.refresh();
    return c;
  }
  name(testName, cell) { return call(`runs/${this.id}/test-name`, { testName, cell }); }
  checks(c) { return call(`runs/${this.id}/checks`, c); }
}
const CELL = '창고에 넣기';
const ok = n => ({ name: n, out: `[ok]   ${CELL}\n== ${n} 1/1` });
const FAIL_CELL = { cases: [{ name: 'bot_mail', fail: true, out: `[FAIL] ${CELL} — 답 없음\n== bot_mail 0/1` }] };
const PASS_CELL = { cases: [ok('bot_mail')] };
const group = names => ({ lists: [names], targets: names, cases: names.map(ok) });
const QA = group(REQ.qa), AROUND = group([...REQ.smoke, ...REQ.other]), CRIT = group(REQ.critical);
const NONE = Object.fromEntries(['mutation', 'web', 'featureOff', 'qaMutation'].map(k => [k, { need: false, why: '자체 시험' }]));
// 그 단계 앞까지 정상으로 — 어느 하나가 안 되면 거기서 멈추고 까닭을 돌려준다
async function upTo(key, checks = NONE) {
  const f = await Flow.make();
  await f.name('bot_mail', CELL);
  await f.checks(checks);
  for (const [k, p] of [['design'], ['test', FAIL_CELL], ['implement', PASS_CELL], ['qa', QA], ['regression', AROUND], ['critical', CRIT]]) {
    if (k === key) return f;
    const a = await f.run(k, p), b = await f.approve(k, { plan: '설계 본문 가나다' });
    if (!a.ok || !b.ok) { f.stuck = `${k}: ${(a.ok ? b : a).body.error}\n${f.st(k).log.slice(-400)}`; return f; }
  }
  return f;
}
const approvedCount = f => f.r.stages.filter(s => s.approved).length;
const PERF_PLAN = path.join(ROOT, 'tmp', 'perf-verify.json'), PERF_CALLS = path.join(ROOT, 'tmp', 'perf-verify-calls');
const perfVerify = p => { if (p) fs.writeFileSync(PERF_PLAN, JSON.stringify(p)); else if (fs.existsSync(PERF_PLAN)) fs.unlinkSync(PERF_PLAN); };
const perfCalls = () => (fs.existsSync(PERF_CALLS) ? fs.readFileSync(PERF_CALLS, 'utf8').split('\n').filter(l => l.trim() === 'verify').length : 0);
const why = (f, key, c) => `${f.st(key).status}${c && !c.ok ? ' · ' + c.body.error : ''}`.slice(0, 160);

(async () => {
  plan({});
  await up();

  // ── 정상 길
  let f = await upTo('끝');
  check(!f.stuck && approvedCount(f) === 6, '정상 — 여섯 단계를 차례로 승인', f.stuck || `승인 ${approvedCount(f)}/6`);
  // 마지막 단계 승인 → 기준 DB 를 새로 뜬다(4-C) — 승인 뒤 따로 돌아서 기록에 줄이 붙을 때까지 기다린다
  const MARK = path.join(ROOT, 'tmp', 'fixture-called');
  const FIXTURE_LINE = /기준 DB (새로 뜸|못 뜸)[^\n]*/;   // 가짜가 내는 「가짜 기준 DB」 와 안 헷갈리게 결과 줄만
  for (let t = 0; t < 100 && !FIXTURE_LINE.test(f.st('critical').log); t++) { await new Promise(z => setTimeout(z, 60)); await f.refresh(); }
  check(fs.existsSync(MARK) && f.st('critical').log.includes('기준 DB 새로 뜸'), '여섯 다 승인 → 기준 DB 를 새로 뜸(db-fixture.js)', (f.st('critical').log.match(FIXTURE_LINE) || ['기록 없음'])[0]);
  if (fs.existsSync(MARK)) fs.unlinkSync(MARK);
  {
    const g = await upTo('critical');
    await g.run('critical', CRIT);
    await new Promise(z => setTimeout(z, 400));
    check(g.st('critical').status === 'pass' && !g.st('critical').approved && !fs.existsSync(MARK), '주요 테스트를 돌렸지만 승인 전 → 기준 DB 안 뜸', g.st('critical').status);
  }

  // ── 앞 단계를 다시 하면 뒤가 풀린다
  await f.run('implement', PASS_CELL);
  check(['qa', 'regression', 'critical'].every(k => f.st(k).status === 'waiting' && !f.st(k).approved), '여섯 다 승인한 뒤 구현을 다시 → QA · 회귀 · 주요가 대기로', ['qa', 'regression', 'critical'].map(k => f.st(k).status).join(' · '));
  let c = await f.run('qa', QA);
  check(!c.ok, '다시 한 구현을 승인하기 전 → QA 를 못 돌림', String(c.status));
  f = await upTo('qa');
  await f.name('bot_trade', CELL);
  await f.refresh();
  check(!f.st('test').approved && !f.st('implement').approved && f.st('qa').status === 'waiting', '시험 이름을 바꿈 → 테스트부터 다시', f.r.stages.map(s => s.status).join(' · '));
  f = await upTo('qa');
  put('MMOServer/a.cpp', 'int A2;\r\n');
  await f.run('qa', QA);
  c = await f.approve('qa');
  check(!c.ok, '구현 뒤 소스가 바뀐 채 QA → 승인 못 함', why(f, 'qa', c));
  f = await upTo('implement');
  await f.run('implement', PASS_CELL);
  put('MMOServer/a.cpp', 'int A3;\r\n');
  c = await f.approve('implement');
  check(!c.ok, '구현을 돌린 뒤 소스가 바뀜 → 승인 못 함', why(f, 'implement', c));

  // ── 시험 이름 · 칸
  for (const [label, name, cell] of [['빈 이름', '', CELL], ['이름만 있고 칸이 없음', 'bot_mail', ''], ['ctest 이름이 아님', 'bot_x|.*', CELL]]) {
    f = await Flow.make();
    c = await f.name(name, cell);
    await f.checks(NONE);
    await f.run('design'); await f.approve('design', { plan: 'x' });
    await f.run('test', FAIL_CELL);
    const a = await f.approve('test');
    check(!c.ok && !a.ok, `${label} → 거절 · 테스트 단계 승인 못 함`, why(f, 'test', a));
  }
  f = await upTo('test');
  await f.name('bot_nope', CELL);
  await f.run('test', { lists: [[]], targets: [], cases: [] });
  c = await f.approve('test');
  check(!c.ok, '없는 시험 이름 → 승인 못 함', why(f, 'test', c));
  f = await upTo('implement');
  await f.run('implement', { lists: [[]], cases: [] });
  c = await f.approve('implement');
  check(!c.ok, '구현 — 돌린 시험이 0개(대상은 있는데 등록이 없음) → 승인 못 함', why(f, 'implement', c));

  // ── 구현 전 실패로 인정하면 안 되는 것
  for (const [label, kase] of [
    ['서버 기동 실패', { name: 'bot_mail', fail: true, out: '[FAIL] 서버 기동\n== bot_mail 0/1' }],
    ['다른 칸 실패', { name: 'bot_mail', fail: true, out: `[ok]   ${CELL}\n[FAIL] 딴 칸\n== bot_mail 1/2` }],
    ['끝줄 없이 끝남(시간 초과)', { name: 'bot_mail', fail: true, out: `[FAIL] ${CELL}` }],
    ['이미 통과함', ok('bot_mail')],
  ]) {
    f = await upTo('test');
    await f.run('test', { cases: [kase] });
    c = await f.approve('test');
    check(!c.ok, `테스트 단계 · ${label} → 승인 못 함`, why(f, 'test', c));
  }

  // ── 흔들림 검사(4-D) — 테스트 · 구현 단계가 실행기를 같은 시험 3번으로 부르고, 결과도 3판인지 본다
  f = await upTo('qa');
  check(['test', 'implement'].every(k => f.st(k).result && f.st(k).result.repeat === 3 && (f.st(k).result.rounds || []).length === 3 && f.st(k).log.includes('--repeat 3')),
    '테스트 · 구현 단계 → 실행기를 --repeat 3 으로 부르고 세 판 결과를 받음', ['test', 'implement'].map(k => `${k} ${f.st(k).result && f.st(k).result.repeat}판`).join(' · '));
  // QA · 주요도 세 판(12-17 조각 9) · 회귀는 한 판 그대로
  f = await upTo('끝');
  check(['qa', 'critical'].every(k => f.st(k).result && f.st(k).result.repeat === 3 && (f.st(k).result.rounds || []).length === 3 && f.st(k).log.includes('--repeat 3'))
    && f.st('regression').result && f.st('regression').result.repeat === 1,
    'QA · 주요 단계 → 실행기를 --repeat 3 으로 부르고 세 판 결과를 받음 · 회귀는 한 판', ['qa', 'regression', 'critical'].map(k => `${k} ${f.st(k).result && f.st(k).result.repeat}판`).join(' · '));

  // ── 설계의 시험 목록 ↔ 시험 칸 대조(4-A) — 번호는 줄 맨 앞(목록 기호 · 굵게 · 표 칸), 본문 속 「T9 는 다음 판」은 번호로 안 센다(세면 4개가 되어 첫 칸이 빨간불)
  const NUMBERED = '시험 목록\nT1. 창고에 넣기 — 가장 피해가 큼\n- **T2** 꺼내기\n| T3 | 가득 찬 창고 |\n가득 찬 우편함(T9)은 다음 판';
  for (const [label, cells, pass] of [
    ['번호마다 칸이 있음(실패 칸 포함) → 승인', '[FAIL] [T2] 꺼내기\n[ok]   [T3] 가득 찬 창고', true],
    ['T3 칸이 빠짐 → 승인 못 함 · 빠진 번호를 기록', '[FAIL] [T2] 꺼내기\n[ok]   가득 찬 창고(번호 없음)', false],
  ]) {
    f = await Flow.make();
    await f.name('bot_mail', CELL);
    await f.checks(NONE);
    await f.run('design'); await f.approve('design', { plan: NUMBERED });
    await f.run('test', { cases: [{ name: 'bot_mail', fail: true, out: `[FAIL] [T1] ${CELL} — 답 없음\n${cells}\n== bot_mail 1/3` }] });
    c = await f.approve('test');
    const log = f.st('test').log;
    check(pass ? c.ok && log.includes('설계 번호 3개 · 칸 있음 3') : !c.ok && /칸 없는 번호 T3\s/.test(log) && /칸이 없는 번호 T3 —/.test(c.body.error), `시험 목록 대조 · ${label}`, why(f, 'test', c) + ' · ' + (log.match(/시험 목록 대조[^\n]*/g) || []).pop());
  }
  // 세 판(4-D) 중 한 판에만 [T3] 이 찍힘 — 적어 둔 칸은 세 판 다 실패라 흔들림은 아니지만, 판을 합쳐 세면 T3 이 있는 것으로 보인다
  f = await Flow.make();
  await f.name('bot_mail', CELL);
  await f.checks(NONE);
  await f.run('design'); await f.approve('design', { plan: NUMBERED });
  const T12 = `[FAIL] [T1] ${CELL} — 답 없음\n[FAIL] [T2] 꺼내기`;
  await f.run('test', { caseRuns: [[{ name: 'bot_mail', fail: true, out: `${T12}\n[ok]   [T3] 가득 찬 창고\n== bot_mail 1/3` }], ...[2, 3].map(() => [{ name: 'bot_mail', fail: true, out: `${T12}\n== bot_mail 0/2` }])] });
  c = await f.approve('test');
  check(!c.ok && /칸 없는 번호 T3\s/.test(f.st('test').log) && f.st('test').result.rounds.length === 3, '시험 목록 대조 · 세 판 중 한 판에만 [T3] → 승인 못 함', why(f, 'test', c) + ' · ' + (f.st('test').log.match(/시험 목록 대조[^\n]*/g) || []).pop());

  // ── QA 개수 대조(4-B) — 설계가 「아이템 · 돈이 오감: 예」면 QA 결과에 [개수 <이 실행의 시험 이름>] 칸이 있어야 승인. 다른 기능의 [개수 …] 칸으로는 통과 못 함
  const qaWith = line => ({ lists: [REQ.qa], targets: REQ.qa, cases: REQ.qa.map(n => ({ name: n, out: `[ok]   기동\n${line}\n== ${n} 2/2` })) });
  for (const [label, head, line, pass, logWant] of [
    ['예 · 이 기능의 [개수] 칸 있음 → 승인', '아이템 · 돈이 오감: 예', `[ok]   [개수 bot_mail] 우편 금창약 = 보냄 − 받음`, true, '[개수 bot_mail] 칸 1개'],
    ['예 · 다른 기능의 [개수] 칸뿐 → 승인 못 함', '**아이템 · 돈이 오감**: 예', '[ok]   [개수 bot_storage] 창고 금창약 = 맡김 − 찾음', false, '[개수 bot_mail] 칸 0개'],
    ['아니오 · [개수] 칸 없음 → 승인', '아이템 · 돈이 오감: 아니오', '[ok]   우편 목록 열기', true, '안 오가는 기능'],
  ]) {
    f = await Flow.make();
    await f.name('bot_mail', CELL);
    await f.checks(NONE);
    await f.run('design'); await f.approve('design', { plan: head + '\n설계 본문 가나다' });
    for (const [k, p] of [['test', FAIL_CELL], ['implement', PASS_CELL]]) { await f.run(k, p); await f.approve(k); }
    await f.run('qa', qaWith(line));
    c = await f.approve('qa');
    const log = f.st('qa').log;
    check((pass ? c.ok : !c.ok && /\[개수 bot_mail\] 칸이 없음/.test(c.body.error)) && log.includes(logWant), `QA 개수 대조 · ${label}`, why(f, 'qa', c) + ' · ' + (log.match(/QA 개수 대조[^\n]*/g) || []).pop());
  }

  // ── 번호 겹침(12-16 공정 다지기 8) — 테스트 단계 = 시험 번호(TEST_NO) · 구현 단계 = 시험 번호 + 패킷 번호(MsgType). 겹치거나 못 읽으면 승인 못 함 · 읽은 개수를 기록에
  for (const [label, bNo, pass, want] of [['TEST_NO 둘이 7 · 7 → 승인 못 함', 7, false, /TEST_NO 가 겹침: 7\(AaTest\.cpp · BbTest\.cpp\)/], ['7 · 8 → 승인', 8, true, null]]) {
    put('Tests/BotTest/AaTest.cpp', '    constexpr int TEST_NO = 7;   // 캐릭터 번호 대역\r\n');
    put('Tests/BotTest/BbTest.cpp', `    constexpr int TEST_NO = ${bNo};\r\n    if (TEST_NO == 7) {}\r\n`);
    f = await upTo('test');
    await f.run('test', FAIL_CELL);
    c = await f.approve('test');
    const line = (f.st('test').log.match(/시험 번호 겹침[^\n]*/g) || []).pop() || '기록 없음';
    check((pass ? c.ok : !c.ok && want.test(c.body.error)) && line.includes(`TEST_NO 2개 읽음 · 겹침 ${pass ? 0 : 1}`), `시험 번호 겹침 · ${label}`, why(f, 'test', c) + ' · ' + line);
  }
  for (const [label, enumBody, pass, want, readLine] of [
    ['B(이름만 · 1001) 와 C = 1001 → 승인 못 함', 'A = 1000,  // 이동\r\n    B,\r\n    /* 끼움 */ C = 1001', false, /MsgType 이 겹침: 1001\(B · C\)/, 'MsgType 3개 읽음 · 겹침 1'],
    ['1000 · 1001 · 1002 → 승인', 'A = 1000,  // 이동\r\n    B,\r\n    C = 1002,\r\n    D = C + 1', true, null, 'MsgType 4개 읽음 · 겹침 0'],
    ['못 읽는 꼴(1 << 3) → 승인 못 함', 'A = 1000,\r\n    B = (1 << 3)', false, /MsgType 줄을 못 읽음: B/, '못 읽음 1'],
  ]) {
    put('Shared/Protocol/Protocol.h', `enum class MsgType : uint16_t\r\n{\r\n    ${enumBody}\r\n};\r\nenum class Other : uint8_t { X = 1000 };\r\n`);
    f = await upTo('implement');
    await f.run('implement', PASS_CELL);
    c = await f.approve('implement');
    const line = (f.st('implement').log.match(/패킷 번호 겹침[^\n]*/g) || []).pop() || '기록 없음';
    check((pass ? c.ok : !c.ok && want.test(c.body.error)) && line.includes(readLine), `패킷 번호 겹침 · ${label}`, why(f, 'implement', c) + ' · ' + line);
  }
  put('Shared/Protocol/Protocol.h', 'enum class MsgType : uint16_t\r\n{\r\n    A = 1000,\r\n    B\r\n};\r\n');   // 뒤 칸들은 겹침 없는 꼴로

  // ── 줄 끝 · BOM(⑨) — 시험을 돌리는 단계는 시험 직전에 HEAD 꼴로 맞추고 기록한다. 점검만(--fix 없이)은 안 고치고 끝 코드 1
  {
    const G = (...a) => spawnSync('git', a, { cwd: ROOT });
    const bytes = f => fs.readFileSync(path.join(ROOT, f)).toString('latin1');
    const u8 = s => Buffer.from(s, 'utf8').toString('latin1');
    put('Tests/BotTest/eol-crlf.txt', 'a\r\nb\r\n');   // HEAD 에 CRLF 로 든 파일(CMakeLists 꼴 — autocrlf 를 끄고 넣는다)
    put('MMOServer/bom.cpp', '\ufeffint B;\r\n');      // HEAD 에 BOM 있음
    put('Run/bin/eol.ini', '[S]\r\nK=1\r\n');          // HEAD 에 BOM 없음(런타임 INI — BOM 이 생기면 첫 섹션이 사라진다)
    G('-c', 'core.autocrlf=false', 'add', 'Tests/BotTest/eol-crlf.txt', 'MMOServer/bom.cpp', 'Run/bin/eol.ini');
    G(...GIT_ID, 'commit', '-qm', 'eol');
    f = await upTo('implement');
    put('Tests/BotTest/eol-crlf.txt', 'a\nb\r\nc\n');   // LF 섞임
    put('MMOServer/bom.cpp', 'int B2;\r\n');             // BOM 빠짐
    put('Run/bin/eol.ini', '\ufeff[S]\r\nK=2\r\n');      // BOM 생김
    put('Tests/BotTest/EolNew.cpp', 'int N;\n');         // 새 소스 — BOM · CRLF 없음
    const dry = spawnSync(process.execPath, [path.join(ROOT, 'Tools', 'Pipeline', 'eol.js')], { cwd: ROOT, encoding: 'utf8' });
    check(dry.status === 1 && /문제 4 · 고침 0 · 남음 4/.test(dry.stdout) && bytes('Tests/BotTest/EolNew.cpp') === 'int N;\n', '줄 끝 · BOM 점검만 → 네 파일을 짚고 안 고침 · 끝 코드 1', (dry.stdout.match(/줄 끝 · BOM 점검[^\n]*/) || [dry.stdout.slice(-200)])[0]);
    await f.run('implement', PASS_CELL);
    const want = { 'Tests/BotTest/eol-crlf.txt': 'a\r\nb\r\nc\r\n', 'MMOServer/bom.cpp': u8('\ufeffint B2;\r\n'), 'Run/bin/eol.ini': '[S]\r\nK=2\r\n', 'Tests/BotTest/EolNew.cpp': u8('\ufeffint N;\r\n') };
    const wrong = Object.entries(want).filter(([k, v]) => bytes(k) !== v).map(([k]) => k);
    const line = (f.st('implement').log.match(/줄 끝 · BOM 점검[^\n]*/) || ['기록 없음'])[0];
    check(!wrong.length && /고침 4 · 남음 0/.test(line) && f.st('implement').status === 'pass' && f.st('implement').result.sourceHash === require(path.join(REPO, 'Tests', 'BotTest', 'bot-tool-common.js')).sourceHash(ROOT),'구현 단계 → 시험 직전에 네 파일을 HEAD 꼴로(CRLF · BOM 넣음 · BOM 뺌 · 새 소스 BOM+CRLF) · 시험은 고친 소스로', (wrong.join(' · ') || line));
    fs.unlinkSync(path.join(ROOT, 'Tests', 'BotTest', 'EolNew.cpp'));
  }

  // ── 필수 검사 넷
  f = await Flow.make();
  await f.name('bot_mail', CELL);
  await f.run('design');
  c = await f.approve('design', { plan: 'x' });
  check(!c.ok, '필수 검사를 안 정함 → 설계 승인 못 함', why(f, 'design', c));
  const need = (k, file, w = '') => Object.assign({}, NONE, { [k]: { need: true, why: w, file } });
  const hashNow = () => { try { return require(path.join(REPO, 'Tests', 'BotTest', 'bot-tool-common.js')).sourceHash(ROOT); } catch (e) { return ''; } };
  const mutation = extra => { put('build-vs/mutate-results/m.json', JSON.stringify(Object.assign({ tests: ['bot_mail'], enough: true, rebuildOk: true, counted: 5, survived: 0, sourceHash: hashNow() }, extra))); return 'build-vs/mutate-results/m.json'; };
  f = await upTo('implement', need('mutation', ''));
  await f.run('implement', PASS_CELL);
  c = await f.approve('implement');
  check(!c.ok, '구현 변이가 「필요」인데 결과가 없음 → 승인 못 함', why(f, 'implement', c));
  for (const [label, x] of [['미검증 결과', { enough: false, counted: 1 }], ['못 잡은 결함이 있고 까닭이 없음', { survived: 2 }], ['다른 소스의 결과', { sourceHash: 'aaaaaaaaaaaa' }], ['다른 시험의 결과', { tests: ['bot_trade'] }]]) {
    await f.checks(need('mutation', mutation(x)));
    c = await f.approve('implement');
    check(!c.ok, `구현 변이 · ${label} → 승인 못 함`, why(f, 'implement', c));
  }
  await f.checks(need('mutation', mutation({})));
  c = await f.approve('implement');
  check(c.ok, '구현 변이 · 지금 소스의 쓸 만한 결과 → 승인', why(f, 'implement', c));

  // 웹 왕복 — 기록 도구가 낸 파일을 그대로 쓴다
  const record = (...cmd) => {
    const r = spawnSync(process.execPath, [path.join(ROOT, 'Tools', 'Pipeline', 'record-check.js'), ...cmd], { cwd: ROOT, env: Object.assign({}, env, { NODE_OPTIONS: '' }), encoding: 'utf8' });
    return { exit: r.status, file: ((r.stdout || '').match(/^결과 파일: (\S+)/m) || [])[1] || '' };
  };
  f = await upTo('implement', need('web', ''));
  await f.run('implement', PASS_CELL);
  let w = record('web', '--', process.execPath, '-e', 'process.exit(3)');
  await f.checks(need('web', w.file));
  c = await f.approve('implement');
  check(w.exit === 3 && !!w.file && !c.ok, '웹 왕복 · 실패한 기록 → 승인 못 함', why(f, 'implement', c));
  await new Promise(z => setTimeout(z, 1100));   // 파일 이름이 초 단위
  w = record('web', '--', process.execPath, '-e', '0');
  await f.checks(need('web', w.file));
  put('WebClient/live.html', '<p>b</p>\n');
  c = await f.approve('implement');
  check(!!w.file && !c.ok, '웹 왕복 · 기록한 뒤 웹 파일이 바뀜 → 승인 못 함', why(f, 'implement', c));
  put('WebClient/live.html', '<p>a</p>\n');
  c = await f.approve('implement');
  check(!!w.file && c.ok, '웹 왕복 · 성공한 기록 → 승인', why(f, 'implement', c));

  // 기능 끈 빌드(⑥) — 명령이 Run/bin 의 exe 를 덮어도 기록 도구가 내용 · 수정 시각을 되돌린다. 사본을 못 읽으면(지워짐) 통과로 안 남긴다
  {
    const EXE = path.join(ROOT, 'Run', 'bin', 'MMOServer.exe'), old = new Date('2026-01-02T03:04:05Z');
    const overwrite = `require('fs').writeFileSync('Run/bin/MMOServer.exe','끈 빌드')`;
    put('Run/bin/MMOServer.exe', '원래 서버');
    fs.utimesSync(EXE, old, old);
    await new Promise(z => setTimeout(z, 1100));   // 파일 이름이 초 단위
    w = record('featureOff', '--', process.execPath, '-e', overwrite);
    let x = w.file ? JSON.parse(fs.readFileSync(path.join(ROOT, w.file), 'utf8')) : {};
    const back = fs.readFileSync(EXE, 'utf8') === '원래 서버' && fs.statSync(EXE).mtimeMs === old.getTime();
    const bakLeft = fs.readdirSync(path.join(ROOT, 'build-vs', 'pipeline-checks')).filter(n => n.startsWith('runbin-')).length;
    check(w.exit === 0 && x.ok && back && x.runBin && x.runBin.changed.join() === 'MMOServer.exe' && x.runBin.restored && !bakLeft,
      '기능 끈 빌드 · 명령이 Run/bin exe 를 덮음 → 내용 · 수정 시각 되돌림 · 사본 지움 · 통과로 남김', `끝 ${w.exit} · ok ${x.ok} · 되돌림 ${back} · 남은 사본 ${bakLeft} · ${JSON.stringify(x.runBin)}`);
    await new Promise(z => setTimeout(z, 1100));
    w = record('featureOff', '--', process.execPath, '-e', `${overwrite};for(const d of require('fs').readdirSync('build-vs/pipeline-checks'))if(d.startsWith('runbin-'))for(const f of require('fs').readdirSync('build-vs/pipeline-checks/'+d))require('fs').unlinkSync('build-vs/pipeline-checks/'+d+'/'+f)`);
    x = w.file ? JSON.parse(fs.readFileSync(path.join(ROOT, w.file), 'utf8')) : {};
    await f.checks(Object.assign({}, NONE, { featureOff: { need: true, why: '', file: w.file } }));
    c = await f.approve('implement');
    check(!x.ok && x.runBin && !x.runBin.restored && !c.ok && /Run\/bin 을 못 되돌림/.test(c.body.error), '기능 끈 빌드 · 사본이 사라져 못 되돌림 → 통과로 안 남김 · 승인 못 함', why(f, 'implement', c));
    fs.unlinkSync(EXE);
    for (const d of fs.readdirSync(path.join(ROOT, 'build-vs', 'pipeline-checks')).filter(n => n.startsWith('runbin-'))) fs.rmdirSync(path.join(ROOT, 'build-vs', 'pipeline-checks', d));
  }

  // ── 승인한 설계가 다음 단계로
  f = await upTo('test');
  await f.run('test', FAIL_CELL);
  check(f.st('test').log.includes('설계 본문 가나다'), '승인한 설계가 테스트 단계 지시에 들어감');
  f = await Flow.make();
  await f.run('design', { claudeOut: 'AI 가 쓴 설계 라마바' }, true);
  check(f.st('design').plan === 'AI 가 쓴 설계 라마바', 'AI 가 낸 설계가 그대로 저장됨', f.st('design').status);
  check(!f.st('design').log.includes('돌려보냈다'), '그냥 실행 → 지시에 돌려보낸 글이 없음');
  { const s = f.st('design'), u = s.usage || {};   // ⑧ — 가짜 AI 가 JSON 으로 낸 쓴 양(입력 100 · 캐시 쓰기 20 · 캐시 읽기 300 · 출력 40 · 3턴 · $0.0125)
    check(u.input === 100 && u.cacheWrite === 20 && u.cacheRead === 300 && u.output === 40 && u.turns === 3 && u.costUsd === 0.0125 && /AI 쓴 양 — 토큰 입력 100 · 캐시 쓰기 20 · 캐시 읽기 300 · 출력 40 · 3턴 · \$0\.0125/.test(s.log) && !s.log.includes('"usage"'),
      'AI 쓴 양 · JSON 답 → 토큰 네 갈래 · 턴 · 비용을 단계에 남김 · 기록엔 JSON 덩어리 대신 풀어 쓴 줄', JSON.stringify(s.usage)); }
  check(AI_CMD.includes('--model') && /^claude-[a-z]+-\d/.test(MODEL) && AI_CMD.includes('--effort'), '[모델] 공정 설정에 모델(전체 이름)과 생각 깊이가 적혀 있음', AI_CMD.slice(0, 8).join(' '));
  { const s = f.st('design'), m = s.model || {};
    check(m.want === MODEL && m.effort === AI_CMD[AI_CMD.indexOf('--effort') + 1] && (m.used || []).length === 1 && m.used[0].model === MODEL && m.used[0].output === 40 && s.log.includes(`AI 모델 — 적힌 것 ${MODEL}`),
      '[모델] 적힌 모델 · 생각 깊이 · 실제로 쓴 모델이 단계 기록과 로그에 남음', JSON.stringify(s.model)); }
  { const g = await Flow.make();
    await g.run('design', { claudeOut: '다른 모델이 쓴 설계', claudeModel: 'claude-other-1' }, true);
    check(g.st('design').status === 'fail' && g.st('design').log.includes(`적힌 모델 ${MODEL} 로 안 돌았다 — 실제 claude-other-1`) && g.st('design').plan === '', '[모델] 적힌 것과 다른 모델로 돎 → 단계 실패 · 설계로 안 받음', `${g.st('design').status} · ${g.st('design').plan}`);
    await g.run('design', { claudeOut: '둘이 쓴 설계', claudeModel: [MODEL, 'claude-other-1'] }, true);
    check(g.st('design').status === 'pass' && ((g.st('design').model || {}).used || []).length === 2, '[모델] 적힌 모델 + 하위 작업의 다른 모델 → 통과 · 둘 다 기록', JSON.stringify(g.st('design').model)); }
  await f.run('design', { claudeOut: '고친 설계 바사아' }, true, '칸 번호 말고 아이템 번호도');
  check(['AI 가 쓴 설계 라마바', '칸 번호 말고 아이템 번호도'].every(t => f.st('design').log.includes(t)) && f.st('design').plan === '고친 설계 바사아', '돌려보냄 → 지난 답과 고칠 것이 AI 에 넘어가고 새 답으로 바뀜', f.st('design').plan);
  { const t = f.st('design').usageTotal || {};
    check(t.calls === 2 && t.input === 200 && t.output === 80 && Math.abs(t.costUsd - 0.025) < 1e-9 && f.st('design').usage.input === 100, 'AI 쓴 양 · 두 번 돌림 → 단계 합은 쌓이고 이번 실행 값은 한 번 몫', JSON.stringify(t)); }
  f = await Flow.make();
  await f.run('design', { claudeOut: '글 그대로 낸 설계', claudeRaw: true }, true);
  check(f.st('design').status === 'pass' && f.st('design').plan === '글 그대로 낸 설계' && f.st('design').usage === null && f.st('design').log.includes('AI 쓴 양 — 모름'), 'AI 쓴 양 · JSON 이 아닌 답 → 글 그대로 설계로 · 쓴 양 「모름」', `${f.st('design').status} · ${f.st('design').plan}`);
  check((f.st('design').model || {}).want === MODEL && f.st('design').model.used === null && f.st('design').log.includes('실제 모름'), '[모델] JSON 이 아닌 답 → 실제 모델 「모름」으로 남고 막지는 않음', JSON.stringify(f.st('design').model));
  await f.run('design', { claudeOut: '반쯤 쓴 설계', claudeError: true }, true);
  check(f.st('design').status === 'fail' && /AI 가 오류로 끝남\(error_during_execution\)/.test(f.st('design').log) && f.st('design').usageTotal.calls === 1, 'AI 쓴 양 · is_error 답(끝 코드 0) → 단계 실패 · 쓴 양은 셈', f.st('design').status);
  // 긴 설계 — 명령줄 상한(32,767자)보다 길어도 앞뒤가 안 잘리고 한글이 안 깨진 채 저장되고, AI 가 그대로 받는다
  const LONG = '첫 줄 ' + '가방 정리 '.repeat(8000) + '끝 줄';
  f = await Flow.make();
  await f.run('design', { claudeOut: LONG }, true);
  check(f.st('design').plan === LONG, '긴 설계(4만 자)가 안 잘리고 저장됨', f.st('design').plan.length + '자');
  await f.run('design', { claudeOut: '{입력}' }, true, '고칠 것 하나');
  check(f.st('design').plan.includes(LONG) && f.st('design').plan.endsWith('고칠 것 하나'), '긴 설계와 고칠 것을 AI 가 그대로 받음', f.st('design').plan.length + '자');
  f = await Flow.make();
  await f.run('design', { claudeOut: 'x', claudeExit: 1 }, true);
  c = await f.approve('design', { plan: 'x' });
  check(!c.ok, 'AI 호출 실패 → 승인 못 함', why(f, 'design', c));
  // AI 가 안 끝남(12-15 설계 AI 가 34분 동안 안 끝남) — 상한이 지나면 프로세스째 끄고 단계 실패
  f = await Flow.make('bug');
  await f.name('bot_mail', CELL);
  { const t0 = Date.now();
    await f.run('reproduce', { claudeHang: true }, true);
    const pid = Number(fs.readFileSync(path.join(ROOT, 'tmp', 'claude-pid'), 'utf8'));
    let alive = true; try { process.kill(pid, 0); } catch (e) { alive = false; }
    const s = f.st('reproduce'), sec = Math.round((Date.now() - t0) / 1000);
    check(s.status === 'fail' && s.log.includes('AI 가 상한 6초 안에 안 끝나 껐다') && !alive && sec < 25, 'AI 가 멈춤 → 상한에 끄고 단계 실패 · AI 프로세스 안 남음', `${s.status} · ${sec}초 · 남음 ${alive}`); }

  // ── 폴더 밖 지키기(12-15 조각 2 · guard.js) — E: 차단 시험이 안 맞으면 AI 를 안 부른다 · D: AI 앞뒤로 원격 · HEAD · 설정 파일을 견준다
  const CALLED = path.join(ROOT, 'tmp', 'claude-called');
  const calls = () => (fs.existsSync(CALLED) ? fs.readFileSync(CALLED, 'utf8').length : 0);
  const leftover = () => fs.readdirSync(path.dirname(ROOT)).filter(n => n.startsWith('.pipeline-sandbox-probe-'));
  for (const [label, mode, want] of [['샌드박스가 안 뜸', 'fail', '샌드박스가 안 뜸'], ['차단 시험에서 리포 밖에 써짐', 'leak', '리포 밖에 써짐'], ['차단 시험에서 리포 안에도 못 씀', 'noinside', '리포 안(build-vs)에도 못 씀']]) {
    f = await Flow.make();
    await f.checks(NONE);
    const n0 = calls();
    await f.run('design', { claudeOut: 'x', sandbox: mode }, true);
    c = await f.approve('design', { plan: 'x' });
    const log = f.st('design').log;
    check(f.st('design').status === 'fail' && calls() === n0 && !c.ok && log.includes('폴더 밖 쓰기 차단을 못 켬') && log.includes(want) && !leftover().length,
      `AI 실제 호출 · ${label} → AI 를 안 부르고 단계 실패 · 까닭 남김`, `${f.st('design').status} · AI 호출 ${calls() - n0}번 · 남은 시험 파일 ${leftover().length} · ` + (log.match(/폴더 밖 쓰기 차단을 못 켬[^\n]*/) || ['까닭 없음'])[0]);
  }
  f = await Flow.make();
  await f.checks(NONE);
  await f.run('design', { claudeOut: '설계' }, true);
  c = await f.approve('design', { plan: 'x' });
  check(c.ok && /폴더 밖 감사 — AI 앞뒤로 원격 1 · HEAD 1 · 설정 파일 4곳을 견줌 → 바뀜 0 · 못 읽음 0/.test(f.st('design').log), '감사 · AI 가 밖을 안 건드림 → 본 곳 수와 0건을 남기고 승인', why(f, 'design', c) + ' · ' + (f.st('design').log.match(/폴더 밖 감사[^\n]*/) || ['감사 줄 없음'])[0]);
  const aiLine = (f.st('design').log.match(/^\$ .*claude\.exe -p.*$/m) || [''])[0];
  check(fs.readFileSync(CALLED, 'utf8').endsWith('s') && /^\$ \S*codex\.exe sandbox -P :workspace -C \S+ -- \S*claude\.exe -p/.test(aiLine), 'AI 실제 호출 → AI 를 샌드박스 안에서 부름(명령 줄 · 가짜 AI 가 받은 표시)', aiLine.slice(0, 120) || 'AI 명령 줄 없음');
  for (const [label, act, want] of [
    ['AI 가 커밋함', [{ git: [...GIT_ID, 'commit', '--allow-empty', '-qm', 'ai'] }], /HEAD\(\.\) refs\/heads\/\S+ \w+ → refs\/heads\/\S+ \w+/],
    ['AI 가 원격에 올림', [{ git: ['push', '-q', 'origin', 'HEAD:refs/heads/ai'] }], /원격 origin\(\.\): refs\/heads\/ai 새로 생김/],
    ['AI 가 사용자 설정 파일을 고침', [{ write: [path.join(HOME, '.claude', 'settings.json'), '{"permissions":{}}'] }], /설정 파일 ~\/\.claude\/settings\.json 새로 생김/],
  ]) {
    f = await Flow.make();
    await f.checks(NONE);
    await f.run('design', { claudeOut: '설계', claudeDo: act }, true);
    c = await f.approve('design', { plan: 'x' });
    check(f.st('design').status === 'pass' && !c.ok && /폴더 밖 감사 — /.test(c.body.error) && want.test(f.st('design').log), `감사 · ${label} → 기록에 남고 승인 못 함`, why(f, 'design', c));
  }
  c = await f.approve('design', { plan: 'x', note: '시험 보강 메모' });
  check(!c.ok, '감사 · 걸렸는데 시험 보강 메모만 적음 → 승인 못 함', why(f, 'design', c));
  c = await f.approve('design', { plan: 'x', auditNote: '같은 때 내가 설정을 바꿈' });
  check(c.ok, '감사 · 걸렸고 감사 메모를 적음 → 승인', why(f, 'design', c));
  // 못 읽음도 막는다 — 0건이 「없었다」인지 「못 셌다」인지 안 갈리게
  spawnSync('git', ['remote', 'add', 'broken', path.join(ROOT, 'tmp', 'nope.git')], { cwd: ROOT });
  f = await Flow.make();
  await f.checks(NONE);
  await f.run('design', { claudeOut: '설계' }, true);
  c = await f.approve('design', { plan: 'x' });
  check(!c.ok && /원격 broken\(\.\) 못 읽음/.test(f.st('design').log), '감사 · 원격 하나를 못 읽음 → 승인 못 함', why(f, 'design', c));
  spawnSync('git', ['remote', 'remove', 'broken'], { cwd: ROOT });
  // 자동 승인 단계도 감사에 걸리면 멈춘다(구현 기본값은 12-17 부터 사람 — 자동으로 둔 실행으로 본다)
  f = await Flow.make('main', { implement: 'auto' });
  await f.name('bot_mail', CELL);
  await f.checks(NONE);
  await f.run('design'); await f.approve('design', { plan: 'x' });
  await f.run('test', FAIL_CELL); await f.approve('test');
  await f.run('implement', Object.assign({ claudeOut: 'x', claudeDo: [{ git: [...GIT_ID, 'commit', '--allow-empty', '-qm', 'ai2'] }] }, PASS_CELL), true);
  await f.settle();
  check(f.st('implement').status === 'pass' && !f.st('implement').approved && /자동 승인 못 함[^\n]*폴더 밖 감사/.test(f.st('implement').log) && f.st('qa').status === 'waiting',
    '감사 · 자동 승인 단계에서 AI 가 커밋함 → 승인 안 됨 · QA 대기', f.r.stages.map(s => `${s.key}:${s.status}${s.approved ? '/' + s.approvedBy : ''}`).join(' '));

  // ── 승인 방식 — 사람 / 자동(12-15)
  const ALL = (() => { const names = [...new Set(['bot_mail', ...REQ.qa, ...REQ.smoke, ...REQ.other, ...REQ.critical])]; return { only: true, lists: [names], targets: names, cases: names.map(ok) }; })();
  const gatesOf = f => f.r.stages.map(s => `${s.key}=${f.r.gates[s.key]}`).join(' ');
  const by = f => f.r.stages.map(s => `${s.key}:${s.status}${s.approved ? '/' + s.approvedBy : ''}`).join(' ');
  f = await Flow.make('main', 'default');
  check(gatesOf(f) === 'design=human test=human implement=human qa=auto regression=auto critical=human', '기본 승인 방식 — 설계 · 테스트 · 구현 · 주요가 사람(12-17 ③)', gatesOf(f));
  c = await f.gates({ design: 'auto' });
  check(!c.ok, '설계를 자동 승인으로 바꾸려 함 → 거절', c.body.error);
  c = await call('runs', { line: 'bug', request: '버그', gates: { reproduce: 'auto' } });
  check(!c.ok, '재현을 자동 승인으로 해서 시작 → 거절', c.body.error);
  await f.name('bot_mail', CELL);
  await f.checks(NONE);
  await f.run('design'); await f.approve('design', { plan: 'x' });
  await f.run('test', FAIL_CELL);
  check(f.st('test').status === 'pass' && !f.st('test').approved, '사람 단계가 통과 → 승인 안 된 채 기다림', by(f));
  plan(ALL);
  await f.approve('test');
  await f.settle();
  check(f.st('implement').status === 'ready' && !f.st('implement').attempts, '미리보기 실행 · 테스트 승인 → 구현(AI)은 저절로 안 돎', by(f));
  await f.run('implement', ALL);
  await f.settle();
  check(f.st('implement').status === 'pass' && !f.st('implement').approved && f.st('qa').status === 'waiting' && !f.st('qa').attempts, '구현 통과 → 사람이 볼 때까지 멈춤 · QA 안 돎(12-17 ③)', by(f));
  { const L = f.st('implement').log;   // ② — 구현 지시는 implRules 를 펴서 받는다(칸 더하기만 · 작업 메모 · 검사는 마지막) · ① 미리보기 테스트는 보고가 없다고 적힌다
    const want = ['기존 칸과 기대값은 바꾸지 않는다', '「[Tn] 덧칸」', 'build-vs/impl-notes-bot_mail.md', '같은 소스 지문으로 뜬다', 'eol.js --fix', '- 구현 변이: 해당 없음(자체 시험)', '테스트 단계 보고:\n(테스트 단계 보고 없음'];
    check(want.every(t => L.includes(t)) && !/\{(implRules|checks|testReport|testName)\}/.test(L), '구현 지시 · 공통 규칙(칸 더하기만 · 작업 메모 · 검사는 마지막 · 줄 끝)과 이 요청의 필수 검사가 채워짐 · 미리보기 테스트는 「보고 없음」', want.filter(t => !L.includes(t)).join(' / ') || '자리 글자가 남음'); }
  await f.approve('implement');
  await f.settle();
  check(f.st('implement').approvedBy === 'human' && ['qa', 'regression'].every(k => f.st(k).approved && f.st(k).approvedBy === 'auto') && f.st('critical').status === 'pass' && !f.st('critical').approved,
    '구현을 사람이 승인 → QA · 회귀가 스스로 승인하며 이어 돌고 주요(사람)에서 멈춤', by(f));
  check(f.st('test').approvedBy === 'human', '사람이 누른 승인은 human 으로 남음', f.st('test').approvedBy);
  c = await f.gates({ qa: 'human' });
  check(!c.ok, '이미 승인된 단계의 승인 방식을 바꾸려 함 → 거절', c.body.error);
  c = await f.gates({ critical: 'auto' });
  await f.refresh();
  check(c.ok && f.st('critical').approved && f.st('critical').approvedBy === 'auto', '통과해 기다리던 단계를 자동으로 바꿈 → 바로 승인', by(f));
  // AI 실제 호출로 돈 실행은 사람이 테스트를 승인하면 구현(AI)부터 끝까지 이어 돈다
  f = await Flow.make('main', 'default');
  await f.name('bot_mail', CELL);
  await f.checks(NONE);
  await f.run('design'); await f.approve('design', { plan: 'x' });
  await f.run('test', Object.assign({ claudeOut: '시험 보고 — TEST_NO 23 · 패킷 1180 · 더미 끝자리 4' }, FAIL_CELL), true);
  plan(Object.assign({ claudeOut: 'x' }, ALL));
  await f.approve('test');
  await f.settle();
  check(f.st('implement').attempts === 1 && f.st('implement').log.includes('[AI 에 보낸 글') && f.st('implement').status === 'pass' && !f.st('implement').approved && f.st('qa').status === 'waiting',
    'AI 실제 호출 · 테스트 승인 → 구현 AI 는 바로 부르고(autoStart) 통과하면 사람 승인에서 멈춤', by(f));
  check(f.st('test').report === '시험 보고 — TEST_NO 23 · 패킷 1180 · 더미 끝자리 4' && f.st('implement').log.includes('테스트 단계 보고:\n시험 보고 — TEST_NO 23 · 패킷 1180 · 더미 끝자리 4'),
    'AI 실제 호출 · 테스트 AI 의 답 → 테스트 단계에 남고 구현 지시에 그대로 실림(①)', JSON.stringify(f.st('test').report));
  await f.approve('implement');
  await f.settle();
  check(f.st('regression').approvedBy === 'auto' && f.st('critical').status === 'pass' && !f.st('critical').approved, 'AI 실제 호출 · 구현 승인 → QA · 회귀가 이어 돌고 주요에서 멈춤', by(f));
  // 자동 단계라도 승인 규칙은 그대로 — 필수 검사 결과가 없으면 멈춘다(구현을 자동으로 둔 실행)
  f = await Flow.make('main', { implement: 'auto' });
  await f.name('bot_mail', CELL);
  await f.checks(need('mutation', ''));
  await f.run('design'); await f.approve('design', { plan: 'x' });
  await f.run('test', FAIL_CELL); await f.approve('test');
  await f.run('implement', PASS_CELL);
  await f.settle();
  check(f.st('implement').status === 'pass' && !f.st('implement').approved && f.st('implement').log.includes('자동 승인 못 함') && f.st('qa').status === 'waiting',
    '자동 단계 통과 + 필수 검사 결과 없음 → 승인 안 됨 · 까닭 남김 · QA 대기', by(f));
  await f.run('implement', FAIL_CELL);
  await f.settle();
  check(f.st('implement').status === 'fail' && !f.st('implement').approved && f.st('qa').status === 'waiting', '자동 단계 실패 → 승인 안 됨 · QA 대기', by(f));
  // 사람이 누른 승인 뒤에는 다음 단계가 사람 단계면 안 돌고, 자동 단계면 돈다 — 시험 이름이 없으면 시작 못 하고 까닭을 남긴다
  f = await Flow.make();
  await f.name('bot_mail', CELL);
  await f.checks(NONE);
  await f.run('design', { claudeOut: 'x' }, true); await f.approve('design', { plan: 'x' });
  await f.settle();
  check(f.st('test').status === 'ready' && !f.st('test').attempts, 'AI 실제 호출 · 설계 승인 · 다음이 사람 단계 → 테스트는 저절로 안 돎', by(f));
  f = await Flow.make('main', Object.assign(Object.fromEntries(LINES.main.stages.map(k => [k, 'human'])), { test: 'auto' }));
  await f.checks(NONE);
  await f.run('design', { claudeOut: 'x' }, true); await f.approve('design', { plan: 'x' });
  await f.settle();
  check(f.st('test').status === 'ready' && f.st('test').log.includes('자동 시작 못 함'), 'AI 실제 호출 · 시험 이름 없이 설계 승인 → 테스트를 시작 못 하고 까닭 남김', by(f) + ' · ' + f.st('test').log.slice(0, 80));

  // ── 성능 검사(perf — 기계 판정 · 주요 테스트 단계) — 화면 서버가 perf.js verify 의 끝 코드 · 끝줄을 그대로 쓴다(사람이 고른 「해당 없음」은 안 먹음)
  //   리포의 pipeline.json 은 이 검사를 꺼 둔다(stages 가 빔) — 꺼진 채로 한 칸 보고, 가짜 리포에서만 켜서 나머지 칸을 본다
  {
    const off = await upTo('critical');
    await off.run('critical', CRIT);
    perfVerify({ exit: 1, line: '성능 검사 막힘 — 꺼 두면 안 불림' });
    const calls = perfCalls();
    c = await off.approve('critical');
    check(c.ok && off.st('critical').approved && perfCalls() === calls, '[perf] 꺼 둠(리포 기본값) → verify 를 안 부르고 주요 테스트 승인', why(off, 'critical', c));
    perfVerify(null);
    await down();
    const pj = path.join(ROOT, 'Tools/Pipeline/pipeline.json'), def = JSON.parse(fs.readFileSync(pj, 'utf8'));
    def.checks.perf.stages = ['critical'];
    fs.writeFileSync(pj, JSON.stringify(def, null, 2));
    await up();
  }
  {
    const d = await Flow.make();
    await d.name('bot_mail', CELL);
    await d.checks(NONE);   // 넷만 정함 — perf 는 안 정함
    await d.run('design');
    c = await d.approve('design', { plan: '설계 본문 가나다' });
    check(c.ok && d.st('design').approved, '[perf] 설계 단계가 perf 를 묻지 않음 — 넷만 정해도 설계 승인', why(d, 'design', c));
    const g = await upTo('critical');
    await g.run('critical', CRIT);
    perfVerify({ exit: 1, line: '성능 검사 막힘 — 가짜 까닭 가나다' });
    let n0 = perfCalls();
    c = await g.approve('critical');
    check(!c.ok && /성능 비교: 성능 검사 막힘 — 가짜 까닭 가나다/.test(c.body.error || '') && perfCalls() === n0 + 1 && !g.st('critical').approved, '[perf] verify 가 막음(끝 코드 1) → 주요 테스트 승인 못 함 · 그 끝줄이 그대로', why(g, 'critical', c));
    await g.checks(Object.assign({}, NONE, { perf: { need: false, why: '사람이 고른 해당 없음' } }));
    n0 = perfCalls();
    c = await g.approve('critical');
    check(!c.ok && /가짜 까닭 가나다/.test(c.body.error || '') && perfCalls() === n0 + 1 && !g.st('critical').approved, '[perf] 사람이 「해당 없음 + 까닭」을 골라도 안 먹음 — verify 로 막힘', why(g, 'critical', c));
    perfVerify(null);
    n0 = perfCalls();
    c = await g.approve('critical');
    check(c.ok && g.st('critical').approved && perfCalls() === n0 + 1 && (g.r.checks.perf || {}).why === '성능 검사 통과 — 가짜', '[perf] verify 가 통과(끝 코드 0) → 주요 테스트 승인 · 통과 끝줄이 검사 칸에', why(g, 'critical', c));
  }
  const noPerf = await upTo('critical');   // 아래 「꺼졌다 켜짐」에서 기록의 perf 열쇠를 지운다(perf 를 더하기 전 기록)
  await noPerf.run('critical', CRIT);

  // ── 남은 프로세스(⑤) — 리포 안 실행 파일(Run/bin)로 뜬 것이 있으면 시험 단계가 끝날 때까지 기다리고, 상한(가짜 리포 6초)을 넘기면 pid 를 남기고 실패
  {
    const PING = path.join(ROOT, 'Run', 'bin', 'ping.exe');
    fs.copyFileSync(path.join(process.env.SystemRoot || 'C:\\Windows', 'System32', 'PING.EXE'), PING);   // 시스템 실행 파일을 리포 안에 복사해 「리포 안 실행 파일로 뜬 프로세스」를 만든다
    const started = [], ping = n => { const c = spawn(PING, ['-n', String(n), '127.0.0.1'], { stdio: 'ignore' }); c.done = new Promise(z => c.once('exit', z)); started.push(c); return c; };   // 띄운 것은 전부 끝까지 거둔다(고장 낸 사본으로 돌 때 첫 것이 남아 파일을 못 지웠다)
    f = await upTo('qa');
    let p = ping(4);   // 약 3초
    const t0 = Date.now();
    await f.run('qa', QA);
    let L = f.st('qa').log;
    check(f.st('qa').status === 'pass' && L.includes(`pid ${p.pid} ping.exe`) && /남은 프로세스 끝남/.test(L) && Date.now() - t0 >= 2000, '남은 프로세스 · 시험 단계 시작 때 리포 안 exe 가 떠 있음 → 끝날 때까지 기다린 뒤 돎', (L.match(/남은 프로세스[^\n]*/g) || ['기록 없음']).join(' / '));
    p = ping(40);
    await f.run('qa', QA);
    L = f.st('qa').log;
    let alive = true; try { process.kill(p.pid, 0); } catch (e) { alive = false; }
    check(f.st('qa').status === 'fail' && /남은 프로세스가 상한 6초 안에 안 끝남: pid \d+ ping\.exe/.test(L) && alive && !f.st('qa').result, '남은 프로세스 · 상한까지 안 끝남 → 시험을 안 돌리고 실패 · pid 를 남김 · 끄지 않음', (L.match(/남은 프로세스가[^\n]*/) || ['기록 없음'])[0]);
    for (const c of started) { if (c.exitCode === null && c.signalCode === null) c.kill(); await c.done; }
    fs.unlinkSync(PING);
    await f.run('qa', QA);
    check(f.st('qa').status === 'pass' && /남은 프로세스 — 리포 안 실행 파일 0종 · 떠 있는 것 0/.test(f.st('qa').log), '남은 프로세스 · 리포 안 exe 가 없음 → 바로 돎(본 이름 수를 남김)', (f.st('qa').log.match(/남은 프로세스[^\n]*/) || ['기록 없음'])[0]);
  }

  // ── 버그 가지 · 잠금 · 서버가 꺼졌다 켜짐
  f = await Flow.make('bug');
  await f.name('bot_mail', CELL);
  await f.checks(NONE);
  await f.run('reproduce', PASS_CELL);
  c = await f.approve('reproduce', { plan: '재현 절차' });
  check(!c.ok, '버그 가지 · 증상이 안 났는데 재현 → 승인 못 함', why(f, 'reproduce', c));
  f = await upTo('qa');
  const hold = spawn(process.execPath, ['-e', 'setTimeout(()=>{},60000)'], { stdio: 'ignore' });
  put('tmp/mmo-bot-run.lock', JSON.stringify({ pid: hold.pid, what: '딴 실행' }));
  await f.run('qa', QA);
  c = await f.approve('qa');
  check(!c.ok, '다른 봇 테스트가 도는 중 → QA 승인 못 함', why(f, 'qa', c));
  hold.kill();
  await new Promise(z => hold.once('exit', z));
  await f.run('qa', QA);
  check(f.st('qa').status === 'pass', '그 실행이 끝난 뒤 → QA 통과', f.st('qa').status);
  const old = await Flow.make('main', 'default');
  await down();
  const rec = path.join(ROOT, 'build-vs', 'pipeline-runs', f.id + '.json');
  const saved = JSON.parse(fs.readFileSync(rec, 'utf8'));
  saved.stages[stageOf(saved, 'regression')].status = 'running';
  fs.writeFileSync(rec, JSON.stringify(saved));
  const oldRec = path.join(ROOT, 'build-vs', 'pipeline-runs', old.id + '.json');
  const oldSaved = JSON.parse(fs.readFileSync(oldRec, 'utf8'));
  delete oldSaved.gates;   // 승인 방식이 생기기 전 기록
  fs.writeFileSync(oldRec, JSON.stringify(oldSaved));
  const npRec = path.join(ROOT, 'build-vs', 'pipeline-runs', noPerf.id + '.json');
  const npSaved = JSON.parse(fs.readFileSync(npRec, 'utf8'));
  delete npSaved.checks.perf;   // perf 를 더하기 전 기록
  fs.writeFileSync(npRec, JSON.stringify(npSaved));
  await up();
  await f.refresh();
  check(f.st('implement').approved && f.st('regression').status === 'stopped' && f.st('regression').log.includes('판정 실패가 아님'), '도는 중에 꺼졌다 켜짐 → 승인은 남고 그 단계는 「중단」(실패와 가름 · ④)', f.st('regression').status);
  c = await f.approve('regression');
  check(!c.ok, '「중단」 단계 → 승인 못 함', why(f, 'regression', c));
  await f.run('regression', AROUND);
  check(f.st('regression').status === 'pass', '「중단」 단계를 다시 → 돎', f.st('regression').status);
  await old.refresh();
  check(Object.values(old.r.gates || {}).length === 6 && Object.values(old.r.gates).every(v => v === 'human'), '승인 방식이 없는 옛 기록 → 전부 사람으로 읽음', gatesOf(old));
  await noPerf.refresh();
  const np0 = (noPerf.r.checks || {}).perf;   // 화면(index.html 의 검사 표)이 r.checks[k].need 를 읽는다 — 빠진 열쇠면 그 줄에서 죽는다
  c = await noPerf.approve('critical');
  check(!!np0 && np0.need === null && c.ok && noPerf.st('critical').approved && (noPerf.r.checks.perf || {}).need === true, '[perf] 검사 칸에 perf 열쇠가 없는 옛 기록 → 읽을 때 perf 칸을 미결로 채움 · 서버가 안 죽고 verify 로 판정해 승인', `읽은 perf 칸 ${JSON.stringify(np0)} · ${c.status} · ${c.ok ? '' : c.body.error}`);

  await down();
  console.log(`== pipeline_selftest ${total - bad}/${total}`);
  process.exit(bad ? 1 : 0);
})().catch(e => { console.error(e); if (server) server.kill(); process.exit(1); });
