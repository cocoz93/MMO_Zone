// ==========================================================================
// CGameServer — 서버 메인 컨트롤러: 조립 · 수명 · 게임 루프 · 이벤트 분기 (게임 서버 나누기 14 단계 뒤 — 컨텐츠는 전부 모듈에 있다)
//
// [책임]
//  - 서버 모드에 따라 에코 테스트 / MMO 게임 서버 동작 결정
//  - 조립 — 모듈과 규칙 시스템(스탯 · 지속 효과 · 아이템 · 공격 · 스킬 · 파티)을 멤버로 들고 참조로 잇는다. 선언 순서 = 세우는 순서
//  - 수명 — Init(분기 표 · 네트워크 · 맵 등록 · 세션 칸 · 대기표 · 시야 버퍼) · Start(네트워크 · 게임 루프 스레드) · Stop(루프 → 최종 저장 → 네트워크 → 남은 플레이어)
//  - 게임 루프 스레드 소유 (고정 프레임 Tick) — 모듈·시스템의 틱을 정한 차례로 한 줄씩 부른다(차례가 바뀌면 같은 틱 안 「먼저 일어난 일」이 바뀐다)
//  - 네트워크 이벤트를 꺼내 분기 — 접속(CEntryHandler) · 끊김(플레이어가 있으면 배치의 떠나보내기 · 없으면 대기표) ·
//    받은 패킷(분기 표 _routes 에서 최소 크기 검사 → 처리기. 처리기는 모듈이 자기 줄을 등록한다)
//  - 생애 알림 나눠 부르기 — 존에서 빠짐 · 떠남(IPlacementEvents) · 존 지우기 직전(OnErasingZone).
//    틱 너머 목록이 여러 모듈·시스템에 흩어져 있어, 한 클래스가 받으면 그 클래스가 남의 목록을 알게 된다 — 그래서 조립하는 쪽이 받아 차례대로 부른다
//
// [모듈] 멤버 이름(헤더) — 기반 여섯과 컨텐츠 열셋. 존·맵은 맵 관리자(_mapManager)가 든다
//  기반: _sessionHub(세션 칸 · 보내기) · _selfNotifier(본인 알림) · _sightBroadcaster(시야 방송) · _statSync(스탯 알림 — USE_COMBAT) ·
//        _characterStore(저장·불러오기 — USE_DB_WORKER) · _placement(존에 넣기·옮기기·빼기 · 도착 차례)
//  컨텐츠: _entryHandler(입장·존 이동) · _moveHandler(이동) · _combatHandler(전투 — USE_COMBAT) · _monsterHandler(몬스터 — USE_MONSTER) ·
//          _rewardHandler(처치 보상 — USE_COMBAT && USE_MONSTER) · _itemHandler(가방·땅 — USE_INVENTORY) · _partyHandler(파티·방 — USE_PARTY) · _chatHandler(채팅·운영) ·
//          _commandHandler(채팅 명령 — 토글 없음 · 명령 줄만 토글) · _npcHandler(NPC — 토글 없음) · _shopHandler(상점 — USE_SHOP) · _storageHandler(창고 — USE_STORAGE) · _tradeHandler(거래 — USE_TRADE) ·
//          _mailHandler(우편 — USE_MAIL) · _whisperHandler(귓속말 — 토글 없음 · 이름 찾기는 월드 서버) · _friendHandler(친구 목록 — USE_FRIEND · 접속 여부는 월드 서버) ·
//          _duelHandler(1:1 결투 — USE_DUEL · 바닥 멈춤은 공격 흐름 ApplyHit)
//
// [모르는 것]
//  패킷 조립(PacketBuild.h · 각 모듈)과 컨텐츠 규칙. 받은 패킷의 처리기는 여기 하나도 없다.
//
// [사용 흐름]
//  1. main()에서 CGameServer 생성
//  2. LoadGameDataFiles → Init(ServerMode, ...) → 모드에 따라 내부 구성 (→ InitDB — USE_DB_WORKER)
//  3. Start() → 네트워크 시작 + (게임 모드 시 게임 루프 시작)
//  4. Stop() → 게임 루프 종료 + 네트워크 종료
// ==========================================================================
#pragma once

#include <Identity/GameIds.h>
#include <cstdint>
#include <string>    // LoadGameDataFiles 의 경로
#include <thread>
#include <atomic>
#include <memory>
#include <queue>
// <cassert> · <vector> · <unordered_set> · <unordered_map> 은 이 헤더에서 쓰임이 0 이라 뺐다(게임 서버 나누기 14 단계)

