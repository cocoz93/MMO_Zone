// 봇 테스트 5-b — 더미 QA (공정의 QA 단계 본체). 부하 더미(MMOStressClient) 수백 명을 격리 서버에 몇 분 붙이고 판정은 기계가 낸다
//   사람이 화면을 보며 「이상 없어 보임」을 고르던 자리를 숫자 판정으로 바꾼다. 판정마다 옆에 「지나간 양」을 같이 찍는다 —
//   0 은 「없었다」와 「못 읽었다」를 안 가른다(지표가 안 읽혀도 0 이 나온다)
//   판정: 서버 생존 · 덤프 0 · 오류 로그 0 · 더미 다 들어옴 · 서버가 끊은 더미 0 · 패킷 해석 실패 0 · 틱 지연 상한 안 · DB 실패 · 유실 0
//   크기: BOTTEST_QA_CLIENTS(기본 300) · BOTTEST_QA_SEC(기본 120) — 실측(부하 한계)이 아니라 「돌려도 깨지는 게 없나」를 보는 크기다
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

#include "ServerSet.h"

using namespace BotTest;
using TestHelp::Check;
namespace fs = std::filesystem;

namespace
{
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr const char* DUMMY = "MMOStressClient.exe";
    constexpr int SAMPLE_MS = 10000;
    // 틱 판정 — 틱 일 시간(mmo_tick_duration_seconds)이 틱 주기 40ms(MMOStressConfig TickIntervalMs · 서버 틱)를 넘으면 다음 틱이 밀린다.
    //   0.1% = 120초 창(틱 약 2,930)에 2번까지 · 30초 창(약 730)이면 0번. 200ms(히스토그램 맨 위 경계 · 5틱)를 넘는 틱은 사람이 끊김으로 느껴 하나도 안 된다
    //   12-10 처음 값 1%(30번)는 근거 없이 정했고, 통과 실행 3번(창 안 틱 2,939 · 733 · 734)에서 40ms 넘음이 0번이라 2분에 20번 밀리는 결함도 통과시켰다 → 조임
    constexpr double OVER_PERIOD_SHARE_MAX = 0.001;

    int EnvInt(const char* name, int fallback)
    {
        char v[32]{};
        const DWORD n = ::GetEnvironmentVariableA(name, v, sizeof(v));   // getenv 는 경고(C4996)가 오류로 막힌다
        return (n > 0 && n < sizeof(v)) ? std::atoi(v) : fallback;
    }

    std::string S(double v)
    {
        char b[32];
        std::snprintf(b, sizeof(b), "%.0f", v);
        return b;
    }

    // 틱 히스토그램 누적값 — 경계 0.04 초(40ms) 이하 · 0.2 초 이하 · 전체
    struct Ticks
    {
        double upTo40 = -1, upTo200 = -1, all = -1;
    };

    Ticks ReadTicks(const ServerSet& set, int mon)
    {
        const Metrics m = set.Read(mon);
        Ticks t;
        for (const auto& [k, v] : m)
        {
            if (k == "mmo_tick_duration_seconds_bucket{le=\"0.04\"}") t.upTo40 = v;
            if (k == "mmo_tick_duration_seconds_bucket{le=\"0.2\"}") t.upTo200 = v;
            if (k == "mmo_tick_duration_seconds_count") t.all = v;
        }
        return t;
    }

    // 로그에서 그 등급 줄 수 — spdlog 꼴 「[시각] [error] [파일:줄] 본문」(Logger.cpp set_pattern)
    int CountLevel(const std::string& log, const std::string& level, std::string& first)
    {
        int n = 0;
        const std::string tag = "] [" + level + "] ";
        for (size_t pos = log.find(tag); pos != std::string::npos; pos = log.find(tag, pos + 1))
        {
            if (++n <= 3)
            {
                const size_t start = log.rfind('\n', pos);
                const size_t end = log.find('\n', pos);
                first += "\n    " + log.substr(start == std::string::npos ? 0 : start + 1,
                                               (end == std::string::npos ? log.size() : end) - (start == std::string::npos ? 0 : start + 1));
            }
        }
        return n;
    }

