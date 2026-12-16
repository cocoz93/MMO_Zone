// 월드 서버 친구 규칙 시험 — 동의 규칙 여덟 칸 · 채널 이동 넷 · 다시 붙음 · 늦은 WATCH · 내보내기 차례(12-16 친구 목록 설계 11절). 서버를 안 띄운다
//   가짜 알림 받이와 진짜 접속 장부(CWorldPresence)를 쓴다. 갈래가 셋 이상이라 표로 전수 본다. 시험은 값이 아니라 개수를 본다
#include <algorithm>
#include <string>
#include <vector>

#include "FriendWatch.h"
#include "TestHelp.h"
#include "WorldPresence.h"

using TestHelp::Check;

namespace
{
    const SessionId ZONE1{ 11 };
    const SessionId ZONE2{ 12 };
    const CharacterId Y{ 1001 };
    const CharacterId W{ 1002 };
    const CharacterId Z{ 1003 };

    struct Note { CharacterId to; CharacterId who; LinkFriendChange change; bool online; };
    struct StatusRec { CharacterId to; LinkFriendWatchMode mode; std::vector<LinkFriendStatusRow> rows; };

    // 알림을 받아 적기만 한다 — 차례도 그대로(STATUS · NOTICE 를 한 줄로 · 내보내기 대기열이 이 차례로 보낸다)
    class CRecorder : public IFriendEvents
    {
    public:
        std::vector<StatusRec> statuses;
        std::vector<Note>      notes;
        std::vector<std::string> order;   // "S" · "N"

        void Clear() { statuses.clear(); notes.clear(); order.clear(); }
        int Count(LinkFriendChange c) const
        {
            return static_cast<int>(std::count_if(notes.begin(), notes.end(), [c](const Note& n) { return n.change == c; }));
        }
        int CountTo(CharacterId to) const
        {
            return static_cast<int>(std::count_if(notes.begin(), notes.end(), [to](const Note& n) { return n.to == to; }));
        }
        void Status(CharacterId to, LinkFriendWatchMode mode, const LinkFriendStatusRow* rows, int count) override
        {
            statuses.push_back({ to, mode, std::vector<LinkFriendStatusRow>(rows, rows + count) });
            order.push_back("S");
        }
        void Notice(CharacterId to, CharacterId who, LinkFriendChange change, bool online) override
        {
            notes.push_back({ to, who, change, online });
            order.push_back("N");
        }
    };

    struct Bench
    {
        CWorldPresence presence;
        CRecorder      events;
        CFriendWatch   watch{ presence, events };
        int64_t        now = 1000;

        Bench()
        {
            presence.Register(ZONE1, ZoneServerId{ 1 }, 100, "ws1");
            presence.Register(ZONE2, ZoneServerId{ 2 }, 100, "ws2");
        }
        void Enter(CharacterId id, SessionId zone = ZONE1)
        {
            LinkOnlineEntry e{};
            e.characterId = ToInt(id);
            presence.Enter(zone, e);
        }
        bool Leave(CharacterId id, SessionId zone = ZONE1)
        {
            if (!presence.Leave(zone, id))
                return false;
            watch.Offline(id);
            return true;
        }
        bool Send(CharacterId who, LinkFriendWatchMode mode, std::vector<int64_t> ids, SessionId zone = ZONE1, int32_t waitSec = 0)
        {
            return watch.OnWatch(zone, who, mode, waitSec, ids.data(), static_cast<int>(ids.size()), now);
        }
    };

