#pragma once

// ==========================================================================
// 게임 빌드 토글 — 누구에게 무엇을 보낼지 (MMOServer 전용)
//
// 전송·송신 경로 토글(USE_LOCKFREE_SENDQ · USE_SEND_COALESCING · USE_ZERO_SNDBUF ·
// USE_SEND_THREAD · USE_RIO_TRANSPORT)은 서버 코어로 갔다 → ServerCore/Base/CoreConfig.h
// 아래 교차제약 일부가 그 토글을 참조하므로 먼저 include 한다.
//
// 주의: #if 로 이 토글을 분기하는 모든 TU에서 "가장 먼저" include 해야 한다.
//       include 순서가 어긋나 정의가 보이지 않으면 매크로는 조용히 0으로
//       평가되어 A/B 빌드가 어긋날 수 있다.
// ==========================================================================
#include <CoreConfig.h>

// 섹터 단위 묶음 패킷 실험 — 이동/sync를 이벤트마다 즉시 브로드캐스트하지 않고,
// 틱 끝에 "섹터별 최종 상태(위치·방향·이동상태)"를 한 패킷(S2C_SECTOR_UPDATES)으로 묶어 그 섹터 주변 9섹터에만 전달.
// 목적: 수신자별 복사 횟수를 이벤트 수와 무관하게 (플레이어 × AOI섹터)로 상한 고정.
//   1: dirty 마킹 → 틱 끝 FlushSectorUpdates로 섹터 묶음 송신 [실험]
//   0: 기존 — 이벤트마다 즉시 BroadcastAroundSector (baseline)
//   주의: 틱 내 start→stop 전이 "연출"은 최종상태만 남아 손실(위치 정합은 유지).
#define USE_SECTOR_AGGREGATION 1

// 멤버십(시야 진입/이탈 CREATE/DELETE) 아웃바운드 팬아웃 중복 빌드 제거 실험 — Phase 1.
// ProcessSectorChange에서 "나를 상대에게 통보"(수신자마다 내용 동일)는 지금 수신자 수만큼 패킷을 재빌드한다.
// → 1회만 빌드해 배치 AddRef로 팬아웃(BroadcastSectorPacket 소유권/계측 패턴 재사용).
//   "상대를 나에게 통보"(수신자마다 내용 제각각)는 Phase 1 범위 밖이라 개별 송신 유지.
//   1: 아웃바운드 1회 빌드 후 팬아웃 [실험]
//   0: 기존 — 수신자마다 SendCreateOtherPlayer/SendDeletePlayer로 매번 빌드 (baseline)
//   전제: USE_SECTOR_AGGREGATION=1 (이동 묶음 다음 병목이 멤버십). 송신 순서·수신자·횟수(_membershipSends)는 불변,
//         이득은 버퍼 빌드(Alloc+직렬화) 반복 제거로 _membershipCostUs 절감뿐. A/B는 같은 바이너리 토글로 측정.
#define USE_MEMBERSHIP_FANOUT_DEDUP 1

// 멤버십 인바운드(상대→나) 묶음 실험 — Phase 2.
// ProcessSectorChange에서 "상대를 나(mover)에게 통보"는 수신자가 mover 1명뿐인데 상대 수만큼
// 개별 패킷(빌드+송신)을 만든다 → 상대들을 배치 패킷(S2C_CREATE/DELETE_PLAYER_BATCH, 상한 초과 시 청크 분할)으로 접음.
//   1: 인바운드 배치 송신 — 빌드·송신 모두 상대 N개→청크 수 [실험]
//   0: 기존 — 상대마다 SendCreateOtherPlayer/SendDeletePlayer 개별 송신 (P1 채택 상태 = baseline)
//   전제: USE_MEMBERSHIP_FANOUT_DEDUP=1 (P1 위에 얹는 증분). 수신자·엔트리 순서·_membershipSends(엔트리당 1)는 불변,
//         이득은 패킷당 고정비(Alloc+헤더+enqueue) 제거와 송신 패킷수 감소. A/B는 이 토글로 측정.
#define USE_MEMBERSHIP_INBOUND_BUNDLE 1

#if USE_MEMBERSHIP_INBOUND_BUNDLE && !USE_MEMBERSHIP_FANOUT_DEDUP
	#error "USE_MEMBERSHIP_INBOUND_BUNDLE requires USE_MEMBERSHIP_FANOUT_DEDUP=1 (P1 위에 얹는 증분)"
#endif

