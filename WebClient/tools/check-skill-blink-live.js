'use strict';
// 배후 이동(스킬 9 · 효과 move) 웹 검사 · 진짜 서버 판(12-16) — 화면 없는 크롬으로 live.html 을 열어 중계(relay.js)를 거쳐 진짜 존 서버에 개발용 입장하고,
//   복도 A 멧돼지가 멈추면 진짜 Tab 으로 대상을 고르고 진짜 키 6(막대 6번 칸 = 스킬 9)을 누른다. 옮겨진 뒤 그 멧돼지를 진짜 마우스로 두 번 클릭한다(이동기는 안 나가야 한다).
//   판정(소켓으로 나간 요청 수 · 내려선 자리 · 서버 지표 · DB)은 이걸 띄우는 봇 테스트 bot_web_skill_blink 가 한다 — check-bag-sort-live.js 와 같은 짜임
//   쓰는 법: node WebClient/tools/check-skill-blink-live.js --zone-port <존 서버 포트> --account <개발용 입장 캐릭터 번호>
//     서버는 안 띄운다(봇 테스트가 격리 폴더에 띄운 것에 붙는다). 띄우는 것 = 중계 · 웹 파일 서버(serve.js) · 크롬, 끝나면 셋 다 끈다
//   찍는 줄(표준 출력) — MON x y · BEFORE x y · AFTER x y · SENT n · BLINK played · FAIL [사유 번호…] · SENT_DBL n · 마지막 줄 DONE 또는 [FAIL] 까닭
//     SENT · SENT_DBL = 소켓으로 나간 C2S_USE_SKILL(1042) 중 스킬 9 · 대상 = 그 멧돼지인 것 / 두 번 클릭 뒤 나간 1042 전부
//     FAIL = 받은 S2C_SKILL_FAIL(1044)의 사유 — 크롬 개발 도구의 소켓 받기 기록을 바이트로 읽는다(화면 코드 · proto.js 에 안 기댄다)
//   그림 = build-vs/skill-blink-web-live/*.png(1 = 옮겨진 직후 기본 모양 · 2 = 두 번 클릭 뒤) · live.html 사본은 끝나면 지운다
const { spawn } = require('child_process');
const fs = require('fs');
const net = require('net');
const os = require('os');
const path = require('path');

const ROOT = path.resolve(__dirname, '..', '..'), WEB = path.join(ROOT, 'WebClient');
const OUT = path.join(ROOT, 'build-vs', 'skill-blink-web-live');
const COPY = 'zz-check-skill-blink-live.html';
const CHROME = 'C:/Program Files/Google/Chrome/Application/chrome.exe';
const W = 1280, H = 800;
const ENTER_MS = 30000;     // 입장 — 표 · 그림을 받고 서버가 내 캐릭터 · 몬스터를 보낼 때까지
const MON_WAIT_MS = 90000;  // 복도 A 멧돼지가 쓸 자리에 멈추기까지 — bot_skill_blink 파일럿: 1분에 몇 번(SkillBlinkTest.cpp 머리 주석). 넘으면 실패
const MOVE_MS = 3000;       // 키 6 을 누른 뒤 내 자리가 바뀔 때까지(설계 12절)
const DBL_MS = 1000;        // 두 번 클릭 뒤 지켜보는 시간(설계 12절)
const SKILL = 9, MSG_USE_SKILL = 1042, MSG_SKILL_FAIL = 1044;   // 번호는 숫자로 — proto.js 가 틀려도 같이 틀리지 않게(정본 = Shared/Protocol/Protocol.h)
const BOAR = 101;
// 복도 A(격리 사본 BlockTable 의 bottest_a — 설계 7-2) 안쪽 칸 · 쓸 자리 — 멈춤 · x 29.6~ · 사거리(6) − 한 틱 몫 0.3 안 · 멈춘 지 0.7초 안(곧 다시 걸을 수 있는 오래 선 멈춤은 뺀다)
const CORRIDOR = { x0: 28, x1: 38, y0: 86, y1: 87 };
const X_MIN = 29.6, REACH = 6 - 0.3, STOP_AGE_MAX_MS = 700;

