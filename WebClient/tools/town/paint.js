'use strict';
// 마을 땅을 새 그림(흙·풀 무늬)으로 칠하는 가리개 만들기 — tools/town/town0.js(배치) + src/ground/(무늬) → assets/town_ground.js
//   실행: node tools/town/paint.js   (WebClient 에서 · node 만 있으면 된다 — 크롬·라이브러리 필요 없음)
//   무늬: src/ground/tex_dirt.png · tex_grass.png — 512점(16×16칸) 이음새 없이 반복되는 무늬.
//         만든 곳 = MyDocs/claude-plans/art-tone/pixellab/ground-3-20261118/make_big_tex.py (코덱스 바닥 시안 → 「3단계」 색 → 맵 1칸 32점으로 줄인 그림에서
//         풀·흙 조각 225개를 끝을 부드럽게 해 겹쳐 깖). 4×4칸 무늬는 큰 풀포기가 4칸마다 바둑판처럼 줄지어 버렸다(11-18)
//   크기: 맵 1칸 = 32점(전사 88점 그림이 1칸 36점이라 점 굵기가 거의 같다) → 마을 60칸 = 1920점
//   땅 종류: town0.js 의 ground(옛 LPC 지형 이름)를 town0.js 의 paint 표로 흙/풀 둘로 옮긴다 — 모양·층 순서(뒤 층이 위)는 그대로
//   경계: 모양 판정 자리를 잔잔한 물결(값 노이즈)만큼 밀고 모서리를 둥글린 선 + 흙 쪽 풀 가장자리 6점에 옅은 그늘
//         그 선 위에 시안의 진짜 경계 조각(풀잎이 흙 위로 덮인 그림)을 방향 맞춰 덮는다 — 무늬 둘을 선대로 오려 붙이기만 하면
//         경계에 풀잎 그림이 없어 잘린 자리가 보였다(11-18 사용자 「길 구불구불한 게 어색」 · 「왜 시안처럼은 안 되나」)
//         조각 원본: src/ground/edge_src.png(시안을 32점/칸으로 줄인 그림) · edge_src_mask.png(R 흙 비율 · G 쓰지 말 자리 = 잔돌·전사)
//           만든 곳 = MyDocs/claude-plans/art-tone/pixellab/ground-3-20261118/make_edge_src.py. 시안 광장이 타원이라 모든 방향의 경계가 있다
//   출력: window.TOWN_PAINT = { unit, shade, tex:{dirt, grass}, maps:{ [mapId]: { size, mask, edge } } }  (그림은 base64 PNG)
//         mask: R = 흙 255 / 풀 0 · G = 그늘 세기(0~255) — live.html townGround 가 무늬 둘을 깔고 이 가리개로 합친다
//         edge: 경계 조각을 덮은 투명 그림(경계 띠 밖은 투명) — 합친 땅 위에 그대로 얹는다
//         water(개울이 있을 때만 · 11-18): R 물 덮임 · G 어둡게 · B 밝게 — live.html 이 tex.water 무늬를 이 가리개로 얹는다(아래 「개울 가리개」)
const fs = require('fs'), path = require('path');
const png = require('../lpc/png.js');   // PNG 읽기·쓰기(의존 없음)
const SRC = path.join(__dirname, 'src', 'ground');
const ASSETS = path.join(__dirname, '..', '..', 'assets');
const LAYOUT = require('./town0.js');
const U = 1.5;                       // 옛 땅 한 칸 = 월드 1.5칸(build.js 와 같은 값) — 맵 크기 = cells × U
const PX = 32;                       // 월드 1칸 = 32점
const SHADE = 0.35;                  // 그늘이 가장 짙은 곳의 어두워짐(35%)
const SHADE_PX = 6;                  // 그늘 너비(점)
const WAVE = [[4, 0.35]];            // 경계 물결 [파장(칸), 최대 밀림(칸)] — 큰 굽이 하나. 11-18 첫 판 [[2.5,.45],[.9,.18],[.35,.08]] 은 중간 굽이·잔 톱니가 찢긴 종이 같았다
const ROUND_PX = 10;                 // 모서리 둥글리기 — 흙/풀을 이 반지름(점)으로 세 번 흐린 뒤 반을 기준으로 다시 가른다(톱니가 녹고 모서리가 둥글어짐). 0 = 안 함
const FRINGE = null;                 // 풀잎 끝 — [파장(점), 밀림(점)] 잔 무늬만큼 경계를 잘게 흔든다(시안의 풀잎이 흙 위로 삐죽 나온 결). null = 안 함
const EDGE = { r: 24, feather: 10, gap: 10, turn: 12, seed: 5 };   // 경계 조각 — 반지름 · 끝 부드럽게 · 조각 사이(점) · 방향 허용(도) · 난수 씨. null = 안 함
//   반지름 24 = 시안의 풀잎 삐죽임(경계에서 10~15점)을 다 담는 크기 · 사이 10 이면 조각 한가운데(반지름 14 안)가 경계 띠를 빈틈없이 덮어 이음매는 풀끼리·흙끼리만 섞인다
// 개울(11-18): 물 = town0.js water.shapes(물결 판정은 shapes.js — blocks.js 의 막힌 칸과 같은 판정) · 둑 = 물을 BANK 칸 넓힌 자리는 흙
//   물 그림은 땅과 따로 가리개(water)로 내고 live.html 이 합칠 때 물 무늬(src/ground/tex_water.png)를 깐다
//   가리개 water: R = 물 덮임(0~255, 물가 1점 부드럽게) · G = 어둡게(물 안쪽 둑 그늘 + 물 밖 젖은 흙) · B = 밝게(물가 물살 한 줄)
const BANK = 0.9;                    // 둑 너비(칸) — 풀과 물 사이 흙 띠. 0 이면 풀이 물에 바로 닿는다
const WATER_SHADE = { inPx: 12, inMax: 0.45, wetPx: 6, wetMax: 0.35, rimPx: 2, rimMax: 0.14 };   // 둑 그늘(물 안 12점, 최대 45%) · 젖은 흙(물 밖 6점) · 물살 띠(물가 2점)
//   11-18 첫 판 rimMax 0.45 는 물가에 옅은 선이 그어진 것처럼 보였다(확대 캡처) → 물살 띠는 옅게, 둑 그늘을 진하게
const { fail, inShape, vnoise, makeWave, makeWater } = require('./shapes.js');

