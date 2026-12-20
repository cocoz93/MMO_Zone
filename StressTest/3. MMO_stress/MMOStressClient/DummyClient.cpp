#include "DummyClient.h"
#include <Windows.h>
#include <algorithm>
#include <cmath>    // 사냥꾼 거리(std::hypot)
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
    constexpr int64_t MAPHUNT_ATTACK_MS       = 520;    // 공격 간격 — 서버 쿨타임 12틱 × 40ms = 480ms(Combat.h ATTACK_COOLDOWN_FRAMES)에 틱 하나만큼 여유. 딱 맞추면 틱 흔들림에 쿨타임 거절로 샌다
    constexpr float   MAPHUNT_REACH           = 1.2f;   // 이 거리 안이면 멈춰 친다 — 서버 사거리 1.5(Combat.h ATTACK_RANGE · 사람과 멧돼지 몸 반지름 0)에서
                                                     //   몬스터가 한 틱에 걷는 거리(속도 6 × 0.04 = 0.24)와 자리 어림 오차만큼 뺀 값
    constexpr float   MAPHUNT_AXIS_DONE       = 0.5f;   // 한 축으로 걷다가 그 축에 이만큼(칸)만 남으면 다른 축으로 꺾는다(ㄱ자) — 큰 축을 틱마다 다시 고르면 대각선 근처에서 틱마다 꺾어 걷기 시작 패킷이 쏟아진다
    constexpr float   MAPHUNT_RETARGET        = 1.0f;   // 더 가까운 몬스터가 이만큼(칸) 넘게 가까울 때만 대상을 바꾼다 — 거리가 비슷한 둘 사이를 틱마다 오가지 않게
    constexpr float   MAPHUNT_PROGRESS        = 0.25f;  // 「다가감」 — 가장 가까웠던 거리보다 이만큼(칸) 줄어야 센다
    constexpr int64_t MAPHUNT_STALL_MS        = 2000;   // 이만큼 다가가지 못하면(막힌 칸 · 몬스터가 같이 걸음) 그 대상을 제쳐 둔다
    constexpr int     MAPHUNT_MISS_LIMIT      = 4;      // 맞힘(DAMAGE) 없이 이만큼 연달아 쳤으면 제쳐 둔다 — 앞을 못 잡았거나(막혀 못 돎) 내 자리 어림이 틀렸다
    constexpr int64_t MAPHUNT_SKIP_MS         = 5000;   // 제쳐 두는 시간 — 그동안 다른 몬스터를 고르거나 돌아다니며 자리를 바꾼다
    constexpr int64_t MAPHUNT_ZONE_RETRY_MS   = 2000;   // 존 이동을 다시 보내는 간격 — 거절이면 사유를 세고 이 뒤에 다시
    constexpr int64_t MAPHUNT_ZONE_JITTER_MS  = 1000;   // 위 간격에 더하는 흔들기 — 같은 때 죽은 더미들이 한 틱에 몰려 보내지 않게
    constexpr int64_t MAPHUNT_ADMIN_WAIT_MS   = 3000;   // 운영자 켜짐 답을 이만큼 기다린 뒤엔 답이 없어도 존 이동을 보낸다(AllowDevAdmin=0 서버면 사유 3 으로 거절돼 지표에 남는다)
    constexpr int64_t MAPHUNT_PICKUP_DELAY_MS = 200;    // 죽음 뒤 이만큼 있다 줍는다 — 땅 아이템 생성은 죽음 뒤에 온다
    constexpr float   MAPHUNT_PICKUP_DIST     = 2.0f;   // 서버 줍기 반경 2칸(Protocol.h PickupFail::NO_ITEM)
    constexpr float   MAPHUNT_PREDICT_MAX_SEC = 3.0f;   // 걷는 몬스터 자리를 앞으로 미는 상한 — 배회는 1~3초라 멈춤을 놓쳤어도 이 뒤로는 안 민다
    constexpr int64_t MAPHUNT_DEAD_MAX_MS     = 30000;  // 부활(RESPAWN)을 놓쳤어도 이만큼 지나면 다시 움직인다(부활은 3초 — Combat.h RESPAWN_DELAY_FRAMES)
    constexpr size_t  MAPHUNT_MAX_MONSTERS    = 255;    // 아는 몬스터 상한 — 칸마다 센 수(uint8)가 넘치지 않게
    constexpr size_t  MAPHUNT_BUCKETS         = 1024;   // 번호 아래 10비트 — 몬스터 수십이면 사람 엔트리가 몬스터 칸에 걸리는 몫이 몇 %

    // 서버가 앞으로 볼 방향 — 차이(dx, dy)와 내적이 가장 큰 쪽. 서버 판정은 「바라보는 쪽 단위벡터와 내적 > 0 이고 거리 ≤ 사거리」라(Combat.cpp IsInAttackRange)
    //   큰 축을 고르면 내적 = 큰 축 성분 ≥ 거리 / √2 로 늘 양수다. 같으면 가로(Actor.h DirectionFromDelta 와 같은 쪽)
    uint8_t MapHuntFaceDir(float dx, float dy)
    {
        if (std::fabs(dx) >= std::fabs(dy))
            return dx >= 0.0f ? 4 : 3;   // RIGHT : LEFT
        return dy >= 0.0f ? 2 : 1;       // DOWN : UP
    }

    // 맵 사냥꾼의 직업 — 평타가 원거리인 직업(Run/bin/JobTable.csv 2 도적 · attackRange 5). 원거리는 서버가 요청에 실은 번호의 대상만 맞힌다(CombatSystem.cpp FindChosenTarget).
    //   근접은 앞쪽에서 가장 가까운 하나를 맞히는데 사냥터는 사람끼리도 맞아서, 몬스터 52마리에 몰린 더미들이 서로를 때렸다(12-17 · 300명 10분에 2,961번 죽음).
    //   앞이 빌 때만 치고 비켜서게도 해 봤다(12-20 · 300명) — 맞힌 것의 18~55%가 여전히 사람이고, 조일수록 공격 자체가 사라졌다(2분에 9,410 → 290번)
    constexpr int32_t MAPHUNT_JOB             = 2;
    constexpr int64_t MAPHUNT_JOB_RETRY_MS    = 2000;   // 직업 답이 없으면 이 간격으로 다시(존 이동 다시 보내기와 같은 값)

    // 사냥꾼(더미 QA)
    constexpr int64_t  HUNT_ANSWER_MS     = 5000;
    constexpr int64_t  HUNT_ATTACK_GAP_MS = 500;    // 공격 쿨타임 0.48초(12틱 · CombatSystem.cpp CanAttack) + 한 틱 — 안이면 서버가 말없이 버린다
    constexpr int      HUNT_ATTACK_JITTER_MS = 100; // 위에 0~이만큼 더한다 — 여섯이 같은 틱에 몰리지 않게
    constexpr float    HUNT_REACH         = 4.5f;   // 사거리 5(직업 2 · 몸 가장자리 사이) — 마지막으로 안 자리에서 그사이 움직인 몫을 남긴다
    constexpr float    HUNT_PICK_RANGE    = 1.5f;   // 서버 줍기 반경 2칸(GroundItemManager.h PICKUP_RANGE) — 서버 자리가 한 틱쯤 늦는 몫을 남긴다
    constexpr float    HUNT_PICK_NEAR     = 1.2f;   // 더미 쪽으로 걸을 때 이 안에 들면 멈춘다
    constexpr float    HUNT_MOB_MARGIN    = 1.0f;   // 노릴 몬스터는 상자를 이만큼 줄인 안쪽에서 먼저 고른다 — 죽은 자리에 드롭이 떨어지니 그 더미가 상자 밖으로 안 나가게(안쪽에 없을 때만 밖의 것 — HuntTick)
    constexpr float    HUNT_SPOT_NEAR     = 0.3f;   // 상자 밖 뱀 쪽 칸 가운데까지 걸을 때 이 안이면 선다(한 틱 걸음 ≈ 0.3칸)
    constexpr int64_t  HUNT_LOCK_MS       = 10500;  // 막타 주인 우선 10초(GroundItemManager.h LOOT_LOCK_FRAMES) + 반 초 — 남의 것은 그 뒤에 다시 줍는다
    constexpr int64_t  HUNT_RETRY_MS      = 1000;   // 2칸 안에 없음 — 자리가 어긋났을 수 있어 1초 뒤 다시 다가간다
    constexpr uint8_t  DIR_UP = 1, DIR_DOWN = 2, DIR_LEFT = 3, DIR_RIGHT = 4;   // Direction — Actor.h: UP = y-1
    // 포털꾼(더미 QA)
    constexpr int64_t  PORTAL_ANSWER_MS   = 3000;   // 포털 답(성공 · 거절)은 받은 틱에 온다(EntryHandler.cpp RecvPortalUse) — 이만큼 못 받으면 「답 없음」
    constexpr int      PORTAL_AWAY_PCT    = 5;      // 섞기 굴림(1~100)이 이 이하이고 반경 + 1칸 밖이면 일부러 멀리서 누른다(도착 자리는 짝 포털에서 4칸 — 반경 2 밖)
    constexpr int      PORTAL_WRONG_PCT   = 10;     // 이 이하면(위가 아니면) 일부러 다른 맵의 포털을 누른다 — 나머지는 걸어가 누른다
    constexpr float    PORTAL_STOP_INSIDE = 1.0f;   // 반경보다 이만큼 안에서 서서 누른다 — 서버 자리가 한두 틱(속도 7 × 40ms ≈ 0.3칸) 어긋나도 반경 안
    constexpr int      PORTAL_REJECT_FAR = 4, PORTAL_REJECT_NONE = 5;   // MSG_S2C_ZONE_CHANGE_FAIL 사유 — 4 포털에서 멂 · 5 포털 없음(다른 맵의 포털 포함)
    // 배후꾼(더미 QA · 12-16) — 서버 쪽은 MMOServer SkillSystem.cpp(CheckCaster → SelectTargets → CheckMoveSpot) · SkillTable.h BehindTarget
    constexpr int64_t  BLINK_ANSWER_MS     = 3000;  // 답(시전 방송 + 본인 자리 동기화 · 거절)은 받은 틱에 온다 — 이만큼 못 받으면 「답 없음」
    constexpr int64_t  BLINK_READY_SLACK_MS = 400;  // 쿨타임 끝 = 내 시전 방송을 받은 시각 + cooldownMs + 이만큼(틱 올림 · 왕복 틈)
    constexpr int64_t  BLINK_PROBE_MARGIN_MS = 1000; // 쿨타임 시험은 쿨타임이 이만큼 넘게 남았을 때만 — 서버가 처리할 때도 아직 쿨타임이게
    constexpr int      BLINK_PROBE_PCT     = 30;    // 성공 뒤 다음 틱에 쿨타임 시험을 보내는 몫(%)
    constexpr int      BLINK_TARGET0_PCT   = 10;    // 섞기 굴림(1~100)이 이 이하면 대상 0(no_target)
    constexpr int      BLINK_AWAY_PCT      = 20;    // 이 이하면(위가 아니면) 일부러 사거리 밖(out_of_range) — 그런 몬스터가 없으면 보통으로
    constexpr float    BLINK_NEAR_MIN      = 1.5f;  // 보통 — 이보다 가까운 몬스터는 안 고른다(바로 곁이면 4방향이 흔들린다)
    constexpr float    BLINK_RANGE_SLACK   = 1.0f;  // 보통 — 사거리에서 이만큼 안쪽만(한 틱 걸음 0.24 에도 사거리 밖이 안 되게)
    constexpr float    BLINK_AXIS_MARGIN   = 1.0f;  // 보통 — 가로 · 세로 차의 절댓값 차가 이 이상(대각선이면 서버와 더미의 4방향이 갈릴 수 있다)
    constexpr float    BLINK_AWAY_EXTRA    = 2.5f;  // 일부러 멀리 — 사거리 + 이만큼 이상(맵 5 는 멧돼지뿐 · 몸 반지름 0)
    constexpr float    BLINK_AWAY_MAX      = 25.0f; //   이하(서버가 훑는 반경 60 · 시야 안)
    constexpr float    BLINK_LAND_TOL      = 0.6f;  // 내려선 자리 대조 — 두 틱 걸음(0.48) + 와이어 눈금
}
static_assert(MMOStats::BLINK_FAIL_SLOTS == static_cast<int>(SkillFail::COUNT), "스킬 거절 사유를 늘렸으면 더미 지표 칸(MMOStats) · 사유 이름(StressMonitorServer) · 시험도");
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
    ClearMapHuntSession();
    ClearHuntSession();
    ClearPortalSession();
    ClearBlinkSession();
    ClearEnhanceSession();
    ClearEquipSession();
    ClearFriendSession();
    ClearDuelSession();
}

void DummyClient::ClearMapHuntMonsters()
{
    _mapHuntMonsters.clear();
    if (!_mapHuntBucket.empty())
        std::memset(_mapHuntBucket.data(), 0, _mapHuntBucket.size());
    _mapHuntTargetId       = 0;
    _mapHuntLastAttackedId = 0;
    _mapHuntPickupAtMs     = 0;
    _mapHuntSkipId         = 0;
}

