// 봇 테스트 — 폐가마 굴(맵 35) 뱀(몬스터 5) 더하기 (12-16 · 설계 「폐가마 굴(맵 35) 뱀 더하기」 3절). 주변 회귀(이름표 bot)
//   기획 표 세 줄(몬스터 · 드롭 · 출현 구역)만 더하는 기능이라 서버 코드는 안 바뀐다 — 표 글자와 진짜 서버의 동작을 같이 본다
//   칸 머리의 [T번호] = 설계 시험 목록 번호. 앞 단계가 실패해도 뒤 번호 칸은 건너뛰지 않고 FAIL 로 찍는다(단계마다 기다림 상한 —
//   구현 전 서버에서도 몇십 초 안에 끝줄 「== bot_kiln_cave_snake n/m」까지 간다)
//   1 표 대조       : T5 드롭 줄 · T6 몬스터 줄 · T7 출현 구역 줄 — 서버를 띄우기 전, 격리 사본에서
//   2 들어가기      : 도적(직업 2 · 사거리 5 — 고른 대상을 친다) 8레벨을 맵 35 새 구역 안 (23,9)에 심고 개발용 입장
//   3 저절로 태어남 : T8 — 10초 동안 등장 엔트리에서 뱀(5)을 센다 (구현 전 서버에서 실패해야 할 칸)
//   4 먼저 안 덤빔  : T12 — 들어간 뒤 아무도 안 때린 15초(3단계 10초 + 5초) 동안 6칸 안에 뱀이 있고 나를 맞힌 피해 0
//   5 맞고 물기     : T10 첫 대 피해 = 내 공격 · 피해 + 남은 체력 = 60 / T11 반격해 온 그 뱀의 피해 = 11 − 내 방어
//   6 경험치        : T9 — 그 뱀을 마저 잡으면 경험치 +80
//   7 다시 태어남   : T13 — 잡은 뒤 17초 안에 처음 보는 번호의 뱀
//   8 드롭 표본     : 운영자 강한 몸(공격 3000 · 한 대)으로 정확히 200마리 → T1 뱀 가죽 1개짜리뿐 · T2 서버 지표와 같음 · T3 가죽 더미 수가 띠 안
//   9 줍기 · DB     : T4 — 뱀 가죽 하나를 주우면 가방 · DB 에 1
//   드롭 확률 판정(설계 3.4) — 서버 난수는 random_device 씨앗이라(RewardHandler.cpp DropLoot) 결과를 못 고정한다. 세 겹으로 나눈다:
//     글자(T5 — 확률 60 은 표 글자로) · 늘 같아야 하는 것(T1 · T2 — 무슨 아이템 몇 개 · 굴림 수 = 잡은 수 = 땅 더미 수) · 띠(T3 — 배율이 틀렸나)
//   기대값은 설계값을 박아 둔다 — 표에서 읽으면 틀린 표로도 통과한다. 내 공격 · 방어만 격리 사본 LevelTable.csv 에서 읽는다(설계 3.1)
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "Bot.h"
#include "Db.h"
#include "ServerSet.h"

using namespace BotTest;
using TestHelp::Check;

namespace
{
    constexpr int TEST_NO = 15;                    // 캐릭터 번호 대역 900,000,015,000 ~ (리포에서 안 쓰는 다음 번호 — 12-16 승인 메모)
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr int WAIT_MS = 5000;
    constexpr int DB_WAIT_MS = 5000;

    // ── 설계값(정답지) ──
    constexpr uint16_t SNAKE = 5;                  // MonsterTable.csv 5 「뱀」
    constexpr int32_t SNAKE_HP = 60;
    constexpr int32_t SNAKE_ATTACK = 11;
    constexpr int64_t SNAKE_EXP = 80;              // 원본 기준(클래식 뱀 경험치 80)
    constexpr int32_t HIDE = 3;                    // 뱀 가죽(ItemTable.csv 3) — DropTable.csv 60% · 1개
    const std::string MONSTER_ROW = "5,뱀,60,11,0,4,80,m03a,,,0,,0.4";
    const std::string DROP_ROW = "3,5,60,1,1";
    const std::string SPAWN_ROW = "35,21,6,26,11,5,3,15";
    const std::vector<std::string> BOAR_ROWS = { "35,16,29,21,34,103,3,15", "35,28,12,33,17,103,3,15" };   // 맵 35 붉은 멧돼지 — 그대로여야 한다
    constexpr int SPAWN_COUNT = 3;                 // 출현 구역 count

    // ── 시험 캐릭터 ──
    constexpr int MAP = 35;
    constexpr int JOB = 2;                         // JobTable.csv 2 도적 · attackRange 5 — 고른 대상 번호로 친다(MSG_C2S_ATTACK.targetId)
    constexpr int LEVEL = 8;
    constexpr int64_t EXP0 = 2800;                 // LevelTable.csv 8레벨 시작 경험치 — 2800 + 80 = 2880 < 3600(9레벨)이라 레벨업 없음
    constexpr float START_X = 23, START_Y = 9;     // 새 구역 [21,26) × [6,11) 안의 열린 칸

    // ── 기다림 상한 ──
    constexpr int BORN_WAIT_MS = 10000;            // T8 — 들어간 뒤 이만큼 등장 엔트리를 모은다
    constexpr int CALM_MS = 5000;                  // T12 — 아무도 안 때리는 시간
    constexpr float CALM_RANGE = 6.0f;             // 시야 칸이 비면 AI 기본 6(MonsterAI.h SIGHT_RANGE) — 6칸 안을 봐야 그 결함이 걸린다
    constexpr int BITE_WAIT_MS = 5000;             // T11 — 공격을 멈추고 반격을 모으는 시간
    constexpr int KILL_WAIT_MS = 8000;             // T9 — 남은 체력 41 = 세 대(0.48초 쿨타임)
    constexpr int REGEN_WAIT_MS = 17000;           // T13 — 리젠 주기 15초(존이 생긴 때부터) + 한 틱 + 여유
    constexpr int HIT_WAIT_MS = 15000;             // T10 — 다가가며 첫 대를 맞히는 상한(상자 밖으로 나간 뱀이 돌아오기를 기다리는 몫 포함)
    constexpr int ATTACK_GAP_MS = 540;             // 공격 쿨타임 0.48초(12틱 · CombatSystem.cpp CanAttack) + 한 틱 반 — 안이면 서버가 말없이 버린다
    constexpr float REACH = 4.5f;                  // 사거리 5(몸 가장자리 사이) — 마지막으로 본 자리에서 그사이 움직인 몫을 남긴다

