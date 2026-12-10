// 봇 테스트 5-b — 더미 QA (공정의 QA 단계 본체). 부하 더미(MMOStressClient) 수백 명을 격리 서버에 몇 분 붙이고 판정은 기계가 낸다
//   사람이 화면을 보며 「이상 없어 보임」을 고르던 자리를 숫자 판정으로 바꾼다. 판정마다 옆에 「지나간 양」을 같이 찍는다 —
//   0 은 「없었다」와 「못 읽었다」를 안 가른다(지표가 안 읽혀도 0 이 나온다)
//   판정: 서버 생존 · 덤프 0 · 오류 로그 0 · 더미 다 들어옴 · 서버가 끊은 더미 0 · 패킷 해석 실패 0 · 틱 지연 상한 안 · DB 실패 · 유실 0
//   크기: BOTTEST_QA_CLIENTS(기본 300) · BOTTEST_QA_SEC(기본 120) — 실측(부하 한계)이 아니라 「돌려도 깨지는 게 없나」를 보는 크기다
//   ── 위는 바닥 판정이다. 그 위에 **이번에 만든 기능**을 더미가 섞어 쓰고, 그 기능의 지표를 서로 대조한다(12-11 · 설계 phase2-qa-design.md)
//   귓속말: 더미마다 이름 행을 시험 DB 에 심고(개발용 번호 2^31 + i · 이름 QA0000~) 월드 서버를 같이 띄운다 → 더미는 틱마다 따로 굴려
//     아무 번호에게(없는 이름 · 나 포함) 귓속말 → 창 끝 15초 전에 멈춘 뒤 대조: 보냄 = 확인 + 실패 · 존 → 월드 → 존 · 사유별 · 잘못 배달 0
//     없이 돌던 12-10 판은 더미 코드에 귓속말이 0곳이라 귓속말 파일럿의 QA 13/13 이 새 기능을 한 번도 안 지난 통과였다
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

#include "Db.h"
#include "ServerSet.h"

using namespace BotTest;
using TestHelp::Check;
namespace fs = std::filesystem;

namespace
{
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr const char* DUMMY = "MMOStressClient.exe";
    constexpr const char* WORLD = "WorldServer.exe";
    constexpr const char* GAME_DB = "gamedb_test";
    // 더미 i 의 캐릭터 번호 = 기본 + i — 개발용 구간(EntryHandler.h DEV_CHARACTER_ID_MIN = 2^31)이고 소유 표 구간(10^12~)보다 아래
    constexpr long long DEV_BASE = 2147483648LL;
    constexpr int WHISPER_PCT = 1;          // 틱(40ms)마다 따로 굴림 — 300명이면 초당 약 75번(채팅 몫 20% 보다 적게)
    constexpr int WHISPER_STOP_BEFORE = 15; // 창 끝 이 초 전에 귓속말을 멈춘다 — 대조를 읽을 때 길 위에 하나도 없게
    const char* const WHISPER_REASONS[] = { "no_target", "self", "empty", "no_world" };   // WhisperFail 1~4 순서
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

    // 더미 i 의 이름 — ASCII 6글자(character_roster.name VARCHAR(6) · 와이어 CHAR_NAME_MAX_LEN 6). 한글 이름 칸은 귓속말 봇 시험이 본다
    std::string DummyName(int i)
    {
        char b[16];
        std::snprintf(b, sizeof(b), "QA%04d", i);
        return b;
    }

    // 더미 수만큼 이름 행 — 존은 번호를 들고 온 개발용 입장도 소유 표(character_roster)에서 이름·몸을 읽는다(EntryHandler.cpp readRoster).
    //   몸 = 판 1 · 부위 전부 0(외형 없음 — CharacterLookBlob.h). 빈 값이면 입장마다 「roster look unusable」 경고가 남는다
    bool SeedNames(const Db& db, int clients, std::string& err)
    {
        std::string sql = "INSERT INTO character_roster (character_id,account_id,slot,name,look) VALUES ";
        for (int i = 0; i < clients; ++i)
            sql += (i ? "," : "") + std::string("(") + std::to_string(DEV_BASE + i) + ",0,NULL,'" + DummyName(i) + "',X'010000000000')";
        sql += " ON DUPLICATE KEY UPDATE name=VALUES(name),look=VALUES(look),deleted_at=NULL;";
        return db.Exec(GAME_DB, sql, &err);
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
    sb.Ini("MMOStressConfig.ini", "Scenario", "WhisperProbability", WHISPER_PCT);
    sb.Ini("MMOStressConfig.ini", "Test", "DevCharacterIdBase", std::to_string(DEV_BASE));
    const int whisperSec = seconds > WHISPER_STOP_BEFORE + 5 ? seconds - WHISPER_STOP_BEFORE : 5;
    sb.Ini("MMOStressConfig.ini", "Test", "WhisperForSec", whisperSec);
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty(), "격리 폴더 준비 — 더미 " + std::to_string(clients) + "명 · " + std::to_string(seconds) + "초");

