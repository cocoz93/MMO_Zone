'use strict';
// tools-selftest.js 가 node -r 로 먼저 올린다 — cmake · ctest · msbuild 만 가짜로 바꾸고 git 등은 그대로 둔다.
//   실행기 · 변이 도구 코드에는 시험용 갈래가 없다(여기서만 갈아 끼운다). 가짜가 할 일은 FAKE_PLAN(JSON 파일)에 적혀 있다
const cp = require('child_process');
const fs = require('fs');
const path = require('path');
const real = cp.spawnSync;
const plan = JSON.parse(fs.readFileSync(process.env.FAKE_PLAN, 'utf8'));
const STATE = process.env.FAKE_PLAN + '.state';
const state = fs.existsSync(STATE) ? JSON.parse(fs.readFileSync(STATE, 'utf8')) : { builds: 0, lists: 0, tests: 0, exe: {}, log: [] };
const save = () => fs.writeFileSync(STATE, JSON.stringify(state));
const at = (list, i) => list[Math.min(i, list.length - 1)];
const out = (status, stdout = '') => ({ status, stdout, stderr: '' });
const esc = s => s.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/"/g, '&quot;');
// 소스에 결함이 심겼나 — 심은 것은 원본과 다르다. 서버 exe 흉내 = 그 서버를 「지을 때의 소스 내용」
const isDirty = () => Object.entries(plan.clean || {}).some(([f, text]) => fs.readFileSync(path.join(plan.root, f), 'utf8') !== text);
const sources = () => Object.fromEntries((plan.sources || []).map(f => [f, fs.readFileSync(path.join(plan.root, f), 'utf8')]));

cp.spawnSync = function (cmd, argv = [], opt) {
  const name = path.basename(String(cmd)).toLowerCase();
  if (name === 'cmake') {
    const i = state.builds++;
    const targets = argv.slice(argv.indexOf('--target') + 1).filter(a => !a.startsWith('--'));
    // 원본은 늘 지어지고, 심은 소스는 dirtyBuildOk 번까지만 지어진다
    const status = isDirty() && plan.dirtyBuildOk !== undefined && (state.dirtyBuilds = (state.dirtyBuilds || 0) + 1) > plan.dirtyBuildOk ? 1 : 0;
    if (status === 0) for (const t of targets) state.exe[t] = sources();
    state.log.push({ build: targets, status });
    if (plan.editDuringBuild && plan.editDuringBuild.at === i) fs.writeFileSync(path.join(plan.root, plan.editDuringBuild.file), plan.editDuringBuild.text);
    save();
    return out(status, status ? 'x.cpp(1): error C2065: fake' : '');
  }
  if (name === 'ctest') {
    if (argv.includes('-N')) {
      const l = at(plan.lists, state.lists++); save();
      return out(0, l.map((t, i) => `  Test #${i + 1}: ${t}`).join('\n'));
    }
    const j = argv.indexOf('--output-junit');
    if (j >= 0) {   // 실행기 — caseRuns 가 있으면 부를 때마다 다음 판(같은 시험 반복 · 흔들림), 없으면 늘 cases. runs = 부른 횟수
      const n = state.runs = (state.runs || 0) + 1;
      save();
      const cases = plan.caseRuns ? at(plan.caseRuns, n - 1) : plan.cases;
      fs.writeFileSync(argv[j + 1], '<testsuite>' + cases.map(c => c.skip
        ? `<testcase name="${c.name}" time="0" status="notrun"><skipped message="x"/></testcase>`
        : `<testcase name="${c.name}" time="1" status="${c.fail ? 'fail' : 'run'}">${c.fail ? '<failure message=""/>' : ''}<system-out>${esc(c.out)}</system-out></testcase>`).join('') + '</testsuite>');
      return out(plan.ctestExit === undefined ? (cases.some(c => c.fail || c.skip) ? 8 : 0) : plan.ctestExit);
    }
    // 변이 도구 — 원본이면 cleanRun, 심은 소스면 dirtyRuns 를 순서대로. exes = 그때 서버 넷이 어느 소스로 지어져 있었나(앞 결함이 남는지 본다)
    const dirty = isDirty();
    const i = dirty ? state.tests++ : 0;
    state.log.push({ test: argv[argv.indexOf('-R') + 1], exes: JSON.parse(JSON.stringify(state.exe)) });
    save();
    const r = dirty ? at(plan.dirtyRuns, i) : plan.cleanRun;
    return out(r.exit, r.out || '');
  }
  if (name === 'msbuild.exe' || name === 'vswhere.exe') return out(0, '');
  return real(cmd, argv, opt);
};
