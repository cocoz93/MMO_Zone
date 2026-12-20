'use strict';
// 반복(플랜 2.2 · 8.2 · 7절 조각 13) — 한 바퀴를 멈출 조건까지 되풀이하고, 정상으로 멈췄는데 잠정 채택이 있으면 끝에 장시간 판으로 확정한다(lib/longrun.js)
//   바퀴마다: 원인 찾기(표본 판 — --find 를 주면 그 결과를 바퀴마다 다시 씀) → 남은 후보 가운데 몫이 가장 큰 것 → 한 바퀴(lib/round.js — 그 후보 순위로)
//   바퀴 결과 → 다음 일(actionOf — 값을 돌려주는 함수 하나):
//     잠정 채택 → 그 새 묶음이 다음 바퀴의 옛 것 · 연속 기각 수 0
//     기각(느려짐 · 차이 없음 · 다른 장면 느려짐 · 보조 지표 느려짐 · 새 것이 못 버팀 · 경합) → 연속 기각 +1 · 그 후보 실패 +1
//     후보 실패(AI 가 못 고침 · 빌드 실패 · 범위 밖) → 그 후보 실패 +1 — stop.candidateFails 번이면 그 후보는 미결, 다음 후보로
//     미결(결과 같음 어긋남 · 새 것만 흔들림 · 탓을 못 가름 · 검사 불능) → 그 후보는 미결, 다음 후보로
//     채택이 아닌 바퀴는 무엇을 고쳤고 왜 버렸나를 모아 다음 바퀴의 수정기 지시문에 싣는다(tried — lib/fix.js triedLines)
//     후보 실패 · 미결은 연속 기각 수를 안 바꾼다 — 채택 없이 기각이 이어지면 센다(「더 돌려도 얻을 것이 없다」는 뜻이 같다)
//     그 밖(시작 못 함 · 못 읽음 · 멈춤 · 후보 없음) → 반복도 멈춤
//   멈출 조건(8.2) — 멈춘 까닭은 기록 끝줄에 한 가지로. 정상 끝(종료 0): 남은 후보가 모두 stop.minSharePct% 미만 · 남은 후보 없음 · 연속 stop.rejectStreak 번 기각(방법을 바꿔 본 뒤에도) ·
//     막는 쪽이 판정 지표 밖으로 옮겨 감(연결부가 판 보고의 moved 로 알림 — 옛 판이면 바로, 새 판이면 그 묶음을 채택했을 때) · 고칠 후보 없음
//     연속 기각은 먼저 끝이 아니라 방법을 바꾸는 신호다(인사이트집 진행-03) — stop.methodSwitches 번까지는 연속 기각 수를 0 으로 돌리고 다음 바퀴부터 지시문에 「다른 종류의 방법으로」를 싣는다.
//       그러지 않으면 한 후보가 candidateFails(=rejectStreak) 번 기각되는 순간 다음 후보를 손도 못 대고 끝난다. 채택되면 바꾼 횟수도 0(새 코드에서 다시 센다)
//     멈춤: 한 바퀴 · 원인 찾기가 멈춤 · 못 읽음 · 시작 못 함으로 끝남(오염 2연속 · 계측 불일치 · 판을 못 얻음 · 옛 것이 못 버팀 · 준비물 빠짐) — 그 끝 코드
//   확정 — 정상 끝이고 잠정 채택이 있으면 끝에 장시간 판 · 확정(lib/longrun.js). 오류로 멈췄으면 잠정 그대로(기록에 「확정 안 함」 — 나중에 perf confirm)
//   기록 = <판 묶음>/loop-<k>/loop.json · loop.md — 바퀴마다 끝 판정 · 추정 거짓 채택률, 끝에 반복 전체의 기대 거짓 채택 수(판정마다의 추정값 합 — 4.3)와 멈춘 까닭
const fs = require('fs');
const path = require('path');
const { EXIT, config } = require('./paths');
const { dirHash } = require('./srchash');
const { findCore, exitOfFind, LABEL: FIND_LABEL } = require('./find');
const { LABEL: COMPARE_LABEL } = require('./compare');
const { runRound, LABEL: ROUND_LABEL, sampleSet } = require('./round');
const { confirmCore, provisionalOf } = require('./longrun');
const { LABEL: FIX_LABEL } = require('./fix');

