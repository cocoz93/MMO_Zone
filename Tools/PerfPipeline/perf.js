'use strict';
// 서버 성능 공정 실행기(플랜 2.1) — 순서를 쥔 것은 이것 하나다. 숫자 해석은 판정기, 서버 지식은 연결부 몫이고 이 파일은 서버 이름을 모른다
//   쓰는 법: node Tools/PerfPipeline/perf.js <명령> [--adapter <이름|파일>] [그 밖의 인자]
//     --repo <폴더>  어느 명령에나 — 잴 서버의 리포(실행 묶음 · 결과 폴더 · 소스 지문 · AI 샌드박스). 없으면 공정이 든 리포.
//               잠금 · 차단 부품 · 표본 도구는 늘 공정이 든 리포 것을 쓴다(lib/paths.js targetRoot). check · verify · tidy 는 안 받는다
//     adapter   연결부 약속 열넷만 검사 — 빠지면 「약속 빠짐: <이름>」 종료 2
//     hash      성능 지문 — 못 읽으면 값 대신 「지문 읽기 실패」 종료 3
//     measure   판 하나 — --scene <장면> [--bundle <실행 묶음 폴더>] [--run-root <판 묶음 폴더>] [--set k=v,…] [--timeout-sec <초>] [--load <명>]
//               --load = 판 인원(연결부가 load 를 내놓을 때). 안 주면 한계 기록 × limit.share — 기록이 없으면 판을 안 돈다(notReady)
//               묶음을 안 주면 연결부가 작업 폴더에서 짓는다. PC 잠금을 남이 쥐면 종료 6 · 끝줄 「결과 파일: <경로>」
//               관문(플랜 4.1)은 연결부의 gateProfile 대로 — [--gate enforce|record](enforce 는 잔열 기다림까지) · [--fake-pc <파일>](시험 전용 가짜 PC 값)
//     build     실행 묶음 짓기 — [--work <작업 폴더>](없으면 연결부의 작업 폴더) [--run-root <판 묶음 폴더>] · 끝줄 「결과 파일: <묶음>/bundle.json」
//     noise     흔들림 표본 — --scene <장면> [--pairs <쌍 수, 기본 20>] [--bundle <묶음>] [--noise <파일>](기본 <판 묶음 뿌리>/noise.json) · 같은 묶음을 옛 · 새 양쪽에
//     limit     한계 찾기 — --scene <장면> --from <버틸 인원> --to <못 버틸 인원> [--confirm <더 돌릴 판 수>](기본 limit.confirmRuns) [--bundle <묶음>]
//               두 인원 사이를 반씩 좁혀(버틴 인원의 limit.resolution 안까지) 버틴 가장 큰 인원 = 한계 → 판 묶음 뿌리 limit.json(lib/limit.js · lib/loadref.js).
//               다음 판부터 커밋 비교 인원 = 한계 × limit.share · 여유 판 = 한계 × limit.headroomShare. 연결부가 load(판마다 인원)를 내놓아야 한다
//               한계 찾음 0 · 시작부터 실패 · 끝까지 버팀(범위를 다시) · 시작 못 함 2 · 못 읽음 4 · 멈춤(죽음 · 시간 넘김 · 판을 못 얻음) 5 · 끝줄 「결과 파일: <판 묶음>/limit-<n>.json」
//     compare   교대 비교 — --scene <고친 장면> --old <묶음> --new <묶음> [--others <장면,장면>](고친 장면이 빨라짐일 때만 · 둘까지) [--noise <파일>]
//               판정 · 미결은 종료 0 · 못 읽음 4 · 멈춤(옛 것이 못 버팀 · 판을 못 얻음 · 오염 2연속) 5 · 근거 부족 2 · 끝줄 「결과 파일: <판 묶음>/compare-<n>.json」
//     same      결과 같음 — --old <묶음> --new <묶음> [--scenes <장면,…>](없으면 연결부의 장면 전부) · 장면마다 옛 녹음 둘 · 새 녹음 하나
//               다름 1 · 못 읽음 4 · 전부 같음 0 · 끝줄 「결과 파일: <판 묶음>/same-<n>.json」
//     noise · compare · measure 공통 — [--set k=v,…] [--gate enforce|record] [--fake-pc <파일>] [--timeout-sec <초>]
//     find      원인 찾기 — --scene <장면>(표본 판 하나를 띄워 표본 도구를 붙임) 또는 --samples <표본 JSON>(다른 곳에서 모은 표본 · 9절)
//               [--self-clock <판 report.json>](--samples 와 짝인 판 보고 — 없으면 시계 대조 없음) [--src <소스 폴더>] [--skip <함수,…>] [--seconds <초>] [--bundle <묶음>]
//               후보 있음 · 후보 없음 0 · 표본 부족 2 · 못 읽음 4 · 계측 불일치 · 표본 도구가 못 붙음 5 · 끝줄 「결과 파일: <판 묶음>/find-<n>.json」
//     fix       수정기 한 번 — --find <find-N.json>(그 결과의 pick 을 맡김) [--rank <순위>](다른 후보) [--work <작업 폴더>](없으면 연결부의 작업 폴더)
//               AI 는 Tools/Pipeline/guard.js 로 감싼다(차단 시험 · 앞뒤 감사). 바뀐 파일은 앞뒤 바이트로 세고 범위 검사(허용 경로)까지 — 빌드 · 판정은 안 한다
//               고침 · 수정 없음 · AI 실패 0 · 범위 밖(되돌림) 1 · 차단을 못 켬 · 답안이 보임 2 · 감사 걸림 · 적힌 모델로 안 돎 · 되돌리기 실패 5 · 끝줄 「결과 파일: <판 묶음>/fix-<n>.json」
//     round     한 바퀴(플랜 2.2) — --scene <고친 장면> [--others <장면,장면>](없으면 연결부의 다른 장면 둘까지) [--old <묶음>](없으면 작업 폴더에서 지음)
//               [--work <작업 폴더>] [--find <find-N.json>](표본 판을 건너뛰고 그 결과를 씀) [--rank <순위>] [--noise <파일>] [--set …] [--gate …] [--fake-pc …]
//               옛 묶음 굳히기 → 표본 판 · 원인 찾기 → 기대 범위 → 수정기 → 범위 검사 → 빌드 → 결과 같음 → 교대 비교(고친 장면 · 다른 장면) → 동시성 관문 → 잠정 채택 · 되돌림
//               채택 · 기각 · 미결 · 후보 실패 · 후보 없음 0 · 막힘(범위 밖 · 결과 다름) 1 · 시작 못 함 2 · 못 읽음 4 · 멈춤 5 · 끝줄 「결과 파일: <판 묶음>/round-<n>/record.json」
//               잠정 채택은 <판 묶음>/adopted/<n>.json 에 남고 커밋하지 않는다(--commit-on-adopt 는 확정 때만 — 조각 13)
//               동시성 관문(lib/tsan.js — WSL TSAN): 경합 → 기각 · 검사 불능 → 미결 · 미검증 → 채택하고 기록에 「동시성 미검증」
//               [--tsan-check <cpp>](시험 전용 — 확인용 프로그램을 바꿔치기. 경고가 안 나는 것을 주면 관문은 「미검증」)
//     loop      반복(플랜 2.2 · 8.2) — round 의 인자 + [--find <find-N.json>](바퀴마다 표본 판 대신 그 결과를 다시 씀) · 바퀴마다 남은 후보 가운데 몫이 가장 큰 것
//               멈출 조건까지 되풀이하고 정상으로 멈췄는데 잠정 채택이 있으면 끝에 장시간 판으로 확정(confirm 과 같음) · [--commit-on-adopt](확정 때만 듣는다)
//               정상 끝(후보 몫 미만 · 연속 기각 · 막는 쪽이 옮겨 감 · 후보 없음) 0 · 멈춤 · 못 읽음 · 시작 못 함은 그 끝 코드 · 끝줄 「결과 파일: <판 묶음>/loop-<n>/loop.json」
//               기록 끝에 반복 전체의 기대 거짓 채택 수와 멈춘 까닭 한 가지
//     confirm   장시간 판 · 확정(플랜 4.6) — --run-root <잠정 채택이 있는 판 묶음> [--commit-on-adopt](작업 폴더가 git 저장소 뿌리일 때 확정한 채택의 파일만 커밋)
//               옛 것(첫 잠정 채택의 옛 묶음) · 새 것(마지막 잠정 채택의 새 묶음)을 장시간 판 하나씩 → 실패하면 마지막 채택부터 빼고 다시(두 번까지)
//               확정 · 모두 빠짐 · 미결 · 잠정 채택 없음 0 · 못 읽음 4 · 멈춤(옛 것이 못 버팀 · 되돌린 지문이 다름) 5 · 끝줄 「결과 파일: <판 묶음>/confirm-<n>/confirm.json」
//     check     머지 전 성능 검사(조각 17) — 기준 묶음(build-vs/perf-runs/baseline/)과 지금 작업 폴더의 빌드를 필수 장면마다 교대 비교(4.4 다른 장면 규칙)
//               [--init](비교 없이 지금 빌드를 기준으로 — 기준이 있으면 거부) [--work <작업 폴더>] [--noise <파일>] [--set …] [--gate …] [--fake-pc …]
//               통과 0 · 느려짐 1 · 근거 부족 2 · 지문 읽기 실패 3 · 못 읽음 4 · 끝까지 못 돎 · 도중에 소스가 바뀜 5 · 끝줄 「결과 파일: build-vs/pipeline-checks/perf-<시각>.json」
//               통과하면 대상 묶음이 다음 기준이 된다(lib/check.js)
//     verify    지금 성능 지문으로 통과한 check 결과가 있는가 — 컨텐츠 공정 화면 서버(Tools/Pipeline/server.js)가 주요 테스트 승인 때 부른다
//               연결부는 Tools/Pipeline/pipeline.json 의 checks.perf.adapter · 필수 장면 다 · 끝까지 돎 · ok. 통과 0 · 막힘 1 · 지문 읽기 실패 3 · 끝줄이 그 까닭
//     tidy      결과 폴더 돌려 쓰기 — 시험 도구(answer-test · selftest · mutate)의 시각 항목을 최근 runs.keep 개만 남기고 앞뒤 디스크 여유를 찍는다(lib/runs.js)
//   빌드 · 판을 띄우는 명령(build · measure · noise · compare · same · find · fix · round · loop · confirm · check)은 시작 전에 디스크 여유를 본다 —
//     runs.minFreeMB 아래면 「디스크 여유 부족 — <드라이브> 여유 <n>MB …」 종료 2(빌드 도중에 실패하지 않게)
//   끝 코드 = lib/paths.js 의 EXIT
const fs = require('fs');
const path = require('path');
const { EXIT, repoRoot, targetRoot, runsDir } = require('./lib/paths');
const { loadAdapter, AdapterError } = require('./lib/adapter');
const { perfHash } = require('./lib/srchash');
const lock = require('./lib/lock');
const { measureOne, newRunRoot, readBundle, exitOf } = require('./lib/measure');
const { collectNoise, compareCore, exitOfVerdict } = require('./lib/compare');
const { judgeScene, loadCapture, exitOfSame } = require('./lib/same');
const { config } = require('./lib/paths');
const { gateFromOptions } = require('./lib/gate');
const { findCore } = require('./lib/find');
const { fixCore } = require('./lib/fix');
const { runRound } = require('./lib/round');
const { runLoop } = require('./lib/loop');
const { confirmCore } = require('./lib/longrun');
const runs = require('./lib/runs');
const { checkCore, verifyCore } = require('./lib/check');
const { limitCore } = require('./lib/limit');
const { unitOf } = require('./lib/loadref');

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
  return loadAdapter(opt.adapter, Object.assign({ root: targetRoot(opt), opt }, extra));
}

