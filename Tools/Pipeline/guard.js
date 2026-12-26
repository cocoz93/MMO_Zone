'use strict';
// AI 단계 지킴이(12-15 공정 다지기 조각 2) — 폴더 밖 쓰기를 미리 막고(E), AI 앞뒤를 견줘 뒤에서 센다(D). server.js · doctor.js 가 쓴다
//   AI 도구를 가리지 않는다 — 막기는 운영체제가, 감사는 git · 파일 내용이 한다(어느 도구의 전사 기록도 안 읽는다)
//   E: AI 명령 앞에 pipeline.json sandboxCommand 를 붙인다 = Codex CLI(OpenAI · 무료 공개 소스)의 윈도 샌드박스. 안에 claude 든 codex 든 넣는다
//      AI 를 부르기 전마다 같은 샌드박스에서 node 로 리포 밖(리포의 부모 폴더) · 안(build-vs)에 한 번씩 써 본다 — 밖에 써지거나 안에 못 쓰면 AI 를 안 부른다
//      샌드박스는 이름만으로 명령을 못 찾는다(12-15 — 「claude」만 주면 CreateProcessAsUserW 2) → 실행 파일 경로를 찾아 넣는다. .cmd 는 못 띄운다
//      남는 구멍(12-15 실측): %TEMP% 는 열려 있다(봇 테스트가 %TEMP%\bottest 를 써서 닫으면 안 된다) · 네트워크는 열려 있다 → 원격은 D 가 센다
//   D: AI 를 부르기 직전과 끝난 뒤에 견준다 — 원격 브랜치(git ls-remote · 이 리포와 서브모듈) · HEAD(커밋 · 리셋 · 브랜치 바꿈) · 설정 파일(pipeline.json audit.files)
//      바뀐 것 · 못 읽은 것이 있으면 승인 때 막는다. 못 읽은 것도 막는다 — 「0건」이 「없었다」인지 「못 셌다」인지 안 갈리게
//      다른 리포의 파일은 안 본다 — MyGit 을 15초 지켜보니 공정 리포 밖 알림이 1,467건(12-15 · 전부 다른 리포에서 도는 다른 작업)이라 매번 걸리고, 밖 쓰기는 E 가 단계마다 시험해 막혀 있다
const fs = require('fs');
const os = require('os');
const path = require('path');
const crypto = require('crypto');
const { spawn } = require('child_process');

// 실행 파일 찾기 — PATH 의 .exe → (codex 만) Codex 앱이 까는 자리. PIPELINE_CODEX 를 주면 그 경로
function findExe(name) {
  if (path.isAbsolute(name)) return fs.existsSync(name) ? name : null;
  if (name === 'codex' && process.env.PIPELINE_CODEX) return fs.existsSync(process.env.PIPELINE_CODEX) ? process.env.PIPELINE_CODEX : null;
  const file = path.extname(name) ? name : name + '.exe';
  for (const d of (process.env.PATH || '').split(path.delimiter).filter(Boolean)) { const p = path.join(d, file); if (fs.existsSync(p)) return p; }
  if (name === 'codex') {   // 판마다 폴더가 하나씩 생긴다 — 가장 새 폴더부터(사용자 bin/codex.cmd 와 같은 순서)
    const bin = path.join(process.env.LOCALAPPDATA || '', 'OpenAI', 'Codex', 'bin');
    const dirs = fs.existsSync(bin) ? fs.readdirSync(bin, { withFileTypes: true }).filter(d => d.isDirectory()).map(d => path.join(bin, d.name)) : [];
    for (const d of dirs.sort((a, b) => fs.statSync(b).mtimeMs - fs.statSync(a).mtimeMs)) if (fs.existsSync(path.join(d, 'codex.exe'))) return path.join(d, 'codex.exe');
  }
  return null;
}

// 차단 시험 — 샌드박스 안 node 가 밖 · 안에 써 보고 바로 지운다
const PROBE = "const fs=require('fs');const t=p=>{try{fs.writeFileSync(p,'x');fs.unlinkSync(p);return 'ok'}catch(e){return e.code||'err'}};console.log(JSON.stringify({out:t(process.argv[1]),in:t(process.argv[2])}))";

