'use strict';
// 장시간 판 · 확정(플랜 4.6 · 7절 조각 13) — 잠정 채택을 확정하는 관문. 서버를 모른다 — 판은 측정기 → 연결부, 메모리 표본은 연결부 longrun.memory
//   판정(순수 함수 judgeLong): 구간 끝 메모리 m1 … mK(K = longrun.segments)에서 구간마다의 증가량 g, 그 가운데 뒤쪽 셋(K=6 이면 g4 · g5 · g6)
//     L = 뒤쪽 셋의 합 · s = 뒤쪽 셋의 최소 · 옛 것의 L · s 는 0 아래면 0 으로 친다(옛 것이 줄어든 판에 평평한 새 것이 헛되이 떨어지지 않게)
//     통과 = ⑴ L새 ≤ 배수 × L옛 + 끝 메모리 × totalSlackPct%                                   (총량)
//        그리고 ⑵ g6새 ≤ g4새 × halfRatio   또는   s새 ≤ 배수 × s옛 + 끝 메모리 × persistFloorPct%   (지속성 — 작게 꾸준히 새는 것)
//     배수 = totalFactor(⑴ ⑵ 같은 값 — 플랜 4.6 의 「2배」) · 끝 메모리 = 옛 판의 마지막 표본(새 것이 샌 만큼 자기 허용량이 커지지 않게)
//   확정(confirmCore): 옛 것 = 첫 잠정 채택의 옛 묶음(반복을 시작할 때) · 새 것 = 남은 마지막 잠정 채택의 새 묶음 — 장시간 판 하나씩
//     실패하면 마지막 채택부터 하나씩 빼고 새 것만 다시 돈다(옛 것은 같은 묶음이라 다시 안 돈다). 뺄 때 셋을 같은 판으로 —
//     작업 폴더(그 채택 때 보관한 앞 바이트) · 실행 묶음(그 채택 직전 것) · 채택 기록(「장시간 판에서 빠짐」). 되돌린 뒤 작업 폴더 지문이 남은 마지막 채택의 지문과 다르면 멈춤
//     두 번 빼도 안 가려지면 묶음 전체를 미결로 올리고 작업 폴더를 반복 시작 때로(수정안은 adopted/ 에 미결로 남는다)
//   커밋은 확정 때만 — --commit-on-adopt 이고 작업 폴더가 git 저장소의 뿌리일 때, 확정한 채택이 바꾼 파일만 · 트레일러 없이
const fs = require('fs');
const path = require('path');
const { spawnSync } = require('child_process');
const { EXIT, config } = require('./paths');
const { measureOne, readBundle } = require('./measure');
const { nextSeq } = require('./compare');
const { dirHash } = require('./srchash');
const { restoreDir, fileMap } = require('./fix');

const LABEL = {
  pass: '통과', total: '총량에서 빠짐(⑴)', persist: '지속성에서 빠짐(⑵)', newFailed: '새 것이 못 버팀', unreadable: '못 읽음',
};
const CONFIRM_LABEL = {
  confirmed: '확정', allRemoved: '모두 빠짐', undecided: '미결 — 두 번 빼도 안 가려짐', none: '잠정 채택 없음',
  stopped: '멈춤', unreadable: '못 읽음', cannotStart: '시작 못 함',
};
function exitOfConfirm(kind) {
  switch (kind) {
    case 'confirmed': case 'allRemoved': case 'undecided': case 'none': return EXIT.ok;
    case 'unreadable': return EXIT.unreadable;
    case 'cannotStart': return EXIT.cannotStart;
    case 'stopped': return EXIT.stopped;
    default: return EXIT.stopped;
  }
}