    // ── 드롭 표본(설계 3.4) ──
    //   N = 200 · p = 0.6 — 받는 띠 [86, 153] 밖으로 나갈 확률(헛실패) = 이항 양쪽 꼬리 합 7.2×10⁻⁷
    //   (node 로 Bin(200, 0.6) 의 k < 86 · k > 153 질량을 로그 감마로 더함 — 12-16 다시 계산해 같은 값). 공정이 세 번 돌려도 약 2×10⁻⁶
    //   결함이 띠 안에 들어 놓칠 확률: 90% 2×10⁻⁸ · 30% 7×10⁻⁵ · 6% 7×10⁻¹⁴ · 100% · 0% 는 0. 50% · 80% 는 못 가른다(0.98 · 0.13) — 정확한 값은 T5 글자가 본다
    //   150마리면 30% 결함을 0.6% 로 놓치고 200마리면 0.007% — 늘어나는 시간은 약 24초
    constexpr int DROP_KILLS = 200;
    constexpr int DROP_LO = 86;
    constexpr int DROP_HI = 153;
    constexpr int SUMMON_WAIT_MS = 3000;           // /summon 뒤 새 뱀이 이 안에 안 오면 단계를 멈춘다(구현 전 = 「없는 몬스터 번호」)
    constexpr int DROP_STAGE_MS = 240000;          // 200마리 계산 약 110초(0.54초 × 200 + 소환) — 두 배 남짓
    constexpr int SKIP_MS = 1500;                  // 헛친(사거리 밖 · 시체) 대상은 잠깐 안 고른다

    // 바깥 상자 — BlockTable 맵 35 줄로 그린 지도에서 다 열린 칸(설계 4.1). 줍기 때 걷는 길이 막힌 칸에 안 닿게 이 안의 더미를 먼저 고른다
    constexpr float BOX_X0 = 19, BOX_Y0 = 4, BOX_X1 = 27, BOX_Y1 = 11;

    constexpr uint8_t UP = 1, DOWN = 2, LEFT = 3, RIGHT = 4;   // Direction — Actor.h: UP = y-1

    struct Pos
    {
        float x = 0, y = 0;
    };

    float Dist(const Pos& a, const Pos& b)
    {
        return std::hypot(a.x - b.x, a.y - b.y);
    }

    bool InBox(const Pos& p)
    {
        return p.x >= BOX_X0 && p.x <= BOX_X1 && p.y >= BOX_Y0 && p.y <= BOX_Y1;
    }

    // 상자 안에서 p 에 가장 가까운 자리 — 상자 밖 뱀에게 다가갈 때 여기까지만 걷는다
    Pos ClampToBox(const Pos& p)
    {
        return { std::clamp(p.x, BOX_X0, BOX_X1), std::clamp(p.y, BOX_Y0, BOX_Y1) };
    }

