#pragma once
#include "WinSockDef.h"
#include <cstdint>
#include <string>
#include <random>
#include <map>
#include <set>
#include <vector>
#include <climits>
#include "../../../ServerCore/Base/RingBuffer.h"
#include "../../../Shared/Protocol/Protocol.h"
#include "MMOStats.h"   // StatsLocal · DummyItemView(가방 · 창고 칸 장부)

struct MMOStressConfig;

// 강화 표 한 벌(EnhanceTable.csv level,cost,successPct,attack — 서버와 같은 파일 · Run/bin) — 강화꾼이 단계마다 비용 · 공격력 · 최고 단계를 안다(12-16).
//   매니저가 한 번 읽어 강화꾼에게 주소를 준다(포털 표와 같은 꼴). 값 검사는 서버가 기동 때 했다 — 여기는 1부터 이어지는 줄만 받는다
struct EnhanceTableView
{
    struct Row { int64_t cost = 0; int32_t pct = 0; int32_t attack = 0; };
    std::vector<Row> rows;   // [0] = 단계 1
    int MaxLevel() const { return static_cast<int>(rows.size()); }
    const Row* At(int level) const { return (level >= 1 && level <= MaxLevel()) ? &rows[static_cast<size_t>(level - 1)] : nullptr; }
    // 그 단계인 끼운 무기의 공격력 몫(누적) — 서버 CEnhanceTable::AttackAt 과 같은 식(최고를 넘으면 마지막 줄)
    int32_t AttackAt(int level) const
    {
        if (level <= 0 || rows.empty())
            return 0;
        return rows[static_cast<size_t>((level < MaxLevel() ? level : MaxLevel()) - 1)].attack;
    }
};

// 장비 표 한 벌(ItemTable.csv 의 equip 줄 — 서버와 같은 파일 · Run/bin) — 장착꾼이 부위 · 직업 · 요구 레벨 · 능력치를 안다(12-17 보호구 · 장신구).
//   매니저가 한 번 읽어 장착꾼에게 주소를 준다(강화 표와 같은 꼴). 값 검사는 서버가 기동 때 했다 — 여기는 읽을 수 있는 줄만 받는다
struct EquipTableView
{
    struct Row
    {
        int     part     = -1;   // 0~4 = 착용 칸 900~904(weapon · head · body · feet · acc)
        int32_t job      = 0;    // 0 = 공용
        int32_t reqLevel = 0;
        int32_t attack   = 0;    // mods 의 add 합 — 능력치마다(장비는 add 만 · 서버 표 읽기가 막는다)
        int32_t defense  = 0;
        int32_t maxHp    = 0;
        int32_t maxMp    = 0;
        int32_t speed    = 0;
    };
    std::map<int32_t, Row> rows;   // 아이템 번호 → 줄
    const Row* Find(int32_t itemId) const { const auto it = rows.find(itemId); return it == rows.end() ? nullptr : &it->second; }
};

enum class ClientState { DISCONNECTED, CONNECTING, CONNECTED };

// 포털 한 줄(PortalTable.csv portalId,mapId,x,y,radius,targetMapId,targetX,targetY) — 포털꾼이 오갈 둘을 매니저가 한 번 읽는다
struct PortalEnd
{
    int32_t id     = 0;
    int32_t map    = -1;
    float   x      = 0.0f;
    float   y      = 0.0f;
    float   radius = 0.0f;
    int32_t toMap  = -1;
    float   toX    = 0.0f;
    float   toY    = 0.0f;
};
struct PortalRoute
{
    bool      ok = false;   // 두 줄을 다 찾았다 — 아니면 포털꾼은 아무것도 안 보낸다
    PortalEnd go;            // PortalGo(822 · 맵 35 → 36)
    PortalEnd back;          // PortalBack(823 · 맵 36 → 35)
};

class DummyClient
{
public:
    DummyClient()  = default;
    ~DummyClient() { CloseSocket(); }

    // DummyManager가 상태 전이를 트리거
    void StartConnect(const std::string& ip, int port, StatsLocal& stats, int reconnectDelayMs);
    void OnConnected(StatsLocal& stats, int reconnectDelayMs);
    void OnConnectFailed(StatsLocal& stats, int reconnectDelayMs);

    // select()가 읽기 가능 표시 시 호출
    void OnRecv(StatsLocal& stats, int reconnectDelayMs);

    // OnRecv 후 RingBuffer에서 완성된 패킷 파싱
    void ProcessPackets(StatsLocal& stats, const MMOStressConfig& config);

