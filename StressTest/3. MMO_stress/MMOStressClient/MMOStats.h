#pragma once
#include <atomic>
#include <cstdint>
#include <cstring>
#include <climits>
#include <map>
#include <mutex>
#include <set>

// 가방 · 창고 칸 하나 — 더미가 패킷으로 따라온 값(빈 칸은 장부에 없다)
struct DummyItemCell
{
    int32_t itemId  = 0;
    int32_t count   = 0;
    uint8_t enhance = 0;   // 강화 단계(12-16) — 칸 패킷 · 입장 목록 · 창고 목록이 실어 온다. 장비가 아니면 늘 0
    bool operator==(const DummyItemCell& o) const { return itemId == o.itemId && count == o.count && enhance == o.enhance; }
    bool operator!=(const DummyItemCell& o) const { return !(*this == o); }
};
using DummyItemView = std::map<uint16_t, DummyItemCell>;   // 칸 번호 → 칸

// 배후꾼 한 사람이 아는 자기 장부(12-16) — 성공 수 · 마지막으로 안 자기 자리 · 마지막 마력(-1 = 아직 못 받음). 더미 QA 가 DB 와 견준다(B6 마력 · B7 자리)
struct BlinkCharView
{
    int64_t ok = 0;
    float   x  = 0.0f;
    float   y  = 0.0f;
    int32_t mp = -1;
};

// 강화꾼 한 사람의 장부(12-16) — 마지막 S2C_MONEY · 그 더미가 강화에 쓴 돈(다시 붙어도 이어진다) · 아는 가방 · 착용 칸(창고는 없다). 더미 QA 가 DB 와 견준다(E7 · E8)
struct EnhanceCharView
{
    int64_t       money = -1;
    int64_t       spent = 0;
    DummyItemView cells;
};

// 장착꾼 한 사람의 장부(12-17 보호구 · 장신구) — 아는 가방 · 착용 칸 · 마지막 공격력 · 방어력(S2C_MY_STATS) · 최대 체력(내 S2C_ACTOR_STATS · 입장 등장).
//   더미 QA 가 내보낸 뒤 DB 줄 · 레벨 표 + 착용 칸 mods 합과 견준다(Q5 · Q7). 못 받은 값은 INT32_MIN · -1
struct EquipCharView
{
    DummyItemView cells;
    int32_t       attack  = INT32_MIN;
    int32_t       defense = INT32_MIN;
    int32_t       maxHp   = -1;
};

struct MMOStats
{
    // ── 접속 상태 ───────────────────────────────────────────────
    std::atomic<int>     connectedCount      {0};   // 현재 TCP 연결 수
    std::atomic<int>     readyCount           {0};   // S2C_CREATE_MY_PLAYER 수신 완료 수

    // ── 접속 누적 ───────────────────────────────────────────────
    std::atomic<int64_t> connectTotal         {0};   // 총 접속 성공 횟수 (OnConnected에서만 증가)
    std::atomic<int64_t> connectFail          {0};   // 접속 실패 횟수

    // ── 에러 ────────────────────────────────────────────────────
    std::atomic<int64_t> disconnectFromServer {0};   // 서버 측 연결 종료 횟수

    // ── PPS (누적 카운터, 1초 간격으로 차분 계산) ────────────────
    std::atomic<int64_t> sendPackets          {0};
    std::atomic<int64_t> recvPackets          {0};
    std::atomic<int64_t> sendBytes            {0};
    std::atomic<int64_t> recvBytes            {0};

    // ── 행동 카운터 (누적) ──────────────────────────────────────
    std::atomic<int64_t> moveStartSent        {0};
    std::atomic<int64_t> moveStopSent         {0};
    std::atomic<int64_t> heartbeatSent        {0};
    std::atomic<int64_t> chatSent             {0};
    std::atomic<int64_t> zoneChangeSent       {0};
    std::atomic<int64_t> zoneChangeFail       {0};
    std::atomic<int64_t> sendBufferFull       {0};   // 송신 버퍼 오버플로우 횟수
    std::atomic<int64_t> recvBufferOverflow  {0};   // 수신 링버퍼 오버플로우 횟수
    std::atomic<int64_t> sendError           {0};   // 송신 소켓 에러 횟수
    std::atomic<int64_t> packetParseFail     {0};   // 패킷 파싱 실패 횟수

    // ── 귓속말 (누적) — 더미 QA 가 존 · 월드 지표와 대조한다: 보냄 = 확인 + 실패 · 받음 = 존 배달 ──
    static constexpr int WHISPER_FAIL_SLOTS = 5;   // WhisperFail 1~4 · 0 칸은 안 쓴다
    std::atomic<int64_t> whisperSent          {0};
    std::atomic<int64_t> whisperEcho          {0};   // 보냄 확인(dir = SENT)
    std::atomic<int64_t> whisperRecv          {0};   // 받음(dir = RECEIVED)
    std::atomic<int64_t> whisperMisdelivered  {0};   // 받은 말 속 받는 번호가 내가 아님
    std::atomic<int64_t> whisperDuplicate     {0};   // 같은 말(보낸 번호 · 순번)이 두 번 옴 — 받음 · 보냄 확인 둘 다
    std::atomic<int64_t> whisperFail[WHISPER_FAIL_SLOTS] = {};

    // ── 창고 (누적) — 더미 QA 가 존 mmo_storage_* 와 대조한다: 보냄 = 성공 + 거절 · 맡긴/찾은 개수 · 사유별 거절 ──
    static constexpr int STORAGE_OPS        = 3;   // 열기 · 맡기기 · 찾기(DummyClient::StorageOp 순서)
    static constexpr int STORAGE_FAIL_SLOTS = 10;  // StorageFail 0~9(DummyClient.cpp 가 와이어 값과 맞는지 본다)
    std::atomic<int64_t> storageWorkers       {0};   // 창고꾼 수 — 매니저가 만들 때 더한다(게이지)
    std::atomic<int64_t> storageKeeperSeen    {0};   // 주모(NPC 2)의 액터 번호를 찾은 창고꾼 수(더미마다 한 번)
    std::atomic<int64_t> storageSent[STORAGE_OPS] = {};
    std::atomic<int64_t> storageOk[STORAGE_OPS]   = {};   // 열기 = 목록 · 맡기기 · 찾기 = 칸 패킷 두 장
    std::atomic<int64_t> storagePutItems      {0};   // 성공한 맡기기의 개수 합
    std::atomic<int64_t> storageTakenItems    {0};   // 성공한 찾기의 개수 합
    std::atomic<int64_t> storageRejected[STORAGE_FAIL_SLOTS] = {};
    std::atomic<int64_t> storageNoAnswer      {0};   // 5초 안에 답이 없었거나 답 전에 끊긴 요청
    std::atomic<int64_t> storageUnexpected    {0};   // 기대와 다른 답(사유 · 칸 · 옮겨진 개수 · 목록 내용) · 안 기다리는 답

    // ── 버리기 · 줍기 (누적) — 더미 QA 가 존 mmo_inv_discard* · mmo_ground_items* · mmo_pickup_rejected_total 과 대조한다 ──
    //   정리꾼이 흩뜨리며 버리고 줍는 것 · 정리 끝 표시(일부러 틀린 버리기)도 여기에 같이 센다 — 존 지표가 사람을 안 가르기 때문이다
    static constexpr int GROUND_OPS         = 2;   // 버리기 · 줍기(DummyClient::GroundOp 순서)
    static constexpr int DISCARD_FAIL_SLOTS = 7;   // DiscardFail 0~6(6 = enhanced · 12-16 — 버리기꾼은 섞지 않아 0 이어야 한다) · 아래와 함께 DummyClient.cpp 가 와이어 값과 맞는지 본다
    static constexpr int PICKUP_FAIL_SLOTS  = 5;   // PickupFail 0~4
    std::atomic<int64_t> discardWorkers       {0};   // 버리기꾼 수 — 매니저가 만들 때 더한다(게이지)
    std::atomic<int64_t> groundSent[GROUND_OPS]  = {};
    std::atomic<int64_t> groundOk[GROUND_OPS]    = {};   // 버리기 = 칸 패킷 · 줍기 = 칸 패킷 + 땅에서 사라짐(주운 사람 = 나)
    std::atomic<int64_t> groundItems[GROUND_OPS] = {};   // 성공한 버리기 · 줍기의 개수 합
    std::atomic<int64_t> discardRejected[DISCARD_FAIL_SLOTS] = {};
    std::atomic<int64_t> pickupRejected[PICKUP_FAIL_SLOTS]   = {};
    std::atomic<int64_t> groundNoAnswer       {0};   // 5초 안에 답이 없었거나 답 전에 끊긴 요청
    std::atomic<int64_t> groundUnexpected     {0};   // 기대와 다른 답(사유 · 칸 · 개수) · 안 기다리는 답

    // ── 가방 정리 (누적) — 더미 QA 가 존 mmo_inv_sort* · mmo_trade_* 와 대조한다: 보냄 = 맞음 · 바뀐 칸 = 존이 보낸 칸 ──
    static constexpr int SORT_TABS = 3;              // 장비 · 소비 · 기타(INV_TAB_RANGES 순서)
    std::atomic<int64_t> sortWorkers          {0};   // 정리꾼 수 — 매니저가 만들 때 더한다(게이지)
    std::atomic<int64_t> sortSent             {0};
    std::atomic<int64_t> sortOk               {0};   // 가방이 더미가 따로 계산한 배치와 통째로 같고 · 바뀐 칸만 한 번씩 왔다
    std::atomic<int64_t> sortWrong            {0};   // 하나라도 다름 · 안 기다리는 칸 패킷
    std::atomic<int64_t> sortNoAnswer         {0};   // 끝 표시(또는 거래 답)가 5초 안에 없었거나 답 전에 끊김
    std::atomic<int64_t> sortSlotsChanged     {0};   // 정리 답으로 받은 칸 패킷 수
    std::atomic<int64_t> sortTabChanged[SORT_TABS] = {};   // 그 탭의 칸이 하나라도 바뀐 정리
    std::atomic<int64_t> sortMerged           {0};   // 찬 칸 수가 준 정리(합쳐짐)
    std::atomic<int64_t> sortNoChange         {0};   // 바뀐 칸이 없던 정리
    std::atomic<int64_t> sortLocked           {0};   // 거래에 올려 잠근 칸을 실제로 건너뛴 정리(안 잠갔으면 바뀌었을 칸)
    std::atomic<int64_t> sortTradesOpened     {0};   // 신청한 쪽만 센다 — 존 mmo_trade_opened_total 과 같은 수
    std::atomic<int64_t> sortTradesCancelled  {0};
    std::atomic<int64_t> sortTradeUnexpected  {0};   // 기대와 다른 거래 패킷 — 거절 · 짝이 아닌 신청 · 취소 아닌 끝