// ---- 흙/풀 판정 ----
const paint = LAYOUT.paint || fail('town0.js 에 paint 표가 없다');
const kindOf = name => paint[name] || fail(`paint 표에 없는 지형 이름: ${name}`);
const layers = LAYOUT.ground.layers.map(L => ({ dirt: kindOf(L.terrain) === 'dirt', shapes: L.shapes }));
const baseDirt = kindOf(LAYOUT.ground.base) === 'dirt';
const inWater = makeWater(LAYOUT), hasWater = !!(LAYOUT.water && LAYOUT.water.shapes.length);
function isDirt(x, y) {
  let d = baseDirt;
  for (const L of layers) if (L.shapes.some(s => inShape(s, x, y))) d = L.dirt;   // 뒤 층이 위
  return d || (hasWater && inWater(x, y, BANK));   // 개울 둑은 흙(물 그림이 그 위를 덮는다)
}

// ---- 경계 물결 ----
const wave = makeWave(WAVE);

// ---- 가리개 칠하기 ----
const S = Math.round(LAYOUT.cells * U * PX);
const dirt = new Uint8Array(S * S);
for (let py = 0; py < S; py++) for (let px = 0; px < S; px++) {
  const x = (px + 0.5) / PX, y = (py + 0.5) / PX;
  dirt[py * S + px] = isDirt(x + wave(x, y, 1), y + wave(x, y, 2)) ? 1 : 0;
}
// 상자 흐림 세 번(가로·세로) — 가장자리는 끝 값 되풀이. f 를 고쳐 돌려준다
function blur3(f, W, H, r) {
  const t = new Float32Array(W * H), n = 2 * r + 1;
  const pass = (src, dst, len, lines, step, stride) => {
    for (let k = 0; k < lines; k++) {
      const at = i => src[k * stride + Math.min(len - 1, Math.max(0, i)) * step];
      let s = 0; for (let i = -r; i <= r; i++) s += at(i);
      for (let i = 0; i < len; i++) { dst[k * stride + i * step] = s / n; s += at(i + r + 1) - at(i - r); }
    }
  };
  for (let p = 0; p < 3; p++) { pass(f, t, W, H, 1, W); pass(t, f, H, W, W, 1); }
  return f;
}
if (ROUND_PX || FRINGE) {
  const f = Float32Array.from(dirt);
  if (ROUND_PX) blur3(f, S, S, ROUND_PX);
  const [len, amp] = FRINGE || [1, 0];
  for (let py = 0; py < S; py++) for (let px = 0; px < S; px++) {
    const qx = Math.min(S - 1, Math.max(0, Math.round(px + amp * vnoise(px / len, py / len, 3))));
    const qy = Math.min(S - 1, Math.max(0, Math.round(py + amp * vnoise(px / len, py / len, 4))));
    dirt[py * S + px] = f[qy * S + qx] >= 0.5 ? 1 : 0;
  }
}
// 그늘 — 흙 점에서 가장 가까운 풀 점까지 거리(3·4 모따기 거리, 두 번 훑기)
const INF = 1 << 20, dist = new Int32Array(S * S);
for (let i = 0; i < S * S; i++) dist[i] = dirt[i] ? INF : 0;
for (let y = 0; y < S; y++) for (let x = 0; x < S; x++) { const i = y * S + x; if (!dist[i]) continue; let d = dist[i];
  if (x > 0) d = Math.min(d, dist[i - 1] + 3); if (y > 0) { d = Math.min(d, dist[i - S] + 3); if (x > 0) d = Math.min(d, dist[i - S - 1] + 4); if (x < S - 1) d = Math.min(d, dist[i - S + 1] + 4); } dist[i] = d; }
