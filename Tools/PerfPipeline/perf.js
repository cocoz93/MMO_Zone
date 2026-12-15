'use strict';
// 서버 성능 공정 실행기(플랜 2.1) — 순서를 쥔 것은 이것 하나다. 숫자 해석은 판정기, 서버 지식은 연결부 몫이고 이 파일은 서버 이름을 모른다
//   쓰는 법: node Tools/PerfPipeline/perf.js <명령> [--adapter <이름|파일>] [그 밖의 인자]
//     adapter   연결부 약속 열넷만 검사 — 빠지면 「약속 빠짐: <이름>」 종료 2
//     hash      성능 지문 — 못 읽으면 값 대신 「지문 읽기 실패」 종료 3
//     measure   판 하나 — --scene <장면> [--bundle <실행 묶음 폴더>] [--run-root <판 묶음 폴더>] [--set k=v,…] [--timeout-sec <초>]
//               묶음을 안 주면 연결부가 작업 폴더에서 짓는다. PC 잠금을 남이 쥐면 종료 6 · 끝줄 「결과 파일: <경로>」
//               관문(플랜 4.1)은 연결부의 gateProfile 대로 — [--gate enforce|record](enforce 는 잔열 기다림까지) · [--fake-pc <파일>](시험 전용 가짜 PC 값)
//     noise · compare · find · round · loop · confirm · check · verify — 조각마다 붙는다(아직 없는 명령은 종료 2)
//   끝 코드 = lib/paths.js 의 EXIT
const fs = require('fs');
const path = require('path');
const { EXIT, repoRoot, runsDir } = require('./lib/paths');
const { loadAdapter, AdapterError } = require('./lib/adapter');
const { perfHash } = require('./lib/srchash');
const lock = require('./lib/lock');
const { measureOne, newRunRoot, readBundle, exitOf } = require('./lib/measure');
const { gateFromOptions } = require('./lib/gate');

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

function adapterOf(opt, extra = {}) {
  return loadAdapter(opt.adapter, Object.assign({ root: repoRoot(), opt }, extra));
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
  async measure(opt) {
    if (typeof opt.scene !== 'string') { warn('장면을 안 줌 — --scene <이름>'); return EXIT.cannotStart; }
    const root = repoRoot();
    const runRoot = typeof opt['run-root'] === 'string' ? path.resolve(opt['run-root']) : newRunRoot(runsDir(root));
    fs.mkdirSync(runRoot, { recursive: true });
    const a = adapterOf(opt, { runRoot });
    let gate;
    try { gate = gateFromOptions(a.gateProfile, opt, { log: say }); } catch (e) { warn(e.message); return EXIT.cannotStart; }
    // PC 잠금 — 봇 테스트 실행기와 같은 파일. 남이 쥐고 있으면 겹쳐 재지 않는다
    const owner = lock.hold(`perf measure ${a.name} ${opt.scene}`);
    if (owner) { warn(`다른 측정 · 봇 테스트가 PC 잠금을 쥐고 있어 시작 안 함 — pid ${owner.pid} · ${owner.what}`); return EXIT.locked; }
    try {
      let bundle;
      if (typeof opt.bundle === 'string') {
        const rb = readBundle(path.resolve(opt.bundle));
        if (!rb.ok) { warn(rb.why); return EXIT.cannotStart; }
        bundle = rb.bundle;
      } else {
        const miss = await a.ready(null);
        if (miss.length) { warn('준비 안 됨 — ' + miss.join(' · ')); return EXIT.cannotStart; }
        say(`실행 묶음 빌드 — ${a.workDir}`);
        try { bundle = await a.build(a.workDir); } catch (e) { warn('실행 묶음 빌드 실패 — ' + e.message); return EXIT.cannotStart; }
        say(`실행 묶음 ${bundle.hash.slice(0, 12)} — ${bundle.dir}`);
      }
      const timeoutMs = opt['timeout-sec'] !== undefined ? Number(opt['timeout-sec']) * 1000 : null;
      const r = await measureOne({ adapter: a, bundle, scene: opt.scene, runRoot, root, perRun: { seq: 1 }, timeoutMs, gate });
      say(`판 결과: ${r.outcome}${r.why ? ' — ' + r.why : ''}`);
      if (r.contam.length && r.outcome !== 'contaminated') say(`관문 어김(판 결과와 같이): ${r.contam.map(f => f.why).join(' · ')}`);
      const wf = r.env.gate ? r.env.gate.would_fail : [];
      if (gate.mode === 'record' && wf.length) say(`관문 record — 버리지 않고 적기만 함: ${wf.join(' · ')}`);
      const rep = path.join(r.runDir, 'report.json');
      if (fs.existsSync(rep)) {
        const o = JSON.parse(fs.readFileSync(rep, 'utf8'));
        say(`${o.primary.name} ${o.primary.value} · ${o.secondary.name} ${o.secondary.value}`);
      }
      say(`결과 파일: ${fs.existsSync(rep) ? rep : path.join(r.runDir, 'env.json')}`);
      return exitOf(r.outcome);
    } finally {
      lock.release();
    }
  },
};
// 아직 안 붙은 명령 — 붙는 조각 번호(플랜 7절)
const LATER = { noise: 7, compare: 7, find: 9, round: 11, loop: 13, confirm: 13, check: 17, verify: 17 };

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