    // ── 사냥 (누적) — HuntMapId > 0 일 때만 오른다. 보냄(공격)과 맞힘(DAMAGE)을 나란히 둬 「보냈는데 안 맞는다」를 가른다 ──
    static constexpr int ZONE_CHANGE_FAIL_SLOTS = 11;   // 존 이동 거절 사유 0~10(MSG_S2C_ZONE_CHANGE_FAIL::reason) — 사냥꾼만이 아니라 더미 전부를 센다
    std::atomic<int64_t> mapHuntAdminAsk         {0};   // 운영자 켜기(/gm 두 번)를 보낸 수 — 접속마다 한 번. 존 이동이 운영자만 되기 때문이다(MapManager.cpp)
    std::atomic<int64_t> mapHuntAdminOn          {0};   // 운영자가 켜졌다는 답(S2C_ADMIN_LOGIN_OK)을 받은 수
    std::atomic<int64_t> mapHuntEnter            {0};   // 접속 뒤 처음 사냥 맵에 들어감
    std::atomic<int64_t> mapHuntReenter          {0};   // 같은 접속에서 다시 들어감(죽어 마을로 갔다 돌아옴 등)
    std::atomic<int64_t> mapHuntAttackSent       {0};
    std::atomic<int64_t> mapHuntAttackHit        {0};   // 내가 때린 피해(S2C_DAMAGE 의 attackerId = 나)를 받은 수
    std::atomic<int64_t> mapHuntHitPerson        {0};   // 위 피해 가운데 맞은 쪽이 아는 몬스터가 아닌 것 = 다른 더미를 때림(원거리 직업이라 0 이어야 한다)
    std::atomic<int64_t> mapHuntTargetSkip       {0};   // 다가가지 못했거나 연달아 헛쳐서 그 몬스터를 잠시 제쳐 둠
    std::atomic<int64_t> mapHuntMonsterDeathSeen {0};   // 아는 몬스터의 죽음(S2C_DEATH) — 보는 더미마다 센다
    std::atomic<int64_t> mapHuntSelfDeath        {0};   // 사냥꾼 본인의 죽음
    std::atomic<int64_t> mapHuntPickupSent       {0};   // 내가 친 몬스터가 곁에서 죽은 뒤 보낸 줍기
    std::atomic<int64_t> mapHuntPickupRejected[PICKUP_FAIL_SLOTS] = {};   // 위 줍기의 거절 — 사유는 버리기꾼 줍기와 같은 칸
    std::atomic<int64_t> zoneChangeFailReason[ZONE_CHANGE_FAIL_SLOTS] = {};

    // ── 사냥 (누적) — 더미 QA 가 존 mmo_drop_rolls · mmo_monster_deaths · mmo_exp_granted* · mmo_ground_items* 와 대조한다 ──
    //   사냥꾼의 줍기는 여기에만 센다(위 버리기 · 줍기 칸에 안 넣는다) — 버리기꾼 · 정리꾼 몫의 등식(D2 · D4 · D5)이 그대로이게
    std::atomic<int64_t> huntWorkers          {0};   // 사냥꾼 수 — 매니저가 만들 때 더한다(게이지)
    std::atomic<int64_t> huntSeen             {0};   // 노릴 몬스터를 본 사냥꾼 수(더미마다 한 번)
    std::atomic<int64_t> huntAttacks          {0};   // 보낸 공격
    std::atomic<int64_t> huntKills            {0};   // 내가 막타를 친 수(피해 패킷의 남은 체력 0 · 때린 사람 나)
    std::atomic<int64_t> huntExp              {0};   // 받은 경험치(접속 뒤 첫 경험치 패킷이 기준)
    std::atomic<int64_t> huntPickupSent       {0};
    std::atomic<int64_t> huntPickupOk         {0};   // 칸 패킷 + 땅에서 사라짐(주운 사람 = 나) 둘 다 왔다
    std::atomic<int64_t> huntPickupItems      {0};   // 성공한 줍기의 개수 합
    std::atomic<int64_t> huntPickupRejected[PICKUP_FAIL_SLOTS] = {};
    std::atomic<int64_t> huntOddItems         {0};   // 주운 것이 정한 아이템 1개가 아님 · 가방이 그만큼 안 늘었음
    std::atomic<int64_t> huntNoAnswer         {0};   // 줍기 답이 5초 안에 없었거나 답 전에 끊김
    std::atomic<int64_t> huntUnexpected       {0};   // 안 기다리는 줍기 답 · 칸 패킷 · 모르는 몬스터를 내가 잡았다는 피해
    std::atomic<int64_t> huntDeaths           {0};   // 쓰러진 사냥꾼
    std::atomic<int64_t> huntOutAttacks       {0};   // 안쪽 상자(여백 1) 밖의 대상에 보낸 공격 — 안쪽에 뱀이 없을 때만(12-16 · 앞 건 결함 고침)
    std::atomic<int64_t> huntOutKills         {0};   // 그중 막타 — 대상의 마지막으로 안 자리가 안쪽 상자 밖
    //   땅 더미 bit — 사냥꾼 여섯이 같은 더미를 다 보므로 groundId 로 겹치지 않게 모은다(합치기는 bit 합)
    static constexpr uint8_t HUNT_PILE_SEEN = 1, HUNT_PILE_OUT = 2, HUNT_PILE_PICKED = 4;   // 봤다 · 상자(여백 0) 밖에 떨어졌다 · 누가 주웠다

    // ── 포털 (누적) — 더미 QA 가 존 mmo_portal_used_total · mmo_portal_rejected_total 과 대조한다: 보냄 = 맞는 도착 + 거절 ──
    //   맵 · 포털 칸은 두 포털 순서(0 = PortalGo · 1 = PortalBack). 라벨 값(맵 · 포털 번호)은 매니저가 표를 읽고 적는다(-1 = 못 읽음)
    static constexpr int PORTAL_KINDS        = 3;   // 보내는 꼴 — 걸어가서 누름 · 일부러 멀리서 · 일부러 다른 맵의 포털(DummyClient::PortalKind 순서)
    static constexpr int PORTAL_ENTER_SLOTS  = 3;   // 처음 들어온 맵 — Go 맵 · Back 맵 · 그 밖
    static constexpr int PORTAL_REJECT_SLOTS = 3;   // 받은 거절 — 4 멂 · 5 포털 없음 · 그 밖
    std::atomic<int64_t> portalWorkers        {0};   // 포털꾼 수 — 매니저가 만들 때 더한다(게이지)
    std::atomic<int64_t> portalTableOk        {0};   // 두 포털 줄을 다 읽었다(게이지 0/1)
    std::atomic<int64_t> portalId[2]          = { -1, -1 };   // 포털 번호(라벨)
    std::atomic<int64_t> portalMap[2]         = { -1, -1 };   // 그 포털이 선 맵(라벨)
    std::atomic<int64_t> portalEntered[PORTAL_ENTER_SLOTS] = {};   // 접속 뒤 첫 존 정보의 맵
    std::atomic<int64_t> portalSent[PORTAL_KINDS] = {};
    std::atomic<int64_t> portalOk[2]          = {};   // 걸어가서 누른 것이 그 포털의 도착 맵 · 자리에 섰다(포털별)
    std::atomic<int64_t> portalWrongArrival   {0};   // 성공 답이 기대와 다른 맵 · 자리이거나, 일부러 틀린 누르기가 성공했다
    std::atomic<int64_t> portalRejected[PORTAL_REJECT_SLOTS] = {};
    std::atomic<int64_t> portalNoAnswer       {0};   // 3초 안에 답이 없었거나 답 전에 끊긴 누르기
    std::atomic<int64_t> portalUnexpected     {0};   // 안 기다리는 성공 · 거절 답
    std::atomic<int64_t> portalWallStops      {0};   // 포털 쪽으로 걷다가 서버가 세웠다(벽)
    std::atomic<int64_t> portalLost           {0};   // 두 포털 어느 쪽 맵에도 없다(접속마다 한 번)
    std::atomic<int64_t> portalBagChanges     {0};   // 입장 때 한 장씩 뒤로 받은 가방 · 칸 · 돈 패킷 — 포털꾼은 아이템 · 돈을 안 쓰니 0 이어야 한다(서버는 맵을 옮겨도 가방 · 돈을 다시 안 보낸다)
    std::atomic<int64_t> portalOnMap[2]       = {};   // 지금 그 맵(Go 맵 · Back 맵)에 선 포털꾼 수(게이지)

    // ── 배후 이동 (누적 · 12-16) — 더미 QA 가 존 mmo_skill_cast_total · mmo_skill_moves_total · mmo_skill_rejected_total 과 대조한다: 보냄 = 성공 + 거절 ──
    static constexpr int BLINK_KINDS       = 4;   // 보내는 꼴 — 보통 · 대상 0 · 일부러 멀리 · 쿨타임 중(DummyClient::BlinkKind 순서)
    static constexpr int BLINK_FAIL_SLOTS  = 9;   // 와이어 SkillFail 0~8(BAD_SKILL … BLOCKED) — 존 사유 이름과 맞춘다(StressMonitorServer)
    std::atomic<int64_t> blinkWorkers         {0};   // 배후꾼 수 — 매니저가 만들 때 더한다(게이지)
    std::atomic<int64_t> blinkSawMonster      {0};   // 몬스터를 본 배후꾼 수(더미마다 한 번)
    std::atomic<int64_t> blinkSent[BLINK_KINDS] = {};
    std::atomic<int64_t> blinkOk              {0};   // 시전 방송(나 · 그 스킬) + 본인 자리 동기화 둘 다 왔다
    std::atomic<int64_t> blinkRejected[BLINK_FAIL_SLOTS] = {};
    std::atomic<int64_t> blinkNoAnswer        {0};   // 3초 안에 답이 없었거나 답 전에 끊긴 시전
    std::atomic<int64_t> blinkUnexpected      {0};   // 기대와 다른 답(기대 밖 사유 · 거절을 기대했는데 성공 · 안 기다리는 답)
    std::atomic<int64_t> blinkBadLanding      {0};   // 성공했는데 내려선 자리가 대상 뒤 거리 · 옆 0.6 칸을 벗어났다

