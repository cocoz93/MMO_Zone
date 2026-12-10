'use strict';
// 봇 테스트 회귀 실행기 — 명령 하나로 빌드 → 전부(또는 주요 테스트만) 실행 → 통과/실패 표 + 한 바퀴 시간
//   쓰는 법(리포 뿌리에서):
//     node Tests/BotTest/run-bot-tests.js              모든 봇 테스트(ctest 이름표 bot)
//     node Tests/BotTest/run-bot-tests.js --only critical   주요 테스트만(저장·재접속 · 줍기 · 상점 · 거래 · 우편 · 캐릭터 만들기·지우기)
//     node Tests/BotTest/run-bot-tests.js --only qa    더미 QA(몇 분 · 다른 이름표에서는 빠진다)
//     node Tests/BotTest/run-bot-tests.js --except critical   주변 회귀 — 주요 테스트를 뺀 나머지(공정에서 주요 테스트는 따로 매번 돈다)
//     node Tests/BotTest/run-bot-tests.js --no-build   빌드를 건너뛴다(방금 빌드했을 때)
//     node Tests/BotTest/run-bot-tests.js --no-clients   서버 · 테스트만 짓고 클라 솔루션은 건너뛴다
//   빌드는 서버 · 테스트(CMake)에 더해 Shared/Protocol 을 include 하는 클라 솔루션 셋(CLIENT_SLNS)도 짓는다 — CMake 밖이라
//     서버만 지으면 공유 헤더 한 줄이 클라를 깨뜨려도 모른다(리포 함정: 헤더 교체가 클라 3곳을 3주 빌드 불가로 둠 ·
//     12-10 귓속말 파일럿에서 공정에 이 관문이 없음을 확인). 셋 중 하나라도 오류면 테스트를 안 돌린다
//   결과 = 화면 표 + build-vs/bot-results/latest.json(툴 화면이 읽는다) + 시각별 사본. 종료 값 = 실패가 있으면 1
//   exe 지문: 실행 앞뒤로 Run/bin 서버 exe 의 SHA-256 앞 12자를 남긴다 — 도중에 다시 빌드됐으면 「섞임」으로 표시(어느 판으로 돌렸는지 가린다)
//     같은 소스를 다시 빌드해도 지문이 바뀐다(12-10 실측: 변이 복구 뒤 04d02bdf1fb8 → 1c8b6e725066) — 소스 판은 커밋 번호 + 안 커밋한 파일 수로 따로 남긴다
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const { spawnSync } = require('child_process');

const ROOT = path.resolve(__dirname, '..', '..');
const BUILD = path.join(ROOT, 'build-vs');
const BIN = path.join(ROOT, 'Run', 'bin');
const OUT = path.join(BUILD, 'bot-results');
const SERVERS = ['MMOServer', 'AccountServer', 'CharacterServer', 'WorldServer'];
// Shared/Protocol/Protocol.h 를 include 하는 클라 솔루션(12-10 grep: GameClient 셋 파일 · 두 부하 클라 DummyClient.h).
//   AcceptStressTest 는 안 쓴다 — 넣지 않는다. 새 소비자가 생기면 여기에 더한다
const CLIENT_SLNS = ['GameClient/GameClient.sln', 'StressTest/2. Custom_echo_stress/EchoStressClient.sln', 'StressTest/3. MMO_stress/MMOStressClient.sln'];

const args = process.argv.slice(2);
const only = args.includes('--only') ? args[args.indexOf('--only') + 1] : 'bot';
const except = args.includes('--except') ? args[args.indexOf('--except') + 1] : '';
const noBuild = args.includes('--no-build');
const noClients = args.includes('--no-clients');
if (!/^[a-z_]+$/.test(only || '') || !/^[a-z_]*$/.test(except || '')) {
  console.error('--only · --except 뒤에는 이름표 하나(bot · critical · smoke · qa)');
  process.exit(2);
}

// 더미 QA(이름표 qa)는 몇 분 걸려 회귀 바퀴에서 뺀다 — 따로 --only qa 로
const labelArgs = label => label === 'qa' ? ['-L', 'qa'] : ['-L', label, '-LE', except ? `qa|${except}` : 'qa'];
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
  for (const s of SERVERS) {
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
    });
  }
  return cases;
}

const started = Date.now();
const now = new Date();
const two = n => String(n).padStart(2, '0');
const stamp = `${now.getFullYear()}${two(now.getMonth() + 1)}${two(now.getDate())}-${two(now.getHours())}${two(now.getMinutes())}${two(now.getSeconds())}`;   // 현지 시각
fs.mkdirSync(OUT, { recursive: true });

