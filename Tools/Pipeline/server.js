'use strict';
// AI 공정 툴 — 요청 한 줄 → 단계 카드 → 단계마다 실행 · 사람 승인 → 결과 표 · 걸린 시간 · 바퀴 수
//   쓰는 법(리포 뿌리에서): node Tools/Pipeline/server.js   → 브라우저로 http://127.0.0.1:8770
//   127.0.0.1 에만 연다 — 모든 주소에 열면 윈도 방화벽이 node 허용 창을 띄운다(내 PC 에서만 쓰는 툴이라 열 까닭이 없다)
//   AI 단계는 기본이 「미리보기」(보낼 명령만 보여 줌). 화면의 「AI 실제 호출」을 켜야 claude -p 를 부른다
//   단계 정의 = pipeline.json · 실행 기록 = build-vs/pipeline-runs/<번호>.json(빌드 폴더라 git 에 안 들어간다)
//
//   통과를 정하는 규칙 넷(12-14 — 초안은 시험 이름 없이도 통과하고, 앞 단계를 다시 해도 뒤 승인이 남았다)
//     ① 통과는 실행기(run-bot-tests.js)가 낸 결과 파일로만 — 그 실행이 화면 끝줄에 적은 파일만 읽는다(가장 새 파일을 시각으로 고르지 않는다)
//     ② 단계를 다시 돌리거나 시험 이름 · 칸을 바꾸면 그 뒤 단계의 결과와 승인이 다 풀린다
//     ③ 구현 뒤 단계는 구현 단계와 같은 소스(소스 지문)여야 통과하고, 승인할 때도 지금 소스와 같아야 한다
//     ④ 필수 검사 넷(pipeline.json checks)은 첫 단계에서 「필요」·「해당 없음 + 까닭」을 정하고, 필요한 것은 결과 파일 없이 승인되지 않는다
//
//   승인 방식(12-15 — 사람이 여섯 번 다 누르지 않게): 단계마다 human(사람이 누름) · auto(통과면 스스로 승인). 기본값은 pipeline.json, 요청마다 바꾼다
//     auto 도 같은 승인 함수를 거친다 — 거절되면 까닭을 남기고 사람 차례로 멈춘다. 설계 · 재현(fixed)은 늘 사람
//     스스로 승인했거나 다음 단계가 auto 면 다음 단계를 바로 시작한다 — 사람이 볼 단계 사이는 지금처럼 손으로 누른다
//       AI 단계는 그 실행이 「AI 실제 호출」로 돌았을 때만(미리보기면 사람이 손으로 할 차례)
//
//   폴더 밖 지키기(12-15 공정 다지기 조각 2 · guard.js) — 「리포 안만 고쳐라」는 지시만으로는 셸 · node 쓰기를 못 막았다(12-14 시험)
//     E: AI 는 샌드박스(pipeline.json sandboxCommand) 안에서만 부른다. 부르기 전마다 차단 시험 — 못 켜면 AI 를 안 부르고 단계 실패
//     D: AI 앞뒤로 원격 브랜치 · HEAD · 설정 파일을 견준다. 바뀐 것 · 못 읽은 것이 있으면 감사 메모 없이는 승인 안 됨(자동 승인도 멈춘다)
//   AI 시간 상한(12-15 — 설계 AI 가 34분 동안 안 끝났는데 공정은 끝없이 기다리는 짜임이었다 · 멈춤인지 느림인지는 미상): 단계마다 pipeline.json aiLimitMin.
//     넘기면 샌드박스째(프로세스 나무) 끄고 단계 실패. AI 도구의 출력 꼴에 기대지 않는다(도구를 바꿔도 같다). 차단 시험은 2분
const http = require('http');
const fs = require('fs');
const path = require('path');
const { spawn } = require('child_process');
const { sourceHash, WEB_FILES } = require('../../Tests/BotTest/bot-tool-common.js');
const guard = require('./guard.js');

const ROOT = path.resolve(__dirname, '..', '..');
const DEF = JSON.parse(fs.readFileSync(path.join(__dirname, 'pipeline.json'), 'utf8'));
const RUNS = path.join(ROOT, 'build-vs', 'pipeline-runs');
const PORT = Number(process.env.PIPELINE_PORT || 8770);
const TEST_DIRS = ['Tests/BotTest', 'CMakeLists.txt'];
fs.mkdirSync(RUNS, { recursive: true });

// 사용자가 고칠 수 있는 잘못 — 화면에 그대로 띄운다
class Refuse extends Error {}

const runs = new Map();
for (const f of fs.readdirSync(RUNS).filter(f => f.endsWith('.json'))) {
  try {
    const r = JSON.parse(fs.readFileSync(path.join(RUNS, f), 'utf8'));
    for (const s of r.stages) if (s.status === 'running') { s.status = 'fail'; s.log += '\n(툴이 꺼져 중단됨)\n'; }
    r.cell = r.cell || '';
    r.checks = r.checks || emptyChecks();
    r.gates = r.gates || Object.fromEntries(r.stages.map(s => [s.key, 'human'])); // 승인 방식이 생기기 전 기록은 전부 사람 — 기본값(auto)으로 읽으면 옛 실행이 저절로 승인된다
    runs.set(r.id, r);
  } catch (e) { /* 깨진 기록은 건너뛴다 */ }
}
const save = r => fs.writeFileSync(path.join(RUNS, r.id + '.json'), JSON.stringify(r, null, 2));

