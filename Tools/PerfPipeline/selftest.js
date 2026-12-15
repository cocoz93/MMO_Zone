'use strict';
// 성능 공정 자체 시험 — 프로세스를 띄우는 무거운 시험(표적 · 판)은 answer-test.js, 여기는 몸통의 순수한 부분을 본다
//   쓰는 법: node Tools/PerfPipeline/selftest.js [--only <묶음 이름 일부>]    수 초 · 리포의 추적 파일을 안 건드린다(임시 폴더만)
//   끝줄 = 「== perf_selftest n/n」 · 안 맞는 칸이 있으면 종료 1
//   묶음: 약속 검사(조각 1) · 자기 지문(조각 1) · 잠금 T17(조각 4) — 판정기(조각 6) 등은 조각마다 여기에 묶음을 더한다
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
  const later = perf(['round', '--adapter', path.join(dir, 'full.js')]);
  check(later.status === EXIT.cannotStart && /아직 없다/.test(later.stderr), '아직 안 붙은 명령 → 종료 2 와 붙는 조각 번호', `끝 코드 ${later.status}`);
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
