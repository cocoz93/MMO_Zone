#include "SelectFlow.h"
#include <Deployment/Rollout.h>

#include <Common/ErrorLog.h>
#include <Db/DbPipeline.h>
#include <Identity/SecureRandom.h>
#include <Link/LinkPeers.h>
#include <Link/LinkRequests.h>
#include <Lobby/LobbyLoop.h>
#include <Lobby/PacketSend.h>
#include <algorithm>
#include <cstring>

#include "CharSessionTable.h"
#include "CharacterMetrics.h"

static_assert(CHAR_WS_ADDR_BYTES == LINK_WS_ADDR_BYTES, "존 서버 주소 칸 크기가 어긋났다");
static_assert(CHAR_CODE_BYTES == SecureRandom::CODE_WIRE_BYTES, "입장 번호 칸 크기가 어긋났다");

CSelectFlow::CSelectFlow(CIOCPServer& network, CMonitorManager& monitor, CDbPipeline& db, CCharSessionTable& sessions, CZoneDirectory& zones,
                         CLinkPeers& peers, CLinkRequests& requests, CCharacterMetrics& metrics)
    : _network(network), _monitor(monitor), _db(db), _sessions(sessions), _zones(zones), _peers(peers), _requests(requests), _metrics(metrics)
{
}

void CSelectFlow::OnSelect(SessionId sessionId, CSerialBuffer* msg)
{
    C2S_CHAR_SELECT request;
    if (!PacketSend::Read(msg, request))
    {
        _monitor._packetErrors.Inc();
        return;
    }
    if (!_sessions.BeginRequest(sessionId))
    {
        Reply(sessionId, CharSelectResult::BUSY, nullptr);
        return;
    }

    Pending p;
    p.sessionId = sessionId;
    p.accountId = _sessions.Find(sessionId)->account;
    p.characterId = CharacterId{ request.characterId };
    p.retryUntil = CLobbyLoop::NowMs() + 3000;
    Check(std::move(p));
}

void CSelectFlow::Check(Pending p)
{
    const auto sessionId = p.sessionId;
    const auto accountId = p.accountId;
    const auto characterId = p.characterId;
    const bool queued = _db.Run<CCharacterDb::SelectChecked>(ToInt(accountId), CCharacterDb::OP_SELECT,
        [accountId, characterId](CDbConnection& conn) { return CCharacterDb::CheckSelect(conn, accountId, characterId); },
        [this, p](CCharacterDb::SelectChecked& checked) { OnChecked(p, checked); });
    if (!queued)
    {
        _sessions.EndRequest(sessionId);
        Reply(sessionId, CharSelectResult::BUSY, nullptr);
    }
}

void CSelectFlow::OnChecked(Pending p, const CCharacterDb::SelectChecked& checked)
{
    const auto sessionId = p.sessionId;
    const auto accountId = p.accountId;
    const auto characterId = p.characterId;
    if (!CanReply(sessionId))
    {
        _sessions.EndRequest(sessionId);
        return;   // 웹이 먼저 나갔다 — 번호를 만들 일이 없다
    }
    if (checked.result != CharSelectResult::OK)
    {
        _sessions.EndRequest(sessionId);
        Reply(sessionId, checked.result, nullptr);
        return;
    }

    // 새로고침 후 다시 인증한 본인이 같은 캐릭터를 고른 경우만 인계를 잇는다.
    // 기존 키로 재시도하는 요청과 같은 발급 순서 및 시한을 공유한다.
    if (checked.recoveryWave && !Rollout::Halted())
    {
        const auto move = Rollout::Lookup(characterId);
        const auto now = CLobbyLoop::NowMs();
        auto it = _recovery.find(characterId);
        if (move.recoverable && move.wave==checked.recoveryWave && it!=_recovery.end() &&
            it->second.account==accountId && now>=it->second.next)
        {
            it->second.requester=sessionId;
            it->second.next=now+1500;
            p.reauthenticated=true;
            SendRecovery(std::move(p),move.wave,move.dst,false);
            return;
        }
    }

    // 중복 판정 — 같은 캐릭터인지 다른 캐릭터인지는 가리지 않는다(한 계정 한 번에 한 캐릭터). 앞 접속의 퇴장이 닿으면 다음 고르기는 통과한다
    const std::vector<SessionId> holders = _zones.FindAccountZones(accountId, CLobbyLoop::NowMs());
    if (Rollout::Enabled() && (Rollout::Halted() || checked.held || !holders.empty()))
    {
        if (!Rollout::Halted() && CLobbyLoop::NowMs() < p.retryUntil)
            _checking.push_back(std::move(p));
        else
        {
            _sessions.EndRequest(sessionId);
            Reply(sessionId, CharSelectResult::BUSY, nullptr);
        }
        return;
    }
    if (!holders.empty())
    {
        LINK_ZONE_KICK_ACCOUNT kick{};
        kick.accountId = ToInt(accountId);
        for (const SessionId holder : holders)
            _peers.Send(holder, kick);
        _zones.EraseEnteringAccount(accountId);

        SLOG_INFO("[Select] 중복 로그인 — 앞 접속을 내보냄 (account={}, zones={})", ToInt(accountId), holders.size());
        _sessions.EndRequest(sessionId);
        Reply(sessionId, CharSelectResult::DUPLICATE_LOGIN, nullptr);
        return;
    }

    Pending pending;
    pending.sessionId = sessionId;
    pending.accountId = accountId;
    pending.characterId = characterId;
    pending.ownerZone = checked.ownerZone;
    pending.candidates = _zones.Candidates(checked.ownerZone, accountId);
    pending.retryUntil = CLobbyLoop::NowMs() + 3000;
    SecureRandom::MakeCode(pending.enterCode);
    SendNextNotice(std::move(pending));
}