function emptyChecks() {
  return Object.fromEntries(Object.keys(DEF.checks).map(k => [k, { need: null, why: '', file: '' }]));
}

// 승인 방식 바꾸기 — gates = { 단계 키: 'human' | 'auto' }. 이미 승인된 단계 · 사람 고정 단계는 못 바꾼다
function setGates(r, gates) {
  for (const [key, mode] of Object.entries(gates || {})) {
    const st = r.stages.find(s => s.key === key);
    if (!st) throw new Refuse(`이 줄기에 없는 단계 ${key}`);
    if (mode !== 'human' && mode !== 'auto') throw new Refuse(`승인 방식은 human 또는 auto — ${key}: ${mode}`);
    if (mode === r.gates[key]) continue;
    if (mode === 'auto' && DEF.stages[key].fixed) throw new Refuse(`${DEF.stages[key].title}은 사람이 승인한다 — 기계가 판정할 수 없는 내용이 있다`);
    if (st.approved) throw new Refuse(`${DEF.stages[key].title}은 이미 승인됨 — 승인 방식을 못 바꾼다`);
    r.gates[key] = mode;
  }
  save(r);
}

function newRun(line, request, testName, cell, gates) {
  if (!DEF.lines[line]) throw new Refuse('없는 줄기 ' + line);
  const now = new Date();
  const p2 = n => String(n).padStart(2, '0');
  const id = `${now.getFullYear()}${p2(now.getMonth() + 1)}${p2(now.getDate())}-${p2(now.getHours())}${p2(now.getMinutes())}${p2(now.getSeconds())}-${Math.random().toString(36).slice(2, 6)}`; // 이름 = 내 PC 시각(회귀 실행기 기록과 같은 꼴)
  const r = {
    id, line, request, testName: '', cell: '', checks: emptyChecks(), created: now.toISOString(),
    stages: DEF.lines[line].stages.map(key => Object.assign({ key, attempts: 0, totalMs: 0 }, blank())),
  };
  r.stages[0].status = 'ready';
  r.gates = Object.fromEntries(r.stages.map(s => [s.key, DEF.stages[s.key].approve === 'auto' ? 'auto' : 'human']));
  setGates(r, gates);
  if (testName || cell) setTest(r, testName, cell);
  runs.set(id, r);
  save(r);
  return r;
}

// 결과를 비운 단계 — 몇 번 돌았나 · 걸린 시간은 남긴다
const blank = () => ({ status: 'waiting', log: '', result: null, approved: false, approvedBy: '', sourceHash: '', testHash: '', plan: '', note: '', feedback: '', audit: null, auditNote: '' });
// i 단계부터 뒤를 전부 푼다. why = 화면에 남길 까닭
function resetFrom(r, i, why) {
  for (const s of r.stages.slice(i)) {
    const had = s.attempts && s.status !== 'waiting';
    Object.assign(s, blank());
    if (had) s.log = `(무효 — ${why})\n`;
  }
}

function setTest(r, testName, cell) {
  testName = String(testName || '').trim();
  cell = String(cell || '').trim();
  if (!/^bot_[a-z0-9_]+$/.test(testName)) throw new Refuse('시험 이름은 bot_ 로 시작하는 ctest 이름');
  if (!cell) throw new Refuse('실패해야 할 칸의 글자를 적을 것 — 없으면 무엇 때문에 실패했는지 확인할 수 없다');
  if (testName === r.testName && cell === r.cell) return;
  if (r.stages.some(s => s.status === 'running')) throw new Refuse('도는 중에는 시험을 못 바꾼다');
  r.testName = testName;
  r.cell = cell;
  const first = r.stages.findIndex(s => DEF.stages[s.key].check);
  const wasOpen = first === 0 || r.stages[first - 1].approved;
  resetFrom(r, first, '시험을 바꿈');
  if (wasOpen) r.stages[first].status = 'ready';
  save(r);
}

function setChecks(r, checks) {
  for (const k of Object.keys(DEF.checks)) {
    const c = checks && checks[k];
    if (!c) continue;
    r.checks[k] = { need: c.need === true ? true : c.need === false ? false : null, why: String(c.why || '').trim(), file: String(c.file || '').trim() };
  }
  save(r);
}

const fill = (s, r) => {
  const plan = (r.stages.find(x => DEF.stages[x.key].plan) || {}).plan || '';
  return s.replace(/\{(request|testName|cell|plan)\}/g, (m, k) => ({ request: r.request, testName: r.testName, cell: r.cell, plan }[k]));
};

