// 봇 테스트 — DB 업그레이드 (주변 회귀 · 12-15 공정 다지기 4-C). 깨지면 새 버전을 올린 날 옛 캐릭터의 가방 · 창고 · 돈이 사라지거나 서버가 안 뜬다
//   다른 봇 테스트는 새 schema.sql 로 만든 시험 DB 에 줄을 심고 시작해서 「옛 DB 에 새 스키마를 덮어도 되나」를 아무도 안 봤다
//   기준 DB = Tests/BotTest/fixtures/gamedb.sql · accountdb.sql — 지난번 컨텐츠가 공정을 다 통과한 뒤 뜬 판(db-fixture.js). 그게 「옛 버전」이다
//   자기 DB 두 개(gamedb_upgrade_test · accountdb_upgrade_test)를 쓴다 — 기준 DB 로 갈아엎으니 다른 테스트의 gamedb_test 를 건드리지 않게(Sandbox.h 의 격리와 같은 까닭)
//     처음 한 번: node Tools/Pipeline/make-test-db.js --suffix _upgrade_test (서버 계정 셋의 권한까지)
//   1 기준 DB 올림   : 두 DB 의 테이블을 다 지우고 기준 DB 를 넣는다 → 테이블마다 줄 수
//   2 새 스키마 적용 : 리포의 schema.sql 두 장(DB 이름만 바꿈) — 옛 테이블에 열 추가 블록이 돌아야 한다
//   3 모양 대조      : 업그레이드한 DB 와 빈 DB 에 새로 만든 DB(*_schema_test)의 열 · 색인이 같아야 한다
//                      ★ 새 열을 CREATE TABLE 에만 넣고 열 추가 블록을 빠뜨리면 여기서 걸린다(새로 만든 DB 에만 그 열이 있다)
//   4 기준 캐릭터    : 개발용 입장 대역 캐릭터 중 창고 칸이 가장 많은 · 돈이 가장 많은 · 가방 칸이 가장 많은 셋
//                      (서버가 일부러 건너뛰는 줄 — 칸 번호 · 개수 · 돈이 범위 밖 — 이 있는 캐릭터는 고르지 않는다. 그런 줄은 다른 시험이 심은 것)
//   5 서버 넷 기동 → 셋이 개발용 입장 → 가방(입장 목록) · 돈(S2C_MONEY) · 창고(주모 앞에서 열기)가 DB 의 기준 값과 같다
//   6 지표           : 불러오기 건너뜀 0(가방 · 퀘스트) · DB 실패 0
//   자리는 바꾼다 — 셋을 주모 곁(맵 0)에 두고 체력을 처음 값(-1)으로. 대 보는 값(가방 · 창고 · 돈)은 안 건드린다
#include <cstdio>
#include <cstdlib>
#include <map>
#include <optional>
#include <regex>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "Bot.h"
#include "Db.h"
#include "ServerSet.h"

#ifndef BOTTEST_SOURCE
#error "BOTTEST_SOURCE(리포 뿌리)를 CMake 가 넣어 줘야 한다 — schema.sql 과 기준 DB 를 읽는다"
#endif

using namespace BotTest;
using TestHelp::Check;

namespace
{
    constexpr const char* UP_GAME = "gamedb_upgrade_test";
    constexpr const char* UP_ACC = "accountdb_upgrade_test";
    constexpr const char* NEW_GAME = "gamedb_schema_test";      // 대조용 — 빈 DB 에 새 스키마로 만든 판. 끝에 지운다
    constexpr const char* NEW_ACC = "accountdb_schema_test";
    constexpr const char* ACCOUNT = "AccountServer.exe";
    constexpr const char* CHARACTER = "CharacterServer.exe";
    constexpr const char* WORLD = "WorldServer.exe";
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr int WAIT_MS = 5000;
    constexpr int32_t KEEPER = 2;                                 // NpcTable.csv 2 주막 주모 — 창고지기 · 맵 0 (68,38) · 반경 10
    constexpr int64_t DEV_FIRST = int64_t{ 1 } << 31;            // EntryHandler.h DEV_CHARACTER_ID_MIN
    constexpr int64_t DEV_END = 1000000000000;                   // EntryHandler.h ROSTER_CHARACTER_ID_FIRST
    constexpr int64_t MONEY_LIMIT = 100000000;                   // Item.h MONEY_MAX — 넘으면 서버가 0 으로 시작(BAD_MONEY)
    constexpr int STACK_LIMIT = 99;                              // 아이템 표의 가장 큰 쌓임 — 넘는 줄은 서버가 건너뛴다(BAD_COUNT)
    const int SPOTS[3][2] = { { 67, 40 }, { 66, 40 }, { 68, 41 } };   // 주모에서 2~3칸 · 막힌 칸 아님(창고 시험과 같은 자리)

