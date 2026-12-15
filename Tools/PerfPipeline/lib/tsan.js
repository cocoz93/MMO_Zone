'use strict';
// 동시성 관문(플랜 4.7 · 7절 조각 12) — 여러 스레드가 만지는 코드를 고쳤을 때만 돈다. 확인용 프로그램 → 본 검사(짓기 · 장면마다 한 판) → 넷 대조 → 다섯 갈래
//   이 파일은 서버를 모른다 — 짓기 · 돌리기 · 실행량 읽기는 연결부의 tsan 약속(build · run · coverage)이 한다. WSL 부르기와 확인용 프로그램은 공정의 것
//   (native/tsan.sh · native/race_check.cpp). 셸 파일은 작업 트리에서 CRLF 일 수 있어(core.autocrlf) 판 묶음에 LF 사본을 떠서 부른다
//   갈래 = 값을 돌려주는 함수 하나(judge) — 가짜 출력으로 환경 없이 전부 시험한다(selftest)
//     na 해당 없음(넘어감) · pass 통과(넘어감) · race 경합(기각) · cannotCheck 검사 불능(되돌리고 미결) · unverified 미검증(채택은 진행 · 기록에 「동시성 미검증」)
//   본 검사의 넷(4.7): ⑴ 지은 실행 파일의 소스 지문 = 지금 작업 폴더 ⑵ 끝 코드 ⑶ 끝까지 돌았나(연결부가 낸 지나간 양 = 기대값) ⑷ 대상 구간 실행량이 0 이 아님
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const { spawn } = require('child_process');
const { TOOL, config } = require('./paths');

const LABEL = { na: '해당 없음', pass: '통과', race: '경합', cannotCheck: '검사 불능', unverified: '동시성 미검증' };
const CHECK_WARNING = 'WARNING: ThreadSanitizer: data race';   // 확인용 프로그램에서 나야 하는 줄
// 동기화 낱말(4.7) — 바뀐 줄의 낱말을 잘라(밑줄 · 낙타 꼴 경계) 이 말로 시작하면 걸린다. un- 은 unlock 을 잡으려고, 꼬리는 복수 · 과거형
//   clock · block 은 낱말이 아니라 글자 조각이라 안 걸린다(낱말 단위로 보는 까닭)
const SYNC_WORDS = ['atomic', 'mutex', 'lock', 'thread', 'interlocked', 'volatile'];
const SYNC_RE = new RegExp(`^(un)?(${SYNC_WORDS.join('|')})(s|es|ed|ing)?$`, 'i');

// ── 도는 조건
function tokensOf(line) {
  return String(line).replace(/([a-z0-9])([A-Z])/g, '$1 $2').split(/[^A-Za-z0-9]+/).filter(Boolean);
}
function syncWordsIn(line) {
  return [...new Set(tokensOf(line).filter(t => SYNC_RE.test(t)).map(t => t.toLowerCase()))];
}
// 바뀐 줄 — 앞 · 뒤 파일의 줄을 개수까지 견줘 한쪽에만 있는 줄(+ 더해짐 · - 빠짐). 지운 줄도 센다 — 잠금 · atomic 을 빼는 고침이 바로 위험한 것
const linesOf = f => (fs.existsSync(f) ? fs.readFileSync(f, 'utf8').replace(/^﻿/, '').split(/\r?\n/) : []);
function changedLines(beforeDir, workDir, files) {
  const out = [];
  for (const { file } of files) {
    const a = linesOf(path.join(beforeDir, file)), b = linesOf(path.join(workDir, file));
    const count = new Map();
    for (const l of a) count.set(l, (count.get(l) || 0) + 1);
    for (const l of b) { const c = count.get(l) || 0; if (c > 0) count.set(l, c - 1); else out.push({ file, sign: '+', text: l }); }
    const left = new Map(count);
    for (const l of a) { const c = left.get(l) || 0; if (c > 0) { out.push({ file, sign: '-', text: l }); left.set(l, c - 1); } }
  }
  return out;
}
const under = (f, p) => { const q = String(p).replace(/\\/g, '/'); return f === q || f.startsWith(q.endsWith('/') ? q : q + '/'); };
// 도는가 — 바뀐 파일이 threadedPaths 에 걸리거나, 바뀐 줄에 동기화 낱말이 있다
function appliesTo({ files, threadedPaths = [], lines = [] }) {
  const paths = files.map(x => x.file).filter(f => threadedPaths.some(p => under(f, p)));
  const words = lines.map(l => Object.assign({ words: syncWordsIn(l.text) }, l)).filter(l => l.words.length);
  const run = paths.length > 0 || words.length > 0;
  const why = run
    ? [paths.length ? `여러 스레드 경로 ${paths.join(' · ')}` : null, words.length ? `동기화 낱말 ${[...new Set(words.flatMap(w => w.words))].join(' · ')} (${words.length}줄)` : null].filter(Boolean).join(' · ')
    : '여러 스레드 경로를 안 고쳤고 바뀐 줄에 동기화 낱말이 없음';
  return { run, paths, words: words.slice(0, 20), why };
}

