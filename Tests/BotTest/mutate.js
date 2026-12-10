'use strict';
// 일부러 틀리기 자동화 — 서버 코드에 결함을 한 줄씩 심고, 고른 봇 테스트가 그걸 잡는지 본다(공정 「테스트」 뒤 관문)
//   쓰는 법(리포 뿌리에서):
//     node Tests/BotTest/mutate.js --test bot_mail --base <커밋>          그 커밋 뒤 바뀐 서버 줄에만 심는다(공정: 구현 단계가 바꾼 줄)
//     node Tests/BotTest/mutate.js --test bot_mail --files a.cpp,b.cpp:300-360   파일 전체(또는 줄 범위)에서 고른다(이미 있는 코드 점검용)
//     --max 8(심을 결함 수) · --seed 1(고르는 순서 — 같은 값이면 같은 결함) · --test 여러 개는 쉼표(하나라도 실패하면 잡은 것)
//     --list 는 심을 결함 목록만 찍고 빌드 · 실행은 안 한다
//   결과 = 화면 표 + build-vs/mutate-results/latest.json. 종료 값 = 못 잡은 결함이 있으면 1(→ 테스트 단계로 되돌린다)
//   판정: 테스트 실패 = 잡음 · 통과 = 못 잡음 · 빌드 실패 = 셈에서 뺌(다음 후보로)
//   복구: 원본 바이트를 메모리 + build-vs/mutate-results/orig/ 에 두고 결함마다 되돌린다. 도중에 죽었으면 다음 실행이 먼저 되돌린다.
//         git checkout 으로 되돌리지 않는다 — 공정 중에는 구현 단계가 고친 줄이 아직 커밋 전이다
//   왜 8개: 결함 하나 = 서버 증분 빌드 + 테스트 한 번(우편 기준 1분 안팎) — 8개면 10분 안쪽이라 공정 한 바퀴에 끼울 수 있다
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const { spawnSync } = require('child_process');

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
if (!tests.length || (!base && !files.length) || !(max > 0)) {
  console.error('쓰는 법: node Tests/BotTest/mutate.js --test <봇 테스트>[,...] (--base <커밋> | --files <파일>[,...]) [--max 8] [--seed 1] [--list]');
  process.exit(2);
}
for (const t of tests) if (!/^bot_[a-z_]+$/.test(t)) { console.error('테스트 이름이 이상하다: ' + t); process.exit(2); }

const run = (cmd, argv, o = {}) => spawnSync(cmd, argv, Object.assign({ cwd: ROOT, encoding: 'utf8', maxBuffer: 64 << 20 }, o));
const sha = buf => crypto.createHash('sha256').update(buf).digest('hex').slice(0, 12);
const seconds = ms => Math.round(ms / 100) / 10;

// ── 도중에 죽은 실행이 남긴 결함부터 되돌린다
function restorePending() {
  if (!fs.existsSync(PENDING)) return;
  const p = JSON.parse(fs.readFileSync(PENDING, 'utf8'));
  const buf = fs.readFileSync(path.join(ORIG, p.saved));
  fs.writeFileSync(path.join(ROOT, p.file), buf);
  fs.unlinkSync(PENDING);
  console.log(`지난 실행이 남긴 결함을 되돌림: ${p.file} (원본 ${sha(buf)})`);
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
  const failed = []; const notes = [];
  for (const t of tests) {
    const r = run('ctest', ['--test-dir', BUILD, '-C', 'Release', '-R', `^${t}$`, '--output-on-failure']);
    if (r.status !== 0) {
      failed.push(t);
      const fails = (r.stdout || '').split(/\r?\n/).filter(l => /\[FAIL\]|Timeout|Exception/.test(l)).slice(0, 3).map(l => l.trim().slice(0, 160));
      notes.push(...fails);
    }
  }
  return { failed, notes };
}

