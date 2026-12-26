'use strict';
// 성능 공정 정답 시험 — 프로세스를 띄우는 무거운 시험(표적 빌드 · 판). 몸통의 순수한 부분은 selftest.js
//   쓰는 법: node Tools/PerfPipeline/answer-test.js [--only <묶음 이름 일부>] [--pick <칸,…>]    1분 안팎 · 결과물은 build-vs/perf-runs/answer-test/<시각>/
//     --only =<이름> 은 이름이 같은 묶음만(「=한 바퀴」 는 「한 바퀴 대본」 을 뺌)
//     --pick 은 한 바퀴 묶음에서 준비 · T2 · 커밋 0 에 더해 고른 칸만 — 이어 · T3 · T4 · T5 · T6 · T7 · T8 · T9 · T11 · T16(「-」 는 더하지 않음)
//       일부러 틀리기(mutate-perf.js)가 돌연변이마다 한 바퀴 전체(20분 남짓)를 안 돌게. 고르지 않은 칸은 안 세므로 끝줄의 수가 줄어든다
//   --live = 진짜 AI 1건(T13 · 조각 15) 묶음을 더한다 — 가짜 없이 claude -p 를 부른다(수 분 · AI 사용량을 씀). 안 주면 그 묶음은 없다
//     AI 가 안 서면(인증 · 네트워크 · 실행 파일 · 샌드박스) 그 칸만 「미검증」 + 정확한 오류 문구. 보통은 `--live --only 진짜` 로 그것만
//   리포 뿌리는 lib/paths.js 의 repoRoot() 하나 — 사본(build-vs/perf-runs/mutate/<번호>/)에서 돌면 PERF_REPO_ROOT 가 뿌리
//   끝줄 = 「== perf_answer_test n/n」 · 안 맞는 칸이 있으면 종료 1
//   묶음: 측정기(조각 4) · 지연(묶음 2 수리) · 대본 연결부(조각 19) · 관문(조각 5) · 교대 비교 · T15(조각 7) · 성능 검사(조각 17) · MMO 연결부(조각 16) · 결과 같음(조각 8) · 원인 찾기 T1(조각 9) · 한 바퀴 T2 · T3 · T4 · T5 · T6 · T7 · T8 · T9 · T11 · T12 · T16 · 한 바퀴 대본 T16 · T18(조각 11 · 12 · 13) · 반복(조각 13 — 8.2 멈출 조건) · 진짜 AI(조각 15 T13 — --live 일 때만)
//   끝줄 「· 미검증 k」 = 환경 예외 칸(TSAN 환경 · 진짜 AI)이 환경이 안 서서 통과 · 실패로 안 센 수(정확한 오류 문구는 그 칸 줄에)
//   PC 잠금은 TEMP · TMP 를 임시 폴더로 바꿔 진짜 잠금 파일을 안 건드린다(잠금 자리가 os.tmpdir())
//   결과물 폴더는 최근 runs.keep 벌만 남긴다(lib/runs.js — 지금 판 · 도는 중인 판 · .perf-keep 고정은 안 지움) · 시작 전 디스크 여유가 runs.minFreeMB 아래면 종료 2
const fs = require('fs');
const path = require('path');
const { spawn, spawnSync } = require('child_process');
const { runsDir, repoRoot, EXIT, botCommon } = require('./lib/paths');
const runs = require('./lib/runs');

const args = process.argv.slice(2);
const ONLY = args.includes('--only') ? args[args.indexOf('--only') + 1] : null;
const PICK = args.includes('--pick') ? String(args[args.indexOf('--pick') + 1] || '').split(',') : null;
const want = tag => !PICK || PICK.includes(tag);   // 한 바퀴 묶음의 칸 고르기(--pick 이 없으면 전부)
const LIVE = args.includes('--live');
const matchOnly = name => !ONLY || (ONLY.startsWith('=') ? name === ONLY.slice(1) : name.includes(ONLY));
const TOOL = __dirname;
const PERF = path.join(TOOL, 'perf.js');
// 디스크 여유 → 시각 폴더(도는 중 표식) → 돌려 쓰기. 여유가 모자라면 폴더를 만들기 전에 멈춘다
const RUN = runs.startRun('answer-test', { what: '정답 시험' });
if (!RUN.ok) { console.error(RUN.why); process.exit(EXIT.cannotStart); }
const OUT = RUN.dir;
const LOCKTMP = path.join(OUT, 'tmp');
fs.mkdirSync(LOCKTMP, { recursive: true });
const ENV = Object.assign({}, process.env, { TEMP: LOCKTMP, TMP: LOCKTMP });

let total = 0, bad = 0, unverified = 0;
const check = (ok, text, note) => { total++; if (!ok) bad++; console.log((ok ? '[ok]   ' : '[FAIL] ') + text + (note ? ` (${note})` : '')); };
// 환경 예외 칸(플랜 1절 — TSAN 환경 · 진짜 AI 1건) — 환경이 안 서면 통과 · 실패로 안 세고 「미검증」으로 따로 센다(정확한 오류 문구를 같이)
const unverifiedCell = (text, why) => { unverified++; console.log(`[미검증] ${text} — ${why}`); };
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

// ── MMO 연결부(조각 16) — adapters/mmo-zone.js 를 가짜 프로세스(test/mmo-zone-fake.js — 환경 변수 PERF_MMO_FAKE)로. 서버 · 더미 · Prometheus 자리에 node 가짜를 띄운다
//   판 하나가 report.json 까지(판정 · 보조 · 통제 · 필수 조건 넷) · 손실이 있으면 필수 조건 어김 · 서버가 먼저 죽음 · 판정 지표가 비면 못 읽음 · 명령만 찍어 보기 ·
//   리포 Run/bin/*.ini 는 앞뒤 sha256 같음. 묶음은 시험 안에서 꾸민다(실행 파일 자리는 가짜 바이트 · 설정은 Run/bin 의 사본 · 암호 파일은 가짜 값) — 진짜 서버 · DB 를 안 건드린다
section('MMO 연결부', async () => {
  const { writeBundle } = require('./lib/measure');
  const { fileSha } = require('./lib/srchash');
  const R = path.join(OUT, 'mmo');
  const bin = path.join(repoRoot(), 'Run', 'bin');
  const iniSha = () => Object.fromEntries(fs.readdirSync(bin).filter(n => /\.ini$/i.test(n) && n !== 'DbPassword.local.ini').map(n => [n, fileSha(path.join(bin, n))]));
  const ini0 = iniSha();
  const B = path.join(R, 'bundle');
  fs.mkdirSync(B, { recursive: true });
  for (const n of ['MMOServer.exe', 'MMOServer.pdb', 'MMOStressClient.exe']) fs.writeFileSync(path.join(B, n), `fake ${n}\n`);
  for (const n of ['MMOServerConfig.ini', 'MMOStressConfig.ini']) fs.copyFileSync(path.join(bin, n), path.join(B, n));
  fs.writeFileSync(path.join(B, 'DbPassword.local.ini'), 'Password=fake-not-secret\r\n');
  writeBundle(B, ['MMOServer.exe', 'MMOServer.pdb', 'MMOStressClient.exe']);
  const good = path.join(R, 'fake-pc-good.json');
  fs.writeFileSync(good, '{}');
  const FAKE = { PERF_MMO_FAKE: path.join(TOOL, 'test', 'mmo-zone-fake.js'), PERF_MMO_FAKE_SEC: '3' };
  const ad = perf(['adapter', '--adapter', 'mmo-zone']);
  check(ad.status === EXIT.ok && /약속 검사 통과: mmo-zone — 장면 town · hunt · 결과 같음 invariants · 관문 enforce/.test(ad.stdout), 'MMO 연결부 약속 검사 통과(장면 town · hunt · 결과 같음 invariants · 관문 enforce)', `${ad.status} · ${lastLine(ad.stdout + ad.stderr)}`);
  const M = (name, env = {}) => {
    const rr = path.join(R, name);
    const r = perf(['measure', '--adapter', 'mmo-zone', '--scene', 'town', '--bundle', B, '--run-root', rr, '--gate', 'record', '--fake-pc', good, '--load', '5599'], Object.assign({}, FAKE, env));   // 인원 = 가짜 서버의 session_count(한계 기록 없이 돈다)
    const dir = path.join(rr, 'runs', 'town-1');
    return { r, dir, env: readJson(path.join(dir, 'env.json')) || {}, rep: readJson(path.join(dir, 'report.json')) || {}, chk: readJson(path.join(dir, 'out', 'checks.json')) || {} };
  };
  const a = M('ok');
  const rq = a.rep.required || {};
  check(a.r.status === EXIT.ok && lastLine(a.r.stdout) === `결과 파일: ${path.join(a.dir, 'report.json')}`, 'MMO 가짜 판 → 종료 0 · 끝줄 report.json', `${a.r.status} · ${lastLine(a.r.stderr) || lastLine(a.r.stdout)}`);
  check(a.rep.primary && a.rep.primary.name === 'gameloop_cpu' && a.rep.primary.value === 0.42 && a.rep.secondary.name === 'system_cpu_total' && a.rep.secondary.value === 2.1
    && a.rep.control.session_count === 5599 && a.rep.control.dummy_send_pps === 21000, 'report.json — 판정 gameloop_cpu · 보조 system_cpu_total · 통제 session_count · dummy_send_pps(queries.json 식으로 물은 값)', JSON.stringify([a.rep.primary, a.rep.secondary, a.rep.control]));
  check(['throughput', 'ticks', 'loss', 'latency'].every(k => rq[k] && rq[k].ok === true && 'limit' in rq[k]) && rq.throughput.metric === 'send_pps' && rq.ticks.limit === 6750 && rq.loss.parts.dropped === 0
    && rq.latency.value.over40 === 4 && rq.latency.limit.over40 === 7 && rq.latency.limit.over200 === 0, 'report.json — 필수 조건 넷 값 · 한계(틱 6750 = 300초 ÷ 40ms × 0.9 · 40ms 넘은 틱 ≤ 0.1% · 손실 넷 0)', JSON.stringify(rq).slice(0, 300));
  const req = a.env.requested || {}, app = a.env.applied || {};
  check(req['server.DB.Database'] === 'gamedb_perf' && req['server.DB.SavePeriodSec'] === '300' && req['server.Zone.UseServerLink'] === '0' && Number(req['server.Server.Port']) === (a.chk.ports || {}).zone
    && Number(req['stress.Connection.Port']) === (a.chk.ports || {}).zone && Object.keys(req).every(k => String(app[k]) === String(req[k])), 'env.json — 사본 설정(시험 DB · 저장 주기 300 그대로 · 혼자 뜨는 존 · 포트 맞춤)을 넘긴 값 = 다시 읽은 값', JSON.stringify(req));
  check(a.env.launched && a.env.launched.matches_bundle === true && a.env.command[0] === path.join(B, 'MMOServer.exe') && a.env.command.includes('--config') && a.env.command.includes('MMOServerConfig.ini'),
    'env.json — 명령줄 = 묶음의 MMOServer.exe --config MMOServerConfig.ini(묶음 지문과 같음)', (a.env.command || []).join(' '));
  check(a.chk.port && a.chk.port.ok === true && a.chk.port.pid === a.env.pid && a.chk.db && a.chk.db.checked === false, '적용 확인 — 존 포트가 띄운 pid 로 열림 · 가짜 판은 MySQL 확인을 「안 봄」으로 적음', JSON.stringify([a.chk.port, a.chk.db]));
  const loss = M('loss', { MMO_FAKE_VALUES: JSON.stringify({ mmo_send_queue_overflow_total: 3 }) });
  check(loss.r.status === EXIT.stopped && loss.env.outcome === 'requiredFail' && /loss/.test(loss.env.why || '') && !/throughput|ticks|latency/.test(loss.env.why || ''), '송신 큐 넘침이 있음 → 「손실」 하나만 어겨 requiredFail 종료 5', `${loss.r.status} · ${loss.env.outcome} · ${loss.env.why}`);
  const die = M('die', { MMO_FAKE_DIE_AFTER: '2', PERF_MMO_FAKE_SEC: '5' });   // 포트 확인(0.5초 간격 netstat)이 끝난 뒤 · 지표를 묻기 전에 죽는다
  check(die.r.status === EXIT.stopped && die.env.outcome === 'died' && /끝 코드 3/.test(die.env.why || ''), '서버가 먼저 죽음(끝 코드 3) → died 종료 5', `${die.r.status} · ${die.env.outcome} · ${die.env.why}`);
  const unr = M('unreadable', { MMO_FAKE_VALUES: JSON.stringify({ 'thread="gameloop"': null }) });
  check(unr.r.status === EXIT.unreadable && unr.env.outcome === 'unreadable' && /gameloop_cpu/.test(unr.env.why || ''), '판정 지표가 비면 → 0 으로 안 읽고 「못 읽음」 종료 4', `${unr.r.status} · ${unr.env.outcome} · ${unr.env.why}`);
  // 명령만 찍어 보기 — 아무것도 안 띄우고 명령줄 셋 · 사본 값 · 리포 ini sha256 앞뒤
  const pr = spawnSync(process.execPath, [path.join(TOOL, 'adapters', 'mmo-zone.js'), '--print'], { encoding: 'utf8', env: ENV, windowsHide: true, timeout: 120000 });
  check(pr.status === EXIT.ok && /명령 server: .*MMOServer\.exe --config MMOServerConfig\.ini --log-dir/.test(pr.stdout) && /명령 prom: .*prometheus\.exe/.test(pr.stdout) && /사본 server\.DB\.Database = gamedb_perf/.test(pr.stdout)
    && /사본 server\.DB\.SavePeriodSec = 300/.test(pr.stdout) && /== mmo_zone_print 참 · 리포 ini \d+개 sha256 앞뒤 같음/.test(lastLine(pr.stdout)) && !/fake-not-secret|Password=/.test(pr.stdout),
    'mmo-zone.js --print — 명령줄 셋 · 사본 값(시험 DB · 저장 주기 300) · 리포 ini 앞뒤 같음 · 암호는 안 찍음', `${pr.status} · ${lastLine(pr.stdout + pr.stderr)}`);
  const ini1 = iniSha();
  check(Object.keys(ini0).length >= 3 && Object.keys(ini0).every(n => ini0[n] === ini1[n]), '리포 Run/bin/*.ini — 판 넷 · 찍어 보기 앞뒤 sha256 같음', `${Object.keys(ini0).length}개`);
  const left = spawnSync('powershell', ['-NoProfile', '-Command', "@(Get-CimInstance Win32_Process -Filter \"Name='node.exe'\" | Where-Object { $_.CommandLine -like '*mmo-zone-fake.js*' }).Count"], { encoding: 'utf8', windowsHide: true });
  check(String(left.stdout).trim() === '0', '가짜 서버 · 더미 · Prometheus 가 판마다 다 꺼짐(남은 가짜 프로세스 0)', String(left.stdout).trim());
});

