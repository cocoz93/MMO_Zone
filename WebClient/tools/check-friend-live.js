'use strict';
// 친구 목록 웹 검사 · 진짜 서버 판(12-16 친구 목록 설계 12절) — 화면 없는 크롬으로 live.html 을 열어 중계(relay.js)를 거쳐 진짜 존 서버에 개발용 입장하고,
//   진짜 키(O)로 친구 창을 열고 → 진짜 마우스로 이름 칸을 눌러 이름을 넣고 → 「추가」 → (상대가 끊기면) 알림 줄 → 진짜 마우스로 그 줄의 「삭제」.
//   판정(소켓으로 나간 요청 · 서버 지표 · DB · 화면)은 이걸 띄우는 봇 테스트 bot_web_friend 가 한다 — check-item-enhance-live.js 와 같은 짜임
//   쓰는 법: node WebClient/tools/check-friend-live.js --zone-port <존 서버 포트> --account <개발용 입장 캐릭터 번호> --name <더할 친구 이름> --flag <깃발 파일>
//     --flag = 「추가」가 화면에 「접속 중」으로 그려진 뒤 쓰는 파일 — 봇 테스트가 이걸 보고 상대(C++ 봇)를 끊는다. 그 뒤 화면이 나감 알림을 기다린다
//     서버는 안 띄운다(봇 테스트가 격리 폴더에 띄운 것에 붙는다). 띄우는 것 = 중계 · 웹 파일 서버(serve.js) · 크롬, 끝나면 셋 다 끈다
//   찍는 줄(표준 출력) — OPEN {…} · ROW_AFTER_ADD {…} · SYSTEM [..] · ROW_AFTER_LEAVE {…} · ROWS_END [..] · SENT_ADD n · SENT_REMOVE n · SENT [[종류,길이,이름]…]
//     · RECV [[바뀜,번호,접속]…] · 마지막 줄 DONE 또는 [FAIL] 까닭
//     SENT = 소켓으로 나간 C2S_FRIEND_ADD(1160) · C2S_FRIEND_REMOVE(1161) — 바이트를 숫자로 읽는다(화면 코드 · proto.js 에 안 기댄다 · 정본 = Shared/Protocol/Protocol.h)
//     RECV = 받은 S2C_FRIEND_UPDATE(1163) — 크롬 개발 도구의 소켓 받기 기록을 바이트로 읽는다
//   그림 = build-vs/friend-web-live/*.png(1 = 추가 뒤 친구 창 · 2 = 상대가 나간 뒤 · 3 = 삭제 뒤) · live.html 사본은 끝나면 지운다
const { spawn } = require('child_process');
const fs = require('fs');
const net = require('net');
const os = require('os');
const path = require('path');

const ROOT = path.resolve(__dirname, '..', '..'), WEB = path.join(ROOT, 'WebClient');
const OUT = path.join(ROOT, 'build-vs', 'friend-web-live');
const COPY = 'zz-check-friend-live.html';
const CHROME = 'C:/Program Files/Google/Chrome/Application/chrome.exe';
const W = 1280, H = 800;
const ENTER_MS = 30000;     // 입장 — 표 · 그림을 받고 서버가 내 캐릭터 · 입장 친구 목록을 보낼 때까지
const STEP_MS = 5000;       // 누른 뒤 화면이 바뀔 때까지(창 열기 · 추가 답 · 삭제 답)
const LEAVE_MS = 15000;     // 깃발을 쓴 뒤 봇 테스트가 상대를 끊고 그 나감 알림이 화면에 닿을 때까지
const MSG_ADD = 1160, MSG_REMOVE = 1161, MSG_UPDATE = 1163;   // 번호는 숫자로 — proto.js 가 틀려도 같이 틀리지 않게

const arg = (name) => { const i = process.argv.indexOf('--' + name); return i > 0 ? process.argv[i + 1] : undefined; };
const wait = ms => new Promise(r => setTimeout(r, ms));
const say = s => console.log(s);

