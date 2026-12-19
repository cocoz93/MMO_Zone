// 봇 테스트 — 검사 이동기 「배후 이동」(스킬 9 · 새 효과 move): 고른 대상의 뒤 칸으로 순간 이동 (12-16 · 설계 「검사 이동기 배후 이동」 7절). 주변 회귀(이름표 bot)
//   칸 머리의 [T번호] = 설계 시험 목록 번호. 앞 칸이 실패해도 번호 칸은 건너뛰지 않고 「앞 단계 실패로 못 봄」을 붙여 [FAIL] 로 찍는다
//   구현 전 서버에서도 끝줄 「== bot_skill_blink n/m」까지 간다 — 표에 9번 줄이 없어 시전은 늘 SKILL_FAIL BAD_SKILL(0) · 둘째 판은 건너뛴다
//   격리 사본에만 맵 5 「시험 마당」 줄을 덧붙인다(BlockTable 18 · SpawnRegion 5 — 설계 7-2). 원본 Run/bin 은 그대로
//     복도 A (28~37, 86) 멧돼지 · 우리 B (41,90) 멧돼지 · 우리 S (30,92) 황구렁이 · 복도 C (30~43, 94) 황구렁이 · 우리 E (99,66) 멧돼지
//   첫 판(표 그대로 + 마당) · 봇 여섯 W1 · O · W2 · W3 · W4 · W7 : T1 → T2 → T3 → T4 → T11 → T5 → T10 → T7 → T8 → T6 → T9 → T5 반대쪽
//     (설계 7-5 는 T6 이 T9 뒤 — 앞으로 옮긴 까닭은 T6 칸 위 주석)
//   둘째 판(9번 줄 castMs 400) · 봇 둘 W5 · W6 : T14 → T13 → T12
//   셋째 판(9번 줄을 하나씩 틀린 사본 셋) : T15 — 기동 거부와 그 문구
//   끝 : T16 — 크기 어긋남 0 · 판마다 존 생존 · DB 저장 실패 0
//   와이어 사유 BLOCKED(8)는 구현 단계가 Protocol.h 에 이름을 넣는다 — 그 전에도 빌드되게 숫자로 쓴다(설계 7-1)
//   값은 격리 사본 표에서 읽는다(설계 7-1) — SkillTable 9번 줄의 power · area · costMp · cooldownMs, MonsterTable 101 · 114 몸 반지름(빈 칸 = 0).
//     9번 줄이 없으면(구현 전) 기다림 창만 설계값(power 1 · area 6 · costMp 10 · cooldownMs 8000)으로 잡는다 — 그 판의 시전은 어차피 거절된다
//   몬스터 자리는 멈춤(state 0) 소식만 기대값에 쓴다 — 걷는 몬스터는 자리를 띄엄띄엄 보낸다(CSightBroadcaster::TickPeriodicSync).
//     보내기 바로 앞에서 그 봇이 받은 것을 다 반영한다(WaitStopped) — 서버의 지난 틱 끝이 「멈춤」이면 스킬을 처리하는 틱까지 많아야 한 틱 걷는다(오차 0.3 의 전제)
//   설계와 다르게 한 것 셋(12-16 테스트 단계 — 설계대로면 서버가 안 뜨거나 구현 뒤에도 헛실패한다):
//     ① 출현 줄을 반열린 구간으로 — 설계는 한 칸을 「5,33,86,33,86」로 적었는데 SpawnRegion 은 [x0, x1) × [y0, y1) 이라(SpawnRegionTable.cpp ⑵
//        「0 ≤ x0 < x1」) 기동을 거부한다. 같은 칸을 「5,33,86,34,87」로 적는다
//     ② 우리 E 를 (99,66) 멧돼지 → (97,66) 황구렁이로 — 출현 구역의 오른쪽 끝은 폭 − 1(= 99)까지라 x 99 칸에 구역을 못 둔다.
//        황구렁이(몸 반지름 2.01)는 (97,66) 칸 안 어디에 서도 갈 자리 x = 몬스터 x + 3.01 ≥ 100.02 라 설계의 뜻(「늘 맵 밖」)이 그대로다. 사방을 막고 W3 는 (95.5, 66.5)
//     ③ 대상 지정 기술의 사거리(몸 가장자리 사이 ≤ area · SkillTable.h IsInAround)를 기다림 조건에 겹친다(InReach) — 설계 T5 창 x 29.6~36.9 의
//        위쪽(34.5 넘게)은 W1(28.5)에서 사거리 6 밖이라 구현 뒤에도 OUT_OF_RANGE 로 헛실패한다
//   멈춤 두 가지 — 벽에 막힌 멈춤은 다음 틱에 다시 걷고(CMonsterManager::OnBlockedByWall → 판단 바로), 배회를 마친 멈춤(IDLE)은 1~3초 선다(MonsterAI.h IDLE_MIN_FRAMES).
//     T5 · T9 는 아무 멈춤이나 쓴다 — 보내자마자 처리되니 많아야 한 틱 걷는다(오차 0.3 안). 오래 선 멈춤(본 지 0.9초 넘게)은 곧 걸을 수 있어 뺀다.
//     T12 는 외우는 400ms 동안 안 걸어야 해서 배회를 마친 멈춤의 앞쪽(본 지 0.12~0.5초)만 쓴다.
//     T13 첫 시전도 배회를 마친 멈춤의 앞쪽만 쓴다 — 끊고 약 0.85초 뒤의 다시 쓰기 때 멧돼지가 그 자리에 아직 서 있게(멈춤 1~3초 · MonsterAI.h IDLE_MIN_FRAMES)
//   12-16 돌려보냄 반영(시험 흔들림 · 놓친 변이):
//     T10 — 평타를 SYNC 를 받은 그 자리(W1 을 비우는 Drain 안 · Agent::onPacket)에서 먼저 보낸다. 예전엔 모든 봇 소켓을 한 바퀴 비운 뒤에 보내
//           8~63ms 가 걸렸다(소켓마다 1ms select — Windows 는 타이머 눈금 15.6ms 로 깬다). 두 시각 다 봇 쪽 시계라 서버 몫은 끼지 않는다
//     T13 — 다시 쓰기는 시작 검사를 지날 자리일 때만 보낸다(못 갖추면 쿨타임이 끝나기 1초 전까지 다시 기다리고, 그래도 못 갖추면 안 보내고 「전제 못 갖춤」).
//           예전엔 3초 기다림이 실패해도 보내 OUT_OF_RANGE 를 받았다(3판 중 2판)
//     [T5] 반대쪽 — 대상 동쪽에서 쓰면 서쪽 뒤로. 위 칸은 모두 대상 서쪽에서 써서 「방향을 늘 오른쪽으로」 바꾼 변이(SkillTable.h BehindTarget)가 통과했다
//     T15 — 기동 거부가 SkillTable 오류 하나 때문인지도 본다(다른 표 오류 줄 0). 그 줄의 거부를 통과로 바꾼 변이(SkillTable.cpp)는 표를 반만 읽고 「성공」해
//           뒤 표(MonsterSkillTable)가 없는 스킬 번호로 대신 거부했는데, 문구는 이미 찍혀 있어 통과했다
//     고친 뒤 10판에서 새로 드러난 둘 —
//     T6 — T9 앞으로 옮김(설계 7-5 는 T9 뒤). W1 이 T10 에서 친 멧돼지에게 되맞아 쓰러지면 마을로 옮겨져 T6 이 마을 자리를 읽는다(T6 칸 위 주석)
//     T12 — 외운 시간을 USE_SKILL 을 보낸 시각부터 잰다(설계는 SKILL_CAST 를 받은 시각부터). 서버 Nagle 로 시전 방송이 늦게 와 짧게 잡혔다(T12 칸 안 주석)
//   기다림 상한 — 12-16 파일럿(첫 판 마당을 60초 지켜봄): 복도 A 멧돼지 멈춤 50번 · 그중 0.12초 넘게 선 것 16번 · 그중 x 29.6~34.2 안 8번 · x 31.5~33.5 안 2번,
//     복도 C 황구렁이 멈춤 30번 · 0.12초 넘게 17번 · 그중 x 33~38 안 5번. 같은 날 구현 전 판 셋 중 하나는 T5 가 20초 동안 쓸 멈춤을 못 만났다
//     (멈춤 9번 · x 29.6~36.9 안 3번 — 모두 사거리 끝 34.2 너머). 그래서 T5 · T9 는 60초(설계 T5 는 20초) · T12 · T13 은 판을 모두 합쳐 150초(T13 은 12-16 돌려보냄 뒤 — 아래 T13_WAIT_MS)
//     (설계 창 x 31.5~33.5 에 배회를 마친 멈춤이 1분에 두세 번)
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
#include <string>
#include <vector>

#include "Bot.h"
#include "Db.h"
#include "ServerSet.h"

using namespace BotTest;
using TestHelp::Check;

namespace
{
    constexpr int TEST_NO = 17;                    // 캐릭터 번호 대역 900,000,017,000 ~ (리포에서 안 쓰는 다음 번호 — 12-16 돌려보냄 메모. 설계가 고른 15 · 16 은 bot_kiln_cave_snake · bot_map36 이 쓴다)
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr const char* ZONE = "MMOServer.exe";

    // ── 와이어 ──
    constexpr uint16_t SKILL = 9;
    constexpr uint8_t WIRE_SKILL_FAIL_BLOCKED = 8;   // 구현 전엔 Protocol.h 에 이름이 없어 숫자로
    constexpr uint8_t FAIL_COOLDOWN = static_cast<uint8_t>(SkillFail::COOLDOWN);
    constexpr uint8_t FAIL_NO_TARGET = static_cast<uint8_t>(SkillFail::NO_TARGET);
    constexpr uint8_t FAIL_OUT_OF_RANGE = static_cast<uint8_t>(SkillFail::OUT_OF_RANGE);
    constexpr uint8_t CANCEL_MOVE = static_cast<uint8_t>(SkillCancel::MOVE);   // 0
    constexpr uint8_t UP = 1, DOWN = 2, LEFT = 3, RIGHT = 4;                     // Direction — Actor.h: UP = y-1
    constexpr uint8_t STATE_IDLE = 0;                                            // MoveState — 멈춤

    // ── 설계값 ──
    constexpr int32_t MAP = 5;
    constexpr int32_t JOB = 1;                     // 근접 직업 1 — 9번 줄이 임시로 붙는 직업(설계 1-5)
    const std::string DESIGN_ROW9 = "9,배후 이동,target,move,0,1,8000,10,6,player,1";
    constexpr int DESIGN_POWER = 1, DESIGN_AREA = 6, DESIGN_COST_MP = 10, DESIGN_COOLDOWN_MS = 8000;
    constexpr int CAST_MS_ROUND2 = 400;            // 둘째 판 — 9번 줄 castMs(10틱)

    // ── 시험 마당(설계 7-2) — 격리 사본에만 덧붙인다 ──
    const std::vector<std::string> ARENA_BLOCKS = {
        "5,27,85,38,85,bottest_a", "5,27,87,38,87,bottest_a", "5,27,86,27,86,bottest_a", "5,38,86,38,86,bottest_a",
        "5,41,89,41,89,bottest_b", "5,41,91,41,91,bottest_b", "5,40,90,40,90,bottest_b", "5,42,90,42,90,bottest_b",
        "5,30,91,30,91,bottest_s", "5,29,92,29,92,bottest_s", "5,31,92,32,92,bottest_s",
        "5,29,93,44,93,bottest_c", "5,29,95,44,95,bottest_c", "5,29,94,29,94,bottest_c", "5,44,94,44,94,bottest_c",
        "5,97,65,97,65,bottest_e", "5,97,67,97,67,bottest_e", "5,96,66,96,66,bottest_e", "5,98,66,98,66,bottest_e",   // 머리 주석 ②
    };
    // 출현 구역은 반열린 구간 [x0, x1) × [y0, y1) — 한 칸 = x0 · y0 칸(머리 주석 ①). 몬스터는 그 칸 안쪽 60% 에서 태어난다
    const std::vector<std::string> ARENA_SPAWNS = {
        "5,33,86,34,87,101,1,3", "5,41,90,42,91,101,1,3", "5,30,92,31,93,114,1,3", "5,36,94,37,95,114,1,3", "5,97,66,98,67,114,1,3",
    };

    // 마당의 칸 상자 — [x0, x1) × [y0, y1). 사방이 막혀 마당 밖 몬스터는 못 들어온다
    struct Box
    {
        uint16_t defId;
        float x0, y0, x1, y1;
    };
    constexpr Box CORRIDOR_A{ 101, 28, 86, 38, 87 };
    constexpr Box CAGE_B{ 101, 41, 90, 42, 91 };
    constexpr Box CAGE_S{ 114, 30, 92, 31, 93 };
    constexpr Box CORRIDOR_C{ 114, 30, 94, 44, 95 };
    constexpr Box CAGE_E{ 114, 97, 66, 98, 67 };      // 머리 주석 ②

