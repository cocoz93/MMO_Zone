// 봇 테스트 4-b — 땅의 아이템 줍기 → 가방 (주요 테스트). 깨지면 남의 아이템을 가져가거나 한 아이템이 두 벌이 된다
//   JS boss/s4_regen.js 의 「막타 주인 우선 줍기」 시나리오를 옮겼다(그 JS 는 몬스터 표 줄을 옛 꼴로 찾아 바꾸지 못하고 낡았다 — reuse-verdicts.md).
//   여기서는 표를 안 건드린다 — 운영자 강한 몸(공격 3000 · Player.h GM_ATTACK)이 구렁이(체력 300)를 한 대에 쓰러뜨린다
//   1 쓰러뜨림 : A(원거리 직업)가 /summon 2 로 부른 구렁이를 한 대 → 쓰러짐 · 허물(20)과 돈(7) 100 이 떨어짐(DropTable.csv 둘 다 100%)
//   2 남의 것  : 때리지 않은 B 가 그 자리에서 주우면 NOT_OWNER · B 가방·돈 그대로
//   3 주인     : A 가 주우면 땅에서 사라짐(PICKED · 주운 사람 A — B 도 봄) · 허물 1 · 돈 100
//   4 두 벌 없음: 다 주운 뒤 다시 주우면 NO_ITEM · DB 에 허물 1 · 돈 100 · B 는 0
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "Bot.h"
#include "Db.h"
#include "ServerSet.h"

using namespace BotTest;
using TestHelp::Check;

namespace
{
    constexpr int TEST_NO = 3;                     // 캐릭터 번호 대역 900,000,003,000 ~
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr int WAIT_MS = 5000;
    constexpr int DB_WAIT_MS = 5000;
    constexpr uint16_t GURYUNGI = 2;               // MonsterTable.csv 구렁이
    constexpr int32_t HIDE = 20;                   // 구렁이의 허물 — DropTable.csv 100% · 1개
    constexpr int32_t MONEY_ITEM = 7;              // 돈 — DropTable.csv 100% · 100
    constexpr int64_t MONEY_DROP = 100;
    constexpr int ATTACK_TRIES = 5;                // 공격 쿨타임 0.48초(CombatSystem.cpp) — 첫 대가 빗나가도 다시 친다
    constexpr int ARCHER_JOB = 2;                  // JobTable.csv 2 도적 · attackRange 5 — 고른 대상을 친다(소환 반경 3 안)
    constexpr int MELEE_JOB = 1;                   // JobTable.csv 1 전사
    constexpr uint8_t UP = 1, DOWN = 2, LEFT = 3, RIGHT = 4;   // Direction — Actor.h: UP = y-1

    struct Pos
    {
        float x = 0, y = 0;
    };

    struct Ground
    {
        int32_t groundId = 0;
        int32_t itemId = 0;
        int32_t count = 0;
        Pos at;
    };

    std::string F(float v)
    {
        char b[32];
        std::snprintf(b, sizeof(b), "%.2f", v);
        return b;
    }

    std::string Tail(const std::string& s, size_t n = 1500)
    {
        return s.size() > n ? s.substr(s.size() - n) : s;
    }

    void Idle(Bot& bot, int ms)
    {
        bot.WaitAny(ms, [](const Packet&) { return false; });
    }

    // 한 축을 걷는다 — 서버는 멈춤 좌표를 안 받으니 걸린 시간 × 속도가 결과(틱 40ms 만큼 오차 · 줍기 반경 2칸 안)
    void WalkAxis(Bot& bot, uint8_t dir, float dist, int32_t speed, Pos& me)
    {
        if (dist < 0.05f || speed <= 0)
            return;
        MSG_C2S_MOVE_START mv{};
        mv.direction = dir;
        mv.x = me.x;
        mv.y = me.y;
        bot.Send(mv, MsgType::C2S_MOVE_START);
        Idle(bot, static_cast<int>(dist / static_cast<float>(speed) * 1000.0f));
        MSG_C2S_MOVE_STOP st{};
        st.direction = dir;
        st.x = me.x;
        st.y = me.y;
        bot.Send(st, MsgType::C2S_MOVE_STOP);
        Idle(bot, 150);
        if (dir == RIGHT) me.x += dist;
        if (dir == LEFT) me.x -= dist;
        if (dir == DOWN) me.y += dist;
        if (dir == UP) me.y -= dist;
    }

    void WalkTo(Bot& bot, Pos& me, const Pos& to, int32_t speed)
    {
        const float dx = to.x - me.x;
        const float dy = to.y - me.y;
        WalkAxis(bot, dx > 0 ? RIGHT : LEFT, std::fabs(dx), speed, me);
        WalkAxis(bot, dy > 0 ? DOWN : UP, std::fabs(dy), speed, me);
    }

