// 봇 테스트 — 아이템 버리기 (주요 테스트). 깨지면 아이템이 두 벌이 되거나(가방에 남고 땅에도 생김) 사라진다(가방에서 빠졌는데 땅에 없음)
//   설계 = MyDocs/claude-plans/ai-pipeline-night/phase2-c2-discard-design.md 5절. 와이어 번호 · 크기 · 사유 값은 숫자로 비교한다
//   (이름으로 비교하면 Protocol.h 와 같이 바뀌어 못 잡는다 — 공정 정의 테스트 단계 규칙)
//   1 버리기     : A 금창약 10 중 3 → A 칸 7 · A 와 옆의 B 가 땅 CREATE(DROP · 금창약 · 3 · A 자리) 한 장씩
//   2 주인 없음  : B 가 곧바로 주움 → B 칸 금창약 3 · A 가 DELETE(PICKED · 주운 사람 B)
//   3 그 칸 전부 : 남은 7 을 다 버림 → 칸 빔 · 땅 CREATE 7
//   4 거절       : 빈 칸 · 범위 밖 · 착용 칸 · 개수 0 · 개수 넘침 · 거래 불가 · 거래창에 올린 칸 → 사유 · 칸 번호 · 칸 패킷 0 · 땅 CREATE 0
//   5 복사 없음  : 거래를 그만둔 뒤 다른 칸에서 2 버리고 끊음 → 다시 들어오면 가방 · DB 가 뺀 뒤 값
//   6 쓰러짐     : 쓰러진 뒤 버리기 → DEAD
//   7 지표 대조  : 버린 개수 · 사유별 거절 수 · 땅에 놓인 수
#include <cmath>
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

// 와이어 못박기 — 설계서 3절의 숫자(Protocol.h 가 바뀌면 여기서 컴파일이 깨진다)
static_assert(sizeof(MSG_C2S_ITEM_DISCARD) == 10, "C2S_ITEM_DISCARD 10B (설계 3절)");
static_assert(sizeof(MSG_S2C_ITEM_DISCARD_FAIL) == 7, "S2C_ITEM_DISCARD_FAIL 7B (설계 3절)");
static_assert(static_cast<uint16_t>(MsgType::C2S_ITEM_DISCARD) == 1120, "C2S_ITEM_DISCARD 1120 (설계 3절)");
static_assert(static_cast<uint16_t>(MsgType::S2C_ITEM_DISCARD_FAIL) == 1121, "S2C_ITEM_DISCARD_FAIL 1121 (설계 3절)");

namespace
{
    constexpr int TEST_NO = 11;                    // 캐릭터 번호 대역 900,000,011,000 ~
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr int WAIT_MS = 5000;
    constexpr int DB_WAIT_MS = 5000;
    constexpr int QUIET_MS = 500;                  // 거절 뒤 칸 · 땅 패킷이 안 오는지 지켜보는 시간 — 틱 40ms 의 열 배 넘게

    constexpr int32_t POTION = 1;                  // 금창약 — 쓰는 탭 · 99 쌓임 · 거래 가능
    constexpr int32_t HIDE = 3;                    // 뱀 가죽 — 기타 탭. 이 시험의 사본 표에서만 거래 불가(trade 0)로 바꾼다
    constexpr int32_t DAGGER = 4;                  // 낡은 단검 — 장비. 착용 칸 900 에 심는다
    constexpr uint16_t SLOT_A = 100, SLOT_B = 101; // Protocol.h INV_TAB_RANGES — 쓰는 탭 첫 칸 · 둘째 칸
    constexpr uint16_t SLOT_HIDE = 200;            // 기타 탭 첫 칸
    constexpr uint16_t SLOT_WORN = 900;            // 착용 칸(EQUIP_SLOT_FIRST)
    constexpr uint16_t SLOT_OUT = 99;              // 어느 탭 구간에도 없는 번호(장비 0~19 · 쓰는 100~119 · 기타 200~219)
    constexpr int A_POTIONS = 10, B_POTIONS = 5, HIDES = 5;