// 판 묶음 폴더 · 연결부 · 관문 · 설정을 한 번에 — noise · compare · build 공통
function setup(opt) {
  const root = targetRoot(opt);
  const runRoot = typeof opt['run-root'] === 'string' ? path.resolve(opt['run-root']) : newRunRoot(runsDir(root));
  fs.mkdirSync(runRoot, { recursive: true });
  const a = adapterOf(opt, { runRoot });
  const gate = gateFromOptions(a.gateProfile, opt, { log: say });
  const cfg = config();
  if (opt.n !== undefined) cfg.compare.pairs = Number(opt.n);
  const noiseFile = typeof opt.noise === 'string' ? path.resolve(opt.noise) : path.join(runsDir(root), 'noise.json');
  const timeoutMs = opt['timeout-sec'] !== undefined ? Number(opt['timeout-sec']) * 1000 : null;
  // --set 을 열쇠 순으로 — 흔들림 표본과 교대 비교가 같은 설정인지 견주는 글
  const set = typeof opt.set === 'string' ? opt.set.split(',').filter(Boolean).map(x => x.trim()).sort().join(',') : '';
  return { root, runRoot, a, gate, cfg, noiseFile, timeoutMs, set };
}
function bundleArg(p, name) {
  if (typeof p !== 'string') return { why: `--${name} <실행 묶음 폴더> 를 안 줌` };
  const rb = readBundle(path.resolve(p));
  return rb.ok ? { bundle: rb.bundle } : { why: rb.why };
}