// 명령 하나 — 출력은 단계 기록에 붙인다(끝 64KB 만). 돌려주는 값 = 끝 코드 + 이 명령이 낸 출력(said = 오류 출력을 뺀 것 — 다음 단계로 넘기는 AI 의 답에 경고 줄이 섞이지 않게)
//   input = 표준 입력으로 넘길 글(AI 지시). 명령줄로 넘기면 윈도 상한 32,767자에 걸린다 — 설계가 29,473자였다(12-14)
// 프로세스 나무째 끈다(윈도 taskkill /T) — codex 샌드박스는 자기가 꺼지면 안쪽도 끄지만(12-15 실측 · 그냥 끄기도 안 남음), 다른 상자 · AI 도구가 그러는지는 모른다
const killTree = p => (process.platform === 'win32' ? spawn('taskkill', ['/PID', String(p.pid), '/T', '/F'], { windowsHide: true, stdio: 'ignore' }) : p.kill('SIGKILL'));
const span = ms => (ms >= 60000 ? `${+(ms / 60000).toFixed(1)}분` : `${Math.round(ms / 1000)}초`);

// limitMs = 이 시간이 지나도 안 끝나면 끄고 late 로 알린다(0 · 없음 = 기다림)
function exec(argv, st, r, input, limitMs) {
  return new Promise(res => {
    st.log += `\n$ ${argv.map(a => (/\s/.test(a) ? JSON.stringify(a) : a)).join(' ')}\n`;
    const p = spawn(argv[0], argv.slice(1), { cwd: ROOT, shell: false, windowsHide: true, stdio: [input === undefined ? 'ignore' : 'pipe', 'pipe', 'pipe'] }); // 넘길 글이 없으면 입력을 닫는다 — 안 닫으면 claude -p 가 입력을 3초 기다린다(12-10 확인)
    let out = '', said = '';
    p.stdout.setEncoding('utf8'); p.stderr.setEncoding('utf8'); // 한글이 조각 경계에서 잘려 깨지지 않게
    const add = s => { out = (out + s).slice(-262144); st.log = (st.log + s).slice(-65536); };
    p.stdout.on('data', d => { said = (said + d).slice(-262144); add(d); });
    p.stderr.on('data', add);
    let late = false;
    const timer = limitMs ? setTimeout(() => { late = true; add(`\n[시간 넘김] 상한 ${span(limitMs)} 안에 안 끝나 끈다\n`); killTree(p); }, limitMs) : null;
    p.on('error', e => { clearTimeout(timer); add('실행 못 함: ' + e.message + '\n'); res({ code: -1, out }); });
    p.on('close', code => { clearTimeout(timer); save(r); res({ code, out, said, late }); });
    if (input !== undefined) { p.stdin.on('error', () => {}); p.stdin.end(input); } // 먼저 죽으면 끝 코드로 안다
  });
}

// 실행기 한 번 — 이 실행이 낸 결과 파일만 읽는다. 돌려주는 값 = 문제 목록(비었으면 통과)
async function runTests(argv, st, r, want) {
  const { code, out } = await exec(argv, st, r);
  const m = [...out.matchAll(/^결과 파일: (\S+)\s*$/gm)].pop();
  if (!m) return [code === 6 ? '다른 봇 테스트가 도는 중' : `실행기가 결과 파일을 못 냄(끝 코드 ${code})`];
  try { st.result = JSON.parse(fs.readFileSync(path.join(ROOT, m[1]), 'utf8')); } catch (e) { return ['결과 파일을 못 읽음: ' + m[1]]; }
  const x = st.result;
  const bad = x.problems.slice();
  if (code !== 0 && !bad.length) bad.push(`끝 코드 ${code}`);
  if (!x.ok && !bad.length) bad.push('실행기 판정이 실패');
  if (!x.built) bad.push('빌드를 건너뛴 결과');
  if (!x.tests) bad.push('돌린 시험이 0개');
  for (const [k, v] of Object.entries(want)) if (x[k] !== v) bad.push(`결과의 ${k} 가 다름: ${x[k]} (기대 ${v})`);
  return bad;
}

// 구현(수정) 단계 — 그 뒤 단계가 같은 소스인지 견줄 기준
const baseOf = r => r.stages.find(s => DEF.stages[s.key].base);

