'use strict';
// 교대 비교 묶음(플랜 4.2 · 4.5) — 옛 · 새 실행 묶음을 쌍 N개 균형 배정(옛새 · 새옛 · 새옛 · 옛새)으로 번갈아 띄우고, 판마다 결과를 갈래로 가른다
//   숫자 판정은 판정기(lib/judge.js) 몫이고, 여기는 조건을 보는 다섯 갈래(오염 · 새 것이 못 버팀 · 옛 것이 못 버팀 · 새 것만 흔들림 · 탓을 못 가름)와
//   기준판 이탈(묶음 안 · 묶음 사이)을 가른다. 서버를 모른다 — 띄우기 · 보고는 측정기 → 연결부
//   흔들림 표본 = noise.json { "<연결부>|<장면>|<지표>|<판 길이>": { batches: [{ pairs: [{ front:{p,s}, back:{p,s} }], widths, set, … }] } }
//   기준판 중앙값 = 같은 폴더의 medians.json { "<위 열쇠>|<묶음 소스 지문>": { median, at } } — 교대 비교가 끝날 때 옛 · 새 묶음의 중앙값을 적는다
//   띄운 차례(seq) = <판 묶음>/seq.json 의 번호를 이어 쓴다(같은 판 묶음의 noise · compare 가 번호를 나눠 쓴다 — 판 순번에 비례하는 흐름이 명령마다 처음으로 안 돌아가게)
const fs = require('fs');
const path = require('path');
const { measureOne } = require('./measure');
const J = require('./judge');
const { EXIT } = require('./paths');
const { compareLoad, basisOf } = require('./loadref');

const LABEL = Object.assign({}, J.LABEL, {
  newFailed: '새 것이 못 버팀', oldFailed: '옛 것이 못 버팀', newNoisy: '새 것만 흔들림', cantBlame: '탓을 못 가름',
  noRun: '판을 못 얻음', contam2: '오염 2연속', stopped: '멈춤',
});

const writeJson = (file, obj) => { fs.mkdirSync(path.dirname(file), { recursive: true }); fs.writeFileSync(file, JSON.stringify(obj, null, 2) + '\n'); };
const readJson = (file, dflt) => { try { return JSON.parse(fs.readFileSync(file, 'utf8')); } catch { return dflt; } };

function nextSeq(runRoot) {
  const f = path.join(runRoot, 'seq.json');
  const o = readJson(f, { next: 1 });
  writeJson(f, { next: o.next + 1 });
  return o.next;
}

const sceneOf = (adapter, scene) => adapter.scenes.find(s => s.name === scene);
// load = 커밋 비교 인원(판마다 인원을 바꾸는 연결부만 — lib/loadref.js). 한계가 바뀌면 열쇠가 바뀌어 옛 인원의 표본을 안 쓴다
//   basis = 장면 조건 지문(연결부가 낼 때만) — 맵 · 몬스터가 바뀌었는데 인원이 우연히 같아도 옛 조건의 표본을 안 쓴다
function noiseKey(adapter, scene, load = null, basis = null) {
  const sc = sceneOf(adapter, scene);
  return `${adapter.name}|${scene}|${adapter.metrics.primary.name}|${sc ? sc.warmup + sc.window : '?'}${load ? `|${load}명` : ''}${basis ? `|조건 ${basis}` : ''}`;
}
// 폭(%) = (최대 − 최소) ÷ 중앙값 × 100
function width(values) {
  const m = J.median(values);
  return values.length && m > 0 ? (Math.max(...values) - Math.min(...values)) / m * 100 : null;
}

// 판 하나의 갈래 — 값을 돌려주는 함수 하나(갈래마다 시험 칸)
//   ok · contam(바깥 오염 — 관문 어김 · 넘긴 묶음이 아님) · fail(죽음 · 시간 초과 · 필수 조건 어김 — 수정 탓일 수 있음) · unreadable · stop(설정 다름 · 띄우기 전 멈춤)
function classOf(outcome) {
  switch (outcome) {
    case 'ok': return 'ok';
    case 'contaminated': case 'wrongBundle': return 'contam';
    case 'died': case 'timeout': case 'requiredFail': return 'fail';
    case 'unreadable': return 'unreadable';
    case 'settingsMismatch': case 'notReady': case 'cannotLaunch': return 'stop';
    default: return 'stop';
  }
}
// 실패한 판 하나가 묶음을 어떻게 끝내나 — 새 것의 실패는 기각(다시 안 잼) · 옛 것의 실패는 멈춤 · 새 것의 실패와 바깥 오염이 같은 판이면 탓을 못 가름
function failKind(role, contaminated) {
  if (role === 'new') return contaminated ? 'cantBlame' : 'newFailed';
  return 'oldFailed';
}
// 바깥 오염이 한쪽에만 몰렸나 — 한쪽 skew 번 이상 · 다른 쪽 0 번
const skewed = (c, skew) => (c.old >= skew && c.new === 0) || (c.new >= skew && c.old === 0);

