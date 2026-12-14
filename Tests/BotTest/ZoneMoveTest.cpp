// 봇 테스트 8-a — 존 넘김 (주변 회귀). 다른 존 서버의 채널로 옮기기 = 저장 확정 → 입장 번호 → 새 존 서버에 다시 접속
//   JS world/w6_move.js 의 정상 판을 옮겼다(W6_FAULT 저장 실패 주입 판 · W6_DUMMY 더미 판 · 목적 채널 고르기 · 목적지 정원은 뺐다).
//   서버 다섯 = 계정 · 캐릭터 · 월드 · 존 1 · 존 2(MMOServerConfig.zone2.ini — ZoneServerId 2). 보이는 채널 번호 101 = 존 2(ChannelBlock 100)
//   1 넘김     : 서 있는 사람 — 존 2 주소 · 존 1 이 세션을 닫음 · 퇴장 저장 안 냄 · 주인 존 2 · 순번 +1 · 돈 · 자리 · 가방 · 잠금 그대로 · 되돌아가기
//   1b 창고    : 맡기자마자 넘겨도 창고 칸이 같은 저장에 실린다 — DB 세 칸 · 존 2 에서 연 목록
//   2 걷는 중  : 걷다가 넘겨도 걸은 자리가 저장되고 그 자리에 나타남
//   3 거절     : 같은 존 서버 · 모르는 번호 · 거래 신청 중 · 쓰러짐 · 개발용 입장 → 사유 · 지표 · 거절 뒤 입력이 풀림
//   4 목적지 없음: 존 2 가 내려감 → ZONE_DOWN · 캐릭터 서버가 내려감 → ZONE_DOWN · 그대로 게임 중
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <optional>
#include <string>

#include "Bot.h"
#include "Db.h"
#include "Login.h"
#include "ServerSet.h"

using namespace BotTest;
using TestHelp::Check;

namespace
{
    constexpr int TEST_NO = 8;                   // 개발용 입장 캐릭터 번호 대역 900,000,008,000 ~ (R7 하나만)
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr const char* ACCOUNT = "AccountServer.exe";
    constexpr const char* CHARACTER = "CharacterServer.exe";
    constexpr const char* WORLD = "WorldServer.exe";
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr const char* ZONE2 = "zone2";       // 둘째 존 서버를 ServerSet 에서 가르는 이름
    constexpr int WAIT_MS = 5000;
    constexpr int MOVE_WAIT_MS = 6000;           // 저장 확정 → 캐릭터 서버 → 목적지 존 서버 → 답
    constexpr int32_t TO_ZONE2 = 101;            // 보이는 채널 번호(ChannelNumber.h) — 1~100 = 존 1, 101~ = 존 2
    constexpr int32_t TO_ZONE1 = 1;
    constexpr int64_t MONEY = 777;
    constexpr int32_t POTION = 1;
    constexpr int USE_FIRST_SLOT = 100;          // Protocol.h INV_TAB_RANGES — 쓰는 탭 첫 칸
    constexpr int POTIONS = 10;
    constexpr int32_t HIDE = 3;                  // 뱀 가죽 — 1b 에서 창고에 미리 넣어 둔 것
    constexpr int HIDES = 3, PUT = 4;
    constexpr int STORE_FIRST_SLOT = 500;        // 창고 첫 칸(Protocol.h STORAGE_SLOT_FIRST)
    constexpr int32_t KEEPER = 2;                // NpcTable.csv 2 주막 주모(창고지기) — 마을 (68,38) · 반경 10
    constexpr int32_t ROOM_MAP = 3;              // 잠금 칸의 맵(MapTable.csv instance) — 넘김이 그대로 나르는지만 본다
    constexpr uint8_t RIGHT = 4;                 // Direction — Actor.h
    // 거절 사유 — Protocol.h MSG_S2C_ZONE_CHANGE_FAIL 주석 · ChannelMoveFlow.cpp ToWire
    constexpr int NOT_FOUND = 0, SAME_ZONE = 2, NOT_ALLOWED = 3, BUSY = 6, DEAD = 7, ZONE_DOWN = 10;

    std::string S(int64_t v) { return std::to_string(v); }
    std::string F(double v)
    {
        char b[32];
        std::snprintf(b, sizeof(b), "%.2f", v);
        return b;
    }
    std::string Moved(const char* result) { return std::string("mmo_channel_move_total{result=\"") + result + "\"}"; }
    const std::string TXN_LEAVE = "mmo_db_save_txn_total{trigger=\"leave\"}";

