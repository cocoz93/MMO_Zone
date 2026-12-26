'use strict';
// 측정 환경 관문(플랜 4.1) — 실행기가 판 앞뒤에 직접 검사한다. enforce 면 어긴 판을 버리고(ok=false), record 면 값과 어긴 것만 적는다(ok=true)
//   판 앞: 유휴 CPU(1초씩 3번 전부 1% 미만) · 가동 시간(18시간 이하) · 전원 계획(고성능) · 업데이트 서비스(멈춤) · 잠금(이 프로세스가 쥠)
//   판 뒤: 판 도중 소스 지문 변화 · 윈도 업데이트 기록 · 위 넷 다시 · (잔열이 필요한 연결부면) 25초마다 2번 연속 2.5% 미만, 최대 14번
//   프로세스를 죽이지 않는다 — 유휴 CPU 를 못 넘으면 기다리며, 그 3초 동안 CPU 를 가장 많이 쓴 프로세스 이름을 적는다(끄는 일은 사람 몫 · 관리자 권한)
//   프로세스가 죽은 것은 여기서 버리지 않는다 — 누구 판이 죽었는지로 교대 비교 묶음이 가른다(4.5)
//   PC 값 읽기는 reader 하나로 모은다 — 진짜(realReader · PowerShell 없이 os 모듈과 powercfg · sc · wevtutil · wmic 출력의 숫자 부분) · 가짜(fakeReader — 시험 전용 --fake-pc)
//   이 파일은 서버 이름을 모른다
const fs = require('fs');
const os = require('os');
const { spawnSync } = require('child_process');
const { config } = require('./paths');
const lock = require('./lock');

const sleepReal = ms => new Promise(r => setTimeout(r, ms));
const NAMES = {
  idle: '유휴 CPU', uptime: '가동 시간', power: '전원 계획', update: '업데이트 서비스', lock: '잠금',
  source: '판 도중 소스 지문', updateLog: '판 도중 윈도 업데이트 기록', cooldown: '판 뒤 잔열',
};
// 윈도가 정한 전원 계획 GUID — 이름은 지역 말로 나오므로 GUID(숫자 부분)로 읽는다
const PLANS = {
  '8c5e7fda-e8bf-4a96-9a85-a6e23a8c635c': '고성능',
  'e9a42b02-d5df-448d-aa00-03f14749eb61': '최고 성능',
  '381b4222-f694-41f0-9685-ff5bb260df2e': '균형 조정',
  'a1841308-3541-4fab-bc81-f71556f20b4a': '절전',
};
// sc query 의 상태 번호 — 1 STOPPED · 2 START_PENDING · 3 STOP_PENDING · 4 RUNNING · 5~7 CONTINUE/PAUSE
const SERVICE_STATE = { 1: '멈춤', 2: '켜는 중', 3: '끄는 중', 4: '돎', 5: '이어 가는 중', 6: '쉬는 중으로', 7: '쉼' };

