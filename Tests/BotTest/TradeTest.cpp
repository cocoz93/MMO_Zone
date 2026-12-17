// 봇 테스트 4-d — 거래 (주요 테스트). 깨지면 아이템·돈이 두 벌이 되거나 한쪽만 바뀌어 사라진다
//   JS trade/d4_trade.js · d3_pair.js 의 시나리오를 옮겼다. 맞바꾸기는 복사본에 해 보고 둘 다 될 때만 원본을 바꾼다(TradeSystem.cpp Swap)
//   1 맞바꾸기  : A 금창약 2 ↔ B 돈 300 → A 금창약 3 · 돈 300 / B 금창약 2 · 돈 200 · DB 같음 · 합(금창약 5 · 돈 500)은 그대로
//   2 그만두기  : 다시 열어 A 가 1개 올린 뒤 B 가 그만둠 → CANCELLED · DB 그대로
//   3 다시 들어오기: 둘 다 나갔다 들어와도 1 의 결과 그대로
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <optional>
#include <string>

#include "Bot.h"
#include "Db.h"
#include "ServerSet.h"

using namespace BotTest;
using TestHelp::Check;

namespace
{
    constexpr int TEST_NO = 5;                     // 캐릭터 번호 대역 900,000,005,000 ~
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr int WAIT_MS = 5000;
    constexpr int DB_WAIT_MS = 5000;
    constexpr int32_t POTION = 1;                  // 금창약
    constexpr uint16_t USE_FIRST_SLOT = 100;       // Protocol.h INV_TAB_RANGES — 쓰는 탭 첫 칸
    constexpr int A_POTIONS = 5, GIVE_POTIONS = 2;
    constexpr int64_t B_MONEY = 500, GIVE_MONEY = 300;

    std::string g_a, g_b;

    int64_t DbInt(const Db& db, const std::string& sql)
    {
        const auto c = db.Row(GAME_DB, sql);
        return c.empty() ? -1 : std::atoll(c[0].c_str());
    }
    int64_t DbPotions(const Db& db, const std::string& id)
    {
        return DbInt(db, "SELECT COALESCE(SUM(count),0) FROM inventory WHERE character_id=" + id + " AND item_id=" + std::to_string(POTION) + ";");
    }
    int64_t DbMoney(const Db& db, const std::string& id)
    {
        return DbInt(db, "SELECT money FROM characters WHERE character_id=" + id + ";");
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

    struct Entered
    {
        MSG_S2C_CREATE_MY_PLAYER me{};
        int potions = -1;
        int64_t money = -1;
    };

    std::optional<Entered> Enter(Bot& bot, int port, int64_t id)
    {
        if (!bot.Connect(port) || !bot.EnterDev(id))
            return std::nullopt;
        const auto me = bot.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS);
        if (!me)
            return std::nullopt;
        Entered e;
        e.me = *me;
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
        return e;
    }

    // A 가 B 에게 신청 → B 수락 → 둘 다 새 거래창을 받는다. 새 거래 번호를 돌려준다(못 열면 0)
    //   거래 번호로 가른다 — 앞 거래의 거래창이 아직 안 읽힌 채 남아 있어, 아무 거래창이나 받으면 B 의 수락이 서버에 닿기 전에
    //   돌아와 A 의 올리기가 NOT_IN_TRADE 로 거절됐다(12-17 — 160번 중 8번 「2 전제」 실패, 8번 모두 A 가 그 거절을 받음)
    uint32_t Open(Bot& a, Bot& b, int32_t bActor, uint32_t prevTradeId)
    {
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
        const auto fresh = [prevTradeId](const MSG_S2C_TRADE_STATE& m) { return m.tradeId != prevTradeId; };
        const auto sa = a.WaitFor<MSG_S2C_TRADE_STATE>(WAIT_MS, fresh);
        const auto sb = b.WaitFor<MSG_S2C_TRADE_STATE>(WAIT_MS, fresh);
        return sa && sb && sa->tradeId == sb->tradeId ? sa->tradeId : 0;
    }

    std::string S(int64_t v) { return std::to_string(v); }

    std::string Tail(const std::string& s, size_t n = 1500)
    {
        return s.size() > n ? s.substr(s.size() - n) : s;
    }

    int Fail(Sandbox& sb, ServerSet& set)
    {
        std::printf("--- 존 로그 끝\n%s\n", Tail(set.Log(ZONE)).c_str());
        sb.Keep();
        return TestHelp::Finish("bot_trade");
    }
}

