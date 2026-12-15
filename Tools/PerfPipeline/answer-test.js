'use strict';
// 성능 공정 정답 시험 — 프로세스를 띄우는 무거운 시험(표적 빌드 · 판). 몸통의 순수한 부분은 selftest.js
//   쓰는 법: node Tools/PerfPipeline/answer-test.js [--only <묶음 이름 일부>]    1분 안팎 · 결과물은 build-vs/perf-runs/answer-test/<시각>/
//   끝줄 = 「== perf_answer_test n/n」 · 안 맞는 칸이 있으면 종료 1
//   묶음: 측정기(조각 4) · 대본 연결부(조각 19) · 관문(조각 5) — 교대 비교(조각 7) · 정답 심은 시험 T1~T18(조각 9~) 등은 조각마다 더한다
//   PC 잠금은 TEMP · TMP 를 임시 폴더로 바꿔 진짜 잠금 파일을 안 건드린다(잠금 자리가 os.tmpdir())
const fs = require('fs');
const path = require('path');
const { spawn, spawnSync } = require('child_process');
const { runsDir, EXIT, botCommon } = require('./lib/paths');
const { newRunRoot } = require('./lib/measure');

const args = process.argv.slice(2);
const ONLY = args.includes('--only') ? args[args.indexOf('--only') + 1] : null;
const TOOL = __dirname;
const PERF = path.join(TOOL, 'perf.js');
const OUT = newRunRoot(path.join(runsDir(), 'answer-test'));
const LOCKTMP = path.join(OUT, 'tmp');
fs.mkdirSync(LOCKTMP, { recursive: true });
const ENV = Object.assign({}, process.env, { TEMP: LOCKTMP, TMP: LOCKTMP });

let total = 0, bad = 0;
const check = (ok, text, note) => { total++; if (!ok) bad++; console.log((ok ? '[ok]   ' : '[FAIL] ') + text + (note ? ` (${note})` : '')); };
const perf = (argv, env = {}) => spawnSync(process.execPath, [PERF, ...argv], { encoding: 'utf8', env: Object.assign({}, ENV, env), windowsHide: true, timeout: 600000 });
const lastLine = s => (s || '').trim().split(/\r?\n/).pop() || '';
const readJson = f => { try { return JSON.parse(fs.readFileSync(f, 'utf8')); } catch { return null; } };
const sleep = ms => new Promise(r => setTimeout(r, ms));
const SECTIONS = [];
const section = (name, fn) => SECTIONS.push({ name, fn });

