// 봇 테스트 — 창고 (주요 테스트). 깨지면 아이템이 두 벌이 되거나(가방에 남고 창고에도 생김) 사라진다(가방에서 빠졌는데 창고에 없음)
//   설계 = MyDocs/claude-plans/ai-pipeline-night/phase2-c3-storage-design.md 6절. 와이어 번호 · 크기 · 사유 값 · 칸 번호는 숫자로 비교한다
//   (이름으로 비교하면 Protocol.h 와 같이 바뀌어 못 잡는다 — 공정 정의 테스트 단계 규칙)
//   창고지기 = 주막 주모(NpcTable.csv 2 · 맵 0 (68,38) · 반경 10) · 창고 아님 = 대장장이(3 · (42,16)). NPC 칸은 상점과 같은 액터 번호(npcActorId)
//   서버 넷(계정 · 캐릭터 · 월드 · 존) — A 만 정식 입장(Login.h): 우편은 개발용 입장이면 NO_CHARACTER 가 칸 검사보다 먼저라(MailSystem.cpp CheckReadDoor)
//     6의 「우편 첨부」가 칸 검사까지 못 간다. 나머지 다섯(B~F)은 개발용 입장
//   1 불러오기   : DB 창고 칸 500 = 뱀 가죽 3 → 입장 목록(S2C_INVENTORY)에 500~ 없음 · 열기 → 목록에 그 한 칸
//   2 맡기기     : 금창약 10 중 4 → 가방 6 · 창고 501 = 4 (칸 패킷 둘)
//   3 쌓기       : 나머지 6 → 501 에 쌓여 10 · 가방 칸 빔
//   4 찾기       : 501 에서 3 → 쓰는 탭에 3 · 501 = 7
//   4b 나눠 담기 : F — 덜 찬 칸을 99 까지 채우고 나머지는 새 칸으로. 맡기기 90 뒤 51 → 99 · 42 · 찾기 99 → 9 였던 칸 99 · 새 칸 9 (칸 패킷 셋씩)
//   5 거절       : 사유 아홉(열기 · 맡기기 · 찾기) — 사유 · 칸 번호(열기는 0) · 칸 패킷 0 · 목록 0
//                  B = 반경 밖(손 안 닿음 → 쓰러짐) · C = 창고 20칸 다 참(마지막 칸만 1 남음) · D = 기타 탭 다 참(마지막 칸만 1 남음) · E = 대장장이 앞
//   5b 짧은 요청 : 열기 · 맡기기 · 찾기를 1바이트 짧게 → 답 없음 · 칸 그대로 · 오류 수 +3
//   6 다른 기능  : 쓰기 · 끼우기 · 팔기 · 버리기 · 거래 올리기 · 우편 첨부에 창고 칸 501 → 여섯 다 BAD_SLOT · 창고 그대로
//   7 복사 없음  : 나갔다 다시 들어옴 — DB 가방 3 · 창고 7 · 합 10 · 입장 목록에 500~ 없음 · 열면 500 · 501 그대로
//   8 지표 대조  : 맡긴 개수 151 · 찾은 개수 102 · 연 횟수 = 받은 목록 수 · 사유별 거절 = 받은 거절 = 기대 · 불러온 줄 = DB 줄 · 건너뜀 0 · DB 실패 0
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "Bot.h"
#include "Db.h"
#include "Login.h"
#include "ServerSet.h"

using namespace BotTest;
using TestHelp::Check;

// 와이어 못박기 — 설계서 4절의 숫자(Protocol.h 가 바뀌면 여기서 컴파일이 깨진다)
static_assert(sizeof(MSG_C2S_STORAGE_OPEN) == 8, "C2S_STORAGE_OPEN 8B (설계 4절)");
static_assert(sizeof(MSG_S2C_STORAGE_LIST) == 4 + 2 + 20 * 11, "S2C_STORAGE_LIST 226B = 머리 + 개수 + 칸 11B x 20 (설계 4절 · 12-16 장비 강화가 칸에 단계 1B 를 붙임)");
static_assert(offsetof(MSG_S2C_STORAGE_LIST, entries) == 6, "S2C_STORAGE_LIST 칸은 6B 뒤부터");
static_assert(sizeof(InventoryEntry) == 11, "창고 목록 한 칸 = 가방 칸과 같은 11B (12-16 장비 강화 — 단계 1B)");
static_assert(sizeof(MSG_C2S_STORAGE_PUT) == 18, "C2S_STORAGE_PUT 18B (설계 4절 14B + 가방 정리 설계의 itemId 4B)");
static_assert(sizeof(MSG_C2S_STORAGE_TAKE) == 18, "C2S_STORAGE_TAKE 18B (설계 4절 14B + 가방 정리 설계의 itemId 4B)");
static_assert(sizeof(MSG_S2C_STORAGE_FAIL) == 7, "S2C_STORAGE_FAIL 7B (설계 4절)");
static_assert(static_cast<uint16_t>(MsgType::C2S_STORAGE_OPEN) == 1130, "C2S_STORAGE_OPEN 1130 (설계 4절)");
static_assert(static_cast<uint16_t>(MsgType::S2C_STORAGE_LIST) == 1131, "S2C_STORAGE_LIST 1131 (설계 4절)");
static_assert(static_cast<uint16_t>(MsgType::C2S_STORAGE_PUT) == 1132, "C2S_STORAGE_PUT 1132 (설계 4절)");
static_assert(static_cast<uint16_t>(MsgType::C2S_STORAGE_TAKE) == 1133, "C2S_STORAGE_TAKE 1133 (설계 4절)");
static_assert(static_cast<uint16_t>(MsgType::S2C_STORAGE_FAIL) == 1134, "S2C_STORAGE_FAIL 1134 (설계 4절)");
static_assert(STORAGE_SLOT_FIRST == 500 && STORAGE_SLOTS == 20, "창고 칸 500~519 (설계 3절)");

namespace
{
    constexpr int TEST_NO = 12;                    // 캐릭터 번호 대역 900,000,012,000 ~ (B~F · A 는 캐릭터 서버가 매긴다)
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr const char* ACCOUNT = "AccountServer.exe";
    constexpr const char* CHARACTER = "CharacterServer.exe";
    constexpr const char* WORLD = "WorldServer.exe";
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr int WAIT_MS = 5000;
    constexpr int REJECT_WAIT_MS = 2000;           // 거절 답 — 틱 40ms 의 쉰 배(구현 전 실행이 사례마다 5초씩 안 기다리게)
    constexpr int SEND_WAIT_MS = 8000;             // 우편 답(MailTest 와 같은 값)
    constexpr int DB_WAIT_MS = 5000;
    constexpr int QUIET_MS = 500;                  // 거절 뒤 칸 · 목록 패킷이 안 오는지 지켜보는 시간 — 틱 40ms 의 열 배 넘게
    constexpr int32_t JOB = 1;

    constexpr int32_t KEEPER = 2;                  // NpcTable.csv 2 주막 주모 — 창고지기(구현 단계가 표에 storage 1)
    constexpr int32_t SMITH = 3;                   // NpcTable.csv 3 대장장이 — 창고 아님(storage 0)
    constexpr int32_t NO_SUCH_ACTOR = 0x7FFFFFFF;  // 아무도 안 쓰는 액터 번호

    constexpr int32_t POTION = 1;                  // 금창약 — 쓰는 탭 · 99 쌓임
    constexpr int32_t HIDE = 3;                    // 뱀 가죽 — 기타 탭 · 99 쌓임
    constexpr int32_t DAGGER = 4;                  // 낡은 단검 — 장비. 착용 칸 900 에 심는다

