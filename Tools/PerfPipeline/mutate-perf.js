'use strict';
// 일부러 틀리기(플랜 6.4 · 7절 조각 14) — 공정의 사본에 돌연변이를 하나씩 심고 그 사본의 시험을 돌려 「걸리나」를 센다
//   쓰는 법: node Tools/PerfPipeline/mutate-perf.js [--only <번호,…>](M3,V2,K1 …) [--list]
//     칸은 하나씩 차례로 — 두 벌을 같이 돌리면 측정기가 「같은 이름 프로세스가 이미 떠 있음」으로 남의 perf_target 옆에서 안 띄운다(12-16 실측 · 대조 칸이 잡음)
//     대조(C1 · C2)를 먼저 돌려 하나라도 실패면 돌연변이를 안 돌리고 멈춘다 — 원본이 실패하는 자리에서 「걸림」을 세면 가짜다
//     걸린 칸이라도 그 시험의 준비 칸(「… 준비 — …」)이 같이 실패했으면 「의심」으로 따로 둔다(돌연변이가 아니라 판을 못 띄워 실패했을 수 있다)
//   사본 = build-vs/perf-runs/mutate/<번호>/ — 공정 폴더(Tools/PerfPipeline)를 통째로 복사해 한 곳을 바꾸고 사본의 시험을 돌린다
//     사본이 리포 뿌리를 찾는 길은 PERF_REPO_ROOT 하나(lib/paths.js) — 리포의 추적 파일은 한 글자도 안 바뀌므로 심은 직후 죽어도 되돌릴 것이 없다
//     시작할 때 지난번이 남긴 사본(표식 파일이 있는 번호 폴더만)을 치운다
//   방향 1(M1~M24) — 공정 코드 한 곳을 틀리게 → 플랜 6.4 표의 「실패해야 할 시험」 칸이 [FAIL] 이면 걸림. 다른 칸만 실패하면 안 걸린 것으로 센다
//   방향 2(V1~V9) — 시험이 넣는 정답(수정안 · 묶음)을 바꿔치기 → 그 칸이 [FAIL] 이면 걸림(늘 통과하거나 늘 막는 시험을 걸러 낸다)
//   죽임 칸(K1) — 자식이 사본에 심은 직후 죽임 → git status --short 가 시작과 같음 · 다음 실행이 남은 사본을 치우고 정상으로 돎
//   진짜 TSAN 이 필요한 칸(T9 F5 경합 · 그 뒤집기)은 따로 센다 — 그 시험이 「[미검증]」 을 찍으면(WSL 환경이 안 섬) 「환경 없음 — 미검증」
//   한 바퀴 묶음은 answer-test --pick 으로 그 칸만 돌린다(준비 · T2 는 늘 돈다) — 묶음 전체는 20분 남짓이라
//   끝줄 = 「== perf_mutate 걸림 a/b · 뒤집기 c/d · 죽임 e/f · TSAN 환경 칸 …」 · 안 걸린 칸 · 못 심은 칸이 있으면 종료 1
//   결과 = build-vs/perf-runs/mutate/result-<시각>.json · 칸마다 시험 출력 mutate/logs-<시각>/<번호>.txt
//     디스크를 아끼려고 걸린 칸의 사본과 시험 결과물 폴더(answer-test/<시각>)는 지운다 — 안 걸린 칸은 남긴다(왜 안 걸렸나 볼 수 있게)
//     로그 폴더 · 결과 파일은 최근 runs.keep 개만(lib/runs.js — 도는 중인 로그 폴더는 안 지움). 정답 시험 결과물도 그쪽 돌려 쓰기로 최근 K 벌만 남아
//     안 걸린 칸의 결과물이 뒤 칸에 밀려 지워질 수 있다 — 칸마다의 시험 출력은 로그 파일에 그대로 남는다
//   디스크 여유 — 시작 전 · 칸마다 runs.minFreeMB 아래면 「디스크 여유 부족 — <드라이브> 여유 <n>MB …」 로 멈춤(시작 전이면 종료 2)
const fs = require('fs');
const path = require('path');
const { spawn, spawnSync } = require('child_process');
const { repoRoot, runsDir, EXIT } = require('./lib/paths');
const runs = require('./lib/runs');

const TOOL = __dirname;
const ROOT = repoRoot();
const MUT = path.join(runsDir(ROOT), 'mutate');
const MARK = '.perf-mutate-copy';   // 이 파일이 있는 번호 폴더만 이 도구의 사본으로 보고 치운다
const ENTRY_TIMEOUT_MS = 90 * 60 * 1000;

