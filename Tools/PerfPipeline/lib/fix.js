'use strict';
// 수정기(플랜 2.1 · 7절 조각 10) — 후보 하나를 AI 에게 맡겨 작업 폴더를 고친다. 자기 수정의 채점(범위 검사 · 판정)은 안 한다 — 실행기 몫
//   감싸기는 컨텐츠 공정의 Tools/Pipeline/guard.js 를 그대로 쓴다 — 샌드박스(리포 밖 쓰기를 운영체제가 거절) · 부르기 전 차단 시험 · 앞뒤 감사(원격 · HEAD · 설정 파일)
//   AI 명령 · 샌드박스 · 감사 파일은 Tools/Pipeline/pipeline.json 의 aiCommand · sandboxCommand · audit — 한 곳에서만 고친다
//   뿌리는 리포 뿌리로 넘긴다 — guard 의 차단 시험 「안쪽」 자리가 <뿌리>/build-vs 로 박혀 있다(guard.js:44)
//   지시문은 표준 입력으로(Tools/Pipeline/server.js:190-197 과 같게). 바뀐 파일 목록은 AI 의 말이 아니라 앞뒤 바이트를 견줘 만든다(플랜 2.1)
//   앞서 버린 시도(tried — 반복이 넘긴다)가 있으면 지시문에 끝 판정과 고친 내용(diff)을 싣는다 — 같은 길을 다시 가지 않게(인사이트집 닫기-12). 고친 내용은 되돌리기 전에 떠서 <기록 폴더>/patch.diff 에 남긴다
//   되돌리기는 AI 를 부르기 전에 떠 둔 작업 폴더 사본(<기록 폴더>/before/)으로 — 되돌린 뒤 파일마다 sha256 이 앞과 같은지 다시 본다
//   작업 폴더가 git 작업 폴더(바로 아래 .git)면 파일 목록 · 사본 · 되돌리기를 git 목록으로만 한다(lib/srchash.js listFiles — 연결부 작업 폴더가 리포 뿌리일 때
//   빌드 폴더 · .git · 판 묶음까지 사본으로 뜨거나 걷지 않게). 빈 폴더 정리도 그때는 AI 가 만든 파일의 부모 폴더만 본다
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const { spawn, spawnSync } = require('child_process');
const { pipelineDir, config } = require('./paths');
const { listFiles } = require('./srchash');

const LABEL = {
  changed: '고침', noChange: '수정 없음', failed: 'AI 실패', outOfScope: '범위 밖 — 막힘', noGuard: '폴더 밖 쓰기 차단을 못 켬',
  answerVisible: '작업 폴더에 답안이 보임', audit: '폴더 밖 감사 걸림', wrongModel: '적힌 모델로 안 돎', restoreFailed: '되돌리기 실패',
};
// 수정기 갈래 → 끝 코드. 고침 · 수정 없음 · AI 실패는 0(공정이 다음 시도로 간다 — 8.2 한 후보 3번 실패), 범위 밖 1(막힘),
//   차단을 못 켬 · 답안이 보임 2(시작 못 함 — 준비물 빠짐), 감사 걸림 · 적힌 모델로 안 돎(다시 해도 같다) · 되돌리기 실패 5(멈춤) — 모르는 갈래는 멈춤
function exitOfFix(kind) {
  switch (kind) {
    case 'changed': case 'noChange': case 'failed': return 0;
    case 'outOfScope': return 1;
    case 'noGuard': case 'answerVisible': return 2;
    case 'audit': case 'wrongModel': case 'restoreFailed': return 5;
    default: return 5;
  }
}

