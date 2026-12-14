// 봇 테스트 4-a — 저장 · 재접속 (주요 테스트). 깨지면 자리·아이템이 사라지거나 두 벌이 된다
//   JS boss/p1_persist.js 의 시나리오를 옮겼다(그 JS 는 실패해도 종료값 0 이라 회귀가 늘 「통과」로 셌다 — reuse-verdicts.md)
//   1 로그아웃 저장   : 아이템 받고 걷고 나감 → DB 자리 · 가방이 마지막 값
//   2 다시 들어오기   : DB 에 있는 자리에 나타나고 가방이 그대로
//   3 같은 캐릭터 두 접속 : 옛 접속은 끊기고, 새 접속은 옛 접속이 마지막에 걸어간 자리로 · 가방은 한 벌(복사 없음)
//   4 강제 종료       : 가방 변화는 그 틱에 저장 요청 → 서버를 죽여도 남는다(ItemHandler.cpp FlushInventory)
//   5 재시작 뒤       : 가방이 죽기 전과 같다 · DB 저장 실패 0
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <optional>
#include <string>

#include "Bot.h"
#include "Db.h"
#include "ServerSet.h"

using namespace BotTest;
using TestHelp::Check;

namespace
{
    constexpr int TEST_NO = 2;                     // 캐릭터 번호 대역 900,000,002,000 ~
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr int WAIT_MS = 5000;                  // 응답 한 번 시한 — 틱 40ms 의 백 배 넘게
    constexpr int DB_WAIT_MS = 5000;               // DB 에 써질 때까지 — 4번의 가방 저장은 2초 시한 안에 실렸다(한 번 돌려 봄)
    constexpr int WALK_MS = 600;                   // 이 시험 실측 한 번에 4.0칸(30→34→38) — 0.5칸 판정에 넉넉하고 세 번 걸어도 x≈60 끝에 안 닿는다
    constexpr int32_t POTION = 1;                  // 금창약(ItemTable.csv 1번 · 쓰는 탭 · 한 칸 99개)
    constexpr uint8_t RIGHT = 4;                   // Direction::RIGHT

    std::string g_id;   // 이 테스트의 캐릭터 번호(글자)

    struct Pos
    {
        float x = -1, y = -1;
    };

    Pos DbPos(const Db& db)
    {
        const auto c = db.Row(GAME_DB, "SELECT x, y FROM characters WHERE character_id=" + g_id + ";");
        if (c.size() < 2)
            return {};
        return { static_cast<float>(std::atof(c[0].c_str())), static_cast<float>(std::atof(c[1].c_str())) };
    }

    // 가방의 금창약 개수 합 — 칸이 갈려도 합으로 본다
    int DbPotions(const Db& db)
    {
        const auto c = db.Row(GAME_DB, "SELECT COALESCE(SUM(count), 0) FROM inventory WHERE character_id=" + g_id +
                                           " AND item_id=" + std::to_string(POTION) + ";");
        return c.empty() ? -1 : std::atoi(c[0].c_str());
    }

    bool WaitDb(const std::function<bool()>& pred, int ms)
    {
        return TestHelp::WaitUntil([&] {
            if (pred())
                return true;
            ::Sleep(200);   // mysql.exe 한 번에 수십 ms — 너무 자주 부르지 않는다
            return false;
        }, ms);
    }

    struct Entered
    {
        MSG_S2C_CREATE_MY_PLAYER me{};
        int potions = -1;   // 입장 때 받은 가방(S2C_INVENTORY)의 금창약 합. 못 받으면 -1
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
        const auto inv = bot.WaitRaw(MSG_S2C_INVENTORY::TYPE, WAIT_MS);
        if (inv)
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
        return e;
    }

