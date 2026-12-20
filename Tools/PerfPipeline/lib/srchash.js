'use strict';
// 자기 지문(플랜 7절 조각 1) — 컨텐츠 공정의 sourceHash 는 git 끝 코드를 안 봐서(bot-tool-common.js:47) git 이 실패해도
//   「빈 입력의 지문」이 값으로 나온다. Tests/ 는 못 고치므로 그 함수를 부르지 않고 여기서 직접 센다.
//   값을 내기 전에 셋을 본다 — git 끝 코드가 0 · 파일 수가 0 이 아님 · 필수 경로가 목록에 있음. 하나라도 어긋나면 값 대신 「지문 읽기 실패」
//   돌려주는 꼴 = { ok: true, hash, files } 또는 { ok: false, why } — 실패에는 hash 칸이 아예 없다(빈 값 · 옛 값으로 넘어가지 않게)
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const { spawnSync } = require('child_process');
const { botCommon, config } = require('./paths');

const fail = why => ({ ok: false, why: `지문 읽기 실패 — ${why}` });

// git ls-files — 끝 코드까지 본다. 못 띄움(폴더 없음 등)도 실패
function gitList(root, argv) {
  const r = spawnSync('git', argv, { cwd: root, encoding: 'utf8', maxBuffer: 256 << 20, windowsHide: true });
  if (r.error) return { ok: false, why: `git 을 못 띄움(${r.error.code || r.error.message})` };
  if (r.status !== 0) return { ok: false, why: `git ${argv[0]} 끝 코드 ${r.status}${r.stderr ? ' — ' + r.stderr.trim().split(/\r?\n/)[0] : ''}` };
  return { ok: true, files: (r.stdout || '').split('\0').filter(Boolean) };
}

// 잘라 넣기 — 표식 줄 앞까지의 바이트. 표식을 못 찾으면 null(파일 전체로 넘어가지 않는다)
function cutBefore(buf, marker) {
  const text = buf.toString('latin1');   // 바이트 위치를 그대로 쓰려고 latin1(한 글자 = 한 바이트)
  const re = new RegExp('^[ \\t]*' + marker.replace(/[.*+?^${}()|[\]\\]/g, '\\$&') + '[ \\t]*\\r?$', 'm');
  const m = re.exec(text);
  return m ? buf.subarray(0, m.index) : null;
}

// root 의 dirs 를 git 목록으로 센다. required = 목록에 하나 이상 있어야 할 경로 · cut = { file, marker } 그 파일은 표식 줄 앞까지만
function sourceHash(root, { dirs, required = [], cut = null } = {}) {
  if (!root || !fs.existsSync(root)) return fail(`폴더가 없음: ${root}`);
  if (!Array.isArray(dirs) || !dirs.length) return fail('지문 폴더 목록이 비었음');
  const tracked = gitList(root, ['ls-files', '-z', '--recurse-submodules', '--', ...dirs]);
  if (!tracked.ok) return fail(tracked.why);
  const untracked = gitList(root, ['ls-files', '-z', '-o', '--exclude-standard', '--', ...dirs]);
  if (!untracked.ok) return fail(untracked.why);
  const files = [...new Set([...tracked.files, ...untracked.files])].sort();
  if (!files.length) return fail(`지문에 넣을 파일이 0개 (${dirs.join(' ')})`);
  const missing = required.filter(r => !files.some(f => f === r || f.startsWith(r.replace(/\/$/, '') + '/')));
  if (missing.length) return fail(`필수 경로가 목록에 없음: ${missing.join(' · ')}`);
  const h = crypto.createHash('sha256');
  for (const f of files) {
    const abs = path.join(root, f);
    let body;
    try { body = fs.statSync(abs).isFile() ? fs.readFileSync(abs) : null; } catch (e) { body = null; }
    if (body && cut && f === cut.file) {
      body = cutBefore(body, cut.marker);
      if (!body) return fail(`${cut.file} 에 표식 줄 「${cut.marker}」이 없음`);
    }
    h.update(f + '\0');
    h.update(body ? crypto.createHash('sha256').update(body).digest() : 'gone');
  }
  return { ok: true, hash: h.digest('hex').slice(0, 12), files: files.length };
}

// 성능 지문 — 컨텐츠 공정의 SOURCE_DIRS 에서 컨텐츠마다 반드시 바뀌는 두 자리만 뺀다(플랜 7절 조각 17 「성능 지문」)
//   폴더 목록은 그 리포의 bot-tool-common.js 가 내보내는 SOURCE_DIRS 를 읽는다. 못 읽으면 실패
//   source = 연결부가 낸 목록 { dirs, required }(선택 칸 · lib/adapter.js) — 그 리포에 SOURCE_DIRS 가 없을 때. 적힌 폴더가 하나라도 없으면 실패한다
//     (SOURCE_DIRS 는 리포마다 있을 수도 없을 수도 있는 폴더라 있는 것만 세지만, 연결부가 적은 것은 다 있어야 한다 — 빠진 채 세면 그 폴더의 변화를 못 본다)
function perfHash(root, source = null) {
  if (source) {
    const gone = source.dirs.filter(d => !fs.existsSync(path.join(root, d)));
    if (gone.length) return fail(`연결부가 적은 소스 폴더가 없음: ${gone.join(' · ')} (${root})`);
    return sourceHash(root, { dirs: source.dirs, required: source.required || source.dirs });
  }
  const set = config().perfHash;
  let dirs;
  try { dirs = require(botCommon(root)).SOURCE_DIRS; } catch (e) { return fail(`SOURCE_DIRS 를 못 읽음(${botCommon(root)}) — ${e.message.split('\n')[0]}`); }
  if (!Array.isArray(dirs) || !dirs.length) return fail('SOURCE_DIRS 가 비었음');
  dirs = dirs.filter(d => !set.dropDirs.includes(d));
  const have = dirs.filter(d => fs.existsSync(path.join(root, d)));
  if (!have.length) return fail(`SOURCE_DIRS 가운데 있는 폴더가 0개 (${root})`);
  const cut = have.includes(set.cmakeFile) ? { file: set.cmakeFile, marker: set.cmakeMarker } : null;
  return sourceHash(root, { dirs: have, required: set.required, cut });
}

