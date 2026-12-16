'use strict';
// 표본 도구 점검(플랜 7절 조각 3) — 관리자 아닌 창에서 도는 표적에 붙어 JSON · 일한 표본 1,000 이상 · 자기 몫 1위 = S1 함수 ·
//   부른 쪽과 소스 줄이 같이 나옴. --tick-ms 로 재운 판에서 기다린 표본이 따로 세어지고 1위는 그대로 S1(몫도 같은 크기)
//   node Tools/PerfPipeline/native/check-sampler.js [--build] [--build-dir DIR] [--out DIR] [--seconds 5]
//   끝줄 == sampler_check n/n. 표본 도구가 못 붙으면(끝 코드 3) 그 오류 문구를 찍고 실패 — 우회하지 않는다(플랜 8.1 ⑴)
//   시작 전 디스크 여유가 runs.minFreeMB 아래면 「디스크 여유 부족 — …」 종료 2(lib/runs.js — 빌드 도중에 실패하지 않게)
const fs = require('fs');
const path = require('path');
const { spawn, spawnSync } = require('child_process');
const { TOOL, runsDir, nativeBuildDir } = require('../lib/paths');

const S1 = 'perf_target!game::computeViews';   // 심은 곳 S1 의 함수 — 기호 이름 그대로
const S1_CALLER = 'perf_target!game::run';
const GAME_THREAD = 'perf-game';

function arg(argv, name, dflt) { const i = argv.indexOf(name); return i >= 0 && i + 1 < argv.length ? argv[i + 1] : dflt; }
const sleep = ms => new Promise(r => setTimeout(r, ms));

function build(dir) {
  const cfg = spawnSync('cmake', ['-S', path.join(TOOL, 'native'), '-B', dir, '-G', 'Visual Studio 17 2022', '-A', 'x64', `-DPERF_TARGET_SRC=${path.join(TOOL, 'native', 'target')}`], { encoding: 'utf8' });
  if (cfg.status !== 0) return { ok: false, why: `구성 실패 ${(cfg.stderr || '').slice(-300)}` };
  const b = spawnSync('cmake', ['--build', dir, '--config', 'Release'], { encoding: 'utf8', maxBuffer: 64 << 20 });
  const text = (b.stdout || '') + (b.stderr || '');
  const warnings = [...new Set(text.split(/\r?\n/).filter(l => /\bwarning\b/i.test(l) && !/\b0 Warning\(s\)/i.test(l)).map(l => l.trim()))];
  return b.status === 0 ? { ok: true, warnings } : { ok: false, why: `빌드 실패 ${text.slice(-600)}` };
}

// 무결성 수준 — Medium(S-1-16-8192) = 관리자 아닌 창 · High(S-1-16-12288) = 관리자로 띄운 창
function integrity() {
  const r = spawnSync(path.join(process.env.SystemRoot || 'C:\\Windows', 'System32', 'whoami.exe'), ['/groups'], { encoding: 'latin1' });
  const m = /S-1-16-(\d+)/.exec(r.stdout || '');
  return m ? Number(m[1]) : null;
}

// 표적을 띄우고 잠깐 기다린 뒤 표본 도구를 붙인다 — 표본이 끝나면 표적은 끝까지 두지 않고 멈춘다
async function sampleRun(dir, out, name, targetArgs, seconds) {
  const exe = path.join(dir, 'perf_target.exe'), sampler = path.join(dir, 'perf_sampler.exe');
  const runDir = path.join(out, name);
  fs.mkdirSync(runDir, { recursive: true });
  const json = path.join(runDir, 'sample.json');
  if (fs.existsSync(json)) fs.rmSync(json);
  const target = spawn(exe, ['--out-dir', runDir, ...targetArgs], { stdio: 'ignore' });
  let exited = null;
  target.on('exit', code => { exited = code; });
  await sleep(400);
  if (exited !== null) return { ok: false, why: `표적이 표본 전에 끝남(끝 코드 ${exited}) — 틱 수를 늘릴 것` };
  const r = spawnSync(sampler, [String(target.pid), String(seconds), json], { encoding: 'utf8' });
  const stillRunning = exited === null;
  if (stillRunning) target.kill();
  if (r.status !== 0) return { ok: false, why: `표본 도구 끝 코드 ${r.status} — ${(r.stderr || '').trim()}` };
  if (!stillRunning) return { ok: false, why: '표적이 표본 도중에 끝남 — 틱 수를 늘릴 것' };
  try { return { ok: true, data: JSON.parse(fs.readFileSync(json, 'utf8')), file: json }; }
  catch (e) { return { ok: false, why: `JSON 을 못 읽음 — ${e.message}` }; }
}

