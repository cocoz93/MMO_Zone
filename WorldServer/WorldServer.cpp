#include "WorldServer.h"
#include <Deployment/Rollout.h>
#include <Config/LocalListener.h>

#include <Common/ErrorLog.h>
#include <Link/SessionTag.h>
#include <Lobby/PacketSend.h>
#include <Protocol/ServerLinkProtocol.h>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

namespace
{
    // 코어 값 중 설정에 안 내놓는 것 — 로비 서버와 같은 값이다. 재 본 적이 없다
    constexpr int SEND_WORKERS = 2;
    constexpr int RIO_WORKERS = 2;
    constexpr int COMPLETION_BATCH = 0;
    constexpr int SEND_DEPTH = 1;
    constexpr int64_t SWEEP_PERIOD_MS = 1000;   // 게이지 갱신 주기 — 로비 서버와 같은 값
    // 파티 복원을 확정하기까지 재접속 주기에 더해 기다리는 시간 — 존 서버들이 재접속 주기 안에 다 붙고, 등록 명단을 보내는 시간까지 2초를 잡았다. 재 본 값은 아니다
    constexpr int RESTORE_MARGIN_SEC = 2;

    CLinkConnector::Config AccountLink(const ServerLinkConfig& link)
    {
        CLinkConnector::Config config;
        config.peerName = "account";
        config.ip = link.account.ip;
        config.port = link.account.port;
        config.retrySec = link.retrySec;
        config.heartbeatSec = link.heartbeatSec;
        return config;
    }
}

CWorldServer::CWorldServer(const WorldServerConfig& config, const ServerLinkConfig& link)
    : _config(config)
    , _link(link)
    , _network(LocalListener::DefaultPort(config.port), config.maxClients + link.sessionReserve, "WorldServer", _monitor,
               config.workerThreads, SEND_WORKERS, RIO_WORKERS, COMPLETION_BATCH, SEND_DEPTH)
    , _loop(_network, _monitor, config.logicPeriodMs)
    , _account(_network, _monitor, AccountLink(link))
    , _peers(_network, _monitor, link.heartbeatSec)
    , _partyFlow(_peers, _monitor, _presence, _metrics, (link.retrySec + RESTORE_MARGIN_SEC) * int64_t{ 1000 })
    , _mailRelay(_peers, _account, _monitor, _presence, link.replyTimeoutSec)
    , _mailSignal(_peers, _monitor, _presence)
    , _whisper(_peers, _monitor, _presence)
    , _friend(_peers, _monitor, _presence)
    , _accountTable(LINK_PACKET_FIRST, LINK_PACKET_LAST)
    , _zoneTable(LINK_PACKET_FIRST, LINK_PACKET_LAST)
    , _coreMetrics(_monitor)
    , _endpoint(config.monitorPort, [this]() { return BuildMetricsText(); })
{
}

bool CWorldServer::RegisterRoutes()
{
    bool ok = _accountTable.Register<LINK_HEARTBEAT>([](SessionId, CSerialBuffer*) {});   // 받는 것만으로 코어가 세션 시한을 늘린다

    ok = _zoneTable.Register<LINK_HEARTBEAT>([](SessionId, CSerialBuffer*) {}) && ok;
    ok = _zoneTable.Register<LINK_ZONE_REGISTER>([this](SessionId id, CSerialBuffer* msg) { OnZoneRegister(id, msg); }) && ok;
    ok = _zoneTable.Register<LINK_DEPLOY_REGISTER>([this](SessionId id, CSerialBuffer* msg) { OnZoneRegister(id, msg); }) && ok;
    ok = _zoneTable.Register<LINK_DEPLOY_SYNC>([this](SessionId id, CSerialBuffer* msg)
    {
        if (!Rollout::Sync(id, msg)) _peers.Disconnect(id);
    }) && ok;
    ok = _zoneTable.Register<LINK_ZONE_ONLINE_LIST>([this](SessionId id, CSerialBuffer* msg) { OnOnlineList(id, msg); }) && ok;
    ok = _zoneTable.Register<LINK_ZONE_CHAR_ENTER>([this](SessionId id, CSerialBuffer* msg) { OnCharEnter(id, msg); }) && ok;
    ok = _zoneTable.Register<LINK_ZONE_CHAR_LEAVE>([this](SessionId id, CSerialBuffer* msg) { OnCharLeave(id, msg); }) && ok;
    ok = _zoneTable.Register<LINK_ZONE_CHANNELS>([this](SessionId id, CSerialBuffer* msg) { OnZoneChannels(id, msg); }) && ok;
    ok = _zoneTable.Register<LINK_CHANNEL_LIST_REQ>([this](SessionId id, CSerialBuffer* msg) { OnChannelListReq(id, msg); }) && ok;
    ok = _partyFlow.RegisterRoutes(_zoneTable) && ok;
    ok = _mailRelay.RegisterRoutes(_zoneTable, _accountTable) && ok;
    ok = _mailSignal.RegisterRoutes(_zoneTable, _accountTable) && ok;
    ok = _whisper.RegisterRoutes(_zoneTable) && ok;
    ok = _friend.RegisterRoutes(_zoneTable) && ok;
    return ok;
}

