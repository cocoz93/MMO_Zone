'use strict';
// 서버 성능 공정 실행기(플랜 2.1) — 순서를 쥔 것은 이것 하나다. 숫자 해석은 판정기, 서버 지식은 연결부 몫이고 이 파일은 서버 이름을 모른다
//   쓰는 법: node Tools/PerfPipeline/perf.js <명령> [--adapter <이름|파일>] [그 밖의 인자]
//     adapter   연결부 약속 열넷만 검사 — 빠지면 「약속 빠짐: <이름>」 종료 2
//     hash      성능 지문 — 못 읽으면 값 대신 「지문 읽기 실패」 종료 3
//     measure · noise · compare · find · round · loop · confirm · check · verify — 조각마다 붙는다(아직 없는 명령은 종료 2)
//   끝 코드 = lib/paths.js 의 EXIT
const { EXIT, repoRoot } = require('./lib/paths');
const { loadAdapter, AdapterError } = require('./lib/adapter');
const { perfHash } = require('./lib/srchash');

// --키 값 · --깃발(값 없음) · 나머지는 차례 인자
function parseArgs(argv) {
  const o = { _: [] };
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (!a.startsWith('--')) { o._.push(a); continue; }
    const k = a.slice(2), v = argv[i + 1];
    if (v === undefined || v.startsWith('--')) o[k] = true; else { o[k] = v; i++; }
  }
  return o;
}

const say = s => process.stdout.write(s + '\n');
const warn = s => process.stderr.write(s + '\n');

function adapterOf(opt) {
  return loadAdapter(opt.adapter, { root: repoRoot(), opt });
}

const COMMANDS = {
  adapter(opt) {
    const a = adapterOf(opt);
    say(`약속 검사 통과: ${a.name} — 장면 ${a.scenes.map(s => s.name).join(' · ')} · 결과 같음 ${a.sameMode} · 관문 ${a.gateProfile.mode}`);
    return EXIT.ok;
  },
  hash(opt) {
    const root = opt.root ? require('path').resolve(opt.root) : repoRoot();
    const r = perfHash(root);
    if (!r.ok) { warn(r.why); return EXIT.hashFail; }
    say(`성능 지문 ${r.hash} — 파일 ${r.files}개 (${root})`);
    return EXIT.ok;
  },
};
// 아직 안 붙은 명령 — 붙는 조각 번호(플랜 7절)
const LATER = { measure: 4, noise: 7, compare: 7, find: 9, round: 11, loop: 13, confirm: 13, check: 17, verify: 17 };

async function main() {
  const [cmd, ...rest] = process.argv.slice(2);
  const opt = parseArgs(rest);
  if (!cmd || cmd === 'help' || cmd === '--help') {
    say('쓰는 법: node Tools/PerfPipeline/perf.js <명령> [--adapter <이름|파일>] …');
    say('명령: ' + [...Object.keys(COMMANDS), ...Object.keys(LATER)].join(' · '));
    return cmd ? EXIT.ok : EXIT.cannotStart;
  }
  if (!COMMANDS[cmd]) {
    warn(LATER[cmd] ? `명령 ${cmd} 는 아직 없다 — 플랜 조각 ${LATER[cmd]} 에서 붙는다` : `모르는 명령: ${cmd}`);
    return EXIT.cannotStart;
  }
  try {
    return await COMMANDS[cmd](opt);
  } catch (e) {
    if (e instanceof AdapterError) { for (const l of e.lines) warn(l); return EXIT.cannotStart; }
    throw e;
  }
}

if (require.main === module) {
  main().then(code => { process.exitCode = code; }, e => { warn('공정 오류: ' + (e && e.stack || e)); process.exitCode = EXIT.cannotStart; });
}

module.exports = { parseArgs, COMMANDS, main };