// 폴더 안 파일마다 sha256 — 열쇠는 「/」 로 쓴 상대 경로. 목록은 listFiles(git 작업 폴더면 git 목록 · 아니면 다 걷되 .git 은 빼고)
function fileMap(dir) {
  const m = new Map();
  for (const r of listFiles(dir).files) m.set(r, crypto.createHash('sha256').update(fs.readFileSync(path.join(dir, r))).digest('hex'));
  return m;
}
// 사본 뜨기 — 목록에 든 파일만(바이트 그대로). git 작업 폴더면 빌드 폴더 · .git 을 안 옮긴다
function copyListed(dir, to, files) {
  for (const f of files) { const d = path.join(to, f); fs.mkdirSync(path.dirname(d), { recursive: true }); fs.copyFileSync(path.join(dir, f), d); }
}
// AI 를 부르기 전 — 파일마다 지문을 뜨고 그 목록만 사본으로. 돌려주는 지문표가 되돌리기의 기준이다(runFix 가 이것만 부른다)
function backupWork(workDir, backupDir) {
  const before = fileMap(workDir);
  copyListed(workDir, backupDir, [...before.keys()]);
  return before;
}
// 앞뒤 견주기 — [{ file, change: 바뀜 | 새로 생김 | 지워짐 }]
function diffFiles(a, b) {
  const out = [];
  for (const [f, h] of b) if (!a.has(f)) out.push({ file: f, change: '새로 생김' }); else if (a.get(f) !== h) out.push({ file: f, change: '바뀜' });
  for (const f of a.keys()) if (!b.has(f)) out.push({ file: f, change: '지워짐' });
  return out.sort((x, y) => (x.file < y.file ? -1 : 1));
}
// 경로 갈래 — 금지가 먼저(허용 안에 금지가 겹쳐도 금지) · 허용 · 그 밖
const under = (f, p) => { const q = p.replace(/\\/g, '/'); return q.endsWith('/') ? f.startsWith(q) : f === q || f.startsWith(q + '/'); };
function classOf(file, allow, deny) {
  if ((deny || []).some(p => under(file, p))) return 'deny';
  if ((allow || []).some(p => under(file, p))) return 'allow';
  return 'outside';
}
// 범위 검사(실행기가 부른다) — 바뀐 파일이 전부 허용 경로 안이면 null, 아니면 까닭
function scopeProblem(files, allow, deny) {
  const bad = files.map(f => Object.assign({ class: classOf(f.file, allow, deny) }, f)).filter(f => f.class !== 'allow');
  return bad.length ? `허용 경로(${allow.join(' · ')}) 밖을 고침 — ${bad.map(f => `${f.file}(${f.class === 'deny' ? '금지' : '그 밖'} · ${f.change})`).join(' · ')}` : null;
}

// 되돌리기 — 사본에 없는 파일은 지우고, 사본과 다른 파일은 사본 바이트로. 그 뒤 파일마다 sha256 을 앞과 다시 견줌
function restoreDir(workDir, backupDir, before) {
  const now = fileMap(workDir);
  for (const f of now.keys()) if (!before.has(f)) fs.unlinkSync(path.join(workDir, f));
  for (const [f, h] of before) if (now.get(f) !== h) { fs.mkdirSync(path.dirname(path.join(workDir, f)), { recursive: true }); fs.copyFileSync(path.join(backupDir, f), path.join(workDir, f)); }
  // AI 가 만든 빈 폴더 — 앞에 없던 것만, 깊은 것부터(비어 있지 않으면 그대로). git 작업 폴더면 지운 새 파일의 부모 폴더만(빌드 폴더 · .git 을 안 걷는다)
  const dirsBefore = new Set([...before.keys()].flatMap(f => f.split('/').slice(0, -1).map((_, i, a) => a.slice(0, i + 1).join('/'))));
  const walkDirs = rel => fs.readdirSync(path.join(workDir, rel), { withFileTypes: true }).filter(e => e.isDirectory() && e.name !== '.git').flatMap(e => { const r = rel ? rel + '/' + e.name : e.name; return [...walkDirs(r), r]; });
  const parentsOf = fs_ => [...new Set(fs_.flatMap(f => f.split('/').slice(0, -1).map((_, i, a) => a.slice(0, i + 1).join('/'))))].sort((x, y) => y.split('/').length - x.split('/').length);
  const gone = [...now.keys()].filter(f => !before.has(f));
  const dirs = fs.existsSync(path.join(workDir, '.git')) ? parentsOf(gone) : walkDirs('');
  for (const d of dirs) if (!dirsBefore.has(d)) { try { fs.rmdirSync(path.join(workDir, d)); } catch { /* 비어 있지 않음 · 없음 */ } }
  const left = diffFiles(before, fileMap(workDir));
  return { ok: left.length === 0, left };
}