// 브로드캐스트 수신섹터 digest 실험 — Phase 3.
// 지금은 소스 섹터마다 "번들 1개 → 주변 3×3 주민 개별 RequestSendMsg"라 수신자×아이템만큼
// 세션 핀(원자연산 2개)+링 뮤텍스+복사를 반복한다 (동접 5000 실측 ~27만회/틱 = broadcast_copy 27.5ms 지배분).
// → 뒤집어서 "수신 섹터별로 이웃 9섹터 번들+채팅을 raw 바이트 1덩어리(digest)로 연접 → 주민당 1회 송신".
//   같은 섹터 주민은 수신 집합이 동일(채팅 excludeSelf=false 본인 포함 정책)하므로 연접 결과 공유 가능.
//   와이어 바이트·패킷 순서 의미·클라 파싱 완전 불변 (coalescing이 이미 틱 끝 1회 송신이라 연접 스트림 동일).
//   채팅도 즉시 브로드캐스트 대신 틱 끝 digest에 합류 (실송신 시점은 기존과 동일 — Deferred flush가 원래 틱 끝).
//   1: 틱 끝 FlushSectorSends — 수신섹터 연접 배포 [실험]
//   0: 기존 — FlushSectorUpdates(소스 섹터 팬아웃) + 채팅 즉시 BroadcastAroundSector (baseline)
#define USE_BROADCAST_BUNDLE 1

//   의존: 이동 번들(SECTOR_AGGREGATION)과 틱 끝 flush(SEND_COALESCING) 위에서만 성립.
#if USE_BROADCAST_BUNDLE && (!USE_SECTOR_AGGREGATION || !USE_SEND_COALESCING)
	#error "USE_BROADCAST_BUNDLE requires USE_SECTOR_AGGREGATION=1 && USE_SEND_COALESCING=1"
#endif
//   배타: digest는 raw 바이트를 링버퍼에 직접 적재 — 포인터 큐(LockFree SendQ)와 양립 불가.
#if USE_BROADCAST_BUNDLE && USE_LOCKFREE_SENDQ
	#error "USE_BROADCAST_BUNDLE requires USE_LOCKFREE_SENDQ=0 (RingBuffer 경로 전용)"
#endif

// 멤버십(시야 진입/이탈 CREATE/DELETE) 아웃바운드 digest 합류 실험 — Phase 4.
// ProcessSectorChange 아웃바운드는 지금 diff 섹터 주민마다 개별 RequestSendMsg를 호출한다
// (동접 5600 실측 ~17만회/틱 — 건당 세션 핀+링 뮤텍스+복사 고정비가 membership_ms의 지배분).
// → 주민들이 어차피 틱마다 받는 digest에 "직송" 아이템으로 합류시켜 추가 송신 호출을 0으로.
//   직송 = 방송(3×3)과 달리 정확히 그 섹터 주민에게만 전달. 연접 순서는 직송이 방송보다 앞
//   (CREATE가 그 대상의 이동 번들보다 먼저 도착 보장 — 클라 파싱 순서 의미 불변).
//   1: 아웃바운드 직송 digest 합류 [실험]
//   0: 기존 — FanoutToSectors 개별 송신 (P1+P2+P3 채택 상태 = baseline)
#define USE_MEMBERSHIP_DIGEST 1

//   의존: 수신섹터 digest 파이프라인(연접·배포·해제) + 아웃바운드 1회 빌드(점프 폴백이 FanoutToSectors 사용).
#if USE_MEMBERSHIP_DIGEST && (!USE_BROADCAST_BUNDLE || !USE_MEMBERSHIP_FANOUT_DEDUP)
	#error "USE_MEMBERSHIP_DIGEST requires USE_BROADCAST_BUNDLE=1 && USE_MEMBERSHIP_FANOUT_DEDUP=1"
#endif

// DB 저장 파이프라인 — 더티 표시 + 묶음 하나 = 트랜잭션 하나 (존 서버 관점 · 저장 플랜 C)
//   서버 메모리 = 진실, DB = 저장소. 바뀐 자리는 표시만 하고, 계기(주기 · 틱 끝 · 나갈 때 · 종료)에 바뀐 캐릭터 행 + 저장 안 된 칸을
//   묶음 하나로 전용 워커 스레드가 MySQL 에 쓴다. 목적: 전량 저장 부담을 표시로 줄이고, 저장 I/O 를 게임 틱 임계경로에서 떼어낸다.
//   1: DB 워커 활성 (MySQL 필요, 지표 mmo_db_*) [실험]
//   0: DB 없이 기존 동작 그대로 (회귀 기준선) [기본]
#ifndef USE_DB_WORKER            // 빌드 시스템이 먼저 정하면 그 값을 따른다(리눅스 검증용)
#define USE_DB_WORKER 1
#endif

