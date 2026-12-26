'use strict';
// 컨텐츠 공정 연결(플랜 7절 조각 17) — 머지 전 단계(주요 테스트)에 꽂는 성능 검사 · 판정은 기계가 낸다(사람이 「해당 없음」을 고르지 않는다)
//   check  — 기준 묶음(build-vs/perf-runs/baseline/)과 지금 작업 폴더의 빌드를 필수 장면마다 교대 비교(4.4 다른 장면 규칙 — 느려짐만 막는다)하고
//            결과 파일 한 장 build-vs/pipeline-checks/perf-<시각>.json(Tools/Pipeline/record-check.js:20-32 꼴 — kind · ok · exit · sourceHash · at)에
//            성능 지문 · 기준 · 대상 묶음 지문 · 연결부 이름 · 돈 장면 · 필수 장면 · 설정 지문 · 끝까지 돎 · 장면마다 쌍 차와 문턱을 더한다
//            ok = 필수 장면을 전부 끝까지 돌았고 · 느려짐이 없고 · 못 버팀 · 못 읽음 · 근거 부족 · 미결이 없고 · 도는 중 성능 지문이 안 바뀜
//            결과 같음 · 「옛 것과 같은 처리량」은 안 본다 — 컨텐츠는 결과를 바꾸는 것이 일이고 그 검증은 컨텐츠 공정의 시험 몫
//            통과하면 대상 묶음이 다음 기준이 된다. --init = 비교 없이 지금 빌드를 기준으로(기준이 이미 있으면 거부 — 「느려졌지만 받아들인다」는 사람이 기준 폴더를 치우는 것으로만)
//   verify — 물음 하나: 지금 성능 지문으로 통과한 check 결과가 있는가. 결과 파일마다 대조 — 성능 지문이 지금 것 · 연결부가 Tools/Pipeline/pipeline.json 의
//            checks.perf.adapter(target · scripted 같은 시험용 이름은 그 칸에 못 둔다) · 그 연결부의 필수 장면이 다 있음 · 끝까지 돎 · ok
//            통과 끝줄은 「이 소스로 잰 결과」(컨텐츠 공정 소스 지문까지 같음) 또는 「서버 쪽이 안 바뀜 — 지난 결과」(시험 · 웹만 바뀜 — 기계가 내는 「해당 없음」)
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const { EXIT, botCommon, pipelineDir, runsDir } = require('./paths');
const { perfHash } = require('./srchash');
const { readBundle } = require('./measure');
const { compareScene } = require('./compare');
const { headroom } = require('./limit');

const REFUSED = ['target', 'scripted'];   // 시험용 연결부 — 머지 전 검사의 연결부로 못 둔다
const checksDir = root => path.join(root, 'build-vs', 'pipeline-checks');
const baselineDir = root => path.join(runsDir(root), 'baseline');
const readJson = f => { try { return JSON.parse(fs.readFileSync(f, 'utf8')); } catch { return null; } };
const stamp = (at = new Date()) => new Date(at - at.getTimezoneOffset() * 60000).toISOString().replace(/[-:]/g, '').replace('T', '-').slice(0, 15);   // record-check.js 와 같은 꼴

// 컨텐츠 공정의 소스 지문(그 리포의 bot-tool-common.js — record-check.js 가 결과 파일에 적는 값과 같은 함수). 못 부르면 null
function contentHash(root) {
  try { return require(botCommon(root)).sourceHash(root); } catch { return null; }
}
// 머지 전 검사의 연결부 이름 — Tools/Pipeline/pipeline.json 의 checks.perf.adapter
function expectedAdapter(root) {
  const f = path.join(pipelineDir(root), 'pipeline.json');
  const j = readJson(f);
  const name = j && j.checks && j.checks.perf && j.checks.perf.adapter;
  if (typeof name !== 'string' || !name) return { why: `${f} 에 checks.perf.adapter 가 없음` };
  if (REFUSED.includes(name)) return { why: `checks.perf.adapter 가 시험용 연결부(${name}) — 실서버 연결부 이름이어야 함` };
  return { name };
}
// 설정 지문 — 판정에 들어가는 설정(쌍 수 · 순서 · 문턱 규칙)과 --set. 기록용(verify 는 안 본다)
const settingsHash = (cfg, set) => crypto.createHash('sha256').update(JSON.stringify({ set, compare: cfg.compare, judge: cfg.judge })).digest('hex').slice(0, 12);