    Db db;
    std::string seedErr;
    Check(SeedNames(db, clients, seedErr), "더미 이름 행 " + std::to_string(clients) + "개 심기 (" + DummyName(0) + "~) " + seedErr);

    ServerSet set(sb);
    const int mon = sb.P().zoneMon;
    const int dmon = sb.P().dummyMon;
    const int wmon = sb.P().worldMon;
    const bool worldUp = set.Start(WORLD, wmon);
    const bool zoneUp = worldUp && set.Start(ZONE, mon, 30000);
    const bool dummyUp = zoneUp && set.Start(DUMMY, dmon, 20000);
    Check(worldUp && zoneUp && dummyUp, "월드 · 존 서버 · 더미 기동");
    if (!worldUp || !zoneUp || !dummyUp)
    {
        sb.Keep();
        return TestHelp::Finish("bot_dummy_qa");
    }

    // 다 들어올 때까지(램프업) — 판정 창은 그 뒤부터. 기동 · 입장의 무거운 틱을 창에서 뺀다
    const bool allIn = TestHelp::WaitUntil([&] { return set.Metric(mon, "mmo_players_ingame", 0) >= clients || !set.Alive(ZONE); }, 60000);
    Check(allIn && set.Alive(ZONE), "더미 다 들어옴 — 게임 안 " + S(set.Metric(mon, "mmo_players_ingame")) + "명 (기대 " + std::to_string(clients) + ")");

