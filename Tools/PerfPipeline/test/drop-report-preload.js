'use strict';
// 시험 전용 — NODE_OPTIONS=-r 로 실행기에 끼워, 띄운 자식이 끝나는 순간 그 판의 <--out-dir>/report.json 을 지운다(「못 읽음」 시험)
//   연결부의 끝 기다림보다 먼저 걸리도록 spawn 이 자식을 돌려주기 전에 귀를 단다
const cp = require('child_process');
const fs = require('fs');
const path = require('path');

const orig = cp.spawn;
cp.spawn = function (cmd, args, ...rest) {
  const child = orig.call(this, cmd, args, ...rest);
  const i = Array.isArray(args) ? args.indexOf('--out-dir') : -1;
  if (i >= 0) child.on('exit', () => { try { fs.unlinkSync(path.join(args[i + 1], 'report.json')); } catch { /* 이미 없음 */ } });
  return child;
};