// ── 진짜 PC 값
function realReader() {
  const run = (cmd, args) => spawnSync(cmd, args, { encoding: 'latin1', windowsHide: true, timeout: 30000 });
  return {
    kind: 'real',
    // 1초 동안 전체 논리 코어의 바쁜 몫(%) — 0 이면 쉼 · 100 이면 모든 코어가 바쁨. 한 코어를 꽉 채우면 100 ÷ 코어 수만큼 오른다
    async busyPct(_ctx, _n, ms = 1000) {
      const snap = () => os.cpus().reduce((a, c) => { const t = c.times; a.idle += t.idle; a.total += t.user + t.nice + t.sys + t.idle + t.irq; return a; }, { idle: 0, total: 0 });
      const a = snap();
      await sleepReal(ms);
      const b = snap();
      return b.total > a.total ? +(100 * (1 - (b.idle - a.idle) / (b.total - a.total))).toFixed(2) : null;
    },
    uptimeHours: () => +(os.uptime() / 3600).toFixed(2),
    powerPlan() {
      if (process.platform !== 'win32') return null;
      const r = run('powercfg', ['/getactivescheme']);
      const m = /([0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12})/i.exec(r.stdout || '');
      if (r.status !== 0 || !m) return null;
      const guid = m[1].toLowerCase();
      return PLANS[guid] || `알 수 없음 ${guid}`;
    },
    updateService() {
      if (process.platform !== 'win32') return null;
      const r = run('sc', ['query', 'wuauserv']);
      const m = /:\s*(\d+)\s+(STOPPED|START_PENDING|STOP_PENDING|RUNNING|CONTINUE_PENDING|PAUSE_PENDING|PAUSED)/.exec(r.stdout || '');
      return r.status === 0 && m ? SERVICE_STATE[m[1]] || `상태 ${m[1]}` : null;
    },
    // 윈도 업데이트 기록 표식 — 시스템 로그에서 업데이트 클라이언트가 남긴 마지막 기록 번호. 판 앞뒤가 다르면 판 도중에 기록이 생긴 것. 기록이 하나도 없으면 0 · 못 읽으면 null
    updateMark() {
      if (process.platform !== 'win32') return null;
      const r = run('wevtutil', ['qe', 'System', "/q:*[System[Provider[@Name='Microsoft-Windows-WindowsUpdateClient']]]", '/c:1', '/rd:true', '/f:xml']);
      if (r.status !== 0) return null;
      const m = /<EventRecordID>(\d+)<\/EventRecordID>/.exec(r.stdout || '');
      if (m) return Number(m[1]);
      return /<Event[\s>]/.test(r.stdout || '') ? null : 0;   // 기록은 왔는데 번호를 못 뽑으면 「없음(0)」이 아니라 못 읽음
    },
    lockHeld: () => lock.holds(),
    sourceOverride: null,
    // sec 초 동안 CPU 를 가장 많이 쓴 프로세스 셋 — wmic 의 누적 시간(100ns) 두 번을 뺀다. 읽는 쪽(WmiPrvSE)도 끼어 보일 수 있다
    async topProcs(_ctx, sec = 3) {
      if (process.platform !== 'win32') return null;
      const snap = () => {
        const r = run('wmic', ['process', 'get', 'Name,ProcessId,KernelModeTime,UserModeTime', '/format:csv']);
        if (r.status !== 0) return null;
        const m = new Map();
        for (const line of (r.stdout || '').split(/\r?\n/)) {
          const c = line.trim().split(',');
          if (c.length < 5 || c[1] === 'KernelModeTime') continue;
          m.set(`${c[2]}#${c[3]}`, { name: c[2], pid: Number(c[3]), t: Number(c[1]) + Number(c[4]) });
        }
        return m;
      };
      const a = snap();
      await sleepReal(sec * 1000);
      const b = snap();
      if (!a || !b) return null;
      const cores = os.cpus().length, out = [];
      for (const [k, v] of b) {
        if (v.pid === 0) continue;   // System Idle Process
        const d = v.t - ((a.get(k) || { t: v.t }).t);
        if (d > 0) out.push({ name: v.name, pid: v.pid, cpu_pct: +(d / 1e7 / sec / cores * 100).toFixed(2) });
      }
      return out.sort((x, y) => y.cpu_pct - x.cpu_pct).slice(0, 3);
    },
  };
}

// ── 가짜 PC 값(시험 전용) — 파일 { default: {…}, seq: { "<띄운 차례>": { before: {…}, after: {…} } }, runs: { "<old|new>:<쌍 자리>:<몇 번째>": { before, after } } } 또는 대본의 gate 칸
//   runs 는 교대 비교에서 「새 판의 첫 쌍 첫 시도」처럼 고르는 열쇠(다시 재면 seq 가 밀려서) — 둘 다 있으면 runs 가 이긴다
//   값 열쇠 = idle · cooldown(읽을 때마다 하나씩 — 배열이면 n 번째, 넘치면 마지막) · uptime · power · update · update_mark · lock · top
//   source = 'changed'(판 도중 소스가 바뀐 것처럼) · 'unreadable'(못 읽은 것처럼) — 없으면 측정기가 잰 진짜 지문을 쓴다
function fakeReader(file) {
  const raw = typeof file === 'string' ? JSON.parse(fs.readFileSync(file, 'utf8')) : file;   // 파일 경로 또는 같은 꼴의 객체(자체 시험)
  const g = raw.gate || raw;
  const DEF = { idle: 0.2, cooldown: 0.5, uptime: 2, power: '고성능', update: '멈춤', update_mark: 100, lock: true, top: [{ name: 'fake.exe', pid: 1, cpu_pct: 9.9 }] };
  const val = (ctx, key) => {
    const s = (g.seq || {})[String(ctx.seq)] || {};
    const r = (g.runs || {})[`${ctx.role}:${ctx.pair}:${ctx.attempt}`] || {};
    const merged = Object.assign({}, DEF, g.default || {}, s[ctx.phase] || {}, r[ctx.phase] || {});
    return merged[key];
  };
  const pickN = (v, n) => (Array.isArray(v) ? v[Math.min(n, v.length - 1)] : v);
  return {
    kind: `fake:${typeof file === 'string' ? file : '객체'}`,
    fakeClock: true,   // 가짜 값에는 가짜 시계 — 기다림을 실제로 자지 않고 더하기만 한다(values.waited_sec)
    async busyPct(ctx, n) { return pickN(val(ctx, ctx.phase === 'after' ? 'cooldown' : 'idle'), n); },
    uptimeHours: ctx => val(ctx, 'uptime'),
    powerPlan: ctx => val(ctx, 'power'),
    updateService: ctx => val(ctx, 'update'),
    updateMark: ctx => val(ctx, 'update_mark'),
    lockHeld: ctx => val(ctx, 'lock'),
    sourceOverride(ctx) {
      const s = val(ctx, 'source');
      if (s === 'changed') return { before: { ok: true, hash: 'aaaaaaaaaaaa' }, after: { ok: true, hash: 'bbbbbbbbbbbb' } };
      if (s === 'unreadable') return { before: { ok: true, hash: 'aaaaaaaaaaaa' }, after: { ok: false, why: '지문 읽기 실패 — 가짜' } };
      return null;
    },
    async topProcs(ctx) { return val(ctx, 'top'); },
  };
}