// 뒤쪽 셋 — 표본 끝 넷(m[K-4] … m[K-1])에서 증가량 셋 · 합 · 최소 · 끝 값
function tailOf(ms) {
  const n = ms.length;
  const g = [ms[n - 3] - ms[n - 4], ms[n - 2] - ms[n - 3], ms[n - 1] - ms[n - 2]];
  return { g, L: g[0] + g[1] + g[2], s: Math.min(...g), end: ms[n - 1] };
}
// 4.6 판정 — old · neu = 구간 끝 메모리(바이트) 배열. 돌려주는 것 = { kind: pass | total | persist | unreadable, pass, label, why, old, new, total, persist }
function judgeLong({ old, neu, cfg = config().longrun }) {
  const K = cfg.segments;
  const bad = [];
  if (!(Number.isInteger(K) && K >= 4)) bad.push(`구간 수 ${K} — 뒤쪽 셋을 보려면 4 이상이어야 함`);
  for (const [name, xs] of [['옛', old], ['새', neu]]) {
    if (!Array.isArray(xs) || xs.length !== K) bad.push(`${name} 표본 ${Array.isArray(xs) ? xs.length : 0}개 — ${K}개여야 함`);
    else if (xs.some(x => !Number.isFinite(x))) bad.push(`${name} 표본에 수가 아닌 값`);
  }
  if (bad.length) return { kind: 'unreadable', pass: false, label: LABEL.unreadable, why: bad.join(' · ') };
  const o = tailOf(old), n = tailOf(neu);
  const Lo = Math.max(0, o.L), so = Math.max(0, o.s), end = o.end;
  const total = { lhs: n.L, rhs: cfg.totalFactor * Lo + end * cfg.totalSlackPct / 100 };
  total.ok = total.lhs <= total.rhs;
  const half = n.g[2] <= n.g[0] * cfg.halfRatio;
  const persist = { half, lhs: n.s, rhs: cfg.totalFactor * so + end * cfg.persistFloorPct / 100 };
  persist.ok = half || persist.lhs <= persist.rhs;
  const kind = !total.ok ? 'total' : !persist.ok ? 'persist' : 'pass';
  const kb = x => `${(x / 1024).toFixed(1)}KB`;
  const why = kind === 'total' ? `뒤쪽 증가 합 ${kb(n.L)} > ${cfg.totalFactor} × 옛 ${kb(Lo)} + 끝 메모리 ${kb(end)}의 ${cfg.totalSlackPct}% = ${kb(total.rhs)}`
    : kind === 'persist' ? `끝까지 남은 증가 ${kb(n.s)}(뒤쪽 셋 최소) > ${cfg.totalFactor} × 옛 ${kb(so)} + 끝 메모리의 ${cfg.persistFloorPct}% = ${kb(persist.rhs)} · 줄어드는 꼴도 아님(g 끝 ${kb(n.g[2])} > g 처음 ${kb(n.g[0])} × ${cfg.halfRatio})`
    : `뒤쪽 증가 합 ${kb(n.L)} ≤ ${kb(total.rhs)} · ${n.g.every(x => x <= 0) ? '뒤쪽에서 늘지 않음' : half ? '줄어드는 꼴' : `남은 증가 ${kb(n.s)} ≤ ${kb(persist.rhs)}`}`;
  return { kind, pass: kind === 'pass', label: LABEL[kind], why, old: Object.assign({ L_floor: Lo, s_floor: so }, o), new: n, total, persist };
}

// 장시간 판 하나 — 연결부의 longrun 장면을 판 인자 long 으로 띄운다(연결부가 길이를 바꾼다). 시간 한도 = 길이(분) × 60 × timeoutFactor + timeoutPadSec
//   돌려주는 것 = { ok, outcome, why, runDir, samples(바이트 배열), raw(연결부가 준 표본) }
async function longRun({ a, bundle, role, runRoot, root, gate = null, timeoutMs = null, log = () => {} }) {
  const lr = a.longrun, m = config().measure;
  const limit = Number.isFinite(timeoutMs) && timeoutMs > 0 ? timeoutMs : (lr.length * 60 * m.timeoutFactor + m.timeoutPadSec) * 1000;
  const seq = nextSeq(runRoot);
  log(`장시간 판 ${role === 'old' ? '옛' : '새'} — 묶음 ${bundle.hash.slice(0, 12)} · 장면 ${lr.scene} · 길이 ${lr.length}분(명목)`);
  const r = await measureOne({ adapter: a, bundle, scene: lr.scene, runRoot, root, perRun: { seq, role, long: true }, timeoutMs: limit, gate, log });
  if (r.outcome !== 'ok') return { ok: false, outcome: r.outcome, why: r.why, runDir: r.runDir };
  let rep;
  try { rep = await a.report(r.runDir); } catch (e) { rep = { unreadable: e.message }; }
  let raw;
  try { raw = lr.memory(rep); } catch (e) { return { ok: false, outcome: 'unreadable', why: `메모리 표본을 못 읽음 — ${e.message}`, runDir: r.runDir }; }
  const samples = Array.isArray(raw) ? raw.map(x => (typeof x === 'number' ? x : x && Number(x.bytes))) : [];
  return { ok: true, outcome: 'ok', why: null, runDir: r.runDir, samples, raw: Array.isArray(raw) ? raw : null };
}

