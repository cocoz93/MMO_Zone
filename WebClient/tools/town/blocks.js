'use strict';
// 마을 막힌 칸 — tools/town/town0.js(집 자리) + 아래 바닥 표 → Run/bin/BlockTable.csv 의 마을(맵 0) 줄
//   실행: node tools/town/blocks.js          (WebClient 에서 · 크롬 필요 없음. build.js 가 끝에 같이 부른다)
//         node tools/town/blocks.js --check  (지금 town0.js 로 뽑은 줄과 표의 마을 줄이 다르면 실패 — 집을 옮기고 표 갱신을 잊은 것)
//   표의 다른 맵 줄과 머리 주석은 그대로 둔다 — 던전 바위 같은 줄은 손으로 적는다(표 머리 주석)
//   막는 것 = 집·가게는 지붕 맨 윗단만 빼고 바닥 자리 전부(아래 ROOF_SHOW) · 담·울타리 · 단단한 소품과 나무의 밑동(cut.py SOLID)
//   집 뒤로 지나가면 머리·어깨만 지붕 위로 보인다(웹이 발밑 y 로 깊이 정렬 · 나를 가리는 물건은 반투명 — live.html drawTownObject)
const fs = require('fs'), path = require('path');
const LAYOUT = require('./town0.js');
const CSV = path.join(__dirname, '..', '..', '..', 'Run', 'bin', 'BlockTable.csv');

// 집 그림마다 벽 아래 줄의 가로 구간 — 그림 기준점(가로 가운데 · 발밑 줄)에서 월드 칸. 그림의 벽 픽셀을 재서 적은 값(10-25)
//   한 그림에 구간이 둘이면 사이가 뚫린 것 — house_gate 는 가운데 대문으로 북쪽 큰길(town0.js 돌바닥 rect [28,-1,32,30])이 지나간다
const FOOTPRINT = {
  house_gate:     [[-10.95, -2.32], [2.2, 10.85]],    // 오른쪽 구간은 대문 오른쪽 돌기둥(흰 자갈 기둥)부터
  house_lshape:   [[-6.59, 7.05]],
  house_dormer:   [[-6.56, 6.75]],
  house_twostory: [[-3.59, 3.73]],
  house_annex:    [[-2.74, 2.88]],
  cottage_small:  [[-2.16, 2.11]],
};
// 11-18 새 가게·집 — 잘라 낸 그림의 아래 30% 줄 불투명 점 가로 범위를 cut.py 가 재서 src/objects/obj.json 의 span 에 적는다
//   (주막·ㄱ자 집은 아래 30% 에 몸채 기단까지 들어와 몸채 폭 전체가 막힌다 — ㄱ자 안마당은 지붕 앞이라 걷지 않는 곳)
const OBJ = require('./src/objects/obj.json');
for (const [name, o] of Object.entries(OBJ)) if (o.spans || o.span) FOOTPRINT[name] = o.spans || [o.span];   // spans = 가운데가 뚫린 것(마을 대문 — 양옆 담만)
const DEPTH = 3;   // 발밑 줄에서 위로 막는 칸 수 — 옛 집 그림(위 FOOTPRINT 손 표 · obj.json 에 없는 것)만 이 값
//   새 집(obj.json 에 span 만 있고 depth 없는 것) = 그림 높이 − ROOF_SHOW. 11-18 검수: 3칸이면 북쪽에서 지붕 밑으로 2~4.8칸 들어가
//   몸이 지붕에 통째로 묻히고 이름표만 떴다. 전사 키 2.44칸 − 1.5 ≈ 1칸 — 집 뒤에 서면 머리·어깨가 지붕 위로 보인다
const ROOF_SHOW = 1.5;
//   담·울타리·단단한 소품·나무는 obj.json 의 depth(칸)로 따로 — 가로 담 1칸 · 세로 담은 그림 길이만큼 · 소품은 밑동 1~2칸(cut.py 가 적는다)
const depthOf = name => { const o = OBJ[name]; if (!o) return DEPTH; return o.depth || o.foot / o.ppu - ROOF_SHOW; };

// 개울(11-18) — 칸 안 4×4 점 중 반 이상이 물이면 막는다(판정은 paint.js 와 같은 shapes.js) · 다리 자리(town0.js water.bridges)는 뚫는다
const { makeWater } = require('./shapes.js');
const inWater = makeWater(LAYOUT);
const BRIDGES = (LAYOUT.water && LAYOUT.water.bridges) || [];   // [x0, y0, x1, y1] 칸 번호(양끝 포함)
const onBridge = (cx, cy) => BRIDGES.some(([x0, y0, x1, y1]) => cx >= x0 && cx <= x1 && cy >= y0 && cy <= y1);
function waterRows() {
  if (!LAYOUT.water) return [];
  const N = Math.round(LAYOUT.cells * 1.5), wet = [];
  for (let cy = 0; cy < N; cy++) { wet.push([]); for (let cx = 0; cx < N; cx++) {
    let n = 0; for (let j = 0; j < 4; j++) for (let i = 0; i < 4; i++) n += inWater(cx + (i + 0.5) / 4, cy + (j + 0.5) / 4) ? 1 : 0;
    wet[cy].push(n >= 8 && !onBridge(cx, cy));
  } }
  // 줄마다 이어진 칸을 한 토막으로 → 바로 윗줄과 x 범위가 같으면 이어 붙여 네모 하나로
  const open = new Map(), rects = [];
  for (let cy = 0; cy < N; cy++) {
    const runs = []; for (let cx = 0; cx < N; cx++) if (wet[cy][cx]) { const s = cx; while (cx + 1 < N && wet[cy][cx + 1]) cx++; runs.push(`${s},${cx}`); }
    for (const [k, r] of open) if (!runs.includes(k)) { rects.push(r); open.delete(k); }
    for (const k of runs) { if (open.has(k)) open.get(k)[4] = cy; else { const [a, b] = k.split(',').map(Number); open.set(k, [LAYOUT.mapId, a, cy, b, cy]); } }
  }
  rects.push(...open.values());
  return rects.sort((p, q) => p[2] - q[2] || p[1] - q[1]).map(([m, x0, y0, x1, y1]) => [m, x0, y0, x1, y1, 'water']);
}