// ── 측정기(조각 4) — perf.js measure 한 판 · 보고를 지우면 「못 읽음」 · 실행 파일을 치우면 띄우기 전에 멈춤 · 묶음이 바뀌면 멈춤 · 잠금 · 같은 이름 프로세스
section('측정기', async () => {
  const MEASURE = ['measure', '--adapter', 'target', '--scene', 'dense'];
  // 1. 묶음 없이 — 연결부가 작업 폴더에서 짓고 한 판
  const ra = path.join(OUT, 'a');
  const a = perf([...MEASURE, '--run-root', ra]);
  const runA = path.join(ra, 'runs', 'dense-1');
  check(a.status === EXIT.ok, 'measure 한 판 → 종료 0', `끝 코드 ${a.status} · ${lastLine(a.stderr) || lastLine(a.stdout)}`);
  check(lastLine(a.stdout) === `결과 파일: ${path.join(runA, 'report.json')}`, '화면 끝줄 「결과 파일: <판 폴더>/report.json」', lastLine(a.stdout));
  const env = readJson(path.join(runA, 'env.json')) || {};
  const rep = readJson(path.join(runA, 'report.json')) || {};
  const raw = readJson(path.join(runA, 'out', 'report.json')) || {};
  const b = env.bundle || {};
  check(env.outcome === 'ok' && !Number.isNaN(Date.parse(env.at)), 'env.json — 판 결과 ok · 시각', `${env.outcome} · ${env.at}`);
  check(/^[0-9a-f]{64}$/.test(b.hash || '') && Object.keys(b.files || {}).some(n => /perf_target/.test(n)) && /^[0-9a-f]{12}$/.test(b.source || ''), 'env.json — 실행 묶음 지문(sha256) · 파일별 지문 · 작업 폴더 지문', `${b.hash} · ${b.source}`);
  check(Array.isArray(env.command) && env.command[0].startsWith(b.dir) && env.launched && env.launched.matches_bundle === true, 'env.json — 명령줄의 실행 파일이 넘긴 묶음 안 · sha256 이 기록과 같음', env.command && env.command[0]);
  check(env.source_before && env.source_before.ok === true && /^[0-9a-f]{12}$/.test(env.source_before.hash), 'env.json — 소스 지문(성능 지문)', JSON.stringify(env.source_before));
  check(env.pc && Number.isFinite(env.pc.cpu_busy_pct_1s) && Number.isFinite(env.pc.uptime_hours) && env.pc.logical_cores > 0, 'env.json — PC 값(유휴 CPU · 가동 시간 · 코어)', JSON.stringify(env.pc));
  const req = env.requested || {}, app = env.applied || {};
  check(Object.keys(req).length >= 3 && Object.keys(req).every(k => String(app[k]) === String(req[k])), 'env.json — 넘긴 설정 열쇠마다 적용된 설정과 같음', JSON.stringify(req));
  check(rep.primary && rep.primary.name === 'work_units' && rep.primary.value === raw.work_units && raw.work_units > 0, 'report.json — 판정 지표 = 표적이 센 work_units 그대로', `${rep.primary && rep.primary.value} / ${raw.work_units}`);
  check(rep.secondary && rep.secondary.value === raw.busy_ms && rep.passed && rep.passed.ticks === 150 && rep.passed.lines_written > 0, 'report.json — 보조 지표 busy_ms · 지나간 양(틱 · 쓴 줄)', JSON.stringify(rep.passed));
  check(['throughput', 'ticks', 'loss', 'latency'].every(k => rep.required && rep.required[k] && rep.required[k].ok === true && 'limit' in rep.required[k]), 'report.json — 필수 조건 넷 값과 한계 · 통과', JSON.stringify(rep.required));
  const bundleDir = b.dir;
  if (!bundleDir || !fs.existsSync(bundleDir)) { check(false, '실행 묶음 폴더가 있어 뒤 칸을 돌림', bundleDir); return; }

  // 2. 같은 묶음으로 한 판(대조) · 보고를 지우면 「못 읽음」 종료 4
  const rb = path.join(OUT, 'b');
  const ok2 = perf([...MEASURE, '--bundle', bundleDir, '--run-root', rb]);
  check(ok2.status === EXIT.ok && (readJson(path.join(rb, 'runs', 'dense-1', 'report.json')) || {}).primary.value === raw.work_units, '대조 — 같은 묶음(--bundle)으로 다시 재면 종료 0 · 같은 work_units', `끝 코드 ${ok2.status}`);
  const rc = path.join(OUT, 'c');
  const drop = perf([...MEASURE, '--bundle', bundleDir, '--run-root', rc], { NODE_OPTIONS: `-r ${JSON.stringify(path.join(TOOL, 'test', 'drop-report-preload.js'))}` });
  const runC = path.join(rc, 'runs', 'dense-1');
  const envC = readJson(path.join(runC, 'env.json')) || {};
  check(drop.status === EXIT.unreadable && envC.outcome === 'unreadable' && /보고/.test(envC.why || ''), '보고 파일을 지우면 「못 읽음」 종료 4', `끝 코드 ${drop.status} · ${envC.outcome} · ${envC.why}`);
  check(!fs.existsSync(path.join(runC, 'report.json')) && lastLine(drop.stdout) === `결과 파일: ${path.join(runC, 'env.json')}`, '못 읽은 판은 report.json 을 안 쓰고 끝줄이 env.json', lastLine(drop.stdout));

  // 3. 실행 파일을 치운 묶음 — ready 가 이름을 내고 띄우기 전에 멈춤(종료 2 · out/ 없음)
  const nobin = path.join(OUT, 'nobin');
  fs.cpSync(bundleDir, nobin, { recursive: true });
  const exeName = Object.keys(b.files).find(n => /perf_target(\.exe)?$/.test(n));
  fs.unlinkSync(path.join(nobin, exeName));
  const rd = path.join(OUT, 'd');
  const miss = perf([...MEASURE, '--bundle', nobin, '--run-root', rd]);
  const runD = path.join(rd, 'runs', 'dense-1');
  check(miss.status === EXIT.cannotStart && miss.stdout.includes(exeName) && (readJson(path.join(runD, 'env.json')) || {}).outcome === 'notReady', `실행 파일을 치우면 ready 가 ${exeName} 을 내고 종료 2`, `끝 코드 ${miss.status} · ${lastLine(miss.stdout)}`);
  check(fs.existsSync(runD) && !fs.existsSync(path.join(runD, 'out')), '띄우기 전에 멈춤 — 판 폴더에 out/ 이 없음');

  // 4. 묶음의 실행 파일이 기록과 다름 — 띄우지 않고 멈춤(종료 5)
  const bent = path.join(OUT, 'bent');
  fs.cpSync(bundleDir, bent, { recursive: true });
  fs.appendFileSync(path.join(bent, exeName), Buffer.from([0]));
  const re = path.join(OUT, 'e');
  const wrong = perf([...MEASURE, '--bundle', bent, '--run-root', re]);
  const runE = path.join(re, 'runs', 'dense-1');
  check(wrong.status === EXIT.stopped && (readJson(path.join(runE, 'env.json')) || {}).outcome === 'wrongBundle' && !fs.existsSync(path.join(runE, 'out')), '묶음 실행 파일이 기록과 다르면 띄우지 않고 종료 5(wrongBundle)', `끝 코드 ${wrong.status}`);

  // 5. PC 잠금을 남이 쥠 — 종료 6 · 판 폴더를 안 만듦
  const holder = spawn(process.execPath, [path.join(TOOL, 'test', 'lock-child.js'), '20000'], { env: ENV, stdio: 'ignore', windowsHide: true });
  const lockFile = path.join(LOCKTMP, path.basename(require(botCommon()).LOCK));   // 잠금 파일 이름은 봇 테스트 쪽 것을 그대로
  for (let i = 0; i < 100 && !fs.existsSync(lockFile); i++) await sleep(50);
  const rf = path.join(OUT, 'f');
  const locked = perf([...MEASURE, '--bundle', bundleDir, '--run-root', rf]);
  holder.kill();
  await new Promise(r => (holder.exitCode !== null ? r() : holder.on('exit', r)));
  check(locked.status === EXIT.locked && /잠금/.test(locked.stderr) && !fs.existsSync(path.join(rf, 'runs')), '남이 PC 잠금을 쥐면 종료 6 · 판을 안 띄움', `끝 코드 ${locked.status} · ${lastLine(locked.stderr)}`);
  try { fs.unlinkSync(lockFile); } catch { /* 죽은 주인의 잠금 — 없으면 그만 */ }

  // 6. 같은 이름 프로세스가 떠 있음 — 죽이지 않고 띄우기 전에 멈춤(종료 2)
  fs.mkdirSync(path.join(OUT, 'other'), { recursive: true });   // 표적은 출력 폴더를 만들지 않는다(없으면 끝 코드 3)
  const other = spawn(path.join(bundleDir, exeName), ['--scene', 'dense', '--ticks', '100000', '--tick-ms', '20', '--out-dir', path.join(OUT, 'other')], { stdio: 'ignore', windowsHide: true });
  await sleep(500);
  const rg = path.join(OUT, 'g');
  const busy = perf([...MEASURE, '--bundle', bundleDir, '--run-root', rg]);
  const stillAlive = other.exitCode === null && other.signalCode === null;
  other.kill();
  await new Promise(r => (other.exitCode !== null || other.signalCode !== null ? r() : other.on('exit', r)));
  const envG = readJson(path.join(rg, 'runs', 'dense-1', 'env.json')) || {};
  check(busy.status === EXIT.cannotStart && envG.outcome === 'cannotLaunch' && String(envG.why).includes(String(other.pid)), '같은 이름 프로세스가 떠 있으면 띄우기 전에 종료 2(cannotLaunch) · 그 pid 를 냄', `끝 코드 ${busy.status} · ${envG.why}`);
  check(stillAlive, '먼저 떠 있던 같은 이름 프로세스를 죽이지 않음');
});

