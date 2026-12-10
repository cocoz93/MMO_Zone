#include "WorldLink.h"        // ★ 맨 앞 — 소켓 헤더(NetIoModel.h)가 Windows.h 보다 먼저 와야 한다(서버 간 패킷이 코어 헤더를 끌어온다)
#include "WhisperHandler.h"

#include <cassert>
#include <cstring>
#include <Protocol/ServerLinkProtocol.h>
#include <Lobby/PacketSend.h>              // 월드 패킷 읽기(Read)
#include <Monitoring/MetricsText.h>
#include "SessionHub.h"
#include "Player.h"
#include "PacketRoutes.h"
#include "PacketBuild.h"                   // 머리 쓰기·닫기 · 이름 칸 쓰기
#include "SerialBuffer.h"
#include <Protocol/Protocol.h>

using namespace PacketBuild;

static_assert(LINK_WHISPER_CHARS == WHISPER_MAX_LEN, "월드 링크의 말 칸과 웹 패킷의 말 칸이 같아야 한다");
static_assert(LINK_NAME_CHARS == CHAR_NAME_MAX_LEN, "월드 링크의 이름 칸과 웹 패킷의 이름 칸이 같아야 한다");

namespace
{
    void Add(std::atomic<int64_t>& value) { value.fetch_add(1, std::memory_order_relaxed); }

    // 첫 0 뒤를 0 으로 다시 채운다 — 클라가 보낸 쓰레기를 넘기지 않는다. 돌려주는 값 = 글자 수
    template <size_t N>
    int Tidy(char16_t (&cells)[N])
    {
        size_t n = 0;
        while (n < N && cells[n] != 0)
            ++n;
        for (size_t i = n; i < N; ++i)
            cells[i] = 0;
        return static_cast<int>(n);
    }

    template <size_t N>
    void WriteCells(CSerialBuffer* buf, const char16_t (&cells)[N])
    {
        for (size_t i = 0; i < N; ++i)
            *buf << static_cast<uint16_t>(cells[i]);
    }

    CSerialBuffer* MakeWhisper(WhisperDir dir, const char16_t (&name)[CHAR_NAME_MAX_LEN], const char16_t (&message)[WHISPER_MAX_LEN])
    {
        CSerialBuffer* buf = CSerialBuffer::Alloc();
        BeginPacket(buf, MSG_S2C_WHISPER::TYPE);
        *buf << static_cast<uint8_t>(dir);
        WriteNameCells(buf, name);
        WriteCells(buf, message);
        FinalizePacket(buf);
        assert(buf->GetDataSize() == sizeof(MSG_S2C_WHISPER));
        return buf;
    }

    CSerialBuffer* MakeWhisperFail(uint8_t reason, const char16_t (&toName)[CHAR_NAME_MAX_LEN])
    {
        CSerialBuffer* buf = CSerialBuffer::Alloc();
        BeginPacket(buf, MSG_S2C_WHISPER_FAIL::TYPE);
        *buf << reason;
        WriteNameCells(buf, toName);
        FinalizePacket(buf);
        assert(buf->GetDataSize() == sizeof(MSG_S2C_WHISPER_FAIL));
        return buf;
    }
}

bool CWhisperHandler::RegisterRoutes(CPacketRoutes& routes)
{
    return routes.OnPlayer(MsgType::C2S_WHISPER, sizeof(MSG_C2S_WHISPER),
                           [this](CPlayer* p, CSerialBuffer* m) { RecvWhisper(p, m); });
}

bool CWhisperHandler::RegisterWorldRoutes()
{
    CPacketTable& world = _worldLink.Routes();
    bool ok = world.Register<LINK_WHISPER_DELIVER>([this](SessionId, CSerialBuffer* m) { OnDeliver(m); });
    ok = world.Register<LINK_WHISPER_RESULT>([this](SessionId, CSerialBuffer* m) { OnResult(m); }) && ok;
    return ok;
}