    // 칸 번호 — 와이어 값이라 숫자로(Protocol.h INV_TAB_RANGES · EQUIP_SLOT_FIRST · STORAGE_SLOT_FIRST)
    constexpr uint16_t SLOT_A = 100;               // 쓰는 탭 첫 칸
    constexpr uint16_t USE_FIRST = 100, USE_END = 120;   // 쓰는 탭 100~119
    constexpr uint16_t SLOT_EMPTY = 119;           // A 의 빈 쓰는 탭 칸
    constexpr uint16_t SLOT_WORN = 900;            // 착용 칸(단검)
    constexpr uint16_t ST_HIDE = 500;              // 창고 첫 칸 — DB 에 미리 넣는 뱀 가죽
    constexpr uint16_t ST_POTION = 501;            // 맡긴 금창약이 갈 칸(500 다음 첫 빈 칸)
    constexpr uint16_t ST_LAST = 519;              // 창고 마지막 칸
    constexpr uint16_t ST_PAST = 520;              // 창고 구간 바로 뒤
    constexpr uint16_t ST_BEGIN = 500, WORN_BEGIN = 900;
    constexpr uint16_t ETC_FIRST = 200, ETC_LAST = 219;

    constexpr int A_POTIONS = 10, A_HIDES = 3;
    constexpr int PUT1 = 4, TAKE1 = 3;
    //   F — 한 칸 한도(금창약 99 — ItemTable.csv)를 넘겨 담는 양. 90 을 맡기면 가방에 9 가 남아, 찾을 때 그 칸부터 채운다
    constexpr uint16_t SLOT_F2 = 101;              // F 의 둘째 금창약 칸
    constexpr int STACK = 99, F_BAG1 = 99, F_BAG2 = 51, F_PUT1 = 90;
    constexpr int F_BAG_LEFT = F_BAG1 - F_PUT1;               // 9
    constexpr int F_STORE_LEFT = F_PUT1 + F_BAG2 - STACK;     // 42

    // 와이어 값 — 설계서 4절 StorageFail(숫자로)
    constexpr int DEAD = 0, NO_NPC = 1, NOT_IN_REACH = 2, NOT_STORAGE = 3, BAD_SLOT = 4, IN_TRADE = 5, BAD_COUNT = 6, STORAGE_FULL = 7, BAG_FULL = 8;
    constexpr int REASONS = 10;                    // 맨 끝 = ITEM_CHANGED(9 · 가방 정리 설계) — 이 시험은 늘 맞는 번호를 보내 0 이어야 한다(그 거절은 BagSortTest 가 본다)
    const char* const REASON_LABEL[REASONS] = { "dead", "no_npc", "not_in_reach", "not_storage", "bad_slot", "in_trade", "bad_count", "storage_full", "bag_full", "item_changed" };
    //   5절 사례 표에서 센 기대 — 아래 사례를 고치면 여기도 고친다
    constexpr int WANT_REJECTED[REASONS] = { 2, 4, 2, 2, 6, 1, 6, 1, 1, 0 };

    // 다른 기능의 「칸이 아니다」 와이어 값(Protocol.h — 숫자로)
    constexpr int USE_BAD_SLOT = 0;                // UseItemFail::BAD_SLOT
    constexpr int EQUIP_BAD_SLOT = 0;              // EquipFail::BAD_SLOT
    constexpr int SHOP_BAD_SLOT = 5;               // ShopFail::BAD_SLOT
    constexpr int DISCARD_BAD_SLOT = 1;            // DiscardFail::BAD_SLOT
    constexpr int TRADE_BAD_SLOT = 10;             // TradeFail::BAD_SLOT
    constexpr int MAIL_SEND = 2, MAIL_BAD_SLOT = 9;   // MailAction::SEND · MailResult::BAD_SLOT

    int g_failSeen[REASONS] = {};                  // 봇이 받은 거절(사유별)
    int g_failStray = 0;                           // 사유 값이 0..9 밖인 거절

    std::string S(int64_t v) { return std::to_string(v); }
    // 입장 자리 — 심은 자리로 들어갔나(막힌 칸이면 시작 구역으로 밀린다 — EntryHandler.cpp)
    std::string Where(const MSG_S2C_CREATE_MY_PLAYER& m) { return "(" + S(static_cast<int64_t>(m.x)) + "," + S(static_cast<int64_t>(m.y)) + ")"; }

    // ── DB ──
    int64_t DbInt(const Db& db, const std::string& sql)
    {
        const auto c = db.Row(GAME_DB, sql);
        return c.empty() ? -1 : std::atoll(c[0].c_str());
    }
    int64_t DbSum(const Db& db, int64_t id, const std::string& where)
    {
        return DbInt(db, "SELECT COALESCE(SUM(count),0) FROM inventory WHERE character_id=" + S(id) + " AND (" + where + ");");
    }
    int64_t DbSlot(const Db& db, int64_t id, uint16_t slot, int32_t item)
    {
        return DbSum(db, id, "slot=" + S(slot) + " AND item_id=" + S(item));
    }
    std::string Bag(int32_t item) { return "slot<500 AND item_id=" + S(item); }
    std::string Store(int32_t item) { return "slot BETWEEN 500 AND 519 AND item_id=" + S(item); }

    bool WaitDb(const std::function<bool()>& pred, int ms)
    {
        return TestHelp::WaitUntil([&] {
            if (pred())
                return true;
            ::Sleep(200);
            return false;
        }, ms);
    }

    void Idle(Bot& bot, int ms)
    {
        bot.WaitAny(ms, [](const Packet&) { return false; });   // 받기만 한다(세지 않음)
    }

    // ── 칸 모음 ──
    struct Cell
    {
        int32_t itemId = 0;
        int32_t count = 0;
    };
    using Cells = std::map<uint16_t, Cell>;

    Cell At(const Cells& c, uint16_t slot)
    {
        const auto it = c.find(slot);
        return it == c.end() ? Cell{} : it->second;
    }
    int InRange(const Cells& c, uint16_t begin, uint16_t end)
    {
        int n = 0;
        for (const auto& [slot, cell] : c)
            if (slot >= begin && slot < end)
                ++n;
        return n;
    }
    std::string Show(const Cells& c)
    {
        std::string s;
        for (const auto& [slot, cell] : c)
            s += (s.empty() ? "" : " · ") + S(slot) + "=" + S(cell.itemId) + "x" + S(cell.count);
        return s.empty() ? "(없음)" : s;
    }

