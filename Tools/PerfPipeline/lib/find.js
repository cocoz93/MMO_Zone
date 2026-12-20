'use strict';
// 원인 찾기(플랜 2.1 · 2.4) — 표본 JSON → 후보 표(함수 · 몫 · 부른 쪽 · 줄). 서버 자기 시계(구간 몫)와 대조해 어긋나면 「계측 불일치」로 멈춘다
//   몫의 분모 = 그 스레드의 일한 표본(worked) — 기다린 표본은 따로 세고 분모에 안 넣는다(2.4 · M24)
//   한 표본은 스택의 안쪽부터 바깥으로 올라가며 「우리 모듈 · 고쳐도 되는 경로(allow)」의 첫 함수에 매긴다 — 금지 경로(core/)나
//   남의 모듈(ntdll · 런타임)에서 쓴 시간은 그것을 부른 고칠 수 있는 함수 몫이다. 그래서 후보 하나의 몫 = 그 함수를 고치면 손댈 수 있는 시간
//   함수 이름 · 부른 쪽 · 소스 줄을 각각 확인해 따로 적고(2.4), 줄 정보가 없으면 후보는 내되 「소스 줄 미검증」
//   결과 kind: ok · fewSamples(표본 부족) · mismatch(계측 불일치) · unreadable · cannotAttach(표본 도구가 못 붙음 — 우회하지 않고 멈춤, 8.1 ⑴)
const fs = require('fs');
const path = require('path');
const { spawn } = require('child_process');
const { EXIT, config } = require('./paths');
const { listFiles } = require('./srchash');

const LABEL = { ok: '후보 있음', fewSamples: '표본 부족', mismatch: '계측 불일치', unreadable: '못 읽음', cannotAttach: '표본 도구가 못 붙음', noCandidate: '고칠 수 있는 후보 없음' };
function exitOfFind(kind) {
  switch (kind) {
    case 'ok': case 'noCandidate': return EXIT.ok;
    case 'fewSamples': return EXIT.cannotStart;   // 근거 부족과 같은 끝 코드
    case 'unreadable': return EXIT.unreadable;
    case 'mismatch': case 'cannotAttach': return EXIT.stopped;
    default: return EXIT.stopped;
  }
}

// 접은 스택의 한 칸 「함수@파일:줄」 — 줄 정보가 없으면 함수만
function parseFrame(s) {
  const m = /^(.*)@([^@;]+):(\d+)$/.exec(s);
  return m ? { func: m[1], file: m[2], line: Number(m[3]) } : { func: s, file: null, line: null };
}
const shortOf = f => (f.includes('!') ? f.slice(f.indexOf('!') + 1) : f);
const lastName = f => shortOf(f).split('::').pop().replace(/<.*$/, '');

// 소스 폴더의 파일 이름 → 상대 경로들(표본의 스택은 파일 이름만 싣는다). 같은 이름이 둘 이상이면 어느 쪽인지 못 가린다
//   목록은 listFiles — 소스 폴더가 git 작업 폴더면 git 목록(빌드 폴더 · .git 을 안 걷는다) · 아니면 다 걷되 .git 은 뺀다
function fileIndex(srcRoot) {
  const idx = new Map();
  if (!srcRoot || !fs.existsSync(srcRoot)) return idx;
  for (const r of listFiles(srcRoot).files) { const k = r.split('/').pop().toLowerCase(); idx.set(k, [...(idx.get(k) || []), r]); }
  return idx;
}
// 그 파일이 어디인가 — allow · deny · other(소스 폴더 안이지만 어느 쪽도 아님) · outside(소스 폴더 밖) · ambiguous · unknown(줄 정보 없음)
function classOf(file, idx, allow, deny) {
  if (!file) return { cls: 'unknown', rel: null };
  const hits = idx.get(String(file).toLowerCase()) || [];
  if (hits.length !== 1) return { cls: hits.length ? 'ambiguous' : 'outside', rel: null };
  const rel = hits[0];
  if (deny.some(d => rel.startsWith(d))) return { cls: 'deny', rel };
  return { cls: allow.some(a => rel.startsWith(a)) ? 'allow' : 'other', rel };
}