const COMMANDS = {
  adapter(opt) {
    const a = adapterOf(opt);
    say(`약속 검사 통과: ${a.name} — 장면 ${a.scenes.map(s => s.name).join(' · ')} · 결과 같음 ${a.sameMode} · 관문 ${a.gateProfile.mode}`);
    return EXIT.ok;
  },
  // 결과 폴더 돌려 쓰기 — 시험 도구 셋의 시각 항목을 최근 K개만(지금 도는 판 · 고정한 판 · 바로 가기는 안 지움). 앞뒤 디스크 여유를 같이 찍는다
  tidy(opt) {
    const root = repoRoot();
    const keep = opt.keep !== undefined ? Number(opt.keep) : config().runs.keep;
    const free0 = runs.freeMB(runsDir(root));
    say(`디스크 여유 앞 — ${runs.driveOf(runsDir(root))} ${free0 === null ? '못 읽음' : free0 + 'MB'}`);
    let bad = 0;
    for (const [tool, pattern, kind] of [['answer-test', 'stamp', 'dir'], ['selftest', 'judgeSplit', 'file'], ['mutate', 'mutateLogs', 'dir'], ['mutate', 'mutateResult', 'file']]) {
      const r = runs.rotate({ tool, pattern, kind, keep, root });
      if (!r.ok) bad++;
      say(`${tool} ${pattern} — ${runs.rotationLine(r)}`);
    }
    const free1 = runs.freeMB(runsDir(root));
    say(`디스크 여유 뒤 — ${runs.driveOf(runsDir(root))} ${free1 === null ? '못 읽음' : free1 + 'MB'}${free0 !== null && free1 !== null ? ` (${free1 - free0 >= 0 ? '+' : ''}${free1 - free0}MB)` : ''}`);
    return bad ? EXIT.cannotStart : EXIT.ok;
  },
  hash(opt) {
    const root = opt.root ? require('path').resolve(opt.root) : targetRoot(opt);
    const r = perfHash(root, opt.adapter ? adapterOf(opt).source : null);
    if (!r.ok) { warn(r.why); return EXIT.hashFail; }
    say(`성능 지문 ${r.hash} — 파일 ${r.files}개 (${root})`);
    return EXIT.ok;
  },
  // 실행 묶음 짓기 — 측정 중 빌드 금지라 PC 잠금을 쥐고 짓는다
  async build(opt) {
    const { a } = setup(opt);
    const owner = lock.hold(`perf build ${a.name}`);
    if (owner) { warn(`다른 측정 · 봇 테스트가 PC 잠금을 쥐고 있어 시작 안 함 — pid ${owner.pid} · ${owner.what}`); return EXIT.locked; }
    try {
      const miss = await a.ready(null);
      if (miss.length) { warn('준비 안 됨 — ' + miss.join(' · ')); return EXIT.cannotStart; }
      const dir = typeof opt.work === 'string' ? path.resolve(opt.work) : a.workDir;
      let b;
      try { b = await a.build(dir); } catch (e) { warn('실행 묶음 빌드 실패 — ' + e.message); return EXIT.cannotStart; }
      say(`실행 묶음 ${b.hash.slice(0, 12)} · 소스 ${String(b.source || '-').slice(0, 12)} — ${b.dir}`);
      say(`결과 파일: ${path.join(b.dir, 'bundle.json')}`);
      return EXIT.ok;
    } finally {
      lock.release();
    }
  },
  // 흔들림 표본 — 같은 실행 묶음을 옛 · 새 양쪽에 넣은 교대 묶음을 쌍 수가 찰 때까지(쌍마다 앞 · 뒤 값 그대로)
  async noise(opt) {
    if (typeof opt.scene !== 'string') { warn('장면을 안 줌 — --scene <이름>'); return EXIT.cannotStart; }
    let st;
    try { st = setup(opt); } catch (e) { if (e instanceof AdapterError) throw e; warn(e.message); return EXIT.cannotStart; }
    const { root, runRoot, a, gate, cfg, noiseFile, timeoutMs, set } = st;
    const pairs = opt.pairs !== undefined ? Number(opt.pairs) : cfg.judge.minNoisePairs;
    const owner = lock.hold(`perf noise ${a.name} ${opt.scene}`);
    if (owner) { warn(`다른 측정 · 봇 테스트가 PC 잠금을 쥐고 있어 시작 안 함 — pid ${owner.pid} · ${owner.what}`); return EXIT.locked; }
    try {
      let bundle;
      if (opt.bundle !== undefined) { const r = bundleArg(opt.bundle, 'bundle'); if (!r.bundle) { warn(r.why); return EXIT.cannotStart; } bundle = r.bundle; }
      else {
        const miss = await a.ready(null);
        if (miss.length) { warn('준비 안 됨 — ' + miss.join(' · ')); return EXIT.cannotStart; }
        try { bundle = await a.build(a.workDir); } catch (e) { warn('실행 묶음 빌드 실패 — ' + e.message); return EXIT.cannotStart; }
      }
      say(`흔들림 표본 — ${a.name} · ${opt.scene} · 묶음 ${bundle.hash.slice(0, 12)} · ${pairs}쌍(${cfg.compare.pairs}쌍씩)`);
      const r = await collectNoise({ adapter: a, scene: opt.scene, bundle, pairs, noiseFile, cfg, runRoot, root, gate, timeoutMs, log: say, set });
      if (!r.ok) { warn(r.why); return r.kind === 'unreadable' ? EXIT.unreadable : EXIT.stopped; }
      say(`흔들림 표본 ${r.key} — 이번 ${r.added}쌍 · 모두 ${r.total}쌍 · 최대 폭 ${r.maxWidth === null ? '-' : r.maxWidth.toFixed(2)}%`);
      const th = r.thresholds;
      if (r.total < cfg.judge.minNoisePairs) say(`표본이 ${cfg.judge.minNoisePairs}쌍 미만 — 판정은 근거 부족`);
      if (th.ok) {
        const f = x => `${x.value}% (모의 ${(x.rate * 100).toFixed(2)}% · 대조 ${(x.ref * 100).toFixed(2)}% · 상한 ${(x.upper * 100).toFixed(2)}%)`;
        say(`채택 문턱 T ${f(th.T)}`);
        say(`다른 장면 느려짐 문턱 S ${f(th.S)}${th.S2 ? ` · 보조 지표 느려짐 문턱 S2 ${f(th.S2)}` : ''}`);
      } else say(`문턱 못 셈 — ${th.why}`);
      say(`결과 파일: ${noiseFile}`);
      return EXIT.ok;
    } finally {
      lock.release();
    }
  },
  // 한계 찾기 — 같은 묶음을 인원을 바꿔 가며 반씩 좁힌다(lib/limit.js)
  async limit(opt) {
    if (typeof opt.scene !== 'string') { warn('장면을 안 줌 — --scene <이름>'); return EXIT.cannotStart; }
    if (opt.from === undefined || opt.to === undefined) { warn('인원 범위를 안 줌 — --from <버틸 인원> --to <못 버틸 인원>'); return EXIT.cannotStart; }
    let st;
    try { st = setup(opt); } catch (e) { if (e instanceof AdapterError) throw e; warn(e.message); return EXIT.cannotStart; }
    const { root, runRoot, a, gate, cfg, timeoutMs } = st;
    if (!a.load) { warn(`연결부 ${a.name} 가 판마다 인원을 못 바꿈(load 없음) — 한계 찾기를 못 함`); return EXIT.cannotStart; }   // 묶음을 짓기 전에
    const args = {
      from: Number(opt.from), to: Number(opt.to), resolution: cfg.limit.resolution,
      confirmRuns: opt.confirm !== undefined ? Number(opt.confirm) : cfg.limit.confirmRuns, retries: cfg.compare.retriesPerSlot,
    };
    const owner = lock.hold(`perf limit ${a.name} ${opt.scene}`);
    if (owner) { warn(`다른 측정 · 봇 테스트가 PC 잠금을 쥐고 있어 시작 안 함 — pid ${owner.pid} · ${owner.what}`); return EXIT.locked; }
    try {
      let bundle;
      if (opt.bundle !== undefined) { const r = bundleArg(opt.bundle, 'bundle'); if (!r.bundle) { warn(r.why); return EXIT.cannotStart; } bundle = r.bundle; }
      else {
        const miss = await a.ready(null);
        if (miss.length) { warn('준비 안 됨 — ' + miss.join(' · ')); return EXIT.cannotStart; }
        try { bundle = await a.build(a.workDir); } catch (e) { warn('실행 묶음 빌드 실패 — ' + e.message); return EXIT.cannotStart; }
      }
      say(`한계 찾기 — ${a.name} · ${opt.scene} · 묶음 ${bundle.hash.slice(0, 12)} · 인원 ${args.from}~${args.to} 사이를 반씩 좁힘(버틴 인원의 ${args.resolution * 100}% 안까지) · 실패 인원에서 ${args.confirmRuns}판 더`);
      const r = await limitCore(Object.assign({ adapter: a, bundle, scene: opt.scene, runRoot, root, gate, timeoutMs, log: say }, args));
      const rec = r.record, U = unitOf(a);
      const LINE = { boundary: `한계 ${rec.limit}${U}(${rec.fail_at}${U}에서 과반 실패) · 기록 ${r.saved} — 이제 커밋 비교 ${Math.floor(rec.limit * cfg.limit.share)}${U} · 여유 판 ${Math.floor(rec.limit * cfg.limit.headroomShare)}${U}`,
        belowFrom: `시작 인원 ${rec.from}${U}부터 과반 실패 — --from 을 내려 다시(기록 안 바꿈)`, reachedTo: `끝 인원 ${rec.to}${U}까지 버팀 — --to 를 올려 다시(기록 안 바꿈)` };
      if (LINE[rec.reason]) say(LINE[rec.reason]); else warn(`멈춤(${rec.reason}) — ${rec.stop ? rec.stop.why : ''}${rec.limit !== null ? ` · 여기까지 통과 ${rec.limit}${U}` : ''}`);
      say(`결과 파일: ${r.file}`);
      return r.exit;
    } finally {
      lock.release();
    }
  },
  // 교대 비교 — 고친 장면을 판정하고, 빨라짐이면 다른 장면(둘까지)에서 지지 않았나 본다
  async compare(opt) {
    if (typeof opt.scene !== 'string') { warn('장면을 안 줌 — --scene <이름>'); return EXIT.cannotStart; }
    const ob = bundleArg(opt.old, 'old'), nb = bundleArg(opt.new, 'new');
    if (!ob.bundle || !nb.bundle) { warn([ob.why, nb.why].filter(Boolean).join(' · ')); return EXIT.cannotStart; }
    let st;
    try { st = setup(opt); } catch (e) { if (e instanceof AdapterError) throw e; warn(e.message); return EXIT.cannotStart; }
    const { root, runRoot, a, gate, cfg, noiseFile, timeoutMs, set } = st;
    const others = typeof opt.others === 'string' ? opt.others.split(',').filter(Boolean).slice(0, 2) : [];
    const owner = lock.hold(`perf compare ${a.name} ${opt.scene}`);
    if (owner) { warn(`다른 측정 · 봇 테스트가 PC 잠금을 쥐고 있어 시작 안 함 — pid ${owner.pid} · ${owner.what}`); return EXIT.locked; }
    try {
      const base = { adapter: a, oldB: ob.bundle, newB: nb.bundle, noiseFile, cfg, runRoot, root, gate, timeoutMs, log: say, set };
      say(`교대 비교 — ${a.name} · 고친 장면 ${opt.scene} · 옛 ${ob.bundle.hash.slice(0, 12)} · 새 ${nb.bundle.hash.slice(0, 12)}`);
      const { fixed, others: otherRecs, final } = await compareCore({ scene: opt.scene, others, base, log: say });
      const out = { at: new Date().toISOString(), adapter: a.name, fixed, others: otherRecs, final };
      let k = 1;
      while (fs.existsSync(path.join(runRoot, `compare-${k}.json`))) k++;
      const file = path.join(runRoot, `compare-${k}.json`);
      fs.writeFileSync(file, JSON.stringify(out, null, 2) + '\n');
      const lo = fixed.launched_order || [];
      if (lo.length) say(`띄운 순서: ${lo.map(r => (r === 'old' ? '옛' : '새')).join(' ')}`);
      if (fixed.verdict.gains) say(`쌍 차(새 것이 나은 %): ${fixed.verdict.gains.map(g => g.toFixed(2)).join(' · ')} · 가운데 ${fixed.verdict.median_gain.toFixed(2)}`);
      say(`판정: ${final.label}${final.why ? ' — ' + final.why : ''}`);
      say(`결과 파일: ${file}`);
      return exitOfVerdict(final.kind);
    } finally {
      lock.release();
    }
  },
  // 결과 같음 — 장면마다 옛 묶음 녹음 둘 · 새 묶음 녹음 하나를 견줌(플랜 5절). 녹음은 연결부 capture, 판정은 lib/same.js
  async same(opt) {
    const ob = bundleArg(opt.old, 'old'), nb = bundleArg(opt.new, 'new');
    if (!ob.bundle || !nb.bundle) { warn([ob.why, nb.why].filter(Boolean).join(' · ')); return EXIT.cannotStart; }
    let st;
    try { st = setup(opt); } catch (e) { if (e instanceof AdapterError) throw e; warn(e.message); return EXIT.cannotStart; }
    const { runRoot, a } = st;
    const names = typeof opt.scenes === 'string' ? opt.scenes.split(',').filter(Boolean) : a.scenes.map(s => s.name);
    const unknown = names.filter(n => !a.scenes.some(s => s.name === n));
    if (!names.length || unknown.length) { warn(`모르는 장면 — ${unknown.join(', ') || '(없음)'} · 연결부 장면: ${a.scenes.map(s => s.name).join(', ')}`); return EXIT.cannotStart; }
    const owner = lock.hold(`perf same ${a.name}`);
    if (owner) { warn(`다른 측정 · 봇 테스트가 PC 잠금을 쥐고 있어 시작 안 함 — pid ${owner.pid} · ${owner.what}`); return EXIT.locked; }
    try {
      let k = 1;
      while (fs.existsSync(path.join(runRoot, `same-${k}.json`))) k++;
      say(`결과 같음 — ${a.name} · 방식 ${a.sameMode} · 옛 ${ob.bundle.hash.slice(0, 12)} · 새 ${nb.bundle.hash.slice(0, 12)} · 장면 ${names.join(', ')}`);
      const results = [];
      for (const name of names) {
        const sc = a.scenes.find(s => s.name === name);
        const caps = [];
        for (const [tag, b] of [['old1', ob.bundle], ['old2', ob.bundle], ['new', nb.bundle]]) {
          let c;
          try { c = await a.capture(b, sc, path.join(runRoot, `same-${k}`, name, tag)); } catch (e) { c = { ok: false, why: `녹음 중 예외 — ${e.message}` }; }
          caps.push(Object.assign({ tag }, loadCapture(c)));
        }
        const v = judgeScene({ mode: a.sameMode, recs: caps, minKinds: a.minKinds, invariants: a.invariants, oldBundle: ob.bundle, newBundle: nb.bundle });
        results.push(Object.assign({ scene: name }, v, {
          captures: caps.map(c => ({ tag: c.tag, ok: !!c.ok, why: c.why || null, file: c.file || null, exe_sha256: c.exe_sha256 || null, bytes: c.data ? c.data.length : null, checks: c.checks || null })),
        }));
        say(`${name}: ${v.label}${v.why ? ' — ' + v.why : ''}`);
      }
      const notSeen = [...new Set(results.flatMap(r => r.not_seen || []))];
      const adapterNotSeen = [...new Set(results.flatMap(r => r.adapter_not_seen || []))];
      say(`못 본 것(방식 ${a.sameMode}): ${notSeen.length ? notSeen.join(' · ') : '없음'}${adapterNotSeen.length ? ` · 연결부가 밝힌 것: ${adapterNotSeen.join(' · ')}` : ''}`);
      const code = exitOfSame(results);
      const file = path.join(runRoot, `same-${k}.json`);
      fs.writeFileSync(file, JSON.stringify({ at: new Date().toISOString(), adapter: a.name, mode: a.sameMode, min_kinds: a.minKinds, invariants: a.invariants,
        bundles: { old: { hash: ob.bundle.hash, source: ob.bundle.source || null, dir: ob.bundle.dir }, new: { hash: nb.bundle.hash, source: nb.bundle.source || null, dir: nb.bundle.dir } },
        scenes: results, exit: code }, null, 2) + '\n');
      say(`결과 파일: ${file}`);
      return code;
    } finally {
      lock.release();
    }
  },
  // 원인 찾기(플랜 2.1 · 2.4) — 표본 판은 판정에 안 쓰는 판이다(관문은 가동 시간만 풂). 표본은 판 폴더의 sample.json, 시계는 그 판의 report.json self_clock
  //   몸은 lib/find.js findCore(한 바퀴와 같이 씀). 잠금은 표본 판 동안만 core 가 쥔다
  async find(opt) {
    const root = targetRoot(opt);
    const runRoot = typeof opt['run-root'] === 'string' ? path.resolve(opt['run-root']) : newRunRoot(runsDir(root));
    fs.mkdirSync(runRoot, { recursive: true });
    const r = await findCore({ opt, root, runRoot, adapterOf: o => adapterOf(o, { runRoot }), log: say, warn, holdLock: true });
    return r.code;
  },
  // 수정기 한 번(플랜 2.1 · 7절 조각 10) — 원인 찾기 결과의 후보 하나를 AI 에게 맡기고, 바뀐 파일을 앞뒤 바이트로 세어 범위 검사(실행기 몫)까지
  //   빌드 · 결과 같음 · 판정은 한 바퀴(round)가 한다. 공정은 커밋하지 않는다. 몸은 lib/fix.js fixCore(한 바퀴와 같이 씀)
  async fix(opt) {
    if (typeof opt.find !== 'string') { warn('원인 찾기 결과를 안 줌 — --find <find-N.json>'); return EXIT.cannotStart; }
    const root = targetRoot(opt);
    const runRoot = typeof opt['run-root'] === 'string' ? path.resolve(opt['run-root']) : newRunRoot(runsDir(root));
    fs.mkdirSync(runRoot, { recursive: true });
    const a = adapterOf(opt, { runRoot });
    const workDir = typeof opt.work === 'string' ? path.resolve(opt.work) : a.workDir;
    const owner = lock.hold(`perf fix ${a.name}`);
    if (owner) { warn(`다른 측정 · 봇 테스트가 PC 잠금을 쥐고 있어 시작 안 함 — pid ${owner.pid} · ${owner.what}`); return EXIT.locked; }
    try {
      const r = await fixCore({ root, a, runRoot, findFile: opt.find, rank: opt.rank, workDir, log: say, warn });
      return r.code;
    } finally {
      lock.release();
    }
  },
  // 한 바퀴(플랜 2.2 · 7절 조각 11) — 순서는 lib/round.js. 잠금은 처음부터 끝까지 여기서 쥔다(표본 판 · 비교 판 · 녹음 모두 그 안)
  async round(opt) {
    if (typeof opt.scene !== 'string') { warn('고친 장면을 안 줌 — --scene <이름>'); return EXIT.cannotStart; }
    let st;
    try { st = setup(opt); } catch (e) { if (e instanceof AdapterError) throw e; warn(e.message); return EXIT.cannotStart; }
    const { root, runRoot, a, gate, cfg, noiseFile, timeoutMs, set } = st;
    const owner = lock.hold(`perf round ${a.name} ${opt.scene}`);
    if (owner) { warn(`다른 측정 · 봇 테스트가 PC 잠금을 쥐고 있어 시작 안 함 — pid ${owner.pid} · ${owner.what}`); return EXIT.locked; }
    try {
      say(`한 바퀴 — ${a.name} · 고친 장면 ${opt.scene}`);
      const r = await runRound({ opt, root, runRoot, a, adapterOf: o => adapterOf(o, { runRoot }), cfg, gate, noiseFile, timeoutMs, set, log: say, warn });
      say(`결과 파일: ${r.file}`);
      return r.code;
    } finally {
      lock.release();
    }
  },
  // 반복(플랜 2.2 · 8.2 · 7절 조각 13) — 순서는 lib/loop.js. 잠금은 처음부터 확정까지 여기서 쥔다
  async loop(opt) {
    if (typeof opt.scene !== 'string') { warn('고친 장면을 안 줌 — --scene <이름>'); return EXIT.cannotStart; }
    let st;
    try { st = setup(opt); } catch (e) { if (e instanceof AdapterError) throw e; warn(e.message); return EXIT.cannotStart; }
    const { root, runRoot, a, gate, cfg, noiseFile, timeoutMs, set } = st;
    const owner = lock.hold(`perf loop ${a.name} ${opt.scene}`);
    if (owner) { warn(`다른 측정 · 봇 테스트가 PC 잠금을 쥐고 있어 시작 안 함 — pid ${owner.pid} · ${owner.what}`); return EXIT.locked; }
    try {
      say(`반복 — ${a.name} · 고친 장면 ${opt.scene}`);
      const r = await runLoop({ opt, root, runRoot, a, adapterOf: o => adapterOf(o, { runRoot }), cfg, gate, noiseFile, timeoutMs, set, log: say, warn });
      say(`결과 파일: ${r.file}`);
      return r.code;
    } finally {
      lock.release();
    }
  },
  // 장시간 판 · 확정(플랜 4.6) — round 만 돌렸을 때. 몸은 lib/longrun.js confirmCore(반복 끝과 같이 씀)
  async confirm(opt) {
    if (typeof opt['run-root'] !== 'string') { warn('판 묶음을 안 줌 — --run-root <잠정 채택이 있는 판 묶음>'); return EXIT.cannotStart; }
    let st;
    try { st = setup(opt); } catch (e) { if (e instanceof AdapterError) throw e; warn(e.message); return EXIT.cannotStart; }
    const { root, runRoot, a, gate, timeoutMs } = st;
    const owner = lock.hold(`perf confirm ${a.name}`);
    if (owner) { warn(`다른 측정 · 봇 테스트가 PC 잠금을 쥐고 있어 시작 안 함 — pid ${owner.pid} · ${owner.what}`); return EXIT.locked; }
    try {
      say(`장시간 판 · 확정 — ${a.name} · ${runRoot}`);
      const r = await confirmCore({ opt, root, runRoot, a, gate, timeoutMs, log: say });
      say(`결과 파일: ${r.file}`);
      return r.code;
    } finally {
      lock.release();
    }
  },
  async measure(opt) {
    if (typeof opt.scene !== 'string') { warn('장면을 안 줌 — --scene <이름>'); return EXIT.cannotStart; }
    const load = opt.load === undefined ? null : Number(opt.load);
    if (load !== null && !(typeof opt.load === 'string' && Number.isInteger(load) && load > 0)) { warn(`판 인원은 양의 정수 — --load ${opt.load}`); return EXIT.cannotStart; }
    const root = targetRoot(opt);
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
      const r = await measureOne({ adapter: a, bundle, scene: opt.scene, runRoot, root, perRun: Object.assign({ seq: 1 }, load !== null ? { load } : {}), timeoutMs, gate });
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
  // 머지 전 성능 검사 — 기준 묶음 대 지금 빌드(필수 장면 전부). 잠금을 쥐고 돈다
  async check(opt) {
    let st;
    try { st = setup(opt); } catch (e) { if (e instanceof AdapterError) throw e; warn(e.message); return EXIT.cannotStart; }
    const { root, runRoot, a, gate, cfg, noiseFile, timeoutMs, set } = st;
    const owner = lock.hold(`perf check ${a.name}`);
    if (owner) { warn(`다른 측정 · 봇 테스트가 PC 잠금을 쥐고 있어 시작 안 함 — pid ${owner.pid} · ${owner.what}`); return EXIT.locked; }
    try {
      const build = async () => {
        const miss = await a.ready(null);
        if (miss.length) throw new Error('준비 안 됨 — ' + miss.join(' · '));
        return a.build(typeof opt.work === 'string' ? path.resolve(opt.work) : a.workDir);
      };
      const r = await checkCore({ root, adapter: a, init: !!opt.init, build, base: { noiseFile, cfg, runRoot, root, gate, timeoutMs, log: say, set }, log: say });
      if (r.why) { warn(r.why); return r.exit; }
      if (r.init) { say(`결과 파일: ${path.join(r.baseline, 'baseline.json')}`); return r.exit; }
      say(`성능 검사 ${r.out.ok ? '통과' : '막힘'} — 끝까지 ${r.out.complete ? '돎' : '못 돎'} · ${r.out.results.map(x => `${x.scene} ${x.label || x.kind}`).join(' · ')}${r.out.changed_during ? ' · 도는 중 소스가 바뀜' : ''}`);
      if (r.out.baseline_updated) say(`다음 기준 묶음 = 이번 대상 — ${r.out.baseline_updated}`);
      say(`결과 파일: ${r.file}`);
      return r.exit;
    } finally {
      lock.release();
    }
  },
  // 지금 성능 지문으로 통과한 check 결과가 있는가 — 끝줄 하나와 끝 코드(컨텐츠 공정 화면 서버가 그대로 쓴다). 판을 안 띄우고 잠금도 안 쥔다
  verify() {
    const root = repoRoot();
    const r = verifyCore({ root, loadAdapter: name => loadAdapter(name, { root, opt: {} }) });
    say(r.line);
    return r.exit;
  },
};
// 아직 안 붙은 명령 — 붙는 조각 번호(플랜 7절). 지금은 없음
const LATER = {};
const HERE_ONLY = new Set(['check', 'verify', 'tidy']);
const DISK_CMDS = new Set(['build', 'measure', 'noise', 'limit', 'compare', 'same', 'find', 'fix', 'round', 'loop', 'confirm', 'check']);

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
  // 잴 리포 — 폴더가 없으면 시작 전에 멈춘다. 머지 전 검사 · 시험 결과 치우기는 공정이 든 리포의 것이라 --repo 를 안 받는다
  //   (받은 척하고 이 리포를 보면 「통과」가 다른 서버 이야기가 된다)
  if (opt.repo !== undefined) {
    if (HERE_ONLY.has(cmd)) { warn(`명령 ${cmd} 는 공정이 든 리포만 본다 — --repo 를 안 받음`); return EXIT.cannotStart; }
    try { targetRoot(opt); } catch (e) { warn(e.message); return EXIT.cannotStart; }
  }
  // 디스크 여유 — 빌드 · 판을 띄우는 명령은 시작 전에(도중에 실패하지 않게). 모자라면 드라이브 · 여유 MB 를 찍고 종료 2
  if (DISK_CMDS.has(cmd)) {
    const g = runs.diskGate({ dir: runsDir(targetRoot(opt)), what: `perf ${cmd}` });
    if (!g.ok) { warn(g.why); return EXIT.cannotStart; }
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
