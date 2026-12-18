#include "GameServer.h"
#include <Process/ShutdownWait.h>
#include <Deployment/Rollout.h>
#include <Protocol/UpdateWire.h>
#include <Config/LocalListener.h>
#include "Player.h"
#include "MonsterAI.h"   // USE_MONSTER — 몬스터 표 속도 대조의 상한(MAX_SPEED)
#include <Protocol/Protocol.h>
#include "SerialBuffer.h"
#include <Common/ErrorLog.h>
#include <Link/SessionTag.h>
#include "CoreAffinity.h"
#include "EchoSink.h"   // 에코 모드의 받은 것 넘길 곳
#include <chrono>
#include <cassert>  // 불변식 검증(틱 끝 이동 표시 · 받은 패킷 머리)
#include <string>

CGameServer::CGameServer(CMonitorManager& monitor, CGameMonitor& gameMonitor)
    : _mode(ServerMode::GameServer)
    , _monitor(monitor)
    , _gameMonitor(gameMonitor)
    , _running(false)
{
}

CGameServer::~CGameServer()
{
    Stop();
}

bool CGameServer::Init(ServerMode mode, int port, int maxClients)
{
    return Init(mode, port, maxClients, nullptr, 0);
}

bool CGameServer::Init(ServerMode mode, int port, int maxClients,
                        const MapConfig* maps, int32_t mapCount, int workerThreads, int sendWorkers,
                        int rioWorkers, int completionBatch, int sendDepth)
{
    _mode = mode;

    if (!RegisterRoutes())
    {
        SLOG_ERROR("[GameServer] 패킷 분기 표 등록 실패 — 표 범위 밖 번호이거나 같은 번호를 두 번 등록했다 (RegisterRoutes)");
        return false;
    }

    _network = std::make_unique<NetIoModel>(LocalListener::DefaultPort(port), maxClients, ServerModeName(_mode), _monitor,
                                            workerThreads, sendWorkers, rioWorkers, completionBatch, sendDepth);
    if (!LocalListener::AddWeb(*_network, port)) return false;

    // 모드별 네트워크 구성 — 코어는 모드를 모른다(자르기 부품 · 받은 것 넘길 곳을 여기서 골라 넘긴다)
    switch (_mode)
    {
    case ServerMode::GameCodiEchoTest:
        _network->SetFramer(std::make_unique<CBodyLengthFramer>());   // GameCodi 더미 = 몸 길이 머리(2바이트)
        _network->SetRecvSink(std::make_unique<CEchoSink>(*_network, _monitor));
        break;
    case ServerMode::NetWorkLib_EchoTest:
        _network->SetRecvSink(std::make_unique<CEchoSink>(*_network, _monitor));   // 전체 길이 머리(기본)
        break;
    case ServerMode::GameServer:
        break;   // 기본 — 전체 길이 머리 · 이벤트 큐(게임 루프가 꺼낸다)
    }

    // 게임 서버 모드일 때만 맵 등록
    if (_mode == ServerMode::GameServer)
    {
        if (maps == nullptr || mapCount <= 0)
            return false;

        for (int32_t i = 0; i < mapCount; ++i)
        {
            // 섹터 묶음이 좌표를 양자화 값(uint16)으로 실어 나른다 — 맵이 상한(POS_QUANT_MAX_MAP_SIZE)을 넘으면 좌표가
            //   조용히 깨지므로 등록 전에 막는다. 와이어 사정이라 패킷을 모르는 맵 관리자가 아니라 여기서 본다(10-06).
            if (maps[i].mapWidth > POS_QUANT_MAX_MAP_SIZE || maps[i].mapHeight > POS_QUANT_MAX_MAP_SIZE)
            {
                SLOG_ERROR("[GameServer] 맵 {} 크기 {}×{} — 와이어 좌표 눈금이 실을 수 있는 {} 이하여야 합니다 (MapTable.csv)",
                           maps[i].mapId, maps[i].mapWidth, maps[i].mapHeight, POS_QUANT_MAX_MAP_SIZE);
                return false;
            }
            if (!_mapManager.RegisterMap(maps[i]))
                return false;
        }

        // 기본 접속 맵 = 처음 등록한 맵(위 차례 = 맵 표 차례) — 맵 관리자가 든다(CMapManager::GetDefaultMapId · 게임 서버 나누기 14 단계)

        // 프레임 재사용 컨테이너 reserve (워밍업 realloc 방지)
        // 전체 서버 범위 버퍼도 maxPerChannel 기준 — 초과 시 자연 증가 후 capacity 유지
        int32_t maxPerChannel = maps[0].maxPlayersPerChannel;
        _sessionHub.Init(_network.get(), maxClients);   // 세션 칸 maxClients 개(전부 빈 칸) · 보내기에 쓸 네트워크
        _entryHandler.Init(maxClients);   // 대기표 — 위 칸과 같은 크기·같은 색인 (불변식 공유 · DB 를 켠 빌드만 잡는다 — CEntryHandler)
        _sightBroadcaster.Init(maxPerChannel, maxClients);   // 주변 9섹터 단위 버퍼 둘 · 전체 서버 dirty (이동/sync 묶음 대상)
    }

    return true;
}

bool CGameServer::LoadGameDataFiles(const std::string& dir)
{
    if (!_gameDataFiles.LoadAll(dir))
        return false;

#if USE_COMBAT
    // 버프 지표의 칸 → 버프 번호(노출 라벨) — 아래 스킬 지표와 같은 까닭·같은 때(GameMonitor.h BuffCounters).
    {
        CGameMonitor::BuffCounters& bf = _gameMonitor._buff;
        const CBuffTable& buffs = _gameDataFiles.Buffs();
        bf._buffRows = buffs.Count();   // 표 읽기가 MAX_BUFF_ROWS 를 넘지 않게 막았다(BuffTable.cpp ⑴)
        for (int32_t i = 0; i < bf._buffRows; ++i)
            bf._buffIdOf[i] = buffs.Row(i).buffId;
    }
#endif

#if USE_SKILL
    // 스킬 지표의 칸 → 스킬 번호(노출 라벨) — 칸은 표의 안쪽 순번이라 표를 읽은 뒤에야 정해진다(GameMonitor.h SkillCounters).
    //   지표 HTTP 스레드가 뜨기 전이다(main — 표 읽기 뒤에 Start) — 그 뒤로 안 바뀌어 원자 변수가 필요 없다.
    {
        CGameMonitor::SkillCounters& sk = _gameMonitor._skill;
        const CSkillTable& skills = _gameDataFiles.Skill();
        sk._skillRows = skills.Count();   // 표 읽기가 MAX_SKILL_ROWS 를 넘지 않게 막았다(SkillTable.cpp ⑴)
        for (int32_t i = 0; i < sk._skillRows; ++i)
            sk._skillIdOf[i] = skills.Row(i).skillId;
    }
#endif

#if USE_MONSTER
    // 몬스터 속도는 AI 판단 주기가 전제하는 상한 안이어야 한다 — 상한은 AI 사정이라 표만으로는 못 본다(MonsterAI.h MAX_SPEED).
    if (!_gameDataFiles.Monsters().CheckSpeed(MonsterAI::MAX_SPEED))
        return false;
    // 시야 칸도 같다 — 판단 주기·몬스터 스킬 사거리가 기본 시야(MonsterAI::SIGHT_RANGE)를 전제로 짜였다(CMonsterTable::CheckSight 주석)
    if (!_gameDataFiles.Monsters().CheckSight(MonsterAI::SIGHT_RANGE))
        return false;
#endif
    return true;
}

