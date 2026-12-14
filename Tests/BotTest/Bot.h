#pragma once
// 봇 테스트 공용 — 봇 하나. 패킷은 Protocol.h 구조체 그대로 주고받는다(위치를 손으로 베끼지 않는다)
//   와이어 = [u16 전체 크기][u16 종류][본문] (MsgHeader · ServerCore/Network/NetHeader.h)
#include <chrono>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "Protocol/Protocol.h"
#include "TestHelp.h"
#include "WireReasons.h"
#include "WireSize.h"

namespace BotTest
{
    struct Packet
    {
        MsgType type{};
        std::string bytes;   // 머리 포함 전체
    };

    // 가변 길이 패킷(머리 · uint16 count · 엔트리 × count)의 엔트리들 — 와이어에는 count 개만 실린다.
    //   크기가 count 와 안 맞으면 빈 벡터 + ok=false (조용히 틀리지 않게)
    template <typename TMsg, typename TEntry>
    std::vector<TEntry> CountedEntries(const Packet& p, bool& ok)
    {
        std::vector<TEntry> out;
        ok = false;
        const size_t head = offsetof(TMsg, entries);
        if (p.type != TMsg::TYPE || p.bytes.size() < head)
            return out;
        uint16_t count = 0;
        std::memcpy(&count, p.bytes.data() + offsetof(TMsg, count), sizeof(count));
        if (p.bytes.size() != head + count * sizeof(TEntry))
            return out;
        out.resize(count);
        if (count)
            std::memcpy(out.data(), p.bytes.data() + head, count * sizeof(TEntry));
        ok = true;
        return out;
    }

    inline std::vector<SectorUpdateEntry> SectorEntries(const Packet& p, bool& ok)
    {
        return CountedEntries<MSG_S2C_SECTOR_UPDATES, SectorUpdateEntry>(p, ok);
    }

    inline std::vector<InventoryEntry> InventoryEntries(const Packet& p, bool& ok)
    {
        return CountedEntries<MSG_S2C_INVENTORY, InventoryEntry>(p, ok);
    }

    // 등장 엔트리 — 한 명 꼴(CREATE_OTHER)과 묶음 꼴(CREATE_PLAYER_BATCH)이 같은 구조체를 싣는다. 둘 다 아니거나 크기가 틀리면 빈 벡터
    inline std::vector<CreatePlayerEntry> CreateEntries(const Packet& p)
    {
        if (p.type == MSG_S2C_CREATE_OTHER_PLAYER::TYPE)
        {
            if (p.bytes.size() != sizeof(MSG_S2C_CREATE_OTHER_PLAYER))
                return {};
            MSG_S2C_CREATE_OTHER_PLAYER m{};
            std::memcpy(&m, p.bytes.data(), sizeof(m));
            return { m.entry };
        }
        bool ok = false;
        return CountedEntries<MSG_S2C_CREATE_PLAYER_BATCH, CreatePlayerEntry>(p, ok);
    }

    class Bot
    {
    public:
        Bot()
        {
            static const bool started = Platform::SocketStartup();
            (void)started;
        }
        ~Bot() { Close(); }
        Bot(const Bot&) = delete;
        Bot& operator=(const Bot&) = delete;

        // 새로 붙는다 — 앞 연결이 있으면 닫고 덜 읽은 것도 버린다. 안 비우면 옛 존의 패킷이 새 존의 답으로 잡힌다(채널 이동처럼 같은 봇으로 다시 붙을 때)
        //   크기 오류 수와 받은 수는 이어서 센다
        bool Connect(int port)
        {
            Close();
            _buf.clear();
            _queue.clear();
            _s = TestHelp::ConnectRaw("127.0.0.1", port);
            _closed = (_s == INVALID_SOCKET);
            return !_closed;
        }

        void Close()
        {
            if (_s != INVALID_SOCKET)
            {
                Platform::CloseSocket(_s);
                _s = INVALID_SOCKET;
            }
            _closed = true;
        }

        bool Closed() const { return _closed; }

        bool SendRaw(const void* data, size_t len)
        {
            const char* p = static_cast<const char*>(data);
            while (len > 0 && !_closed)
            {
                const int n = ::send(_s, p, static_cast<int>(len), 0);
                if (n <= 0)
                {
                    _closed = true;
                    return false;
                }
                p += n;
                len -= static_cast<size_t>(n);
            }
            return !_closed;
        }

        // TYPE 이 있는 구조체 — 머리를 채워 보낸다. 계정 · 캐릭터 서버 패킷(AccountProtocol.h · CharacterProtocol.h)은 TYPE 이 uint16_t 라 바꿔 넣는다
        template <typename T>
        bool Send(T msg)
        {
            msg.header.size = static_cast<uint16_t>(sizeof(T));
            msg.header.type = static_cast<MsgType>(T::TYPE);
            return SendRaw(&msg, sizeof(T));
        }

