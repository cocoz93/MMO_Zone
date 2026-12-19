#include "FriendRelay.h"

#include <Lobby/LobbyLoop.h>   // NowMs — 로직 주기가 Tick 에 주는 시계와 같은 것
#include <Lobby/PacketSend.h>
#include <Monitoring/MetricsText.h>
#include <Protocol/ServerLinkProtocol.h>
#include <cstring>

namespace
{
    void Add(std::atomic<int64_t>& value) { value.fetch_add(1, std::memory_order_relaxed); }

    // 지표 라벨 — LinkFriendWatchMode 값이 곧 자리
    constexpr const char* MODE_LABELS[] = { "login", "resync", "add", "remove", "moving" };
    static_assert(sizeof(MODE_LABELS) / sizeof(MODE_LABELS[0]) == static_cast<size_t>(LinkFriendWatchMode::COUNT), "모드를 늘렸으면 라벨도");
}

CFriendRelay::CFriendRelay(CLinkPeers& zones, CMonitorManager& monitor, const CWorldPresence& presence)
    : _zones(zones), _monitor(monitor), _presence(presence), _watch(presence, *this)
{
}

bool CFriendRelay::RegisterRoutes(CPacketTable& zoneTable)
{
    return zoneTable.Register<LINK_FRIEND_WATCH>([this](SessionId id, CSerialBuffer* m) { OnWatch(id, m); });
}

int CFriendRelay::Out::Bytes() const
{
    return status ? static_cast<int>(sizeof(LINK_FRIEND_STATUS) + rows.size() * sizeof(LinkFriendStatusRow))
                  : static_cast<int>(sizeof(LINK_FRIEND_NOTICE));
}

void CFriendRelay::OnWatch(SessionId zone, CSerialBuffer* msg)
{
    // 등록 전 연결은 버린다 — 파티 · 채널 · 귓속말과 같은 문(CWorldServer::CheckRegistered)
    if (!_presence.IsRegistered(zone))
    {
        _monitor._packetErrors.Inc();
        return;
    }
    LINK_FRIEND_WATCH head;
    if (!PacketSend::Read(msg, head))
    {
        _monitor._packetErrors.Inc();
        return;
    }
    if (head.mode >= static_cast<uint8_t>(LinkFriendWatchMode::COUNT) || head.count > LINK_FRIEND_MAX
        || static_cast<size_t>(msg->GetDataSize()) != sizeof(head) + size_t{ head.count } * sizeof(int64_t))
    {
        _monitor._packetErrors.Inc();
        return;
    }
    Add(_received[head.mode]);

    int64_t ids[LINK_FRIEND_MAX];
    std::memcpy(ids, msg->GetReadBufferPtr() + sizeof(head), size_t{ head.count } * sizeof(int64_t));
    _watch.OnWatch(zone, CharacterId{ head.characterId }, static_cast<LinkFriendWatchMode>(head.mode), head.waitSec, ids, head.count, CLobbyLoop::NowMs());
    PublishGauges();
}

void CFriendRelay::Offline(CharacterId characterId)
{
    _watch.Offline(characterId);
    PublishGauges();
}

void CFriendRelay::Tick(int64_t nowMs)
{
    _watch.Tick(nowMs);
    _budgetLeft = SEND_BUDGET_BYTES;   // 주기마다 예산을 채운다
    Flush();
    PublishGauges();
}

void CFriendRelay::Status(CharacterId to, LinkFriendWatchMode mode, const LinkFriendStatusRow* rows, int count)
{
    Out out;
    out.to = ToInt(to);
    out.status = true;
    out.code = static_cast<uint8_t>(mode);
    out.rows.assign(rows, rows + count);
    _queue.push_back(std::move(out));
    Flush();
}

void CFriendRelay::Notice(CharacterId to, CharacterId friendId, LinkFriendChange change, bool online)
{
    Out out;
    out.to = ToInt(to);
    out.status = false;
    out.code = static_cast<uint8_t>(change);
    out.online = online ? 1 : 0;
    out.friendId = ToInt(friendId);
    _queue.push_back(std::move(out));
    Flush();
}

