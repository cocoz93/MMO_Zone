'use strict';
// 가짜 AI(조각 10) — selftest-fake.js 가 claude 자리에 띄운다. 표준 입력으로 지시문을 받아 계획 파일(FAKE_PERF_PLAN)대로 한다
//   작업 폴더 = 지시문의 「작업 폴더: <경로>」 줄 · 답안 = plan.fix(test/apply-fix.js 로 넣는다 — 찾는 글이 정확히 한 번이 아니면 끝 코드 9)
//   plan.steps(조각 13 반복) — 부를 때마다 차례로 한 칸(fix · write · say · exit). 몇 번째인지는 plan.counter 파일에 센다. 칸이 다 떨어지면 아무것도 안 고침(수정 없음)
//   plan.model = 답을 claude -p --output-format json 꼴로 내고 modelUsage 에 이 이름을 찍는다(없으면 글 그대로 — 실제 모델 「모름」)
const fs = require('fs');
const path = require('path');
const cp = require('child_process');
const { applyFix } = require('./apply-fix');

const base = JSON.parse(fs.readFileSync(process.env.FAKE_PERF_PLAN, 'utf8'));
let step = null;
if (Array.isArray(base.steps)) {
  const i = base.counter && fs.existsSync(base.counter) ? Number(fs.readFileSync(base.counter, 'utf8')) || 0 : 0;
  if (base.counter) fs.writeFileSync(base.counter, String(i + 1));
  step = i;
}
const plan = step === null ? base : Object.assign({}, base, { fix: null, write: null, say: null, exit: 0 }, base.steps[step] || {}, { step });
let input = '';
process.stdin.setEncoding('utf8');
process.stdin.on('data', d => (input += d));
process.stdin.on('end', () => {
  const m = /^작업 폴더: (.+)$/m.exec(input);
  const work = m ? m[1].trim() : null;
  if (plan.log) fs.appendFileSync(plan.log, JSON.stringify({ sandboxed: process.env.FAKE_SANDBOXED === '1', chars: input.length, work, cwd: process.cwd(), fix: plan.fix ? path.basename(plan.fix) : null, step: plan.step === undefined ? null : plan.step }) + '\n');
  if (!work || !fs.existsSync(work)) { process.stdout.write(`작업 폴더를 지시문에서 못 찾음(${work})\n`); process.exitCode = 9; return; }
  if (plan.fix) {
    const r = applyFix(plan.fix, work);
    if (!r.ok) { process.stdout.write(`답안을 못 넣음 — ${r.why}\n`); process.exitCode = 9; return; }
  }
  for (const [rel, body] of plan.write || []) { const f = path.join(work, rel); fs.mkdirSync(path.dirname(f), { recursive: true }); fs.writeFileSync(f, body); }
  for (const g of plan.git || []) cp.spawnSync('git', g, { cwd: plan.root, windowsHide: true });
  const say = plan.say || '고쳤다';
  process.stdout.write((plan.model ? JSON.stringify({ type: 'result', is_error: false, result: say, modelUsage: { [plan.model]: { outputTokens: 40, costUSD: 0.0125 } } }) : say) + '\n');
  process.exitCode = plan.exit || 0;
});
