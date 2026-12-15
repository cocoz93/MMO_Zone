'use strict';
// 서버 성능 공정 실행기(플랜 2.1) — 순서를 쥔 것은 이것 하나다. 숫자 해석은 판정기, 서버 지식은 연결부 몫이고 이 파일은 서버 이름을 모른다
//   쓰는 법: node Tools/PerfPipeline/perf.js <명령> [--adapter <이름|파일>] [그 밖의 인자]
//     adapter   연결부 약속 열넷만 검사 — 빠지면 「약속 빠짐: <이름>」 종료 2
//     hash      성능 지문 — 못 읽으면 값 대신 「지문 읽기 실패」 종료 3
//     measure   판 하나 — --scene <장면> [--bundle <실행 묶음 폴더>] [--run-root <판 묶음 폴더>] [--set k=v,…] [--timeout-sec <초>]
//               묶음을 안 주면 연결부가 작업 폴더에서 짓는다. PC 잠금을 남이 쥐면 종료 6 · 끝줄 「결과 파일: <경로>」
//               관문(플랜 4.1)은 연결부의 gateProfile 대로 — [--gate enforce|record](enforce 는 잔열 기다림까지) · [--fake-pc <파일>](시험 전용 가짜 PC 값)
//     build     실행 묶음 짓기 — [--work <작업 폴더>](없으면 연결부의 작업 폴더) [--run-root <판 묶음 폴더>] · 끝줄 「결과 파일: <묶음>/bundle.json」
//     noise     흔들림 표본 — --scene <장면> [--pairs <쌍 수, 기본 20>] [--bundle <묶음>] [--noise <파일>](기본 <판 묶음 뿌리>/noise.json) · 같은 묶음을 옛 · 새 양쪽에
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
//               고침 · 수정 없음 · AI 실패 0 · 범위 밖(되돌림) 1 · 차단을 못 켬 · 답안이 보임 2 · 감사 걸림 · 되돌리기 실패 5 · 끝줄 「결과 파일: <판 묶음>/fix-<n>.json」
//     round · loop · confirm · check · verify — 조각마다 붙는다(아직 없는 명령은 종료 2)
//   끝 코드 = lib/paths.js 의 EXIT
const fs = require('fs');
const path = require('path');
const { EXIT, repoRoot, runsDir, nativeBuildDir } = require('./lib/paths');
const { loadAdapter, AdapterError } = require('./lib/adapter');
const { perfHash } = require('./lib/srchash');
const lock = require('./lib/lock');
const { measureOne, newRunRoot, readBundle, exitOf } = require('./lib/measure');
const { compareScene, collectNoise, LABEL } = require('./lib/compare');
const { judgeScene, loadCapture, exitOfSame } = require('./lib/same');
const { config } = require('./lib/paths');
const { gateFromOptions } = require('./lib/gate');
const { analyze, runSampler, exitOfFind, LABEL: FIND_LABEL } = require('./lib/find');
const { runFix, scopeProblem, restoreDir, fileMap, exitOfFix, LABEL: FIX_LABEL } = require('./lib/fix');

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

