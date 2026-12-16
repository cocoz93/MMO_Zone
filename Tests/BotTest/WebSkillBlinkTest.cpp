// 봇 테스트 — 검사 이동기 「배후 이동」(스킬 9 · 효과 move) · 웹 화면 진짜 서버 판 (주변 회귀 · 12-16 설계 12절). 깨지면 웹에서 키를 눌러도 서버가 안 옮기거나,
//   옮겨도 화면 · DB 로 안 이어지거나, 두 번 클릭(「때리기」 뜻)이 이동기를 내보내 자리가 바뀐다
//   봇 테스트 bot_skill_blink 는 서버만 본다. 이 판은 화면에서 누름(진짜 Tab · 키 6 · 마우스 두 번 클릭) → 중계(relay.js) → 존 서버 처리 → 화면 자리 → DB 를 한 줄로 잇는다
//   1 서버 넷 기동(개발용 입장 켬 · 격리 사본에 복도 A 줄만 덧붙임 — 설계 7-2 의 bottest_a 넷 + 출현 한 줄)   2 전사 Wb 심기(맵 5 (28.5, 86.5) · 직업 1 · 레벨 1)
//   3 화면 없는 크롬 판(node WebClient/tools/check-skill-blink-live.js — 입장 · 멧돼지가 멈추면 Tab 으로 고르고 키 6 · 옮겨지면 두 번 클릭 · PNG)
//   4 소켓으로 나간 스킬 요청 = 1   5 화면 자리 = 멧돼지 + (1, 0) ± 0.3 · 기본 모양 그림 ≥ 1 · 거절 없음   6 서버 지표 mmo_skill_moves_total{skill="9"} +1
//   7 두 번 클릭은 스킬을 안 보냄   8 페이지를 닫은 뒤 DB x · y = 화면 자리(0.01 안)
//   출현 줄은 반열린 구간 — bot_skill_blink 머리 주석 ①(설계의 「5,33,86,33,86」은 기동을 거부한다)
//   필요한 것: 크롬(doctor.js 가 본다) · WebClient 의 ws 꾸러미(WebClient 에서 npm ci) · PATH 의 node
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

#include "Bot.h"
#include "Db.h"
#include "ServerSet.h"

#ifndef BOTTEST_SOURCE
#error "BOTTEST_SOURCE(리포 뿌리)를 CMake 가 넣어 줘야 한다 — 웹 검사 스크립트를 리포에서 띄운다"
#endif

using namespace BotTest;
using TestHelp::Check;

namespace
{
    constexpr int TEST_NO = 18;                    // 캐릭터 번호 대역 900,000,018,000 ~ (리포에서 안 쓰는 다음 번호 — 12-16 승인 메모. 설계의 16 은 bot_map36, 17 은 bot_skill_blink 가 쓴다)
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr const char* ACCOUNT = "AccountServer.exe";
    constexpr const char* CHARACTER = "CharacterServer.exe";
    constexpr const char* WORLD = "WorldServer.exe";
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr int32_t MAP = 5;
    constexpr int32_t JOB = 1;                     // 근접 직업 1 — 9번 줄이 임시로 붙는 직업(설계 1-5) · 막대 6번 칸 = 스킬 9(1 · 2 · 3 · 4 · 8 · 9)
    constexpr float SEAT_X = 28.5f, SEAT_Y = 86.5f;   // 복도 A 서쪽 끝(설계 12절)
    constexpr float POS_TOL = 0.3f;                // 한 틱 걸음(멧돼지 6 × 0.04 = 0.24) + 와이어 눈금(설계 T5)
    constexpr float SAVE_TOL = 0.01f;              // DB · 와이어 눈금(1/512)
    constexpr int DB_WAIT_MS = 5000;               // 페이지를 닫은 뒤 저장이 DB 에 닿을 때까지
    constexpr DWORD PAGE_MS = 180000;              // 크롬 판 한 번 — 입장 30초 · 멧돼지 기다림 90초 · 답 + 크롬 띄우고 끄기. 넘으면 잡째 끈다
    const std::string KEY_MOVES = "mmo_skill_moves_total{skill=\"9\"}";

    // 시험 마당 복도 A 만(설계 7-2 의 bottest_a) — 격리 사본에만 덧붙인다. 출현 한 칸 = [33,34) × [86,87)
    const std::vector<std::string> ARENA_BLOCKS = { "5,27,85,38,85,bottest_a", "5,27,87,38,87,bottest_a", "5,27,86,27,86,bottest_a", "5,38,86,38,86,bottest_a" };
    const std::vector<std::string> ARENA_SPAWNS = { "5,33,86,34,87,101,1,3" };

    std::string S(int64_t v) { return std::to_string(v); }
    std::string Tail(const std::string& s, size_t n = 1500) { return s.size() > n ? s.substr(s.size() - n) : s; }
    std::string F(float v)
    {
        char b[32];
        std::snprintf(b, sizeof(b), "%.3f", v);
        return b;
    }

