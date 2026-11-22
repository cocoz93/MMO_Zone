'use strict';
// 사냥터 맵 만들기 — Run/bin 표(맵·포털·몬스터 구역·NPC) + layout.js(배치) + src/(물건·바닥 그림) → 셋을 쓴다
//   실행: node tools/hunt/build.js            (WebClient 에서 · node 만 있으면 된다)
//         node tools/hunt/build.js --check    (지금 표·그림으로 뽑은 것과 파일이 다르면 실패 — 표를 고치고 다시 안 돌린 것)
//   쓰는 것
//     assets/hunt.js          window.HUNT = { maskPx, tex:{이름: PNG}, sprites:{이름: {png,w,h,foot,ppu,flat}}, maps:{ [mapId]: {cells, zone, floor, base, patch, mask, objects, trees} } }
//                             live.html 이 마을 그림(TOWN)과 같은 길로 물건을 그리고, 바닥은 바탕 무늬 + 덧 무늬를 가리개(mask, 칸당 maskPx 점 · 128 = 경계)로 합친다
//     Run/bin/BlockTable.csv  사냥터 맵(layout.js FLOORS) 줄만 다시 쓴다 — 다른 맵 줄(마을 = tools/town/blocks.js)과 머리 주석은 그대로
//     Run/bin/SpawnRegion.csv 새 맵(KEEP_REGIONS 밖)의 구역 네모만 빈터로 바꾼다. 그 맵 줄 수가 빈터 수와 같으면 몬스터·수·주기는 줄 순서대로 그대로 두고
//                             네모만 바꾼다(조각 6 이 몬스터를 고쳐도 다시 돌릴 때 안 지워짐). 다르면(처음 한 번 — 5-a 자리표시 네 줄) 그 맵 수 합을 빈터마다 고루 나눈다
//   쓰기 전에 서버 기동 검사와 같은 것을 먼저 본다(BlockTable.cpp — 시작 구역 · 포털 양 끝 · NPC · 몬스터 구역이 막힌 칸에 닿으면 서버가 안 뜬다)
//     + 입구에서 걸어서(네 방향) 포털 · 도착점 · 시작 구역 · 빈터 · 시험 자리(layout.js TEST_SPOTS)에 다 닿는가. 하나라도 어긋나면 아무것도 안 쓰고 멈춘다
const fs = require('fs'), path = require('path');
const png = require('../lpc/png.js');
const { makeLayout, FLOORS, KEEP_REGIONS, TEST_SPOTS, MASK_PX, bossRect } = require('./layout.js');
// 보스 무리(필드 보스 · 부하) 번호 — 줄은 Tools/balance/hunt_curves.js monster 가 쓴다. 여기서는 빈터 나누기에서 빼고 네모만 bossRect 로 맞춘다(조각 7, 11-23)
const GROUP = new Set(require('../../../Tools/balance/hunt_curves.js').huntMonsters().filter(m => m.boss || m.minion).map(m => m.id));
const OBJ = require('./src/objects/obj.json');
const BIN = path.join(__dirname, '..', '..', '..', 'Run', 'bin');
const ASSETS = path.join(__dirname, '..', '..', 'assets');
const SRC = path.join(__dirname, 'src');
const TOWN_GROUND = path.join(__dirname, '..', 'town', 'src', 'ground');
const CHECK = process.argv.includes('--check');
const fail = (...a) => { console.error('!!', ...a); process.exit(1); };

// 표 읽기 — 숫자 칸만 쓴다(이름 칸은 CP949 라 latin1 로 읽어 바이트를 그대로 둔다)
const readRaw = n => fs.readFileSync(path.join(BIN, n), 'latin1');
const dataRows = t => t.split(/\r?\n/).filter(l => /^\d/.test(l)).map(l => l.split(','));
const MAPS = new Map(dataRows(readRaw('MapTable.csv')).map(c => [+c[0], { w: +c[1], h: +c[2], kind: c[3], start: c.length >= 8 && c[4] !== '' ? [+c[4], +c[5], +c[6], +c[7]] : null }]));
const PORTALS = dataRows(readRaw('PortalTable.csv')).map(c => ({ id: +c[0], map: +c[1], x: +c[2], y: +c[3], r: +c[4], to: +c[5], tx: +c[6], ty: +c[7] }));
const NPCS = dataRows(readRaw('NpcTable.csv')).map(c => ({ map: +c[1], x: +c[2], y: +c[3], r: +c[4] }));
const spawnText = readRaw('SpawnRegion.csv');
const REGIONS = dataRows(spawnText).map(c => ({ map: +c[0], x0: +c[1], y0: +c[2], x1: +c[3], y1: +c[4], mon: +c[5], count: +c[6], regen: +c[7] }));

