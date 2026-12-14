#pragma once
#include "WinSockDef.h"
#include <cstdint>
#include <string>
#include <random>
#include <map>
#include <set>
#include "../../../ServerCore/Base/RingBuffer.h"
#include "../../../Shared/Protocol/Protocol.h"
#include "MMOStats.h"   // StatsLocal · DummyItemView(가방 · 창고 칸 장부)

struct MMOStressConfig;

enum class ClientState { DISCONNECTED, CONNECTING, CONNECTED };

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
    void HandleCreateBatch(StatsLocal& stats, const char* packet);
    void HandleInventory(StatsLocal& stats, const char* packet);
    void HandleInventorySlot(StatsLocal& stats, const char* packet);
    void HandleStorageList(StatsLocal& stats, const char* packet);
    void HandleStorageFail(StatsLocal& stats, const char* packet);
    void StorageTick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs);
    void SendStorage(StatsLocal& stats, StorageOp op, int32_t npc, uint16_t slot, int32_t count, int expect, int64_t nowMs);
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
    void SendDiscard(StatsLocal& stats, uint16_t slot, int32_t count, int expect, int64_t nowMs);
    void SendPickup(StatsLocal& stats, int64_t nowMs);
    void ClearDiscardSession();

    // 이동 로직
    void UpdateLocalPosition(float deltaTime, int mapWidth, int mapHeight);
    void SendMoveStart(StatsLocal& stats);
    void SendMoveStop(StatsLocal& stats);
    void SendHeartbeat(StatsLocal& stats);
    void SendEnterGame(StatsLocal& stats);
    void SendChat(StatsLocal& stats, int64_t nowMs);
    void SendZoneChange(StatsLocal& stats, int targetMapId);
    void SendWhisper(StatsLocal& stats, int clientCount);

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

    // 난수 생성기 (스레드 로컬이 아닌 인스턴스별)
    std::minstd_rand _rng{std::random_device{}()};

    CRingBufferST  _recvBuf{65535};
    CRingBufferST  _sendBuf{16384};
};
