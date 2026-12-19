'use strict';
// 1:1 결투 웹 검사 · 진짜 서버 판(12-16 결투 설계 11절) — 화면 없는 크롬으로 live.html 을 열어 중계(relay.js)를 거쳐 진짜 존 서버에 개발용 입장하고,
//   진짜 마우스로 상대(C++ 봇 V)를 눌러 캐릭터 메뉴 「결투」 → (V 가 수락하고 때린다) 체력 1 · 「결투에서 졌습니다」 → (V 가 신청한다) 진짜 마우스로 신청 창 「수락」
//   → (V 가 끊긴다) 「상대가 자리를 떠 결투가 끝났습니다」.
//   판정(소켓으로 나간 요청 · 서버 지표 · DB · 화면)은 이걸 띄우는 봇 테스트 bot_web_duel 이 한다 — check-friend-live.js 와 같은 짜임
//   쓰는 법: node WebClient/tools/check-duel-live.js --zone-port <존 서버 포트> --account <개발용 입장 캐릭터 번호> --opp <상대 V 의 액터 번호> --flag <깃발 파일 앞부분>
//     깃발 둘 — <앞부분>.floored = 체력 1 · 진 안내를 그린 뒤(봇 테스트가 보고 V 로 신청한다) · <앞부분>.accepted = 수락해 결투 상대가 다시 V 가 된 뒤(봇 테스트가 보고 V 를 끊는다)
//     서버는 안 띄운다(봇 테스트가 격리 폴더에 띄운 것에 붙는다). 띄우는 것 = 중계 · 웹 파일 서버(serve.js) · 크롬, 끝나면 셋 다 끈다
//   찍는 줄(표준 출력) — ENTER {…} · MENU {…} · STATE_START {…} · STATE_FLOOR {…} · ASK {…} · STATE_ACCEPT {…} · STATE_LEFT {…} · SYSTEM [..]
//     · SENT_REQUEST n · SENT_ANSWER n · SENT [[종류,길이,값…]…] · RECV [[종류,길이,값…]…] · 마지막 줄 DONE 또는 [FAIL] 까닭
//     SENT = 소켓으로 나간 C2S_DUEL_REQUEST(1170 · 대상 @4) · C2S_DUEL_ANSWER(1171 · 신청 번호 @4 · 수락 @8) — 바이트를 숫자로 읽는다(화면 코드 · proto.js 에 안 기댄다 · 정본 = Shared/Protocol/Protocol.h)
//     RECV = 받은 결투 패킷(1172~1176) — 크롬 개발 도구의 소켓 받기 기록을 바이트로 읽는다
//   그림 = build-vs/duel-web-live/*.png(1 = 캐릭터 메뉴 · 2 = 결투 중 머리 위 표시 · 3 = 받은 신청 창 · 4 = 끝난 뒤) · live.html 사본은 끝나면 지운다
const { spawn } = require('child_process');
const fs = require('fs');
const net = require('net');
const os = require('os');
const path = require('path');

const ROOT = path.resolve(__dirname, '..', '..'), WEB = path.join(ROOT, 'WebClient');
const OUT = path.join(ROOT, 'build-vs', 'duel-web-live');
const COPY = 'zz-check-duel-live.html';
const CHROME = 'C:/Program Files/Google/Chrome/Application/chrome.exe';
const W = 1280, H = 800;
const ENTER_MS = 30000;     // 입장 — 표 · 그림을 받고 서버가 내 캐릭터 · 상대 V 를 보낼 때까지
const STEP_MS = 5000;       // 누른 뒤 화면이 바뀔 때까지(메뉴 열기 · V 의 수락 · 신청 창 · 수락 답)
const FLOOR_MS = 15000;     // V 가 600ms 마다 한 대 — 여섯째가 바닥(680 = 119 × 5 + 85) · 봇 테스트가 깃발을 100ms 마다 본다
const LEAVE_MS = 15000;     // 깃발을 쓴 뒤 봇 테스트가 V 를 끊고 그 LEFT 가 화면에 닿을 때까지
const MSG_REQUEST = 1170, MSG_ANSWER = 1171, MSG_ASK = 1172, MSG_ASK_END = 1173, MSG_START = 1174, MSG_END = 1175, MSG_FAIL = 1176;   // 번호는 숫자로 — proto.js 가 틀려도 같이 틀리지 않게

const arg = (name) => { const i = process.argv.indexOf('--' + name); return i > 0 ? process.argv[i + 1] : undefined; };
const wait = ms => new Promise(r => setTimeout(r, ms));
const say = s => console.log(s);

