'use strict';
// 한계 찾기 — 같은 실행 묶음을 인원을 바꿔 가며 돌려 「몇 명에서 무너지나」를 찾는다(12-17 사용자 승인)
//   판정 = 판 하나의 결과(lib/measure.js measureOne) — 「ok」면 통과 · 「필수 조건 어김」이면 실패. 커밋 비교와 달리 옛 · 새를 견주지 않는다
//   한 인원의 판정(holdsAt) = 판 하나가 통과면 통과. 실패면 같은 인원에서 confirmRuns 판을 더 돌려 과반이 실패면 「못 버팀」 · 과반이 통과면 「흔들림」(통과로 셈)
//     — 경계는 확률로 갈린다(8월 6,600 0/3 · 6,700 1/3 · 6,800 2/3 실패 — perf-pipeline.json limit 까닭)
//   찾기 = 반씩 좁히기(12-17 사용자 결정 — 100명씩 올리지 않는다). 시작 인원(--from)이 버티는지 보고, 끝 인원(--to) 사이를 반씩 좁혀
//     버틴 인원과 못 버틴 인원의 차가 버틴 인원 × resolution 이하가 되면 멈춘다. 한계 = 버틴 가장 큰 인원
//     시작 인원부터 못 버팀 · 끝 인원까지 버팀 = 범위를 잘못 줌 — 한계로 안 적고 시작 못 함(2)으로 끝낸다
//   찾으면 판 묶음 뿌리의 limit.json 에 연결부 · 장면 열쇠로 적는다(lib/loadref.js) — 다음 판부터 커밋 비교 인원 = 한계 × limit.share · 여유 판 = 한계 × limit.headroomShare
//   여유 판(headroom) = 묶음 하나를 한계 × headroomShare 인원으로 holdsAt 한 번 — 머지 전 검사(lib/check.js)와 한 바퀴(lib/round.js)가 부른다
//   바깥 오염(관문 어김)이 걸린 판은 버리고 같은 인원을 다시(compare.retriesPerSlot 번까지 — 교대 비교와 같은 값). 다 오염이면 「판을 못 얻음」으로 멈춤
//   판정 못 하는 결과(못 뜸 · 죽음 · 시간 넘김 · 설정 다름 · 못 읽음)는 그 자리에서 멈춘다 — 한계로 읽지 않는다
//   이 파일은 서버 이름을 모른다 — 인원은 판 인자 perRun.load 로 넘기고, 연결부가 load 를 내놓아야(무엇으로 읽나 · 지금 값) 쓴다
const fs = require('fs');
const path = require('path');
const { EXIT } = require('./paths');
const { measureOne } = require('./measure');
const { nextSeq } = require('./compare');
const { saveLimit, basisOf, loadAt, unitOf } = require('./loadref');

const writeJson = (file, obj) => { fs.mkdirSync(path.dirname(file), { recursive: true }); fs.writeFileSync(file, JSON.stringify(obj, null, 2) + '\n'); };

// 판 결과 → 한계 찾기의 갈래. 모르는 결과는 멈춤(0 으로 새지 않게)
function verdictOf(outcome, dirty) {
  switch (outcome) {
    case 'ok': return dirty ? 'again' : 'pass';
    case 'requiredFail': return dirty ? 'again' : 'fail';   // 관문을 어긴 판의 실패는 바깥 탓일 수 있다 — 다시 잰다
    case 'contaminated': return 'again';
    case 'unreadable': return 'unreadable';
    case 'notReady': case 'cannotLaunch': return 'cannotStart';
    default: return 'stop';   // died · timeout · wrongBundle · settingsMismatch 등
  }
}
function exitOfLimit(reason) {
  switch (reason) {
    case 'boundary': return EXIT.ok;
    case 'belowFrom': case 'reachedTo': case 'cannotStart': return EXIT.cannotStart;
    case 'unreadable': return EXIT.unreadable;
    default: return EXIT.stopped;
  }
}
// 인자 검사 — 맞으면 null, 아니면 까닭
function badArgs({ from, to, resolution, confirmRuns, retries }) {
  const posInt = v => Number.isInteger(v) && v > 0;
  if (!posInt(from)) return `시작 인원은 양의 정수여야 함: ${from}`;
  if (!(Number.isInteger(to) && to >= from)) return `끝 인원은 시작 인원 이상의 정수여야 함: ${to}`;
  if (!(typeof resolution === 'number' && resolution > 0 && resolution < 1)) return `좁히기를 멈추는 폭은 0 과 1 사이여야 함: ${resolution}`;
  if (!(Number.isInteger(confirmRuns) && confirmRuns >= 0)) return `더 돌릴 판 수는 0 이상의 정수여야 함: ${confirmRuns}`;
  if (!posInt(retries)) return `오염 때 다시 재기 횟수는 양의 정수여야 함: ${retries}`;
  return null;
}