void CFriendRelay::Flush()
{
    const int64_t depth = static_cast<int64_t>(_queue.size());
    if (depth > _gQueueMax.load(std::memory_order_relaxed))
        _gQueueMax.store(depth, std::memory_order_relaxed);

    while (!_queue.empty())
    {
        const Out& out = _queue.front();
        const int size = out.Bytes();
        if (size > _budgetLeft)
            break;   // 다음 주기 — 차례를 지키려고 뒤의 작은 것도 앞지르지 않는다
        _budgetLeft -= size;

        const CWorldPresence::Person* person = _presence.Find(CharacterId{ out.to });
        if (person == nullptr)
        {
            Add(_dropped);   // 계산한 뒤 그새 나갔다 — 받을 사람이 없다
            _queue.pop_front();
            continue;
        }

        bool sent = false;
        if (out.status)
        {
            // pack 필수 — 없으면 줄이 경계로 밀려 머리와 첫 줄 사이에 빈 칸이 낀다
#pragma pack(push, 1)
            struct StatusPacket
            {
                LINK_FRIEND_STATUS  head;
                LinkFriendStatusRow rows[LINK_FRIEND_MAX];
            };
#pragma pack(pop)
            static_assert(sizeof(StatusPacket) == sizeof(LINK_FRIEND_STATUS) + sizeof(LinkFriendStatusRow) * LINK_FRIEND_MAX, "상태 패킷에 빈 칸이 끼었다");
            StatusPacket packet{};
            const size_t n = out.rows.size() < static_cast<size_t>(LINK_FRIEND_MAX) ? out.rows.size() : static_cast<size_t>(LINK_FRIEND_MAX);
            packet.head.to = out.to;
            packet.head.mode = out.code;
            packet.head.count = static_cast<uint8_t>(n);
            if (n > 0)
                std::memcpy(packet.rows, out.rows.data(), n * sizeof(LinkFriendStatusRow));
            const int bytes = static_cast<int>(sizeof(packet.head) + n * sizeof(LinkFriendStatusRow));
            packet.head.header.size = static_cast<uint16_t>(bytes);
            packet.head.header.type = static_cast<MsgType>(LINK_FRIEND_STATUS::TYPE);
            sent = _zones.SendBytes(person->zoneSession, &packet, bytes);
            if (sent)
                Add(_statusSent);
        }
        else
        {
            LINK_FRIEND_NOTICE packet{};
            packet.to = out.to;
            packet.friendId = out.friendId;
            packet.change = out.code;
            packet.online = out.online;
            sent = _zones.Send(person->zoneSession, packet);
            if (sent)
            {
                switch (static_cast<LinkFriendChange>(out.code))
                {
                case LinkFriendChange::ONLINE:  Add(_noticeSent[N_ONLINE]);  break;
                case LinkFriendChange::OFFLINE: Add(_noticeSent[N_OFFLINE]); break;
                case LinkFriendChange::REFRESH: Add(_noticeSent[N_REFRESH]); break;
                }
            }
        }
        if (!sent)
            Add(_sendFailed);
        _queue.pop_front();
    }
    _gQueue.store(static_cast<int64_t>(_queue.size()), std::memory_order_relaxed);
}

void CFriendRelay::PublishGauges()
{
    _gWatchers.store(_watch.Watchers(), std::memory_order_relaxed);
    _gLinks.store(_watch.Links(), std::memory_order_relaxed);
    _gMoving.store(_watch.Moving(), std::memory_order_relaxed);
    _gQueue.store(static_cast<int64_t>(_queue.size()), std::memory_order_relaxed);
}

void CFriendRelay::WriteMetrics(std::ostringstream& ss) const
{
    const auto load = [](const std::atomic<int64_t>& value) { return value.load(std::memory_order_relaxed); };
    MetricsText::WriteHead(ss, "mmo_world_friend_watch_received_total", "Friend watch packets received from zone servers, by mode", "counter");
    for (int i = 0; i < MODE_SLOTS; ++i)
        ss << "mmo_world_friend_watch_received_total{mode=\"" << MODE_LABELS[i] << "\"} " << load(_received[i]) << "\n";
    ss << "\n";
    MetricsText::WriteCounter(ss, "mmo_world_friend_watch_stale_total", "Friend watch packets dropped (not the person's current zone server, not online, over the limit)", _watch.Stale());
    MetricsText::WriteCounter(ss, "mmo_world_friend_status_sent_total", "Friend status packets sent to zone servers", load(_statusSent));
    MetricsText::WriteHead(ss, "mmo_world_friend_notice_sent_total", "Friend notice packets sent to zone servers, by change", "counter");
    ss << "mmo_world_friend_notice_sent_total{change=\"online\"} " << load(_noticeSent[N_ONLINE]) << "\n";
    ss << "mmo_world_friend_notice_sent_total{change=\"offline\"} " << load(_noticeSent[N_OFFLINE]) << "\n";
    ss << "mmo_world_friend_notice_sent_total{change=\"refresh\"} " << load(_noticeSent[N_REFRESH]) << "\n\n";
    MetricsText::WriteCounter(ss, "mmo_world_friend_send_failed_total", "Friend packets that could not be sent to the receiver's zone server", load(_sendFailed));
    MetricsText::WriteCounter(ss, "mmo_world_friend_dropped_total", "Friend packets dropped because the receiver left before sending", load(_dropped));
    MetricsText::WriteHead(ss, "mmo_world_friend_moving_expired_total", "Channel moves whose wait ran out, by whether the person was online", "counter");
    ss << "mmo_world_friend_moving_expired_total{result=\"offline\"} " << _watch.ExpiredOffline() << "\n";
    ss << "mmo_world_friend_moving_expired_total{result=\"present\"} " << _watch.ExpiredPresent() << "\n\n";
    MetricsText::WriteGauge(ss, "mmo_world_friend_watchers", "Online people whose friend list the world server holds", load(_gWatchers));
    MetricsText::WriteGauge(ss, "mmo_world_friend_links", "Friend entries the world server holds (sum over watchers)", load(_gLinks));
    MetricsText::WriteGauge(ss, "mmo_world_friend_moving", "People moving to another zone server (leave notice held)", load(_gMoving));
    MetricsText::WriteGauge(ss, "mmo_world_friend_queue", "Friend packets waiting for the send budget", load(_gQueue));
    MetricsText::WriteGauge(ss, "mmo_world_friend_queue_max", "Largest friend send queue seen", load(_gQueueMax));
}
