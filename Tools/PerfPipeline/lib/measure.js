'use strict';
// 측정기(플랜 2.1) — 판 하나: 준비 확인 · 띄우기 · 지문 · 보고 읽기 · 끄기 · 필수 조건 대조 · 판이 어떻게 끝났나
//   두 판의 비교는 하지 않는다(교대 비교 묶음 몫). 서버를 모른다 — 띄우기 · 보고는 연결부가 하고 여기는 순서와 기록만
//   판 폴더 = <판 묶음>/runs/<장면>-<n>/ 에 env.json(시각 · 실행 묶음 지문 · 명령줄 · 소스 지문 · PC 값 · 넘긴/적용된 설정) · report.json
//   판 결과(outcome): ok · notReady(띄우기 전에 멈춤) · cannotLaunch(연결부가 띄우기를 거절 — 같은 이름 프로세스 등) · wrongBundle(띄운 것이 넘긴 묶음이 아님) · died · timeout · unreadable · settingsMismatch · requiredFail
//     · contaminated(관문 어김 — 판 앞이면 띄우지 않음 · 판 뒤면 정상으로 끝난 판만 이것으로 바꾼다. 죽음 · 시간 초과 등은 결과를 그대로 두고 contam 에 관문 어김을 같이 낸다 — 누구 탓인지는 교대 비교 묶음이 4.5 로 가른다)
const fs = require('fs');
const os = require('os');
const path = require('path');
const crypto = require('crypto');
const { spawnSync } = require('child_process');
const { config, EXIT } = require('./paths');
const { loadAt } = require('./loadref');
const { perfHash, fileSha } = require('./srchash');

const sleep = ms => new Promise(r => setTimeout(r, ms));
const writeJson = (file, obj) => fs.writeFileSync(file, JSON.stringify(obj, null, 2) + '\n');

// 판 묶음 폴더 이름 — 현지 시각. 같은 초에 둘이면 -2 · -3
function newRunRoot(base) {
  const d = new Date(), two = n => String(n).padStart(2, '0');
  const stamp = `${d.getFullYear()}${two(d.getMonth() + 1)}${two(d.getDate())}-${two(d.getHours())}${two(d.getMinutes())}${two(d.getSeconds())}`;
  fs.mkdirSync(base, { recursive: true });
  for (let i = 1; ; i++) {
    const dir = path.join(base, i === 1 ? stamp : `${stamp}-${i}`);
    try { fs.mkdirSync(dir); return dir; } catch (e) { if (e.code !== 'EEXIST') throw e; }
  }
}
function nextRunDir(runRoot, scene) {
  const runs = path.join(runRoot, 'runs');
  fs.mkdirSync(runs, { recursive: true });
  for (let i = 1; ; i++) {
    const dir = path.join(runs, `${scene}-${i}`);
    try { fs.mkdirSync(dir); return dir; } catch (e) { if (e.code !== 'EEXIST') throw e; }
  }
}

// 실행 묶음 — 폴더 + bundle.json({ files: {이름: sha256}, hash, source }). 지문은 파일마다 sha256 을 이름 순으로 묶은 것
function bundleHash(files) {
  const h = crypto.createHash('sha256');
  for (const k of Object.keys(files).sort()) h.update(k + '\0' + files[k] + '\n');
  return h.digest('hex');
}
function writeBundle(dir, files, extra = {}) {
  const shas = {};
  for (const f of files) shas[f] = fileSha(path.join(dir, f));
  const b = Object.assign({ dir, files: shas, hash: bundleHash(shas), at: new Date().toISOString() }, extra);
  writeJson(path.join(dir, 'bundle.json'), Object.assign({}, b, { dir: undefined }));
  return b;
}
// 묶음을 다시 읽고 지금 파일과 맞춰 본다 — 빠진 파일은 ready 가 이름으로 내고, 바뀐 파일은 「넘긴 묶음이 아님」
function readBundle(dir) {
  const f = path.join(dir, 'bundle.json');
  if (!fs.existsSync(f)) return { ok: false, why: `실행 묶음 기록이 없음: ${f}` };
  const b = Object.assign(JSON.parse(fs.readFileSync(f, 'utf8')), { dir });
  const changed = Object.entries(b.files).filter(([n, sha]) => fs.existsSync(path.join(dir, n)) && fileSha(path.join(dir, n)) !== sha).map(([n]) => n);
  return { ok: true, bundle: b, changed };
}

