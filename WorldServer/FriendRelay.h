#pragma once
// ==========================================================================
// CFriendRelay — 친구 목록의 월드 쪽 패킷: WATCH 받기 · STATUS · NOTICE 내보내기 (12-16 친구 목록 설계 5-3 · 9절)
//
//   규칙은 CFriendWatch(FriendWatch.h) — 여기는 패킷을 풀고, 규칙이 낸 알림을 싸서 받는 사람의 존 서버로 보낸다.
//   받는 사람의 존은 보낼 때 접속 장부에서 찾는다(그새 나갔으면 버림으로 센다 — 보내기 실패가 아니다).
//
//   내보내기는 한 대기열(FIFO) — 규칙이 계산한 차례 그대로 가야 늦은 알림이 새 상태를 덮지 않는다(STATUS · NOTICE 를 섞어도 같은 줄).
//   로직 주기마다 SEND_BUDGET_BYTES 까지만 보낸다 — 존 서버 하나가 죽으면 남은 존에 나감 알림이 한꺼번에 몰린다
//   (2,800명 × 50 = 14만 장 × 22B ≈ 3.1MB · 계산값). 서버 간 연결의 보내기 링이 65,535B 라(IOCPServer.h DEFAULT_SESSION_RING_BYTES)
//   넘치면 그 연결이 끊긴다 — 주기마다 링의 1/8 까지만 보내 파티 · 귓속말 · 채널 패킷이 끼어들 자리를 남긴다.
//
//   로직 스레드 전용이라 락이 없다. 지표는 지표 스레드가 원자 값만 읽는다.
// ==========================================================================

#include "IOCPServer.h"   // 맨 앞 — 윈도 소켓 헤더 순서는 이 헤더가 맡는다
#include "MonitorManager.h"

#include <Link/LinkPeers.h>
#include <Lobby/PacketTable.h>
#include <atomic>
#include <cstdint>
#include <deque>
#include <sstream>
#include <vector>

#include "FriendWatch.h"
#include "WorldPresence.h"

class CFriendRelay : private IFriendEvents
{
public:
    // 로직 주기(기본 10ms)마다 내보낼 상한 — 보내기 링 65,535B 의 1/8(설계 9절 · 계산값, 재 본 적 없음)
    static constexpr int SEND_BUDGET_BYTES = 8 * 1024;

    CFriendRelay(CLinkPeers& zones, CMonitorManager& monitor, const CWorldPresence& presence);

    // 존 쪽 WATCH 하나 — false = 번호대 밖이거나 같은 번호를 두 번 등록했다
    bool RegisterRoutes(CPacketTable& zoneTable);

    // 접속 장부에서 빠진 사람(퇴장 · 존 끊김) — 옮겨 가는 중이면 미룬다(FriendWatch.h)
    void Offline(CharacterId characterId);

    // 로직 주기마다 — MOVING 시한 · 내보내기 예산을 채우고 대기열을 민다 · 게이지
    void Tick(int64_t nowMs);

    void WriteMetrics(std::ostringstream& ss) const;   // 지표 스레드

private:
    // 규칙이 낸 알림(IFriendEvents) — 대기열에 넣고 예산이 남으면 바로 민다
    void Status(CharacterId to, LinkFriendWatchMode mode, const LinkFriendStatusRow* rows, int count) override;
    void Notice(CharacterId to, CharacterId friendId, LinkFriendChange change, bool online) override;

    void OnWatch(SessionId zone, CSerialBuffer* msg);
    void Flush();
    void PublishGauges();

    struct Out
    {
        int64_t  to = 0;
        bool     status = false;   // true = STATUS · false = NOTICE
        uint8_t  code = 0;         // STATUS = mode · NOTICE = change
        uint8_t  online = 0;       // NOTICE
        int64_t  friendId = 0;     // NOTICE
        std::vector<LinkFriendStatusRow> rows;   // STATUS
        int Bytes() const;
    };

    CLinkPeers&           _zones;
    CMonitorManager&      _monitor;
    const CWorldPresence& _presence;
    CFriendWatch          _watch;   // _presence 뒤 — 그 참조와 이 객체(받이)를 받는다

    std::deque<Out> _queue;
    int             _budgetLeft = SEND_BUDGET_BYTES;

    // 대조(조용해진 뒤 · 설계 8절) — 존 watch_sent{mode} = watch_received{mode} · status_sent = 존 world_recv{status} · Σnotice_sent = 존 world_recv{notice}
    static constexpr int MODE_SLOTS = static_cast<int>(LinkFriendWatchMode::COUNT);
    enum NoticeSlot : int { N_ONLINE = 0, N_OFFLINE = 1, N_REFRESH = 2, NOTICE_SLOTS = 3 };
    std::atomic<int64_t> _received[MODE_SLOTS]{};
    std::atomic<int64_t> _statusSent{ 0 };
    std::atomic<int64_t> _noticeSent[NOTICE_SLOTS]{};
    std::atomic<int64_t> _sendFailed{ 0 };   // 받는 사람의 존 서버로 보내기가 실패(그새 끊김 · 링 넘침)
    std::atomic<int64_t> _dropped{ 0 };      // 보낼 때 받는 사람이 장부에 없음(그새 나감) — 실패가 아니다
    // 게이지
    std::atomic<int64_t> _gWatchers{ 0 };
    std::atomic<int64_t> _gLinks{ 0 };
    std::atomic<int64_t> _gMoving{ 0 };
    std::atomic<int64_t> _gQueue{ 0 };
    std::atomic<int64_t> _gQueueMax{ 0 };
};