// DB 실패 주입 — 시험 빌드 전용 스위치(기능이 아니다). 저장 묶음의 실패 분기(오류 · 끊김 · DB 죽음 · 늦음)를 시험이 만든다.
//   시험 계정(game_server)은 SELECT·INSERT·UPDATE 뿐이라 DB 쪽에서 실패를 만들 수 없고, 「묶음 둘째 문장 뒤」 같은 자리는
//   바깥에서 시각을 맞출 수도 없어서 코드 안에 둔다(save-unify-plan.md 「실패 주입」).
//   1: DB 워커가 기동 때 환경 변수 MMO_DB_FAULT 를 한 번 읽어 그대로 주입 — 시험 묶음이 이 줄을 바꿔 빌드하고 끝에 되돌린다
//   0: 주입 코드가 컴파일에서 빠짐 [기본 — 서버 빌드는 늘 0]
#ifndef USE_DB_FAULT_INJECT
#define USE_DB_FAULT_INJECT 0
#endif
#if USE_DB_FAULT_INJECT && !USE_DB_WORKER
	#error "USE_DB_FAULT_INJECT requires USE_DB_WORKER=1"
#endif

// 전투 컨텐츠 — HP·공격·피해·죽음·부활 (판정은 서버, 클라는 그리기만)
//   CActor 계층 위에 얹는 첫 컨텐츠. 웹 클라와 언리얼 클라가 같은 패킷을 그대로 받아쓴다.
//   1: 전투 활성 — C2S_ATTACK 처리 + S2C_ATTACK/DAMAGE/DEATH/RESPAWN/ACTOR_STATS 송신 [기본]
//   0: 전투 경로가 컴파일에서 빠짐 — 실측 기준선과 같은 바이너리
//   주의: 1로 켠 채 부하 더미를 돌리려면 더미가 새 S2C 타입을 알아야 한다.
//         DummyClient::GetPacketSize가 모르는 타입에 0을 돌려주면 packetParseFail → Disconnect라
//         전투 패킷이 섹터에 뿌려지는 순간 더미가 전부 떨어진다.
#define USE_COMBAT 1

// 몬스터 — 맵에 사는 적. 첫 종류는 뱀 하나다.
//   CCharacter 계층 위에 얹는 두 번째 컨텐츠. 전투(USE_COMBAT)가 이미 CCharacter 기준이라
//   몬스터는 "섹터에 들어 있기만" 하면 맞고 죽는다 — 그 경로에 새 코드가 없다.
//   1: 존마다 몬스터 스폰 + AI 갱신 [기본]
//   0: 몬스터 경로가 컴파일에서 빠짐 — 기존 A/B 실측과 같은 바이너리
//   와이어는 안 바뀐다: 몬스터는 기존 CREATE 패킷의 displayChar 에 예약값(0x01~)을 실어 보낸다.
//     그래서 부하 더미는 새 타입을 몰라도 되고, 이 토글을 켜도 더미가 안 떨어진다.
//   주의: 0 으로 껐을 때 컴파일이 깨지면 계층이 잘못 얽힌 것이다(USE_COMBAT=0 과 같은 뜻의 시험).
#define USE_MONSTER 1

// 입장 요청 — 캐릭터 번호를 클라가 들고 온다 (C2S_ENTER_GAME).
//   DB 왕복 2단계까지는 접속하는 순간 서버가 번호를 지어내 그 번호로 불러왔다. 그래서 저장은 되는데
//   다시 들어오면 새 번호라 자기 행을 못 찾았다. 이 토글이 그 한 줄을 바꾼다.
//   1: 접속만으로는 캐릭터가 안 생긴다. 입장 요청을 받아야 그 번호로 불러온다 [기본]
//      같은 캐릭터가 이미 들어와 있으면 옛 세션을 정리하고 끊는다.
//   0: 접속하자마자 서버가 번호를 붙여 불러온다 (2단계까지의 동작)
//   ※ 켜면 입장 요청을 안 보내는 클라는 못 들어온다 — 언리얼 클라가 여기 해당한다(보류 중이라 수용).
//     콘솔·부하·웹 셋은 이미 보낸다.
//   기본값이 USE_DB_WORKER 를 따라가는 이유: 입장 요청의 몸이 DB 조회 하나라, 불러올 데가 없으면
//     이 토글은 뜻이 없다. 리눅스 빌드는 CMake 가 -DUSE_DB_WORKER=0 을 주므로 여기서 같이 꺼진다
//     (안 그러면 아래 #error 로 리눅스 빌드가 통째로 막힌다 — 실제로 한 번 막혔다).
#ifndef USE_LOGIN
#define USE_LOGIN USE_DB_WORKER
#endif

