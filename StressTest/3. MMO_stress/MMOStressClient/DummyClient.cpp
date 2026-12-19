#include "DummyClient.h"
#include <Windows.h>
#include <cstring>
#include <cstddef>  // offsetof
#include <cmath>    // std::sqrt · std::fabs(사냥꾼 거리)
#include <cfloat>   // FLT_MAX
#include <iterator> // std::advance(창고꾼이 찬 칸 고르기)
#include <vector>
#include "MMOStats.h"
#include "MMOStressConfig.h"

// 창고꾼(더미 QA) — 상수는 시험(Tests/BotTest/DummyQaTest.cpp)과 맞춘다
namespace
{
    constexpr uint16_t KEEPER_NPC_ID     = 2;      // 주막 주모 — NpcTable.csv storage 1 · 맵 0 (68,38) 반경 10. 시험이 창고꾼의 캐릭터 행을 그 곁에 심는다
    constexpr int      STORAGE_WRONG_PCT = 10;     // 일부러 틀리는 몫(%) — NPC 번호 0(no_npc) · 개수 밖(bad_count) · 빈 창고 칸(bad_slot) · 찬 칸에 다른 아이템 번호(item_changed) 넷을 고루
    constexpr int64_t  STORAGE_ANSWER_MS = 5000;   // 답을 이만큼 못 받으면 「답 없음」으로 세고 다음 요청으로(마을 한 곳 왕복은 수 ms)
    // 버리기꾼(더미 QA)
    constexpr int      DISCARD_WRONG_PCT  = 10;    // 일부러 틀리는 몫(%) — 개수 밖(bad_count) · 빈 가방 칸(bad_slot) · 찬 칸에 다른 아이템 번호(item_changed) 셋을 고루
    constexpr int      DISCARD_PCT        = 45;    // 버리기 몫(%) · 나머지는 줍기 — 줍기가 더 많아야 땅에 안 쌓인다(60초 남으면 사라져 개수가 샌다)
    constexpr uint16_t DISCARD_EMPTY_SLOT = 119;   // 쓰는 탭 마지막 칸 — 버리기꾼의 금창약은 늘 첫 칸이라 빈 칸이다
    constexpr int64_t  GROUND_ANSWER_MS   = 5000;
    constexpr int64_t  GROUND_SETTLE_MS   = 2000;  // 멈춘 뒤 이만큼 지나 들은 「없음」만 믿는다 — 짝은 램프업 차이(수백 ms)만큼 늦게까지 버린다
    // 정리꾼(더미 QA)
    constexpr int64_t  SORT_ANSWER_MS     = 5000;
    constexpr int      SORT_AGAIN_PCT     = 20;    // 정리 뒤 곧바로 한 번 더 보내는 몫(%) — 이미 정리된 가방은 칸 패킷이 0 이어야 한다
    constexpr int      SORT_TRADE_PCT     = 30;    // 신청하는 쪽이 정리 대신 거래부터 여는 몫(%) — 올린 칸이 잠긴 채 정리한다
    constexpr int64_t  SORT_DROP_HOLD_MS  = 5000;  // 땅에 둔 지 이만큼 지나면 줍기부터(60초 뒤 사라져 개수가 샌다)
    constexpr uint16_t SORT_EMPTY_SLOT    = 119;   // 소비 탭 마지막 칸 — 심는 소비 아이템이 몇 칸뿐이라 늘 비어 있다
    struct SortTabRange { uint16_t first; uint16_t slots; int32_t max; };
    constexpr SortTabRange SORT_TABS[] = { { 0, 20, 1 }, { 100, 20, 99 }, { 200, 20, 99 } };   // 장비 · 소비 · 기타 — 한 칸 한도는 심는 아이템의 것(ItemTable.csv maxStack)
    // 사냥꾼(HuntMapId > 0) — 서버 값은 MMOServer Combat.h · Combat.cpp · MoveHandler.cpp 에서 읽었다
    constexpr int64_t HUNT_ATTACK_MS       = 520;    // 공격 간격 — 서버 쿨타임 12틱 × 40ms = 480ms(Combat.h ATTACK_COOLDOWN_FRAMES)에 틱 하나만큼 여유. 딱 맞추면 틱 흔들림에 쿨타임 거절로 샌다
    constexpr float   HUNT_REACH           = 1.2f;   // 이 거리 안이면 멈춰 친다 — 서버 사거리 1.5(Combat.h ATTACK_RANGE · 사람과 멧돼지 몸 반지름 0)에서
                                                     //   몬스터가 한 틱에 걷는 거리(속도 6 × 0.04 = 0.24)와 자리 어림 오차만큼 뺀 값
    constexpr float   HUNT_AXIS_DONE       = 0.5f;   // 한 축으로 걷다가 그 축에 이만큼(칸)만 남으면 다른 축으로 꺾는다(ㄱ자) — 큰 축을 틱마다 다시 고르면 대각선 근처에서 틱마다 꺾어 걷기 시작 패킷이 쏟아진다
    constexpr float   HUNT_RETARGET        = 1.0f;   // 더 가까운 몬스터가 이만큼(칸) 넘게 가까울 때만 대상을 바꾼다 — 거리가 비슷한 둘 사이를 틱마다 오가지 않게
    constexpr float   HUNT_PROGRESS        = 0.25f;  // 「다가감」 — 가장 가까웠던 거리보다 이만큼(칸) 줄어야 센다
    constexpr int64_t HUNT_STALL_MS        = 2000;   // 이만큼 다가가지 못하면(막힌 칸 · 몬스터가 같이 걸음) 그 대상을 제쳐 둔다
    constexpr int     HUNT_MISS_LIMIT      = 4;      // 맞힘(DAMAGE) 없이 이만큼 연달아 쳤으면 제쳐 둔다 — 앞을 못 잡았거나(막혀 못 돎) 내 자리 어림이 틀렸다
    constexpr int64_t HUNT_SKIP_MS         = 5000;   // 제쳐 두는 시간 — 그동안 다른 몬스터를 고르거나 돌아다니며 자리를 바꾼다
    constexpr int64_t HUNT_ZONE_RETRY_MS   = 2000;   // 존 이동을 다시 보내는 간격 — 거절이면 사유를 세고 이 뒤에 다시
    constexpr int64_t HUNT_ZONE_JITTER_MS  = 1000;   // 위 간격에 더하는 흔들기 — 같은 때 죽은 더미들이 한 틱에 몰려 보내지 않게
    constexpr int64_t HUNT_ADMIN_WAIT_MS   = 3000;   // 운영자 켜짐 답을 이만큼 기다린 뒤엔 답이 없어도 존 이동을 보낸다(AllowDevAdmin=0 서버면 사유 3 으로 거절돼 지표에 남는다)
    constexpr int64_t HUNT_PICKUP_DELAY_MS = 200;    // 죽음 뒤 이만큼 있다 줍는다 — 땅 아이템 생성은 죽음 뒤에 온다
    constexpr float   HUNT_PICKUP_DIST     = 2.0f;   // 서버 줍기 반경 2칸(Protocol.h PickupFail::NO_ITEM)
    constexpr float   HUNT_PREDICT_MAX_SEC = 3.0f;   // 걷는 몬스터 자리를 앞으로 미는 상한 — 배회는 1~3초라 멈춤을 놓쳤어도 이 뒤로는 안 민다
    constexpr int64_t HUNT_DEAD_MAX_MS     = 30000;  // 부활(RESPAWN)을 놓쳤어도 이만큼 지나면 다시 움직인다(부활은 3초 — Combat.h RESPAWN_DELAY_FRAMES)
    constexpr size_t  HUNT_MAX_MONSTERS    = 255;    // 아는 몬스터 상한 — 칸마다 센 수(uint8)가 넘치지 않게
    constexpr size_t  HUNT_BUCKETS         = 1024;   // 번호 아래 10비트 — 몬스터 수십이면 사람 엔트리가 몬스터 칸에 걸리는 몫이 몇 %

    // 서버가 앞으로 볼 방향 — 차이(dx, dy)와 내적이 가장 큰 쪽. 서버 판정은 「바라보는 쪽 단위벡터와 내적 > 0 이고 거리 ≤ 사거리」라(Combat.cpp IsInAttackRange)
    //   큰 축을 고르면 내적 = 큰 축 성분 ≥ 거리 / √2 로 늘 양수다. 같으면 가로(Actor.h DirectionFromDelta 와 같은 쪽)
    uint8_t HuntFaceDir(float dx, float dy)
    {
        if (std::fabs(dx) >= std::fabs(dy))
            return dx >= 0.0f ? 4 : 3;   // RIGHT : LEFT
        return dy >= 0.0f ? 2 : 1;       // DOWN : UP
    }
}
static_assert(sizeof(SORT_TABS) / sizeof(SORT_TABS[0]) == MMOStats::SORT_TABS && sizeof(INV_TAB_RANGES) / sizeof(INV_TAB_RANGES[0]) == MMOStats::SORT_TABS,
              "가방 탭을 늘렸으면 더미 지표 칸(MMOStats) · 탭 이름(StressMonitorServer) · 시험도");
static_assert(MMOStats::DISCARD_FAIL_SLOTS == static_cast<int>(DiscardFail::COUNT) && MMOStats::PICKUP_FAIL_SLOTS == static_cast<int>(PickupFail::COUNT),
              "버리기 · 줍기 거절 사유를 늘렸으면 더미 지표 칸(MMOStats) · 사유 이름(StressMonitorServer) · 시험도");
static_assert(MMOStats::STORAGE_FAIL_SLOTS == static_cast<int>(StorageFail::COUNT), "창고 거절 사유를 늘렸으면 더미 지표 칸(MMOStats) · 사유 이름(StressMonitorServer) · 시험도");

// ─────────────────────────────────────────────────────────────────
// 유틸
// ─────────────────────────────────────────────────────────────────
int64_t DummyClient::NowMs()
{
    // QueryPerformanceCounter 기반 ms. GetTickCount64는 분해능이 15~16ms라
    // (timeBeginPeriod(1)로도 안 바뀜 — 실측 확인) RTT가 0/15/16ms로 양자화돼
    // 히스토그램 하위 버킷이 무의미해진다. QPC는 syscall이 아니라 비용도 낮다.
    static const int64_t s_freq = []() -> int64_t {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);   // Win7+ 항상 성공
        return f.QuadPart;
    }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    // 곱셈 먼저로 ms 정밀도 보존 (부팅 이후 단조 증가, 상대 비교만 사용)
    return c.QuadPart * 1000 / s_freq;
}

void DummyClient::CloseSocket()
{
    if (_sock != INVALID_SOCKET)
    {
        closesocket(_sock);
        _sock = INVALID_SOCKET;
    }
}

void DummyClient::ResetState()
{
    _ready          = false;
    _playerId       = 0;
    _x              = 0.0f;
    _y              = 0.0f;
    _speed          = 0;
    _direction      = 0;
    _moving         = false;
    _lastTickMs      = 0;
    _lastHeartbeatMs = 0;
    _chatSentMs      = 0;
    _lastRttMs       = -1;
    _lastRecvMs      = 0;   // 재접속 세션의 첫 OnRecv가 "끊겨 있던 시간"을 gap으로 세지 않도록
    _mapId           = -1;
    _recvBuf.Clear();
    _sendBuf.Clear();
    ClearStorageSession();
    ClearDiscardSession();
    ClearSortSession();
    ClearHuntSession();
}

void DummyClient::ClearHuntMonsters()
{
    _huntMonsters.clear();
    if (!_huntBucket.empty())
        std::memset(_huntBucket.data(), 0, _huntBucket.size());
    _huntTargetId       = 0;
    _huntLastAttackedId = 0;
    _huntPickupAtMs     = 0;
    _huntSkipId         = 0;
}

void DummyClient::ClearHuntSession()
{
    ClearHuntMonsters();
    _huntBestDist     = 0.0f;
    _huntProgressMs   = 0;
    _huntMissStreak   = 0;
    _huntSkipUntilMs  = 0;
    _huntLastAttackMs = 0;
    _huntAdminAskMs   = 0;
    _huntAdmin        = false;   // 운영자는 접속에 붙는다 — 다시 붙으면 다시 켠다
    _huntZoneRetryMs  = 0;
    _huntVisited      = false;
    _huntDead         = false;
    _huntDeadMs       = 0;
}

void DummyClient::ClearDiscardSession()
{
    _ground.clear();
    _groundClean = false;
    _gdPending   = GroundPending{};
}

void DummyClient::ClearStorageSession()
{
    _keeperId     = 0;
    _storageKnown = false;
    _bagView.clear();
    _storeView.clear();
    _stPending    = StoragePending{};
}

void DummyClient::Disconnect(StatsLocal& stats, int reconnectDelayMs)
{
    if (_state == ClientState::CONNECTED)
    {
        stats.connectedDelta -= 1;
        if (_ready)
            stats.readyDelta -= 1;
    }
    if (_stPending.op != StorageOp::NONE)
        stats.storageNoAnswer += 1;   // 끊겨서 답을 못 받은 창고 요청 — ResetState 가 지우기 전에 센다
    if (_gdPending.op != GroundOp::NONE)
        stats.groundNoAnswer += 1;
    CountSortNoAnswer(stats);

    CloseSocket();
    _state          = ClientState::DISCONNECTED;
    _connectReadyMs = NowMs() + reconnectDelayMs;
    ResetState();
}

bool DummyClient::IsReadyToConnect(int64_t nowMs) const
{
    return _state == ClientState::DISCONNECTED && nowMs >= _connectReadyMs;
}

// ─────────────────────────────────────────────────────────────────
// 연결
// ─────────────────────────────────────────────────────────────────
void DummyClient::StartConnect(const std::string& ip, int port,
                               StatsLocal& stats, int reconnectDelayMs)
{
    _sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (_sock == INVALID_SOCKET)
    {
        stats.connectFail += 1;
        _connectReadyMs = NowMs() + reconnectDelayMs;
        return;
    }

    // 논블로킹 모드
    u_long mode = 1;
    ioctlsocket(_sock, FIONBIO, &mode);

    // 소켓 옵션
    int bufSize = 65536;
    setsockopt(_sock, SOL_SOCKET, SO_SNDBUF,    (char*)&bufSize, static_cast<int>(sizeof(bufSize)));
    setsockopt(_sock, SOL_SOCKET, SO_RCVBUF,    (char*)&bufSize, static_cast<int>(sizeof(bufSize)));
    int noDelay = 1;
    setsockopt(_sock, IPPROTO_TCP, TCP_NODELAY, (char*)&noDelay, static_cast<int>(sizeof(noDelay)));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(static_cast<u_short>(port));
    inet_pton(AF_INET, ip.c_str(), &addr.sin_addr);

    int result = connect(_sock, reinterpret_cast<sockaddr*>(&addr),
                         static_cast<int>(sizeof(addr)));
    int err    = WSAGetLastError();

    if (result == 0 || err == WSAEWOULDBLOCK || err == WSAEINPROGRESS)
    {
        _state = ClientState::CONNECTING;
        _connectStartMs = NowMs();
    }
    else
    {
        stats.connectFail += 1;
        CloseSocket();
        _connectReadyMs = NowMs() + reconnectDelayMs;
    }
}

void DummyClient::OnConnected(StatsLocal& stats, int reconnectDelayMs)
{
    // SO_ERROR 확인 (writable이어도 실패일 수 있음)
    int sockErr = 0;
    int optLen  = static_cast<int>(sizeof(sockErr));
    getsockopt(_sock, SOL_SOCKET, SO_ERROR, (char*)&sockErr, &optLen);

    if (sockErr != 0)
    {
        OnConnectFailed(stats, reconnectDelayMs);
        return;
    }

    _state = ClientState::CONNECTED;
    stats.connectedDelta += 1;
    stats.connectTotal += 1;
    ResetState();

    // 입장 요청 — 접속 직후 한 번. 서버가 이걸 받아야 캐릭터를 불러온다(USE_LOGIN).
    //   ResetState 가 송신 버퍼를 비우므로 반드시 그 뒤에 넣는다.
    SendEnterGame(stats);
}

void DummyClient::OnConnectFailed(StatsLocal& stats, int reconnectDelayMs)
{
    stats.connectFail += 1;
    CloseSocket();
    _state          = ClientState::DISCONNECTED;
    _connectReadyMs = NowMs() + reconnectDelayMs;
}

