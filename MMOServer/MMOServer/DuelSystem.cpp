#include "DuelSystem.h"

#if USE_DUEL

#include <cassert>
#include "Player.h"          // 생사 · 결투 상대 칸 · As<CPlayer>
#include "GameMonitor.h"     // 결투 카운터

CDuelSystem::CDuelSystem(CGameMonitor& gameMonitor, IDuelEvents& events)
    : _gameMonitor(gameMonitor)
    , _events(events)
{
}

// ==========================================================================
// 조회
// ==========================================================================
bool CDuelSystem::Busy(const CPlayer* p) const
{
    for (const PendingDuel& r : _requests)
    {
        if (r.from == p || r.to == p)
            return true;
    }
    return DuelIndexOf(p) != _duels.size();
}

size_t CDuelSystem::DuelIndexOf(const CPlayer* p) const
{
    for (size_t i = 0; i < _duels.size(); ++i)
    {
        if (_duels[i].a == p || _duels[i].b == p)
            return i;
    }
    return _duels.size();
}

void CDuelSystem::Fail(CPlayer* to, DuelFail why)
{
    _gameMonitor._duel._fails[static_cast<int>(why)].Inc();
    _events.OnDuelFail(to, why);
}

// ==========================================================================
// 신청 · 답
// ==========================================================================
void CDuelSystem::Request(CPlayer* me, CPlayer* target, uint64_t frame)
{
    // 확인 순서(결투 설계 3-2 2): DEAD → NO_TARGET → SELF → TARGET_DEAD → SELF_BUSY → TARGET_BUSY. 먼저 걸린 하나로 답한다
    if (me->_health.IsDead())             { Fail(me, DuelFail::DEAD);        return; }
    if (target == nullptr)                { Fail(me, DuelFail::NO_TARGET);   return; }
    if (target == me)                     { Fail(me, DuelFail::SELF);        return; }
    if (target->_health.IsDead())         { Fail(me, DuelFail::TARGET_DEAD); return; }
    if (Busy(me))                         { Fail(me, DuelFail::SELF_BUSY);   return; }
    if (Busy(target))                     { Fail(me, DuelFail::TARGET_BUSY); return; }

    PendingDuel r;
    r.id = _nextRequestId++;
    if (_nextRequestId == 0)
        _nextRequestId = 1;
    r.from        = me;
    r.to          = target;
    r.expireFrame = frame + ASK_TIMEOUT_FRAMES;
    _requests.push_back(r);
    _gameMonitor._duel._requests.Inc();
    _gameMonitor._duel._pending.Store(static_cast<int64_t>(_requests.size()));
    _events.OnDuelAsk(target, r.id, me, static_cast<uint32_t>(ASK_TIMEOUT_FRAMES * 1000 / FRAME_PER_SEC));
}

CDuelSystem::PendingDuel CDuelSystem::TakeRequest(size_t i, DuelEnd why, bool accepted)
{
    const PendingDuel r = _requests[i];
    _requests.erase(_requests.begin() + static_cast<std::ptrdiff_t>(i));
    if (!accepted)
        _gameMonitor._duel._requestsEnded[static_cast<int>(why)].Inc();
    _gameMonitor._duel._pending.Store(static_cast<int64_t>(_requests.size()));
    return r;
}

void CDuelSystem::Answer(CPlayer* me, uint32_t requestId, bool accept)
{
    size_t i = 0;
    for (; i < _requests.size(); ++i)
    {
        if (_requests[i].id == requestId && _requests[i].to == me)
            break;
    }
    if (i == _requests.size())
    {
        Fail(me, DuelFail::NO_REQUEST);
        return;
    }

    if (!accept)
    {
        const PendingDuel r = TakeRequest(i, DuelEnd::DECLINED, false);
        _events.OnDuelEnd(r.from, DuelEnd::DECLINED, me->_actorId);
        return;
    }

    // 수락 — 그새 쓰러졌을 수 있다. 나에게만 거절하고 신청은 남겨 둔다(틱이 DEAD 로 끝낸다 — 결투 설계 3-2 4)
    CPlayer* from = _requests[i].from;
    if (me->_health.IsDead())   { Fail(me, DuelFail::DEAD);        return; }
    if (from->_health.IsDead()) { Fail(me, DuelFail::TARGET_DEAD); return; }

    TakeRequest(i, DuelEnd::COUNT, true);
    // 신청 · 결투는 사람마다 하나라(Busy) 둘 다 다른 결투에 있을 수 없다
    assert(DuelIndexOf(from) == _duels.size() && DuelIndexOf(me) == _duels.size());
    from->_duelWith = me->_actorId;
    me->_duelWith   = from->_actorId;
    _duels.push_back(OpenDuel{ from, me });
    _gameMonitor._duel._opened.Inc();
    _gameMonitor._duel._active.Store(static_cast<int64_t>(_duels.size()));
    _events.OnDuelStart(from, me);
    _events.OnDuelStart(me, from);
}

