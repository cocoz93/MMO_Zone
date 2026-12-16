// 웹 클라이언트용 최소 정적 서버.
//   file:// 로 열면 브라우저가 로컬 파일 접근을 막아 자산·fetch 가 실패하고, 그 여파로
//   boot() 가 connect() 까지 못 가서 서버에 아예 안 붙는다. http 로 띄우면 그 문제가 없다.
// 사용: node serve.js [--port 8200] [--data <폴더>]
//   --data = 기획 데이터(/data/*.csv)를 읽을 폴더 — 기본 Run/bin. 봇 테스트가 격리 폴더의 바꾼 표(강화 표 등)를 화면에도 같게 보이려고 준다(12-16 장비 강화 웹 시험)
const http = require('http');
const fs = require('fs');
const path = require('path');

function arg(name, def){ const i = process.argv.indexOf('--' + name); return i >= 0 ? process.argv[i + 1] : def; }
const PORT = parseInt(arg('port', '8200'), 10);
const ROOT = __dirname;
const DATA_DIR = path.resolve(arg('data', path.join(ROOT, '..', 'Run', 'bin')));   // 서버가 읽는 그 폴더 — 같은 파일을 읽어야 화면과 서버가 안 어긋난다

const MIME = {
  '.html':'text/html; charset=utf-8', '.js':'text/javascript; charset=utf-8',
  '.json':'application/json; charset=utf-8', '.css':'text/css; charset=utf-8',
  '.webp':'image/webp', '.png':'image/png', '.jpg':'image/jpeg', '.jpeg':'image/jpeg', '.gif':'image/gif',
  '.svg':'image/svg+xml', '.ico':'image/x-icon', '.woff2':'font/woff2', '.csv':'text/csv; charset=utf-8',
};

// 기획 데이터 — 웹 클라가 아이템 이름·그림 번호를 서버와 "같은 파일"에서 읽는다(두 벌로 적으면 어긋난다).
//   아래 루트 밖 차단 규칙은 그대로 두고, 이 표에 이름으로 적은 파일만 연다(디렉토리를 통째로 열지 않는다).
//   Map 인 이유 — 평범한 객체면 요청 경로가 원형(prototype)의 속성 이름과 겹칠 때 엉뚱한 값이 걸린다.
const DATA = new Map([
  ['/data/ItemTable.csv', path.join(DATA_DIR, 'ItemTable.csv')],
  ['/data/EnhanceTable.csv', path.join(DATA_DIR, 'EnhanceTable.csv')], // 강화 단계 → 비용 · 성공 확률 · 공격력(강화 창 · 칸 설명)
  ['/data/SkillTable.csv', path.join(DATA_DIR, 'SkillTable.csv')],
  ['/data/BuffTable.csv', path.join(DATA_DIR, 'BuffTable.csv')],       // 버프 번호 → 지속·수정 항목(스킬 막대 띠)
  ['/data/JobTable.csv', path.join(DATA_DIR, 'JobTable.csv')],         // 직업 번호 → 이름(고르는 창)
  ['/data/LookTable.csv', path.join(DATA_DIR, 'LookTable.csv')],       // 외형 번호 → 그림 이름(캐릭터 창 · 게임 화면)
  ['/data/SkillFxTable.csv', path.join(DATA_DIR, 'SkillFxTable.csv')], // 스킬 번호 → 이펙트 시트(웹만 읽음)
  ['/data/MapTable.csv', path.join(DATA_DIR, 'MapTable.csv')],         // 땅 모양(마을 = 흙)
  ['/data/PortalTable.csv', path.join(DATA_DIR, 'PortalTable.csv')],   // 포털 그리기·안내·F 키 번호
  ['/data/MonsterTable.csv', path.join(DATA_DIR, 'MonsterTable.csv')], // 몬스터 번호(defId) → 그림 이름(sprite 칸)
  ['/data/NpcTable.csv', path.join(DATA_DIR, 'NpcTable.csv')],         // NPC 번호(defId) → 이름·생김새·인사·상점
  ['/data/ShopTable.csv', path.join(DATA_DIR, 'ShopTable.csv')],       // 상점마다 파는 것 · 사들이는 것
  ['/data/BlockTable.csv', path.join(DATA_DIR, 'BlockTable.csv')],     // 막힌 칸 — 서버와 같은 표로 미리 걷는다(live.html walkResolve)
  ['/data/QuestTable.csv', path.join(DATA_DIR, 'QuestTable.csv')],     // 퀘스트 — 이름 · 주는/끝내는 NPC · 목표 · 보상(NPC 창 줄 · 머리 표시 · 퀘스트 창)
  ['/data/QuestDialog.csv', path.join(DATA_DIR, 'QuestDialog.csv')],   // 퀘스트 대사 — 장마다 한 줄(웹만 읽음 · 고치면 새로 고침만 · 서버는 기동 검사만)
]);

http.createServer((req, res) => {
  let rel = decodeURIComponent(req.url.split('?')[0]);
  if (rel === '/') rel = '/live.html';
  const data = DATA.get(rel);
  const file = data || path.join(ROOT, rel);

  // 루트 밖으로 새는 경로 차단 (DATA 에 이름으로 적은 파일만 예외)
  if (!data && !file.startsWith(ROOT)) { res.writeHead(403); res.end('forbidden'); return; }

  fs.readFile(file, (err, buf) => {
    if (err) { res.writeHead(404); res.end('not found: ' + rel); return; }
    res.writeHead(200, {
      'Content-Type': MIME[path.extname(file).toLowerCase()] || 'application/octet-stream',
      'Cache-Control': 'no-store',          // 고친 파일이 옛 판으로 열리는 것을 막는다
    });
    res.end(buf);
  });
}).listen(PORT, '127.0.0.1', () => {
  console.log(`[serve] http://127.0.0.1:${PORT}/live.html  (root: ${ROOT})`);
});