#include "NetIoModel.h"   // 컴파일타임 I/O 모델 별칭 (IOCP/epoll) — IOCPServer.h를 여기서 흡수
#include <Protocol/Protocol.h>   // 게임 패킷 정의 — 전에는 IOCPServer.h를 통해 딸려왔다
#include "BuildConfig.h"   // USE_COMBAT 등 실험·컨텐츠 토글 — 간접 포함에 기대지 않고 직접 읽는다
#include "CombatTime.h"
#include "MapManager.h"
#include "Zone.h"          // 존 — 존 이동·존 틱에 쓴다(그 알림 IZoneEvents 는 CSightBroadcaster 가 구현한다 — SightBroadcaster.h)
#include "Player.h"
#include "CombatSystem.h"  // 공격 흐름 — 멤버로 든다(그 알림 ICombatEvents 는 CCombatHandler 가 구현한다 — CombatHandler.h)
#include "StatSystem.h"    // 스탯·레벨 규칙 — 멤버로 들고 부른다
#include "BuffSystem.h"    // 지속 효과 규칙 — 멤버로 들고 부른다(그 알림 IBuffEvents 는 CCombatHandler 가 구현한다)
#include "ItemSystem.h"    // 아이템 쓰기·장착 규칙 — 멤버로 들고 부른다
#include "SkillSystem.h"   // 스킬 규칙 — 멤버로 든다(그 알림 ISkillEvents 는 CCombatHandler 가 구현한다)
#include "ShopSystem.h"    // 사고팔기 규칙(USE_SHOP) — 멤버로 들고 CShopHandler 에 넘긴다
#include "StorageSystem.h" // 창고 규칙(USE_STORAGE) — 멤버로 들고 CStorageHandler 에 넘긴다
#include "EnhanceSystem.h" // 장비 강화 규칙(USE_ENHANCE) — 멤버로 들고 CEnhanceHandler 에 넘긴다
#include "MonitorManager.h"
#include "GameMonitor.h"   // 게임 컨텐츠 지표 — 코어(CMonitorManager)와 별개 객체
#include "ServerMode.h"     // 서버 동작 모드 — 에코 둘 · 게임 서버
#include "GameDataFiles.h"  // 기획 데이터 파일(맵·레벨·아이템·몬스터·스폰 구역·드랍 표)
#include "DB/DBWorker.h"
#include "PacketRoutes.h"  // 받은 패킷의 분기 표(번호 → 최소 크기 · 처리기) — 게임 서버 나누기 0-④
#include "SessionHub.h"    // 세션 칸 · 플레이어 찾기 · 보내기 · 액터 번호 발급 — 게임 서버 나누기 1 단계(B1)
#include "SelfNotifier.h"  // 본인 알림(내 상태 패킷을 나에게만) — 게임 서버 나누기 2 단계(B5)
#include "SightBroadcaster.h" // 시야 방송(섹터 바뀜 · 주변 방송 · 송신 묶음 · 존 알림) — 게임 서버 나누기 3 단계(B2)
#include "StatSync.h"         // 스탯 알림(바뀐 사람 표시 → 틱 끝 한 번 — USE_COMBAT · IStatEvents 구현) — warrior-skills-plan 1단계
#include "CharacterStore.h"   // 캐릭터 저장소(DB 워커 · 저장 계기 넷과 묶음 · 불러오기 — USE_DB_WORKER) — 게임 서버 나누기 4 단계(B3)
#include "MailSystem.h"       // 우편 규칙(판정 · 사람별 우편 상태 전이 · 운영 값 MailRules — USE_MAIL) — mail-plan.md 3단계
#include "MailHandler.h"      // 우편(우편 요청 · 저장소의 우편 회신 · 결과 패킷 · 입장 때 수 — USE_MAIL) — mail-plan.md
#include "AccountMailClient.h" // 계정 우편 요청(월드 서버를 거쳐 계정 서버로 · 응답 대기 — USE_MAIL) — mail-plan.md 7단계
#include "PlayerPlacement.h"  // 배치(존에 넣기·옮기기·빼기·떠나보내기 · 도착 차례) — 게임 서버 나누기 5 단계(B4)
#include "ItemHandler.h"      // 가방·땅(물약 · 장착 · 줍기 · 땅 아이템 알림 — USE_INVENTORY) — 게임 서버 나누기 6 단계(C6)
#include "PartyHandler.h"     // 파티·방(파티 요청 · 파티 알림 · 방 입장·거절 · 다시 들어가기 잠금 — USE_PARTY) — 게임 서버 나누기 7 단계(C7)
#include "RewardHandler.h"    // 처치 보상(몬스터 경험치 · 드랍 굴림 · 방 보상 — USE_COMBAT && USE_MONSTER) — 게임 서버 나누기 8 단계(C5)
#include "CombatHandler.h"    // 전투(공격·스킬 요청 · 공격·시전·효과 알림 · 부활 대기열 — USE_COMBAT) — 게임 서버 나누기 9 단계(C3)
#include "MonsterHandler.h"   // 몬스터(몬스터 틱 · 등장·사라짐 알림 · 번호 발급 — USE_MONSTER) — 게임 서버 나누기 10 단계(C4)
#include "NpcHandler.h"       // NPC(NPC 틱 · 등장 알림 · 번호 발급 — 토글 없음) — NPC·상점 플랜 4판(C9)
#include "ShopHandler.h"      // 상점(사기·팔기 요청 · NPC 찾기 · 거절 패킷 — USE_SHOP) — NPC·상점 플랜 4판(C10)
#include "StorageHandler.h"   // 창고(열기 · 맡기기 · 찾기 요청 · 창고 목록 · 거절 패킷 — USE_STORAGE) — phase2-c3-storage-design.md
#include "EnhanceHandler.h"   // 장비 강화(요청 · 결과 패킷 — USE_ENHANCE) — 12-16 장비 강화 설계
#include "QuestSystem.h"      // 퀘스트 규칙(USE_QUEST) — 멤버로 들고 CQuestHandler 에 넘긴다
#include "QuestHandler.h"     // 퀘스트 진행 내보내기 · 처치 세기 받기(USE_QUEST) — 퀘스트 플랜 조각 4
#include "TradeHandler.h"     // 거래(거래 요청 여섯 · 거래 알림 · 짝 저장 — USE_TRADE) — trade-plan.md
#include "DuelHandler.h"      // 1:1 결투(결투 요청 둘 · 결투 알림 · 규칙 CDuelSystem — USE_DUEL) — 12-16 결투 설계
#include "MoveHandler.h"      // 이동(이동 시작·멈춤 요청 · 좌표 수용 예산 — 토글 없음) — 게임 서버 나누기 11 단계(C2)
#include "ChannelListFlow.h"  // 채널 목록 — 월드 서버에 채널 줄 알리기 · 목록 요청 답하기
#include "ChannelMoveFlow.h"  // 다른 존 서버로 채널 바꾸기
#include "ZoneLink.h"         // 캐릭터 서버 연결 — 입장 예고 · 입장 퇴장 알림
#include "WorldLink.h"        // 월드 서버 연결
#include "EntryHandler.h"     // 입장·존 이동 요청(접속 · 대기표 · 불러온 캐릭터 세우기 · 중복 접속 · 포털) — 게임 서버 나누기 12 단계(C1)
#include "JobHandler.h"       // 직업 고르기 — 토글 없음
#include "CommandHandler.h"   // 채팅 명령(명령 표 · 운영자 권한 · /item · /gm · /die — 명령 줄만 토글) — 10-26 CChatHandler 에서 떼어 냄
#include "ChatHandler.h"      // 채팅·운영(채팅 · '/' 채팅 넘기기) — 게임 서버 나누기 13 단계(C8)
#include "WhisperHandler.h"   // 귓속말 — 이름 찾기는 월드 서버(CWhisperRelay)
#include "FriendHandler.h"    // 친구 목록(USE_FRIEND) — 접속 여부 · 알림은 월드 서버(CFriendRelay · FriendWatch.h)