    struct Pos
    {
        float x = 0, y = 0;
    };
    std::string P2(const Pos& p) { return "(" + F(p.x) + "," + F(p.y) + ")"; }
    bool Near(const Pos& a, const Pos& b, float tol) { return std::fabs(a.x - b.x) <= tol && std::fabs(a.y - b.y) <= tol; }

    std::string AppendRows(std::string text, const std::vector<std::string>& rows)
    {
        if (!text.empty() && text.back() != '\n')
            text += "\r\n";
        for (const std::string& r : rows)
            text += r + "\r\n";
        return text;
    }

    // 크롬 판이 찍은 줄 하나 — 「AFTER 31.470 86.980」 꼴. 못 찾으면 빈 글
    std::string LineAfter(const std::string& log, const std::string& tag)
    {
        size_t pos = 0;
        while (pos < log.size())
        {
            size_t end = log.find('\n', pos);
            if (end == std::string::npos)
                end = log.size();
            std::string line = log.substr(pos, end - pos);
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (line.compare(0, tag.size(), tag) == 0)
                return line.substr(tag.size());
            pos = end + 1;
        }
        return {};
    }

    std::optional<Pos> ParsePos(const std::string& text)
    {
        Pos p;
        if (text.empty() || sscanf_s(text.c_str(), "%f %f", &p.x, &p.y) != 2)
            return std::nullopt;
        return p;
    }

    int ParseInt(const std::string& text) { return text.empty() ? -1 : std::atoi(text.c_str()); }

    std::wstring NodeExe()
    {
        wchar_t buf[MAX_PATH] = {};
        return ::SearchPathW(nullptr, L"node.exe", nullptr, MAX_PATH, buf, nullptr) ? std::wstring(buf) : std::wstring();
    }

    std::string g_page;   // 크롬 판 출력 — 실패면 끝에 찍는다

    int Finish(Sandbox& sb, ServerSet& set)
    {
        const int rc = TestHelp::Finish("bot_web_skill_blink");
        if (rc != 0)
        {
            std::printf("--- 크롬 판 출력\n%s\n--- 존 로그 끝\n%s\n", Tail(g_page).c_str(), Tail(set.Log(ZONE)).c_str());
            sb.Keep();
        }
        return rc;
    }
}