const arg = (name) => { const i = process.argv.indexOf('--' + name); return i > 0 ? process.argv[i + 1] : undefined; };
const wait = ms => new Promise(r => setTimeout(r, ms));
const say = s => console.log(s);
const f3 = v => Number(v).toFixed(3);   // 와이어 눈금 1/512 보다 촘촘히 — 봇이 DB 와 0.01 안으로 견준다

// ── 화면 안에 끼우는 손잡이 — 읽기만 한다. 연결 · 입력은 화면 그대로
//   나간 스킬 요청은 소켓에서 센다(check-bag-sort-live.js 와 같은 방식) — 1042 · 스킬 번호(8바이트 자리) · 대상(4바이트 자리)을 적는다
const HOOK = `
  const wsSend=WebSocket.prototype.send; const skillSent=[];
  WebSocket.prototype.send=function(b){ const u=b instanceof ArrayBuffer ? new Uint8Array(b) : new Uint8Array(b.buffer, b.byteOffset, b.byteLength);
    if(u.length>=10 && (u[2]|u[3]<<8)===${MSG_USE_SKILL}){ const d=new DataView(u.buffer, u.byteOffset, u.byteLength); skillSent.push([d.getUint16(8,true), d.getInt32(4,true)]); }
    return wsSend.call(this,b); };
  window.__t={
    ready:()=>!!self && SKILLS.size>0 && myJob===1 && skillLoadout().slots[5]===${SKILL},
    layout(){ const c=cv.getBoundingClientRect(); return { scale:UI_SCALE, left:c.left, top:c.top }; },
    me:()=>self ? { x:self.x, y:self.y, rx:self.rx, ry:self.ry, dir:self.dir } : null,
    mons:()=>[...others].filter(([id,o])=>monMeta(o) && !o.dead).map(([id,o])=>({ id, defId:o.defId, x:o.x, y:o.y, st:o.moveState })),
    box(id){ const o=others.get(id); if(!o) return null; const b=monsterBox(o); return { x:b.x+b.w/2, y:b.y+b.h/2 }; },
    target:()=>targetId,
    sent:()=>skillSent.slice(),
    blink:()=>JSON.parse(document.documentElement.getAttribute('data-blink')||'null'),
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

  const prof = fs.mkdtempSync(path.join(os.tmpdir(), 'skill-blink-live-'));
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
    // --no-sandbox — check-bag-sort-live.js 와 같은 까닭(AI 단계는 Codex 샌드박스 안에서 돈다). 여는 것은 우리 로컬 페이지뿐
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
  // ── 크롬에 붙기 — 포트는 크롬이 골라 파일에 적는다(check-bag-sort-live.js 와 같은 방식)
  let page;
  for (let i = 0; i < 75 && !page; i++) {
    await wait(200);
    try { const p = fs.readFileSync(path.join(prof, 'DevToolsActivePort'), 'utf8').split('\n')[0]; page = (await (await fetch(`http://127.0.0.1:${p}/json`)).json()).find(x => x.type === 'page'); } catch { /* 아직 */ }
  }
  if (!page) throw new Error('크롬에 못 붙었다');
  const w = new WebSocket(page.webSocketDebuggerUrl); await new Promise(r => { w.onopen = r; });
  let id = 0; const pend = new Map(), errors = [];
  // 받은 소켓 바이트 — 중계는 TCP 덩어리를 그대로 넘기므로(relay.js) 이어 붙여 패킷 머리(크기 u16 · 종류 u16)로 끊는다. SKILL_FAIL(1044) = 머리 + 스킬 u16 + 사유 u8
  let rx = Buffer.alloc(0); const fails = [];
  const onFrame = (resp) => {
    if (resp.opcode !== 2) return;
    rx = Buffer.concat([rx, Buffer.from(resp.payloadData, 'base64')]);
    while (rx.length >= 4) {
      const size = rx.readUInt16LE(0);
      if (size < 4) { errors.push('받은 바이트의 패킷 크기가 ' + size); rx = Buffer.alloc(0); return; }
      if (rx.length < size) return;
      if (rx.readUInt16LE(2) === MSG_SKILL_FAIL && size >= 7) fails.push([rx.readUInt16LE(4), rx.readUInt8(6)]);
      rx = rx.subarray(size);
    }
  };
  w.onmessage = e => { const m = JSON.parse(e.data);
    if (m.method === 'Runtime.exceptionThrown') errors.push(m.params.exceptionDetails.exception?.description || m.params.exceptionDetails.text);
    if (m.method === 'Network.webSocketFrameReceived') onFrame(m.params.response);
    if (pend.has(m.id)) { pend.get(m.id)(m); pend.delete(m.id); } };
  const call = (method, params = {}) => new Promise(r => { pend.set(++id, r); w.send(JSON.stringify({ id, method, params })); });
  const js = async expression => { const r = await call('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true });
    if (r.error || r.result.exceptionDetails) throw new Error('화면 안 오류: ' + JSON.stringify(r.error || r.result.exceptionDetails.exception?.description)); return r.result.result.value; };
  await call('Runtime.enable'); await call('Page.enable'); await call('Network.enable');
  await call('Emulation.setDeviceMetricsOverride', { width: W, height: H, deviceScaleFactor: 1, mobile: false });
  await call('Page.navigate', { url });

  // ── 입장 — 화면이 스스로 중계에 붙어 입장 요청을 보내고, 서버가 내 캐릭터 · 직업 · 몬스터를 보낸다. 막대 6번 칸이 스킬 9 여야 한다(직업 1 · 저장된 막대 없음)
  let ready = false;
  const t0 = Date.now();
  while (!ready && Date.now() - t0 < ENTER_MS) { await wait(200); try { ready = await js('!!window.__t && window.__t.ready()'); } catch { /* 아직 */ } }
  if (!ready) throw new Error('입장 못 함(내 캐릭터 · 직업 1 · 막대 6번 칸 스킬 9 중 빠진 것) ' + errors.slice(0, 3).join(' / '));
  await wait(500);   // 입장 직후 몰려오는 패킷이 다 들어오게
  const point = async (x, y) => { const L = await js('__t.layout()'); return { x: L.left + x * L.scale, y: L.top + y * L.scale }; };
  const key = async (code, k, vk) => { for (const type of ['keyDown', 'keyUp']) await call('Input.dispatchKeyEvent', { type, code, key: k, windowsVirtualKeyCode: vk }); };
  const shot = async name => { const s = await call('Page.captureScreenshot', { format: 'png' }); fs.writeFileSync(path.join(OUT, name), Buffer.from(s.result.data, 'base64')); };
  const inCorridor = m => m.defId === BOAR && m.x >= CORRIDOR.x0 && m.x < CORRIDOR.x1 && m.y >= CORRIDOR.y0 && m.y < CORRIDOR.y1;

  // ── 복도 A 멧돼지 찾기 — 화면이 받은 몬스터 중
  let mon = null;
  for (let i = 0; i < 50 && !mon; i++) { mon = (await js('__t.mons()')).find(inCorridor) || null; if (!mon) await wait(100); }
  if (!mon) throw new Error('복도 A 멧돼지가 화면에 안 보임');
  const monId = mon.id;

  // ── 진짜 Tab 으로 그 번호를 고른다(가까운 순 — 최대 10번). 안 잡히면 진짜 마우스로 한 번 클릭
  for (let i = 0; i < 10 && (await js('__t.target()')) !== monId; i++) { await key('Tab', 'Tab', 9); await wait(80); }
  if ((await js('__t.target()')) !== monId) {
    const b = await js(`__t.box(${monId})`); if (!b) throw new Error('멧돼지 상자를 못 셈');
    const p = await point(b.x, b.y);
    await call('Input.dispatchMouseEvent', { type: 'mouseMoved', ...p });
    await call('Input.dispatchMouseEvent', { type: 'mousePressed', ...p, button: 'left', clickCount: 1 });
    await call('Input.dispatchMouseEvent', { type: 'mouseReleased', ...p, button: 'left', clickCount: 1 });
    await wait(100);
  }
  if ((await js('__t.target()')) !== monId) throw new Error('Tab 10번 · 클릭으로도 멧돼지 #' + monId + ' 를 못 고름 (고른 대상 #' + (await js('__t.target()')) + ')');

  // ── 멧돼지가 쓸 자리에 멈추면 곧바로 키 6 — 멈춘 지 오래면(곧 다시 걷는다) 뺀다. 서버가 처리하는 틱까지 많아야 한 틱 걷는다(봇 판정의 0.3 오차)
  const before = await js('__t.me()');
  let stopSince = 0, lastSt = -1, M = null;
  const t1 = Date.now();
  while (!M && Date.now() - t1 < MON_WAIT_MS) {
    const m = (await js('__t.mons()')).find(x => x.id === monId);
    if (!m) throw new Error('멧돼지 #' + monId + ' 가 사라짐');
    if (m.st !== lastSt) { lastSt = m.st; stopSince = Date.now(); }
    const me = await js('__t.me()');
    const dx = m.x - me.x, dy = m.y - me.y;
    if (m.st === 0 && Date.now() - stopSince <= STOP_AGE_MAX_MS && m.x >= X_MIN && Math.hypot(dx, dy) <= REACH && Math.abs(dx) - Math.abs(dy) >= 0.5) M = m;
    else await wait(30);
  }
  if (!M) throw new Error((MON_WAIT_MS / 1000) + '초 동안 멧돼지가 쓸 자리(멈춤 · x ' + X_MIN + '~ · 사거리 안)에 안 멈춤');
  const sent0 = (await js('__t.sent()')).length;
  await key('Digit6', '6', 54);
  say('MON ' + f3(M.x) + ' ' + f3(M.y));
  say('BEFORE ' + f3(before.x) + ' ' + f3(before.y));

  // ── 내 자리가 바뀔 때까지(서버 SYNC_POSITION) — 바뀌자마자 한 장(기본 모양이 0.3초 동안만 보인다)
  let after = null;
  const t2 = Date.now();
  while (!after && Date.now() - t2 < MOVE_MS) {
    const me = await js('__t.me()');
    if (Math.hypot(me.x - before.x, me.y - before.y) > 0.5) after = me; else await wait(20);
  }
  if (after) await shot('1-blink.png');
  await wait(400);   // 틱 끝 묶음(시전 방송 · 마력)까지 다 받게
  const sent = (await js('__t.sent()')).slice(sent0);
  const blink = await js('__t.blink()');
  say('AFTER ' + (after ? f3(after.x) + ' ' + f3(after.y) : '-'));
  say('SENT ' + sent.filter(([s, t]) => s === SKILL && t === monId).length);
  say('BLINK ' + (blink ? blink.played : -1));
  say('FAIL ' + JSON.stringify(fails.map(([s, r]) => r)));
  if (!after) throw new Error('키 6 뒤 ' + (MOVE_MS / 1000) + '초 동안 내 자리가 안 바뀜 · 나간 스킬 요청 ' + JSON.stringify(sent) + ' · 받은 거절 ' + JSON.stringify(fails));

  // ── 그 멧돼지를 진짜 마우스로 두 번 클릭 — 두 번 클릭은 「때리기」 뜻이라 이동기를 고르지 않는다(live.html dblClickSkill). 직업 1 은 다른 대상 지정 기술이 없어 아무것도 안 나가야 한다
  const sentDbl0 = (await js('__t.sent()')).length;
  const b = await js(`__t.box(${monId})`); if (!b) throw new Error('두 번 클릭할 멧돼지 상자를 못 셈');
  const p = await point(b.x, b.y);
  await call('Input.dispatchMouseEvent', { type: 'mouseMoved', ...p });
  for (const n of [1, 2]) {
    await call('Input.dispatchMouseEvent', { type: 'mousePressed', ...p, button: 'left', clickCount: n });
    await call('Input.dispatchMouseEvent', { type: 'mouseReleased', ...p, button: 'left', clickCount: n });
  }
  await wait(DBL_MS);
  say('SENT_DBL ' + ((await js('__t.sent()')).length - sentDbl0));
  await shot('2-after-dblclick.png');
  if (!(await js('__t.conn()'))) throw new Error('끝에 연결이 끊겨 있음');
  if (errors.length) throw new Error('화면 안 오류 ' + errors.slice(0, 3).join(' / '));
  await call('Browser.close');
}

main().then(() => { say('DONE'); process.exit(0); }, e => { say('[FAIL] ' + e.message); process.exit(1); });