const tests = listTests(only);
if (!tests.length) {
  console.error(`이름표 「${only}」 테스트가 없다 — cmake -S . -B build-vs 를 먼저`);
  process.exit(2);
}

let buildSec = 0;
if (!noBuild) {
  const t0 = Date.now();
  console.log(`빌드 (Release) — 서버 ${SERVERS.length} + 테스트 ${tests.length}`);
  const b = run('cmake', ['--build', BUILD, '--config', 'Release', '--parallel', '--target', ...SERVERS, ...tests]);
  buildSec = seconds(Date.now() - t0);
  if (b.status !== 0) {
    const lines = (b.stdout + b.stderr).split(/\r?\n/).filter(l => /error|warning C/.test(l)).slice(0, 20);
    console.log(lines.join('\n'));
    console.log(`빌드 실패 (${buildSec}초) — 테스트는 안 돌림`);
    process.exit(1);
  }
}

let clientSec = 0;
const clientBuilt = [];
if (!noBuild && !noClients) {
  const t0 = Date.now();
  const msbuild = findMsbuild();
  if (!msbuild) {
    console.log('클라 솔루션 빌드 실패 — MSBuild 를 못 찾음(vswhere) · 클라를 안 지으려면 --no-clients');
    process.exit(1);
  }
  console.log(`빌드 (Release x64) — 클라 솔루션 ${CLIENT_SLNS.length}(공유 헤더 소비자)`);
  for (const sln of CLIENT_SLNS) {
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
console.log(`실행 — 이름표 ${only}${except ? ' (' + except + ' 뺌)' : ''} · ${tests.length}개 (차례대로)`);
const t1 = Date.now();
run('ctest', ['--test-dir', BUILD, '-C', 'Release', ...labelArgs(only), '--output-junit', junit,
  // 통과한 테스트 출력은 기본 1KB 에서 잘린다 — 끝줄(== 이름 n/m)이 안 실려 칸 수를 못 읽었다(12-10 첫 바퀴)
  '--test-output-size-passed', '262144', '--test-output-size-failed', '262144'], { stdio: ['ignore', 'pipe', 'pipe'] });
const testSec = seconds(Date.now() - t1);
const after = fingerprint();
const mixed = SERVERS.filter(s => before[s] !== after[s]);

const cases = fs.existsSync(junit) ? parseJunit(junit) : [];
const missing = tests.filter(t => !cases.some(c => c.name === t));
const passed = cases.filter(c => c.pass).length;

const pad = (s, n) => { s = String(s); let w = 0; for (const ch of s) w += ch.charCodeAt(0) > 0x2e80 ? 2 : 1; return s + ' '.repeat(Math.max(0, n - w)); };
console.log('');
console.log(pad('테스트', 22) + pad('결과', 8) + pad('칸', 8) + '초');
for (const c of cases) {
  console.log(pad(c.name, 22) + pad(c.pass ? '통과' : '실패', 8) + pad(c.checks, 8) + c.sec);
  for (const f of c.fails) console.log('    [FAIL] ' + f);
}
for (const m of missing) console.log(pad(m, 22) + '결과 없음');
const total = seconds(Date.now() - started);
console.log('');
console.log(`통과 ${passed}/${tests.length} · 빌드 ${buildSec}초${clientBuilt.length ? ` + 클라 ${clientBuilt.length}개 ${clientSec}초` : ''} · 테스트 ${testSec}초 · 한 바퀴 ${total}초`);
const src = sourceState();
console.log(`소스 ${src.head}` + (src.dirty ? ` + 안 커밋한 서버 쪽 파일 ${src.dirty}개` : ' (서버 쪽 안 커밋한 것 없음)'));
console.log('exe 지문 ' + SERVERS.map(s => `${s} ${after[s]}`).join(' · ') + (mixed.length ? ` — ★ 도중에 바뀜(섞임): ${mixed.join(', ')}` : ''));

const result = {
  stamp, label: only, except, tests: tests.length, passed, buildSec, clientSec, clientBuilt, testSec, totalSec: total,
  source: src, fingerprint: after, mixed, missing, cases, junit: path.relative(ROOT, junit),
};
fs.writeFileSync(path.join(OUT, `result-${stamp}.json`), JSON.stringify(result, null, 2));
fs.writeFileSync(path.join(OUT, 'latest.json'), JSON.stringify(result, null, 2));
process.exit(passed === tests.length && !missing.length && !mixed.length ? 0 : 1);
