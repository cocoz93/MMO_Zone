'use strict';
// 부하 기준(12-17 사용자 결정) — 한계 찾기(lib/limit.js)가 찾은 「몇 명에서 무너지나」를 판 묶음 뿌리의 limit.json 에 연결부 · 장면마다 하나 적고(마을 · 사냥터는 한계가 다르다),
//   판마다 인원을 그 값의 비율로 정한다 — 커밋 비교 = 한계 × limit.share(70%) · 여유 판 = 한계 × limit.headroomShare(90%) (perf-pipeline.json 까닭)
//   기록이 없거나 못 읽으면 인원을 못 정한다 — 리포 값으로 조용히 떨어지지 않는다(perf.js limit 을 먼저)
//   한계는 그 장면의 조건(맵 크기 · 막힌 칸 · 몬스터 · 더미 행동)에 묶인 값이다 — 연결부가 load.basis(장면, 묶음 폴더) 로 조건 지문을 내면 한계와 같이 적고,
//     지금 묶음의 지문과 다르면 옛 한계를 안 쓴다(다시 찾으라고 멈춤 — 인사이트집 거르기-02 「새 요소가 들어오면 옛 잣대를 다시」)
//   판마다 인원을 못 바꾸는 연결부(load 없음 — 시험용 target · scripted)는 이 파일을 안 거친다
const fs = require('fs');
const path = require('path');
const { runsDir } = require('./paths');

const limitFile = root => path.join(runsDir(root), 'limit.json');
// 부하 크기에 붙이는 말 — 연결부가 load.label 을 내면 그것(방 수로 재는 서버), 없으면 「명」. 화면 글에만 쓴다(흔들림 표본의 열쇠는 안 바꾼다 — 옛 표본이 무효가 된다)
const unitOf = adapter => (adapter && adapter.load && adapter.load.label) || '명';
const keyOf = (name, scene) => `${name}|${scene}`;

// 돌려주는 것 = { entry } · 없으면 { none: 까닭 } · 파일이 깨졌으면 { bad: 까닭 } — 「없음」과 「못 읽음」을 가른다
function readLimit(root, name, scene) {
  const f = limitFile(root);
  if (!fs.existsSync(f)) return { none: `한계 기록 파일이 없음(${f})` };
  let all;
  try { all = JSON.parse(fs.readFileSync(f, 'utf8')); } catch (e) { return { bad: `한계 기록을 못 읽음(${f}) — ${e.message}` }; }
  const e = all && all[keyOf(name, scene)];
  if (!e) return { none: `한계 기록에 ${keyOf(name, scene)} 이 없음(${f})` };
  if (!Number.isInteger(e.limit) || e.limit <= 0) return { bad: `한계 기록의 ${keyOf(name, scene)} 값이 양의 정수가 아님: ${e.limit}` };
  return { entry: e };
}
function saveLimit(root, name, scene, entry) {
  const f = limitFile(root);
  let all = {};
  if (fs.existsSync(f)) { try { all = JSON.parse(fs.readFileSync(f, 'utf8')); } catch (e) { throw new Error(`한계 기록을 못 읽어 덮지 않음(${f}) — ${e.message}`); } }
  all[keyOf(name, scene)] = entry;
  fs.mkdirSync(path.dirname(f), { recursive: true });
  fs.writeFileSync(f, JSON.stringify(all, null, 2) + '\n');
  return f;
}
// 장면 조건 지문 — { basis: 글자 } · 연결부가 안 내면 { basis: null }(조건을 안 봄) · 못 내면 { why }. dir = 그 판이 쓸 실행 묶음 폴더(표 · 설정 사본이 든 곳)
function basisOf(adapter, scene, dir) {
  if (!adapter || !adapter.load || adapter.load.basis === undefined) return { basis: null };
  let b;
  try { b = adapter.load.basis(scene, dir); } catch (e) { return { why: `장면 조건 지문을 못 냄(${scene}) — ${e.message}` }; }
  return typeof b === 'string' && b ? { basis: b } : { why: `장면 조건 지문이 글자가 아님(${scene}): ${b}` };
}
// 비율 → 인원(내림). 돌려주는 것 = { load, limit, share, basis } · 못 정하면 { why }
function loadAt(root, adapter, scene, share, dir) {
  if (!(typeof share === 'number' && share > 0 && share <= 1)) return { why: `비율이 0 초과 1 이하가 아님: ${share}` };
  const r = readLimit(root, adapter.name, scene);
  if (!r.entry) return { why: `${r.none || r.bad} — perf.js limit 으로 한계를 먼저 찾을 것` };
  const now = basisOf(adapter, scene, dir);
  if (now.why) return { why: now.why };
  if (now.basis && now.basis !== r.entry.basis) return { why: `${r.entry.basis ? `장면 조건이 한계를 잰 때와 다름(잰 때 ${r.entry.basis} · 이 묶음 ${now.basis})` : '한계 기록에 장면 조건 지문이 없음'} — 옛 한계를 안 씀. perf.js limit 으로 다시 찾을 것` };
  const load = Math.floor(r.entry.limit * share);
  if (load < 1) return { why: `한계 ${r.entry.limit} × ${share} 가 1${unitOf(adapter)} 미만` };
  return { load, limit: r.entry.limit, share, basis: now.basis };
}
// 커밋 비교 인원 — 연결부가 판마다 인원을 못 바꾸면 null(리포 값 그대로 · 시험용 연결부)
const compareLoad = (root, adapter, cfg, scene, dir) => (adapter && adapter.load ? loadAt(root, adapter, scene, cfg.limit.share, dir) : null);

module.exports = { unitOf, limitFile, readLimit, saveLimit, basisOf, loadAt, compareLoad };