// feedback = 사람이 승인하지 않고 돌려보내며 적은 고칠 것. 지난 답(설계 · 재현)과 함께 AI 에 넘긴다 — 없으면 처음과 같은 지시라 같은 답이 또 나온다
async function runStage(r, i, liveAi, feedback = '') {
  const st = r.stages[i];
  const def = DEF.stages[st.key];
  if (st.status === 'waiting') throw new Refuse('앞 단계 승인 전');
  for (const x of runs.values()) if (x.stages.some(s => s.status === 'running')) throw new Refuse('다른 단계가 도는 중 — 봇 테스트는 한 번에 하나만');
  if (def.check && (!r.testName || !r.cell)) throw new Refuse('시험 이름과 실패해야 할 칸을 먼저 적을 것 — 없이는 이 단계를 확인할 수 없다');
  const plan = st.plan;
  resetFrom(r, i, '앞 단계를 다시 함');
  st.plan = plan;
  st.feedback = feedback;
  if (def.who === 'ai') r.liveAi = !!liveAi; // 승인 뒤 다음 AI 단계를 이어서 부를지 — 기계 단계를 누를 때 보낸 값으로 덮지 않는다
  st.status = 'running';
  st.attempts += 1;
  st.log = `── ${st.attempts}번째 ${new Date().toLocaleString('ko-KR')}\n`;
  const t0 = Date.now();
  save(r);
  let bad = [];
  let manual = false; // 미리보기로 AI 를 안 불렀고 기계 확인도 없음 → 「사람이 직접」(통과로 세지 않는다)
  try {
    if (def.who === 'ai') {
      const prompt = fill(def.prompt, r) + (!feedback ? '' : (plan ? `\n\n지난번 답:\n${plan}` : '\n\n지난번에 한 것은 폴더에 그대로 있다.')
        + `\n\n사람이 승인하지 않고 돌려보냈다. 아래를 반영해 다시 하고, 안 바뀐 부분도 빼지 말고 전부 다시 적는다.\n${feedback}`);
      if (liveAi) {
        st.log += `\n[AI 에 보낸 글 ${prompt.length}자]\n${prompt}\n`;
        const g = guard.wrap(DEF, ROOT);   // 샌드박스 · AI 실행 파일을 못 찾으면 던진다 → 단계 실패
        const why = guard.probeProblem(await exec(g.probeArgv, st, r, undefined, 120000), g);
        if (why) bad.push(`폴더 밖 쓰기 차단을 못 켬 — ${why} — AI 를 안 불렀다`);
        else {
          const before = await guard.snapshot(ROOT, DEF.audit);
          const limit = (def.aiLimitMin || 0) * 60000;
          const a = await exec(g.argv, st, r, prompt, limit);
          st.audit = guard.compare(before, await guard.snapshot(ROOT, DEF.audit));
          st.log += '\n' + guard.auditLine(st.audit) + '\n';
          if (a.late) bad.push(`AI 가 상한 ${span(limit)} 안에 안 끝나 껐다 — 멈춘 것일 수 있다. 다시 돌릴 것(상한은 pipeline.json aiLimitMin)`);
          else if (a.code !== 0) bad.push(`AI 호출 끝 코드 ${a.code}`);
          else if (def.plan) st.plan = a.said.trim();
        }
      } else {
        st.log += `[미리보기] AI 를 부르지 않았다. 보낼 명령: ${[...(DEF.sandboxCommand || []).map(a => a.replace(/\{root\}/g, ROOT)), ...DEF.aiCommand].join(' ')} <아래 글>\n${prompt}\n(사람이 직접 했으면 「승인」 · AI 에 시키려면 「AI 실제 호출」을 켜고 「다시」)\n`;
        manual = !def.check;
      }
      if (!bad.length && def.check) {
        // repeat = 같은 시험을 N번(4-D 흔들림) — 결과 파일의 repeat 도 대조해 실행기가 정말 N번 돌렸는지 본다(옛 실행기는 그 인자를 모른다)
        bad = await runTests(['node', 'Tests/BotTest/run-bot-tests.js', '--test', r.testName, '--cell', r.cell, '--expect', def.check, '--no-clients', ...(def.repeat ? ['--repeat', String(def.repeat)] : [])], st, r,
          { test: r.testName, cell: r.cell, expect: def.check, repeat: def.repeat || 1 });
        if (st.key === 'test' && st.result) st.log += '\n' + coverageLine(coverage(r, st)) + '\n';
        for (const n of numberChecks(st)) st.log += n.line + '\n';
      }
    } else {
      bad = await runTests(def.cmd, st, r, {});
      const b = baseOf(r);
      if (st.result && b && st.result.sourceHash !== b.sourceHash) bad.push(`구현 단계와 소스가 다름(${b.sourceHash} → ${st.result.sourceHash}) — 구현 단계부터 다시`);
      if (st.key === 'qa' && st.result) st.log += '\n' + countLine(r, st) + '\n';
    }
    st.sourceHash = st.result ? st.result.sourceHash : '';
    st.testHash = def.check ? sourceHash(ROOT, TEST_DIRS) : '';
  } catch (e) { bad.push(e.message); }
  if (bad.length) st.log += '\n통과 안 됨:\n  ' + bad.join('\n  ') + '\n';
  st.totalMs += Date.now() - t0;
  st.lastMs = Date.now() - t0;
  st.status = bad.length ? 'fail' : manual ? 'manual' : 'pass';
  save(r);
  if (st.status === 'pass' && r.gates[st.key] === 'auto') autoApprove(r, i);
}

// 스스로 승인 — 사람이 누를 때와 같은 규칙. 거절되면 까닭을 남기고 사람 차례로 둔다
function autoApprove(r, i) {
  const st = r.stages[i];
  try { approve(r, i, {}, 'auto'); }
  catch (e) { st.log += `\n자동 승인 못 함 — 사람이 볼 차례: ${e.message}\n`; save(r); }
}