// 묶음 하나 — 쌍 자리마다 순서 배정대로 두 판. 바깥 오염이 걸린 쌍은 버리고 같은 자리를 다시(retries 번까지)
//   돌려주는 것 = { status: done · newFailed · oldFailed · cantBlame · noRun · unreadable · stopped, why, launches, pairs, contam: { old, new } }
async function runBatch({ adapter, scene, bundles, N, order, retries, skew, runRoot, root, gate, timeoutMs = null, measure = measureOne, log = () => {} }) {
  const ord = J.orderOf(N, order);
  const launches = [], pairs = [], contam = { old: 0, new: 0 };
  const end = (status, why) => ({ status, why, launches, pairs, contam, order: ord });
  for (let slot = 0; slot < N; slot++) {
    let got = false;
    for (let attempt = 1; attempt <= retries && !got; attempt++) {
      const roles = ord[slot] === '옛새' ? ['old', 'new'] : ['new', 'old'];
      const res = {};
      for (const role of roles) {
        const seq = nextSeq(runRoot);
        const r = await measure({ adapter, bundle: bundles[role], scene, runRoot, root, perRun: { seq, role, pair: slot, attempt }, gate, timeoutMs });
        const rep = readJson(path.join(r.runDir, 'report.json'), null);
        const cls = classOf(r.outcome), dirty = cls === 'contam' || (r.contam || []).length > 0;
        const L = { seq, role, slot, order: ord[slot], attempt, outcome: r.outcome, why: r.why, class: cls, contaminated: dirty,
          contam: (r.contam || []).map(c => c.check), run_dir: r.runDir,
          p: rep ? rep.primary.value : null, s: rep ? rep.secondary.value : null, moved: rep ? rep.moved || null : null };
        launches.push(L);
        res[role] = L;
        if (dirty) contam[role]++;
        log(`  판 ${seq} ${role === 'old' ? '옛' : '새'} · 쌍 ${slot + 1}(${ord[slot]}) · ${attempt}번째 → ${r.outcome}${L.p !== null ? ` ${L.p}` : ''}${dirty ? ' · 오염' : ''}`);
        if (cls === 'fail') return end(failKind(role, dirty), `${role === 'new' ? '새' : '옛'} 판 ${seq} — ${r.outcome}: ${r.why}${dirty ? ` · 같은 판의 관문 어김 ${L.contam.join(',')}` : ''}`);
        if (cls === 'unreadable') return end('unreadable', `판 ${seq} — ${r.why}`);
        if (cls === 'stop') return end('stopped', `판 ${seq} — ${r.outcome}: ${r.why}`);
      }
      if (res.old.contaminated || res.new.contaminated) { log(`  쌍 ${slot + 1} 버림(바깥 오염) — 같은 자리를 다시`); continue; }
      pairs.push({ slot, order: ord[slot], attempt, old: { p: res.old.p, s: res.old.s, seq: res.old.seq }, new: { p: res.new.p, s: res.new.s, seq: res.new.seq },
        front: res[roles[0]].seq, back: res[roles[1]].seq });
      got = true;
    }
    if (!got) return end('noRun', `쌍 ${slot + 1} 이 ${retries}번 모두 바깥 오염 — 판을 못 얻음`);
  }
  if (skewed(contam, skew)) return end('cantBlame', `바깥 오염이 한쪽에만 몰림 — 옛 ${contam.old}번 · 새 ${contam.new}번`);
  return end('done', null);
}