    int64_t NowMs()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    std::string S(int64_t v)
    {
        return std::to_string(v);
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

    std::string Join(const std::vector<std::string>& v)
    {
        if (v.empty())
            return "없음";
        std::string out;
        for (const auto& s : v)
            out += (out.empty() ? "「" : " | 「") + s + "」";
        return out;
    }

    // ── 표 읽기 ──
    // 값 줄만 — # 주석 · 빈 줄 · 머리줄(첫 칸이 숫자가 아님 — GameDataCsv 와 같은 규칙)을 뺀다. 줄 끝 CR 은 뗀다(워킹트리 CRLF)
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

    // ── 봇이 본 세계 ──
    //   패킷을 하나씩 꺼내 여기에 반영한다(Pump). 단계마다 「여기부터」 표시(벡터 크기)를 잡고 그 뒤 것만 본다
    struct Mob
    {
        uint16_t defId = 0;
        Pos at;
    };

    struct World
    {
        int32_t me = 0;
        Pos meAt;
        std::map<int32_t, Mob> mobs;                          // 지금 보이는 몬스터(등장 엔트리로 더하고 죽음 · 지우기로 뺀다)
        std::map<int32_t, int64_t> snakeFirstSeen;            // 본 적 있는 뱀(5) 번호 → 처음 본 시각
        std::map<uint16_t, std::set<int32_t>> kinds;          // 본 몬스터 종류 → 번호들(멧돼지 포함)
        int monsterEntries = 0;                               // 받은 몬스터 등장 엔트리 수 — 「안 태어남」과 「엔트리를 못 받음」을 가른다
        bool summoned = false;                                // /summon 을 보냈나 — 그 전까지만 동시에 보인 뱀 수를 잰다(T13)
        size_t maxSnakesBeforeSummon = 0;
        std::vector<MSG_S2C_DAMAGE> damages;
        std::vector<int32_t> deaths;
        std::vector<int64_t> exps;                            // S2C_EXP.exp 받은 차례대로(입장 때 한 장 — PlayerPlacement.cpp SendExp)
        std::vector<MSG_S2C_ATTACK> swings;                   // 내 휘두름 — 대상 0 = 사거리 밖 · 시체 · 없음(CombatSystem.cpp PerformAttack 2-원거리)
        std::vector<MSG_S2C_GROUND_ITEM_CREATE> grounds;      // 받은 땅 아이템 생성 전부(같은 번호가 두 번 올 수 있다 — Protocol.h)
        std::map<int32_t, MSG_S2C_GROUND_ITEM_CREATE> onGround;   // 지금 땅에 있는 것(삭제로 뺀다)
        std::vector<MSG_S2C_GROUND_ITEM_DELETE> groundGone;
        std::vector<MSG_S2C_INVENTORY_SLOT> slots;
        std::vector<MSG_S2C_PICKUP_FAIL> pickupFails;
        std::vector<std::string> notes;                       // S2C_ERROR 글자(운영자 명령의 답)

        size_t VisibleSnakes() const
        {
            size_t n = 0;
            for (const auto& kv : mobs)
                n += kv.second.defId == SNAKE ? 1 : 0;
            return n;
        }
        size_t SnakesWithin(float range) const
        {
            size_t n = 0;
            for (const auto& kv : mobs)
                n += (kv.second.defId == SNAKE && Dist(kv.second.at, meAt) <= range) ? 1 : 0;
            return n;
        }
    };

    template <typename T>
    bool As(const Packet& p, T& out)
    {
        if (p.type != static_cast<MsgType>(T::TYPE) || p.bytes.size() != sizeof(T))
            return false;
        std::memcpy(&out, p.bytes.data(), sizeof(T));
        return true;
    }

    void Place(World& w, int32_t id, const Pos& at)
    {
        if (id == w.me)
            w.meAt = at;
        else if (const auto it = w.mobs.find(id); it != w.mobs.end())
            it->second.at = at;
    }

    void Apply(World& w, const Packet& p)
    {
        const int64_t now = NowMs();
        for (const CreatePlayerEntry& e : CreateEntries(p))
        {
            if (e.displayChar != DISPLAY_MONSTER)
                continue;
            ++w.monsterEntries;
            w.mobs[e.playerId] = { e.defId, { e.x, e.y } };
            w.kinds[e.defId].insert(e.playerId);
            if (e.defId == SNAKE)
            {
                w.snakeFirstSeen.emplace(e.playerId, now);
                if (!w.summoned)
                    w.maxSnakesBeforeSummon = std::max(w.maxSnakesBeforeSummon, w.VisibleSnakes());
            }
        }
        if (p.type == MSG_S2C_SECTOR_UPDATES::TYPE)
        {
            bool ok = false;
            for (const SectorUpdateEntry& e : SectorEntries(p, ok))   // 몬스터 위치는 이것으로 온다(RoomRewardTest 와 같음)
                Place(w, e.playerId, { DequantizePos(e.qx), DequantizePos(e.qy) });
            return;
        }
        if (p.type == MSG_S2C_DELETE_PLAYER_BATCH::TYPE)
        {
            bool ok = false;
            for (const DeletePlayerBatchEntry& e : CountedEntries<MSG_S2C_DELETE_PLAYER_BATCH, DeletePlayerBatchEntry>(p, ok))
                w.mobs.erase(e.playerId);
            return;
        }
        MSG_S2C_DELETE_PLAYER del{};
        MSG_S2C_SYNC_POSITION sync{};
        MSG_S2C_MOVE_START ms{};
        MSG_S2C_MOVE_STOP mst{};
        MSG_S2C_DEATH death{};
        MSG_S2C_DAMAGE dmg{};
        MSG_S2C_ATTACK swing{};
        MSG_S2C_EXP exp{};
        MSG_S2C_GROUND_ITEM_CREATE gc{};
        MSG_S2C_GROUND_ITEM_DELETE gd{};
        MSG_S2C_INVENTORY_SLOT slot{};
        MSG_S2C_PICKUP_FAIL pf{};
        MSG_S2C_ERROR note{};
        if (As(p, del))
            w.mobs.erase(del.playerId);
        else if (As(p, sync))
            Place(w, sync.playerId, { sync.x, sync.y });
        else if (As(p, ms))
            Place(w, ms.playerId, { ms.x, ms.y });
        else if (As(p, mst))
            Place(w, mst.playerId, { mst.x, mst.y });
        else if (As(p, death))
        {
            w.deaths.push_back(death.targetId);
            w.mobs.erase(death.targetId);
        }
        else if (As(p, dmg))
            w.damages.push_back(dmg);
        else if (As(p, swing))
        {
            if (swing.attackerId == w.me)
                w.swings.push_back(swing);
        }
        else if (As(p, exp))
            w.exps.push_back(exp.exp);
        else if (As(p, gc))
        {
            w.grounds.push_back(gc);
            w.onGround[gc.groundId] = gc;
        }
        else if (As(p, gd))
        {
            w.groundGone.push_back(gd);
            w.onGround.erase(gd.groundId);
        }
        else if (As(p, slot))
            w.slots.push_back(slot);
        else if (As(p, pf))
            w.pickupFails.push_back(pf);
        else if (As(p, note))
            w.notes.emplace_back(note.message, strnlen(note.message, sizeof(note.message)));
    }

    // 받은 패킷을 차례대로 세계에 반영한다 — ms 동안, 또는 done 이 참이 될 때까지(패킷 하나마다 본다)
    void Pump(Bot& bot, World& w, int ms, const std::function<bool()>& done = nullptr)
    {
        const int64_t until = NowMs() + ms;
        for (;;)
        {
            if (done && done())
                return;
            const int64_t left = until - NowMs();
            const auto p = bot.WaitAny(left > 0 ? static_cast<int>(std::min<int64_t>(left, 50)) : 0, [](const Packet&) { return true; });
            if (p)
            {
                Apply(w, *p);
                continue;
            }
            if (left <= 0 || bot.Closed())
                return;
        }
    }

    // 한 축을 걷는다 — 서버는 멈춤 좌표를 안 받으니 걸린 시간 × 속도가 결과(PickupTest.cpp 와 같은 꼴 · 틱 40ms 만큼 오차).
    //   걷는 동안 온 패킷은 대기열에 남아 뒤의 Pump 가 차례대로 반영한다
    void WalkAxis(Bot& bot, uint8_t dir, float dist, int32_t speed, Pos& me)
    {
        if (dist < 0.05f || speed <= 0)
            return;
        MSG_C2S_MOVE_START mv{};
        mv.direction = dir;
        mv.x = me.x;
        mv.y = me.y;
        bot.Send(mv, MsgType::C2S_MOVE_START);
        bot.WaitAny(static_cast<int>(dist / static_cast<float>(speed) * 1000.0f), [](const Packet&) { return false; });
        MSG_C2S_MOVE_STOP st{};
        st.direction = dir;
        st.x = me.x;
        st.y = me.y;
        bot.Send(st, MsgType::C2S_MOVE_STOP);
        bot.WaitAny(150, [](const Packet&) { return false; });
        if (dir == RIGHT) me.x += dist;
        if (dir == LEFT) me.x -= dist;
        if (dir == DOWN) me.y += dist;
        if (dir == UP) me.y -= dist;
    }

    void WalkTo(Bot& bot, World& w, const Pos& to, int32_t speed)
    {
        const float dx = to.x - w.meAt.x;
        const float dy = to.y - w.meAt.y;
        WalkAxis(bot, dx > 0 ? RIGHT : LEFT, std::fabs(dx), speed, w.meAt);
        WalkAxis(bot, dy > 0 ? DOWN : UP, std::fabs(dy), speed, w.meAt);
        Pump(bot, w, 100);
    }

    // 대상 쪽으로 큰 축만 2칸 앞까지 다가간다(RoomRewardTest.cpp 와 같은 꼴) — 움직이는 대상이라 한 번에 붙지 않아도 다음 시도에서 다시 본다
    void Approach(Bot& bot, World& w, const Pos& to, int32_t speed)
    {
        const float dx = to.x - w.meAt.x;
        const float dy = to.y - w.meAt.y;
        if (std::fabs(dy) >= std::fabs(dx))
            WalkAxis(bot, dy > 0 ? DOWN : UP, std::fabs(dy) - 2.0f, speed, w.meAt);
        else
            WalkAxis(bot, dx > 0 ? RIGHT : LEFT, std::fabs(dx) - 2.0f, speed, w.meAt);
        Pump(bot, w, 100);
    }

    // 다가가기 한 걸음 — 걷기는 상자 안 직선뿐이다(상자는 볼록하고 다 열린 칸이라 막힌 칸에 안 닿는다 · 설계 4.1).
    //   상자 안 뱀: 큰 축으로 2칸 앞까지(Approach). 상자 밖 뱀(굴 길 · 아래 넓은 칸 — MonsterAI.h 스폰 지점 귀환 없음):
    //   상자 안에서 그 뱀에 가장 가까운 자리까지 걷는다 — 거기서 사거리 안이면 부르는 쪽이 다음 바퀴에 친다.
    //   이미 그 자리에 서 있어 더 걸을 데가 없으면 거짓 — 부르는 쪽이 돌아오기를 기다린다
    bool StepToward(Bot& bot, World& w, const Pos& at, int32_t speed)
    {
        if (InBox(at))
        {
            Approach(bot, w, at, speed);
            return true;
        }
        const Pos spot = ClampToBox(at);
        if (Dist(w.meAt, spot) < 0.3f)
            return false;
        WalkTo(bot, w, spot, speed);
        return true;
    }

    // T10 대상 — 상자 안에서 사거리에 닿는 뱀(상자 안 가장 가까운 자리에서 REACH 안)을 먼저, 그 안에서 가까운 것.
    //   닿는 뱀이 없으면 그냥 가장 가까운 뱀(그쪽 상자 가장자리로 가서 기다린다).
    //   예전에는 거리만 보고, 고른 뱀이 상자 밖이면 다가가지 않고 기다리기만 해 15초 동안 한 대도 못 쳤다(12-16 결과 014503 · 015919 「시도 0번」).
    //   거리만 보면 가까운 상자 밖 뱀 때문에 상자 안 뱀을 두고 기다릴 수도 있어 닿는 뱀을 먼저 고른다(이 갈래가 그 두 판에서 일어났는지는 기록이 없어 모른다)
    std::optional<int32_t> PickSnake(const World& w)
    {
        std::optional<int32_t> best;
        bool bestReach = false;
        float bestD = 0;
        for (const auto& [id, m] : w.mobs)
        {
            if (m.defId != SNAKE)
                continue;
            const bool reach = Dist(ClampToBox(m.at), m.at) <= REACH;
            const float d = Dist(w.meAt, m.at);
            if (!best || (reach && !bestReach) || (reach == bestReach && d < bestD))
            {
                best = id;
                bestReach = reach;
                bestD = d;
            }
        }
        return best;
    }

    // 한 대 — 고른 대상에 공격을 보내고 결과를 기다린다. 쿨타임 안이면 서버가 말없이 버리므로 앞 공격에서 ATTACK_GAP_MS 를 띄운다
    enum class Hit
    {
        DAMAGE,   // 그 대상에게 피해가 들어감
        MISS,     // 대상 0 인 휘두름 — 사거리 밖 · 시체 · 없음
        SILENT,   // 아무 답 없음 — 쿨타임 안(버려짐)
    };
    struct HitResult
    {
        Hit kind = Hit::SILENT;
        MSG_S2C_DAMAGE dmg{};
    };

    HitResult Strike(Bot& bot, World& w, int32_t target, int64_t& lastAttackMs, int waitMs = 800)
    {
        const int64_t gap = lastAttackMs + ATTACK_GAP_MS - NowMs();
        if (gap > 0)
            Pump(bot, w, static_cast<int>(gap));
        const size_t dMark = w.damages.size(), sMark = w.swings.size();
        MSG_C2S_ATTACK atk{};
        atk.targetId = target;
        bot.Send(atk, MsgType::C2S_ATTACK);
        lastAttackMs = NowMs();
        HitResult r;
        Pump(bot, w, waitMs, [&] {
            for (size_t i = dMark; i < w.damages.size(); ++i)
                if (w.damages[i].attackerId == w.me && w.damages[i].targetId == target)
                {
                    r.kind = Hit::DAMAGE;
                    r.dmg = w.damages[i];
                    return true;
                }
            for (size_t i = sMark; i < w.swings.size(); ++i)
                if (w.swings[i].targetId != target)
                {
                    r.kind = Hit::MISS;
                    return true;
                }
            return false;
        });
        return r;
    }

    // 막타(내가 때려 남은 체력 0)를 친 몬스터 수 — mark 뒤의 피해만. Strike 의 답 기다림이 끝난 뒤 늦게 온 피해도 센다
    int KillsSince(const World& w, size_t mark)
    {
        std::set<int32_t> dead;
        for (size_t i = mark; i < w.damages.size(); ++i)
            if (w.damages[i].attackerId == w.me && w.damages[i].remainHp == 0)
                dead.insert(w.damages[i].targetId);
        return static_cast<int>(dead.size());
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
}

int main()
{
    Sandbox sb("kiln_cave_snake");
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevAdmin", 1);
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty(), "격리 폴더 준비 (개발용 입장 · 운영자 명령 켬)");

    // ── 1 표 대조 — 서버를 띄우기 전, 격리 사본 ──
    const auto dropRows = ValueRows(sb.ReadTable("DropTable.csv"));
    std::vector<std::string> drop5;
    for (const auto& row : dropRows)
        if (const auto c = Cells(row); c.size() > 1 && c[1] == "5")
            drop5.push_back(row);
    Check(drop5.size() == 1 && drop5[0] == DROP_ROW,
          "[T5] 드롭 표에 몬스터 5 줄은 「3,5,60,1,1」 하나 — 지금 " + Join(drop5) + " (값 줄 " + S(dropRows.size()) + "개 읽음)");

    const auto monsterRows = ValueRows(sb.ReadTable("MonsterTable.csv"));
    std::vector<std::string> monster5;
    for (const auto& row : monsterRows)
        if (Cells(row)[0] == "5")
            monster5.push_back(row);
    Check(monster5.size() == 1 && monster5[0] == MONSTER_ROW,
          "[T6] 몬스터 표 5 줄은 「5,뱀,60,11,0,4,80,m03a,,,0,,0.4」 — 지금 " + Join(monster5) + " (값 줄 " + S(monsterRows.size()) + "개 읽음)");

    const auto spawnRows = ValueRows(sb.ReadTable("SpawnRegion.csv"));
    std::vector<std::string> spawn5, map35Others;
    for (const auto& row : spawnRows)
    {
        const auto c = Cells(row);
        if (c.size() > 5 && c[5] == "5")
            spawn5.push_back(row);
        else if (c[0] == std::to_string(MAP))
            map35Others.push_back(row);
    }
    std::vector<std::string> boarsWant = BOAR_ROWS, boarsHave = map35Others;
    std::sort(boarsWant.begin(), boarsWant.end());
    std::sort(boarsHave.begin(), boarsHave.end());
    Check(spawn5.size() == 1 && spawn5[0] == SPAWN_ROW && boarsHave == boarsWant,
          "[T7] 출현 구역 표에 몬스터 5 줄은 「35,21,6,26,11,5,3,15」 하나 — 지금 " + Join(spawn5) +
          " · 맵 35 의 다른 줄 " + Join(map35Others) + " (기대 멧돼지 둘 그대로) (값 줄 " + S(spawnRows.size()) + "개 읽음)");

    // 내 공격 · 방어 — 격리 사본 LevelTable.csv 직업 2 · 8레벨 줄(level,requiredExp,maxHp,attackPower,defense,maxMp,job)
    int32_t myAttack = -1, myDefense = -1;
    for (const auto& row : ValueRows(sb.ReadTable("LevelTable.csv")))
        if (const auto c = Cells(row); c.size() >= 7 && c[0] == std::to_string(LEVEL) && c[6] == std::to_string(JOB))
        {
            myAttack = std::atoi(c[3].c_str());
            myDefense = std::atoi(c[4].c_str());
        }
    Check(myAttack > 0 && myDefense >= 0, "전제 — LevelTable.csv 직업 2 · 8레벨 줄에서 내 공격 " + S(myAttack) + " · 방어 " + S(myDefense) + " 를 읽음");

    // ── 2 들어가기 ──
    Db db;
    const int64_t id = TestCharacterId(TEST_NO, 1);
    const std::string me = std::to_string(id);
    std::string err;
    const bool seeded = db.Exec(GAME_DB,
        "DELETE FROM inventory WHERE character_id=" + me + ";\n"
        "DELETE FROM characters WHERE character_id=" + me + ";\n"
        "INSERT INTO characters (character_id, x, y, map_id, level, exp, job, money) VALUES "
        "(" + me + "," + S(static_cast<int>(START_X)) + "," + S(static_cast<int>(START_Y)) + "," + S(MAP) + "," + S(LEVEL) + "," + S(EXP0) + "," + S(JOB) + ",0);\n",
        &err);
    Check(seeded, "시험 캐릭터 심기 — 도적 8레벨 · 맵 35 (23,9) · 경험치 2800 · 빈 가방 · 돈 0 " + err);

    ServerSet set(sb);
    const int port = sb.P().zone;
    const int mon = sb.P().zoneMon;
    const bool started = seeded && set.Start(ZONE, mon, 30000);
    Check(started, "존 서버 기동");

    Bot bot;
    World w;
    std::optional<MSG_S2C_CREATE_MY_PLAYER> mine;
    if (started && bot.Connect(port) && bot.EnterDev(id))
        mine = bot.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS);
    const bool in = mine.has_value();
    int32_t walkSpeed = 0;
    if (in)
    {
        w.me = mine->playerId;
        w.meAt = { mine->x, mine->y };
        walkSpeed = mine->speed;   // 강한 몸을 끈 뒤의 속도 — 입장 때 값
    }
    Check(in && Dist(w.meAt, { START_X, START_Y }) <= 1.0f,
          "입장 — 선 자리 " + (in ? F(w.meAt.x) + "," + F(w.meAt.y) : std::string("-")) + " (심은 자리 23,9 · 1칸 안)");

