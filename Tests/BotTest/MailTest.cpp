// 봇 테스트 4-e — 우편 (주요 테스트). 깨지면 보낸 쪽에서 안 빠지거나 두 번 받아 아이템·돈이 두 벌이 된다
//   JS mail/m0_smoke.js · m1_mail.js 의 시나리오를 옮겼다. 우편은 계정 번호가 있어야 해서 정식 입장 길(Login.h)로 들인다
//   서버 넷 = 계정 · 캐릭터 · 월드 · 존(이름 찾기 · 입장 번호가 링크를 탄다)
//   1 거절    : 없는 이름 → NO_TARGET · 아무것도 안 줄었다
//   2 보내기  : A 금창약 3 + 돈 200(수수료 100) → A 금창약 7 · 돈 700 · B 우편 한 줄 · 합(가방 + 안 받은 우편)은 수수료만 빠짐
//   3 받기    : 첨부 남은 우편 지우기 거절 → 받기 → B 금창약 3 · 돈 200 → 다시 받기 GONE(두 번 안 받힌다)
//   4 다시 들어오기: 둘 다 나갔다 들어와도 그대로
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "Bot.h"
#include "Db.h"
#include "Login.h"
#include "ServerSet.h"
#include "../../MMOServer/MMOServer/MailAttach.h"   // 첨부 바이트 꼴은 서버의 것 하나만 쓴다

using namespace BotTest;
using TestHelp::Check;

namespace
{
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr const char* ACCOUNT = "AccountServer.exe";
    constexpr const char* CHARACTER = "CharacterServer.exe";
    constexpr const char* WORLD = "WorldServer.exe";
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr int WAIT_MS = 5000;
    constexpr int SEND_WAIT_MS = 8000;           // 보내기 · 받기는 이름 찾기 · DB 확정 뒤에 답이 온다
    constexpr int DB_WAIT_MS = 5000;
    constexpr int32_t JOB = 1;
    constexpr int32_t POTION = 1;                // 금창약
    constexpr uint16_t USE_FIRST_SLOT = 100;     // Protocol.h INV_TAB_RANGES — 쓰는 탭 첫 칸
    constexpr int A_POTIONS = 10, SEND_POTIONS = 3;
    constexpr int64_t A_MONEY = 1000, SEND_MONEY = 200;
    constexpr int64_t FEE = 100;                 // Run/bin MMOServerConfig.ini [Mail] MailSendFee — 격리 폴더도 같은 값을 복사한다
    constexpr uint8_t CHARACTER_TAB = static_cast<uint8_t>(MailTab::CHARACTER);

    std::string S(int64_t v) { return std::to_string(v); }

    int64_t DbInt(const Db& db, const std::string& sql)
    {
        const auto c = db.Row(GAME_DB, sql);
        return c.empty() ? -1 : std::atoll(c[0].c_str());
    }
    int64_t DbPotions(const Db& db, int64_t id)
    {
        return DbInt(db, "SELECT COALESCE(SUM(count),0) FROM inventory WHERE character_id=" + S(id) + " AND item_id=" + S(POTION) + ";");
    }
    int64_t DbMoney(const Db& db, int64_t id)
    {
        return DbInt(db, "SELECT money FROM characters WHERE character_id=" + S(id) + ";");
    }

    // 살아 있는 우편(안 받음 · 안 지움 · 기한 안) — 돈 · 금창약 합과 줄 수. 첨부가 깨졌으면 broken
    struct InTransit
    {
        int rows = 0;
        int64_t money = 0;
        int64_t potions = 0;
        bool broken = false;
    };

    int HexNibble(char c)
    {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return -1;
    }

