'use strict';
// 일부러 틀리기 자동화 — 서버 코드에 결함을 한 줄씩 심고, 고른 봇 테스트가 그걸 잡는지 본다(공정 「테스트」 뒤 관문)
//   쓰는 법(리포 뿌리에서):
//     node Tests/BotTest/mutate.js --test bot_mail --base <커밋>          그 커밋 뒤 바뀐 서버 줄 + 커밋 안 한 새 서버 파일 줄 전부에만 심는다(공정: 구현 단계가 바꾼 줄)
//     node Tests/BotTest/mutate.js --test bot_mail --files a.cpp,b.cpp:300-360   파일 전체(또는 줄 범위)에서 고른다(이미 있는 코드 점검용)
//     --max 8(심을 결함 수) · --seed 1(고르는 순서 — 같은 값이면 같은 결함) · --test 여러 개는 쉼표(하나라도 실패하면 잡은 것)
//     --list 는 심을 결함 목록만 찍는다 — 파일을 하나도 안 쓴다(복구도 안 한다)
//   결과 = 화면 표 + build-vs/mutate-results/result-<시각>.json(화면 끝줄 「결과 파일:」) + latest.json 사본
//   종료 값 = 0 전부 잡음 · 1 못 잡은 결함 있음(→ 테스트 단계로 되돌린다) · 2 쓰는 법 · 3 원본으로 다시 짓기 실패
//           4 심은 파일을 도중에 사람이 고침(덮지 않고 멈춤) · 5 미검증(원본부터 실패 · 심을 자리 없음 · 센 결함이 너무 적음) · 6 다른 봇 테스트가 도는 중
//   판정: 원본이 통과하는지 먼저 본다 → 테스트 실패 = 잡음(무엇으로: 칸 실패 · 기동 실패 · 시간 초과 · 비정상 종료) · 통과 = 못 잡음 · 빌드 실패 = 셈에서 뺌(다음 후보로)
//         기동 실패 · 시간 초과도 잡은 것이다 — 원본은 떴는데 결함을 심자 안 뜬 것이라서(표 읽기 결함은 기동 거부로만 드러난다). 다만 나눠 적는다
//   복구: 원본 바이트를 메모리 + build-vs/mutate-results/orig/ 에 두고 결함마다 되돌린다. 도중에 죽었으면 다음 실행이 먼저 되돌린다.
//         되돌리기 전에 지금 파일이 「내가 심은 그대로」인지 지문으로 본다 — 다르면 그 사이 누가 고친 것이라 덮지 않는다
//         git checkout 으로 되돌리지 않는다 — 공정 중에는 구현 단계가 고친 줄이 아직 커밋 전이다
//   왜 8개: 결함 하나 = 서버 증분 빌드 + 테스트 한 번(우편 기준 1분 안팎) — 8개면 10분 안쪽이라 공정 한 바퀴에 끼울 수 있다
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const { spawnSync } = require('child_process');
const { acquireLock, sourceHash } = require('./bot-tool-common.js');

const ROOT = path.resolve(__dirname, '..', '..');
const BUILD = path.join(ROOT, 'build-vs');
const OUT = path.join(BUILD, 'mutate-results');
const ORIG = path.join(OUT, 'orig');
const PENDING = path.join(OUT, 'pending.json');

const args = process.argv.slice(2);
const opt = name => (args.includes(name) ? args[args.indexOf(name) + 1] : undefined);
const tests = (opt('--test') || '').split(',').filter(Boolean);
const base = opt('--base');
const files = (opt('--files') || '').split(',').filter(Boolean);
const max = Number(opt('--max') || 8);
const seed = Number(opt('--seed') || 1);
const listOnly = args.includes('--list');
const restoreOnly = args.includes('--restore');   // 도중에 죽은 실행이 심어 둔 결함만 되돌리고 끝낸다
if (!restoreOnly && (!tests.length || (!base && !files.length) || !(max > 0))) {
  console.error('쓰는 법: node Tests/BotTest/mutate.js --test <봇 테스트>[,...] (--base <커밋> | --files <파일>[,...]) [--max 8] [--seed 1] [--list]  ·  --restore');
  process.exit(2);
}
for (const t of tests) if (!/^bot_[a-z0-9_]+$/.test(t)) { console.error('테스트 이름이 이상하다: ' + t); process.exit(2); }