// ── 대본 연결부(조각 19) — 약속 검사 통과 · 대본의 값이 report.json 에 그대로 · 죽음 · 시간 초과(진짜 자식이 죽고 멈춤) · 설정 다름 · 필수 조건 어김 · 못 읽음
const SCRIPTED = path.join(TOOL, 'test', 'scripted-adapter.js');
const SCRIPTS = path.join(TOOL, 'test', 'scripts');
const alive = pid => { try { process.kill(pid, 0); return true; } catch (e) { return e.code === 'EPERM'; } };
const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);
section('대본 연결부', async () => {
  const ad = perf(['adapter', '--adapter', SCRIPTED]);
  check(ad.status === EXIT.ok && /약속 검사 통과: scripted/.test(ad.stdout), '대본 연결부 약속 검사 통과(이름 scripted)', `끝 코드 ${ad.status} · ${lastLine(ad.stdout + ad.stderr)}`);
  const one = (name, script, scene, extra = []) => {
    const rr = path.join(OUT, 'scripted-' + name);
    const r = perf(['measure', '--adapter', SCRIPTED, '--script', script, '--scene', scene, '--run-root', rr, ...extra]);
    const run = path.join(rr, 'runs', `${scene}-1`);
    return { r, run, env: readJson(path.join(run, 'env.json')) || {}, rep: readJson(path.join(run, 'report.json')) };
  };
  const want = readJson(path.join(SCRIPTS, 'basic.json')).defaults;
  const a = one('basic-a', path.join(SCRIPTS, 'basic.json'), 'a');
  const ra = a.rep || {};
  check(a.r.status === EXIT.ok && a.env.outcome === 'ok', 'measure 한 판(대본 basic · 장면 a) → 종료 0', `끝 코드 ${a.r.status} · ${lastLine(a.r.stderr) || lastLine(a.r.stdout)}`);
  check(ra.primary && ra.primary.name === 'cost' && ra.primary.value === want.primary && ra.secondary.value === want.secondary, 'report.json 판정 · 보조 지표 = 대본 값 그대로', `${ra.primary && ra.primary.value} · ${ra.secondary && ra.secondary.value}`);
  check(same(ra.control, want.control) && same(ra.required, want.required) && same(ra.passed, want.passed), 'report.json 통제 · 필수 조건 넷 · 지나간 양 = 대본 값 그대로', JSON.stringify(ra.passed));
  check(a.env.per_run && a.env.per_run.seq === 1 && String((a.env.applied || {}).seq) === '1' && a.env.launched && a.env.launched.matches_bundle === true, '판 인자(seq)가 연결부로 넘어가 적용 값에 돌아옴 · 띄운 스크립트가 묶음 지문과 같음', JSON.stringify(a.env.applied));
  const b = one('basic-b', path.join(SCRIPTS, 'basic.json'), 'b');
  check(b.r.status === EXIT.ok && b.rep && b.rep.primary.value === 2000 && b.rep.secondary.value === 900, '장면 b 는 대본의 장면 값(2000 · 900)', `${b.rep && b.rep.primary.value}`);

  const d = one('die', path.join(SCRIPTS, 'die.json'), 'a');
  check(d.r.status === EXIT.stopped && d.env.outcome === 'died' && d.env.exit && d.env.exit.code === 3 && !d.rep, '죽는 대본 → 판 결과 「죽음」(끝 코드 3) · 종료 5 · report.json 없음', `끝 코드 ${d.r.status} · ${d.env.outcome} · ${d.env.why}`);
  check(Number.isInteger(d.env.pid) && !alive(d.env.pid), '죽은 자식 프로세스가 실제로 없음', `pid ${d.env.pid}`);
  const t0 = Date.now();
  const h = one('hang', path.join(SCRIPTS, 'hang.json'), 'a', ['--timeout-sec', '2']);
  const took = Date.now() - t0;
  check(h.r.status === EXIT.stopped && h.env.outcome === 'timeout' && h.env.exit && h.env.exit.timeout_ms === 2000 && h.env.exit.wall_ms >= 2000, '멈추는 대본 → 2초 뒤 판 결과 「시간 초과」 · 종료 5', `끝 코드 ${h.r.status} · ${h.env.outcome} · 판 ${h.env.exit && h.env.exit.wall_ms}ms`);
  check(Number.isInteger(h.env.pid) && !alive(h.env.pid) && took < 30000, '멈춘 자식을 측정기가 끔(프로세스 없음 · 기본 한도 31초를 기다리지 않음)', `pid ${h.env.pid} · ${took}ms`);
  const m = one('mismatch', path.join(SCRIPTS, 'mismatch.json'), 'a');
  check(m.r.status === EXIT.stopped && m.env.outcome === 'settingsMismatch' && /seq: 넘김 1 · 적용 999/.test(m.env.why || ''), '적용 설정이 다른 대본 → 「넘긴 설정과 다름」 종료 5', `${m.env.outcome} · ${m.env.why}`);
  const q = one('required', path.join(SCRIPTS, 'required.json'), 'a');
  check(q.r.status === EXIT.stopped && q.env.outcome === 'requiredFail' && /throughput/.test(q.env.why || '') && !/ticks \{/.test(q.env.why || ''), '처리량만 낮은 대본 → 「필수 조건 어김」(처리량만 짚음) 종료 5', `${q.env.outcome} · ${q.env.why}`);
  const n = one('noreport', path.join(SCRIPTS, 'noreport.json'), 'a');
  check(n.r.status === EXIT.unreadable && n.env.outcome === 'unreadable' && !n.rep, '보고 없이 0 으로 끝나는 대본 → 「못 읽음」 종료 4', `${n.env.outcome} · ${n.env.why}`);
  const zf = path.join(OUT, 'zero-passed.json');
  fs.writeFileSync(zf, JSON.stringify({ defaults: Object.assign({}, want, { passed: { steps: 0, sent: 40 } }) }));
  const z = one('zero', zf, 'a');
  check(z.r.status === EXIT.unreadable && z.env.outcome === 'unreadable' && /지나간 양/.test(z.env.why || ''), '지나간 양이 0 인 대본 → 「못 읽음」 종료 4(0 으로 읽지 않음)', `${z.env.outcome} · ${z.env.why}`);
});

// ── 관문(조각 5) — 측정기가 판 앞뒤에 관문을 부른다. 판 앞 어김은 띄우지 않고 · 판 뒤 어김은 정상 판을 「오염」으로 · 죽은 판은 결과를 두고 어김을 같이
section('관문', async () => {
  const fake = (name, obj) => { const f = path.join(OUT, `fake-pc-${name}.json`); fs.writeFileSync(f, JSON.stringify(obj)); return f; };
  const one = (name, script, extra) => {
    const rr = path.join(OUT, 'gate-' + name);
    const r = perf(['measure', '--adapter', SCRIPTED, '--script', path.join(SCRIPTS, script), '--scene', 'a', '--run-root', rr, ...extra]);
    const run = path.join(rr, 'runs', 'a-1');
    return { r, env: readJson(path.join(run, 'env.json')) || {}, hasRep: fs.existsSync(path.join(run, 'report.json')) };
  };
  const checks = e => [...((e.gate || {}).before || { fails: [] }).fails, ...(((e.gate || {}).after) || { fails: [] }).fails].map(f => f.check).join(',');
  const good = one('good', 'basic.json', ['--gate', 'enforce', '--fake-pc', fake('good', {})]);
  check(good.r.status === EXIT.ok && good.env.outcome === 'ok' && checks(good.env) === '' && /^fake:/.test(good.env.gate.reader), '대조 — enforce · 가짜 값 모두 좋음 → 정상 판 종료 0', `${good.r.status} · ${good.env.outcome} · ${checks(good.env)}`);
  const idle = one('idle', 'basic.json', ['--gate', 'enforce', '--fake-pc', fake('idle', { default: { idle: 5 } })]);
  check(idle.r.status === EXIT.stopped && idle.env.outcome === 'contaminated' && idle.env.pid === undefined && !idle.hasRep && checks(idle.env) === 'idle',
    'enforce · 판 앞 유휴 CPU 어김 → 띄우지 않고 「오염」 종료 5(pid 없음 · 보고 없음)', `${idle.r.status} · ${idle.env.outcome} · pid ${idle.env.pid} · ${checks(idle.env)}`);
  const srcF = fake('source', { default: { source: 'changed' } });
  const src = one('source', 'basic.json', ['--gate', 'enforce', '--fake-pc', srcF]);
  check(src.r.status === EXIT.stopped && src.env.outcome === 'contaminated' && Number.isInteger(src.env.pid) && src.hasRep && src.env.contam.map(f => f.check).join() === 'source',
    'enforce · 판 도중 소스 지문 바뀜 → 판은 돌았지만 「오염」 종료 5(contam = source)', `${src.r.status} · ${src.env.outcome} · ${JSON.stringify(src.env.contam)}`);
  const rec = one('record', 'basic.json', ['--gate', 'record', '--fake-pc', srcF]);
  check(rec.r.status === EXIT.ok && rec.env.outcome === 'ok' && rec.env.gate.would_fail.join() === 'source' && /버리지 않고 적기만 함: source/.test(rec.r.stdout),
    'record · 같은 가짜 값 → 정상 판 종료 0 · 어긴 것(source)만 적힘', `${rec.r.status} · ${rec.env.outcome} · ${rec.env.gate && rec.env.gate.would_fail}`);
  const die = one('die', 'die.json', ['--gate', 'enforce', '--fake-pc', srcF]);
  check(die.env.outcome === 'died' && die.env.contam.map(f => f.check).join() === 'source' && /관문 어김\(판 결과와 같이\)/.test(die.r.stdout),
    '죽은 판 + 판 도중 소스 바뀜 → 결과는 「죽음」 그대로 · 관문 어김을 같이 냄(누구 탓인지는 교대 비교가 가름)', `${die.env.outcome} · ${JSON.stringify(die.env.contam)}`);
  const cool = one('cool', 'basic.json', ['--gate', 'enforce', '--fake-pc', fake('cool', { default: { cooldown: 3 } })]);
  check(cool.env.outcome === 'contaminated' && checks(cool.env) === 'cooldown' && cool.env.gate.after.values.cooldown.length === 14,
    'enforce 는 잔열 기다림까지 켬 — 안 식으면 14번 읽고 「오염」', `${cool.env.outcome} · ${checks(cool.env)}`);
  const real = one('real', 'basic.json', []);
  const rb = ((real.env.gate || {}).before || {}).values || {};
  check(real.r.status === EXIT.ok && real.env.gate.reader === 'real' && real.env.gate.mode === 'record' && rb.idle.length === 3 && typeof rb.power_plan === 'string' && rb.lock_held === true,
    '연결부 기본(record) · 진짜 PC 값 — 값이 env.json 에 적히고 판은 안 버림 · 잠금은 공정이 쥠', JSON.stringify({ idle: rb.idle, power: rb.power_plan, update: rb.update_service, lock: rb.lock_held, wf: real.env.gate.would_fail }));
  const bad = perf(['measure', '--adapter', SCRIPTED, '--script', path.join(SCRIPTS, 'basic.json'), '--scene', 'a', '--run-root', path.join(OUT, 'gate-bad'), '--gate', 'loose']);
  check(bad.status === EXIT.cannotStart && /--gate 는 enforce · record/.test(bad.stderr), '모르는 --gate 값 → 시작 안 함 종료 2', `${bad.status} · ${lastLine(bad.stderr)}`);
});

(async () => {
  console.log(`결과물: ${OUT}`);
  for (const s of SECTIONS) {
    if (ONLY && !s.name.includes(ONLY)) continue;
    console.log(`── ${s.name}`);
    try { await s.fn(); } catch (e) { check(false, `${s.name} 묶음이 도중에 죽음`, e.stack.split('\n').slice(0, 3).join(' | ')); }
  }
  console.log(`== perf_answer_test ${total - bad}/${total}`);
  process.exitCode = bad ? 1 : 0;
})();