    // ── 3 저절로 태어남 (T8) ──
    //   T12 의 「아무도 안 때린 시간」은 여기서부터 잰다 — 갓 태어난 뱀이 구역(내 둘레 4칸 안)에 있는 때를 놓치지 않게.
    //   뒤의 5초만 재면 뱀이 굴 끝 방 밖으로 돌아다녀 6칸 안이 비기 쉽다고 봤다(5초만 잰 판의 「최대 1마리」는 지난 실행의 기록 · 다시 안 잼).
    //   15초로 잰 판(12-16 표 세 줄을 잠시 넣고 돌림): 6칸 안 최대 3마리 · 나를 맞힌 피해 0
    size_t calmNear = 0;
    const size_t calmMark = w.damages.size();
    auto watchCalm = [&] {
        calmNear = std::max(calmNear, w.SnakesWithin(CALM_RANGE));
        return false;
    };
    if (in)
        Pump(bot, w, BORN_WAIT_MS, watchCalm);
    const size_t born = w.snakeFirstSeen.size();
    std::string kindsNote;
    for (const auto& [def, ids] : w.kinds)
        kindsNote += (kindsNote.empty() ? "" : " · ") + S(def) + "×" + S(static_cast<int64_t>(ids.size()));
    Check(in && born >= 1 && born <= SPAWN_COUNT && w.monsterEntries >= 1,
          "[T8] 맵 35 에서 뱀(5)이 저절로 태어남 — 들어간 뒤 10초 동안 본 뱀 " + S(static_cast<int64_t>(born)) + "마리 (기대 1~3) · 받은 몬스터 엔트리 " +
          S(w.monsterEntries) + " (종류×번호 수: " + (kindsNote.empty() ? std::string("없음") : kindsNote) + ")");