    std::string S(int64_t v) { return std::to_string(v); }
    std::string Tail(const std::string& s, size_t n = 1500) { return s.size() > n ? s.substr(s.size() - n) : s; }

    std::vector<std::string> Lines(const std::string& s)
    {
        std::vector<std::string> out;
        size_t pos = 0;
        while (pos < s.size())
        {
            size_t end = s.find('\n', pos);
            if (end == std::string::npos)
                end = s.size();
            std::string line = s.substr(pos, end - pos);
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (!line.empty())
                out.push_back(line);
            pos = end + 1;
        }
        return out;
    }

    int64_t Int(const Db& db, const std::string& sql)
    {
        const auto c = db.Row(UP_GAME, sql);
        return c.empty() || c[0].empty() || c[0] == "NULL" ? -1 : std::atoll(c[0].c_str());
    }

    // 칸 번호가 서버가 받는 구간(가방 탭 · 착용 · 창고) 안인가 — Protocol.h 상수로 만든다(구간이 바뀌면 같이 바뀌게)
    std::string ValidSlotSql()
    {
        std::string s = "(";
        for (const auto& r : INV_TAB_RANGES)
            s += "slot BETWEEN " + S(r.firstSlot) + " AND " + S(r.firstSlot + r.slotCount - 1) + " OR ";
        s += "slot BETWEEN " + S(EQUIP_SLOT_FIRST) + " AND " + S(EQUIP_SLOT_FIRST + INVENTORY_WORN_SLOTS - 1) + " OR ";
        s += "slot BETWEEN " + S(STORAGE_SLOT_FIRST) + " AND " + S(STORAGE_SLOT_FIRST + STORAGE_SLOTS - 1) + ")";
        return s;
    }
    const std::string STORE = "slot BETWEEN " + S(STORAGE_SLOT_FIRST) + " AND " + S(STORAGE_SLOT_FIRST + STORAGE_SLOTS - 1);

    // 그 DB 의 테이블을 다 지운다 — 기준 DB 에 없는 새 테이블이 남으면 「새 스키마가 테이블을 만드나」를 못 본다
    bool DropAll(const Db& db, const std::string& name, std::string& err)
    {
        bool ok = false;
        const std::string list = db.Run(name, "SELECT GROUP_CONCAT(CONCAT('`', TABLE_NAME, '`')) FROM information_schema.TABLES WHERE TABLE_SCHEMA='" + name + "';", ok);
        if (!ok)
        {
            err = list;
            return false;
        }
        const auto l = Lines(list);
        if (l.empty() || l[0] == "NULL")
            return true;
        return db.Exec(name, "SET FOREIGN_KEY_CHECKS=0;\nDROP TABLE IF EXISTS " + l[0] + ";\n", &err);
    }

    // 리포의 schema.sql 한 장 — DB 이름만 바꾼다(낱말 경계 — make-test-db.js 와 같은 규칙. 정보 스키마 조회의 'gamedb' 글자도 같이 바뀌어야 열 추가 블록이 이 DB 를 본다)
    std::string Schema(const char* rel, const char* from, const std::string& to)
    {
        const std::string text = ReadBytes(fs::path(BOTTEST_SOURCE) / rel);
        return std::regex_replace(text, std::regex(std::string("\\b") + from + "\\b"), to);
    }

    // 열 · 색인 모양 — 한 줄에 하나. 순서(ORDINAL_POSITION)는 안 본다: 서버 문장은 열 이름을 다 적는다(DBWorker.cpp kCharColumns)
    std::vector<std::string> Shape(const Db& db, const std::string& schema)
    {
        bool ok = false;
        const std::string out = db.Run(UP_GAME,
            "SELECT CONCAT_WS(' | ', TABLE_NAME, COLUMN_NAME, COLUMN_TYPE, IS_NULLABLE, IFNULL(COLUMN_DEFAULT, '(없음)'), EXTRA) "
            "FROM information_schema.COLUMNS WHERE TABLE_SCHEMA='" + schema + "' ORDER BY TABLE_NAME, COLUMN_NAME;\n"
            "SELECT CONCAT_WS(' | ', TABLE_NAME, '색인', INDEX_NAME, NON_UNIQUE, SEQ_IN_INDEX, COLUMN_NAME) "
            "FROM information_schema.STATISTICS WHERE TABLE_SCHEMA='" + schema + "' ORDER BY TABLE_NAME, INDEX_NAME, SEQ_IN_INDEX;\n", ok);
        return ok ? Lines(out) : std::vector<std::string>{ "(못 읽음) " + out };
    }