// 한 인원의 판정 — st = { load, runs } 에 판을 적고 st.verdict · fails · total 을 채운다
//   돌려주는 것 = { verdict: pass · wobble · fail } · 판정 못 하면 { stop, outcome, why }
async function holdsAt({ adapter, bundle, scene, st, confirmRuns, retries, runRoot, root, gate = null, timeoutMs = null, measure = measureOne, log = () => {} }) {
  // 같은 인원 판 하나 — 오염이면 다시(retries 번까지). 돌려주는 것 = 'pass' · 'fail' · { stop, outcome, why }
  async function one() {
    for (let attempt = 1; attempt <= retries; attempt++) {
      const seq = nextSeq(runRoot);
      const r = await measure({ adapter, bundle, scene, runRoot, root, perRun: { seq, load: st.load, attempt }, gate, timeoutMs });
      const dirty = (r.contam || []).length > 0;
      const v = verdictOf(r.outcome, dirty);
      st.runs.push({ seq, attempt, outcome: r.outcome, why: r.why, contaminated: dirty || r.outcome === 'contaminated', verdict: v, run_dir: r.runDir });
      log(`  판 ${seq} · 인원 ${st.load} · ${attempt}번째 → ${r.outcome}${v === 'again' ? ' · 오염 — 같은 인원을 다시' : ''}`);
      if (v === 'pass' || v === 'fail') return v;
      if (v !== 'again') return { stop: v, outcome: r.outcome, why: `판 ${seq} — ${r.outcome}: ${r.why}` };
    }
    return { stop: 'noRun', outcome: 'contaminated', why: `인원 ${st.load} 에서 ${retries}번 모두 바깥 오염 — 판을 못 얻음` };
  }
  const first = await one();
  if (typeof first === 'object') return first;
  if (first === 'pass') { Object.assign(st, { verdict: 'pass', fails: 0, total: 1 }); return { verdict: 'pass' }; }
  let fails = 1;
  for (let i = 0; i < confirmRuns; i++) {
    const r = await one();
    if (typeof r === 'object') return r;
    if (r === 'fail') fails++;
  }
  const total = 1 + confirmRuns;
  Object.assign(st, { verdict: fails * 2 > total ? 'fail' : 'wobble', fails, total });
  log(`인원 ${st.load} — ${total}판 중 ${fails}판 실패 → ${st.verdict === 'fail' ? '못 버팀' : '흔들림(과반 통과 — 버틴 것으로 셈)'}`);
  return { verdict: st.verdict };
}