bool CWorldServer::Start()
{
    if (!Rollout::Start(Rollout::World)) return false;
    if (!RegisterRoutes())
    {
        SLOG_ERROR("[WorldServer] 처리표 등록 실패 — 번호대 밖이거나 같은 번호를 두 번 등록했다");
        return false;
    }

    _network.SetUntaggedSessionLimit(_config.maxClients);   // 손님 포트가 서버 간 연결 자리를 못 먹게
    if (!LocalListener::AddWeb(_network, _config.port)) return false;
    if (!_network.AddListener(LocalListener::Address(_link.world.ip.c_str()), _link.world.port, static_cast<int>(SessionTag::LinkDown)))
    {
        SLOG_ERROR("[WorldServer] 서버 간 포트 주소가 틀림: {}:{}", _link.world.ip, _link.world.port);
        return false;
    }
    if (!_network.Start())
    {
        SLOG_ERROR("[WorldServer] 코어 시작 실패");
        return false;
    }
    _started = true;

    _loop.SetRoute(SessionTag::Web, nullptr,
        [this](SessionId id) { _network.RequestDisconnectSession(ToInt(id)); },   // 받을 손님이 없다
        nullptr);
    _loop.SetRoute(SessionTag::LinkUp, &_accountTable,
        [this](SessionId id) { _account.OnConnected(id); },
        [this](SessionId id) { _account.OnDisconnected(id); });
    _loop.SetRoute(SessionTag::LinkDown, &_zoneTable,
        [this](SessionId id) { _peers.OnConnected(id); },
        [this](SessionId id) { Rollout::Disconnected(id); _peers.OnDisconnected(id); });
    _loop.SetPeriodic([this](int64_t nowMs) { Periodic(nowMs); });

    _account.SetHandlers(
        [this](SessionId id)
        {
            SLOG_INFO("[WorldServer] 계정 서버 연결됨 (session={})", ToInt(id));
            SendWorldRegister();
        },
        [this]()
        {
            SLOG_WARN("[WorldServer] 계정 서버 끊김");
            _mailRelay.OnAccountDown();
        });
    _peers.SetHandlers(
        [](SessionId id) { SLOG_INFO("[WorldServer] 존 서버 접속 (session={})", ToInt(id)); },
        [this](SessionId id)
        {
            SLOG_WARN("[WorldServer] 존 서버 끊김 (session={})", ToInt(id));
            // 장부에서 지우기 전에 번호를 읽는다. 재등록으로 이미 밀려난 옛 연결이면 0 이라 새 연결의 줄을 안 지운다
            const ZoneServerId zone = _presence.ZoneOf(id);
            if (ToInt(zone) != 0)
                _channels.RemoveZone(zone);
            std::vector<CharacterId> removed;
            _presence.OnDisconnected(id, &removed);
            OfflineAll(removed);
        });

    _loop.Start();
    _account.Start();

    if (!_endpoint.Start())
        SLOG_WARN("[WorldServer] 지표 포트 {} 를 못 열었다 — 서버는 그대로 돈다", _config.monitorPort);

    SLOG_INFO("[WorldServer] Started - link {}:{} · metrics {}", _link.world.ip, _link.world.port, _config.monitorPort);
    return true;
}

void CWorldServer::Stop()
{
    if (!_started)
        return;
    _started = false;

    _endpoint.Stop();
    _account.Stop();       // 코어를 내리기 전에 — 종료 중 세션 표를 건드리지 않게(코어 약속)
    _loop.Stop();          // 받을 쪽부터 — 남은 이벤트의 버퍼를 반납한다
    Rollout::Stop();
    _network.ShutdownServer();
}

