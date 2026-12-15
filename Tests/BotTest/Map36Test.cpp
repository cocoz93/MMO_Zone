// 봇 테스트 — 폐가마 굴 2층(맵 36) 더하기 (12-16 · 설계 「폐가마 굴 2층(맵 36) 설계」 2 · 3절). 주변 회귀(이름표 bot)
//   표 넷(MapTable · PortalTable · SpawnRegion · BlockTable)에 줄만 더하는 기능이라 서버 코드는 안 바뀐다 — 표 글자(격리 사본)와 진짜 서버의 동작을 같이 본다
//   칸 머리의 [T번호] = 설계 시험 목록 번호. 앞 단계가 실패해도 뒤 번호 칸은 건너뛰지 않고 「앞 단계 실패」를 사유로 FAIL 을 찍는다
//   존 하나만 띄운다(개발용 입장 — EnterMoveTest 와 같은 꼴). 시험 캐릭터 둘:
//     A = 맵 35 (23,6) · 돈 4321 · 가방 금창약 10 · 뱀 가죽 5 — 포털 822 → 823 → 822 로 세 번 넘고, 나갔다 다시 들어온다
//     B = 맵 36 (24,24) 시작 구역 · 빈 가방 — 몬스터를 세고 왼쪽 벽까지 걷는다
//   1 표 대조     : T6 — 서버를 띄우기 전, 격리 사본으로 맵 36 · 35 의 길 이어짐(4방향 너비 우선 탐색)
//   2 A 들어가기  : 전제 칸(번호 없음)
//   3 포털 822    : T3 — 구현 전 서버에서 실패해야 할 칸(822 가 표에 없어 사유 5)
//   4 거절 둘     : T8 — 도착 자리에서 823(멂 4) · 맵 36 에서 822(포털 없음 5) · 지표 합 = 보낸 수
//   5 포털 823    : T4 — 위로 3칸 걸어 823 반경 안에서
//   6 다시 822    : 세 번째 넘기 → 나가기 → DB(T1 · T2) → 다시 들어오기(T1 · T2)
//   7 B 들어가기  : T7 몬스터 9 (103 ×3 · 104 ×6)
//   8 B 왼쪽 걷기 : T5 벽 앞 멈춤
//   9 위생        : T9
//   기대값은 설계값을 박아 둔다 — 표에서 읽으면 틀린 표로도 통과한다(KilnCaveSnakeTest 와 같은 까닭)
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Bot.h"
#include "Db.h"
#include "ServerSet.h"

using namespace BotTest;
using TestHelp::Check;

namespace
{
    constexpr int TEST_NO = 16;                    // 캐릭터 번호 대역 900,000,016,000 ~ (리포에서 안 쓰는 다음 번호 — 12-16 승인 메모. 설계의 15 는 bot_kiln_cave_snake 가 쓴다)
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr int WAIT_MS = 5000;
    constexpr int ANSWER_MS = 3000;                // 포털 답(ZONE_CHANGE_OK · FAIL) 기다림 — 서버는 받은 틱에 바로 답한다
    constexpr int SAVE_WAIT_MS = 10000;            // 나간 뒤 게임 안 0명 · 남은 퇴장 저장 0 기다림(각각)
    constexpr int DB_WAIT_MS = 5000;
    constexpr int SIGHT_MS = 1500;                 // B 가 들어와 등장 묶음을 모으는 시간(설계 2-2 9)

    // ── 설계값(정답지) — PortalTable.csv · MapTable.csv · SpawnRegion.csv 에 들어갈 줄(설계 1-6) ──
    constexpr int32_t MAP_UP = 35;                 // 폐가마 굴 1층
    constexpr int32_t MAP_DOWN = 36;               // 폐가마 굴 2층
    constexpr int32_t MAP_SIZE = 48;               // 맵 25~35 와 같은 틀 48×48 · dungeon
    constexpr int32_t PORTAL_DOWN = 822;           // 35 (23,5) → 36 (24,8)
    constexpr int32_t PORTAL_UP = 823;             // 36 (24,4) → 35 (23,9)
    struct Cell
    {
        int x, y;
    };
    constexpr Cell DOWN_AT{ 23, 5 }, DOWN_TO{ 24, 8 }, UP_AT{ 24, 4 }, UP_TO{ 23, 9 };
    constexpr Cell START36{ 24, 24 };              // 맵 36 시작 구역 한 칸
    constexpr Cell PORTAL_821{ 27, 44 };           // 맵 35 의 기존 포털 821 (숯가마 옛길로) — 1층 길이 그대로 이어지나
    const std::string PORTAL_DOWN_ROW = "822,35,23,5,2,36,24,8";   // 이름 칸 앞까지
    const std::string PORTAL_UP_ROW = "823,36,24,4,2,35,23,9";
    constexpr uint16_t BOAR = 103, MANE = 104;     // MonsterTable.csv 붉은 멧돼지 · 갈기 멧돼지 — sightRange 0(먼저 안 덤빔)
    constexpr int BOARS = 3, MANES = 6;            // 출현 구역 셋 = 103 ×3 · 104 ×3 · 104 ×3

    // ── 시험 캐릭터 ──
    constexpr int LEVEL = 9;
    constexpr int64_t EXP0 = 3600;                 // LevelTable.csv 9레벨 시작 경험치
    constexpr int JOB = 1;                         // 전사 — LevelTable.csv 에 직업 1 줄이 있다
    constexpr float A_X = 23, A_Y = 6;             // 822 (23,5)에서 1칸 — 반경 2 안이라 첫 포털은 걷지 않고 누른다
    constexpr int64_t MONEY = 4321;
    const std::string BAG = "100:1:10,200:3:5";    // 칸:아이템:개수 — 금창약(1 · 쓰는 탭 100) 10 · 뱀 가죽(3 · 기타 탭 200) 5
    constexpr float WALK_UP = 3.0f;                // 도착 자리에서 짝 포털 쪽으로 3칸 — 1칸을 남기고 서서 몇 틱 더 가도 반경 2 안
    constexpr float WALK_LEFT = 7.0f;              // B 가 (24,24)에서 왼쪽으로 걷는 시간 = 7칸 — 그 행은 칸 18 까지 막혀 5칸 만에 벽
    constexpr float WALL_X = 19.0f + 1.0f / 64.0f; // 칸 19 경계 + WalkGrid.h STOP_GAP(1/64)
    constexpr int PLANNED_SENDS = 5;               // 822 · 823(멂) · 822(포털 없음) · 823 · 822
    constexpr uint8_t UP = 1, LEFT = 3;            // Direction — Actor.h: UP = y-1
    constexpr uint8_t STATE_IDLE = 0;              // MoveState::IDLE
    constexpr uint8_t REASON_TOO_FAR = 4, REASON_NO_PORTAL = 5;   // Protocol.h MSG_S2C_ZONE_CHANGE_FAIL