        // 1바이트 짧은 요청 — 머리의 크기도 같이 줄여 다음 패킷의 시작이 안 어긋난다. 서버는 답 없이 버리고 오류로 센다(GameServer.cpp 최소 크기)
        template <typename T>
        bool SendShort(T msg)
        {
            msg.header.size = static_cast<uint16_t>(sizeof(T) - 1);
            msg.header.type = static_cast<MsgType>(T::TYPE);
            return SendRaw(&msg, sizeof(T) - 1);
        }

        // TYPE 이 없는 C2S 구조체 — 종류를 같이 준다
        template <typename T>
        bool Send(T msg, MsgType type)
        {
            msg.header.size = static_cast<uint16_t>(sizeof(T));
            msg.header.type = type;
            return SendRaw(&msg, sizeof(T));
        }

        // 개발용 입장 — 입장 번호(ticket)를 비우고 캐릭터 번호만 든다([Zone] AllowDevEnter=1)
        bool EnterDev(int64_t characterId)
        {
            MSG_C2S_ENTER_GAME msg{};
            msg.devCharacterId = characterId;
            return Send(msg, MsgType::C2S_ENTER_GAME);
        }

        // 정식 입장 — 캐릭터 서버가 고르기(S2C_CHAR_SELECT)에서 준 입장 번호를 든다(Login.h)
        bool EnterTicket(const char (&code)[ENTER_TICKET_MAX_LEN])
        {
            MSG_C2S_ENTER_GAME msg{};
            std::memcpy(msg.ticket, code, sizeof(msg.ticket));
            return Send(msg, MsgType::C2S_ENTER_GAME);
        }

        bool Heartbeat() { return Send(MSG_C2S_HEARTBEAT{}, MsgType::C2S_HEARTBEAT); }

        // 채팅 — 가변 길이(머리 + UTF-16 글자 + 끝 0). 서버는 최소 한 글자 · 최대 MSG_C2S_CHAT 크기로 받는다(ChatHandler.cpp)
        bool Chat(const std::u16string& text)
        {
            std::string buf(sizeof(MsgHeader) + (text.size() + 1) * sizeof(ChatChar), '\0');
            MsgHeader h{};
            h.size = static_cast<uint16_t>(buf.size());
            h.type = MsgType::C2S_CHAT;
            std::memcpy(buf.data(), &h, sizeof(h));
            std::memcpy(buf.data() + sizeof(h), text.data(), text.size() * sizeof(ChatChar));
            return SendRaw(buf.data(), buf.size());
        }

        // 운영자 켜기 — 첫 /gm = 운영자 + 강한 몸, 둘째 /gm = 강한 몸만 끔([Zone] AllowDevAdmin=1 · CommandHandler.cpp).
        //   시험은 보통 운영자(명령)만 필요하고 강한 몸은 체력·피해·속도를 바꾸므로 끈다. strongBody = 켠 채로 둔다
        bool BecomeAdmin(int ms, bool strongBody = false)
        {
            if (!Chat(u"/gm") || !WaitFor<MSG_S2C_ADMIN_LOGIN_OK>(ms))
                return false;
            return strongBody || ToggleStrongBody(ms, false);
        }

        // 강한 몸 켜고 끄기(운영자가 된 뒤의 /gm) — 서버 답 「GM 켬 …」·「GM 끔 …」을 기다린다
        bool ToggleStrongBody(int ms, bool expectOn)
        {
            if (!Chat(u"/gm"))
                return false;
            const char* want = expectOn ? "GM 켬" : "GM 끔";
            return WaitFor<MSG_S2C_ERROR>(ms, [want](const MSG_S2C_ERROR& m) {
                return std::strncmp(m.message, want, std::strlen(want)) == 0;
            }).has_value();
        }

        // 받은 것 중 조건에 맞는 첫 패킷(맞은 것은 대기열에서 뺀다). 없으면 ms 동안 받으며 기다린다
        std::optional<Packet> WaitAny(int ms, const std::function<bool(const Packet&)>& pred)
        {
            const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
            for (;;)
            {
                for (auto it = _queue.begin(); it != _queue.end(); ++it)
                {
                    if (pred(*it))
                    {
                        Packet p = std::move(*it);
                        _queue.erase(it);
                        return p;
                    }
                }
                const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(until - std::chrono::steady_clock::now()).count();
                if (left <= 0 || _closed)
                    return std::nullopt;
                Pump(static_cast<int>(left < 50 ? left : 50));
            }
        }