// ── 화면 안에 끼우는 손잡이 — 읽기만 한다. 연결 · 입력은 화면 그대로
//   나간 결투 요청은 소켓에서 바이트로 센다 — 1170 [종류, 길이, 대상] · 1171 [종류, 길이, 신청 번호, 수락]
//   좌표는 캔버스 좌표(ex/ey = offset / UI_SCALE) — 진짜 마우스는 layout() 으로 화면 좌표로 바꿔 누른다(check-bag-sort-live.js 와 같다)
const HOOK = `
  const duWsSend=WebSocket.prototype.send; const duSent=[];
  WebSocket.prototype.send=function(b){ const u=b instanceof ArrayBuffer ? new Uint8Array(b) : new Uint8Array(b.buffer, b.byteOffset, b.byteLength);
    const t=u.length>=4 ? (u[2]|u[3]<<8) : 0;
    if(t===${MSG_REQUEST} || t===${MSG_ANSWER}){ const d=new DataView(u.buffer, u.byteOffset, u.byteLength);
      duSent.push(t===${MSG_REQUEST} ? [t, u.length, u.length>=8 ? d.getInt32(4,true) : null]
                                     : [t, u.length, u.length>=8 ? d.getUint32(4,true) : null, u.length>=9 ? u[8] : null]); }
    return duWsSend.call(this,b); };
  window.__t={
    ready(){ return !!self && self.hp!==null && !jobPicking(); },
    sees:id=>others.has(id),
    layout(){ const c=cv.getBoundingClientRect(); return { scale:UI_SCALE, left:c.left, top:c.top }; },
    charPt(id){ const o=others.get(id); if(!o) return null; const b=charBox(o); return { x:b.x+b.w/2, y:b.y+b.h/2 }; },
    menu:()=>party.menu ? { id:party.menu.id, duel:partyMenuLayout().duel } : null,
    askBtn:()=>duel.ask ? duelAskLayout().accept : null,
    duel:()=>JSON.parse(document.documentElement.getAttribute('data-duel')||'null'),
    me:()=>self ? { id:self.id, hp:self.hp, maxHp:self.maxHp, dead:!!self.dead } : null,
    chat:()=>chatLog.filter(l=>l.sys).map(l=>l.msg),
    sent:()=>duSent.slice(),
    conn:()=>!!ws && ws.readyState===1,
  };
})();`;

const freePort = () => new Promise((ok, no) => { const s = net.createServer(); s.on('error', no); s.listen(0, '127.0.0.1', () => { const p = s.address().port; s.close(() => ok(p)); }); });

async function main() {
  const zonePort = Number(arg('zone-port')), account = String(arg('account') || '').replace(/[^0-9]/g, '');
  const opp = Number(arg('opp')), flag = arg('flag');
  if (!zonePort || !account || !opp || !flag) throw new Error('--zone-port <포트> --account <캐릭터 번호> --opp <상대 액터 번호> --flag <깃발 파일 앞부분> 이 필요하다');
  let live = fs.readFileSync(path.join(WEB, 'live.html'), 'utf8');
  const end = live.lastIndexOf('})();');
  if (end < 0) throw new Error('live.html 끝의 })(); 를 못 찾음');
  live = live.slice(0, end) + HOOK + live.slice(end + 5);
  fs.mkdirSync(OUT, { recursive: true });
  for (const f of [flag + '.floored', flag + '.accepted']) if (fs.existsSync(f)) fs.unlinkSync(f);

  const prof = fs.mkdtempSync(path.join(os.tmpdir(), 'duel-live-'));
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
    // --no-sandbox — AI 단계는 Codex 샌드박스 안에서 돈다(check-bag-sort-live.js 와 같은 까닭). 여는 것은 우리 로컬 페이지뿐
    chrome = spawn(CHROME, ['--headless=new', '--disable-gpu', '--no-first-run', '--no-sandbox', `--window-size=${W},${H}`, '--user-data-dir=' + prof, '--remote-debugging-port=0', 'about:blank'], { stdio: 'ignore' });
    await run(prof, `http://127.0.0.1:${httpPort}/${COPY}?ws=ws://127.0.0.1:${wsPort}&account=${account}&ui=1`, opp, flag);
  } finally {
    for (const p of [relay, serve]) if (p) p.kill();
    if (chrome) { await Promise.race([new Promise(r => { if (chrome.exitCode !== null) r(); else chrome.once('exit', r); }), wait(3000)]); if (chrome.exitCode === null) chrome.kill(); }
    if (fs.existsSync(path.join(WEB, COPY))) fs.unlinkSync(path.join(WEB, COPY));
    await wait(500);
    try { fs.rmSync(prof, { recursive: true, force: true, maxRetries: 5, retryDelay: 300 }); } catch (e) { say('임시 프로필을 못 지움(결과와 무관): ' + prof); }
  }
}

