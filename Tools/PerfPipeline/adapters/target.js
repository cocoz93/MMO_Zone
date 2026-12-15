'use strict';
// 표적 프로그램 연결부(플랜 2.3 · 6.1) — 몸통이 부르는 약속 열넷을 표적(native/target)에 맞춰 채운다. 서버를 아는 곳은 연결부뿐이다
//   작업 폴더 = <판 묶음>/work/ (native/target 의 사본 — 수정기는 여기만 고친다. 리포의 추적 파일은 안 건드린다)
//   실행 묶음 = <판 묶음>/bundles/<작업 폴더 지문>/ (perf_target.exe · pdb · bundle.json) — 옛 · 새를 따로 사본으로 둔다
//   판정 지표 = work_units(결정적) · 보조 지표 = busy_ms(게임 스레드 진짜 시계) — 플랜 6.1
const fs = require('fs');
const path = require('path');
const cp = require('child_process');
const { TOOL, runsDir, config } = require('../lib/paths');
const { dirHash, fileSha } = require('../lib/srchash');
const { writeBundle } = require('../lib/measure');
const { parseBuildOut } = require('../lib/tsan');

const SRC = path.join(TOOL, 'native', 'target');
// 동시성 관문의 대상 구간 — 고친 파일 → 그 파일의 코드가 도는 구간(report.json phases 의 이름). 송신 스레드 코드는 그 스레드가 쓴 줄 수도 본다
//   목록에 없는 파일(새로 만든 것 · 머리 파일 · 틱 고리)은 모든 구간
const PHASES = ['input', 'move', 'view', 'batch', 'notify', 'submit'];
const PHASES_OF = { 'game/move.cpp': ['input', 'move'], 'game/view.cpp': ['view'], 'game/notify.cpp': ['batch', 'notify', 'submit'], 'game/send.cpp': ['submit'] };
const SENDER_FILES = ['game/send.cpp'];
const WIN = process.platform === 'win32';
const EXE = WIN ? 'perf_target.exe' : 'perf_target';
const PDB = 'perf_target.pdb';
const BUNDLE_FILES = WIN ? [EXE, PDB] : [EXE];

// 장면 — 표적은 틱 수로 끝나므로 window 는 명목 시간(150틱 ≈ 2~3초). 시간 초과 = (warmup + window) × measure.timeoutFactor + timeoutPadSec
const SCENES = ['dense', 'sparse', 'churn'].map(name => ({ name, warmup: 0, window: 3, required: true, kind: 'synthetic' }));
// 넘기는 설정 — 표적이 report.json 의 args 로 되돌려 주는 열쇠와 같은 이름(넘긴 것과 적용된 것을 열쇠마다 대조)
const BASE = { ticks: 150, seed: 1, tick_ms: 0, segments: 6 };
// --set k=v,k=v — 시험 전용 인자(jitter_pct · jitter_seed · drift_pct · mem_slope_kb · tick_ms)를 판에 넘긴다. run_index · 판마다의 jitter_seed 는 판 인자에서(perRunArgs)
// 시험 전용 열쇠(조각 11 T6) — 표적에 안 넘기고 연결부가 판 인자로 바꾼다: spike_seq 번째 판 하나만 판정 지표를 spike_pct% 높인다(「옛 판 하나 튐」 · 기준판 이탈 시험)
//   방법 = 그 판에만 drift_pct = spike_pct ÷ seq(표적은 f = 1 + drift_pct/100 × run_index). 표적이 drift 를 %g(유효 6자리)로 되돌려 주므로 6자리로 잘라 넘긴다(넘긴 설정 대조가 글자로 견줌)
//   old_mem_slope_kb — 옛 판(role old)에만 --mem-slope-kb 로 넘긴다(조각 13 T8 「옛 것이 뒤쪽에서 줄어드는 판」 — 살아 있는 바이트 보고를 구간마다 그만큼 바꾼다)
const TEST_ONLY = ['spike_seq', 'spike_pct', 'old_mem_slope_kb'];
function parseSet(s) {
  const o = {};
  if (typeof s !== 'string') return o;
  for (const kv of s.split(',').filter(Boolean)) { const [k, v] = kv.split('='); if (k && v !== undefined) o[k.trim()] = v.trim(); }
  return o;
}

