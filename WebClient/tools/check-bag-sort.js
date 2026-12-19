'use strict';
// 가방 정리 웹 검사 — 화면 없는 크롬으로 live.html 을 열고, 진짜 마우스 입력으로 단추 · 칸을 눌러 나가는 바이트를 숫자와 맞춘다
//   쓰는 법(리포 뿌리에서): node WebClient/tools/check-bag-sort.js        (공정 기록은 node Tools/Pipeline/record-check.js web -- 이 명령)
//     --swap "있는 글" "바꿀 글"   검사할 사본에만 결함을 심는다(live.html → proto.js 순으로 찾는다) — 이 검사가 그걸 잡는지 볼 때
//   서버는 안 띄운다. 나가는 쪽 = 가짜 연결이 받은 바이트 · 들어오는 쪽 = 여기서 숫자로 만든 바이트를 proto.js 로 풀어 넣는다
//   번호 · 크기 · 칸 자리는 전부 숫자로 적었다 — P.MSG 로 쓰면 proto.js 가 틀려도 같이 틀려 안 걸린다(정본 = Shared/Protocol/Protocol.h)
//   그림 = build-vs/bag-sort-web/*.png(제목 줄은 네 배 확대) · 사본은 끝나면 지운다
const { spawn } = require('child_process');
const fs = require('fs');
const net = require('net');
const os = require('os');
const path = require('path');

const ROOT = path.resolve(__dirname, '..', '..'), WEB = path.join(ROOT, 'WebClient');
const OUT = path.join(ROOT, 'build-vs', 'bag-sort-web');
const COPY = 'zz-check-bag-sort.html', COPY_PROTO = 'zz-check-bag-sort-proto.js';
const CHROME = 'C:/Program Files/Google/Chrome/Application/chrome.exe';
const W = 1280, H = 800;
const CHANGED_TEXT = '그 칸의 아이템이 바뀌었습니다 — 다시 고르세요';

let bad = 0, count = 0;
const check = (ok, text, got) => { count++; if (!ok) bad++; console.log((ok ? '[ok]   ' : '[FAIL] ') + text + (ok || got === undefined ? '' : '  ← ' + JSON.stringify(got))); };
const wait = ms => new Promise(r => setTimeout(r, ms));

// ── 바이트 만들기 — 머리(크기 u16 · 번호 u16) + 몸. 전부 리틀 엔디언
const u8 = v => Buffer.from([v]);
const u16 = v => { const b = Buffer.alloc(2); b.writeUInt16LE(v); return b; };
const i32 = v => { const b = Buffer.alloc(4); b.writeInt32LE(v); return b; };
const packet = (type, ...body) => { const b = Buffer.concat(body); return Buffer.concat([u16(b.length + 4), u16(type), b]); };
const slotPacket = (slot, itemId, n, enhance = 0) => packet(1031, u16(slot), i32(itemId), i32(n), u8(enhance));   // 15B — 끝 u8 = 강화 단계(12-16)
const slotList = (type, rows) => packet(type, u16(rows.length), ...rows.map(r => Buffer.concat([u16(r[0]), i32(r[1]), i32(r[2]), u8(r[3] || 0)])));   // 줄 11B — 끝 u8 = 강화 단계(12-16)
const bagList = rows => slotList(1030, rows);