    // ms 동안 온 칸 패킷 — 칸 번호로 모은 마지막 값과 장 수(같은 칸이 두 번 오면 장 수가 칸 수보다 많다)
    Cells CellsFor(Bot& bot, int ms, int& packets)
    {
        Cells c;
        packets = 0;
        for (const auto& p : bot.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, ms))
        {
            ++packets;
            MSG_S2C_INVENTORY_SLOT m{};
            if (p.bytes.size() != sizeof(m))
                continue;
            std::memcpy(&m, p.bytes.data(), sizeof(m));
            c[m.slot] = { m.itemId, m.count };
        }
        return c;
    }
    bool Is(const Cells& c, uint16_t slot, int32_t item, int32_t count)
    {
        const auto it = c.find(slot);
        return it != c.end() && it->second.itemId == item && it->second.count == count;
    }

    // ── 입장 ──
    struct Person
    {
        CharLink link;
        std::string login;   // 계정 이름 — 다시 로그인할 때 같은 계정으로
        int64_t id = 0;
        char16_t name[CHAR_NAME_MAX_LEN]{};
        std::string note;
    };

    // 계정 로그인 → 캐릭터 서버 로그인 → 만들기(MailTest 와 같은 길)
    bool Make(Person& p, const Sandbox& sb)
    {
        char token[ACCOUNT_TOKEN_BYTES]{};
        p.login = FreshLoginName();
        const int acc = AccountLogin(sb.P().acc, p.login, token, WAIT_MS);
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

    // 같은 계정으로 다시 로그인 — 캐릭터 서버는 60초 동안 아무것도 안 오는 연결을 끊는다(IOCPServer.h DEFAULT_IDLE_TIMEOUT_SEC).
    //   이 시험은 처음 고르기에서 다시 입장까지 60초를 넘기므로 7에서 새로 붙는다
    bool Relogin(Person& p, const Sandbox& sb, std::string& why)
    {
        char token[ACCOUNT_TOKEN_BYTES]{};
        const int acc = AccountLogin(sb.P().acc, p.login, token, WAIT_MS);
        if (acc != static_cast<int>(AccountLoginResult::OK))
        {
            why = "다시 계정 로그인 " + S(acc);
            return false;
        }
        p.link.Close();
        const int login = p.link.Login(sb.P().chr, token, WAIT_MS);
        if (login != static_cast<int>(CharLoginResult::OK))
        {
            why = "다시 캐릭터 서버 로그인 " + S(login);
            return false;
        }
        return true;
    }

    struct Entered
    {
        MSG_S2C_CREATE_MY_PLAYER me{};
        bool listOk = false;
        Cells bag;   // 입장 목록(S2C_INVENTORY)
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
            const auto entries = InventoryEntries(*inv, e.listOk);
            for (const auto& it : entries)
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

    std::optional<Entered> EnterTicket(Bot& bot, Person& p, int port, std::string& why)
    {
        char code[ENTER_TICKET_MAX_LEN]{};
        const int sel = p.link.Select(p.id, 10000, code);
        if (sel != static_cast<int>(CharSelectResult::OK))
        {
            why = "고르기 " + S(sel);
            return std::nullopt;
        }
        if (!bot.Connect(port) || !bot.EnterTicket(code))
        {
            why = "존 접속";
            return std::nullopt;
        }
        auto e = AfterEnter(bot);
        if (!e)
            why = "존 입장";
        return e;
    }

    // 등장 엔트리에서 그 NPC 표 번호의 액터 번호(상점 시험과 같은 찾기). 없으면 0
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

    // ── 쉬는 봇 깨우기 ──
    //   존 서버는 60초 동안 아무것도 안 보낸 연결을 끊는다(IOCPServer.h DEFAULT_IDLE_TIMEOUT_SEC · 받으면 늘어난다 — IOCPServer.cpp RequestRefresh).
    //   창고가 없는 서버에서는 답마다 기다림이 다 차서 C 가 자기 차례 전에 끊겼다(12-11 첫 실행 — 거래 신청이 NO_TARGET).
    //   창고 요청을 보낼 때마다 다섯 봇 모두 심장박동을 보낸다(답 없는 패킷 — GameServer.cpp C2S_HEARTBEAT)
    std::vector<Bot*> g_bots;
    void Beat()
    {
        for (Bot* b : g_bots)
            b->Heartbeat();
    }

    // ── 창고 요청 ──
    bool Open(Bot& bot, int32_t npc)
    {
        Beat();
        MSG_C2S_STORAGE_OPEN m{};
        m.npcActorId = npc;
        return bot.Send(m);
    }
    // itemId = 그 칸에 있다고 보는 아이템(찾기도 같다) — 다르면 서버가 ITEM_CHANGED 로 거절한다
    bool Put(Bot& bot, int32_t npc, uint16_t slot, int32_t count, int32_t itemId)
    {
        Beat();
        MSG_C2S_STORAGE_PUT m{};
        m.npcActorId = npc;
        m.slot = slot;
        m.count = count;
        m.itemId = itemId;
        return bot.Send(m);
    }
    bool Take(Bot& bot, int32_t npc, uint16_t slot, int32_t count, int32_t itemId)
    {
        Beat();
        MSG_C2S_STORAGE_TAKE m{};
        m.npcActorId = npc;
        m.slot = slot;
        m.count = count;
        m.itemId = itemId;
        return bot.Send(m);
    }

    // 창고 목록 한 장 — 가변 길이(머리 6B + 칸 11B × count). 크기가 count 와 안 맞으면 ok=false
    struct Listed
    {
        bool got = false;
        bool ok = false;
        int count = -1;
        int bytes = -1;
        Cells cells;
    };
    Listed ReadList(Bot& bot, int ms)
    {
        Listed l;
        const auto p = bot.WaitRaw(MSG_S2C_STORAGE_LIST::TYPE, ms);
        if (!p)
            return l;
        l.got = true;
        l.bytes = static_cast<int>(p->bytes.size());
        const auto entries = CountedEntries<MSG_S2C_STORAGE_LIST, InventoryEntry>(*p, l.ok);
        if (l.ok)
        {
            l.count = static_cast<int>(entries.size());
            for (const auto& e : entries)
                l.cells[e.slot] = { e.itemId, e.count };
        }
        return l;
    }

    // 거절 한 번 — 사유와 칸 번호를 돌려주고, 그 뒤 칸 패킷 · 목록이 안 왔는지(changed) 같이 본다. 거절이 안 오면 -1
    struct Reject
    {
        int reason = -1;
        int slot = -1;
        bool changed = false;
    };
    Reject Rejected(Bot& bot)
    {
        Reject r;
        if (const auto f = bot.WaitFor<MSG_S2C_STORAGE_FAIL>(REJECT_WAIT_MS))
        {
            r.reason = f->reason;
            r.slot = f->slot;
            if (f->reason < REASONS)
                ++g_failSeen[f->reason];
            else
                ++g_failStray;
        }
        r.changed = !bot.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, QUIET_MS).empty() | !bot.Collect(MSG_S2C_STORAGE_LIST::TYPE, 0).empty();
        return r;
    }

    enum class Op { OPEN, PUT, TAKE };
    struct Case
    {
        Bot* bot;
        Op op;
        int32_t npc;
        uint16_t slot;    // 열기는 안 쓴다
        int32_t count;    // 열기는 안 쓴다
        int32_t itemId;   // 열기는 안 쓴다
        int want;
        const char* what;
    };

    void RunCase(const Case& c)
    {
        uint16_t wantSlot = 0;   // 열기의 거절은 칸 0
        const char* op = "";
        switch (c.op)
        {
        case Op::OPEN:
            Open(*c.bot, c.npc);
            op = "열기";
            break;
        case Op::PUT:
            Put(*c.bot, c.npc, c.slot, c.count, c.itemId);
            wantSlot = c.slot;
            op = "맡기기";
            break;
        case Op::TAKE:
            Take(*c.bot, c.npc, c.slot, c.count, c.itemId);
            wantSlot = c.slot;
            op = "찾기";
            break;
        }
        const Reject r = Rejected(*c.bot);
        Check(r.reason == c.want && r.slot == wantSlot && !r.changed,
              std::string("5 ") + op + " " + c.what + " → 사유 " + S(r.reason) + " (기대 " + S(c.want) + ") · 칸 " + S(r.slot) +
              " (기대 " + S(wantSlot) + ") · 칸/목록 패킷 " + (r.changed ? "옴" : "없음"));
    }

    template <size_t N>
    void Text(ChatChar (&cell)[N], const std::u16string& text)
    {
        for (size_t i = 0; i < N && i < text.size(); ++i)
            cell[i] = text[i];
    }

    // 다른 기능의 거절 뒤 창고 칸(501)에 칸 패킷이 안 왔는지
    bool StorageCellQuiet(Bot& bot)
    {
        bool quiet = true;
        for (const auto& p : bot.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, QUIET_MS))
        {
            MSG_S2C_INVENTORY_SLOT m{};
            if (p.bytes.size() == sizeof(m))
                std::memcpy(&m, p.bytes.data(), sizeof(m));
            if (p.bytes.size() != sizeof(m) || m.slot == ST_POTION)
                quiet = false;
        }
        return quiet;
    }

    std::string Rejects(const char* reason) { return std::string("mmo_storage_rejected_total{reason=\"") + reason + "\"}"; }

    std::string Tail(const std::string& s, size_t n = 1500)
    {
        return s.size() > n ? s.substr(s.size() - n) : s;
    }

    int Finish(Sandbox& sb, ServerSet& set)
    {
        const int rc = TestHelp::Finish("bot_storage");
        if (rc != 0)
        {
            std::printf("--- 존 로그 끝\n%s\n", Tail(set.Log(ZONE)).c_str());
            sb.Keep();
        }
        return rc;
    }
}

