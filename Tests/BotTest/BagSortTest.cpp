// 봇 테스트 — 가방 정리 (주요 테스트). 깨지면 아이템이 사라지거나 늘고(합치다 흘림), 옛 화면의 칸 번호로 엉뚱한 아이템을 버리거나 판다
//   두 가지를 본다
//     ① 정리 — C2S_INVENTORY_SORT(1140 · 머리 4B). 답은 있던 S2C_INVENTORY_SLOT 을 바뀐 칸마다 한 장. 탭마다 합치고 아이템 번호 순서로 앞 칸부터 채운다
//     ② 아이템 번호 확인 — 칸을 가리키는 요청 여덟이 맨 뒤에 「그 칸에 있다고 보는 아이템 번호」를 싣고, 지금 칸과 다르면 거절된다
//   와이어 번호 · 크기 · 사유는 숫자로 비교한다. 새 모양 구조체도 여기 따로 둔다 — 그래야 구현 전 서버로도 빌드돼 「구현 전 실패」를 볼 수 있다.
//     구현 전 서버는 최소 크기만 보므로(GameServer.cpp OnReceived) 새 모양을 받아 앞부분만 읽고 처리한다 → 거절이 안 와 실패한다
//   서버 넷(계정 · 캐릭터 · 월드 · 존). O · P 만 정식 입장 — 개발용 입장이면 우편이 칸 검사보다 먼저 NO_CHARACTER 로 거절된다(MailSystem.cpp CheckReadDoor)
//   1 총합 보존     : A 정리 앞뒤 아이템별 합이 화면 · DB 둘 다 같음
//   2 옛 번호 거절  : O 가 정리 전 화면의 번호로 여덟 요청 → 여덟 다 거절 · 그 뒤 칸 · 돈 · 땅 · 거래창 패킷 0
//   3 거절 뒤 DB    : O 가방 · 창고 줄과 돈이 줄 하나까지 그대로 · P 우편 0줄
//   4 정리 없이도   : P 가 마지막 물약을 쓴 칸에 육포가 들어온 뒤 옛 번호로 버리기 → 거절
//   5 거래 중 정리  : T 가 올린 칸은 제자리 · 나머지만 정리 → 성사 → 다시 정리하면 그 칸도 정리됨
//   6 강제 종료     : E 정리 직후 존 서버를 죽여도 DB 는 정리 전 또는 정리 뒤(섞이지 않음)
//   7 저장 · 재입장 : A 나갔다 들어오면 입장 목록 = 정리 뒤 칸
//   8 합치기        : 금창약 60 · 50 · 99 → 99 · 99 · 11  ← 구현 전 서버에서 실패해야 할 칸
//   9 맞는 번호     : O 가 지금 번호로 여덟 요청 → 다 처리됨(확인이 전부 막아 버리는 결함을 잡는 대조)
//  10 안 건드릴 칸  : A 착용 칸 · 창고 칸은 패킷도 DB 변화도 없음
//  11 꽉 찬 탭      : F 가 정리 20번을 한꺼번에 → 칸 패킷 모두 합해 10장
//  12 순서          : 탭마다 아이템 번호 오름차순 · 장비는 한 칸 하나
//  13 정리 뒤 동작  : A 가 정리로 채워진 칸에서 버리기
//  14 바뀐 칸만     : A 첫 정리 패킷 정확히 16장 · 같은 칸 두 번 없음
//  15 두 번째 정리  : 패킷 0장 · 요청 수 지표 +1
//  16 번호 0 · 음수 : 둘 다 거절 · 옛 크기 여덟은 답 없이 버려지고 오류 수 +8 · 연결은 유지
//  17 빈 가방       : D 정리 → 패킷 0장 · 연결 유지
//  18 지표 대조     : 요청 수 26 · 바뀐 칸 37 · 번호 거절 사유별 개수 · 크기 어긋남 0
//   도는 순서 = A(8 · 1 · 12 · 14 · 10 → 15 → 13 → 7) → T · U(5) → F(11) → D(17) → O · P(2 → 3 → 4 → 9 → 16) → 지표(18) → E(6 — 존 서버를 죽이므로 맨 뒤)
//   구현 전에도 저절로 맞는 칸(합 그대로 · 거래 성사 등)은 「정리 패킷이 왔을 때만」 통과로 친다
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Bot.h"
#include "Db.h"
#include "Login.h"
#include "ServerSet.h"

using namespace BotTest;
using TestHelp::Check;

namespace
{
    constexpr int TEST_NO = 13;                    // 캐릭터 번호 대역 900,000,013,000 ~ (O · P 는 캐릭터 서버가 매긴다)
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr const char* ACCOUNT = "AccountServer.exe";
    constexpr const char* CHARACTER = "CharacterServer.exe";
    constexpr const char* WORLD = "WorldServer.exe";
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr int WAIT_MS = 5000;                  // 입장 · 거래창처럼 구현 전에도 오는 답
    constexpr int ANSWER_MS = 2000;                // 정리 · 거절 답 — 틱 40ms 의 쉰 배(구현 전 실행이 칸마다 5초씩 안 기다리게)
    constexpr int MAIL_WAIT_MS = 8000;             // 우편 답(MailTest 와 같은 값)
    constexpr int DB_WAIT_MS = 5000;
    constexpr int QUIET_MS = 500;                  // 첫 답 뒤 더 오는지 지켜보는 시간 — 틱 40ms 의 열 배 넘게
    constexpr int32_t JOB = 1;
    constexpr int32_t KEEPER = 2;                  // NpcTable.csv 2 주막 주모 — 창고지기 · 상점 2(조식환을 사들인다)

    // 아이템 번호(ItemTable.csv) — 정리 순서가 이 번호의 오름차순이다
    constexpr int32_t POTION = 1;                  // 금창약 — 소비 · 99 쌓임
    constexpr int32_t HIDE = 3;                    // 뱀 가죽 — 기타 · 99 쌓임
    constexpr int32_t DAGGER = 4;                  // 낡은 단검 — 장비
    constexpr int32_t PILL = 5;                    // 조식환 — 소비 · 주모 상점이 사들인다
    constexpr int32_t STAFF = 6;                   // 뱀왕의 지팡이 — 장비
    constexpr int32_t TUSK = 10;                   // 멧돼지 엄니 — 기타
    constexpr int32_t JERKY = 43;                  // 육포 — 소비

    // 칸 번호 — 와이어 값이라 숫자로(장비 0~19 · 소비 100~119 · 기타 200~219 · 창고 500~519 · 착용 900)
    constexpr uint16_t USE_FIRST = 100, USE_END = 120;
    constexpr uint16_t STORE_FIRST = 500, STORE_END = 520;
    constexpr uint16_t WORN = 900;
    constexpr uint16_t EMPTY_SLOT = 119;

    // 새 거절 사유(설계 2-3절) — 이름은 구현 뒤에야 생기므로 숫자로
    constexpr int USE_CHANGED = 8, EQUIP_CHANGED = 7, DISCARD_CHANGED = 5, SHOP_CHANGED = 11, STORAGE_CHANGED = 9, TRADE_CHANGED = 17;
    constexpr int MAIL_BAG_CHANGED = 17, MAIL_OK = 0, MAIL_SEND = 2;
    constexpr int USE_EMPTY = 1;                   // UseItemFail::EMPTY
    constexpr int GROUND_DROP = 1;                 // GroundItemAppear::DROP
    constexpr int TRADE_DONE = 0;                  // TradeEnd::DONE
    constexpr int NO_SLOT = -1;                    // 사유만 싣는 거절(상점 · 거래 · 우편)

    constexpr MsgType SORT = static_cast<MsgType>(1140);   // C2S_INVENTORY_SORT
    constexpr int64_t O_MONEY = 1000, MAIL_FEE = 100;      // 수수료 = MailSystem.h MailSendFee
    constexpr int F_SORTS = 20;

    // ── 새 모양 요청(설계 2-1 · 2-2절) — itemId 는 늘 맨 뒤 ──
#pragma pack(push, 1)
    struct SortReq    { MsgHeader header; };
    struct SlotReq    { MsgHeader header; uint16_t slot; int32_t itemId; };                        // 쓰기 · 끼우기
    struct CountReq   { MsgHeader header; uint16_t slot; int32_t count; int32_t itemId; };         // 버리기 · 거래 올리기
    struct NpcReq     { MsgHeader header; int32_t npcActorId; uint16_t slot; int32_t count; int32_t itemId; };   // 팔기 · 맡기기 · 찾기
    struct MailAttached { uint16_t slot; int32_t count; int32_t itemId; };
    struct MailReq
    {
        MsgHeader    header;
        ChatChar     toName[6];
        ChatChar     title[20];
        ChatChar     body[200];
        int64_t      money;
        uint8_t      itemCount;
        MailAttached items[8];
    };
#pragma pack(pop)
    static_assert(sizeof(SortReq) == 4, "정리 4B");
    static_assert(sizeof(SlotReq) == 10 && offsetof(SlotReq, itemId) == 6, "쓰기 · 끼우기 10B · itemId 6");
    static_assert(sizeof(CountReq) == 14 && offsetof(CountReq, itemId) == 10, "버리기 · 거래 올리기 14B · itemId 10");
    static_assert(sizeof(NpcReq) == 18 && offsetof(NpcReq, itemId) == 14, "팔기 · 맡기기 · 찾기 18B · itemId 14");
    static_assert(sizeof(MailReq) == 545 && offsetof(MailReq, items) == 465 && sizeof(MailAttached) == 10 && offsetof(MailAttached, itemId) == 6,
                  "우편 545B · 첨부 465 부터 10B 씩 · itemId 471");
    // 옛 크기 — 새 모양을 앞에서 이만큼만 보내면 옛 웹이 보내던 것과 같다(우편은 첨부가 하나일 때)
    constexpr int OLD_SLOT = 6, OLD_COUNT = 10, OLD_NPC = 14, OLD_MAIL = 513;