const STOP = {
  belowShare: '남은 후보가 모두 일한 시간의 기준 몫 미만', noneLeft: '남은 후보 없음(모두 미결)', rejectStreak: '연속 기각',
  moved: '막는 쪽이 판정 지표 밖으로 옮겨 감', noCandidate: '고칠 후보 없음', round: '한 바퀴가 멈춤', find: '원인 찾기가 멈춤', usage: '시작 못 함',
};
// 오류 멈춤의 까닭 이름 — 기록 끝줄에 열쇠(영어)를 그대로 안 찍게. 교대 비교 · 원인 찾기의 이름을 그대로 쓰고 한 바퀴 몫만 더한다
const CAUSE = Object.assign({}, FIX_LABEL, COMPARE_LABEL, FIND_LABEL, {
  notReady: '준비물 빠짐', usage: '사용법이 틀림', buildFailed: '빌드 실패', restoreFailed: '되돌리기 실패', audit: '감사 걸림', wrongModel: '적힌 모델로 안 돎',
  noResult: '원인 찾기 결과 없음', adoptRecord: '채택 기록에 새 묶음 없음',
  different: '나가는 결과가 앞과 다름', headroom: '한계 근처 인원에서 못 버팀', tsanRace: '스레드 경합 경고', tsanCannotCheck: '스레드 경합을 검사 못 함',
});

// 한 바퀴 끝 → 반복의 다음 일
function actionOf(kind, cause) {
  switch (kind) {
    case 'adopted': return 'adopt';
    case 'rejected': return 'reject';
    case 'fixFailed': return 'fail';
    case 'blocked': return cause === 'different' ? 'undecide' : 'fail';   // 결과 같음 어긋남은 그 후보 미결(8.2) · 범위 밖은 수정기의 실패
    case 'undecided': return 'undecide';
    case 'noCandidate': return 'stop';
    default: return 'stop';   // cannotStart · unreadable · stopped · 모르는 갈래
  }
}
// 후보 열쇠 — 함수 이름 + 파일(순위는 바퀴마다 바뀐다)
const keyOf = c => `${c.function}@${c.file || '?'}`;
// 남은 후보 가운데 고를 것 — 미결이 아닌 것 · 몫이 기준 이상 · 몫이 가장 큰 것(같으면 순위가 앞선 것)
function pickCandidate(cands, undecided, minSharePct) {
  const left = (cands || []).filter(c => !undecided.has(keyOf(c)));
  const ok = left.filter(c => Number.isFinite(c.share) && 100 * c.share >= minSharePct).sort((p, q) => q.share - p.share || p.rank - q.rank);
  if (ok.length) return { pick: ok[0] };
  return left.length ? { stop: 'belowShare', left } : { stop: 'noneLeft', left };
}
// 판정이 났던 바퀴의 추정 거짓 채택률 · 상한(고친 장면의 문턱 T) — 쌍 차가 있으면 판정이 난 것
function falseRateOf(roundRec) {
  const fx = ((roundRec || {}).compare || {}).fixed || {};
  const T = (fx.thresholds || {}).T || {}, g = (fx.verdict || {}).gains;
  return Array.isArray(g) && g.length && Number.isFinite(T.rate) ? { rate: T.rate, upper: Number.isFinite(T.upper) ? T.upper : null, T: T.value, pairs: g.length } : null;
}
function falseAdoptions(rounds) {
  const judged = rounds.filter(r => r.false_rate);
  const sum = judged.reduce((s, r) => s + r.false_rate.rate, 0), up = judged.reduce((s, r) => s + (r.false_rate.upper || 0), 0);
  return { judged: judged.length, expected: +sum.toFixed(4), expected_upper: +up.toFixed(4) };
}
// 연결부의 「막는 쪽이 옮겨 감」 알림 — 고친 장면 교대 비교 판들의 보고 moved. 옛 판은 늘 · 새 판은 그 묶음을 채택했을 때만 본다
function movedOf(roundRec, adopted) {
  const fx = ((roundRec || {}).compare || {}).fixed || {};
  for (const b of fx.batches || []) for (const l of b.launches || []) if (l.moved && (l.role === 'old' || adopted)) return { role: l.role, seq: l.seq, moved: l.moved };
  return null;
}

