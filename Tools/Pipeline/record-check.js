'use strict';
// 공정 필수 검사 기록 — 기능마다 명령이 다른 검사(웹 왕복 · 기능 끈 빌드)를 돌리고 결과 파일 한 장을 남긴다
//   쓰는 법(리포 뿌리에서): node Tools/Pipeline/record-check.js <web|featureOff> -- <명령> [인자...]
//   결과 = build-vs/pipeline-checks/<종류>-<시각>.json(끝 코드 · 소스 지문 · 출력 끝 64KB). 화면의 「결과 파일」 칸에 이 경로를 넣는다
//   종료 값 = 돌린 명령의 끝 코드 그대로
const fs = require('fs');
const path = require('path');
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
const before = sourceHash(ROOT);
const r = spawnSync(cmd[0], cmd.slice(1), { cwd: ROOT, encoding: 'utf8', maxBuffer: 64 << 20 });
const log = (r.stdout || '') + (r.stderr || '') + (r.error ? '실행 못 함: ' + r.error.message + '\n' : '');
process.stdout.write(log);
const after = sourceHash(ROOT);
const dir = path.join(ROOT, 'build-vs', 'pipeline-checks');
fs.mkdirSync(dir, { recursive: true });
const at = new Date();
const file = path.join(dir, `${kind}-${new Date(at - at.getTimezoneOffset() * 60000).toISOString().replace(/[-:]/g, '').replace('T', '-').slice(0, 15)}.json`);
const exit = r.status === null ? -1 : r.status;
fs.writeFileSync(file, JSON.stringify({ kind, cmd, exit, ok: exit === 0 && before === after, sourceHash: after, webHash: sourceHash(ROOT, WEB_FILES), at: at.toISOString(), log: log.slice(-65536) }, null, 2));
if (before !== after) console.log('★ 도는 중에 소스가 바뀌어 통과로 안 남김');
console.log('결과 파일: ' + path.relative(ROOT, file).replace(/\\/g, '/'));
process.exit(exit);
