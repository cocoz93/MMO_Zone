'use strict';
// 보호구 · 장신구 착용 칸 웹 검사 · 진짜 서버 판(12-17 착용 칸 설계 6절) — 화면 없는 크롬으로 live.html 을 열어 중계(relay.js)를 거쳐 진짜 존 서버에 개발용 입장하고,
//   진짜 키(C · I) · 진짜 마우스(두 번 누르기 · 올리기)로 끼우기 · 빼기 · 설명 · 거절을 해 본다. 판정(서버 지표 · DB)은 이걸 띄우는 봇 테스트 bot_web_equip_parts 가 한다
//   쓰는 법: node WebClient/tools/check-equip-parts-live.js --zone-port <존 서버 포트> --account <개발용 입장 캐릭터 번호> --flag <깃발 파일 앞부분>
//     서버는 안 띄운다(봇 테스트가 격리 폴더에 띄운 것에 붙는다). 띄우는 것 = 중계 · 웹 파일 서버(serve.js) · 크롬, 끝나면 셋 다 끈다
//   깃발 — 끼우기(W2) · 빼기(W3)가 화면에 보이면 <flag>.w2 · <flag>.w3 를 만들고, 봇 테스트가 그 시점의 DB · 지표를 읽은 뒤 만드는 <flag>.w2.go · .w3.go 를 기다린다
//   찍는 줄(표준 출력) — WORN0 · SENT_EQUIP_W2 · AFTER_W2 · PIX · SENT_UNEQUIP · AFTER_W3 · TIP_9001 · TIP_9002 · SYS_WRONG_JOB · SYS_LEVEL · SENT_EQUIP_END · 마지막 줄 DONE 또는 [FAIL] 까닭
//   번호 1039(C2S_EQUIP) · 1040(C2S_UNEQUIP)은 숫자로 적는다 — P.MSG 로 쓰면 proto.js 가 틀려도 같이 틀린다(정본 = Shared/Protocol/Protocol.h)
//   그림 = build-vs/equip-parts-web-live/*.png(사람이 볼 화면) · live.html 사본은 끝나면 지운다
const { spawn } = require('child_process');
const fs = require('fs');
const net = require('net');
const os = require('os');
const path = require('path');

const ROOT = path.resolve(__dirname, '..', '..'), WEB = path.join(ROOT, 'WebClient');
const OUT = path.join(ROOT, 'build-vs', 'equip-parts-web-live');
const COPY = 'zz-check-equip-parts-live.html';
const CHROME = 'C:/Program Files/Google/Chrome/Application/chrome.exe';
const W = 1280, H = 800;
const ENTER_MS = 30000;     // 입장 — 표 · 그림을 받고 서버가 가방 · 레벨 · 직업을 보낼 때까지
const ANSWER_MS = 5000;     // 두 번 누른 뒤 칸 패킷 · 거절 글이 올 때까지
const GO_MS = 20000;        // 깃발을 낸 뒤 봇 테스트가 DB · 지표를 다 읽을 때까지(DB 저장 5초 기다림 포함)
const COOLDOWN_MS = 1200;   // 서버 끼우기 대기 1초(25틱 × 40ms) + 틈 — 성공 뒤 다음 끼우기 · 빼기까지
const FEET = 903, FEET_ITEM = 9003, HELM = 9001, ARMOR = 9002;

const arg = (name) => { const i = process.argv.indexOf('--' + name); return i > 0 ? process.argv[i + 1] : undefined; };
const wait = ms => new Promise(r => setTimeout(r, ms));
const say = s => console.log(s);