// ── 출력 읽기
function warningsOf(text) {
  return String(text || '').split(/\r?\n/).filter(l => /^WARNING: ThreadSanitizer: /.test(l));
}
// 소스 목록 지문 — 「sha256  상대 경로」 줄을 경로 순으로 묶은 sha256. 셸의 sha256sum 출력과 같은 꼴로 만든다
function manifestHash(entries) {
  const h = crypto.createHash('sha256');
  for (const e of [...entries].sort((x, y) => (x.file < y.file ? -1 : x.file > y.file ? 1 : 0))) h.update(`${e.sha}  ${e.file}\n`);
  return h.digest('hex');
}
// 짓기 출력 → { manifest: [{ file, sha }], exe_sha256, reused }
function parseBuildOut(text) {
  const manifest = [];
  let exe = null, reused = null;
  for (const l of String(text || '').split(/\r?\n/)) {
    let m;
    if ((m = /^source ([0-9a-f]{64}) [ *](.+)$/.exec(l))) manifest.push({ sha: m[1], file: m[2] });
    else if ((m = /^exe-sha256 ([0-9a-f]{64})$/.exec(l))) exe = m[1];
    else if (/^build reused$/.test(l)) reused = true;
    else if (/^build done$/.test(l)) reused = false;
  }
  return { manifest, exe_sha256: exe, reused };
}
// 지금 작업 폴더의 같은 목록 — 지은 목록에 든 맨 위 폴더 · 확장자와 같은 파일 전부(고침이 새로 만든 파일도 들어오게)
function sourceNow(workDir, manifest) {
  const tops = new Set(manifest.map(e => e.file.split('/')[0]));
  const exts = new Set(manifest.map(e => path.extname(e.file)));
  const out = [];
  const walk = rel => {
    const abs = path.join(workDir, rel);
    if (!fs.existsSync(abs)) return;
    for (const d of fs.readdirSync(abs, { withFileTypes: true })) {
      const r = rel ? `${rel}/${d.name}` : d.name;
      if (d.isDirectory()) walk(r);
      else if (d.isFile() && exts.has(path.extname(d.name))) out.push({ file: r, sha: crypto.createHash('sha256').update(fs.readFileSync(path.join(workDir, r))).digest('hex') });
    }
  };
  for (const t of tops) walk(t);
  return out;
}

