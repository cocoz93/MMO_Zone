'use strict';
// T17 부모 — 공정 자리에서 PC 잠금을 쥐고 자식을 부른다. 결과는 표준 출력 한 줄 JSON
//   쓰는 법: node test/lock-parent.js <방식>
//     control   잠금을 쥔 채로(인계 없이) 자식을 부름 — 자식이 6 으로 끝나야 정상(M23 의 대조)
//     handover  lib/lock.js 의 인계 순서로 부름 — 자식이 잠금을 잡고 0, 부모가 다시 쥠
//     interlope 놓은 사이 다른 실행이 끼어듦 — 첫 번은 자식이 6(「판을 못 얻음」), 다시 해서 0
//     foreign   남(부른 쪽 node pid)이 쥔 잠금 — 잡기가 막히고, 놓기가 남의 잠금 파일을 안 지움
const fs = require('fs');
const path = require('path');
const { spawn, spawnSync } = require('child_process');
const lock = require('../lib/lock');

const CHILD = path.join(__dirname, 'lock-child.js');
const runChild = (ms = 0) => spawnSync(process.execPath, [CHILD, String(ms)], { encoding: 'utf8', windowsHide: true }).status;
const sleep = ms => new Promise(r => setTimeout(r, ms));
const out = o => process.stdout.write(JSON.stringify(o) + '\n');

async function main() {
  const mode = process.argv[2];
  if (mode === 'foreign') {
    fs.writeFileSync(lock.lockFile(), JSON.stringify({ pid: process.ppid, what: 't17-other', at: new Date().toISOString() }));
    const o = lock.hold('t17-parent foreign');
    const released = lock.release();
    out({ mode, blocked: !!o && o.pid === process.ppid, released, stillThere: fs.existsSync(lock.lockFile()) });
    return 0;
  }
  const owner = lock.hold('t17-parent ' + mode);
  if (owner) { out({ mode, error: `처음부터 못 잡음 — pid ${owner.pid}` }); return 2; }
  const logs = [];
  if (mode === 'control') {
    out({ mode, child: runChild(), holds: lock.holds() });
  } else if (mode === 'handover') {
    const r = await lock.handOver(() => runChild(), { what: 't17-parent', log: s => logs.push(s) });
    out({ mode, result: r, holds: lock.holds(), logs });
  } else if (mode === 'interlope') {
    let first = true;
    const r = await lock.handOver(async () => {
      if (!first) return runChild();
      first = false;
      // 다른 실행이 놓인 잠금을 먼저 잡고 1.5초 쥔다 — 잡을 때까지 기다린 뒤 자식을 부른다
      const other = spawn(process.execPath, [CHILD, '1500'], { stdio: 'ignore', windowsHide: true });
      const gone = new Promise(res => other.on('exit', res));
      for (let i = 0; i < 100 && !(lock.ownerOf() && lock.ownerOf().pid === other.pid); i++) await sleep(20);
      const code = runChild();
      await gone;
      return code;
    }, { what: 't17-parent', log: s => logs.push(s) });
    out({ mode, result: r, holds: lock.holds(), logs });
  } else {
    out({ mode, error: '모르는 방식' });
    return 2;
  }
  return 0;
}

main().then(c => { process.exitCode = c; }, e => { out({ error: e.stack }); process.exitCode = 2; });
