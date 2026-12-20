'use strict';
// 한 바퀴(플랜 2.2 · 7절 조각 11) — 1 준비 확인 → 2 옛 묶음 굳히기 → 3·4 표본 판 · 원인 찾기 → 5 기대 범위 기록 → 6 수정기 → 7 범위 검사 → 8 빌드
//   → 9 결과 같음(판정에 쓸 장면마다) → 10 고친 장면 교대 비교 → 11 다른 장면 교대 비교 → 12 동시성 관문 → 13 잠정 채택 또는 되돌림 → 14 기록
//   순서를 쥔 것은 실행기(perf.js round → 여기)다. 숫자 해석은 판정기 · 서버 지식은 연결부 — 이 파일은 서버 · 지표 이름을 모른다
//   싼 검사를 앞에 둔다(범위 검사는 초 · 결과 같음은 장면마다 녹음 하나 · 비교는 판 여덟 이상) — 막히는 수정에 긴 판을 안 돌린다
//   잠정 채택 = 수정 앞 바이트 · 새 실행 묶음 · 기록을 <판 묶음>/adopted/ 에 남기고 작업 폴더의 고침은 그대로 둔다. 커밋하지 않는다
//     (--commit-on-adopt 는 장시간 판을 넘긴 확정 때만 듣는다 — 플랜 4.6 · 조각 13)
//   되돌림 = 수정기가 떠 둔 앞 사본으로 작업 폴더를 되돌리고 파일마다 sha256 을 다시 견준다(다르면 멈춤)
//   옛 묶음 굳히기 = 판정에 쓸 장면마다 녹음 둘을 <판 묶음>/captures/<묶음 지문>/<장면>/<차례>/ 에. 같은 지문으로 이미 있으면 다시 안 뜬다.
//     결과 같음에서 뜬 새 묶음의 녹음도 같은 자리에 두므로, 그 묶음이 채택돼 다음 바퀴의 옛 것이 되면 하나만 더 뜬다(플랜 5절)
const fs = require('fs');
const path = require('path');
const { EXIT, config } = require('./paths');
const { readBundle } = require('./measure');
const { dirHash } = require('./srchash');
const { judgeScene, loadCapture, exitOfSame } = require('./same');
const { compareCore, noiseKey } = require('./compare');
const { findCore, exitOfFind } = require('./find');
const { fixCore, restoreDir, fileMap } = require('./fix');
const { createRecord } = require('./record');
const { runGate } = require('./tsan');
const { headroom } = require('./limit');
const { compareLoad, unitOf } = require('./loadref');

const LABEL = {
  adopted: '잠정 채택', rejected: '기각', undecided: '미결', fixFailed: '이 후보 실패', noCandidate: '고칠 후보 없음',
  blocked: '막힘', cannotStart: '시작 못 함', unreadable: '못 읽음', stopped: '멈춤',
};
// 한 바퀴 끝 → 끝 코드. 채택 · 기각 · 미결 · 후보 실패 · 후보 없음은 0(공정이 다음으로 간다 — 8.2), 막힘 1(범위 밖 · 결과 다름 — 5절 「종료 1」),
//   시작 못 함 2 · 못 읽음 4 · 멈춤 5. 모르는 갈래는 0 으로 새지 않게 멈춤
function exitOfRound(kind) {
  switch (kind) {
    case 'adopted': case 'rejected': case 'undecided': case 'fixFailed': case 'noCandidate': return EXIT.ok;
    case 'blocked': return EXIT.blocked;
    case 'cannotStart': return EXIT.cannotStart;
    case 'unreadable': return EXIT.unreadable;
    case 'stopped': return EXIT.stopped;
    default: return EXIT.stopped;
  }
}
// 교대 비교의 끝 판정 → 한 바퀴 갈래(빨라짐은 동시성 관문까지 넘어야 채택 — 부르는 쪽이 본다)
function roundOfVerdict(kind) {
  switch (kind) {
    case 'faster': return 'adopted';
    case 'noDiff': case 'slower': case 'secondarySlower': case 'rejected': case 'newFailed': return 'rejected';
    case 'newNoisy': case 'cantBlame': return 'undecided';
    case 'insufficient': return 'cannotStart';
    case 'unreadable': return 'unreadable';
    default: return 'stopped';   // oldFailed · noRun · contam2 · stopped
  }
}
// 수정기 갈래 → 한 바퀴 갈래
function roundOfFix(kind) {
  switch (kind) {
    case 'changed': return null;   // 계속
    case 'noChange': case 'failed': return 'fixFailed';
    case 'outOfScope': return 'blocked';
    case 'noGuard': case 'answerVisible': return 'cannotStart';
    default: return 'stopped';     // audit · wrongModel · restoreFailed
  }
}
// 원인 찾기 끝 코드 → 한 바퀴 갈래
function roundOfFindCode(code) {
  switch (code) {
    case EXIT.ok: return null;
    case EXIT.cannotStart: return 'cannotStart';
    case EXIT.unreadable: return 'unreadable';
    default: return 'stopped';
  }
}

