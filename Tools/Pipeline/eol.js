'use strict';
// 줄 끝 · BOM 점검(12-17 공정 구멍 ⑨ — AI 가 CRLF 파일을 LF 로 다시 써서 굴 2층 · 친구 건마다 커밋 전에 손으로 되돌렸다)
//   쓰는 법(리포 뿌리에서): node Tools/Pipeline/eol.js [--fix]   종료 값 = 남은 문제가 있으면 1
//   공정은 시험을 돌리는 단계(테스트 · 구현 · 재현 · 수정)에서 시험 직전에 --fix 로 부른다(server.js). 구현 AI 도 검사를 뜨기 전에 부르라고 지시받는다
//   대상 = git status 에 나온 파일(고침 · 새 파일). 지운 파일 · 폴더(서브모듈) · 바이너리 · 빈 파일은 건너뛴다
//   규칙 — 커밋 전 점검 스크립트(MyDocs harden-p8/eolcheck.js · 다지기 여섯 건 커밋에 씀)를 옮김
//     고친 파일: BOM 이 HEAD 와 같다 · 줄 끝이 한 가지 · HEAD 에 CRLF 로만 든 파일(autocrlf 를 안 타고 들어간 CMakeLists 등)은 LF 가 없다
//     새 파일: 줄 끝이 한 가지 · .h/.cpp 는 UTF-8 BOM + CRLF(리포 CLAUDE.md — MSVC 가 BOM 없는 한글 소스를 CP949 로 읽는다)
//     HEAD 부터 줄 끝이 섞인 파일은 섞임을 안 본다(맞추면 안 바꾼 줄까지 diff 에 나온다)
//   --fix 가 고치는 꼴: BOM 은 HEAD 대로 넣거나 뺀다(런타임 INI 에 BOM 이 생긴 것도 뺀다) · 줄 끝은 CRLF 로(core.autocrlf=true 면 워킹트리 CRLF 가 정상).
//     autocrlf 가 꺼진 리포에서 HEAD 가 LF 인 파일만 LF 로
const fs = require('fs');
const path = require('path');
const { spawnSync } = require('child_process');

const BOM = Buffer.from([0xef, 0xbb, 0xbf]);
const hasBom = b => b.length >= 3 && b[0] === 0xef && b[1] === 0xbb && b[2] === 0xbf;
const isBinary = b => b.subarray(0, 8000).includes(0);
function eolOf(b) {
  let crlf = 0, lf = 0;
  for (let i = 0; i < b.length; i++) if (b[i] === 0x0a) { if (i && b[i - 1] === 0x0d) crlf++; else lf++; }
  return { crlf, lf };
}
// 줄 끝을 하나로 — latin1 은 바이트를 그대로 왕복한다(한글 UTF-8 · CP949 바이트를 안 건드린다)
const toEol = (b, crlf) => { const s = b.toString('latin1'); return Buffer.from(crlf ? s.replace(/\r?\n/g, '\r\n') : s.replace(/\r\n/g, '\n'), 'latin1'); };

function changedFiles(root) {
  const r = spawnSync('git', ['status', '--porcelain', '-z', '--untracked-files=all'], { cwd: root, encoding: 'utf8', maxBuffer: 1 << 28 });
  if (r.status !== 0) throw new Error('git status 실패: ' + (r.stderr || '').trim());
  const parts = r.stdout.split('\0'), out = [];
  for (let i = 0; i < parts.length; i++) {
    const e = parts[i];
    if (!e) continue;
    const code = e.slice(0, 2);
    out.push({ code, file: e.slice(3) });
    if (code[0] === 'R' || code[0] === 'C') i++;   // 옮긴 파일은 다음 칸이 옛 이름
  }
  return out;
}
function headBlob(root, file) {
  const r = spawnSync('git', ['show', 'HEAD:' + file], { cwd: root, encoding: 'buffer', maxBuffer: 1 << 28 });
  return r.status === 0 ? r.stdout : null;
}

// 돌려주는 값 = { seen 본 파일 · skipped 건너뜀 · problems [{file, what}] · fixed [file] · left [{file, what}] — 고친 뒤에도 남은 것 }
function run(root, { fix = false } = {}) {
  const autocrlf = (spawnSync('git', ['config', '--get', 'core.autocrlf'], { cwd: root, encoding: 'utf8' }).stdout || '').trim() === 'true';
  const res = { seen: 0, skipped: 0, problems: [], fixed: [], left: [] };
  for (const { code, file } of changedFiles(root)) {
    const abs = path.join(root, file);
    if (code.includes('D') || !fs.existsSync(abs) || !fs.statSync(abs).isFile()) { res.skipped++; continue; }
    const buf = fs.readFileSync(abs);
    if (!buf.length || isBinary(buf)) { res.skipped++; continue; }
    res.seen++;
    const head = code === '??' || code[0] === 'A' ? null : headBlob(root, file);
    const e = eolOf(buf), bom = hasBom(buf), probs = [];
    let wantBom = bom, wantCrlf = null;   // null = 줄 끝을 안 건드림
    if (!head) {
      const src = /\.(h|cpp)$/i.test(file);
      if (src && !bom) { probs.push('새 소스인데 BOM 없음'); wantBom = true; }
      if (src && e.lf) { probs.push(`새 소스인데 LF ${e.lf}줄`); wantCrlf = true; }
      else if (e.crlf && e.lf) { probs.push(`줄 끝 섞임 CRLF ${e.crlf} · LF ${e.lf}`); wantCrlf = autocrlf; }
    } else {
      const hbom = hasBom(head), he = eolOf(head);
      if (bom !== hbom) { probs.push(`BOM ${hbom ? '있음' : '없음'} → ${bom ? '있음' : '없음'}`); wantBom = hbom; }
      const headMixed = he.crlf && he.lf, headCrlf = he.crlf && !he.lf;
      if (!headMixed && headCrlf && e.lf) { probs.push(`HEAD 는 CRLF 인데 LF ${e.lf}줄`); wantCrlf = true; }
      else if (!headMixed && e.crlf && e.lf) { probs.push(`줄 끝 섞임 CRLF ${e.crlf} · LF ${e.lf}`); wantCrlf = autocrlf || headCrlf; }
    }
    if (!probs.length) continue;
    const what = probs.join(' · ');
    res.problems.push({ file, what });
    if (!fix) { res.left.push({ file, what }); continue; }
    let body = bom ? buf.subarray(3) : buf;
    if (wantCrlf !== null) body = toEol(body, wantCrlf);
    try {
      fs.writeFileSync(abs, wantBom ? Buffer.concat([BOM, body]) : body);
      res.fixed.push(file);
    } catch (err) { res.left.push({ file, what: `${what} — 못 고침(${err.code || err.message})` }); }
  }
  return res;
}
const summary = r => `줄 끝 · BOM 점검 — 바뀐 파일 ${r.seen}개 봄 · 건너뜀 ${r.skipped} · 문제 ${r.problems.length} · 고침 ${r.fixed.length} · 남음 ${r.left.length}`;

module.exports = { run, summary };

if (require.main === module) {
  const fix = process.argv.includes('--fix');
  const root = path.resolve(__dirname, '..', '..');
  const r = run(root, { fix });
  for (const p of r.problems) console.log(`${r.fixed.includes(p.file) ? '고침' : '✗'} ${p.file} — ${p.what}`);
  console.log(summary(r));
  process.exit(r.left.length ? 1 : 0);
}