// ── 판정 — 값을 돌려주는 함수 하나. 입력은 전부 값이라 가짜 출력으로 시험한다
//   in = { applies: { run, why }, env: { ok, why }, check: { code, text }, build: { ok, why, source }, now: <지금 소스 지문>,
//          runs: [{ scene, code, text, coverage: { progress: { name, value, expected, done }, units: [{ name, value }] } | null, why }] }
//   돌려주는 것 = { kind, label, why, check_warning, warnings: [{ scene, line }], runs: [{ scene, code, warnings, progress, units }] }
function judge(input) {
  const { applies = { run: false }, env = { ok: true }, check = null, build = null, now = null, runs = [] } = input || {};
  const R = (kind, why, extra = {}) => Object.assign({ kind, label: LABEL[kind], why }, extra);
  if (!applies.run) return R('na', `해당 없음 — ${applies.why || '도는 조건이 아님'}`);
  if (!env.ok) return R('unverified', `환경이 안 섬 — ${env.why}`);
  const cw = warningsOf(check && check.text).find(l => l.startsWith(CHECK_WARNING)) || null;
  if (!cw) return R('unverified', `확인용 프로그램에서 「${CHECK_WARNING}」 이 안 남(끝 코드 ${check ? check.code : '-'}) — 검사가 꺼진 것으로 본다`, { check_warning: null });
  const base = { check_warning: cw };
  if (!build || !build.ok) return R('cannotCheck', `TSAN 짓기 실패 — ${build ? build.why : '짓기 결과 없음'}`, base);
  if (!build.source || build.source !== now) return R('cannotCheck', `빌드 지문 다름 — 지은 소스 ${build.source || '없음'} · 지금 작업 폴더 ${now || '없음'}`, base);
  if (!runs.length) return R('cannotCheck', '본 검사 판이 없음', base);
  const seen = runs.map(r => ({ scene: r.scene, code: r.code, warnings: warningsOf(r.text), progress: r.coverage ? r.coverage.progress : null, units: r.coverage ? r.coverage.units : null }));
  const all = seen.flatMap(s => s.warnings.map(line => ({ scene: s.scene, line })));
  Object.assign(base, { warnings: all, runs: seen });
  if (all.length) return R('race', `본 검사에서 경고 ${all.length}건 — ${all[0].scene}: ${all[0].line}`, base);
  for (const s of seen) {
    const r = runs.find(x => x.scene === s.scene);
    if (s.code !== 0) return R('cannotCheck', `${s.scene} — 경고 없이 끝 코드 ${s.code === null || s.code === undefined ? '없음(시간 초과 · 못 띄움)' : s.code}${r.why ? ` · ${r.why}` : ''}`, base);
    if (!s.progress) return R('cannotCheck', `${s.scene} — 지나간 양을 못 읽음${r.why ? ` · ${r.why}` : ''}`, base);
    const p = s.progress;
    if (p.done !== true || !(Number(p.value) === Number(p.expected) && Number(p.expected) > 0)) return R('cannotCheck', `${s.scene} — 중간에 끝남(${p.name} ${p.value}/${p.expected}${p.done === true ? '' : ' · 완주 표시 없음'})`, base);
    const units = Array.isArray(s.units) ? s.units : [];
    const zero = units.filter(u => !(Number(u.value) > 0));
    if (!units.length || zero.length) return R('cannotCheck', `${s.scene} — 대상 구간 실행량 0(${units.length ? zero.map(u => `${u.name} ${u.value}`).join(' · ') : '읽은 구간 없음'})`, base);
  }
  return R('pass', `경고 0건 · 확인용 경고 있음 · ${seen.map(s => `${s.scene} ${s.progress.name} ${s.progress.value}/${s.progress.expected} · ${s.units.map(u => `${u.name} ${u.value}`).join(' ')}`).join(' / ')}`, base);
}