    // ── 기다림 · 허용 오차 ──
    constexpr int WAIT_MS = 5000;                  // 입장(CREATE_MY_PLAYER)
    constexpr int ARENA_WAIT_MS = 5000;            // 마당 몬스터 다섯이 보일 때까지(설계 7-5 — 맵 5 채널은 첫 입장 때 생기고 첫 채움이 그 뒤 틱)
    constexpr int ANSWER_MS = 1500;                // 시전 답(SKILL_CAST · SKILL_FAIL) — 서버는 받은 틱에 답한다
    constexpr int NO_SYNC_MS = 500;                // 거절 뒤 본인 SYNC_POSITION 이 안 오는지 보는 시간(설계 T1)
    constexpr int STOP_WAIT_MS = 60000;            // 멈춘 몬스터 기다림 상한 — T5. 설계 T5 는 20초였는데 구현 전 판 셋 중 하나가 못 만났다(머리 주석)
    constexpr int T9_WAIT_MS = 60000;              // T9 — 설계에 따로 상한이 없다(머리 주석)
    constexpr int T12_WAIT_MS = 150000;            // T12 — 판을 모두 합친 기다림 상한(머리 주석)
    constexpr int T13_WAIT_MS = 150000;            // T13 — 판을 모두 합친 기다림 상한(T12 와 같은 값). 12-16 18판: 첫 시전 자리(배회를 마친 멈춤 · x 약 30.7~34.2)를
                                                   //   만나기까지 1.7~51초, 한 판은 60초를 넘겼다 — 복도 가운데서 배회를 마치는 멈춤이 드물다(걷기 1~3초 × 6칸 = 6~18칸이라 대개 벽 끝에서 선다)
    constexpr int T14_MS = 300;                    // 시작 때 막히면 이 안에 거절(설계 T14)
    constexpr int CANCEL_DELAY_MS = 80;            // 외우기 시작을 받고 걷기까지(설계 T13)
    constexpr int STOP_AFTER_MS = 150;             // 걷기 시작에서 멈춤까지(설계 T13)
    constexpr int QUIET_MS = 600;                  // 끊긴 뒤 순간 이동 SYNC · 마력 알림이 안 오는지 보는 시간(설계 T13)
    constexpr int64_t RECAST_SPARE_MS = 1000;      // T13 다시 쓰기는 끊긴 주문의 SKILL_CAST 를 받은 뒤 「쿨타임 − 이만큼」 안에만 보낸다 — 끊기에 쿨타임이 걸리는 결함이면
                                                   //   그 쿨타임이 아직 남아 COOLDOWN 이 오게. 틱 올림(40ms) · 로컬 왕복(수 ms)보다 넉넉히
    constexpr int64_t COOLDOWN_SPARE_MS = 400;     // 쿨타임이 끝났다고 보고 다시 쓰기까지 더 기다리는 몫 — 틱 올림 · 왕복(더미 배후꾼과 같은 값 · 설계 10-3)
    constexpr int T12_ROUNDS = 3;                  // 외우는 동안 몬스터가 걸으면 다시 — 최대 판 수(설계 T12)
    constexpr int T13_ROUNDS = 3;                  // T13 — 다시 쓰기 자리가 쿨타임 안에 안 나와 안 센 판을 넣은 최대 판 수(T12_ROUNDS 와 같은 값 · T13 머리 주석)
    constexpr int64_t T12_MIN_MS = 360;            // 10틱 − 한 틱
    constexpr int64_t T12_MAX_MS = 1500;
    constexpr int ATTACK_DELAY_MAX_MS = 50;        // 옮긴 SYNC 를 받고 평타를 보내기까지(설계 T10)
    constexpr int DB_WAIT_MS = 5000;
    constexpr int BOOT_FAIL_MS = 20000;            // 기동 거부 시한 — 표 읽기에서 끝나 보통 1초 안쪽(TablesTest 와 같은 값)
    constexpr int HEARTBEAT_MS = 15000;            // 코어 세션 시한 60초 — 기다리는 동안 살아 있는 봇마다 15초에 한 번(설계 7-1)
    constexpr int64_t IDLE_MIN_AGE_MS = 120;       // 멈춘 걸 본 지 이만큼 넘었으면 배회를 마친 멈춤(1~3초) — 벽에 막힌 멈춤은 다음 틱에 다시 걷는다(머리 주석)
    constexpr int64_t HIT_MAX_AGE_MS = 900;        // T5 · T9 · T13 — 배회를 마친 멈춤이면 적어도 100ms(두 틱 반) 더 남게(1000 − 900)
    constexpr int64_t CHANT_MAX_AGE_MS = 500;      // T12 · T13 — 외우는 400ms + 오가는 틈 두 틱까지 멈춤이 남게(1000 − 500)
    constexpr float POS_TOL = 0.3f;                // 한 틱 걸음(멧돼지 6 × 0.04 = 0.24) + 와이어 눈금(설계 T5)
    constexpr float SAVE_TOL = 0.01f;              // DB · 재입장 · 섹터 묶음 눈금(1/512)
    constexpr float RANGE_SLACK = 0.3f;            // 사거리 판정에 남기는 몫 — 보낸 뒤 처리 틱까지 한 틱 걸음(InReach)
    constexpr float DIR_MARGIN = 0.5f;             // 가로 차가 세로 차보다 이만큼 커야 4방향이 흔들리지 않는다(Sideways)

    struct Pos
    {
        float x = 0, y = 0;
    };

    float Dist(const Pos& a, const Pos& b)
    {
        return std::hypot(a.x - b.x, a.y - b.y);
    }

    bool In(const Box& b, const Pos& p)
    {
        return p.x >= b.x0 && p.x < b.x1 && p.y >= b.y0 && p.y < b.y1;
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

    std::string P2(const Pos& p)
    {
        return "(" + F(p.x) + "," + F(p.y) + ")";
    }

    std::string Tail(const std::string& s, size_t n = 1500)
    {
        return s.size() > n ? s.substr(s.size() - n) : s;
    }

    // 앞 단계가 실패해 이 칸을 제대로 못 볼 때 칸 글자 끝에 붙는다
    std::string Pre(bool ok, const std::string& why)
    {
        return ok ? std::string{} : " (앞 단계 실패로 못 봄: " + why + ")";
    }

    // ── 표 ──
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

    std::string JoinCells(const std::vector<std::string>& c)
    {
        std::string out;
        for (size_t i = 0; i < c.size(); ++i)
            out += (i ? "," : "") + c[i];
        return out;
    }

    // 줄 단위로 나눈다 — 끝의 CR 은 뗀다(워킹트리 CRLF). 첫 줄의 BOM 도 뗀다
    std::vector<std::string> Lines(const std::string& text)
    {
        std::vector<std::string> out;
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
            out.push_back(line);
        }
        return out;
    }

    // 값 줄(첫 칸이 숫자 — GameDataCsv 와 같은 규칙) 중 첫 칸이 id 인 줄의 칸들. 없으면 빈 벡터
    std::vector<std::string> FindRow(const std::string& text, const std::string& id)
    {
        for (const std::string& line : Lines(text))
        {
            if (line.empty() || !std::isdigit(static_cast<unsigned char>(line[0])))
                continue;
            const auto c = Cells(line);
            if (c[0] == id)
                return c;
        }
        return {};
    }

    // 몬스터 몸 반지름 — MonsterTable 9번째 칸(bodyRadius). 빈 칸 · 없는 칸 = 0, 줄이 없으면 -1
    float BodyRadius(const std::string& monsterTable, const std::string& id)
    {
        const auto c = FindRow(monsterTable, id);
        if (c.empty())
            return -1.0f;
        return c.size() > 8 && !c[8].empty() ? static_cast<float>(std::atof(c[8].c_str())) : 0.0f;
    }

    int CellInt(const std::vector<std::string>& c, size_t i, int fallback)
    {
        return c.size() > i && !c[i].empty() ? std::atoi(c[i].c_str()) : fallback;
    }

    // 끝에 줄들을 덧붙인다 — 끝이 줄바꿈이 아니면 먼저 하나
    std::string AppendRows(std::string text, const std::vector<std::string>& rows)
    {
        if (!text.empty() && text.back() != '\n')
            text += "\r\n";
        for (const std::string& r : rows)
            text += r + "\r\n";
        return text;
    }

    // 9번 줄을 고친 표 — 줄이 있으면 그 줄을, 없으면(구현 전) 설계 줄을 고쳐 덧붙인다(appendIfMissing). 고친 줄 글자를 row 에 돌려준다
    std::string EditRow9(const std::string& text, const std::function<void(std::vector<std::string>&)>& edit, bool appendIfMissing,
                         bool& found, std::string& row)
    {
        found = false;
        std::string out;
        const bool bom = text.compare(0, 3, "\xEF\xBB\xBF") == 0;
        if (bom)
            out = "\xEF\xBB\xBF";
        for (const std::string& line : Lines(text))
        {
            std::string l = line;
            if (!found && !l.empty() && std::isdigit(static_cast<unsigned char>(l[0])) && Cells(l)[0] == "9")
            {
                auto c = Cells(l);
                if (c.size() < 11)
                    c.resize(11);
                edit(c);
                l = JoinCells(c);
                row = l;
                found = true;
            }
            out += l + "\r\n";
        }
        if (!found && appendIfMissing)
        {
            auto c = Cells(DESIGN_ROW9);
            edit(c);
            row = JoinCells(c);
            out += row + "\r\n";
        }
        return out;
    }

    // ── 설계 1-1 B 의 식 — 뒤 자리 ──
    //   방향 d = 시전자 → 대상의 4방향(Actor.h DirectionFromDelta 와 같은 차례 — UP · DOWN · LEFT · RIGHT 를 돌며 내적이 크거나 같으면 바꾼다: 같으면 뒤 값)
    //   내려설 자리 = 대상 중심 + d × (대상 몸 반지름 + 시전자 몸 반지름(사람 0) + power) · 내려선 뒤 바라보는 쪽 = d 의 반대(대상 쪽)
    struct Spot
    {
        Pos at;
        uint8_t d = 0;
        uint8_t face = 0;
    };

    uint8_t Opposite(uint8_t d)
    {
        return d == UP ? DOWN : d == DOWN ? UP : d == LEFT ? RIGHT : d == RIGHT ? LEFT : 0;
    }

    Spot Behind(const Pos& caster, const Pos& target, float targetRadius, int power)
    {
        struct Step
        {
            uint8_t d;
            float x, y;
        };
        static constexpr Step STEPS[] = { { UP, 0, -1 }, { DOWN, 0, 1 }, { LEFT, -1, 0 }, { RIGHT, 1, 0 } };
        const float dx = target.x - caster.x, dy = target.y - caster.y;
        int best = -1;
        float bestDot = 0;
        for (int i = 0; i < 4; ++i)
        {
            const float dot = dx * STEPS[i].x + dy * STEPS[i].y;
            if (best < 0 || dot >= bestDot)
            {
                best = i;
                bestDot = dot;
            }
        }
        const float gap = targetRadius + 0.0f + static_cast<float>(power);
        Spot s;
        s.d = STEPS[best].d;
        s.at = { target.x + STEPS[best].x * gap, target.y + STEPS[best].y * gap };
        s.face = Opposite(s.d);
        return s;
    }

    // 사거리 안인가 — 두 몸 가장자리 사이 ≤ area(사람 몸 0 · SkillTable.h IsInAround). 보낸 뒤 처리 틱까지 걸을 몫을 남긴다
    bool InReach(const Pos& me, const Pos& at, float targetRadius, int area)
    {
        return Dist(me, at) <= static_cast<float>(area) + targetRadius - RANGE_SLACK;
    }

    // 4방향이 흔들리지 않나 — 마당에서 시전자 → 대상은 늘 가로다(설계 7-3). 가로 차가 세로 차보다 넉넉히 클 때만
    bool Sideways(const Pos& me, const Pos& at)
    {
        return std::fabs(at.x - me.x) - std::fabs(at.y - me.y) >= DIR_MARGIN;
    }

    const char* FailName(uint8_t r)
    {
        static const char* NAMES[] = { "BAD_SKILL", "DEAD", "COOLDOWN", "LOW_HP", "NO_TARGET", "LOW_MP", "OUT_OF_RANGE", "CASTING", "BLOCKED" };
        return r < sizeof(NAMES) / sizeof(NAMES[0]) ? NAMES[r] : "?";
    }

    // ── 봇이 본 세계 ──
    //   패킷을 하나씩 꺼내 여기에 반영한다(Apply). 단계마다 「여기부터」 표시(Mark — 벡터 크기 · 받은 차례)를 잡고 그 뒤 것만 본다
    template <typename T>
    struct Rec
    {
        int64_t t;      // 받은 시각
        uint64_t seq;   // 이 봇이 받은 차례 — 같은 묶음 안의 앞뒤를 시각보다 정확히 가른다
        T m;
    };

    struct Mob
    {
        uint16_t defId = 0;
        Pos at;
        uint8_t state = 0xFF;   // MoveState — 0 멈춤 · 1 걷기 · 0xFF 아직 모름
        uint8_t dir = 0;
        int64_t stopSince = 0;  // 이 멈춤을 처음 본 시각
        int stopIdx = -1;       // World::stops 의 열린 칸
    };

    struct StopRec
    {
        int32_t id;
        Pos at;
        int64_t from;
        int64_t to;   // 0 = 아직 서 있음
    };

    struct MoveRec
    {
        int64_t t;
        uint64_t seq;
        int32_t id;
    };

    // 몬스터가 아닌 남(사람)의 자리 소식 — 등장 · 섹터 묶음 엔트리 · MOVE_START/STOP(T7)
    struct OtherRec
    {
        int64_t t;
        int32_t id;
        Pos at;
        uint8_t dir;
        uint8_t state;
    };