// 둘을 따로 정하려 했을 때만 걸린다 — 기본값은 위에서 이미 맞춰 놨다.
#if USE_LOGIN && !USE_DB_WORKER
	#error "USE_LOGIN requires USE_DB_WORKER=1 (입장 요청의 몸이 DB 조회 하나다)"
#endif

// 경험치·레벨 — 몬스터를 잡으면 쌓이고, 표의 값을 넘으면 레벨이 오른다.
//   ★ 레벨별 필요 경험치·최대 체력·공격력은 "기획 데이터"라 코드가 아니라 파일에 둔다
//     (Run/bin/LevelTable.csv). 기동 때 한 번 읽어 배열로 들고, 몬스터를 잡을 때마다 다시 읽지 않는다.
//     DB 가 아니라 파일인 이유 — 밸런스 값이 코드와 같은 커밋에 들어가 같이 롤백된다.
//     DB 에 있는 것은 "내 레벨·내 경험치"(유저 데이터)뿐이고, "레벨 10 이 되려면 얼마"는 여기 없다.
//   1: 경험치·레벨 활성 — 몬스터를 잡으면 쌓이고, 레벨이 오른다 [기본]
//   0: 경험치 경로(얻기·레벨업)만 컴파일에서 빠짐. characters 의 level·exp 열은 그대로 오가지만
//      값을 바꾸는 코드가 없어 늘 1·0 이다(위치가 DB 토글과 무관하게 도는 것과 같은 결).
//   ★ 레벨 표(LevelTable.csv)는 이 토글이 아니라 USE_COMBAT 을 따른다(10-06) — 1레벨 줄이 캐릭터 바탕 스탯의
//     유일한 출처라서다(코드 상수 CHARACTER_DEFAULT_* 는 표와 두 벌이라 없앴다). 경험치를 꺼도 표는 읽는다.
//   기본값이 USE_COMBAT 을 따라가는 이유: 경험치를 얻는 유일한 길이 전투다. 전투를 끄면 같이 꺼져
//     아래 #error 를 안 만난다. 리눅스는 -DUSE_DB_WORKER=0 이지만 USE_COMBAT 은 1 이라 여기도 1 이다.
#ifndef USE_EXP
#define USE_EXP USE_COMBAT
#endif

#if USE_EXP && !USE_COMBAT
	#error "USE_EXP requires USE_COMBAT=1 (경험치를 얻는 유일한 길이 전투다)"
#endif

// 인벤토리(가방) — 종류별 탭 셋(장비·소비·기타)에 20칸씩. 무게는 없고 칸 수만 센다.
//   ★ 아이템 정의(이름·탭·쌓임 한도·회복량)는 기획 데이터라 파일에 둔다(Run/bin/ItemTable.csv).
//     가방 안의 "무엇이 몇 개"만 유저 데이터다.
//   1: 가방 활성 — 표를 읽고, 입장 때 가방을 보내고, 운영자 채팅 명령 /item 으로 채운다 [기본]
//   0: 가방 경로가 컴파일에서 빠짐 — '/' 로 시작하는 채팅도 지금처럼 그냥 방송된다
//   기본값이 USE_COMBAT 을 따라가는 이유: 물약이 체력을 채운다(3단계). 전투를 끄면 같이 꺼져
//     아래 #error 를 안 만난다. USE_EXP 와 같은 꼴.
//   주의: 켠 채 부하 더미를 돌리려면 더미가 S2C_INVENTORY 를 알아야 한다 — 빈 가방이라도
//         입장 때 한 장 가므로, 모르면 더미 전원이 접속하자마자 떨어진다(위 USE_COMBAT 주의와 같은 함정).
#ifndef USE_INVENTORY
#define USE_INVENTORY USE_COMBAT
#endif

#if USE_INVENTORY && !USE_COMBAT
	#error "USE_INVENTORY requires USE_COMBAT=1 (물약이 체력을 채운다)"