// 버린 바퀴 → 다음 지시문에 실을 한 건(lib/fix.js triedLines). 고친 내용은 되돌린 뒤라 수정기가 남긴 patch.diff 에서 읽는다
function triedOf(row, roundRec) {
  const rr = roundRec || {}, g = (((rr.compare || {}).fixed || {}).verdict || {}).median_gain;
  let patch = null;
  if (rr.patch && rr.patch.file) { try { patch = fs.readFileSync(rr.patch.file, 'utf8').trimEnd(); } catch (e) { patch = `(고친 내용을 못 읽음 — ${e.message})`; } }
  return { n: row.n, function: row.candidate.function, file: row.candidate.file, label: `${ROUND_LABEL[row.kind] || row.kind}(${CAUSE[row.cause] || row.cause})`, why: row.why, gain: Number.isFinite(g) ? g : null, patch };
}

const readJson = f => { try { return JSON.parse(fs.readFileSync(f, 'utf8')); } catch { return null; } };
const nextFile = (dir, prefix, ext) => { let k = 1; while (fs.existsSync(path.join(dir, `${prefix}${k}${ext}`))) k++; return k; };
const pct = (x, d = 2) => (Number.isFinite(x) ? `${(100 * x).toFixed(d)}%` : '-');

function toMd(rec) {
  const L = [`# 반복 기록 — ${rec.adapter} · 고친 장면 ${rec.scene} · 판 묶음 ${rec.run_root}`, ''];
  L.push(`- 시작 ${rec.at}${rec.ended ? ` · 끝 ${rec.ended}` : ''} · 작업 폴더 ${rec.start ? `${rec.start.work_dir} (${rec.start.source})` : '-'}`);
  L.push('', '| 바퀴 | 후보 | 끝 | 추정 거짓 채택률 | 상한 |', '|---|---|---|---|---|');
  for (const r of rec.rounds) L.push(`| ${r.n} | ${r.candidate ? `${r.candidate.rank}. ${r.candidate.function} (${pct(r.candidate.share, 1)})` : '-'} | ${String(r.label || '').replace(/\|/g, '/')}${r.why ? ` — ${String(r.why).replace(/\|/g, '/').replace(/\r?\n/g, ' ').slice(0, 160)}` : ''} | ${r.false_rate ? pct(r.false_rate.rate) : '-'} | ${r.false_rate ? pct(r.false_rate.upper) : '-'} |`);
  for (const s of rec.switches || []) L.push('', `- 방법 전환: 바퀴 ${s.after} 뒤 — 바퀴 ${s.rounds.join(' · ')} 이 잇달아 기각 → 다음 바퀴부터 지시문에 「다른 종류의 방법으로」`);
  const und = Object.entries(rec.candidates || {}).filter(([, c]) => c.undecided);
  if (und.length) L.push('', `- 미결 후보: ${und.map(([k, c]) => `${k}(${c.undecided})`).join(' · ')}`);
  if (rec.confirm) L.push(`- 확정: ${rec.confirm.label}${rec.confirm.why ? ` — ${rec.confirm.why}` : ''}${rec.confirm.file ? ` (${rec.confirm.file})` : ''}`);
  const fa = rec.false_adoptions;
  if (fa) L.push(`- 반복 전체의 기대 거짓 채택 수: ${fa.expected} (판정 ${fa.judged}번의 추정 거짓 채택률 합 · 상한 합 ${fa.expected_upper})`);
  if (rec.final) L.push(`- 멈춘 까닭: ${rec.final.label}${rec.final.why ? ` — ${String(rec.final.why).replace(/\r?\n/g, ' ')}` : ''}`);
  L.push('');
  return L.join('\n');
}

