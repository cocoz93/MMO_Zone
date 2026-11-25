'use strict';
// 사냥터 맵 배치 — 맵 1·2·4~16(뱀굴 · 들판 · 숲 · 동굴 · 폐허 × 3층)의 물건 자리 · 몬스터 빈터 · 길 · 바닥 가리개를 씨앗 값으로 만든다
//   build.js 가 부른다(따로 돌리지 않는다). 같은 표(Run/bin)·같은 씨앗이면 같은 결과 — build.js --check 가 표의 사냥터 줄과 대조한다
//   한 층의 짜임(11-23 조각 5-c)
//     길   — 그 맵의 포털을 y 순서로 잇는 굽은 선. 반경 WALK_R 칸은 막는 물건을 두지 않는다(포털 사이를 늘 걸어갈 수 있게)
//     빈터 — 길 양옆 세 줄 × 둘 = 여섯 네모. 몬스터 구역(SpawnRegion.csv)이 여기다 — 서버가 「몬스터 구역이 막힌 칸에 닿으면」 기동을 거부해서
//            (BlockTable.cpp CheckSpawnRegions) 막는 물건은 빈터 밖에만 둔다. 빈터마다 길로 나가는 샛길(반경 SPUR_R)
//     물건 — 가장자리(나무 줄 · 벽 줄) → 표지(그 사냥터 고유 물건 하나씩) → 장애물(값 노이즈가 높은 곳에 무리 지어) → 안 막는 잔물건
//     바닥 — 바탕 무늬 + 덧 무늬(길 · 샛길 · 얼룩). 가리개 = 칸당 MASK_PX 점 회색 값(128 = 경계 · 1칸 = 32 단계) — 웹이 늘려 128 로 가른다
//   맵 1·2(옛 뱀굴 1·2층)는 시험이 복도·구역 안 여러 자리를 쓴다(map 2 (40,43.5) · (10,10) 등 — 아래 TEST_SPOTS) →
//     막는 물건을 가장자리 띠(BAND 칸) 안에만 두고 몬스터 구역도 그대로 쓴다(빈터를 새로 안 만듦)
const OBJ = require('./src/objects/obj.json');

// 층마다 [사냥터, 층, 바탕 무늬, 덧 무늬] — 무늬 이름 = src/ground/<이름>.png · grass·dirt 는 마을 무늬(tools/town/src/ground/tex_*.png)
//   깊은 층일수록 B·C 판(플랜 0절 「바닥 A·B·C 섞어 씀」) · 들판은 무늬가 풀·흙 둘뿐이라 3층은 흙 얼룩을 늘린다(BLOBS)
const FLOORS = {
  1: ['snake', 1, 'snake_a', 'snake_b'], 2: ['snake', 2, 'snake_b', 'snake_a'], 4: ['snake', 3, 'snake_c', 'snake_a'],
  5: ['field', 1, 'grass', 'dirt'], 6: ['field', 2, 'grass', 'dirt'], 7: ['field', 3, 'grass', 'dirt'],
  8: ['forest', 1, 'forest_a', 'forest_b'], 9: ['forest', 2, 'forest_c', 'forest_b'], 10: ['forest', 3, 'forest_c', 'forest_b'],
  11: ['cave', 1, 'cave_b', 'cave_a'], 12: ['cave', 2, 'cave_a', 'cave_b'], 13: ['cave', 3, 'cave_c', 'cave_a'],
  14: ['ruins', 1, 'ruins_b', 'ruins_a'], 15: ['ruins', 2, 'ruins_c', 'ruins_a'], 16: ['ruins', 3, 'ruins_c', 'ruins_b'],
};
// 11-23 첫 사진: 덧 무늬가 바탕보다 훨씬 어두우면(폐허 2층 c 위 · 뱀굴 3층 b 위) 길이 아스팔트처럼 보였다 → 밝기가 가까운 짝으로 바꿈.
//   숲 3층은 c 위 a 가 거의 안 보여 길 안내가 안 됐다 → 숲은 세 층 다 흙길(b)
const KEEP_REGIONS = new Set([1, 2]);   // 몬스터 구역을 표 그대로 쓰는 맵(위 머리 주석)
const BAND = 5;                         // KEEP_REGIONS 맵에서 막는 물건을 둘 수 있는 가장자리 띠 — 구역이 5 칸부터라 그 바깥
// 시험이 캐릭터를 세우는 자리(11-23 grep — S4.enter·enter 의 맵 1·2·4 인자). 막힌 칸이면 안 되고 입구에서 걸어 닿아야 한다(build.js 가 BFS 로 확인)
const TEST_SPOTS = {
  1: [[60, 63], [60, 100], [30, 30]],
  2: [[10, 10], [40, 43.5], [41.5, 44], [40, 45.2], [44, 44], [43, 43], [40, 64], [40, 75.5], [41, 75.5], [39, 43], [41, 43]],   // 39·41 = s4_kill.js 40 + SIDES(-1·1)
  4: [[60, 110.5], [61, 110.5]],
};

