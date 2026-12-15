'use strict';
// 결과 같음(플랜 5절) — 장면마다 녹음 셋(고치기 전 둘 · 고친 하나)을 견줘 같음 · 다름 · 못 읽음 + 「못 본 것」. 판정(judgeScene)은 순수 함수, 녹음 뜨기는 연결부(capture)
//   exact      녹음이 바이트 그대로 같음. 고치기 전 둘이 서로 다르면 연결부의 「결정적」 약속이 거짓 → 못 읽음
//   counts     종류마다 수가 폭 안 — d = max(|기준1 − 기준2|, 평균의 5%, 3), 고친 쪽이 [작은 쪽 − d, 큰 쪽 + d] 안이면 같음(녹스 load_compare.ps1:163-173)
//              녹음 줄 = 「<시각> C->S|S->C <종류> …」. 서버→클라 줄만 세고, 클라가 마지막으로 보낸 시각 뒤의 꼬리는 안 센다(:119-133)
//              셋 중 하나라도 종류 수가 minKinds 미만이면 못 읽음(:159-161)
//   invariants 녹음 없이 연결부가 낸 불변 조건만
//   불변 조건(약속 7 — 연결부의 invariants 배열)
//     { name, keep: '<종류>' }  counts 전용 — 「이 종류는 한 건이라도 빠지면 다름」(5절): 고친 쪽 수 < 고치기 전 둘 중 작은 쪽이면 다름. 폭이 못 보는 「2건 → 0건」 · 「100건 → 95건」을 잡는다
//                               — 늘어난 것은 빠짐이 아니라 안 봄. 수가 시각에 흔들리지 않는 종류(접속 성공 같은)에만 걸 것
//     { name }                  녹음 결과의 checks[name] 이 참(기능 시험 통과 등) — 고치기 전이 거짓 · 없음이면 못 읽음, 고친 쪽이 거짓이면 다름
//   녹음마다 실제로 쓴 실행 파일의 지문(exe_sha256)이 넘긴 묶음의 파일 지문 가운데 하나여야 한다 — 아니면 못 읽음
const fs = require('fs');
const { EXIT } = require('./paths');

const LABEL = { same: '같음', different: '다름', unreadable: '못 읽음' };
// 방식마다 못 보는 것(5절 표) — 채택 기록의 「결과 같음 — 못 본 것」 칸. 연결부가 낸 것(adapter_not_seen)은 따로 그대로 남긴다
const NOT_SEEN = {
  exact: [],
  counts: ['순서', '내용', '받는 사람', '폭보다 작은 빠짐'],
  invariants: ['조건으로 적지 않은 모든 것'],
};
const ROLE = ['기준1', '기준2', '고친'];

// counts 녹음 읽기 — 읽은 줄 · 센 줄 · 잘라 낸 꼬리를 같이 낸다(0 이 「없었다」인지 「못 읽었다」인지 가르게)
function parseCounts(text) {
  const rows = [];
  let lines = 0;
  for (const ln of String(text).split(/\r?\n/)) {
    if (!ln.trim()) continue;
    lines++;
    const m = /^(\S+)\s+(C->S|S->C)\s+(\S+)/.exec(ln);
    if (m) rows.push({ t: m[1], dir: m[2], kind: m[3] });
  }
  const numeric = rows.every(r => /^\d+(\.\d+)?$/.test(r.t));
  const after = (a, b) => (numeric ? Number(a) > Number(b) : a > b);
  let lastCs = null;
  for (const r of rows) if (r.dir === 'C->S' && (lastCs === null || after(r.t, lastCs))) lastCs = r.t;
  if (lastCs === null) return { ok: false, why: `클라→서버 줄이 없음(읽은 줄 ${lines} · 알아본 줄 ${rows.length})`, lines };
  const counts = {};
  let counted = 0, tail = 0;
  for (const r of rows) {
    if (r.dir !== 'S->C') continue;
    if (after(r.t, lastCs)) { tail++; continue; }
    counts[r.kind] = (counts[r.kind] || 0) + 1;
    counted++;
  }
  return { ok: true, counts, kinds: Object.keys(counts).length, lines, counted, tail, last_cs: lastCs };
}

