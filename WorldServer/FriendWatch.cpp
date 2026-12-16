#include "FriendWatch.h"

#include <algorithm>

namespace
{
    void Add(std::atomic<int64_t>& value) { value.fetch_add(1, std::memory_order_relaxed); }
}

bool CFriendWatch::Adds(CharacterId x, CharacterId z) const
{
    const auto it = _watch.find(ToInt(x));
    return it != _watch.end() && std::binary_search(it->second.begin(), it->second.end(), ToInt(z));
}

void CFriendWatch::EraseWatch(std::unordered_map<int64_t, std::vector<int64_t>>::iterator it)
{
    _links -= static_cast<int64_t>(it->second.size());
    _watch.erase(it);
}

void CFriendWatch::SetWatch(CharacterId who, const int64_t* ids, int count)
{
    std::vector<int64_t> list;
    list.reserve(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i)
    {
        if (ids[i] != ToInt(who) && ids[i] != 0)   // 자기 자신 · 0 은 워커가 안 쓰지만 와이어 값이라 한 번 더 거른다
            list.push_back(ids[i]);
    }
    std::sort(list.begin(), list.end());
    list.erase(std::unique(list.begin(), list.end()), list.end());
    if (list.size() > static_cast<size_t>(LINK_FRIEND_MAX))
        list.resize(static_cast<size_t>(LINK_FRIEND_MAX));   // 받는 쪽이 count ≤ 상한을 이미 봤다 — 닿지 않는다

    const auto it = _watch.find(ToInt(who));
    if (it != _watch.end())
        EraseWatch(it);
    if (list.empty())
        return;   // 빈 목록은 줄째 두지 않는다 — Adds 가 「줄 없음」으로 답한다
    _links += static_cast<int64_t>(list.size());
    _watch.emplace(ToInt(who), std::move(list));
}