void CSelectFlow::SendNextNotice(Pending pending)
{
    while (pending.next < pending.candidates.size())
    {
        const CZoneDirectory::Zone zone = pending.candidates[pending.next++];
        if (!_zones.IsRegistered(zone.session) || !Rollout::Accepts(ToInt(zone.id), ToInt(pending.accountId)))
            continue;   // 앞 후보의 답을 기다리는 사이 내려갔다

        pending.zoneSession = zone.session;
        pending.zoneId = zone.id;
        pending.zoneWsAddr = zone.wsAddr;

        LINK_ENTER_NOTICE_REQ notice{};
        notice.characterId = ToInt(pending.characterId);
        notice.accountId = ToInt(pending.accountId);
        std::memcpy(notice.enterCode, pending.enterCode, sizeof(notice.enterCode));
        notice.targetChannelIndex = -1;   // 일반 입장 — 존 서버가 자동 배정한다

        notice.requestId = _requests.Begin(LinkRequestKind::EnterNotice, CLobbyLoop::NowMs(),
            [this, pending](const void* reply) { OnNoticeReply(pending, static_cast<const LINK_ENTER_NOTICE_ACK*>(reply)); }, zone.session);
        if (_peers.Send(zone.session, notice))
            return;
        _requests.Cancel(notice.requestId);
    }

    if (Rollout::Enabled() && !Rollout::Halted() && !pending.sawFull && CLobbyLoop::NowMs() < pending.retryUntil)
    {
        _waiting.push_back(std::move(pending));
        return;
    }
    _sessions.EndRequest(pending.sessionId);
    Reply(pending.sessionId, pending.sawFull ? CharSelectResult::ZONE_FULL : CharSelectResult::ZONE_DOWN, nullptr);
}

void CSelectFlow::OnNoticeReply(Pending pending, const LINK_ENTER_NOTICE_ACK* ack)
{
    if (!CanReply(pending.sessionId))
    {
        _sessions.EndRequest(pending.sessionId);
        return;   // 받을 웹이 없다 — 번호를 아는 쪽이 없으므로 장부에 안 적는다. 존 서버 명단의 번호는 만료로 사라진다
    }

    if (ack == nullptr)
    {
        _sessions.EndRequest(pending.sessionId);
        Reply(pending.sessionId, CharSelectResult::ZONE_DOWN, nullptr);
        return;
    }

    switch (static_cast<EnterNoticeResult>(ack->result))
    {
    case EnterNoticeResult::Ok:
    {
        _sessions.EndRequest(pending.sessionId);
        const int64_t expireMs = CLobbyLoop::NowMs() + int64_t{ ack->ttlSec } * 1000;
        _zones.AddEntering(pending.zoneSession, pending.characterId, pending.accountId, expireMs);
        if (pending.zoneId != pending.ownerZone)
            _zones.NoteRotated(pending.zoneId);
        Reply(pending.sessionId, CharSelectResult::OK, &pending);
        return;
    }
    case EnterNoticeResult::Draining:
        SendNextNotice(std::move(pending));
        return;
    case EnterNoticeResult::Full:
        pending.sawFull = true;
        SendNextNotice(std::move(pending));   // 존 서버는 찼을 때 번호를 안 적었다 — 같은 번호를 다음 후보에 쓴다
        return;
    }

    _monitor._packetErrors.Inc();   // 모르는 값 — 와이어에서 온 값이라 switch 밖으로 나올 수 있다
    _sessions.EndRequest(pending.sessionId);
    Reply(pending.sessionId, CharSelectResult::ZONE_DOWN, nullptr);
}