// 승인 뒤 다음 단계 시작 — 못 하면 까닭을 그 단계 기록에 남기고 대기
function startNext(r, i, by) {
  const nx = r.stages[i];
  if (!nx || nx.status !== 'ready') return;
  const d = DEF.stages[nx.key];
  if (by !== 'auto' && r.gates[nx.key] !== 'auto') return;
  if (d.who === 'ai' && !r.liveAi) return;
  runStage(r, i, !!r.liveAi).catch(e => { nx.log += `(자동 시작 못 함 — ${e.message})\n`; save(r); });
}

// 필수 검사 하나의 결과 파일이 쓸 만한가 — 비었으면 null, 아니면 막는 까닭
function checkProblem(r, key) {
  const c = r.checks[key], title = DEF.checks[key].title;
  if (c.need === false) return c.why ? null : `${title}: 「해당 없음」의 까닭이 없음`;
  if (c.need !== true) return `${title}: 필요한지 안 정함`;
  if (!c.file) return `${title}: 결과 파일이 없음`;
  const abs = path.resolve(ROOT, c.file);
  if (!abs.startsWith(path.join(ROOT, 'build-vs') + path.sep)) return `${title}: 결과 파일은 build-vs 안의 것만`;
  let x;
  try { x = JSON.parse(fs.readFileSync(abs, 'utf8')); } catch (e) { return `${title}: 결과 파일을 못 읽음 ${c.file}`; }
  if (x.sourceHash !== sourceHash(ROOT)) return `${title}: 지금 소스의 결과가 아님(${x.sourceHash || '지문 없음'})`;
  if (key === 'mutation' || key === 'qaMutation') {
    const t = key === 'mutation' ? r.testName : 'bot_dummy_qa';
    if (!(x.tests || []).includes(t)) return `${title}: ${t} 로 잰 결과가 아님`;
    if (!x.enough || !x.rebuildOk) return `${title}: 미검증 결과(센 결함 ${x.counted})`;
    if (x.survived && !c.why) return `${title}: 못 잡은 결함 ${x.survived}개 — 결과가 같은 결함이면 까닭을 적고, 아니면 테스트 단계로`;
    return null;
  }
  if (x.kind !== key) return `${title}: 다른 검사의 결과(${x.kind})`;
  if (!x.ok) return `${title}: 실패한 결과(끝 코드 ${x.exit})`;
  if (key === 'web' && x.webHash !== sourceHash(ROOT, WEB_FILES)) return `${title}: 그 뒤에 웹 파일이 바뀜`;
  return null;
}

