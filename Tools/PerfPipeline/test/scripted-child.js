'use strict';
// 시험 전용 대본 연결부의 자식(플랜 조각 19) — 판 하나가 되는 작은 진짜 프로세스. 대본의 값을 보고 파일로 내거나, 죽거나, 멈춘다
//   쓰는 법: node scripted-child.js --script <대본> --scene <장면> --out-dir <폴더> [--seq N --role old|new --pair P --attempt A] [--capture] [--<열쇠> <값> …]
//   값 고르기 — 대본의 defaults ← scenes[장면] ← roles[role] ← runs[seq] 순으로 덮는다(뒤가 이김 · 객체는 한 단 합침)
//   값 꼴(primary · secondary · control 의 값) — 수 · 배열(pair 번째, 넘치면 되풀이) · { base, jitter_pct, drift_pct }
//     jitter_pct = seq 로 정한 흔들림(-1 ~ 1 × 폭) · drift_pct = seq 에 비례하는 흐름 — 같은 seq 면 늘 같은 값(결정적)
//   end — ok(보고를 쓰고 0) · die(보고 없이 exit_code, 기본 3) · hang(끝없이 기다림 — 측정기가 시간 초과로 끈다) · noreport(보고 없이 0)
//   applied — 적용된 설정을 넘긴 것과 다르게 꾸민다(「넘긴 설정과 다름」 시험). --capture 면 output(줄 배열)을 output.txt 로 쓰고 끝
//   segments — 장시간 판의 구간 끝 메모리(조각 13) · moved — 연결부의 「막는 쪽이 판정 지표 밖으로 옮겨 감」 알림(조각 13 반복이 멈춘다)
const fs = require('fs');
const path = require('path');

function parse(argv) {
  const o = {};
  for (let i = 0; i < argv.length; i++) {
    if (!argv[i].startsWith('--')) continue;
    const k = argv[i].slice(2), v = argv[i + 1];
    if (v === undefined || v.startsWith('--')) o[k] = true; else { o[k] = v; i++; }
  }
  return o;
}

const isObj = v => !!v && typeof v === 'object' && !Array.isArray(v);
function merge(...parts) {
  const out = {};
  for (const p of parts) {
    if (!isObj(p)) continue;
    for (const [k, v] of Object.entries(p)) out[k] = isObj(v) && isObj(out[k]) && !('base' in v) ? Object.assign({}, out[k], v) : v;
  }
  return out;
}

// seq 로 정한 -1 ~ 1 — 판마다 다르고 같은 seq 면 같다
function unit(seq, salt) {
  let x = (Math.imul((seq + 1) * 2654435761 ^ salt, 2246822519) >>> 0) || 1;
  for (let i = 0; i < 4; i++) { x ^= x << 13; x >>>= 0; x ^= x >>> 17; x ^= x << 5; x >>>= 0; }
  return (x % 2000001) / 1000000 - 1;
}
function valueOf(v, ctx, salt) {
  if (Array.isArray(v)) return v.length ? valueOf(v[((ctx.pair % v.length) + v.length) % v.length], ctx, salt) : null;
  if (isObj(v) && 'base' in v) {
    let x = Number(v.base) * (1 + (Number(v.drift_pct) || 0) / 100 * ctx.seq);
    if (v.jitter_pct) x *= 1 + Number(v.jitter_pct) / 100 * unit(ctx.seq, salt);
    return x;
  }
  return v;
}

function main() {
  const a = parse(process.argv.slice(2));
  const script = JSON.parse(fs.readFileSync(a.script, 'utf8'));
  const seq = Number(a.seq) || 1, pair = Number(a.pair) || 0, role = a.role || null;
  const v = merge(script.defaults, (script.scenes_values || {})[a.scene], role && (script.roles || {})[role], (script.runs || {})[String(seq)]);
  const ctx = { seq, pair };
  if (a.capture) {
    // output = 줄 배열 그대로(값 꼴의 「배열 = 쌍 자리마다」를 안 탄다 — 녹음에는 쌍 자리가 없고, 그 규칙이면 배열이 줄 하나로 줄어 죽었다)
    const o = v.output;
    const lines = o === undefined || o === null ? [] : Array.isArray(o) ? o.map(String) : [String(o)];
    fs.writeFileSync(path.join(a['out-dir'], 'output.txt'), lines.map(l => l + '\n').join(''));
    return 0;
  }
  const end = v.end || 'ok';
  if (end === 'hang') { setInterval(() => {}, 1 << 30); return null; }
  if (end === 'die') return Number.isInteger(v.exit_code) ? v.exit_code : 3;
  if (end === 'noreport') return 0;
  // 넘긴 설정 그대로 되돌려 주되, 대본의 applied 로 덮어 「적용이 다름」을 꾸민다
  const args = {};
  for (const [k, x] of Object.entries(a)) if (!['script', 'out-dir', 'capture'].includes(k)) args[k.replace(/-/g, '_')] = x;
  const control = {};
  for (const [k, x] of Object.entries(v.control || {})) control[k] = valueOf(x, ctx, 3);
  const rep = {
    tool: 'scripted-child', pid: process.pid,
    primary: valueOf(v.primary, ctx, 1), secondary: valueOf(v.secondary, ctx, 2), control,
    required: v.required || null, passed: v.passed || null,
    applied: Object.assign(args, v.applied || {}),
    phases: v.phases || null, segments: v.segments || null, moved: v.moved || null,
  };
  fs.writeFileSync(path.join(a['out-dir'], 'report.json'), JSON.stringify(rep, null, 2) + '\n');
  return Number.isInteger(v.exit_code) ? v.exit_code : 0;
}

const code = main();
if (code !== null) process.exitCode = code;