    // 오른쪽으로 걷다 멈춘다 — 서버는 정지 좌표를 안 받으니 서버가 걸린 만큼이 결과
    void Walk(Bot& bot, float x, float y)
    {
        MSG_C2S_MOVE_START mv{};
        mv.direction = RIGHT;
        mv.x = x;
        mv.y = y;
        bot.Send(mv, MsgType::C2S_MOVE_START);
        bot.WaitAny(WALK_MS, [](const Packet&) { return false; });
        MSG_C2S_MOVE_STOP st{};
        st.direction = RIGHT;
        st.x = x;
        st.y = y;
        bot.Send(st, MsgType::C2S_MOVE_STOP);
        bot.WaitAny(200, [](const Packet&) { return false; });
    }

    // /item 으로 금창약 n 개 — 그 칸의 갱신(최종값)을 기다려 칸의 개수를 돌려준다. 못 받으면 -1
    int GivePotions(Bot& bot, int n)
    {
        const std::string count = std::to_string(n);
        if (!bot.Chat(u"/item 1 " + std::u16string(count.begin(), count.end())))
            return -1;
        const auto slot = bot.WaitFor<MSG_S2C_INVENTORY_SLOT>(WAIT_MS, [](const MSG_S2C_INVENTORY_SLOT& m) {
            return m.itemId == POTION;
        });
        return slot ? slot->count : -1;
    }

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

    int Fail(Sandbox& sb, ServerSet& set)
    {
        std::printf("--- 존 로그 끝\n%s\n", Tail(set.Log(ZONE)).c_str());
        sb.Keep();
        return TestHelp::Finish("bot_save_reconnect");
    }
}