// ==========================================================================
// 보내는 쪽 — 거를 것만 거르고 월드로
// ==========================================================================
void CWhisperHandler::RecvWhisper(CPlayer* player, CSerialBuffer* pMsg)
{
    MSG_C2S_WHISPER recv{};
    pMsg->GetData(reinterpret_cast<char*>(&recv), sizeof(recv));   // 크기는 등록 줄이 이미 맞췄다
    const int nameLen = Tidy(recv.toName);
    const int msgLen = Tidy(recv.message);

    if (nameLen == 0 || msgLen == 0)
    {
        SendFail(player, static_cast<uint8_t>(WhisperFail::EMPTY), recv.toName);
        return;
    }
    if (std::memcmp(recv.toName, player->_name, sizeof(recv.toName)) == 0)
    {
        SendFail(player, static_cast<uint8_t>(WhisperFail::SELF), recv.toName);
        return;
    }

    LINK_WHISPER link{};
    link.fromCharacterId = ToInt(player->_characterId);
    std::memcpy(link.fromName, player->_name, sizeof(link.fromName));
    std::memcpy(link.toName, recv.toName, sizeof(link.toName));
    std::memcpy(link.message, recv.message, sizeof(link.message));
    if (!_worldLink.SendLink(link))   // 월드 서버 연결 없음(UseServerLink=0 포함) — 사람을 찾을 곳이 없다
    {
        SendFail(player, static_cast<uint8_t>(WhisperFail::NO_WORLD), recv.toName);
        return;
    }
    Add(_sent);
}

// ==========================================================================
// 받는 쪽 — 월드가 이 존 서버라고 했지만 그새 나갔으면 버린다
// ==========================================================================
void CWhisperHandler::OnDeliver(CSerialBuffer* msg)
{
    LINK_WHISPER_DELIVER deliver;
    if (!PacketSend::Read(msg, deliver))
    {
        _worldLink.CountPacketError();
        return;
    }
    CPlayer* to = _sessionHub.FindPlayerIf([&](const CPlayer* p) { return ToInt(p->_characterId) == deliver.toCharacterId; });
    if (to == nullptr)
    {
        Add(_gone[RECEIVER]);
        return;
    }
    Tidy(deliver.fromName);
    Tidy(deliver.message);
    _sessionHub.SendPacket(to, MakeWhisper(WhisperDir::RECEIVED, deliver.fromName, deliver.message));
    Add(_delivered);
}

// ==========================================================================
// 보낸 쪽 답 — OK 면 보냄 확인 · 아니면 실패 한 장
// ==========================================================================
void CWhisperHandler::OnResult(CSerialBuffer* msg)
{
    LINK_WHISPER_RESULT result;
    if (!PacketSend::Read(msg, result))
    {
        _worldLink.CountPacketError();
        return;
    }
    CPlayer* from = _sessionHub.FindPlayerIf([&](const CPlayer* p) { return ToInt(p->_characterId) == result.fromCharacterId; });
    if (from == nullptr)
    {
        Add(_gone[SENDER]);
        return;
    }
    Tidy(result.toName);
    if (result.result != static_cast<uint8_t>(LinkWhisperResult::OK))
    {
        SendFail(from, static_cast<uint8_t>(WhisperFail::NO_TARGET), result.toName);
        return;
    }
    Tidy(result.message);
    _sessionHub.SendPacket(from, MakeWhisper(WhisperDir::SENT, result.toName, result.message));
    Add(_echoed);
}

void CWhisperHandler::SendFail(CPlayer* player, uint8_t reason, const char16_t* toName)
{
    char16_t cells[CHAR_NAME_MAX_LEN] = {};
    std::memcpy(cells, toName, sizeof(cells));
    _sessionHub.SendPacket(player, MakeWhisperFail(reason, cells));
    if (reason < FAIL_SLOTS)
        Add(_fail[reason]);
}

void CWhisperHandler::WriteMetrics(std::ostringstream& ss) const
{
    static constexpr const char* REASONS[FAIL_SLOTS] = { "", "no_target", "self", "empty", "no_world" };
    const auto load = [](const std::atomic<int64_t>& value) { return value.load(std::memory_order_relaxed); };
    MetricsText::WriteCounter(ss, "mmo_whisper_sent_total", "Whispers forwarded to the world server", load(_sent));
    MetricsText::WriteHead(ss, "mmo_whisper_fail_total", "Whisper failures told to the sender, by reason", "counter");
    for (int i = 1; i < FAIL_SLOTS; ++i)
        ss << "mmo_whisper_fail_total{reason=\"" << REASONS[i] << "\"} " << load(_fail[i]) << "\n";
    ss << "\n";
    MetricsText::WriteCounter(ss, "mmo_whisper_delivered_total", "Whispers shown to the receiver on this zone server", load(_delivered));
    MetricsText::WriteCounter(ss, "mmo_whisper_echoed_total", "Sent confirmations shown to the sender on this zone server", load(_echoed));
    MetricsText::WriteHead(ss, "mmo_whisper_gone_total", "Whisper packets from the world server whose player had already left this zone server", "counter");
    ss << "mmo_whisper_gone_total{side=\"receiver\"} " << load(_gone[RECEIVER]) << "\n";
    ss << "mmo_whisper_gone_total{side=\"sender\"} " << load(_gone[SENDER]) << "\n\n";
}