void DummyClient::ClearMapHuntSession()
{
    ClearMapHuntMonsters();
    _mapHuntBestDist     = 0.0f;
    _mapHuntProgressMs   = 0;
    _mapHuntMissStreak   = 0;
    _mapHuntSkipUntilMs  = 0;
    _mapHuntLastAttackMs = 0;
    _mapHuntAdminAskMs   = 0;
    _mapHuntAdmin        = false;   // 운영자는 접속에 붙는다 — 다시 붙으면 다시 켠다
    _mapHuntZoneRetryMs  = 0;
    _mapHuntVisited      = false;
    _mapHuntDead         = false;
    _mapHuntDeadMs       = 0;
    _mapHuntJob          = 0;
    _mapHuntJobRetryMs   = 0;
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
    if (_htPending.active)
        stats.huntNoAnswer += 1;
    if (_ptPending.kind != PortalKind::NONE)
        stats.portalNoAnswer += 1;
    if (_bkPending.kind != BlinkKind::NONE)
        stats.blinkNoAnswer += 1;
    if (_enPending.op != EnhOp::NONE)
        stats.enhanceNoAnswer += 1;
    if (_frPending.op >= 0)
        stats.friendNoAnswer += 1;   // 친구꾼은 답을 기다리는 동안엔 스스로 안 끊는다 — 여기 오면 서버가 끊었다
    if (_duelState == DuelState::ASKED || _duelState == DuelState::ASKED_WRONG || _duelAttackInFlight)
        stats.duelNoAnswer += 1;     // 결투꾼은 답 · 메아리를 기다리는 동안엔 스스로 안 끊는다(일부러 끊기는 첫 타 전) — 여기 오면 서버가 끊었다
    if (_ptOnMap >= 0)
    {
        stats.portalOnMapDelta[_ptOnMap] -= 1;   // 게이지에서 뺀다 — 다시 들어오면 첫 존 정보가 다시 올린다
        _ptOnMap = -1;
    }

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
    // USE_ENHANCE: 강화 결과 — 강화꾼이 보낼 때만 온다(EnhanceEveryN > 0 · 12-16). 고정 크기 8B. 칸 패킷(15B)은 위 S2C_INVENTORY_SLOT 그대로
    case MsgType::S2C_ITEM_ENHANCE_RESULT: return sizeof(MSG_S2C_ITEM_ENHANCE_RESULT);
    // USE_FRIEND: 친구 목록(12-16) — ★ 이름 있는 개발용 입장(번호를 들고 왔고 소유 행이 있다 — 더미 QA 가 이름 행을 심는다)은 입장 때 목록을 반드시 한 장 받는다.
    //   빠뜨리면 더미 QA 의 더미 전원이 접속하자마자 떨어진다(S2C_MY_JOB 과 같은 함정). 자동 번호 더미(부하 측정)는 이름이 없어 안 받지만 등록은 같이 둔다.
    //   목록은 가변 길이(최소 = 머리 6B · 0줄) · 바뀜 · 거절은 고정 크기
    case MsgType::S2C_FRIEND_LIST:        return static_cast<uint16_t>(offsetof(MSG_S2C_FRIEND_LIST, entries));
    case MsgType::S2C_FRIEND_UPDATE:      return sizeof(MSG_S2C_FRIEND_UPDATE);
    case MsgType::S2C_FRIEND_FAIL:        return sizeof(MSG_S2C_FRIEND_FAIL);
    // 결투 (USE_DUEL · 12-16)
    case MsgType::S2C_DUEL_ASK:           return sizeof(MSG_S2C_DUEL_ASK);
    case MsgType::S2C_DUEL_ASK_END:       return sizeof(MSG_S2C_DUEL_ASK_END);
    case MsgType::S2C_DUEL_START:         return sizeof(MSG_S2C_DUEL_START);
    case MsgType::S2C_DUEL_END:           return sizeof(MSG_S2C_DUEL_END);
    case MsgType::S2C_DUEL_FAIL:          return sizeof(MSG_S2C_DUEL_FAIL);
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
    const bool mapHunt = IsMapHunter(config);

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
            if (_blinkWorker)
                PublishBlinkChar(stats);   // 배후꾼 — 들어온 자리부터 장부에(한 번도 못 옮긴 사람도 B7 이 DB 와 견준다)
            if (_equipTable != nullptr)
            {
                _eqMaxHp = reinterpret_cast<const MSG_S2C_CREATE_MY_PLAYER*>(packet)->snap.maxHp;   // 장착꾼 — 최대 체력 기준값(그 뒤는 내 ACTOR_STATS)
                PublishEquip(stats);
            }
            break;
        }
        case MsgType::S2C_MOVE_START:
            HandleMoveStart(packet);
            if (mapHunt)
            {
                auto* m = reinterpret_cast<const MSG_S2C_MOVE_START*>(packet);
                MapHuntMoved(m->playerId, m->x, m->y, m->direction, 1, _lastRecvMs);
            }
            if (_huntWorker)   // 사냥꾼 — 노릴 몬스터의 자리(다른 더미는 예전처럼 안 본다)
                HuntPlace(reinterpret_cast<const MSG_S2C_MOVE_START*>(packet)->playerId, reinterpret_cast<const MSG_S2C_MOVE_START*>(packet)->x,
                          reinterpret_cast<const MSG_S2C_MOVE_START*>(packet)->y);
            if (_blinkWorker)   // 배후꾼 — 몬스터 자리 · 걷는 중(묶음을 끈 빌드)
                BlinkPlace(reinterpret_cast<const MSG_S2C_MOVE_START*>(packet)->playerId, reinterpret_cast<const MSG_S2C_MOVE_START*>(packet)->x,
                           reinterpret_cast<const MSG_S2C_MOVE_START*>(packet)->y, 1);
            break;
        case MsgType::S2C_MOVE_STOP:
            HandleMoveStop(packet);
            if (mapHunt)
            {
                auto* m = reinterpret_cast<const MSG_S2C_MOVE_STOP*>(packet);
                MapHuntMoved(m->playerId, m->x, m->y, m->direction, 0, _lastRecvMs);
            }
            if (_portalRoute != nullptr)
                HandlePortalMoveStop(stats, packet);
            if (_huntWorker)
                HuntPlace(reinterpret_cast<const MSG_S2C_MOVE_STOP*>(packet)->playerId, reinterpret_cast<const MSG_S2C_MOVE_STOP*>(packet)->x,
                          reinterpret_cast<const MSG_S2C_MOVE_STOP*>(packet)->y);
            if (_blinkWorker)
                BlinkPlace(reinterpret_cast<const MSG_S2C_MOVE_STOP*>(packet)->playerId, reinterpret_cast<const MSG_S2C_MOVE_STOP*>(packet)->x,
                           reinterpret_cast<const MSG_S2C_MOVE_STOP*>(packet)->y, 0);
            break;
        case MsgType::S2C_SYNC_POSITION:
            HandleSyncPosition(packet);
            if (mapHunt)
            {
                auto* m = reinterpret_cast<const MSG_S2C_SYNC_POSITION*>(packet);
                MapHuntMoved(m->playerId, m->x, m->y, -1, -1, _lastRecvMs);
            }
            if (_huntWorker)
                HuntPlace(reinterpret_cast<const MSG_S2C_SYNC_POSITION*>(packet)->playerId, reinterpret_cast<const MSG_S2C_SYNC_POSITION*>(packet)->x,
                          reinterpret_cast<const MSG_S2C_SYNC_POSITION*>(packet)->y);
            if (_blinkWorker)
                HandleBlinkSync(stats, config, packet);   // 내 것이면 옮겨진 것 · 남의 것이면 몬스터 자리
            break;
        case MsgType::S2C_CREATE_OTHER_PLAYER:
            HandleCreateOtherPlayer(packet);
            if (_storageWorker)
                HandleCreateEntry(stats, reinterpret_cast<const MSG_S2C_CREATE_OTHER_PLAYER*>(packet)->entry);
            if (_huntWorker)
                HandleHuntEntry(stats, config, reinterpret_cast<const MSG_S2C_CREATE_OTHER_PLAYER*>(packet)->entry);
            if (_blinkWorker)
                BlinkSeeEntry(stats, reinterpret_cast<const MSG_S2C_CREATE_OTHER_PLAYER*>(packet)->entry);
            if (_enhanceTable != nullptr)
                EnhanceSeeEntry(stats, reinterpret_cast<const MSG_S2C_CREATE_OTHER_PLAYER*>(packet)->entry);
            if (mapHunt)
                MapHuntAddEntry(reinterpret_cast<const MSG_S2C_CREATE_OTHER_PLAYER*>(packet)->entry, _lastRecvMs);
            break;
        case MsgType::S2C_DELETE_PLAYER:
            HandleDeletePlayer(packet);
            if (_huntWorker)
                _huntMobs.erase(reinterpret_cast<const MSG_S2C_DELETE_PLAYER*>(packet)->playerId);
            if (_blinkWorker)
                _blinkMobs.erase(reinterpret_cast<const MSG_S2C_DELETE_PLAYER*>(packet)->playerId);
            if (mapHunt)
                MapHuntRemove(reinterpret_cast<const MSG_S2C_DELETE_PLAYER*>(packet)->playerId);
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
            if (mapHunt && !_mapHuntMonsters.empty())
                MapHuntSectorUpdates(packet, _lastRecvMs);   // 몬스터 자리 — 아는 몬스터가 없으면 훑지도 않는다
            if (_huntWorker)
                HandleHuntSector(packet);   // 몬스터 자리는 주로 이것으로 온다
            if (_portalRoute != nullptr)
                HandlePortalSector(stats, packet);   // 포털 쪽으로 걷다가 서버가 세웠나(벽)
            if (_blinkWorker)
                HandleBlinkSector(packet);   // 몬스터 자리 · 멈춤 여부
            break;
        case MsgType::S2C_CREATE_PLAYER_BATCH:                                          // 읽고 버림 (더미는 타인 미추적 — HandleCreateOtherPlayer와 동일)
            if (_storageWorker || _huntWorker || _blinkWorker || _enhanceTable != nullptr)
                HandleCreateBatch(stats, config, packet);   // 창고꾼 — 주모의 액터 번호를 찾는다 · 사냥꾼 — 노릴 몬스터를 찾는다 · 배후꾼 — 몬스터를 적는다
            if (mapHunt)
                MapHuntCreateBatch(packet, _lastRecvMs);   // 사냥꾼만 — 몬스터를 기억한다
            break;
        case MsgType::S2C_DELETE_PLAYER_BATCH:                                  // 읽고 버림
            if (_huntWorker)
                HandleHuntDeleteBatch(packet);
            if (_blinkWorker)
                HandleBlinkDeleteBatch(packet);
            if (mapHunt)
                MapHuntDeleteBatch(packet);
            break;
        // 배후 이동 — 시전 방송 · 거절 · 마력은 배후꾼만 읽는다(나머지 더미는 예전처럼 버린다)
        case MsgType::S2C_SKILL_CAST:
            if (_blinkWorker)
                HandleBlinkCast(stats, config, packet);
            break;
        case MsgType::S2C_SKILL_FAIL:
            if (_blinkWorker)
                HandleBlinkFail(stats, config, packet);
            break;
        case MsgType::S2C_ACTOR_MP:
            if (_blinkWorker)
                HandleBlinkMp(stats, packet);
            break;
        // 사냥 — 피해 · 죽음 · 경험치는 사냥꾼만 읽는다(나머지 더미는 예전처럼 버린다)
        //   결투 — 휘두름 · 피해 · 죽음 · 되살아남은 결투꾼도 읽는다(12-16). 결투꾼은 마을(맵 0)에 서 있어 사냥꾼 · 배후꾼과 겹치지 않는다
        case MsgType::S2C_ATTACK:
            if (_duelWorker)
                HandleDuelSwing(stats, packet);
            break;
        case MsgType::S2C_DAMAGE:
            if (_huntWorker)
                HandleHuntDamage(stats, config, packet);
            if (_duelWorker)
                HandleDuelDamage(stats, packet);
            if (mapHunt && reinterpret_cast<const MSG_S2C_DAMAGE*>(packet)->attackerId == _playerId)
            {
                stats.mapHuntAttackHit += 1;
                if (MapHuntFind(reinterpret_cast<const MSG_S2C_DAMAGE*>(packet)->targetId) != nullptr)
                    _mapHuntMissStreak = 0;
                else
                    stats.mapHuntHitPerson += 1;
            }
            break;
        case MsgType::S2C_RESPAWN:
            if (_duelWorker)
                HandleDuelRespawn(stats, packet);
            if (mapHunt)
            {
                auto* m = reinterpret_cast<const MSG_S2C_RESPAWN*>(packet);
                if (m->targetId == _playerId)
                {
                    _mapHuntDead = false;
                    _x        = m->x;
                    _y        = m->y;
                    _moving   = false;
                }
            }
            break;
        case MsgType::S2C_DEATH:
            if (_huntWorker)
                HandleHuntDeath(stats, packet);
            if (_duelWorker)
                HandleDuelDeath(stats, packet);
            if (mapHunt)
                MapHuntOnDeath(stats, packet, _lastRecvMs);
            if (_blinkWorker)
                _blinkMobs.erase(reinterpret_cast<const MSG_S2C_DEATH*>(packet)->targetId);   // 쓰러진 몬스터는 대상이 아니다
            break;
        case MsgType::S2C_EXP:
            if (_huntWorker)
                HandleHuntExp(stats, packet);
            if (_equipTable != nullptr)
                _eqLevel = reinterpret_cast<const MSG_S2C_EXP*>(packet)->level;   // 장착꾼 — 요구 레벨 대조(입장 때 한 장)
            break;
        case MsgType::S2C_ZONE_CHANGE_OK:
            HandleZoneChangeOk(packet);
            if (_portalRoute != nullptr)
                HandlePortalOk(stats, packet);   // 포털꾼 — 포털 답(포털꾼은 존 이동 요청을 안 보낸다)
            break;
        case MsgType::S2C_ZONE_CHANGE_FAIL:
        {
            HandleZoneChangeFail(packet);
            stats.zoneChangeFail += 1;
            const uint8_t reason = reinterpret_cast<const MSG_S2C_ZONE_CHANGE_FAIL*>(packet)->reason;
            if (reason < MMOStats::ZONE_CHANGE_FAIL_SLOTS)
                stats.zoneChangeFailReason[reason] += 1;   // 사유별 — 3(운영자만)이면 운영자 켜기가 안 먹은 것이다
            if (_portalRoute != nullptr)
                HandlePortalFail(stats, packet);
            break;
        }
        case MsgType::S2C_ZONE_INFO:
            HandleZoneInfo(packet);
            if (mapHunt)
                MapHuntOnArrive(stats, config);
            if (_portalRoute != nullptr)
                HandlePortalZoneInfo(stats, packet);   // 처음 들어온 맵 · 지금 선 맵(on_map 게이지)
            break;
        case MsgType::S2C_ADMIN_LOGIN_OK:
            if (mapHunt && !_mapHuntAdmin)
            {
                _mapHuntAdmin = true;
                stats.mapHuntAdminOn += 1;
            }
            break;
        case MsgType::S2C_WHISPER:             HandleWhisper(stats, packet);    break;
        // 창고 · 버리기 · 정리 · 사냥 — 가방 · 칸 · 땅 · 거래 패킷은 창고꾼 · 버리기꾼 · 정리꾼 · 사냥꾼만 읽는다(나머지 더미는 예전처럼 버린다)
        //   포털꾼은 입장 때 가방 한 장만 읽어 칸 장부(C1)에 낸다 — 맵을 옮겨도 가방은 다시 안 온다(PlayerPlacement.cpp ZONE_CHANGE 규칙)
        case MsgType::S2C_INVENTORY:
            if (_storageWorker || _discardWorker || _sortWorker || _huntWorker || _portalRoute != nullptr)
                HandleInventory(stats, packet);
            if (_enhanceTable != nullptr)
                HandleEnhanceInventory(stats, packet);   // 강화꾼 — 가방 · 착용 칸 · 단계 장부(칸 장부 C1 에는 안 낸다)
            if (_equipTable != nullptr)
                HandleEquipInventory(stats, packet);     // 장착꾼 — 가방 · 착용 칸 다섯 · 아이템 묶음(칸 장부 C1 에는 안 낸다)
            _sortDirty = _sortWorker;   // 심은 가방은 흩어져 있다 — 첫 일은 정리
            if (_portalRoute != nullptr)
            {
                if (_ptBagSeen)
                    stats.portalBagChanges += 1;   // 입장 때 한 장 뒤로 또 왔다 — 포털을 넘다 가방이 다시 실렸다
                _ptBagSeen = true;
            }
            break;
        case MsgType::S2C_INVENTORY_SLOT:
            if (_storageWorker)
                HandleInventorySlot(stats, packet);
            else if (_discardWorker)
                HandleDiscardSlot(stats, packet);
            else if (_sortWorker)
                HandleSortSlot(stats, packet);
            else if (_huntWorker)
                HandleHuntSlot(stats, config, packet);
            else if (_enhanceTable != nullptr)
                HandleEnhanceSlot(stats, packet);
            else if (_equipTable != nullptr)
                HandleEquipSlot(stats, packet);
            else if (_portalRoute != nullptr)
                stats.portalBagChanges += 1;   // 포털꾼은 아이템을 안 쓴다 — 칸이 바뀌었다면 포털이 바꾼 것
            break;
        case MsgType::S2C_MONEY:   // 다른 더미는 예전처럼 버린다
            if (_enhanceTable != nullptr)
                HandleEnhanceMoney(stats, packet);
            if (_portalRoute != nullptr)
            {
                if (_ptMoneySeen)
                    stats.portalBagChanges += 1;   // 입장 때 한 장 뒤로 또 왔다 — 돈이 바뀌었다
                _ptMoneySeen = true;
            }
            break;
        case MsgType::S2C_GROUND_ITEM_CREATE:
            if (_discardWorker || _sortWorker)
                HandleGroundCreate(packet);
            else if (_huntWorker)
                HandleHuntGroundCreate(stats, config, packet);
            break;
        case MsgType::S2C_GROUND_ITEM_DELETE:
            if (_discardWorker)
                HandleGroundDelete(stats, packet);
            else if (_sortWorker)
                HandleSortGroundDelete(stats, packet);
            else if (_huntWorker)
                HandleHuntGroundDelete(stats, config, packet);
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
            else if (mapHunt)
            {
                // 사냥꾼의 줍기 — 버리기꾼 장부(HandlePickupFail)에 섞지 않는다. 남이 막타 친 것(not_owner) · 2칸 안에 없음(no_item)이 정상 답이다
                const uint8_t reason = reinterpret_cast<const MSG_S2C_PICKUP_FAIL*>(packet)->reason;
                if (reason < MMOStats::PICKUP_FAIL_SLOTS)
                    stats.mapHuntPickupRejected[reason] += 1;
            }
            else if (_huntWorker)
                HandleHuntPickupFail(stats, packet);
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
        // 장비 강화 — 결과 · 공격력 · 끼우기 거절은 강화꾼만 읽는다(나머지 더미는 예전처럼 버린다)
        case MsgType::S2C_ITEM_ENHANCE_RESULT:
            if (_enhanceTable != nullptr)
                HandleEnhanceResult(stats, packet);
            break;
        case MsgType::S2C_MY_STATS:
            if (_enhanceTable != nullptr)
                HandleEnhanceStats(stats, packet);
            if (_equipTable != nullptr)
                HandleEquipStats(stats, packet);
            break;
        case MsgType::S2C_EQUIP_FAIL:
            if (_enhanceTable != nullptr)
                HandleEnhanceEquipFail(stats);
            else if (_equipTable != nullptr)
                HandleEquipFail(stats, packet);
            break;
        // 보호구 · 장신구 — 최대 체력 · 직업은 장착꾼만 읽는다(나머지 더미는 예전처럼 버린다 · 12-17)
        case MsgType::S2C_ACTOR_STATS:
            if (_equipTable != nullptr)
                HandleEquipActorStats(stats, packet);
            break;
        case MsgType::S2C_MY_JOB:
            if (mapHunt)
                _mapHuntJob = reinterpret_cast<const MSG_S2C_MY_JOB*>(packet)->jobId;
            if (_equipTable != nullptr)
                _eqJob = reinterpret_cast<const MSG_S2C_MY_JOB*>(packet)->jobId;   // 장착꾼 — 직업 전용 장비 대조(입장 때 한 장)
            break;
        case MsgType::S2C_STORAGE_LIST:        HandleStorageList(stats, packet); break;
        case MsgType::S2C_STORAGE_FAIL:        HandleStorageFail(stats, packet); break;
        // 친구 목록 — 목록은 모든 더미가 센다(이름 있는 입장마다 한 장 · 더미 QA F8 이 존 Σlist_sent 와 견준다). 바뀜 · 거절은 친구꾼만 읽는다
        case MsgType::S2C_FRIEND_LIST:
            stats.friendListRecv += 1;
            if (_friendWorker)
                HandleFriendList(stats, packet);
            break;
        case MsgType::S2C_FRIEND_UPDATE:
            if (_friendWorker)
                HandleFriendUpdate(stats, packet);
            break;
        case MsgType::S2C_FRIEND_FAIL:
            if (_friendWorker)
                HandleFriendFail(stats, packet);
            break;
        // 결투 — 결투꾼만 읽는다(나머지 더미에게는 올 일이 없다 — 신청 · 답을 안 보낸다)
        case MsgType::S2C_DUEL_ASK:      if (_duelWorker) HandleDuelAsk(stats, packet); break;
        case MsgType::S2C_DUEL_ASK_END:  if (_duelWorker) HandleDuelAskEnd(stats, packet); break;
        case MsgType::S2C_DUEL_START:    if (_duelWorker) HandleDuelStart(stats, packet); break;
        case MsgType::S2C_DUEL_END:      if (_duelWorker) HandleDuelEnd(stats, packet); break;
        case MsgType::S2C_DUEL_FAIL:     if (_duelWorker) HandleDuelFail(stats, packet); break;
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