int main()
{
    Sandbox sb("trade");
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty(), "격리 폴더 준비 (개발용 입장 켬)");

    Db db;
    const int64_t idA = TestCharacterId(TEST_NO, 1);
    const int64_t idB = TestCharacterId(TEST_NO, 2);
    g_a = std::to_string(idA);
    g_b = std::to_string(idB);
    std::string err;
    const bool seeded = db.Exec(GAME_DB,
        "DELETE FROM inventory WHERE character_id IN (" + g_a + "," + g_b + ");\n"
        "DELETE FROM characters WHERE character_id IN (" + g_a + "," + g_b + ");\n"
        "INSERT INTO characters (character_id, x, y, map_id, level, exp, job, money) VALUES "
        "(" + g_a + ",30,30,1,1,0,1,0),(" + g_b + ",31,30,1,1,0,1," + S(B_MONEY) + ");\n"
        "INSERT INTO inventory (character_id, slot, item_id, count) VALUES (" + g_a + "," + S(USE_FIRST_SLOT) + "," + S(POTION) + "," + S(A_POTIONS) + ");\n",
        &err);
    Check(seeded, "시험 캐릭터 둘 심기 — A (30,30) 금창약 5 · 돈 0 / B (31,30) 돈 500 " + err);

    ServerSet set(sb);
    const int port = sb.P().zone;
    const int mon = sb.P().zoneMon;
    if (!seeded || !set.Start(ZONE, mon, 30000))
    {
        Check(false, "존 서버 기동");
        return Fail(sb, set);
    }

    {
        Bot b, a;
        const auto inB = Enter(b, port, idB);
        const auto inA = Enter(a, port, idA);
        Check(inA && inB, "A · B 입장");
        if (!inA || !inB)
            return Fail(sb, set);
        Check(inA->potions == A_POTIONS && inB->money == B_MONEY, "입장 때 A 금창약 " + S(inA->potions) + " · B 돈 " + S(inB->money) + " (DB 에 심은 값)");

        // ── 1 맞바꾸기 ──
        const uint32_t trade1 = Open(a, b, inB->me.playerId, 0);
        Check(trade1 != 0, "1 A 신청 → B 수락 → 둘 다 거래창");
        MSG_C2S_TRADE_OFFER offer{};
        offer.slot = USE_FIRST_SLOT;
        offer.count = GIVE_POTIONS;
        offer.itemId = POTION;
        a.Send(offer);
        MSG_C2S_TRADE_MONEY money{};
        money.amount = GIVE_MONEY;
        b.Send(money);
        // 둘 다 상대 쪽이 올라온 거래창을 볼 때까지
        const auto stA = a.WaitFor<MSG_S2C_TRADE_STATE>(WAIT_MS, [](const MSG_S2C_TRADE_STATE& m) { return m.theirs.money == GIVE_MONEY && m.mine.count == 1; });
        const auto stB = b.WaitFor<MSG_S2C_TRADE_STATE>(WAIT_MS, [](const MSG_S2C_TRADE_STATE& m) { return m.theirs.count == 1 && m.mine.money == GIVE_MONEY; });
        Check(stA && stB && stB->theirs.items[0].count == GIVE_POTIONS, "1 거래창 — A 금창약 2 · B 돈 300 이 양쪽에 보임");

        a.Send(MSG_C2S_TRADE_COMMIT{});
        b.Send(MSG_C2S_TRADE_COMMIT{});
        const auto endA = a.WaitFor<MSG_S2C_TRADE_END>(WAIT_MS);
        const auto endB = b.WaitFor<MSG_S2C_TRADE_END>(WAIT_MS);
        Check(endA && endB && endA->reason == static_cast<uint8_t>(TradeEnd::DONE) && endB->reason == static_cast<uint8_t>(TradeEnd::DONE),
              "1 둘 다 교환하기 → DONE (사유 " + S(endA ? endA->reason : -1) + "," + S(endB ? endB->reason : -1) + ")");

        const auto slotA = a.WaitFor<MSG_S2C_INVENTORY_SLOT>(WAIT_MS, [](const MSG_S2C_INVENTORY_SLOT& m) { return m.slot == USE_FIRST_SLOT; });
        const auto moneyA = a.WaitFor<MSG_S2C_MONEY>(WAIT_MS);
        const auto slotB = b.WaitFor<MSG_S2C_INVENTORY_SLOT>(WAIT_MS, [](const MSG_S2C_INVENTORY_SLOT& m) { return m.itemId == POTION; });
        const auto moneyB = b.WaitFor<MSG_S2C_MONEY>(WAIT_MS);
        Check(slotA && slotA->count == A_POTIONS - GIVE_POTIONS && moneyA && moneyA->money == GIVE_MONEY,
              "1 A 칸 " + S(slotA ? slotA->count : -1) + " · 돈 " + S(moneyA ? moneyA->money : -1) + " (기대 3 · 300)");
        Check(slotB && slotB->count == GIVE_POTIONS && moneyB && moneyB->money == B_MONEY - GIVE_MONEY,
              "1 B 칸 " + S(slotB ? slotB->count : -1) + " · 돈 " + S(moneyB ? moneyB->money : -1) + " (기대 2 · 200)");

        int64_t pa = -1, ma = -1, pb = -1, mb = -1;
        const bool saved = WaitDb([&] {
            pa = DbPotions(db, g_a); ma = DbMoney(db, g_a); pb = DbPotions(db, g_b); mb = DbMoney(db, g_b);
            return pa == A_POTIONS - GIVE_POTIONS && ma == GIVE_MONEY && pb == GIVE_POTIONS && mb == B_MONEY - GIVE_MONEY;
        }, DB_WAIT_MS);
        Check(saved, "1 DB — A 금창약 " + S(pa) + " · 돈 " + S(ma) + " / B 금창약 " + S(pb) + " · 돈 " + S(mb) + " (기대 3 · 300 / 2 · 200)");
        Check(pa + pb == A_POTIONS && ma + mb == B_MONEY, "1 DB 합 — 금창약 " + S(pa + pb) + " · 돈 " + S(ma + mb) + " (기대 5 · 500, 생기거나 사라진 것 없음)");

        // ── 2 그만두기 ──
        const uint32_t trade2 = Open(a, b, inB->me.playerId, trade1);
        Check(trade2 != 0, "2 다시 열기 — 새 거래창 (거래 번호 " + S(trade1) + " → " + S(trade2) + ")");
        MSG_C2S_TRADE_OFFER one{};
        one.slot = USE_FIRST_SLOT;
        one.count = 1;
        one.itemId = POTION;
        a.Send(one);
        // 개수까지 본다 — 1 에서 둘이 교환하기를 누를 때 온 거래창(금창약 2)이 아직 안 읽힌 채 남아 있다(12-14 — 줄 수만 보다 그걸 집었다)
        const auto offered = b.WaitFor<MSG_S2C_TRADE_STATE>(WAIT_MS, [](const MSG_S2C_TRADE_STATE& m) { return m.theirs.count == 1 && m.theirs.items[0].count == 1; });
        Check(offered && offered->theirs.items[0].itemId == POTION && offered->theirs.items[0].count == 1,
              "2 전제 — A 가 올린 금창약 1 이 B 의 거래창에 보임 (줄 " + S(offered ? offered->theirs.count : -1) + " · 아이템 " +
              S(offered ? offered->theirs.items[0].itemId : -1) + " · 개수 " + S(offered ? offered->theirs.items[0].count : -1) + ")");
        b.Send(MSG_C2S_TRADE_CANCEL{});
        const auto cA = a.WaitFor<MSG_S2C_TRADE_END>(WAIT_MS);
        Check(cA && cA->reason == static_cast<uint8_t>(TradeEnd::CANCELLED) && cA->actorId == inB->me.playerId,
              "2 B 가 그만둠 → A 에게 CANCELLED (끝낸 사람 B)");
        ::Sleep(1000);   // 그만둔 뒤 저장이 있다면 실릴 시간 — 있으면 안 된다
        Check(DbPotions(db, g_a) == A_POTIONS - GIVE_POTIONS && DbPotions(db, g_b) == GIVE_POTIONS &&
              DbMoney(db, g_a) == GIVE_MONEY && DbMoney(db, g_b) == B_MONEY - GIVE_MONEY, "2 DB 그대로 (3 · 300 / 2 · 200)");
        Check(a.SizeMismatch() == 0 && b.SizeMismatch() == 0, "크기가 어긋난 패킷 0 " + a.MismatchNote() + b.MismatchNote());
        a.Close();
        b.Close();
    }

    // ── 3 다시 들어오기 ──
    Check(WaitDb([&] { return set.MetricSum(mon, "mmo_db_save_pending_leave") == 0; }, DB_WAIT_MS), "3 나간 뒤 남은 저장 0");
    {
        Bot b2, a2;
        const auto inB = Enter(b2, port, idB);
        const auto inA = Enter(a2, port, idA);
        Check(inA && inA->potions == A_POTIONS - GIVE_POTIONS && inA->money == GIVE_MONEY,
              "3 A 다시 입장 — 금창약 " + S(inA ? inA->potions : -1) + " · 돈 " + S(inA ? inA->money : -1) + " (기대 3 · 300)");
        Check(inB && inB->potions == GIVE_POTIONS && inB->money == B_MONEY - GIVE_MONEY,
              "3 B 다시 입장 — 금창약 " + S(inB ? inB->potions : -1) + " · 돈 " + S(inB ? inB->money : -1) + " (기대 2 · 200)");
    }

    Check(set.MetricSum(mon, "mmo_db_failed_total") == 0, "DB 저장 실패 0");
    Check(set.Alive(ZONE), "서버가 끝까지 살아 있음");

    const int rc = TestHelp::Finish("bot_trade");
    if (rc != 0)
    {
        std::printf("--- 존 로그 끝\n%s\n", Tail(set.Log(ZONE)).c_str());
        sb.Keep();
    }
    return rc;
}
