'use strict';
// 시험 전용 대본 연결부(플랜 조각 19) — 이름 scripted. 표적으로는 만들기 어려운 판(새 것만 죽음 · 처리량만 낮음 · 오염이 한쪽에만 몰림)을 시험하는 탈것이고,
//   표적과 이름이 다른 연결부가 같은 실행기로 끝까지 도는지 보는 대상이다(C12). 실서버 연결부 목록에 끼지 않게 adapters/ 가 아니라 test/ 에 둔다
//   쓰는 법: perf.js <명령> --adapter Tools/PerfPipeline/test/scripted-adapter.js --script <대본.json> …
//   대본 = 판마다 낼 값(판정 지표 · 보조 지표 · 통제 · 필수 조건 · 지나간 양)과 끝나는 꼴(정상 · 죽음 · 시간 초과) — 값 꼴은 scripted-child.js 머리 주석
//     대본 머리에 scenes · metrics · gateProfile · sameMode · threadedPaths 를 적으면 그것을 약속 값으로 쓴다(없으면 장면 a · b, 지표 cost · cpu, 관문 record, 여러 스레드 코드 없음)
//     관문 값(가짜 PC 값)은 같은 대본의 gate 칸 — 연결부가 아니라 실행기가 --fake-pc <대본> 으로 읽는다(몸통이 시험을 모르게)
//   작업 폴더 = <판 묶음>/work/ 에 대본 사본 script.json · 실행 묶음 = scripted-child.js + script.json — 새 것은 작업 폴더의 대본을 바꿔 만든다
const fs = require('fs');
const path = require('path');
const cp = require('child_process');
const { runsDir } = require('../lib/paths');
const { dirHash, fileSha } = require('../lib/srchash');
const { writeBundle } = require('../lib/measure');

const CHILD = path.join(__dirname, 'scripted-child.js');
const CHILD_NAME = 'scripted-child.js', SCRIPT_NAME = 'script.json';
const BUNDLE_FILES = [CHILD_NAME, SCRIPT_NAME];
const DEFAULT_SCENES = ['a', 'b'].map(name => ({ name, warmup: 0, window: 0.2, required: true, kind: 'synthetic' }));
const DEFAULT_SCRIPT = {
  defaults: {
    primary: 1000, secondary: 500, control: { load: 100 },
    required: { throughput: { value: 100, limit: 100, ok: true }, ticks: { value: 10, limit: 10, ok: true }, loss: { value: 0, limit: 0, ok: true }, latency: { value: 5, limit: 50, ok: true } },
    passed: { steps: 10 }, end: 'ok',
  },
};

