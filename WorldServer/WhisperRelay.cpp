#include "WhisperRelay.h"

#include <Lobby/PacketSend.h>
#include <Monitoring/MetricsText.h>
#include <Protocol/ServerLinkProtocol.h>
#include <cstring>

namespace
{
    void Add(std::atomic<int64_t>& value) { value.fetch_add(1, std::memory_order_relaxed); }
}

CWhisperRelay::CWhisperRelay(CLinkPeers& zones, CMonitorManager& monitor, const CWorldPresence& presence)
    : _zones(zones), _monitor(monitor), _presence(presence)
{
}

bool CWhisperRelay::RegisterRoutes(CPacketTable& zoneTable)
{
    return zoneTable.Register<LINK_WHISPER>([this](SessionId id, CSerialBuffer* m) { OnWhisper(id, m); });
}

void CWhisperRelay::OnWhisper(SessionId zone, CSerialBuffer* msg)
{
    // 등록 전 연결은 버린다 — 파티 · 채널 · 우편 신호와 같은 문(CWorldServer::CheckRegistered)
    if (!_presence.IsRegistered(zone))
    {
        _monitor._packetErrors.Inc();
        return;
    }
    LINK_WHISPER whisper;
    if (!PacketSend::Read(msg, whisper))
    {
        _monitor._packetErrors.Inc();
        return;
    }
    Add(_received);

    LINK_WHISPER_RESULT result{};
    result.fromCharacterId = whisper.fromCharacterId;
    std::memcpy(result.toName, whisper.toName, sizeof(result.toName));

    const CWorldPresence::Person* to = _presence.FindByName(CWorldPresence::NameOf(whisper.toName));
    if (to == nullptr)
    {
        Add(_noTarget);
        result.result = static_cast<uint8_t>(LinkWhisperResult::NO_TARGET);
    }
    else
    {
        LINK_WHISPER_DELIVER deliver{};
        deliver.toCharacterId = ToInt(to->characterId);
        std::memcpy(deliver.fromName, whisper.fromName, sizeof(deliver.fromName));
        std::memcpy(deliver.message, whisper.message, sizeof(deliver.message));
        if (_zones.Send(to->zoneSession, deliver))
        {
            Add(_forwarded);
            result.result = static_cast<uint8_t>(LinkWhisperResult::OK);
            std::memcpy(result.message, whisper.message, sizeof(result.message));   // 보낸 쪽 존이 보냄 확인을 그린다
        }
        else
        {
            Add(_sendFailed);   // 받는 쪽 존 서버가 그새 끊겼다 — 보낸 사람에게는 못 찾았다고 한다
            result.result = static_cast<uint8_t>(LinkWhisperResult::NO_TARGET);
        }
    }
    if (!_zones.Send(zone, result))
        Add(_resultFailed);
}

void CWhisperRelay::WriteMetrics(std::ostringstream& ss) const
{
    const auto load = [](const std::atomic<int64_t>& value) { return value.load(std::memory_order_relaxed); };
    MetricsText::WriteCounter(ss, "mmo_world_whisper_received_total", "Whispers received from zone servers", load(_received));
    MetricsText::WriteCounter(ss, "mmo_world_whisper_forwarded_total", "Whispers forwarded to the receiver's zone server", load(_forwarded));
    MetricsText::WriteCounter(ss, "mmo_world_whisper_no_target_total", "Whispers whose receiver name was not in the presence ledger", load(_noTarget));
    MetricsText::WriteCounter(ss, "mmo_world_whisper_send_failed_total", "Whispers that could not be sent to the receiver's zone server (disconnected meanwhile)", load(_sendFailed));
    MetricsText::WriteCounter(ss, "mmo_world_whisper_result_send_failed_total", "Whisper results that could not be sent back to the sender's zone server", load(_resultFailed));
}