    InTransit AliveMail(const Db& db, const std::string& ids)
    {
        InTransit t;
        bool ok = false;
        const std::string out = db.Run(GAME_DB,
            "SELECT money, HEX(attach) FROM character_mail WHERE character_id IN (" + ids + ") "
            "AND taken_at IS NULL AND deleted_at IS NULL AND expires_at>NOW(3);", ok);
        if (!ok)
        {
            t.broken = true;
            return t;
        }
        size_t pos = 0;
        while (pos < out.size())
        {
            size_t end = out.find('\n', pos);
            std::string line = out.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
            pos = (end == std::string::npos) ? out.size() : end + 1;
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (line.empty())
                continue;
            const size_t tab = line.find('\t');
            ++t.rows;
            t.money += std::atoll(line.substr(0, tab).c_str());
            const std::string hex = tab == std::string::npos ? "" : line.substr(tab + 1);
            if (hex.empty() || hex == "NULL")
                continue;
            std::vector<uint8_t> bytes;
            for (size_t i = 0; i + 1 < hex.size(); i += 2)
            {
                const int hi = HexNibble(hex[i]), lo = HexNibble(hex[i + 1]);
                if (hi < 0 || lo < 0)
                    t.broken = true;
                bytes.push_back(static_cast<uint8_t>((hi << 4) | lo));
            }
            MailAttach::Items items;
            if (!MailAttach::Read(bytes.data(), static_cast<int>(bytes.size()), items))
            {
                t.broken = true;
                continue;
            }
            for (int i = 0; i < items.count; ++i)
                if (items.items[i].itemId == POTION)
                    t.potions += items.items[i].count;
        }
        return t;
    }

    bool WaitDb(const std::function<bool()>& pred, int ms)
    {
        return TestHelp::WaitUntil([&] {
            if (pred())
                return true;
            ::Sleep(200);
            return false;
        }, ms);
    }