for (let y = S - 1; y >= 0; y--) for (let x = S - 1; x >= 0; x--) { const i = y * S + x; if (!dist[i]) continue; let d = dist[i];
  if (x < S - 1) d = Math.min(d, dist[i + 1] + 3); if (y < S - 1) { d = Math.min(d, dist[i + S] + 3); if (x < S - 1) d = Math.min(d, dist[i + S + 1] + 4); if (x > 0) d = Math.min(d, dist[i + S - 1] + 4); } dist[i] = d; }
const rgba = Buffer.alloc(S * S * 4); let nd = 0;
for (let i = 0; i < S * S; i++) {
  rgba[i * 4] = dirt[i] ? 255 : 0; rgba[i * 4 + 3] = 255; nd += dirt[i];
  const d = dist[i] / 3;           // 점 단위
  if (dirt[i] && d <= SHADE_PX) rgba[i * 4 + 1] = Math.round(255 * Math.pow(1 - (d - 1) / SHADE_PX, 1.5));
}
const mask = png.encode({ w: S, h: S, data: rgba });

// ---- 경계 조각 덮기 ----
// 경계 점 = 흐린 흙 비율이 0.5 이상인 점 중 상하좌우에 0.5 아래가 있는 점. 방향 = 흙 쪽(흐린 값이 커지는 쪽)
function edgePoints(f, W, H) {
  const out = [];
  for (let y = 1; y < H - 1; y++) for (let x = 1; x < W - 1; x++) {
    const i = y * W + x; if (f[i] < 0.5) continue;
    if (f[i - 1] >= 0.5 && f[i + 1] >= 0.5 && f[i - W] >= 0.5 && f[i + W] >= 0.5) continue;
    out.push([x, y, Math.atan2(f[i + W] - f[i - W], f[i + 1] - f[i - 1])]);
  }
  return out;
}
const seeded = s => () => { s = (s + 0x6d2b79f5) | 0; let t = Math.imul(s ^ (s >>> 15), 1 | s); t ^= t + Math.imul(t ^ (t >>> 7), 61 | t); return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
let edge = null, nStamp = 0, nSrc = 0;
if (EDGE) {
  const { r, feather, gap, turn } = EDGE, rand = seeded(EDGE.seed), BINS = 36;
  const si = png.decode(fs.readFileSync(path.join(SRC, 'edge_src.png'))), sm = png.decode(fs.readFileSync(path.join(SRC, 'edge_src_mask.png')));
  const W = si.w, H = si.h;
  if (sm.w !== W || sm.h !== H) fail('edge_src 그림·가리개 크기가 다르다');
  // 쓰지 말 자리(G)의 누적합 — 조각 네모 안에 하나라도 있으면 그 원본 자리는 안 쓴다
  const ii = new Int32Array((W + 1) * (H + 1));
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++)
    ii[(y + 1) * (W + 1) + x + 1] = (sm.data[(y * W + x) * 4 + 1] > 127) + ii[y * (W + 1) + x + 1] + ii[(y + 1) * (W + 1) + x] - ii[y * (W + 1) + x];
  const badIn = (x0, y0, x1, y1) => ii[y1 * (W + 1) + x1] - ii[y0 * (W + 1) + x1] - ii[y1 * (W + 1) + x0] + ii[y0 * (W + 1) + x0] > 0;
  const sf = new Float32Array(W * H); for (let i = 0; i < W * H; i++) sf[i] = sm.data[i * 4] / 255;
  const bins = Array.from({ length: BINS }, () => []);
  const binOf = a => ((Math.round(a / (2 * Math.PI) * BINS) % BINS) + BINS) % BINS;
  for (const [x, y, a] of edgePoints(blur3(sf, W, H, 5), W, H)) {
    if (x < r || y < r || x + r >= W || y + r >= H || badIn(x - r, y - r, x + r + 1, y + r + 1)) continue;
    bins[binOf(a)].push([x, y]); nSrc++;
  }
  const span = Math.ceil(turn / (360 / BINS));
  const empty = bins.map((b, k) => b.length ? null : k * (360 / BINS)).filter(v => v !== null);
  // 맵 쪽 경계 점 — 섞은 뒤 서로 gap 안에 든 점은 버린다(격자로 이웃만 본다)
  const tf = new Float32Array(S * S); for (let i = 0; i < S * S; i++) tf[i] = dirt[i];
  const pts = edgePoints(blur3(tf, S, S, 5), S, S);
  for (let i = pts.length - 1; i > 0; i--) { const j = Math.floor(rand() * (i + 1)); [pts[i], pts[j]] = [pts[j], pts[i]]; }
  const G = Math.ceil(S / gap), grid = new Map(), keep = [];
  for (const p of pts) {
    const gx = Math.floor(p[0] / gap), gy = Math.floor(p[1] / gap); let ok = true;
    for (let dy = -1; dy <= 1 && ok; dy++) for (let dx = -1; dx <= 1 && ok; dx++)
      for (const q of grid.get((gy + dy) * G + gx + dx) || []) if (Math.hypot(q[0] - p[0], q[1] - p[1]) < gap) { ok = false; break; }
    if (!ok) continue;
    const k = gy * G + gx; if (!grid.has(k)) grid.set(k, []); grid.get(k).push(p); keep.push(p);
  }
  // 덮기 — 나중 조각이 위(겹친 곳은 위에 얹기 합성 · 색은 투명도를 곱해 쌓는다)
  const C = new Float32Array(S * S * 3), A = new Float32Array(S * S);
  let miss = 0;
  for (const [tx, ty, a] of keep) {
    const b0 = binOf(a), pool = [];
    for (let d = -span; d <= span; d++) pool.push(...bins[(b0 + d + BINS) % BINS]);
    if (!pool.length) { miss++; continue; }
    const [sx, sy] = pool[Math.floor(rand() * pool.length)]; nStamp++;
    for (let dy = -r; dy <= r; dy++) {
      const y = ty + dy; if (y < 0 || y >= S) continue;
      for (let dx = -r; dx <= r; dx++) {
        const x = tx + dx, d = Math.hypot(dx, dy); if (x < 0 || x >= S || d >= r) continue;
        let w = Math.min(1, (r - d) / feather); w = w * w * (3 - 2 * w);
        const t = y * S + x, s = ((sy + dy) * W + sx + dx) * 4;
        for (let c = 0; c < 3; c++) C[t * 3 + c] = C[t * 3 + c] * (1 - w) + si.data[s + c] * w;
        A[t] = A[t] * (1 - w) + w;
      }
    }
  }
  const e = Buffer.alloc(S * S * 4);
  for (let t = 0; t < S * S; t++) if (A[t] > 0.004) {
    for (let c = 0; c < 3; c++) e[t * 4 + c] = Math.round(C[t * 3 + c] / A[t]);
    e[t * 4 + 3] = Math.round(A[t] * 255);
  }
  edge = png.encode({ w: S, h: S, data: e });
  if (empty.length) console.log(`  원본에 경계가 없는 방향 ${empty.join('·')}° — 옆 방향 ${turn}° 안에서 빌려 씀`);
  if (miss) fail(`방향이 맞는 원본 조각이 없는 경계 점 ${miss}개 — turn 을 넓히거나 원본을 늘릴 것`);
}

