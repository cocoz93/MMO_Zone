// 봇 테스트 — 보호구 · 장신구 착용 칸 · 웹 화면 진짜 서버 판 (주변 회귀 · 12-17 착용 칸 설계 6절). 깨지면 웹에서 두 번 눌러도 서버가 안 받거나,
//   받아도 화면 · 지표 · DB 로 안 이어지거나, 설명 · 거절 글이 서버 규칙과 어긋난다.
//   봇 테스트(bot_equip_parts)는 서버만 본다. 이 판은 화면에서 누름(진짜 키 · 마우스) → 중계(relay.js) → 존 서버 처리 → 화면 · 지표 · DB 를 한 줄로 잇는다
//   1 서버 넷 기동(개발용 입장 켬)   2 심기(직업 2 · 5레벨 · 가방 0:시험 투구 · 1:시험 갑옷 · 2:시험 신발 · 3:시험 목걸이 · 4:낡은 단검)
//   3 화면 없는 크롬 판(node WebClient/tools/check-equip-parts-live.js — 입장 · I · C · 두 번 누르기 · 마우스 올리기)
//   W1 상태창 착용 칸 다섯 · 끼운 칸에 그림   W2 가방 칸 2 두 번 → 1039 한 장 · 지표 equip/feet +1 · DB 903   W3 상태창 903 두 번 → 1040{903} · unequip/feet +1 · DB
//   W4 설명 상자 — 부위 · 직업(붉음) · 레벨 · 능력치   W5 거절 글 둘 · 1039 두 장 · 존 wrong_job · level_too_low +1   끝 — 아이템 그대로 · 서버 넷 살아 있음
//   필요한 것: 크롬(doctor.js 가 본다) · WebClient 의 ws 꾸러미(WebClient 에서 npm ci) · PATH 의 node
#include <cstdio>
#include <cstdlib>
#include <map>
#include <optional>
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
    constexpr int TEST_NO = 26;                    // 캐릭터 번호 대역 900,000,026,000 ~ (Db.h TestCharacterId · 설계 1절 — bot_equip_parts 는 25)
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr const char* ACCOUNT = "AccountServer.exe";
    constexpr const char* CHARACTER = "CharacterServer.exe";
    constexpr const char* WORLD = "WorldServer.exe";
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr int32_t HELM = 9001, ARMOR = 9002, BOOTS = 9003, NECK = 9004, DAGGER = 4;   // ItemTable.csv — 9001 직업 1 전용 · 9002 요구 레벨 10
    constexpr int JOB = 2, LEVEL = 5;              // 9001 은 직업이 달라 WRONG_JOB · 9002 는 레벨이 모자라 LEVEL_TOO_LOW
    constexpr int FEET = 903;                      // 발 칸 — EquipSlot::FEET(Protocol.h 900 + 3)
    constexpr int DB_WAIT_MS = 5000;               // bot_bag_sort 와 같은 값 — 끼우기 뒤 저장이 DB 에 닿을 때까지
    constexpr DWORD PAGE_MS = 150000;              // 크롬 판 한 번 — 입장 30초 · 답 5초 × 넷 · 깃발 둘(DB 5초씩) + 크롬 띄우고 끄기. 넘으면 잡째 끈다
    constexpr int PIX_MIN = 100;                   // 끼운 칸의 그림이 바뀐 점 수 하한 — 아이콘 하나(30px 칸)는 수백 점이다. 대조군(옆 빈 칸)은 PIX_SAME 이하
    constexpr int PIX_SAME = 10;

    using Cells = std::map<int, std::pair<int, int>>;   // 칸 → (아이템, 개수) — 찬 칸만
    const Cells SEED = { { 0, { HELM, 1 } }, { 1, { ARMOR, 1 } }, { 2, { BOOTS, 1 } }, { 3, { NECK, 1 } }, { 4, { DAGGER, 1 } } };
    const Cells WORN_FEET = { { 0, { HELM, 1 } }, { 1, { ARMOR, 1 } }, { 3, { NECK, 1 } }, { 4, { DAGGER, 1 } }, { FEET, { BOOTS, 1 } } };

    std::string S(int64_t v) { return std::to_string(v); }
    std::string Tail(const std::string& s, size_t n = 1500) { return s.size() > n ? s.substr(s.size() - n) : s; }

    std::string Show(const Cells& c)
    {
        std::string s;
        for (const auto& [slot, cell] : c)
            s += (s.empty() ? "" : " ") + S(slot) + "=" + S(cell.first) + "x" + S(cell.second);
        return s.empty() ? "(빈 가방)" : s;
    }

    // 크롬 판이 찍은 줄 하나 — 「AFTER_W2 [[0,9001,1],…]」 꼴. 못 찾으면 빈 글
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

    std::vector<long long> Nums(const std::string& text)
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
        return nums;
    }

    // [[칸,아이템,개수],…] → 칸 묶음. 숫자를 셋씩 끊는다 — 셋으로 안 나뉘면 nullopt
    std::optional<Cells> ParseCells(const std::string& text)
    {
        const auto nums = Nums(text);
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

    // 표 사본의 값 줄을 칸으로 — '#' 주석 · 머리줄(첫 칸이 숫자가 아님)은 건너뛴다
    std::vector<std::vector<std::string>> CsvRows(const std::string& text)
    {
        std::vector<std::vector<std::string>> rows;
        size_t pos = 0;
        while (pos < text.size())
        {
            size_t end = text.find('\n', pos);
            if (end == std::string::npos)
                end = text.size();
            std::string line = text.substr(pos, end - pos);
            pos = end + 1;
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xEF)
                line = line.substr(3);   // BOM
            if (line.empty() || line[0] < '0' || line[0] > '9')
                continue;
            std::vector<std::string> c;
            size_t b = 0;
            for (;;)
            {
                const size_t comma = line.find(',', b);
                c.push_back(line.substr(b, comma == std::string::npos ? std::string::npos : comma - b));
                if (comma == std::string::npos)
                    break;
                b = comma + 1;
            }
            rows.push_back(std::move(c));
        }
        return rows;
    }

    // 레벨 표(사본) — 그 직업 · 레벨의 requiredExp(누적). job 칸 빈칸 = 직업 1 · 줄이 없는 직업은 직업 1 줄(LevelTable.csv 머리 주석)
    int64_t LevelExp(const std::string& text, int job, int level)
    {
        int64_t fallback = -1;
        for (const auto& c : CsvRows(text))
        {
            if (c.size() < 2 || c[0] != std::to_string(level))
                continue;
            const int rowJob = (c.size() >= 7 && !c[6].empty()) ? std::atoi(c[6].c_str()) : 1;
            if (rowJob == job)
                return std::atoll(c[1].c_str());
            if (rowJob == 1)
                fallback = std::atoll(c[1].c_str());
        }
        return fallback;
    }

    // 직업 표(사본) — 번호 → 이름. 설명 줄 「<이름> 전용」 의 기대값
    std::string JobName(const std::string& text, int job)
    {
        for (const auto& c : CsvRows(text))
            if (c.size() >= 2 && c[0] == std::to_string(job))
                return c[1];
        return {};
    }

    std::wstring NodeExe()
    {
        wchar_t buf[MAX_PATH] = {};
        return ::SearchPathW(nullptr, L"node.exe", nullptr, MAX_PATH, buf, nullptr) ? std::wstring(buf) : std::wstring();
    }

    std::string g_page;   // 크롬 판 출력 — 실패면 끝에 찍는다

    int Finish(Sandbox& sb, ServerSet& set)
    {
        const int rc = TestHelp::Finish("bot_web_equip_parts");
        if (rc != 0)
        {
            std::printf("--- 크롬 판 출력\n%s\n--- 존 로그 끝\n%s\n", Tail(g_page).c_str(), Tail(set.Log(ZONE)).c_str());
            sb.Keep();
        }
        return rc;
    }

    // 깃발을 본 순간의 서버 · DB — 크롬 판이 끝난 뒤 판정한다
    struct FlagView
    {
        bool seen = false;
        bool dbOk = false;        // DB_WAIT_MS 안에 기대 칸이 됨
        Cells db;                 // 마지막으로 읽은 DB
        double metric = -1;       // 그 시점의 부위 지표
    };
}

