#include "ChannelMoveFlow.h"
#include <unordered_set>
#include <MonsterManager.h>
#include <Monster.h>
#include <EntryHandler.h>
#include <Protocol/UpdateWire.h>
#include <Deployment/Rollout.h>

#if USE_DB_WORKER

#include <Common/ErrorLog.h>
#include <Protocol/Protocol.h>
#include <algorithm>

#include "CharacterStore.h"
#include "EnterGate.h"
#include "MapManager.h"
#include "PacketBuild.h"
#include "PacketRoutes.h"
#include "Player.h"
#include "PlayerPlacement.h"
#include "SerialBuffer.h"
#include "SessionHub.h"
#include "SightBroadcaster.h"
#if USE_TRADE
#include "TradeSystem.h"
#endif
#include "Zone.h"
#include "ZoneLink.h"

namespace
{
    // 내보낸 뒤 세션을 닫기까지 — 코어가 S2C_CHANNEL_MOVE 를 보낼 틈이다. 틱 하나(40ms)의 수십 배면 넉넉하다
    constexpr int64_t CLOSE_DELAY_MS = 1000;
    constexpr int64_t NOTICE_RETRY_MS = 2000;

    static_assert(CHANNEL_WS_ADDR_BYTES == LINK_WS_ADDR_BYTES, "웹 주소 칸 크기가 어긋났다");
    static_assert(sizeof(MSG_S2C_CHANNEL_MOVE::enterCode) == LINK_CODE_BYTES, "입장 번호 칸 크기가 어긋났다");

    // S2C_ZONE_CHANGE_FAIL 의 사유 번호(Protocol.h)
    uint8_t ReasonOf(ChannelMoveResult result)
    {
        static_assert(CHANNEL_MOVE_RESULT_COUNT == 11, "ChannelMoveResult 를 늘렸으면 아래 switch 에도 갈래를 넣을 것");
        switch (result)
        {
        case ChannelMoveResult::NOT_FOUND:   return 0;
        case ChannelMoveResult::FULL:        return 1;
        case ChannelMoveResult::SAME_ZONE:   return 2;
        case ChannelMoveResult::NOT_ALLOWED: return 3;
        case ChannelMoveResult::BUSY:        return 6;
        case ChannelMoveResult::DEAD:        return 7;
        case ChannelMoveResult::NOT_HERE:    return 8;
        case ChannelMoveResult::SAVE_FAILED: return 9;
        case ChannelMoveResult::TIMEOUT:     return 9;
        case ChannelMoveResult::ZONE_DOWN:   return 10;
        case ChannelMoveResult::OK:
        case ChannelMoveResult::COUNT:       break;
        }
        return 10;
    }
}

void CChannelMoveFlow::Configure(int zoneServerId, int channelBlock)
{
    _zoneServerId = zoneServerId;
    _channelBlock = channelBlock;
}

bool CChannelMoveFlow::RegisterRoutes(CPacketRoutes& routes)
{
    return routes.OnPlayer(UpdateWire::Reply, sizeof(UpdateWire::Ack),
                           [this](CPlayer* p, CSerialBuffer* m) { OnUpdateReply(p, m); }) &&
        routes.OnPlayer(MsgType::C2S_CHANNEL_MOVE_REQ, sizeof(MSG_C2S_CHANNEL_MOVE_REQ),
                           [this](CPlayer* p, CSerialBuffer* m) { RecvMoveReq(p, m); });
}

ChannelMoveResult CChannelMoveFlow::Check(const CPlayer* player, int32_t visibleNo, ChannelNumber::Place& out)
{
    if (_mapManager.FindFieldMap(CMapManager::GetMapIdFromZoneId(player->_zoneId)) == nullptr)
        return ChannelMoveResult::NOT_HERE;      // 방 맵 — 번호에 뜻이 없다
    if (player->_accountId == NO_ACCOUNT)
        return ChannelMoveResult::NOT_ALLOWED;   // 개발용 입장 — 입장 번호를 받을 계정이 없다
#if USE_COMBAT
    if (player->_health.IsDead())
        return ChannelMoveResult::DEAD;
#endif
#if USE_FRIEND
    // 원래 존이 친구 목록 변경을 확정한 뒤 새 존에서 목록을 읽는다.
    if (Rollout::Enabled() && player->_friends.op != CFriendBook::Op::IDLE)
        return ChannelMoveResult::BUSY;
#endif
    if (player->_dbFlight.paired)
        return ChannelMoveResult::BUSY;          // 거래는 끝났어도 짝 묶음이 확정 전이다
#if USE_MAIL
    if (player->_mailOp != CPlayer::MailOp::IDLE)
        return ChannelMoveResult::BUSY;          // 우편 동작 중 — 넘김이 저장 없이 나가도 우편 문장이 안 빠지게(mail-plan.md 7절 「맵 이동」). 거래를 끈 빌드도 여기서 막는다
#endif
#if USE_TRADE
    if (_tradeSystem.Busy(player))
        return ChannelMoveResult::BUSY;
#endif
    if (!ChannelNumber::FromVisible(visibleNo, _channelBlock, out))
        return ChannelMoveResult::NOT_FOUND;
    if (!Rollout::Accepts(out.zoneServerId, ToInt(player->_accountId))) return ChannelMoveResult::ZONE_DOWN;
    if (out.zoneServerId == _zoneServerId)
        return ChannelMoveResult::SAME_ZONE;     // 같은 존 서버 안은 C2S_ZONE_CHANGE 의 길이다
    return ChannelMoveResult::OK;
}

