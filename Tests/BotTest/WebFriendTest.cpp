// 봇 테스트 — 친구 목록 · 웹 화면 진짜 서버 판 (주변 회귀 · 12-16 친구 목록 설계 12절). 깨지면 웹에서 「추가」 · 「삭제」를 눌러도 서버가 안 받거나,
//   받아도 화면 · 알림 · DB 로 안 이어진다. 봇 테스트(bot_friend)는 서버만 본다 — 이 판은 화면 → 중계 → 존 · 월드 → 화면 · DB 를 한 줄로 잇는다(bot_web_item_enhance 와 같은 짜임)
//   사람 둘: W = 화면(소유 행 FWEB01 · 개발용 입장) · P = C++ 봇(소유 행 FWEB02 · 개발용 입장). P 는 W 를 미리 추가해 둔다(DB 심기) — 그래서 W 가 P 를 추가하면 곧바로 「접속 중」
//   W1 추가 — 소켓 1160 한 장 · 화면 줄 「FWEB02 · 접속 중」 · 지표 results{add,ok} +1 · 깃발 시점 DB (W,P) active 1
//   W2 상대 나감 — P 를 끊으면 화면 알림 줄 「FWEB02 님이 접속을 끊었습니다」 · 줄 「접속 안 함」
//   W3 삭제 — 소켓 1161 한 장 · 지표 results{remove,ok} +1 · DB active 0 · 화면 줄 없음 · 크롬 판 DONE
//   캐릭터 번호 대역 22 — 리포에서 안 쓰는 다음 번호(bot_friend 가 21 · 12-16 돌려보냄 메모 · FriendTest.cpp 머리 주석)
//   필요한 것: 크롬(doctor.js 가 본다) · WebClient 의 ws 꾸러미(WebClient 에서 npm ci) · PATH 의 node
#include <cstdio>
#include <cstdlib>
#include <cstring>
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
    constexpr int TEST_NO = 22;                    // 캐릭터 번호 대역 900,000,022,000 ~ (리포에서 안 쓰는 다음 번호 · bot_friend 가 21)
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr const char* ACCOUNT = "AccountServer.exe";
    constexpr const char* CHARACTER = "CharacterServer.exe";
    constexpr const char* WORLD = "WorldServer.exe";
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr const char* NAME_W = "FWEB01";
    constexpr const char* NAME_P = "FWEB02";
    constexpr uint16_t FRIEND_LIST = 1162;         // 숫자로 — Protocol.h 이름에 안 기댄다(bot_friend 와 같은 까닭)
    constexpr int WAIT_MS = 5000;
    constexpr DWORD PAGE_MS = 120000;              // 크롬 판 한 번 — 입장 30초 · 단계마다 5초 · 나감 알림 15초 + 크롬 띄우고 끄기. 넘으면 잡째 끈다

    std::string S(int64_t v) { return std::to_string(v); }
    std::string I(double v) { return std::to_string(static_cast<int64_t>(v)); }
    std::string Tail(const std::string& s, size_t n = 1500) { return s.size() > n ? s.substr(s.size() - n) : s; }

    // 크롬 판이 찍은 줄 하나 — 「SENT_ADD 1」 꼴. 못 찾으면 빈 글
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
    long long IntAfter(const std::string& log, const std::string& tag)
    {
        const std::string v = LineAfter(log, tag);
        return v.empty() ? -1 : std::atoll(v.c_str());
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

    std::wstring Wide(const char* s) { return std::wstring(s, s + std::strlen(s)); }

    std::string g_page;   // 크롬 판 출력 — 실패면 끝에 찍는다

    int Finish(Sandbox& sb, ServerSet& set)
    {
        const int rc = TestHelp::Finish("bot_web_friend");
        if (rc != 0)
        {
            std::printf("--- 크롬 판 출력\n%s\n--- 존 로그 끝\n%s\n--- 월드 로그 끝\n%s\n", Tail(g_page).c_str(), Tail(set.Log(ZONE)).c_str(), Tail(set.Log(WORLD)).c_str());
            sb.Keep();
        }
        return rc;
    }
}

