#pragma once
// 봇 테스트 공용 — 정식 입장 길(계정 서버 로그인 → 캐릭터 서버 로그인 · 만들기 · 고르기 → 존 서버 입장 번호)
//   계정 번호가 있어야 되는 기능(우편 등)은 개발용 입장(EnterDev)으로 안 된다 — MailSystem.cpp CheckReadDoor 가 NO_CHARACTER 로 막는다
//   계정 서버는 [Account] AllowDevLogin=1 이면 이름만으로 계정을 만든다(시험 DB accountdb_test · Sandbox 가 바꿔 둔다)
//   JS world/w_lib.js accountLogin · session 과 mail/m_lib.js makeCharacter · enterAs 를 옮겼다
#include <chrono>
#include <cstddef>
#include <cstring>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "Bot.h"
#include "Protocol/AccountProtocol.h"
#include "Protocol/CharacterProtocol.h"

namespace BotTest
{
    inline std::mt19937_64& LoginRng()
    {
        static std::mt19937_64 rng(std::random_device{}() ^ static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count()));
        return rng;
    }

    // 시험 DB 에 계정이 쌓이므로 매번 새 이름 — 영문 · 숫자(AccountProtocol.h 4~16자)
    inline std::string FreshLoginName()
    {
        static const char digits[] = "0123456789abcdefghijklmnopqrstuvwxyz";
        std::string s = "bt";
        for (int i = 0; i < 12; ++i)
            s += digits[LoginRng()() % 36];
        return s;
    }

    // 캐릭터 이름 — '봇' + 한글 완성형 셋(CharacterName.h 글자 규칙). 이름도 시험 DB 에 쌓여 번호로는 겹친다
    inline void FreshCharacterName(char16_t (&out)[CHAR_NAME_MAX_LEN])
    {
        std::memset(out, 0, sizeof(out));
        out[0] = u'봇';
        for (int i = 1; i < 4; ++i)
            out[i] = static_cast<char16_t>(0xAC00 + LoginRng()() % 11172);
    }

    // 계정 서버 로그인 — 토큰을 받고 끊는다. 돌려주는 값 = AccountLoginResult, 답이 없으면 -1
    inline int AccountLogin(int port, const std::string& loginName, char (&token)[ACCOUNT_TOKEN_BYTES], int ms)
    {
        Bot bot;
        if (!bot.Connect(port))
            return -1;
        C2S_ACCOUNT_LOGIN req{};
        std::memcpy(req.loginName, loginName.data(), loginName.size() < ACCOUNT_LOGIN_NAME_MAX ? loginName.size() : ACCOUNT_LOGIN_NAME_MAX);
        bot.Send(req);
        const auto r = bot.WaitFor<S2C_ACCOUNT_LOGIN>(ms);
        if (!r)
            return -1;
        std::memcpy(token, r->token, sizeof(token));
        return r->result;
    }

    // 캐릭터 서버 한 연결 — 로그인 뒤 만들기 · 고르기. 고르기는 존 서버가 캐릭터 서버에 붙기 전이면 ZONE_DOWN 이라 그동안 다시 낸다
    class CharLink
    {
    public:
        // 돌려주는 값 = CharLoginResult, 답이 없으면 -1. OK 면 목록(S2C_CHAR_LIST)이 뒤따른다
        int Login(int port, const char (&token)[ACCOUNT_TOKEN_BYTES], int ms)
        {
            if (!_bot.Connect(port))
                return -1;
            C2S_CHAR_LOGIN req{};
            static_assert(sizeof(req.authToken) == ACCOUNT_TOKEN_BYTES, "토큰 칸 크기");
            std::memcpy(req.authToken, token, sizeof(req.authToken));
            _bot.Send(req);
            const auto r = _bot.WaitFor<S2C_CHAR_LOGIN>(ms);
            if (!r)
                return -1;
            if (r->result == static_cast<uint8_t>(CharLoginResult::OK))
                ReadList(ms);
            return r->result;
        }

        // 돌려주는 값 = CharCreateResult, 답이 없으면 -1
        int Create(int8_t slot, const char16_t (&name)[CHAR_NAME_MAX_LEN], int32_t job, int ms, int64_t& characterId)
        {
            C2S_CHAR_CREATE req{};
            req.slot = slot;
            std::memcpy(req.name, name, sizeof(req.name));
            req.job = job;
            CharacterLookBlob::Look look;
            look.gender = CharacterLookBlob::GENDER_MALE;
            look.skin = look.hair = look.top = look.bottom = 1;
            CharacterLookBlob::Write(look, req.look);
            return CreateRaw(req, ms, characterId);
        }

        // 만들기 — 몸을 통째로 준다(형식 · 외형 거절 시험). 돌려주는 값 = CharCreateResult, 답이 없으면 -1. OK 면 목록이 뒤따른다
        int CreateRaw(C2S_CHAR_CREATE req, int ms, int64_t& characterId)
        {
            characterId = -1;
            _bot.Send(req);
            const auto r = _bot.WaitFor<S2C_CHAR_CREATE>(ms);
            if (!r)
                return -1;
            characterId = r->characterId;
            if (r->result == static_cast<uint8_t>(CharCreateResult::OK))
                ReadList(ms);
            return r->result;
        }

        // 지우기 — 돌려주는 값 = CharDeleteResult, 답이 없으면 -1. OK 면 목록이 뒤따른다(지운 줄은 남은 초와 함께 남는다)
        int Delete(int64_t characterId, int ms)
        {
            C2S_CHAR_DELETE req{};
            req.characterId = characterId;
            _bot.Send(req);
            const auto r = _bot.WaitFor<S2C_CHAR_DELETE>(ms);
            if (!r)
                return -1;
            if (r->result == static_cast<uint8_t>(CharDeleteResult::OK))
                ReadList(ms);
            return r->result;
        }

        // 복구 — 돌려주는 값 = CharRestoreResult, 답이 없으면 -1. OK 면 목록이 뒤따른다
        int Restore(int64_t characterId, int ms)
        {
            C2S_CHAR_RESTORE req{};
            req.characterId = characterId;
            _bot.Send(req);
            const auto r = _bot.WaitFor<S2C_CHAR_RESTORE>(ms);
            if (!r)
                return -1;
            if (r->result == static_cast<uint8_t>(CharRestoreResult::OK))
                ReadList(ms);
            return r->result;
        }

        // 고르기 한 번 — ZONE_DOWN · DUPLICATE_LOGIN 도 다시 내지 않고 답 그대로(입장 번호 · 주소 칸까지 본다)
        std::optional<S2C_CHAR_SELECT> SelectOnce(int64_t characterId, int ms)
        {
            C2S_CHAR_SELECT req{};
            req.characterId = characterId;
            _bot.Send(req);
            return _bot.WaitFor<S2C_CHAR_SELECT>(ms);
        }

        // 돌려주는 값 = CharSelectResult, 답이 없으면 -1. ZONE_DOWN(존 서버 연결 전) · DUPLICATE_LOGIN(앞 접속의 나가기 처리 전)은 ms 안에서 다시 낸다
        int Select(int64_t characterId, int ms, char (&code)[ENTER_TICKET_MAX_LEN])
        {
            std::string addr;
            return Select(characterId, ms, code, addr);
        }

        // 위와 같고 존 서버 웹 주소(존 서버 [Zone] PublicWsAddr — 존 서버가 둘이면 어느 쪽으로 보냈나)도 받는다
        int Select(int64_t characterId, int ms, char (&code)[ENTER_TICKET_MAX_LEN], std::string& zoneAddr)
        {
            static_assert(CHAR_CODE_BYTES == ENTER_TICKET_MAX_LEN, "입장 번호 칸 크기");
            const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
            for (;;)
            {
                C2S_CHAR_SELECT req{};
                req.characterId = characterId;
                _bot.Send(req);
                const auto r = _bot.WaitFor<S2C_CHAR_SELECT>(ms);
                if (!r)
                    return -1;
                const bool retry = r->result == static_cast<uint8_t>(CharSelectResult::ZONE_DOWN) ||
                                   r->result == static_cast<uint8_t>(CharSelectResult::DUPLICATE_LOGIN);
                if (!retry || std::chrono::steady_clock::now() >= until)
                {
                    std::memcpy(code, r->enterCode, sizeof(code));
                    zoneAddr.assign(r->zoneWsAddr, strnlen(r->zoneWsAddr, sizeof(r->zoneWsAddr)));
                    return r->result;
                }
                ::Sleep(300);
            }
        }

        // 마지막으로 받은 목록(로그인 · 만들기 · 지우기 · 복구 성공 뒤). 크기가 count 와 안 맞거나 안 왔으면 ListOk() false
        const std::vector<CharListEntry>& List() const { return _list; }
        bool ListOk() const { return _listOk; }
        Bot& Wire() { return _bot; }   // 크기 어긋남 수(SizeMismatch) 확인용
        void Close() { _bot.Close(); }

    private:
        // 목록 = 머리 · uint16 count · CharListEntry × count (CharListSend.h)
        void ReadList(int ms)
        {
            _list.clear();
            _listOk = false;
            const auto p = _bot.WaitRaw(static_cast<MsgType>(S2C_CHAR_LIST::TYPE), ms);
            if (!p || p->bytes.size() < sizeof(S2C_CHAR_LIST))
                return;
            uint16_t count = 0;
            std::memcpy(&count, p->bytes.data() + offsetof(S2C_CHAR_LIST, count), sizeof(count));
            if (p->bytes.size() != sizeof(S2C_CHAR_LIST) + count * sizeof(CharListEntry))
                return;
            _list.resize(count);
            if (count)
                std::memcpy(_list.data(), p->bytes.data() + sizeof(S2C_CHAR_LIST), count * sizeof(CharListEntry));
            _listOk = true;
        }

        Bot _bot;
        std::vector<CharListEntry> _list;
        bool _listOk = false;
    };
}