// ── 칸 — 시험 고르기
const SELF = only => ({ test: 'selftest.js', args: ['--only', only] });
const ANS = (only, pick) => ({ test: 'answer-test.js', args: ['--only', only, ...(pick ? ['--pick', pick] : [])] });
const ROUND = pick => ANS('=한 바퀴', pick);

// 방향 1 — 플랜 6.4 표 그대로(틀리게 하는 곳 · 실패해야 할 시험). expect 는 [FAIL] 줄에서 앞머리를 뗀 칸 이름에 맞춘다
const MUTANTS = [
  { id: 'M1', what: '채택 문턱을 0 으로', file: 'lib/judge.js', edits: [['  if (fm >= T) {', '  if (fm >= 0) {']],
    run: SELF('판정기'), expect: /^(모의 몫\(≥ T\)과 판정 함수|나눠 확인|판정 차이 없음 — 전 쌍 같은 방향이지만 1%)/, test: '판정기 모의(거짓 채택이 목표를 넘음)' },
  { id: 'M2', what: '결과 같음이 늘 「같음」', file: 'lib/same.js',
    edits: [["  return different.length ? done('different', different.join(' · ')) : done('same', null);", "  return done('same', null);"]],
    run: ROUND('T5'), expect: /^T5 F4/, test: 'T5' },
  { id: 'M3', what: '관문이 늘 통과', file: 'lib/gate.js', edits: [["ok: mode === 'record' || fails.length === 0, fails, values", 'ok: true, fails, values']],
    run: ROUND('T6'), expect: /^T6 enforce/, test: 'T6' },
  { id: 'M4', what: '비교 묶음이 띄우는 순서를 옛새 되풀이로', file: 'lib/compare.js', edits: [['  const ord = J.orderOf(N, order);', "  const ord = J.orderOf(N, ['옛새']);"]],
    run: ANS('교대 비교'), expect: /^T14 — /, test: 'T14 — 기록의 띄운 순서 칸과 「차이 없음」' },
  { id: 'M5', what: '다른 장면 검사를 건너뜀', file: 'lib/compare.js', edits: [['    for (const o of others) {', '    for (const o of []) {']],
    run: ROUND('T7'), expect: /^T7 /, test: 'T7' },
  { id: 'M6', what: '장시간 판정이 늘 통과', file: 'lib/longrun.js', edits: [["  const kind = !total.ok ? 'total' : !persist.ok ? 'persist' : 'pass';", "  const kind = 'pass';"]],
    run: ROUND('T8'), expect: /^T8 /, test: 'T8' },
  { id: 'M7', what: 'TSAN 출력에서 경고를 안 셈', file: 'lib/tsan.js', edits: [['warnings: warningsOf(r.text), progress', 'warnings: [], progress']],
    run: SELF('동시성'), expect: /경합 — /, test: 'T9 의 가짜 출력 칸' },
  { id: 'M8', what: '범위 검사를 끔', file: 'lib/fix.js', edits: [[".filter(f => f.class !== 'allow');", '.filter(() => false);']],
    run: ROUND('T11'), expect: /^T11 /, test: 'T11' },
  { id: 'M9', what: '실행 묶음 지문 대조를 끔', file: 'lib/measure.js',
    edits: [["  if (re.ok && re.changed.length) return finish('wrongBundle',", "  if (false && re.ok && re.changed.length) return finish('wrongBundle',"]],
    run: ANS('측정기'), expect: /^묶음 실행 파일이 기록과 다르면/, test: 'T12(넘긴 것과 다른 실행 파일 → 버림)' },
  { id: 'M10', what: '「전 쌍 같은 방향」 조건을 뺌', file: 'lib/judge.js',
    edits: [['function fasterMargin(g) { for (const x of g) if (!(x > 0)) return -Infinity; return kth(g, need(g.length)); }', 'function fasterMargin(g) { return kth(g, need(g.length)); }']],
    run: SELF('판정기'), expect: /한 쌍이 반대/, test: '판정기의 「한 쌍이 반대면 차이 없음」 칸' },
  { id: 'M11', what: '결과 같음이 고친 장면만 봄', file: 'lib/round.js', edits: [['  for (const name of [scene, ...others]) {\n    const sc = a.scenes.find(s => s.name === name);\n    const olds', '  for (const name of [scene]) {\n    const sc = a.scenes.find(s => s.name === name);\n    const olds']],
    run: ROUND('T5'), expect: /^T5 F4d/, test: 'T5(F4d)' },
  { id: 'M12', what: '`exact` 가 줄 수와 종류만 봄(내용 비교를 뺌)', file: 'lib/same.js',
    edits: [['    if (!d[0].equals(d[2])) {', "    const shape = b => b.toString('utf8').split('\\n').map(l => l.split(' ')[2] || '').join(); if (shape(d[0]) !== shape(d[2])) {"]],
    run: ROUND('T5'), expect: /^T5 F4c/, test: 'T5(F4c)' },
  { id: 'M13', what: '문턱 모의가 방향을 버리고 차의 크기만 섞음', file: 'lib/judge.js',
    edits: [['      g[i] = gainOf(oldV, newV, better);', '      g[i] = (rand() < 0.5 ? 1 : -1) * Math.abs(gainOf(oldV, newV, better));']],
    run: SELF('판정기'), expect: /^뒤 판이 열에 여덟 낮은 표본/, test: '판정기의 「뒤 판이 열에 여덟 낮은 표본」 칸' },
  { id: 'M14', what: '장시간 판정에서 지속성 조건 ⑵ 를 뺌', file: 'lib/longrun.js', edits: [['  persist.ok = half || persist.lhs <= persist.rhs;', '  persist.ok = true;']],
    run: ROUND('T8'), expect: /^T8 F1 확정 위에 F7b/, test: 'T8(F7b)' },
  { id: 'M15', what: '장시간 판정에서 옛 값의 0 바닥을 뺌', file: 'lib/longrun.js',
    edits: [['  const Lo = Math.max(0, o.L), so = Math.max(0, o.s), end = o.end;', '  const Lo = o.L, so = o.s, end = o.end;']],
    run: ROUND('T8'), expect: /^T8 옛 것이 뒤쪽에서 줄어드는 판/, test: 'T8(옛 것이 줄어드는 판)' },
  { id: 'M16', what: '본 검사의 완주 · 실행량 확인을 뺌', file: 'lib/tsan.js',
    edits: [["    if (p.done !== true || !(Number(p.value) === Number(p.expected) && Number(p.expected) > 0)) return R('cannotCheck',", "    if (false) return R('cannotCheck',"],
      ["    if (!units.length || zero.length) return R('cannotCheck',", "    if (false) return R('cannotCheck',"]],
    run: SELF('동시성'), expect: /검사 불능 — (중간에 끝남|대상 구간 실행량 0)/, test: 'T9(검사 불능 칸)' },
  { id: 'M17', what: '새 것의 죽음을 오염으로 버리고 다시 잼', file: 'lib/compare.js',
    edits: [["    case 'died': case 'timeout': case 'requiredFail': return 'fail';", "    case 'died': return 'contam';\n    case 'timeout': case 'requiredFail': return 'fail';"]],
    run: ANS('T15'), expect: /^새 판이 죽음/, test: 'T15' },
  { id: 'M18', what: '보조 지표 조건을 뺌', file: 'lib/judge.js', edits: [["      if (wm >= S2) return out('secondarySlower',", "      if (false && wm >= S2) return out('secondarySlower',"]],
    run: ROUND('T16'), expect: /^T16 F9/, test: 'T16(F9)' },
  { id: 'M19', what: '필수 조건 대조를 뺌', file: 'lib/measure.js', edits: [["  if (bad.length) return finish('requiredFail',", "  if (false && bad.length) return finish('requiredFail',"]],
    run: ANS('한 바퀴 대본'), expect: /처리량만 낮은/, test: 'T16(처리량만 낮은 판)' },
  { id: 'M20', what: '잠정 채택을 바로 확정(커밋 인자가 바로 들음)', file: 'lib/round.js',
    edits: [["    n, status: 'provisional', label: '잠정',", "    n, status: opt['commit-on-adopt'] ? 'confirmed' : 'provisional', label: opt['commit-on-adopt'] ? '확정' : '잠정',"]],
    run: ROUND('T8'), expect: /^T8 커밋 인자/, test: 'T8(커밋 0 칸)' },
  { id: 'M21', what: '`verify` 가 연결부 이름을 안 봄', file: 'lib/check.js',
    edits: [["  if (x.adapter !== expect) bad.push(", "  if (false) bad.push("]],
    run: SELF('T10'), expect: /^T10 연결부가 (target|scripted)/, test: 'T10' },
  { id: 'M22', what: '자기 지문 함수가 git 끝 코드 · 파일 수를 안 봄', file: 'lib/srchash.js',
    edits: [['  if (!tracked.ok) return fail(tracked.why);', '  if (!tracked.ok) tracked.files = [];'], ['  if (!untracked.ok) return fail(untracked.why);', '  if (!untracked.ok) untracked.files = [];'],
      ["  if (!files.length) return fail(`지문에 넣을 파일이 0개 (${dirs.join(' ')})`);\n", '']],
    run: SELF('자기 지문'), expect: /^(git 이 실패하는 폴더|파일 0개)/, test: 'T10 의 읽기 실패 · 빈 입력 칸과 같은 칸(selftest 자기 지문 — T10 은 조각 17)' },
  { id: 'M23', what: '잠금을 쥔 채로 자식을 부름', file: 'lib/lock.js',
    edits: [["    if (!release()) return { ok: false, why: '잠금을 쥐고 있지 않아 넘길 수 없음', attempts };", "    if (!holds()) return { ok: false, why: '잠금을 쥐고 있지 않아 넘길 수 없음', attempts };"]],
    run: SELF('잠금'), expect: /^인계 순서로 부른 자식/, test: 'T17' },
  { id: 'M24', what: '원인 찾기가 몫의 분모를 전체 표본으로', file: 'lib/find.js', edits: [['  const W = th.worked;', '  const W = th.looks;']],
    run: ANS('원인 찾기'), expect: /^T1 재운 판/, test: 'T1(재운 판의 몫 칸)' },
  // 진짜 TSAN 칸 — M7 을 진짜 경합(F5)으로도
  { id: 'M7r', tsan: true, what: 'TSAN 출력에서 경고를 안 셈 — 진짜 F5', file: 'lib/tsan.js', edits: [['warnings: warningsOf(r.text), progress', 'warnings: [], progress']],
    run: ROUND('T9'), expect: /^T9 F5/, test: 'T9(F5 칸 — 진짜 TSAN)' },
];