#ifndef MMO_ZONE_BUILD
#define MMO_ZONE_BUILD 1
#endif
bool CGameServer::Start()
{
    if (!Rollout::Start(_zoneLink.ServerId(), MMO_ZONE_BUILD)) return false;
    if (Rollout::Enabled())
    {
        // 전환 중 모든 동행 인원은 항상 열려 있는 첫 채널을 쓴다.
        // 전체 접속 정원만큼 그 채널에 들어갈 수 없는 구성은 이 모드로 기동하지 않는다.
        bool fits=true;
        _mapManager.ForEachFieldMap([&](MapId, CFieldMap& field)
        {
            if (field.GetConfig().maxPlayersPerChannel<_zoneLink.Capacity()) fits=false;
        });
        if (!fits) { SLOG_ERROR("[Rollout] insufficient base channel capacity"); return false; }
        _entryHandler.SetAllowDevEnter(false);
        _commandHandler.SetAllowDevAdmin(false);
    }
    if (!_network->Start())
        return false;

    // 게임 서버 모드일 때만 게임 루프 스레드 시작
    // 에코 테스트는 워커가 받은 것 넘길 곳(CEchoSink)에서 바로 되돌려 보낸다 — Init 이 골랐다
    if (_mode == ServerMode::GameServer)
    {
        // 내보내기 — 입장 번호를 지우고 앞 접속을 끊는다. 입장 번호를 먼저 지워야 끊긴 사이 그 번호로 못 들어온다
        _zoneLink.SetKickAccount([this](AccountId accountId)
        {
            _enterGate.RemoveAccount(accountId);
            _entryHandler.KickAccount(accountId);
        });

        _worldLink.SetCallbacks({
            [this]()
            {
                _channelListFlow.OnWorldUp();
#if USE_PARTY
                _partyHandler.OnWorldUp();
#endif
#if USE_FRIEND
                _friendHandler.OnWorldUp();     // 등록 · 명단 뒤 — 목록이 있는 사람을 RESYNC 대기열에(틱마다 나눠 보낸다)
#endif
            },
            [this]()
            {
                _channelListFlow.OnWorldDown();
#if USE_PARTY
                _partyHandler.OnWorldDown();
#endif
#if USE_FRIEND
                _friendHandler.OnWorldDown();   // 접속 여부를 「모름」으로 — 목록 한 장(UNKNOWN)
#endif
#if USE_MAIL
                _accountMailClient.OnWorldDown();
#endif
            },
            [this](const LINK_CHANNEL_LIST_ACK& head, const char* rows) { _channelListFlow.OnListAck(head, rows, CEnterGate::NowMs()); },
        });

#if USE_DB_WORKER
        _zoneLink.SetHandoffCallbacks(
            [this]() { _channelMoveFlow.OnCharacterDown(); },
            [this](const LINK_HANDOFF_ACK& ack) { _channelMoveFlow.OnHandoffAck(ack, CEnterGate::NowMs()); });
        _channelMoveFlow.SetEntry(_entryHandler);
        _characterStore.SetHandoffSaved([this](CPlayer* player, bool ok) { _channelMoveFlow.OnSaved(player, ok); });
#if USE_FRIEND
        // 채널 이동으로 내보내기 직전 — 월드에 「옮겨 가는 중」(그동안 나감 알림을 미룬다 · 친구 목록 설계 2-5)
        _channelMoveFlow.SetHandoffNotice([this](CPlayer* player, int ttlSec) { _friendHandler.OnHandoff(player, ttlSec); });
#endif
#if USE_INVENTORY && USE_DROP
        // 버리기 잠금 — 저장 확정(OK 회신)마다 그 번호가 덮는 땅 아이템을 남도 줍게(CItemHandler::RecvDiscard 가 걸었다)
        _characterStore.SetSaveConfirmed([this](CPlayer* player, uint32_t bundleNo) { _itemHandler.OnSaveConfirmed(player, bundleNo); });
#endif
#endif

        // 게임 스레드보다 먼저 — 게임 스레드가 틱마다 보는 연결 객체를 여기서 만든다. 접속이 먼저 돼도 사건은 큐에서 기다린다.
        _zoneLink.Start(*_network);
        _worldLink.Start(*_network);

        _running = true;
        _gameThread = std::thread(&CGameServer::GameLoopThread, this);
    }

    SLOG_INFO("[GameServer] Started - Mode: {}", ServerModeName(_mode));

    return true;
}

void CGameServer::Stop()
{
    _running = false;

    if (_gameThread.joinable())
        _gameThread.join();
    Rollout::Stop();

#if USE_DB_WORKER
    // 게임 스레드 종료 후(단일 스레드 시점) 전원 최종 저장 → 드레인 → 워커 종료 — 캐릭터 저장소(CCharacterStore::Shutdown)
    _characterStore.Shutdown();
#endif

    if (_network)
    {
        _zoneLink.Stop();   // 코어를 내리기 전에 접속 스레드부터 — CLinkConnector 약속
        _worldLink.Stop();
        _network->ShutdownServer();

        // 미처리 이벤트의 CSerialBuffer 정리
        NetworkEvent event(NetworkEvent::Type::CONNECTED, 0);
        while (_network->PopNetworkEvent(event))
        {
            if (event.pMsg != nullptr)
                event.pMsg->SubRef();
        }
    }

    // 잔여 플레이어 정리 — 슬롯(unique_ptr)이 주인이라 비우면 해제된다(DB 를 켠 빌드면 최종 저장은 위 저장소 Shutdown 의 SaveAllPlayers 가 이미 했다)
    _sessionHub.RemoveAll();

    // 몬스터는 여기서 안 치운다 — 소유가 존이라 _mapManager 가 소멸할 때 존과 같이 해제된다.
    //   게임 스레드가 이미 끝나(위 join) 그 사이에 몬스터를 읽는 코드가 없다.
}