    // ── 장비 강화 (누적 · 12-16) — 더미 QA 가 존 mmo_enhance_tried_total · rejected_total · money_spent_total 과 대조한다: 보냄 = 성공 + 실패 + 거절 ──
    static constexpr int ENHANCE_LEVELS     = 21;  // 목표 단계 1..20(Protocol.h ENHANCE_LEVEL_CAP) — [0] 은 안 쓴다
    static constexpr int ENHANCE_RESULTS    = 13;  // 와이어 EnhanceResult 0~12 — 0 성공 · 1 실패 · 2~12 거절(존 사유 이름과 맞춘다 · StressMonitorServer)
    std::atomic<int64_t> enhanceWorkers       {0};   // 강화꾼 수 — 매니저가 만들 때 더한다(게이지)
    std::atomic<int64_t> enhanceTableRows     {0};   // 매니저가 읽은 강화 표 줄 수(게이지) — 0 = 못 읽음(강화꾼이 아무것도 안 한다)
    std::atomic<int64_t> enhanceSmithSeen     {0};   // 대장장이를 본 강화꾼 수(더미마다 한 번)
    std::atomic<int64_t> enhanceSent          {0};   // 보낸 강화 요청(일부러 틀린 것 포함)
    std::atomic<int64_t> enhanceResult[ENHANCE_LEVELS][2] = {};   // [목표 단계][0 성공 · 1 실패] — 돈을 낸 답
    std::atomic<int64_t> enhanceRejected[ENHANCE_RESULTS] = {};   // 거절, 와이어 값별(0 · 1 칸은 늘 0)
    std::atomic<int64_t> enhanceNoAnswer      {0};   // 2초 안에 답이 없었거나 답 전에 끊긴 요청(정리 · 끼우기 포함)
    std::atomic<int64_t> enhanceUnexpected    {0};   // 기대와 다른 답 · 기다리지 않던 칸 · 돈 패킷 · 정리 뒤 배치가 다름
    std::atomic<int64_t> enhanceMoneySpent    {0};   // 강화에 쓴 돈(전) — 성공 · 실패의 비용 합
    std::atomic<int64_t> enhanceLedgerChecks  {0};   // 단계 장부를 칸 그림과 견준 횟수
    std::atomic<int64_t> enhanceLedgerMismatch{0};   // 그때 (아이템, 단계) 묶음 수가 달랐다 — 강화가 두 벌이 되거나 사라졌다
    std::atomic<int64_t> enhanceWornSuccess   {0};   // 착용 칸(900) 강화 성공
    std::atomic<int64_t> enhanceStatsOk       {0};   // 그 뒤 500ms 안에 온 S2C_MY_STATS 의 공격력 차 = 표 attack(L+1) − attack(L)
    std::atomic<int64_t> enhanceStatsWrong    {0};   // 안 왔거나 차가 다름
    std::atomic<int64_t> enhanceSortSent      {0};   // 강화꾼이 보낸 정리(존 mmo_inv_sorts_total 에 정리꾼 것과 같이 들어간다)
    std::atomic<int64_t> enhanceSortSlots     {0};   // 그 정리의 답으로 받은 칸 패킷(존 mmo_inv_sort_slots_changed_total 에 같이 들어간다)
    std::atomic<int64_t> enhanceEquip         {0};   // 끼우기 — 칸 패킷 둘을 받은 것

    // ── 친구 목록 (누적 · 12-16) — 더미 QA 가 존 mmo_friend_* · 월드 mmo_world_friend_* 와 대조한다: 보냄 = Σ 결과(op 마다) ──
    static constexpr int FRIEND_OPS     = 2;    // 0 add · 1 remove — 존 지표 op 라벨 순서
    static constexpr int FRIEND_RESULTS = 10;   // 0 ok · 1~9 = 와이어 FriendFail 값(존 결과 라벨과 같은 자리)
    static constexpr int FRIEND_CHANGES = 5;    // 와이어 FriendChange 0~4(added · removed · online · offline · refresh)
    std::atomic<int64_t> friendWorkers        {0};   // 친구꾼 수 — 매니저가 만들 때 더한다(게이지)
    std::atomic<int64_t> friendSent[FRIEND_OPS] = {};
    std::atomic<int64_t> friendResult[FRIEND_OPS][FRIEND_RESULTS] = {};
    std::atomic<int64_t> friendNoAnswer       {0};   // 5초 안에 답이 없었거나 답 전에 끊긴 요청 · KNOWN 목록을 3초 넘게 못 받음
    std::atomic<int64_t> friendOdd            {0};   // 내 요청이 없는데 온 ADDED · REMOVED · FAIL · 이름 · 번호가 다른 답
    std::atomic<int64_t> friendUnexpected     {0};   // 기대와 다른 답(성공 기대에 거절 · 거절 기대에 다른 사유나 성공)
    std::atomic<int64_t> friendListRecv       {0};   // 받은 목록 — 친구꾼이 아닌 더미도 센다(이름 있는 입장마다 한 장)
    std::atomic<int64_t> friendUpdateRecv[FRIEND_CHANGES] = {};
    std::atomic<int64_t> friendRelogin        {0};   // 친구꾼이 스스로 끊고 다시 접속한 수
    std::atomic<int64_t> friendReloginChecked {0};   // 다시 들어와 받은 첫 목록을 장부와 견준 수
    std::atomic<int64_t> friendReloginMismatch{0};   // 그때 번호 · 이름이 장부와 달랐다
    std::atomic<int64_t> friendLeak           {0};   // 「남」(나를 절대 안 추가하는 사람)에 관한 알림 · 접속 1 이 왔다
    std::atomic<int64_t> friendMisdelivered   {0};   // 내 장부에 없는 사람의 접속 1 이 왔다
    std::atomic<int64_t> friendOnlineSeen     {0};   // 접속 1 을 본 줄 수(지나간 양 — 0 끼리 맞는 헛통과를 막는다)
    std::atomic<int64_t> friendViewChecked    {0};   // 끝 상태 대조를 했나(게이지 0 · 1) — 매니저가 친구 요청을 멈춘 뒤 8초에 한 번
    std::atomic<int64_t> friendViewRows       {0};   // 그때 본 줄 수
    std::atomic<int64_t> friendViewWrong      {0};   // 접속 여부 · 줄 집합이 기대와 다른 수
    std::atomic<int64_t> friendViewMutualOnline{0};  // 기대가 「접속 중」인 줄(서로 추가 · 상대 접속) 수

    // ── 1:1 결투 (누적 · 12-16) — 더미 QA 가 존 mmo_duel_* 와 대조한다(DU2 · DU4): 보낸 신청 = 존 신청 + Σ 존 거절 · 보낸 답 = 존 열림 + 존 거절당한 신청 ──
    static constexpr int DUEL_OPS   = 3;   // 0 request · 1 answer · 2 attack — 지표 op 라벨 순서
    static constexpr int DUEL_FAILS = 7;   // 와이어 DuelFail 0~6(존 reason 라벨과 같은 자리)
    static constexpr int DUEL_ENDS  = 5;   // 와이어 DuelEnd 0~4(존 why 라벨과 같은 자리)
    std::atomic<int64_t> duelWorkers          {0};   // 결투꾼 수 — 매니저가 만들 때 더한다(게이지)
    std::atomic<int64_t> duelSent[DUEL_OPS]   = {};
    std::atomic<int64_t> duelFail[DUEL_FAILS] = {};  // 받은 S2C_DUEL_FAIL, 사유별
    std::atomic<int64_t> duelAsks             {0};   // 받은 S2C_DUEL_ASK
    std::atomic<int64_t> duelDeclined         {0};   // 응수자가 거절한 신청
    std::atomic<int64_t> duelStarted          {0};   // 받은 S2C_DUEL_START(두 사람 다 센다)
    std::atomic<int64_t> duelEndSeen[DUEL_ENDS] = {};// 받은 S2C_DUEL_END, 까닭별(결투 단계면 두 사람 다 센다)
    std::atomic<int64_t> duelLeft             {0};   // 도전자가 결투 중 일부러 끊은 수
    std::atomic<int64_t> duelHits[2]          = {};  // [0] dealt — 내가 짝에게 넣은 DAMAGE · [1] taken — 짝이 나에게 넣은 DAMAGE
    std::atomic<int64_t> duelZeroHp           {0};   // 짝에게 맞고 남은 체력 0 — 결투라면 있을 수 없다
    std::atomic<int64_t> duelSelfDeath        {0};   // 내 S2C_DEATH — 결투꾼은 죽을 일이 없다
    std::atomic<int64_t> duelSelfRespawn      {0};   // 내 S2C_RESPAWN
    std::atomic<int64_t> duelNoAnswer         {0};   // 신청 답 5초 · 타격 메아리 3초를 넘김 · 답을 기다리다 끊김
    std::atomic<int64_t> duelUnexpected       {0};   // 이 판에서 나올 일이 없는 패킷 · 기대와 다른 거절 사유
    std::atomic<int64_t> duelWrong            {0};   // 상대 · 진 사람 · 휘두름이 날아간 대상 번호가 짝이 아님