    int PortOf(const std::string& addr)
    {
        const size_t colon = addr.rfind(':');
        return colon == std::string::npos ? -1 : std::atoi(addr.c_str() + colon + 1);
    }

    std::string Tail(const std::string& s, size_t n = 1500)
    {
        return s.size() > n ? s.substr(s.size() - n) : s;
    }

    void Idle(Bot& bot, int ms)
    {
        bot.WaitAny(ms, [](const Packet&) { return false; });
    }

    bool WaitClosed(Bot& bot, int ms)
    {
        bot.WaitAny(ms, [](const Packet&) { return false; });   // 끊기면 바로 돌아온다
        return bot.Closed();
    }

    bool WaitMetric(const ServerSet& set, int mon, const std::string& key, double want, int ms)
    {
        return TestHelp::WaitUntil([&] {
            if (set.Metric(mon, key) == want)
                return true;
            ::Sleep(100);
            return false;
        }, ms);
    }

    struct Row
    {
        int zone = -1;
        int64_t seq = -1, money = -1;
        double x = -1, y = -1;
    };

    Row RowOf(const Db& db, int64_t id)
    {
        const auto c = db.Row(GAME_DB, "SELECT owner_zone,owner_seq,money,x,y FROM characters WHERE character_id=" + S(id) + ";");
        Row r;
        if (c.size() == 5)
        {
            r.zone = std::atoi(c[0].c_str());
            r.seq = std::atoll(c[1].c_str());
            r.money = std::atoll(c[2].c_str());
            r.x = std::atof(c[3].c_str());
            r.y = std::atof(c[4].c_str());
        }
        return r;
    }

    std::string RowText(const Row& r)
    {
        return "존 " + S(r.zone) + " · 순번 " + S(r.seq) + " · 돈 " + S(r.money) + " · 자리 " + F(r.x) + "," + F(r.y);
    }

    std::string Bag(const Db& db, int64_t id)
    {
        const auto c = db.Row(GAME_DB, "SELECT COALESCE(GROUP_CONCAT(CONCAT(slot,':',item_id,':',count) ORDER BY slot),'') FROM inventory "
                                       "WHERE character_id=" + S(id) + " AND item_id<>0;");
        return c.empty() ? "?" : c[0];
    }

    std::string Lockouts(const Db& db, int64_t id)
    {
        const auto c = db.Row(GAME_DB, "SELECT HEX(room_lockouts) FROM characters WHERE character_id=" + S(id) + ";");
        return c.empty() ? "?" : c[0];
    }

    bool Near(double a, double b) { return std::fabs(a - b) < 0.01; }