int main()
{
    Sandbox sb("web_equip_parts");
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

    // ── 2 심기 — 맵 0 (20,20) · bot_web_bag_sort 와 같은 자리 · 직업 2 · 5레벨(exp = 사본 레벨 표의 5레벨 시작값) ──
    const int64_t id = TestCharacterId(TEST_NO, 1);
    const int64_t exp = LevelExp(sb.ReadTable("LevelTable.csv"), JOB, LEVEL);
    const std::string job1 = JobName(sb.ReadTable("JobTable.csv"), 1);
    std::string rows;
    for (const auto& [slot, cell] : SEED)
        rows += (rows.empty() ? "(" : ",(") + S(id) + "," + S(slot) + "," + S(cell.first) + "," + S(cell.second) + ")";
    Db db;
    std::string err;
    const bool seeded = exp >= 0 && !job1.empty() && db.Exec(GAME_DB,
        "DELETE FROM inventory WHERE character_id=" + S(id) + ";\n"
        "DELETE FROM characters WHERE character_id=" + S(id) + ";\n"
        "INSERT INTO characters (character_id, x, y, map_id, level, exp, job, hp, mp, money) VALUES (" + S(id) + ",20,20,0," + S(LEVEL) + "," + S(exp) + "," + S(JOB) + ",-1,-1,0);\n"
        "INSERT INTO inventory (character_id, slot, item_id, count) VALUES " + rows + ";\n",
        &err);
    Check(seeded, "2 심기 — 캐릭터 " + S(id) + " · 직업 " + S(JOB) + " · " + S(LEVEL) + "레벨(exp " + S(exp) + ") · " + Show(SEED) +
                      " · 직업 1 이름 \"" + job1 + "\" " + err);
    if (!seeded)
        return Finish(sb, set);

    const int mon = sb.P().zoneMon;
    const std::string keyEq = "mmo_equip_part_total{op=\"equip\",part=\"feet\"}";
    const std::string keyUn = "mmo_equip_part_total{op=\"unequip\",part=\"feet\"}";
    const std::string keyJob = "mmo_equip_rejected_total{reason=\"wrong_job\"}";
    const std::string keyLv = "mmo_equip_rejected_total{reason=\"level_too_low\"}";
    const double eq0 = set.Metric(mon, keyEq), un0 = set.Metric(mon, keyUn), job0 = set.Metric(mon, keyJob), lv0 = set.Metric(mon, keyLv);

    // ── 3 화면 없는 크롬 판 — 잡에 넣어 시한을 넘기면 크롬 · 중계까지 같이 끈다. 깃발을 보면 그 시점의 DB · 지표를 읽고 답한다 ──
    const std::wstring node = NodeExe();
    const fs::path script = fs::u8path(BOTTEST_SOURCE) / "WebClient" / "tools" / "check-equip-parts-live.js";
    const fs::path log = sb.Root() / "page.log";
    const fs::path flag = sb.Root() / "equip";
    FlagView w2, w3;
    // 깃발 하나 — 기대 DB 칸이 될 때까지 읽고(저장은 틱 끝 묶음 · 몇 백 ms), 지표를 읽고, .go 를 만든다
    const auto answer = [&](const char* tag, FlagView& v, const Cells& want, const std::string& key) {
        v.seen = true;
        v.dbOk = TestHelp::WaitUntil([&] {
            const auto c = DbCells(db, id);
            v.db = c ? *c : Cells{};
            if (c && *c == want)
                return true;
            ::Sleep(200);
            return false;
        }, DB_WAIT_MS);
        v.metric = set.Metric(mon, key);
        fs::path go = flag;
        go += std::string(tag) + ".go";
        std::FILE* f = nullptr;
        if (_wfopen_s(&f, go.wstring().c_str(), L"wb") == 0 && f)
            std::fclose(f);
    };
    DWORD code = static_cast<DWORD>(-1);
    bool ended = false;
    if (!node.empty())
    {
        Job job;
        PROCESS_INFORMATION pi{};
        const std::wstring args = L"\"" + script.wstring() + L"\" --zone-port " + std::to_wstring(sb.P().zone) + L" --account " + std::to_wstring(id) +
                                  L" --flag \"" + flag.wstring() + L"\"";
        if (Launch(node, args, fs::u8path(BOTTEST_SOURCE).wstring(), log.wstring(), job.Handle(), pi))
        {
            const DWORD start = ::GetTickCount();
            for (;;)
            {
                if (::WaitForSingleObject(pi.hProcess, 100) == WAIT_OBJECT_0)
                {
                    ended = true;
                    break;
                }
                if (::GetTickCount() - start > PAGE_MS)
                    break;
                fs::path f2 = flag, f3 = flag;
                f2 += ".w2";
                f3 += ".w3";
                if (!w2.seen && fs::exists(f2))
                    answer(".w2", w2, WORN_FEET, keyEq);
                if (!w3.seen && fs::exists(f3))
                    answer(".w3", w3, SEED, keyUn);
            }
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

    // ── W1 상태창 착용 칸 다섯 · 끼운 칸에 그림 ──
    const std::string worn0 = LineAfter(g_page, "WORN0 ");
    const std::string wantWorn0 = "[[900,0,0],[901,0,0],[902,0,0],[903,0,0],[904,0,0]]";
    Check(worn0 == wantWorn0, "W1 상태창 — data-stats.worn " + (worn0.empty() ? std::string("못 읽음") : worn0) + " (기대 칸 다섯이 다 빈 " + wantWorn0 + ")");
    const auto pix = Nums(LineAfter(g_page, "PIX "));
    Check(pix.size() == 2 && pix[0] >= PIX_MIN && pix[1] >= 0 && pix[1] <= PIX_SAME,
          "W1 끼운 칸에 그림 — 903 칸 그림이 바뀐 점 " + (pix.size() == 2 ? S(pix[0]) : std::string("?")) + " (기대 ≥" + S(PIX_MIN) + ") · 그대로인 904 칸 " +
              (pix.size() == 2 ? S(pix[1]) : std::string("?")) + " (기대 0~" + S(PIX_SAME) + ")");

    // ── W2 끼우기 ──
    const std::string sentW2 = LineAfter(g_page, "SENT_EQUIP_W2 ");
    const auto afterW2 = ParseCells(LineAfter(g_page, "AFTER_W2 "));
    Check(sentW2 == "1" && afterW2 && *afterW2 == WORN_FEET,
          "W2 화면 — 가방 칸 2 두 번 누름 → 소켓 1039 " + (sentW2.empty() ? std::string("?") : sentW2) + "장 (기대 1) · 칸 " +
              (afterW2 ? Show(*afterW2) : std::string("못 읽음")) + " (기대 " + Show(WORN_FEET) + ")");
    Check(w2.seen && eq0 >= 0 && w2.metric - eq0 == 1,
          "W2 서버 — " + keyEq + " " + S(static_cast<int64_t>(eq0)) + " → " + S(static_cast<int64_t>(w2.metric)) + " (기대 +1)" + (w2.seen ? "" : " · 깃발 못 봄"));
    Check(w2.seen && w2.dbOk, "W2 DB — " + Show(w2.db) + " (기대 " + Show(WORN_FEET) + " · 903 = 시험 신발)" + (w2.seen ? "" : " · 깃발 못 봄"));

    // ── W3 빼기 ──
    const std::string sentW3 = LineAfter(g_page, "SENT_UNEQUIP ");
    const auto afterW3 = ParseCells(LineAfter(g_page, "AFTER_W3 "));
    Check(sentW3 == "[903]" && afterW3 && *afterW3 == SEED,
          "W3 화면 — 상태창 903 칸 두 번 누름 → 소켓 1040 칸 " + (sentW3.empty() ? std::string("?") : sentW3) + " (기대 [903]) · 칸 " +
              (afterW3 ? Show(*afterW3) : std::string("못 읽음")) + " (기대 " + Show(SEED) + " — 장비 탭 가장 낮은 빈 칸 2)");
    Check(w3.seen && un0 >= 0 && w3.metric - un0 == 1,
          "W3 서버 — " + keyUn + " " + S(static_cast<int64_t>(un0)) + " → " + S(static_cast<int64_t>(w3.metric)) + " (기대 +1)" + (w3.seen ? "" : " · 깃발 못 봄"));
    Check(w3.seen && w3.dbOk, "W3 DB — " + Show(w3.db) + " (기대 " + Show(SEED) + " · 903 줄 없음)" + (w3.seen ? "" : " · 깃발 못 봄"));

    // ── W4 설명 상자 — data-tip = {id, lines:[[글, 붉음?]…]} (JSON.stringify 그대로의 글자로 찾는다) ──
    const std::string tip1 = LineAfter(g_page, "TIP_9001 "), tip2 = LineAfter(g_page, "TIP_9002 ");
    const auto has = [](const std::string& t, const std::string& line) { return t.find(line) != std::string::npos; };
    const std::string partLine = "[\"장비 · 머리\",false]", jobLine = "[\"" + job1 + " 전용\",true]", lvLine = "[\"레벨 1 이상\",false]", defLine = "[\"방어력 +1\",false]";
    Check(has(tip1, "{\"id\":9001,") && has(tip1, partLine) && has(tip1, jobLine) && has(tip1, lvLine) && has(tip1, defLine),
          "W4 시험 투구 설명 — " + partLine + " · " + jobLine + " · " + lvLine + " · " + defLine + " 가 다 있음 · 받은 " + (tip1.empty() ? std::string("못 읽음") : tip1));
    const std::string lv10 = "[\"레벨 10 이상\",true]";
    Check(has(tip2, "{\"id\":9002,") && has(tip2, lv10) && has(tip2, "[\"모든 직업\",false]"),
          "W4 시험 갑옷 설명 — " + lv10 + " · [\"모든 직업\",false] · 받은 " + (tip2.empty() ? std::string("못 읽음") : tip2));

    // ── W5 거절 글 둘 ──
    const std::string sysJob = LineAfter(g_page, "SYS_WRONG_JOB "), sysLv = LineAfter(g_page, "SYS_LEVEL "), sentW5 = LineAfter(g_page, "SENT_EQUIP_W5 ");
    Check(sysJob == "\"이 직업은 끼울 수 없는 장비입니다\"" && sysLv == "\"레벨이 모자라 끼울 수 없습니다\"" && sentW5 == "2",
          "W5 화면 — 9001 · 9002 두 번 누름 → data-sys " + sysJob + " · " + sysLv + " · 소켓 1039 " + (sentW5.empty() ? std::string("?") : sentW5) + "장 (기대 거절 글 둘 · 2)");
    const double job1v = set.Metric(mon, keyJob), lv1v = set.Metric(mon, keyLv);
    Check(job0 >= 0 && lv0 >= 0 && job1v - job0 == 1 && lv1v - lv0 == 1,
          "W5 서버 — wrong_job " + S(static_cast<int64_t>(job0)) + " → " + S(static_cast<int64_t>(job1v)) + " · level_too_low " + S(static_cast<int64_t>(lv0)) + " → " +
              S(static_cast<int64_t>(lv1v)) + " (기대 각 +1)");

    // ── 끝 — 끼우고 빼고 거절된 뒤에도 아이템이 심은 그대로(가방 칸까지) ──
    const auto endDb = DbCells(db, id);
    Check(endDb && *endDb == SEED, "끝 DB — " + (endDb ? Show(*endDb) : std::string("못 읽음")) + " (기대 심은 그대로 " + Show(SEED) + ")");

    Check(set.Alive(ACCOUNT) && set.Alive(CHARACTER) && set.Alive(WORLD) && set.Alive(ZONE), "네 서버가 끝까지 살아 있음");
    return Finish(sb, set);
}