    // 거절 칸 이름(GameMonitor.h PortalRejectName) — 아래 차례가 이 시험의 번호다
    constexpr const char* REJECT_NAMES[] = { "no_portal", "wrong_map", "too_far", "dead", "room" };
    constexpr int REJECT_KINDS = 5;
    constexpr int RJ_WRONG_MAP = 1, RJ_TOO_FAR = 2;

    int g_badSector = 0;

    std::string S(int64_t v) { return std::to_string(v); }
    std::string F(double v)
    {
        char b[32];
        std::snprintf(b, sizeof(b), "%.2f", v);
        return b;
    }
    std::string F4(double v)
    {
        char b[32];
        std::snprintf(b, sizeof(b), "%.4f", v);
        return b;
    }
    bool Near(double a, double b) { return std::fabs(a - b) < 0.01; }
    std::string Tail(const std::string& s, size_t n = 1500) { return s.size() > n ? s.substr(s.size() - n) : s; }
    std::string Join(const std::vector<std::string>& v, const char* sep = " · ")
    {
        std::string out;
        for (const auto& s : v)
            out += (out.empty() ? "" : sep) + s;
        return out.empty() ? "없음" : out;
    }

    // ── 표 읽기 — 값 줄만(# 주석 · 빈 줄 · 첫 칸이 숫자가 아닌 머리줄은 뺀다 — GameDataCsv 와 같은 규칙). 줄 끝 CR 은 뗀다 ──
    std::vector<std::string> ValueRows(const std::string& text)
    {
        std::vector<std::string> rows;
        size_t pos = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
        while (pos < text.size())
        {
            size_t end = text.find('\n', pos);
            if (end == std::string::npos)
                end = text.size();
            std::string line = text.substr(pos, end - pos);
            pos = end + 1;
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (line.empty() || !std::isdigit(static_cast<unsigned char>(line[0])))
                continue;
            rows.push_back(line);
        }
        return rows;
    }

