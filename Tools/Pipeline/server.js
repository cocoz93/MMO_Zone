'use strict';
// AI 공정 툴 — 러프판(12-10 밤). 요청 한 줄 → 단계 카드 → 단계마다 실행 · 사람 승인 → 결과 표 · 걸린 시간 · 바퀴 수
//   쓰는 법(리포 뿌리에서): node Tools/Pipeline/server.js   → 브라우저로 http://127.0.0.1:8770
//   127.0.0.1 에만 연다 — 모든 주소에 열면 윈도 방화벽이 node 허용 창을 띄운다(내 PC 에서만 쓰는 툴이라 열 까닭이 없다)
//   AI 단계는 기본이 「미리보기」(보낼 명령만 보여 줌). 화면의 「AI 실제 호출」을 켜야 claude -p 를 부른다
//   단계 정의 = pipeline.json · 실행 기록 = build-vs/pipeline-runs/<번호>.json(빌드 폴더라 git 에 안 들어간다)
const http = require('http');
const fs = require('fs');
const path = require('path');
const { spawn } = require('child_process');

const ROOT = path.resolve(__dirname, '..', '..');
const DEF = JSON.parse(fs.readFileSync(path.join(__dirname, 'pipeline.json'), 'utf8'));
const RUNS = path.join(ROOT, 'build-vs', 'pipeline-runs');
const LATEST = path.join(ROOT, 'build-vs', 'bot-results', 'latest.json');
const PORT = Number(process.env.PIPELINE_PORT || 8770);
fs.mkdirSync(RUNS, { recursive: true });

const runs = new Map();
for (const f of fs.readdirSync(RUNS).filter(f => f.endsWith('.json'))) {
  try { const r = JSON.parse(fs.readFileSync(path.join(RUNS, f), 'utf8')); runs.set(r.id, r); } catch (e) { /* 깨진 기록은 건너뛴다 */ }
}
const save = r => fs.writeFileSync(path.join(RUNS, r.id + '.json'), JSON.stringify(r, null, 2));

function newRun(line, request, testName) {
  if (!DEF.lines[line]) throw new Error('없는 줄기 ' + line);
  const now = new Date();
  const p2 = n => String(n).padStart(2, '0');
  const id = `${now.getFullYear()}${p2(now.getMonth() + 1)}${p2(now.getDate())}-${p2(now.getHours())}${p2(now.getMinutes())}${p2(now.getSeconds())}-${Math.random().toString(36).slice(2, 6)}`; // 이름 = 내 PC 시각(회귀 실행기 기록과 같은 꼴)
  const r = {
    id, line, request, testName: testName || '', created: now.toISOString(),
    stages: DEF.lines[line].stages.map(key => ({ key, status: 'waiting', attempts: 0, totalMs: 0, log: '', result: null, approved: false })),
  };
  r.stages[0].status = 'ready';
  runs.set(id, r);
  save(r);
  return r;
}

const fill = (s, r) => s.replace(/\{request\}/g, r.request).replace(/\{testName\}/g, r.testName);

// 명령 하나 — 출력은 단계 기록에 붙인다(끝 64KB 만)
function exec(argv, st, r) {
  return new Promise(res => {
    st.log += `\n$ ${argv.map(a => (/\s/.test(a) ? JSON.stringify(a) : a)).join(' ')}\n`;
    const p = spawn(argv[0], argv.slice(1), { cwd: ROOT, shell: false, windowsHide: true, stdio: ['ignore', 'pipe', 'pipe'] }); // 입력을 닫는다 — 안 닫으면 claude -p 가 입력을 3초 기다린다(12-10 확인)
    const add = d => { st.log = (st.log + d.toString('utf8')).slice(-65536); };
    p.stdout.on('data', add);
    p.stderr.on('data', add);
    p.on('error', e => { add('실행 못 함: ' + e.message + '\n'); res(-1); });
    p.on('close', code => { save(r); res(code); });
  });
}