// ---- 개울 가리개 ----
// 3·4 모따기 거리(두 번 훑기) — on 인 점에서 가장 가까운 off 점까지(3 = 1점). off 점은 0
function dist34(on) {
  const d = new Int32Array(S * S);
  for (let i = 0; i < S * S; i++) d[i] = on[i] ? INF : 0;
  for (let y = 0; y < S; y++) for (let x = 0; x < S; x++) { const i = y * S + x; if (!d[i]) continue; let v = d[i];
    if (x > 0) v = Math.min(v, d[i - 1] + 3); if (y > 0) { v = Math.min(v, d[i - S] + 3); if (x > 0) v = Math.min(v, d[i - S - 1] + 4); if (x < S - 1) v = Math.min(v, d[i - S + 1] + 4); } d[i] = v; }
  for (let y = S - 1; y >= 0; y--) for (let x = S - 1; x >= 0; x--) { const i = y * S + x; if (!d[i]) continue; let v = d[i];
    if (x < S - 1) v = Math.min(v, d[i + 1] + 3); if (y < S - 1) { v = Math.min(v, d[i + S] + 3); if (x < S - 1) v = Math.min(v, d[i + S + 1] + 4); if (x > 0) v = Math.min(v, d[i + S - 1] + 4); } d[i] = v; }
  return d;
}
let water = null, nWater = 0;
if (hasWater) {
  const wf = new Float32Array(S * S);
  for (let py = 0; py < S; py++) for (let px = 0; px < S; px++) wf[py * S + px] = inWater((px + 0.5) / PX, (py + 0.5) / PX) ? 1 : 0;
  if (ROUND_PX) blur3(wf, S, S, ROUND_PX >> 1);   // 물가 모서리도 둥글게(흙보다 덜)
  const on = new Uint8Array(S * S), off = new Uint8Array(S * S);
  for (let i = 0; i < S * S; i++) { on[i] = wf[i] >= 0.5 ? 1 : 0; off[i] = 1 - on[i]; nWater += on[i]; }
  const dIn = dist34(on), dOut = dist34(off), W = WATER_SHADE, w = Buffer.alloc(S * S * 4);
  const ramp = (d, n, max) => d <= n ? max * Math.pow(1 - (d - 1) / n, 1.2) : 0;
  for (let i = 0; i < S * S; i++) {
    let r = 0, g = 0, b = 0;
    if (on[i]) {
      const d = dIn[i] / 3; r = d <= 1 ? 170 : 255;
      g = ramp(d, W.inPx, W.inMax); if (d >= 2 && d < 2 + W.rimPx) b = W.rimMax;
    } else g = ramp(dOut[i] / 3, W.wetPx, W.wetMax);
    w[i * 4] = r; w[i * 4 + 1] = Math.round(g * 255); w[i * 4 + 2] = Math.round(b * 255); w[i * 4 + 3] = 255;
  }
  water = png.encode({ w: S, h: S, data: w });
  if (!fs.existsSync(path.join(SRC, 'tex_water.png'))) fail('town0.js 에 개울이 있는데 src/ground/tex_water.png 가 없다');
}
const b64 = f => fs.readFileSync(path.join(SRC, f)).toString('base64');
const OUT = {
  unit: PX, shade: SHADE,
  tex: { dirt: b64('tex_dirt.png'), grass: b64('tex_grass.png'), ...(water ? { water: b64('tex_water.png') } : {}) },
  maps: { [LAYOUT.mapId]: { size: S, mask: mask.toString('base64'), ...(edge ? { edge: edge.toString('base64') } : {}), ...(water ? { water: water.toString('base64') } : {}) } },
};
const header = '// 만든 것: node tools/town/paint.js — 손으로 고치지 말 것(배치는 tools/town/town0.js, 무늬는 tools/town/src/ground/)\n';
fs.writeFileSync(path.join(ASSETS, 'town_ground.js'), header + 'window.TOWN_PAINT=' + JSON.stringify(OUT) + ';\n');
console.log(`맵 ${LAYOUT.mapId}: ${S}×${S}점 · 흙 ${(nd / (S * S) * 100).toFixed(1)}% · 가리개 PNG ${(mask.length / 1024).toFixed(0)}KB${edge ? ` · 경계 조각 ${nStamp}개(원본 자리 ${nSrc}) ${(edge.length / 1024).toFixed(0)}KB` : ''}${water ? ` · 물 ${(nWater / (S * S) * 100).toFixed(1)}% 가리개 ${(water.length / 1024).toFixed(0)}KB` : ''} · town_ground.js ${(fs.statSync(path.join(ASSETS, 'town_ground.js')).size / 1024).toFixed(0)}KB`);
