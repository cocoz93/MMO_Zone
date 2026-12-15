'use strict';
// 판정기(플랜 4.2 · 4.3 · 4.4) — 숫자만 본다. 프로세스 · 파일 · 서버를 모른다(교대 비교 묶음이 값을 넣고 결과를 적는다)
//   쌍 = { old, new } 한 지표의 두 판 값 · 이득(gain, %) = 새 것이 나은 몫 — 낮을수록 좋은 지표면 (옛 − 새) ÷ 옛 × 100. 양수면 새 것이 나음
//   흔들림 쌍 = { front, back } 같은 실행 묶음끼리 잰 쌍의 앞 판 · 뒤 판 값 그대로(어느 판이 높았는지가 살아 있게)
//   판정 여섯 갈래(값을 돌려주는 함수 하나) — faster 빨라짐 · slower 느려짐 · noDiff 차이 없음 · secondarySlower 보조 지표 느려짐 · unreadable 못 읽음 · insufficient 근거 부족
//   문턱은 적어 넣지 않고 판정 함수를 그대로 다시 돌리는 모의로 센다 — 모의가 쓰는 「몫(margin)」 함수가 판정 함수가 쓰는 바로 그 함수다
const LABEL = { faster: '빨라짐', slower: '느려짐', noDiff: '차이 없음', secondarySlower: '보조 지표 느려짐', unreadable: '못 읽음', insufficient: '근거 부족', rejected: '다른 장면 느려짐', ok: '안 짐' };
const ORDER = ['옛새', '새옛', '새옛', '옛새'];

// 판정에 쓸 수 있는 값 — 수이고 0 보다 커야 한다. 0 은 「못 읽음」이다(0 이 되면 빨라짐으로 읽힌다 — 기록 load_compare.ps1:220 · 가정: 비용 지표는 0 이 될 수 없다)
const readable = v => typeof v === 'number' && Number.isFinite(v) && v > 0;
const gainOf = (oldV, newV, better = 'lower') => (better === 'higher' ? (newV - oldV) / oldV * 100 : (oldV - newV) / oldV * 100);
const gains = (pairs, better = 'lower') => pairs.map(p => gainOf(p.old, p.new, better));
const need = n => Math.floor(n / 2) + 1;   // 「절반 넘는」 쌍 수 — N=4 면 3

// 몫 — 「절반 넘는 쌍의 차가 T 이상」 ⇔ (절반 넘는 번째로 큰 차) ≥ T. 방향 조건을 못 넘으면 -Infinity(어떤 T 에도 안 걸림)
//   fasterMargin: 모든 쌍에서 새 것이 나음(이득 > 0) + 큰 쪽에서 need 번째 이득
//   slowerMargin: 모든 쌍에서 새 것이 못함(이득 < 0) + 큰 쪽에서 need 번째 손해
//   worseMargin : 방향 조건 없이 큰 쪽에서 need 번째 손해(다른 장면 · 보조 지표 — 지는 쪽은 의심만으로 막는다 · 4.4)
function kth(arr, k) { const s = Float64Array.from(arr).sort(); return s[s.length - k]; }
function fasterMargin(g) { for (const x of g) if (!(x > 0)) return -Infinity; return kth(g, need(g.length)); }
function slowerMargin(g) { for (const x of g) if (!(x < 0)) return -Infinity; return kth(g.map(x => -x), need(g.length)); }
function worseMargin(g) { return kth(g.map(x => -x), need(g.length)); }
const median = a => { const s = [...a].sort((x, y) => x - y), n = s.length; return n ? (n % 2 ? s[(n - 1) / 2] : (s[n / 2 - 1] + s[n / 2]) / 2) : null; };

