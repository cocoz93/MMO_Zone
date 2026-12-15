'use strict';
// 리포 뿌리 · 공정 폴더 · 결과 폴더 · 설정 · 끝 코드 — 뿌리를 찾는 길은 여기 한 곳이다(플랜 6.4)
//   공정의 사본(돌연변이 시험이 build-vs/perf-runs/mutate/<번호>/ 에 복사해 돌린다)은 두 단 위가 리포 뿌리가 아니라서
//   PERF_REPO_ROOT 로 뿌리를 넘긴다. 없으면 공정 폴더(Tools/PerfPipeline)의 두 단 위
const fs = require('fs');
const path = require('path');

const TOOL = path.resolve(__dirname, '..');   // Tools/PerfPipeline — 사본이면 사본 폴더
function repoRoot() { return process.env.PERF_REPO_ROOT ? path.resolve(process.env.PERF_REPO_ROOT) : path.resolve(TOOL, '..', '..'); }
const runsDir = (root = repoRoot()) => path.join(root, 'build-vs', 'perf-runs');      // 결과물은 전부 여기 — git 무시(.gitignore build-*/)
const nativeBuildDir = (root = repoRoot()) => path.join(root, 'build-vs', 'perf-native');
const pipelineDir = (root = repoRoot()) => path.join(root, 'Tools', 'Pipeline');       // 컨텐츠 공정 — guard.js · pipeline.json 을 상대 경로로 읽는다
const botCommon = (root = repoRoot()) => path.join(root, 'Tests', 'BotTest', 'bot-tool-common.js');   // 잠금 · SOURCE_DIRS — 고치지 않고 불러 쓴다

// 끝 코드 — 부르는 쪽(컨텐츠 공정 · 시험 · 사람)이 읽는 약속이라 여기 한 곳에만 적는다
const EXIT = {
  ok: 0,            // 정상 끝(판정이 「기각」이어도 공정은 정상으로 끝난 것)
  blocked: 1,       // 수정이 막힘 — 범위 검사 · 결과 같음에서 걸림(플랜 5절 「종료 1」)
  cannotStart: 2,   // 시작 못 함 — 사용법 · 약속 빠짐 · 준비물 빠짐
  hashFail: 3,      // 지문 읽기 실패 — 값을 내지 않는다
  unreadable: 4,    // 못 읽음 — 보고가 비었거나 지나간 양이 0(0 으로 읽지 않는다)
  stopped: 5,       // 공정이 멈춤 — 오염 2연속 · 판을 못 얻음 · 옛 것이 못 버팀
  locked: 6,        // PC 잠금을 남이 쥠(봇 테스트 실행기와 같은 값)
};

// 설정 — 숫자는 perf-pipeline.json 한 곳에만. 잎이 { value, why } 이면 value 로 펴서 돌려준다(까닭은 whyOf 로)
const CONFIG_FILE = path.join(TOOL, 'perf-pipeline.json');
let cache = null;
function rawConfig() { return (cache = cache || JSON.parse(fs.readFileSync(CONFIG_FILE, 'utf8'))); }
function flatten(x) {
  if (Array.isArray(x)) return x.map(flatten);
  if (!x || typeof x !== 'object') return x;
  if (Object.prototype.hasOwnProperty.call(x, 'value') && Object.prototype.hasOwnProperty.call(x, 'why')) return flatten(x.value);
  const o = {};
  for (const [k, v] of Object.entries(x)) if (k !== 'comment') o[k] = flatten(v);
  return o;
}
function config() { return flatten(rawConfig()); }
function whyOf(dotted) {
  let x = rawConfig();
  for (const k of dotted.split('.')) x = x && x[k];
  return x && typeof x === 'object' && 'why' in x ? x.why : null;
}

module.exports = { TOOL, repoRoot, runsDir, nativeBuildDir, pipelineDir, botCommon, EXIT, config, whyOf, CONFIG_FILE };