// git 밖 폴더의 지문 — 작업 사본(build-vs/perf-runs 아래 · git 무시)처럼 git 목록이 없는 곳. 파일 0개 · 못 읽음이면 실패
function dirHash(dir, { skip = [] } = {}) {
  if (!dir || !fs.existsSync(dir)) return fail(`폴더가 없음: ${dir}`);
  const files = [];
  const walk = rel => {
    for (const e of fs.readdirSync(path.join(dir, rel), { withFileTypes: true })) {
      const r = rel ? rel + '/' + e.name : e.name;
      if (e.name === '.git' || skip.some(s => r === s || r.startsWith(s + '/'))) continue;   // .git = git 내부(작업 폴더가 git 폴더 · 워크트리여도 안 걷는다)
      if (e.isDirectory()) walk(r); else if (e.isFile()) files.push(r);
    }
  };
  try { walk(''); } catch (e) { return fail(`폴더를 못 읽음 — ${e.message}`); }
  if (!files.length) return fail(`파일이 0개: ${dir}`);
  const h = crypto.createHash('sha256');
  for (const f of files.sort()) {
    let body;
    try { body = fs.readFileSync(path.join(dir, f)); } catch (e) { return fail(`파일을 못 읽음: ${f} — ${e.code || e.message}`); }
    h.update(f + '\0');
    h.update(crypto.createHash('sha256').update(body).digest());
  }
  return { ok: true, hash: h.digest('hex').slice(0, 12), files: files.length };
}

// 작업 폴더의 파일 목록(「/」 로 쓴 상대 경로) — 바로 아래에 .git 이 있으면(주 작업 폴더면 폴더 · 워크트리면 파일) git 에 묻는다:
//   추적 파일(서브모듈 안 포함) + 추적 안 하고 무시도 안 하는 새 파일(뿌리 · 서브모듈마다). 지워진 추적 파일은 뺀다(디스크에 없는 것)
//   작업 폴더가 리포 뿌리인 연결부(빌드 폴더가 GB 단위 · .git · 판 묶음이 그 안)에서 다 걷지 않으려는 것이다 — git 이 무시하는 자리에 생긴 파일은 안 보인다
//   아니면(git 이 무시하는 판 묶음 안의 사본 등) 다 걷되 .git 은 건너뛴다. 돌려주는 꼴 = { mode: 'git' | 'walk', files }
function listFiles(dir) {
  if (fs.existsSync(path.join(dir, '.git'))) {
    const need = (r, what) => { if (!r.ok) throw new Error(`파일 목록을 못 읽음(${what}) — ${r.why}`); return r.files; };
    const set = new Set(need(gitList(dir, ['ls-files', '-z', '--cached', '--recurse-submodules']), '추적'));
    for (const f of need(gitList(dir, ['ls-files', '-z', '--others', '--exclude-standard']), '새 파일')) set.add(f);
    for (const l of need(gitList(dir, ['ls-files', '-z', '--stage']), '서브모듈')) {
      const m = /^160000 \S+ \d\t(.+)$/.exec(l);
      if (m && fs.existsSync(path.join(dir, m[1], '.git'))) for (const f of need(gitList(path.join(dir, m[1]), ['ls-files', '-z', '--others', '--exclude-standard']), `서브모듈 ${m[1]} 새 파일`)) set.add(m[1] + '/' + f);
    }
    return { mode: 'git', files: [...set].filter(f => { try { return fs.lstatSync(path.join(dir, f)).isFile(); } catch { return false; } }).sort() };
  }
  const files = [];
  const walk = rel => {
    for (const e of fs.readdirSync(path.join(dir, rel), { withFileTypes: true })) {
      if (e.name === '.git') continue;
      const r = rel ? rel + '/' + e.name : e.name;
      if (e.isDirectory()) walk(r); else if (e.isFile()) files.push(r);
    }
  };
  walk('');
  return { mode: 'walk', files: files.sort() };
}

// 파일 하나의 sha256 — 실행 묶음 지문 등. 못 읽으면 null
function fileSha(file) {
  try { return crypto.createHash('sha256').update(fs.readFileSync(file)).digest('hex'); } catch (e) { return null; }
}

module.exports = { sourceHash, perfHash, dirHash, fileSha, cutBefore, listFiles };