// ==========================================================================
// 끝내기
// ==========================================================================
void CDuelSystem::EndDuel(size_t i, DuelEnd why, ActorId actorId, const CPlayer* skip)
{
    const OpenDuel d = _duels[i];
    _duels.erase(_duels.begin() + static_cast<std::ptrdiff_t>(i));
    // 결투 상대 칸을 먼저 지운다 — 이 뒤로 두 사람 사이의 타격은 보통 대인전이다(보호 시간 없음 · 결투 설계 3-2 11)
    d.a->_duelWith = NO_ACTOR;
    d.b->_duelWith = NO_ACTOR;
    _gameMonitor._duel._ended[static_cast<int>(why)].Inc();
    _gameMonitor._duel._active.Store(static_cast<int64_t>(_duels.size()));
    if (d.a != skip)
        _events.OnDuelEnd(d.a, why, actorId);
    if (d.b != skip)
        _events.OnDuelEnd(d.b, why, actorId);
}

void CDuelSystem::Defeated(CCharacter* winner, CCharacter* loser)
{
    // 부르는 쪽(ApplyHit)은 IsDuelPair 가 참일 때만 부른다 — 둘 다 사람이고 서로를 든다. 그래서 결투 목록에 반드시 있다
    CPlayer* lost = As<CPlayer>(loser);
    const size_t i = (lost != nullptr) ? DuelIndexOf(lost) : _duels.size();
    assert(i != _duels.size() && "바닥에서 멈췄는데 결투 목록에 없다 — _duelWith 와 목록이 어긋났다");
    if (i == _duels.size())
        return;
    assert((_duels[i].a == winner || _duels[i].b == winner) && "바닥 — 때린 쪽이 그 결투의 상대가 아니다");
    (void)winner;
    _gameMonitor._duel._floored.Inc();
    EndDuel(i, DuelEnd::DEFEATED, lost->_actorId, nullptr);
}

void CDuelSystem::Drop(CPlayer* player, DuelEnd why, bool skipSelf)
{
    for (size_t i = 0; i < _requests.size();)
    {
        const PendingDuel& r = _requests[i];
        if (r.from != player && r.to != player)
        {
            ++i;
            continue;
        }
        const PendingDuel taken = TakeRequest(i, why, false);
        if (taken.from == player)
        {
            _events.OnDuelAskEnd(taken.to, taken.id, why);              // 받은 사람 창을 닫는다
            if (!skipSelf)
                _events.OnDuelEnd(taken.from, why, player->_actorId);
        }
        else
        {
            _events.OnDuelEnd(taken.from, why, player->_actorId);       // 보낸 사람에게 — 받을 사람이 빠졌다
            if (!skipSelf)
                _events.OnDuelAskEnd(taken.to, taken.id, why);
        }
    }
    const size_t d = DuelIndexOf(player);
    if (d != _duels.size())
        EndDuel(d, why, player->_actorId, skipSelf ? player : nullptr);
}

void CDuelSystem::OnLeavingZone(CPlayer* player)
{
    Drop(player, DuelEnd::LEFT, false);
}

void CDuelSystem::Forget(CPlayer* player)
{
    Drop(player, DuelEnd::LEFT, true);
}

// ==========================================================================
// 틱 — 신청 시간 지남 · 쓰러짐(신청 · 결투)
// ==========================================================================
void CDuelSystem::Tick(uint64_t frame)
{
    if (_requests.empty() && _duels.empty())
        return;

    for (size_t i = 0; i < _requests.size();)
    {
        const PendingDuel& r = _requests[i];
        DuelEnd why = DuelEnd::COUNT;
        ActorId who = NO_ACTOR;
        if (r.from->_health.IsDead())      { why = DuelEnd::DEAD; who = r.from->_actorId; }
        else if (r.to->_health.IsDead())   { why = DuelEnd::DEAD; who = r.to->_actorId; }
        else if (frame >= r.expireFrame)   { why = DuelEnd::EXPIRED; }
        if (why == DuelEnd::COUNT)
        {
            ++i;
            continue;
        }
        const PendingDuel taken = TakeRequest(i, why, false);
        _events.OnDuelAskEnd(taken.to, taken.id, why);
        _events.OnDuelEnd(taken.from, why, who);
    }

    for (size_t i = 0; i < _duels.size();)
    {
        const OpenDuel& d = _duels[i];
        const CPlayer* dead = d.a->_health.IsDead() ? d.a
                            : d.b->_health.IsDead() ? d.b : nullptr;
        if (dead == nullptr)
        {
            ++i;
            continue;
        }
        EndDuel(i, DuelEnd::DEAD, dead->_actorId, nullptr);   // 지워졌다 — 같은 i 가 다음 결투다
    }
}

#endif // USE_DUEL
