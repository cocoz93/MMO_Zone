// 봇 테스트 — 1:1 결투 · 웹 화면 진짜 서버 판 (주변 회귀 · 12-16 결투 설계 11절). 깨지면 웹에서 캐릭터 메뉴 「결투」 · 신청 창 「수락」을 눌러도 서버가 안 받거나,
//   받아도 화면(결투 상대 · 체력 1 · 안내 줄) · 지표 · DB 로 안 이어진다. 봇 테스트(bot_duel)는 서버만 본다 — 이 판은 화면 → 중계 → 존 → 화면 · DB 를 한 줄로 잇는다(bot_web_friend 와 같은 짜임)
//   사람 둘: W = 화면(소유 행 DWEB01 · 도적 레벨 1 · 맵 1 (58,60) · 개발용 입장) · V = C++ 봇(소유 행 DWEB02 · 도적 레벨 99 · (61,60) · 거리 3 — 평타 사거리 안 · bot_duel 의 A–B 와 같은 자리)
//   WD1 준비 — 서버 넷 · 심기 · V 입장 · 크롬 입장(내 체력 가득 · V 가 화면에 보임)
//   WD2 신청 — W 가 진짜 마우스로 V → 메뉴 「결투」 · 소켓 1170 한 장(대상 V) · V 가 ASK(신청자 W) · requests +1
//   WD3 시작 — V 가 수락 · 화면 결투 상대 = V · 「결투를 시작합니다: DWEB02」 · V 가 START(상대 W) · opened +1 · active 1
//   WD4 바닥 — V 가 600ms 마다 평타 · 화면 체력 1 · 쓰러짐 아님 · 「결투에서 졌습니다」 · V 가 END(DEFEATED, W) · floored +1 · ended{defeated} +1 · deaths 그대로
//   WD5 두 번째 — V 가 신청 · 화면 신청 창 → 진짜 마우스로 「수락」 · 소켓 1171 한 장(신청 번호 = 화면이 받은 번호 · 수락 1) · V 가 START · opened +2(누계)
//   WD6 떠남 — V 를 끊으면 화면 결투 상대 0(머리 위 「결투」 표시가 사라지는 조건) · 「상대가 자리를 떠 결투가 끝났습니다」 · ended{left} +1 · active 0
//   WD7 DB — 크롬을 닫은 뒤 W 행 hp 1 · map_id 1 · level 1(결투 바닥은 죽음이 아니다 — 마을로 안 가고 체력도 안 찬다)
//   캐릭터 번호 대역 24 — 리포에서 안 쓰는 다음 번호(bot_duel 이 23 · 12-16 돌려보냄 메모)
//   필요한 것: 크롬(doctor.js 가 본다) · WebClient 의 ws 꾸러미(WebClient 에서 npm ci) · PATH 의 node
#include <cstdio>
#include <cstdlib>
#include <cstring>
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
    constexpr int TEST_NO = 24;                    // 캐릭터 번호 대역 900,000,024,000 ~ (리포에서 안 쓰는 다음 번호 · bot_duel 이 23)
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr const char* ACCOUNT = "AccountServer.exe";
    constexpr const char* CHARACTER = "CharacterServer.exe";
    constexpr const char* WORLD = "WorldServer.exe";
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr const char* NAME_W = "DWEB01";
    constexpr const char* NAME_V = "DWEB02";
    constexpr int WAIT_MS = 5000;
    constexpr int DUEL_WAIT_MS = 3000;             // 와야 할 결투 패킷(bot_duel 과 같은 값)
    constexpr int HIT_WAIT_MS = 1500;              // 평타 한 대의 DAMAGE(bot_duel 과 같은 값)
    constexpr int ATTACK_GAP_MS = 600;             // 서버 쿨타임 480ms(Combat.h)보다 길게 — 쿨타임 거절이 안 나게(bot_duel 과 같은 값)
    constexpr int MAX_SWINGS = 10;                 // 바닥까지 최대 몇 대(bot_duel 과 같은 값)
    constexpr int FLOOR_SWING = 6;                 // 680 = 119 × 5 + 85 → 여섯째가 막타(도적 99 → 도적 1 · bot_duel 과 같은 표)
    constexpr int32_t HP_LV1 = 680;                // 도적 1 최대 체력
    constexpr int JOB_THIEF = 2;
    constexpr int MAP_FIELD = 1;
    constexpr int64_t EXP_LV99 = 27095009;         // 누적 경험치(LevelTable.h)
    constexpr int DB_WAIT_MS = 5000;               // 크롬을 닫은 뒤 W 의 저장이 DB 에 닿을 때까지
    constexpr DWORD PAGE_MS = 150000;              // 크롬 판 한 번 — 입장 30초 · 단계마다 5초 · 바닥 15초 · 떠남 15초 + 크롬 띄우고 끄기. 넘으면 잡째 끈다

    std::string S(int64_t v) { return std::to_string(v); }
    std::string I(double v) { return std::to_string(static_cast<int64_t>(v)); }
    std::string Tail(const std::string& s, size_t n = 1500) { return s.size() > n ? s.substr(s.size() - n) : s; }
    bool Has(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

    // 크롬 판이 찍은 줄 하나 — 「SENT_REQUEST 1」 꼴. 못 찾으면 빈 글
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
    // JSON 한 줄 안에서 key 바로 뒤의 정수 — 「"ask":{"id":3」 꼴. 못 찾으면 -1
    long long IntAfterKey(const std::string& line, const std::string& key)
    {
        const size_t at = line.find(key);
        return at == std::string::npos ? -1 : std::atoll(line.c_str() + at + key.size());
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

    std::string g_page;   // 크롬 판 출력 — 실패면 끝에 찍는다

    int Finish(Sandbox& sb, ServerSet& set)
    {
        const int rc = TestHelp::Finish("bot_web_duel");
        if (rc != 0)
        {
            std::printf("--- 크롬 판 출력\n%s\n--- 존 로그 끝\n%s\n", Tail(g_page, 3000).c_str(), Tail(set.Log(ZONE)).c_str());
            sb.Keep();
        }
        return rc;
    }

    std::string Got(bool b) { return b ? "받음" : "안 옴"; }
}

int main()
{
    Sandbox sb("web_duel");
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);   // 웹 화면이 ?account=<번호> 로 개발용 입장 · 봇 V 도 개발용
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty(), "WD1 격리 폴더 준비 (개발용 입장 켬)");

    // ── 서버 넷 — 다른 웹 판(bot_web_friend · bot_web_bag_sort)과 같은 차림 ──
    ServerSet set(sb);
    const int mon = sb.P().zoneMon, worldMon = sb.P().worldMon;
    const bool up = set.Start(ACCOUNT, sb.P().accMon) && set.Start(CHARACTER, sb.P().chrMon) &&
                    set.Start(WORLD, worldMon) && set.Start(ZONE, mon, 30000);
    Check(up, "WD1 서버 넷 기동 (계정 · 캐릭터 · 월드 · 존)");
    if (!up)
        return Finish(sb, set);
    Check(TestHelp::WaitUntil([&] { if (set.Metric(worldMon, "mmo_world_zones") == 1) return true; ::Sleep(100); return false; }, 15000),
          "WD1 전제 — 월드 서버에 존 한 대");

    // ── 심기 — 소유 행(이름) · 캐릭터 행 둘. 맵 1 몬스터 구역(5~55 · 65~115) 사이 틈 · hp -1 = 가득 · 도적(직업 고르기 창이 안 뜬다) ──
    const int64_t idW = TestCharacterId(TEST_NO, 1), idV = TestCharacterId(TEST_NO, 2);
    const std::string ids = S(idW) + "," + S(idV);
    Db db;
    std::string err;
    const bool seeded = db.Exec(GAME_DB,
        "INSERT INTO character_roster (character_id,account_id,slot,name,look) VALUES (" + S(idW) + ",0,NULL,'" + NAME_W + "',X'010000000000'),(" +
            S(idV) + ",0,NULL,'" + NAME_V + "',X'010000000000') ON DUPLICATE KEY UPDATE name=VALUES(name),look=VALUES(look),deleted_at=NULL;\n"
        "DELETE FROM inventory WHERE character_id IN (" + ids + ");\n"
        "DELETE FROM characters WHERE character_id IN (" + ids + ");\n"
        "INSERT INTO characters (character_id,x,y,map_id,hp,level,exp,job,money) VALUES (" + S(idW) + ",58,60," + S(MAP_FIELD) + ",-1,1,0," + S(JOB_THIEF) + ",0),(" +
            S(idV) + ",61,60," + S(MAP_FIELD) + ",-1,99," + S(EXP_LV99) + "," + S(JOB_THIEF) + ",0);\n",
        &err);
    const int64_t rows = DbInt(db, "SELECT COUNT(*) FROM characters WHERE character_id IN (" + ids + ");");
    Check(seeded && rows == 2, "WD1 심기 — 소유 행 W " + std::string(NAME_W) + " · V " + NAME_V + " · 캐릭터 행 " + S(rows) + " (기대 2 · 맵 1 · 도적 · W 레벨 1 · V 레벨 99) " + Tail(err, 300));
    if (!seeded)
        return Finish(sb, set);

    // ── V 개발용 입장 ──
    Bot v;
    int32_t vActor = 0;
    if (v.Connect(sb.P().zone) && v.EnterDev(idV))
        if (const auto me = v.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS))
            vActor = me->playerId;
    Check(vActor != 0, "WD1 전제 — V 입장 · 액터 " + S(vActor));
    if (vActor == 0)
        return Finish(sb, set);

    const std::string REQ = "mmo_duel_requests_total", OPEN = "mmo_duel_opened_total", ACTIVE = "mmo_duel_active", FLOOR = "mmo_duel_floored_total";
    const std::string DEFEATED = "mmo_duel_ended_total{why=\"defeated\"}", LEFT = "mmo_duel_ended_total{why=\"left\"}";
    const double req0 = set.Metric(mon, REQ, -1), open0 = set.Metric(mon, OPEN, -1), floor0 = set.Metric(mon, FLOOR, -1);
    const double defeated0 = set.Metric(mon, DEFEATED, -1), left0 = set.Metric(mon, LEFT, -1), deaths0 = set.MetricSum(mon, "mmo_deaths_total");

    // ── 화면 없는 크롬 판 — 잡에 넣어 시한을 넘기면 크롬 · 중계까지 같이 끈다. V 는 단계(step)마다 화면을 따라 움직인다 ──
    //   0 W 의 신청을 기다려 수락 · 1 평타로 바닥까지 · 2 깃발 floored → V 가 신청 · 3 V 의 START(화면이 수락) · 4 깃발 accepted → V 를 끊음 · 5 끝 기다림
    const std::wstring node = NodeExe();
    const fs::path script = fs::u8path(BOTTEST_SOURCE) / "WebClient" / "tools" / "check-duel-live.js";
    const fs::path log = sb.Root() / "page.log";
    const fs::path flag = sb.Root() / "duel";
    const fs::path flagFloored = sb.Root() / "duel.floored", flagAccepted = sb.Root() / "duel.accepted";
    DWORD code = static_cast<DWORD>(-1);
    bool ended = false;
    int step = 0;
    std::optional<MSG_S2C_DUEL_ASK> ask1;
    std::optional<MSG_S2C_DUEL_START> start1, start2;
    std::optional<MSG_S2C_DUEL_END> end1;
    std::optional<MSG_S2C_DUEL_FAIL> fail2;
    int32_t wActor = 0;
    int swings = 0;
    int32_t lastRemain = -1;
    std::string hits;
    ULONGLONG lastAttack = 0;
    double reqAtAsk = -1, openAtStart = -1, activeAtStart = -1, floorAt = -1, defeatedAt = -1, deathsAt = -1, openAtStart2 = -1;
    DWORD closedAt = 0;
    int64_t leftAppliedMs = -1;
    if (!node.empty())
    {
        Job job;
        PROCESS_INFORMATION pi{};
        const std::wstring args = L"\"" + script.wstring() + L"\" --zone-port " + std::to_wstring(sb.P().zone) + L" --account " + std::to_wstring(idW) +
                                  L" --opp " + std::to_wstring(vActor) + L" --flag \"" + flag.wstring() + L"\"";
        if (Launch(node, args, fs::u8path(BOTTEST_SOURCE).wstring(), log.wstring(), job.Handle(), pi))
        {
            const DWORD start = ::GetTickCount();
            DWORD lastBeat = start;
            for (;;)
            {
                if (::WaitForSingleObject(pi.hProcess, 0) == WAIT_OBJECT_0)
                {
                    ended = true;
                    break;
                }
                if (::GetTickCount() - start > PAGE_MS)
                    break;
                switch (step)
                {
                case 0:   // W 의 신청(화면 메뉴 「결투」) → 수락 → START(상대 W)
                    if (const auto a = v.WaitFor<MSG_S2C_DUEL_ASK>(100, [&](const MSG_S2C_DUEL_ASK& m) { return m.from.characterId == idW; }))
                    {
                        ask1 = a;
                        reqAtAsk = set.Metric(mon, REQ, -1);
                        MSG_C2S_DUEL_ANSWER m{};
                        m.requestId = a->requestId;
                        m.accept = 1;
                        v.Send(m);
                        start1 = v.WaitFor<MSG_S2C_DUEL_START>(DUEL_WAIT_MS, [&](const MSG_S2C_DUEL_START& s) { return s.opponent.characterId == idW; });
                        if (start1)
                        {
                            wActor = start1->opponent.actorId;
                            openAtStart = set.Metric(mon, OPEN, -1);
                            activeAtStart = set.Metric(mon, ACTIVE, -1);
                        }
                        step = 1;
                    }
                    break;
                case 1:   // 평타 — DAMAGE 의 남은 체력이 1 이 될 때까지 · 그 뒤 END(DEFEATED)
                {
                    if (wActor == 0 || swings >= MAX_SWINGS)
                    {
                        step = 2;
                        break;
                    }
                    const ULONGLONG now = ::GetTickCount64();
                    if (lastAttack != 0 && now - lastAttack < static_cast<ULONGLONG>(ATTACK_GAP_MS))
                        ::Sleep(static_cast<DWORD>(ATTACK_GAP_MS - (now - lastAttack)));
                    MSG_C2S_ATTACK m{};
                    m.targetId = wActor;
                    v.Send(m, MsgType::C2S_ATTACK);
                    lastAttack = ::GetTickCount64();
                    ++swings;
                    const auto d = v.WaitFor<MSG_S2C_DAMAGE>(HIT_WAIT_MS, [&](const MSG_S2C_DAMAGE& x) { return x.attackerId == vActor && x.targetId == wActor; });
                    hits += (hits.empty() ? "" : " ") + (d ? S(d->damage) + "→" + S(d->remainHp) : std::string("안 맞음"));
                    if (d)
                        lastRemain = d->remainHp;
                    if (d && d->remainHp <= 1)
                    {
                        end1 = v.WaitFor<MSG_S2C_DUEL_END>(DUEL_WAIT_MS);
                        floorAt = set.Metric(mon, FLOOR, -1);
                        defeatedAt = set.Metric(mon, DEFEATED, -1);
                        deathsAt = set.MetricSum(mon, "mmo_deaths_total");
                        step = 2;
                    }
                    break;
                }
                case 2:   // 화면이 체력 1 · 진 안내를 그렸다 → V 가 신청
                    v.WaitAny(100, [](const Packet&) { return false; });   // 받기만 — 소켓이 차지 않게
                    if (fs::exists(flagFloored) && wActor != 0)
                    {
                        MSG_C2S_DUEL_REQUEST m{};
                        m.targetId = wActor;
                        v.Send(m);
                        step = 3;
                    }
                    break;
                case 3:   // 화면이 「수락」을 누르면 V 에게도 START
                    if ((start2 = v.WaitFor<MSG_S2C_DUEL_START>(100, [&](const MSG_S2C_DUEL_START& s) { return s.opponent.characterId == idW; })))
                    {
                        openAtStart2 = set.Metric(mon, OPEN, -1);
                        step = 4;
                    }
                    else if ((fail2 = v.WaitFor<MSG_S2C_DUEL_FAIL>(0)))
                        step = 4;   // 신청이 거절됨 — 화면이 신청 창을 못 받아 스스로 실패한다(아래 칸이 까닭을 찍는다)
                    break;
                case 4:   // 화면 결투 상대가 다시 V → V 를 끊는다(화면이 LEFT 를 기다린다)
                    v.WaitAny(100, [](const Packet&) { return false; });
                    if (fs::exists(flagAccepted))
                    {
                        v.Close();
                        closedAt = ::GetTickCount();
                        step = 5;
                    }
                    break;
                default:
                    ::Sleep(100);
                    if (leftAppliedMs < 0 && set.Metric(mon, LEFT, -1) >= left0 + 1)
                        leftAppliedMs = static_cast<int64_t>(::GetTickCount() - closedAt);   // 진단 — 존이 V 의 끊김으로 결투를 끝낼 때까지
                    break;
                }
                if (!v.Closed() && ::GetTickCount() - lastBeat > 5000)
                {
                    lastBeat = ::GetTickCount();
                    v.Heartbeat();   // 존 세션 시한(60초) — 크롬 판이 도는 동안 V 가 끊기지 않게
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
          "WD1 화면 없는 크롬 판 — " + std::string(node.empty() ? "PATH 에 node 없음" : ended ? "끝 코드 " + S(static_cast<int64_t>(code)) : "시한 넘김") +
              (failLine.empty() ? "" : " · " + failLine));
    const std::string enter = LineAfter(g_page, "ENTER ");
    Check(Has(enter, "\"hp\":" + S(HP_LV1) + ",\"maxHp\":" + S(HP_LV1)) && Has(enter, "\"sees\":true"),
          "WD1 크롬 입장 — " + (enter.empty() ? std::string("(못 읽음)") : enter) + " (기대 체력 680/680 · V 가 보임)");

    // ── WD2 신청 ──
    const std::string sent = LineAfter(g_page, "SENT ");
    const long long sentReq = IntAfter(g_page, "SENT_REQUEST ");
    Check(sentReq == 1 && Has(sent, "[1170,8," + S(vActor) + "]"),
          "WD2 소켓 — 나간 결투 신청(1170) " + S(sentReq) + "장 · " + sent + " (기대 1장 · [1170,8,V " + S(vActor) + "] · -1 = 못 읽음)");
    Check(ask1 && wActor != 0 && ask1->from.actorId == wActor && Has(enter, "\"id\":" + S(wActor) + ","),
          "WD2 V 가 ASK " + Got(ask1.has_value()) + " — 신청자 액터 " + S(ask1 ? ask1->from.actorId : -1) + " (기대 W " + S(wActor) + " = 화면의 내 번호)");
    Check(req0 >= 0 && reqAtAsk == req0 + 1, "WD2 서버 지표 — requests " + I(req0) + " → " + I(reqAtAsk) + " (기대 +1 · ASK 시점)");

    // ── WD3 시작 ──
    const std::string st = LineAfter(g_page, "STATE_START ");
    Check(Has(st, "\"with\":" + S(vActor) + ",") && Has(st, std::string("결투를 시작합니다: ") + NAME_V),
          "WD3 화면 — " + (st.empty() ? std::string("(못 읽음)") : st) + " (기대 결투 상대 V · 「결투를 시작합니다: DWEB02」)");
    Check(start1.has_value(), "WD3 V 가 START(상대 W) " + Got(start1.has_value()));
    Check(open0 >= 0 && openAtStart == open0 + 1 && activeAtStart == 1,
          "WD3 서버 지표 — opened " + I(open0) + " → " + I(openAtStart) + " · active " + I(activeAtStart) + " (기대 +1 · 1 · START 시점)");

    // ── WD4 바닥 ──
    const std::string fl = LineAfter(g_page, "STATE_FLOOR ");
    Check(Has(fl, "\"hp\":1,") && Has(fl, "\"dead\":false") && Has(fl, "\"with\":0,") && Has(fl, "\"lastEnd\":\"DEFEATED\"") && Has(fl, "결투에서 졌습니다"),
          "WD4 화면 — " + (fl.empty() ? std::string("(못 읽음)") : fl) + " (기대 체력 1 · 쓰러짐 아님 · 결투 상대 0 · 「결투에서 졌습니다」)");
    Check(lastRemain == 1 && swings == FLOOR_SWING && end1 && end1->reason == static_cast<uint8_t>(DuelEnd::DEFEATED) && end1->actorId == wActor,
          "WD4 V — 평타 " + S(swings) + "대 [" + hits + "] · END " + (end1 ? "까닭 " + S(end1->reason) + " 사람 " + S(end1->actorId) : std::string("안 옴")) +
              " (기대 6대 · 마지막 남은 1 · DEFEATED · W)");
    Check(floor0 >= 0 && floorAt == floor0 + 1 && defeatedAt == defeated0 + 1 && deathsAt == deaths0,
          "WD4 서버 지표 — floored " + I(floor0) + " → " + I(floorAt) + " · ended{defeated} " + I(defeated0) + " → " + I(defeatedAt) + " · deaths " + I(deaths0) +
              " → " + I(deathsAt) + " (기대 +1 · +1 · 그대로)");

    // ── WD5 두 번째 신청 · 화면이 수락 ──
    const std::string askLine = LineAfter(g_page, "ASK "), acc = LineAfter(g_page, "STATE_ACCEPT ");
    const long long askId = IntAfterKey(askLine, "\"ask\":{\"id\":");
    const long long sentAns = IntAfter(g_page, "SENT_ANSWER ");
    Check(Has(askLine, "\"from\":" + S(vActor)), "WD5 화면 신청 창 — " + (askLine.empty() ? std::string("(못 읽음)") : askLine) + " (기대 신청자 V)");
    Check(sentAns == 1 && askId > 0 && Has(sent, "[1171,9," + S(askId) + ",1]"),
          "WD5 소켓 — 나간 답(1171) " + S(sentAns) + "장 · " + sent + " (기대 1장 · [1171,9," + S(askId) + ",1])");
    Check(start2.has_value() && Has(acc, "\"with\":" + S(vActor) + ","),
          "WD5 START — V " + Got(start2.has_value()) + (fail2 ? " (V 의 신청 거절 까닭 " + S(fail2->reason) + ")" : std::string()) + " · 화면 " +
              (acc.empty() ? std::string("(못 읽음)") : acc));
    Check(openAtStart2 == open0 + 2, "WD5 서버 지표 — opened " + I(open0) + " → " + I(openAtStart2) + " (기대 +2 · 누계)");

    // ── WD6 떠남 ──
    const std::string lf = LineAfter(g_page, "STATE_LEFT ");
    const double leftEnd = set.Metric(mon, LEFT, -1), activeEnd = set.Metric(mon, ACTIVE, -1);
    Check(Has(lf, "\"with\":0,") && Has(lf, "\"lastEnd\":\"LEFT\"") && Has(lf, "상대가 자리를 떠 결투가 끝났습니다"),
          "WD6 화면 — " + (lf.empty() ? std::string("(못 읽음)") : lf) + " (기대 결투 상대 0 · 「상대가 자리를 떠 결투가 끝났습니다」)");
    Check(left0 >= 0 && leftEnd == left0 + 1 && activeEnd == 0, "WD6 서버 지표 — ended{left} " + I(left0) + " → " + I(leftEnd) + " · active " + I(activeEnd) + " (기대 +1 · 0)");

    // ── WD7 DB — 크롬이 닫혀 W 가 나갔다. 저장이 닿을 때까지 ──
    int64_t hpW = -2, mapW = -2, lvW = -2;
    TestHelp::WaitUntil([&] {
        hpW = DbInt(db, "SELECT hp FROM characters WHERE character_id=" + S(idW) + ";");
        if (hpW == 1)
            return true;
        ::Sleep(200);
        return false;
    }, DB_WAIT_MS);
    mapW = DbInt(db, "SELECT map_id FROM characters WHERE character_id=" + S(idW) + ";");
    lvW = DbInt(db, "SELECT level FROM characters WHERE character_id=" + S(idW) + ";");
    Check(hpW == 1 && mapW == MAP_FIELD && lvW == 1, "WD7 DB — W hp " + S(hpW) + " · map_id " + S(mapW) + " · level " + S(lvW) + " (기대 1 · 1 · 1)");

    Check(set.Alive(ACCOUNT) && set.Alive(CHARACTER) && set.Alive(WORLD) && set.Alive(ZONE), "네 서버가 끝까지 살아 있음");
    // 진단 한 줄 — 판정에는 안 쓴다
    std::printf("진단 — V 를 끊은 뒤 존이 결투를 LEFT 로 끝내기까지 %lld ms (지표를 100ms 마다 읽음 · -1 = 못 봄) · 화면 LEFT 까지 %s ms\n",
                static_cast<long long>(leftAppliedMs), LineAfter(g_page, "LEAVE_MS ").c_str());
    return Finish(sb, set);
}