// ── 흔들림 표본 파일
function loadNoise(file) { return readJson(file, {}); }
function noiseEntry(noise, key) {
  const e = noise[key];
  if (!e || !Array.isArray(e.batches)) return { pairs: [], maxWidth: null, batches: 0, sets: [] };
  const pairs = e.batches.flatMap(b => b.pairs);
  const ws = e.batches.flatMap(b => [b.widths.old.p, b.widths.new.p]).filter(Number.isFinite);
  return { pairs, maxWidth: ws.length ? Math.max(...ws) : null, batches: e.batches.length, widths: ws, sets: [...new Set(e.batches.map(b => b.set || ''))] };
}
function thresholdsOf(entry, adapter, N, order, judgeCfg) {
  return J.thresholds({
    primary: entry.pairs.map(p => ({ front: p.front.p, back: p.back.p })),
    secondary: entry.pairs.map(p => ({ front: p.front.s, back: p.back.s })),
    better: adapter.metrics.primary.better, secBetter: adapter.metrics.secondary.better, N, order, cfg: judgeCfg,
  });
}
// 흔들림 묶음 하나를 표본에 더한다 — 쌍마다 앞 판 · 뒤 판 값 그대로
function batchToNoise(batch, bundle, extra = {}) {
  const val = seq => batch.launches.find(l => l.seq === seq);
  const pairs = batch.pairs.map(p => { const f = val(p.front), b = val(p.back); return { front: { p: f.p, s: f.s, seq: f.seq }, back: { p: b.p, s: b.s, seq: b.seq }, slot: p.slot, order: p.order }; });
  const w = role => ({ p: width(batch.pairs.map(x => x[role].p)), s: width(batch.pairs.map(x => x[role].s)) });
  return Object.assign({ at: new Date().toISOString(), bundle: { hash: bundle.hash, source: bundle.source || null }, pairs, widths: { old: w('old'), new: w('new') } }, extra);
}