void DummyClient::HandleCreateBatch(StatsLocal& stats, const MMOStressConfig& config, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_CREATE_PLAYER_BATCH*>(packet);
    uint16_t count = msg->count;
    const uint16_t avail = static_cast<uint16_t>(
        (msg->header.size - offsetof(MSG_S2C_CREATE_PLAYER_BATCH, entries)) / sizeof(CreatePlayerEntry));
    if (count > avail)
        count = avail;
    for (uint16_t i = 0; i < count; ++i)
    {
        if (_storageWorker)
            HandleCreateEntry(stats, msg->entries[i]);
        if (_huntWorker)
            HandleHuntEntry(stats, config, msg->entries[i]);
        if (_blinkWorker)
            BlinkSeeEntry(stats, msg->entries[i]);
        if (_enhanceTable != nullptr)
            EnhanceSeeEntry(stats, msg->entries[i]);
    }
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
            _bagView[e.slot] = { e.itemId, e.count, e.enhance };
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
        view[msg->slot] = { msg->itemId, msg->count, msg->enhance };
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
        if (!inRange || e.itemId == 0 || e.count <= 0 || !list.emplace(e.slot, DummyItemCell{ e.itemId, e.count, e.enhance }).second)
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
        _bagView[msg->slot] = { msg->itemId, msg->count, msg->enhance };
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
        _bagView[msg->slot] = { msg->itemId, msg->count, msg->enhance };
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

// ─────────────────────────────────────────────────────────────────
// 사냥 — 사냥꾼만(더미 QA · 12-16 폐가마 굴 뱀). 시험이 사냥터(맵 35 굴 끝 방)의 열린 상자 안에 심는다.
//   상자 안의 노릴 몬스터를 치고(답을 안 기다린다 — 결과는 피해 패킷) · 떨어진 것을 줍는다(한 번에 하나 · 답을 받은 뒤 다음).
//   상자 안에 노릴 몬스터가 없으면 상자 밖의 가장 가까운 것 쪽 상자 가장자리 칸까지 가서 사거리 안이면 친다(12-16) — 그 드롭이 상자 밖이면 줍지 않고
//   겹침 없는 땅 더미 장부(huntPiles)에 남김으로 센다(더미 QA D3 · D5 · H6 이 뺀다).
//   줍기가 먼저다 — 땅의 것은 60초 뒤 사라져 개수가 샌다. 정한 초가 지나면 줍기만 한다.
//   상자는 막힌 칸이 없는 볼록한 네모라 그 안의 직선 걷기는 벽에 안 닿는다 — 상자 밖으로 나가는 걸음은 시작하지 않는다.
//   서버 쪽은 MMOServer CombatSystem.cpp(공격) · RewardHandler.cpp GrantKillReward · DropLoot(경험치 · 드롭) · ItemHandler.cpp RecvPickup
// ─────────────────────────────────────────────────────────────────
void DummyClient::ClearHuntSession()
{
    _huntMobs.clear();
    _huntGround.clear();
    _huntTarget       = 0;
    _huntNextAttackMs = 0;
    _huntExpLast      = -1;
    _htPending        = HuntPending{};
}

bool DummyClient::InHuntBox(const MMOStressConfig& config, float x, float y, float margin)
{
    if (config.huntX1 <= 0)
        return true;   // 상자 없음 — 맵 전체
    // 칸 번호 양끝 포함 = 좌표 [X0, X1 + 1)
    return x >= static_cast<float>(config.huntX0) + margin && x < static_cast<float>(config.huntX1 + 1) - margin &&
           y >= static_cast<float>(config.huntY0) + margin && y < static_cast<float>(config.huntY1 + 1) - margin;
}

// 상자 안에서 (x,y)에 가장 가까운 칸의 가운데 — 칸 가운데라 서버가 한 틱(약 0.3칸) 더 가도 상자 안이다
DummyClient::HuntSpot DummyClient::HuntBoxSpotNear(const MMOStressConfig& config, float x, float y)
{
    return { std::clamp(x, static_cast<float>(config.huntX0) + 0.5f, static_cast<float>(config.huntX1) + 0.5f),
             std::clamp(y, static_cast<float>(config.huntY0) + 0.5f, static_cast<float>(config.huntY1) + 0.5f) };
}

// 상자 안 가장 가까운 칸에 서면 사거리에 닿는가 — 상자 밖 대상을 계속 붙들지 가른다(상자 없음이면 늘 닿음)
bool DummyClient::HuntReachableFromBox(const MMOStressConfig& config, float x, float y)
{
    if (config.huntX1 <= 0)
        return true;
    const HuntSpot spot = HuntBoxSpotNear(config, x, y);
    return std::hypot(x - spot.x, y - spot.y) <= HUNT_REACH;
}

void DummyClient::PublishHuntPicked(StatsLocal& stats)
{
    stats.huntPicked[_devCharacterId] = _huntPickedTotal;
}

void DummyClient::HandleHuntEntry(StatsLocal& stats, const MMOStressConfig& config, const CreatePlayerEntry& e)
{
    if (e.displayChar != DISPLAY_MONSTER || config.huntMonsterId <= 0 || e.defId != static_cast<uint16_t>(config.huntMonsterId))
        return;
    _huntMobs[e.playerId] = { e.x, e.y };
    if (!_huntSeenCounted)
    {
        _huntSeenCounted = true;
        stats.huntSeen += 1;
    }
}

void DummyClient::HandleHuntDeleteBatch(const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_DELETE_PLAYER_BATCH*>(packet);
    uint16_t count = msg->count;
    const uint16_t avail = static_cast<uint16_t>(
        (msg->header.size - offsetof(MSG_S2C_DELETE_PLAYER_BATCH, entries)) / sizeof(DeletePlayerBatchEntry));
    if (count > avail)
        count = avail;
    for (uint16_t i = 0; i < count; ++i)
        _huntMobs.erase(msg->entries[i].playerId);
}

void DummyClient::HandleHuntSector(const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_SECTOR_UPDATES*>(packet);
    uint16_t count = msg->count;
    const uint16_t avail = static_cast<uint16_t>(
        (msg->header.size - offsetof(MSG_S2C_SECTOR_UPDATES, entries)) / sizeof(SectorUpdateEntry));
    if (count > avail)
        count = avail;
    for (uint16_t i = 0; i < count; ++i)
        HuntPlace(msg->entries[i].playerId, DequantizePos(msg->entries[i].qx), DequantizePos(msg->entries[i].qy));
}

void DummyClient::HuntPlace(int32_t id, float x, float y)
{
    const auto it = _huntMobs.find(id);
    if (it != _huntMobs.end())
        it->second = { x, y };
}

// 막타 — 때린 사람 나 · 남은 체력 0. 사냥꾼은 노릴 몬스터만 치므로 모르는 번호면 예상 밖으로 센다(잡은 수에는 넣는다 — 존 지표와 같은 수여야 한다)
void DummyClient::HandleHuntDamage(StatsLocal& stats, const MMOStressConfig& config, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_DAMAGE*>(packet);
    if (msg->attackerId != _playerId || msg->remainHp != 0)
        return;
    stats.huntKills += 1;
    const auto it = _huntMobs.find(msg->targetId);
    if (it == _huntMobs.end())
        stats.huntUnexpected += 1;
    else if (!InHuntBox(config, it->second.x, it->second.y, HUNT_MOB_MARGIN))
        stats.huntOutKills += 1;   // 안쪽 상자 밖에서 잡았다 — 드롭이 상자 밖이면 줍지 않고 둔다(huntPiles 가 센다)
}

void DummyClient::HandleHuntDeath(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_DEATH*>(packet);
    _huntMobs.erase(msg->targetId);
    if (msg->targetId == _huntTarget)
        _huntTarget = 0;
    if (msg->targetId == _playerId)
        stats.huntDeaths += 1;
}

// 경험치 — 누적값이 온다. 접속 뒤 첫 장(입장 때 한 장 — PlayerPlacement.cpp)은 기준값, 그 뒤는 늘어난 만큼
void DummyClient::HandleHuntExp(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_EXP*>(packet);
    if (_huntExpLast >= 0)
        stats.huntExp += msg->exp - _huntExpLast;
    _huntExpLast = msg->exp;
}

// 칸 하나의 최종값 — 줍기는 이것과 땅에서 사라짐(주운 사람 = 나) 둘이 답이다(성공 알림은 따로 없다)
void DummyClient::HandleHuntSlot(StatsLocal& stats, const MMOStressConfig& config, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_INVENTORY_SLOT*>(packet);
    if (msg->slot >= STORAGE_SLOT_FIRST)
        return;   // 창고 · 착용 칸 — 사냥꾼은 안 쓴다
    if (msg->itemId == 0 || msg->count <= 0)
        _bagView.erase(msg->slot);
    else
        _bagView[msg->slot] = { msg->itemId, msg->count, msg->enhance };
    PublishView(stats);

    HuntPending& p = _htPending;
    if (!p.active || p.gotSlot)
    {
        stats.huntUnexpected += 1;   // 줍기를 안 기다리는데 · 두 번째로 칸이 바뀌었다
        return;
    }
    p.gotSlot = true;
    FinishHuntPickup(stats, config);
}

void DummyClient::HandleHuntGroundCreate(StatsLocal& stats, const MMOStressConfig& config, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_GROUND_ITEM_CREATE*>(packet);
    // 겹침 없는 더미 장부 — 사냥꾼 맵의 땅 것은 다 사냥꾼이 잡은 뱀의 드롭이다(다른 일꾼은 그 맵에서 버리거나 잡지 않는다)
    stats.huntPiles[msg->groundId] |= static_cast<uint8_t>(MMOStats::HUNT_PILE_SEEN | (InHuntBox(config, msg->x, msg->y, 0.0f) ? 0 : MMOStats::HUNT_PILE_OUT));
    const auto it = _huntGround.find(msg->groundId);
    if (it != _huntGround.end())
    {
        it->second.item = { msg->itemId, msg->count };   // 같은 번호가 두 번 올 수 있다(Protocol.h) — 처음 본 시각은 그대로
        return;
    }
    const int64_t now = NowMs();
    HuntPile pile;
    pile.item    = { msg->itemId, msg->count };
    pile.x       = msg->x;
    pile.y       = msg->y;
    pile.seenMs  = now;
    pile.retryAt = now;
    _huntGround.emplace(msg->groundId, pile);
}

void DummyClient::HandleHuntGroundDelete(StatsLocal& stats, const MMOStressConfig& config, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_GROUND_ITEM_DELETE*>(packet);
    const auto it = _huntGround.find(msg->groundId);
    if (msg->reason == static_cast<uint8_t>(GroundItemGone::PICKED))
        stats.huntPiles[msg->groundId] |= MMOStats::HUNT_PILE_PICKED;   // 누가 주웠든 — 겹침 없는 장부의 「남김」에서 뺀다
    if (msg->reason == static_cast<uint8_t>(GroundItemGone::PICKED) && msg->pickerId == _playerId)
    {
        HuntPending& p = _htPending;
        if (!p.active || p.gotGround || it == _huntGround.end())
        {
            stats.huntUnexpected += 1;   // 줍기를 안 기다리는데 · 두 번 · 모르는 것을 내가 주웠다고 한다
        }
        else
        {
            p.gotGround = true;
            p.item      = it->second.item;   // 노린 것이 아니어도 된다 — 서버는 2칸 안의 주울 수 있는 가장 가까운 것을 고른다
        }
    }
    if (it != _huntGround.end())
        _huntGround.erase(it);
    FinishHuntPickup(stats, config);
}

void DummyClient::HandleHuntPickupFail(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_PICKUP_FAIL*>(packet);
    if (msg->reason < MMOStats::PICKUP_FAIL_SLOTS)
        stats.huntPickupRejected[msg->reason] += 1;
    HuntPending& p = _htPending;
    if (!p.active)
    {
        stats.huntUnexpected += 1;
        return;
    }
    // 노린 더미는 지우지 않는다 — 땅에 남은 것은 결국 누군가 주워야 한다(남으면 60초 뒤 사라져 개수가 샌다). 사라지면 삭제 패킷이 온다
    const auto it = _huntGround.find(p.groundId);
    if (it != _huntGround.end())
    {
        const int64_t now = NowMs();
        it->second.retryAt = msg->reason == static_cast<uint8_t>(PickupFail::NOT_OWNER)
            ? (std::max)(it->second.seenMs + HUNT_LOCK_MS, now + HUNT_RETRY_MS)   // 남의 것 — 막타 주인 우선 시간이 지난 뒤
            : now + HUNT_RETRY_MS;                                                // 2칸 안에 없음 등 — 자리가 어긋났을 수 있다
    }
    p = HuntPending{};
}

// 답이 둘 다 왔으면 성공 — 주운 것이 정한 아이템 1개이고 가방이 정확히 그만큼 늘었는지 본다(아니면 이상한 아이템)
void DummyClient::FinishHuntPickup(StatsLocal& stats, const MMOStressConfig& config)
{
    HuntPending& p = _htPending;
    if (!p.active || !p.gotSlot || !p.gotGround)
        return;
    const bool right = p.item.itemId == config.huntDropItemId && p.item.count == 1 &&
                       SumCounts(_bagView) == SumCounts(p.before) + p.item.count &&
                       SumItem(_bagView, p.item.itemId) == SumItem(p.before, p.item.itemId) + p.item.count;
    if (!right)
        stats.huntOddItems += 1;
    stats.huntPickupOk += 1;
    stats.huntPickupItems += p.item.count;
    _huntPickedTotal += p.item.count;
    PublishHuntPicked(stats);
    p = HuntPending{};
}

void DummyClient::HuntMoveStart(StatsLocal& stats, uint8_t dir)
{
    if (_moving && _direction == dir)
        return;
    MSG_C2S_MOVE_START msg;
    msg.header.size = sizeof(msg);
    msg.header.type = MsgType::C2S_MOVE_START;
    msg.direction   = dir;
    msg.x           = _x;
    msg.y           = _y;
    if (_sendBuf.Enqueue(&msg, sizeof(msg)) == 0)
    {
        stats.sendBufferFull += 1;
        return;
    }
    _direction = dir;
    _moving    = true;
    stats.sendPackets += 1;
    stats.moveStartSent += 1;
}

// 큰 축 먼저 — 걷는 축의 남은 거리가 한 틱 걸음(속도 7 × 40ms ≈ 0.3칸)보다 많으면 그 축을 이어 간다(두 축이 비슷할 때 틱마다 방향을 안 바꾸게).
//   그래서 길은 지금 자리와 목표를 꼭짓점으로 하는 네모 안의 ㄱ자다 — 둘 다 상자 안이면 길도 상자 안이다
bool DummyClient::HuntWalkTo(StatsLocal& stats, float tx, float ty, float within)   // near 는 Windows.h 매크로라 이름으로 못 쓴다
{
    const float dx = tx - _x, dy = ty - _y;
    if (std::hypot(dx, dy) <= within)
    {
        if (_moving)
            SendMoveStop(stats);
        return true;
    }
    if (_moving)
    {
        const float along = _direction == DIR_RIGHT ? dx : _direction == DIR_LEFT ? -dx : _direction == DIR_DOWN ? dy : -dy;
        if (along > 0.3f)
            return false;
    }
    const uint8_t dir = std::fabs(dx) >= std::fabs(dy) ? (dx > 0 ? DIR_RIGHT : DIR_LEFT) : (dy > 0 ? DIR_DOWN : DIR_UP);
    HuntMoveStart(stats, dir);
    return false;
}

// 사냥꾼의 틱 — 줍기 답을 기다리는 동안은 서 있는다 · 줍기가 먼저 · 공격 시간이면 노릴 몬스터 · 할 일이 없으면 선다
void DummyClient::HuntTick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs)
{
    if (_huntUntilMs == 0)
    {
        _huntUntilMs = config.huntForSec > 0 ? nowMs + static_cast<int64_t>(config.huntForSec) * 1000 : INT64_MAX;
        PublishHuntPicked(stats);   // 0 도 낸다 — 못 주운 사냥꾼도 줄이 있어야 시험이 「안 냄」과 가른다
    }

    if (_htPending.active)
    {
        if (nowMs - _htPending.sentMs > HUNT_ANSWER_MS)
        {
            stats.huntNoAnswer += 1;
            _htPending = HuntPending{};
        }
        return;
    }

    // 1 줍기 — 상자 안 · 다시 볼 때가 된 것 중 가장 가까운 것
    int32_t pileId = 0;
    const HuntPile* pile = nullptr;
    float pileD = 0;
    for (const auto& [gid, g] : _huntGround)
    {
        if (g.retryAt > nowMs || !InHuntBox(config, g.x, g.y, 0.0f))
            continue;
        const float d = std::hypot(g.x - _x, g.y - _y);
        if (pile == nullptr || d < pileD)
        {
            pileId = gid;
            pile   = &g;
            pileD  = d;
        }
    }
    if (pile != nullptr)
    {
        if (pileD > HUNT_PICK_RANGE)
        {
            HuntWalkTo(stats, pile->x, pile->y, HUNT_PICK_NEAR);
            return;
        }
        if (_moving)
            SendMoveStop(stats);
        MSG_C2S_PICKUP msg{};
        msg.header.size = sizeof(msg);
        msg.header.type = MSG_C2S_PICKUP::TYPE;
        if (_sendBuf.Enqueue(&msg, sizeof(msg)) == 0)
        {
            stats.sendBufferFull += 1;
            return;
        }
        stats.sendPackets += 1;
        stats.huntPickupSent += 1;
        _htPending          = HuntPending{};
        _htPending.active   = true;
        _htPending.groundId = pileId;
        _htPending.before   = _bagView;
        _htPending.sentMs   = nowMs;
        return;
    }

    // 2 공격 — 지금 대상이 살아 있고 안쪽 상자에 있으면 그대로, 아니면 안쪽 상자의 가장 가까운 것.
    //   안쪽 상자에 하나도 없으면 그 밖의 가장 가까운 것(12-16) — 서버 몬스터는 스폰 자리로 안 돌아와(MonsterAI.h 「스폰 지점 귀환은 이번 범위 밖」)
    //   뱀이 다 상자 밖에 나가 있으면 예전에는 칠 것이 없어 서 있기만 했다(bot_dummy_qa H5 잡음 7 · 공격 41 판).
    //   상자 밖 대상은 상자에서 사거리에 닿는 동안만 붙든다 — 멀어지면 다시 고른다(그사이 더 가까이 온 뱀을 두고 서 있지 않게)
    if (nowMs < _huntUntilMs)
    {
        const auto nearest = [&](bool inner) {
            auto best = _huntMobs.end();
            float bestD = 0;
            for (auto it = _huntMobs.begin(); it != _huntMobs.end(); ++it)
            {
                if (InHuntBox(config, it->second.x, it->second.y, HUNT_MOB_MARGIN) != inner)
                    continue;
                const float d = std::hypot(it->second.x - _x, it->second.y - _y);
                if (best == _huntMobs.end() || d < bestD)
                {
                    best  = it;
                    bestD = d;
                }
            }
            return best;
        };
        auto target = _huntMobs.find(_huntTarget);
        const bool keepInner = target != _huntMobs.end() && InHuntBox(config, target->second.x, target->second.y, HUNT_MOB_MARGIN);
        if (!keepInner)
        {
            const auto inner = nearest(true);
            if (inner != _huntMobs.end())
                target = inner;
            else if (target == _huntMobs.end() || !HuntReachableFromBox(config, target->second.x, target->second.y))
                target = nearest(false);
        }
        _huntTarget = target == _huntMobs.end() ? 0 : target->first;
        if (_huntTarget != 0)
        {
            const float tx = target->second.x, ty = target->second.y;
            if (InHuntBox(config, tx, ty, HUNT_MOB_MARGIN))
            {
                if (!HuntWalkTo(stats, tx, ty, HUNT_REACH))
                    return;
            }
            else if (std::hypot(tx - _x, ty - _y) > HUNT_REACH)
            {
                // 상자 안에서 그 뱀에 가장 가까운 칸(가운데)까지 — 지금 자리와 그 칸이 다 상자 안이라 ㄱ자 길도 상자 안이다(막힌 칸에 안 닿음).
                //   이미 그 칸이면 HuntWalkTo 가 세운다 — 서서 뱀이 사거리에 들기를 기다린다
                const HuntSpot spot = HuntBoxSpotNear(config, tx, ty);
                HuntWalkTo(stats, spot.x, spot.y, HUNT_SPOT_NEAR);
                return;
            }
            else if (_moving)
            {
                SendMoveStop(stats);   // 가는 길에 사거리에 들었다 — 서서 친다
            }
            if (nowMs < _huntNextAttackMs)
                return;
            MSG_C2S_ATTACK msg{};
            msg.header.size = sizeof(msg);
            msg.header.type = MsgType::C2S_ATTACK;
            msg.targetId    = _huntTarget;
            if (_sendBuf.Enqueue(&msg, sizeof(msg)) == 0)
            {
                stats.sendBufferFull += 1;
                return;
            }
            stats.sendPackets += 1;
            stats.huntAttacks += 1;
            if (!InHuntBox(config, tx, ty, HUNT_MOB_MARGIN))
                stats.huntOutAttacks += 1;
            std::uniform_int_distribution<int> jitter(0, HUNT_ATTACK_JITTER_MS);
            _huntNextAttackMs = nowMs + HUNT_ATTACK_GAP_MS + jitter(_rng);
            return;
        }
    }

    // 3 할 일이 없다 — 선다
    if (_moving)
        SendMoveStop(stats);
}

// ─────────────────────────────────────────────────────────────────
// 포털 — 포털꾼만(더미 QA · 12-16 폐가마 굴 2층). 시험이 맵 35 의 823 도착 자리 (23,9)에 심는다.
//   도착 자리에서 짝 포털까지는 같은 x 의 곧은 열린 줄이다(맵 35 (23,6)~(23,9) · 맵 36 (24,5)~(24,8) — bot_map36 T6 이 지킨다).
//   그 줄을 걸어가 반경보다 1칸 안에서 서서 누르고(답을 받은 뒤 다음), 가끔 일부러 멀리서 · 다른 맵의 포털을 누른다.
//   정한 초가 지나면 새로 걷거나 누르지 않는다 — 걷던 것은 포털까지 가서 누르므로 멈춘 뒤엔 모두 어느 쪽 도착 자리에 선다(시험 P5 가 DB 자리와 견준다).
//   서버 쪽은 MMOServer EntryHandler.cpp RecvPortalUse(판정 · 지표) · PlayerPlacement.cpp TransferPlayer(맵 옮기기)
// ─────────────────────────────────────────────────────────────────
void DummyClient::ClearPortalSession()
{
    _mapId            = -1;
    _ptEnteredCounted = false;
    _ptLostCounted    = false;
    _ptWalking        = false;
    _ptSawMoving      = false;
    _ptBagSeen        = false;
    _ptMoneySeen      = false;
    _ptPending        = PortalPending{};
}

int DummyClient::PortalSlot(int32_t mapId) const
{
    if (_portalRoute == nullptr || !_portalRoute->ok)
        return -1;
    if (mapId == _portalRoute->go.map)
        return 0;
    if (mapId == _portalRoute->back.map)
        return 1;
    return -1;
}

// 존 정보 — 접속 뒤 첫 장은 「처음 들어온 맵」으로 세고, 매번 on_map 게이지를 지금 맵으로 옮긴다(포털 성공이면 서버가 OK 바로 앞에 보낸다)
void DummyClient::HandlePortalZoneInfo(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_ZONE_INFO*>(packet);
    const int slot = PortalSlot(msg->mapId);
    if (!_ptEnteredCounted)
    {
        _ptEnteredCounted = true;
        stats.portalEntered[slot >= 0 ? slot : MMOStats::PORTAL_ENTER_SLOTS - 1] += 1;
    }
    if (slot != _ptOnMap)
    {
        if (_ptOnMap >= 0)
            stats.portalOnMapDelta[_ptOnMap] -= 1;
        if (slot >= 0)
            stats.portalOnMapDelta[slot] += 1;
        _ptOnMap = slot;
    }
}

// 성공 — 걸어가서 누른 것이 그 포털의 도착 맵 · 자리(오차 0.01)여야 맞다. 일부러 틀린 누르기가 성공해도 「다른 도착」이다
void DummyClient::HandlePortalOk(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_ZONE_CHANGE_OK*>(packet);
    const PortalPending p = _ptPending;
    _ptPending   = PortalPending{};
    _ptWalking   = false;
    _ptSawMoving = false;
    if (p.kind == PortalKind::NONE)
    {
        stats.portalUnexpected += 1;
        return;
    }
    const bool right = p.kind == PortalKind::USE && msg->mapId == p.map && std::fabs(msg->x - p.x) < 0.01f && std::fabs(msg->y - p.y) < 0.01f;
    if (!right)
    {
        stats.portalWrongArrival += 1;
        return;
    }
    stats.portalOk[p.portalId == _portalRoute->go.id ? 0 : 1] += 1;
}

void DummyClient::HandlePortalFail(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_ZONE_CHANGE_FAIL*>(packet);
    if (_ptPending.kind == PortalKind::NONE)
    {
        stats.portalUnexpected += 1;
        return;
    }
    stats.portalRejected[msg->reason == PORTAL_REJECT_FAR ? 0 : msg->reason == PORTAL_REJECT_NONE ? 1 : 2] += 1;
    _ptPending = PortalPending{};
}

// 내 엔트리 — 포털 쪽으로 걷는 중 서버가 「움직임」을 알린 뒤 「섬」을 알리면 서버가 세운 것이다(벽). 내가 세울 때는 걷기 상태를 먼저 끈다
void DummyClient::HandlePortalSector(StatsLocal& stats, const char* packet)
{
    if (!_ptWalking)
        return;
    auto* msg = reinterpret_cast<const MSG_S2C_SECTOR_UPDATES*>(packet);
    uint16_t count = msg->count;
    const uint16_t avail = static_cast<uint16_t>(
        (msg->header.size - offsetof(MSG_S2C_SECTOR_UPDATES, entries)) / sizeof(SectorUpdateEntry));
    if (count > avail)
        count = avail;
    for (uint16_t i = 0; i < count; ++i)
    {
        const SectorUpdateEntry& e = msg->entries[i];
        if (e.playerId != _playerId)
            continue;
        if (UnpackState(e.dirState) != 0)
        {
            _ptSawMoving = true;
        }
        else if (_ptSawMoving)
        {
            stats.portalWallStops += 1;
            _ptSawMoving = false;
        }
    }
}

// 묶음을 안 쓰는 빌드(USE_SECTOR_AGGREGATION=0)는 벽 정지가 내 MOVE_STOP 으로 온다
void DummyClient::HandlePortalMoveStop(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_MOVE_STOP*>(packet);
    if (msg->playerId != _playerId || !_ptWalking)
        return;
    stats.portalWallStops += 1;
    _ptSawMoving = false;
}

void DummyClient::SendPortalUse(StatsLocal& stats, const PortalEnd& portal, PortalKind kind, int64_t nowMs)
{
    MSG_C2S_PORTAL_USE msg;   // 생성자가 크기 · 번호를 채운다
    msg.portalId = portal.id;
    if (_sendBuf.Enqueue(&msg, sizeof(msg)) == 0)
    {
        stats.sendBufferFull += 1;
        return;
    }
    stats.sendPackets += 1;
    stats.portalSent[static_cast<int>(kind)] += 1;
    _ptPending          = PortalPending{};
    _ptPending.kind     = kind;
    _ptPending.portalId = portal.id;
    _ptPending.map      = portal.toMap;
    _ptPending.x        = portal.toX;
    _ptPending.y        = portal.toY;
    _ptPending.sentMs   = nowMs;
}

void DummyClient::SendMoveStartDir(StatsLocal& stats, uint8_t dir)
{
    MSG_C2S_MOVE_START msg;
    msg.header.size = sizeof(msg);
    msg.header.type = MsgType::C2S_MOVE_START;
    msg.direction   = dir;
    msg.x           = _x;
    msg.y           = _y;
    if (_sendBuf.Enqueue(&msg, sizeof(msg)) == 0)
    {
        stats.sendBufferFull += 1;
        return;
    }
    _direction = dir;
    _moving    = true;
    stats.sendPackets += 1;
    stats.moveStartSent += 1;
}

