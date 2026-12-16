'use strict';
// 결과 폴더 돌려 쓰기 · 디스크 여유 관문(묶음 5 선행 수리)
//   까닭: 시험 도구가 시각 이름 폴더를 지우지 않고 쌓아 answer-test 만 89벌 · 3.2G 가 됐고(한 벌 약 300MB), 조각 15 중 C: 여유가 0MB 까지 떨어져 빌드가 도중에 실패했다
//   돌려 쓰기 — 도구마다 자기 결과 폴더(build-vs/perf-runs/<도구>/) 안의 시각 이름 항목을 최근 runs.keep 개만 남긴다
//     지우기 전에 셋을 본다: 부모가 정확히 <perf-runs>/<도구> 인가 · 이름이 그 도구의 시각 꼴인가 · 그 부모의 바로 아래인가
//     지우지 않는 것: 지금 도는 판(current) · 남이 도는 중인 판(.perf-run.json 의 pid 가 살아 있음) · 고정한 판(.perf-keep) · 바로 가기(심볼릭 링크 · 정션)
//   디스크 여유 — 빌드 · 시험을 시작하기 전에 그 드라이브의 여유를 보고 runs.minFreeMB 아래면 시작하지 않는다(도중에 실패하지 않게)
const fs = require('fs');
const path = require('path');
const { runsDir, repoRoot, config } = require('./paths');

const RUNNING = '.perf-run.json';   // 도는 중 표식 — { pid, at, tool }. 끝나면 지운다(죽으면 남지만 pid 가 죽었으니 끝난 판으로 본다)
const KEEP = '.perf-keep';          // 고정 표식 — 근거로 인용한 판(돌려 쓰기가 안 지움 · K 에 안 셈)
// 도구별 시각 꼴 — 이 꼴에 맞는 이름만 지운다(그 밖의 이름은 사람이 만든 것으로 보고 손대지 않는다)
const PATTERNS = {
  stamp: /^(\d{8})-(\d{6})(?:-(\d+))?$/,                         // answer-test/<시각> — lib/measure.js newRunRoot 꼴
  mutateLogs: /^logs-(\d{8})-(\d{6})(?:-(\d+))?$/,               // mutate/logs-<시각>
  mutateResult: /^result-(\d{8})-(\d{6})(?:-(\d+))?\.json$/,     // mutate/result-<시각>.json
  judgeSplit: /^judge-split-(\d{8})T(\d{6})()\.json$/,            // selftest/judge-split-<시각>.json
};

function alive(pid) {
  if (!Number.isInteger(pid) || pid <= 0) return false;
  try { process.kill(pid, 0); return true; } catch (e) { return e.code === 'EPERM'; }
}
function runningPid(dir) {
  try { const o = JSON.parse(fs.readFileSync(path.join(dir, RUNNING), 'utf8')); return alive(o.pid) ? o.pid : null; } catch { return null; }
}
const same = (a, b) => path.resolve(a).toLowerCase() === path.resolve(b).toLowerCase();

// 부모 검사 — 지울 수 있는 자리는 <perf-runs>/<도구> 바로 그 폴더뿐. 맞으면 null, 아니면 까닭
function parentProblem(parent, tool, root) {
  if (typeof tool !== 'string' || !/^[A-Za-z0-9][A-Za-z0-9._-]*$/.test(tool) || tool === '..') return `도구 이름이 이상함: ${JSON.stringify(tool)}`;
  const want = path.join(path.resolve(runsDir(root)), tool);
  if (!same(parent, want)) return `돌려 쓸 자리가 ${want} 가 아님: ${path.resolve(parent)}`;
  return null;
}

// 최근 순 열쇠 — 시각 숫자 + 같은 초의 번호(-2 · -3 …). 글자 순으로는 -10 이 -2 앞에 와서 숫자로 견준다
function keyOf(m) { return [m[1] + m[2], Number(m[3] || 1)]; }
function newerFirst(a, b) { return a.key[0] === b.key[0] ? b.key[1] - a.key[1] : (a.key[0] < b.key[0] ? 1 : -1); }

