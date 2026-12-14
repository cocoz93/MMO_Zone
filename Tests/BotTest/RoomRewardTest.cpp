// 봇 테스트 8-c — 파티 방 보스 보상 · 다시 들어가기 잠금 (주변 회귀)
//   JS room/r2_reward.js 를 옮겼다. 맵 표의 맵 3 lockoutSec 1800 → 25 는 격리 폴더 사본에서만 바꾼다(풀림을 시험 안에서 보려고)
//   서버 둘 = 월드(파티) · 존. 개발용 입장. A(도적 · 운영자 강한 몸 공격 3000) · B · C(기타 탭 20칸이 구렁이의 허물 99 로 가득)
//   기대값은 지금 표를 따른다 — 뱀왕(MonsterTable 3 · 경험치 1500) 드랍 = 뱀왕의 송곳니(기타) 100% · 뱀왕의 지팡이(장비) 100% · 독니검 5% · 돈 200
//     (JS 는 큰 물약 2~3 을 기대한다 — 11-29 사냥터 드랍 개편 3d2cdb1 전 표. 그래서 넘치는 탭이 쓰는 탭이 아니라 기타 탭이다)
//   W 보상    : 셋 다 경험치 +1500 · 돈 +200 · A·B 가방 · C 는 송곳니가 발밑 땅에 C 것으로 · [System] 줄 · 지표 · 잠금이 DB 에 · B 가 C 의 것을 못 주움 · 다시 안 깔림
//   L 잠금    : 나왔다 다시 누르면 ROOM_LOCKED(막는 사람 = 가입 순서 첫째 A) · 25초 뒤 풀려 다시 들어감
//   D 끊김    : 방에서 끊긴 B 가 다시 들어오면 마을 시작 구역
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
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
    constexpr int TEST_NO = 9;                     // 캐릭터 번호 대역 900,000,009,000 ~
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr const char* WORLD = "WorldServer.exe";
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr int WAIT_MS = 5000;
    constexpr int LOCK_SEC = 25;
    constexpr int32_t ROOM_MAP = 3, FIELD_MAP = 4, TOWN_MAP = 0;   // MapTable.csv — 방 · 포털 5 가 있는 뱀굴 3층 · 마을
    constexpr int32_t PORTAL_IN = 5, PORTAL_OUT = 6;              // PortalTable.csv — 맵 4 (60,111) → 맵 3 · 맵 3 (15,28) → 맵 4 (60,107)
    constexpr uint16_t KING = 3;                                  // MonsterTable.csv 뱀왕(방 보스)
    constexpr int32_t FANG = 25, STAFF = 6, SWORD = 31, MONEY_ITEM = 7, HIDE = 20;   // ItemTable.csv
    constexpr int64_t REWARD_MONEY = 200;
    constexpr int64_t EXP_BEFORE = 4500, EXP_AFTER = 6000;        // LevelTable — 레벨 10 = 4500 · 11 = 5500 · 12 = 6600
    constexpr int ARCHER_JOB = 2, MELEE_JOB = 1;
    constexpr int ETC_FIRST = 200, ETC_SLOTS = 20;                // Protocol.h INV_TAB_RANGES
    constexpr int ATTACK_SEC = 20;                                // 뱀왕이 사거리에 들어오기까지 기다리는 상한
    constexpr uint8_t UP = 1, DOWN = 2, LEFT = 3, RIGHT = 4;

    std::string S(int64_t v) { return std::to_string(v); }
    std::string F(float v)
    {
        char b[32];
        std::snprintf(b, sizeof(b), "%.2f", v);
        return b;
    }
    int64_t NowMs()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    }

    struct Pos
    {
        float x = 0, y = 0;
    };

    void Idle(Bot& bot, int ms)
    {
        bot.WaitAny(ms, [](const Packet&) { return false; });
    }

    // ms 동안 받은 것을 전부 한 번씩 꺼낸다(WaitAny 에 「늘 false」 를 주면 같은 것을 여러 번 센다 — Bot.h Collect 주석)
    std::vector<Packet> Drain(Bot& bot, int ms)
    {
        std::vector<Packet> out;
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
        for (;;)
        {
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(until - std::chrono::steady_clock::now()).count();
            if (left <= 0)
                break;
            auto p = bot.WaitAny(static_cast<int>(left), [](const Packet&) { return true; });
            if (!p)
                break;
            out.push_back(std::move(*p));
        }
        return out;
    }

    // 모은 것 중 그 종류(고정 길이)만 — 크기가 다르면 bad 를 센다
    template <typename T>
    std::vector<T> Of(const std::vector<Packet>& rec, int& bad)
    {
        std::vector<T> out;
        for (const auto& p : rec)
        {
            if (p.type != static_cast<MsgType>(T::TYPE))
                continue;
            if (p.bytes.size() != sizeof(T))
            {
                ++bad;
                continue;
            }
            T v{};
            std::memcpy(&v, p.bytes.data(), sizeof(T));
            out.push_back(v);
        }
        return out;
    }

    std::vector<std::string> Lines(const std::vector<Packet>& rec, int& bad)
    {
        std::vector<std::string> out;
        for (const auto& e : Of<MSG_S2C_ERROR>(rec, bad))
            out.emplace_back(e.message, strnlen(e.message, sizeof(e.message)));
        return out;
    }

    bool Has(const std::vector<std::string>& v, const std::string& s)
    {
        return std::find(v.begin(), v.end(), s) != v.end();
    }

    std::string JoinLines(const std::vector<std::string>& v)
    {
        std::string s;
        for (const auto& l : v)
            s += (s.empty() ? "" : " / ") + l;
        return s;
    }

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

    // 세로 먼저 · 가로 다음(방 아래쪽 출구 · 위쪽 보스 모두 같은 열에 있다)
    void WalkTo(Bot& bot, Pos& me, const Pos& to, int32_t speed)
    {
        const float dy = to.y - me.y, dx = to.x - me.x;
        WalkAxis(bot, dy > 0 ? DOWN : UP, std::fabs(dy), speed, me);
        WalkAxis(bot, dx > 0 ? RIGHT : LEFT, std::fabs(dx), speed, me);
    }

    struct Person
    {
        const char* name = "";
        int64_t id = 0;
        Bot bot;
        int32_t actor = 0;
        int32_t speed = 0;
        Pos at;
        int64_t money0 = -1;
        std::map<int, std::pair<int32_t, int32_t>> bag;   // 칸 → (아이템, 개수)
        int bad = 0;                                       // 크기 어긋남
        int32_t channel = -1;                              // 마지막 ZONE_CHANGE_OK 의 채널
    };

    // /gm 강한 몸 켜고 끄기 — 서버 답 「GM 켬 — 속도 N · …」의 속도를 걷기 시간 계산에 쓴다.
    //   켜면 속도가 21 이 된다 — 입장 때 속도(7)로 시간을 재 걸으면 서버에서는 3배 멀리 가 벽에 붙는다(실측 A 자리 0.00,9.37)
    bool StrongBody(Person& p, bool on)
    {
        if (!p.bot.Chat(u"/gm"))
            return false;
        const char* want = on ? "GM 켬" : "GM 끔";
        const auto m = p.bot.WaitFor<MSG_S2C_ERROR>(WAIT_MS, [want](const MSG_S2C_ERROR& e) { return std::strncmp(e.message, want, std::strlen(want)) == 0; });
        if (!m)
            return false;
        const char* sp = std::strstr(m->message, "속도 ");
        if (sp == nullptr)
            return false;
        p.speed = std::atoi(sp + std::strlen("속도 "));
        return p.speed > 0;
    }

    bool UsePortal(Person& p, int32_t portalId, int32_t wantMap, int ms = 3000)
    {
        MSG_C2S_PORTAL_USE use{};
        use.portalId = portalId;
        p.bot.Send(use);
        const auto ok = p.bot.WaitFor<MSG_S2C_ZONE_CHANGE_OK>(ms);
        if (!ok)
            return false;
        p.channel = ok->channelIndex;
        p.actor = ok->playerId;
        p.at = { ok->x, ok->y };
        return ok->mapId == wantMap;
    }

    // 파티장 leader 가 m 을 부르고 m 이 수락 → m 이 받은 파티 인원이 n. 안 되면 note 에 파티장이 받은 알림 번호(PartyNotice)
    bool Join(Person& leader, Person& m, int n, std::string& note)
    {
        MSG_C2S_PARTY_REQUEST req{};
        req.targetId = m.actor;
        leader.bot.Send(req);
        const auto ask = m.bot.WaitFor<MSG_S2C_PARTY_ASK>(2500);
        if (!ask)
        {
            int bad = 0;
            for (const auto& x : Of<MSG_S2C_PARTY_NOTICE>(Drain(leader.bot, 300), bad))
                note += std::string(m.name) + " 부름 알림 " + S(x.code) + " ";
            return false;
        }
        MSG_C2S_PARTY_ANSWER ans{};
        ans.requestId = ask->requestId;
        ans.accept = 1;
        m.bot.Send(ans);
        // 파티 정보는 가변 길이 — 와이어에는 인원 수만큼의 줄만 실린다(구조체는 8줄 칸).
        //   인원 칸이 uint8 이라 Bot.h CountedEntries(uint16 count)는 못 쓴다
        const auto info = m.bot.WaitRaw(MSG_S2C_PARTY_INFO::TYPE, 2500, [&](const Packet& p) {
            const size_t head = offsetof(MSG_S2C_PARTY_INFO, entries);
            if (p.bytes.size() < head)
                return false;
            const uint8_t count = static_cast<uint8_t>(p.bytes[offsetof(MSG_S2C_PARTY_INFO, count)]);
            return count == n && p.bytes.size() == head + count * sizeof(PartyMemberEntry);
        });
        if (info)
            return true;
        int bad = 0;
        const auto rec = Drain(m.bot, 300);
        for (const auto& x : Of<MSG_S2C_PARTY_NOTICE>(rec, bad))
            note += std::string(m.name) + " 알림 " + S(x.code) + " ";
        note += std::string(m.name) + " 요청 종류 " + S(ask->kind) + " · 크기 어긋남 " + S(bad + m.bot.SizeMismatch()) + " " + m.bot.MismatchNote();
        return false;
    }

    // 파티장이 방 포털을 누름 → 셋 다 방으로(ZONE_CHANGE_OK). 돌려주는 값 = 방으로 간 사람 수
    int EnterRoom(Person& leader, std::vector<Person*> all, std::string& note)
    {
        Drain(leader.bot, 50);
        MSG_C2S_PORTAL_USE use{};
        use.portalId = PORTAL_IN;
        leader.bot.Send(use);
        const auto refused = leader.bot.WaitFor<MSG_S2C_PARTY_NOTICE>(300);   // 거절이면 파티 알림이 먼저 온다
        if (refused)
            note += "파티장 알림 " + S(refused->code) + " (막은 사람 액터 " + S(refused->who.actorId) + " · 캐릭터 " + S(refused->who.characterId) + ") ";
        int in = 0;
        for (Person* p : all)
        {
            const auto ok = p->bot.WaitFor<MSG_S2C_ZONE_CHANGE_OK>(3000);
            if (ok && ok->mapId == ROOM_MAP)
            {
                ++in;
                p->actor = ok->playerId;
                p->at = { ok->x, ok->y };
            }
        }
        return in;
    }

    // 잠금 칸 HEX(판 1 · 칸 1 · 맵 3 · 끝나는 시각 int64 LE) → 끝나는 시각. 꼴이 아니면 -1
    int64_t LockEnd(const std::string& hex)
    {
        if (hex.size() != 28 || hex.compare(0, 12, "010103000000") != 0)
            return -1;
        uint64_t v = 0;
        for (int i = 7; i >= 0; --i)
            v = (v << 8) | static_cast<uint64_t>(std::strtoul(hex.substr(12 + i * 2, 2).c_str(), nullptr, 16));
        return static_cast<int64_t>(v);
    }

    int Finish(Sandbox& sb, ServerSet& set)
    {
        const int rc = TestHelp::Finish("bot_room_reward");
        if (rc != 0)
        {
            const std::string log = set.Log(ZONE);
            std::printf("--- 존 로그 끝\n%s\n", (log.size() > 1500 ? log.substr(log.size() - 1500) : log).c_str());
            sb.Keep();
        }
        return rc;
    }
}