#if USE_DB_WORKER
// 서버의 공개 입구 — main 이 부른다(Start 전). 몸은 저장소가 든다.
bool CGameServer::InitDB(const DBConfig& dbConfig, int savePeriodSec, int retrySec, int reconnectMinSec, int workerCount, int queueMax, ZoneServerId zoneServerId)
{
    return _characterStore.Init(dbConfig, savePeriodSec, retrySec, reconnectMinSec, workerCount, queueMax, zoneServerId);
}
#else
bool CGameServer::InitDB(const DBConfig&, int, int, int, int, int, ZoneServerId) { return true; }   // 토글 OFF: no-op
#endif

// ==========================================================================
// 게임 루프
// ==========================================================================

void CGameServer::GameLoopThread()
{
    using Clock = std::chrono::steady_clock;

    CoreAffinity::PinGameThread();   // 게임루프 전용 코어 고정 (격리 off면 no-op)

    // CPU 점유율 측정용: 자기 실핸들을 복제해 모니터에 등록 (진단정리 6 사각지대 보강)
    // GetCurrentThread()는 의사핸들(호출 스레드 기준)이라 HTTP 스레드에서 못 씀 → 실핸들로 복제
    {
        _monitor._gameLoopThreadHandle = Platform::CaptureCurrentThreadCpu();
    }

    auto prevTime = Clock::now();

    bool frozen = false;
    int slowFrames = 0, recentTickUs = 0;
    while (_running)
    {
#if USE_DB_WORKER
        if (Rollout::Halted())
        {
            if (!frozen)
            {
                frozen=true;
                _channelMoveFlow.Emergency();
                _network->FlushPendingSends();
                SLOG_ERROR("[Rollout] emergency freeze - no logout or shutdown saves");
            }
            // 사용자 연결 종료가 퇴장 저장이나 게임 상태 변경을 일으키지 않게 한다.
            _network->SwapOutNetworkEvents(_localEvents);
            while (!_localEvents.empty())
            {
                auto& event = _localEvents.front();
                if (event.pMsg) event.pMsg->SubRef();
                else if (event.type==NetworkEvent::Type::CONNECTED) _network->RequestDisconnectSession(event.sessionId);
                _localEvents.pop();
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(FRAME_INTERVAL_MS));
            continue;
        }
        const auto& deployment=Rollout::Current();
        if (Rollout::Enabled() && deployment.phase==Rollout::Finished && deployment.source==Rollout::Role()
            && _monitor._sessionCount.Load()==0 && _enterGate.LiveCount()==0 && !_characterStore.Outstanding()
            && !_channelMoveFlow.InProgress() && !_linkRequests.PendingCount())
        {
            CShutdownWait::Signal();
            break;
        }
#endif
        const auto frameStart = Clock::now();
#if USE_COMBAT
        _combatTime.nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(frameStart.time_since_epoch()).count();
        _combatTime.utcMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        // 만료된 효과가 같은 틱의 공격·이동·스킬 입력에 적용되지 않게 먼저 걷는다.
        // 존 공통 목록에서 버프가 걸린 캐릭터만 확인한다.
        _buffSystem.Tick(_combatTime.nowMs);
#endif

        // deltaTime 계산
        float deltaTime = std::chrono::duration<float>(frameStart - prevTime).count();
        prevTime = frameStart;
        ++_frameCount;   // 이동 예산의 경과 시간 산출 기준 (틱당 FRAME_INTERVAL_MS)

        // 1) 네트워크 이벤트 전부 소비
        _monitor._gameLoop._eventQueueSize.Store(static_cast<int64_t>(_network->GetEventQueueSize()));
        auto phaseT1 = Clock::now();
        ProcessNetworkEvents();

#if USE_DB_WORKER
        // 1-0) DB 회신 소비 — 워커가 돌려준 결과(캐릭터 불러오기)를 통째로 꺼낸다 (락 1회).
        //   네트워크 이벤트 "뒤"에 두는 이유: 같은 틱에 그 세션의 끊김과 결과가 같이 오면 끊김을 먼저
        //   처리해 결과가 주인 없는 것으로 버려지게 한다. 거꾸로면 들여보냈다가 곧바로 지우게 된다.
        //   네트워크 구간(phaseT1~T2) "안"에 두는 이유: 접속 처리(스폰) 비용이 원래 이 구간에 있었다.
        //   결과를 받아 스폰하게 바뀐 뒤에도 _phaseNetworkUs 가 같은 것을 재도록 자리를 맞춘다.
        _characterStore.ProcessDbResults();
#endif
        auto phaseT2 = Clock::now();

#if USE_MONSTER
        // 1-1) 몬스터 — 존마다 관리자가 리젠 주기가 된 구역을 채우고, 몬스터마다 판단한다(CMonsterManager::Tick).
        //   좌표 갱신(2) 앞에 두는 이유: AI 가 정한 방향이 같은 틱에 반영돼야 한 틱씩 밀리지 않는다.
        _monsterHandler.TickMonsters();
#endif

        // 1-1b) NPC — 처음 도는 존이면 그 맵의 NPC 를 깐다(CNpcManager::Tick). 그 뒤로는 존마다 bool 하나로 끝난다. 토글 없음.
        //   좌표 갱신(2) · 섹터 바뀜(3) 앞 — 깐 NPC 가 같은 틱의 시야 처리에 이미 들어 있다.
        _npcHandler.TickNpcs();

        // 2) 게임 로직 갱신 (좌표 이동 + 섹터 변경 감지 + 경계 클램핑) — 섹터 변경은 존마다 대기열에 쌓인다
        //   경계에 막혀 선 캐릭터는 존이 그 자리에서 알린다(OnCharacterMoveStop — 그 알림은 CSightBroadcaster 가 받는다)
        _mapManager.TickAll(deltaTime, _sightBroadcaster);

        // 3) 섹터 변경 배치 처리 — 존마다 대기열(이동 패킷 + 존 틱, 넣을 때 중복 차단)을 읽어 보내고 비운다.
        //   존마다 따로 도는 까닭: 대기열의 섹터 좌표는 그 존의 섹터 그리드 기준이고, 보내는 대상도 그 존 사람뿐이다.
        //   보내기 · 같은 틱 쌍 보정 · 멤버십 구간 계측은 CSightBroadcaster::ProcessSightChanges
        _sightBroadcaster.ProcessSightChanges();

#if USE_COMBAT
        // 3-2) 부활 대기자 훑기 (게임 로직 페이즈에 계상 — 브로드캐스트를 동반한다)
        //   플레이어만 — 몬스터는 되살리지 않는다(죽는 순간 지우고, 스폰이 새로 채운다 — 1-1).
        _combatHandler.TickRespawn();
#endif

#if USE_SKILL
        // 3-2b2) 외우는 주문 — 다 외운 사람은 끝 검사 → 비용 → 효과, 걷는 사람은 끊는다(12-09). 외우는 사람 목록만 돈다(비면 바로 끝).
        //   요청 처리(1) 뒤라 같은 틱에 온 이동 시작 · 평타가 먼저 끊는다
        _combatHandler.TickCasts();
#endif

#if USE_PARTY
        // 3-2c) 파티 — 요청 시간 지남 · 파티원 상태 비교(약 0.5초마다). 파티·요청이 없으면 바로 끝난다(부하 시험엔 파티가 없다).
        //   존마다 돌지 않는다 — 파티는 존을 넘는다(사본이 게임 서버에 하나, PartyCopy.h).
        _partyHandler.Tick();
#endif

#if USE_FRIEND
        // 3-2c2) 친구 — 월드와 다시 붙은 뒤 RESYNC 를 틱마다 몇 명씩(대기열이 비면 바로 끝난다 · 부하 시험엔 목록이 없다)
        _friendHandler.Tick();
#endif

#if USE_TRADE
        // 3-2d) 거래 — 신청 시간 지남 · 쓰러짐 · 저장을 기다리던 맞바꾸기. 신청·거래창이 없으면 바로 끝난다(부하 시험엔 거래가 없다).
        _tradeSystem.Tick(_frameCount);
#endif

#if USE_DUEL
        // 3-2e) 결투 — 신청 시간 지남 · 쓰러짐(끼어든 사람 · 몬스터 · /die). 신청 · 결투가 없으면 바로 끝난다(부하 시험엔 결투가 없다).
        _duelSystem.Tick(_frameCount);
#endif

#if USE_DROP
        // 3-3) 땅의 아이템 사라지기 — 섹터 변경 대기열을 비운 뒤라 "같은 틱 이동자" 보정이 필요 없다
        _itemHandler.TickGroundItems();
#endif

#if USE_COMBAT
        // 3-4) 스탯 알림 — 이번 틱에 스탯이 바뀐 사람마다 한 번(체력 → 공격력·방어력 → 마력). 표시하는 자리(1 ~ 3-3)가 전부 앞이라 같은 틱에 나간다.
        //   아래 FlushSends 앞이어야 이번 틱 송신 묶음에 실린다(StatSync.h [언제 보내나]).
        _statSync.Flush();
#endif

        auto phaseT3 = Clock::now();

        // 4) 주기적 위치 동기화 (MOVING 플레이어 → 주변 브로드캐스트) — CSightBroadcaster
        _sightBroadcaster.TickPeriodicSync();

        // 4-1) 동접 게이지(_enter._inGame — 존 정원 카운터의 합, 약 0.5초마다) — CEntryHandler. 위 순회에 얹혀 있던 자리 그대로(게임 서버 나누기 14 단계)
        _entryHandler.TickInGameGauge();
#if USE_DB_WORKER
        if (Rollout::Enabled())
            Rollout::Tick({static_cast<int>(_monitor._sessionCount.Load()), _enterGate.LiveCount(),
                           _characterStore.Outstanding(), _zoneLink.Capacity(),
                           _channelMoveFlow.Blocked(), _channelMoveFlow.InProgress(), slowFrames>=5 ? 1 : 0,
                           recentTickUs, _channelMoveFlow.SaveDelayMs()});
#endif
        _zoneLink.Tick();   // 서버 간 하트비트 — 꺼져 있으면 바로 돌아온다
        _worldLink.Tick();
        {
            const int64_t linkNowMs = CEnterGate::NowMs();
            _linkRequests.ExpireDue(linkNowMs);
            _channelListFlow.Tick(linkNowMs);
#if USE_DB_WORKER
            _channelMoveFlow.Tick(linkNowMs);
#endif
        }

        // 이번 틱 보류물 비우기 — digest(USE_BROADCAST_BUNDLE) 또는 섹터 묶음(USE_SECTOR_AGGREGATION). 아래 flush가 묶어 보냄
        _sightBroadcaster.FlushSends();

        // [coalescing] 이번 틱에 쌓인 송신을 세션당 1회 WSASend로 flush (broadcast_sync 페이즈에 계상)
        // [계측] flush 구간을 별도 측정 → 비용종류별 "송신(WSASend)" 분리. _phaseBroadcastSyncUs는 그대로 둠(이 값을 포함).
        auto flushT0 = Clock::now();
        _network->FlushPendingSends();
        auto flushT1 = Clock::now();

        auto phaseT4 = Clock::now();

        // 구간별 시간 기록 (마이크로초 누적)
        _monitor._gameLoop._phaseNetworkUs.Add(std::chrono::duration_cast<std::chrono::microseconds>(phaseT2 - phaseT1).count());
        // 입력 전 만료 처리도 게임 로직 시간에 포함한다.
        const auto gameLogicTime = (phaseT1 - frameStart) + (phaseT3 - phaseT2);
        _monitor._gameLoop._phaseGameLogicUs.Add(std::chrono::duration_cast<std::chrono::microseconds>(gameLogicTime).count());
        _monitor._gameLoop._phaseBroadcastSyncUs.Add(std::chrono::duration_cast<std::chrono::microseconds>(phaseT4 - phaseT3).count());

        // [계측] 비용종류별 — 틱 내 누적분을 1회씩 원자 반영 후 리셋 (송신은 flush 구간 직접 측정)
        //   방송 쪽 다섯(주변 모으기 · 수신자별 처리 · 멤버십 횟수·시간 · 쌍 보정)은 CSightBroadcaster 가 반영한다
        _sightBroadcaster.ReportTickMetrics();
        _monitor._gameLoop._flushSendUs.Add(std::chrono::duration_cast<std::chrono::microseconds>(flushT1 - flushT0).count());
        _moveHandler.ReportTickMetrics();   // 이동 예산 거부 건수 — CMoveHandler(게임 서버 나누기 11 단계)

        // [계측 오버헤드 절감] handle-latency 지역 누적분 → 전역 1회 반영
        _monitor._gameLoop.FlushHandleLatency();

        // 5) 빈 존 정리 — 방은 비면 바로 · 일반 맵 동적 채널은 비고 유예(ChannelIdleCloseSec)가 지나면. 비어 있는 동안은 쉬기만(CZone::IsIdle)
        //   (10-27 전엔 빈 동적 채널도 바로 지웠고 · 10-27~11-16 은 안 지웠다)
        ++_cleanupFrameCount;
        if (_cleanupFrameCount >= CLEANUP_INTERVAL_FRAMES)
        {
            _cleanupFrameCount = 0;

            // 정리는 틱 끝(5)이라 몬스터를 가리키는 게임 서버 대기열이 없다 — 존을 그대로 지워도 된다.
            //   이동 묶음은 틱 끝 송신이 비웠다. 섹터 이동 대기열은 존 안이라
            //   존과 같이 사라진다. 누가 정리를 틱 앞쪽으로 옮기면 여기서 걸린다.
            assert(!_sightBroadcaster.HasDirtyMovers());
            // 지우기 직전 알림 — 존 밖에서 이 존의 것을 든 곳을 정리하는 마지막 기회다. 받는 쪽은 아래 OnErasingZone 한 곳(모듈마다 한 줄)
            _mapManager.CloseEmptyRooms([this](CZone* zone) { OnErasingZone(zone); });
            // 일반 맵 — 이 주기(30초)가 「마지막으로 사람을 본 때」의 해상도다(CFieldMap::CloseIdleChannels). 알림은 방과 같은 한 곳
            _mapManager.CloseIdleChannels(_frameCount, [this](CZone* zone) { OnErasingZone(zone); });
        }

#if USE_DB_WORKER
        // 5-1) DB 저장 — 주기(그 틱이면) → 틱 끝 목록(가방·레벨업·다시 필요). 틱의 마지막 일이라 이번 틱의 변화가 다 실린다
        _characterStore.TickSaves();
#endif

        // 6) Tick 시간 기록 + 프레임 제한
        auto frameEnd = Clock::now();
        double tickMs = std::chrono::duration<double, std::milli>(frameEnd - frameStart).count();
        if (Rollout::Enabled())
        {
            slowFrames = tickMs > FRAME_INTERVAL_MS ? slowFrames + 1 : 0;
            // 150ms 간격으로 읽는 제어 작업자가 한 프레임의 지연도 볼 수 있게 천천히 낮춘다.
            recentTickUs=(std::max)(recentTickUs*7/8,static_cast<int>((std::min)(tickMs,60000.0)*1000));
        }
        _monitor._gameLoop.RecordTickTime(tickMs);

        int sleepMs = FRAME_INTERVAL_MS - static_cast<int>(tickMs);
        if (sleepMs > 0)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(sleepMs));
        }
    }
}