    // 40ms 도달 시 행동 (이동/정지)
    void Tick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs);

    // 하트비트 (20초 주기)
    void CheckHeartbeat(StatsLocal& stats, int heartbeatIntervalSec, int64_t nowMs);

    // 송신 링버퍼 → 실제 send()
    void FlushSend(StatsLocal& stats, int reconnectDelayMs);

    // 매니저가 만들 때 한 번 — 더미 번호(귓속말 이름 QA0000~ · 말 속 번호)와 입장 번호(0 = 서버가 붙임)
    void SetIdentity(int index, int64_t devCharacterId) { _index = index; _devCharacterId = devCharacterId; }
    // 매니저가 만들 때 한 번 — 창고꾼(더미 QA). 창고꾼은 걷지 · 말하지 · 맵을 옮기지 않고 주모 앞에서 창고만 쓴다(귓속말 굴림은 그대로)
    void SetStorageWorker(bool on) { _storageWorker = on; }
    // 매니저가 만들 때 한 번 — 버리기꾼(더미 QA). 제자리에서 버리고 줍기만 한다(귓속말 굴림은 그대로)
    void SetDiscardWorker(bool on) { _discardWorker = on; }
    // 매니저가 만들 때 한 번 — 정리꾼(더미 QA). 제자리에서 가방을 정리하고 흩뜨린다(귓속말 굴림은 그대로)
    void SetSortWorker(bool on) { _sortWorker = on; }
    // 정리꾼의 거래 짝 — asks = 내가 신청하는 쪽. 같은 매니저(스레드 하나)의 더미라 짝의 액터 번호를 그냥 읽는다
    void SetSortPartner(const DummyClient* partner, bool asks) { _sortPartner = partner; _sortAsks = asks; }
    // 매니저가 만들 때 한 번 — 사냥꾼(더미 QA). 상자 안의 몬스터를 잡고 드롭을 줍는다 · 무작위 걷기 · 채팅 · 맵 옮기기는 안 한다(귓속말 굴림은 그대로)
    void SetHuntWorker(bool on) { _huntWorker = on; }
    // 매니저가 만들 때 한 번 — 포털꾼(더미 QA). 두 포털 사이를 걸어가 누르고, 가끔 일부러 틀린다 · 무작위 걷기 · 채팅 · 맵 옮기기 굴림은 안 한다(귓속말 굴림은 그대로)
    //   route = 매니저가 가진 표(매니저보다 먼저 사라지지 않는다). nullptr = 포털꾼 아님
    void SetPortalWorker(const PortalRoute* route) { _portalRoute = route; }
    // 매니저가 만들 때 한 번 — 배후꾼(더미 QA · 12-16). 멈춘 몬스터 뒤로 이동 스킬을 쓰고, 가끔 일부러 틀린다 · 무작위 걷기 · 채팅 · 맵 옮기기 굴림은 안 한다(귓속말 굴림은 그대로)
    void SetBlinkWorker(bool on) { _blinkWorker = on; }
    // 매니저가 만들 때 한 번 — 강화꾼(더미 QA · 12-16). 대장장이 앞에서 장비를 강화하고 가끔 정리 · 끼우기 · 일부러 틀린다 · 무작위 걷기 · 채팅 · 맵 옮기기 굴림은 안 한다(귓속말 굴림은 그대로)
    //   table = 매니저가 가진 강화 표(매니저보다 먼저 사라지지 않는다). nullptr = 강화꾼 아님
    void SetEnhanceWorker(const EnhanceTableView* table) { _enhanceTable = table; }
    // 매니저가 만들 때 한 번 — 장착꾼(더미 QA · 12-17). 가방 칸과 착용 칸 다섯 사이로 장비를 끼우고 빼고 가끔 일부러 틀린다 · 무작위 걷기 · 채팅 · 맵 옮기기 굴림은 안 한다(귓속말 굴림은 그대로)
    //   table = 매니저가 가진 장비 표(매니저보다 먼저 사라지지 않는다). nullptr = 장착꾼 아님
    void SetEquipWorker(const EquipTableView* table) { _equipTable = table; }
    // 매니저가 만들 때 한 번 — 친구꾼(더미 QA · 12-16). 이름으로 친구를 추가 · 삭제하고 가끔 일부러 틀리고 다시 접속한다 · 무작위 걷기 · 채팅 · 맵 옮기기 굴림은 안 한다.
    //   귓속말도 안 보내고 받는 대상에서도 빠진다 — 스스로 끊는 사이 길 위의 귓속말이 사라져 귓속말 대조가 흔들린다(설계 13-2 「귓속말 굴림은 그대로」에서 바꿈)
    //   mateA · mateB = 고리 이웃 둘(서로 추가할 수 있다) · stranger = 남(나를 절대 안 추가한다). 셋 다 같은 매니저(스레드 하나)의 더미라 번호를 그냥 읽는다
    //   goAtMs = 매니저가 적는 「움직여도 되는 시각」(0 = 아직) — 더미가 다 들어오고 시험이 전제(게임 안 · 월드 명부 = 더미 수)를 읽은 뒤에야 다시 접속하게
    void SetFriendWorker(const DummyClient* mateA, const DummyClient* mateB, const DummyClient* stranger, const int64_t* goAtMs)
    {
        _friendWorker = true;
        _frPeer[0] = mateA;
        _frPeer[1] = mateB;
        _frPeer[2] = stranger;
        _frGoAtMs = goAtMs;
    }
    // 끝 상태 대조(매니저 · 같은 스레드)가 읽는다
    bool IsFriendWorker() const { return _friendWorker; }
    int64_t DevCharacterId() const { return _devCharacterId; }
    const std::set<int64_t>& FriendLedger() const { return _frLedger; }
    const std::map<int64_t, bool>& FriendView() const { return _frView; }
    bool FriendKnown() const { return _frKnown; }
    int64_t FriendUntilMs() const { return _frUntilMs; }
    // 매니저가 만들 때 한 번 — 결투꾼(더미 QA · 12-16). 시험이 심은 자리에 서서 짝과 결투만 한다 · 무작위 걷기 · 채팅 · 맵 옮기기 굴림은 안 한다.
    //   귓속말도 안 보내고 받는 대상에서도 빠진다 — 도전자가 일부러 끊는 사이 길 위의 귓속말이 사라져 귓속말 대조가 흔들린다(설계 12-1 「귓속말 굴림은 그대로」에서 바꿈 · 친구꾼과 같은 까닭)
    //   partner = 짝(같은 매니저 · 스레드 하나라 번호를 그냥 읽는다) · asks = 내가 도전자(신청 · 일부러 틀림 · 일부러 끊기) · goAtMs = 매니저의 「움직여도 되는 시각」(0 = 아직)
    void SetDuelWorker(bool on) { _duelWorker = on; }
    void SetDuelPartner(const DummyClient* partner, bool asks, const int64_t* goAtMs) { _duelPartner = partner; _duelAsks = asks; _duelGoAtMs = goAtMs; }
    bool IsDuelWorker() const { return _duelWorker; }

    bool IsReadyToConnect(int64_t nowMs) const;
    bool IsConnectTimedOut(int64_t nowMs, int timeoutMs) const
    {
        return _state == ClientState::CONNECTING
            && (nowMs - _connectStartMs) >= timeoutMs;
    }
    bool IsReady()        const { return _ready; }
    bool IsConnected()    const { return _state == ClientState::CONNECTED;    }
    bool IsConnecting()   const { return _state == ClientState::CONNECTING;   }
    bool IsDisconnected() const { return _state == ClientState::DISCONNECTED; }
    SOCKET GetSocket()    const { return _sock; }

    // 고해상도 단조 증가 ms 클럭 (QPC 기반).
    // RTT 측정과 틱/타임아웃 타이밍이 동일 클럭을 쓰도록 매니저도 이걸 사용.
    static int64_t NowMs();