// 포털꾼의 틱 — 답을 기다리는 동안은 선다 · 걷는 중이면 반경 안까지 · 쉬는 중이면 굴려 다음 걸음
void DummyClient::PortalTick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs)
{
    if (_portalUntilMs == 0)
        _portalUntilMs = config.portalForSec > 0 ? nowMs + static_cast<int64_t>(config.portalForSec) * 1000 : INT64_MAX;
    const PortalRoute& route = *_portalRoute;
    if (!route.ok)
        return;   // 표를 못 읽었다 — 아무것도 안 보낸다(시험 P1 이 「표 읽음 0」으로 잡는다)

    // 1 답을 기다리는 중
    if (_ptPending.kind != PortalKind::NONE)
    {
        if (nowMs - _ptPending.sentMs > PORTAL_ANSWER_MS)
        {
            stats.portalNoAnswer += 1;
            _ptPending = PortalPending{};
        }
        return;
    }

    // 2 지금 맵의 포털 — 존 정보 전이면 기다린다. 두 포털 어느 맵도 아니면 「길 잃음」(접속마다 한 번)
    if (_mapId < 0)
        return;
    const PortalEnd* here = _mapId == route.go.map ? &route.go : _mapId == route.back.map ? &route.back : nullptr;
    if (here == nullptr)
    {
        if (!_ptLostCounted)
        {
            _ptLostCounted = true;
            stats.portalLost += 1;
        }
        _ptWalking = false;
        if (_moving)
            SendMoveStop(stats);
        return;
    }
    const PortalEnd& other = here == &route.go ? route.back : route.go;

    // 3 걷는 중 — 반경보다 1칸 안에 들면 서서 누른다. 방향은 세로 먼저(도착 자리와 짝 포털이 같은 x 라 곧게 위로만 걷는다).
    //   방향을 바꿀 때 MOVE_STOP 을 안 보낸다 — 서버는 걷는 중의 MOVE_START 를 방향 바꾸기로 받는다(사냥꾼 HuntMoveStart 와 같다)
    if (_ptWalking)
    {
        const float dx = here->x - _x, dy = here->y - _y;
        if (std::hypot(dx, dy) <= here->radius - PORTAL_STOP_INSIDE)
        {
            _ptWalking   = false;   // 먼저 끈다 — 내가 세운 것을 벽으로 세지 않게
            _ptSawMoving = false;
            if (_moving)
                SendMoveStop(stats);
            SendPortalUse(stats, *here, PortalKind::USE, nowMs);
            return;
        }
        const uint8_t dir = std::fabs(dy) > 0.05f ? (dy > 0 ? DIR_DOWN : DIR_UP) : (dx > 0 ? DIR_RIGHT : DIR_LEFT);
        if (!_moving || _direction != dir)
            SendMoveStartDir(stats, dir);
        return;
    }

    // 4 멈출 때가 지났다 — 선 자리(도착 자리)에서 쉰다
    if (nowMs >= _portalUntilMs)
        return;

    // 5 다음 걸음 — 몫만큼만 굴리고, 섞기 굴림으로 일부러 틀린 누르기 둘을 섞는다
    std::uniform_int_distribution<int> roll(1, 100);
    if (roll(_rng) > config.portalProbability)
        return;
    const int mix = roll(_rng);
    if (mix <= PORTAL_AWAY_PCT && std::hypot(here->x - _x, here->y - _y) > here->radius + 1.0f)
    {
        SendPortalUse(stats, *here, PortalKind::AWAY, nowMs);
    }
    else if (mix <= PORTAL_WRONG_PCT)
    {
        SendPortalUse(stats, other, PortalKind::WRONG, nowMs);
    }
    else
    {
        _ptWalking   = true;
        _ptSawMoving = false;
    }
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
    _mapId    = msg->mapId;
}

void DummyClient::HandleZoneChangeFail(const char* packet)
{
    (void)packet;
    // zoneChangeFail 카운터는 ProcessPackets의 switch에서 증가
}

// ─────────────────────────────────────────────────────────────────
// 맵 사냥 — 맵 사냥꾼만(HuntMapId > 0 · 부하 측정용. 위 더미 QA 사냥꾼 HuntEveryN 과 다른 역할). 서버 판정은 MMOServer Combat.cpp(앞 · 사거리) · CombatSystem.cpp(공격) · MoveHandler.cpp(돌기)
//   틱마다 아는 몬스터(수십)를 한 번 훑는 것이 전부다 — 스레드 하나가 더미 천여 명을 돌린다
// ─────────────────────────────────────────────────────────────────
bool DummyClient::IsMapHunter(const MMOStressConfig& config) const
{
    return config.huntMapId > 0 && !_storageWorker && !_discardWorker && !_sortWorker && !_huntWorker && _portalRoute == nullptr
        && !_blinkWorker && _enhanceTable == nullptr && _equipTable == nullptr && !_friendWorker && !_duelWorker;
}

void DummyClient::MapHuntOnArrive(StatsLocal& stats, const MMOStressConfig& config)
{
    // 새 존 — 옛 존의 몬스터는 다 잊는다. 새 존의 몬스터는 이 뒤에 오는 등장(CREATE)이 알려 준다
    ClearMapHuntMonsters();
    if (_mapId != config.huntMapId)
        return;
    if (_mapHuntVisited)
        stats.mapHuntReenter += 1;
    else
    {
        _mapHuntVisited = true;
        stats.mapHuntEnter += 1;
    }
}

DummyClient::MapHuntMonster* DummyClient::MapHuntFind(int32_t id)
{
    if (_mapHuntBucket.empty() || _mapHuntBucket[static_cast<uint32_t>(id) & (MAPHUNT_BUCKETS - 1)] == 0)
        return nullptr;
    for (MapHuntMonster& m : _mapHuntMonsters)
        if (m.id == id)
            return &m;
    return nullptr;
}

void DummyClient::MapHuntAddEntry(const CreatePlayerEntry& e, int64_t nowMs)
{
    if (e.displayChar != DISPLAY_MONSTER || e.snap.hp <= 0)
        return;   // 사람 · NPC · 쓰러진 몬스터
    if (_mapHuntBucket.empty())
        _mapHuntBucket.assign(MAPHUNT_BUCKETS, 0);
    MapHuntMonster* m = MapHuntFind(e.playerId);
    if (m == nullptr)
    {
        if (_mapHuntMonsters.size() >= MAPHUNT_MAX_MONSTERS)
            return;
        _mapHuntMonsters.push_back(MapHuntMonster{});
        m = &_mapHuntMonsters.back();
        m->id = e.playerId;
        ++_mapHuntBucket[static_cast<uint32_t>(e.playerId) & (MAPHUNT_BUCKETS - 1)];
    }
    m->x      = e.x;
    m->y      = e.y;
    m->atMs   = nowMs;
    m->speed  = e.speed;
    m->dir    = e.direction;
    m->moving = (e.moveState != 0);
}

void DummyClient::MapHuntCreateBatch(const char* packet, int64_t nowMs)
{
    auto* msg = reinterpret_cast<const MSG_S2C_CREATE_PLAYER_BATCH*>(packet);
    uint16_t count = msg->count;
    const uint16_t avail = static_cast<uint16_t>(
        (msg->header.size - offsetof(MSG_S2C_CREATE_PLAYER_BATCH, entries)) / sizeof(CreatePlayerEntry));
    if (count > avail)
        count = avail;
    for (uint16_t i = 0; i < count; ++i)
        MapHuntAddEntry(msg->entries[i], nowMs);
}

void DummyClient::MapHuntDeleteBatch(const char* packet)
{
    if (_mapHuntMonsters.empty())
        return;
    auto* msg = reinterpret_cast<const MSG_S2C_DELETE_PLAYER_BATCH*>(packet);
    uint16_t count = msg->count;
    const uint16_t avail = static_cast<uint16_t>(
        (msg->header.size - offsetof(MSG_S2C_DELETE_PLAYER_BATCH, entries)) / sizeof(DeletePlayerBatchEntry));
    if (count > avail)
        count = avail;
    for (uint16_t i = 0; i < count; ++i)
        MapHuntRemove(msg->entries[i].playerId);
}

void DummyClient::MapHuntSectorUpdates(const char* packet, int64_t nowMs)
{
    // 섹터 묶음 엔트리는 대부분 사람이다 — 번호 칸이 비었으면 1바이트 읽고 넘어간다. 걸린 것만 벡터를 찾는다
    auto* msg = reinterpret_cast<const MSG_S2C_SECTOR_UPDATES*>(packet);
    uint16_t count = msg->count;
    const uint16_t avail = static_cast<uint16_t>(
        (msg->header.size - offsetof(MSG_S2C_SECTOR_UPDATES, entries)) / sizeof(SectorUpdateEntry));
    if (count > avail)
        count = avail;
    const uint8_t* bucket = _mapHuntBucket.data();   // 아는 몬스터가 있을 때만 불린다 — 칸은 이미 있다
    for (uint16_t i = 0; i < count; ++i)
    {
        const SectorUpdateEntry& e = msg->entries[i];
        if (bucket[static_cast<uint32_t>(e.playerId) & (MAPHUNT_BUCKETS - 1)] == 0)
            continue;
        MapHuntMoved(e.playerId, DequantizePos(e.qx), DequantizePos(e.qy),
                  UnpackDir(e.dirState), UnpackState(e.dirState) != 0 ? 1 : 0, nowMs);
    }
}