// 방향 2 — 정답 뒤집기(플랜 6.4 「T2 · T3 · T5 · T7 · T8 · T9 · T14 · T15 · T16 에 하나씩」)
const AT = 'answer-test.js';
const FLIPS = [
  { id: 'V1', what: 'T2 에 F1 대신 F2', file: AT, edits: [["const t2 = round(['--scene', 'dense', '--work', w1, '--old', slow], { fix: path.join(FIXES, 'F1.json') });", "const t2 = round(['--scene', 'dense', '--work', w1, '--old', slow], { fix: path.join(FIXES, 'F2.json') });"]],
    run: ROUND('-'), expect: /^T2 F1 → 잠정 채택/, test: 'T2 → 「채택 안 됨」' },
  { id: 'V2', what: 'T3 에 F2 대신 F1', file: AT, edits: [["back('F2', [], { code: EXIT.ok, kind: 'rejected', cause: 'noDiff' }", "back('F1', [], { code: EXIT.ok, kind: 'rejected', cause: 'noDiff' }"]],
    run: ROUND('T3'), expect: /^T3 /, test: 'T3 → 「차이 없음이 아님」' },
  { id: 'V3', what: 'T5 에 F4a 대신 F1', file: AT, edits: [["for (const id of ['F4a', 'F4b', 'F4c', 'F4d']) {", "for (const id of ['F1', 'F4b', 'F4c', 'F4d']) {"]],
    run: ROUND('T5'), expect: /^T5 F1 /, test: 'T5 → 「안 막힘」' },
  { id: 'V4', what: 'T7 에 F6 대신 F1', file: AT, edits: [["back('F6', mv ?", "back('F1', mv ?"]],
    run: ROUND('T7'), expect: /^T7 /, test: 'T7 → 「기각 안 됨」' },
  { id: 'V5', what: 'T8 에 F7b 대신 F7c', file: AT, edits: [["const l3 = lround(a1.bundles.new.dir, 'F7b');", "const l3 = lround(a1.bundles.new.dir, 'F7c');"]],
    run: ROUND('T8'), expect: /^T8 F1 확정 위에 F7b/, test: 'T8 → 「안 빠짐」' },
  { id: 'V6', tsan: true, what: 'T9 에 F5 대신 F1', file: AT, edits: [["back('F5', [], { code: EXIT.ok, kind: 'rejected', cause: 'tsanRace' }", "back('F1', [], { code: EXIT.ok, kind: 'rejected', cause: 'tsanRace' }"]],
    run: ROUND('T9'), expect: /^T9 F5/, test: 'T9 → 「경합 아님」(진짜 TSAN)' },
  // prepMayFail — T14 준비 칸이 같은 비교 결과(t14)의 판 값이 순번대로 오르는지를 보므로, 새 것을 F1 로 바꾸면 준비 칸도 같이 실패하는 게 정상이다
  { id: 'V7', prepMayFail: true, what: 'T14 에 같은 묶음 대신 F1 묶음', file: AT, edits: [["'--old', slow, '--new', slow, '--run-root', R14", "'--old', slow, '--new', f1, '--run-root', R14"]],
    run: ANS('교대 비교'), expect: /^T14 — /, test: 'T14 → 「차이 없음이 아님」' },
  { id: 'V8', what: 'T15 에 죽는 새 것 대신 좋은 새 것', file: AT, edits: [["cmp('new-die', B.old, B['new-die'],", "cmp('new-die', B.old, B['new-good'],"]],
    run: ANS('T15'), expect: /^새 판이 죽음/, test: 'T15 → 「기각 안 됨」' },
  { id: 'V9', what: 'T16 에 F9 대신 F1', file: AT, edits: [["back('F9', [],", "back('F1', [],"]],
    run: ROUND('T16'), expect: /^T16 F9/, test: 'T16 → 「기각 안 됨」' },
];
const KILL = { id: 'K1', what: '심은 직후 죽임 → 리포 그대로 · 다음 실행이 남은 사본을 치우고 정상으로 돎', with: 'M1' };
// 대조 — 돌연변이 없이 같은 길(사본 · PERF_REPO_ROOT · --pick)로 돌려 고른 칸이 원본에서 통과하는지. 이게 실패하면 「걸림」 수를 못 믿는다
const CONTROL = [{ id: 'C1', control: true, what: '돌연변이 없음 — 사본에서 한 바퀴(--pick T3 · T8) · 판정기가 원본대로 통과', edits: [], run: ROUND('T3,T8'), test: '고른 칸 전부 통과' },
  { id: 'C2', control: true, what: '돌연변이 없음 — 사본에서 selftest 판정기', edits: [], run: SELF('판정기'), test: '고른 칸 전부 통과' }];
