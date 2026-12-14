// 봇 테스트 — 귓속말 (주변 회귀). 이름으로 한 사람에게만 가는 말 · 받는 사람이 다른 존 서버여도 월드 서버 장부로 찾아 간다
//   설계 = MyDocs/claude-plans/ai-pipeline-night/phase2-c1-whisper-design.md 5절 검사표
//   서버 다섯 = 계정 · 캐릭터 · 월드 · 존 1 · 존 2(ZoneMoveTest 와 같은 짜임)
//   1 같은 존    : A → B — B 에 「받음 · A · 말」 한 장, A 에 「보냄 확인 · B · 말」 한 장
//   2 새지 않음  : A 옆에 선 C 는 귓속말 0장 · 채팅 0장 · A 는 「받음」 0장 · B 는 「보냄 확인」 0장 · A 와 B 는 딱 한 장씩
//   3 실패       : 없는 이름 → NO_TARGET · 나에게 → SELF · 빈 말 → EMPTY — 사유와 함께 내가 적은 이름이 돌아온다 · 아무도 못 받음
//   3b 짧은 요청 : 1바이트 짧게 → 답 없음 · 아무도 못 받음 · 존 오류 수 +1
//   4 칸 끝      : 6글자 이름(C) · 꽉 찬 100글자 말이 그대로 도착
//   5 다른 존    : B 를 존 2 로 옮긴 뒤(존 1 이 옛 연결을 닫음) A → B 도착 · B → A 도착 — 보낸 말마다 한 장
//   6 나간 사람  : B 가 끊은 뒤 A → B → NO_TARGET
//   7 끝         : 서버 다섯 생존 · 월드 대조(받음 = 넘김 + 없음 + 보내기 실패) · 존 대조(보낸 쪽 · 받는 쪽)
//   8 월드 없음  : 월드 서버를 끈 뒤 A → C → NO_WORLD · C 는 못 받음 · 존 1 은 그대로 · 크기 어긋난 패킷 0(전 구간)
//   와이어 값(방향 0 · 1 · 실패 사유 1 · 2 · 3 · 4)은 숫자로 본다 — 일부러 틀리기 1회차에서 enum 값 바꾸기가 살아남아 더함(12-10)
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <optional>
#include <string>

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
    constexpr const char* ZONE2 = "zone2";
    constexpr int WAIT_MS = 5000;
    constexpr int QUIET_MS = 1500;              // 「안 온다」를 볼 때 기다리는 시간 — 같은 존 왕복(존 → 월드 → 존)은 수십 ms
    constexpr int MOVE_WAIT_MS = 6000;
    constexpr int32_t TO_ZONE2 = 101;           // 보이는 채널 번호 101 = 존 2 (ZoneMoveTest 와 같음)
    // 와이어 값은 숫자로 못박는다 — enum 이름으로 비교하면 Protocol.h 값이 바뀌어도 시험이 같이 바뀌어 못 잡는다(웹 사본 proto.js WHISPER_DIR · WHISPER_FAIL 은 숫자를 본다)
    constexpr uint8_t RECEIVED = 0;
    constexpr uint8_t SENT = 1;
    constexpr int FAIL_NO_TARGET = 1;
    constexpr int FAIL_SELF = 2;
    constexpr int FAIL_EMPTY = 3;
    constexpr int FAIL_NO_WORLD = 4;

    std::string S(int64_t v) { return std::to_string(v); }
    std::string Tail(const std::string& s, size_t n = 1500) { return s.size() > n ? s.substr(s.size() - n) : s; }
    int PortOf(const std::string& addr)
    {
        const size_t colon = addr.rfind(':');
        return colon == std::string::npos ? -1 : std::atoi(addr.c_str() + colon + 1);
    }
    void Idle(Bot& bot, int ms) { bot.WaitAny(ms, [](const Packet&) { return false; }); }

    // 고정 칸 → 글자(첫 0 까지 · 0 이 없으면 칸 끝까지)
    template <size_t N>
    std::u16string Text(const char16_t (&cells)[N])
    {
        size_t n = 0;
        while (n < N && cells[n] != 0)
            ++n;
        return std::u16string(cells, n);
    }
    template <size_t N>
    void Put(char16_t (&cells)[N], const std::u16string& s)
    {
        std::memset(cells, 0, sizeof(cells));
        std::memcpy(cells, s.data(), (s.size() < N ? s.size() : N) * sizeof(char16_t));
    }
    std::string Utf8(const std::u16string& s)
    {
        std::string out;
        for (char16_t c : s)
        {
            if (c < 0x80) out += static_cast<char>(c);
            else if (c < 0x800) { out += static_cast<char>(0xC0 | (c >> 6)); out += static_cast<char>(0x80 | (c & 0x3F)); }
            else { out += static_cast<char>(0xE0 | (c >> 12)); out += static_cast<char>(0x80 | ((c >> 6) & 0x3F)); out += static_cast<char>(0x80 | (c & 0x3F)); }
        }
        return out;
    }

    struct Person
    {
        CharLink link;
        int64_t id = 0;
        char16_t name[CHAR_NAME_MAX_LEN]{};
        std::string note;
        std::u16string Name() const { return Text(name); }
    };

    // 계정 로그인 → 캐릭터 서버 로그인 → 만들기. nameLen = 이름 글자 수('봇' + 한글) — 6 이면 끝 표시 없는 꽉 찬 이름
    bool Make(Person& p, const Sandbox& sb, int nameLen)
    {
        char token[ACCOUNT_TOKEN_BYTES]{};
        const int acc = AccountLogin(sb.P().acc, FreshLoginName(), token, WAIT_MS);
        if (acc != static_cast<int>(AccountLoginResult::OK)) { p.note = "계정 로그인 " + S(acc); return false; }
        const int login = p.link.Login(sb.P().chr, token, WAIT_MS);
        if (login != static_cast<int>(CharLoginResult::OK)) { p.note = "캐릭터 서버 로그인 " + S(login); return false; }
        int made = -1;
        for (int i = 0; i < 3 && made != static_cast<int>(CharCreateResult::OK); ++i)
        {
            FreshCharacterName(p.name);
            for (int k = 4; k < nameLen && k < CHAR_NAME_MAX_LEN; ++k)
                p.name[k] = static_cast<char16_t>(0xAC00 + LoginRng()() % 11172);
            made = p.link.Create(0, p.name, 1, WAIT_MS, p.id);
        }
        if (made != static_cast<int>(CharCreateResult::OK)) { p.note = "만들기 " + S(made); return false; }
        return true;
    }

    bool Seed(const Db& db, int64_t id, std::string& err)
    {
        return db.Exec(GAME_DB, "UPDATE characters SET map_id=0,x=30,y=30,owner_zone=1 WHERE character_id=" + S(id) + ";", &err);
    }

    bool Enter(Bot& bot, Person& p, std::string& why)
    {
        char code[ENTER_TICKET_MAX_LEN]{};
        std::string addr;
        const int sel = p.link.Select(p.id, 10000, code, addr);
        if (sel != static_cast<int>(CharSelectResult::OK)) { why = "고르기 " + S(sel); return false; }
        if (!bot.Connect(PortOf(addr)) || !bot.EnterTicket(code)) { why = "접속 " + addr; return false; }
        if (!bot.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS)) { why = "입장 답 없음"; return false; }
        return true;
    }

    void Whisper(Bot& bot, const std::u16string& to, const std::u16string& text)
    {
        MSG_C2S_WHISPER m{};
        Put(m.toName, to);
        Put(m.message, text);
        bot.Send(m);
    }

    std::optional<MSG_S2C_WHISPER> Got(Bot& bot, uint8_t dir, int ms = WAIT_MS)
    {
        return bot.WaitFor<MSG_S2C_WHISPER>(ms, [&](const MSG_S2C_WHISPER& w) { return w.dir == dir; });
    }

    // 실패 한 장 — 사유와 이름. 이름은 내가 적은 받는 사람이어야 한다(화면이 「○○ 님을 찾을 수 없습니다」에 쓴다). 안 오면 사유 -1
    struct Failed
    {
        int reason = -1;
        std::u16string name;
    };
    Failed FailOf(Bot& bot, int ms = WAIT_MS)
    {
        const auto f = bot.WaitFor<MSG_S2C_WHISPER_FAIL>(ms);
        return f ? Failed{ f->reason, Text(f->toName) } : Failed{};
    }
    void CheckFail(const Failed& f, int want, const std::u16string& to, const std::string& what)
    {
        Check(f.reason == want && f.name == to, what + "(" + S(want) + ") · 이름 " + Utf8(to) + " (온 것: 사유 " + S(f.reason) + " · 이름 「" + Utf8(f.name) + "」)");
    }

    std::string Seen(const std::optional<MSG_S2C_WHISPER>& w)
    {
        return w ? "(방향 " + S(w->dir) + " · 이름 " + Utf8(Text(w->name)) + " · 말 " + Utf8(Text(w->message)).substr(0, 60) + ")" : "(안 옴)";
    }

    bool WaitMetric(const ServerSet& set, int mon, const std::string& key, double want, int ms)
    {
        return TestHelp::WaitUntil([&] {
            if (set.Metric(mon, key) == want)
                return true;
            ::Sleep(100);
            return false;
        }, ms);
    }

    int Finish(Sandbox& sb, ServerSet& set)
    {
        const int rc = TestHelp::Finish("bot_whisper");
        if (rc != 0)
        {
            std::printf("--- 존 1 로그 끝\n%s\n", Tail(set.Log(ZONE)).c_str());
            std::printf("--- 존 2 로그 끝\n%s\n", Tail(set.Log(ZONE2)).c_str());
            std::printf("--- 월드 로그 끝\n%s\n", Tail(set.Log(WORLD)).c_str());
            sb.Keep();
        }
        return rc;
    }
}

