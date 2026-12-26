'use strict';
// 가짜 수정기(플랜 6.2 · 7절 조각 10) — 시험이 NODE_OPTIONS=-r 로 perf.js 에 먼저 올린다. AI · 샌드박스를 띄우는 자리(spawn)만 가로채고
//   그 앞뒤의 진짜 경로(guard.wrap → 차단 시험 → snapshot → 실행 → compare)는 그대로 지나간다 — Tools/Pipeline/selftest-fake.js 와 같은 수법
//   계획 파일(FAKE_PERF_PLAN · JSON) = {
//     sandbox: ok(밖 거절 · 안 됨) | fail(샌드박스가 안 뜸) | leak(밖에 써짐 — 파일을 진짜로 남긴다) | noinside(안에도 못 씀)
//     fix: <고침 JSON 경로>(작업 폴더에 넣을 답안 — native/target/fixes/*.json) | null(아무것도 안 바꿈)
//     exit: AI 끝 코드(기본 0) · say: AI 가 말할 글 · git: [[git 인자…]](뿌리에서 — 감사가 잡나) · write: [[작업 폴더 기준 경로, 내용]](범위 밖 쓰기 등)
//     log: 부를 때마다 한 줄씩 남길 파일(sandboxed · 받은 글자 수 · 지시문 속 작업 폴더) }
//   작업 폴더는 지시문의 「작업 폴더: <경로>」 줄에서 읽는다 — 지시문이 그 줄을 잃으면 가짜가 못 고치고 실패한다(시험이 안다)
const cp = require('child_process');
const fs = require('fs');
const path = require('path');
const realSpawn = cp.spawn;
const FAKE_AI = path.join(__dirname, 'test', 'fake-ai.js');
const readPlan = () => JSON.parse(fs.readFileSync(process.env.FAKE_PERF_PLAN, 'utf8'));
const print = (text, exit) => realSpawn(process.execPath, ['-e', `process.stdout.write(${JSON.stringify(text)});process.exitCode=${exit}`], { stdio: ['ignore', 'pipe', 'pipe'], windowsHide: true });

cp.spawn = function (cmd, argv = [], opt = {}) {
  const name = path.basename(String(cmd)).toLowerCase();
  if (name === 'codex.exe' && argv[0] === 'sandbox') {
    const inner = argv.slice(argv.indexOf('--') + 1), mode = readPlan().sandbox || 'ok';
    if (mode === 'fail') return print('', 1);
    if (/^node(\.exe)?$/.test(path.basename(inner[0]).toLowerCase())) {   // 차단 시험 — 밖 · 안에 써 본 답만 흉내
      if (mode === 'leak') fs.writeFileSync(inner[3], 'x');
      return print(JSON.stringify({ out: mode === 'leak' ? 'ok' : 'EPERM', in: mode === 'noinside' ? 'EPERM' : 'ok' }) + '\n', 0);
    }
    return cp.spawn(inner[0], inner.slice(1), Object.assign({}, opt, { env: Object.assign({}, opt.env || process.env, { FAKE_SANDBOXED: '1' }) }));
  }
  if (name === 'claude.exe' || name === 'claude') return realSpawn(process.execPath, [FAKE_AI], Object.assign({}, opt, { stdio: ['pipe', 'pipe', 'pipe'], env: Object.assign({}, opt.env || process.env) }));
  return realSpawn.apply(this, [cmd, argv, opt]);
};
