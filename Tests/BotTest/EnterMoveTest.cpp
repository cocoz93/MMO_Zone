// 봇 테스트 1 — 입장 · 시야 · 이동. 개발용 입장으로 둘이 들어와 A 가 걷고 멈추는 걸 B 가 본다
//   존 하나만 띄운다(계정·캐릭터·월드 서버 없이) — [Zone] AllowDevEnter=1
//   보는 것: DB 에 심은 자리에 나타나나 · 남이 보이나 · 걷기 시작/멈춤이 남에게 가나 · 받은 패킷 크기가 구조체와 같나
#include <cmath>
#include <cstdio>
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
    constexpr int TEST_NO = 1;                    // 캐릭터 번호 대역 900,000,001,000 ~ (Db.h TestCharacterId)
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr float START_X = 30.0f;               // 마을 1 의 걸을 수 있는 칸 — JS 테스트 네 곳이 같은 자리(setRowFull(…, 30, 30, 1, …))
    constexpr float START_Y = 30.0f;
    constexpr int WAIT_MS = 5000;                  // 한 응답을 기다리는 시한 — 틱 40ms 의 백 배를 넘는다
    constexpr int WALK_MS = 600;                   // 걷는 시간 — 12-10 실측 6.8칸(30→36.8). 0.5칸 판정에 넉넉하고 오른쪽 끝(x≈60)에 안 닿는다
    constexpr uint8_t RIGHT = 4;                   // Direction::RIGHT (MMOServer/MMOServer/Actor.h)
    constexpr uint8_t STATE_IDLE = 0;              // MoveState::IDLE
    constexpr uint8_t STATE_MOVING = 1;            // MoveState::MOVING

    int g_badSector = 0;
    std::string g_lastSeen = "없음";

    // 섹터 묶음에서 id 의 엔트리 중 조건에 맞는 첫 것 — 길이가 깨진 묶음은 센다
    std::optional<SectorUpdateEntry> FindEntry(Bot& bot, int32_t id, int ms, const std::function<bool(const SectorUpdateEntry&)>& pred)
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
                char note[96];
                std::snprintf(note, sizeof(note), "x=%.2f y=%.2f 방향=%d 상태=%d", DequantizePos(e.qx), DequantizePos(e.qy),
                              UnpackDir(e.dirState), UnpackState(e.dirState));
                g_lastSeen = note;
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

    // 둘 다 받으며 기다린다 — 잠만 자면 서버가 보낸 것이 소켓에 쌓이기만 한다
    void Idle(Bot& a, Bot& b, int ms)
    {
        const auto never = [](const Packet&) { return false; };
        for (int t = 0; t < ms; t += 20)
        {
            a.WaitAny(10, never);
            b.WaitAny(10, never);
        }
    }

    std::string Tail(const std::string& s, size_t n = 1500)
    {
        return s.size() > n ? s.substr(s.size() - n) : s;
    }
}