// ── 화면 안에 끼우는 손잡이 — 닫힌 함수 안의 값(bag · ws …)은 밖에서 안 보인다
const HOOK = `
  connect=()=>{};                       // 진짜 연결은 안 한다
  const sent=[]; let drawn=null;
  const fillText=ctx.fillText; ctx.fillText=function(t,x,y,...r){ if(drawn) drawn.push({t:String(t),x,y}); return fillText.call(this,t,x,y,...r); };
  const re=new P.Reassembler(onPacket);
  const nextFrame=()=>new Promise(r=>requestAnimationFrame(r));
  window.__t={
    ready:()=>ITEMS.size>0 && NPCS.size>0 && SHOPS.size>0 && QUESTS.size>0 && !!ITEM_SHEET && stat!==undefined,
    start(){ ws={ readyState:1, send:b=>sent.push([...new Uint8Array(b.buffer||b)]), close(){} };
      self={...COMBAT_INIT(), id:9001, disp:65, dir:0, hp:100, maxHp:100, mp:50, maxMp:50, speed:7, x:62, y:39, rx:62, ry:39};
      for(const [id,defId] of [[9101,1],[9102,2]]){ const n=NPCS.get(defId); others.set(id,{...COMBAT_INIT(), id, disp:P.DISPLAY_NPC, defId, dir:0, x:n.x, y:n.y, rx:n.x, ry:n.y, chat:null, chatT:0}); } },
    feed(list){ for(const b of list) re.push(new Uint8Array(b)); },
    take(){ return sent.splice(0).filter(b=>(b[2]|b[3]<<8)!==P.MSG.C2S_HEARTBEAT); },
    openShop:id=>openShop(id),
    layout(){ const c=cv.getBoundingClientRect(), L=bagLayout();
      return { scale:UI_SCALE, left:c.left, top:c.top, bag:{...L, fold:foldBtnRect(L.px,L.py,L.pw)}, shop:shopLayout(), mail:mailLayout() }; },
    state:()=>({ slots:[...bag.slots].map(([s,e])=>[s,e.id,e.c]).sort((a,b)=>a[0]-b[0]), sorts:JSON.parse(document.documentElement.getAttribute('data-bag')).sorts,
      open:bag.open, fold:bag.fold, tab:bag.tab, attach:mail.attach.map(a=>[a.slot,a.itemId,a.count]), mailMode:mail.mode, shopMode:shop.mode, trade:!!trade.win,
      note:quest.noteMsg, sys:document.documentElement.getAttribute('data-sys') }),
    clearText(){ quest.noteMsg=''; document.documentElement.setAttribute('data-sys',''); },
    async frame(){ await nextFrame(); drawn=[]; await nextFrame(); await nextFrame(); const d=drawn; drawn=null; return d; },   // 한 장 이상 그린 글자들
    title(){ const L=bagLayout(), fold=foldBtnRect(L.px,L.py,L.pw); ctx.save();
      ctx.font=uiFont(13,600); const name=ctx.measureText('가방').width; ctx.font=uiFont(11); const hint=ctx.measureText('I 키로 닫기').width; ctx.font=uiFont(11,600); const word=ctx.measureText('정리').width; ctx.restore();
      return { nameEnd:L.px+12+name, hintStart:fold.x-8-hint, word, sort:L.sort }; },
  };
})();`;

const freePort = () => new Promise((ok, no) => { const s = net.createServer(); s.on('error', no); s.listen(0, '127.0.0.1', () => { const p = s.address().port; s.close(() => ok(p)); }); });

