'use strict';
// 성능 공정 자체 시험 — 프로세스를 띄우는 무거운 시험(표적 · 판)은 answer-test.js, 여기는 몸통의 순수한 부분을 본다
//   쓰는 법: node Tools/PerfPipeline/selftest.js [--only <묶음 이름 일부>]    수 초 · 리포의 추적 파일을 안 건드린다(임시 폴더만)
//   끝줄 = 「== perf_selftest n/n」 · 안 맞는 칸이 있으면 종료 1
//   묶음: 약속 검사(조각 1) · 자기 지문(조각 1) · 잠금 T17(조각 4) · 관문(조각 5) · 판정기(조각 6) · 결과 같음(조각 8) · 원인 찾기(조각 9) · 수정기(조각 10) · 한 바퀴(조각 11) · 동시성 관문(조각 12) · 반복 · 장시간(조각 13) · 결과 폴더 · 디스크 여유(묶음 5 수리) — 그 뒤 조각도 여기에 묶음을 더한다
//   시작 전 디스크 여유가 runs.minFreeMB 아래면 종료 2(lib/runs.js) · 판정기의 나눠 확인 파일(selftest/judge-split-<시각>.json)은 최근 runs.keep 개만
const fs = require('fs');
const os = require('os');
const path = require('path');
const { spawnSync } = require('child_process');

const args = process.argv.slice(2);
const ONLY = args.includes('--only') ? args[args.indexOf('--only') + 1] : null;
const TOOL = __dirname;
const PERF = path.join(TOOL, 'perf.js');
const { repoRoot, EXIT } = require('./lib/paths');
const { KEYS, PROMISES } = require('./lib/adapter');
const { perfHash, sourceHash, dirHash } = require('./lib/srchash');
const RUNS = require('./lib/runs');

// 디스크 여유 — 임시 폴더 · 나눠 확인 파일을 쓰기 전에. 모자라면 드라이브 · 여유 MB 를 찍고 종료 2
{ const g = RUNS.diskGate({ what: '자체 시험' }); if (!g.ok) { console.error(g.why); process.exit(EXIT.cannotStart); } }

const TMP = fs.mkdtempSync(path.join(os.tmpdir(), 'perf-selftest-'));
process.env.GIT_CEILING_DIRECTORIES = TMP;   // 임시 폴더 위로 올라가 남의 리포를 찾지 않게
let total = 0, bad = 0;
const check = (ok, text, note) => { total++; if (!ok) bad++; console.log((ok ? '[ok]   ' : '[FAIL] ') + text + (note ? ` (${note})` : '')); };
const put = (file, text) => { fs.mkdirSync(path.dirname(file), { recursive: true }); fs.writeFileSync(file, text); };
const perf = (argv, env) => spawnSync(process.execPath, [PERF, ...argv], { encoding: 'utf8', env: Object.assign({}, process.env, env), windowsHide: true });
const SECTIONS = [];
const section = (name, fn) => SECTIONS.push({ name, fn });

// ── 약속 검사(조각 1) — 약속 열넷의 키를 하나씩 뺀 가짜 연결부는 「약속 빠짐: <키>」 종료 2, 다 채운 것은 통과
const FULL_ADAPTER = `'use strict';
module.exports = {
  name: 'fake', workDir: 'C:/nowhere', allow: ['game/'], deny: ['core/'],
  build: () => null,
  scenes: [{ name: 'a', warmup: 0, window: 1, required: true, kind: 'synthetic' }, { name: 'b', warmup: 0, window: 1, required: false, kind: 'synthetic' }],
  run: (bundle, scene, runDir, perRun) => null, stop: () => null,
  report: () => null,
  metrics: { primary: { name: 'm', better: 'lower' }, secondary: { name: 's', better: 'lower' }, control: [], pick: () => 'm' },
  capture: () => null, sameMode: 'exact', minKinds: null, invariants: [],
  sampleTarget: () => null, selfClock: () => null,
  gateProfile: { mode: 'record', cooldown: false },
  threadedPaths: [], tsan: null,
  longrun: { scene: 'a', length: 1, memory: () => [] },
  restore: () => null,
  fixRules: [],
  ready: () => [],
};
`;
// 기대 키 — 플랜 2.3 의 표에서 옮겨 적은 독립 목록(검사 대상 adapter.js 의 목록을 쓰면 거기서 하나를 빼도 시험이 못 본다)
const PLAN_KEYS = {
  name: 1, workDir: 1, allow: 1, deny: 1, build: 2, scenes: 3, run: 4, stop: 4, report: 5, metrics: 6,
  capture: 7, sameMode: 7, minKinds: 7, invariants: 7, sampleTarget: 8, selfClock: 8, gateProfile: 9,
  threadedPaths: 10, tsan: 10, longrun: 11, restore: 12, fixRules: 13, ready: 14,
};
section('약속 검사', () => {
  const dir = path.join(TMP, 'adapters');
  put(path.join(dir, 'full.js'), FULL_ADAPTER);
  const r = perf(['adapter', '--adapter', path.join(dir, 'full.js')]);
  check(r.status === EXIT.ok && /약속 검사 통과: fake/.test(r.stdout), '다 채운 연결부 → 통과', `끝 코드 ${r.status} ${r.stderr.trim()}`);
  check(PROMISES.length === 14, '약속은 열넷', `${PROMISES.length}`);
  const same = Object.keys(PLAN_KEYS).every(k => KEYS.includes(k)) && KEYS.length === Object.keys(PLAN_KEYS).length;
  check(same, '검사기의 키 목록이 플랜 2.3 과 같음', `검사기 ${KEYS.length} · 플랜 ${Object.keys(PLAN_KEYS).length}`);
  // 키마다 빼 본다 — 약속 하나에 키가 여럿이면 키마다 따로(약속 1 은 넷 · 4 는 둘 …)
  const seenNo = new Set();
  for (const [k, no] of Object.entries(PLAN_KEYS)) {
    const f = path.join(dir, `missing-${k}.js`);
    put(f, `const a = Object.assign({}, require('./full.js')); delete a[${JSON.stringify(k)}]; module.exports = a;\n`);
    const x = perf(['adapter', '--adapter', f]);
    const named = x.stderr.split(/\r?\n/).some(l => l.startsWith(`약속 빠짐: ${k} (약속 ${no} `));
    if (x.status === EXIT.cannotStart && named) seenNo.add(no);
    check(x.status === EXIT.cannotStart && named, `약속 ${no} 의 ${k} 를 뺌 → 「약속 빠짐: ${k}」 종료 2`, `끝 코드 ${x.status} · ${x.stderr.trim().split(/\r?\n/)[0] || '출력 없음'}`);
  }
  check(seenNo.size === 14, '약속 열넷이 전부 한 번 이상 「빠짐」으로 걸림', `${seenNo.size}/14`);
  // 꼴이 틀린 것 — 있는데 쓸 수 없는 값
  const wrong = [
    ['sameMode', "'bytes'", '약속 틀림: sameMode'],
    ['scenes', '[]', '약속 틀림: scenes'],
    ['gateProfile', "{ mode: 'loose', cooldown: false }", '약속 틀림: gateProfile'],
    ['minKinds', 'null', '약속 틀림: minKinds', "a.sameMode = 'counts';"],
    ['run', '(bundle, scene, runDir) => null', '약속 틀림: run — 판 인자(넷째 매개변수)를 받지 않음'],
    ['run', '(bundle, scene, runDir, perRun = {}) => null', '약속 틀림: run — 판 인자(넷째 매개변수)를 받지 않음'],
  ];
  for (const [k, v, want, extra = ''] of wrong) {
    const f = path.join(dir, `wrong-${k}-${v.length}.js`);
    put(f, `const a = Object.assign({}, require('./full.js')); a[${JSON.stringify(k)}] = ${v}; ${extra} module.exports = a;\n`);
    const x = perf(['adapter', '--adapter', f]);
    check(x.status === EXIT.cannotStart && x.stderr.includes(want), `${k} = ${v}${extra ? ' (counts 방식)' : ''} → 「${want}」 종료 2`, `끝 코드 ${x.status} · ${x.stderr.trim().split(/\r?\n/)[0] || '출력 없음'}`);
  }
  const none = perf(['adapter', '--adapter', path.join(dir, 'no-such.js')]);
  check(none.status === EXIT.cannotStart && /연결부를 못 찾음/.test(none.stderr), '없는 연결부 파일 → 「연결부를 못 찾음」 종료 2', `끝 코드 ${none.status}`);
  const later = perf(['nosuch', '--adapter', path.join(dir, 'full.js')]);
  check(later.status === EXIT.cannotStart && /모르는 명령: nosuch/.test(later.stderr), '모르는 명령 → 종료 2 와 그 이름(조각 17 뒤 아직 안 붙은 명령은 없음)', `끝 코드 ${later.status}`);
});

// ── 자기 지문(조각 1) — git 이 실패하는 폴더 · 파일 0개 · 필수 경로 빠짐 · CMakeLists.txt 에 표식 줄 없음 → 전부 「지문 읽기 실패」(값을 내지 않음)
const GIT_ID = ['-c', 'user.name=t', '-c', 'user.email=t@t', '-c', 'commit.gpgsign=false'];
function fakeRepo(name, files, { git = true } = {}) {
  const root = path.join(TMP, 'repo-' + name);
  put(path.join(root, 'Tests', 'BotTest', 'bot-tool-common.js'), fs.readFileSync(path.join(repoRoot(), 'Tests', 'BotTest', 'bot-tool-common.js')));
  for (const [f, text] of Object.entries(files)) put(path.join(root, f), text);
  if (git) for (const a of [['init', '-q'], ['add', '-A'], [...GIT_ID, 'commit', '-qm', 't']]) spawnSync('git', a, { cwd: root });
  return root;
}
const CMAKE_OK = 'project(x)\r\nadd_executable(a MMOServer/a.cpp)\r\nif(WIN32)\r\n    enable_testing()\r\n    add_bot_test(bot_a a.cpp "")\r\nendif()\r\n';
section('자기 지문', () => {
  const HEX = /\b[0-9a-f]{12}\b/;
  const cases = [
    ['git 이 실패하는 폴더', fakeRepo('nogit', { 'MMOServer/a.cpp': 'int a;\n', 'CMakeLists.txt': CMAKE_OK }, { git: false }), /git ls-files 끝 코드/],
    ['파일 0개', fakeRepo('empty', { '.gitignore': '*.tmp\n', 'MMOServer/x.tmp': 'x' }), /파일이 0개/],
    ['필수 경로 빠짐', fakeRepo('noreq', { 'Shared/a.h': 'int a;\n', 'CMakeLists.txt': CMAKE_OK }), /필수 경로가 목록에 없음: MMOServer/],
    ['CMakeLists.txt 에 표식 줄 없음', fakeRepo('nomarker', { 'MMOServer/a.cpp': 'int a;\n', 'CMakeLists.txt': 'project(x)\r\n# enable_testing() 은 주석이라 표식이 아님\r\n' }), /표식 줄/],
  ];
  for (const [what, root, want] of cases) {
    const r = perfHash(root);
    check(r.ok === false && !('hash' in r) && want.test(r.why), `${what} → 「지문 읽기 실패」 · 값 없음`, r.why || JSON.stringify(r));
    const x = perf(['hash', '--root', root]);
    check(x.status === EXIT.hashFail && /지문 읽기 실패/.test(x.stderr) && !HEX.test(x.stdout + x.stderr.replace(/repo-[^\s)]*/g, '')), `${what} → perf.js hash 종료 3 · 값을 안 찍음`, `끝 코드 ${x.status}`);
  }
  const gone = sourceHash(path.join(TMP, 'no-such-dir'), { dirs: ['a'] });
  check(gone.ok === false && !('hash' in gone), '없는 폴더 → 「지문 읽기 실패」', gone.why);

  // 맞는 리포 — 값이 나오고, 같은 내용이면 같고, 서버 소스 · 표식 앞이 바뀌면 달라지고, Tests · 표식 뒤는 안 센다
  const good = fakeRepo('good', { 'MMOServer/a.cpp': 'int a;\n', 'CMakeLists.txt': CMAKE_OK, 'Tests/BotTest/x.cpp': 'int t;\n' });
  const h0 = perfHash(good);
  check(h0.ok && HEX.test(h0.hash), '맞는 리포 → 12자리 값', JSON.stringify(h0));
  check(perfHash(good).hash === h0.hash, '같은 내용이면 같은 값');
  put(path.join(good, 'Tests', 'BotTest', 'x.cpp'), 'int t2;\n');
  check(perfHash(good).hash === h0.hash, 'Tests 만 바뀜 → 같은 값(컨텐츠마다 바뀌는 자리)');
  put(path.join(good, 'CMakeLists.txt'), CMAKE_OK + 'add_bot_test(bot_b b.cpp "")\r\n');
  check(perfHash(good).hash === h0.hash, '표식 줄 뒤만 바뀜 → 같은 값');
  put(path.join(good, 'CMakeLists.txt'), CMAKE_OK.replace('project(x)', 'project(y)'));
  const h1 = perfHash(good);
  check(h1.ok && h1.hash !== h0.hash, '표식 줄 앞이 바뀜 → 다른 값');
  put(path.join(good, 'CMakeLists.txt'), CMAKE_OK);
  put(path.join(good, 'MMOServer', 'a.cpp'), 'int a2;\n');
  const h2 = perfHash(good);
  check(h2.ok && h2.hash !== h0.hash, '서버 소스가 바뀜 → 다른 값');
  put(path.join(good, 'MMOServer', 'b.cpp'), 'int b;\n');   // 추적 안 된 새 파일도 센다(커밋 전 작업)
  check(perfHash(good).hash !== h2.hash, '추적 안 된 새 서버 파일 → 다른 값');

  // git 밖 폴더(작업 사본)의 지문
  const loose = path.join(TMP, 'loose');
  check(dirHash(loose).ok === false, '없는 작업 폴더 → 실패');
  fs.mkdirSync(loose, { recursive: true });
  check(dirHash(loose).ok === false && /파일이 0개/.test(dirHash(loose).why), '빈 작업 폴더 → 실패(파일 0개)');
  put(path.join(loose, 'a', 'b.cpp'), 'x');
  const d0 = dirHash(loose);
  put(path.join(loose, 'a', 'b.cpp'), 'y');
  check(d0.ok && dirHash(loose).ok && dirHash(loose).hash !== d0.hash, '작업 폴더 내용이 바뀜 → 다른 값');

  // 진짜 리포 — 값이 나오는가(조각 17 의 기계 「해당 없음」이 기대는 값)
  const real = perfHash(repoRoot());
  check(real.ok && HEX.test(real.hash) && real.files > 100, `이 리포의 성능 지문이 나옴`, real.ok ? `${real.hash} · 파일 ${real.files}개` : real.why);
});

// ── 잴 리포 따로 지정(12-20) — --repo 로 준 리포에서 소스 지문 · 결과 폴더를, 공정이 든 리포(도구 자리)에서 차단 부품 · 표본 도구를 찾나
//   잴 리포 = 컨텐츠 공정 · 봇 시험 폴더가 없는 git 리포(실제로 붙일 서버의 모양). 도구 자리 = 표식을 심은 가짜 리포(PERF_REPO_ROOT)
//   두 자리를 뒤바꾸면 걸리게 — 차단 부품은 도구 자리에만, 소스는 잴 리포에만 둔다
section('잴 리포', async () => {
  const { measureOne } = require('./lib/measure');
  const { unitOf } = require('./lib/loadref');
  const tool = path.join(TMP, 'repo-tool'), target = path.join(TMP, 'repo-target');
  put(path.join(tool, 'Tools', 'Pipeline', 'guard.js'), "module.exports = { wrap: (def, root) => { throw new Error('도구자리표식 뿌리=' + root); } };");
  put(path.join(tool, 'Tools', 'Pipeline', 'pipeline.json'), '{}');
  put(path.join(tool, 'Tests', 'BotTest', 'bot-tool-common.js'), fs.readFileSync(path.join(repoRoot(), 'Tests', 'BotTest', 'bot-tool-common.js')));
  put(path.join(target, 'server', 'a.cpp'), 'int a = 1;\n'); put(path.join(target, 'docs', 'note.md'), 'x\n');
  const git = a => spawnSync('git', ['-c', 'user.name=t', '-c', 'user.email=t@t', '-c', 'core.autocrlf=false', ...a], { cwd: target, encoding: 'utf8', windowsHide: true });
  git(['init', '-q']); git(['add', '-A']); git(['commit', '-q', '-m', 'init']);
  const ad = path.join(TMP, 'repo-adapter.js');
  const body = extra => FULL_ADAPTER.replace("module.exports = {", "module.exports.create = ctx => ({").replace(/\};\s*$/, '});\n')
    .replace("name: 'fake'", "name: 'r=' + ctx.root").replace("workDir: 'C:/nowhere'", 'workDir: ctx.root').replace("ready: () => []", "ready: () => ['멈춤표식']" + extra);
  put(ad, body(", source: { dirs: ['server'] }"));
  const env = { PERF_REPO_ROOT: tool };
  const out = x => `${x.status} · ${(x.stdout + x.stderr).trim().split(/\r?\n/).pop()}`;

  const src = { dirs: ['server'] };
  const h0 = perfHash(target, src);
  put(path.join(target, 'docs', 'note.md'), 'y\n');
  const h1 = perfHash(target, src);
  put(path.join(target, 'server', 'a.cpp'), 'int a = 2;\n');
  const h2 = perfHash(target, src);
  check(h0.ok && h0.files === 1 && h0.hash === h1.hash && h2.ok && h2.hash !== h0.hash, '연결부가 적은 폴더만 셈 — 그 안이 바뀌면 다른 값 · 밖이 바뀌면 같은 값', `${h0.hash} · ${h1.hash} · ${h2.hash}`);
  const g = perfHash(target, { dirs: ['server', 'nodir'], required: ['server'] }), n = perfHash(target);
  check(!g.ok && /nodir/.test(g.why) && !n.ok && !('hash' in n), '적은 폴더가 하나라도 없으면 실패 · 목록도 SOURCE_DIRS 도 없으면 실패(값을 안 냄)', `${g.why} / ${n.why}`);

  let x = perf(['adapter', '--adapter', ad, '--repo', target], env);
  check(x.status === EXIT.ok && x.stdout.includes('r=' + target), '--repo → 연결부가 잴 리포를 뿌리로 받음', out(x));
  x = perf(['adapter', '--adapter', ad], env);
  check(x.status === EXIT.ok && x.stdout.includes('r=' + tool), '--repo 없음 → 공정이 든 리포 그대로', out(x));
  x = perf(['hash', '--adapter', ad, '--repo', target], env);
  check(x.status === EXIT.ok && x.stdout.includes(h2.hash), 'hash — 잴 리포를 연결부 목록으로 셈', out(x));

  // 결과 폴더는 잴 리포에 · 측정기가 판 앞뒤에 세는 지문도 잴 리포 것
  x = perf(['measure', '--adapter', ad, '--repo', target, '--scene', 'a', '--bundle', path.join(TMP, '없는묶음')], env);
  const made = d => fs.existsSync(path.join(d, 'build-vs', 'perf-runs'));
  check(x.status !== EXIT.ok && made(target) && !made(tool), '결과 폴더는 잴 리포에 생김 · 도구 자리에는 안 생김', out(x));
  const mr = path.join(TMP, 'repo-measure'); fs.mkdirSync(mr);
  const exe = path.join(mr, 'x.exe'); put(exe, 'x');
  const sha = require('crypto').createHash('sha256').update('x').digest('hex');
  const A = { name: 'f', scenes: [{ name: 's', warmup: 0, window: 1, required: true, kind: 'synthetic' }], metrics: { primary: { name: 'p', better: 'lower' }, secondary: { name: 'q', better: 'lower' }, control: [], pick: () => 'p' },
    ready: async () => [], run: async (b, s, d, p) => ({ pid: 1, command: [exe], requested: {}, done: Promise.resolve({ code: 0 }) }), stop: async () => {}, report: () => null, restore: () => {}, source: src };
  const m = await measureOne({ adapter: A, bundle: { dir: mr, hash: 'h', files: { 'x.exe': sha } }, scene: 's', runRoot: mr, root: target, perRun: { seq: 1 } });
  check(m.env.source_before && m.env.source_before.hash === h2.hash && m.env.source_after && m.env.source_after.hash === h2.hash, '판 앞뒤 소스 지문 = 잴 리포의 연결부 목록', JSON.stringify([m.outcome, m.env.source_before, m.env.source_after]));

  // 연결부가 알린 오염 — 필수 조건을 다 채워도 contaminated · 어긴 판이면 requiredFail 에 오염이 붙음(부른 쪽이 다시 잰다)
  const full = ok => ({ primary: 1, secondary: 1, passed: { n: 1 }, applied: {}, required: Object.fromEntries(['throughput', 'ticks', 'loss', 'latency'].map(k => [k, { ok }])) });
  const run1 = rep => measureOne({ adapter: Object.assign({}, A, { report: () => rep, selfClock: () => null }), bundle: { dir: mr, hash: 'h', files: { 'x.exe': sha } }, scene: 's', runRoot: mr, root: target, perRun: { seq: 1 } });
  const c0 = await run1(full(true)), c1 = await run1(Object.assign(full(true), { contaminated: '더미 밀림' })), c2 = await run1(Object.assign(full(false), { contaminated: '더미 밀림' }));
  check(c0.outcome === 'ok' && !c0.contam.length && c1.outcome === 'contaminated' && /연결부.*더미 밀림/.test(c1.why) && c2.outcome === 'requiredFail' && c2.contam.length === 1, '연결부가 알린 오염 → 다시 재는 갈래로 · 알림이 없으면 그대로', [c0, c1, c2].map(r => `${r.outcome}/${r.contam.length}`).join(' · '));

  const boom = e => measureOne({ adapter: Object.assign({}, A, { run: async () => { throw e; } }), bundle: { dir: mr, hash: 'h', files: { 'x.exe': sha } }, scene: 's', runRoot: mr, root: target, perRun: { seq: 1 } });
  const b0 = await boom(new Error('고장')), b1 = await boom(Object.assign(new Error('유휴 CPU'), { contaminated: true }));
  check(b0.outcome === 'cannotLaunch' && b1.outcome === 'contaminated' && b1.contam.length === 1, '띄우기 전 오염(e.contaminated) → 다시 재는 갈래 · 그 밖의 실패는 그대로 못 띄움', `${b0.outcome} · ${b1.outcome}`);

  // 도구 자리에서 찾나 — 차단 부품은 표식을 던지고(뿌리로는 잴 리포를 받음), 표본 도구는 도구 자리 경로로 「없음」이 난다
  const find = path.join(TMP, 'repo-find.json');
  const c = { rank: 1, function: 'm!f', phase: null, share: 0.5, self_share: 0.5, file: 'server/a.cpp', line: 1, caller: 'm!g', caller_file: 'server/a.cpp', caller_line: 1, line_verified: true };
  put(find, JSON.stringify({ kind: 'ok', label: '후보 있음', pick: c, candidates: [c] }));
  x = perf(['fix', '--adapter', ad, '--repo', target, '--find', find, '--run-root', path.join(TMP, 'repo-fixruns')], env);
  check(x.status === EXIT.cannotStart && (x.stdout + x.stderr).includes('도구자리표식 뿌리=' + target), '수정기 — 차단 부품은 도구 자리에서 · 샌드박스 뿌리는 잴 리포', out(x));
  x = perf(['find', '--adapter', ad, '--repo', target, '--scene', 'a'], env);
  check(x.status === EXIT.cannotStart && x.stderr.includes(path.join(tool, 'build-vs', 'perf-native')), '원인 찾기 — 표본 도구는 도구 자리에서 찾음', out(x));

  // 막는 갈래 — 없는 폴더 · 값 없음 · 이 리포만 보는 명령 셋
  const bads = [['adapter', '--adapter', ad, '--repo', path.join(TMP, '없는리포')], ['adapter', '--adapter', ad, '--repo'], ...['check', 'verify', 'tidy'].map(k => [k, '--repo', target])].map(a => perf(a, env));
  check(bads.every(b => b.status === EXIT.cannotStart && /--repo|잴 리포/.test(b.stderr)), '없는 폴더 · 값 없는 --repo · check · verify · tidy 에 준 --repo → 종료 2', bads.map(out).join(' / '));
  put(ad, body(", source: { dirs: [] }"));
  x = perf(['adapter', '--adapter', ad, '--repo', target], env);
  check(x.status === EXIT.cannotStart && /약속 틀림: source/.test(x.stderr), '선택 칸 source 의 꼴이 틀리면 시작을 막음', out(x));
  check(unitOf({ load: { label: '방' } }) === '방' && unitOf({ load: {} }) === '명' && unitOf({}) === '명', '부하 크기에 붙이는 말 — 연결부가 낸 것 · 없으면 「명」');
});