const run = (cmd, argv, o = {}) => spawnSync(cmd, argv, Object.assign({ cwd: ROOT, encoding: 'utf8', maxBuffer: 64 << 20 }, o));
const sha = buf => crypto.createHash('sha256').update(buf).digest('hex').slice(0, 12);
const seconds = ms => Math.round(ms / 100) / 10;

// ── 도중에 죽은 실행이 남긴 결함부터 되돌린다. 심은 그대로일 때만 — 사람이 고친 파일은 덮지 않는다
const readPending = () => fs.existsSync(PENDING) ? JSON.parse(fs.readFileSync(PENDING, 'utf8')) : null;
function stopEdited(p) {
  console.error(`★ 멈춤 — 결함을 심어 둔 파일이 그 뒤에 바뀌었다: ${p.file}\n` +
    `  원본 사본: ${path.relative(ROOT, path.join(ORIG, p.saved))}\n` +
    `  심은 자리: ${p.line ? p.line + '줄 [' + p.op + ']' : '(옛 기록이라 모름)'}\n` +
    `  할 일: 파일에서 심은 줄을 손으로 되돌리고 ${path.relative(ROOT, PENDING)} 을 지운 뒤 다시 빌드(서버 exe 에도 결함이 들어 있다)`);
  process.exit(4);
}
function restorePending() {
  const p = readPending();
  if (!p) return;
  const abs = path.join(ROOT, p.file);
  const buf = fs.readFileSync(path.join(ORIG, p.saved));
  const now = fs.existsSync(abs) ? fs.readFileSync(abs) : Buffer.alloc(0);
  if (!now.equals(buf)) {
    if (!p.mutantSha || sha(now) !== p.mutantSha) stopEdited(p);
    fs.writeFileSync(abs, buf);
    console.log(`지난 실행이 남긴 결함을 되돌림: ${p.file} (원본 ${sha(buf)})`);
  }
  fs.unlinkSync(PENDING);
}

// ── 어느 서버 실행 파일에 들어가는 소스인가 — 빌드 대상
function targetsFor(file) {
  const f = file.replace(/\\/g, '/');
  if (f.startsWith('MMOServer/')) return ['MMOServer'];
  if (f.startsWith('AccountServer/')) return ['AccountServer'];
  if (f.startsWith('CharacterServer/')) return ['CharacterServer'];
  if (f.startsWith('WorldServer/')) return ['WorldServer'];
  if (f.startsWith('Shared/') || f.startsWith('ServerCommon/')) return ['MMOServer', 'AccountServer', 'CharacterServer', 'WorldServer'];
  return null; // 코어 · 테스트 · 도구는 심지 않는다
}
const SERVER_DIRS = ['MMOServer', 'AccountServer', 'CharacterServer', 'WorldServer', 'Shared', 'ServerCommon'];