    // a 에만 있는 줄 — 앞의 몇 개만 글로. 한 줄로 이어 붙인다(실행기는 칸의 첫 줄만 칸 글로 읽는다 — 줄을 바꾸면 어느 열인지가 결과 파일에서 빠진다)
    std::string OnlyIn(const std::vector<std::string>& a, const std::vector<std::string>& b, int& n)
    {
        const std::set<std::string> other(b.begin(), b.end());
        std::string s;
        n = 0;
        for (const auto& l : a)
            if (!other.count(l) && ++n <= 4)
                s += " [" + l + "]";
        return s;
    }

    // 칸 번호 → (아이템 번호, 개수) — 받은 목록과 DB 줄을 같은 꼴로 견준다
    using Cells = std::map<int, std::pair<int, int>>;
    Cells DbCells(const Db& db, int64_t id, const std::string& where)
    {
        bool ok = false;
        Cells c;
        for (const auto& l : Lines(db.Run(UP_GAME, "SELECT slot, item_id, count FROM inventory WHERE character_id=" + S(id) + " AND item_id<>0 AND (" + where + ") ORDER BY slot;", ok)))
        {
            int slot = 0, item = 0, count = 0;
            if (sscanf_s(l.c_str(), "%d\t%d\t%d", &slot, &item, &count) == 3)
                c[slot] = { item, count };
        }
        return c;
    }
    std::string Show(const Cells& c)
    {
        std::string s;
        int n = 0;
        for (const auto& [slot, v] : c)
        {
            if (++n > 6)
                return s + " …(" + S(static_cast<int64_t>(c.size())) + "칸)";
            s += (s.empty() ? "" : " ") + S(slot) + "=" + S(v.first) + "x" + S(v.second);
        }
        return s.empty() ? "(빔)" : s;
    }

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

    struct Pick
    {
        const char* why;
        int64_t id = 0;
        int64_t money = -1;
        Cells bag, store;
    };

    int Finish(Sandbox& sb, ServerSet* set)
    {
        Db db;
        db.Exec(UP_GAME, std::string("DROP DATABASE IF EXISTS ") + NEW_GAME + ";\nDROP DATABASE IF EXISTS " + NEW_ACC + ";\n");
        const int rc = TestHelp::Finish("bot_db_upgrade");
        if (rc != 0)
        {
            if (set)
                std::printf("--- 존 로그 끝\n%s\n", Tail(set->Log(ZONE)).c_str());
            sb.Keep();
        }
        return rc;
    }
}