    // ── 4 먼저 안 덤빔 (T12) — 아무도 안 때린 채 5초를 더 보낸다(들어간 때부터 합쳐 15초) ──
    const bool calmWaited = in && w.VisibleSnakes() > 0;
    if (calmWaited)
        Pump(bot, w, CALM_MS, watchCalm);
    int calmHits = 0;
    for (size_t i = calmMark; i < w.damages.size(); ++i)
        calmHits += w.damages[i].targetId == w.me ? 1 : 0;
    Check(calmNear >= 1 && calmHits == 0,
          "[T12] 먼저 안 덤빔 — 들어간 뒤 아무도 안 때린 " + S((BORN_WAIT_MS + (calmWaited ? CALM_MS : 0)) / 1000) + "초 동안 6칸 안 뱀 최대 " +
          S(static_cast<int64_t>(calmNear)) + "마리 (기대 1 이상) · 나를 맞힌 피해 " + S(calmHits) + "번 (기대 0)" +
          (calmWaited ? "" : " — 보이는 뱀이 없어 5초를 더 안 기다림"));

    // ── 5 맞고 물기 (T10 · T11) ──
    int64_t lastAttack = 0;
    std::optional<int32_t> victim;
    std::optional<MSG_S2C_DAMAGE> firstHit;
    const size_t biteMark = w.damages.size();
    int tries = 0;
    int walksIn = 0, walksEdge = 0, edgeWaits = 0, strikes = 0;   // 지나간 양 — 아래 한 줄로 찍는다(칸 글자는 그대로)
    std::string hitEnd = in ? "" : "입장 못 함";
    if (in)
    {
        const int64_t until = NowMs() + HIT_WAIT_MS;
        while (!firstHit && NowMs() < until && w.VisibleSnakes() > 0)
        {
            Pump(bot, w, 30);
            const auto t = PickSnake(w);
            if (!t)
                break;
            const Pos at = w.mobs[*t].at;
            if (Dist(w.meAt, at) > REACH)
            {
                // 다가가기는 상자 안 직선 걷기만(StepToward) — 상자 밖 뱀이면 상자 안에서 그 뱀에 가장 가까운 자리까지 가서,
                //   다음 바퀴에 사거리 안이면 친다. 이미 그 자리인데 닿지 않으면(뱀이 상자에서 REACH 넘게 떨어짐) 돌아오기를 기다린다
                const bool wasInBox = InBox(at);
                if (StepToward(bot, w, at, walkSpeed))
                {
                    ++tries;
                    ++(wasInBox ? walksIn : walksEdge);
                }
                else
                {
                    ++edgeWaits;
                    Pump(bot, w, 500);
                }
                continue;
            }
            ++tries;
            ++strikes;
            const HitResult r = Strike(bot, w, *t, lastAttack);
            if (r.kind == Hit::DAMAGE)
            {
                victim = *t;
                firstHit = r.dmg;
            }
        }
        hitEnd = firstHit ? "첫 대 맞힘" : w.VisibleSnakes() == 0 ? "보이는 뱀 없음" : "상한 " + S(HIT_WAIT_MS / 1000) + "초";
    }
    std::printf("  T10 다가가기 — 상자 안 뱀 쪽 %d번 · 상자 밖 뱀 쪽 상자 가장자리까지 %d번 · 가장자리에서 닿지 않아 기다림 %d번 · 친 횟수 %d번 · 끝: %s · 내 자리 %s,%s\n",
                walksIn, walksEdge, edgeWaits, strikes, hitEnd.c_str(), F(w.meAt.x).c_str(), F(w.meAt.y).c_str());
    Check(firstHit && myAttack > 0 && firstHit->damage == myAttack && firstHit->damage + firstHit->remainHp == SNAKE_HP,
          "[T10] 체력 60 · 방어 0 — 처음 맞은 뱀의 첫 피해 " + (firstHit ? S(firstHit->damage) : std::string("-")) + " (기대 = 내 공격 " + S(myAttack) +
          ") · 피해 + 남은 체력 " + (firstHit ? S(firstHit->damage + firstHit->remainHp) : std::string("-")) + " (기대 60) · 시도 " + S(tries) + "번");

