'use strict';
// 장비 강화 웹 검사 · 진짜 서버 판(12-16 장비 강화 설계 9절) — 화면 없는 크롬으로 live.html 을 열어 중계(relay.js)를 거쳐 진짜 존 서버에 개발용 입장하고,
//   진짜 마우스로 대장장이를 눌러 메뉴를 열고 → 「강화」 줄 → 가방 칸 0 → 「강화」 단추를 누른다.
//   판정(소켓으로 나간 요청 · 서버 지표 · DB · 화면)은 이걸 띄우는 봇 테스트 bot_web_item_enhance 가 한다 — check-bag-sort-live.js 와 같은 짜임
//   쓰는 법: node WebClient/tools/check-item-enhance-live.js --zone-port <존 서버 포트> --account <개발용 입장 캐릭터 번호> [--data <격리 폴더 bin>]
//     --data = 웹 파일 서버(serve.js)가 기획 데이터를 읽을 폴더 — 봇 테스트가 바꾼 강화 표를 서버와 화면이 같이 보게 격리 폴더를 준다(없으면 Run/bin)
//     서버는 안 띄운다(봇 테스트가 격리 폴더에 띄운 것에 붙는다). 띄우는 것 = 중계 · 웹 파일 서버(serve.js) · 크롬, 끝나면 셋 다 끈다
//   찍는 줄(표준 출력) — MENU {smith} · SHOP <data-shop 의 enhance> · BEFORE [[칸,아이템,개수,단계]…] · AFTER [[…]] · SENT [[종류,길이,npc,칸,아이템,단계]…]
//     · RESULT [[칸,결과,단계]…] · CHAT [[System] 줄…] · 마지막 줄 DONE 또는 [FAIL] 까닭
//     SENT = 소켓으로 나간 C2S_ITEM_ENHANCE(1150) — 바이트를 숫자로 읽는다(화면 코드 · proto.js 에 안 기댄다 · 정본 = Shared/Protocol/Protocol.h)
//     RESULT = 받은 S2C_ITEM_ENHANCE_RESULT(1151) — 크롬 개발 도구의 소켓 받기 기록을 바이트로 읽는다(check-skill-blink-live.js 와 같은 방식)
//   그림 = build-vs/item-enhance-web-live/*.png(1 = 칸 0 을 고른 강화 창 · 2 = 강화 뒤 가방) · live.html 사본은 끝나면 지운다
const { spawn } = require('child_process');
const fs = require('fs');
const net = require('net');
const os = require('os');
const path = require('path');

const ROOT = path.resolve(__dirname, '..', '..'), WEB = path.join(ROOT, 'WebClient');
const OUT = path.join(ROOT, 'build-vs', 'item-enhance-web-live');
const COPY = 'zz-check-item-enhance-live.html';
const CHROME = 'C:/Program Files/Google/Chrome/Application/chrome.exe';
const W = 1280, H = 800;
const ENTER_MS = 30000;     // 입장 — 표 · 그림을 받고 서버가 내 캐릭터 · 가방 · 대장장이를 보낼 때까지
const STEP_MS = 5000;       // 누른 뒤 화면이 바뀔 때까지(메뉴 · 모드 · 고르기)
const ANSWER_MS = 10000;    // 「강화」를 누른 뒤 결과가 올 때까지
const SMITH = 3;            // NPC 표 3 대장장이
const MSG_ENHANCE = 1150, MSG_RESULT = 1151;   // 번호는 숫자로 — proto.js 가 틀려도 같이 틀리지 않게

const arg = (name) => { const i = process.argv.indexOf('--' + name); return i > 0 ? process.argv[i + 1] : undefined; };
const wait = ms => new Promise(r => setTimeout(r, ms));
const say = s => console.log(s);