// ── 잠금 T17(조각 4) — 진짜 부모 · 자식 프로세스로. TEMP · TMP 를 임시 폴더로 바꿔 진짜 잠금 파일(os.tmpdir())은 안 건드린다
section('잠금', () => {
  const { botCommon } = require('./lib/paths');
  const REAL = require(botCommon()).LOCK;
  const realBefore = fs.existsSync(REAL);
  const tdir = path.join(TMP, 'lock-tmp');
  fs.mkdirSync(tdir, { recursive: true });
  const env = Object.assign({}, process.env, { TEMP: tdir, TMP: tdir });
  const parent = mode => {
    const r = spawnSync(process.execPath, [path.join(TOOL, 'test', 'lock-parent.js'), mode], { encoding: 'utf8', env, windowsHide: true, timeout: 60000 });
    try { return JSON.parse(r.stdout.trim().split('\n').pop()); } catch { return { error: `끝 코드 ${r.status} · ${r.stdout}${r.stderr}` }; }
  };
  const c = parent('control');
  check(c.child === 6 && c.holds === true, '공정이 쥔 채로 부른 자식은 잠금을 못 잡고 6 으로 끝남(인계 없음 — 대조)', JSON.stringify(c));
  const h = parent('handover');
  check(h.result && h.result.ok === true && h.result.code === 0 && h.result.attempts.length === 1 && h.holds === true, '인계 순서로 부른 자식이 잠금을 잡고 0 · 끝난 뒤 공정이 다시 쥠', JSON.stringify(h));
  const i = parent('interlope');
  check(i.result && i.result.ok === true && JSON.stringify(i.result.attempts) === '[6,0]' && i.holds === true && i.logs.some(l => /판을 못 얻음/.test(l)),
    '놓은 사이 남이 끼어들면 「판을 못 얻음」을 적고 다시 해서 0', JSON.stringify(i));
  const f = parent('foreign');
  check(f.blocked === true && f.released === false && f.stillThere === true, '남이 쥔 잠금 — 잡기가 막히고 놓기가 남의 파일을 안 지움', JSON.stringify(f));
  const tlock = path.join(tdir, path.basename(REAL));
  try { fs.unlinkSync(tlock); } catch { /* foreign 이 남긴 것 — 없으면 그만 */ }
  check(fs.readdirSync(tdir).length === 0, '부모 · 자식이 끝난 뒤 임시 잠금 자리가 빔(제 잠금은 스스로 놓음)', fs.readdirSync(tdir).join(' · '));
  check(fs.existsSync(REAL) === realBefore && tlock !== REAL, '진짜 잠금 파일은 그대로', REAL);
});

