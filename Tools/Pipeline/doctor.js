'use strict';
// 설치 점검 — 이 공정을 처음 돌리는 PC 에 있어야 할 것을 한 번에 본다. 빠진 것마다 「무엇이 없다 · 어떻게 받는다」 한 줄
//   쓰는 법(리포 뿌리에서): node Tools/Pipeline/doctor.js
//   두 층을 본다(공정 다지기 플랜 1절)
//     기계 층 = PC 에 깔려 있어야 하는 것: Node.js · git · CMake · Visual Studio 2022 C++ · MySQL 8.0(+ root 로그인 경로) · Claude Code · 폴더 밖 쓰기 차단(Codex CLI) · 크롬
//     리포 층 = git 에 없는데 실행에 필요한 것: 서브모듈 둘 · Run/bin 의 암호 파일과 DLL 셋 · 시험 DB 둘 · 빌드 폴더
//   서버 · DB 에 쓰지 않는다(읽기만). 시험 DB 를 만드는 것은 make-test-db.js
//   종료 값 = 0 다 있음 · 1 하나라도 빠짐
const fs = require('fs');
const path = require('path');
const { spawnSync } = require('child_process');

const ROOT = path.resolve(__dirname, '..', '..');
const MYSQL_DIR = process.env.MYSQL_DIR || 'C:/Program Files/MySQL/MySQL Server 8.0';   // CMakeLists.txt 의 MYSQL_DIR 기본값과 같다
const MYSQL = path.join(MYSQL_DIR, 'bin', 'mysql.exe');
const CHROME = 'C:/Program Files/Google/Chrome/Application/chrome.exe';                // WebClient/tools/check-bag-sort.js 가 띄우는 경로
const VSWHERE = 'C:/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe';

const rows = [];
const ok = (layer, what, info) => rows.push({ layer, what, ok: true, info });
const miss = (layer, what, how) => rows.push({ layer, what, ok: false, info: how });
const run = (cmd, args, opt = {}) => { const r = spawnSync(cmd, args, Object.assign({ encoding: 'utf8', windowsHide: true, shell: false }, opt)); return r.error ? null : r; };
const verOf = s => { const m = /(\d+)\.(\d+)(?:\.(\d+))?/.exec(s || ''); return m ? m.slice(1).map(x => Number(x || 0)) : null; };
const atLeast = (v, w) => { for (let i = 0; i < w.length; i++) { if ((v[i] || 0) !== w[i]) return (v[i] || 0) > w[i]; } return true; };