    std::string S(int64_t v) { return std::to_string(v); }

    // ── 칸 모음 ──
    struct Cell
    {
        int32_t itemId = 0;
        int32_t count = 0;
    };
    bool operator==(const Cell& a, const Cell& b) { return a.itemId == b.itemId && a.count == b.count; }
    using Cells = std::map<uint16_t, Cell>;

    // 빈 칸(아이템 0)을 뺀 것 — DB 는 빈 칸도 줄로 남고(item_id 0) 화면은 빈 칸을 지우므로, 견줄 때는 찬 칸만
    Cells Filled(const Cells& c)
    {
        Cells out;
        for (const auto& [slot, cell] : c)
            if (cell.itemId != 0)
                out[slot] = cell;
        return out;
    }
    Cells Between(const Cells& c, uint16_t begin, uint16_t end)
    {
        Cells out;
        for (const auto& [slot, cell] : c)
            if (slot >= begin && slot < end && cell.itemId != 0)
                out[slot] = cell;
        return out;
    }
    // 그 구간의 칸 패킷이 왔나 — 빈 칸으로 온 것도 친다(Between 은 빈 칸을 뺀다)
    bool Touched(const Cells& c, uint16_t begin, uint16_t end)
    {
        const auto it = c.lower_bound(begin);
        return it != c.end() && it->first < end;
    }
    Cells WithoutStore(const Cells& c)
    {
        Cells out;
        for (const auto& [slot, cell] : c)
            if ((slot < STORE_FIRST || slot >= STORE_END) && cell.itemId != 0)
                out[slot] = cell;
        return out;
    }
    bool Is(const Cells& c, uint16_t slot, int32_t item, int32_t count)
    {
        const auto it = c.find(slot);
        return it != c.end() && it->second == Cell{ item, count };
    }
    bool Empty(const Cells& c, uint16_t slot)
    {
        const auto it = c.find(slot);
        return it == c.end() || it->second.itemId == 0;
    }
    std::map<int32_t, int64_t> Sums(const Cells& c)
    {
        std::map<int32_t, int64_t> out;
        for (const auto& [slot, cell] : c)
            if (cell.itemId != 0)
                out[cell.itemId] += cell.count;
        return out;
    }
    std::string Show(const Cells& c)
    {
        std::string s;
        for (const auto& [slot, cell] : c)
            s += (s.empty() ? "" : " ") + S(slot) + "=" + (cell.itemId ? S(cell.itemId) + "x" + S(cell.count) : std::string("빔"));
        return s.empty() ? "(없음)" : s;
    }
    std::string Show(const std::map<int32_t, int64_t>& sums)
    {
        std::string s;
        for (const auto& [item, count] : sums)
            s += (s.empty() ? "" : " ") + S(item) + ":" + S(count);
        return s.empty() ? "(없음)" : s;
    }

    // ── 받은 답 ──
    struct Refusal
    {
        MsgType type{};
        int reason = -1;
        int slot = NO_SLOT;
    };
    struct Answer
    {
        Cells cells;           // 칸마다 마지막 값
        int slots = 0;         // 칸 패킷 장 수
        int again = 0;         // 이미 온 칸이 또 온 장 수
        std::vector<int64_t> money;
        std::vector<MSG_S2C_GROUND_ITEM_CREATE> ground;
        std::vector<MSG_S2C_TRADE_STATE> trade;
        std::vector<Refusal> refusals;   // 우편 답(S2C_MAIL_RESULT · 보내기)도 여기 — 성공이면 reason 0

        bool NothingChanged() const { return slots == 0 && money.empty() && ground.empty() && trade.empty(); }
        bool Silent() const { return NothingChanged() && refusals.empty(); }
    };

    template <typename T>
    bool As(const Packet& p, T& out)
    {
        if (p.type != T::TYPE || p.bytes.size() != sizeof(T))   // 크기가 틀린 것은 Bot 이 이미 셌다(SizeMismatch)
            return false;
        std::memcpy(&out, p.bytes.data(), sizeof(T));
        return true;
    }

    template <typename T>
    void AddRefusal(Answer& a, const Packet& p)
    {
        T m{};
        if (As(p, m))
            a.refusals.push_back({ p.type, m.reason, m.slot });
    }
    template <typename T>
    void AddRefusalNoSlot(Answer& a, const Packet& p)
    {
        T m{};
        if (As(p, m))
            a.refusals.push_back({ p.type, m.reason, NO_SLOT });
    }

    // 답으로 치는 종류면 a 에 적고 true. 걷기 · 능력치처럼 상관없는 종류는 false
    bool IsAnswer(MsgType type)
    {
        switch (type)
        {
        case MsgType::S2C_INVENTORY_SLOT:
        case MsgType::S2C_MONEY:
        case MsgType::S2C_GROUND_ITEM_CREATE:
        case MsgType::S2C_TRADE_STATE:
        case MsgType::S2C_USE_ITEM_FAIL:
        case MsgType::S2C_EQUIP_FAIL:
        case MsgType::S2C_ITEM_DISCARD_FAIL:
        case MsgType::S2C_SHOP_FAIL:
        case MsgType::S2C_STORAGE_FAIL:
        case MsgType::S2C_TRADE_FAIL:
        case MsgType::S2C_MAIL_RESULT:
            return true;
        default:
            return false;
        }
    }
    void ReadAnswer(Answer& a, const Packet& p)
    {
        switch (p.type)
        {
        case MsgType::S2C_INVENTORY_SLOT:
        {
            MSG_S2C_INVENTORY_SLOT m{};
            ++a.slots;
            if (!As(p, m))
                break;
            a.again += static_cast<int>(a.cells.count(m.slot));
            a.cells[m.slot] = { m.itemId, m.count };
            break;
        }
        case MsgType::S2C_MONEY:
        {
            MSG_S2C_MONEY m{};
            if (As(p, m))
                a.money.push_back(m.money);
            break;
        }
        case MsgType::S2C_GROUND_ITEM_CREATE:
        {
            MSG_S2C_GROUND_ITEM_CREATE m{};
            if (As(p, m))
                a.ground.push_back(m);
            break;
        }
        case MsgType::S2C_TRADE_STATE:
        {
            MSG_S2C_TRADE_STATE m{};
            if (As(p, m))
                a.trade.push_back(m);
            break;
        }
        case MsgType::S2C_USE_ITEM_FAIL:     AddRefusal<MSG_S2C_USE_ITEM_FAIL>(a, p); break;
        case MsgType::S2C_EQUIP_FAIL:        AddRefusal<MSG_S2C_EQUIP_FAIL>(a, p); break;
        case MsgType::S2C_ITEM_DISCARD_FAIL: AddRefusal<MSG_S2C_ITEM_DISCARD_FAIL>(a, p); break;
        case MsgType::S2C_STORAGE_FAIL:      AddRefusal<MSG_S2C_STORAGE_FAIL>(a, p); break;
        case MsgType::S2C_SHOP_FAIL:         AddRefusalNoSlot<MSG_S2C_SHOP_FAIL>(a, p); break;
        case MsgType::S2C_TRADE_FAIL:        AddRefusalNoSlot<MSG_S2C_TRADE_FAIL>(a, p); break;
        case MsgType::S2C_MAIL_RESULT:
        {
            MSG_S2C_MAIL_RESULT m{};
            if (As(p, m) && m.action == MAIL_SEND)
                a.refusals.push_back({ p.type, m.result, NO_SLOT });
            break;
        }
        default:
            break;
        }
    }

