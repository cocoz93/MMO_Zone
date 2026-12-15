'use strict';
// 시험 DB 만들기 — 봇 테스트가 쓰는 gamedb_test · accountdb_test 를 리포의 스키마 두 장으로 만들고, 서버 계정 셋에 진짜 DB 와 같은 권한을 준다
//   쓰는 법(리포 뿌리에서): node Tools/Pipeline/make-test-db.js            → gamedb_test · accountdb_test
//                          node Tools/Pipeline/make-test-db.js --suffix _x_test   → gamedb_x_test · accountdb_x_test (이 스크립트 시험용)
//   먼저 있어야 하는 것: MySQL 8.0 · root 로그인 경로 mmo_root(봇 테스트 Db.h 가 쓰는 것) · Run/bin/DbPassword.local.ini(서버 계정 암호)
//   몇 번 돌려도 같다 — 스키마는 IF NOT EXISTS · 열 추가는 있는지 보고 더한다(MMOServer/MMOServer/DB/schema.sql 머리 주석).
//     계정은 없을 때만 만들고, 있으면 암호를 바꾸지 않는다
//   진짜 DB(gamedb · accountdb)는 건드리지 않는다 — 이름이 _test 로 안 끝나면 거절(봇 테스트 Db.h 와 같은 규칙)
//   계정 권한은 스키마 머리 주석에 적힌 것과 같다: game_server = 게임 DB 전체 SELECT · INSERT · UPDATE /
//     character_server = 명부 SELECT · INSERT · UPDATE, 캐릭터 SELECT · INSERT, 가방 SELECT / account_server = 계정 · 계정 우편 SELECT · INSERT · UPDATE
//   종료 값 = 0 됨 · 1 실패 · 2 쓰는 법
const fs = require('fs');
const path = require('path');
const { spawnSync } = require('child_process');

const ROOT = path.resolve(__dirname, '..', '..');
const args = process.argv.slice(2);
let suffix = '_test';
for (let i = 0; i < args.length; i++) {
  if (args[i] === '--suffix' && args[i + 1]) suffix = args[++i];
  else { console.error('쓰는 법: node Tools/Pipeline/make-test-db.js [--suffix _test]'); process.exit(2); }
}
if (!/^_[a-z0-9_]*_test$|^_test$/.test(suffix)) { console.error(`--suffix 는 _test 로 끝나야 한다(진짜 DB 를 건드리지 않게): ${suffix}`); process.exit(2); }

const MYSQL_DIR = process.env.MYSQL_DIR || 'C:/Program Files/MySQL/MySQL Server 8.0';
const MYSQL = path.join(MYSQL_DIR, 'bin', 'mysql.exe');
const G = 'gamedb' + suffix, A = 'accountdb' + suffix;
const fail = msg => { console.error('실패: ' + msg); process.exit(1); };

if (!fs.existsSync(MYSQL)) fail(`mysql.exe 가 없다: ${MYSQL} — MySQL 8.0 을 깔거나 MYSQL_DIR 환경 변수로 경로를 준다`);
const pwFile = path.join(ROOT, 'Run', 'bin', 'DbPassword.local.ini');
if (!fs.existsSync(pwFile)) fail('Run/bin/DbPassword.local.ini 가 없다 — 같은 폴더의 .example 을 복사해 Password= 를 채운다');
const pw = ((/^Password=(.*)$/m.exec(fs.readFileSync(pwFile, 'latin1')) || [])[1] || '').trim();
if (!pw) fail('Run/bin/DbPassword.local.ini 의 Password= 가 비어 있다');

// root 로 SQL 을 표준 입력으로 넘긴다 — 암호가 명령줄(프로세스 목록)에 안 남는다
function root(sql) {
  const r = spawnSync(MYSQL, ['--login-path=mmo_root', '--default-character-set=utf8mb4', '-N', '-B'], { input: sql, encoding: 'utf8' });
  if (r.error) fail('mysql 실행 못 함: ' + r.error.message);
  if (r.status !== 0) fail('mysql(root · 로그인 경로 mmo_root) 오류: ' + (r.stderr || '').trim() +
    '\n  로그인 경로가 없으면: "' + path.join(MYSQL_DIR, 'bin', 'mysql_config_editor.exe') + '" set --login-path=mmo_root --host=127.0.0.1 --user=root --password');
  return r.stdout;
}

// 스키마 두 장 — DB 이름만 바꾼다(낱말 경계 — gamedb_test 안의 gamedb 는 안 건드린다). 정보 스키마 조회의 'gamedb' 글자도 같이 바뀌어야 열 추가가 시험 DB 를 본다
const swap = t => t.replace(/\bgamedb\b/g, G).replace(/\baccountdb\b/g, A);
const sqlQ = s => "'" + s.replace(/\\/g, '\\\\').replace(/'/g, "\\'") + "'";
const schemas = ['MMOServer/MMOServer/DB/schema.sql', 'AccountServer/DB/schema.sql'];
for (const f of schemas) {
  root(swap(fs.readFileSync(path.join(ROOT, f), 'utf8')));
  console.log(`[ok]   스키마 ${f} → ${f.startsWith('Account') ? A : G}`);
}

// 계정 · 권한 — 지금 PC 의 계정과 같은 인증 방식(mysql_native_password). MySQL 8.4 는 이 방식이 기본으로 꺼져 있고 9.0 부터는 없다(8.4.0 릴리스 노트)
const users = ['game_server', 'character_server', 'account_server'];
let grants = users.map(u => `CREATE USER IF NOT EXISTS '${u}'@'127.0.0.1' IDENTIFIED WITH mysql_native_password BY ${sqlQ(pw)};`).join('\n') + '\n';
grants += `GRANT SELECT, INSERT, UPDATE ON \`${G}\`.* TO 'game_server'@'127.0.0.1';
GRANT SELECT, INSERT, UPDATE ON \`${G}\`.character_roster TO 'character_server'@'127.0.0.1';
GRANT SELECT, INSERT ON \`${G}\`.characters TO 'character_server'@'127.0.0.1';
GRANT SELECT ON \`${G}\`.inventory TO 'character_server'@'127.0.0.1';
GRANT SELECT, INSERT, UPDATE ON \`${A}\`.accounts TO 'account_server'@'127.0.0.1';
GRANT SELECT, INSERT, UPDATE ON \`${A}\`.account_mail TO 'account_server'@'127.0.0.1';
`;
root(grants);
console.log(`[ok]   계정 셋 · 권한 (${users.join(' · ')})`);

// 확인 — 서버 계정으로 실제로 들어가 본다(root 가 아니라)
function asUser(user, db, sql) {
  const r = spawnSync(MYSQL, ['-h', '127.0.0.1', '-u', user, db, '-N', '-B', '-e', sql], { encoding: 'utf8', env: Object.assign({}, process.env, { MYSQL_PWD: pw }) });
  return r.status === 0 ? r.stdout.trim() : null;
}
const checks = [['game_server', G, 'SELECT COUNT(*) FROM characters'], ['character_server', G, 'SELECT COUNT(*) FROM character_roster'], ['account_server', A, 'SELECT COUNT(*) FROM accounts']];
let bad = 0;
for (const [u, db, q] of checks) {
  const v = asUser(u, db, q);
  if (v === null) { bad++; console.log(`[FAIL] ${u} 로 ${db} 에 못 들어감 — 그 계정이 이미 다른 암호로 있으면 DbPassword.local.ini 와 맞춘다`); }
  else console.log(`[ok]   ${u} 로 ${db} 읽기 (${q.replace('SELECT COUNT(*) FROM ', '')} ${v}줄)`);
}
process.exit(bad ? 1 : 0);