// 사냥터마다 물건 — [이름, 무게]. border = 가장자리(tree = 나무 줄 · wall = 가로/세로 벽 줄) · spacing = 장애물 후보 간격(칸) ·
//   thresh = 장애물을 두는 노이즈 문턱(높을수록 드묾) · landmarks = 층마다 하나씩(길 옆) · blobs = 덧 무늬 얼룩 수(층 1·2·3)
//   cluster = 장애물 하나 옆에 더 붙이는 수(0~n, 무리 지어 보이게) · walls = 안쪽 벽 토막 수(벽 사냥터만 — 가로 2~4 장 또는 세로 2~3 장, 막히면 거기서 끊김 = 무너진 벽)
//   wallHung = 벽에 붙는 그림 [이름, 무게, 그림 윗변이 벽 발 줄보다 몇 칸 위] — 가로 벽 hangEvery 장마다 하나 꼴로 그 벽 밑 · 면에만(바닥 목록에 넣지 말 것)
//   hide = 놓기는 하되 그리지도 막지도 않는 그림(바람 플레이 메모 판정 11-26) — 목록에서 지우면 뽑기 순서가 밀려 그 사냥터 맵 셋이 통째로 다시 놓인다.
//          자리만 차지한 채(placed) 뒤 물건이 그대로 놓이니 맵에서 그 그림만 빠진다(빈 땅으로 남음)
//   11-23 첫 사진: 숲 밖(들판·뱀굴·동굴·폐허)은 120칸 맵에 작은 돌만 듬성듬성해 빈 땅으로 보였다 → 간격·문턱을 낮추고 무리·안쪽 벽을 더함
const ZONES = {
  field: {
    border: { kind: 'tree', names: [['f_tree', 1]], gap: 3.4 },
    obstacles: [['f_tree', 4], ['f_rock_big', 2], ['f_hay_big', 1], ['f_hay_small', 1], ['f_stakes', 1], ['f_fence_broken', 1], ['f_rocks_flat', 1], ['f_cairn', 1]],
    decor: [['f_flower_bush', 4], ['f_reeds', 3], ['f_dirt_mound', 1], ['f_puddle', 1]],
    landmarks: ['f_hut_broken', 'f_scarecrow_down', 'f_cart_ruts', 'h_campfire', 'h_milestone'],
    spacing: 4.2, thresh: 0.46, decorEvery: 40, blobs: [6, 9, 14], cluster: 2,
  },
  forest: {
    border: { kind: 'tree', names: [['w_pine', 3], ['w_pine_pair', 2], ['w_grove', 2], ['w_oak_old', 1]], gap: 3.0 },
    obstacles: [['w_pine', 5], ['w_pine_pair', 2], ['w_grove', 2], ['w_oak_old', 1], ['w_tree_hollow', 1], ['w_tree_vine', 1], ['w_bamboo', 1], ['w_maple', 2],
                ['w_bush_big', 2], ['w_log_moss', 1], ['w_stump', 1], ['w_rock_moss', 1], ['w_rock_vine', 1]],
    decor: [['w_fern', 4], ['w_grass_tall', 4], ['w_bush_pair', 2], ['w_mushrooms', 2]],
    landmarks: ['w_tent', 'w_campfire_out', 'w_watchtower', 'w_altar', 'w_fox_den', 'w_barrels', 'w_rope_trap'],
    hide: ['w_rope_trap'],   // 밧줄 덫 — 나무 사이 고리가 목 매는 올가미로 읽힘(11-26 사용자 물음 11)
    spacing: 3.4, thresh: 0.42, decorEvery: 30, blobs: [5, 6, 8], cluster: 0,
  },
  snake: {
    border: { kind: 'wall', h: 's_wall_h', v: 's_wall_v' },
    obstacles: [['s_pillar', 2], ['s_rock_wet', 3], ['s_rocks_small', 2], ['s_rubble_moss', 2]],
    decor: [['s_eggs', 1], ['s_bones', 2], ['s_skin', 1], ['s_puddle', 2], ['s_mushrooms_glow', 2]],
    // 뿌리(위가 일자로 끊긴 매달린 뿌리) · 벽 돌 횃불은 바닥에 두면 잘려 보인다(11-25 사용자 「뱀굴 나무뿌리 윗변」) — 뿌리 = 벽 아래 끝에서 늘어짐 · 횃불 = 벽 면 아래쪽
    wallHung: [['s_roots', 2, 0.2], ['s_torch', 1, 0.95]], hangEvery: 3,
    hide: ['s_roots'],       // 매달린 뿌리 — 벽 밑에 붙여도 어색(11-26 사용자 「뿌리 자체를 없애줘」)
    landmarks: ['s_hole', 'h_chest_open'],
    spacing: 3.6, thresh: 0.44, decorEvery: 34, blobs: [6, 8, 8], cluster: 2, walls: 10,
  },
  cave: {
    border: { kind: 'wall', h: 'c_wall_h', v: 'c_wall_v' },
    obstacles: [['c_stalagmites', 3], ['c_rock_big', 3], ['c_crystal_blue', 1], ['c_crystal_purple', 1], ['c_club_rock', 1], ['c_gold_ore', 1], ['c_rubble', 2]],
    decor: [['c_crack', 2], ['c_pool', 1], ['c_torch', 1]],
    landmarks: ['c_mine_frame', 'c_minecart', 'h_chest', 'h_ledge_ladder'],
    spacing: 3.6, thresh: 0.44, decorEvery: 36, blobs: [6, 8, 8], cluster: 2, walls: 12,
  },
  ruins: {
    border: { kind: 'wall', h: 'r_wall_h', v: 'r_wall_v' },
    obstacles: [['r_pillar_fallen', 2], ['r_turtle_base', 1], ['r_pagoda', 1], ['r_jar_broken', 1], ['r_grave_wisp', 1], ['r_censer', 1], ['r_lion', 1],
                ['r_rock_vine', 2], ['r_lantern', 2], ['r_lantern_fallen', 1], ['r_stump_burnt', 1], ['r_armor', 1], ['r_cart_down', 1], ['r_banner', 1]],
    decor: [['r_tiles', 2], ['r_bush_dry', 2], ['r_skulls', 1], ['r_weapons', 1]],
    landmarks: ['r_hall', 'r_pavilion', 'r_gate', 'r_pillars_red', 'r_stairs'],
    spacing: 3.8, thresh: 0.45, decorEvery: 34, blobs: [5, 6, 8], cluster: 1, walls: 16,
  },
};
const TREE = /^(f_tree|w_(pine|pine_pair|grove|oak_old|tree_hollow|tree_vine|bamboo|maple))$/;   // 잎이 겹쳐도 되는 것(빽빽한 숲) — 간격 검사를 느슨하게

