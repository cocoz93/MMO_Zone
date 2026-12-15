'use strict';
// selftest.js 가 node -r 로 먼저 올린다 — 실행기 쪽 가짜(Tests/BotTest/tools-selftest-fake.js)에 화면 도구가 쓰는 것만 더한다
//   spawn 으로 부르는 cmake · ctest · claude(고치기 전 판은 화면 도구가 cmake · ctest 를 바로 불렀다) · MSBuild 찾기
const cp = require('child_process');
const fs = require('fs');
const path = require('path');
const realSpawn = cp.spawn;
require('../../Tests/BotTest/tools-selftest-fake.js');
const base = cp.spawnSync;
const readPlan = () => JSON.parse(fs.readFileSync(process.env.FAKE_PLAN, 'utf8'));

// 그 자리에서 부르는 것 — MSBuild 는 가짜 리포 안의 빈 파일로 찾게 한다
cp.spawnSync = function (cmd, argv = [], opt) {
  const name = path.basename(String(cmd)).toLowerCase();
  if (name === 'vswhere.exe') return { status: 0, stdout: path.join(readPlan().root, 'msbuild.exe') + '\n', stderr: '' };
  const plan = name === 'ctest' ? readPlan() : null;
  if (plan && plan.only) return byLabel(plan, argv);
  return base(cmd, argv, opt);
};

// only = 실행기가 부른 이름표 · 이름에 맞는 시험만 목록과 결과에 낸다 — 자동으로 이어 도는 단계(구현 → QA → 회귀 → 주요)를 가짜 계획 하나로 흉내 낼 때
//   이름표는 CMakeLists add_bot_test 와 같게: 모두 bot + required-tests.json 의 smoke · critical · qa(other 는 bot 만)
function byLabel(plan, argv) {
  const req = JSON.parse(fs.readFileSync(path.join(plan.root, 'Tests', 'BotTest', 'required-tests.json'), 'utf8'));
  const labels = t => ['bot', ...['smoke', 'critical', 'qa'].filter(g => (req[g] || []).includes(t))];
  const arg = k => (argv.indexOf(k) >= 0 ? new RegExp(argv[argv.indexOf(k) + 1]) : null);
  const R = arg('-R'), L = arg('-L'), LE = arg('-LE');
  const names = plan.lists[0].filter(t => (!R || R.test(t)) && (!L || labels(t).some(l => L.test(l))) && !(LE && labels(t).some(l => LE.test(l))));
  if (argv.includes('-N')) return { status: 0, stdout: names.map((t, i) => `  Test #${i + 1}: ${t}`).join('\n'), stderr: '' };
  const cases = plan.cases.filter(c => names.includes(c.name));
  const esc = s => s.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/"/g, '&quot;');
  const j = argv.indexOf('--output-junit');
  if (j < 0) return { status: 1, stdout: '', stderr: 'only: 실행기 말고 다른 ctest 호출은 흉내 내지 않는다' };
  fs.writeFileSync(argv[j + 1], '<testsuite>' + cases.map(c => `<testcase name="${c.name}" time="1" status="${c.fail ? 'fail' : 'run'}">${c.fail ? '<failure message=""/>' : ''}<system-out>${esc(c.out)}</system-out></testcase>`).join('') + '</testsuite>');
  return { status: cases.some(c => c.fail) ? 8 : 0, stdout: '', stderr: '' };
}

const print = (text, exit) => realSpawn(process.execPath, ['-e', `process.stdout.write(${JSON.stringify(text)});process.exitCode=${exit}`], { stdio: ['ignore', 'pipe', 'pipe'] });
cp.spawn = function (cmd, argv = [], opt) {
  const name = path.basename(String(cmd)).toLowerCase(), plan = name === 'node' ? null : readPlan();
  // 지시는 표준 입력으로 온다. claudeOut 의 {입력} 자리에 받은 글을 넣어 그대로 돌려준다 — 잘리거나 깨지면 시험이 안다
  if (name === 'claude') return realSpawn(process.execPath, ['-e', `const p=JSON.parse(require('fs').readFileSync(process.env.FAKE_PLAN,'utf8'));let i='';process.stdin.setEncoding('utf8').on('data',d=>i+=d).on('end',()=>{process.stdout.write((p.claudeOut||'').replace('{입력}',()=>i));process.exitCode=p.claudeExit||0})`], { stdio: ['pipe', 'pipe', 'pipe'] });
  if (name === 'cmake') {   // 없는 대상이면 실패
    const bots = argv.filter(a => /^bot_/.test(a));
    return print('', bots.every(b => (plan.targets || []).includes(b)) ? 0 : 1);
  }
  if (name === 'ctest') {   // 이름이 안 맞으면 ctest 는 「No tests were found」 하고 끝 코드 0 이다
    const want = new RegExp(argv[argv.indexOf('-R') + 1]);
    const mine = plan.lists[0].some(t => want.test(t)) ? plan.cases : [];
    return print(mine.length ? mine.map(c => c.out).join('\n') : 'No tests were found!!!', mine.some(c => c.fail) ? 8 : 0);
  }
  return realSpawn(cmd, argv, opt);
};
