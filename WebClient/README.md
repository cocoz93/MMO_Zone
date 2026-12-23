# MMO 웹 클라이언트 데모 (실서버 접속)

콘솔 `GameClient`를 대체하는 **브라우저 픽셀 클라이언트**. 실제 `MMOServer`에 접속해
다른 플레이어(더미)들의 이동·시야(AOI) 진입/이탈·채팅을 실시간으로 그리고,
화면 위에 **서버 내부 관측 패널**(내 좌표·섹터·시야 인원·초당 패킷·수신량)을 얹는다.

**서버는 한 줄도 고치지 않는다.** 브라우저는 WebSocket만 쓰므로, 그 사이에 얇은
WS↔TCP 릴레이(`relay.js`, Node)를 두어 서버의 TCP 프로토콜을 그대로 흘려보낸다.

```
브라우저(live.html) ──WebSocket──▶ relay.js ──TCP──▶ MMOServer(무수정) ◀── MMOStressClient(더미들)
```

## 실행 (더블클릭)

| 파일 | 용도 |
|---|---|
| **`run-webclient.bat`** | **평소 루틴.** 서버·더미를 평소대로 켠 뒤 이걸 실행 → 릴레이(있으면 재사용) + 브라우저로 `live.html`(파일로 열어 개발용 입장 — 로그인 · 캐릭터 창을 안 거친다). |
| `run-all.bat` | 전체 한 번에 — 서버 + 더미 + 릴레이 + 클라. (`-Dummies N`으로 더미 수 조절) |
| `stop.bat` | 릴레이·더미 정리(서버 유지). `stop.bat -StopServer` = 서버까지. |
| `relay-only.bat` | 릴레이만 별도 창(로그 표시, Ctrl+C 종료). 디버깅용. |

- **서버·더미·릴레이는 각각 보이는 창으로 뜬다**(백그라운드 아님) — 로그가 보이고, 창을 닫으면 그 프로세스가 꺼진다. 한꺼번에 끄려면 `stop.bat`.
- 내부 로직은 `_launch.ps1`(기동) / `_stop.ps1`(종료) — .bat이 이걸 부름. 직접 안 건드려도 됨.
- 서버가 시작하려면 **MySQL(3306)** 이 떠 있어야 한다(`USE_DB_WORKER=1` 빌드 기준, 인증용이 아니라 위치 저장용).
  순수 무DB로 돌리려면 `MMOServer/MMOServer/BuildConfig.h`의 `USE_DB_WORKER 0` 후 서버만 재빌드.
- `_launch.ps1`은 `Run\bin\MMOStressConfig.ini`를 잠깐 낮췄다가 **원복**한다(스트레스 설정 보존).
- 인코딩: `.ps1`=UTF-8 **BOM**(PS5.1 한글), `.bat`=**CP949 무BOM**(cmd 한글). 편집 시 유지할 것.