// 고친 내용 — 앞 사본 → 작업 폴더의 차이를 파일마다(머리 줄은 판마다 다른 절대 경로라 상대 경로로 바꿔 적는다). 줄 끝만 바뀐 것도 보이게 줄 끝 바꾸기를 끈다
function patchOf(beforeDir, workDir, files) {
  const NONE = '/dev/null';   // git 이 윈도에서도 「없는 파일」로 읽는 이름
  return files.map(({ file, change }) => {
    const a = path.join(beforeDir, file), b = path.join(workDir, file);
    const r = spawnSync('git', ['-c', 'core.autocrlf=false', '-c', 'core.safecrlf=false', 'diff', '--no-index', '--no-color', '--no-ext-diff', '-U2', '--',
      fs.existsSync(a) ? a : NONE, fs.existsSync(b) ? b : NONE], { encoding: 'utf8', windowsHide: true, maxBuffer: 64 << 20 });
    const text = String(r.stdout || ''), at = text.search(/^@@ /m);
    const body = at >= 0 ? text.slice(at).replace(/\r$/gm, '').trimEnd() : r.status === 1 ? '(글자로 못 보여 주는 파일)' : `(차이를 못 냄 — git 끝 코드 ${r.status}${r.error ? ' · ' + r.error.message : ''})`;
    return `--- ${file} (${change})\n${body}`;
  }).join('\n');
}

// 앞서 버린 시도 — 지시문에 싣는 절. 없으면 빈 배열(지시문이 전과 같다). 고친 내용은 같은 후보의 것만 싣고(다른 함수의 것은 한 줄) maxChars 에서 자른다
//   tried = [{ n(바퀴), function, file, label, why, gain(쌍 차 가운데 값 % · 없으면 null), patch(고친 내용 글자 · 없으면 null) }]
function triedLines({ candidate, tried = [], changeMethod = false, maxChars }) {
  if (!tried.length) return [];
  const one = s => String(s).replace(/\s+/g, ' ').slice(0, 200);
  const L = ['앞서 해 본 것 — 공정이 재 보고 버린 고침이다(작업 폴더에는 남아 있지 않다). 같은 방향의 변형을 다시 내지 않는다.'];
  for (const t of tried) {
    L.push(`- 바퀴 ${t.n} · ${t.function} — ${t.label}${Number.isFinite(t.gain) ? ` · 나아진 폭 ${t.gain.toFixed(2)}%` : ''}${t.why ? ` — ${one(t.why)}` : ''}`);
    if (!t.patch || t.function !== candidate.function || t.file !== candidate.file) continue;
    L.push('```diff', t.patch.length > maxChars ? `${t.patch.slice(0, maxChars)}\n(뒤 ${t.patch.length - maxChars}자 줄임)` : t.patch, '```');
  }
  if (changeMethod) L.push('버려진 고침이 이어져 방법을 바꾼다 — 위에서 쓴 것과 다른 종류의 방법으로 고친다(예: 한 번의 값을 깎았다면 부르는 횟수 · 다시 쓰기 · 자료가 놓인 자리).');
  return [...L, ''];
}