const WALK_R = 3, SPUR_R = 2;   // 막는 물건을 안 두는 반경(칸) — 길 · 샛길
// 필드 보스 자리(조각 7, 11-23) — 맨 끝 층 길 끝 (N/2, N−12)(아래 ⑴) 둘레 3×3 칸 · [x0,y0,x1,y1) 꼴(SpawnRegion.csv 칸 그대로).
//   칸 중심이 길 끝에서 많아야 2.12칸 ≤ WALK_R + 0.5 라 막는 물건이 안 선다(⑶ keep). 보스 · 부하 줄의 네모는 이것 하나 — hunt_curves.js 가 줄을 쓰고 build.js 가 다시 맞춘다
const bossRect = N => [N / 2 - 1, N - 13, N / 2 + 2, N - 10];
const PATH_TEX_R = 1.9;         // 덧 무늬 길 반경(칸) — 걷는 폭(WALK_R)보다 좁게: 길 가장자리에 바탕 무늬가 남아 길처럼 보이게
const MASK_PX = 4;              // 가리개 칸당 점 — 웹이 8배로 늘려 32점/칸 무늬 위에서 128 로 가른다(늘리는 사이 값이 둥근 경계를 만든다)

// ---- 씨앗 난수 · 값 노이즈 ----
function rng(seed) { let a = seed >>> 0; return () => { a = (a + 0x6D2B79F5) >>> 0; let t = a; t = Math.imul(t ^ (t >>> 15), t | 1); t ^= t + Math.imul(t ^ (t >>> 7), t | 61); return ((t ^ (t >>> 14)) >>> 0) / 4294967296; }; }
function noise(seed) {
  const h = (i, j) => { let n = (Math.imul(i, 374761393) + Math.imul(j, 668265263) + Math.imul(seed, 1442695041)) | 0; n = Math.imul(n ^ (n >>> 13), 1274126177); n ^= n >>> 16; return (n >>> 0) / 4294967296; };
  return (x, y) => { const i = Math.floor(x), j = Math.floor(y), fx = x - i, fy = y - j, sx = fx * fx * (3 - 2 * fx), sy = fy * fy * (3 - 2 * fy);
    const a = h(i, j), b = h(i + 1, j), c = h(i, j + 1), d = h(i + 1, j + 1); return a + (b - a) * sx + (c - a) * sy + (a - b - c + d) * sx * sy; };
}
const WALL = /_wall_/;   // 벽 그림 이름(s_wall_h · c_wall_v …) — 벽에 붙는 그림(wallHung)이 간격 검사에서 건너뛰는 상대
// 그림 상자(칸) — 발(x, y)에서 그림이 덮는 네모. 막는 칸(blockRects)과 달리 눈에 보이는 넓이 — 겹쳐 보임 · 가림 검사(아래 put ⑵ ⑶ ⑷)
const imgBox = (name, x, y) => { const o = OBJ[name], top = y - o.foot / o.ppu; return { x0: x - o.w / o.ppu / 2, x1: x + o.w / o.ppu / 2, y0: top, y1: top + o.h / o.ppu }; };
const boxArea = (a, b) => Math.max(0, Math.min(a.x1, b.x1) - Math.max(a.x0, b.x0)) * Math.max(0, Math.min(a.y1, b.y1) - Math.max(a.y0, b.y0));
const pick = (r, list) => { let t = r() * list.reduce((s, [, w]) => s + w, 0); for (const [n, w] of list) { t -= w; if (t < 0) return n; } return list[list.length - 1][0]; };