    // 와이어 값 — 설계서 3절 DiscardFail(숫자로)
    constexpr int DEAD = 0, BAD_SLOT = 1, IN_TRADE = 2, NOT_DROPPABLE = 3, BAD_COUNT = 4;
    constexpr uint8_t APPEAR_DROP = 1;             // GroundItemAppear::DROP
    constexpr uint8_t GONE_PICKED = 1;             // GroundItemGone::PICKED

    const std::string HIDE_ROW = "3,뱀 가죽,etc,99,0,136,0,0,40,1,";
    const std::string HIDE_ROW_NO_TRADE = "3,뱀 가죽,etc,99,0,136,0,0,40,0,";

    std::string g_a, g_b;

    std::string S(int64_t v) { return std::to_string(v); }
    std::string F(float v)
    {
        char b[32];
        std::snprintf(b, sizeof(b), "%.2f", v);
        return b;
    }

    int64_t DbInt(const Db& db, const std::string& sql)
    {
        const auto c = db.Row(GAME_DB, sql);
        return c.empty() ? -1 : std::atoll(c[0].c_str());
    }
    int64_t DbItem(const Db& db, const std::string& id, int32_t item)
    {
        return DbInt(db, "SELECT COALESCE(SUM(count),0) FROM inventory WHERE character_id=" + id + " AND item_id=" + S(item) + ";");
    }
    int64_t DbSlot(const Db& db, const std::string& id, uint16_t slot)
    {
        return DbInt(db, "SELECT COALESCE(SUM(count),0) FROM inventory WHERE character_id=" + id + " AND slot=" + S(slot) + ";");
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

    void Idle(Bot& bot, int ms)
    {
        bot.WaitAny(ms, [](const Packet&) { return false; });   // 받기만 한다(세지 않음)
    }

    struct Entered
    {
        MSG_S2C_CREATE_MY_PLAYER me{};
        int slotA = -1, slotB = -1, hide = -1, worn = -1;   // 입장 목록의 칸 개수(없으면 0)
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
                e.slotA = e.slotB = e.hide = e.worn = 0;
                for (const auto& it : entries)
                {
                    if (it.slot == SLOT_A && it.itemId == POTION) e.slotA = it.count;
                    if (it.slot == SLOT_B && it.itemId == POTION) e.slotB = it.count;
                    if (it.slot == SLOT_HIDE && it.itemId == HIDE) e.hide = it.count;
                    if (it.slot == SLOT_WORN && it.itemId == DAGGER) e.worn = it.count;
                }
            }
        }
        return e;
    }

    bool Discard(Bot& bot, uint16_t slot, int32_t count)
    {
        MSG_C2S_ITEM_DISCARD m{};
        m.header.size = sizeof(m);
        m.header.type = MSG_C2S_ITEM_DISCARD::TYPE;
        m.slot = slot;
        m.count = count;
        return bot.SendRaw(&m, sizeof(m));
    }

    // 거절 한 번 — 사유와 요청 칸 번호를 돌려주고, 그 뒤 칸 패킷(본인) · 땅 CREATE(본인 · 옆 사람)가 안 왔는지 같이 본다. 거절이 안 오면 -1
    struct Reject
    {
        int reason = -1;
        int slot = -1;
        bool changed = false;
    };
    Reject Rejected(Bot& a, Bot& watcher)
    {
        Reject r;
        if (const auto f = a.WaitFor<MSG_S2C_ITEM_DISCARD_FAIL>(WAIT_MS))
        {
            r.reason = f->reason;
            r.slot = f->slot;
        }
        r.changed = !a.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, QUIET_MS).empty() |
                    !a.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 0).empty() |
                    !watcher.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 0).empty();
        return r;
    }

    std::string Tail(const std::string& s, size_t n = 1500)
    {
        return s.size() > n ? s.substr(s.size() - n) : s;
    }

    int Fail(Sandbox& sb, ServerSet& set)
    {
        std::printf("--- 존 로그 끝\n%s\n", Tail(set.Log(ZONE)).c_str());
        sb.Keep();
        return TestHelp::Finish("bot_item_discard");
    }

    std::string Rejects(const char* reason) { return std::string("mmo_inv_discard_rejected_total{reason=\"") + reason + "\"}"; }
}