// 커밋 — 작업 폴더가 git 저장소의 뿌리일 때만(밖의 저장소에 섞여 들어가지 않게), 준 파일만 · 메시지 그대로(트레일러를 붙이지 않는다)
function commitFiles(workDir, files, message) {
  const git = args => spawnSync('git', ['-C', workDir, ...args], { encoding: 'utf8', windowsHide: true });
  const top = git(['rev-parse', '--show-toplevel']);
  const norm = p => path.resolve(p).toLowerCase();
  if (top.status !== 0) return { done: false, why: '작업 폴더가 git 저장소가 아님' };
  if (norm(top.stdout.trim()) !== norm(workDir)) return { done: false, why: `작업 폴더가 저장소 뿌리가 아님(뿌리 ${top.stdout.trim()}) — 밖의 저장소에 커밋하지 않는다` };
  if (!files.length) return { done: false, why: '확정한 채택이 바꾼 파일이 없음' };
  const add = git(['add', '-A', '--', ...files]);
  if (add.status !== 0) return { done: false, why: `git add 실패 — ${(add.stderr || add.stdout).trim().slice(0, 300)}` };
  const c = git(['commit', '-m', message, '--', ...files]);
  if (c.status !== 0) return { done: false, why: `git commit 실패 — ${(c.stderr || c.stdout).trim().slice(0, 300)}` };
  return { done: true, hash: git(['rev-parse', 'HEAD']).stdout.trim(), files };
}

const readJson = f => { try { return JSON.parse(fs.readFileSync(f, 'utf8')); } catch { return null; } };
const writeJson = (f, o) => { fs.mkdirSync(path.dirname(f), { recursive: true }); fs.writeFileSync(f, JSON.stringify(o, null, 2) + '\n'); };
const nextFile = (dir, prefix, ext) => { let k = 1; while (fs.existsSync(path.join(dir, `${prefix}${k}${ext}`))) k++; return k; };

// 판 묶음의 잠정 채택 — adopted/<n>.json 가운데 status provisional, 번호 순
function provisionalOf(runRoot) {
  const dir = path.join(runRoot, 'adopted');
  if (!fs.existsSync(dir)) return [];
  return fs.readdirSync(dir).filter(f => /^\d+\.json$/.test(f)).map(f => Object.assign({ file: path.join(dir, f) }, readJson(path.join(dir, f))))
    .filter(x => x.status === 'provisional').sort((p, q) => p.n - q.n);
}

function toMd(rec) {
  const L = [`# 장시간 판 · 확정 — ${rec.adapter} · 판 묶음 ${rec.run_root}`, ''];
  const f = rec.final || {};
  L.push(`- 끝: **${f.label || '(도는 중)'}**${f.why ? ` — ${f.why}` : ''}`);
  L.push(`- 잠정 채택 ${(rec.batch || []).join(' · ') || '-'} → 확정 ${(rec.confirmed || []).join(' · ') || '-'} · 빠짐 ${(rec.removed || []).join(' · ') || '-'} · 미결 ${(rec.undecided || []).join(' · ') || '-'}`);
  if (rec.old_run) L.push(`- 옛 판(묶음 ${rec.old_run.bundle.slice(0, 12)}): 표본 ${(rec.old_run.samples || []).join(' · ')}`);
  for (const t of rec.attempts || []) L.push(`- 판 ${t.k}: 채택 ${t.batch.join(' · ')} · 새 묶음 ${t.bundle.slice(0, 12)} → ${t.verdict.label} — ${t.verdict.why || ''}`);
  if (rec.bundle) L.push(`- 뒤 실행 묶음 ${rec.bundle.hash.slice(0, 12)} · 소스 ${rec.bundle.source || '-'} · 작업 폴더 지문 ${rec.work_hash || '-'}`);
  if (rec.commit) L.push(`- 커밋: ${rec.commit.done ? `함 ${rec.commit.hash}` : `안 함 — ${rec.commit.why}`}`);
  L.push('');
  return L.join('\n');
}