    // ── 보호구 · 장신구 착용 칸 (누적 · 12-17) — 더미 QA 가 존 mmo_equip_total · mmo_equip_part_total · mmo_equip_rejected_total 과 대조한다: 보냄 = 성공 + 거절 ──
    static constexpr int EQUIP_OPS   = 2;    // 0 equip · 1 unequip — 존 op 라벨 순서
    static constexpr int EQUIP_PARTS = 5;    // 착용 칸 900~904(무기 · 머리 · 몸통 · 발 · 장신구) — 존 part 라벨 순서 · DummyClient.cpp 가 INVENTORY_WORN_SLOTS 와 맞는지 본다
    static constexpr int EQUIP_FAILS = 10;   // 와이어 EquipFail 0~9 — 존 reason 라벨과 같은 이름(StressMonitorServer) · DummyClient.cpp 가 EquipFail::COUNT 와 맞는지 본다
    std::atomic<int64_t> equipWorkers         {0};   // 장착꾼 수 — 매니저가 만들 때 더한다(게이지)
    std::atomic<int64_t> equipTableRows       {0};   // 매니저가 읽은 장비 줄 수(ItemTable.csv 의 equip 줄 · 게이지) — 0 = 못 읽음(장착꾼이 아무것도 안 한다)
    std::atomic<int64_t> equipSent[EQUIP_OPS] = {};  // 보낸 끼우기 · 빼기(일부러 틀린 것 포함)
    std::atomic<int64_t> equipOk[EQUIP_OPS][EQUIP_PARTS] = {};   // 성공(칸 패킷 둘) — [op][부위] · 끼우기는 들어간 칸 · 빼기는 비운 칸
    std::atomic<int64_t> equipRejected[EQUIP_FAILS] = {};        // 기대한 사유로 온 거절, 와이어 값별
    std::atomic<int64_t> equipNoAnswer        {0};   // 2초 안에 답이 없었거나 답 전에 끊긴 요청
    std::atomic<int64_t> equipUnexpected      {0};   // 기대와 다른 답 · 기다리지 않던 칸 패킷 · 칸 패킷 둘이 예상과 다름
    std::atomic<int64_t> equipStatsOk         {0};   // 성공 뒤 500ms 의 공격력 · 방어력(MY_STATS) · 최대 체력(내 ACTOR_STATS)이 표로 따로 센 차와 같음(안 바뀌면 안 옴)
    std::atomic<int64_t> equipStatsWrong      {0};   // 다름 · 와야 할 것이 안 옴 · 안 와야 할 것이 옴
    std::atomic<int64_t> equipLedgerChecks    {0};   // 답마다 가방 + 착용 칸의 (아이템, 개수) 묶음을 첫 입장 목록과 견준 횟수
    std::atomic<int64_t> equipLedgerMismatch  {0};   // 그때 묶음이 달랐다 — 끼우기 · 빼기가 아이템을 만들거나 없앴다

    // ── 칸 장부 — 창고꾼 · 버리기꾼 · 정리꾼이 아는 자기 가방 · 창고의 지금 칸. 더미 QA 가 내보낸 뒤의 DB 줄과 하나씩 견준다 ──
    //   바뀐 바퀴에만 적으므로 셋을 안 켠 부하 측정에서는 자물쇠를 안 잡는다
    mutable std::mutex               viewLock;
    std::map<int64_t, DummyItemView> views;          // 캐릭터 번호 → 칸
    std::map<int64_t, int64_t>       huntPicked;     // 사냥꾼 캐릭터 번호 → 주운 개수(다시 붙어도 이어진다) — 같은 자물쇠
    std::map<int32_t, uint8_t>       huntPiles;      // 사냥꾼이 본 땅 더미 groundId → HUNT_PILE_* bit — 같은 자물쇠. 더미 QA 가 「주운 것 + 남긴 것 = 존이 떨군 것」을 본다
    std::map<int64_t, BlinkCharView> blinkChars;     // 배후꾼 캐릭터 번호 → 성공 수 · 마지막으로 안 자기 자리 · 마력(다시 붙어도 이어진다) — 같은 자물쇠. 더미 QA 가 DB 마력 · 자리와 견준다
    std::map<int64_t, EnhanceCharView> enhanceChars; // 강화꾼 캐릭터 번호 → 돈 · 쓴 돈 · 아는 칸(views 에 안 넣는다 — 넣으면 칸 장부 C1 이 강화꾼 줄까지 본다) — 같은 자물쇠
    std::map<int64_t, std::set<int64_t>> friendRows; // 친구꾼 캐릭터 번호 → 그가 아는 자기 친구들(장부) — 같은 자물쇠. 더미 QA 가 DB character_friend 줄과 견준다(F9)
    std::map<int64_t, EquipCharView> equipChars;     // 장착꾼 캐릭터 번호 → 아는 칸 · 공격력 · 방어력 · 최대 체력(views 에 안 넣는다 — 칸 장부 C1 의 뜻이 바뀐다) — 같은 자물쇠

    // ── 수신 오버플로 진단 ──────────────────────────────────────
    // 끊김 원인이 "서버가 한 번에 몰아 보냄"인지 "클라가 오래 안 읽음"인지 가른다.
    // 앞 3개는 recvBufferOverflow로 나누면 오버플로 사건만의 평균이 된다(같은 사건 집합이라 짝이 맞음).
    // 뒤 2개는 정상 수신까지 포함한 대조군 — 오버플로 때 값이 특별한지 보려면 비교 대상이 필요하다.
    std::atomic<int64_t> ovfGapMsSum         {0};   // 오버플로 시점의 "직전 수신 후 경과(ms)" 합
    std::atomic<int64_t> ovfBytesSum         {0};   // 오버플로 시점까지 이번 OnRecv가 커널에서 꺼낸 바이트 합
    std::atomic<int64_t> ovfRecvCalls        {0};   // 오버플로 시점까지의 recv 호출 횟수 합
    std::atomic<int64_t> recvGapMaxMs        {0};   // 전체 OnRecv의 "직전 수신 후 경과" 최댓값
    std::atomic<int64_t> recvChunkMaxBytes   {0};   // 전체 OnRecv 한 번이 꺼낸 총 바이트 최댓값

    // ── RTT (누적 통계) ─────────────────────────────────────────
    std::atomic<int64_t> rttSumMs             {0};
    std::atomic<int64_t> rttSamples           {0};
    std::atomic<int64_t> rttMaxMs             {0};
    std::atomic<int64_t> rttMinMs             {LLONG_MAX};

    // ── RTT 히스토그램 ──────────────────────────────────────────
    // 버킷 경계(ms): 1, 5, 10, 20, 50, 100, 200, 500, 1000, +Inf
    static constexpr int    RTT_BUCKET_COUNT = 10;
    static constexpr double RTT_BUCKET_BOUNDS[RTT_BUCKET_COUNT - 1] = {
        1.0, 5.0, 10.0, 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0
    };
    std::atomic<int64_t> rttBuckets[RTT_BUCKET_COUNT] = {};

    // ── 더미 루프 비용 (계측기 포화 진단) ───────────────────────
    // NetworkLoop 1바퀴 work 시간(Sleep 제외, ms). 서버 tick_duration의 더미판.
    // 부하 따라 치솟으면 select 단일스레드가 트래픽에 밀린다는 신호 = RTT 오염 출처.
    std::atomic<int64_t> loopSumMs            {0};
    std::atomic<int64_t> loopSamples          {0};
    std::atomic<int64_t> loopMaxMs            {0};

    // 버킷 경계(ms): 1, 2, 5, 10, 20, 50, 100, 200, 500, +Inf
    static constexpr int    LOOP_BUCKET_COUNT = 10;
    static constexpr double LOOP_BUCKET_BOUNDS[LOOP_BUCKET_COUNT - 1] = {
        1.0, 2.0, 5.0, 10.0, 20.0, 50.0, 100.0, 200.0, 500.0
    };
    std::atomic<int64_t> loopBuckets[LOOP_BUCKET_COUNT] = {};
};

// ── 스레드 로컬 통계 누적기 ─────────────────────────────────────
// DummyManager 스레드에서 루프마다 누적 후 MMOStats에 flush
struct StatsLocal
{
    // 게이지 델타 (양수/음수 모두 가능)
    int connectedDelta      = 0;
    int readyDelta          = 0;

    // 카운터 (누적)
    int64_t connectTotal         = 0;
    int64_t connectFail          = 0;
    int64_t disconnectFromServer = 0;
    int64_t sendPackets          = 0;
    int64_t recvPackets          = 0;
    int64_t sendBytes            = 0;
    int64_t recvBytes            = 0;
    int64_t moveStartSent        = 0;
    int64_t moveStopSent         = 0;
    int64_t heartbeatSent        = 0;
    int64_t chatSent             = 0;
    int64_t zoneChangeSent       = 0;
    int64_t zoneChangeFail       = 0;
    int64_t sendBufferFull       = 0;
    int64_t recvBufferOverflow  = 0;
    int64_t sendError           = 0;
    int64_t packetParseFail     = 0;

    // 귓속말
    int64_t whisperSent          = 0;
    int64_t whisperEcho          = 0;
    int64_t whisperRecv          = 0;
    int64_t whisperMisdelivered  = 0;
    int64_t whisperDuplicate     = 0;
    int64_t whisperFail[MMOStats::WHISPER_FAIL_SLOTS] = {};

    // 창고
    int64_t storageKeeperSeen    = 0;
    int64_t storageSent[MMOStats::STORAGE_OPS] = {};
    int64_t storageOk[MMOStats::STORAGE_OPS]   = {};
    int64_t storagePutItems      = 0;
    int64_t storageTakenItems    = 0;
    int64_t storageRejected[MMOStats::STORAGE_FAIL_SLOTS] = {};
    int64_t storageNoAnswer      = 0;
    int64_t storageUnexpected    = 0;

    // 버리기 · 줍기
    int64_t groundSent[MMOStats::GROUND_OPS]  = {};
    int64_t groundOk[MMOStats::GROUND_OPS]    = {};
    int64_t groundItems[MMOStats::GROUND_OPS] = {};
    int64_t discardRejected[MMOStats::DISCARD_FAIL_SLOTS] = {};
    int64_t pickupRejected[MMOStats::PICKUP_FAIL_SLOTS]   = {};
    int64_t groundNoAnswer       = 0;
    int64_t groundUnexpected     = 0;

    // 가방 정리
    int64_t sortSent             = 0;
    int64_t sortOk               = 0;
    int64_t sortWrong            = 0;
    int64_t sortNoAnswer         = 0;
    int64_t sortSlotsChanged     = 0;
    int64_t sortTabChanged[MMOStats::SORT_TABS] = {};
    int64_t sortMerged           = 0;
    int64_t sortNoChange         = 0;
    int64_t sortLocked           = 0;
    int64_t sortTradesOpened     = 0;
    int64_t sortTradesCancelled  = 0;
    int64_t sortTradeUnexpected  = 0;