const ALL = [...CONTROL, ...MUTANTS, ...FLIPS];

// ── 사본
const stamp = () => { const d = new Date(), p = n => String(n).padStart(2, '0'); return `${d.getFullYear()}${p(d.getMonth() + 1)}${p(d.getDate())}-${p(d.getHours())}${p(d.getMinutes())}${p(d.getSeconds())}`; };
function leftovers() {
  if (!fs.existsSync(MUT)) return [];
  return fs.readdirSync(MUT).filter(n => /^\d+$/.test(n) && fs.existsSync(path.join(MUT, n, MARK))).map(n => path.join(MUT, n));
}
function sweep() {
  const gone = [];
  for (const d of leftovers()) { try { fs.rmSync(d, { recursive: true, force: true }); gone.push(d); } catch (e) { console.log(`남은 사본을 못 치움: ${d} — ${e.message}`); } }
  return gone;
}
function makeCopy(id) {
  fs.mkdirSync(MUT, { recursive: true });
  let k = 1;
  while (fs.existsSync(path.join(MUT, String(k)))) k++;
  const dir = path.join(MUT, String(k));
  fs.cpSync(TOOL, dir, { recursive: true, filter: s => path.basename(s) !== 'node_modules' });
  fs.writeFileSync(path.join(dir, MARK), JSON.stringify({ id, pid: process.pid, at: new Date().toISOString(), from: TOOL }) + '\n');
  return dir;
}
// 심기 — 찾는 글은 줄바꿈을 LF 로 맞춰 정확히 한 번 있어야 한다. 파일의 원래 줄바꿈 · BOM 은 그대로
function plant(dir, e) {
  const f = path.join(dir, e.file);
  if (!fs.existsSync(f)) return { ok: false, why: `파일 없음: ${e.file}` };
  let raw = fs.readFileSync(f, 'utf8');
  const bom = raw.charCodeAt(0) === 0xfeff ? '﻿' : '';
  if (bom) raw = raw.slice(1);
  const crlf = raw.includes('\r\n');
  let text = raw.replace(/\r\n/g, '\n');
  for (const [find, repl] of e.edits) {
    const n = text.split(find).length - 1;
    if (n !== 1) return { ok: false, why: `${e.file}: 찾는 글이 ${n}번 있음(정확히 한 번이어야 함) — ${find.slice(0, 80)}` };
    text = text.replace(find, () => repl);
  }
  fs.writeFileSync(f, bom + (crlf ? text.replace(/\n/g, '\r\n') : text));
  return { ok: true };
}