// ── WSL 부르기
function wslPath(p) {
  const m = /^([A-Za-z]):[\\/](.*)$/.exec(path.resolve(p));
  if (!m) throw new Error(`윈도 드라이브 경로가 아님: ${p}`);
  return `/mnt/${m[1].toLowerCase()}/${m[2].replace(/\\/g, '/')}`;
}
// 출력 바이트 → 글자. wsl.exe 자신의 오류(배포판 없음 등)는 UTF-16 으로 나온다 — UTF-8 로 읽어 널 글자나 깨진 글자가 나오면 UTF-16
//   (한글 UTF-16 은 널 바이트가 거의 없어 널 개수로는 못 가른다 — 대신 UTF-8 로는 거의 늘 깨진다)
function decode(buf) {
  if (!buf.length) return '';
  const u8 = buf.toString('utf8');
  if (!u8.includes('\0') && !u8.includes('\uFFFD')) return u8;
  return buf.toString('utf16le').replace(/^\uFEFF/, '').replace(/\0/g, '');
}
// 셸 파일의 LF 사본 — <dir>/tsan.sh. 바이트가 같으면 다시 안 쓴다
function scriptCopy(dir) {
  const src = fs.readFileSync(path.join(TOOL, 'native', 'tsan.sh'), 'utf8').replace(/\r\n/g, '\n');
  fs.mkdirSync(dir, { recursive: true });
  const f = path.join(dir, 'tsan.sh');
  if (!fs.existsSync(f) || fs.readFileSync(f, 'utf8') !== src) fs.writeFileSync(f, src);
  return f;
}
// tsan.sh 한 번 — 돌려주는 것 = { code(시간 초과 · 못 띄움이면 null), out, err, text, ms, error }
function callTsan(args, { dir, timeoutMs } = {}) {
  const cfg = config().tsan;
  const t = timeoutMs || cfg.timeoutSec * 1000;
  return new Promise(res => {
    const t0 = Date.now();
    let script;
    try { script = wslPath(scriptCopy(dir)); } catch (e) { res({ code: null, out: '', err: '', text: '', ms: 0, error: `셸 사본을 못 만듦 — ${e.message}` }); return; }
    const argv = ['-d', cfg.distro, '-e', 'bash', script, ...args];
    let p;
    try { p = spawn('wsl.exe', argv, { windowsHide: true, stdio: ['ignore', 'pipe', 'pipe'] }); } catch (e) { res({ code: null, out: '', err: '', text: '', ms: 0, error: `wsl.exe 를 못 띄움 — ${e.message}`, argv }); return; }
    const out = [], err = [];
    let timedOut = false, settled = false;
    p.stdout.on('data', d => out.push(d));
    p.stderr.on('data', d => err.push(d));
    const timer = setTimeout(() => { timedOut = true; try { p.kill(); } catch { /* 끝남 */ } }, t);
    const end = (code, error) => {
      if (settled) return;
      settled = true;
      clearTimeout(timer);
      const o = decode(Buffer.concat(out)), e = decode(Buffer.concat(err));
      res({ code: timedOut ? null : code, out: o, err: e, text: `${o}${o && e ? '\n' : ''}${e}`, ms: Date.now() - t0, error: timedOut ? `${t / 1000}초 안에 안 끝남` : error || null, argv });
    };
    p.on('error', e => end(null, `wsl.exe 를 못 띄움 — ${e.message}`));
    p.on('close', code => end(code, null));
  });
}
const tail = (s, n = 1500) => { const t = String(s || '').trim(); return t.length > n ? '…' + t.slice(-n) : t; };
// 오류 문구 한 줄 — 줄들을 「 / 」 로 이어 앞 400자(그대로 옮겨 적을 수 있게 — 끝 줄만 보면 wsl.exe 오류의 본문이 빠진다)
const oneLine = s => String(s || '').trim().split(/\r?\n/).map(l => l.trim()).filter(Boolean).join(' / ').slice(0, 400);

// 환경 · 확인용 — 도구 확인(env) 뒤 확인용 프로그램을 짓고 돈다. 돌려주는 것 = { env: { ok, why, tools }, check: { code, text, src } }
async function runCheck({ dir, checkSrc }) {
  const src = path.resolve(checkSrc || path.join(TOOL, config().tsan.checkSource));
  const e = await callTsan(['env'], { dir });
  if (e.code !== 0) return { env: { ok: false, why: `${e.error ? e.error + ' · ' : ''}tsan.sh env 끝 코드 ${e.code} — ${oneLine(e.text) || '(출력 없음)'}`, text: tail(e.text) }, check: null };
  if (!fs.existsSync(src)) return { env: { ok: false, why: `확인용 소스 없음: ${src}` }, check: null };
  const c = await callTsan(['check', wslPath(src), 'race_check'], { dir });
  // 짓기 실패 · 도구 없음 · 사본 없음 · 못 띄움 = 환경이 안 섬(확인용조차 못 돌았다)
  if (c.code === null || [2, 20, 30, 31].includes(c.code)) return { env: { ok: false, why: `확인용 프로그램을 못 돌림 — ${c.error ? c.error + ' · ' : ''}끝 코드 ${c.code} — ${oneLine(c.text) || '(출력 없음)'}`, tools: e.out.trim() }, check: { code: c.code, text: tail(c.text), src } };
  return { env: { ok: true, why: null, tools: e.out.trim() }, check: { code: c.code, text: c.text, src } };
}

