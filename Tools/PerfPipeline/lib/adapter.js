'use strict';
// 연결부 약속 검사(플랜 2.3) — 몸통은 아래 열넷만 부른다. 하나라도 빠지거나 꼴이 틀리면 「약속 빠짐: <이름>」으로 시작을 막는다(종료 2)
//   연결부 파일은 객체를 그대로 내보내거나 create(ctx) 를 내보낸다 — 작업 폴더처럼 판마다 달라지는 값은 create 가 받는다
//   이 파일은 서버 이름을 모른다. 찾는 곳 = 이름이면 adapters/<이름>.js, 경로면 그 파일
const fs = require('fs');
const path = require('path');
const { TOOL, config } = require('./paths');

const isFn = v => typeof v === 'function';
const isObj = v => !!v && typeof v === 'object' && !Array.isArray(v);
const isStr = v => typeof v === 'string' && v.length > 0;

// 꼴 검사 — 맞으면 null, 아니면 까닭. 「빠짐」(키가 없음)과 「틀림」(있는데 꼴이 다름)을 가른다
const SCENE_KEYS = { name: isStr, warmup: v => Number.isFinite(v) && v >= 0, window: v => Number.isFinite(v) && v > 0, required: v => typeof v === 'boolean', kind: isStr };
const SHAPES = {
  string: v => (isStr(v) ? null : '빈 글자가 아닌 문자열이어야 함'),
  array: v => (Array.isArray(v) ? null : '배열이어야 함'),
  function: v => (isFn(v) ? null : '함수여야 함'),
  // 약속 4 — run(묶음, 장면, 판 폴더, 판 인자). 판 인자 = { seq(띄운 차례) · role(old · new) · pair(쌍 자리) · attempt } — 판마다 다른 값을 넘길 자리
  //   (표적의 --drift-pct 는 판 순번을, --jitter-pct 는 판마다 다른 씨앗을 받아야 흔들림이 된다). 넷째 매개변수가 없으면 넘겨도 버려지므로 꼴 틀림.
  //   기본값을 붙이면(perRun = {}) 함수 길이가 셋으로 줄어 걸린다 — 기본값 없이 적는다
  runFn: v => (!isFn(v) ? '함수여야 함' : v.length < 4 ? '판 인자(넷째 매개변수)를 받지 않음 — run(묶음, 장면, 판 폴더, 판 인자) 꼴로 기본값 없이 적을 것' : null),
  object: v => (isObj(v) ? null : '객체여야 함'),
  objectOrNull: v => (v === null || isObj(v) ? null : '객체이거나 null(그 관문은 「미검증」)이어야 함'),
  stringOrArray: v => (typeof v === 'string' || (Array.isArray(v) && v.every(s => typeof s === 'string')) ? null : '문자열이나 문자열 배열이어야 함'),
  // 약속 3 — 장면마다 이름 · 준비 시간 · 측정 구간 · 머지 전 필수인가 · 종류(지금은 synthetic 뿐 — 9절의 재생 장면이 들어올 자리)
  scenes: v => {
    if (!Array.isArray(v) || !v.length) return '장면이 하나 이상 든 배열이어야 함';
    for (const [i, s] of v.entries()) {
      if (!isObj(s)) return `장면 ${i} 가 객체가 아님`;
      for (const [k, ok] of Object.entries(SCENE_KEYS)) if (!ok(s[k])) return `장면 ${s.name || i} 의 ${k} 가 ${k in s ? '꼴이 틀림' : '빠짐'}`;
    }
    const names = v.map(s => s.name);
    if (new Set(names).size !== names.length) return '장면 이름이 겹침';
    return null;
  },
  // 약속 6 — 판정 지표 · 보조 지표의 이름과 방향, 부하 통제 지표, 고친 파일 → 판정 지표 규칙
  metrics: v => {
    if (!isObj(v)) return '객체여야 함';
    for (const k of ['primary', 'secondary']) {
      if (!isObj(v[k])) return `${k} 가 ${k in v ? '객체가 아님' : '빠짐'}`;
      if (!isStr(v[k].name)) return `${k}.name 이 빠짐`;
      if (v[k].better !== 'lower' && v[k].better !== 'higher') return `${k}.better 는 lower · higher 중 하나`;
    }
    if (!Array.isArray(v.control)) return 'control(부하 통제 지표 목록)이 배열이 아님';
    if (!isFn(v.pick)) return 'pick(고친 파일 → 판정 지표 이름)이 함수가 아님';
    return null;
  },
  sameMode: v => (['exact', 'counts', 'invariants'].includes(v) ? null : 'exact · counts · invariants 중 하나여야 함'),
  // counts 일 때만 숫자가 뜻이 있다 — 다른 방식은 null 로 「해당 없음」을 밝힌다(키를 빼면 빠짐)
  minKinds: v => (v === null || (Number.isInteger(v) && v >= 1) ? null : '1 이상 정수이거나 null 이어야 함'),
  gateProfile: v => {
    if (!isObj(v)) return '객체여야 함';
    if (v.mode !== 'enforce' && v.mode !== 'record') return 'mode 는 enforce · record 중 하나';
    if (typeof v.cooldown !== 'boolean') return 'cooldown(판 뒤 잔열 기다림이 필요한가)이 참 · 거짓이 아님';
    return null;
  },
  longrun: v => {
    if (!isObj(v)) return '객체여야 함';
    if (!isStr(v.scene)) return 'scene 이 빠짐';
    if (!(Number.isFinite(v.length) && v.length > 0)) return 'length(판 길이)가 양수가 아님';
    // memory(보고) → 구간 끝마다 [{ at, bytes }](구간 수 = 설정 longrun.segments · 어느 메모리를 셀지는 연결부가 정한다 — lib/longrun.js 가 bytes 로 판정)
    if (!isFn(v.memory)) return 'memory(보고 → 구간별 메모리 표본)가 함수가 아님';
    return null;
  },
  tsan: v => {
    if (v === null) return null;   // 그 관문은 「미검증」
    if (!isObj(v)) return '객체이거나 null 이어야 함';
    for (const k of ['build', 'run', 'coverage']) if (!isFn(v[k])) return `${k} 가 함수가 아님`;
    return null;
  },
};