// ── 녹음 — 하나 뜰 때마다 그 시각 · 결과를 cap.json 에(같은 지문이면 다음 바퀴가 다시 쓴다)
const capDir = (runRoot, bundle, scene) => path.join(runRoot, 'captures', bundle.hash, scene);
async function captureInto(a, bundle, sc, dir) {
  const at = new Date().toISOString();
  let c;
  try { c = await a.capture(bundle, sc, dir); } catch (e) { c = { ok: false, why: `녹음 중 예외 — ${e.message}` }; }
  c = c || { ok: false, why: '연결부가 녹음 결과를 안 냄' };
  const meta = { at, ok: !!c.ok, why: c.why || (c.ok ? null : `끝 코드 ${c.exit}`), file: c.file || null, exe_sha256: c.exe_sha256 || null, exit: c.exit, not_seen: c.not_seen || [], checks: c.checks || null };
  fs.mkdirSync(dir, { recursive: true });
  fs.writeFileSync(path.join(dir, 'cap.json'), JSON.stringify(meta, null, 2) + '\n');
  return Object.assign({ dir }, meta);
}
// 이미 뜬 녹음 — 뜬 차례대로, 성공한 것만
function storedCaps(dir) {
  if (!fs.existsSync(dir)) return [];
  return fs.readdirSync(dir).filter(d => /^\d+$/.test(d)).sort((x, y) => Number(x) - Number(y)).map(d => {
    try { return Object.assign({ dir: path.join(dir, d) }, JSON.parse(fs.readFileSync(path.join(dir, d, 'cap.json'), 'utf8'))); } catch { return null; }
  }).filter(m => m && m.ok);
}
const nextSlot = dir => (fs.existsSync(dir) ? fs.readdirSync(dir).filter(d => /^\d+$/.test(d)).reduce((m, d) => Math.max(m, Number(d)), 0) : 0) + 1;
const nextFile = (dir, prefix, ext) => { let k = 1; while (fs.existsSync(path.join(dir, `${prefix}${k}${ext}`))) k++; return k; };
// 표본 판의 설정 — 사람이 준 --set 에서 ticks 만 표본 판 길이로 바꾼다(교대 비교의 짧은 판으로는 표본 도구가 못 붙는다)
const sampleSet = (set, ticks) => [...String(set || '').split(',').filter(kv => kv && !/^\s*ticks=/.test(kv)), `ticks=${ticks}`].join(',');

