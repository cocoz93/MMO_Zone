// 봇 테스트 8-b — 캐릭터 만들기 · 지우기 · 복구 · 고르기 (주변 회귀)
//   JS character/c1_character.js 의 ④~⑦ 을 옮겼다. 가짜 존(FakeZone) 대신 진짜 존 서버를 늦게 띄운다
//   (② 계정 서버 끊김 · ⑨~⑭ 장애 갈래 · 가짜 존이 정원 초과 · 엉뚱한 값 · 무응답으로 답하는 갈래는 뺐다)
//   ④ 만들기    : 형식 거절 20 · 만들기 OK 와 목록 칸 · 소유 테이블 · 캐릭터 테이블 · TAKEN · SLOT_TAKEN · 대소문자 · 외형 표 42 개 전부
//   ⑦-1 존 없음 : 존 서버가 아직 없으면 ZONE_DOWN · 번호 빈 칸
//   ⑤ 남의 것   : 남의 · 없는 번호의 고르기 · 지우기 · 복구 → NOT_MINE · 행 그대로
//   ⑥ 지우기    : 남은 초 · 자리 유지 · DELETED · 복구 · 유예 지남(EXPIRED · 자리 풀림 · 이름 계속 막힘) · 유예 막 지나기 전
//   ⑦-2 고르기  : 진짜 존 서버 — OK · 주소 · 번호 모양 · 다시 고르면 DUPLICATE_LOGIN · 새 번호 · 옛 번호로 못 들어감 · 새 번호로 입장
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "Bot.h"
#include "Db.h"
#include "Login.h"
#include "ServerSet.h"

using namespace BotTest;
using TestHelp::Check;

namespace
{
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr const char* ACCOUNT = "AccountServer.exe";
    constexpr const char* CHARACTER = "CharacterServer.exe";
    constexpr const char* WORLD = "WorldServer.exe";
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr int WAIT_MS = 5000;
    constexpr int64_t NO_SUCH_ID = 999999999999999LL;
    constexpr int GRACE_SEC = 7 * 86400;             // CharacterServerConfig.ini DeleteGraceDays=7
    const std::string ENTER_NOTICE = "mmo_link_reply_seconds_count{request=\"enter_notice\"}";

    std::string S(int64_t v) { return std::to_string(v); }
    std::string RQ(const char* kind, const char* result)
    {
        return std::string("mmo_char_request_total{kind=\"") + kind + "\",result=\"" + result + "\"}";
    }
    bool Branch(const std::string& k)
    {
        return k.rfind("mmo_char_login_total{", 0) == 0 || k.rfind("mmo_char_request_total{", 0) == 0;
    }
    double D(const Metrics& a, const Metrics& b, const std::string& k)
    {
        const auto x = a.find(k), y = b.find(k);
        return (y == b.end() ? 0 : y->second) - (x == a.end() ? 0 : x->second);
    }
    // 로그인 · 요청 갈래 중 기대한 것만 그만큼 늘었나 — 다른 갈래가 움직이면 틀림(c_lib.js onlyChanged). 빈 문자열 = 맞음
    std::string OnlyChanged(const Metrics& a, const Metrics& b, const std::map<std::string, double>& expect)
    {
        std::string bad;
        size_t seen = 0;
        for (const auto& kv : b)
        {
            if (!Branch(kv.first))
                continue;
            ++seen;
            const auto e = expect.find(kv.first);
            const double want = e == expect.end() ? 0 : e->second;
            const double got = D(a, b, kv.first);
            if (got != want)
                bad += kv.first + ": " + S(static_cast<int64_t>(got)) + " (기대 " + S(static_cast<int64_t>(want)) + ") ";
        }
        for (const auto& e : expect)
            if (!Branch(e.first) || b.find(e.first) == b.end())
                bad += "지표 없음: " + e.first + " ";
        if (seen == 0)
            bad += "갈래 지표를 하나도 못 읽음";
        return bad;
    }

    std::string U8(const char16_t* s, size_t n)
    {
        std::string out;
        for (size_t i = 0; i < n && s[i] != 0; ++i)
        {
            const char16_t c = s[i];
            if (c < 0x80)
                out += static_cast<char>(c);
            else if (c < 0x800)
            {
                out += static_cast<char>(0xC0 | (c >> 6));
                out += static_cast<char>(0x80 | (c & 0x3F));
            }
            else
            {
                out += static_cast<char>(0xE0 | (c >> 12));
                out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
                out += static_cast<char>(0x80 | (c & 0x3F));
            }
        }
        return out;
    }