// 장면 하나의 교대 비교 — mode = fixed(고친 장면 · 판정기 verdict) · other(다른 장면 · 느려짐 문턱 S)
//   noiseFile 의 표본이 모자라면 판 없이 「근거 부족」. 기준판 이탈: 묶음 안(옛 폭 > 표본 최대 폭)은 한 번 다시 재고 또 넘으면 「오염 2연속」 ·
//   묶음 사이(같은 소스 지문의 앞선 중앙값과의 차 > 표본 최대 폭)는 한 번 다시 재고 또 넘으면 기준판을 갈고 「이탈 뒤」
async function compareScene({ adapter, scene, oldB, newB, noiseFile, cfg, mode = 'fixed', runRoot, root, gate, timeoutMs = null, measure = measureOne, log = () => {}, set = '' }) {
  const ba = basisOf(adapter, scene, oldB.dir), bb = basisOf(adapter, scene, newB.dir);   // 두 묶음의 장면 조건이 서로 같고 한계를 잰 때와도 같아야 한다
  const la = compareLoad(root, adapter, cfg, scene, oldB.dir);
  const key = noiseKey(adapter, scene, la && la.load, la && la.basis);
  const entry = noiseEntry(loadNoise(noiseFile), key);
  const N = cfg.compare.pairs;
  const rec = { at: new Date().toISOString(), adapter: adapter.name, scene, mode, key, noise_file: noiseFile, set,
    bundles: { old: { hash: oldB.hash, source: oldB.source || null, dir: oldB.dir }, new: { hash: newB.hash, source: newB.source || null, dir: newB.dir } },
    N, order: J.orderOf(N, cfg.compare.order), noise: { pairs: entry.pairs.length, batches: entry.batches, max_width: entry.maxWidth, sets: entry.sets }, batches: [], verdict: null };
  const finish = (kind, extra = {}) => { rec.verdict = Object.assign({ kind, label: LABEL[kind] }, extra); return rec; };
  if (ba.why || bb.why) return finish('stopped', { why: ba.why || bb.why });
  if (ba.basis !== bb.basis) return finish('stopped', { why: `옛 묶음과 새 묶음의 장면 조건이 다름(옛 ${ba.basis} · 새 ${bb.basis}) — 맵 · 몬스터 · 더미 설정이 다른 둘은 속도로 못 견준다. 옛 묶음(기준)과 한계를 새 조건으로 다시 둘 것` });
  if (la && la.why) return finish('stopped', { why: `인원을 못 정함 — ${la.why}` });
  if (N % 2 !== 0 || N < 4) return finish('stopped', { why: `쌍 수 ${N} — 4 이상의 짝수여야 함(균형 배정)` });
  if (entry.pairs.length < cfg.judge.minNoisePairs) return finish('insufficient', { why: `흔들림 표본 ${entry.pairs.length}쌍 — ${cfg.judge.minNoisePairs}쌍 이상이어야 판정함(noise 부터)` });
  if (entry.sets.length && !entry.sets.includes(set)) log(`주의 — 흔들림 표본의 --set(${entry.sets.join(' / ') || '없음'})과 이번 --set(${set || '없음'})이 다름`);
  const th = thresholdsOf(entry, adapter, N, cfg.compare.order, cfg.judge);
  if (!th.ok) return finish('unreadable', { why: th.why });
  rec.thresholds = th;
  log(`문턱 — 채택 T ${th.T.value}% (모의 ${(th.T.rate * 100).toFixed(2)}% · 대조 ${(th.T.ref * 100).toFixed(2)}% · 상한 ${(th.T.upper * 100).toFixed(2)}%) · 다른 장면 S ${th.S.value}% · 보조 S2 ${th.S2 ? th.S2.value : '-'}% · 표본 최대 폭 ${entry.maxWidth === null ? '-' : entry.maxWidth.toFixed(2)}%`);

  const medFile = path.join(path.dirname(noiseFile), 'medians.json');
  const medians = readJson(medFile, {});
  const medKey = b => `${key}|${b.source || b.hash}`;
  let within = 0, between = 0, batch = null;
  for (;;) {
    batch = await runBatch({ adapter, scene, bundles: { old: oldB, new: newB }, N, order: cfg.compare.order, retries: cfg.compare.retriesPerSlot, skew: cfg.compare.skewOneSide, runRoot, root, gate, timeoutMs, measure, log });
    const brec = { status: batch.status, why: batch.why, order: batch.order, launches: batch.launches, pairs: batch.pairs, contam: batch.contam };
    rec.batches.push(brec);
    if (batch.status !== 'done') return finish(batch.status, { why: batch.why });
    const oldV = batch.pairs.map(p => p.old.p), newV = batch.pairs.map(p => p.new.p);
    brec.widths = { old: width(oldV), new: width(newV) };
    brec.medians = { old: J.median(oldV), new: J.median(newV) };
    const maxW = entry.maxWidth;
    if (maxW !== null && brec.widths.old > maxW) {
      brec.discarded = `기준판 이탈(묶음 안) — 옛 폭 ${brec.widths.old.toFixed(2)}% > 표본 최대 ${maxW.toFixed(2)}%`;
      log(`  묶음 버림 — ${brec.discarded}`);
      if (++within >= 2) return finish('contam2', { why: `${brec.discarded} — 다시 재도 또 넘음` });
      continue;
    }
    const prev = medians[medKey(oldB)];
    if (maxW !== null && prev && Number.isFinite(prev.median)) {
      const diff = Math.abs(brec.medians.old - prev.median) / prev.median * 100;
      brec.baseline = { stored: prev.median, now: brec.medians.old, diff_pct: diff };
      if (diff > maxW) {
        if (++between < 2) {
          brec.discarded = `기준판 이탈(묶음 사이) — 앞선 중앙값 ${prev.median} 과 ${diff.toFixed(2)}% 차 > 표본 최대 ${maxW.toFixed(2)}%`;
          log(`  묶음 버림 — ${brec.discarded}`);
          continue;
        }
        rec.after_drift = true;   // 「이탈 뒤」 — 기준판을 새 값으로 간다. 그 앞뒤의 절대값은 서로 견주지 않는다
        log(`  이탈 뒤 — 기준판을 새 값 ${brec.medians.old} 로 감`);
      }
    }
    if (maxW !== null && brec.widths.new > maxW) return finish('newNoisy', { why: `새 판끼리의 폭 ${brec.widths.new.toFixed(2)}% > 표본 최대 ${maxW.toFixed(2)}% (옛 폭 ${brec.widths.old.toFixed(2)}%)` });
    break;
  }
  // 판정 — 판정기에 쌍을 그대로
  const P = k => ({ better: adapter.metrics[k].better, pairs: batch.pairs.map(p => ({ old: p.old[k === 'primary' ? 'p' : 's'], new: p.new[k === 'primary' ? 'p' : 's'] })) });
  const v = mode === 'other'
    ? J.otherSceneVerdict({ metric: P('primary'), S: th.S.value, noisePairs: entry.pairs.length, minNoisePairs: cfg.judge.minNoisePairs })
    : J.verdict({ primary: P('primary'), secondary: P('secondary'), T: th.T.value, S2: th.S2 ? th.S2.value : null, noisePairs: entry.pairs.length, minNoisePairs: cfg.judge.minNoisePairs });
  // 기준판 중앙값을 적는다 — 다음 바퀴의 「옛」은 이번 「새」와 같은 묶음
  const last = rec.batches[rec.batches.length - 1];
  medians[medKey(oldB)] = { median: last.medians.old, at: rec.at, after_drift: !!rec.after_drift };
  medians[medKey(newB)] = { median: last.medians.new, at: rec.at };
  writeJson(medFile, medians);
  rec.launched_order = last.launches.map(l => l.role);
  return finish(v.kind, v);
}