// ─────────────────────────────────────────────────────────────────
// 수신
// ─────────────────────────────────────────────────────────────────
void DummyClient::OnRecv(StatsLocal& stats, int reconnectDelayMs)
{
    // 오버플로 진단: 갱신 "전" 값이 직전 수신 시각이다(0 = 이 세션의 첫 수신 → 경과 0으로 둔다).
    // _lastRecvMs 갱신 시점 자체는 옛 코드와 같아 RTT 계산(HandleChat)에 영향 없다.
    const int64_t nowMs = NowMs();
    const int64_t gapMs = (_lastRecvMs > 0) ? (nowMs - _lastRecvMs) : 0;
    _lastRecvMs = nowMs;

    char buf[4096];
    int64_t chunkBytes = 0;   // 이번 OnRecv가 커널에서 꺼낸 총 바이트
    int64_t recvCalls  = 0;   // 이번 OnRecv의 recv 호출 횟수

    // WOULDBLOCK까지 반복 수신 — 커널 버퍼에 4096B 이상 쌓여 있을 때 대응
    while (true)
    {
        int bytes = recv(_sock, buf, static_cast<int>(sizeof(buf)), 0);
        recvCalls += 1;

        if (bytes > 0)
        {
            stats.recvBytes += bytes;
            chunkBytes += bytes;   // 링 적재 실패분도 "커널에서 꺼낸 양"이므로 포함
            if (_recvBuf.Enqueue(buf, static_cast<size_t>(bytes)) == 0)
            {
                // 링버퍼 오버플로우
                stats.recvBufferOverflow += 1;
                stats.ovfGapMsSum  += gapMs;
                stats.ovfBytesSum  += chunkBytes;
                stats.ovfRecvCalls += recvCalls;
                stats.RecordRecvChunk(gapMs, chunkBytes);
                Disconnect(stats, reconnectDelayMs);
                return;
            }
            continue;
        }

        stats.RecordRecvChunk(gapMs, chunkBytes);

        if (bytes == 0)
        {
            stats.disconnectFromServer += 1;
            Disconnect(stats, reconnectDelayMs);
            return;
        }

        // bytes < 0 (SOCKET_ERROR)
        int err = WSAGetLastError();
        if (err == WSAEWOULDBLOCK) return;  // 정상: 더 이상 읽을 데이터 없음

        stats.disconnectFromServer += 1;
        Disconnect(stats, reconnectDelayMs);
        return;
    }
}

// ─────────────────────────────────────────────────────────────────
// 패킷 크기 테이블
// ─────────────────────────────────────────────────────────────────
uint16_t DummyClient::GetPacketSize(MsgType type)
{
    switch (type)
    {
    case MsgType::S2C_ZONE_INFO:           return sizeof(MSG_S2C_ZONE_INFO);
    case MsgType::S2C_CREATE_MY_PLAYER:    return sizeof(MSG_S2C_CREATE_MY_PLAYER);
    case MsgType::S2C_CREATE_OTHER_PLAYER: return sizeof(MSG_S2C_CREATE_OTHER_PLAYER);
    case MsgType::S2C_DELETE_PLAYER:       return sizeof(MSG_S2C_DELETE_PLAYER);
    case MsgType::S2C_MOVE_START:          return sizeof(MSG_S2C_MOVE_START);
    case MsgType::S2C_MOVE_STOP:           return sizeof(MSG_S2C_MOVE_STOP);
    case MsgType::S2C_CHAT:               return static_cast<uint16_t>(offsetof(MSG_S2C_CHAT, message) + sizeof(ChatChar)); // 가변 길이: 최소 크기
    case MsgType::S2C_SECTOR_UPDATES:     return static_cast<uint16_t>(offsetof(MSG_S2C_SECTOR_UPDATES, entries));        // 가변 길이: 최소 = header+count
    case MsgType::S2C_CREATE_PLAYER_BATCH: return static_cast<uint16_t>(offsetof(MSG_S2C_CREATE_PLAYER_BATCH, entries));  // 가변 길이: 최소 = header+count
    case MsgType::S2C_DELETE_PLAYER_BATCH: return static_cast<uint16_t>(offsetof(MSG_S2C_DELETE_PLAYER_BATCH, entries));  // 가변 길이: 최소 = header+count
    case MsgType::S2C_SYNC_POSITION:      return sizeof(MSG_S2C_SYNC_POSITION);
    case MsgType::S2C_ZONE_CHANGE_OK:     return sizeof(MSG_S2C_ZONE_CHANGE_OK);
    case MsgType::S2C_ZONE_CHANGE_FAIL:   return sizeof(MSG_S2C_ZONE_CHANGE_FAIL);
    // USE_COMBAT: 전투 패킷 — 더미는 내용을 쓰지 않지만 크기는 알아야 한다.
    //   모르는 타입이면 아래 default가 0을 돌려주고, 0은 packetParseFail → Disconnect라
    //   전투 패킷이 섹터에 뿌려지는 순간 더미가 전부 떨어진다.
    case MsgType::S2C_ATTACK:             return sizeof(MSG_S2C_ATTACK);
    case MsgType::S2C_DAMAGE:             return sizeof(MSG_S2C_DAMAGE);
    case MsgType::S2C_DEATH:              return sizeof(MSG_S2C_DEATH);
    case MsgType::S2C_RESPAWN:            return sizeof(MSG_S2C_RESPAWN);
    case MsgType::S2C_ACTOR_STATS:        return sizeof(MSG_S2C_ACTOR_STATS);
    // USE_EXP: 경험치·레벨 — 위 전투 패킷과 같은 이유로 크기만 등록한다.
    //   ★ 더미는 몬스터를 안 잡지만 이 패킷을 반드시 받는다 — 스폰 직후 본인에게 한 장 간다.
    //     빠뜨리면 전투가 없어도 더미 전원이 접속하자마자 떨어진다.
    case MsgType::S2C_EXP:                return sizeof(MSG_S2C_EXP);
    // USE_INVENTORY: 가방 — 위와 같은 이유로 크기만 등록한다.
    //   ★ 더미는 아이템을 안 받지만 S2C_INVENTORY 는 반드시 받는다 — 빈 가방이라도 입장 때 한 장 간다.
    //     빠뜨리면 더미 전원이 접속하자마자 떨어진다. 가변 길이라 최소 = header+count.
    case MsgType::S2C_INVENTORY:          return static_cast<uint16_t>(offsetof(MSG_S2C_INVENTORY, entries));
    case MsgType::S2C_INVENTORY_SLOT:     return sizeof(MSG_S2C_INVENTORY_SLOT);
    case MsgType::S2C_USE_ITEM_FAIL:      return sizeof(MSG_S2C_USE_ITEM_FAIL);   // 더미는 아이템을 안 쓰지만 등록은 해 둔다
    // USE_DROP: 땅의 아이템 — 위와 같은 이유로 크기만 등록한다.
    //   ★ 더미는 공격을 안 해서 스스로 드랍을 만들지 않지만, 옆에서 사람이 뱀을 잡으면 CREATE·DELETE 가 온다.
    //     빠뜨리면 그 순간 근처 더미가 전부 떨어진다. 버리기 · 줍기는 버리기꾼 · 정리꾼만 하니(DiscardEveryN · SortEveryN > 0) 거절 둘은 그때만 온다.
    case MsgType::S2C_GROUND_ITEM_CREATE: return sizeof(MSG_S2C_GROUND_ITEM_CREATE);
    case MsgType::S2C_GROUND_ITEM_DELETE: return sizeof(MSG_S2C_GROUND_ITEM_DELETE);
    case MsgType::S2C_PICKUP_FAIL:        return sizeof(MSG_S2C_PICKUP_FAIL);
    case MsgType::S2C_ITEM_DISCARD_FAIL:  return sizeof(MSG_S2C_ITEM_DISCARD_FAIL);
    // USE_COMBAT · USE_EQUIP: 스탯·장착 — 위와 같은 이유로 크기만 등록한다.
    //   ★ S2C_MY_STATS 는 더미도 반드시 받는다 — 입장 때 본인에게 한 장 간다(S2C_EXP 와 같은 함정).
    //     빠뜨리면 더미 전원이 접속하자마자 떨어진다. 끼우기는 안 하니 EQUIP_FAIL 은 올 일이 없지만 등록은 해 둔다.
    case MsgType::S2C_MY_STATS:           return sizeof(MSG_S2C_MY_STATS);
    case MsgType::S2C_EQUIP_FAIL:         return sizeof(MSG_S2C_EQUIP_FAIL);
    // USE_SKILL: 스킬 — 위와 같은 이유로 크기만 등록한다.
    //   ★ 더미는 스킬을 안 쓰지만 SKILL_CAST 는 받는다 — 옆에서 사람이 시전하면 주변에 방송된다.
    //     빠뜨리면 그 순간 근처 더미가 전부 떨어진다. SKILL_FAIL 은 본인에게만 가서 올 일이 없지만 등록은 해 둔다.
    case MsgType::S2C_SKILL_CAST:         return sizeof(MSG_S2C_SKILL_CAST);
    case MsgType::S2C_SKILL_FAIL:         return sizeof(MSG_S2C_SKILL_FAIL);
    //   ★ SKILL_CANCEL 도 SKILL_CAST 처럼 옆 사람이 외우던 주문이 끊기면 주변에 방송된다(12-09) — 빠뜨리면 근처 더미가 떨어진다.
    case MsgType::S2C_SKILL_CANCEL:       return sizeof(MSG_S2C_SKILL_CANCEL);
    //   ★ S2C_ACTOR_MP 는 더미도 반드시 받는다 — 입장 때 본인에게 한 장 간다(S2C_MY_STATS 와 같은 함정).
    //     빠뜨리면 더미 전원이 접속하자마자 떨어진다.
    case MsgType::S2C_ACTOR_MP:           return sizeof(MSG_S2C_ACTOR_MP);
    // USE_COMBAT: 지속 효과 — 본인에게만 가고 더미는 스킬을 안 써서 올 일이 없지만, 전례대로 크기만 등록한다.
    case MsgType::S2C_ACTOR_BUFF:         return sizeof(MSG_S2C_ACTOR_BUFF);
    // USE_SKILL: 남은 쿨타임 — 본인에게만, 쿨타임이 남은 채 들어오거나 존을 넘을 때만 온다. 더미는 스킬을 안 써서 올 일이 없지만 위와 같은 전례대로 크기만 등록한다.
    case MsgType::S2C_SKILL_COOLDOWN_REMAIN: return sizeof(MSG_S2C_SKILL_COOLDOWN_REMAIN);
    // 이동 속도 — 주변 방송이라 운영자가 곁에서 /gm 을 켜고 끄거나 곁의 사람에게 속도 버프가 걸리고 풀리면 더미도 받는다.
    //   ★ 빠뜨리면 그 순간 근처 더미가 전부 떨어진다(SKILL_CAST 와 같은 함정).
    case MsgType::S2C_ACTOR_SPEED:        return sizeof(MSG_S2C_ACTOR_SPEED);
    // USE_PARTY: 파티 — 더미는 파티를 맺지 않지만(요청에 답을 안 한다) 사람이 화면에서 더미를 눌러 초대하면 S2C_PARTY_ASK 가 오고,
    //   시간이 지나면 S2C_PARTY_ASK_END 가 온다. ★ 빠뜨리면 그 더미가 떨어진다. 나머지 셋은 올 일이 없지만 전례대로 크기만 등록한다.
    case MsgType::S2C_PARTY_ASK:          return sizeof(MSG_S2C_PARTY_ASK);
    case MsgType::S2C_PARTY_ASK_END:      return sizeof(MSG_S2C_PARTY_ASK_END);
    case MsgType::S2C_PARTY_NOTICE:       return sizeof(MSG_S2C_PARTY_NOTICE);
    case MsgType::S2C_PARTY_INFO:         return static_cast<uint16_t>(offsetof(MSG_S2C_PARTY_INFO, entries));   // 가변 길이: 최소 = 머리(인원 0)
    case MsgType::S2C_PARTY_MEMBER:       return sizeof(MSG_S2C_PARTY_MEMBER);
    // USE_INVENTORY: 돈 — ★ 입장 때 본인에게 가방 전체 바로 뒤 한 장 간다(S2C_INVENTORY · S2C_MY_STATS 와 같은 함정).
    //   빠뜨리면 더미 전원이 접속하자마자 떨어진다. 더미는 줍기·사고팔기를 안 해서 그 뒤로는 올 일이 없다.
    case MsgType::S2C_MONEY:              return sizeof(MSG_S2C_MONEY);
    // USE_SHOP: 사고팔기 거절 — 더미는 상점에 요청을 안 보내 올 일이 없지만 전례대로 크기만 등록한다.
    case MsgType::S2C_SHOP_FAIL:          return sizeof(MSG_S2C_SHOP_FAIL);
    // USE_TRADE: 거래 — 정리꾼(SortEveryN > 0)만 짝과 거래창을 연다. 나머지 더미는 거래를 하지 않지만(신청에 답을 안 한다) 사람이 화면에서 더미를 눌러 신청하면 S2C_TRADE_ASK 가 오고,
    //   시간이 지나면 S2C_TRADE_ASK_END 가 온다. ★ 빠뜨리면 그 더미가 떨어진다(파티와 같은 함정). 나머지 셋은 정리꾼에게만 온다.
    case MsgType::S2C_TRADE_ASK:          return sizeof(MSG_S2C_TRADE_ASK);
    case MsgType::S2C_TRADE_ASK_END:      return sizeof(MSG_S2C_TRADE_ASK_END);
    case MsgType::S2C_TRADE_STATE:        return sizeof(MSG_S2C_TRADE_STATE);
    case MsgType::S2C_TRADE_END:          return sizeof(MSG_S2C_TRADE_END);
    case MsgType::S2C_TRADE_FAIL:         return sizeof(MSG_S2C_TRADE_FAIL);
    // USE_EQUIP: 겉모습 — 더미는 무기를 안 끼지만, 무기를 든 사람이 곁에 나타나거나 곁에서 끼우고 벗으면 받는다(주변 방송).
    //   ★ 빠뜨리면 그 순간 근처 더미가 전부 떨어진다(ACTOR_SPEED 와 같은 함정). 읽고 버린다(아래 default)
    case MsgType::S2C_ACTOR_LOOK:         return sizeof(MSG_S2C_ACTOR_LOOK);
    // 내 직업 — ★ 입장 때 본인에게 반드시 한 장 간다. 빠뜨리면 더미 전원이 접속하자마자 떨어진다(MY_STATS 와 같은 함정). 더미는 안 고른다(0 그대로)
    case MsgType::S2C_MY_JOB:             return sizeof(MSG_S2C_MY_JOB);
    // 기술 효과 대상 — 사람이 곁에서 회복·남에게 거는 버프를 쓰면 온다. ★ 빠뜨리면 근처 더미가 전부 떨어진다(SKILL_CAST 와 같은 함정)
    case MsgType::S2C_SKILL_EFFECT:       return sizeof(MSG_S2C_SKILL_EFFECT);
    // 이름 — 이름 있는 사람이 곁에 나타나면 온다. ★ 빠뜨리면 그 순간 근처 더미가 전부 떨어진다(ACTOR_LOOK 과 같은 함정).
    //   MY_NAME · MY_LOOK 은 더미 자신에게는 안 온다(더미는 개발용 입장으로 들어와 이름·몸이 없다) — 등록은 같은 표에 나란히 둔다.
    case MsgType::S2C_MY_NAME:            return sizeof(MSG_S2C_MY_NAME);
    case MsgType::S2C_ACTOR_NAME:         return sizeof(MSG_S2C_ACTOR_NAME);
    case MsgType::S2C_MY_LOOK:            return sizeof(MSG_S2C_MY_LOOK);
    // USE_MAIL: 우편 — 더미는 개발용 입장으로 들어와 우편이 전부 거절되고 입장 때 수도 안 와 올 일이 없다. 등록은 같은 까닭(전례)
    case MsgType::S2C_MAIL_LIST:          return static_cast<uint16_t>(offsetof(MSG_S2C_MAIL_LIST, lines));   // 가변 길이 — 머리 크기
    case MsgType::S2C_MAIL_BODY:          return sizeof(MSG_S2C_MAIL_BODY);
    case MsgType::S2C_MAIL_RESULT:        return sizeof(MSG_S2C_MAIL_RESULT);
    case MsgType::S2C_MAIL_COUNT:         return sizeof(MSG_S2C_MAIL_COUNT);
    // 채널 — 더미는 목록을 안 묻고 바꾸지도 않아 안 온다. 등록은 같은 까닭(전례)
    case MsgType::S2C_CHANNEL_LIST:       return static_cast<uint16_t>(offsetof(MSG_S2C_CHANNEL_LIST, entries));   // 가변 길이 — 머리 크기
    case MsgType::S2C_CHANNEL_MOVE:       return sizeof(MSG_S2C_CHANNEL_MOVE);
    // USE_QUEST: 퀘스트 — 더미는 NPC 에게 말을 안 걸어 진행 줄이 안 생기고, 늘 자동 번호로 들어와(SendEnterGame) 그 입장은
    //   퀘스트를 안 불러온다(퀘스트 플랜 6절) — 올 일이 없다. 등록은 같은 까닭(전례)
    case MsgType::S2C_QUEST_STATE:        return sizeof(MSG_S2C_QUEST_STATE);
    case MsgType::S2C_QUEST_FAIL:         return sizeof(MSG_S2C_QUEST_FAIL);
    // USE_WHISPER: 귓속말 — 더미가 보낼 때만 온다(WhisperProbability > 0). 둘 다 고정 크기
    case MsgType::S2C_WHISPER:            return sizeof(MSG_S2C_WHISPER);
    case MsgType::S2C_WHISPER_FAIL:       return sizeof(MSG_S2C_WHISPER_FAIL);
    // USE_STORAGE: 창고 — 창고꾼이 보낼 때만 온다(StorageEveryN > 0). 목록은 가변 길이(최소 = 머리 · 빈 창고), 거절은 고정 크기
    case MsgType::S2C_STORAGE_LIST:       return static_cast<uint16_t>(offsetof(MSG_S2C_STORAGE_LIST, entries));
    case MsgType::S2C_STORAGE_FAIL:       return sizeof(MSG_S2C_STORAGE_FAIL);
    // 운영자 켜기(/gm) — 사냥꾼만 보낸다(HuntMapId > 0). 존 이동이 운영자만 되기 때문이다(MapManager.cpp). 첫 /gm 에 ADMIN_LOGIN_OK(머리만),
    //   두 번째 /gm(GM 모드 끄기)에 알림 한 줄(S2C_ERROR — 고정 크기)이 온다. ★ 빠뜨리면 사냥꾼 전원이 /gm 직후 떨어진다
    case MsgType::S2C_ADMIN_LOGIN_OK:     return sizeof(MSG_S2C_ADMIN_LOGIN_OK);
    case MsgType::S2C_ERROR:              return sizeof(MSG_S2C_ERROR);
    default: return 0;
    }
}