void CWorldServer::Periodic(int64_t nowMs)
{
    if (Rollout::Enabled()) for (int slot=0;slot<Rollout::GroupCount();++slot)
    {
        std::vector<CharacterId> settled;
        Rollout::Tick({0,0,_presence.OnlineOn(Rollout::SourceAt(slot))},slot,&settled);
        for (const auto id:settled)
        {
            const auto* person=_presence.Find(id);
            if (person && ToInt(person->zoneId)==Rollout::SourceAt(slot) && _presence.Leave(person->zoneSession,id))
                _partyFlow.Offline(id);
        }
    }
    _account.Tick(nowMs);
    _peers.Tick(nowMs);
    _partyFlow.Tick(nowMs);
    _mailRelay.Tick(nowMs);
    _friend.Tick(nowMs);   // 옮겨 가는 사람의 시한 · 친구 알림 내보내기 예산(주기마다 채움)

    if (nowMs >= _nextSweepMs)
    {
        _nextSweepMs = nowMs + SWEEP_PERIOD_MS;
        _metrics.SetZones(_presence.ZoneCount());
        _metrics.SetOnline(_presence.OnlineCount());
        _metrics.SetChannelRows(_channels.RowCount());
    }
}

void CWorldServer::OnZoneRegister(SessionId sessionId, CSerialBuffer* msg)
{
    LINK_ZONE_REGISTER packet;
    if (!Rollout::ReadRegistration(sessionId, msg, packet))
    {
        _peers.Disconnect(sessionId);
        _monitor._packetErrors.Inc();
        return;
    }

    size_t length = 0;
    while (length < sizeof(packet.publicWsAddr) && packet.publicWsAddr[length] != 0)
        ++length;
    const std::string wsAddr(packet.publicWsAddr, length);

    std::vector<CharacterId> removed;
    const SessionId previous = _presence.Register(sessionId, ZoneServerId{ packet.zoneServerId }, packet.maxClients, wsAddr, &removed);
    OfflineAll(removed);
    if (previous != NO_SESSION)
    {
        SLOG_WARN("[WorldServer] 존 서버 {} 가 다시 등록 — 옛 연결을 끊음 (session={})", packet.zoneServerId, ToInt(previous));
        _peers.Disconnect(previous);
        _channels.RemoveZone(ZoneServerId{ packet.zoneServerId });   // 새 연결이 전부 다시 알린다
    }
    SLOG_INFO("[WorldServer] 존 서버 {} 등록 — {} · 정원 {}", packet.zoneServerId, wsAddr, packet.maxClients);
}

void CWorldServer::OfflineAll(const std::vector<CharacterId>& removed)
{
    for (const CharacterId id : removed)
    {
        _partyFlow.Offline(id);
        _friend.Offline(id);   // 존 서버가 죽거나 다시 등록함 — 다른 존의 친구에게 나감 알림(옮겨 가는 중이면 미룬다)
    }
}

bool CWorldServer::CheckRegistered(SessionId sessionId)
{
    if (_presence.IsRegistered(sessionId))
        return true;
    _monitor._packetErrors.Inc();
    return false;
}

void CWorldServer::OnOnlineList(SessionId sessionId, CSerialBuffer* msg)
{
    if (!CheckRegistered(sessionId))
        return;

    LINK_ZONE_ONLINE_LIST head;
    if (!PacketSend::Read(msg, head))
    {
        _monitor._packetErrors.Inc();
        return;
    }
    if (head.count > LINK_ONLINE_LIST_MAX
        || static_cast<size_t>(msg->GetDataSize()) < sizeof(head) + size_t{ head.count } * sizeof(LinkOnlineEntry))
    {
        _monitor._packetErrors.Inc();
        return;
    }

    Rollout::OnlineRows(sessionId, head.count);
    const char* data = msg->GetReadBufferPtr() + sizeof(head);
    for (uint16_t i = 0; i < head.count; ++i)
    {
        LinkOnlineEntry entry;
        std::memcpy(&entry, data + size_t{ i } * sizeof(LinkOnlineEntry), sizeof(entry));
        if (_presence.Enter(sessionId, entry))
            _partyFlow.Online(CharacterId{ entry.characterId });
    }
}

