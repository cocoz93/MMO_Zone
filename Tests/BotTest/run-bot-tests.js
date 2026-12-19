'use strict';
// 봇 테스트 회귀 실행기 — 명령 하나로 빌드 → 전부(또는 주요 테스트만) 실행 → 통과/실패 표 + 한 바퀴 시간
//   쓰는 법(리포 뿌리에서):
//     node Tests/BotTest/run-bot-tests.js              모든 봇 테스트(ctest 이름표 bot)
//     node Tests/BotTest/run-bot-tests.js --only critical   주요 테스트만(저장·재접속 · 줍기 · 상점 · 거래 · 우편 · 캐릭터 만들기·지우기)
//     node Tests/BotTest/run-bot-tests.js --only qa    더미 QA(몇 분 · 다른 이름표에서는 빠진다)
//     node Tests/BotTest/run-bot-tests.js --except critical   주변 회귀 — 주요 테스트를 뺀 나머지(공정에서 주요 테스트는 따로 매번 돈다)
//     node Tests/BotTest/run-bot-tests.js --test bot_mail   테스트 하나만(공정의 「테스트」·「재현」·「구현」 단계)
//        --cell "<칸 글자>" --expect fail   구현 전 — 그 칸이 [FAIL] 로 나와야 성공(끝 코드 0). 기동 실패 · 시간 초과 · 다른 칸 실패는 인정 안 함
//        --cell "<칸 글자>"                구현 뒤 — 같은 칸이 [ok] 이고 나머지도 다 통과해야 성공
//        --repeat 3                        같은 시험을 3번 돌린다 — 판마다 판정해 한 번이라도 다르면 「흔들림」으로 실패(공정의 테스트 · 구현 · 수정 단계 · 12-15 공정 다지기 4-D)
//                                          AI 가 쓴 시험은 시간에 기대는 칸이 섞이기 쉽다 — 한 번 통과는 운일 수 있다
//     node Tests/BotTest/run-bot-tests.js --only critical --repeat 3   묶음도 여러 판(공정의 QA · 주요 단계 · 12-17 조각 9) — 흔들림은 시험마다 센다
//     node Tests/BotTest/run-bot-tests.js --no-build   빌드를 건너뛴다(방금 빌드했을 때)
//     node Tests/BotTest/run-bot-tests.js --no-clients   서버 · 테스트만 짓고 클라 솔루션은 건너뛴다
//   빌드는 서버 · 테스트(CMake)에 더해 Shared/Protocol 을 include 하는 클라 솔루션 셋(CLIENT_SLNS)도 짓는다 — CMake 밖이라
//     서버만 지으면 공유 헤더 한 줄이 클라를 깨뜨려도 모른다(리포 함정: 헤더 교체가 클라 3곳을 3주 빌드 불가로 둠 ·
//     12-10 귓속말 파일럿에서 공정에 이 관문이 없음을 확인). 셋 중 하나라도 오류면 테스트를 안 돌린다
//   결과 = 화면 표 + build-vs/bot-results/result-<시각>.json(화면 끝줄 「결과 파일:」이 그 경로 — 공정 화면은 이것만 읽는다) + latest.json 사본
//   판정 = bot-tool-common.js 의 judge — 이름마다 성공 한 번 · 빠지거나 남는 것 0 · ctest 끝 코드 0 · required-tests.json 과 일치 · 도중에 소스와 exe 가 안 바뀜
//   종료 값 = 0 통과 · 1 실패 · 2 쓰는 법 · 6 다른 봇 테스트가 도는 중
//   exe 지문: 실행 앞뒤로 Run/bin 서버 exe 의 SHA-256 앞 12자를 남긴다 — 도중에 다시 빌드됐으면 「섞임」으로 표시(어느 판으로 돌렸는지 가린다)
//     같은 소스를 다시 빌드해도 지문이 바뀐다(12-10 실측: 변이 복구 뒤 04d02bdf1fb8 → 1c8b6e725066) — 소스 판은 커밋 번호 + 안 커밋한 파일 수로 따로 남긴다
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const { spawnSync } = require('child_process');
const { acquireLock, sourceHash, judge } = require('./bot-tool-common.js');