// ---- 막는 칸 — tools/town/blocks.js 와 같은 규칙(span = 발밑 줄 가로 구간 · depth = 발밑에서 위로 막는 칸, 없으면 그림 높이 − ROOF_SHOW) ----
const ROOF_SHOW = 1.5;
const cellSpan = (a, b) => { const c0 = Math.ceil(a - 0.5), c1 = Math.floor(b - 0.5); return c0 <= c1 ? [c0, c1] : null; };
const span1 = (a, b) => cellSpan(a, b) || [Math.floor((a + b) / 2), Math.floor((a + b) / 2)];
function blockRects(name, x, footY) {
  const o = OBJ[name]; if (!o || !(o.spans || o.span)) return [];
  const depth = o.depth || o.foot / o.ppu - ROOF_SHOW, ys = span1(footY - depth, footY);
  return (o.spans || [o.span]).map(([a, b]) => { const xs = span1(x + a, x + b); return [xs[0], ys[0], xs[1], ys[1]]; });
}
const clipRect = (r, N) => (r[2] < 0 || r[3] < 0 || r[0] > N - 1 || r[1] > N - 1) ? null
  : [Math.max(0, r[0]), Math.max(0, r[1]), Math.min(N - 1, r[2]), Math.min(N - 1, r[3])];

// ---- 선분 거리 ----
function segDist(px, py, ax, ay, bx, by) {
  const dx = bx - ax, dy = by - ay, L2 = dx * dx + dy * dy, t = L2 ? Math.max(0, Math.min(1, ((px - ax) * dx + (py - ay) * dy) / L2)) : 0;
  return Math.hypot(px - ax - t * dx, py - ay - t * dy);
}
const lineDist = (pts, x, y) => { let d = Infinity; for (let i = 1; i < pts.length; i++) d = Math.min(d, segDist(x, y, ...pts[i - 1], ...pts[i])); return d; };
function nearestOn(pts, x, y) {   // 선 위에서 (x,y) 에 가장 가까운 점
  let best = null, bd = Infinity;
  for (let i = 1; i < pts.length; i++) {
    const [ax, ay] = pts[i - 1], [bx, by] = pts[i], dx = bx - ax, dy = by - ay, L2 = dx * dx + dy * dy;
    const t = L2 ? Math.max(0, Math.min(1, ((x - ax) * dx + (y - ay) * dy) / L2)) : 0, qx = ax + t * dx, qy = ay + t * dy, d = Math.hypot(x - qx, y - qy);
    if (d < bd) { bd = d; best = [qx, qy]; }
  }
  return best;
}
const pathXAt = (pts, y) => { for (let i = 1; i < pts.length; i++) { const [ax, ay] = pts[i - 1], [bx, by] = pts[i]; if ((y - ay) * (y - by) <= 0 && ay !== by) return ax + (bx - ax) * (y - ay) / (by - ay); } return pts[0][0]; };

