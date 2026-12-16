'use strict';
// MMO_Zone 준비 점검(플랜 7절 조각 20) — 서버를 띄우기 전에 있어야 하는데 git 이 무시해서 새 작업 폴더에는 없는 것을 본다 · 채운다
//   node Tools/PerfPipeline/adapters/mmo-zone-ready.js              빠진 것을 이름으로 찍음(종료 0 다 있음 · 2 빠짐)
//   node Tools/PerfPipeline/adapters/mmo-zone-ready.js --fill       빠진 복사 대상을 원 리포에서 바이트 그대로 복사 → sha256 이 원본과 같고 git status 에 안 나오나 확인
//   node Tools/PerfPipeline/adapters/mmo-zone-ready.js --configure  build-vs 를 소스 줄 정보를 넣는 인자로 구성 → 구성 결과의 Release 디버그 정보 형식을 확인
//     [--root DIR] 점검할 리포 뿌리(기본 = 이 리포 · 시험은 가짜 폴더) · [--from DIR] 복사해 올 리포 뿌리(기본 = git 의 주 작업 폴더 — 워크트리의 원 리포)
//   복사 대상 = git 이 무시하고(.gitignore:144 Run/bin/* · :148 Run/bin/*.local.ini · :129 Monitoring/* · WebClient/.gitignore:1 node_modules/) 내용을 고치지 않는 실행 준비물.
//     DbPassword.local.ini 는 서버 계정 암호다 — 내용을 화면 · 기록 어디에도 찍지 않고 비교는 sha256 으로만 한다
//   빌드 쪽(복사하지 않는다 — 지어야 생긴다): build-vs 구성 · Release 디버그 정보 형식 · Run/bin 의 서버 · 부하 더미 실행 파일
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const cp = require('child_process');
const { repoRoot } = require('../lib/paths');

// 복사 대상 — [리포 뿌리에서의 경로, 종류, 누가 쓰나]. 폴더면 안의 파일을 다 옮긴다
const COPY = [
  ['Run/bin/libmysql.dll', 'file', '서버가 실행될 때 읽는 MySQL 클라 라이브러리(Tools/Pipeline/doctor.js:107)'],
  ['Run/bin/libssl-3-x64.dll', 'file', 'libmysql.dll 이 읽는 TLS 라이브러리'],
  ['Run/bin/libcrypto-3-x64.dll', 'file', 'libmysql.dll 이 읽는 암호 라이브러리'],
  ['Run/bin/DbPassword.local.ini', 'file', '서버 계정 암호(내용은 안 찍음)'],
  ['WebClient/node_modules/ws', 'dir', 'doctor.js 가 보는 웹 중계 꾸러미(Tools/Pipeline/doctor.js:113)'],
  ['Monitoring/prometheus-3.4.1.windows-amd64/prometheus.exe', 'file', '연결부 mmo-zone 이 지표를 모을 때 띄우는 Prometheus(지표 저장 프로그램 · 내 PC · 무료)'],
];
const SECRET = 'Run/bin/DbPassword.local.ini';
// 빌드 쪽 — 구성 결과 · 실행 파일(Run/bin 은 뿌리 CMakeLists.txt:296-297 의 서버 출력 자리 · 부하 더미는 StressTest/3. MMO_stress/MMOStressClient.sln 을 MSBuild 로 — Run/.IOCP_build.bat:75 와 같은 sln)
const BUILT = ['Run/bin/MMOServer.exe', 'Run/bin/MMOServer.pdb', 'Run/bin/MMOStressClient.exe'];
// 소스 줄 정보 — 뿌리 CMakeLists.txt 의 Release 컴파일 옵션에 /Zi 가 없다(플랜 2.4). 원 리포 build-vs 의 CMAKE_CXX_FLAGS_RELEASE(/O2 /Ob2 /DNDEBUG — 12-16 CMakeCache.txt:35)에 /Zi 만 더한다
const CXX_FLAGS_RELEASE = '/O2 /Ob2 /DNDEBUG /Zi';