// ── 기계 층 ──
{
  const v = verOf(process.version);
  if (atLeast(v, [22, 0])) ok('기계', 'Node.js', process.version);
  else miss('기계', 'Node.js 22 이상', `지금 ${process.version} — 웹 확인이 Node 내장 WebSocket 을 쓴다. https://nodejs.org 에서 LTS 를 받는다(무료)`);
}
{
  const r = run('git', ['--version']);
  if (r && r.status === 0) ok('기계', 'git', r.stdout.trim()); else miss('기계', 'git', 'https://git-scm.com 에서 받는다(무료)');
}
{
  const r = run('cmake', ['--version']);
  const v = r && r.status === 0 ? verOf(r.stdout) : null;
  if (v && atLeast(v, [3, 20])) ok('기계', 'CMake', r.stdout.split('\n')[0].trim());
  else miss('기계', 'CMake 3.20 이상', (v ? `지금 ${v.join('.')} — ` : '') + 'https://cmake.org 에서 받거나 Visual Studio 설치 프로그램의 「C++ CMake 도구」를 켠다(무료)');
}
{
  const r = fs.existsSync(VSWHERE) ? run(VSWHERE, ['-version', '[17.0,18.0)', '-requires', 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64', '-property', 'installationPath']) : null;
  const p = r && r.status === 0 ? r.stdout.trim().split(/\r?\n/)[0] : '';
  if (p) ok('기계', 'Visual Studio 2022 C++', p);
  else miss('기계', 'Visual Studio 2022 C++', 'Visual Studio 2022(Community 는 무료) 설치 프로그램에서 「C++를 사용한 데스크톱 개발」을 켠다 — cmake 생성기가 "Visual Studio 17 2022" 다');
}
let mysqlOk = false;
{
  const need = [MYSQL, path.join(MYSQL_DIR, 'include', 'mysql.h'), path.join(MYSQL_DIR, 'lib', 'libmysql.lib')];
  const lack = need.filter(f => !fs.existsSync(f));
  const r = lack.length ? null : run(MYSQL, ['--version']);
  const v = r && r.status === 0 ? verOf(r.stdout.replace(/^.*?Ver\s+/, '')) : null;
  if (!lack.length && v && v[0] === 8 && v[1] === 0) { mysqlOk = true; ok('기계', 'MySQL 8.0', `${v.join('.')} · ${MYSQL_DIR}`); }
  else miss('기계', 'MySQL 8.0', (lack.length ? `없음: ${lack.map(f => path.relative(MYSQL_DIR, f)).join(' · ')} — ` : v ? `지금 ${v.join('.')} — ` : '') +
    'MySQL Community Server 8.0(무료)을 기본 경로에 깐다. 다른 경로면 MYSQL_DIR 환경 변수와 cmake -DMYSQL_DIR=… 로 준다. 서버 계정의 인증 방식(mysql_native_password)이 8.4 는 기본으로 꺼져 있고 9.0 부터는 없다');
}
let rootOk = false;
if (mysqlOk) {
  const r = run(MYSQL, ['--login-path=mmo_root', '-N', '-B', '-e', 'SELECT 1']);
  if (r && r.status === 0 && r.stdout.trim() === '1') { rootOk = true; ok('기계', 'MySQL root 로그인 경로 mmo_root', '봇 테스트(Tests/BotTest/Db.h)가 시험 행을 심을 때 쓴다'); }
  else miss('기계', 'MySQL root 로그인 경로 mmo_root', `"${path.join(MYSQL_DIR, 'bin', 'mysql_config_editor.exe')}" set --login-path=mmo_root --host=127.0.0.1 --user=root --password  (MySQL 서버가 켜져 있어야 한다)`);
}
{
  const r = run('claude', ['--version']);   // server.js 와 같은 식(셸 없이 이름만)으로 부른다
  if (r && r.status === 0) ok('기계', 'Claude Code', r.stdout.trim());
  else miss('기계', 'Claude Code', 'AI 단계가 claude -p 를 부른다. https://code.claude.com 의 설치 안내대로 깔고(Anthropic · 유료 계정) 한 번 claude 로 로그인한다. 미리보기만 볼 거면 없어도 된다');
}
{
  // 폴더 밖 쓰기 차단(guard.js) — AI 단계가 쓰는 샌드박스를 진짜로 띄워 리포 밖(리포의 부모 폴더) · 안(build-vs)에 한 번씩 써 보고 바로 지운다
  const guard = require('./guard.js');
  const DEF = JSON.parse(fs.readFileSync(path.join(__dirname, 'pipeline.json'), 'utf8'));
  let w = null, why = null;
  try { w = guard.wrap(DEF, ROOT); } catch (e) { why = e.message; }
  if (w) {
    fs.mkdirSync(path.join(ROOT, 'build-vs'), { recursive: true });
    const r = run(w.probeArgv[0], w.probeArgv.slice(1), { cwd: ROOT, timeout: 60000 });
    why = guard.probeProblem({ code: r ? r.status : -1, said: r ? r.stdout : '' }, w);
  }
  if (!why) ok('기계', '폴더 밖 쓰기 차단', `${w.argv[0]} — 리포 밖 쓰기 거절 · 안 쓰기 됨`);
  else miss('기계', '폴더 밖 쓰기 차단', `${why} — AI 단계는 이 샌드박스 안에서만 AI 를 부른다. OpenAI Codex CLI(무료 공개 소스)를 깔고 codex.exe 를 PATH 에 두거나 PIPELINE_CODEX 환경 변수에 경로를 준다. 미리보기만 볼 거면 없어도 된다`);
}
{
  if (fs.existsSync(CHROME)) ok('기계', '크롬', CHROME);
  else miss('기계', '크롬', `웹 확인(check-bag-sort.js)이 화면 없는 크롬을 ${CHROME} 에서 띄운다 — https://www.google.com/chrome 에서 받는다(무료)`);
}

// ── 리포 층 ──
{
  const r = run('git', ['submodule', 'status'], { cwd: ROOT });
  const lines = r && r.status === 0 ? r.stdout.split(/\r?\n/).filter(Boolean) : [];
  for (const name of ['ServerCore', 'LockFree']) {
    const l = lines.find(x => x.trim().split(/\s+/)[1] === name);
    const filled = fs.existsSync(path.join(ROOT, name)) && fs.readdirSync(path.join(ROOT, name)).length > 0;
    if (l && l[0] === ' ' && filled) ok('리포', `서브모듈 ${name}`, l.trim().slice(0, 12));
    else miss('리포', `서브모듈 ${name}`, (!filled ? '비어 있다' : l && l[0] === '+' ? '가리키는 커밋과 다르다' : '아직 안 받음') + ' — git submodule update --init');
  }
}
const BIN = path.join(ROOT, 'Run', 'bin');
let pw = '';
{
  const f = path.join(BIN, 'DbPassword.local.ini');
  if (fs.existsSync(f)) pw = ((/^Password=(.*)$/m.exec(fs.readFileSync(f, 'latin1')) || [])[1] || '').trim();
  if (pw) ok('리포', 'Run/bin/DbPassword.local.ini', '서버 계정 암호 있음(값은 안 찍음)');
  else miss('리포', 'Run/bin/DbPassword.local.ini', (fs.existsSync(f) ? 'Password= 가 비어 있다' : '없다') + ' — 같은 폴더 DbPassword.local.ini.example 을 복사해 Password= 에 서버 계정 암호를 적는다(git 이 무시하는 파일 · 리포에 올리지 않는다)');
}
for (const [dll, from] of [['libmysql.dll', 'lib'], ['libssl-3-x64.dll', 'bin'], ['libcrypto-3-x64.dll', 'bin']]) {
  if (fs.existsSync(path.join(BIN, dll))) ok('리포', `Run/bin/${dll}`, '');
  else miss('리포', `Run/bin/${dll}`, `서버가 실행될 때 읽는다 — "${path.join(MYSQL_DIR, from, dll)}" 를 Run/bin 에 복사한다`);
}
{
  // 웹 진짜 서버 판(bot_web_bag_sort)이 띄우는 중계(WebClient/relay.js)가 읽는다 — git 이 무시하는 폴더라 새로 받으면 없다
  if (fs.existsSync(path.join(ROOT, 'WebClient', 'node_modules', 'ws', 'package.json'))) ok('리포', 'WebClient/node_modules/ws', '웹 중계가 읽는 꾸러미');
  else miss('리포', 'WebClient/node_modules/ws', '웹 진짜 서버 판(bot_web_bag_sort)이 띄우는 중계(relay.js)가 읽는다 — WebClient 폴더에서 npm ci');
}
// 시험 DB 한 벌 — 스키마의 테이블이 다 있고 서버 계정 셋이 들어가는가. 둘째 벌(*_upgrade_test)은 DB 업그레이드 시험(bot_db_upgrade)이 기준 DB 로 갈아엎는 자기 DB 다
for (const suffix of ['_test', '_upgrade_test']) {
  const G = 'gamedb' + suffix, A = 'accountdb' + suffix, label = `시험 DB ${G} · ${A}`;
  const how = 'node Tools/Pipeline/make-test-db.js' + (suffix === '_test' ? '' : ' --suffix ' + suffix);
  if (!rootOk) { miss('리포', label, 'MySQL · 로그인 경로 mmo_root 가 없어 못 봄 — 위를 먼저 갖춘 뒤 ' + how); continue; }
  const want = { [G]: [], [A]: [] };
  const re = /CREATE TABLE IF NOT EXISTS (?:(\w+)\.)?(\w+)/g;
  for (const [f, db] of [['MMOServer/MMOServer/DB/schema.sql', G], ['AccountServer/DB/schema.sql', A]]) {
    const s = fs.readFileSync(path.join(ROOT, f), 'utf8'); let m;
    while ((m = re.exec(s))) want[db].push(m[2]);
  }
  const lack = [];
  for (const db of Object.keys(want)) {
    const r = run(MYSQL, ['--login-path=mmo_root', '-N', '-B', '-e', `SELECT table_name FROM information_schema.tables WHERE table_schema='${db}'`]);
    const have = new Set(r && r.status === 0 ? r.stdout.split(/\r?\n/).filter(Boolean).map(s => s.toLowerCase()) : []);
    for (const tb of want[db]) if (!have.has(tb.toLowerCase())) lack.push(`${db}.${tb}`);
  }
  const login = [];
  if (pw) for (const [u, db] of [['game_server', G], ['character_server', G], ['account_server', A]]) {
    const r = run(MYSQL, ['-h', '127.0.0.1', '-u', u, db, '-N', '-B', '-e', 'SELECT 1'], { env: Object.assign({}, process.env, { MYSQL_PWD: pw }) });
    if (!r || r.status !== 0) login.push(u);
  }
  const n = want[G].length + want[A].length;
  if (!lack.length && !login.length && pw) ok('리포', label, `스키마의 테이블 ${n}개 · 서버 계정 셋 접속`);
  else miss('리포', label, [lack.length ? `없는 테이블: ${lack.join(' · ')}` : '', login.length ? `못 들어가는 계정: ${login.join(' · ')}` : '', !pw ? '암호 파일이 없어 계정 접속은 못 봄' : '']
    .filter(Boolean).join(' / ') + ' — ' + how);
}
{
  if (fs.existsSync(path.join(ROOT, 'build-vs', 'CMakeCache.txt'))) ok('리포', '빌드 폴더 build-vs', '');
  else miss('리포', '빌드 폴더 build-vs', 'cmake -S . -B build-vs -G "Visual Studio 17 2022" -A x64');
}

for (const r of rows) console.log(`${r.ok ? '[ok]  ' : '[없음]'} ${r.layer} · ${r.what}${r.info ? (r.ok ? '  ' : ' — ') + r.info : ''}`);
const lackN = rows.filter(r => !r.ok).length;
console.log(`== doctor ${rows.length - lackN}/${rows.length}${lackN ? ` · 빠진 것 ${lackN}` : ' · 다 있음'}`);
process.exit(lackN ? 1 : 0);
