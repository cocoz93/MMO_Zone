'use strict';
// 수정안 손으로 넣기(시험 · 손 확인용) — fixes/<이름>.json 의 edits 를 작업 사본에 그대로 넣는다. 가짜 수정기(조각 10)가 오기 전, 「손으로 넣은 빌드」를 만드는 자리
//   쓰는 법: node test/apply-fix.js <수정안.json> <작업 폴더>   — 끝 코드 0 넣음 · 1 찾는 글이 없거나 둘 이상 · 2 인자 틀림
//   찾기는 줄바꿈을 LF 로 맞춰 하고, 파일의 원래 줄바꿈(CRLF · LF)과 첫머리 BOM 은 그대로 둔다. 찾는 글은 정확히 한 번 있어야 한다
const fs = require('fs');
const path = require('path');

function applyFix(fixFile, workDir) {
  const fix = JSON.parse(fs.readFileSync(fixFile, 'utf8'));
  const done = [];
  for (const e of fix.edits || []) {
    const f = path.join(workDir, e.file);
    if (!fs.existsSync(f)) return { ok: false, why: `파일 없음: ${f}` };
    let raw = fs.readFileSync(f, 'utf8');
    const bom = raw.charCodeAt(0) === 0xfeff ? '﻿' : '';
    if (bom) raw = raw.slice(1);
    const crlf = raw.includes('\r\n');
    const text = raw.replace(/\r\n/g, '\n');
    const find = e.find.replace(/\r\n/g, '\n'), repl = e.replace.replace(/\r\n/g, '\n');
    const n = text.split(find).length - 1;
    if (n !== 1) return { ok: false, why: `${e.file}: 찾는 글이 ${n}번 있음(정확히 한 번이어야 함)` };
    const out = text.replace(find, () => repl);
    fs.writeFileSync(f, bom + (crlf ? out.replace(/\n/g, '\r\n') : out));
    done.push(e.file);
  }
  return { ok: true, id: fix.id, files: [...new Set(done)] };
}

if (require.main === module) {
  const [fixFile, workDir] = process.argv.slice(2);
  if (!fixFile || !workDir) { console.error('쓰는 법: node test/apply-fix.js <수정안.json> <작업 폴더>'); process.exitCode = 2; }
  else {
    const r = applyFix(path.resolve(fixFile), path.resolve(workDir));
    console.log(r.ok ? `넣음 ${r.id} — ${r.files.join(' · ')}` : `못 넣음 — ${r.why}`);
    process.exitCode = r.ok ? 0 : 1;
  }
}

module.exports = { applyFix };
