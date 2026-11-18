'use strict';
// 전사 왼쪽 시트를 칸마다 좌우로 뒤집어 오른쪽 시트를 만든다.
//   정지 그림의 오른쪽도 왼쪽을 뒤집은 것이라(art-tone/pixellab 시험 5 · idle.png 1칸과 3칸 픽셀 일치) 같은 규칙을 따른다.
//   칸 안에서 x → (칸-1-x) 로 옮기므로 발 기준점 (80,133) 은 왼쪽과 같은 값을 쓴다.
//   칼은 왼손에 쥔 모습이 된다 — 정지 그림 오른쪽과 같다.
//   ★ 2026-11-17부터 오른쪽 정지(idle.png 3칸)·공격(attack-east.png)은 칼을 오른손에 쥐게 따로 그렸다(README). 이 도구는 걷기·궤적에만 쓸 것 —
//     공격 시트에 돌리면 새 그림을 왼손 판으로 덮는다(옛 판 사본 attack-east-mirror.png).
//   쓰기: node tools/warrior88/mirror.js <왼쪽.png> <오른쪽.png> [칸=160]
const fs = require('fs'), path = require('path');
const { decode, encode } = require('../lpc/png.js');

const [src, dst, cellArg] = process.argv.slice(2);
if (!src || !dst) { console.error('쓰기: node tools/warrior88/mirror.js <왼쪽.png> <오른쪽.png> [칸=160]'); process.exit(1); }
const F = Number(cellArg || 160);
const im = decode(fs.readFileSync(src));
if (im.h !== F || im.w % F) throw new Error(`칸 ${F}px 로 안 나뉜다: ${im.w}×${im.h}`);

const out = Buffer.alloc(im.data.length);
for (let y = 0; y < im.h; y++) for (let x = 0; x < im.w; x++) {
  const mx = Math.floor(x / F) * F + (F - 1 - (x % F));   // 칸 차례는 그대로, 칸 안만 뒤집는다
  const s = (y * im.w + x) * 4, d = (y * im.w + mx) * 4;
  im.data.copy(out, d, s, s + 4);
}
fs.writeFileSync(dst, encode({ w: im.w, h: im.h, data: out }));
console.log(`${path.basename(src)} → ${path.basename(dst)} · ${im.w / F}칸`);