// 폭 — 녹스가 굴린 값 그대로
function widthOf(b1, b2) { return Math.max(Math.abs(b1 - b2), 0.05 * (b1 + b2) / 2, 3); }
function countsDiff(c1, c2, cf) {
  const keys = [...new Set([...Object.keys(c1), ...Object.keys(c2), ...Object.keys(cf)])].sort();
  return keys.map(k => {
    const b1 = c1[k] || 0, b2 = c2[k] || 0, f = cf[k] || 0, d = widthOf(b1, b2);
    const lo = Math.min(b1, b2) - d, hi = Math.max(b1, b2) + d;
    return { kind: k, b1, b2, fresh: f, lo, hi, ok: f >= lo && f <= hi };
  });
}
// 바이트가 처음 갈리는 줄 — 「다름」 의 근거로 한 줄
function firstDiff(a, b) {
  const la = a.toString('utf8').split('\n'), lb = b.toString('utf8').split('\n');
  for (let i = 0; i < Math.max(la.length, lb.length); i++) if (la[i] !== lb[i]) return { line: i + 1, old: la[i] === undefined ? null : la[i].replace(/\r$/, ''), new: lb[i] === undefined ? null : lb[i].replace(/\r$/, '') };
  return null;
}
const asBuf = d => (Buffer.isBuffer(d) ? d : d === undefined || d === null ? null : Buffer.from(String(d), 'utf8'));
const shasOf = b => (b && b.files ? Object.values(b.files) : []);