    void LookCell(uint8_t (&look)[CHAR_LOOK_BYTES], int gender = 1, int skin = 1, int hair = 1, int top = 1, int bottom = 1, int version = 1)
    {
        std::memset(look, 0, sizeof(look));
        look[0] = static_cast<uint8_t>(version);
        look[1] = static_cast<uint8_t>(gender);
        look[2] = static_cast<uint8_t>(skin);
        look[3] = static_cast<uint8_t>(hair);
        look[4] = static_cast<uint8_t>(top);
        look[5] = static_cast<uint8_t>(bottom);
    }

    // 만들기 몸 — 자리 0 · 새 이름 · 직업 1 · 외형 남 1,1,1,1
    C2S_CHAR_CREATE Body(int8_t slot = 0)
    {
        C2S_CHAR_CREATE req{};
        req.slot = slot;
        FreshCharacterName(req.name);
        req.job = 1;
        LookCell(req.look);
        return req;
    }
    void SetName(C2S_CHAR_CREATE& req, const std::u16string& name)
    {
        std::memset(req.name, 0, sizeof(req.name));
        std::memcpy(req.name, name.data(), (std::min)(name.size(), static_cast<size_t>(CHAR_NAME_MAX_LEN)) * sizeof(char16_t));
    }

    // 계정 하나 — 로그인 이름을 남겨 다시 로그인(유예 지남 뒤 목록)할 수 있게
    struct Person
    {
        std::string login = FreshLoginName();
        std::unique_ptr<CharLink> link;
        std::string note;
    };

    bool LogIn(Person& p, const Sandbox& sb)
    {
        if (p.link)
            p.link->Close();
        p.link = std::make_unique<CharLink>();
        char token[ACCOUNT_TOKEN_BYTES]{};
        const int acc = AccountLogin(sb.P().acc, p.login, token, WAIT_MS);
        if (acc != static_cast<int>(AccountLoginResult::OK))
        {
            p.note = "계정 로그인 " + S(acc);
            return false;
        }
        const int login = p.link->Login(sb.P().chr, token, WAIT_MS);
        if (login != static_cast<int>(CharLoginResult::OK))
        {
            p.note = "캐릭터 서버 로그인 " + S(login);
            return false;
        }
        return true;
    }

    const CharListEntry* Find(const CharLink& link, int64_t id)
    {
        for (const auto& e : link.List())
            if (e.characterId == id)
                return &e;
        return nullptr;
    }

    bool AllZero(const char* p, size_t n)
    {
        for (size_t i = 0; i < n; ++i)
            if (p[i] != 0)
                return false;
        return true;
    }

    // 소유 테이블 한 줄 — 계정 · 자리(NULL) · 이름 · 외형 HEX · 지움 표시
    std::vector<std::string> Roster(const Db& db, int64_t id)
    {
        return db.Row(GAME_DB, "SELECT account_id,IFNULL(slot,'NULL'),name,HEX(look),deleted_at IS NOT NULL FROM character_roster WHERE character_id=" + S(id) + ";");
    }
    std::string Join(const std::vector<std::string>& v)
    {
        std::string s;
        for (const auto& c : v)
            s += (s.empty() ? "" : " | ") + c;
        return s.empty() ? "(행 없음)" : s;
    }

    int Finish(Sandbox& sb, ServerSet& set)
    {
        const int rc = TestHelp::Finish("bot_character");
        if (rc != 0)
        {
            const std::string log = set.Log(CHARACTER);
            std::printf("--- 캐릭터 서버 로그 끝\n%s\n", (log.size() > 1500 ? log.substr(log.size() - 1500) : log).c_str());
            sb.Keep();
        }
        return rc;
    }
}

