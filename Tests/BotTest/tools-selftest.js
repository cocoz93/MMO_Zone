'use strict';
// 공정 도구 자체 시험 — 실행기와 변이 도구에 가짜 빌드 · 가짜 ctest 결과를 물려, 통과하면 안 되는 입력이 통과하지 않는지 본다
//   쓰는 법: node Tests/BotTest/tools-selftest.js            몇 초 · 서버와 DB 를 안 건드린다
//            --tools <폴더>   다른 판의 run-bot-tests.js · mutate.js 로(고치기 전 판과 견줄 때)
//   도구를 고칠 때마다 돌린다. 종료 값 = 안 맞는 칸이 있으면 1
const fs = require('fs');
const os = require('os');
const path = require('path');
const { spawnSync, spawn } = require('child_process');

const args = process.argv.slice(2);
const TOOLS = path.resolve(args.includes('--tools') ? args[args.indexOf('--tools') + 1] : __dirname);
const WORK = fs.mkdtempSync(path.join(os.tmpdir(), 'bot-tools-selftest-'));
let total = 0, bad = 0, seq = 0;
const check = (ok, text) => { total++; if (!ok) bad++; console.log((ok ? '[ok]   ' : '[FAIL] ') + text); };

// 가짜 리포 하나 — 도구가 제 위치에서 뿌리를 찾으므로 Tests/BotTest 에 복사해 넣는다
const ZONE = 'MMOServer/a.cpp', SHARED = 'ServerCommon/b.h';
const ZONE_TEXT = 'int A(int x)\r\n{\r\n    if (x == 1)\r\n        return 2;\r\n    return x;\r\n}\r\n';
const SHARED_TEXT = 'inline bool B(int x) { return x == 3; }\r\n';
function repo() {
  const root = path.join(WORK, 'r' + (++seq));
  const tools = path.join(root, 'Tests', 'BotTest');
  for (const d of [tools, 'MMOServer', 'ServerCommon', 'build-vs', 'Run/bin']) fs.mkdirSync(path.isAbsolute(d) ? d : path.join(root, d), { recursive: true });
  for (const f of ['run-bot-tests.js', 'mutate.js', 'bot-tool-common.js', 'required-tests.json']) if (fs.existsSync(path.join(TOOLS, f))) fs.copyFileSync(path.join(TOOLS, f), path.join(tools, f));
  fs.writeFileSync(path.join(root, '.gitignore'), 'build-vs/\n');
  fs.writeFileSync(path.join(root, ZONE), ZONE_TEXT);
  fs.writeFileSync(path.join(root, SHARED), SHARED_TEXT);
  for (const a of [['init', '-q'], ['add', '-A'], ['-c', 'user.name=t', '-c', 'user.email=t@t', '-c', 'commit.gpgsign=false', 'commit', '-qm', 't']]) spawnSync('git', a, { cwd: root });
  fs.mkdirSync(path.join(root, 'tmp'));
  fs.appendFileSync(path.join(root, '.git', 'info', 'exclude'), 'tmp/\nplan.json*\n');
  return root;
}
function runTool(root, tool, argv, plan) {
  const planFile = path.join(root, 'plan.json');
  fs.writeFileSync(planFile, JSON.stringify(Object.assign({ root, sources: [ZONE, SHARED], clean: { [ZONE]: ZONE_TEXT, [SHARED]: SHARED_TEXT }, cleanRun: { exit: 0 } }, plan)));
  const env = Object.assign({}, process.env, { FAKE_PLAN: planFile, TEMP: path.join(root, 'tmp'), TMP: path.join(root, 'tmp') });   // 잠금이 진짜 실행과 안 겹치게
  const r = spawnSync(process.execPath, ['-r', path.join(__dirname, 'tools-selftest-fake.js'), path.join(root, 'Tests', 'BotTest', tool), ...argv], { cwd: root, env, encoding: 'utf8' });
  const st = planFile + '.state';
  return { exit: r.status, text: (r.stdout || '') + (r.stderr || ''), state: fs.existsSync(st) ? JSON.parse(fs.readFileSync(st, 'utf8')) : null };
}
const show = r => ` (끝 코드 ${r.exit})`;
const okOut = (n, c = 3, extra = '') => `[ok]   칸 하나\n${extra}== ${n} ${c}/${c}`;
const req = JSON.parse(fs.readFileSync(path.join(__dirname, 'required-tests.json'), 'utf8'));
const CRIT = req.critical;
const allOk = CRIT.map(n => ({ name: n, out: okOut(n) }));
const runner = (plan, argv = ['--only', 'critical', '--no-clients']) => runTool(repo(), 'run-bot-tests.js', argv, Object.assign({ lists: [CRIT] }, plan));