const PROMISES = [
  { no: 1, what: '작업 폴더 · 고쳐도 되는 경로 · 금지 경로', keys: { name: 'string', workDir: 'string', allow: 'array', deny: 'array' } },
  { no: 2, what: '실행 묶음 빌드', keys: { build: 'function' } },
  { no: 3, what: '장면 목록', keys: { scenes: 'scenes' } },
  { no: 4, what: '띄우기 · 끄기', keys: { run: 'runFn', stop: 'function' } },
  { no: 5, what: '판 보고 읽기', keys: { report: 'function' } },
  { no: 6, what: '지표', keys: { metrics: 'metrics' } },
  { no: 7, what: '결과 같음 녹음', keys: { capture: 'function', sameMode: 'sameMode', minKinds: 'minKinds', invariants: 'array' } },
  { no: 8, what: '표본 대상 · 서버 자기 시계', keys: { sampleTarget: 'function', selfClock: 'function' } },
  { no: 9, what: '관문 방식', keys: { gateProfile: 'gateProfile' } },
  { no: 10, what: '여러 스레드 경로 · TSAN', keys: { threadedPaths: 'array', tsan: 'tsan' } },
  { no: 11, what: '장시간 판', keys: { longrun: 'longrun' } },
  { no: 12, what: '중단 뒤 원래대로', keys: { restore: 'function' } },
  { no: 13, what: '수정기 지침', keys: { fixRules: 'stringOrArray' } },
  { no: 14, what: '준비 확인', keys: { ready: 'function' } },
];
const KEYS = PROMISES.flatMap(p => Object.keys(p.keys));
// 선택 칸 — 없어도 되지만 있으면 꼴이 맞아야 한다(틀린 채 두면 판을 다 돌고 나서야 드러난다)
//   source = { dirs, required } — 판 앞뒤로 소스 지문을 셀 폴더(없으면 공정이 든 리포의 SOURCE_DIRS 규칙)
const OPTIONAL = {
  source: v => {
    const strs = x => Array.isArray(x) && x.length > 0 && x.every(isStr);
    if (!isObj(v)) return '객체여야 함';
    if (!strs(v.dirs)) return 'dirs 가 글자 하나 이상의 배열이 아님';
    if (v.required !== undefined && !strs(v.required)) return 'required 가 글자 하나 이상의 배열이 아님';
    return null;
  },
};