void CSelectFlow::OnRecover(SessionId sessionId, CSerialBuffer* msg)
{
    C2S_CHAR_RECOVER request{};
    if (!Rollout::Enabled() || Rollout::Halted() || !PacketSend::Read(msg,request)
        || !_sessions.BeginLogin(sessionId)) return;
    const CharacterId id{request.characterId};
    auto it=_recovery.find(id);
    const auto move=Rollout::Lookup(id);
    const auto now=CLobbyLoop::NowMs();
    if (it==_recovery.end() || std::memcmp(request.key,it->second.key,CHAR_CODE_BYTES)!=0 ||
        now<it->second.next || request.wave==0 || request.wave!=Rollout::ForAccount(ToInt(it->second.account)).announced)
    {
        Reply(sessionId,CharSelectResult::BUSY,nullptr);
        return;
    }
    Pending p;
    p.sessionId=sessionId;
    p.characterId=id;
    p.accountId=it->second.account;
    const int64_t wave=request.wave;
    if (move.step!=Rollout::Absent && (!move.recoverable || move.wave!=wave))
    {
        Reply(sessionId,CharSelectResult::BUSY,nullptr);
        return;
    }
    it->second.next=now+1500;
    it->second.requester=sessionId;
    if (move.step!=Rollout::Absent)
    {
        SendRecovery(std::move(p),wave,move.dst,false);
        return;
    }

    // 미완료 목록에 없다는 사실만으로는 복구 입장권을 발급할 수 없다.
    const bool queued=_db.Run<int>(ToInt(p.accountId),CCharacterDb::OP_SELECT,
        [id,account=p.accountId,wave](CDbConnection& conn) {
            return Rollout::CompletedDestination(conn.Handle(),ToInt(id),ToInt(account),wave);
        },
        [this,p,wave](int& destination) { SendRecovery(p,wave,destination,true); });
    if (!queued) Reply(sessionId,CharSelectResult::BUSY,nullptr);
}

void CSelectFlow::ReplyRecovery(const Pending& p, CharSelectResult result)
{
    if (p.reauthenticated)
    {
        _sessions.EndRequest(p.sessionId);
        if (!CanReply(p.sessionId)) return;
    }
    Reply(p.sessionId,result,result==CharSelectResult::OK ? &p : nullptr);
}