int main()
{
    Sandbox sb("storage");
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);   // B~F
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevAdmin", 1);   // B 의 /die
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty(), "격리 폴더 준비 (개발용 입장 · 운영자 켬)");

    ServerSet set(sb);
    const bool up = set.Start(ACCOUNT, sb.P().accMon) && set.Start(CHARACTER, sb.P().chrMon) &&
                    set.Start(WORLD, sb.P().worldMon) && set.Start(ZONE, sb.P().zoneMon, 30000);
    Check(up, "서버 넷 기동 (계정 · 캐릭터 · 월드 · 존)");
    if (!up)
        return Finish(sb, set);
    const int port = sb.P().zone;
    const int mon = sb.P().zoneMon;

    Person a;
    const bool madeA = Make(a, sb);
    Check(madeA, "A 계정 로그인 · 캐릭터 만들기 " + a.note);
    if (!madeA)
        return Finish(sb, set);

    // ── 심기 — 모두 마을(맵 0) · 막힌 칸이 아닌 자리(BlockTable.csv) ──
    //   A (67,40) 주모에서 2.2칸 · 금창약 10(100) · 단검 착용(900) · 창고 500 = 뱀 가죽 3
    //   B (60,31) 주모에서 10.6칸(반경 10 밖) — 가로 · 세로 둘 다 10칸 안이라 주변 찾기(섹터)에는 걸린다 · 금창약 1
    //   C (69,40) A 옆(거래 상대) · 금창약 5 · 창고 500~518 = 뱀 가죽 99 · 519 = 금창약 98 (금창약 1개만 더 들어간다)
    //   D (66,40) 기타 탭 200~218 = 뱀 가죽 99 · 219 = 뱀 가죽 98 (뱀 가죽 1개만 더 들어간다) · 창고 500 = 뱀 가죽 3
    //   E (42,18) 대장장이에서 2칸 · 금창약 1
    //   F (68,41) 주모에서 3칸 · 금창약 99(100) · 51(101) · 창고 빔
    const int64_t idA = a.id;
    const int64_t idB = TestCharacterId(TEST_NO, 2), idC = TestCharacterId(TEST_NO, 3);
    const int64_t idD = TestCharacterId(TEST_NO, 4), idE = TestCharacterId(TEST_NO, 5);
    const int64_t idF = TestCharacterId(TEST_NO, 6);
    const std::string devIds = S(idB) + "," + S(idC) + "," + S(idD) + "," + S(idE) + "," + S(idF);
    const std::string allIds = S(idA) + "," + devIds;
    std::string rows =
        "(" + S(idA) + "," + S(SLOT_A) + "," + S(POTION) + "," + S(A_POTIONS) + "),"
        "(" + S(idA) + "," + S(SLOT_WORN) + "," + S(DAGGER) + ",1),"
        "(" + S(idA) + "," + S(ST_HIDE) + "," + S(HIDE) + "," + S(A_HIDES) + "),"
        "(" + S(idB) + "," + S(SLOT_A) + "," + S(POTION) + ",1),"
        "(" + S(idC) + "," + S(SLOT_A) + "," + S(POTION) + ",5),"
        "(" + S(idC) + "," + S(ST_LAST) + "," + S(POTION) + ",98),"
        "(" + S(idD) + "," + S(ETC_LAST) + "," + S(HIDE) + ",98),"
        "(" + S(idD) + "," + S(ST_HIDE) + "," + S(HIDE) + ",3),"
        "(" + S(idE) + "," + S(SLOT_A) + "," + S(POTION) + ",1),"
        "(" + S(idF) + "," + S(SLOT_A) + "," + S(POTION) + "," + S(F_BAG1) + "),"
        "(" + S(idF) + "," + S(SLOT_F2) + "," + S(POTION) + "," + S(F_BAG2) + "),"
        // 창고 구간 바로 뒤(520) — 불러오기가 칸 번호 오류(bad_slot)로 건너뛰어야 한다. 창고 칸 찾기가 구간 밖을 「찾았다」고 하면
        //   색인 없이 넣으려다 다른 사유로 걸리거나 배열 밖을 쓴다 — 와이어로는 안 보여 사유 라벨로 본다(일부러 틀리기 12-11 에서 살아남은 줄)
        "(" + S(idE) + "," + S(ST_BEGIN + 20) + "," + S(POTION) + ",1)";
    for (int s = ST_BEGIN; s < ST_LAST; ++s)
        rows += ",(" + S(idC) + "," + S(s) + "," + S(HIDE) + ",99)";
    for (int s = ETC_FIRST; s < ETC_LAST; ++s)
        rows += ",(" + S(idD) + "," + S(s) + "," + S(HIDE) + ",99)";

    Db db;
    std::string err;
    const bool seeded = db.Exec(GAME_DB,
        "INSERT INTO characters (character_id,x,y,map_id,level,exp,hp,mp,money,owner_zone,owner_seq) VALUES "
        "(" + S(idA) + ",67,40,0,5,0,-1,-1,1000,0,0) "
        "ON DUPLICATE KEY UPDATE x=VALUES(x), y=VALUES(y), map_id=0, hp=-1, money=VALUES(money);\n"
        "DELETE FROM inventory WHERE character_id IN (" + allIds + ");\n"
        "DELETE FROM characters WHERE character_id IN (" + devIds + ");\n"
        "INSERT INTO characters (character_id, x, y, map_id, level, exp, job, money) VALUES "
        "(" + S(idB) + ",60,31,0,1,0,1,0),(" + S(idC) + ",69,40,0,1,0,1,0),(" + S(idD) + ",66,40,0,1,0,1,0),(" + S(idE) + ",42,18,0,1,0,1,0),"
        "(" + S(idF) + ",68,41,0,1,0,1,0);\n"
        "INSERT INTO inventory (character_id, slot, item_id, count) VALUES " + rows + ";\n",
        &err);
    const int64_t rows0 = DbInt(db, "SELECT COUNT(*) FROM inventory WHERE character_id IN (" + allIds + ");");
    Check(seeded && rows0 == 3 + 1 + 21 + 21 + 2 + 2, "심기 — 여섯 캐릭터 · 가방/창고 줄 " + S(rows0) + " (기대 50 — E 의 520 줄 포함) " + err);
    if (!seeded)
        return Finish(sb, set);

    const double put0 = set.Metric(mon, "mmo_storage_put_total", 0);
    const double taken0 = set.Metric(mon, "mmo_storage_taken_total", 0);
    const double opened0 = set.Metric(mon, "mmo_storage_opened_total", 0);
    const double loaded0 = set.Metric(mon, "mmo_inv_loaded_slots_total", 0);
    const double skipped0 = set.MetricSum(mon, "mmo_inv_load_skipped_total", 0);
    const double badSlot0 = set.Metric(mon, "mmo_inv_load_skipped_total{reason=\"bad_slot\"}", 0);
    double rejected0[REASONS] = {};
    for (int i = 0; i < REASONS; ++i)
        rejected0[i] = set.Metric(mon, Rejects(REASON_LABEL[i]), 0);

    int lists = 0, fails = 0;   // 봇이 받은 목록 · 거절 장 수(봇을 닫기 전에 더한다)
    uint16_t bagSlot = SLOT_A;  // 4에서 찾은 금창약이 들어간 가방 칸(못 받으면 100 으로 둔다)

    {
        Bot za, zb, zc, zd, ze;
        std::string why;
        const auto inA = EnterTicket(za, a, port, why);
        Check(inA.has_value(), "A 정식 입장 " + (inA ? Where(inA->me) : why) + " (기대 (67,40))");
        if (!inA)
            return Finish(sb, set);
        const int32_t keeper = FindNpc(za, KEEPER);
        Check(keeper != 0, "A 에게 주막 주모가 보임 (액터 " + S(keeper) + ")");
        const auto inB = EnterDev(zb, port, idB);
        const auto inC = EnterDev(zc, port, idC);
        const auto inD = EnterDev(zd, port, idD);
        const auto inE = EnterDev(ze, port, idE);
        Check(inB && inC && inD && inE, "B · C · D · E 개발용 입장 " + (inB && inC && inD && inE ? Where(inB->me) + Where(inC->me) + Where(inD->me) + Where(inE->me) : std::string()) +
                                        " (기대 (60,31)(69,40)(66,40)(42,18))");
        if (keeper == 0 || !inB || !inC || !inD || !inE)
            return Finish(sb, set);
        g_bots = { &za, &zb, &zc, &zd, &ze };   // 블록 끝에서 비운다(봇이 사라진 뒤 Beat 가 건드리지 않게)
        const int32_t smith = FindNpc(ze, SMITH);
        Check(smith != 0, "E 에게 대장장이가 보임 (액터 " + S(smith) + ")");

        // ── 1 불러오기 ──
        Check(inA->listOk && At(inA->bag, SLOT_A).itemId == POTION && At(inA->bag, SLOT_A).count == A_POTIONS &&
              At(inA->bag, SLOT_WORN).itemId == DAGGER,
              "1 입장 목록 — 금창약 100=" + S(At(inA->bag, SLOT_A).count) + " · 착용 900=" + S(At(inA->bag, SLOT_WORN).itemId) + " (기대 10 · 4)");
        Check(inA->listOk && InRange(inA->bag, ST_BEGIN, WORN_BEGIN) == 0,
              "1 입장 목록에 500~899 칸 없음 (창고는 열 때만 · 받은 칸 " + Show(inA->bag) + ")");
        Idle(za, 300);
        Open(za, keeper);
        {
            const Listed l = ReadList(za, WAIT_MS);
            Check(l.got && l.ok && l.count == 1 && l.bytes == 17 && At(l.cells, ST_HIDE).itemId == HIDE && At(l.cells, ST_HIDE).count == A_HIDES,
                  "1 열기 → 목록 " + S(l.bytes) + "B · " + S(l.count) + "칸 " + Show(l.cells) + " (기대 17B · 1칸 500=3x3 — 머리 6B + 칸 11B · 12-16 장비 강화로 칸 한 줄 10 → 11B)");
            Check(!za.WaitFor<MSG_S2C_STORAGE_FAIL>(0), "1 열기 거절 없음");
        }

        // ── 2 맡기기 ──
        za.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, 0);
        Put(za, keeper, SLOT_A, PUT1, POTION);
        {
            const auto bag = za.WaitFor<MSG_S2C_INVENTORY_SLOT>(WAIT_MS, [](const MSG_S2C_INVENTORY_SLOT& m) { return m.slot == SLOT_A; });
            const auto st = za.WaitFor<MSG_S2C_INVENTORY_SLOT>(WAIT_MS, [](const MSG_S2C_INVENTORY_SLOT& m) { return m.slot == ST_POTION; });
            Check(bag && bag->itemId == POTION && bag->count == A_POTIONS - PUT1, "2 4개 맡김 → 가방 100 = " + S(bag ? bag->count : -1) + " (기대 6)");
            Check(st && st->itemId == POTION && st->count == PUT1,
                  "2 창고 501 = 아이템 " + S(st ? st->itemId : -1) + " · " + S(st ? st->count : -1) + "개 (기대 1 · 4)");
            Check(za.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, 300).empty() && !za.WaitFor<MSG_S2C_STORAGE_FAIL>(0), "2 칸 패킷은 둘뿐 · 거절 없음");
        }

        // ── 3 쌓기 ──
        Put(za, keeper, SLOT_A, A_POTIONS - PUT1, POTION);
        {
            const auto bag = za.WaitFor<MSG_S2C_INVENTORY_SLOT>(WAIT_MS, [](const MSG_S2C_INVENTORY_SLOT& m) { return m.slot == SLOT_A; });
            const auto st = za.WaitFor<MSG_S2C_INVENTORY_SLOT>(WAIT_MS, [](const MSG_S2C_INVENTORY_SLOT& m) { return m.slot == ST_POTION; });
            Check(bag && bag->itemId == 0 && bag->count == 0, "3 나머지 6 맡김 → 가방 100 빔 (아이템 " + S(bag ? bag->itemId : -1) + " · " + S(bag ? bag->count : -1) + ")");
            Check(st && st->itemId == POTION && st->count == A_POTIONS, "3 창고 501 에 쌓임 = " + S(st ? st->count : -1) + " (기대 10 · 502 로 안 감)");
            Check(za.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, 300).empty() && !za.WaitFor<MSG_S2C_STORAGE_FAIL>(0), "3 칸 패킷은 둘뿐 · 거절 없음");
        }

        // ── 4 찾기 ──
        Take(za, keeper, ST_POTION, TAKE1, POTION);
        {
            const auto st = za.WaitFor<MSG_S2C_INVENTORY_SLOT>(WAIT_MS, [](const MSG_S2C_INVENTORY_SLOT& m) { return m.slot == ST_POTION; });
            const auto bag = za.WaitFor<MSG_S2C_INVENTORY_SLOT>(WAIT_MS, [](const MSG_S2C_INVENTORY_SLOT& m) { return m.slot >= USE_FIRST && m.slot < USE_END; });
            Check(st && st->itemId == POTION && st->count == A_POTIONS - TAKE1, "4 501 에서 3 찾음 → 창고 501 = " + S(st ? st->count : -1) + " (기대 7)");
            Check(bag && bag->itemId == POTION && bag->count == TAKE1,
                  "4 가방 쓰는 탭 칸 " + S(bag ? bag->slot : -1) + " = " + S(bag ? bag->count : -1) + " (기대 100~119 · 3)");
            if (bag)
                bagSlot = bag->slot;
            Check(za.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, 300).empty() && !za.WaitFor<MSG_S2C_STORAGE_FAIL>(0), "4 칸 패킷은 둘뿐 · 거절 없음");
        }

        // ── 4b 나눠 담기 — 한 번에 담을 양이 덜 찬 칸을 넘칠 때(F) ──
        //   넘친 만큼을 새 칸에 안 놓으면 그만큼 사라진다 — 위 2~4 는 한 칸에 다 들어가는 양이라 못 잡는다
        {
            Bot zf;
            const auto inF = EnterDev(zf, port, idF);
            Check(inF && Is(inF->bag, SLOT_A, POTION, F_BAG1) && Is(inF->bag, SLOT_F2, POTION, F_BAG2),
                  "4b F 개발용 입장 " + (inF ? Where(inF->me) + " · 가방 " + Show(inF->bag) : std::string("못 함")) + " (기대 (68,41) · 100=1x99 · 101=1x51)");
            Idle(zf, 300);
            Open(zf, keeper);
            const Listed l = ReadList(zf, WAIT_MS);
            Check(l.got && l.ok && l.count == 0 && l.bytes == 6, "4b 빈 창고 열기 → 목록 " + S(l.bytes) + "B · " + S(l.count) + "칸 (기대 6B · 0칸)");
            zf.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, 0);
            int n = 0;
            Put(zf, keeper, SLOT_A, F_PUT1, POTION);
            Cells c = CellsFor(zf, QUIET_MS, n);
            Check(n == 2 && Is(c, SLOT_A, POTION, F_BAG_LEFT) && Is(c, ST_HIDE, POTION, F_PUT1),
                  "4b 99 중 90 맡김 → 칸 패킷 " + S(n) + " · " + Show(c) + " (기대 2 · 100=1x9 · 500=1x90)");
            Put(zf, keeper, SLOT_F2, F_BAG2, POTION);
            c = CellsFor(zf, QUIET_MS, n);
            Check(n == 3 && Is(c, SLOT_F2, 0, 0) && Is(c, ST_HIDE, POTION, STACK) && Is(c, ST_POTION, POTION, F_STORE_LEFT),
                  "4b 51 맡김 → 칸 패킷 " + S(n) + " · " + Show(c) + " (기대 3 · 101 빔 · 500=1x99 · 501=1x42 — 99 까지 채우고 나머지는 새 칸)");
            Take(zf, keeper, ST_HIDE, STACK, POTION);
            c = CellsFor(zf, QUIET_MS, n);
            Check(n == 3 && Is(c, ST_HIDE, 0, 0) && Is(c, SLOT_A, POTION, STACK) && Is(c, SLOT_F2, POTION, F_BAG_LEFT),
                  "4b 99 찾음 → 칸 패킷 " + S(n) + " · " + Show(c) + " (기대 3 · 500 빔 · 100=1x99 · 101=1x9 — 9 였던 칸부터 채우고 나머지는 새 칸)");
            Check(!zf.WaitFor<MSG_S2C_STORAGE_FAIL>(0) && zf.SizeMismatch() == 0, "4b 거절 없음 · 크기가 어긋난 패킷 0 " + zf.MismatchNote());
            lists += zf.Count(MsgType::S2C_STORAGE_LIST);
            fails += zf.Count(MsgType::S2C_STORAGE_FAIL);
            zf.Close();
        }

        // ── 5 거절 — 아무것도 안 바뀐다 ──
        Idle(zb, 100);
        Idle(zc, 100);
        Idle(zd, 100);
        Idle(ze, 100);
        for (Bot* b : { &za, &zb, &zc, &zd, &ze })
        {
            b->Collect(MSG_S2C_INVENTORY_SLOT::TYPE, 0);
            b->Collect(MSG_S2C_STORAGE_LIST::TYPE, 0);
        }
        const Case cases[] = {
            // NPC — 없는 번호 · 사람
            { &za, Op::PUT,  NO_SUCH_ACTOR,       bagSlot,    1, POTION, NO_NPC,       "없는 액터 번호" },
            { &za, Op::TAKE, NO_SUCH_ACTOR,       ST_POTION,  1, POTION, NO_NPC,       "없는 액터 번호" },
            { &za, Op::OPEN, NO_SUCH_ACTOR,       0,          0, 0,      NO_NPC,       "없는 액터 번호" },
            { &za, Op::PUT,  inC->me.playerId,    bagSlot,    1, POTION, NO_NPC,       "NPC 가 아닌 사람(옆의 C)" },
            // 반경 밖 B
            { &zb, Op::PUT,  keeper,              SLOT_A,     1, POTION, NOT_IN_REACH, "반경 밖 B(10.6칸)" },
            { &zb, Op::OPEN, keeper,              0,          0, 0,      NOT_IN_REACH, "반경 밖 B(10.6칸)" },
            // 창고 아닌 NPC — 대장장이 앞 E
            { &ze, Op::PUT,  smith,               SLOT_A,     1, POTION, NOT_STORAGE,  "대장장이(창고 아님)" },
            { &ze, Op::OPEN, smith,               0,          0, 0,      NOT_STORAGE,  "대장장이(창고 아님)" },
            // 칸
            { &za, Op::PUT,  keeper,              SLOT_EMPTY, 1, POTION, BAD_SLOT,     "빈 가방 칸 119" },
            { &za, Op::PUT,  keeper,              SLOT_WORN,  1, DAGGER, BAD_SLOT,     "착용 칸 900(단검)" },
            { &za, Op::PUT,  keeper,              ST_HIDE,    1, HIDE,   BAD_SLOT,     "창고 칸 번호 500 을 맡기기에" },
            { &za, Op::TAKE, keeper,              bagSlot,    1, POTION, BAD_SLOT,     "가방 칸 번호를 찾기에" },
            { &za, Op::TAKE, keeper,              ST_LAST,    1, POTION, BAD_SLOT,     "빈 창고 칸 519" },
            { &za, Op::TAKE, keeper,              ST_PAST,    1, POTION, BAD_SLOT,     "창고 구간 바로 뒤 520" },
            // 개수
            { &za, Op::PUT,  keeper,              bagSlot,    0, POTION, BAD_COUNT,    "개수 0" },
            { &za, Op::PUT,  keeper,              bagSlot,    -1, POTION, BAD_COUNT,   "개수 −1" },
            { &za, Op::PUT,  keeper,              bagSlot,    TAKE1 + 1, POTION, BAD_COUNT, "개수가 칸(3)보다 많음" },
            { &za, Op::TAKE, keeper,              ST_POTION,  0, POTION, BAD_COUNT,    "개수 0" },
            { &za, Op::TAKE, keeper,              ST_POTION,  -1, POTION, BAD_COUNT,   "개수 −1" },
            { &za, Op::TAKE, keeper,              ST_POTION,  A_POTIONS - TAKE1 + 1, POTION, BAD_COUNT, "개수가 창고 칸(7)보다 많음" },
            // 자리 — 다 들어갈 때만(일부만 옮기기 없음)
            { &zc, Op::PUT,  keeper,              SLOT_A,     5, POTION, STORAGE_FULL, "C 창고 20칸 참 · 519 에 1개 자리뿐(5개)" },
            { &zd, Op::TAKE, keeper,              ST_HIDE,    3, HIDE,   BAG_FULL,     "D 기타 탭 참 · 219 에 1개 자리뿐(3개)" },
        };
        for (const auto& c : cases)
            RunCase(c);

        // ── 5b 짧은 요청 — 서버가 처리기에 안 넘기고 버린다 ──
        {
            const double errors0 = set.MetricSum(mon, "mmo_packet_errors_total");
            MSG_C2S_STORAGE_OPEN o{};
            o.npcActorId = keeper;
            MSG_C2S_STORAGE_PUT p{};
            p.npcActorId = keeper;
            p.slot = bagSlot;
            p.count = 1;
            p.itemId = POTION;
            MSG_C2S_STORAGE_TAKE t{};
            t.npcActorId = keeper;
            t.slot = ST_POTION;
            t.count = 1;
            t.itemId = POTION;
            Beat();
            za.SendShort(o);
            za.SendShort(p);
            za.SendShort(t);
            const bool quiet = za.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, QUIET_MS).empty() & za.Collect(MSG_S2C_STORAGE_LIST::TYPE, 0).empty() &
                               za.Collect(MSG_S2C_STORAGE_FAIL::TYPE, 0).empty();
            const double errors = set.MetricSum(mon, "mmo_packet_errors_total");
            Check(quiet && errors0 >= 0 && errors == errors0 + 3,
                  std::string("5b 1바이트 짧은 열기 · 맡기기 · 찾기 → 칸 · 목록 · 거절 패킷 ") + (quiet ? "없음" : "옴") + " · 존 오류 수 " +
                  S(static_cast<int64_t>(errors0)) + " → " + S(static_cast<int64_t>(errors)) + " (기대 +3)");
        }

        // C 의 창고가 그대로인지 — 목록 스무 칸(226B — 12-16 장비 강화로 칸 한 줄 11B) · 519 는 98 그대로
        Open(zc, keeper);
        {
            const Listed l = ReadList(zc, WAIT_MS);
            Check(l.got && l.ok && l.count == STORAGE_SLOTS && l.bytes == 226 && At(l.cells, ST_LAST).itemId == POTION &&
                  At(l.cells, ST_LAST).count == 98 && At(l.cells, ST_HIDE).count == 99,
                  "5 C 열기 → 목록 " + S(l.bytes) + "B · " + S(l.count) + "칸 · 519 = " + S(At(l.cells, ST_LAST).count) + " (기대 226B · 20칸 · 98 — 1개만 넣고 멈추지 않음)");
        }

        // 거래창에 올린 칸 — A 가 C 에게 거래를 열고 금창약 칸 1개를 올린 뒤 맡기기
        MSG_C2S_TRADE_REQUEST req{};
        req.targetId = inC->me.playerId;
        za.Send(req);
        bool opened = false;
        if (const auto ask = zc.WaitFor<MSG_S2C_TRADE_ASK>(WAIT_MS))
        {
            MSG_C2S_TRADE_ANSWER ans{};
            ans.requestId = ask->requestId;
            ans.accept = 1;
            zc.Send(ans);
            opened = za.WaitFor<MSG_S2C_TRADE_STATE>(WAIT_MS).has_value();
        }
        MSG_C2S_TRADE_OFFER offer{};
        offer.slot = bagSlot;
        offer.count = 1;
        offer.itemId = POTION;
        za.Send(offer);
        const bool offered = za.WaitFor<MSG_S2C_TRADE_STATE>(WAIT_MS, [](const MSG_S2C_TRADE_STATE& m) { return m.mine.count == 1; }).has_value();
        Check(opened && offered, "5 거래창 열고 금창약 칸 1개 올림");
        za.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, 300);   // 올리기가 칸 패킷을 낸다면 여기서 비운다 — 아래 거절 판정과 섞이지 않게
        RunCase({ &za, Op::PUT, keeper, bagSlot, 1, POTION, IN_TRADE, "거래창에 올린 칸" });

        // ── 6 다른 기능 — 거래 올리기(거래창이 열린 김에) ──
        {
            MSG_C2S_TRADE_OFFER o{};
            o.slot = ST_POTION;
            o.count = 1;
            o.itemId = POTION;
            za.Send(o);
            const auto f = za.WaitFor<MSG_S2C_TRADE_FAIL>(WAIT_MS);
            const bool quiet = StorageCellQuiet(za);
            Check(f && f->reason == TRADE_BAD_SLOT && quiet, "6 거래 올리기에 501 → 사유 " + S(f ? f->reason : -1) + " (기대 10) · 501 칸 패킷 " + (quiet ? "없음" : "옴"));
        }
        za.Send(MSG_C2S_TRADE_CANCEL{});
        Check(za.WaitFor<MSG_S2C_TRADE_END>(WAIT_MS).has_value(), "5 거래 그만둠");
        Idle(za, 200);

        // 반경 밖 B 가 쓰러진 뒤 — 쓰러짐이 NPC 보다 먼저
        const bool admin = zb.BecomeAdmin(WAIT_MS);
        zb.Chat(u"/die");
        Idle(zb, 500);
        zb.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, 0);   // 쓰러짐이 칸 패킷을 낸다면 여기서 비운다 — 아래 거절 판정과 섞이지 않게
        Check(admin, "5 B 운영자 켬 · /die");
        RunCase({ &zb, Op::PUT,  keeper, SLOT_A, 1, POTION, DEAD, "쓰러진 B" });
        RunCase({ &zb, Op::OPEN, keeper, 0,      0, 0, DEAD, "쓰러진 B" });

        // ── 6 다른 기능 — 쓰기 · 끼우기 · 팔기 · 버리기 · 우편 첨부 ──
        za.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, 0);
        {
            MSG_C2S_USE_ITEM m{};
            m.slot = ST_POTION;
            m.itemId = POTION;
            za.Send(m);
            const auto f = za.WaitFor<MSG_S2C_USE_ITEM_FAIL>(WAIT_MS);
            const bool quiet = StorageCellQuiet(za);
            Check(f && f->reason == USE_BAD_SLOT && f->slot == ST_POTION && quiet,
                  "6 쓰기에 501 → 사유 " + S(f ? f->reason : -1) + " (기대 0) · 501 칸 패킷 " + (quiet ? "없음" : "옴"));
        }
        {
            MSG_C2S_EQUIP m{};
            m.slot = ST_POTION;
            m.itemId = POTION;
            za.Send(m);
            const auto f = za.WaitFor<MSG_S2C_EQUIP_FAIL>(WAIT_MS);
            const bool quiet = StorageCellQuiet(za);
            Check(f && f->reason == EQUIP_BAD_SLOT && f->slot == ST_POTION && quiet,
                  "6 끼우기에 501 → 사유 " + S(f ? f->reason : -1) + " (기대 0) · 501 칸 패킷 " + (quiet ? "없음" : "옴"));
        }
        {
            MSG_C2S_SHOP_SELL m{};
            m.npcActorId = keeper;   // 주모는 상점(2)도 연다 — 반경 안
            m.slot = ST_POTION;
            m.count = 1;
            m.itemId = POTION;
            za.Collect(MSG_S2C_MONEY::TYPE, 0);   // 앞에서 온 돈 패킷(입장 등)을 비운다 — 아래 「돈 패킷 없음」은 이 팔기의 것만 본다
            za.Send(m);
            const auto f = za.WaitFor<MSG_S2C_SHOP_FAIL>(WAIT_MS);
            const bool quiet = StorageCellQuiet(za);
            const bool noMoney = za.Collect(MSG_S2C_MONEY::TYPE, 0).empty();
            Check(f && f->reason == SHOP_BAD_SLOT && quiet && noMoney,
                  "6 팔기에 501 → 사유 " + S(f ? f->reason : -1) + " (기대 5) · 501 칸 패킷 " + (quiet ? "없음" : "옴") + " · 돈 패킷 " + (noMoney ? "없음" : "옴"));
        }
        {
            MSG_C2S_ITEM_DISCARD m{};
            m.slot = ST_POTION;
            m.count = 1;
            m.itemId = POTION;
            za.Send(m);
            const auto f = za.WaitFor<MSG_S2C_ITEM_DISCARD_FAIL>(WAIT_MS);
            const bool quiet = StorageCellQuiet(za);
            const bool noGround = za.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 0).empty();
            Check(f && f->reason == DISCARD_BAD_SLOT && f->slot == ST_POTION && quiet && noGround,
                  "6 버리기에 501 → 사유 " + S(f ? f->reason : -1) + " (기대 1) · 501 칸 패킷 " + (quiet ? "없음" : "옴") + " · 땅 CREATE " + (noGround ? "없음" : "옴"));
        }
        {
            MSG_C2S_MAIL_SEND m{};
            char16_t to[CHAR_NAME_MAX_LEN];
            FreshCharacterName(to);   // 이름 규칙만 맞으면 된다 — 칸 검사가 이름 찾기 왕복보다 먼저(MailSystem.cpp BeginSend 5)
            std::memcpy(m.toName, to, sizeof(m.toName));
            Text(m.title, u"창고");
            m.itemCount = 1;
            m.items[0].slot = ST_POTION;
            m.items[0].count = 1;
            m.items[0].itemId = POTION;
            za.Send(m);
            const auto r = za.WaitFor<MSG_S2C_MAIL_RESULT>(SEND_WAIT_MS, [](const MSG_S2C_MAIL_RESULT& x) { return x.action == MAIL_SEND; });
            const bool quiet = StorageCellQuiet(za);
            Check(r && r->result == MAIL_BAD_SLOT && quiet,
                  "6 우편 첨부에 501 → 결과 " + S(r ? r->result : -1) + " (기대 9) · 501 칸 패킷 " + (quiet ? "없음" : "옴"));
        }
        Open(za, keeper);
        {
            const Listed l = ReadList(za, WAIT_MS);
            Check(l.got && l.ok && l.count == 2 && At(l.cells, ST_POTION).itemId == POTION && At(l.cells, ST_POTION).count == A_POTIONS - TAKE1 &&
                  At(l.cells, ST_HIDE).count == A_HIDES,
                  "6 다시 열기 → 목록 " + S(l.count) + "칸 " + Show(l.cells) + " (기대 2칸 · 500=3x3 · 501=1x7)");
        }

        Check(za.SizeMismatch() + zb.SizeMismatch() + zc.SizeMismatch() + zd.SizeMismatch() + ze.SizeMismatch() == 0,
              "크기가 어긋난 패킷 0 " + za.MismatchNote() + zb.MismatchNote() + zc.MismatchNote() + zd.MismatchNote() + ze.MismatchNote());
        // 시험 자체가 성립했나 — 도중에 끊긴 봇이 있으면 그 봇의 「거절 안 옴」은 서버 탓이 아니다
        std::string cut;
        for (size_t i = 0; i < g_bots.size(); ++i)
        {
            Idle(*g_bots[i], 50);   // 받기를 한 번 돌려야 끊김을 안다
            if (g_bots[i]->Closed())
                cut += "ABCDE"[i];
        }
        Check(cut.empty(), "5~6 동안 다섯 봇 모두 연결 유지 (끊긴 봇 " + (cut.empty() ? std::string("없음") : cut) + ")");
        g_bots.clear();
        for (Bot* b : { &za, &zb, &zc, &zd, &ze })
        {
            lists += b->Count(MsgType::S2C_STORAGE_LIST);
            fails += b->Count(MsgType::S2C_STORAGE_FAIL);
            b->Close();
        }
    }

    // ── 7 복사 없음 — 나갔다 다시 들어오기 ──
    Check(WaitDb([&] { return set.MetricSum(mon, "mmo_db_save_pending_leave") == 0; }, DB_WAIT_MS), "7 나간 뒤 남은 저장 0");
    Check(WaitDb([&] { return DbSum(db, idA, Bag(POTION)) == TAKE1 && DbSum(db, idA, Store(POTION)) == A_POTIONS - TAKE1; }, DB_WAIT_MS),
          "7 DB A 가방 금창약 " + S(DbSum(db, idA, Bag(POTION))) + " · 창고 금창약 " + S(DbSum(db, idA, Store(POTION))) +
          " (기대 3 · 7) · 창고 501 = " + S(DbSlot(db, idA, ST_POTION, POTION)));
    Check(DbSum(db, idA, "item_id=" + S(POTION)) == A_POTIONS,
          "7 DB A 금창약 합(가방 + 창고) " + S(DbSum(db, idA, "item_id=" + S(POTION))) + " (기대 처음 10 — 두 벌도 사라짐도 없음)");
    Check(DbSlot(db, idA, ST_HIDE, HIDE) == A_HIDES && DbSlot(db, idA, SLOT_WORN, DAGGER) == 1,
          "7 DB A 창고 500 뱀 가죽 " + S(DbSlot(db, idA, ST_HIDE, HIDE)) + " · 착용 단검 " + S(DbSlot(db, idA, SLOT_WORN, DAGGER)) + " (기대 3 · 1)");
    Check(DbSlot(db, idF, SLOT_A, POTION) == STACK && DbSlot(db, idF, SLOT_F2, POTION) == F_BAG_LEFT && DbSlot(db, idF, ST_POTION, POTION) == F_STORE_LEFT &&
          DbSum(db, idF, Bag(POTION)) == STACK + F_BAG_LEFT && DbSum(db, idF, Store(POTION)) == F_STORE_LEFT,
          "7 DB F 가방 " + S(DbSum(db, idF, Bag(POTION))) + " · 창고 " + S(DbSum(db, idF, Store(POTION))) + " · 합 " + S(DbSum(db, idF, "item_id=" + S(POTION))) +
          " (기대 108 · 42 · 처음 150 — 나눠 담다 사라짐도 두 벌도 없음)");
    Check(DbSlot(db, idC, ST_LAST, POTION) == 98 && DbSum(db, idC, Store(HIDE)) == 19 * 99 && DbSlot(db, idC, SLOT_A, POTION) == 5,
          "7 DB C 창고 519 = " + S(DbSlot(db, idC, ST_LAST, POTION)) + " · 뱀 가죽 " + S(DbSum(db, idC, Store(HIDE))) + " · 가방 " +
          S(DbSlot(db, idC, SLOT_A, POTION)) + " (기대 98 · 1881 · 5 — STORAGE_FULL 은 아무것도 안 옮김)");
    Check(DbSlot(db, idD, ST_HIDE, HIDE) == 3 && DbSlot(db, idD, ETC_LAST, HIDE) == 98 && DbSum(db, idD, Bag(HIDE)) == 19 * 99 + 98,
          "7 DB D 창고 500 = " + S(DbSlot(db, idD, ST_HIDE, HIDE)) + " · 가방 219 = " + S(DbSlot(db, idD, ETC_LAST, HIDE)) +
          " (기대 3 · 98 — BAG_FULL 은 아무것도 안 옮김)");
    Check(DbSlot(db, idB, SLOT_A, POTION) == 1 && DbSlot(db, idE, SLOT_A, POTION) == 1 &&
          DbInt(db, "SELECT COUNT(*) FROM inventory WHERE character_id IN (" + S(idB) + "," + S(idE) + ") AND slot BETWEEN 500 AND 519;") == 0,
          "7 DB B · E 가방 금창약 1 그대로 · 창고 줄 0");

    const int64_t rowsA2 = DbInt(db, "SELECT COUNT(*) FROM inventory WHERE character_id=" + S(idA) + ";");
    {
        Bot za;
        std::string why;
        const auto in2 = Relogin(a, sb, why) ? EnterTicket(za, a, port, why) : std::nullopt;
        Check(in2 && in2->listOk && At(in2->bag, bagSlot).itemId == POTION && At(in2->bag, bagSlot).count == TAKE1 &&
              At(in2->bag, SLOT_WORN).itemId == DAGGER && InRange(in2->bag, ST_BEGIN, WORN_BEGIN) == 0,
              "7 다시 입장 — 입장 목록 " + (in2 ? Show(in2->bag) : std::string("못 받음 ") + why) + " (기대 " + S(bagSlot) + "=1x3 · 900=4x1 · 500~ 없음)");
        const int32_t keeper = in2 ? FindNpc(za, KEEPER) : 0;
        Open(za, keeper);
        const Listed l = ReadList(za, WAIT_MS);
        Check(l.got && l.ok && l.count == 2 && At(l.cells, ST_POTION).itemId == POTION && At(l.cells, ST_POTION).count == A_POTIONS - TAKE1 &&
              At(l.cells, ST_HIDE).itemId == HIDE && At(l.cells, ST_HIDE).count == A_HIDES,
              "7 다시 열기 → 목록 " + S(l.count) + "칸 " + Show(l.cells) + " (기대 2칸 · 500=3x3 · 501=1x7)");
        Check(za.SizeMismatch() == 0, "크기가 어긋난 패킷 0 " + za.MismatchNote());
        lists += za.Count(MsgType::S2C_STORAGE_LIST);
        fails += za.Count(MsgType::S2C_STORAGE_FAIL);
    }

    // ── 8 지표 대조 — 들고 나는 양 ──
    const double put = set.Metric(mon, "mmo_storage_put_total", 0) - put0;
    const double taken = set.Metric(mon, "mmo_storage_taken_total", 0) - taken0;
    const double openedN = set.Metric(mon, "mmo_storage_opened_total", 0) - opened0;
    Check(put == A_POTIONS + F_PUT1 + F_BAG2, "8 맡긴 개수 지표 +" + S(static_cast<int64_t>(put)) + " (기대 151 = A 4 + 6 · F 90 + 51)");
    Check(taken == TAKE1 + STACK, "8 찾은 개수 지표 +" + S(static_cast<int64_t>(taken)) + " (기대 102 = A 3 · F 99)");
    const int64_t storedAF = DbSum(db, idA, Store(POTION)) + DbSum(db, idF, Store(POTION));
    Check(put - taken == static_cast<double>(storedAF),
          "8 맡김 − 찾음 = " + S(static_cast<int64_t>(put - taken)) + " · DB A · F 창고 금창약 " + S(storedAF) + " (같아야 한다)");
    Check(openedN == 5 && openedN == lists,
          "8 연 횟수 지표 +" + S(static_cast<int64_t>(openedN)) + " · 봇이 받은 목록 " + S(lists) + " (기대 5 = A 셋 + C 하나 + F 하나)");
    int wantTotal = 0, seenTotal = 0;
    for (int i = 0; i < REASONS; ++i)
    {
        const double d = set.Metric(mon, Rejects(REASON_LABEL[i]), 0) - rejected0[i];
        wantTotal += WANT_REJECTED[i];
        seenTotal += g_failSeen[i];
        Check(d == WANT_REJECTED[i] && g_failSeen[i] == WANT_REJECTED[i],
              std::string("8 거절 ") + REASON_LABEL[i] + " 지표 +" + S(static_cast<int64_t>(d)) + " · 받은 거절 " + S(g_failSeen[i]) +
              " (기대 " + S(WANT_REJECTED[i]) + ")");
    }
    Check(fails == wantTotal && seenTotal == wantTotal && g_failStray == 0,
          "8 받은 거절 합 " + S(fails) + " · 사유별 합 " + S(seenTotal) + " · 모르는 사유 " + S(g_failStray) + " (기대 " + S(wantTotal) + " · 0)");
    const double loaded = set.Metric(mon, "mmo_inv_loaded_slots_total", 0) - loaded0;
    const double skipped = set.MetricSum(mon, "mmo_inv_load_skipped_total", 0) - skipped0;
    const double badSlot = set.Metric(mon, "mmo_inv_load_skipped_total{reason=\"bad_slot\"}", 0) - badSlot0;
    Check(skipped == 1 && badSlot == 1 && loaded == static_cast<double>(rows0 - 1 + rowsA2),
          "8 불러온 칸 +" + S(static_cast<int64_t>(loaded)) + " · 건너뜀 +" + S(static_cast<int64_t>(skipped)) + "(칸 번호 오류 +" +
          S(static_cast<int64_t>(badSlot)) + ") (기대 DB 줄 " + S(rows0) + " − 1 + " + S(rowsA2) +
          " · 1(1) — 창고 줄은 안 버려지고 구간 밖 520 줄 하나만 칸 번호 오류로)");

    Check(set.MetricSum(mon, "mmo_db_failed_total") == 0, "DB 저장 실패 0");
    Check(set.Alive(ACCOUNT) && set.Alive(CHARACTER) && set.Alive(WORLD) && set.Alive(ZONE), "네 서버가 끝까지 살아 있음");
    return Finish(sb, set);
}