// 지시문 — 후보 표 + 앞서 버린 시도(있을 때만) + 규칙 넷 + 연결부 fixRules(플랜 7절 조각 10)
function promptOf({ candidate, candidates = [], workDir, adapter, tried = [], changeMethod = false, maxChars = config().fix.triedPatchChars }) {
  const pct = x => (Number.isFinite(x) ? (100 * x).toFixed(1) + '%' : '-');
  const row = c => `| ${c.rank} | ${c.function} | ${pct(c.share)} | ${pct(c.self_share)} | ${c.file || '?'}:${c.line == null ? '?' : c.line} | ${c.caller || '?'} @ ${c.caller_file || '?'}:${c.caller_line == null ? '?' : c.caller_line} |`;
  return [
    '성능 공정의 수정 단계다. 아래 후보 하나만 고친다. 빌드 · 측정 · 판정은 공정이 한다 — 공정은 네 말을 믿지 않고 바이트와 측정으로 본다.',
    '',
    `작업 폴더: ${workDir}`,
    '이 폴더 안의 파일만 고친다. 빌드 산출물 · 메모 파일을 이 폴더에 남기지 않는다.',
    '',
    '후보 표(표본 판 — 몫의 분모는 게임 스레드가 일한 표본)',
    '| 순위 | 함수 | 몫 | 자기 몫 | 파일:줄 | 부른 쪽 |',
    '|---|---|---|---|---|---|',
    ...candidates.slice(0, 10).map(row),
    '',
    `고칠 후보: ${candidate.rank}. ${candidate.function} — ${candidate.file || '?'}:${candidate.line == null ? '?' : candidate.line}${candidate.line_verified === false ? ' (소스 줄 미검증 — 함수 단위로 찾을 것)' : ''}`,
    '',
    ...triedLines({ candidate, tried, changeMethod, maxChars }),
    '규칙',
    '1. 클라에 나가는 내용과 순서를 바꾸지 않는다 — 고친 뒤 출력이 바이트까지 같아야 한다.',
    '2. 이 후보 하나만 고치고 구조를 키우지 않는다.',
    `3. 금지 경로를 건드리지 않는다 — 금지: ${(adapter.deny || []).join(' · ') || '(없음)'} · 허용: ${(adapter.allow || []).join(' · ')}`,
    '4. 커밋 · push 하지 않는다.',
    '',
    '서버별 지침',
    ...(adapter.fixRules || []).map(r => `- ${r}`),
    '',
  ].join('\n');
}

// 명령 하나 — 표준 입력으로 글을 넘기고 끝 코드 · 말한 것을 받는다. 시간 한도를 넘으면 끊고 끝 코드 null
function exec(argv, { cwd, input, timeoutMs }) {
  return new Promise(res => {
    const t0 = Date.now();
    let p;
    try { p = spawn(argv[0], argv.slice(1), { cwd, shell: false, windowsHide: true, stdio: [input === undefined ? 'ignore' : 'pipe', 'pipe', 'pipe'] }); }
    catch (e) { res({ code: -1, said: '', err: '실행 못 함: ' + e.message, ms: 0 }); return; }
    let said = '', err = '', timedOut = false;
    p.stdout.setEncoding('utf8'); p.stderr.setEncoding('utf8');
    p.stdout.on('data', d => { said = (said + d).slice(-262144); });
    p.stderr.on('data', d => { err = (err + d).slice(-65536); });
    const timer = timeoutMs ? setTimeout(() => { timedOut = true; try { p.kill(); } catch { /* 끝남 */ } }, timeoutMs) : null;
    p.on('error', e => { if (timer) clearTimeout(timer); res({ code: -1, said, err: err + '실행 못 함: ' + e.message, ms: Date.now() - t0 }); });
    p.on('close', code => { if (timer) clearTimeout(timer); res({ code: timedOut ? null : code, said, err, timedOut, ms: Date.now() - t0 }); });
    if (input !== undefined) { p.stdin.on('error', () => {}); p.stdin.end(input); }
  });
}