// 함수의 몸 — 정의 줄(「이름(」이 있고 ; 로 안 끝나는 줄)부터 중괄호가 닫히는 줄까지. 못 찾으면 null
function bodyRange(lines, name) {
  for (let s = 0; s < lines.length; s++) {
    if (!new RegExp(`\\b${name}\\s*\\(`).test(lines[s]) || /;\s*$/.test(lines[s])) continue;
    let depth = 0, seen = false;
    for (let i = s; i < lines.length && i < s + 2000; i++) {
      for (const ch of lines[i]) { if (ch === '{') { depth++; seen = true; } else if (ch === '}') depth--; }
      if (seen && depth === 0) return [s + 1, i + 1];
      if (!seen && /;\s*$/.test(lines[i])) break;
    }
  }
  return null;
}
// 세 가지를 따로 — 함수 이름이 그 파일에 정의돼 있나 · 줄이 그 함수 몸 안인가 · 부른 줄에 그 함수 이름이 있나. ok: true · false · null(미검증)
function verify(c, srcRoot, idx) {
  const read = rel => { try { return fs.readFileSync(path.join(srcRoot, rel), 'utf8').split(/\r?\n/); } catch { return null; } };
  const name = lastName(c.function);
  const out = { function: { ok: null, why: '파일을 모름' }, line: { ok: null, why: '줄 정보 없음' }, caller: { ok: null, why: '부른 줄 정보 없음' } };
  const lines = c.file ? read(c.file) : null;
  const range = lines ? bodyRange(lines, name) : null;
  if (lines) out.function = range ? { ok: true, why: `${c.file}:${range[0]}~${range[1]}` } : { ok: false, why: `${c.file} 에 ${name}( 정의가 없음` };
  if (c.line !== null && range) out.line = c.line >= range[0] && c.line <= range[1] ? { ok: true, why: `${c.file}:${c.line}` } : { ok: false, why: `${c.file}:${c.line} 이 몸(${range.join('~')}) 밖` };
  if (c.caller_file && c.caller_line !== null) {
    const cc = classOf(c.caller_file, idx, [''], []);
    const cl = cc.rel ? read(cc.rel) : null;
    const text = cl && cl[c.caller_line - 1];
    out.caller = text === undefined || text === null ? { ok: null, why: `${c.caller_file}:${c.caller_line} 을 못 읽음` }
      : new RegExp(`\\b${name}\\b`).test(text) ? { ok: true, why: `${cc.rel}:${c.caller_line}` } : { ok: false, why: `${cc.rel}:${c.caller_line} 에 ${name} 이 없음` };
  }
  return out;
}