    // U1 — (Y 가 W 를 추가 0/1) × (W 가 Y 를 추가 0/1) × (Y 접속 0/1). W 는 접속 중 · W 가 들어올 때(LOGIN)의 STATUS 값과 Y 가 들어올 때의 알림 수
    void TestConsentTable()
    {
        for (int yAddsW = 0; yAddsW <= 1; ++yAddsW)
            for (int wAddsY = 0; wAddsY <= 1; ++wAddsY)
                for (int yOnline = 0; yOnline <= 1; ++yOnline)
                {
                    Bench b;
                    const std::string tag = "Y→W " + std::to_string(yAddsW) + " · W→Y " + std::to_string(wAddsY) + " · Y 접속 " + std::to_string(yOnline);
                    if (yOnline)
                    {
                        b.Enter(Y);
                        if (yAddsW)
                            b.Send(Y, LinkFriendWatchMode::LOGIN, { ToInt(W) });
                    }
                    b.events.Clear();
                    // W 가 들어온다 — W 가 Y 를 추가했으면 Y 가 목록에 있다
                    b.Enter(W);
                    b.Send(W, LinkFriendWatchMode::LOGIN, wAddsY ? std::vector<int64_t>{ ToInt(Y) } : std::vector<int64_t>{});
                    const int wantOnline = (yAddsW && wAddsY && yOnline) ? 1 : 0;   // Visible(Y→W) = Online(Y) && Adds(Y, W) — 줄은 W 가 Y 를 추가했을 때만 있다
                    int gotOnline = -1;
                    if (!b.events.statuses.empty())
                    {
                        const auto& rows = b.events.statuses.back().rows;
                        const auto it = std::find_if(rows.begin(), rows.end(), [](const LinkFriendStatusRow& r) { return r.friendId == ToInt(Y); });
                        gotOnline = it == rows.end() ? 0 : it->online;
                    }
                    Check(b.events.statuses.size() == 1 && gotOnline == wantOnline,
                          "U1 " + tag + " — W 의 STATUS 한 장 · Y 접속 " + std::to_string(gotOnline) + " (기대 " + std::to_string(wantOnline) + ")");
                    // W 의 LOGIN 이 Y 에게 알림 — Y 접속 · Y 가 W 를 추가(지켜봄) · W 가 Y 를 추가(보여도 됨)
                    const int wantNotice = (yOnline && yAddsW && wAddsY) ? 1 : 0;
                    Check(b.events.CountTo(Y) == wantNotice && b.events.Count(LinkFriendChange::ONLINE) == wantNotice,
                          "U1 " + tag + " — W 가 들어오면 Y 에 ONLINE " + std::to_string(b.events.CountTo(Y)) + " (기대 " + std::to_string(wantNotice) + ")");
                    // W 가 나간다 — 같은 조건으로 OFFLINE
                    b.events.Clear();
                    b.Leave(W);
                    Check(b.events.Count(LinkFriendChange::OFFLINE) == wantNotice && b.events.notes.size() == static_cast<size_t>(wantNotice),
                          "U1 " + tag + " — W 가 나가면 Y 에 OFFLINE " + std::to_string(b.events.Count(LinkFriendChange::OFFLINE)) + " (기대 " + std::to_string(wantNotice) + ")");
                }
    }

    // U2 — 채널 이동 넷. 모두 Y 와 W 가 서로 추가 · W 는 존 1 에 있다. W 가 받는 ONLINE · OFFLINE 수를 본다
    void Mutual(Bench& b)
    {
        b.Enter(W);
        b.Send(W, LinkFriendWatchMode::LOGIN, { ToInt(Y) });
        b.Enter(Y);
        b.Send(Y, LinkFriendWatchMode::LOGIN, { ToInt(W) });
        b.events.Clear();
    }

