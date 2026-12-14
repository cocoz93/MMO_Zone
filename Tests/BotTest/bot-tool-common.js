'use strict';
// 실행기(run-bot-tests.js) · 변이 도구(mutate.js) · 공정 화면(Tools/Pipeline/server.js)이 같이 쓰는 것 —
//   PC 한 대에 하나만 도는 잠금 · 소스 지문 · 통과 판정. 판정은 여기 한 곳에서만 한다(화면은 결과만 받는다)
const fs = require('fs');
const os = require('os');
const path = require('path');
const crypto = require('crypto');
const { spawnSync } = require('child_process');

// ── 잠금 — 봇 테스트는 임시 폴더를 테스트 이름마다 고정해 쓰고(Sandbox.h · pid 를 붙이면 방화벽 창이 매번 뜬다) DB 행도 겹친다.
//   워크트리가 달라도 같은 임시 폴더라 리포가 아니라 PC 에 하나로 잠근다
const LOCK = path.join(os.tmpdir(), 'mmo-bot-run.lock');

// 그 pid 가 지금도 node 로 살아 있나 — 죽은 주인이 남긴 잠금은 풀어 준다(pid 재사용은 이름으로 거른다)
function aliveNode(pid) {
  try { process.kill(pid, 0); } catch (e) { if (e.code !== 'EPERM') return false; }
  const r = spawnSync('tasklist', ['/FI', `PID eq ${pid}`, '/FO', 'CSV', '/NH'], { encoding: 'utf8' });
  return r.status !== 0 || /"node\.exe"/i.test(r.stdout || '');
}

// 잡으면 null, 남이 쥐고 있으면 그 주인 정보. 프로세스가 끝날 때 스스로 푼다
function acquireLock(what) {
  for (let i = 0; i < 2; i++) {
    try {
      fs.writeFileSync(LOCK, JSON.stringify({ pid: process.pid, what, at: new Date().toISOString() }), { flag: 'wx' });
      process.on('exit', () => { try { if (JSON.parse(fs.readFileSync(LOCK, 'utf8')).pid === process.pid) fs.unlinkSync(LOCK); } catch { /* 이미 없음 */ } });
      for (const s of ['SIGINT', 'SIGTERM', 'SIGBREAK']) process.on(s, () => process.exit(130));   // 신호로 죽으면 exit 처리가 안 돈다
      return null;
    } catch (e) {
      if (e.code !== 'EEXIST') throw e;
      let owner = null;
      try { owner = JSON.parse(fs.readFileSync(LOCK, 'utf8')); } catch { /* 막 만드는 중이거나 깨짐 */ }
      if (owner && aliveNode(owner.pid)) return owner;
      if (!owner && Date.now() - fs.statSync(LOCK).mtimeMs < 5000) return { pid: 0, what: '막 시작한 다른 실행' };
      fs.unlinkSync(LOCK);
    }
  }
  return { pid: 0, what: '알 수 없음' };
}

// ── 소스 지문 — 파일 내용만으로 만든다. 같은 내용이면 커밋 전이든 뒤든 같은 값이라, 커밋만 했다고 앞 결과가 무효가 되지 않는다
const SOURCE_DIRS = ['MMOServer', 'Shared', 'ServerCommon', 'ServerCore', 'LockFree', 'AccountServer', 'CharacterServer', 'WorldServer',
  'Run/bin', 'Tests', 'StressTest', 'GameClient', 'CMakeLists.txt'];