// 확정 — perf.js confirm 과 반복(loop) 끝이 같이 쓴다. opt: commit-on-adopt · work(채택 기록에 작업 폴더가 없을 때만)
async function confirmCore({ opt = {}, root, runRoot, a, gate = null, timeoutMs = null, log = () => {} }) {
  const hidden = (config().fix || {}).hiddenDirs || [];
  const k = nextFile(runRoot, 'confirm-', '');
  const dir = path.join(runRoot, `confirm-${k}`);
  const rec = { at: new Date().toISOString(), adapter: a.name, run_root: runRoot, batch: [], attempts: [], confirmed: [], removed: [], undecided: [], final: null };
  const file = path.join(dir, 'confirm.json');
  const save = () => { writeJson(file, rec); fs.writeFileSync(path.join(dir, 'confirm.md'), toMd(rec)); };
  const finish = (kind, why, extra = {}) => {
    rec.final = Object.assign({ kind, label: CONFIRM_LABEL[kind], why: why || null, exit: exitOfConfirm(kind) }, extra);
    rec.ended = new Date().toISOString();
    save();
    log(`확정: ${rec.final.label}${why ? ' — ' + why : ''}`);
    return { code: rec.final.exit, file, final: rec.final, rec };
  };
  const mark = (x, status, label, extra = {}) => {
    const cur = readJson(x.file) || {};
    Object.assign(cur, { status, label, confirm: Object.assign({ file, at: new Date().toISOString() }, extra.confirm || {}) }, extra.more || {});
    writeJson(x.file, cur);
  };

  const prov = provisionalOf(runRoot);
  rec.batch = prov.map(x => x.n);
  save();
  if (!prov.length) return finish('none', `${path.join(runRoot, 'adopted')} 에 잠정 채택이 없음`);
  const dirs = [...new Set(prov.map(x => x.work_dir || (typeof opt.work === 'string' ? path.resolve(opt.work) : null)))];
  if (dirs.length !== 1 || !dirs[0]) return finish('cannotStart', `잠정 채택의 작업 폴더가 하나가 아님 — ${dirs.map(d => d || '(기록 없음 — --work 로 준다)').join(' · ')}`);
  const workDir = dirs[0];
  const last0 = prov[prov.length - 1];
  const now0 = dirHash(workDir, { skip: hidden });
  if (!now0.ok) return finish('unreadable', `작업 폴더 지문을 못 읽음 — ${now0.why}`);
  if (now0.hash !== last0.source_after) return finish('stopped', `작업 폴더 지문 ${now0.hash} ≠ 마지막 잠정 채택(${last0.n})의 지문 ${last0.source_after} — 채택 뒤에 작업 폴더가 바뀜`, { cause: 'workMismatch' });
  const bundleOf = b => { const r = b && b.dir ? readBundle(b.dir) : { ok: false, why: '묶음 기록 없음' }; return r.ok && !r.changed.length ? r.bundle : null; };
  const oldB = bundleOf(prov[0].bundles && prov[0].bundles.old);
  if (!oldB) return finish('cannotStart', `옛 묶음을 못 읽음 — ${prov[0].bundles && prov[0].bundles.old && prov[0].bundles.old.dir}`);
  const miss = await a.ready(oldB);
  if (miss.length) return finish('cannotStart', '옛 묶음 준비 안 됨 — ' + miss.join(' · '));

  // 판 결과 → 확정의 갈래. 옛 것이 못 버팀 · 판을 못 얻음 · 오염 2연속은 멈춤(4.5 · 8.2), 새 것의 죽음 · 시간 초과 · 필수 조건 어김은 그 채택 탓(뺄 대상)
  const stopOf = (role, r) => {
    const who = role === 'old' ? '옛' : '새';
    switch (r.outcome) {
      case 'died': case 'timeout': case 'requiredFail': return role === 'new' ? null : ['stopped', `옛 것이 못 버팀 — 장시간 판 ${r.outcome}: ${r.why}`, 'oldFailed'];
      case 'unreadable': return ['unreadable', `장시간 판 ${who} — ${r.why}`, 'unreadable'];
      case 'notReady': case 'cannotLaunch': return ['cannotStart', `장시간 판 ${who} — 띄우기 전에 멈춤(${r.outcome}): ${r.why}`, r.outcome];
      case 'contaminated': return ['stopped', `장시간 판 ${who} — 오염 2연속: ${r.why}`, 'contaminated'];
      default: return ['stopped', `장시간 판을 못 얻음(${who} · ${r.outcome}) — ${r.why}`, r.outcome];
    }
  };
  // 오염(관문 어김)은 같은 판을 한 번 더 — 두 번 연속이면 멈춤(8.2). 다시 잰 판도 기록에 남긴다
  const runLong = async (bundle, role) => {
    const r1 = await longRun({ a, bundle, role, runRoot, root, gate, timeoutMs, log });
    if (r1.outcome !== 'contaminated') return r1;
    log(`장시간 판 ${role === 'old' ? '옛' : '새'} 오염 — ${r1.why} · 한 번 더`);
    const r2 = await longRun({ a, bundle, role, runRoot, root, gate, timeoutMs, log });
    return Object.assign(r2, { retried: { run_dir: r1.runDir, why: r1.why } });
  };
  const or = await runLong(oldB, 'old');
  rec.old_run = { bundle: oldB.hash, run_dir: or.runDir, outcome: or.outcome, why: or.why || null, retried: or.retried || null, samples: or.samples || null, raw: or.raw || null };
  save();
  if (!or.ok) { const s = stopOf('old', or); return finish(s[0], s[1], { cause: s[2] }); }

  const remaining = prov.slice(), removed = [];
  let verdict = null;
  for (let t = 1; ; t++) {
    const last = remaining[remaining.length - 1];
    const newB = bundleOf(last.bundles && last.bundles.new);
    if (!newB) return finish('cannotStart', `새 묶음을 못 읽음 — 채택 ${last.n}`);
    const nr = await runLong(newB, 'new');
    if (!nr.ok) {
      const s = stopOf('new', nr);
      if (s) return finish(s[0], s[1], { cause: s[2] });
      verdict = { kind: 'newFailed', pass: false, label: LABEL.newFailed, why: `장시간 판 ${nr.outcome}: ${nr.why}` };
    } else verdict = judgeLong({ old: or.samples, neu: nr.samples });
    rec.attempts.push({ k: t, batch: remaining.map(x => x.n), bundle: newB.hash, run_dir: nr.runDir, outcome: nr.outcome, retried: nr.retried || null, samples: nr.samples || null, verdict });
    save();
    log(`장시간 판 ${t}: 채택 ${remaining.map(x => x.n).join(' · ')} → ${verdict.label} — ${verdict.why}`);
    if (verdict.kind === 'unreadable') return finish('unreadable', verdict.why);
    if (verdict.pass) break;
    if (removed.length >= 2) {
      // 두 번 빼도 안 가려짐 — 묶음 전체 미결 · 작업 폴더를 반복 시작 때로
      const back = restoreDir(workDir, prov[0].before_dir, fileMap(prov[0].before_dir));
      const h = dirHash(workDir, { skip: hidden });
      for (const x of prov) mark(x, 'undecided', '미결 — 장시간 판에서 두 번 빼도 안 가려짐', { confirm: { verdict: rec.attempts.map(a2 => a2.verdict.kind) } });
      rec.undecided = prov.map(x => x.n);
      rec.work_hash = h.ok ? h.hash : null;
      rec.bundle = { hash: oldB.hash, source: oldB.source || null, dir: oldB.dir };
      if (!back.ok || !h.ok || h.hash !== prov[0].source_before) return finish('stopped', `반복 시작 때로 되돌렸는데 지문이 다름 — 지금 ${h.hash} · 시작 ${prov[0].source_before}`, { cause: 'restoreMismatch' });
      return finish('undecided', `${prov.map(x => x.n).join(' · ')} 를 미결로 · 작업 폴더 = 반복 시작 때(${prov[0].source_before})`);
    }
    // 마지막 채택을 뺀다 — 작업 폴더(앞 바이트) · 실행 묶음(그 직전) · 기록
    const x = remaining.pop();
    const back = restoreDir(workDir, x.before_dir, fileMap(x.before_dir));
    const h = dirHash(workDir, { skip: hidden });
    const want = remaining.length ? remaining[remaining.length - 1].source_after : x.source_before;
    mark(x, 'removed', '장시간 판에서 빠짐', { confirm: { verdict: verdict.kind, why: verdict.why } });
    removed.push(x);
    rec.removed.push(x.n);
    save();
    log(`채택 ${x.n} 뺌 — 작업 폴더 = 그 채택 앞 바이트(${h.ok ? h.hash : h.why})`);
    if (!back.ok || !h.ok || h.hash !== want) return finish('stopped', `채택 ${x.n} 을 뺐는데 작업 폴더 지문 ${h.hash} ≠ 남은 마지막 채택의 지문 ${want}`, { cause: 'restoreMismatch' });
    if (!remaining.length) {
      rec.work_hash = h.hash;
      rec.bundle = { hash: oldB.hash, source: oldB.source || null, dir: oldB.dir };
      return finish('allRemoved', `잠정 채택 ${prov.map(p => p.n).join(' · ')} 이 모두 빠짐 — 작업 폴더 = 반복 시작 때`);
    }
  }

  // 통과 — 남은 채택을 확정. 뒤 실행 묶음 = 남은 마지막 채택의 새 묶음(그 소스 지문 = 지금 작업 폴더)
  const lastB = remaining[remaining.length - 1].bundles.new;
  const h = dirHash(workDir, { skip: hidden });
  rec.work_hash = h.ok ? h.hash : null;
  rec.bundle = { hash: lastB.hash, source: lastB.source || null, dir: lastB.dir };
  if (lastB.source && rec.work_hash !== lastB.source) return finish('stopped', `확정할 묶음의 소스 지문 ${lastB.source} ≠ 작업 폴더 ${rec.work_hash}`, { cause: 'bundleMismatch' });
  let commit = { requested: !!opt['commit-on-adopt'], done: false, why: '커밋 인자 없음' };
  if (commit.requested) {
    const files = [...new Set(remaining.flatMap(x => (x.files || []).map(f => f.file)))];
    const fns = remaining.map(x => (x.candidate && x.candidate.function) || `채택 ${x.n}`).join(' · ');
    const msg = `성능 공정 확정 — ${fns}\n\n- 장시간 판 통과 · 잠정 채택 ${remaining.map(x => x.n).join(' · ')}\n- 판 묶음 ${runRoot}`;
    commit = Object.assign({ requested: true }, commitFiles(workDir, files, msg));
  }
  rec.commit = commit;
  for (const x of remaining) mark(x, 'confirmed', '확정', { confirm: { verdict: verdict.kind, why: verdict.why }, more: { commit } });
  rec.confirmed = remaining.map(x => x.n);
  return finish('confirmed', `${rec.confirmed.join(' · ')} 확정${removed.length ? ` · ${removed.map(x => x.n).join(' · ')} 빠짐` : ''} · 커밋 ${commit.done ? commit.hash.slice(0, 7) : `안 함(${commit.why})`}`);
}

module.exports = { LABEL, CONFIRM_LABEL, exitOfConfirm, tailOf, judgeLong, longRun, commitFiles, provisionalOf, confirmCore };