// ---- 배치 ----
const layouts = [];
for (const id of Object.keys(FLOORS).map(Number)) {
  const m = MAPS.get(id); if (!m) fail(`맵 표에 맵 ${id} 가 없다`);
  if (m.w !== m.h) fail(`맵 ${id} 가 정사각형이 아니다 (${m.w}×${m.h})`);
  const ctx = {
    mapId: id, N: m.w, start: m.start,
    portals: PORTALS.filter(p => p.map === id).map(p => ({ x: p.x, y: p.y, r: p.r })),
    arrivals: PORTALS.filter(p => p.to === id).map(p => [p.tx, p.ty]),
    npcs: NPCS.filter(n => n.map === id).map(n => [n.x, n.y, n.r]),
    regions: REGIONS.filter(g => g.map === id).map(g => [g.x0, g.y0, g.x1, g.y1]),
  };
  if (!ctx.portals.length) fail(`맵 ${id} 에 포털이 없다 — 길을 못 긋는다`);
  layouts.push({ L: makeLayout(ctx), ctx, m });
}

// ---- 새 몬스터 구역(빈터) ----
const newRegions = new Map();   // mapId → [[x0,y0,x1,y1,mon,count,regen]] — [x0,x1) 꼴
for (const { L } of layouts) {
  if (KEEP_REGIONS.has(L.mapId)) continue;
  const old = REGIONS.filter(g => g.map === L.mapId && !GROUP.has(g.mon)), C = L.clearings;
  const group = REGIONS.filter(g => g.map === L.mapId && GROUP.has(g.mon)).map(g => [...bossRect(L.N), g.mon, g.count, g.regen]);   // 빈터 줄 뒤에 그대로
  if (!old.length) fail(`맵 ${L.mapId} 에 몬스터 구역이 없다 — 던전 맵은 하나 이상 있어야 한다(SpawnRegion.csv 머리 주석)`);
  let rows;
  if (old.length === C.length) rows = C.map((c, i) => [c[0], c[1], c[2] + 1, c[3] + 1, old[i].mon, old[i].count, old[i].regen]);
  else {
    const total = old.reduce((s, g) => s + g.count, 0);
    rows = C.map((c, i) => [c[0], c[1], c[2] + 1, c[3] + 1, old[0].mon, Math.floor(total / C.length) + (i < total % C.length ? 1 : 0), old[0].regen]);
  }
  newRegions.set(L.mapId, [...rows, ...group]);
}