// ==========================================================================
// 이벤트 디스패치
// ==========================================================================

void CGameServer::ProcessNetworkEvents()
{
    // 프레임 진입 시점 스냅샷을 통째로 스왑 (락 1회). 처리 중 도착분은 다음 프레임으로 이월
    // _localEvents는 직전 프레임에 모두 소비되어 비어 있음 (멤버 재사용으로 deque 블록 보존)
    _network->SwapOutNetworkEvents(_localEvents);

    while (!_localEvents.empty())
    {
        NetworkEvent& event = _localEvents.front();
        // 구분 값이 가른다 — 웹 포트로 온 접속은 언제나 0(Web)이라 서버 간 패킷을 보내도 이쪽으로 못 온다.
        const SessionTag tag = static_cast<SessionTag>(event.tag);
        const SessionId sessionId{ event.sessionId };
        switch (event.type)
        {
        case NetworkEvent::Type::CONNECTED:
            switch (tag)
            {
            case SessionTag::LinkUp:      _zoneLink.OnConnected(sessionId); break;
            case SessionTag::LinkUpWorld: _worldLink.OnConnected(sessionId); break;
            default:                      _entryHandler.OnConnected(sessionId); break;
            }
            break;

        case NetworkEvent::Type::DISCONNECTED:
            switch (tag)
            {
            case SessionTag::LinkUp:      _zoneLink.OnDisconnected(sessionId); break;
            case SessionTag::LinkUpWorld: _worldLink.OnDisconnected(sessionId); break;
            default:                      OnDisconnected(sessionId); break;
            }
            break;

        case NetworkEvent::Type::RECEIVED:
            switch (tag)
            {
            case SessionTag::LinkUp:      _zoneLink.OnReceived(sessionId, event.pMsg); break;
            case SessionTag::LinkUpWorld: _worldLink.OnReceived(sessionId, event.pMsg); break;
            default:                      OnReceived(sessionId, event.pMsg); break;
            }
            // handle-latency: enqueue(recv) → 처리완료(응답 송신 포함) 시간.
            // 틱 게이트 대기 + 핸들러 비용 = RTT의 서버 기여분. RECEIVED만 측정.
            if (event.enqueueTimeNs != 0)
            {
                int64_t nowNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::steady_clock::now().time_since_epoch()).count();
                _monitor._gameLoop.RecordHandleLatencyLocal(
                    static_cast<double>(nowNs - event.enqueueTimeNs) / 1.0e6);
            }
            break;
        }
        _localEvents.pop();
    }
}