    // 답을 모은다 — firstMs 안에 첫 답(until 을 주면 그 종류)이 오면 그때부터 quietMs 더 듣는다. 장 수와 겹침까지 세려면 더 들어야 한다
    constexpr MsgType ANY_ANSWER = static_cast<MsgType>(0);
    Answer Listen(Bot& bot, int firstMs, int quietMs, MsgType until = ANY_ANSWER)
    {
        using Clock = std::chrono::steady_clock;
        Answer a;
        auto end = Clock::now() + std::chrono::milliseconds(firstMs);
        bool seen = false;
        for (;;)
        {
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - Clock::now()).count();
            const auto p = bot.WaitAny(left > 0 ? static_cast<int>(left) : 0, [](const Packet& x) { return IsAnswer(x.type); });
            if (!p)
                return a;
            ReadAnswer(a, *p);
            if (!seen && (until == ANY_ANSWER || p->type == until))
            {
                seen = true;
                end = Clock::now() + std::chrono::milliseconds(quietMs);
            }
        }
    }
    void Drain(Bot& bot, int ms) { Listen(bot, ms, ms); }   // 앞에서 온 답을 비운다 — 다음 판정과 섞이지 않게

    std::string Show(const Answer& a)
    {
        std::string s = "거절";
        if (a.refusals.empty())
            s += " 없음";
        for (const auto& r : a.refusals)
            s += " [종류 " + S(static_cast<int>(r.type)) + " 사유 " + S(r.reason) + (r.slot == NO_SLOT ? std::string() : " 칸 " + S(r.slot)) + "]";
        s += " · 칸 패킷 " + S(a.slots) + (a.slots ? " (" + Show(a.cells) + ")" : std::string());
        s += " · 돈 " + S(static_cast<int64_t>(a.money.size())) + " · 땅 " + S(static_cast<int64_t>(a.ground.size())) + " · 거래창 " + S(static_cast<int64_t>(a.trade.size()));
        return s;
    }

    // 그 사유로 거절되고 아무것도 안 바뀌었나
    bool Refused(const Answer& a, MsgType type, int reason, int slot)
    {
        return a.refusals.size() == 1 && a.refusals[0].type == type && a.refusals[0].reason == reason && a.refusals[0].slot == slot && a.NothingChanged();
    }
    bool DroppedOne(const Answer& a, int32_t item)
    {
        return a.ground.size() == 1 && a.ground[0].itemId == item && a.ground[0].count == 1 && a.ground[0].reason == GROUND_DROP;
    }

    // ── 화면 — 입장 목록에 칸 패킷을 덮어 쓴 것(웹 가방 창과 같은 길) ──
    void Apply(Cells& screen, const Answer& a)
    {
        for (const auto& [slot, cell] : a.cells)
        {
            if (cell.itemId == 0)
                screen.erase(slot);
            else
                screen[slot] = cell;
        }
    }

    // ── 요청 ──
    //   존 서버는 60초 동안 아무것도 안 보낸 연결을 끊는다(IOCPServer.h DEFAULT_IDLE_TIMEOUT_SEC). 요청마다 지금 붙은 봇 모두 심장박동을 보낸다
    std::vector<Bot*> g_bots;
    void Beat()
    {
        for (Bot* b : g_bots)
            b->Heartbeat();
    }
    template <typename T>
    void Ask(Bot& bot, const T& msg, MsgType type)
    {
        Beat();
        bot.Send(msg, type);
    }
    // 앞부분만 옛 크기로 — 머리의 크기도 옛 값이라 다음 패킷의 시작이 안 어긋난다
    template <typename T>
    void AskOld(Bot& bot, T msg, MsgType type, int oldSize)
    {
        msg.header.size = static_cast<uint16_t>(oldSize);
        msg.header.type = type;
        bot.SendRaw(&msg, static_cast<size_t>(oldSize));
    }

    SlotReq OfSlot(uint16_t slot, int32_t itemId)
    {
        SlotReq m{};
        m.slot = slot;
        m.itemId = itemId;
        return m;
    }
    CountReq OfCount(uint16_t slot, int32_t count, int32_t itemId)
    {
        CountReq m{};
        m.slot = slot;
        m.count = count;
        m.itemId = itemId;
        return m;
    }
    NpcReq OfNpc(int32_t npc, uint16_t slot, int32_t count, int32_t itemId)
    {
        NpcReq m{};
        m.npcActorId = npc;
        m.slot = slot;
        m.count = count;
        m.itemId = itemId;
        return m;
    }
    MailReq OfMail(const char16_t (&to)[CHAR_NAME_MAX_LEN], uint16_t slot, int32_t count, int32_t itemId)
    {
        MailReq m{};
        static_assert(sizeof(m.toName) == sizeof(to), "받는 사람 이름 칸");
        std::memcpy(m.toName, to, sizeof(m.toName));
        m.title[0] = u'짐';
        m.itemCount = 1;
        m.items[0].slot = slot;
        m.items[0].count = count;
        m.items[0].itemId = itemId;
        return m;
    }

    Answer Sort(Bot& bot)
    {
        Ask(bot, SortReq{}, SORT);
        return Listen(bot, ANSWER_MS, QUIET_MS, MsgType::S2C_INVENTORY_SLOT);
    }

    // ── DB ──
    int64_t DbInt(const Db& db, const std::string& sql)
    {
        const auto c = db.Row(GAME_DB, sql);
        return c.empty() ? -1 : std::atoll(c[0].c_str());
    }
    // 가방 · 창고 줄 글자 그대로(칸 · 아이템 · 개수 · 빈 칸 줄까지) — 「줄 하나까지 같은가」는 이것으로 견준다. 못 읽으면 nullopt
    std::optional<std::string> DbLines(const Db& db, int64_t id)
    {
        bool ok = false;
        std::string out = db.Run(GAME_DB, "SELECT slot, item_id, count FROM inventory WHERE character_id=" + S(id) + " ORDER BY slot;", ok);
        if (!ok)
            return std::nullopt;
        return out;
    }
    std::optional<Cells> DbCells(const Db& db, int64_t id)
    {
        const auto lines = DbLines(db, id);
        if (!lines)
            return std::nullopt;
        Cells c;
        size_t pos = 0;
        while (pos < lines->size())
        {
            size_t end = lines->find('\n', pos);
            if (end == std::string::npos)
                end = lines->size();
            int slot = 0, item = 0, count = 0;
            if (sscanf_s(lines->substr(pos, end - pos).c_str(), "%d\t%d\t%d", &slot, &item, &count) == 3)
                c[static_cast<uint16_t>(slot)] = { item, count };
            pos = end + 1;
        }
        return c;
    }
    int64_t DbMoney(const Db& db, int64_t id) { return DbInt(db, "SELECT money FROM characters WHERE character_id=" + S(id) + ";"); }
    int64_t DbMails(const Db& db, int64_t id) { return DbInt(db, "SELECT COUNT(*) FROM character_mail WHERE character_id=" + S(id) + ";"); }

    bool WaitDb(const std::function<bool()>& pred, int ms)
    {
        return TestHelp::WaitUntil([&] {
            if (pred())
                return true;
            ::Sleep(200);
            return false;
        }, ms);
    }
    // DB 의 찬 칸이 want 와 똑같아질 때까지. 마지막으로 읽은 것을 last 에 남긴다
    bool DbBecomes(const Db& db, int64_t id, const Cells& want, Cells& last)
    {
        const Cells filled = Filled(want);
        return WaitDb([&] {
            const auto c = DbCells(db, id);
            last = c ? *c : Cells{};
            return c.has_value() && Filled(last) == filled;
        }, DB_WAIT_MS);
    }

    std::string Rows(int64_t id, const Cells& c)
    {
        std::string s;
        for (const auto& [slot, cell] : c)
            s += (s.empty() ? "(" : ",(") + S(id) + "," + S(slot) + "," + S(cell.itemId) + "," + S(cell.count) + ")";
        return s;
    }

    // ── 입장 ──
    struct Person
    {
        CharLink link;
        int64_t id = 0;
        char16_t name[CHAR_NAME_MAX_LEN]{};
        std::string note;
    };

    // 계정 로그인 → 캐릭터 서버 로그인 → 만들기(StorageTest 와 같은 길)
    bool Make(Person& p, const Sandbox& sb)
    {
        char token[ACCOUNT_TOKEN_BYTES]{};
        const int acc = AccountLogin(sb.P().acc, FreshLoginName(), token, WAIT_MS);
        if (acc != static_cast<int>(AccountLoginResult::OK))
        {
            p.note = "계정 로그인 " + S(acc);
            return false;
        }
        const int login = p.link.Login(sb.P().chr, token, WAIT_MS);
        if (login != static_cast<int>(CharLoginResult::OK))
        {
            p.note = "캐릭터 서버 로그인 " + S(login);
            return false;
        }
        int made = -1;
        for (int i = 0; i < 3 && made != static_cast<int>(CharCreateResult::OK); ++i)   // 이름이 겹치면(TAKEN) 새 이름으로
        {
            FreshCharacterName(p.name);
            made = p.link.Create(0, p.name, JOB, WAIT_MS, p.id);
        }
        if (made != static_cast<int>(CharCreateResult::OK))
        {
            p.note = "만들기 " + S(made);
            return false;
        }
        return true;
    }

    struct Entered
    {
        MSG_S2C_CREATE_MY_PLAYER me{};
        bool listOk = false;
        Cells bag;   // 입장 목록(S2C_INVENTORY) — 창고 칸은 안 실린다
    };

    std::optional<Entered> AfterEnter(Bot& bot)
    {
        const auto me = bot.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS);
        if (!me)
            return std::nullopt;
        Entered e;
        e.me = *me;
        if (const auto inv = bot.WaitRaw(MSG_S2C_INVENTORY::TYPE, WAIT_MS))
        {
            for (const auto& it : InventoryEntries(*inv, e.listOk))
                e.bag[it.slot] = { it.itemId, it.count };
        }
        return e;
    }

    std::optional<Entered> EnterDev(Bot& bot, int port, int64_t id)
    {
        if (!bot.Connect(port) || !bot.EnterDev(id))
            return std::nullopt;
        return AfterEnter(bot);
    }

    std::optional<Entered> EnterTicket(Bot& bot, Person& p, int port)
    {
        char code[ENTER_TICKET_MAX_LEN]{};
        const int sel = p.link.Select(p.id, 10000, code);
        if (sel != static_cast<int>(CharSelectResult::OK))
        {
            p.note = "고르기 " + S(sel);
            return std::nullopt;
        }
        if (!bot.Connect(port) || !bot.EnterTicket(code))
        {
            p.note = "존 접속";
            return std::nullopt;
        }
        auto e = AfterEnter(bot);
        if (!e)
            p.note = "존 입장";
        return e;
    }

    // 입장 확인 — 심은 칸 그대로 받았나. 구현 전에도 통과해야 한다(여기가 실패면 시험 준비가 틀린 것)
    void CheckEntered(const char* who, const std::optional<Entered>& in, const Cells& seed, const std::string& note = "")
    {
        Check(in && in->listOk && Filled(in->bag) == WithoutStore(seed),
              std::string("준비 — ") + who + " 입장 · 심은 가방 그대로 " + (in ? Show(in->bag) : "못 들어감 " + note));
    }

    // 등장 엔트리에서 그 NPC 표 번호의 액터 번호(창고 시험과 같은 찾기). 없으면 0
    int32_t FindNpc(Bot& bot, int32_t defId)
    {
        int32_t found = 0;
        bot.WaitAny(WAIT_MS, [&](const Packet& p) {
            for (const auto& e : CreateEntries(p))
                if (e.displayChar == DISPLAY_NPC && e.defId == defId)
                {
                    found = e.playerId;
                    return true;
                }
            return false;
        });
        return found;
    }

    // a 가 신청 → b 수락 → 둘 다 거래창을 받는다
    bool OpenTrade(Bot& a, Bot& b, int32_t bActor)
    {
        Beat();
        MSG_C2S_TRADE_REQUEST req{};
        req.targetId = bActor;
        a.Send(req);
        const auto ask = b.WaitFor<MSG_S2C_TRADE_ASK>(WAIT_MS);
        if (!ask)
            return false;
        MSG_C2S_TRADE_ANSWER ans{};
        ans.requestId = ask->requestId;
        ans.accept = 1;
        b.Send(ans);
        return a.WaitFor<MSG_S2C_TRADE_STATE>(WAIT_MS).has_value() && b.WaitFor<MSG_S2C_TRADE_STATE>(WAIT_MS).has_value();
    }
    bool CancelTrade(Bot& a, Bot& b)
    {
        a.Send(MSG_C2S_TRADE_CANCEL{});
        return a.WaitFor<MSG_S2C_TRADE_END>(WAIT_MS).has_value() & b.WaitFor<MSG_S2C_TRADE_END>(WAIT_MS).has_value();
    }

    // 크기 어긋남 — 봇을 닫기 전에 더한다
    int g_mismatch = 0;
    std::string g_mismatchNote;
    void Leave(Bot& bot)
    {
        g_mismatch += bot.SizeMismatch();
        g_mismatchNote += bot.MismatchNote();
        bot.Close();
    }

    std::string Tail(const std::string& s, size_t n = 1500)
    {
        return s.size() > n ? s.substr(s.size() - n) : s;
    }
    int Finish(Sandbox& sb, ServerSet& set)
    {
        const int rc = TestHelp::Finish("bot_bag_sort");
        if (rc != 0)
        {
            std::printf("--- 존 로그 끝\n%s\n", Tail(set.Log(ZONE)).c_str());
            sb.Keep();
        }
        return rc;
    }

    // 시험 하나에 쓰는 것 묶음
    struct Env
    {
        Sandbox& sb;
        ServerSet& set;
        Db& db;
        int port;
        int mon;

        double Metric(const std::string& key) const { return set.Metric(mon, key); }   // 없으면 -1 — 새 지표가 빠지면 실패한다
        double Sorts() const { return Metric("mmo_inv_sorts_total"); }
        double DbFailed() const { return set.MetricSum(mon, "mmo_db_failed_total"); }
        bool Saved() const { return WaitDb([&] { return set.MetricSum(mon, "mmo_db_save_pending_leave") == 0; }, DB_WAIT_MS); }
    };

    // ── 심는 가방 ──
    //   소비 탭은 A 와 E 가 같다 — 금창약이 60 · 50 · 99 로 흩어져 있고 순서도 뒤섞임
    const Cells USE_MESSY = { { 100, { JERKY, 10 } }, { 101, { PILL, 20 } }, { 103, { POTION, 60 } }, { 107, { POTION, 50 } }, { 110, { POTION, 99 } } };
    const Cells USE_SORTED = { { 100, { POTION, 99 } }, { 101, { POTION, 99 } }, { 102, { POTION, 11 } }, { 103, { PILL, 20 } }, { 104, { JERKY, 10 } } };

    Cells Plus(Cells a, const Cells& b)
    {
        a.insert(b.begin(), b.end());
        return a;
    }
    const Cells A_KEEP = { { WORN, { DAGGER, 1 } }, { 500, { POTION, 7 } }, { 505, { POTION, 5 } } };   // 정리가 건드리면 안 되는 칸
    const Cells A_SEED = Plus(Plus(USE_MESSY, A_KEEP),
        { { 2, { STAFF, 1 } }, { 5, { DAGGER, 1 } }, { 9, { DAGGER, 1 } }, { 200, { TUSK, 3 } }, { 210, { HIDE, 97 } }, { 219, { HIDE, 5 } } });
    const Cells A_SORTED = Plus(Plus(USE_SORTED, A_KEEP),
        { { 0, { DAGGER, 1 } }, { 1, { DAGGER, 1 } }, { 2, { STAFF, 1 } }, { 200, { HIDE, 99 } }, { 201, { HIDE, 3 } }, { 202, { TUSK, 3 } } });
    constexpr int A_CHANGED = 16;                  // 장비 0 · 1 · 5 · 9 / 소비 100~104 · 107 · 110 / 기타 200 · 201 · 202 · 210 · 219

    const Cells T_SEED = { { 100, { JERKY, 10 } }, { 102, { POTION, 60 } }, { 105, { POTION, 50 } }, { 108, { POTION, 40 } } };
    const Cells U_SEED = { { 100, { POTION, 90 } } };
    const Cells O_SEED = { { 0, { STAFF, 1 } }, { 1, { DAGGER, 1 } }, { 100, { JERKY, 10 } }, { 101, { POTION, 20 } }, { 102, { PILL, 20 } }, { 500, { HIDE, 5 } } };
    const Cells P_SEED = { { 100, { POTION, 1 } }, { 500, { JERKY, 5 } } };

    // ── A — 8 · 1 · 12 · 14 · 10 → 15 → 13 → 7 ──
    void RunA(Env& env, int64_t id)
    {
        Bot a;
        const auto in = EnterDev(a, env.port, id);
        CheckEntered("A", in, A_SEED);
        g_bots = { &a };
        Drain(a, 300);

        Cells screen = Plus(in ? in->bag : Cells{}, Between(A_SEED, STORE_FIRST, STORE_END));   // 창고 칸은 입장 목록에 없어 심은 값으로 채운다
        const auto sums = Sums(screen);
        const auto db0 = DbCells(env.db, id);

        const Answer first = Sort(a);
        const bool sorted = first.slots > 0;
        Apply(screen, first);
        const Cells use = Between(screen, USE_FIRST, USE_END);

        // ★ 구현 전 서버에서 실패해야 할 칸 — 실행기가 이 글자를 찾으므로 다른 칸에 같은 글자를 쓰지 않는다
        Cells potions;
        for (const auto& [slot, cell] : use)
            if (cell.itemId == POTION)
                potions[slot] = cell;
        Check(potions == Cells{ { 100, { POTION, 99 } }, { 101, { POTION, 99 } }, { 102, { POTION, 11 } } },
              "정리 합치기 — 금창약 60·50·99 → 99·99·11 · 받은 소비 탭 " + Show(use) + " (기대 100=1x99 101=1x99 102=1x11, 금창약은 이 세 칸뿐)");

        Cells db1;
        const bool savedA = DbBecomes(env.db, id, screen, db1);
        Check(sorted && db0 && Sums(*db0) == sums && savedA && Sums(screen) == sums && Sums(db1) == sums,
              "1 총합 보존 — 정리 앞 " + Show(sums) + " · 뒤 화면 " + Show(Sums(screen)) + " · 뒤 DB " + Show(Sums(db1)) + " · 정리 패킷 " + S(first.slots));
        Check(Filled(screen) == A_SORTED, "12 순서 — 탭마다 아이템 번호 순 · 장비 한 칸 하나 · 받은 " + Show(screen) + " (기대 " + Show(A_SORTED) + ")");
        Check(first.slots == A_CHANGED && first.again == 0 && first.cells.count(2) == 0,
              "14 바뀐 칸만 한 장씩 — 칸 패킷 " + S(first.slots) + " · 겹친 칸 " + S(first.again) + " · 장비 2번 " + (first.cells.count(2) ? "옴" : "없음") +
              " (기대 16 · 0 · 없음)");
        const bool keptWire = !Touched(first.cells, WORN, WORN + 1) && !Touched(first.cells, STORE_FIRST, STORE_END);
        Check(sorted && keptWire && Is(db1, WORN, DAGGER, 1) && Is(db1, 500, POTION, 7) && Is(db1, 505, POTION, 5),
              std::string("10 안 건드릴 칸 — 착용 900 · 창고 500 · 505 패킷 ") + (keptWire ? "없음" : "옴") + " · DB " +
              Show(Plus(Between(db1, STORE_FIRST, STORE_END), Between(db1, WORN, WORN + 1))) + " (기대 500=1x7 505=1x5 900=4x1 · 정리 패킷이 왔을 때만)");

        // 15 — 13의 버리기보다 먼저(버리면 칸이 바뀐다)
        const double sorts0 = env.Sorts();
        Ask(a, SortReq{}, SORT);
        const Answer again = Listen(a, QUIET_MS, QUIET_MS);
        const double sorts1 = env.Sorts();
        Check(again.Silent() && sorts0 >= 0 && sorts1 == sorts0 + 1,
              "15 두 번째 정리 — " + Show(again) + " · 정리 요청 수 " + S(static_cast<int64_t>(sorts0)) + " → " + S(static_cast<int64_t>(sorts1)) + " (기대 패킷 0 · +1)");

        // 13 — 정리 전의 104 는 빈 칸이었다
        Ask(a, OfCount(104, 1, JERKY), MsgType::C2S_ITEM_DISCARD);
        const Answer drop = Listen(a, ANSWER_MS, QUIET_MS);
        Apply(screen, drop);
        Check(drop.slots == 1 && Is(drop.cells, 104, JERKY, 9) && DroppedOne(drop, JERKY) && drop.refusals.empty(),
              "13 정리 뒤 칸 번호로 육포 1개 버리기 — " + Show(drop) + " (기대 104=43x9 · 땅 육포 1)");

        // 7
        Leave(a);
        g_bots.clear();
        Check(env.Saved(), "7 A 나간 뒤 남은 저장 0");
        Cells want = A_SORTED;
        want[104].count = 9;
        Cells db2;
        const bool same = DbBecomes(env.db, id, want, db2);
        int zeroRows = 0;
        for (const uint16_t slot : { 5, 9, 107, 110, 210, 219 })
            zeroRows += db2.count(slot) && db2[slot].itemId == 0 ? 1 : 0;
        Check(same && zeroRows == 6, "7 DB = 정리 뒤 칸(버린 1개를 뺀 값) " + Show(db2) + " · 비운 칸 여섯 중 item_id 0 인 줄 " + S(zeroRows) + " (기대 6)");
        Bot b;
        const auto in2 = EnterDev(b, env.port, id);
        Check(sorted && in2 && in2->listOk && Filled(in2->bag) == WithoutStore(want),
              "7 다시 입장 — 입장 목록 " + (in2 ? Show(in2->bag) : std::string("못 들어감")) + " (기대 " + Show(WithoutStore(want)) + " · 정리 패킷이 왔을 때만)");
        Leave(b);
        const double skipped = env.set.MetricSum(env.mon, "mmo_inv_load_skipped_total");
        Check(env.DbFailed() == 0 && skipped == 0, "7 DB 저장 실패 " + S(static_cast<int64_t>(env.DbFailed())) + " · 불러올 때 건너뛴 줄 " + S(static_cast<int64_t>(skipped)) + " (기대 0 · 0)");
    }

    // ── T · U — 5 거래 중 정리 ──
    void RunTrade(Env& env, int64_t idT, int64_t idU)
    {
        Bot t, u;
        const auto inT = EnterDev(t, env.port, idT);
        const auto inU = EnterDev(u, env.port, idU);
        CheckEntered("T", inT, T_SEED);
        CheckEntered("U", inU, U_SEED);
        g_bots = { &t, &u };
        Drain(t, 300);
        Drain(u, 50);
        Cells screenT = inT ? inT->bag : Cells{};
        Cells screenU = inU ? inU->bag : Cells{};
        const int64_t before = Sums(screenT)[POTION] + Sums(screenU)[POTION];

        const bool opened = OpenTrade(t, u, inU ? inU->me.playerId : 0);
        Ask(t, OfCount(105, 20, POTION), MsgType::C2S_TRADE_OFFER);
        const bool offered = t.WaitFor<MSG_S2C_TRADE_STATE>(WAIT_MS, [](const MSG_S2C_TRADE_STATE& m) { return m.mine.count == 1; }).has_value();
        Check(opened && offered, "준비 — T 가 U 와 거래창을 열고 105 의 금창약 50 중 20 을 올림");
        Drain(t, 100);

        const Answer in = Sort(t);
        Apply(screenT, in);
        const bool sorted = in.slots > 0;
        const Cells want = { { 100, { POTION, 99 } }, { 101, { POTION, 1 } }, { 102, { JERKY, 10 } }, { 105, { POTION, 50 } } };
        Check(in.slots == 4 && in.again == 0 && in.cells.count(105) == 0 && Filled(screenT) == want,
              "5 거래 중 정리 — 올린 105 는 그대로 · 칸 패킷 " + S(in.slots) + " · 105 패킷 " + (in.cells.count(105) ? "옴" : "없음") + " · 화면 " + Show(screenT) +
              " (기대 4 · 없음 · " + Show(want) + ")");

        Beat();
        t.Send(MSG_C2S_TRADE_COMMIT{});
        u.Send(MSG_C2S_TRADE_COMMIT{});
        const auto endT = t.WaitFor<MSG_S2C_TRADE_END>(WAIT_MS);
        const auto endU = u.WaitFor<MSG_S2C_TRADE_END>(WAIT_MS);
        Apply(screenT, Listen(t, QUIET_MS, QUIET_MS));
        Apply(screenU, Listen(u, QUIET_MS, QUIET_MS));
        const int64_t after = Sums(screenT)[POTION] + Sums(screenU)[POTION];
        Check(sorted && endT && endU && endT->reason == TRADE_DONE && endU->reason == TRADE_DONE && Is(screenT, 105, POTION, 30) &&
              Filled(screenU) == Cells{ { 100, { POTION, 99 } }, { 101, { POTION, 11 } } } && before == 240 && after == 240,
              "5 정리 뒤 거래 성사 — 끝 사유 " + S(endT ? endT->reason : -1) + "," + S(endU ? endU->reason : -1) + " · T " + Show(screenT) + " · U " + Show(screenU) +
              " · 금창약 합 " + S(before) + " → " + S(after) + " (기대 0,0 · T 105=1x30 · U 100=1x99 101=1x11 · 240 → 240 · 정리 패킷이 왔을 때만)");

        const Answer last = Sort(t);
        Apply(screenT, last);
        const Cells done = { { 100, { POTION, 99 } }, { 101, { POTION, 31 } }, { 102, { JERKY, 10 } } };
        Check(last.slots == 2 && last.again == 0 && Filled(screenT) == done,
              "5 거래가 끝난 뒤 다시 정리 — 칸 패킷 " + S(last.slots) + " · 화면 " + Show(screenT) + " (기대 2 · " + Show(done) + " — 잠금이 풀림)");
        Cells dbT, dbU;
        const bool same = DbBecomes(env.db, idT, screenT, dbT) & DbBecomes(env.db, idU, screenU, dbU);
        Check(sorted && same && Sums(dbT)[POTION] + Sums(dbU)[POTION] == 240,
              "5 DB T " + Show(dbT) + " · U " + Show(dbU) + " · 금창약 합 " + S(Sums(dbT)[POTION] + Sums(dbU)[POTION]) + " (기대 화면과 같음 · 240 · 정리 패킷이 왔을 때만)");
        Leave(t);
        Leave(u);
        g_bots.clear();
    }

    // ── F — 11 꽉 찬 탭에 한꺼번에 20번 ──
    void RunFull(Env& env, int64_t id, const Cells& seed)
    {
        Bot f;
        const auto in = EnterDev(f, env.port, id);
        CheckEntered("F", in, seed);
        g_bots = { &f };
        Drain(f, 300);
        Cells screen = in ? in->bag : Cells{};

        SortReq batch[F_SORTS]{};
        for (auto& m : batch)
        {
            m.header.size = sizeof(SortReq);
            m.header.type = SORT;
        }
        f.SendRaw(batch, sizeof(batch));
        const Answer a = Listen(f, ANSWER_MS, QUIET_MS, MsgType::S2C_INVENTORY_SLOT);
        Apply(screen, a);
        Cells want;
        for (uint16_t s = USE_FIRST; s < USE_END; ++s)
            want[s] = { s < USE_FIRST + 10 ? POTION : PILL, 99 };
        Cells db;
        const bool same = DbBecomes(env.db, id, screen, db);
        Check(a.slots == 10 && a.again == 0 && Filled(screen) == want && same && Sums(db)[POTION] == 990 && Sums(db)[PILL] == 990,
              "11 꽉 찬 탭 · 정리 20번 한꺼번에 — 칸 패킷 " + S(a.slots) + " · 화면 " + Show(screen) + " · DB 합 " + Show(Sums(db)) +
              " (기대 10 · 100~109=1x99 · 110~119=5x99 · 1:990 5:990)");
        Leave(f);
        g_bots.clear();
    }

    // ── D — 17 빈 가방 ──
    void RunEmpty(Env& env, int64_t id)
    {
        Bot d;
        const auto in = EnterDev(d, env.port, id);
        CheckEntered("D", in, Cells{});
        g_bots = { &d };
        Drain(d, 300);
        const double sorts0 = env.Sorts();
        Ask(d, SortReq{}, SORT);
        const Answer a = Listen(d, QUIET_MS, QUIET_MS);
        const double sorts1 = env.Sorts();
        Check(a.Silent() && sorts0 >= 0 && sorts1 == sorts0 + 1,
              "17 빈 가방 정리 — " + Show(a) + " · 정리 요청 수 " + S(static_cast<int64_t>(sorts0)) + " → " + S(static_cast<int64_t>(sorts1)) + " (기대 패킷 0 · +1)");
        Ask(d, OfSlot(USE_FIRST, POTION), MsgType::C2S_USE_ITEM);
        const Answer use = Listen(d, ANSWER_MS, QUIET_MS);
        Check(Refused(use, MsgType::S2C_USE_ITEM_FAIL, USE_EMPTY, USE_FIRST), "17 그 뒤 빈 칸 쓰기에 답이 옴 — " + Show(use) + " (기대 사유 1 · 칸 100 = 연결 유지)");
        Leave(d);
        g_bots.clear();
    }

    // ── O · P — 2 → 3 → 4 → 9 → 16 ──
    void RunNumbers(Env& env)
    {
        Person po, pp;
        const bool made = Make(po, env.sb) && Make(pp, env.sb);
        Check(made, "준비 — O · P 계정 로그인 · 캐릭터 만들기 " + po.note + pp.note);
        const std::string ids = S(po.id) + "," + S(pp.id);
        std::string err;
        // 체력 1 — 맞는 번호로 쓰기(4 · 9)가 FULL_HP 로 막히지 않게
        const bool seeded = made && env.db.Exec(GAME_DB,
            "INSERT INTO characters (character_id,x,y,map_id,level,exp,hp,mp,money,owner_zone,owner_seq) VALUES "
            "(" + S(po.id) + ",67,40,0,5,0,1,-1," + S(O_MONEY) + ",0,0),(" + S(pp.id) + ",69,40,0,5,0,1,-1,0,0,0) "
            "ON DUPLICATE KEY UPDATE x=VALUES(x), y=VALUES(y), map_id=0, level=VALUES(level), hp=VALUES(hp), money=VALUES(money);\n"
            "DELETE FROM inventory WHERE character_id IN (" + ids + ");\n"
            "INSERT INTO inventory (character_id, slot, item_id, count) VALUES " + Rows(po.id, O_SEED) + "," + Rows(pp.id, P_SEED) + ";\n",
            &err);
        Check(seeded, "준비 — O · P 심기 " + err);

        Bot o, p;
        const auto inO = EnterTicket(o, po, env.port);
        const auto inP = EnterTicket(p, pp, env.port);
        CheckEntered("O", inO, O_SEED, po.note);
        CheckEntered("P", inP, P_SEED, pp.note);
        g_bots = { &o, &p };
        const int32_t keeper = FindNpc(o, KEEPER);
        Check(keeper != 0, "준비 — O 에게 주막 주모가 보임 (액터 " + S(keeper) + ")");
        Drain(o, 300);
        Drain(p, 50);
        Cells so = Plus(inO ? inO->bag : Cells{}, Between(O_SEED, STORE_FIRST, STORE_END));
        Cells sp = Plus(inP ? inP->bag : Cells{}, Between(P_SEED, STORE_FIRST, STORE_END));

        // ── 2 준비 — 정리하고, 창고 500 도 다른 아이템으로 바꿔 놓는다 ──
        const Answer sort = Sort(o);
        Apply(so, sort);
        Ask(o, OfNpc(keeper, 500, 5, HIDE), MsgType::C2S_STORAGE_TAKE);
        Apply(so, Listen(o, ANSWER_MS, QUIET_MS));
        Ask(o, OfNpc(keeper, 102, 3, JERKY), MsgType::C2S_STORAGE_PUT);
        Apply(so, Listen(o, ANSWER_MS, QUIET_MS));
        const Cells ready = { { 0, { DAGGER, 1 } }, { 1, { STAFF, 1 } }, { 100, { POTION, 20 } }, { 101, { PILL, 20 } }, { 102, { JERKY, 7 } }, { 200, { HIDE, 5 } }, { 500, { JERKY, 3 } } };
        Cells dbReady;
        const bool readySaved = DbBecomes(env.db, po.id, so, dbReady);
        Check(sort.slots == 5 && Filled(so) == ready && readySaved,
              "2 준비 — O 정리(칸 패킷 " + S(sort.slots) + ") · 창고에서 뱀 가죽 찾고 육포 3 맡김 · 화면 " + Show(so) + " (기대 5 · " + Show(ready) + " · DB 도 같음)");
        const auto lines0 = DbLines(env.db, po.id);
        const int64_t money0 = DbMoney(env.db, po.id);

        // ── 2 정리 전 화면의 번호로 여덟 요청 ──
        int refused = 0;   // 거절이 제대로 온 요청 수 — 3의 조건
        const auto stale = [&](const std::string& what, const Answer& a, MsgType type, int reason, int slot, bool more = true) {
            const bool ok = Refused(a, type, reason, slot) && more;
            refused += ok ? 1 : 0;
            Apply(so, a);
            Check(ok, "2 옛 번호로 " + what + " → 거절 · " + Show(a) + " (기대 사유 " + S(reason) + (slot == NO_SLOT ? std::string() : " · 칸 " + S(slot)) + " · 바뀐 것 없음)");
        };
        Drain(o, 50);
        Ask(o, OfSlot(100, JERKY), MsgType::C2S_USE_ITEM);
        stale("쓰기 — 100 에 육포(지금 금창약)", Listen(o, ANSWER_MS, QUIET_MS), MsgType::S2C_USE_ITEM_FAIL, USE_CHANGED, 100);
        Ask(o, OfSlot(0, STAFF), MsgType::C2S_EQUIP);
        stale("끼우기 — 0 에 지팡이(지금 단검)", Listen(o, ANSWER_MS, QUIET_MS), MsgType::S2C_EQUIP_FAIL, EQUIP_CHANGED, 0);
        Ask(o, OfCount(100, 1, JERKY), MsgType::C2S_ITEM_DISCARD);
        stale("버리기 — 100 에 육포(지금 금창약)", Listen(o, ANSWER_MS, QUIET_MS), MsgType::S2C_ITEM_DISCARD_FAIL, DISCARD_CHANGED, 100);
        Ask(o, OfNpc(keeper, 102, 1, PILL), MsgType::C2S_SHOP_SELL);
        stale("팔기 — 102 에 조식환(지금 육포)", Listen(o, ANSWER_MS, QUIET_MS), MsgType::S2C_SHOP_FAIL, SHOP_CHANGED, NO_SLOT);
        Ask(o, OfNpc(keeper, 101, 1, POTION), MsgType::C2S_STORAGE_PUT);
        stale("창고 맡기기 — 101 에 금창약(지금 조식환)", Listen(o, ANSWER_MS, QUIET_MS), MsgType::S2C_STORAGE_FAIL, STORAGE_CHANGED, 101);
        Ask(o, OfNpc(keeper, 500, 1, HIDE), MsgType::C2S_STORAGE_TAKE);
        stale("창고 찾기 — 500 에 뱀 가죽(지금 육포)", Listen(o, ANSWER_MS, QUIET_MS), MsgType::S2C_STORAGE_FAIL, STORAGE_CHANGED, 500);

        const bool opened = OpenTrade(o, p, inP ? inP->me.playerId : 0);
        Check(opened, "2 준비 — O 가 P 와 거래창을 엶");
        Drain(o, 50);
        Ask(o, OfCount(102, 1, PILL), MsgType::C2S_TRADE_OFFER);
        {
            const Answer a = Listen(o, ANSWER_MS, QUIET_MS);
            // 거절 뒤에는 거래창이 안 오므로, 돈 1 을 올려 온 거래창으로 올린 줄 수를 읽는다
            MSG_C2S_TRADE_MONEY m{};
            m.amount = 1;
            o.Send(m);
            const auto st = o.WaitFor<MSG_S2C_TRADE_STATE>(WAIT_MS, [](const MSG_S2C_TRADE_STATE& x) { return x.mine.money == 1; });
            stale("거래 올리기 — 102 에 조식환(지금 육포) · 그 뒤 거래창의 올린 줄 " + S(st ? st->mine.count : -1) + "(기대 0)", a,
                  MsgType::S2C_TRADE_FAIL, TRADE_CHANGED, NO_SLOT, st && st->mine.count == 0);
        }
        Check(CancelTrade(o, p), "2 준비 — 거래 취소");
        Drain(o, 100);
        Drain(p, 50);
        Ask(o, OfMail(pp.name, 100, 1, JERKY), MsgType::C2S_MAIL_SEND);
        stale("우편 첨부 — 100 에 육포(지금 금창약)", Listen(o, MAIL_WAIT_MS, QUIET_MS, MsgType::S2C_MAIL_RESULT), MsgType::S2C_MAIL_RESULT, MAIL_BAG_CHANGED, NO_SLOT);

        // ── 3 DB 그대로 ──
        ::Sleep(1000);   // 거절 뒤 저장이 있다면 실릴 시간 — 있으면 안 된다
        {
            const auto lines = DbLines(env.db, po.id);
            const int64_t money = DbMoney(env.db, po.id), mails = DbMails(env.db, pp.id);
            const bool sameLines = lines0 && lines && !lines->empty() && *lines == *lines0;
            Check(refused == 8 && sameLines && money0 == O_MONEY && money == money0 && mails == 0,
                  "3 거절 뒤 DB 그대로 — 거절된 요청 " + S(refused) + " · O 가방 · 창고 줄 " + (sameLines ? "같음" : "다름") + " · 돈 " + S(money0) + " → " + S(money) +
                  " · P 우편 " + S(mails) + "줄 (기대 8 · 같음 · 1000 → 1000 · 0)");
        }

        // ── 4 정리 없이도 — 다 쓴 칸에 다른 아이템이 들어온 경우 ──
        //   줍기 대신 창고 찾기로 채운다 — 땅의 남의 것은 저장이 확정돼야 주울 수 있어 때를 맞추기 어렵다. 칸이 채워지는 결과는 같다
        Drain(p, 50);
        Ask(p, OfSlot(100, POTION), MsgType::C2S_USE_ITEM);
        Apply(sp, Listen(p, ANSWER_MS, QUIET_MS));
        const bool used = Empty(sp, 100);
        Ask(p, OfNpc(keeper, 500, 5, JERKY), MsgType::C2S_STORAGE_TAKE);
        Apply(sp, Listen(p, ANSWER_MS, QUIET_MS));
        const Cells jerkyOnly = { { 100, { JERKY, 5 } } };
        Check(used && Filled(sp) == jerkyOnly, "4 준비 — P 가 마지막 금창약을 쓰고 그 칸에 창고의 육포 5 가 들어옴 · 화면 " + Show(sp) + " (기대 100=43x5)");
        Ask(p, OfCount(100, 1, POTION), MsgType::C2S_ITEM_DISCARD);
        {
            const Answer a = Listen(p, ANSWER_MS, QUIET_MS);
            Apply(sp, a);
            Cells db;
            const bool same = DbBecomes(env.db, pp.id, jerkyOnly, db);
            Check(Refused(a, MsgType::S2C_ITEM_DISCARD_FAIL, DISCARD_CHANGED, 100) && same,
                  "4 정리 없이도 — 금창약을 버린다고 보냈는데 칸엔 육포 → 거절 · " + Show(a) + " · DB " + Show(db) + " (기대 사유 5 · 칸 100 · 바뀐 것 없음 · 육포 5 그대로)");
        }
        Drain(o, 100);   // P 쪽에서 땅에 놓인 것이 있으면 O 도 받는다

        // ── 9 맞는 번호는 통과 ──
        //   구현 전 서버에서는 2가 이미 처리돼 칸이 달라져 있으므로 실패할 수 있다 — 구현 뒤의 대조다
        const auto good = [&](const std::string& what, const Answer& a, bool ok) {
            Apply(so, a);
            Check(ok, "9 맞는 번호로 " + what + " · " + Show(a));
        };
        Ask(o, OfSlot(100, POTION), MsgType::C2S_USE_ITEM);
        {
            const Answer a = Listen(o, ANSWER_MS, QUIET_MS);
            good("쓰기 100 (기대 100=1x19)", a, a.refusals.empty() && a.slots == 1 && Is(a.cells, 100, POTION, 19));
        }
        Ask(o, OfSlot(0, DAGGER), MsgType::C2S_EQUIP);
        {
            const Answer a = Listen(o, ANSWER_MS, QUIET_MS);
            good("끼우기 0 (기대 0 빔 · 900=4x1)", a, a.refusals.empty() && a.slots == 2 && a.cells.count(0) && Empty(a.cells, 0) && Is(a.cells, WORN, DAGGER, 1));
        }
        Ask(o, OfCount(102, 1, JERKY), MsgType::C2S_ITEM_DISCARD);
        {
            const Answer a = Listen(o, ANSWER_MS, QUIET_MS);
            good("버리기 102 (기대 102=43x6 · 땅 육포 1)", a, a.refusals.empty() && a.slots == 1 && Is(a.cells, 102, JERKY, 6) && DroppedOne(a, JERKY));
        }
        int64_t money = O_MONEY;
        Ask(o, OfNpc(keeper, 101, 1, PILL), MsgType::C2S_SHOP_SELL);
        {
            const Answer a = Listen(o, ANSWER_MS, QUIET_MS);
            const int64_t now = a.money.empty() ? -1 : a.money.back();
            good("팔기 101 (기대 101=5x19 · 돈 " + S(money) + " 보다 늘어남 · 받은 돈 " + S(now) + ")", a, a.refusals.empty() && a.slots == 1 && Is(a.cells, 101, PILL, 19) && now > money);
            if (now >= 0)
                money = now;
        }
        Ask(o, OfNpc(keeper, 101, 1, PILL), MsgType::C2S_STORAGE_PUT);
        {
            const Answer a = Listen(o, ANSWER_MS, QUIET_MS);
            good("창고 맡기기 101 (기대 101=5x18 · 501=5x1)", a, a.refusals.empty() && a.slots == 2 && Is(a.cells, 101, PILL, 18) && Is(a.cells, 501, PILL, 1));
        }
        Ask(o, OfNpc(keeper, 500, 1, JERKY), MsgType::C2S_STORAGE_TAKE);
        {
            const Answer a = Listen(o, ANSWER_MS, QUIET_MS);
            good("창고 찾기 500 (기대 500=43x2 · 102=43x7)", a, a.refusals.empty() && a.slots == 2 && Is(a.cells, 500, JERKY, 2) && Is(a.cells, 102, JERKY, 7));
        }
        {
            const bool again = OpenTrade(o, p, inP ? inP->me.playerId : 0);
            Drain(o, 50);
            Ask(o, OfCount(102, 1, JERKY), MsgType::C2S_TRADE_OFFER);
            const Answer a = Listen(o, ANSWER_MS, QUIET_MS);
            const bool line = a.trade.size() == 1 && a.trade[0].mine.count == 1 && a.trade[0].mine.items[0].slot == 102 && a.trade[0].mine.items[0].itemId == JERKY && a.trade[0].mine.items[0].count == 1;
            const bool ended = CancelTrade(o, p);
            const Answer after = Listen(o, QUIET_MS, QUIET_MS);
            good("거래 올리기 102 (기대 거래창 1줄 102=43x1 · 취소하면 칸 패킷 없음)", a, again && a.refusals.empty() && a.slots == 0 && line && ended && after.slots == 0);
        }
        Drain(p, 50);
        Ask(o, OfMail(pp.name, 100, 1, POTION), MsgType::C2S_MAIL_SEND);
        {
            const Answer a = Listen(o, MAIL_WAIT_MS, QUIET_MS, MsgType::S2C_MAIL_RESULT);
            const int64_t now = a.money.empty() ? -1 : a.money.back();
            const bool sent = a.refusals.size() == 1 && a.refusals[0].type == MsgType::S2C_MAIL_RESULT && a.refusals[0].reason == MAIL_OK;
            const auto row = env.db.Row(GAME_DB, "SELECT COUNT(*), COALESCE(MAX(HEX(attach)),'') FROM character_mail WHERE character_id=" + S(pp.id) + ";");
            // 첨부 형식(MailAttach.h) = [판 1][칸 수 1][아이템 1 · i32][개수 1 · i32]
            const bool mail = row.size() == 2 && row[0] == "1" && row[1] == "01010100000001000000";
            good("우편 첨부 100 (기대 결과 0 · 100=1x18 · 돈 " + S(money - MAIL_FEE) + " · P 우편 1줄에 금창약 1) · 받은 돈 " + S(now) + " · P 우편 " +
                 (row.size() == 2 ? row[0] + "줄 " + row[1] : std::string("못 읽음")), a,
                 sent && a.slots == 1 && Is(a.cells, 100, POTION, 18) && now == money - MAIL_FEE && mail);
        }
        const Cells after9 = { { 1, { STAFF, 1 } }, { 100, { POTION, 18 } }, { 101, { PILL, 18 } }, { 102, { JERKY, 7 } }, { 200, { HIDE, 5 } }, { 500, { JERKY, 2 } }, { 501, { PILL, 1 } }, { WORN, { DAGGER, 1 } } };
        {
            Cells db;
            const bool same = DbBecomes(env.db, po.id, after9, db);
            Check(same && Filled(so) == after9, "9 여덟 번 뒤 O 화면 " + Show(so) + " · DB " + Show(Filled(db)) + " (기대 둘 다 " + Show(after9) + ")");
        }

        // ── 16 번호 0 · 음수 · 옛 크기 ──
        for (const int32_t odd : { 0, -1 })
        {
            Ask(o, OfCount(102, 1, odd), MsgType::C2S_ITEM_DISCARD);
            const Answer a = Listen(o, ANSWER_MS, QUIET_MS);
            Apply(so, a);
            Check(Refused(a, MsgType::S2C_ITEM_DISCARD_FAIL, DISCARD_CHANGED, 102), "16 번호 " + S(odd) + " 로 버리기 → 확인을 건너뛰지 않고 거절 · " + Show(a) + " (기대 사유 5 · 칸 102)");
        }
        const double errors0 = env.set.MetricSum(env.mon, "mmo_packet_errors_total");
        Beat();
        AskOld(o, OfSlot(100, POTION), MsgType::C2S_USE_ITEM, OLD_SLOT);
        AskOld(o, OfSlot(1, STAFF), MsgType::C2S_EQUIP, OLD_SLOT);
        AskOld(o, OfCount(102, 1, JERKY), MsgType::C2S_ITEM_DISCARD, OLD_COUNT);
        AskOld(o, OfNpc(keeper, 101, 1, PILL), MsgType::C2S_SHOP_SELL, OLD_NPC);
        AskOld(o, OfCount(102, 1, JERKY), MsgType::C2S_TRADE_OFFER, OLD_COUNT);
        AskOld(o, OfNpc(keeper, 101, 1, PILL), MsgType::C2S_STORAGE_PUT, OLD_NPC);
        AskOld(o, OfNpc(keeper, 500, 1, JERKY), MsgType::C2S_STORAGE_TAKE, OLD_NPC);
        AskOld(o, OfMail(pp.name, 100, 1, POTION), MsgType::C2S_MAIL_SEND, OLD_MAIL);
        {
            const Answer a = Listen(o, 1000, 1000);
            Apply(so, a);
            const double errors1 = env.set.MetricSum(env.mon, "mmo_packet_errors_total");
            Check(a.Silent() && errors0 >= 0 && errors1 == errors0 + 8,
                  "16 옛 크기 여덟 → 답 없이 버려짐 · " + Show(a) + " · 존 오류 수 " + S(static_cast<int64_t>(errors0)) + " → " + S(static_cast<int64_t>(errors1)) + " (기대 답 없음 · +8)");
        }
        Ask(o, OfSlot(EMPTY_SLOT, POTION), MsgType::C2S_USE_ITEM);
        {
            const Answer a = Listen(o, ANSWER_MS, QUIET_MS);
            Cells db;
            const bool same = DbBecomes(env.db, po.id, after9, db);
            Check(Refused(a, MsgType::S2C_USE_ITEM_FAIL, USE_EMPTY, EMPTY_SLOT) && same,
                  "16 그 뒤 빈 칸 쓰기에 답이 옴 · " + Show(a) + " · O DB " + (same ? "그대로" : "바뀜 " + Show(Filled(db))) + " (기대 사유 1 · 칸 119 = 연결 유지 · 그대로)");
        }
        Leave(o);
        Leave(p);
        g_bots.clear();
        g_mismatch += po.link.Wire().SizeMismatch() + pp.link.Wire().SizeMismatch();
        po.link.Close();
        pp.link.Close();
    }

    // ── 18 지표 대조 — 존 서버를 죽이기 전에 읽는다(갓 띄운 서버라 처음 값은 0) ──
    void CheckMetrics(Env& env)
    {
        struct Want
        {
            const char* what;
            const char* key;
            int value;
        };
        const Want wants[] = {
            { "정리 요청(A 2 · T 2 · F 20 · D 1 · O 1)", "mmo_inv_sorts_total", 26 },
            { "정리로 바뀐 칸(A 16 · T 4 + 2 · F 10 · O 5)", "mmo_inv_sort_slots_changed_total", 37 },
            { "번호 거절 — 쓰기", "mmo_inv_use_rejected_total{reason=\"item_changed\"}", 1 },
            { "번호 거절 — 끼우기", "mmo_equip_rejected_total{reason=\"item_changed\"}", 1 },
            { "번호 거절 — 버리기(O 1 · P 1 · 번호 0 과 -1)", "mmo_inv_discard_rejected_total{reason=\"item_changed\"}", 4 },
            { "번호 거절 — 팔기", "mmo_shop_rejected_total{reason=\"item_changed\"}", 1 },
            { "번호 거절 — 창고(맡기기 1 · 찾기 1)", "mmo_storage_rejected_total{reason=\"item_changed\"}", 2 },
            { "번호 거절 — 거래 올리기", "mmo_trade_fail_total{reason=\"item_changed\"}", 1 },
            { "번호 거절 — 우편", "mmo_mail_rejected_total{reason=\"bag_changed\"}", 1 },
        };
        for (const auto& w : wants)
        {
            const double v = env.Metric(w.key);
            Check(v == w.value, std::string("18 지표 ") + w.what + " = " + S(static_cast<int64_t>(v)) + " (기대 " + S(w.value) + " · -1 이면 지표가 없음)");
        }
        Check(g_mismatch == 0, "18 크기가 어긋난 패킷 " + S(g_mismatch) + " " + g_mismatchNote);
        Check(env.DbFailed() == 0, "18 DB 저장 실패 " + S(static_cast<int64_t>(env.DbFailed())) + " (기대 0)");
    }

    // ── E — 6 정리 직후 강제 종료 ──
    void RunKill(Env& env, int64_t id)
    {
        {
            Bot e;
            const auto in = EnterDev(e, env.port, id);
            CheckEntered("E", in, USE_MESSY);
            Drain(e, 300);
            e.Send(SortReq{}, SORT);
            int got = 0;
            while (got < 7 && e.WaitFor<MSG_S2C_INVENTORY_SLOT>(ANSWER_MS))
                ++got;
            const bool killed = env.set.Kill(ZONE);   // 칸 일곱을 받은 즉시 — 저장이 떠 있거나 아직 안 실렸을 때
            ::Sleep(QUIET_MS);                        // 죽은 연결의 트랜잭션을 DB 가 되돌릴 시간
            const auto db = DbCells(env.db, id);
            const Cells use = db ? Between(*db, USE_FIRST, USE_END) : Cells{};
            const char* which = use == USE_SORTED ? "정리 뒤" : use == USE_MESSY ? "정리 전" : "섞임";
            Check(got == 7 && killed && (use == USE_SORTED || use == USE_MESSY),
                  "6 정리 패킷 " + S(got) + "장을 받은 즉시 존 서버 강제 종료 → DB 소비 탭 = " + which + " · " + Show(use) + " (기대 7 · 정리 전 또는 정리 뒤와 똑같음)");
            g_mismatch += e.SizeMismatch();
        }
        const bool up = env.set.Start(ZONE, env.mon, 30000);
        Bot e2;
        const auto in2 = up ? EnterDev(e2, env.port, id) : std::nullopt;
        const auto db = DbCells(env.db, id);
        Check(in2 && in2->listOk && db && !in2->bag.empty() && Filled(in2->bag) == WithoutStore(*db),
              "6 다시 띄워 입장 — 입장 목록 " + (in2 ? Show(in2->bag) : std::string("못 들어감")) + " (기대 DB 와 같음 " + (db ? Show(Filled(*db)) : std::string("못 읽음")) + ")");
        Check(e2.SizeMismatch() == 0 && env.DbFailed() == 0, "6 다시 띄운 서버 — 크기 어긋남 " + S(e2.SizeMismatch()) + " · DB 저장 실패 " + S(static_cast<int64_t>(env.DbFailed())) + " (기대 0 · 0)");
    }
}