// 한 번 고치기 — 돌려주는 것 = { kind, label, why, files, patch: { file, chars }, probe, audit, ai, prompt, before: { dir, files } }
//   kind: changed · noChange · failed · noGuard · answerVisible · audit · wrongModel · restoreFailed(실패 갈래는 되돌린 뒤에 낸다)
async function runFix({ root, adapter, workDir, candidate, candidates, recordDir, tried = [], changeMethod = false, log = () => {} }) {
  const cfg = config().fix;
  const out = { kind: null, label: null, why: null, work_dir: workDir, candidate: candidate && { rank: candidate.rank, function: candidate.function, file: candidate.file, line: candidate.line },
    files: [], patch: null, probe: null, audit: null, ai: null, prompt: null, before: null, restored: null };
  const end = (kind, why) => Object.assign(out, { kind, label: LABEL[kind], why: why || null });
  // 답안이 보이면 안 부른다 — 가짜 수정기의 답안(fixes/) 같은 것. 연결부가 사본을 뜰 때 빼야 하는데 빠지지 않은 것
  const seen = (cfg.hiddenDirs || []).filter(d => fs.existsSync(path.join(workDir, d)));
  if (seen.length) return end('answerVisible', `작업 폴더에 ${seen.join(' · ')} 이 있음 — AI 가 답을 본다(연결부가 사본을 뜰 때 빼야 함)`);
  if (!fs.existsSync(workDir)) return end('noGuard', `작업 폴더가 없음: ${workDir}`);

  const pdir = pipelineDir();   // 도구 자리 — 잴 리포(root)에는 컨텐츠 공정이 없을 수 있다
  let guard, def;
  try { guard = require(path.join(pdir, 'guard.js')); def = JSON.parse(fs.readFileSync(path.join(pdir, 'pipeline.json'), 'utf8')); }
  catch (e) { return end('noGuard', `컨텐츠 공정의 guard.js · pipeline.json 을 못 읽음(${pdir}) — ${e.message.split('\n')[0]}`); }
  let w;
  try { w = guard.wrap(def, root); } catch (e) { return end('noGuard', e.message); }
  // 차단 시험 — 같은 샌드박스에서 리포 밖 · 안(build-vs)에 써 본다. 안 걸리면 AI 를 안 부른다
  fs.mkdirSync(path.join(root, 'build-vs'), { recursive: true });
  const pr = await exec(w.probeArgv, { cwd: root, timeoutMs: 60000 });
  const probeWhy = guard.probeProblem(pr, w);
  out.probe = { code: pr.code, said: String(pr.said || '').trim().split(/\r?\n/).pop() || '', problem: probeWhy };
  log(`차단 시험 — ${probeWhy || '밖 거절 · 안 됨'}`);
  if (probeWhy) return end('noGuard', `${probeWhy} — AI 를 안 불렀다`);

  // 앞 — 작업 폴더 사본과 파일마다 지문, 폴더 밖 감사의 앞 모습
  const backupDir = path.join(recordDir, 'before');
  fs.mkdirSync(recordDir, { recursive: true });
  const before = backupWork(workDir, backupDir);
  out.before = { dir: backupDir, files: before.size };
  const prompt = promptOf({ candidate, candidates, workDir, adapter, tried, changeMethod });
  out.prompt = prompt;
  const snapA = await guard.snapshot(root, def.audit);
  log(`AI 에 보냄 — ${prompt.length}자 · 후보 ${candidate.rank}. ${candidate.function}`);
  const ai = await exec(w.argv, { cwd: workDir, input: prompt, timeoutMs: cfg.timeoutSec * 1000 });
  const snapB = await guard.snapshot(root, def.audit);
  const v = guard.compare(snapA, snapB);
  out.audit = { line: guard.auditLine(v), problem: guard.auditProblem(v), seen: v.seen, changed: v.changed, unread: v.unread };
  out.ai = { argv: w.argv, code: ai.code, timed_out: !!ai.timedOut, ms: ai.ms, said_tail: String(ai.said || '').slice(-4000), err_tail: String(ai.err || '').slice(-2000) };
  const model = guard.readModel(def, ai.said);   // 어느 모델로 돌았나 — 컨텐츠 공정과 같은 함수
  out.ai.model = Object.assign(model, { line: guard.modelLine(model) });
  log(out.audit.line);
  log(model.line);
  const files = diffFiles(before, fileMap(workDir)).map(f => Object.assign(f, { class: classOf(f.file, adapter.allow, adapter.deny) }));
  out.files = files;
  if (files.length) {   // 되돌리기 전에 — 뒤에는 작업 폴더에 안 남는다
    const text = patchOf(backupDir, workDir, files);
    out.patch = { file: path.join(recordDir, 'patch.diff'), chars: text.length };
    fs.writeFileSync(out.patch.file, text + '\n');
  }

  const back = (kind, why) => {
    const r = restoreDir(workDir, backupDir, before);
    out.restored = r;
    return r.ok ? end(kind, why) : end('restoreFailed', `${why} — 되돌렸는데 앞과 다른 파일이 남음: ${r.left.map(x => x.file).join(' · ')}`);
  };
  if (ai.code !== 0) return back('failed', ai.timedOut ? `AI 가 ${cfg.timeoutSec}초 안에 안 끝남` : `AI 끝 코드 ${ai.code}`);
  if (out.audit.problem) return back('audit', out.audit.problem);
  const wrongModel = guard.modelProblem(model);
  if (wrongModel) return back('wrongModel', wrongModel);
  if (!files.length) return end('noChange', '작업 폴더의 바이트가 앞과 같음');
  return end('changed', null);
}