// 걷는 중이면 멈춘다 — 입력을 막으면 멈춤 패킷이 안 들어와, 저장한 자리와 달라진다
void CChannelMoveFlow::StopWalking(CPlayer* player)
{
    if (player->_moveState != MoveState::MOVING)
        return;
    player->_moveState = MoveState::IDLE;
    CZone* zone = _mapManager.GetZone(player->_zoneId);
    if (zone == nullptr)
        return;
    zone->UpdateSectorAndQueue(player);
    _sight.NotifyMoveStop(zone, player, false);
}

void CChannelMoveFlow::RecvMoveReq(CPlayer* player, CSerialBuffer* msg)
{
    if (Rollout::Enabled())
    {
        _placement.SendZoneChangeFail(player, ReasonOf(ChannelMoveResult::BUSY));
        return;
    }
    MSG_C2S_CHANNEL_MOVE_REQ req;
    if (msg->PeekData(reinterpret_cast<char*>(&req), sizeof(req)) != static_cast<int>(sizeof(req)))
        return;

    ChannelNumber::Place dest;
    const ChannelMoveResult reject = Check(player, req.visibleNo, dest);
    if (reject != ChannelMoveResult::OK)
    {
        Fail(player, reject);
        return;
    }

    StopWalking(player);
    BeginSave(player,dest);
}

void CChannelMoveFlow::BeginSave(CPlayer* player, ChannelNumber::Place dest)
{
    player->_moveOp = CPlayer::ChannelMoveOp::SAVING;
    player->_dbDirty = true;   // 서 있어 바뀐 값이 없어도 묶음이 생기게 — 회신이 있어야 다음으로 간다
    player->_dbFlight.handoffWanted = true;
    _store.RequestSave(player, SaveReason::HANDOFF);
    const auto now=CEnterGate::NowMs();
    _saving.push_back(Saving{ player->_sessionId, dest, now + _timeoutMs, now });
}

int CChannelMoveFlow::SaveDelayMs() const
{
    const auto now=CEnterGate::NowMs();
    int64_t delay=now-_lastSaveAt<1000 ? _lastSaveMs : 0;
    for (const auto& job:_saving)
        if (job.startedMs) delay=(std::max)(delay,now-job.startedMs);
    return static_cast<int>((std::min)(delay,int64_t{60000}));
}

void CChannelMoveFlow::OnSaved(CPlayer* player, bool ok)
{
    const SessionId sessionId = player->_sessionId;
    const auto it = std::find_if(_saving.begin(), _saving.end(), [&](const Saving& s) { return s.sessionId == sessionId; });
    if (it == _saving.end() || player->_moveOp != CPlayer::ChannelMoveOp::SAVING)
        return;
    const ChannelNumber::Place dest = it->dest;
    if (it->startedMs)
    {
        _lastSaveAt=CEnterGate::NowMs();
        _lastSaveMs=static_cast<int>((std::min)(_lastSaveAt-it->startedMs,int64_t{60000}));
    }
    _saving.erase(it);

    if (!ok)
    {
        if (Rollout::Enabled())
        {
            if (player->_dbFlight.fenced) Rollout::Trip();
            else _saving.push_back({sessionId,dest,CEnterGate::NowMs()+_timeoutMs});
            if (!player->_dbFlight.fenced) player->_dbFlight.handoffWanted = true;
            return;
        }
        Fail(player, ChannelMoveResult::SAVE_FAILED);
        return;
    }

    player->_moveOp = CPlayer::ChannelMoveOp::ASKING;
    const CharacterId characterId = player->_characterId;
    const uint64_t requestId = _requests.Begin(LinkRequestKind::Handoff, CEnterGate::NowMs(),
        [this, sessionId, characterId, dest](const void* reply) { OnAskDone(sessionId, characterId, dest, static_cast<const LINK_HANDOFF_ACK*>(reply)); });
    if (!_zoneLink.SendHandoff(requestId, characterId, player->_accountId, dest.zoneServerId, dest.channelIndex))
    {
        _requests.Cancel(requestId);
        Fail(player, ChannelMoveResult::ZONE_DOWN);
    }
}

