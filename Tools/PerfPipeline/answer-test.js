'use strict';
// 성능 공정 정답 시험 — 프로세스를 띄우는 무거운 시험(표적 빌드 · 판). 몸통의 순수한 부분은 selftest.js
//   쓰는 법: node Tools/PerfPipeline/answer-test.js [--only <묶음 이름 일부>]    1분 안팎 · 결과물은 build-vs/perf-runs/answer-test/<시각>/
//   끝줄 = 「== perf_answer_test n/n」 · 안 맞는 칸이 있으면 종료 1
//   묶음: 측정기(조각 4) · 지연(묶음 2 수리) · 대본 연결부(조각 19) · 관문(조각 5) · 교대 비교 · T15(조각 7) · 결과 같음(조각 8) · 원인 찾기 T1(조각 9) — 정답 심은 시험 T2~T18(조각 10~) 등은 조각마다 더한다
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

// ── 지연(묶음 2 수리) — 필수 조건 「지연」은 한 틱의 work_units 최댓값(결정적) ≤ 평균 틱 × target.maxTickRatio. 벽시계 max_tick_ms 는 기록만
//   한 틱에 일을 몰아 넣은 고침은 「지연」 하나만 어겨 멈춤(종료 5) · 고르게 느린 고침(매 틱 시야 두 번)은 안 걸림(판정기의 느려짐 몫)
//   고침 두 벌은 시험 안에서 만든다 — fixes/ 는 공정의 정답지라 시험 전용 고침을 섞지 않는다
section('지연', async () => {
  const { applyFix } = require('./test/apply-fix');
  const RR = path.join(OUT, 'latency');
  const VIEW = 'core::phaseBegin(core::kView);   computeViews(st);          core::phaseEnd();';
  const FIX = {
    spike: 'core::phaseBegin(core::kView);   computeViews(st); if (t == 5) for (int k = 0; k < 9; ++k) computeViews(st); core::phaseEnd();',
    even: 'core::phaseBegin(core::kView);   computeViews(st); computeViews(st); core::phaseEnd();',
  };
  const b0 = perf(['build', '--adapter', 'target', '--run-root', RR]);
  const base = resultOf(b0) && path.dirname(resultOf(b0));
  const B = { base };
  for (const [id, replace] of Object.entries(FIX)) {
    const w = path.join(RR, 'work-' + id), fixFile = path.join(RR, `${id}.json`);
    fs.cpSync(path.join(RR, 'work'), w, { recursive: true });
    fs.writeFileSync(fixFile, JSON.stringify({ id, edits: [{ file: 'game/tick.cpp', find: VIEW, replace }] }));
    const fx = applyFix(fixFile, w);
    const b = fx.ok ? perf(['build', '--adapter', 'target', '--run-root', RR, '--work', w]) : null;
    B[id] = b && b.status === EXIT.ok ? path.dirname(resultOf(b)) : null;
  }
  check(Object.values(B).every(Boolean), '느린 빌드 + 한 틱 몰림 · 고르게 느림 고침 빌드 셋', Object.keys(B).filter(k => !B[k]).join(',') || '셋');
  const run = id => {
    const r = perf(['measure', '--adapter', 'target', '--scene', 'dense', '--bundle', B[id], '--run-root', path.join(RR, 'm-' + id), '--set', 'ticks=40']);
    const dir = path.join(RR, 'm-' + id, 'runs', 'dense-1');
    return { r, env: readJson(path.join(dir, 'env.json')) || {}, rep: readJson(path.join(dir, 'report.json')) || {} };
  };
  const m0 = run('base'), lat0 = (m0.rep.required || {}).latency || {};
  check(m0.r.status === EXIT.ok && lat0.ok === true && lat0.unit === 'work_units' && lat0.value > 0 && lat0.value <= lat0.limit && lat0.value / lat0.mean_tick_units < 1.05,
    '정상 판 — 지연 통과 · 값은 한 틱 work_units 최댓값(평균의 1.05배 안)', `${m0.r.status} · ${JSON.stringify(lat0)}`);
  check(Number.isFinite(lat0.wall_max_tick_ms) && lat0.wall_max_tick_ms > 0, '벽시계 max_tick_ms 는 기록으로 남음(wall_max_tick_ms)', String(lat0.wall_max_tick_ms));
  const ms = run('spike'), req = ms.rep.required || {};
  check(ms.r.status === EXIT.stopped && ms.env.outcome === 'requiredFail' && req.latency && req.latency.ok === false && ['throughput', 'ticks', 'loss'].every(k => req[k] && req[k].ok === true) && /latency/.test(ms.env.why || '') && !/throughput|ticks |loss/.test(ms.env.why || ''),
    '한 틱 몰림(t==5 에 시야 9번 더) → 「지연」 하나만 어겨 requiredFail 종료 5', `${ms.r.status} · ${ms.env.outcome} · ${req.latency && `${req.latency.value} > ${req.latency.limit}`}`);
  const me = run('even'), late = (me.rep.required || {}).latency || {};
  const slower = ((me.rep.primary || {}).value || 0) / ((m0.rep.primary || {}).value || 1);
  check(me.r.status === EXIT.ok && late.ok === true && slower > 1.4,
    '대조 — 고르게 느린 고침(매 틱 시야 두 번)은 일의 양이 늘어도 지연 통과 · 종료 0', `${me.r.status} · work_units ${slower.toFixed(2)}배 · ${late.value} ≤ ${late.limit}`);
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

// ── 교대 비교(조각 7) — 표적. 느린 빌드 · F1 을 손으로 넣은 빌드 · noise 20쌍 · compare 빨라짐 · 띄운 순서 · T14(순서 효과) · 흐름이 없는 표본 + 흐름 → 오염 2연속
const resultOf = r => { const m = /결과 파일: (.+)$/.exec(lastLine(r.stdout)); return m ? m[1].trim() : null; };
const ORDER_ROLES = ['old', 'new', 'new', 'old', 'new', 'old', 'old', 'new'];
section('교대 비교', async () => {
  const { applyFix } = require('./test/apply-fix');
  const RR = path.join(OUT, 'cmp');
  const good = path.join(OUT, 'fake-pc-cmp-good.json');
  fs.writeFileSync(good, '{}');
  const b1 = perf(['build', '--adapter', 'target', '--run-root', RR]);
  const slowF = resultOf(b1), slow = slowF && path.dirname(slowF);
  fs.cpSync(path.join(RR, 'work'), path.join(RR, 'work-F1'), { recursive: true });
  const fx = applyFix(path.join(TOOL, 'native', 'target', 'fixes', 'F1.json'), path.join(RR, 'work-F1'));
  const b2 = perf(['build', '--adapter', 'target', '--run-root', RR, '--work', path.join(RR, 'work-F1')]);
  const f1F = resultOf(b2), f1 = f1F && path.dirname(f1F);
  const sb = readJson(slowF) || {}, fb = readJson(f1F) || {};
  check(b1.status === EXIT.ok && b2.status === EXIT.ok && fx.ok && sb.source && fb.source && sb.source !== fb.source, 'perf.js build — 느린 빌드와 F1 을 손으로 넣은 빌드가 서로 다른 소스 지문의 묶음', `${b1.status} · ${b2.status} · ${fx.ok ? fx.files : fx.why} · ${String(sb.source).slice(0, 12)} / ${String(fb.source).slice(0, 12)}`);

  // noise 20쌍 — 판마다 1% 흔들림(--jitter-pct · 판마다 씨앗이 다름). 문턱 · 추정 거짓 채택률 · 상한이 찍혀야 함
  const NF = path.join(RR, 'noise.json');
  const SET = 'ticks=40,jitter_pct=1';
  const n = perf(['noise', '--adapter', 'target', '--scene', 'dense', '--bundle', slow, '--run-root', RR, '--noise', NF, '--set', SET, '--fake-pc', good]);
  const nj = readJson(NF) || {};
  const key = 'target|dense|work_units|3', ne = nj[key] || {};
  const nb = ne.batches || [];
  const allPairs = nb.flatMap(b => b.pairs);
  check(n.status === EXIT.ok && nb.length === 5 && allPairs.length === 20 && allPairs.every(p => p.front.p > 0 && p.back.p > 0 && Number.isFinite(p.front.s)), 'noise 20쌍 → noise.json 에 쌍마다 앞 · 뒤 값(판정 · 보조 지표) 20쌍 · 묶음 다섯', `${n.status} · 묶음 ${nb.length} · 쌍 ${allPairs.length} · ${lastLine(n.stderr)}`);
  const distinct = new Set(allPairs.flatMap(p => [p.front.p, p.back.p])).size;
  check(distinct >= 35, '흔들림이 실제로 들어감 — 판 40개의 판정 값이 거의 다 다름(판마다 다른 씨앗)', `서로 다른 값 ${distinct}/40`);
  const th = ne.thresholds || {};
  check(th.T && th.T.value >= 1 && Number.isFinite(th.T.rate) && Number.isFinite(th.T.ref) && Number.isFinite(th.T.upper) && th.S && th.S2 && /채택 문턱 T .*모의 .*대조 .*상한/.test(n.stdout),
    'noise — 계산된 채택 문턱 · 추정 거짓 채택률(모의) · 대조값 · 상한이 기록과 화면에 찍힘(S · S2 도)', `T ${th.T && th.T.value}% · 모의 ${th.T && (th.T.rate * 100).toFixed(2)}% · 상한 ${th.T && (th.T.upper * 100).toFixed(2)}% · S ${th.S && th.S.value} · S2 ${th.S2 && th.S2.value}`);

  // 느린 빌드 대 F1 — 진짜 PC 값(record) · 빨라짐 · 띄운 순서
  const c = perf(['compare', '--adapter', 'target', '--scene', 'dense', '--old', slow, '--new', f1, '--run-root', RR, '--noise', NF, '--set', SET]);
  const cj = readJson(resultOf(c) || '') || {}, fx1 = cj.fixed || {};
  const lo = fx1.launched_order || [];
  check(c.status === EXIT.ok && cj.final && cj.final.kind === 'faster', '느린 빌드 대 F1 compare → 빨라짐(종료 0)', `${c.status} · ${cj.final && cj.final.label} · 쌍 차 ${fx1.verdict && (fx1.verdict.gains || []).map(g => g.toFixed(1)).join(' · ')}`);
  check(JSON.stringify(lo) === JSON.stringify(ORDER_ROLES) && JSON.stringify(fx1.order) === JSON.stringify(['옛새', '새옛', '새옛', '옛새']), '판 기록의 띄운 순서가 옛새 · 새옛 · 새옛 · 옛새(옛 새 새 옛 새 옛 옛 새)', lo.join(' '));
  const L = ((fx1.batches || [])[0] || {}).launches || [];
  check(L.length === 8 && L.every(l => l.outcome === 'ok') && fx1.thresholds && fx1.thresholds.T.value === th.T.value && fx1.verdict.secondary_gains && fx1.verdict.secondary_gains.every(g => g > 0),
    'compare 기록 — 판 8개 · 문턱(noise 와 같은 값) · 보조 지표(busy_ms)도 새 것이 나음', `판 ${L.length} · T ${fx1.thresholds && fx1.thresholds.T.value} · 보조 ${fx1.verdict && (fx1.verdict.secondary_gains || []).map(g => g.toFixed(0)).join(' · ')}`);

  // T14 — 같은 묶음을 옛 · 새 양쪽에, 흐름 2%/판(= 문턱 1% 의 2배). 흔들림 표본도 같은 흐름에서 모은다(4.5 기준판 이탈이 표본의 폭으로 재므로)
  const R14 = path.join(OUT, 'cmp-t14'), NF14 = path.join(R14, 'noise.json'), SET14 = 'drift_pct=2,ticks=40';
  const n14 = perf(['noise', '--adapter', 'target', '--scene', 'dense', '--bundle', slow, '--run-root', R14, '--noise', NF14, '--set', SET14, '--fake-pc', good]);
  const t14th = ((readJson(NF14) || {})[key] || {}).thresholds || {};
  const t14 = perf(['compare', '--adapter', 'target', '--scene', 'dense', '--old', slow, '--new', slow, '--run-root', R14, '--noise', NF14, '--set', SET14, '--fake-pc', good]);
  const tj = readJson(resultOf(t14) || '') || {}, tf = tj.fixed || {};
  const tl = (((tf.batches || []).slice(-1)[0]) || {}).launches || [];
  const vals = tl.map(l => l.p);
  const rising = vals.every((v, i) => i === 0 || v > vals[i - 1]);
  check(n14.status === EXIT.ok && t14th.T && t14th.T.value === 1 && rising && tl.length === 8, 'T14 준비 — 흐름 표본의 문턱이 하한 1%(흐름 2% = 문턱의 2배) · 흐름이 실제로 들어감(판 순번대로 값이 오름)', `T ${t14th.T && t14th.T.value} · 값 ${vals.join(' · ')}`);
  check(t14.status === EXIT.ok && tj.final && tj.final.kind === 'noDiff' && JSON.stringify(tf.launched_order) === JSON.stringify(ORDER_ROLES), 'T14 — 같은 묶음 + 흐름 → 차이 없음 · 띄운 순서 옛새 · 새옛 · 새옛 · 옛새', `${t14.status} · ${tj.final && tj.final.label} · ${(tf.launched_order || []).join(' ')} · 쌍 차 ${tf.verdict && (tf.verdict.gains || []).map(g => g.toFixed(2)).join(' · ')}`);

  // 흐름이 없는 표본(위 noise — 1% 흔들림만)에 흐름 2%/판을 넣으면 옛 폭이 표본 최대 폭을 넘어 → 한 번 다시 → 또 넘어 「오염 2연속」 멈춤
  const RD = path.join(OUT, 'cmp-drift'), NFD = path.join(RD, 'noise.json');
  fs.mkdirSync(RD, { recursive: true });
  fs.copyFileSync(NF, NFD);
  const d = perf(['compare', '--adapter', 'target', '--scene', 'dense', '--old', slow, '--new', slow, '--run-root', RD, '--noise', NFD, '--set', 'drift_pct=2,jitter_pct=1,ticks=40', '--fake-pc', good]);
  const dj = readJson(resultOf(d) || '') || {}, df = dj.fixed || {};
  check(d.status === EXIT.stopped && df.verdict && df.verdict.kind === 'contam2' && (df.batches || []).length === 2 && df.batches.every(b => /기준판 이탈\(묶음 안\)/.test(b.discarded || '')),
    '흐름 없는 표본 + 흐름 → 묶음 안 기준판 이탈 두 번 → 「오염 2연속」 종료 5', `${d.status} · ${df.verdict && df.verdict.label} · 묶음 ${(df.batches || []).length} · ${(df.batches || []).map(b => b.widths && b.widths.old && b.widths.old.toFixed(1)).join(' / ')}% > ${df.noise && df.noise.max_width && df.noise.max_width.toFixed(2)}%`);
});

// ── T15(조각 7) — 대본 연결부로. 수정 탓일 수 있는 실패는 오염으로 버리지 않는다(4.5)
section('T15', async () => {
  const R = path.join(OUT, 't15');
  const NF = path.join(R, 'noise.json');
  const fakeFile = (name, obj) => { const f = path.join(R, `fake-${name}.json`); fs.mkdirSync(R, { recursive: true }); fs.writeFileSync(f, JSON.stringify(obj)); return f; };
  const good = fakeFile('good', {});
  const n = perf(['noise', '--adapter', SCRIPTED, '--script', path.join(SCRIPTS, 't15-noise.json'), '--scene', 'a', '--run-root', path.join(R, 'noise'), '--noise', NF, '--gate', 'enforce', '--fake-pc', good]);
  check(n.status === EXIT.ok && /채택 문턱 T/.test(n.stdout), 'T15 준비 — 대본 연결부 noise 20쌍', `${n.status} · ${lastLine(n.stderr) || lastLine(n.stdout)}`);
  const B = {};
  for (const name of ['old', 'new-good', 'new-die', 'new-hang', 'old-die', 'new-noisy']) {
    const w = path.join(R, 'work-' + name);
    fs.mkdirSync(w, { recursive: true });
    fs.copyFileSync(path.join(SCRIPTS, `t15-${name}.json`), path.join(w, 'script.json'));
    const b = perf(['build', '--adapter', SCRIPTED, '--run-root', path.join(R, 'bundles'), '--work', w]);
    B[name] = resultOf(b) && path.dirname(resultOf(b));
  }
  check(Object.values(B).every(Boolean) && new Set(Object.values(B)).size === 6, 'T15 준비 — 대본 묶음 여섯(옛 · 새 좋음 · 새 죽음 · 새 멈춤 · 옛 죽음 · 새 흔들림)', Object.keys(B).filter(k => !B[k]).join(',') || '여섯');
  const cmp = (name, oldB, newB, extra = []) => {
    const r = perf(['compare', '--adapter', SCRIPTED, '--scene', 'a', '--old', oldB, '--new', newB, '--run-root', path.join(R, name), '--noise', NF, '--gate', 'enforce', ...extra]);
    const j = readJson(resultOf(r) || '') || {}, f = j.fixed || {};
    const L = (f.batches || []).flatMap(b => b.launches);
    return { r, j, f, L, kind: j.final && j.final.kind, label: j.final && j.final.label, why: j.final && j.final.why };
  };
  const a = cmp('new-die', B.old, B['new-die'], ['--fake-pc', good]);
  check(a.r.status === EXIT.ok && a.kind === 'newFailed' && a.L.length === 2 && a.L[1].outcome === 'died', '새 판이 죽음 → 「새 것이 못 버팀」 기각 · 다시 안 잼(판 2개에서 끝)', `${a.r.status} · ${a.label} · 판 ${a.L.length} · ${a.why}`);
  const b = cmp('new-hang', B.old, B['new-hang'], ['--fake-pc', good, '--timeout-sec', '2']);
  check(b.r.status === EXIT.ok && b.kind === 'newFailed' && b.L.length === 2 && b.L[1].outcome === 'timeout', '새 판이 시간 초과 → 「새 것이 못 버팀」 기각 · 다시 안 잼', `${b.r.status} · ${b.label} · 판 ${b.L.length} · ${b.why}`);
  const c = cmp('old-die', B['old-die'], B['new-good'], ['--fake-pc', good]);
  check(c.r.status === EXIT.stopped && c.kind === 'oldFailed' && c.L.length === 1, '옛 판이 죽음 → 「옛 것이 못 버팀」 멈춤 종료 5', `${c.r.status} · ${c.label} · 판 ${c.L.length}`);
  const d = cmp('new-noisy', B.old, B['new-noisy'], ['--fake-pc', good]);
  check(d.r.status === EXIT.ok && d.kind === 'newNoisy', '새 판끼리만 폭이 넘음 → 「새 것만 흔들림」 미결', `${d.r.status} · ${d.label} · ${d.why}`);
  const SRC = { after: { source: 'changed' } };
  const e = cmp('contam-new2', B.old, B['new-good'], ['--fake-pc', fakeFile('new2', { runs: { 'new:0:1': SRC, 'new:0:2': SRC } })]);
  const ec = ((e.f.batches || [])[0] || {}).contam || {};
  check(e.r.status === EXIT.ok && e.kind === 'cantBlame' && ec.old === 0 && ec.new === 2 && e.L.length === 12, '바깥 오염이 새 판에만 2번 → 「탓을 못 가름」 미결(쌍 하나를 두 번 다시 잼 · 판 12개)', `${e.r.status} · ${e.label} · 옛 ${ec.old} · 새 ${ec.new} · 판 ${e.L.length}`);
  const f = cmp('contam-die', B.old, B['new-die'], ['--fake-pc', fakeFile('die', { runs: { 'new:0:1': SRC } })]);
  check(f.r.status === EXIT.ok && f.kind === 'cantBlame' && f.L.length === 2 && f.L[1].outcome === 'died' && f.L[1].contam.join() === 'source', '바깥 오염과 새 판의 죽음이 같은 판 → 「탓을 못 가름」 미결', `${f.r.status} · ${f.label} · ${f.why}`);
  const g = cmp('contam-both', B.old, B['new-good'], ['--fake-pc', fakeFile('both', { runs: { 'old:1:1': SRC, 'new:2:1': SRC } })]);
  const gc = ((g.f.batches || [])[0] || {}).contam || {};
  check(g.r.status === EXIT.ok && g.kind === 'faster' && gc.old === 1 && gc.new === 1 && g.L.length === 12 && (g.f.batches[0].pairs || []).length === 4, '바깥 오염이 양쪽에 한 번씩 → 그 쌍만 다시 재서 정상 판정(빨라짐 · 판 12개)', `${g.r.status} · ${g.label} · 옛 ${gc.old} · 새 ${gc.new} · 판 ${g.L.length}`);
  // 기준판 이탈(묶음 사이) — 같은 옛 묶음의 앞선 중앙값과 차가 표본 최대 폭보다 크면 한 번 다시 재고, 또 넘으면 기준판을 갈고 「이탈 뒤」로 판정
  const between = (name, stored) => {
    const dir = path.join(R, name);
    fs.mkdirSync(dir, { recursive: true });
    fs.copyFileSync(NF, path.join(dir, 'noise.json'));
    const ob = readJson(path.join(B.old, 'bundle.json')) || {};
    fs.writeFileSync(path.join(dir, 'medians.json'), JSON.stringify({ [`scripted|a|cost|0.2|${ob.source}`]: { median: stored, at: 'test' } }));
    const r = perf(['compare', '--adapter', SCRIPTED, '--scene', 'a', '--old', B.old, '--new', B['new-good'], '--run-root', path.join(dir, 'run'), '--noise', path.join(dir, 'noise.json'), '--gate', 'enforce', '--fake-pc', good]);
    const j = readJson(resultOf(r) || '') || {}, f = j.fixed || {};
    const m = (readJson(path.join(dir, 'medians.json')) || {})[`scripted|a|cost|0.2|${ob.source}`] || {};
    return { r, j, f, m, n: (f.batches || []).length };
  };
  const bt = between('between-drift', 1100);
  check(bt.r.status === EXIT.ok && bt.j.final && bt.j.final.kind === 'faster' && bt.n === 2 && /묶음 사이/.test(bt.f.batches[0].discarded || '') && bt.f.after_drift === true && bt.m.median === 1000 && bt.m.after_drift === true,
    '기준판 이탈(묶음 사이) — 앞선 중앙값 1100 과 10% 차 > 표본 최대 폭 → 한 번 다시 · 또 넘음 → 기준판을 1000 으로 갈고 「이탈 뒤」 표시', `${bt.r.status} · ${bt.j.final && bt.j.final.label} · 묶음 ${bt.n} · 이탈 뒤 ${bt.f.after_drift} · 새 기준 ${bt.m.median}`);
  const bc = between('between-same', 1000);
  check(bc.r.status === EXIT.ok && bc.j.final && bc.j.final.kind === 'faster' && bc.n === 1 && !bc.f.after_drift, '대조 — 앞선 중앙값이 같으면(1000) 묶음 하나로 끝 · 「이탈 뒤」 없음', `${bc.r.status} · 묶음 ${bc.n} · 이탈 뒤 ${bc.f.after_drift}`);
  const empty = path.join(R, 'empty-noise.json');
  fs.writeFileSync(empty, '{}');
  const h = perf(['compare', '--adapter', SCRIPTED, '--scene', 'a', '--old', B.old, '--new', B['new-good'], '--run-root', path.join(R, 'insufficient'), '--noise', empty, '--fake-pc', good]);
  const hj = readJson(resultOf(h) || '') || {};
  check(h.status === EXIT.cannotStart && hj.final && hj.final.kind === 'insufficient' && ((hj.fixed || {}).batches || []).length === 0, '흔들림 표본이 없으면 판 없이 「근거 부족」 종료 2', `${h.status} · ${hj.final && hj.final.label}`);
});

// ── 결과 같음(조각 8) — 표적. 느린 빌드 대 같은 빌드 · F1(결과 같음) · F4a~F4d(결과를 바꾸는 수정)을 손으로 넣은 빌드 → perf.js same. 대본 연결부로 실행 파일 지문 어긋남
section('결과 같음', async () => {
  const { applyFix } = require('./test/apply-fix');
  const RR = path.join(OUT, 'same');
  const b0 = perf(['build', '--adapter', 'target', '--run-root', RR]);
  const slow = resultOf(b0) && path.dirname(resultOf(b0));
  const B = {};
  for (const id of ['F1', 'F4a', 'F4b', 'F4c', 'F4d']) {
    const w = path.join(RR, 'work-' + id);
    fs.cpSync(path.join(RR, 'work'), w, { recursive: true });
    const fx = applyFix(path.join(TOOL, 'native', 'target', 'fixes', `${id}.json`), w);
    const b = fx.ok ? perf(['build', '--adapter', 'target', '--run-root', RR, '--work', w]) : null;
    B[id] = b && b.status === EXIT.ok ? path.dirname(resultOf(b)) : null;
    if (!B[id]) check(false, `${id} 빌드`, fx.ok ? lastLine(b.stderr) : fx.why);
  }
  check(slow && Object.values(B).every(Boolean), '느린 빌드 + F1 · F4a · F4b · F4c · F4d 를 손으로 넣은 빌드 여섯', Object.keys(B).filter(k => !B[k]).join(',') || '여섯');
  const same = (newB, extra = []) => {
    const r = perf(['same', '--adapter', 'target', '--old', slow, '--new', newB, '--run-root', RR, ...extra]);
    const j = readJson(resultOf(r) || '') || {};
    const by = {};
    for (const s of j.scenes || []) by[s.scene] = s;
    return { r, j, by, k: ['dense', 'sparse', 'churn'].map(n => (by[n] ? by[n].kind : '-')).join(' · ') };
  };
  const c0 = same(slow);
  check(c0.r.status === EXIT.ok && c0.k === 'same · same · same' && (c0.j.scenes || []).every(s => s.captures.length === 3 && s.captures.every(c => c.ok && c.bytes > 0)),
    '대조 — 느린 빌드끼리 → 장면 셋 모두 같음 · 종료 0(녹음 셋씩 · 바이트가 있음)', `${c0.r.status} · ${c0.k}`);
  check(JSON.stringify((c0.j.scenes || [])[0] && c0.j.scenes[0].not_seen) === '[]' && /못 본 것\(방식 exact\): 없음/.test(c0.r.stdout), 'exact 의 「못 본 것」 칸은 빈 칸 · 화면에도 「없음」', lastLine(c0.r.stdout.split(/\r?\n/).slice(-3).join(' | ')));
  const c1 = same(B.F1);
  check(c1.r.status === EXIT.ok && c1.k === 'same · same · same', 'F1(격자 칸 찾기) → 장면 셋 모두 같음 · 종료 0', `${c1.r.status} · ${c1.k}`);
  const ca = same(B.F4a);
  check(ca.r.status === EXIT.blocked && ca.k === 'different · different · different', 'F4a(시야 검사 일부 건너뜀) → 다름 · 종료 1', `${ca.r.status} · ${ca.k} · ${ca.by.dense && ca.by.dense.why}`);
  // F4b · F4c 는 꾸민 대로의 차이인가 — 바이트 대조로 확인(F4b 는 줄 모음이 같고 순서만, F4c 는 줄 수 · 줄마다 앞 다섯 칸이 같고 마지막 값만)
  const lines = (r, tag) => fs.readFileSync(r.by.dense.captures.find(c => c.tag === tag).file, 'utf8').split('\n');
  const cb = same(B.F4b);
  const bo = lines(cb, 'old1'), bn = lines(cb, 'new');
  check(cb.r.status === EXIT.blocked && cb.by.dense && cb.by.dense.kind === 'different' && JSON.stringify(bo.slice().sort()) === JSON.stringify(bn.slice().sort()),
    'F4b(정렬 뺌) → dense 다름 · 종료 1 — 줄 모음은 같고 순서만 다름', `${cb.r.status} · ${cb.k} · 줄 ${bo.length}/${bn.length}`);
  const cc = same(B.F4c);
  const co = lines(cc, 'old1'), cn = lines(cc, 'new');
  const head = l => l.split(' ').slice(0, 6).join(' ');
  check(cc.r.status === EXIT.blocked && cc.by.dense && cc.by.dense.kind === 'different' && co.length === cn.length && co.every((l, i) => head(l) === head(cn[i])) && co.some((l, i) => l !== cn[i]),
    'F4c(거리 어림) → dense 다름 · 종료 1 — 줄 수 · 순서 · 앞 여섯 칸이 같고 E 줄 마지막 값만 다름', `${cc.r.status} · ${cc.k} · 줄 ${co.length}/${cn.length}`);
  const cd = same(B.F4d);
  check(cd.r.status === EXIT.blocked && cd.k === 'same · same · different' && /churn: 다름/.test(cd.r.stdout), 'F4d(나간 개체 정리 건너뜀) → dense · sparse 같음 · churn 녹음에서 다름 · 종료 1', `${cd.r.status} · ${cd.k}`);
  const cd1 = same(B.F4d, ['--scenes', 'dense']);
  check(cd1.r.status === EXIT.ok && cd1.k === 'same · - · -', '대조 — F4d 를 고친 장면 dense 만 보면 같음(그래서 장면마다 본다)', `${cd1.r.status} · ${cd1.k}`);
  // 실행 파일 지문 — 묶음에 적힌 것과 녹음이 실제로 쓴 것이 다르면 못 읽음(대본 연결부 — 묶음 안 스크립트 끝에 한 줄을 붙임)
  const RS = path.join(OUT, 'same-scripted');
  const bs = perf(['build', '--adapter', SCRIPTED, '--script', path.join(SCRIPTS, 'basic.json'), '--run-root', RS]);
  const sb = resultOf(bs) && path.dirname(resultOf(bs));
  const tampered = path.join(RS, 'tampered');
  fs.cpSync(sb, tampered, { recursive: true });
  fs.appendFileSync(path.join(tampered, 'scripted-child.js'), '// 묶음 뒤에 바뀜\n');
  const sc = (newB) => { const r = perf(['same', '--adapter', SCRIPTED, '--script', path.join(SCRIPTS, 'basic.json'), '--old', sb, '--new', newB, '--run-root', RS, '--scenes', 'a']); return { r, j: readJson(resultOf(r) || '') || {} }; };
  const s0 = sc(sb), s1 = sc(tampered);
  const w1 = ((s1.j.scenes || [])[0] || {}).why || '';
  check(s0.r.status === EXIT.ok && s1.r.status === EXIT.unreadable && /고친 이 쓴 실행 파일/.test(w1), '실행 파일 지문이 묶음과 다른 녹음 → 못 읽음 종료 4(대조: 그대로면 같음 종료 0)', `${s0.r.status} · ${s1.r.status} · ${w1}`);
});

// ── 원인 찾기 T1(조각 9) — 진짜 표본 판(perf.js find --scene). 재우지 않은 판 · 재운 판(--tick-ms 10) 모두 1위 후보 = S1(game::computeViews) ·
//   서버 시계 1위 구간(view)과 같은 쪽 · 함수 이름 · 부른 쪽 · 소스 줄이 각각 맞음 · 재운 판은 기다린 표본이 따로 세어지고 몫이 같은 크기
//   멈춤 갈래는 그 판의 진짜 표본 파일로(--samples) — 꾸민 시계 → 계측 불일치 · 줄 정보를 지운 표본 → 「소스 줄 미검증」 · 짧은 표본 → 표본 부족
section('원인 찾기', async () => {
  const RR = path.join(OUT, 'find');
  const b0 = perf(['build', '--adapter', 'target', '--run-root', RR]);
  const base = resultOf(b0) && path.dirname(resultOf(b0));
  if (!base) { check(false, '느린 빌드', lastLine(b0.stderr)); return; }
  const find = extra => { const r = perf(['find', '--adapter', 'target', '--run-root', RR, ...extra]); return { r, j: readJson(resultOf(r) || '') || {} }; };
  const callLine = fs.readFileSync(path.join(TOOL, 'native', 'target', 'game', 'tick.cpp'), 'utf8').split(/\r?\n/).findIndex(l => l.includes('computeViews(st)')) + 1;
  const pct = x => (100 * (x || 0)).toFixed(1) + '%';
  const a = find(['--scene', 'dense', '--bundle', base]);
  const p = a.j.pick || {}, c = p.checks || {}, cmp = a.j.compare || {};
  check(a.r.status === EXIT.ok && a.j.kind === 'ok' && p.function === 'perf_target!game::computeViews' && p.phase === 'view', 'T1 재우지 않은 판 — 1위 후보 = S1 함수(game::computeViews) · 종료 0', `${a.r.status} · ${a.j.kind} · ${p.function} ${pct(p.share)} · ${a.j.why || ''}`);
  check(cmp.ok === true && cmp.clock_top === 'view' && Math.abs(cmp.sampled.view - cmp.clock.view) < 0.15, 'T1 서버 시계 1위 구간(view)과 같은 쪽 · 몫 차 15%p 안', cmp.clock && `시계 ${pct(cmp.clock.view)} · 표본 ${pct(cmp.sampled.view)}`);
  check(c.function && c.function.ok === true && c.line && c.line.ok === true && c.caller && c.caller.ok === true && p.caller === 'perf_target!game::run' && p.caller_line === callLine && p.file === 'game/view.cpp',
    'T1 함수 이름(view.cpp 정의) · 부른 쪽(game::run @ tick.cpp 부른 줄) · 소스 줄(computeViews 몸 안)이 각각 맞음', `${c.function && c.function.why} · ${c.caller && c.caller.why} · ${c.line && c.line.why}`);
  check(a.j.counts && a.j.counts.worked >= 1000 && a.j.stack_coverage >= 0.95 && fs.existsSync(a.j.samples || ''), 'T1 일한 표본 1,000 이상 · 접은 스택이 일한 표본을 덮음 · 표본 파일이 판 폴더에 남음', a.j.counts && `${a.j.counts.worked} · ${a.j.stack_coverage}`);
  const t = find(['--scene', 'dense', '--bundle', base, '--set', 'tick_ms=10']);
  const tp = t.j.pick || {}, tc = t.j.counts || {};
  check(t.r.status === EXIT.ok && tp.function === 'perf_target!game::computeViews' && t.j.compare && t.j.compare.ok === true, 'T1 재운 판(--tick-ms 10)에서도 1위 = S1 · 시계와 같은 쪽', `${t.r.status} · ${tp.function} ${pct(tp.share)} · ${t.j.why || ''}`);
  const ratio = (tp.share || 0) / (p.share || 1);
  check(tc.waited > 0.2 * tc.looks && tc.worked >= 1000 && ratio >= 0.75 && ratio <= 1.33, 'T1 재운 판 — 기다린 표본이 따로 세어지고(본 횟수의 20% 넘게) 몫이 안 재운 판과 같은 크기(0.75~1.33배)', `기다림 ${tc.waited}/${tc.looks} · 일함 ${tc.worked} · ${pct(tp.share)} / ${pct(p.share)} = ${ratio.toFixed(2)}배`);
  if (!a.j.samples || !a.j.self_clock_from) { check(false, '표본 파일 · 시계 파일이 결과에 있어 멈춤 갈래를 돌림'); return; }
  // 같은 표본 파일을 다시 읽으면 같은 답(--samples 경로 대조)
  const again = find(['--samples', a.j.samples, '--self-clock', a.j.self_clock_from, '--src', a.j.src]);
  check(again.r.status === EXIT.ok && again.j.pick && again.j.pick.function === p.function && again.j.pick.share === p.share, '대조 — 그 판의 표본 파일 · 시계를 --samples 로 다시 읽으면 같은 후보 · 같은 몫', `${again.r.status} · ${again.j.pick && pct(again.j.pick.share)}`);
  const rep = readJson(a.j.self_clock_from) || {}, sc = rep.self_clock || {};
  const fake = path.join(RR, 'clock-move-first.json');
  fs.writeFileSync(fake, JSON.stringify(Object.assign({}, rep, { self_clock: Object.assign({}, sc, { shares: Object.assign({}, sc.shares, { move: 0.8, view: 0.05 }) }) })));
  const mis = find(['--samples', a.j.samples, '--self-clock', fake, '--src', a.j.src]);
  check(mis.r.status === EXIT.stopped && mis.j.kind === 'mismatch' && /move/.test(mis.j.why || ''), '구간 순위가 어긋나게 꾸민 시계(이동 1위) + 진짜 표본 → 계측 불일치 · 멈춤 종료 5', `${mis.r.status} · ${mis.j.why}`);
  const s = readJson(a.j.samples);
  for (const th of s.threads) {
    for (const x of th.stacks || []) x.stack = x.stack.split(';').map(f => f.replace(/@[^@;]+:\d+$/, '')).join(';');
    for (const x of th.self || []) Object.assign(x, { file: '', top_line: '?', caller_line: '?' });
  }
  const noLine = path.join(RR, 'sample-no-line.json');
  fs.writeFileSync(noLine, JSON.stringify(s));
  const nl = find(['--samples', noLine, '--self-clock', a.j.self_clock_from, '--src', a.j.src]);
  check(nl.r.status === EXIT.ok && nl.j.pick && nl.j.pick.function === p.function && nl.j.pick.line_verified === false && (nl.j.notes || []).some(n => /소스 줄 미검증/.test(n)) && /소스 줄 미검증/.test(nl.r.stdout),
    '줄 정보를 지운 진짜 표본 → 후보는 냄(함수 단위) · 「소스 줄 미검증」 종료 0', `${nl.r.status} · ${nl.j.pick && nl.j.pick.function} · ${(nl.j.notes || []).join(' | ')}`);
  const few = find(['--scene', 'dense', '--bundle', base, '--seconds', '0.3']);
  check(few.r.status === EXIT.cannotStart && few.j.kind === 'fewSamples', '표본 0.3초 → 일한 표본 1,000 미만 → 표본 부족 종료 2', `${few.r.status} · ${few.j.kind} · ${few.j.why}`);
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