// 관문 한 번 — 한 바퀴 12단계가 부른다. ctx = { a(연결부), files(수정기가 센 바뀐 파일), beforeDir(수정 앞 사본), workDir, scenes, dir(기록 폴더), checkSrc, log }
//   돌려주는 것 = judge 의 값 + { applies, env, check: { code, warning, tail, src }, build, runs, files(남긴 출력 파일) }
async function runGate({ a, files, beforeDir, workDir, scenes, dir, checkSrc = null, log = () => {} }) {
  fs.mkdirSync(dir, { recursive: true });
  const lines = changedLines(beforeDir, workDir, files);
  const applies = appliesTo({ files, threadedPaths: a.threadedPaths || [], lines });
  const save = (name, text) => { const f = path.join(dir, name); fs.writeFileSync(f, String(text || '')); return f; };
  const out = { applies };
  const done = v => { const r = Object.assign(out, v); fs.writeFileSync(path.join(dir, 'tsan.json'), JSON.stringify(r, null, 2) + '\n'); return r; };
  if (!applies.run) return done(judge({ applies }));
  if (!a.tsan) return done(judge({ applies, env: { ok: false, why: `연결부 ${a.name} 에 TSAN 약속이 없음(tsan: null)` } }));
  log(`동시성 관문 — ${applies.why}`);
  const ck = await runCheck({ dir, checkSrc });
  out.env = ck.env;
  if (ck.check) out.check = { code: ck.check.code, src: ck.check.src, warning: warningsOf(ck.check.text).find(l => l.startsWith(CHECK_WARNING)) || null, file: save('check.txt', ck.check.text), tail: tail(ck.check.text, 600) };
  log(`  확인용 ${ck.env.ok ? `끝 코드 ${ck.check.code} · 경고 ${out.check.warning ? '있음' : '없음'}` : `환경 안 섬 — ${ck.env.why}`}`);
  if (!ck.env.ok || !(out.check && out.check.warning)) return done(judge({ applies, env: ck.env, check: ck.check }));
  // 본 검사 — 짓기(연결부) → 지금 소스 지문 대조 → 장면마다 한 판. 연결부에는 셸 부르기(call)와 경로 바꾸기(wslPath)를 넘긴다
  const tools = { call: (args, o = {}) => callTsan(args, Object.assign({ dir }, o)), wslPath };
  let b;
  try { b = await a.tsan.build(workDir, tools); } catch (e) { b = { ok: false, why: e.message }; }
  const manifest = Array.isArray(b.manifest) ? b.manifest : [];
  const built = manifest.length ? manifestHash(manifest) : null;
  const now = manifest.length ? manifestHash(sourceNow(workDir, manifest)) : null;
  out.build = { ok: !!b.ok, why: b.why || null, source: built, now, exe_sha256: b.exe_sha256 || null, reused: b.reused, files: manifest.length, file: save('build.txt', b.text) };
  log(`  짓기 ${b.ok ? `됨${b.reused ? '(같은 소스 — 다시 씀)' : ''} · 소스 지문 ${String(built).slice(0, 12)} · 지금 ${String(now).slice(0, 12)}` : `실패 — ${b.why}`}`);
  const runs = [];
  if (b.ok && built === now) {
    for (const scene of scenes) {
      let r;
      try { r = await a.tsan.run(b, scene, path.join(dir, `run-${scene}`), tools); } catch (e) { r = { code: null, text: '', report: null, why: e.message }; }
      let cov = null;
      try { cov = r.report ? a.tsan.coverage(r.report, files) : null; } catch (e) { r.why = `실행량을 못 읽음 — ${e.message}`; }
      runs.push({ scene, code: r.code, text: r.text, coverage: cov, why: r.why || null, file: save(`run-${scene}.txt`, r.text) });
      log(`  ${scene} — 끝 코드 ${r.code} · 경고 ${warningsOf(r.text).length}건${cov ? ` · ${cov.progress.name} ${cov.progress.value}/${cov.progress.expected}` : ''}`);
    }
  }
  const v = judge({ applies, env: ck.env, check: ck.check, build: { ok: !!b.ok, why: b.why, source: built }, now, runs });
  return done(Object.assign(v, { runs: runs.map(r => ({ scene: r.scene, code: r.code, warnings: warningsOf(r.text), coverage: r.coverage, why: r.why, file: r.file })) }));
}

module.exports = { LABEL, CHECK_WARNING, SYNC_WORDS, tokensOf, syncWordsIn, changedLines, appliesTo, warningsOf, manifestHash, parseBuildOut, sourceNow, judge, wslPath, decode, callTsan, runCheck, runGate, scriptCopy };