// 한 바퀴 — 돌려주는 것 = { code, file(record.json), final }
//   ctx = { opt, root, runRoot, a(연결부 — 비교 · 녹음 · 빌드), adapterOf(opt → 연결부 — 표본 판용), cfg, gate, noiseFile, timeoutMs, set, log, warn }
//     반복(lib/loop.js)이 더 넘기는 것 — tried(앞서 버린 시도) · changeMethod(방법을 바꾸라는 신호). 수정기 지시문에만 들어간다
async function runRound(ctx) {
  const { opt, root, runRoot, a, adapterOf, cfg, gate, noiseFile, timeoutMs, set, tried = [], changeMethod = false, log = () => {}, warn = log } = ctx;
  const hidden = (config().fix || {}).hiddenDirs || [];
  const scene = opt.scene;
  const k = nextFile(runRoot, 'round-', '');
  const dir = path.join(runRoot, `round-${k}`);
  const others = typeof opt.others === 'string' ? opt.others.split(',').filter(Boolean).slice(0, 2) : a.scenes.map(s => s.name).filter(n => n !== scene).slice(0, 2);
  const R = createRecord(dir, { adapter: a.name, scene, others, set, run_root: runRoot, noise_file: noiseFile });
  const workDir = typeof opt.work === 'string' ? path.resolve(opt.work) : a.workDir;
  let pending = null;   // 되돌릴 것 — 수정기가 떠 둔 앞 사본(고침이 작업 폴더에 남아 있는 동안)

  const finish = (kind, cause, why, extra = {}) => {
    if (pending && kind !== 'adopted') {
      const back = restoreDir(workDir, pending.dir, fileMap(pending.dir));
      R.step('되돌림', { ok: back.ok, summary: back.ok ? '작업 폴더 = 수정 앞 바이트(파일마다 sha256 대조)' : `앞과 다른 파일이 남음: ${back.left.map(x => x.file).join(' · ')}`, left: back.left });
      pending = null;
      if (!back.ok) { why = `${why} — 되돌렸는데 앞과 다른 파일이 남음`; kind = 'stopped'; cause = 'restoreFailed'; }
    }
    const final = Object.assign({ kind, label: LABEL[kind] + (cause && kind !== 'adopted' ? ` — ${cause}` : ''), cause: cause || null, why: why || null, exit: exitOfRound(kind) }, extra);
    R.end(final);
    log(`한 바퀴: ${final.label}${final.why ? ' — ' + final.why : ''}`);
    return { code: final.exit, file: R.file, final, dir };
  };

  // 1. 준비 확인 — 약속 14 · 장면이 둘 이상(약속 3) · 다른 장면 이름
  if (typeof scene !== 'string') return finish('cannotStart', 'usage', '고친 장면을 안 줌 — --scene <이름>');
  const names = a.scenes.map(s => s.name);
  const unknown = [scene, ...others].filter(n => !names.includes(n));
  if (unknown.length) return finish('cannotStart', 'usage', `모르는 장면 ${unknown.join(' · ')} — 연결부 장면 ${names.join(' · ')}`);
  if (names.length < 2 || !others.length) return finish('cannotStart', 'fewScenes', `장면이 ${names.length}개 — 둘 이상이어야 채택 판정을 받는다(약속 3)`);
  const miss = await a.ready(null);
  R.step('준비 확인', { ok: !miss.length, summary: miss.length ? `빠짐: ${miss.join(' · ')}` : `다 있음 · 장면 ${[scene, ...others].join(' · ')}`, missing: miss });
  if (miss.length) return finish('cannotStart', 'notReady', '준비 안 됨 — ' + miss.join(' · '));
  if (!fs.existsSync(workDir) && (typeof opt.work === 'string' || typeof opt.old === 'string')) return finish('cannotStart', 'usage', `작업 폴더가 없음: ${workDir}${typeof opt.work === 'string' ? '' : ' — --old 를 주면 그 묶음을 지은 작업 폴더가 있어야 한다(build 로 먼저 뜨거나 --work)'}`);

  // 2. 옛 묶음 굳히기 — 묶음(받았거나 작업 폴더에서 지음) · 판정에 쓸 장면마다 녹음 둘
  let oldB;
  if (typeof opt.old === 'string') {
    const rb = readBundle(path.resolve(opt.old));
    if (!rb.ok) return finish('cannotStart', 'usage', rb.why);
    oldB = rb.bundle;
    const src = dirHash(workDir, { skip: hidden });
    if (!src.ok) return finish('unreadable', 'workHash', `작업 폴더 지문을 못 읽음 — ${src.why}`);
    if (oldB.source && src.hash !== oldB.source) return finish('cannotStart', 'workMismatch', `작업 폴더 지문 ${src.hash} ≠ 옛 묶음의 소스 지문 ${oldB.source} — 옛 묶음이 이 작업 폴더에서 지은 것이 아님`);
  } else {
    try { oldB = await a.build(workDir); } catch (e) { return finish('cannotStart', 'buildFailed', '옛 묶음 빌드 실패 — ' + e.message); }
  }
  const miss2 = await a.ready(oldB);
  if (miss2.length) return finish('cannotStart', 'notReady', '옛 묶음 준비 안 됨 — ' + miss2.join(' · '));
  const firm = {};
  for (const name of [scene, ...others]) {
    const sc = a.scenes.find(s => s.name === name), d = capDir(runRoot, oldB, name);
    const had = storedCaps(d).length;
    for (let i = had; i < 2; i++) {
      const c = await captureInto(a, oldB, sc, path.join(d, String(nextSlot(d))));
      if (!c.ok) return finish('unreadable', 'oldCapture', `옛 묶음 녹음 실패(${name}) — ${c.why}`);
    }
    const caps = storedCaps(d).slice(0, 2);
    firm[name] = { reused: Math.min(had, 2), new: Math.max(0, 2 - had), at: caps.map(c => c.at), dirs: caps.map(c => c.dir) };
  }
  R.set('bundles', { old: { hash: oldB.hash, source: oldB.source || null, dir: oldB.dir } });
  R.step('옛 묶음 굳히기', { ok: true, summary: `묶음 ${oldB.hash.slice(0, 12)} · 녹음 ${Object.entries(firm).map(([n, f]) => `${n} 다시 씀 ${f.reused} · 새로 ${f.new}`).join(' / ')}`, bundle: oldB.hash, captures: firm });

  // 3·4. 표본 판 · 원인 찾기 — --find 를 주면 그 결과를 다시 쓴다(표본 판 건너뜀)
  let findFile, fr;
  if (typeof opt.find === 'string') {
    findFile = path.resolve(opt.find);
    try { fr = JSON.parse(fs.readFileSync(findFile, 'utf8')); } catch (e) { return finish('cannotStart', 'usage', `원인 찾기 결과를 못 읽음 — ${e.message}`); }
    const rk0 = roundOfFindCode(exitOfFind(fr.kind));   // 다시 쓴 결과도 원인 찾기와 같은 갈래로 — 계측 불일치 · 못 붙음은 멈춤 · 표본 부족은 시작 못 함
    R.step('원인 찾기', { ok: !rk0, summary: `다시 씀 — ${findFile} · ${fr.label || fr.kind}`, file: findFile, reused: true });
    if (rk0) return finish(rk0, fr.kind, fr.why || fr.label);
  } else {
    const fopt = Object.assign({}, opt, { scene, bundle: oldB.dir, set: sampleSet(set, config().find.sampleTicks) });
    delete fopt.samples;
    const r = await findCore({ opt: fopt, root, runRoot, adapterOf, log, warn, holdLock: false });
    R.step('원인 찾기', { ok: r.code === EXIT.ok, summary: `표본 판 → ${r.result ? r.result.label : '결과 없음'}${r.result && r.result.why ? ' — ' + r.result.why : ''}`, file: r.file || null, code: r.code });
    const rk = roundOfFindCode(r.code);
    if (rk) return finish(rk, r.result ? r.result.kind : 'find', r.result ? r.result.why || r.result.label : r.why);
    findFile = r.file; fr = r.result;
  }
  if (fr.kind === 'noCandidate') return finish('noCandidate', 'noCandidate', fr.why || fr.label);
  const cands = Array.isArray(fr.candidates) ? fr.candidates : [];
  const pick = opt.rank !== undefined ? cands.find(c => c.rank === Number(opt.rank)) : fr.pick;
  if (!pick) return finish('noCandidate', 'noCandidate', opt.rank !== undefined ? `순위 ${opt.rank} 후보 없음` : `원인 찾기 판정 ${fr.label || fr.kind}`);

  // 5. 관측 이름 · 기대 범위 · 지금 값 — 기대 범위 = 0 ~ 후보의 포함 몫(그 함수를 통째로 없애도 그 몫 넘게는 못 줄인다)
  const medians = (() => { try { return JSON.parse(fs.readFileSync(path.join(path.dirname(noiseFile), 'medians.json'), 'utf8')); } catch { return {}; } })();
  const la = compareLoad(root, a, cfg, scene, oldB.dir) || {};
  const m0 = medians[`${noiseKey(a, scene, la.load, la.basis)}|${oldB.source || oldB.hash}`];
  const expect = {
    observe: `판정 지표 ${a.metrics.primary.name} 의 쌍 차 가운데 값(새 것이 나은 %) — 장면 ${scene}`,
    range_pct: [0, +(100 * pick.share).toFixed(1)],
    now: { function: pick.function, file: pick.file, line: pick.line, share_pct: +(100 * pick.share).toFixed(1), self_share_pct: Number.isFinite(pick.self_share) ? +(100 * pick.self_share).toFixed(1) : null, old_median: m0 ? m0.median : null },
  };
  R.set('expect', expect);
  R.step('기대 범위', { ok: true, summary: `${expect.observe} · 0 ~ ${expect.range_pct[1]}% · 후보 ${pick.rank}. ${pick.function}` });

  // 6·7. 수정기 · 범위 검사(fixCore 가 범위 밖이면 되돌린다)
  const fixStart = new Date().toISOString();
  const fx = await fixCore({ root, a, runRoot, findFile, rank: pick.rank, workDir, tried, changeMethod, log, warn });
  const f = fx.result;
  if (!f) return finish('cannotStart', 'fix', fx.why || '수정기를 못 부름');
  R.set('files', f.files);
  R.set('patch', f.patch);
  R.set('ai_model', f.ai ? f.ai.model : null);
  R.step('수정기', { ok: f.kind === 'changed', summary: `${f.label}${f.why ? ' — ' + f.why : ''} · ${f.audit ? f.audit.line : '감사 없음'}`, file: fx.file, kind: f.kind, started: fixStart, probe: f.probe });
  if (f.kind === 'changed') pending = { dir: f.before.dir };
  R.step('범위 검사', { ok: !!(f.scope && f.scope.ok), summary: f.scope ? (f.scope.ok ? `허용 경로 안 — ${f.files.map(x => x.file).join(' · ')}` : f.scope.problem) : '안 함(고친 것이 없음)' });
  const fk = roundOfFix(f.kind);
  if (fk) return finish(fk, f.kind, f.why || f.label);
  // 옛 녹음은 수정기가 작업 폴더를 만지기 전에 떠야 한다(T12) — 다시 쓴 녹음도 시각을 본다
  const late = Object.entries(firm).filter(([, x]) => x.at.some(t => t >= fixStart));
  if (late.length) return finish('unreadable', 'oldCaptureLate', `옛 묶음 녹음 시각이 수정기 시작(${fixStart})보다 뒤 — ${late.map(([n]) => n).join(' · ')}`);

  // 8. 빌드
  let newB;
  try { newB = await a.build(workDir); } catch (e) { return finish('fixFailed', 'buildFailed', '고친 것 빌드 실패 — ' + e.message.slice(0, 600)); }
  const miss3 = await a.ready(newB);
  if (miss3.length) return finish('fixFailed', 'buildFailed', '새 묶음 준비 안 됨 — ' + miss3.join(' · '));
  R.set('bundles', { old: R.rec.bundles.old, new: { hash: newB.hash, source: newB.source || null, dir: newB.dir } });
  R.step('빌드', { ok: true, summary: `새 묶음 ${newB.hash.slice(0, 12)} · 소스 ${newB.source || '-'}` });

  // 9. 결과 같음 — 장면마다 옛 녹음 둘(굳힌 것) · 새 녹음 하나
  const sames = [];
  for (const name of [scene, ...others]) {
    const sc = a.scenes.find(s => s.name === name);
    const olds = storedCaps(capDir(runRoot, oldB, name)).slice(0, 2);
    const nd = capDir(runRoot, newB, name);
    const nc = await captureInto(a, newB, sc, path.join(nd, String(nextSlot(nd))));
    const recs = [...olds, nc].map(c => loadCapture(c));
    const v = judgeScene({ mode: a.sameMode, recs, minKinds: a.minKinds, invariants: a.invariants, oldBundle: oldB, newBundle: newB });
    sames.push(Object.assign({ scene: name }, v, { captures: [...olds, nc].map(c => ({ dir: c.dir, at: c.at, ok: c.ok, exe_sha256: c.exe_sha256 })) }));
    log(`결과 같음 ${name}: ${v.label}${v.why ? ' — ' + v.why : ''}`);
  }
  const sameCode = exitOfSame(sames);
  R.set('not_seen', [...new Set(sames.flatMap(s => [...(s.not_seen || []), ...(s.adapter_not_seen || [])]))]);
  R.step('결과 같음', { ok: sameCode === EXIT.ok, summary: sames.map(s => `${s.scene} ${s.label}${s.why ? ` (${s.why})` : ''}`).join(' · '), scenes: sames.map(s => ({ scene: s.scene, kind: s.kind, why: s.why, diffs: s.diffs, captures: s.captures })) });
  if (sameCode === EXIT.blocked) return finish('blocked', 'different', sames.filter(s => s.kind === 'different').map(s => `${s.scene} — ${s.why}`).join(' · '));
  if (sameCode !== EXIT.ok) return finish('unreadable', 'sameUnreadable', sames.filter(s => s.kind !== 'same').map(s => `${s.scene} — ${s.why}`).join(' · '));

  // 10·11. 교대 비교 — 고친 장면이 빨라짐일 때만 다른 장면
  const base = { adapter: a, oldB, newB, noiseFile, cfg, runRoot, root, gate, timeoutMs, log, set };
  const cr = await compareCore({ scene, others, base, log });
  R.set('compare', { fixed: cr.fixed, others: cr.others.map(o => ({ scene: o.scene, verdict: o.verdict, launched_order: o.launched_order, thresholds: o.thresholds })), final: cr.final });
  const g = cr.fixed.verdict && cr.fixed.verdict.median_gain;
  if (Number.isFinite(g)) { expect.actual_pct = +g.toFixed(3); expect.in_range = g >= expect.range_pct[0] && g <= expect.range_pct[1]; R.set('expect', expect); }
  R.step('교대 비교', { ok: cr.final.kind === 'faster', summary: `${scene} ${cr.fixed.verdict.label}${cr.others.map(o => ` · ${o.scene} ${o.verdict.label}`).join('')} → ${cr.final.label}${cr.final.why ? ' — ' + cr.final.why : ''}` });
  const vk = roundOfVerdict(cr.final.kind);
  if (vk !== 'adopted') return finish(vk, cr.final.kind, cr.final.why || cr.final.label);

  // 11-b. 여유 판(12-17 사용자 결정) — 새 묶음이 비교한 장면마다 한계 × limit.headroomShare(90%) 에서도 버티나(통과 · 실패만 · lib/limit.js headroom)
  //   70% 판의 빨라짐이 한계 근처의 벽(송신 버퍼 같은)을 앞당긴 것은 교대 비교가 못 본다. 판마다 인원을 못 바꾸는 연결부는 건너뜀 · 한 장면이 못 버티면 거기서 끝
  if (a.load) {
    const hrs = {};
    for (const name of [scene, ...others]) {
      const hr = await headroom({ adapter: a, bundle: newB, scene: name, cfg, runRoot, root, gate, timeoutMs, log });
      hrs[name] = hr;
      R.set('headroom', hrs);
      R.step(`여유 판 ${name}`, { ok: hr.ok, kind: hr.kind, summary: `${hr.label}${hr.load ? ` — ${hr.load}${unitOf(a)}(한계 ${hr.limit} × ${hr.share})` : ''}${hr.why ? ' · ' + hr.why : ''}` });
      switch (hr.kind) {
        case 'held': break;
        case 'failed': return finish('rejected', 'headroom', `${name} — ${hr.why}`);
        case 'unreadable': return finish('unreadable', 'headroom', `${name} — ${hr.why}`);
        default: return finish('stopped', 'headroom', `${name} — ${hr.why}`);
      }
    }
  }

  // 12. 동시성 관문(4.7) — 여러 스레드가 만지는 경로를 고쳤거나 바뀐 줄에 동기화 낱말이 있을 때만 돈다(lib/tsan.js)
  //   경합 → 기각 · 검사 불능 → 되돌리고 미결(8.2) · 미검증(환경이 안 섬 · 확인용에서 경고가 안 남) → 채택은 진행하고 기록에 「동시성 미검증」
  const tg = await runGate({ a, files: f.files, beforeDir: pending.dir, workDir, scenes: [scene, ...others], dir: path.join(dir, 'tsan'),
    checkSrc: typeof opt['tsan-check'] === 'string' ? path.resolve(opt['tsan-check']) : null, log });
  const tsanRec = { kind: tg.kind, label: tg.label, why: tg.why, applies: tg.applies, env: tg.env || null, check: tg.check || null, build: tg.build || null,
    check_warning: tg.check_warning || null, warnings: tg.warnings || [], runs: tg.runs || [], file: path.join(dir, 'tsan', 'tsan.json') };
  R.set('tsan', tsanRec);
  R.step('동시성 관문', { ok: ['na', 'pass', 'unverified'].includes(tg.kind), kind: tg.kind, summary: `${tg.label} — ${tg.why}`, check_warning: tsanRec.check_warning, warnings: tsanRec.warnings.slice(0, 10),
    units: tsanRec.runs.map(r => ({ scene: r.scene, progress: r.coverage && r.coverage.progress, units: r.coverage && r.coverage.units })), file: tsanRec.file });
  switch (tg.kind) {
    case 'na': case 'pass': case 'unverified': break;
    case 'race': return finish('rejected', 'tsanRace', tg.why);
    case 'cannotCheck': return finish('undecided', 'tsanCannotCheck', tg.why);
    default: return finish('stopped', 'tsan', `동시성 관문이 모르는 갈래 ${tg.kind}`);
  }
  const concurrency = { kind: tg.kind, label: tg.label, why: tg.why };

  // 13. 잠정 채택 — 앞 바이트 · 새 묶음 · 기록을 adopted/ 에. 커밋은 안 한다
  const adoptDir = path.join(runRoot, 'adopted');
  fs.mkdirSync(adoptDir, { recursive: true });
  const n = nextFile(adoptDir, '', '.json');
  const keep = path.join(adoptDir, String(n), 'before');
  fs.cpSync(pending.dir, keep, { recursive: true });
  const after = dirHash(workDir, { skip: hidden });
  const th = cr.fixed.thresholds || {};
  const adopted = {
    n, status: 'provisional', label: '잠정', at: new Date().toISOString(), adapter: a.name, scene, others, candidate: pick, files: f.files, work_dir: workDir,
    source_before: oldB.source || null, source_after: after.ok ? after.hash : null, before_dir: keep,
    bundles: { old: { hash: oldB.hash, source: oldB.source || null, dir: oldB.dir }, new: { hash: newB.hash, source: newB.source || null, dir: newB.dir } },
    compare: { T: th.T, S: th.S, S2: th.S2, gains: cr.fixed.verdict.gains, median_gain: g, secondary_gains: cr.fixed.verdict.secondary_gains, launched_order: cr.fixed.launched_order,
      others: cr.others.map(o => ({ scene: o.scene, kind: o.verdict.kind, median_gain: o.verdict.median_gain, margin_worse: o.verdict.margin_worse, S: o.verdict.S })) },
    same: { mode: a.sameMode, not_seen: R.rec.not_seen },
    concurrency,
    headroom: R.rec.headroom ? Object.fromEntries(Object.entries(R.rec.headroom).map(([n, h]) => [n, { kind: h.kind, load: h.load, limit: h.limit, share: h.share, fails: h.fails, total: h.total }])) : null,
    commit: { requested: !!opt['commit-on-adopt'], done: false, why: '잠정 채택은 커밋하지 않는다 — 장시간 판을 넘긴 확정 때만 커밋 인자가 듣는다(플랜 4.6)' },
    record: R.file,
  };
  const adoptFile = path.join(adoptDir, `${n}.json`);
  fs.writeFileSync(adoptFile, JSON.stringify(adopted, null, 2) + '\n');
  pending = null;
  R.set('adopted', adoptFile);
  R.step('잠정 채택', { ok: true, summary: `${adoptFile} · 작업 폴더 지문 ${adopted.source_after} · 동시성 ${concurrency.label} · 커밋 안 함${opt['commit-on-adopt'] ? '(--commit-on-adopt 는 확정 때만)' : ''}` });
  return finish('adopted', 'faster', null, { adopted: adoptFile, concurrency: concurrency.label });
}

module.exports = { runRound, exitOfRound, roundOfVerdict, roundOfFix, LABEL, storedCaps, sampleSet };