async function main() {
  let live = fs.readFileSync(path.join(WEB, 'live.html'), 'utf8'), proto = fs.readFileSync(path.join(WEB, 'proto.js'), 'utf8');
  const sw = process.argv.indexOf('--swap');
  if (sw > 0) {
    const [from, to] = [process.argv[sw + 1], process.argv[sw + 2]];
    if (live.split(from).length === 2) live = live.replace(from, () => to);
    else if (proto.split(from).length === 2) proto = proto.replace(from, () => to);
    else throw new Error('--swap 의 「있는 글」이 live.html · proto.js 에 딱 한 번 있어야 한다: ' + from);
    console.log('결함을 심은 사본으로 검사: ' + from + '  →  ' + to);
  }
  const end = live.lastIndexOf('})();');
  live = live.slice(0, end) + HOOK + live.slice(end + 5);
  if (!live.includes('<script src="proto.js">')) throw new Error('live.html 에 proto.js 를 부르는 줄이 없다');
  live = live.replace('<script src="proto.js">', `<script src="${COPY_PROTO}">`);
  fs.mkdirSync(OUT, { recursive: true });

  const prof = fs.mkdtempSync(path.join(os.tmpdir(), 'bag-sort-'));
  let serve, chrome;
  try {
    fs.writeFileSync(path.join(WEB, COPY), live);
    fs.writeFileSync(path.join(WEB, COPY_PROTO), proto);
    const port = await freePort();
    serve = spawn(process.execPath, [path.join(WEB, 'serve.js'), '--port', String(port)], { stdio: 'ignore' });
    // --no-sandbox — AI 단계는 Codex 샌드박스 안에서 돈다(Tools/Pipeline/guard.js). 그 안에서는 크롬 자체 샌드박스가 못 떠 몇 초 만에 죽는다(12-15 실측 · 끝 코드 0x80000003). 여는 것은 우리 로컬 페이지뿐
    chrome = spawn(CHROME, ['--headless=new', '--disable-gpu', '--no-first-run', '--no-sandbox', `--window-size=${W},${H}`, '--user-data-dir=' + prof, '--remote-debugging-port=0', 'about:blank'], { stdio: 'ignore' });
    await run(prof, `http://127.0.0.1:${port}/${COPY}?account=2147489999&ui=1`);
  } finally {
    if (serve) serve.kill();
    if (chrome) { await Promise.race([new Promise(r => { if (chrome.exitCode !== null) r(); else chrome.once('exit', r); }), wait(3000)]); if (chrome.exitCode === null) chrome.kill(); }
    for (const f of [COPY, COPY_PROTO]) if (fs.existsSync(path.join(WEB, f))) fs.unlinkSync(path.join(WEB, f));
    await wait(500);
    try { fs.rmSync(prof, { recursive: true, force: true, maxRetries: 5, retryDelay: 300 }); } catch (e) { console.log('임시 프로필을 못 지움(결과와 무관): ' + prof); }
  }
}

