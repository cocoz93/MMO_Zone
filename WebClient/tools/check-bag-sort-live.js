'use strict';
// 가방 정리 웹 검사 · 진짜 서버 판(12-15 공정 다지기 4-E) — 화면 없는 크롬으로 live.html 을 열어 중계(relay.js)를 거쳐 진짜 존 서버에 개발용 입장하고,
//   진짜 마우스로 「정리」를 누른 뒤 화면의 가방 칸을 앞 · 뒤로 찍는다. 판정(심은 칸 · 정리된 칸 · 서버 지표 · DB)은 이걸 띄우는 봇 테스트 bot_web_bag_sort 가 한다
//   쓰는 법: node WebClient/tools/check-bag-sort-live.js --zone-port <존 서버 포트> --account <개발용 입장 캐릭터 번호>
//     서버는 안 띄운다(봇 테스트가 격리 폴더에 띄운 것에 붙는다). 띄우는 것 = 중계 · 웹 파일 서버(serve.js) · 크롬, 끝나면 셋 다 끈다
//   찍는 줄(표준 출력) — BEFORE [[칸,아이템,개수]…] · AFTER [[…]] · SENT <소켓으로 나간 정리 요청(1140) 수> · 마지막 줄 DONE 또는 [FAIL] 까닭
//   가짜 연결 판(check-bag-sort.js)은 바이트를 숫자로 맞추고 빠르다 — 그대로 둔다. 이 판은 「화면에서 누름 → 서버가 답함 → DB」를 한 줄로 잇는 것만 본다
//   그림 = build-vs/bag-sort-web-live/*.png · live.html 사본은 끝나면 지운다
const { spawn } = require('child_process');
const fs = require('fs');
const net = require('net');
const os = require('os');
const path = require('path');

const ROOT = path.resolve(__dirname, '..', '..'), WEB = path.join(ROOT, 'WebClient');
const OUT = path.join(ROOT, 'build-vs', 'bag-sort-web-live');
const COPY = 'zz-check-bag-sort-live.html';
const CHROME = 'C:/Program Files/Google/Chrome/Application/chrome.exe';
const W = 1280, H = 800;
const ENTER_MS = 30000;     // 입장 — 표 · 그림을 받고 서버가 가방을 보낼 때까지
const ANSWER_MS = 10000;    // 「정리」를 누른 뒤 칸이 바뀌기 시작할 때까지
const QUIET_MS = 800;       // 칸이 더 안 바뀌면 다 받은 것으로 — 서버는 바뀐 칸마다 한 장씩 보낸다

const arg = (name) => { const i = process.argv.indexOf('--' + name); return i > 0 ? process.argv[i + 1] : undefined; };
const wait = ms => new Promise(r => setTimeout(r, ms));
const say = s => console.log(s);

// ── 화면 안에 끼우는 손잡이 — 읽기만 한다. 연결 · 입력은 화면 그대로(가짜 판과 다른 점)
//   나간 정리 요청은 소켓에서 센다 — 화면의 bag.sorts 는 보내기와 따로 오르는 수라, 보내는 줄이 빠져도 1 이 된다(일부러 틀리기 ⑶에서 확인)
//   번호 1140(C2S_INVENTORY_SORT)은 숫자로 적는다 — P.MSG 로 쓰면 proto.js 가 틀려도 같이 틀린다(정본 = Shared/Protocol/Protocol.h)
const HOOK = `
  const wsSend=WebSocket.prototype.send; let sortSent=0;
  WebSocket.prototype.send=function(b){ const u=b instanceof ArrayBuffer ? new Uint8Array(b) : new Uint8Array(b.buffer, b.byteOffset, b.byteLength); if(u.length>=4 && (u[2]|u[3]<<8)===1140) sortSent++; return wsSend.call(this,b); };
  window.__t={
    ready:()=>ITEMS.size>0 && !!ITEM_SHEET && !!self && bag.slots.size>0,
    layout(){ const c=cv.getBoundingClientRect(); return { scale:UI_SCALE, left:c.left, top:c.top, bag:bagLayout() }; },
    state:()=>({ slots:[...bag.slots].map(([s,e])=>[s,e.id,e.c]).sort((a,b)=>a[0]-b[0]), sorts:JSON.parse(document.documentElement.getAttribute('data-bag')).sorts,
      open:bag.open, fold:bag.fold, tab:bag.tab, conn:!!ws && ws.readyState===1, sent:sortSent }),
  };
})();`;

const freePort = () => new Promise((ok, no) => { const s = net.createServer(); s.on('error', no); s.listen(0, '127.0.0.1', () => { const p = s.address().port; s.close(() => ok(p)); }); });