// ── 화면 안에 끼우는 손잡이 — 읽기만 한다. 연결 · 입력은 화면 그대로
//   나간 친구 요청은 소켓에서 바이트로 센다 — 종류 · 길이 · 이름(@4 u16×6)
const HOOK = `
  const wsSend=WebSocket.prototype.send; const frSent=[];
  WebSocket.prototype.send=function(b){ const u=b instanceof ArrayBuffer ? new Uint8Array(b) : new Uint8Array(b.buffer, b.byteOffset, b.byteLength);
    const t=u.length>=4 ? (u[2]|u[3]<<8) : 0;
    if(t===${MSG_ADD} || t===${MSG_REMOVE}){ const d=new DataView(u.buffer, u.byteOffset, u.byteLength); let s='';
      for(let i=0;i<6 && 4+i*2+1<u.length;i++){ const c=d.getUint16(4+i*2,true); if(!c) break; s+=String.fromCharCode(c); }
      frSent.push([t, u.length, s]); }
    return wsSend.call(this,b); };
  window.__t={
    ready(){ return !!self && friends.got && !jobPicking(); },
    friends:()=>JSON.parse(document.documentElement.getAttribute('data-friends')||'null'),
    open:()=>!friendWinEl.hidden,
    rect(sel){ const el=document.querySelector(sel); if(!el) return null; const r=el.getBoundingClientRect(); return r.width>0 ? { x:r.left, y:r.top, w:r.width, h:r.height } : null; },
    removeRect(name){ const el=[...friendRowsEl.querySelectorAll('button[data-remove]')].find(b=>b.dataset.remove===name); if(!el) return null; const r=el.getBoundingClientRect(); return { x:r.left, y:r.top, w:r.width, h:r.height }; },
    focused:()=>document.activeElement===friendNameEl,
    chat:()=>chatLog.filter(l=>l.sys).map(l=>l.msg),
    sent:()=>frSent.slice(),
    conn:()=>!!ws && ws.readyState===1,
  };
})();`;

const freePort = () => new Promise((ok, no) => { const s = net.createServer(); s.on('error', no); s.listen(0, '127.0.0.1', () => { const p = s.address().port; s.close(() => ok(p)); }); });

async function main() {
  const zonePort = Number(arg('zone-port')), account = String(arg('account') || '').replace(/[^0-9]/g, '');
  const friendName = String(arg('name') || ''), flag = arg('flag');
  if (!zonePort || !account || !friendName || !flag) throw new Error('--zone-port <포트> --account <캐릭터 번호> --name <친구 이름> --flag <깃발 파일> 이 필요하다');
  let live = fs.readFileSync(path.join(WEB, 'live.html'), 'utf8');
  const end = live.lastIndexOf('})();');
  if (end < 0) throw new Error('live.html 끝의 })(); 를 못 찾음');
  live = live.slice(0, end) + HOOK + live.slice(end + 5);
  fs.mkdirSync(OUT, { recursive: true });
  if (fs.existsSync(flag)) fs.unlinkSync(flag);

  const prof = fs.mkdtempSync(path.join(os.tmpdir(), 'friend-live-'));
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
    await run(prof, `http://127.0.0.1:${httpPort}/${COPY}?ws=ws://127.0.0.1:${wsPort}&account=${account}&ui=1`, friendName, flag);
  } finally {
    for (const p of [relay, serve]) if (p) p.kill();
    if (chrome) { await Promise.race([new Promise(r => { if (chrome.exitCode !== null) r(); else chrome.once('exit', r); }), wait(3000)]); if (chrome.exitCode === null) chrome.kill(); }
    if (fs.existsSync(path.join(WEB, COPY))) fs.unlinkSync(path.join(WEB, COPY));
    await wait(500);
    try { fs.rmSync(prof, { recursive: true, force: true, maxRetries: 5, retryDelay: 300 }); } catch (e) { say('임시 프로필을 못 지움(결과와 무관): ' + prof); }
  }
}

