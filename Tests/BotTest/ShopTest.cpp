// 봇 테스트 4-c — 상점 사고팔기 (주요 테스트). 깨지면 돈이나 아이템이 사라지거나 거저 생긴다
//   JS npc/s1_shop.js 의 시나리오를 옮겼다. 값은 표에서 — 금창약(ItemTable.csv 1) 값 40 · 되팔면 반값 20(ShopSystem.cpp:20)
//   상대는 맵 0 의 푸줏간 주인(NpcTable.csv 1 · (56,40) · 반경 10 · 상점 1 — 금창약을 팔고 사들인다)
//   1 사기       : 금창약 3 → 칸 3 · 돈 1000 → 880 · DB 같음
//   2 거절은 그대로: 돈 모자람(상등 금창약 9 = 900) · 안 파는 물건(3) → 칸·돈 안 바뀜
//   3 팔기       : 그 칸 2 → 칸 1 · 돈 920 · DB 같음
//   4 거절은 그대로: 가진 것보다 많이 팔기(BAD_COUNT) · 빈 칸 팔기(BAD_SLOT)
//   5 다시 들어오기: 가방 금창약 1 · 돈 920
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
    constexpr int TEST_NO = 4;                     // 캐릭터 번호 대역 900,000,004,000 ~
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr int WAIT_MS = 5000;
    constexpr int DB_WAIT_MS = 5000;
    constexpr int QUIET_MS = 500;                  // 거절 뒤 칸·돈 패킷이 안 오는지 지켜보는 시간 — 틱 40ms 의 열 배 넘게
    constexpr uint16_t BUTCHER = 1;                // NpcTable.csv 1 푸줏간 주인 · 맵 0 (56,40) · 반경 10
    constexpr int32_t POTION = 1;                  // 금창약 — 값 40 · 상점 1 이 판다
    constexpr int32_t BIG_POTION = 2;              // 상등 금창약 — 값 100 · 상점 1 이 판다
    constexpr int32_t NOT_SOLD = 3;                // 상점 1 이 사들이기만 한다(ShopTable.csv sells 0)
    constexpr int64_t PRICE = 40, SELL_PRICE = 20;
    constexpr int64_t START_MONEY = 1000;

    std::string g_id;

    int64_t DbInt(const Db& db, const std::string& sql)
    {
        const auto c = db.Row(GAME_DB, sql);
        return c.empty() ? -1 : std::atoll(c[0].c_str());
    }
    int64_t DbPotions(const Db& db)
    {
        return DbInt(db, "SELECT COALESCE(SUM(count),0) FROM inventory WHERE character_id=" + g_id + " AND item_id=" + std::to_string(POTION) + ";");
    }
    int64_t DbMoney(const Db& db)
    {
        return DbInt(db, "SELECT money FROM characters WHERE character_id=" + g_id + ";");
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

    // 거절 한 번 — 사유를 돌려주고, 그 뒤 칸·돈 패킷이 안 왔는지(changed) 같이 본다. 거절이 안 오면 -1
    int Rejected(Bot& bot, bool& changed)
    {
        const auto f = bot.WaitFor<MSG_S2C_SHOP_FAIL>(WAIT_MS);
        changed = !bot.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, QUIET_MS).empty() | !bot.Collect(MSG_S2C_MONEY::TYPE, 0).empty();
        return f ? f->reason : -1;
    }

    bool Buy(Bot& bot, int32_t npc, int32_t item, int32_t count)
    {
        MSG_C2S_SHOP_BUY m{};
        m.header.size = sizeof(m);
        m.header.type = MSG_C2S_SHOP_BUY::TYPE;
        m.npcActorId = npc;
        m.itemId = item;
        m.count = count;
        return bot.SendRaw(&m, sizeof(m));
    }

    bool Sell(Bot& bot, int32_t npc, uint16_t slot, int32_t count, int32_t itemId)
    {
        MSG_C2S_SHOP_SELL m{};
        m.header.size = sizeof(m);
        m.header.type = MSG_C2S_SHOP_SELL::TYPE;
        m.npcActorId = npc;
        m.slot = slot;
        m.count = count;
        m.itemId = itemId;   // 그 칸에 있다고 보는 아이템
        return bot.SendRaw(&m, sizeof(m));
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
        return TestHelp::Finish("bot_shop");
    }
}