#endif

// 드랍 — 사람이 뱀을 잡으면 드랍 표대로 아이템이 땅에 떨어지고, 근처 사람에게 보이며, 주워 가방에 넣는다.
//   ★ 무엇을 몇 % 로 떨어뜨리나는 기획 데이터라 파일에 둔다(Run/bin/DropTable.csv).
//     땅의 아이템은 DB 에 안 남는다 — 서버가 내려가면 사라진다(흔한 방식).
//   1: 드랍 활성 — 표를 읽고, 죽을 때 떨어뜨리고, 섹터를 넘거나 들어올 때 보여 주고, 60초 뒤 치운다 [기본]
//   0: 드랍 경로가 컴파일에서 빠짐 — 뱀을 잡아도 경험치만 오른다
//   기본값이 가방·몬스터 둘을 따라가는 이유: 떨어지는 쪽(몬스터)과 담는 쪽(가방)이 둘 다 있어야 뜻이 있다.
//   주의: 켠 채 부하 더미를 돌리려면 더미가 S2C_GROUND_ITEM_* 을 알아야 한다(더미 GetPacketSize 에 등록됨).
//         더미는 공격을 안 해서 스스로 드랍을 만들지 않지만, 옆에서 사람이 뱀을 잡으면 받는다.
#ifndef USE_DROP
#define USE_DROP (USE_INVENTORY && USE_MONSTER)
#endif

#if USE_DROP && !(USE_INVENTORY && USE_MONSTER)
	#error "USE_DROP requires USE_INVENTORY=1 and USE_MONSTER=1 (떨어지는 쪽과 담는 쪽이 다 있어야 한다)"
#endif

// 장착 — 가방의 장비를 무기 칸(칸 번호 900)에 끼우고 빼며, 끼운 무기의 공격력이 스탯에 더해진다.
//   ★ 무기 칸은 가방과 같은 DB 테이블·같은 저장 길(FlushInventory)을 쓴다 — DB 는 안 바뀐다.
//   1: 장착 활성 — 끼우기·빼기 요청을 받고, 스탯 함수가 무기 몫을 더한다 [기본]
//   0: 요청은 조용히 버려지고(크기 등록이 빠짐) 무기 몫이 0 — 칸 자리(가방 배열·와이어)는 그대로 남는다
//   기본값이 가방을 따라가는 이유: 끼울 장비가 가방에서 온다. 가방을 끄면 같이 꺼져 아래 #error 를 안 만난다.
//   주의: 켠 채 부하 더미를 돌려도 더미에게 새로 가는 것은 입장 때 S2C_MY_STATS 한 장뿐이다(USE_COMBAT 몫, 더미에 등록됨).
#ifndef USE_EQUIP
#define USE_EQUIP USE_INVENTORY
#endif

// 상점 — NPC 에게 사고팔기(npc-shop-plan.md 4판). 규칙은 CShopSystem, 상점마다 목록은 상점 표(ShopTable.csv), 와이어는 Protocol.h 상점 절.
//   1: 상점 활성 — 상점 표를 읽고 사고팔기 요청을 받는다 [기본 = 가방을 따름]
//   0: 상점 경로가 컴파일에서 빠짐 — 요청은 조용히 버려진다(크기 등록이 빠짐). 상점 표를 안 읽고, NPC 표의 상점 번호 대조를 건너뛴다
//   NPC(표·깔기·등장)는 이 토글과 상관없다 — 맵·포털처럼 세계 데이터다. 돈은 가방의 일부라 USE_INVENTORY 를 따른다.
#ifndef USE_SHOP
#define USE_SHOP USE_INVENTORY
#endif

#if USE_SHOP && !USE_INVENTORY
	#error "USE_SHOP requires USE_INVENTORY=1 (사고팔기가 가방·돈을 바꾼다)"
#endif