void CGameServer::OnDisconnected(SessionId sessionId)
{
    CPlayer* player = _sessionHub.FindPlayer(sessionId);
    if (player == nullptr)
    {
#if USE_DB_WORKER
        // 불러오는 중에 나간 세션 — 플레이어가 아직 없으니 저장도 방송도 없다. 대기표만 비운다.
        //   뒤늦게 오는 결과는 대기표에서 주인을 못 찾아 orphaned 로 세어진다.
        _entryHandler.DropPendingEnter(sessionId);   // 대기표 자리 비우기 — CEntryHandler(게임 서버 나누기 12 단계)
#endif
        return;
    }
#if USE_DB_WORKER
    if (Rollout::Enabled() && player->_listIndex < 0 && player->_moveOp != CPlayer::ChannelMoveOp::IDLE)
    {
        _placement.HandOffGame(player);
        return;
    }
#endif
    _placement.LeaveGame(player);
}

// ── 「존에서 빠짐 · 떠남」 알림 (IPlacementEvents) ── CPlayerPlacement 가 떠나보내기·놓기 안에서 부른다.
//   받는 쪽은 게임 서버로 둔다(9 단계 결정) — 정리할 목록이 CCombatHandler(부활 대기열) ·
//   지속 효과 규칙 · 파티 규칙 셋에 흩어져 있어, 한 클래스가 받으면 그 클래스가 남의 목록을 알게 된다. 차례(대기열 → 효과 → 파티)는 여기 한 곳.