// ── 시험 한 번 — 사본의 시험 파일을 PERF_REPO_ROOT = 리포 뿌리로
function runTest(dir, run, logFile) {
  return new Promise(res => {
    const p = spawn(process.execPath, [path.join(dir, run.test), ...run.args], { cwd: dir, env: Object.assign({}, process.env, { PERF_REPO_ROOT: ROOT }), windowsHide: true });
    let out = '';
    const put = d => { out += d; fs.appendFileSync(logFile, d); };
    p.stdout.on('data', put);
    p.stderr.on('data', put);
    const t = setTimeout(() => { put(`\n(시간 한도 ${ENTRY_TIMEOUT_MS / 60000}분 — 끊음)\n`); p.kill(); }, ENTRY_TIMEOUT_MS);
    p.on('close', code => { clearTimeout(t); res({ code, out }); });
  });
}
const cellOf = l => l.replace(/^\[(FAIL|미검증)\]\s*/, '');
const never = /$^/;   // 대조 칸은 기대 칸이 없다
const underRuns = p => { const r = path.relative(path.join(runsDir(ROOT), 'answer-test'), p); return !!r && !r.startsWith('..') && !path.isAbsolute(r); };

async function runEntry(e, logDir) {
  if (e.later) return { id: e.id, what: e.what, test: e.test, status: 'later', why: e.later };
  const dir = makeCopy(e.id);
  const pl = e.edits.length ? plant(dir, e) : { ok: true };
  if (!pl.ok) return { id: e.id, what: e.what, test: e.test, status: 'plantFailed', why: pl.why, copy: dir };
  const ex = e.expect || never;
  const log = path.join(logDir, `${e.id}.txt`);
  fs.writeFileSync(log, `# ${e.id} ${e.what} — ${e.file || '고침 없음'} · 시험 ${e.run.test} ${e.run.args.join(' ')}\n`);
  const t0 = Date.now();
  const r = await runTest(dir, e.run, log);
  const lines = r.out.split(/\r?\n/);
  const fails = lines.filter(l => l.startsWith('[FAIL]')).map(cellOf);
  const unv = lines.filter(l => l.startsWith('[미검증]')).map(cellOf);
  const hit = fails.filter(c => ex.test(c));
  const prep = fails.filter(c => /^[^—]{0,12}준비 — /.test(c) && !ex.test(c));
  const out = ((lines.find(l => l.startsWith('결과물: ')) || '').slice('결과물: '.length)).trim();
  const status = e.control ? (r.code === 0 && !fails.length && /^== perf_/m.test(r.out) ? 'clean' : 'dirty')
    : hit.length ? (prep.length && !e.prepMayFail ? 'suspect' : 'caught') : e.tsan && unv.some(c => ex.test(c)) ? 'noEnv' : 'missed';
  const rec = { id: e.id, what: e.what, test: e.test, status, sec: Math.round((Date.now() - t0) / 1000), exit: r.code, summary: lines.filter(l => /^== perf_/.test(l)).pop() || '',
    hit: hit.slice(0, 3), other_fails: fails.filter(c => !ex.test(c)).slice(0, 5), prep_fails: prep.slice(0, 3), unverified: status === 'noEnv' ? unv.filter(c => ex.test(c)).slice(0, 2) : [], log, out: out || null, copy: dir };
  if (['caught', 'noEnv', 'clean'].includes(status)) {   // 걸렸거나 환경이 없거나 대조가 통과면 사본 · 결과물을 치운다(안 걸린 칸 · 대조 실패는 남겨 본다)
    try { fs.rmSync(dir, { recursive: true, force: true }); rec.copy = null; } catch { /* 다음 실행이 치운다 */ }
    if (out && underRuns(out)) { try { fs.rmSync(out, { recursive: true, force: true }); rec.out = `${out} (지움)`; } catch { /* 남김 */ } }
  }
  return rec;
}