    std::vector<int32_t> bites;
    if (victim)
    {
        Pump(bot, w, BITE_WAIT_MS);
        for (size_t i = biteMark; i < w.damages.size(); ++i)
            if (w.damages[i].targetId == w.me && w.damages[i].attackerId == *victim)
                bites.push_back(w.damages[i].damage);
    }
    const int32_t wantBite = myDefense >= 0 ? std::max(1, SNAKE_ATTACK - myDefense) : -1;
    std::string biteNote;
    bool bitesEqual = !bites.empty();
    for (const int32_t b : bites)
    {
        biteNote += (biteNote.empty() ? "" : ",") + S(b);
        bitesEqual = bitesEqual && b == wantBite;
    }
    Check(bites.size() >= 2 && bitesEqual,
          "[T11] 무는 피해 = 공격 11 − 내 방어 — 그 뱀이 나를 문 횟수 " + S(static_cast<int64_t>(bites.size())) + " (기대 2 이상) · 피해 " +
          (biteNote.empty() ? std::string("없음") : biteNote) + " (기대 매번 " + S(wantBite) + " = 11 − 방어 " + S(myDefense) + ")");

    // ── 6 경험치 (T9) ──
    const int64_t expBefore = w.exps.empty() ? -1 : w.exps.back();
    const size_t expMark = w.exps.size();
    bool killed = false;
    int64_t tKill = 0;
    if (victim)
    {
        const int64_t until = NowMs() + KILL_WAIT_MS;
        while (!killed && NowMs() < until && w.mobs.count(*victim))
        {
            // 다가가기 — T10 과 같은 갈래(상자 안 직선 걷기만). 예전에는 상자를 안 보고 Approach 해 상자 밖 굴 길로 걸어 나갈 수 있었다
            const Pos at = w.mobs[*victim].at;
            if (Dist(w.meAt, at) > REACH)
            {
                if (!StepToward(bot, w, at, walkSpeed))
                    Pump(bot, w, 300);
                continue;
            }
            const HitResult r = Strike(bot, w, *victim, lastAttack);
            if (r.kind == Hit::DAMAGE && r.dmg.remainHp == 0)
            {
                killed = true;
                tKill = NowMs();
            }
        }
    }
    if (killed)
        Pump(bot, w, 2000, [&] { return w.exps.size() > expMark; });
    const int64_t expAfter = w.exps.size() > expMark ? w.exps[expMark] : -1;
    Check(killed && expBefore >= 0 && expAfter - expBefore == SNAKE_EXP,
          "[T9] 잡으면 경험치 80 — " + std::string(killed ? "잡음" : "못 잡음") + " · 경험치 " + S(expBefore) + " → " + S(expAfter) +
          " (차이 " + (expAfter >= 0 && expBefore >= 0 ? S(expAfter - expBefore) : std::string("-")) + " · 기대 80)");