// ---- 서버 기동 검사와 같은 것 + 걸어서 닿기 ----
let bad = 0;
const say = (...a) => { console.error('!!', ...a); bad++; };
for (const { L, ctx, m } of layouts) {
  // 막힌 칸은 표에 쓸 줄(L.rows)로 다시 편다 — 서버가 읽는 것과 같은 것을 본다(배치 중 표시 L.blocked 와 다르면 그것도 어긋남)
  const N = L.N, B = new Uint8Array(N * N);
  for (const [, x0, y0, x1, y1] of L.rows) for (let y = y0; y <= y1; y++) for (let x = x0; x <= x1; x++) B[y * N + x] = 1;
  if (B.some((v, i) => v !== L.blocked[i])) say(`맵 ${L.mapId}: 표에 쓸 막힌 칸과 배치 중 막은 칸이 다르다(layout.js put)`);
  L.blocked = B;
  const isB = (x, y) => x < 0 || y < 0 || x >= N || y >= N || B[y * N + x] === 1;
  const touches = (x0, y0, x1, y1) => { for (let y = y0; y <= y1; y++) for (let x = x0; x <= x1; x++) if (isB(x, y)) return true; return false; };
  if (L.rows.length && !m.start) say(`맵 ${L.mapId}: 막힌 칸이 있는데 시작 구역이 없다(MapTable.csv) — 서버가 안 뜬다`);
  if (m.start && touches(...m.start)) say(`맵 ${L.mapId}: 시작 구역 ${m.start} 이 막힌 칸에 닿는다`);
  for (const p of PORTALS) {
    if (p.map === L.mapId && isB(Math.floor(p.x), Math.floor(p.y))) say(`맵 ${L.mapId}: 포털 ${p.id} 자리 (${p.x},${p.y}) 가 막힘`);
    if (p.to === L.mapId && isB(Math.floor(p.tx), Math.floor(p.ty))) say(`맵 ${L.mapId}: 포털 ${p.id} 도착점 (${p.tx},${p.ty}) 이 막힘`);
  }
  for (const n of ctx.npcs) if (isB(Math.floor(n[0]), Math.floor(n[1]))) say(`맵 ${L.mapId}: NPC 자리 (${n[0]},${n[1]}) 가 막힘`);
  const regs = newRegions.get(L.mapId) || ctx.regions;
  for (const g of regs) if (touches(g[0], g[1], g[2] - 1, g[3] - 1)) say(`맵 ${L.mapId}: 몬스터 구역 [${g[0]},${g[2]})×[${g[1]},${g[3]}) 이 막힌 칸에 닿는다`);
  for (const g of regs) if (g[2] > N - 1 || g[3] > N - 1) say(`맵 ${L.mapId}: 몬스터 구역 끝 ${g[2]},${g[3]} 이 ${N - 1} 을 넘는다(SpawnRegion.csv 머리 주석)`);
  // 걸어서 닿기 — 첫 도착점(없으면 첫 포털)에서 네 방향 BFS
  const s0 = ctx.arrivals[0] || [ctx.portals[0].x, ctx.portals[0].y], seen = new Uint8Array(N * N), q = [];
  const push = (x, y) => { if (!isB(x, y) && !seen[y * N + x]) { seen[y * N + x] = 1; q.push(y * N + x); } };
  push(Math.floor(s0[0]), Math.floor(s0[1]));
  while (q.length) { const v = q.pop(), x = v % N, y = (v - x) / N; push(x + 1, y); push(x - 1, y); push(x, y + 1); push(x, y - 1); }
  const reach = (x, y) => seen[Math.floor(y) * N + Math.floor(x)] === 1;
  const want = [...ctx.portals.map(p => ['포털', p.x, p.y]), ...ctx.arrivals.map(([x, y]) => ['도착점', x, y]),
                ...(TEST_SPOTS[L.mapId] || []).map(([x, y]) => ['시험 자리', x, y]), ...regs.map(g => ['몬스터 구역', g[0], g[1]])];
  if (m.start) want.push(['시작 구역', m.start[0], m.start[1]], ['시작 구역', m.start[2], m.start[3]]);
  for (const [what, x, y] of want) if (!reach(x, y)) say(`맵 ${L.mapId}: ${what} (${x},${y}) 에 입구 (${s0}) 에서 걸어서 못 닿는다`);
  L.reachCells = seen.reduce((s, v) => s + v, 0);
}
if (bad) fail(`어긋남 ${bad}건 — 아무것도 안 썼다`);

// ---- assets/hunt.js ----
const b64 = f => fs.readFileSync(f).toString('base64');
const used = new Set(), texUsed = new Set();
for (const { L } of layouts) { L.objects.forEach(o => used.add(o[0])); texUsed.add(L.base); texUsed.add(L.patch); }
const texFile = n => n === 'grass' || n === 'dirt' ? path.join(TOWN_GROUND, `tex_${n}.png`) : path.join(SRC, 'ground', `${n}.png`);
const HUNT = { maskPx: MASK_PX, tex: {}, sprites: {}, maps: {} };
for (const n of [...texUsed].sort()) HUNT.tex[n] = b64(texFile(n));
for (const n of [...used].sort()) { const o = OBJ[n]; HUNT.sprites[n] = { png: b64(path.join(SRC, 'objects', `${n}.png`)), w: o.w, h: o.h, foot: o.foot, ppu: o.ppu, ...(o.flat ? { flat: 1 } : {}) }; }
for (const { L } of layouts) {
  const S = L.maskSize, data = Buffer.alloc(S * S * 4);
  for (let i = 0; i < S * S; i++) { data[i * 4] = L.mask[i]; data[i * 4 + 3] = 255; }
  HUNT.maps[L.mapId] = { cells: L.N, zone: L.zone, floor: L.floor, base: L.base, patch: L.patch, mask: png.encode({ w: S, h: S, data }).toString('base64'), objects: L.objects, trees: [] };
}
const huntJs = '// 만든 것: WebClient/tools/hunt/build.js — 손으로 고치지 말 것(배치는 tools/hunt/layout.js)\r\nwindow.HUNT = ' + JSON.stringify(HUNT) + ';\r\n';

