'use strict';
// 공정 필수 검사 기록 — 기능마다 명령이 다른 검사(웹 왕복 · 기능 끈 빌드)를 돌리고 결과 파일 한 장을 남긴다
//   쓰는 법(리포 뿌리에서): node Tools/Pipeline/record-check.js <web|featureOff> -- <명령> [인자...]
//   결과 = build-vs/pipeline-checks/<종류>-<시각>.json(끝 코드 · 소스 지문 · 출력 끝 64KB). 화면의 「결과 파일」 칸에 이 경로를 넣는다
//   종료 값 = 돌린 명령의 끝 코드 그대로
//   featureOff 는 Run/bin 을 떠 두고 되돌린다(12-17 공정 구멍 ⑥ — 기능 끈 빌드도 출력 자리가 Run/bin 이라 서버 exe · pdb 를 덮어, 배후 이동 · 강화 · 결투 건마다 AI 가 백업 스크립트를 새로 짰다)
//     명령 전에 Run/bin 의 exe · pdb · dll 을 build-vs/pipeline-checks/runbin-<시각>/ 에 복사 → 끝나면 내용이 바뀐 것만 되돌리고 지문으로 확인 · 수정 시각도 원래대로
//     (지금 시각으로 두면 다음 증분 빌드가 옛 exe 를 최신으로 보고 안 짓는다). 다 되돌렸으면 사본을 지우고, 못 되돌렸으면 통과로 안 남기고 사본 자리를 알린다
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const { spawnSync } = require('child_process');
const { sourceHash, WEB_FILES } = require('../../Tests/BotTest/bot-tool-common.js');

const ROOT = path.resolve(__dirname, '..', '..');
const args = process.argv.slice(2);
const cut = args.indexOf('--');
const kind = args[0];
if (!['web', 'featureOff'].includes(kind) || cut !== 1 || args.length < 3) {
  console.error('쓰는 법: node Tools/Pipeline/record-check.js <web|featureOff> -- <명령> [인자...]');
  process.exit(2);
}
const cmd = args.slice(cut + 1);
const dir = path.join(ROOT, 'build-vs', 'pipeline-checks');
fs.mkdirSync(dir, { recursive: true });
const stampOf = t => new Date(t - t.getTimezoneOffset() * 60000).toISOString().replace(/[-:]/g, '').replace('T', '-').slice(0, 15);
const BIN = path.join(ROOT, 'Run', 'bin');
const binFiles = () => { try { return fs.readdirSync(BIN).filter(f => /\.(exe|pdb|dll)$/i.test(f) && fs.statSync(path.join(BIN, f)).isFile()); } catch (e) { return []; } };
const fileSha = p => crypto.createHash('sha256').update(fs.readFileSync(p)).digest('hex');
let saved = null;
if (kind === 'featureOff') {
  const bak = path.join(dir, `runbin-${stampOf(new Date())}`);
  fs.mkdirSync(bak, { recursive: true });
  saved = { bak, files: binFiles().map(f => { const p = path.join(BIN, f), s = fs.statSync(p); fs.copyFileSync(p, path.join(bak, f)); return { f, sha: fileSha(p), atime: s.atime, mtime: s.mtime }; }) };
  console.log(`Run/bin 떠 둠 — ${saved.files.length}개 → ${path.relative(ROOT, bak).replace(/\\/g, '/')}`);
}
const before = sourceHash(ROOT);
const r = spawnSync(cmd[0], cmd.slice(1), { cwd: ROOT, encoding: 'utf8', maxBuffer: 64 << 20 });
const log = (r.stdout || '') + (r.stderr || '') + (r.error ? '실행 못 함: ' + r.error.message + '\n' : '');
process.stdout.write(log);
const after = sourceHash(ROOT);
let runBin = null;
if (saved) {
  const changed = [], failed = [];
  for (const x of saved.files) {
    const p = path.join(BIN, x.f);
    let now = null;
    try { now = fileSha(p); } catch (e) { /* 지워짐 */ }
    if (now === x.sha) continue;
    changed.push(x.f);
    try {
      fs.copyFileSync(path.join(saved.bak, x.f), p);
      fs.utimesSync(p, x.atime, x.mtime);
      if (fileSha(p) !== x.sha) failed.push(x.f + '(지문 다름)');
    } catch (e) { failed.push(`${x.f}(${e.code || e.message})`); }
  }
  const added = binFiles().filter(f => !saved.files.some(x => x.f === f));   // 끈 빌드가 새로 만든 것 — 원래 없던 파일이라 되돌릴 것이 없다(기록만)
  runBin = { saved: saved.files.length, changed, restored: !failed.length, failed, added };
  if (!failed.length) { for (const x of saved.files) fs.unlinkSync(path.join(saved.bak, x.f)); fs.rmdirSync(saved.bak); }
  console.log(failed.length ? `★ Run/bin 을 다 못 되돌림: ${failed.join(' · ')} — 사본 ${path.relative(ROOT, saved.bak)} 에서 손으로` : `Run/bin 되돌림 — 바뀐 ${changed.length}개${changed.length ? ': ' + changed.join(' · ') : ''} · 새로 생김 ${added.length}`);
}
const at = new Date();
const file = path.join(dir, `${kind}-${stampOf(at)}.json`);
const exit = r.status === null ? -1 : r.status;
fs.writeFileSync(file, JSON.stringify({ kind, cmd, exit, ok: exit === 0 && before === after && (!runBin || runBin.restored), sourceHash: after, webHash: sourceHash(ROOT, WEB_FILES), runBin, at: at.toISOString(), log: log.slice(-65536) }, null, 2));
if (before !== after) console.log('★ 도는 중에 소스가 바뀌어 통과로 안 남김');
console.log('결과 파일: ' + path.relative(ROOT, file).replace(/\\/g, '/'));
process.exit(exit);
