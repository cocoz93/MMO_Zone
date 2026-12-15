'use strict';
// 성능 공정 정답 시험 — 프로세스를 띄우는 무거운 시험(표적 빌드 · 판). 몸통의 순수한 부분은 selftest.js
//   쓰는 법: node Tools/PerfPipeline/answer-test.js [--only <묶음 이름 일부>]    1분 안팎 · 결과물은 build-vs/perf-runs/answer-test/<시각>/
//   끝줄 = 「== perf_answer_test n/n」 · 안 맞는 칸이 있으면 종료 1
//   묶음: 측정기(조각 4) — 교대 비교(조각 7) · 정답 심은 시험 T1~T18(조각 9~) 등은 조각마다 더한다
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