// 돌려주는 것 = { exit, record, file, saved }. record.limit = 버틴 가장 큰 인원(경계일 때만 · 그 밖엔 여기까지 버틴 인원 또는 null)
async function limitCore({ adapter, bundle, scene, from, to, resolution, confirmRuns, retries, runRoot, root, gate = null, timeoutMs = null, measure = measureOne, log = () => {} }) {
  const record = { at: new Date().toISOString(), adapter: adapter.name, scene, bundle: { dir: bundle.dir, hash: bundle.hash, source: bundle.source || null },
    unit: adapter.load ? adapter.load.unit : null, from, to, resolution, confirm_runs: confirmRuns, retries, basis: null, steps: [], limit: null, fail_at: null, reason: null, stop: null, saved: null };
  let k = 1;
  while (fs.existsSync(path.join(runRoot, `limit-${k}.json`))) k++;
  const file = path.join(runRoot, `limit-${k}.json`);
  const end = (reason, limit, stop = null) => {
    Object.assign(record, { reason, limit, stop, finished_at: new Date().toISOString() });
    if (reason === 'boundary') record.saved = saveLimit(root, adapter.name, scene, { limit, fail_at: record.fail_at, scene, basis: record.basis, bundle: record.bundle, at: record.finished_at, record: file });
    writeJson(file, record);
    return { exit: exitOfLimit(reason), record, file, saved: record.saved };
  };
  if (!adapter.load || typeof adapter.load.current !== 'function') return end('cannotStart', null, { outcome: 'notReady', why: '연결부가 판마다 인원을 못 바꿈(load 없음)' });
  const bad = badArgs({ from, to, resolution, confirmRuns, retries });
  if (bad) return end('cannotStart', null, { outcome: 'notReady', why: bad });
  const bs = basisOf(adapter, scene, bundle.dir);   // 이 한계가 묶인 장면 조건 — 못 내면 판을 안 띄운다(찾아도 못 쓸 기록이 된다)
  if (bs.why) return end('cannotStart', null, { outcome: 'notReady', why: bs.why });
  record.basis = bs.basis;

  const at = load => { const st = { load, runs: [], verdict: null }; record.steps.push(st); return holdsAt({ adapter, bundle, scene, st, confirmRuns, retries, runRoot, root, gate, timeoutMs, measure, log }); };
  let r = await at(from);
  if (r.stop) return end(r.stop, null, r);
  if (r.verdict === 'fail') return end('belowFrom', null);
  let lo = from, hi = to, hiTried = false;
  while (hi - lo > Math.max(1, Math.ceil(lo * resolution))) {
    const mid = Math.floor((lo + hi) / 2);
    r = await at(mid);
    if (r.stop) return end(r.stop, lo, r);
    if (r.verdict === 'fail') { hi = mid; hiTried = true; record.fail_at = mid; } else lo = mid;
  }
  if (!hiTried) {   // 끝 인원은 아직 안 돌림 — 거기서도 버티면 범위를 잘못 준 것
    if (hi > lo) {
      r = await at(hi);
      if (r.stop) return end(r.stop, lo, r);
      if (r.verdict === 'fail') { record.fail_at = hi; return end('boundary', lo); }
    }
    return end('reachedTo', hi);
  }
  return end('boundary', lo);
}

// 여유 판 — 묶음 하나를 한계 × cfg.limit.headroomShare 인원으로(통과 · 실패만)
//   돌려주는 것 = { kind: held · failed · noLimit · <판정 못 함 갈래>, ok, complete, label, why, load, limit, share, fails, total, runs }
async function headroom({ adapter, bundle, scene, cfg, runRoot, root, gate = null, timeoutMs = null, measure = measureOne, log = () => {} }) {
  const share = cfg.limit.headroomShare;
  const la = loadAt(root, adapter, scene, share, bundle.dir);
  if (la.why) return { kind: 'noLimit', ok: false, complete: false, label: '쓸 한계 기록 없음', why: la.why, share, scene, runs: [] };
  log(`여유 판 — ${scene} · 한계 ${la.limit} × ${share} = ${la.load}${unitOf(adapter)}`);
  const st = { load: la.load, runs: [], verdict: null };
  const r = await holdsAt({ adapter, bundle, scene, st, confirmRuns: cfg.limit.confirmRuns, retries: cfg.compare.retriesPerSlot, runRoot, root, gate, timeoutMs, measure, log });
  const base = { load: la.load, limit: la.limit, share, scene, runs: st.runs, fails: st.fails === undefined ? null : st.fails, total: st.total === undefined ? null : st.total };
  if (r.stop) return Object.assign(base, { kind: r.stop, ok: false, complete: false, label: '판정 못 함', why: r.why });
  const ok = r.verdict !== 'fail';
  return Object.assign(base, { kind: ok ? 'held' : 'failed', ok, complete: true, label: ok ? '여유 유지' : '여유 줄어듦',
    why: ok ? null : `한계 ${la.limit}${unitOf(adapter)}의 ${Math.round(share * 100)}%(${la.load}${unitOf(adapter)})에서 ${st.total}판 중 ${st.fails}판 실패` });
}

module.exports = { limitCore, holdsAt, headroom, verdictOf, exitOfLimit, badArgs };