    int CountLines(const std::string& s)
    {
        int n = 0;
        for (char c : s)
            n += (c == '\n');
        return n;
    }
}

int main()
{
    const int clients = EnvInt("BOTTEST_QA_CLIENTS", 300);
    const int seconds = EnvInt("BOTTEST_QA_SEC", 120);

    Sandbox sb("dummy_qa");
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);   // 더미는 개발용 입장(번호 0 = 서버가 붙임 · DummyClient.cpp)
    sb.Ini("MMOStressConfig.ini", "Connection", "Port", sb.P().zone);
    sb.Ini("MMOStressConfig.ini", "Connection", "ClientCount", clients);
    sb.Ini("MMOStressConfig.ini", "Connection", "ClientsPerThread", clients);
    sb.Ini("MMOStressConfig.ini", "Monitor", "MonitorPort", sb.P().dummyMon);
    sb.Ini("MMOStressConfig.ini", "Test", "TestDurationSec", 0);   // 끝은 이 테스트가 정한다
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty(), "격리 폴더 준비 — 더미 " + std::to_string(clients) + "명 · " + std::to_string(seconds) + "초");

    ServerSet set(sb);
    const int mon = sb.P().zoneMon;
    const int dmon = sb.P().dummyMon;
    const bool zoneUp = set.Start(ZONE, mon, 30000);
    const bool dummyUp = zoneUp && set.Start(DUMMY, dmon, 20000);
    Check(zoneUp && dummyUp, "존 서버 · 더미 기동");
    if (!zoneUp || !dummyUp)
    {
        sb.Keep();
        return TestHelp::Finish("bot_dummy_qa");
    }

    // 다 들어올 때까지(램프업) — 판정 창은 그 뒤부터. 기동 · 입장의 무거운 틱을 창에서 뺀다
    const bool allIn = TestHelp::WaitUntil([&] { return set.Metric(mon, "mmo_players_ingame", 0) >= clients || !set.Alive(ZONE); }, 60000);
    Check(allIn && set.Alive(ZONE), "더미 다 들어옴 — 게임 안 " + S(set.Metric(mon, "mmo_players_ingame")) + "명 (기대 " + std::to_string(clients) + ")");

    const Ticks t0 = ReadTicks(set, mon);
    const double moves0 = set.Metric(dmon, "mmo_dummy_move_start_total", 0);
    bool zoneAlive = true, dummyAlive = true;
    double queueMax = 0;
    for (int elapsed = 0; elapsed < seconds * 1000; elapsed += SAMPLE_MS)
    {
        ::Sleep(SAMPLE_MS);
        zoneAlive = zoneAlive && set.Alive(ZONE);
        dummyAlive = dummyAlive && set.Alive(DUMMY);
        if (!zoneAlive)
            break;
        const double q = set.MetricSum(mon, "mmo_db_queue_depth", 0);
        queueMax = q > queueMax ? q : queueMax;
        std::printf("  [진행] %3d초 · 게임 안 %s명 · 서버가 끊은 더미 %s · DB 큐 %s\n", (elapsed + SAMPLE_MS) / 1000,
                    S(set.Metric(mon, "mmo_players_ingame")).c_str(), S(set.Metric(dmon, "mmo_dummy_disconnect_from_server_total")).c_str(), S(q).c_str());
    }
    const Ticks t1 = ReadTicks(set, mon);

    // ── 판정 ──
    Check(zoneAlive, "존 서버가 끝까지 살아 있음");
    Check(dummyAlive, "더미 클라가 끝까지 살아 있음");

    int dumps = 0;
    std::error_code ec;
    if (fs::exists(sb.Bin() / "CrashDump", ec))
        for (const auto& e : fs::directory_iterator(sb.Bin() / "CrashDump", ec))
            dumps += e.path().extension() == ".dmp";
    Check(dumps == 0, "크래시 덤프 0 (" + std::to_string(dumps) + ")");

    const std::string log = set.Log(ZONE);
    std::string firstErrors;
    const int errors = CountLevel(log, "error", firstErrors) + CountLevel(log, "critical", firstErrors);
    Check(errors == 0 && CountLines(log) > 0, "존 로그 error · critical 0 (" + std::to_string(errors) + "줄 / 지나간 " + std::to_string(CountLines(log)) + "줄)" + firstErrors);

    const double connects = set.Metric(dmon, "mmo_dummy_connect_total");
    const double connectFail = set.Metric(dmon, "mmo_dummy_connect_fail_total");
    const double cut = set.Metric(dmon, "mmo_dummy_disconnect_from_server_total");
    const double moves = set.Metric(dmon, "mmo_dummy_move_start_total") - moves0;
    const double recv = set.Metric(dmon, "mmo_dummy_recv_packets_total");
    Check(connects >= clients && connectFail == 0, "접속 " + S(connects) + " · 접속 실패 " + S(connectFail) + " (기대 " + std::to_string(clients) + " 이상 · 0)");
    Check(cut == 0 && moves > 0, "서버가 끊은 더미 0 (" + S(cut) + " / 창 안 걷기 " + S(moves) + "번)");
    const double parseFail = set.Metric(dmon, "mmo_dummy_packet_parse_fail_total");
    const double overflow = set.Metric(dmon, "mmo_dummy_recv_buffer_overflow_total");
    const double sendErr = set.Metric(dmon, "mmo_dummy_send_error_total");
    Check(parseFail == 0 && overflow == 0 && sendErr == 0 && recv > 0,
          "패킷 해석 실패 · 받기 넘침 · 보내기 오류 0 (" + S(parseFail) + " · " + S(overflow) + " · " + S(sendErr) + " / 받은 패킷 " + S(recv) + ")");

    // 서버가 버린 패킷(크기 미달 · 등록 안 된 번호) — 끊지도 로그를 남기지도 않고 오류 수만 센다(GameServer.cpp OnReceived)
    //   12-10 일부러 틀리기 ④(채팅 최소 크기를 틀리게 → 채팅이 전부 버려짐)가 이 칸 없이 12/12 로 통과해서 더함. -1 = 못 읽음
    const double dropped = set.MetricSum(mon, "mmo_packet_errors_total");
    const double serverRecv = set.MetricSum(mon, "mmo_recv_packets_total");
    Check(dropped == 0 && serverRecv > 0, "서버가 버린 패킷 0 (" + S(dropped) + " / 서버가 받은 패킷 " + S(serverRecv) + ")");

    const double ticks = t1.all - t0.all;
    const double over40 = (t1.all - t1.upTo40) - (t0.all - t0.upTo40);
    const double over200 = (t1.all - t1.upTo200) - (t0.all - t0.upTo200);
    const bool tickRead = t0.all >= 0 && t1.upTo40 >= 0 && t1.upTo200 >= 0;
    Check(tickRead && ticks > 0 && over40 <= ticks * OVER_PERIOD_SHARE_MAX && over200 == 0,
          "틱 지연 — 40ms 넘음 " + S(over40) + " · 200ms 넘음 " + S(over200) + " / 창 안 틱 " + S(ticks) + " (기대 " + S(std::floor(ticks * OVER_PERIOD_SHARE_MAX)) + "번(0.1%) 이하 · 0)");

    Check(set.MetricSum(mon, "mmo_db_failed_total") == 0 && set.MetricSum(mon, "mmo_db_save_lost_total") == 0,
          "DB 실패 · 유실 0 (DB 큐 최대 " + S(queueMax) + ")");

    const int rc = TestHelp::Finish("bot_dummy_qa");
    if (rc != 0)
    {
        const std::string tail = log.size() > 1500 ? log.substr(log.size() - 1500) : log;
        std::printf("--- 존 로그 끝\n%s\n", tail.c_str());
        sb.Keep();
    }
    return rc;
}