int main()
{
    Sandbox sb("web_skill_blink");
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);   // 웹 화면이 ?account=<번호> 로 개발용 입장
    const std::string blockOrig = sb.ReadTable("BlockTable.csv");
    const std::string spawnOrig = sb.ReadTable("SpawnRegion.csv");
    const bool arena = !blockOrig.empty() && !spawnOrig.empty() && sb.ReplaceTable("BlockTable.csv", AppendRows(blockOrig, ARENA_BLOCKS)) &&
                       sb.ReplaceTable("SpawnRegion.csv", AppendRows(spawnOrig, ARENA_SPAWNS));
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty() && arena, "격리 폴더 준비 — 개발용 입장 켬 · 맵 5 복도 A 줄 덧붙임(BlockTable " + S(static_cast<int64_t>(ARENA_BLOCKS.size())) +
                                            " · SpawnRegion " + S(static_cast<int64_t>(ARENA_SPAWNS.size())) + ")");

    // ── 1 서버 넷 ──
    ServerSet set(sb);
    const bool up = arena && set.Start(ACCOUNT, sb.P().accMon) && set.Start(CHARACTER, sb.P().chrMon) && set.Start(WORLD, sb.P().worldMon) &&
                    set.Start(ZONE, sb.P().zoneMon, 30000);
    Check(up, "1 서버 넷 기동 (계정 · 캐릭터 · 월드 · 존)");
    if (!up)
        return Finish(sb, set);

    // ── 2 전사 Wb 심기 — 쿨타임 · 버프는 행을 새로 넣어 빈 값 ──
    const int64_t id = TestCharacterId(TEST_NO, 1);
    Db db;
    std::string err;
    const bool seeded = db.Exec(GAME_DB,
        "DELETE FROM characters WHERE character_id=" + S(id) + ";\n"
        "INSERT INTO characters (character_id, x, y, map_id, level, exp, job, money, hp, mp) VALUES (" + S(id) + "," + F(SEAT_X) + "," + F(SEAT_Y) + "," +
            S(MAP) + ",1,0," + S(JOB) + ",0,-1,-1);\n",
        &err);
    Check(seeded, "2 전사 심기 — 캐릭터 " + S(id) + " · 맵 5 " + P2({ SEAT_X, SEAT_Y }) + " · 직업 1 · 레벨 1 · 체력 · 마력 가득 " + err);
    if (!seeded)
        return Finish(sb, set);
    const double moves0 = set.Metric(sb.P().zoneMon, KEY_MOVES);

    // ── 3 화면 없는 크롬 판 — 잡에 넣어 시한을 넘기면 크롬 · 중계까지 같이 끈다 ──
    const std::wstring node = NodeExe();
    const fs::path script = fs::u8path(BOTTEST_SOURCE) / "WebClient" / "tools" / "check-skill-blink-live.js";
    const fs::path log = sb.Root() / "page.log";
    DWORD code = static_cast<DWORD>(-1);
    bool ended = false;
    if (!node.empty())
    {
        Job job;
        PROCESS_INFORMATION pi{};
        const std::wstring args = L"\"" + script.wstring() + L"\" --zone-port " + std::to_wstring(sb.P().zone) + L" --account " + std::to_wstring(id);
        if (Launch(node, args, fs::u8path(BOTTEST_SOURCE).wstring(), log.wstring(), job.Handle(), pi))
        {
            ended = ::WaitForSingleObject(pi.hProcess, PAGE_MS) == WAIT_OBJECT_0;
            ::GetExitCodeProcess(pi.hProcess, &code);
            ::CloseHandle(pi.hThread);
            ::CloseHandle(pi.hProcess);
        }
    }   // 잡이 닫히며 남은 크롬 · 중계를 끈다
    g_page = ReadBytes(log);
    const bool done = g_page.find("\nDONE") != std::string::npos || g_page.rfind("DONE", 0) == 0;   // 마지막에 찍는 줄 — 끝 코드 0 만으로는 중간에 빠져나간 판과 못 가른다
    const std::string failLine = LineAfter(g_page, "[FAIL] ");
    Check(!node.empty() && ended && code == 0 && done,
          "3 화면 없는 크롬 판 — " + std::string(node.empty() ? "PATH 에 node 없음" : ended ? "끝 코드 " + S(static_cast<int64_t>(code)) : "시한 넘김") +
              (failLine.empty() ? "" : " · " + failLine));

    // ── 4 · 5 화면 ──
    const auto mon = ParsePos(LineAfter(g_page, "MON "));
    const auto before = ParsePos(LineAfter(g_page, "BEFORE "));
    const auto after = ParsePos(LineAfter(g_page, "AFTER "));
    const int sent = ParseInt(LineAfter(g_page, "SENT "));
    const int blink = ParseInt(LineAfter(g_page, "BLINK "));
    const std::string fails = LineAfter(g_page, "FAIL ");
    const int sentDbl = ParseInt(LineAfter(g_page, "SENT_DBL "));
    Check(sent == 1, "4 소켓으로 나간 스킬 요청(1042 · 스킬 9 · 대상 = 복도 A 멧돼지) " + S(sent) + " (기대 1 · -1 = 못 읽음)");
    const Pos want = mon ? Pos{ mon->x + 1.0f, mon->y } : Pos{};
    Check(mon && after && Near(*after, want, POS_TOL) && blink >= 1 && fails == "[]",
          "5 화면 — 키 6 전 내 자리 " + (before ? P2(*before) : std::string("못 읽음")) + " · 멧돼지 M=" + (mon ? P2(*mon) : std::string("못 읽음")) + " → 뒤 자리 " +
              (after ? P2(*after) : std::string("못 읽음")) + " (기대 M + (1, 0) = " + (mon ? P2(want) : std::string("-")) + " ± 0.3) · 기본 모양 그림 " + S(blink) +
              "번 (기대 1 이상) · 받은 거절 " + (fails.empty() ? std::string("못 읽음") : fails) + " (기대 [])");

    // ── 6 서버 지표 · 7 두 번 클릭 ──
    const double moves1 = set.Metric(sb.P().zoneMon, KEY_MOVES);
    Check(moves0 >= 0 && moves1 - moves0 == 1, "6 서버가 옮김 — " + KEY_MOVES + " " + S(static_cast<int64_t>(moves0)) + " → " + S(static_cast<int64_t>(moves1)) +
                                                  " (기대 +1 · -1 = 못 읽음)");
    Check(sentDbl == 0, "7 두 번 클릭은 스킬을 안 보냄 — 옮겨진 뒤 그 멧돼지를 두 번 클릭하고 1초 동안 나간 1042 " + S(sentDbl) + " (기대 0 · -1 = 못 읽음)");

    // ── 8 DB — 페이지가 닫혀 연결이 끊긴 뒤 저장 ──
    float dbX = -1, dbY = -1;
    int dbMap = -1;
    const std::string q = "SELECT x, y, map_id FROM characters WHERE character_id=" + S(id) + ";";
    const bool saved = after && TestHelp::WaitUntil([&] {
        const auto c = db.Row(GAME_DB, q);
        if (c.size() >= 3)
        {
            dbX = static_cast<float>(std::atof(c[0].c_str()));
            dbY = static_cast<float>(std::atof(c[1].c_str()));
            dbMap = std::atoi(c[2].c_str());
        }
        if (Near({ dbX, dbY }, *after, SAVE_TOL) && dbMap == MAP)
            return true;
        ::Sleep(200);
        return false;
    }, DB_WAIT_MS);
    Check(saved, "8 DB — 페이지를 닫은 뒤 x,y " + P2({ dbX, dbY }) + " · map_id " + S(dbMap) + " (기대 화면 뒤 자리 " + (after ? P2(*after) : std::string("못 읽음")) +
                     " ± 0.01 · 5)");

    Check(set.Alive(ACCOUNT) && set.Alive(CHARACTER) && set.Alive(WORLD) && set.Alive(ZONE), "네 서버가 끝까지 살아 있음");
    return Finish(sb, set);
}