// PC 값 — 판정이 아니라 기록용(판정은 lib/gate.js 관문). 유휴 CPU 는 1초 동안의 전체 코어 쉰 몫 — 관문을 쓰면 관문이 읽은 값(env.gate)을 보고 여기서는 다시 안 잰다
async function pcValues({ cpu = true } = {}) {
  const snap = () => os.cpus().reduce((a, c) => { const t = c.times; a.idle += t.idle; a.total += t.user + t.nice + t.sys + t.idle + t.irq; return a; }, { idle: 0, total: 0 });
  let busy = null;
  if (cpu) {
    const a = snap();
    await sleep(1000);
    const b = snap();
    busy = b.total > a.total ? 100 * (1 - (b.idle - a.idle) / (b.total - a.total)) : null;
  }
  return {
    cpu_busy_pct_1s: busy === null ? null : +busy.toFixed(2),
    uptime_hours: +(os.uptime() / 3600).toFixed(2),
    logical_cores: os.cpus().length,
    cpu_model: (os.cpus()[0] || {}).model || null,
    total_mem_gb: +(os.totalmem() / 2 ** 30).toFixed(1),
    free_mem_gb: +(os.freemem() / 2 ** 30).toFixed(1),
    platform: `${os.platform()} ${os.release()}`,
    node: process.version,
  };
}

// 넘긴 설정과 실제 적용된 설정 — 넘긴 열쇠마다 같아야 한다(적용 쪽에만 있는 열쇠는 안 본다)
function settingsDiff(requested, applied) {
  if (!applied || typeof applied !== 'object') return Object.keys(requested || {}).map(k => `${k}: 적용 값을 못 읽음`);
  return Object.entries(requested || {}).filter(([k, v]) => String(applied[k]) !== String(v)).map(([k, v]) => `${k}: 넘김 ${v} · 적용 ${applied[k]}`);
}

