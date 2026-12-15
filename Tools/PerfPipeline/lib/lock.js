'use strict';
// PC 잠금 — 봇 테스트 실행기와 같은 잠금 파일 하나를 쓴다(플랜 4.1). 공정 전용 잠금을 따로 두지 않는다 — 둘이면 남의 봇 테스트가 측정 도중에 뜬다
//   잡기 · 주인 확인은 Tests/BotTest/bot-tool-common.js 의 LOCK · acquireLock 을 불러 쓴다(Tests/ 는 고치지 않는다)
//   acquireLock 에는 놓는 함수가 없고 「끝날 때 자기 pid 면 지움」 한 줄뿐이라, 놓기와 인계는 여기서 만든다
const fs = require('fs');
const { botCommon } = require('./paths');

let common = null;
function bot() { return (common = common || require(botCommon())); }

// 잡으면 null, 남이 쥐고 있으면 그 주인 정보({ pid, what, at })
function hold(what) { return bot().acquireLock(what); }

function ownerOf() {
  try { return JSON.parse(fs.readFileSync(bot().LOCK, 'utf8')); } catch { return null; }
}
function holds() { const o = ownerOf(); return !!o && o.pid === process.pid; }

// 놓기 — 잠금 파일의 pid 가 자기일 때만 지운다(남의 잠금을 지우지 않는다)
function release() {
  if (!holds()) return false;
  try { fs.unlinkSync(bot().LOCK); return true; } catch { return false; }
}

// 인계 — 공정이 쥔 채로 봇 테스트 같은 자식을 부르면 자식이 「주인이 살아 있음」으로 6 을 낸다(run-bot-tests.js:131-135). 그래서 이 순서로 넘긴다
//   1. before() — 도는 판이 다 끝나고 잔열 관문을 지난 뒤에만 넘긴다(부르는 쪽이 관문을 넘긴다)
//   2. 잠금 파일의 pid 가 자기일 때만 지워서 놓는다
//   3. runChild() — 자식을 띄워 자식이 스스로 잡게 한다(끝 코드를 돌려줌)
//   4. 자식이 끝나면 다시 잡는다
//   2 와 3 사이에 남이 끼어 자식이 6 으로 끝나면 「판을 못 얻음」으로 적고 그 단계를 다시 한다(retries 번까지)
async function handOver(runChild, { what = 'perf', before = null, retries = 3, log = () => {} } = {}) {
  const attempts = [];
  for (let i = 1; i <= retries; i++) {
    if (before) await before();
    if (!release()) return { ok: false, why: '잠금을 쥐고 있지 않아 넘길 수 없음', attempts };
    const code = await runChild();
    const owner = hold(what);
    attempts.push(code);
    if (owner) return { ok: false, why: `자식이 끝난 뒤 다시 못 잡음 — pid ${owner.pid} · ${owner.what}`, code, attempts };
    if (code === 6) { log(`판을 못 얻음 — 자식이 잠금을 못 잡음(${i}/${retries})`); continue; }
    return { ok: true, code, attempts };
  }
  return { ok: false, why: `판을 못 얻음 — ${retries}번 모두 자식이 잠금을 못 잡음`, code: 6, attempts };
}

module.exports = { hold, release, holds, ownerOf, handOver, lockFile: () => bot().LOCK };