## 조작
- **방향키** — 내 캐릭터를 실제 서버에서 이동(서버 권위 위치로 렌더).
- 좌상단 이름표(체력·마력·경험치) / 좌하단 주변 채팅(서버가 AOI = 내 섹터 ±1 로만 뿌린다) / 우하단 단축키 안내·미니맵.
- 땅·나무·집·사람·몬스터·스킬 이펙트는 화면 크기로 미리 구워 찍는다(`crisp.js` — 걸을 때 점이 자글거리지 않게). F9 로 끄고 켜며 견줄 수 있다 · `?crisp=0` 이면 꺼진 채 시작.
- **`** (숫자 1 왼쪽) — 서버 관측 표시 켜고 끄기: 우상단 **SERVER INTERNALS** 패널 + 땅 위 섹터 격자·번호. 평소엔 꺼져 있고, 주소에 `?server` 를 붙이면 켠 채 시작한다.
- 게임 화면은 창 전체를 쓴다. 예전처럼 가운데 정사각형으로 보려면 주소에 `?square`(정사각형이면 화면 끝까지 서버가 알려 주는 범위 안이다).
- **I** — 가방 열고 닫기(Esc 도 닫음). 서버 패널 아래에 뜨고, 탭(장비·소비·기타)은 마우스로 누른다. 칸에 마우스를 올리면 설명.
- 물약은 칸을 **두 번 눌러** 쓴다(서버가 1초 대기시간을 건다). 체력이 가득하거나 쓰러져 있으면 안 줄고, 까닭이 `[System]` 으로 온다.
- **Z** — 줍기. 뱀을 잡으면 드랍 표(`Run/bin/DropTable.csv`)대로 아이템이 발밑에 떨어진다. 가까이(2칸) 가서 Z 한 번에 가장 가까운 것 하나가 가방에 들어간다.
  막타 친 사람이 10초 먼저 주울 수 있고, 안 주우면 60초 뒤 사라진다. 가방이 차 있거나 남의 것이면 까닭이 `[System]` 으로 온다.
- **C** — 장비창 열고 닫기(Esc 도 닫음). 몸 자리대로 놓은 칸 다섯(가운데 머리·몸통·발 · 왼쪽 무기 · 오른쪽 장신구)과 공격력·방어력·돈(레벨·체력·마력은 왼쪽 위 이름표에 있다). 가방 아래에 뜨고, 자리가 모자라면 가방 왼쪽.
- 가방·장비창·파티 창은 제목 줄 오른쪽 **−** 단추로 제목 줄만 남기고 접고, **+** 로 펼친다. 키로 다시 열면 펼친 채로 열린다. 공격력·방어력은 서버가 보낸 최종값(레벨 표 + 장비)이다.
  가방 장비 탭의 장비를 **두 번 눌러** 끼우고(차 있으면 맞바꿈), 장비창 칸을 **두 번 눌러** 벗는다(장비 탭 첫 빈 칸으로). 1초 대기 · 쓰러져 있거나 장비 탭이 가득하면 까닭이 `[System]` 으로 온다.
- 운영자가 가방을 바로 채우기 — 주소에 `?admin=키` 를 붙여 운영자로 들어온 뒤 채팅창에 `/item <아이템번호> [개수]`.
  `/` 로 시작하는 채팅은 방송되지 않고 서버 명령으로 처리되며, 답은 채팅 칸에 `[System]` 으로 온다.
- 아이템 이름·그림은 **`serve.js` 로 열 때만** 나온다(`Run/4. Web_client.bat` = `http://127.0.0.1:8200/login.html`) — 아이템 표를 `/data/ItemTable.csv` 로 받기 때문이다. 다른 길로 열면 칸에 아이템 번호가 회색으로 찍힌다(동작은 같다).