// 문제 목록 — 비었으면 약속을 다 채운 것. 줄마다 「약속 빠짐: <키> (약속 n …)」 또는 「약속 틀림: <키> — 까닭 (약속 n …)」
function problems(a) {
  if (!isObj(a)) return ['약속 틀림: 연결부 — 객체를 내보내지 않음'];
  const out = [];
  for (const p of PROMISES) {
    for (const [k, shape] of Object.entries(p.keys)) {
      const tag = `(약속 ${p.no} ${p.what})`;
      if (!(k in a) || a[k] === undefined) { out.push(`약속 빠짐: ${k} ${tag}`); continue; }
      const why = SHAPES[shape](a[k]);
      if (why) out.push(`약속 틀림: ${k} — ${why} ${tag}`);
    }
  }
  for (const [k, shape] of Object.entries(OPTIONAL)) {
    if (a[k] === undefined) continue;
    const why = shape(a[k]);
    if (why) out.push(`약속 틀림: ${k} — ${why} (선택 칸)`);
  }
  // 방식에 따라 같이 있어야 하는 것(약속 7) — counts 는 최소 종류 수, invariants 는 불변 조건이 하나 이상
  if (a.sameMode === 'counts' && !Number.isInteger(a.minKinds)) out.push('약속 틀림: minKinds — counts 방식은 최소 종류 수가 있어야 함 (약속 7 결과 같음 녹음)');
  if (a.sameMode === 'invariants' && Array.isArray(a.invariants) && !a.invariants.length) out.push('약속 틀림: invariants — invariants 방식은 불변 조건이 하나 이상이어야 함 (약속 7 결과 같음 녹음)');
  return out;
}

class AdapterError extends Error { constructor(lines) { super(lines.join('\n')); this.lines = lines; } }

// 이름이나 경로로 연결부를 올리고 약속을 검사한다 — 어긋나면 AdapterError(실행기가 종료 2 로 바꾼다)
function resolveFile(spec) {
  if (!isStr(spec)) return null;
  if (spec.includes('/') || spec.includes('\\') || spec.endsWith('.js')) return path.resolve(spec);
  return path.join(TOOL, 'adapters', spec + '.js');
}
function loadAdapter(spec, ctx = {}) {
  const file = resolveFile(spec);
  if (!file) throw new AdapterError(['연결부를 안 줌 — --adapter <이름|파일>']);
  if (!fs.existsSync(file)) throw new AdapterError([`연결부를 못 찾음: ${spec} (${file})`]);
  let mod;
  try { mod = require(file); } catch (e) { throw new AdapterError([`연결부를 못 올림: ${file} — ${e.message.split('\n')[0]}`]); }
  // ctx.lib — 다른 리포에 든 연결부는 ../lib 를 못 부르므로 묶음 쓰기 · 지문 셈을 건네준다(연결부가 따로 짜면 지문 꼴이 어긋난다)
  const { writeBundle } = require('./measure'), { sourceHash, fileSha } = require('./srchash');
  const a = isFn(mod.create) ? mod.create(Object.assign({ lib: { writeBundle, sourceHash, fileSha, config } }, ctx)) : mod;
  const bad = problems(a);
  if (bad.length) throw new AdapterError(bad);
  return a;
}

module.exports = { PROMISES, KEYS, problems, loadAdapter, AdapterError };