// 함수의 몸이 view.cpp 의 몇째 줄부터 몇째 줄까지인지 — 소스 줄이 그 안이면 맞는 줄
function bodyRange(file, sig) {
  const lines = fs.readFileSync(file, 'utf8').split(/\r?\n/);
  const start = lines.findIndex(l => l.includes(sig));
  if (start < 0) return null;
  let depth = 0, seen = false;
  for (let i = start; i < lines.length; i++) {
    for (const ch of lines[i]) { if (ch === '{') { depth++; seen = true; } else if (ch === '}') depth--; }
    if (seen && depth === 0) return [start + 1, i + 1];
  }
  return null;
}
function lineOf(file, text) { const i = fs.readFileSync(file, 'utf8').split(/\r?\n/).findIndex(l => l.includes(text)); return i < 0 ? null : i + 1; }

async function main(argv) {
  const buildDir = path.resolve(arg(argv, '--build-dir', nativeBuildDir()));
  const out = path.resolve(arg(argv, '--out', path.join(runsDir(), 'sampler-check')));
  const seconds = Number(arg(argv, '--seconds', '5'));
  const dir = path.join(buildDir, 'Release');
  let pass = 0, total = 0;
  const check = (ok, name, detail) => { total++; if (ok) pass++; console.log(`${ok ? '[ok]   ' : '[FAIL] '}${name}${detail ? ' — ' + detail : ''}`); return ok; };
  const finish = () => { console.log(`== sampler_check ${pass}/${total}`); return pass === total ? 0 : 1; };

  if (argv.includes('--build')) {
    const b = build(buildDir);
    if (!check(b.ok, 'Release 빌드(표적 · 표본 도구)', b.ok ? '' : b.why)) return finish();
    check(b.warnings.length === 0, '빌드 경고 0', b.warnings.slice(0, 5).join(' / '));
  }
  if (!check(fs.existsSync(path.join(dir, 'perf_sampler.exe')) && fs.existsSync(path.join(dir, 'perf_target.exe')), '실행 파일 둘', dir)) return finish();
  const il = integrity();
  check(il !== null && il < 12288, '관리자 아닌 창(무결성 Medium)', `S-1-16-${il}`);

  const src = path.join(TOOL, 'native', 'target', 'game');
  const viewRange = bodyRange(path.join(src, 'view.cpp'), 'void computeViews(');
  const callLine = lineOf(path.join(src, 'tick.cpp'), 'computeViews(st)');

  // 재우지 않은 판 — 틱 수는 표본 시간보다 넉넉히(한 틱 약 15ms 가정의 두 배)
  const ticks = String(Math.ceil(seconds * 1000 / 15 * 2));
  const a = await sampleRun(dir, out, 'plain', ['--scene', 'dense', '--ticks', ticks], seconds);
  let plainShare = null;
  if (check(a.ok, '재우지 않은 판에 붙어 JSON 이 나옴', a.ok ? a.file : a.why)) {
    const g = a.data.threads.find(t => t.name === GAME_THREAD);
    if (check(!!g, `게임 스레드를 이름(${GAME_THREAD})으로 찾음`, a.data.threads.map(t => `${t.name || t.tid}:${t.worked}`).join(' '))) {
      check(g.worked >= 1000, '게임 스레드의 일한 표본 1,000 이상', `${g.worked} (기다림 ${g.waited} · 실패 ${g.failed} · 스택 실패 ${g.walk_failed})`);
      const t1 = g.self[0] || {};
      plainShare = t1.share;
      check(t1.function === S1, '자기 몫 1위가 S1 함수', `${t1.function} ${(100 * t1.share).toFixed(1)}% · 2위 ${(g.self[1] || {}).function} ${(100 * ((g.self[1] || {}).share || 0)).toFixed(1)}%`);
      check(t1.caller === S1_CALLER && t1.caller_line === `tick.cpp:${callLine}`, '부른 쪽 = game::run · 부른 줄 = tick.cpp 의 computeViews 호출 줄', `${t1.caller} @ ${t1.caller_line} (기대 tick.cpp:${callLine})`);
      const m = /^view\.cpp:(\d+)$/.exec(t1.top_line || '');
      check(!!m && viewRange && +m[1] >= viewRange[0] && +m[1] <= viewRange[1] && /[\\/]game[\\/]view\.cpp$/i.test(t1.file || ''),
        '소스 줄 = view.cpp 의 computeViews 몸 안 · 파일 경로가 game/view.cpp', `${t1.top_line} (몸 ${viewRange && viewRange.join('~')}) · ${t1.file}`);
      check(g.stacks.length > 0 && g.stacks[0].stack.includes(S1), '접은 스택이 나옴(가장 잦은 스택에 S1)', (g.stacks[0] || {}).stack);
    }
  }

  // 재운 판 — 틱마다 10ms 재움. 기다린 표본이 따로 세어지고 1위 · 몫이 그대로
  const b = await sampleRun(dir, out, 'tick-ms', ['--scene', 'dense', '--ticks', String(Math.ceil(seconds * 1000 / 25 * 2)), '--tick-ms', '10'], seconds);
  if (check(b.ok, '재운 판(--tick-ms 10)에 붙어 JSON 이 나옴', b.ok ? b.file : b.why)) {
    const g = b.data.threads.find(t => t.name === GAME_THREAD);
    if (check(!!g, '재운 판에서도 게임 스레드를 찾음', '')) {
      check(g.waited > 0 && g.waited >= 0.2 * g.looks, '기다린 표본이 따로 세어짐(본 횟수의 20% 이상)', `기다림 ${g.waited}(간격 내내 ${g.waited_idle} · 대기 호출 안 ${g.waited_in_call}) / 본 횟수 ${g.looks} · 일함 ${g.worked}`);
      const t1 = g.self[0] || {};
      check(t1.function === S1, '재운 판에서도 자기 몫 1위가 S1', `${t1.function} ${(100 * (t1.share || 0)).toFixed(1)}%`);
      const ratio = plainShare ? t1.share / plainShare : 0;
      check(ratio >= 0.75 && ratio <= 1.33, '재운 판의 S1 몫이 안 재운 판과 같은 크기(0.75~1.33배)', `${(100 * (t1.share || 0)).toFixed(1)}% / ${(100 * (plainShare || 0)).toFixed(1)}% = ${ratio.toFixed(2)}배`);
    }
  }

  // 대조군 — 못 붙는 대상(시스템 프로세스 pid 4)이면 끝 코드 3 과 오류 문구. 조용히 빈 표를 내면 「못 붙음」을 못 가린다
  const deny = spawnSync(path.join(dir, 'perf_sampler.exe'), ['4', '1', path.join(out, 'deny.json')], { encoding: 'utf8' });
  check(deny.status === 3 && /OpenProcess 4 failed \d+/.test(deny.stderr || ''), '대조군 — 못 붙는 대상은 끝 코드 3 + 「OpenProcess … failed <오류>」', `${deny.status} · ${(deny.stderr || '').trim()}`);
  return finish();
}

if (require.main === module) {
  const g = require('../lib/runs').diskGate({ what: '표본 도구 점검' });
  if (!g.ok) { console.error(g.why); process.exitCode = 2; } else main(process.argv.slice(2)).then(c => { process.exitCode = c; }, e => { console.error(e); process.exitCode = 2; });
}
module.exports = { main };
