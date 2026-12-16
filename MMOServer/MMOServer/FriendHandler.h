// ==========================================================================
// CFriendHandler — 친구 목록: 이름으로 추가 · 삭제 · 목록에 접속 여부 · 들어옴 · 나감 알림 (12-16 친구 목록 설계 · USE_FRIEND)
//
// [책임]
//  - 요청 둘(C2S_FRIEND_ADD · C2S_FRIEND_REMOVE) — 거를 것을 거르고 DB 잡 하나를 낸다. 성공은 DB 답이 온 뒤에만 알린다(UPDATE ADDED · REMOVED)
//  - 입장 — 불러온 줄로 목록을 채워 한 장 보내고, 월드에 「이 사람이 추가한 사람들」(LOGIN)을 알린다
//  - 월드 패킷 둘 — STATUS(접속 여부 · LOGIN · RESYNC · ADD 의 답) · NOTICE(친구의 바뀜 한 줄)를 그 사람에게
//  - 월드가 끊기면 접속 여부를 「모름」으로 · 다시 붙으면 RESYNC 를 틱마다 RESYNC_PER_TICK 명씩(알림 없이 다시 맞춘다)
//  - 채널 이동 직전 — 월드에 MOVING(그동안 나감 알림을 미룬다)
//
// [경계]
//  누가 누구의 접속을 봐도 되나 · 누구에게 알리나는 월드 서버(WorldServer/FriendWatch.h)가 정한다 — 같은 존 서버 친구도 월드를 거친다.
//  목록의 정본은 DB(character_friend) — 저장 묶음에 안 싣는다. 요청마다 잡 하나 · 같은 캐릭터의 잡은 같은 워커 큐라 채널 이동의 확정 저장보다 앞서 끝난다.
//  이름 없는 입장(자동 번호 개발용 · 소유 행 없음)은 목록을 읽지도 보내지도 않는다 — 요청은 NO_CHARACTER.
//
// [지표] mmo_friend_* — 라벨 조합은 0 이어도 늘 다 쓴다(0 과 「못 읽음(-1)」을 가르려고). 조용해진 뒤 맞아야 할 등식은 설계 8절.
// [스레드] 게임 스레드 단독. WriteMetrics 만 지표 스레드(원자 값만 읽는다).
// ==========================================================================
#pragma once

#include "BuildConfig.h"   // USE_FRIEND — 안 읽으면 아래 #if 가 조용히 0 이 된다

#if USE_FRIEND

#include <Identity/GameIds.h>
#include <atomic>
#include <cstdint>
#include <deque>
#include <sstream>
#include <unordered_map>
#include <vector>

#include "CharacterStore.h"   // IFriendStoreEvents · DBFriendReply · DBResult

class CPlayer;
class CSerialBuffer;
class CPacketRoutes;
class CSessionHub;
class CWorldLink;
struct FriendRow;

class CFriendHandler : public IFriendStoreEvents
{
public:
    // 월드와 다시 붙을 때 한 틱(40ms)에 RESYNC 를 보낼 사람 수 — 나가는 양 ≤ 8 × 418B ≈ 3.3KB/틱 · 그 답 ≤ 8 × (464 + 50 × 22)B ≈ 12.5KB/틱으로
    //   서버 간 보내기 링 65,535B 의 20% 이하(설계 9절 · 계산값, 재 본 적 없음). 5,600명이면 700틱 ≈ 28초 동안 뒤쪽 사람들은 「확인 중」으로 보인다
    static constexpr int RESYNC_PER_TICK = 8;

    // ★ 참조만 든다 — 부르는 쪽(CGameServer)은 _sessionHub · _worldLink · _characterStore 보다 뒤에 이것을 선언해야 한다(멤버는 선언 순서로 세워진다)
    CFriendHandler(CSessionHub& sessionHub, CWorldLink& worldLink, CCharacterStore& store)
        : _sessionHub(sessionHub), _worldLink(worldLink), _store(store) {}

    bool RegisterRoutes(CPacketRoutes& routes);   // 클라 패킷 둘 — false = 등록 실패(기동 거절)
    bool RegisterWorldRoutes();                   // 월드 서버 패킷 둘(STATUS · NOTICE)

    // 입장 — 월드 입장 알림(3007) 바로 뒤. loaded = 불러온 결과(찾음 · 없음 — 친구 줄은 readFriends 일 때만 있다) · nullptr = 안 읽음
    void OnEntered(CPlayer* player, const DBResult* loaded);
    // 떠남(끊김 · 손넘김 · 같은 캐릭터 걷어내기) — 내 표에서만 뺀다. 월드의 나감 알림은 퇴장 알림(3008)이 일으킨다
    void OnLeaving(CPlayer* player);
    // 채널 이동으로 내보내기 직전 — 월드에 MOVING(ttlSec 동안 나감 알림을 미룬다)
    void OnHandoff(CPlayer* player, int ttlSec);
    void OnWorldUp();     // 등록 · 명단 뒤 — 목록이 있는 사람을 RESYNC 대기열에
    void OnWorldDown();   // 접속 여부를 모름으로 · 목록 한 장(UNKNOWN) · 대기열 비움
    void Tick();          // RESYNC 를 RESYNC_PER_TICK 명씩

