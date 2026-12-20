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
  //   claudeHang = AI 가 멈춤(tmp/claude-pid 에 pid 를 쓰고 30초 뒤에야 스스로 끝 — 공정이 안 끄면 끝 코드 0 으로 통과해 시험이 빨간불)
//   불릴 때마다 tmp/claude-called 에 한 글자 — 샌드박스를 거쳤으면 s 아니면 x(차단을 못 켰을 때 AI 가 안 불렸는지 · AI 가 샌드박스 안에서 불렸는지 본다) · claudeDo = AI 가 하는 짓(git 명령 · 파일 쓰기 — 감사가 잡나 본다)
  //   --output-format json 으로 불리면(12-17 ⑧) 진짜 claude -p 처럼 답을 JSON 한 덩어리로 낸다 — 쓴 양은 정해 둔 값(입력 100 · 캐시 쓰기 20 · 캐시 읽기 300 · 출력 40 · 3턴 · $0.0125)
  //   modelUsage(쓴 모델) = 부른 명령의 --model 그대로 · claudeModel(이름 또는 목록)을 주면 그것으로(다른 모델로 돈 답 흉내)
  //   claudeRaw = json 으로 불려도 글 그대로(다른 AI 도구 흉내) · claudeError = is_error 답
  const json = argv.includes('--output-format') && argv[argv.indexOf('--output-format') + 1] === 'json';
  if (name === 'claude' || name === 'claude.exe') return realSpawn(process.execPath, ['-e', `const fs=require('fs'),path=require('path'),cp=require('child_process');const p=JSON.parse(fs.readFileSync(process.env.FAKE_PLAN,'utf8'));let i='';process.stdin.setEncoding('utf8').on('data',d=>i+=d).on('end',()=>{fs.appendFileSync(path.join(p.root,'tmp','claude-called'),process.env.FAKE_SANDBOXED?'s':'x');if(p.claudeHang){fs.writeFileSync(path.join(p.root,'tmp','claude-pid'),String(process.pid));setTimeout(()=>process.exit(0),30000);return}for(const a of p.claudeDo||[]){if(a.git)cp.spawnSync('git',a.git,{cwd:p.root});if(a.write){fs.mkdirSync(path.dirname(a.write[0]),{recursive:true});fs.writeFileSync(a.write[0],a.write[1])}}const t=(p.claudeOut||'').replace('{입력}',()=>i);process.stdout.write(process.env.FAKE_JSON&&!p.claudeRaw?JSON.stringify({type:'result',subtype:p.claudeError?'error_during_execution':'success',is_error:!!p.claudeError,result:t,num_turns:3,total_cost_usd:0.0125,usage:{input_tokens:100,cache_creation_input_tokens:20,cache_read_input_tokens:300,output_tokens:40},modelUsage:Object.fromEntries([].concat(p.claudeModel||process.env.FAKE_MODEL||[]).map(m=>[m,{outputTokens:40,costUSD:0.0125}]))}):t);process.exitCode=p.claudeExit||0})`], { stdio: ['pipe', 'pipe', 'pipe'], env: Object.assign({}, (opt && opt.env) || process.env, { FAKE_JSON: json ? '1' : '', FAKE_MODEL: argv.includes('--model') ? argv[argv.indexOf('--model') + 1] : '' }) });
  // 샌드박스(guard.js) — 막기는 진짜 샌드박스로만 볼 수 있다(doctor.js). 여기서는 차단 시험의 답만 흉내 내고 AI 는 그대로 넘긴다
  //   sandbox = ok(밖 거절 · 안 됨) · fail(샌드박스가 안 뜸) · leak(밖에 써짐 — 파일을 진짜로 남긴다) · noinside(안에도 못 씀)
  if (name === 'codex.exe' && argv[0] === 'sandbox') {
    const inner = argv.slice(argv.indexOf('--') + 1), mode = plan.sandbox || 'ok';
    if (mode === 'fail') return print('', 1);
    if (/^node(\.exe)?$/.test(path.basename(inner[0]).toLowerCase())) {
      if (mode === 'leak') fs.writeFileSync(inner[3], 'x');
      return print(JSON.stringify({ out: mode === 'leak' ? 'ok' : 'EPERM', in: mode === 'noinside' ? 'EPERM' : 'ok' }) + '\n', 0);
    }
    return cp.spawn(inner[0], inner.slice(1), Object.assign({}, opt, { env: Object.assign({}, (opt && opt.env) || process.env, { FAKE_SANDBOXED: '1' }) }));
  }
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