async function runStage(r, i, liveAi) {
  const st = r.stages[i];
  const def = DEF.stages[st.key];
  if (st.status === 'running') return;
  st.status = 'running';
  st.attempts += 1;
  st.approved = false;
  st.log = `── ${st.attempts}번째 ${new Date().toLocaleString('ko-KR')}\n`;
  st.result = null;
  const t0 = Date.now();
  save(r);
  let ok = true;
  let manual = false; // 미리보기로 AI 를 안 불렀고 기계 확인도 없음 → 「사람이 직접」(통과로 세지 않는다)
  if (def.who === 'ai') {
    const prompt = fill(def.prompt, r);
    const argv = DEF.aiCommand.map(a => (a === '{prompt}' ? prompt : a));
    if (liveAi) ok = (await exec(argv, st, r)) === 0;
    else { st.log += `[미리보기] AI 를 부르지 않았다. 보낼 명령: ${argv.filter(a => a !== prompt).join(' ')} <아래 글>\n${prompt}\n(사람이 직접 했으면 「승인」 · AI 에 시키려면 「AI 실제 호출」을 켜고 「다시」)\n`; manual = !def.check; }
    if (ok && def.check) {
      if (!r.testName) { st.log += '\n시험 이름(ctest 이름)이 없어 확인을 건너뜀\n'; }
      else {
        const built = (await exec(def.check.build.map(a => fill(a, r)), st, r)) === 0;
        const code = built ? await exec(def.check.cmd.map(a => fill(a, r)), st, r) : -1;
        const passed = code === 0;
        ok = built && (def.check.expect === 'pass' ? passed : !passed);
        st.log += `\n확인: 시험 ${passed ? '통과' : '실패'} · 기대 ${def.check.expect === 'pass' ? '통과' : '실패'} → ${ok ? '맞음' : '어긋남'}${built ? '' : ' (빌드 실패)'}\n`;
      }
    }
  } else {
    const before = fs.existsSync(LATEST) ? fs.statSync(LATEST).mtimeMs : 0;
    const code = await exec(def.cmd.map(a => fill(a, r)), st, r);
    ok = code === 0;
    if (fs.existsSync(LATEST) && fs.statSync(LATEST).mtimeMs > before) {
      try { st.result = JSON.parse(fs.readFileSync(LATEST, 'utf8')); } catch (e) { st.result = null; }
    }
  }
  st.totalMs += Date.now() - t0;
  st.lastMs = Date.now() - t0;
  st.status = manual ? 'manual' : ok ? 'pass' : 'fail';
  save(r);
}

function approve(r, i) {
  const st = r.stages[i];
  if (st.status !== 'pass' && st.status !== 'manual') throw new Error('통과했거나 사람이 직접 한 단계만 승인한다');
  st.approved = true;
  if (r.stages[i + 1] && r.stages[i + 1].status === 'waiting') r.stages[i + 1].status = 'ready';
  save(r);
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
        return send(res, 200, newRun(b.line || 'main', String(b.request), String(b.testName || '')));
      }
      const r = runs.get(parts[2]);
      if (!r) return send(res, 404, { error: '없는 실행' });
      if (req.method === 'GET' && parts.length === 3) return send(res, 200, r);
      if (req.method === 'POST' && parts[3] === 'test-name') { r.testName = String((await readBody(req)).testName || ''); save(r); return send(res, 200, r); }
      const i = Number(parts[4]);
      if (parts[3] === 'stages' && r.stages[i]) {
        if (req.method === 'POST' && parts[5] === 'run') {
          if (r.stages[i].status === 'waiting') return send(res, 400, { error: '앞 단계 승인 전' });
          const b = await readBody(req);
          runStage(r, i, !!b.liveAi);
          return send(res, 200, r);
        }
        if (req.method === 'POST' && parts[5] === 'approve') { approve(r, i); return send(res, 200, r); }
      }
    }
    send(res, 404, { error: '없는 길' });
  } catch (e) {
    send(res, 500, { error: e.message });
  }
});
// 직접 실행하면 화면을 연다 · require 하면 단계 함수만 쓴다(시험·명령줄용 — 승인 순서를 거치지 않으니 화면에서는 안 쓴다)
if (require.main === module) server.listen(PORT, '127.0.0.1', () => console.log(`AI 공정 툴 — http://127.0.0.1:${PORT}`));
module.exports = { newRun, runStage, approve, runs, DEF };
