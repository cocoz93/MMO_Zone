// 봇 테스트 — 가방 정리 · 웹 화면 진짜 서버 판 (주변 회귀 · 12-15 공정 다지기 4-E). 깨지면 웹에서 「정리」를 눌러도 서버가 안 받거나, 받아도 화면 · DB 로 안 이어진다
//   가짜 연결 판(WebClient/tools/check-bag-sort.js)은 화면이 내보내는 바이트를 숫자로 맞출 뿐 서버를 안 띄우고, 봇 테스트(bot_bag_sort)는 서버만 본다.
//   이 판은 둘을 한 줄로 잇는다 — 화면에서 누름(진짜 마우스) → 중계(relay.js) → 존 서버 처리 → 화면 칸 → DB
//   1 서버 넷 기동(개발용 입장 켬)   2 가방 심기(소비 탭이 뒤섞인 칸 — bot_bag_sort 의 A 와 같은 소비 탭)
//   3 화면 없는 크롬 판(node WebClient/tools/check-bag-sort-live.js — 입장 · I · 「정리」 누름 · 앞뒤 칸을 찍음)
//   4 화면 앞 = 심은 칸   5 화면 뒤 = 정리된 칸 · 소켓으로 나간 정리 요청 1   6 서버 지표 mmo_inv_sorts_total +1   7 DB = 정리된 칸
//   필요한 것: 크롬(doctor.js 가 본다) · WebClient 의 ws 꾸러미(WebClient 에서 npm ci) · PATH 의 node
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <utility>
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
    constexpr int TEST_NO = 14;                    // 캐릭터 번호 대역 900,000,014,000 ~ (Db.h TestCharacterId)
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr const char* ACCOUNT = "AccountServer.exe";
    constexpr const char* CHARACTER = "CharacterServer.exe";
    constexpr const char* WORLD = "WorldServer.exe";
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr int32_t POTION = 1;                  // 금창약 — 소비 · 99 쌓임 (ItemTable.csv)
    constexpr int32_t PILL = 5;                    // 조식환 — 소비
    constexpr int32_t JERKY = 43;                  // 육포 — 소비
    constexpr int DB_WAIT_MS = 5000;               // bot_bag_sort 와 같은 값 — 정리 뒤 저장이 DB 에 닿을 때까지
    constexpr DWORD PAGE_MS = 120000;              // 크롬 판 한 번 — 입장 30초 · 답 10초 + 크롬 띄우고 끄기. 넘으면 잡째 끈다

    using Cells = std::map<int, std::pair<int, int>>;   // 칸 → (아이템, 개수) — 찬 칸만
    const Cells SEED = { { 100, { JERKY, 10 } }, { 101, { PILL, 20 } }, { 103, { POTION, 60 } }, { 107, { POTION, 50 } }, { 110, { POTION, 99 } } };
    const Cells SORTED = { { 100, { POTION, 99 } }, { 101, { POTION, 99 } }, { 102, { POTION, 11 } }, { 103, { PILL, 20 } }, { 104, { JERKY, 10 } } };

    std::string S(int64_t v) { return std::to_string(v); }
    std::string Tail(const std::string& s, size_t n = 1500) { return s.size() > n ? s.substr(s.size() - n) : s; }

    std::string Show(const Cells& c)
    {
        std::string s;
        for (const auto& [slot, cell] : c)
            s += (s.empty() ? "" : " ") + S(slot) + "=" + S(cell.first) + "x" + S(cell.second);
        return s.empty() ? "(빈 가방)" : s;
    }

    // 크롬 판이 찍은 줄 하나 — 「BEFORE [[100,43,10],…]」 꼴. 못 찾으면 빈 글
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

    // [[칸,아이템,개수],…] → 칸 묶음. 숫자를 셋씩 끊는다 — 셋으로 안 나뉘면 nullopt
    std::optional<Cells> ParseCells(const std::string& text)
    {
        std::vector<long long> nums;
        for (size_t i = 0; i < text.size();)
        {
            if (text[i] == '-' || (text[i] >= '0' && text[i] <= '9'))
            {
                char* end = nullptr;
                nums.push_back(std::strtoll(text.c_str() + i, &end, 10));
                i = static_cast<size_t>(end - text.c_str());
            }
            else
                ++i;
        }
        if (text.empty() || nums.size() % 3 != 0)
            return std::nullopt;
        Cells c;
        for (size_t i = 0; i < nums.size(); i += 3)
            c[static_cast<int>(nums[i])] = { static_cast<int>(nums[i + 1]), static_cast<int>(nums[i + 2]) };
        return c;
    }

    std::optional<Cells> DbCells(const Db& db, int64_t id)
    {
        bool ok = false;
        const std::string out = db.Run(GAME_DB, "SELECT slot, item_id, count FROM inventory WHERE character_id=" + S(id) + " AND count > 0 ORDER BY slot;", ok);
        if (!ok)
            return std::nullopt;
        Cells c;
        size_t pos = 0;
        while (pos < out.size())
        {
            size_t end = out.find('\n', pos);
            if (end == std::string::npos)
                end = out.size();
            int slot = 0, item = 0, count = 0;
            if (sscanf_s(out.substr(pos, end - pos).c_str(), "%d\t%d\t%d", &slot, &item, &count) == 3)
                c[slot] = { item, count };
            pos = end + 1;
        }
        return c;
    }

    std::wstring NodeExe()
    {
        wchar_t buf[MAX_PATH] = {};
        return ::SearchPathW(nullptr, L"node.exe", nullptr, MAX_PATH, buf, nullptr) ? std::wstring(buf) : std::wstring();
    }

    std::string g_page;   // 크롬 판 출력 — 실패면 끝에 찍는다

    int Finish(Sandbox& sb, ServerSet& set)
    {
        const int rc = TestHelp::Finish("bot_web_bag_sort");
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
    Sandbox sb("web_bag_sort");
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);   // 웹 화면이 ?account=<번호> 로 개발용 입장
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty(), "격리 폴더 준비 (개발용 입장 켬)");

    // ── 1 서버 넷 ──
    ServerSet set(sb);
    const bool up = set.Start(ACCOUNT, sb.P().accMon) && set.Start(CHARACTER, sb.P().chrMon) &&
                    set.Start(WORLD, sb.P().worldMon) && set.Start(ZONE, sb.P().zoneMon, 30000);
    Check(up, "1 서버 넷 기동 (계정 · 캐릭터 · 월드 · 존)");
    if (!up)
        return Finish(sb, set);

    // ── 2 가방 심기 — 맵 0 (20,20) · bot_bag_sort 의 A 와 같은 자리 ──
    const int64_t id = TestCharacterId(TEST_NO, 1);
    std::string rows;
    for (const auto& [slot, cell] : SEED)
        rows += (rows.empty() ? "(" : ",(") + S(id) + "," + S(slot) + "," + S(cell.first) + "," + S(cell.second) + ")";
    Db db;
    std::string err;
    const bool seeded = db.Exec(GAME_DB,
        "DELETE FROM inventory WHERE character_id=" + S(id) + ";\n"
        "DELETE FROM characters WHERE character_id=" + S(id) + ";\n"
        "INSERT INTO characters (character_id, x, y, map_id, level, exp, job, money) VALUES (" + S(id) + ",20,20,0,1,0,1,0);\n"
        "INSERT INTO inventory (character_id, slot, item_id, count) VALUES " + rows + ";\n",
        &err);
    Check(seeded, "2 가방 심기 — 캐릭터 " + S(id) + " · " + Show(SEED) + " " + err);
    if (!seeded)
        return Finish(sb, set);
    const double sorts0 = set.Metric(sb.P().zoneMon, "mmo_inv_sorts_total");

    // ── 3 화면 없는 크롬 판 — 잡에 넣어 시한을 넘기면 크롬 · 중계까지 같이 끈다 ──
    const std::wstring node = NodeExe();
    const fs::path script = fs::u8path(BOTTEST_SOURCE) / "WebClient" / "tools" / "check-bag-sort-live.js";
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
    const auto before = ParseCells(LineAfter(g_page, "BEFORE "));
    const auto after = ParseCells(LineAfter(g_page, "AFTER "));
    const std::string sentText = LineAfter(g_page, "SENT ");
    const int sent = sentText.empty() ? -1 : std::atoi(sentText.c_str());
    Check(before && *before == SEED, "4 화면 앞 — 입장 뒤 가방 " + (before ? Show(*before) : std::string("못 읽음")) + " (기대 심은 " + Show(SEED) + ")");
    Check(after && *after == SORTED && sent == 1,
          "5 화면 뒤 — 「정리」 누른 뒤 가방 " + (after ? Show(*after) : std::string("못 읽음")) + " · 소켓으로 나간 정리 요청(1140) " + S(sent) + " (기대 " + Show(SORTED) + " · 1)");

    // ── 6 서버 지표 · 7 DB ──
    const double sorts1 = set.Metric(sb.P().zoneMon, "mmo_inv_sorts_total");
    Check(sorts0 >= 0 && sorts1 - sorts0 == 1,
          "6 서버가 받아 처리 — mmo_inv_sorts_total " + S(static_cast<int64_t>(sorts0)) + " → " + S(static_cast<int64_t>(sorts1)) + " (기대 +1)");
    Cells last;
    const bool saved = TestHelp::WaitUntil([&] {
        const auto c = DbCells(db, id);
        last = c ? *c : Cells{};
        if (c && *c == SORTED)
            return true;
        ::Sleep(200);
        return false;
    }, DB_WAIT_MS);
    Check(saved, "7 DB — 가방 " + Show(last) + " (기대 " + Show(SORTED) + ")");

    Check(set.Alive(ACCOUNT) && set.Alive(CHARACTER) && set.Alive(WORLD) && set.Alive(ZONE), "네 서버가 끝까지 살아 있음");
    return Finish(sb, set);
}