    void OnFriendDbReply(const DBFriendReply& reply) override;   // 저장소가 친구 잡 회신을 넘긴다

    void WriteMetrics(std::ostringstream& ss) const;   // 지표 스레드

private:
    enum class ListWhy : int { ENTER = 0, WORLD_REPLY = 1, WORLD_DOWN = 2, COUNT = 3 };
    enum OpSlot : int { OP_ADD = 0, OP_REMOVE = 1, OP_COUNT = 2 };
    static constexpr int RESULT_SLOTS = 10;   // 0 = ok · 1~9 = FriendFail 값
    static constexpr int CHANGE_SLOTS = 5;    // FriendChange 값이 곧 자리
    static constexpr int MODE_SLOTS = 5;      // LinkFriendWatchMode 값이 곧 자리
    enum WorldKind : int { W_STATUS = 0, W_NOTICE = 1, W_COUNT = 2 };

    void RecvAdd(CPlayer* player, CSerialBuffer* msg);
    void RecvRemove(CPlayer* player, CSerialBuffer* msg);
    void OnStatus(CSerialBuffer* msg);
    void OnNotice(CSerialBuffer* msg);

    CPlayer* FindByCharacter(int64_t characterId) const;
    void Fail(CPlayer* player, OpSlot op, uint8_t reason, const char16_t (&name)[CHAR_NAME_MAX_LEN]);
    void SendList(CPlayer* player, uint8_t status, ListWhy why);
    void SendUpdate(CPlayer* player, uint8_t change, const FriendRow& row);
    bool SendWatch(CPlayer* player, uint8_t mode, const int64_t* ids, int count, int32_t waitSec);
    bool SendWatchAll(CPlayer* player, uint8_t mode);   // 목록 전부(LOGIN · RESYNC)
    void AddRows(int64_t delta);

    CSessionHub&     _sessionHub;
    CWorldLink&      _worldLink;
    CCharacterStore& _store;

    std::unordered_map<int64_t, SessionId> _byCharacter;   // 이름 있는 입장만 — 월드 패킷의 to 를 O(1)로 찾는다(FindPlayerIf 는 칸을 다 훑는다)
    std::deque<std::pair<SessionId, int64_t>> _resync;     // 월드와 다시 붙은 뒤 RESYNC 를 보낼 사람(세션 · 캐릭터 — 그새 나갔으면 건너뛴다)
    std::vector<int64_t> _ids;                             // 번호 모으기 — 멤버 재사용

    // 지표 — 설계 8절
    std::atomic<int64_t> _requests[OP_COUNT]{};
    std::atomic<int64_t> _results[OP_COUNT][RESULT_SLOTS]{};
    std::atomic<int64_t> _dbGone{ 0 };                     // 친구 잡 회신이 왔는데 그 사람이 그새 나감(DB 는 이미 썼다 — 다음 입장이 읽는다)
    std::atomic<int64_t> _listSent[static_cast<int>(ListWhy::COUNT)]{};
    std::atomic<int64_t> _updateSent[CHANGE_SLOTS]{};
    std::atomic<int64_t> _watchSent[MODE_SLOTS]{};
    std::atomic<int64_t> _watchSkipped{ 0 };               // 월드가 끊겨 못 보낸 WATCH — 다시 붙을 때 RESYNC 가 덮는다
    std::atomic<int64_t> _worldRecv[W_COUNT]{};
    std::atomic<int64_t> _worldGone[W_COUNT]{};            // 월드 패킷의 받는 사람이 이 존에 없음(그새 나감 · 옮겨 감)
    std::atomic<int64_t> _noticeApplied[CHANGE_SLOTS]{};   // ONLINE · OFFLINE · REFRESH 자리만 쓴다
    std::atomic<int64_t> _noticeIgnored{ 0 };              // 받는 사람 목록에 그 친구가 없음(그새 지움)
    std::atomic<int64_t> _loadOverflow{ 0 };               // 불러온 줄이 FRIEND_LIST_MAX 를 넘어 버린 수
    std::atomic<int64_t> _loadBadName{ 0 };                // 불러온 줄의 이름을 못 풀어 뺀 수(손으로 고친 행)
    std::atomic<int64_t> _rows{ 0 };                       // 게이지 — 이 존에 들어와 있는 사람들의 친구 줄 합
    std::atomic<int64_t> _resyncPending{ 0 };              // 게이지 — RESYNC 대기열
};

#endif // USE_FRIEND