    int64_t DbInt(const Db& db, const std::string& sql)
    {
        const auto c = db.Row(GAME_DB, sql);
        return c.empty() ? -1 : std::atoll(c[0].c_str());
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

    int Fail(Sandbox& sb, ServerSet& set)
    {
        std::printf("--- 존 로그 끝\n%s\n", Tail(set.Log(ZONE)).c_str());
        sb.Keep();
        return TestHelp::Finish("bot_pickup");
    }
}

int main()
{
    Sandbox sb("pickup");
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevAdmin", 1);
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty(), "격리 폴더 준비 (개발용 입장 · 운영자 명령 켬)");

    Db db;
    const int64_t idA = TestCharacterId(TEST_NO, 1);
    const int64_t idB = TestCharacterId(TEST_NO, 2);
    const std::string a = std::to_string(idA), b = std::to_string(idB);
    std::string err;
    const bool seeded = db.Exec(GAME_DB,
        "DELETE FROM inventory WHERE character_id IN (" + a + "," + b + ");\n"
        "DELETE FROM characters WHERE character_id IN (" + a + "," + b + ");\n"
        "INSERT INTO characters (character_id, x, y, map_id, level, exp, job, money) VALUES "
        "(" + a + ",30,30,1,1,0," + std::to_string(ARCHER_JOB) + ",0),"
        "(" + b + ",31,30,1,1,0," + std::to_string(MELEE_JOB) + ",0);\n",
        &err);
    Check(seeded, "시험 캐릭터 둘 심기 — A 도적 (30,30) · B 전사 (31,30) · 빈 가방 · 돈 0 " + err);

    ServerSet set(sb);
    const int port = sb.P().zone;
    const int mon = sb.P().zoneMon;
    if (!seeded || !set.Start(ZONE, mon, 30000))
    {
        Check(false, "존 서버 기동");
        return Fail(sb, set);
    }