    struct World
    {
        int32_t me = 0;
        Pos meAt;
        int32_t speed = 0;
        uint64_t seq = 0;
        std::map<int32_t, Mob> mobs;
        int monsterEntries = 0;                         // 받은 몬스터 등장 엔트리 수 — 「안 태어남」과 「못 받음」을 가른다
        std::vector<StopRec> stops;                     // 몬스터 멈춤 기록(지나간 양 · 둘째 판 창의 근거)
        std::vector<MoveRec> mobMoves;                  // 몬스터가 걷기(state 1)로 보인 소식 — T12 「외우는 동안 걸었나」
        std::vector<OtherRec> others;
        std::vector<Rec<MSG_S2C_SKILL_CAST>> casts;
        std::vector<Rec<MSG_S2C_SKILL_FAIL>> fails;
        std::vector<Rec<MSG_S2C_SKILL_CANCEL>> cancels;
        std::vector<Rec<MSG_S2C_SYNC_POSITION>> syncs;  // 본인 것만
        std::vector<Rec<MSG_S2C_ACTOR_MP>> mps;         // 본인 것만
        std::vector<Rec<MSG_S2C_ATTACK>> swings;
        std::vector<Rec<MSG_S2C_DAMAGE>> damages;
    };

    struct Mark
    {
        size_t casts = 0, fails = 0, cancels = 0, syncs = 0, mps = 0, swings = 0, damages = 0, others = 0, mobMoves = 0;
        uint64_t seq = 0;
        int64_t t = 0;
    };

    Mark MarkOf(const World& w)
    {
        Mark k;
        k.casts = w.casts.size();
        k.fails = w.fails.size();
        k.cancels = w.cancels.size();
        k.syncs = w.syncs.size();
        k.mps = w.mps.size();
        k.swings = w.swings.size();
        k.damages = w.damages.size();
        k.others = w.others.size();
        k.mobMoves = w.mobMoves.size();
        k.seq = w.seq;
        k.t = NowMs();
        return k;
    }

    template <typename T>
    bool As(const Packet& p, T& out)
    {
        if (p.type != static_cast<MsgType>(T::TYPE) || p.bytes.size() != sizeof(T))
            return false;
        std::memcpy(&out, p.bytes.data(), sizeof(T));
        return true;
    }

    void UpdateMob(World& w, int32_t id, Mob& m, const Pos& at, uint8_t state, uint8_t dir, int64_t now)
    {
        if (state != m.state)
        {
            if (m.stopIdx >= 0)
                w.stops[m.stopIdx].to = now;
            m.stopIdx = -1;
            m.stopSince = 0;
            if (state == STATE_IDLE)
            {
                m.stopSince = now;
                m.stopIdx = static_cast<int>(w.stops.size());
                w.stops.push_back({ id, at, now, 0 });
            }
        }
        if (state != STATE_IDLE)
            w.mobMoves.push_back({ now, w.seq, id });
        else if (m.stopIdx >= 0)
            w.stops[m.stopIdx].at = at;
        m.state = state;
        m.at = at;
        m.dir = dir;
    }

    void ForgetMob(World& w, int32_t id, int64_t now)
    {
        const auto it = w.mobs.find(id);
        if (it == w.mobs.end())
            return;
        if (it->second.stopIdx >= 0)
            w.stops[it->second.stopIdx].to = now;
        w.mobs.erase(it);
    }

    void Apply(World& w, const Packet& p)
    {
        const int64_t now = NowMs();
        const uint64_t seq = ++w.seq;
        MSG_S2C_CREATE_MY_PLAYER my{};
        if (As(p, my))
        {
            w.me = my.playerId;
            w.meAt = { my.x, my.y };
            w.speed = my.speed;
            return;
        }
        if (p.type == MSG_S2C_CREATE_OTHER_PLAYER::TYPE || p.type == MSG_S2C_CREATE_PLAYER_BATCH::TYPE)
        {
            for (const CreatePlayerEntry& e : CreateEntries(p))
            {
                const Pos at{ e.x, e.y };
                if (e.displayChar == DISPLAY_MONSTER)
                {
                    ++w.monsterEntries;
                    Mob& m = w.mobs[e.playerId];
                    m.defId = e.defId;
                    UpdateMob(w, e.playerId, m, at, e.moveState, e.direction, now);
                }
                else if (e.playerId != w.me)
                    w.others.push_back({ now, e.playerId, at, e.direction, e.moveState });
            }
            return;
        }
        if (p.type == MSG_S2C_SECTOR_UPDATES::TYPE)
        {
            bool ok = false;
            for (const SectorUpdateEntry& e : SectorEntries(p, ok))
            {
                const Pos at{ DequantizePos(e.qx), DequantizePos(e.qy) };
                const uint8_t dir = UnpackDir(e.dirState), st = UnpackState(e.dirState);
                if (e.playerId == w.me)
                    w.meAt = at;
                else if (const auto it = w.mobs.find(e.playerId); it != w.mobs.end())
                    UpdateMob(w, e.playerId, it->second, at, st, dir, now);
                else
                    w.others.push_back({ now, e.playerId, at, dir, st });
            }
            return;
        }
        if (p.type == MSG_S2C_DELETE_PLAYER_BATCH::TYPE)
        {
            bool ok = false;
            for (const DeletePlayerBatchEntry& e : CountedEntries<MSG_S2C_DELETE_PLAYER_BATCH, DeletePlayerBatchEntry>(p, ok))
                ForgetMob(w, e.playerId, now);
            return;
        }
        MSG_S2C_DELETE_PLAYER del{};
        MSG_S2C_DEATH death{};
        MSG_S2C_MOVE_START ms{};
        MSG_S2C_MOVE_STOP mst{};
        MSG_S2C_SYNC_POSITION sync{};
        MSG_S2C_SKILL_CAST cast{};
        MSG_S2C_SKILL_FAIL fail{};
        MSG_S2C_SKILL_CANCEL cancel{};
        MSG_S2C_ACTOR_MP mp{};
        MSG_S2C_ATTACK swing{};
        MSG_S2C_DAMAGE dmg{};
        if (As(p, del))
            ForgetMob(w, del.playerId, now);
        else if (As(p, death))
            ForgetMob(w, death.targetId, now);
        else if (As(p, ms) || As(p, mst))
        {
            // 묶음을 끈 빌드 — 걷기 시작 · 멈춤이 한 장씩 온다
            const bool start = p.type == MSG_S2C_MOVE_START::TYPE;
            const int32_t id = start ? ms.playerId : mst.playerId;
            const Pos at = start ? Pos{ ms.x, ms.y } : Pos{ mst.x, mst.y };
            const uint8_t dir = start ? ms.direction : mst.direction;
            const uint8_t st = start ? 1 : 0;
            if (id == w.me)
                w.meAt = at;
            else if (const auto it = w.mobs.find(id); it != w.mobs.end())
                UpdateMob(w, id, it->second, at, st, dir, now);
            else
                w.others.push_back({ now, id, at, dir, st });
        }
        else if (As(p, sync))
        {
            if (sync.playerId == w.me)
            {
                w.syncs.push_back({ now, seq, sync });
                w.meAt = { sync.x, sync.y };
            }
            else if (const auto it = w.mobs.find(sync.playerId); it != w.mobs.end())
                it->second.at = { sync.x, sync.y };
        }
        else if (As(p, cast))
            w.casts.push_back({ now, seq, cast });
        else if (As(p, fail))
            w.fails.push_back({ now, seq, fail });
        else if (As(p, cancel))
            w.cancels.push_back({ now, seq, cancel });
        else if (As(p, mp))
        {
            if (mp.actorId == w.me)
                w.mps.push_back({ now, seq, mp });
        }
        else if (As(p, swing))
            w.swings.push_back({ now, seq, swing });
        else if (As(p, dmg))
            w.damages.push_back({ now, seq, dmg });
    }

    // ── 봇 하나 ──
    struct Agent
    {
        Agent(const char* n, int no, Pos s) : name(n), seat(s), id(TestCharacterId(TEST_NO, no)) {}
        const char* name;
        Pos seat;
        int64_t id;
        Bot bot;
        World w;
        bool live = false;
        int64_t lastBeat = 0;
        // 패킷 하나를 반영한 바로 뒤에 부른다 — 받자마자 보내야 하는 것(T10 평타)을 다른 봇 소켓 비우기보다 먼저 하게. 비우면 안 부른다
        std::function<void()> onPacket;
    };
    using Agents = std::vector<Agent*>;

    // 받은 것을 다 반영한다 — 소켓이 1ms 동안 조용할 때까지. 그리고 하트비트(코어 세션 시한 60초)
    void Drain(Agent& a)
    {
        if (!a.live)
            return;
        for (;;)
        {
            const auto p = a.bot.WaitAny(1, [](const Packet&) { return true; });
            if (!p)
                break;
            Apply(a.w, *p);
            if (a.onPacket)
                a.onPacket();
        }
        const int64_t now = NowMs();
        if (now - a.lastBeat >= HEARTBEAT_MS && !a.bot.Closed())
        {
            a.bot.Heartbeat();
            a.lastBeat = now;
        }
    }

    // 모든 봇을 같이 받는다 — ms 동안, 또는 done 이 참이 될 때까지(한 바퀴마다 본다). 안 받는 봇의 소켓이 차지 않게
    void PumpAll(const Agents& all, int64_t ms, const std::function<bool()>& done = nullptr)
    {
        const int64_t until = NowMs() + ms;
        for (;;)
        {
            bool any = false;
            for (Agent* a : all)
            {
                Drain(*a);
                any = any || a->live;
            }
            if (done && done())
                return;
            if (NowMs() >= until)
                return;
            if (!any)
                ::Sleep(5);
        }
    }

    // 개발용 입장 — all 에 a 도 들어 있어야 한다(받기)
    bool Enter(const Agents& all, Agent& a, int port)
    {
        a.w = World{};
        a.live = a.bot.Connect(port) && a.bot.EnterDev(a.id);
        a.lastBeat = NowMs();
        if (!a.live)
            return false;
        PumpAll(all, WAIT_MS, [&] { return a.w.me != 0; });
        return a.w.me != 0;
    }

    void Leave(Agent& a)
    {
        a.bot.Close();
        a.live = false;
    }

    int32_t FindIn(const World& w, const Box& b)
    {
        for (const auto& [id, m] : w.mobs)
            if (m.defId == b.defId && In(b, m.at))
                return id;
        return 0;
    }

    void UseSkill(Agent& a, int32_t target)
    {
        MSG_C2S_USE_SKILL m{};
        m.targetActorId = target;
        m.skillId = SKILL;
        a.bot.Send(m);
    }

    void MoveStart(Agent& a, uint8_t dir)
    {
        MSG_C2S_MOVE_START m{};
        m.direction = dir;
        m.x = a.w.meAt.x;
        m.y = a.w.meAt.y;
        a.bot.Send(m, MsgType::C2S_MOVE_START);
    }

    void MoveStop(Agent& a, uint8_t dir)
    {
        MSG_C2S_MOVE_STOP m{};
        m.direction = dir;
        m.x = a.w.meAt.x;
        m.y = a.w.meAt.y;
        a.bot.Send(m, MsgType::C2S_MOVE_STOP);
    }

    // ── mark 뒤의 것 ──
    std::optional<Rec<MSG_S2C_SKILL_CAST>> CastSince(const World& w, const Mark& k)
    {
        for (size_t i = k.casts; i < w.casts.size(); ++i)
            if (w.casts[i].m.casterId == w.me && w.casts[i].m.skillId == SKILL)
                return w.casts[i];
        return std::nullopt;
    }

    int CastsSince(const World& w, const Mark& k)
    {
        int n = 0;
        for (size_t i = k.casts; i < w.casts.size(); ++i)
            n += w.casts[i].m.casterId == w.me ? 1 : 0;
        return n;
    }

    std::optional<Rec<MSG_S2C_SKILL_FAIL>> FailSince(const World& w, const Mark& k)
    {
        for (size_t i = k.fails; i < w.fails.size(); ++i)
            if (w.fails[i].m.skillId == SKILL)
                return w.fails[i];
        return std::nullopt;
    }

    std::optional<Rec<MSG_S2C_SKILL_CANCEL>> CancelSince(const World& w, const Mark& k)
    {
        for (size_t i = k.cancels; i < w.cancels.size(); ++i)
            if (w.cancels[i].m.casterId == w.me)
                return w.cancels[i];
        return std::nullopt;
    }

    std::optional<Rec<MSG_S2C_SYNC_POSITION>> SyncSince(const World& w, const Mark& k)
    {
        return w.syncs.size() > k.syncs ? std::optional<Rec<MSG_S2C_SYNC_POSITION>>(w.syncs[k.syncs]) : std::nullopt;
    }

    std::optional<Rec<MSG_S2C_ACTOR_MP>> MpAfterSeq(const World& w, uint64_t seq)
    {
        for (const auto& r : w.mps)
            if (r.seq > seq)
                return r;
        return std::nullopt;
    }

    int32_t LastMp(const World& w)
    {
        return w.mps.empty() ? -1 : w.mps.back().m.mp;
    }

    // 시전 답 — mark 뒤에 온 SKILL_CAST(시전자 나 · 스킬 9) 또는 SKILL_FAIL(스킬 9). 둘 다 있으면 시전이 먼저다(시작은 붙었고 끝에서 거절)
    struct Answer
    {
        bool cast = false;
        bool fail = false;
        uint8_t reason = 0;
        int64_t t = 0;
    };