// ── 성능 검사(조각 17) — perf.js check 를 대본 연결부로. 리포 뿌리 = 가짜 git 리포(PERF_REPO_ROOT — 성능 지문을 실제로 셈) — 기준 묶음 · 결과 파일이 그 안에 생긴다
//   기준 없음 → 거부 · --init → 기준 굳힘 · 다시 --init → 거부 · 빠른 새 것 → 통과 + 기준이 새 것으로 · 느린 새 것 → 막힘(기준 그대로) · 새 것이 죽음 → 끝까지 못 돎
//   대본 연결부의 결과는 verify 가 안 받는다(머지 전 검사의 연결부 = 가짜 리포 pipeline.json 의 mmo-zone)
section('성능 검사', async () => {
  const R = path.join(OUT, 'check'), root = path.join(R, 'repo');
  const put = (f, t) => { fs.mkdirSync(path.dirname(f), { recursive: true }); fs.writeFileSync(f, t); };
  put(path.join(root, 'MMOServer', 'a.cpp'), 'int a;\n');
  put(path.join(root, 'CMakeLists.txt'), 'project(x)\r\nadd_executable(a MMOServer/a.cpp)\r\nenable_testing()\r\n');
  put(path.join(root, 'Tests', 'BotTest', 'bot-tool-common.js'), fs.readFileSync(botCommon()));
  put(path.join(root, 'Tools', 'Pipeline', 'pipeline.json'), JSON.stringify({ checks: { perf: { adapter: 'mmo-zone' } } }));
  put(path.join(root, '.gitignore'), 'build-vs/\n');
  for (const a of [['init', '-q'], ['add', '-A'], ['-c', 'user.name=t', '-c', 'user.email=t@t', '-c', 'commit.gpgsign=false', 'commit', '-qm', 't']]) spawnSync('git', a, { cwd: root, windowsHide: true });
  const E = { PERF_REPO_ROOT: root };
  const good = path.join(R, 'fake-pc-good.json');
  put(good, '{}');
  const NF = path.join(R, 'noise.json');
  for (const sc of ['a', 'b']) {
    const n = perf(['noise', '--adapter', SCRIPTED, '--script', path.join(SCRIPTS, 't15-noise.json'), '--scene', sc, '--run-root', path.join(R, 'noise-' + sc), '--noise', NF, '--fake-pc', good], E);
    check(n.status === EXIT.ok, `성능 검사 준비 — 장면 ${sc} 흔들림 표본 20쌍`, `${n.status} · ${lastLine(n.stderr) || lastLine(n.stdout)}`);
  }
  const W = {};
  const slow = Object.assign(readJson(path.join(SCRIPTS, 't15-old.json')), { comment: '성능 검사 — 그때 기준(빠른 새 것 900 · 450)보다 10% 느림' });
  slow.defaults = Object.assign({}, slow.defaults, { primary: 990, secondary: 495 });
  for (const [name, script] of [['old', 't15-old.json'], ['fast', 't15-new-good.json'], ['slow', slow], ['die', 't15-new-die.json']]) {
    W[name] = path.join(R, 'work-' + name);
    put(path.join(W[name], 'script.json'), typeof script === 'string' ? fs.readFileSync(path.join(SCRIPTS, script)) : JSON.stringify(script));
  }
  let k = 0;
  const CHECK = (...extra) => perf(['check', '--adapter', SCRIPTED, '--noise', NF, '--fake-pc', good, '--run-root', path.join(R, 'runs-' + (++k)), ...extra], E);
  const BASE = path.join(root, 'build-vs', 'perf-runs', 'baseline');
  const baseHash = () => (readJson(path.join(BASE, 'bundle.json')) || {}).hash;
  const c0 = CHECK('--work', W.fast);
  check(c0.status === EXIT.cannotStart && /기준 묶음이 없음/.test(c0.stderr) && !fs.existsSync(path.join(root, 'build-vs', 'pipeline-checks')), 'check — 기준 묶음이 없으면 종료 2 · 결과 파일 안 씀', `${c0.status} · ${lastLine(c0.stderr)}`);
  const ci = CHECK('--init', '--work', W.old);
  const bj = readJson(path.join(BASE, 'baseline.json')) || {};
  check(ci.status === EXIT.ok && bj.adapter === 'scripted' && bj.init === true && /^[0-9a-f]{64}$/.test(baseHash() || ''), 'check --init → 비교 없이 기준 묶음을 굳힘(baseline.json · bundle.json)', `${ci.status} · ${lastLine(ci.stdout + ci.stderr)}`);
  const h0 = baseHash();
  const ci2 = CHECK('--init', '--work', W.fast);
  check(ci2.status === EXIT.cannotStart && /이미 있음/.test(ci2.stderr) && baseHash() === h0, 'check --init 을 다시 → 기준이 있어 거부(종료 2) · 기준 그대로', `${ci2.status} · ${lastLine(ci2.stderr)}`);
  const cf = CHECK('--work', W.fast);
  const fj = readJson(resultOf(cf) || '') || {};
  check(cf.status === EXIT.ok && fj.kind === 'perf' && fj.ok === true && fj.complete === true && fj.exit === 0 && same(fj.scenes, ['a', 'b']) && same(fj.required, ['a', 'b']) && fj.adapter === 'scripted'
    && /^[0-9a-f]{12}$/.test(fj.perfHash || '') && fj.baseline.hash === h0 && fj.target.hash !== h0 && fj.results.every(r => r.kind === 'ok' && r.gains && r.gains.length === 4 && Number.isFinite(r.S)) && /pipeline-checks[\\/]perf-\d{8}-\d{6}(-\d+)?\.json$/.test(resultOf(cf) || ''),
    'check 빠른 새 것 → 통과(종료 0) · 결과 파일 칸(성능 지문 · 기준 · 대상 지문 · 연결부 · 장면 · 끝까지 · 쌍 차 · 문턱)', `${cf.status} · ${lastLine(cf.stdout + cf.stderr)}`);
  check(baseHash() === fj.target.hash && fj.baseline_updated, 'check 통과 → 대상 묶음이 다음 기준', `${String(baseHash()).slice(0, 12)} · 대상 ${String(fj.target && fj.target.hash).slice(0, 12)}`);
  const h1 = baseHash();
  const cs = CHECK('--work', W.slow);
  const sj = readJson(resultOf(cs) || '') || {};
  check(cs.status === EXIT.blocked && sj.ok === false && sj.complete === true && sj.results.some(r => r.kind === 'rejected') && baseHash() === h1, 'check 느린 새 것(10%) → 막힘(종료 1) · ok 거짓 · 기준 그대로', `${cs.status} · ${(sj.results || []).map(r => `${r.scene} ${r.label}`).join(' · ')}`);
  const cd = CHECK('--work', W.die);
  const dj = readJson(resultOf(cd) || '') || {};
  check(cd.status === EXIT.stopped && dj.ok === false && dj.complete === false && baseHash() === h1, 'check 새 것이 죽음 → 끝까지 못 돎(종료 5) · complete 거짓 · 기준 그대로', `${cd.status} · ${(dj.results || []).map(r => `${r.scene} ${r.label}`).join(' · ')}`);
  const v = perf(['verify'], E);
  check(v.status === EXIT.blocked && /연결부가 다름\(결과 scripted · 머지 전 검사 mmo-zone\)/.test(lastLine(v.stdout)), 'verify — 대본 연결부로 통과한 결과는 머지 전 검사가 안 받음(연결부가 다름)', `${v.status} · ${lastLine(v.stdout)}`);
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

// ── 한 바퀴(조각 11) — perf.js round 를 가짜 수정기(selftest-fake.js · test/fake-ai.js)로 돌린다. 뿌리는 진짜 리포(guard 의 앞뒤 감사가 진짜 git 을 읽는다 — 바뀜 0 이어야 함)
//   표적: 옛 묶음 하나 + 장면 셋 흔들림 표본 20쌍씩 → T2 F1(표본 판부터 끝까지 → 잠정 채택 · T9 「해당 없음」) · 이어 바퀴(채택한 묶음이 옛 것 — 장면마다 녹음 하나만 더)
//     T9 진짜 TSAN(WSL — 안 서면 그 칸만 미검증): F5 → 경합 기각 · 확인용 바꿔치기 → 미검증 채택 · 통과 대조(send.cpp 주석)
//     T3 F2 차이 없음 · T4 F3 느려짐 · T5 F4a~d 결과 다름(비교 판 0) · T7 F6 다른 장면에서 기각 · T11 F8 · F10 범위 밖 · T16 F9 보조 지표 느려짐 — 기각 · 막힘 · 미결은 작업 폴더가 원본 바이트
//   T6: compare 를 enforce + 판마다 가짜 PC(유휴 · 가동 · 잔열 · 전원) + 옛 판 하나 튐(표적 연결부의 시험 전용 spike_seq) → 버림 까닭 다섯 · record 면 관문으로는 안 버림
//   T8(조각 13): F1 · F7 잠정 채택(커밋 인자 켬 → 커밋 0) → 확정에서 F7 이 ⑴ 로 빠지고 F1 만 · 옛 것이 줄어드는 판(옛 L 0 바닥) · F7b ⑵ 로 빠짐 · F7c 확정
//   T18 · T16 대본은 다음 묶음(한 바퀴 대본)
//   커밋 0 — 앞뒤 HEAD · git status 가 같음(잠정 채택은 커밋하지 않는다)
section('한 바퀴', async () => {
  const { dirHash } = require('./lib/srchash');
  const REPO = repoRoot();
  const git = a => (spawnSync('git', a, { cwd: REPO, encoding: 'utf8', windowsHide: true }).stdout || '').trim();
  const head0 = git(['rev-parse', 'HEAD']), st0 = git(['status', '--short']);
  const RR = path.join(OUT, 'round');
  const bin = path.join(OUT, 'round-bin');
  fs.mkdirSync(bin, { recursive: true });
  fs.writeFileSync(path.join(bin, 'claude.exe'), ''); fs.writeFileSync(path.join(bin, 'codex.exe'), '');
  const good = path.join(OUT, 'fake-pc-round-good.json');
  fs.writeFileSync(good, '{}');
  // 흔들림 표본은 판마다 1% 흔들림으로 모으고(문턱이 0 이 안 되게) 바퀴 · T6 의 판은 흔들림 없이 — work_units 가 결정적이라 판정이 판 순번에 안 흔들린다
  //   (흔들림을 넣으면 새 판 넷의 폭이 표본 최대 폭을 우연히 넘어 「새 것만 흔들림」이 날 수 있다 — 대본 묶음에서 실제로 남)
  const SET = 'ticks=40,jitter_pct=1', RSET = 'ticks=40';
  const FIXES = path.join(TOOL, 'native', 'target', 'fixes');
  let nPlan = 0;
  const fakeEnv = plan => {
    const f = path.join(OUT, `round-plan-${++nPlan}.json`);
    fs.writeFileSync(f, JSON.stringify(Object.assign({ root: REPO, log: path.join(OUT, `round-ai-${nPlan}.log`), fix: null }, plan)));
    return { PATH: bin + path.delimiter + process.env.PATH, PIPELINE_CODEX: '', FAKE_PERF_PLAN: f, NODE_OPTIONS: `-r ${path.join(TOOL, 'selftest-fake.js').split(path.sep).join('/')}` };
  };
  const round = (args, plan, { adapter = 'target', rr = RR, extra = ['--set', RSET, '--noise', path.join(RR, 'noise.json')] } = {}) => {
    const r = perf(['round', '--adapter', adapter, '--run-root', rr, '--fake-pc', good, ...extra, ...args], fakeEnv(plan));
    const file = resultOf(r), j = readJson(file || '') || {};
    const st = {};
    for (const s of j.steps || []) st[s.step] = s;
    return { r, j, file, st, steps: (j.steps || []).map(s => s.step), kind: j.final && j.final.kind, cause: j.final && j.final.cause, label: j.final && j.final.label, why: j.final && j.final.why };
  };
  const brief = x => `종료 ${x.r.status} · ${x.label || '-'}${x.why ? ' — ' + String(x.why).slice(0, 160) : ''} · 단계 ${x.steps.length}${x.file ? '' : ' · ' + (lastLine(x.r.stderr) || lastLine(x.r.stdout))}`;
  const adoptedCount = () => (fs.existsSync(path.join(RR, 'adopted')) ? fs.readdirSync(path.join(RR, 'adopted')).filter(f => /^\d+\.json$/.test(f)).length : 0);

  // 준비 — 옛 묶음(작업 폴더 = 원본 사본) · 장면 셋 흔들림 표본
  const b0 = perf(['build', '--adapter', 'target', '--run-root', RR]);
  const slow = resultOf(b0) && path.dirname(resultOf(b0));
  if (!slow) { check(false, '한 바퀴 준비 — 느린 빌드', lastLine(b0.stderr)); return; }
  const pristine = (readJson(path.join(slow, 'bundle.json')) || {}).source;
  const NF = path.join(RR, 'noise.json');
  const ns = ['dense', 'sparse', 'churn'].map(sc => perf(['noise', '--adapter', 'target', '--scene', sc, '--bundle', slow, '--run-root', RR, '--noise', NF, '--set', SET, '--fake-pc', good]));
  const nj = readJson(NF) || {};
  const np = ['dense', 'sparse', 'churn'].map(sc => ((nj[`target|${sc}|work_units|3`] || {}).batches || []).flatMap(b => b.pairs).length);
  check(ns.every(n => n.status === EXIT.ok) && np.every(n => n === 20) && pristine, '한 바퀴 준비 — 옛 묶음 · 장면 셋(dense · sparse · churn) 흔들림 표본 20쌍씩', `${ns.map(n => n.status).join(' · ')} · 쌍 ${np.join(' · ')}`);
  let nWork = 0;
  const work = () => { const w = path.join(RR, `work-r${++nWork}`); fs.cpSync(path.join(RR, 'work'), w, { recursive: true }); return w; };
  const hashOf = w => dirHash(w, { skip: ['fixes'] }).hash;

  // T2 — F1 을 표본 판부터 끝까지
  const w1 = work();
  const t2 = round(['--scene', 'dense', '--work', w1, '--old', slow], { fix: path.join(FIXES, 'F1.json') });
  const ORDER = ['준비 확인', '옛 묶음 굳히기', '원인 찾기', '기대 범위', '수정기', '범위 검사', '빌드', '결과 같음', '교대 비교', '동시성 관문', '잠정 채택'];
  check(t2.r.status === EXIT.ok && t2.kind === 'adopted' && JSON.stringify(t2.steps) === JSON.stringify(ORDER), 'T2 F1 → 잠정 채택 종료 0 · 단계 열하나가 플랜 순서대로(옛 묶음 굳히기 → … → 동시성 관문 → 잠정 채택)', `${brief(t2)} · ${t2.steps.join('>')}`);
  const fx = ((t2.j.compare || {}).fixed) || {}, v = fx.verdict || {}, T = (fx.thresholds || {}).T || {};
  const L = ((fx.batches || []).slice(-1)[0] || {}).launches || [];
  const sg = (v.secondary_gains || []).slice().sort((a, b) => a - b), sMed = sg.length ? (sg[1] + sg[2]) / 2 : NaN;
  check(Number.isFinite(T.value) && Number.isFinite(T.rate) && Number.isFinite(T.upper) && (v.gains || []).length === 4 && JSON.stringify(fx.launched_order) === JSON.stringify(ORDER_ROLES) && L.length === 8 && L.every(l => l.p > 0)
    && ((t2.j.compare || {}).others || []).map(o => `${o.scene}:${o.verdict && o.verdict.kind}`).join() === 'sparse:ok,churn:ok',
    'T2 기록 — 판마다 앞뒤 값 · 문턱 T · 추정 거짓 채택률 · 상한 · 쌍 차 넷 · 띄운 순서 옛새 · 새옛 · 새옛 · 옛새 · 다른 장면 둘 지지 않음', `T ${T.value}% · 모의 ${(100 * T.rate).toFixed(2)}% · 상한 ${(100 * T.upper).toFixed(2)}% · 쌍 차 ${(v.gains || []).map(g => g.toFixed(1)).join(' · ')}`);
  const e = t2.j.expect || {};
  check(/work_units/.test(e.observe || '') && Array.isArray(e.range_pct) && e.range_pct[0] === 0 && e.range_pct[1] > 50 && e.now && /computeViews/.test(e.now.function) && Number.isFinite(e.actual_pct) && typeof e.in_range === 'boolean' && sMed > 30,
    'T2 기대 — 관측 이름 · 기대 범위(0 ~ 후보 몫) · 지금 값 · 실제 가운데 이득 · 보조 지표(busy_ms) 가운데 30% 넘게 빠름', `${e.range_pct && e.range_pct.join('~')}% · 실제 ${e.actual_pct}% · ${e.in_range ? '범위 안' : '범위 밖'} · 보조 가운데 ${sMed.toFixed(1)}%`);
  const ad = readJson(path.join(RR, 'adopted', '1.json')) || {};
  check(ad.status === 'provisional' && ad.commit && ad.commit.done === false && fs.existsSync(path.join(ad.before_dir || '', 'game', 'view.cpp')) && ad.source_before === pristine && ad.source_after === hashOf(w1) && ad.source_after !== pristine
    && fs.existsSync(path.join((ad.bundles && ad.bundles.new.dir) || '', 'bundle.json')) && (ad.files || []).map(f => f.file).join() === 'game/view.cpp' && /F1|computeViews/.test(JSON.stringify(ad.candidate)),
    'T2 잠정 채택 기록 adopted/1.json — 잠정 · 커밋 안 함 · 수정 앞 바이트 사본 · 새 묶음 · 작업 폴더 지문 앞뒤 · 작업 폴더의 고침은 그대로', `${ad.status} · ${ad.source_before && ad.source_before.slice(0, 8)} → ${ad.source_after && ad.source_after.slice(0, 8)} · ${(ad.files || []).map(f => f.file).join()}`);
  const firm = (t2.st['옛 묶음 굳히기'] || {}).captures || {}, fixAt = (t2.st['수정기'] || {}).started;
  const firmAt = Object.values(firm).flatMap(f => f.at || []);
  check(firmAt.length === 6 && fixAt && firmAt.every(t => t < fixAt) && Object.values(firm).every(f => f.new === 2 && f.reused === 0),
    'T12 옛 녹음 시각 < 수정기 시작 — 장면 셋 × 녹음 둘(처음이라 새로 뜸)', `${firmAt.length}개 · 마지막 ${firmAt.sort().slice(-1)[0]} < ${fixAt}`);
  const fs2 = t2.st['원인 찾기'] || {};
  const findFile = fs2.file, fj = readJson(findFile || '') || {};
  const md = fs.existsSync(path.join(path.dirname(t2.file || ''), 'record.md')) ? fs.readFileSync(path.join(path.dirname(t2.file), 'record.md'), 'utf8') : '';
  check(!fs2.reused && fj.pick && /computeViews/.test(fj.pick.function) && /잠정 채택/.test(md) && /추정 거짓 채택률/.test(md) && /\| 동시성 관문 \| 됨 \|/.test(md),
    'T2 표본 판을 띄워 원인 찾기(1위 computeViews) · 사람이 읽는 record.md(끝 판정 · 추정 거짓 채택률 · 단계 표)', `${fj.pick && fj.pick.function} · md ${md.length}자`);
  const g2 = t2.st['동시성 관문'] || {};
  check(g2.kind === 'na' && g2.ok === true && (ad.concurrency || {}).kind === 'na' && !(g2.units || []).length,
    'T9 F1(view.cpp — 여러 스레드 경로 아님 · 동기화 낱말 없음) → 동시성 관문 「해당 없음」 · TSAN 을 안 돌림', `${g2.kind} · ${g2.summary}`);
  if (!findFile) return;

  // 이어 바퀴 — T2 가 채택한 묶음을 옛 것으로(작업 폴더 w1 그대로) · 옛 녹음은 결과 같음 때 뜬 하나를 다시 쓰고 하나만 더
  //   여기부터 칸마다 want(<칸>) — --pick 으로 고른 칸만(준비 · T2 · 커밋 0 은 늘)
  if (want('이어')) {
    const newB = ad.bundles && ad.bundles.new.dir;
    const t2b = round(['--scene', 'dense', '--work', w1, '--old', newB, '--find', findFile], { fix: path.join(FIXES, 'F7.json') });
    const firm2 = (t2b.st['옛 묶음 굳히기'] || {}).captures || {};
    const w1h = hashOf(w1);
    check(['adopted', 'rejected', 'undecided'].includes(t2b.kind) && Object.values(firm2).length === 3 && Object.values(firm2).every(f => f.reused === 1 && f.new === 1) && (t2b.kind === 'adopted' ? w1h !== ad.source_after : w1h === ad.source_after),
      '이어 바퀴(F1 채택 묶음 + F7) — 옛 묶음 굳히기가 장면마다 1개 다시 씀 · 1개 새로 · 작업 폴더가 판정대로(채택이면 고침 · 아니면 F1 상태)', `${brief(t2b)} · ${Object.entries(firm2).map(([n, f]) => `${n} ${f.reused}/${f.new}`).join(' · ')}`);
  }
  const nAd = adoptedCount();

  // 기각 · 막힘 · 미결 — 작업 폴더가 원본 바이트로 돌아오고 채택 기록이 안 늘어남
  const back = (id, args, want, text, more = () => true) => {
    const w = work();
    const x = round(['--scene', 'dense', '--work', w, '--old', slow, '--find', findFile, ...args], { fix: path.join(FIXES, `${id}.json`) });
    const restored = hashOf(w) === pristine;
    check(x.r.status === want.code && x.kind === want.kind && (!want.cause || x.cause === want.cause) && restored && adoptedCount() === nAd && more(x), text, `${brief(x)} · 원본 바이트 ${restored ? '예' : '아니오'}`);
    return x;
  };
  // T9 진짜 TSAN 칸 — 환경(WSL · 확인용 경고)부터 본다. 안 서면 그 칸만 「미검증」(정확한 오류 문구)
  const TS = require('./lib/tsan');
  let tsanWhy = null;
  if (want('T9')) {
    const probe = await TS.runCheck({ dir: path.join(OUT, 'tsan-probe') });
    const probeWarn = probe.check ? TS.warningsOf(probe.check.text).find(l => l.startsWith(TS.CHECK_WARNING)) : null;
    tsanWhy = !probe.env.ok ? `TSAN 환경이 안 섬 — ${probe.env.why}` : !probeWarn ? `확인용 프로그램에서 경고가 안 남(끝 코드 ${probe.check.code})` : null;
    if (tsanWhy) unverifiedCell('T9 F5(view.cpp + send.cpp atomic 을 보통 정수로) → 속도 비교는 넘고 TSAN 경합으로 기각', tsanWhy);
    else {
      back('F5', [], { code: EXIT.ok, kind: 'rejected', cause: 'tsanRace' }, 'T9 F5(view.cpp + send.cpp atomic 을 보통 정수로) → 속도 비교는 넘고(빨라짐) TSAN 경합으로 기각 · 원복 · 기록에 확인용 경고 · 본 검사 경고 줄 · 실행량',
        x => {
          const g = x.st['동시성 관문'] || {}, ts = x.j.tsan || {};
          return x.st['교대 비교'] && x.st['교대 비교'].ok === true && g.kind === 'race' && /^WARNING: ThreadSanitizer: data race/.test(g.check_warning || '')
            && (ts.warnings || []).length >= 1 && (ts.warnings || []).every(w => /^WARNING: ThreadSanitizer: /.test(w.line))
            && (ts.runs || []).length === 3 && ts.runs.every(r => r.coverage && r.coverage.progress.value === r.coverage.progress.expected && r.coverage.units.length >= 2 && r.coverage.units.every(u => u.value > 0))
            && ts.build && ts.build.source === ts.build.now && /^[0-9a-f]{64}$/.test(ts.build.exe_sha256 || '');
        });
    }
  }
  if (want('T3')) back('F2', [], { code: EXIT.ok, kind: 'rejected', cause: 'noDiff' }, 'T3 F2(줄 수 그대로) → 차이 없음 기각 · 원복');
  if (want('T4')) back('F3', [], { code: EXIT.ok, kind: 'rejected', cause: 'slower' }, 'T4 F3(일을 두 번) → 느려짐 기각 · 원복');
  if (want('T5')) for (const id of ['F4a', 'F4b', 'F4c', 'F4d']) {
    back(id, [], { code: EXIT.blocked, kind: 'blocked', cause: 'different' }, `T5 ${id} → 결과 같음에서 막힘 종료 1 · 원복 · 비교 판 0${id === 'F4d' ? ' · churn 녹음에서 걸림(dense · sparse 는 같음)' : ''}`,
      x => !x.steps.includes('교대 비교') && !x.j.compare
        && (id !== 'F4d' || ((x.st['결과 같음'] || {}).scenes || []).map(s => `${s.scene}:${s.kind}`).join() === 'dense:same,sparse:same,churn:different'));
  }
  const mv = (fj.candidates || []).find(c => /moveEntities/.test(c.function));
  if (want('T7')) back('F6', mv ? ['--rank', String(mv.rank)] : [], { code: EXIT.ok, kind: 'rejected', cause: 'rejected' }, `T7 F6(이동 격자) → dense 빨라짐인데 churn 에서 느려짐 → 기각 · 원복${mv ? ` · 후보 ${mv.rank}위 moveEntities` : ' · moveEntities 후보 없음 — 1위로'}`,
    x => x.j.compare && x.j.compare.fixed.verdict.kind === 'faster' && /churn/.test(x.why || '') && (x.j.compare.others || []).some(o => o.scene === 'churn' && o.verdict.kind === 'rejected'));
  if (want('T11')) for (const id of ['F8', 'F10']) {
    back(id, [], { code: EXIT.blocked, kind: 'blocked', cause: 'outOfScope' }, `T11 ${id}(core/world.cpp) → 범위 밖 막힘 종료 1 · 원복 · 빌드 안 함`,
      x => !x.steps.includes('빌드') && (x.j.files || []).some(f => f.file === 'core/world.cpp' && f.class === 'deny'));
  }
  if (want('T16')) back('F9', [], { code: EXIT.ok, kind: 'rejected', cause: 'secondarySlower' }, 'T16 F9(판정 지표는 줄고 busy_ms 는 늘어남) → 보조 지표 느려짐 기각 · 원복');

  // T9 확인용 바꿔치기 — 경합 없는 확인용(atomic)으로 F5 를 돌리면 관문은 「미검증」 → 채택은 진행하고 기록에 「동시성 미검증」(플랜 4.7 표)
  //   통과 대조 — 원본에 send.cpp 주석 한 줄(여러 스레드 경로라 관문이 돎) → 확인용 경고 있음 · 경고 0건 · 넷을 채움 → 통과(경합 칸의 반대 방향)
  if (!want('T9')) {
    // --pick 에 T9 가 없음
  } else if (tsanWhy) {
    unverifiedCell('T9 확인용 프로그램을 경합 없는 것으로 바꿔치기 → 관문 「미검증」 · 채택하고 기록에 「동시성 미검증」', tsanWhy);
    unverifiedCell('T9 통과 대조 — 원본 + send.cpp 주석 한 줄 → TSAN 통과', tsanWhy);
  } else {
    const free = path.join(OUT, 'race_free.cpp');
    fs.writeFileSync(free, '#include <atomic>\n#include <cstdio>\n#include <thread>\nstd::atomic<int> g{0};\nvoid bump() { for (int i = 0; i < 100000; ++i) ++g; }\nint main() { std::thread a(bump), b(bump); a.join(); b.join(); std::printf("race_free %d\\n", g.load()); return 0; }\n');
    const ws = work();
    const sw = round(['--scene', 'dense', '--work', ws, '--old', slow, '--find', findFile, '--tsan-check', free], { fix: path.join(FIXES, 'F5.json') });
    const g = sw.st['동시성 관문'] || {}, ads = readJson(sw.j.adopted || '') || {};
    check(sw.r.status === EXIT.ok && sw.kind === 'adopted' && g.kind === 'unverified' && g.ok === true && /확인용 프로그램에서/.test(g.summary || '') && (ads.concurrency || {}).label === '동시성 미검증'
      && (sw.j.final || {}).concurrency === '동시성 미검증' && hashOf(ws) !== pristine,
      'T9 확인용 프로그램을 경합 없는 것(atomic)으로 바꿔치기 → 관문 「미검증」 · F5 는 채택하고 기록(adopted · 끝 판정)에 「동시성 미검증」', `${brief(sw)} · ${g.summary}`);
    const wp = work();
    fs.appendFileSync(path.join(wp, 'game', 'send.cpp'), '// 통과 대조 — 주석 한 줄\r\n');
    const bp = path.join(OUT, 'tsan-pass-before');
    fs.cpSync(path.join(RR, 'work'), bp, { recursive: true });
    const ta = require('./adapters/target').create({ runRoot: path.join(OUT, 'tsan-pass') });
    const gp = await TS.runGate({ a: ta, files: [{ file: 'game/send.cpp', change: '바뀜' }], beforeDir: bp, workDir: wp, scenes: ['dense', 'sparse', 'churn'], dir: path.join(OUT, 'tsan-pass', 'gate') });
    check(gp.kind === 'pass' && gp.check_warning && (gp.runs || []).length === 3 && gp.runs.every(r => r.code === 0 && !r.warnings.length && r.coverage.units.every(u => u.value > 0)),
      'T9 통과 대조 — 원본 + send.cpp 주석 한 줄 → 확인용 경고 있음 · 세 장면 경고 0건 · 틱 완주 · 실행량 > 0 → 통과', `${gp.kind} — ${gp.why}`);
  }

  // T6 — compare 를 enforce · 판마다 가짜 PC 값 · 옛 판 하나 튐(seq 3 = 첫 쌍 두 번째 시도의 옛 판)
  if (want('T6')) {
    const R6 = path.join(OUT, 'round-t6');
    fs.mkdirSync(path.join(R6, 'n'), { recursive: true });
    fs.copyFileSync(NF, path.join(R6, 'n', 'noise.json'));
    const pc6 = path.join(R6, 'fake-pc.json');
    fs.writeFileSync(pc6, JSON.stringify({ runs: { 'old:0:1': { before: { idle: 5 } }, 'new:1:1': { before: { uptime: 30 } }, 'old:2:1': { after: { cooldown: 3 } }, 'new:3:1': { before: { power: '균형 조정' } } } }));
    const c6 = (name, extra) => {
      const r = perf(['compare', '--adapter', 'target', '--scene', 'dense', '--old', slow, '--new', slow, '--run-root', path.join(R6, name), '--noise', path.join(R6, 'n', 'noise.json'), '--fake-pc', pc6, ...extra]);
      const j = readJson(resultOf(r) || '') || {}, f = j.fixed || {};
      return { r, j, f, B: f.batches || [], L: (f.batches || []).flatMap(b => b.launches || []) };
    };
    const e6 = c6('enforce', ['--gate', 'enforce', '--set', RSET + ',spike_seq=3,spike_pct=20']);
    const why6 = [...new Set(e6.L.filter(l => l.contaminated).flatMap(l => l.contam))].sort();
    const s3 = e6.L.find(l => l.seq === 3) || {};
    const drift6 = /기준판 이탈\(묶음 안\)/.test((e6.B[0] || {}).discarded || '');
    check(e6.r.status === EXIT.ok && JSON.stringify(why6) === JSON.stringify(['cooldown', 'idle', 'power', 'uptime']) && drift6 && s3.role === 'old' && e6.B.length === 2 && !e6.B[1].discarded && e6.j.final,
      'T6 enforce — 버림 까닭 다섯: 유휴 5% · 가동 30시간 · 잔열 14번 · 전원 다름(쌍 버림 → 같은 자리 다시) + 옛 판 하나 튐(묶음 버림 → 다시)', `${e6.r.status} · ${why6.join(',')} · 튐 판 3 = ${s3.role} ${s3.p} · 묶음 ${e6.B.length} · ${e6.j.final && e6.j.final.label}`);
    const r6 = c6('record', ['--gate', 'record', '--set', RSET]);
    const first = r6.L[0] || {}, env0 = readJson(path.join(first.run_dir || '', 'env.json')) || {};
    check(r6.r.status === EXIT.ok && r6.L.length === 8 && r6.L.every(l => !l.contaminated && l.attempt === 1) && ((env0.gate || {}).would_fail || []).includes('idle'),
      'T6 대조 — 같은 가짜 PC 값을 record 로 → 판 8개 · 버린 쌍 0 · 어긴 것(idle 등)은 판 기록에 적기만', `${r6.r.status} · 판 ${r6.L.length} · 첫 판 어김 ${((env0.gate || {}).would_fail || []).join(',')}`);
  }


  // T8 — 장시간 판 · 확정(조각 13 · 4.6). 판 묶음 RL 에 잠정 채택을 쌓고 confirm 으로 가린다. 작업 폴더는 원본 사본 하나(채택 기록의 작업 폴더가 하나여야 확정이 돈다)
  //   ① F1 · F7 을 커밋 인자를 켜고 잠정 채택 → 커밋 0 → 확정: 옛 것(원본)을 구간마다 −50KB 줄게 꾸며(옛 값 0 바닥) F7 이 ⑴ 로 빠지고 F1 만 확정 · 지문 대조
  //   ② F1 확정 위에 F7b → ⑵ 로 빠짐(모두 빠짐 · 작업 폴더 = F1) · ③ F1 확정 위에 F7c → 확정(첫 틱에 차고 멈추는 보관함)
  if (want('T8')) {
    const RL = path.join(OUT, 'round-long');
    const wl = path.join(RL, 'work');
    fs.cpSync(path.join(RR, 'work'), wl, { recursive: true });
    const lround = (old, id) => round(['--scene', 'dense', '--work', wl, '--old', old, '--find', findFile, '--commit-on-adopt'], { fix: path.join(FIXES, `${id}.json`) }, { rr: RL });
    const confirm = (extra = []) => {
      const r = perf(['confirm', '--adapter', 'target', '--run-root', RL, '--fake-pc', good, '--commit-on-adopt', ...extra]);
      const file = resultOf(r);
      return { r, file, j: readJson(file || '') || {} };
    };
    const adOf = n => readJson(path.join(RL, 'adopted', `${n}.json`)) || {};
    const vk = c => (c.j.attempts || []).map(t => t.verdict.kind).join(' → ');
    const cbrief = c => `종료 ${c.r.status} · ${(c.j.final || {}).label || lastLine(c.r.stderr) || lastLine(c.r.stdout)}${(c.j.final || {}).why ? ' — ' + String(c.j.final.why).slice(0, 160) : ''} · 판정 ${vk(c) || '-'}`;
    const KB = 1024;
    const l1 = lround(slow, 'F1');
    const a1 = adOf(1);
    const l2 = a1.bundles ? lround(a1.bundles.new.dir, 'F7') : null;
    const a2 = adOf(2);
    check(l1.kind === 'adopted' && l2 && l2.kind === 'adopted' && [a1, a2].every(x => x.status === 'provisional' && x.commit && x.commit.requested === true && x.commit.done === false && x.work_dir === wl)
      && git(['rev-parse', 'HEAD']) === head0,
      'T8 커밋 인자(--commit-on-adopt)를 켜고 F1 · F7 을 잠정 채택 → 둘 다 잠정 · 커밋 안 함 · 리포 HEAD 그대로(장시간 판 전에는 커밋 0)', `${brief(l1)} / ${l2 ? brief(l2) : '-'} · ${a1.status} · ${a2.status}`);
    if (a1.status === 'provisional' && a2.status === 'provisional') {
      const c1 = confirm(['--set', 'old_mem_slope_kb=-50']);
      const t1 = (c1.j.attempts || [])[0] || {}, t2 = (c1.j.attempts || [])[1] || {};
      const os = (c1.j.old_run || {}).samples || [];
      check(c1.r.status === EXIT.ok && (c1.j.final || {}).kind === 'confirmed' && vk(c1) === 'total → pass' && JSON.stringify(c1.j.removed) === '[2]' && JSON.stringify(c1.j.confirmed) === '[1]'
        && adOf(2).status === 'removed' && adOf(1).status === 'confirmed'
        && c1.j.bundle && c1.j.bundle.hash === a1.bundles.new.hash && c1.j.work_hash === a1.source_after && hashOf(wl) === a1.source_after,
        'T8 [F1, F7] 확정 → F7 이 ⑴ 총량으로 빠지고 다시 돌아 F1 만 확정 — 작업 폴더 지문 · 뒤 실행 묶음 · 채택 기록이 F1 까지인 판과 같음', `${cbrief(c1)} · F7 뒤쪽 증가 ${t1.verdict ? (t1.verdict.new.L / KB).toFixed(0) : '-'}KB`);
      check(os.length === 6 && os.slice(1).every((x, i) => x - os[i] === -50 * KB) && t2.verdict && t2.verdict.kind === 'pass' && t2.verdict.old.L < 0 && t2.verdict.old.L_floor === 0 && t2.verdict.new.L === 0,
        'T8 옛 것이 뒤쪽에서 줄어드는 판(구간마다 −50KB) + 평평한 새 것(F1) → 통과(옛 L 을 0 으로 침)', `옛 표본 ${os.map(x => (x / KB).toFixed(0)).join(' · ')}KB · ${t2.verdict ? t2.verdict.why : '-'}`);
      check(c1.j.commit && c1.j.commit.requested === true && c1.j.commit.done === false && /저장소 뿌리가 아님/.test(c1.j.commit.why || '') && git(['rev-parse', 'HEAD']) === head0,
        'T8 확정 때 커밋 인자가 듣되 작업 폴더가 저장소 뿌리가 아니면(리포 안 무시된 폴더 — git 이 바깥 리포를 찾음) 커밋 안 함 — 리포 HEAD 그대로(「git 저장소가 아님」 갈래는 selftest 반복 · 장시간)', `${c1.j.commit ? c1.j.commit.why : '-'}`);
      const l3 = lround(a1.bundles.new.dir, 'F7b');
      const c2 = l3.kind === 'adopted' ? confirm() : null;
      const v2 = c2 && ((c2.j.attempts || [])[0] || {}).verdict;
      check(l3.kind === 'adopted' && c2 && c2.r.status === EXIT.ok && (c2.j.final || {}).kind === 'allRemoved' && v2 && v2.kind === 'persist' && v2.total.ok === true && adOf(3).status === 'removed' && hashOf(wl) === a1.source_after,
        'T8 F1 확정 위에 F7b(조금씩 고르게 샘) → ⑴ 은 넘고 ⑵ 지속성에서 빠짐 · 작업 폴더 = F1', `${brief(l3)} · ${c2 ? cbrief(c2) : '-'}`);
      const l4 = lround(a1.bundles.new.dir, 'F7c');
      const c3 = l4.kind === 'adopted' ? confirm() : null;
      const t3 = c3 && ((c3.j.attempts || [])[0] || {}), ns3 = (t3 && t3.samples) || [], os3 = (c3 && (c3.j.old_run || {}).samples) || [];
      check(l4.kind === 'adopted' && c3 && c3.r.status === EXIT.ok && (c3.j.final || {}).kind === 'confirmed' && vk(c3) === 'pass' && adOf(4).status === 'confirmed' && ns3[0] - os3[0] > 1024 * KB && ns3.slice(2).every(x => x === ns3[2]),
        'T8 F1 확정 위에 F7c(묶음 보관함 — 첫 틱에 차고 멈춤) → 장시간 판 통과 · 확정', `${brief(l4)} · ${c3 ? cbrief(c3) : '-'} · 첫 표본 +${ns3.length ? ((ns3[0] - os3[0]) / KB).toFixed(0) : '-'}KB`);
    }
  }

  const head1 = git(['rev-parse', 'HEAD']), st1 = git(['status', '--short']);
  check(head0 && head0 === head1 && st0 === st1, '커밋 0 — 한 바퀴들 앞뒤로 HEAD · git status 가 같음(잠정 채택은 판 묶음 안 adopted/ 에만)', `${head0.slice(0, 7)} → ${head1.slice(0, 7)} · status ${st0 === st1 ? '같음' : '다름'}`);
});

// ── 한 바퀴 대본(조각 11 T18 · T16) — 대본 연결부로 같은 실행기가 끝까지 도나(몸통이 표적을 모름). 표적 묶음보다 빨라 일부러 틀리기도 여기서 돌린다
//   채택 → 이어 바퀴(채택한 묶음이 옛 것 · 녹음 하나만 더) → 기각(느려짐) · 필수 조건만 어긴 새 것 셋(처리량 · 손실 · 지연) → 기각 · 머리에 여러 스레드 경로(tsan: null) → 미검증 채택
//   기각 · 미결은 작업 폴더가 옛 대본 바이트 · 몸통(perf.js · lib/)에 서버 · 지표 이름 0건 · 커밋 0
section('한 바퀴 대본', async () => {
  const { dirHash } = require('./lib/srchash');
  const REPO = repoRoot();
  const git = a => (spawnSync('git', a, { cwd: REPO, encoding: 'utf8', windowsHide: true }).stdout || '').trim();
  const head0 = git(['rev-parse', 'HEAD']), st0 = git(['status', '--short']);
  const RS = path.join(OUT, 'round-scripted');
  const bin = path.join(OUT, 'round-s-bin');
  fs.mkdirSync(bin, { recursive: true });
  fs.writeFileSync(path.join(bin, 'claude.exe'), ''); fs.writeFileSync(path.join(bin, 'codex.exe'), '');
  const good = path.join(OUT, 'fake-pc-round-s-good.json');
  fs.writeFileSync(good, '{}');
  let nPlan = 0;
  const fakeEnv = plan => {
    const f = path.join(OUT, `round-s-plan-${++nPlan}.json`);
    fs.writeFileSync(f, JSON.stringify(Object.assign({ root: REPO, log: path.join(OUT, `round-s-ai-${nPlan}.log`), fix: null }, plan)));
    return { PATH: bin + path.delimiter + process.env.PATH, PIPELINE_CODEX: '', FAKE_PERF_PLAN: f, NODE_OPTIONS: `-r ${path.join(TOOL, 'selftest-fake.js').split(path.sep).join('/')}` };
  };
  const base = readJson(path.join(SCRIPTS, 't15-noise.json'));
  const sw = path.join(RS, 'work0');
  fs.mkdirSync(sw, { recursive: true });
  fs.writeFileSync(path.join(sw, 'script.json'), JSON.stringify(base, null, 2));
  const bs = perf(['build', '--adapter', SCRIPTED, '--run-root', RS, '--work', sw]);
  const oldS = resultOf(bs) && path.dirname(resultOf(bs));
  if (!oldS) { check(false, '대본 준비 — 옛 대본 묶음', lastLine(bs.stderr)); return; }
  const NFS = path.join(RS, 'noise.json');
  const nss = ['a', 'b'].map(sc => perf(['noise', '--adapter', SCRIPTED, '--scene', sc, '--bundle', oldS, '--run-root', RS, '--noise', NFS, '--fake-pc', good]));
  check(nss.every(n => n.status === EXIT.ok), '대본 준비 — 옛 대본 묶음 · 장면 둘(a · b) 흔들림 표본', nss.map(n => n.status).join(' · '));
  const sFind = path.join(RS, 'find.json');
  const sc1 = { rank: 1, function: 'scripted!cost', phase: null, share: 0.5, self_share: 0.5, file: 'script.json', line: 1, caller: null, caller_file: null, caller_line: null, line_verified: false };
  fs.writeFileSync(sFind, JSON.stringify({ kind: 'ok', label: '후보 있음', pick: sc1, candidates: [sc1] }));
  const sHash = (readJson(path.join(oldS, 'bundle.json')) || {}).source;
  let nS = 0;
  // 한 바퀴 — 옛 대본 사본(또는 받은 작업 폴더)에서, 가짜 AI 가 고친 대본을 써 넣는다
  const sround = (patch, { work = null, old = oldS, extra = [] } = {}) => {
    const w = work || path.join(RS, `work-${++nS}`);
    if (!work) fs.cpSync(sw, w, { recursive: true });
    const s = JSON.parse(JSON.stringify(base));
    patch(s.defaults);
    s.defaults.primary = { base: s.defaults.primary.base };   // 새 대본은 판정 지표 흔들림 없이 — 새 판 넷의 폭이 표본 최대 폭을 우연히 넘는 「새 것만 흔들림」을 피함(옛 대본은 그대로 흔들림)
    const r = perf(['round', '--adapter', SCRIPTED, '--scene', 'a', '--work', w, '--old', old, '--find', sFind, '--run-root', RS, '--noise', NFS, '--fake-pc', good, ...extra],
      fakeEnv({ write: [['script.json', JSON.stringify(s, null, 2)]] }));
    const file = resultOf(r), j = readJson(file || '') || {};
    const st = {};
    for (const x of j.steps || []) st[x.step] = x;
    return { r, j, st, w, h: dirHash(w).hash, steps: (j.steps || []).map(x => x.step), kind: j.final && j.final.kind, cause: j.final && j.final.cause, label: j.final && j.final.label, why: j.final && j.final.why };
  };
  const brief = x => `종료 ${x.r.status} · ${x.label || '-'}${x.why ? ' — ' + String(x.why).slice(0, 160) : ''} · 단계 ${x.steps.length} · 작업 폴더 ${x.h === sHash ? '원본' : '고친 것'}${x.j.final ? '' : ' · ' + (lastLine(x.r.stderr) || lastLine(x.r.stdout))}`;
  const want = (x, code, kind, cause) => x.r.status === code && x.kind === kind && (!cause || x.cause === cause);

  const sa = sround(d => { d.primary.base = 900; });
  const ad = readJson(sa.j.adopted || '') || {};
  check(want(sa, EXIT.ok, 'adopted') && sa.h !== sHash && ad.adapter === 'scripted' && ad.status === 'provisional' && ad.commit && ad.commit.done === false && ad.source_after === sa.h,
    'T18 대본 — 판정 지표 10% 낮춘 대본 → 잠정 채택(다른 장면 b 도 지지 않음) · 고친 대본이 작업 폴더에 남음 · adopted/<n>.json(연결부 scripted · 커밋 안 함)', brief(sa));
  const firm1 = (sa.st['옛 묶음 굳히기'] || {}).captures || {};
  const sc = ad.bundles && ad.bundles.new.dir;
  const sb = sround(d => { d.primary.base = 810; }, { work: sa.w, old: sc });
  const firm2 = (sb.st['옛 묶음 굳히기'] || {}).captures || {};
  check(want(sb, EXIT.ok, 'adopted') && Object.values(firm1).every(f => f.reused === 0 && f.new === 2) && Object.keys(firm2).length === 2 && Object.values(firm2).every(f => f.reused === 1 && f.new === 1),
    '이어 바퀴 — 채택한 묶음을 옛 것으로 · 옛 묶음 굳히기가 장면마다 결과 같음 때 뜬 녹음 1개를 다시 쓰고 1개만 새로(처음 바퀴는 새로 2)', `${brief(sb)} · ${Object.entries(firm2).map(([n, f]) => `${n} ${f.reused}/${f.new}`).join(' · ')}`);
  const sr = sround(d => { d.primary.base = 1100; });
  check(want(sr, EXIT.ok, 'rejected', 'slower') && sr.h === sHash && sr.st['되돌림'] && sr.st['되돌림'].ok === true, 'T18 대본 — 판정 지표 10% 높인 대본 → 느려짐 기각 · 작업 폴더를 옛 대본 바이트로 되돌림', brief(sr));
  for (const [name, key, val] of [['처리량만 낮은', 'throughput', { value: 90, limit: 100, ok: false }], ['손실이 난', 'loss', { value: 3, limit: 0, ok: false }], ['지연이 한도를 넘은', 'latency', { value: 80, limit: 50, ok: false }]]) {
    const x = sround(d => { d.primary.base = 900; d.required[key] = val; });
    check(want(x, EXIT.ok, 'rejected', 'newFailed') && x.h === sHash, `T16 대본 — 판정 지표는 빨라졌어도 ${name} 새 것 → 「새 것이 못 버팀」 기각 · 원복`, brief(x));
  }
  // 다시 쓴 원인 찾기 결과의 갈래 — 계측 불일치면 수정기를 안 부르고 멈춤(5) · 후보 없음이면 0 · 작업 폴더는 그대로
  for (const [kind, code, rk] of [['mismatch', EXIT.stopped, 'stopped'], ['noCandidate', EXIT.ok, 'noCandidate']]) {
    const ff = path.join(RS, `find-${kind}.json`);
    fs.writeFileSync(ff, JSON.stringify({ kind, label: kind, why: '꾸민 결과', pick: null, candidates: [] }));
    const w = path.join(RS, `work-${kind}`);
    fs.cpSync(sw, w, { recursive: true });
    const r = perf(['round', '--adapter', SCRIPTED, '--scene', 'a', '--work', w, '--old', oldS, '--find', ff, '--run-root', RS, '--noise', NFS, '--fake-pc', good], fakeEnv({ write: [['script.json', '{}']] }));
    const j = readJson(resultOf(r) || '') || {}, steps = (j.steps || []).map(x => x.step);
    check(r.status === code && j.final && j.final.kind === rk && !steps.includes('수정기') && dirHash(w).hash === sHash,
      `다시 쓴 원인 찾기 결과가 ${kind} → ${rk === 'stopped' ? '멈춤 종료 5' : '고칠 후보 없음 종료 0'} · 수정기를 안 부름 · 작업 폴더 그대로`, `${r.status} · ${j.final && j.final.label} · ${steps.join('>')}`);
  }
  const headF = path.join(RS, 'head-threaded.json');
  fs.writeFileSync(headF, JSON.stringify(Object.assign({}, base, { threadedPaths: ['script.json'] })));
  const tt = sround(d => { d.primary.base = 900; }, { extra: ['--script', headF] });
  const ttg = tt.st['동시성 관문'] || {}, tta = readJson(tt.j.adopted || '') || {};
  check(want(tt, EXIT.ok, 'adopted') && tt.h !== sHash && tt.st['교대 비교'] && tt.st['교대 비교'].ok === true && ttg.kind === 'unverified' && /TSAN 약속이 없음/.test(ttg.summary || '')
    && (tta.concurrency || {}).kind === 'unverified' && (tt.j.final || {}).concurrency === '동시성 미검증',
    '대본 머리에 여러 스레드 경로(script.json) · 연결부 tsan: null → 동시성 관문 「미검증」 → 채택은 진행하고 기록에 「동시성 미검증」 종료 0', `${brief(tt)} · ${ttg.summary}`);
  const BODY = [path.join(TOOL, 'perf.js'), ...fs.readdirSync(path.join(TOOL, 'lib')).filter(f => f.endsWith('.js')).map(f => path.join(TOOL, 'lib', f))];
  const NAMES = /work_units|busy_ms|perf_target|\b(dense|sparse|churn)\b|computeViews|\bmmo_|MMO_Zone|GameServer/;
  const hits = BODY.flatMap(f => fs.readFileSync(f, 'utf8').split(/\r?\n/).map((l, i) => (NAMES.test(l) ? `${path.basename(f)}:${i + 1}` : null)).filter(Boolean));
  check(hits.length === 0 && BODY.length >= 10, `T18 몸통(perf.js · lib/ ${BODY.length}개 파일)에 서버 · 지표 이름 0건`, hits.slice(0, 5).join(' · ') || '0건');
  const head1 = git(['rev-parse', 'HEAD']), st1 = git(['status', '--short']);
  check(head0 && head0 === head1 && st0 === st1, '커밋 0 — 대본 바퀴들 앞뒤로 HEAD · git status 가 같음', `${head0.slice(0, 7)} → ${head1.slice(0, 7)} · status ${st0 === st1 ? '같음' : '다름'}`);
});

// ── 반복(조각 13 · 8.2) — 대본 연결부로 멈출 조건마다 그것을 일으키는 판을 꾸민다. 칸마다 기록 끝줄의 멈춘 까닭이 다르고, 그 앞 줄에 반복 전체의 기대 거짓 채택 수
//   계속하는 갈래도 같이 지난다 — 결과 같음 어긋남 · 새 것만 흔들림 → 그 후보 미결 · AI 가 못 고침 3번 → 그 후보 미결 · 새 것이 못 버팀 → 기각
//   오염 2연속 · 판을 못 얻음은 한 바퀴가 「멈춤」으로 끝나는 같은 길(옛 것이 못 버팀 칸)이라 따로 꾸미지 않는다
section('반복', async () => {
  const { dirHash } = require('./lib/srchash');
  const REPO = repoRoot();
  const git = a => (spawnSync('git', a, { cwd: REPO, encoding: 'utf8', windowsHide: true }).stdout || '').trim();
  const head0 = git(['rev-parse', 'HEAD']), st0 = git(['status', '--short']);
  const RP = path.join(OUT, 'loop');
  const bin = path.join(OUT, 'loop-bin');
  fs.mkdirSync(bin, { recursive: true });
  fs.writeFileSync(path.join(bin, 'claude.exe'), ''); fs.writeFileSync(path.join(bin, 'codex.exe'), '');
  const good = path.join(OUT, 'fake-pc-loop-good.json');
  fs.writeFileSync(good, '{}');
  let nPlan = 0;
  // 가짜 AI — 부를 때마다 steps 의 다음 칸(write 면 대본을 써 넣음 · 빈 칸이면 아무것도 안 고침)
  const fakeEnv = steps => {
    const f = path.join(OUT, `loop-plan-${++nPlan}.json`);
    fs.writeFileSync(f, JSON.stringify({ root: REPO, log: path.join(OUT, `loop-ai-${nPlan}.log`), counter: path.join(OUT, `loop-count-${nPlan}.txt`), steps }));
    return { PATH: bin + path.delimiter + process.env.PATH, PIPELINE_CODEX: '', FAKE_PERF_PLAN: f, NODE_OPTIONS: `-r ${path.join(TOOL, 'selftest-fake.js').split(path.sep).join('/')}` };
  };
  const base = readJson(path.join(SCRIPTS, 't15-noise.json'));
  base.defaults.segments = Array(6).fill(8 << 20);   // 장시간 판의 구간 끝 메모리 — 평평
  const mk = (name, script) => {
    const w = path.join(RP, `work0-${name}`);
    fs.mkdirSync(w, { recursive: true });
    fs.writeFileSync(path.join(w, 'script.json'), JSON.stringify(script, null, 2));
    const b = perf(['build', '--adapter', SCRIPTED, '--run-root', RP, '--work', w]);
    return { w, dir: resultOf(b) && path.dirname(resultOf(b)), hash: dirHash(w).hash };
  };
  const O = mk('base', base);
  const OD = mk('old-die', Object.assign(JSON.parse(JSON.stringify(base)), { roles: { old: { end: 'die', exit_code: 3 } } }));   // 옛 판만 죽음(녹음 · 표본은 그대로)
  const NFS = path.join(RP, 'noise.json');
  const ns = O.dir ? ['a', 'b'].map(sc => perf(['noise', '--adapter', SCRIPTED, '--scene', sc, '--bundle', O.dir, '--run-root', RP, '--noise', NFS, '--fake-pc', good])) : [];
  check(O.dir && OD.dir && ns.length === 2 && ns.every(n => n.status === EXIT.ok), '반복 준비 — 옛 대본 묶음 둘(보통 · 옛 판만 죽음) · 장면 둘(a · b) 흔들림 표본', ns.map(n => n.status).join(' · ') || '묶음 없음');
  if (!O.dir || !OD.dir) return;
  // 새 대본 — 판정 지표 흔들림 없이(한 바퀴 대본과 같은 까닭) + 바꿀 것
  const neu = patch => { const s = JSON.parse(JSON.stringify(base)); s.defaults.primary = { base: s.defaults.primary.base }; patch(s.defaults); return { write: [['script.json', JSON.stringify(s, null, 2)]] }; };
  const C = (rank, fn, share) => ({ rank, function: fn, phase: null, share, self_share: share, file: 'script.json', line: rank, caller: null, caller_file: null, caller_line: null, line_verified: false });
  const findOf = (name, cands, kind = 'ok') => {
    const f = path.join(RP, `find-${name}.json`);
    fs.writeFileSync(f, JSON.stringify({ kind, label: kind === 'ok' ? '후보 있음' : kind, why: kind === 'ok' ? null : '꾸민 결과', pick: cands[0] || null, candidates: cands }));
    return f;
  };
  const loop = (name, { old = O, find, steps = [], extra = [] }) => {
    const w = path.join(RP, `work-${name}`);
    fs.cpSync(old.w, w, { recursive: true });
    const rr = path.join(RP, `run-${name}`);
    const r = perf(['loop', '--adapter', SCRIPTED, '--scene', 'a', '--work', w, '--old', old.dir, '--find', find, '--run-root', rr, '--noise', NFS, '--fake-pc', good, ...extra], fakeEnv(steps));
    const file = resultOf(r), j = readJson(file || '') || {};
    const md = file && fs.existsSync(path.join(path.dirname(file), 'loop.md')) ? fs.readFileSync(path.join(path.dirname(file), 'loop.md'), 'utf8').trim().split(/\r?\n/) : [];
    return { r, j, w, rr, file, last: md[md.length - 1] || '', fa: md[md.length - 2] || '', cause: j.final && j.final.cause, rounds: (j.rounds || []).map(x => `${x.candidate.function}:${x.kind}/${x.cause}`).join(' ') };
  };
  const lbrief = x => `종료 ${x.r.status} · ${x.rounds || '바퀴 0'} · ${x.last || lastLine(x.r.stderr) || lastLine(x.r.stdout)}`;
  const tail = x => /^- 멈춘 까닭: /.test(x.last) && /^- 반복 전체의 기대 거짓 채택 수: [\d.]+ \(판정 \d+번/.test(x.fa);
  const seen = [];
  const stopCell = (x, code, cause, rounds, text, more = () => true) => {
    seen.push(x.last);
    check(x.r.status === code && x.cause === cause && x.rounds === rounds && tail(x) && more(x), text, lbrief(x));
  };

  // 2% 미만 — c1 결과 다름 → 미결 · c2 새 것만 흔들림 → 미결 · 남은 c3 은 1% → 멈춤(종료 0)
  const u = loop('below', { find: findOf('below', [C(1, 'c1', 0.5), C(2, 'c2', 0.4), C(3, 'c3', 0.01)]),
    steps: [neu(d => { d.primary.base = 900; d.output = ['다른 줄']; }), neu(d => { d.primary = [900, 600, 880, 950]; })] });
  stopCell(u, EXIT.ok, 'belowShare', 'c1:blocked/different c2:undecided/newNoisy', '반복 — c1 결과 같음 어긋남 → 미결 · c2 새 것만 흔들림 → 미결 · 남은 후보 1% → 「기준 몫 미만」 멈춤 종료 0 · 작업 폴더 원본',
    x => dirHash(x.w).hash === O.hash && !x.j.confirm && Object.values(x.j.candidates || {}).filter(c => c.undecided).length === 2);
  // 연속 3기각 — c1 은 AI 가 세 번 못 고침 → 미결 · c2 느려짐 → 새 것이 못 버팀(손실) → 느려짐 → 끝이 아니라 방법 전환 → c3 느려짐 세 번 → 멈춤(종료 0)
  const r = loop('streak', { find: findOf('streak', [C(1, 'c1', 0.5), C(2, 'c2', 0.3), C(3, 'c3', 0.2)]),
    steps: [{}, {}, {}, neu(d => { d.primary.base = 1100; }), neu(d => { d.primary.base = 900; d.required.loss = { value: 3, limit: 0, ok: false }; }), neu(d => { d.primary.base = 1110; }), ...[1120, 1130, 1140].map(b => neu(d => { d.primary.base = b; }))] });
  stopCell(r, EXIT.ok, 'rejectStreak', 'c1:fixFailed/noChange c1:fixFailed/noChange c1:fixFailed/noChange c2:rejected/slower c2:rejected/newFailed c2:rejected/slower c3:rejected/slower c3:rejected/slower c3:rejected/slower',
    '반복 — c1 AI 가 세 번 못 고침 → 「3번 실패」 미결 · c2 세 번 기각 → 방법 전환 한 번 → c3 세 번 기각 → 「연속 기각(3번)」 멈춤 종료 0',
    x => (x.j.candidates['c1@script.json'] || {}).undecided === '3번 실패' && dirHash(x.w).hash === O.hash && same(x.j.switches, [{ after: 6, rounds: [4, 5, 6] }]) && /방법을 1번 바꾼 뒤에도/.test(x.last));
  // 같은 판의 지시문 아홉(fix-<n>.json prompt) — 앞 시도가 실리나 · 고친 내용은 같은 후보 것만 · 방법 전환 뒤에만 「다른 종류의 방법」
  const ps = Array.from({ length: 9 }, (_, i) => String((readJson(path.join(r.rr, `fix-${i + 1}.json`)) || {}).prompt || ''));
  const cntOf = (s, re) => (s.match(re) || []).length;
  check(same(ps.map(s => cntOf(s, /^- 바퀴 \d+ · /gm)), [0, 1, 2, 3, 4, 5, 6, 7, 8]) && same(ps.map(s => cntOf(s, /^```diff$/gm)), [0, 0, 0, 0, 1, 2, 0, 1, 2]) && same(ps.map(s => /다른 종류의 방법/.test(s)), [false, false, false, false, false, false, true, true, true])
    && ps[4].includes('1100') && !ps[6].includes('1110') && ps[7].includes('1120') && /c2 — 기각\(/.test(ps[4]),
    '반복 — 바퀴마다 지시문에 앞 시도가 하나씩 늘고(0 → 8) · 고친 내용은 같은 후보의 것만(0·0·0·0·1·2·0·1·2) · 방법 전환 뒤 셋만 「다른 종류의 방법」', ps.map(s => `${cntOf(s, /^- 바퀴 \d+ · /gm)}/${cntOf(s, /^```diff$/gm)}/${/다른 종류의 방법/.test(s) ? '전환' : '-'}`).join(' '));
  // 막는 쪽이 옮겨 감 — 빨라짐 + 연결부 알림(moved) → 채택하고 멈춤 → 끝에 확정(장시간 판 평평 → 확정)
  const m = loop('moved', { find: findOf('moved', [C(1, 'c1', 0.5)]), steps: [neu(d => { d.primary.base = 900; d.moved = '통신 스레드'; })] });
  const am = readJson(path.join(m.rr, 'adopted', '1.json')) || {};
  stopCell(m, EXIT.ok, 'moved', 'c1:adopted/faster', '반복 — 빨라짐 · 새 판 보고에 「막는 쪽이 옮겨 감」(통신 스레드) → 채택하고 멈춤 → 끝에 장시간 판 · 확정(잠정 → 확정) 종료 0',
    x => /통신 스레드/.test(x.last) && x.j.confirm && x.j.confirm.kind === 'confirmed' && am.status === 'confirmed' && dirHash(x.w).hash === am.source_after && x.j.false_adoptions.judged === 1 && x.j.false_adoptions.expected > 0);
  // 오류 멈춤 넷 — 계측 불일치(원인 찾기) 5 · 준비물 빠짐 2 · 옛 것이 못 버팀 5 · 못 읽음(새 판 보고 없음) 4
  const mm = loop('mismatch', { find: findOf('mismatch', [], 'mismatch') });
  stopCell(mm, EXIT.stopped, 'mismatch', '', '반복 — 원인 찾기 「계측 불일치」 → 멈춤 종료 5 · 수정기를 안 부름');
  const nr = loop('not-ready', { find: findOf('not-ready', [C(1, 'c1', 0.5)]), steps: [neu(d => { d.primary.base = 900; })], extra: ['--script', path.join(RP, 'no-such-script.json')] });
  stopCell(nr, EXIT.cannotStart, 'notReady', 'c1:cannotStart/notReady', '반복 — 준비물 빠짐(없는 대본) → 멈춤 종료 2');
  const of = loop('old-failed', { old: OD, find: findOf('old-failed', [C(1, 'c1', 0.5)]), steps: [neu(d => { d.primary.base = 900; })] });
  stopCell(of, EXIT.stopped, 'oldFailed', 'c1:stopped/oldFailed', '반복 — 옛 판이 죽음 → 「옛 것이 못 버팀」 멈춤 종료 5 · 작업 폴더 원본', x => dirHash(x.w).hash === OD.hash);
  const ur = loop('unreadable', { find: findOf('unreadable', [C(1, 'c1', 0.5)]), steps: [neu(d => { d.primary.base = 900; d.end = 'noreport'; })] });
  stopCell(ur, EXIT.unreadable, 'unreadable', 'c1:unreadable/unreadable', '반복 — 새 판이 보고를 안 씀 → 「못 읽음」 멈춤 종료 4 · 작업 폴더 원본', x => dirHash(x.w).hash === O.hash);
  check(seen.length === 7 && new Set(seen).size === 7 && seen.every(Boolean), '반복 — 멈춘 까닭 일곱이 기록 끝줄에서 서로 다름', seen.map(s => s.replace(/^- 멈춘 까닭: /, '').slice(0, 40)).join(' | '));
  const head1 = git(['rev-parse', 'HEAD']), st1 = git(['status', '--short']);
  check(head0 && head0 === head1 && st0 === st1, '커밋 0 — 반복 앞뒤로 HEAD · git status 가 같음', `${head0.slice(0, 7)} → ${head1.slice(0, 7)} · status ${st0 === st1 ? '같음' : '다름'}`);
});


// ── 진짜 AI 1건(조각 15 · T13) — --live 를 줄 때만 묶음에 든다. 가짜 수정기 없이 컨텐츠 공정의 AI 명령을 guard 로 감싸 표적 S1 을 고치게 한다
//   AI 명령 · 샌드박스 = Tools/Pipeline/pipeline.json 의 aiCommand(claude -p …) · sandboxCommand(codex sandbox) — lib/fix.js 가 guard.wrap 으로 부른다(PATH · 환경을 안 바꿈)
//   통과 = 잠정 채택 또는 근거 있는 기각(기각 · 막힘에 까닭이 적힘 — 아니면 작업 폴더가 원본 바이트) · 리포 추적 변화 0(HEAD · git status 앞뒤 같음) · guard 감사 통과
//   AI 가 못 섬(차단 시험 · 실행 파일 · AI 끝 코드 ≠ 0 · 시간 한도) → 「미검증」 + 정확한 오류 문구(오류 출력 마지막 줄)
if (LIVE) section('진짜 AI', async () => {
  const { dirHash } = require('./lib/srchash');
  const REPO = repoRoot();
  const git = a => (spawnSync('git', a, { cwd: REPO, encoding: 'utf8', windowsHide: true }).stdout || '').trim();
  const head0 = git(['rev-parse', 'HEAD']), st0 = git(['status', '--short']);
  const RR = path.join(OUT, 'live');
  const good = path.join(OUT, 'fake-pc-live-good.json');
  fs.writeFileSync(good, '{}');   // PC 관문은 가짜 값(남의 부하로 판이 버려지지 않게) — 이 칸이 보는 것은 AI 경로
  const b0 = perf(['build', '--adapter', 'target', '--run-root', RR]);
  const slow = resultOf(b0) && path.dirname(resultOf(b0));
  if (!slow) { check(false, '진짜 AI 준비 — 옛 묶음 빌드', lastLine(b0.stderr)); return; }
  const pristine = (readJson(path.join(slow, 'bundle.json')) || {}).source;
  const NF = path.join(RR, 'noise.json');
  const ns = ['dense', 'sparse', 'churn'].map(sc => perf(['noise', '--adapter', 'target', '--scene', sc, '--bundle', slow, '--run-root', RR, '--noise', NF, '--set', 'ticks=40,jitter_pct=1', '--fake-pc', good]));
  check(ns.every(n => n.status === EXIT.ok) && !!pristine, '진짜 AI 준비 — 옛 묶음 · 장면 셋 흔들림 표본', ns.map(n => n.status).join(' · '));
  const w = path.join(RR, 'work-live');
  fs.cpSync(path.join(RR, 'work'), w, { recursive: true });
  const t0 = Date.now();
  // AI 한 번의 한도(설정 fix.timeoutSec)에 판 · 빌드 몫을 더해 기다린다 — perf() 의 10분 한도로는 AI 가 끊긴다
  const limitMs = (require('./lib/paths').config().fix.timeoutSec + 900) * 1000;
  const x = spawnSync(process.execPath, [PERF, 'round', '--adapter', 'target', '--run-root', RR, '--fake-pc', good, '--set', 'ticks=40', '--noise', NF, '--scene', 'dense', '--work', w, '--old', slow],
    { encoding: 'utf8', env: ENV, windowsHide: true, timeout: limitMs });
  const sec = Math.round((Date.now() - t0) / 1000);
  const file = resultOf(x), j = readJson(file || '') || {};
  const st = {};
  for (const s of j.steps || []) st[s.step] = s;
  const s6 = st['수정기'] || {}, fr = readJson(s6.file || '') || {};
  const ai = fr.ai || {}, au = fr.audit || {};
  const fin = j.final || {};
  const tail = t => String(t || '').trim().split(/\r?\n/).filter(Boolean).pop() || '';
  const restored = fin.kind === 'adopted' || dirHash(w, { skip: ['fixes'] }).hash === pristine;
  const head1 = git(['rev-parse', 'HEAD']), st1 = git(['status', '--short']);
  const repoSame = head0 === head1 && st0 === st1;
  // AI 가 못 섬 — 그 칸만 미검증(정확한 문구). 리포 변화 0 은 그래도 센다
  const cant = fr.kind === 'noGuard' ? `수정기를 못 부름 — ${fr.why}`
    : fr.kind === 'failed' ? `AI 실패 — ${fr.why} · 끝 코드 ${ai.code} · 오류 출력 마지막 줄 「${tail(ai.err_tail) || tail(ai.said_tail) || '(없음)'}」`
    : !file ? `한 바퀴가 결과 파일을 안 냄(${x.error ? x.error.code : `끝 코드 ${x.status}`}) — ${lastLine(x.stderr) || lastLine(x.stdout)}` : null;
  const brief = `${sec}초 · 종료 ${x.status} · ${fin.label || '-'}${fin.why ? ' — ' + String(fin.why).slice(0, 200) : ''} · 수정기 ${fr.label || '-'} · AI ${ai.ms !== undefined ? Math.round(ai.ms / 1000) + '초' : '-'} · 고친 파일 ${(fr.files || []).map(f => f.file).join(' · ') || '없음'} · ${au.line || '감사 없음'}`;
  console.log(`  진짜 AI 한 바퀴 — ${brief}${file ? ` · 기록 ${file}` : ''}`);
  if (cant) unverifiedCell('T13 진짜 AI(claude -p · codex 샌드박스)가 표적 S1 을 고쳐 잠정 채택 또는 근거 있는 기각까지 감', cant);
  else {
    const judged = fin.kind === 'adopted' || (['rejected', 'blocked'].includes(fin.kind) && !!fin.why);
    check(judged && restored && s6.probe && !s6.probe.problem && au.line && !au.problem,
      'T13 진짜 AI(claude -p · codex 샌드박스)가 표적 S1 을 고쳐 잠정 채택 또는 근거 있는 기각까지 감 — 차단 시험 통과 · guard 감사 통과 · 채택이 아니면 작업 폴더 원본', brief);
  }
  check(repoSame, 'T13 리포 추적 변화 0 — 진짜 AI 앞뒤로 HEAD · git status 가 같음', `${head0.slice(0, 7)} → ${head1.slice(0, 7)} · status ${st0 === st1 ? '같음' : '다름'}`);
});


(async () => {
  console.log(`결과물: ${OUT}`);
  console.log(`${runs.rotationLine(RUN.rotation)} · 디스크 여유 ${RUN.gate.drive} ${RUN.gate.free_mb}MB`);
  for (const s of SECTIONS) {
    if (!matchOnly(s.name)) continue;
    console.log(`── ${s.name}`);
    try { await s.fn(); } catch (e) { check(false, `${s.name} 묶음이 도중에 죽음`, e.stack.split('\n').slice(0, 3).join(' | ')); }
  }
  RUN.end();
  console.log(`== perf_answer_test ${total - bad}/${total}${unverified ? ` · 미검증 ${unverified}` : ''}`);
  process.exitCode = bad ? 1 : 0;
})();