// 장면 하나의 판정 — recs = [기준1, 기준2, 고친] · 각 { ok, why?, exe_sha256, data?(Buffer|글), checks?, not_seen? }
//   돌려주는 것 = { kind, label, why, mode, not_seen, adapter_not_seen, read, diffs, invariants }
function judgeScene({ mode, recs, minKinds = null, invariants = [], oldBundle, newBundle }) {
  const out = { mode, not_seen: NOT_SEEN[mode] ? NOT_SEEN[mode].slice() : null, adapter_not_seen: [...new Set(recs.flatMap(r => (r && r.not_seen) || []))], read: [], diffs: [], invariants: [] };
  const done = (kind, why) => Object.assign(out, { kind, label: LABEL[kind], why });
  if (!NOT_SEEN[mode]) return done('unreadable', `모르는 방식 ${mode} — exact · counts · invariants 중 하나`);
  if (!Array.isArray(recs) || recs.length !== 3) return done('unreadable', '녹음이 셋이 아님(고치기 전 둘 · 고친 하나)');
  for (let i = 0; i < 3; i++) if (!recs[i] || !recs[i].ok) return done('unreadable', `녹음 ${ROLE[i]} 을 못 뜸 — ${(recs[i] && recs[i].why) || '까닭 없음'}`);
  // 녹음이 실제로 쓴 실행 파일 — 넘긴 묶음의 것이어야 한다
  for (let i = 0; i < 3; i++) {
    const b = i < 2 ? oldBundle : newBundle, sha = recs[i].exe_sha256;
    if (!sha || !shasOf(b).includes(sha)) return done('unreadable', `녹음 ${ROLE[i]} 이 쓴 실행 파일(${String(sha).slice(0, 12)})이 넘긴 ${i < 2 ? '옛' : '새'} 묶음의 파일이 아님`);
  }
  for (const inv of invariants) {
    if (!inv || typeof inv.name !== 'string') return done('unreadable', '불변 조건에 이름이 없음');
    if (inv.keep !== undefined && mode !== 'counts') return done('unreadable', `불변 조건 ${inv.name} — keep 은 counts 방식에서만 볼 수 있음(종류 수가 있어야 함)`);
  }
  const different = [];
  if (mode === 'exact') {
    const d = recs.map(r => asBuf(r.data));
    for (let i = 0; i < 3; i++) if (!d[i]) return done('unreadable', `녹음 ${ROLE[i]} 에 내용이 없음`);
    out.read = d.map((x, i) => ({ role: ROLE[i], bytes: x.length }));
    if (!d[0].equals(d[1])) { out.diffs.push(Object.assign({ between: '기준1 · 기준2' }, firstDiff(d[0], d[1]))); return done('unreadable', '고치기 전 둘이 서로 다름 — 연결부의 「결정적」 약속이 거짓'); }
    if (!d[0].equals(d[2])) { const f = firstDiff(d[0], d[2]); out.diffs.push(Object.assign({ between: '기준1 · 고친' }, f)); different.push(f ? `${f.line}째 줄부터 다름` : '바이트가 다름'); }
  }
  let parsed = null;
  if (mode === 'counts') {
    parsed = recs.map(r => parseCounts(asBuf(r.data) ? asBuf(r.data).toString('utf8') : ''));
    for (let i = 0; i < 3; i++) if (!parsed[i].ok) return done('unreadable', `녹음 ${ROLE[i]} — ${parsed[i].why}`);
    out.read = parsed.map((p, i) => ({ role: ROLE[i], lines: p.lines, counted: p.counted, tail: p.tail, kinds: p.kinds }));
    if (Number.isInteger(minKinds)) for (let i = 0; i < 3; i++) if (parsed[i].kinds < minKinds) return done('unreadable', `녹음 ${ROLE[i]} 의 서버→클라 종류가 ${parsed[i].kinds}개 — 최소 ${minKinds}개(출력을 못 읽었거나 클라가 못 들어감)`);
    const rows = countsDiff(parsed[0].counts, parsed[1].counts, parsed[2].counts);
    out.diffs = rows.filter(r => !r.ok);
    out.kinds = rows.length;
    if (out.diffs.length) different.push(`종류 ${out.diffs.map(r => `${r.kind}(기준 ${r.b1} · ${r.b2} · 고친 ${r.fresh})`).join(' · ')} 가 폭 밖`);
  }
  // 불변 조건
  for (const inv of invariants) {
    if (inv.keep !== undefined) {
      const [a, b, f] = parsed.map(p => p.counts[inv.keep] || 0);
      const ok = f >= Math.min(a, b);
      out.invariants.push({ name: inv.name, keep: inv.keep, base: [a, b], fresh: f, ok });
      if (!ok) different.push(`불변 조건 ${inv.name} — 빠지면 안 되는 종류 ${inv.keep} 가 ${a} · ${b} → ${f}건`);
      continue;
    }
    const v = recs.map(r => (r.checks || {})[inv.name]);
    out.invariants.push({ name: inv.name, values: v });
    for (let i = 0; i < 2; i++) if (v[i] !== true) return done('unreadable', `불변 조건 ${inv.name} — 고치기 전 녹음 ${ROLE[i]} 에서 ${v[i] === false ? '거짓' : '값 없음'}(기준이 깨짐)`);
    if (v[2] === undefined || v[2] === null) return done('unreadable', `불변 조건 ${inv.name} — 고친 쪽 값 없음`);
    if (v[2] !== true) different.push(`불변 조건 ${inv.name} — 고친 쪽에서 거짓`);
  }
  return different.length ? done('different', different.join(' · ')) : done('same', null);
}

// 연결부의 녹음 결과 → 판정에 넣을 꼴(file 이 있으면 바이트를 읽는다)
function loadCapture(cap) {
  if (!cap || !cap.ok) return Object.assign({ ok: false, why: cap && cap.exit !== undefined ? `끝 코드 ${cap.exit}` : '녹음 실패' }, cap || {});
  let data = cap.data;
  if (data === undefined && cap.file) {
    try { data = fs.readFileSync(cap.file); } catch (e) { return Object.assign({}, cap, { ok: false, why: `녹음 파일을 못 읽음 — ${e.message}` }); }
  }
  return Object.assign({}, cap, { data });
}

// 장면들의 판정 → 끝 코드. 다름이 하나라도 있으면 1(막힘 — 되돌리고 미결) · 없고 못 읽음이 있으면 4 · 전부 같음이면 0. 장면이 없으면 못 읽음(빈 것을 같음으로 안 넘김)
function exitOfSame(results) {
  const ks = results.map(r => r.kind);
  if (ks.includes('different')) return EXIT.blocked;
  if (ks.length === 0 || ks.some(k => k !== 'same')) return EXIT.unreadable;
  return EXIT.ok;
}

module.exports = { LABEL, NOT_SEEN, parseCounts, widthOf, countsDiff, judgeScene, loadCapture, exitOfSame };