bool CFriendWatch::OnWatch(SessionId zone, CharacterId who, LinkFriendWatchMode mode, int32_t waitSec, const int64_t* ids, int count, int64_t nowMs)
{
    // 보낸 존이 그 사람의 지금 존이어야 한다 — 옮겨 간 사람의 옛 존이 늦게 보낸 것(입장이 먼저 온 채널 이동의 MOVING)은 버린다
    const CWorldPresence::Person* person = _presence.Find(who);
    if (person == nullptr || person->zoneSession != zone)
    {
        Add(_stale);
        return false;
    }

    static_assert(static_cast<int>(LinkFriendWatchMode::COUNT) == 5, "LinkFriendWatchMode 를 늘렸으면 아래 switch 에도 갈래를 넣을 것");
    switch (mode)
    {
    case LinkFriendWatchMode::LOGIN:
    case LinkFriendWatchMode::RESYNC:
    {
        // 이미 아는 사람의 LOGIN = 채널 이동(옛 존의 등록이 남았거나 MOVING 중) → 조용히. RESYNC(월드와 다시 붙음)는 늘 조용히
        const bool known = _watch.count(ToInt(who)) != 0 || _moving.count(ToInt(who)) != 0;
        _moving.erase(ToInt(who));
        const bool alert = (mode == LinkFriendWatchMode::LOGIN) && !known;
        SetWatch(who, ids, count);

        _rows.clear();
        const auto it = _watch.find(ToInt(who));
        if (it != _watch.end())
        {
            for (const int64_t f : it->second)
                _rows.push_back(LinkFriendStatusRow{ f, static_cast<uint8_t>(Visible(CharacterId{ f }, who) ? 1 : 0) });
        }
        _events.Status(who, mode, _rows.data(), static_cast<int>(_rows.size()));

        // 이제 who 가 보이는 사람 — who 를 추가했고(지켜봄) who 도 추가한(보여도 됨) 접속 중인 친구
        if (it != _watch.end())
        {
            for (const int64_t f : it->second)
            {
                const CharacterId friendId{ f };
                if (Online(friendId) && Adds(friendId, who))
                    _events.Notice(friendId, who, alert ? LinkFriendChange::ONLINE : LinkFriendChange::REFRESH, true);
            }
        }
        return true;
    }

    case LinkFriendWatchMode::ADD:
    {
        if (count != 1 || ids[0] == ToInt(who) || ids[0] == 0)
        {
            Add(_stale);
            return false;
        }
        const CharacterId friendId{ ids[0] };
        auto it = _watch.find(ToInt(who));
        if (it == _watch.end())
            it = _watch.emplace(ToInt(who), std::vector<int64_t>{}).first;
        std::vector<int64_t>& list = it->second;
        const auto at = std::lower_bound(list.begin(), list.end(), ids[0]);
        if (at == list.end() || *at != ids[0])
        {
            if (list.size() >= static_cast<size_t>(LINK_FRIEND_MAX))
            {
                // 존이 50명을 먼저 막는다(FULL) — 닿으면 존과 월드의 목록이 어긋난 것. 버리고 다음 RESYNC · LOGIN 이 덮는다
                Add(_stale);
                return false;
            }
            list.insert(at, ids[0]);
            ++_links;
        }
        const LinkFriendStatusRow row{ ids[0], static_cast<uint8_t>(Visible(friendId, who) ? 1 : 0) };
        _events.Status(who, mode, &row, 1);
        // 그 친구도 나를 추가해 둔 상태면 — 이제 나를 볼 수 있다(알림 줄 없이)
        if (Online(friendId) && Adds(friendId, who))
            _events.Notice(friendId, who, LinkFriendChange::REFRESH, true);
        return true;
    }

    case LinkFriendWatchMode::REMOVE:
    {
        if (count != 1)
        {
            Add(_stale);
            return false;
        }
        const CharacterId friendId{ ids[0] };
        const auto it = _watch.find(ToInt(who));
        if (it != _watch.end())
        {
            std::vector<int64_t>& list = it->second;
            const auto at = std::lower_bound(list.begin(), list.end(), ids[0]);
            if (at != list.end() && *at == ids[0])
            {
                list.erase(at);
                --_links;
            }
            if (list.empty())
                _watch.erase(it);
        }
        // 그 친구가 나를 추가해 둔 상태면 — 이제 나를 못 본다(나감 알림 줄이 아니다)
        if (Online(friendId) && Adds(friendId, who))
            _events.Notice(friendId, who, LinkFriendChange::REFRESH, false);
        return true;
    }

    case LinkFriendWatchMode::MOVING:
    {
        const int32_t sec = std::clamp<int32_t>(waitSec, MOVING_MIN_SEC, MOVING_MAX_SEC);
        _moving[ToInt(who)] = nowMs + int64_t{ sec } * 1000;
        return true;
    }

    case LinkFriendWatchMode::COUNT:
        break;   // 값이 아니라 개수 표시
    }
    Add(_stale);   // 모르는 값 — 와이어에서 온 값이라 switch 밖으로 나올 수 있다
    return false;
}

void CFriendWatch::Offline(CharacterId who)
{
    if (_moving.count(ToInt(who)) != 0)
        return;   // 옮겨 가는 중 — 새 존의 LOGIN 이나 시한(Tick)이 정한다
    Goodbye(who);
}

void CFriendWatch::Goodbye(CharacterId who)
{
    const auto it = _watch.find(ToInt(who));
    if (it == _watch.end())
        return;
    // 나를 추가한(지켜보던) 친구 중 내가 추가해 둔(보여도 되는) 사람에게만 — who 는 이미 장부에서 빠졌다
    for (const int64_t f : it->second)
    {
        const CharacterId friendId{ f };
        if (Online(friendId) && Adds(friendId, who))
            _events.Notice(friendId, who, LinkFriendChange::OFFLINE, false);
    }
    EraseWatch(it);   // 받이(Notice)는 대기열에 넣기만 한다 — 표를 안 바꿔 반복자가 그대로다
}

void CFriendWatch::Tick(int64_t nowMs)
{
    if (_moving.empty())
        return;
    std::vector<int64_t> due;
    for (const auto& [id, deadline] : _moving)
    {
        if (deadline <= nowMs)
            due.push_back(id);
    }
    for (const int64_t id : due)
    {
        _moving.erase(id);
        const CharacterId who{ id };
        if (Online(who))
        {
            Add(_expiredPresent);   // 새 존에 들어왔는데 LOGIN 이 안 왔다(목록이 비었거나 월드 끊김 사이) — 등록은 그대로 둔다
            continue;
        }
        Add(_expiredOffline);
        Goodbye(who);
    }
}