async function run(prof, url, opp, flag) {
  let page;
  for (let i = 0; i < 75 && !page; i++) {
    await wait(200);
    try { const p = fs.readFileSync(path.join(prof, 'DevToolsActivePort'), 'utf8').split('\n')[0]; page = (await (await fetch(`http://127.0.0.1:${p}/json`)).json()).find(x => x.type === 'page'); } catch { /* 아직 */ }
  }
  if (!page) throw new Error('크롬에 못 붙었다');
  const w = new WebSocket(page.webSocketDebuggerUrl); await new Promise(r => { w.onopen = r; });
  let id = 0; const pend = new Map(), errors = [], recv = [];
  w.onmessage = e => { const m = JSON.parse(e.data);
    if (m.method === 'Runtime.exceptionThrown') errors.push(m.params.exceptionDetails.exception?.description || m.params.exceptionDetails.text);
    // 받은 소켓 프레임 — 중계는 서버 패킷을 그대로 이어 붙여 보낸다(한 프레임에 여럿일 수 있다). 결투 1172~1176 만 바이트로 뽑는다
    if (m.method === 'Network.webSocketFrameReceived' && m.params.response.opcode === 2) {
      const b = Buffer.from(m.params.response.payloadData, 'base64');
      for (let o = 0; o + 4 <= b.length;) { const size = b.readUInt16LE(o), type = b.readUInt16LE(o + 2); if (size < 4) break;
        if (type >= MSG_ASK && type <= MSG_FAIL && o + size <= b.length) {
          if (type === MSG_ASK) recv.push([type, size, b.readUInt32LE(o + 4), b.readInt32LE(o + 16)]);                       // 신청 번호 · 신청자 액터(PartyPerson @8 의 actorId @8)
          else if (type === MSG_ASK_END) recv.push([type, size, b.readUInt32LE(o + 4), b.readUInt8(o + 8)]);                // 신청 번호 · 까닭
          else if (type === MSG_START) recv.push([type, size, b.readInt32LE(o + 12)]);                                     // 상대 액터(PartyPerson @4 의 actorId @8)
          else if (type === MSG_END) recv.push([type, size, b.readUInt8(o + 4), b.readInt32LE(o + 5)]);                   // 까닭 · 사람
          else recv.push([type, size, b.readUInt8(o + 4)]);                                                               // 거절 까닭
        }
        o += size; }
    }
    if (pend.has(m.id)) { pend.get(m.id)(m); pend.delete(m.id); } };
  const call = (method, params = {}) => new Promise(r => { pend.set(++id, r); w.send(JSON.stringify({ id, method, params })); });
  const js = async expression => { const r = await call('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true });
    if (r.error || r.result.exceptionDetails) throw new Error('화면 안 오류: ' + JSON.stringify(r.error || r.result.exceptionDetails.exception?.description)); return r.result.result.value; };
  await call('Runtime.enable'); await call('Page.enable'); await call('Network.enable');
  await call('Emulation.setDeviceMetricsOverride', { width: W, height: H, deviceScaleFactor: 1, mobile: false });
  await call('Page.navigate', { url });

  // ── 입장 — 화면이 스스로 중계에 붙어 입장 요청을 보내고, 서버가 내 캐릭터 · 옆의 V 를 보낸다
  let ready = false;
  const t0 = Date.now();
  while (!ready && Date.now() - t0 < ENTER_MS) { await wait(200); try { ready = await js(`!!window.__t && window.__t.ready() && window.__t.sees(${opp})`); } catch { /* 아직 */ } }
  const state = async () => ({ me: await js('__t.me()'), duel: await js('__t.duel()'), sees: await js(`__t.sees(${opp})`) });
  say('ENTER ' + JSON.stringify(ready ? await state() : null));
  if (!ready) throw new Error('입장 못 함(내 캐릭터 · 상대 V 중 안 옴 · 직업 고르기 창) ' + errors.slice(0, 3).join(' / '));
  await wait(500);
  const clickAt = async (x, y) => {
    await call('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y });
    await call('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', clickCount: 1 });
    await call('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 });
    await wait(80);
  };
  // 캔버스 좌표 → 화면 좌표(진짜 마우스가 누를 자리)
  const clickCanvas = async (x, y) => { const L = await js('__t.layout()'); await clickAt(L.left + x * L.scale, L.top + y * L.scale); };
  const clickRect = r => clickCanvas(r.x + r.w / 2, r.y + r.h / 2);
  const until = async (expr, ms) => { const t = Date.now(); while (Date.now() - t < ms) { if (await js(expr)) return true; await wait(100); } return false; };
  const shot = async (name) => { const s = await call('Page.captureScreenshot', { format: 'png' });
    if (s.result && s.result.data) fs.writeFileSync(path.join(OUT, name), Buffer.from(s.result.data, 'base64')); else say('SHOT ' + name + ' 못 찍음 ' + JSON.stringify(s.error || s).slice(0, 200)); };
  const lastSys = async () => { const c = await js('__t.chat()'); return c.length ? c[c.length - 1] : null; };
  const dump = async () => { say('SENT ' + JSON.stringify(await js('__t.sent()'))); say('RECV ' + JSON.stringify(recv)); say('SYSTEM ' + JSON.stringify(await js('__t.chat()'))); };

  // ── 1 진짜 마우스로 V → 캐릭터 메뉴 → 「결투」
  const pt = await js(`__t.charPt(${opp})`);
  if (!pt) throw new Error('V 의 화면 자리를 못 읽음');
  await clickCanvas(pt.x, pt.y);
  if (!await until(`__t.menu()?.id===${opp}`, STEP_MS)) throw new Error('V 를 눌러도 캐릭터 메뉴가 안 열림 — 메뉴 ' + JSON.stringify(await js('__t.menu()')));
  const menu = await js('__t.menu()');
  say('MENU ' + JSON.stringify(menu));
  await shot('1-menu.png');
  await clickRect(menu.duel);

  // ── 2 V 가 수락 → 결투 상대 = V(머리 위 「결투」)
  const started = await until(`__t.duel()?.with===${opp}`, STEP_MS);
  say('STATE_START ' + JSON.stringify({ ...(await state()), sys: await lastSys() }));
  if (!started) { await dump(); throw new Error('「결투」를 누른 뒤 결투가 안 시작됨(V 가 수락 못 함 · 신청이 안 나감)'); }
  await shot('2-start.png');

  // ── 3 V 의 평타 → 체력 1 에서 멈춤 · 「결투에서 졌습니다」 · 쓰러지지 않음
  const floored = await until(`__t.me()?.hp===1 && __t.duel()?.with===0 && __t.duel()?.lastEnd==='DEFEATED'`, FLOOR_MS);
  await wait(300);   // 바닥 뒤 더 오는 것(죽음 · 체력 0)이 없나
  say('STATE_FLOOR ' + JSON.stringify({ ...(await state()), sys: await lastSys() }));
  if (!floored) { await dump(); throw new Error('체력 1 · 결투 끝(DEFEATED)이 화면에 안 옴'); }
  fs.writeFileSync(flag + '.floored', 'floored\n');   // 봇 테스트가 이걸 보고 V 로 신청한다

  // ── 4 V 의 신청 → 신청 창 → 진짜 마우스로 「수락」 → 결투 상대 = V
  if (!await until('!!__t.askBtn()', STEP_MS)) { await dump(); throw new Error('V 의 신청 창이 안 뜸'); }
  say('ASK ' + JSON.stringify(await js('__t.duel()')));
  await shot('3-ask.png');
  await clickRect(await js('__t.askBtn()'));
  const accepted = await until(`__t.duel()?.with===${opp}`, STEP_MS);
  say('STATE_ACCEPT ' + JSON.stringify({ ...(await state()), sys: await lastSys() }));
  if (!accepted) { await dump(); throw new Error('「수락」을 눌러도 결투가 안 시작됨'); }
  fs.writeFileSync(flag + '.accepted', 'accepted\n');   // 봇 테스트가 이걸 보고 V 를 끊는다

  // ── 5 V 가 끊김 → 결투 상대 0 · 「상대가 자리를 떠 결투가 끝났습니다」
  const tLeave = Date.now();
  const left = await until(`__t.duel()?.with===0 && __t.duel()?.lastEnd==='LEFT'`, LEAVE_MS);
  await wait(500);   // 끝 뒤 더 오는 것이 없나
  say('STATE_LEFT ' + JSON.stringify({ ...(await state()), sys: await lastSys() }));
  say('LEAVE_MS ' + (Date.now() - tLeave));
  await shot('4-left.png');
  const sent = await js('__t.sent()');
  say('SENT_REQUEST ' + sent.filter(s => s[0] === MSG_REQUEST).length);
  say('SENT_ANSWER ' + sent.filter(s => s[0] === MSG_ANSWER).length);
  await dump();
  if (!left) throw new Error('V 가 끊긴 뒤 결투 끝(LEFT)이 화면에 안 옴');
  if (!await js('__t.conn()')) throw new Error('끝에 연결이 끊겨 있음');
  if (errors.length) throw new Error('화면 안 오류 ' + errors.slice(0, 3).join(' / '));
  await call('Browser.close');
}

main().then(() => { say('DONE'); process.exit(0); }, e => { say('[FAIL] ' + e.message); process.exit(1); });