// 창고 — 창고 NPC 앞에서 가방 ↔ 창고(캐릭터마다 STORAGE_SLOTS 칸) 옮기기(phase2-c3-storage-design.md). 규칙은 CStorageSystem, 와이어는 Protocol.h 창고 절.
//   창고 칸은 가방 배열 뒤에 이어 붙는다(Inventory.h [창고]) — 저장·불러오기·칸 패킷이 가방과 한 길이다.
//   1: 창고 활성 — 열기 · 맡기기 · 찾기 요청을 받고, DB 의 창고 줄(칸 500~)을 불러온다 [기본 = 가방을 따름]
//   0: 창고 경로가 컴파일에서 빠짐 — 요청은 조용히 버려진다(크기 등록이 빠짐). 가방 배열에 창고 칸이 안 붙고,
//      DB 의 창고 줄은 불러올 때 bad_slot 으로 건너뛴다(줄은 DB 에 그대로 남는다 — 저장이 그 칸을 안 덮는다)
//   NPC 표의 storage 칸은 이 토글과 상관없이 읽는다(세계 데이터 — 상점 번호와 같은 규칙).
#ifndef USE_STORAGE
#define USE_STORAGE USE_INVENTORY
#endif

#if USE_STORAGE && !USE_INVENTORY
	#error "USE_STORAGE requires USE_INVENTORY=1 (창고 칸이 가방 배열 뒤에 붙고 · 옮기는 것이 가방 칸이다)"
#endif

#if USE_EQUIP && !USE_INVENTORY
	#error "USE_EQUIP requires USE_INVENTORY=1 (끼울 장비가 가방에서 온다)"
#endif

// 장비 강화 — 대장장이 앞에서 돈을 내고 장비 한 개를 +1(확률). 규칙 CEnhanceSystem · 표 EnhanceTable.csv · 와이어 Protocol.h 강화 절
//   1: 요청을 받고, 끼운 무기의 단계를 공격력에 더한다 [기본 = 장착을 따름]
//   0: 요청이 조용히 버려진다(크기 등록이 빠짐) · 공격력에 강화 몫을 안 더한다 · EnhanceTable.csv 를 안 읽는다.
//      ★ 칸의 단계(Item::enhance · DB 열 · 와이어 칸 · 옮기기 · 우편/버리기 막기)는 가방을 따라 늘 있다 — 끈 빌드가 단계를 잃거나 엉뚱한 아이템에 붙이지 않게
//   NPC 표의 enhance 칸은 이 토글과 상관없이 읽는다(세계 데이터 — 창고 storage 칸과 같은 규칙).
#ifndef USE_ENHANCE
#define USE_ENHANCE USE_EQUIP
#endif

#if USE_ENHANCE && !USE_EQUIP
	#error "USE_ENHANCE requires USE_EQUIP=1 (단계가 끼운 무기의 공격력에 더해진다)"
#endif

// 거래 — 가까이 선 두 사람이 가방 칸·돈을 맞바꾼다(trade-plan.md). 규칙은 CTradeSystem, 와이어는 Protocol.h 거래 절.
//   두 사람 저장은 「짝 묶음」 하나 = 트랜잭션 하나(CCharacterStore::SaveTrade) — 따로 저장하다 죽으면 복사·증발이라서.
//   1: 거래 활성 — 거래 요청을 받는다 [기본 = 가방을 따름]
//   0: 거래 경로가 컴파일에서 빠짐 — 요청은 조용히 버려진다(크기 등록이 빠짐). 와이어 정의(Protocol.h)는 그대로 남는다.
//      가방의 칸 잠금 코드는 남지만 잠그는 쪽이 없어 늘 풀려 있다
#ifndef USE_TRADE
#define USE_TRADE USE_INVENTORY
#endif

#if USE_TRADE && !USE_INVENTORY
	#error "USE_TRADE requires USE_INVENTORY=1 (맞바꾸는 것이 가방 칸·돈이다)"
#endif

// 우편 — 캐릭터 우편(플레이어끼리) + 계정 우편(운영자가 계정에 준다) · mail-plan.md. 규칙은 CMailSystem, 와이어는 Protocol.h 우편 절.
//   가방 칸 · 돈 · 우편 행을 저장 묶음 하나(트랜잭션 하나)로 쓴다 — 따로 쓰다 죽으면 아이템이 사라지거나 두 번 생겨서(거래의 짝 묶음과 같은 까닭).
//   1: 우편 활성 — C2S_MAIL_* 를 받는다 [기본 = 가방과 DB 워커를 따름]
//   0: 우편 경로가 컴파일에서 빠짐 — 요청은 조용히 버려진다(크기 등록이 빠짐). 와이어 정의(Protocol.h)는 그대로 남는다
//   기본값이 USE_DB_WORKER 도 따르는 이유: 존 서버가 우편 목록을 메모리에 두지 않고 요청마다 DB 에서 읽는다.
//     리눅스 빌드는 CMake 가 -DUSE_DB_WORKER=0 을 주므로 여기서 같이 꺼진다(USE_LOGIN 과 같은 꼴)
#ifndef USE_MAIL
#define USE_MAIL (USE_INVENTORY && USE_DB_WORKER)
#endif