int main()
{
    Sandbox sb("web_friend");
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);   // 웹 화면이 ?account=<번호> 로 개발용 입장 · 봇 P 도 개발용
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty(), "격리 폴더 준비 (개발용 입장 켬)");

    // ── 서버 넷 — 친구의 접속 여부 · 알림은 월드 서버가 정한다 ──
    ServerSet set(sb);
    const int mon = sb.P().zoneMon, worldMon = sb.P().worldMon;
    const bool up = set.Start(ACCOUNT, sb.P().accMon) && set.Start(CHARACTER, sb.P().chrMon) &&
                    set.Start(WORLD, worldMon) && set.Start(ZONE, mon, 30000);
    Check(up, "서버 넷 기동 (계정 · 캐릭터 · 월드 · 존)");
    if (!up)
        return Finish(sb, set);
    Check(TestHelp::WaitUntil([&] { if (set.Metric(worldMon, "mmo_world_zones") == 1) return true; ::Sleep(100); return false; }, 15000),
          "전제 — 월드 서버에 존 한 대");

    // ── 심기 — 소유 행 W · P · 캐릭터 행(마을 · 직업 1 — 화면이 직업 고르기 창을 안 띄우게) · 친구 줄은 (P, W) active 1 하나 ──
    const int64_t idW = TestCharacterId(TEST_NO, 1), idP = TestCharacterId(TEST_NO, 2);
    const std::string ids = S(idW) + "," + S(idP);
    Db db;
    std::string err;
    const bool seeded = db.Exec(GAME_DB,
        "INSERT INTO character_roster (character_id,account_id,slot,name,look) VALUES (" + S(idW) + ",0,NULL,'" + NAME_W + "',X'010000000000'),(" +
            S(idP) + ",0,NULL,'" + NAME_P + "',X'010000000000') ON DUPLICATE KEY UPDATE name=VALUES(name),look=VALUES(look),deleted_at=NULL;\n"
        "DELETE FROM inventory WHERE character_id IN (" + ids + ");\n"
        "DELETE FROM characters WHERE character_id IN (" + ids + ");\n"
        "INSERT INTO characters (character_id,x,y,map_id,level,exp,job,money) VALUES (" + S(idW) + ",30,30,0,1,0,1,0),(" + S(idP) + ",32,30,0,1,0,1,0);\n"
        "DELETE FROM character_friend WHERE character_id IN (" + ids + ") OR friend_id IN (" + ids + ");\n"
        "INSERT INTO character_friend (character_id,friend_id,active) VALUES (" + S(idP) + "," + S(idW) + ",1);\n",
        &err);
    const int64_t pw = DbInt(db, "SELECT active FROM character_friend WHERE character_id=" + S(idP) + " AND friend_id=" + S(idW) + ";");
    const int64_t wRows = DbInt(db, "SELECT COUNT(*) FROM character_friend WHERE character_id=" + S(idW) + ";");
    Check(seeded && pw == 1 && wRows == 0, "심기 — 소유 행 W " + std::string(NAME_W) + " · P " + NAME_P + " · DB (P,W) active " + S(pw) + " · W 의 줄 " + S(wRows) +
                                               " (기대 1 · 0) " + Tail(err, 300));
    if (!seeded)
        return Finish(sb, set);

    // ── P 개발용 입장 — 입장 목록 = {W}(W 는 아직 없어 접속 0) ──
    Bot p;
    const bool inP = p.Connect(sb.P().zone) && p.EnterDev(idP) && p.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS).has_value();
    int listRows = -1;
    int64_t listId = 0;
    if (inP)
        p.WaitAny(WAIT_MS, [&](const Packet& pk) {
            if (static_cast<uint16_t>(pk.type) != FRIEND_LIST || pk.bytes.size() < 6 || static_cast<uint8_t>(pk.bytes[4]) != 1)   // KNOWN 목록까지
                return false;
            listRows = static_cast<uint8_t>(pk.bytes[5]);
            if (listRows >= 1 && pk.bytes.size() >= 6 + 21)
                std::memcpy(&listId, pk.bytes.data() + 6, sizeof(listId));
            return true;
        });
    Check(inP && listRows == 1 && listId == idW, "전제 — P 입장 · KNOWN 목록 " + S(listRows) + "줄 · 첫 줄 번호 " + S(listId) + " (기대 1줄 · W " + S(idW) + ")");

    const std::string addOk = "mmo_friend_results_total{op=\"add\",result=\"ok\"}";
    const std::string removeOk = "mmo_friend_results_total{op=\"remove\",result=\"ok\"}";
    const double add0 = set.Metric(mon, addOk, -1), remove0 = set.Metric(mon, removeOk, -1);

    // ── 화면 없는 크롬 판 — 잡에 넣어 시한을 넘기면 크롬 · 중계까지 같이 끈다. 깃발을 보면 P 를 끊는다 ──
    const std::wstring node = NodeExe();
    const fs::path script = fs::u8path(BOTTEST_SOURCE) / "WebClient" / "tools" / "check-friend-live.js";
    const fs::path log = sb.Root() / "page.log";
    const fs::path flag = sb.Root() / "added.flag";
    DWORD code = static_cast<DWORD>(-1);
    bool ended = false, flagSeen = false;
    DWORD closedAt = 0;
    int64_t appliedMs = -1;
    int64_t flagDb = -2;
    double flagAdd = -1;
    if (!node.empty())
    {
        Job job;
        PROCESS_INFORMATION pi{};
        const std::wstring args = L"\"" + script.wstring() + L"\" --zone-port " + std::to_wstring(sb.P().zone) + L" --account " + std::to_wstring(idW) +
                                  L" --name " + Wide(NAME_P) + L" --flag \"" + flag.wstring() + L"\"";
        if (Launch(node, args, fs::u8path(BOTTEST_SOURCE).wstring(), log.wstring(), job.Handle(), pi))
        {
            const DWORD start = ::GetTickCount();
            DWORD lastBeat = start;
            for (;;)
            {
                if (::WaitForSingleObject(pi.hProcess, 100) == WAIT_OBJECT_0)
                {
                    ended = true;
                    break;
                }
                if (::GetTickCount() - start > PAGE_MS)
                    break;
                if (!flagSeen && fs::exists(flag))
                {
                    // 화면이 「접속 중」을 그렸다 — 그 시점의 DB · 지표를 읽고 P 를 끊는다(화면이 나감 알림을 기다린다)
                    flagSeen = true;
                    flagDb = DbInt(db, "SELECT active FROM character_friend WHERE character_id=" + S(idW) + " AND friend_id=" + S(idP) + ";");
                    flagAdd = set.Metric(mon, addOk, -1);
                    p.Close();
                    closedAt = ::GetTickCount();
                }
                if (closedAt != 0 && appliedMs < 0 && set.Metric(mon, "mmo_friend_notice_applied_total{change=\"offline\"}", -1) >= 1)
                    appliedMs = static_cast<int64_t>(::GetTickCount() - closedAt);   // 진단 — 존이 W 에게 나감 알림을 보낼 때까지
                if (!p.Closed() && ::GetTickCount() - lastBeat > 5000)
                {
                    lastBeat = ::GetTickCount();
                    p.Heartbeat();   // 존 세션 시한(60초) — 크롬 판이 도는 동안 P 가 끊기지 않게
                }
            }
            ::GetExitCodeProcess(pi.hProcess, &code);
            ::CloseHandle(pi.hThread);
            ::CloseHandle(pi.hProcess);
        }
    }   // 잡이 닫히며 남은 크롬 · 중계를 끈다
    g_page = ReadBytes(log);
    const bool done = g_page.find("\nDONE") != std::string::npos || g_page.rfind("DONE", 0) == 0;
    const std::string failLine = LineAfter(g_page, "[FAIL] ");
    Check(!node.empty() && ended && code == 0 && done,
          "화면 없는 크롬 판 — " + std::string(node.empty() ? "PATH 에 node 없음" : ended ? "끝 코드 " + S(static_cast<int64_t>(code)) : "시한 넘김") +
              (failLine.empty() ? "" : " · " + failLine));

    // ── W1 추가 ──
    const long long sentAdd = IntAfter(g_page, "SENT_ADD ");
    const std::string rowAdd = LineAfter(g_page, "ROW_AFTER_ADD ");
    const bool rowOnline = rowAdd.find(std::string("\"name\":\"") + NAME_P + "\"") != std::string::npos && rowAdd.find("\"online\":true") != std::string::npos;
    Check(sentAdd == 1, "W1 소켓 — 나간 추가 요청(1160) " + S(sentAdd) + "장 (기대 1 · -1 = 못 읽음) · " + LineAfter(g_page, "SENT "));
    Check(rowOnline, "W1 화면 — 추가 뒤 줄 " + (rowAdd.empty() ? std::string("(못 읽음)") : rowAdd) + " (기대 FWEB02 · 접속 중 — P 가 W 를 미리 추가해 둠)");
    Check(flagSeen && add0 >= 0 && flagAdd == add0 + 1, "W1 서버 지표 — results{add,ok} " + I(add0) + " → " + I(flagAdd) + " (기대 +1 · 깃발 시점)");
    Check(flagSeen && flagDb == 1, "W1 DB — 깃발 시점 (W,P) active " + S(flagDb) + " (기대 1 · -1 = 줄 없음 · -2 = 깃발 안 옴)");

    // ── W2 상대 나감 ──
    const std::string sys = LineAfter(g_page, "SYSTEM "), rowLeave = LineAfter(g_page, "ROW_AFTER_LEAVE ");
    const bool alert = sys.find(std::string(NAME_P) + " 님이 접속을 끊었습니다") != std::string::npos;
    const bool rowOff = rowLeave.find(std::string("\"name\":\"") + NAME_P + "\"") != std::string::npos && rowLeave.find("\"online\":false") != std::string::npos;
    Check(flagSeen && alert, "W2 화면 알림 줄 — " + (sys.empty() ? std::string("(못 읽음)") : sys) + " (기대 「FWEB02 님이 접속을 끊었습니다」 포함)");
    Check(flagSeen && rowOff, "W2 화면 줄 — " + (rowLeave.empty() ? std::string("(못 읽음)") : rowLeave) + " (기대 FWEB02 · 접속 안 함)");

    // ── W3 삭제 ──
    const long long sentRemove = IntAfter(g_page, "SENT_REMOVE ");
    const double remove1 = set.Metric(mon, removeOk, -1);
    const int64_t endDb = DbInt(db, "SELECT active FROM character_friend WHERE character_id=" + S(idW) + " AND friend_id=" + S(idP) + ";");
    const std::string rowsEnd = LineAfter(g_page, "ROWS_END ");
    Check(sentRemove == 1, "W3 소켓 — 나간 삭제 요청(1161) " + S(sentRemove) + "장 (기대 1)");
    Check(remove0 >= 0 && remove1 == remove0 + 1, "W3 서버 지표 — results{remove,ok} " + I(remove0) + " → " + I(remove1) + " (기대 +1)");
    Check(endDb == 0, "W3 DB — (W,P) active " + S(endDb) + " (기대 0 — 지우지 않고 표시만)");
    Check(rowsEnd == "[]", "W3 화면 — 삭제 뒤 줄 " + (rowsEnd.empty() ? std::string("(못 읽음)") : rowsEnd) + " (기대 [] · 줄 없음)");

    Check(set.Alive(ACCOUNT) && set.Alive(CHARACTER) && set.Alive(WORLD) && set.Alive(ZONE), "네 서버가 끝까지 살아 있음");
    // 진단 한 줄 — 칸이 깨졌을 때 어디서 끊겼나(월드가 알림을 냈나 · 존이 받았나)를 바로 보게. 판정에는 안 쓴다
    std::printf("진단 — 월드 notice_sent{offline} %s · {refresh} %s · watch_received{add} %s · watchers %s · 존 world_recv{notice} %s · notice_applied{offline} %s · world_gone{notice} %s · mmo_world_online %s\n",
                I(set.Metric(worldMon, "mmo_world_friend_notice_sent_total{change=\"offline\"}", -1)).c_str(),
                I(set.Metric(worldMon, "mmo_world_friend_notice_sent_total{change=\"refresh\"}", -1)).c_str(),
                I(set.Metric(worldMon, "mmo_world_friend_watch_received_total{mode=\"add\"}", -1)).c_str(),
                I(set.Metric(worldMon, "mmo_world_friend_watchers", -1)).c_str(),
                I(set.Metric(mon, "mmo_friend_world_recv_total{kind=\"notice\"}", -1)).c_str(),
                I(set.Metric(mon, "mmo_friend_notice_applied_total{change=\"offline\"}", -1)).c_str(),
                I(set.Metric(mon, "mmo_friend_world_gone_total{kind=\"notice\"}", -1)).c_str(),
                I(set.Metric(worldMon, "mmo_world_online", -1)).c_str());
    std::printf("진단 — P 를 끊은 뒤 존이 W 에게 나감 알림을 적용하기까지 %lld ms (지표를 100ms 마다 읽음 · -1 = 크롬 판이 도는 동안 못 봄)\n",
                static_cast<long long>(appliedMs));
    return Finish(sb, set);
}