void CChannelMoveFlow::OnCharacterDown()
{
    _requests.FailAll(LinkRequestKind::Handoff);
}

void CChannelMoveFlow::OnHandoffAck(const LINK_HANDOFF_ACK& ack, int64_t nowMs)
{
    _requests.Complete(ack.requestId, nowMs, &ack);   // 시한이 지난 뒤 온 답은 짝이 없어 버려진다. 번호는 목적지에서 만료로 사라진다
}

void CChannelMoveFlow::OnAskDone(SessionId sessionId, CharacterId characterId, ChannelNumber::Place dest, const LINK_HANDOFF_ACK* ack)
{
    CPlayer* player = _sessionHub.FindPlayer(sessionId);
    if (player == nullptr || player->_characterId != characterId || player->_moveOp != CPlayer::ChannelMoveOp::ASKING)
        return;   // 답이 오기 전에 나갔다

    if (ack == nullptr)
    {
        Fail(player, ChannelMoveResult::ZONE_DOWN);
        return;
    }

    switch (static_cast<LinkHandoffResult>(ack->result))
    {
    case LinkHandoffResult::Ok:
        SendMove(player, *ack);
        _gameMonitor._channelMove._result[static_cast<int>(ChannelMoveResult::OK)].Inc();
        SLOG_INFO("[CHANNEL] handoff character={} zone={} channel={}", characterId, dest.zoneServerId, dest.channelIndex);
        // 내보내기 직전 — 친구가 월드에 「옮겨 가는 중」을 알린다. 아래 떠나보내기의 퇴장 알림(3008)보다 같은 연결로 먼저 간다(친구 목록 설계 2-5)
        if (_onHandoff)
            _onHandoff(player, ack->ttlSec);
        _placement.HandOffGame(player);   // ★ 여기서 player 가 해제된다
        _closing.push_back(Closing{ sessionId, CEnterGate::NowMs() + CLOSE_DELAY_MS });
        return;
    case LinkHandoffResult::Full:
        Fail(player, ChannelMoveResult::FULL);
        return;
    case LinkHandoffResult::Down:
    case LinkHandoffResult::Unknown:
        Fail(player, ChannelMoveResult::ZONE_DOWN);
        return;
    }
    Fail(player, ChannelMoveResult::ZONE_DOWN);   // 모르는 값 — 와이어에서 온 값이라 switch 밖으로 나올 수 있다
}

void CChannelMoveFlow::Fail(CPlayer* player, ChannelMoveResult result)
{
    if (Rollout::Enabled() && player->_listIndex<0)
    {
        // 저장 확정 뒤 응답이 끊겨도 원본을 다시 조작하게 하지 않는다.
        player->_moveOp=CPlayer::ChannelMoveOp::SAVING;
        _saving.push_back({player->_sessionId,{Rollout::Current().target,0},CEnterGate::NowMs()+_timeoutMs});
        return;
    }
    player->_moveOp = CPlayer::ChannelMoveOp::IDLE;
    player->_dbFlight.handoffWanted = false;
    player->_dbFlight.handoffBundleNo = 0;
    _gameMonitor._channelMove._result[static_cast<int>(result)].Inc();
    _placement.SendZoneChangeFail(player, ReasonOf(result));
}

void CChannelMoveFlow::SendMove(CPlayer* player, const LINK_HANDOFF_ACK& ack)
{
    LINK_HANDOFF_ACK copy = ack;   // SetData 가 char* 를 받는다
    CSerialBuffer* buf = CSerialBuffer::Alloc();
    PacketBuild::BeginPacket(buf, MSG_S2C_CHANNEL_MOVE::TYPE);
    buf->SetData(copy.wsAddr, sizeof(copy.wsAddr));
    buf->SetData(copy.enterCode, sizeof(copy.enterCode));
    PacketBuild::FinalizePacket(buf);
    _sessionHub.SendPacket(player, buf);
}


void CChannelMoveFlow::SendUpdate(CPlayer* player, uint8_t kind)
{
    const auto& view = Rollout::Current();
    auto* buf = CSerialBuffer::Alloc();
    PacketBuild::BeginPacket(buf, UpdateWire::Notice);
    *buf << kind << view.announced << view.deadline << view.target;
    PacketBuild::FinalizePacket(buf);
    _sessionHub.SendPacket(player,buf);
}