class CSerialBuffer;

// 알림 통로 하나 — 꽂는 것은 이 클래스 자신뿐이라 비공개 상속.
//   IPlacementEvents  = 배치(CPlayerPlacement)의 알림 둘(존에서 빠짐 · 떠남 — 틱 너머 목록 정리) · 토글 없이 늘 있다.
//   다른 알림(존 · 땅 아이템 · 파티 · 전투 · 몬스터 · 불러오기 결과)은 그것을 받는 모듈이 구현한다.
class CGameServer
    : private IPlacementEvents
{
public:
    CGameServer(CMonitorManager& monitor, CGameMonitor& gameMonitor);
    ~CGameServer();

    // 에코 테스트 모드 초기화
    bool Init(ServerMode mode, int port, int maxClients);

    // 게임 서버 모드 초기화 (맵 설정 배열)
    bool Init(ServerMode mode, int port, int maxClients,
              const MapConfig* maps, int32_t mapCount, int workerThreads = 0, int sendWorkers = 0,
              int rioWorkers = 0, int completionBatch = 0, int sendDepth = 1);

    // DB 저장 파이프라인 초기화 (USE_DB_WORKER=0이면 no-op). Start() 전에 호출. 몸은 캐릭터 저장소(CCharacterStore::Init).
    bool InitDB(const DBConfig& dbConfig, int savePeriodSec, int retrySec, int reconnectMinSec, int workerCount, int queueMax, ZoneServerId zoneServerId);

    // 이벤트 큐 과부하 시 신규 accept 차단 임계 (0=끄기). Init() 뒤, Start() 전에 호출.
    void SetEventQueueAcceptLimit(int limit)
    {
        if (_network)
            _network->SetEventQueueAcceptLimit(limit);
    }

    // 입장 규칙 — ServerConfig [Zone]. Start() 전에 호출.
    void SetEnterRules(int enterCodeTtlSec, bool allowDevEnter, bool allowDevAdmin)
    {
        _enterGate.SetTtlSec(enterCodeTtlSec);
        _entryHandler.SetAllowDevEnter(allowDevEnter);
        _commandHandler.SetAllowDevAdmin(allowDevAdmin);
    }

    // 서버 간 연결 — Init 뒤 · Start() 전. 웹 정원은 세션 표 크기(정원 + 여유)와 다른 값이라 따로 건다.
    void SetUntaggedSessionLimit(int limit)
    {
        if (_network)
            _network->SetUntaggedSessionLimit(limit);
    }
    bool ConfigureZoneLink(const CZoneLink::Config& config) { return _zoneLink.Configure(config); }
    bool ConfigureWorldLink(const CWorldLink::Config& config) { return _worldLink.Configure(config); }
    void ConfigureChannels(int zoneServerId, int channelBlock)
    {
        _channelListFlow.Configure(zoneServerId, channelBlock);
#if USE_PARTY
        _partyHandler.Configure(zoneServerId, channelBlock);
#endif
#if USE_DB_WORKER
        _channelMoveFlow.Configure(zoneServerId, channelBlock);
#endif
    }
    void SetLinkReplyTimeoutSec(int replyTimeoutSec)
    {
        _linkRequests.SetTimeoutSec(replyTimeoutSec);
#if USE_DB_WORKER
        _channelMoveFlow.SetTimeoutSec(replyTimeoutSec);
#endif
    }
    void WriteLinkMetrics(std::ostringstream& ss) const   // 지표 스레드 — 꺼져 있으면 줄이 없다
    {
        CLinkConnector::WriteMetrics(ss, { _zoneLink.Connector(), _worldLink.Connector() });
        _linkRequests.WriteMetrics(ss);
        _whisperHandler.WriteMetrics(ss);
#if USE_FRIEND
        _friendHandler.WriteMetrics(ss);
#endif
    }

    // 플레이어 이동 속도(칸/초) — 0 이면 지금까지의 동작(25~50 무작위). ServerConfig [Game] 참조.
    //   Start() 전에 호출. 새로 만드는 캐릭터부터 적용된다. 몬스터 속도는 몬스터 표(MonsterTable.csv)에 있다.
    void SetPlayerSpeed(int playerSpeed)
    {
        _entryHandler.SetPlayerSpeed(playerSpeed);   // 새로 만드는 캐릭터에 쓰는 값이라 CEntryHandler 가 든다(게임 서버 나누기 12 단계)
    }

#if USE_MAIL
    // 우편 운영 값(수수료 · 기한 · 받는 사람 상한) — ServerConfig [Mail]. Start() 전에 호출
    void ConfigureMail(const MailRules& rules) { _mailSystem.Configure(rules); }
#endif

    // 기획 데이터 파일(맵 표·레벨 표·아이템 표·몬스터 표·스폰 구역 표·드랍 표)을 읽는다 — 기동 때 한 번, 세계(맵·존)를 만드는 Init "앞"에서 부른다.
    //   표는 존이 생기기 전에 서 있어야 한다(Init 의 맵 등록이 기본 채널을 만든다 — 10-08).
    //   실패하면 false 이고 main 이 서버를 안 띄운다. dir 은 끝에 경로 구분자가 붙은 디렉토리.
    //   표 밖 사실과의 대조도 여기서 — 몬스터 속도는 AI 판단 주기의 상한(MonsterAI::MAX_SPEED)과 견준다.
    //   스폰 구역과 맵 크기의 대조는 표끼리라 읽을 때 끝난다(CSpawnRegionTable::Load). 10-09 전에는 맵 크기가 INI 에 있어 여기서 INI 맵 설정을 받아 대조했다.
    bool LoadGameDataFiles(const std::string& dir);

    // 읽은 기획 데이터 — main 이 맵 표의 줄과 INI 운영 값을 엮어 맵 설정(MapConfig)을 만들 때 읽는다.
    const CGameDataFiles& GameData() const { return _gameDataFiles; }

    // 서버 시작/종료
    bool Start();
    void Stop();

private:
    // 게임 루프 (별도 스레드, GameServer 모드 전용)
    void GameLoopThread();

    // NetworkEvent 디스패치
    void ProcessNetworkEvents();
    void OnDisconnected(SessionId sessionId);
    void OnReceived(SessionId sessionId, CSerialBuffer* pMsg);

    // 「존에서 빠짐 · 떠남」 알림 (IPlacementEvents) — CPlayerPlacement 가 떠나보내기·놓기 안에서 부른다. 뜻은 PlayerPlacement.h.
    void OnLeavingZone(CCharacter* player) override;   // 부활 대기열에서 빼기 (전투)
    void OnLeavingGame(CPlayer* player) override;      // 부활 대기열 · 지속 효과 목록 · 파티원·요청 표에서 빼기 (전투 · 파티)

    // 「존 지우기 직전」 알림 — 빈 방 정리(CMapManager::CloseEmptyRooms) · 일반 맵 빈 채널 정리(CloseIdleChannels)가 지울 존마다 부른다. 계약은 MapManager.h.
    void OnErasingZone(CZone* zone);                   // 땅 아이템 세기 · 지속 효과 목록에서 빼기 · 방 닫힘 / 채널 닫힘 세기 (땅 · 전투 · 파티)

    // 받은 패킷의 분기 표를 채운다 — 패킷 번호마다 최소 크기와 처리기 한 줄(전에는 크기 표 GetExpectedSize 와 분기 switch 가 따로였다).
    //   Init 이 맨 앞에서 부른다. 등록이 실패하면(범위 밖 · 두 번 등록) false — 기동 거절.
    bool RegisterRoutes();

private:
    ServerMode _mode;

    CPacketRoutes _routes;   // 받은 패킷의 분기 표 — RegisterRoutes 가 채우고 OnReceived 가 찾는다

    CMonitorManager& _monitor;       // 코어 지표 — 배치 송신 경로에서 코어 대신 세는 자리가 있어 게임도 참조한다
    CGameMonitor&    _gameMonitor;   // 게임 컨텐츠 지표 (전투)
    std::unique_ptr<NetIoModel> _network;

    // 세션 칸 · 플레이어 찾기 · 보내기 · 액터 번호 발급 — 플레이어의 주인이 이 안의 칸이다(SessionHub.h).
    //   ★ _monitor 보다 뒤에 선언 — 그 참조를 받는다(멤버는 선언 순서로 세워진다). 네트워크는 Init 에서 포인터로 넘긴다.
    CSessionHub _sessionHub{ _monitor };

    // 기획 데이터 — 기동 때 한 번 읽고 그 뒤로는 읽기만 한다(게임 스레드가 매 전투·명령에서 본다).
    //   ★ _mapManager 보다 앞에 선언 — 맵 관리자가 이것을 받아 존에 건넨다(멤버는 선언 순서로 세워진다).
    CGameDataFiles _gameDataFiles;
    CMapManager _mapManager{ _gameDataFiles };

    std::thread _gameThread;
    std::atomic<bool> _running;
    // 틱 주기(FRAME_PER_SEC · FRAME_INTERVAL_MS)는 BuildConfig.h — 아래 층 헤더도 같이 쓰는 단위라 여기 두지 않는다.
    static constexpr int CLEANUP_INTERVAL_FRAMES = 30 * FRAME_PER_SEC;  // 30초마다 빈 존 정리 — 빈 방은 바로 · 일반 맵 빈 채널은 유예(ChannelIdleCloseSec)를 이 주기로 확인

#if USE_COMBAT
    // 스탯·레벨 규칙 — 표(_gameDataFiles)를 참조한다.
    //   ★ _gameDataFiles·_gameMonitor 보다 뒤에 선언해야 한다(멤버는 선언 순서로 세워진다 — _combatSystem 주석과 같은 까닭).
    //   알림 받는 _statSync 는 뒤에 선언된다(그 클래스가 본인 알림·시야 방송의 참조를 받는다) — 참조를 묶기만 하고 생성 중엔 안 부른다.
    CStatSystem _statSystem{ _gameDataFiles, _gameMonitor, _statSync };

    // 지속 효과 규칙 — 알림은 CCombatHandler(_combatHandler · IBuffEvents)로 간다. 바뀌면 _statSystem 으로 스탯을 다시 세운다(그래서 그 뒤에 선언).
    //   거는 쪽은 _skillSystem(아래 — 그 참조를 받으므로 이보다 뒤) · 아이템이 걸게 되면 _itemSystem 도 받는다.
    //   알림 받는 _combatHandler 는 한참 뒤에 선언된다(그 클래스가 이 규칙의 참조를 받는다) — 참조를 묶기만 하고 생성 중엔 안 부른다.
    CBuffSystem _buffSystem{ _gameDataFiles, _gameMonitor, _statSystem, _combatHandler };
#endif

#if USE_INVENTORY
    // 아이템 쓰기·장착 규칙 — 장착 뒤 공격력은 _statSystem 으로 세운다(그래서 그 뒤에 선언).
    CItemSystem _itemSystem{ _gameDataFiles, _gameMonitor, _statSystem };
#endif

#if USE_SHOP
    // 사고팔기 규칙 — 표(아이템 · 상점)를 참조하고 지표를 센다. 부르는 쪽은 CShopHandler(_shopHandler).
    //   ★ _gameDataFiles·_gameMonitor 보다 뒤에 선언해야 한다(멤버는 선언 순서로 세워진다 — _combatSystem 주석과 같은 까닭).
    CShopSystem _shopSystem{ _gameDataFiles, _gameMonitor };
#endif

#if USE_STORAGE
    // 창고 규칙 — 아이템 표를 참조하고 지표를 센다. 부르는 쪽은 CStorageHandler(_storageHandler).
    //   ★ _gameDataFiles·_gameMonitor 보다 뒤에 선언해야 한다(_shopSystem 과 같은 까닭).
    CStorageSystem _storageSystem{ _gameDataFiles, _gameMonitor };
#endif

#if USE_ENHANCE
    // 장비 강화 규칙 — 강화 표 · 아이템 표를 참조하고 지표를 센다. 끼운 무기가 강화되면 _statSystem 으로 스탯을 다시 세운다. 부르는 쪽은 CEnhanceHandler(_enhanceHandler).
    //   ★ _gameDataFiles · _gameMonitor · _statSystem 보다 뒤에 선언해야 한다(_storageSystem 과 같은 까닭).
    CEnhanceSystem _enhanceSystem{ _gameDataFiles, _gameMonitor, _statSystem };
#endif

    // 프레임 진입 시점 이벤트를 스왑해 받는 로컬 큐 (멤버 재사용 → deque 블록 보존으로 매 프레임 재할당 방지)
    std::queue<NetworkEvent> _localEvents;
    int _cleanupFrameCount = 0;
    uint64_t _frameCount = 0;   // 단조 증가 프레임 번호 (이동 예산의 경과 시간 산출용)

    CombatTime _combatTime;   // 버프·스킬 쿨타임 판정과 저장이 같은 틱 시작 시각을 쓴다.

    // 본인 알림 — 그 사람 자신의 상태를 그 사람에게만(SelfNotifier.h).
    //   ★ _sessionHub · _gameMonitor · _gameDataFiles · _combatTime 보다 뒤에 선언 — 그 참조를 받는다(멤버는 선언 순서로 세워진다).
    CSelfNotifier _selfNotifier{ _sessionHub, _gameMonitor, _gameDataFiles, _combatTime.nowMs };

    // 시야 방송 — 섹터 바뀜 · 주변 방송 · 틱 지연 송신 묶음 · 땅 아이템 보이기 · 존 알림(IZoneEvents — 존 틱·몬스터 묶음에 이것을 넘긴다)
    //   (SightBroadcaster.h). 주기 동기화 세기 · 프레임 재사용 버퍼 셋 · 섹터 아웃박스 · 방송 계측 다섯이 이 안에 있다.
    //   ★ _sessionHub · _mapManager · _monitor · _gameMonitor 보다 뒤에 선언 — 그 참조를 받는다(멤버는 선언 순서로 세워진다).
    CSightBroadcaster _sightBroadcaster{ _sessionHub, _mapManager, _monitor, _gameMonitor };

#if USE_COMBAT
    // 스탯 알림 — 바뀐 사람을 표시해 두고 틱 끝(게임 루프 3-4)에 한 번 보낸다(StatSync.h). 표시는 _statSystem(IStatEvents) · 물약 · 스킬 비용.
    //   ★ _selfNotifier · _sightBroadcaster · _mapManager 보다 뒤에 선언 — 그 참조를 받는다. 부르는 쪽(_placement = 지우기 · _itemHandler · _combatHandler = 표시)은 이 뒤다.
    CStatSync _statSync{ _selfNotifier, _sightBroadcaster, _mapManager };
#endif

#if USE_DB_WORKER
    // 캐릭터 저장소 — DB 워커의 주인 · 저장 계기 넷과 묶음 · 불러오기 요청과 회신 꺼내기(CharacterStore.h). 불러오기 결과는 CEntryHandler(_entryHandler · ICharacterLoadEvents)로 간다.
    //   ★ _sessionHub · _gameMonitor · _gameDataFiles · _buffSystem · _combatTime 보다 뒤에 선언 — 그 참조를 받는다(멤버는 선언 순서로 세워진다).
    //     _entryHandler 는 한참 뒤에 선언된다 — 참조만 넘긴다(생성 중엔 부르지 않는다 — 규칙 셋이 CCombatHandler 를 받는 것과 같은 규칙).
    //     우편 회신은 _mailHandler(IMailStoreEvents)로 간다 — 그것도 한참 뒤에 선언된다(_entryHandler 와 같이 참조만 넘긴다 · 우편 3단계).
    CCharacterStore _characterStore{ _sessionHub, _gameMonitor, _gameDataFiles,
#if USE_COMBAT
                                     _buffSystem,
#endif
                                     _combatTime, _entryHandler
#if USE_MAIL
                                     , _mailHandler
#endif
#if USE_FRIEND
                                     , _friendHandler   // 친구 회신(IFriendStoreEvents) — 한참 뒤에 선언된다(참조만 넘긴다 · 우편과 같은 꼴)
#endif
                                     };
#endif

    // 배치 — 존에 넣기·옮기기·빼기·떠나보내기 · 도착 차례(PlayerPlacement.h). 틱 너머 목록 정리는 이 클래스(IPlacementEvents)로 알려 온다.
    //   ★ _sessionHub · _selfNotifier · _sightBroadcaster · _statSync · _characterStore · _mapManager · _gameMonitor 보다 뒤에 선언 — 그 참조를 받는다.
    //     *this 는 참조만 넘긴다(생성 중엔 부르지 않는다).
    CPlayerPlacement _placement{ _sessionHub, _selfNotifier, _sightBroadcaster,
#if USE_COMBAT
                                 _statSync,
#endif
#if USE_DB_WORKER
                                 _characterStore,
#endif
                                 _mapManager, _gameMonitor, *this };

#if USE_INVENTORY
    // 가방·땅 — 물약·장착·줍기 요청 · 바뀐 칸 내보내기 · 땅 아이템 알림(IGroundItemEvents) · 수명 훑기(ItemHandler.h).
    //   ★ _sessionHub · _selfNotifier · _sightBroadcaster · _statSync · _characterStore · _itemSystem · _mapManager · _gameMonitor · _gameDataFiles · _frameCount
    //     보다 뒤에 선언 — 그 참조를 받는다(멤버는 선언 순서로 세워진다).
    CItemHandler _itemHandler{ _sessionHub, _selfNotifier, _sightBroadcaster, _statSync,
#if USE_DB_WORKER
                               _characterStore,
#endif
                               _itemSystem, _mapManager, _gameMonitor, _gameDataFiles, _frameCount };
#endif

#if USE_SHOP
    // 상점 — 사기·팔기 요청 · NPC 찾기 · 결과 내보내기(성공 = CItemHandler 의 FlushInventory · 거절 = S2C_SHOP_FAIL)(ShopHandler.h).
    //   ★ _sessionHub · _itemHandler · _shopSystem · _mapManager 보다 뒤에 선언 — 그 참조를 받는다(멤버는 선언 순서로 세워진다).
    CShopHandler _shopHandler{ _sessionHub, _itemHandler, _shopSystem, _mapManager };
#endif

#if USE_STORAGE
    // 창고 — 열기 · 맡기기 · 찾기 요청 · NPC 찾기 · 결과 내보내기(목록 = S2C_STORAGE_LIST · 성공 = CItemHandler 의 FlushInventory · 거절 = S2C_STORAGE_FAIL)(StorageHandler.h).
    //   ★ _sessionHub · _itemHandler · _storageSystem · _mapManager 보다 뒤에 선언 — 그 참조를 받는다(멤버는 선언 순서로 세워진다).
    CStorageHandler _storageHandler{ _sessionHub, _itemHandler, _storageSystem, _mapManager };
#endif

#if USE_ENHANCE
    // 장비 강화 — 요청 · NPC 찾기 · 결과 내보내기(돈을 냈으면 CItemHandler 의 FlushInventory 뒤 결과 · 거절은 결과 한 장)(EnhanceHandler.h).
    //   ★ _sessionHub · _itemHandler · _enhanceSystem · _mapManager 보다 뒤에 선언 — 그 참조를 받는다(멤버는 선언 순서로 세워진다).
    CEnhanceHandler _enhanceHandler{ _sessionHub, _itemHandler, _enhanceSystem, _mapManager };
#endif

#if USE_QUEST
    // 퀘스트 — 규칙(받기 · 세기 · 완료 · 포기 · 지표 · QuestSystem.h)과 요청 셋 · 진행 내보내기 · 처치 세기 받기(QuestHandler.h).
    //   ★ _gameDataFiles · _statSystem · _gameMonitor · _sessionHub · _selfNotifier · _itemHandler · _characterStore · _mapManager · _frameCount 보다 뒤,
    //     이것의 참조를 받는 _rewardHandler 보다 앞에 선언(멤버는 선언 순서로 세워진다).
    CQuestSystem  _questSystem{ _gameDataFiles, _statSystem, _gameMonitor };
    CQuestHandler _questHandler{ _sessionHub, _selfNotifier, _itemHandler,
#if USE_DB_WORKER
                                 _characterStore,
#endif
                                 _questSystem, _mapManager, _frameCount };
#endif

#if USE_TRADE
    // 거래 — 거래 요청 · 거래 알림(ITradeEvents) · 맞바꾼 뒤 짝 저장·가방 내보내기(TradeHandler.h).
    //   ★ _sessionHub · _itemHandler · _characterStore · _mapManager · _gameMonitor · _frameCount 보다 뒤에 선언 — 그 참조를 받는다.
    //   _tradeSystem 만 거꾸로 이 뒤다 — 그 알림 받는 쪽이 이 클래스라 이것이 먼저 세워져야 한다(파티와 같은 꼴).
    CTradeHandler _tradeHandler{ _sessionHub, _itemHandler,
#if USE_DB_WORKER
                                 _characterStore,
#endif
                                 _tradeSystem, _mapManager, _gameMonitor, _frameCount };

    // 거래 규칙 — 신청 표 · 거래창 · 맞바꾸기. 신청·거래창의 주소를 틱 너머로 들므로 「존에서 빠짐」(OnLeavingZone)과 「떠남」(OnLeavingGame)이 지운다.
    //   ★ _gameDataFiles · _gameMonitor · _tradeHandler 보다 뒤에 선언해야 한다.
    CTradeSystem _tradeSystem{ _gameDataFiles, _gameMonitor, _tradeHandler };
#endif

#if USE_DUEL
    // 결투 — 결투 요청 · 결투 알림(IDuelEvents)(DuelHandler.h).
    //   ★ _sessionHub · _mapManager · _gameMonitor · _frameCount 보다 뒤에 선언 — 그 참조를 받는다.
    //   _duelSystem 만 거꾸로 이 뒤다 — 그 알림 받는 쪽이 이 클래스라 이것이 먼저 세워져야 한다(거래와 같은 꼴).
    CDuelHandler _duelHandler{ _sessionHub, _duelSystem, _mapManager, _gameMonitor, _frameCount };

    // 결투 규칙 — 신청 표 · 결투 목록. 신청 · 결투의 주소를 틱 너머로 들므로 「존에서 빠짐」(OnLeavingZone)과 「떠남」(OnLeavingGame)이 지운다.
    //   ★ _gameMonitor · _duelHandler 보다 뒤, 이것을 빌리는 _combatSystem 보다 앞에 선언해야 한다.
    CDuelSystem _duelSystem{ _gameMonitor, _duelHandler };
#endif

#if USE_COMBAT
    // 공격 후보 버퍼는 두지 않는다 — 사거리가 걸치는 섹터의 주민 목록을 참조로 훑어 복사가 없다.
    //   (처음엔 GetAroundPlayers 의 전신이 벡터를 요구해 _attackTargetBuffer 를 뒀었다)

    // 공격 흐름 — 알림은 CCombatHandler(_combatHandler · ICombatEvents)로 간다.
    //   ★ _gameMonitor 보다 뒤에 선언해야 한다 — 멤버는 선언 순서로 세워지므로, 앞에 두면 아직 안 묶인 참조를 넘긴다.
    //   알림 받는 _combatHandler 는 거꾸로 이 뒤다(그 클래스가 이 규칙의 참조를 받는다) — 참조를 묶기만 하고 생성 중엔 안 부른다.
    //   결투 규칙(_duelSystem — USE_DUEL)은 이 앞이다 — 바닥에서 멈춘 직후 그것을 부른다.
#if USE_DUEL
    CCombatSystem _combatSystem{ _gameMonitor, _combatHandler, _duelSystem };
#else
    CCombatSystem _combatSystem{ _gameMonitor, _combatHandler };
#endif
#endif

#if USE_SKILL
    // 스킬 규칙 — 알림은 CCombatHandler(_combatHandler · ISkillEvents)로 간다.
    //   ★ _combatSystem·_buffSystem 뒤에 선언해야 한다 — 그 참조(대상 찾기·맞힌 뒤 처리 · 지속 효과 걸기)를 받는다. 멤버는 선언 순서로
    //     세워지므로 앞에 두면 아직 안 만들어진 객체의 참조를 넘긴다(위 _combatSystem 주석과 같은 까닭).
    CSkillSystem _skillSystem{ _gameDataFiles, _gameMonitor, _combatSystem, _buffSystem, _combatHandler, _combatTime.nowMs };
#endif

#if USE_PARTY
    // 파티·방 — 파티 요청 · 파티 알림(IPartyEvents) · 방 입장·거절 · 다시 들어가기 잠금 표(PartyHandler.h).
    //   ★ _sessionHub · _placement · _mapManager · _gameMonitor · _frameCount 보다 뒤에 선언 — 그 참조를 받는다(멤버는 선언 순서로 세워진다).
    //   _worldLink 만 거꾸로 이 뒤다 — 이 클래스는 그 참조를 묶기만 하고 생성 중엔 안 쓴다.
    CPartyHandler _partyHandler{ _sessionHub, _placement, _worldLink, _mapManager, _gameMonitor, _frameCount };

#endif

#if USE_COMBAT && USE_MONSTER
    // 처치 보상 — 몬스터 경험치 · 드랍 굴림 · 방 보상(RewardHandler.h). 처치 알림(OnDeath)이 부른다.
    //   ★ _selfNotifier · _characterStore · _itemHandler · _statSystem · _gameMonitor · _gameDataFiles · _frameCount
    //     보다 뒤에 선언 — 그 참조를 받는다(멤버는 선언 순서로 세워진다).
    CRewardHandler _rewardHandler{ _selfNotifier,
#if USE_DB_WORKER
                                   _characterStore,
#endif
#if USE_DROP
                                   _itemHandler,
#endif
#if USE_QUEST
                                   _questHandler,
#endif
                                   _statSystem, _gameMonitor, _gameDataFiles, _frameCount };
#endif

#if USE_COMBAT
    // 전투 — 공격·스킬 요청 · 공격·시전·효과 알림(ICombatEvents · ISkillEvents · IBuffEvents) · 부활 대기열(CombatHandler.h).
    //   ★ _sessionHub · _selfNotifier · _sightBroadcaster · _statSync · _placement · _rewardHandler · _combatSystem · _buffSystem · _skillSystem · _mapManager ·
    //     _gameMonitor · _frameCount 보다 뒤에 선언 — 그 참조를 받는다(멤버는 선언 순서로 세워진다).
    //     규칙 셋(_buffSystem · _combatSystem · _skillSystem)은 거꾸로 이것의 참조를 받는다 — 알림 받는 쪽이라 묶기만 하고 생성 중엔 안 부른다.
    CCombatHandler _combatHandler{ _sessionHub, _selfNotifier, _sightBroadcaster, _statSync, _placement,
#if USE_MONSTER
                                   _rewardHandler,
#endif
                                   _combatSystem, _buffSystem,
#if USE_SKILL
                                   _skillSystem,
#endif
                                   _mapManager, _gameMonitor, _frameCount };
#endif

#if USE_MONSTER
    // 몬스터 — 존마다 몬스터 틱 · 몬스터 알림(IMonsterEvents — 번호 발급 · 등장 · 사라짐)(MonsterHandler.h).
    //   ★ _sessionHub · _sightBroadcaster · _placement · _combatSystem · _buffSystem · _skillSystem · _mapManager · _gameMonitor · _frameCount
    //     보다 뒤에 선언 — 그 참조를 받는다(멤버는 선언 순서로 세워진다). 알림은 틱마다 만드는 묶음에 실려 가므로 거꾸로 묶는 쪽이 없다.
    CMonsterHandler _monsterHandler{ _sessionHub, _sightBroadcaster, _placement,
#if USE_COMBAT
                                     _combatSystem, _buffSystem,
#endif
#if USE_SKILL
                                     _skillSystem,
#endif
                                     _mapManager, _gameMonitor, _frameCount };
#endif

    // NPC — 존마다 NPC 틱(첫 틱 깔기) · NPC 알림(INpcEvents — 번호 발급 · 등장)(NpcHandler.h). 토글 없음.
    //   ★ _sessionHub · _sightBroadcaster · _mapManager · _gameMonitor 보다 뒤에 선언 — 그 참조를 받는다(멤버는 선언 순서로 세워진다).
    CNpcHandler _npcHandler{ _sessionHub, _sightBroadcaster, _mapManager, _gameMonitor };

    // 이동 — 이동 시작·멈춤 요청 · 좌표 수용 예산 · 틱 끝 거부 건수(MoveHandler.h).
    //   ★ _sightBroadcaster · _mapManager · _gameMonitor · _frameCount 보다 뒤에 선언 — 그 참조를 받는다(멤버는 선언 순서로 세워진다).
    CMoveHandler _moveHandler{ _sightBroadcaster, _mapManager, _gameMonitor, _frameCount
#if USE_SKILL
                               , _skillSystem   // 이동 시작이 외우던 주문을 끊는다(12-09) — _skillSystem 이 위에 선언돼 있다
#endif
                             };

    // 입장·존 이동 요청 — 접속 · 대기표 · 불러오기 결과(ICharacterLoadEvents) · 스폰 · 같은 캐릭터 걷어내기 · 존 이동 · 포털(EntryHandler.h).
    //   ★ _sessionHub · _placement · _characterStore · _mailHandler · _partyHandler · _statSystem · _mapManager · _gameMonitor · _gameDataFiles
    //     보다 뒤에 선언 — 그 참조를 받는다(멤버는 선언 순서로 세워진다). 저장소(_characterStore)는 거꾸로 이것의 참조를 받는다 — 묶기만 한다.
    // 직업 고르기(JobHandler.h) — ★ _selfNotifier · _sightBroadcaster · _mapManager · _statSystem · _characterStore · _gameMonitor · _gameDataFiles 보다 뒤에 선언
    CJobHandler _jobHandler{ _selfNotifier, _sightBroadcaster, _mapManager,
#if USE_COMBAT
                             _statSystem,
#endif
#if USE_DB_WORKER
                             _characterStore,
#endif
                             _gameMonitor, _gameDataFiles };

    // 입장 대기 명단 — 예고를 적는 쪽과 확인하는 쪽이 같이 본다(EnterGate.h). 게임 스레드 단독.
    CEnterGate _enterGate;

    // 캐릭터 서버 연결 — 예고를 _enterGate 에 적고, 입장 · 퇴장을 알린다. _entryHandler 보다 앞 — 그쪽이 참조를 받는다.
    CZoneLink _zoneLink{ _monitor, _enterGate, _sessionHub };
    CWorldLink _worldLink{ _monitor, _sessionHub };

    // 서버 간 요청의 응답 대기 — 시한은 main 이 ServerLink.ini 값으로 고쳐 넣는다(3 = 그 기본값)
    CLinkRequests _linkRequests{ 3 };
    CChannelListFlow _channelListFlow{ _sessionHub, _mapManager, _worldLink, _linkRequests };
#if USE_DB_WORKER
    CChannelMoveFlow _channelMoveFlow{ _sessionHub, _mapManager, _characterStore, _zoneLink, _linkRequests, _placement, _sightBroadcaster,
#if USE_TRADE
                                       _tradeSystem,
#endif
                                       _gameMonitor };
#endif

#if USE_MAIL
    // 우편 규칙 — 판정과 사람별 우편 상태 전이(MailSystem.h). 운영 값은 main 이 ConfigureMail 로 넣는다.
    //   ★ _gameDataFiles · _tradeSystem · _gameMonitor 보다 뒤에 선언 — 그 참조를 받는다(멤버는 선언 순서로 세워진다).
    CMailSystem _mailSystem{ _gameDataFiles,
#if USE_TRADE
                             _tradeSystem,
#endif
                             _gameMonitor };

    // 계정 우편 요청 — 월드 서버를 거쳐 계정 서버에 묻는다(AccountMailClient.h). 응답 대기는 채널 흐름과 같은 _linkRequests 를 쓴다.
    //   ★ _worldLink · _linkRequests 보다 뒤에 선언 — 그 참조를 받는다. 우편 처리기가 이것을 쓰므로 그보다 앞이다.
    CAccountMailClient _accountMailClient{ _worldLink, _linkRequests };

    // 우편 — 우편 요청 · 저장소의 우편 회신(IMailStoreEvents) · 결과 패킷 · 입장 때 수(MailHandler.h).
    //   ★ _sessionHub · _selfNotifier · _itemHandler · _characterStore · _mailSystem · _accountMailClient · _worldLink · _gameMonitor 보다 뒤에 선언 — 그 참조를 받는다.
    //     저장소(_characterStore)는 거꾸로 이것의 참조를 받는다 — 묶기만 한다. _entryHandler · _commandHandler(/accmail)가 이것의 참조를 받으므로 그보다 앞이다.
    CMailHandler _mailHandler{ _sessionHub, _selfNotifier, _itemHandler, _characterStore, _mailSystem, _accountMailClient, _worldLink, _gameMonitor };
#endif

#if USE_FRIEND
    // 친구 목록 — 요청 둘 · 저장소의 친구 회신(IFriendStoreEvents) · 월드 패킷 둘 · 입장 목록(FriendHandler.h · 12-16 친구 목록 설계).
    //   ★ _sessionHub · _worldLink · _characterStore 보다 뒤에 선언 — 그 참조를 받는다. 저장소는 거꾸로 이것의 참조를 받는다(묶기만 한다).
    //   _entryHandler 가 이것의 참조를 받으므로(입장 때 목록) 그보다 앞이다.
    CFriendHandler _friendHandler{ _sessionHub, _worldLink, _characterStore };
#endif

    CEntryHandler _entryHandler{ _sessionHub, _placement,
#if USE_DB_WORKER
                                 _characterStore,
#endif
#if USE_MAIL
                                 _mailHandler,
#endif
#if USE_PARTY
                                 _partyHandler,
#endif
#if USE_FRIEND
                                 _friendHandler,
#endif
#if USE_COMBAT
                                 _statSystem,
#endif
                                 _mapManager, _gameMonitor, _gameDataFiles, _enterGate, _zoneLink, _worldLink };

    // 채팅 명령 — '/' 채팅의 명령 표 · 운영자 권한 · /item(USE_INVENTORY) · /gm · /die(USE_COMBAT)(CommandHandler.h · 10-26 CChatHandler 에서 떼어 냄).
    //   ★ _sightBroadcaster · _selfNotifier · _gameMonitor · _mapManager 와 명령이 쓰는 _statSystem · _combatSystem · _frameCount · _itemHandler · _gameDataFiles ·
    //     _partyHandler · _mailHandler · _characterStore(/level) · _questHandler(/quest) · _jobHandler(/job) · _entryHandler(/goto) 보다 뒤에 선언
    //     — 그 참조를 받는다(멤버는 선언 순서로 세워진다).
    CCommandHandler _commandHandler{ _sightBroadcaster, _selfNotifier, _gameMonitor,
#if USE_COMBAT
                                     _statSystem, _combatSystem, _frameCount,
#endif
#if USE_INVENTORY
                                     _itemHandler,
#endif
#if USE_PARTY
                                     _partyHandler,
#endif
#if USE_MAIL
                                     _mailHandler,
#endif
#if USE_EXP && USE_DB_WORKER
                                     _characterStore,
#endif
#if USE_QUEST
                                     _questHandler,
#endif
                                     _jobHandler,
                                     _gameDataFiles, _entryHandler, _mapManager };

    // 채팅·운영 — 채팅 · '/' 채팅을 CCommandHandler 로 넘기기(ChatHandler.h).
    //   ★ _sightBroadcaster · _commandHandler · _mapManager 보다 뒤에 선언 — 그 참조를 받는다(멤버는 선언 순서로 세워진다).
    CChatHandler _chatHandler{ _sightBroadcaster, _commandHandler, _mapManager };

    // 귓속말 — 이름으로 한 사람에게만(WhisperHandler.h). 이름 찾기는 월드 서버가 한다
    //   ★ _sessionHub · _worldLink 보다 뒤에 선언 — 그 참조를 받는다
    CWhisperHandler _whisperHandler{ _sessionHub, _worldLink };
};