// ─────────────────────────────────────────────────────────────────
// 패킷 파싱
// ─────────────────────────────────────────────────────────────────
void DummyClient::ProcessPackets(StatsLocal& stats, const MMOStressConfig& config)
{
    static constexpr size_t MAX_PACKET_SIZE = 2048;

    // 사냥꾼만 아래 사냥 갈래를 탄다 — 끄면(HuntMapId 0) 갈래마다 이 한 값만 보고 지나가 예전과 같은 일을 한다
    const bool hunt = IsHunter(config);

    while (true)
    {
        if (_recvBuf.GetDataSize() < sizeof(MsgHeader)) break;

        MsgHeader hdr;
        if (_recvBuf.Peek(&hdr, sizeof(MsgHeader)) == 0) break;

        uint16_t totalSize = hdr.size;

        // 알려진 패킷인지 확인 (최소 크기 검증 — 채팅 등 가변 길이 대응)
        uint16_t expected = GetPacketSize(hdr.type);
        if (expected == 0 || totalSize < expected)
        {
            // 알 수 없는 패킷 타입 또는 크기 부족 → 연결 종료
            stats.packetParseFail += 1;
            Disconnect(stats, config.reconnectIntervalMs);
            return;
        }

        // 상한 검증 — 서버 버그로 비정상 크기 수신 시 스택 오버플로 방지
        if (totalSize > MAX_PACKET_SIZE)
        {
            stats.packetParseFail += 1;
            Disconnect(stats, config.reconnectIntervalMs);
            return;
        }

        if (_recvBuf.GetDataSize() < totalSize) break;

        char packet[MAX_PACKET_SIZE];
        if (_recvBuf.Dequeue(packet, totalSize) == 0) break;

        stats.recvPackets += 1;

        switch (hdr.type)
        {
        case MsgType::S2C_CREATE_MY_PLAYER:
        {
            bool wasReady = _ready;
            HandleCreateMyPlayer(packet);
            if (_ready && !wasReady) stats.readyDelta += 1;
            break;
        }
        case MsgType::S2C_MOVE_START:
            HandleMoveStart(packet);
            if (hunt)
            {
                auto* m = reinterpret_cast<const MSG_S2C_MOVE_START*>(packet);
                HuntMoved(m->playerId, m->x, m->y, m->direction, 1, _lastRecvMs);
            }
            break;
        case MsgType::S2C_MOVE_STOP:
            HandleMoveStop(packet);
            if (hunt)
            {
                auto* m = reinterpret_cast<const MSG_S2C_MOVE_STOP*>(packet);
                HuntMoved(m->playerId, m->x, m->y, m->direction, 0, _lastRecvMs);
            }
            break;
        case MsgType::S2C_SYNC_POSITION:
            HandleSyncPosition(packet);
            if (hunt)
            {
                auto* m = reinterpret_cast<const MSG_S2C_SYNC_POSITION*>(packet);
                HuntMoved(m->playerId, m->x, m->y, -1, -1, _lastRecvMs);
            }
            break;
        case MsgType::S2C_CREATE_OTHER_PLAYER:
            HandleCreateOtherPlayer(packet);
            if (_storageWorker)
                HandleCreateEntry(stats, reinterpret_cast<const MSG_S2C_CREATE_OTHER_PLAYER*>(packet)->entry);
            if (hunt)
                HuntAddEntry(reinterpret_cast<const MSG_S2C_CREATE_OTHER_PLAYER*>(packet)->entry, _lastRecvMs);
            break;
        case MsgType::S2C_DELETE_PLAYER:
            HandleDeletePlayer(packet);
            if (hunt)
                HuntRemove(reinterpret_cast<const MSG_S2C_DELETE_PLAYER*>(packet)->playerId);
            break;
        case MsgType::S2C_CHAT:
            HandleChat(packet);
            if (_lastRttMs >= 0)
            {
                stats.RecordRtt(_lastRttMs);
                _lastRttMs = -1;
            }
            break;
        case MsgType::S2C_SECTOR_UPDATES:
            HandleSectorUpdates(packet);
            if (hunt && !_huntMonsters.empty())
                HuntSectorUpdates(packet, _lastRecvMs);   // 몬스터 자리 — 아는 몬스터가 없으면 훑지도 않는다
            break;
        case MsgType::S2C_CREATE_PLAYER_BATCH:                                          // 읽고 버림 (더미는 타인 미추적 — HandleCreateOtherPlayer와 동일)
            if (_storageWorker)
                HandleCreateBatch(stats, packet);   // 창고꾼만 — 주모의 액터 번호를 찾는다
            if (hunt)
                HuntCreateBatch(packet, _lastRecvMs);   // 사냥꾼만 — 몬스터를 기억한다
            break;
        case MsgType::S2C_DELETE_PLAYER_BATCH:                                          // 읽고 버림
            if (hunt)
                HuntDeleteBatch(packet);
            break;
        case MsgType::S2C_ZONE_CHANGE_OK:      HandleZoneChangeOk(packet);      break;
        case MsgType::S2C_ZONE_CHANGE_FAIL:
        {
            HandleZoneChangeFail(packet);
            stats.zoneChangeFail += 1;
            const uint8_t reason = reinterpret_cast<const MSG_S2C_ZONE_CHANGE_FAIL*>(packet)->reason;
            if (reason < MMOStats::ZONE_CHANGE_FAIL_SLOTS)
                stats.zoneChangeFailReason[reason] += 1;   // 사유별 — 3(운영자만)이면 운영자 켜기가 안 먹은 것이다
            break;
        }
        case MsgType::S2C_ZONE_INFO:
            HandleZoneInfo(packet);
            if (hunt)
                HuntOnArrive(stats, config);
            break;
        // 전투 — 사냥꾼만 읽는다(나머지 더미는 예전처럼 아래 default 로 버린다)
        case MsgType::S2C_DEATH:
            if (hunt)
                HuntOnDeath(stats, packet, _lastRecvMs);
            break;
        case MsgType::S2C_RESPAWN:
            if (hunt)
            {
                auto* m = reinterpret_cast<const MSG_S2C_RESPAWN*>(packet);
                if (m->targetId == _playerId)
                {
                    _huntDead = false;
                    _x        = m->x;
                    _y        = m->y;
                    _moving   = false;
                }
            }
            break;
        case MsgType::S2C_DAMAGE:
            if (hunt && reinterpret_cast<const MSG_S2C_DAMAGE*>(packet)->attackerId == _playerId)
            {
                stats.huntAttackHit += 1;
                _huntMissStreak = 0;
            }
            break;
        case MsgType::S2C_ADMIN_LOGIN_OK:
            if (hunt && !_huntAdmin)
            {
                _huntAdmin = true;
                stats.huntAdminOn += 1;
            }
            break;
        case MsgType::S2C_WHISPER:             HandleWhisper(stats, packet);    break;
        // 창고 · 버리기 · 정리 — 가방 · 칸 · 땅 · 거래 패킷은 창고꾼 · 버리기꾼 · 정리꾼만 읽는다(나머지 더미는 예전처럼 버린다)
        case MsgType::S2C_INVENTORY:
            if (_storageWorker || _discardWorker || _sortWorker)
                HandleInventory(stats, packet);
            _sortDirty = _sortWorker;   // 심은 가방은 흩어져 있다 — 첫 일은 정리
            break;
        case MsgType::S2C_INVENTORY_SLOT:
            if (_storageWorker)
                HandleInventorySlot(stats, packet);
            else if (_discardWorker)
                HandleDiscardSlot(stats, packet);
            else if (_sortWorker)
                HandleSortSlot(stats, packet);
            break;
        case MsgType::S2C_GROUND_ITEM_CREATE:
            if (_discardWorker || _sortWorker)
                HandleGroundCreate(packet);
            break;
        case MsgType::S2C_GROUND_ITEM_DELETE:
            if (_discardWorker)
                HandleGroundDelete(stats, packet);
            else if (_sortWorker)
                HandleSortGroundDelete(stats, packet);
            break;
        case MsgType::S2C_ITEM_DISCARD_FAIL:
            if (_sortWorker)
                HandleSortDiscardFail(stats, packet);
            else
                HandleDiscardFail(stats, packet);
            break;
        case MsgType::S2C_PICKUP_FAIL:
            if (_sortWorker)
                HandleSortPickupFail(stats, packet);
            else if (hunt)
            {
                // 사냥꾼의 줍기 — 버리기꾼 장부(HandlePickupFail)에 섞지 않는다. 남이 막타 친 것(not_owner) · 2칸 안에 없음(no_item)이 정상 답이다
                const uint8_t reason = reinterpret_cast<const MSG_S2C_PICKUP_FAIL*>(packet)->reason;
                if (reason < MMOStats::PICKUP_FAIL_SLOTS)
                    stats.huntPickupRejected[reason] += 1;
            }
            else
                HandlePickupFail(stats, packet);
            break;
        case MsgType::S2C_TRADE_ASK:
            if (_sortWorker)
                HandleTradeAsk(stats, packet);
            break;
        case MsgType::S2C_TRADE_STATE:
            if (_sortWorker)
                HandleTradeState(stats, packet);
            break;
        case MsgType::S2C_TRADE_END:
            if (_sortWorker)
                HandleTradeEnd(stats, packet);
            break;
        case MsgType::S2C_TRADE_FAIL:
            if (_sortWorker)
                HandleTradeFail(stats);
            break;
        case MsgType::S2C_TRADE_ASK_END:
            if (_sortWorker)
                stats.sortTradeUnexpected += 1;   // 신청은 받자마자 수락한다 — 무효가 될 틈이 없다
            break;
        case MsgType::S2C_STORAGE_LIST:        HandleStorageList(stats, packet); break;
        case MsgType::S2C_STORAGE_FAIL:        HandleStorageFail(stats, packet); break;
        case MsgType::S2C_WHISPER_FAIL:
        {
            auto* fail = reinterpret_cast<const MSG_S2C_WHISPER_FAIL*>(packet);
            if (fail->reason < MMOStats::WHISPER_FAIL_SLOTS)
                stats.whisperFail[fail->reason] += 1;
            break;
        }
        default: break;
        }
    }
}

// ─────────────────────────────────────────────────────────────────
// 패킷 핸들러
// ─────────────────────────────────────────────────────────────────
void DummyClient::HandleZoneInfo(const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_ZONE_INFO*>(packet);
    _mapWidth = msg->mapWidth;
    _mapHeight = msg->mapHeight;
    _mapId = msg->mapId;
}

void DummyClient::HandleCreateMyPlayer(const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_CREATE_MY_PLAYER*>(packet);
    _playerId = msg->playerId;
    _x        = msg->x;
    _y        = msg->y;
    _speed    = msg->speed;
    _ready    = true;
}

void DummyClient::HandleMoveStart(const char* /*packet*/)
{
    // 타 플레이어 이동 시작 통보 — 더미는 추적하지 않으므로 읽고 버림.
    // (RTT는 채팅 왕복으로 측정한다: 서버가 MOVE_START를 발신자 본인에게는
    //  보내지 않아 자기 echo 기반 측정이 불가능하기 때문)
}

void DummyClient::HandleMoveStop(const char* packet)
{
    // 서버 권위 정지 통보: 본인 것만 좌표/상태 동기화
    // (경계 클램핑 등으로 서버가 IDLE 처리한 경우 더미도 _moving을 꺼야
    //  로컬 예측이 서버와 어긋나지 않는다)
    auto* msg = reinterpret_cast<const MSG_S2C_MOVE_STOP*>(packet);
    if (msg->playerId != _playerId)
        return;  // 타 플레이어 정지는 더미가 추적하지 않음 → 무시
    _x      = msg->x;
    _y      = msg->y;
    _moving = false;
}

void DummyClient::HandleSyncPosition(const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_SYNC_POSITION*>(packet);
    if (msg->playerId != _playerId)
        return;
    _x = msg->x;
    _y = msg->y;
}

void DummyClient::HandleCreateOtherPlayer(const char* /*packet*/)
{
    // 읽고 버림
}

void DummyClient::HandleDeletePlayer(const char* /*packet*/)
{
    // 읽고 버림
}

void DummyClient::HandleChat(const char* packet)
{
    // RTT 측정: 서버는 발신자 본인에게도 S2C_CHAT(playerId=자기)을 돌려준다
    // (RecvChat의 excludeSelf=false). 보낸 시각과의 차이가 채팅 왕복 RTT.
    auto* msg = reinterpret_cast<const MSG_S2C_CHAT*>(packet);
    if (msg->playerId == _playerId && _chatSentMs > 0)
    {
        int64_t rtt = _lastRecvMs - _chatSentMs;  // OnRecv 배치 수신 시각 기준
        if (rtt < 0) rtt = 0;
        _chatSentMs = 0;
        _lastRttMs  = rtt;  // stats 접근 가능한 ProcessPackets에서 RecordRtt
    }
}

// 귓속말 한 줄 — 말 「보낸번호>받는번호#순번」. 받음이면 받는 번호가 나인지, 둘 다 같은 것(보낸번호 · 순번)이 두 번 왔는지 본다
//   총량만 맞추면 하나 빠지고 하나 겹친 것이 서로 가린다 — 겹침 0 이고 총량이 맞으면 빠진 것도 0 이다
void DummyClient::HandleWhisper(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_WHISPER*>(packet);
    int part[3] = { -1, -1, -1 };   // 보낸 번호 · 받는 번호 · 순번
    int k = 0;
    for (int i = 0; i < WHISPER_MAX_LEN && msg->message[i] != 0 && k < 3; ++i)
    {
        const ChatChar c = msg->message[i];
        if (c == u'>' || c == u'#') { ++k; continue; }
        if (c >= u'0' && c <= u'9') part[k] = (part[k] < 0 ? 0 : part[k]) * 10 + (c - u'0');
    }
    const uint64_t key = (static_cast<uint64_t>(static_cast<uint32_t>(part[0])) << 32) | static_cast<uint32_t>(part[2]);

    if (msg->dir == static_cast<uint8_t>(WhisperDir::SENT))
    {
        stats.whisperEcho += 1;
        if (!_whisperEchoSeen.insert(key).second)
            stats.whisperDuplicate += 1;
        return;
    }
    stats.whisperRecv += 1;
    if (!_whisperRecvSeen.insert(key).second)
        stats.whisperDuplicate += 1;
    if (part[1] != _index)
        stats.whisperMisdelivered += 1;
}