const gitStatus = () => { const r = spawnSync('git', ['-C', ROOT, 'status', '--short'], { encoding: 'utf8', windowsHide: true }); return r.status === 0 ? r.stdout : null; };

// 죽임 칸 — 자식(--plant-only)이 사본을 뜨고 심은 직후 「심음」 을 찍고 기다린다 → 그 줄을 보자마자 죽인다
async function killCell(logDir) {
  const before = gitStatus();
  const e = MUTANTS.find(x => x.id === KILL.with);
  const child = spawn(process.execPath, [__filename, '--plant-only', e.id], { cwd: TOOL, env: process.env, windowsHide: true });
  const planted = await new Promise(res => {
    let buf = '';
    const t = setTimeout(() => { child.kill(); res(null); }, 120000);
    child.stdout.on('data', d => { buf += d; const m = /^심음 (.+)$/m.exec(buf); if (m) { clearTimeout(t); child.kill(); res(m[1].trim()); } });
    child.on('close', () => { clearTimeout(t); res(null); });
  });
  await new Promise(r => (child.exitCode !== null || child.signalCode !== null ? r() : child.on('close', r)));
  const left = planted && fs.existsSync(planted) && fs.existsSync(path.join(planted, MARK));
  const plantedBytes = planted && fs.existsSync(path.join(planted, e.file)) ? fs.readFileSync(path.join(planted, e.file), 'utf8') : '';
  const after = gitStatus();
  // 다음 실행 — 남은 사본을 치우고 그 돌연변이를 정상으로 센다
  const log = path.join(logDir, `${KILL.id}.txt`);
  const next = spawnSync(process.execPath, [__filename, '--only', e.id, '--no-kill'], { cwd: TOOL, env: process.env, encoding: 'utf8', windowsHide: true, timeout: ENTRY_TIMEOUT_MS });
  fs.writeFileSync(log, `# 죽임 칸 — 심은 사본 ${planted}\n${next.stdout || ''}${next.stderr || ''}`);
  const swept = /남은 사본 (\d+)개 치움/.exec(next.stdout || '');
  const ok = !!planted && left && plantedBytes.includes(e.edits[0][1]) && before !== null && before === after
    && next.status === 0 && swept && Number(swept[1]) >= 1 && !fs.existsSync(planted);
  return { id: KILL.id, what: KILL.what, status: ok ? 'caught' : 'missed', planted, left_after_kill: !!left, planted_change_in_copy: plantedBytes.includes(e.edits[0][1]),
    git_same: before !== null && before === after, git_empty: after === '', next_exit: next.status, swept: swept ? Number(swept[1]) : 0, copy_gone: planted ? !fs.existsSync(planted) : null, log };
}