// 표본 → 후보 표. sample = 표본 도구 JSON · target = { thread:{name}|{tid}, module } (연결부 sampleTarget) · clock = 연결부 selfClock 결과(없으면 대조 없음)
//   opts = { srcRoot, allow, deny, skip:[함수], minWorked, minSharePct }
function analyze(sample, target, clock, opts = {}) {
  const cfg = config();
  const minWorked = opts.minWorked !== undefined ? opts.minWorked : cfg.find.minWorkedSamples;
  const minShare = (opts.minSharePct !== undefined ? opts.minSharePct : cfg.stop.minSharePct) / 100;
  const res = (kind, why, extra = {}) => Object.assign({ kind, label: LABEL[kind], why }, extra);
  if (!sample || !Array.isArray(sample.threads)) return res('unreadable', '표본 JSON 에 threads 가 없음');
  // 볼 스레드 — tid · 이름 · 함수(스레드 이름이 없는 대상: 일한 스택에 그 함수가 든 스레드 가운데 일한 표본이 가장 많은 것)
  const want = (target && target.thread) || {};
  const hasFunc = t => (t.stacks || []).some(s => String(s.stack).split(';').some(x => { const f = parseFrame(x).func; return shortOf(f) === want.func; }));
  const th = want.func !== undefined ? sample.threads.filter(hasFunc).sort((a, b) => (b.worked || 0) - (a.worked || 0))[0]
    : sample.threads.find(t => (want.tid !== undefined ? t.tid === want.tid : t.name === want.name));
  if (!th) return res('unreadable', `볼 스레드(${JSON.stringify(want)})가 표본에 없음 — 있는 것: ${sample.threads.map(t => t.name || t.tid).join(' · ')}`);
  const counts = { looks: th.looks, worked: th.worked, waited: th.waited, waited_idle: th.waited_idle, waited_in_call: th.waited_in_call, failed: th.failed, walk_failed: th.walk_failed };
  if (!(th.worked >= minWorked)) return res('fewSamples', `일한 표본 ${th.worked} < ${minWorked}`, { counts });
  const W = th.worked;
  const mod = target && target.module ? target.module + '!' : '';
  const ours = f => !mod || f.startsWith(mod);
  const allow = opts.allow || [], deny = opts.deny || [], skip = new Set(opts.skip || []);
  const idx = fileIndex(opts.srcRoot);
  const stacks = Array.isArray(th.stacks) ? th.stacks : [];
  const covered = stacks.reduce((a, s) => a + s.samples, 0);
  const anyLine = stacks.some(s => s.stack.split(';').some(x => parseFrame(x).line !== null));

  // 매기기 — 줄 정보가 있으면 안쪽부터 첫 「우리 모듈 · allow」 함수, 없으면 경로를 못 가리니 안쪽부터 첫 우리 모듈 함수
  const by = new Map();
  let unfixable = 0;
  for (const s of stacks) {
    const fr = s.stack.split(';').map(parseFrame);
    let i = fr.length - 1;
    for (; i >= 0; i--) if (ours(fr[i].func) && (!anyLine || classOf(fr[i].file, idx, allow, deny).cls === 'allow')) break;
    if (i < 0) { unfixable += s.samples; continue; }
    const f = fr[i], up = fr[i - 1] || { func: null, file: null, line: null };
    const e = by.get(f.func) || { function: f.func, samples: 0, lines: new Map(), callers: new Map(), file: f.file };
    e.samples += s.samples;
    if (f.line !== null) e.lines.set(f.line, (e.lines.get(f.line) || 0) + s.samples);
    const ck = `${up.func}\t${up.file}\t${up.line}`;
    e.callers.set(ck, (e.callers.get(ck) || 0) + s.samples);
    by.set(f.func, e);
  }
  const top = m => [...m.entries()].sort((a, b) => b[1] - a[1])[0];
  const selfOf = new Map((th.self || []).map(x => [x.function, x.samples]));
  const inclOf = new Map((th.inclusive || []).map(x => [x.function, x.samples]));
  const phaseOf = fn => { const m = clock && clock.functions; if (!m) return null; for (const [p, fs_] of Object.entries(m)) if ([].concat(fs_).includes(shortOf(fn))) return p; return null; };
  const candidates = [...by.values()].sort((a, b) => b.samples - a.samples).map((e, k) => {
    const hl = top(e.lines), cl = top(e.callers);
    const [cf, cfile, cline] = cl ? cl[0].split('\t') : [null, null, null];
    const where = classOf(e.file, idx, allow, deny);
    const c = {
      rank: k + 1, function: e.function, phase: phaseOf(e.function),
      share: +(e.samples / W).toFixed(4), samples: e.samples,
      self_share: selfOf.has(e.function) ? +(selfOf.get(e.function) / W).toFixed(4) : 0,
      inclusive_share: inclOf.has(e.function) ? +(inclOf.get(e.function) / W).toFixed(4) : null,
      file: where.rel, path_class: where.cls, line: hl ? hl[0] : null,
      caller: cf === 'null' ? null : cf, caller_file: cfile === 'null' ? null : cfile, caller_line: cline === 'null' ? null : Number(cline),
      below_min: e.samples / W < minShare, skipped: skip.has(e.function),
    };
    c.checks = verify(c, opts.srcRoot, idx);
    c.line_verified = c.checks.line.ok === true;
    return c;
  });
  const pick = candidates.find(c => !c.skipped && !c.below_min) || null;
  const notes = [];
  if (covered < 0.95 * W) notes.push(`스택 표가 일한 표본의 ${(100 * covered / W).toFixed(1)}% 만 덮음 — 몫이 낮게 나옴(표본 도구의 top 을 늘릴 것)`);
  if (!anyLine) notes.push('소스 줄 미검증 — 표본에 줄 정보가 없음(pdb 에 줄 정보가 없거나 못 읽음). 함수 단위 후보로만 간다');
  else if (pick && !pick.line_verified) notes.push(`소스 줄 미검증 — ${pick.checks.line.why}`);

  // 서버 자기 시계와 대조 — 구간마다 그 구간 함수의 몫(위에서 매긴 것)을 더해 1위 구간이 같은가. 다르면 표본이나 시계 둘 중 하나가 틀렸다
  let compare = null;
  if (clock && clock.shares && clock.functions) {
    const sampled = {};
    for (const p of Object.keys(clock.shares)) sampled[p] = 0;
    for (const c of candidates) if (c.phase) sampled[c.phase] = +(sampled[c.phase] + c.share).toFixed(4);
    const first = o => Object.entries(o).sort((a, b) => b[1] - a[1])[0][0];
    compare = { clock_unit: clock.unit, clock: clock.shares, sampled, clock_top: first(clock.shares), sampled_top: first(sampled) };
    compare.ok = compare.clock_top === compare.sampled_top;
  } else notes.push('서버 자기 시계 대조 없음 — 시계 값이나 구간 · 함수 대응이 없음');
  const base = { thread: { tid: th.tid, name: th.name || null }, counts, stack_coverage: +(covered / W).toFixed(4), unfixable_share: +(unfixable / W).toFixed(4), candidates, pick, compare, notes, line_info: anyLine };
  if (compare && !compare.ok) return res('mismatch', `서버 시계 1위 구간 ${compare.clock_top}(${(100 * compare.clock[compare.clock_top]).toFixed(1)}%) · 표본 1위 구간 ${compare.sampled_top}(${(100 * compare.sampled[compare.sampled_top]).toFixed(1)}%)`, base);
  if (!pick) return res('noCandidate', candidates.length ? `남은 후보가 모두 ${minShare * 100}% 미만이거나 건너뜀` : '고칠 수 있는 경로의 함수가 표본에 없음', base);
  return res('ok', null, base);
}