// ── 관문
//   mode = enforce(어기면 버림) · record(적기만) · cooldown = 판 뒤 잔열을 기다리나 · sleep = 기다리기(시험은 바로 돌아오는 것을 넣는다)
//   sample = 표본 판(흔들림 표본 · 판정에 안 쓰는 판) — 가동 시간 문턱만 푼다(값은 적는다 · 플랜 4.1)
//   before(ctx) · after(ctx, { env, before }) → { phase, mode, ok, fails: [{ check, name, why }], values }
//   ctx = 판 인자 { seq, role, … } — 가짜 값을 판마다 고르는 열쇠. 진짜 읽기는 무시한다
function createGate({ mode = 'record', cooldown = false, sample = false, reader = realReader(), cfg = config().gate, sleep: sleepGiven = null, log = () => {} } = {}) {
  let waitedMs = 0;
  const sleepFn = sleepGiven || (reader.fakeClock ? async () => {} : sleepReal);
  const sleep = ms => { waitedMs += ms; return sleepFn(ms); };
  const fail = (check, why) => ({ check, name: NAMES[check], why });
  const fmt = a => a.map(x => (x === null || x === undefined ? '못 읽음' : x)).join(' · ');
  const done = (phase, values, fails) => { values.waited_sec = waitedMs / 1000; waitedMs = 0; return { phase, mode, sample, reader: reader.kind, ok: mode === 'record' || fails.length === 0, fails, values }; };

  // 기다려도 안 바뀌는 넷 — 가동 시간 · 전원 계획 · 업데이트 서비스 · 잠금
  function steady(ctx, values, fails) {
    values.uptime_hours = reader.uptimeHours(ctx);
    values.power_plan = reader.powerPlan(ctx);
    values.update_service = reader.updateService(ctx);
    values.lock_held = reader.lockHeld(ctx);
    if (!(Number.isFinite(values.uptime_hours) && values.uptime_hours <= cfg.uptimeHours)) {
      if (sample && Number.isFinite(values.uptime_hours)) values.uptime_relaxed = true;   // 표본 판 — 적기만
      else fails.push(fail('uptime', `가동 시간 ${values.uptime_hours ?? '못 읽음'}시간 — ${cfg.uptimeHours}시간 이하여야 함(재부팅)`));
    }
    if (values.power_plan !== cfg.powerPlan) fails.push(fail('power', `전원 계획 「${values.power_plan ?? '못 읽음'}」 — 「${cfg.powerPlan}」이어야 함`));
    if (values.update_service !== cfg.updateService) fails.push(fail('update', `업데이트 서비스 「${values.update_service ?? '못 읽음'}」 — 「${cfg.updateService}」이어야 함`));
    if (values.lock_held !== true) fails.push(fail('lock', 'PC 잠금을 이 공정이 쥐고 있지 않음 — 다른 측정 · 봇 테스트와 겹칠 수 있음'));
  }
  const idleBad = reads => reads.some(v => !(Number.isFinite(v) && v < cfg.idleCpuPct));

  async function before(ctx = {}) {
    const c = Object.assign({}, ctx, { phase: 'before' });
    const values = {}, fails = [];
    steady(c, values, fails);
    values.update_mark = reader.updateMark(c);
    let n = 0;
    const reads = async () => { const v = []; for (let i = 0; i < cfg.idleReads; i++) v.push(await reader.busyPct(c, n++)); return v; };
    let idle = await reads(), tries = 1;
    // 기다려서 풀릴 수 있는 것은 유휴 CPU 하나 — enforce 이고 나머지가 다 맞을 때만 기다린다. 그동안 CPU 를 가장 많이 쓴 프로세스를 적는다
    if (mode === 'enforce' && !fails.length && idleBad(idle)) {
      values.top = await reader.topProcs(c, cfg.idleReads);
      log(`관문 — 유휴 CPU ${fmt(idle)}% · 가장 많이 쓴 프로세스 ${(values.top || []).map(p => `${p.name} ${p.cpu_pct}%`).join(' · ') || '못 읽음'} — 죽이지 않고 기다림`);
      while (idleBad(idle) && tries < cfg.idleWaitMaxTries) {
        await sleep(cfg.cooldownEverySec * 1000);
        idle = await reads();
        tries++;
      }
    }
    values.idle = idle;
    values.idle_tries = tries;
    if (idleBad(idle)) fails.push(fail('idle', `유휴 CPU ${fmt(idle)}% — ${cfg.idleReads}번 모두 ${cfg.idleCpuPct}% 미만이어야 함${tries > 1 ? ` (${tries}번 기다려도 안 됨)` : ''}`));
    return done('before', values, fails);
  }

  // 판 뒤 — env = 측정기의 판 기록(소스 지문 앞뒤) · before = 판 앞 관문 결과(업데이트 기록 표식)
  async function after(ctx = {}, { env = {}, before: b = null } = {}) {
    const c = Object.assign({}, ctx, { phase: 'after' });
    const values = {}, fails = [];
    const so = reader.sourceOverride ? reader.sourceOverride(c) : null;
    const sb = so ? so.before : env.source_before, sa = so ? so.after : env.source_after;
    values.source = { before: (sb && sb.hash) || null, after: (sa && sa.hash) || null };
    if (!sb || !sa || sb.ok !== true || sa.ok !== true) fails.push(fail('source', `판 앞뒤 소스 지문을 못 읽음${sa && sa.why ? ' — ' + sa.why : ''}`));
    else if (sb.hash !== sa.hash) fails.push(fail('source', `판 도중 소스 지문이 바뀜 ${sb.hash} → ${sa.hash} — 측정 중 빌드 · 편집 금지`));
    const m0 = b && b.values ? b.values.update_mark : null, m1 = reader.updateMark(c);
    values.update_mark = { before: m0, after: m1 };
    if (!Number.isFinite(m0) || !Number.isFinite(m1)) fails.push(fail('updateLog', '판 앞뒤 윈도 업데이트 기록을 못 읽음'));
    else if (m1 !== m0) fails.push(fail('updateLog', `판 도중 윈도 업데이트 기록이 생김(기록 번호 ${m0} → ${m1})`));
    steady(c, values, fails);
    // 잔열 — 25초마다 읽어 2번 연속 2.5% 미만이면 끝, 최대 14번. 못 식으면 다음 판을 쏘면 초반이 오염된다
    if (cooldown) {
      const reads = [];
      let streak = 0;
      for (let i = 0; i < cfg.cooldownMaxReads; i++) {
        if (i) await sleep(cfg.cooldownEverySec * 1000);
        const v = await reader.busyPct(c, i);
        reads.push(v);
        streak = Number.isFinite(v) && v < cfg.cooldownPct ? streak + 1 : 0;
        if (streak >= cfg.cooldownStreak) break;
      }
      values.cooldown = reads;
      if (streak < cfg.cooldownStreak) fails.push(fail('cooldown', `판 뒤 잔열이 ${reads.length}번 읽도록 안 식음(${fmt(reads)}%) — ${cfg.cooldownStreak}번 연속 ${cfg.cooldownPct}% 미만이어야 함`));
    }
    return done('after', values, fails);
  }

  return { mode, cooldown, sample, readerKind: reader.kind, before, after };
}

// 실행기 인자 → 관문 — 연결부의 gateProfile 이 기본. --gate enforce|record 로 덮고(enforce 는 잔열 기다림까지 켠다 — 관문 시험 T6),
//   --fake-pc <파일> 이면 가짜 PC 값(시험 전용 — 기록에 reader 가 fake:<파일> 로 남는다)
function gateFromOptions(profile, opt = {}, extra = {}) {
  const p = Object.assign({}, profile);
  if (opt.gate === 'enforce') Object.assign(p, { mode: 'enforce', cooldown: true });
  else if (opt.gate === 'record') p.mode = 'record';
  else if (opt.gate !== undefined) throw new Error(`--gate 는 enforce · record 중 하나: ${opt.gate}`);
  const reader = typeof opt['fake-pc'] === 'string' ? fakeReader(opt['fake-pc']) : realReader();
  return createGate(Object.assign({ mode: p.mode, cooldown: !!p.cooldown, reader }, extra));
}

module.exports = { createGate, realReader, fakeReader, gateFromOptions, NAMES, PLANS, SERVICE_STATE };