function create(ctx = {}) {
  const opt = ctx.opt || {};
  const runRoot = ctx.runRoot || path.join(runsDir(ctx.root), 'adapter-check');
  const workDir = path.join(runRoot, 'work');
  const given = typeof opt.script === 'string' ? path.resolve(opt.script) : null;
  const readScript = f => JSON.parse(fs.readFileSync(f, 'utf8'));
  // 약속 값을 정할 대본 — 준 대본, 없으면 작업 폴더의 사본, 그것도 없으면 기본 대본
  const head = given && fs.existsSync(given) ? readScript(given) : fs.existsSync(path.join(workDir, SCRIPT_NAME)) ? readScript(path.join(workDir, SCRIPT_NAME)) : DEFAULT_SCRIPT;
  const children = new Set();

  function stop() {
    let n = 0;
    for (const c of children) { if (c.exitCode === null && c.signalCode === null) { try { c.kill(); n++; } catch { /* 이미 끝남 */ } } }
    return n;
  }

  // 작업 폴더가 비었으면 대본을 사본으로 뜬다 — 준 대본이 없으면 기본 대본
  function seedWork() {
    if (fs.existsSync(path.join(workDir, SCRIPT_NAME))) return;
    fs.mkdirSync(workDir, { recursive: true });
    fs.writeFileSync(path.join(workDir, SCRIPT_NAME), given ? fs.readFileSync(given) : JSON.stringify(DEFAULT_SCRIPT, null, 2) + '\n');
  }

  function build(dir = workDir) {
    if (dir === workDir) seedWork();
    if (!fs.existsSync(path.join(dir, SCRIPT_NAME))) throw new Error(`작업 폴더에 대본이 없음: ${path.join(dir, SCRIPT_NAME)}`);
    const src = dirHash(dir);
    if (!src.ok) throw new Error(`작업 폴더 지문을 못 읽음 — ${src.why}`);
    const bundleDir = path.join(runRoot, 'bundles', src.hash);
    fs.mkdirSync(bundleDir, { recursive: true });
    fs.copyFileSync(CHILD, path.join(bundleDir, CHILD_NAME));
    fs.copyFileSync(path.join(dir, SCRIPT_NAME), path.join(bundleDir, SCRIPT_NAME));
    return writeBundle(bundleDir, BUNDLE_FILES, { source: src.hash, built_from: dir });
  }

  // 판 하나 — 묶음 안의 scripted-child.js 를 node 로 띄운다. 명령줄의 「실행 파일」은 그 스크립트(측정기가 묶음 지문과 대조한다)
  function run(bundle, scene, runDir, perRun) {
    const out = path.join(runDir, 'out');
    fs.mkdirSync(out, { recursive: true });
    const p = perRun || {};
    const requested = { scene: scene.name };
    for (const k of ['seq', 'role', 'pair', 'attempt']) if (p[k] !== undefined && p[k] !== null) requested[k] = p[k];
    const script = path.join(bundle.dir, SCRIPT_NAME), child = path.join(bundle.dir, CHILD_NAME);
    const args = ['--script', script, '--out-dir', out];
    for (const [k, v] of Object.entries(requested)) args.push('--' + k, String(v));
    const so = fs.openSync(path.join(out, 'stdout.txt'), 'w'), se = fs.openSync(path.join(out, 'stderr.txt'), 'w');
    const c = cp.spawn(process.execPath, [child, ...args], { stdio: ['ignore', so, se], windowsHide: true });
    children.add(c);
    const done = new Promise(resolve => {
      let settled = false;
      const end = r => { if (settled) return; settled = true; children.delete(c); try { fs.closeSync(so); fs.closeSync(se); } catch { /* 닫힘 */ } resolve(r); };
      c.on('exit', (code, signal) => end({ code, signal }));
      c.on('error', e => end({ code: -1, signal: null, error: e.message }));
    });
    return { pid: c.pid, command: [child, ...args], requested, done };
  }

  // 판 보고 — 자식이 쓴 out/report.json 을 약속 5 꼴로. 없거나 깨졌으면 「못 읽음」
  function report(runDir) {
    const f = path.join(runDir, 'out', 'report.json');
    if (!fs.existsSync(f)) return { unreadable: `보고 파일 없음: ${f}` };
    let r;
    try { r = JSON.parse(fs.readFileSync(f, 'utf8')); } catch (e) { return { unreadable: `보고 파일이 깨짐: ${f} — ${e.message}` }; }
    return { primary: r.primary, secondary: r.secondary, control: r.control || {}, required: r.required || {}, passed: r.passed, applied: r.applied, phases: r.phases, segments: r.segments, moved: r.moved || null, raw: f };
  }

  // 결과 같음 녹음 — 대본의 output 줄을 output.txt 로(장면 · 묶음마다 대본이 정한 그대로)
  function capture(bundle, scene, dir) {
    const out = dir || path.join(runRoot, 'captures', `${scene.name || scene}-${Date.now()}`);
    fs.mkdirSync(out, { recursive: true });
    const child = path.join(bundle.dir, CHILD_NAME);
    const r = cp.spawnSync(process.execPath, [child, '--script', path.join(bundle.dir, SCRIPT_NAME), '--scene', scene.name || scene, '--out-dir', out, '--capture'], { encoding: 'utf8', windowsHide: true });
    const file = path.join(out, 'output.txt');
    return { ok: r.status === 0 && fs.existsSync(file), file, exit: r.status, exe_sha256: fs.existsSync(child) ? fileSha(child) : null, not_seen: ['대본이 정한 줄만 낸다 — 시험 전용'] };
  }

  return {
    name: 'scripted',
    workDir,
    allow: ['script.json'],
    deny: ['scripted-child.js'],
    build,
    scenes: Array.isArray(head.scenes) ? head.scenes : DEFAULT_SCENES,
    run,
    stop,
    report,
    metrics: Object.assign({ primary: { name: 'cost', better: 'lower' }, secondary: { name: 'cpu', better: 'lower' }, control: ['load'] }, head.metrics || {}, { pick: () => ((head.metrics || {}).primary || { name: 'cost' }).name }),
    capture,
    sameMode: head.sameMode || 'exact',
    minKinds: head.minKinds === undefined ? null : head.minKinds,
    invariants: Array.isArray(head.invariants) ? head.invariants : [],
    sampleTarget: h => ({ pid: h.pid, thread: { name: 'main' }, module: 'node' }),
    selfClock: rep => {
      if (!rep || !Array.isArray(rep.phases)) return null;
      const total = rep.phases.reduce((a, p) => a + p.ms, 0);
      const shares = {};
      for (const p of rep.phases) shares[p.name] = total > 0 ? +(p.ms / total).toFixed(4) : 0;
      return { unit: 'ms', shares };
    },
    gateProfile: head.gateProfile || { mode: 'record', cooldown: false },
    threadedPaths: Array.isArray(head.threadedPaths) ? head.threadedPaths : [],   // 한 바퀴의 동시성 관문 시험(조각 11 · 12) — 머리에 적으면 그 경로를 고친 바퀴가 관문을 돌고 tsan: null 이라 「미검증 → 채택」
    tsan: null,
    // 장시간 판(조각 13) — 대본의 segments(구간 끝 메모리 바이트 — 수 또는 { bytes })를 그대로. 판 인자 long 은 안 넘긴다(대본 값이 길이와 무관)
    longrun: { scene: (head.scenes && head.scenes[0] && head.scenes[0].name) || 'a', length: 1, memory: rep => (rep && Array.isArray(rep.segments) ? rep.segments.map((s, i) => (typeof s === 'number' ? { at: i + 1, bytes: s } : s)) : []) },
    restore: () => ({ ok: true, killed: stop(), changed: [] }),
    fixRules: ['script.json 의 값만 고친다 — 시험 전용 연결부'],
    ready: bundle => {
      const miss = [];
      if (!bundle) {
        if (given && !fs.existsSync(given)) miss.push(`대본 없음: ${given}`);
        if (!fs.existsSync(CHILD)) miss.push(`자식 없음: ${CHILD}`);
        return miss;
      }
      for (const f of BUNDLE_FILES) if (!fs.existsSync(path.join(bundle.dir, f))) miss.push(`실행 묶음에 ${f} 없음 (${path.join(bundle.dir, f)})`);
      return miss;
    },
  };
}

module.exports = { create };