    std::vector<std::string> Cells(const std::string& row)
    {
        std::vector<std::string> out;
        size_t pos = 0;
        for (;;)
        {
            const size_t comma = row.find(',', pos);
            out.push_back(row.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos));
            if (comma == std::string::npos)
                return out;
            pos = comma + 1;
        }
    }

    int I(const std::vector<std::string>& c, size_t i) { return i < c.size() ? std::atoi(c[i].c_str()) : -1; }

    // 한 맵의 막힌 칸 지도 — BlockTable.csv 줄(mapId,x0,y0,x1,y1,note · 양끝 포함)로 그린다. 맵 끝은 여기 없고 「안」 판정이 한다(WalkGrid.h)
    struct Grid
    {
        int w = 0, h = 0;
        std::vector<uint8_t> blocked;
        int rows = 0;   // 읽은 이 맵의 막힌 줄 수

        bool In(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h; }
        bool Open(int x, int y) const { return In(x, y) && blocked[static_cast<size_t>(y) * w + x] == 0; }
        int OpenCount() const
        {
            int n = 0;
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                    n += Open(x, y) ? 1 : 0;
            return n;
        }
        // 4방향 너비 우선 탐색 — 시작 칸이 막혔으면 아무 데도 못 닿는다
        std::vector<uint8_t> Reach(int sx, int sy) const
        {
            std::vector<uint8_t> seen(blocked.size(), 0);
            if (!Open(sx, sy))
                return seen;
            std::deque<std::pair<int, int>> q;
            q.push_back({ sx, sy });
            seen[static_cast<size_t>(sy) * w + sx] = 1;
            constexpr int DX[] = { 1, -1, 0, 0 }, DY[] = { 0, 0, 1, -1 };
            while (!q.empty())
            {
                const auto [x, y] = q.front();
                q.pop_front();
                for (int k = 0; k < 4; ++k)
                {
                    const int nx = x + DX[k], ny = y + DY[k];
                    if (!Open(nx, ny) || seen[static_cast<size_t>(ny) * w + nx])
                        continue;
                    seen[static_cast<size_t>(ny) * w + nx] = 1;
                    q.push_back({ nx, ny });
                }
            }
            return seen;
        }
        bool Has(const std::vector<uint8_t>& seen, int x, int y) const { return In(x, y) && seen[static_cast<size_t>(y) * w + x] != 0; }
    };

    Grid MakeGrid(const std::vector<std::string>& blockRows, int map, int w, int h)
    {
        Grid g;
        g.w = w;
        g.h = h;
        g.blocked.assign(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
        for (const auto& row : blockRows)
        {
            const auto c = Cells(row);
            if (c.size() < 5 || c[0] != S(map))
                continue;
            ++g.rows;
            for (int y = I(c, 2); y <= I(c, 4); ++y)
                for (int x = I(c, 1); x <= I(c, 3); ++x)
                    if (g.In(x, y))
                        g.blocked[static_cast<size_t>(y) * w + x] = 1;
        }
        return g;
    }

    // 출현 구역 한 줄 — [x0,x1) × [y0,y1) (SpawnRegionTable.h · BlockTable.cpp CheckSpawnRegions)
    struct Region
    {
        int x0, y0, x1, y1, monster, count;
    };

    // ── 포털 지표 ──
    struct PortalCount
    {
        double used = -1;
        double rejected[REJECT_KINDS] = { -1, -1, -1, -1, -1 };
        bool Read() const
        {
            if (used < 0)
                return false;
            for (const double r : rejected)
                if (r < 0)
                    return false;
            return true;
        }
        double RejectedSum() const
        {
            double s = 0;
            for (const double r : rejected)
                s += r;
            return s;
        }
    };

    PortalCount ReadPortal(const ServerSet& set, int mon)
    {
        const Metrics m = set.Read(mon);
        PortalCount c;
        if (const auto it = m.find("mmo_portal_used_total"); it != m.end())
            c.used = it->second;
        for (int i = 0; i < REJECT_KINDS; ++i)
            if (const auto it = m.find(std::string("mmo_portal_rejected_total{reason=\"") + REJECT_NAMES[i] + "\"}"); it != m.end())
                c.rejected[i] = it->second;
        return c;
    }

    // 두 읽기 사이 증가분 — 어느 쪽이든 못 읽었으면 -1(어떤 기대값과도 안 같게)
    int64_t Delta(double before, double after)
    {
        return (before < 0 || after < 0) ? -1 : static_cast<int64_t>(after - before);
    }

    std::string DeltaText(const PortalCount& a, const PortalCount& b)
    {
        if (!a.Read() || !b.Read())
            return "못 읽음(-1)";
        std::string s = "used +" + S(Delta(a.used, b.used));
        for (int i = 0; i < REJECT_KINDS; ++i)
            if (const int64_t d = Delta(a.rejected[i], b.rejected[i]); d != 0)
                s += std::string(" · ") + REJECT_NAMES[i] + " +" + S(d);
        return s;
    }

    // ── 포털 한 번 ──
    template <typename T>
    bool As(const Packet& p, T& out)
    {
        if (p.type != static_cast<MsgType>(T::TYPE) || p.bytes.size() != sizeof(T))
            return false;
        std::memcpy(&out, p.bytes.data(), sizeof(T));
        return true;
    }

    struct Answer
    {
        std::optional<MSG_S2C_ZONE_CHANGE_OK> ok;
        std::optional<MSG_S2C_ZONE_CHANGE_FAIL> fail;
        std::optional<MSG_S2C_ZONE_INFO> info;   // 성공이면 서버가 OK 바로 앞에 보낸다(PlayerPlacement.cpp NotifyArrival 1)

        std::string Text() const
        {
            if (ok)
                return "OK 맵 " + S(ok->mapId) + " (" + F(ok->x) + "," + F(ok->y) + ") · ZONE_INFO " +
                       (info ? S(info->mapId) + " " + S(info->mapWidth) + "×" + S(info->mapHeight) : std::string("못 받음"));
            if (fail)
                return "FAIL 사유 " + S(fail->reason);
            return "답 없음";
        }
    };

    // 보내고 답을 받는다 — 앞에 남은 존 정보 · 존 이동 답은 버린다(옛 답을 이번 답으로 읽지 않게)
    Answer UsePortal(Bot& bot, int32_t portalId)
    {
        bot.Collect(MsgType::S2C_ZONE_INFO, 0);
        bot.Collect(MsgType::S2C_ZONE_CHANGE_OK, 0);
        bot.Collect(MsgType::S2C_ZONE_CHANGE_FAIL, 0);
        Answer a;
        MSG_C2S_PORTAL_USE use{};
        use.portalId = portalId;
        if (!bot.Send(use))
            return a;
        const auto p = bot.WaitAny(ANSWER_MS, [](const Packet& q) {
            return q.type == MSG_S2C_ZONE_CHANGE_OK::TYPE || q.type == MSG_S2C_ZONE_CHANGE_FAIL::TYPE;
        });
        if (p)
        {
            MSG_S2C_ZONE_CHANGE_OK ok{};
            MSG_S2C_ZONE_CHANGE_FAIL fail{};
            if (As(*p, ok))
                a.ok = ok;
            else if (As(*p, fail))
                a.fail = fail;
        }
        if (a.ok)
            a.info = bot.WaitFor<MSG_S2C_ZONE_INFO>(1000);
        return a;
    }

    // 성공 답이 그 맵 · 그 자리인가(오차 0.01)
    bool Arrived(const Answer& a, int32_t map, const Cell& at)
    {
        return a.ok && a.ok->mapId == map && Near(a.ok->x, at.x) && Near(a.ok->y, at.y);
    }

    struct Pos
    {
        float x = 0, y = 0;
    };

    void Idle(Bot& bot, int ms)
    {
        bot.WaitAny(ms, [](const Packet&) { return false; });
    }

    // 한 축을 걷는다 — 서버는 멈춤 좌표를 안 받으니 걸린 시간 × 속도가 결과(RoomRewardTest.cpp WalkAxis 와 같은 꼴 · 틱 40ms 만큼 오차)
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
        if (dir == UP)
            me.y -= dist;
        if (dir == LEFT)
            me.x -= dist;
        st.x = me.x;   // 예측한 끝 자리 — 서버는 이 좌표를 안 쓰고 제 좌표로 멈춘다(MoveHandler.cpp 「서버 권위 모델」)
        st.y = me.y;
        bot.Send(st, MsgType::C2S_MOVE_STOP);
        Idle(bot, 150);
    }

    // 섹터 묶음에서 id 의 엔트리 중 조건에 맞는 첫 것(EnterMoveTest.cpp FindEntry 와 같은 꼴) — 길이가 깨진 묶음은 센다
    std::optional<SectorUpdateEntry> FindEntry(Bot& bot, int32_t id, int ms, const std::function<bool(const SectorUpdateEntry&)>& pred, std::string& last)
    {
        std::optional<SectorUpdateEntry> hit;
        bot.WaitRaw(MSG_S2C_SECTOR_UPDATES::TYPE, ms, [&](const Packet& p) {
            bool ok = false;
            const auto entries = SectorEntries(p, ok);
            if (!ok)
            {
                ++g_badSector;
                return false;
            }
            for (const auto& e : entries)
            {
                if (e.playerId != id)
                    continue;
                last = "x=" + F4(DequantizePos(e.qx)) + " y=" + F(DequantizePos(e.qy)) + " 상태=" + S(UnpackState(e.dirState));
                if (pred(e))
                {
                    hit = e;
                    return true;
                }
            }
            return false;
        });
        return hit;
    }

    // 가방 글자 「칸:아이템:개수」를 칸 차례로 — DB 쪽은 ZoneMoveTest.cpp Bag() 과 같은 꼴
    std::string BagText(std::vector<InventoryEntry> v)
    {
        std::sort(v.begin(), v.end(), [](const InventoryEntry& a, const InventoryEntry& b) { return a.slot < b.slot; });
        std::string out;
        for (const auto& e : v)
            if (e.itemId != 0)
                out += (out.empty() ? "" : ",") + S(e.slot) + ":" + S(e.itemId) + ":" + S(e.count);
        return out;
    }

    std::string DbBag(const Db& db, int64_t id)
    {
        const auto c = db.Row(GAME_DB, "SELECT COALESCE(GROUP_CONCAT(CONCAT(slot,':',item_id,':',count) ORDER BY slot),'') FROM inventory "
                                       "WHERE character_id=" + S(id) + " AND item_id<>0;");
        return c.empty() ? "?" : c[0];
    }

    struct DbChar
    {
        int map = -1;
        double x = -1, y = -1;
        int64_t money = -1;
    };

    DbChar ReadChar(const Db& db, int64_t id)
    {
        const auto c = db.Row(GAME_DB, "SELECT map_id,x,y,money FROM characters WHERE character_id=" + S(id) + ";");
        DbChar r;
        if (c.size() == 4)
        {
            r.map = std::atoi(c[0].c_str());
            r.x = std::atof(c[1].c_str());
            r.y = std::atof(c[2].c_str());
            r.money = std::atoll(c[3].c_str());
        }
        return r;
    }

    // 입장 한 벌 — 내 캐릭터 · 존 정보 · 가방 · 돈(입장 때 한 장씩 — PlayerPlacement.cpp NotifyArrival)
    struct Entered
    {
        std::optional<MSG_S2C_CREATE_MY_PLAYER> me;
        std::optional<MSG_S2C_ZONE_INFO> zone;
        std::optional<std::string> bag;
        std::optional<MSG_S2C_MONEY> money;
    };

    Entered Enter(Bot& bot, int port, int64_t id)
    {
        Entered e;
        if (!bot.Connect(port) || !bot.EnterDev(id))
            return e;
        e.me = bot.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS);
        if (!e.me)
            return e;
        e.zone = bot.WaitFor<MSG_S2C_ZONE_INFO>(1000);
        if (const auto inv = bot.WaitRaw(MSG_S2C_INVENTORY::TYPE, 1000))
        {
            bool ok = false;
            const auto entries = InventoryEntries(*inv, ok);
            if (ok)
                e.bag = BagText(entries);
        }
        e.money = bot.WaitFor<MSG_S2C_MONEY>(1000);
        return e;
    }

    bool WaitMetric(const ServerSet& set, int mon, const char* key, double want, int ms)
    {
        return TestHelp::WaitUntil([&] {
            if (set.Metric(mon, key) == want)
                return true;
            ::Sleep(100);
            return false;
        }, ms);
    }
}