// 돌려 쓰기 — { tool, pattern(PATTERNS 의 이름이나 정규식), keep, kind: 'dir' | 'file', current, root }
//   돌려주는 것 = { ok, why, parent, removed:[이름], kept:[이름], skipped:[{ name, why }], failed:[{ name, why }] }
function rotate({ tool, pattern = 'stamp', keep = config().runs.keep, kind = 'dir', current = null, root = repoRoot() } = {}) {
  const parent = path.join(runsDir(root), String(tool));
  const out = { ok: false, why: null, parent, removed: [], kept: [], skipped: [], failed: [] };
  const bad = parentProblem(parent, tool, root);
  if (bad) return Object.assign(out, { why: bad });
  if (!Number.isInteger(keep) || keep < 1) return Object.assign(out, { why: `남길 수가 1 이상 정수가 아님: ${keep}` });
  const re = typeof pattern === 'string' ? PATTERNS[pattern] : pattern;
  if (!(re instanceof RegExp)) return Object.assign(out, { why: `모르는 이름 꼴: ${pattern}` });
  if (!fs.existsSync(parent)) return Object.assign(out, { ok: true });
  const cur = current ? path.resolve(current) : null;
  const items = [];
  for (const name of fs.readdirSync(parent)) {
    const m = re.exec(name);
    if (!m) continue;   // 꼴이 아닌 이름은 셈에도 안 넣고 손대지 않는다
    const p = path.resolve(parent, name);
    if (!same(path.dirname(p), parent)) { out.skipped.push({ name, why: '부모 바로 아래가 아님' }); continue; }
    let st;
    try { st = fs.lstatSync(p); } catch (e) { out.skipped.push({ name, why: `못 읽음 — ${e.code || e.message}` }); continue; }
    if (st.isSymbolicLink()) { out.skipped.push({ name, why: '바로 가기(심볼릭 링크 · 정션)' }); continue; }
    if (kind === 'dir' ? !st.isDirectory() : !st.isFile()) continue;
    items.push({ name, p, key: keyOf(m) });
  }
  items.sort(newerFirst);
  // 지금 도는 판은 늘 남기고 K 에 먼저 센다 — 같은 초에 지운 이름을 다시 쓰면(newRunRoot 가 빈 자리를 다시 잡음) 이름 순으로는 가장 옛것이 되기 때문
  let kept = 0;
  const curItem = cur ? items.find(it => same(it.p, cur)) : null;
  if (curItem) { out.kept.push(curItem.name); kept++; }
  for (const it of items) {
    if (it === curItem) continue;
    if (kind === 'dir' && fs.existsSync(path.join(it.p, KEEP))) { out.skipped.push({ name: it.name, why: `고정(${KEEP})` }); continue; }
    if (kept < keep) { out.kept.push(it.name); kept++; continue; }
    const pid = kind === 'dir' ? runningPid(it.p) : null;
    if (pid) { out.skipped.push({ name: it.name, why: `도는 중(pid ${pid})` }); continue; }
    try { fs.rmSync(it.p, { recursive: kind === 'dir', force: true }); out.removed.push(it.name); }
    catch (e) { out.failed.push({ name: it.name, why: e.code || e.message }); }
  }
  return Object.assign(out, { ok: true });
}