    // 계정 로그인 → 캐릭터 서버 로그인 → 만들기. 캐릭터 서버 연결은 다시 고를 때 쓰려고 남긴다
    struct Person
    {
        CharLink link;
        int64_t id = 0;
        char16_t name[CHAR_NAME_MAX_LEN]{};
        std::string note;
    };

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
        int potions = -1;
        int64_t money = -1;
        int mailCount = -1;   // 입장 때 캐릭터 탭 수(EXACT 일 때만)
    };

    // 고르기 → 입장 번호로 존 입장 → 가방 · 돈 · 캐릭터 탭 수
    std::optional<Entered> Enter(Bot& bot, Person& p, int zonePort, std::string& why)
    {
        char code[ENTER_TICKET_MAX_LEN]{};
        const int sel = p.link.Select(p.id, 10000, code);
        if (sel != static_cast<int>(CharSelectResult::OK))
        {
            why = "고르기 " + S(sel);
            return std::nullopt;
        }
        if (!bot.Connect(zonePort) || !bot.EnterTicket(code) || !bot.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS))
        {
            why = "존 입장";
            return std::nullopt;
        }
        Entered e;
        if (const auto inv = bot.WaitRaw(MSG_S2C_INVENTORY::TYPE, WAIT_MS))
        {
            bool ok = false;
            const auto entries = InventoryEntries(*inv, ok);
            if (ok)
            {
                e.potions = 0;
                for (const auto& it : entries)
                    if (it.itemId == POTION)
                        e.potions += it.count;
            }
        }
        if (const auto m = bot.WaitFor<MSG_S2C_MONEY>(WAIT_MS))
            e.money = m->money;
        if (const auto c = bot.WaitFor<MSG_S2C_MAIL_COUNT>(WAIT_MS, [](const MSG_S2C_MAIL_COUNT& m) { return m.tab == CHARACTER_TAB; }))
            if (c->known == static_cast<uint8_t>(MailCountKind::EXACT))
                e.mailCount = c->count;
        return e;
    }

    template <size_t N>
    void Put(ChatChar (&cell)[N], const std::u16string& text)
    {
        for (size_t i = 0; i < N && i < text.size(); ++i)
            cell[i] = text[i];
    }

    std::optional<MSG_S2C_MAIL_RESULT> Result(Bot& bot, MailAction action, int ms)
    {
        return bot.WaitFor<MSG_S2C_MAIL_RESULT>(ms, [action](const MSG_S2C_MAIL_RESULT& r) { return r.action == static_cast<uint8_t>(action); });
    }

    int R(const std::optional<MSG_S2C_MAIL_RESULT>& r) { return r ? r->result : -1; }
    bool Is(const std::optional<MSG_S2C_MAIL_RESULT>& r, MailResult want) { return r && r->result == static_cast<uint8_t>(want); }

    // 목록 한 장(가변 길이 — 머리 8B + MailLine × count). 크기가 count 와 안 맞으면 nullopt
    std::optional<std::vector<MailLine>> ReadList(Bot& bot, int ms)
    {
        const auto p = bot.WaitRaw(MSG_S2C_MAIL_LIST::TYPE, ms);
        if (!p)
            return std::nullopt;
        const size_t head = offsetof(MSG_S2C_MAIL_LIST, lines);
        if (p->bytes.size() < head)
            return std::nullopt;
        const uint8_t count = static_cast<uint8_t>(p->bytes[offsetof(MSG_S2C_MAIL_LIST, count)]);
        if (p->bytes.size() != head + count * sizeof(MailLine))
            return std::nullopt;
        std::vector<MailLine> lines(count);
        if (count > 0)
            std::memcpy(lines.data(), p->bytes.data() + head, count * sizeof(MailLine));
        return lines;
    }

    std::string Tail(const std::string& s, size_t n = 1500)
    {
        return s.size() > n ? s.substr(s.size() - n) : s;
    }

    int Finish(Sandbox& sb, ServerSet& set)
    {
        const int rc = TestHelp::Finish("bot_mail");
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
    Sandbox sb("mail");
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty(), "격리 폴더 준비");

    ServerSet set(sb);
    const bool up = set.Start(ACCOUNT, sb.P().accMon) && set.Start(CHARACTER, sb.P().chrMon) &&
                    set.Start(WORLD, sb.P().worldMon) && set.Start(ZONE, sb.P().zoneMon, 30000);
    Check(up, "서버 넷 기동 (계정 · 캐릭터 · 월드 · 존)");
    if (!up)
        return Finish(sb, set);
    const int zonePort = sb.P().zone;
    const int mon = sb.P().zoneMon;

    Person a, b;
    const bool madeA = Make(a, sb);
    const bool madeB = madeA && Make(b, sb);
    Check(madeA && madeB, "A · B 계정 로그인 · 캐릭터 만들기 " + a.note + b.note);
    if (!madeA || !madeB)
        return Finish(sb, set);

    Db db;
    const std::string ids = S(a.id) + "," + S(b.id);
    std::string err;
    const bool seeded = db.Exec(GAME_DB,
        "INSERT INTO characters (character_id,x,y,map_id,level,exp,hp,mp,money,owner_zone,owner_seq) VALUES "
        "(" + S(a.id) + ",30,30,0,5,0,-1,-1," + S(A_MONEY) + ",0,0),(" + S(b.id) + ",31,30,0,5,0,-1,-1,0,0,0) "
        "ON DUPLICATE KEY UPDATE x=VALUES(x), y=VALUES(y), map_id=0, hp=-1, money=VALUES(money);\n"
        "DELETE FROM inventory WHERE character_id IN (" + ids + ");\n"
        "INSERT INTO inventory (character_id, slot, item_id, count) VALUES (" + S(a.id) + "," + S(USE_FIRST_SLOT) + "," + S(POTION) + "," + S(A_POTIONS) + ");\n",
        &err);
    Check(seeded, "심기 — A 마을 (30,30) 금창약 10 · 돈 1000 / B 빈손 " + err);
    if (!seeded)
        return Finish(sb, set);

    {
        Bot za, zb;
        std::string why;
        const auto inA = Enter(za, a, zonePort, why);
        Check(inA && inA->potions == A_POTIONS && inA->money == A_MONEY && inA->mailCount == 0,
              "A 정식 입장 — 금창약 " + S(inA ? inA->potions : -1) + " · 돈 " + S(inA ? inA->money : -1) +
              " · 캐릭터 탭 우편 " + S(inA ? inA->mailCount : -1) + " (기대 10 · 1000 · 0) " + why);
        if (!inA)
            return Finish(sb, set);

        // ── 1 거절 — 없는 이름 ──
        {
            MSG_C2S_MAIL_SEND m{};
            char16_t nobody[CHAR_NAME_MAX_LEN];
            FreshCharacterName(nobody);
            nobody[0] = u'없';
            std::memcpy(m.toName, nobody, sizeof(m.toName));
            Put(m.title, u"제목");
            za.Send(m);
            const auto r = Result(za, MailAction::SEND, SEND_WAIT_MS);
            Check(Is(r, MailResult::NO_TARGET) && DbMoney(db, a.id) == A_MONEY && DbPotions(db, a.id) == A_POTIONS,
                  "1 없는 이름 → NO_TARGET · A 그대로 (사유 " + S(R(r)) + " · 돈 " + S(DbMoney(db, a.id)) + " · 금창약 " + S(DbPotions(db, a.id)) + ")");
        }

        // ── 2 보내기 ──
        {
            MSG_C2S_MAIL_SEND m{};
            std::memcpy(m.toName, b.name, sizeof(m.toName));
            Put(m.title, u"물약 보냄");
            Put(m.body, u"첫 줄\n둘째 줄");
            m.money = SEND_MONEY;
            m.itemCount = 1;
            m.items[0].slot = USE_FIRST_SLOT;
            m.items[0].count = SEND_POTIONS;
            m.items[0].itemId = POTION;
            za.Send(m);
            const auto r = Result(za, MailAction::SEND, SEND_WAIT_MS);
            Check(Is(r, MailResult::OK), "2 보내기 OK (사유 " + S(R(r)) + ")");
        }
        // 결과는 DB 확정 뒤에 온다(Protocol.h MSG_C2S_MAIL_SEND 주석) — 기다리지 않고 바로 읽는다
        const int64_t ma = DbMoney(db, a.id), pa = DbPotions(db, a.id);
        Check(ma == A_MONEY - SEND_MONEY - FEE && pa == A_POTIONS - SEND_POTIONS,
              "2 A DB 돈 " + S(ma) + " · 금창약 " + S(pa) + " (기대 700 · 7)");
        const InTransit t1 = AliveMail(db, S(b.id));
        Check(t1.rows == 1 && t1.money == SEND_MONEY && t1.potions == SEND_POTIONS && !t1.broken,
              "2 B 우편 한 줄 — 돈 " + S(t1.money) + " · 금창약 " + S(t1.potions) + " · 줄 " + S(t1.rows) + " (기대 200 · 3 · 1)");
        {
            const InTransit all = AliveMail(db, ids);
            const int64_t potions = DbPotions(db, a.id) + DbPotions(db, b.id) + all.potions;
            const int64_t money = DbMoney(db, a.id) + DbMoney(db, b.id) + all.money;
            Check(potions == A_POTIONS && money == A_MONEY - FEE && !all.broken,
                  "2 합(가방 + 안 받은 우편) — 금창약 " + S(potions) + " · 돈 " + S(money) + " (기대 10 · 900, 수수료만 빠짐)");
        }

        // ── 3 받기 ──
        const auto inB = Enter(zb, b, zonePort, why);
        Check(inB && inB->potions == 0 && inB->money == 0 && inB->mailCount == 1,
              "3 B 정식 입장 — 캐릭터 탭 우편 " + S(inB ? inB->mailCount : -1) + " (기대 1) " + why);
        if (!inB)
            return Finish(sb, set);

        MSG_C2S_MAIL_LIST list{};
        list.tab = CHARACTER_TAB;
        zb.Send(list);
        const auto lines = ReadList(zb, WAIT_MS);
        const bool oneLine = lines && lines->size() == 1;
        const int64_t mailId = oneLine ? (*lines)[0].mailId : 0;
        Check(oneLine && std::memcmp((*lines)[0].fromName, a.name, sizeof(a.name)) == 0 && (*lines)[0].money == SEND_MONEY &&
              (*lines)[0].itemCount == 1 && (*lines)[0].items[0].itemId == POTION && (*lines)[0].items[0].count == SEND_POTIONS,
              "3 B 목록 한 줄 — 보낸 사람 A · 돈 200 · 금창약 3");

        MSG_C2S_MAIL_DELETE erase{};
        erase.tab = CHARACTER_TAB;
        erase.mailId = mailId;
        zb.Send(erase);
        const auto rErase = Result(zb, MailAction::ERASE, WAIT_MS);
        Check(Is(rErase, MailResult::CANNOT_DELETE) && AliveMail(db, S(b.id)).rows == 1,
              "3 첨부 남은 우편 지우기 → CANNOT_DELETE · 우편 그대로 (사유 " + S(R(rErase)) + ")");

        MSG_C2S_MAIL_TAKE take{};
        take.mailId = mailId;
        zb.Send(take);
        const auto rTake = Result(zb, MailAction::TAKE, SEND_WAIT_MS);
        Check(Is(rTake, MailResult::OK) && rTake->mailId == mailId, "3 받기 OK (사유 " + S(R(rTake)) + ")");
        const auto wireMoney = zb.WaitFor<MSG_S2C_MONEY>(WAIT_MS, [](const MSG_S2C_MONEY& m) { return m.money != 0; });
        Check(wireMoney && wireMoney->money == SEND_MONEY, "3 B 화면 돈 " + S(wireMoney ? wireMoney->money : -1) + " (기대 200)");
        const int64_t mb = DbMoney(db, b.id), pb = DbPotions(db, b.id);
        const int taken = static_cast<int>(DbInt(db, "SELECT COUNT(*) FROM character_mail WHERE mail_id=" + S(mailId) + " AND taken_at IS NOT NULL;"));
        Check(mb == SEND_MONEY && pb == SEND_POTIONS && taken == 1,
              "3 B DB 돈 " + S(mb) + " · 금창약 " + S(pb) + " · 받음 표시 " + S(taken) + " (기대 200 · 3 · 1)");

        zb.Send(take);
        const auto rAgain = Result(zb, MailAction::TAKE, SEND_WAIT_MS);
        ::Sleep(500);   // 두 번째가 잘못 반영됐다면 저장이 실릴 시간
        Check(Is(rAgain, MailResult::GONE) && DbMoney(db, b.id) == SEND_MONEY && DbPotions(db, b.id) == SEND_POTIONS,
              "3 다시 받기 → GONE · B 그대로 (사유 " + S(R(rAgain)) + " · 돈 " + S(DbMoney(db, b.id)) + " · 금창약 " + S(DbPotions(db, b.id)) + ")");
        {
            const InTransit all = AliveMail(db, ids);
            const int64_t potions = DbPotions(db, a.id) + DbPotions(db, b.id) + all.potions;
            const int64_t money = DbMoney(db, a.id) + DbMoney(db, b.id) + all.money;
            Check(potions == A_POTIONS && money == A_MONEY - FEE && all.rows == 0,
                  "3 합 — 금창약 " + S(potions) + " · 돈 " + S(money) + " · 남은 우편 " + S(all.rows) + " (기대 10 · 900 · 0)");
        }
        Check(za.SizeMismatch() == 0 && zb.SizeMismatch() == 0, "크기가 어긋난 패킷 0 " + za.MismatchNote() + zb.MismatchNote());
        za.Close();
        zb.Close();
    }

    // ── 4 다시 들어오기 ──
    Check(WaitDb([&] { return set.MetricSum(mon, "mmo_db_save_pending_leave") == 0; }, DB_WAIT_MS), "4 나간 뒤 남은 저장 0");
    {
        Bot za, zb;
        std::string why;
        const auto inA = Enter(za, a, zonePort, why);
        Check(inA && inA->potions == A_POTIONS - SEND_POTIONS && inA->money == A_MONEY - SEND_MONEY - FEE,
              "4 A 다시 입장 — 금창약 " + S(inA ? inA->potions : -1) + " · 돈 " + S(inA ? inA->money : -1) + " (기대 7 · 700) " + why);
        const auto inB = Enter(zb, b, zonePort, why);
        Check(inB && inB->potions == SEND_POTIONS && inB->money == SEND_MONEY && inB->mailCount == 0,
              "4 B 다시 입장 — 금창약 " + S(inB ? inB->potions : -1) + " · 돈 " + S(inB ? inB->money : -1) +
              " · 우편 " + S(inB ? inB->mailCount : -1) + " (기대 3 · 200 · 0) " + why);
    }

    Check(set.MetricSum(mon, "mmo_db_failed_total") == 0, "DB 저장 실패 0");
    Check(set.Alive(ACCOUNT) && set.Alive(CHARACTER) && set.Alive(WORLD) && set.Alive(ZONE), "네 서버가 끝까지 살아 있음");
    return Finish(sb, set);
}