    void TestChannelMove()
    {
        {   // 퇴장 먼저 — 3008 → 미룸 → 새 존 3007 + LOGIN → 알림 없이 REFRESH
            Bench b;
            Mutual(b);
            b.Send(Y, LinkFriendWatchMode::MOVING, {}, ZONE1, 120);
            b.Leave(Y, ZONE1);
            b.Enter(Y, ZONE2);
            b.Send(Y, LinkFriendWatchMode::LOGIN, { ToInt(W) }, ZONE2);
            Check(b.events.Count(LinkFriendChange::ONLINE) == 0 && b.events.Count(LinkFriendChange::OFFLINE) == 0 && b.events.Count(LinkFriendChange::REFRESH) == 1 && b.watch.Moving() == 0,
                  "U2 퇴장 먼저 — ONLINE " + std::to_string(b.events.Count(LinkFriendChange::ONLINE)) + " · OFFLINE " + std::to_string(b.events.Count(LinkFriendChange::OFFLINE)) +
                      " · REFRESH " + std::to_string(b.events.Count(LinkFriendChange::REFRESH)) + " (기대 0 · 0 · 1) · moving " + std::to_string(b.watch.Moving()) + " (기대 0)");
        }
        {   // 입장 먼저 — 새 존 3007 + LOGIN → 옛 존의 늦은 MOVING 은 stale · 3008 은 Leave 거짓
            Bench b;
            Mutual(b);
            b.Enter(Y, ZONE2);
            b.Send(Y, LinkFriendWatchMode::LOGIN, { ToInt(W) }, ZONE2);
            const bool moving = b.Send(Y, LinkFriendWatchMode::MOVING, {}, ZONE1, 120);
            const bool left = b.Leave(Y, ZONE1);
            Check(!moving && !left && b.watch.Stale() == 1 && b.events.Count(LinkFriendChange::ONLINE) == 0 && b.events.Count(LinkFriendChange::OFFLINE) == 0 && b.watch.Moving() == 0,
                  "U2 입장 먼저 — 늦은 MOVING 버림 · stale " + std::to_string(b.watch.Stale()) + " (기대 1) · ONLINE · OFFLINE " +
                      std::to_string(b.events.Count(LinkFriendChange::ONLINE) + b.events.Count(LinkFriendChange::OFFLINE)) + " (기대 0)");
        }
        {   // 시한 지남 · 없음 → OFFLINE 1
            Bench b;
            Mutual(b);
            b.Send(Y, LinkFriendWatchMode::MOVING, {}, ZONE1, 5);
            b.Leave(Y, ZONE1);
            b.watch.Tick(b.now + 4999);
            const int before = b.events.Count(LinkFriendChange::OFFLINE);
            b.watch.Tick(b.now + 5000);
            Check(before == 0 && b.events.Count(LinkFriendChange::OFFLINE) == 1 && b.watch.ExpiredOffline() == 1 && b.watch.Watchers() == 1,
                  "U2 시한 지남(없음) — 시한 전 OFFLINE " + std::to_string(before) + " · 뒤 " + std::to_string(b.events.Count(LinkFriendChange::OFFLINE)) +
                      " (기대 0 · 1) · expired{offline} " + std::to_string(b.watch.ExpiredOffline()) + " · 남은 watchers " + std::to_string(b.watch.Watchers()) + " (기대 1 = W)");
        }
        {   // 시한 지남 · 있음(새 존이 LOGIN 을 안 보냄) → 0
            Bench b;
            Mutual(b);
            b.Send(Y, LinkFriendWatchMode::MOVING, {}, ZONE1, 5);
            b.Leave(Y, ZONE1);
            b.Enter(Y, ZONE2);
            b.watch.Tick(b.now + 5000);
            Check(b.events.notes.empty() && b.watch.ExpiredPresent() == 1 && b.watch.Adds(Y, W),
                  "U2 시한 지남(있음) — 알림 " + std::to_string(b.events.notes.size()) + " (기대 0) · expired{present} " + std::to_string(b.watch.ExpiredPresent()) + " · 등록 그대로");
        }
    }

    // U3 — 월드가 다시 떴다: 등록이 빈 채로 RESYNC 가 온다 → ONLINE 0 · 짝에게 REFRESH
    void TestResync()
    {
        Bench b;
        b.Enter(W);
        b.Enter(Y);
        b.events.Clear();
        b.Send(W, LinkFriendWatchMode::RESYNC, { ToInt(Y) });
        b.Send(Y, LinkFriendWatchMode::RESYNC, { ToInt(W) });
        Check(b.events.Count(LinkFriendChange::ONLINE) == 0 && b.events.Count(LinkFriendChange::REFRESH) == 1 && b.events.statuses.size() == 2,
              "U3 RESYNC — ONLINE " + std::to_string(b.events.Count(LinkFriendChange::ONLINE)) + " · REFRESH " + std::to_string(b.events.Count(LinkFriendChange::REFRESH)) +
                  " · STATUS " + std::to_string(b.events.statuses.size()) + " (기대 0 · 1 · 2)");
        // 둘째 STATUS(Y)의 W 는 접속 1 — 먼저 붙은 W 의 STATUS 는 Y 를 0 으로 실었다(Y 의 등록 전)
        Check(b.events.statuses.size() == 2 && b.events.statuses[0].rows.size() == 1 && b.events.statuses[0].rows[0].online == 0 &&
                  b.events.statuses[1].rows.size() == 1 && b.events.statuses[1].rows[0].online == 1,
              "U3 RESYNC 차례 — 먼저 온 W 의 STATUS 는 Y 접속 0 · 뒤에 온 Y 의 STATUS 는 W 접속 1 · 그 뒤 W 에 REFRESH(Y 1) 가 바로잡는다");
    }