// 묶음 사본 — 기준 폴더 자리(<판 묶음 뿌리>/baseline)에만 쓴다. 다른 자리를 받으면 예외(지우기 전에 자리를 본다)
function putBaseline(root, bundle, meta) {
  const dst = baselineDir(root);
  if (path.resolve(path.dirname(dst)) !== path.resolve(runsDir(root)) || path.basename(dst) !== 'baseline') throw new Error(`기준 자리가 아님: ${dst}`);
  const tmp = dst + '.new';
  fs.rmSync(tmp, { recursive: true, force: true });
  fs.cpSync(bundle.dir, tmp, { recursive: true });
  const rb = readBundle(tmp);
  if (!rb.ok || rb.changed.length || Object.keys(rb.bundle.files).some(n => !fs.existsSync(path.join(tmp, n)))) throw new Error(`기준 사본이 묶음과 다름 — ${rb.why || rb.changed.join(' · ') || '빠진 파일'}`);
  fs.writeFileSync(path.join(tmp, 'baseline.json'), JSON.stringify(Object.assign({ hash: bundle.hash, source: bundle.source || null, from: bundle.dir, at: new Date().toISOString() }, meta), null, 2) + '\n');
  fs.rmSync(dst, { recursive: true, force: true });
  fs.renameSync(tmp, dst);
  return dst;
}

// 장면 하나의 결과 → 끝까지 돌았나 · 통과인가
//   compareScene(mode 'other')의 판정 = ok · rejected(느려짐) · unreadable · insufficient, 묶음이 다 못 돌면 그 상태(newFailed · oldFailed · noRun · contam2 · stopped …)
function sceneResult(rec) {
  const v = rec.verdict || {};
  const last = (rec.batches || [])[rec.batches.length - 1];
  const complete = !!last && last.status === 'done';
  return { scene: rec.scene, kind: v.kind, label: v.label, why: v.why || null, complete, ok: complete && v.kind === 'ok',
    gains: v.gains || null, median_gain: Number.isFinite(v.median_gain) ? v.median_gain : null, S: Number.isFinite(v.S) ? v.S : null, N: rec.N, batches: (rec.batches || []).length };
}
// 끝 코드 — 통과 0 · 느려짐 · 여유 줄어듦 1(막힘) · 근거 부족 · 한계 기록 없음 2 · 못 읽음 4 · 끝까지 못 돎 · 소스가 도중에 바뀜 5
function exitOfCheck(out) {
  if (out.ok) return EXIT.ok;
  if (out.changed_during) return EXIT.stopped;
  const ks = out.results.map(r => r.kind);
  if (out.results.some(r => !r.complete && r.kind !== 'insufficient' && r.kind !== 'unreadable')) return EXIT.stopped;
  if (ks.includes('insufficient')) return EXIT.cannotStart;
  if (ks.includes('unreadable')) return EXIT.unreadable;
  for (const hr of Object.values(out.headroom || {})) {   // 여유 판 — 줄어듦(failed)은 막힘 · 판정 못 함은 그 갈래
    if (hr.ok) continue;
    switch (hr.kind) {
      case 'failed': case 'skipped': break;
      case 'unreadable': return EXIT.unreadable;
      case 'noLimit': case 'cannotStart': return EXIT.cannotStart;
      default: return EXIT.stopped;
    }
  }
  return EXIT.blocked;
}