// ── 본 실행
fs.mkdirSync(ORIG, { recursive: true });
restorePending();
const lineMap = targetLines();
let all = [];
for (const [f, set] of lineMap) all = all.concat(candidatesFor(f, set));
const order = pick(all);
console.log(`대상 줄 ${[...lineMap.values()].reduce((a, s) => a + s.size, 0)}줄 · 파일 ${lineMap.size}개 · 결함 후보 ${all.length}개 → 최대 ${max}개 심음 (seed ${seed})`);
if (!all.length) { console.log('심을 자리가 없다(바뀐 서버 줄이 없거나 전부 주석 · 로그)'); process.exit(0); }
if (listOnly) {
  order.slice(0, max * 2).forEach((c, i) => console.log(`${String(i + 1).padStart(2)} ${c.file}:${c.line} [${c.op}]\n     ${c.before}\n  →  ${c.after}`));
  process.exit(0);
}

const started = Date.now();
const results = [];
const originals = new Map(); // file → Buffer
let buildFails = 0;
const allTargets = new Set();
for (const c of order) {
  if (results.filter(r => r.status !== 'build_fail').length >= max) break;
  if (buildFails >= max * 2) { console.log('빌드 실패가 너무 많아 멈춤'); break; }
  const abs = path.join(ROOT, c.file);
  if (!originals.has(c.file)) originals.set(c.file, fs.readFileSync(abs));
  const orig = originals.get(c.file);
  const saved = c.file.replace(/[\\/]/g, '__');
  fs.writeFileSync(path.join(ORIG, saved), orig);
  fs.writeFileSync(PENDING, JSON.stringify({ file: c.file, saved }));
  const t0 = Date.now();
  let status, note = [];
  try {
    const lines = orig.toString('utf8').split('\n');
    const cr = /\r$/.test(lines[c.line - 1]) ? '\r' : '';
    lines[c.line - 1] = c.apply + cr;
    fs.writeFileSync(abs, Buffer.from(lines.join('\n'), 'utf8'));
    const targets = targetsFor(c.file);
    targets.forEach(t => allTargets.add(t));
    const b = build([...targets, ...tests]);
    if (!b.ok) { status = 'build_fail'; note = b.errs; buildFails++; }
    else {
      const t = runTests();
      status = t.failed.length ? 'killed' : 'survived';
      note = t.failed.length ? [t.failed.join(','), ...t.notes] : [];
    }
  } finally {
    fs.writeFileSync(abs, orig);
    fs.unlinkSync(PENDING);
  }
  const r = { file: c.file, line: c.line, op: c.op, before: c.before, after: c.after, status, note, sec: seconds(Date.now() - t0) };
  results.push(r);
  const mark = { killed: '잡음', survived: '못 잡음', build_fail: '빌드 실패(뺌)' }[status];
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
const summary = {
  stamp: new Date().toISOString(), tests, base: base || null, files: files.length ? files : null, seed, max,
  candidates: all.length, counted, killed, survived: survived.length, buildFail: results.length - counted, score,
  restored: [...originals.keys()].map(f => ({ file: f, sha: sha(originals.get(f)) })), rebuildOk: rb.ok,
  totalSec: seconds(Date.now() - started), results,
};
const stamp = summary.stamp.replace(/[-:]/g, '').replace('T', '-').slice(0, 15);
fs.writeFileSync(path.join(OUT, 'latest.json'), JSON.stringify(summary, null, 2));
fs.writeFileSync(path.join(OUT, `result-${stamp}.json`), JSON.stringify(summary, null, 2));
console.log(`\n잡은 비율 ${killed}/${counted}${score === null ? '' : ` = ${score}%`} · 빌드 실패로 뺀 것 ${summary.buildFail} · ${summary.totalSec}초 · 원본 복구 ${summary.restored.length}파일 · 원본 다시 빌드 ${rb.ok ? 'OK' : '실패'}`);
if (survived.length) {
  console.log('못 잡은 결함 → 테스트 단계로 되돌림(이걸 잡는 칸을 더하거나, 결과가 같은 결함이면 까닭을 적는다):');
  survived.forEach(r => console.log(`  ${r.file}:${r.line} [${r.op}]  ${r.before}  →  ${r.after}`));
}
process.exit(survived.length ? 1 : (rb.ok ? 0 : 3));