// 존에서 빠짐 — 시야 몫 뒤 · CZone::LeaveZone 앞(CPlayerPlacement::RemoveFromZone). 종류를 안 가린다(플레이어·몬스터).
void CGameServer::OnLeavingZone(CCharacter* player)
{
#if USE_SKILL
    // 외우던 주문 끊기(12-09) — 존을 넘으면 주문도 끝난다. 알림은 안 간다(LEFT — 주변은 DELETE 를 받는다). 비용을 안 뗐으니 잃는 것이 없다
    _skillSystem.CancelCast(player, CastCancel::LEFT);
#endif
#if USE_COMBAT
    // 부활 대기열에서도 제거 — 위 이동 묶음·아래 LeaveZone 의 섹터 이동 대기열과 같은 이유다(틱 끝 TickRespawn dangling 방지).
    //   죽은 채로 퇴장·존이동하는 경우가 실제 경로다(부활 3초 안에 창을 닫으면 여기로 온다).
    _combatHandler.RemoveFromDeadActors(player);
#endif
#if USE_TRADE
    // 거래는 존을 안 넘는다 — 끊김·맵 이동이 다 여기를 지나 낀 신청·거래창을 끝낸다(LEFT). 몬스터는 거래에 없다.
    if (CPlayer* p = As<CPlayer>(player))
        _tradeSystem.OnLeavingZone(p);
#endif
#if USE_DUEL
    // 결투도 존을 안 넘는다 — 맵 · 채널 이동 · 끊김 · 마을로 부활이 다 여기를 지나 낀 신청 · 결투를 끝낸다(LEFT). 몬스터는 결투에 없다
    if (CPlayer* p = As<CPlayer>(player))
        _duelSystem.OnLeavingZone(p);
#endif
    (void)player;   // 전투·거래를 끈 빌드엔 할 일이 없다
}

// 떠남 — 최종 저장 뒤 · 칸 비우기(해제) 앞(CPlayerPlacement::ReleasePlayer). 이 사람에게 보낼 세션은 이미 없다.
void CGameServer::OnLeavingGame(CPlayer* player)
{
    // 캐릭터 서버의 게임 중 장부 — 같은 계정 끊기는 LeaveGame 을 동기로 불러 이 알림이 새 입장 알림보다 먼저 간다
#if USE_DB_WORKER
    if (Rollout::Enabled()) _channelMoveFlow.OnExit(player);
#endif
    _zoneLink.NotifyLeave(player->_characterId);
    if (!Rollout::Enabled() || player->_moveOp==CPlayer::ChannelMoveOp::IDLE || player->_moveOp==CPlayer::ChannelMoveOp::ARRIVING)
        _worldLink.NotifyLeave(player->_characterId);   // 월드 서버의 접속 장부

#if USE_COMBAT
    // 부활 대기열 회수 — 끊김 길에서는 RemoveFromZone 이 이미 하지만, 존을 못 찾은 분기는 그걸 건너뛴다.
    //   그 상태로 죽어 있을 수는 없어도, 아래 해제 뒤에 대기열이 그 주소를 들고 있으면
    //   다음 틱이 해제된 메모리를 밟는다. 두 번 불러도 무해하므로 여기서도 뺀다.
    _combatHandler.RemoveFromDeadActors(player);

    // 지속 효과 목록도 같은 까닭으로 여기서 뺀다(알림 없음 — 세션이 없다). RemoveFromZone 에서는 안 뺀다 — 존 이동이 그 길을 지난다.
    _buffSystem.Forget(player);

#if USE_SKILL
    // 외우던 주문도 — 존을 못 찾은 분기는 위 OnLeavingZone 을 건너뛴다(두 번 불러도 무해). 틱의 목록은 세션 번호라 따로 안 빼도 된다
    _skillSystem.CancelCast(player, CastCancel::LEFT);
#endif

    // 스탯 알림 목록도 같은 까닭으로 — 표시된 뒤 같은 틱에 떠나면 틱 끝 Flush 가 해제된 주소를 밟는다(StatSync.h [수명])
    _statSync.Forget(player);
#endif

#if USE_PARTY
    // 파티 사본의 주소도 같은 까닭으로 여기서 지운다. 파티에서 빠지는 것이 아니다 — 끊겨도 월드 서버의 명단에 오프라인으로 남는다(11-11 사용자 결정).
    _partyHandler.Forget(player);
#endif

#if USE_TRADE
    // 신청·거래창도 같은 까닭으로 — 존에서 빠질 때 이미 지웠지만, 존을 못 찾은 분기는 그걸 건너뛴다(두 번 불러도 무해)
    _tradeSystem.Forget(player);
#endif

#if USE_DUEL
    // 신청 · 결투도 같은 까닭으로 — 존에서 빠질 때 이미 지웠지만, 존을 못 찾은 분기는 그걸 건너뛴다(두 번 불러도 무해)
    _duelSystem.Forget(player);
#endif

#if USE_INVENTORY && USE_DROP && USE_DB_WORKER
    // 버리기 잠금 — 확정을 못 본 채 나가면 그 덩이는 안 푼다(남은 끝까지 못 줍고 수명이 다하면 사라진다). 세기만 한다
    _itemHandler.OnLeavingGame(player);
#endif

#if USE_FRIEND
    // 친구 — 월드 패킷의 받는 사람 표에서 뺀다(손넘김도 이 길을 지난다). 친구에게 가는 나감 알림은 위 퇴장 알림(3008)이 월드에서 일으킨다
    _friendHandler.OnLeaving(player);
#endif
    (void)player;   // 전투·파티를 다 끈 빌드엔 할 일이 없다
}