    // 사냥
    int64_t mapHuntAdminAsk         = 0;
    int64_t mapHuntAdminOn          = 0;
    int64_t mapHuntEnter            = 0;
    int64_t mapHuntReenter          = 0;
    int64_t mapHuntAttackSent       = 0;
    int64_t mapHuntAttackHit        = 0;
    int64_t mapHuntHitPerson        = 0;
    int64_t mapHuntTargetSkip       = 0;
    int64_t mapHuntMonsterDeathSeen = 0;
    int64_t mapHuntSelfDeath        = 0;
    int64_t mapHuntPickupSent       = 0;
    int64_t mapHuntPickupRejected[MMOStats::PICKUP_FAIL_SLOTS] = {};
    int64_t zoneChangeFailReason[MMOStats::ZONE_CHANGE_FAIL_SLOTS] = {};

    // 사냥
    int64_t huntSeen             = 0;
    int64_t huntAttacks          = 0;
    int64_t huntKills            = 0;
    int64_t huntExp              = 0;
    int64_t huntPickupSent       = 0;
    int64_t huntPickupOk         = 0;
    int64_t huntPickupItems      = 0;
    int64_t huntPickupRejected[MMOStats::PICKUP_FAIL_SLOTS] = {};
    int64_t huntOddItems         = 0;
    int64_t huntNoAnswer         = 0;
    int64_t huntUnexpected       = 0;
    int64_t huntDeaths           = 0;
    int64_t huntOutAttacks       = 0;
    int64_t huntOutKills         = 0;

    // 포털
    int64_t portalEntered[MMOStats::PORTAL_ENTER_SLOTS] = {};
    int64_t portalSent[MMOStats::PORTAL_KINDS] = {};
    int64_t portalOk[2]          = {};
    int64_t portalWrongArrival   = 0;
    int64_t portalRejected[MMOStats::PORTAL_REJECT_SLOTS] = {};
    int64_t portalNoAnswer       = 0;
    int64_t portalUnexpected     = 0;
    int64_t portalWallStops      = 0;
    int64_t portalLost           = 0;
    int64_t portalBagChanges     = 0;
    int64_t portalOnMapDelta[2]  = {};   // 게이지 델타(양수/음수)

    // 배후 이동
    int64_t blinkSawMonster      = 0;
    int64_t blinkSent[MMOStats::BLINK_KINDS] = {};
    int64_t blinkOk              = 0;
    int64_t blinkRejected[MMOStats::BLINK_FAIL_SLOTS] = {};
    int64_t blinkNoAnswer        = 0;
    int64_t blinkUnexpected      = 0;
    int64_t blinkBadLanding      = 0;

    // 장비 강화
    int64_t enhanceSmithSeen     = 0;
    int64_t enhanceSent          = 0;
    int64_t enhanceResult[MMOStats::ENHANCE_LEVELS][2] = {};
    int64_t enhanceRejected[MMOStats::ENHANCE_RESULTS] = {};
    int64_t enhanceNoAnswer      = 0;
    int64_t enhanceUnexpected    = 0;
    int64_t enhanceMoneySpent    = 0;
    int64_t enhanceLedgerChecks  = 0;
    int64_t enhanceLedgerMismatch = 0;
    int64_t enhanceWornSuccess   = 0;
    int64_t enhanceStatsOk       = 0;
    int64_t enhanceStatsWrong    = 0;
    int64_t enhanceSortSent      = 0;
    int64_t enhanceSortSlots     = 0;
    int64_t enhanceEquip         = 0;
    int64_t friendSent[MMOStats::FRIEND_OPS] = {};
    int64_t friendResult[MMOStats::FRIEND_OPS][MMOStats::FRIEND_RESULTS] = {};
    int64_t friendNoAnswer       = 0;
    int64_t friendOdd            = 0;
    int64_t friendUnexpected     = 0;
    int64_t friendListRecv       = 0;
    int64_t friendUpdateRecv[MMOStats::FRIEND_CHANGES] = {};
    int64_t friendRelogin        = 0;
    int64_t friendReloginChecked = 0;
    int64_t friendReloginMismatch = 0;
    int64_t friendLeak           = 0;
    int64_t friendMisdelivered   = 0;
    int64_t friendOnlineSeen     = 0;
    int64_t duelSent[MMOStats::DUEL_OPS]      = {};
    int64_t duelFail[MMOStats::DUEL_FAILS]    = {};
    int64_t duelAsks             = 0;
    int64_t duelDeclined         = 0;
    int64_t duelStarted          = 0;
    int64_t duelEndSeen[MMOStats::DUEL_ENDS]  = {};
    int64_t duelLeft             = 0;
    int64_t duelHits[2]          = {};
    int64_t duelZeroHp           = 0;
    int64_t duelSelfDeath        = 0;
    int64_t duelSelfRespawn      = 0;
    int64_t duelNoAnswer         = 0;
    int64_t duelUnexpected       = 0;
    int64_t duelWrong            = 0;
    int64_t equipSent[MMOStats::EQUIP_OPS] = {};
    int64_t equipOk[MMOStats::EQUIP_OPS][MMOStats::EQUIP_PARTS] = {};
    int64_t equipRejected[MMOStats::EQUIP_FAILS] = {};
    int64_t equipNoAnswer        = 0;
    int64_t equipUnexpected      = 0;
    int64_t equipStatsOk         = 0;
    int64_t equipStatsWrong      = 0;
    int64_t equipLedgerChecks    = 0;
    int64_t equipLedgerMismatch  = 0;

    // 칸 장부 — 이번 바퀴에 바뀐 사람만
    std::map<int64_t, DummyItemView> views;
    std::map<int64_t, int64_t>       huntPicked;   // 사냥꾼 — 이번 바퀴에 바뀐 사람의 주운 개수(누적값을 그대로)
    std::map<int32_t, uint8_t>       huntPiles;    // 사냥꾼 — 이번 바퀴에 본 · 바뀐 땅 더미 bit(합칠 때 bit 합)
    std::map<int64_t, BlinkCharView> blinkChars;   // 배후꾼 — 이번 바퀴에 바뀐 사람의 장부(누적값을 그대로)
    std::map<int64_t, EnhanceCharView> enhanceChars;   // 강화꾼 — 이번 바퀴에 바뀐 사람의 장부(누적값 · 지금 칸을 그대로)
    std::map<int64_t, std::set<int64_t>> friendRows;   // 친구꾼 — 이번 바퀴에 바뀐 사람의 친구 장부(지금 것을 그대로)
    std::map<int64_t, EquipCharView> equipChars;       // 장착꾼 — 이번 바퀴에 바뀐 사람의 장부(지금 칸 · 값을 그대로)

    // 수신 오버플로 진단
    int64_t ovfGapMsSum         = 0;
    int64_t ovfBytesSum         = 0;
    int64_t ovfRecvCalls        = 0;
    int64_t recvGapMaxMs        = 0;
    int64_t recvChunkMaxBytes   = 0;

    // RTT
    int64_t rttSumMs    = 0;
    int64_t rttSamples  = 0;
    int64_t rttMaxMs    = 0;
    int64_t rttMinMs    = LLONG_MAX;
    int64_t rttBuckets[MMOStats::RTT_BUCKET_COUNT] = {};

    // 더미 루프 비용
    int64_t loopSumMs   = 0;
    int64_t loopSamples = 0;
    int64_t loopMaxMs   = 0;
    int64_t loopBuckets[MMOStats::LOOP_BUCKET_COUNT] = {};

    void RecordLoop(int64_t ms)
    {
        loopSumMs += ms;
        loopSamples += 1;
        if (ms > loopMaxMs) loopMaxMs = ms;

        double dMs = static_cast<double>(ms);
        for (int i = 0; i < MMOStats::LOOP_BUCKET_COUNT - 1; ++i)
        {
            if (dMs <= MMOStats::LOOP_BUCKET_BOUNDS[i])
            {
                loopBuckets[i] += 1;
                return;
            }
        }
        loopBuckets[MMOStats::LOOP_BUCKET_COUNT - 1] += 1;
    }

    // OnRecv 한 번이 끝날 때마다 호출 — 정상 종료·오버플로 모두 포함(대조군이 되려면 전량이어야 한다)
    void RecordRecvChunk(int64_t gapMs, int64_t bytes)
    {
        if (gapMs > recvGapMaxMs)      recvGapMaxMs = gapMs;
        if (bytes > recvChunkMaxBytes) recvChunkMaxBytes = bytes;
    }

    void RecordRtt(int64_t ms)
    {
        rttSumMs += ms;
        rttSamples += 1;
        if (ms > rttMaxMs) rttMaxMs = ms;
        if (ms < rttMinMs) rttMinMs = ms;

        double dMs = static_cast<double>(ms);
        for (int i = 0; i < MMOStats::RTT_BUCKET_COUNT - 1; ++i)
        {
            if (dMs <= MMOStats::RTT_BUCKET_BOUNDS[i])
            {
                rttBuckets[i] += 1;
                return;
            }
        }
        rttBuckets[MMOStats::RTT_BUCKET_COUNT - 1] += 1;
    }