    // ── 7 다시 태어남 (T13) ──
    int64_t rebornMs = -1;
    auto reborn = [&] {
        for (const auto& [sid, seenAt] : w.snakeFirstSeen)
            if (seenAt >= tKill)
            {
                rebornMs = seenAt - tKill;
                return true;
            }
        return false;
    };
    if (killed)
        Pump(bot, w, static_cast<int>(std::max<int64_t>(0, tKill + REGEN_WAIT_MS - NowMs())), reborn);
    const bool back = killed && reborn();
    Check(back && w.maxSnakesBeforeSummon <= SPAWN_COUNT,
          "[T13] 잡힌 뒤 17초 안에 다시 태어남 — 처음 보는 번호의 뱀 " + (back ? S(rebornMs) + "ms 뒤" : std::string("못 봄")) +
          " · 소환 전 동시에 보인 뱀 최대 " + S(static_cast<int64_t>(w.maxSnakesBeforeSummon)) + "마리 (기대 3 이하)");

    // ── 8 드롭 표본 (T1 · T2 · T3) ──
    const bool admin = in && bot.BecomeAdmin(WAIT_MS, true);
    Check(admin, "드롭 표본 전제 — 운영자 + 강한 몸 (공격 3000 · 한 대에 쓰러뜨림 · Player.h GM_ATTACK)");
    const double rolls0 = set.Metric(mon, "mmo_drop_rolls_total");
    const double deaths0 = set.Metric(mon, "mmo_monster_deaths_total");
    const double dropped0 = set.Metric(mon, "mmo_ground_items_dropped_total");
    Pump(bot, w, 100);
    const size_t groundMark = w.grounds.size(), killMark = w.damages.size(), noteMark = w.notes.size();
    int kills = 0, summons = 0, misses = 0, silent = 0;
    std::string stopNote;
    const int64_t stageStart = NowMs();
    if (admin)
    {
        std::map<int32_t, int64_t> skipUntil;
        bool waitingSummon = false;
        int64_t summonAt = 0;
        while (kills < DROP_KILLS)
        {
            if (NowMs() - stageStart >= DROP_STAGE_MS)
            {
                stopNote = "시간 상한 " + S(DROP_STAGE_MS / 1000) + "초";
                break;
            }
            if (bot.Closed())
            {
                stopNote = "연결 끊김";
                break;
            }
            Pump(bot, w, 20);
            kills = KillsSince(w, killMark);
            if (kills >= DROP_KILLS)
                break;
            const int64_t now = NowMs();
            std::optional<int32_t> best;
            float bestD = 0;
            for (const auto& [mid, m] : w.mobs)
            {
                if (m.defId != SNAKE)
                    continue;
                if (const auto s = skipUntil.find(mid); s != skipUntil.end() && s->second > now)
                    continue;
                const float d = Dist(w.meAt, m.at);
                if (d <= REACH && (!best || d < bestD))
                {
                    best = mid;
                    bestD = d;
                }
            }
            if (!best)
            {
                if (waitingSummon)
                {
                    bool fresh = false;
                    for (const auto& kv : w.snakeFirstSeen)
                        fresh = fresh || kv.second >= summonAt;
                    if (fresh)
                        waitingSummon = false;   // 새로 왔는데 사거리 밖 — 다음 바퀴에 다시 부른다
                    else if (now - summonAt >= SUMMON_WAIT_MS)
                    {
                        stopNote = "/summon 5 20 뒤 " + S(SUMMON_WAIT_MS / 1000) + "초 안에 새 뱀이 안 옴";
                        break;
                    }
                    continue;
                }
                w.summoned = true;
                bot.Chat(u"/summon 5 20");   // 한 번에 상한 20(MonsterManager.h MAX_SUMMON_PER_REQUEST) · 내 둘레 3칸 안
                ++summons;
                waitingSummon = true;
                summonAt = NowMs();
                continue;
            }
            const HitResult r = Strike(bot, w, *best, lastAttack);
            if (r.kind == Hit::MISS)
            {
                ++misses;
                skipUntil[*best] = NowMs() + SKIP_MS;
            }
            else if (r.kind == Hit::SILENT)
            {
                ++silent;
                Pump(bot, w, 300);   // 늦게 온 피해가 있으면 다음 대 전에 센다 — 200 을 넘겨 치지 않게
            }
            kills = KillsSince(w, killMark);
        }
        Pump(bot, w, 1500);   // 마지막 처치의 드롭 · 지표가 다 나오게
        kills = KillsSince(w, killMark);
    }
    std::string summonReply;
    for (size_t i = noteMark; i < w.notes.size(); ++i)
        if (w.notes[i].find("GM") != 0)
            summonReply = w.notes[i];
    std::printf("  드롭 표본 — 잡음 %d · 소환 %d번 · 헛침 %d · 답 없음 %d · %.1f초%s%s\n", kills, summons, misses, silent,
                static_cast<double>(NowMs() - stageStart) / 1000.0, stopNote.empty() ? "" : (" · 멈춤: " + stopNote).c_str(),
                summonReply.empty() ? "" : (" · 마지막 운영자 답: " + summonReply).c_str());
    const double rolls1 = set.Metric(mon, "mmo_drop_rolls_total");
    const double deaths1 = set.Metric(mon, "mmo_monster_deaths_total");
    const double dropped1 = set.Metric(mon, "mmo_ground_items_dropped_total");