## 구성 파일
| 파일 | 역할 |
|---|---|
| `login.html` | 로그인 창 — 계정 서버에서 토큰을 받아 캐릭터 창으로. `?accountWs=` 기본 `ws://127.0.0.1:9002` |
| `character.html` | 캐릭터 창 — 목록 · 만들기 · 지우기 · 복구 · 고르기. 고르면 입장 번호를 탭 저장소에 두고 `live.html`로. `?charWs=` 기본 `ws://127.0.0.1:9001` |
| `lobby.css` · `proto-lobby.js` | 위 두 창의 모양 · 계정 / 캐릭터 패킷(`Shared/Protocol/AccountProtocol.h` · `CharacterProtocol.h`와 나란히 볼 것) |
| `live.html` | 브라우저 클라(픽셀 렌더 + 서버 내부 오버레이). `?snap`=스냅샷 렌더(검증용) · `?account=N`=개발용 입장. 둘 다 아니고 입장 번호도 없으면 캐릭터 창으로 간다 |
| `proto.js` | 와이어 프로토콜 파서/인코더 — `Shared/Protocol/Protocol.h` 1:1 이식 (pack(1), 리틀엔디안) |
| `relay.js` | WS↔TCP 릴레이(프로토콜 무관 바이트 파이프). `--ws 9000 --server-port 6000` |
| `serve.js` | 정적 서버 `node serve.js --port 8200`. `WebClient/` 밖은 막고, 예외로 `/data/ItemTable.csv` 하나만 `Run/bin/ItemTable.csv` 를 내준다(웹이 아이템 이름·그림 번호를 서버와 같은 파일에서 읽는다) |
| `assets/items.js` | 아이템 그림 시트 — [LPC] Items and game effects(512×512, 32px 칸 16×16), base64. 크레딧: Reemax(Tuomo Untinen) 외 — 원문 `assets/items_credits.txt` (CC-BY-SA 3.0 / GPL 3.0 / GPL 2.0, https://opengameart.org/content/lpc-items-and-game-effects) |
| `assets/assetsB.js` | LPC 스프라이트/타일(base64). 크레딧: LPC — Sharm·Redshrike·Mandi Paugh·William.Thompsonj (CC-BY-SA) |
| `assets/monsters.js` | 몬스터 그림(base64) — 뱀·구렁이("[LPC] Monsters" — Charles Sanchez (CharlesGabriel)·bagzie·bluecarrot16, CC-BY-SA 3.0 / GPL 3.0, https://opengameart.org/content/lpc-monsters · 죽는 장 "[LPC] Monster Death Animations" — Pierre Vigier·Charles Sanchez, CC-BY-SA 3.0 / GPL 3.0, https://opengameart.org/content/lpc-monster-death-animations) · 뱀왕·가짜 뱀왕(LPC 캐릭터 생성기 층을 겹친 사람형 22열 × 4행 · 쓰러짐 포함 — 도마뱀 머리·꼬리 · 도포 Luke Mehl · 지팡이 bluecarrot16 외, OGA-BY 3.0 / CC-BY-SA 3.0 / GPL 3.0 / CC-BY 4.0). 원문 `assets/monsters_credits.txt` |
| `assets/lpc/` | 캐릭터 합성용 LPC 부위(몸/머리/바지/상의/머리카락) PNG — `<부위>_walk.png`(9장 × 4방향) · `<부위>_slash.png`(베기 6장 × 4방향) · `<부위>_idle.png`(숨쉬기 2장 × 4방향) · `weapon_<이름>_<동작>_<front\|behind>.png` + 장면 표 `anim.json`(C++ 클라용) · `anim.js`(웹 — 같은 값). **`tools/lpc/build.js` 가 만든다(손으로 고치지 말 것)**. 크레딧: Universal LPC Spritesheet Character Generator — 원문 `assets/lpc_credits.txt`(파일별 저자 · OGA-BY 3.0 / CC-BY-SA 3.0 / GPL 3.0 등) |
| `assets/town.js` | 마을(맵 0, 84×84) 그림 — 옛 땅 아틀라스 + 층별 칸 번호 · 가게 다섯(푸줏간·주막·대장간·포목점·약방) · 집 13꼴(초가·기와·돌담집 등) · 헛간 · 담·울타리·다리·대문 · 생활 소품 · 나무·덤불 · 자리 · 포털 돌 받침, base64. **`tools/town/build.js` 가 만든다(손으로 고치지 말 것)** — 배치는 `tools/town/town0.js`, 원본 그림은 `tools/town/src/`. 가게·집·소품·나무는 `tools/town/src/objects/`(코덱스로 그린 물건 시트를 잘라 줄인 PNG + `obj.json` · 외부 에셋 아님 · 배치에 쓴 그림만 싣는다). 크레딧: [LPC] Terrains(옛 땅 칸 — 새 땅 그림이 없을 때만) · Teleporter Circle — Clint Bellanger (CC-BY 3.0). 옛 LPC 집·소품 팩([LPC] Medieval Village Decorations · Thatched-roof Cottage · Windows & Doors · LPC Base Assets)은 build.js 가 아직 읽지만 11-18 배치에는 안 쓴다 — 원문 `assets/town_credits.txt` |
| `assets/town_ground.js` | 마을 새 땅 — 흙·풀 무늬(512점 = 16칸, 이음새 없이 반복) + 맵마다 가리개(R 흙/풀 · G 풀 가장자리 그늘) + 경계 조각 그림(시안의 풀잎 경계를 길 가장자리에 방향 맞춰 덮은 투명 그림) + 개울(물 무늬 한 장 + 맵마다 물 가리개 — R 물 · G 그늘 · B 물살), base64. **`node tools/town/paint.js` 가 만든다(손으로 고치지 말 것)** — 흙/풀 대응은 `town0.js` 의 `paint` 표, 무늬 원본은 `tools/town/src/ground/`(코덱스로 그린 바닥 시안을 줄여 만든 것 · 외부 에셋 아님). 있으면 `live.html` 이 옛 LPC 땅 칸 대신 이것으로 마을 땅을 칠한다 |
| `fonts/galmuri/` | 캔버스 글꼴 Galmuri(픽셀) woff2 8벌 — Galmuri7·9·11·11 Bold·14 · GalmuriMono7·9·11 v2.40.3. 크레딧: Lee Minseo(quiple) — SIL OFL 1.1, 원문 `fonts/galmuri/LICENSE.txt` (https://github.com/quiple/galmuri). 크기 고르기는 `live.html` `uiFont()` |
| `tools/lpc/` | 캐릭터 그림 만들기 — `node tools/lpc/fetch.js`(원본 받기 · 한 번 · 받은 커밋은 `src/SOURCE.txt`) → `node tools/lpc/build.js`(인터넷·크롬 필요 없음). 부위 표 `layers.js` · 색 대응표 `palettes.json`(원본 색 → 우리 색 — 옛 걷기 그림에서 뽑음, `make-palettes.js`) · PNG 읽기·쓰기 `png.js`(의존 없음) |
| `tools/town/` | 마을 그림 만들기 — `node tools/town/build.js`(크롬 필요: 그림 오리기·합치기를 헤드리스 크롬 캔버스로). 새 가게·집·소품은 `src/objects/` 의 PNG 를 그대로 싣고(크기 = `obj.json` 의 ppu, 막힌 칸 = span·spans·depth, 바닥에 깔리는 것 = flat), 옛 집 다섯 꼴은 Cottage 팩 미리보기 그림에서 땅 색 픽셀을 지워 오려 낸 것 · 새 땅은 `node tools/town/paint.js`(node 만 있으면 됨, 3초) · 막힌 칸만 다시 쓰기는 `node tools/town/blocks.js`(`--check` = 표가 배치와 같은지) · 개울 판정은 `shapes.js` 하나를 paint.js(물 그림)와 blocks.js(물 칸 막기)가 같이 쓴다 |

## 프로토콜 메모 (재구현 근거)
- 헤더 4B = `size(u16, 헤더포함)` + `type(u16, MsgType)`. 로그인/인증 패킷 없음 — TCP 접속 즉시
  서버가 `S2C_ZONE_INFO` → `S2C_CREATE_MY_PLAYER` → 주변 `CREATE_OTHER`를 밀어준다.
- 위치 스트림: `S2C_SECTOR_UPDATES`(가변, entry 9B — 좌표는 1/512타일 눈금의 u16, 방향·이동상태는 한 바이트에 니블로).
  시야 진입/이탈: `CREATE/DELETE_PLAYER(_BATCH)`.
  채팅: `S2C_CHAT`(UTF-16LE, 널종단). 좌표 보정: `S2C_SYNC_POSITION`.
- 살아있으려면 60초 세션 타임아웃 전에 아무 패킷(가장 간단히 `C2S_HEARTBEAT`)을 주기 송신 → 클라는 15초마다 보낸다.
- 월드 120×120, 섹터 20 (`Run\bin\MMOServerConfig.ini`).
