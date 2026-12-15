'use strict';
// 봇 테스트 — DB 업그레이드 시험(bot_db_upgrade · DbUpgradeTest.cpp)의 기준 DB 를 뜬다 (12-15 공정 다지기 4-C)
//   쓰는 법(리포 뿌리에서): node Tests/BotTest/db-fixture.js   → Tests/BotTest/fixtures/gamedb.sql · accountdb.sql
//   언제: 컨텐츠 하나가 공정을 다 통과할 때마다 — 공정 도구(Tools/Pipeline/server.js)가 마지막 단계 승인 뒤 부른다. 그 판이 다음 건의 「옛 버전」이 된다
//
//   무엇을: gamedb_test · accountdb_test 의 모든 테이블 구조 + 줄은 일부만
//     gamedb    — character_id 열이 있는 테이블마다 ⑴ 개발용 입장 대역(2^31 이상 · 1조 미만 = 봇 테스트가 심는 9000억대) 캐릭터의 줄
//                 ⑵ 그 테이블에서 번호가 가장 큰 캐릭터 10명(TOP)의 줄. ⑴ 은 시험 봇이 개발용 입장으로 들어가 가방 · 창고 · 돈을 대 보는 캐릭터,
//                 ⑵ 는 우편 · 퀘스트처럼 ⑴ 에 줄이 없는 테이블도 비지 않게(12-15 — 우편 · 퀘스트 시험은 정식 입장 캐릭터를 써서 ⑴ 에 0줄이었다)
//     accountdb — account_id 열이 있는 테이블마다 번호가 가장 큰 계정 10개(TOP)의 줄
//     빈 테이블에 열을 더하는 것과 줄이 있는 테이블에 더하는 것은 다르다(NOT NULL · 고유 색인) — 그래서 테이블마다 줄을 남긴다
//   왜 일부만: 통째로 뜨면 20MB(12-15 실측 — 계정 우편만 16.9MB)라 컨텐츠마다 새로 뜨는 파일로 리포에 못 둔다. 고른 판은 수백 KB
//   비밀값: accounts 에 암호 칸이 없다(login_name · 시각뿐 — AccountServer/DB/schema.sql). 서버 계정 암호는 DB 안에 없다
//   바이너리 칸은 16진수(--hex-blob)로 — 파일이 글자로만 남아 git 이 텍스트로 다룬다
const fs = require('fs');
const path = require('path');
const { spawnSync } = require('child_process');

const ROOT = path.resolve(__dirname, '..', '..');
const OUT = path.join(__dirname, 'fixtures');
const MYSQL_DIR = process.env.BOTTEST_MYSQL ? path.dirname(process.env.BOTTEST_MYSQL) : 'C:\\Program Files\\MySQL\\MySQL Server 8.0\\bin';
const MYSQL = path.join(MYSQL_DIR, 'mysql.exe'), DUMP = path.join(MYSQL_DIR, 'mysqldump.exe');
const DEV_FIRST = 2147483648, DEV_END = 1000000000000;   // EntryHandler.h DEV_CHARACTER_ID_MIN · ROSTER_CHARACTER_ID_FIRST
const TOP = 10;
const BASE = ['--login-path=mmo_root', '--default-character-set=utf8mb4'];
const DUMP_OPT = [...BASE, '--skip-dump-date', '--skip-comments', '--no-tablespaces', '--single-transaction', '--order-by-primary', '--hex-blob', '--set-gtid-purged=OFF'];

function run(exe, args) {
  const r = spawnSync(exe, args, { encoding: 'buffer', maxBuffer: 256 * 1024 * 1024 });
  if (r.error || r.status !== 0) throw new Error(`${path.basename(exe)} ${args.filter(a => !a.startsWith('--login')).join(' ')} 실패: ${r.error ? r.error.message : r.stderr.toString('utf8').trim()}`);
  return r.stdout;
}
const query = sql => run(MYSQL, [...BASE, '-N', '-B', '-e', sql]).toString('utf8').split(/\r?\n/).filter(Boolean);
const tablesWith = (db, col) => query(`SELECT TABLE_NAME FROM information_schema.COLUMNS WHERE TABLE_SCHEMA='${db}' AND COLUMN_NAME='${col}' ORDER BY TABLE_NAME`);

// base = 늘 싣는 범위(없으면 null) — 거기에 테이블마다 그 열 값이 가장 큰 TOP 개를 더한다. 테이블마다 mysqldump 를 따로 부른다(--where 가 테이블마다 달라서)
function dump(db, col, base) {
  if (!/_test$/.test(db)) throw new Error('시험 DB 가 아니라 거부: ' + db);
  const out = [Buffer.from(`-- 기준 DB — ${db} 구조 전부 + ${col} 열이 있는 테이블의 줄 일부 (Tests/BotTest/db-fixture.js 가 뜸 · 손으로 고치지 말 것)\r\n`, 'utf8'),
    run(DUMP, [...DUMP_OPT, '--no-data', db])];
  const tables = tablesWith(db, col), counts = [];
  for (const t of tables) {
    const top = query(`SELECT DISTINCT \`${col}\` FROM \`${db}\`.\`${t}\` ORDER BY 1 DESC LIMIT ${TOP}`);
    const where = [base, top.length ? `${col} IN (${top.join(',')})` : null].filter(Boolean).map(w => `(${w})`).join(' OR ') || 'FALSE';
    out.push(run(DUMP, [...DUMP_OPT, '--no-create-info', `--where=${where}`, db, t]));
    counts.push(`${t} ${query(`SELECT COUNT(*) FROM \`${db}\`.\`${t}\` WHERE ${where}`)[0]}줄`);
  }
  return { text: Buffer.concat(out), tables: counts };
}

try {
  const parts = [
    ['gamedb.sql', dump('gamedb_test', 'character_id', `character_id >= ${DEV_FIRST} AND character_id < ${DEV_END}`)],
    ['accountdb.sql', dump('accountdb_test', 'account_id', null)],
  ];
  fs.mkdirSync(OUT, { recursive: true });
  for (const [name, d] of parts) {
    fs.writeFileSync(path.join(OUT, name), d.text);
    console.log(`${path.relative(ROOT, path.join(OUT, name))} ${d.text.length}B · ${d.tables.join(' · ') || '줄 고른 테이블 없음'}`);
  }
} catch (e) {
  console.error('기준 DB 못 뜸 — ' + e.message);
  process.exit(1);
}