int main()
{
    Sandbox sb("enter_move");
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty(), "격리 폴더 준비 (복사 · 포트 · 시험 DB · 개발용 입장)");

    Db db;
    const int64_t idA = TestCharacterId(TEST_NO, 1);
    const int64_t idB = TestCharacterId(TEST_NO, 2);
    const std::string a = std::to_string(idA), b = std::to_string(idB);
    std::string err;
    const bool seeded = db.Exec(GAME_DB,
        "DELETE FROM characters WHERE character_id IN (" + a + "," + b + ");\n"
        "INSERT INTO characters (character_id, x, y, map_id, level, exp) VALUES (" + a + ",30,30,1,1,0),(" + b + ",31,30,1,1,0);\n",
        &err);
    Check(seeded, "시험 캐릭터 두 줄 심기 (30,30)·(31,30) 마을 1 " + err);

    ServerSet set(sb);
    const bool up = set.Start("MMOServer.exe", sb.P().zoneMon, 30000);
    Check(up, "존 서버 기동 (/metrics 응답 · 포트 " + std::to_string(sb.P().zone) + ")");
    if (!seeded || !up)
    {
        std::printf("--- 존 로그 끝\n%s\n", Tail(set.Log("MMOServer.exe")).c_str());
        sb.Keep();
        return TestHelp::Finish("bot_enter_move");
    }

    Bot botB, botA;
    Check(botB.Connect(sb.P().zone) && botB.EnterDev(idB), "B 접속 · 입장 요청");
    const auto myB = botB.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS);
    Check(myB.has_value(), "B 내 캐릭터 생성 받음");
    Check(botA.Connect(sb.P().zone) && botA.EnterDev(idA), "A 접속 · 입장 요청");
    const auto myA = botA.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS);
    Check(myA.has_value(), "A 내 캐릭터 생성 받음");
    if (!myA || !myB)
    {
        sb.Keep();
        return TestHelp::Finish("bot_enter_move");
    }

    char at[64];
    std::snprintf(at, sizeof(at), "받은 (%.2f, %.2f)", myA->x, myA->y);
    Check(std::fabs(myA->x - START_X) < 0.01f && std::fabs(myA->y - START_Y) < 0.01f, std::string("A 가 DB 에 심은 자리에 나타남 ") + at);

    const int32_t pidA = myA->playerId;
    const auto seen = botB.WaitFor<MSG_S2C_CREATE_OTHER_PLAYER>(WAIT_MS, [&](const MSG_S2C_CREATE_OTHER_PLAYER& m) {
        return m.entry.playerId == pidA;
    });
    Check(seen.has_value(), "B 가 A 의 등장을 봄 (CREATE_OTHER_PLAYER)");

    MSG_C2S_MOVE_START mv{};
    mv.direction = RIGHT;
    mv.x = myA->x;
    mv.y = myA->y;
    Check(botA.Send(mv, MsgType::C2S_MOVE_START), "A 오른쪽으로 걷기 시작 보냄");
    const auto moving = FindEntry(botB, pidA, WAIT_MS, [](const SectorUpdateEntry& e) {
        return UnpackState(e.dirState) == STATE_MOVING && UnpackDir(e.dirState) == RIGHT;
    });
    Check(moving.has_value(), "B 가 A 의 걷기 시작을 봄 (섹터 묶음 · 오른쪽 · 이동 중) 마지막 " + g_lastSeen);

    Idle(botA, botB, WALK_MS);

    MSG_C2S_MOVE_STOP st{};
    st.direction = RIGHT;
    st.x = myA->x;   // 서버는 정지 좌표를 안 받는다(MoveHandler.cpp RecvMoveStop) — 서버가 걸린 만큼이 결과다
    st.y = myA->y;
    Check(botA.Send(st, MsgType::C2S_MOVE_STOP), "A 멈춤 보냄");
    const auto stopped = FindEntry(botB, pidA, WAIT_MS, [&](const SectorUpdateEntry& e) {
        return UnpackState(e.dirState) == STATE_IDLE && DequantizePos(e.qx) > myA->x + 0.5f;
    });
    Check(stopped.has_value(), "B 가 A 의 멈춤을 봄 — 오른쪽으로 0.5칸 넘게 감. 마지막 " + g_lastSeen);
    if (stopped)
        Check(std::fabs(DequantizePos(stopped->qy) - myA->y) < 0.1f, "세로 자리는 그대로");

    Check(botA.SizeMismatch() == 0 && botB.SizeMismatch() == 0,
          "받은 고정 길이 패킷 크기 = 구조체 크기 " + botA.MismatchNote() + botB.MismatchNote());
    Check(g_badSector == 0, "섹터 묶음 길이 = 머리 + count × 9B (깨진 묶음 " + std::to_string(g_badSector) + ")");
    Check(!botA.Closed() && !botB.Closed(), "둘 다 끊기지 않음");
    Check(set.Alive("MMOServer.exe"), "서버가 끝까지 살아 있음");

    const int rc = TestHelp::Finish("bot_enter_move");
    if (rc != 0)
    {
        std::printf("--- 존 로그 끝\n%s\n", Tail(set.Log("MMOServer.exe")).c_str());
        sb.Keep();
    }
    return rc;
}