async function run(prof, url) {
  // ── 크롬에 붙기 — 포트는 크롬이 골라 파일에 적는다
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
    if (r.error || r.result.exceptionDetails) throw new Error('화면 안 오류: ' + JSON.stringify(r.error || r.result.exceptionDetails.exception?.description) + ' — ' + expression.slice(0, 80)); return r.result.result.value; };
  await call('Runtime.enable'); await call('Page.enable');
  await call('Emulation.setDeviceMetricsOverride', { width: W, height: H, deviceScaleFactor: 1, mobile: false });
  await call('Page.navigate', { url });
  let ready = false;
  for (let i = 0; i < 150 && !ready; i++) { await wait(200); try { ready = await js('!!window.__t && window.__t.ready()'); } catch { /* 아직 */ } }
  if (!ready) throw new Error('live.html 이 준비되지 않았다(표 · 그림) ' + errors.slice(0, 3).join(' / '));
  await wait(1000);
  await js('__t.start()');

  // ── 입력 · 읽기 짧은 이름
  const state = () => js('__t.state()'), layout = () => js('__t.layout()'), frame = () => js('__t.frame()');
  const feed = (...list) => js(`__t.feed(${JSON.stringify(list.map(b => [...b]))})`);
  const sent = async () => (await js('__t.take()')).map(b => Buffer.from(b));
  const point = async (x, y) => { const L = await layout(); return { x: L.left + x * L.scale, y: L.top + y * L.scale }; };
  const mouse = async (x, y, o = {}) => {
    const p = await point(x, y), base = { ...p, button: o.button || 'left', modifiers: o.shift ? 8 : 0 };
    await call('Input.dispatchMouseEvent', { type: 'mouseMoved', ...p, modifiers: base.modifiers });
    for (let n = 1; n <= (o.times || 1); n++) { await call('Input.dispatchMouseEvent', { type: 'mousePressed', ...base, clickCount: n }); await call('Input.dispatchMouseEvent', { type: 'mouseReleased', ...base, clickCount: n }); }
    await wait(60);
  };
  const away = async () => { await call('Input.dispatchMouseEvent', { type: 'mouseMoved', x: 300, y: 300 }); await wait(60); };   // 올린 표시가 그림에 안 남게 — 누르면 그 자리로 걷는다
  const mid = r => [r.x + r.w / 2, r.y + r.h / 2];
  const clickRect = (r, o) => mouse(...mid(r), o);
  const key = async (code, k) => { for (const type of ['keyDown', 'keyUp']) await call('Input.dispatchKeyEvent', { type, code, key: k, windowsVirtualKeyCode: k.toUpperCase().charCodeAt(0) }); await wait(60); };
  const cell = async slot => { const c = (await layout()).bag.cells.find(x => x.slot === slot); if (!c) throw new Error('지금 탭에 없는 칸 ' + slot); return { x: c.x, y: c.y, w: 56, h: 56 }; };
  const tab = async i => clickRect((await layout()).bag.tabs[i]);
  const clickCell = async (slot, o) => clickRect(await cell(slot), o);
  const clickSort = async () => clickRect((await layout()).bag.sort);
  const shot = async (name, r, scale) => { const p = await point(r.x, r.y); const s = await call('Page.captureScreenshot', { format: 'png', clip: { ...p, width: r.w, height: r.h, scale } }); fs.writeFileSync(path.join(OUT, name), Buffer.from(s.result.data, 'base64')); };
  const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);
  // 나간 것이 꼭 이 한 장인가 — 바이트 전부를 맞춘다
  const expectOne = async (want, text) => { const got = await sent(); check(got.length === 1 && got[0].equals(want), `${text} — ${want.length}B`, got.map(b => b.toString('hex')).concat('기대 ' + want.toString('hex'))); };
  const drawnIn = (list, word, r) => list.some(d => d.t === word && d.x >= r.x && d.x <= r.x + r.w && d.y >= r.y && d.y <= r.y + r.h);

  // ── ① 「정리」 단추 → 1140 한 장(4B) → 칸 패킷을 받으면 정리된 모습
  await feed(bagList([[100, 1, 60], [101, 1, 50], [102, 1, 99], [3, 6, 1], [5, 4, 1], [210, 3, 7]]));
  await key('KeyI', 'i');
  let s = await state();
  check(s.open && s.tab === 1 && s.sorts === 0, '① 가방 창이 소비 탭으로 열림 · 정리 요청 0', s);
  let L = await layout();
  const bagBox = { x: L.bag.px - 4, y: L.bag.py - 4, w: L.bag.pw + 8, h: L.bag.ph + 8 };
  await away();
  await shot('1-before.png', bagBox, 2);
  await clickSort();
  await expectOne(Buffer.from([4, 0, 0x74, 0x04]), '① 「정리」 → C2S_INVENTORY_SORT(1140) 한 장');
  s = await state();
  check(s.sorts === 1 && same(s.slots.filter(x => x[0] >= 100 && x[0] < 200), [[100, 1, 60], [101, 1, 50], [102, 1, 99]]), '① 답이 오기 전에는 화면이 칸을 스스로 안 바꿈', s.slots);
  await feed(slotPacket(0, 4, 1), slotPacket(1, 6, 1), slotPacket(3, 0, 0), slotPacket(5, 0, 0), slotPacket(100, 1, 99), slotPacket(101, 1, 99), slotPacket(102, 1, 11), slotPacket(200, 3, 7), slotPacket(210, 0, 0));
  s = await state();
  check(same(s.slots, [[0, 4, 1], [1, 6, 1], [100, 1, 99], [101, 1, 99], [102, 1, 11], [200, 3, 7]]), '① 칸 패킷 뒤 세 탭 모두 정리된 칸', s.slots);
  await away();
  let d = await frame();
  check(drawnIn(d, '99', await cell(100)) && drawnIn(d, '99', await cell(101)) && drawnIn(d, '11', await cell(102)) && d.some(x => x.t === '소비  3 / 20칸'), '① 그린 글자 — 앞 세 칸에 99 · 99 · 11, 「소비 3 / 20칸」', d.filter(x => /\d/.test(x.t)).slice(0, 20));
  await shot('2-after.png', bagBox, 2);
  const t = await js('__t.title()');
  check(t.nameEnd + 2 <= t.sort.x && t.sort.x + t.sort.w + 2 <= t.hintStart && t.word + 4 <= t.sort.w, '① 제목 줄 — 「가방」 · 「정리」 · 「I 키로 닫기」가 안 겹침', t);
  check(drawnIn(d, '정리', t.sort), '① 「정리」 글자가 단추 안에 그려짐');
  await shot('3-title-x4.png', { x: L.bag.px - 4, y: L.bag.py - 4, w: L.bag.pw + 8, h: 66 }, 4);

  // ── ⑥ 접은 창 — 단추가 없다
  const where = t.sort;
  await clickRect(L.bag.fold); d = await frame();
  await clickRect(where);
  s = await state();
  check(s.fold && !d.some(x => x.t === '정리') && (await sent()).length === 0 && s.sorts === 1, '⑥ 접은 창 — 「정리」가 안 보이고 그 자리를 눌러도 안 나감', s);
  await clickRect(L.bag.fold);

  // ── ② 칸을 가리키는 요청 여덟 — 화면 조작으로 보내 바이트 전부를 맞춘다
  await feed(bagList([[100, 1, 60], [101, 2, 50], [102, 5, 7], [3, 4, 1], [204, 3, 30]]));
  await clickCell(101, { times: 2 });
  await expectOne(packet(1032, u16(101), i32(2)), '② 쓰기(두 번 누르기) 칸 101 · 아이템 2');
  await tab(0); await clickCell(3, { times: 2 });
  await expectOne(packet(1039, u16(3), i32(4)), '② 끼우기(두 번 누르기) 칸 3 · 아이템 4');
  await tab(1); await clickCell(102, { button: 'right' });
  await expectOne(packet(1120, u16(102), i32(1), i32(5)), '② 버리기(오른쪽 누르기) 칸 102 · 1개 · 아이템 5');
  await clickCell(102, { button: 'right', shift: true });
  await expectOne(packet(1120, u16(102), i32(7), i32(5)), '② 버리기(Shift) 칸 102 · 7개 · 아이템 5');

  await js('__t.openShop(9101)'); await clickRect((await layout()).shop.btns.sell);
  await tab(2); await clickCell(204);
  await expectOne(packet(1062, i32(9101), u16(204), i32(1), i32(3)), '② 팔기 NPC 9101 · 칸 204 · 1개 · 아이템 3');
  await clickCell(204, { shift: true });
  await expectOne(packet(1062, i32(9101), u16(204), i32(30), i32(3)), '② 팔기(Shift) 30개');

  await js('__t.openShop(9102)'); await clickRect((await layout()).shop.store);
  await expectOne(packet(1130, i32(9102)), '② (창고 열기)');
  await feed(slotList(1131, [[500, 3, 12], [503, 1, 40]]));
  await clickCell(204, { shift: true });
  await expectOne(packet(1132, i32(9102), u16(204), i32(30), i32(3)), '② 맡기기(Shift) 가방 칸 204 · 30개 · 아이템 3');
  await clickRect((await layout()).shop.cells.find(c => c.slot === 503));
  await expectOne(packet(1133, i32(9102), u16(503), i32(1), i32(1)), '② 찾기 창고 칸 503 · 1개 · 아이템 1');
  await clickSort();
  await expectOne(packet(1140), '② 창고 모드에서도 「정리」가 나감');

  const tradeState = Buffer.alloc(454); tradeState.writeUInt32LE(7, 0); tradeState.writeInt32LE(9201, 4);   // 거래 7번 · 양쪽 빈 창(458B)
  await feed(packet(1073, tradeState));
  await tab(1); await clickCell(100);
  await expectOne(packet(1067, u16(100), i32(60), i32(1)), '② 거래 올리기 칸 100 · 60개 · 아이템 1');
  await clickSort();
  await expectOne(packet(1140), '② 거래 중에도 「정리」가 나감');
  await feed(packet(1074, u8(1), i32(0)));

  // ── ③ 우편 — 올린 것이 있으면 「정리」를 안 보낸다
  await key('KeyM', 'm');
  const emptyMail = n => packet(1089, u8(n), u8(1), u8(0), u8(0));
  await feed(emptyMail(1)); await clickRect((await layout()).mail.btns.compose); await feed(emptyMail(0));
  await sent();
  await clickCell(100); await clickCell(101);
  s = await state();
  check(s.mailMode === 'send' && same(s.attach, [[100, 1, 60], [101, 2, 50]]), '③ 우편에 두 칸 올림(첨부 때 아이템 번호를 적어 둠)', s.attach);
  const before = s.sorts; await js('__t.clearText()'); await clickSort(); s = await state();
  check(s.sorts === before && (await sent()).length === 0 && s.sys === '우편에 올린 아이템이 있어 정리할 수 없습니다', '③ 올린 것이 있으면 「정리」를 안 보내고 안내', s);
  await clickCell(100); await clickCell(101); await clickSort(); s = await state();
  check(s.attach.length === 0 && s.sorts === before + 1, '③ 다 빼면 다시 보냄', s);
  await expectOne(packet(1140), '③ 다 뺀 뒤 「정리」');

  // ── ② 우편 · ④ 올린 뒤 칸의 아이템이 바뀌었을 때
  await clickCell(100); await clickCell(101);
  d = await frame();
  check(drawnIn(d, '우편', await cell(100)) && drawnIn(d, '우편', await cell(101)), '④ 올린 두 칸에 「우편」 표시');
  const form = (await layout()).mail.form;
  for (const [name, text] of [['to', '나그네'], ['title', '제목'], ['body', '본문']]) { await clickRect(form[name]); await call('Input.insertText', { text }); }
  const sendMail = async () => { await clickRect((await layout()).mail.btns.send); const c = (await layout()).mail.confirm; if (!c) throw new Error('보내기 확인창이 안 떴다'); await clickRect(c.ok); return sent(); };
  let mails = await sendMail(), m = mails[0];
  const text = (b, at, n) => b.subarray(at, at + n * 2).toString('utf16le').replace(/\0+$/, '');
  const line = (b, at) => [b.readUInt16LE(at), b.readInt32LE(at + 2), b.readInt32LE(at + 6)];
  check(mails.length === 1 && m.length === 545 && m.readUInt16LE(0) === 545 && m.readUInt16LE(2) === 1085, '② 우편 보내기 — 1085 한 장 · 545B', mails.map(b => [b.length, b.readUInt16LE(2)]));
  check(text(m, 4, 6) === '나그네' && text(m, 16, 20) === '제목' && text(m, 56, 200) === '본문' && m.readBigInt64LE(456) === 0n && m[464] === 2, '② 우편 — 이름 4 · 제목 16 · 본문 56 · 돈 456 · 첨부 수 464 자리');
  check(same(line(m, 465), [100, 60, 1]) && same(line(m, 475), [101, 50, 2]) && m.subarray(485).every(x => x === 0), '② 우편 — 첫 첨부 465·467·471 · 둘째 475·477·481(칸 · 개수 · 아이템), 나머지 0', [line(m, 465), line(m, 475)]);

  const bagChanged = packet(1091, u8(2), u8(17), Buffer.alloc(8), Buffer.alloc(12));   // SEND · BAG_CHANGED(26B)
  await feed(slotPacket(100, 2, 50));   // 올린 칸에 다른 아이템이 들어옴
  d = await frame();
  check(!drawnIn(d, '우편', await cell(100)) && drawnIn(d, '우편', await cell(101)), '④ 아이템이 바뀐 칸만 「우편」 표시가 사라짐');
  await js('__t.clearText()'); await feed(bagChanged); s = await state();
  check(same(s.attach, [[101, 2, 50]]) && s.sys.startsWith('가방이 바뀌어 보내지 못했습니다'), '④ BAG_CHANGED — 안 맞는 첨부만 빠지고 안내', s);
  await clickCell(100); s = await state();
  check(same(s.attach, [[101, 2, 50], [100, 2, 50]]), '④ 바뀐 칸을 누르면 지금 아이템으로 올라감', s.attach);
  await feed(slotPacket(100, 5, 8)); mails = await sendMail(); m = mails[0];
  check(mails.length === 1 && same(line(m, 475), [100, 50, 2]), '④ 칸이 바뀐 뒤 보내도 번호는 올릴 때 것(5 가 아니라 2)', m && line(m, 475));
  await feed(slotPacket(101, 2, 10), bagChanged); s = await state();
  check(s.attach.length === 0, '④ 개수가 모자라게 된 첨부도 BAG_CHANGED 때 빠짐', s.attach);
  await feed(slotPacket(102, 5, 7)); await clickCell(102); await feed(slotPacket(102, 1, 9)); await clickCell(102); s = await state();
  check(same(s.attach, [[102, 1, 9]]), '④ 표시가 사라진 칸을 누르면 빼기가 아니라 새로 올리기', s.attach);
  await clickCell(102); await clickRect((await layout()).mail.btns.cancel); await key('KeyM', 'm'); await sent();

  // ── ⑤ 모으기 퀘스트(2번 — 뱀 가죽 5개) — 합치는 도중의 합으로 「다 모았습니다」가 뜨지 않는다
  await feed(bagList([[200, 3, 3], [205, 3, 1]]), packet(1100, u16(2), u8(1), u16(0), u16(0), u16(0), u16(0)));
  await tab(2); await js('__t.clearText()'); await clickSort();
  await expectOne(packet(1140), '⑤ 퀘스트 중 「정리」');
  await feed(slotPacket(200, 3, 4), slotPacket(205, 0, 0)); await wait(400); s = await state();   // 첫 장 직후 합이 잠깐 4 + 1 = 5
  check(!s.note && !s.sys, '⑤ 3 + 1 → 4 로 합쳐도 모으기 알림이 안 뜸', [s.note, s.sys]);
  await feed(slotPacket(200, 3, 5)); await wait(400); s = await state();
  check(s.note.startsWith('다 모았습니다') && s.sys.startsWith('다 모았습니다'), '⑤ 실제로 다섯째를 주우면 「다 모았습니다」', [s.note, s.sys]);

  // ── ⑦ ITEM_CHANGED 거절 여섯 — 새 문구
  for (const [what, p] of [
    ['쓰기 1033 · 사유 8', packet(1033, u16(100), u8(8))], ['끼우기 1041 · 사유 7', packet(1041, u16(3), u8(7))], ['버리기 1121 · 사유 5', packet(1121, u16(100), u8(5))],
    ['팔기 1063 · 사유 11', packet(1063, u8(11))], ['창고 1134 · 사유 9', packet(1134, u16(100), u8(9))], ['거래 1075 · 사유 17', packet(1075, u8(17))]]) {
    await js('__t.clearText()'); await feed(p); s = await state();
    check(s.sys === CHANGED_TEXT, '⑦ 거절 문구 — ' + what, s.sys);
  }
  check(errors.length === 0, '화면 안 오류 0', errors.slice(0, 3));
  await call('Browser.close');
}

main().then(() => {
  console.log(`${count - bad}/${count} 통과 · 그림 ${path.relative(ROOT, OUT).replace(/\\/g, '/')}/`);
  process.exit(bad || !count ? 1 : 0);
}, e => { console.log('[FAIL] 검사를 끝내지 못함 — ' + e.message); process.exit(1); });