// 웹 클라 — 서버 소스 지문에는 안 들어간다(웹만 고쳤다고 서버 시험이 무효가 되지 않게). 공정의 웹 왕복 검사만 이 지문을 본다
const WEB_FILES = ['WebClient/live.html', 'WebClient/proto.js'];
function sourceHash(root, dirs = SOURCE_DIRS) {
  const git = argv => (spawnSync('git', argv, { cwd: root, encoding: 'utf8', maxBuffer: 64 << 20 }).stdout || '').split('\0').filter(Boolean);
  const have = dirs.filter(d => fs.existsSync(path.join(root, d)));
  if (!have.length) return '없음';
  const files = new Set([...git(['ls-files', '-z', '--recurse-submodules', '--', ...have]), ...git(['ls-files', '-z', '-o', '--exclude-standard', '--', ...have])]);
  const h = crypto.createHash('sha256');
  for (const f of [...files].sort()) {
    const abs = path.join(root, f);
    h.update(f + '\0');
    h.update(fs.existsSync(abs) && fs.statSync(abs).isFile() ? crypto.createHash('sha256').update(fs.readFileSync(abs)).digest() : 'gone');
  }
  return h.digest('hex').slice(0, 12);
}

// ── 통과 판정 — 개수가 아니라 이름으로 맞춘다(하나 실패 + 남는 하나 성공 = 개수는 같다)
//   expected  = 빌드 뒤 다시 읽은 ctest 목록 · required = 있어야 할 목록(required-tests.json) · null 이면 안 본다
//   cell/expect = 공정용. expect 'fail' 이면 그 칸이 [FAIL] 로 나와야 「구현 전 실패」로 친다 — 기동 실패 · 시간 초과 · 다른 칸 실패는 아니다
//   돌려주는 값 = 문제 목록. 비었으면 통과
function judge({ expected, required, cases, ctestExit, mixed = [], cell = '', expect = 'pass' }) {
  const problems = [];
  if (!expected.length) problems.push('돌릴 테스트가 0개');
  if (required) {
    for (const t of required) if (!expected.includes(t)) problems.push(`있어야 할 테스트가 등록에서 빠짐: ${t}`);
    for (const t of expected) if (!required.includes(t)) problems.push(`required-tests.json 에 없는 테스트: ${t} — 목록에 더할 것`);
  }
  for (const t of expected) {
    const mine = cases.filter(c => c.name === t);
    if (!mine.length) { problems.push(`결과 없음: ${t}`); continue; }
    if (mine.length > 1) problems.push(`결과가 ${mine.length}번 나옴: ${t}`);
    const tallied = mine.every(c => /^\d+\/\d+$/.test(c.checks));
    if (expect === 'fail') {
      if (!tallied) problems.push(`끝까지 못 돎(끝줄 「== 이름 n/m」 없음 — 시간 초과 · 비정상 종료): ${t}`);
      if (mine.every(c => c.pass)) problems.push(`실패해야 하는데 통과함: ${t}`);
      continue;
    }
    for (const c of mine) {
      if (!c.pass) problems.push(`실패: ${t}` + (c.status !== 'run' && c.status !== 'fail' ? ` (${c.status})` : ''));
      else if (!tallied) problems.push(`통과인데 검사 칸 수를 못 읽음: ${t}`);
      else { const [a, b] = c.checks.split('/').map(Number); if (a !== b || !b) problems.push(`통과인데 칸이 안 맞음: ${t} ${c.checks}`); }
    }
  }
  for (const c of cases) if (!expected.includes(c.name)) problems.push(`목록에 없는 결과: ${c.name}`);
  if (cell) {
    const bad = cases.some(c => c.fails.some(l => l.includes(cell)));
    const good = cases.some(c => (c.oks || []).some(l => l.includes(cell)));
    if (expect === 'fail' && !bad) problems.push(`적어 둔 칸이 [FAIL] 이 아님: 「${cell}」`);
    if (expect === 'pass' && (!good || bad)) problems.push(`적어 둔 칸이 [ok] 가 아님: 「${cell}」`);
  } else if (expect === 'fail') problems.push('실패해야 할 칸을 안 적음(--cell)');
  if (expect === 'pass' && ctestExit !== 0) problems.push(`ctest 끝 코드 ${ctestExit}`);
  if (expect === 'fail' && ctestExit === 0) problems.push('ctest 끝 코드 0 — 실패한 것이 없음');
  for (const m of mixed) problems.push(`도중에 바뀜: ${m}`);
  return problems;
}

module.exports = { LOCK, acquireLock, aliveNode, SOURCE_DIRS, WEB_FILES, sourceHash, judge };