// 설계의 시험 목록 ↔ 시험 칸 대조(12-15 공정 다지기 4-A) — 테스트 단계 통과 조건이 「적어 둔 칸 하나가 실패」뿐이면 설계 항목이 시험에서 빠져도 통과하고, 구현도 그 항목을 안 본다
//   설계는 시험 목록 항목마다 줄 맨 앞에 T1 · T2 …(목록 기호 · 굵게 · 표 칸 안이어도 됨)를 달고, 시험은 칸 문구 앞에 [T3] 을 쓴다
//   설계의 번호마다 그 번호가 붙은 칸이 실행 결과(실패 칸이어도 됨)에 하나 이상 있어야 테스트 단계를 승인한다. 번호가 없는 설계(이 규칙 전의 옛 설계 · 버그 가지)는 대조하지 않는다
function designNumbers(r) {
  const d = r.stages.find(s => s.key === 'design');
  const nums = new Set();
  for (const m of ((d && d.plan) || '').matchAll(/^[ \t>#|]*(?:[-*+][ \t]+|\d+[.)][ \t]+)?(?:\*\*|__)?\[?T(\d+)\]?(?:\*\*|__)?(?=[\s.:)\]|—–-]|$)/gm)) nums.add(Number(m[1]));
  return [...nums].sort((a, b) => a - b);
}
function coverage(r, st) {
  const want = designNumbers(r);
  // 같은 시험을 여러 판 돌렸으면(4-D) 판마다 따로 모아 모든 판에 있는 번호만 센다 — 한 판에만 찍히는 칸은 흔들리는 칸이다
  const byRound = new Map();
  for (const c of (st.result && st.result.cases) || []) {
    const have = byRound.get(c.round || 1) || byRound.set(c.round || 1, new Set()).get(c.round || 1);
    for (const l of [...(c.oks || []), ...(c.fails || [])]) for (const m of l.matchAll(/\[T(\d+)\]/g)) have.add(Number(m[1]));
  }
  const sets = [...byRound.values()];
  return { want, missing: want.filter(n => !sets.length || sets.some(s => !s.has(n))) };
}
const coverageLine = v => !v.want.length ? '시험 목록 대조 — 설계에 T 번호가 없어 건너뜀(이 규칙 전의 옛 설계)'
  : `시험 목록 대조 — 설계 번호 ${v.want.length}개 · 칸 있음 ${v.want.length - v.missing.length}` + (v.missing.length ? ` · 칸 없는 번호 ${v.missing.map(n => 'T' + n).join(' · ')}` : '');

// QA 개수 대조(12-15 공정 다지기 4-B) — 아이템 · 돈이 오가는 기능은 더미가 직접 센 수(넣은 · 받은 · 쓴)를 끝에 DB 와 견주는 칸이 있어야 QA 를 승인한다
//   설계가 「아이템 · 돈이 오감: 예」면 QA 결과에 [개수 <이 실행의 시험 이름>] 칸이 하나 이상 있어야 한다. 그 줄이 없는 설계(옛 설계 · 버그 가지)는 대조하지 않는다
//   꼬리표에 시험 이름을 넣는 까닭 — bot_dummy_qa 는 모든 기능의 칸을 담으니 [개수] 만 보면 앞 기능이 넣은 칸으로 다음 기능이 그냥 통과한다
function movesGoods(r) {
  const d = r.stages.find(s => s.key === 'design');
  const m = ((d && d.plan) || '').match(/아이템\s*·\s*돈이\s*오감\s*\**\s*[:：]\s*\**\s*(예|아니오)/);
  return m ? m[1] === '예' : null;
}
const countCells = (r, st) => ((st.result && st.result.cases) || []).flatMap(c => [...(c.oks || []), ...(c.fails || [])]).filter(l => l.includes(`[개수 ${r.testName}]`)).length;
function countLine(r, st) {
  const g = movesGoods(r);
  return g === null ? 'QA 개수 대조 — 설계에 「아이템 · 돈이 오감」 줄이 없어 건너뜀(이 규칙 전의 옛 설계)'
    : !g ? 'QA 개수 대조 — 아이템 · 돈이 안 오가는 기능(설계)이라 건너뜀' : `QA 개수 대조 — [개수 ${r.testName}] 칸 ${countCells(r, st)}개`;
}

// 번호 겹침(12-16 공정 다지기 8 — 설계 AI 는 다른 건의 설계를 몰라, 여섯 건 중 다섯이 봇 시험 캐릭터 번호 TEST_NO 15 를, 셋이 패킷 번호 1150~ 를 골랐다)
//   테스트 단계 = 시험 번호(Tests/BotTest/*.cpp 의 TEST_NO) · 구현(수정) 단계 = 시험 번호 + 패킷 번호(Protocol.h MsgType — 웹 시험 · QA 칸도 구현 단계가 만든다)
//   겹치면 승인 거절. 읽은 개수를 기록에 남긴다(0 은 「없었다」와 「못 읽었다」를 안 가른다). 파일이 없는 리포(도구 자체 시험의 가짜 리포 일부)는 건너뛴다고 적는다
//   컴파일러는 enum 값 겹침을 안 막고, 캐릭터 번호가 겹친 두 시험은 같은 캐릭터 줄을 쓴다(Db.h TestCharacterId — 시험마다 1000칸 대역) — 사람이 매번 기억할 일이 아니다
const PROTOCOL_H = 'Shared/Protocol/Protocol.h';
const groupDup = pairs => { const by = new Map(); for (const [v, who] of pairs) (by.get(v) || by.set(v, []).get(v)).push(who); return [...by].filter(([, w]) => w.length > 1); };
function testNoClash() {
  const dir = path.join(ROOT, 'Tests', 'BotTest');
  if (!fs.existsSync(dir)) return { line: '시험 번호 겹침 — Tests/BotTest 없음 · 건너뜀', bad: null };
  const pairs = [];
  for (const f of fs.readdirSync(dir).filter(f => f.endsWith('.cpp')).sort())
    for (const m of fs.readFileSync(path.join(dir, f), 'utf8').matchAll(/\bTEST_NO\s*=\s*(\d+)/g)) pairs.push([Number(m[1]), f]);
  const dup = groupDup(pairs);
  return { line: `시험 번호 겹침 — TEST_NO ${pairs.length}개 읽음 · 겹침 ${dup.length}`,
    bad: dup.length ? `시험 번호 TEST_NO 가 겹침: ${dup.map(([v, w]) => `${v}(${w.join(' · ')})`).join(' / ')} — 리포에서 비어 있는 다음 번호로 바꿀 것` : null };
}
function msgTypeClash() {
  const p = path.join(ROOT, PROTOCOL_H);
  if (!fs.existsSync(p)) return { line: `패킷 번호 겹침 — ${PROTOCOL_H} 없음 · 건너뜀`, bad: null };
  const m = fs.readFileSync(p, 'utf8').match(/enum\s+class\s+MsgType\b[^{]*\{([\s\S]*?)\};/);
  if (!m) return { line: '패킷 번호 겹침 — MsgType 을 못 찾음', bad: `${PROTOCOL_H} 에서 enum class MsgType 을 못 읽음` };
  const body = m[1].replace(/\/\*[\s\S]*?\*\//g, '').replace(/\/\/[^\n]*/g, '');
  if (/^\s*#/m.test(body)) return { line: '패킷 번호 겹침 — MsgType 안에 #if 줄', bad: 'MsgType 안에 전처리 줄(#if 등)이 있어 번호를 못 셈 — 빌드마다 번호가 달라진다' };
  const pairs = [], val = new Map(), unread = [];
  let next = 0;
  for (const t of body.split(',').map(s => s.trim()).filter(Boolean)) {
    // 이름 · 이름 = 숫자 · 이름 = 앞 이름 (+ 숫자) — 그 밖의 꼴은 못 읽음(번호를 셀 수 없으니 승인 안 함)
    const e = t.match(/^([A-Za-z_]\w*)(?:\s*=\s*(?:(\d+|0x[0-9a-fA-F]+)|([A-Za-z_]\w*)(?:\s*\+\s*(\d+))?))?$/);
    if (!e || (e[3] && !val.has(e[3]))) { unread.push(t.split(/\s/)[0]); continue; }
    const v = e[2] !== undefined ? Number(e[2]) : e[3] ? val.get(e[3]) + Number(e[4] || 0) : next;
    val.set(e[1], v);
    pairs.push([v, e[1]]);
    next = v + 1;
  }
  const dup = groupDup(pairs);
  const bad = [];
  if (unread.length) bad.push(`MsgType 줄을 못 읽음: ${unread.join(' · ')} — 번호를 숫자로 적을 것`);
  if (dup.length) bad.push(`패킷 번호 MsgType 이 겹침: ${dup.map(([v, w]) => `${v}(${w.join(' · ')})`).join(' / ')} — 앞 기능 뒤 비어 있는 번호로 바꿀 것`);
  return { line: `패킷 번호 겹침 — MsgType ${pairs.length}개 읽음 · 겹침 ${dup.length}` + (unread.length ? ` · 못 읽음 ${unread.length}` : ''), bad: bad.join(' / ') || null };
}
const numberChecks = st => (st.key === 'test' ? [testNoClash()] : DEF.stages[st.key].base ? [testNoClash(), msgTypeClash()] : []);

// 마지막 단계를 승인하면 기준 DB 를 새로 뜬다(12-15 공정 다지기 4-C) — 이번 건까지 들어간 시험 DB 가 다음 건의 DB 업그레이드 시험(bot_db_upgrade)의 「옛 버전」이 된다
//   승인은 이미 끝났다 — 못 떠도 승인을 무르지 않고 기록에 남긴다. 뜬 파일(Tests/BotTest/fixtures)은 이번 건 커밋에 같이 넣는다
function refreshFixture(r, st) {
  exec(DEF.fixtureCmd, st, r).then(a => {
    st.log += a.code === 0 ? '\n기준 DB 새로 뜸 — Tests/BotTest/fixtures 를 이번 건 커밋에 같이 넣을 것\n' : `\n기준 DB 못 뜸(끝 코드 ${a.code}) — 손으로 ${DEF.fixtureCmd.join(' ')}\n`;
    save(r);
  });
}

function approve(r, i, body, by = 'human') {
  const st = r.stages[i], def = DEF.stages[st.key];
  if (st.status !== 'pass' && st.status !== 'manual') throw new Refuse('통과했거나 사람이 직접 한 단계만 승인한다');
  const bad = [];
  if (def.plan) {
    if (typeof body.plan === 'string' && body.plan.trim()) st.plan = body.plan.trim();
    if (!st.plan) bad.push('설계 · 재현 내용이나 문서 경로를 적을 것 — 다음 단계의 AI 에 그대로 넘어간다');
    for (const k of Object.keys(DEF.checks)) {
      const c = r.checks[k];
      if (c.need === null || (c.need === false && !c.why)) bad.push(`${DEF.checks[k].title}: 「필요」 또는 「해당 없음 + 까닭」을 정할 것`);
    }
  }
  if (st.sourceHash && st.sourceHash !== sourceHash(ROOT)) bad.push('이 단계를 돌린 뒤 소스가 바뀜 — 다시 실행할 것');
  if (typeof body.note === 'string' && body.note.trim()) st.note = body.note.trim();
  // 폴더 밖 감사(D) — 시험 보강 메모와 칸을 나눈다(한 메모가 둘을 같이 풀면 안 된다)
  if (typeof body.auditNote === 'string' && body.auditNote.trim()) st.auditNote = body.auditNote.trim();
  const found = guard.auditProblem(st.audit);
  if (found && !st.auditNote) bad.push(`폴더 밖 감사 — ${found} — AI 가 한 것이면 되돌리고 이 단계부터 다시, 같은 때 다른 작업이 한 것이면 무엇인지 감사 메모에 적을 것`);
  if (def.base) {
    const t = r.stages.find(s => s.key === 'test');
    if (t.testHash !== st.testHash && !st.note) bad.push('테스트 단계 뒤에 시험 파일이 바뀜 — 시험을 보강한 것이면 무엇을 왜 바꿨는지 메모에 적을 것');
  }
  for (const [k, c] of Object.entries(DEF.checks)) if (c.stages.includes(st.key)) { const p = checkProblem(r, k); if (p) bad.push(p); }
  if (st.key === 'test') {
    const v = coverage(r, st);
    if (v.missing.length) { bad.push(`설계 시험 목록 중 칸이 없는 번호 ${v.missing.map(n => 'T' + n).join(' · ')} — 시험에 [T번호] 칸을 더할 것`); st.log += `\n승인 못 함 — ${coverageLine(v)}\n`; }
  }
  for (const n of numberChecks(st)) if (n.bad) { bad.push(n.bad); st.log += `\n승인 못 함 — ${n.line}\n`; }
  if (st.key === 'qa' && movesGoods(r) && !countCells(r, st)) {
    bad.push(`아이템 · 돈이 오가는 기능인데 QA 결과에 [개수 ${r.testName}] 칸이 없음 — 더미가 넣은 · 받은 · 쓴 수를 직접 세어 끝에 DB 와 견주는 칸을 구현 단계에서 넣을 것`);
    st.log += `\n승인 못 함 — ${countLine(r, st)}\n`;
  }
  if (bad.length) { save(r); throw new Refuse('승인 못 함 — ' + bad.join(' / ')); }
  st.approved = true;
  st.approvedBy = by;
  if (r.stages[i + 1] && r.stages[i + 1].status === 'waiting') r.stages[i + 1].status = 'ready';
  save(r);
  if (i === r.stages.length - 1 && DEF.fixtureCmd) refreshFixture(r, st);
  startNext(r, i + 1, by);
}

const send = (res, code, body, type = 'application/json; charset=utf-8') => {
  res.writeHead(code, { 'Content-Type': type, 'Cache-Control': 'no-store' });
  res.end(typeof body === 'string' ? body : JSON.stringify(body));
};
const readBody = req => new Promise(res => { let b = ''; req.on('data', c => (b += c)); req.on('end', () => { try { res(JSON.parse(b || '{}')); } catch (e) { res({}); } }); });

const server = http.createServer(async (req, res) => {
  try {
    const url = new URL(req.url, 'http://x');
    const parts = url.pathname.split('/').filter(Boolean);
    if (req.method === 'GET' && url.pathname === '/') return send(res, 200, fs.readFileSync(path.join(__dirname, 'index.html'), 'utf8'), 'text/html; charset=utf-8');
    if (req.method === 'GET' && url.pathname === '/api/pipeline') return send(res, 200, DEF);
    if (req.method === 'GET' && url.pathname === '/api/runs') return send(res, 200, [...runs.values()].map(r => ({ id: r.id, line: r.line, request: r.request, created: r.created })).reverse());
    if (parts[0] === 'api' && parts[1] === 'runs') {
      if (req.method === 'POST' && parts.length === 2) {
        const b = await readBody(req);
        if (!b.request) return send(res, 400, { error: '요청 한 줄을 넣을 것' });
        return send(res, 200, newRun(b.line || 'main', String(b.request), b.testName, b.cell, b.gates));
      }
      const r = runs.get(parts[2]);
      if (!r) return send(res, 404, { error: '없는 실행' });
      if (req.method === 'GET' && parts.length === 3) return send(res, 200, r);
      if (req.method === 'POST' && parts[3] === 'test-name') { const b = await readBody(req); setTest(r, b.testName, b.cell); return send(res, 200, r); }
      if (req.method === 'POST' && parts[3] === 'checks') { setChecks(r, await readBody(req)); return send(res, 200, r); }
      if (req.method === 'POST' && parts[3] === 'gates') {
        const b = await readBody(req);
        setGates(r, b);
        // 사람으로 두었다가 끈 단계가 이미 통과해 기다리던 중이면 지금 승인을 시도한다
        r.stages.forEach((s, i) => { if (b[s.key] === 'auto' && s.status === 'pass' && !s.approved) autoApprove(r, i); });
        return send(res, 200, r);
      }
      const i = Number(parts[4]);
      if (parts[3] === 'stages' && r.stages[i]) {
        if (req.method === 'POST' && parts[5] === 'run') {
          const b = await readBody(req);
          const p = runStage(r, i, !!b.liveAi, String(b.feedback || '').trim());
          // 시작 전에 거절된 것은 바로 알리고, 시작했으면 기다리지 않는다(화면이 1.5초마다 다시 읽는다)
          const early = await Promise.race([p.then(() => null, e => e), new Promise(z => setTimeout(z, 50, null))]);
          if (early) throw early;
          return send(res, 200, r);
        }
        if (req.method === 'POST' && parts[5] === 'approve') { approve(r, i, await readBody(req)); return send(res, 200, r); }
      }
    }
    send(res, 404, { error: '없는 길' });
  } catch (e) {
    send(res, e instanceof Refuse ? 409 : 500, { error: e.message });
  }
});
server.listen(PORT, '127.0.0.1', () => console.log(`AI 공정 툴 — http://127.0.0.1:${PORT}`));
