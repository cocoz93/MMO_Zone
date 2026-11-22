'use strict';
// 마을 땅 모양 판정 — paint.js(땅 그림)와 blocks.js(서버 막힌 칸)가 같이 쓴다. 둘이 다른 판정을 쓰면 그림의 물과 막힌 칸이 어긋난다(11-18 개울)
//   모양 = { ell:[중심x, 중심y, 반지름x, 반지름y] } · { rect:[x0, y0, x1, y1] } · { seg:[x0, y0, x1, y1, 반지름] }(굵은 선분) — 좌표는 월드 칸
const fail = (...a) => { console.error('!!', ...a); process.exit(1); };

function segDist([x0, y0, x1, y1], x, y) {
  const dx = x1 - x0, dy = y1 - y0, L = dx * dx + dy * dy, t = L ? Math.max(0, Math.min(1, ((x - x0) * dx + (y - y0) * dy) / L)) : 0;
  return Math.hypot(x - (x0 + t * dx), y - (y0 + t * dy));
}
// grow = 모양을 사방으로 그만큼(칸) 넓혀 판정 — 개울 둑(물 둘레 흙)을 따로 적지 않으려고
const inShape = (s, x, y, grow = 0) =>
  s.ell ? ((x - s.ell[0]) / (s.ell[2] + grow)) ** 2 + ((y - s.ell[1]) / (s.ell[3] + grow)) ** 2 <= 1 :
  s.rect ? x >= s.rect[0] - grow && x <= s.rect[2] + grow && y >= s.rect[1] - grow && y <= s.rect[3] + grow :
  s.seg ? segDist(s.seg, x, y) <= s.seg[4] + grow : fail('모양을 모른다', JSON.stringify(s));

// 경계 물결 — 값 노이즈(격자 꼭짓점 난수를 부드럽게 잇기)
const rnd = (i, j, s) => { let h = Math.imul(i, 374761393) ^ Math.imul(j, 668265263) ^ Math.imul(s, 1442695041); h = Math.imul(h ^ (h >>> 13), 1274126177); return ((h ^ (h >>> 16)) >>> 0) / 4294967296; };
const sm = t => t * t * (3 - 2 * t);
function vnoise(x, y, s) {           // -1 ~ 1
  const i = Math.floor(x), j = Math.floor(y), fx = sm(x - i), fy = sm(y - j);
  const a = rnd(i, j, s), b = rnd(i + 1, j, s), c = rnd(i, j + 1, s), d = rnd(i + 1, j + 1, s);
  return ((a + (b - a) * fx) * (1 - fy) + (c + (d - c) * fx) * fy) * 2 - 1;
}
// waves = [[파장(칸), 최대 밀림(칸)], …] → (x, y, 씨) 를 받아 밀림(칸)을 돌려주는 함수
const makeWave = waves => (x, y, s) => waves.reduce((acc, [len, amp], k) => acc + amp * vnoise(x / len, y / len, s * 7 + k), 0);

// 개울 — town0.js 의 water.shapes 안이면 물. 판정 자리를 WATER_WAVE 만큼 밀어 물가가 곧은 선이 안 되게
const WATER_WAVE = [[6, 0.55], [2.2, 0.18]];   // 11-18 첫 판 [[3, 0.3]] 은 물가가 거의 곧아 수로처럼 보였다 → 큰 굽이 + 잔 굽이
const waterWave = makeWave(WATER_WAVE);
function makeWater(layout) {
  const shapes = (layout.water && layout.water.shapes) || [];
  return (x, y, grow = 0) => {
    if (!shapes.length) return false;
    const qx = x + waterWave(x, y, 11), qy = y + waterWave(x, y, 12);
    return shapes.some(s => inShape(s, qx, qy, grow));
  };
}
module.exports = { fail, segDist, inShape, vnoise, makeWave, makeWater };