void CChannelMoveFlow::OnUpdateReply(CPlayer* player, CSerialBuffer* msg)
{
    UpdateWire::Ack ack{};
    if (!Rollout::Enabled() || Rollout::Halted() ||
        msg->PeekData(reinterpret_cast<char*>(&ack),sizeof(ack))!=sizeof(ack)) return;
    const auto& v = Rollout::Current();
    if (!ack.wave || v.announced!=ack.wave) return;
    auto entry = _updates.find(player->_sessionId);
    if (entry==_updates.end() || entry->second.wave!=ack.wave) return;
    auto& step = entry->second;
    if (ack.kind==UpdateWire::NoticeOnly && v.source==_zoneServerId)
        step.acknowledged = true;
    if (ack.kind==UpdateWire::Arrival && v.target==_zoneServerId && step.arriving && !step.acknowledged)
    {
        Rollout::Confirm(player->_characterId,ack.wave,player->_ownerSeq);
        step.acknowledged = true;
        _confirming.emplace(player->_sessionId,player->_characterId);
    }
}

void CChannelMoveFlow::OnExit(CPlayer* player)
{
    _updates.erase(player->_sessionId);
    _confirming.erase(player->_sessionId);
}

void CChannelMoveFlow::TickUpdate()
{
    using namespace UpdateWire;
    const auto& v = Rollout::Current();
    const auto now = Rollout::Now();
    // 인수된 건은 DB의 도착 확인이 끝난 뒤에만 미완료 목록에서 빠진다.
    // 종료 명령과 같은 틱에 결과가 들어와도 조작 재개를 통지한다.
    for (auto it=_confirming.begin(); it!=_confirming.end();)
    {
        if (Rollout::Lookup(it->second).step!=Rollout::Absent) { ++it; continue; }
        auto* player=_sessionHub.FindPlayer(it->first);
        if (player && player->_characterId==it->second && player->_moveOp==CPlayer::ChannelMoveOp::ARRIVING)
        {
            player->_moveOp=CPlayer::ChannelMoveOp::IDLE;
            SendUpdate(player,Complete);
        }
        it=_confirming.erase(it);
    }
    if (v.phase!=Rollout::Moving && v.phase!=Rollout::Paused) { _blocked=0; return; }
    if (now < _nextScan) return;
    _nextScan = now+150;
    const int64_t left = v.deadline-now;
    const int reminder = (left<=10000)+(left<=60000)+(left<=300000)+(left<=600000);
    int budget = v.budget;
    _blocked = 0;
    std::unordered_set<CharacterId> protectedPlayers;
    std::unordered_set<int64_t> protectedGroups;
    const auto groupKey=[](const CPlayer* p)->int64_t
    {
#if USE_PARTY
        if (p->_partyId) return (static_cast<int64_t>(p->_partyId)<<32) | static_cast<uint32_t>(ToInt(p->_zoneId));
#endif
        return 0;
    };
    if (v.source==_zoneServerId && v.phase==Rollout::Moving)
    {
        std::vector<CharacterId> rights;
        _mapManager.ForEachZone([&](CZone* zone)
        {
            if (zone->IsIdle()) return;
            const bool room=_mapManager.IsRoomMap(zone->GetMapId());
            rights.clear();
#if USE_DROP
            zone->GetGroundItemManager().RewardOwners(rights,room);
#endif
#if USE_MONSTER
            if (left>0 && !room)
                for (auto* actor : zone->GetCharacters())
                    if (const auto* boss=As<CMonster>(actor); boss && !boss->_hitters.empty())
                        rights.insert(rights.end(),boss->_hitters.begin(),boss->_hitters.end());
#endif
            for (auto* actor : zone->GetCharacters())
                if (const auto* player=As<CPlayer>(actor); player &&
                    std::find(rights.begin(),rights.end(),player->_characterId)!=rights.end())
                {
                    protectedPlayers.insert(player->_characterId);
                    if (auto key=groupKey(player)) protectedGroups.insert(key);
                }
        });
    }
    _sessionHub.ForEachPlayer([&](CPlayer* p)
    {
        const bool destination = v.target==_zoneServerId;
        if (p->_moveOp!=(destination ? CPlayer::ChannelMoveOp::ARRIVING : CPlayer::ChannelMoveOp::IDLE)) return;
        const auto record = Rollout::Lookup(p->_characterId);
        if (destination && (record.step!=Rollout::Claimed || record.wave!=v.announced)) return;
        auto& u = _updates[p->_sessionId];
        if (u.wave!=v.announced) { u={}; u.wave=v.announced; u.seen=now; }
        if (v.target==_zoneServerId)
        {
            if (!u.acknowledged && now>=u.retry)
            {
                u.arriving=true;
                SendUpdate(p,Arrival);
                u.retry=now+1000;
            }
            return;
        }
        if (u.revision!=v.revision || u.reminder!=reminder || (!u.acknowledged && now>=u.retry))
        {
            SendUpdate(p,v.phase==Rollout::Paused ? Hold : NoticeOnly);
            u.revision=v.revision;
            u.reminder=reminder;
            u.retry=now+NOTICE_RETRY_MS;
        }
        if (v.phase!=Rollout::Moving) return;
#if USE_TRADE
        if (now-u.seen>=3000 && _tradeSystem.Busy(p)) _tradeSystem.CancelUnconfirmed(p);
#endif
        auto* from=_mapManager.GetZone(p->_zoneId);
        if (!from) return;
        // 이번 순번에서 다른 사람의 저장을 기다려도 보호 인원은 계속 집계한다.
        const bool room=_mapManager.IsRoomMap(from->GetMapId());
        bool roomWaiting=room && left>0;
#if USE_MONSTER
        if (roomWaiting) roomWaiting=!from->GetMonsterManager().Cleared();
#endif
        if (roomWaiting || protectedPlayers.count(p->_characterId) || protectedGroups.count(groupKey(p)))
        {
            ++_blocked;
            return;
        }
        // 마감 후에도 공지 응답이 없으면 한 번의 재통지 간격까지 기다린다.
        // 출발 시각만 제한한다. 저장 확정, 인수, 도착 응답은 생략하지 않는다.
        if (!u.acknowledged && left > -NOTICE_RETRY_MS) return;
        if (now-u.seen<3000 || budget<=0 || static_cast<int>(_saving.size())>=v.budget || !Rollout::Accepts(v.target)) return;
        if (room)
        {
            if (!_entry || !_entry->ExitUpdateRoom(p,from)) ++_blocked;
            return;
        }
        ChannelNumber::Place dest;
        if (Check(p,ChannelNumber::ToVisible(v.target,_channelBlock,0),dest)!=ChannelMoveResult::OK ||
            p->_dbFlight.bundleNo || p->_dbFlight.fenced || p->_dbFlight.retryListed)
        {
            ++_blocked;
            return;
        }
        if (record.step==Rollout::Absent)
        {
            if (now>=u.requestAt)
            {
                Rollout::Reserve(p->_characterId,p->_accountId,p->_ownerSeq);
                u.requestAt=now+1000;
                --budget;
            }
            return;
        }
        if (record.step!=Rollout::Reserved || record.wave!=v.announced || record.dst!=v.target) return;
        auto* zone = _mapManager.GetZone(p->_zoneId);
        if (!zone) return;
        --budget;
        SendUpdate(p,Freeze);
        StopWalking(p);
        _placement.RemoveFromZone(zone,p);
        BeginSave(p,dest);
    });
}