async function runLoop(ctx) {
  const { opt, root, runRoot, a, adapterOf, cfg, gate, noiseFile, timeoutMs, set, log = () => {}, warn = log } = ctx;
  const st = config().stop;
  const hidden = (config().fix || {}).hiddenDirs || [];
  const k = nextFile(runRoot, 'loop-', '');
  const dir = path.join(runRoot, `loop-${k}`);
  fs.mkdirSync(dir, { recursive: true });
  const rec = { at: new Date().toISOString(), ended: null, adapter: a.name, scene: opt.scene || null, run_root: runRoot, start: null, rounds: [], switches: [], candidates: {}, confirm: null, false_adoptions: null, final: null };
  const file = path.join(dir, 'loop.json');
  const save = () => { fs.writeFileSync(file, JSON.stringify(rec, null, 2) + '\n'); fs.writeFileSync(path.join(dir, 'loop.md'), toMd(rec)); };
  save();
  const cand = c => (rec.candidates[keyOf(c)] = rec.candidates[keyOf(c)] || { function: c.function, file: c.file, fails: 0, rejects: 0, undecided: null });
  const undecided = new Set();
  const stopAt = async (kind, cause, why, code, src = 'round') => {
    // 확정 — 정상으로 멈췄고 잠정 채택이 하나라도 있으면. 오류로 멈췄으면 잠정 그대로 두고 기록에 적는다(판이 못 서는 PC 에서 긴 판을 돌리지 않게 — 나중에 perf confirm)
    let ccode = EXIT.ok;
    const prov = provisionalOf(runRoot);
    if (prov.length && kind !== 'end') rec.confirm = { kind: 'skipped', label: '확정 안 함', why: `반복이 오류로 멈춤 — 잠정 채택 ${prov.map(x => x.n).join(' · ')} 은 그대로(perf confirm --run-root 로 확정)` };
    if (prov.length && kind === 'end') {
      const c = await confirmCore({ opt, root, runRoot, a, gate, timeoutMs: null, log });   // --timeout-sec 는 바퀴의 짧은 판 몫 — 장시간 판은 제 길이로 한도를 센다
      rec.confirm = { file: c.file, kind: c.final.kind, label: c.final.label, why: c.final.why, exit: c.code, confirmed: c.rec.confirmed, removed: c.rec.removed, undecided: c.rec.undecided };
      ccode = c.code;
    }
    rec.false_adoptions = falseAdoptions(rec.rounds);
    const exit = code !== EXIT.ok ? code : ccode;
    rec.final = { kind, cause, label: STOP[cause] ? `${STOP[cause]}${cause === 'belowShare' ? `(${st.minSharePct}%)` : cause === 'rejectStreak' ? `(${st.rejectStreak}번)` : ''}` : `${STOP[src]} — ${CAUSE[cause] || ROUND_LABEL[kind] || cause}`, why: why || null, exit };
    rec.ended = new Date().toISOString();
    save();
    log(`반복 끝: ${rec.final.label}${why ? ' — ' + why : ''} · 기대 거짓 채택 수 ${rec.false_adoptions.expected}(판정 ${rec.false_adoptions.judged}번)`);
    return { code: exit, file, final: rec.final, rec };
  };

  if (typeof opt.scene !== 'string') return stopAt('cannotStart', 'usage', '고친 장면을 안 줌 — --scene <이름>', EXIT.cannotStart);
  const workDir = typeof opt.work === 'string' ? path.resolve(opt.work) : a.workDir;
  // 옛 묶음 — 받았으면 그것(한 바퀴가 작업 폴더 지문과 대조한다), 아니면 작업 폴더에서 짓는다
  let oldDir;
  if (typeof opt.old === 'string') oldDir = path.resolve(opt.old);
  else {
    const miss = await a.ready(null);
    if (miss.length) return stopAt('cannotStart', 'notReady', '준비 안 됨 — ' + miss.join(' · '), EXIT.cannotStart);
    try { oldDir = (await a.build(workDir)).dir; } catch (e) { return stopAt('cannotStart', 'buildFailed', '옛 묶음 빌드 실패 — ' + e.message, EXIT.cannotStart); }
  }
  const h0 = fs.existsSync(workDir) ? dirHash(workDir, { skip: hidden }) : { ok: false };
  rec.start = { work_dir: workDir, source: h0.ok ? h0.hash : null, bundle: oldDir };
  save();

  let streak = 0, switches = 0;   // switches = 마지막 채택 뒤 방법을 바꾼 횟수
  const tried = [];
  for (let n = 1; ; n++) {
    // 원인 찾기 — 받은 결과를 다시 쓰거나 지금 옛 묶음으로 표본 판
    let findFile, fr;
    if (typeof opt.find === 'string') {
      findFile = path.resolve(opt.find);
      fr = readJson(findFile);
      if (!fr) return stopAt('cannotStart', 'usage', `원인 찾기 결과를 못 읽음 — ${findFile}`, EXIT.cannotStart);
    } else {
      const fopt = Object.assign({}, opt, { scene: opt.scene, bundle: oldDir, set: sampleSet(set, config().find.sampleTicks) });
      delete fopt.samples;
      const r = await findCore({ opt: fopt, root, runRoot, adapterOf, log, warn, holdLock: false });
      if (!r.result) return stopAt(r.code === EXIT.unreadable ? 'unreadable' : r.code === EXIT.cannotStart ? 'cannotStart' : 'stopped', 'noResult', r.why || '원인 찾기 결과 없음', r.code || EXIT.stopped, 'find');
      findFile = r.file; fr = r.result;
    }
    const fcode = exitOfFind(fr.kind);
    if (fcode !== EXIT.ok) return stopAt(fcode === EXIT.unreadable ? 'unreadable' : fcode === EXIT.cannotStart ? 'cannotStart' : 'stopped', fr.kind, `${fr.label || fr.kind}${fr.why ? ' — ' + fr.why : ''}`, fcode, 'find');
    if (fr.kind === 'noCandidate') return stopAt('end', 'noCandidate', fr.why || fr.label, EXIT.ok);
    const pc = pickCandidate(fr.candidates, undecided, st.minSharePct);
    if (pc.stop) return stopAt('end', pc.stop, pc.left.length ? `남은 후보 ${pc.left.map(c => `${c.function} ${pct(c.share, 1)}`).join(' · ')}` : `미결 ${[...undecided].join(' · ')}`, EXIT.ok);
    const pick = pc.pick, ck = keyOf(pick), cs = cand(pick);

    // 한 바퀴 — 그 후보 순위 · 지금 옛 묶음 · 같은 작업 폴더
    log(`── 반복 바퀴 ${n} — 후보 ${pick.rank}. ${pick.function} (${pct(pick.share, 1)})`);
    const ropt = Object.assign({}, opt, { find: findFile, rank: pick.rank, old: oldDir, work: workDir });
    const r = await runRound({ opt: ropt, root, runRoot, a, adapterOf, cfg, gate, noiseFile, timeoutMs, set, tried: tried.slice(), changeMethod: switches > 0, log, warn });
    const rr = readJson(r.file) || {};
    const act = actionOf(r.final.kind, r.final.cause);
    const row = { n, round: r.file, kind: r.final.kind, cause: r.final.cause, label: r.final.label || ROUND_LABEL[r.final.kind], why: r.final.why,
      candidate: { rank: pick.rank, function: pick.function, file: pick.file, share: pick.share }, action: act, false_rate: falseRateOf(rr), adopted: r.final.adopted || null };
    rec.rounds.push(row);
    switch (act) {
      case 'adopt': {
        streak = 0; switches = 0;
        const ad = readJson(r.final.adopted) || {};
        if (ad.bundles && ad.bundles.new && ad.bundles.new.dir) oldDir = ad.bundles.new.dir;
        else return stopAt('stopped', 'adoptRecord', `잠정 채택 기록에 새 묶음이 없음 — ${r.final.adopted}`, EXIT.stopped);
        break;
      }
      case 'reject': streak++; cs.rejects++; cs.fails++; break;
      case 'fail': cs.fails++; break;
      case 'undecide': cs.undecided = `${r.final.label}`; undecided.add(ck); break;
      default: save(); return stopAt(r.final.kind === 'noCandidate' ? 'end' : r.final.kind, r.final.kind === 'noCandidate' ? 'noCandidate' : r.final.cause || r.final.kind, r.final.why, r.code);
    }
    if (!cs.undecided && cs.fails >= st.candidateFails) { cs.undecided = `${st.candidateFails}번 실패`; undecided.add(ck); }
    if (act !== 'adopt') tried.push(triedOf(row, rr));
    save();
    const mv = movedOf(rr, act === 'adopt');
    if (mv) return stopAt('end', 'moved', `${mv.role === 'old' ? '옛' : '새'} 판 ${mv.seq} — ${mv.moved}`, EXIT.ok);
    if (streak >= st.rejectStreak) {
      const ns = rec.rounds.filter(x => x.action === 'reject').slice(-streak).map(x => x.n);   // 사이에 낀 후보 실패 · 미결 바퀴는 뺀다
      if (switches >= st.methodSwitches) return stopAt('end', 'rejectStreak', `바퀴 ${ns.join(' · ')} 기각${switches ? ` · 방법을 ${switches}번 바꾼 뒤에도` : ''}`, EXIT.ok);
      switches++; streak = 0;
      rec.switches.push({ after: n, rounds: ns });
      save();
      log(`방법 전환 ${switches}/${st.methodSwitches} — 바퀴 ${ns.join(' · ')} 이 잇달아 기각. 다음 바퀴부터 다른 종류의 방법으로`);
    }
  }
}

module.exports = { runLoop, actionOf, pickCandidate, keyOf, falseRateOf, falseAdoptions, movedOf, triedOf, STOP };