// ── 실행기
{
  let r = runner({ cases: allOk });
  check(r.exit === 0, '실행기 · 여덟 다 성공 → 통과' + show(r));
  r = runner({ cases: [...allOk.slice(0, 7), { name: CRIT[7], fail: true, out: `[FAIL] 칸\n== ${CRIT[7]} 2/3` }, { name: 'bot_extra', out: okOut('bot_extra') }] });
  check(r.exit !== 0, '실행기 · 하나 실패 + 목록에 없는 하나 성공(개수는 같음) → 실패' + show(r));
  r = runner({ cases: [...allOk.slice(0, 7), { name: CRIT[0], out: okOut(CRIT[0]) }] });
  check(r.exit !== 0, '실행기 · 하나 빠지고 다른 하나가 두 번 → 실패' + show(r));
  r = runner({ cases: [...allOk, { name: CRIT[0], fail: true, out: 'x' }] });
  check(r.exit !== 0, '실행기 · 같은 이름이 성공과 실패로 두 번 → 실패' + show(r));
  r = runner({ cases: [...allOk.slice(0, 7), { name: CRIT[7], skip: true }] });
  check(r.exit !== 0, '실행기 · 건너뛴 테스트 → 실패' + show(r));
  r = runner({ cases: allOk, ctestExit: 8 });
  check(r.exit !== 0, '실행기 · 결과는 다 성공인데 ctest 끝 코드가 실패 → 실패' + show(r));
  r = runner({ lists: [CRIT.slice(0, 7)], cases: allOk.slice(0, 7) });
  check(r.exit !== 0 && r.text.includes(CRIT[7]), '실행기 · 있어야 할 테스트가 등록에서 빠짐 → 실패' + show(r));
  r = runner({ cases: [...allOk.slice(0, 7), { name: CRIT[7], out: `== ${CRIT[7]} 0/0` }] });
  check(r.exit !== 0, '실행기 · 검사 칸 0개로 성공 → 실패' + show(r));
  r = runner({ lists: [CRIT.slice(0, 7), CRIT], cases: allOk });
  check(r.exit === 0 && r.state.log.filter(l => l.build).length === 2, '실행기 · 빌드하면서 새 테스트가 등록됨 → 새 목록으로 다시 짓고 여덟을 다 봄' + show(r));
  r = runner({ cases: allOk, editDuringBuild: { at: 0, file: ZONE, text: 'int A;\r\n' } });
  check(r.exit !== 0, '실행기 · 도는 중에 소스가 바뀜 → 실패' + show(r));
}
// ── 실행기 — 테스트 하나(공정의 「테스트」 · 「구현」 단계)
{
  const one = (c, extra) => runner({ lists: [['bot_mail']], cases: [c] }, ['--test', 'bot_mail', '--no-clients', ...extra]);
  const F = ['--cell', '창고에 넣기', '--expect', 'fail'];
  let r = one({ name: 'bot_mail', fail: true, out: '[ok]   기동\n[FAIL] 창고에 넣기 — 답 없음\n== bot_mail 1/2' }, F);
  check(r.exit === 0, '하나 · 적어 둔 칸이 [FAIL] → 구현 전 실패로 인정' + show(r));
  r = one({ name: 'bot_mail', fail: true, out: '[FAIL] 서버 기동\n== bot_mail 0/1' }, F);
  check(r.exit !== 0, '하나 · 서버 기동 실패 → 구현 전 실패로 인정 안 함' + show(r));
  r = one({ name: 'bot_mail', fail: true, out: '[FAIL] 창고에 넣기' }, F);
  check(r.exit !== 0, '하나 · 끝줄 없이 끝남(시간 초과) → 인정 안 함' + show(r));
  r = one({ name: 'bot_mail', fail: true, out: '[ok]   창고에 넣기\n[FAIL] 딴 칸\n== bot_mail 1/2' }, F);
  check(r.exit !== 0, '하나 · 다른 칸이 실패 → 인정 안 함' + show(r));
  r = one({ name: 'bot_mail', out: '[ok]   창고에 넣기\n== bot_mail 1/1' }, F);
  check(r.exit !== 0, '하나 · 구현 전인데 통과 → 인정 안 함' + show(r));
  r = one({ name: 'bot_mail', out: '[ok]   창고에 넣기\n== bot_mail 1/1' }, ['--cell', '창고에 넣기']);
  check(r.exit === 0, '하나 · 구현 뒤 같은 칸이 [ok] → 통과' + show(r));
  r = one({ name: 'bot_mail', out: '[ok]   딴 칸\n== bot_mail 1/1' }, ['--cell', '창고에 넣기']);
  check(r.exit !== 0, '하나 · 구현 뒤 그 칸이 안 나옴 → 실패' + show(r));
  r = runner({ lists: [[]], cases: [] }, ['--test', 'bot_nope', '--no-clients']);
  check(r.exit === 2, '하나 · 없는 테스트 이름 → 시작 안 함' + show(r));

  // 반복(--repeat 3 · 4-D) — 판마다 판정해 한 번이라도 다르면 「흔들림」. 결과를 마지막 판만 보면 셋째 · 넷째 칸이 통과로 바뀐다
  const reps = (list, extra) => runner({ lists: [['bot_mail']], caseRuns: list.map(c => [c]) }, ['--test', 'bot_mail', '--no-clients', '--repeat', '3', ...extra]);
  const P = { name: 'bot_mail', out: '[ok]   창고에 넣기\n== bot_mail 1/1' };
  const X = { name: 'bot_mail', fail: true, out: '[ok]   기동\n[FAIL] 창고에 넣기 — 답 없음\n== bot_mail 1/2' };
  const AFTER = ['--cell', '창고에 넣기'];
  r = reps([P, P, P], AFTER);
  check(r.exit === 0 && r.state.runs === 3, `반복 · 구현 뒤 세 판 다 통과 → 통과 · ctest ${r.state && r.state.runs}번` + show(r));
  r = reps([P, P, X], AFTER);
  check(r.exit !== 0 && r.text.includes('흔들림'), '반복 · 구현 뒤 통과 · 통과 · 실패 → 「흔들림」으로 실패' + show(r));
  r = reps([X, P, P], AFTER);
  check(r.exit !== 0 && r.text.includes('흔들림'), '반복 · 구현 뒤 실패 · 통과 · 통과 → 「흔들림」으로 실패' + show(r));
  r = reps([X, X, P], F);
  check(r.exit !== 0 && r.text.includes('흔들림'), '반복 · 구현 전 실패 · 실패 · 통과(적어 둔 칸이 셋째에 [ok]) → 「흔들림」으로 실패' + show(r));

  // 묶음 반복(12-17 조각 9 — 공정의 QA · 주요 단계) — 흔들림은 시험마다 센다
  const crit = runs => runner({ caseRuns: runs }, ['--only', 'critical', '--no-clients', '--repeat', '3']);
  const failOne = n => allOk.map(c => (c.name === n ? { name: n, fail: true, out: `[FAIL] 칸\n== ${n} 2/3` } : c));
  r = crit([allOk, allOk, allOk]);
  check(r.exit === 0 && r.state.runs === 3, `묶음 반복 · 주요 세 판 다 통과 → 통과 · ctest ${r.state && r.state.runs}번` + show(r));
  r = crit([allOk, failOne(CRIT[3]), allOk]);
  check(r.exit !== 0 && r.text.includes(`흔들림 — ${CRIT[3]} 3번 중 통과 2번 · 실패 1번`), '묶음 반복 · 한 시험만 둘째 판에 실패 → 그 시험 이름으로 「흔들림」' + show(r));
  r = crit([failOne(CRIT[0]), failOne(CRIT[1]), failOne(CRIT[2])]);
  check(r.exit !== 0 && [0, 1, 2].every(i => r.text.includes(`흔들림 — ${CRIT[i]} 3번 중 통과 2번`)), '묶음 반복 · 판마다 다른 시험이 실패(이긴 판 0) → 셋 다 이름으로 「흔들림」' + show(r));
  r = crit([failOne(CRIT[0]), failOne(CRIT[0]), failOne(CRIT[0])]);
  check(r.exit !== 0 && !r.text.includes('흔들림'), '묶음 반복 · 같은 시험이 세 판 다 실패 → 실패(흔들림 아님)' + show(r));
  r = runner({ cases: allOk }, ['--only', 'critical', '--no-clients', '--repeat', '11']);
  check(r.exit === 2, '반복 · 판 수가 상한(10) 넘음 → 시작 안 함' + show(r));
}
// ── 변이 도구
const FAIL_RUN = { exit: 8, out: '[FAIL] 칸 하나' }, OK_RUN = { exit: 0 };
const mutate = (plan, argv = ['--files', `${ZONE},${SHARED}`, '--max', '3'], root = repo()) => Object.assign(runTool(root, 'mutate.js', ['--test', 'bot_mail', ...argv], plan), { root });
const pendingOf = root => path.join(root, 'build-vs', 'mutate-results', 'pending.json');
const same = root => fs.readFileSync(path.join(root, ZONE), 'utf8') === ZONE_TEXT && fs.readFileSync(path.join(root, SHARED), 'utf8') === SHARED_TEXT;
{
  let r = mutate({ dirtyRuns: [FAIL_RUN] });
  check(r.exit === 0 && same(r.root), '변이 · 원본 통과 + 심은 것마다 실패 → 전부 잡음 · 소스 원래대로' + show(r));
  r = mutate({ cleanRun: FAIL_RUN, dirtyRuns: [FAIL_RUN] });
  check(r.exit !== 0 && same(r.root), '변이 · 원본부터 실패 → 미검증' + show(r));
  r = mutate({ dirtyBuildOk: 0, dirtyRuns: [OK_RUN] });
  check(r.exit !== 0 && same(r.root), '변이 · 심은 것이 전부 빌드 실패 → 미검증' + show(r));
  r = mutate({ dirtyBuildOk: 1, dirtyRuns: [FAIL_RUN] });
  check(r.exit !== 0, '변이 · 하나만 세어짐 → 미검증' + show(r));
  r = mutate({ dirtyRuns: [OK_RUN] }, ['--files', `${ZONE}:1-2`]);
  check(r.exit !== 0, '변이 · 심을 자리 0 → 미검증' + show(r));
  r = mutate({ dirtyRuns: [FAIL_RUN, OK_RUN] });
  check(r.exit === 1, '변이 · 하나를 못 잡음 → 실패' + show(r));
  { // --base 는 커밋 안 한 새 서버 파일도 줄 전부를 후보로(12-17 공정 구멍 ⑥ — git diff 가 추적 안 하는 파일을 안 보여 줘 구현 단계가 만든 새 파일이 빠졌다). 서버 밖 새 파일은 안 넣는다
    const root = repo();
    fs.writeFileSync(path.join(root, 'MMOServer', 'Fresh.cpp'), 'inline bool F(int x) { return x == 4; }\r\n');
    fs.mkdirSync(path.join(root, 'Tests', 'Bot2'), { recursive: true });
    fs.writeFileSync(path.join(root, 'Tests', 'Bot2', 'Skip.cpp'), 'inline bool S(int x) { return x == 5; }\r\n');
    r = mutate({ dirtyRuns: [OK_RUN] }, ['--base', 'HEAD', '--list'], root);
    check(r.exit === 0 && /커밋 안 한 새 서버 파일 1개/.test(r.text) && /MMOServer\/Fresh\.cpp:1 /.test(r.text) && !/Skip\.cpp/.test(r.text), '변이 · --base 에 커밋 안 한 새 서버 파일 → 줄 전부를 후보로 · 서버 밖 새 파일은 뺌' + show(r) + ' ' + ((r.text.match(/커밋 안 한[^\n]*/) || [''])[0]));
  }

  // 공용 코드에 심은 결함이 다음 차례에 다른 서버 exe 로 남지 않나 — 시험할 때마다 서버 넷이 지어진 소스를 본다
  let sawShared = false, stale = 0;
  for (const seed of ['1', '2', '3', '4', '5']) {
    r = mutate({ dirtyRuns: [FAIL_RUN] }, ['--files', `${ZONE},${SHARED}`, '--max', '6', '--seed', seed]);
    for (const l of r.state.log.filter(l => l.test)) {
      const built = Object.entries(l.exes).filter(([t]) => t !== 'bot_mail');
      const dirty = new Set(built.flatMap(([, src]) => Object.entries(src).filter(([f, text]) => text !== (f === ZONE ? ZONE_TEXT : SHARED_TEXT)).map(([f, text]) => f + text)));
      if ([...dirty].some(d => d.startsWith(SHARED))) sawShared = true;
      if (dirty.size > 1) stale++;
    }
  }
  check(sawShared && stale === 0, `변이 · 시험할 때 서버 exe 에 든 결함은 하나뿐 (둘 이상 섞인 시험 ${stale}번)`);

  // 도중에 죽은 뒤 — 심은 그대로면 되돌리고, 사람이 고쳤으면 안 덮는다
  const crash = () => { const root = repo(); const r0 = mutate({ dirtyRuns: [FAIL_RUN], editDuringBuild: { at: 1, file: ZONE, text: 'int Human;\r\n' } }, ['--files', ZONE, '--max', '3'], root); return { root, r0 }; };
  let { root, r0 } = crash();
  check(r0.exit === 4 && fs.readFileSync(path.join(root, ZONE), 'utf8') === 'int Human;\r\n', '변이 · 도는 중에 사람이 고침 → 멈추고 고친 내용이 남음' + show(r0));
  r = mutate({ dirtyRuns: [FAIL_RUN] }, ['--files', ZONE, '--max', '3'], root);
  check(r.exit === 4 && fs.readFileSync(path.join(root, ZONE), 'utf8') === 'int Human;\r\n', '변이 · 그 뒤 다시 실행 → 여전히 안 덮음' + show(r));

  const plant = () => {   // 심은 채 죽은 상태를 손으로 만든다(옛 판 기록 꼴도 같이 읽힌다)
    const rt = repo(), dir = path.join(rt, 'build-vs', 'mutate-results', 'orig');
    fs.mkdirSync(dir, { recursive: true });
    const mutant = ZONE_TEXT.replace('==', '!=');
    fs.writeFileSync(path.join(dir, 'MMOServer__a.cpp'), ZONE_TEXT);
    fs.writeFileSync(path.join(rt, ZONE), mutant);
    fs.writeFileSync(pendingOf(rt), JSON.stringify({ file: ZONE, saved: 'MMOServer__a.cpp', line: 3, op: 'x', mutantSha: require('crypto').createHash('sha256').update(mutant).digest('hex').slice(0, 12) }));
    return { rt, mutant };
  };
  let p = plant();
  r = mutate({ dirtyRuns: [OK_RUN] }, ['--files', ZONE, '--list'], p.rt);
  check(r.exit === 0 && fs.readFileSync(path.join(p.rt, ZONE), 'utf8') === p.mutant && fs.existsSync(pendingOf(p.rt)), '변이 · 결함이 남은 채 --list → 파일을 안 건드림' + show(r));
  r = runTool(p.rt, 'run-bot-tests.js', ['--only', 'critical', '--no-clients'], { lists: [CRIT], cases: allOk });
  check(r.exit !== 0, '실행기 · 소스에 심은 결함이 남아 있음 → 시작 안 함' + show(r));
  r = mutate({ dirtyRuns: [FAIL_RUN] }, ['--files', ZONE, '--max', '2'], p.rt);
  check(r.exit === 0 && same(p.rt) && !fs.existsSync(pendingOf(p.rt)), '변이 · 심은 그대로 남아 있음 → 되돌리고 이어서 돎' + show(r));
}
// ── 잠금 — 둘이 같이 돌면 둘째가 바로 거절된다 · 죽은 주인의 잠금은 풀린다
{
  const root = repo(), lock = path.join(root, 'tmp', 'mmo-bot-run.lock');
  const live = spawn(process.execPath, ['-e', 'setTimeout(()=>{},60000)'], { stdio: 'ignore' });
  fs.writeFileSync(lock, JSON.stringify({ pid: live.pid, what: '첫째' }));
  let r = runTool(root, 'run-bot-tests.js', ['--only', 'critical', '--no-clients'], { lists: [CRIT], cases: allOk });
  check(r.exit === 6 && !(r.state && r.state.log.length), '잠금 · 다른 실행이 쥐고 있음 → 실행기 거절 · 빌드 안 함' + show(r));
  r = mutate({ dirtyRuns: [FAIL_RUN] }, undefined, root);
  check(r.exit === 6 && same(root), '잠금 · 다른 실행이 쥐고 있음 → 변이 도구 거절 · 소스 안 건드림' + show(r));
  live.kill();
  live.on('exit', () => {
    r = runTool(root, 'run-bot-tests.js', ['--only', 'critical', '--no-clients'], { lists: [CRIT], cases: allOk });
    check(r.exit === 0 && !fs.existsSync(lock), '잠금 · 주인이 죽은 잠금 → 풀고 돎 · 끝나면 지움' + show(r));
    console.log(`== tools_selftest ${total - bad}/${total}`);
    process.exit(bad ? 1 : 0);
  });
}