const ROOT = path.resolve(__dirname, '..', '..');
const BUILD = path.join(ROOT, 'build-vs');
const BIN = path.join(ROOT, 'Run', 'bin');
const OUT = path.join(BUILD, 'bot-results');
const SERVERS = ['MMOServer', 'AccountServer', 'CharacterServer', 'WorldServer'];
const DUMMY = 'MMOStressClient';   // 더미 QA 가 띄우는 부하 클라 — CMake 밖(클라 솔루션)이라 따로 짓고 지문도 따로 남긴다
const DUMMY_SLN = 'StressTest/3. MMO_stress/MMOStressClient.sln';
// Shared/Protocol/Protocol.h 를 include 하는 클라 솔루션(12-10 grep: GameClient 셋 파일 · 두 부하 클라 DummyClient.h).
//   AcceptStressTest 는 안 쓴다 — 넣지 않는다. 새 소비자가 생기면 여기에 더한다
const CLIENT_SLNS = ['GameClient/GameClient.sln', 'StressTest/2. Custom_echo_stress/EchoStressClient.sln', 'StressTest/3. MMO_stress/MMOStressClient.sln'];

const args = process.argv.slice(2);
const only = args.includes('--only') ? args[args.indexOf('--only') + 1] : 'bot';
const except = args.includes('--except') ? args[args.indexOf('--except') + 1] : '';
const noBuild = args.includes('--no-build');
const noClients = args.includes('--no-clients');
const oneTest = args.includes('--test') ? args[args.indexOf('--test') + 1] || '' : null;
const cell = args.includes('--cell') ? args[args.indexOf('--cell') + 1] || '' : '';
const expect = args.includes('--expect') ? args[args.indexOf('--expect') + 1] : 'pass';
const repeat = args.includes('--repeat') ? Number(args[args.indexOf('--repeat') + 1]) : 1;
if (!Number.isInteger(repeat) || repeat < 1 || repeat > 10) {
  console.error('--repeat <1~10> — 같은 시험(--test) · 묶음(--only)을 여러 번 돌려 판정이 흔들리는지 본다');
  process.exit(2);
}
if (!/^[a-z_]+$/.test(only || '') || !/^[a-z_]*$/.test(except || '')) {
  console.error('--only · --except 뒤에는 이름표 하나(bot · critical · smoke · qa)');
  process.exit(2);
}
if ((oneTest !== null && !/^bot_[a-z0-9_]+$/.test(oneTest)) || !['pass', 'fail'].includes(expect)
    || (args.includes('--cell') && !cell.trim()) || (expect === 'fail' && (oneTest === null || !cell))) {
  console.error('--test <bot_이름> · --expect pass|fail · --cell "<칸 글자>" — fail 은 --test 와 --cell 이 둘 다 있어야 한다');
  process.exit(2);
}

// 더미 QA(이름표 qa)는 몇 분 걸려 회귀 바퀴에서 뺀다 — 따로 --only qa 로
const labelArgs = label => oneTest !== null ? ['-R', `^${oneTest}$`] : label === 'qa' ? ['-L', 'qa'] : ['-L', label, '-LE', except ? `qa|${except}` : 'qa'];
const run = (cmd, argv, opt = {}) => spawnSync(cmd, argv, Object.assign({ cwd: ROOT, encoding: 'utf8', maxBuffer: 64 << 20 }, opt));
const seconds = ms => Math.round(ms / 100) / 10;