// 판 하나 — 연결부의 run(묶음, 장면, 판 폴더, 판 인자) 은 { pid, command:[실행 파일, …인자], requested, done: Promise<{code, signal}> } 를 돌려준다
//   perRun = 판 인자 { seq(띄운 차례, 1부터) · role(old · new) · pair(쌍 자리) · attempt(그 자리 몇 번째) } — 연결부가 판마다 다른 값으로 바꿔 넘긴다
//   timeoutMs = 판 시간 한도를 덮어쓸 때(perf.js --timeout-sec). 없으면 (준비 + 측정 구간) × measure.timeoutFactor + timeoutPadSec
//   gate = lib/gate.js 의 관문(없으면 관문 없이 — 시험 · 손 확인용). 판 앞 어김이면 띄우지 않고 contaminated · 판 뒤 어김은 contam 으로
//   onLaunch(h, runDir) = 띄운 바로 뒤 한 번(원인 찾기의 표본 판 — 표본 도구를 붙인다). 돌려준 값은 안 기다린다 — 부른 쪽이 따로 기다린다
//   돌려주는 것 = { outcome, why, env, runDir, contam: [{ check, name, why }] }
async function measureOne({ adapter, bundle, scene, runRoot, root, perRun = { seq: 1 }, timeoutMs: timeoutOverride = null, gate = null, log = () => {}, onLaunch = null }) {
  const sc = adapter.scenes.find(s => s.name === scene);
  const runDir = nextRunDir(runRoot, scene);
  const env = { at: new Date().toISOString(), adapter: adapter.name, scene, run_dir: runDir, per_run: perRun, outcome: null, why: null };
  const finish = (outcome, why, extra = {}) => {
    Object.assign(env, extra, { outcome, why, finished_at: new Date().toISOString() });
    writeJson(path.join(runDir, 'env.json'), env);
    return { outcome, why, env, runDir, contam: env.contam || [] };
  };
  if (!sc) return finish('notReady', `모르는 장면: ${scene} (있는 것: ${adapter.scenes.map(s => s.name).join(' · ')})`);
  // 인원 — 판 인자에 없고 연결부가 판마다 인원을 바꿀 수 있으면 한계 기록 × limit.share(커밋 비교 인원 · lib/loadref.js). 못 정하면 띄우지 않는다
  if (adapter.load && (perRun.load === undefined || perRun.load === null)) {
    const la = loadAt(root, adapter, scene, config().limit.share, bundle.dir);
    if (la.why) return finish('notReady', `인원을 못 정함 — ${la.why}`);
    perRun = Object.assign({}, perRun, { load: la.load, load_ref: { limit: la.limit, share: la.share, basis: la.basis } });
    env.per_run = perRun;
  }
  env.bundle = { dir: bundle.dir, hash: bundle.hash, files: bundle.files, source: bundle.source || null };

  // 준비 확인 — 하나라도 빠지면 띄우기 전에 멈춘다(약속 14)
  const missing = await adapter.ready(bundle);
  if (missing.length) return finish('notReady', '준비 안 됨 — ' + missing.join(' · '), { missing });
  const re = readBundle(bundle.dir);
  if (re.ok && re.changed.length) return finish('wrongBundle', `실행 묶음 파일이 기록과 다름: ${re.changed.join(' · ')}`);

  env.source_before = perfHash(root, adapter.source);
  // 관문 판 앞 — 어기면(enforce) 띄우지 않는다. record 면 값과 어긴 것만 적고 띄운다
  let g0 = null;
  if (gate) {
    g0 = await gate.before(perRun);
    env.gate = { mode: gate.mode, sample: !!gate.sample, reader: gate.readerKind, before: g0, would_fail: g0.fails.map(f => f.check) };
    if (!g0.ok) return finish('contaminated', '관문 판 앞 어김 — ' + g0.fails.map(f => f.why).join(' · '), { contam: g0.fails });
  }
  env.pc = await pcValues({ cpu: !gate });
  if (gate) { const idle = g0.values.idle || []; env.pc.cpu_busy_pct_1s = idle.length ? idle[idle.length - 1] : null; }   // 관문이 잰 1초 값 가운데 마지막
  const cfg = config().measure;
  const timeoutMs = Number.isFinite(timeoutOverride) && timeoutOverride > 0 ? timeoutOverride : ((sc.warmup + sc.window) * cfg.timeoutFactor + cfg.timeoutPadSec) * 1000;
  const t0 = Date.now();
  let h;
  try { h = await adapter.run(bundle, sc, runDir, perRun); } catch (e) {
    // 연결부가 「PC 가 안 비어 안 띄웠다」고 알리면(e.contaminated) 판 앞 관문 어김과 같이 — 같은 자리를 다시 잰다
    if (e.contaminated) return finish('contaminated', `연결부가 오염으로 알림 — ${e.message}`, { contam: [{ check: 'launch', why: e.message }] });
    return finish('cannotLaunch', `띄우지 못함 — ${e.message}`);
  }
  env.command = h.command;
  env.pid = h.pid;
  env.requested = h.requested || {};
  // 띄운 것이 넘긴 묶음인가 — 명령줄의 실행 파일이 묶음 안에 있고 sha256 이 기록과 같아야 한다
  const exeRel = path.relative(bundle.dir, h.command[0]).split(path.sep).join('/');
  const exeSha = fs.existsSync(h.command[0]) ? fileSha(h.command[0]) : null;
  env.launched = { exe: h.command[0], sha256: exeSha, in_bundle: exeRel in bundle.files, matches_bundle: bundle.files[exeRel] === exeSha };
  if (!env.launched.matches_bundle) {
    await adapter.stop();
    return finish('wrongBundle', `띄운 실행 파일이 넘긴 묶음이 아님: ${h.command[0]}`);
  }
  if (onLaunch) onLaunch(h, runDir);
  let timedOut = false;
  const timer = setTimeout(() => { timedOut = true; adapter.stop(); }, timeoutMs);
  const ex = await h.done;
  clearTimeout(timer);
  env.exit = { code: ex.code, signal: ex.signal || null, wall_ms: Date.now() - t0, timeout_ms: timeoutMs };
  env.source_after = perfHash(root, adapter.source);
  // 관문 판 뒤 — 판 도중 소스 · 업데이트 기록 · 잔열. 어긴 것은 contam 에 모으고, 정상으로 끝난 판이면 아래에서 contaminated 로 바꾼다
  env.contam = [];
  if (gate) {
    const g1 = await gate.after(perRun, { env, before: g0 });
    env.gate.after = g1;
    env.gate.would_fail = [...env.gate.would_fail, ...g1.fails.map(f => f.check)];
    if (!g1.ok) env.contam = g1.fails;
  }
  const contamWhy = () => (env.contam.every(f => f.check === 'report') ? '연결부가 오염으로 알림 — ' : '관문 판 뒤 어김 — ') + env.contam.map(f => f.why).join(' · ');
  if (timedOut) return finish('timeout', `${timeoutMs / 1000}초 안에 안 끝남 — 공정이 멈춤`);

  // 보고 — 못 읽거나 지나간 양이 0 이면 「못 읽음」(0 으로 읽지 않는다). 죽은 판도 보고부터 본다(무엇이 남았나 기록)
  let rep;
  try { rep = await adapter.report(runDir); } catch (e) { rep = { unreadable: e.message }; }
  if (ex.code !== 0) return finish('died', `끝 코드 ${ex.code}${ex.signal ? ' · ' + ex.signal : ''}`, { report_note: rep && rep.unreadable || null });
  if (!rep || rep.unreadable) return finish('unreadable', `보고를 못 읽음 — ${rep ? rep.unreadable : '연결부가 아무것도 안 돌려줌'}`);
  // 연결부가 「이 판은 재는 쪽이 흐렸다」고 알림(부하 더미가 제때 못 보냄 등) — 관문 어김과 같이 다뤄 같은 자리를 다시 잰다. 「못 읽음」으로 두면 흔들림 표본 · 한계 찾기가 거기서 통째로 멈춘다
  if (rep.contaminated) env.contam.push({ check: 'report', why: String(rep.contaminated) });
  const passed = Object.entries(rep.passed || {});
  if (!passed.length || passed.some(([, v]) => !(Number(v) > 0))) return finish('unreadable', `지나간 양이 0 이거나 없음 — ${JSON.stringify(rep.passed || {})}`);

  env.applied = rep.applied || null;
  const diff = settingsDiff(env.requested, env.applied);
  const out = {
    adapter: adapter.name, scene, run_dir: runDir,
    primary: { name: adapter.metrics.primary.name, better: adapter.metrics.primary.better, value: rep.primary },
    secondary: { name: adapter.metrics.secondary.name, better: adapter.metrics.secondary.better, value: rep.secondary },
    control: rep.control || {}, required: rep.required || {}, passed: rep.passed, self_clock: adapter.selfClock(rep) || null, raw: rep.raw || null,
    moved: rep.moved || null,   // 연결부의 알림 — 막는 쪽이 판정 지표 밖으로 옮겨 감(반복이 멈춘다 — 플랜 8.2). 없으면 null
  };
  writeJson(path.join(runDir, 'report.json'), out);
  if (diff.length) return finish('settingsMismatch', '넘긴 설정과 적용된 설정이 다름 — ' + diff.join(' · '), { settings_diff: diff });
  // 필수 조건 넷(처리량 · 틱 진행 · 손실 · 지연) — 하나라도 없거나 어기면 그 판은 「필수 조건 어김」
  const NEED = ['throughput', 'ticks', 'loss', 'latency'];
  const bad = NEED.filter(k => !out.required[k] || out.required[k].ok !== true);
  if (bad.length) return finish('requiredFail', '필수 조건 어김 · 없음 — ' + bad.map(k => `${k} ${JSON.stringify(out.required[k] || null)}`).join(' · '));
  if (env.contam.length) return finish('contaminated', contamWhy());
  return finish('ok', null);
}

// 판 결과 → 실행기 끝 코드(lib/paths.js EXIT). 판이 섰지만 쓸 수 없는 결과는 「멈춤」 — 모르는 결과도 0 으로 새지 않게 멈춤으로 둔다
function exitOf(outcome) {
  switch (outcome) {
    case 'ok': return EXIT.ok;
    case 'notReady': case 'cannotLaunch': return EXIT.cannotStart;   // 띄우기 전에 멈춤 — 준비물 · 같은 이름 프로세스
    case 'unreadable': return EXIT.unreadable;                       // 보고가 없거나 지나간 양이 0
    case 'wrongBundle': case 'died': case 'timeout': case 'settingsMismatch': case 'requiredFail': return EXIT.stopped;
    case 'contaminated': return EXIT.stopped;                         // 관문 어김 — 판 하나짜리 measure 에서는 멈춤(교대 비교는 같은 자리를 다시 잰다)
    default: return EXIT.stopped;
  }
}

module.exports = { exitOf, measureOne, newRunRoot, nextRunDir, writeBundle, readBundle, bundleHash, pcValues, settingsDiff };