int main()
{
    Sandbox sb("bag_sort");
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);   // O · P 밖의 사람
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty(), "격리 폴더 준비 (개발용 입장 켬)");

    ServerSet set(sb);
    const bool up = set.Start(ACCOUNT, sb.P().accMon) && set.Start(CHARACTER, sb.P().chrMon) &&
                    set.Start(WORLD, sb.P().worldMon) && set.Start(ZONE, sb.P().zoneMon, 30000);
    Check(up, "서버 넷 기동 (계정 · 캐릭터 · 월드 · 존)");
    if (!up)
        return Finish(sb, set);

    // ── 심기 — 개발용 입장 여섯. 모두 맵 0 · 막힌 칸이 아닌 자리(BlockTable.csv) ──
    const int64_t idA = TestCharacterId(TEST_NO, 1), idT = TestCharacterId(TEST_NO, 2), idU = TestCharacterId(TEST_NO, 3);
    const int64_t idF = TestCharacterId(TEST_NO, 4), idD = TestCharacterId(TEST_NO, 5), idE = TestCharacterId(TEST_NO, 6);
    Cells full;   // F — 소비 20칸 다 참. 조식환과 금창약이 한 칸씩 번갈아
    for (uint16_t s = USE_FIRST; s < USE_END; ++s)
        full[s] = { s % 2 ? POTION : PILL, 99 };
    const std::string ids = S(idA) + "," + S(idT) + "," + S(idU) + "," + S(idF) + "," + S(idD) + "," + S(idE);
    Db db;
    std::string err;
    const bool seeded = db.Exec(GAME_DB,
        "DELETE FROM inventory WHERE character_id IN (" + ids + ");\n"
        "DELETE FROM characters WHERE character_id IN (" + ids + ");\n"
        "INSERT INTO characters (character_id, x, y, map_id, level, exp, job, money) VALUES "
        "(" + S(idA) + ",20,20,0,1,0,1,0),(" + S(idT) + ",34,20,0,1,0,1,0),(" + S(idU) + ",35,20,0,1,0,1,0),"
        "(" + S(idF) + ",41,20,0,1,0,1,0),(" + S(idD) + ",76,20,0,1,0,1,0),(" + S(idE) + ",20,27,0,1,0,1,0);\n"
        "INSERT INTO inventory (character_id, slot, item_id, count) VALUES " +
        Rows(idA, A_SEED) + "," + Rows(idT, T_SEED) + "," + Rows(idU, U_SEED) + "," + Rows(idF, full) + "," + Rows(idE, USE_MESSY) + ";\n",
        &err);
    Check(seeded, "심기 — 개발용 입장 여섯 사람 " + err);
    if (!seeded)
        return Finish(sb, set);

    Env env{ sb, set, db, sb.P().zone, sb.P().zoneMon };
    RunA(env, idA);
    RunTrade(env, idT, idU);
    RunFull(env, idF, full);
    RunEmpty(env, idD);
    RunNumbers(env);
    CheckMetrics(env);
    RunKill(env, idE);

    Check(set.Alive(ACCOUNT) && set.Alive(CHARACTER) && set.Alive(WORLD) && set.Alive(ZONE), "네 서버가 끝까지 살아 있음 (존은 6에서 다시 띄운 것)");
    return Finish(sb, set);
}