// ctx = { mapId, N, portals:[{x,y,r}] (이 맵에 선 포털), arrivals:[[x,y]] (이 맵으로 오는 도착점), start:[x0,y0,x1,y1]|null, npcs:[[x,y,r]],
//         regions:[[x0,y0,x1,y1)] (KEEP_REGIONS 맵의 표 구역 — [x0,x1) 꼴 그대로) }
function makeLayout(ctx) {
  const { mapId, N } = ctx, [zone, floor, base, patch] = FLOORS[mapId], Z = ZONES[zone];
  const r = rng(mapId * 7919 + 17), nz = noise(mapId * 131 + 7), wob = noise(mapId * 977 + 3);
  const keepOld = KEEP_REGIONS.has(mapId);

  // ⑴ 길 — 포털을 y 순으로 잇고, 둘 사이에 옆으로 흔든 점을 끼운다(맵 1 처럼 포털이 가운데에 있으면 그 사이만)
  const stops = ctx.portals.map(p => [p.x, p.y]).sort((a, b) => a[1] - b[1] || a[0] - b[0]);
  // 맨 끝 층(3층)은 포털이 올라가는 것 하나뿐 — 길 끝을 남쪽 끝(N/2, N−12)에 둔다(필드 보스 자리 · 조각 7)
  if (stops.length === 1) stops.push([N / 2, N - 12]);
  const path = [stops[0]];
  for (let i = 1; i < stops.length; i++) {
    const [ax, ay] = stops[i - 1], [bx, by] = stops[i], k = Math.max(1, Math.round((by - ay) / (N * 0.22)));
    for (let j = 1; j < k; j++) { const t = j / k, side = ((j + i) % 2 ? 1 : -1), x = ax + (bx - ax) * t + side * N * (0.08 + 0.07 * r());
      path.push([Math.max(12, Math.min(N - 13, x)), ay + (by - ay) * t]); }   // 흔든 점만 가장자리에서 12칸 안으로(포털 점은 그대로)
    path.push([bx, by]);
  }
  // 꺾인 선을 둥글게 — 모서리 깎기(Chaikin) 세 번. 양 끝(포털)은 그대로. 11-23 첫 사진에서 직선 토막이 자로 그은 것 같았다
  for (let it = 0; it < 3; it++) {
    const o = [path[0]];
    for (let i = 0; i < path.length - 1; i++) { const [ax, ay] = path[i], [bx, by] = path[i + 1]; o.push([ax * 0.75 + bx * 0.25, ay * 0.75 + by * 0.25], [ax * 0.25 + bx * 0.75, ay * 0.25 + by * 0.75]); }
    o.push(path[path.length - 1]); path.splice(0, path.length, ...o);
  }

  // ⑵ 빈터 — 새 맵은 길 양옆 세 줄 × 둘. 칸 번호 양끝 포함 [x0,y0,x1,y1]
  const clearings = [];
  if (keepOld) for (const [x0, y0, x1, y1] of ctx.regions) clearings.push([x0, y0, x1 - 1, y1 - 1]);
  else {
    const H = Math.round(N * 0.17), W = Math.round(N * 0.27);
    for (let b = 0; b < 3; b++) {
      const yc = Math.round(N * (0.26 + 0.24 * b) + (r() - 0.5) * 4), px = Math.round(pathXAt(path, yc));
      const y0 = yc - (H >> 1), y1 = y0 + H - 1;
      const L = [Math.max(6, px - WALK_R - 3 - W), y0, px - WALK_R - 3, y1], R = [px + WALK_R + 3, y0, Math.min(N - 7, px + WALK_R + 3 + W), y1];
      for (const c of [L, R]) if (c[2] - c[0] >= 8) clearings.push(c);
    }
  }

  // ⑶ 막는 물건을 두면 안 되는 칸(keep) — 길 · 샛길 · 빈터(+1) · 포털 네모(반경+3) · 도착점(±3) · 시작 구역(+2) · NPC · 시험 자리
  const keep = new Uint8Array(N * N), mark = (x0, y0, x1, y1) => {
    for (let y = Math.max(0, Math.floor(y0)); y <= Math.min(N - 1, Math.floor(y1)); y++) for (let x = Math.max(0, Math.floor(x0)); x <= Math.min(N - 1, Math.floor(x1)); x++) keep[y * N + x] = 1; };
  const spurs = clearings.map(([x0, y0, x1, y1]) => { const c = [(x0 + x1 + 1) / 2, (y0 + y1 + 1) / 2]; return [c, nearestOn(path, ...c)]; });
  for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) {
    const cx = x + 0.5, cy = y + 0.5;
    if (lineDist(path, cx, cy) <= WALK_R + 0.5 || (!keepOld && spurs.some(([a, b]) => segDist(cx, cy, ...a, ...b) <= SPUR_R + 0.5))) keep[y * N + x] = 1;
    if (keepOld && x >= BAND && y >= BAND && x < N - BAND && y < N - BAND) keep[y * N + x] = 1;
  }
  for (const [x0, y0, x1, y1] of clearings) mark(x0 - 1, y0 - 1, x1 + 1, y1 + 1);
  for (const p of ctx.portals) mark(p.x - p.r - 3, p.y - p.r - 3, p.x + p.r + 3, p.y + p.r + 3);
  for (const [x, y] of ctx.arrivals) mark(x - 3, y - 3, x + 3, y + 3);
  if (ctx.start) { const [x0, y0, x1, y1] = ctx.start; mark(x0 - 2, y0 - 2, x1 + 2, y1 + 2); }
  for (const [x, y, rr] of ctx.npcs) mark(x - rr - 2, y - rr - 2, x + rr + 2, y + rr + 2);
  for (const [x, y] of TEST_SPOTS[mapId] || []) mark(x - 2, y - 2, x + 2, y + 2);

  // ⑷ 물건 두기 — 막는 칸이 keep 에 하나라도 닿으면 안 둠 · 발 사이 간격(그림 폭 비례) · 포털 고리 위엔 안 막는 것도 안 둠
  const objects = [], blocked = new Uint8Array(N * N), placed = [];
  const onPortal = (x, y) => ctx.portals.some(p => Math.hypot(p.x - x, p.y - y) < p.r + 1.5) || ctx.arrivals.some(([ax, ay]) => Math.hypot(ax - x, ay - y) < 1.5);
  function put(name, x, y, opt = {}) {
    const o = OBJ[name]; if (!o) throw new Error(`obj.json 에 없는 그림 ${name}`);
    x = +x.toFixed(2); y = +y.toFixed(2);   // 저장하는 자리(소수 둘째)로 먼저 — 11-23 반올림 전 값으로 막는 칸을 재서 서버 수(맵 16 1719)와 어긋났다
    if (!opt.outside && (x < 0.5 || x > N - 0.5 || y < 0.5 || y > N)) return false;
    const rects = blockRects(name, x, y).map(q => clipRect(q, N)).filter(Boolean);
    for (const [x0, y0, x1, y1] of rects) for (let cy = y0; cy <= y1; cy++) for (let cx = x0; cx <= x1; cx++) if (keep[cy * N + cx]) return false;
    if (!rects.length && onPortal(x, y)) return false;
    const rad = o.w / o.ppu / 2 * (TREE.test(name) ? 0.5 : 0.85);
    for (const p of placed) { if (opt.hang && p.wall) continue; const lim = (rad + p.rad) * (opt.loose ? 0.45 : 0.75); if (Math.abs(p.x - x) < lim && Math.abs(p.y - y) < Math.max(1.2, lim * 0.6)) return false; }
    // 겹쳐 보임(바람 플레이 메모 조각 6 ② · 11-25 사진 감사) — 위 발 간격은 그림 키를 안 봐서 벽 그림 뒤에 숨은 물건 · 벽끼리 엇갈림을 못 걸렀다
    //   ⑵ 물건의 발이 벽 그림 안 · 벽 발 줄보다 뒤(위) = 벽 속에 박혀 보임(#17 수레 · 석등) · 윗 테두리 벽 뒤 = 벽 위에 얹혀 맵 끝에서 잘림(#16)
    //      새 벽이면 거꾸로 — 먼저 놓인 물건(표지)을 새 벽 그림이 삼키면 안 둠. 벽에 붙는 그림(opt.hang)은 붙어야 하니 건너뜀
    //   ⑶ 안쪽 벽(opt.inner)의 그림이 다른 벽 그림과 0.5칸² 넘게 겹침 = 뚫고 지나감(#17). 같은 토막(opt.run)끼리는 뺀다 —
    //      한 토막 안 이웃 장은 원래 겹친다 — 가로는 그림 폭(5칸)이 장 간격(막는 폭 − 0.1)보다 넓어 0.8칸² 쯤 · 세로는 장을 depth 간격으로 쌓아 더 크게(폐허 세로 벽 5.7칸 높이 · 간격 3)
    const box = imgBox(name, x, y), isWall = WALL.test(name), behind = (bx, by, w, wy) => bx > w.x0 && bx < w.x1 && by > w.y0 && by < wy + 0.1;
    if (!opt.hang) for (const p of placed) {
      if (isWall && p.wall) { if (opt.inner && p.run !== opt.run && boxArea(box, p.box) > 0.5) return false; continue; }
      if (p.wall && behind(x, y, p.box, p.y)) return false;
      if (isWall && !p.hang && behind(p.x, p.y, box, y)) return false;
    }
    //   ⑷ 출구 판 가림(#14) — 그림이 포털 판 · 그 밑 이름표 자리(가로 ±1.2 · 위 1.0 · 아래 1.6칸)에 닿으면 안 둠. 땅에 깔린 판은 모든 물건보다 먼저 그려져 덮이면 안 보인다
    if (ctx.portals.some(q => boxArea(box, { x0: q.x - 1.2, x1: q.x + 1.2, y0: q.y - 1.0, y1: q.y + 1.6 }) > 0)) return false;
    placed.push({ x, y, rad, wall: isWall, hang: !!opt.hang, run: opt.run, box });
    if (Z.hide && Z.hide.includes(name)) return true;   // 자리만 — 그리지도 막지도 않음(위 hide)
    objects.push([name, x, y]);
    for (const [x0, y0, x1, y1] of rects) for (let cy = y0; cy <= y1; cy++) for (let cx = x0; cx <= x1; cx++) blocked[cy * N + cx] = 1;
    return true;
  }
  // 가장자리
  if (Z.border.kind === 'tree') {
    const rows = [[-1.6, true], [1.4, false]], g = Z.border.gap;   // [발 자리, 맵 밖?] — 맵 밖 줄은 그림만(막는 칸은 잘림)
    for (const [d, out] of rows) for (let t = 1 + r() * g; t < N - 1; t += g * (0.8 + 0.4 * r())) {
      const j = (r() - 0.5) * 0.8;
      put(pick(r, Z.border.names), t, d + j, { outside: true, loose: true });               // 위
      put(pick(r, Z.border.names), t, N - d + 0.6 + j, { outside: true, loose: true });     // 아래
      put(pick(r, Z.border.names), d + j, t + 1, { outside: true, loose: true });           // 왼
      put(pick(r, Z.border.names), N - d + j, t + 1, { outside: true, loose: true });       // 오른
    }
  } else {
    const H = OBJ[Z.border.h], V = OBJ[Z.border.v], hw = (H.span[1] - H.span[0]) - 0.1, vh = V.depth || 3;
    for (let x = 1 + hw / 2; x < N - 1; x += hw) { put(Z.border.h, x, 2.2, { loose: true }); put(Z.border.h, x, N - 0.3, { loose: true }); }
    for (let y = 2.2 + vh; y < N - 0.3; y += vh) { put(Z.border.v, 0.8, y, { loose: true }); put(Z.border.v, N - 0.8, y, { loose: true }); }
  }
  // 표지 — 길에서 옆으로 5~9칸, 층마다 자리를 바꿔 하나씩(못 두면 다른 자리로 30번)
  for (const name of Z.landmarks) for (let k = 0; k < 30; k++) {
    const y = N * (0.15 + 0.7 * r()), x = pathXAt(path, y) + (r() < 0.5 ? -1 : 1) * (5 + 4 * r());
    if (put(name, x, y)) break;
  }
  // 안쪽 벽 — 노이즈가 높은 자리에서 시작해 가로(2~4 장) 또는 세로(2~3 장)로. 한 장이라도 못 두면 거기서 끊는다(무너진 벽 토막)
  if (Z.walls) for (let k = 0, tries = 0; k < Z.walls && tries < Z.walls * 40; tries++) {
    const x = 8 + r() * (N - 16), y = 8 + r() * (N - 16); if (nz(x / 11, y / 11) < Z.thresh) continue;
    const H = OBJ[Z.border.h], V = OBJ[Z.border.v], horiz = r() < 0.6, n = horiz ? 2 + Math.floor(r() * 3) : 2 + Math.floor(r() * 2);
    let got = 0;
    for (let i = 0; i < n; i++) { if (!put(horiz ? Z.border.h : Z.border.v, horiz ? x + i * (H.span[1] - H.span[0] - 0.1) : x, horiz ? y : y + i * (V.depth || 3), { loose: true, inner: true, run: tries + 1 })) break; got++; }
    if (got) k++;
  }
  // 장애물 — 흔든 격자 · 노이즈가 문턱 위인 곳만(무리 짓게) · 하나 두면 옆에 cluster 개까지 더(반경 1.5~3칸)
  for (let gy = 2; gy < N; gy += Z.spacing) for (let gx = 2; gx < N; gx += Z.spacing) {
    const x = gx + (r() - 0.5) * Z.spacing * 0.9, y = gy + (r() - 0.5) * Z.spacing * 0.9;
    if (nz(x / 11, y / 11) < Z.thresh) continue;
    if (!put(pick(r, Z.obstacles), x, y)) continue;
    for (let c = Math.floor(r() * (Z.cluster + 1)); c > 0; c--) { const a = r() * Math.PI * 2, d = 1.5 + r() * 1.5; put(pick(r, Z.obstacles), x + Math.cos(a) * d * 1.4, y + Math.sin(a) * d * 0.8, { loose: true }); }
  }
  // 안 막는 잔물건 — 어디든(빈터·길 포함), 포털 고리 위만 피함
  const nDecor = Math.round(N * N / Z.decorEvery);
  for (let i = 0; i < nDecor; i++) put(pick(r, Z.decor), 1 + r() * (N - 2), 1.5 + r() * (N - 2.5), { loose: true });
  // 벽에 붙는 그림(바람 플레이 메모 조각 6 · 11-25) — 가로 벽(가장자리 위 줄 · 안쪽 가로 토막)마다 hangEvery 분의 1 꼴. 아래 가장자리 줄은 밑이 맵 밖이라 뺌
  //   그림 윗변 = 벽 발 줄 − top 칸 → 발 = 벽 발 줄 − top + foot/ppu(벽보다 뒤에 그려져 벽 아래 끝 · 면에 겹친다). 가로는 벽 한 장 폭 안에서 흔듦
  //   씨앗을 따로(rh) — 이 줄이 앞의 장애물 · 잔물건 · 뒤의 바닥 무늬 흐름을 안 바꾸게 · 벽과의 간격 검사만 건너뜀(opt.hang — 붙어야 하니까)
  if (Z.wallHung) {
    const rh = rng(mapId * 6007 + 41), WH = OBJ[Z.border.h], half = (WH.span[1] - WH.span[0]) / 2;
    for (const [wn, wx, wy] of objects.filter(o => o[0] === Z.border.h && o[2] < N - 1)) {
      if (rh() * Z.hangEvery >= 1) continue;
      const name = pick(rh, Z.wallHung), o = OBJ[name], top = Z.wallHung.find(e => e[0] === name)[2];
      const room = Math.max(0, half - o.w / o.ppu / 2);
      put(name, wx + (rh() * 2 - 1) * room * 0.8, wy - top + o.foot / o.ppu, { loose: true, hang: true });
    }
  }
  objects.sort((a, b) => a[2] - b[2] || a[1] - b[1] || (a[0] < b[0] ? -1 : 1));

  // ⑸ 바닥 가리개 — 값 = 128 + (반경 − 거리) × 32. 길 · 샛길 · 얼룩(빈터 가운데 몇 개 + 아무 데나)
  //   샛길에는 무늬를 안 깐다(걷는 폭만 비움) — 11-23 첫 사진: 빈터마다 뻗은 샛길 + 끝 얼룩이 나뭇가지 도식처럼 보였다. 얼룩 = 원 두세 개를 겹친 덩어리, 아무 데나
  const blobs = [], nb = Z.blobs[floor - 1];
  for (let i = 0; i < nb; i++) {
    const x = 8 + r() * (N - 16), y = 8 + r() * (N - 16), n = 2 + Math.floor(r() * 2);
    for (let j = 0; j < n; j++) blobs.push([x + (r() - 0.5) * 6, y + (r() - 0.5) * 4, 1.5 + r() * 2.5]);
  }
  const S = N * MASK_PX, mask = new Uint8Array(S * S);
  for (let py = 0; py < S; py++) for (let px = 0; px < S; px++) {
    const x = (px + 0.5) / MASK_PX, y = (py + 0.5) / MASK_PX, w = (wob(x / 5, y / 5) - 0.5) * 1.6;
    let v = PATH_TEX_R + w - lineDist(path, x, y);
    for (const [bx, by, br] of blobs) v = Math.max(v, br * (1 + w * 0.35) - Math.hypot(x - bx, y - by));
    mask[py * S + px] = Math.max(0, Math.min(255, Math.round(128 + v * 32)));
  }

  // ⑹ 막는 칸 줄 — 물건마다(잘라 낸 것). 표지·나무가 맵 밖으로 나간 몫은 잘림
  const rows = [];
  for (const [name, x, y] of objects) for (const q of blockRects(name, x, y)) { const c = clipRect(q, N); if (c) rows.push([mapId, ...c, name]); }
  return { mapId, N, zone, floor, base, patch, path, clearings, objects, rows, mask, maskSize: S, blocked };
}

module.exports = { makeLayout, FLOORS, KEEP_REGIONS, TEST_SPOTS, MASK_PX, blockRects, bossRect };
