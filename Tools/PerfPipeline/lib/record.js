'use strict';
// 기록기(플랜 2.1 · 7절 조각 11) — 한 바퀴의 단계마다 받은 결과를 record.json · record.md 로 남긴다. 다른 부품의 결정을 바꾸지 않는다(받기만)
//   단계를 하나 받을 때마다 두 파일을 다시 쓴다 — 도중에 죽어도 어디까지 갔는지가 남는다
//   record.md 는 사람이 읽는 한 장: 끝 판정 → 기대 범위와 실제 → 비교(문턱 · 추정 거짓 채택률 · 상한 · 쌍 차 · 띄운 순서) → 바뀐 파일 → 단계 표
const fs = require('fs');
const path = require('path');

const pct = (x, d = 1) => (Number.isFinite(x) ? `${x.toFixed(d)}%` : '-');

function toMd(rec) {
  const L = [];
  const f = rec.final || {};
  L.push(`# 한 바퀴 기록 — ${rec.adapter} · 고친 장면 ${rec.scene}${rec.others && rec.others.length ? ` · 다른 장면 ${rec.others.join(' · ')}` : ''}`);
  L.push('');
  L.push(`- 끝: **${f.label || '(도는 중)'}**${f.cause ? ` (${f.cause})` : ''}${f.why ? ` — ${f.why}` : ''}`);
  L.push(`- 시작 ${rec.at}${rec.ended ? ` · 끝 ${rec.ended}` : ''} · 판 묶음 ${rec.run_root}`);
  const e = rec.expect;
  if (e) {
    const act = e.actual_pct;
    L.push(`- 기대: ${e.observe} — 범위 ${pct(e.range_pct[0])} ~ ${pct(e.range_pct[1])} · 지금 값: 후보 몫 ${pct(e.now.share_pct)}${e.now.old_median !== null && e.now.old_median !== undefined ? ` · 옛 묶음 가운데 값 ${e.now.old_median}` : ''}`
      + (act !== undefined ? ` → 실제 가운데 이득 ${pct(act, 2)}(${e.in_range ? '범위 안' : '범위 밖'})` : ''));
  }
  const c = rec.compare && rec.compare.fixed;
  if (c && c.verdict) {
    const th = c.thresholds || {};
    const T = th.T || {};
    L.push(`- 비교(${rec.scene}): ${c.verdict.label} · 문턱 T ${T.value}% · 추정 거짓 채택률 ${pct(100 * T.rate, 2)} · 상한 ${pct(100 * T.upper, 2)} · 쌍 차 ${(c.verdict.gains || []).map(g => g.toFixed(2)).join(' · ') || '-'}`
      + ` · 보조 ${(c.verdict.secondary_gains || []).map(g => g.toFixed(1)).join(' · ') || '-'} · 띄운 순서 ${(c.launched_order || []).map(r => (r === 'old' ? '옛' : '새')).join(' ') || '-'}`);
    for (const o of rec.compare.others || []) L.push(`- 다른 장면 ${o.scene}: ${o.verdict && o.verdict.label}${o.verdict && o.verdict.why ? ` — ${o.verdict.why}` : ''}`);
  }
  if (rec.ai_model) L.push(`- ${rec.ai_model.line}`);
  if (rec.files && rec.files.length) L.push(`- 바뀐 파일: ${rec.files.map(x => `${x.file}(${x.change} · ${x.class === 'allow' ? '허용' : x.class === 'deny' ? '금지' : '그 밖'})`).join(' · ')}`);
  if (rec.not_seen && rec.not_seen.length) L.push(`- 결과 같음 — 못 본 것: ${rec.not_seen.join(' · ')}`);
  if (rec.adopted) L.push(`- 잠정 채택 기록: ${rec.adopted} — 커밋 안 함(확정 때만)`);
  L.push('');
  L.push('| 단계 | 결과 | 한 줄 |');
  L.push('|---|---|---|');
  for (const s of rec.steps) L.push(`| ${s.step} | ${s.ok === false ? '안 됨' : s.ok === true ? '됨' : '-'} | ${String(s.summary || '').replace(/\|/g, '/').replace(/\r?\n/g, ' ')} |`);
  L.push('');
  return L.join('\n');
}

// dir 에 record.json · record.md. head = 처음부터 아는 것(연결부 · 장면 · 판 묶음 …)
function createRecord(dir, head) {
  const rec = Object.assign({ at: new Date().toISOString(), ended: null, steps: [], final: null }, head);
  const json = path.join(dir, 'record.json'), md = path.join(dir, 'record.md');
  const write = () => {
    fs.mkdirSync(dir, { recursive: true });
    fs.writeFileSync(json, JSON.stringify(rec, null, 2) + '\n');
    fs.writeFileSync(md, toMd(rec));
  };
  write();
  return {
    rec, file: json, md,
    // 단계 하나 — name · ok(됨/안 됨/모름) · summary(한 줄) · 그 밖은 그대로 실림
    step(name, data = {}) { const s = Object.assign({ step: name, at: new Date().toISOString() }, data); rec.steps.push(s); write(); return s; },
    set(key, value) { rec[key] = value; write(); },
    end(final) { rec.final = final; rec.ended = new Date().toISOString(); write(); return final; },
  };
}

module.exports = { createRecord, toMd };