    // U4 — 늦은 WATCH: 그 사람의 지금 존이 아닌 곳 · 장부에 없는 사람
    void TestStale()
    {
        Bench b;
        b.Enter(Y, ZONE1);
        const bool wrongZone = b.Send(Y, LinkFriendWatchMode::ADD, { ToInt(W) }, ZONE2);
        const bool offline = b.Send(Z, LinkFriendWatchMode::LOGIN, { ToInt(W) }, ZONE1);
        const bool self = b.Send(Y, LinkFriendWatchMode::ADD, { ToInt(Y) }, ZONE1);
        Check(!wrongZone && !offline && !self && b.watch.Stale() == 3 && b.events.statuses.empty() && b.watch.Watchers() == 0,
              "U4 늦은 · 엉뚱한 WATCH 셋 버림 — stale " + std::to_string(b.watch.Stale()) + " (기대 3) · STATUS " + std::to_string(b.events.statuses.size()) + " (기대 0)");

        // 상한 — 50명을 넘는 ADD 는 버린다
        Bench c;
        c.Enter(Y);
        std::vector<int64_t> fifty;
        for (int i = 0; i < LINK_FRIEND_MAX; ++i)
            fifty.push_back(5000 + i);
        c.Send(Y, LinkFriendWatchMode::LOGIN, fifty);
        const bool over = c.Send(Y, LinkFriendWatchMode::ADD, { 9999 });
        Check(!over && c.watch.Links() == LINK_FRIEND_MAX && c.watch.Stale() == 1, "U4 51번째 ADD 버림 — links " + std::to_string(c.watch.Links()) + " (기대 50)");
    }

    // U5 — 추가 · 삭제의 알림과 차례(한 줄 FIFO): ADD → STATUS 뒤 짝에게 REFRESH(1) · REMOVE → 짝에게 REFRESH(0) · 남(나를 안 추가한 사람)에게는 0
    void TestAddRemoveOrder()
    {
        Bench b;
        b.Enter(W);
        b.Send(W, LinkFriendWatchMode::LOGIN, { ToInt(Y) });   // W 는 Y 를 추가해 둠
        b.Enter(Y);
        b.Enter(Z);
        b.Send(Z, LinkFriendWatchMode::LOGIN, {});             // Z 는 아무도 안 추가
        b.events.Clear();
        b.Send(Y, LinkFriendWatchMode::ADD, { ToInt(W) });     // Y 가 W 를 추가 — 이제 서로
        const bool addOk = b.events.order.size() == 2 && b.events.order[0] == "S" && b.events.order[1] == "N" &&
                           b.events.statuses[0].rows.size() == 1 && b.events.statuses[0].rows[0].online == 1 &&
                           b.events.notes[0].to == W && b.events.notes[0].change == LinkFriendChange::REFRESH && b.events.notes[0].online;
        Check(addOk, "U5 ADD — STATUS(W 접속 1) 뒤 W 에 REFRESH(Y 1) 한 장 · 차례 S N");
        b.events.Clear();
        b.Send(Y, LinkFriendWatchMode::ADD, { ToInt(Z) });     // Y 가 Z 를 추가 — Z 는 Y 를 안 추가
        Check(b.events.notes.empty() && b.events.statuses.size() == 1 && b.events.statuses[0].rows[0].online == 0,
              "U5 ADD(남) — Z 접속 0 · Z 에게 알림 0 (나를 추가하지 않은 사람에게는 어떤 패킷도 안 간다)");
        b.events.Clear();
        b.Send(Y, LinkFriendWatchMode::REMOVE, { ToInt(W) });
        Check(b.events.notes.size() == 1 && b.events.notes[0].to == W && b.events.notes[0].change == LinkFriendChange::REFRESH && !b.events.notes[0].online && b.events.statuses.empty(),
              "U5 REMOVE — W 에 REFRESH(Y 0) 한 장 · STATUS 0");
        b.events.Clear();
        b.Leave(Y);
        Check(b.events.notes.empty() && b.watch.Watchers() == 1,
              "U5 Y 나감 — W 에 OFFLINE 0 (Y 가 W 를 지웠다) · Z 에 0 · 남은 watchers " + std::to_string(b.watch.Watchers()) + " (기대 1 = W · 빈 목록인 Z 는 줄이 없다)");
    }
}

int main()
{
    TestConsentTable();
    TestChannelMove();
    TestResync();
    TestStale();
    TestAddRemoveOrder();
    return TestHelp::Finish("world_friend_test");
}