// 흔들림 표본 모으기 — 같은 실행 묶음을 옛 · 새 양쪽에 넣은 교대 묶음을 쌍 수가 찰 때까지
async function collectNoise({ adapter, scene, bundle, pairs, noiseFile, cfg, runRoot, root, gate, timeoutMs = null, measure = measureOne, log = () => {}, set = '' }) {
  const N = cfg.compare.pairs;
  const la = compareLoad(root, adapter, cfg, scene, bundle.dir);
  if (la && la.why) return { ok: false, kind: 'stopped', why: `인원을 못 정함 — ${la.why}` };
  const key = noiseKey(adapter, scene, la && la.load, la && la.basis);
  const batches = Math.ceil(pairs / N), done = [];
  for (let b = 0; b < batches; b++) {
    log(`흔들림 묶음 ${b + 1}/${batches}`);
    const batch = await runBatch({ adapter, scene, bundles: { old: bundle, new: bundle }, N, order: cfg.compare.order, retries: cfg.compare.retriesPerSlot, skew: Infinity, runRoot, root, gate, timeoutMs, measure, log });
    if (batch.status !== 'done') return { ok: false, kind: batch.status === 'unreadable' ? 'unreadable' : 'stopped', why: `흔들림 묶음 ${b + 1} — ${LABEL[batch.status] || batch.status}: ${batch.why}`, batch };
    const nb = batchToNoise(batch, bundle, { set, run_root: runRoot, order: batch.order, launches: batch.launches.map(l => ({ seq: l.seq, role: l.role, slot: l.slot, attempt: l.attempt, outcome: l.outcome, p: l.p, s: l.s })) });
    const noise = loadNoise(noiseFile);
    noise[key] = noise[key] || { batches: [] };
    noise[key].batches.push(nb);
    done.push(nb);
    writeJson(noiseFile, noise);
  }
  const noise = loadNoise(noiseFile);
  const entry = noiseEntry(noise, key);
  const th = thresholdsOf(entry, adapter, N, cfg.compare.order, cfg.judge);
  noise[key].thresholds = th.ok ? { at: new Date().toISOString(), T: th.T, S: th.S, S2: th.S2 || null, pairs: entry.pairs.length, max_width: entry.maxWidth } : { why: th.why };
  writeJson(noiseFile, noise);
  return { ok: true, key, added: done.length * N, total: entry.pairs.length, maxWidth: entry.maxWidth, thresholds: th };
}

// 교대 비교 판정 → 끝 코드. 판정 · 미결은 0(공정이 다음으로 간다), 못 읽음 4, 근거 부족 2, 멈춤 5 — 모르는 갈래도 0 으로 새지 않게 멈춤
//   (perf.js compare 에 있던 것을 옮김 — 한 바퀴도 같은 갈래를 쓴다)
function exitOfVerdict(kind) {
  switch (kind) {
    case 'faster': case 'slower': case 'noDiff': case 'secondarySlower': case 'rejected': case 'ok':
    case 'newFailed': case 'newNoisy': case 'cantBlame': return EXIT.ok;
    case 'unreadable': return EXIT.unreadable;
    case 'insufficient': return EXIT.cannotStart;
    case 'oldFailed': case 'noRun': case 'contam2': case 'stopped': return EXIT.stopped;
    default: return EXIT.stopped;
  }
}

// 교대 비교 한 번 — 고친 장면을 판정하고, 빨라짐이면 다른 장면(둘까지)에서 지지 않았나 본다(4.4). perf.js compare 와 한 바퀴(10·11단계)가 같이 쓴다
//   base = compareScene 의 인자(장면 · mode 빼고). 돌려주는 것 = { fixed, others, final }
async function compareCore({ scene, others = [], base, log = () => {} }) {
  const fixed = await compareScene(Object.assign({ scene, mode: 'fixed' }, base));
  const otherRecs = [];
  let final = fixed.verdict;
  if (fixed.verdict.kind === 'faster') {
    for (const o of others) {
      log(`다른 장면 ${o}`);
      const r = await compareScene(Object.assign({ scene: o, mode: 'other' }, base));
      otherRecs.push(r);
      log(`  ${o}: ${r.verdict.label}${r.verdict.why ? ' — ' + r.verdict.why : ''}`);
      if (r.verdict.kind === 'rejected') { final = { kind: 'rejected', label: LABEL.rejected, why: `${o} 장면에서 느려짐` }; break; }
      if (r.verdict.kind !== 'ok') { final = Object.assign({}, r.verdict, { why: `${o} 장면 — ${r.verdict.why || r.verdict.label}` }); break; }
    }
  }
  return { fixed, others: otherRecs, final };
}

module.exports = { LABEL, exitOfVerdict, compareCore, classOf, failKind, skewed, width, noiseKey, nextSeq, runBatch, compareScene, collectNoise, noiseEntry, thresholdsOf, loadNoise, batchToNoise };