// ── 화면 안에 끼우는 손잡이 — 읽기만 한다. 연결 · 입력은 화면 그대로
//   나간 끼우기 · 빼기 요청은 소켓에서 센다(빼기는 실린 칸 번호까지)
//   cellSnap · cellDiff — 상태창 착용 칸 자리의 캔버스 그림을 떠 두고, 나중 그림과 다른 점의 수를 센다(「끼운 칸에 그림이 칠해짐」)
const HOOK = `
  const wsSend=WebSocket.prototype.send; const sent={equip:0, unequip:[]};
  WebSocket.prototype.send=function(b){ const u=b instanceof ArrayBuffer ? new Uint8Array(b) : new Uint8Array(b.buffer, b.byteOffset, b.byteLength);
    if(u.length>=4){ const t=u[2]|u[3]<<8; if(t===1039) sent.equip++; else if(t===1040 && u.length>=6) sent.unequip.push(u[4]|u[5]<<8); }
    return wsSend.call(this,b); };
  const snaps={};
  const cellPix=slot=>{ const c=statusLayout().cells.find(c=>c.slot===slot), k=DPR*UI_SCALE;
    return cv.getContext('2d').getImageData(Math.round(c.x*k), Math.round(c.y*k), Math.max(1,Math.round(c.w*k)), Math.max(1,Math.round(c.h*k))).data; };
  const attr=n=>{ const v=document.documentElement.getAttribute(n); return v ? JSON.parse(v) : null; };
  window.__t={
    ready:()=>ITEMS.size>0 && !!ITEM_SHEET && !!self && bag.slots.size>0 && me.level!==null && myJob!==null && JOBS.size>0,
    layout(){ const c=cv.getBoundingClientRect(); return { scale:UI_SCALE, left:c.left, top:c.top, bag:bagLayout(), bagCell:BAG_CELL, st:statusLayout() }; },
    state:()=>({ slots:[...bag.slots].map(([s,e])=>[s,e.id,e.c]).sort((a,b)=>a[0]-b[0]), stats:attr('data-stats'), tip:attr('data-tip'),
      sys:document.documentElement.getAttribute('data-sys')||'', bagOpen:bag.open, bagFold:bag.fold, tab:bag.tab, stOpen:stw.open, stFold:stw.fold,
      conn:!!ws && ws.readyState===1, sent:{ equip:sent.equip, unequip:sent.unequip.slice() }, level:me.level, job:myJob }),
    cellSnap(slot){ snaps[slot]=cellPix(slot); return snaps[slot].length; },
    cellDiff(slot){ const a=snaps[slot], b=cellPix(slot); if(!a || a.length!==b.length) return -1; let n=0;
      for(let i=0;i<a.length;i+=4) if(Math.abs(a[i]-b[i])+Math.abs(a[i+1]-b[i+1])+Math.abs(a[i+2]-b[i+2])>60) n++; return n; },
  };
})();`;

const freePort = () => new Promise((ok, no) => { const s = net.createServer(); s.on('error', no); s.listen(0, '127.0.0.1', () => { const p = s.address().port; s.close(() => ok(p)); }); });