int main()
{
    Sandbox sb("whisper");
    sb.Ini("MMOServerConfig.ini", "Zone", "PublicWsAddr", "ws://127.0.0.1:" + S(sb.P().zone));
    sb.Ini("MMOServerConfig.zone2.ini", "Zone", "PublicWsAddr", "ws://127.0.0.1:" + S(sb.P().zone2));
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty(), "격리 폴더 준비 (존 1 · 존 2 주소)");

    ServerSet set(sb);
    const int mon1 = sb.P().zoneMon, worldMon = sb.P().worldMon;
    const bool up = set.Start(ACCOUNT, sb.P().accMon) && set.Start(CHARACTER, sb.P().chrMon) && set.Start(WORLD, worldMon) &&
                    set.Start(ZONE, mon1, 30000) &&
                    set.Start(ZONE, sb.P().zone2Mon, 30000, "--config MMOServerConfig.zone2.ini --log-dir logs/zone2", ZONE2);
    Check(up, "서버 다섯 기동 (계정 · 캐릭터 · 월드 · 존 1 · 존 2)");
    if (!up)
        return Finish(sb, set);
    Check(WaitMetric(set, sb.P().chrMon, "mmo_zone_registered", 2, 15000), "전제 — 캐릭터 서버에 존 두 대 등록");
    Check(WaitMetric(set, worldMon, "mmo_world_zones", 2, 15000), "전제 — 월드 서버에 존 두 대");

    Db db;
    std::string err, why;
    Person a, b, c;
    const bool made = Make(a, sb, 4) && Make(b, sb, 4) && Make(c, sb, CHAR_NAME_MAX_LEN) &&
                      Seed(db, a.id, err) && Seed(db, b.id, err) && Seed(db, c.id, err);
    Check(made, "A · B · C 만들기 (C 는 6글자 이름) · 마을 30,30 " + a.note + b.note + c.note + err);
    if (!made)
        return Finish(sb, set);
    Bot ma, mb, mc;
    const bool in = Enter(ma, a, why) && Enter(mb, b, why) && Enter(mc, c, why);
    Check(in, "A · B · C 존 1 입장 " + why);
    if (!in)
        return Finish(sb, set);
    Idle(ma, 300); Idle(mb, 300); Idle(mc, 300);   // 입장 때 오는 시야 · 목록 패킷을 흘려보낸다

    // ── 1 같은 존 ──
    const std::u16string hello = u"안녕 B 귓속말";
    Whisper(ma, b.Name(), hello);
    {
        const auto inB = Got(mb, RECEIVED);
        Check(inB && Text(inB->name) == a.Name() && Text(inB->message) == hello, "1 B 가 받음 · 보낸 사람 A · 말 그대로 " + Seen(inB));
        const auto echoA = Got(ma, SENT);
        Check(echoA && Text(echoA->name) == b.Name() && Text(echoA->message) == hello, "1 A 에 보냄 확인 · 받는 사람 B · 말 그대로 " + Seen(echoA));
    }

    // ── 2 새지 않음 ──
    Idle(mc, QUIET_MS);
    Check(mc.Count(MsgType::S2C_WHISPER) == 0 && mc.Count(MsgType::S2C_CHAT) == 0,
          "2 옆에 선 C 는 귓속말 " + S(mc.Count(MsgType::S2C_WHISPER)) + "장 · 채팅 " + S(mc.Count(MsgType::S2C_CHAT)) + "장 (기대 0 · 0)");
    Check(!Got(ma, RECEIVED, QUIET_MS) && !Got(mb, SENT, QUIET_MS), "2 A 는 「받음」 0 · B 는 「보냄 확인」 0");
    Check(ma.Count(MsgType::S2C_WHISPER) == 1 && mb.Count(MsgType::S2C_WHISPER) == 1,
          "2 한 번 보낸 말은 한 장씩 — B 가 받은 귓속말 " + S(mb.Count(MsgType::S2C_WHISPER)) + " · A 의 확인 " + S(ma.Count(MsgType::S2C_WHISPER)) + " (기대 1 · 1)");

    // ── 3 실패 ──
    const int before = mb.Count(MsgType::S2C_WHISPER) + mc.Count(MsgType::S2C_WHISPER);
    Whisper(ma, u"없는사람", u"여보세요");
    CheckFail(FailOf(ma), FAIL_NO_TARGET, u"없는사람", "3 없는 이름 → NO_TARGET");
    Whisper(ma, a.Name(), u"나에게");
    CheckFail(FailOf(ma), FAIL_SELF, a.Name(), "3 나에게 → SELF");
    Whisper(ma, b.Name(), u"");
    CheckFail(FailOf(ma), FAIL_EMPTY, b.Name(), "3 빈 말 → EMPTY");
    Idle(mb, QUIET_MS); Idle(mc, 200);
    Check(mb.Count(MsgType::S2C_WHISPER) + mc.Count(MsgType::S2C_WHISPER) == before, "3 실패한 귓속말은 아무도 못 받음");
    Check(!Got(ma, SENT, 200), "3 실패한 귓속말에 보냄 확인 없음");

    // ── 3b 짧은 요청 — 서버가 처리기에 안 넘기고 버린다 ──
    {
        const double errors0 = set.MetricSum(mon1, "mmo_packet_errors_total");
        MSG_C2S_WHISPER m{};
        Put(m.toName, b.Name());
        Put(m.message, u"한 바이트 모자람");
        ma.SendShort(m);
        const bool noAnswer = ma.Collect(MsgType::S2C_WHISPER, QUIET_MS).empty() & ma.Collect(MsgType::S2C_WHISPER_FAIL, 0).empty();
        Idle(mb, 200);
        const int seen = mb.Count(MsgType::S2C_WHISPER) + mc.Count(MsgType::S2C_WHISPER) - before;
        const double errors = set.MetricSum(mon1, "mmo_packet_errors_total");
        Check(noAnswer && seen == 0 && errors0 >= 0 && errors == errors0 + 1,
              std::string("3b 1바이트 짧은 요청 → 답 ") + (noAnswer ? "없음" : "옴") + " · 받은 사람 " + S(seen) + " · 존 오류 수 " +
              S(static_cast<int64_t>(errors0)) + " → " + S(static_cast<int64_t>(errors)) + " (기대 +1)");
    }

    // ── 4 칸 끝 — 6글자 이름 · 꽉 찬 말 ──
    {
        std::u16string full;
        for (int i = 0; i < WHISPER_MAX_LEN; ++i)
            full += static_cast<char16_t>(u'가' + (i % 50));
        Whisper(ma, c.Name(), full);
        const auto inC = Got(mc, RECEIVED);
        Check(c.Name().size() == CHAR_NAME_MAX_LEN && inC && Text(inC->message) == full && Text(inC->name) == a.Name(),
              "4 6글자 이름 C 가 꽉 찬 " + S(WHISPER_MAX_LEN) + "글자를 그대로 받음 " + Seen(inC));
        const auto echo = Got(ma, SENT);
        Check(echo && Text(echo->name) == c.Name() && Text(echo->message) == full, "4 A 에 보냄 확인 — 6글자 이름 · 꽉 찬 말 " + Seen(echo));
        Idle(mc, 500);
        Check(mc.Count(MsgType::S2C_WHISPER) == 1, "4 C 가 받은 귓속말 " + S(mc.Count(MsgType::S2C_WHISPER)) + "장 (기대 1)");
    }

    // ── 5 다른 존 ──
    {
        MSG_C2S_CHANNEL_MOVE_REQ req{};
        req.visibleNo = TO_ZONE2;
        mb.Send(req);
        const auto mv = mb.WaitFor<MSG_S2C_CHANNEL_MOVE>(MOVE_WAIT_MS);
        mb.WaitAny(4000, [](const Packet&) { return false; });   // 끊기면 바로 돌아온다
        Check(mv && mb.Closed(), "5 전제 — 존 1 이 B 의 옛 연결을 닫음 (아래에서 받는 것은 존 2 연결의 것뿐)");
        const bool moved = mv && mb.Connect(PortOf(mv->wsAddr)) && mb.EnterTicket(mv->enterCode) && mb.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS);
        Check(moved, "5 B 를 존 2 로 옮김");
        if (!moved)
            return Finish(sb, set);
        Idle(mb, 300);
        const std::u16string crossText = u"존 너머로";
        // 월드 장부가 B 의 새 존을 아는 데 잠깐 걸릴 수 있다 — 올 때까지 몇 번. 말 끝의 순번으로 몇 번째 것이 왔는지 · 두 장 왔는지 가른다
        std::map<std::u16string, int> copies, echoes;
        std::optional<MSG_S2C_WHISPER> inB;
        int sent = 0;
        while (sent < 5 && !inB)
        {
            Whisper(ma, b.Name(), crossText + static_cast<char16_t>(u'1' + sent++));
            inB = Got(mb, RECEIVED, 1000);
        }
        Check(inB && Text(inB->name) == a.Name() && Text(inB->message).substr(0, crossText.size()) == crossText, "5 존 2 의 B 가 존 1 A 의 귓속말을 받음 " + Seen(inB));
        const auto tally = [](std::vector<Packet> packets, std::map<std::u16string, int>& out) {
            for (const auto& p : packets)
                if (p.bytes.size() == sizeof(MSG_S2C_WHISPER))
                    ++out[Text(reinterpret_cast<const MSG_S2C_WHISPER*>(p.bytes.data())->message)];
        };
        if (inB)
            ++copies[Text(inB->message)];
        tally(mb.Collect(MsgType::S2C_WHISPER, QUIET_MS), copies);
        tally(ma.Collect(MsgType::S2C_WHISPER, 300), echoes);   // A 는 위에서 소켓을 안 읽었다 — 0ms 는 이미 읽은 것만 본다
        const int refused = static_cast<int>(ma.Collect(MsgType::S2C_WHISPER_FAIL, 0).size());
        bool single = !copies.empty() && copies == echoes;
        for (const auto& [text, n] : copies)
            single = single && n == 1;
        Check(single && static_cast<int>(copies.size()) + refused == sent,
              "5 보낸 말마다 한 장 — 보냄 " + S(sent) + " = B 가 받은 서로 다른 말 " + S(static_cast<int64_t>(copies.size())) + " + 실패 " + S(refused) +
              " · 겹친 말 없음 · A 의 확인도 같은 말들 " + (single ? "" : "(★ 다름)"));
        Whisper(mb, a.Name(), u"돌아가는 말");
        const auto inA = Got(ma, RECEIVED);
        const bool twice = Got(ma, RECEIVED, 500).has_value();
        Check(inA && Text(inA->name) == b.Name() && Text(inA->message) == u"돌아가는 말" && !twice,
              "5 존 1 의 A 가 존 2 B 의 귓속말을 한 장 받음 " + Seen(inA) + (twice ? " ★ 두 장" : ""));
    }

    // ── 6 나간 사람 ──
    mb.Close();
    // 앞에서 A 가 받고 안 집은 귓속말 · 실패가 있으면 먼저 비운다(12-14 부터 5 가 다 집지만 이 줄은 남긴다). 안 비우면 아래 돌기의
    //   첫 회가 그 묵은 답을 집어 귓속말을 하나 더 보낸 채 끝나고, 그 마지막 것이 월드에 닿기 전에 7 이 지표를 읽어
    //   「넘김 = 월드 받음」이 어긋난다(d3 채점 회귀에서 한 번 — 넘김 7 · 받음 6). 300ms = 입장 뒤 흘려보내기와 같은 여유
    ma.Collect(MsgType::S2C_WHISPER, 300);
    ma.Collect(MsgType::S2C_WHISPER_FAIL, 0);
    {
        Failed r;
        for (int i = 0; i < 10 && r.reason != FAIL_NO_TARGET; ++i)   // 월드 장부에서 빠지기를 기다린다
        {
            Idle(ma, 300);
            Whisper(ma, b.Name(), u"아직 있니");
            const auto any = ma.WaitAny(WAIT_MS, [](const Packet& p) { return p.type == MsgType::S2C_WHISPER_FAIL || p.type == MsgType::S2C_WHISPER; });
            r = Failed{};
            if (any && any->type == MsgType::S2C_WHISPER_FAIL && any->bytes.size() == sizeof(MSG_S2C_WHISPER_FAIL))
            {
                const auto* f = reinterpret_cast<const MSG_S2C_WHISPER_FAIL*>(any->bytes.data());
                r = Failed{ f->reason, Text(f->toName) };
            }
        }
        CheckFail(r, FAIL_NO_TARGET, b.Name(), "6 B 가 나간 뒤 → NO_TARGET");
    }

    // ── 7 끝 ──
    const double got = set.Metric(worldMon, "mmo_world_whisper_received_total");
    const double fwd = set.Metric(worldMon, "mmo_world_whisper_forwarded_total");
    const double none = set.Metric(worldMon, "mmo_world_whisper_no_target_total");
    const double fail = set.Metric(worldMon, "mmo_world_whisper_send_failed_total");
    Check(got >= 6 && got == fwd + none + fail,
          "월드 대조 — 받음 " + S(static_cast<int64_t>(got)) + " = 넘김 " + S(static_cast<int64_t>(fwd)) + " + 없음 " + S(static_cast<int64_t>(none)) +
          " + 보내기 실패 " + S(static_cast<int64_t>(fail)));
    Check(set.Metric(worldMon, "mmo_world_whisper_result_send_failed_total") == 0, "월드 — 보낸 쪽 존으로 결과 보내기 실패 0");
    {
        // 존 대조(존 둘 합) — 보낸 쪽: sent = echoed + fail{no_target} + gone{sender} · 받는 쪽: 월드 넘김 = delivered + gone{receiver}
        const int mons[2] = { mon1, sb.P().zone2Mon };
        double sent = 0, echoed = 0, noTarget = 0, goneSender = 0, delivered = 0, goneReceiver = 0;
        for (int mon : mons)
        {
            sent += set.Metric(mon, "mmo_whisper_sent_total");
            echoed += set.Metric(mon, "mmo_whisper_echoed_total");
            noTarget += set.Metric(mon, "mmo_whisper_fail_total{reason=\"no_target\"}");
            goneSender += set.Metric(mon, "mmo_whisper_gone_total{side=\"sender\"}");
            delivered += set.Metric(mon, "mmo_whisper_delivered_total");
            goneReceiver += set.Metric(mon, "mmo_whisper_gone_total{side=\"receiver\"}");
        }
        const auto I = [](double v) { return S(static_cast<int64_t>(v)); };
        Check(sent == got && sent == echoed + noTarget + goneSender,
              "존 대조(보낸 쪽) — 넘김 " + I(sent) + " = 월드 받음 " + I(got) + " = 보냄 확인 " + I(echoed) + " + 없음 " + I(noTarget) + " + 그새 나감 " + I(goneSender));
        Check(fwd == delivered + goneReceiver, "존 대조(받는 쪽) — 월드 넘김 " + I(fwd) + " = 받음 표시 " + I(delivered) + " + 그새 나감 " + I(goneReceiver));
    }
    Check(set.Alive(ACCOUNT) && set.Alive(CHARACTER) && set.Alive(WORLD) && set.Alive(ZONE) && set.Alive(ZONE2), "서버 다섯이 1~7 동안 살아 있음");

    // ── 8 월드 없음 — 사람을 찾을 곳이 없다 ──
    {
        const std::string noWorld = "mmo_whisper_fail_total{reason=\"no_world\"}";
        const double failed0 = set.Metric(mon1, noWorld);
        const int seenC = mc.Count(MsgType::S2C_WHISPER);
        const bool down = set.Kill(WORLD) && WaitMetric(set, mon1, "mmo_link_up{peer=\"world\"}", 0, 8000);
        Check(down, "8 전제 — 월드 서버를 내리면 존 1 의 연결 표시 0");
        ma.Collect(MsgType::S2C_WHISPER_FAIL, 0);
        Whisper(ma, c.Name(), u"월드가 없을 때");
        CheckFail(FailOf(ma), FAIL_NO_WORLD, c.Name(), "8 월드 서버 없음 → NO_WORLD");
        Idle(mc, QUIET_MS);
        const double failed = set.Metric(mon1, noWorld);
        Check(mc.Count(MsgType::S2C_WHISPER) == seenC && failed0 == 0 && failed == 1 && set.Alive(ZONE) && !ma.Closed(),
              "8 C 는 못 받음 · 존 1 지표 no_world " + S(static_cast<int64_t>(failed)) + " (기대 1) · 존 1 과 A 는 그대로");
    }
    Check(ma.SizeMismatch() == 0 && mb.SizeMismatch() == 0 && mc.SizeMismatch() == 0,
          "크기가 어긋난 패킷 0 " + ma.MismatchNote() + mb.MismatchNote() + mc.MismatchNote());
    return Finish(sb, set);
}
