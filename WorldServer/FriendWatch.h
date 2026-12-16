#pragma once
// ==========================================================================
// CFriendWatch — 월드 서버의 친구 규칙: 누가 누구를 추가했나 · 누구에게 무엇을 알리나 (12-16 친구 목록 설계 6절)
//
//   목록의 정본은 DB(character_friend)이고 존 서버가 든다. 월드는 「접속 중인 사람이 추가한 사람들」만 든다(watch) —
//   존이 들어올 때(LOGIN) · 다시 붙을 때(RESYNC) 목록 전부를, 바뀔 때(ADD · REMOVE) 한 줄을 알려 온다.
//
//   동의 규칙 — 한쪽 목록이다. 추가에는 상대 동의가 없지만, W 가 Y 의 접속 여부를 알아도 되는 것은 Y 도 W 를 추가했을 때뿐이다:
//     Adds(X, Z)   = X 가 Z 를 추가했다(= X 가 Z 에게 보이는 것에 동의)
//     Visible(Y→W) = Online(Y) && Adds(Y, W)
//   알림은 「F 가 Y 를 추가했고(F 가 Y 를 지켜봄) Y 도 F 를 추가했을 때(F 에게 보여도 됨)」만 나간다 — 나를 추가하지 않은 사람에게는 어떤 패킷도 안 간다.
//
//   채널 이동 — 옛 존이 손넘김 직전에 MOVING 을 보낸다. 그 시한(입장 번호 유효 초) 동안 퇴장(Offline)을 미루고, 새 존의 LOGIN 이 오면
//     「이미 아는 사람」이라 알림 없이 갱신만 한다. 3007(입장)과 3008(퇴장)은 어느 쪽이 먼저 와도 된다(WorldPresence.h Enter 주석).
//   시한까지 새 존에 안 들어오면 그때 나감 알림(최대 시한만큼 늦게 간다).
//
//   패킷을 모른다 — 알림은 IFriendEvents 로 내보내고, 접속 장부(CWorldPresence)는 읽기만 한다. 단위 시험(Tests/WorldFriendTest.cpp)이 가짜 받이로 본다.
//   로직 스레드 전용이라 락이 없다. 지표는 지표 스레드가 원자 값만 읽는다.
// ==========================================================================

#include <atomic>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include <Identity/GameIds.h>
#include <Protocol/ServerLinkProtocol.h>

#include "WorldPresence.h"

// 내보낼 알림 둘 — 받는 쪽(CFriendRelay)이 패킷으로 싸서 받는 사람의 존 서버로 보낸다. 계산한 차례 그대로 내보내야 한다(늦은 알림이 새 상태를 덮지 않게)
class IFriendEvents
{
public:
    virtual ~IFriendEvents() = default;
    // to 의 친구 접속 여부 — WATCH LOGIN · RESYNC · ADD 의 답(mode 를 되돌려 준다)
    virtual void Status(CharacterId to, LinkFriendWatchMode mode, const LinkFriendStatusRow* rows, int count) = 0;
    // to 에게 friendId 의 바뀜 한 줄
    virtual void Notice(CharacterId to, CharacterId friendId, LinkFriendChange change, bool online) = 0;
};

class CFriendWatch
{
public:
    // MOVING 시한의 울타리 — 존이 보낸 값이 망가져도 이 안으로(초). 600 = 입장 번호 유효 시간 기본 120초(MMOServerConfig.ini)의 다섯 배로 넉넉히 잡은 값이다
    static constexpr int MOVING_MIN_SEC = 1;
    static constexpr int MOVING_MAX_SEC = 600;

    CFriendWatch(const CWorldPresence& presence, IFriendEvents& events) : _presence(presence), _events(events) {}

    // WATCH 한 장 — false = 버림(보낸 존이 그 사람의 지금 존이 아니다 · 접속 장부에 없다 · 상한을 넘는 ADD). 버림은 stale 로 센다
    bool OnWatch(SessionId zone, CharacterId who, LinkFriendWatchMode mode, int32_t waitSec, const int64_t* ids, int count, int64_t nowMs);

    // 접속 장부에서 빠졌다(퇴장 · 존 끊김) — 옮겨 가는 중이면 미룬다. 아니면 작별(나감 알림 + 등록 지움)
    void Offline(CharacterId who);

    // MOVING 시한이 지난 사람 — 접속 장부에 없으면 작별, 있으면 지우기만
    void Tick(int64_t nowMs);

    // 게이지 · 시험
    int Watchers() const { return static_cast<int>(_watch.size()); }
    int64_t Links() const { return _links; }
    int Moving() const { return static_cast<int>(_moving.size()); }
    bool Adds(CharacterId x, CharacterId z) const;

    int64_t Stale() const { return _stale.load(std::memory_order_relaxed); }
    int64_t ExpiredOffline() const { return _expiredOffline.load(std::memory_order_relaxed); }
    int64_t ExpiredPresent() const { return _expiredPresent.load(std::memory_order_relaxed); }

private:
    bool Online(CharacterId x) const { return _presence.Find(x) != nullptr; }
    bool Visible(CharacterId y, CharacterId w) const { return Online(y) && Adds(y, w); }
    void SetWatch(CharacterId who, const int64_t* ids, int count);   // 목록 전부 갈아 끼우기(정렬 · 중복 · 자기 자신 · 상한 거름)
    void Goodbye(CharacterId who);
    void EraseWatch(std::unordered_map<int64_t, std::vector<int64_t>>::iterator it);

    const CWorldPresence& _presence;
    IFriendEvents&        _events;

    std::unordered_map<int64_t, std::vector<int64_t>> _watch;    // 접속 중인 사람 → 그 사람이 추가한 사람들(정렬 · ≤ LINK_FRIEND_MAX)
    std::unordered_map<int64_t, int64_t>              _moving;   // 옮겨 가는 중인 사람 → 시한(ms)
    int64_t _links = 0;                                          // Σ 추가한 수(게이지)

    std::vector<LinkFriendStatusRow> _rows;   // STATUS 조립 — 멤버 재사용

    std::atomic<int64_t> _stale{ 0 };            // 버린 WATCH — 옛 존이 늦게 보낸 것 · 장부에 없음 · 상한 넘는 ADD
    std::atomic<int64_t> _expiredOffline{ 0 };   // MOVING 시한이 지났는데 새 존에 안 들어옴 → 작별
    std::atomic<int64_t> _expiredPresent{ 0 };   // MOVING 시한이 지났는데 장부에 있음(새 존이 LOGIN 을 안 보냄) → 지우기만
};