async function main() {
  const zonePort = Number(arg('zone-port')), account = String(arg('account') || '').replace(/[^0-9]/g, ''), flag = arg('flag');
  if (!zonePort || !account || !flag) throw new Error('--zone-port <포트> --account <캐릭터 번호> --flag <깃발 파일> 이 필요하다');
  for (const f of ['.w2', '.w2.go', '.w3', '.w3.go']) if (fs.existsSync(flag + f)) fs.unlinkSync(flag + f);
  let live = fs.readFileSync(path.join(WEB, 'live.html'), 'utf8');
  const end = live.lastIndexOf('})();');
  if (end < 0) throw new Error('live.html 끝의 })(); 를 못 찾음');
  live = live.slice(0, end) + HOOK + live.slice(end + 5);
  fs.mkdirSync(OUT, { recursive: true });

  const prof = fs.mkdtempSync(path.join(os.tmpdir(), 'equip-parts-live-'));
  let relay, serve, chrome;
  try {
    fs.writeFileSync(path.join(WEB, COPY), live);
    const [wsPort, httpPort] = [await freePort(), await freePort()];
    relay = spawn(process.execPath, [path.join(WEB, 'relay.js'), '--ws', String(wsPort), '--server-port', String(zonePort)], { cwd: WEB, stdio: ['ignore', 'pipe', 'pipe'] });
    let relayOut = '';
    relay.stdout.on('data', d => { relayOut += d; }); relay.stderr.on('data', d => { relayOut += d; });
    for (let i = 0; i < 50 && !relayOut.includes('[relay] WS'); i++) await wait(100);
    if (!relayOut.includes('[relay] WS')) throw new Error('중계가 안 떴다' + (relayOut.includes("Cannot find module 'ws'") ? ' — ws 꾸러미 없음(WebClient 에서 npm ci)' : '') + ' — ' + relayOut.replace(/\s+/g, ' ').trim().slice(0, 200));
    serve = spawn(process.execPath, [path.join(WEB, 'serve.js'), '--port', String(httpPort)], { stdio: 'ignore' });
    // --no-sandbox — AI 단계는 샌드박스 안에서 돈다(check-bag-sort-live.js 와 같은 까닭). 여는 것은 우리 로컬 페이지뿐
    chrome = spawn(CHROME, ['--headless=new', '--disable-gpu', '--no-first-run', '--no-sandbox', `--window-size=${W},${H}`, '--user-data-dir=' + prof, '--remote-debugging-port=0', 'about:blank'], { stdio: 'ignore' });
    await run(prof, `http://127.0.0.1:${httpPort}/${COPY}?ws=ws://127.0.0.1:${wsPort}&account=${account}&ui=1`, flag);
  } finally {
    for (const p of [relay, serve]) if (p) p.kill();
    if (chrome) { await Promise.race([new Promise(r => { if (chrome.exitCode !== null) r(); else chrome.once('exit', r); }), wait(3000)]); if (chrome.exitCode === null) chrome.kill(); }
    if (fs.existsSync(path.join(WEB, COPY))) fs.unlinkSync(path.join(WEB, COPY));
    await wait(500);
    try { fs.rmSync(prof, { recursive: true, force: true, maxRetries: 5, retryDelay: 300 }); } catch (e) { say('임시 프로필을 못 지움(결과와 무관): ' + prof); }
  }
}