// 표본을 붙이는 때 — attachDelayMs 와 장면의 준비 시간 가운데 긴 쪽(부하가 다 붙기 전 표본을 후보에 안 섞는다 · 표적 장면은 준비 0 이라 그대로)
function attachDelay(adapter, sceneName) {
  const sc = ((adapter && adapter.scenes) || []).find(x => x.name === sceneName);
  return Math.max(config().find.attachDelayMs, sc ? (sc.warmup || 0) * 1000 : 0);
}

// 표본 도구 띄우기 — pid 에 seconds 초 붙어 out 에 JSON. 끝 코드 3 = 못 붙음(OpenProcess 거부 — 8.1 ⑴)
function runSampler(exe, pid, seconds, out, top) {
  return new Promise(resolve => {
    const p = spawn(exe, [String(pid), String(seconds), out, '1', String(top)], { stdio: ['ignore', 'pipe', 'pipe'], windowsHide: true });
    let err = '';
    p.stderr.setEncoding('utf8').on('data', d => { err += d; });
    p.on('error', e => resolve({ code: -1, err: e.message, at: Date.now() }));
    p.on('close', code => resolve({ code, err: err.trim(), at: Date.now() }));
  });
}

// 원인 찾기 한 번 — perf.js find 와 한 바퀴(lib/round.js 3·4단계)가 같이 쓴다. 돌려주는 것 = { code, file, result, why }
//   --samples 면 파일만 읽고, 아니면 표본 판을 띄워 표본 도구를 붙인다. holdLock = 표본 판 동안 PC 잠금을 여기서 쥘지(한 바퀴는 이미 쥐고 부른다)
//   adapterOf(opt) = 연결부를 만드는 함수 — 표본 판의 틱 수(find.sampleTicks)를 넣은 설정으로 따로 만든다(사람이 ticks 를 줬으면 그 값)
async function findCore({ opt, root, runRoot, adapterOf, log = () => {}, warn = log, holdLock = true }) {
  const { nativeBuildDir } = require('./paths');
  const { gateFromOptions } = require('./gate');
  const { measureOne, readBundle } = require('./measure');
  const lock = require('./lock');
  const cfg = config();
  const fromFile = typeof opt.samples === 'string';
  if (!fromFile && typeof opt.scene !== 'string') { warn('표본 파일이나 장면을 안 줌 — --samples <파일> 또는 --scene <이름>'); return { code: EXIT.cannotStart, why: '사용법' }; }
  const o = Object.assign({}, opt);
  // 표본 판의 틱 수 — 표적이 표본 도구보다 먼저 끝나지 않게(find.sampleTicks). 사람이 ticks 를 줬으면 그 값
  if (!fromFile && !/(^|,)\s*ticks=/.test(typeof o.set === 'string' ? o.set : '')) o.set = [typeof o.set === 'string' ? o.set : '', `ticks=${cfg.find.sampleTicks}`].filter(Boolean).join(',');
  const a = adapterOf(o);
  const skip = typeof o.skip === 'string' ? o.skip.split(',').filter(Boolean) : [];
  let k = 1;
  while (fs.existsSync(path.join(runRoot, `find-${k}.json`))) k++;
  const file = path.join(runRoot, `find-${k}.json`);
  const fail = (kind, why) => ({ kind, label: LABEL[kind], why });
  const done = (r, extra) => {
    fs.writeFileSync(file, JSON.stringify(Object.assign({ at: new Date().toISOString(), adapter: a.name }, extra, r), null, 2) + '\n');
    log(`원인 찾기: ${r.label}${r.why ? ' — ' + r.why : ''}`);
    if (r.counts) log(`일한 표본 ${r.counts.worked} · 기다린 표본 ${r.counts.waited} · 본 횟수 ${r.counts.looks} · 스택이 덮은 몫 ${(100 * r.stack_coverage).toFixed(1)}%`);
    const yes = x => (x.ok === true ? '맞음' : x.ok === false ? '어긋남' : '미검증');
    for (const c of (r.candidates || []).slice(0, 5)) {
      log(`  ${c.rank}. ${c.function} ${(100 * c.share).toFixed(1)}% (자기 ${(100 * c.self_share).toFixed(1)}%)${c.phase ? ' · 구간 ' + c.phase : ''} · 부른 쪽 ${c.caller || '?'} @ ${c.caller_file || '?'}:${c.caller_line || '?'} · 줄 ${c.file || '?'}:${c.line || '?'}`
        + ` — 함수 ${yes(c.checks.function)} · 줄 ${yes(c.checks.line)} · 부른 줄 ${yes(c.checks.caller)}${c.skipped ? ' · 건너뜀' : ''}${c.below_min ? ' · 문턱 미만' : ''}`);
    }
    if (r.compare) log(`서버 시계 대조 — 시계 1위 ${r.compare.clock_top} · 표본 1위 ${r.compare.sampled_top}`);
    for (const n of r.notes || []) log(n);
    log(`결과 파일: ${file}`);
    return { code: exitOfFind(r.kind), file, result: r };
  };
  const analyzeFile = (samples, clockFile, src, extra) => {
    let sample, clock = null;
    try { sample = JSON.parse(fs.readFileSync(samples, 'utf8')); } catch (e) { return done(fail('unreadable', `표본 파일을 못 읽음 — ${e.message}`), extra); }
    if (clockFile) { try { clock = JSON.parse(fs.readFileSync(clockFile, 'utf8')).self_clock || null; } catch (e) { return done(fail('unreadable', `시계(판 보고)를 못 읽음 — ${e.message}`), extra); } }
    const r = analyze(sample, a.sampleTarget({ pid: sample.pid }), clock, { srcRoot: src, allow: a.allow, deny: a.deny, skip });
    return done(r, Object.assign({ samples, self_clock_from: clockFile, src }, extra));
  };
  if (fromFile) return analyzeFile(path.resolve(o.samples), typeof o['self-clock'] === 'string' ? path.resolve(o['self-clock']) : null, typeof o.src === 'string' ? path.resolve(o.src) : a.workDir, {});

  // 표본 판 — 표본 도구는 공정의 도구다(묶음에 안 들고, 잴 리포가 아니라 도구 자리에 있다). 없으면 준비물 빠짐
  const sampler = path.join(nativeBuildDir(), 'Release', process.platform === 'win32' ? 'perf_sampler.exe' : 'perf_sampler');
  if (!fs.existsSync(sampler)) { warn(`준비 안 됨 — 표본 도구 없음: ${sampler} (node Tools/PerfPipeline/native/check-sampler.js --build 로 짓는다)`); return { code: EXIT.cannotStart, why: `표본 도구 없음: ${sampler}` }; }
  let gate;
  try { gate = gateFromOptions(a.gateProfile, o, { log, sample: true }); } catch (e) { warn(e.message); return { code: EXIT.cannotStart, why: e.message }; }
  if (holdLock) {
    const owner = lock.hold(`perf find ${a.name} ${o.scene}`);
    if (owner) { warn(`다른 측정 · 봇 테스트가 PC 잠금을 쥐고 있어 시작 안 함 — pid ${owner.pid} · ${owner.what}`); return { code: EXIT.locked, why: '잠금' }; }
  }
  try {
    let bundle;
    if (o.bundle !== undefined) {
      const rb = typeof o.bundle === 'string' ? readBundle(path.resolve(o.bundle)) : { ok: false, why: '--bundle <실행 묶음 폴더> 를 안 줌' };
      if (!rb.ok) { warn(rb.why); return { code: EXIT.cannotStart, why: rb.why }; }
      bundle = rb.bundle;
    } else {
      const miss = await a.ready(null);
      if (miss.length) { warn('준비 안 됨 — ' + miss.join(' · ')); return { code: EXIT.cannotStart, why: miss.join(' · ') }; }
      try { bundle = await a.build(a.workDir); } catch (e) { warn('실행 묶음 빌드 실패 — ' + e.message); return { code: EXIT.cannotStart, why: e.message }; }
    }
    const seconds = o.seconds !== undefined ? Number(o.seconds) : cfg.find.sampleSeconds;
    const timeoutMs = o['timeout-sec'] !== undefined ? Number(o['timeout-sec']) * 1000 : null;
    log(`표본 판 — ${a.name} · ${o.scene} · 묶음 ${bundle.hash.slice(0, 12)} · 표본 ${seconds}초 · ${o.set}`);
    let sp = null, endedAt = null, sampleFile = null;
    const r = await measureOne({ adapter: a, bundle, scene: o.scene, runRoot, root, perRun: { seq: 1, role: 'sample' }, timeoutMs, gate, log,
      onLaunch: (h, dir) => {
        h.done.then(() => { endedAt = Date.now(); });
        const t = a.sampleTarget(h);
        sampleFile = path.join(dir, 'sample.json');
        sp = new Promise(res => setTimeout(res, attachDelay(a, o.scene))).then(() => runSampler(sampler, t.pid, seconds, sampleFile, cfg.find.sampleTop));
      } });
    const s = sp ? await sp : null;
    const extra = { scene: o.scene, bundle: { hash: bundle.hash, source: bundle.source || null, dir: bundle.dir }, run_dir: r.runDir, run_outcome: r.outcome, set: o.set, seconds, sampler: s && { code: s.code, err: s.err } };
    const src = bundle.built_from || a.workDir;
    if (!s) return done(fail('unreadable', `표본 판을 못 띄움 — ${r.outcome}: ${r.why}`), extra);
    if (s.code === 3) return done(fail('cannotAttach', `표본 도구가 표적에 못 붙음(관리자 창 우회는 안 함 — 플랜 8.1 ⑴) — ${s.err}`), extra);
    if (s.code !== 0) return done(fail('unreadable', `표본 도구 끝 코드 ${s.code} — ${s.err}`), extra);
    if (endedAt !== null && endedAt < s.at) return done(fail('unreadable', `표적이 표본 도중에 끝남 — find.sampleTicks(${cfg.find.sampleTicks})를 늘릴 것`), extra);
    if (r.outcome !== 'ok') return done(fail('unreadable', `표본 판이 정상으로 안 끝남 — ${r.outcome}: ${r.why}`), extra);
    return analyzeFile(sampleFile, path.join(r.runDir, 'report.json'), src, extra);
  } finally {
    if (holdLock) lock.release();
  }
}

module.exports = { analyze, runSampler, findCore, exitOfFind, parseFrame, bodyRange, attachDelay, LABEL };