// ── 「존 지우기 직전」 알림 ── 게임 루프 5 의 두 정리(CMapManager::CloseEmptyRooms · CloseIdleChannels)가 지울 존마다 부른다. 계약은 MapManager.h 의 CRoomMap::CloseEmptyRooms 주석.
//   지워지는 존은 방(비면 바로)과 일반 맵 동적 채널(비고 유예 뒤 — 11-16)이다. 땅 아이템 · 효과 목록 정리는 둘 다 지나고, 세기만 갈린다(열린 방 수 / 닫힌 채널 수).
//   받는 쪽을 게임 서버로 두는 까닭은 위 「떠남」과 같다 — 정리할 것이 CItemHandler · 지속 효과 규칙 · CPartyHandler 에 흩어져 있다. 차례(땅 → 효과 → 세기)는 여기 한 곳.
//   이 함수는 토글 없이 늘 있다 — 전에 땅 아이템 정리만 USE_DROP 안에 묶어 두었더니 USE_DROP 0 이면 콜백이 아예 없어 버프 목록 정리도 같이 빠질 뻔했다.
//   이때 그 존은 이미 조회표에서 빠졌다(GetZone 이 nullptr) — 받는 쪽은 zone 포인터와 그 번호로만 한다. 맵 표는 그대로라 IsRoomMap 은 된다.
void CGameServer::OnErasingZone(CZone* zone)
{
#if USE_DROP
    _itemHandler.OnErasingZone(zone);    // 땅의 아이템 세기(치움) — 목록은 존과 함께 사라진다
#endif
#if USE_COMBAT
    // 효과 목록은 틱 너머로 주소를 든다 — 이 존의 몬스터가 같이 해제되니 목록에서 먼저 뺀다(BuffSystem.h 「셋째 길」). 사람은 이미 퇴장으로 빠졌다
    //   일반 맵 채널도 같다 — 쉬는 채널의 보스는 판단을 안 해도 걸린 효과를 든 채 남아 있다(b4_zone · c4_channel_close 가 본다)
    _buffSystem.ForgetZone(zone->GetZoneId());
#endif
    // 무엇을 지웠나 세기 — 방이면 열린 방 수(파티 처리기 — 방은 파티 처리기만 연다), 일반 맵 채널이면 닫힌 채널 수
    if (_mapManager.IsRoomMap(zone->GetMapId()))
    {
#if USE_PARTY
        _partyHandler.OnErasingZone(zone);   // 열린 방 −1 · 닫힘 +1 — 열 때(+1, EnterRoom)와 같은 클래스
#endif
    }
    else
        _gameMonitor._enter._channelsClosed.Inc();   // mmo_channel_closed_total — 일반 맵 동적 채널(CFieldMap::CloseIdleChannels)
}

void CGameServer::OnReceived(SessionId sessionId, CSerialBuffer* pMsg)
{
    // [불변식] RECEIVED 생산자는 ParsePackets 한 곳뿐이고, 그 버퍼는 직전에 역참조된 Alloc 결과다.
    assert(pMsg != nullptr);

    // 헤더에서 패킷 타입 읽기
    //   [불변식] PeekData는 항상 성공한다 — RECEIVED 이벤트를 만드는 곳은 ParsePackets 한 군데뿐이고
    //   (IOCPServer.cpp의 PushNetworkEvent(RECEIVED)), 거기 닿으려면 totalPacketSize >= sizeof(MsgHeader)
    //   검증과 그 크기만큼의 적재 성공을 모두 통과해야 하므로 _DataSize >= sizeof(MsgHeader)가 보장된다.
    //   ※ 호출을 assert 안에 넣지 말 것 — header를 채우는 부작용이라, 릴리즈에서 식째로 사라지면
    //     header가 스택 잔여값인 채로 아래 switch를 타 엉뚱한 핸들러가 돈다(원래 결함 그 자체).
    MsgHeader header{};
    const int peekedSize = pMsg->PeekData(reinterpret_cast<char*>(&header), sizeof(header));
    assert(peekedSize == static_cast<int>(sizeof(header)));
    (void)peekedSize;   // 릴리즈(NDEBUG) 미사용 경고 억제

    // 타입별 최소 패킷 크기 검증 — 분기 표에서 찾는다(크기와 처리기가 한 줄이라 둘이 어긋날 수 없다 — 게임 서버 나누기 0-④).
    //   등록 안 된 번호·크기 미달은 버리고 오류로 센다(전과 같다).
    const CPacketRoutes::Route* route = _routes.Find(header.type);
    if (route == nullptr || header.size < route->minSize)
    {
        _monitor._packetErrors.Inc();
        pMsg->SubRef();
        return;
    }

    // 입장 요청만 아래 문턱 "앞"에서 가른다 — 이 패킷이 올 때는 아직 플레이어가 없어서,
    //   문턱 뒤에 두면 FindPlayer 가 nullptr 을 돌려 영영 핸들러에 못 닿는다.
    //   나머지 패킷은 지금까지와 똑같이 플레이어를 찾은 뒤에 간다.
    //   (표에서는 「찾기 전 처리기」가 있는 줄 — 지금은 USE_LOGIN 의 입장 요청 하나뿐이다. RegisterRoutes)
    if (route->onSession)
    {
        route->onSession(sessionId, pMsg);
        pMsg->SubRef();
        return;
    }

    // 경계 계층: sessionId → CPlayer* 변환은 여기 한 번뿐 — 이후 컨텐츠 로직은 세션 ID 를 다시 쓰지 않는다.
    //   핸들러(RecvXxx)는 CPlayer* 를 받고, 브로드캐스트·섹터 쪽은 CCharacter* 로 받는다(몬스터도 같은 길).
    CPlayer* player = _sessionHub.FindPlayer(sessionId);
    if (player == nullptr)
    {
        pMsg->SubRef();
        return;
    }

    // 다른 존 서버로 넘어가는 중 — 저장 뒤에 바뀐 값은 사라지므로 입력을 안 받는다(CChannelMoveFlow)
    if (player->_moveOp != CPlayer::ChannelMoveOp::IDLE &&
        !(player->_moveOp == CPlayer::ChannelMoveOp::ARRIVING && header.type == UpdateWire::Reply))
    {
        pMsg->SubRef();
        return;
    }

    // 처리기가 없는 줄 — C2S_HEARTBEAT 등 — 게임 로직 처리 불필요 (타임아웃 갱신은 IOCPServer 수신 시점에서 처리)
    if (route->onPlayer)
        route->onPlayer(player, pMsg);

    // SerialBuffer 해제 (소유권 1 반환 — RefCount=0이면 프리리스트로)
    pMsg->SubRef();
}