int main()
{
    Sandbox sb("shop");
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty(), "격리 폴더 준비 (개발용 입장 켬)");

    Db db;
    const int64_t id = TestCharacterId(TEST_NO, 1);
    g_id = std::to_string(id);
    std::string err;
    const bool seeded = db.Exec(GAME_DB,
        "DELETE FROM inventory WHERE character_id=" + g_id + ";\n"
        "DELETE FROM characters WHERE character_id=" + g_id + ";\n"
        "INSERT INTO characters (character_id, x, y, map_id, level, exp, job, money) VALUES (" + g_id + ",50,40,0,1,0,1," + S(START_MONEY) + ");\n",
        &err);
    Check(seeded, "시험 캐릭터 심기 — 맵 0 (50,40) · 푸줏간 주인 반경 안 · 빈 가방 · 돈 1000 " + err);

    ServerSet set(sb);
    const int port = sb.P().zone;
    const int mon = sb.P().zoneMon;
    if (!seeded || !set.Start(ZONE, mon, 30000))
    {
        Check(false, "존 서버 기동");
        return Fail(sb, set);
    }

    uint16_t slot = 0;
    {
        Bot a;
        std::optional<MSG_S2C_CREATE_MY_PLAYER> me;
        if (a.Connect(port) && a.EnterDev(id))
            me = a.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS);
        Check(me.has_value(), "입장");
        if (!me)
            return Fail(sb, set);
        const auto money0 = a.WaitFor<MSG_S2C_MONEY>(WAIT_MS);
        Check(money0 && money0->money == START_MONEY, "입장 때 돈 1000");

        int32_t npc = 0;
        a.WaitAny(WAIT_MS, [&](const Packet& p) {
            for (const auto& e : CreateEntries(p))
                if (e.displayChar == DISPLAY_NPC && e.defId == BUTCHER)
                {
                    npc = e.playerId;
                    return true;
                }
            return false;
        });
        Check(npc != 0, "푸줏간 주인이 보임 (액터 " + S(npc) + ")");
        if (npc == 0)
            return Fail(sb, set);

        // ── 1 사기 ──
        Buy(a, npc, POTION, 3);
        const auto bought = a.WaitFor<MSG_S2C_INVENTORY_SLOT>(WAIT_MS, [](const MSG_S2C_INVENTORY_SLOT& m) { return m.itemId == POTION; });
        const auto paid = a.WaitFor<MSG_S2C_MONEY>(WAIT_MS);
        Check(bought && bought->count == 3, "1 금창약 3 삼 → 칸 " + S(bought ? bought->count : -1) + " (기대 3)");
        Check(paid && paid->money == START_MONEY - 3 * PRICE, "1 돈 " + S(paid ? paid->money : -1) + " (기대 880)");
        if (!bought)
            return Fail(sb, set);
        slot = bought->slot;
        Check(WaitDb([&] { return DbPotions(db) == 3 && DbMoney(db) == START_MONEY - 3 * PRICE; }, DB_WAIT_MS),
              "1 DB 금창약 " + S(DbPotions(db)) + " · 돈 " + S(DbMoney(db)) + " (기대 3 · 880)");

        // ── 2 거절은 그대로 ──
        bool changed = false;
        Buy(a, npc, BIG_POTION, 9);   // 900 > 880
        int r = Rejected(a, changed);
        Check(r == static_cast<int>(ShopFail::NOT_ENOUGH_MONEY) && !changed, "2 돈 모자람 → NOT_ENOUGH_MONEY · 칸·돈 안 바뀜 (사유 " + S(r) + ")");
        Buy(a, npc, NOT_SOLD, 1);
        r = Rejected(a, changed);
        Check(r == static_cast<int>(ShopFail::NOT_SOLD_HERE) && !changed, "2 안 파는 물건 → NOT_SOLD_HERE · 칸·돈 안 바뀜 (사유 " + S(r) + ")");

        // ── 3 팔기 ──
        Sell(a, npc, slot, 2, POTION);
        const auto sold = a.WaitFor<MSG_S2C_INVENTORY_SLOT>(WAIT_MS, [&](const MSG_S2C_INVENTORY_SLOT& m) { return m.slot == slot; });
        const auto got = a.WaitFor<MSG_S2C_MONEY>(WAIT_MS);
        Check(sold && sold->count == 1, "3 2개 팖 → 칸 " + S(sold ? sold->count : -1) + " (기대 1)");
        Check(got && got->money == START_MONEY - 3 * PRICE + 2 * SELL_PRICE, "3 돈 " + S(got ? got->money : -1) + " (기대 920)");
        Check(WaitDb([&] { return DbPotions(db) == 1 && DbMoney(db) == START_MONEY - 3 * PRICE + 2 * SELL_PRICE; }, DB_WAIT_MS),
              "3 DB 금창약 " + S(DbPotions(db)) + " · 돈 " + S(DbMoney(db)) + " (기대 1 · 920)");

        // ── 4 거절은 그대로 ──
        Sell(a, npc, slot, 5, POTION);
        r = Rejected(a, changed);
        Check(r == static_cast<int>(ShopFail::BAD_COUNT) && !changed, "4 가진 것보다 많이 팔기 → BAD_COUNT · 칸·돈 안 바뀜 (사유 " + S(r) + ")");
        Sell(a, npc, static_cast<uint16_t>(slot + 1), 1, POTION);
        r = Rejected(a, changed);
        Check(r == static_cast<int>(ShopFail::BAD_SLOT) && !changed, "4 빈 칸 팔기 → BAD_SLOT · 칸·돈 안 바뀜 (사유 " + S(r) + ")");
        Check(a.SizeMismatch() == 0, "크기가 어긋난 패킷 0 " + a.MismatchNote());
        a.Close();
    }

    // ── 5 다시 들어오기 ──
    Check(WaitDb([&] { return set.MetricSum(mon, "mmo_db_save_pending_leave") == 0; }, DB_WAIT_MS), "5 나간 뒤 남은 저장 0");
    {
        Bot a2;
        std::optional<MSG_S2C_CREATE_MY_PLAYER> me;
        if (a2.Connect(port) && a2.EnterDev(id))
            me = a2.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS);
        Check(me.has_value(), "5 다시 입장");
        int potions = -1;
        if (const auto inv = a2.WaitRaw(MSG_S2C_INVENTORY::TYPE, WAIT_MS))
        {
            bool ok = false;
            const auto entries = InventoryEntries(*inv, ok);
            if (ok)
            {
                potions = 0;
                for (const auto& e : entries)
                    if (e.itemId == POTION)
                        potions += e.count;
            }
        }
        const auto money = a2.WaitFor<MSG_S2C_MONEY>(WAIT_MS);
        Check(potions == 1, "5 가방 금창약 " + S(potions) + " (기대 1)");
        Check(money && money->money == START_MONEY - 3 * PRICE + 2 * SELL_PRICE, "5 돈 " + S(money ? money->money : -1) + " (기대 920)");
    }

    Check(set.MetricSum(mon, "mmo_db_failed_total") == 0, "DB 저장 실패 0");
    Check(set.Alive(ZONE), "서버가 끝까지 살아 있음");

    const int rc = TestHelp::Finish("bot_shop");
    if (rc != 0)
    {
        std::printf("--- 존 로그 끝\n%s\n", Tail(set.Log(ZONE)).c_str());
        sb.Keep();
    }
    return rc;
}