#if USE_MAIL && !(USE_INVENTORY && USE_DB_WORKER)
	#error "USE_MAIL requires USE_INVENTORY=1 and USE_DB_WORKER=1 (첨부가 가방 칸·돈이고 우편함이 DB 에 있다)"
#endif

// 스킬 — 스킬 표(Run/bin/SkillTable.csv) 한 줄이 스킬 하나. 지금은 백호참(앞의 한 명 · 피해)·어검술(칸 목록 · 피해)·이중공격(자신 · 공격력 2배 30초) 셋.
//   ★ 비용(체력·마력·쿨타임)은 대상 확인까지 모든 검사를 지난 뒤에만 뗀다 — 거절이면 아무것도 안 바뀐다(SkillSystem.h).
//   지속 효과의 칸·규칙(Buff.h · CBuffSystem)은 이 토글이 아니라 USE_COMBAT 소유다 — 거는 쪽이 스킬만이 아니라서(아이템도 걸 수 있는 틀).
//     스킬을 꺼도 틀은 남고 거는 곳만 없다(S2C_ACTOR_BUFF 도 한 장도 안 나간다).
//   1: 스킬 활성 — 표를 읽고, C2S_USE_SKILL 을 받는다 [기본]
//   0: 스킬 경로가 컴파일에서 빠짐 — 요청은 조용히 버려진다(크기 등록이 빠짐). 와이어 정의(Protocol.h)는 그대로 남는다
//   기본값이 USE_COMBAT 을 따라가는 이유: 맞힌 뒤 처리(피해·죽음·보상)를 전투에서 빌린다(CCombatSystem::ApplyHit).
//     전투를 끄면 같이 꺼져 아래 #error 를 안 만난다. USE_EXP 와 같은 꼴.
//   주의: 켠 채 부하 더미를 돌리면 옆에서 사람이 시전할 때 더미가 S2C_SKILL_CAST 를 받는다 — 더미에 등록돼 있다(DummyClient.cpp).
#ifndef USE_SKILL
#define USE_SKILL USE_COMBAT
#endif

#if USE_SKILL && !USE_COMBAT
	#error "USE_SKILL requires USE_COMBAT=1 (맞힌 뒤 처리를 전투에서 빌린다)"
#endif

// 퀘스트 — NPC 에게 받고 · 몬스터를 세고 · 모은 물건을 내고 · 끝내는 틀(baram-quest-plan.md). 표는 퀘스트 표(QuestTable.csv) · 대사 표(QuestDialog.csv)
//   1: 퀘스트 활성 — 두 표를 읽고 기동 때 검사한다 [기본 = 가방 · 몬스터 · 경험치 · 드랍을 따름]
//   0: 퀘스트 경로가 컴파일에서 빠짐 — 두 표를 안 읽는다
//   기본값이 셋을 따르는 이유: 목표가 몬스터 잡기(KILL — 몬스터 표) · 모아 오기(COLLECT — 가방에서 빼기)이고 보상이 경험치 · 돈 · 아이템이다.
//     셋 중 하나를 끄면 같이 꺼져 아래 #error 를 안 만난다. DB 워커는 안 따른다 — 진행은 거래처럼 캐릭터 저장 묶음에 실을 예정이라(퀘스트 플랜 조각 5)
//     DB 를 끈 빌드에서는 저장만 빠지고 퀘스트는 돈다
//   드랍도 따른다(11-24) — 가방에 안 들어간 보상을 발밑 땅에 그 사람 것으로 놓는다(CQuestHandler · 땅 아이템은 USE_DROP 몫).
//     그 전엔 안 따라서 드랍만 끈 빌드가 QuestHandler.cpp 에서 깨졌다
#ifndef USE_QUEST
#define USE_QUEST (USE_INVENTORY && USE_MONSTER && USE_EXP && USE_DROP)
#endif

#if USE_QUEST && !(USE_INVENTORY && USE_MONSTER && USE_EXP && USE_DROP)
	#error "USE_QUEST requires USE_INVENTORY=1, USE_MONSTER=1, USE_EXP=1 and USE_DROP=1 (목표가 몬스터 · 가방이고 보상이 경험치 · 아이템 · 넘치면 땅에 놓는다)"
#endif