const sha = f => crypto.createHash('sha256').update(fs.readFileSync(f)).digest('hex');
const rel = (root, f) => path.relative(root, f).split(path.sep).join('/');
function walk(dir) {
  const out = [];
  for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
    const p = path.join(dir, e.name);
    if (e.isDirectory()) out.push(...walk(p)); else if (e.isFile()) out.push(p);
  }
  return out;
}
// 한 대상의 파일 목록(폴더면 안의 파일 전부) — 없으면 빈 목록
function filesOf(root, item) {
  const p = path.join(root, item);
  if (!fs.existsSync(p)) return [];
  return fs.statSync(p).isDirectory() ? walk(p) : [p];
}

// 원 리포 — 워크트리면 git 의 공용 폴더(.git)의 부모가 주 작업 폴더다. 주 작업 폴더 자신이면 원 리포 = 자기(복사할 것이 없음)
function originRoot(root) {
  const r = cp.spawnSync('git', ['-C', root, 'rev-parse', '--path-format=absolute', '--git-common-dir'], { encoding: 'utf8', windowsHide: true });
  if (r.status !== 0) return null;
  return path.dirname(r.stdout.trim());
}

// 암호 파일 — Password= 가 비어 있지 않은가만 본다(값은 돌려주지 않는다 · Tools/Pipeline/doctor.js:103 과 같은 읽기)
function secretFilled(f) {
  if (!fs.existsSync(f)) return false;
  return ((/^Password=(.*)$/m.exec(fs.readFileSync(f, 'latin1')) || [])[1] || '').trim().length > 0;
}

// 구성 결과의 Release 디버그 정보 형식 — build-vs/MMOServer.vcxproj 의 Release|x64 묶음 안 <DebugInformationFormat> 값(비었으면 '')
function releaseDebugFormat(root) {
  const f = path.join(root, 'build-vs', 'MMOServer.vcxproj');
  if (!fs.existsSync(f)) return { ok: false, value: null, why: `구성 결과 없음: ${f}` };
  const s = fs.readFileSync(f, 'utf8');
  const groups = s.split('<ItemDefinitionGroup').slice(1);
  const g = groups.find(x => /Condition="'\$\(Configuration\)\|\$\(Platform\)'=='Release\|x64'"/.test(x.slice(0, 200)));
  if (!g) return { ok: false, value: null, why: `Release|x64 정의 묶음이 없음: ${f}` };
  const m = /<DebugInformationFormat>([\s\S]*?)<\/DebugInformationFormat>/.exec(g.split('</ClCompile>')[0]);
  const value = m ? m[1].trim() : '';
  return { ok: value.length > 0, value, why: value ? null : `Release 디버그 정보 형식이 비어 있음(${f}) — 소스 줄을 못 읽는다. --configure 로 다시 구성` };
}

// 빠진 것 — 이름 목록(연결부 mmo-zone 의 ready 가 부른다). build 가 참이면 빌드 쪽도 본다
function ready(root, { build = true } = {}) {
  const miss = [];
  for (const [item, kind] of COPY) {
    if (!filesOf(root, item).length) miss.push(`${item} 없음 — mmo-zone-ready.js --fill`);
    else if (kind === 'file' && item === SECRET && !secretFilled(path.join(root, item))) miss.push(`${item} 의 Password= 가 비어 있음`);
  }
  if (build) {
    if (!fs.existsSync(path.join(root, 'build-vs', 'CMakeCache.txt'))) miss.push('build-vs 구성 없음 — mmo-zone-ready.js --configure');
    else { const d = releaseDebugFormat(root); if (!d.ok) miss.push(d.why); }
    for (const f of BUILT) if (!fs.existsSync(path.join(root, f))) miss.push(`${f} 없음 — cmake --build build-vs --config Release`);
  }
  return miss;
}