// ─────────────────────────────────────────────────────────────────
// 창고 — 창고꾼만(더미 QA). 서버 판정 순서 · 칸 고르기는 MMOServer StorageSystem.cpp
// ─────────────────────────────────────────────────────────────────
void DummyClient::HandleCreateEntry(StatsLocal& stats, const CreatePlayerEntry& e)
{
    if (e.displayChar != DISPLAY_NPC || e.defId != KEEPER_NPC_ID)
        return;
    _keeperId = e.playerId;
    if (!_keeperCounted)
    {
        _keeperCounted = true;
        stats.storageKeeperSeen += 1;
    }
}

void DummyClient::HandleCreateBatch(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_CREATE_PLAYER_BATCH*>(packet);
    uint16_t count = msg->count;
    const uint16_t avail = static_cast<uint16_t>(
        (msg->header.size - offsetof(MSG_S2C_CREATE_PLAYER_BATCH, entries)) / sizeof(CreatePlayerEntry));
    if (count > avail)
        count = avail;
    for (uint16_t i = 0; i < count; ++i)
        HandleCreateEntry(stats, msg->entries[i]);
}

// 가방 전체(입장 때 한 장) — 가방 칸만 본다(착용 칸 900~ 은 창고와 상관없다)
void DummyClient::HandleInventory(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_INVENTORY*>(packet);
    uint16_t count = msg->count;
    const uint16_t avail = static_cast<uint16_t>(
        (msg->header.size - offsetof(MSG_S2C_INVENTORY, entries)) / sizeof(InventoryEntry));
    if (count > avail)
        count = avail;
    _bagView.clear();
    for (uint16_t i = 0; i < count; ++i)
    {
        const InventoryEntry& e = msg->entries[i];
        if (e.itemId != 0 && e.count > 0 && e.slot < STORAGE_SLOT_FIRST)
            _bagView[e.slot] = { e.itemId, e.count };
    }
    PublishView(stats);
}

int64_t DummyClient::SumCounts(const DummyItemView& view)
{
    int64_t sum = 0;
    for (const auto& kv : view)
        sum += kv.second.count;
    return sum;
}

int64_t DummyClient::SumItem(const DummyItemView& view, int32_t itemId)
{
    int64_t sum = 0;
    for (const auto& kv : view)
        if (kv.second.itemId == itemId)
            sum += kv.second.count;
    return sum;
}

void DummyClient::PublishView(StatsLocal& stats)
{
    DummyItemView all = _bagView;
    all.insert(_storeView.begin(), _storeView.end());   // 칸 번호가 안 겹친다(가방 < 500 <= 창고)
    stats.views[_devCharacterId] = std::move(all);
}

// 칸 하나의 최종값 — 맡기기 · 찾기 성공은 이것 두 장(가방 칸 하나 · 창고 칸 하나)이 답이다(성공 알림은 따로 없다).
//   두 장을 다 받으면 성공으로 세고, 가방 합 · 창고 합이(그 아이템만의 합도) 정확히 count 만큼 옮겨졌는지 본다(아니면 예상 밖)
void DummyClient::HandleInventorySlot(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_INVENTORY_SLOT*>(packet);
    const bool isStore = msg->slot >= STORAGE_SLOT_FIRST && msg->slot < STORAGE_SLOT_FIRST + STORAGE_SLOTS;
    const bool isBag = msg->slot < STORAGE_SLOT_FIRST;
    if (!isStore && !isBag)
        return;   // 착용 칸 — 창고꾼은 안 낀다
    DummyItemView& view = isStore ? _storeView : _bagView;
    if (msg->itemId == 0 || msg->count <= 0)
        view.erase(msg->slot);
    else
        view[msg->slot] = { msg->itemId, msg->count };
    PublishView(stats);

    StoragePending& p = _stPending;
    if ((p.op != StorageOp::PUT && p.op != StorageOp::TAKE) || p.expect != -1)
    {
        stats.storageUnexpected += 1;   // 맡기기 · 찾기 성공을 기다리지 않는데 칸이 바뀌었다 — 기다리던 답은 그대로 둔다(안 오면 답 없음)
        return;
    }
    (isStore ? p.gotStore : p.gotBag) = true;
    if (!p.gotBag || !p.gotStore)
        return;

    const int64_t moved = p.op == StorageOp::PUT ? p.count : -static_cast<int64_t>(p.count);   // 가방 → 창고로 옮겨진 개수
    if (SumCounts(_bagView) != p.bagBefore - moved || SumCounts(_storeView) != p.storeBefore + moved ||
        SumItem(_bagView, p.itemId) != p.bagItemBefore - moved || SumItem(_storeView, p.itemId) != p.storeItemBefore + moved)
        stats.storageUnexpected += 1;
    stats.storageOk[static_cast<int>(p.op)] += 1;
    (p.op == StorageOp::PUT ? stats.storagePutItems : stats.storageTakenItems) += p.count;
    p = StoragePending{};
}

// 내 창고 전체 — 열기의 답. 꼴이 틀리거나(크기 = 머리 + 칸 x 개수 · 칸 번호 500~519 · 안 겹침 · 빈 칸 없음),
//   이미 아는 창고(칸 패킷으로 따라온 것)와 아이템 번호 · 개수가 하나라도 다르면 예상 밖
void DummyClient::HandleStorageList(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_STORAGE_LIST*>(packet);
    uint16_t count = msg->count;
    const uint16_t avail = static_cast<uint16_t>(
        (msg->header.size - offsetof(MSG_S2C_STORAGE_LIST, entries)) / sizeof(InventoryEntry));
    bool wellFormed = count <= STORAGE_SLOTS && msg->header.size == offsetof(MSG_S2C_STORAGE_LIST, entries) + count * sizeof(InventoryEntry);
    if (count > avail)
        count = avail;
    DummyItemView list;
    for (uint16_t i = 0; i < count; ++i)
    {
        const InventoryEntry& e = msg->entries[i];
        const bool inRange = e.slot >= STORAGE_SLOT_FIRST && e.slot < STORAGE_SLOT_FIRST + STORAGE_SLOTS;
        if (!inRange || e.itemId == 0 || e.count <= 0 || !list.emplace(e.slot, DummyItemCell{ e.itemId, e.count }).second)
            wellFormed = false;
    }
    if (!wellFormed || (_storageKnown && list != _storeView))
        stats.storageUnexpected += 1;
    _storeView = std::move(list);
    _storageKnown = true;
    PublishView(stats);

    StoragePending& p = _stPending;
    if (p.op != StorageOp::OPEN)
    {
        stats.storageUnexpected += 1;   // 열기를 안 기다리는데 목록이 왔다
        return;
    }
    if (p.expect == -1)
        stats.storageOk[static_cast<int>(StorageOp::OPEN)] += 1;
    else
        stats.storageUnexpected += 1;   // 일부러 틀린 열기인데 열렸다
    p = StoragePending{};
}

// 거절 — 사유별로 센다(시험이 존의 사유별 지표와 대조). 기다리던 요청의 답이고, 사유 · 칸이 보낸 것과 맞아야 한다
void DummyClient::HandleStorageFail(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_STORAGE_FAIL*>(packet);
    if (msg->reason < MMOStats::STORAGE_FAIL_SLOTS)
        stats.storageRejected[msg->reason] += 1;
    else
        stats.storageUnexpected += 1;   // 와이어에 없는 사유

    StoragePending& p = _stPending;
    if (p.op == StorageOp::NONE)
    {
        stats.storageUnexpected += 1;   // 아무것도 안 기다리는데 거절이 왔다
        return;
    }
    if (p.expect != static_cast<int>(msg->reason) || p.slot != msg->slot)
        stats.storageUnexpected += 1;   // 바른 요청이 거절됐거나 · 틀린 사유 · 다른 칸
    p = StoragePending{};
}

void DummyClient::SendStorage(StatsLocal& stats, StorageOp op, int32_t npc, uint16_t slot, int32_t count, int expect, int64_t nowMs, int32_t wrongItemId)
{
    const int32_t itemId = wrongItemId != 0 ? wrongItemId : CellOf(op == StorageOp::PUT ? _bagView : _storeView, slot).itemId;   // 내가 아는 그 칸의 아이템(빈 칸 0)
    size_t queued = 0;
    if (op == StorageOp::OPEN)
    {
        MSG_C2S_STORAGE_OPEN msg;
        msg.npcActorId = npc;
        queued = _sendBuf.Enqueue(&msg, sizeof(msg));
        slot = 0;   // 열기 거절은 칸 0 으로 온다
    }
    else if (op == StorageOp::PUT)
    {
        MSG_C2S_STORAGE_PUT msg;
        msg.npcActorId = npc;
        msg.slot = slot;
        msg.count = count;
        msg.itemId = itemId;
        queued = _sendBuf.Enqueue(&msg, sizeof(msg));
    }
    else
    {
        MSG_C2S_STORAGE_TAKE msg;
        msg.npcActorId = npc;
        msg.slot = slot;
        msg.count = count;
        msg.itemId = itemId;
        queued = _sendBuf.Enqueue(&msg, sizeof(msg));
    }
    if (queued == 0)
    {
        stats.sendBufferFull += 1;
        return;
    }
    stats.sendPackets += 1;
    stats.storageSent[static_cast<int>(op)] += 1;

    _stPending = StoragePending{};
    _stPending.op          = op;
    _stPending.expect      = expect;
    _stPending.slot        = slot;
    _stPending.count       = count;
    _stPending.bagBefore   = SumCounts(_bagView);
    _stPending.storeBefore = SumCounts(_storeView);
    const DummyItemView& from = op == StorageOp::PUT ? _bagView : _storeView;
    const auto cell = from.find(slot);
    _stPending.itemId          = cell == from.end() ? 0 : cell->second.itemId;   // 일부러 틀린 요청은 빈 칸일 수 있다(성공 판정에 안 쓴다)
    _stPending.bagItemBefore   = SumItem(_bagView, _stPending.itemId);
    _stPending.storeItemBefore = SumItem(_storeView, _stPending.itemId);
    _stPending.sentMs      = nowMs;
}

// 창고꾼의 틱 — 답을 기다리는 중이면 아무것도 안 보낸다(한 번에 하나). 고르기: 목록을 받기 전엔 열기,
//   그 뒤로는 STORAGE_WRONG_PCT% 만 일부러 틀리고 나머지는 열기 20 · 맡기기 40 · 찾기 40(가방 · 창고가 비었으면 다른 쪽)
void DummyClient::StorageTick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs)
{
    if (_storageUntilMs == 0)
        _storageUntilMs = config.storageForSec > 0 ? nowMs + static_cast<int64_t>(config.storageForSec) * 1000 : INT64_MAX;

    if (_stPending.op != StorageOp::NONE)
    {
        if (nowMs - _stPending.sentMs > STORAGE_ANSWER_MS)
        {
            stats.storageNoAnswer += 1;
            _stPending = StoragePending{};
        }
        return;
    }
    if (_keeperId == 0 || nowMs >= _storageUntilMs || config.storageProbability <= 0)
        return;
    std::uniform_int_distribution<int> roll(1, 100);
    if (roll(_rng) > config.storageProbability)
        return;

    if (!_storageKnown || (_bagView.empty() && _storeView.empty()))
    {
        SendStorage(stats, StorageOp::OPEN, _keeperId, 0, 0, -1, nowMs);
        return;
    }

    // 찬 칸 하나를 고른다(호출 쪽이 비지 않았음을 본다)
    const auto pick = [this](const DummyItemView& view) {
        std::uniform_int_distribution<size_t> d(0, view.size() - 1);
        auto it = view.begin();
        std::advance(it, static_cast<std::ptrdiff_t>(d(_rng)));
        return *it;
    };
    std::uniform_int_distribution<int> coin(0, 1);

    if (roll(_rng) <= STORAGE_WRONG_PCT)
    {
        std::uniform_int_distribution<int> kind(0, 3);
        switch (kind(_rng))
        {
        case 0:   // NPC 번호 0 — 아무도 아니다. NPC 판정이 칸 판정보다 먼저라 칸은 아무것이나(열기 · 맡기기 · 찾기 고루)
        {
            std::uniform_int_distribution<int> op(0, 2);
            const StorageOp o = static_cast<StorageOp>(op(_rng));
            const uint16_t slot = o == StorageOp::TAKE ? STORAGE_SLOT_FIRST : (_bagView.empty() ? 0 : _bagView.begin()->first);
            SendStorage(stats, o, 0, slot, 1, static_cast<int>(StorageFail::NO_NPC), nowMs);
            break;
        }
        case 1:   // 찬 칸에 개수 밖 — 0 개 또는 그 칸보다 하나 많이
        {
            const bool put = !_bagView.empty() && (_storeView.empty() || coin(_rng) == 0);
            const auto s = pick(put ? _bagView : _storeView);
            SendStorage(stats, put ? StorageOp::PUT : StorageOp::TAKE, _keeperId, s.first, coin(_rng) == 0 ? 0 : s.second.count + 1,
                        static_cast<int>(StorageFail::BAD_COUNT), nowMs);
            break;
        }
        case 2:   // 찬 칸에 다른 아이템 번호 — 화면이 옛것인 요청과 같다(맡기기 · 찾기 고루). 개수는 바르다
        {
            const bool put = !_bagView.empty() && (_storeView.empty() || coin(_rng) == 0);
            const auto s = pick(put ? _bagView : _storeView);
            SendStorage(stats, put ? StorageOp::PUT : StorageOp::TAKE, _keeperId, s.first, 1, static_cast<int>(StorageFail::ITEM_CHANGED), nowMs, s.second.itemId + 1);
            break;
        }
        default:  // 빈 창고 칸에서 찾기 — 금창약은 많아야 창고 한 칸이라 빈 칸이 늘 있다
        {
            uint16_t empty[STORAGE_SLOTS];
            int n = 0;
            for (int i = 0; i < STORAGE_SLOTS; ++i)
            {
                const uint16_t slot = static_cast<uint16_t>(STORAGE_SLOT_FIRST + i);
                if (_storeView.find(slot) == _storeView.end())
                    empty[n++] = slot;
            }
            if (n == 0)
                return;
            std::uniform_int_distribution<int> e(0, n - 1);
            SendStorage(stats, StorageOp::TAKE, _keeperId, empty[e(_rng)], 1, static_cast<int>(StorageFail::BAD_SLOT), nowMs);
            break;
        }
        }
        return;
    }

    const int m = roll(_rng);
    StorageOp op = m <= 20 ? StorageOp::OPEN : (m <= 60 ? StorageOp::PUT : StorageOp::TAKE);
    if (op == StorageOp::PUT && _bagView.empty())
        op = StorageOp::TAKE;
    else if (op == StorageOp::TAKE && _storeView.empty())
        op = StorageOp::PUT;
    if (op == StorageOp::OPEN)
    {
        SendStorage(stats, StorageOp::OPEN, _keeperId, 0, 0, -1, nowMs);
        return;
    }
    const auto s = pick(op == StorageOp::PUT ? _bagView : _storeView);
    std::uniform_int_distribution<int32_t> count(1, s.second.count);
    SendStorage(stats, op, _keeperId, s.first, count(_rng), -1, nowMs);
}

// ─────────────────────────────────────────────────────────────────
// 버리기 · 줍기 — 버리기꾼만(더미 QA). 시험이 둘씩 같은 자리에 심어 서로의 것을 줍게 한다.
//   서버 판정은 MMOServer ItemHandler.cpp RecvDiscard · RecvPickup
// ─────────────────────────────────────────────────────────────────
void DummyClient::HandleGroundCreate(const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_GROUND_ITEM_CREATE*>(packet);
    _ground[msg->groundId] = { msg->itemId, msg->count };
}

void DummyClient::HandleGroundDelete(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_GROUND_ITEM_DELETE*>(packet);
    const auto it = _ground.find(msg->groundId);
    if (msg->reason == static_cast<uint8_t>(GroundItemGone::PICKED) && msg->pickerId == _playerId)
    {
        GroundPending& p = _gdPending;
        if (p.op != GroundOp::PICKUP || p.gotGround || it == _ground.end())
        {
            stats.groundUnexpected += 1;   // 줍기를 안 기다리는데 · 두 번 · 모르는 것을 내가 주웠다고 한다
        }
        else
        {
            p.gotGround = true;
            p.item      = it->second;
        }
    }
    if (it != _ground.end())
        _ground.erase(it);
    FinishGround(stats);
}