// ── 대상 줄: { file, lines:Set } — --base 면 그 뒤 더해지거나 바뀐 줄(새 쪽 번호), --files 면 전부
function targetLines() {
  const out = new Map();
  if (base) {
    const r = run('git', ['diff', '-U0', base, '--', ...SERVER_DIRS]);
    if (r.status !== 0) { console.error('git diff 실패: ' + r.stderr); process.exit(2); }
    let cur = null;
    for (const line of r.stdout.split(/\r?\n/)) {
      const fm = /^\+\+\+ b\/(.+)$/.exec(line);
      if (fm) { cur = /\.(cpp|h)$/.test(fm[1]) && targetsFor(fm[1]) ? fm[1] : null; continue; }
      const hm = /^@@ -\d+(?:,\d+)? \+(\d+)(?:,(\d+))? @@/.exec(line);
      if (hm && cur) {
        const start = Number(hm[1]); const n = hm[2] === undefined ? 1 : Number(hm[2]);
        if (!out.has(cur)) out.set(cur, new Set());
        for (let i = 0; i < n; i++) out.get(cur).add(start + i);
      }
    }
    // 커밋 안 한 새 파일 — git diff 는 추적 안 하는 파일을 안 보여 줘, 구현 단계가 새로 만든 서버 파일이 후보에서 빠졌다(12-17 공정 구멍 ⑥ · 배후 이동 · 강화 · 결투 건마다 --files 로 더함). 줄 전부가 대상
    const o = run('git', ['ls-files', '--others', '--exclude-standard', '-z', '--', ...SERVER_DIRS]);
    if (o.status !== 0) { console.error('git ls-files 실패: ' + o.stderr); process.exit(2); }
    const fresh = o.stdout.split('\0').filter(f => /\.(cpp|h)$/.test(f) && targetsFor(f));
    for (const f of fresh) {
      const n = fs.readFileSync(path.join(ROOT, f), 'utf8').split('\n').length;
      if (!out.has(f)) out.set(f, new Set());
      for (let i = 1; i <= n; i++) out.get(f).add(i);
    }
    console.log(`커밋 안 한 새 서버 파일 ${fresh.length}개${fresh.length ? ' — 줄 전부를 대상으로: ' + fresh.join(' · ') : ''}`);
  }
  for (const spec of files) {
    // 파일[:첫줄-끝줄] — 줄 범위를 주면 그 안에서만(한 기능의 함수들만 볼 때)
    const m = /^(.*?)(?::(\d+)-(\d+))?$/.exec(spec);
    const rel = path.relative(ROOT, path.resolve(ROOT, m[1])).replace(/\\/g, '/');
    if (!targetsFor(rel)) { console.error('서버 소스가 아니다: ' + rel); process.exit(2); }
    const n = fs.readFileSync(path.join(ROOT, rel), 'utf8').split('\n').length;
    const from = m[2] ? Number(m[2]) : 1, to = m[3] ? Math.min(Number(m[3]), n) : n;
    if (!out.has(rel)) out.set(rel, new Set());
    for (let i = from; i <= to; i++) out.get(rel).add(i);
  }
  return out;
}

// ── 문자열 · 문자 상수 · 줄 끝 주석을 가린다(그 안은 바꾸지 않는다). 돌려주는 값 = 코드로 볼 길이와 가림 표
function maskOf(s) {
  const mask = new Array(s.length).fill(false);
  let q = null;
  for (let i = 0; i < s.length; i++) {
    const c = s[i];
    if (q) { mask[i] = true; if (c === '\\') { mask[i + 1] = true; i++; } else if (c === q) q = null; continue; }
    if (c === '"' || c === '\'') { q = c; mask[i] = true; continue; }
    if (c === '/' && s[i + 1] === '/') return { end: i, mask };
  }
  return { end: s.length, mask };
}