    Answer AnswerSince(const World& w, const Mark& k)
    {
        Answer a;
        if (const auto c = CastSince(w, k))
        {
            a.cast = true;
            a.t = c->t;
        }
        else if (const auto f = FailSince(w, k))
        {
            a.fail = true;
            a.reason = f->m.reason;
            a.t = f->t;
        }
        return a;
    }

    Answer WaitAnswer(const Agents& all, Agent& a, const Mark& k, int ms)
    {
        PumpAll(all, ms, [&] {
            const Answer x = AnswerSince(a.w, k);
            return x.cast || x.fail;
        });
        return AnswerSince(a.w, k);
    }

    std::string AnswerText(const Answer& a)
    {
        if (a.cast)
            return "SKILL_CAST";
        if (a.fail)
            return "SKILL_FAIL " + S(a.reason) + " " + FailName(a.reason);
        return "답 없음";
    }

    bool IsFail(const Answer& a, uint8_t reason)
    {
        return a.fail && a.reason == reason;
    }

    std::string YesNo(bool v)
    {
        return v ? "옴" : "없음";
    }

    // 그 몬스터가 mark 뒤 · upToSeq 까지 걷기(state 1)로 보였나
    bool MobMovedSince(const World& w, int32_t id, const Mark& k, uint64_t upToSeq)
    {
        for (size_t i = k.mobMoves; i < w.mobMoves.size(); ++i)
            if (w.mobMoves[i].id == id && w.mobMoves[i].seq <= upToSeq)
                return true;
        return false;
    }

    // 멈춘 몬스터 기다리기 — viewer 가 본 그 몬스터가 멈춤이고 ok(몬스터, 멈춘 걸 본 지 ms) 일 때 그 모습을 돌려준다(부르는 쪽이 곧바로 보낸다).
    //   ★ 판정 바로 앞에서 viewer 가 받은 것을 다 반영한다 — 위 머리 주석 「오차 0.3 의 전제」
    std::optional<Mob> WaitStopped(const Agents& all, Agent& viewer, int32_t id, const std::function<bool(const Mob&, int64_t)>& ok, int ms,
                                   float lo, float hi, std::string& why)
    {
        const int64_t start = NowMs();
        const int64_t until = start + ms;
        for (;;)
        {
            for (Agent* a : all)
                if (a != &viewer)
                    Drain(*a);
            Drain(viewer);
            const int64_t now = NowMs();
            const auto it = viewer.w.mobs.find(id);
            if (it != viewer.w.mobs.end() && it->second.state == STATE_IDLE && ok(it->second, now - it->second.stopSince))
                return it->second;
            if (now >= until || !viewer.live || viewer.bot.Closed())
            {
                int stops = 0, inWin = 0;
                for (const StopRec& s : viewer.w.stops)
                    if (s.id == id && s.from >= start)
                    {
                        ++stops;
                        inWin += (s.at.x >= lo && s.at.x <= hi) ? 1 : 0;
                    }
                why = S((now - start) / 1000) + "초 동안 멈춤 " + S(stops) + "번 · 그중 x " + F(lo) + "~" + F(hi) + " 안 " + S(inWin) + "번 · " +
                      (it == viewer.w.mobs.end() ? std::string("그 몬스터 안 보임")
                                                 : "마지막 " + P2(it->second.at) + (it->second.state == STATE_IDLE ? " 멈춤" : " 걷는 중"));
                return std::nullopt;
            }
        }
    }

    // 지나간 양 — 그 몬스터의 멈춤 기록 요약. 배회를 마친 멈춤(0.12초 넘게 선 것)이 기다림 창 안에 얼마나 나오나를 남긴다 —
    //   기다림이 상한에 걸리면 창이 좁은 것인지(멈춤은 있는데 창 밖) 못 받은 것인지(멈춤 0) 가른다
    void PrintStops(const World& w, int32_t id, int64_t from, int64_t to, float lo, float hi, const char* label)
    {
        int n = 0, idle = 0, inWin = 0;
        for (const StopRec& s : w.stops)
        {
            if (s.id != id || s.from < from || s.from > to)
                continue;
            const int64_t len = (s.to ? s.to : to) - s.from;
            ++n;
            if (len < IDLE_MIN_AGE_MS)
                continue;
            ++idle;
            inWin += (s.at.x >= lo && s.at.x <= hi) ? 1 : 0;
        }
        std::printf("  %s — 관찰 %.1f초 · 멈춤 %d번 · 그중 0.12초 넘게 선 것 %d번 · 그중 x %.1f~%.1f 안 %d번\n", label,
                    static_cast<double>(to - from) / 1000.0, n, idle, lo, hi, inWin);
    }

    // ── 지표 ──
    double Get(const Metrics& m, const std::string& k)
    {
        const auto it = m.find(k);
        return it == m.end() ? -1 : it->second;
    }

    std::string KSkill(const char* name)
    {
        return std::string(name) + "{skill=\"9\"}";
    }

    std::string KReason(const char* name, const char* reason)
    {
        return std::string(name) + "{reason=\"" + reason + "\"}";
    }

    std::string KWhy(const char* why)
    {
        return std::string("mmo_skill_move_blocked_total{why=\"") + why + "\"}";
    }

    struct Diff
    {
        bool ok = false;
        int64_t v = 0;
    };

    // 차이 — 두 번 다 읽었을 때만. 이름이 없으면(-1 · 구현 전) 못 읽음
    Diff Delta(const Metrics& a, const Metrics& b, const std::string& k)
    {
        const auto ia = a.find(k), ib = b.find(k);
        if (ia == a.end() || ib == b.end())
            return {};
        return { true, static_cast<int64_t>(ib->second - ia->second) };
    }

    bool Is(const Diff& d, int64_t v)
    {
        return d.ok && d.v == v;
    }

    std::string DS(const Diff& d)
    {
        return d.ok ? S(d.v) : std::string("못 읽음(-1)");
    }

    bool Near(const Pos& a, const Pos& b, float tol)
    {
        return std::fabs(a.x - b.x) <= tol && std::fabs(a.y - b.y) <= tol;
    }

    // 기동 로그의 오류 줄에서 이름표를 모은다 — 줄 꼴 「[시각] [error] [파일:줄] [이름표] 문구」(spdlog). T15 가 「거부한 표가 SkillTable 하나뿐인가」를 본다.
    //   main.cpp 의 끝 안내 줄(「[Error] 기획 데이터 파일을 못 읽었습니다」 — 어느 표가 거부해도 찍힌다)은 뺀다
    std::vector<std::string> ErrorTags(const std::string& log)
    {
        std::vector<std::string> tags;
        for (const std::string& line : Lines(log))
        {
            size_t lv = line.find("] [error] [");
            if (lv == std::string::npos)
                lv = line.find("] [critical] [");
            if (lv == std::string::npos)
                continue;
            const size_t src = line.find('[', lv + 3);                  // [파일:줄]
            const size_t srcEnd = src == std::string::npos ? std::string::npos : line.find("] [", src);
            if (srcEnd == std::string::npos)
                continue;
            if (line.compare(src + 1, 8, "main.cpp") == 0)
                continue;
            const size_t tagEnd = line.find(']', srcEnd + 3);
            if (tagEnd == std::string::npos)
                continue;
            tags.push_back(line.substr(srcEnd + 3, tagEnd - srcEnd - 3));
        }
        return tags;
    }
}