// 칸 하나의 최종값 — 버리기는 이것이 답이고, 줍기는 이것과 땅에서 사라짐 둘이 답이다(성공 알림은 따로 없다)
void DummyClient::HandleDiscardSlot(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_INVENTORY_SLOT*>(packet);
    if (msg->slot >= STORAGE_SLOT_FIRST)
        return;   // 창고 · 착용 칸 — 버리기꾼은 안 쓴다
    if (msg->itemId == 0 || msg->count <= 0)
        _bagView.erase(msg->slot);
    else
        _bagView[msg->slot] = { msg->itemId, msg->count };
    PublishView(stats);

    GroundPending& p = _gdPending;
    if (p.op == GroundOp::NONE || p.expect != -1 || p.gotSlot)
    {
        stats.groundUnexpected += 1;   // 안 기다리는데 · 거절을 기다리는데 · 두 번째로 칸이 바뀌었다
        return;
    }
    p.gotSlot = true;
    FinishGround(stats);
}

// 답이 다 왔으면 성공 — 가방이 정확히 그만큼 바뀌었는지 본다(아니면 예상 밖).
//   버리기의 「땅에 생김」은 안 기다린다: 짝과 같은 자리라 누구 것인지 못 가른다(주인은 와이어에 없다). 생긴 수는 시험이 존 지표와 견준다
void DummyClient::FinishGround(StatsLocal& stats)
{
    GroundPending& p = _gdPending;
    if (p.op == GroundOp::NONE || !p.gotSlot || (p.op == GroundOp::PICKUP && !p.gotGround))
        return;
    bool right = false;
    if (p.op == GroundOp::DISCARD)
    {
        DummyItemView want = p.before;
        DummyItemCell& cell = want[p.slot];
        cell.count -= p.item.count;
        if (cell.count <= 0)
            want.erase(p.slot);
        right = _bagView == want;
    }
    else
    {
        right = SumCounts(_bagView) == SumCounts(p.before) + p.item.count &&
                SumItem(_bagView, p.item.itemId) == SumItem(p.before, p.item.itemId) + p.item.count;
    }
    if (!right)
        stats.groundUnexpected += 1;
    stats.groundOk[static_cast<int>(p.op)] += 1;
    stats.groundItems[static_cast<int>(p.op)] += p.item.count;
    p = GroundPending{};
}

void DummyClient::HandleDiscardFail(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_ITEM_DISCARD_FAIL*>(packet);
    if (msg->reason < MMOStats::DISCARD_FAIL_SLOTS)
        stats.discardRejected[msg->reason] += 1;
    GroundPending& p = _gdPending;
    if (p.op != GroundOp::DISCARD || p.expect != static_cast<int>(msg->reason) || p.slot != msg->slot)
        stats.groundUnexpected += 1;   // 안 기다리는데 · 바른 버리기가 거절됐거나 · 틀린 사유 · 다른 칸
    if (p.op == GroundOp::DISCARD)
        p = GroundPending{};
}

void DummyClient::HandlePickupFail(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_PICKUP_FAIL*>(packet);
    if (msg->reason < MMOStats::PICKUP_FAIL_SLOTS)
        stats.pickupRejected[msg->reason] += 1;
    const bool none   = msg->reason == static_cast<uint8_t>(PickupFail::NO_ITEM);
    const bool locked = msg->reason == static_cast<uint8_t>(PickupFail::NOT_OWNER);
    GroundPending& p = _gdPending;
    if (p.op != GroundOp::PICKUP || (!none && !locked))
        stats.groundUnexpected += 1;   // 정상인 거절은 둘뿐 — 2칸 안에 없음 · 짝이 버린 것의 저장이 아직 확정 전
    if (p.op == GroundOp::PICKUP)
        p = GroundPending{};
    if (none && NowMs() >= _discardUntilMs + GROUND_SETTLE_MS)
        _groundClean = true;
}

void DummyClient::SendDiscard(StatsLocal& stats, uint16_t slot, int32_t count, int expect, int64_t nowMs, int32_t wrongItemId)
{
    MSG_C2S_ITEM_DISCARD msg;
    msg.slot   = slot;
    msg.count  = count;
    msg.itemId = wrongItemId != 0 ? wrongItemId : CellOf(_bagView, slot).itemId;   // 내가 아는 그 칸의 아이템(빈 칸 0)
    if (_sendBuf.Enqueue(&msg, sizeof(msg)) == 0)
    {
        stats.sendBufferFull += 1;
        return;
    }
    stats.sendPackets += 1;
    stats.groundSent[static_cast<int>(GroundOp::DISCARD)] += 1;

    const auto cell = _bagView.find(slot);
    _gdPending = GroundPending{};
    _gdPending.op     = GroundOp::DISCARD;
    _gdPending.expect = expect;
    _gdPending.slot   = slot;
    _gdPending.item   = { cell == _bagView.end() ? 0 : cell->second.itemId, count };
    _gdPending.before = _bagView;
    _gdPending.sentMs = nowMs;
}

void DummyClient::SendPickup(StatsLocal& stats, int64_t nowMs)
{
    MSG_C2S_PICKUP msg{};
    msg.header.size = sizeof(msg);
    msg.header.type = MSG_C2S_PICKUP::TYPE;
    if (_sendBuf.Enqueue(&msg, sizeof(msg)) == 0)
    {
        stats.sendBufferFull += 1;
        return;
    }
    stats.sendPackets += 1;
    stats.groundSent[static_cast<int>(GroundOp::PICKUP)] += 1;

    _gdPending = GroundPending{};
    _gdPending.op     = GroundOp::PICKUP;
    _gdPending.before = _bagView;
    _gdPending.sentMs = nowMs;
}

// 버리기꾼의 틱 — 창고꾼과 같이 한 번에 하나. 정한 초가 지나면 줍기만 하다가 「2칸 안에 없음」을 듣고 멈춘다
void DummyClient::DiscardTick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs)
{
    if (_discardUntilMs == 0)
        _discardUntilMs = config.discardForSec > 0 ? nowMs + static_cast<int64_t>(config.discardForSec) * 1000 : INT64_MAX - GROUND_SETTLE_MS;

    if (_gdPending.op != GroundOp::NONE)
    {
        if (nowMs - _gdPending.sentMs > GROUND_ANSWER_MS)
        {
            stats.groundNoAnswer += 1;
            _gdPending = GroundPending{};
        }
        return;
    }
    if (config.discardProbability <= 0 || _groundClean)
        return;
    std::uniform_int_distribution<int> roll(1, 100);
    if (roll(_rng) > config.discardProbability)
        return;
    if (nowMs >= _discardUntilMs)
    {
        SendPickup(stats, nowMs);
        return;
    }

    if (roll(_rng) <= DISCARD_WRONG_PCT)
    {
        std::uniform_int_distribution<int> coin(0, 1);
        std::uniform_int_distribution<int> kind(0, 2);
        const int k = _bagView.empty() ? 0 : kind(_rng);
        if (k == 0)
        {
            SendDiscard(stats, DISCARD_EMPTY_SLOT, 1, static_cast<int>(DiscardFail::BAD_SLOT), nowMs);
            return;
        }
        const auto& s = *_bagView.begin();
        if (k == 1)   // 찬 칸에 다른 아이템 번호 — 화면이 옛것인 요청과 같다. 개수는 바르다
        {
            SendDiscard(stats, s.first, 1, static_cast<int>(DiscardFail::ITEM_CHANGED), nowMs, s.second.itemId + 1);
            return;
        }
        SendDiscard(stats, s.first, coin(_rng) == 0 ? 0 : s.second.count + 1, static_cast<int>(DiscardFail::BAD_COUNT), nowMs);
        return;
    }
    if (_bagView.empty() || roll(_rng) > DISCARD_PCT)
    {
        SendPickup(stats, nowMs);
        return;
    }
    const auto& s = *_bagView.begin();   // 금창약은 늘 쓰는 탭 첫 칸 하나에 쌓인다(짝 둘을 더해도 20 — 한도 99)
    std::uniform_int_distribution<int32_t> count(1, s.second.count);
    SendDiscard(stats, s.first, count(_rng), -1, nowMs);
}

// ─────────────────────────────────────────────────────────────────
// 가방 정리 — 정리꾼만(더미 QA). 시험이 흩어진 가방 아홉 줄을 심고 둘씩 손 닿는 자리(줍기 반경은 안 겹침)에 둔다.
//   정리는 답이 없을 수 있다(바뀐 칸만 온다 · 거절 없음) → 바로 뒤에 일부러 틀린 버리기 한 장을 「끝 표시」로 붙인다. 그 거절이 오면 앞의 정리 답은 다 왔다.
//   한 바퀴: 정리(가끔 곧바로 한 번 더) → 찬 칸 하나를 전부 · 일부 버림 → 정리 → 줍기 → 정리 …
//     신청하는 쪽은 가끔 정리 대신 거래부터 — 신청 → 칸 하나 올림(잠김) → 정리(그 칸은 그대로여야 한다) → 취소
//   서버 쪽은 MMOServer Inventory.cpp SortTab · ItemHandler.cpp RecvSort
// ─────────────────────────────────────────────────────────────────
void DummyClient::ClearSortSession()
{
    _sortDirty  = false;
    _sortAgain  = false;
    _dropped    = DummyItemCell{};
    _droppedMs  = 0;
    _trade      = SortTrade::NONE;
    _lockedSlot = -1;
    _srPending  = SortPending{};
}

DummyItemCell DummyClient::CellOf(const DummyItemView& view, uint16_t slot)
{
    const auto it = view.find(slot);
    return it == view.end() ? DummyItemCell{} : it->second;
}

// 탭마다 — 잠긴 칸은 제자리 · 나머지는 아이템별로 다 더해 번호순으로 한도까지 채워 앞 칸부터(잠긴 칸은 건너뛴다)
DummyItemView DummyClient::SortedBag(const DummyItemView& bag, int lockedSlot)
{
    DummyItemView out;
    for (const SortTabRange& tab : SORT_TABS)
    {
        std::map<int32_t, int32_t> total;   // 아이템 번호 → 개수 합
        for (int slot = tab.first; slot < tab.first + tab.slots; ++slot)
        {
            const DummyItemCell cell = CellOf(bag, static_cast<uint16_t>(slot));
            if (cell.count == 0)
                continue;
            if (slot == lockedSlot)
                out[static_cast<uint16_t>(slot)] = cell;
            else
                total[cell.itemId] += cell.count;
        }
        int slot = tab.first;
        for (const auto& t : total)
        {
            for (int32_t left = t.second; left > 0; left -= tab.max)
            {
                if (slot == lockedSlot)
                    ++slot;
                out[static_cast<uint16_t>(slot++)] = { t.first, left < tab.max ? left : tab.max };
            }
        }
    }
    return out;
}

bool DummyClient::Queue(StatsLocal& stats, const void* msg, size_t size)
{
    if (_sendBuf.Enqueue(msg, size) == 0)
    {
        stats.sendBufferFull += 1;
        return false;
    }
    stats.sendPackets += 1;
    return true;
}

void DummyClient::BeginSortOp(SortOp op, int64_t nowMs)
{
    _srPending = SortPending{};
    _srPending.op     = op;
    _srPending.before = _bagView;
    _srPending.sentMs = nowMs;
}

void DummyClient::CountSortNoAnswer(StatsLocal& stats) const
{
    switch (_srPending.op)
    {
    case SortOp::NONE:
        break;
    case SortOp::DISCARD:
    case SortOp::PICKUP:
        stats.groundNoAnswer += 1;
        break;
    case SortOp::SORT:
    case SortOp::TRADE_ASK:
    case SortOp::TRADE_OFFER:
    case SortOp::TRADE_CANCEL:
        stats.sortNoAnswer += 1;
        break;
    }
}

// 끝 표시 — 반드시 거절되는 버리기. 존 지표에는 버리기 거절로 남으므로 더미도 버리기로 센다
bool DummyClient::SendMark(StatsLocal& stats, uint16_t slot, int32_t itemId, DiscardFail expect)
{
    MSG_C2S_ITEM_DISCARD msg;
    msg.slot   = slot;
    msg.count  = 1;
    msg.itemId = itemId;
    if (!Queue(stats, &msg, sizeof(msg)))
        return false;
    stats.groundSent[static_cast<int>(GroundOp::DISCARD)] += 1;
    _srPending.slot = slot;
    _srPending.mark = expect;
    return true;
}

void DummyClient::SendSort(StatsLocal& stats, bool again, int64_t nowMs)
{
    MSG_C2S_INVENTORY_SORT msg;
    if (!Queue(stats, &msg, sizeof(msg)))
        return;
    stats.sortSent += 1;
    BeginSortOp(SortOp::SORT, nowMs);
    _srPending.again = again;
    _srPending.want  = SortedBag(_bagView, _lockedSlot);

    // 끝 표시 — 정리로 아이템이 달라지는 찬 칸이 있으면 그 칸을 **정리 전 번호로** 버린다(정리 직후 옛 화면으로 누른 사람과 같다).
    //   없으면 늘 빈 칸. 정리가 안 됐으면 앞의 것이 거절되지 않고 정말 버려져 「답 없음」으로 드러난다
    for (const auto& w : _srPending.want)
    {
        const DummyItemCell was = CellOf(_bagView, w.first);
        if (was.count > 0 && was.itemId != w.second.itemId && static_cast<int>(w.first) != _lockedSlot)
        {
            SendMark(stats, w.first, was.itemId, DiscardFail::ITEM_CHANGED);
            return;
        }
    }
    SendMark(stats, SORT_EMPTY_SLOT, 0, DiscardFail::BAD_SLOT);
}

// 흩뜨리기 — 찬 칸 하나를 전부 또는 일부 땅에(한 번에 하나만 둔다)
void DummyClient::SendSortDiscard(StatsLocal& stats, int64_t nowMs)
{
    if (_bagView.empty())
        return;
    std::uniform_int_distribution<size_t> at(0, _bagView.size() - 1);
    auto it = _bagView.begin();
    std::advance(it, static_cast<std::ptrdiff_t>(at(_rng)));
    std::uniform_int_distribution<int> coin(0, 1);
    int32_t count = it->second.count;
    if (count > 1 && coin(_rng) == 0)
        count = std::uniform_int_distribution<int32_t>(1, count - 1)(_rng);

    MSG_C2S_ITEM_DISCARD msg;
    msg.slot   = it->first;
    msg.count  = count;
    msg.itemId = it->second.itemId;
    if (!Queue(stats, &msg, sizeof(msg)))
        return;
    stats.groundSent[static_cast<int>(GroundOp::DISCARD)] += 1;
    BeginSortOp(SortOp::DISCARD, nowMs);
    _srPending.slot = it->first;
    _srPending.want = _bagView;
    DummyItemCell& left = _srPending.want[it->first];
    left.count -= count;
    if (left.count == 0)
        _srPending.want.erase(it->first);
    _dropped   = { it->second.itemId, count };
    _droppedMs = nowMs;
}

// 줍기 — 여러 칸에 나뉘어 들어갈 수 있어(한도 99) 칸 패킷 수를 미리 모른다 → 정리와 같은 끝 표시를 붙인다
void DummyClient::SendSortPickup(StatsLocal& stats, int64_t nowMs)
{
    MSG_C2S_PICKUP msg{};
    msg.header.size = sizeof(msg);
    msg.header.type = MSG_C2S_PICKUP::TYPE;
    if (!Queue(stats, &msg, sizeof(msg)))
        return;
    stats.groundSent[static_cast<int>(GroundOp::PICKUP)] += 1;
    BeginSortOp(SortOp::PICKUP, nowMs);
    SendMark(stats, SORT_EMPTY_SLOT, 0, DiscardFail::BAD_SLOT);
}

// 칸 하나의 최종값 — 정리 · 줍기는 끝 표시까지 모으고, 버리기는 이것 한 장이 답이다
void DummyClient::HandleSortSlot(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_INVENTORY_SLOT*>(packet);
    if (msg->itemId == 0 || msg->count <= 0)
        _bagView.erase(msg->slot);
    else
        _bagView[msg->slot] = { msg->itemId, msg->count };
    PublishView(stats);

    SortPending& p = _srPending;
    switch (p.op)
    {
    case SortOp::SORT:
    case SortOp::PICKUP:
        p.packets += 1;
        p.touched.insert(msg->slot);
        break;
    case SortOp::DISCARD:
        FinishSortDiscard(stats, msg->slot);
        break;
    case SortOp::NONE:
    case SortOp::TRADE_ASK:
    case SortOp::TRADE_OFFER:
    case SortOp::TRADE_CANCEL:
        stats.sortWrong += 1;   // 아무것도 안 바꿨는데 칸이 바뀌었다
        break;
    }
}

void DummyClient::FinishSortDiscard(StatsLocal& stats, uint16_t slot)
{
    if (slot != _srPending.slot || _bagView != _srPending.want)
        stats.groundUnexpected += 1;
    stats.groundOk[static_cast<int>(GroundOp::DISCARD)] += 1;
    stats.groundItems[static_cast<int>(GroundOp::DISCARD)] += _dropped.count;
    _srPending = SortPending{};
    _sortDirty = true;
}

