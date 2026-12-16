// 봇 테스트 — 장비 강화 · 웹 화면 진짜 서버 판 (주변 회귀 · 12-16 장비 강화 설계 9절). 깨지면 웹에서 「강화」를 눌러도 서버가 안 받거나, 받아도 화면 · DB 로 안 이어진다
//   봇 테스트(bot_item_enhance)는 서버만 보고, 가짜 연결 판(check-bag-sort.js)은 서버를 안 띄운다. 이 판은 둘을 한 줄로 잇는다(bot_web_bag_sort 와 같은 짜임)
//     화면에서 누름(진짜 마우스 — 대장장이 → 「강화」 줄 → 가방 칸 0 → 「강화」 단추) → 중계(relay.js) → 존 서버 처리 → 화면 칸 · 채팅 칸 → DB
//   격리 사본의 강화 표 = 한 줄 「1,100,100,3」(늘 성공 · 비용 100) — 결과가 정해진다
//   W1 화면(메뉴의 「강화」 줄 · 칸 0 을 고르면 비용 100 · 성공 100%) · W2 소켓(나간 요청 한 장 = 1150 · 15B · npc = 대장장이 액터 · 칸 0 · 아이템 4 · 단계 0)
//   W3 서버 지표(tried{1,success} 0→1 · money_spent 100) · W4 DB(칸 0 enhance 1 · money 900) · W5 화면(가방 칸 0 「+1」 · 채팅 칸 「강화 성공」)
//   대장장이 액터 번호는 화면이 아니라 봇 B 가 등장 엔트리에서 따로 찾는다 — 화면이 찍은 값끼리 견주면 둘이 같이 틀려도 통과한다
//   필요한 것: 크롬(doctor.js 가 본다) · WebClient 의 ws 꾸러미(WebClient 에서 npm ci) · PATH 의 node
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
    constexpr int TEST_NO = 20;                    // 캐릭터 번호 대역 900,000,020,000 ~ (리포에서 안 쓰는 다음 번호 — bot_item_enhance 가 19 · 12-16 돌려보냄 메모)
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr const char* ACCOUNT = "AccountServer.exe";
    constexpr const char* CHARACTER = "CharacterServer.exe";
    constexpr const char* WORLD = "WorldServer.exe";
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr const char* TABLE = "EnhanceTable.csv";
    const std::string TEST_TABLE = "level,cost,successPct,attack\r\n1,100,100,3\r\n";   // 설계 9절 — 늘 성공 · 비용 100 · 최고 단계 1
    constexpr int32_t DAGGER = 4;                  // 낡은 단검(ItemTable.csv · 장비)
    constexpr int32_t SMITH = 3;                   // NPC 표 3 대장장이 — 맵 0 (42,16) · 반경 10
    constexpr int64_t MONEY = 1000, COST = 100;
    constexpr int WAIT_MS = 5000;
    constexpr int DB_WAIT_MS = 5000;               // 틱 끝 저장(bot_item_enhance 와 같은 값)
    constexpr DWORD PAGE_MS = 120000;              // 크롬 판 한 번 — 입장 30초 · 단계마다 5~10초 + 크롬 띄우고 끄기. 넘으면 잡째 끈다

    std::string S(int64_t v) { return std::to_string(v); }
    std::string Tail(const std::string& s, size_t n = 1500) { return s.size() > n ? s.substr(s.size() - n) : s; }

    // 크롬 판이 찍은 줄 하나 — 「SENT [[1150,15,…]]」 꼴. 못 찾으면 빈 글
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

    // 글 안의 정수를 앞에서부터 모두 — [[1150,15,1076,0,4,0]] → 1150 15 1076 0 4 0
    std::vector<long long> Numbers(const std::string& text)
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

    // [[칸,아이템,개수,단계]…] → 그 칸의 (아이템, 개수, 단계). 없으면 nullopt
    std::optional<std::vector<long long>> CellOf(const std::string& text, long long slot)
    {
        const auto n = Numbers(text);
        if (text.empty() || n.size() % 4 != 0)
            return std::nullopt;
        for (size_t i = 0; i < n.size(); i += 4)
            if (n[i] == slot)
                return std::vector<long long>{ n[i + 1], n[i + 2], n[i + 3] };
        return std::nullopt;
    }

    // JSON 한 줄에서 "key":숫자 — 없으면 -1
    long long JsonInt(const std::string& json, const std::string& key)
    {
        const std::string k = "\"" + key + "\":";
        const size_t at = json.find(k);
        return at == std::string::npos ? -1 : std::atoll(json.c_str() + at + k.size());
    }

    int64_t DbInt(const Db& db, const std::string& sql)
    {
        const auto c = db.Row(GAME_DB, sql);
        return c.empty() || c[0].empty() || c[0] == "NULL" ? -1 : std::atoll(c[0].c_str());
    }

    std::wstring NodeExe()
    {
        wchar_t buf[MAX_PATH] = {};
        return ::SearchPathW(nullptr, L"node.exe", nullptr, MAX_PATH, buf, nullptr) ? std::wstring(buf) : std::wstring();
    }

    // 등장 엔트리에서 그 NPC 표 번호의 액터 번호(bot_item_enhance FindNpc 와 같은 찾기). 없으면 0
    int32_t FindNpc(Bot& bot, int32_t defId)
    {
        int32_t found = 0;
        bot.WaitAny(WAIT_MS, [&](const Packet& p) {
            for (const auto& e : CreateEntries(p))
                if (e.displayChar == DISPLAY_NPC && e.defId == defId)
                {
                    found = e.playerId;
                    return true;
                }
            return false;
        });
        return found;
    }

    std::string g_page;   // 크롬 판 출력 — 실패면 끝에 찍는다

    int Finish(Sandbox& sb, ServerSet& set)
    {
        const int rc = TestHelp::Finish("bot_web_item_enhance");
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
    Sandbox sb("web_item_enhance");
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);   // 웹 화면이 ?account=<번호> 로 개발용 입장 · 봇 B 도 개발용
    const bool tableSet = sb.ReplaceTable(TABLE, TEST_TABLE);
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty() && tableSet, "격리 폴더 준비 (개발용 입장 켬 · 시험 강화 표 1,100,100,3)");

    // ── 서버 넷 ──
    ServerSet set(sb);
    const int mon = sb.P().zoneMon;
    const bool up = set.Start(ACCOUNT, sb.P().accMon) && set.Start(CHARACTER, sb.P().chrMon) &&
                    set.Start(WORLD, sb.P().worldMon) && set.Start(ZONE, mon, 30000);
    Check(up, "서버 넷 기동 (계정 · 캐릭터 · 월드 · 존)");
    if (!up)
        return Finish(sb, set);

    // ── 심기 — A(화면) = 대장장이 곁 (44,16) · 칸 0 낡은 단검 +0 · 돈 1000 / B(봇) = (40,16) 대장장이 액터 번호를 따로 찾는다 ──
    const int64_t idA = TestCharacterId(TEST_NO, 1), idB = TestCharacterId(TEST_NO, 2);
    const std::string ids = S(idA) + "," + S(idB);
    Db db;
    std::string err;
    const bool seeded = db.Exec(GAME_DB,
        "DELETE FROM inventory WHERE character_id IN (" + ids + ");\n"
        "DELETE FROM characters WHERE character_id IN (" + ids + ");\n"
        "INSERT INTO characters (character_id, x, y, map_id, level, exp, job, money) VALUES "
        "(" + S(idA) + ",44,16,0,1,0,1," + S(MONEY) + "),(" + S(idB) + ",40,16,0,1,0,1,0);\n"
        "INSERT INTO inventory (character_id, slot, item_id, count, enhance) VALUES (" + S(idA) + ",0," + S(DAGGER) + ",1,0);\n",
        &err);
    Check(seeded, "심기 — A " + S(idA) + " (44,16) 칸 0 낡은 단검 +0 · 돈 1000 / B " + S(idB) + " (40,16) " + err);
    if (!seeded)
        return Finish(sb, set);

    Bot b;
    const bool inB = b.Connect(sb.P().zone) && b.EnterDev(idB);
    const int32_t smith = inB ? FindNpc(b, SMITH) : 0;
    Check(smith != 0, "B 입장 · 대장장이 액터 번호 " + S(smith) + " (등장 엔트리 NPC 표시 · defId 3)");

    const std::string triedKey = "mmo_enhance_tried_total{level=\"1\",result=\"success\"}";
    const double tried0 = set.Metric(mon, triedKey, -1);
    const double spent0 = set.Metric(mon, "mmo_enhance_money_spent_total", -1);

    // ── 화면 없는 크롬 판 — 잡에 넣어 시한을 넘기면 크롬 · 중계까지 같이 끈다 ──
    const std::wstring node = NodeExe();
    const fs::path script = fs::u8path(BOTTEST_SOURCE) / "WebClient" / "tools" / "check-item-enhance-live.js";
    const fs::path log = sb.Root() / "page.log";
    DWORD code = static_cast<DWORD>(-1);
    bool ended = false;
    if (!node.empty())
    {
        Job job;
        PROCESS_INFORMATION pi{};
        // --data = 격리 폴더 bin — 웹 파일 서버가 서버와 같은 강화 표(1,100,100,3)를 화면에 준다(리포 Run/bin 의 표를 주면 비용이 어긋난다)
        const std::wstring args = L"\"" + script.wstring() + L"\" --zone-port " + std::to_wstring(sb.P().zone) + L" --account " + std::to_wstring(idA) +
                                  L" --data \"" + sb.Bin().wstring() + L"\"";
        if (Launch(node, args, fs::u8path(BOTTEST_SOURCE).wstring(), log.wstring(), job.Handle(), pi))
        {
            ended = ::WaitForSingleObject(pi.hProcess, PAGE_MS) == WAIT_OBJECT_0;
            ::GetExitCodeProcess(pi.hProcess, &code);
            ::CloseHandle(pi.hThread);
            ::CloseHandle(pi.hProcess);
        }
    }   // 잡이 닫히며 남은 크롬 · 중계를 끈다
    b.Heartbeat();
    g_page = ReadBytes(log);
    const bool done = g_page.find("\nDONE") != std::string::npos || g_page.rfind("DONE", 0) == 0;
    const std::string failLine = LineAfter(g_page, "[FAIL] ");
    Check(!node.empty() && ended && code == 0 && done,
          "화면 없는 크롬 판 — " + std::string(node.empty() ? "PATH 에 node 없음" : ended ? "끝 코드 " + S(static_cast<int64_t>(code)) : "시한 넘김") +
              (failLine.empty() ? "" : " · " + failLine));

    // ── W1 화면 — 메뉴의 「강화」 줄 · 칸 0 을 고른 강화 창 ──
    const std::string menu = LineAfter(g_page, "MENU "), shopLine = LineAfter(g_page, "SHOP ");
    const bool hasRow = menu.find("\"smith\":true") != std::string::npos;
    const long long pickSlot = JsonInt(shopLine, "slot"), pickItem = JsonInt(shopLine, "itemId"), pickLevel = JsonInt(shopLine, "level");
    const long long cost = JsonInt(shopLine, "cost"), pct = JsonInt(shopLine, "pct");
    Check(hasRow && pickSlot == 0 && pickItem == DAGGER && pickLevel == 0 && cost == COST && pct == 100,
          "W1 화면 — 대장장이 메뉴 " + (menu.empty() ? std::string("(못 읽음)") : menu) + " · 강화 창 " + (shopLine.empty() ? std::string("(못 읽음)") : shopLine) +
              " (기대 「강화」 줄 있음 · 칸 0 · 아이템 4 · 단계 0 · 비용 100 · 성공 100%)");

    // ── W2 소켓 — 진짜 마우스로 「강화」를 누르면 나간 요청 한 장 ──
    const std::string sentLine = LineAfter(g_page, "SENT ");
    const auto sent = Numbers(sentLine);
    const bool oneReq = !sentLine.empty() && sent.size() == 6;
    Check(oneReq && sent[0] == 1150 && sent[1] == 15 && sent[2] == smith && sent[3] == 0 && sent[4] == DAGGER && sent[5] == 0,
          "W2 소켓 — 나간 강화 요청 " + (sentLine.empty() ? std::string("(못 읽음)") : sentLine) + " [종류,길이,npc,칸,아이템,단계] (기대 한 장 [1150,15," + S(smith) + ",0,4,0])");
    const std::string resultLine = LineAfter(g_page, "RESULT ");
    const auto res = Numbers(resultLine);
    Check(res.size() == 4 && res[0] == 0 && res[1] == 0 && res[2] == 1 && res[3] == 8,
          "W2 소켓 — 받은 결과 " + (resultLine.empty() ? std::string("(못 읽음)") : resultLine) + " [칸,결과,단계,크기] (기대 한 장 [0,0(SUCCESS),1,8])");

    // ── W3 서버 지표 ──
    const double tried1 = set.Metric(mon, triedKey, -1);
    const double spent1 = set.Metric(mon, "mmo_enhance_money_spent_total", -1);
    Check(tried0 == 0 && tried1 == 1 && spent0 == 0 && spent1 == static_cast<double>(COST),
          "W3 서버 지표 — " + triedKey + " " + S(static_cast<int64_t>(tried0)) + " → " + S(static_cast<int64_t>(tried1)) + " · mmo_enhance_money_spent_total " +
              S(static_cast<int64_t>(spent0)) + " → " + S(static_cast<int64_t>(spent1)) + " (기대 0 → 1 · 0 → 100 · 없으면 -1)");

    // ── W4 DB ──
    int64_t enh = -1, money = -1;
    const bool saved = TestHelp::WaitUntil([&] {
        enh = DbInt(db, "SELECT enhance FROM inventory WHERE character_id=" + S(idA) + " AND slot=0 AND item_id=" + S(DAGGER) + ";");
        money = DbInt(db, "SELECT money FROM characters WHERE character_id=" + S(idA) + ";");
        if (enh == 1 && money == MONEY - COST)
            return true;
        ::Sleep(200);
        return false;
    }, DB_WAIT_MS);
    Check(saved, "W4 DB — 칸 0 낡은 단검 enhance " + S(enh) + " · money " + S(money) + " (기대 1 · 900)");

    // ── W5 화면 — 가방 칸 0 「+1」 · 채팅 칸 「강화 성공」 ──
    const std::string before = LineAfter(g_page, "BEFORE "), after = LineAfter(g_page, "AFTER "), chat = LineAfter(g_page, "CHAT ");
    const auto c0 = CellOf(before, 0), c1 = CellOf(after, 0);
    const bool chatOk = chat.find("강화 성공 — ") != std::string::npos && chat.find("+1") != std::string::npos;
    Check(c0 && (*c0)[0] == DAGGER && (*c0)[2] == 0 && c1 && (*c1)[0] == DAGGER && (*c1)[1] == 1 && (*c1)[2] == 1 && chatOk,
          "W5 화면 — 가방 칸 0 앞 " + (c0 ? S((*c0)[0]) + "x" + S((*c0)[1]) + "+" + S((*c0)[2]) : std::string("없음")) + " → 뒤 " +
              (c1 ? S((*c1)[0]) + "x" + S((*c1)[1]) + "+" + S((*c1)[2]) : std::string("없음")) + " · 채팅 칸 " + (chat.empty() ? std::string("(못 읽음)") : chat) +
              " (기대 4x1+0 → 4x1+1 · 「강화 성공 — 낡은 단검 +1」 한 줄)");

    b.Close();
    Check(set.Alive(ACCOUNT) && set.Alive(CHARACTER) && set.Alive(WORLD) && set.Alive(ZONE), "네 서버가 끝까지 살아 있음");
    return Finish(sb, set);
}