async function run(prof, url, flag) {
  let page;
  for (let i = 0; i < 75 && !page; i++) {
    await wait(200);
    try { const p = fs.readFileSync(path.join(prof, 'DevToolsActivePort'), 'utf8').split('\n')[0]; page = (await (await fetch(`http://127.0.0.1:${p}/json`)).json()).find(x => x.type === 'page'); } catch { /* 아직 */ }
  }
  if (!page) throw new Error('크롬에 못 붙었다');
  const w = new WebSocket(page.webSocketDebuggerUrl); await new Promise(r => { w.onopen = r; });
  let id = 0; const pend = new Map(), errors = [];
  w.onmessage = e => { const m = JSON.parse(e.data);
    if (m.method === 'Runtime.exceptionThrown') errors.push(m.params.exceptionDetails.exception?.description || m.params.exceptionDetails.text);
    if (pend.has(m.id)) { pend.get(m.id)(m); pend.delete(m.id); } };
  const call = (method, params = {}) => new Promise(r => { pend.set(++id, r); w.send(JSON.stringify({ id, method, params })); });
  const js = async expression => { const r = await call('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true });
    if (r.error || r.result.exceptionDetails) throw new Error('화면 안 오류: ' + JSON.stringify(r.error || r.result.exceptionDetails.exception?.description)); return r.result.result.value; };
  await call('Runtime.enable'); await call('Page.enable');
  await call('Emulation.setDeviceMetricsOverride', { width: W, height: H, deviceScaleFactor: 1, mobile: false });
  await call('Page.navigate', { url });

  // ── 입장 — 가방 · 레벨 · 직업 · 표(아이템 · 직업)가 다 와야 설명의 붉은 줄을 가를 수 있다
  let ready = false;
  const t0 = Date.now();
  while (!ready && Date.now() - t0 < ENTER_MS) { await wait(200); try { ready = await js('!!window.__t && window.__t.ready()'); } catch { /* 아직 */ } }
  if (!ready) throw new Error('입장 못 함(가방 · 레벨 · 직업 · 표가 안 옴) ' + errors.slice(0, 3).join(' / '));
  await wait(500);
  const state = () => js('__t.state()'), layout = () => js('__t.layout()');
  const point = async (x, y) => { const L = await layout(); return { x: L.left + x * L.scale, y: L.top + y * L.scale }; };
  const move = async (x, y) => { await call('Input.dispatchMouseEvent', { type: 'mouseMoved', ...(await point(x, y)) }); await wait(120); };
  const dbl = async r => {
    const p = await point(r.x + r.w / 2, r.y + r.h / 2);
    await call('Input.dispatchMouseEvent', { type: 'mouseMoved', ...p });
    for (const n of [1, 2]) {
      await call('Input.dispatchMouseEvent', { type: 'mousePressed', ...p, button: 'left', clickCount: n });
      await call('Input.dispatchMouseEvent', { type: 'mouseReleased', ...p, button: 'left', clickCount: n });
    }
    await wait(60);
  };
  const key = async (code, k) => { for (const type of ['keyDown', 'keyUp']) await call('Input.dispatchKeyEvent', { type, code, key: k, windowsVirtualKeyCode: k.toUpperCase().charCodeAt(0) }); await wait(150); };
  const bagCell = async slot => { const L = await layout(), c = L.bag.cells.find(c => c.slot === slot); if (!c) throw new Error('가방 칸 ' + slot + ' 이 화면에 없음'); return { x: c.x, y: c.y, w: L.bagCell, h: L.bagCell }; };
  const wornCell = async slot => { const c = (await layout()).st.cells.find(c => c.slot === slot); if (!c) throw new Error('착용 칸 ' + slot + ' 이 화면에 없음'); return c; };
  // 마우스를 창이 없는 곳(게임 화면 왼쪽 아래)에 둔다 — 칸 강조 · 설명 상자가 그림 대조에 끼지 않게
  const park = async () => move(300, 520);
  const until = async (pred, ms) => { const t = Date.now(); let s = await state(); while (!pred(s) && Date.now() - t < ms) { await wait(100); s = await state(); } return s; };
  const shot = async (name, rect) => { const p = await point(rect.x, rect.y);
    const s = await call('Page.captureScreenshot', { format: 'png', clip: { ...p, width: rect.w, height: rect.h, scale: 2 } }); fs.writeFileSync(path.join(OUT, name), Buffer.from(s.result.data, 'base64')); };
  const shotAll = async name => { const s = await call('Page.captureScreenshot', { format: 'png' }); fs.writeFileSync(path.join(OUT, name), Buffer.from(s.result.data, 'base64')); };
  const flagAndWait = async tag => {
    fs.writeFileSync(flag + tag, String(Date.now()));
    const t = Date.now();
    while (!fs.existsSync(flag + tag + '.go')) { if (Date.now() - t > GO_MS) throw new Error('봇 테스트가 깃발 ' + tag + ' 에 답하지 않음'); await wait(100); }
  };

  // ── 창 열기 — I(가방) · C(상태창)
  await key('KeyI', 'i'); await key('KeyC', 'c');
  let s = await state();
  if (!s.bagOpen || s.bagFold || !s.stOpen || s.stFold) throw new Error('I · C 를 눌러도 가방 · 상태창이 안 열림 ' + JSON.stringify({ bag: s.bagOpen, st: s.stOpen }));
  if (s.tab !== 0) {   // 처음 탭은 화면이 고른다(소비 탭일 수 있다) — 장비 탭(0)을 진짜 마우스로 누른다
    const t = (await layout()).bag.tabs[0], p = await point(t.x + t.w / 2, t.y + t.h / 2);
    await call('Input.dispatchMouseEvent', { type: 'mouseMoved', ...p });
    await call('Input.dispatchMouseEvent', { type: 'mousePressed', ...p, button: 'left', clickCount: 1 });
    await call('Input.dispatchMouseEvent', { type: 'mouseReleased', ...p, button: 'left', clickCount: 1 });
    await wait(200);
    s = await state();
    if (s.tab !== 0) throw new Error('장비 탭을 눌러도 가방이 장비 탭이 아님(tab ' + s.tab + ')');
  }
  say('WORN0 ' + JSON.stringify(s.stats && s.stats.worn));
  say('LEVEL_JOB ' + JSON.stringify([s.level, s.job]));
  await park();
  await js(`__t.cellSnap(${FEET})`); await js(`__t.cellSnap(${FEET + 1})`);
  await shotAll('1-open.png');

  // ── W2 — 가방 칸 2(시험 신발) 두 번 누름 → 발 칸(903)
  const sent0 = s.sent.equip;
  await dbl(await bagCell(2));
  s = await until(x => x.slots.some(c => c[0] === FEET && c[1] === FEET_ITEM), ANSWER_MS);
  say('SENT_EQUIP_W2 ' + (s.sent.equip - sent0));
  say('AFTER_W2 ' + JSON.stringify(s.slots));
  say('WORN_W2 ' + JSON.stringify(s.stats && s.stats.worn));
  await park(); await wait(200);
  say('PIX ' + JSON.stringify([await js(`__t.cellDiff(${FEET})`), await js(`__t.cellDiff(${FEET + 1})`)]));   // [끼운 칸 · 그대로인 옆 칸(대조군)]
  const st = (await layout()).st;
  await shot('2-worn-feet.png', { x: st.px - 4, y: st.py - 4, w: st.pw + 8, h: st.ph + 8 });
  const w2At = Date.now();
  await flagAndWait('.w2');

  // ── W3 — 상태창 903 칸 두 번 누름 → 빼기(1040 {903})
  const waitMore = COOLDOWN_MS - (Date.now() - w2At);
  if (waitMore > 0) await wait(waitMore);
  const un0 = s.sent.unequip.length;
  await dbl(await wornCell(FEET));
  s = await until(x => !x.slots.some(c => c[0] === FEET), ANSWER_MS);
  say('SENT_UNEQUIP ' + JSON.stringify(s.sent.unequip.slice(un0)));
  say('AFTER_W3 ' + JSON.stringify(s.slots));
  const w3At = Date.now();
  await flagAndWait('.w3');

  // ── W4 — 설명 상자(가방 칸 0 = 시험 투구 · 1 = 시험 갑옷)
  const c0 = await bagCell(0), c1 = await bagCell(1);
  await move(c0.x + c0.w / 2, c0.y + c0.h / 2); await wait(200);
  s = await state();
  say('TIP_9001 ' + JSON.stringify(s.tip));
  const B = (await layout()).bag;
  await shot('3-tip-helm.png', { x: Math.max(0, B.px - 180), y: Math.max(0, c0.y - 20), w: 180 + B.pw, h: 260 });
  await move(c1.x + c1.w / 2, c1.y + c1.h / 2); await wait(200);
  s = await state();
  say('TIP_9002 ' + JSON.stringify(s.tip));
  await shot('4-tip-armor.png', { x: Math.max(0, B.px - 180), y: Math.max(0, c1.y - 20), w: 180 + B.pw, h: 260 });

  // ── W5 — 거절 둘(직업 · 레벨). 거절은 대기시간을 안 걸지만, 앞 빼기 성공의 대기는 지나야 한다
  const more = COOLDOWN_MS - (Date.now() - w3At);
  if (more > 0) await wait(more);
  const e0 = s.sent.equip;
  await dbl(c0);
  s = await until(x => x.sys === '이 직업은 끼울 수 없는 장비입니다', ANSWER_MS);
  say('SYS_WRONG_JOB ' + JSON.stringify(s.sys));
  await dbl(c1);
  s = await until(x => x.sys === '레벨이 모자라 끼울 수 없습니다', ANSWER_MS);
  say('SYS_LEVEL ' + JSON.stringify(s.sys));
  say('SENT_EQUIP_W5 ' + (s.sent.equip - e0));
  say('SENT_EQUIP_END ' + s.sent.equip);
  say('SLOTS_END ' + JSON.stringify(s.slots));
  await park(); await wait(200);
  await shotAll('5-end.png');
  if (!s.conn) throw new Error('끝에 연결이 끊겨 있음');
  if (errors.length) throw new Error('화면 안 오류 ' + errors.slice(0, 3).join(' / '));
  await call('Browser.close');
}

main().then(() => { say('DONE'); process.exit(0); }, e => { say('[FAIL] ' + e.message); process.exit(1); });