int main()
{
    Sandbox sb("room_reward");
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevAdmin", 1);
    const std::string mapRow = "3,30,30,instance,13,21,17,23,1800";
    std::string maps = sb.ReadTable("MapTable.csv");
    const size_t at = maps.find(mapRow);
    const bool swapped = at != std::string::npos && maps.find(mapRow, at + 1) == std::string::npos &&
                         sb.ReplaceTable("MapTable.csv", maps.replace(at, mapRow.size(), "3,30,30,instance,13,21,17,23," + S(LOCK_SEC)));
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty() && swapped, "격리 폴더 준비 · 맵 3 잠금 1800 → 25초 (사본만)");

    Db db;
    Person A, B, C;
    A.name = "A"; B.name = "B"; C.name = "C";
    A.id = TestCharacterId(TEST_NO, 1);
    B.id = TestCharacterId(TEST_NO, 2);
    C.id = TestCharacterId(TEST_NO, 3);
    const std::string ids = S(A.id) + "," + S(B.id) + "," + S(C.id);
    std::string fill;
    for (int s = ETC_FIRST; s < ETC_FIRST + ETC_SLOTS; ++s)
    {
        fill += std::string(fill.empty() ? "" : ",") + "(" + S(C.id) + "," + S(s) + "," + S(HIDE) + ",99)";
        C.bag[s] = { HIDE, 99 };
    }
    std::string err;
    const bool seeded = db.Exec(GAME_DB,
        "DELETE FROM inventory WHERE character_id IN (" + ids + ");\n"
        "DELETE FROM characters WHERE character_id IN (" + ids + ");\n"
        "INSERT INTO characters (character_id,x,y,map_id,level,exp,job,money) VALUES "
        "(" + S(A.id) + ",60,110," + S(FIELD_MAP) + ",10," + S(EXP_BEFORE) + "," + S(ARCHER_JOB) + ",0),"
        "(" + S(B.id) + ",61,110," + S(FIELD_MAP) + ",10," + S(EXP_BEFORE) + "," + S(MELEE_JOB) + ",0),"
        "(" + S(C.id) + ",59,110," + S(FIELD_MAP) + ",10," + S(EXP_BEFORE) + "," + S(MELEE_JOB) + ",0);\n"
        "INSERT INTO inventory (character_id,slot,item_id,count) VALUES " + fill + ";\n",
        &err);
    Check(seeded, "셋 심기 — 맵 4 포털 5 옆 · 레벨 10 경험치 4500 · A 도적 · C 기타 탭 20칸 = 허물 99 " + err);

    ServerSet set(sb);
    const int port = sb.P().zone, mon = sb.P().zoneMon;
    const bool up = seeded && set.Start(WORLD, sb.P().worldMon) && set.Start(ZONE, mon, 30000) &&
                    TestHelp::WaitUntil([&] { ::Sleep(100); return set.Metric(mon, "mmo_link_up{peer=\"world\"}") == 1; }, 10000);
    Check(up, "서버 기동 (월드 · 존) · 존 → 월드 연결");
    if (!up)
        return Finish(sb, set);

    std::vector<Person*> all = { &A, &B, &C };
    bool entered = true;
    for (Person* p : all)
    {
        const auto me = (p->bot.Connect(port) && p->bot.EnterDev(p->id)) ? p->bot.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS) : std::nullopt;
        const auto zi = me ? p->bot.WaitFor<MSG_S2C_ZONE_INFO>(1000) : std::nullopt;
        const auto mo = me ? p->bot.WaitFor<MSG_S2C_MONEY>(1000) : std::nullopt;
        if (!me || !zi || zi->mapId != FIELD_MAP || !mo)
        {
            entered = false;
            continue;
        }
        p->actor = me->playerId;
        p->speed = me->speed;
        p->at = { me->x, me->y };
        p->money0 = mo->money;
    }
    Check(entered, "전제 — 셋 다 맵 4 에 입장");
    if (!entered)
        return Finish(sb, set);
    std::string joinNote;
    const bool party = Join(A, B, 2, joinNote) && Join(A, C, 3, joinNote);
    Check(party, "전제 — 파티 A · B · C (파티장 A) " + joinNote);
    Check(A.bot.BecomeAdmin(WAIT_MS), "전제 — A 운영자");
    std::string roomNote;
    const int in = EnterRoom(A, all, roomNote);
    Check(in == 3, "전제 — 셋이 방(맵 3)으로 (" + S(in) + "명) " + roomNote);
    if (in != 3)
        return Finish(sb, set);

    // 뱀왕 찾기 — 방(30×30)은 주변 9섹터가 맵 전체라 들어가자마자 보인다
    std::optional<CreatePlayerEntry> king;
    A.bot.WaitAny(WAIT_MS, [&](const Packet& p) {
        for (const auto& e : CreateEntries(p))
            if (e.displayChar == DISPLAY_MONSTER && e.defId == KING)
            {
                king = e;
                return true;
            }
        return false;
    });
    Check(king.has_value(), "전제 — 방에서 뱀왕이 보임");
    if (!king)
        return Finish(sb, set);

    // ── A(도적 · 사거리 5)가 고른 대상으로 친다 ──
    //   뱀왕은 사람을 쫓아 움직인다 — 처음 자리로 걸어가 치면 비어 있다(첫 실행 사거리 밖 8번). 들어온 자리에서 치다가,
    //   멀면 섹터 묶음(S2C_SECTOR_UPDATES — 몬스터 위치는 이것으로만 온다)의 마지막 자리 쪽으로 다가간다
    const int32_t walkSpeed = A.speed;
    const bool strong = StrongBody(A, true);
    Check(strong, "전제 — A 강한 몸(공격 3000 · 뱀왕 체력 1000 · 속도 " + S(walkSpeed) + " → " + S(A.speed) + ")");
    const double rolls0 = set.Metric(mon, "mmo_drop_rolls_total", 0), dropped0 = set.Metric(mon, "mmo_ground_items_dropped_total", 0);
    const double moneyR0 = set.Metric(mon, "mmo_money_in_total{source=\"reward\"}", 0), rewards0 = set.Metric(mon, "mmo_room_rewards_total", 0);
    const double bagM0 = set.Metric(mon, "mmo_room_reward_items_bag_total", 0), groundM0 = set.Metric(mon, "mmo_room_reward_items_ground_total", 0);
    for (Person* p : all)
        Drain(p->bot, 150);   // 걷기 · 운영자 알림을 비운다 — 아래 [System] 줄은 보상 것만
    bool dead = false;
    Pos kingAt{ king->x, king->y };
    int swings = 0;
    const auto giveUp = std::chrono::steady_clock::now() + std::chrono::milliseconds(ATTACK_SEC * 1000);
    while (!dead && std::chrono::steady_clock::now() < giveUp)
    {
        MSG_C2S_ATTACK atk{};
        atk.targetId = king->playerId;
        A.bot.Send(atk, MsgType::C2S_ATTACK);
        ++swings;
        dead = A.bot.WaitFor<MSG_S2C_DEATH>(500, [&](const MSG_S2C_DEATH& m) { return m.targetId == king->playerId; }).has_value();
        if (dead)
            break;
        for (;;)   // 섹터 묶음을 다 꺼내 뱀왕 · A 자신의 마지막 자리를 갱신한다(A 자리는 서버가 고쳤을 수 있다)
        {
            const auto su = A.bot.WaitRaw(MSG_S2C_SECTOR_UPDATES::TYPE, 0);
            if (!su)
                break;
            bool ok = false;
            for (const SectorUpdateEntry& e : SectorEntries(*su, ok))
            {
                if (e.playerId == king->playerId)
                    kingAt = { DequantizePos(e.qx), DequantizePos(e.qy) };
                else if (e.playerId == A.actor)
                    A.at = { DequantizePos(e.qx), DequantizePos(e.qy) };
            }
        }
        const float dx = kingAt.x - A.at.x, dy = kingAt.y - A.at.y;
        if (std::hypot(dx, dy) > 4.0f)   // 사거리 5 + 몸 반지름 — 4 안쪽이면 그대로 친다
        {
            if (std::fabs(dy) >= std::fabs(dx))
                WalkAxis(A.bot, dy > 0 ? DOWN : UP, std::fabs(dy) - 2.0f, A.speed, A.at);
            else
                WalkAxis(A.bot, dx > 0 ? RIGHT : LEFT, std::fabs(dx) - 2.0f, A.speed, A.at);
        }
    }
    const int64_t tDead = NowMs();
    Check(dead, "뱀왕 쓰러짐 (휘두름 " + S(swings) + "번 · A 자리 " + F(A.at.x) + "," + F(A.at.y) + " · 뱀왕 마지막으로 본 자리 " + F(kingAt.x) + "," + F(kingAt.y) + ")");
    if (!dead)
    {
        for (const auto& kv : set.Read(mon))   // 왜 못 쳤나 — 거절 사유 지표
            if (kv.first.find("attack") != std::string::npos && kv.second != 0)
                std::printf("  %s %.0f\n", kv.first.c_str(), kv.second);
        return Finish(sb, set);
    }

    // ── 보상 ──
    std::map<std::string, std::vector<Packet>> rec;
    for (Person* p : all)
        rec[p->name] = Drain(p->bot, 1200);
    auto gain = [&](Person& p, int32_t item) {
        auto bag = p.bag;
        for (const auto& s : Of<MSG_S2C_INVENTORY_SLOT>(rec[p.name], p.bad))
            bag[s.slot] = { s.itemId, s.count };
        int64_t now = 0, before = 0;
        for (const auto& kv : bag)
            if (kv.second.first == item)
                now += kv.second.second;
        for (const auto& kv : p.bag)
            if (kv.second.first == item)
                before += kv.second.second;
        return now - before;
    };
    bool expOk = true;
    std::string expNote;
    for (Person* p : all)
    {
        const auto ex = Of<MSG_S2C_EXP>(rec[p->name], p->bad);
        expOk = expOk && !ex.empty() && ex.back().exp == EXP_AFTER && ex.back().level == 11;
        expNote += std::string(p->name) + "=" + (ex.empty() ? "-" : S(ex.back().exp) + "/Lv" + S(ex.back().level)) + " ";
    }
    Check(expOk, "W1 셋 다 경험치 +1500 (4500 → 6000) · 레벨 11 — 막타 A 만이 아니다 (" + expNote + ")");
    const int64_t fA = gain(A, FANG), fB = gain(B, FANG), fC = gain(C, FANG);
    const int64_t sA = gain(A, STAFF), sB = gain(B, STAFF), sC = gain(C, STAFF);
    const int64_t wA = gain(A, SWORD), wB = gain(B, SWORD), wC = gain(C, SWORD);
    Check(fA == 1 && fB == 1 && sA == 1 && sB == 1, "W2 A · B 가방에 송곳니 1 · 지팡이 1 (드랍 표 100% · 1) (A " + S(fA) + "/" + S(sA) + " · B " + S(fB) + "/" + S(sB) + ")");
    std::vector<MSG_S2C_GROUND_ITEM_CREATE> groundC;
    for (const auto& g : Of<MSG_S2C_GROUND_ITEM_CREATE>(rec["C"], C.bad))
        if (g.reason == static_cast<uint8_t>(GroundItemAppear::DROP))
            groundC.push_back(g);
    const MSG_S2C_GROUND_ITEM_CREATE* pile = (groundC.size() == 1 && groundC[0].itemId == FANG) ? &groundC[0] : nullptr;
    Check(fC == 0 && sC == 1 && pile && pile->count == 1 && std::hypot(pile->x - C.at.x, pile->y - C.at.y) < 1.5f,
          "W3 C 는 기타 탭이 가득 — 송곳니는 가방 0 · 발밑 땅에 한 무더기 · 지팡이(장비 탭)는 가방 (땅 " + S(static_cast<int64_t>(groundC.size())) + "무더기" +
          (pile ? " · " + F(pile->x) + "," + F(pile->y) + " · C " + F(C.at.x) + "," + F(C.at.y) : "") + ")");
    bool moneyOk = true;
    std::string moneyNote;
    for (Person* p : all)
    {
        const auto ms = Of<MSG_S2C_MONEY>(rec[p->name], p->bad);
        moneyOk = moneyOk && ms.size() == 1 && ms[0].money == p->money0 + REWARD_MONEY;
        moneyNote += std::string(p->name) + "=" + S(p->money0) + "→" + (ms.empty() ? "-" : S(ms.back().money)) + "(" + S(static_cast<int64_t>(ms.size())) + "장) ";
    }
    const double moneyR1 = set.Metric(mon, "mmo_money_in_total{source=\"reward\"}", 0);
    Check(moneyOk && moneyR1 == moneyR0 + 3 * REWARD_MONEY, "W2m 셋 다 돈 +200 — S2C_MONEY 한 장씩 · C 도(돈은 탭을 안 씀) · 지표 money_in{reward} +600 (" + moneyNote + ")");

    const std::string head = "뱀왕 보상 — 경험치 1500";
    auto linesOk = [&](Person& p, int64_t fang, int64_t staff, int64_t sword, bool fangOnGround, std::string& note) {
        const auto l = Lines(rec[p.name], p.bad);
        note += std::string(p.name) + "[" + JoinLines(l) + "] ";
        const size_t want = 1 + 1 + 1 + (sword > 0 ? 1 : 0) + 1;   // 머리 + 송곳니 + 지팡이 + (독니검) + 돈
        return l.size() == want && l[0] == head && Has(l, "얻음 — 돈 ×200") && Has(l, "얻음 — 뱀왕의 지팡이 ×" + S(staff)) &&
               Has(l, (fangOnGround ? "가방이 차서 발밑에 — 뱀왕의 송곳니 ×1" : "얻음 — 뱀왕의 송곳니 ×" + S(fang))) &&
               (sword == 0 || Has(l, "얻음 — 독니검 ×" + S(sword)));
    };
    std::string lineNote;
    const bool linesAll = linesOk(A, fA, sA, wA, false, lineNote) & linesOk(B, fB, sB, wB, false, lineNote) & linesOk(C, fC, sC, wC, true, lineNote);
    Check(linesAll, "W4 [System] — 머리 「뱀왕 보상 — 경험치 1500」 + 아이템마다 한 줄 (C 「가방이 차서 발밑에 — 뱀왕의 송곳니 ×1」) " + lineNote);
    int otherGround = 0;
    for (const auto& g : Of<MSG_S2C_GROUND_ITEM_CREATE>(rec["A"], A.bad))
        if (g.reason == static_cast<uint8_t>(GroundItemAppear::DROP) && !(pile && g.groundId == pile->groundId))
            ++otherGround;
    Check(otherGround == 0, "W5 A · B 몫은 땅에 안 떨어짐 (A 화면의 땅 생성 = C 의 것뿐 · 다른 것 " + S(otherGround) + ")");
    const int64_t bagItems = fA + fB + fC + sA + sB + sC + wA + wB + wC;
    const double rewards1 = set.Metric(mon, "mmo_room_rewards_total", 0), bagM1 = set.Metric(mon, "mmo_room_reward_items_bag_total", 0);
    const double groundM1 = set.Metric(mon, "mmo_room_reward_items_ground_total", 0);
    const double rolls1 = set.Metric(mon, "mmo_drop_rolls_total", 0), dropped1 = set.Metric(mon, "mmo_ground_items_dropped_total", 0);
    Check(rewards1 == rewards0 + 3 && bagM1 == bagM0 + bagItems && groundM1 == groundM0 + 1 && rolls1 == rolls0 && dropped1 == dropped0 + 1,
          "W6 지표 — 받은 사람 +3 · 가방 개수 = 셋의 가방 증가 합 " + S(bagItems) + " · 땅 +1 · 필드 굴림 그대로 · 땅 떨굼 무더기 +1 (받은 " + S(static_cast<int64_t>(rewards1 - rewards0)) +
          " · 가방 " + S(static_cast<int64_t>(bagM1 - bagM0)) + " · 땅 " + S(static_cast<int64_t>(groundM1 - groundM0)) + " · 굴림 " + S(static_cast<int64_t>(rolls1 - rolls0)) +
          " · 떨굼 " + S(static_cast<int64_t>(dropped1 - dropped0)) + ")");

    // 보상과 잠금은 같은 묶음 — 잠금이 DB 에 보이는 순간 경험치도 보상 뒤 값이어야 한다(한 번에 읽는다)
    std::vector<std::vector<std::string>> rows;
    const bool saved = TestHelp::WaitUntil([&] {
        rows.clear();
        for (Person* p : all)
            rows.push_back(db.Row(GAME_DB, "SELECT HEX(room_lockouts),exp FROM characters WHERE character_id=" + S(p->id) + ";"));
        for (const auto& r : rows)
            if (r.size() != 2 || LockEnd(r[0]) < 0)
            {
                ::Sleep(100);
                return false;
            }
        return true;
    }, 3000);
    bool lockAt = saved, sameBundle = saved;
    std::string lockNote;
    for (const auto& r : rows)
    {
        const int64_t end = r.size() == 2 ? LockEnd(r[0]) : -1;
        lockAt = lockAt && std::llabs(end - (tDead + LOCK_SEC * 1000LL)) < 3000;
        sameBundle = sameBundle && r.size() == 2 && std::atoll(r[1].c_str()) > EXP_BEFORE;
        lockNote += (r.size() == 2 ? r[0].substr(0, 12) + "… 끝 " + S(end - tDead) + "ms · 경험치 " + r[1] : "?") + " / ";
    }
    Check(lockAt, "W9 잠금이 DB 에 — 셋 다 맵 3 · 끝나는 시각 = 보상 시각 + 25초 (" + lockNote + ")");
    Check(sameBundle, "W9b 같은 묶음 — 잠금이 보이는 순간 경험치도 보상 뒤 값(4500 넘음)");

    // B 가 C 의 무더기를 주우려 하면 — 주인은 C(10초 본인 먼저)
    if (pile)
    {
        WalkTo(B.bot, B.at, Pos{ pile->x, pile->y }, B.speed);
        B.bot.Send(MSG_C2S_PICKUP{});
        const auto pf = B.bot.WaitFor<MSG_S2C_PICKUP_FAIL>(WAIT_MS);
        Check(pf && pf->reason == static_cast<uint8_t>(PickupFail::NOT_OWNER), "W7 B 가 C 의 무더기를 주우려 함 → NOT_OWNER (사유 " + S(pf ? pf->reason : -1) + ")");
    }

    // ── 한 번만 — 뱀왕이 다시 안 깔린다 ──
    auto reborn = [&](Person& p, int ms) {
        int n = 0;
        for (const auto& pk : Drain(p.bot, ms))
            for (const auto& e : CreateEntries(pk))
                if (e.displayChar == DISPLAY_MONSTER && e.defId == KING && e.playerId != king->playerId)
                    ++n;
        return n;
    };
    const int rA = reborn(A, 5000), rB = reborn(B, 100), rC = reborn(C, 100);
    Check(rA + rB + rC == 0, "W8 5초 지나도 방에 뱀왕 없음 (한 번만 — regenSec 0 · 새 뱀왕 " + S(rA + rB + rC) + ")");

    // ── 잠금 — 셋이 나가는 포털로 나와 파티장이 다시 누르면 ──
    StrongBody(A, false);   // 걷기 속도를 입장 때 값으로
    bool outAll = true;
    for (Person* p : all)
    {
        WalkTo(p->bot, p->at, Pos{ 15, 27 }, p->speed);
        outAll = UsePortal(*p, PORTAL_OUT, FIELD_MAP) && outAll;
    }
    Check(outAll, "L0 전제 — 셋 다 포털 6 으로 맵 4 (채널 A " + S(A.channel) + " · B " + S(B.channel) + " · C " + S(C.channel) + ")");
    // 잠금이 풀리길 기다리는 동안(~20초) 맵 4 사냥터 몬스터에 쓰러지면 L2 가 ROOM_DEAD 로 막힌다(실측 — 알림 23 · 막은 사람 B).
    //   셋 다 강한 몸으로 버틴다(B · C 는 처음 /gm = 운영자 + 강한 몸 — 같은 답 「GM 켬 …」이 온다)
    const bool guarded = StrongBody(A, true) && StrongBody(B, true) && StrongBody(C, true);
    Check(guarded, "L0 전제 — 기다리는 동안 셋 다 강한 몸(필드 몬스터에 안 쓰러지게)");
    Idle(A.bot, 300);
    WalkTo(A.bot, A.at, Pos{ 60, 110 }, A.speed);
    const double locked0 = set.Metric(mon, "mmo_room_entries_total{result=\"locked\"}", 0);
    Drain(A.bot, 100);
    MSG_C2S_PORTAL_USE use{};
    use.portalId = PORTAL_IN;
    A.bot.Send(use);
    const auto lk = A.bot.WaitFor<MSG_S2C_PARTY_NOTICE>(2500, [](const MSG_S2C_PARTY_NOTICE& n) { return n.code == static_cast<uint8_t>(PartyNotice::ROOM_LOCKED); });
    const bool movedAnyway = A.bot.WaitFor<MSG_S2C_ZONE_CHANGE_OK>(300).has_value();
    Check(lk && lk->who.actorId == A.actor && !movedAnyway, "L1 잠금 중 → ROOM_LOCKED (막는 사람 = 가입 순서 첫째 A · 액터 " + S(lk ? lk->who.actorId : -1) + " · A " + S(A.actor) + ")");
    Check(set.Metric(mon, "mmo_room_entries_total{result=\"locked\"}", 0) == locked0 + 1, "L1 지표 — 결과 locked +1");

    // ── 풀림 — 보상 뒤 25초 ──
    const int64_t wait = tDead + LOCK_SEC * 1000LL + 1500 - NowMs();
    if (wait > 0)
    {
        std::printf("  (잠금 풀림까지 %lld초 기다림)\n", static_cast<long long>(wait / 1000));
        for (Person* p : all)
            Drain(p->bot, static_cast<int>(wait / 3));   // 받기를 멈추면 소켓이 차므로 나눠 비운다
    }
    roomNote = "(액터 A " + S(A.actor) + " · B " + S(B.actor) + " · C " + S(C.actor) + ") ";
    const int again = EnterRoom(A, all, roomNote);
    Check(again == 3, "L2 25초 뒤 풀려 다시 들어감 (셋 다 방으로 · " + S(again) + "명) " + roomNote);

    // ── 방에서 끊겼다 들어오면 마을 ──
    B.bot.Close();
    const bool left = TestHelp::WaitUntil([&] { ::Sleep(200); return set.Metric(mon, "mmo_db_save_pending_leave") == 0; }, 4000);
    ::Sleep(500);
    Bot b2;
    const auto me2 = (b2.Connect(port) && b2.EnterDev(B.id)) ? b2.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS) : std::nullopt;
    const auto zi2 = me2 ? b2.WaitFor<MSG_S2C_ZONE_INFO>(1000) : std::nullopt;
    Check(left && me2 && zi2 && zi2->mapId == TOWN_MAP && me2->x >= 39 && me2->x <= 45 && me2->y >= 39 && me2->y <= 45,
          "D1 방(맵 3)에서 끊긴 B 가 다시 들어오면 마을(맵 0) 시작 구역 39~45 (맵 " + S(zi2 ? zi2->mapId : -1) + " · " + (me2 ? F(me2->x) + "," + F(me2->y) : "-") + ")");

    int bad = A.bad + B.bad + C.bad + A.bot.SizeMismatch() + B.bot.SizeMismatch() + C.bot.SizeMismatch() + b2.SizeMismatch();
    Check(bad == 0, "크기가 어긋난 패킷 0 " + A.bot.MismatchNote() + B.bot.MismatchNote() + C.bot.MismatchNote());
    const double dbFailed = set.MetricSum(mon, "mmo_db_failed_total");
    Check(dbFailed == 0, "DB 저장 실패 0 (" + S(static_cast<int64_t>(dbFailed)) + " · -1 = 못 읽음)");
    Check(set.Alive(ZONE) && set.Alive(WORLD), "존 · 월드 서버가 끝까지 살아 있음");
    b2.Close();
    for (Person* p : all)
        p->bot.Close();
    return Finish(sb, set);
}