int main()
{
    Sandbox sb("character");
    const std::string zoneAddr = "ws://127.0.0.1:" + S(sb.P().zone);
    sb.Ini("MMOServerConfig.ini", "Zone", "PublicWsAddr", zoneAddr);
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 0);   // 빈 입장 번호가 개발용 입장으로 새지 않게(EntryHandler.cpp) — ⑦ 은 진짜 번호만 들어가야 한다
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty(), "격리 폴더 준비");

    ServerSet set(sb);
    const int mon = sb.P().chrMon;
    const bool up = set.Start(ACCOUNT, sb.P().accMon) && set.Start(CHARACTER, mon) && set.Start(WORLD, sb.P().worldMon);
    Check(up, "서버 셋 기동 (계정 · 캐릭터 · 월드 — 존 서버는 ⑦ 에서)");
    if (!up)
        return Finish(sb, set);
    Check(set.Metric(mon, "mmo_zone_registered") == 0, "전제 — 등록된 존 서버 0");

    Db db;
    std::string err;
    Metrics m0, m1;
    auto M = [&] { return set.Read(mon); };

    // ── ④ 만들기 ──
    Person owner;
    const bool ownerIn = LogIn(owner, sb);
    Check(ownerIn && owner.link->ListOk() && owner.link->List().empty(), "④ 새 계정 로그인 · 빈 목록 " + owner.note);
    CharLink& ow = *owner.link;
    int formOk = 0;
    std::string formBad;
    auto form = [&](const char* label, C2S_CHAR_CREATE req, int want, const char* key) {
        const Metrics a = M();
        int64_t id = -1;
        const int r = ow.CreateRaw(req, WAIT_MS, id);
        const std::string off = OnlyChanged(a, M(), { { RQ("create", key), 1 } });
        const bool ok = r == want && id == 0 && off.empty();
        Check(ok, std::string("④ ") + label + " → " + key + " · 번호 0 · 그 갈래만 +1 (결과 " + S(r) + ") " + off);
        if (ok)
            ++formOk;
        else
            formBad += label;
    };
    const int BAD_FORM = static_cast<int>(CharCreateResult::BAD_FORM);
    const int BAD_JOB = static_cast<int>(CharCreateResult::BAD_JOB);
    const int BAD_LOOK = static_cast<int>(CharCreateResult::BAD_LOOK);
    {
        C2S_CHAR_CREATE b = Body(-1);
        form("자리 -1", b, BAD_FORM, "bad_form");
        b = Body(4);
        form("자리 4(다섯째)", b, BAD_FORM, "bad_form");
        b = Body(1); SetName(b, u"가");
        form("이름 한 글자", b, BAD_FORM, "bad_form");
        b = Body(1); SetName(b, u"");
        form("이름 없음", b, BAD_FORM, "bad_form");
        b = Body(1); SetName(b, u"가 나");
        form("공백", b, BAD_FORM, "bad_form");
        b = Body(1); SetName(b, u"a-b");
        form("특수문자", b, BAD_FORM, "bad_form");
        b = Body(1); SetName(b, u"ㄱㄴ");
        form("자모 낱자", b, BAD_FORM, "bad_form");
        b = Body(1); SetName(b, std::u16string(u"ab\0c", 4));
        form("글자 뒤 칸에 값", b, BAD_FORM, "bad_form");
        b = Body(1); b.job = 0;
        form("직업 0", b, BAD_JOB, "bad_job");
        b = Body(1); b.job = 999;
        form("직업 표에 없음", b, BAD_JOB, "bad_job");
        b = Body(1); LookCell(b.look, 1, 1, 1, 1, 1, 2);
        form("모르는 판", b, BAD_LOOK, "bad_look");
        b = Body(1); LookCell(b.look, 0);
        form("성별 0", b, BAD_LOOK, "bad_look");
        b = Body(1); LookCell(b.look, 3);
        form("성별 3", b, BAD_LOOK, "bad_look");
        b = Body(1); LookCell(b.look, 1, 0);
        form("피부 0", b, BAD_LOOK, "bad_look");
        b = Body(1); LookCell(b.look, 1, 6);
        form("남 피부 6", b, BAD_LOOK, "bad_look");
        b = Body(1); LookCell(b.look, 2, 5);
        form("여 피부 5", b, BAD_LOOK, "bad_look");
        b = Body(1); LookCell(b.look, 1, 1, 9);
        form("남 머리 9", b, BAD_LOOK, "bad_look");
        b = Body(1); LookCell(b.look, 2, 1, 1, 5);
        form("여 윗옷 5", b, BAD_LOOK, "bad_look");
        b = Body(1); LookCell(b.look, 1, 1, 1, 1, 7);
        form("남 아래옷 7", b, BAD_LOOK, "bad_look");
        b = Body(1); b.look[6] = 1;
        form("형식 뒤에 값", b, BAD_LOOK, "bad_look");
    }

    // 만들기 OK — 자리 2 · 직업 3 · 여 4,5,4,4
    C2S_CHAR_CREATE heroReq = Body(2);
    heroReq.job = 3;
    LookCell(heroReq.look, 2, 4, 5, 4, 4);
    m0 = M();
    int64_t hero = -1;
    int made = ow.CreateRaw(heroReq, WAIT_MS, hero);
    for (int i = 0; i < 2 && made == static_cast<int>(CharCreateResult::TAKEN); ++i)   // 시험 DB 에 쌓인 이름과 겹치면 새 이름
    {
        FreshCharacterName(heroReq.name);
        m0 = M();
        made = ow.CreateRaw(heroReq, WAIT_MS, hero);
    }
    m1 = M();
    Check(made == static_cast<int>(CharCreateResult::OK) && hero >= 1000000000000LL, "④ 만들기 OK · 번호 1조 이상 (결과 " + S(made) + " · 번호 " + S(hero) + ")");
    if (made != static_cast<int>(CharCreateResult::OK))
        return Finish(sb, set);
    const std::string heroName = U8(heroReq.name, CHAR_NAME_MAX_LEN);
    std::string off = OnlyChanged(m0, m1, { { RQ("create", "ok"), 1 } });
    Check(off.empty(), "④ 그 갈래만 +1 " + off);
    {
        const auto& list = ow.List();
        const CharListEntry* row = list.size() == 1 ? &list[0] : nullptr;
        Check(ow.ListOk() && row && row->characterId == hero && row->slot == 2 && U8(row->name, CHAR_NAME_MAX_LEN) == heroName &&
              row->job == 3 && row->level == 1 && row->deleteLeftSec == 0,
              "④ 목록 칸 값: 번호 · 자리 2 · 이름 · 직업 3 · 레벨 1 · 남은 초 0 (줄 " + S(static_cast<int64_t>(list.size())) + ")");
        Check(row && std::memcmp(row->look, heroReq.look, CHAR_LOOK_BYTES) == 0, "④ 목록 외형 칸 = 판 1 + 고른 값 + 나머지 0");
    }
    const auto ros = Roster(db, hero);
    const std::string account = ros.empty() ? "" : ros[0];
    const std::string wantLook = "010204050404";   // 테이블에는 판 1 의 여섯 바이트만 싣는다(CharacterDb.cpp CharacterLookBlob::V1_BYTES)
    Check(ros.size() == 5 && ros[1] == "2" && ros[2] == heroName && ros[3] == wantLook && ros[4] == "0", "④ 소유 테이블 행 (" + Join(ros) + ")");
    {
        const auto c = db.Row(GAME_DB, "SELECT COUNT(*) FROM character_roster WHERE account_id=" + (account.empty() ? std::string("-1") : account) + ";");
        Check(!c.empty() && c[0] == "1", "④ 형식에 막힌 만들기는 행이 없음 (그 계정 행 " + (c.empty() ? "?" : c[0]) + ")");
        const auto st = db.Row(GAME_DB, "SELECT map_id,job,level FROM characters WHERE character_id=" + S(hero) + ";");
        Check(st.size() == 3 && st[0] == "-1" && st[1] == "3" && st[2] == "1", "④ 캐릭터 테이블 행: 맵 -1 · 직업 3 · 레벨 1 (" + Join(st) + ")");
    }

    m0 = M();
    int64_t id = -1;
    C2S_CHAR_CREATE b = heroReq;
    b.slot = 3;
    int r = ow.CreateRaw(b, WAIT_MS, id);
    Check(r == static_cast<int>(CharCreateResult::TAKEN) && id == 0, "④ 같은 이름 → TAKEN (결과 " + S(r) + ")");
    b = Body(2);
    r = ow.CreateRaw(b, WAIT_MS, id);
    Check(r == static_cast<int>(CharCreateResult::SLOT_TAKEN), "④ 같은 자리 → SLOT_TAKEN (결과 " + S(r) + ")");
    off = OnlyChanged(m0, M(), { { RQ("create", "taken"), 1 }, { RQ("create", "slot_taken"), 1 } });
    Check(off.empty(), "④ 두 갈래만 +1 " + off);
    {
        Person other;
        const bool otherIn = LogIn(other, sb);
        Check(otherIn, "④ 다른 계정 로그인 " + other.note);
        char tail[8];
        std::snprintf(tail, sizeof(tail), "%04d", static_cast<int>(LoginRng()() % 10000));
        std::u16string caseName = u"Ab";
        for (const char* c = tail; *c; ++c)
            caseName += static_cast<char16_t>(*c);
        b = Body(3);
        SetName(b, caseName);
        r = ow.CreateRaw(b, WAIT_MS, id);
        Check(r == static_cast<int>(CharCreateResult::OK), "④ 영문 이름 OK (결과 " + S(r) + ")");
        std::u16string lower = caseName;
        lower[0] = u'a';
        lower[1] = u'b';
        b = Body(0);
        SetName(b, lower);
        r = other.link ? other.link->CreateRaw(b, WAIT_MS, id) : -1;
        Check(r == static_cast<int>(CharCreateResult::TAKEN), "④ 대소문자만 다름 → 다른 계정에서도 TAKEN (결과 " + S(r) + ")");
        b = Body(0);
        std::memcpy(b.name, heroReq.name, sizeof(b.name));
        r = other.link ? other.link->CreateRaw(b, WAIT_MS, id) : -1;
        Check(r == static_cast<int>(CharCreateResult::TAKEN), "④ 다른 계정의 같은 이름 → TAKEN (결과 " + S(r) + ")");
        Check(other.link && other.link->Wire().SizeMismatch() == 0, "④ 다른 계정 크기 어긋남 0");
        const auto c = db.Row(GAME_DB, "SELECT COUNT(*) FROM character_roster WHERE name='" + heroName + "';");
        Check(!c.empty() && c[0] == "1", "④ 그 이름 행은 하나 (" + (c.empty() ? "?" : c[0]) + ")");
    }

    // 외형 표의 번호 전부 — 격리 폴더의 진짜 파일에서 읽는다. 한 계정 네 칸이라 계정을 바꿔 가며 만든다
    {
        const std::string text = sb.ReadTable("LookTable.csv");
        struct LookRow { int gender, part, id; };
        std::vector<LookRow> rows;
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
            if (line.empty() || line[0] == '#')
                continue;
            const size_t c1 = line.find(','), c2 = line.find(',', c1 + 1), c3 = line.find(',', c2 + 1);
            const std::string part = line.substr(c1 + 1, c2 - c1 - 1);
            const int idx = part == "skin" ? 2 : part == "hair" ? 3 : part == "top" ? 4 : part == "bottom" ? 5 : -1;
            rows.push_back({ std::atoi(line.c_str()), idx, std::atoi(line.substr(c2 + 1, c3 - c2 - 1).c_str()) });
        }
        Check(rows.size() == 42, "④ 외형 표 42 줄 (" + S(static_cast<int64_t>(rows.size())) + ")");
        int lookOk = 0;
        std::string lookFailed;
        Person seatOwner;
        int seat = 4;
        for (const auto& row : rows)
        {
            if (seat == 4)
            {
                seatOwner = Person{};
                if (!LogIn(seatOwner, sb))
                    break;
                seat = 0;
            }
            C2S_CHAR_CREATE lb = Body(static_cast<int8_t>(seat));
            LookCell(lb.look, row.gender);
            if (row.part > 0)
                lb.look[row.part] = static_cast<uint8_t>(row.id);
            int res = seatOwner.link->CreateRaw(lb, WAIT_MS, id);
            if (res == static_cast<int>(CharCreateResult::TAKEN))   // 이름만 겹쳤다 — 새 이름으로 한 번 더
            {
                FreshCharacterName(lb.name);
                res = seatOwner.link->CreateRaw(lb, WAIT_MS, id);
            }
            if (res == static_cast<int>(CharCreateResult::OK))
                ++lookOk;
            else
                lookFailed += S(row.gender) + "/" + S(row.part) + "/" + S(row.id) + "=" + S(res) + " ";
            ++seat;
        }
        Check(lookOk == 42, "④ 표의 번호 42 개 전부 만들기 성공 (" + S(lookOk) + ") " + lookFailed + seatOwner.note);
    }

    // ── ⑦-1 존 서버가 아직 없음 ──
    m0 = M();
    auto sel = ow.SelectOnce(hero, WAIT_MS);
    m1 = M();
    Check(sel && sel->result == static_cast<uint8_t>(CharSelectResult::ZONE_DOWN) && AllZero(sel->enterCode, sizeof(sel->enterCode)),
          "⑦ 존 없음 → ZONE_DOWN · 번호 빈 칸 (결과 " + S(sel ? sel->result : -1) + ")");
    off = OnlyChanged(m0, m1, { { RQ("select", "zone_down"), 1 } });
    Check(off.empty(), "⑦ 그 갈래만 +1 " + off);

    // ── ⑤ 남의 캐릭터 ──
    {
        Person thief;
        const bool thiefIn = LogIn(thief, sb);
        Check(thiefIn, "⑤ 다른 계정 로그인 " + thief.note);
        CharLink& th = *thief.link;
        const std::string before = Join(Roster(db, hero));
        m0 = M();
        sel = th.SelectOnce(hero, WAIT_MS);
        Check(sel && sel->result == static_cast<uint8_t>(CharSelectResult::NOT_MINE), "⑤ 남의 캐릭터 고르기 → NOT_MINE");
        r = th.Delete(hero, WAIT_MS);
        Check(r == static_cast<int>(CharDeleteResult::NOT_MINE), "⑤ 남의 캐릭터 지우기 → NOT_MINE (결과 " + S(r) + ")");
        r = th.Restore(hero, WAIT_MS);
        Check(r == static_cast<int>(CharRestoreResult::NOT_MINE), "⑤ 남의 캐릭터 복구 → NOT_MINE (결과 " + S(r) + ")");
        sel = th.SelectOnce(NO_SUCH_ID, WAIT_MS);
        Check(sel && sel->result == static_cast<uint8_t>(CharSelectResult::NOT_MINE), "⑤ 없는 번호 고르기 → NOT_MINE");
        r = th.Delete(NO_SUCH_ID, WAIT_MS);
        Check(r == static_cast<int>(CharDeleteResult::NOT_MINE), "⑤ 없는 번호 지우기 → NOT_MINE (결과 " + S(r) + ")");
        r = th.Restore(NO_SUCH_ID, WAIT_MS);
        Check(r == static_cast<int>(CharRestoreResult::NOT_MINE), "⑤ 없는 번호 복구 → NOT_MINE (결과 " + S(r) + ")");
        m1 = M();
        off = OnlyChanged(m0, m1, { { RQ("select", "not_mine"), 2 }, { RQ("delete", "not_mine"), 2 }, { RQ("restore", "not_mine"), 2 } });
        const std::string after = Join(Roster(db, hero));
        Check(after == before && off.empty(), "⑤ 행 그대로 · 세 갈래만 +2 " + off);
        Check(th.Wire().SizeMismatch() == 0, "⑤ 크기 어긋남 0 " + th.Wire().MismatchNote());
    }

    // 여기서 존 서버를 띄운다 — ⑥ 의 DELETED 가 존이 있어도 존에 안 가는지 · ⑦ 의 입장
    const bool zoneUp = set.Start(ZONE, sb.P().zoneMon, 30000) &&
                        TestHelp::WaitUntil([&] { ::Sleep(100); return set.Metric(mon, "mmo_zone_registered") == 1; }, 15000);
    Check(zoneUp, "존 서버 기동 · 캐릭터 서버에 등록 1");
    if (!zoneUp)
        return Finish(sb, set);

    // ── ⑥ 지우기 · 복구 ──
    m0 = M();
    r = ow.Delete(hero, WAIT_MS);
    m1 = M();
    off = OnlyChanged(m0, m1, { { RQ("delete", "ok"), 1 } });
    Check(r == static_cast<int>(CharDeleteResult::OK) && off.empty(), "⑥ 지우기 OK · 그 갈래만 +1 (결과 " + S(r) + ") " + off);
    const CharListEntry* del = Find(ow, hero);
    const int left1 = del ? del->deleteLeftSec : -1;
    Check(del && del->slot == 2 && left1 > GRACE_SEC - 30 && left1 <= GRACE_SEC, "⑥ 목록에 남음 · 같은 자리 · 남은 초 약 7일 (" + S(left1) + ")");
    auto ro = Roster(db, hero);
    Check(ro.size() == 5 && ro[1] == "2" && ro[4] == "1", "⑥ 행의 자리는 그대로 · 지움 표시 (" + Join(ro) + ")");
    r = ow.Delete(hero, WAIT_MS);
    Check(r == static_cast<int>(CharDeleteResult::OK), "⑥ 다시 지워도 OK (결과 " + S(r) + ")");
    ::Sleep(1100);
    r = ow.Delete(hero, WAIT_MS);
    del = Find(ow, hero);
    const int left2 = del ? del->deleteLeftSec : -1;
    Check(r == static_cast<int>(CharDeleteResult::OK) && left2 >= 0 && left2 < left1, "⑥ 남은 초가 내려감 (" + S(left1) + " → " + S(left2) + ")");
    b = Body(2);
    r = ow.CreateRaw(b, WAIT_MS, id);
    Check(r == static_cast<int>(CharCreateResult::SLOT_TAKEN), "⑥ 지운 자리는 안 풀림 → SLOT_TAKEN (결과 " + S(r) + ")");
    m0 = M();
    sel = ow.SelectOnce(hero, WAIT_MS);
    m1 = M();
    Check(sel && sel->result == static_cast<uint8_t>(CharSelectResult::DELETED), "⑥ 지운 캐릭터 고르기 → DELETED (결과 " + S(sel ? sel->result : -1) + ")");
    Check(m0.count(ENTER_NOTICE) == 1 && D(m0, m1, ENTER_NOTICE) == 0, "⑥ 존에 입장 예고가 안 감 (예고 응답 수 " + S(static_cast<int64_t>(D(m0, m1, ENTER_NOTICE))) + ")");
    r = ow.Restore(hero, WAIT_MS);
    del = Find(ow, hero);
    Check(r == static_cast<int>(CharRestoreResult::OK) && del && del->slot == 2 && del->deleteLeftSec == 0, "⑥ 복구 OK · 같은 자리 · 남은 초 0 (결과 " + S(r) + ")");
    r = ow.Restore(hero, WAIT_MS);
    Check(r == static_cast<int>(CharRestoreResult::OK), "⑥ 다시 복구해도 OK (결과 " + S(r) + ")");

    // 유예 지남 — 지운 때를 과거로 돌린다(시험 DB)
    {
        Person ex;
        const bool exIn = LogIn(ex, sb);
        Check(exIn, "⑥ 유예 계정 로그인 " + ex.note);
        C2S_CHAR_CREATE eb = Body(1);
        int64_t exId = -1;
        r = ex.link->CreateRaw(eb, WAIT_MS, exId);
        const int rd = ex.link->Delete(exId, WAIT_MS);
        Check(r == static_cast<int>(CharCreateResult::OK) && rd == static_cast<int>(CharDeleteResult::OK), "⑥ 만들고 지움 (" + S(r) + " · " + S(rd) + ")");
        Check(db.Exec(GAME_DB, "UPDATE character_roster SET deleted_at = NOW(3) - INTERVAL 7 DAY - INTERVAL 5 SECOND WHERE character_id=" + S(exId) + ";", &err),
              "⑥ 지운 때를 7일 5초 전으로 " + err);
        ::Sleep(100);
        const bool relogged = LogIn(ex, sb);   // 메시지보다 먼저 — 인자 계산 순서가 정해져 있지 않다
        Check(relogged && ex.link->ListOk() && ex.link->List().empty(), "⑥ 유예 지남 → 다시 로그인하면 목록에서 빠짐 (줄 " + S(static_cast<int64_t>(ex.link->List().size())) + ")");
        ro = Roster(db, exId);
        Check(ro.size() == 5 && ro[1] == "NULL", "⑥ 행은 남고 자리가 풀림 (" + Join(ro) + ")");
        r = ex.link->Restore(exId, WAIT_MS);
        Check(r == static_cast<int>(CharRestoreResult::EXPIRED), "⑥ 복구 → EXPIRED (결과 " + S(r) + ")");
        sel = ex.link->SelectOnce(exId, WAIT_MS);
        Check(sel && sel->result == static_cast<uint8_t>(CharSelectResult::DELETED), "⑥ 고르기 → DELETED (결과 " + S(sel ? sel->result : -1) + ")");
        C2S_CHAR_CREATE again = eb;
        again.slot = 2;
        r = ex.link->CreateRaw(again, WAIT_MS, id);
        Check(r == static_cast<int>(CharCreateResult::TAKEN), "⑥ 그 이름은 계속 TAKEN (결과 " + S(r) + ")");
        C2S_CHAR_CREATE fresh = Body(1);
        r = ex.link->CreateRaw(fresh, WAIT_MS, id);
        Check(r == static_cast<int>(CharCreateResult::OK), "⑥ 풀린 자리에 새로 만들기 OK (결과 " + S(r) + ")");
        Check(ex.link->Wire().SizeMismatch() == 0, "⑥ 유예 계정 크기 어긋남 0");
    }
    // 유예가 막 지나기 전 — 남은 초 최소 1
    {
        Person eg;
        const bool egIn = LogIn(eg, sb);
        Check(egIn, "⑥ 경계 계정 로그인 " + eg.note);
        int64_t egId = -1;
        r = eg.link->CreateRaw(Body(0), WAIT_MS, egId);
        const int rd = eg.link->Delete(egId, WAIT_MS);
        Check(r == static_cast<int>(CharCreateResult::OK) && rd == static_cast<int>(CharDeleteResult::OK) &&
              db.Exec(GAME_DB, "UPDATE character_roster SET deleted_at = NOW(3) - INTERVAL 7 DAY + INTERVAL 30 SECOND WHERE character_id=" + S(egId) + ";", &err),
              "⑥ 만들고 지우고 지운 때를 7일 − 30초 전으로 " + err);
        const bool in = LogIn(eg, sb);
        const auto& list = eg.link->List();
        const int left = list.size() == 1 ? list[0].deleteLeftSec : -1;
        Check(in && list.size() == 1 && left > 0 && left <= 30, "⑥ 유예 안쪽이면 목록에 남음 · 남은 초 30 안쪽 (" + S(left) + ")");
        r = eg.link->Restore(egId, WAIT_MS);
        Check(r == static_cast<int>(CharRestoreResult::OK), "⑥ 유예 안쪽이면 복구 OK (결과 " + S(r) + ")");
    }

    // ── ⑦-2 고르기 — 진짜 존 서버 ──
    m0 = M();
    sel = ow.SelectOnce(hero, WAIT_MS);
    m1 = M();
    const bool selOk = sel && sel->result == static_cast<uint8_t>(CharSelectResult::OK);
    const std::string gotAddr = sel ? std::string(sel->zoneWsAddr, strnlen(sel->zoneWsAddr, sizeof(sel->zoneWsAddr))) : "";
    Check(selOk && gotAddr == zoneAddr, "⑦ 고르기 OK · 주소 = 존 서버 PublicWsAddr (결과 " + S(sel ? sel->result : -1) + " · " + gotAddr + ")");
    Check(selOk && !AllZero(sel->enterCode, 16) && AllZero(sel->enterCode + 16, sizeof(sel->enterCode) - 16), "⑦ 입장 번호 모양: 앞 16바이트에 값 · 뒤 48바이트 0");
    off = OnlyChanged(m0, m1, { { RQ("select", "ok"), 1 } });
    Check(off.empty() && D(m0, m1, ENTER_NOTICE) == 1, "⑦ 그 갈래만 +1 · 존 예고 응답 수 +1 (" + S(static_cast<int64_t>(D(m0, m1, ENTER_NOTICE))) + ") " + off);
    char firstCode[ENTER_TICKET_MAX_LEN]{};
    if (selOk)
        std::memcpy(firstCode, sel->enterCode, sizeof(firstCode));

    sel = ow.SelectOnce(hero, WAIT_MS);
    Check(sel && sel->result == static_cast<uint8_t>(CharSelectResult::DUPLICATE_LOGIN) && AllZero(sel->enterCode, sizeof(sel->enterCode)),
          "⑦ 입장 대기 중 다시 고름 → DUPLICATE_LOGIN · 번호 빈 칸 (결과 " + S(sel ? sel->result : -1) + ")");
    char code[ENTER_TICKET_MAX_LEN]{};
    sel = ow.SelectOnce(hero, WAIT_MS);   // DUPLICATE_LOGIN 이 앞 대기 줄을 지웠다 — 바로 OK
    if (sel)
        std::memcpy(code, sel->enterCode, sizeof(code));
    Check(sel && sel->result == static_cast<uint8_t>(CharSelectResult::OK) && std::memcmp(code, firstCode, sizeof(code)) != 0,
          "⑦ 다음 고르기는 다른 번호 (결과 " + S(sel ? sel->result : -1) + ")");
    {
        Bot stale;
        const bool sent = stale.Connect(sb.P().zone) && stale.EnterTicket(firstCode);
        Check(sent && !stale.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(2000).has_value(), "⑦ 옛 번호로는 존에 못 들어감");
    }
    Bot in;
    const bool entered = in.Connect(sb.P().zone) && in.EnterTicket(code) && in.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS).has_value();
    Check(entered, "⑦ 새 번호로 존에 입장");
    Check(TestHelp::WaitUntil([&] { ::Sleep(100); return set.Metric(mon, "mmo_char_online") == 1; }, 4000), "⑦ 캐릭터 서버 접속자 1");
    Check(ow.Wire().SizeMismatch() == 0 && in.SizeMismatch() == 0, "크기 어긋남 0 " + ow.Wire().MismatchNote() + in.MismatchNote());
    Check(set.Alive(ACCOUNT) && set.Alive(CHARACTER) && set.Alive(ZONE), "계정 · 캐릭터 · 존 서버가 끝까지 살아 있음");
    in.Close();
    return Finish(sb, set);
}