    // 계정 로그인 → 캐릭터 서버 로그인 → 만들기 (MailTest.cpp 와 같은 길)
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
            made = p.link.Create(0, p.name, 1, WAIT_MS, p.id);
        }
        if (made != static_cast<int>(CharCreateResult::OK))
        {
            p.note = "만들기 " + S(made);
            return false;
        }
        return true;
    }

    // 마을 (30,30) · 돈 777 · 쓰는 탭 첫 칸 금창약 10 · 주인 존 1 (lockHex = room_lockouts 바이트, 비우면 그대로)
    bool Seed(const Db& db, int64_t id, const std::string& lockHex, std::string& err)
    {
        return db.Exec(GAME_DB,
            "UPDATE characters SET map_id=0,x=30,y=30,money=" + S(MONEY) + ",owner_zone=1" +
            (lockHex.empty() ? std::string{} : ",room_lockouts=UNHEX('" + lockHex + "')") + " WHERE character_id=" + S(id) + ";\n"
            "DELETE FROM inventory WHERE character_id=" + S(id) + ";\n"
            "INSERT INTO inventory (character_id,slot,item_id,count) VALUES (" + S(id) + "," + S(USE_FIRST_SLOT) + "," + S(POTION) + "," + S(POTIONS) + ");\n",
            &err);
    }

    // 고르기 → 입장 번호로 그 존 서버에 입장. addr = 캐릭터 서버가 준 존 서버 주소
    std::optional<MSG_S2C_CREATE_MY_PLAYER> Enter(Bot& bot, Person& p, std::string& addr, std::string& why)
    {
        char code[ENTER_TICKET_MAX_LEN]{};
        const int sel = p.link.Select(p.id, 10000, code, addr);
        if (sel != static_cast<int>(CharSelectResult::OK))
        {
            why = "고르기 " + S(sel);
            return std::nullopt;
        }
        if (!bot.Connect(PortOf(addr)) || !bot.EnterTicket(code))
        {
            why = "접속 " + addr;
            return std::nullopt;
        }
        return bot.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS);
    }

    // 넘김에서 받은 입장 번호로 다시 접속
    std::optional<MSG_S2C_CREATE_MY_PLAYER> Reconnect(Bot& bot, const MSG_S2C_CHANNEL_MOVE& mv)
    {
        if (!bot.Connect(PortOf(mv.wsAddr)) || !bot.EnterTicket(mv.enterCode))
            return std::nullopt;
        return bot.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS);
    }

    std::optional<MSG_S2C_CHANNEL_MOVE> Move(Bot& bot, int32_t visibleNo)
    {
        MSG_C2S_CHANNEL_MOVE_REQ req{};
        req.visibleNo = visibleNo;
        bot.Send(req);
        return bot.WaitFor<MSG_S2C_CHANNEL_MOVE>(MOVE_WAIT_MS);
    }

    int MoveFail(Bot& bot, int32_t visibleNo)
    {
        MSG_C2S_CHANNEL_MOVE_REQ req{};
        req.visibleNo = visibleNo;
        bot.Send(req);
        const auto f = bot.WaitFor<MSG_S2C_ZONE_CHANGE_FAIL>(MOVE_WAIT_MS);
        return f ? f->reason : -1;
    }

    // 입력이 풀려 있나 — 채널 목록을 달라고 해서 답이 오나
    bool Responds(Bot& bot)
    {
        MSG_C2S_CHANNEL_LIST_REQ req{};
        bot.Send(req);
        return bot.WaitRaw(MSG_S2C_CHANNEL_LIST::TYPE, WAIT_MS).has_value();
    }

    // 등장 엔트리에서 그 NPC 표 번호의 액터 번호(StorageTest.cpp 와 같은 찾기). 없으면 0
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

    // 창고를 열어 받은 목록 — 「칸:아이템:개수,…」(Bag() 과 같은 꼴). 못 받으면 까닭
    std::string OpenStore(Bot& bot)
    {
        const int32_t keeper = FindNpc(bot, KEEPER);
        if (keeper == 0)
            return "주모가 안 보임";
        MSG_C2S_STORAGE_OPEN m{};
        m.npcActorId = keeper;
        bot.Send(m);
        const auto p = bot.WaitRaw(MSG_S2C_STORAGE_LIST::TYPE, WAIT_MS);
        if (!p)
            return "목록이 안 옴";
        bool ok = false;
        const auto entries = CountedEntries<MSG_S2C_STORAGE_LIST, InventoryEntry>(*p, ok);
        if (!ok)
            return "목록 크기가 칸 수와 다름";
        std::string s;
        for (const auto& e : entries)
            s += (s.empty() ? "" : ",") + S(e.slot) + ":" + S(e.itemId) + ":" + S(e.count);
        return s;
    }

    // 잠금 한 칸(판 1 · 칸 1 · 맵 3 · 30분 뒤 끝남) — RoomLockoutBlob.h 형식. 지난 칸은 불러올 때 빠지므로 앞날로
    std::string LockHex()
    {
        const int64_t until = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count() + 30LL * 60 * 1000;
        uint8_t b[14] = { 1, 1 };
        for (int i = 0; i < 4; ++i)
            b[2 + i] = static_cast<uint8_t>((ROOM_MAP >> (8 * i)) & 0xFF);
        for (int i = 0; i < 8; ++i)
            b[6 + i] = static_cast<uint8_t>((static_cast<uint64_t>(until) >> (8 * i)) & 0xFF);
        static const char hex[] = "0123456789ABCDEF";
        std::string out;
        for (uint8_t v : b)
        {
            out += hex[v >> 4];
            out += hex[v & 15];
        }
        return out;
    }

    int Finish(Sandbox& sb, ServerSet& set)
    {
        const int rc = TestHelp::Finish("bot_zone_move");
        if (rc != 0)
        {
            std::printf("--- 존 1 로그 끝\n%s\n", Tail(set.Log(ZONE)).c_str());
            std::printf("--- 존 2 로그 끝\n%s\n", Tail(set.Log(ZONE2)).c_str());
            sb.Keep();
        }
        return rc;
    }
}