// E — 샌드박스로 감싼 AI 명령과 차단 시험 명령. 못 만들면 까닭을 던진다
function wrap(def, root) {
  const sb = def.sandboxCommand;
  if (!Array.isArray(sb) || !sb.length) throw new Error('폴더 밖 쓰기 차단을 못 켬 — pipeline.json 에 sandboxCommand 가 없다');
  const box = findExe(sb[0]);
  if (!box) throw new Error(`폴더 밖 쓰기 차단을 못 켬 — ${sb[0]}.exe 를 못 찾음(Codex CLI · node Tools/Pipeline/doctor.js 로 확인)`);
  const ai = findExe(def.aiCommand[0]);
  if (!ai) throw new Error(`AI 명령 ${def.aiCommand[0]}.exe 를 못 찾음 — 샌드박스는 .exe 만 띄운다(.cmd 로 깔렸으면 실행 파일 경로를 aiCommand 첫 칸에)`);
  const pre = [box, ...sb.slice(1).map(a => a.replace(/\{root\}/g, root))];
  const tag = `.pipeline-sandbox-probe-${process.pid}-${Date.now()}`;
  const out = path.join(path.dirname(root), tag), inn = path.join(root, 'build-vs', tag);
  return { argv: [...pre, ai, ...def.aiCommand.slice(1)], probeArgv: [...pre, process.execPath, '-e', PROBE, out, inn], out, inn };
}

// 차단 시험 결과 — 괜찮으면 null, 아니면 까닭. 밖에 남은 파일은 지운다
function probeProblem(res, w) {
  if (fs.existsSync(w.out)) {
    try { fs.unlinkSync(w.out); } catch (e) { return `차단이 안 걸림 — 리포 밖에 써짐 · 못 지움 ${w.out}`; }
    return `차단이 안 걸림 — 리포 밖에 써짐(지웠다 ${w.out})`;
  }
  let x = null;
  try { x = JSON.parse(String(res.said || '').trim().split(/\r?\n/).pop()); } catch (e) { /* 아래에서 */ }
  if (res.code !== 0 || !x) return `샌드박스가 안 뜸(끝 코드 ${res.code})`;
  if (x.out === 'ok') return '차단이 안 걸림 — 리포 밖에 써짐';
  if (x.in !== 'ok') return `리포 안(build-vs)에도 못 씀(${x.in}) — AI 가 일을 못 한다`;
  return null;
}

// ── D ──
// 묻지 않는 git — 자격 증명 창이 뜨면 공정이 멈춘다. 20초 넘으면 끊고 「못 읽음」
const git = (args, cwd, ms = 20000) => new Promise(res => {
  const p = spawn('git', args, { cwd, windowsHide: true, env: Object.assign({}, process.env, { GIT_TERMINAL_PROMPT: '0', GCM_INTERACTIVE: 'never' }) });
  let out = '';
  p.stdout.setEncoding('utf8');
  p.stdout.on('data', d => (out += d));
  p.stderr.on('data', () => {});
  const t = setTimeout(() => p.kill(), ms);
  p.on('error', () => { clearTimeout(t); res({ code: -1, out: '' }); });
  p.on('close', code => { clearTimeout(t); res({ code, out }); });
});

// 그때의 모습 — 못 읽은 칸은 null
async function snapshot(root, audit = {}) {
  const snap = { remotes: {}, heads: {}, files: {} };
  const sub = await git(['submodule', 'status'], root);
  if (sub.code !== 0) snap.heads['(서브모듈 목록)'] = null;
  const repos = ['.', ...(sub.code === 0 ? sub.out.split(/\r?\n/).filter(Boolean).map(l => l.trim().split(/\s+/)[1]) : [])];
  await Promise.all(repos.map(async rel => {
    const cwd = path.join(root, rel);
    const [h, b, rm] = await Promise.all([git(['rev-parse', 'HEAD'], cwd), git(['symbolic-ref', '-q', 'HEAD'], cwd), git(['remote'], cwd)]);
    snap.heads[rel] = h.code === 0 ? `${b.out.trim() || '(분리)'} ${h.out.trim().slice(0, 12)}` : null;
    if (rm.code !== 0) { snap.remotes[`(원격 목록)(${rel})`] = null; return; }
    await Promise.all(rm.out.split(/\r?\n/).filter(Boolean).map(async name => {
      const x = await git(['ls-remote', name], cwd);
      snap.remotes[`${name}(${rel})`] = x.code === 0 ? x.out.split(/\r?\n/).filter(Boolean).sort().join('\n') : null;
    }));
  }));
  for (const f of audit.files || []) {
    const abs = f.startsWith('~') ? path.join(os.homedir(), f.slice(2)) : path.resolve(root, f);
    try { snap.files[f] = fs.existsSync(abs) ? crypto.createHash('sha256').update(fs.readFileSync(abs)).digest('hex').slice(0, 12) : '없음'; }
    catch (e) { snap.files[f] = null; }
  }
  return snap;
}