    // 전제 — 귓속말 칸이 헛통과(전부 「없음」 실패로 맞아떨어짐)하지 않게: 월드에 존이 붙었고 명부에 더미가 다 있다
    const bool ledger = TestHelp::WaitUntil([&] { return set.Metric(wmon, "mmo_world_zones", 0) == 1 && set.Metric(wmon, "mmo_world_online", 0) >= clients; }, 15000);
    Check(ledger, "전제 — 월드에 존 " + S(set.Metric(wmon, "mmo_world_zones")) + " · 명부 " + S(set.Metric(wmon, "mmo_world_online")) + "명 (기대 1 · " + std::to_string(clients) + ")");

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
        std::printf("  [진행] %3d초 · 게임 안 %s명 · 서버가 끊은 더미 %s · DB 큐 %s · 귓속말 보냄 %s\n", (elapsed + SAMPLE_MS) / 1000,
                    S(set.Metric(mon, "mmo_players_ingame")).c_str(), S(set.Metric(dmon, "mmo_dummy_disconnect_from_server_total")).c_str(), S(q).c_str(),
                    S(set.Metric(dmon, "mmo_dummy_whisper_sent_total")).c_str());
    }
    const Ticks t1 = ReadTicks(set, mon);

    // ── 판정 ──
    Check(zoneAlive, "존 서버가 끝까지 살아 있음");
    Check(dummyAlive, "더미 클라가 끝까지 살아 있음");
    Check(set.Alive(WORLD), "월드 서버가 끝까지 살아 있음");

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

    // ── 귓속말 대조 — 더미는 입장 뒤 whisperSec 초에 멈췄다(창 끝 15초 전). 읽는 값은 전부 누적값이다 ──
    //   -1 = 못 읽음. 등식이 -1 끼리 맞아떨어지지 않게 「지나간 양」 칸(W7)이 보냄 ≥ 더미 수를 따로 본다
    {
        const auto D = [&](const std::string& k) { return set.Metric(dmon, k); };
        const auto Z = [&](const std::string& k) { return set.Metric(mon, k); };
        const auto W = [&](const std::string& k) { return set.Metric(wmon, k); };
        const double dSent = D("mmo_dummy_whisper_sent_total"), dEcho = D("mmo_dummy_whisper_echo_total");
        const double dRecv = D("mmo_dummy_whisper_recv_total"), dWrong = D("mmo_dummy_whisper_misdelivered_total");
        double dFail[4], zFail[4], dFailSum = 0, zFailSum = 0;
        for (int r = 0; r < 4; ++r)
        {
            const std::string label = std::string("{reason=\"") + WHISPER_REASONS[r] + "\"}";
            dFail[r] = D("mmo_dummy_whisper_fail_total" + label);
            zFail[r] = Z("mmo_whisper_fail_total" + label);
            dFailSum += dFail[r];
            zFailSum += zFail[r];
        }
        const double zSent = Z("mmo_whisper_sent_total"), zEcho = Z("mmo_whisper_echoed_total"), zDeliv = Z("mmo_whisper_delivered_total");
        const double zGoneS = Z("mmo_whisper_gone_total{side=\"sender\"}"), zGoneR = Z("mmo_whisper_gone_total{side=\"receiver\"}");
        const double wGot = W("mmo_world_whisper_received_total"), wFwd = W("mmo_world_whisper_forwarded_total");
        const double wNone = W("mmo_world_whisper_no_target_total"), wFail = W("mmo_world_whisper_send_failed_total");
        std::printf("  [귓속말] 더미 보냄 %s · 확인 %s · 받음 %s · 실패 %s(없음 %s · 나 %s · 빈 말 %s · 월드 끊김 %s) · 잘못 배달 %s\n",
                    S(dSent).c_str(), S(dEcho).c_str(), S(dRecv).c_str(), S(dFailSum).c_str(), S(dFail[0]).c_str(), S(dFail[1]).c_str(), S(dFail[2]).c_str(), S(dFail[3]).c_str(), S(dWrong).c_str());
        std::printf("  [귓속말] 존 넘김 %s · 확인 %s · 배달 %s · 실패 %s · 떠난 뒤 %s/%s · 월드 받음 %s · 넘김 %s · 없음 %s · 보내기 실패 %s\n",
                    S(zSent).c_str(), S(zEcho).c_str(), S(zDeliv).c_str(), S(zFailSum).c_str(), S(zGoneS).c_str(), S(zGoneR).c_str(),
                    S(wGot).c_str(), S(wFwd).c_str(), S(wNone).c_str(), S(wFail).c_str());

        Check(dSent >= 0 && dSent == dEcho + dFailSum,
              "W2 더미 보냄 = 확인 + 실패 (" + S(dSent) + " = " + S(dEcho) + " + " + S(dFailSum) + ") — 답 없는 귓속말 0");
        Check(zSent >= 0 && zSent == wGot && wGot == wFwd + wNone + wFail,
              "W3 존 넘김 = 월드 받음 = 넘김 + 없음 + 보내기 실패 (" + S(zSent) + " = " + S(wGot) + " = " + S(wFwd) + " + " + S(wNone) + " + " + S(wFail) + ")");
        Check(dRecv >= 0 && dRecv == zDeliv && zDeliv == wFwd && dEcho == zEcho && zGoneS == 0 && zGoneR == 0,
              "W4 더미 받음 = 존 배달 = 월드 넘김 (" + S(dRecv) + " = " + S(zDeliv) + " = " + S(wFwd) + ") · 더미 확인 = 존 확인 (" + S(dEcho) + " = " + S(zEcho) + ") · 떠난 뒤 0");
        bool reasonsMatch = dFail[0] == wNone;
        std::string reasonNote;
        for (int r = 0; r < 4; ++r)
        {
            reasonsMatch = reasonsMatch && dFail[r] == zFail[r];
            reasonNote += std::string(r ? " · " : "") + WHISPER_REASONS[r] + " " + S(dFail[r]) + "/" + S(zFail[r]);
        }
        Check(reasonsMatch, "W5 실패 사유별 더미 = 존 (" + reasonNote + ") · 없음 = 월드 없음 (" + S(wNone) + ")");
        Check(dWrong == 0 && dRecv > 0, "W6 잘못 배달 0 (" + S(dWrong) + " / 받은 귓속말 " + S(dRecv) + ") — 말 속 받는 번호가 나인가");
        Check(dSent >= clients && dRecv > 0 && dFail[0] > 0 && dFail[1] > 0 && dFail[2] == 0 && dFail[3] == 0,
              "W7 지나간 양 — 보냄 " + S(dSent) + "(기대 " + std::to_string(clients) + " 이상) · 받음 " + S(dRecv) + " · 없음 " + S(dFail[0]) + " · 나 " + S(dFail[1]) +
              " (기대 > 0) · 빈 말 " + S(dFail[2]) + " · 월드 끊김 " + S(dFail[3]) + " (기대 0)");
    }

    const int rc = TestHelp::Finish("bot_dummy_qa");
    if (rc != 0)
    {
        const std::string tail = log.size() > 1500 ? log.substr(log.size() - 1500) : log;
        std::printf("--- 존 로그 끝\n%s\n", tail.c_str());
        const std::string wlog = set.Log(WORLD);
        std::printf("--- 월드 로그 끝\n%s\n", (wlog.size() > 1500 ? wlog.substr(wlog.size() - 1500) : wlog).c_str());
        sb.Keep();
    }
    return rc;
}