void DummyClient::MapHuntMoved(int32_t id, float x, float y, int dir, int moving, int64_t nowMs)
{
    MapHuntMonster* m = MapHuntFind(id);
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

void DummyClient::MapHuntRemove(int32_t id)
{
    if (_mapHuntBucket.empty())
        return;
    uint8_t& slot = _mapHuntBucket[static_cast<uint32_t>(id) & (MAPHUNT_BUCKETS - 1)];
    if (slot == 0)
        return;
    for (size_t i = 0; i < _mapHuntMonsters.size(); ++i)
    {
        if (_mapHuntMonsters[i].id != id)
            continue;
        _mapHuntMonsters[i] = _mapHuntMonsters.back();   // 순서는 안 쓴다 — 끝 것을 옮겨 채운다
        _mapHuntMonsters.pop_back();
        --slot;
        if (id == _mapHuntTargetId)
            _mapHuntTargetId = 0;
        return;
    }
}

void DummyClient::MapHuntOnDeath(StatsLocal& stats, const char* packet, int64_t nowMs)
{
    auto* msg = reinterpret_cast<const MSG_S2C_DEATH*>(packet);
    if (msg->targetId == _playerId)
    {
        // 내 죽음 — 서버가 걷기를 멈췄다. 사냥 맵 밖(던전)이면 3초 뒤 마을로 옮겨지고(CombatHandler.cpp TickRespawn) 거기서 존 이동으로 돌아온다
        _mapHuntDead   = true;
        _mapHuntDeadMs = nowMs;
        _moving     = false;
        ClearMapHuntMonsters();
        stats.mapHuntSelfDeath += 1;
        return;
    }
    MapHuntMonster* m = MapHuntFind(msg->targetId);
    if (m == nullptr)
        return;   // 사람(다른 더미)의 죽음 · 모르는 몬스터
    stats.mapHuntMonsterDeathSeen += 1;
    if (m->id == _mapHuntLastAttackedId)
    {
        // 내가 친 몬스터가 곁에서 죽었다 — 조금 뒤 줍는다(서버가 2칸 안 가장 가까운 것을 고른다 · 막타 친 사람이 먼저라 나머지는 not_owner 로 거절된다)
        float mx, my;
        MapHuntPos(*m, nowMs, mx, my);
        const float dx = mx - _x;
        const float dy = my - _y;
        if (dx * dx + dy * dy <= MAPHUNT_PICKUP_DIST * MAPHUNT_PICKUP_DIST)
            _mapHuntPickupAtMs = nowMs + MAPHUNT_PICKUP_DELAY_MS;
        _mapHuntLastAttackedId = 0;
    }
    MapHuntRemove(msg->targetId);
}

void DummyClient::MapHuntPos(const MapHuntMonster& m, int64_t nowMs, float& x, float& y) const
{
    x = m.x;
    y = m.y;
    if (!m.moving || m.speed <= 0 || nowMs <= m.atMs)
        return;
    float dt = static_cast<float>(nowMs - m.atMs) / 1000.0f;
    if (dt > MAPHUNT_PREDICT_MAX_SEC)
        dt = MAPHUNT_PREDICT_MAX_SEC;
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

void DummyClient::MapHuntSkipTarget(StatsLocal& stats, int64_t nowMs)
{
    _mapHuntSkipId      = _mapHuntTargetId;
    _mapHuntSkipUntilMs = nowMs + MAPHUNT_SKIP_MS;
    _mapHuntTargetId    = 0;
    stats.mapHuntTargetSkip += 1;
    if (_moving)
        SendMoveStop(stats);
}

bool DummyClient::MapHuntTick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs)
{
    // 1) 쓰러져 있으면 아무것도 안 보낸다 — 서버가 죽은 동안의 걷기 · 공격 · 존 이동을 버린다
    if (_mapHuntDead)
    {
        if (nowMs - _mapHuntDeadMs < MAPHUNT_DEAD_MAX_MS)
            return true;
        _mapHuntDead = false;   // 부활을 놓쳤다 — 다시 움직여 본다
    }

    // 2) 운영자 켜기 — 접속마다 한 번. 맵을 고르는 존 이동은 운영자만 된다(MapManager.cpp — 아니면 사유 3).
    //    첫 /gm = 운영자 + GM 모드(강한 몸) · 두 번째 /gm = GM 모드만 끔, 운영자는 접속 동안 남는다(CommandHandler.cpp).
    //    GM 모드를 켠 채 두면 체력 100만 · 공격력 3000 이라 몬스터가 한 대에 죽고 사냥꾼은 안 죽어 사람의 사냥 부하와 달라진다
    if (_mapHuntAdminAskMs == 0)
    {
        SendCommand(stats, "/gm");
        SendCommand(stats, "/gm");
        _mapHuntAdminAskMs = nowMs;
        stats.mapHuntAdminAsk += 1;
        return true;
    }
    if (!_mapHuntAdmin && nowMs - _mapHuntAdminAskMs < MAPHUNT_ADMIN_WAIT_MS)
        return true;

    // 3) 사냥 맵이 아니면(접속 직후 마을 · 죽어서 마을) 존 이동 — 들어갈 때까지 간격을 두고 다시. 거절 사유는 ProcessPackets 가 센다
    if (_mapId != config.huntMapId)
    {
        if (nowMs >= _mapHuntZoneRetryMs)
        {
            SendZoneChange(stats, config.huntMapId);
            std::uniform_int_distribution<int> jitter(0, static_cast<int>(MAPHUNT_ZONE_JITTER_MS));
            _mapHuntZoneRetryMs = nowMs + MAPHUNT_ZONE_RETRY_MS + jitter(_rng);
        }
        return true;
    }

    // 3-1) 원거리 직업으로 — 답(S2C_MY_JOB)이 오기 전엔 아무것도 안 친다(근접이면 사람을 때린다). 고르기는 한 번뿐이라 이미 다른 직업인 캐릭터도 되게 운영자 명령으로 바꾼다
    if (_mapHuntJob != MAPHUNT_JOB)
    {
        if (nowMs >= _mapHuntJobRetryMs)
        {
            SendCommand(stats, "/job 2");   // MAPHUNT_JOB
            _mapHuntJobRetryMs = nowMs + MAPHUNT_JOB_RETRY_MS;
        }
        return true;
    }

    // 4) 줍기 — 내가 친 몬스터가 곁에서 죽었다(MapHuntOnDeath 가 잡아 둔 때)
    if (_mapHuntPickupAtMs != 0 && nowMs >= _mapHuntPickupAtMs)
    {
        _mapHuntPickupAtMs = 0;
        SendMapHuntPickup(stats);
    }

    // 5) 대상 — 가장 가까운 몬스터. 지금 대상과 거리가 비슷하면(MAPHUNT_RETARGET 안) 그대로 둔다
    const MapHuntMonster* best = nullptr;
    float bestX = 0.0f, bestY = 0.0f, bestD2 = FLT_MAX;
    const MapHuntMonster* cur = nullptr;
    float curX = 0.0f, curY = 0.0f, curD2 = 0.0f;
    const bool skipping = nowMs < _mapHuntSkipUntilMs;
    for (const MapHuntMonster& m : _mapHuntMonsters)
    {
        if (skipping && m.id == _mapHuntSkipId)
            continue;
        float mx, my;
        MapHuntPos(m, nowMs, mx, my);
        const float d2 = (mx - _x) * (mx - _x) + (my - _y) * (my - _y);
        if (m.id == _mapHuntTargetId)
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
        _mapHuntTargetId = 0;
        return false;   // 아는 몬스터가 없다 — 예전처럼 돌아다닌다(무작위 존 이동은 Tick 이 뺀다)
    }
    int32_t tid  = best->id;
    float   tx   = bestX;
    float   ty   = bestY;
    float   dist = std::sqrt(bestD2);
    if (cur != nullptr && cur != best)
    {
        const float curDist = std::sqrt(curD2);
        if (curDist <= dist + MAPHUNT_RETARGET)
        {
            tid = cur->id; tx = curX; ty = curY; dist = curDist;
        }
    }
    if (tid != _mapHuntTargetId)
    {
        _mapHuntTargetId   = tid;
        _mapHuntBestDist   = dist;
        _mapHuntProgressMs = nowMs;
        _mapHuntMissStreak = 0;
    }
    const float dx = tx - _x;
    const float dy = ty - _y;

    // 6) 닿으면 — 앞으로 돌아서 친다. 원거리 직업이지만 5칸에서 쏘지 않고 붙는다 — 줍기 반경이 2칸이라 멀리서 잡으면 줍기 부하가 준다(4칸에서 쳤더니 2분에 1,250번 · 붙으면 3,600~5,100번 · 300명)
    if (dist <= MAPHUNT_REACH)
    {
        _mapHuntBestDist   = dist;
        _mapHuntProgressMs = nowMs;   // 닿아 있는 동안은 「못 다가감」이 아니다
        const uint8_t face = MapHuntFaceDir(dx, dy);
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
        if (nowMs - _mapHuntLastAttackMs >= MAPHUNT_ATTACK_MS)
        {
            if (_mapHuntMissStreak >= MAPHUNT_MISS_LIMIT)
            {
                MapHuntSkipTarget(stats, nowMs);
                return true;
            }
            SendAttack(stats, tid);
            _mapHuntLastAttackMs   = nowMs;
            _mapHuntLastAttackedId = tid;
            ++_mapHuntMissStreak;     // 맞히면 S2C_DAMAGE(attackerId = 나)가 0 으로 되돌린다
        }
        return true;
    }

    // 7) 못 다가가면 제쳐 둔다 — 막힌 칸에 걸렸거나 몬스터가 같이 걷는다
    if (dist < _mapHuntBestDist - MAPHUNT_PROGRESS)
    {
        _mapHuntBestDist   = dist;
        _mapHuntProgressMs = nowMs;
    }
    else if (nowMs - _mapHuntProgressMs > MAPHUNT_STALL_MS)
    {
        MapHuntSkipTarget(stats, nowMs);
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
        if (along > MAPHUNT_AXIS_DONE)
            want = _direction;
    }
    if (want == 0)
        want = MapHuntFaceDir(dx, dy);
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
    _direction = static_cast<uint8_t>(dist(_rng));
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
void DummyClient::SendWhisper(StatsLocal& stats, const MMOStressConfig& config)
{
    const int clientCount = config.clientCount;
    std::uniform_int_distribution<int> pick(0, clientCount + clientCount / 10 - 1);
    int to = pick(_rng);
    // 친구꾼(번호 % N == N − 4)에게는 안 보낸다 — 스스로 끊고 다시 들어와 그 사이 받을 귓속말이 길 위에서 사라진다(12-16). 옆 번호로(그 번호가 없으면 「없음」 실패가 된다)
    if (config.friendEveryN >= 5 && to < clientCount && to % config.friendEveryN == config.friendEveryN - 4)
        ++to;
    // 결투꾼(번호 % N == 3)도 같은 까닭으로 옆 번호로(12-16). N = 10 이면 친구꾼 다음 번호는 끝자리 7 · 결투꾼 다음은 4 라 겹쳐 밀리지 않는다
    if (config.duelEveryN > 3 && to < clientCount && to % config.duelEveryN == 3)
        ++to;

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

// ─────────────────────────────────────────────────────────────────
// 배후 이동 — 배후꾼만(더미 QA · 12-16). 서버 판정 차례는 MMOServer SkillSystem.cpp(시전자 → 대상 → 갈 자리) · 뒤 자리 식은 SkillTable.h BehindTarget.
//   한 번에 시전 하나 — 성공은 시전 방송(나 · 그 스킬) + 본인 자리 동기화 두 장을 다 받았을 때, 거절은 SKILL_FAIL 한 장.
//   보내는 꼴 넷: 보통(멈춘 몬스터 — 성공 또는 BLOCKED) · 대상 0(NO_TARGET) · 일부러 멀리(OUT_OF_RANGE) · 쿨타임 중(COOLDOWN)
// ─────────────────────────────────────────────────────────────────
void DummyClient::ClearBlinkSession()
{
    _blinkMobs.clear();
    _blinkReadyMs    = 0;
    _blinkCastMs     = 0;
    _blinkProbeArmed = false;
    _mp              = -1;
    _bkPending       = BlinkPending{};
}

void DummyClient::PublishBlinkChar(StatsLocal& stats)
{
    stats.blinkChars[_devCharacterId] = BlinkCharView{ _blinkOkTotal, _x, _y, _mp };
}

void DummyClient::BlinkSeeEntry(StatsLocal& stats, const CreatePlayerEntry& e)
{
    if (e.displayChar != DISPLAY_MONSTER)
        return;
    _blinkMobs[e.playerId] = BlinkMob{ e.x, e.y, e.moveState == 0 };
    if (!_blinkSawCounted)
    {
        _blinkSawCounted = true;
        stats.blinkSawMonster += 1;
    }
}

void DummyClient::BlinkPlace(int32_t id, float x, float y, int moving)
{
    const auto it = _blinkMobs.find(id);
    if (it == _blinkMobs.end())
        return;
    it->second.x = x;
    it->second.y = y;
    if (moving >= 0)
        it->second.stopped = (moving == 0);
}

void DummyClient::HandleBlinkDeleteBatch(const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_DELETE_PLAYER_BATCH*>(packet);
    uint16_t count = msg->count;
    const uint16_t avail = static_cast<uint16_t>(
        (msg->header.size - offsetof(MSG_S2C_DELETE_PLAYER_BATCH, entries)) / sizeof(DeletePlayerBatchEntry));
    if (count > avail)
        count = avail;
    for (uint16_t i = 0; i < count; ++i)
        _blinkMobs.erase(msg->entries[i].playerId);
}

// 섹터 묶음 — 몬스터 자리는 주로 이것으로 온다. 걷는 몬스터는 자리를 띄엄띄엄 보내므로(서버 주기 동기화) 멈춤(state 0)인 것만 보통 시전의 대상으로 쓴다
void DummyClient::HandleBlinkSector(const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_SECTOR_UPDATES*>(packet);
    uint16_t count = msg->count;
    const uint16_t avail = static_cast<uint16_t>(
        (msg->header.size - offsetof(MSG_S2C_SECTOR_UPDATES, entries)) / sizeof(SectorUpdateEntry));
    if (count > avail)
        count = avail;
    for (uint16_t i = 0; i < count; ++i)
    {
        const SectorUpdateEntry& e = msg->entries[i];
        BlinkPlace(e.playerId, DequantizePos(e.qx), DequantizePos(e.qy), UnpackState(e.dirState) != 0 ? 1 : 0);
    }
}

// 시전 방송 — 주변 모두에게 온다. 나 · 그 스킬만 본다. 쿨타임은 이 순간부터 센다(서버는 처리한 틱부터 — 받는 쪽이 늦으니 늘 서버보다 뒤에 끝난다)
void DummyClient::HandleBlinkCast(StatsLocal& stats, const MMOStressConfig& config, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_SKILL_CAST*>(packet);
    if (msg->casterId != _playerId || msg->skillId != static_cast<uint16_t>(config.blinkSkillId))
        return;
    const int64_t now = NowMs();
    _blinkCastMs  = now;
    _blinkReadyMs = now + config.blinkCooldownMs + BLINK_READY_SLACK_MS;
    if (_bkPending.kind != BlinkKind::NORMAL || _bkPending.gotCast)
    {
        stats.blinkUnexpected += 1;   // 거절을 기대했는데 시전됐다 · 안 기다리는 시전
        return;
    }
    _bkPending.gotCast = true;
    if (_bkPending.gotSync)
        FinishBlinkOk(stats, config);
}

// 자리 동기화 — HandleSyncPosition 이 내 자리를 이미 고쳤다. 남의 것이면 몬스터 자리(멈춤 여부는 그대로)
void DummyClient::HandleBlinkSync(StatsLocal& stats, const MMOStressConfig& config, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_SYNC_POSITION*>(packet);
    if (msg->playerId != _playerId)
    {
        BlinkPlace(msg->playerId, msg->x, msg->y, -1);
        return;
    }
    PublishBlinkChar(stats);   // 배후꾼은 안 걸으니 내 자리가 바뀌는 길은 이것뿐이다 — 장부(B7)에 바로
    if (_bkPending.kind != BlinkKind::NORMAL || _bkPending.gotSync)
    {
        stats.blinkUnexpected += 1;   // 옮겨지면 안 될 때 옮겨졌다
        return;
    }
    _bkPending.gotSync = true;
    if (_bkPending.gotCast)
        FinishBlinkOk(stats, config);
}

// 거절 — 본인에게만 온다. 사유마다 세고, 기다리던 꼴의 기대 사유와 견준다
void DummyClient::HandleBlinkFail(StatsLocal& stats, const MMOStressConfig& config, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_SKILL_FAIL*>(packet);
    if (msg->skillId != static_cast<uint16_t>(config.blinkSkillId))
        return;
    if (msg->reason < MMOStats::BLINK_FAIL_SLOTS)
        stats.blinkRejected[msg->reason] += 1;
    uint8_t want = 0xFF;
    switch (_bkPending.kind)
    {
    case BlinkKind::NORMAL:         want = static_cast<uint8_t>(SkillFail::BLOCKED); break;        // 더미는 막힌 칸 표를 몰라 나무 · 맵 끝 옆 몬스터에서 자연히 난다
    case BlinkKind::TARGET0:        want = static_cast<uint8_t>(SkillFail::NO_TARGET); break;
    case BlinkKind::AWAY:           want = static_cast<uint8_t>(SkillFail::OUT_OF_RANGE); break;
    case BlinkKind::COOLDOWN_PROBE: want = static_cast<uint8_t>(SkillFail::COOLDOWN); break;     // 쿨타임은 대상 고르기보다 먼저 본다(CheckCaster)
    case BlinkKind::NONE:           break;
    }
    if (msg->reason != want || _bkPending.gotCast || _bkPending.gotSync)
        stats.blinkUnexpected += 1;
    _bkPending = BlinkPending{};
}

void DummyClient::HandleBlinkMp(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_ACTOR_MP*>(packet);
    if (msg->actorId != _playerId)
        return;
    _mp = msg->mp;
    PublishBlinkChar(stats);
}

// 성공 — 내려선 자리 대조: 보낸 순간 (대상 − 나)의 4방향(서버와 같은 규칙 — 더 큰 축 · 보낼 때 대각선은 걸렀다)으로
//   (내려선 자리 − 대상)을 앞 · 옆 성분으로 나눠 앞 = 내려설 거리(BlinkLandGapX100 / 100) · 옆 = 0 에서 각 0.6 안인가
void DummyClient::FinishBlinkOk(StatsLocal& stats, const MMOStressConfig& config)
{
    const float dx = _bkPending.mobX - _bkPending.fromX, dy = _bkPending.mobY - _bkPending.fromY;
    const bool horizontal = std::fabs(dx) >= std::fabs(dy);
    const float fx = horizontal ? (dx >= 0 ? 1.0f : -1.0f) : 0.0f;
    const float fy = horizontal ? 0.0f : (dy >= 0 ? 1.0f : -1.0f);
    const float rx = _x - _bkPending.mobX, ry = _y - _bkPending.mobY;
    const float along = rx * fx + ry * fy;
    const float side = rx * -fy + ry * fx;
    const float gap = static_cast<float>(config.blinkLandGapX100) / 100.0f;
    if (std::fabs(along - gap) > BLINK_LAND_TOL || std::fabs(side) > BLINK_LAND_TOL)
        stats.blinkBadLanding += 1;
    stats.blinkOk += 1;
    _blinkOkTotal += 1;
    std::uniform_int_distribution<int> roll(1, 100);
    _blinkProbeArmed = roll(_rng) <= BLINK_PROBE_PCT;
    PublishBlinkChar(stats);
    _bkPending = BlinkPending{};
}

void DummyClient::SendBlink(StatsLocal& stats, BlinkKind kind, int32_t target, const MMOStressConfig& config, int64_t nowMs)
{
    MSG_C2S_USE_SKILL msg{};
    msg.header.size   = sizeof(msg);
    msg.header.type   = MsgType::C2S_USE_SKILL;
    msg.targetActorId = target;
    msg.skillId       = static_cast<uint16_t>(config.blinkSkillId);
    if (!Queue(stats, &msg, sizeof(msg)))
        return;   // 보내기 버퍼가 찼다 — 안 보낸 것은 안 센다(sendBufferFull 이 센다)
    stats.blinkSent[static_cast<int>(kind)] += 1;
    _bkPending = BlinkPending{};
    _bkPending.kind   = kind;
    _bkPending.target = target;
    _bkPending.sentMs = nowMs;
    _bkPending.fromX  = _x;
    _bkPending.fromY  = _y;
    const auto it = _blinkMobs.find(target);
    if (it != _blinkMobs.end())
    {
        _bkPending.mobX = it->second.x;
        _bkPending.mobY = it->second.y;
    }
}

void DummyClient::BlinkTick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs)
{
    if (_bkPending.kind != BlinkKind::NONE)
    {
        if (nowMs - _bkPending.sentMs > BLINK_ANSWER_MS)
        {
            stats.blinkNoAnswer += 1;
            _bkPending = BlinkPending{};
        }
        return;
    }
    if (_blinkUntilMs == 0)
        _blinkUntilMs = config.blinkForSec > 0 ? nowMs + static_cast<int64_t>(config.blinkForSec) * 1000 : INT64_MAX;
    if (nowMs >= _blinkUntilMs || config.blinkSkillId <= 0)
        return;

    // 쿨타임 시험 — 성공 직후(30%) 한 번. 대상은 아무 몬스터나(쿨타임은 대상보다 먼저 본다) · 아는 몬스터가 없으면 0
    if (_blinkProbeArmed)
    {
        _blinkProbeArmed = false;
        if (nowMs < _blinkCastMs + config.blinkCooldownMs - BLINK_PROBE_MARGIN_MS)
        {
            SendBlink(stats, BlinkKind::COOLDOWN_PROBE, _blinkMobs.empty() ? 0 : _blinkMobs.begin()->first, config, nowMs);
            return;
        }
    }
    if (nowMs < _blinkReadyMs)
        return;
    std::uniform_int_distribution<int> roll(1, 100);
    if (roll(_rng) > config.blinkProbability)
        return;

    const int mix = roll(_rng);
    if (mix <= BLINK_TARGET0_PCT)
    {
        SendBlink(stats, BlinkKind::TARGET0, 0, config, nowMs);
        return;
    }
    const float range = static_cast<float>(config.blinkRange);
    if (mix <= BLINK_AWAY_PCT)
    {
        // 일부러 멀리 — 멈춘 몬스터 중 사거리 + 2.5 ~ 25 칸
        for (const auto& [id, m] : _blinkMobs)
        {
            const float d = std::hypot(m.x - _x, m.y - _y);
            if (m.stopped && d >= range + BLINK_AWAY_EXTRA && d <= BLINK_AWAY_MAX)
            {
                SendBlink(stats, BlinkKind::AWAY, id, config, nowMs);
                return;
            }
        }
        // 없으면 보통으로
    }
    // 보통 — 멈춘 몬스터 중 1.5 ~ 사거리 − 1 칸 · 대각선이 아닌 가장 가까운 것. 없으면 이번 틱은 쉰다
    int32_t best = 0;
    float bestD = 0.0f;
    for (const auto& [id, m] : _blinkMobs)
    {
        if (!m.stopped)
            continue;
        const float dx = m.x - _x, dy = m.y - _y;
        const float d = std::hypot(dx, dy);
        if (d < BLINK_NEAR_MIN || d > range - BLINK_RANGE_SLACK || std::fabs(std::fabs(dx) - std::fabs(dy)) < BLINK_AXIS_MARGIN)
            continue;
        if (best == 0 || d < bestD)
        {
            best = id;
            bestD = d;
        }
    }
    if (best != 0)
        SendBlink(stats, BlinkKind::NORMAL, best, config, nowMs);
}

// ─────────────────────────────────────────────────────────────────
// 장비 강화 — 강화꾼만(더미 QA · 12-16 장비 강화 설계 10절). 서버 판정 순서 · 답이 오는 차례는 MMOServer EnhanceSystem.cpp · Protocol.h 강화 절
//   한 번에 요청 하나. 답 대조: 성공 = 칸 패킷(새 단계) → 돈(−비용) → 결과 · 실패 = 돈 → 결과 · 거절 = 결과뿐.
//   단계 장부((아이템, 단계) → 개수)를 입장 목록에서 세고 성공 때만 옮긴다 — 답 · 정리 · 끼우기 뒤마다 칸 그림과 견준다(두 벌 · 사라짐)
// ─────────────────────────────────────────────────────────────────
namespace
{
    constexpr int32_t  SMITH_NPC_ID           = 3;      // 대장장이 — NpcTable.csv enhance 1 · 맵 0 (42,16) 반경 10. 시험이 강화꾼의 캐릭터 행을 그 곁에 심는다
    constexpr int64_t  ENHANCE_ANSWER_MS      = 2000;   // 결과 한 장 · 끼우기 칸 패킷을 이만큼 못 받으면 「답 없음」(설계 10절 — 마을 한 곳 왕복은 수 ms)
    constexpr int64_t  ENHANCE_STATS_MS       = 500;    // 착용 칸 성공 뒤 S2C_MY_STATS 를 기다리는 시간(그 틱 끝 · CStatSync — 틱 40ms 의 열두 배)
    constexpr int64_t  ENHANCE_SORT_MS        = 500;    // 정리를 보낸 뒤 칸 패킷을 모으는 시간(서버는 받은 틱에 바뀐 칸마다 한 장씩 보낸다)
    constexpr int64_t  ENHANCE_EQUIP_STATS_MS = 300;    // 끼우기 칸 패킷 둘 뒤 MY_STATS 를 기다리는 시간 — 오면 공격력 기준값만 바꾼다
    constexpr int64_t  ENHANCE_EQUIP_GAP_MS   = 1200;   // 끼우기 사이 — 서버 끼우기 대기 1초(ItemSystem.h EQUIP_COOLDOWN_FRAMES) + 틈
    constexpr int      ENHANCE_WRONG_PCT      = 10;     // 일부러 틀리는 몫(%) — NPC 0 · 아이템 번호 +1 · 단계 +1 · 금창약 칸 · 빈 장비 칸 다섯을 고루
    constexpr int      ENHANCE_SORT_PCT       = 8;      // 정리 몫(%)
    constexpr int      ENHANCE_EQUIP_PCT      = 5;      // 끼우기 몫(%) — 나머지는 강화
    constexpr uint16_t ENHANCE_WORN_SLOT      = EQUIP_SLOT_FIRST;   // 착용 칸(무기 900)
    constexpr uint16_t ENHANCE_EQUIP_TAB_END  = 20;     // 장비 탭 칸 0~19(Protocol.h INV_TAB_RANGES[0])
    constexpr uint16_t ENHANCE_USE_FIRST      = 100, ENHANCE_USE_END = 120;   // 소비 탭 — 일부러 틀리기(NOT_EQUIP)에 금창약 칸을 쓴다
    constexpr int      ENHANCE_REJ_NO_NPC = 3, ENHANCE_REJ_BAD_SLOT = 6, ENHANCE_REJ_ITEM_CHANGED = 7, ENHANCE_REJ_LEVEL_CHANGED = 8,
                       ENHANCE_REJ_NOT_EQUIP = 9, ENHANCE_REJ_MAX_LEVEL = 11;   // 와이어 EnhanceResult 값(WireReasons.h 가 못박는다)
    bool IsEnhanceEquipSlot(uint16_t slot) { return slot < ENHANCE_EQUIP_TAB_END || slot == ENHANCE_WORN_SLOT; }

    std::map<std::pair<int32_t, int>, int> EnhancePairs(const DummyItemView& cells)
    {
        std::map<std::pair<int32_t, int>, int> out;
        for (const auto& c : cells)
            if (IsEnhanceEquipSlot(c.first))
                out[{ c.second.itemId, static_cast<int>(c.second.enhance) }] += c.second.count;
        return out;
    }

    // 두 칸 그림의 다른 칸 수(빈 칸 포함) — 정리의 답(바뀐 칸마다 한 장)과 견준다
    int CellDiff(const DummyItemView& a, const DummyItemView& b)
    {
        std::set<uint16_t> keys;
        for (const auto& c : a) keys.insert(c.first);
        for (const auto& c : b) keys.insert(c.first);
        int n = 0;
        for (const uint16_t k : keys)
        {
            const auto ia = a.find(k), ib = b.find(k);
            const DummyItemCell va = ia == a.end() ? DummyItemCell{} : ia->second;
            const DummyItemCell vb = ib == b.end() ? DummyItemCell{} : ib->second;
            n += (va != vb) ? 1 : 0;
        }
        return n;
    }
}

// ─────────────────────────────────────────────────────────────────
// 보호구 · 장신구 착용 칸 — 장착꾼(더미 QA · 12-17). 가방 칸과 착용 칸 다섯 사이로 끼우고 빼고 가끔 일부러 틀린다.
//   기대(칸 둘 · 능력치 차 · 거절 사유)는 서버를 안 보고 표(EquipTableView)와 서버 확인 순서(ItemSystem.h EquipReject)로 따로 계산한다
// ─────────────────────────────────────────────────────────────────
namespace
{
    constexpr int64_t  EQUIP_ANSWER_MS = 2000;   // 칸 패킷 둘 · 거절 한 장을 이만큼 못 받으면 「답 없음」(마을 한 곳 왕복은 수 ms)
    constexpr int64_t  EQUIP_STATS_MS  = 500;    // 칸 패킷 둘 뒤 능력치 알림(틱 끝 CStatSync — MY_STATS · 내 ACTOR_STATS)을 모으는 시간 · 틱 40ms 의 열두 배
    constexpr int64_t  EQUIP_GAP_MS    = 1200;   // 성공 사이 — 서버 끼우기 대기 1초(ItemSystem.h EQUIP_COOLDOWN_FRAMES) + 틈. 거절은 대기를 안 건다
    constexpr int      EQUIP_PUT_PCT   = 60;     // 끼우기 몫(%) · 다음 30 = 빼기 · 나머지 10 = 일부러 틀리기(설계 7절)
    constexpr int      EQUIP_TAKE_PCT  = 30;
    constexpr uint16_t EQUIP_TAB_END   = 20;     // 장비 탭 칸 0~19(Protocol.h INV_TAB_RANGES[0])
    constexpr uint16_t EQUIP_USE_SLOT  = 100;    // 소비 탭 첫 칸 — 일부러 틀리기(NOT_EQUIPPABLE)에 쓴다(시험이 금창약을 심는다)
    constexpr int EQ_REJ_BAD_SLOT = 0, EQ_REJ_EMPTY = 1, EQ_REJ_NOT_EQUIPPABLE = 2, EQ_REJ_TAB_FULL = 5, EQ_REJ_ITEM_CHANGED = 7,
                  EQ_REJ_WRONG_JOB = 8, EQ_REJ_LEVEL_TOO_LOW = 9;
    static_assert(EQ_REJ_BAD_SLOT == static_cast<int>(EquipFail::BAD_SLOT) && EQ_REJ_EMPTY == static_cast<int>(EquipFail::EMPTY) &&
                  EQ_REJ_NOT_EQUIPPABLE == static_cast<int>(EquipFail::NOT_EQUIPPABLE) && EQ_REJ_TAB_FULL == static_cast<int>(EquipFail::TAB_FULL) &&
                  EQ_REJ_ITEM_CHANGED == static_cast<int>(EquipFail::ITEM_CHANGED), "장착꾼의 거절 기대 값은 와이어 EquipFail 과 같아야 한다");
    static_assert(static_cast<int>(EquipFail::WRONG_JOB) == 8 && static_cast<int>(EquipFail::LEVEL_TOO_LOW) == 9,
                  "EquipFail 끝 두 값(12-17) - proto.js EQUIP_FAIL 과 더미 지표 이름(StressMonitorServer)을 같이 고칠 것");
    static_assert(EQ_REJ_WRONG_JOB == static_cast<int>(EquipFail::WRONG_JOB) && EQ_REJ_LEVEL_TOO_LOW == static_cast<int>(EquipFail::LEVEL_TOO_LOW), "");
    static_assert(MMOStats::EQUIP_FAILS == static_cast<int>(EquipFail::COUNT) && MMOStats::EQUIP_PARTS == INVENTORY_WORN_SLOTS,
                  "끼우기 거절 사유 · 착용 칸을 늘렸으면 더미 지표 칸(MMOStats) · 이름(StressMonitorServer) · 시험도");

    // (아이템 → 개수) 묶음 — 가방 + 착용 칸. 끼우기 · 빼기는 옮기기만 하니 늘 첫 입장 목록과 같아야 한다
    std::map<int32_t, int64_t> EquipItemCounts(const DummyItemView& cells)
    {
        std::map<int32_t, int64_t> out;
        for (const auto& c : cells)
            out[c.second.itemId] += c.second.count;
        return out;
    }

    // 가방 칸 번호인가 — 탭 구간(Protocol.h INV_TAB_RANGES)을 돈다. 착용 칸 · 창고 칸 · 없는 번호는 아니다(서버 FindInvSlot + IsWornIndex)
    bool IsEquipBagSlot(uint16_t slot)
    {
        for (const InvTabRange& r : INV_TAB_RANGES)
            if (slot >= r.firstSlot && slot < r.firstSlot + r.slotCount)
                return true;
        return false;
    }
}

void DummyClient::ClearEquipSession()
{
    if (_eqPending.op >= 0)
        _eqCut += 1;   // 답 전에 끊겼다 — 다음 틱에 「답 없음」으로 센다(여기는 stats 를 모른다)
    _eqCells.clear();
    _eqCellsKnown = false;
    _eqJob        = -1;
    _eqLevel      = -1;
    _eqAttack     = INT32_MIN;
    _eqDefense    = INT32_MIN;
    _eqMaxHp      = -1;
    _eqPending    = EquipPending{};
}

void DummyClient::PublishEquip(StatsLocal& stats)
{
    EquipCharView& v = stats.equipChars[_devCharacterId];
    v.cells   = _eqCells;
    v.attack  = _eqAttack;
    v.defense = _eqDefense;
    v.maxHp   = _eqMaxHp;
}

// 가방 전체(입장 때 한 장) — 가방 칸 · 착용 칸을 담는다. 첫 접속의 묶음이 끝까지의 기준이다(다시 붙어도 DB 가 같은 묶음을 돌려줘야 한다)
void DummyClient::HandleEquipInventory(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_INVENTORY*>(packet);
    uint16_t count = msg->count;
    const uint16_t avail = static_cast<uint16_t>((msg->header.size - offsetof(MSG_S2C_INVENTORY, entries)) / sizeof(InventoryEntry));
    if (count > avail)
        count = avail;
    _eqCells.clear();
    for (uint16_t i = 0; i < count; ++i)
    {
        const InventoryEntry& e = msg->entries[i];
        if (e.itemId != 0 && e.count > 0 && (e.slot < STORAGE_SLOT_FIRST || e.slot >= EQUIP_SLOT_FIRST))
            _eqCells[e.slot] = { e.itemId, e.count, e.enhance };
    }
    _eqCellsKnown = true;
    if (_eqSeed.empty())
        _eqSeed = EquipItemCounts(_eqCells);
    PublishEquip(stats);
}

void DummyClient::HandleEquipSlot(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_INVENTORY_SLOT*>(packet);
    if (msg->slot >= STORAGE_SLOT_FIRST && msg->slot < EQUIP_SLOT_FIRST)
    {
        stats.equipUnexpected += 1;   // 창고 칸 — 장착꾼은 창고를 안 쓴다
        return;
    }
    const DummyItemCell cell = (msg->itemId == 0 || msg->count <= 0) ? DummyItemCell{} : DummyItemCell{ msg->itemId, msg->count, msg->enhance };
    if (cell.itemId == 0)
        _eqCells.erase(msg->slot);
    else
        _eqCells[msg->slot] = cell;
    EquipPending& p = _eqPending;
    if (p.op < 0 || p.expect != -1 || p.slotPackets >= 2)
    {
        stats.equipUnexpected += 1;   // 기다리지 않던 칸 패킷(거절 기대 · 셋째 장 · 요청 없음)
    }
    else
    {
        if (msg->slot == p.toSlot && cell == p.toCell)
            p.seen |= 1;
        else if (msg->slot == p.fromSlot && cell == p.fromCell)
            p.seen |= 2;
        else
            p.slotWrong = true;
        if (++p.slotPackets == 2)
            p.doneMs = NowMs();
    }
    PublishEquip(stats);
}

void DummyClient::HandleEquipFail(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_EQUIP_FAIL*>(packet);
    EquipPending& p = _eqPending;
    if (p.op >= 0 && p.expect >= 0 && msg->reason == p.expect && msg->slot == p.slot && msg->reason < MMOStats::EQUIP_FAILS)
    {
        stats.equipRejected[msg->reason] += 1;
        _eqPending = EquipPending{};
        EquipLedgerCheck(stats);
        return;
    }
    stats.equipUnexpected += 1;   // 성공 기대에 거절 · 다른 사유 · 다른 칸 · 요청 없음
    if (p.op >= 0)
        _eqPending = EquipPending{};
}

void DummyClient::HandleEquipStats(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_MY_STATS*>(packet);
    EquipPending& p = _eqPending;
    if (p.op >= 0 && p.expect == -1)
    {
        p.gotStats     = true;
        p.statsAttack  = msg->attack;
        p.statsDefense = msg->defense;
    }
    _eqAttack  = msg->attack;
    _eqDefense = msg->defense;
    PublishEquip(stats);
}

void DummyClient::HandleEquipActorStats(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_ACTOR_STATS*>(packet);
    if (msg->actorId != _playerId)
        return;   // 남의 체력 — 곁의 장착꾼이 목걸이를 끼워도 온다
    EquipPending& p = _eqPending;
    if (p.op >= 0 && p.expect == -1)
    {
        p.gotHp = true;
        p.hpMax = msg->maxHp;
    }
    _eqMaxHp = msg->maxHp;
    PublishEquip(stats);
}

void DummyClient::EquipLedgerCheck(StatsLocal& stats)
{
    stats.equipLedgerChecks += 1;
    if (EquipItemCounts(_eqCells) != _eqSeed)
        stats.equipLedgerMismatch += 1;
}

// 보내기 — 기대를 표로 계산해 담는다. 서버 확인 순서(EquipReject): BAD_SLOT → EMPTY → ITEM_CHANGED → (IN_TRADE) → NOT_EQUIPPABLE → WRONG_JOB → LEVEL_TOO_LOW → (DEAD · COOLDOWN) → TAB_FULL.
//   거래 · 죽음 · 대기는 장착꾼에게 없다(거래를 안 하고 · 안 싸우고 · 성공 사이를 EQUIP_GAP_MS 띄운다)
bool DummyClient::SendEquip(StatsLocal& stats, int op, uint16_t slot, int32_t itemId, int64_t nowMs)
{
    const auto cellAt = [this](uint16_t s) { const auto it = _eqCells.find(s); return it == _eqCells.end() ? DummyItemCell{} : it->second; };
    const auto rowOf = [this](int32_t id) { return id != 0 ? _equipTable->Find(id) : nullptr; };
    EquipPending p;
    p.op            = op;
    p.slot          = slot;
    p.sentMs        = nowMs;
    p.attackBefore  = _eqAttack;
    p.defenseBefore = _eqDefense;
    p.maxHpBefore   = _eqMaxHp;
    const DummyItemCell here = cellAt(slot);
    if (op == 0)
    {
        const EquipTableView::Row* row = rowOf(here.itemId);
        if (!IsEquipBagSlot(slot))                          p.expect = EQ_REJ_BAD_SLOT;
        else if (here.itemId == 0)                          p.expect = EQ_REJ_EMPTY;
        else if (here.itemId != itemId)                     p.expect = EQ_REJ_ITEM_CHANGED;
        else if (row == nullptr)                            p.expect = EQ_REJ_NOT_EQUIPPABLE;   // 표의 장비 줄이 아니다(금창약 칸 등)
        else if (row->job != 0 && row->job != _eqJob)       p.expect = EQ_REJ_WRONG_JOB;
        else if (_eqLevel < row->reqLevel)                  p.expect = EQ_REJ_LEVEL_TOO_LOW;
        else
        {
            // 성공 — 그 부위 착용 칸과 맞바꾼다(비었으면 가방 칸이 빈다)
            p.part     = row->part;
            p.toSlot   = static_cast<uint16_t>(EQUIP_SLOT_FIRST + row->part);
            p.toCell   = here;
            p.fromSlot = slot;
            p.fromCell = cellAt(p.toSlot);
            const EquipTableView::Row* old = rowOf(p.fromCell.itemId);
            p.dAttack  = row->attack - (old ? old->attack : 0);
            p.dDefense = row->defense - (old ? old->defense : 0);
            p.dMaxHp   = row->maxHp - (old ? old->maxHp : 0);
        }
    }
    else
    {
        const bool worn = slot >= EQUIP_SLOT_FIRST && slot < EQUIP_SLOT_FIRST + INVENTORY_WORN_SLOTS;
        if (!worn)                  p.expect = EQ_REJ_BAD_SLOT;
        else if (here.itemId == 0)  p.expect = EQ_REJ_EMPTY;
        else
        {
            // 성공 — 장비 탭의 가장 낮은 빈 칸으로(서버 FirstEmptyInTab)
            int to = -1;
            for (uint16_t s = 0; s < EQUIP_TAB_END && to < 0; ++s)
                if (_eqCells.count(s) == 0)
                    to = s;
            if (to < 0)
            {
                p.expect = EQ_REJ_TAB_FULL;
            }
            else
            {
                const EquipTableView::Row* row = rowOf(here.itemId);
                p.part     = slot - EQUIP_SLOT_FIRST;
                p.toSlot   = static_cast<uint16_t>(to);
                p.toCell   = here;
                p.fromSlot = slot;
                p.fromCell = DummyItemCell{};
                p.dAttack  = row ? -row->attack : 0;
                p.dDefense = row ? -row->defense : 0;
                p.dMaxHp   = row ? -row->maxHp : 0;
            }
        }
    }

    if (op == 0)
    {
        MSG_C2S_EQUIP msg{};   // ★ 생성자가 없는 구조체 — 머리(크기 · 번호)를 직접 채운다(강화꾼 끼우기와 같은 함정)
        msg.header = MsgHeader{ static_cast<uint16_t>(sizeof(MSG_C2S_EQUIP)), MSG_C2S_EQUIP::TYPE };
        msg.slot   = slot;
        msg.itemId = itemId;
        if (!Queue(stats, &msg, sizeof(msg)))
            return false;
    }
    else
    {
        MSG_C2S_UNEQUIP msg{};
        msg.header = MsgHeader{ static_cast<uint16_t>(sizeof(MSG_C2S_UNEQUIP)), MSG_C2S_UNEQUIP::TYPE };
        msg.slot   = slot;
        if (!Queue(stats, &msg, sizeof(msg)))
            return false;
    }
    stats.equipSent[op] += 1;
    _eqPending = p;
    return true;
}

// 성공 하나를 닫는다 — 칸 둘 · 능력치 차(바뀐 것만 와야 한다) · 아이템 묶음
void DummyClient::FinishEquip(StatsLocal& stats)
{
    const EquipPending& p = _eqPending;
    if (p.slotPackets != 2 || p.slotWrong || p.seen != 3)
        stats.equipUnexpected += 1;   // 두 칸이 기대대로 맞바뀌지 않았다
    else
        stats.equipOk[p.op][p.part] += 1;
    bool ok = (p.dAttack != 0 || p.dDefense != 0)
                  ? (p.gotStats && p.statsAttack == p.attackBefore + p.dAttack && p.statsDefense == p.defenseBefore + p.dDefense)
                  : !p.gotStats;   // 공격력 · 방어력이 그대로면 MY_STATS 가 안 온다(서버 DiffStats)
    ok = ok && ((p.dMaxHp != 0) ? (p.gotHp && p.hpMax == p.maxHpBefore + p.dMaxHp) : !p.gotHp);
    (ok ? stats.equipStatsOk : stats.equipStatsWrong) += 1;
    _eqLastOkMs = NowMs();
    _eqPending  = EquipPending{};
    EquipLedgerCheck(stats);
}

void DummyClient::EquipTick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs)
{
    if (_eqCut > 0)
    {
        stats.equipNoAnswer += _eqCut;
        _eqCut = 0;
    }
    if (_eqUntilMs == 0)
        _eqUntilMs = config.equipForSec > 0 ? nowMs + static_cast<int64_t>(config.equipForSec) * 1000 : INT64_MAX;

    EquipPending& p = _eqPending;
    if (p.op >= 0)
    {
        if (p.expect == -1 && p.slotPackets >= 2)
        {
            if (nowMs - p.doneMs >= EQUIP_STATS_MS)
                FinishEquip(stats);
            return;
        }
        if (nowMs - p.sentMs > EQUIP_ANSWER_MS)
        {
            stats.equipNoAnswer += 1;
            _eqPending = EquipPending{};
        }
        return;
    }

    // 준비 — 칸 · 직업 · 레벨 · 능력치를 다 받아야 기대를 계산할 수 있다
    if (_equipTable == nullptr || _equipTable->rows.empty() || !_eqCellsKnown || _eqJob < 0 || _eqLevel < 1 ||
        _eqAttack == INT32_MIN || _eqDefense == INT32_MIN || _eqMaxHp < 0)
        return;
    if (nowMs >= _eqUntilMs || config.equipProbability <= 0 || nowMs - _eqLastOkMs < EQUIP_GAP_MS)
        return;
    std::uniform_int_distribution<int> roll(1, 100);
    if (roll(_rng) > config.equipProbability)
        return;

    std::vector<uint16_t> bag, wornFilled, wornEmpty;
    for (uint16_t s = 0; s < EQUIP_TAB_END; ++s)
        if (_eqCells.count(s) != 0)
            bag.push_back(s);
    for (int w = 0; w < INVENTORY_WORN_SLOTS; ++w)
    {
        const uint16_t s = static_cast<uint16_t>(EQUIP_SLOT_FIRST + w);
        (_eqCells.count(s) != 0 ? wornFilled : wornEmpty).push_back(s);
    }
    const auto pickOf = [this](const std::vector<uint16_t>& v) {
        std::uniform_int_distribution<size_t> d(0, v.size() - 1);
        return v[d(_rng)];
    };
    const auto itemAt = [this](uint16_t s) { const auto it = _eqCells.find(s); return it == _eqCells.end() ? 0 : it->second.itemId; };

    const int r = roll(_rng);
    if (r <= EQUIP_PUT_PCT + EQUIP_TAKE_PCT)
    {
        // 끼우기 60 · 빼기 30 — 한쪽이 비면 다른 쪽(찬 착용 칸이 없으면 끼우기 · 장비 탭이 비면 빼기)
        const bool put = !bag.empty() && (r <= EQUIP_PUT_PCT || wornFilled.empty());
        if (put)
        {
            const uint16_t s = pickOf(bag);
            SendEquip(stats, 0, s, itemAt(s), nowMs);
        }
        else if (!wornFilled.empty())
        {
            SendEquip(stats, 1, pickOf(wornFilled), 0, nowMs);
        }
        return;
    }
    // 일부러 틀리기 10 — 넷을 고루: 빈 착용 칸 빼기(1 EMPTY) · 아이템 번호 +1 끼우기(7 ITEM_CHANGED) · 소비 칸 끼우기(2 NOT_EQUIPPABLE) · 가방 칸 0 을 빼기로(0 BAD_SLOT)
    std::uniform_int_distribution<int> kind(0, 3);
    switch (kind(_rng))
    {
    case 0:
        if (!wornEmpty.empty())
        {
            SendEquip(stats, 1, pickOf(wornEmpty), 0, nowMs);
            return;
        }
        break;   // 착용 칸이 다 찼다 — 아래 BAD_SLOT 으로
    case 1:
        if (!bag.empty())
        {
            const uint16_t s = pickOf(bag);
            SendEquip(stats, 0, s, itemAt(s) + 1, nowMs);
            return;
        }
        break;
    case 2:
        SendEquip(stats, 0, EQUIP_USE_SLOT, itemAt(EQUIP_USE_SLOT), nowMs);   // 빈 칸이면 기대가 EMPTY 가 된다(계산은 SendEquip)
        return;
    default:
        break;
    }
    SendEquip(stats, 1, 0, 0, nowMs);
}

void DummyClient::ClearEnhanceSession()
{
    _smithId       = 0;
    _enhCells.clear();
    _enhCellsKnown = false;
    _enhMoney      = -1;
    _enhAttack     = INT32_MIN;
    _enhLedger.clear();
    _enPending     = EnhancePending{};
}

void DummyClient::EnhanceSeeEntry(StatsLocal& stats, const CreatePlayerEntry& e)
{
    if (e.displayChar != DISPLAY_NPC || e.defId != SMITH_NPC_ID)
        return;
    _smithId = e.playerId;
    if (!_smithCounted)
    {
        _smithCounted = true;
        stats.enhanceSmithSeen += 1;
    }
}

void DummyClient::PublishEnhance(StatsLocal& stats)
{
    EnhanceCharView& v = stats.enhanceChars[_devCharacterId];
    v.money = _enhMoney;
    v.spent = _enhSpent;
    v.cells = _enhCells;
}

// 가방 전체(입장 때 한 장) — 가방 칸 · 착용 칸 · 단계를 담고 단계 장부를 새로 센다(다시 붙으면 DB 에서 온 값이 새 기준이다)
void DummyClient::HandleEnhanceInventory(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_INVENTORY*>(packet);
    uint16_t count = msg->count;
    const uint16_t avail = static_cast<uint16_t>((msg->header.size - offsetof(MSG_S2C_INVENTORY, entries)) / sizeof(InventoryEntry));
    if (count > avail)
        count = avail;
    _enhCells.clear();
    for (uint16_t i = 0; i < count; ++i)
    {
        const InventoryEntry& e = msg->entries[i];
        if (e.itemId != 0 && e.count > 0 && (e.slot < STORAGE_SLOT_FIRST || e.slot >= EQUIP_SLOT_FIRST))
            _enhCells[e.slot] = { e.itemId, e.count, e.enhance };
    }
    _enhLedger = EnhancePairs(_enhCells);
    _enhCellsKnown = true;
    PublishEnhance(stats);
}

// 칸 하나의 최종값 — 강화 성공 · 정리 · 끼우기의 답. 기다리는 것이 없는데 오면 예상 밖(강화꾼의 칸은 그 셋으로만 바뀐다)
void DummyClient::HandleEnhanceSlot(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_INVENTORY_SLOT*>(packet);
    if (msg->slot >= STORAGE_SLOT_FIRST && msg->slot < EQUIP_SLOT_FIRST)
    {
        stats.enhanceUnexpected += 1;   // 창고 칸 — 강화꾼은 창고를 안 쓴다
        return;
    }
    if (msg->itemId == 0 || msg->count <= 0)
        _enhCells.erase(msg->slot);
    else
        _enhCells[msg->slot] = { msg->itemId, msg->count, msg->enhance };
    PublishEnhance(stats);

    EnhancePending& p = _enPending;
    switch (p.op)
    {
    case EnhOp::ENHANCE:
        if (p.gotResult || p.expect != -1)
        {
            stats.enhanceUnexpected += 1;   // 결과 뒤에 왔거나 · 거절을 기대한 요청에 칸이 바뀌었다
            return;
        }
        p.slotPackets += 1;
        p.slotNo   = msg->slot;
        p.slotCell = { msg->itemId, msg->count, msg->enhance };
        return;
    case EnhOp::SORT:
        p.slotPackets += 1;
        return;
    case EnhOp::EQUIP:
        p.slotPackets += 1;
        if (p.slotPackets == 2)
            p.equipDoneMs = NowMs();
        return;
    case EnhOp::NONE:
        stats.enhanceUnexpected += 1;
        return;
    }
}

// 돈 — 입장 때 첫 장은 기준값. 그 뒤로는 돈을 내는 강화(성공 · 실패)의 답에서만 와야 한다
void DummyClient::HandleEnhanceMoney(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_MONEY*>(packet);
    const bool first = _enhMoney < 0;
    _enhMoney = msg->money;
    PublishEnhance(stats);
    if (first)
        return;
    EnhancePending& p = _enPending;
    if (p.op != EnhOp::ENHANCE || p.gotResult || p.expect != -1 || p.gotMoney)
    {
        stats.enhanceUnexpected += 1;
        return;
    }
    p.gotMoney   = true;
    p.moneyAfter = msg->money;
}

// 공격력 — 기준값을 늘 고친다. 끼운 무기 성공을 기다리는 중이면 늘어난 몫이 표의 차와 같은지 본다
void DummyClient::HandleEnhanceStats(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_MY_STATS*>(packet);
    _enhAttack = msg->attack;
    EnhancePending& p = _enPending;
    if (p.op == EnhOp::ENHANCE && p.waitStats)
    {
        if (p.attackBefore != INT32_MIN && msg->attack - p.attackBefore == p.attackDelta)
            stats.enhanceStatsOk += 1;
        else
            stats.enhanceStatsWrong += 1;
        FinishEnhance(stats);
    }
}

// 결과 — 요청 하나에 반드시 한 장. 앞서 온 칸 · 돈 패킷과 함께 기대와 맞는지 본다
void DummyClient::HandleEnhanceResult(StatsLocal& stats, const char* packet)
{
    auto* msg = reinterpret_cast<const MSG_S2C_ITEM_ENHANCE_RESULT*>(packet);
    const int r = msg->result;
    if (r >= 2 && r < MMOStats::ENHANCE_RESULTS)
        stats.enhanceRejected[r] += 1;
    EnhancePending& p = _enPending;
    if (p.op != EnhOp::ENHANCE || p.gotResult || r >= MMOStats::ENHANCE_RESULTS)
    {
        stats.enhanceUnexpected += 1;   // 기다리지 않는 결과 · 와이어에 없는 값
        return;
    }
    p.gotResult = true;
    bool ok = msg->slot == p.slot;
    if (r == 0 || r == 1)
    {
        // 돈을 냈다 — 성공 · 실패 모두. 쓴 돈은 받은 돈 패킷의 차(없으면 표 비용)로 센다 — 존 지표와 견준다(E3)
        const int target = p.level + 1;
        if (target >= 1 && target < MMOStats::ENHANCE_LEVELS)
            stats.enhanceResult[target][r] += 1;
        const int64_t spent = (p.gotMoney && p.moneyBefore >= 0) ? p.moneyBefore - p.moneyAfter : p.cost;
        stats.enhanceMoneySpent += spent;
        _enhSpent += spent;
        ok = ok && p.expect == -1 && p.gotMoney && p.moneyBefore >= 0 && p.moneyAfter == p.moneyBefore - p.cost;
        if (r == 0)
        {
            ok = ok && msg->level == target && p.slotPackets == 1 && p.slotNo == p.slot && p.slotCell.itemId == p.itemId && p.slotCell.enhance == target;
            auto it = _enhLedger.find({ p.itemId, p.level });   // 장부 — 한 개를 L → L+1
            if (it != _enhLedger.end() && --it->second == 0)
                _enhLedger.erase(it);
            _enhLedger[{ p.itemId, target }] += 1;
            if (p.slot == ENHANCE_WORN_SLOT)
            {
                stats.enhanceWornSuccess += 1;
                p.waitStats = true;
                p.resultMs  = NowMs();
            }
        }
        else
        {
            ok = ok && msg->level == p.level && p.slotPackets == 0;
        }
    }
    else
    {
        ok = ok && p.expect == r && msg->level == p.expectLevel && p.slotPackets == 0 && !p.gotMoney;
    }
    if (!ok)
        stats.enhanceUnexpected += 1;
    PublishEnhance(stats);
    if (!p.waitStats)
        FinishEnhance(stats);
}

void DummyClient::HandleEnhanceEquipFail(StatsLocal& stats)
{
    stats.enhanceUnexpected += 1;   // 끼우기는 대기 · 장비 칸만 골라 보낸다 — 거절이 오면 안 된다
    if (_enPending.op == EnhOp::EQUIP)
        _enPending = EnhancePending{};
}

void DummyClient::EnhanceLedgerCheck(StatsLocal& stats)
{
    stats.enhanceLedgerChecks += 1;
    if (EnhancePairs(_enhCells) != _enhLedger)
        stats.enhanceLedgerMismatch += 1;
}

void DummyClient::FinishEnhance(StatsLocal& stats)
{
    EnhanceLedgerCheck(stats);
    _enPending = EnhancePending{};
}

// 정리 뒤 모습 — 소비 · 기타 탭은 정리꾼과 같은 계산(단계 0), 장비 탭은 한 칸씩 아이템 번호 오름 · 개수 내림 · 단계 내림으로 앞 칸부터(서버 CInventory::SortTab ⑶).
//   착용 칸은 정리가 안 건드린다
DummyItemView DummyClient::EnhanceSortedBag(const DummyItemView& cells)
{
    DummyItemView out = SortedBag(cells, -1);
    std::vector<DummyItemCell> equip;
    for (const auto& c : cells)
        if (c.first < ENHANCE_EQUIP_TAB_END)
            equip.push_back(c.second);
    std::stable_sort(equip.begin(), equip.end(), [](const DummyItemCell& a, const DummyItemCell& b) {
        if (a.itemId != b.itemId)
            return a.itemId < b.itemId;
        if (a.count != b.count)
            return a.count > b.count;
        return a.enhance > b.enhance;
    });
    for (uint16_t s = 0; s < ENHANCE_EQUIP_TAB_END; ++s)
        out.erase(s);
    for (size_t i = 0; i < equip.size(); ++i)
        out[static_cast<uint16_t>(i)] = equip[i];
    for (const auto& c : cells)
        if (c.first >= EQUIP_SLOT_FIRST)
            out[c.first] = c.second;
    return out;
}

void DummyClient::SendEnhance(StatsLocal& stats, int32_t npc, uint16_t slot, int32_t itemId, int level, int expect, int expectLevel, int64_t nowMs)
{
    MSG_C2S_ITEM_ENHANCE msg;
    msg.npcActorId = npc;
    msg.slot       = slot;
    msg.itemId     = itemId;
    msg.level      = static_cast<uint8_t>(level);
    if (!Queue(stats, &msg, sizeof(msg)))
        return;
    stats.enhanceSent += 1;
    EnhancePending& p = _enPending;
    p = EnhancePending{};
    p.op           = EnhOp::ENHANCE;
    p.expect       = expect;
    p.expectLevel  = expectLevel;
    p.slot         = slot;
    p.itemId       = itemId;
    p.level        = level;
    const EnhanceTableView::Row* row = _enhanceTable->At(level + 1);
    p.cost         = row != nullptr ? row->cost : 0;
    p.attackDelta  = _enhanceTable->AttackAt(level + 1) - _enhanceTable->AttackAt(level);
    p.moneyBefore  = _enhMoney;
    p.attackBefore = _enhAttack;
    p.sentMs       = nowMs;
}

// 강화꾼의 틱 — 답을 기다리는 중이면 아무것도 안 보낸다(한 번에 하나). 고르기: 일부러 틀림 10 · 정리 8 · 끼우기 5 · 나머지 강화
void DummyClient::EnhanceTick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs)
{
    if (_enhanceUntilMs == 0)
        _enhanceUntilMs = config.enhanceForSec > 0 ? nowMs + static_cast<int64_t>(config.enhanceForSec) * 1000 : INT64_MAX;

    EnhancePending& p = _enPending;
    switch (p.op)
    {
    case EnhOp::ENHANCE:
        if (p.waitStats)
        {
            if (nowMs - p.resultMs > ENHANCE_STATS_MS)
            {
                stats.enhanceStatsWrong += 1;   // 끼운 무기가 강화됐는데 공격력 알림이 안 왔다
                FinishEnhance(stats);
            }
            return;
        }
        if (nowMs - p.sentMs > ENHANCE_ANSWER_MS)
        {
            stats.enhanceNoAnswer += 1;
            _enPending = EnhancePending{};
        }
        return;
    case EnhOp::SORT:
    {
        if (nowMs - p.sentMs < ENHANCE_SORT_MS)
            return;
        stats.enhanceSortSlots += p.slotPackets;
        const DummyItemView want = EnhanceSortedBag(p.before);
        if (want != _enhCells || p.slotPackets != CellDiff(p.before, want))
            stats.enhanceUnexpected += 1;   // 배치가 다르거나 · 바뀐 칸마다 한 장이 아니다
        FinishEnhance(stats);
        return;
    }
    case EnhOp::EQUIP:
        if (p.slotPackets >= 2)
        {
            if (nowMs - p.equipDoneMs < ENHANCE_EQUIP_STATS_MS)
                return;
            stats.enhanceEquip += 1;
            if (p.slotPackets != 2 || _enhCells != p.want)
                stats.enhanceUnexpected += 1;   // 두 칸이 맞바뀌지 않았다(단계가 따라가야 한다)
            FinishEnhance(stats);
            return;
        }
        if (nowMs - p.sentMs > ENHANCE_ANSWER_MS)
        {
            stats.enhanceNoAnswer += 1;
            _enPending = EnhancePending{};
        }
        return;
    case EnhOp::NONE:
        break;
    }

    if (_enhanceTable == nullptr || _enhanceTable->MaxLevel() == 0 || _smithId == 0 || !_enhCellsKnown || _enhMoney < 0 ||
        nowMs >= _enhanceUntilMs || config.enhanceProbability <= 0)
        return;
    std::uniform_int_distribution<int> roll(1, 100);
    if (roll(_rng) > config.enhanceProbability)
        return;

    // 장비 칸(가방 장비 탭 · 착용 칸) — 찬 칸 · 빈 칸
    std::vector<uint16_t> bagFilled, bagEmpty, equipCells;
    for (uint16_t s = 0; s < ENHANCE_EQUIP_TAB_END; ++s)
        (_enhCells.count(s) != 0 ? bagFilled : bagEmpty).push_back(s);
    equipCells = bagFilled;
    if (_enhCells.count(ENHANCE_WORN_SLOT) != 0)
        equipCells.push_back(ENHANCE_WORN_SLOT);
    if (equipCells.empty())
        return;
    const auto pickOf = [this](const std::vector<uint16_t>& v) {
        std::uniform_int_distribution<size_t> d(0, v.size() - 1);
        return v[d(_rng)];
    };

    const int r = roll(_rng);
    if (r <= ENHANCE_WRONG_PCT)
    {
        std::uniform_int_distribution<int> kind(0, 4);
        const uint16_t s = pickOf(equipCells);
        const DummyItemCell c = _enhCells[s];
        switch (kind(_rng))
        {
        case 0:   // NPC 번호 0 — 아무도 아니다(NPC 판정이 칸 판정보다 먼저 · 결과 단계는 그 칸 값)
            SendEnhance(stats, 0, s, c.itemId, c.enhance, ENHANCE_REJ_NO_NPC, c.enhance, nowMs);
            return;
        case 1:   // 찬 칸에 다른 아이템 번호 — 화면이 옛것
            SendEnhance(stats, _smithId, s, c.itemId + 1, c.enhance, ENHANCE_REJ_ITEM_CHANGED, c.enhance, nowMs);
            return;
        case 2:   // 단계 +1 — 두 번 누름 · 화면이 옛것
            SendEnhance(stats, _smithId, s, c.itemId, c.enhance + 1, ENHANCE_REJ_LEVEL_CHANGED, c.enhance, nowMs);
            return;
        case 3:   // 금창약 칸 — 장비가 아니다(소비 탭에 찬 칸이 없으면 빈 장비 칸으로)
        {
            for (uint16_t u = ENHANCE_USE_FIRST; u < ENHANCE_USE_END; ++u)
            {
                const auto it = _enhCells.find(u);
                if (it == _enhCells.end())
                    continue;
                SendEnhance(stats, _smithId, u, it->second.itemId, it->second.enhance, ENHANCE_REJ_NOT_EQUIP, it->second.enhance, nowMs);
                return;
            }
            if (!bagEmpty.empty())
                SendEnhance(stats, _smithId, pickOf(bagEmpty), 0, 0, ENHANCE_REJ_BAD_SLOT, 0, nowMs);
            return;
        }
        default:  // 빈 장비 칸 — 강화할 것이 없다
            if (!bagEmpty.empty())
                SendEnhance(stats, _smithId, pickOf(bagEmpty), 0, 0, ENHANCE_REJ_BAD_SLOT, 0, nowMs);
            return;
        }
    }
    if (r <= ENHANCE_WRONG_PCT + ENHANCE_SORT_PCT)
    {
        MSG_C2S_INVENTORY_SORT msg;
        if (!Queue(stats, &msg, sizeof(msg)))
            return;
        stats.enhanceSortSent += 1;
        p = EnhancePending{};
        p.op     = EnhOp::SORT;
        p.before = _enhCells;
        p.sentMs = nowMs;
        return;
    }
    if (r <= ENHANCE_WRONG_PCT + ENHANCE_SORT_PCT + ENHANCE_EQUIP_PCT && !bagFilled.empty() && nowMs - _enhLastEquipMs >= ENHANCE_EQUIP_GAP_MS)
    {
        const uint16_t s = pickOf(bagFilled);
        const DummyItemCell c = _enhCells[s];
        MSG_C2S_EQUIP msg{};   // ★ 생성자가 없는 구조체 — 머리(크기 · 번호)를 직접 채운다(안 채우면 크기 0 으로 나가 서버가 끊는다 · 12-16 더미 QA 첫 판)
        msg.header = MsgHeader{ static_cast<uint16_t>(sizeof(MSG_C2S_EQUIP)), MSG_C2S_EQUIP::TYPE };
        msg.slot   = s;
        msg.itemId = c.itemId;
        if (!Queue(stats, &msg, sizeof(msg)))
            return;
        p = EnhancePending{};
        p.op     = EnhOp::EQUIP;
        p.before = _enhCells;
        p.want   = _enhCells;   // 가방 칸 ↔ 착용 칸 — 단계가 따라간다(CInventory::SwapSlots)
        const auto worn = _enhCells.find(ENHANCE_WORN_SLOT);
        if (worn != _enhCells.end())
            p.want[s] = worn->second;
        else
            p.want.erase(s);
        p.want[ENHANCE_WORN_SLOT] = c;
        p.sentMs = nowMs;
        _enhLastEquipMs = nowMs;
        return;
    }

    // 강화 — 최고 단계가 아닌 장비 칸을 먼저. 다 최고면 최고 칸을 보내 MAX_LEVEL 을 기대한다
    std::vector<uint16_t> open;
    for (const uint16_t s : equipCells)
        if (static_cast<int>(_enhCells[s].enhance) < _enhanceTable->MaxLevel())
            open.push_back(s);
    const bool atMax = open.empty();
    const uint16_t s = pickOf(atMax ? equipCells : open);
    const DummyItemCell c = _enhCells[s];
    SendEnhance(stats, _smithId, s, c.itemId, c.enhance, atMax ? ENHANCE_REJ_MAX_LEVEL : -1, c.enhance, nowMs);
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
        stats.mapHuntAttackSent += 1;
}