async function main() {
  const zonePort = Number(arg('zone-port')), account = String(arg('account') || '').replace(/[^0-9]/g, '');
  if (!zonePort || !account) throw new Error('--zone-port <포트> --account <캐릭터 번호> 가 필요하다');
  let live = fs.readFileSync(path.join(WEB, 'live.html'), 'utf8');
  const end = live.lastIndexOf('})();');
  if (end < 0) throw new Error('live.html 끝의 })(); 를 못 찾음');
  live = live.slice(0, end) + HOOK + live.slice(end + 5);
  fs.mkdirSync(OUT, { recursive: true });

  const prof = fs.mkdtempSync(path.join(os.tmpdir(), 'bag-sort-live-'));
  let relay, serve, chrome;
  try {
    fs.writeFileSync(path.join(WEB, COPY), live);
    const [wsPort, httpPort] = [await freePort(), await freePort()];
    relay = spawn(process.execPath, [path.join(WEB, 'relay.js'), '--ws', String(wsPort), '--server-port', String(zonePort)], { cwd: WEB, stdio: ['ignore', 'pipe', 'pipe'] });
    let relayOut = '';
    relay.stdout.on('data', d => { relayOut += d; }); relay.stderr.on('data', d => { relayOut += d; });
    for (let i = 0; i < 50 && !relayOut.includes('[relay] WS'); i++) await wait(100);
    if (!relayOut.includes('[relay] WS')) throw new Error('중계가 안 떴다' + (relayOut.includes("Cannot find module 'ws'") ? ' — ws 꾸러미 없음(WebClient 에서 npm ci)' : '') + ' — ' + relayOut.replace(/\s+/g, ' ').trim().slice(0, 200));   // 한 줄로 — 실패 까닭은 칸의 첫 줄만 남는다
    serve = spawn(process.execPath, [path.join(WEB, 'serve.js'), '--port', String(httpPort)], { stdio: 'ignore' });
    // --no-sandbox — AI 단계는 Codex 샌드박스 안에서 돈다(Tools/Pipeline/guard.js). 그 안에서는 크롬 자체 샌드박스가 못 떠 몇 초 만에 죽는다(12-15 실측 · 끝 코드 0x80000003). 여는 것은 우리 로컬 페이지뿐
    chrome = spawn(CHROME, ['--headless=new', '--disable-gpu', '--no-first-run', '--no-sandbox', `--window-size=${W},${H}`, '--user-data-dir=' + prof, '--remote-debugging-port=0', 'about:blank'], { stdio: 'ignore' });
    await run(prof, `http://127.0.0.1:${httpPort}/${COPY}?ws=ws://127.0.0.1:${wsPort}&account=${account}&ui=1`);
  } finally {
    for (const p of [relay, serve]) if (p) p.kill();
    if (chrome) { await Promise.race([new Promise(r => { if (chrome.exitCode !== null) r(); else chrome.once('exit', r); }), wait(3000)]); if (chrome.exitCode === null) chrome.kill(); }
    if (fs.existsSync(path.join(WEB, COPY))) fs.unlinkSync(path.join(WEB, COPY));
    await wait(500);
    try { fs.rmSync(prof, { recursive: true, force: true, maxRetries: 5, retryDelay: 300 }); } catch (e) { say('임시 프로필을 못 지움(결과와 무관): ' + prof); }
  }
}

async function run(prof, url) {
  // ── 크롬에 붙기 — 포트는 크롬이 골라 파일에 적는다(check-bag-sort.js 와 같은 방식)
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

  // ── 입장 — 화면이 스스로 중계에 붙어 입장 요청을 보내고, 서버가 가방을 보낸다
  let ready = false;
  const t0 = Date.now();
  while (!ready && Date.now() - t0 < ENTER_MS) { await wait(200); try { ready = await js('!!window.__t && window.__t.ready()'); } catch { /* 아직 */ } }
  if (!ready) throw new Error('입장 못 함(내 캐릭터 · 가방이 안 옴) ' + errors.slice(0, 3).join(' / '));
  await wait(500);   // 입장 직후 몰려오는 패킷이 다 들어오게
  const state = () => js('__t.state()'), layout = () => js('__t.layout()');
  const point = async (x, y) => { const L = await layout(); return { x: L.left + x * L.scale, y: L.top + y * L.scale }; };
  const click = async r => {
    const p = await point(r.x + r.w / 2, r.y + r.h / 2);
    await call('Input.dispatchMouseEvent', { type: 'mouseMoved', ...p });
    await call('Input.dispatchMouseEvent', { type: 'mousePressed', ...p, button: 'left', clickCount: 1 });
    await call('Input.dispatchMouseEvent', { type: 'mouseReleased', ...p, button: 'left', clickCount: 1 });
    await wait(60);
  };
  const shot = async name => { const L = (await layout()).bag; const p = await point(L.px - 4, L.py - 4);
    const s = await call('Page.captureScreenshot', { format: 'png', clip: { ...p, width: L.pw + 8, height: L.ph + 8, scale: 2 } }); fs.writeFileSync(path.join(OUT, name), Buffer.from(s.result.data, 'base64')); };

  for (const type of ['keyDown', 'keyUp']) await call('Input.dispatchKeyEvent', { type, code: 'KeyI', key: 'i', windowsVirtualKeyCode: 73 });
  await wait(200);
  let s = await state();
  if (!s.open || s.fold) throw new Error('I 를 눌러도 가방 창이 안 열림 ' + JSON.stringify(s));
  const before = s.slots, sent0 = s.sent;
  say('BEFORE ' + JSON.stringify(before));
  await shot('1-before.png');

  // ── 「정리」 누름 → 칸이 바뀌기 시작하면 더 안 바뀔 때까지
  await click((await layout()).bag.sort);
  let last = JSON.stringify(before), changedAt = 0;
  const t1 = Date.now();
  while (Date.now() - t1 < ANSWER_MS + QUIET_MS) {
    await wait(100);
    const now = JSON.stringify((await state()).slots);
    if (now !== last) { last = now; changedAt = Date.now(); }
    else if (changedAt && Date.now() - changedAt >= QUIET_MS) break;
    else if (!changedAt && Date.now() - t1 >= ANSWER_MS) break;
  }
  s = await state();
  say('AFTER ' + JSON.stringify(s.slots));
  say('SENT ' + (s.sent - sent0));
  await shot('2-after.png');
  if (!s.conn) throw new Error('끝에 연결이 끊겨 있음');
  if (errors.length) throw new Error('화면 안 오류 ' + errors.slice(0, 3).join(' / '));
  await call('Browser.close');
}

main().then(() => { say('DONE'); process.exit(0); }, e => { say('[FAIL] ' + e.message); process.exit(1); });
