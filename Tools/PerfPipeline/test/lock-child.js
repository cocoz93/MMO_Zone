'use strict';
// T17 자식 — 봇 테스트 실행기와 같은 몸짓(run-bot-tests.js:131-135): PC 잠금을 못 잡으면 끝 코드 6, 잡으면 [쥘 ms] 동안 쥐고 0
//   쓰는 법: node test/lock-child.js [쥘 ms=0]    잠금 자리는 os.tmpdir() — 시험은 TEMP · TMP 를 임시 폴더로 바꿔 부른다
const { botCommon } = require('../lib/paths');
const { acquireLock } = require(botCommon());

const owner = acquireLock('t17-child');
if (owner) {
  console.error(`다른 실행이 도는 중이라 시작 안 함 — pid ${owner.pid} · ${owner.what}`);
  process.exit(6);
}
setTimeout(() => process.exit(0), Number(process.argv[2] || 0));