        // ms 동안 받으며 그 종류의 패킷을 다 모은다(모은 것은 대기열에서 뺀다).
        //   ★ WaitAny 에 「늘 false」 술어를 줘서 모으면 안 된다 — 안 빠진 패킷이 50ms 마다 술어에 다시 들어가
        //     같은 것을 여러 번 센다(4-b 첫 실행: 드랍 2~3개가 90개로 셌다)
        std::vector<Packet> Collect(MsgType type, int ms)
        {
            std::vector<Packet> out;
            const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
            for (;;)
            {
                for (auto it = _queue.begin(); it != _queue.end();)
                {
                    if (it->type == type)
                    {
                        out.push_back(std::move(*it));
                        it = _queue.erase(it);
                    }
                    else
                        ++it;
                }
                const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(until - std::chrono::steady_clock::now()).count();
                if (left <= 0 || _closed)
                    return out;
                Pump(static_cast<int>(left < 50 ? left : 50));
            }
        }

        std::optional<Packet> WaitRaw(MsgType type, int ms, const std::function<bool(const Packet&)>& pred = nullptr)
        {
            return WaitAny(ms, [&](const Packet& p) { return p.type == type && (!pred || pred(p)); });
        }

        // 고정 길이 패킷 — 받은 크기가 sizeof(T) 와 다르면 그 패킷은 버리고 SizeMismatch 를 센다(조용히 틀리지 않게)
        template <typename T>
        std::optional<T> WaitFor(int ms, const std::function<bool(const T&)>& pred = nullptr)
        {
            std::optional<T> found;
            WaitAny(ms, [&](const Packet& p) {
                if (p.type != static_cast<MsgType>(T::TYPE))
                    return false;
                if (p.bytes.size() != sizeof(T))
                {
                    // 존 서버 종류는 받는 순간(Pump) 이미 셌다 — 두 번 세지 않는다. 여기서 세는 것은 계정 · 캐릭터 서버 종류
                    std::string note;
                    if (CheckWireSize(p.type, p.bytes, note) == WireSize::NOT_ZONE)
                        Mismatch("종류 " + std::to_string(static_cast<int>(p.type)) + " 받은 " +
                                 std::to_string(p.bytes.size()) + "B · 구조체 " + std::to_string(sizeof(T)) + "B");
                    return true;   // 버린다
                }
                T v{};
                std::memcpy(&v, p.bytes.data(), sizeof(T));
                if (pred && !pred(v))
                    return false;
                found = v;
                return true;
            });
            return found;
        }

        // 크기가 틀린 채 받은 패킷 수 — 꺼냈든 안 꺼냈든 받은 것 전부(Received)에 대해
        int SizeMismatch() const { return _sizeMismatch; }
        const std::string& MismatchNote() const { return _mismatchNote; }
        int Count(MsgType type) const
        {
            const auto it = _counts.find(static_cast<uint16_t>(type));
            return it == _counts.end() ? 0 : it->second;
        }
        size_t Received() const { return _received; }

    private:
        void Mismatch(const std::string& note)
        {
            ++_sizeMismatch;
            _mismatchNote = note;
        }

        // ms 까지 읽을 게 오면 읽어서 끊어 대기열에 넣는다
        void Pump(int ms)
        {
            if (_closed)
                return;
            fd_set rd;
            FD_ZERO(&rd);
            FD_SET(_s, &rd);
            timeval tv{ ms / 1000, (ms % 1000) * 1000 };
            if (::select(0, &rd, nullptr, nullptr, &tv) <= 0)
                return;
            char buf[8192];
            const int n = ::recv(_s, buf, sizeof(buf), 0);
            if (n <= 0)
            {
                _closed = true;
                return;
            }
            _buf.append(buf, static_cast<size_t>(n));
            while (_buf.size() >= sizeof(MsgHeader))
            {
                MsgHeader h{};
                std::memcpy(&h, _buf.data(), sizeof(h));
                if (h.size < sizeof(MsgHeader))
                {
                    _closed = true;   // 와이어가 깨졌다 — 더 읽으면 엉뚱한 자리를 머리로 읽는다
                    return;
                }
                if (_buf.size() < h.size)
                    break;
                Packet p{ h.type, _buf.substr(0, h.size) };
                _buf.erase(0, h.size);
                ++_counts[static_cast<uint16_t>(p.type)];
                ++_received;
                std::string note;
                if (CheckWireSize(p.type, p.bytes, note) == WireSize::BAD)
                    Mismatch(note);
                _queue.push_back(std::move(p));
            }
        }

        SOCKET _s = INVALID_SOCKET;
        bool _closed = true;
        std::string _buf;
        std::deque<Packet> _queue;
        std::map<uint16_t, int> _counts;
        size_t _received = 0;
        int _sizeMismatch = 0;
        std::string _mismatchNote;
    };
}