// 고친 장면 판정 — primary/secondary = { pairs:[{old,new}], better } · T = 채택 문턱 · S2 = 보조 지표 느려짐 문턱 · noisePairs = 흔들림 표본 쌍 수
function verdict({ primary, secondary = null, T, S2 = null, noisePairs, minNoisePairs = 20 }) {
  const out = (kind, extra = {}) => Object.assign({ kind, label: LABEL[kind] }, extra);
  if (!(noisePairs >= minNoisePairs)) return out('insufficient', { why: `흔들림 표본 ${noisePairs || 0}쌍 — ${minNoisePairs}쌍 이상이어야 판정함(noise 부터)` });
  const bad = (m, name) => (!m || !Array.isArray(m.pairs) || !m.pairs.length ? [`${name} 쌍이 없음`] : m.pairs.flatMap((p, i) => [['old', p.old], ['new', p.new]].filter(([, v]) => !readable(v)).map(([k, v]) => `${name} ${i + 1}쌍 ${k} = ${v}`)));
  const ub = [...bad(primary, '판정 지표'), ...(secondary ? bad(secondary, '보조 지표') : [])];
  if (ub.length) return out('unreadable', { why: '값이 비었거나 0 — ' + ub.join(' · ') });
  if (!(T > 0)) return out('insufficient', { why: `채택 문턱이 없음(${T})` });
  const g = gains(primary.pairs, primary.better);
  const fm = fasterMargin(g), sm = slowerMargin(g);
  const base = { gains: g, median_gain: median(g), margin_faster: fm, margin_slower: sm, T };
  if (fm >= T) {
    if (secondary) {
      if (!(S2 > 0)) return out('insufficient', Object.assign(base, { why: `보조 지표 느려짐 문턱이 없음(${S2})` }));
      const g2 = gains(secondary.pairs, secondary.better), wm = worseMargin(g2);
      Object.assign(base, { secondary_gains: g2, secondary_margin_worse: wm, S2 });
      if (wm >= S2) return out('secondarySlower', Object.assign(base, { why: `보조 지표의 ${need(g2.length)}쌍 이상이 ${S2}% 이상 나빠짐 — 비용이 안 보이는 곳으로 옮겨 감` }));
    }
    return out('faster', base);
  }
  if (sm >= T) return out('slower', base);
  return out('noDiff', base);
}

// 다른 장면 판정 — 절반 넘는 쌍이 느려짐 문턱 S 이상 나빠지면 기각(방향이 전 쌍에서 같기를 요구하지 않음)
function otherSceneVerdict({ metric, S, noisePairs, minNoisePairs = 20 }) {
  const out = (kind, extra = {}) => Object.assign({ kind, label: LABEL[kind] }, extra);
  if (!(noisePairs >= minNoisePairs)) return out('insufficient', { why: `흔들림 표본 ${noisePairs || 0}쌍 — ${minNoisePairs}쌍 이상이어야 판정함` });
  const ub = !metric || !metric.pairs || !metric.pairs.length ? ['쌍이 없음'] : metric.pairs.flatMap((p, i) => [['old', p.old], ['new', p.new]].filter(([, v]) => !readable(v)).map(([k, v]) => `${i + 1}쌍 ${k} = ${v}`));
  if (ub.length) return out('unreadable', { why: '값이 비었거나 0 — ' + ub.join(' · ') });
  const g = gains(metric.pairs, metric.better), wm = worseMargin(g);
  return out(wm >= S ? 'rejected' : 'ok', { gains: g, median_gain: median(g), margin_worse: wm, S });
}