    void Flush(MMOStats& g)
    {
        if (connectedDelta != 0)       g.connectedCount.fetch_add(connectedDelta, std::memory_order_relaxed);
        if (readyDelta != 0)           g.readyCount.fetch_add(readyDelta, std::memory_order_relaxed);
        if (connectTotal != 0)         g.connectTotal.fetch_add(connectTotal, std::memory_order_relaxed);
        if (connectFail != 0)          g.connectFail.fetch_add(connectFail, std::memory_order_relaxed);
        if (disconnectFromServer != 0) g.disconnectFromServer.fetch_add(disconnectFromServer, std::memory_order_relaxed);
        if (sendPackets != 0)          g.sendPackets.fetch_add(sendPackets, std::memory_order_relaxed);
        if (recvPackets != 0)          g.recvPackets.fetch_add(recvPackets, std::memory_order_relaxed);
        if (sendBytes != 0)            g.sendBytes.fetch_add(sendBytes, std::memory_order_relaxed);
        if (recvBytes != 0)            g.recvBytes.fetch_add(recvBytes, std::memory_order_relaxed);
        if (moveStartSent != 0)        g.moveStartSent.fetch_add(moveStartSent, std::memory_order_relaxed);
        if (moveStopSent != 0)         g.moveStopSent.fetch_add(moveStopSent, std::memory_order_relaxed);
        if (heartbeatSent != 0)        g.heartbeatSent.fetch_add(heartbeatSent, std::memory_order_relaxed);
        if (chatSent != 0)            g.chatSent.fetch_add(chatSent, std::memory_order_relaxed);
        if (zoneChangeSent != 0)       g.zoneChangeSent.fetch_add(zoneChangeSent, std::memory_order_relaxed);
        if (zoneChangeFail != 0)       g.zoneChangeFail.fetch_add(zoneChangeFail, std::memory_order_relaxed);
        if (sendBufferFull != 0)       g.sendBufferFull.fetch_add(sendBufferFull, std::memory_order_relaxed);
        if (recvBufferOverflow != 0)  g.recvBufferOverflow.fetch_add(recvBufferOverflow, std::memory_order_relaxed);
        if (sendError != 0)           g.sendError.fetch_add(sendError, std::memory_order_relaxed);
        if (packetParseFail != 0)     g.packetParseFail.fetch_add(packetParseFail, std::memory_order_relaxed);
        if (whisperSent != 0)         g.whisperSent.fetch_add(whisperSent, std::memory_order_relaxed);
        if (whisperEcho != 0)         g.whisperEcho.fetch_add(whisperEcho, std::memory_order_relaxed);
        if (whisperRecv != 0)         g.whisperRecv.fetch_add(whisperRecv, std::memory_order_relaxed);
        if (whisperMisdelivered != 0) g.whisperMisdelivered.fetch_add(whisperMisdelivered, std::memory_order_relaxed);
        if (whisperDuplicate != 0)    g.whisperDuplicate.fetch_add(whisperDuplicate, std::memory_order_relaxed);
        for (int i = 0; i < MMOStats::WHISPER_FAIL_SLOTS; ++i)
            if (whisperFail[i] != 0)  g.whisperFail[i].fetch_add(whisperFail[i], std::memory_order_relaxed);
        if (storageKeeperSeen != 0)   g.storageKeeperSeen.fetch_add(storageKeeperSeen, std::memory_order_relaxed);
        for (int i = 0; i < MMOStats::STORAGE_OPS; ++i)
        {
            if (storageSent[i] != 0)  g.storageSent[i].fetch_add(storageSent[i], std::memory_order_relaxed);
            if (storageOk[i] != 0)    g.storageOk[i].fetch_add(storageOk[i], std::memory_order_relaxed);
        }
        if (storagePutItems != 0)     g.storagePutItems.fetch_add(storagePutItems, std::memory_order_relaxed);
        if (storageTakenItems != 0)   g.storageTakenItems.fetch_add(storageTakenItems, std::memory_order_relaxed);
        for (int i = 0; i < MMOStats::STORAGE_FAIL_SLOTS; ++i)
            if (storageRejected[i] != 0) g.storageRejected[i].fetch_add(storageRejected[i], std::memory_order_relaxed);
        if (storageNoAnswer != 0)     g.storageNoAnswer.fetch_add(storageNoAnswer, std::memory_order_relaxed);
        if (storageUnexpected != 0)   g.storageUnexpected.fetch_add(storageUnexpected, std::memory_order_relaxed);
        for (int i = 0; i < MMOStats::GROUND_OPS; ++i)
        {
            if (groundSent[i] != 0)   g.groundSent[i].fetch_add(groundSent[i], std::memory_order_relaxed);
            if (groundOk[i] != 0)     g.groundOk[i].fetch_add(groundOk[i], std::memory_order_relaxed);
            if (groundItems[i] != 0)  g.groundItems[i].fetch_add(groundItems[i], std::memory_order_relaxed);
        }
        for (int i = 0; i < MMOStats::DISCARD_FAIL_SLOTS; ++i)
            if (discardRejected[i] != 0) g.discardRejected[i].fetch_add(discardRejected[i], std::memory_order_relaxed);
        for (int i = 0; i < MMOStats::PICKUP_FAIL_SLOTS; ++i)
            if (pickupRejected[i] != 0) g.pickupRejected[i].fetch_add(pickupRejected[i], std::memory_order_relaxed);
        if (groundNoAnswer != 0)      g.groundNoAnswer.fetch_add(groundNoAnswer, std::memory_order_relaxed);
        if (groundUnexpected != 0)    g.groundUnexpected.fetch_add(groundUnexpected, std::memory_order_relaxed);
        if (sortSent != 0)            g.sortSent.fetch_add(sortSent, std::memory_order_relaxed);
        if (sortOk != 0)              g.sortOk.fetch_add(sortOk, std::memory_order_relaxed);
        if (sortWrong != 0)           g.sortWrong.fetch_add(sortWrong, std::memory_order_relaxed);
        if (sortNoAnswer != 0)        g.sortNoAnswer.fetch_add(sortNoAnswer, std::memory_order_relaxed);
        if (sortSlotsChanged != 0)    g.sortSlotsChanged.fetch_add(sortSlotsChanged, std::memory_order_relaxed);
        for (int i = 0; i < MMOStats::SORT_TABS; ++i)
            if (sortTabChanged[i] != 0) g.sortTabChanged[i].fetch_add(sortTabChanged[i], std::memory_order_relaxed);
        if (sortMerged != 0)          g.sortMerged.fetch_add(sortMerged, std::memory_order_relaxed);
        if (sortNoChange != 0)        g.sortNoChange.fetch_add(sortNoChange, std::memory_order_relaxed);
        if (sortLocked != 0)          g.sortLocked.fetch_add(sortLocked, std::memory_order_relaxed);
        if (sortTradesOpened != 0)    g.sortTradesOpened.fetch_add(sortTradesOpened, std::memory_order_relaxed);
        if (sortTradesCancelled != 0) g.sortTradesCancelled.fetch_add(sortTradesCancelled, std::memory_order_relaxed);
        if (sortTradeUnexpected != 0) g.sortTradeUnexpected.fetch_add(sortTradeUnexpected, std::memory_order_relaxed);
        if (mapHuntAdminAsk != 0)        g.mapHuntAdminAsk.fetch_add(mapHuntAdminAsk, std::memory_order_relaxed);
        if (mapHuntAdminOn != 0)         g.mapHuntAdminOn.fetch_add(mapHuntAdminOn, std::memory_order_relaxed);
        if (mapHuntEnter != 0)           g.mapHuntEnter.fetch_add(mapHuntEnter, std::memory_order_relaxed);
        if (mapHuntReenter != 0)         g.mapHuntReenter.fetch_add(mapHuntReenter, std::memory_order_relaxed);
        if (mapHuntAttackSent != 0)      g.mapHuntAttackSent.fetch_add(mapHuntAttackSent, std::memory_order_relaxed);
        if (mapHuntAttackHit != 0)       g.mapHuntAttackHit.fetch_add(mapHuntAttackHit, std::memory_order_relaxed);
        if (mapHuntHitPerson != 0)       g.mapHuntHitPerson.fetch_add(mapHuntHitPerson, std::memory_order_relaxed);
        if (mapHuntTargetSkip != 0)      g.mapHuntTargetSkip.fetch_add(mapHuntTargetSkip, std::memory_order_relaxed);
        if (mapHuntMonsterDeathSeen != 0) g.mapHuntMonsterDeathSeen.fetch_add(mapHuntMonsterDeathSeen, std::memory_order_relaxed);
        if (mapHuntSelfDeath != 0)       g.mapHuntSelfDeath.fetch_add(mapHuntSelfDeath, std::memory_order_relaxed);
        if (mapHuntPickupSent != 0)      g.mapHuntPickupSent.fetch_add(mapHuntPickupSent, std::memory_order_relaxed);
        for (int i = 0; i < MMOStats::PICKUP_FAIL_SLOTS; ++i)
            if (mapHuntPickupRejected[i] != 0) g.mapHuntPickupRejected[i].fetch_add(mapHuntPickupRejected[i], std::memory_order_relaxed);
        for (int i = 0; i < MMOStats::ZONE_CHANGE_FAIL_SLOTS; ++i)
            if (zoneChangeFailReason[i] != 0) g.zoneChangeFailReason[i].fetch_add(zoneChangeFailReason[i], std::memory_order_relaxed);
        if (huntSeen != 0)            g.huntSeen.fetch_add(huntSeen, std::memory_order_relaxed);
        if (huntAttacks != 0)         g.huntAttacks.fetch_add(huntAttacks, std::memory_order_relaxed);
        if (huntKills != 0)           g.huntKills.fetch_add(huntKills, std::memory_order_relaxed);
        if (huntExp != 0)             g.huntExp.fetch_add(huntExp, std::memory_order_relaxed);
        if (huntPickupSent != 0)      g.huntPickupSent.fetch_add(huntPickupSent, std::memory_order_relaxed);
        if (huntPickupOk != 0)        g.huntPickupOk.fetch_add(huntPickupOk, std::memory_order_relaxed);
        if (huntPickupItems != 0)     g.huntPickupItems.fetch_add(huntPickupItems, std::memory_order_relaxed);
        for (int i = 0; i < MMOStats::PICKUP_FAIL_SLOTS; ++i)
            if (huntPickupRejected[i] != 0) g.huntPickupRejected[i].fetch_add(huntPickupRejected[i], std::memory_order_relaxed);
        if (huntOddItems != 0)        g.huntOddItems.fetch_add(huntOddItems, std::memory_order_relaxed);
        if (huntNoAnswer != 0)        g.huntNoAnswer.fetch_add(huntNoAnswer, std::memory_order_relaxed);
        if (huntUnexpected != 0)      g.huntUnexpected.fetch_add(huntUnexpected, std::memory_order_relaxed);
        if (huntDeaths != 0)          g.huntDeaths.fetch_add(huntDeaths, std::memory_order_relaxed);
        if (huntOutAttacks != 0)      g.huntOutAttacks.fetch_add(huntOutAttacks, std::memory_order_relaxed);
        if (huntOutKills != 0)        g.huntOutKills.fetch_add(huntOutKills, std::memory_order_relaxed);
        for (int i = 0; i < MMOStats::PORTAL_ENTER_SLOTS; ++i)
            if (portalEntered[i] != 0) g.portalEntered[i].fetch_add(portalEntered[i], std::memory_order_relaxed);
        for (int i = 0; i < MMOStats::PORTAL_KINDS; ++i)
            if (portalSent[i] != 0)   g.portalSent[i].fetch_add(portalSent[i], std::memory_order_relaxed);
        for (int i = 0; i < 2; ++i)
        {
            if (portalOk[i] != 0)         g.portalOk[i].fetch_add(portalOk[i], std::memory_order_relaxed);
            if (portalOnMapDelta[i] != 0) g.portalOnMap[i].fetch_add(portalOnMapDelta[i], std::memory_order_relaxed);
        }
        if (portalWrongArrival != 0)  g.portalWrongArrival.fetch_add(portalWrongArrival, std::memory_order_relaxed);
        for (int i = 0; i < MMOStats::PORTAL_REJECT_SLOTS; ++i)
            if (portalRejected[i] != 0) g.portalRejected[i].fetch_add(portalRejected[i], std::memory_order_relaxed);
        if (portalNoAnswer != 0)      g.portalNoAnswer.fetch_add(portalNoAnswer, std::memory_order_relaxed);
        if (portalUnexpected != 0)    g.portalUnexpected.fetch_add(portalUnexpected, std::memory_order_relaxed);
        if (portalWallStops != 0)     g.portalWallStops.fetch_add(portalWallStops, std::memory_order_relaxed);
        if (portalLost != 0)          g.portalLost.fetch_add(portalLost, std::memory_order_relaxed);
        if (portalBagChanges != 0)    g.portalBagChanges.fetch_add(portalBagChanges, std::memory_order_relaxed);
        if (blinkSawMonster != 0)     g.blinkSawMonster.fetch_add(blinkSawMonster, std::memory_order_relaxed);
        for (int i = 0; i < MMOStats::BLINK_KINDS; ++i)
            if (blinkSent[i] != 0)    g.blinkSent[i].fetch_add(blinkSent[i], std::memory_order_relaxed);
        if (blinkOk != 0)             g.blinkOk.fetch_add(blinkOk, std::memory_order_relaxed);
        for (int i = 0; i < MMOStats::BLINK_FAIL_SLOTS; ++i)
            if (blinkRejected[i] != 0) g.blinkRejected[i].fetch_add(blinkRejected[i], std::memory_order_relaxed);
        if (blinkNoAnswer != 0)       g.blinkNoAnswer.fetch_add(blinkNoAnswer, std::memory_order_relaxed);
        if (blinkUnexpected != 0)     g.blinkUnexpected.fetch_add(blinkUnexpected, std::memory_order_relaxed);
        if (blinkBadLanding != 0)     g.blinkBadLanding.fetch_add(blinkBadLanding, std::memory_order_relaxed);
        if (enhanceSmithSeen != 0)    g.enhanceSmithSeen.fetch_add(enhanceSmithSeen, std::memory_order_relaxed);
        if (enhanceSent != 0)         g.enhanceSent.fetch_add(enhanceSent, std::memory_order_relaxed);
        for (int lv = 0; lv < MMOStats::ENHANCE_LEVELS; ++lv)
            for (int r = 0; r < 2; ++r)
                if (enhanceResult[lv][r] != 0) g.enhanceResult[lv][r].fetch_add(enhanceResult[lv][r], std::memory_order_relaxed);
        for (int i = 0; i < MMOStats::ENHANCE_RESULTS; ++i)
            if (enhanceRejected[i] != 0) g.enhanceRejected[i].fetch_add(enhanceRejected[i], std::memory_order_relaxed);
        if (enhanceNoAnswer != 0)     g.enhanceNoAnswer.fetch_add(enhanceNoAnswer, std::memory_order_relaxed);
        if (enhanceUnexpected != 0)   g.enhanceUnexpected.fetch_add(enhanceUnexpected, std::memory_order_relaxed);
        if (enhanceMoneySpent != 0)   g.enhanceMoneySpent.fetch_add(enhanceMoneySpent, std::memory_order_relaxed);
        if (enhanceLedgerChecks != 0) g.enhanceLedgerChecks.fetch_add(enhanceLedgerChecks, std::memory_order_relaxed);
        if (enhanceLedgerMismatch != 0) g.enhanceLedgerMismatch.fetch_add(enhanceLedgerMismatch, std::memory_order_relaxed);
        if (enhanceWornSuccess != 0)  g.enhanceWornSuccess.fetch_add(enhanceWornSuccess, std::memory_order_relaxed);
        if (enhanceStatsOk != 0)      g.enhanceStatsOk.fetch_add(enhanceStatsOk, std::memory_order_relaxed);
        if (enhanceStatsWrong != 0)   g.enhanceStatsWrong.fetch_add(enhanceStatsWrong, std::memory_order_relaxed);
        if (enhanceSortSent != 0)     g.enhanceSortSent.fetch_add(enhanceSortSent, std::memory_order_relaxed);
        if (enhanceSortSlots != 0)    g.enhanceSortSlots.fetch_add(enhanceSortSlots, std::memory_order_relaxed);
        if (enhanceEquip != 0)        g.enhanceEquip.fetch_add(enhanceEquip, std::memory_order_relaxed);
        for (int op = 0; op < MMOStats::FRIEND_OPS; ++op)
        {
            if (friendSent[op] != 0) g.friendSent[op].fetch_add(friendSent[op], std::memory_order_relaxed);
            for (int r = 0; r < MMOStats::FRIEND_RESULTS; ++r)
                if (friendResult[op][r] != 0) g.friendResult[op][r].fetch_add(friendResult[op][r], std::memory_order_relaxed);
        }
        if (friendNoAnswer != 0)       g.friendNoAnswer.fetch_add(friendNoAnswer, std::memory_order_relaxed);
        if (friendOdd != 0)            g.friendOdd.fetch_add(friendOdd, std::memory_order_relaxed);
        if (friendUnexpected != 0)     g.friendUnexpected.fetch_add(friendUnexpected, std::memory_order_relaxed);
        if (friendListRecv != 0)       g.friendListRecv.fetch_add(friendListRecv, std::memory_order_relaxed);
        for (int c = 0; c < MMOStats::FRIEND_CHANGES; ++c)
            if (friendUpdateRecv[c] != 0) g.friendUpdateRecv[c].fetch_add(friendUpdateRecv[c], std::memory_order_relaxed);
        if (friendRelogin != 0)        g.friendRelogin.fetch_add(friendRelogin, std::memory_order_relaxed);
        if (friendReloginChecked != 0) g.friendReloginChecked.fetch_add(friendReloginChecked, std::memory_order_relaxed);
        if (friendReloginMismatch != 0) g.friendReloginMismatch.fetch_add(friendReloginMismatch, std::memory_order_relaxed);
        if (friendLeak != 0)           g.friendLeak.fetch_add(friendLeak, std::memory_order_relaxed);
        if (friendMisdelivered != 0)   g.friendMisdelivered.fetch_add(friendMisdelivered, std::memory_order_relaxed);
        if (friendOnlineSeen != 0)     g.friendOnlineSeen.fetch_add(friendOnlineSeen, std::memory_order_relaxed);
        for (int i = 0; i < MMOStats::DUEL_OPS; ++i)
            if (duelSent[i] != 0) g.duelSent[i].fetch_add(duelSent[i], std::memory_order_relaxed);
        for (int i = 0; i < MMOStats::DUEL_FAILS; ++i)
            if (duelFail[i] != 0) g.duelFail[i].fetch_add(duelFail[i], std::memory_order_relaxed);
        for (int i = 0; i < MMOStats::DUEL_ENDS; ++i)
            if (duelEndSeen[i] != 0) g.duelEndSeen[i].fetch_add(duelEndSeen[i], std::memory_order_relaxed);
        for (int i = 0; i < 2; ++i)
            if (duelHits[i] != 0) g.duelHits[i].fetch_add(duelHits[i], std::memory_order_relaxed);
        if (duelAsks != 0)        g.duelAsks.fetch_add(duelAsks, std::memory_order_relaxed);
        if (duelDeclined != 0)    g.duelDeclined.fetch_add(duelDeclined, std::memory_order_relaxed);
        if (duelStarted != 0)     g.duelStarted.fetch_add(duelStarted, std::memory_order_relaxed);
        if (duelLeft != 0)        g.duelLeft.fetch_add(duelLeft, std::memory_order_relaxed);
        if (duelZeroHp != 0)      g.duelZeroHp.fetch_add(duelZeroHp, std::memory_order_relaxed);
        if (duelSelfDeath != 0)   g.duelSelfDeath.fetch_add(duelSelfDeath, std::memory_order_relaxed);
        if (duelSelfRespawn != 0) g.duelSelfRespawn.fetch_add(duelSelfRespawn, std::memory_order_relaxed);
        if (duelNoAnswer != 0)    g.duelNoAnswer.fetch_add(duelNoAnswer, std::memory_order_relaxed);
        if (duelUnexpected != 0)  g.duelUnexpected.fetch_add(duelUnexpected, std::memory_order_relaxed);
        if (duelWrong != 0)       g.duelWrong.fetch_add(duelWrong, std::memory_order_relaxed);
        for (int op = 0; op < MMOStats::EQUIP_OPS; ++op)
        {
            if (equipSent[op] != 0) g.equipSent[op].fetch_add(equipSent[op], std::memory_order_relaxed);
            for (int part = 0; part < MMOStats::EQUIP_PARTS; ++part)
                if (equipOk[op][part] != 0) g.equipOk[op][part].fetch_add(equipOk[op][part], std::memory_order_relaxed);
        }
        for (int i = 0; i < MMOStats::EQUIP_FAILS; ++i)
            if (equipRejected[i] != 0) g.equipRejected[i].fetch_add(equipRejected[i], std::memory_order_relaxed);
        if (equipNoAnswer != 0)       g.equipNoAnswer.fetch_add(equipNoAnswer, std::memory_order_relaxed);
        if (equipUnexpected != 0)     g.equipUnexpected.fetch_add(equipUnexpected, std::memory_order_relaxed);
        if (equipStatsOk != 0)        g.equipStatsOk.fetch_add(equipStatsOk, std::memory_order_relaxed);
        if (equipStatsWrong != 0)     g.equipStatsWrong.fetch_add(equipStatsWrong, std::memory_order_relaxed);
        if (equipLedgerChecks != 0)   g.equipLedgerChecks.fetch_add(equipLedgerChecks, std::memory_order_relaxed);
        if (equipLedgerMismatch != 0) g.equipLedgerMismatch.fetch_add(equipLedgerMismatch, std::memory_order_relaxed);
        if (!views.empty() || !huntPicked.empty() || !huntPiles.empty() || !blinkChars.empty() || !enhanceChars.empty() || !friendRows.empty() || !equipChars.empty())
        {
            std::lock_guard<std::mutex> lock(g.viewLock);
            for (auto& v : views)
                g.views[v.first] = std::move(v.second);
            for (const auto& h : huntPicked)
                g.huntPicked[h.first] = h.second;
            for (const auto& p : huntPiles)
                g.huntPiles[p.first] |= p.second;
            for (const auto& b : blinkChars)
                g.blinkChars[b.first] = b.second;
            for (auto& e : enhanceChars)
                g.enhanceChars[e.first] = std::move(e.second);
            for (auto& f : friendRows)
                g.friendRows[f.first] = std::move(f.second);
            for (auto& e : equipChars)
                g.equipChars[e.first] = std::move(e.second);
        }

        if (rttSumMs != 0)    g.rttSumMs.fetch_add(rttSumMs, std::memory_order_relaxed);
        if (rttSamples != 0)  g.rttSamples.fetch_add(rttSamples, std::memory_order_relaxed);

        // RTT max (CAS)
        if (rttMaxMs > 0)
        {
            int64_t cur = g.rttMaxMs.load(std::memory_order_relaxed);
            while (rttMaxMs > cur && !g.rttMaxMs.compare_exchange_weak(cur, rttMaxMs, std::memory_order_relaxed)) {}
        }
        // RTT min (CAS)
        if (rttMinMs < LLONG_MAX)
        {
            int64_t cur = g.rttMinMs.load(std::memory_order_relaxed);
            while (rttMinMs < cur && !g.rttMinMs.compare_exchange_weak(cur, rttMinMs, std::memory_order_relaxed)) {}
        }

        for (int i = 0; i < MMOStats::RTT_BUCKET_COUNT; ++i)
        {
            if (rttBuckets[i] != 0)
                g.rttBuckets[i].fetch_add(rttBuckets[i], std::memory_order_relaxed);
        }

        // 더미 루프 비용
        if (loopSumMs != 0)   g.loopSumMs.fetch_add(loopSumMs, std::memory_order_relaxed);
        if (loopSamples != 0) g.loopSamples.fetch_add(loopSamples, std::memory_order_relaxed);
        if (loopMaxMs > 0)
        {
            int64_t cur = g.loopMaxMs.load(std::memory_order_relaxed);
            while (loopMaxMs > cur && !g.loopMaxMs.compare_exchange_weak(cur, loopMaxMs, std::memory_order_relaxed)) {}
        }
        for (int i = 0; i < MMOStats::LOOP_BUCKET_COUNT; ++i)
        {
            if (loopBuckets[i] != 0)
                g.loopBuckets[i].fetch_add(loopBuckets[i], std::memory_order_relaxed);
        }

        // 수신 오버플로 진단
        if (ovfGapMsSum != 0)  g.ovfGapMsSum.fetch_add(ovfGapMsSum, std::memory_order_relaxed);
        if (ovfBytesSum != 0)  g.ovfBytesSum.fetch_add(ovfBytesSum, std::memory_order_relaxed);
        if (ovfRecvCalls != 0) g.ovfRecvCalls.fetch_add(ovfRecvCalls, std::memory_order_relaxed);
        if (recvGapMaxMs > 0)
        {
            int64_t cur = g.recvGapMaxMs.load(std::memory_order_relaxed);
            while (recvGapMaxMs > cur && !g.recvGapMaxMs.compare_exchange_weak(cur, recvGapMaxMs, std::memory_order_relaxed)) {}
        }
        if (recvChunkMaxBytes > 0)
        {
            int64_t cur = g.recvChunkMaxBytes.load(std::memory_order_relaxed);
            while (recvChunkMaxBytes > cur && !g.recvChunkMaxBytes.compare_exchange_weak(cur, recvChunkMaxBytes, std::memory_order_relaxed)) {}
        }

        Reset();
    }