int main()
{
    Sandbox sb("skill_blink");
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);
    const std::string blockOrig = sb.ReadTable("BlockTable.csv");
    const std::string spawnOrig = sb.ReadTable("SpawnRegion.csv");
    const bool arena = !blockOrig.empty() && !spawnOrig.empty() &&
                       sb.ReplaceTable("BlockTable.csv", AppendRows(blockOrig, ARENA_BLOCKS)) &&
                       sb.ReplaceTable("SpawnRegion.csv", AppendRows(spawnOrig, ARENA_SPAWNS));
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty() && arena, "격리 폴더 준비 — 개발용 입장 켬 · 맵 5 시험 마당 줄 덧붙임(BlockTable " + S(ARENA_BLOCKS.size()) +
                                            " · SpawnRegion " + S(ARENA_SPAWNS.size()) + " — 설계 7-2)");

    // ── 표에서 읽는 값(설계 7-1) ──
    const std::string skillOrig = sb.ReadTable("SkillTable.csv");
    const std::vector<std::string> row9 = FindRow(skillOrig, "9");
    const bool has9 = !row9.empty();
    const int power = has9 ? CellInt(row9, 5, -1) : DESIGN_POWER;
    const int cooldownMs = has9 ? CellInt(row9, 6, -1) : DESIGN_COOLDOWN_MS;
    const int costMp = has9 ? CellInt(row9, 7, -1) : DESIGN_COST_MP;
    const int area = has9 ? CellInt(row9, 8, -1) : DESIGN_AREA;
    const std::string castCell = row9.size() > 11 ? row9[11] : "";
    const bool row9ok = has9 && row9.size() >= 11 && row9[2] == "target" && row9[3] == "move" && row9[9] == "player" && row9[10] == std::to_string(JOB) &&
                        (castCell.empty() || castCell == "0") && power >= 1 && area >= 1 && costMp >= 0 && cooldownMs >= 0;
    Check(row9ok, "전제 — 격리 사본 SkillTable 9번 줄이 target · move · player · 직업 1 · castMs 0 — 지금 " +
                      (has9 ? "「" + JoinCells(row9) + "」" : std::string("없음")) + " → power " + S(power) + " · area " + S(area) + " · costMp " + S(costMp) +
                      " · cooldownMs " + S(cooldownMs) + (has9 ? "" : " (줄이 없어 설계값으로 기다림 창만 잡음)"));

    const std::string monsterTable = sb.ReadTable("MonsterTable.csv");
    const float rBoar = BodyRadius(monsterTable, "101");
    const float rSnake = BodyRadius(monsterTable, "114");
    Check(rBoar >= 0 && rSnake >= 0, "전제 — MonsterTable 몸 반지름 101 멧돼지 " + F(rBoar) + " · 114 황구렁이 " + F(rSnake) + " (빈 칸 = 0 · 줄이 없으면 -1)");

    // ── 시험 캐릭터(설계 7-3) ──
    Agent W1("W1", 1, { 28.5f, 86.5f }), O("O", 2, { 33.5f, 89.5f }), W2("W2", 3, { 38.5f, 90.5f }), W3("W3", 4, { 95.5f, 66.5f }),   // W3 — 머리 주석 ②
        W4("W4", 5, { 27.5f, 92.5f }), W7("W7", 6, { 30.5f, 94.5f }), W5("W5", 7, { 28.5f, 86.5f }), W6("W6", 8, { 38.5f, 90.5f });
    const Agents everyone = { &W1, &O, &W2, &W3, &W4, &W7, &W5, &W6 };
    Db db;
    std::string sql;
    for (const Agent* a : everyone)
    {
        const std::string id = S(a->id);
        sql += "DELETE FROM characters WHERE character_id=" + id + ";\n"
               "INSERT INTO characters (character_id, x, y, map_id, level, exp, job, money, hp, mp) VALUES (" +
               id + "," + F(a->seat.x) + "," + F(a->seat.y) + "," + S(MAP) + ",1,0," + S(JOB) + ",0,-1,-1);\n";
    }
    std::string err;
    const bool seeded = db.Exec(GAME_DB, sql, &err);
    Check(seeded, "시험 캐릭터 여덟 심기 — 맵 5 · 레벨 1 · 경험치 0 · 직업 1 · 돈 0 · 체력 · 마력 -1(가득) · 쿨타임 · 버프 빈 값 " + err);

    ServerSet set(sb);
    const int port = sb.P().zone;
    const int mon = sb.P().zoneMon;

    // ════════ 첫 판 — 표 그대로 + 마당 ════════
    const bool up1 = seeded && arena && set.Start(ZONE, mon, 30000);
    Check(up1, "첫 판 존 서버 기동 (표 그대로 + 마당 줄)");
    const Agents r1 = { &W1, &O, &W2, &W3, &W4, &W7 };
    bool in1 = up1;
    std::string inNote;
    for (Agent* a : r1)
    {
        const bool ok = up1 && Enter(r1, *a, port);
        const bool seated = ok && Near(a->w.meAt, a->seat, SAVE_TOL);
        in1 = in1 && ok && seated;
        inNote += std::string(inNote.empty() ? "" : " · ") + a->name + (ok ? " " + P2(a->w.meAt) : std::string(" 못 들어감"));
    }
    Check(in1, "첫 판 입장 — 봇 여섯이 심은 자리에 섬: " + inNote);

    int32_t idA = 0, idB = 0, idS = 0, idC = 0, idE = 0;
    if (in1)
        PumpAll(r1, ARENA_WAIT_MS, [&] {
            idA = FindIn(W1.w, CORRIDOR_A);
            idB = FindIn(W2.w, CAGE_B);
            idS = FindIn(W4.w, CAGE_S);
            idC = FindIn(W7.w, CORRIDOR_C);
            idE = FindIn(W3.w, CAGE_E);
            return idA && idB && idS && idC && idE;
        });
    const int64_t r1WatchFrom = NowMs();
    Check(idA && idB && idS && idC && idE,
          "첫 판 마당 몬스터 다섯이 보임(5초 안) — 복도 A #" + S(idA) + " · 우리 B #" + S(idB) + " · 우리 S #" + S(idS) + " · 복도 C #" + S(idC) + " · 우리 E #" +
              S(idE) + " (0 = 못 봄 · 받은 몬스터 엔트리 W1 " + S(W1.w.monsterEntries) + " · W2 " + S(W2.w.monsterEntries) + " · W3 " + S(W3.w.monsterEntries) +
              " · W4 " + S(W4.w.monsterEntries) + " · W7 " + S(W7.w.monsterEntries) + ")");

    // ── T1 ~ T4 — 못 가는 자리면 거절하고 아무것도 안 바뀜 ──
    const Metrics m0 = set.Read(mon);
    const Mark k2 = MarkOf(W2.w), k3 = MarkOf(W3.w), k4 = MarkOf(W4.w);

    Answer a1;
    bool sync1 = false;
    if (idS)
    {
        const Mark k = MarkOf(W4.w);
        UseSkill(W4, idS);
        a1 = WaitAnswer(r1, W4, k, ANSWER_MS);
        PumpAll(r1, NO_SYNC_MS);
        sync1 = SyncSince(W4.w, k).has_value();
    }
    const Metrics m1 = set.Read(mon);
    const Diff dWall = Delta(m0, m1, KWhy("through_wall"));
    Check(idS && IsFail(a1, WIRE_SKILL_FAIL_BLOCKED) && !sync1 && Is(dWall, 1),
          "[T1] 벽 한 겹 너머로는 안 옮겨짐 — W4 → 우리 S 황구렁이: 답 " + AnswerText(a1) + " (기대 SKILL_FAIL 8 BLOCKED) · W4 본인 SYNC_POSITION " + YesNo(sync1) +
              " (500ms · 기대 없음) · mmo_skill_move_blocked_total{why=\"through_wall\"} 차이 " + DS(dWall) + " (기대 1)" + Pre(idS != 0, "우리 S 황구렁이를 못 봄"));

    Answer a2;
    bool sync2 = false;
    if (idB)
    {
        const Mark k = MarkOf(W2.w);
        UseSkill(W2, idB);
        a2 = WaitAnswer(r1, W2, k, ANSWER_MS);
        PumpAll(r1, NO_SYNC_MS);
        sync2 = SyncSince(W2.w, k).has_value();
    }
    const Metrics m2 = set.Read(mon);
    const Diff dCell = Delta(m1, m2, KWhy("blocked_cell"));
    Check(idB && IsFail(a2, WIRE_SKILL_FAIL_BLOCKED) && !sync2 && Near(W2.w.meAt, W2.seat, SAVE_TOL) && Is(dCell, 1),
          "[T2] 갈 칸이 막힌 칸이면 거절 — W2 → 우리 B 멧돼지: 답 " + AnswerText(a2) + " (기대 SKILL_FAIL 8) · W2 본인 SYNC_POSITION " + YesNo(sync2) +
              " (기대 없음) · 자리 " + P2(W2.w.meAt) + " (기대 그대로 " + P2(W2.seat) + ") · mmo_skill_move_blocked_total{why=\"blocked_cell\"} 차이 " + DS(dCell) +
              " (기대 1)" + Pre(idB != 0, "우리 B 멧돼지를 못 봄"));

    Answer a3;
    bool sync3 = false;
    if (idE)
    {
        const Mark k = MarkOf(W3.w);
        UseSkill(W3, idE);
        a3 = WaitAnswer(r1, W3, k, ANSWER_MS);
        PumpAll(r1, NO_SYNC_MS);
        sync3 = SyncSince(W3.w, k).has_value();
    }
    const Metrics m3 = set.Read(mon);
    const Diff dOut = Delta(m2, m3, KWhy("outside"));
    Check(idE && IsFail(a3, WIRE_SKILL_FAIL_BLOCKED) && !sync3 && Near(W3.w.meAt, W3.seat, SAVE_TOL) && Is(dOut, 1),
          "[T3] 갈 자리가 맵 밖이면 거절 — W3 → 우리 E 황구렁이(갈 자리 x = 몬스터 x + 3.01 ≥ 100.02): 답 " + AnswerText(a3) + " (기대 SKILL_FAIL 8) · W3 본인 SYNC_POSITION " + YesNo(sync3) +
              " (기대 없음) · 자리 " + P2(W3.w.meAt) + " (기대 그대로 " + P2(W3.seat) + ") · mmo_skill_move_blocked_total{why=\"outside\"} 차이 " + DS(dOut) +
              " (기대 1)" + Pre(idE != 0, "우리 E 황구렁이를 못 봄"));

    Answer a4;
    if (idB)
    {
        const Mark k = MarkOf(W2.w);
        UseSkill(W2, idB);   // T2 직후 곧바로 — 쿨타임이 걸렸으면 COOLDOWN 이 온다
        a4 = WaitAnswer(r1, W2, k, ANSWER_MS);
        PumpAll(r1, NO_SYNC_MS);
    }
    const Metrics m4 = set.Read(mon);
    const int castsRejected = CastsSince(W2.w, k2) + CastsSince(W3.w, k3) + CastsSince(W4.w, k4);
    const int mpsRejected = static_cast<int>((W2.w.mps.size() - k2.mps) + (W3.w.mps.size() - k3.mps) + (W4.w.mps.size() - k4.mps));
    const Diff dCast4 = Delta(m0, m4, KSkill("mmo_skill_cast_total")), dMoves4 = Delta(m0, m4, KSkill("mmo_skill_moves_total"));
    const Diff dBlocked4 = Delta(m0, m4, KReason("mmo_skill_rejected_total", "blocked"));
    const Diff w1 = Delta(m0, m4, KWhy("outside")), w2 = Delta(m0, m4, KWhy("blocked_cell")), w3 = Delta(m0, m4, KWhy("through_wall"));
    const bool whyRead = w1.ok && w2.ok && w3.ok;
    const int64_t whySum = w1.v + w2.v + w3.v;
    Check(idB && IsFail(a4, WIRE_SKILL_FAIL_BLOCKED) && castsRejected == 0 && mpsRejected == 0 && Is(dCast4, 0) && Is(dMoves4, 0) && Is(dBlocked4, 4) &&
              whyRead && whySum == 4,
          "[T4] 거절이면 아무것도 안 바뀜 — W2 곧바로 다시: 답 " + AnswerText(a4) + " (기대 SKILL_FAIL 8 — COOLDOWN 이면 쿨타임이 걸린 것) · T1~T4 동안 거절당한 봇(W2 · W3 · W4)이 받은 본인 SKILL_CAST " +
              S(castsRejected) + "장 · ACTOR_MP " + S(mpsRejected) + "장 (기대 0 · 0) · mmo_skill_cast_total{skill=\"9\"} 차이 " + DS(dCast4) +
              " · mmo_skill_moves_total{skill=\"9\"} 차이 " + DS(dMoves4) + " (기대 0 · 0) · mmo_skill_rejected_total{reason=\"blocked\"} 차이 " + DS(dBlocked4) +
              " = why 셋 차이 합 " + (whyRead ? S(whySum) : std::string("못 읽음(-1)")) + " (기대 4 = 4)" + Pre(idB != 0, "우리 B 멧돼지를 못 봄"));

    // ── T11 대상 규칙 ──
    Answer a11a, a11b, a11c;
    bool sync11 = false;
    const bool t11pre = in1 && idB != 0 && O.w.me != 0;
    if (t11pre)
    {
        const Mark kw2 = MarkOf(W2.w), kw4 = MarkOf(W4.w);
        Mark k = MarkOf(W2.w);
        UseSkill(W2, 0);
        a11a = WaitAnswer(r1, W2, k, ANSWER_MS);
        k = MarkOf(W2.w);
        UseSkill(W2, O.w.me);   // 사람은 대상이 아니다
        a11b = WaitAnswer(r1, W2, k, ANSWER_MS);
        k = MarkOf(W4.w);
        UseSkill(W4, idB);      // 가로 13칸 넘게 — 시야(3×3 섹터) 안 · 사거리 밖
        a11c = WaitAnswer(r1, W4, k, ANSWER_MS);
        PumpAll(r1, NO_SYNC_MS);
        sync11 = SyncSince(W2.w, kw2).has_value() || SyncSince(W4.w, kw4).has_value();
    }
    const Metrics m11 = set.Read(mon);
    const Diff dNoTarget = Delta(m4, m11, KReason("mmo_skill_rejected_total", "no_target"));
    const Diff dFar = Delta(m4, m11, KReason("mmo_skill_rejected_total", "out_of_range"));
    Check(t11pre && IsFail(a11a, FAIL_NO_TARGET) && IsFail(a11b, FAIL_NO_TARGET) && IsFail(a11c, FAIL_OUT_OF_RANGE) && !sync11 && Is(dNoTarget, 2) && Is(dFar, 1),
          "[T11] 대상 규칙 — W2 대상 0: " + AnswerText(a11a) + " · W2 대상 O(사람): " + AnswerText(a11b) + " (기대 둘 다 SKILL_FAIL 4 NO_TARGET) · W4 → 우리 B 멧돼지(" +
              F(Dist(W4.seat, { 41.5f, 90.5f })) + "칸쯤): " + AnswerText(a11c) + " (기대 SKILL_FAIL 6 OUT_OF_RANGE) · 본인 SYNC_POSITION " + YesNo(sync11) +
              " (기대 없음) · 지표 no_target 차이 " + DS(dNoTarget) + " · out_of_range 차이 " + DS(dFar) + " (기대 2 · 1)" +
              Pre(t11pre, "입장 · 우리 B 멧돼지 · O 의 번호 중 빠진 것"));

    // ── T5 대상 뒤 칸으로 옮겨짐 (구현 전 서버에서 실패해야 할 칸) ──
    const Metrics m5pre = set.Read(mon);
    const Mark kW1 = MarkOf(W1.w), kO = MarkOf(O.w);
    std::optional<Mob> M5;
    std::string why5 = "복도 A 멧돼지를 못 봄";
    Pos from5;
    if (idA)
        M5 = WaitStopped(r1, W1, idA,
                         [&](const Mob& m, int64_t age) {
                             return age <= HIT_MAX_AGE_MS && m.at.x >= 29.6f && m.at.x <= 36.9f && InReach(W1.w.meAt, m.at, rBoar, area) &&
                                    Sideways(W1.w.meAt, m.at);
                         },
                         STOP_WAIT_MS, 29.6f, std::min(36.9f, W1.w.meAt.x + area + rBoar - RANGE_SLACK), why5);
    Answer a5;
    std::optional<Rec<MSG_S2C_SYNC_POSITION>> p5;
    Spot want5;
    int64_t atkSentAt = 0;
    if (M5)
    {
        from5 = W1.w.meAt;
        want5 = Behind(from5, M5->at, rBoar, power);
        const Mark k = MarkOf(W1.w);
        // T10 — SYNC 를 받자마자 평타(대상 0 — 근접은 서버가 정면을 고른다). 받은 그 자리(W1 을 비우는 Drain 안)에서 보낸다 — 다른 봇 소켓 비우기는 그 뒤(머리 주석).
        //   옮긴 SYNC 는 이 시전으로만 온다(W1 은 서 있다). 거절이면 SYNC 가 없어 안 보낸다
        W1.onPacket = [&] {
            if (atkSentAt == 0 && W1.w.syncs.size() > k.syncs)
            {
                W1.bot.Send(MSG_C2S_ATTACK{}, MsgType::C2S_ATTACK);
                atkSentAt = NowMs();
            }
        };
        UseSkill(W1, idA);
        // 시전 방송(틱 끝 묶음)과 본인 SYNC(바로 갈 수 있다)는 차례를 안 따진다 — 거절이 오거나 둘 다 올 때까지
        PumpAll(r1, ANSWER_MS, [&] {
            const Answer x = AnswerSince(W1.w, k);
            return x.fail || (x.cast && SyncSince(W1.w, k).has_value());
        });
        W1.onPacket = nullptr;
        a5 = AnswerSince(W1.w, k);
        p5 = SyncSince(W1.w, k);
    }
    const Pos P = p5 ? Pos{ p5->m.x, p5->m.y } : Pos{};
    const bool t5 = M5 && a5.cast && p5 && Near(P, want5.at, POS_TOL);
    Check(t5, "[T5] 대상 뒤 칸으로 옮겨짐 — W1 " + P2(from5) + " → 복도 A 멧돼지 M=" + (M5 ? P2(M5->at) : std::string("-")) +
                  "(멈춤 · x 29.6~36.9 · 사거리 안): 답 " + AnswerText(a5) + " · 본인 SYNC_POSITION P=" + (p5 ? P2(P) : std::string("없음")) + " (기대 M + 반지름 " +
                  F(rBoar) + " + power " + S(power) + " 쪽 = " + (M5 ? P2(want5.at) : std::string("-")) + " ± 0.3)" +
                  (M5 ? "" : " (전제 못 갖춤: " + why5 + ")"));

    // ── T10 옮긴 뒤 대상 쪽을 봄 ──
    std::optional<Rec<MSG_S2C_ATTACK>> sw10;
    std::optional<Rec<MSG_S2C_DAMAGE>> dm10;
    const bool t10pre = a5.cast && p5.has_value() && atkSentAt != 0;
    const int64_t atkDelay = t10pre ? atkSentAt - p5->t : -1;
    if (t10pre)
    {
        PumpAll(r1, ANSWER_MS, [&] {
            for (size_t i = kW1.swings; i < W1.w.swings.size() && !sw10; ++i)
                if (W1.w.swings[i].m.attackerId == W1.w.me && W1.w.swings[i].t >= atkSentAt)
                    sw10 = W1.w.swings[i];
            for (size_t i = kW1.damages; i < W1.w.damages.size() && !dm10; ++i)
                if (W1.w.damages[i].m.attackerId == W1.w.me && W1.w.damages[i].t >= atkSentAt)
                    dm10 = W1.w.damages[i];
            return sw10 && dm10;
        });
    }
    Check(t10pre && atkDelay <= ATTACK_DELAY_MAX_MS && sw10 && sw10->m.direction == want5.face && dm10 && dm10->m.targetId == idA,
          "[T10] 옮긴 뒤 대상 쪽을 봄 — SYNC 받고 " + S(atkDelay) + "ms 뒤 평타(대상 0 · 기대 50ms 안): S2C_ATTACK 방향 " +
              (sw10 ? S(sw10->m.direction) : std::string("-")) + " (기대 " + S(want5.face) + " LEFT) · S2C_DAMAGE 대상 #" + (dm10 ? S(dm10->m.targetId) : std::string("-")) +
              " (기대 복도 A 멧돼지 #" + S(idA) + ")" + Pre(t10pre, "T5 에서 옮겨지지 않음"));

    // ── T7 곁의 사람도 새 자리를 봄 ──
    std::optional<OtherRec> seen7;
    if (t10pre)
        PumpAll(r1, ANSWER_MS, [&] {
            for (size_t i = kO.others; i < O.w.others.size(); ++i)
                if (O.w.others[i].id == W1.w.me)
                {
                    seen7 = O.w.others[i];
                    return true;
                }
            return false;
        });
    Check(t10pre && seen7 && Near(seen7->at, P, SAVE_TOL) && seen7->state == STATE_IDLE && seen7->dir == want5.face,
          "[T7] 곁의 사람도 새 자리를 봄 — O 가 받은 W1 의 첫 소식: 자리 " + (seen7 ? P2(seen7->at) : std::string("없음")) + " (기대 P " + P2(P) + " ± 0.01) · 상태 " +
              (seen7 ? S(seen7->state) : std::string("-")) + " (기대 0 멈춤) · 방향 " + (seen7 ? S(seen7->dir) : std::string("-")) + " (기대 " + S(want5.face) +
              " LEFT)" + Pre(t10pre, "T5 에서 옮겨지지 않음"));

    // ── T8 비용은 성공 때 한 번 ──
    std::optional<Rec<MSG_S2C_ACTOR_MP>> mp8;
    int32_t mp8Before = -1;
    for (size_t i = 0; i < kW1.mps; ++i)
        mp8Before = W1.w.mps[i].m.mp;
    Answer a8;
    bool sync8 = false;
    Metrics m8pre, m8;
    if (t10pre)
    {
        PumpAll(r1, ANSWER_MS, [&] { return (mp8 = MpAfterSeq(W1.w, kW1.seq)).has_value(); });
        m8pre = set.Read(mon);
        const Mark k = MarkOf(W1.w);
        UseSkill(W1, idA);   // 곧바로 같은 대상에게 다시
        a8 = WaitAnswer(r1, W1, k, ANSWER_MS);
        PumpAll(r1, NO_SYNC_MS);
        sync8 = SyncSince(W1.w, k).has_value();
        m8 = set.Read(mon);
    }
    const Diff dCast8 = Delta(m5pre, m8, KSkill("mmo_skill_cast_total")), dMoves8 = Delta(m5pre, m8, KSkill("mmo_skill_moves_total"));
    const Diff dCool8 = Delta(m8pre, m8, KReason("mmo_skill_rejected_total", "cooldown"));
    const int32_t maxMp8 = mp8 ? mp8->m.maxMp : -1;
    Check(t10pre && mp8 && mp8Before == maxMp8 && mp8->m.mp == maxMp8 - costMp && IsFail(a8, FAIL_COOLDOWN) && !sync8 && Is(dCast8, 1) && Is(dMoves8, 1) &&
              Is(dCool8, 1),
          "[T8] 비용은 성공 때 한 번 — W1 마력 " + S(mp8Before) + " → 틱 끝 ACTOR_MP " + (mp8 ? S(mp8->m.mp) + "/" + S(maxMp8) : std::string("없음")) +
              " (기대 최대 − costMp " + S(costMp) + ") · 곧바로 다시: " + AnswerText(a8) + " (기대 SKILL_FAIL 2 COOLDOWN) · 둘째 SYNC " + YesNo(sync8) +
              " (기대 없음) · mmo_skill_cast_total{skill=\"9\"} 차이 " + DS(dCast8) + " · mmo_skill_moves_total{skill=\"9\"} 차이 " + DS(dMoves8) +
              " (기대 1 · 1) · rejected{reason=\"cooldown\"} 차이 " + DS(dCool8) + " (기대 1)" + Pre(t10pre, "T5 에서 옮겨지지 않음"));

    // T6 을 T9 앞에 둔다(설계 7-5 는 T9 뒤) — W1 은 T10 에서 멧돼지를 쳐 반격을 받는다(시야 0 몬스터 · MonsterManager.cpp FindAITarget ⑵).
    //   체력 800 ÷ 한 대 8 × 0.48초 ≈ 48초면 쓰러져 마을(맵 0) 시작 구역으로 옮겨진다(Combat.h RespawnsToTown) — T9 · [T5] 반대쪽 기다림이 길면
    //   T6 이 마을 자리를 읽는다(12-16 10판 중 판4: DB (44.90, 40.62) · 맵 0). 끊으면 멧돼지는 때린 사람을 놓는다(MonsterManager.cpp 121줄)
    // 지나간 양 — 첫 판 복도 A 멧돼지의 멈춤(T10 에서 맞기 전까지 · W1 눈)
    if (idA)
        PrintStops(W1.w, idA, r1WatchFrom, atkSentAt ? atkSentAt : NowMs(), 29.6f, 36.9f, "첫 판 복도 A 멧돼지 멈춤 기록(W1 눈 · 맞기 전)");

    // ── T6 저장 ──
    const bool t6pre = t5 || (a5.cast && p5.has_value());
    float dbX = -1, dbY = -1;
    int dbMap = -1;
    bool saved = false;
    std::optional<Pos> back;
    if (t6pre)
    {
        Leave(W1);
        const std::string q = "SELECT x, y, map_id FROM characters WHERE character_id=" + S(W1.id) + ";";
        saved = TestHelp::WaitUntil([&] {
            const auto c = db.Row(GAME_DB, q);
            if (c.size() >= 3)
            {
                dbX = static_cast<float>(std::atof(c[0].c_str()));
                dbY = static_cast<float>(std::atof(c[1].c_str()));
                dbMap = std::atoi(c[2].c_str());
            }
            if (Near({ dbX, dbY }, P, SAVE_TOL) && dbMap == MAP)
                return true;
            ::Sleep(200);
            return false;
        }, DB_WAIT_MS);
        if (Enter(r1, W1, port))
            back = W1.w.meAt;
    }
    Check(t6pre && saved && back && Near(*back, P, SAVE_TOL),
          "[T6] 저장 — W1 끊은 뒤 DB x,y " + P2({ dbX, dbY }) + " · map_id " + S(dbMap) + " (기대 P " + P2(P) + " ± 0.01 · 5) · 다시 들어오니 CREATE_MY_PLAYER 자리 " +
              (back ? P2(*back) : std::string("없음")) + " (기대 P ± 0.01)" + Pre(t6pre, "T5 에서 옮겨지지 않음"));

    // ── T9 큰 몸 대상은 몸 가장자리 밖 한 칸 ──
    std::optional<Mob> M9;
    std::string why9 = "복도 C 황구렁이를 못 봄";
    Pos from9;
    if (idC)
        M9 = WaitStopped(r1, W7, idC,
                         [&](const Mob& m, int64_t age) {
                             return age <= HIT_MAX_AGE_MS && m.at.x >= 33.0f && m.at.x <= 38.0f && InReach(W7.w.meAt, m.at, rSnake, area) &&
                                    Sideways(W7.w.meAt, m.at);
                         },
                         T9_WAIT_MS, 33.0f, std::min(38.0f, W7.w.meAt.x + area + rSnake - RANGE_SLACK), why9);
    Answer a9;
    std::optional<Rec<MSG_S2C_SYNC_POSITION>> p9;
    Spot want9;
    if (M9)
    {
        from9 = W7.w.meAt;
        want9 = Behind(from9, M9->at, rSnake, power);
        const Mark k = MarkOf(W7.w);
        UseSkill(W7, idC);
        PumpAll(r1, ANSWER_MS, [&] {
            const Answer x = AnswerSince(W7.w, k);
            return x.fail || (x.cast && SyncSince(W7.w, k).has_value());
        });
        a9 = AnswerSince(W7.w, k);
        p9 = SyncSince(W7.w, k);
    }
    const Pos P9 = p9 ? Pos{ p9->m.x, p9->m.y } : Pos{};
    Check(M9 && a9.cast && p9 && Near(P9, want9.at, POS_TOL),
          "[T9] 큰 몸 대상은 몸 가장자리 밖 한 칸 — W7 " + P2(from9) + " → 복도 C 황구렁이 M=" + (M9 ? P2(M9->at) : std::string("-")) + "(멈춤 · x 33.0~38.0): 답 " +
              AnswerText(a9) + " · 본인 SYNC_POSITION " + (p9 ? P2(P9) : std::string("없음")) + " (기대 M.x + 반지름 " + F(rSnake) + " + power " + S(power) + " = " +
              (M9 ? P2(want9.at) : std::string("-")) + " ± 0.3)" + (M9 ? "" : " (전제 못 갖춤: " + why9 + ")"));

    // ── [T5] 반대쪽 — 대상 동쪽에서 쓰면 서쪽 뒤로(12-16 돌려보냄 · 머리 주석) ──
    //   W7 은 T9 로 황구렁이 동쪽(M.x + 반지름 + power)에 섰다. 쿨타임이 끝나면 같은 황구렁이에게 다시 쓴다 → 방향 LEFT · 내려설 자리 = M.x − (반지름 + power).
    //   기다림 조건 — 멈춤 · W7 서쪽 · 사거리 안 · 가로 · 내려설 자리가 복도 C 안(한 틱 걸음 몫을 남김). 황구렁이는 시야 0 이고 맞지 않아 W7 을 쫓지 않는다
    const bool t5bPre = M9.has_value() && a9.cast && p9.has_value();
    std::optional<Mob> M5b;
    std::string why5b = "T9 에서 옮겨지지 않음";
    Pos from5b;
    Answer a5b;
    std::optional<Rec<MSG_S2C_SYNC_POSITION>> p5b;
    Spot want5b;
    const float lo5b = CORRIDOR_C.x0 + rSnake + static_cast<float>(power) + RANGE_SLACK;   // 내려설 자리 ≥ 복도 C 서쪽 끝 + 한 틱 몫
    if (t5bPre)
    {
        PumpAll(r1, std::max<int64_t>(0, a9.t + cooldownMs + COOLDOWN_SPARE_MS - NowMs()));   // T9 의 쿨타임
        M5b = WaitStopped(r1, W7, idC,
                          [&](const Mob& m, int64_t age) {
                              return age <= HIT_MAX_AGE_MS && m.at.x < W7.w.meAt.x && m.at.x >= lo5b && InReach(W7.w.meAt, m.at, rSnake, area) &&
                                     Sideways(W7.w.meAt, m.at);
                          },
                          T9_WAIT_MS, lo5b, W7.w.meAt.x - DIR_MARGIN, why5b);
    }
    if (M5b)
    {
        from5b = W7.w.meAt;
        want5b = Behind(from5b, M5b->at, rSnake, power);
        const Mark k = MarkOf(W7.w);
        UseSkill(W7, idC);
        PumpAll(r1, ANSWER_MS, [&] {
            const Answer x = AnswerSince(W7.w, k);
            return x.fail || (x.cast && SyncSince(W7.w, k).has_value());
        });
        a5b = AnswerSince(W7.w, k);
        p5b = SyncSince(W7.w, k);
    }
    const Pos P5b = p5b ? Pos{ p5b->m.x, p5b->m.y } : Pos{};
    Check(M5b && want5b.d == LEFT && a5b.cast && p5b && Near(P5b, want5b.at, POS_TOL),
          "[T5] 반대쪽 뒤 — 대상 동쪽에서 쓰면 대상 서쪽으로 옮겨짐 — W7 " + P2(from5b) + " → 복도 C 황구렁이 M=" + (M5b ? P2(M5b->at) : std::string("-")) +
              "(멈춤 · W7 서쪽 · 사거리 안 · T9 쿨타임 뒤): 답 " + AnswerText(a5b) + " · 본인 SYNC_POSITION " + (p5b ? P2(P5b) : std::string("없음")) +
              " (기대 M.x − 반지름 " + F(rSnake) + " − power " + S(power) + " = " + (M5b ? P2(want5b.at) : std::string("-")) + " ± 0.3)" +
              (t5bPre ? (M5b ? "" : " (전제 못 갖춤: " + why5b + ")") : Pre(false, why5b)));

    // 첫 판 끝 — T16 몫을 적고 끈다
    PumpAll(r1, 300);
    const bool alive1 = up1 && set.Alive(ZONE);
    const double dbFail1 = up1 ? set.MetricSum(mon, "mmo_db_failed_total") : -1;
    for (Agent* a : r1)
        Leave(*a);
    if (up1)
        set.Kill(ZONE);

    // ════════ 둘째 판 — 9번 줄 castMs 400 ════════
    bool castSet = false;
    std::string castRow;
    std::string r2why = "표에 9번 줄 없음 — 둘째 판 안 돎";
    if (has9)
    {
        bool found = false;
        const std::string table = EditRow9(skillOrig, [](std::vector<std::string>& c) {
            if (c.size() < 12)
                c.resize(12);
            c[11] = std::to_string(CAST_MS_ROUND2);
        }, false, found, castRow);
        castSet = found && sb.ReplaceTable("SkillTable.csv", table);
        if (!castSet)
            r2why = "9번 줄 castMs 를 못 바꿈";
    }
    const bool up2 = castSet && set.Start(ZONE, mon, 30000);
    if (castSet && !up2)
        r2why = "castMs 400 표로 존 서버가 안 뜸";
    const Agents r2 = { &W5, &W6 };
    bool in2 = up2;
    for (Agent* a : r2)
        in2 = in2 && Enter(r2, *a, port) && Near(a->w.meAt, a->seat, SAVE_TOL);
    if (up2 && !in2)
        r2why = "W5 · W6 입장 못 함";
    int32_t idA2 = 0, idB2 = 0;
    if (in2)
        PumpAll(r2, ARENA_WAIT_MS, [&] {
            idA2 = FindIn(W5.w, CORRIDOR_A);
            idB2 = FindIn(W6.w, CAGE_B);
            return idA2 && idB2;
        });
    const int64_t r2WatchFrom = NowMs();
    const bool r2ok = in2 && idA2 && idB2;
    if (in2 && !r2ok)
        r2why = "둘째 판 복도 A · 우리 B 멧돼지를 못 봄(5초)";
    if (has9)
        Check(up2 && in2 && r2ok, "둘째 판 준비 — 9번 줄 「" + castRow + "」 · 존 기동 · W5 · W6 입장 · 복도 A #" + S(idA2) + " · 우리 B #" + S(idB2) +
                                     (r2ok ? "" : " — " + r2why));

    // ── T14 castMs 가 있어도 시작 때 막혔으면 바로 거절 ──
    Answer a14;
    int casts14 = -1;
    Diff dStarted14;
    if (r2ok)
    {
        const Metrics pre = set.Read(mon);
        const Mark k = MarkOf(W6.w);
        UseSkill(W6, idB2);
        a14 = WaitAnswer(r2, W6, k, T14_MS);
        PumpAll(r2, NO_SYNC_MS);
        casts14 = CastsSince(W6.w, k);
        dStarted14 = Delta(pre, set.Read(mon), KSkill("mmo_skill_cast_started_total"));
    }
    Check(r2ok && IsFail(a14, WIRE_SKILL_FAIL_BLOCKED) && casts14 == 0 && Is(dStarted14, 0),
          "[T14] castMs 가 있어도 시작 때 막혔으면 바로 거절 — W6 → 우리 B 멧돼지: 300ms 안 답 " + AnswerText(a14) + " (기대 SKILL_FAIL 8) · W6 본인 SKILL_CAST " +
              S(casts14) + "장 (기대 0) · mmo_skill_cast_started_total{skill=\"9\"} 차이 " + DS(dStarted14) + " (기대 0)" + Pre(r2ok, r2why));

    // 둘째 판 기다림 조건 — 멈춤 · x 31.5~33.5 · 사거리 안 · 가로(설계 T12). 배회를 마친 멈춤의 앞쪽(0.12~0.5초)만 — 외우는 400ms 동안 안 걷게(머리 주석)
    auto t12ok = [&](const Mob& m, int64_t age) {
        return age >= IDLE_MIN_AGE_MS && age <= CHANT_MAX_AGE_MS && m.at.x >= 31.5f && m.at.x <= 33.5f && InReach(W5.w.meAt, m.at, rBoar, area) &&
               Sideways(W5.w.meAt, m.at);
    };

    // T13 — 설계 T13 에는 창이 없다: 시작 검사를 지날 자리(사거리 안 · 가로 · 갈 자리가 복도 A 안 — 한 틱 걸음 몫을 남김)면 된다. 걷기로 곧 끊으니 옮겨진 자리는 안 본다
    auto passesStart = [&](const Pos& me, const Mob& m) {
        const Pos land = Behind(me, m.at, rBoar, power).at;
        return InReach(me, m.at, rBoar, area) && Sideways(me, m.at) && land.x >= CORRIDOR_A.x0 + RANGE_SLACK && land.x + RANGE_SLACK < CORRIDOR_A.x1 &&
               In(CORRIDOR_A, land);
    };
    // 첫 시전 — 배회를 마친 멈춤의 앞쪽(0.12~0.5초)이고, 지금 자리와 오른쪽으로 걸어 끊은 뒤 자리(STOP_AFTER_MS 걸음 + 한 틱 몫) 둘 다에서 시작 검사를 지날 자리.
    //   끊고 약 0.85초 뒤의 다시 쓰기 때 멧돼지가 그 자리에 아직 서 있을 가망이 크다(멈춤 1~3초 — 머리 주석)
    auto t13first = [&](const Mob& m, int64_t age) {
        const Pos walked{ W5.w.meAt.x + static_cast<float>(W5.w.speed) * STOP_AFTER_MS / 1000.0f + RANGE_SLACK, W5.w.meAt.y };
        return age >= IDLE_MIN_AGE_MS && age <= CHANT_MAX_AGE_MS && passesStart(W5.w.meAt, m) && passesStart(walked, m);
    };
    // 다시 쓰기 — 멈춤이면 선 지 얼마든 된다(보내기 바로 앞에서 받은 것을 다 반영해 서버의 지난 틱 끝 모습이다 — 처리 틱까지 많아야 한 틱 걷는다)
    auto recastOk = [&](const Mob& m, int64_t) { return passesStart(W5.w.meAt, m); };

    // ── T13 외우다 걸으면 끊기고 안 옮겨짐 ──
    //   한 판 = 첫 시전 → 80ms 뒤 오른쪽으로 걸어 끊음 → 600ms 조용 → 곧바로 다시. 다시 쓰기는 시작 검사를 지날 자리일 때만 보낸다 —
    //   쿨타임이 끝나기 RECAST_SPARE_MS 전까지 그 자리가 안 나오면 그 판은 안 세고 처음부터 다시 한다(최대 T13_ROUNDS 판 · T12 와 같은 꼴).
    //   그보다 늦게 보내면 끊기에 쿨타임이 걸리는 결함도 SKILL_CAST 가 와 못 잡아서다. 끊김 칸(SKILL_CANCEL · SYNC · 마력 · 지표)은 판마다 다 본다
    //   12-16 파일럿: 첫 시전 뒤 멧돼지가 걸어가 6초 동안 사거리 안에 안 선 판이 있었다(마지막 (37.98, 86.02) — 복도 동쪽 끝)
    auto walk5 = [&](uint8_t dir, int quietMs) {
        MoveStart(W5, dir);
        const Pos from = W5.w.meAt;
        PumpAll(r2, STOP_AFTER_MS);
        MoveStop(W5, dir);
        PumpAll(r2, quietMs);
        if (Near(W5.w.meAt, from, 0.001f))   // 본인 섹터 엔트리가 안 왔으면 걸은 만큼 어림한다(사거리 · 방향 가드에만 쓴다)
            W5.w.meAt.x += (dir == RIGHT ? 1.0f : -1.0f) * static_cast<float>(W5.w.speed) * STOP_AFTER_MS / 1000.0f;
    };
    Answer a13, re13;
    std::optional<Rec<MSG_S2C_SKILL_CANCEL>> cc13;
    bool sync13 = false, mp13 = false;
    Diff dCancel13;
    std::string why13 = r2why, whyRe13, skipped13;
    bool t13ran = false, waitFailed13 = false, re13sent = false;
    int64_t wait13 = -1, waitRe13 = -1, spareRe13 = -1;
    int tries13 = 0;
    if (r2ok)
    {
        const int64_t t13Until = NowMs() + T13_WAIT_MS;
        for (int r = 0; r < T13_ROUNDS; ++r)
        {
            a13 = re13 = Answer{};
            cc13.reset();
            sync13 = mp13 = re13sent = false;
            dCancel13 = Diff{};
            whyRe13.clear();
            waitRe13 = spareRe13 = -1;
            const int64_t w0 = NowMs();
            const auto M = WaitStopped(r2, W5, idA2, t13first, static_cast<int>(std::max<int64_t>(0, t13Until - NowMs())), 28.0f, 38.0f, why13);
            wait13 = NowMs() - w0;
            if (!M)
            {
                waitFailed13 = true;
                break;
            }
            t13ran = true;
            ++tries13;
            const Metrics pre = set.Read(mon);
            const Mark k = MarkOf(W5.w);
            UseSkill(W5, idA2);
            a13 = WaitAnswer(r2, W5, k, ANSWER_MS);
            if (!a13.cast)
                break;
            PumpAll(r2, std::max<int64_t>(0, a13.t + CANCEL_DELAY_MS - NowMs()));
            walk5(RIGHT, QUIET_MS);
            cc13 = CancelSince(W5.w, k);
            sync13 = SyncSince(W5.w, k).has_value();
            mp13 = W5.w.mps.size() > k.mps;
            dCancel13 = Delta(pre, set.Read(mon), KReason("mmo_skill_cast_cancelled_total", "move"));
            if (!(cc13 && cc13->m.skillId == SKILL && cc13->m.reason == CANCEL_MOVE && !sync13 && !mp13 && Is(dCancel13, 1)))
                break;   // 끊김이 틀렸다 — 이 판으로 실패를 알린다

            // 곧바로 다시 — 시작 검사를 지날 자리에 서 있을 때만 보낸다(머리 주석)
            const int64_t r0 = NowMs();
            const int64_t reUntil = a13.t + cooldownMs - RECAST_SPARE_MS;
            const auto R = WaitStopped(r2, W5, idA2, recastOk, static_cast<int>(std::max<int64_t>(0, reUntil - r0)), 28.0f, 38.0f, whyRe13);
            waitRe13 = NowMs() - r0;
            if (R)
            {
                re13sent = true;
                spareRe13 = a13.t + cooldownMs - NowMs();   // 보낸 순간 — 끊기에 쿨타임이 걸렸다면 남았을 시간
                const Mark kRe = MarkOf(W5.w);
                UseSkill(W5, idA2);
                re13 = WaitAnswer(r2, W5, kRe, ANSWER_MS);
                // 이 외우기는 왼쪽으로 걸어 끊는다 — 옮겨지면 W5 가 멧돼지 동쪽으로 가 T12 의 「뒤」가 뒤집히고, 쿨타임이 T12 를 8초 늦춘다
                if (re13.cast)
                    walk5(LEFT, 300);
                break;
            }
            // 다시 쓰기 자리가 안 나옴 — 이 판은 안 센다. 오른쪽으로 걸은 만큼 왼쪽으로 돌아가 다음 판 · T12 의 자리(설계 W5 자리)를 지킨다
            skipped13 += " · 판" + S(r + 1) + " 안 셈(다시 쓰기 자리를 " + S(waitRe13) + "ms 동안 못 갖춤 — " + whyRe13 + ")";
            walk5(LEFT, 300);
        }
    }
    Check(t13ran && a13.cast && cc13 && cc13->m.skillId == SKILL && cc13->m.reason == CANCEL_MOVE && !sync13 && !mp13 && Is(dCancel13, 1) && re13sent && re13.cast,
          "[T13] 외우다 걸으면 끊기고 안 옮겨짐 — W5 → 복도 A 멧돼지(판 " + S(tries13) + " · 센 판 첫 기다림 " + S(wait13) + "ms): 시작 답 " + AnswerText(a13) +
              " · 80ms 뒤 걷기 → SKILL_CANCEL " + (cc13 ? "스킬 " + S(cc13->m.skillId) + " · 까닭 " + S(cc13->m.reason) : std::string("없음")) +
              " (기대 스킬 9 · 0 MOVE) · 그 뒤 600ms 동안 본인 SYNC " + YesNo(sync13) + " · ACTOR_MP " + YesNo(mp13) +
              " (기대 없음 · 없음) · mmo_skill_cast_cancelled_total{reason=\"move\"} 차이 " + DS(dCancel13) + " (기대 1) · 곧바로 다시(시작 검사를 지날 자리를 " +
              S(waitRe13) + "ms 기다려 보냄 · 끊기에 쿨타임이 걸렸다면 " + S(spareRe13) + "ms 남았을 때): " +
              (re13sent ? AnswerText(re13) : std::string("안 보냄")) + " (기대 SKILL_CAST — 끊기면 쿨타임 안 걸림)" + skipped13 +
              (r2ok ? (waitFailed13 ? " (전제 못 갖춤: " + why13 + ")" : "") : Pre(false, r2why)));

    // ── T12 castMs 가 있으면 다 외운 뒤 옮겨짐 · 비용은 끝에 ──
    struct Round12
    {
        bool started = false, finished = false, endFail = false, moved = false;
        uint8_t startReason = 0, endReason = 0;
        int64_t dt = -1;        // t1 − ts — 본인 SYNC 를 받은 시각 − USE_SKILL 을 보낸 시각(아래 주석)
        int64_t castLag = -1;   // SKILL_CAST 를 받은 시각 − 보낸 시각(지나간 양 — 서버 Nagle 로 늦게 오는지)
        int64_t dtCast = -1;    // t1 − t0 — 설계가 적은 잣대(SKILL_CAST 받은 시각부터). 찍기만 한다
        bool mpBetween = false;
        int32_t mpBefore = -1, mpAfter = -1;
        Pos M, P;
        Spot want;
        std::string note;
    };
    std::vector<Round12> rounds;
    std::optional<Round12> counted;
    int chants = 0, finishes = 0;
    Metrics m12pre, m12;
    std::string why12 = r2why;
    if (r2ok)
    {
        m12pre = set.Read(mon);
        const int64_t t12Until = NowMs() + T12_WAIT_MS;
        for (int r = 0; r < T12_ROUNDS && !counted; ++r)
        {
            Round12 rd;
            std::string why;
            const auto M = WaitStopped(r2, W5, idA2, t12ok, static_cast<int>(std::max<int64_t>(0, t12Until - NowMs())), 31.5f, 33.5f, why);
            if (!M)
            {
                rd.note = "멈춘 멧돼지를 못 기다림 — " + why;
                rounds.push_back(rd);
                break;
            }
            rd.M = M->at;
            rd.want = Behind(W5.w.meAt, M->at, rBoar, power);
            rd.mpBefore = LastMp(W5.w);
            const Mark k = MarkOf(W5.w);
            UseSkill(W5, idA2);
            const int64_t ts = NowMs();
            const Answer a = WaitAnswer(r2, W5, k, ANSWER_MS);
            if (!a.cast)
            {
                rd.startReason = a.reason;
                rd.note = "시작 답 " + AnswerText(a);
                rounds.push_back(rd);
                continue;   // 시작 거절 — 아무것도 안 뗐다. 안 세고 바로 다시
            }
            ++chants;
            rd.started = true;
            const auto c = CastSince(W5.w, k);
            PumpAll(r2, T12_MAX_MS + 500, [&] { return SyncSince(W5.w, k) || FailSince(W5.w, k) || CancelSince(W5.w, k); });
            const auto sy = SyncSince(W5.w, k);
            const auto fl = FailSince(W5.w, k);
            const uint64_t endSeq = sy ? sy->seq : fl ? fl->seq : W5.w.seq;
            rd.moved = MobMovedSince(W5.w, idA2, k, endSeq);
            if (sy)
            {
                ++finishes;
                rd.finished = true;
                rd.P = { sy->m.x, sy->m.y };
                // 외운 시간은 USE_SKILL 을 보낸 시각(ts)부터 잰다 — 설계는 SKILL_CAST 를 받은 시각(t0)부터였는데, 서버는 Nagle 을 켜 두어(IOCPServer.cpp 635줄)
                //   작은 시전 방송이 봇의 지연 ACK(Windows 최대 200ms)를 기다렸다 늦게 올 수 있다 — 12-16 10판 중 두 판이 t1−t0 287 · 180ms 로 짧게 잡혔다.
                //   서버는 보낸 뒤에 받아 그 틱부터 10틱을 센다(틱은 몰아 돌지 않는다 · GameServer.cpp 407줄) — 그래서 t1 − ts ≥ 10틱이고 범위 360~1500ms 는 그대로 쓴다
                rd.dt = sy->t - ts;
                rd.castLag = c->t - ts;
                rd.dtCast = sy->t - c->t;
                std::optional<Rec<MSG_S2C_ACTOR_MP>> after;
                PumpAll(r2, ANSWER_MS, [&] { return (after = MpAfterSeq(W5.w, sy->seq)).has_value(); });
                rd.mpAfter = after ? after->m.mp : -1;
                for (const auto& x : W5.w.mps)
                    rd.mpBetween = rd.mpBetween || (x.seq > k.seq && x.seq < sy->seq);   // 보낸 뒤부터 — SKILL_CAST 가 늦게 와도 그 사이 마력 알림을 놓치지 않게
            }
            else if (fl)
            {
                rd.endFail = true;
                rd.endReason = fl->m.reason;
            }
            rounds.push_back(rd);
            if (!rd.moved)
            {
                counted = rd;
                break;
            }
            // 외우는 동안 멧돼지가 걸었다 — 이 판은 안 센다. 옮겼으면 쿨타임 뒤, 끝에서 거절이면 바로 다시
            if (rd.finished)
                PumpAll(r2, cooldownMs + 400);
        }
        m12 = set.Read(mon);
        if (!counted && (rounds.empty() || !rounds.back().note.empty()))
            why12 = rounds.empty() ? "판을 못 돎" : rounds.back().note;
    }
    const Diff dStarted12 = Delta(m12pre, m12, KSkill("mmo_skill_cast_started_total"));
    const Diff dCast12 = Delta(m12pre, m12, KSkill("mmo_skill_cast_total")), dMoves12 = Delta(m12pre, m12, KSkill("mmo_skill_moves_total"));
    std::string roundsNote;
    for (size_t i = 0; i < rounds.size(); ++i)
    {
        const Round12& rd = rounds[i];
        roundsNote += " · 판" + S(static_cast<int64_t>(i + 1)) + ": ";
        if (!rd.started)
        {
            roundsNote += rd.note;
            continue;
        }
        roundsNote += "M " + P2(rd.M) + " → ";
        if (rd.finished)
            roundsNote += "SYNC " + P2(rd.P) + " (기대 " + P2(rd.want.at) + ") · t1−ts " + S(rd.dt) + "ms(SKILL_CAST 는 보낸 뒤 " + S(rd.castLag) + "ms 에 옴 · t1−t0 " + S(rd.dtCast) + "ms) · 마력 " + S(rd.mpBefore) + "→" + S(rd.mpAfter) +
                          (rd.mpBetween ? " · 외우는 동안 ACTOR_MP 옴" : "");
        else if (rd.endFail)
            roundsNote += "끝에서 SKILL_FAIL " + S(rd.endReason) + " " + FailName(rd.endReason);
        else
            roundsNote += "끝 답 없음";
        roundsNote += rd.moved ? " · 외우는 동안 멧돼지가 걸어 안 셈" : " · 셈";
    }
    const bool ok12 = counted && counted->finished && counted->dt >= T12_MIN_MS && counted->dt <= T12_MAX_MS && !counted->mpBetween && counted->mpBefore >= 0 &&
                      counted->mpAfter == counted->mpBefore - costMp && Near(counted->P, counted->want.at, POS_TOL);
    Check(r2ok && ok12 && Is(dStarted12, chants) && finishes >= 1 && Is(dCast12, finishes) && Is(dMoves12, finishes),
          "[T12] castMs 가 있으면 다 외운 뒤 옮겨짐 · 비용은 끝에 — W5 → 복도 A 멧돼지(멈춤 · x 31.5~33.5)" + (rounds.empty() ? std::string(" · 판 없음") : roundsNote) +
              " (기대 센 판: SYNC 가 M + 반지름 + power ± 0.3 · t1−ts(보낸 시각부터) 360~1500ms · 보낸 뒤 SYNC 까지 ACTOR_MP 없음 · 마력 −" + S(costMp) +
              ") · mmo_skill_cast_started_total{skill=\"9\"} 차이 " + DS(dStarted12) + " (기대 = 외운 판 " + S(chants) + ") · cast 차이 " + DS(dCast12) +
              " · moves 차이 " + DS(dMoves12) + " (기대 = 다 외워 옮긴 판 " + S(finishes) + " — 한 판이면 1)" + (r2ok ? (counted ? "" : " (전제 못 갖춤: " + why12 + ")") : Pre(false, r2why)));

    if (idA2)
        PrintStops(W5.w, idA2, r2WatchFrom, NowMs(), 31.5f, 33.5f, "둘째 판 복도 A 멧돼지 멈춤 기록(W5 눈)");

    // 둘째 판 끝 — T16 몫
    const bool alive2 = up2 && set.Alive(ZONE);
    const double dbFail2 = up2 ? set.MetricSum(mon, "mmo_db_failed_total") : -1;
    for (Agent* a : r2)
        Leave(*a);
    if (up2)
        set.Kill(ZONE);

    // ════════ 셋째 판 — T15 표 읽기가 move 줄의 짝 규칙을 지킴 ════════
    //   사본마다 원래 표에서 9번 줄 한 곳만 바꾼다(줄이 없으면 — 구현 전 — 설계 줄을 바꿔 덧붙인다: 「모르는 effect」로 거부해 문구가 달라 실패)
    struct Variant
    {
        const char* label;
        std::function<void(std::vector<std::string>&)> edit;
        std::string expect;
    };
    const Variant variants[] = {
        { "⒜ power 4", [](std::vector<std::string>& c) { c[5] = "4"; }, "move 의 power(대상 몸 뒤 칸 수) 4 는 1~3" },
        { "⒝ target 칸 front(area 그대로)", [](std::vector<std::string>& c) { c[2] = "front"; }, "move 는 target target 이어야" },
        { "⒞ user 칸 monster + job 칸 비움", [](std::vector<std::string>& c) { c[9] = "monster"; c[10] = ""; }, "move 는 user player 여야" },
    };
    for (const Variant& v : variants)
    {
        bool found = false;
        std::string row;
        const std::string table = EditRow9(skillOrig, v.edit, true, found, row);
        const bool swapped = sb.ReplaceTable("SkillTable.csv", table);
        DWORD code = 0;
        const bool refused = swapped && set.ExpectBootFail(ZONE, mon, BOOT_FAIL_MS, code);
        if (set.Alive(ZONE))   // 거부 안 하고 떴으면 다음 사본이 같은 포트로 못 뜬다 — 여기서 끈다
            set.Kill(ZONE);
        const std::string log = swapped ? set.Log(ZONE) : std::string{};
        const bool said = log.find(v.expect) != std::string::npos;
        std::string firstError;
        if (!said)
        {
            const size_t at = log.find("[SkillTable]");
            if (at != std::string::npos)
                firstError = log.substr(at, std::min<size_t>(log.find('\n', at) - at, 220));
        }
        // 거부한 표가 SkillTable 하나뿐인가 — 그 줄의 거부를 통과로 바꾸면 SkillTable 이 표를 반만 읽고 「성공」해 뒤 표가 대신 거부한다(머리 주석)
        int skillErrors = 0;
        std::string otherErrors;
        for (const std::string& tag : ErrorTags(log))
        {
            if (tag == "SkillTable")
                ++skillErrors;
            else
                otherErrors += (otherErrors.empty() ? "" : " · ") + tag;
        }
        const bool onlySkill = skillErrors >= 1 && otherErrors.empty();
        Check(refused && said && onlySkill, std::string("[T15] 표 읽기가 move 줄의 짝 규칙을 지킴 ") + v.label + " 「" + row + "」 → 기동 거부 " + (refused ? "함" : "안 함") +
                                   " (끝값 " + S(static_cast<int32_t>(code)) + ") · 로그에 「" + v.expect + "」 " + (said ? "있음" : "없음") +
                                   (firstError.empty() ? "" : " — 대신 「" + firstError + "」") + " · 오류 줄 이름표 SkillTable " + S(skillErrors) + "줄 · 다른 표 " +
                                   (otherErrors.empty() ? std::string("0줄") : "「" + otherErrors + "」") + " (기대 1줄 이상 · 0줄 — 다른 표가 대신 거부한 것이 아니게)" +
                                   (found ? "" : " (표에 9번 줄이 없어 설계 줄을 바꿔 덧붙임)"));
    }
    sb.ReplaceTable("SkillTable.csv", skillOrig);

    // ════════ T16 공통 ════════
    int mismatch = 0;
    std::string mismatchNote;
    for (const Agent* a : everyone)
    {
        mismatch += a->bot.SizeMismatch();
        if (a->bot.SizeMismatch())
            mismatchNote += std::string(" · ") + a->name + " " + a->bot.MismatchNote();
    }
    Check(mismatch == 0, "[T16] 크기가 어긋난 패킷 0 — 봇 여덟 합 " + S(mismatch) + mismatchNote);
    Check(alive1 && (!up2 || alive2), "[T16] 판마다 존 서버가 끝까지 살아 있음 — 첫 판 " + std::string(alive1 ? "살아 있음" : up1 ? "죽음" : "안 뜸") + " · 둘째 판 " +
                                          (up2 ? (alive2 ? "살아 있음" : "죽음") : "안 돎(" + r2why + ")"));
    Check(dbFail1 == 0 && (!up2 || dbFail2 == 0), "[T16] mmo_db_failed_total 합 0 — 첫 판 " + S(static_cast<int64_t>(dbFail1)) + " · 둘째 판 " +
                                                    (up2 ? S(static_cast<int64_t>(dbFail2)) : std::string("안 돎")) + " (-1 = 못 읽음)");

    const int rc = TestHelp::Finish("bot_skill_blink");
    if (rc != 0)
    {
        std::printf("--- 마지막 존 로그 끝\n%s\n", Tail(set.Log(ZONE)).c_str());
        sb.Keep();
    }
    return rc;
}