// check — 부르는 쪽(perf.js)이 잠금 · 관문 · 판 묶음을 준비한다. build = () => 지금 작업 폴더의 묶음
async function checkCore({ root, adapter, init = false, build, base, log = () => {}, compare = compareScene }) {   // compare = 시험이 바꿔 끼우는 자리
  const h0 = perfHash(root);
  if (!h0.ok) return { exit: EXIT.hashFail, why: h0.why };
  const B = baselineDir(root);
  const has = fs.existsSync(path.join(B, 'bundle.json'));
  if (init && has) return { exit: EXIT.cannotStart, why: `기준 묶음이 이미 있음 — ${B} (「느려졌지만 받아들인다」는 사람이 그 폴더를 치우고 다시 --init)` };
  if (!init && !has) return { exit: EXIT.cannotStart, why: `기준 묶음이 없음 — ${B} · 처음 한 번은 perf.js check --init` };
  let oldB = null;
  if (!init) {
    const rb = readBundle(B);
    const meta = readJson(path.join(B, 'baseline.json')) || {};
    if (!rb.ok) return { exit: EXIT.cannotStart, why: rb.why };
    if (rb.changed.length) return { exit: EXIT.stopped, why: `기준 묶음의 파일이 기록과 다름 — ${rb.changed.join(' · ')}` };
    if (meta.adapter !== adapter.name) return { exit: EXIT.cannotStart, why: `기준 묶음은 연결부 ${meta.adapter || '모름'} 것 — 이번 연결부 ${adapter.name}` };
    oldB = rb.bundle;
  }
  let newB;
  try { newB = await build(); } catch (e) { return { exit: EXIT.cannotStart, why: '실행 묶음 빌드 실패 — ' + e.message }; }
  if (init) {
    const dst = putBaseline(root, newB, { adapter: adapter.name, perfHash: h0.hash, init: true });
    log(`기준 묶음을 굳힘(비교 없음) — ${newB.hash.slice(0, 12)} → ${dst}`);
    return { exit: EXIT.ok, baseline: dst, init: true };
  }
  const required = adapter.scenes.filter(s => s.required).map(s => s.name);
  if (!required.length) return { exit: EXIT.cannotStart, why: `연결부 ${adapter.name} 에 필수 장면이 없음` };
  log(`성능 검사 — ${adapter.name} · 기준 ${oldB.hash.slice(0, 12)} · 대상 ${newB.hash.slice(0, 12)} · 필수 장면 ${required.join(' · ')}`);
  const results = [];
  for (const scene of required) {
    const rec = await compare(Object.assign({}, base, { adapter, scene, mode: 'other', oldB, newB }));
    const r = sceneResult(rec);
    results.push(r);
    log(`  ${scene}: ${r.label || r.kind}${r.why ? ' — ' + r.why : ''}${r.gains ? ` · 쌍 차 ${r.gains.map(g => g.toFixed(2)).join(' · ')} · 문턱 S ${r.S}%` : ''}`);
  }
  // 여유 판(12-17 사용자 결정) — 대상 묶음이 필수 장면마다 한계 × limit.headroomShare(90%) 에서도 버티나(통과 · 실패만 · lib/limit.js headroom)
  //   hr = { <장면>: 결과 }. 비교에서 이미 막혔거나 앞 장면이 못 버텼으면 그 뒤는 안 돈다(skipped — 결과를 안 바꾼다). 판마다 인원을 못 바꾸는 연결부는 null
  let hr = null;
  if (adapter.load) {
    hr = {};
    let skip = results.every(r => r.ok) ? null : '교대 비교에서 이미 막힘';
    for (const scene of required) {
      const h = hr[scene] = skip ? { kind: 'skipped', ok: false, complete: false, label: '안 돎', why: skip, scene }
        : await headroom(Object.assign({}, base, { adapter, bundle: newB, scene, root }));
      log(`  여유 판 ${scene}: ${h.label}${h.load ? ` · ${h.load}명(한계 ${h.limit} × ${h.share})` : ''}${h.why ? ' — ' + h.why : ''}`);
      if (!skip && !h.ok) skip = `앞 장면 ${scene} 의 여유 판에서 이미 막힘`;
    }
  }
  const hrs = hr ? Object.values(hr) : [];
  const h1 = perfHash(root);
  const changed = !h1.ok || h1.hash !== h0.hash;
  const complete = results.length === required.length && results.every(r => r.complete) && hrs.every(h => h.complete || h.kind === 'skipped');
  const out = {
    kind: 'perf', ok: false, exit: null, sourceHash: contentHash(root), perfHash: h0.hash, adapter: adapter.name,
    baseline: { hash: oldB.hash, source: oldB.source || null }, target: { hash: newB.hash, source: newB.source || null, dir: newB.dir },
    scenes: results.map(r => r.scene), required, settings: settingsHash(base.cfg, base.set || ''), complete, changed_during: changed,
    results, headroom: hr, at: new Date().toISOString(), run_root: base.runRoot,
  };
  out.ok = complete && !changed && results.every(r => r.ok) && hrs.every(h => h.ok);
  out.exit = exitOfCheck(out);
  if (changed) log(`★ 도는 중에 성능 지문이 바뀜(${h0.hash} → ${h1.ok ? h1.hash : h1.why}) — 통과로 안 남김`);
  const dir = checksDir(root);
  fs.mkdirSync(dir, { recursive: true });
  let file = path.join(dir, `perf-${stamp()}.json`);
  for (let k = 2; fs.existsSync(file); k++) file = path.join(dir, `perf-${stamp()}-${k}.json`);
  if (out.ok) out.baseline_updated = putBaseline(root, newB, { adapter: adapter.name, perfHash: h0.hash, check: file });
  fs.writeFileSync(file, JSON.stringify(out, null, 2) + '\n');
  return { exit: out.exit, file, out };
}