    void Reset()
    {
        connectedDelta = 0;
        readyDelta = 0;
        connectTotal = 0;
        connectFail = 0;
        disconnectFromServer = 0;
        sendPackets = 0;
        recvPackets = 0;
        sendBytes = 0;
        recvBytes = 0;
        moveStartSent = 0;
        moveStopSent = 0;
        heartbeatSent = 0;
        chatSent = 0;
        zoneChangeSent = 0;
        zoneChangeFail = 0;
        sendBufferFull = 0;
        recvBufferOverflow = 0;
        sendError = 0;
        packetParseFail = 0;
        whisperSent = 0;
        whisperEcho = 0;
        whisperRecv = 0;
        whisperMisdelivered = 0;
        whisperDuplicate = 0;
        std::memset(whisperFail, 0, sizeof(whisperFail));
        storageKeeperSeen = 0;
        std::memset(storageSent, 0, sizeof(storageSent));
        std::memset(storageOk, 0, sizeof(storageOk));
        storagePutItems = 0;
        storageTakenItems = 0;
        std::memset(storageRejected, 0, sizeof(storageRejected));
        storageNoAnswer = 0;
        storageUnexpected = 0;
        std::memset(groundSent, 0, sizeof(groundSent));
        std::memset(groundOk, 0, sizeof(groundOk));
        std::memset(groundItems, 0, sizeof(groundItems));
        std::memset(discardRejected, 0, sizeof(discardRejected));
        std::memset(pickupRejected, 0, sizeof(pickupRejected));
        groundNoAnswer = 0;
        groundUnexpected = 0;
        sortSent = 0;
        sortOk = 0;
        sortWrong = 0;
        sortNoAnswer = 0;
        sortSlotsChanged = 0;
        std::memset(sortTabChanged, 0, sizeof(sortTabChanged));
        sortMerged = 0;
        sortNoChange = 0;
        sortLocked = 0;
        sortTradesOpened = 0;
        sortTradesCancelled = 0;
        sortTradeUnexpected = 0;
        mapHuntAdminAsk = 0;
        mapHuntAdminOn = 0;
        mapHuntEnter = 0;
        mapHuntReenter = 0;
        mapHuntAttackSent = 0;
        mapHuntAttackHit = 0;
        mapHuntHitPerson = 0;
        mapHuntTargetSkip = 0;
        mapHuntMonsterDeathSeen = 0;
        mapHuntSelfDeath = 0;
        mapHuntPickupSent = 0;
        std::memset(mapHuntPickupRejected, 0, sizeof(mapHuntPickupRejected));
        std::memset(zoneChangeFailReason, 0, sizeof(zoneChangeFailReason));
        huntSeen = 0;
        huntAttacks = 0;
        huntKills = 0;
        huntExp = 0;
        huntPickupSent = 0;
        huntPickupOk = 0;
        huntPickupItems = 0;
        std::memset(huntPickupRejected, 0, sizeof(huntPickupRejected));
        huntOddItems = 0;
        huntNoAnswer = 0;
        huntUnexpected = 0;
        huntDeaths = 0;
        huntOutAttacks = 0;
        huntOutKills = 0;
        std::memset(portalEntered, 0, sizeof(portalEntered));
        std::memset(portalSent, 0, sizeof(portalSent));
        std::memset(portalOk, 0, sizeof(portalOk));
        portalWrongArrival = 0;
        std::memset(portalRejected, 0, sizeof(portalRejected));
        portalNoAnswer = 0;
        portalUnexpected = 0;
        portalWallStops = 0;
        portalLost = 0;
        portalBagChanges = 0;
        std::memset(portalOnMapDelta, 0, sizeof(portalOnMapDelta));
        blinkSawMonster = 0;
        std::memset(blinkSent, 0, sizeof(blinkSent));
        blinkOk = 0;
        std::memset(blinkRejected, 0, sizeof(blinkRejected));
        blinkNoAnswer = 0;
        blinkUnexpected = 0;
        blinkBadLanding = 0;
        enhanceSmithSeen = 0;
        enhanceSent = 0;
        std::memset(enhanceResult, 0, sizeof(enhanceResult));
        std::memset(enhanceRejected, 0, sizeof(enhanceRejected));
        enhanceNoAnswer = 0;
        enhanceUnexpected = 0;
        enhanceMoneySpent = 0;
        enhanceLedgerChecks = 0;
        enhanceLedgerMismatch = 0;
        enhanceWornSuccess = 0;
        enhanceStatsOk = 0;
        enhanceStatsWrong = 0;
        enhanceSortSent = 0;
        enhanceSortSlots = 0;
        enhanceEquip = 0;
        std::memset(friendSent, 0, sizeof(friendSent));
        std::memset(friendResult, 0, sizeof(friendResult));
        friendNoAnswer = 0;
        friendOdd = 0;
        friendUnexpected = 0;
        friendListRecv = 0;
        std::memset(friendUpdateRecv, 0, sizeof(friendUpdateRecv));
        friendRelogin = 0;
        friendReloginChecked = 0;
        friendReloginMismatch = 0;
        friendLeak = 0;
        friendMisdelivered = 0;
        friendOnlineSeen = 0;
        std::memset(duelSent, 0, sizeof(duelSent));
        std::memset(duelFail, 0, sizeof(duelFail));
        std::memset(duelEndSeen, 0, sizeof(duelEndSeen));
        std::memset(duelHits, 0, sizeof(duelHits));
        duelAsks = 0;
        duelDeclined = 0;
        duelStarted = 0;
        duelLeft = 0;
        duelZeroHp = 0;
        duelSelfDeath = 0;
        duelSelfRespawn = 0;
        duelNoAnswer = 0;
        duelUnexpected = 0;
        duelWrong = 0;
        std::memset(equipSent, 0, sizeof(equipSent));
        std::memset(equipOk, 0, sizeof(equipOk));
        std::memset(equipRejected, 0, sizeof(equipRejected));
        equipNoAnswer = 0;
        equipUnexpected = 0;
        equipStatsOk = 0;
        equipStatsWrong = 0;
        equipLedgerChecks = 0;
        equipLedgerMismatch = 0;
        views.clear();
        huntPicked.clear();
        huntPiles.clear();
        blinkChars.clear();
        enhanceChars.clear();
        friendRows.clear();
        equipChars.clear();
        rttSumMs = 0;
        rttSamples = 0;
        rttMaxMs = 0;
        rttMinMs = LLONG_MAX;
        std::memset(rttBuckets, 0, sizeof(rttBuckets));
        loopSumMs = 0;
        loopSamples = 0;
        loopMaxMs = 0;
        std::memset(loopBuckets, 0, sizeof(loopBuckets));
        ovfGapMsSum = 0;
        ovfBytesSum = 0;
        ovfRecvCalls = 0;
        recvGapMaxMs = 0;
        recvChunkMaxBytes = 0;
    }
};