int main()
{
    Sandbox sb("zone_move");
    const std::string addr1 = "ws://127.0.0.1:" + S(sb.P().zone);    // 캐릭터 서버 · 넘김이 주는 주소 — 봇은 끝의 포트로 붙는다
    const std::string addr2 = "ws://127.0.0.1:" + S(sb.P().zone2);
    sb.Ini("MMOServerConfig.ini", "Zone", "PublicWsAddr", addr1);
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);          // R7 개발용 입장
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevAdmin", 1);          // R6 /die
    sb.Ini("MMOServerConfig.zone2.ini", "Zone", "PublicWsAddr", addr2);
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty(), "격리 폴더 준비 (존 1 · 존 2 주소 · 개발용 입장 · 운영자 명령)");

    ServerSet set(sb);
    const int mon1 = sb.P().zoneMon, mon2 = sb.P().zone2Mon;
    const bool up = set.Start(ACCOUNT, sb.P().accMon) && set.Start(CHARACTER, sb.P().chrMon) && set.Start(WORLD, sb.P().worldMon) &&
                    set.Start(ZONE, mon1, 30000) &&
                    set.Start(ZONE, mon2, 30000, "--config MMOServerConfig.zone2.ini --log-dir logs/zone2", ZONE2);
    Check(up, "서버 다섯 기동 (계정 · 캐릭터 · 월드 · 존 1 · 존 2)");
    if (!up)
        return Finish(sb, set);
    Check(WaitMetric(set, sb.P().chrMon, "mmo_zone_registered", 2, 15000), "전제 — 캐릭터 서버에 존 두 대 등록");
    Check(WaitMetric(set, sb.P().worldMon, "mmo_world_zones", 2, 15000), "전제 — 월드 서버에 존 두 대");

    Db db;
    std::string err, why;

    // ── 1 넘김 — 서 있는 사람 ──
    {
        Person a;
        const std::string lock = LockHex();
        const bool made = Make(a, sb) && Seed(db, a.id, lock, err);
        Check(made, "1 캐릭터 만들기 · 심기 (마을 30,30 · 돈 777 · 금창약 10 · 잠금 맵 3) " + a.note + err);
        if (!made)
            return Finish(sb, set);
        Bot m;
        std::string addr;
        const auto me = Enter(m, a, addr, why);
        Check(me && addr == addr1, "1 전제 — 존 1 에 입장 (주소 " + addr + ") " + why);
        if (!me)
            return Finish(sb, set);
        const Row before = RowOf(db, a.id);
        const double ok0 = set.Metric(mon1, Moved("ok"), 0);
        const double leave0 = set.Metric(mon1, TXN_LEAVE);

        const auto mv = Move(m, TO_ZONE2);
        Check(mv && PortOf(mv->wsAddr) == sb.P().zone2, "M2 입장 번호와 존 2 주소를 받음 (" + std::string(mv ? mv->wsAddr : "답 없음") + ")");
        Check(set.Metric(mon1, Moved("ok"), 0) == ok0 + 1, "M3 존 1 지표 ok +1");
        Check(WaitClosed(m, 4000), "M4 존 1 이 세션을 닫음");
        if (!mv)
            return Finish(sb, set);

        Bot n;
        const auto there = Reconnect(n, *mv);
        Check(there.has_value(), "M5 존 2 에 입장");
        const Row after = RowOf(db, a.id);
        Check(after.zone == 2 && after.seq == before.seq + 1, "M6 주인이 존 2 로 · 순번 +1 (" + RowText(before) + " → " + RowText(after) + ")");
        Check(after.money == MONEY && Near(after.x, 30) && Near(after.y, 30) && there && Near(there->x, 30) && Near(there->y, 30),
              "M7 돈 · 자리 그대로 (DB " + RowText(after) + " · 화면 " + (there ? F(there->x) + "," + F(there->y) : "-") + ")");
        const std::string bag = Bag(db, a.id);
        Check(bag == "100:1:10", "M8 가방 그대로 (" + bag + " · 기대 100:1:10)");
        Check(WaitMetric(set, sb.P().chrMon, "mmo_char_online", 1, 4000), "M9 캐릭터 서버 접속자 1");
        Check(WaitMetric(set, sb.P().worldMon, "mmo_world_online", 1, 4000), "M10 월드 서버 장부 1");
        // 끊긴 세션의 나가기 처리는 소켓이 닫힌 뒤에 돈다 — 바로 읽으면 늘 0 이라(일부러 틀리기 8a-M2 에서 확인) 1초 더 두고 읽는다
        Idle(n, 1000);
        const double leave1 = set.Metric(mon1, TXN_LEAVE);
        Check(leave0 >= 0 && leave1 == leave0, "M4b 넘길 때는 퇴장 저장을 안 냄 (퇴장 묶음 " + S(static_cast<int64_t>(leave0)) + " → " + S(static_cast<int64_t>(leave1)) + ")");

        // 되돌아가기
        const auto back = Move(n, TO_ZONE1);
        Check(back && PortOf(back->wsAddr) == sb.P().zone, "M11 존 2 → 존 1 도 됨 (" + std::string(back ? back->wsAddr : "답 없음") + ")");
        if (back)
        {
            Bot n2;
            const auto home = Reconnect(n2, *back);
            const Row r = RowOf(db, a.id);
            Check(home && r.zone == 1, "M12 존 1 에 입장 · 주인 1 (" + RowText(r) + ")");
            n2.Close();
            // 대조 — 같은 지표가 보통 나가기에는 오른다(M4b 의 0 → 0 이 안 세는 지표라서가 아님)
            const bool counted = WaitMetric(set, mon1, TXN_LEAVE, leave1 + 1, 4000);
            Check(counted, "M12a 대조 — 보통 나가기는 퇴장 저장 +1 (" + S(static_cast<int64_t>(leave1)) + " → " + S(static_cast<int64_t>(set.Metric(mon1, TXN_LEAVE))) + ")");
        }
        n.Close();
        Check(WaitMetric(set, mon1, "mmo_db_save_pending_leave", 0, 4000), "M12c 나간 뒤 남은 저장 0");
        ::Sleep(500);
        const double fenced1 = set.Metric(mon1, "mmo_db_save_fenced_total"), fenced2 = set.Metric(mon2, "mmo_db_save_fenced_total");
        Check(fenced1 == 0 && fenced2 == 0, "M12b 옛 존 서버가 나중에 저장하지 않음 (펜스 존 1 " + S(static_cast<int64_t>(fenced1)) + " · 존 2 " + S(static_cast<int64_t>(fenced2)) + " · -1 = 못 읽음)");
        WaitMetric(set, sb.P().chrMon, "mmo_char_online", 0, 4000);
        const std::string lockAfter = Lockouts(db, a.id);
        Check(lockAfter == lock, "M13 잠금이 왕복해도 그대로 (" + lockAfter + ")");
    }

    // ── 1b 맡기자마자 넘김 — 넘김 저장이 창고 칸을 빠뜨리면 존 2 에서 그만큼 사라진다(가방에서는 이미 빠졌다) ──
    {
        Person s;
        const bool made = Make(s, sb) && Seed(db, s.id, "", err) &&
                          db.Exec(GAME_DB,
                              "UPDATE characters SET x=67,y=40 WHERE character_id=" + S(s.id) + ";\n"
                              "INSERT INTO inventory (character_id,slot,item_id,count) VALUES (" + S(s.id) + "," + S(STORE_FIRST_SLOT) + "," + S(HIDE) + "," + S(HIDES) + ");\n",
                              &err);
        Check(made, "1b 캐릭터 만들기 · 심기 (주모 앞 67,40 · 금창약 10 · 창고 뱀 가죽 3) " + s.note + err);
        Bot m;
        std::string addr;
        const auto me = made ? Enter(m, s, addr, why) : std::nullopt;
        const int32_t keeper = me ? FindNpc(m, KEEPER) : 0;
        Check(me && addr == addr1 && keeper != 0, "1b 존 1 에 입장 · 주모가 보임 (액터 " + S(keeper) + ") " + why);
        MSG_C2S_STORAGE_PUT put{};
        put.npcActorId = keeper;
        put.slot = USE_FIRST_SLOT;
        put.count = PUT;
        put.itemId = POTION;
        m.Send(put);
        const auto mv = Move(m, TO_ZONE2);   // 맡기기 답을 안 기다린다 — 저장 안 된 창고 칸이 있는 채로 넘어가게
        Check(mv && PortOf(mv->wsAddr) == sb.P().zone2 && m.Count(MsgType::S2C_STORAGE_FAIL) == 0,
              "1b 4개 맡기고 바로 넘김 → 존 2 주소 (" + std::string(mv ? mv->wsAddr : "답 없음") + " · 맡기기 거절 " + S(m.Count(MsgType::S2C_STORAGE_FAIL)) + ")");
        WaitClosed(m, 4000);
        const std::string rows = Bag(db, s.id);
        Check(rows == "100:1:6,500:3:3,501:1:4", "1b DB 가방 · 창고 (" + rows + " · 기대 100:1:6,500:3:3,501:1:4)");
        Bot n;
        const auto there = mv ? Reconnect(n, *mv) : std::nullopt;
        const std::string opened = there ? OpenStore(n) : std::string("존 2 입장 못 함");
        Check(opened == "500:3:3,501:1:4", "1b 존 2 에서 연 창고 목록 (" + opened + " · 기대 500:3:3,501:1:4)");
        Check(m.SizeMismatch() == 0 && n.SizeMismatch() == 0, "1b 크기가 어긋난 패킷 0 " + m.MismatchNote() + n.MismatchNote());
        n.Close();
        WaitMetric(set, sb.P().chrMon, "mmo_char_online", 0, 4000);
    }

    // ── 2 걷는 중 ──
    {
        Person w;
        const bool made = Make(w, sb) && Seed(db, w.id, "", err);
        Check(made, "2 캐릭터 만들기 · 심기 " + w.note + err);
        Bot m;
        std::string addr;
        const auto me = made ? Enter(m, w, addr, why) : std::nullopt;
        Check(me.has_value(), "2 존 1 에 입장 " + why);
        if (!me)
            return Finish(sb, set);
        Idle(m, 200);
        MSG_C2S_MOVE_START walk{};
        walk.direction = RIGHT;
        walk.x = me->x;
        walk.y = me->y;
        m.Send(walk, MsgType::C2S_MOVE_START);
        Idle(m, 500);
        const auto mv = Move(m, TO_ZONE2);
        Check(mv.has_value(), "W1 걷는 중에도 넘어감");
        const Row r1 = RowOf(db, w.id);
        Check(!Near(r1.x, 30) || !Near(r1.y, 30), "W2 걸은 자리가 저장됨 (" + RowText(r1) + ")");
        if (mv)
        {
            Bot n;
            const auto there = Reconnect(n, *mv);
            Check(there && Near(there->x, r1.x) && Near(there->y, r1.y),
                  "W3 저장된 자리에 나타남 (화면 " + (there ? F(there->x) + "," + F(there->y) : "-") + ")");
            n.Close();
        }
        WaitMetric(set, sb.P().chrMon, "mmo_char_online", 0, 4000);
    }

    // ── 3 거절 ──
    {
        Person a, b;
        const bool made = Make(a, sb) && Make(b, sb) && Seed(db, a.id, "", err) && Seed(db, b.id, "", err);
        const int64_t devId = TestCharacterId(TEST_NO, 1);
        const bool devSeeded = db.Exec(GAME_DB,
            "DELETE FROM inventory WHERE character_id=" + S(devId) + ";\n"
            "DELETE FROM characters WHERE character_id=" + S(devId) + ";\n"
            "INSERT INTO characters (character_id,x,y,map_id,level,exp,money) VALUES (" + S(devId) + ",31,31,0,1,0,0);\n", &err);
        Check(made && devSeeded, "3 A · B 만들기 · 개발용 입장 캐릭터 심기 " + a.note + b.note + err);
        Bot ma, mb;
        std::string addr;
        const auto meA = made ? Enter(ma, a, addr, why) : std::nullopt;
        const auto meB = made ? Enter(mb, b, addr, why) : std::nullopt;
        Check(meA && meB, "3 A · B 존 1 에 입장 " + why);
        if (!meA || !meB)
            return Finish(sb, set);
        Idle(ma, 200);
        int r = MoveFail(ma, TO_ZONE1);
        Check(r == SAME_ZONE, "R1 같은 채널 → SAME_ZONE (사유 " + S(r) + ")");
        r = MoveFail(ma, 2);
        Check(r == SAME_ZONE, "R2 같은 존 서버의 다른 채널 → SAME_ZONE (사유 " + S(r) + ")");
        r = MoveFail(ma, 0);
        Check(r == NOT_FOUND, "R3 모르는 번호 → NOT_FOUND (사유 " + S(r) + ")");

        const double busy0 = set.Metric(mon1, Moved("busy"), 0);
        MSG_C2S_TRADE_REQUEST trade{};
        trade.targetId = meB->playerId;
        ma.Send(trade);
        Idle(ma, 300);
        r = MoveFail(ma, TO_ZONE2);
        Check(r == BUSY, "R4 거래 신청 중 → BUSY (사유 " + S(r) + ")");
        Check(set.Metric(mon1, Moved("busy"), 0) == busy0 + 1, "R5 지표 busy +1");
        ma.Send(MSG_C2S_TRADE_CANCEL{});
        Idle(ma, 200);

        const bool admin = mb.BecomeAdmin(WAIT_MS);
        mb.Chat(u"/die");
        Idle(mb, 300);
        r = MoveFail(mb, TO_ZONE2);
        Check(admin && r == DEAD, "R6 쓰러짐 → DEAD (사유 " + S(r) + ")");

        Bot dev;
        const bool devIn = dev.Connect(sb.P().zone) && dev.EnterDev(devId) && dev.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS).has_value();
        r = devIn ? MoveFail(dev, TO_ZONE2) : -1;
        Check(devIn && r == NOT_ALLOWED, "R7 개발용 입장 길 → NOT_ALLOWED (사유 " + S(r) + ")");
        Check(Responds(ma) && !ma.Closed(), "R8 거절 뒤 입력이 풀려 있음 (채널 목록 답)");
        Check(ma.SizeMismatch() == 0 && mb.SizeMismatch() == 0 && dev.SizeMismatch() == 0,
              "3 크기가 어긋난 패킷 0 " + ma.MismatchNote() + mb.MismatchNote() + dev.MismatchNote());
        ma.Close();
        mb.Close();
        dev.Close();
        WaitMetric(set, sb.P().chrMon, "mmo_char_online", 0, 4000);
    }

    // ── 4 목적지 없음 ──
    {
        Person a;
        const bool made = Make(a, sb) && Seed(db, a.id, "", err);
        Bot m;
        std::string addr;
        const auto me = made ? Enter(m, a, addr, why) : std::nullopt;
        Check(me.has_value(), "4 존 1 에 입장 " + a.note + err + why);
        if (!me)
            return Finish(sb, set);
        const double down0 = set.Metric(mon1, Moved("zone_down"), 0);
        set.Kill(ZONE2);
        Check(WaitMetric(set, sb.P().chrMon, "mmo_zone_registered", 1, 8000), "4 전제 — 존 2 를 내리면 등록 1");
        int r = MoveFail(m, TO_ZONE2);
        Check(r == ZONE_DOWN, "F5 목적지가 내려감 → ZONE_DOWN (사유 " + S(r) + ")");
        Check(set.Metric(mon1, Moved("zone_down"), 0) == down0 + 1, "F6 지표 zone_down +1");

        set.Kill(CHARACTER);
        Check(WaitMetric(set, mon1, "mmo_link_up{peer=\"character\"}", 0, 8000), "4 전제 — 캐릭터 서버를 내리면 존 1 의 연결 표시 0");
        r = MoveFail(m, TO_ZONE2);
        Check(r == ZONE_DOWN, "F7 캐릭터 서버 없음 → ZONE_DOWN (사유 " + S(r) + ")");
        Check(Responds(m) && !m.Closed(), "F8 그대로 게임 중 (채널 목록 답)");
        Check(m.SizeMismatch() == 0, "4 크기가 어긋난 패킷 0 " + m.MismatchNote());
    }

    const double dbFailed = set.MetricSum(mon1, "mmo_db_failed_total");
    Check(dbFailed == 0, "존 1 DB 저장 실패 0 (" + S(static_cast<int64_t>(dbFailed)) + " · -1 = 못 읽음)");
    Check(set.Alive(ACCOUNT) && set.Alive(WORLD) && set.Alive(ZONE), "계정 · 월드 · 존 1 이 끝까지 살아 있음");
    return Finish(sb, set);
}