void DummyClient::SendMapHuntPickup(StatsLocal& stats)
{
    // 버리기꾼의 SendPickup 은 장부(_gdPending)를 세워 답을 맞춰 보는 QA 용이라 따로 둔다 — 사냥꾼은 보내고 거절 사유만 센다
    MSG_C2S_PICKUP msg;
    msg.header.size = sizeof(msg);
    msg.header.type = MSG_C2S_PICKUP::TYPE;
    if (Queue(stats, &msg, sizeof(msg)))
        stats.mapHuntPickupSent += 1;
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

    // 귓속말 — 이동·채팅 굴림과 따로 굴린다(켜도 그 몫이 안 바뀌게). 0 이면 굴리지도 않아 난수 순서가 예전 그대로.
    //   친구꾼은 안 보낸다 — 스스로 끊고 다시 들어와 그 사이 보냄 확인이 길 위에서 사라진다(귓속말 대조 W2 · W4 가 그 몫으로 흔들린다 · 12-16)
    //   결투꾼도 안 보낸다 — 도전자가 일부러 끊는다(같은 까닭 · 12-16)
    if (config.whisperProbability > 0 && !_friendWorker && !_duelWorker)
    {
        if (_whisperUntilMs == 0)
            _whisperUntilMs = config.whisperForSec > 0 ? nowMs + static_cast<int64_t>(config.whisperForSec) * 1000 : INT64_MAX;
        std::uniform_int_distribution<int> whisperRoll(1, 100);
        if (nowMs < _whisperUntilMs && whisperRoll(_rng) <= config.whisperProbability)
            SendWhisper(stats, config);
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
    // 사냥꾼 — 상자 안에서만 움직여야 해서 무작위 걷기 · 채팅 · 맵 옮기기 굴림을 안 한다
    if (_huntWorker)
    {
        HuntTick(stats, config, nowMs);
        return;
    }
    // 포털꾼 — 두 포털 사이의 곧은 길만 걸어야 해서 같다
    if (_portalRoute != nullptr)
    {
        PortalTick(stats, config, nowMs);
        return;
    }
    // 배후꾼 — 시험이 심은 출현 구역 안에서 몬스터 뒤로만 옮겨야 해서 같다(걸으면 막힌 칸 옆에 서게 된다)
    if (_blinkWorker)
    {
        BlinkTick(stats, config, nowMs);
        return;
    }
    // 강화꾼 — 대장장이 손 닿는 곳에 머물러야 해서 같다
    if (_enhanceTable != nullptr)
    {
        EnhanceTick(stats, config, nowMs);
        return;
    }
    // 장착꾼 — 걷거나 맵을 옮길 일이 없다(끼우기는 어디서나 된다). 시험이 심은 자리(다른 일꾼과 떨어진 곳)에 머문다
    if (_equipTable != nullptr)
    {
        EquipTick(stats, config, nowMs);
        return;
    }
    // 친구꾼 — 걷거나 맵을 옮길 일이 없다(친구는 어디서나 된다). 무작위 굴림을 안 해 요청 차례가 흐트러지지 않게 같다
    if (_friendWorker)
    {
        FriendTick(stats, config, nowMs);
        return;
    }
    // 결투꾼 — 시험이 심은 자리(짝과 원거리 사거리 안)에 서 있어야 해서 같다
    if (_duelWorker)
    {
        DuelTick(stats, config, nowMs);
        return;
    }
    // 사냥꾼 — 사냥 맵으로 가서 몬스터를 친다. 아는 몬스터가 없을 때만 아래 무작위 굴림으로 돌아다닌다. 끄면(HuntMapId 0) 여기를 안 타 예전 그대로
    if (config.huntMapId > 0 && MapHuntTick(stats, config, nowMs))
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

// ─────────────────────────────────────────────────────────────────
// 친구 목록 — 친구꾼(더미 QA · 12-16 친구 목록 설계 13절). 한 번에 요청 하나 · 답을 받은 뒤 다음.
//   고리 — 친구꾼 차례 k 의 후보는 이웃 k−1 · k+1(서로 추가할 수 있다)과 남 k+2(그의 후보는 k+1 · k+3 · k+4 라 k 를 절대 추가하지 않는다 · 친구꾼 5명 이상).
//   장부(_frLedger)는 ADDED · REMOVED 를 받을 때만 고친다 — 다시 붙어도 이어지고, 다시 들어와 받은 첫 목록과 견준다(DB 가 정본).
//   서버가 지킬 것: 접속 1 은 서로 추가한 사람에게만(남 · 장부 밖은 0) · 답은 요청마다 한 장 · 기대한 사유
// ─────────────────────────────────────────────────────────────────
namespace
{
    constexpr int64_t FRIEND_ANSWER_MS    = 5000;   // 답을 이만큼 못 받으면 「답 없음」(마을 한 곳 DB 왕복은 수 ms — 다른 일꾼과 같은 값)
    constexpr int64_t FRIEND_LIST_WAIT_MS = 3000;   // 입장 뒤 KNOWN 목록을 이만큼 못 받으면 「답 없음」(월드 왕복 · 줄 없으면 입장 목록이 곧 KNOWN)
    constexpr int     FRIEND_ADD_PCT      = 40;     // 굴림이 걸렸을 때 고르는 몫 — 추가 40 · 삭제 30 · 일부러 틀림 20 · 다시 접속 10(설계 13-3)
    constexpr int     FRIEND_REMOVE_PCT   = 30;
    constexpr int     FRIEND_WRONG_PCT    = 20;
    static_assert(sizeof(FriendEntry) == 21, "친구 줄 21B — 아래 바이트 자리가 이 꼴을 따른다");
}

void DummyClient::FriendNameOf(int index, char16_t (&out)[CHAR_NAME_MAX_LEN], const char* prefix)
{
    char text[16];
    std::snprintf(text, sizeof(text), "%s%04d", prefix, index);
    for (int i = 0; i < CHAR_NAME_MAX_LEN; ++i)
        out[i] = static_cast<char16_t>(static_cast<unsigned char>(text[i]));   // 6글자 꽉 참 — 끝 0 이 없다(와이어 이름 칸과 같은 꼴)
}

const DummyClient* DummyClient::FriendPeerById(int64_t id) const
{
    for (const DummyClient* p : _frPeer)
        if (p != nullptr && p->_devCharacterId == id)
            return p;
    return nullptr;
}

void DummyClient::PublishFriend(StatsLocal& stats)
{
    stats.friendRows[_devCharacterId] = _frLedger;
}

void DummyClient::ClearFriendSession()
{
    _frKnown       = false;
    _frGotList     = false;
    _frWaitSinceMs = 0;
    _frView.clear();
    _frPending     = FriendPending{};
}

bool DummyClient::SendFriend(StatsLocal& stats, int op, const DummyClient* target, const char16_t (&name)[CHAR_NAME_MAX_LEN], int expect, int64_t nowMs)
{
    bool queued = false;
    if (op == 0)
    {
        MSG_C2S_FRIEND_ADD msg;
        std::memcpy(msg.name, name, sizeof(msg.name));
        queued = Queue(stats, &msg, sizeof(msg));
    }
    else
    {
        MSG_C2S_FRIEND_REMOVE msg;
        std::memcpy(msg.name, name, sizeof(msg.name));
        queued = Queue(stats, &msg, sizeof(msg));
    }
    if (!queued)
        return false;
    stats.friendSent[op] += 1;
    _frPending        = FriendPending{};
    _frPending.op     = op;
    _frPending.expect = expect;
    _frPending.target = target != nullptr ? target->_devCharacterId : 0;
    std::memcpy(_frPending.name, name, sizeof(_frPending.name));
    _frPending.sentMs = nowMs;
    return true;
}

void DummyClient::FriendTick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs)
{
    if (_frUntilMs == 0)
    {
        _frUntilMs = config.friendForSec > 0 ? nowMs + static_cast<int64_t>(config.friendForSec) * 1000 : INT64_MAX;
        PublishFriend(stats);   // 빈 장부도 한 번 낸다
    }
    if (_frPending.op >= 0)
    {
        if (nowMs - _frPending.sentMs >= FRIEND_ANSWER_MS)
        {
            stats.friendNoAnswer += 1;
            _frPending = FriendPending{};
        }
        return;
    }
    // 입장 목록의 접속 여부를 받기 전엔 요청도 다시 접속도 안 한다 — 판정(누가 보이나)이 월드 답 뒤에야 맞다
    if (!_frKnown)
    {
        if (_frWaitSinceMs == 0)
            _frWaitSinceMs = nowMs;
        else if (nowMs - _frWaitSinceMs >= FRIEND_LIST_WAIT_MS)
        {
            stats.friendNoAnswer += 1;
            _frWaitSinceMs = nowMs;
        }
        return;
    }
    if (nowMs >= _frUntilMs || _frPeer[0] == nullptr)
        return;
    // 더미가 다 들어오고 잠시 뒤까지는 요청도 다시 접속도 안 한다 — 시험이 「게임 안 · 월드 명부 = 더미 수」 전제를 읽는 동안 비는 자리가 없게
    if (_frGoAtMs == nullptr || *_frGoAtMs == 0 || nowMs < *_frGoAtMs)
        return;
    std::uniform_int_distribution<int> roll(1, 100);
    if (roll(_rng) > config.friendProbability)
        return;

    // 후보 셋 중 장부에 없는 것 · 장부에 있는 것
    std::vector<const DummyClient*> notMine, mine;
    for (const DummyClient* p : _frPeer)
        if (p != nullptr)
            (_frLedger.count(p->_devCharacterId) ? mine : notMine).push_back(p);
    const auto pick = [&](const std::vector<const DummyClient*>& from) {
        std::uniform_int_distribution<size_t> at(0, from.size() - 1);
        return from[at(_rng)];
    };
    char16_t name[CHAR_NAME_MAX_LEN] = {};
    const int act = roll(_rng);
    if (act <= FRIEND_ADD_PCT)
    {
        // 추가 — 장부에 없는 후보 하나(성공 기대). 셋 다 있으면 하나를 다시 추가(ALREADY 기대)
        if (!notMine.empty())
        {
            const DummyClient* p = pick(notMine);
            FriendNameOf(p->_index, name);
            SendFriend(stats, 0, p, name, -1, nowMs);
        }
        else if (!mine.empty())
        {
            const DummyClient* p = pick(mine);
            FriendNameOf(p->_index, name);
            SendFriend(stats, 0, p, name, static_cast<int>(FriendFail::ALREADY), nowMs);
        }
        return;
    }
    if (act <= FRIEND_ADD_PCT + FRIEND_REMOVE_PCT)
    {
        // 삭제 — 장부의 한 사람(성공 기대). 비었으면 넘어간다
        if (!mine.empty())
        {
            const DummyClient* p = pick(mine);
            FriendNameOf(p->_index, name);
            SendFriend(stats, 1, p, name, -1, nowMs);
        }
        return;
    }
    if (act <= FRIEND_ADD_PCT + FRIEND_REMOVE_PCT + FRIEND_WRONG_PCT)
    {
        // 일부러 틀림 넷을 차례로 — 지금 못 하는 것(장부가 비어 ALREADY 를 못 냄 등)은 다음 것으로
        for (int tries = 0; tries < static_cast<int>(FriendWrong::COUNT); ++tries)
        {
            const FriendWrong kind = static_cast<FriendWrong>(_frWrongTurn++ % static_cast<int>(FriendWrong::COUNT));
            switch (kind)
            {
            case FriendWrong::SELF:
                FriendNameOf(_index, name);
                SendFriend(stats, 0, nullptr, name, static_cast<int>(FriendFail::SELF), nowMs);
                return;
            case FriendWrong::NOT_FOUND:
                FriendNameOf(_index, name, "QF");   // 시험이 심은 적 없는 이름(이름 행은 QA0000~ 뿐)
                SendFriend(stats, 0, nullptr, name, static_cast<int>(FriendFail::NOT_FOUND), nowMs);
                return;
            case FriendWrong::ALREADY:
                if (mine.empty())
                    break;
                {
                    const DummyClient* p = pick(mine);
                    FriendNameOf(p->_index, name);
                    SendFriend(stats, 0, p, name, static_cast<int>(FriendFail::ALREADY), nowMs);
                }
                return;
            case FriendWrong::NOT_FRIEND:
                if (notMine.empty())
                    break;
                {
                    const DummyClient* p = pick(notMine);
                    FriendNameOf(p->_index, name);
                    SendFriend(stats, 1, p, name, static_cast<int>(FriendFail::NOT_FRIEND), nowMs);
                }
                return;
            case FriendWrong::COUNT:
                break;
            }
        }
        return;
    }
    // 다시 접속 — 스스로 끊고(서버가 끊은 수에 안 든다) 매니저가 다시 붙인다. 다시 들어와 받은 첫 목록을 장부와 견준다
    stats.friendRelogin += 1;
    _frReloginCheck = true;
    Disconnect(stats, config.reconnectIntervalMs);
}

void DummyClient::HandleFriendList(StatsLocal& stats, const char* packet)
{
    const auto* hdr = reinterpret_cast<const MsgHeader*>(packet);
    const uint8_t status = static_cast<uint8_t>(packet[offsetof(MSG_S2C_FRIEND_LIST, status)]);
    const int count = static_cast<uint8_t>(packet[offsetof(MSG_S2C_FRIEND_LIST, count)]);
    const size_t head = offsetof(MSG_S2C_FRIEND_LIST, entries);
    if (count > FRIEND_LIST_MAX || hdr->size != head + static_cast<size_t>(count) * sizeof(FriendEntry))
    {
        stats.friendUnexpected += 1;   // 줄 수와 길이가 안 맞음
        return;
    }
    const int64_t stranger = _frPeer[2] != nullptr ? _frPeer[2]->_devCharacterId : 0;
    std::map<int64_t, bool> rows;
    bool namesOk = true;
    for (int i = 0; i < count; ++i)
    {
        FriendEntry e;
        std::memcpy(&e, packet + head + static_cast<size_t>(i) * sizeof(FriendEntry), sizeof(e));
        const bool online = e.online != 0;
        rows[e.characterId] = online;
        if (online)
        {
            stats.friendOnlineSeen += 1;
            if (!_frLedger.count(e.characterId))
                stats.friendMisdelivered += 1;
            if (e.characterId == stranger)
                stats.friendLeak += 1;
        }
        const DummyClient* peer = FriendPeerById(e.characterId);
        char16_t want[CHAR_NAME_MAX_LEN] = {};
        if (peer != nullptr)
            FriendNameOf(peer->_index, want);
        namesOk = namesOk && peer != nullptr && std::memcmp(want, e.name, sizeof(want)) == 0;
    }
    // 다시 들어와 받은 첫 목록 = 장부(번호 + 이름) — 목록이 DB 에 남아 다시 들어와도 그대로인가
    if (_frReloginCheck && !_frGotList)
    {
        bool same = namesOk && rows.size() == _frLedger.size();
        for (const int64_t id : _frLedger)
            same = same && rows.count(id) != 0;
        stats.friendReloginChecked += 1;
        if (!same)
            stats.friendReloginMismatch += 1;
        _frReloginCheck = false;
    }
    _frGotList = true;
    _frView = std::move(rows);
    // 줄이 0 이면 월드에 물을 것이 없다 — 월드 연결 전에 들어와 UNKNOWN 으로 받았어도 다시 붙을 때 RESYNC 대상이 아니라(줄 있는 사람만) KNOWN 이 다시 안 온다
    if (status == static_cast<uint8_t>(FriendListStatus::KNOWN) || count == 0)
        _frKnown = true;
}

void DummyClient::HandleFriendUpdate(StatsLocal& stats, const char* packet)
{
    const uint8_t change = static_cast<uint8_t>(packet[offsetof(MSG_S2C_FRIEND_UPDATE, change)]);
    FriendEntry e;
    std::memcpy(&e, packet + offsetof(MSG_S2C_FRIEND_UPDATE, entry), sizeof(e));
    if (change < MMOStats::FRIEND_CHANGES)
        stats.friendUpdateRecv[change] += 1;
    const bool online = e.online != 0;
    if (online)
        stats.friendOnlineSeen += 1;
    const int64_t stranger = _frPeer[2] != nullptr ? _frPeer[2]->_devCharacterId : 0;

    if (change == static_cast<uint8_t>(FriendChange::ADDED) || change == static_cast<uint8_t>(FriendChange::REMOVED))
    {
        const int op = change == static_cast<uint8_t>(FriendChange::ADDED) ? 0 : 1;
        if (_frPending.op != op || _frPending.target != e.characterId || std::memcmp(_frPending.name, e.name, sizeof(e.name)) != 0)
        {
            stats.friendOdd += 1;   // 내 요청이 없는데 왔다 · 다른 사람 · 다른 이름
            return;
        }
        if (_frPending.expect != -1)
            stats.friendUnexpected += 1;   // 거절을 기대했는데 성공
        stats.friendResult[op][0] += 1;
        if (op == 0)
        {
            _frLedger.insert(e.characterId);
            _frView[e.characterId] = online;
        }
        else
        {
            _frLedger.erase(e.characterId);
            _frView.erase(e.characterId);
        }
        if (online && e.characterId == stranger)
            stats.friendLeak += 1;
        _frPending = FriendPending{};
        PublishFriend(stats);
        return;
    }

    // 들어옴 · 나감 · 알림 없는 갱신 — 남에 관한 것은 하나도 오면 안 된다 · 접속 1 은 장부에 있는 사람만
    if (stranger != 0 && e.characterId == stranger)
        stats.friendLeak += 1;
    if (online && !_frLedger.count(e.characterId))
        stats.friendMisdelivered += 1;
    const auto it = _frView.find(e.characterId);
    if (it != _frView.end())
        it->second = online;
}

void DummyClient::HandleFriendFail(StatsLocal& stats, const char* packet)
{
    const auto* fail = reinterpret_cast<const MSG_S2C_FRIEND_FAIL*>(packet);
    if (_frPending.op < 0 || std::memcmp(_frPending.name, fail->name, sizeof(fail->name)) != 0)
    {
        stats.friendOdd += 1;
        return;
    }
    const int op = _frPending.op;
    if (fail->reason < MMOStats::FRIEND_RESULTS)
        stats.friendResult[op][fail->reason] += 1;
    if (_frPending.expect != static_cast<int>(fail->reason))
        stats.friendUnexpected += 1;
    _frPending = FriendPending{};
}

// ─────────────────────────────────────────────────────────────────
// 결투 — 결투꾼만(더미 QA · 12-16 · 결투 설계 12-1)
//   도전자: 짝이 게임 안에 있으면 틱마다 DuelProbability% 로 굴려 신청한다. 그중 DUEL_WRONG_PCT 는 일부러 틀린 신청(나 · 0번 — SELF · NO_TARGET 을 번갈아).
//           열리면 DUEL_LEAVE_PCT 로 「이번엔 끊기」를 정하고 START 뒤 DUEL_LEAVE_AFTER_MS 에 스스로 끊는다(첫 타 전이라 길 위의 타격이 없다).
//   응수자: 짝의 신청이면 DUEL_DECLINE_PCT 로 거절 · 나머지는 수락한다. 짝이 아닌 신청은 「예상 밖」으로 세고 거절한다.
//   둘 다: 열린 뒤 DUEL_FIRST_HIT_MS 를 기다렸다가 DUEL_ATTACK_GAP_MS 마다 상대를 고른 대상으로 친다(도적 사거리 5 · 시험이 3칸 떨어뜨려 심는다) — 메아리를 본 뒤 다음.
//   장부(DB 와 견줄 칸)는 안 낸다 — 아이템 · 돈이 안 오간다(설계 첫 줄). 대조는 더미 수 = 존 지표(DummyQaTest DU2~DU6)와 DB 그대로(DU7)
// ─────────────────────────────────────────────────────────────────
namespace
{
    constexpr int     DUEL_WRONG_PCT      = 10;     // 굴림이 걸렸을 때 일부러 틀린 신청 몫(%) — SELF · NO_TARGET 을 번갈아
    constexpr int     DUEL_DECLINE_PCT    = 20;     // 응수자가 거절하는 몫(%)
    constexpr int     DUEL_LEAVE_PCT      = 5;      // 도전자가 열린 결투에서 일부러 끊는 몫(%)
    constexpr int64_t DUEL_LEAVE_AFTER_MS = 300;    // 열린 뒤 이만큼 지나 끊는다 — 첫 타(DUEL_FIRST_HIT_MS) 전이라 길 위의 타격이 없다(DU4 의 더미 = 존이 그대로 선다)
    constexpr int64_t DUEL_FIRST_HIT_MS   = 1000;   // 열린 뒤 첫 타까지 — 두 사람 다
    //   설계(12-1)는 응수자가 기다림 없이 때리게 했지만, 그러면 도전자가 300ms 에 일부러 끊을 때 응수자의 타격이 길 위에 있어
    //   존 · 때린 더미는 세고 끊긴 도전자는 못 받는다(DU4 넣음 = 받음이 흔들림). 그래서 응수자도 같은 1초를 기다린다
    constexpr int64_t DUEL_ATTACK_GAP_MS  = 600;    // 타격 간격 — 서버 평타 쿨타임 0.48초보다 길게(쿨타임 거절은 메아리가 없다)
    constexpr int64_t DUEL_ANSWER_WAIT_MS = 5000;   // 신청 답 · START 를 이만큼 못 받으면 「답 없음」(서버 신청 대기 10초보다 짧게 · 다른 일꾼과 같은 값)
    constexpr int64_t DUEL_ECHO_WAIT_MS   = 3000;   // 휘두름 메아리(S2C_ATTACK)를 이만큼 못 받으면 「답 없음」
}

void DummyClient::ClearDuelSession()
{
    _duelState          = DuelState::IDLE;
    _duelExpect         = -1;
    _duelSentMs         = 0;
    _duelOpponent       = 0;
    _duelStartMs        = 0;
    _duelLastAttackMs   = 0;
    _duelAttackInFlight = false;
    _duelLeaveThis      = false;
    _duelLeaveAtMs      = 0;
}

bool DummyClient::SendDuelRequest(StatsLocal& stats, int32_t targetId)
{
    MSG_C2S_DUEL_REQUEST msg{};
    msg.header.size = sizeof(msg);
    msg.header.type = MSG_C2S_DUEL_REQUEST::TYPE;
    msg.targetId    = targetId;
    if (!Queue(stats, &msg, sizeof(msg)))
        return false;
    stats.duelSent[0] += 1;
    return true;
}

bool DummyClient::SendDuelAnswer(StatsLocal& stats, uint32_t requestId, bool accept)
{
    MSG_C2S_DUEL_ANSWER msg{};
    msg.header.size = sizeof(msg);
    msg.header.type = MSG_C2S_DUEL_ANSWER::TYPE;
    msg.requestId   = requestId;
    msg.accept      = accept ? 1 : 0;
    if (!Queue(stats, &msg, sizeof(msg)))
        return false;
    stats.duelSent[1] += 1;
    if (!accept)
        stats.duelDeclined += 1;
    return true;
}

void DummyClient::DuelTick(StatsLocal& stats, const MMOStressConfig& config, int64_t nowMs)
{
    if (_duelUntilMs == 0)
        _duelUntilMs = config.duelForSec > 0 ? nowMs + static_cast<int64_t>(config.duelForSec) * 1000 : INT64_MAX;
    if (_duelPartner == nullptr)
        return;   // 홀로 남은 마지막 결투꾼

    switch (_duelState)
    {
    case DuelState::ASKED:
    case DuelState::ASKED_WRONG:
        if (nowMs - _duelSentMs >= DUEL_ANSWER_WAIT_MS)
        {
            stats.duelNoAnswer += 1;
            _duelState  = DuelState::IDLE;
            _duelExpect = -1;
        }
        return;
    case DuelState::IDLE:
    {
        // 신청은 도전자만 · 창 안에서만 · 더미가 다 들어오고 잠시 뒤부터(시험이 전제를 읽는 동안 일부러 끊어 비는 자리가 없게) · 짝이 게임 안일 때만
        if (!_duelAsks || nowMs >= _duelUntilMs)
            return;
        if (_duelGoAtMs == nullptr || *_duelGoAtMs == 0 || nowMs < *_duelGoAtMs)
            return;
        if (!_duelPartner->_ready || _duelPartner->_playerId == 0)
            return;
        std::uniform_int_distribution<int> roll(1, 100);
        if (roll(_rng) > config.duelProbability)
            return;
        if (roll(_rng) <= DUEL_WRONG_PCT)
        {
            const bool self = (_duelWrongTurn++ % 2) == 0;
            if (SendDuelRequest(stats, self ? _playerId : 0))
            {
                _duelState  = DuelState::ASKED_WRONG;
                _duelExpect = static_cast<int>(self ? DuelFail::SELF : DuelFail::NO_TARGET);
                _duelSentMs = nowMs;
            }
            return;
        }
        if (SendDuelRequest(stats, _duelPartner->_playerId))
        {
            _duelState  = DuelState::ASKED;
            _duelSentMs = nowMs;
        }
        return;
    }
    case DuelState::DUELING:
        break;
    }

    // 결투 중 — 일부러 끊기(도전자 · 첫 타 전) → 첫 타 기다림 → 메아리를 본 뒤 간격마다 한 대
    if (_duelLeaveThis && nowMs >= _duelLeaveAtMs)
    {
        stats.duelLeft += 1;
        Disconnect(stats, config.reconnectIntervalMs);
        return;
    }
    if (_duelAttackInFlight)
    {
        if (nowMs - _duelLastAttackMs < DUEL_ECHO_WAIT_MS)
            return;
        stats.duelNoAnswer += 1;
        _duelAttackInFlight = false;
    }
    if (nowMs - _duelStartMs < DUEL_FIRST_HIT_MS)
        return;
    if (_duelLastAttackMs != 0 && nowMs - _duelLastAttackMs < DUEL_ATTACK_GAP_MS)
        return;
    MSG_C2S_ATTACK msg{};
    msg.header.size = sizeof(msg);
    msg.header.type = MsgType::C2S_ATTACK;
    msg.targetId    = _duelOpponent;
    if (!Queue(stats, &msg, sizeof(msg)))
        return;
    stats.duelSent[2] += 1;
    _duelLastAttackMs   = nowMs;
    _duelAttackInFlight = true;
}

void DummyClient::HandleDuelAsk(StatsLocal& stats, const char* packet)
{
    const auto* ask = reinterpret_cast<const MSG_S2C_DUEL_ASK*>(packet);
    stats.duelAsks += 1;
    // 짝(도전자)의 신청 · 내가 응수자 · 쉬는 중이어야 한다 — 아니면 이 판에서 나올 일이 없다. 세고 거절한다(신청 표에 남겨 두지 않게)
    const bool fromMate = _duelPartner != nullptr && !_duelAsks && _duelState == DuelState::IDLE && ask->from.actorId == _duelPartner->_playerId;
    if (!fromMate)
    {
        stats.duelUnexpected += 1;
        SendDuelAnswer(stats, ask->requestId, false);
        return;
    }
    std::uniform_int_distribution<int> roll(1, 100);
    if (roll(_rng) <= DUEL_DECLINE_PCT)
    {
        SendDuelAnswer(stats, ask->requestId, false);
        return;
    }
    if (SendDuelAnswer(stats, ask->requestId, true))
    {
        _duelState  = DuelState::ASKED;   // 응수자 — START 를 기다린다
        _duelSentMs = NowMs();
    }
}

void DummyClient::HandleDuelAskEnd(StatsLocal& stats, const char* /*packet*/)
{
    // 신청이 무효가 됐다(EXPIRED · LEFT · DEAD) — 응수자가 곧바로 답하고 도전자는 신청 단계에서 안 끊어 이 판에서 나올 일이 없다
    stats.duelUnexpected += 1;
}

void DummyClient::HandleDuelStart(StatsLocal& stats, const char* packet)
{
    const auto* st = reinterpret_cast<const MSG_S2C_DUEL_START*>(packet);
    stats.duelStarted += 1;
    if (_duelState != DuelState::ASKED)
        stats.duelUnexpected += 1;   // 신청(도전자) · 수락(응수자) 없이 왔다
    if (_duelPartner == nullptr || st->opponent.actorId != _duelPartner->_playerId)
        stats.duelWrong += 1;
    _duelState          = DuelState::DUELING;
    _duelExpect         = -1;
    _duelOpponent       = st->opponent.actorId;
    _duelStartMs        = NowMs();
    _duelLastAttackMs   = 0;
    _duelAttackInFlight = false;
    _duelLeaveThis      = false;
    if (_duelAsks && _duelStartMs < _duelUntilMs)
    {
        std::uniform_int_distribution<int> roll(1, 100);
        if (roll(_rng) <= DUEL_LEAVE_PCT)
        {
            _duelLeaveThis = true;
            _duelLeaveAtMs = _duelStartMs + DUEL_LEAVE_AFTER_MS;
        }
    }
}

void DummyClient::HandleDuelEnd(StatsLocal& stats, const char* packet)
{
    const auto* end = reinterpret_cast<const MSG_S2C_DUEL_END*>(packet);
    if (end->reason < MMOStats::DUEL_ENDS)
        stats.duelEndSeen[end->reason] += 1;
    switch (static_cast<DuelEnd>(end->reason))
    {
    case DuelEnd::DEFEATED:   // 결투 단계 — 진 사람은 나 아니면 상대
        if (_duelState != DuelState::DUELING)
            stats.duelUnexpected += 1;
        else if (end->actorId != _playerId && end->actorId != _duelOpponent)
            stats.duelWrong += 1;
        break;
    case DuelEnd::DECLINED:   // 도전자의 신청 단계 — 거절한 사람은 짝
        if (!_duelAsks || _duelState != DuelState::ASKED)
            stats.duelUnexpected += 1;
        else if (_duelPartner == nullptr || end->actorId != _duelPartner->_playerId)
            stats.duelWrong += 1;
        break;
    case DuelEnd::LEFT:       // 응수자의 결투 단계 — 떠난 사람은 상대(도전자만 일부러 끊는다)
        if (_duelAsks || _duelState != DuelState::DUELING)
            stats.duelUnexpected += 1;
        else if (end->actorId != _duelOpponent)
            stats.duelWrong += 1;
        break;
    default:                  // EXPIRED · DEAD — 이 판에서 나올 일이 없다(곧바로 답한다 · 바닥에서 멈춰 아무도 안 쓰러진다)
        stats.duelUnexpected += 1;
        break;
    }
    _duelState          = DuelState::IDLE;
    _duelExpect         = -1;
    _duelOpponent       = 0;
    _duelAttackInFlight = false;   // 끝난 뒤 늦게 온 메아리는 안 본다
    _duelLeaveThis      = false;
}

void DummyClient::HandleDuelFail(StatsLocal& stats, const char* packet)
{
    const auto* fail = reinterpret_cast<const MSG_S2C_DUEL_FAIL*>(packet);
    if (fail->reason < MMOStats::DUEL_FAILS)
        stats.duelFail[fail->reason] += 1;
    // 일부러 틀린 신청의 기대 사유만 맞다 — 진짜 신청 · 답이 거절되면 이 판에서 나올 일이 없다
    if (_duelState != DuelState::ASKED_WRONG || static_cast<int>(fail->reason) != _duelExpect)
        stats.duelUnexpected += 1;
    if (_duelState == DuelState::ASKED || _duelState == DuelState::ASKED_WRONG)
    {
        _duelState  = DuelState::IDLE;
        _duelExpect = -1;
    }
}

void DummyClient::HandleDuelSwing(StatsLocal& stats, const char* packet)
{
    const auto* sw = reinterpret_cast<const MSG_S2C_ATTACK*>(packet);
    if (sw->attackerId != _playerId || !_duelAttackInFlight)
        return;   // 남의 휘두름 · 결투 밖(끝난 뒤 늦게 온 메아리)
    _duelAttackInFlight = false;
    if (sw->targetId != _duelOpponent)
        stats.duelWrong += 1;   // 고른 상대에게 안 날아갔다(못 찾음 · 사거리 밖) — 자리가 틀렸거나 상대 번호가 틀렸다
}

void DummyClient::HandleDuelDamage(StatsLocal& stats, const char* packet)
{
    // 결투 중 상대와 나 사이의 한 대만 센다 — 서버는 START 와 END 사이의 타격만 결투 타격으로 센다(같은 소켓 차례라 두 사람 다 그 사이에 받는다)
    if (_duelState != DuelState::DUELING)
        return;
    const auto* d = reinterpret_cast<const MSG_S2C_DAMAGE*>(packet);
    const bool dealt = d->attackerId == _playerId && d->targetId == _duelOpponent;
    const bool taken = d->targetId == _playerId && d->attackerId == _duelOpponent;
    if (!dealt && !taken)
        return;
    stats.duelHits[dealt ? 0 : 1] += 1;
    if (d->remainHp <= 0)
        stats.duelZeroHp += 1;
}

void DummyClient::HandleDuelDeath(StatsLocal& stats, const char* packet)
{
    if (reinterpret_cast<const MSG_S2C_DEATH*>(packet)->targetId == _playerId)
        stats.duelSelfDeath += 1;
}

void DummyClient::HandleDuelRespawn(StatsLocal& stats, const char* packet)
{
    if (reinterpret_cast<const MSG_S2C_RESPAWN*>(packet)->targetId == _playerId)
        stats.duelSelfRespawn += 1;
}