    std::map<int32_t, MSG_S2C_GROUND_ITEM_CREATE> drops;   // groundId → 첫 장(같은 번호가 두 번 올 수 있다)
    for (size_t i = groundMark; i < w.grounds.size(); ++i)
        if (w.grounds[i].reason == static_cast<uint8_t>(GroundItemAppear::DROP))
            drops.emplace(w.grounds[i].groundId, w.grounds[i]);
    int hides = 0, others = 0;
    std::map<std::string, int> otherKinds;
    for (const auto& kv : drops)
    {
        if (kv.second.itemId == HIDE && kv.second.count == 1)
            ++hides;
        else
        {
            ++others;
            ++otherKinds["아이템 " + S(kv.second.itemId) + "×" + S(kv.second.count)];
        }
    }
    std::string otherNote;
    for (const auto& [k, n] : otherKinds)
        otherNote += (otherNote.empty() ? " (" : " · ") + k + " " + S(n) + "더미";
    if (!otherNote.empty())
        otherNote += ")";
    const int piles = static_cast<int>(drops.size());
    Check(kills == DROP_KILLS && piles >= 1 && others == 0,
          "[T1] 떨어진 것은 뱀 가죽(3) 1개짜리뿐 — 잡음 " + S(kills) + " (기대 200) · 본 DROP 더미 " + S(piles) + " (기대 1 이상) · 그 밖 더미 " + S(others) +
          otherNote + " (기대 0)" + (stopNote.empty() ? "" : " · 멈춤: " + stopNote) + (summonReply.empty() ? "" : " · 운영자 답: " + summonReply));

    const bool metricsRead = rolls0 >= 0 && deaths0 >= 0 && dropped0 >= 0 && rolls1 >= 0 && deaths1 >= 0 && dropped1 >= 0;
    const int64_t rollsD = static_cast<int64_t>(rolls1 - rolls0), deathsD = static_cast<int64_t>(deaths1 - deaths0), droppedD = static_cast<int64_t>(dropped1 - dropped0);
    Check(metricsRead && kills == DROP_KILLS && rollsD == kills && deathsD == kills && droppedD == piles,
          "[T2] 잡은 수 · 떨어진 더미가 서버 지표와 같음 — 굴림 " + S(rollsD) + " · 몬스터 죽음 " + S(deathsD) + " (기대 둘 다 잡음 " + S(kills) + " = 200) · 땅 더미 " +
          S(droppedD) + " (기대 = 봇이 본 DROP 더미 " + S(piles) + ")" + (metricsRead ? "" : " · 지표 여섯 중 못 읽은 것 있음(-1)"));

    Check(kills == DROP_KILLS && hides >= DROP_LO && hides <= DROP_HI,
          "[T3] 뱀 가죽 떨어진 횟수가 받는 띠 안 — " + S(kills) + "마리 중 " + S(hides) + "번 (기대 200마리 중 " + S(DROP_LO) + "~" + S(DROP_HI) +
          " · Bin(200, 0.6) 양쪽 꼬리 7.2×10⁻⁷ 밖)");

    // ── 9 줍기 · DB (T4) ──
    const bool walkSlow = admin && bot.ToggleStrongBody(WAIT_MS, false);
    Pump(bot, w, 200);
    int hidesOnGround = 0;
    for (const auto& kv : w.onGround)
        hidesOnGround += kv.second.itemId == HIDE ? 1 : 0;
    std::optional<MSG_S2C_GROUND_ITEM_DELETE> gone;
    std::optional<MSG_S2C_INVENTORY_SLOT> slot;
    std::string pickNote;
    for (int i = 0; i < 3 && in && !(gone && slot); ++i)
    {
        // 바깥 상자(다 열린 칸) 안의 가장 가까운 가죽 더미 — 없으면 아무 데나 가장 가까운 것
        std::optional<MSG_S2C_GROUND_ITEM_CREATE> pile;
        bool pileInBox = false;
        for (const auto& [gid, g] : w.onGround)
        {
            if (g.itemId != HIDE)
                continue;
            const bool inBox = InBox({ g.x, g.y });
            if (!pile || (inBox && !pileInBox) || (inBox == pileInBox && Dist(w.meAt, { g.x, g.y }) < Dist(w.meAt, { pile->x, pile->y })))
            {
                pile = g;
                pileInBox = inBox;
            }
        }
        if (!pile)
            break;
        if (Dist(w.meAt, { pile->x, pile->y }) > 1.0f)
            WalkTo(bot, w, { pile->x, pile->y }, walkSpeed);
        const size_t gMark = w.groundGone.size(), sMark = w.slots.size(), fMark = w.pickupFails.size();
        bot.Send(MSG_C2S_PICKUP{});
        Pump(bot, w, WAIT_MS, [&] {
            for (size_t k = gMark; k < w.groundGone.size(); ++k)
                if (w.groundGone[k].pickerId == w.me && w.groundGone[k].reason == static_cast<uint8_t>(GroundItemGone::PICKED))
                    gone = w.groundGone[k];
            for (size_t k = sMark; k < w.slots.size(); ++k)
                if (w.slots[k].itemId == HIDE)
                    slot = w.slots[k];
            return (gone && slot) || w.pickupFails.size() > fMark;
        });
        if (w.pickupFails.size() > fMark)
            pickNote += " · 줍기 거절 사유 " + S(w.pickupFails[fMark].reason);
    }
    const std::string hideSql = "SELECT COALESCE(SUM(count),0) FROM inventory WHERE item_id=" + S(HIDE) + " AND character_id=" + me + ";";
    int64_t dbHide = -1;
    const bool saved = gone && slot && WaitDb([&] {
        dbHide = DbInt(db, hideSql);
        return dbHide == 1;
    }, DB_WAIT_MS);
    if (!saved)
        dbHide = DbInt(db, hideSql);
    Check(walkSlow && gone && slot && slot->count == 1 && saved,
          "[T4] 떨어진 뱀 가죽을 주우면 가방 · DB 에 1 — 땅에서 사라짐(PICKED · 주운 사람 나) " + std::string(gone ? "봄" : "못 봄") + " · 가방 칸 뱀 가죽 " +
          (slot ? S(slot->count) : std::string("-")) + " (기대 1) · DB 뱀 가죽 " + S(dbHide) + " (기대 1) · 줍기 전 땅의 가죽 더미 " + S(hidesOnGround) +
          (walkSlow ? "" : " · 강한 몸을 못 끔") + pickNote);

    // ── 위생 ──
    Check(set.MetricSum(mon, "mmo_db_failed_total") == 0, "DB 저장 실패 0");
    Check(bot.SizeMismatch() == 0, "크기가 어긋난 패킷 0 " + bot.MismatchNote());
    Check(set.Alive(ZONE), "서버가 끝까지 살아 있음");

    const int rc = TestHelp::Finish("bot_kiln_cave_snake");
    if (rc != 0)
    {
        std::printf("--- 존 로그 끝\n%s\n", Tail(set.Log(ZONE)).c_str());
        sb.Keep();
    }
    return rc;
}