int main()
{
    Sandbox sb("map36");
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty(), "격리 폴더 준비 (복사 · 포트 · 시험 DB · 개발용 입장)");

    // ── 1 표 대조 (T6) — 서버를 띄우기 전, 격리 사본 ──
    const auto mapRows = ValueRows(sb.ReadTable("MapTable.csv"));
    const auto portalRows = ValueRows(sb.ReadTable("PortalTable.csv"));
    const auto blockRows = ValueRows(sb.ReadTable("BlockTable.csv"));
    const auto spawnRows = ValueRows(sb.ReadTable("SpawnRegion.csv"));
    std::map<int, std::vector<std::string>> maps;   // mapId → 칸들
    for (const auto& row : mapRows)
        maps[I(Cells(row), 0)] = Cells(row);
    const auto size = [&](int map, int i) {
        const auto it = maps.find(map);
        return it != maps.end() && I(it->second, i) > 0 ? I(it->second, i) : MAP_SIZE;   // 줄이 없으면 설계 크기로 그려 뒤 항목을 그대로 본다
    };
    const Grid g36 = MakeGrid(blockRows, MAP_DOWN, size(MAP_DOWN, 1), size(MAP_DOWN, 2));
    const Grid g35 = MakeGrid(blockRows, MAP_UP, size(MAP_UP, 1), size(MAP_UP, 2));
    std::vector<Region> regions36;
    for (const auto& row : spawnRows)
        if (const auto c = Cells(row); c.size() >= 8 && I(c, 0) == MAP_DOWN)
            regions36.push_back({ I(c, 1), I(c, 2), I(c, 3), I(c, 4), I(c, 5), I(c, 6) });
    int spawnSum36 = 0;
    for (const auto& r : regions36)
        spawnSum36 += r.count;

    std::vector<std::string> t6bad;
    {
        // ① 맵 줄
        const auto it = maps.find(MAP_DOWN);
        const bool mapOk = it != maps.end() && it->second.size() >= 8 && I(it->second, 1) == MAP_SIZE && I(it->second, 2) == MAP_SIZE &&
                           it->second[3] == "dungeon" && I(it->second, 4) == START36.x && I(it->second, 5) == START36.y &&
                           I(it->second, 6) == START36.x && I(it->second, 7) == START36.y;
        if (!mapOk)
            t6bad.push_back("① MapTable 맵 36 줄 " + (it == maps.end() ? std::string("없음") : "「" + Join(it->second, ",") + "」") + " (기대 48,48,dungeon · 시작 24,24,24,24)");
        // ② 막힌 줄
        if (g36.rows < 1)
            t6bad.push_back("② BlockTable 맵 36 줄 0개 (기대 1 이상)");
        // ③ 822 도착에서 823 자리 · 시작 구역 · 출현 구역 모든 칸
        const auto seen36 = g36.Reach(DOWN_TO.x, DOWN_TO.y);
        std::vector<std::string> miss;
        if (!g36.Has(seen36, UP_AT.x, UP_AT.y))
            miss.push_back("823 자리 (24,4)");
        if (!g36.Has(seen36, START36.x, START36.y))
            miss.push_back("시작 구역 (24,24)");
        if (regions36.empty())
            miss.push_back("출현 구역(맵 36 줄 0개)");
        for (const auto& r : regions36)
        {
            int out = 0;
            for (int y = r.y0; y < r.y1; ++y)
                for (int x = r.x0; x < r.x1; ++x)
                    out += g36.Has(seen36, x, y) ? 0 : 1;
            if (out > 0)
                miss.push_back("출현 구역 [" + S(r.x0) + "," + S(r.x1) + ")×[" + S(r.y0) + "," + S(r.y1) + ") 의 " + S(out) + "칸");
        }
        if (!miss.empty())
            t6bad.push_back("③ 822 도착 (24,8)에서 못 닿음: " + Join(miss));
        // ④ 맵 36 (24,5)~(24,8) · ⑤ 맵 35 (23,6)~(23,9) — QA 더미가 위로만 걸어 짝 포털에 닿는 곧은 줄
        for (int y = UP_AT.y + 1; y <= DOWN_TO.y; ++y)
            if (!g36.Open(DOWN_TO.x, y))
                t6bad.push_back("④ 맵 36 (" + S(DOWN_TO.x) + "," + S(y) + ") 막힘");
        for (int y = DOWN_AT.y + 1; y <= UP_TO.y; ++y)
            if (!g35.Open(UP_TO.x, y))
                t6bad.push_back("⑤ 맵 35 (" + S(UP_TO.x) + "," + S(y) + ") 막힘");
        // ⑥ 맵 35 (23,9)에서 821 (27,44)
        if (!g35.Has(g35.Reach(UP_TO.x, UP_TO.y), PORTAL_821.x, PORTAL_821.y))
            t6bad.push_back("⑥ 맵 35 (23,9)에서 포털 821 (27,44)에 못 닿음");
        // ⑦ 포털 줄 · 두 끝 자리가 막힌 칸이 아님
        std::string down, up;
        for (const auto& row : portalRows)
        {
            if (row.compare(0, 4, "822,") == 0)
                down = row;
            if (row.compare(0, 4, "823,") == 0)
                up = row;
        }
        if (down.compare(0, PORTAL_DOWN_ROW.size() + 1, PORTAL_DOWN_ROW + ",") != 0)
            t6bad.push_back("⑦ PortalTable 822 줄 「" + (down.empty() ? std::string("없음") : down) + "」 (기대 " + PORTAL_DOWN_ROW + ",…)");
        if (up.compare(0, PORTAL_UP_ROW.size() + 1, PORTAL_UP_ROW + ",") != 0)
            t6bad.push_back("⑦ PortalTable 823 줄 「" + (up.empty() ? std::string("없음") : up) + "」 (기대 " + PORTAL_UP_ROW + ",…)");
        if (!g35.Open(DOWN_AT.x, DOWN_AT.y) || !g36.Open(DOWN_TO.x, DOWN_TO.y) || !g36.Open(UP_AT.x, UP_AT.y) || !g35.Open(UP_TO.x, UP_TO.y))
            t6bad.push_back("⑦ 포털 자리 · 도착 자리 중 막힌 칸이 있음");
        Check(t6bad.empty(), "[T6] 맵 36 길 이어짐 — 822 도착 (24,8)에서 닿은 칸 " + S(std::count(seen36.begin(), seen36.end(), 1)) + " / 열린 칸 " +
              S(g36.OpenCount()) + " · 맵 36 막힌 줄 " + S(g36.rows) + "개 · 출현 구역 " + S(static_cast<int64_t>(regions36.size())) + "곳 · " +
              (t6bad.empty() ? std::string("일곱 항목 모두 맞음") : "안 맞음: " + Join(t6bad, " / ")) +
              " (읽은 값 줄 수 — MapTable " + S(static_cast<int64_t>(mapRows.size())) + " · PortalTable " + S(static_cast<int64_t>(portalRows.size())) +
              " · BlockTable " + S(static_cast<int64_t>(blockRows.size())) + " · SpawnRegion " + S(static_cast<int64_t>(spawnRows.size())) + ")");
    }

    // ── 심기 ──
    Db db;
    const int64_t idA = TestCharacterId(TEST_NO, 1);
    const int64_t idB = TestCharacterId(TEST_NO, 2);
    const std::string ids = S(idA) + "," + S(idB);
    std::string err;
    const bool seeded = db.Exec(GAME_DB,
        "DELETE FROM inventory WHERE character_id IN (" + ids + ");\n"
        "DELETE FROM characters WHERE character_id IN (" + ids + ");\n"
        "INSERT INTO characters (character_id,x,y,map_id,level,exp,job,money) VALUES "
        "(" + S(idA) + ",23,6," + S(MAP_UP) + "," + S(LEVEL) + "," + S(EXP0) + "," + S(JOB) + "," + S(MONEY) + "),"
        "(" + S(idB) + ",24,24," + S(MAP_DOWN) + "," + S(LEVEL) + "," + S(EXP0) + "," + S(JOB) + ",0);\n"
        "INSERT INTO inventory (character_id,slot,item_id,count) VALUES (" + S(idA) + ",100,1,10),(" + S(idA) + ",200,3,5);\n",
        &err);
    Check(seeded, "시험 캐릭터 심기 — A 맵 35 (23,6) · 돈 4321 · 금창약 10 · 뱀 가죽 5 / B 맵 36 (24,24) · 빈 가방 " + err);

    ServerSet set(sb);
    const int port = sb.P().zone;
    const int mon = sb.P().zoneMon;
    const bool started = seeded && set.Start(ZONE, mon, 30000);
    Check(started, "존 서버 기동 (/metrics 응답)");

    // ── 2 A 들어가기 ──
    Bot A;
    const Entered a0 = started ? Enter(A, port, idA) : Entered{};
    const bool aIn = a0.me && a0.zone && a0.zone->mapId == MAP_UP;
    Pos me;
    int32_t speedA = 0;
    if (a0.me)
    {
        me = { a0.me->x, a0.me->y };
        speedA = a0.me->speed;
    }
    Check(aIn && Near(me.x, A_X) && Near(me.y, A_Y) && a0.money && a0.money->money == MONEY && a0.bag && *a0.bag == BAG,
          "A 전제 — 맵 35 (23,6) · 돈 4321 · 가방 " + BAG + " — 받은 맵 " + (a0.zone ? S(a0.zone->mapId) : std::string("-")) + " (" + F(me.x) + "," + F(me.y) +
          ") · 돈 " + (a0.money ? S(a0.money->money) : std::string("-")) + " · 가방 " + (a0.bag ? *a0.bag : std::string("-")) + " · 속도 " + S(speedA));

    // ── 3 포털 822 (T3) ──
    int32_t curMap = aIn ? MAP_UP : -1;
    int sent = 0;
    std::vector<std::string> crossLog;   // 넘기 세 번의 결과 — T1 칸에 붙인다
    int crossings = 0;
    const auto use = [&](int32_t id) {
        const Answer a = UsePortal(A, id);
        ++sent;
        if (a.ok)
        {
            curMap = a.ok->mapId;
            me = { a.ok->x, a.ok->y };
        }
        return a;
    };
    const PortalCount pc0 = started ? ReadPortal(set, mon) : PortalCount{};
    PortalCount prev = pc0;

    Answer a3;
    PortalCount pc3;
    if (aIn)
    {
        a3 = use(PORTAL_DOWN);
        pc3 = ReadPortal(set, mon);
    }
    const bool arrived3 = Arrived(a3, MAP_DOWN, DOWN_TO);
    crossings += arrived3 ? 1 : 0;
    crossLog.push_back("822 " + (aIn ? a3.Text() : std::string("못 보냄")));
    Check(aIn && arrived3 && a3.info && a3.info->mapId == MAP_DOWN && a3.info->mapWidth == MAP_SIZE && a3.info->mapHeight == MAP_SIZE &&
          Delta(prev.used, pc3.used) == 1,
          "[T3] 포털 822 → 맵 36 도착 — " + (aIn ? "답 " + a3.Text() + " · 지표 " + DeltaText(prev, pc3) : std::string("앞 단계 실패(A 입장 못 함)")) +
          " (기대 OK 맵 36 (24.00,8.00) · ZONE_INFO 36 48×48 · used +1)");
    if (aIn)
        prev = pc3;

    // ── 4 거절 둘 (T8) — (24,8)에 선 채로 ──
    const bool farReady = aIn && curMap == MAP_DOWN;
    Answer a8f;
    PortalCount pc8f;
    if (farReady)
    {
        a8f = use(PORTAL_UP);
        pc8f = ReadPortal(set, mon);
    }
    Check(farReady && !a8f.ok && a8f.fail && a8f.fail->reason == REASON_TOO_FAR && Delta(prev.rejected[RJ_TOO_FAR], pc8f.rejected[RJ_TOO_FAR]) == 1 &&
          Delta(prev.used, pc8f.used) == 0,
          "[T8] 도착 자리에서 823 → 멂(4) — " + (farReady ? "답 " + a8f.Text() + " · 지표 " + DeltaText(prev, pc8f) : "앞 단계 실패(A 가 맵 36 에 없음 · 지금 맵 " + S(curMap) + ")") +
          " (기대 FAIL 사유 4 · too_far +1 · used +0)");
    if (farReady)
        prev = pc8f;

    const bool wrongReady = aIn && curMap == MAP_DOWN;
    Answer a8w;
    PortalCount pc8w;
    if (wrongReady)
    {
        a8w = use(PORTAL_DOWN);
        pc8w = ReadPortal(set, mon);
    }
    Check(wrongReady && !a8w.ok && a8w.fail && a8w.fail->reason == REASON_NO_PORTAL && Delta(prev.rejected[RJ_WRONG_MAP], pc8w.rejected[RJ_WRONG_MAP]) == 1 &&
          Delta(prev.used, pc8w.used) == 0,
          "[T8] 맵 36 에서 822 → 포털 없음(5) — " + (wrongReady ? "답 " + a8w.Text() + " · 지표 " + DeltaText(prev, pc8w) : "앞 단계 실패(A 가 맵 36 에 없음 · 지금 맵 " + S(curMap) + ")") +
          " (기대 FAIL 사유 5 · wrong_map +1 · used +0)");
    if (wrongReady)
        prev = pc8w;

    // ── 5 포털 823 (T4) — 위로 3칸 걸어 (24,5) 쯤에서 ──
    const bool upReady = aIn && curMap == MAP_DOWN;
    Answer a4;
    PortalCount pc4;
    Pos walked;   // 걸은 뒤 예측 자리 — 답을 받으면 me 가 도착 자리로 바뀌므로 따로 둔다
    if (upReady)
    {
        WalkAxis(A, UP, WALK_UP, speedA, me);
        walked = me;
        a4 = use(PORTAL_UP);
        pc4 = ReadPortal(set, mon);
    }
    const bool arrived4 = Arrived(a4, MAP_UP, UP_TO);
    crossings += arrived4 ? 1 : 0;
    crossLog.push_back("823 " + (upReady ? a4.Text() : std::string("못 보냄")));
    Check(upReady && arrived4 && a4.info && a4.info->mapId == MAP_UP && Delta(prev.used, pc4.used) == 1,
          "[T4] 포털 823 → 맵 35 도착 — " + (upReady ? "위로 3칸 걸은 예측 자리 (" + F(walked.x) + "," + F(walked.y) + ")에서 · 답 " + a4.Text() + " · 지표 " + DeltaText(prev, pc4)
                                                      : "앞 단계 실패(A 가 맵 36 에 없음 · 지금 맵 " + S(curMap) + ")") +
          " (기대 OK 맵 35 (23.00,9.00) · ZONE_INFO 35 · used +1)");
    if (upReady)
        prev = pc4;

    // ── 6 다시 822 — 세 번째 넘기 ──
    const bool backReady = aIn && arrived4 && curMap == MAP_UP;
    Answer a6;
    PortalCount pc6;
    if (backReady)
    {
        WalkAxis(A, UP, WALK_UP, speedA, me);
        a6 = use(PORTAL_DOWN);
        pc6 = ReadPortal(set, mon);
    }
    const bool arrived6 = Arrived(a6, MAP_DOWN, DOWN_TO) && Delta(prev.used, pc6.used) == 1;
    crossings += Arrived(a6, MAP_DOWN, DOWN_TO) ? 1 : 0;
    crossLog.push_back("822 " + (backReady ? a6.Text() + " · 지표 " + DeltaText(prev, pc6) : std::string("못 보냄")));
    std::printf("  세 번째 넘기 — %s\n", backReady ? (arrived6 ? "맵 36 (24,8) 도착 · used +1" : ("어긋남: " + a6.Text()).c_str()) : "앞 단계 실패로 못 보냄");

    const PortalCount pcEnd = started ? ReadPortal(set, mon) : PortalCount{};
    const int64_t usedD = Delta(pc0.used, pcEnd.used);
    const int64_t rejD = (pc0.Read() && pcEnd.Read()) ? static_cast<int64_t>(pcEnd.RejectedSum() - pc0.RejectedSum()) : -1;
    Check(pc0.Read() && pcEnd.Read() && sent == PLANNED_SENDS && usedD + rejD == sent,
          "[T8] 포털 지표 합 = 보낸 수 — 보낸 PORTAL_USE " + S(sent) + " (계획 " + S(PLANNED_SENDS) + ") · used +" + S(usedD) + " · 거절 +" + S(rejD) +
          " (" + DeltaText(pc0, pcEnd) + ") (기대 used + 거절 = 보낸 수)" + (sent < PLANNED_SENDS ? " — 앞 단계 실패로 다 못 보냄" : ""));

    // ── 7 나가기 → DB (T1 · T2) ──
    A.Close();
    bool settled = false;
    if (aIn)
        settled = WaitMetric(set, mon, "mmo_players_ingame", 0, SAVE_WAIT_MS) && WaitMetric(set, mon, "mmo_db_save_pending_leave", 0, SAVE_WAIT_MS);
    DbChar row;
    std::string dbBag = "?";
    const auto rowGood = [&] {
        row = ReadChar(db, idA);
        dbBag = DbBag(db, idA);
        return row.map == MAP_DOWN && Near(row.x, DOWN_TO.x) && Near(row.y, DOWN_TO.y) && row.money == MONEY && dbBag == BAG;
    };
    if (settled)
        TestHelp::WaitUntil([&] {
            if (rowGood())
                return true;
            ::Sleep(200);
            return false;
        }, DB_WAIT_MS);
    else
        rowGood();
    const std::string settleNote = aIn ? (settled ? "저장 끝남(게임 안 0 · 남은 퇴장 저장 0)" : "저장 기다림 시한") : "A 입장 못 함";
    Check(crossings == 3 && row.money == MONEY && dbBag == BAG,
          "[T1] 포털 세 번 뒤 DB 돈 · 가방 그대로 — 넘은 횟수 " + S(crossings) + " (기대 3: " + Join(crossLog, " / ") + ") · DB 돈 " + S(row.money) +
          " (기대 4321) · 가방 「" + dbBag + "」 (기대 " + BAG + ") · " + settleNote);
    Check(settled && row.map == MAP_DOWN && Near(row.x, DOWN_TO.x) && Near(row.y, DOWN_TO.y),
          "[T2] 맵 36 에서 나가면 map_id 36 · (24,8) 저장 — DB 맵 " + S(row.map) + " (" + F(row.x) + "," + F(row.y) + ") (기대 36 (24.00,8.00)) · " + settleNote);

    // ── 8 다시 들어오기 (T1 · T2) ──
    const Entered a1 = (started && aIn) ? Enter(A, port, idA) : Entered{};
    Check(a1.me && a1.zone && a1.zone->mapId == MAP_DOWN && Near(a1.me->x, DOWN_TO.x) && Near(a1.me->y, DOWN_TO.y),
          "[T2] 다시 들어오면 맵 36 (24,8) — " + (a1.me ? "받은 맵 " + (a1.zone ? S(a1.zone->mapId) : std::string("-")) + " (" + F(a1.me->x) + "," + F(a1.me->y) + ")"
                                                      : std::string(aIn ? "다시 입장 못 함" : "앞 단계 실패(A 입장 못 함)")) +
          " (기대 36 (24.00,8.00))");
    Check(crossings == 3 && a1.money && a1.money->money == MONEY && a1.bag && *a1.bag == BAG,
          "[T1] 다시 들어온 화면의 돈 · 가방 그대로 — 넘은 횟수 " + S(crossings) + " (기대 3) · S2C_MONEY " + (a1.money ? S(a1.money->money) : std::string("-")) +
          " (기대 4321) · S2C_INVENTORY 「" + (a1.bag ? *a1.bag : std::string("-")) + "」 (기대 " + BAG + ")");
    A.Close();

    // ── 9 B 들어가기 — 몬스터 (T7) ──
    Bot B;
    const Entered b0 = started ? Enter(B, port, idB) : Entered{};
    const bool bOn36 = b0.me && b0.zone && b0.zone->mapId == MAP_DOWN;
    std::map<int32_t, CreatePlayerEntry> mobs;   // playerId → 처음 본 등장 엔트리
    if (bOn36)
    {
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(SIGHT_MS);
        for (;;)
        {
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(until - std::chrono::steady_clock::now()).count();
            if (left <= 0)
                break;
            const auto p = B.WaitAny(static_cast<int>(left), [](const Packet&) { return true; });
            if (!p)
                break;
            for (const CreatePlayerEntry& e : CreateEntries(*p))
                if (e.displayChar == DISPLAY_MONSTER)
                    mobs.emplace(e.playerId, e);
        }
    }
    int boars = 0, manes = 0, blockedOn = 0;
    std::map<uint16_t, int> kinds;
    std::string mobNote;
    for (const auto& [mid, e] : mobs)
    {
        ++kinds[e.defId];
        boars += e.defId == BOAR ? 1 : 0;
        manes += e.defId == MANE ? 1 : 0;
        const bool open = g36.Open(static_cast<int>(std::floor(e.x)), static_cast<int>(std::floor(e.y)));
        blockedOn += open ? 0 : 1;
        mobNote += (mobNote.empty() ? "" : " ") + S(e.defId) + "@" + F(e.x) + "," + F(e.y) + (open ? "" : "(막힌 칸)");
    }
    std::string kindNote;
    for (const auto& [def, n] : kinds)
        kindNote += (kindNote.empty() ? "" : " · ") + S(def) + " ×" + S(n);
    std::printf("  맵 36 에서 본 몬스터 — %s\n", mobNote.empty() ? "없음" : mobNote.c_str());
    Check(bOn36 && boars == BOARS && manes == MANES && static_cast<int>(mobs.size()) == BOARS + MANES && blockedOn == 0,
          "[T7] 맵 36 몬스터 9 (103 ×3 · 104 ×6) — " +
          (bOn36 ? "본 몬스터 " + S(static_cast<int64_t>(mobs.size())) + " (" + (kindNote.empty() ? std::string("없음") : kindNote) + ") · 막힌 칸 · 맵 밖에 선 수 " + S(blockedOn) + " (기대 0)"
                 : "앞 단계 실패(B 가 맵 36 에 안 들어감 — 받은 맵 " + (b0.zone ? S(b0.zone->mapId) : std::string("-")) + ")") +
          " · 표의 맵 36 출현 수 합 " + S(spawnSum36) + " (설계 9)");

    // ── 10 B 왼쪽 걷기 — 벽 (T5) ──
    std::optional<SectorUpdateEntry> wall;
    std::string lastSeen = "없음";
    const int32_t speedB = b0.me ? b0.me->speed : 0;
    const bool walkReady = bOn36 && Near(b0.me->x, START36.x) && Near(b0.me->y, START36.y) && speedB > 0;
    if (walkReady)
    {
        MSG_C2S_MOVE_START mv{};
        mv.direction = LEFT;
        mv.x = b0.me->x;
        mv.y = b0.me->y;
        B.Send(mv, MsgType::C2S_MOVE_START);
        Idle(B, static_cast<int>(WALK_LEFT / static_cast<float>(speedB) * 1000.0f));
        MSG_C2S_MOVE_STOP st{};
        st.direction = LEFT;
        st.x = b0.me->x - WALK_LEFT;   // 예측한 끝 자리 — 서버는 안 쓴다
        st.y = b0.me->y;
        B.Send(st, MsgType::C2S_MOVE_STOP);
        // 묶음 모드(USE_SECTOR_AGGREGATION=1)에서 벽 정지는 섹터 묶음으로 온다 — 본인 엔트리 포함(SightBroadcaster.cpp OnCharacterMoveStop)
        wall = FindEntry(B, b0.me->playerId, WAIT_MS, [](const SectorUpdateEntry& e) {
            return UnpackState(e.dirState) == STATE_IDLE && DequantizePos(e.qx) < 23.0f;
        }, lastSeen);
    }
    const float wallX = wall ? DequantizePos(wall->qx) : -1.0f;
    const float wallY = wall ? DequantizePos(wall->qy) : -1.0f;
    Check(walkReady && wall && wallX > 19.0f && wallX < 19.1f && Near(wallY, START36.y),
          "[T5] 맵 36 벽 앞에서 멈춤 — " +
          (walkReady ? "(24,24)에서 왼쪽으로 7칸 걸을 시간 · 처음 선 자리 " + (wall ? "x=" + F4(wallX) + " y=" + F(wallY) : "못 봄(마지막 " + lastSeen + ")")
                     : std::string("앞 단계 실패(B 가 맵 36 (24,24)에 없음 또는 속도 0)")) +
          " (기대 19.0 < x < 19.1 — " + F4(WALL_X) + " · y 24.00)");

    // ── 11 위생 (T9) ──
    const int mismatch = A.SizeMismatch() + B.SizeMismatch();
    Check(mismatch == 0 && g_badSector == 0 && A.Received() > 0 && B.Received() > 0,
          "[T9] 크기 어긋난 패킷 0 — A " + S(A.SizeMismatch()) + " · B " + S(B.SizeMismatch()) + " · 깨진 섹터 묶음 " + S(g_badSector) +
          " (받은 패킷 A " + S(static_cast<int64_t>(A.Received())) + " · B " + S(static_cast<int64_t>(B.Received())) + ") " + A.MismatchNote() + B.MismatchNote());
    const double dbFailed = started ? set.MetricSum(mon, "mmo_db_failed_total") : -1;
    const bool alive = started && set.Alive(ZONE);
    Check(dbFailed == 0 && alive,
          "[T9] DB 실패 0 · 존 생존 — mmo_db_failed_total " + S(static_cast<int64_t>(dbFailed)) + " (-1 = 못 읽음) · 존 " + (alive ? "살아 있음" : "죽음 또는 안 뜸"));
    B.Close();

    const int rc = TestHelp::Finish("bot_map36");
    if (rc != 0)
    {
        std::printf("--- 존 로그 끝\n%s\n", Tail(set.Log(ZONE)).c_str());
        sb.Keep();
    }
    return rc;
}