// 서버 넷이 빌드에 쓰는 폴더 — ServerCommon · LockFree 가 빠져 있어 그 폴더만 고친 판이 「안 커밋한 것 없음」으로 찍혔다(12-10 버그 벤치 d1 에이전트가 찾음)
function sourceState() {
  const head = run('git', ['rev-parse', '--short', 'HEAD']).stdout.trim();
  const dirty = run('git', ['status', '--porcelain', '--', 'MMOServer', 'Shared', 'ServerCommon', 'ServerCore', 'LockFree', 'AccountServer', 'CharacterServer', 'WorldServer', 'Run/bin']).stdout.split(/\r?\n/).filter(Boolean);
  return { head, dirty: dirty.length, dirtyFiles: dirty.slice(0, 20) };
}

function fingerprint() {
  const out = {};
  for (const s of [...SERVERS, DUMMY]) {
    const f = path.join(BIN, s + '.exe');
    out[s] = fs.existsSync(f) ? crypto.createHash('sha256').update(fs.readFileSync(f)).digest('hex').slice(0, 12) : '없음';
  }
  return out;
}

// ctest -N 목록에서 테스트 이름 — 빌드할 대상과 같다(add_bot_test 의 이름 = 실행 파일 이름)
function listTests(label) {
  const r = run('ctest', ['--test-dir', BUILD, '-C', 'Release', '-N', ...labelArgs(label)]);
  return [...(r.stdout || '').matchAll(/Test\s+#\d+:\s+(\S+)/g)].map(m => m[1]);
}

// MSBuild 위치 — vswhere(비주얼 스튜디오 설치기가 깔아 두는 찾기 도구)로. 못 찾으면 null
function findMsbuild() {
  const vswhere = path.join(process.env['ProgramFiles(x86)'] || 'C:/Program Files (x86)', 'Microsoft Visual Studio', 'Installer', 'vswhere.exe');
  if (!fs.existsSync(vswhere)) return null;
  const r = run(vswhere, ['-latest', '-requires', 'Microsoft.Component.MSBuild', '-find', 'MSBuild\\**\\Bin\\MSBuild.exe']);
  const found = (r.stdout || '').split(/\r?\n/).map(l => l.trim()).filter(Boolean)[0];
  return found && fs.existsSync(found) ? found : null;
}

const xmlText = s => s.replace(/&lt;/g, '<').replace(/&gt;/g, '>').replace(/&quot;/g, '"').replace(/&apos;/g, "'").replace(/&amp;/g, '&');

// JUnit 파일(ctest --output-junit)에서 테스트마다 결과 · 시간 · 출력
function parseJunit(file) {
  const xml = fs.readFileSync(file, 'utf8');
  const cases = [];
  for (const m of xml.matchAll(/<testcase\b([^>]*?)(\/>|>([\s\S]*?)<\/testcase>)/g)) {
    const attr = k => { const a = m[1].match(new RegExp(`\\b${k}="([^"]*)"`)); return a ? xmlText(a[1]) : ''; };
    const body = m[3] || '';
    const outM = body.match(/<system-out>([\s\S]*?)<\/system-out>/);
    const output = outM ? xmlText(outM[1]) : '';
    const failed = /<failure\b/.test(body) || attr('status') === 'fail';
    const tally = output.match(/^== \S+ (\d+)\/(\d+)/m);
    cases.push({
      name: attr('name'),
      pass: !failed && attr('status') !== 'notrun',
      status: attr('status'),
      sec: Math.round((Number(attr('time')) || 0) * 10) / 10,
      checks: tally ? `${tally[1]}/${tally[2]}` : '-',
      fails: output.split(/\r?\n/).filter(l => l.startsWith('[FAIL]')).map(l => l.slice(7).trim()),
      oks: output.split(/\r?\n/).filter(l => l.startsWith('[ok]')).map(l => l.slice(4).trim()),
    });
  }
  return cases;
}

const started = Date.now();
const now = new Date();
const two = n => String(n).padStart(2, '0');
const stamp = `${now.getFullYear()}${two(now.getMonth() + 1)}${two(now.getDate())}-${two(now.getHours())}${two(now.getMinutes())}${two(now.getSeconds())}`;   // 현지 시각
fs.mkdirSync(OUT, { recursive: true });

const owner = acquireLock('run-bot-tests ' + args.join(' '));
if (owner) {
  console.error(`다른 봇 테스트가 도는 중이라 시작 안 함 — pid ${owner.pid} · ${owner.what}`);
  process.exit(6);
}

// 변이 도구가 도중에 죽으면 소스에 심은 결함이 남는다 — 그걸로 지은 결과를 우리 소스의 결과로 남기지 않는다
if (fs.existsSync(path.join(BUILD, 'mutate-results', 'pending.json'))) {
  console.error('변이 도구가 심은 결함이 소스에 남아 있다 — node Tests/BotTest/mutate.js --restore 를 먼저');
  process.exit(2);
}

// 있어야 할 목록 — 하나만 돌릴 때는 안 본다
function requiredTests() {
  if (oneTest !== null) return null;
  const r = JSON.parse(fs.readFileSync(path.join(__dirname, 'required-tests.json'), 'utf8'));
  const groups = only === 'bot' ? ['smoke', 'critical', 'other'] : [only];
  if (!groups.every(g => Array.isArray(r[g]))) return null;   // 이름표를 새로 만든 경우
  return groups.filter(g => g !== except).flatMap(g => r[g]);
}

const what = oneTest !== null ? `테스트 「${oneTest}」` : `이름표 「${only}」 테스트`;
let tests = listTests(only);
if (!tests.length) {
  console.error(`${what}가 없다 — cmake -S . -B build-vs 를 먼저`);
  process.exit(2);
}
const usesDummy = tests.includes('bot_dummy_qa');
const hashBefore = sourceHash(ROOT);

let buildSec = 0;
if (!noBuild) {
  const t0 = Date.now();
  // 빌드가 CMake 구성을 다시 해 목록이 바뀔 수 있다(방금 등록한 테스트) — 바뀌었으면 새 목록으로 한 번 더 짓는다
  for (let round = 0; round < 2; round++) {
    console.log(`빌드 (Release) — 서버 ${SERVERS.length} + 테스트 ${tests.length}`);
    const b = run('cmake', ['--build', BUILD, '--config', 'Release', '--parallel', '--target', ...SERVERS, ...tests]);
    buildSec = seconds(Date.now() - t0);
    if (b.status !== 0) {
      const lines = (b.stdout + b.stderr).split(/\r?\n/).filter(l => /error|warning C/.test(l)).slice(0, 20);
      console.log(lines.join('\n'));
      console.log(`빌드 실패 (${buildSec}초) — 테스트는 안 돌림`);
      process.exit(1);
    }
    const now2 = listTests(only);
    const same = now2.length === tests.length && now2.every(t => tests.includes(t));
    tests = now2;
    if (same) break;
    console.log('  빌드하면서 테스트 목록이 바뀌어 다시 짓는다');
  }
}

let clientSec = 0;
const clientBuilt = [];
// --no-clients 라도 더미 QA 를 돌리면 더미는 짓는다 — 옛 더미로 돈 QA 가 새 소스의 결과로 남지 않게
const slns = noClients ? (usesDummy ? [DUMMY_SLN] : []) : CLIENT_SLNS;
if (!noBuild && slns.length) {
  const t0 = Date.now();
  const msbuild = findMsbuild();
  if (!msbuild) {
    console.log('클라 솔루션 빌드 실패 — MSBuild 를 못 찾음(vswhere) · 클라를 안 지으려면 --no-clients');
    process.exit(1);
  }
  console.log(`빌드 (Release x64) — 클라 솔루션 ${slns.length}(공유 헤더 소비자)`);
  for (const sln of slns) {
    const b = run(msbuild, [path.join(ROOT, sln), '-p:Configuration=Release', '-p:Platform=x64', '-m', '-nologo', '-v:minimal']);
    const lines = (b.stdout + b.stderr).split(/\r?\n/);
    const errors = lines.filter(l => /\berror\b/.test(l));
    const warnings = lines.filter(l => /warning C\d+/.test(l));
    clientBuilt.push({ sln, ok: b.status === 0, errors: errors.length, warnings: warnings.length });
    if (b.status !== 0) {
      console.log(errors.slice(0, 20).join('\n'));
      console.log(`클라 솔루션 빌드 실패: ${sln} (${seconds(Date.now() - t0)}초) — 테스트는 안 돌림`);
      process.exit(1);
    }
    if (warnings.length) console.log(`  ${sln} — 경고 ${warnings.length}줄(빌드는 통과): ${warnings[0].trim().slice(0, 160)}`);
  }
  clientSec = seconds(Date.now() - t0);
}

const before = fingerprint();
const junit = path.join(OUT, `junit-${stamp}.xml`);
console.log(`실행 — ${oneTest !== null ? oneTest : '이름표 ' + only}${except ? ' (' + except + ' 뺌)' : ''} · ${tests.length}개 (차례대로)` + (repeat > 1 ? ` · ${repeat}번` : '') + (expect === 'fail' ? ` · 「${cell}」 칸이 실패해야 함` : ''));
const t1 = Date.now();
const rounds = [];
for (let k = 1; k <= repeat; k++) {
  const jf = repeat > 1 ? path.join(OUT, `junit-${stamp}-${k}.xml`) : junit;
  const ran = run('ctest', ['--test-dir', BUILD, '-C', 'Release', ...labelArgs(only), '--no-tests=error', '--output-junit', jf,
    // 통과한 테스트 출력은 기본 1KB 에서 잘린다 — 끝줄(== 이름 n/m)이 안 실려 칸 수를 못 읽었다(12-10 첫 바퀴)
    '--test-output-size-passed', '262144', '--test-output-size-failed', '262144'], { stdio: ['ignore', 'pipe', 'pipe'] });
  rounds.push({ k, ctestExit: ran.status, junit: jf, cases: fs.existsSync(jf) ? parseJunit(jf) : [] });
}
const testSec = seconds(Date.now() - t1);
const after = fingerprint();
const hashAfter = sourceHash(ROOT);
const mixed = [...SERVERS, DUMMY].filter(s => before[s] !== after[s]);
if (hashBefore !== hashAfter) mixed.push('소스');

// 판마다 따로 판정한다 — 판을 합친 뒤 한 번 판정하면 같은 이름이 여러 번 나와 「결과가 n번」으로 섞인다
for (const rd of rounds) rd.problems = judge({ expected: tests, required: requiredTests(), cases: rd.cases, ctestExit: rd.ctestExit, mixed, cell, expect });
const cases = rounds.flatMap(rd => rd.cases.map(c => (repeat > 1 ? Object.assign({ round: rd.k }, c) : c)));
const missing = tests.filter(t => rounds.some(rd => !rd.cases.some(c => c.name === t)));
const passed = tests.filter(t => cases.some(c => c.name === t) && cases.every(c => c.name !== t || c.pass)).length;   // 이름으로 센다 — 여러 판이면 모든 판에서 통과해야
const problems = [...new Set(rounds.flatMap(rd => rd.problems))];
const okRounds = rounds.filter(rd => !rd.problems.length).length;
if (okRounds && okRounds < rounds.length)
  problems.unshift(`흔들림 — 같은 시험 ${rounds.length}번 중 판정 통과 ${okRounds}번 · 실패 ${rounds.length - okRounds}번 (${rounds.map(rd => `${rd.k}번째 ${rd.problems.length ? '실패' : '통과'}`).join(' · ')}) — 시간에 기대는 칸을 찾아 고칠 것`);
// 시험마다도 센다(12-17 조각 9) — 묶음(주요 10개)을 여러 판 돌리면 A 가 1판, B 가 3판에 지는 식으로 판마다 다른 시험이 질 수 있다.
//   판으로만 세면 이긴 판이 0 이라 위 줄이 안 찍히고 「실패」로만 보인다 — 이긴 판과 진 판이 둘 다 있는 시험을 이름으로 찍는다
const perTest = tests.map(t => {
  const marks = rounds.map(rd => { const c = rd.cases.filter(x => x.name === t); return !c.length ? '-' : c.every(x => x.pass) ? 'o' : 'x'; });
  return { name: t, pass: marks.filter(m => m === 'o').length, fail: marks.filter(m => m === 'x').length, missing: marks.filter(m => m === '-').length, marks: marks.join('') };
});
if (repeat > 1)
  for (const p of perTest.filter(q => q.pass && q.fail).reverse())
    problems.unshift(`흔들림 — ${p.name} ${rounds.length}번 중 통과 ${p.pass}번 · 실패 ${p.fail}번 (${[...p.marks].map((m, i) => `${i + 1}번째 ${m === 'o' ? '통과' : m === 'x' ? '실패' : '결과 없음'}`).join(' · ')})`);
const ctestExit = (rounds.find(rd => rd.ctestExit !== 0) || rounds[0]).ctestExit;

const pad = (s, n) => { s = String(s); let w = 0; for (const ch of s) w += ch.charCodeAt(0) > 0x2e80 ? 2 : 1; return s + ' '.repeat(Math.max(0, n - w)); };
console.log('');
console.log(pad('테스트', 22) + pad('결과', 8) + pad('칸', 8) + '초');
for (const c of cases) {
  console.log(pad(c.name + (c.round ? ` #${c.round}` : ''), 22) + pad(c.pass ? '통과' : '실패', 8) + pad(c.checks, 8) + c.sec);
  for (const f of c.fails) console.log('    [FAIL] ' + f);
}
for (const m of missing) console.log(pad(m, 22) + '결과 없음');
const total = seconds(Date.now() - started);
console.log('');
console.log(`통과 ${passed}/${tests.length} · 빌드 ${buildSec}초${clientBuilt.length ? ` + 클라 ${clientBuilt.length}개 ${clientSec}초` : ''} · 테스트 ${testSec}초 · 한 바퀴 ${total}초`);
const src = sourceState();
console.log(`소스 ${src.head}` + (src.dirty ? ` + 안 커밋한 서버 쪽 파일 ${src.dirty}개` : ' (서버 쪽 안 커밋한 것 없음)'));
console.log(`소스 지문 ${hashAfter}${noBuild ? ' — ★ 빌드를 건너뜀: exe 가 이 소스로 지은 것인지 모른다' : ''}`);
console.log('exe 지문 ' + [...SERVERS, ...(usesDummy ? [DUMMY] : [])].map(s => `${s} ${after[s]}`).join(' · ') + (mixed.length ? ` — ★ 도중에 바뀜(섞임): ${mixed.join(', ')}` : ''));
console.log(problems.length ? `판정 — 실패 ${problems.length}건\n  ` + problems.join('\n  ') : `판정 — ${expect === 'fail' ? '적어 둔 칸에서 실패함(구현 전으로 맞다)' : '통과'}`);

const result = {
  stamp, label: only, except, test: oneTest, cell, expect, repeat, tests: tests.length, testNames: tests, passed, buildSec, clientSec, clientBuilt, testSec, totalSec: total,
  ok: !problems.length, problems, ctestExit, built: !noBuild, sourceHash: hashAfter,
  source: src, fingerprint: after, mixed, missing, cases, junit: path.relative(ROOT, rounds[0].junit),
  rounds: rounds.map(rd => ({ k: rd.k, ok: !rd.problems.length, problems: rd.problems, ctestExit: rd.ctestExit, junit: path.relative(ROOT, rd.junit) })),
  perTest,   // 시험마다 통과 · 실패 · 결과 없음 판 수와 판 차례(marks — o 통과 · x 실패 · - 없음)
};
const resultFile = path.join(OUT, `result-${stamp}.json`);
fs.writeFileSync(resultFile, JSON.stringify(result, null, 2));
fs.writeFileSync(path.join(OUT, 'latest.json'), JSON.stringify(result, null, 2));
console.log('결과 파일: ' + path.relative(ROOT, resultFile).replace(/\\/g, '/'));
process.exit(problems.length ? 1 : 0);