private:
    void CloseSocket();
    void Disconnect(StatsLocal& stats, int reconnectDelayMs);
    void ResetState();

    // 패킷 핸들러
    void HandleZoneInfo(const char* packet);
    void HandleCreateMyPlayer(const char* packet);
    void HandleMoveStart(const char* packet);
    void HandleMoveStop(const char* packet);
    void HandleSyncPosition(const char* packet);
    void HandleCreateOtherPlayer(const char* packet);
    void HandleDeletePlayer(const char* packet);
    void HandleChat(const char* packet);
    void HandleSectorUpdates(const char* packet);
    void HandleZoneChangeOk(const char* packet);
    void HandleZoneChangeFail(const char* packet);
    void HandleWhisper(StatsLocal& stats, const char* packet);

    // 창고 — 창고꾼만. 한 번에 요청 하나 · 답(목록 · 거절 · 칸 패킷 두 장)을 받은 뒤 다음
    enum class StorageOp : uint8_t { OPEN = 0, PUT = 1, TAKE = 2, NONE = 3 };   // 앞 셋 = 지표 op 칸 순서(MMOStats::STORAGE_OPS)
    void HandleCreateEntry(StatsLocal& stats, const CreatePlayerEntry& e);
    void HandleCreateBatch(StatsLocal& stats, const MMOStressConfig& config, const char* packet);   // 창고꾼 · 사냥꾼만
    void HandleInventory(StatsLocal& stats, const char* packet);
    void HandleInventorySlot(StatsLocal& stats, const char* packet);
    void HandleStorageList(StatsLocal& stats, const char* packet);
    void HandleStorageFail(StatsLocal& stats, const char* packet);
    void StorageTick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs);
    void SendStorage(StatsLocal& stats, StorageOp op, int32_t npc, uint16_t slot, int32_t count, int expect, int64_t nowMs, int32_t wrongItemId = 0);   // wrongItemId 0 = 내가 아는 그 칸의 번호 그대로
    void ClearStorageSession();
    static int64_t SumCounts(const DummyItemView& view);                  // 개수 합
    static int64_t SumItem(const DummyItemView& view, int32_t itemId);    // 그 아이템만
    void PublishView(StatsLocal& stats);                                  // 내가 아는 가방 + 창고 칸을 지표로(시험이 DB 줄과 견준다)

    // 버리기 · 줍기 — 버리기꾼만. 창고와 같이 한 번에 요청 하나 · 답을 받은 뒤 다음
    enum class GroundOp : uint8_t { DISCARD = 0, PICKUP = 1, NONE = 2 };   // 앞 둘 = 지표 op 칸 순서(MMOStats::GROUND_OPS)
    void HandleGroundCreate(const char* packet);
    void HandleGroundDelete(StatsLocal& stats, const char* packet);
    void HandleDiscardSlot(StatsLocal& stats, const char* packet);
    void HandleDiscardFail(StatsLocal& stats, const char* packet);
    void HandlePickupFail(StatsLocal& stats, const char* packet);
    void FinishGround(StatsLocal& stats);
    void DiscardTick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs);
    void SendDiscard(StatsLocal& stats, uint16_t slot, int32_t count, int expect, int64_t nowMs, int32_t wrongItemId = 0);
    void SendPickup(StatsLocal& stats, int64_t nowMs);
    void ClearDiscardSession();

    // 가방 정리 — 정리꾼만. 한 번에 하나(정리 · 버리기 · 줍기 · 거래 한 걸음) · 답을 받은 뒤 다음
    enum class SortOp : uint8_t { NONE, SORT, DISCARD, PICKUP, TRADE_ASK, TRADE_OFFER, TRADE_CANCEL };
    enum class SortTrade : uint8_t { NONE, OPENED, OFFERED, SORTED };   // 내가 신청한 거래의 걸음 — 열림 → 칸 올림 → 정리함 → (취소) 없음
    static DummyItemView SortedBag(const DummyItemView& bag, int lockedSlot);   // 정리하면 이렇게 돼야 한다(서버와 따로 계산) · lockedSlot -1 = 잠긴 칸 없음
    static DummyItemCell CellOf(const DummyItemView& view, uint16_t slot);      // 빈 칸이면 0 · 0
    void HandleSortSlot(StatsLocal& stats, const char* packet);
    void HandleSortGroundDelete(StatsLocal& stats, const char* packet);
    void HandleSortDiscardFail(StatsLocal& stats, const char* packet);
    void HandleSortPickupFail(StatsLocal& stats, const char* packet);
    void HandleTradeAsk(StatsLocal& stats, const char* packet);
    void HandleTradeState(StatsLocal& stats, const char* packet);
    void HandleTradeEnd(StatsLocal& stats, const char* packet);
    void HandleTradeFail(StatsLocal& stats);
    void FinishSort(StatsLocal& stats);
    void FinishSortDiscard(StatsLocal& stats, uint16_t slot);
    void FinishSortPickup(StatsLocal& stats);
    void SortTick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs);
    void BeginSortOp(SortOp op, int64_t nowMs);
    bool SendMark(StatsLocal& stats, uint16_t slot, int32_t itemId, DiscardFail expect);
    void SendSort(StatsLocal& stats, bool again, int64_t nowMs);
    void SendSortDiscard(StatsLocal& stats, int64_t nowMs);
    void SendSortPickup(StatsLocal& stats, int64_t nowMs);
    bool PickOffer();
    void SendTradeStep(StatsLocal& stats, SortOp op, int64_t nowMs);
    bool Queue(StatsLocal& stats, const void* msg, size_t size);
    void CountSortNoAnswer(StatsLocal& stats) const;
    void ClearSortSession();

    // 사냥 — HuntMapId > 0 일 때 창고꾼 · 버리기꾼 · 정리꾼 밖의 더미(사냥꾼). 사냥 맵에 머물며 가장 가까운 몬스터에게 걸어가 친다
    struct MapHuntMonster
    {
        int32_t id     = 0;
        float   x      = 0.0f;    // 마지막으로 들은 자리 — 걷는 중이면 MapHuntPos 가 들은 뒤 지난 시간만큼 앞으로 민다
        float   y      = 0.0f;    //   (섹터 묶음은 걷기 시작 · 멈춤에만 오고 걷는 동안엔 안 온다)
        int64_t atMs   = 0;       // 위 자리를 들은 시각
        int32_t speed  = 0;       // 등장 엔트리의 속도(타일/초)
        uint8_t dir    = 0;       // Direction (1=UP ~ 4=RIGHT)
        bool    moving = false;
    };
    bool IsMapHunter(const MMOStressConfig& config) const;
    void MapHuntOnArrive(StatsLocal& stats, const MMOStressConfig& config);   // S2C_ZONE_INFO 마다 — 도착은 늘 이것이 먼저 온다(PlayerPlacement.cpp NotifyArrival)
    void MapHuntAddEntry(const CreatePlayerEntry& e, int64_t nowMs);
    void MapHuntCreateBatch(const char* packet, int64_t nowMs);
    void MapHuntDeleteBatch(const char* packet);
    void MapHuntSectorUpdates(const char* packet, int64_t nowMs);
    void MapHuntMoved(int32_t id, float x, float y, int dir, int moving, int64_t nowMs);   // dir · moving 이 -1 이면 그대로 둔다(SYNC_POSITION 은 자리만 싣는다)
    void MapHuntRemove(int32_t id);
    void MapHuntOnDeath(StatsLocal& stats, const char* packet, int64_t nowMs);
    MapHuntMonster* MapHuntFind(int32_t id);
    void MapHuntPos(const MapHuntMonster& m, int64_t nowMs, float& x, float& y) const;
    bool MapHuntTick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs);   // true = 이번 틱 할 일을 정했다(아래 무작위 굴림을 안 한다)
    void MapHuntSkipTarget(StatsLocal& stats, int64_t nowMs);
    void ClearMapHuntMonsters();
    void ClearMapHuntSession();

    // 사냥 — 사냥꾼만. 공격은 답을 안 기다린다(쿨타임 안은 서버가 말없이 버린다 · 결과는 피해 패킷으로만 본다) · 줍기는 한 번에 하나
    void HandleHuntEntry(StatsLocal& stats, const MMOStressConfig& config, const CreatePlayerEntry& e);
    void HandleHuntDeleteBatch(const char* packet);
    void HandleHuntSector(const char* packet);
    void HuntPlace(int32_t id, float x, float y);                       // 아는 몬스터면 자리를 고친다
    void HandleHuntDamage(StatsLocal& stats, const MMOStressConfig& config, const char* packet);
    void HandleHuntDeath(StatsLocal& stats, const char* packet);
    void HandleHuntExp(StatsLocal& stats, const char* packet);
    void HandleHuntSlot(StatsLocal& stats, const MMOStressConfig& config, const char* packet);
    void HandleHuntGroundCreate(StatsLocal& stats, const MMOStressConfig& config, const char* packet);   // 상자 밖 것도 적는다 — 서버가 반경 안의 그것을 골라 줄 수 있다(고르기만 상자 안에서)
    void HandleHuntGroundDelete(StatsLocal& stats, const MMOStressConfig& config, const char* packet);
    void HandleHuntPickupFail(StatsLocal& stats, const char* packet);
    void FinishHuntPickup(StatsLocal& stats, const MMOStressConfig& config);
    void HuntTick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs);
    bool HuntWalkTo(StatsLocal& stats, float tx, float ty, float within);   // 큰 축 먼저 걷는다 — within 안이면 멈추고 참
    void HuntMoveStart(StatsLocal& stats, uint8_t dir);                  // 그 방향으로(이미 그 방향으로 걷는 중이면 안 보낸다)
    void PublishHuntPicked(StatsLocal& stats);
    void ClearHuntSession();
    static bool InHuntBox(const MMOStressConfig& config, float x, float y, float margin);   // margin = 상자 안쪽으로 이만큼 줄인 상자

    // 포털 — 포털꾼만. 한 번에 누르기 하나 · 답(성공 · 거절)을 받은 뒤 다음
    enum class PortalKind : uint8_t { USE = 0, AWAY = 1, WRONG = 2, NONE = 3 };   // 앞 셋 = 지표 kind 칸 순서(MMOStats::PORTAL_KINDS · use · far · wrong). FAR 는 Windows.h 매크로라 AWAY
    int  PortalSlot(int32_t mapId) const;                                       // 0 = Go 맵 · 1 = Back 맵 · -1 = 그 밖
    void HandlePortalZoneInfo(StatsLocal& stats, const char* packet);
    void HandlePortalOk(StatsLocal& stats, const char* packet);
    void HandlePortalFail(StatsLocal& stats, const char* packet);
    void HandlePortalSector(StatsLocal& stats, const char* packet);
    void HandlePortalMoveStop(StatsLocal& stats, const char* packet);
    void PortalTick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs);
    void SendPortalUse(StatsLocal& stats, const PortalEnd& portal, PortalKind kind, int64_t nowMs);
    void SendMoveStartDir(StatsLocal& stats, uint8_t dir);                     // 정한 방향으로 걷기 시작(SendMoveStart 는 방향을 무작위로 고른다)
    void ClearPortalSession();

    // 배후 이동 — 배후꾼만(12-16). 한 번에 시전 하나 · 답(시전 방송 + 본인 자리 동기화, 또는 거절)을 받은 뒤 다음
    enum class BlinkKind : uint8_t { NORMAL = 0, TARGET0 = 1, AWAY = 2, COOLDOWN_PROBE = 3, NONE = 4 };   // 앞 넷 = 지표 kind 칸 순서(MMOStats::BLINK_KINDS · normal · target0 · far · cooldown_probe). FAR 는 Windows.h 매크로라 AWAY
    void BlinkSeeEntry(StatsLocal& stats, const CreatePlayerEntry& e);   // 등장 엔트리 — 몬스터면 적는다(멈춤 여부 포함)
    void BlinkPlace(int32_t id, float x, float y, int moving);          // 아는 몬스터면 자리를 고친다 · moving -1 = 멈춤 여부는 그대로
    void HandleBlinkDeleteBatch(const char* packet);
    void HandleBlinkSector(const char* packet);
    void HandleBlinkCast(StatsLocal& stats, const MMOStressConfig& config, const char* packet);
    void HandleBlinkSync(StatsLocal& stats, const MMOStressConfig& config, const char* packet);   // HandleSyncPosition 뒤에 — 본인 자리는 이미 고쳤다
    void HandleBlinkFail(StatsLocal& stats, const MMOStressConfig& config, const char* packet);
    void HandleBlinkMp(StatsLocal& stats, const char* packet);
    void FinishBlinkOk(StatsLocal& stats, const MMOStressConfig& config);
    void BlinkTick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs);
    void SendBlink(StatsLocal& stats, BlinkKind kind, int32_t target, const MMOStressConfig& config, int64_t nowMs);
    void PublishBlinkChar(StatsLocal& stats);
    void ClearBlinkSession();

    // 장비 강화 — 강화꾼만(12-16). 한 번에 요청 하나(강화 · 정리 · 끼우기) · 답을 받은 뒤 다음
    enum class EnhOp : uint8_t { NONE, ENHANCE, SORT, EQUIP };
    void EnhanceSeeEntry(StatsLocal& stats, const CreatePlayerEntry& e);   // 등장 엔트리 — 대장장이(NPC 3)면 액터 번호를 적는다
    void HandleEnhanceInventory(StatsLocal& stats, const char* packet);
    void HandleEnhanceSlot(StatsLocal& stats, const char* packet);
    void HandleEnhanceMoney(StatsLocal& stats, const char* packet);
    void HandleEnhanceStats(StatsLocal& stats, const char* packet);
    void HandleEnhanceResult(StatsLocal& stats, const char* packet);
    void HandleEnhanceEquipFail(StatsLocal& stats);
    void EnhanceTick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs);
    void SendEnhance(StatsLocal& stats, int32_t npc, uint16_t slot, int32_t itemId, int level, int expect, int expectLevel, int64_t nowMs);
    void FinishEnhance(StatsLocal& stats);
    void EnhanceLedgerCheck(StatsLocal& stats);   // (아이템, 단계) 장부와 칸 그림(장비 탭 + 착용 칸)을 견준다
    void PublishEnhance(StatsLocal& stats);       // 돈 · 쓴 돈 · 아는 칸을 지표로(시험이 DB 와 견준다)
    static DummyItemView EnhanceSortedBag(const DummyItemView& cells);   // 정리하면 이렇게 돼야 한다(서버와 따로 계산 · 장비는 단계를 갖고 옮겨진다)
    void ClearEnhanceSession();

    // 보호구 · 장신구 착용 칸 — 장착꾼만(12-17). 한 번에 요청 하나 · 답(칸 패킷 둘 · 거절)을 받은 뒤 다음. 기대는 표로 따로 계산한다
    void HandleEquipInventory(StatsLocal& stats, const char* packet);
    void HandleEquipSlot(StatsLocal& stats, const char* packet);
    void HandleEquipFail(StatsLocal& stats, const char* packet);
    void HandleEquipStats(StatsLocal& stats, const char* packet);        // S2C_MY_STATS — 공격력 · 방어력
    void HandleEquipActorStats(StatsLocal& stats, const char* packet);   // S2C_ACTOR_STATS — 내 것이면 최대 체력
    void EquipTick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs);
    bool SendEquip(StatsLocal& stats, int op, uint16_t slot, int32_t itemId, int64_t nowMs);   // op 0 끼우기 · 1 빼기 — 기대(성공 칸 둘 · 능력치 차 · 거절 사유)를 표로 계산해 담는다
    void FinishEquip(StatsLocal& stats);
    void EquipLedgerCheck(StatsLocal& stats);   // 가방 + 착용 칸의 (아이템, 개수) 묶음을 첫 입장 목록과 견준다
    void PublishEquip(StatsLocal& stats);       // 아는 칸 · 능력치를 지표로(시험이 DB 와 견준다)
    void ClearEquipSession();

    // 친구 목록 — 친구꾼만(12-16). 한 번에 요청 하나 · 답(ADDED · REMOVED · FAIL)을 받은 뒤 다음
    enum class FriendWrong : uint8_t { SELF = 0, NOT_FOUND = 1, ALREADY = 2, NOT_FRIEND = 3, COUNT = 4 };   // 일부러 틀림 넷 — 차례로 돌린다
    void HandleFriendList(StatsLocal& stats, const char* packet);
    void HandleFriendUpdate(StatsLocal& stats, const char* packet);
    void HandleFriendFail(StatsLocal& stats, const char* packet);
    void FriendTick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs);
    bool SendFriend(StatsLocal& stats, int op, const DummyClient* target, const char16_t (&name)[CHAR_NAME_MAX_LEN], int expect, int64_t nowMs);   // op 0 add · 1 remove · expect -1 = 성공 기대 · 그 밖 = 그 FriendFail
    static void FriendNameOf(int index, char16_t (&out)[CHAR_NAME_MAX_LEN], const char* prefix = "QA");   // 더미 이름 QA%04d(시험이 심은 소유 행) · 없는 이름은 QF
    const DummyClient* FriendPeerById(int64_t id) const;   // 이웃 · 남 중 그 번호(없으면 nullptr)
    void PublishFriend(StatsLocal& stats);                  // 친구 장부를 지표로(시험이 DB 와 견준다)
    void ClearFriendSession();

    // 결투 — 결투꾼만(12-16). 도전자가 신청하고 응수자가 받거나 거절한다 · 열리면 둘 다 FIRST_HIT 뒤 ATTACK_GAP 마다 상대를 친다(한 번에 하나 · 메아리를 본 뒤 다음)
    enum class DuelState : uint8_t { IDLE = 0, ASKED = 1, ASKED_WRONG = 2, DUELING = 3 };   // ASKED = 도전자는 답 · 응수자는 START 기다림
    void HandleDuelAsk(StatsLocal& stats, const char* packet);
    void HandleDuelAskEnd(StatsLocal& stats, const char* packet);
    void HandleDuelStart(StatsLocal& stats, const char* packet);
    void HandleDuelEnd(StatsLocal& stats, const char* packet);
    void HandleDuelFail(StatsLocal& stats, const char* packet);
    void HandleDuelSwing(StatsLocal& stats, const char* packet);     // S2C_ATTACK — 내 휘두름 메아리
    void HandleDuelDamage(StatsLocal& stats, const char* packet);    // S2C_DAMAGE — 결투 상대와 나 사이의 한 대만 센다
    void HandleDuelDeath(StatsLocal& stats, const char* packet);     // S2C_DEATH — 내가 쓰러지면 센다(0 이어야)
    void HandleDuelRespawn(StatsLocal& stats, const char* packet);   // S2C_RESPAWN — 내가 되살아나면 센다(0 이어야)
    bool SendDuelRequest(StatsLocal& stats, int32_t targetId);
    bool SendDuelAnswer(StatsLocal& stats, uint32_t requestId, bool accept);
    void DuelTick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs);
    void ClearDuelSession();

    // 이동 로직
    void UpdateLocalPosition(float deltaTime, int mapWidth, int mapHeight);
    void SendMoveStart(StatsLocal& stats);
    void SendMoveStop(StatsLocal& stats);
    void SendHeartbeat(StatsLocal& stats);
    void SendEnterGame(StatsLocal& stats);
    void SendChat(StatsLocal& stats, int64_t nowMs);
    void SendZoneChange(StatsLocal& stats, int targetMapId);
    void SendCommand(StatsLocal& stats, const char* text);   // '/' 명령 — 채팅으로 가지만 방송되지 않아 RTT 측정을 무장하지 않는다
    void SendAttack(StatsLocal& stats, int32_t targetId);
    void SendMapHuntPickup(StatsLocal& stats);
    void SendWhisper(StatsLocal& stats, const MMOStressConfig& config);

    // 패킷 크기 테이블
    static uint16_t GetPacketSize(MsgType type);

    SOCKET      _sock           = INVALID_SOCKET;
    ClientState _state          = ClientState::DISCONNECTED;
    int64_t     _connectReadyMs = 0;
    int64_t     _connectStartMs = 0;   // CONNECTING 진입 시각 (타임아웃 감지용)

    // 게임 상태
    bool        _ready          = false;
    int32_t     _playerId       = 0;
    float       _x              = 0.0f;
    float       _y              = 0.0f;
    int32_t     _speed          = 0;
    uint8_t     _direction      = 0;   // Direction enum (0=NONE, 1=UP ~ 4=RIGHT)
    bool        _moving         = false;

    // 서버에서 수신한 맵 크기 (S2C_ZONE_INFO)
    int32_t     _mapWidth       = 0;
    int32_t     _mapHeight      = 0;

    // 타이밍
    int64_t     _lastTickMs      = 0;
    int64_t     _lastHeartbeatMs = 0;
    // RTT 측정 (채팅 왕복): 서버가 발신자 본인에게도 S2C_CHAT을 돌려주는 것을 이용.
    // 한 번에 1개만 측정(single outstanding) → 보낸 채팅과 돌아온 채팅이 1:1 매칭.
    static constexpr int64_t RTT_PROBE_TIMEOUT_MS = 3000; // 프로브 유실 시 재무장 임계
    int64_t     _chatSentMs      = 0;  // RTT 프로브 송신 시각 (0 = 미측정 중)
    int64_t     _lastRttMs       = -1; // HandleChat에서 측정한 RTT (-1 = 미측정)
    int64_t     _lastRecvMs      = 0;  // OnRecv 시점 타임스탬프 (RTT 보정용)

    // 귓속말 — 더미 QA 용. 다시 붙어도 이어지게 ResetState 가 안 건드린다
    int         _index           = 0;
    int64_t     _devCharacterId  = 0;
    int64_t     _whisperUntilMs  = 0;  // 첫 틱에 정한다(0 = 아직)
    int         _whisperSeq      = 0;  // 말 끝의 순번 — 보낼 때마다 +1
    std::set<uint64_t> _whisperRecvSeen;   // 받은 귓속말(보낸 번호 · 순번) — 두 번 오면 겹침
    std::set<uint64_t> _whisperEchoSeen;   // 내 보냄 확인(나 · 순번)

    // 창고 — 더미 QA 용. 앞 셋은 다시 붙어도 이어진다(ResetState 가 안 건드린다) · 나머지는 접속마다 새로(ClearStorageSession)
    bool        _storageWorker   = false;
    bool        _keeperCounted   = false;  // 주모를 찾은 창고꾼 수는 더미마다 한 번만 센다
    int64_t     _storageUntilMs  = 0;      // 첫 틱에 정한다(0 = 아직)
    int32_t     _keeperId        = 0;      // 주모의 액터 번호(등장 엔트리의 playerId) — 0 = 아직 못 봄
    bool        _storageKnown    = false;  // 이번 접속에서 목록을 받았다 — 그 전엔 열기만 보낸다
    DummyItemView _bagView;                  // 가방 칸(창고 칸 번호 밑) · 빈 칸은 없다 — 버리기꾼도 쓴다
    DummyItemView _storeView;                // 창고 칸(STORAGE_SLOT_FIRST~)
    struct StoragePending
    {
        StorageOp op          = StorageOp::NONE;   // NONE = 기다리는 답 없음
        int       expect      = -1;                // -1 = 성공 기대 · 0 이상 = 그 StorageFail 로 거절 기대
        uint16_t  slot        = 0;                 // 거절 패킷이 돌려줄 칸(열기 0)
        int32_t   count       = 0;
        int32_t   itemId      = 0;                 // 옮기는 아이템 — 아래 합을 전부와 이 아이템만 둘로 본다(다른 아이템으로 바뀌면 개수가 맞아도 걸린다)
        int64_t   bagBefore   = 0;                 // 성공 판정 — 칸 패킷 두 장을 받은 뒤 가방 · 창고 합이 count 만큼 옮겨졌나
        int64_t   storeBefore = 0;
        int64_t   bagItemBefore   = 0;
        int64_t   storeItemBefore = 0;
        bool      gotBag      = false;
        bool      gotStore    = false;
        int64_t   sentMs      = 0;
    } _stPending;

    // 버리기 · 줍기 — 더미 QA 용. 앞 둘은 다시 붙어도 이어진다 · 나머지는 접속마다 새로(ClearDiscardSession)
    bool        _discardWorker   = false;
    int64_t     _discardUntilMs  = 0;      // 첫 틱에 정한다(0 = 아직) — 이 뒤엔 줍기만
    bool        _groundClean     = false;  // 멈춘 뒤 「2칸 안에 없음」을 들었다 — 더 안 줍는다
    std::map<int32_t, DummyItemCell> _ground;   // 보이는 땅 아이템 groundId → 무엇 몇 개(주우면 몇 개가 가방에 들어와야 하나)
    struct GroundPending
    {
        GroundOp  op     = GroundOp::NONE;     // NONE = 기다리는 답 없음
        int       expect = -1;                 // 버리기 — -1 = 성공 기대 · 0 이상 = 그 DiscardFail 로 거절 기대. 줍기는 늘 -1(답이 셋 다 정상이다)
        uint16_t  slot   = 0;
        DummyItemCell item;                    // 버리기 = 버릴 것 · 줍기 = 땅에서 사라진 것
        DummyItemView before;                  // 보내기 전 가방
        bool      gotSlot   = false;           // 내 칸 패킷
        bool      gotGround = false;           // 줍기 — 내가 주웠다고 땅에서 사라짐
        int64_t   sentMs    = 0;
    } _gdPending;

    // 가방 정리 — 더미 QA 용. 앞 넷은 다시 붙어도 이어진다 · 나머지는 접속마다 새로(ClearSortSession)
    bool               _sortWorker   = false;
    const DummyClient* _sortPartner  = nullptr;   // 거래 짝(없으면 거래를 안 한다)
    bool               _sortAsks     = false;     // 내가 신청하는 쪽
    int64_t            _sortUntilMs  = 0;         // 첫 틱에 정한다(0 = 아직)
    bool               _sortDirty    = false;     // 마지막 정리 뒤로 가방이 바뀌었다(입장 직후 포함) — 다음은 정리
    bool               _sortAgain    = false;     // 곧바로 한 번 더 — 바뀐 칸이 0 이어야 한다
    DummyItemCell      _dropped;                  // 내가 땅에 둔 것(한 번에 하나) · 개수 0 = 없음
    int64_t            _droppedMs    = 0;
    SortTrade          _trade        = SortTrade::NONE;
    uint16_t           _offerSlot    = 0;         // 올릴 칸 — 신청 전에 고른다(그 사이 가방이 안 바뀐다)
    DummyItemCell      _offer;                    // 올릴 아이템 · 개수
    int                _lockedSlot   = -1;        // 올려서 잠긴 내 칸 · -1 = 없음
    struct SortPending
    {
        SortOp             op        = SortOp::NONE;         // NONE = 기다리는 답 없음
        bool               again     = false;                // 정리 — 곧바로 한 번 더 보낸 것
        uint16_t           slot      = 0;                    // 정리 · 줍기 = 끝 표시의 칸 · 버리기 = 버린 칸
        DiscardFail        mark      = DiscardFail::COUNT;   // 끝 표시가 받아야 할 거절 사유
        DummyItemView      before;                           // 보내기 전 가방
        DummyItemView      want;                             // 답 뒤에 돼 있어야 할 가방(정리 · 버리기)
        std::set<uint16_t> touched;                          // 칸 패킷이 온 칸
        int                packets   = 0;                    // 칸 패킷 수 — touched 보다 많으면 같은 칸이 두 번 왔다
        bool               gotMark   = false;
        bool               markRight = false;
        bool               gotGround = false;                // 줍기 — 내가 주웠다고 땅에서 사라짐
        int64_t            sentMs    = 0;
    } _srPending;

    // 사냥 — 접속마다 새로(ClearMapHuntSession). 사냥꾼이 아니면 아무것도 안 채운다
    std::vector<MapHuntMonster> _mapHuntMonsters;        // 보이는 산 몬스터 — 한 맵에 수십이라 벡터를 훑는다
    std::vector<uint8_t>     _mapHuntBucket;          // 번호 아래 10비트 칸마다 그 칸의 몬스터 수 — 섹터 묶음 엔트리(대부분 사람)를 1바이트 읽기로 거른다. 첫 등장 때 만든다
    int32_t     _mapHuntTargetId       = 0;
    float       _mapHuntBestDist       = 0.0f;   // 지금 대상에게 가장 가까웠던 거리 — 이보다 가까워져야 「다가감」
    int64_t     _mapHuntProgressMs     = 0;      // 마지막으로 다가간(또는 닿아 있던) 시각
    int         _mapHuntMissStreak     = 0;      // 맞힘(DAMAGE) 없이 연달아 친 수
    int32_t     _mapHuntSkipId         = 0;      // 잠시 제쳐 둔 몬스터(하나만 기억)
    int64_t     _mapHuntSkipUntilMs    = 0;
    int32_t     _mapHuntLastAttackedId = 0;      // 마지막으로 친 몬스터 — 곁에서 죽으면 줍는다
    int64_t     _mapHuntLastAttackMs   = 0;
    int64_t     _mapHuntPickupAtMs     = 0;      // 0 = 줍기 없음
    int64_t     _mapHuntAdminAskMs     = 0;      // 0 = 아직 운영자 켜기를 안 보냄
    bool        _mapHuntAdmin          = false;  // S2C_ADMIN_LOGIN_OK 를 받았다
    int64_t     _mapHuntZoneRetryMs    = 0;      // 존 이동을 다시 보내도 되는 시각
    bool        _mapHuntVisited        = false;  // 이번 접속에서 사냥 맵에 들어간 적 있다 — 다음 도착은 재진입
    bool        _mapHuntDead           = false;
    int64_t     _mapHuntDeadMs         = 0;
    int32_t     _mapHuntJob            = 0;      // 내 직업(S2C_MY_JOB) — 원거리 직업이 되기 전엔 안 친다
    int64_t     _mapHuntJobRetryMs     = 0;      // 이 시각이 되면 직업 바꾸기를 (다시) 보낸다

    // 사냥 — 더미 QA 용. 앞 넷은 다시 붙어도 이어진다 · 나머지는 접속마다 새로(ClearHuntSession)
    bool        _huntWorker      = false;
    bool        _huntSeenCounted = false;  // 노릴 몬스터를 본 사냥꾼 수는 더미마다 한 번만 센다
    int64_t     _huntUntilMs     = 0;      // 첫 틱에 정한다(0 = 아직) — 이 뒤엔 줍기만
    int64_t     _huntPickedTotal = 0;      // 주운 개수 — 시험이 DB 의 그 사람 뱀 가죽과 견준다
    struct HuntSpot { float x = 0; float y = 0; };
    static HuntSpot HuntBoxSpotNear(const MMOStressConfig& config, float x, float y);    // 상자 안에서 (x,y)에 가장 가까운 칸의 가운데
    static bool HuntReachableFromBox(const MMOStressConfig& config, float x, float y);   // 그 칸에 서면 사거리(HUNT_REACH) 안인가 — 상자 밖 대상을 계속 붙들지
    struct HuntPile
    {
        DummyItemCell item;
        float   x       = 0;
        float   y       = 0;
        int64_t seenMs  = 0;   // 처음 본 시각(떨어진 때에 가깝다) — 막타 주인 우선 시간을 여기서 잰다
        int64_t retryAt = 0;   // 이 시각 전엔 안 고른다(남의 것 · 2칸 안에 없음)
    };
    std::map<int32_t, HuntSpot> _huntMobs;     // 보이는 노릴 몬스터 액터 번호 → 마지막으로 안 자리
    std::map<int32_t, HuntPile> _huntGround;   // 보이는 땅 아이템 groundId → 무엇 · 어디(고를 때만 상자 안으로 거른다)
    int32_t     _huntTarget      = 0;      // 지금 노리는 몬스터(0 = 없음)
    int64_t     _huntNextAttackMs = 0;     // 이 시각 전엔 공격을 안 보낸다(쿨타임 0.48초 + 틈)
    int64_t     _huntExpLast     = -1;     // 마지막 경험치 패킷의 누적값 — -1 = 이번 접속에서 아직 못 받음(첫 장은 입장 때 오는 기준값)
    struct HuntPending
    {
        bool          active    = false;   // 기다리는 줍기 답이 있다
        int32_t       groundId  = 0;       // 노린 더미(서버는 2칸 안의 주울 수 있는 가장 가까운 것을 고르므로 다른 것이 올 수 있다)
        DummyItemView before;              // 보내기 전 가방
        DummyItemCell item;                // 땅에서 사라진 것(주운 사람 = 나)
        bool          gotSlot   = false;
        bool          gotGround = false;
        int64_t       sentMs    = 0;
    } _htPending;

    // 포털 — 더미 QA 용. 앞 둘은 다시 붙어도 이어진다 · 나머지는 접속마다 새로(ClearPortalSession · on_map 게이지는 Disconnect 가 뺀다)
    const PortalRoute* _portalRoute   = nullptr;   // 포털꾼이면 매니저의 표
    int64_t     _portalUntilMs   = 0;      // 첫 틱에 정한다(0 = 아직) — 이 뒤엔 새로 걷거나 누르지 않는다
    int32_t     _mapId           = -1;     // 지금 맵(S2C_ZONE_INFO · ZONE_CHANGE_OK) — -1 = 모름
    bool        _ptEnteredCounted = false; // 접속 뒤 첫 존 정보를 셌다
    bool        _ptLostCounted   = false;  // 「두 포털 어느 맵에도 없음」은 접속마다 한 번
    int         _ptOnMap         = -1;     // on_map 게이지에 올려 둔 칸(PortalSlot) · -1 = 없음
    bool        _ptWalking       = false;  // 지금 맵의 포털 쪽으로 걷는 중
    bool        _ptSawMoving     = false;  // 그 걸음에서 서버가 「움직임」을 알렸다 — 그 뒤의 「섬」은 서버가 세운 것(벽)
    bool        _ptBagSeen       = false;  // 이번 접속의 가방 전체 · 돈을 받았다 — 그 뒤로 오는 가방 · 칸 · 돈 패킷은 「바뀜」으로 센다
    bool        _ptMoneySeen     = false;
    struct PortalPending
    {
        PortalKind kind     = PortalKind::NONE;   // NONE = 기다리는 답 없음
        int32_t    portalId = 0;
        int32_t    map      = -1;                 // USE — 도착해야 할 맵 · 자리
        float      x        = 0.0f;
        float      y        = 0.0f;
        int64_t    sentMs   = 0;
    } _ptPending;

    // 배후 이동 — 더미 QA 용(12-16). 앞 넷은 다시 붙어도 이어진다 · 나머지는 접속마다 새로(ClearBlinkSession)
    bool        _blinkWorker      = false;
    bool        _blinkSawCounted  = false;  // 몬스터를 본 배후꾼 수는 더미마다 한 번만 센다
    int64_t     _blinkUntilMs     = 0;      // 첫 틱에 정한다(0 = 아직) — 이 뒤엔 새로 안 보낸다
    int64_t     _blinkOkTotal     = 0;      // 성공 수 — 시험이 DB 마력(최대 − 비용 × 성공)과 견준다
    struct BlinkMob { float x = 0; float y = 0; bool stopped = false; };
    std::map<int32_t, BlinkMob> _blinkMobs;   // 보이는 몬스터 액터 번호 → 마지막으로 안 자리 · 멈춤
    int64_t     _blinkReadyMs     = 0;      // 이 시각 전엔 보통 시전을 안 보낸다(내 시전 방송 + cooldownMs + 틈)
    int64_t     _blinkCastMs      = 0;      // 마지막으로 내 시전 방송을 받은 시각 — 쿨타임 시험은 그 뒤 쿨타임이 넉넉히 남았을 때만
    bool        _blinkProbeArmed  = false;  // 다음 틱에 쿨타임 시험을 보낸다(성공 뒤 30%)
    int32_t     _mp               = -1;     // 마지막 S2C_ACTOR_MP 의 마력 — -1 = 이번 접속에서 아직 못 받음
    struct BlinkPending
    {
        BlinkKind kind      = BlinkKind::NONE;   // NONE = 기다리는 답 없음
        int32_t   target    = 0;
        int64_t   sentMs    = 0;
        float     mobX      = 0.0f;              // 보낸 순간 대상 자리 · 내 자리(내려선 자리 대조 — 4방향은 이 둘로 정한다)
        float     mobY      = 0.0f;
        float     fromX     = 0.0f;
        float     fromY     = 0.0f;
        bool      gotCast   = false;             // 시전 방송(나 · 그 스킬)을 받았다
        bool      gotSync   = false;             // 본인 자리 동기화를 받았다
    } _bkPending;

    // 장비 강화 — 더미 QA 용(12-16). 앞 넷은 다시 붙어도 이어진다 · 나머지는 접속마다 새로(ClearEnhanceSession)
    const EnhanceTableView* _enhanceTable = nullptr;   // 강화꾼이면 매니저의 표
    bool        _smithCounted     = false;  // 대장장이를 본 강화꾼 수는 더미마다 한 번만 센다
    int64_t     _enhanceUntilMs   = 0;      // 첫 틱에 정한다(0 = 아직) — 이 뒤엔 새 요청을 안 보낸다
    int64_t     _enhSpent         = 0;      // 이 더미가 강화에 쓴 돈 — 시험이 「DB 돈 = 2,000,000 − 쓴 돈」으로 견준다(E7)
    int32_t     _smithId          = 0;      // 대장장이 액터 번호(등장 엔트리의 playerId) — 0 = 아직 못 봄
    DummyItemView _enhCells;                // 가방 칸 · 착용 칸(900) — 창고는 없다. 빈 칸은 없다
    bool        _enhCellsKnown    = false;  // 이번 접속의 입장 목록을 받았다
    int64_t     _enhMoney         = -1;     // 마지막 S2C_MONEY — -1 = 이번 접속에서 아직 못 받음(첫 장은 입장 때 오는 기준값)
    int32_t     _enhAttack        = INT32_MIN;   // 마지막 S2C_MY_STATS 의 공격력 — 끼운 무기 강화 뒤 늘어난 몫을 본다
    std::map<std::pair<int32_t, int>, int> _enhLedger;   // (아이템, 단계) → 개수 — 입장 목록에서 세고 성공 때만 한 개를 L → L+1 로 옮긴다
    int64_t     _enhLastEquipMs   = 0;      // 지난 끼우기 — 서버 끼우기 대기(1초) 안에는 안 보낸다
    struct EnhancePending
    {
        EnhOp     op          = EnhOp::NONE;   // NONE = 기다리는 답 없음
        // 강화
        int       expect      = -1;            // -1 = 돈을 내는 답(성공 · 실패) 기대 · 2 이상 = 그 EnhanceResult 거절 기대
        int       expectLevel = 0;             // 거절의 결과 단계(@7) 기대 — 그 칸이 찬 가방 · 착용 칸이면 그 칸 단계, 아니면 0
        uint16_t  slot        = 0;
        int32_t   itemId      = 0;
        int       level       = 0;             // 보낸 단계(그 칸의 지금 단계라고 본 값)
        int64_t   cost        = 0;             // 표의 다음 단계 비용
        int32_t   attackDelta = 0;             // 표 attack(L+1) − attack(L) — 끼운 무기 성공 뒤 공격력이 늘 몫
        int64_t   moneyBefore = -1;
        int32_t   attackBefore = INT32_MIN;
        bool      gotResult   = false;
        bool      gotMoney    = false;
        int64_t   moneyAfter  = -1;
        int       slotPackets = 0;             // 강화 · 정리 · 끼우기의 답으로 받은 칸 패킷 수
        uint16_t  slotNo      = 0;             // 강화 — 받은 칸 패킷의 칸 · 값
        DummyItemCell slotCell;
        bool      waitStats   = false;         // 끼운 무기 성공 — S2C_MY_STATS 를 기다린다
        int64_t   resultMs    = 0;
        // 정리 · 끼우기
        DummyItemView before;                  // 보내기 전 칸
        DummyItemView want;                    // 끼우기 — 답 뒤에 돼 있어야 할 칸
        int64_t   equipDoneMs = 0;             // 끼우기 — 칸 패킷 둘을 다 받은 시각
        int64_t   sentMs      = 0;
    } _enPending;

    // 보호구 · 장신구 착용 칸 — 더미 QA 용(12-17). 앞 넷은 다시 붙어도 이어진다 · 나머지는 접속마다 새로(ClearEquipSession)
    const EquipTableView* _equipTable = nullptr;   // 장착꾼이면 매니저의 표
    int64_t     _eqUntilMs   = 0;              // 첫 틱에 정한다(0 = 아직) — 이 뒤엔 새 요청을 안 보낸다
    std::map<int32_t, int64_t> _eqSeed;        // 첫 입장 목록의 (아이템 → 개수) — 끼우기 · 빼기는 옮기기만 하니 끝까지 이 묶음이어야 한다
    int64_t     _eqLastOkMs  = 0;              // 지난 성공 — 서버 끼우기 대기(1초) 안에는 안 보낸다
    DummyItemView _eqCells;                    // 가방 칸 · 착용 칸 900~904 — 창고는 없다. 빈 칸은 없다
    bool        _eqCellsKnown = false;         // 이번 접속의 입장 목록을 받았다
    int32_t     _eqJob       = -1;             // S2C_MY_JOB — -1 = 이번 접속에서 아직 못 받음
    int32_t     _eqLevel     = -1;             // S2C_EXP 의 레벨
    int32_t     _eqAttack    = INT32_MIN;      // 마지막 S2C_MY_STATS
    int32_t     _eqDefense   = INT32_MIN;
    int32_t     _eqMaxHp     = -1;             // 입장 등장(CREATE_MY_PLAYER) · 내 S2C_ACTOR_STATS 의 최대 체력
    struct EquipPending
    {
        int       op          = -1;            // -1 = 기다리는 답 없음 · 0 끼우기 · 1 빼기
        int       expect      = -1;            // -1 = 성공(칸 패킷 둘) 기대 · 0~9 = 그 EquipFail 거절 기대
        uint16_t  slot        = 0;             // 요청에 실은 칸(거절은 이 번호를 그대로 돌려준다)
        int       part        = -1;            // 성공 기대 — 부위(0~4 · 지표 칸)
        uint16_t  toSlot      = 0;             // 성공 기대 — 두 칸과 그 뒤 값(빈 칸 = itemId 0)
        DummyItemCell toCell;
        uint16_t  fromSlot    = 0;
        DummyItemCell fromCell;
        int32_t   dAttack     = 0;             // 표로 센 능력치 차(새 mods − 옛 mods)
        int32_t   dDefense    = 0;
        int32_t   dMaxHp      = 0;
        int32_t   attackBefore  = INT32_MIN;
        int32_t   defenseBefore = INT32_MIN;
        int32_t   maxHpBefore   = -1;
        int       slotPackets = 0;
        bool      slotWrong   = false;         // 받은 칸 패킷이 두 칸 · 기대 값이 아니었다
        bool      gotStats    = false;         // 칸 패킷 뒤 S2C_MY_STATS 를 받았다
        int32_t   statsAttack = 0;
        int32_t   statsDefense = 0;
        bool      gotHp       = false;         // 칸 패킷 뒤 내 S2C_ACTOR_STATS 를 받았다
        int32_t   hpMax       = 0;
        int64_t   sentMs      = 0;
        int64_t   doneMs      = 0;             // 칸 패킷 둘을 다 받은 시각
        uint8_t   seen        = 0;             // 받은 칸 — bit 1 = 들어간 칸(to) · bit 2 = 비운 칸(from)
    } _eqPending;
    int         _eqCut       = 0;              // 답 전에 끊긴 요청 — 다음 틱에 「답 없음」으로 센다

    // 친구 목록 — 더미 QA 용(12-16). 앞 다섯은 다시 붙어도 이어진다 · 나머지는 접속마다 새로(ClearFriendSession)
    bool               _friendWorker   = false;
    const DummyClient* _frPeer[3]      = {};       // [0] · [1] = 고리 이웃(서로 추가할 수 있다) · [2] = 남(나를 절대 안 추가한다)
    const int64_t*     _frGoAtMs       = nullptr;  // 매니저의 「움직여도 되는 시각」(0 = 아직)
    std::set<int64_t>  _frLedger;                  // 내 친구 — ADDED · REMOVED 를 받을 때만 고친다(DB 가 정본 · 다시 붙어도 이어진다)
    int64_t            _frUntilMs      = 0;        // 첫 틱에 정한다(0 = 아직) — 이 뒤엔 새 요청 · 다시 접속을 안 한다
    int                _frWrongTurn    = 0;        // 일부러 틀림 넷의 차례
    bool               _frReloginCheck = false;    // 스스로 끊었다 — 다시 들어와 받은 첫 목록을 장부와 견준다
    bool               _frKnown        = false;    // 이번 접속에서 KNOWN 목록을 받았다 — 그 전엔 요청도 다시 접속도 안 한다
    bool               _frGotList      = false;    // 이번 접속의 첫 목록을 받았다
    int64_t            _frWaitSinceMs  = 0;        // KNOWN 목록을 기다리기 시작한 시각(0 = 아직)
    std::map<int64_t, bool> _frView;               // 서버가 보여 준 줄(번호 → 접속) — 목록이 갈아 끼우고 바뀜이 고친다
    struct FriendPending
    {
        int       op       = -1;                   // -1 = 기다리는 답 없음 · 0 add · 1 remove
        int       expect   = -1;                   // -1 = 성공(ADDED · REMOVED) 기대 · 1~9 = 그 FriendFail 기대
        int64_t   target   = 0;                    // 성공 기대 — 와야 할 줄 번호
        char16_t  name[CHAR_NAME_MAX_LEN] = {};    // 보낸 이름(거절은 이 이름을 그대로 돌려준다)
        int64_t   sentMs   = 0;
    } _frPending;

    // 결투 — 더미 QA 용(12-16). 앞 다섯은 다시 붙어도 이어진다 · 나머지는 접속마다 새로(ClearDuelSession)
    bool               _duelWorker        = false;
    const DummyClient* _duelPartner       = nullptr;   // 짝(없으면 아무것도 안 한다 — 홀로 남은 마지막 결투꾼)
    bool               _duelAsks          = false;     // 내가 도전자
    const int64_t*     _duelGoAtMs        = nullptr;   // 매니저의 「움직여도 되는 시각」(0 = 아직)
    int64_t            _duelUntilMs       = 0;         // 첫 틱에 정한다(0 = 아직) — 이 뒤엔 새 신청 · 일부러 끊기를 안 한다(열린 결투는 바닥까지 마저 친다)
    int                _duelWrongTurn     = 0;         // 일부러 틀림 둘(SELF · NO_TARGET)의 차례
    DuelState          _duelState         = DuelState::IDLE;
    int                _duelExpect        = -1;        // ASKED_WRONG — 와야 할 DuelFail
    int64_t            _duelSentMs        = 0;         // ASKED · ASKED_WRONG 에 들어간 시각
    int32_t            _duelOpponent      = 0;         // DUELING — START 가 알려 준 상대 액터 번호
    int64_t            _duelStartMs       = 0;
    int64_t            _duelLastAttackMs  = 0;         // 마지막으로 휘두름을 보낸 시각(0 = 아직)
    bool               _duelAttackInFlight = false;    // 보낸 휘두름의 메아리(S2C_ATTACK)를 아직 못 봤다
    bool               _duelLeaveThis     = false;     // 이 결투에서 일부러 끊는다(도전자만)
    int64_t            _duelLeaveAtMs     = 0;

    // 난수 생성기 (스레드 로컬이 아닌 인스턴스별)
    std::minstd_rand _rng{std::random_device{}()};

    CRingBufferST  _recvBuf{65535};
    CRingBufferST  _sendBuf{16384};
};
