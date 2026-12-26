'use strict';
// 표적 프로그램 점검(플랜 7절 조각 2) — 빌드 경고 0 · 결정성 · --tick-ms 무관 · 세 장면의 1위 구간 = S1 · game/ 에 세는 줄 0
//   node Tools/PerfPipeline/native/check-target.js [--build] [--src DIR] [--build-dir DIR] [--out DIR]
//   --build 이면 처음부터 다시 지어 경고를 센다(이미 지은 파일은 경고를 다시 안 찍으므로 --clean-first)
//   끝줄 == target_check n/n · 잰 몫은 「몫:」 줄(perf-pipeline.json target.shares 에 옮겨 적는 값)
//   시작 전 디스크 여유가 runs.minFreeMB 아래면 「디스크 여유 부족 — …」 종료 2(lib/runs.js — 빌드 도중에 실패하지 않게)
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const { spawnSync } = require('child_process');
const { TOOL, repoRoot, runsDir, nativeBuildDir } = require('../lib/paths');

const SCENES = ['dense', 'sparse', 'churn'];
const S = { view: 'S1', move: 'S2', batch: 'S3' };   // 구간 이름 → 심은 곳
// 세는 줄 — core 의 세기 내부(g_units · count(kW…)) 나 보고 이름을 game 쪽이 건드리는 줄. std::count 는 세기가 아니다
const COUNTING = /work_units|\bg_units\b|\bunits\b|\bkW[A-Z]\w*|(?<!std::)\bcount\s*\(/;

function arg(argv, name, dflt) { const i = argv.indexOf(name); return i >= 0 && i + 1 < argv.length ? argv[i + 1] : dflt; }

function build(src, dir) {
  const gen = process.platform === 'win32' ? ['-G', 'Visual Studio 17 2022', '-A', 'x64'] : [];
  const cfg = spawnSync('cmake', ['-S', path.join(TOOL, 'native'), '-B', dir, ...gen, `-DPERF_TARGET_SRC=${src}`], { encoding: 'utf8' });
  if (cfg.status !== 0) return { ok: false, why: `구성 실패(끝 코드 ${cfg.status}) ${(cfg.stderr || '').slice(-400)}` };
  const b = spawnSync('cmake', ['--build', dir, '--config', 'Release', '--target', 'perf_target', '--clean-first'], { encoding: 'utf8', maxBuffer: 64 << 20 });
  const text = (b.stdout || '') + (b.stderr || '');
  // MSBuild 는 같은 경고를 진행 중과 끝 요약에 두 번 찍는다 — 줄 내용으로 한 번만 센다
  const warnings = [...new Set(text.split(/\r?\n/).filter(l => /\bwarning\b|경고 [A-Z]+\d+/i.test(l) && !/\b0 Warning\(s\)|경고 0개/i.test(l)).map(l => l.trim()))];
  if (b.status !== 0) return { ok: false, why: `빌드 실패(끝 코드 ${b.status}) ${text.slice(-600)}` };
  // --clean-first 는 같은 빌드 폴더의 다른 대상(perf_sampler.exe)까지 지운다(12-15 확인) — 원인 찾기(perf.js find)가 쓰는 표본 도구를 다시 지어 둔다
  if (process.platform === 'win32') {
    const s = spawnSync('cmake', ['--build', dir, '--config', 'Release', '--target', 'perf_sampler'], { encoding: 'utf8', maxBuffer: 64 << 20 });
    if (s.status !== 0) return { ok: false, why: `표본 도구 다시 짓기 실패(끝 코드 ${s.status}) ${((s.stdout || '') + (s.stderr || '')).slice(-400)}` };
  }
  const exe = process.platform === 'win32' ? path.join(dir, 'Release', 'perf_target.exe') : path.join(dir, 'perf_target');
  return { ok: true, warnings, exe };
}

function run(exe, out, extra) {
  fs.mkdirSync(out, { recursive: true });
  for (const f of ['output.txt', 'report.json']) if (fs.existsSync(path.join(out, f))) fs.rmSync(path.join(out, f));
  const r = spawnSync(exe, ['--out-dir', out, ...extra], { encoding: 'utf8' });
  const rep = path.join(out, 'report.json'), txt = path.join(out, 'output.txt');
  if (r.status !== 0 || !fs.existsSync(rep) || !fs.existsSync(txt)) return { ok: false, why: `끝 코드 ${r.status} ${(r.stderr || '').trim().slice(0, 300)}` };
  const report = JSON.parse(fs.readFileSync(rep, 'utf8'));
  const sha = crypto.createHash('sha256').update(fs.readFileSync(txt)).digest('hex');
  return { ok: true, report, sha, bytes: fs.statSync(txt).size };
}

function grepCounting(dir) {
  const hits = [];
  for (const f of fs.readdirSync(dir)) {
    if (!/\.(cpp|h)$/.test(f)) continue;
    fs.readFileSync(path.join(dir, f), 'utf8').split(/\r?\n/).forEach((l, i) => {
      const code = l.replace(/\/\/.*$/, '');   // 주석의 낱말은 세기가 아니다
      if (COUNTING.test(code)) hits.push(`${f}:${i + 1}: ${l.trim()}`);
    });
  }
  return hits;
}

function main(argv) {
  const src = path.resolve(arg(argv, '--src', path.join(TOOL, 'native', 'target')));
  const out = path.resolve(arg(argv, '--out', path.join(runsDir(), 'target-check')));
  let exe = arg(argv, '--exe', path.join(nativeBuildDir(), 'Release', process.platform === 'win32' ? 'perf_target.exe' : 'perf_target'));
  let pass = 0, total = 0;
  const check = (ok, name, detail) => { total++; if (ok) pass++; console.log(`${ok ? '[ok]   ' : '[FAIL] '}${name}${detail ? ' — ' + detail : ''}`); return ok; };

  if (argv.includes('--build')) {
    const b = build(src, path.resolve(arg(argv, '--build-dir', nativeBuildDir())));
    if (!check(b.ok, 'Release 빌드', b.ok ? '' : b.why)) return finish(pass, total);
    check(b.warnings.length === 0, '빌드 경고 0', b.warnings.slice(0, 5).join(' / '));
    exe = b.exe;
  }
  if (!check(fs.existsSync(exe), '표적 실행 파일', exe)) return finish(pass, total);

  // 결정성 — 같은 인자 두 번 · 재운 판 · 대조군(씨앗만 다름 → 달라야 한다. 같으면 이 비교가 차이를 못 보는 것)
  const a = run(exe, path.join(out, 'dense-a'), ['--scene', 'dense']);
  const b = run(exe, path.join(out, 'dense-b'), ['--scene', 'dense']);
  const t = run(exe, path.join(out, 'dense-tick'), ['--scene', 'dense', '--tick-ms', '5']);
  const c = run(exe, path.join(out, 'dense-seed2'), ['--scene', 'dense', '--seed', '2']);
  if (!check(a.ok && b.ok && t.ok && c.ok, '네 판이 끝까지 돎', [a, b, t, c].filter(x => !x.ok).map(x => x.why).join(' / '))) return finish(pass, total);
  check(a.sha === b.sha && a.report.work_units === b.report.work_units, '같은 인자 두 번 → 출력 sha256 · work_units 같음', `${a.sha.slice(0, 12)} / ${b.sha.slice(0, 12)} · ${a.report.work_units} / ${b.report.work_units}`);
  check(a.sha === t.sha && a.report.work_units === t.report.work_units, '--tick-ms 5 → 출력 · work_units 같음', `${t.sha.slice(0, 12)} · ${t.report.work_units} · wall ${a.report.wall_ms.toFixed(0)} → ${t.report.wall_ms.toFixed(0)} ms`);
  check(t.report.wall_ms - a.report.wall_ms > t.report.ticks * 5 * 0.8, '--tick-ms 5 가 실제로 재움(벽시계가 틱 × 5ms 의 80% 넘게 늚)', '');
  check(c.sha !== a.sha && c.report.work_units !== a.report.work_units, '대조군 — 씨앗이 다르면 출력 · work_units 가 다름', `${c.sha.slice(0, 12)} · ${c.report.work_units}`);

  // 시험 인자 — 보고 값만 바꾸고 출력은 그대로(플랜 6.1)
  const j = run(exe, path.join(out, 'dense-jitter'), ['--scene', 'dense', '--jitter-pct', '5', '--jitter-seed', '3', '--drift-pct', '2', '--run-index', '1', '--mem-slope-kb', '64']);
  if (check(j.ok, '시험 인자 판이 끝까지 돎', j.ok ? '' : j.why)) {
    check(j.sha === a.sha && j.report.work_units_raw === a.report.work_units_raw, '시험 인자 → 출력 · 실제 일의 양 그대로', '');
    check(j.report.work_units !== a.report.work_units && j.report.segments[0].live_bytes === a.report.segments[0].live_bytes + 64 * 1024, '시험 인자 → 보고 값(work_units · live_bytes)만 바뀜', `${a.report.work_units} → ${j.report.work_units}`);
  }

  // 장면마다 — 끝까지 돎 · 지나간 양 · 구간 합 = 전체 · 서버 시계의 1위 구간 = S1
  const shares = {};
  for (const s of SCENES) {
    const r = s === 'dense' ? a : run(exe, path.join(out, s), ['--scene', s]);
    if (!check(r.ok, `${s}: 끝까지 돎`, r.ok ? '' : r.why)) continue;
    const p = r.report;
    check(p.done && p.ticks === p.ticks_expected && p.inputs_processed === p.inputs_expected && p.lines_dropped === 0 && p.lines_written > 0 && p.lines_written === p.lines_submitted,
      `${s}: 틱 · 입력 · 줄 수가 기대값(버린 줄 0)`, `틱 ${p.ticks}/${p.ticks_expected} · 입력 ${p.inputs_processed}/${p.inputs_expected} · 줄 ${p.lines_written}/${p.lines_submitted}`);
    const sumWork = p.phases.reduce((x, q) => x + q.work, 0), sumMs = p.phases.reduce((x, q) => x + q.ms, 0);
    check(sumWork === p.work_units_raw, `${s}: 구간 work 합 = work_units`, `${sumWork} / ${p.work_units_raw}`);
    const top = [...p.phases].sort((x, y) => y.ms - x.ms)[0];
    check(top.name === 'view', `${s}: 서버 시계의 1위 구간이 S1(view)`, `1위 ${top.name} ${(100 * top.ms / sumMs).toFixed(1)}%`);
    shares[s] = {};
    for (const [ph, tag] of Object.entries(S)) {
      const q = p.phases.find(x => x.name === ph);
      shares[s][tag] = { ms: +(100 * q.ms / sumMs).toFixed(1), work: +(100 * q.work / sumWork).toFixed(1) };
    }
    check(Math.abs(p.busy_ms - p.busy_ms_coarse) <= Math.max(50, 0.1 * p.busy_ms), `${s}: busy_ms 가 거친 시계(GetThreadTimes)와 10% 안`, `${p.busy_ms.toFixed(0)} / ${p.busy_ms_coarse.toFixed(0)} ms`);
  }

  // game/ 에 세는 줄 0 — 대조군: 같은 패턴이 core/ 의 세는 줄을 실제로 잡는다
  const gameHits = grepCounting(path.join(src, 'game')), coreHits = grepCounting(path.join(src, 'core'));
  check(gameHits.length === 0, 'game/ 에 세는 줄 0건', gameHits.slice(0, 3).join(' / '));
  check(coreHits.length > 0, '대조군 — 같은 패턴이 core/ 의 세는 줄을 잡음', `${coreHits.length}건`);

  console.log('몫: ' + JSON.stringify(shares));
  return finish(pass, total);
}

function finish(pass, total) {
  console.log(`== target_check ${pass}/${total}`);
  return pass === total ? 0 : 1;
}

if (require.main === module) {
  const g = require('../lib/runs').diskGate({ what: '표적 점검' });
  if (!g.ok) { console.error(g.why); process.exitCode = 2; } else process.exitCode = main(process.argv.slice(2));
}
module.exports = { main, grepCounting, COUNTING };