// 채우기 — 빠진 대상만 원 리포에서 복사(있는 것은 덮지 않는다). 대상마다 { item, copied, files, same, ignored }
//   same = 파일마다 sha256 이 원본과 같음 · ignored = git status --short 에 그 경로가 안 나옴(git 이 무시함)
function fill(root, from) {
  const out = [];
  for (const [item, kind] of COPY) {
    const src = path.join(from, item), dst = path.join(root, item);
    const have = filesOf(root, item).length > 0;
    const srcFiles = filesOf(from, item);
    const rec = { item, kind, copied: false, files: srcFiles.length, same: null, ignored: null, why: null };
    if (!srcFiles.length) { rec.why = `원 리포에도 없음: ${src}`; out.push(rec); continue; }
    if (!have) {
      if (kind === 'dir') fs.cpSync(src, dst, { recursive: true });
      else { fs.mkdirSync(path.dirname(dst), { recursive: true }); fs.copyFileSync(src, dst); }
      rec.copied = true;
    }
    rec.same = srcFiles.every(f => { const d = path.join(dst, path.relative(src, f)); return kind === 'file' ? sha(src) === sha(dst) : fs.existsSync(d) && sha(f) === sha(d); });
    const st = cp.spawnSync('git', ['-C', root, 'status', '--short', '--', item], { encoding: 'utf8', windowsHide: true });
    rec.ignored = st.status === 0 && st.stdout.trim() === '';
    out.push(rec);
  }
  return out;
}

// build-vs 구성 — 리포 README(Tools/Pipeline/README.md:94)의 명령에 소스 줄 정보 인자를 붙인다(뿌리 CMakeLists.txt 는 안 고친다)
function configureArgs(root) {
  return ['-S', root, '-B', path.join(root, 'build-vs'), '-G', 'Visual Studio 17 2022', '-A', 'x64', `-DCMAKE_CXX_FLAGS_RELEASE=${CXX_FLAGS_RELEASE}`];
}
function configure(root) {
  const r = cp.spawnSync('cmake', configureArgs(root), { encoding: 'utf8', windowsHide: true, maxBuffer: 64 << 20 });
  const cache = path.join(root, 'build-vs', 'CMakeCache.txt');
  const flags = fs.existsSync(cache) ? ((/^CMAKE_CXX_FLAGS_RELEASE:STRING=(.*)$/m.exec(fs.readFileSync(cache, 'utf8')) || [])[1] || null) : null;
  return { ok: r.status === 0, code: r.status, tail: String((r.stdout || '') + (r.stderr || '')).trim().split(/\r?\n/).slice(-3).join(' | '), cache_flags: flags, debug: releaseDebugFormat(root) };
}

function main(argv) {
  const opt = n => { const i = argv.indexOf(n); return i >= 0 && i + 1 < argv.length ? argv[i + 1] : null; };
  const root = path.resolve(opt('--root') || repoRoot());
  if (argv.includes('--fill')) {
    const from = path.resolve(opt('--from') || originRoot(root) || '');
    if (!from || path.resolve(from).toLowerCase() === root.toLowerCase()) { console.error(`원 리포를 못 찾음(또는 자기 자신): ${from}`); return 2; }
    console.log(`채우기 — ${from} → ${root}`);
    const recs = fill(root, from);
    for (const r of recs) console.log(`  ${r.why ? '[못함]' : r.same && r.ignored ? '[ok]  ' : '[틀림]'} ${r.item}${r.kind === 'dir' ? ` (파일 ${r.files}개)` : ''} — ${r.why || `${r.copied ? '복사함' : '이미 있음'} · sha256 원본과 ${r.same ? '같음' : '다름'} · git status ${r.ignored ? '안 나옴(무시됨)' : '나옴'}`}`);
    if (recs.some(r => r.why || !r.same || !r.ignored)) return 2;
  }
  if (argv.includes('--configure')) {
    const c = configure(root);
    console.log(`구성 — 끝 코드 ${c.code} · 캐시의 CMAKE_CXX_FLAGS_RELEASE=${c.cache_flags} · Release 디버그 정보 형식 「${c.debug.value}」 — ${c.tail}`);
    if (!c.ok || !c.debug.ok || c.cache_flags !== CXX_FLAGS_RELEASE) return 2;
  }
  const miss = ready(root, { build: !argv.includes('--no-build') });
  for (const m of miss) console.log(`[없음] ${m}`);
  console.log(`== mmo_zone_ready ${miss.length ? `빠짐 ${miss.length}` : '다 있음'}`);
  return miss.length ? 2 : 0;
}

if (require.main === module) process.exitCode = main(process.argv.slice(2));
module.exports = { ready, fill, configure, configureArgs, releaseDebugFormat, originRoot, secretFilled, COPY, BUILT, SECRET, CXX_FLAGS_RELEASE };