int main()
{
    Sandbox sb("db_upgrade");
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);
    sb.Ini("MMOServerConfig.ini", "DB", "Database", UP_GAME);
    sb.Ini("MMOServerConfig.zone2.ini", "DB", "Database", UP_GAME);
    sb.Ini("CharacterServerConfig.ini", "DB", "Database", UP_GAME);
    sb.Ini("AccountServerConfig.ini", "DB", "Database", UP_ACC);
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty(), std::string("격리 폴더 준비 (개발용 입장 · DB = ") + UP_GAME + " · " + UP_ACC + ")");

    Db db;
    std::string err;

    // ── 1 기준 DB 올림 ──
    const fs::path fixtures = fs::path(BOTTEST_SOURCE) / "Tests" / "BotTest" / "fixtures";
    const std::string gameSql = ReadBytes(fixtures / "gamedb.sql"), accSql = ReadBytes(fixtures / "accountdb.sql");
    bool loaded = !gameSql.empty() && !accSql.empty();
    if (loaded)
        loaded = DropAll(db, UP_GAME, err) && DropAll(db, UP_ACC, err) && db.Exec(UP_GAME, gameSql, &err) && db.Exec(UP_ACC, accSql, &err);
    const int64_t chars0 = Int(db, "SELECT COUNT(*) FROM characters;"), inv0 = Int(db, "SELECT COUNT(*) FROM inventory;");
    const int64_t store0 = Int(db, "SELECT COUNT(*) FROM inventory WHERE " + STORE + ";");
    Check(loaded && chars0 > 0 && inv0 > 0 && store0 > 0,
          "1 기준 DB 올림 — 캐릭터 " + S(chars0) + " · 가방/창고 줄 " + S(inv0) + " (창고 " + S(store0) + ")" +
              (gameSql.empty() ? " · fixtures/gamedb.sql 없음" : "") + (err.empty() ? "" : " · " + Tail(err, 400)) +
              (loaded ? "" : " — 처음이면 node Tools/Pipeline/make-test-db.js --suffix _upgrade_test"));
    if (!loaded)
        return Finish(sb, nullptr);

    // ── 2 새 스키마 적용 ──
    const char* GAME_SCHEMA = "MMOServer/MMOServer/DB/schema.sql";
    const char* ACC_SCHEMA = "AccountServer/DB/schema.sql";
    err.clear();
    const bool applied = db.Exec(UP_GAME, Schema(GAME_SCHEMA, "gamedb", UP_GAME), &err) && db.Exec(UP_ACC, Schema(ACC_SCHEMA, "accountdb", UP_ACC), &err);
    Check(applied, "2 새 schema.sql 두 장을 기준 DB 에 적용 — 오류 없음 " + Tail(err, 400));

    // ── 3 모양 대조 — 빈 DB 에 새로 만든 판과 ──
    err.clear();
    const bool made = db.Exec(UP_GAME, std::string("DROP DATABASE IF EXISTS ") + NEW_GAME + ";\nDROP DATABASE IF EXISTS " + NEW_ACC + ";\n", &err) &&
                      db.Exec(UP_GAME, Schema(GAME_SCHEMA, "gamedb", NEW_GAME), &err) && db.Exec(UP_GAME, Schema(ACC_SCHEMA, "accountdb", NEW_ACC), &err);
    Check(made, "3 대조용 DB 를 빈 DB 에 새 스키마로 만듦 " + Tail(err, 400));
    for (const auto& [up, fresh, label] : { std::tuple<const char*, const char*, const char*>{ UP_GAME, NEW_GAME, "gamedb" }, { UP_ACC, NEW_ACC, "accountdb" } })
    {
        const auto a = Shape(db, up), b = Shape(db, fresh);
        int onlyUp = 0, onlyNew = 0;
        const std::string su = OnlyIn(a, b, onlyUp), sn = OnlyIn(b, a, onlyNew);
        Check(made && applied && !b.empty() && onlyUp == 0 && onlyNew == 0,
              std::string("3 ") + label + " 업그레이드한 DB = 새로 만든 DB — 열 · 색인 " + S(static_cast<int64_t>(b.size())) + "줄" +
                  (onlyNew ? " · 새로 만든 DB 에만 " + S(onlyNew) + "줄(열 추가 블록이 빠졌나):" + sn : "") +
                  (onlyUp ? " · 업그레이드한 DB 에만 " + S(onlyUp) + "줄(새 스키마가 지운 것을 옛 DB 에서 안 지움):" + su : ""));
    }

    // ── 4 기준 캐릭터 셋 ──
    const std::string valid = ValidSlotSql();
    const std::string base =
        "FROM characters c WHERE c.character_id >= " + S(DEV_FIRST) + " AND c.character_id < " + S(DEV_END) +
        " AND c.money BETWEEN 0 AND " + S(MONEY_LIMIT) +
        " AND NOT EXISTS (SELECT 1 FROM inventory i WHERE i.character_id=c.character_id AND i.item_id<>0 AND (NOT " + valid +
        " OR i.count < 1 OR i.count > " + S(STACK_LIMIT) + "))";
    const std::string rows = "(SELECT COUNT(*) FROM inventory i WHERE i.character_id=c.character_id AND i.item_id<>0 AND ";
    Pick picks[3] = { { "창고 칸이 가장 많음" }, { "돈이 가장 많음" }, { "가방 칸이 가장 많음" } };
    const std::string order[3] = { rows + STORE + ") DESC", "c.money DESC", rows + "NOT (" + STORE + ")) DESC" };
    std::string chosen = "0";
    for (int k = 0; k < 3; ++k)
    {
        picks[k].id = Int(db, "SELECT c.character_id " + base + " AND c.character_id NOT IN (" + chosen + ") ORDER BY " + order[k] + ", c.character_id LIMIT 1;");
        if (picks[k].id <= 0)
            continue;
        chosen += "," + S(picks[k].id);
        picks[k].money = Int(db, "SELECT money FROM characters WHERE character_id=" + S(picks[k].id) + ";");
        picks[k].bag = DbCells(db, picks[k].id, "NOT (" + STORE + ")");
        picks[k].store = DbCells(db, picks[k].id, STORE);
    }
    std::string spots;
    for (int k = 0; k < 3; ++k)
        if (picks[k].id > 0)
            spots += "UPDATE characters SET map_id=0, x=" + S(SPOTS[k][0]) + ", y=" + S(SPOTS[k][1]) + ", hp=-1 WHERE character_id=" + S(picks[k].id) + ";\n";
    const bool picked = picks[0].id > 0 && picks[1].id > 0 && picks[2].id > 0 && !picks[0].store.empty() && picks[1].money > 0 && !picks[2].bag.empty();
    err.clear();
    const bool moved = picked && db.Exec(UP_GAME, spots, &err);
    Check(picked && moved, "4 기준 캐릭터 셋 — " + std::string(picks[0].why) + " " + S(picks[0].id) + "(창고 " + S(static_cast<int64_t>(picks[0].store.size())) + "칸) · " +
                               picks[1].why + " " + S(picks[1].id) + "(" + S(picks[1].money) + ") · " + picks[2].why + " " + S(picks[2].id) +
                               "(가방 " + S(static_cast<int64_t>(picks[2].bag.size())) + "칸) · 주모 곁으로 옮김 " + err);
    if (!picked || !moved || !applied)
        return Finish(sb, nullptr);

    // ── 5 서버 넷 기동 · 입장 ──
    ServerSet set(sb);
    const bool up = set.Start(ACCOUNT, sb.P().accMon) && set.Start(CHARACTER, sb.P().chrMon) &&
                    set.Start(WORLD, sb.P().worldMon) && set.Start(ZONE, sb.P().zoneMon, 30000);
    Check(up, "5 서버 넷 기동 — 업그레이드한 DB 로 (계정 · 캐릭터 · 월드 · 존)");
    if (!up)
        return Finish(sb, &set);
    const int port = sb.P().zone, mon = sb.P().zoneMon;
    const double invSkip0 = set.MetricSum(mon, "mmo_inv_load_skipped_total", 0);
    const double questSkip0 = set.MetricSum(mon, "mmo_quest_load_skipped_total", 0);
    const double dbFail0 = set.Metric(mon, "mmo_db_failed_total", 0);

    for (int k = 0; k < 3; ++k)
    {
        Pick& p = picks[k];
        Bot bot;
        const std::string who = std::string("5 ") + p.why + " " + S(p.id);
        if (!bot.Connect(port) || !bot.EnterDev(p.id) || !bot.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS))
        {
            Check(false, who + " 개발용 입장");
            continue;
        }
        Cells bag;
        bool listOk = false;
        if (const auto inv = bot.WaitRaw(MSG_S2C_INVENTORY::TYPE, WAIT_MS))
            for (const auto& e : InventoryEntries(*inv, listOk))
                bag[e.slot] = { e.itemId, e.count };
        const auto money = bot.WaitFor<MSG_S2C_MONEY>(WAIT_MS);
        Check(listOk && bag == p.bag, who + " 가방(입장 목록) = DB — 받은 " + Show(bag) + " / DB " + Show(p.bag));
        Check(money && money->money == p.money, who + " 돈 = DB — 받은 " + (money ? S(money->money) : std::string("(못 받음)")) + " / DB " + S(p.money));
        if (k != 0)
            continue;
        const int32_t keeper = FindNpc(bot, KEEPER);
        MSG_C2S_STORAGE_OPEN open{};
        open.npcActorId = keeper;
        Cells store;
        bool storeOk = false;
        if (keeper != 0 && bot.Send(open))
            if (const auto l = bot.WaitRaw(MSG_S2C_STORAGE_LIST::TYPE, WAIT_MS))
                for (const auto& e : CountedEntries<MSG_S2C_STORAGE_LIST, InventoryEntry>(*l, storeOk))
                    store[e.slot] = { e.itemId, e.count };
        Check(storeOk && store == p.store, who + " 창고(주모 앞에서 열기) = DB — 주모 " + S(keeper) + " · 받은 " + Show(store) + " / DB " + Show(p.store));
    }

    // ── 6 지표 ──
    const double invSkip = set.MetricSum(mon, "mmo_inv_load_skipped_total", -1) - invSkip0;
    const double questSkip = set.MetricSum(mon, "mmo_quest_load_skipped_total", -1) - questSkip0;
    const double dbFail = set.Metric(mon, "mmo_db_failed_total", -1) - dbFail0;
    Check(invSkip == 0 && questSkip == 0, "6 불러오기 건너뜀 0 — 가방 " + S(static_cast<int64_t>(invSkip)) + " · 퀘스트 " + S(static_cast<int64_t>(questSkip)));
    Check(dbFail == 0, "6 DB 실패 0 — " + S(static_cast<int64_t>(dbFail)));
    return Finish(sb, &set);
}