void CWorldServer::OnCharEnter(SessionId sessionId, CSerialBuffer* msg)
{
    if (!CheckRegistered(sessionId))
        return;

    LINK_ZONE_CHAR_ENTER packet;
    if (!PacketSend::Read(msg, packet))
    {
        _monitor._packetErrors.Inc();
        return;
    }
    if (_presence.Enter(sessionId, packet.entry))
        _partyFlow.Online(CharacterId{ packet.entry.characterId });
}

void CWorldServer::OnCharLeave(SessionId sessionId, CSerialBuffer* msg)
{
    if (!CheckRegistered(sessionId))
        return;

    LINK_ZONE_CHAR_LEAVE packet;
    if (!PacketSend::Read(msg, packet))
    {
        _monitor._packetErrors.Inc();
        return;
    }
    // 채널 이동은 새 존 서버의 입장 알림이 먼저 올 수 있다 — 그러면 장부의 줄이 새 존 서버 것이라 Leave 가 false 고 오프라인이 아니다
    const CharacterId id{ packet.characterId };
    if (_presence.Leave(sessionId, id))
    {
        _partyFlow.Offline(id);
        _friend.Offline(id);   // 옮겨 가는 중(MOVING)이면 나감 알림을 미룬다 — 새 존의 입장이 먼저 왔으면 Leave 가 false 라 여기 안 온다
    }
    else
        _partyFlow.ResendToOldZone(sessionId, id);
}

void CWorldServer::OnZoneChannels(SessionId sessionId, CSerialBuffer* msg)
{
    if (!CheckRegistered(sessionId))
        return;

    LINK_ZONE_CHANNELS head;
    if (!PacketSend::Read(msg, head))
    {
        _monitor._packetErrors.Inc();
        return;
    }
    if (head.count > LINK_ZONE_CHANNELS_MAX
        || static_cast<size_t>(msg->GetDataSize()) < sizeof(head) + size_t{ head.count } * sizeof(LinkZoneChannelRow))
    {
        _monitor._packetErrors.Inc();
        return;
    }

    LinkZoneChannelRow rows[LINK_ZONE_CHANNELS_MAX];
    std::memcpy(rows, msg->GetReadBufferPtr() + sizeof(head), size_t{ head.count } * sizeof(LinkZoneChannelRow));
    _channels.Update(_presence.ZoneOf(sessionId), head.mapId, rows, head.count);
}

void CWorldServer::OnChannelListReq(SessionId sessionId, CSerialBuffer* msg)
{
    if (!CheckRegistered(sessionId))
        return;

    LINK_CHANNEL_LIST_REQ req;
    if (!PacketSend::Read(msg, req))
    {
        _monitor._packetErrors.Inc();
        return;
    }

    // pack 필수 — 없으면 줄이 8바이트 경계로 밀려 머리와 첫 줄 사이에 빈 칸이 낀다
#pragma pack(push, 1)
    struct ListPacket
    {
        LINK_CHANNEL_LIST_ACK head;
        LinkChannelListRow    rows[LINK_CHANNEL_LIST_MAX];
    };
#pragma pack(pop)
    static_assert(sizeof(ListPacket) == sizeof(LINK_CHANNEL_LIST_ACK) + sizeof(LinkChannelListRow) * LINK_CHANNEL_LIST_MAX, "목록 패킷에 빈 칸이 끼었다");

    ListPacket packet{};
    packet.head.requestId = req.requestId;
    packet.head.count = static_cast<uint16_t>(_channels.ListOf(req.mapId, packet.rows, LINK_CHANNEL_LIST_MAX));
    const int size = static_cast<int>(sizeof(packet.head) + sizeof(LinkChannelListRow) * packet.head.count);
    packet.head.header.size = static_cast<uint16_t>(size);
    packet.head.header.type = static_cast<MsgType>(LINK_CHANNEL_LIST_ACK::TYPE);
    _peers.SendBytes(sessionId, &packet, size);
}

void CWorldServer::SendWorldRegister()
{
    LINK_WORLD_REGISTER packet{};
    packet.worldId = _config.worldId;
    _account.Send(packet);
}

std::string CWorldServer::BuildMetricsText()
{
    std::ostringstream ss;
    _coreMetrics.Write(ss);
    _metrics.Write(ss);
    _account.WriteMetrics(ss);
    _mailRelay.WriteMetrics(ss);
    _mailSignal.WriteMetrics(ss);
    _whisper.WriteMetrics(ss);
    _friend.WriteMetrics(ss);
    return ss.str();
}