// 결함을 만들지 않는 줄 — 주석 · 전처리 · 로그 · 선언만 있는 줄(심어도 아무 일이 없거나 빌드만 깨진다)
const SKIP_LINE = /^\s*($|\/\/|\/\*|\*|#|static_assert|using |namespace |template|struct |class |enum |public:|private:|protected:|case .*:\s*$|default:)/;
// assert 는 Release(NDEBUG)에서 빠져 심어도 아무 일이 없다 · SLOG_ = 서버 로그 매크로
const SKIP_ANY = /\b(S?LOG_\w*|spdlog|printf|fprintf|OutputDebugString|assert|static_assert|_logger|logger)\b|\bLog\w*\(/;

// 바꾸기 규칙 — 순서가 곧 우선순위(한 줄에서 여러 개 나오면 다 후보, 고를 때는 줄마다 하나씩 돌아가며)
const RULES = [
  { op: '조건 뒤집기 ==→!=', re: /==/g, to: '!=' },
  { op: '조건 뒤집기 !=→==', re: /!=/g, to: '==' },
  { op: '경계 <=→<', re: /<=/g, to: '<' },
  { op: '경계 >=→>', re: />=/g, to: '>' },
  { op: '경계 <→<=', re: / < /g, to: ' <= ' },
  { op: '경계 >→>=', re: / > /g, to: ' >= ' },
  { op: '그리고↔또는 &&→||', re: /&&/g, to: '||' },
  { op: '그리고↔또는 ||→&&', re: /\|\|/g, to: '&&' },
  { op: '부정 빼기 !x→x', re: /!(?=[A-Za-z_(])/g, to: '' },
  { op: '참↔거짓 true→false', re: /\btrue\b/g, to: 'false' },
  { op: '참↔거짓 false→true', re: /\bfalse\b/g, to: 'true' },
  { op: '숫자 +1', re: /(?<![\w.])(\d+)(?![\w.])/g, to: m => String(Number(m) + 1) },
];
// 호출 한 줄 지우기 — 「이름(…);」 꼴의 문장. 대입 · 선언 · return · 흐름 제어는 빼고
const CALL_STMT = /^\s*(?!return\b|if\b|else\b|for\b|while\b|switch\b|do\b|break\b|continue\b|delete\b|new\b)[A-Za-z_][\w:]*(?:(?:\.|->)[A-Za-z_]\w*)*\s*\(.*\)\s*;\s*$/;

function candidatesFor(file, lineNos) {
  const text = fs.readFileSync(path.join(ROOT, file), 'utf8');
  const lines = text.split('\n');
  const out = [];
  for (const no of [...lineNos].sort((a, b) => a - b)) {
    const raw = lines[no - 1];
    if (raw === undefined) continue;
    const s = raw.replace(/\r$/, '');
    if (SKIP_LINE.test(s) || SKIP_ANY.test(s)) continue;
    const { end, mask } = maskOf(s);
    const code = s.slice(0, end);
    for (const rule of RULES) {
      rule.re.lastIndex = 0;
      let m;
      while ((m = rule.re.exec(code))) {
        if (mask[m.index]) continue;
        // 템플릿 꺾쇠(std::vector<int>)는 < 앞뒤에 칸이 없어 규칙에 안 걸린다 · << >> 는 빼기
        if (/[<>]/.test(rule.to === undefined ? '' : m[0]) && (code[m.index - 1] === '<' || code[m.index + m[0].length] === '<' || code[m.index - 1] === '>' || code[m.index + m[0].length] === '>')) continue;
        const to = typeof rule.to === 'function' ? rule.to(m[0]) : rule.to;
        const after = s.slice(0, m.index) + to + s.slice(m.index + m[0].length);
        out.push({ file, line: no, op: rule.op, before: s.trim(), after: after.trim(), apply: after });
      }
    }
    if (CALL_STMT.test(code) && !/=/.test(code.replace(/==|!=|<=|>=/g, '').split('(')[0])) {
      const indent = /^\s*/.exec(s)[0];
      out.push({ file, line: no, op: '호출 한 줄 지우기', before: s.trim(), after: ';', apply: indent + '; // [일부러 틀리기] 호출 지움' });
    }
  }
  return out;
}

// 고르기 — 줄마다 한 개씩 돌아가며(한 줄에 몰리지 않게), 줄 순서는 seed 로 섞는다
function pick(all) {
  let x = seed >>> 0 || 1;
  const rnd = () => { x ^= x << 13; x >>>= 0; x ^= x >>> 17; x ^= x << 5; x >>>= 0; return x / 4294967296; };
  const byLine = new Map();
  for (const c of all) { const k = c.file + ':' + c.line; if (!byLine.has(k)) byLine.set(k, []); byLine.get(k).push(c); }
  const keys = [...byLine.keys()];
  for (let i = keys.length - 1; i > 0; i--) { const j = Math.floor(rnd() * (i + 1)); [keys[i], keys[j]] = [keys[j], keys[i]]; }
  const order = [];
  for (let round = 0; order.length < all.length; round++) {
    for (const k of keys) { const c = byLine.get(k)[round]; if (c) order.push(c); }
  }
  return order;
}

function build(targetList) {
  const r = run('cmake', ['--build', BUILD, '--config', 'Release', '--target', ...targetList, '--parallel']);
  const errs = (r.stdout + r.stderr).split(/\r?\n/).filter(l => / error /.test(l)).slice(0, 3);
  return { ok: r.status === 0, errs };
}

function runTests() {
  const failed = []; const notes = []; let by = '';
  for (const t of tests) {
    const r = run('ctest', ['--test-dir', BUILD, '-C', 'Release', '-R', `^${t}$`, '--no-tests=error', '--output-on-failure']);
    if (r.status !== 0) {
      failed.push(t);
      const lines = (r.stdout || '').split(/\r?\n/);
      const fails = lines.filter(l => /\[FAIL\]|Timeout|Exception/.test(l)).slice(0, 3).map(l => l.trim().slice(0, 160));
      notes.push(...fails);
      by = by || caughtBy(lines);
    }
  }
  return { failed, notes, by };
}

// 무엇으로 잡았나 — 첫 실패 칸이 「…기동」이고 기동 거부를 보는 칸이 아니면 기동 실패
function caughtBy(lines) {
  if (lines.some(l => /\*\*\*\s*Timeout/.test(l))) return '시간 초과';
  const first = lines.find(l => /\[FAIL\]/.test(l));
  if (!first) return '비정상 종료';
  return /기동/.test(first) && !/기동 거부/.test(first) ? '기동 실패' : '칸 실패';
}

// ── 본 실행
if (listOnly) {
  const p = readPending();
  if (p) console.log(`(알림) 지난 실행이 심어 둔 결함이 남아 있음: ${p.file} — 목록만 보는 중이라 안 되돌림`);
} else {
  const owner = acquireLock('mutate ' + args.join(' '));
  if (owner) { console.error(`다른 봇 테스트가 도는 중이라 시작 안 함 — pid ${owner.pid} · ${owner.what}`); process.exit(6); }
  fs.mkdirSync(ORIG, { recursive: true });
  restorePending();
  if (restoreOnly) { console.log('되돌리기 끝 — 서버 exe 는 다시 빌드할 것'); process.exit(0); }
}
const lineMap = targetLines();
let all = [];
for (const [f, set] of lineMap) all = all.concat(candidatesFor(f, set));
const order = pick(all);
console.log(`대상 줄 ${[...lineMap.values()].reduce((a, s) => a + s.size, 0)}줄 · 파일 ${lineMap.size}개 · 결함 후보 ${all.length}개 → 최대 ${max}개 심음 (seed ${seed})`);
if (!all.length) { console.log('미검증 — 심을 자리가 없다(바뀐 서버 줄이 없거나 전부 주석 · 로그)'); process.exit(5); }
if (listOnly) {
  order.slice(0, max * 2).forEach((c, i) => console.log(`${String(i + 1).padStart(2)} ${c.file}:${c.line} [${c.op}]\n     ${c.before}\n  →  ${c.after}`));
  process.exit(0);
}

const started = Date.now();
const results = [];
const originals = new Map(); // file → Buffer
let buildFails = 0;
const allTargets = new Set();
const hash = sourceHash(ROOT);

// 원본부터 통과해야 「실패 = 잡음」이 성립한다. 원본이 실패하면 심은 것마다 잡았다고 나온다
for (const c of order) targetsFor(c.file).forEach(t => allTargets.add(t));
const baseBuild = build([...allTargets, ...tests]);
const baseRun = baseBuild.ok ? runTests() : null;
if (!baseRun || baseRun.failed.length) {
  console.log('미검증 — 결함을 심기 전 원본부터 ' + (baseRun ? '실패: ' + baseRun.failed.join(',') + '\n           ' + baseRun.notes.join('\n           ') : '빌드 실패: ' + baseBuild.errs.join(' · ')));
  process.exit(5);
}
console.log(`원본 통과 확인 (${tests.join(',')}) ${seconds(Date.now() - started)}초`);

for (const c of order) {
  if (results.filter(r => r.status !== 'build_fail').length >= max) break;
  if (buildFails >= max * 2) { console.log('빌드 실패가 너무 많아 멈춤'); break; }
  const abs = path.join(ROOT, c.file);
  if (!originals.has(c.file)) originals.set(c.file, fs.readFileSync(abs));
  const orig = originals.get(c.file);
  const saved = c.file.replace(/[\\/]/g, '__');
  const lines = orig.toString('utf8').split('\n');
  const cr = /\r$/.test(lines[c.line - 1]) ? '\r' : '';
  lines[c.line - 1] = c.apply + cr;
  const mutant = Buffer.from(lines.join('\n'), 'utf8');
  const pending = { file: c.file, saved, line: c.line, op: c.op, mutantSha: sha(mutant) };
  if (!fs.readFileSync(abs).equals(orig)) {   // 앞 결함을 되돌린 뒤 심기 전에 고친 것 — 파일에 결함은 없다
    console.error(`★ 멈춤 — 도는 중에 소스가 바뀌었다: ${c.file}. 이번 결과는 버리고 다시 실행(서버 exe 에 앞 결함이 남았을 수 있으니 다시 빌드)`);
    process.exit(4);
  }
  fs.writeFileSync(path.join(ORIG, saved), orig);
  fs.writeFileSync(PENDING, JSON.stringify(pending));
  const t0 = Date.now();
  let status, note = [], by = '';
  try {
    fs.writeFileSync(abs, mutant);
    // 이번 파일의 서버만이 아니라 전부 — 앞 차례에 공용 코드에 심은 결함이 다른 서버 exe 에 남은 채 다음 결함을 재지 않게
    const b = build([...allTargets, ...tests]);
    if (!b.ok) { status = 'build_fail'; note = b.errs; buildFails++; }
    else {
      const t = runTests();
      status = t.failed.length ? 'killed' : 'survived';
      note = t.failed.length ? [t.failed.join(','), ...t.notes] : [];
      by = t.by;
    }
  } finally {
    if (sha(fs.readFileSync(abs)) !== pending.mutantSha) stopEdited(pending);
    fs.writeFileSync(abs, orig);
    fs.unlinkSync(PENDING);
  }
  const r = { file: c.file, line: c.line, op: c.op, before: c.before, after: c.after, status, by, note, sec: seconds(Date.now() - t0) };
  results.push(r);
  const mark = { killed: `잡음(${by})`, survived: '못 잡음', build_fail: '빌드 실패(뺌)' }[status];
  console.log(`${mark.padEnd(10)} ${c.file}:${c.line} [${c.op}] ${r.sec}초${note.length ? '\n           ' + note.join('\n           ') : ''}`);
}

// 원본으로 다시 빌드 — 결함 든 실행 파일을 남기지 않는다
for (const [f, buf] of originals) {
  const now = fs.readFileSync(path.join(ROOT, f));
  if (!now.equals(buf)) { console.error('복구 확인 실패: ' + f); process.exit(3); }
}
const rb = build([...allTargets, ...tests]);

const killed = results.filter(r => r.status === 'killed').length;
const survived = results.filter(r => r.status === 'survived');
const counted = killed + survived.length;
const score = counted ? Math.round((killed / counted) * 1000) / 10 : null;
// 하나만 세어지면 우연히 잡힌 것과 안 갈린다 — 둘은 세어져야 「검증했다」(--max 1 로 부른 때는 하나)
const enough = counted >= Math.min(2, max);
const summary = {
  stamp: new Date().toISOString(), ok: enough && !survived.length && rb.ok, enough, sourceHash: hash, tests, base: base || null, files: files.length ? files : null, seed, max,
  candidates: all.length, counted, killed, survived: survived.length, buildFail: results.length - counted, score,
  restored: [...originals.keys()].map(f => ({ file: f, sha: sha(originals.get(f)) })), rebuildOk: rb.ok,
  totalSec: seconds(Date.now() - started), results,
};
const stamp = summary.stamp.replace(/[-:]/g, '').replace('T', '-').slice(0, 15);
fs.writeFileSync(path.join(OUT, 'latest.json'), JSON.stringify(summary, null, 2));
const resultFile = path.join(OUT, `result-${stamp}.json`);
fs.writeFileSync(resultFile, JSON.stringify(summary, null, 2));
console.log(`\n잡은 비율 ${killed}/${counted}${score === null ? '' : ` = ${score}%`} · 빌드 실패로 뺀 것 ${summary.buildFail} · ${summary.totalSec}초 · 원본 복구 ${summary.restored.length}파일 · 원본 다시 빌드 ${rb.ok ? 'OK' : '실패'}`);
if (survived.length) {
  console.log('못 잡은 결함 → 테스트 단계로 되돌림(이걸 잡는 칸을 더하거나, 결과가 같은 결함이면 까닭을 적는다):');
  survived.forEach(r => console.log(`  ${r.file}:${r.line} [${r.op}]  ${r.before}  →  ${r.after}`));
}
if (!enough) console.log(`미검증 — 센 결함이 ${counted}개뿐(빌드 실패 ${summary.buildFail}). --max 나 --seed 를 바꾸거나 --files 로 줄을 고를 것`);
console.log('결과 파일: ' + path.relative(ROOT, resultFile).replace(/\\/g, '/'));
process.exit(survived.length ? 1 : !rb.ok ? 3 : enough ? 0 : 5);