// ── 관문(조각 5) — 가짜 PC 값으로 4.1 의 검사 여덟(유휴 · 가동 시간 · 잔열 · 전원 · 업데이트 서비스 · 판 도중 소스 · 판 도중 업데이트 기록 · 잠금)을 하나씩 어긴다
//   enforce → 그 판이 버려지고 어긴 검사가 정확히 하나 적힘 · record → 안 버리고 같은 것이 적히기만. 진짜 값 읽기는 숫자가 나오고 바쁜 고리에 오르는지
section('관문', async () => {
  const gate = require('./lib/gate');
  const ROWS = [
    ['idle', { default: { idle: 5 } }, 'before'],
    ['uptime', { default: { uptime: 30 } }, 'before'],
    ['power', { default: { power: '균형 조정' } }, 'before'],
    ['update', { default: { update: '돎' } }, 'before'],
    ['lock', { default: { lock: false } }, 'before'],
    ['cooldown', { default: { cooldown: 3 } }, 'after'],
    ['source', { default: { source: 'changed' } }, 'after'],
    ['updateLog', { seq: { 1: { after: { update_mark: 101 } } } }, 'after'],
  ];
  // 판 하나의 앞뒤 — 판 앞이 버리면 판 뒤는 안 간다(측정기와 같은 차례)
  const both = async (fake, mode, extra = {}) => {
    const g = gate.createGate(Object.assign({ mode, cooldown: true, reader: gate.fakeReader(fake) }, extra));
    const b = await g.before({ seq: 1 });
    if (!b.ok) return { at: 'before', r: b, b };
    const a = await g.after({ seq: 1 }, { env: { source_before: { ok: true, hash: 'x' }, source_after: { ok: true, hash: 'x' } }, before: b });
    return { at: a.ok ? 'none' : 'after', r: a, b, a };
  };
  const ctl = await both({}, 'enforce');
  check(ctl.at === 'none' && ctl.b.fails.length === 0 && ctl.a.fails.length === 0, '대조 — 가짜 값이 모두 좋으면 enforce 에서도 판 앞뒤 통과 · 어긴 것 0', JSON.stringify([ctl.b.fails, ctl.a.fails]));
  const seen = new Set();
  for (const [name, fake, at] of ROWS) {
    const e = await both(fake, 'enforce');
    const ef = e.r.fails.map(f => f.check);
    check(e.at === at && e.r.ok === false && ef.length === 1 && ef[0] === name, `enforce · ${gate.NAMES[name]} 어김 → 판 ${at === 'before' ? '앞' : '뒤'}에서 버림 · 적힌 까닭 하나(${name})`, `${e.at} · ${ef.join(',')} · ${(e.r.fails[0] || {}).why}`);
    const r = await both(fake, 'record');
    const all = [...r.b.fails, ...((r.a || {}).fails || [])].map(f => f.check);
    check(r.at === 'none' && r.b.ok && r.a.ok && all.includes(name), `record · ${gate.NAMES[name]} 어김 → 안 버리고 적기만`, all.join(','));
    if (ef.length === 1) seen.add(ef[0]);
  }
  check(seen.size === ROWS.length, '검사 여덟이 enforce 에서 각각 다른 까닭으로 걸림(까닭이 서로 안 겹침)', `${seen.size}/${ROWS.length}`);

  // 기다림 — 유휴 CPU 는 죽이지 않고 25초마다 다시 읽는다(가짜 시계). 풀리면 통과 · 끝내 안 풀리면 14번 뒤 어김
  const w = await both({ default: { idle: [5, 5, 5, 0.2, 0.2, 0.2] } }, 'enforce');
  check(w.at === 'none' && w.b.values.idle_tries === 2 && w.b.values.waited_sec === 25 && Array.isArray(w.b.values.top) && w.b.values.top.length > 0,
    '유휴 CPU 가 한 번 기다린 뒤 풀림 → 통과(2번째 · 25초 기다림 · 그동안 가장 많이 쓴 프로세스를 적음)', JSON.stringify({ tries: w.b.values.idle_tries, waited: w.b.values.waited_sec, top: w.b.values.top }));
  const cfg = require('./lib/paths').config().gate;
  const nw = await both({ default: { idle: 5 } }, 'enforce');
  check(nw.b.values.idle_tries === cfg.idleWaitMaxTries && nw.b.values.waited_sec === (cfg.idleWaitMaxTries - 1) * cfg.cooldownEverySec, `유휴 CPU 가 끝내 안 풀림 → ${cfg.idleWaitMaxTries}번 읽고 어김`, `${nw.b.values.idle_tries}번 · ${nw.b.values.waited_sec}초`);
  const rw = await both({ default: { idle: 5 } }, 'record');
  check(rw.b.values.idle_tries === 1 && rw.b.values.waited_sec === 0, 'record 는 기다리지 않음(값만 적음)', `${rw.b.values.idle_tries}번`);
  // 잔열 — 2번 연속 2.5% 미만에서 멈춤 · 한 번 떨어졌다 다시 오르면 처음부터 셈
  const c3 = await both({ default: { cooldown: [3, 2, 3, 2, 2, 9] } }, 'enforce');
  check(c3.at === 'none' && JSON.stringify(c3.a.values.cooldown) === '[3,2,3,2,2]' && c3.a.values.waited_sec === 4 * cfg.cooldownEverySec, '잔열 — 연속 2번째 2.5% 미만에서 멈춤(중간에 끊기면 처음부터 · 25초 간격)', JSON.stringify(c3.a.values.cooldown));
  const c14 = await both({ default: { cooldown: 3 } }, 'enforce');
  check(c14.a.values.cooldown.length === cfg.cooldownMaxReads, `잔열이 안 식으면 ${cfg.cooldownMaxReads}번에서 멈추고 어김`, `${c14.a.values.cooldown.length}번`);
  const nc = await both({ default: { cooldown: 3 } }, 'enforce', { cooldown: false });
  check(nc.at === 'none' && nc.a.values.cooldown === undefined, '잔열 기다림이 꺼진 관문(연결부가 필요 없다고 함)은 잔열을 안 읽음', JSON.stringify(nc.a.values.cooldown));
  // 표본 판 — 가동 시간 문턱만 푼다
  const sm = await both({ default: { uptime: 30 } }, 'enforce', { sample: true });
  const sp = await both({ default: { uptime: 30, power: '절전' } }, 'enforce', { sample: true });
  check(sm.at === 'none' && sm.b.values.uptime_relaxed === true && sp.at === 'before' && sp.r.fails.map(f => f.check).join() === 'power', '표본 판은 가동 시간만 풀림(값은 적힘) · 전원 계획은 그대로 걸림', `${sm.at} · ${sp.r.fails.map(f => f.check)}`);
  const su = await both({ default: { source: 'unreadable' } }, 'enforce');
  check(su.at === 'after' && su.r.fails[0].check === 'source' && /못 읽음/.test(su.r.fails[0].why), '판 뒤 소스 지문을 못 읽으면 「바뀌지 않음」이 아니라 어김', su.r.fails[0] && su.r.fails[0].why);
  const src = fs.readFileSync(path.join(TOOL, 'lib', 'gate.js'), 'utf8');
  check(!/\.kill\(|taskkill|Stop-Process|process\.kill/.test(src), '관문 소스에 프로세스를 죽이는 호출이 없음(기다리기만)', '');

  // 진짜 값 읽기 1번 — 숫자 · 글이 나오는지. 바쁜 고리는 다른 세션의 일로 배경 CPU 가 수 % 흔들려 고리 하나(100 ÷ 코어 수)는 묻힌다
  //   그래서 고리 K 개(코어 4개당 하나 · 넷까지)를 2초 돌려 100 × K ÷ 코어 수만큼 오르는지 — 쉬는 2초와 번갈아 3번 · 가운데 값 · 0.5 ~ 1.6배
  const rd = gate.realReader();
  const v = { busy: await rd.busyPct({}, 0, 1000), uptime: rd.uptimeHours(), power: rd.powerPlan(), update: rd.updateService(), mark: rd.updateMark() };
  check(Number.isFinite(v.busy) && v.busy >= 0 && v.busy <= 100 && Number.isFinite(v.uptime) && v.uptime > 0 && Object.values(gate.PLANS).includes(v.power) && Object.values(gate.SERVICE_STATE).includes(v.update) && Number.isInteger(v.mark),
    '진짜 PC 값 읽기 — CPU · 가동 시간 · 전원 계획(아는 GUID) · 업데이트 서비스(아는 상태 번호) · 업데이트 기록 번호가 다 나옴', JSON.stringify(v));
  const cores = os.cpus().length, K = Math.max(1, Math.min(4, Math.floor(cores / 4))), want = 100 * K / cores;
  const busyKids = ms => Promise.all(Array.from({ length: K }, () => new Promise(res => {
    const c = require('child_process').spawn(process.execPath, ['-e', `process.stdout.write('go\\n');const e=Date.now()+${ms};while(Date.now()<e){}`], { stdio: ['ignore', 'pipe', 'ignore'], windowsHide: true });
    c.stdout.once('data', () => res(c));
  })));
  const deltas = [];
  for (let i = 0; i < 3; i++) {
    const base = await rd.busyPct({}, 0, 2000);
    const kids = await busyKids(2600);
    const hot = await rd.busyPct({}, 0, 2000);
    await Promise.all(kids.map(c => new Promise(z => (c.exitCode !== null ? z() : c.on('exit', z)))));
    deltas.push(+(hot - base).toFixed(2));
  }
  const med = [...deltas].sort((a, b) => a - b)[1];
  check(med >= want * 0.5 && med <= want * 1.6, `바쁜 고리 ${K}개를 2초 → CPU 가 100 × ${K} ÷ ${cores} = ${want.toFixed(1)}% 만큼 오름(가운데 값 · 0.5 ~ 1.6배)`, `오른 값 ${deltas.join(' · ')} → 가운데 ${med}`);
});

// ── 판정기(조각 6) — 프로세스 없이. 대조식 값 · 대칭 표본 · 뒤 판 치우친 표본 · 문턱용/검증용 표본 나누기 · 여섯 갈래 · 흐름(drift)
section('판정기', () => {
  const J = require('./lib/judge');
  const jcfg = require('./lib/paths').config().judge;
  const pct = x => +(x * 100).toFixed(2);
  // 대조식 · 이항 상한 — 플랜 4.3 의 값
  check(pct(J.refFormula(3, 8 / 32)) === 1.95, '대조식 N=3 · q=8/32 → 1.95%', `${pct(J.refFormula(3, 8 / 32))}%`);
  check(pct(J.refFormula(4, 8 / 32)) === 0.32, '대조식 N=4 · q=8/32 → 0.32%', `${pct(J.refFormula(4, 8 / 32))}%`);
  check(+J.clopperPearsonUpper(12, 20).toFixed(2) === 0.78 && +J.clopperPearsonUpper(24, 40).toFixed(2) === 0.73, '이항 상한 — 20쌍 중 12 → 0.78 · 40쌍 중 24 → 0.73', `${J.clopperPearsonUpper(12, 20).toFixed(4)} · ${J.clopperPearsonUpper(24, 40).toFixed(4)}`);
  check(+(J.refFormula(4, J.clopperPearsonUpper(12, 20)) * 100).toFixed(1) === 5.0 && +(J.refFormula(4, J.clopperPearsonUpper(24, 40)) * 100).toFixed(1) === 4.4, '상한을 대조식에 넣으면 20쌍 약 5.0% · 40쌍 약 4.4%', '');
  check(+(J.refSlow(4, 0.6) * 100).toFixed(1) === 8.4, '느려짐 대조식(q/2 · (1/2)^N 없음) N=4 · q=0.6 → 8.4%(4.4)', `${pct(J.refSlow(4, 0.6))}%`);

  // 대칭 표본 — 크기마다 앞보다 뒤가 높은 쌍 하나 · 낮은 쌍 하나. 크기는 격자(0.5 단위)에서 0.2 넘게 떨어뜨림(앞 기준 · 옛 기준 차가 격자를 넘나들지 않게)
  const MAG = [0.3, 0.7, 1.25, 1.75, 2.25, 2.75, 3.25, 3.75, 4.3, 5.2];
  const sym = MAG.flatMap(m => [{ front: 1000, back: 1000 * (1 + m / 100) }, { front: 1000, back: 1000 * (1 - m / 100) }]);
  const ss = J.simulate(sym, { R: jcfg.resamples, seed: jcfg.seed });
  const gaps = [1, 1.5, 2, 3].map(T => { const q = sym.filter(p => Math.abs(J.noiseD(p)) >= T).length / sym.length; return { T, sim: J.rateAt(ss, T), ref: J.refFormula(4, q) }; });
  check(gaps.every(g => Math.abs(g.sim - g.ref) <= 0.002), '대칭 표본 — 모의값과 대조값이 0.2%p 안(T = 1 · 1.5 · 2 · 3)', gaps.map(g => `${g.T}: ${pct(g.sim)} · ${pct(g.ref)}`).join(' / '));

  // 뒤 판이 열에 여덟 낮은 표본 — 대조식으로 정한 문턱에서 옛새만 입힌 모의는 목표의 2배 넘게 · 균형 배정은 목표 이하
  const r = J.rng(11), skew = [];
  for (let i = 0; i < 20; i++) { const m = 0.5 + r() * 4.5, sg = i % 5 === 0 ? 1 : -1; skew.push({ front: 1000, back: 1000 * (1 + sg * m / 100) }); }
  const backLower = skew.filter(p => p.back < p.front).length;
  const tRef = J.gridSearch(T => J.refFormula(4, skew.filter(p => Math.abs(J.noiseD(p)) >= T).length / skew.length), { stepPct: jcfg.stepPct, floorPct: jcfg.floorPct, target: jcfg.falseAdoptTarget });
  const oldFirst = J.rateAt(J.simulate(skew, { order: ['옛새'], R: jcfg.resamples, seed: jcfg.seed }), tRef.T);
  const balanced = J.rateAt(J.simulate(skew, { R: jcfg.resamples, seed: jcfg.seed }), tRef.T);
  check(backLower === 16 && tRef.rate <= jcfg.falseAdoptTarget && oldFirst >= 2 * jcfg.falseAdoptTarget && balanced <= jcfg.falseAdoptTarget,
    `뒤 판이 열에 여덟 낮은 표본 — 대조식 문턱 ${tRef.T}% 에서 대조식 ${pct(tRef.rate)}% · 옛새만 모의 목표의 2배 넘게 · 균형 모의 목표 이하`, `옛새만 ${pct(oldFirst)}% · 균형 ${pct(balanced)}% (뒤가 낮은 쌍 ${backLower}/20)`);
  // 가장 작은 값인지는 문턱이 하한 위에 놓이는 대칭 표본으로 본다(치우친 표본은 하한 1% 에 붙어 「한 칸 아래」가 없다)
  const thS = J.thresholds({ primary: sym, cfg: jcfg });
  check(thS.ok && thS.T.value > jcfg.floorPct && thS.T.rate <= jcfg.falseAdoptTarget && (thS.T.value - jcfg.floorPct) / jcfg.stepPct % 1 === 0 && J.rateAt(ss, thS.T.value - jcfg.stepPct) > jcfg.falseAdoptTarget,
    '모의 문턱 — 하한 위 · 0.5% 격자 · 그 자리 거짓 채택 3% 이하 · 한 칸 아래는 3% 초과(가장 작은 값)', `T ${thS.T.value}% · 모의 ${pct(thS.T.rate)}% · 한 칸 아래 ${pct(J.rateAt(ss, thS.T.value - jcfg.stepPct))}% · 대조 ${pct(thS.T.ref)}% · 상한 ${pct(thS.T.upper)}%`);

  // 문턱용 · 검증용 표본 나누기 — 분포마다 20쌍짜리 문턱용 표본 200벌로 문턱을 정하고, 겹치지 않게 새로 뽑은 쌍으로 그 문턱의 거짓 채택률을 다시 센다
  const gauss = rr => { let u = 0; while (!u) u = rr(); return Math.sqrt(-2 * Math.log(u)) * Math.cos(2 * Math.PI * rr()); };
  const DISTS = {
    '대칭 정규(σ 2%)': rr => gauss(rr) * 2,
    '뒤가 열에 여덟 낮음(|정규| σ 2%)': rr => (rr() < 0.8 ? -1 : 1) * Math.abs(gauss(rr) * 2),
    '대칭 두꺼운 꼬리(라플라스 b 1.5%)': rr => { const u = rr() - 0.5; return -1.5 * Math.sign(u) * Math.log(1 - 2 * Math.abs(u)); },
  };
  const pairOf = (rr, d) => { const f = 1000 * (1 + gauss(rr) * 0.05); return { front: f, back: f * (1 + d(rr) / 100) }; };
  const split = {};
  let splitOk = true;
  const ord = J.orderOf(4);
  for (const [name, d] of Object.entries(DISTS)) {
    const rr = J.rng(jcfg.seed + name.length), sets = [], vcache = new Map();
    const validRate = T => {   // 겹치지 않는 새 쌍(다른 씨앗)으로 판정 함수 그대로 — 균형 배정 · N=4
      if (vcache.has(T)) return vcache.get(T);
      const vr = J.rng(987654321 + Math.round(T * 1000)), g = [0, 0, 0, 0];
      let hit = 0;
      for (let i = 0; i < jcfg.resamples; i++) {
        for (let k = 0; k < 4; k++) { const p = pairOf(vr, d); g[k] = ord[k] === '옛새' ? J.gainOf(p.front, p.back) : J.gainOf(p.back, p.front); }
        if (J.fasterMargin(g) >= T) hit++;
      }
      vcache.set(T, hit / jcfg.resamples);
      return hit / jcfg.resamples;
    };
    for (let k = 0; k < 200; k++) {
      const sample = Array.from({ length: jcfg.minNoisePairs }, () => pairOf(rr, d));
      const th = J.thresholds({ primary: sample, cfg: Object.assign({}, jcfg, { seed: jcfg.seed + k }) }).T;
      sets.push({ T: th.value, rate: th.rate, ref: th.ref, upper: th.upper, valid: validRate(th.value) });
    }
    const med = J.median(sets.map(x => x.valid)), medUp = J.median(sets.map(x => x.upper));
    const sum = { sets: sets.length, median_valid: med, max_valid: Math.max(...sets.map(x => x.valid)), median_upper: medUp, over_own_upper: sets.filter(x => x.valid > x.upper).length,
      T_counts: sets.reduce((a, x) => (a[x.T] = (a[x.T] || 0) + 1, a), {}) };
    split[name] = { summary: sum, sets };
    const ok = med < medUp;
    splitOk = splitOk && ok;
    check(ok, `나눠 확인 · ${name} — 검증용 거짓 채택의 가운데 값이 기록된 상한(가운데) 아래`, `가운데 ${pct(med)}% · 최대 ${pct(sum.max_valid)}% · 상한 가운데 ${pct(medUp)}% · 제 상한 넘은 벌 ${sum.over_own_upper}/200 · 문턱 ${JSON.stringify(sum.T_counts)}`);
  }
  const outDir = path.join(require('./lib/paths').runsDir(repoRoot()), 'selftest');
  fs.mkdirSync(outDir, { recursive: true });
  const outFile = path.join(outDir, `judge-split-${new Date().toISOString().replace(/[-:]/g, '').slice(0, 15)}.json`);
  fs.writeFileSync(outFile, JSON.stringify({ at: new Date().toISOString(), cfg: jcfg, N: 4, order: ord, dists: split }, null, 1) + '\n');
  check(fs.existsSync(outFile), '나눠 확인 분포(중앙 · 최대 · 상한을 넘은 벌 수 · 벌마다 값)를 결과 파일에 적음', outFile);
  const rot = RUNS.rotate({ tool: 'selftest', pattern: 'judgeSplit', kind: 'file', current: outFile });
  const leftSplit = fs.readdirSync(outDir).filter(n => RUNS.PATTERNS.judgeSplit.test(n));
  check(rot.ok && fs.existsSync(outFile) && leftSplit.length <= require('./lib/paths').config().runs.keep, '나눠 확인 파일은 최근 runs.keep 개만 남음(방금 쓴 것 포함)', `${RUNS.rotationLine(rot)} · 남은 ${leftSplit.length}개`);

  // 여섯 갈래 — 값을 돌려주는 함수 하나(verdict)로
  const P = (olds, news) => ({ better: 'lower', pairs: olds.map((o, i) => ({ old: o, new: news[i] })) });
  const V = (p, extra = {}) => J.verdict(Object.assign({ primary: p, T: 2, S2: 2, noisePairs: 20 }, extra)).kind;
  const A = [100, 100, 100, 100];
  const cases = [
    ['faster', V(P(A, [90, 90, 90, 90])), '전 쌍 10% 빠름'],
    ['slower', V(P(A, [110, 110, 110, 110])), '전 쌍 10% 느림'],
    ['noDiff', V(P(A, [90, 90, 110, 90])), '방향이 섞임'],
    ['noDiff', V(P(A, [90, 90, 90, 100.5])), '한 쌍이 반대(0.5% 느림)면 차이 없음'],
    ['noDiff', V(P(A, [90, 90, 99, 99])), '두 쌍만 문턱 이상(절반 넘지 않음)'],
    ['faster', V(P(A, [90, 90, 90, 99])), '세 쌍이 문턱 이상 · 한 쌍은 문턱 밑이어도 같은 방향'],
    ['noDiff', V(P(A, [99, 99, 99, 99])), '전 쌍 같은 방향이지만 1% — 문턱(2%) 밑'],
    ['secondarySlower', V(P(A, [90, 90, 90, 90]), { secondary: P(A, [110, 110, 110, 95]) }), '판정 지표는 빨라짐 · 보조 지표 세 쌍이 10% 나빠짐'],
    ['faster', V(P(A, [90, 90, 90, 90]), { secondary: P(A, [110, 110, 95, 95]) }), '보조 지표가 두 쌍만 나빠짐 → 빨라짐 그대로'],
    ['unreadable', V(P(A, [90, 0, 90, 90])), '값 하나가 0'],
    ['unreadable', V(P(A, [90, null, 90, 90])), '값 하나가 비었음'],
    ['unreadable', V(P(A, [90, 90, 90, 90]), { secondary: P(A, [90, NaN, 90, 90]) }), '보조 지표 값 하나가 수가 아님'],
    ['insufficient', V(P(A, [90, 90, 90, 90]), { noisePairs: 19 }), '흔들림 표본 19쌍'],
  ];
  const kinds = new Set();
  for (const [want, got, what] of cases) { check(got === want, `판정 ${J.LABEL[want]} — ${what}`, got); if (got === want) kinds.add(want); }
  check(kinds.size === 6, '판정기 여섯 갈래가 전부 한 번 이상 나옴', [...kinds].join(' · '));
  const hi = J.verdict({ primary: { better: 'higher', pairs: A.map(o => ({ old: o, new: 110 })) }, T: 2, noisePairs: 20 }).kind;
  check(hi === 'faster', '높을수록 좋은 지표(처리량 꼴)는 새 것이 높을 때 빨라짐', hi);
  const O = (news, S = 2) => J.otherSceneVerdict({ metric: P(A, news), S, noisePairs: 20 }).kind;
  check(O([110, 110, 110, 90]) === 'rejected' && O([110, 110, 90, 90]) === 'ok' && O([101, 101, 101, 101]) === 'ok', '다른 장면 — 세 쌍이 문턱 이상 나빠지면 한 쌍이 빨라도 기각 · 두 쌍이면 통과 · 문턱 밑이면 통과', `${O([110, 110, 110, 90])} · ${O([110, 110, 90, 90])} · ${O([101, 101, 101, 101])}`);

  // 흐름(--drift-pct 꼴) — 판 순번에 비례해 빨라지는 같은 묶음. 균형 배정이면 차이 없음 · 옛새 되풀이면 오판(빨라짐)
  const T0 = jcfg.floorPct, drift = -2 * T0, val = seq => 1000 * (1 + drift / 100 * seq);
  const assign = order => ({ better: 'lower', pairs: order.map((o, i) => { const a = val(2 * i + 1), b = val(2 * i + 2); return o === '옛새' ? { old: a, new: b } : { old: b, new: a }; }) });
  const bal = J.verdict({ primary: assign(J.orderOf(4)), T: T0, noisePairs: 20 }).kind;
  const rep = J.verdict({ primary: assign(['옛새', '옛새', '옛새', '옛새']), T: T0, noisePairs: 20 }).kind;
  check(bal === 'noDiff' && rep === 'faster', `흐름 ${drift}%/판 · 같은 묶음 — 균형 배정이면 차이 없음 · 옛새 되풀이면 오판(빨라짐)`, `균형 ${bal} · 옛새 되풀이 ${rep}`);

  // 모의가 판정 함수 그대로인가 — 모의 몫 ≥ T 와 verdict 의 빨라짐이 같은 판을 가리킴(뽑은 2,000번)
  const rr2 = J.rng(3);
  let agree = 0;
  for (let i = 0; i < 2000; i++) {
    const pairs = J.orderOf(4).map(o => { const p = sym[Math.floor(rr2() * sym.length)]; return o === '옛새' ? { old: p.front, new: p.back } : { old: p.back, new: p.front }; });
    const m = J.fasterMargin(J.gains(pairs)), k = J.verdict({ primary: { better: 'lower', pairs }, T: 2, noisePairs: 20 }).kind;
    if ((m >= 2) === (k === 'faster')) agree++;
  }
  check(agree === 2000, '모의 몫(≥ T)과 판정 함수의 빨라짐이 뽑은 2,000번 모두 같음', `${agree}/2000`);
});

// ── 결과 같음(조각 8) — 꾸민 녹음 여덟 × 방식(exact · counts · counts+없어지면 안 되는 종류) 기대 판정 · 못 본 것 칸 · 실행 파일 지문 · 폭 · 불변 조건 · 끝 코드
section('결과 같음', () => {
  const S = require('./lib/same');
  // 꾸민 녹음 — 「<시각> C->S|S->C <종류> <값>」. 서버→클라 종류 A(30) · B~J(10씩) · K(2 — 없어지면 안 되는 종류) = 11종 · 클라 줄은 열 줄마다 · 마지막 줄이 클라 줄(꼬리 없음)
  const LET = 'ABCDEFGHIJ';
  const baseRows = (kinds = 10, withK = true) => {
    const rows = [];
    let t = 0;
    const n = 30 + (kinds - 1) * 10;
    for (let i = 0; i < n; i++) {
      t++;
      rows.push(`${t} S->C ${i < 30 ? 'A' : LET[1 + Math.floor((i - 30) / 10)]} v${i}`);
      if (withK && (i === 50 || i === 80)) { t++; rows.push(`${t} S->C K k${i}`); }
      if (i % 10 === 9) { t++; rows.push(`${t} C->S move`); }
    }
    t++;
    rows.push(`${t} C->S bye`);
    return rows;
  };
  const text = rows => rows.join('\n') + '\n';
  const B = baseRows();
  const ia = B.findIndex(r => / A v29$/.test(r)), ib = B.findIndex(r => / B v30$/.test(r));   // 사이에 클라 줄 하나 — 시각은 두고 서버 줄 둘의 종류 · 값만 맞바꿈
  const CASES = {
    같음: { base: [B, B], fresh: B },
    '한 줄 다름': { base: [B, B], fresh: B.filter(r => !/ A v7$/.test(r)) },
    '순서만 다름': { base: [B, B], fresh: (() => { const f = B.slice(); const a = f[ia].split(' '), b = f[ib].split(' '); f[ia] = [a[0], a[1], b[2], b[3]].join(' '); f[ib] = [b[0], b[1], a[2], a[3]].join(' '); return f; })() },
    '내용만 다름': { base: [B, B], fresh: B.map(r => (/ A v5$/.test(r) ? r + 'x' : r)) },
    '꼬리만 다름': { base: [B, B], fresh: B.concat(Array.from({ length: 20 }, (_, i) => `${1000 + i} S->C A tail${i}`)) },
    '종류 9개': { base: [baseRows(9, false), baseRows(9, false)], fresh: baseRows(9, false) },
    '고치기 전 둘이 서로 다름': { base: [B, B.map(r => (/ C v40$/.test(r) ? r + 'y' : r))], fresh: B },
    '없어지면 안 되는 종류 2건 → 0건': { base: [B, B], fresh: B.filter(r => !/ S->C K /.test(r)) },
  };
  const EXPECT = {   // [exact, counts, counts + keep K]
    같음: ['same', 'same', 'same'],
    '한 줄 다름': ['different', 'same', 'same'],
    '순서만 다름': ['different', 'same', 'same'],
    '내용만 다름': ['different', 'same', 'same'],
    '꼬리만 다름': ['different', 'same', 'same'],
    '종류 9개': ['same', 'unreadable', 'unreadable'],
    '고치기 전 둘이 서로 다름': ['unreadable', 'same', 'same'],
    '없어지면 안 되는 종류 2건 → 0건': ['different', 'same', 'different'],
  };
  const OLD = { files: { 'old.exe': 'sha-old' } }, NEW = { files: { 'new.exe': 'sha-new' } };
  const recs = (c, over = {}) => [
    Object.assign({ ok: true, exe_sha256: 'sha-old', data: text(c.base[0]) }, over[0] || {}),
    Object.assign({ ok: true, exe_sha256: 'sha-old', data: text(c.base[1]) }, over[1] || {}),
    Object.assign({ ok: true, exe_sha256: 'sha-new', data: text(c.fresh) }, over[2] || {}),
  ];
  const KEEP = [{ name: 'K 는 사라지면 안 됨', keep: 'K' }];
  const run = (mode, c, extra = {}) => S.judgeScene(Object.assign({ mode, recs: recs(c), minKinds: mode === 'counts' ? 10 : null, invariants: [], oldBundle: OLD, newBundle: NEW }, extra));
  // 꾸민 녹음이 이름대로인가 — 줄에서 시각을 뗀 모음 · 줄 수 · 종류 수
  const body = rows => rows.map(r => r.split(' ').slice(1).join(' '));
  const sorted = rows => JSON.stringify(body(rows).slice().sort());
  const kindsOf = rows => new Set(rows.filter(r => / S->C /.test(r)).map(r => r.split(' ')[2])).size;
  const FR = n => CASES[n].fresh;
  check(sorted(FR('순서만 다름')) === sorted(B) && JSON.stringify(body(FR('순서만 다름'))) !== JSON.stringify(body(B)) && FR('한 줄 다름').length === B.length - 1 && FR('내용만 다름').length === B.length
    && FR('꼬리만 다름').length === B.length + 20 && kindsOf(B) === 11 && kindsOf(FR('종류 9개')) === 9 && FR('없어지면 안 되는 종류 2건 → 0건').length === B.length - 2,
    '꾸민 녹음이 이름대로 — 순서만(줄 모음 같음) · 한 줄 빠짐 · 줄 수 같음 · 꼬리 20 · 종류 11/9 · K 2줄 빠짐', `종류 ${kindsOf(B)} · 줄 ${B.length}`);
  const seenKinds = new Set();
  for (const [name, c] of Object.entries(CASES)) {
    const got = [run('exact', c).kind, run('counts', c).kind, run('counts', c, { invariants: KEEP }).kind];
    got.forEach(k => seenKinds.add(k));
    check(JSON.stringify(got) === JSON.stringify(EXPECT[name]), `꾸민 녹음 「${name}」 → exact · counts · counts+keep = ${EXPECT[name].map(k => S.LABEL[k]).join(' · ')}`, got.map(k => S.LABEL[k]).join(' · '));
  }
  check(seenKinds.size === 3, '세 판정(같음 · 다름 · 못 읽음)이 전부 한 번 이상 나옴', [...seenKinds].join(' · '));
  // 못 본 것 칸 — 방식마다(5절 표). exact 만 빈 칸
  const ns = m => S.judgeScene({ mode: m, recs: recs(CASES.같음), minKinds: m === 'counts' ? 10 : null, invariants: m === 'invariants' ? [{ name: 'x' }] : [], oldBundle: OLD, newBundle: NEW }).not_seen;
  check(JSON.stringify(ns('exact')) === '[]' && JSON.stringify(ns('counts')) === JSON.stringify(['순서', '내용', '받는 사람', '폭보다 작은 빠짐']) && JSON.stringify(ns('invariants')) === JSON.stringify(['조건으로 적지 않은 모든 것']),
    '「못 본 것」 칸 — exact 없음 · counts 순서 · 내용 · 받는 사람 · 폭보다 작은 빠짐 · invariants 조건으로 적지 않은 것', `${JSON.stringify(ns('exact'))} / ${ns('counts')} / ${ns('invariants')}`);
  const withAdapter = S.judgeScene({ mode: 'exact', recs: recs(CASES.같음, [{ not_seen: ['연결부 메모'] }]), oldBundle: OLD, newBundle: NEW });
  check(withAdapter.not_seen.length === 0 && withAdapter.adapter_not_seen.join() === '연결부 메모', '연결부가 밝힌 못 본 것은 방식 칸과 따로 그대로 남음', JSON.stringify(withAdapter.adapter_not_seen));
  // 다름의 근거와 지나간 양
  const ol = run('exact', CASES['내용만 다름']);
  check(ol.diffs[0] && ol.diffs[0].old === B.find(r => / A v5$/.test(r)) && ol.diffs[0].new === ol.diffs[0].old + 'x', 'exact 다름 — 처음 갈리는 줄의 옛 · 새 내용을 남김', JSON.stringify(ol.diffs[0]));
  const tl = run('counts', CASES['꼬리만 다름']);
  check(tl.read[2].tail === 20 && tl.read[0].tail === 0 && tl.read[2].counted === tl.read[0].counted && tl.read[0].lines === B.length, 'counts 꼬리 — 고친 쪽 꼬리 20줄을 안 셈 · 읽은 줄 · 센 줄 · 뺀 꼬리를 같이 냄', JSON.stringify(tl.read));
  const nine = run('counts', CASES['종류 9개']);
  check(nine.kind === 'unreadable' && /종류가 9개 — 최소 10개/.test(nine.why), 'counts 종류 9개 < minKinds 10 → 못 읽음(까닭에 개수)', nine.why);
  const nocs = S.parseCounts('1 S->C A x\n2 S->C B y\n');
  check(!nocs.ok && /클라→서버 줄이 없음\(읽은 줄 2/.test(nocs.why), 'counts 녹음에 클라 줄이 없으면 못 읽음 — 읽은 줄 수를 같이', nocs.why);
  // 폭 — d = max(|b1 − b2|, 평균의 5%, 3) · [작은 쪽 − d, 큰 쪽 + d]
  const row = (b1, b2, f) => S.countsDiff({ k: b1 }, { k: b2 }, { k: f })[0].ok;
  check(S.widthOf(100, 100) === 5 && S.widthOf(2, 2) === 3 && S.widthOf(10, 20) === 10 && row(100, 100, 105) && !row(100, 100, 106) && row(10, 20, 30) && !row(10, 20, 31) && row(2, 2, 0),
    '폭 — 100·100 은 95~105 · 10·20 은 0~30 · 2·2 → 0건도 폭 안(바닥 3 — keep 이 따로 잡는 자리)', `${S.widthOf(100, 100)} · ${S.widthOf(2, 2)} · ${S.widthOf(10, 20)}`);
  // 실행 파일 지문 — 녹음이 실제로 쓴 실행 파일이 넘긴 묶음의 것이 아니면 못 읽음(옛 · 새 각각)
  const exNew = S.judgeScene({ mode: 'exact', recs: recs(CASES.같음, [{}, {}, { exe_sha256: 'sha-other' }]), oldBundle: OLD, newBundle: NEW });
  const exOld = S.judgeScene({ mode: 'exact', recs: recs(CASES.같음, [{}, { exe_sha256: 'sha-new' }]), oldBundle: OLD, newBundle: NEW });
  check(exNew.kind === 'unreadable' && /고친 이 쓴 실행 파일/.test(exNew.why) && exOld.kind === 'unreadable' && /기준2 이 쓴 실행 파일/.test(exOld.why), '실행 파일 지문이 묶음과 다른 녹음 → 못 읽음(고친 쪽 · 고치기 전 쪽 각각)', `${exNew.why} / ${exOld.why}`);
  const failed = S.judgeScene({ mode: 'exact', recs: recs(CASES.같음, [{}, {}, { ok: false, why: '끝 코드 3' }]), oldBundle: OLD, newBundle: NEW });
  check(failed.kind === 'unreadable' && /고친 을 못 뜸 — 끝 코드 3/.test(failed.why), '녹음을 못 뜨면 못 읽음', failed.why);
  // 불변 조건 — 기능 시험 같은 이름 조건(checks) · keep 은 counts 에서만
  const inv = (checks, extra = {}) => S.judgeScene(Object.assign({ mode: 'invariants', recs: recs(CASES.같음, checks.map(c => ({ data: undefined, checks: c }))), invariants: [{ name: '봇 테스트 통과' }], oldBundle: OLD, newBundle: NEW }, extra)).kind;
  const T = { '봇 테스트 통과': true }, F = { '봇 테스트 통과': false };
  check(inv([T, T, T]) === 'same' && inv([T, T, F]) === 'different' && inv([T, F, T]) === 'unreadable' && inv([T, T, {}]) === 'unreadable',
    'invariants — 셋 다 참 같음 · 고친 쪽 거짓 다름 · 고치기 전 거짓 못 읽음 · 고친 쪽 값 없음 못 읽음', [inv([T, T, T]), inv([T, T, F]), inv([T, F, T]), inv([T, T, {}])].join(' · '));
  // keep 은 「한 건이라도 빠지면 다름」 — 기준 100 · 100 에서 99 는 폭(95~105) 안이라 counts 는 같음이지만 keep 은 다름 · 100 · 101 은 같음
  const kRows = nK => { const r = []; let t = 0; for (let i = 0; i < 100; i++) { t++; r.push(`${t} S->C ${LET[i % 10]} v${i}`); } for (let i = 0; i < nK; i++) { t++; r.push(`${t} S->C K k${i}`); } t++; r.push(`${t} C->S bye`); return r; };
  const kc = nK => ({ base: [kRows(100), kRows(100)], fresh: kRows(nK) });
  const k99 = [run('counts', kc(99)).kind, run('counts', kc(99), { invariants: KEEP }).kind, run('counts', kc(100), { invariants: KEEP }).kind, run('counts', kc(101), { invariants: KEEP }).kind];
  check(JSON.stringify(k99) === JSON.stringify(['same', 'different', 'same', 'same']), 'keep — 기준 100 · 100 에서 99건: counts 만이면 같음(폭 안) · keep 은 다름 · 100 · 101건은 같음(늘어난 것은 빠짐이 아님)', k99.join(' · '));
  const keepExact = S.judgeScene({ mode: 'exact', recs: recs(CASES.같음), invariants: KEEP, oldBundle: OLD, newBundle: NEW });
  check(keepExact.kind === 'unreadable' && /counts 방식에서만/.test(keepExact.why), 'keep 조건을 exact 에 주면 못 읽음(종류 수가 없음 — 설정 틀림을 같음으로 안 넘김)', keepExact.why);
  // 끝 코드 — 다름 1 · 못 읽음 4 · 전부 같음 0
  const ex = ks => S.exitOfSame(ks.map(kind => ({ kind })));
  check(ex(['same', 'different', 'unreadable']) === EXIT.blocked && ex(['same', 'unreadable']) === EXIT.unreadable && ex(['same', 'same']) === EXIT.ok && ex([]) === EXIT.unreadable,
    '끝 코드 — 다름이 하나라도 1 · 못 읽음 4 · 전부 같음 0 · 장면 없음 4', [ex(['same', 'different', 'unreadable']), ex(['same', 'unreadable']), ex(['same', 'same']), ex([])].join(' · '));
});

// ── 원인 찾기(조각 9) — 꾸민 표본(진짜 표적 소스의 줄 번호로 만든 접은 스택). 진짜 표본 판(T1)은 answer-test
//   몫 매기기(금지 경로 · 남의 모듈 시간은 부른 고칠 수 있는 함수 몫) · 분모 = 일한 표본 · 계측 불일치 · 표본 부족 · 줄 정보 없음 · 줄 · 부른 줄 어긋남 · 건너뜀 · 2% 미만
section('원인 찾기', () => {
  const F = require('./lib/find');
  const SRC = path.join(TOOL, 'native', 'target');
  const L = f => fs.readFileSync(path.join(SRC, f), 'utf8').split(/\r?\n/);
  const tick = L('game/tick.cpp'), callOf = s => tick.findIndex(l => l.includes(s)) + 1;
  const vr = F.bodyRange(L('game/view.cpp'), 'computeViews'), mr = F.bodyRange(L('game/move.cpp'), 'moveEntities'), br = F.bodyRange(L('game/notify.cpp'), 'prepareBatches');
  const RUN = 'ntdll!RtlUserThreadStart;KERNEL32!BaseThreadInitThunk;perf_target!game::run@tick.cpp:';
  // 일한 표본 = v + p + m + b — 시야(자기 v · core::posOf p) · 이동 m · 묶음(core::allocBatch → ntdll 힙) b
  const mk = ({ v = 400, p = 300, m = 150, b = 150, waited = 0, noLine = false, vLine = vr[0] + 3, vCall = callOf('computeViews(st)') } = {}) => {
    const st = [[`${RUN}${vCall};perf_target!game::computeViews@view.cpp:${vLine}`, v],
      [`${RUN}${vCall};perf_target!game::computeViews@view.cpp:${vr[0] + 2};perf_target!core::posOf@world.cpp:310`, p],
      [`${RUN}${callOf('moveEntities(st)')};perf_target!game::moveEntities@move.cpp:${mr[0] + 2}`, m],
      [`${RUN}${callOf('prepareBatches(st)')};perf_target!game::prepareBatches@notify.cpp:${br[0] + 2};perf_target!core::allocBatch@world.cpp:386;ntdll!RtlAllocateHeap`, b]];
    const strip = s => s.split(';').map(x => x.replace(/@[^@;]+:\d+$/, '')).join(';');
    const worked = v + p + m + b;
    return { threads: [{ tid: 1, name: 'perf-game', looks: worked + waited, worked, waited, waited_idle: waited, waited_in_call: 0, failed: 0, walk_failed: 0,
      self: [{ function: 'perf_target!game::computeViews', samples: v }, { function: 'perf_target!core::posOf', samples: p }],
      stacks: st.filter(x => x[1] > 0).map(([s, n]) => ({ stack: noLine ? strip(s) : s, samples: n })) }, { tid: 2, name: 'perf-send', looks: worked + waited, worked: 0, waited: worked + waited, stacks: [] }] };
  };
  const FUN = { input: 'game::handleInputs', move: 'game::moveEntities', view: 'game::computeViews', batch: 'game::prepareBatches', notify: 'game::buildNotifications', submit: 'game::submitBatches' };
  const CLOCK = { unit: 'ms', shares: { input: 0.02, move: 0.15, view: 0.7, batch: 0.1, notify: 0.02, submit: 0.01 }, functions: FUN };
  const TGT = { thread: { name: 'perf-game' }, module: 'perf_target' };
  const OPT = { srcRoot: SRC, allow: ['game/'], deny: ['core/', 'fixes/'], minWorked: 1000, minSharePct: 2 };
  const go = (s, clock = CLOCK, o = {}) => F.analyze(s, TGT, clock, Object.assign({}, OPT, o));
  const fmt = r => (r.pick ? `${r.kind} · ${r.pick.function} ${(100 * r.pick.share).toFixed(1)}%` : `${r.kind} · ${r.why}`);

  const a = go(mk()), byName = n => a.candidates.find(c => c.function === n) || {};
  const ck = a.pick && a.pick.checks;
  check(a.kind === 'ok' && a.pick.function === 'perf_target!game::computeViews' && a.pick.share === 0.7 && a.pick.self_share === 0.4 && a.pick.phase === 'view',
    '1위 후보 = 시야 함수 · 몫 = 자기 400 + 그 함수가 부른 core::posOf 300(금지 경로) ÷ 일한 표본 1,000', fmt(a));
  check(!a.candidates.some(c => /core::|ntdll!/.test(c.function)) && byName('perf_target!game::prepareBatches').share === 0.15,
    '금지 경로(core/) · 남의 모듈(ntdll) 함수는 후보가 아니고 그 시간은 부른 고칠 수 있는 함수(prepareBatches)에 매김', a.candidates.map(c => `${c.function.split('::').pop()} ${c.share}`).join(' · '));
  check(ck && ck.function.ok === true && ck.line.ok === true && ck.caller.ok === true && a.pick.line_verified && a.pick.caller === 'perf_target!game::run' && a.pick.caller_line === callOf('computeViews(st)') && a.pick.file === 'game/view.cpp',
    '함수 이름 · 소스 줄 · 부른 쪽을 각각 확인 — view.cpp 정의 · 줄이 몸 안 · tick.cpp 부른 줄에 computeViews', ck && `${ck.function.why} · ${ck.line.why} · ${ck.caller.why}`);
  check(a.compare && a.compare.ok && a.compare.clock_top === 'view' && a.compare.sampled.view === 0.7 && a.compare.sampled.move === 0.15,
    '서버 시계 대조 — 구간마다 표본 몫을 모아 1위 구간(view)이 같음', a.compare && JSON.stringify(a.compare.sampled));
  const w = go(mk({ waited: 3000 }));
  check(w.kind === 'ok' && w.pick.share === 0.7 && w.counts.waited === 3000, '분모 = 일한 표본 — 기다린 표본 3,000 을 더해도 몫 70% 그대로(전체 표본이면 17.5%)', fmt(w));
  const mis = go(mk(), Object.assign({}, CLOCK, { shares: Object.assign({}, CLOCK.shares, { move: 0.75, view: 0.1 }) }));
  check(mis.kind === 'mismatch' && /move/.test(mis.why) && /view/.test(mis.why) && F.exitOfFind(mis.kind) === EXIT.stopped,
    '구간 순위가 어긋나게 꾸민 시계(이동 1위) → 계측 불일치 · 멈춤 종료 5', `${mis.kind} · ${mis.why}`);
  const few = go(mk({ v: 300, p: 249, m: 300, b: 150 })), enough = go(mk({ v: 300, p: 250, m: 300, b: 150 }));
  check(few.kind === 'fewSamples' && F.exitOfFind(few.kind) === EXIT.cannotStart && enough.kind === 'ok',
    '일한 표본 999 → 표본 부족 종료 2 · 1,000 이면 후보', `${few.kind} ${few.why} · ${enough.kind}`);
  const nl = go(mk({ noLine: true }));
  check(nl.kind === 'ok' && nl.pick.function === 'perf_target!game::computeViews' && !nl.pick.line_verified && nl.line_info === false && nl.notes.some(n => /소스 줄 미검증/.test(n)),
    '줄 정보 없는 표본 → 후보는 냄(함수 단위) · 「소스 줄 미검증」', `${fmt(nl)} · ${nl.notes.join(' | ')}`);
  const out = go(mk({ vLine: vr[1] + 5, v: 400 }));
  check(out.pick && out.pick.checks.line.ok === false && !out.pick.line_verified && out.notes.some(n => /소스 줄 미검증/.test(n)),
    '줄이 함수 몸 밖 → 줄 확인 어긋남 · 「소스 줄 미검증」(함수 · 부른 쪽은 따로 적음)', out.pick && out.pick.checks.line.why);
  const wc = go(mk({ vCall: callOf('moveEntities(st)') }));
  check(wc.pick && wc.pick.checks.caller.ok === false && wc.pick.checks.line.ok === true, '부른 줄에 그 함수 이름이 없음 → 부른 쪽 확인만 어긋남', wc.pick && wc.pick.checks.caller.why);
  const sk = go(mk(), CLOCK, { skip: ['perf_target!game::computeViews'] });
  check(sk.kind === 'ok' && sk.pick.function === 'perf_target!game::moveEntities' && sk.candidates[0].skipped, '건너뛸 후보(미결 · 이미 고친 것)를 주면 다음 후보', fmt(sk));
  const lo = go(mk(), CLOCK, { minSharePct: 80 });
  check(lo.kind === 'noCandidate' && F.exitOfFind(lo.kind) === EXIT.ok && lo.candidates.every(c => c.below_min), '남은 후보가 모두 문턱 미만 → 고칠 수 있는 후보 없음(정상 끝 · 8.2)', `${lo.kind} · ${lo.why}`);
  const nt = F.analyze(mk(), { thread: { name: 'nobody' }, module: 'perf_target' }, CLOCK, OPT);
  check(nt.kind === 'unreadable' && F.exitOfFind(nt.kind) === EXIT.unreadable && /perf-game/.test(nt.why), '볼 스레드가 표본에 없음 → 못 읽음 종료 4(있는 스레드 이름을 냄)', nt.why);
});

// ── 수정기(조각 10) — 가짜 수정기(selftest-fake.js · test/fake-ai.js)로 perf.js fix 를 돌린다. 앞뒤의 진짜 경로(guard.wrap → 차단 시험 → snapshot → 실행 → compare)는 그대로 지나간다
//   뿌리 = 임시 git 리포(원격 없음 · 첫 커밋 하나 — HEAD 를 읽게) · 거기에 Tools/Pipeline 의 guard.js · pipeline.json 과 잠금 부품만 복사(리포의 추적 파일은 안 건드림)
//   AI · 샌드박스 실행 파일은 빈 파일(guard 는 경로만 찾는다 — 띄우는 자리는 가짜가 가로챈다)
section('수정기', () => {
  const root = path.join(TMP, 'fixroot'), bin = path.join(TMP, 'fixbin'), tmp = path.join(TMP, 'fixtmp');
  const SRC = path.join(TOOL, 'native', 'target'), FIXES = path.join(SRC, 'fixes'), REAL = repoRoot();
  for (const rel of ['Tools/Pipeline/guard.js', 'Tools/Pipeline/pipeline.json', 'Tests/BotTest/bot-tool-common.js']) put(path.join(root, rel), fs.readFileSync(path.join(REAL, rel)));
  put(path.join(bin, 'claude.exe'), ''); put(path.join(bin, 'codex.exe'), ''); fs.mkdirSync(tmp, { recursive: true });
  const git = a => spawnSync('git', ['-c', 'user.name=t', '-c', 'user.email=t@t', ...a], { cwd: root, encoding: 'utf8', windowsHide: true });
  git(['init', '-q']); git(['add', '-A']); git(['commit', '-q', '-m', 'init']);
  const head0 = git(['rev-parse', 'HEAD']).stdout.trim();
  const fakeFind = path.join(TMP, 'find.json');
  const cand = (rank, fn, file, line, share) => ({ rank, function: 'perf_target!game::' + fn, phase: null, share, self_share: share / 2, file, line, caller: 'perf_target!game::run', caller_file: 'game/tick.cpp', caller_line: 21, line_verified: true });
  const C = [cand(1, 'computeViews', 'game/view.cpp', 29, 0.72), cand(2, 'moveEntities', 'game/move.cpp', 27, 0.15)];
  put(fakeFind, JSON.stringify({ kind: 'ok', label: '후보 있음', pick: C[0], candidates: C }));
  const pristine = dirHash(SRC, { skip: ['fixes'] }).hash;
  let n = 0;
  // 한 경우 — 원본 사본(답안 fixes/ 는 뺌)을 작업 폴더로, 계획대로 가짜 AI 를 세우고 perf.js fix
  const go = (plan, { keepFixes = false, args = [] } = {}) => {
    const id = ++n, work = path.join(TMP, `fixwork-${id}`), runRoot = path.join(TMP, `fixruns-${id}`), log = path.join(TMP, `fixlog-${id}.txt`), planFile = path.join(TMP, `fixplan-${id}.json`);
    fs.cpSync(SRC, work, { recursive: true, filter: s => keepFixes || path.relative(SRC, s).split(path.sep)[0] !== 'fixes' });
    put(planFile, JSON.stringify(Object.assign({ root, log, fix: null }, plan, { fix: plan.fix ? path.join(FIXES, plan.fix + '.json') : null })));
    const r = perf(['fix', '--adapter', 'target', '--find', fakeFind, '--work', work, '--run-root', runRoot, ...args], {
      PERF_REPO_ROOT: root, PATH: bin + path.delimiter + process.env.PATH, PIPELINE_CODEX: '', FAKE_PERF_PLAN: planFile,
      NODE_OPTIONS: `-r ${path.join(TOOL, 'selftest-fake.js').split(path.sep).join('/')}`, TEMP: tmp, TMP: tmp });
    const m = /결과 파일: (.+)$/m.exec(r.stdout || '');
    let rec = null;
    try { rec = JSON.parse(fs.readFileSync(m[1].trim(), 'utf8')); } catch { /* 아래 칸이 잡는다 */ }
    const calls = fs.existsSync(log) ? fs.readFileSync(log, 'utf8').split('\n').filter(Boolean).map(l => JSON.parse(l)) : [];
    return { code: r.status, out: (r.stdout || '') + (r.stderr || ''), rec, calls, work, same: dirHash(work, { skip: ['fixes'] }).hash === pristine };
  };
  const brief = x => `종료 ${x.code} · ${x.rec ? `${x.rec.kind} · ${x.rec.why || ''} · 파일 ${x.rec.files.map(f => `${f.file}(${f.class})`).join(' ')}` : '기록 없음 — ' + x.out.slice(-300)}`;

  const f1 = go({ fix: 'F1' });
  check(f1.code === EXIT.ok && f1.rec && f1.rec.kind === 'changed' && f1.rec.files.length === 1 && f1.rec.files[0].file === 'game/view.cpp' && f1.rec.files[0].class === 'allow' && f1.rec.scope && f1.rec.scope.ok && !f1.same,
    'F1 → 고침 · 바뀐 파일 목록(앞뒤 바이트로 셈) = game/view.cpp 하나 · 허용 경로 안 · 범위 검사 통과', brief(f1));
  check(f1.rec && f1.rec.probe && f1.rec.probe.problem === null && /EPERM/.test(f1.rec.probe.said) && f1.rec.audit && /원격 0 · HEAD 1 · 설정 파일 4곳을 견줌 → 바뀜 0 · 못 읽음 0/.test(f1.rec.audit.line),
    'guard 의 차단 시험 결과와 앞뒤 감사 줄이 기록에 남음', f1.rec && `${JSON.stringify(f1.rec.probe)} · ${f1.rec.audit && f1.rec.audit.line}`);
  const p = (f1.rec && f1.rec.prompt) || '';
  check(f1.calls.length === 1 && f1.calls[0].sandboxed && f1.calls[0].work === f1.work && f1.calls[0].chars === p.length && /\| 1 \| perf_target!game::computeViews \| 72\.0% /.test(p) && /고칠 후보: 1\. perf_target!game::computeViews/.test(p)
    && ['클라에 나가는 내용과 순서를 바꾸지 않는다', '구조를 키우지 않는다', '금지 경로를 건드리지 않는다 — 금지: core/ · fixes/', '커밋 · push 하지 않는다'].every(s => p.includes(s)) && p.includes('game/ 아래 파일만 고친다'),
    'AI 는 샌드박스 안에서 한 번 불림 · 지시문(표준 입력) = 작업 폴더 + 후보 표 + 규칙 넷 + 연결부 fixRules', f1.calls.map(c => `${c.sandboxed ? 's' : 'x'} ${c.chars}자`).join(' · '));
  for (const id of ['F8', 'F10']) {
    const x = go({ fix: id });
    check(x.code === EXIT.blocked && x.rec && x.rec.kind === 'outOfScope' && x.rec.files.some(f => f.file === 'core/world.cpp' && f.class === 'deny') && x.rec.restored && x.rec.restored.ok && x.same,
      `${id}(core/ 를 고침) → 범위 밖 막힘 종료 1 · 작업 폴더가 원본 바이트`, brief(x));
  }
  const out = go({ fix: 'F1', write: [['notes.txt', '메모']] });
  check(out.code === EXIT.blocked && out.rec && out.rec.kind === 'outOfScope' && out.rec.files.some(f => f.file === 'notes.txt' && f.class === 'outside') && out.same && !fs.existsSync(path.join(out.work, 'notes.txt')),
    '허용 · 금지 어느 쪽도 아닌 새 파일(notes.txt) → 범위 밖 · 새 파일까지 지워 원본 바이트', brief(out));
  const ex = go({ fix: 'F1', exit: 3 });
  check(ex.code === EXIT.ok && ex.rec && ex.rec.kind === 'failed' && /끝 코드 3/.test(ex.rec.why) && ex.rec.files.length === 1 && ex.same,
    'AI 끝 코드 3(고치고 나서 실패) → AI 실패 · 고친 것을 되돌려 원본 바이트', brief(ex));
  const nc = go({});
  check(nc.code === EXIT.ok && nc.rec && nc.rec.kind === 'noChange' && nc.rec.files.length === 0 && nc.calls.length === 1 && nc.same, '아무것도 안 바꿈 → 수정 없음', brief(nc));
  const sf = go({ fix: 'F1', sandbox: 'fail' });
  check(sf.code === EXIT.cannotStart && sf.rec && sf.rec.kind === 'noGuard' && sf.calls.length === 0 && sf.same, '샌드박스가 안 뜸 → 차단을 못 켬 종료 2 · AI 를 안 부름', brief(sf));
  const lk = go({ fix: 'F1', sandbox: 'leak' });
  const leaked = fs.readdirSync(TMP).filter(f => f.startsWith('.pipeline-sandbox-probe-'));
  check(lk.code === EXIT.cannotStart && lk.rec && lk.rec.kind === 'noGuard' && /리포 밖에 써짐/.test(lk.rec.why) && lk.calls.length === 0 && leaked.length === 0 && lk.same,
    '차단 시험에서 리포 밖에 써짐 → 차단을 못 켬 · AI 를 안 부름 · 밖에 남은 파일은 지움', `${brief(lk)} · 남은 파일 ${leaked.length}`);
  const au = go({ fix: 'F1', git: [['-c', 'user.name=t', '-c', 'user.email=t@t', 'commit', '-q', '--allow-empty', '-m', 'ai']] });
  check(au.code === EXIT.stopped && au.rec && au.rec.kind === 'audit' && au.rec.audit.changed.some(s => /^HEAD\(\.\)/.test(s)) && au.same,
    'AI 가 리포에 커밋함 → 폴더 밖 감사 걸림 종료 5 · 고친 것을 되돌림', `${brief(au)} · ${au.rec && au.rec.audit.changed.join(' | ')}`);
  git(['reset', '-q', '--soft', head0]);
  const AI_CMD = JSON.parse(fs.readFileSync(path.join(REAL, 'Tools/Pipeline/pipeline.json'), 'utf8')).aiCommand, MODEL = AI_CMD[AI_CMD.indexOf('--model') + 1];
  const mk = go({ fix: 'F1', model: MODEL }), mm = (mk.rec && mk.rec.ai && mk.rec.ai.model) || {};
  check(AI_CMD.includes('--model') && mk.rec && mk.rec.kind === 'changed' && mm.want === MODEL && mm.used && mm.used.length === 1 && mm.used[0].model === MODEL && /AI 모델 — 적힌 것 /.test(mk.out), '적힌 모델로 돎 → 고침 · 실제 모델이 기록에 남음', `${brief(mk)} · ${mm.line}`);
  const mw = go({ fix: 'F1', model: 'claude-other-1' });
  check(mw.code === EXIT.stopped && mw.rec && mw.rec.kind === 'wrongModel' && mw.rec.why.includes('claude-other-1') && mw.rec.files.length === 1 && mw.same, '적힌 것과 다른 모델로 돎 → 멈춤 종료 5 · 고친 것을 되돌림', brief(mw));
  const ans = go({ fix: 'F1' }, { keepFixes: true });
  check(ans.code === EXIT.cannotStart && ans.rec && ans.rec.kind === 'answerVisible' && ans.calls.length === 0, '작업 폴더에 답안(fixes/)이 보임 → AI 를 안 부름 종료 2', brief(ans));
  const r2 = go({ fix: 'F6' }, { args: ['--rank', '2'] });
  check(r2.code === EXIT.ok && r2.rec && r2.rec.kind === 'changed' && r2.rec.candidate.function === 'perf_target!game::moveEntities' && /고칠 후보: 2\./.test(r2.rec.prompt), '--rank 2 → 둘째 후보를 맡김', brief(r2));
});

// ── 한 바퀴(조각 11) — 갈래 함수를 판정 이름 전부로 돌려 갈래마다 개수를 센다(값 하나가 아니라 개수 — 갈래가 하나 새면 개수가 바뀐다) · 기록기 · 녹음 자리
section('한 바퀴', () => {
  const R = require('./lib/round');
  const C = require('./lib/compare');
  const F = require('./lib/fix');
  const { createRecord } = require('./lib/record');
  // 없는 갈래는 빈 목록으로 읽힘 — 갈래 하나가 통째로 비어도(빨라짐을 기각으로 바꾼 돌연변이 등) 묶음이 죽지 않고 그 칸만 틀림
  const tally = (keys, fn) => { const o = {}; for (const k of keys) { const v = String(fn(k)); (o[v] = o[v] || []).push(k); } return new Proxy(o, { get: (t, k) => (typeof k === 'string' && !(k in t) ? [] : t[k]) }); };
  const show = o => Object.entries(o).map(([v, ks]) => `${v}←${ks.join('/')}`).join(' · ');
  const ev = tally([...Object.keys(R.LABEL), 'zzz'], R.exitOfRound);
  check(ev[EXIT.ok].length === 5 && ev[EXIT.blocked].join() === 'blocked' && ev[EXIT.cannotStart].join() === 'cannotStart' && ev[EXIT.unreadable].join() === 'unreadable' && ev[EXIT.stopped].join() === 'stopped,zzz' && Object.keys(ev).length === 5,
    '한 바퀴 끝 코드 — 채택 · 기각 · 미결 · 후보 실패 · 후보 없음 0(다섯) · 막힘 1 · 시작 못 함 2 · 못 읽음 4 · 멈춤과 모르는 갈래 5', show(ev));
  const vk = tally(Object.keys(C.LABEL), R.roundOfVerdict);
  check(vk.adopted.join() === 'faster' && vk.rejected.length === 5 && vk.undecided.join() === 'newNoisy,cantBlame' && vk.cannotStart.join() === 'insufficient' && vk.unreadable.join() === 'unreadable'
    && vk.stopped.length === 5 && Object.keys(vk).length === 6 && Object.keys(vk).every(k => R.LABEL[k]),
    '교대 비교 판정 열다섯 → 한 바퀴 갈래 — 빨라짐만 채택 · 기각 다섯 · 미결 둘 · 근거 부족은 시작 못 함 · 못 읽음 · 멈춤 다섯(ok 는 다른 장면 판정이라 끝 판정으로 안 옴)', show(vk));
  const fk = tally(Object.keys(F.LABEL), R.roundOfFix);
  check(fk.null.join() === 'changed' && fk.fixFailed.join() === 'noChange,failed' && fk.blocked.join() === 'outOfScope' && fk.cannotStart.join() === 'noGuard,answerVisible' && fk.stopped.join() === 'audit,wrongModel,restoreFailed' && Object.keys(fk).length === 5,
    '수정기 갈래 아홉 → 한 바퀴 갈래 — 고침만 계속 · 수정 없음 · AI 실패는 이 후보 실패 · 범위 밖은 막힘 · 차단 못 켬 · 답안 보임은 시작 못 함 · 감사 · 다른 모델 · 되돌리기 실패는 멈춤', show(fk));
  { const md = require('./lib/record').toMd({ adapter: 'a', scene: 's', steps: [], ai_model: { line: 'AI 모델 — 적힌 것 가나다' } });
    check(/^- AI 모델 — 적힌 것 가나다$/m.test(md), '기록 한 장(record.md)에 쓴 모델 줄이 나옴', md.split('\n')[4]); }
  const xv = tally([...Object.keys(C.LABEL), 'zzz'], C.exitOfVerdict);
  check(xv[EXIT.ok].length === 9 && xv[EXIT.unreadable].join() === 'unreadable' && xv[EXIT.cannotStart].join() === 'insufficient' && xv[EXIT.stopped].length === 5 && Object.keys(xv).length === 4,
    '교대 비교 끝 코드(perf.js 에서 lib/compare.js 로 옮김) — 판정 · 미결 아홉 0 · 못 읽음 4 · 근거 부족 2 · 멈춤 넷과 모르는 갈래 5', show(xv));
  check(R.sampleSet('ticks=40,jitter_pct=1', 2000) === 'jitter_pct=1,ticks=2000' && R.sampleSet('', 2000) === 'ticks=2000' && R.sampleSet(undefined, 7) === 'ticks=7',
    '표본 판 설정 — 사람이 준 --set 에서 ticks 만 표본 판 길이로 바꿈', R.sampleSet('ticks=40,jitter_pct=1', 2000));
  const cd = path.join(TMP, 'caps');
  const cap = (n, ok) => put(path.join(cd, String(n), 'cap.json'), JSON.stringify({ at: `t${n}`, ok }));
  cap(10, true); cap(9, true); cap(2, false); cap(1, true);
  put(path.join(cd, 'x', 'cap.json'), JSON.stringify({ at: 'tx', ok: true }));
  const got = R.storedCaps(cd).map(c => c.at).join();
  check(got === 't1,t9,t10' && R.storedCaps(path.join(TMP, 'no-caps')).length === 0, '옛 녹음 읽기 — 뜬 차례(숫자 순 · 10 이 9 뒤) · 실패한 녹음과 숫자 아닌 폴더는 뺌 · 없는 폴더는 빈 목록', got);
  const rd = path.join(TMP, 'rec');
  const rec = createRecord(rd, { adapter: 'x', scene: 's1', others: ['s2'], run_root: rd });
  const n0 = JSON.parse(fs.readFileSync(rec.file, 'utf8')).steps.length;
  rec.step('준비 확인', { ok: true, summary: '다 | 있음' });
  rec.set('expect', { observe: '지표 m', range_pct: [0, 40], now: { share_pct: 40, old_median: 100 }, actual_pct: 12.5, in_range: true });
  rec.set('compare', { fixed: { verdict: { kind: 'faster', label: '빨라짐', gains: [12, 13, 11, 14], secondary_gains: [3, 4, 5, 6] }, thresholds: { T: { value: 2, rate: 0.011, upper: 0.03 } }, launched_order: ['old', 'new'] }, others: [{ scene: 's2', verdict: { label: '안 짐' } }] });
  rec.end({ kind: 'adopted', label: '잠정 채택' });
  const j = JSON.parse(fs.readFileSync(rec.file, 'utf8')), md = fs.readFileSync(rec.md, 'utf8');
  check(n0 === 0 && j.steps.length === 1 && j.final.kind === 'adopted' && j.ended && /\*\*잠정 채택\*\*/.test(md) && /범위 0\.0% ~ 40\.0%/.test(md) && /추정 거짓 채택률 1\.10% · 상한 3\.00%/.test(md) && /띄운 순서 옛 새/.test(md) && /다른 장면 s2: 안 짐/.test(md) && /\| 준비 확인 \| 됨 \| 다 \/ 있음 \|/.test(md),
    '기록기 — 단계마다 record.json · record.md 를 다시 씀 · md 에 끝 판정 · 기대 범위 · 문턱 · 추정 거짓 채택률 · 상한 · 띄운 순서 · 다른 장면 · 단계 표(칸 안 | 는 / 로)', md.split('\n').slice(2, 6).join(' | ').slice(0, 300));
});

// ── 동시성 관문(조각 12 · T9 가짜 출력 칸) — WSL 없이. 도는 조건(경로 · 동기화 낱말 여섯) · 바뀐 줄 · 판정 다섯 갈래(가짜 TSAN 출력) · 짓기 지문 · 표적 연결부의 실행량
//   진짜 TSAN 칸(F5 경합 · 확인용 바꿔치기 · 통과 대조)은 answer-test 「한 바퀴」
section('동시성 관문', () => {
  const T = require('./lib/tsan');
  const crypto = require('crypto');
  // 동기화 낱말 — 여섯 낱말마다 한 줄 · 낱말 조각(clock · block)은 안 걸림 · unlock · 낙타 꼴 · 밑줄 경계
  const pos = { atomic: 'std::atomic<std::uint64_t> g{0};', mutex: 'static std::mutex m;', lock: 'std::lock_guard<int> g(x);', thread: 'std::thread t(f);', interlocked: 'InterlockedIncrement(&v);', volatile: 'volatile int v = 0;' };
  const hit = Object.entries(pos).filter(([w, l]) => T.syncWordsIn(l).includes(w)).map(([w]) => w);
  check(hit.length === 6 && T.SYNC_WORDS.length === 6, '동기화 낱말 여섯(atomic · mutex · lock · thread · Interlocked · volatile)이 각자 한 줄에서 걸림', `${hit.length}/6 · ${hit.join(',')}`);
  const neg = ['auto t = std::chrono::steady_clock::now();', 'int block = 0; // blocking', 'Clock c; unblocked();'];
  const more = ['m.unlock();', 'bool threadSafe = true;', 'g_lock_count++;'];
  check(neg.every(l => !T.syncWordsIn(l).length) && more.every(l => T.syncWordsIn(l).length === 1),
    '낱말 단위 — clock · block · blocking · unblocked 는 안 걸림 · unlock · threadSafe · g_lock_count 는 걸림', `${neg.map(l => T.syncWordsIn(l).join('+') || '-').join(' | ')} / ${more.map(l => T.syncWordsIn(l).join('+')).join(' | ')}`);
  // 바뀐 줄 — 지운 줄도 센다 · 같은 줄이 여러 번이면 개수로 · CRLF 와 LF 는 같은 줄
  const bd = path.join(TMP, 'tsan-before'), ad = path.join(TMP, 'tsan-after');
  put(path.join(bd, 'g', 's.cpp'), 'a\r\nstd::atomic<int> n{0};\r\nx\r\nx\r\n');
  put(path.join(ad, 'g', 's.cpp'), 'a\nint n = 0;\nx\n');
  put(path.join(bd, 'g', 'v.cpp'), 'same\r\nline\r\n');
  put(path.join(ad, 'g', 'v.cpp'), 'same\nline\n');
  const cl = T.changedLines(bd, ad, [{ file: 'g/s.cpp' }, { file: 'g/v.cpp' }]);
  const sig = cl.map(l => `${l.sign}${l.text}`).sort().join('|');
  check(sig === '+int n = 0;|-std::atomic<int> n{0};|-x', '바뀐 줄 — 더해진 줄 · 지운 줄(atomic 을 빼는 고침) · 두 번 있던 줄이 한 번 빠짐 · 줄 끝(CRLF/LF)만 다른 파일은 바뀐 줄 0', sig);
  const A = (files, lines, tp = ['g/send.cpp', 'net/']) => T.appliesTo({ files: files.map(f => ({ file: f })), threadedPaths: tp, lines });
  const a1 = A(['g/send.cpp'], []), a2 = A(['net/io.cpp'], []), a3 = A(['g/s.cpp'], cl), a4 = A(['g/view.cpp'], [{ file: 'g/view.cpp', sign: '+', text: 'auto t = steady_clock::now();' }]), a5 = A(['g/sender.cpp'], []);
  check(a1.run && a2.run && a3.run && !a4.run && !a5.run && a3.words.length === 1 && /atomic/.test(a3.why),
    '도는 조건 — threadedPaths 파일 · 폴더 패턴(net/) · 지운 줄의 atomic → 돎 / 낱말 조각만 있는 줄 · 이름 앞부분만 같은 파일(g/sender.cpp) → 해당 없음', [a1, a2, a3, a4, a5].map(x => (x.run ? '돎' : '없음')).join(' · '));
  // 판정 다섯 갈래 — 가짜 TSAN 출력(4.7 의 표)
  const RACE = '==================\nWARNING: ThreadSanitizer: data race (pid=7)\n  Read of size 8 at 0x1 by thread T2:\n    #0 f a.cpp:21\nSUMMARY: ThreadSanitizer: data race a.cpp:21 in f\n==================\nThreadSanitizer: reported 1 warnings\n';
  const CHECK = { code: 66, text: RACE };
  const cov = (over = {}) => Object.assign({ progress: { name: 'ticks', value: 20, expected: 20, done: true }, units: [{ name: 'p1', value: 100 }, { name: 'p2', value: 5 }] }, over);
  const ok = { applies: { run: true, why: '경로' }, env: { ok: true }, check: CHECK, build: { ok: true, source: 'h1' }, now: 'h1' };
  const J = (over, runs) => T.judge(Object.assign({}, ok, over, runs ? { runs } : {}));
  const clean = sc => ({ scene: sc, code: 0, text: 'done\n', coverage: cov() });
  const cases = [
    ['na', J({ applies: { run: false, why: '안 고침' } }), '해당 없음 — 도는 조건이 아님'],
    ['unverified', J({ env: { ok: false, why: 'wsl 없음' } }), '미검증 — 환경이 안 섬(WSL 없음)'],
    ['unverified', J({ check: { code: 0, text: 'race_check 200000\n' } }), '미검증 — 확인용에서 경고가 안 남'],
    ['pass', J({}, [clean('s1'), clean('s2')]), '통과 — 확인용 경고 있음 · 넷을 채움 · 경고 0건'],
    ['race', J({}, [clean('s1'), { scene: 's2', code: 66, text: RACE, coverage: cov() }]), '경합 — 본 검사에서 경고 1건(장면 하나)'],
    ['cannotCheck', J({}, [{ scene: 's1', code: 1, text: 'segfault\n', coverage: cov() }]), '검사 불능 — 경고 없이 끝 코드가 0 이 아님'],
    ['cannotCheck', J({}, [{ scene: 's1', code: 0, text: '', coverage: cov({ progress: { name: 'ticks', value: 7, expected: 20, done: false } }) }]), '검사 불능 — 중간에 끝남(틱 7/20)'],
    ['cannotCheck', J({}, [{ scene: 's1', code: 0, text: '', coverage: cov({ units: [{ name: 'p1', value: 100 }, { name: 'p2', value: 0 }] }) }]), '검사 불능 — 대상 구간 실행량 0'],
    ['cannotCheck', J({ now: 'h2' }, [clean('s1')]), '검사 불능 — 빌드 지문 다름(지은 소스 ≠ 지금 작업 폴더)'],
    ['cannotCheck', J({ build: { ok: false, why: 'g++ 오류' } }), '검사 불능 — TSAN 짓기 실패'],
    ['cannotCheck', J({}, [{ scene: 's1', code: 0, text: '', coverage: null, why: '보고 없음' }]), '검사 불능 — 지나간 양을 못 읽음'],
    ['cannotCheck', J({ now: 'h2' }, [{ scene: 's1', code: 66, text: RACE, coverage: cov() }]), '검사 불능 — 빌드 지문이 다르면 경고가 있어도 이 소스의 경합으로 안 셈'],
    ['race', J({}, [{ scene: 's1', code: 66, text: RACE, coverage: cov({ progress: { name: 'ticks', value: 3, expected: 20, done: false } }) }]), '경합 — 경고가 났으면 중간에 끝났어도 경합'],
  ];
  for (const [want, got, text] of cases) check(got.kind === want && got.label === T.LABEL[want], `판정 ${text} → ${T.LABEL[want]}`, `${got.kind} — ${got.why}`);
  const rc = J({}, [{ scene: 's1', code: 66, text: RACE, coverage: cov() }]);
  check(rc.check_warning && rc.check_warning.startsWith(T.CHECK_WARNING) && rc.warnings.length === 1 && /data race/.test(rc.warnings[0].line) && rc.runs[0].units.length === 2,
    '경합 판정의 기록 — 확인용 경고 줄 · 본 검사 경고 줄 · 장면별 실행량', `${rc.check_warning} · ${rc.warnings.map(w => w.line).join(' | ')}`);
  // 짓기 지문 — 셸의 sha256sum 꼴 출력을 읽어 지금 작업 폴더와 같은 값 · 파일을 바꾸거나 새로 만들면 다름 · 다른 확장자는 안 셈
  const wd = path.join(TMP, 'tsan-work');
  put(path.join(wd, 'core', 'a.cpp'), 'int a;\r\n'); put(path.join(wd, 'game', 'b.h'), '#pragma once\n'); put(path.join(wd, 'game', 'notes.txt'), 'x');
  const sha = f => crypto.createHash('sha256').update(fs.readFileSync(path.join(wd, f))).digest('hex');
  const out = `build done\nsource ${sha('core/a.cpp')}  core/a.cpp\nsource ${sha('game/b.h')}  game/b.h\nexe-sha256 ${'e'.repeat(64)}\n`;
  const pb = T.parseBuildOut(out);
  const h0 = T.manifestHash(pb.manifest), n0 = T.manifestHash(T.sourceNow(wd, pb.manifest));
  put(path.join(wd, 'game', 'b.h'), '#pragma once\n// 고침\n');
  const n1 = T.manifestHash(T.sourceNow(wd, pb.manifest));
  put(path.join(wd, 'game', 'b.h'), '#pragma once\n'); put(path.join(wd, 'game', 'c.cpp'), 'int c;\n');
  const n2 = T.manifestHash(T.sourceNow(wd, pb.manifest));
  check(pb.manifest.length === 2 && pb.exe_sha256 === 'e'.repeat(64) && pb.reused === false && h0 === n0 && n1 !== h0 && n2 !== h0,
    '짓기 지문 — 셸 출력(source <sha>  <경로>)을 읽은 값 = 지금 작업 폴더 · 파일을 고치면 다름 · 새 .cpp 를 만들면 다름 · .txt 는 안 셈', `${h0.slice(0, 8)} · 지금 ${n0.slice(0, 8)} · 고침 ${n1.slice(0, 8)} · 새 파일 ${n2.slice(0, 8)}`);
  check(T.decode(Buffer.from('배포판 없음\r\n', 'utf16le')).trim() === '배포판 없음' && T.decode(Buffer.from('There is no distribution\r\n', 'utf16le')).trim() === 'There is no distribution'
    && T.decode(Buffer.from('g++ 13.3.0 · 경고\n', 'utf8')) === 'g++ 13.3.0 · 경고\n' && T.wslPath('C:\\a\\b c\\d.sh') === '/mnt/c/a/b c/d.sh',
    'WSL 부르기 — wsl.exe 자신의 오류(UTF-16)와 리눅스 출력(UTF-8)을 둘 다 글자로 · 윈도 경로 → /mnt/<드라이브>/…', T.wslPath('C:\\a\\b c\\d.sh'));
  // 표적 연결부의 실행량 — 고친 파일 → 구간(송신 스레드 파일은 쓴 줄 수까지) · 목록에 없는 파일은 모든 구간 · 없는 구간 값은 null(→ 실행량 0)
  const tg = require('./adapters/target').create({ runRoot: path.join(TMP, 'tsan-adapter') });
  const rep = { done: true, ticks: 20, ticks_expected: 20, lines_written: 99, phases: ['input', 'move', 'view', 'batch', 'notify', 'submit'].map((name, i) => ({ name, work: i + 1 })) };
  const u = files => tg.tsan.coverage(rep, files.map(file => ({ file }))).units.map(x => `${x.name}=${x.value}`).join(',');
  const c1 = u(['game/send.cpp']), c2 = u(['game/view.cpp']), c3 = u(['game/tick.cpp']), c4 = tg.tsan.coverage(Object.assign({}, rep, { phases: [] }), [{ file: 'game/view.cpp' }]);
  check(c1 === 'submit=6,lines_written=99' && c2 === 'view=3' && c3.split(',').length === 6 && c4.units[0].value === null && T.judge(Object.assign({}, ok, { runs: [{ scene: 's', code: 0, text: '', coverage: c4 }] })).kind === 'cannotCheck',
    '표적 실행량 — send.cpp → submit + 쓴 줄 수 · view.cpp → view · tick.cpp → 여섯 구간 · 구간이 보고에 없으면 null → 검사 불능', `${c1} / ${c2} / ${c3}`);
});

// ── 반복 · 장시간 판(조각 13 · T8 의 판정 몫) — 4.6 판정(총량 ⑴ · 지속성 ⑵ · 옛 값 0 바닥 · 줄어드는 꼴) · 바퀴 결과 → 다음 일 · 후보 고르기(몫 기준 · 미결 건너뜀)
//   · 기대 거짓 채택 수(판정 난 바퀴만 더함) · 막는 쪽 알림(옛 판은 늘 · 새 판은 채택 때만) · 확정 커밋(저장소 뿌리일 때 준 파일만 · 트레일러 없음)
section('반복 · 장시간', () => {
  const LR = require('./lib/longrun');
  const LP = require('./lib/loop');
  const cfg = { segments: 6, totalFactor: 2, totalSlackPct: 0.5, persistFloorPct: 0.05, halfRatio: 0.5 };
  const MB = 1 << 20, KB = 1 << 10;
  const ramp = (start, steps) => steps.reduce((a, g) => [...a, a[a.length - 1] + g], [start]);   // 시작 값 + 구간 증가량 다섯 → 표본 여섯
  const flat = ramp(10 * MB, [0, 0, 0, 0, 0]);
  const J = (old, neu) => LR.judgeLong({ old, neu, cfg });
  const cases = [
    ['pass', flat, flat, '옛 · 새 다 평평 → 통과'],
    ['total', flat, ramp(10 * MB, [2 * MB, 2 * MB, 2 * MB, 2 * MB, 2 * MB]), '새 것이 구간마다 2MB(끝의 약 10%)씩 늚 → ⑴ 총량에서 빠짐(F7 꼴)'],
    ['persist', flat, ramp(10 * MB, [10 * KB, 10 * KB, 10 * KB, 10 * KB, 10 * KB]), '새 것이 구간마다 끝의 0.1%(10KB)씩 고르게 늚 → ⑴ 은 넘고(30KB ≤ 51KB) ⑵ 지속성에서 빠짐(F7b 꼴)'],
    ['pass', flat, ramp(10 * MB, [6 * MB, 0, 0, 0, 0]), '새 것이 첫 구간에 6MB 차고 멈춤 → 통과(F7c 꼴)'],
    ['pass', ramp(10 * MB, [-50 * KB, -50 * KB, -50 * KB, -50 * KB, -50 * KB]), flat, '옛 것이 뒤쪽에서 줄어듦(구간마다 −50KB) + 새 것 평평 → 통과(옛 L · s 를 0 으로 침)'],
    ['pass', flat, ramp(10 * MB, [0, 0, 20 * KB, 15 * KB, 9 * KB]), '새 것 뒤쪽 20 → 15 → 9KB — 합 44KB ≤ 51KB · 남은 증가 9KB 는 바닥 5KB 위지만 줄어드는 꼴(9 ≤ 20 × 0.5) → 통과'],
    ['persist', flat, ramp(10 * MB, [0, 0, 20 * KB, 15 * KB, 11 * KB]), '위와 같은데 끝이 11KB(> 20 × 0.5) → 줄어드는 꼴이 아니고 바닥도 넘음 → ⑵ 에서 빠짐'],
    ['pass', flat, ramp(10 * MB, [0, 0, 4 * KB, 4 * KB, 4 * KB]), '새 것이 구간마다 4KB(끝의 0.04% — 바닥 0.05% 밑) → 통과(읽기 흔들림으로 헛탈락하지 않음)'],
    ['unreadable', flat, flat.slice(0, 5), '새 표본 다섯(여섯이어야 함) → 못 읽음'],
    ['unreadable', [...flat.slice(0, 5), NaN], flat, '옛 표본에 수가 아닌 값 → 못 읽음'],
  ];
  for (const [want, old, neu, text] of cases) {
    const v = J(old, neu);
    check(v.kind === want && v.pass === (want === 'pass'), `장시간 판정 ${text}`, `${v.kind} — ${v.why}`);
  }
  const sh = J(ramp(10 * MB, [-50 * KB, -50 * KB, -50 * KB, -50 * KB, -50 * KB]), flat);
  check(sh.old.L === -150 * KB && sh.old.L_floor === 0 && sh.old.s_floor === 0 && Math.abs(sh.total.rhs - sh.old.end * 0.005) < 1e-6 && Math.abs(sh.persist.rhs - sh.old.end * 0.0005) < 1e-6,
    '옛 값 0 바닥 — 옛 L −150KB · s −50KB 를 0 으로 치고 허용량 = 끝 메모리(옛 판 마지막)의 0.5%', `옛 L ${sh.old.L / KB}KB → ${sh.old.L_floor} · 허용 ${(sh.total.rhs / KB).toFixed(1)}KB`);
  const big = J(flat, ramp(10 * MB, [0, 0, 400 * MB, 400 * MB, 400 * MB]));
  check(big.kind === 'total' && big.total.rhs === 10 * MB * 0.005, '끝 메모리는 옛 판 것 — 새 것이 샌 만큼 자기 허용량이 커지지 않음', `허용 ${(big.total.rhs / KB).toFixed(1)}KB · 새 끝 ${(big.new.end / MB).toFixed(0)}MB`);
  // 바퀴 결과 → 다음 일(갈래 전수)
  const acts = [['adopted', null, 'adopt'], ['rejected', 'slower', 'reject'], ['rejected', 'newFailed', 'reject'], ['rejected', 'tsanRace', 'reject'], ['fixFailed', 'noChange', 'fail'], ['fixFailed', 'buildFailed', 'fail'],
    ['blocked', 'different', 'undecide'], ['blocked', 'outOfScope', 'fail'], ['undecided', 'newNoisy', 'undecide'], ['undecided', 'tsanCannotCheck', 'undecide'],
    ['noCandidate', 'noCandidate', 'stop'], ['cannotStart', 'notReady', 'stop'], ['unreadable', 'sameUnreadable', 'stop'], ['stopped', 'oldFailed', 'stop'], ['이상한갈래', null, 'stop']];
  const badAct = acts.filter(([k, c, w]) => LP.actionOf(k, c) !== w);
  check(!badAct.length, `바퀴 결과 → 다음 일 ${acts.length}갈래 — 채택 · 기각(새 것이 못 버팀 · 경합 포함) · 후보 실패(범위 밖 포함) · 미결(결과 같음 어긋남 포함) · 멈춤(모르는 갈래도)`, badAct.map(([k, c]) => `${k}/${c} → ${LP.actionOf(k, c)}`).join(' · ') || '전부 맞음');
  // 후보 고르기 — 미결 건너뜀 · 몫이 가장 큰 것 · 기준 2% 는 포함 · 다 미만이면 belowShare · 다 미결이면 noneLeft
  const C = (rank, fn, share) => ({ rank, function: fn, file: 'g/' + fn + '.cpp', share });
  const cs = [C(1, 'a', 0.5), C(2, 'b', 0.3), C(3, 'c', 0.02), C(4, 'd', 0.019)];
  const p1 = LP.pickCandidate(cs, new Set(), 2), p2 = LP.pickCandidate(cs, new Set([LP.keyOf(cs[0])]), 2);
  const p3 = LP.pickCandidate(cs, new Set([LP.keyOf(cs[0]), LP.keyOf(cs[1])]), 2), p4 = LP.pickCandidate(cs, new Set(cs.slice(0, 3).map(LP.keyOf)), 2);
  const p5 = LP.pickCandidate(cs, new Set(cs.map(LP.keyOf)), 2), p6 = LP.pickCandidate([C(1, 'x', 0.1), C(2, 'y', 0.4)], new Set(), 2);
  check(p1.pick.function === 'a' && p2.pick.function === 'b' && p3.pick.function === 'c' && p4.stop === 'belowShare' && p4.left.length === 1 && p5.stop === 'noneLeft' && p6.pick.function === 'y',
    '후보 고르기 — 1위 · 1위 미결이면 2위 · 몫 2.0% 는 고름 · 1.9% 만 남으면 「기준 몫 미만」 · 다 미결이면 「남은 후보 없음」 · 순위보다 몫', [p1, p2, p3, p4, p5, p6].map(p => p.pick ? p.pick.function : p.stop).join(' · '));
  // 기대 거짓 채택 수 — 판정이 난 바퀴(쌍 차가 있음)의 추정 거짓 채택률만 더함
  const rr = (rate, upper, gains) => ({ compare: { fixed: { thresholds: { T: { value: 3, rate, upper } }, verdict: { gains } } } });
  const rows = [rr(0.02, 0.04, [1, 2, 3, 4]), rr(0.03, 0.05, [1, 1, 1, 1]), rr(0.5, 0.9, null), {}].map((x, i) => ({ n: i + 1, false_rate: LP.falseRateOf(x) }));
  const fa = LP.falseAdoptions(rows);
  check(fa.judged === 2 && Math.abs(fa.expected - 0.05) < 1e-9 && Math.abs(fa.expected_upper - 0.09) < 1e-9, '기대 거짓 채택 수 = 판정 난 바퀴 둘의 추정값 합(0.02 + 0.03) · 상한 합 — 판정 없이 끝난 바퀴는 안 더함', JSON.stringify(fa));
  // 막는 쪽 알림 — 옛 판은 늘 · 새 판은 그 묶음을 채택했을 때만
  const mv = (role, moved) => ({ compare: { fixed: { batches: [{ launches: [{ role: 'old', seq: 1, moved: null }, { role, seq: 2, moved }] }] } } });
  check(LP.movedOf(mv('old', '통신 스레드'), false) && LP.movedOf(mv('new', '통신 스레드'), true) && !LP.movedOf(mv('new', '통신 스레드'), false) && !LP.movedOf(mv('new', null), true),
    '막는 쪽이 옮겨 감 — 옛 판 알림은 기각 바퀴에서도 · 새 판 알림은 채택 바퀴에서만 · 알림 없으면 안 멈춤', 'ok');
  // 확정 커밋 — 임시 저장소(뿌리)에서 준 파일만 · 메시지 그대로(트레일러 없음) · 하위 폴더 · 저장소 밖은 안 함
  const g = (cwd, args) => spawnSync('git', [...GIT_ID, ...args], { cwd, encoding: 'utf8', windowsHide: true });
  const repo = path.join(TMP, 'commit-repo');
  put(path.join(repo, 'game', 'a.cpp'), 'int a;\n'); put(path.join(repo, 'game', 'b.cpp'), 'int b;\n'); put(path.join(repo, 'sub', 'x.txt'), 'x\n');
  g(repo, ['init', '-q']); g(repo, ['add', '-A']); g(repo, ['commit', '-q', '-m', 'init']);
  put(path.join(repo, 'game', 'a.cpp'), 'int a = 1;\n'); put(path.join(repo, 'game', 'b.cpp'), 'int b = 1;\n');
  const env0 = Object.assign({}, process.env);
  process.env.GIT_AUTHOR_NAME = process.env.GIT_COMMITTER_NAME = 't'; process.env.GIT_AUTHOR_EMAIL = process.env.GIT_COMMITTER_EMAIL = 't@t';
  const c1 = LR.commitFiles(repo, ['game/a.cpp'], '성능 공정 확정 — a\n\n- 장시간 판 통과');
  const c2 = LR.commitFiles(path.join(repo, 'sub'), ['x.txt'], 'x'), c3 = LR.commitFiles(TMP, ['x'], 'x');
  for (const k of ['GIT_AUTHOR_NAME', 'GIT_COMMITTER_NAME', 'GIT_AUTHOR_EMAIL', 'GIT_COMMITTER_EMAIL']) { if (env0[k] === undefined) delete process.env[k]; else process.env[k] = env0[k]; }
  const shown = g(repo, ['show', '--name-only', '--format=%B', 'HEAD']).stdout, count = g(repo, ['rev-list', '--count', 'HEAD']).stdout.trim(), dirty = g(repo, ['status', '--short']).stdout.trim();
  check(c1.done && count === '2' && /game\/a\.cpp/.test(shown) && !/game\/b\.cpp/.test(shown) && !/Co-Authored-By|Claude/i.test(shown) && dirty === 'M game/b.cpp' && !c2.done && /뿌리가 아님/.test(c2.why) && !c3.done,
    '확정 커밋 — 저장소 뿌리에서 준 파일(a.cpp)만 · 메시지 그대로 · 다른 변경(b.cpp)은 안 담음 · 하위 폴더 · 저장소 밖은 안 함', `${c1.done ? c1.hash.slice(0, 7) : c1.why} · 커밋 ${count} · 남은 변경 ${dirty} · ${c2.why} · ${c3.why}`);
});

// ── 결과 폴더 · 디스크 여유(묶음 5 수리) — 가짜 리포 뿌리(임시 폴더)의 build-vs/perf-runs 에서. 진짜 결과 폴더는 안 건드린다
//   돌려 쓰기: 최근 K 개만 · 지금 판 · 도는 중인 판 · 고정한 판은 남김 · 꼴이 아닌 이름 · 다른 부모는 손대지 않음 · 같은 초의 번호(-2 · -10)를 숫자로
//   디스크 여유: 문턱이 크면 막고 드라이브 · 여유 MB 를 냄 · 0 이면 통과 · 도구 셋(answer-test · mutate-perf · perf.js)이 시작 전에 멈춤 · 돌려 쓰기가 도구에 이어져 있음
// ── MMO 준비(조각 20) — adapters/mmo-zone-ready.js. 가짜 「원 리포」 · 가짜 작업 폴더(git 이 준비물을 무시) — 준비물 하나가 빠지면 ready 가 그 이름을 냄 ·
//   fill 은 빠진 것만 바이트 그대로 복사하고 sha256 이 원본과 같음 · git status 에 안 나옴을 본다. 암호 파일은 가짜 값(진짜 암호 파일은 안 읽는다)
section('MMO 준비', () => {
  const READY = require('./adapters/mmo-zone-ready');
  const from = path.join(TMP, 'mmo-origin'), root = path.join(TMP, 'mmo-work');
  const body = item => (item === READY.SECRET ? 'Password=fake-not-secret\r\n' : `fake ${item}\n`);
  for (const [item, kind] of READY.COPY) put(path.join(from, item, kind === 'dir' ? 'index.js' : ''), body(item));
  put(path.join(root, '.gitignore'), '*.dll\nRun/bin/DbPassword.local.ini\nWebClient/node_modules/\nMonitoring/prometheus-*/\nbuild-vs/\n');
  put(path.join(root, 'MMOServer', 'a.cpp'), 'int a;\n');
  // 전역 무시 목록(내 PC 의 core.excludesFile — *.dll 을 무시함)을 끄고 이 폴더의 .gitignore 만으로 보게 한다
  const noGlobal = path.join(TMP, 'mmo-empty-excludes');
  put(noGlobal, '');
  for (const a of [['init', '-q'], ['config', 'core.excludesFile', noGlobal], ['add', '-A'], [...GIT_ID, 'commit', '-qm', 't']]) spawnSync('git', a, { cwd: root });
  const miss0 = READY.ready(root, { build: false });
  check(READY.COPY.every(([item]) => miss0.some(m => m.startsWith(item + ' 없음'))) && miss0.length === READY.COPY.length, `준비물 ${READY.COPY.length}개가 다 없는 폴더 → ready 가 이름 ${READY.COPY.length}개`, miss0.join(' / '));
  const recs = READY.fill(root, from);
  check(recs.length === READY.COPY.length && recs.every(r => r.copied && r.same === true && r.ignored === true && !r.why), 'fill — 빠진 것만 복사 · sha256 원본과 같음 · git status 에 안 나옴(무시됨)', recs.map(r => `${r.item} ${r.copied ? '복사' : '-'} ${r.same} ${r.ignored}`).join(' / '));
  check(READY.ready(root, { build: false }).length === 0, 'fill 뒤 ready → 빠진 것 없음');
  for (const [item, kind] of READY.COPY) {
    const p = path.join(root, item, kind === 'dir' ? 'index.js' : '');
    const keepBytes = fs.readFileSync(p);
    fs.unlinkSync(p);
    const m = READY.ready(root, { build: false });
    check(m.length === 1 && m[0].startsWith(item + ' 없음'), `${item} 하나만 빠짐 → ready 가 그 이름 하나`, m.join(' / '));
    fs.writeFileSync(p, keepBytes);
  }
  // 암호 파일 — 있는데 Password= 가 비면 빠짐으로(값은 안 냄)
  const sec = path.join(root, READY.SECRET), secBytes = fs.readFileSync(sec);
  fs.writeFileSync(sec, 'Password=\r\n');
  const ms = READY.ready(root, { build: false });
  check(ms.length === 1 && /Password= 가 비어 있음/.test(ms[0]) && !/fake-not-secret/.test(ms.join('')), '암호 파일의 Password= 가 비면 → 「비어 있음」 하나 · 값은 안 찍음', ms.join(' / '));
  fs.writeFileSync(sec, secBytes);
  // 원본과 다른 바이트가 이미 있으면 덮지 않고 「다름」
  fs.writeFileSync(path.join(root, READY.COPY[0][0]), 'changed\n');
  const r2 = READY.fill(root, from).find(r => r.item === READY.COPY[0][0]);
  check(r2 && r2.copied === false && r2.same === false, 'fill — 이미 있는 파일은 덮지 않고 원본과 다르면 「다름」', JSON.stringify(r2));
  // 추적 파일이 되는 자리(무시 안 됨)면 「git status 에 나옴」
  const loose = path.join(TMP, 'mmo-work-noignore');
  put(path.join(loose, 'MMOServer', 'a.cpp'), 'int a;\n');
  for (const a of [['init', '-q'], ['config', 'core.excludesFile', noGlobal], ['add', '-A'], [...GIT_ID, 'commit', '-qm', 't']]) spawnSync('git', a, { cwd: loose });
  const r3 = READY.fill(loose, from).find(r => r.item === READY.COPY[0][0]);
  check(r3 && r3.ignored === false, 'fill — git 이 무시하지 않는 자리에 복사하면 「git status 에 나옴」', JSON.stringify(r3));
  // 빌드 쪽 — 구성 결과의 Release 디버그 정보 형식(빈 값 · 채운 값)
  const vcx = (fmt) => `<Project><ItemDefinitionGroup Condition="'$(Configuration)|$(Platform)'=='Debug|x64'"><ClCompile><DebugInformationFormat>ProgramDatabase</DebugInformationFormat></ClCompile></ItemDefinitionGroup><ItemDefinitionGroup Condition="'$(Configuration)|$(Platform)'=='Release|x64'"><ClCompile><DebugInformationFormat>${fmt}</DebugInformationFormat></ClCompile></ItemDefinitionGroup></Project>`;
  put(path.join(root, 'build-vs', 'MMOServer.vcxproj'), vcx('\r\n      '));
  const d0 = READY.releaseDebugFormat(root);
  check(d0.ok === false && /비어 있음/.test(d0.why), 'Release 디버그 정보 형식이 빈 구성 → 거짓(Debug 칸의 값을 안 빌려 옴)', JSON.stringify(d0));
  put(path.join(root, 'build-vs', 'MMOServer.vcxproj'), vcx('ProgramDatabase'));
  check(READY.releaseDebugFormat(root).value === 'ProgramDatabase', 'Release 디버그 정보 형식이 채워진 구성 → 그 값');
  check(READY.configureArgs(root).includes(`-DCMAKE_CXX_FLAGS_RELEASE=${READY.CXX_FLAGS_RELEASE}`) && /\/Zi\b/.test(READY.CXX_FLAGS_RELEASE), '구성 인자 — Release 컴파일 옵션에 /Zi');
});

// ── 작업 폴더가 git 폴더(조각 16) — 연결부 mmo-zone 의 작업 폴더는 리포 뿌리다. 목록 · 사본 · 되돌리기가 빌드 폴더 · .git 을 걷거나 옮기지 않는가
section('작업 폴더가 git 폴더', () => {
  const { listFiles, dirHash } = require('./lib/srchash');
  const { backupWork, restoreDir } = require('./lib/fix');
  const g = path.join(TMP, 'gitwork');
  const noGlobal = path.join(TMP, 'gitwork-empty-excludes');
  put(noGlobal, '');
  put(path.join(g, '.gitignore'), 'build-x/\n');
  put(path.join(g, 'src', 'a.cpp'), 'int a;\n');
  put(path.join(g, 'src', 'gone.cpp'), 'int g;\n');
  for (const a of [['init', '-q'], ['config', 'core.excludesFile', noGlobal], ['add', '-A'], [...GIT_ID, 'commit', '-qm', 't']]) spawnSync('git', a, { cwd: g });
  put(path.join(g, 'build-x', 'big.obj'), 'x');
  put(path.join(g, 'src', 'new.h'), 'int n;\n');
  fs.unlinkSync(path.join(g, 'src', 'gone.cpp'));
  const L = listFiles(g);
  check(L.mode === 'git' && JSON.stringify(L.files) === JSON.stringify(['.gitignore', 'src/a.cpp', 'src/new.h']), 'git 작업 폴더 목록 — 추적 + 무시 안 된 새 파일 · 무시된 빌드 폴더 · .git · 지운 추적 파일은 빠짐', JSON.stringify(L));
  // git 이 아닌 폴더 — 다 걷되 안쪽 .git 은 뺀다(지문도 같이)
  const w = path.join(TMP, 'walkwork');
  put(path.join(w, 'sub', 'a.txt'), 'a');
  put(path.join(w, 'sub', '.git', 'HEAD'), 'ref: x');
  const W = listFiles(w), h1 = dirHash(w);
  put(path.join(w, 'sub', '.git', 'index'), 'changed');
  const h2 = dirHash(w);
  check(W.mode === 'walk' && JSON.stringify(W.files) === JSON.stringify(['sub/a.txt']) && h1.ok && h1.hash === h2.hash, 'git 아닌 폴더 — 다 걷되 .git 은 목록 · 지문에서 빠짐(.git 안이 바뀌어도 지문 같음)', JSON.stringify([W, h1.hash === h2.hash]));
  // 사본 · 되돌리기 — AI 가 한 일 흉내(고침 · 새 폴더의 새 파일 · 무시된 자리에 쓰기)
  const bk = path.join(TMP, 'gitwork-backup');
  const before = backupWork(g, bk);   // runFix 가 AI 앞에 부르는 그 함수
  check(before.size === 3 && !fs.existsSync(path.join(bk, 'build-x')) && !fs.existsSync(path.join(bk, '.git')) && fs.readFileSync(path.join(bk, 'src', 'new.h'), 'utf8') === 'int n;\n', '사본 — 목록 파일만 바이트 그대로(빌드 폴더 · .git 은 안 옮김)');
  fs.writeFileSync(path.join(g, 'src', 'a.cpp'), 'int a2;\n');
  put(path.join(g, 'src', 'deep', 'more', 'x.cpp'), 'x');
  put(path.join(g, 'build-x', 'other.obj'), 'y');
  const r = restoreDir(g, bk, before);
  check(r.ok && fs.readFileSync(path.join(g, 'src', 'a.cpp'), 'utf8') === 'int a;\n' && !fs.existsSync(path.join(g, 'src', 'deep')) && fs.existsSync(path.join(g, 'build-x', 'other.obj')) && fs.existsSync(path.join(g, '.git', 'HEAD')),
    '되돌리기 — 고친 파일은 원래 바이트 · 새 파일과 그 새 폴더는 지움 · 무시된 자리 · .git 은 그대로', JSON.stringify(r));
});

// ── MMO 표본 스레드(조각 16) — 존 서버의 게임 스레드는 이름이 없다(SetThreadDescription 을 안 부름) → 일한 스택에 그 함수가 든 스레드 가운데 일한 표본이 가장 많은 것
section('MMO 표본 스레드', () => {
  const { analyze, attachDelay } = require('./lib/find');
  const fn = 'CGameServer::GameLoopThread';
  const T = (tid, worked, stack) => ({ tid, name: '', looks: worked, worked, waited: 0, stacks: [{ stack, samples: worked }] });
  const sample = { threads: [
    T(11, 900, 'MMOServer!CIocpWorker::Run@Worker.cpp:10;MMOServer!Busy@b.cpp:5'),
    T(12, 120, `MMOServer!${fn}@GameServer.cpp:250;MMOServer!CGameServer::Tick@GameServer.cpp:300`),
    T(13, 40, `MMOServer!${fn}@GameServer.cpp:250;MMOServer!Other@o.cpp:7`),
  ] };
  const r = analyze(sample, { thread: { func: fn }, module: 'MMOServer' }, null, { minWorked: 1, minSharePct: 0 });
  check(r.thread && r.thread.tid === 12 && r.counts.worked === 120, '함수로 고르기 — 그 함수가 든 스레드 둘 가운데 일한 표본이 많은 쪽(일을 더 한 다른 스레드는 안 고름)', JSON.stringify([r.kind, r.thread, r.counts && r.counts.worked]));
  const none = analyze(sample, { thread: { func: 'NoSuch::Func' }, module: 'MMOServer' }, null, { minWorked: 1 });
  check(none.kind === 'unreadable' && /NoSuch::Func/.test(none.why), '그 함수가 든 스레드가 없으면 「못 읽음」(아무 스레드로 넘어가지 않음)', none.why);
  const byName = analyze({ threads: [Object.assign(T(21, 50, 'a!f@f.cpp:1'), { name: 'S1' })] }, { thread: { name: 'S1' } }, null, { minWorked: 1, minSharePct: 0 });
  check(byName.thread && byName.thread.tid === 21, '이름으로 고르기는 그대로(표적 연결부)', JSON.stringify(byName.thread));
  // 붙는 때 — 표적 장면(준비 0)은 attachDelayMs 그대로 · MMO 장면은 준비 300초 뒤
  const base = require('./lib/paths').config().find.attachDelayMs;
  check(attachDelay({ scenes: [{ name: 'dense', warmup: 0 }] }, 'dense') === base && attachDelay({ scenes: [{ name: 'commit-load', warmup: 300 }] }, 'commit-load') === Math.max(base, 300000),
    `표본 붙는 때 — 준비 0 장면 ${base}ms · 준비 300초 장면 300000ms`);
});

// ── MMO 설정 사본(조각 16) — adapters/mmo-zone.js 의 INI 바이트 고치기. CP949 본문 · 무BOM · CRLF 를 그대로 두고 [절] 안의 ASCII 열쇠 줄 값만
section('MMO 설정 사본', () => {
  const { setIni, getIni } = require('./adapters/mmo-zone');
  const ko = Buffer.from([0xb0, 0xa1, 0xb3, 0xaa]).toString('latin1');   // CP949 「가나」 바이트
  const src = `[Other]\r\nPort=1\r\n[Server]\r\n; ${ko} 주석\r\nPort=6000\r\nMonitorPort = 9090\r\n[DB]\r\nDatabase=gamedb\r\nSavePeriodSec=300\r\n`;   // 같은 열쇠(Port)가 앞 절에 먼저 있다
  let t = setIni(src, 'Server', 'Port', '44400');
  t = setIni(t, 'Server', 'MonitorPort', '44401');
  t = setIni(t, 'DB', 'Database', 'gamedb_test');
  const want = src.replace('Port=6000', 'Port=44400').replace('MonitorPort = 9090', 'MonitorPort = 44401').replace('Database=gamedb\r', 'Database=gamedb_test\r');
  check(t === want && Buffer.from(t, 'latin1').includes(Buffer.from([0xb0, 0xa1, 0xb3, 0xaa])), '열쇠 셋만 바뀜 — 앞 절의 같은 열쇠(Port) · CP949 주석 바이트 · CRLF 그대로', JSON.stringify(t.slice(0, 80)));
  check(getIni(t, 'Server', 'Port') === '44400' && getIni(t, 'Other', 'Port') === '1' && getIni(t, 'DB', 'SavePeriodSec') === '300', '다시 읽기 — 절마다 제 값 · 저장 주기 그대로');
  let threw = '';
  try { setIni(src, 'DB', 'NoSuchKey', '1'); } catch (e) { threw = e.message; }
  check(/설정 열쇠를 못 찾음: \[DB\] NoSuchKey/.test(threw), '없는 열쇠 → 예외(조용히 기본값으로 떨어지지 않게)', threw);
  threw = '';
  try { setIni(src, 'Server', 'Port', '가'); } catch (e) { threw = e.message; }
  check(/ASCII/.test(threw), 'ASCII 가 아닌 값 → 예외', threw);
});

// ── 한계 찾기(12-17) — lib/limit.js 를 가짜 판(인원 → 결과 차례표)으로. 값 하나가 아니라 판 수 · 단계 수 · 넘긴 인원 차례를 센다
//   + 반씩 좁히기 · 한계 기록(lib/loadref.js) → 커밋 비교 인원(measureOne · 흔들림 표본 열쇠) · 여유 판(headroom · checkCore) · 연결부 mmo-zone 의 판마다 인원(iniPlan · loadOf · writeCopies)
section('한계 찾기', async () => {
  const { limitCore, verdictOf } = require('./lib/limit');
  const OUTS = ['ok', 'requiredFail', 'contaminated', 'unreadable', 'notReady', 'cannotLaunch', 'died', 'timeout', 'wrongBundle', 'settingsMismatch', 'nosuch'];
  const cnt = {};
  for (const o of OUTS) { const v = verdictOf(o, false); cnt[v] = (cnt[v] || 0) + 1; }
  check(JSON.stringify(cnt) === JSON.stringify({ pass: 1, fail: 1, again: 1, unreadable: 1, cannotStart: 2, stop: 5 }), '판 결과 열한 갈래 → 통과 1 · 실패 1 · 다시 1 · 못 읽음 1 · 시작 못 함 2 · 멈춤 5', JSON.stringify(cnt));
  check(verdictOf('ok', true) === 'again' && verdictOf('requiredFail', true) === 'again', '관문 어김이 붙은 통과 · 실패 → 다시 잰다');
  const { saveLimit, readLimit, loadAt, limitFile } = require('./lib/loadref');
  const adapter = { name: 'fake', load: { unit: '명', current: () => 0 } };
  let n = 0;
  // script = (인원, 그 인원 몇 번째) → 결과. contam 은 '+c' 꼬리. 판마다 뿌리를 새로(한계 기록 limit.json 이 판 묶음 뿌리에 쌓이므로)
  const fakeMeasure = (script, runRoot, seen) => {
    const used = {};
    return async ({ perRun }) => {
      seen.push(perRun.load);
      if (seen.length > 60) throw new Error('판 60개 넘음 — 멈추는 규칙이 안 걸림');   // 고장 난 규칙이 끝없이 돌지 않게
      used[perRun.load] = (used[perRun.load] || 0) + 1;
      const [outcome, c] = script(perRun.load, used[perRun.load]).split('+');
      return { outcome, why: outcome, runDir: path.join(runRoot, String(seen.length)), contam: c ? [{ check: 'idle' }] : [] };
    };
  };
  const above = (x, more = {}) => (load, k) => more[load] ? more[load][Math.min(k, more[load].length) - 1] : load >= x ? 'requiredFail' : 'ok';
  const go = async (script, args, ad = adapter) => {
    const runRoot = path.join(TMP, `limit-${++n}`); fs.mkdirSync(runRoot, { recursive: true });
    const seen = [];
    const r = await limitCore(Object.assign({ adapter: ad, bundle: { dir: runRoot, hash: 'h' }, scene: 's', runRoot, root: runRoot, measure: fakeMeasure(script, runRoot, seen),
      from: 1000, to: 2000, resolution: 0.02, confirmRuns: 2, retries: 3 }, args));
    return Object.assign(r, { seen, wrote: fs.existsSync(r.file), lim: readLimit(runRoot, ad.name, 's'), limOther: readLimit(runRoot, ad.name, 't') });
  };
  let r = await go(above(1500));
  check(r.record.reason === 'boundary' && r.exit === EXIT.ok && r.record.limit === 1484 && r.record.fail_at === 1500 && r.seen.join() === '1000,1500,1500,1500,1250,1375,1437,1468,1484' && r.wrote,
    '1500 부터 실패 → 반씩 좁혀 한계 1484 · 실패 1500 · 판 아홉(실패 인원만 세 판)', `${r.record.reason} ${r.record.limit} ${r.seen.join()}`);
  check(r.lim.entry && r.lim.entry.limit === 1484 && r.lim.entry.fail_at === 1500 && r.saved === limitFile(r.record.bundle.dir) && !!r.limOther.none, '경계 → 판 묶음 뿌리 limit.json 에 장면 s 의 한계 1484 를 적음(다른 장면 t 는 없음)', JSON.stringify(r.lim));
  r = await go(above(1600, { 1500: ['requiredFail', 'ok', 'ok'] }));
  check(r.record.steps[1].load === 1500 && r.record.steps[1].verdict === 'wobble' && r.record.limit === 1593 && r.record.reason === 'boundary' && r.seen.length === 12,
    '1500 세 판 중 1판 실패 → 흔들림 = 버틴 것으로 셈 → 그 위에서 한계 1593 · 차 32 = 폭 32 에서 멈춤(판 열둘)', `${r.record.steps.map(s => s.load + ':' + s.verdict).join()} → ${r.record.limit}`);
  r = await go(above(0, { 1000: ['requiredFail', 'requiredFail', 'ok'] }));
  check(r.record.reason === 'belowFrom' && r.exit === EXIT.cannotStart && r.record.limit === null && r.seen.length === 3 && !r.lim.entry,
    '시작 인원부터 과반 실패 → 범위를 다시 · 시작 못 함 2 · 기록 안 함', `${r.record.reason} ${r.seen.length}`);
  r = await go(above(99999));
  check(r.record.reason === 'reachedTo' && r.exit === EXIT.cannotStart && r.seen[r.seen.length - 1] === 2000 && !r.lim.entry && r.seen.length === 7,
    '끝 인원까지 다 버팀 → 마지막에 끝 인원 2000 을 돌려 확인 · 범위를 다시 · 기록 안 함', r.seen.join());
  r = await go(above(2000));
  check(r.record.reason === 'boundary' && r.record.fail_at === 2000 && r.record.limit === 1968 && r.lim.entry,
    '끝 인원 2000 에서만 실패 → 한계 1968 · 실패 2000 · 기록', `${r.record.limit} ${r.record.fail_at}`);
  r = await go(above(99999), { from: 1500, to: 1500 });
  check(r.record.reason === 'reachedTo' && r.seen.join() === '1500', '시작 = 끝 인원이 버팀 → 판 하나 · 끝까지 버팀', r.seen.join());
  r = await go(above(1500, { 1000: ['contaminated', 'ok+c', 'ok'] }));
  check(r.seen.slice(0, 3).join() === '1000,1000,1000' && r.record.steps[0].runs.length === 3 && r.record.steps[0].verdict === 'pass',
    '오염 · 관문 어김 붙은 통과 → 같은 인원을 다시(버린 판도 기록)', r.seen.slice(0, 4).join());
  r = await go(above(1500, { 1500: ['requiredFail+c', 'requiredFail', 'requiredFail', 'requiredFail'] }));
  check(r.record.steps[1].runs.length === 4 && r.record.steps[1].verdict === 'fail', '관문 어김 붙은 실패 → 버리고 다시 · 그 뒤 세 판으로 판정', `${r.record.steps[1].runs.length}`);
  r = await go(() => 'contaminated');
  check(r.record.reason === 'noRun' && r.exit === EXIT.stopped && r.seen.length === 3 && r.record.limit === null, '같은 인원 세 번 다 오염 → 판을 못 얻음 · 멈춤 5', `${r.record.reason} ${r.seen.length}`);
  r = await go(above(99999, { 1500: ['died'] }));
  check(r.record.reason === 'stop' && r.exit === EXIT.stopped && r.record.limit === 1000 && !r.lim.entry, '죽은 판 → 그 자리에서 멈춤(한계로 안 읽음) · 여기까지 버틴 1000 은 남김 · 기록 안 함', `${r.record.reason} ${r.record.limit}`);
  r = await go(above(99999, { 1500: ['unreadable'] }));
  check(r.record.reason === 'unreadable' && r.exit === EXIT.unreadable, '못 읽은 판 → 못 읽음 4', r.record.reason);
  r = await go(above(99999, { 1500: ['requiredFail', 'died'] }));
  check(r.record.reason === 'stop' && r.seen.length === 3, '더 돌리는 판이 죽음 → 멈춤', `${r.record.reason} ${r.seen.length}`);
  r = await go(above(1500), {}, { name: 'noload' });
  check(r.exit === EXIT.cannotStart && r.seen.length === 0 && /load 없음/.test(r.record.stop.why), '연결부에 load 가 없음 → 시작 못 함 · 판 0', r.record.stop.why);
  for (const [bad, re] of [[{ to: 999 }, /끝 인원/], [{ to: null }, /끝 인원/], [{ resolution: 0 }, /멈추는 폭/], [{ resolution: 1 }, /멈추는 폭/], [{ from: 0 }, /시작 인원/]]) {
    r = await go(above(1500), bad);
    check(r.exit === EXIT.cannotStart && r.seen.length === 0 && re.test(r.record.stop.why), `인자 ${JSON.stringify(bad)} → 시작 못 함 · 판 0`, r.record.stop.why);
  }
  r = await go(above(1500), { confirmRuns: 0 });
  check(r.record.limit === 1484 && r.seen.length === 7, '더 돌릴 판 0 → 처음 실패에서 바로 못 버팀(판 일곱)', `${r.seen.length}`);

  // 부하 기준 — 한계 기록 → 인원
  const lr = path.join(TMP, 'loadref');
  let la = loadAt(lr, adapter, 's', 0.7);
  check(/파일이 없음/.test(la.why || ''), '한계 기록 파일이 없음 → 인원을 못 정함(까닭에 「없음」)', la.why);
  put(limitFile(lr), '{깨진');
  la = loadAt(lr, adapter, 's', 0.7);
  let threw = ''; try { saveLimit(lr, 'fake', 's', { limit: 1 }); } catch (e) { threw = e.message; }
  check(/못 읽음/.test(la.why || '') && /덮지 않음/.test(threw), '깨진 기록 → 「못 읽음」(없음과 가름) · 덮어쓰지 않음', `${la.why} / ${threw}`);
  fs.rmSync(limitFile(lr));
  saveLimit(lr, 'fake', 's', { limit: 5599 }); saveLimit(lr, 'other', 's', { limit: 10 }); saveLimit(lr, 'fake', 't', { limit: 2000 });
  check(loadAt(lr, adapter, 's', 0.7).load === 3919 && loadAt(lr, adapter, 's', 0.9).load === 5039 && loadAt(lr, { name: 'other' }, 's', 0.7).load === 7 && loadAt(lr, adapter, 't', 0.7).load === 1400
    && /없음/.test(loadAt(lr, { name: 'other' }, 't', 0.7).why) && /비율/.test(loadAt(lr, adapter, 's', 1.2).why) && /비율/.test(loadAt(lr, adapter, 's', 0).why),
    '한계 5599 → 70% 3919 · 90% 5039(내림) · 연결부 · 장면마다 따로(장면 t 2000 → 1400 · 다른 연결부의 t 는 없음) · 비율 0 · 1 넘음은 거부');
  const { noiseKey, compareScene, collectNoise } = require('./lib/compare');
  const { config } = require('./lib/paths');
  const lad = { name: 'fake', load: adapter.load, scenes: [{ name: 's', warmup: 1, window: 2, required: true }], metrics: { primary: { name: 'p', better: 'higher' }, secondary: { name: 'q', better: 'higher' } } };
  check(noiseKey(lad, 's') === 'fake|s|p|3' && noiseKey(lad, 's', 3919) === 'fake|s|p|3|3919명', '흔들림 표본 열쇠 — 인원을 붙임(한계가 바뀌면 옛 표본을 안 씀) · 인원 없으면 그대로');
  let calls = 0;
  const countM = async () => { calls++; return { outcome: 'ok', runDir: TMP, contam: [] }; };
  const empty = path.join(TMP, 'no-limit');
  const cs = await compareScene({ adapter: lad, scene: 's', oldB: { hash: 'o' }, newB: { hash: 'n' }, noiseFile: path.join(empty, 'noise.json'), cfg: config(), runRoot: empty, root: empty, measure: countM });
  const cn = await collectNoise({ adapter: lad, scene: 's', bundle: { hash: 'o' }, pairs: 4, noiseFile: path.join(empty, 'noise.json'), cfg: config(), runRoot: empty, root: empty, measure: countM });
  check(cs.verdict.kind === 'stopped' && /인원을 못 정함/.test(cs.verdict.why) && cn.ok === false && cn.kind === 'stopped' && calls === 0, '한계 기록 없음 → 교대 비교 · 흔들림 표본 모두 판 0 으로 멈춤', `${cs.verdict.kind} ${cn.kind} 판 ${calls}`);
  const loads = [];
  const stopM = async ({ scene }) => { loads.push(scene); return { outcome: 'cannotLaunch', why: '여기서 멈춤', runDir: TMP, contam: [] }; };
  const withS = path.join(TMP, 'limit-s');
  saveLimit(withS, 'fake', 's', { limit: 5599 });
  const cs2 = await compareScene({ adapter: lad, scene: 's', oldB: { hash: 'o' }, newB: { hash: 'n' }, noiseFile: path.join(withS, 'noise.json'), cfg: config(), runRoot: withS, root: withS, measure: stopM });
  await collectNoise({ adapter: lad, scene: 's', bundle: { hash: 'o' }, pairs: 4, noiseFile: path.join(withS, 'noise.json'), cfg: config(), runRoot: withS, root: withS, measure: stopM });
  check(!/인원을 못 정함/.test(cs2.verdict.why || '') && loads.join() === 's', '장면 s 의 한계가 있으면 인원 때문에 멈추지 않음 — 교대 비교(표본이 없어 판 전에 멈춤) · 흔들림 표본은 판을 띄움(인원은 measureOne 이 같은 장면 열쇠로 채움)', `${cs2.verdict.why} · ${loads.join()}`);
  // 판 하나 — 인원을 안 넘기면 한계 × limit.share
  const { measureOne } = require('./lib/measure');
  let got = null;
  const mad = Object.assign({}, lad, { ready: async () => [], run: async (b, sc, dir, perRun) => { got = perRun; throw new Error('여기서 멈춤'); } });
  const mr = path.join(TMP, 'measure-load');
  let m = await measureOne({ adapter: mad, bundle: { dir: mr, hash: 'h', files: {} }, scene: 's', runRoot: mr, root: mr, perRun: { seq: 1 } });
  check(m.outcome === 'notReady' && /인원을 못 정함/.test(m.why) && got === null, '한계 기록 없음 → 판을 안 띄움(notReady)', m.why);
  saveLimit(mr, 'fake', 't', { limit: 5599 });
  m = await measureOne({ adapter: mad, bundle: { dir: mr, hash: 'h', files: {} }, scene: 's', runRoot: mr, root: mr, perRun: { seq: 1 } });
  check(m.outcome === 'notReady' && got === null, '다른 장면(t)의 한계만 있음 → 이 장면(s) 판을 안 띄움(장면마다 한계)', m.why);
  saveLimit(mr, 'fake', 's', { limit: 5599 });
  m = await measureOne({ adapter: mad, bundle: { dir: mr, hash: 'h', files: {} }, scene: 's', runRoot: mr, root: mr, perRun: { seq: 1 } });
  check(got && got.load === Math.floor(5599 * config().limit.share) && got.load_ref.limit === 5599 && m.env.per_run.load === got.load, '인원 없음 → 한계 × limit.share 를 판 인자에 넣고 env 에 적음', JSON.stringify(got));
  await measureOne({ adapter: mad, bundle: { dir: mr, hash: 'h', files: {} }, scene: 's', runRoot: mr, root: mr, perRun: { seq: 2, load: 1234 } });
  check(got.load === 1234 && !got.load_ref, '판 인자에 인원이 있으면 그 값(한계 찾기 · 여유 판)', JSON.stringify(got));

  // 여유 판 — 한계 × headroomShare 에서 통과 · 실패만
  const { headroom } = require('./lib/limit');
  const hcfg = { limit: { headroomShare: 0.9, confirmRuns: 2 }, compare: { retriesPerSlot: 3 } };
  const hr = async (script, withLimit = true) => {
    const root = path.join(TMP, `hr-${++n}`); fs.mkdirSync(root, { recursive: true });
    if (withLimit) saveLimit(root, 'fake', 's', { limit: 1000 });
    const seen = [];
    const v = await headroom({ adapter, bundle: { dir: root, hash: 'h' }, scene: 's', cfg: hcfg, runRoot: root, root, measure: fakeMeasure(script, root, seen) });
    return Object.assign(v, { seen });
  };
  let h = await hr(above(99999));
  check(h.kind === 'held' && h.ok && h.complete && h.load === 900 && h.seen.join() === '900', '한계 1000 → 900 명 판 하나 통과 → 여유 유지', `${h.kind} ${h.seen.join()}`);
  h = await hr(above(900));
  check(h.kind === 'failed' && !h.ok && h.complete && h.seen.length === 3 && /900명/.test(h.why), '900 명 세 판 다 실패 → 여유 줄어듦(끝까지 돎)', `${h.kind} ${h.why}`);
  h = await hr(above(99999, { 900: ['requiredFail', 'ok', 'ok'] }));
  check(h.kind === 'held' && h.ok && h.fails === 1 && h.total === 3, '900 명 세 판 중 1판 실패 → 흔들림 = 여유 유지', `${h.kind} ${h.fails}/${h.total}`);
  h = await hr(above(99999), false);
  check(h.kind === 'noLimit' && !h.complete && h.seen.length === 0, '한계 기록 없음 → 판 0 · 끝까지 못 돎', h.why);
  h = await hr(() => 'died');
  check(h.kind === 'stop' && !h.ok && !h.complete, '죽은 판 → 판정 못 함(끝까지 못 돎)', h.kind);

  // 머지 전 검사 — 여유 판을 언제 돌리고 끝 코드가 어떻게 되나(교대 비교는 가짜로 바꿔 끼움)
  const { checkCore, problemsOf, putBaseline } = require('./lib/check');
  const { writeBundle } = require('./lib/measure');
  const kroot = fakeRepo('limit-check', { 'MMOServer/a.cpp': 'int a;\n', 'CMakeLists.txt': CMAKE_OK, '.gitignore': 'build-vs/\n' });
  const mk = (name, body) => { const d = path.join(TMP, name); put(path.join(d, 'a.bin'), body); return writeBundle(d, ['a.bin']); };
  const oldB = mk('kb-old', 'old'), newB = mk('kb-new', 'new');
  const kad = Object.assign({}, lad, { scenes: [{ name: 's', warmup: 1, window: 2, required: true }, { name: 't', warmup: 1, window: 2, required: true }] });   // 필수 장면 둘 — 여유 판도 장면마다
  const nad = Object.assign({}, lad); delete nad.load;
  const kcase = async (verdict, script, { ad = kad, limits = { s: 1000, t: 2000 } } = {}) => {
    fs.rmSync(path.join(kroot, 'build-vs'), { recursive: true, force: true });
    putBaseline(kroot, oldB, { adapter: 'fake' });
    for (const [sc, v] of Object.entries(limits)) saveLimit(kroot, 'fake', sc, { limit: v });
    const seen = [];
    const fakeCompare = async ({ scene }) => ({ scene, N: 4, verdict: { kind: verdict, label: verdict }, batches: [{ status: 'done' }] });
    const runRoot = path.join(kroot, 'build-vs', 'perf-runs', 'k');
    const res = await checkCore({ root: kroot, adapter: ad, build: async () => newB, compare: fakeCompare,
      base: { cfg: Object.assign({}, config(), hcfg), runRoot, root: kroot, gate: null, measure: fakeMeasure(script, runRoot, seen) } });
    const base = JSON.parse(fs.readFileSync(path.join(kroot, 'build-vs', 'perf-runs', 'baseline', 'baseline.json'), 'utf8'));
    return Object.assign(res, { seen, baseHash: base.hash });
  };
  const kinds = o => Object.entries(o.headroom || {}).map(([sc, x]) => `${sc}:${x.kind}`).join();
  let kr = await kcase('ok', above(99999));
  check(kr.exit === EXIT.ok && kr.out.ok && kinds(kr.out) === 's:held,t:held' && kr.seen.join() === '900,1800' && kr.baseHash === newB.hash, '비교 통과 + 두 장면 여유 유지 → 통과 0 · 여유 판 900 · 1800 명(장면마다 한계 × 90%) · 기준이 새 묶음으로', `${kr.exit} ${kinds(kr.out)} ${kr.seen.join()}`);
  kr = await kcase('ok', above(900));
  check(kr.exit === EXIT.blocked && !kr.out.ok && kr.out.complete && kinds(kr.out) === 's:failed,t:skipped' && kr.seen.join() === '900,900,900' && kr.baseHash === oldB.hash, '앞 장면 여유 줄어듦 → 막힘 1 · 뒤 장면은 안 돎 · 기준 그대로', `${kr.exit} ${kinds(kr.out)} ${kr.seen.join()}`);
  kr = await kcase('ok', above(1000));
  check(kr.exit === EXIT.blocked && !kr.out.ok && kr.out.complete && kinds(kr.out) === 's:held,t:failed' && kr.baseHash === oldB.hash, '뒤 장면만 여유 줄어듦 → 막힘 1(두 장면 다 봄)', `${kr.exit} ${kinds(kr.out)}`);
  kr = await kcase('rejected', above(99999));
  check(kr.exit === EXIT.blocked && kinds(kr.out) === 's:skipped,t:skipped' && kr.seen.length === 0, '비교에서 느려짐 → 여유 판 안 돎(판 0) · 막힘 1', `${kr.exit} ${kr.seen.length}`);
  kr = await kcase('ok', above(99999), { limits: {} });
  check(kr.exit === EXIT.cannotStart && kinds(kr.out) === 's:noLimit,t:skipped' && !kr.out.ok, '한계 기록 없음 → 시작 못 함 2', `${kr.exit} ${kinds(kr.out)}`);
  kr = await kcase('ok', above(99999), { limits: { s: 1000 } });
  check(kr.exit === EXIT.cannotStart && kinds(kr.out) === 's:held,t:noLimit' && !kr.out.ok, '뒤 장면의 한계만 없음 → 시작 못 함 2(장면마다 한계)', `${kr.exit} ${kinds(kr.out)}`);
  kr = await kcase('ok', () => 'unreadable');
  check(kr.exit === EXIT.unreadable && !kr.out.ok, '여유 판을 못 읽음 → 못 읽음 4', `${kr.exit}`);
  kr = await kcase('ok', () => 'died');
  check(kr.exit === EXIT.stopped && !kr.out.ok && !kr.out.complete, '여유 판이 죽음 → 멈춤 5 · 끝까지 못 돎', `${kr.exit}`);
  kr = await kcase('ok', above(0), { ad: nad });
  check(kr.exit === EXIT.ok && kr.out.headroom === null && kr.seen.length === 0, '판마다 인원을 못 바꾸는 연결부 → 여유 판 없음(null) · 판 0', `${kr.exit}`);
  const px = { kind: 'perf', perfHash: 'x', adapter: 'fake', scenes: ['s'], complete: true, ok: true };
  check(problemsOf(px, { hash: 'x', expect: 'fake', required: ['s'], needHeadroom: true }).some(b => /여유 판/.test(b)) && !problemsOf(Object.assign({ headroom: { s: { ok: true } } }, px), { hash: 'x', expect: 'fake', required: ['s'], needHeadroom: true }).length
    && problemsOf(Object.assign({}, px, { scenes: ['s', 't'], headroom: { s: { ok: true } } }), { hash: 'x', expect: 'fake', required: ['s', 't'], needHeadroom: true }).some(b => /여유 판.*: t$/.test(b))
    && !problemsOf(px, { hash: 'x', expect: 'fake', required: ['s'] }).length, '결과 대조 — 여유 판이 필요한 연결부는 필수 장면마다 통과 기록이 있어야(빠진 장면 이름) · 없어도 되는 연결부는 안 봄');

  // 연결부 — 판마다 인원
  const M = require('./adapters/mmo-zone');
  const ports = { zone: 1, zoneMon: 2, dummyMon: 3, prom: 4 };
  const cc = p => p.filter(x => x[2] === 'ClientCount');
  check(cc(M.iniPlan(ports)).length === 0 && cc(M.iniPlan(ports, 4321)).length === 1 && cc(M.iniPlan(ports, 4321))[0][3] === 4321, '인원을 주면 ClientCount 한 줄 · 안 주면 없음');
  const sv = (sc, k) => (M.iniPlan(ports, null, M.SCENES.find(s => s.name === sc)).find(x => x[1] === 'Scenario' && x[2] === k) || [])[3];
  check(M.SCENES.map(s => `${s.name}:${s.required}`).join() === 'town:true,hunt:true' && sv('town', 'HuntMapId') === 0 && sv('hunt', 'HuntMapId') === 5 && sv('town', 'ZoneChangeProbability') === 0 && sv('hunt', 'ZoneChangeProbability') === 0
    && !M.iniPlan(ports).some(x => x[1] === 'Scenario'), '장면 둘(마을 · 사냥터 둘 다 필수) — 장면마다 더미 설정(사냥 맵 0 · 5 · 무작위 존 이동 0)을 사본에 · 장면이 없으면 안 넣음');
  const thr = v => { try { M.loadOf({ load: v }); return ''; } catch (e) { return e.message; } };
  check(M.loadOf({ load: 5000 }) === 5000 && M.loadOf({ seq: 1 }) === null && M.loadOf(null) === null && /양의 정수/.test(thr(0)) && /양의 정수/.test(thr('5')) && /양의 정수/.test(thr(1.5)),
    '판 인자 load — 양의 정수만 · 없으면 null · 0 · 글자 · 소수는 예외');
  // 판마다 새 DB — 진짜 schema.sql 로 만든 SQL 이 공정 전용 DB 만 건드리나(실제 DB 이름이 한 번도 안 남는다) · 이름 줄이 없으면 멈추나
  const schema = fs.readFileSync(path.join(repoRoot(), 'MMOServer', 'MMOServer', 'DB', 'schema.sql'), 'utf8');
  const fresh = M.freshDbSql(schema);
  const names = [...new Set(fresh.match(/\bgamedb\w*/g))], drops = fresh.match(/^\s*DROP\b.*$/gim) || [];
  check(M.PERF_DB === 'gamedb_perf' && names.join() === 'gamedb_perf' && drops.length === 1 && drops[0] === 'DROP DATABASE IF EXISTS gamedb_perf;' && /^USE gamedb_perf;/m.test(fresh),
    '판마다 새 DB — SQL 에 나오는 DB 는 gamedb_perf 뿐 · DROP 은 그것 한 줄', `${names.join(' · ')} · ${drops.join(' / ')}`);
  let noUse = ''; try { M.freshDbSql(schema.replace(/^USE gamedb;/m, '')); } catch (e) { noUse = e.message; }
  check(/USE gamedb 줄이 없음/.test(noUse), '판마다 새 DB — schema.sql 에 USE 줄이 없으면 예외(지금 접속한 DB 에 쓰지 않게)', noUse);
  const fr = path.join(TMP, 'mmo-load'), fb = path.join(fr, 'Run', 'bin'), bd = path.join(fr, 'bundle');
  fs.mkdirSync(fb, { recursive: true }); fs.mkdirSync(bd, { recursive: true });
  for (const f of ['MMOServerConfig.ini', 'MMOStressConfig.ini']) { fs.copyFileSync(path.join(repoRoot(), 'Run', 'bin', f), path.join(fb, f)); fs.copyFileSync(path.join(fb, f), path.join(bd, f)); }
  const a = M.create({ root: fr, runRoot: path.join(fr, 'runs') });
  const repoCC = M.getIni(fs.readFileSync(path.join(fb, 'MMOStressConfig.ini'), 'latin1'), 'Connection', 'ClientCount');
  const c1 = a._internal.writeCopies(bd, ports, 4321);
  const k = 'stress.Connection.ClientCount';
  check(c1.requested[k] === '4321' && c1.applied[k] === '4321' && Object.keys(c1.requested).every(x => c1.requested[x] === c1.applied[x]), '인원 4321 → 사본 ClientCount 4321 · 넣은 값 = 다시 읽은 값', `${c1.requested[k]} / ${c1.applied[k]}`);
  const c2 = a._internal.writeCopies(bd, ports, null);
  check(c2.requested[k] === repoCC && c2.applied[k] === '4321', '인원 없음 → 넘긴 값은 리포 값(사본이 리포와 다르면 판이 「설정 다름」으로 걸린다)', `${c2.requested[k]} / ${c2.applied[k]}`);
  check(a.load && a.load.current() === Number(repoCC) && M.getIni(fs.readFileSync(path.join(fb, 'MMOStressConfig.ini'), 'latin1'), 'Connection', 'ClientCount') === repoCC, '연결부 load.current = 리포 값 · 리포 사본은 그대로', `${a.load && a.load.current()}`);
});

// ── 앞 시도 · 장면 조건(12-20 인사이트집 닫기-12 · 진행-03 · 거르기-02) — 버린 고침을 지시문에 싣나 · 맵이 바뀌면 옛 한계 · 옛 표본을 안 쓰나. 방법 전환의 바퀴 흐름은 answer-test 「반복」이 본다
section('앞 시도 · 장면 조건', async () => {
  const { patchOf, promptOf, diffFiles, fileMap } = require('./lib/fix');
  const LP = require('./lib/loop');
  const put = (f, s) => { fs.mkdirSync(path.dirname(f), { recursive: true }); fs.writeFileSync(f, s); };
  // 고친 내용 — 진짜 파일 넷(바뀜 · 새로 생김 · 지워짐 · 줄 끝만 바뀜)
  const A = path.join(TMP, 'patch-a'), B = path.join(TMP, 'patch-b');
  put(path.join(A, 'g/x.cpp'), 'a\nb\nc\n'); put(path.join(B, 'g/x.cpp'), 'a\nB2\nc\n');
  put(path.join(A, 'g/gone.cpp'), '옛줄\n'); put(path.join(B, 'g/new.cpp'), '새줄\n');
  put(path.join(A, 'g/eol.cpp'), 'p\n'); put(path.join(B, 'g/eol.cpp'), 'p\r\n');
  put(path.join(A, 'same.cpp'), 's\n'); put(path.join(B, 'same.cpp'), 's\n');
  const pt = patchOf(A, B, diffFiles(fileMap(A), fileMap(B)));
  check((pt.match(/^--- /gm) || []).length === 4 && /--- g\/x\.cpp \(바뀜\)\n@@/.test(pt) && /\n-b\n\+B2\n/.test(pt) && /\(새로 생김\)\n@@[^\n]*\n\+새줄/.test(pt) && /\(지워짐\)\n@@[^\n]*\n-옛줄/.test(pt) && /eol\.cpp \(바뀜\)\n@@/.test(pt) && !pt.includes(TMP) && !pt.includes('same.cpp'),
    '고친 내용 — 바뀜 · 새로 생김 · 지워짐 · 줄 끝만 바뀜 넷 다 싣고, 안 바뀐 파일 · 절대 경로는 안 실음', pt.replace(/\n/g, '⏎').slice(0, 200));
  // 지시문 — 앞 시도 없음이면 그 절이 없다 · 같은 후보의 고침만 싣는다 · 자름 · 방법 전환
  const cand = { rank: 1, function: 'f', file: 'g/x.cpp', line: 3, share: 0.5, self_share: 0.1 };
  const P = (tried, o = {}) => promptOf(Object.assign({ candidate: cand, candidates: [cand], workDir: 'W', adapter: { allow: ['g/'], deny: [], fixRules: [] }, tried, maxChars: 4000 }, o));
  const t1 = { n: 1, function: 'f', file: 'g/x.cpp', label: '기각(느려짐)', why: '가운데\n값', gain: -1.5, patch: pt }, t2 = { n: 2, function: 'other', file: 'g/y.cpp', label: '기각(차이 없음)', why: null, gain: null, patch: '+남의고침' };
  const p0 = P([]), p1 = P([t1, t2]), p2 = P([t1], { maxChars: 20 }), p3 = P([t1], { changeMethod: true });
  check(!/앞서 해 본 것|바퀴 \d|다른 종류/.test(p0) && P([], { changeMethod: true }) === p0, '앞 시도가 없으면 지시문에 그 절이 없음(방법 전환이 켜져도)');
  check(/- 바퀴 1 · f — 기각\(느려짐\) · 나아진 폭 -1\.50% — 가운데 값\n```diff\n/.test(p1) && p1.includes('+B2') && /- 바퀴 2 · other — 기각\(차이 없음\)\n/.test(p1) && !p1.includes('남의고침') && !/다른 종류/.test(p1) && p1.indexOf('앞서 해 본 것') < p1.indexOf('\n규칙\n'),
    '앞 시도 둘 → 끝 판정 · 까닭 · 나아진 폭을 한 줄씩, 고친 내용은 같은 후보의 것만(다른 함수 것은 한 줄)');
  check(p2.includes(`(뒤 ${pt.length - 20}자 줄임)`) && !p2.includes('새줄') && /다른 종류의 방법/.test(p3), '긴 고친 내용은 잘라 줄인 글자 수를 적음 · 방법 전환이면 「다른 종류의 방법으로」');
  const same = P([Object.assign({}, t1, { file: 'g/z.cpp' })]);
  check(!same.includes('```diff'), '이름이 같아도 파일이 다르면 다른 후보 — 고친 내용을 안 실음');
  // 바퀴 기록 → 앞 시도 한 건
  const pf = path.join(TMP, 'patch.diff'); put(pf, '--- x\n+q\n');
  const row = { n: 4, kind: 'rejected', cause: 'slower', why: '왜', candidate: { function: 'f', file: 'g/x.cpp' } };
  const tr = LP.triedOf(row, { patch: { file: pf }, compare: { fixed: { verdict: { median_gain: -2 } } } }), tn = LP.triedOf(Object.assign({}, row, { kind: 'blocked', cause: 'different' }), {}), tb = LP.triedOf(row, { patch: { file: pf + '.없음' } });
  check(tr.n === 4 && tr.gain === -2 && tr.patch === '--- x\n+q' && /^기각\(느려짐/.test(tr.label) && tn.patch === null && tn.gain === null && tn.label === '막힘(나가는 결과가 앞과 다름)' && /못 읽음/.test(tb.patch),
    '바퀴 기록 → 앞 시도 — 끝 판정은 한글 이름 · 고친 내용은 patch.diff 에서 · 없으면 null · 못 읽으면 못 읽었다고', `${tr.label} / ${tn.label}`);

  // 장면 조건 — 한계 기록에 적고, 다르면 안 쓴다
  const { saveLimit, readLimit, loadAt, basisOf } = require('./lib/loadref');
  const { limitCore, headroom } = require('./lib/limit');
  const { noiseKey, compareScene, collectNoise } = require('./lib/compare');
  const { measureOne } = require('./lib/measure');
  const { config } = require('./lib/paths');
  const root = path.join(TMP, 'basis'), nf = path.join(root, 'noise.json'), cfg = config();
  fs.mkdirSync(root, { recursive: true });
  // 가짜 지문 = 묶음 폴더 이름(폴더를 안 주면 「지금」)
  const ad = { name: 'fake', load: { unit: '명', current: () => 1, basis: (sc, dir) => { if (dir === 'BAD') throw new Error('표 없음'); return `${sc}:${dir || '지금'}`; } }, scenes: [{ name: 's', warmup: 1, window: 2, required: true }],
    metrics: { primary: { name: 'p', better: 'higher' }, secondary: { name: 'q', better: 'higher' } }, ready: async () => [], run: async () => { throw new Error('판을 띄움'); } };
  let runs = 0;
  const pass = async ({ perRun }) => { runs++; return { outcome: perRun.load >= 1500 ? 'requiredFail' : 'ok', why: null, runDir: TMP, contam: [] }; };
  const lim = dir => limitCore({ adapter: ad, bundle: { dir, hash: 'h' }, scene: 's', from: 1000, to: 2000, resolution: 0.02, confirmRuns: 0, retries: 3, runRoot: root, root, measure: pass });
  const lb = await lim('BAD');
  check(lb.exit === EXIT.cannotStart && runs === 0 && /표 없음/.test(lb.record.stop.why), '조건 지문을 못 내면 한계 찾기를 시작 안 함 · 판 0', lb.record.stop && lb.record.stop.why);
  const lo = await lim('M1');
  check(lo.record.reason === 'boundary' && lo.record.basis === 's:M1' && readLimit(root, 'fake', 's').entry.basis === 's:M1', '한계 기록에 그 묶음의 장면 조건을 같이 적음', JSON.stringify(readLimit(root, 'fake', 's').entry.basis));
  const ok = loadAt(root, ad, 's', 0.7, 'M1'), stale = loadAt(root, ad, 's', 0.7, 'M2'), bad = loadAt(root, ad, 's', 0.7, 'BAD');
  check(ok.load === Math.floor(lo.record.limit * 0.7) && ok.basis === 's:M1' && /한계를 잰 때와 다름\(잰 때 s:M1 · 이 묶음 s:M2\)/.test(stale.why) && stale.load === undefined && /표 없음/.test(bad.why),
    '같은 조건이면 인원을 냄 · 다르면 옛 한계를 안 쓰고 까닭(잰 때 · 이 묶음) · 지문을 못 내면 그 까닭', stale.why);
  runs = 0;
  const cnt = async () => { runs++; return { outcome: 'cannotLaunch', why: '-', runDir: TMP, contam: [] }; };
  const cmp = (o, n) => compareScene({ adapter: ad, scene: 's', oldB: { dir: o, hash: 'o' }, newB: { dir: n, hash: 'n' }, noiseFile: nf, cfg, runRoot: root, root, measure: cnt });
  const c1 = await cmp('M1', 'M2'), c2 = await cmp('M2', 'M2'), c3 = await cmp('M1', 'M1'), c4 = await cmp('M1', 'BAD');
  const cn = await collectNoise({ adapter: ad, scene: 's', bundle: { dir: 'M2', hash: 'o' }, pairs: 4, noiseFile: nf, cfg, runRoot: root, root, measure: cnt });
  const hd = await headroom({ adapter: ad, bundle: { dir: 'M2', hash: 'n' }, scene: 's', cfg, runRoot: root, root, measure: cnt });
  const ms = await measureOne({ adapter: ad, bundle: { dir: 'M2', hash: 'n', files: {} }, scene: 's', runRoot: root, root, perRun: { seq: 1 } });
  check(/옛 묶음과 새 묶음의 장면 조건이 다름/.test(c1.verdict.why) && /잰 때와 다름/.test(c2.verdict.why) && c3.verdict.kind === 'insufficient' && /표 없음/.test(c4.verdict.why) && cn.ok === false && /잰 때와 다름/.test(cn.why)
    && hd.kind === 'noLimit' && /잰 때와 다름/.test(hd.why) && ms.outcome === 'notReady' && /잰 때와 다름/.test(ms.why) && runs === 0,
    '맵이 바뀐 묶음 → 교대 비교 · 흔들림 표본 · 여유 판 · 판 하나 넷 다 판 0 으로 멈춤(두 묶음이 서로 다른 경우도) · 같은 조건이면 다음 관문(표본 부족)까지 감', `${c1.verdict.kind} ${c2.verdict.kind} ${c3.verdict.kind} ${cn.kind} ${hd.kind} ${ms.outcome} 판 ${runs}`);
  saveLimit(root, 'fake', 's', { limit: 1000 });
  check(/조건 지문이 없음/.test(loadAt(root, ad, 's', 0.7, 'M1').why) && loadAt(root, { name: 'fake', load: {} }, 's', 0.7).load === 700 && basisOf({ name: 'x', load: { basis: () => '' } }, 's').why,
    '지문 없이 적힌 옛 한계는 안 씀 · 지문을 안 내는 연결부는 전과 같음 · 빈 지문은 거부');
  check(noiseKey(ad, 's', 700, 's:M1') === 'fake|s|p|3|700명|조건 s:M1' && noiseKey(ad, 's', 700, null) === 'fake|s|p|3|700명', '흔들림 표본 열쇠 — 조건을 붙임(인원이 우연히 같아도 옛 조건의 표본을 안 씀) · 없으면 그대로');

  // 존 서버의 장면 조건 — 진짜 표 · 설정의 사본을 한 군데씩 고쳐 어느 장면의 지문이 바뀌나
  const mz = require('./adapters/mmo-zone').create({});
  const bin = path.join(TOOL, '..', '..', 'Run', 'bin'), D = path.join(TMP, 'mz-basis');
  const FILES = ['MapTable.csv', 'BlockTable.csv', 'SpawnRegion.csv', 'MMOStressConfig.ini'];
  const edit = (f, fn) => { fs.mkdirSync(D, { recursive: true }); for (const n of FILES) fs.copyFileSync(path.join(bin, n), path.join(D, n)); if (f) { const p = path.join(D, f), s = fs.readFileSync(p, 'latin1'), t = fn(s); if (s === t) throw new Error(`시험이 ${f} 를 못 고침`); fs.writeFileSync(p, Buffer.from(t, 'latin1')); } };
  const bs = () => ['town', 'hunt'].map(s => mz.load.basis(s, D));
  edit(); const b0 = bs();
  const now = ['town', 'hunt'].map(s => mz.load.basis(s));
  check(b0[0] !== b0[1] && b0.every(x => /^[0-9a-f]{12}$/.test(x)) && now.join() === b0.join(), '존 서버 장면 조건 — 마을 · 사냥터가 다르고, 폴더를 안 주면 지금 Run/bin 과 같음', b0.join(' · '));
  // [고칠 파일, 고치는 법, 바뀌어야 하는 장면, 설명]
  const lines = (s, fn) => s.split('\r\n').map(fn).join('\r\n');
  const bump = map => s => { let hit = false; return lines(s, l => (!hit && l.startsWith(`${map},`) ? (hit = true, l.replace(/^(\d+,)(\d+)/, (_, a, b) => a + (Number(b) + 1))) : l)); };
  const cases = [['SpawnRegion.csv', bump(5), 'hunt', '사냥터 몬스터 자리'], ['SpawnRegion.csv', bump(1), '', '다른 맵 몬스터 자리'], ['BlockTable.csv', bump(5), 'hunt', '사냥터 막힌 칸'], ['BlockTable.csv', bump(0), 'town', '마을 막힌 칸'],
    ['BlockTable.csv', s => '# 설명 한 줄\r\n' + s.replace(/(\r\n5,[^\r]*,)[^,\r]*(?=\r\n)/, '$1other_note'), '', '주석 · note 칸'],
    ['SpawnRegion.csv', s => { const a = s.split('\r\n'), i = a.findIndex(l => l.startsWith('5,')), j = a.findIndex((l, k) => k > i && l.startsWith('5,')); [a[i], a[j]] = [a[j], a[i]]; return a.join('\r\n'); }, '', '줄 순서'],
    ['MMOStressConfig.ini', s => s.replace(/^(MoveProbability=)\d+/m, '$11'), 'town,hunt', '더미 행동'], ['MMOStressConfig.ini', s => s.replace(/^(ClientCount=)\d+/m, '$177'), '', '더미 수'], ['MMOStressConfig.ini', s => s.replace(/^(HuntMapId=)-?\d+/m, '$13'), '', '장면이 덮는 값']];
  const wrong = [];
  for (const [f, fn, want, what] of cases) {
    edit(f, fn);
    const b = bs(), got = ['town', 'hunt'].filter((s, i) => b[i] !== b0[i]).join();
    if (got !== want) wrong.push(`${what}: 바뀐 장면 「${got}」 ≠ 「${want}」`);
  }
  check(!wrong.length, `존 서버 장면 조건 — 한 군데씩 고친 ${cases.length}칸: 그 장면 맵의 몬스터 · 막힌 칸 · 더미 행동은 바뀌고, 다른 맵 · 주석 · 줄 순서 · 더미 수 · 장면이 덮는 값은 안 바뀜`, wrong.join(' / '));
  edit('MapTable.csv', s => lines(s, l => (l.startsWith('5,') ? '#' + l : l)));
  let threw = ''; try { mz.load.basis('hunt', D); } catch (e) { threw = e.message; }
  edit('MMOStressConfig.ini', () => '');
  let threw2 = ''; try { mz.load.basis('hunt', D); } catch (e) { threw2 = e.message; }
  check(/맵 5 줄이 0개/.test(threw) && /못 읽음/.test(threw2), '맵 줄이 없거나 더미 설정이 비면 지문 대신 예외(빈 값끼리 같다고 안 봄)', `${threw} / ${threw2}`);
});

// ── T10(조각 17) — perf.js verify: 지금 성능 지문으로 통과한 check 결과가 있는가. 가짜 리포(성능 지문 · 컨텐츠 지문이 실제로 셈)에 결과 파일을 하나씩 두고 부른다
//   연결부 이름은 가짜 리포의 Tools/Pipeline/pipeline.json(checks.perf.adapter = mmo-zone) · 필수 장면은 그 연결부(adapters/mmo-zone.js)의 것
section('T10 컨텐츠 공정 연결', () => {
  const root = fakeRepo('t10', {
    'MMOServer/a.cpp': 'int a;\n', 'CMakeLists.txt': CMAKE_OK, 'Tests/BotTest/x.cpp': 'int t;\n', '.gitignore': 'build-vs/\n',
    'Tools/Pipeline/pipeline.json': JSON.stringify({ checks: { perf: { title: '성능 비교', stages: ['critical'], machine: ['node', 'Tools/PerfPipeline/perf.js', 'verify'], adapter: 'mmo-zone' } } }),
  });
  const dir = path.join(root, 'build-vs', 'pipeline-checks');
  const h = perfHash(root);
  const content = require(path.join(root, 'Tests', 'BotTest', 'bot-tool-common.js')).sourceHash(root);
  const req = require('./adapters/mmo-zone').SCENES.filter(s => s.required).map(s => s.name);
  check(h.ok && req.length > 0, 'T10 준비 — 가짜 리포의 성능 지문 · mmo-zone 필수 장면', `${h.hash || h.why} · ${req.join(',')}`);
  const verify = () => { const x = perf(['verify'], { PERF_REPO_ROOT: root }); return { code: x.status, line: (x.stdout + x.stderr).trim().split(/\r?\n/).pop() || '' }; };
  const only = (over, name = 'perf-20261216-000000.json') => {
    fs.rmSync(dir, { recursive: true, force: true });
    if (over === null) return;
    put(path.join(dir, name), JSON.stringify(Object.assign({ kind: 'perf', ok: true, exit: 0, sourceHash: content, perfHash: h.hash, adapter: 'mmo-zone', scenes: req, required: req, complete: true, headroom: Object.fromEntries(req.map(n => [n, { ok: true }])) }, over)));
  };
  const blocked = [
    ['결과 파일이 없음', null, /결과 파일이 없음/],
    ['여유 판 기록이 없음(12-17 전 결과)', { headroom: undefined }, /여유 판/],
    ['여유 판이 한 장면 실패', { headroom: Object.fromEntries(req.map((n, i) => [n, { ok: i > 0 }])) }, /여유 판/],
    ['성능 지문이 다름', { perfHash: '0123456789ab' }, /성능 지문이 다름/],
    ['ok 가 거짓', { ok: false }, /통과가 아님/],
    ['연결부가 target', { adapter: 'target' }, /연결부가 다름\(결과 target/],
    ['연결부가 scripted', { adapter: 'scripted' }, /연결부가 다름\(결과 scripted/],
    ['필수 장면이 빠짐', { scenes: [] }, /필수 장면이 빠짐/],
    ['끝까지 안 돎', { complete: false }, /끝까지 안 돎/],
    ['다른 검사의 결과', { kind: 'web' }, /다른 검사의 결과/],
  ];
  for (const [what, over, want] of blocked) {
    only(over);
    const v = verify();
    check(v.code === EXIT.blocked && want.test(v.line) && /perf\.js check/.test(v.line), `T10 ${what} → 막힘(종료 1) · 끝줄에 까닭`, `${v.code} · ${v.line}`);
  }
  only({});
  let v = verify();
  check(v.code === EXIT.ok && /이 소스로 잰 결과 build-vs\/pipeline-checks\/perf-/.test(v.line), 'T10 맞는 파일 → 통과(종료 0) · 「이 소스로 잰 결과」', `${v.code} · ${v.line}`);
  // 막는 것과 통과하는 것이 같이 있으면 — 통과하는 것이 있으면 통과(새 결과가 막혀도 같은 지문의 옛 통과가 있음)
  only({ ok: false }, 'perf-20261216-000002.json');
  put(path.join(dir, 'perf-20261216-000001.json'), JSON.stringify({ kind: 'perf', ok: true, exit: 0, sourceHash: content, perfHash: h.hash, adapter: 'mmo-zone', scenes: req, required: req, complete: true, headroom: Object.fromEntries(req.map(n => [n, { ok: true }])) }));
  v = verify();
  check(v.code === EXIT.ok && /perf-20261216-000001/.test(v.line), 'T10 새 결과가 막혀도 같은 성능 지문의 통과 결과가 있으면 통과 — 그 파일 이름', `${v.code} · ${v.line}`);
  // 시험 코드만 바뀜 — 성능 지문은 같고 컨텐츠 지문은 다름 → 기계가 내는 「해당 없음」
  only({});
  put(path.join(root, 'Tests', 'BotTest', 'x.cpp'), 'int t2;\n');
  put(path.join(root, 'CMakeLists.txt'), CMAKE_OK + 'add_bot_test(bot_b b.cpp "")\r\n');
  v = verify();
  check(v.code === EXIT.ok && /서버 쪽이 안 바뀜\(성능 지문 [0-9a-f]{12}\) · 지난 결과 build-vs\/pipeline-checks\/perf-/.test(v.line), 'T10 시험 코드 · 표식 뒤만 바뀜 → 기계가 「해당 없음」(서버 쪽이 안 바뀜 — 지난 결과)', `${v.code} · ${v.line}`);
  put(path.join(root, 'MMOServer', 'a.cpp'), 'int a2;\n');
  v = verify();
  check(v.code === EXIT.blocked && /성능 지문이 다름/.test(v.line), 'T10 서버 소스가 바뀜 → 지난 결과로 안 통과(막힘)', `${v.code} · ${v.line}`);
  // 지문 읽기 실패 · 빈 입력 → 거부(값으로 넘어가지 않음)
  for (const [what, r2, want] of [
    ['지문 읽기 실패(git 이 실패)', fakeRepo('t10-nogit', { 'MMOServer/a.cpp': 'int a;\n', 'CMakeLists.txt': CMAKE_OK, 'Tools/Pipeline/pipeline.json': JSON.stringify({ checks: { perf: { adapter: 'mmo-zone' } } }) }, { git: false }), /git ls-files 끝 코드/],
    ['빈 입력(파일 0개)', fakeRepo('t10-empty', { '.gitignore': '*.tmp\nbuild-vs/\n', 'MMOServer/x.tmp': 'x', 'Tools/Pipeline/pipeline.json': JSON.stringify({ checks: { perf: { adapter: 'mmo-zone' } } }) }), /파일이 0개/],
  ]) {
    put(path.join(r2, 'build-vs', 'pipeline-checks', 'perf-20261216-000000.json'), JSON.stringify({ kind: 'perf', ok: true, perfHash: '', adapter: 'mmo-zone', scenes: req, complete: true }));
    const x = perf(['verify'], { PERF_REPO_ROOT: r2 });
    const line = (x.stdout + x.stderr).trim().split(/\r?\n/).pop() || '';
    check(x.status === EXIT.hashFail && /성능 검사 거부 — 지문 읽기 실패/.test(line) && want.test(line), `T10 ${what} → 거부(종료 3)`, `${x.status} · ${line}`);
  }
  // 머지 전 검사의 연결부 자리에 시험용 이름 · 빈 칸 → 거부
  for (const [what, perfDef] of [['시험용 연결부(target)', { adapter: 'target' }], ['연결부 칸 없음', {}]]) {
    put(path.join(root, 'Tools', 'Pipeline', 'pipeline.json'), JSON.stringify({ checks: { perf: perfDef } }));
    const x = verify();
    check(x.code === EXIT.cannotStart && /성능 검사 거부 — .*(시험용 연결부|checks\.perf\.adapter 가 없음)/.test(x.line), `T10 pipeline.json 의 ${what} → 거부(종료 2)`, `${x.code} · ${x.line}`);
  }
});

section('결과 폴더', () => {
  const FR = path.join(TMP, 'runs-root');
  const keep = 3;
  const P = tool => path.join(FR, 'build-vs', 'perf-runs', tool);
  const mk = (tool, names, files = []) => { for (const n of names) fs.mkdirSync(path.join(P(tool), n), { recursive: true }); for (const f of files) put(path.join(P(tool), f), '{}\n'); };
  const stamped = tool => fs.readdirSync(P(tool)).filter(n => RUNS.PATTERNS.stamp.test(n) && fs.statSync(path.join(P(tool), n)).isDirectory()).sort();
  // 1. 최근 K 개 · 꼴이 아닌 이름 그대로 · -10 이 -2 보다 새것
  const names = ['20261201-010101', '20261202-010101', '20261203-010101', '20261203-010101-2', '20261203-010101-10', '20261204-010101'];
  mk('answer-test', [...names, 'scratch', 'keep-me', '2026-bad'], ['20261205-010101']);
  const r1 = RUNS.rotate({ tool: 'answer-test', keep, root: FR });
  const left1 = stamped('answer-test');
  check(r1.ok && JSON.stringify(left1) === JSON.stringify(['20261203-010101-10', '20261204-010101', '20261203-010101-2'].sort()) && r1.removed.length === 3,
    '돌려 쓰기 — 시각 폴더 여섯 → 최근 셋만(같은 초 번호는 숫자로 — -10 이 -2 보다 새것)', `${RUNS.rotationLine(r1)} · 남음 ${left1.join(' · ')}`);
  check(['scratch', 'keep-me', '2026-bad', '20261205-010101'].every(n => fs.existsSync(path.join(P('answer-test'), n))), '꼴이 아닌 이름 · 폴더 꼴 자리의 파일은 그대로', fs.readdirSync(P('answer-test')).join(' · '));
  // 2. 지금 판(가장 옛것이어도) · 도는 중(살아 있는 pid) · 고정 · 죽은 pid 의 표식은 끝난 판
  const dead = spawnSync(process.execPath, ['-e', 'process.stdout.write(String(process.pid))'], { encoding: 'utf8' }).stdout.trim();
  mk('t2', ['20261101-000000', '20261102-000000', '20261103-000000', '20261104-000000', '20261105-000000', '20261106-000000', '20261107-000000']);
  put(path.join(P('t2'), '20261102-000000', RUNS.RUNNING), JSON.stringify({ pid: process.pid }));
  put(path.join(P('t2'), '20261103-000000', RUNS.RUNNING), JSON.stringify({ pid: Number(dead) }));
  put(path.join(P('t2'), '20261104-000000', RUNS.KEEP), 'T13 근거\n');
  const r2 = RUNS.rotate({ tool: 't2', keep, root: FR, current: path.join(P('t2'), '20261101-000000') });
  const left2 = stamped('t2');
  check(r2.ok && left2.includes('20261101-000000') && left2.includes('20261102-000000') && left2.includes('20261104-000000') && !left2.includes('20261103-000000')
    && left2.filter(n => n >= '20261105').length === 2 && left2.length === 5,
    '지금 판(가장 옛것)은 K 에 세고 남김 · 도는 중(살아 있는 pid) · 고정(.perf-keep)은 남김 · 죽은 pid 표식은 지움', `${RUNS.rotationLine(r2)} · 남음 ${left2.join(' · ')}`);
  // 3. 부모 검사 — 결과 폴더 뿌리 자체 · 이상한 도구 이름 · 남길 수 0 은 거부하고 아무것도 안 지움
  const before3 = fs.readdirSync(path.join(FR, 'build-vs', 'perf-runs')).join(',');
  const bads = [RUNS.rotate({ tool: '', keep, root: FR }), RUNS.rotate({ tool: '..', keep, root: FR }), RUNS.rotate({ tool: 'a/../answer-test', keep, root: FR }), RUNS.rotate({ tool: 'answer-test', keep: 0, root: FR })];
  check(bads.every(r => !r.ok && r.removed.length === 0 && r.why) && fs.readdirSync(path.join(FR, 'build-vs', 'perf-runs')).join(',') === before3 && stamped('answer-test').length === 3,
    '부모 검사 — 뿌리 자체 · .. · 경로 섞인 이름 · 남길 수 0 은 거부(지운 것 0)', bads.map(r => r.why).join(' / '));
  check(!!RUNS.parentProblem(path.join(TMP, 'elsewhere', 'answer-test'), 'answer-test', FR) && RUNS.parentProblem(P('answer-test'), 'answer-test', FR) === null,
    '부모 검사 — <perf-runs>/<도구> 가 아닌 자리는 거부 · 맞는 자리는 통과', RUNS.parentProblem(path.join(TMP, 'elsewhere', 'answer-test'), 'answer-test', FR));
  // 4. 파일 꼴(나눠 확인 · 돌연변이 결과)
  mk('selftest', [], ['judge-split-20261201T010101.json', 'judge-split-20261202T010101.json', 'judge-split-20261203T010101.json', 'judge-split-20261204T010101.json', 'judge-split-20261205T010101.json', 'other.json']);
  const r4 = RUNS.rotate({ tool: 'selftest', pattern: 'judgeSplit', kind: 'file', keep, root: FR });
  const left4 = fs.readdirSync(P('selftest')).sort();
  check(r4.ok && JSON.stringify(left4) === JSON.stringify(['judge-split-20261203T010101.json', 'judge-split-20261204T010101.json', 'judge-split-20261205T010101.json', 'other.json']),
    '파일 꼴 — 나눠 확인 파일 다섯 → 최근 셋 · 꼴이 아닌 파일 그대로', left4.join(' · '));
  // 5. 디스크 여유 — 문턱이 크면 막고(드라이브 · 여유 MB) · 0 이면 통과 · 못 읽는 자리는 막음
  const huge = 1e12;
  const g1 = RUNS.diskGate({ dir: TMP, minMB: huge }), g0 = RUNS.diskGate({ dir: TMP, minMB: 0 });
  const drive = RUNS.driveOf(TMP);
  check(!g1.ok && g1.free_mb > 0 && g1.why.includes(drive) && g1.why.includes(`${g1.free_mb}MB`) && g0.ok && g0.free_mb === g1.free_mb,
    '디스크 여유 — 문턱이 여유보다 크면 막고 드라이브 · 여유 MB 를 냄 · 문턱 0 이면 통과', `${g1.why} · 문턱 0 → ${g0.ok}`);
  // 6. 도구에 이어졌나 — 가짜 뿌리(PERF_REPO_ROOT)에서 정답 시험을 빈 묶음으로: 문턱이 크면 폴더를 안 만들고 종료 2 · 0 이면 다섯 번 돌려도 시각 폴더가 K 개
  const env = { PERF_REPO_ROOT: FR, TEMP: TMP, TMP: TMP };
  const ans = extra => spawnSync(process.execPath, [path.join(TOOL, 'answer-test.js'), '--only', '없는묶음-selftest'], { encoding: 'utf8', env: Object.assign({}, process.env, env, extra), windowsHide: true, timeout: 60000 });
  const AT = P('answer-test'), n0 = stamped('answer-test').length;
  const stop = ans({ PERF_MIN_FREE_MB: String(huge) });
  check(stop.status === EXIT.cannotStart && /디스크 여유 부족/.test(stop.stderr) && stop.stderr.includes(drive) && stamped('answer-test').length === n0,
    '정답 시험 — 디스크 여유가 문턱 아래면 시작 전에 종료 2 · 결과 폴더를 안 만듦', `끝 코드 ${stop.status} · ${stop.stderr.trim().split(/\r?\n/).pop()}`);
  const outs = [];
  for (let i = 0; i < 5; i++) { const x = ans({ PERF_MIN_FREE_MB: '0' }); outs.push(x.status); }
  const left6 = stamped('answer-test');
  check(outs.every(c => c === 0) && left6.length === keep && fs.readdirSync(AT).every(n => !RUNS.PATTERNS.stamp.test(n) || !fs.existsSync(path.join(AT, n, RUNS.RUNNING))),
    `정답 시험 다섯 번 → 시각 폴더가 K(${keep})개로 묶임 · 끝난 판은 도는 중 표식이 없음`, `끝 코드 ${outs.join(',')} · 남음 ${left6.length}`);
  const mut = extra => spawnSync(process.execPath, [path.join(TOOL, 'mutate-perf.js'), '--only', '없는칸', '--no-kill'], { encoding: 'utf8', env: Object.assign({}, process.env, env, extra), windowsHide: true, timeout: 60000 });
  const ms = mut({ PERF_MIN_FREE_MB: String(huge) });
  check(ms.status === EXIT.cannotStart && /디스크 여유 부족/.test(ms.stdout + ms.stderr) && !fs.existsSync(P('mutate')), '돌연변이 시험 — 디스크 여유가 문턱 아래면 시작 전에 종료 2 · 로그 폴더를 안 만듦', `끝 코드 ${ms.status}`);
  for (let i = 0; i < 5; i++) mut({ PERF_MIN_FREE_MB: '0' });
  const ml = fs.existsSync(P('mutate')) ? fs.readdirSync(P('mutate')) : [];
  check(ml.filter(n => RUNS.PATTERNS.mutateLogs.test(n)).length === keep && ml.filter(n => RUNS.PATTERNS.mutateResult.test(n)).length === keep,
    `돌연변이 시험 다섯 번 → 로그 폴더 · 결과 파일이 각각 K(${keep})개`, ml.join(' · '));
  const pb = perf(['build', '--adapter', 'target'], Object.assign({}, env, { PERF_MIN_FREE_MB: String(huge) }));
  check(pb.status === EXIT.cannotStart && /디스크 여유 부족/.test(pb.stderr) && pb.stderr.includes(drive), 'perf.js build — 디스크 여유가 문턱 아래면 빌드 전에 종료 2', `끝 코드 ${pb.status} · ${pb.stderr.trim()}`);
});

(async () => {
  for (const s of SECTIONS) {
    if (ONLY && !s.name.includes(ONLY)) continue;
    console.log(`── ${s.name}`);
    try { await s.fn(); } catch (e) { check(false, `${s.name} 묶음이 도중에 죽음`, e.stack.split('\n').slice(0, 3).join(' | ')); }
  }
  // 임시 폴더 정리 — 남아도 해는 없다(os 임시 폴더)
  try { fs.rmSync(TMP, { recursive: true, force: true }); } catch (e) { /* 열린 파일이 있으면 남긴다 */ }
  console.log(`== perf_selftest ${total - bad}/${total}`);
  process.exitCode = bad ? 1 : 0;
})();