// 드라이브 여유(MB) — 폴더가 아직 없으면 있는 가장 가까운 위 폴더에서 읽는다. 못 읽으면 null
function freeMB(dir) {
  let p = path.resolve(dir);
  while (!fs.existsSync(p)) { const up = path.dirname(p); if (up === p) return null; p = up; }
  try { const s = fs.statfsSync(p); return Math.floor((Number(s.bavail) * Number(s.bsize)) / 2 ** 20); } catch { return null; }
}
function driveOf(dir) { return path.parse(path.resolve(dir)).root.replace(/[\\/]+$/, '') || path.resolve(dir); }
// 최소 여유 — 설정 runs.minFreeMB. 환경 변수 PERF_MIN_FREE_MB 가 있으면 그 값(시험 전용 — selftest 가 문턱을 크게 · 0 으로 바꿔 갈래를 본다)
function minFree() {
  const e = process.env.PERF_MIN_FREE_MB;
  return e !== undefined && e !== '' && Number.isFinite(Number(e)) ? Number(e) : config().runs.minFreeMB;
}
// 디스크 여유 관문 — { ok, drive, free_mb, min_mb, why }. 여유를 못 읽으면 막는다(못 읽은 값을 「넉넉함」으로 읽지 않는다)
function diskGate({ dir = runsDir(repoRoot()), minMB, what = '빌드 · 시험' } = {}) {
  const src = minMB !== undefined ? '부른 쪽이 준 값' : process.env.PERF_MIN_FREE_MB ? '환경 변수 PERF_MIN_FREE_MB' : '설정 runs.minFreeMB';
  if (minMB === undefined) minMB = minFree();
  const drive = driveOf(dir), free = freeMB(dir);
  const base = { drive, free_mb: free, min_mb: minMB };
  if (free === null) return Object.assign(base, { ok: false, why: `디스크 여유를 못 읽음 — ${drive} (${path.resolve(dir)}) · ${what} 을(를) 시작하지 않음` });
  if (free < minMB) return Object.assign(base, { ok: false, why: `디스크 여유 부족 — ${drive} 여유 ${free}MB < 최소 ${minMB}MB(${src}) · ${what} 을(를) 시작하지 않음` });
  return Object.assign(base, { ok: true, why: null });
}

// 시험 도구의 판 하나 시작 — 디스크 여유 → 시각 폴더 + 도는 중 표식 → 돌려 쓰기(지금 것 포함 최근 K)
//   돌려주는 것 = { ok, why, dir, gate, rotation, end() } — ok 가 거짓이면 폴더를 만들지 않았다
function startRun(tool, { root = repoRoot(), what } = {}) {
  const gate = diskGate({ dir: runsDir(root), what: what || tool });
  if (!gate.ok) return { ok: false, why: gate.why, gate };
  const { newRunRoot } = require('./measure');
  const dir = newRunRoot(path.join(runsDir(root), tool));
  fs.writeFileSync(path.join(dir, RUNNING), JSON.stringify({ pid: process.pid, at: new Date().toISOString(), tool }) + '\n');
  const rotation = rotate({ tool, pattern: 'stamp', kind: 'dir', current: dir, root });
  const end = () => { try { fs.unlinkSync(path.join(dir, RUNNING)); } catch { /* 이미 없음 */ } };
  return { ok: true, why: null, dir, gate, rotation, end };
}
// 표식만 — 시각 폴더를 다른 길로 만든 도구(mutate-perf.js 의 logs-<시각>)가 도는 중임을 알린다
function markRunning(dir, tool) {
  fs.writeFileSync(path.join(dir, RUNNING), JSON.stringify({ pid: process.pid, at: new Date().toISOString(), tool }) + '\n');
  return () => { try { fs.unlinkSync(path.join(dir, RUNNING)); } catch { /* 이미 없음 */ } };
}
const rotationLine = r => (r.ok ? `돌려 쓰기 ${path.basename(r.parent)} — 남김 ${r.kept.length} · 지움 ${r.removed.length}${r.skipped.length ? ` · 건너뜀 ${r.skipped.length}(${r.skipped.map(s => s.why).join(' · ')})` : ''}${r.failed.length ? ` · 못 지움 ${r.failed.length}` : ''}` : `돌려 쓰기 안 함 — ${r.why}`);

module.exports = { rotate, diskGate, freeMB, driveOf, minFree, startRun, markRunning, rotationLine, parentProblem, PATTERNS, RUNNING, KEEP };