// 판 묶음 폴더 · 연결부 · 관문 · 설정을 한 번에 — noise · compare · build 공통
function setup(opt) {
  const root = repoRoot();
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
// 교대 비교 판정 → 끝 코드. 판정 · 미결은 0(공정이 다음으로 간다), 못 읽음 4, 근거 부족 2, 멈춤 5 — 모르는 갈래도 0 으로 새지 않게 멈춤
function exitOfVerdict(kind) {
  switch (kind) {
    case 'faster': case 'slower': case 'noDiff': case 'secondarySlower': case 'rejected': case 'ok':
    case 'newFailed': case 'newNoisy': case 'cantBlame': return EXIT.ok;
    case 'unreadable': return EXIT.unreadable;
    case 'insufficient': return EXIT.cannotStart;
    case 'oldFailed': case 'noRun': case 'contam2': case 'stopped': return EXIT.stopped;
    default: return EXIT.stopped;
  }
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
      const fixed = await compareScene(Object.assign({ scene: opt.scene, mode: 'fixed' }, base));
      const otherRecs = [];
      let final = fixed.verdict;
      if (fixed.verdict.kind === 'faster') {
        for (const o of others) {
          say(`다른 장면 ${o}`);
          const r = await compareScene(Object.assign({ scene: o, mode: 'other' }, base));
          otherRecs.push(r);
          say(`  ${o}: ${r.verdict.label}${r.verdict.why ? ' — ' + r.verdict.why : ''}`);
          if (r.verdict.kind === 'rejected') { final = { kind: 'rejected', label: LABEL.rejected, why: `${o} 장면에서 느려짐` }; break; }
          if (r.verdict.kind !== 'ok') { final = Object.assign({}, r.verdict, { why: `${o} 장면 — ${r.verdict.why || r.verdict.label}` }); break; }
        }
      }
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
  async find(opt) {
    const cfg = config();
    const fromFile = typeof opt.samples === 'string';
    if (!fromFile && typeof opt.scene !== 'string') { warn('표본 파일이나 장면을 안 줌 — --samples <파일> 또는 --scene <이름>'); return EXIT.cannotStart; }
    // 표본 판의 틱 수 — 표적이 표본 도구보다 먼저 끝나지 않게(find.sampleTicks). 사람이 ticks 를 줬으면 그 값
    if (!fromFile && !/(^|,)\s*ticks=/.test(typeof opt.set === 'string' ? opt.set : '')) opt.set = [typeof opt.set === 'string' ? opt.set : '', `ticks=${cfg.find.sampleTicks}`].filter(Boolean).join(',');
    const root = repoRoot();
    const runRoot = typeof opt['run-root'] === 'string' ? path.resolve(opt['run-root']) : newRunRoot(runsDir(root));
    fs.mkdirSync(runRoot, { recursive: true });
    const a = adapterOf(opt, { runRoot });
    const skip = typeof opt.skip === 'string' ? opt.skip.split(',').filter(Boolean) : [];
    let k = 1;
    while (fs.existsSync(path.join(runRoot, `find-${k}.json`))) k++;
    const file = path.join(runRoot, `find-${k}.json`);
    const fail = (kind, why) => ({ kind, label: FIND_LABEL[kind], why });
    const done = (r, extra) => {
      fs.writeFileSync(file, JSON.stringify(Object.assign({ at: new Date().toISOString(), adapter: a.name }, extra, r), null, 2) + '\n');
      say(`원인 찾기: ${r.label}${r.why ? ' — ' + r.why : ''}`);
      if (r.counts) say(`일한 표본 ${r.counts.worked} · 기다린 표본 ${r.counts.waited} · 본 횟수 ${r.counts.looks} · 스택이 덮은 몫 ${(100 * r.stack_coverage).toFixed(1)}%`);
      const yes = x => (x.ok === true ? '맞음' : x.ok === false ? '어긋남' : '미검증');
      for (const c of (r.candidates || []).slice(0, 5)) {
        say(`  ${c.rank}. ${c.function} ${(100 * c.share).toFixed(1)}% (자기 ${(100 * c.self_share).toFixed(1)}%)${c.phase ? ' · 구간 ' + c.phase : ''} · 부른 쪽 ${c.caller || '?'} @ ${c.caller_file || '?'}:${c.caller_line || '?'} · 줄 ${c.file || '?'}:${c.line || '?'}`
          + ` — 함수 ${yes(c.checks.function)} · 줄 ${yes(c.checks.line)} · 부른 줄 ${yes(c.checks.caller)}${c.skipped ? ' · 건너뜀' : ''}${c.below_min ? ' · 문턱 미만' : ''}`);
      }
      if (r.compare) say(`서버 시계 대조 — 시계 1위 ${r.compare.clock_top} · 표본 1위 ${r.compare.sampled_top}`);
      for (const n of r.notes || []) say(n);
      say(`결과 파일: ${file}`);
      return exitOfFind(r.kind);
    };
    const analyzeFile = (samples, clockFile, src, extra) => {
      let sample, clock = null;
      try { sample = JSON.parse(fs.readFileSync(samples, 'utf8')); } catch (e) { return done(fail('unreadable', `표본 파일을 못 읽음 — ${e.message}`), extra); }
      if (clockFile) { try { clock = JSON.parse(fs.readFileSync(clockFile, 'utf8')).self_clock || null; } catch (e) { return done(fail('unreadable', `시계(판 보고)를 못 읽음 — ${e.message}`), extra); } }
      const r = analyze(sample, a.sampleTarget({ pid: sample.pid }), clock, { srcRoot: src, allow: a.allow, deny: a.deny, skip });
      return done(r, Object.assign({ samples, self_clock_from: clockFile, src }, extra));
    };
    if (fromFile) return analyzeFile(path.resolve(opt.samples), typeof opt['self-clock'] === 'string' ? path.resolve(opt['self-clock']) : null, typeof opt.src === 'string' ? path.resolve(opt.src) : a.workDir, {});

    // 표본 판 — 표본 도구는 공정의 도구다(묶음에 안 든다). 없으면 준비물 빠짐
    const sampler = path.join(nativeBuildDir(root), 'Release', process.platform === 'win32' ? 'perf_sampler.exe' : 'perf_sampler');
    if (!fs.existsSync(sampler)) { warn(`준비 안 됨 — 표본 도구 없음: ${sampler} (node Tools/PerfPipeline/native/check-sampler.js --build 로 짓는다)`); return EXIT.cannotStart; }
    let gate;
    try { gate = gateFromOptions(a.gateProfile, opt, { log: say, sample: true }); } catch (e) { warn(e.message); return EXIT.cannotStart; }
    const owner = lock.hold(`perf find ${a.name} ${opt.scene}`);
    if (owner) { warn(`다른 측정 · 봇 테스트가 PC 잠금을 쥐고 있어 시작 안 함 — pid ${owner.pid} · ${owner.what}`); return EXIT.locked; }
    try {
      let bundle;
      if (opt.bundle !== undefined) { const r = bundleArg(opt.bundle, 'bundle'); if (!r.bundle) { warn(r.why); return EXIT.cannotStart; } bundle = r.bundle; }
      else {
        const miss = await a.ready(null);
        if (miss.length) { warn('준비 안 됨 — ' + miss.join(' · ')); return EXIT.cannotStart; }
        try { bundle = await a.build(a.workDir); } catch (e) { warn('실행 묶음 빌드 실패 — ' + e.message); return EXIT.cannotStart; }
      }
      const seconds = opt.seconds !== undefined ? Number(opt.seconds) : cfg.find.sampleSeconds;
      const timeoutMs = opt['timeout-sec'] !== undefined ? Number(opt['timeout-sec']) * 1000 : null;
      say(`표본 판 — ${a.name} · ${opt.scene} · 묶음 ${bundle.hash.slice(0, 12)} · 표본 ${seconds}초 · ${opt.set}`);
      let sp = null, endedAt = null, sampleFile = null;
      const r = await measureOne({ adapter: a, bundle, scene: opt.scene, runRoot, root, perRun: { seq: 1, role: 'sample' }, timeoutMs, gate, log: say,
        onLaunch: (h, dir) => {
          h.done.then(() => { endedAt = Date.now(); });
          const t = a.sampleTarget(h);
          sampleFile = path.join(dir, 'sample.json');
          sp = new Promise(res => setTimeout(res, cfg.find.attachDelayMs)).then(() => runSampler(sampler, t.pid, seconds, sampleFile, cfg.find.sampleTop));
        } });
      const s = sp ? await sp : null;
      const extra = { scene: opt.scene, bundle: { hash: bundle.hash, source: bundle.source || null, dir: bundle.dir }, run_dir: r.runDir, run_outcome: r.outcome, set: opt.set, seconds, sampler: s && { code: s.code, err: s.err } };
      const src = bundle.built_from || a.workDir;
      if (!s) return done(fail('unreadable', `표본 판을 못 띄움 — ${r.outcome}: ${r.why}`), extra);
      if (s.code === 3) return done(fail('cannotAttach', `표본 도구가 표적에 못 붙음(관리자 창 우회는 안 함 — 플랜 8.1 ⑴) — ${s.err}`), extra);
      if (s.code !== 0) return done(fail('unreadable', `표본 도구 끝 코드 ${s.code} — ${s.err}`), extra);
      if (endedAt !== null && endedAt < s.at) return done(fail('unreadable', `표적이 표본 도중에 끝남 — find.sampleTicks(${cfg.find.sampleTicks})를 늘릴 것`), extra);
      if (r.outcome !== 'ok') return done(fail('unreadable', `표본 판이 정상으로 안 끝남 — ${r.outcome}: ${r.why}`), extra);
      return analyzeFile(sampleFile, path.join(r.runDir, 'report.json'), src, extra);
    } finally {
      lock.release();
    }
  },
  // 수정기 한 번(플랜 2.1 · 7절 조각 10) — 원인 찾기 결과의 후보 하나를 AI 에게 맡기고, 바뀐 파일을 앞뒤 바이트로 세어 범위 검사(실행기 몫)까지
  //   빌드 · 결과 같음 · 판정은 한 바퀴(조각 11)가 한다. 공정은 커밋하지 않는다
  async fix(opt) {
    if (typeof opt.find !== 'string') { warn('원인 찾기 결과를 안 줌 — --find <find-N.json>'); return EXIT.cannotStart; }
    let fr;
    try { fr = JSON.parse(fs.readFileSync(path.resolve(opt.find), 'utf8')); } catch (e) { warn(`원인 찾기 결과를 못 읽음 — ${e.message}`); return EXIT.cannotStart; }
    const cands = Array.isArray(fr.candidates) ? fr.candidates : [];
    const cand = opt.rank !== undefined ? cands.find(c => c.rank === Number(opt.rank)) : fr.pick;
    if (!cand) { warn(`고칠 후보가 없음 — ${opt.rank !== undefined ? `순위 ${opt.rank} 없음` : `원인 찾기 판정 ${fr.label || fr.kind}`}`); return EXIT.cannotStart; }
    const root = repoRoot();
    const runRoot = typeof opt['run-root'] === 'string' ? path.resolve(opt['run-root']) : newRunRoot(runsDir(root));
    fs.mkdirSync(runRoot, { recursive: true });
    const a = adapterOf(opt, { runRoot });
    const workDir = typeof opt.work === 'string' ? path.resolve(opt.work) : a.workDir;
    if (!fs.existsSync(workDir)) { warn(`작업 폴더가 없음: ${workDir} — build 로 먼저 뜨거나 --work 로 줄 것`); return EXIT.cannotStart; }
    let k = 1;
    while (fs.existsSync(path.join(runRoot, `fix-${k}.json`))) k++;
    const file = path.join(runRoot, `fix-${k}.json`);
    const owner = lock.hold(`perf fix ${a.name}`);
    if (owner) { warn(`다른 측정 · 봇 테스트가 PC 잠금을 쥐고 있어 시작 안 함 — pid ${owner.pid} · ${owner.what}`); return EXIT.locked; }
    try {
      say(`수정기 — ${a.name} · 후보 ${cand.rank}. ${cand.function} · 작업 폴더 ${workDir}`);
      const r = await runFix({ root, adapter: a, workDir, candidate: cand, candidates: cands, recordDir: path.join(runRoot, `fix-${k}`), log: say });
      // 범위 검사 — 실행기 몫(수정기는 자기 수정을 채점하지 않는다 · 플랜 2.1). 밖이면 AI 앞 바이트로 되돌리고 막힘
      let scope = null;
      if (r.kind === 'changed') {
        const why = scopeProblem(r.files, a.allow, a.deny);
        scope = { ok: !why, problem: why };
        if (why) {
          const back = restoreDir(workDir, r.before.dir, fileMap(r.before.dir));
          r.restored = back;
          Object.assign(r, back.ok ? { kind: 'outOfScope', label: FIX_LABEL.outOfScope, why }
            : { kind: 'restoreFailed', label: FIX_LABEL.restoreFailed, why: `${why} — 되돌렸는데 앞과 다른 파일이 남음: ${back.left.map(x => x.file).join(' · ')}` });
        }
      }
      fs.writeFileSync(file, JSON.stringify(Object.assign({ at: new Date().toISOString(), adapter: a.name, find: path.resolve(opt.find) }, r, { scope }), null, 2) + '\n');
      for (const f of r.files) say(`  ${f.change} ${f.file} — ${f.class === 'allow' ? '허용' : f.class === 'deny' ? '금지' : '그 밖'}`);
      if (r.restored) say(`되돌림 — ${r.restored.ok ? 'AI 앞 바이트와 같음' : '앞과 다른 파일이 남음'}`);
      say(`수정기: ${r.label}${r.why ? ' — ' + r.why : ''}`);
      say(`결과 파일: ${file}`);
      return exitOfFix(r.kind);
    } finally {
      lock.release();
    }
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
const LATER = { round: 11, loop: 13, confirm: 13, check: 17, verify: 17 };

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
