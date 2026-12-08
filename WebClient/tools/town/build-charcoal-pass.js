'use strict';
// node tools/town/build-charcoal-pass.js [--check] — 채석장 그림과 같은 좌표의 서버 충돌표를 굽는다.
const fs = require('fs');
const path = require('path');
const layout = require('./town17');
const assetDir = path.join(__dirname, '../../assets/charcoal-pass');
const dataDir = path.join(__dirname, '../../../Run/bin');
const { size, mapId } = layout;
const open = new Uint8Array(size * size);

function contains(polygon, x, y) {
  let inside = false;
  for (let i = 0, j = polygon.length - 1; i < polygon.length; j = i++) {
    const [ax, ay] = polygon[j], [bx, by] = polygon[i];
    if ((ay > y) !== (by > y) && x < (bx - ax) * (y - ay) / (by - ay) + ax) inside = !inside;
  }
  return inside;
}
const surfaces = Object.values(layout.walkSurfaces);
for (let y = 0; y < size - 1; y++) for (let x = 0; x < size - 1; x++) {
  open[y * size + x] = Number(surfaces.some(p => contains(p, x + .5, y + .5)));
}
function cellRange(lo, hi) {
  const a = Math.ceil(lo - .5), b = Math.floor(hi - .5);
  return a <= b ? [a, b] : [Math.floor((lo + hi) / 2), Math.floor((lo + hi) / 2)];
}
for (const [name, x, y] of layout.props) {
  if (!layout.solidProps.includes(name)) continue;
  const { span, depth } = layout.sprites[name];
  const [left, right] = cellRange(x + span[0], x + span[1]);
  const [top, bottom] = cellRange(y - depth, y);
  for (let j = top; j <= bottom; j++) for (let i = left; i <= right; i++) open[j * size + i] = 0;
}
function table(name) {
  return fs.readFileSync(path.join(dataDir, name + 'Table.csv'), 'utf8').split(/\r?\n/)
    .filter(line => /^\d+,/.test(line)).map(line => line.split(','));
}
function requireOpen(x, y, label) {
  if (!open[y * size + x]) throw Error(label + ' 막힘 (' + x + ', ' + y + ')');
}
function checkWalkArea() {
  const entry = table('Map').find(r => +r[0] === mapId);
  const [x0, y0, x1, y1] = entry.slice(4).map(Number);
  for (let y = y0; y <= y1; y++) for (let x = x0; x <= x1; x++) requireOpen(x, y, '숯고개 시작 구역');
  for (const r of table('Npc')) if (+r[1] === mapId) requireOpen(+r[2], +r[3], r[5]);
  for (const r of table('Portal')) {
    if (+r[1] === mapId) requireOpen(+r[2], +r[3], '귀환 포털');
    if (+r[5] === mapId) requireOpen(+r[6], +r[7], '도착 포털');
  }
  // 웹 클릭 이동과 같은 네 방향. 분리된 바닥이나 끊긴 계단은 이미지 반영 전에 찾는다.
  const queue = [y0 * size + x0], seen = new Set(queue);
  for (let i = 0; i < queue.length; i++) {
    const x = queue[i] % size, y = Math.floor(queue[i] / size);
    for (const [nx, ny] of [[x-1,y],[x+1,y],[x,y-1],[x,y+1]]) {
      if (nx < 0 || nx >= size || ny < 0 || ny >= size) continue;
      const k = ny * size + nx;
      if (open[k] && !seen.has(k)) { seen.add(k); queue.push(k); }
    }
  }
  for (let k = 0; k < open.length; k++) if (open[k] && !seen.has(k))
    throw Error('고립된 숯고개 보행 칸: ' + k % size + ',' + Math.floor(k / size));
  return seen.size;
}
function blockedRows() {
  const rectangles = [], last = new Map();
  for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
    if (open[y * size + x]) continue;
    const left = x;
    while (x + 1 < size && !open[y * size + x + 1]) x++;
    const key = left + ',' + x, previous = last.get(key);
    if (previous && previous[3] === y - 1) previous[3] = y;
    else {
      const rect = [left, y, x, y];
      rectangles.push(rect);
      last.set(key, rect);
    }
  }
  return rectangles.map(r => [mapId, ...r, 'quarry_solid'].join(','));
}
function manifest() {
  const sprites = {};
  if (!fs.existsSync(path.join(assetDir, layout.ground))) throw Error('채석장 바탕 그림 누락');
  const art = { ...layout.sprites };
  for (const [name, {w,h,ppu,flat}] of Object.entries(art)) {
    if (!fs.existsSync(path.join(assetDir, name + '.webp'))) throw Error('채석장 그림 누락: ' + name);
    sprites[name] = {src:'assets/charcoal-pass/' + name + '.webp', w, h, foot:h-2, ppu};
    if (flat) sprites[name].flat = true;
  }
  const actors = {};
  for (const name of [...layout.residents, ...Object.keys(layout.workers)]) {
    const file = 'resident_' + name + '.webp';
    if (!fs.existsSync(path.join(assetDir, file))) throw Error('숯고개 주민 그림 누락: ' + file);
    actors[name] = {src:'assets/charcoal-pass/' + file, w:layout.workers[name] ? 128 : 64, h:64, head:11, foot:58};
  }
  const map = {cells:size/1.5, cornerAssist:true, art:actors, residents:layout.residents, groundImage:'assets/charcoal-pass/' + layout.ground,
    fringe:{texture:'cave_a',ppu:24}, layers:[], objects:layout.props, workers:layout.workers, trees:[]};
  return '// 자동 생성 — tools/town/town17.js 및 build-charcoal-pass.js\nif (window.TOWN) {\n'
    + '  Object.assign(window.TOWN.sprites,' + JSON.stringify(sprites) + ');\n'
    + '  window.TOWN.maps[' + mapId + ']=' + JSON.stringify(map) + ';\n}\n';
}
const clickArea = checkWalkArea(), rows = blockedRows(), mapFile = path.join(assetDir, 'map.js');
const blockFile = path.join(dataDir, 'BlockTable.csv'), original = fs.readFileSync(blockFile, 'utf8');
const lines = original.trimEnd().split(/\r?\n/), ours = line => line.split(',')[0] === String(mapId);
const staleRows = lines.filter(ours).join('\n') !== rows.join('\n');
const output = manifest();
if (process.argv.includes('--check')) {
  if (staleRows || fs.readFileSync(mapFile, 'utf8') !== output) throw Error('숯고개를 다시 생성하세요');
} else {
  fs.writeFileSync(mapFile, output);
  if (staleRows) fs.writeFileSync(blockFile, [...lines.filter(line => !ours(line)), ...rows, ''].join(original.includes('\r\n') ? '\r\n' : '\n'));
}
console.log('숯고개: 연결된 보행 ' + clickArea + '칸 · 충돌 사각형 ' + rows.length + '개');