// ── 모의(4.3) — 씨앗 고정 난수. 흔들림 표본에서 쌍 N개를 다시 넣으며 뽑고, 순서 배정을 입혀(옛새 → 옛 = 앞 · 새옛 → 새 = 앞) 몫 함수에 넣는다
function rng(seed) {
  let a = seed >>> 0 || 1;
  return () => { a = (a + 0x6D2B79F5) >>> 0; let t = a; t = Math.imul(t ^ (t >>> 15), t | 1); t ^= t + Math.imul(t ^ (t >>> 7), t | 61); return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
}
function orderOf(n, order = ORDER) { return Array.from({ length: n }, (_, i) => order[i % order.length]); }
// 모의 몫 R 개(오름차순) — kind = 'faster'(채택 문턱) · 'worse'(느려짐 문턱)
function simulate(noise, { N = 4, order = ORDER, R = 200000, seed = 1, better = 'lower', kind = 'faster' } = {}) {
  const n = noise.length, ord = orderOf(N, order), rand = rng(seed);
  const margin = kind === 'faster' ? fasterMargin : kind === 'slower' ? slowerMargin : worseMargin;
  const out = new Float64Array(R), g = new Array(N);
  for (let r = 0; r < R; r++) {
    for (let i = 0; i < N; i++) {
      const p = noise[Math.floor(rand() * n)];
      const oldV = ord[i] === '옛새' ? p.front : p.back, newV = ord[i] === '옛새' ? p.back : p.front;
      g[i] = gainOf(oldV, newV, better);
    }
    out[r] = margin(g);
  }
  return out.sort();
}
// 오름차순 몫에서 T 이상인 몫의 비율
function rateAt(sorted, T) {
  let lo = 0, hi = sorted.length;
  while (lo < hi) { const m = (lo + hi) >> 1; if (sorted[m] >= T) hi = m; else lo = m + 1; }
  return (sorted.length - lo) / sorted.length;
}
// 0.5% 단위 · 하한 1% 의 격자에서 비율이 목표 이하인 가장 작은 값
function gridSearch(fn, { stepPct = 0.5, floorPct = 1, target = 0.03, maxPct = 1000 } = {}) {
  for (let k = 0; ; k++) {
    const T = +(floorPct + k * stepPct).toFixed(6);
    if (T > maxPct) return { T: null, rate: null };
    const r = fn(T);
    if (r <= target) return { T, rate: r };
  }
}

// ── 대조식(대칭 가정) · 이항 상한
function choose(n, k) { let c = 1; for (let i = 1; i <= k; i++) c = c * (n - k + i) / i; return c; }
// p(T) = (1/2)^N × Σ_{k=⌊N/2⌋+1..N} C(N,k) q^k (1−q)^(N−k)
function refFormula(N, q) { let s = 0; for (let k = need(N); k <= N; k++) s += choose(N, k) * q ** k * (1 - q) ** (N - k); return s / 2 ** N; }
// 다른 장면 · 보조 지표 — q 자리에 q/2, 앞의 (1/2)^N 없이
function refSlow(N, q) { const h = q / 2; let s = 0; for (let k = need(N); k <= N; k++) s += choose(N, k) * h ** k * (1 - h) ** (N - k); return s; }
function binomCdf(k, n, p) { let s = 0; for (let i = 0; i <= k; i++) s += choose(n, i) * p ** i * (1 - p) ** (n - i); return s; }
// 클로퍼–피어슨 한쪽 상한 — P(X ≤ k | n, p) = 1 − conf 인 p(이분법)
function clopperPearsonUpper(k, n, conf = 0.95) {
  if (k >= n) return 1;
  let lo = k / n, hi = 1;
  for (let i = 0; i < 100; i++) { const m = (lo + hi) / 2; if (binomCdf(k, n, m) > 1 - conf) lo = m; else hi = m; }
  return (lo + hi) / 2;
}
// 흔들림 쌍 하나의 차(%) — 앞 판 기준 (뒤 − 앞) ÷ 앞 × 100
const noiseD = p => (p.back - p.front) / p.front * 100;

// 문턱 셋 — 흔들림 표본(판정 지표 · 보조 지표)에서 채택 문턱 T · 다른 장면 느려짐 문턱 S · 보조 지표 느려짐 문턱 S2
//   cfg = config().judge + { N, order } · 표본 값이 하나라도 못 읽으면 { ok:false }
function thresholds({ primary, secondary = null, better = 'lower', secBetter = 'lower', N = 4, order = ORDER, cfg }) {
  const bad = [...(primary || []), ...(secondary || [])].filter(p => !readable(p.front) || !readable(p.back));
  if (!primary || !primary.length || bad.length) return { ok: false, why: `흔들림 표본에 못 읽은 값 ${bad.length}개 · 쌍 ${primary ? primary.length : 0}` };
  const grid = { stepPct: cfg.stepPct, floorPct: cfg.floorPct, target: cfg.falseAdoptTarget };
  const one = (pairs, b, kind, ref) => {
    const sorted = simulate(pairs, { N, order, R: cfg.resamples, seed: cfg.seed, better: b, kind });
    const { T, rate } = gridSearch(x => rateAt(sorted, x), grid);
    const n = pairs.length, k = pairs.filter(p => Math.abs(noiseD(p)) >= T).length, q = k / n;
    const qUp = clopperPearsonUpper(k, n, cfg.upperConf);
    return { value: T, rate, ref: ref(N, q), upper: ref(N, qUp), q, q_upper: qUp, k, n };
  };
  const out = { ok: true, N, order: orderOf(N, order), resamples: cfg.resamples, seed: cfg.seed, target: cfg.falseAdoptTarget, pairs: primary.length };
  out.T = one(primary, better, 'faster', refFormula);
  out.S = one(primary, better, 'worse', refSlow);
  if (secondary && secondary.length) out.S2 = one(secondary, secBetter, 'worse', refSlow);
  return out;
}

module.exports = {
  LABEL, ORDER, readable, gainOf, gains, need, fasterMargin, slowerMargin, worseMargin, median, verdict, otherSceneVerdict,
  rng, orderOf, simulate, rateAt, gridSearch, choose, refFormula, refSlow, binomCdf, clopperPearsonUpper, noiseD, thresholds,
};