// 파티 — 사람끼리 최대 8명(Protocol.h PARTY_MAX_MEMBERS). 규칙은 월드 서버 CPartySystem(WorldServer/PartySystem.h), 존 서버는 사본(PartyCopy.h), 와이어는 Protocol.h 파티 절.
//   1: 파티 활성 — C2S_PARTY_* 를 받고, 틱마다 요청 시간 지남·파티원 상태 비교를 돈다(파티·요청이 없으면 바로 끝난다) [기본]
//   0: 파티 경로가 컴파일에서 빠짐 — 요청은 조용히 버려진다(크기 등록이 빠짐). 와이어 정의(Protocol.h)는 그대로 남는다
//   기대는 토글이 없다 — 맺기·나가기는 전투 없이도 말이 된다. 파티원끼리 공격 후보에서 빼기만 전투가 켜졌을 때 붙는다(CombatSystem.cpp).
//   주의: 켠 채 부하 더미를 돌리면 사람이 화면에서 더미를 눌러 초대할 때 더미가 S2C_PARTY_ASK 를 받는다 — 더미에 등록돼 있다(DummyClient.cpp).
#ifndef USE_PARTY
#define USE_PARTY 1
#endif

// 친구 목록 — 한쪽 목록 · 접속 여부는 상대도 나를 추가했을 때만(규칙은 월드 서버 WorldServer/FriendWatch.h). 목록은 DB(character_friend) — 12-16 친구 목록 설계
//   1: C2S_FRIEND_* 를 받고 입장 때 목록을 보낸다 [기본 = DB 워커를 따름]
//   0: 경로가 컴파일에서 빠짐 — 요청은 등록 안 된 번호로 버려진다(_packetErrors). 와이어 정의(Protocol.h)는 남는다
//   기본값이 DB 워커를 따르는 까닭: 목록의 정본이 DB 다. 리눅스(-DUSE_DB_WORKER=0)는 같이 꺼져 아래 #error 를 안 만난다(USE_LOGIN 과 같은 꼴)
#ifndef USE_FRIEND
#define USE_FRIEND USE_DB_WORKER
#endif
#if USE_FRIEND && !USE_DB_WORKER
	#error "USE_FRIEND requires USE_DB_WORKER=1 (목록이 DB 에 있다)"
#endif

// 1:1 결투 — 신청 · 수락하면 두 사람 사이 평타의 막타가 체력 1 에서 멈추고 결투가 끝난다(진 쪽은 죽음 처리를 안 탄다). 12-16 결투 설계
//   규칙은 CDuelSystem, 받기 · 보내기는 CDuelHandler, 와이어는 Protocol.h 결투 절(1170~1176)
//   1: C2S_DUEL_* 를 받고, 틱마다 신청 시간 지남 · 쓰러짐을 본다(신청 · 결투가 없으면 바로 끝난다) [기본 = 전투를 따름]
//   0: 경로가 컴파일에서 빠짐 — 요청은 등록 안 된 번호로 버려진다(_packetErrors). 와이어 정의(Protocol.h)는 남는다
//   기본값이 전투를 따르는 까닭: 결투의 몸은 공격 흐름의 막타 처리(CCombatSystem::ApplyHit)다. 전투를 끄면 같이 꺼져 아래 #error 를 안 만난다
#ifndef USE_DUEL
#define USE_DUEL USE_COMBAT
#endif
#if USE_DUEL && !USE_COMBAT
	#error "USE_DUEL requires USE_COMBAT=1 (결투의 몸은 공격 흐름의 막타 처리다)"
#endif

// 틱 주기 — 서버 시간의 단위. 시간을 「틱 수」로 재는 설계(09-23)라 모든 시간 상수의 분모다.
//   여기 한 곳에만 둔다 — 전투·몬스터 AI·땅 아이템처럼 게임 서버 헤더를 못 보는 층도 이 파일은 가장 먼저 읽는다.
//   초 단위 상수는 숫자를 베끼지 말고 `초 × FRAME_PER_SEC` 로 유도할 것(25 가 흩어져 있으면 주기를 바꿀 때 한쪽만 바뀐다).
//   INI 로 빼지 않는다(10-08 결정) — 실행 시 값이 되면 아래 층의 constexpr 이 전부 변수가 되고, 운영 중 바꿀 일이 없다.
constexpr int FRAME_PER_SEC     = 25;
constexpr int FRAME_INTERVAL_MS = 1000 / FRAME_PER_SEC;   // 40ms