void CSelectFlow::SendRecovery(Pending p, int64_t wave, int destination, bool confirmed)
{
    const auto sessionId=p.sessionId;
    const auto it=_recovery.find(p.characterId);
    if (!_sessions.Find(sessionId)) return;
    if (it==_recovery.end() || it->second.requester!=sessionId || destination<=0 ||
        wave!=Rollout::ForAccount(ToInt(p.accountId)).announced || !Rollout::Accepts(destination,ToInt(p.accountId)))
    {
        ReplyRecovery(p,CharSelectResult::BUSY);
        return;
    }
    const auto* zone=_zones.FindById(ZoneServerId{destination});
    if (!zone) { ReplyRecovery(p,CharSelectResult::ZONE_DOWN); return; }
    p.zoneSession=zone->session;
    p.zoneWsAddr=zone->wsAddr;
    if (!SecureRandom::MakeCode(p.enterCode)) { ReplyRecovery(p,CharSelectResult::BUSY); return; }
    const auto now=CLobbyLoop::NowMs();
    LINK_ENTER_NOTICE_REQ notice{};
    notice.accountId=ToInt(p.accountId);
    notice.characterId=ToInt(p.characterId);
    notice.targetChannelIndex=0;
    std::memcpy(notice.enterCode,p.enterCode,CHAR_CODE_BYTES);
    notice.requestId=_requests.Begin(LinkRequestKind::EnterNotice,now,[this,p,wave,destination,confirmed](const void* data)
    {
        const auto* ack=static_cast<const LINK_ENTER_NOTICE_ACK*>(data);
        const auto current=Rollout::Lookup(p.characterId);
        const auto recovery=_recovery.find(p.characterId);
        if ((p.reauthenticated && !CanReply(p.sessionId)) || !ack || ack->result!=static_cast<uint8_t>(EnterNoticeResult::Ok) ||
            recovery==_recovery.end() || recovery->second.requester!=p.sessionId ||
            (!confirmed && (!current.recoverable || current.wave!=wave)) ||
            wave!=Rollout::ForAccount(ToInt(p.accountId)).announced || !Rollout::Accepts(destination,ToInt(p.accountId)))
        {
            ReplyRecovery(p,CharSelectResult::BUSY);
            return;
        }
        _zones.AddEntering(p.zoneSession,p.characterId,p.accountId,CLobbyLoop::NowMs()+int64_t{ack->ttlSec}*1000);
        if (!_sessions.Find(p.sessionId)) return;
        if (confirmed)
        {
            S2C_CHAR_RESUME_DONE done{};
            done.wave=wave;
            PacketSend::Send(_network,_monitor,p.sessionId,done);
        }
        ReplyRecovery(p,CharSelectResult::OK);
    },p.zoneSession);
    if (!_peers.Send(p.zoneSession,notice))
    {
        _requests.Cancel(notice.requestId);
        ReplyRecovery(p,CharSelectResult::ZONE_DOWN);
    }
}

void CSelectFlow::Tick(int64_t nowMs)
{
    if (!_recovery.empty() && nowMs>=_nextSweep)
    {
        _nextSweep=nowMs+10000;
        for (auto it=_recovery.begin();it!=_recovery.end();)
        {
            if (_zones.IsInGame(it->first,nowMs) || Rollout::Lookup(it->first).step!=Rollout::Absent)
                it->second.expires=nowMs+180000;
            if (it->second.expires<nowMs) it=_recovery.erase(it);
            else ++it;
        }
    }
    if ((_waiting.empty() && _checking.empty()) || nowMs < _retryAt) return;
    _retryAt = nowMs + 50;
    auto checking = std::move(_checking);
    _checking.clear();
    for (auto& p : checking) if (CanReply(p.sessionId)) Check(std::move(p));
    auto waiting = std::move(_waiting);
    _waiting.clear();
    for (auto& p : waiting)
    {
        if (!CanReply(p.sessionId)) continue;
        p.next = 0;
        p.candidates = _zones.Candidates(p.ownerZone, p.accountId);
        SendNextNotice(std::move(p));
    }
}

bool CSelectFlow::CanReply(SessionId sessionId)
{
    const CCharSessionTable::Entry* entry = _sessions.Find(sessionId);
    return entry != nullptr && entry->stage == CCharSessionTable::Stage::LoggedIn;
}

void CSelectFlow::Reply(SessionId sessionId, CharSelectResult result, const Pending* granted)
{
    S2C_CHAR_SELECT reply{};
    reply.result = static_cast<uint8_t>(result);
    if (granted != nullptr)
    {
        if (Rollout::Enabled() && CanReply(sessionId))
        {
            S2C_CHAR_RECOVERY key{};
            key.characterId=ToInt(granted->characterId);
            if (!SecureRandom::MakeCode(key.key)) { Reply(sessionId,CharSelectResult::BUSY,nullptr); return; }
            auto& info=_recovery[granted->characterId];
            info.account=granted->accountId;
            info.expires=CLobbyLoop::NowMs()+180000;
            info.next=0;
            info.requester=NO_SESSION;
            std::memcpy(info.key,key.key,sizeof(info.key));
            PacketSend::Send(_network,_monitor,sessionId,key);
        }
        std::memcpy(reply.enterCode, granted->enterCode, sizeof(reply.enterCode));
        const size_t length = (std::min)(granted->zoneWsAddr.size(), sizeof(reply.zoneWsAddr) - 1);   // 괄호 = 윈도 min 매크로 막기
        std::memcpy(reply.zoneWsAddr, granted->zoneWsAddr.data(), length);
    }
    PacketSend::Send(_network, _monitor, sessionId, reply);
    _metrics.Count(result);
}