int main()
{
    Sandbox sb("item_discard");
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevAdmin", 1);   // 6 /die
    std::string items = sb.ReadTable("ItemTable.csv");
    const size_t at = items.find(HIDE_ROW);
    const bool swapped = at != std::string::npos && items.find(HIDE_ROW, at + 1) == std::string::npos &&
                         sb.ReplaceTable("ItemTable.csv", items.replace(at, HIDE_ROW.size(), HIDE_ROW_NO_TRADE));
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty() && swapped, "격리 폴더 준비 (개발용 입장 · 운영자 켬 · 사본 표의 뱀 가죽을 거래 불가로)");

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
        "(" + g_a + ",30,30,1,1,0,1,0),(" + g_b + ",31,30,1,1,0,1,0);\n"
        "INSERT INTO inventory (character_id, slot, item_id, count) VALUES "
        "(" + g_a + "," + S(SLOT_A) + "," + S(POTION) + "," + S(A_POTIONS) + "),"
        "(" + g_a + "," + S(SLOT_B) + "," + S(POTION) + "," + S(B_POTIONS) + "),"
        "(" + g_a + "," + S(SLOT_HIDE) + "," + S(HIDE) + "," + S(HIDES) + "),"
        "(" + g_a + "," + S(SLOT_WORN) + "," + S(DAGGER) + ",1);\n",
        &err);
    Check(seeded, "시험 캐릭터 둘 심기 — A (30,30) 금창약 10 · 5 · 뱀 가죽 5 · 착용 단검 / B (31,30) 빈 가방 " + err);

    ServerSet set(sb);
    const int port = sb.P().zone;
    const int mon = sb.P().zoneMon;
    if (!seeded || !swapped || !set.Start(ZONE, mon, 30000))
    {
        Check(false, "존 서버 기동");
        return Fail(sb, set);
    }

    const double discarded0 = set.Metric(mon, "mmo_inv_items_discarded_total", 0);
    const double dropped0 = set.Metric(mon, "mmo_ground_items_dropped_total", 0);
    const char* REASONS[] = { "dead", "bad_slot", "in_trade", "not_droppable", "bad_count" };   // DiscardFail 순서
    double rejected0[5] = {};
    for (int i = 0; i < 5; ++i)
        rejected0[i] = set.Metric(mon, Rejects(REASONS[i]), 0);

    {
        Bot b, a;
        const auto inB = Enter(b, port, idB);
        const auto inA = Enter(a, port, idA);
        Check(inA && inB, "A · B 입장");
        if (!inA || !inB)
            return Fail(sb, set);
        Check(inA->slotA == A_POTIONS && inA->slotB == B_POTIONS && inA->hide == HIDES && inA->worn == 1,
              "입장 때 A 칸 " + S(inA->slotA) + " · " + S(inA->slotB) + " · 뱀 가죽 " + S(inA->hide) + " · 착용 " + S(inA->worn) + " (DB 에 심은 값)");
        Idle(a, 300);
        Idle(b, 300);
        a.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 0);
        b.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 0);

        // ── 1 버리기 ──
        Discard(a, SLOT_A, 3);
        const auto s1 = a.WaitFor<MSG_S2C_INVENTORY_SLOT>(WAIT_MS, [](const MSG_S2C_INVENTORY_SLOT& m) { return m.slot == SLOT_A; });
        Check(s1 && s1->itemId == POTION && s1->count == A_POTIONS - 3, "1 3개 버림 → A 칸 " + S(s1 ? s1->count : -1) + " (기대 7)");
        const auto gA = a.WaitFor<MSG_S2C_GROUND_ITEM_CREATE>(WAIT_MS);
        const auto gB = b.WaitFor<MSG_S2C_GROUND_ITEM_CREATE>(WAIT_MS);
        Check(gA && gA->itemId == POTION && gA->count == 3 && gA->reason == APPEAR_DROP,
              "1 A 가 땅 CREATE(DROP · 금창약 3) 를 봄 (개수 " + S(gA ? gA->count : -1) + " · 까닭 " + S(gA ? gA->reason : -1) + ")");
        Check(gB && gA && gB->groundId == gA->groundId && gB->count == 3, "1 옆의 B 도 같은 땅 아이템을 봄");
        Check(gA && std::fabs(gA->x - inA->me.x) < 0.5f && std::fabs(gA->y - inA->me.y) < 0.5f,
              "1 놓인 자리 = A 자리 (" + F(gA ? gA->x : -1) + "," + F(gA ? gA->y : -1) + " · A " + F(inA->me.x) + "," + F(inA->me.y) + ")");
        Idle(a, 200);
        Check(a.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 0).empty() && b.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 0).empty(),
              "1 땅 CREATE 는 한 장씩 (더 없음)");

        // ── 2 주인 없음 — B 가 곧바로 줍는다 ──
        b.Send(MSG_C2S_PICKUP{});
        const auto picked = b.WaitFor<MSG_S2C_INVENTORY_SLOT>(WAIT_MS, [](const MSG_S2C_INVENTORY_SLOT& m) { return m.itemId == POTION; });
        const auto pickFail = b.WaitFor<MSG_S2C_PICKUP_FAIL>(0);
        Check(picked && picked->count == 3 && !pickFail, "2 B 가 곧바로 주움 → B 칸 금창약 " + S(picked ? picked->count : -1) + " (기대 3 · 거절 없음)");
        const auto gone = a.WaitFor<MSG_S2C_GROUND_ITEM_DELETE>(WAIT_MS);
        Check(gone && gA && gone->groundId == gA->groundId && gone->reason == GONE_PICKED && gone->pickerId == inB->me.playerId,
              "2 A 가 DELETE(PICKED · 주운 사람 B) 를 봄");

        // ── 3 그 칸 전부 ──
        Discard(a, SLOT_A, A_POTIONS - 3);
        const auto s3 = a.WaitFor<MSG_S2C_INVENTORY_SLOT>(WAIT_MS, [](const MSG_S2C_INVENTORY_SLOT& m) { return m.slot == SLOT_A; });
        Check(s3 && s3->itemId == 0 && s3->count == 0, "3 남은 7 다 버림 → 칸 빔 (아이템 " + S(s3 ? s3->itemId : -1) + " · 개수 " + S(s3 ? s3->count : -1) + ")");
        const auto g3 = b.WaitFor<MSG_S2C_GROUND_ITEM_CREATE>(WAIT_MS);
        Check(g3 && g3->itemId == POTION && g3->count == A_POTIONS - 3, "3 땅 CREATE 금창약 " + S(g3 ? g3->count : -1) + " (기대 7)");
        Idle(a, 200);
        a.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 0);
        b.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 0);

        // ── 4 거절 — 아무것도 안 바뀐다 ──
        struct Case { uint16_t slot; int32_t count; int want; const char* what; };
        const Case cases[] = {
            { SLOT_A,    1,              BAD_SLOT,      "빈 칸" },
            { SLOT_OUT,  1,              BAD_SLOT,      "범위 밖 칸 99" },
            { SLOT_WORN, 1,              BAD_SLOT,      "착용 칸 900" },
            { SLOT_B,    0,              BAD_COUNT,     "개수 0" },
            { SLOT_B,    B_POTIONS + 1,  BAD_COUNT,     "개수가 칸보다 많음" },
            { SLOT_HIDE, 1,              NOT_DROPPABLE, "거래 불가 아이템" },
        };
        for (const auto& c : cases)
        {
            Discard(a, c.slot, c.count);
            const Reject r = Rejected(a, b);
            Check(r.reason == c.want && r.slot == c.slot && !r.changed,
                  std::string("4 ") + c.what + " → 사유 " + S(r.reason) + " (기대 " + S(c.want) + ") · 칸 " + S(r.slot) + " · 칸/땅 패킷 " + (r.changed ? "옴" : "없음"));
        }

        // 거래창에 올린 칸 — A 가 B 에게 거래를 열고 둘째 칸 1개를 올린 뒤 버리기
        MSG_C2S_TRADE_REQUEST req{};
        req.targetId = inB->me.playerId;
        a.Send(req);
        bool opened = false;
        if (const auto ask = b.WaitFor<MSG_S2C_TRADE_ASK>(WAIT_MS))
        {
            MSG_C2S_TRADE_ANSWER ans{};
            ans.requestId = ask->requestId;
            ans.accept = 1;
            b.Send(ans);
            opened = a.WaitFor<MSG_S2C_TRADE_STATE>(WAIT_MS).has_value();
        }
        MSG_C2S_TRADE_OFFER offer{};
        offer.slot = SLOT_B;
        offer.count = 1;
        a.Send(offer);
        const bool offered = a.WaitFor<MSG_S2C_TRADE_STATE>(WAIT_MS, [](const MSG_S2C_TRADE_STATE& m) { return m.mine.count == 1; }).has_value();
        Check(opened && offered, "4 거래창 열고 둘째 칸 1개 올림");
        a.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, 300);   // 올리기가 칸 패킷을 낸다면 여기서 비운다 — 아래 거절 판정과 섞이지 않게
        Discard(a, SLOT_B, 1);
        const Reject rt = Rejected(a, b);
        Check(rt.reason == IN_TRADE && rt.slot == SLOT_B && !rt.changed,
              "4 거래창에 올린 칸 → 사유 " + S(rt.reason) + " (기대 " + S(IN_TRADE) + ") · 칸 " + S(rt.slot) + " · 칸/땅 패킷 " + (rt.changed ? "옴" : "없음"));
        a.Send(MSG_C2S_TRADE_CANCEL{});
        Check(a.WaitFor<MSG_S2C_TRADE_END>(WAIT_MS).has_value(), "4 거래 그만둠");
        Idle(a, 200);

        // ── 5 복사 없음 — 그만둔 뒤(잠금 풀림) 둘째 칸에서 딱 1 버리고 곧바로 끊는다 ──
        //   1 = 개수 아래 끝(웹 오른쪽 클릭의 기본값). 1 · 3 에서 「3개」 · 「칸 전부」는 이미 본다 — 일부러 틀리기에서 `count < 1` → `<= 1` 을 못 잡아 더함
        a.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, 0);
        Discard(a, SLOT_B, 1);
        const auto s5 = a.WaitFor<MSG_S2C_INVENTORY_SLOT>(WAIT_MS, [](const MSG_S2C_INVENTORY_SLOT& m) { return m.slot == SLOT_B; });
        Check(s5 && s5->count == B_POTIONS - 1, "5 거래를 그만둔 뒤 1 버림 → 칸 " + S(s5 ? s5->count : -1) + " (기대 4 · 잠금 풀림)");
        Check(a.SizeMismatch() == 0 && b.SizeMismatch() == 0, "크기가 어긋난 패킷 0 " + a.MismatchNote() + b.MismatchNote());
        a.Close();
        b.Close();
    }

    Check(WaitDb([&] { return set.MetricSum(mon, "mmo_db_save_pending_leave") == 0; }, DB_WAIT_MS), "5 나간 뒤 남은 저장 0");
    Check(WaitDb([&] { return DbItem(db, g_a, POTION) == B_POTIONS - 1 && DbSlot(db, g_a, SLOT_B) == B_POTIONS - 1; }, DB_WAIT_MS),
          "5 DB A 금창약 " + S(DbItem(db, g_a, POTION)) + " · 둘째 칸 " + S(DbSlot(db, g_a, SLOT_B)) + " (기대 4 · 4 — 버린 11 은 가방에 없다)");
    Check(DbItem(db, g_a, HIDE) == HIDES && DbItem(db, g_a, DAGGER) == 1 && DbItem(db, g_b, POTION) == 3,
          "5 DB 거절된 것 그대로(뱀 가죽 " + S(DbItem(db, g_a, HIDE)) + " · 단검 " + S(DbItem(db, g_a, DAGGER)) + ") · B 가 주운 금창약 " + S(DbItem(db, g_b, POTION)));

    {
        Bot a2;
        const auto in2 = Enter(a2, port, idA);
        Check(in2 && in2->slotA == 0 && in2->slotB == B_POTIONS - 1 && in2->hide == HIDES && in2->worn == 1,
              "5 다시 입장 — 칸 " + S(in2 ? in2->slotA : -1) + " · " + S(in2 ? in2->slotB : -1) + " (기대 0 · 4) · 뱀 가죽 · 단검 그대로");

        // ── 6 쓰러짐 ──
        const bool admin = a2.BecomeAdmin(WAIT_MS);
        a2.Chat(u"/die");
        Idle(a2, 500);
        a2.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, 0);
        Discard(a2, SLOT_B, 1);
        int deadReason = -1;
        if (const auto f = a2.WaitFor<MSG_S2C_ITEM_DISCARD_FAIL>(WAIT_MS))
            deadReason = f->reason;
        const bool changed = !a2.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, QUIET_MS).empty();
        Check(admin && deadReason == DEAD && !changed, "6 쓰러진 뒤 버리기 → 사유 " + S(deadReason) + " (기대 " + S(DEAD) + ") · 칸 패킷 " + (changed ? "옴" : "없음"));
        Check(a2.SizeMismatch() == 0, "크기가 어긋난 패킷 0 " + a2.MismatchNote());
    }

    // ── 7 지표 대조 ──
    const int wantRejected[5] = { 1, 3, 1, 1, 2 };   // dead · bad_slot · in_trade · not_droppable · bad_count
    Check(WaitDb([&] { return set.Metric(mon, "mmo_inv_items_discarded_total", 0) - discarded0 == 3 + 7 + 1; }, DB_WAIT_MS),
          "7 버린 개수 지표 +" + S(static_cast<int64_t>(set.Metric(mon, "mmo_inv_items_discarded_total", 0) - discarded0)) + " (기대 11)");
    Check(set.Metric(mon, "mmo_ground_items_dropped_total", 0) - dropped0 == 3,
          "7 땅에 놓인 수 +" + S(static_cast<int64_t>(set.Metric(mon, "mmo_ground_items_dropped_total", 0) - dropped0)) + " (기대 3 — 성공한 버리기 셋)");
    for (int i = 0; i < 5; ++i)
    {
        const double d = set.Metric(mon, Rejects(REASONS[i]), 0) - rejected0[i];
        Check(d == wantRejected[i], std::string("7 거절 지표 ") + REASONS[i] + " +" + S(static_cast<int64_t>(d)) + " (기대 " + S(wantRejected[i]) + ")");
    }

    Check(set.MetricSum(mon, "mmo_db_failed_total") == 0, "DB 저장 실패 0");
    Check(set.Alive(ZONE), "서버가 끝까지 살아 있음");

    const int rc = TestHelp::Finish("bot_item_discard");
    if (rc != 0)
    {
        std::printf("--- 존 로그 끝\n%s\n", Tail(set.Log(ZONE)).c_str());
        sb.Keep();
    }
    return rc;
}