// 결과 파일 하나가 지금 소스의 통과 결과인가 — 막는 까닭 목록(비면 통과)
function problemsOf(x, { hash, expect, required, needHeadroom = false }) {
  if (!x || typeof x !== 'object') return ['못 읽음'];
  const bad = [];
  if (x.kind !== 'perf') bad.push(`다른 검사의 결과(${x.kind})`);
  if (x.perfHash !== hash) bad.push(`성능 지문이 다름(결과 ${x.perfHash || '없음'} · 지금 ${hash})`);
  if (x.adapter !== expect) bad.push(`연결부가 다름(결과 ${x.adapter || '없음'} · 머지 전 검사 ${expect})`);
  const missing = required.filter(n => !(x.scenes || []).includes(n));
  if (missing.length) bad.push(`필수 장면이 빠짐: ${missing.join(' · ')}`);
  if (x.complete !== true) bad.push('끝까지 안 돎');
  if (x.ok !== true) bad.push('통과가 아님(ok 거짓)');
  const noHr = needHeadroom ? required.filter(n => !(x.headroom && x.headroom[n] && x.headroom[n].ok === true)) : [];
  if (noHr.length) bad.push(`여유 판(한계의 90%) 통과 기록이 없음: ${noHr.join(' · ')}`);
  return bad;
}

// verify — 끝 코드와 끝줄. loadAdapter = 이름 → 연결부(필수 장면을 읽으려고 — 부르는 쪽이 준다)
function verifyCore({ root, loadAdapter }) {
  const ex = expectedAdapter(root);
  if (!ex.name) return { exit: EXIT.cannotStart, line: `성능 검사 거부 — ${ex.why}` };
  const h = perfHash(root);
  if (!h.ok) return { exit: EXIT.hashFail, line: `성능 검사 거부 — ${h.why}` };
  let required, needHeadroom;
  try { const A = loadAdapter(ex.name); required = A.scenes.filter(s => s.required).map(s => s.name); needHeadroom = !!A.load; } catch (e) { return { exit: EXIT.cannotStart, line: `성능 검사 거부 — 연결부 ${ex.name} 을 못 올림: ${e.message.split('\n')[0]}` }; }
  if (!required.length) return { exit: EXIT.cannotStart, line: `성능 검사 거부 — 연결부 ${ex.name} 에 필수 장면이 없음` };
  const dir = checksDir(root);
  const files = fs.existsSync(dir) ? fs.readdirSync(dir).filter(n => /^perf-.*\.json$/.test(n)).sort().reverse() : [];
  if (!files.length) return { exit: EXIT.blocked, line: `성능 검사 막힘 — 결과 파일이 없음(${path.relative(root, dir).split(path.sep).join('/')}/perf-*.json) · node Tools/PerfPipeline/perf.js check 를 돌릴 것` };
  let first = null;
  for (const n of files) {
    const x = readJson(path.join(dir, n));
    const bad = problemsOf(x, { hash: h.hash, expect: ex.name, required, needHeadroom });
    const rel = `build-vs/pipeline-checks/${n}`;
    if (!bad.length) {
      const sameSource = x.sourceHash && x.sourceHash === contentHash(root);
      return { exit: EXIT.ok, file: rel, line: sameSource ? `성능 검사 통과 — 이 소스로 잰 결과 ${rel}` : `성능 검사 통과 — 서버 쪽이 안 바뀜(성능 지문 ${h.hash}) · 지난 결과 ${rel}` };
    }
    // 막는 까닭은 지금 성능 지문으로 잰 가장 새 결과 것 — 없으면 가장 새 결과 것
    if (!first || (x && x.perfHash === h.hash && first.x.perfHash !== h.hash)) first = { rel, bad, x: x || {} };
  }
  return { exit: EXIT.blocked, file: first.rel, line: `성능 검사 막힘 — ${first.rel}: ${first.bad.join(' · ')} · node Tools/PerfPipeline/perf.js check 를 돌릴 것` };
}

module.exports = { checkCore, verifyCore, problemsOf, expectedAdapter, sceneResult, exitOfCheck, putBaseline, baselineDir, checksDir, REFUSED };