void CChannelMoveFlow::Emergency()
{
    _sessionHub.ForEachPlayer([this](CPlayer* p) { SendUpdate(p, UpdateWire::Maintenance); });
}

void CChannelMoveFlow::Tick(int64_t nowMs)
{
    if (Rollout::Enabled()) TickUpdate();
    for (size_t i = 0; i < _saving.size();)
    {
        if (nowMs < _saving[i].deadlineMs)
        {
            ++i;
            continue;
        }
        CPlayer* player = _sessionHub.FindPlayer(_saving[i].sessionId);
        if (Rollout::Enabled() && player && player->_moveOp == CPlayer::ChannelMoveOp::SAVING)
        {
            _saving[i].deadlineMs=nowMs+_timeoutMs;
            if (!player->_dbFlight.bundleNo && Rollout::Lookup(player->_characterId).step==Rollout::Saved)
                OnSaved(player,true);
            else ++i;
            continue;
        }
        if (player != nullptr && player->_moveOp == CPlayer::ChannelMoveOp::SAVING)
            Fail(player, ChannelMoveResult::TIMEOUT);
        _saving[i] = _saving.back();
        _saving.pop_back();
    }

    for (size_t i = 0; i < _closing.size();)
    {
        if (nowMs < _closing[i].dueMs)
        {
            ++i;
            continue;
        }
        _sessionHub.RequestDisconnect(_closing[i].sessionId);
        _closing[i] = _closing.back();
        _closing.pop_back();
    }
}

#endif // USE_DB_WORKER