void DummyClient::HandleSortGroundDelete(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_GROUND_ITEM_DELETE*>(packet);
    const auto it = _ground.find(msg->groundId);
    if (msg->reason == static_cast<uint8_t>(GroundItemGone::PICKED) && msg->pickerId == _playerId)
    {
        SortPending& p = _srPending;
        if (p.op != SortOp::PICKUP || p.gotGround || it == _ground.end() || it->second != _dropped)
            stats.groundUnexpected += 1;   // 줍기를 안 기다리는데 · 두 번 · 내가 둔 것이 아닌 것을 주웠다
        p.gotGround = true;
    }
    if (it != _ground.end())
        _ground.erase(it);
    FinishSortPickup(stats);
}

void DummyClient::HandleSortDiscardFail(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_ITEM_DISCARD_FAIL*>(packet);
    if (msg->reason < MMOStats::DISCARD_FAIL_SLOTS)
        stats.discardRejected[msg->reason] += 1;
    SortPending& p = _srPending;
    switch (p.op)
    {
    case SortOp::SORT:
    case SortOp::PICKUP:
        p.gotMark   = true;
        p.markRight = msg->slot == p.slot && msg->reason == static_cast<uint8_t>(p.mark);
        if (!p.markRight)
            stats.groundUnexpected += 1;
        if (p.op == SortOp::SORT)
            FinishSort(stats);
        else
            FinishSortPickup(stats);
        break;
    case SortOp::DISCARD:
        stats.groundUnexpected += 1;   // 바른 버리기가 거절됐다 — 땅에 둔 것이 없다
        _dropped = DummyItemCell{};
        p = SortPending{};
        break;
    case SortOp::NONE:
    case SortOp::TRADE_ASK:
    case SortOp::TRADE_OFFER:
    case SortOp::TRADE_CANCEL:
        stats.groundUnexpected += 1;
        break;
    }
}

// 줍기 거절 — 내가 둔 것이 발밑에 있을 때만 줍는다(버린 사람은 저장 확정 전에도 줍는다) → 거절은 늘 예상 밖
void DummyClient::HandleSortPickupFail(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_PICKUP_FAIL*>(packet);
    if (msg->reason < MMOStats::PICKUP_FAIL_SLOTS)
        stats.pickupRejected[msg->reason] += 1;
    stats.groundUnexpected += 1;
    if (_srPending.op == SortOp::PICKUP)
        _srPending = SortPending{};
    if (msg->reason == static_cast<uint8_t>(PickupFail::NO_ITEM))
        _dropped = DummyItemCell{};   // 사라졌다 — 끝없이 다시 줍지 않게
}

// 끝 표시가 왔다 — 가방이 통째로 기대와 같고 · 달라진 칸만 · 한 번씩 왔나
void DummyClient::FinishSort(StatsLocal& stats)
{
    SortPending& p = _srPending;
    std::set<uint16_t> changed;   // 달라져야 하는 칸
    for (const SortTabRange& tab : SORT_TABS)
        for (int slot = tab.first; slot < tab.first + tab.slots; ++slot)
            if (CellOf(p.before, static_cast<uint16_t>(slot)) != CellOf(p.want, static_cast<uint16_t>(slot)))
                changed.insert(static_cast<uint16_t>(slot));
    const bool right = p.markRight && _bagView == p.want && p.touched == changed && p.packets == static_cast<int>(changed.size());
    (right ? stats.sortOk : stats.sortWrong) += 1;

    stats.sortSlotsChanged += p.packets;
    for (int t = 0; t < MMOStats::SORT_TABS; ++t)
    {
        const auto first = p.touched.lower_bound(SORT_TABS[t].first);
        if (first != p.touched.end() && *first < SORT_TABS[t].first + SORT_TABS[t].slots)
            stats.sortTabChanged[t] += 1;
    }
    if (_bagView.size() < p.before.size())
        stats.sortMerged += 1;
    if (p.packets == 0)
        stats.sortNoChange += 1;
    if (_lockedSlot >= 0)
    {
        const uint16_t slot = static_cast<uint16_t>(_lockedSlot);
        const DummyItemCell was = CellOf(p.before, slot);
        if (CellOf(_bagView, slot) == was && CellOf(SortedBag(p.before, -1), slot) != was)
            stats.sortLocked += 1;
    }
    if (_trade == SortTrade::OFFERED)
        _trade = SortTrade::SORTED;

    std::uniform_int_distribution<int> roll(1, 100);
    _sortAgain = !p.again && roll(_rng) <= SORT_AGAIN_PCT;
    _sortDirty = _lockedSlot >= 0;   // 잠긴 칸 때문에 덜 정리됐다 — 취소 뒤 한 번 더
    p = SortPending{};
}

void DummyClient::FinishSortPickup(StatsLocal& stats)
{
    SortPending& p = _srPending;
    if (p.op != SortOp::PICKUP || !p.gotMark || !p.gotGround)
        return;
    if (p.packets == 0 || p.packets != static_cast<int>(p.touched.size()) ||
        SumCounts(_bagView) != SumCounts(p.before) + _dropped.count ||
        SumItem(_bagView, _dropped.itemId) != SumItem(p.before, _dropped.itemId) + _dropped.count)
        stats.groundUnexpected += 1;
    stats.groundOk[static_cast<int>(GroundOp::PICKUP)] += 1;
    stats.groundItems[static_cast<int>(GroundOp::PICKUP)] += _dropped.count;
    _dropped   = DummyItemCell{};
    _sortDirty = true;
    p = SortPending{};
}

// 올릴 칸 — 안 잠갔으면 정리로 값이 바뀌었을 찬 칸 중 하나. 없으면 거래를 안 한다(잠긴 칸을 건너뛰는지 안 드러난다)
bool DummyClient::PickOffer()
{
    const DummyItemView sorted = SortedBag(_bagView, -1);
    std::vector<uint16_t> slots;
    for (const auto& c : _bagView)
        if (CellOf(sorted, c.first) != c.second)
            slots.push_back(c.first);
    if (slots.empty())
        return false;
    _offerSlot = slots[std::uniform_int_distribution<size_t>(0, slots.size() - 1)(_rng)];
    _offer     = CellOf(_bagView, _offerSlot);
    _offer.count = std::uniform_int_distribution<int32_t>(1, _offer.count)(_rng);   // 일부만 올려도 그 칸은 통째로 잠긴다
    return true;
}

void DummyClient::SendTradeStep(StatsLocal& stats, SortOp op, int64_t nowMs)
{
    bool queued = false;
    if (op == SortOp::TRADE_ASK)
    {
        MSG_C2S_TRADE_REQUEST msg{};
        msg.header.size = sizeof(msg);
        msg.header.type = MSG_C2S_TRADE_REQUEST::TYPE;
        msg.targetId    = _sortPartner->_playerId;
        queued = Queue(stats, &msg, sizeof(msg));
    }
    else if (op == SortOp::TRADE_OFFER)
    {
        MSG_C2S_TRADE_OFFER msg{};
        msg.header.size = sizeof(msg);
        msg.header.type = MSG_C2S_TRADE_OFFER::TYPE;
        msg.slot        = _offerSlot;
        msg.count       = _offer.count;
        msg.itemId      = _offer.itemId;
        queued = Queue(stats, &msg, sizeof(msg));
    }
    else
    {
        MSG_C2S_TRADE_CANCEL msg{};
        msg.header.size = sizeof(msg);
        msg.header.type = MSG_C2S_TRADE_CANCEL::TYPE;
        queued = Queue(stats, &msg, sizeof(msg));
    }
    if (queued)
        BeginSortOp(op, nowMs);
}

// 짝의 신청 — 받자마자 수락한다(내가 무엇을 기다리든 · 멈춘 뒤에도). 나는 아무것도 안 올린다
void DummyClient::HandleTradeAsk(StatsLocal& stats, const char* packet)
{
    auto* ask = reinterpret_cast<const MSG_S2C_TRADE_ASK*>(packet);
    if (_sortPartner == nullptr || _sortAsks || ask->from.characterId != _sortPartner->_devCharacterId)
    {
        stats.sortTradeUnexpected += 1;   // 짝이 아닌 사람의 신청(사람이 화면에서 눌렀을 수도) — 답하지 않는다
        return;
    }
    MSG_C2S_TRADE_ANSWER msg{};
    msg.header.size = sizeof(msg);
    msg.header.type = MSG_C2S_TRADE_ANSWER::TYPE;
    msg.requestId   = ask->requestId;
    msg.accept      = 1;
    Queue(stats, &msg, sizeof(msg));
}

void DummyClient::HandleTradeState(StatsLocal& stats, const char* packet)
{
    auto* s = reinterpret_cast<const MSG_S2C_TRADE_STATE*>(packet);
    bool right = _sortPartner != nullptr && s->partner.characterId == _sortPartner->_devCharacterId;
    if (_sortAsks)
    {
        if (_srPending.op == SortOp::TRADE_ASK)
        {
            right  = right && s->mine.count == 0 && s->theirs.count == 0;
            _trade = SortTrade::OPENED;
            stats.sortTradesOpened += 1;
            _srPending = SortPending{};
        }
        else if (_srPending.op == SortOp::TRADE_OFFER)
        {
            const InventoryEntry& e = s->mine.items[0];
            right       = right && s->mine.count == 1 && e.slot == _offerSlot && e.itemId == _offer.itemId && e.count == _offer.count;
            _trade      = SortTrade::OFFERED;
            _lockedSlot = _offerSlot;
            _srPending  = SortPending{};
        }
        else
        {
            right = false;   // 안 기다리는 거래창
        }
    }
    else
    {
        right = right && s->mine.count == 0 && s->theirs.count <= 1;
    }
    if (!right)
        stats.sortTradeUnexpected += 1;
}

void DummyClient::HandleTradeEnd(StatsLocal& stats, const char* packet)
{
    auto* e = reinterpret_cast<const MSG_S2C_TRADE_END*>(packet);
    const bool cancelled = e->reason == static_cast<uint8_t>(TradeEnd::CANCELLED);
    if (!_sortAsks)
    {
        if (!cancelled)
            stats.sortTradeUnexpected += 1;
        return;
    }
    if (_srPending.op == SortOp::TRADE_CANCEL && cancelled)
        stats.sortTradesCancelled += 1;
    else
        stats.sortTradeUnexpected += 1;
    _trade      = SortTrade::NONE;
    _lockedSlot = -1;
    if (_srPending.op == SortOp::TRADE_ASK || _srPending.op == SortOp::TRADE_OFFER || _srPending.op == SortOp::TRADE_CANCEL)
        _srPending = SortPending{};
}

// 거래 거절 — 바른 요청만 보내므로 늘 예상 밖. 걸음을 되돌려 멈추지 않게 한다
void DummyClient::HandleTradeFail(StatsLocal& stats)
{
    stats.sortTradeUnexpected += 1;
    switch (_srPending.op)
    {
    case SortOp::TRADE_ASK:
    case SortOp::TRADE_CANCEL:
        _trade      = SortTrade::NONE;
        _lockedSlot = -1;
        _srPending  = SortPending{};
        break;
    case SortOp::TRADE_OFFER:
        _trade     = SortTrade::SORTED;   // 올린 것이 없다 — 다음은 취소
        _srPending = SortPending{};
        break;
    case SortOp::NONE:
    case SortOp::SORT:
    case SortOp::DISCARD:
    case SortOp::PICKUP:
        break;
    }
}

// 정리꾼의 틱 — 한 번에 하나. 정한 초가 지나면 새 정리 · 버리기 · 거래를 멈추고, 열린 거래를 취소하고 땅에 둔 것을 줍고 쉰다
void DummyClient::SortTick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs)
{
    if (_sortUntilMs == 0)
        _sortUntilMs = config.sortForSec > 0 ? nowMs + static_cast<int64_t>(config.sortForSec) * 1000 : INT64_MAX;

    if (_srPending.op != SortOp::NONE)
    {
        if (nowMs - _srPending.sentMs > SORT_ANSWER_MS)
        {
            CountSortNoAnswer(stats);
            if (_srPending.op == SortOp::TRADE_ASK || _srPending.op == SortOp::TRADE_CANCEL)
            {
                _trade      = SortTrade::NONE;
                _lockedSlot = -1;
            }
            _srPending = SortPending{};
        }
        return;
    }
    if (config.sortProbability <= 0)
        return;
    const bool stop = nowMs >= _sortUntilMs;
    if (_sortAgain && !stop)
    {
        _sortAgain = false;
        SendSort(stats, true, nowMs);   // 곧바로 — 굴리지 않는다
        return;
    }
    std::uniform_int_distribution<int> roll(1, 100);
    if (roll(_rng) > config.sortProbability)
        return;

    if (_trade != SortTrade::NONE)   // 열린 거래부터 끝낸다
    {
        if (_trade == SortTrade::OPENED && !stop)
            SendTradeStep(stats, SortOp::TRADE_OFFER, nowMs);
        else if (_trade == SortTrade::OFFERED && !stop)
            SendSort(stats, false, nowMs);
        else
            SendTradeStep(stats, SortOp::TRADE_CANCEL, nowMs);
        return;
    }
    if (_dropped.count > 0 && (stop || !_sortDirty || nowMs - _droppedMs >= SORT_DROP_HOLD_MS))
    {
        SendSortPickup(stats, nowMs);
        return;
    }
    if (stop)
        return;
    if (_sortDirty)
    {
        if (_sortAsks && _sortPartner != nullptr && _sortPartner->IsReady() && roll(_rng) <= SORT_TRADE_PCT && PickOffer())
            SendTradeStep(stats, SortOp::TRADE_ASK, nowMs);
        else
            SendSort(stats, false, nowMs);
        return;
    }
    SendSortDiscard(stats, nowMs);
}

void DummyClient::HandleSectorUpdates(const char* packet)
{
    // 섹터 묶음: count개 엔트리 중 본인 것만 좌표/상태 동기화 (타 플레이어는 더미가 추적 안 함).
    // 가변 길이라 header.size로 실제 엔트리 수를 역산해 상한 방어(서버 비정상 시 오버런 차단).
    auto* msg = reinterpret_cast<const MSG_S2C_SECTOR_UPDATES*>(packet);

    uint16_t count = msg->count;
    uint16_t avail = static_cast<uint16_t>(
        (msg->header.size - offsetof(MSG_S2C_SECTOR_UPDATES, entries)) / sizeof(SectorUpdateEntry));
    if (count > avail)
        count = avail;

    for (uint16_t i = 0; i < count; ++i)
    {
        const SectorUpdateEntry& e = msg->entries[i];
        if (e.playerId == _playerId)
        {
            _x      = DequantizePos(e.qx);   // 양자화 값 → 좌표 (엔트리는 좌표를 uint16 양자화 값으로 싣는다)
            _y      = DequantizePos(e.qy);
            _moving = (UnpackState(e.dirState) != 0);
        }
    }
}

void DummyClient::HandleZoneChangeOk(const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_ZONE_CHANGE_OK*>(packet);
    _playerId = msg->playerId;
    _x        = msg->x;
    _y        = msg->y;
    _moving   = false;
}

void DummyClient::HandleZoneChangeFail(const char* packet)
{
    (void)packet;
    // zoneChangeFail 카운터는 ProcessPackets의 switch에서 증가
}

// ─────────────────────────────────────────────────────────────────
// 사냥 — 사냥꾼만(HuntMapId > 0). 서버 판정은 MMOServer Combat.cpp(앞 · 사거리) · CombatSystem.cpp(공격) · MoveHandler.cpp(돌기)
//   틱마다 아는 몬스터(수십)를 한 번 훑는 것이 전부다 — 스레드 하나가 더미 천여 명을 돌린다
// ─────────────────────────────────────────────────────────────────
bool DummyClient::IsHunter(const MMOStressConfig& config) const
{
    return config.huntMapId > 0 && !_storageWorker && !_discardWorker && !_sortWorker;
}

void DummyClient::HuntOnArrive(StatsLocal& stats, const MMOStressConfig& config)
{
    // 새 존 — 옛 존의 몬스터는 다 잊는다. 새 존의 몬스터는 이 뒤에 오는 등장(CREATE)이 알려 준다
    ClearHuntMonsters();
    if (_mapId != config.huntMapId)
        return;
    if (_huntVisited)
        stats.huntReenter += 1;
    else
    {
        _huntVisited = true;
        stats.huntEnter += 1;
    }
}