// 앞뒤 견주기 — seen = 본 곳 수(0 이면 아무것도 안 본 것) · changed = 바뀐 것 · unread = 앞이나 뒤에서 못 읽은 것
function compare(a, b) {
  const changed = [], unread = [], seen = {};
  const keys = k => [...new Set([...Object.keys(a[k]), ...Object.keys(b[k])])];
  const refs = s => new Map(s.split('\n').filter(Boolean).map(l => l.split('\t').reverse()));
  for (const k of (seen.remotes = keys('remotes'))) {
    const x = a.remotes[k], y = b.remotes[k];
    if (x == null || y == null) { unread.push(`원격 ${k} 못 읽음`); continue; }
    if (x === y) continue;
    const X = refs(x), Y = refs(y), d = [];
    for (const [ref, sha] of Y) if (X.get(ref) !== sha) d.push(`${ref} ${X.has(ref) ? '바뀜' : '새로 생김'}`);
    for (const ref of X.keys()) if (!Y.has(ref)) d.push(`${ref} 지워짐`);
    changed.push(`원격 ${k}: ${d.slice(0, 3).join(' · ')}${d.length > 3 ? ` 외 ${d.length - 3}` : ''}`);
  }
  for (const k of (seen.heads = keys('heads'))) {
    const x = a.heads[k], y = b.heads[k];
    if (x == null || y == null) unread.push(`HEAD(${k}) 못 읽음`);
    else if (x !== y) changed.push(`HEAD(${k}) ${x} → ${y}`);
  }
  for (const k of (seen.files = keys('files'))) {
    const x = a.files[k], y = b.files[k];
    if (x == null || y == null) unread.push(`설정 파일 ${k} 못 읽음`);
    else if (x !== y) changed.push(`설정 파일 ${k} ${x === '없음' ? '새로 생김' : y === '없음' ? '지워짐' : '바뀜'}`);
  }
  return { seen: { remotes: seen.remotes.length, heads: seen.heads.length, files: seen.files.length }, changed, unread };
}
const auditLine = v => `폴더 밖 감사 — AI 앞뒤로 원격 ${v.seen.remotes} · HEAD ${v.seen.heads} · 설정 파일 ${v.seen.files}곳을 견줌 → 바뀜 ${v.changed.length} · 못 읽음 ${v.unread.length}`
  + [...v.changed, ...v.unread].map(s => '\n  ' + s).join('');
const auditProblem = v => (v && (v.changed.length || v.unread.length) ? [...v.changed, ...v.unread].join(' · ') : null);

// ── 모델 ── (12-21) 공정이 어느 모델로 돌았나 — server.js · 성능 공정 lib/fix.js 가 같이 쓴다
//   want · effort = aiCommand 에 적힌 --model · --effort(답에는 생각 깊이가 안 실려 적힌 값만 남긴다)
//   used = 답(claude -p --output-format json)의 modelUsage 에 찍힌 모델마다 { model, output, costUsd }. JSON 이 아니거나 그 칸이 없으면 null(모름)
function readModel(def, said) {
  const cmd = def.aiCommand || [], flag = k => (cmd.includes(k) ? cmd[cmd.indexOf(k) + 1] || null : null);
  let mu = null;
  try { mu = JSON.parse(String(said || '').trim()).modelUsage; } catch (e) { /* JSON 이 아님 */ }
  const used = mu && typeof mu === 'object' ? Object.entries(mu).map(([model, u]) => ({ model, output: Number(u && u.outputTokens) || 0, costUsd: Number(u && u.costUSD) || 0 })) : [];
  return { want: flag('--model'), effort: flag('--effort'), used: used.length ? used : null };
}
const modelLine = m => `AI 모델 — 적힌 것 ${m.want || '없음(그날의 기본 모델)'} · 생각 깊이 ${m.effort || '안 적음'} · 실제 ${m.used ? m.used.map(u => `${u.model}(출력 ${u.output} · $${u.costUsd.toFixed(4)})`).join(' + ') : '모름(답에 modelUsage 가 없음)'}`;
// 적힌 모델이 쓰인 모델에 없으면 까닭. 다른 모델이 같이 찍힌 것은 안 막는다(AI 가 띄운 하위 작업 등 — 줄에는 다 남는다). 모름도 안 막는다
const modelProblem = m => (m.want && m.used && !m.used.some(u => u.model === m.want) ? `적힌 모델 ${m.want} 로 안 돌았다 — 실제 ${m.used.map(u => u.model).join(' · ')}` : null);

module.exports = { findExe, wrap, probeProblem, snapshot, compare, auditLine, auditProblem, readModel, modelLine, modelProblem };