// ── 화면 안에 끼우는 손잡이 — 읽기만 한다. 연결 · 입력은 화면 그대로
//   나간 강화 요청은 소켓에서 바이트로 센다 — 종류 · 길이 · npc(@4) · 칸(@8) · 아이템(@10) · 단계(@14)
const HOOK = `
  const wsSend=WebSocket.prototype.send; const enhSent=[];
  WebSocket.prototype.send=function(b){ const u=b instanceof ArrayBuffer ? new Uint8Array(b) : new Uint8Array(b.buffer, b.byteOffset, b.byteLength);
    if(u.length>=4 && (u[2]|u[3]<<8)===${MSG_ENHANCE}){ const d=new DataView(u.buffer, u.byteOffset, u.byteLength);
      enhSent.push([d.getUint16(2,true), u.length, u.length>=8 ? d.getInt32(4,true) : -1, u.length>=10 ? d.getUint16(8,true) : -1, u.length>=14 ? d.getInt32(10,true) : -1, u.length>=15 ? d.getUint8(14) : -1]); }
    return wsSend.call(this,b); };
  window.__t={
    smith(){ for(const [id,o] of others){ if(o.disp===P.DISPLAY_NPC && o.defId===${SMITH}) return id; } return 0; },
    ready(){ return ITEMS.size>0 && !!ITEM_SHEET && !!self && bag.slots.has(0) && NPCS.has(${SMITH}) && enhMax()>0 && this.smith()!==0; },
    layout(){ const c=cv.getBoundingClientRect(), S=shopLayout(), B=bagLayout();   // 평범한 사각형만 — shopLayout 은 액터(Map 든 객체)를 품어 그대로 넘기면 못 옮긴다
      return { scale:UI_SCALE, left:c.left, top:c.top, bag:{ x:B.px, y:B.py, w:B.pw, h:B.ph, cells:B.cells },
               shop: S ? { x:S.x, y:S.y, w:S.w, h:S.h, smith:S.smith||null, btns:S.btns } : null }; },
    npcPoint(){ const o=others.get(this.smith()); if(!o) return null; const b=charBox(o); return { x:b.x+b.w/2, y:b.y+b.h/2 }; },
    cells:()=>JSON.parse(document.documentElement.getAttribute('data-bag')||'{}').cells||[],
    shop:()=>JSON.parse(document.documentElement.getAttribute('data-shop')||'null'),
    mode:()=>shop.mode,
    chat:()=>chatLog.filter(l=>l.sys).map(l=>l.msg),
    sent:()=>enhSent.slice(),
    conn:()=>!!ws && ws.readyState===1,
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

  const prof = fs.mkdtempSync(path.join(os.tmpdir(), 'item-enhance-live-'));
  let relay, serve, chrome;
  try {
    fs.writeFileSync(path.join(WEB, COPY), live);
    const [wsPort, httpPort] = [await freePort(), await freePort()];
    relay = spawn(process.execPath, [path.join(WEB, 'relay.js'), '--ws', String(wsPort), '--server-port', String(zonePort)], { cwd: WEB, stdio: ['ignore', 'pipe', 'pipe'] });
    let relayOut = '';
    relay.stdout.on('data', d => { relayOut += d; }); relay.stderr.on('data', d => { relayOut += d; });
    for (let i = 0; i < 50 && !relayOut.includes('[relay] WS'); i++) await wait(100);
    if (!relayOut.includes('[relay] WS')) throw new Error('중계가 안 떴다' + (relayOut.includes("Cannot find module 'ws'") ? ' — ws 꾸러미 없음(WebClient 에서 npm ci)' : '') + ' — ' + relayOut.replace(/\s+/g, ' ').trim().slice(0, 200));
    const dataDir = arg('data');
    serve = spawn(process.execPath, [path.join(WEB, 'serve.js'), '--port', String(httpPort), ...(dataDir ? ['--data', dataDir] : [])], { stdio: 'ignore' });
    // --no-sandbox — AI 단계는 Codex 샌드박스 안에서 돈다(check-bag-sort-live.js 와 같은 까닭). 여는 것은 우리 로컬 페이지뿐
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
  let page;
  for (let i = 0; i < 75 && !page; i++) {
    await wait(200);
    try { const p = fs.readFileSync(path.join(prof, 'DevToolsActivePort'), 'utf8').split('\n')[0]; page = (await (await fetch(`http://127.0.0.1:${p}/json`)).json()).find(x => x.type === 'page'); } catch { /* 아직 */ }
  }
  if (!page) throw new Error('크롬에 못 붙었다');
  const w = new WebSocket(page.webSocketDebuggerUrl); await new Promise(r => { w.onopen = r; });
  let id = 0; const pend = new Map(), errors = [], results = [];
  w.onmessage = e => { const m = JSON.parse(e.data);
    if (m.method === 'Runtime.exceptionThrown') errors.push(m.params.exceptionDetails.exception?.description || m.params.exceptionDetails.text);
    // 받은 소켓 프레임 — 중계는 서버 패킷을 그대로 이어 붙여 보낸다(한 프레임에 여럿일 수 있다). 1151 만 바이트로 뽑는다
    if (m.method === 'Network.webSocketFrameReceived' && m.params.response.opcode === 2) {
      const b = Buffer.from(m.params.response.payloadData, 'base64');
      for (let o = 0; o + 4 <= b.length;) { const size = b.readUInt16LE(o), type = b.readUInt16LE(o + 2); if (size < 4) break;
        if (type === MSG_RESULT && o + 8 <= b.length) results.push([b.readUInt16LE(o + 4), b.readUInt8(o + 6), b.readUInt8(o + 7), size]);
        o += size; }
    }
    if (pend.has(m.id)) { pend.get(m.id)(m); pend.delete(m.id); } };
  const call = (method, params = {}) => new Promise(r => { pend.set(++id, r); w.send(JSON.stringify({ id, method, params })); });
  const js = async expression => { const r = await call('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true });
    if (r.error || r.result.exceptionDetails) throw new Error('화면 안 오류: ' + JSON.stringify(r.error || r.result.exceptionDetails.exception?.description)); return r.result.result.value; };
  await call('Runtime.enable'); await call('Page.enable'); await call('Network.enable');
  await call('Emulation.setDeviceMetricsOverride', { width: W, height: H, deviceScaleFactor: 1, mobile: false });
  await call('Page.navigate', { url });

  // ── 입장 — 화면이 스스로 중계에 붙어 입장 요청을 보내고, 서버가 가방 · 대장장이를 보낸다
  let ready = false;
  const t0 = Date.now();
  while (!ready && Date.now() - t0 < ENTER_MS) { await wait(200); try { ready = await js('!!window.__t && window.__t.ready()'); } catch { /* 아직 */ } }
  if (!ready) throw new Error('입장 못 함(내 캐릭터 · 가방 칸 0 · 대장장이 · 강화 표 중 안 옴) ' + errors.slice(0, 3).join(' / '));
  await wait(500);
  const layout = () => js('__t.layout()');
  const point = async (x, y) => { const L = await layout(); return { x: L.left + x * L.scale, y: L.top + y * L.scale }; };
  const clickAt = async (x, y) => {
    const p = await point(x, y);
    await call('Input.dispatchMouseEvent', { type: 'mouseMoved', ...p });
    await call('Input.dispatchMouseEvent', { type: 'mousePressed', ...p, button: 'left', clickCount: 1 });
    await call('Input.dispatchMouseEvent', { type: 'mouseReleased', ...p, button: 'left', clickCount: 1 });
    await wait(80);
  };
  const clickRect = r => clickAt(r.x + r.w / 2, r.y + r.h / 2);
  const until = async (expr, ms) => { const t = Date.now(); while (Date.now() - t < ms) { if (await js(expr)) return true; await wait(100); } return false; };
  // 그림 — 못 찍어도 판정과 무관하다(한 줄 남기고 넘어간다). 너비 · 높이도 화면 배율을 곱한다
  const shot = async (name, r) => { if (!r) { say('SHOT ' + name + ' 창 없음'); return; } const L = await layout(), p = await point(r.x - 4, r.y - 4);
    const s = await call('Page.captureScreenshot', { format: 'png', clip: { ...p, width: (r.w + 8) * L.scale, height: (r.h + 8) * L.scale, scale: 2 } });
    if (s.result && s.result.data) fs.writeFileSync(path.join(OUT, name), Buffer.from(s.result.data, 'base64')); else say('SHOT ' + name + ' 못 찍음 ' + JSON.stringify(s.error || s).slice(0, 200)); };

  say('BEFORE ' + JSON.stringify(await js('__t.cells()')));
  const sent0 = (await js('__t.sent()')).length;

  // ── 1 대장장이를 진짜 마우스로 누름 → 메뉴 · 「강화」 줄
  const np = await js('__t.npcPoint()');
  if (!np) throw new Error('대장장이 자리를 못 구함');
  await clickAt(np.x, np.y);
  if (!await until("__t.mode()==='menu'", STEP_MS)) throw new Error('대장장이를 눌러도 메뉴가 안 열림 — 모드 ' + await js('__t.mode()'));
  const menu = (await layout()).shop;
  say('MENU ' + JSON.stringify({ smith: !!menu.smith, npc: (await js('__t.shop()')).defId }));
  if (!menu.smith) throw new Error('메뉴에 「강화」 줄이 없음');

  // ── 2 「강화」 줄 → 강화 모드(가방이 장비 탭으로 열린다) → 가방 칸 0
  await clickRect(menu.smith);
  if (!await until("__t.mode()==='enhance'", STEP_MS)) throw new Error('「강화」 줄을 눌러도 강화 모드가 아님 — 모드 ' + await js('__t.mode()'));
  const bag = (await layout()).bag, cell0 = bag.cells.find(c => c.slot === 0);
  if (!cell0) throw new Error('가방 장비 탭에 칸 0 이 안 보임');
  await clickAt(cell0.x + 18, cell0.y + 18);
  if (!await until('(__t.shop().enhance||{}).slot===0', STEP_MS)) throw new Error('칸 0 을 눌러도 안 골라짐 ' + JSON.stringify(await js('__t.shop()')));
  await wait(200);
  say('SHOP ' + JSON.stringify((await js('__t.shop()')).enhance));
  await shot('1-enhance-window.png', (await layout()).shop);

  // ── 3 「강화」 단추를 진짜 마우스로 → 결과 한 장 · 칸 0 단계 1
  await clickRect((await layout()).shop.btns.enh);
  const t1 = Date.now();
  while (Date.now() - t1 < ANSWER_MS && !results.length) await wait(100);
  await wait(800);   // 결과 뒤 더 오는 것이 없나 — 화면 갱신도 기다린다
  say('SENT ' + JSON.stringify((await js('__t.sent()')).slice(sent0)));
  say('RESULT ' + JSON.stringify(results));
  say('AFTER ' + JSON.stringify(await js('__t.cells()')));
  say('CHAT ' + JSON.stringify(await js('__t.chat()')));
  say('SHOP2 ' + JSON.stringify((await js('__t.shop()')).enhance));
  await shot('2-after-bag.png', (await layout()).bag);
  await shot('3-after-window.png', (await layout()).shop);
  if (!await js('__t.conn()')) throw new Error('끝에 연결이 끊겨 있음');
  if (errors.length) throw new Error('화면 안 오류 ' + errors.slice(0, 3).join(' / '));
  await call('Browser.close');
}

main().then(() => { say('DONE'); process.exit(0); }, e => { say('[FAIL] ' + e.message); process.exit(1); });