// 실수 구간 → 그 안에 칸 가운데가 드는 칸 번호(양끝 포함). 비면 null
const cellSpan = (a, b) => { const c0 = Math.ceil(a - 0.5), c1 = Math.floor(b - 0.5); return c0 <= c1 ? [c0, c1] : null; };

function townRows() {
  const rows = [];
  for (const [name, x, footY] of LAYOUT.objects) {
    const spans = FOOTPRINT[name]; if (!spans) continue;   // span 없는 것(풀·꽃·다리 등)은 안 막는다
    // 구간이 칸 가운데를 하나도 안 덮으면(허수아비 기둥처럼 1칸보다 좁은 것) 그 구간 가운데가 든 칸 하나를 막는다 — 안 그러면 막는 칸이 0 이 된다
    const span = (a, b) => cellSpan(a, b) || [Math.floor((a + b) / 2), Math.floor((a + b) / 2)];
    const ys = span(footY - depthOf(name), footY);
    for (const [a, b] of spans) { const xs = span(x + a, x + b); rows.push([LAYOUT.mapId, xs[0], ys[0], xs[1], ys[1], name]); }
  }
  // 맵 밖 칸은 잘라 낸다 — 가장자리 숲은 발을 맵 밖(y 85 등)에 두고 잎만 들이민다. 맵 밖 칸이 한 칸이라도 있으면 서버가 기동을 거부한다(BlockTable.cpp:64 · 11-18)
  const N = Math.round(LAYOUT.cells * 1.5), clip = v => Math.max(0, Math.min(N - 1, v));
  for (let i = rows.length - 1; i >= 0; i--) { const r = rows[i];
    if (r[3] < 0 || r[4] < 0 || r[1] > N - 1 || r[2] > N - 1) { rows.splice(i, 1); continue; }
    r[1] = clip(r[1]); r[2] = clip(r[2]); r[3] = clip(r[3]); r[4] = clip(r[4]); }
  rows.push(...waterRows());
  return rows.map(r => r.join(','));
}

const HEADER = [
  '# Blocked cells - design data, read once at startup (CBlockTable). Every build reads it (no toggle) - like MapTable.csv.',
  '#   One row = one blocked rectangle of cells on mapId. Nobody walks into a blocked cell (server CZone, web live.html, console GameClient).',
  '#   A cell is (floor(x), floor(y)). x0,y0,x1,y1 are cell numbers, both ends included, inside the map, x0 <= x1, y0 <= y1.',
  '#   The map edge is not in this table - it stays the old clamp (0..width-1).',
  '#   A map with any row must have a start area (MapTable.csv). Start areas, portals (both ends), NPCs and spawn regions',
  '#   must not touch a blocked cell - the server refuses to start otherwise.',
  '#   Map 0 (town) rows are written by WebClient/tools/town/blocks.js from town0.js - do not edit them by hand',
  '#   (blocks.js --check fails when they drift). Rows of other maps are hand-written and kept by blocks.js.',
  '#   note : free text (house sprite name for the town). No commas.',
  '#   The first cell must be a number - GameDataCsv treats a line whose first cell is not a number as the header.',
  'mapId,x0,y0,x1,y1,note',
];

const isRowOf = (line, mapId) => line.split(',')[0].trim() === String(mapId);
const readLines = () => fs.existsSync(CSV) ? fs.readFileSync(CSV, 'utf8').replace(/\r\n/g, '\n').replace(/\n$/, '').split('\n') : null;

const want = townRows();
const lines = readLines();
if (process.argv.includes('--check')) {
  const have = (lines || []).filter(l => isRowOf(l, LAYOUT.mapId));
  if (have.join('\n') !== want.join('\n')) {
    console.error(`!! BlockTable.csv 의 맵 ${LAYOUT.mapId} 줄이 town0.js 와 다르다 — node tools/town/blocks.js 로 다시 써라`);
    console.error('   표:', have.length, '줄 · town0.js:', want.length, '줄');
    process.exit(1);
  }
  console.log(`BlockTable.csv 맵 ${LAYOUT.mapId} ${want.length}줄 — town0.js 와 같음`);
} else {
  // 머리 주석·열 이름은 있던 것을 둔다(손으로 고친 설명을 지우지 않게) · 없으면 위 HEADER
  const keep = lines ? lines.filter(l => !isRowOf(l, LAYOUT.mapId)) : HEADER;
  fs.writeFileSync(CSV, [...keep, ...want].join('\r\n') + '\r\n');
  console.log(`BlockTable.csv 맵 ${LAYOUT.mapId} ${want.length}줄 씀 (다른 줄 ${keep.length} 그대로)`);
}