async function run(prof, url, friendName, flag) {
  let page;
  for (let i = 0; i < 75 && !page; i++) {
    await wait(200);
    try { const p = fs.readFileSync(path.join(prof, 'DevToolsActivePort'), 'utf8').split('\n')[0]; page = (await (await fetch(`http://127.0.0.1:${p}/json`)).json()).find(x => x.type === 'page'); } catch { /* 아직 */ }
  }
  if (!page) throw new Error('크롬에 못 붙었다');
  const w = new WebSocket(page.webSocketDebuggerUrl); await new Promise(r => { w.onopen = r; });
  let id = 0; const pend = new Map(), errors = [], updates = [];
  w.onmessage = e => { const m = JSON.parse(e.data);
    if (m.method === 'Runtime.exceptionThrown') errors.push(m.params.exceptionDetails.exception?.description || m.params.exceptionDetails.text);
    // 받은 소켓 프레임 — 중계는 서버 패킷을 그대로 이어 붙여 보낸다(한 프레임에 여럿일 수 있다). 1163 만 바이트로 뽑는다
    if (m.method === 'Network.webSocketFrameReceived' && m.params.response.opcode === 2) {
      const b = Buffer.from(m.params.response.payloadData, 'base64');
      for (let o = 0; o + 4 <= b.length;) { const size = b.readUInt16LE(o), type = b.readUInt16LE(o + 2); if (size < 4) break;
        if (type === MSG_UPDATE && o + 26 <= b.length) updates.push([b.readUInt8(o + 4), b.readBigInt64LE(o + 5).toString(), b.readUInt8(o + 25), size]);
        o += size; }
    }
    if (pend.has(m.id)) { pend.get(m.id)(m); pend.delete(m.id); } };
  const call = (method, params = {}) => new Promise(r => { pend.set(++id, r); w.send(JSON.stringify({ id, method, params })); });
  const js = async expression => { const r = await call('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true });
    if (r.error || r.result.exceptionDetails) throw new Error('화면 안 오류: ' + JSON.stringify(r.error || r.result.exceptionDetails.exception?.description)); return r.result.result.value; };
  await call('Runtime.enable'); await call('Page.enable'); await call('Network.enable');
  await call('Emulation.setDeviceMetricsOverride', { width: W, height: H, deviceScaleFactor: 1, mobile: false });
  await call('Page.navigate', { url });

  // ── 입장 — 화면이 스스로 중계에 붙어 입장 요청을 보내고, 서버가 내 캐릭터 · 입장 친구 목록을 보낸다
  let ready = false;
  const t0 = Date.now();
  while (!ready && Date.now() - t0 < ENTER_MS) { await wait(200); try { ready = await js('!!window.__t && window.__t.ready()'); } catch { /* 아직 */ } }
  if (!ready) throw new Error('입장 못 함(내 캐릭터 · 입장 친구 목록 중 안 옴 · 직업 고르기 창) ' + errors.slice(0, 3).join(' / '));
  await wait(500);
  const clickAt = async (x, y) => {
    await call('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y });
    await call('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', clickCount: 1 });
    await call('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 });
    await wait(80);
  };
  const clickRect = r => clickAt(r.x + r.w / 2, r.y + r.h / 2);
  const until = async (expr, ms) => { const t = Date.now(); while (Date.now() - t < ms) { if (await js(expr)) return true; await wait(100); } return false; };
  const shot = async (name) => { const r = await js("__t.rect('#friendWin')"); if (!r) { say('SHOT ' + name + ' 창 없음'); return; }
    const s = await call('Page.captureScreenshot', { format: 'png', clip: { x: r.x - 4, y: r.y - 4, width: r.w + 8, height: r.h + 8, scale: 2 } });
    if (s.result && s.result.data) fs.writeFileSync(path.join(OUT, name), Buffer.from(s.result.data, 'base64')); else say('SHOT ' + name + ' 못 찍음 ' + JSON.stringify(s.error || s).slice(0, 200)); };
  const rowOf = async (name) => { const f = await js('__t.friends()'); return f ? (f.rows.find(r => r.name === name) || null) : null; };
  const quoted = JSON.stringify(friendName);

  // ── 1 진짜 키 O → 친구 창
  await call('Input.dispatchKeyEvent', { type: 'keyDown', key: 'o', code: 'KeyO', windowsVirtualKeyCode: 79, text: 'o' });
  await call('Input.dispatchKeyEvent', { type: 'keyUp', key: 'o', code: 'KeyO', windowsVirtualKeyCode: 79 });
  if (!await until('__t.open()', STEP_MS)) throw new Error('O 를 눌러도 친구 창이 안 열림');
  say('OPEN ' + JSON.stringify(await js('__t.friends()')));

  // ── 2 진짜 마우스로 이름 칸 → 이름 넣기 → 「추가」 → 줄 「접속 중」(상대가 이미 나를 추가해 둠)
  const input = await js("__t.rect('#friendName')");
  if (!input) throw new Error('이름 칸이 안 보임');
  await clickRect(input);
  if (!await until('__t.focused()', STEP_MS)) throw new Error('이름 칸을 눌러도 초점이 안 감');
  await call('Input.insertText', { text: friendName });
  await clickRect(await js("__t.rect('#friendAddBtn')"));
  if (!await until(`(__t.friends()?.rows||[]).some(r=>r.name===${quoted} && r.online)`, STEP_MS)) {
    say('ROW_AFTER_ADD ' + JSON.stringify(await rowOf(friendName)));
    throw new Error('「추가」를 눌러도 「' + friendName + ' · 접속 중」 줄이 안 생김 — 채팅 ' + JSON.stringify(await js('__t.chat()')));
  }
  say('ROW_AFTER_ADD ' + JSON.stringify(await rowOf(friendName)));
  await shot('1-after-add.png');
  fs.writeFileSync(flag, 'added\n');   // 봇 테스트가 이걸 보고 상대를 끊는다

  // ── 3 상대가 끊김 → 알림 줄 · 줄 「접속 안 함」
  const leaveText = friendName + ' 님이 접속을 끊었습니다';
  const tLeave = Date.now();
  const left = await until(`__t.chat().includes(${JSON.stringify(leaveText)}) && (__t.friends()?.rows||[]).some(r=>r.name===${quoted} && !r.online)`, LEAVE_MS);
  say('SYSTEM ' + JSON.stringify(await js('__t.chat()')));
  say('ROW_AFTER_LEAVE ' + JSON.stringify(await rowOf(friendName)));
  say('LEAVE_MS ' + (Date.now() - tLeave));
  await shot('2-after-leave.png');
  if (!left) { say('RECV ' + JSON.stringify(updates)); say('SENT ' + JSON.stringify(await js('__t.sent()'))); throw new Error('상대가 끊긴 뒤 「' + leaveText + '」 줄 · 「접속 안 함」이 안 옴'); }

  // ── 4 진짜 마우스로 그 줄의 「삭제」 → 줄 없어짐
  const rm = await js(`__t.removeRect(${quoted})`);
  if (!rm) throw new Error('「' + friendName + '」 줄의 「삭제」 단추가 안 보임');
  await clickRect(rm);
  const gone = await until(`!(__t.friends()?.rows||[]).some(r=>r.name===${quoted})`, STEP_MS);
  await wait(500);   // 답 뒤 더 오는 것이 없나
  say('ROWS_END ' + JSON.stringify((await js('__t.friends()'))?.rows || null));
  await shot('3-after-remove.png');
  const sent = await js('__t.sent()');
  say('SENT_ADD ' + sent.filter(s => s[0] === MSG_ADD).length);
  say('SENT_REMOVE ' + sent.filter(s => s[0] === MSG_REMOVE).length);
  say('SENT ' + JSON.stringify(sent));
  say('RECV ' + JSON.stringify(updates));
  if (!gone) throw new Error('「삭제」를 눌러도 줄이 안 없어짐');
  if (!await js('__t.conn()')) throw new Error('끝에 연결이 끊겨 있음');
  if (errors.length) throw new Error('화면 안 오류 ' + errors.slice(0, 3).join(' / '));
  await call('Browser.close');
}

main().then(() => { say('DONE'); process.exit(0); }, e => { say('[FAIL] ' + e.message); process.exit(1); });