DummyClient::HuntMonster* DummyClient::HuntFind(int32_t id)
{
    if (_huntBucket.empty() || _huntBucket[static_cast<uint32_t>(id) & (HUNT_BUCKETS - 1)] == 0)
        return nullptr;
    for (HuntMonster& m : _huntMonsters)
        if (m.id == id)
            return &m;
    return nullptr;
}

void DummyClient::HuntAddEntry(const CreatePlayerEntry& e, int64_t nowMs)
{
    if (e.displayChar != DISPLAY_MONSTER || e.snap.hp <= 0)
        return;   // 사람 · NPC · 쓰러진 몬스터
    if (_huntBucket.empty())
        _huntBucket.assign(HUNT_BUCKETS, 0);
    HuntMonster* m = HuntFind(e.playerId);
    if (m == nullptr)
    {
        if (_huntMonsters.size() >= HUNT_MAX_MONSTERS)
            return;
        _huntMonsters.push_back(HuntMonster{});
        m = &_huntMonsters.back();
        m->id = e.playerId;
        ++_huntBucket[static_cast<uint32_t>(e.playerId) & (HUNT_BUCKETS - 1)];
    }
    m->x      = e.x;
    m->y      = e.y;
    m->atMs   = nowMs;
    m->speed  = e.speed;
    m->dir    = e.direction;
    m->moving = (e.moveState != 0);
}

void DummyClient::HuntCreateBatch(const char* packet, int64_t nowMs)
{
    auto* msg = reinterpret_cast<const MSG_S2C_CREATE_PLAYER_BATCH*>(packet);
    uint16_t count = msg->count;
    const uint16_t avail = static_cast<uint16_t>(
        (msg->header.size - offsetof(MSG_S2C_CREATE_PLAYER_BATCH, entries)) / sizeof(CreatePlayerEntry));
    if (count > avail)
        count = avail;
    for (uint16_t i = 0; i < count; ++i)
        HuntAddEntry(msg->entries[i], nowMs);
}

void DummyClient::HuntDeleteBatch(const char* packet)
{
    if (_huntMonsters.empty())
        return;
    auto* msg = reinterpret_cast<const MSG_S2C_DELETE_PLAYER_BATCH*>(packet);
    uint16_t count = msg->count;
    const uint16_t avail = static_cast<uint16_t>(
        (msg->header.size - offsetof(MSG_S2C_DELETE_PLAYER_BATCH, entries)) / sizeof(DeletePlayerBatchEntry));
    if (count > avail)
        count = avail;
    for (uint16_t i = 0; i < count; ++i)
        HuntRemove(msg->entries[i].playerId);
}

void DummyClient::HuntSectorUpdates(const char* packet, int64_t nowMs)
{
    // 섹터 묶음 엔트리는 대부분 사람이다 — 번호 칸이 비었으면 1바이트 읽고 넘어간다. 걸린 것만 벡터를 찾는다
    auto* msg = reinterpret_cast<const MSG_S2C_SECTOR_UPDATES*>(packet);
    uint16_t count = msg->count;
    const uint16_t avail = static_cast<uint16_t>(
        (msg->header.size - offsetof(MSG_S2C_SECTOR_UPDATES, entries)) / sizeof(SectorUpdateEntry));
    if (count > avail)
        count = avail;
    const uint8_t* bucket = _huntBucket.data();   // 아는 몬스터가 있을 때만 불린다 — 칸은 이미 있다
    for (uint16_t i = 0; i < count; ++i)
    {
        const SectorUpdateEntry& e = msg->entries[i];
        if (bucket[static_cast<uint32_t>(e.playerId) & (HUNT_BUCKETS - 1)] == 0)
            continue;
        HuntMoved(e.playerId, DequantizePos(e.qx), DequantizePos(e.qy),
                  UnpackDir(e.dirState), UnpackState(e.dirState) != 0 ? 1 : 0, nowMs);
    }
}

void DummyClient::HuntMoved(int32_t id, float x, float y, int dir, int moving, int64_t nowMs)
{
    HuntMonster* m = HuntFind(id);
    if (m == nullptr)
        return;
    m->x    = x;
    m->y    = y;
    m->atMs = nowMs;
    if (dir >= 0)
        m->dir = static_cast<uint8_t>(dir);
    if (moving >= 0)
        m->moving = (moving != 0);
}

void DummyClient::HuntRemove(int32_t id)
{
    if (_huntBucket.empty())
        return;
    uint8_t& slot = _huntBucket[static_cast<uint32_t>(id) & (HUNT_BUCKETS - 1)];
    if (slot == 0)
        return;
    for (size_t i = 0; i < _huntMonsters.size(); ++i)
    {
        if (_huntMonsters[i].id != id)
            continue;
        _huntMonsters[i] = _huntMonsters.back();   // 순서는 안 쓴다 — 끝 것을 옮겨 채운다
        _huntMonsters.pop_back();
        --slot;
        if (id == _huntTargetId)
            _huntTargetId = 0;
        return;
    }
}

void DummyClient::HuntOnDeath(StatsLocal& stats, const char* packet, int64_t nowMs)
{
    auto* msg = reinterpret_cast<const MSG_S2C_DEATH*>(packet);
    if (msg->targetId == _playerId)
    {
        // 내 죽음 — 서버가 걷기를 멈췄다. 사냥 맵 밖(던전)이면 3초 뒤 마을로 옮겨지고(CombatHandler.cpp TickRespawn) 거기서 존 이동으로 돌아온다
        _huntDead   = true;
        _huntDeadMs = nowMs;
        _moving     = false;
        ClearHuntMonsters();
        stats.huntSelfDeath += 1;
        return;
    }
    HuntMonster* m = HuntFind(msg->targetId);
    if (m == nullptr)
        return;   // 사람(다른 더미)의 죽음 · 모르는 몬스터
    stats.huntMonsterDeathSeen += 1;
    if (m->id == _huntLastAttackedId)
    {
        // 내가 친 몬스터가 곁에서 죽었다 — 조금 뒤 줍는다(서버가 2칸 안 가장 가까운 것을 고른다 · 막타 친 사람이 먼저라 나머지는 not_owner 로 거절된다)
        float mx, my;
        HuntPos(*m, nowMs, mx, my);
        const float dx = mx - _x;
        const float dy = my - _y;
        if (dx * dx + dy * dy <= HUNT_PICKUP_DIST * HUNT_PICKUP_DIST)
            _huntPickupAtMs = nowMs + HUNT_PICKUP_DELAY_MS;
        _huntLastAttackedId = 0;
    }
    HuntRemove(msg->targetId);
}

void DummyClient::HuntPos(const HuntMonster& m, int64_t nowMs, float& x, float& y) const
{
    x = m.x;
    y = m.y;
    if (!m.moving || m.speed <= 0 || nowMs <= m.atMs)
        return;
    float dt = static_cast<float>(nowMs - m.atMs) / 1000.0f;
    if (dt > HUNT_PREDICT_MAX_SEC)
        dt = HUNT_PREDICT_MAX_SEC;
    const float d = static_cast<float>(m.speed) * dt;
    switch (m.dir)
    {
    case 1: /* UP    */ y -= d; break;
    case 2: /* DOWN  */ y += d; break;
    case 3: /* LEFT  */ x -= d; break;
    case 4: /* RIGHT */ x += d; break;
    default: break;
    }
    // 맵 끝에서 자른다 — UpdateLocalPosition 과 같은 범위
    if (_mapWidth > 0 && _mapHeight > 0)
    {
        const float maxX = static_cast<float>(_mapWidth)  - 1.0f;
        const float maxY = static_cast<float>(_mapHeight) - 1.0f;
        if (x < 0.0f) x = 0.0f; else if (x > maxX) x = maxX;
        if (y < 0.0f) y = 0.0f; else if (y > maxY) y = maxY;
    }
}

void DummyClient::HuntSkipTarget(StatsLocal& stats, int64_t nowMs)
{
    _huntSkipId      = _huntTargetId;
    _huntSkipUntilMs = nowMs + HUNT_SKIP_MS;
    _huntTargetId    = 0;
    stats.huntTargetSkip += 1;
    if (_moving)
        SendMoveStop(stats);
}

bool DummyClient::HuntTick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs)
{
    // 1) 쓰러져 있으면 아무것도 안 보낸다 — 서버가 죽은 동안의 걷기 · 공격 · 존 이동을 버린다
    if (_huntDead)
    {
        if (nowMs - _huntDeadMs < HUNT_DEAD_MAX_MS)
            return true;
        _huntDead = false;   // 부활을 놓쳤다 — 다시 움직여 본다
    }

    // 2) 운영자 켜기 — 접속마다 한 번. 맵을 고르는 존 이동은 운영자만 된다(MapManager.cpp — 아니면 사유 3).
    //    첫 /gm = 운영자 + GM 모드(강한 몸) · 두 번째 /gm = GM 모드만 끔, 운영자는 접속 동안 남는다(CommandHandler.cpp).
    //    GM 모드를 켠 채 두면 체력 100만 · 공격력 3000 이라 몬스터가 한 대에 죽고 사냥꾼은 안 죽어 사람의 사냥 부하와 달라진다
    if (_huntAdminAskMs == 0)
    {
        SendCommand(stats, "/gm");
        SendCommand(stats, "/gm");
        _huntAdminAskMs = nowMs;
        stats.huntAdminAsk += 1;
        return true;
    }
    if (!_huntAdmin && nowMs - _huntAdminAskMs < HUNT_ADMIN_WAIT_MS)
        return true;

    // 3) 사냥 맵이 아니면(접속 직후 마을 · 죽어서 마을) 존 이동 — 들어갈 때까지 간격을 두고 다시. 거절 사유는 ProcessPackets 가 센다
    if (_mapId != config.huntMapId)
    {
        if (nowMs >= _huntZoneRetryMs)
        {
            SendZoneChange(stats, config.huntMapId);
            std::uniform_int_distribution<int> jitter(0, static_cast<int>(HUNT_ZONE_JITTER_MS));
            _huntZoneRetryMs = nowMs + HUNT_ZONE_RETRY_MS + jitter(_rng);
        }
        return true;
    }

    // 4) 줍기 — 내가 친 몬스터가 곁에서 죽었다(HuntOnDeath 가 잡아 둔 때)
    if (_huntPickupAtMs != 0 && nowMs >= _huntPickupAtMs)
    {
        _huntPickupAtMs = 0;
        SendHuntPickup(stats);
    }

    // 5) 대상 — 가장 가까운 몬스터. 지금 대상과 거리가 비슷하면(HUNT_RETARGET 안) 그대로 둔다
    const HuntMonster* best = nullptr;
    float bestX = 0.0f, bestY = 0.0f, bestD2 = FLT_MAX;
    const HuntMonster* cur = nullptr;
    float curX = 0.0f, curY = 0.0f, curD2 = 0.0f;
    const bool skipping = nowMs < _huntSkipUntilMs;
    for (const HuntMonster& m : _huntMonsters)
    {
        if (skipping && m.id == _huntSkipId)
            continue;
        float mx, my;
        HuntPos(m, nowMs, mx, my);
        const float d2 = (mx - _x) * (mx - _x) + (my - _y) * (my - _y);
        if (m.id == _huntTargetId)
        {
            cur = &m; curX = mx; curY = my; curD2 = d2;
        }
        if (d2 < bestD2)
        {
            best = &m; bestX = mx; bestY = my; bestD2 = d2;
        }
    }
    if (best == nullptr)
    {
        _huntTargetId = 0;
        return false;   // 아는 몬스터가 없다 — 예전처럼 돌아다닌다(무작위 존 이동은 Tick 이 뺀다)
    }
    int32_t tid  = best->id;
    float   tx   = bestX;
    float   ty   = bestY;
    float   dist = std::sqrt(bestD2);
    if (cur != nullptr && cur != best)
    {
        const float curDist = std::sqrt(curD2);
        if (curDist <= dist + HUNT_RETARGET)
        {
            tid = cur->id; tx = curX; ty = curY; dist = curDist;
        }
    }
    if (tid != _huntTargetId)
    {
        _huntTargetId   = tid;
        _huntBestDist   = dist;
        _huntProgressMs = nowMs;
        _huntMissStreak = 0;
    }
    const float dx = tx - _x;
    const float dy = ty - _y;

    // 6) 닿으면 — 앞으로 돌아서 친다
    if (dist <= HUNT_REACH)
    {
        _huntBestDist   = dist;
        _huntProgressMs = nowMs;   // 닿아 있는 동안은 「못 다가감」이 아니다
        const uint8_t face = HuntFaceDir(dx, dy);
        if (_moving)
        {
            _direction = face;     // 걷는 중의 멈춤은 그 방향으로 몸을 돌린다(MoveHandler.cpp RecvMoveStop — MOVING 일 때만 방향을 받는다)
            SendMoveStop(stats);
        }
        else if (_direction != face)
        {
            // 서 있을 때 멈춤만 보내면 서버가 버린다 — 그 방향으로 걷기 시작을 보내고 곧바로 멈춘다.
            //   한 송신에 붙어 가 서버가 대개 한 프레임에 둘 다 처리하므로 자리는 거의 안 바뀐다.
            //   그 방향 한 걸음이 막혔으면 서버가 돌지 않는다(StepBlocked) — 그때는 헛침이 쌓여 아래에서 제쳐 둔다
            SendMoveStartDir(stats, face);
            SendMoveStop(stats);
        }
        if (nowMs - _huntLastAttackMs >= HUNT_ATTACK_MS)
        {
            if (_huntMissStreak >= HUNT_MISS_LIMIT)
            {
                HuntSkipTarget(stats, nowMs);
                return true;
            }
            SendAttack(stats, tid);
            _huntLastAttackMs   = nowMs;
            _huntLastAttackedId = tid;
            ++_huntMissStreak;     // 맞히면 S2C_DAMAGE(attackerId = 나)가 0 으로 되돌린다
        }
        return true;
    }

    // 7) 못 다가가면 제쳐 둔다 — 막힌 칸에 걸렸거나 몬스터가 같이 걷는다
    if (dist < _huntBestDist - HUNT_PROGRESS)
    {
        _huntBestDist   = dist;
        _huntProgressMs = nowMs;
    }
    else if (nowMs - _huntProgressMs > HUNT_STALL_MS)
    {
        HuntSkipTarget(stats, nowMs);
        return true;
    }

    // 8) 걷기 — ㄱ자로. 지금 걷는 축에 남은 거리가 있으면 그대로, 다 왔으면 큰 축 쪽으로 꺾는다
    uint8_t want = 0;
    if (_moving)
    {
        float along = 0.0f;   // 지금 걷는 쪽으로 남은 거리
        switch (_direction)
        {
        case 1: along = -dy; break;
        case 2: along =  dy; break;
        case 3: along = -dx; break;
        case 4: along =  dx; break;
        default: break;
        }
        if (along > HUNT_AXIS_DONE)
            want = _direction;
    }
    if (want == 0)
        want = HuntFaceDir(dx, dy);
    if (!_moving || _direction != want)
        SendMoveStartDir(stats, want);
    return true;
}

// ─────────────────────────────────────────────────────────────────
// 이동 로직
// ─────────────────────────────────────────────────────────────────
void DummyClient::UpdateLocalPosition(float deltaTime, int mapWidth, int mapHeight)
{
    // 실측 경과시간 기반 예측 — 고정 0.04 대신 실제 틱 간격을 사용해야
    // 서버(실측 deltaTime)와 이동 속도가 일치한다 (틱 게이트 분해능/부하로 인한
    // 체계적 좌표 지연 방지)
    float dist = static_cast<float>(_speed) * deltaTime;

    switch (_direction)
    {
    case 1: /* UP    */ _y -= dist; break;
    case 2: /* DOWN  */ _y += dist; break;
    case 3: /* LEFT  */ _x -= dist; break;
    case 4: /* RIGHT */ _x += dist; break;
    default: break;
    }

    // 맵 경계 클램핑 (서버 Zone::Tick과 동일)
    float maxX = static_cast<float>(mapWidth)  - 1.0f;
    float maxY = static_cast<float>(mapHeight) - 1.0f;
    if (_x < 0.0f) _x = 0.0f;
    if (_x >= static_cast<float>(mapWidth))  _x = maxX;
    if (_y < 0.0f) _y = 0.0f;
    if (_y >= static_cast<float>(mapHeight)) _y = maxY;
}

void DummyClient::SendMoveStart(StatsLocal& stats)
{
    // 랜덤 방향 (1~4)
    std::uniform_int_distribution<int> dist(1, 4);
    SendMoveStartDir(stats, static_cast<uint8_t>(dist(_rng)));
}