// 받은 패킷의 분기 표 — 번호마다 최소 크기와 처리기를 한 줄로(전에는 크기 표 GetExpectedSize 의 switch 와 OnReceived 의 switch 가 따로였다 — 게임 서버 나누기 0-④).
//   크기 줄을 빠뜨려 패킷이 조용히 버려지던 함정(아래 줄마다 남긴 옛 주석)은 처리기와 크기가 한 줄이 되며 구조로 막힌다.
//   토글이 꺼진 컨텐츠는 줄 자체가 없다 — 그 번호는 등록 안 된 번호로 버려지고 _packetErrors 가 오른다(전과 같다).
bool CGameServer::RegisterRoutes()
{
    bool ok = true;
    // 이동 시작 · 멈춤 — CMoveHandler 가 자기 줄을 등록한다(CMoveHandler::RegisterRoutes · 게임 서버 나누기 11 단계)
    ok &= _moveHandler.RegisterRoutes(_routes);
    // 채팅 — CChatHandler 가 자기 줄을 등록한다(CChatHandler::RegisterRoutes · 게임 서버 나누기 13 단계)
    ok &= _chatHandler.RegisterRoutes(_routes);
    // 귓속말 — 클라 패킷 하나 + 월드 서버 패킷 둘(CWhisperHandler · 토글 없음 — 월드 연결이 없으면 NO_WORLD 로 답한다)
    ok &= _whisperHandler.RegisterRoutes(_routes);
    ok &= _whisperHandler.RegisterWorldRoutes();
#if USE_FRIEND
    // 친구 목록 — 클라 패킷 둘 + 월드 서버 패킷 둘(CFriendHandler). 끄면 크기 줄도 없어 요청이 등록 안 된 번호로 버려진다
    ok &= _friendHandler.RegisterRoutes(_routes);
    ok &= _friendHandler.RegisterWorldRoutes();
#endif
    // 존 이동 · 포털 · 입장 요청(USE_LOGIN — 끄면 크기만) — CEntryHandler 가 자기 줄을 등록한다(CEntryHandler::RegisterRoutes · 게임 서버 나누기 12 단계)
    ok &= _entryHandler.RegisterRoutes(_routes);
    // 채널 목록 — CChannelListFlow 가 자기 줄을 등록한다
    ok &= _channelListFlow.RegisterRoutes(_routes);
#if USE_DB_WORKER
    ok &= _channelMoveFlow.RegisterRoutes(_routes);
#endif
    // 직업 고르기 — CJobHandler 가 자기 줄을 등록한다
    ok &= _jobHandler.RegisterRoutes(_routes);
    ok &= _routes.Size(MsgType::C2S_HEARTBEAT, sizeof(MSG_C2S_HEARTBEAT));   // 처리기 없음 — 타임아웃 갱신은 IOCPServer 수신 시점
#if USE_COMBAT
    // 공격 · 스킬(USE_SKILL) — CCombatHandler 가 자기 줄을 등록한다(CCombatHandler::RegisterRoutes · 게임 서버 나누기 9 단계)
    ok &= _combatHandler.RegisterRoutes(_routes);
#endif
#if USE_INVENTORY
    // 물약 · 끼우기·빼기(USE_EQUIP) · 줍기(USE_DROP) — CItemHandler 가 자기 줄을 등록한다(CItemHandler::RegisterRoutes · 게임 서버 나누기 6 단계)
    ok &= _itemHandler.RegisterRoutes(_routes);
#endif
#if USE_PARTY
    // 파티 요청 여섯 · 월드 서버 패킷 다섯 — CPartyHandler 가 자기 줄을 등록한다(CPartyHandler::RegisterRoutes · 게임 서버 나누기 7 단계)
    ok &= _partyHandler.RegisterRoutes(_routes);
#endif
#if USE_SHOP
    // 사기 · 팔기 — CShopHandler 가 자기 줄을 등록한다(CShopHandler::RegisterRoutes · NPC·상점 플랜 4판 C10). 끄면 크기 줄도 없어 요청이 조용히 버려진다
    ok &= _shopHandler.RegisterRoutes(_routes);
#endif
#if USE_STORAGE
    // 창고 열기 · 맡기기 · 찾기 — CStorageHandler 가 자기 줄을 등록한다(CStorageHandler::RegisterRoutes · phase2-c3-storage-design.md). 끄면 크기 줄도 없어 요청이 조용히 버려진다
    ok &= _storageHandler.RegisterRoutes(_routes);
#endif
#if USE_ENHANCE
    // 장비 강화 — CEnhanceHandler 가 자기 줄을 등록한다(CEnhanceHandler::RegisterRoutes). 끄면 크기 줄도 없어 요청이 조용히 버려진다
    ok &= _enhanceHandler.RegisterRoutes(_routes);
#endif
#if USE_QUEST
    // 퀘스트 받기 · 완료 · 포기 — CQuestHandler 가 자기 줄을 등록한다(CQuestHandler::RegisterRoutes · 퀘스트 플랜 3절). 끄면 크기 줄도 없어 요청이 조용히 버려진다
    ok &= _questHandler.RegisterRoutes(_routes);
#endif
#if USE_TRADE
    // 거래 요청 여섯 — CTradeHandler 가 자기 줄을 등록한다(CTradeHandler::RegisterRoutes · trade-plan.md). 끄면 크기 줄도 없어 요청이 조용히 버려진다
    ok &= _tradeHandler.RegisterRoutes(_routes);
#endif
#if USE_DUEL
    // 결투 요청 둘 — CDuelHandler 가 자기 줄을 등록한다(CDuelHandler::RegisterRoutes). 끄면 크기 줄도 없어 요청이 등록 안 된 번호로 버려진다
    ok &= _duelHandler.RegisterRoutes(_routes);
#endif
#if USE_MAIL
    // 우편 요청 여섯 — CMailHandler 가 자기 줄을 등록한다(CMailHandler::RegisterRoutes · mail-plan.md 3단계). 끄면 크기 줄도 없어 요청이 조용히 버려진다
    ok &= _mailHandler.RegisterRoutes(_routes);
    // 계정 우편 답 여섯 — 월드 서버 처리표에 등록한다(CAccountMailClient::RegisterRoutes · mail-plan.md 7단계)
    ok &= _accountMailClient.RegisterRoutes();
    // 우편 도착 신호 둘 — 월드 서버 처리표에 등록한다(CMailHandler::RegisterWorldRoutes · world-server-plan.md 7단계)
    ok &= _mailHandler.RegisterWorldRoutes();
#endif
    return ok;
}