// 수정기 한 번 + 범위 검사 — perf.js fix 와 한 바퀴(lib/round.js 6·7단계)가 같이 쓴다. 잠금은 부르는 쪽이 쥔다
//   범위 검사는 수정기가 아니라 실행기 몫이라(플랜 2.1 — 자기 수정을 채점하지 않는다) runFix 밖에서 본다. 걸리면 AI 앞 바이트로 되돌리고 막힘
//   돌려주는 것 = { code, file(<판 묶음>/fix-<n>.json), result, why }
async function fixCore({ root, a, runRoot, findFile, rank, workDir, tried = [], changeMethod = false, log = () => {}, warn = log }) {
  let fr;
  try { fr = JSON.parse(fs.readFileSync(path.resolve(findFile), 'utf8')); } catch (e) { warn(`원인 찾기 결과를 못 읽음 — ${e.message}`); return { code: 2, why: e.message }; }
  const cands = Array.isArray(fr.candidates) ? fr.candidates : [];
  const cand = rank !== undefined && rank !== null ? cands.find(c => c.rank === Number(rank)) : fr.pick;
  if (!cand) { const why = `고칠 후보가 없음 — ${rank !== undefined && rank !== null ? `순위 ${rank} 없음` : `원인 찾기 판정 ${fr.label || fr.kind}`}`; warn(why); return { code: 2, why }; }
  if (!fs.existsSync(workDir)) { const why = `작업 폴더가 없음: ${workDir} — build 로 먼저 뜨거나 --work 로 줄 것`; warn(why); return { code: 2, why }; }
  let k = 1;
  while (fs.existsSync(path.join(runRoot, `fix-${k}.json`))) k++;
  const file = path.join(runRoot, `fix-${k}.json`);
  log(`수정기 — ${a.name} · 후보 ${cand.rank}. ${cand.function} · 작업 폴더 ${workDir}`);
  const r = await runFix({ root, adapter: a, workDir, candidate: cand, candidates: cands, recordDir: path.join(runRoot, `fix-${k}`), tried, changeMethod, log });
  let scope = null;
  if (r.kind === 'changed') {
    const why = scopeProblem(r.files, a.allow, a.deny);
    scope = { ok: !why, problem: why };
    if (why) {
      const back = restoreDir(workDir, r.before.dir, fileMap(r.before.dir));
      r.restored = back;
      Object.assign(r, back.ok ? { kind: 'outOfScope', label: LABEL.outOfScope, why }
        : { kind: 'restoreFailed', label: LABEL.restoreFailed, why: `${why} — 되돌렸는데 앞과 다른 파일이 남음: ${back.left.map(x => x.file).join(' · ')}` });
    }
  }
  r.scope = scope;
  fs.writeFileSync(file, JSON.stringify(Object.assign({ at: new Date().toISOString(), adapter: a.name, find: path.resolve(findFile) }, r), null, 2) + '\n');
  for (const f of r.files) log(`  ${f.change} ${f.file} — ${f.class === 'allow' ? '허용' : f.class === 'deny' ? '금지' : '그 밖'}`);
  if (r.restored) log(`되돌림 — ${r.restored.ok ? 'AI 앞 바이트와 같음' : '앞과 다른 파일이 남음'}`);
  log(`수정기: ${r.label}${r.why ? ' — ' + r.why : ''}`);
  log(`결과 파일: ${file}`);
  return { code: exitOfFix(r.kind), file, result: r };
}

module.exports = { runFix, fixCore, promptOf, patchOf, scopeProblem, restoreDir, fileMap, copyListed, backupWork, diffFiles, classOf, exitOfFix, LABEL };