void DummyClient::SendMoveStartDir(StatsLocal& stats, uint8_t direction)
{
    _direction = direction;
    _moving = true;

    MSG_C2S_MOVE_START msg;
    msg.header.size = sizeof(msg);
    msg.header.type = MsgType::C2S_MOVE_START;
    msg.direction   = _direction;
    msg.x           = _x;
    msg.y           = _y;

    if (_sendBuf.Enqueue(&msg, sizeof(msg)) == 0)
    {
        _moving = false;
        stats.sendBufferFull += 1;
        return;
    }
    stats.sendPackets += 1;
    stats.moveStartSent += 1;
}

void DummyClient::SendMoveStop(StatsLocal& stats)
{
    _moving = false;

    MSG_C2S_MOVE_STOP msg;
    msg.header.size = sizeof(msg);
    msg.header.type = MsgType::C2S_MOVE_STOP;
    msg.direction   = _direction;
    msg.x           = _x;
    msg.y           = _y;

    if (_sendBuf.Enqueue(&msg, sizeof(msg)) == 0)
    {
        _moving = true;
        stats.sendBufferFull += 1;
        return;
    }
    stats.sendPackets += 1;
    stats.moveStopSent += 1;
}

void DummyClient::SendHeartbeat(StatsLocal& stats)
{
    MSG_C2S_HEARTBEAT msg;
    msg.header.size = sizeof(msg);
    msg.header.type = MsgType::C2S_HEARTBEAT;

    if (_sendBuf.Enqueue(&msg, sizeof(msg)) == 0)
    {
        stats.sendBufferFull += 1;
        return;
    }
    stats.sendPackets += 1;
    stats.heartbeatSent += 1;
}

void DummyClient::SendEnterGame(StatsLocal& stats)
{
    // 계정 번호 0 = "번호를 지정하지 않음" — 서버가 접속마다 새 번호를 붙인다.
    //   지정 번호를 쓰면 더미 전부가 "같은 계정 찾기"를 타게 돼 부하 구성이 달라진다.
    //   ※ 조회는 0 으로 와도 그대로 나간다 — 자동 번호는 재시작마다 1부터 다시 세는데
    //     DB 행은 남아 있어서, 새 번호가 지난 회차의 행과 겹칠 수 있기 때문이다.
    MSG_C2S_ENTER_GAME msg{};   // 입장권 64바이트를 0 으로 채우려면 값 초기화가 필요하다
    msg.header.size = sizeof(msg);
    msg.header.type = MsgType::C2S_ENTER_GAME;
    msg.devCharacterId = _devCharacterId;   // 0 이 기본 — 더미 QA 만 기본 + i 를 준다(SetIdentity)

    if (_sendBuf.Enqueue(&msg, sizeof(msg)) == 0)
    {
        stats.sendBufferFull += 1;
        return;
    }
    stats.sendPackets += 1;
}

// MMO 더미 채팅 문장 풀
// 패킷 크기 = MsgHeader(4B) + (글자수+1)*2B, 길이별 균등 분포 (~10~128B)
static const wchar_t* s_chatMessages[] = {
    // --- ~10~16B (2~5글자) ---
    L"ㅎㅇ",
    L"ㅎㅎ",
    L"ㄱㄱ",
    L"ㅇㅋ",
    L"ㅁㅊ",
    L"ㄷㄷ",
    L"대박",
    L"미쳤다",
    // --- ~14~18B (4~6글자) ---
    L"ㅋㅋㅋㅋ",
    L"버프 좀",
    L"딜 세다",
    L"파티 구함",
    L"결투 ㄱ?",
    L"아 죽었다",
    L"마을 가야함",
    L"힐러 어디감",
    L"레벨업 축하",
    L"탱커 구해요",
    // --- ~20~26B (7~10글자) ---
    L"스태프 팝니다",
    L"강화석 삽니다",
    L"수고하셨습니다",
    L"보스 언제 젠?",
    L"점검 언제임?",
    L"여기 트랩 있음",
    L"포션 다 떨어짐",
    L"길드전 몇시임?",
    L"부활 어디서 함?",
    L"던전 같이 갈 사람",
    // --- ~28~46B (11~20글자) ---
    L"사냥터 어디가 좋음?",
    L"오늘 접속률 왜 이래",
    L"+9 검 얼마에 팔아요?",
    L"이 퀘스트 어떻게 깸?",
    L"경험치 얼마 남았어?",
    L"나 이만 간다 내일 보자",
    L"다음에 또 같이 하자 재밌었다",
    L"이번 보스 공략 영상 봤어?",
    L"강화 시도했는데 또 실패함 강화석 다 날아갔다",
    L"길드 레이드 시간 정했으면 공지 올려주세요",
    // --- ~48~76B (21~35글자) ---
    L"지금 서버 사람 너무 많아서 사냥터 자리 잡기 힘들다",
    L"오늘 업데이트 내용 봤어? 신규 던전 추가됐다고 하던데",
    L"다음 주에 대규모 업데이트 있다던데 패치 내용 아는 사람?",
    L"아이템 강화 확률이 왜 이렇게 낮은 거야 세 번 연속 실패",
    L"보스 패턴 모르는 사람 있으면 미리 말해주세요",
    // --- ~78~106B (36~50글자) ---
    L"이번 이벤트 보상이 진짜 좋다 매일 접속만 해도 전설 장비 뽑기권 준다",
    L"PvP 시즌 언제 끝나요? 랭크 좀 더 올리고 싶은데 시간이 없어서 걱정이다",
    L"탱커가 어그로 놓치면 힐러부터 죽으니까 제발 도발기 쿨타임 잘 봐주세요",
    L"서버 점검 끝나면 바로 접속해서 한정 아이템 사야 하는데 알람 맞춰놔야겠다",
    L"길드 가입 조건이 어떻게 되나요? 레벨이랑 장비 기준 좀 알려주시면 감사하겠습니다",
    // --- ~108~128B (51~61글자) ---
    L"보스전 시작하기 전에 버프 먼저 다 걸고 갑시다 힐러는 뒤에서 탱커 위주로 힐 부탁드려요",
    L"던전 입장 전에 포션이랑 버프 스크롤 충분히 챙겨오세요 보스가 세 페이즈까지 있어서 장기전 각오하셔야 합니다",
    L"파티 구성은 탱커 한 명 힐러 두 명 딜러 세 명으로 가겠습니다 부족한 역할 있으면 지금 말씀해주세요 바로 구하겠습니다",
};
static constexpr int s_chatMessageCount = _countof(s_chatMessages);

void DummyClient::SendChat(StatsLocal& stats, int64_t nowMs)
{
    std::uniform_int_distribution<int> dist(0, s_chatMessageCount - 1);
    const wchar_t* text = s_chatMessages[dist(_rng)];
    int len = static_cast<int>(wcslen(text));

    MSG_C2S_CHAT msg{};
    msg.header.type = MsgType::C2S_CHAT;

    // 와이어 문자 타입(ChatChar)으로 옮겨 담는다 — 문장 풀은 클라 내부 표현(wchar_t)이라
    //   경계에서 변환한다. 폭이 같다고 가정하지 않으려고 원소별로 옮긴다.
    if (len > CHAT_MSG_MAX_LEN - 1)
        len = CHAT_MSG_MAX_LEN - 1;
    for (int i = 0; i < len; ++i)
        msg.message[i] = static_cast<ChatChar>(text[i]);
    msg.message[len] = u'\0';

    uint16_t sendSize = static_cast<uint16_t>(
        sizeof(MsgHeader) + (len + 1) * sizeof(ChatChar));
    msg.header.size = sendSize;

    if (_sendBuf.Enqueue(&msg, sendSize) == 0)
    {
        stats.sendBufferFull += 1;
        return;
    }
    // RTT 프로브 무장(single outstanding): 미측정 중이거나, 직전 프로브가
    // 응답 없이 오래 묵었으면(존 이동/유실) 재무장해 측정이 멈추지 않게 한다.
    if (_chatSentMs == 0 || (nowMs - _chatSentMs) > RTT_PROBE_TIMEOUT_MS)
        _chatSentMs = nowMs;
    stats.sendPackets += 1;
    stats.chatSent += 1;
}

// 귓속말 — 받는 번호 j 를 [0, N + N/10) 에서 고른다: 열에 하나쯤은 없는 이름(이름 행 없음), 가끔은 나.
//   이름 = QA + 번호 네 자리(시험이 character_roster 에 심은 것) · 말 = 「i>j#순번」(받는 쪽이 잘못 배달과 겹침을 센다)
void DummyClient::SendWhisper(StatsLocal& stats, int clientCount)
{
    std::uniform_int_distribution<int> pick(0, clientCount + clientCount / 10 - 1);
    const int to = pick(_rng);

    MSG_C2S_WHISPER msg{};
    char name[16];
    std::snprintf(name, sizeof(name), "QA%04d", to);
    for (int i = 0; i < CHAR_NAME_MAX_LEN && name[i] != 0; ++i)
        msg.toName[i] = static_cast<ChatChar>(name[i]);
    char text[32];
    const int len = std::snprintf(text, sizeof(text), "%d>%d#%d", _index, to, _whisperSeq);
    for (int i = 0; i < len && i < WHISPER_MAX_LEN; ++i)
        msg.message[i] = static_cast<ChatChar>(text[i]);

    if (_sendBuf.Enqueue(&msg, sizeof(msg)) == 0)
    {
        stats.sendBufferFull += 1;
        return;
    }
    ++_whisperSeq;
    stats.sendPackets += 1;
    stats.whisperSent += 1;
}

void DummyClient::SendZoneChange(StatsLocal& stats, int targetMapId)
{
    MSG_C2S_ZONE_CHANGE msg;
    msg.header.size  = sizeof(msg);
    msg.header.type  = MsgType::C2S_ZONE_CHANGE;
    msg.targetMapId  = targetMapId;
    msg.targetChannelIndex = -1;  // 자동배정

    if (_sendBuf.Enqueue(&msg, sizeof(msg)) == 0)
    {
        stats.sendBufferFull += 1;
        return;
    }
    stats.sendPackets += 1;
    stats.zoneChangeSent += 1;
}

void DummyClient::SendCommand(StatsLocal& stats, const char* text)
{
    // 채팅과 같은 패킷 — 서버가 '/' 로 시작하면 명령으로 돌려 방송하지 않는다(ChatHandler.cpp). 그래서 SendChat 과 달리 RTT 측정을 무장하지 않고 chatSent 에도 안 센다
    MSG_C2S_CHAT msg{};
    msg.header.type = MsgType::C2S_CHAT;
    int len = 0;
    while (text[len] != 0 && len < CHAT_MSG_MAX_LEN - 1)
    {
        msg.message[len] = static_cast<ChatChar>(text[len]);
        ++len;
    }
    msg.message[len] = u'\0';
    const uint16_t sendSize = static_cast<uint16_t>(sizeof(MsgHeader) + (len + 1) * sizeof(ChatChar));
    msg.header.size = sendSize;
    Queue(stats, &msg, sendSize);
}

void DummyClient::SendAttack(StatsLocal& stats, int32_t targetId)
{
    // 근접은 서버가 「바라보는 쪽 반평면 · 거리 1.5」에서 고르고 번호를 안 본다 — 원거리 직업이면 이 번호를 사거리로 재 본다(Protocol.h MSG_C2S_ATTACK)
    MSG_C2S_ATTACK msg;
    msg.header.size = sizeof(msg);
    msg.header.type = MsgType::C2S_ATTACK;
    msg.targetId    = targetId;
    if (Queue(stats, &msg, sizeof(msg)))
        stats.huntAttackSent += 1;
}

void DummyClient::SendHuntPickup(StatsLocal& stats)
{
    // 버리기꾼의 SendPickup 은 장부(_gdPending)를 세워 답을 맞춰 보는 QA 용이라 따로 둔다 — 사냥꾼은 보내고 거절 사유만 센다
    MSG_C2S_PICKUP msg;
    msg.header.size = sizeof(msg);
    msg.header.type = MSG_C2S_PICKUP::TYPE;
    if (Queue(stats, &msg, sizeof(msg)))
        stats.huntPickupSent += 1;
}

void DummyClient::Tick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs)
{
    if (!_ready) return;

    // tickIntervalMs(40ms) 도달 체크
    if (nowMs - _lastTickMs < config.tickIntervalMs)
        return;
    // _lastTickMs를 덮어쓰기 전에 실제 경과시간을 확보 (예측 deltaTime)
    float deltaTime = static_cast<float>(nowMs - _lastTickMs) / 1000.0f;
    _lastTickMs = nowMs;

    // 이동 중이면 좌표 갱신
    if (_moving)
        UpdateLocalPosition(deltaTime, _mapWidth, _mapHeight);

    // 귓속말 — 이동·채팅 굴림과 따로 굴린다(켜도 그 몫이 안 바뀌게). 0 이면 굴리지도 않아 난수 순서가 예전 그대로
    if (config.whisperProbability > 0)
    {
        if (_whisperUntilMs == 0)
            _whisperUntilMs = config.whisperForSec > 0 ? nowMs + static_cast<int64_t>(config.whisperForSec) * 1000 : INT64_MAX;
        std::uniform_int_distribution<int> whisperRoll(1, 100);
        if (nowMs < _whisperUntilMs && whisperRoll(_rng) <= config.whisperProbability)
            SendWhisper(stats, config.clientCount);
    }

    // 창고꾼 — 주모 곁에 머물러야 해서 이동 · 채팅 · 맵 옮기기 굴림을 안 한다. 창고꾼이 없으면(StorageEveryN 0) 아래가 예전 그대로
    if (_storageWorker)
    {
        StorageTick(stats, config, nowMs);
        return;
    }
    // 버리기꾼 — 짝과 같은 자리에 머물러야 해서 창고꾼과 같다
    if (_discardWorker)
    {
        DiscardTick(stats, config, nowMs);
        return;
    }
    // 정리꾼 — 짝과 손 닿는 자리에 머물러야 해서 위 둘과 같다
    if (_sortWorker)
    {
        SortTick(stats, config, nowMs);
        return;
    }
    // 사냥꾼 — 사냥 맵으로 가서 몬스터를 친다. 아는 몬스터가 없을 때만 아래 무작위 굴림으로 돌아다닌다. 끄면(HuntMapId 0) 여기를 안 타 예전 그대로
    if (config.huntMapId > 0 && HuntTick(stats, config, nowMs))
        return;

    // 랜덤 행동 결정
    std::uniform_int_distribution<int> roll(1, 100);
    int r = roll(_rng);

    if (_moving)
    {
        // 이동 중: stopProbability% 확률로 정지
        if (r <= config.stopProbability)
            SendMoveStop(stats);
    }
    else
    {
        // 정지 중: 확률 구간 분배
        int cursor = 0;

        cursor += config.moveProbability;
        if (r <= cursor)
        {
            SendMoveStart(stats);
            return;
        }

        cursor += config.chatProbability;
        if (r <= cursor)
        {
            SendChat(stats, nowMs);
            return;
        }

        cursor += config.zoneChangeProbability;
        if (r <= cursor)
        {
            if (config.huntMapId <= 0)   // 사냥 중엔 무작위 존 이동을 끈다 — 사냥 맵을 떠나 버린다(그 몫은 쉼이 된다)
                SendZoneChange(stats, config.targetMapId);
            return;
        }

        // 나머지: idle
    }
}

void DummyClient::CheckHeartbeat(StatsLocal& stats, int heartbeatIntervalSec, int64_t nowMs)
{
    if (!_ready) return;

    if (nowMs - _lastHeartbeatMs >= static_cast<int64_t>(heartbeatIntervalSec) * 1000)
    {
        _lastHeartbeatMs = nowMs;
        SendHeartbeat(stats);
    }
}

// ─────────────────────────────────────────────────────────────────
// 송신 링버퍼 flush
// ─────────────────────────────────────────────────────────────────
void DummyClient::FlushSend(StatsLocal& stats, int reconnectDelayMs)
{
    if (!IsConnected()) return;

    while (_sendBuf.GetDataSize() > 0)
    {
        size_t directSize = _sendBuf.GetDirectReadSize();
        if (directSize == 0) break;

        int sent = send(_sock, _sendBuf.GetReadPtr(), static_cast<int>(directSize), 0);

        if (sent == SOCKET_ERROR)
        {
            int err = WSAGetLastError();
            if (err == WSAEWOULDBLOCK)
                return;
            stats.sendError += 1;
            Disconnect(stats, reconnectDelayMs);
            return;
        }

        if (sent == 0) return;

        stats.sendBytes += sent;
        _sendBuf.Consume(static_cast<size_t>(sent));
    }
}