int main()
{
    Sandbox sb("save_reconnect");
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevAdmin", 1);
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty(), "격리 폴더 준비 (개발용 입장 · 운영자 명령 켬)");

    Db db;
    const int64_t id = TestCharacterId(TEST_NO, 1);
    g_id = std::to_string(id);
    std::string err;
    const bool seeded = db.Exec(GAME_DB,
        "DELETE FROM inventory WHERE character_id=" + g_id + ";\n"
        "DELETE FROM characters WHERE character_id=" + g_id + ";\n"
        "INSERT INTO characters (character_id, x, y, map_id, level, exp) VALUES (" + g_id + ",30,30,1,1,0);\n",
        &err);
    Check(seeded, "시험 캐릭터 심기 (30,30) 마을 1 · 빈 가방 " + err);

    ServerSet set(sb);
    const int port = sb.P().zone;
    const int mon = sb.P().zoneMon;
    if (!seeded || !set.Start(ZONE, mon, 30000))
    {
        Check(false, "존 서버 기동");
        return Fail(sb, set);
    }

    // ── 1 로그아웃 저장 ──
    float savedX = 0;
    {
        Bot a;
        const auto in = Enter(a, port, id);
        Check(in.has_value(), "1 입장");
        if (!in)
            return Fail(sb, set);
        Check(in->potions == 0, "1 입장 때 가방에 금창약 없음 (받은 " + std::to_string(in->potions) + ")");
        Check(a.BecomeAdmin(WAIT_MS), "1 운영자 켬 (/gm 두 번 — 강한 몸은 끔)");
        Check(GivePotions(a, 2) == 2, "1 /item 1 2 → 그 칸 금창약 2");
        Walk(a, in->me.x, in->me.y);
        a.Close();   // 나가기 = 접속 끊기
        Pos p;
        const bool saved = WaitDb([&] { p = DbPos(db); return p.x > 30.5f && DbPotions(db) == 2; }, DB_WAIT_MS);
        Check(saved, "1 나간 뒤 DB — 오른쪽으로 걸은 자리(x " + F(p.x) + " > 30.5) · 금창약 " + std::to_string(DbPotions(db)) + " (기대 2)");
        savedX = p.x;
    }

    // ── 2 다시 들어오기 · 3 같은 캐릭터 두 접속 ──
    {
        Bot a2;
        const auto in2 = Enter(a2, port, id);
        Check(in2.has_value(), "2 다시 입장");
        if (!in2)
            return Fail(sb, set);
        Check(std::fabs(in2->me.x - savedX) < 0.01f, "2 DB 자리에 나타남 (받은 x " + F(in2->me.x) + " · DB " + F(savedX) + ")");
        Check(in2->potions == 2, "2 가방 그대로 — 금창약 " + std::to_string(in2->potions) + " (기대 2)");

        Walk(a2, in2->me.x, in2->me.y);   // 옛 접속이 걸어간 자리 — 아직 DB 에 없다(나가지 않았으니)

        Bot a3;
        const auto in3 = Enter(a3, port, id);
        Check(in3.has_value(), "3 같은 캐릭터로 두 번째 입장");
        if (!in3)
            return Fail(sb, set);
        const bool kicked = TestHelp::WaitUntil([&] {
            a2.WaitAny(20, [](const Packet&) { return false; });
            return a2.Closed();
        }, WAIT_MS);
        Check(kicked, "3 옛 접속은 끊김");
        Check(in3->me.x > savedX + 0.5f, "3 새 접속은 옛 접속이 걸어간 자리로 (x " + F(in3->me.x) + " > " + F(savedX) + " + 0.5) — 옛 접속 최종 저장이 불러오기보다 먼저");
        Check(in3->potions == 2, "3 가방은 한 벌 — 금창약 " + std::to_string(in3->potions) + " (기대 2, 복사 없음)");

        // ── 4 강제 종료 ──
        Check(a3.BecomeAdmin(WAIT_MS), "4 운영자 켬 (접속마다 다시)");
        Check(GivePotions(a3, 3) == 5, "4 /item 1 3 → 그 칸 금창약 5");
        const bool bagSaved = WaitDb([&] { return DbPotions(db) == 5; }, 2000);
        Check(bagSaved, "4 가방 변화는 나가기 전에 DB 로 — 2초 안에 금창약 5");
        const Pos before = DbPos(db);
        Walk(a3, in3->me.x, in3->me.y);
        const double failedBefore = set.MetricSum(mon, "mmo_db_failed_total");
        Check(failedBefore == 0, "4 죽이기 전 DB 저장 실패 0 (지표 " + F(static_cast<float>(failedBefore)) + ")");
        Check(set.Kill(ZONE), "4 존 서버 강제 종료");
        Check(DbPotions(db) == 5, "4 죽은 뒤 DB 가방 — 금창약 " + std::to_string(DbPotions(db)) + " (기대 5)");
        const Pos after = DbPos(db);
        std::printf("  [관찰] 강제 종료 뒤 DB 자리 x %s (죽기 전 DB %s) — 걷기는 주기 저장(%s초)·나갈 때만 실린다\n",
                    F(after.x).c_str(), F(before.x).c_str(), "300");
    }

    // ── 5 재시작 뒤 ──
    if (!set.Start(ZONE, mon, 30000))
    {
        Check(false, "5 존 서버 다시 기동");
        return Fail(sb, set);
    }
    {
        Bot a4;
        const auto in4 = Enter(a4, port, id);
        Check(in4.has_value(), "5 재시작 뒤 입장");
        if (in4)
        {
            const Pos p = DbPos(db);
            Check(in4->potions == 5, "5 가방이 죽기 전과 같음 — 금창약 " + std::to_string(in4->potions) + " (기대 5)");
            Check(std::fabs(in4->me.x - p.x) < 0.01f, "5 DB 자리에 나타남 (받은 x " + F(in4->me.x) + " · DB " + F(p.x) + ")");
        }
        a4.Close();
        Check(WaitDb([&] { return set.MetricSum(mon, "mmo_db_save_pending_leave") == 0; }, DB_WAIT_MS),
              "5 나간 뒤 남은 저장 0 (mmo_db_save_pending_leave)");
        Check(set.MetricSum(mon, "mmo_db_failed_total") == 0, "5 DB 저장 실패 0");
        Check(set.MetricSum(mon, "mmo_db_save_lost_total") == 0, "5 저장 잃음 0");
        Check(set.Alive(ZONE), "5 서버가 끝까지 살아 있음");
    }

    const int rc = TestHelp::Finish("bot_save_reconnect");
    if (rc != 0)
    {
        std::printf("--- 존 로그 끝\n%s\n", Tail(set.Log(ZONE)).c_str());
        sb.Keep();
    }
    return rc;
}