    Bot botB, botA;
    std::optional<MSG_S2C_CREATE_MY_PLAYER> meB, meA;
    if (botB.Connect(port) && botB.EnterDev(idB))
        meB = botB.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS);
    if (botA.Connect(port) && botA.EnterDev(idA))
        meA = botA.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS);
    Check(meA.has_value() && meB.has_value(), "A · B 입장");
    if (!meA || !meB)
        return Fail(sb, set);
    Pos posA{ meA->x, meA->y }, posB{ meB->x, meB->y };
    const int32_t walkSpeed = meA->speed;   // 강한 몸을 끈 뒤의 속도 — 입장 때 값

    // ── 1 쓰러뜨림 ──
    Check(botA.BecomeAdmin(WAIT_MS, true), "1 A 운영자 + 강한 몸");
    botA.Chat(u"/summon 2");
    std::optional<CreatePlayerEntry> boss;
    botA.WaitAny(WAIT_MS, [&](const Packet& p) {
        for (const auto& e : CreateEntries(p))
            if (e.displayChar == DISPLAY_MONSTER && e.defId == GURYUNGI)
            {
                boss = e;
                return true;
            }
        return false;
    });
    Check(boss.has_value(), "1 /summon 2 → A 가 구렁이 등장을 봄");
    if (!boss)
        return Fail(sb, set);

    bool dead = false;
    for (int i = 0; i < ATTACK_TRIES && !dead; ++i)
    {
        MSG_C2S_ATTACK atk{};
        atk.targetId = boss->playerId;
        botA.Send(atk, MsgType::C2S_ATTACK);
        dead = botA.WaitFor<MSG_S2C_DEATH>(600, [&](const MSG_S2C_DEATH& m) { return m.targetId == boss->playerId; }).has_value();
    }
    Check(dead, "1 A 가 구렁이를 쓰러뜨림 (구렁이 자리 " + F(boss->x) + "," + F(boss->y) + ")");
    if (!dead)
        return Fail(sb, set);

    // 떨어진 것 — 한 죽음의 줄들은 같은 틱에 온다. 무기(5%)가 섞일 수 있어 허물 · 돈만 판정한다
    std::vector<Ground> drops;
    for (const Packet& p : botA.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 1500))
    {
        if (p.bytes.size() != sizeof(MSG_S2C_GROUND_ITEM_CREATE))
            continue;
        MSG_S2C_GROUND_ITEM_CREATE m{};
        std::memcpy(&m, p.bytes.data(), sizeof(m));
        if (m.reason == static_cast<uint8_t>(GroundItemAppear::DROP))
            drops.push_back({ m.groundId, m.itemId, m.count, { m.x, m.y } });
    }
    const Ground* hide = nullptr;
    const Ground* money = nullptr;
    for (const auto& g : drops)
    {
        if (g.itemId == HIDE) hide = &g;
        if (g.itemId == MONEY_ITEM) money = &g;
    }
    Check(hide != nullptr && hide->count == 1, "1 허물 1개가 떨어짐 (떨어진 것 " + std::to_string(drops.size()) + "개)");
    Check(money != nullptr && money->count == MONEY_DROP, "1 돈 100 이 떨어짐");
    if (!hide || !money)
        return Fail(sb, set);
    Check(botA.ToggleStrongBody(WAIT_MS, false), "1 A 강한 몸 끔 (걷기 속도를 입장 때 값으로)");

    // ── 2 남의 것 ──
    WalkTo(botB, posB, hide->at, meB->speed);
    botB.Send(MSG_C2S_PICKUP{});
    const auto failB = botB.WaitFor<MSG_S2C_PICKUP_FAIL>(WAIT_MS);
    Check(failB && failB->reason == static_cast<uint8_t>(PickupFail::NOT_OWNER),
          "2 때리지 않은 B 가 허물 자리에서 주우면 NOT_OWNER (사유 " + std::to_string(failB ? failB->reason : -1) + ")");

    // ── 3 주인 ──
    WalkTo(botA, posA, hide->at, walkSpeed);
    botA.Send(MSG_C2S_PICKUP{});
    const auto pickedA = botA.WaitFor<MSG_S2C_GROUND_ITEM_DELETE>(WAIT_MS, [&](const MSG_S2C_GROUND_ITEM_DELETE& m) {
        return m.groundId == hide->groundId;
    });
    Check(pickedA && pickedA->reason == static_cast<uint8_t>(GroundItemGone::PICKED) && pickedA->pickerId == meA->playerId,
          "3 A 가 주움 — 허물이 땅에서 사라짐 (PICKED · 주운 사람 A)");
    const auto slot = botA.WaitFor<MSG_S2C_INVENTORY_SLOT>(WAIT_MS, [](const MSG_S2C_INVENTORY_SLOT& m) { return m.itemId == HIDE; });
    Check(slot && slot->count == 1, "3 A 가방 칸에 허물 1");
    const auto seenB = botB.WaitFor<MSG_S2C_GROUND_ITEM_DELETE>(WAIT_MS, [&](const MSG_S2C_GROUND_ITEM_DELETE& m) {
        return m.groundId == hide->groundId;
    });
    Check(seenB && seenB->pickerId == meA->playerId, "3 B 도 허물이 A 에게 주워진 것을 봄");

    // 돈 — 허물 옆 칸(GroundItemManager.cpp OFFSETS)이라 그 자리에서 줍기를 거듭한다. 가까운 것부터 하나씩
    std::optional<MSG_S2C_MONEY> moneyA;
    for (int i = 0; i < 3 && !moneyA; ++i)
    {
        botA.Send(MSG_C2S_PICKUP{});
        moneyA = botA.WaitFor<MSG_S2C_MONEY>(1000, [](const MSG_S2C_MONEY& m) { return m.money != 0; });   // 입장 때 받은 「돈 0」 한 장은 건너뛴다
    }
    Check(moneyA && moneyA->money == MONEY_DROP, "3 A 가 돈을 주움 — 가진 돈 " + std::to_string(moneyA ? moneyA->money : -1) + " (기대 100)");

    // ── 4 두 벌 없음 ──
    std::optional<MSG_S2C_PICKUP_FAIL> empty;
    for (int i = 0; i < 3 && !(empty && empty->reason == static_cast<uint8_t>(PickupFail::NO_ITEM)); ++i)
    {
        botA.Send(MSG_C2S_PICKUP{});
        empty = botA.WaitFor<MSG_S2C_PICKUP_FAIL>(1000);
    }
    Check(empty && empty->reason == static_cast<uint8_t>(PickupFail::NO_ITEM), "4 다 주운 뒤 다시 주우면 NO_ITEM");

    const std::string hideSql = "SELECT COALESCE(SUM(count),0) FROM inventory WHERE item_id=" + std::to_string(HIDE) + " AND character_id=";
    int64_t hideA = -1, moneyDbA = -1;
    const bool savedA = WaitDb([&] {
        hideA = DbInt(db, hideSql + a + ";");
        moneyDbA = DbInt(db, "SELECT money FROM characters WHERE character_id=" + a + ";");
        return hideA == 1 && moneyDbA == MONEY_DROP;
    }, DB_WAIT_MS);
    Check(savedA, "4 DB — A 허물 " + std::to_string(hideA) + " (기대 1) · 돈 " + std::to_string(moneyDbA) + " (기대 100)");
    const int64_t hideB = DbInt(db, hideSql + b + ";");
    const int64_t moneyDbB = DbInt(db, "SELECT money FROM characters WHERE character_id=" + b + ";");
    Check(hideB == 0 && moneyDbB == 0, "4 DB — B 허물 " + std::to_string(hideB) + " · 돈 " + std::to_string(moneyDbB) + " (기대 0 · 0)");

    Check(set.MetricSum(mon, "mmo_db_failed_total") == 0, "4 DB 저장 실패 0");
    Check(botA.SizeMismatch() == 0 && botB.SizeMismatch() == 0, "크기가 어긋난 패킷 0 " + botA.MismatchNote() + botB.MismatchNote());
    Check(set.Alive(ZONE), "서버가 끝까지 살아 있음");

    const int rc = TestHelp::Finish("bot_pickup");
    if (rc != 0)
    {
        std::printf("--- 존 로그 끝\n%s\n", Tail(set.Log(ZONE)).c_str());
        sb.Keep();
    }
    return rc;
}