// ---- BlockTable.csv — 사냥터 맵 줄만 갈아 끼움 ----
const HUNT_IDS = new Set(layouts.map(x => x.L.mapId));
const NOTE_LINE = '#   Hunting-ground maps (1, 2, 4..16) rows are written by WebClient/tools/hunt/build.js from tools/hunt/layout.js - do not edit them by hand either.';
const blockPath = path.join(BIN, 'BlockTable.csv'), blockOld = fs.readFileSync(blockPath, 'latin1');
let blockLines = blockOld.replace(/\r\n/g, '\n').replace(/\n$/, '').split('\n');
if (!blockLines.includes(NOTE_LINE)) {
  const at = blockLines.findIndex(l => l.startsWith('#   (blocks.js --check fails when they drift)'));
  if (at < 0) fail('BlockTable.csv 머리 주석에서 blocks.js 줄을 못 찾았다 — 설명 줄을 넣을 자리가 없다');
  blockLines.splice(at + 1, 0, NOTE_LINE);
}
const blockKeep = blockLines.filter(l => !(/^\d/.test(l) && HUNT_IDS.has(+l.split(',')[0])));
const huntRows = layouts.flatMap(x => x.L.rows.map(r => r.join(',')));
const blockNew = [...blockKeep, ...huntRows].join('\r\n') + '\r\n';

// ---- SpawnRegion.csv — 새 맵 구역 줄만 ----
const SPAWN_NOTE = '#   Maps 4..16 (hunting grounds): the rectangles are the clearings of WebClient/tools/hunt/layout.js - build.js rewrites x0,y0,x1,y1 only (monster, count, regen kept row by row).';
let spawnLines = spawnText.replace(/\r\n/g, '\n').replace(/\n$/, '').split('\n');
if (!spawnLines.includes(SPAWN_NOTE)) { const at = spawnLines.findIndex(l => !l.startsWith('#')); spawnLines.splice(at, 0, SPAWN_NOTE); }
const out = [];
const emitted = new Set();
for (const l of spawnLines) {
  const id = /^\d/.test(l) ? +l.split(',')[0] : null;
  if (id !== null && newRegions.has(id)) { if (!emitted.has(id)) { emitted.add(id); for (const g of newRegions.get(id)) out.push([id, ...g].join(',')); } continue; }
  out.push(l);
}
const spawnNew = out.join('\r\n') + '\r\n';

// ---- 쓰기 / 대조 ----
const files = [[path.join(ASSETS, 'hunt.js'), huntJs, 'utf8'], [blockPath, blockNew, 'latin1'], [path.join(BIN, 'SpawnRegion.csv'), spawnNew, 'latin1']];
let diff = 0;
for (const [f, text, enc] of files) {
  const have = fs.existsSync(f) ? fs.readFileSync(f, enc) : null;
  if (CHECK) { if (have !== text) { console.error(`!! ${path.basename(f)} 가 지금 표·배치로 뽑은 것과 다르다 — node tools/hunt/build.js`); diff++; } }
  else if (have !== text) { fs.writeFileSync(f, text, enc); console.log(`씀 ${path.relative(path.join(__dirname, '..', '..', '..'), f)} (${Buffer.byteLength(text, enc)} 바이트)`); }
  else console.log(`같음 ${path.basename(f)}`);
}
for (const { L } of layouts) {
  const nb = L.blocked.reduce((s, v) => s + v, 0);
  console.log(`맵 ${String(L.mapId).padStart(2)} ${L.zone.padEnd(6)} ${L.floor}층 ${L.N}칸 · 물건 ${L.objects.length} · 막는 줄 ${L.rows.length} · 막힌 칸 ${nb} · 빈터 ${L.clearings.length} · 걸어서 닿는 칸 ${L.reachCells}/${L.N * L.N - nb}`);
}
console.log(`그림 ${used.size}장 · 무늬 ${texUsed.size}장 · hunt.js ${(Buffer.byteLength(huntJs) / 1e6).toFixed(2)}MB`);
if (CHECK && diff) process.exit(1);