function create(ctx = {}) {
  const runRoot = ctx.runRoot || path.join(runsDir(ctx.root), 'adapter-check');
  const workDir = path.join(runRoot, 'work');
  const extra = parseSet(ctx.opt && ctx.opt.set);
  const children = new Set();
  const src0 = dirHash(SRC, { skip: ['fixes'] });   // restore 의 「바뀐 것 없음」 대조 — 연결부는 원본을 고치지 않는다

  function stop() {
    let n = 0;
    for (const c of children) { if (c.exitCode === null && c.signalCode === null) { try { c.kill(); n++; } catch { /* 이미 끝남 */ } } }
    return n;
  }

  // 실행 묶음 — 작업 폴더가 비었으면 원본을 사본으로 뜬다(가짜 수정기의 답안 fixes/ 는 안 옮긴다 — 수정기가 답을 보면 안 된다)
  function build(dir = workDir) {
    if (dir === workDir && (!fs.existsSync(workDir) || !fs.readdirSync(workDir).length)) fs.cpSync(SRC, workDir, { recursive: true, filter: s => path.relative(SRC, s).split(path.sep)[0] !== 'fixes' });
    const src = dirHash(dir, { skip: ['fixes'] });
    if (!src.ok) throw new Error(`작업 폴더 지문을 못 읽음 — ${src.why}`);
    const bdir = path.join(runRoot, 'build');
    const gen = WIN ? ['-G', 'Visual Studio 17 2022', '-A', 'x64'] : ['-DCMAKE_BUILD_TYPE=Release'];
    const cfg = cp.spawnSync('cmake', ['-S', path.join(TOOL, 'native'), '-B', bdir, ...gen, `-DPERF_TARGET_SRC=${dir.split(path.sep).join('/')}`], { encoding: 'utf8' });
    if (cfg.status !== 0) throw new Error(`cmake 구성 실패(끝 코드 ${cfg.status}) ${(cfg.stdout + cfg.stderr).slice(-400)}`);
    const b = cp.spawnSync('cmake', ['--build', bdir, '--config', 'Release', '--target', 'perf_target'], { encoding: 'utf8', maxBuffer: 64 << 20 });
    if (b.status !== 0) throw new Error(`빌드 실패(끝 코드 ${b.status}) ${(b.stdout + b.stderr).slice(-600)}`);
    const outDir = WIN ? path.join(bdir, 'Release') : bdir;
    const bundleDir = path.join(runRoot, 'bundles', src.hash);
    fs.mkdirSync(bundleDir, { recursive: true });
    for (const f of BUNDLE_FILES) fs.copyFileSync(path.join(outDir, f), path.join(bundleDir, f));
    return writeBundle(bundleDir, BUNDLE_FILES, { source: src.hash, built_from: dir });
  }

  // 같은 이름 프로세스가 이미 떠 있나 — 있으면 죽이지 않고 띄우기 전에 멈춘다(약속 4). 남이 띄운 판과 CPU 를 나눠 재면 값이 틀린다
  function sameNameRunning() {
    const r = WIN
      ? cp.spawnSync('tasklist', ['/FI', `IMAGENAME eq ${EXE}`, '/FO', 'CSV', '/NH'], { encoding: 'utf8', windowsHide: true })
      : cp.spawnSync('pgrep', ['-x', EXE], { encoding: 'utf8' });
    const re = new RegExp(`^"?${EXE.replace('.', '\\.')}"?,"?(\\d+)`, 'i');
    return WIN ? (r.stdout || '').split(/\r?\n/).map(l => (l.match(re) || [])[1]).filter(Boolean).map(Number)
      : (r.stdout || '').split(/\s+/).filter(Boolean).map(Number);
  }

  // 판 인자 → 표적 인자 — run_index 는 띄운 차례(--drift-pct 가 판 순번에 비례해 보고 값을 바꾼다),
  //   jitter_pct 를 줬으면 jitter_seed 를 판마다 바꾼다(밑 씨앗 × 100000 + 차례 — 같은 씨앗이면 판마다 같은 흔들림이라 흔들림이 아니다)
  function perRunArgs(perRun) {
    const o = {};
    const seq = perRun && Number.isInteger(perRun.seq) ? perRun.seq : null;
    if (seq !== null) o.run_index = seq;
    if (seq !== null && extra.jitter_pct !== undefined && Number(extra.jitter_pct) !== 0) o.jitter_seed = (Number(extra.jitter_seed) || 1) * 100000 + seq;
    if (seq !== null && extra.spike_seq !== undefined && seq === Number(extra.spike_seq)) o.drift_pct = Number((Number(extra.spike_pct) / seq).toPrecision(6));
    if (perRun && perRun.long) o.ticks = config().target.longTicks;   // 장시간 판 — 틱 수로 길이를 늘린다(--set ticks 보다 이김)
    if (perRun && perRun.role === 'old' && extra.old_mem_slope_kb !== undefined) o.mem_slope_kb = Number(extra.old_mem_slope_kb);
    return o;
  }

  function run(bundle, scene, runDir, perRun) {
    const busy = sameNameRunning();
    if (busy.length) throw new Error(`같은 이름 프로세스가 이미 떠 있음 — ${EXE} pid ${busy.join(' · ')} (죽이지 않음)`);
    const out = path.join(runDir, 'out');
    fs.mkdirSync(out, { recursive: true });
    const pass = Object.fromEntries(Object.entries(extra).filter(([k]) => !TEST_ONLY.includes(k)));
    const requested = Object.assign({ scene: scene.name }, BASE, pass, perRunArgs(perRun));
    const args = ['--scene', scene.name, '--out-dir', out];
    for (const [k, v] of Object.entries(requested)) if (k !== 'scene') args.push('--' + k.replace(/_/g, '-'), String(v));
    const exe = path.join(bundle.dir, EXE);
    const so = fs.openSync(path.join(out, 'stdout.txt'), 'w'), se = fs.openSync(path.join(out, 'stderr.txt'), 'w');
    const child = cp.spawn(exe, args, { stdio: ['ignore', so, se], windowsHide: true });
    children.add(child);
    const done = new Promise(resolve => {
      let settled = false;
      const end = r => { if (settled) return; settled = true; children.delete(child); try { fs.closeSync(so); fs.closeSync(se); } catch { /* 닫힘 */ } resolve(r); };
      child.on('exit', (code, signal) => end({ code, signal }));
      child.on('error', e => end({ code: -1, signal: null, error: e.message }));   // 실행 파일이 없음 등 — 띄우지 못함
    });
    return { pid: child.pid, command: [exe, ...args], requested, done };
  }

  // 판 보고 — 표적의 out/report.json. 없거나 깨졌으면 「못 읽음」(0 으로 읽지 않는다)
  function report(runDir) {
    const f = path.join(runDir, 'out', 'report.json');
    if (!fs.existsSync(f)) return { unreadable: `보고 파일 없음: ${f}` };
    let r;
    try { r = JSON.parse(fs.readFileSync(f, 'utf8')); } catch (e) { return { unreadable: `보고 파일이 깨짐: ${f} — ${e.message}` }; }
    // 지연 = 한 틱의 work_units 최댓값 ≤ 평균 틱 × maxTickRatio — 결정적 값(벽시계 max_tick_ms 는 남의 부하로 튀어 기록만 · wall_max_tick_ms)
    const ratio = config().target.maxTickRatio;
    const meanTick = r.ticks > 0 ? r.work_units_raw / r.ticks : 0;
    const lim = Math.floor(ratio * meanTick);
    return {
      primary: r.work_units,
      secondary: r.busy_ms,
      control: { inputs_expected: r.inputs_expected, ticks_expected: r.ticks_expected },
      required: {
        throughput: { value: r.inputs_processed, limit: r.inputs_expected, ok: r.inputs_processed === r.inputs_expected },
        ticks: { value: r.ticks, limit: r.ticks_expected, ok: r.done === true && r.ticks === r.ticks_expected },
        loss: { value: r.lines_dropped, limit: 0, ok: r.lines_dropped === 0 },
        latency: { value: r.max_tick_units, limit: lim, ok: Number.isFinite(r.max_tick_units) && r.max_tick_units <= lim, unit: 'work_units', ratio_limit: ratio, mean_tick_units: Math.round(meanTick), wall_max_tick_ms: r.max_tick_ms },
      },
      passed: { ticks: r.ticks, lines_written: r.lines_written },
      applied: Object.assign({ scene: r.scene }, r.args),
      phases: r.phases,
      segments: r.segments,
      raw: f,
    };
  }

  // 결과 같음 녹음 — exact: 출력 파일 바이트 그대로. 녹음에 쓴 실행 파일의 지문과 이 방식이 못 보는 것을 같이 낸다
  function capture(bundle, scene, dir) {
    const out = dir || path.join(runRoot, 'captures', `${scene.name || scene}-${Date.now()}`);
    fs.mkdirSync(out, { recursive: true });
    const exe = path.join(bundle.dir, EXE);
    const r = cp.spawnSync(exe, ['--scene', scene.name || scene, '--out-dir', out, '--seed', String(BASE.seed), '--ticks', String(BASE.ticks)], { encoding: 'utf8', windowsHide: true });
    const file = path.join(out, 'output.txt');
    return {
      ok: r.status === 0 && fs.existsSync(file), file, exit: r.status, exe_sha256: fs.existsSync(exe) ? fileSha(exe) : null,
      not_seen: ['출력 파일에 안 쓰는 내부 상태(밀린 줄 수 · 메모리)', '송신 스레드의 쓰기 시점 — 바이트만 본다'],
    };
  }

  return {
    name: 'target',
    workDir,
    allow: ['game/'],
    deny: ['core/', 'fixes/'],   // core/ = work_units 를 세는 쪽 · fixes/ = 가짜 수정기의 답안(조각 10)
    build,
    scenes: SCENES,
    run,
    stop,
    report,
    metrics: {
      primary: { name: 'work_units', better: 'lower' },
      secondary: { name: 'busy_ms', better: 'lower' },
      control: ['inputs_expected', 'ticks_expected'],
      pick: () => 'work_units',   // 표적은 어느 파일을 고쳐도 같은 지표
    },
    capture,
    sameMode: 'exact',
    minKinds: null,
    invariants: [],
    sampleTarget: h => ({ pid: h.pid, thread: { name: 'perf-game' }, module: 'perf_target' }),
    // 서버 자기 시계 — 게임 스레드 구간별 ms 몫(표본과 대조 · 원인 찾기의 「계측 불일치」 판단에 쓴다)
    selfClock: rep => {
      if (!rep || !Array.isArray(rep.phases)) return null;
      const total = rep.phases.reduce((a, p) => a + p.ms, 0);
      const shares = {};
      for (const p of rep.phases) shares[p.name] = total > 0 ? +(p.ms / total).toFixed(4) : 0;
      // 구간 → 그 구간에서 game::run 이 부르는 함수(tick.cpp) — 원인 찾기가 표본의 함수 몫을 구간 몫으로 모아 시계와 1위를 견준다
      const functions = { input: 'game::handleInputs', move: 'game::moveEntities', view: 'game::computeViews', batch: 'game::prepareBatches', notify: 'game::buildNotifications', submit: 'game::submitBatches' };
      return { unit: 'ms', shares, functions };
    },
    gateProfile: { mode: 'record', cooldown: false },   // 판정이 결정적 지표라 PC 상태로 판을 버리지 않는다(관문 시험만 enforce 로 강제 — T6)
    threadedPaths: ['game/send.cpp', 'game/tick.cpp'],   // 게임 스레드와 송신 스레드가 같이 만지는 코드
    // 동시성 관문(플랜 4.7) — WSL 의 g++ -fsanitize=thread 로 작업 폴더를 짓고(native/tsan.sh build) 장면마다 짧은 판(target.tsanTicks)을 돈다
    //   tools = { call(셸 인자) · wslPath } — 몸통(lib/tsan.js)이 넘긴다. 지은 것은 WSL 안 ~/perf-tsan/target/work — 같은 소스면 셸이 다시 안 짓는다
    tsan: {
      build: async (dir, tools) => {
        const r = await tools.call(['build', tools.wslPath(dir), 'work']);
        const p = parseBuildOut(r.out);
        const last = String(r.text || '').trim().split(/\r?\n/).slice(-1)[0] || '(출력 없음)';
        const ok = r.code === 0 && p.manifest.length > 0 && !!p.exe_sha256;
        return Object.assign({ ok, why: ok ? null : `${r.error ? r.error + ' · ' : ''}tsan.sh build 끝 코드 ${r.code} — ${last}`, name: 'work', text: r.text }, p);
      },
      run: async (b, scene, outDir, tools) => {
        fs.mkdirSync(outDir, { recursive: true });
        const args = ['run', b.name, '--scene', scene, '--out-dir', tools.wslPath(outDir), '--ticks', String(config().target.tsanTicks), '--seed', String(BASE.seed), '--tick-ms', '0', '--segments', String(BASE.segments)];
        const r = await tools.call(args);
        const f = path.join(outDir, 'report.json');
        let report = null, why = r.error || null;
        if (fs.existsSync(f)) { try { report = JSON.parse(fs.readFileSync(f, 'utf8')); } catch (e) { why = `보고 파일이 깨짐 — ${e.message}`; } } else why = why || `보고 파일 없음: ${f}`;
        return { code: r.code, text: r.text, report, why };
      },
      // 실행량 — 지나간 양 = 틱 수(완주 표시 · 기대 틱 수와 함께) · 대상 구간 = 고친 파일의 구간 work_units(+ 송신 스레드면 쓴 줄 수)
      coverage: (rep, files) => {
        const names = new Set(), all = files.some(f => !PHASES_OF[f.file]);
        for (const f of files) for (const ph of (PHASES_OF[f.file] || PHASES)) names.add(ph);
        const phases = Array.isArray(rep.phases) ? rep.phases : [];
        const units = (all ? PHASES : PHASES.filter(n => names.has(n))).map(n => { const ph = phases.find(x => x.name === n); return { name: n, value: ph ? ph.work : null }; });
        if (files.some(f => SENDER_FILES.includes(f.file))) units.push({ name: 'lines_written', value: rep.lines_written });
        return { progress: { name: 'ticks', value: rep.ticks, expected: rep.ticks_expected, done: rep.done === true }, units };
      },
    },
    // 장시간 판(플랜 4.6) — 60분 대신 target.longTicks 틱(dense). length 는 명목 분 — 측정기의 시간 한도 계산에만 쓴다
    //   메모리 = core 가 스스로 센 살아 있는 바이트(live_bytes — 결정적). 프로세스 사설 바이트(private_bytes)는 기록만 — 송신 스레드 버퍼가 판마다 다른 때에 커져 흔들린다(조각 13 실측)
    //   이 판이 못 보는 것: core 할당자(allocBatch)를 안 거치는 메모리(std 컨테이너 등)
    longrun: {
      scene: 'dense',
      length: 1,
      memory: rep => (rep && Array.isArray(rep.segments) ? rep.segments.map(s => ({ at: s.tick, bytes: s.live_bytes, private_bytes: s.private_bytes })) : []),
    },
    // 중단 뒤 원래대로 — 자기가 띄운 표적만 끄고, 원본 소스가 그대로인지 스스로 본다(연결부는 설정 파일을 안 바꾼다)
    restore: () => {
      const killed = stop();
      const now = dirHash(SRC, { skip: ['fixes'] });
      const changed = src0.ok && now.ok && now.hash !== src0.hash ? [SRC] : [];
      return { ok: changed.length === 0 && now.ok, killed, changed };
    },
    fixRules: [
      'game/ 아래 파일만 고친다 — core/ 는 work_units 를 세는 쪽이라 금지(범위 검사가 막는다)',
      '출력 파일(output.txt)의 줄 내용 · 순서 · 개수를 바꾸지 않는다 — 결과 같음이 바이트 그대로 본다',
      '후보 하나만 고치고 구조를 키우지 않는다',
    ],
    // 준비 확인 — 묶음 전(null)이면 소스 · 도구, 묶음이 있으면 그 안의 실행 파일 · pdb. 빠진 것을 이름으로 낸다
    ready: bundle => {
      const miss = [];
      if (!bundle) {
        if (!fs.existsSync(path.join(SRC, 'core')) || !fs.existsSync(path.join(SRC, 'game'))) miss.push(`표적 소스 없음: ${SRC}`);
        if (!fs.existsSync(path.join(TOOL, 'native', 'CMakeLists.txt'))) miss.push(`빌드 정의 없음: ${path.join(TOOL, 'native', 'CMakeLists.txt')}`);
        const c = cp.spawnSync('cmake', ['--version'], { encoding: 'utf8' });
        if (c.status !== 0) miss.push('도구 없음: cmake');
        return miss;
      }
      for (const f of BUNDLE_FILES) if (!fs.existsSync(path.join(bundle.dir, f))) miss.push(`실행 묶음에 ${f} 없음 (${path.join(bundle.dir, f)})`);
      return miss;
    },
  };
}

module.exports = { create, SCENES };