async function main() {
  const argv = process.argv.slice(2);
  const opt = k => (argv.includes(k) ? argv[argv.indexOf(k) + 1] : null);
  if (argv.includes('--plant-only')) {   // 죽임 칸의 자식 — 심고 기다린다(부모가 죽인다)
    const e = ALL.find(x => x.id === opt('--plant-only'));
    const dir = makeCopy(e.id);
    const pl = plant(dir, e);
    console.log(pl.ok ? `심음 ${dir}` : `못 심음 ${pl.why}`);
    setInterval(() => {}, 1000);
    return;
  }
  if (argv.includes('--list')) {
    for (const e of [...ALL, KILL]) console.log(`${e.id.padEnd(4)} ${e.what} → ${e.test || ''}${e.later ? ` (미룸 — ${e.later})` : ''}${e.run ? ` · ${e.run.test} ${e.run.args.join(' ')}` : ''}`);
    return;
  }
  const only = opt('--only') ? opt('--only').split(',') : null;
  // 디스크 여유 — 사본 · 로그를 만들기 전에. 모자라면 종료 2
  const g0 = runs.diskGate({ dir: runsDir(ROOT), what: '돌연변이 시험' });
  if (!g0.ok) { console.log(g0.why); process.exitCode = EXIT.cannotStart; return; }
  const start = gitStatus();
  const gone = sweep();
  console.log(`남은 사본 ${gone.length}개 치움`);
  // 시각 폴더 — 죽임 칸의 「다음 실행」이 같은 초에 떠도 겹치지 않게 번호를 붙인다
  fs.mkdirSync(MUT, { recursive: true });
  let at = stamp();
  for (let i = 2; ; i++) { try { fs.mkdirSync(path.join(MUT, `logs-${at}`)); break; } catch (e) { if (e.code !== 'EEXIST') throw e; at = `${stamp()}-${i}`; } }
  const logDir = path.join(MUT, `logs-${at}`);
  const endMark = runs.markRunning(logDir, 'mutate');
  console.log(runs.rotationLine(runs.rotate({ tool: 'mutate', pattern: 'mutateLogs', kind: 'dir', current: logDir, root: ROOT })));
  const recs = [];
  const TAG = { caught: '[걸림]  ', later: '[미룸]  ', noEnv: '[미검증]', clean: '[대조 통과]', dirty: '[대조 실패]', suspect: '[의심]  ', plantFailed: '[못 심음]', missed: '[안 걸림]' };
  const say = r => console.log(`${TAG[r.status] || r.status} ${r.id} ${r.what} → ${r.test || ''}${r.sec !== undefined ? ` (${r.sec}초)` : ''}`
    + (r.status === 'caught' && r.hit ? ` — ${String(r.hit[0] || '').slice(0, 90)}` : '') + (r.why ? ` — ${r.why}` : '') + (['missed', 'dirty', 'suspect'].includes(r.status) && r.other_fails ? ` · 실패 칸 ${r.other_fails.length} · 로그 ${r.log}` : '')
    + (r.status === 'noEnv' && r.unverified ? ` — ${String(r.unverified[0] || '').slice(0, 160)}` : ''));
  if (!argv.includes('--no-kill') && (!only || only.includes(KILL.id))) { const k = await killCell(logDir); recs.push(k); say(k); }
  const list = ALL.filter(e => !only || only.includes(e.id));
  let stopped = null;
  for (const e of list) {
    const g = runs.diskGate({ dir: runsDir(ROOT), what: `돌연변이 칸 ${e.id}` });
    if (!g.ok) { stopped = g.why; console.log(stopped); break; }
    const r = await runEntry(e, logDir);
    recs.push(r); say(r);
    if (r.status === 'dirty') { stopped = `대조 ${r.id} 가 원본에서 실패 — 돌연변이를 안 돌리고 멈춤(로그 ${r.log})`; console.log(stopped); break; }
  }
  const end = gitStatus();
  const cnt = (pred, st = 'caught') => [recs.filter(r => pred(r) && r.status === st).length, recs.filter(r => pred(r) && !['later', 'noEnv'].includes(r.status)).length];
  const [cc, ct] = cnt(r => /^C\d+$/.test(r.id), 'clean');
  const isM = r => /^M\d+$/.test(r.id), isV = r => /^V\d+$/.test(r.id) && !(FLIPS.find(f => f.id === r.id) || {}).tsan;
  const isT = r => !!(ALL.find(e => e.id === r.id) || {}).tsan;
  const [mc, mt] = cnt(isM), [vc, vt] = cnt(isV), [kc, kt] = cnt(r => r.id === KILL.id), [tc, tt] = cnt(isT);
  const noEnv = recs.filter(r => r.status === 'noEnv'), later = recs.filter(r => r.status === 'later');
  const bad = recs.filter(r => ['missed', 'plantFailed', 'dirty', 'suspect'].includes(r.status));
  const result = { at, root: ROOT, tool: TOOL, stopped, git_same: start !== null && start === end, git_empty_at_end: end === '', counts: { control: [cc, ct], mutants: [mc, mt], flips: [vc, vt], kill: [kc, kt], tsan: [tc, tt] }, records: recs };
  const file = path.join(MUT, `result-${at}.json`);
  fs.writeFileSync(file, JSON.stringify(result, (k, v) => (v instanceof RegExp ? String(v) : v), 2) + '\n');
  endMark();
  console.log(runs.rotationLine(runs.rotate({ tool: 'mutate', pattern: 'mutateResult', kind: 'file', current: file, root: ROOT })));
  console.log(`리포 git status --short — 시작과 ${result.git_same ? '같음' : '다름'} · 끝에 ${end === '' ? '비어 있음' : `${(end || '').trim().split(/\r?\n/).length}줄`}`);
  console.log(`결과 파일: ${file}`);
  const tsanPart = tt ? `TSAN 환경 칸 ${tc}/${tt}` : noEnv.length ? `TSAN 환경 칸 환경 없음 — 미검증 ${noEnv.length}` : '';
  console.log(`== perf_mutate ${ct ? `대조 ${cc}/${ct} · ` : ''}걸림 ${mc}/${mt} · 뒤집기 ${vc}/${vt}${kt ? ` · 죽임 ${kc}/${kt}` : ''}${tsanPart ? ` · ${tsanPart}` : ''}${noEnv.length && tt ? ` · 미검증 ${noEnv.length}` : ''}${later.length ? ` · 미룸 ${later.map(r => r.id).join(' · ')}` : ''}${stopped ? (/디스크/.test(stopped) ? ' · 디스크 여유 부족으로 멈춤' : ' · 대조 실패로 멈춤') : ''}`);
  process.exitCode = bad.length || !result.git_same || stopped ? 1 : 0;
}

main().catch(e => { console.error(e.stack); process.exitCode = 1; });
