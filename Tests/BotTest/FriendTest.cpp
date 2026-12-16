// 봇 테스트 — 친구 목록 (주변 회귀 · 12-16 설계 「친구 목록 설계」 10절 시험 목록 · 차례 S1~S19).
//   이름으로 추가 · 삭제 · 목록에 접속 여부 · 들어옴 · 나감 알림 · 목록은 DB(character_friend)에 남아 다시 접속해도 그대로.
//   접속 여부는 상대도 나를 추가했을 때만 보인다(동의 규칙 — 설계 0절). 다른 존 서버의 친구는 월드 서버가 찾아 준다
//   서버 다섯 = 계정 · 캐릭터 · 월드 · 존 1 · 존 2(WhisperTest 와 같은 짜임) · 존 1 은 개발용 입장을 켠다(E)
//   칸 머리의 [T번호] = 설계 시험 목록 번호. 앞 칸이 실패해도 번호 칸은 건너뛰지 않고 「앞 단계 실패로 못 봄」을 붙여 [FAIL] 로 찍는다.
//     도중에 끝나도(기동 실패 · 캐릭터 만들기 실패) 끝(Finish)에서 아직 안 찍힌 번호를 모두 [FAIL] 로 찍는다
//   와이어는 숫자로 바이트를 직접 놓고 읽는다 — Protocol.h 에 친구 구조체가 아직 없고(구현 전에도 빌드돼야 한다), 이름으로 견주면 같이 바뀌어 못 잡는다
//     패킷 번호(12-16 돌려보냄 메모 — 설계의 1150~1154 중 1150 · 1151 은 장비 강화가 이미 쓴다. 설계 차례 그대로 +10):
//       1160 C2S_FRIEND_ADD    16B — 머리 4 · 이름 u16×6 @4
//       1161 C2S_FRIEND_REMOVE 16B — 머리 4 · 이름 u16×6 @4 (목록에 적힌 이름 그대로)
//       1162 S2C_FRIEND_LIST   6 + 21 × count (최대 1,056B) — 머리 4 · status u8 @4 · count u8 @5 · 줄 @6
//       1163 S2C_FRIEND_UPDATE 26B — 머리 4 · change u8 @4 · 줄 @5
//       1164 S2C_FRIEND_FAIL   17B — 머리 4 · reason u8 @4 · 이름 u16×6 @5 (요청에 적힌 이름 그대로)
//       줄(FriendEntry) 21B — characterId i64 @0 · 이름 u16×6 @8 · online u8 @20
//     값: FriendListStatus UNKNOWN 0 · KNOWN 1 / FriendChange ADDED 0 · REMOVED 1 · ONLINE 2 · OFFLINE 3 · REFRESH 4
//         FriendFail NOT_FOUND 1 · SELF 2 · ALREADY 3 · FULL 4 · NOT_FRIEND 5 · BAD_NAME 6 · BUSY 7 · DB_ERROR 8 · NO_CHARACTER 9
//     장비 강화로 바뀐 가방 줄(InventoryEntry 11B)은 이 시험이 안 읽는다
//   캐릭터 번호 대역은 21(TestCharacterId(21, n) — 리포에서 안 쓰는 다음 번호 · 설계가 고른 15 는 bot_kiln_cave_snake 가 쓴다).
//     웹 시험 bot_web_friend(구현 단계 몫 · 설계 12절)의 대역은 22 를 쓴다 — 설계가 고른 16 은 bot_map36 이 쓴다(12-16 돌려보냄 메모)
//   사람: A · B · C = 계정 로그인 → 캐릭터 만들기(정식 이름 · 마을 30,30 · 존 1) · E = 개발용 입장(소유 행 FTSELF · (21,1))
//         D = 소유 행만(FTDEL1 · (21,2)) · 꽉 참 대상 50명 = 소유 행만(FT0100~FT0149 · (21,100..149))
//   구현 전 서버: 1160 · 1161 처리기가 없어 요청이 등록 안 된 번호로 버려지고(GameServer.cpp _packetErrors) 친구 패킷이 하나도 안 온다
//     → [T1] 「A 가 다시 들어온 뒤 목록 그대로」 가 [FAIL]. 첫 추가에 5초 동안 답이 없으면 「귀 막힘」을 켜고 뒤 기다림을 300ms 로 줄여
//     끝줄 「== bot_friend n/m」 까지 간다. 준비의 지난 친구 줄 지우기도 테이블이 없어 실패 — 칸으로 찍고 멈추지 않는다
//   설계와 다르게 한 것 — 구현 단계가 알 것:
//     ① 패킷 번호 1160~1164 · 캐릭터 번호 대역 21 · 웹 시험 대역 22 (위)
//     ② [T9] 월드를 다시 띄운 뒤의 판정은 「KNOWN 목록 + 그 뒤에 온 REFRESH 를 반영한 화면 값」으로 본다.
//        존 1 · 존 2 는 월드에 따로(RetrySec 3초) 다시 붙는다 — 먼저 붙은 존의 RESYNC 답(KNOWN 목록)은 아직 안 붙은 존의 사람을 「접속 0」으로 싣고,
//        뒤에 붙은 존의 RESYNC 가 설계 6절대로 REFRESH(접속 1)를 보내 바로잡는다. 목록 값만 보면 두 존이 붙는 차례에 따라 칸이 흔들린다
//     ③ 두 요청을 한 번의 send 로 붙여 보내는 것(T7 BUSY)은 Bot.h 에 SendPair 를 더하지 않고 이 파일에서 32B 를 이어 SendRaw 한 번으로 보낸다
//     ④ 다른 봇의 접속 · 로그아웃을 기다리는 자리마다 월드 접속 장부(mmo_world_online — 구현 전에도 있는 게이지)가 바뀔 때까지 먼저 기다린다(아래 「기다림」).
//        알림 기다림이 실패해도 장부 반영을 확인한 뒤에만 다음 요청 · 입장을 보낸다 — 퇴장 처리 앞에 다음 입장이 끼어 차례가 판마다 달라지지 않게
//     ⑤ 정식 캐릭터(A · B · C)의 다시 들어오기는 매번 계정 로그인부터 다시 한다 — 캐릭터 서버가 60초 동안 아무것도 안 오는 연결을 끊는다(장비 강화 시험과 같은 까닭)
//     ⑥ S10 은 존 2 의 퇴장 저장이 끝난 뒤(mmo_db_save_pending_leave 0) owner_zone=2 를 심는다 — 저장이 늦게 와서 덮지 않게
//     ⑦ 설계에 없는 칸 셋 — 「전제 — 입장 목록」(S1 · 넷 다 KNOWN · 0줄) · [T3] A 가 C 추가 ADDED(S3) · [T13] E 가 FTDEL1 추가 → ADDED(S13).
//        설계 칸에 더한 조건 넷 — 관측 창의 끝을 못박거나 0 끼리 맞는 헛통과를 막는다:
//        [T2] C 재접속 칸에 「C 의 입장 목록 도착」 · [T6] 칸에 「B 의 존 2 KNOWN 목록 도착」 · [T2] 끝 칸에 「C 가 실린 줄 > 0」(지나간 양) ·
//        [T7] DB 칸에 「받은 거절 9/9 · E 의 줄 0」
//        12-16 되돌림으로 더한 「덧칸」 여섯([T9] 다섯 · [T6] 하나) — 기존 칸 · 기대값은 그대로:
//        [T9] 덧칸 다섯(S17 안 · 구현 단계가 찾아 고친 결함 — 친구 0명으로 UNKNOWN 을 받은 사람이 월드 복귀 뒤 KNOWN 을 못 받음 ·
//          월드 없을 때 첫 친구를 추가하면 UNKNOWN 한 장. 임시 시험 FriendZeroScratch 에서 고침 전 FAIL 4 였던 관측을 옮김):
//          「월드 없이 친구 0명 C 가 첫 친구 추가 → ADDED 뒤 LIST(UNKNOWN 1줄)」 · 「친구 0명으로 UNKNOWN 받은 Z — 월드 복귀 뒤 KNOWN 0줄」 ·
//          「월드 없이 친구를 다 지운 Y — 월드 복귀 뒤 KNOWN 0줄」 · 「복귀 뒤 목록 딱 한 장씩」. 덤으로 「C — 월드 복귀 뒤 RESYNC 로 KNOWN 1줄」(고침 전에도 통과)
//          Y · Z 는 꽉 참 대상 FT0148 · FT0149 의 소유 행을 빌린다 — 대역 21 에 소유 행을 더하면 준비의 「소유 행 52줄」 칸이 다음 판부터 깨진다
//        [T6] 덧칸 하나(S9b · 머리 주석 ⑩) 「손넘김 받은 뒤 새 존에 안 들어감 → 시한 뒤 A 에 OFFLINE(B) 딱 한 장 · 월드 moving_expired{offline} +1」
//     ⑧ [T5] 는 수(1 · 1)에 더해 차례(OFFLINE → ONLINE)도 본다 — 설계 6절이 STATUS · NOTICE 를 한 대기열(FIFO)로 내보낸다
//     ⑨ [T1] E 50명 칸은 다시 들어온 뒤의 「첫 목록」 한 장을 본다(줄이 있으니 UNKNOWN 뒤 KNOWN 이 한 장 더 온다 — 설계 2-1)
//     ⑩ 존 2 의 입장 번호 시한을 ZONE2_TTL_SEC(5초)로 줄인다(격리 폴더 INI [Zone] EnterCodeTtlSec · 기본 120초). 손넘김 답의 ttlSec 가 이 값이고
//        월드는 「옮겨 가는 중」을 이만큼 붙든다 — S9b 가 B 를 존 1 에 다시 넣고 존 2 로 손넘김만 받은 뒤 안 들어가, 시한 뒤의 나감 알림을 본다.
//        정상 이동([T6] S8) · 존 2 정식 입장([T4] S10)은 시한 안에 붙는다(S8 은 옛 연결이 닫히는 1초 뒤 · S10 은 고르기 답 직후)
//   구현 단계가 같이 고칠 시험 공용 파일(설계 5-4): WireSize.h 에 FIXED(S2C_FRIEND_UPDATE) · FIXED(S2C_FRIEND_FAIL) · COUNTED(S2C_FRIEND_LIST, uint8_t).
//     안 더하면 이름 있는 캐릭터로 들어오는 모든 봇 시험이 입장 목록(1162)을 「크기 표에 없는 종류」로 세어 크기 어긋남 칸이 깨진다
//   지표 이름은 설계 8절 그대로(라벨 차례 포함 — 예 mmo_friend_results_total{op="add",result="ok"}). 없으면 -1(못 읽음)로 찍고 실패
//   기다림(다른 봇의 접속 · 로그아웃이 알림으로 오기를 기다리는 칸 — 12-16 돌려보냄 메모):
//     기다림 상한 = 같은 존 · 다른 존 알림 2초(설계 T4) · 존이 죽은 뒤 5초(T14) · 월드를 다시 띄운 뒤 KNOWN 목록 15초(T9) · 장부 반영 5초.
//     「딱 한 장」은 받은 뒤 1.5초(존이 끊긴 뒤 · 죽은 뒤는 1초) 더 지켜본다. 귀 막힘이면 알림 · 지켜보기 모두 300ms
//     구현 전 판(12-16 · 아래 「기다림 기록」 줄): 구현 전 판 한 바퀴 61초 · 첫 추가 5초에 귀 막힘 · 다른 봇 알림 기다림 12번(S5 · S6 둘 · S7 둘 · S9 · S10 · S11 둘 · S17 둘 · S18) 모두 못 받음 — 한 번 305~313 ms(상한 300) · 합 3,705 ms(첫 판) · 3,721 ms(3판 돌림의 끝 판).
//       그 밖의 긴 기다림 = 입장 목록 전제 5초(넷이 한 시한을 나눔) · 첫 추가 5초. 장부 반영(mmo_world_online)은 모든 판에서 시한 안에 맞았다(칸에 「앞 단계 실패」 없음)
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Bot.h"
#include "Db.h"
#include "Login.h"
#include "ServerSet.h"

using namespace BotTest;
using TestHelp::Check;

// 안 바뀌는 와이어만 이름으로 못박는다 — 머리 4B · 이름 칸 6글자(UTF-16)
static_assert(sizeof(MsgHeader) == 4, "머리 4B");
static_assert(CHAR_NAME_MAX_LEN == 6, "이름 칸 6글자");

namespace
{
    constexpr int TEST_NO = 21;                    // 캐릭터 번호 대역 900,000,021,000 ~ (리포에서 안 쓰는 다음 번호 — 12-16 돌려보냄 메모)
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr const char* ACCOUNT = "AccountServer.exe";
    constexpr const char* CHARACTER = "CharacterServer.exe";
    constexpr const char* WORLD = "WorldServer.exe";
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr const char* ZONE2 = "zone2";         // 둘째 존 서버를 ServerSet 에서 가르는 이름
    constexpr int WAIT_MS = 5000;                  // 요청 답 · 입장 목록(귀 막힘 전)
    constexpr int DEAF_MS = 300;                   // 귀 막힘 뒤의 모든 친구 기다림
    constexpr int QUIET_MS = 1500;                 // 「더 안 온다」 · 「딱 한 장」을 볼 때 더 지켜보는 시간(설계 T6 「1.5초 더」)
    constexpr int NOTE_MS = 2000;                  // 들어옴 · 나감 · REFRESH 알림(설계 T4 「2초 안」)
    constexpr int ZONE_DEAD_MS = 5000;             // 존 서버가 죽은 뒤 나감 알림(설계 T14 「5초 안」)
    constexpr int RESYNC_MS = 15000;               // 월드를 다시 띄운 뒤 KNOWN 목록(설계 T9 「15초 안」)
    constexpr int GATE_MS = 5000;                  // 월드 접속 장부 반영 · 퇴장 저장
    constexpr int MOVE_WAIT_MS = 6000;             // 채널 이동 답(WhisperTest 와 같은 값)
    constexpr int32_t TO_ZONE2 = 101;              // 보이는 채널 번호 101 = 존 2
    // 존 2 의 입장 번호 시한([Zone] EnterCodeTtlSec — 기본 120초) — [T6] 덧칸(머리 주석 ⑩)이 「손넘김 뒤 안 들어감」을 이 시한만큼 기다린다.
    //   5초인 까닭: 정상 이동(S8)은 존 1 이 옛 연결을 1초 뒤에 닫은 다음(ChannelMoveFlow.cpp CLOSE_DELAY_MS) 바로 붙어 4초가 남고,
    //   존 2 정식 입장(S10)은 고르기 답을 받자마자 붙는다. 기본값 120초면 480초 상한 안에 다른 걸음과 같이 못 든다
    constexpr int ZONE2_TTL_SEC = 5;
    constexpr int TTL_SLACK_MS = 200;              // 시한 전엔 안 왔는지 볼 때 봐주는 몫 — 월드 시계가 이동 요청보다 늦게 재기 시작하므로 원래는 0 이면 된다(시계 눈금 여유)

    // ── 와이어 — 설계 3-1 의 숫자(위 머리 주석) ──
    constexpr uint16_t FRIEND_ADD = 1160, FRIEND_REMOVE = 1161, FRIEND_LIST = 1162, FRIEND_UPDATE = 1163, FRIEND_FAIL = 1164;
    constexpr size_t REQ_BYTES = 16, LIST_HEAD = 6, ROW_BYTES = 21, UPDATE_BYTES = 26, FAIL_BYTES = 17;
    constexpr int FRIEND_MAX = 50;
    constexpr size_t LIST_FULL_BYTES = LIST_HEAD + FRIEND_MAX * ROW_BYTES;
    static_assert(LIST_FULL_BYTES == 1056, "설계 3-1 — 목록 한 장 6 + 50 × 21 = 1,056B");
    constexpr int ST_UNKNOWN = 0, ST_KNOWN = 1;
    constexpr int CH_ADDED = 0, CH_REMOVED = 1, CH_ONLINE = 2, CH_OFFLINE = 3, CH_REFRESH = 4;
    constexpr int FR_NOT_FOUND = 1, FR_SELF = 2, FR_ALREADY = 3, FR_FULL = 4, FR_NOT_FRIEND = 5, FR_BAD_NAME = 6, FR_BUSY = 7;

    const char* const TITLE[16] = { "",
        "다시 접속해도 목록 유지", "동의 없는 사람에게는 접속 여부가 안 보임", "이름으로 정확히 그 사람만 추가 · 삭제",
        "다른 존 서버 친구의 접속 여부 · 알림", "같은 존 들어옴 · 나감 알림", "채널 이동 때 알림이 안 뜸", "거절",
        "최대 50명", "월드 서버 없음", "짧은 요청은 버림", "지표 대조", "지웠다 다시 추가해도 DB 한 줄",
        "지운 캐릭터", "존 서버가 죽으면 나감 알림", "끝" };

    std::set<int> g_printed;
    bool g_deaf = false;                           // 첫 추가에 답이 없음 — 구현 전 서버
    int g_addSent = 0, g_removeSent = 0;           // 보낸 온전한(16B) 추가 · 삭제 요청 — 짧은 것 뺌
    int g_badSize = 0;                             // 크기가 설계 3-1 과 다른 친구 패킷
    std::string g_badNote;

    struct WaitNote
    {
        std::string what;
        int64_t ms = 0;
        int limit = 0;
        bool got = false;
    };
    std::vector<WaitNote> g_waits;                 // 다른 봇의 접속 · 로그아웃 · 바뀜이 알림으로 오기를 기다린 기록

    std::string S(int64_t v) { return std::to_string(v); }
    std::string I(double v) { return std::to_string(static_cast<int64_t>(v)); }
    std::string Tail(const std::string& s, size_t n = 1500) { return s.size() > n ? s.substr(s.size() - n) : s; }
    int PortOf(const std::string& addr)
    {
        const size_t colon = addr.rfind(':');
        return colon == std::string::npos ? -1 : std::atoi(addr.c_str() + colon + 1);
    }
    int64_t Since(std::chrono::steady_clock::time_point t0)
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    }

    int AnsMs() { return g_deaf ? DEAF_MS : WAIT_MS; }
    int NoteMs(int full) { return g_deaf ? DEAF_MS : full; }
    int QuietMs(int full = QUIET_MS) { return g_deaf ? DEAF_MS : full; }

    void T(int n, bool ok, const std::string& text)
    {
        g_printed.insert(n);
        Check(ok, "[T" + S(n) + "] " + text);
    }
    std::string Pre(bool ok, const std::string& why) { return ok ? std::string{} : " (앞 단계 실패로 못 봄: " + why + ")"; }

    template <typename V>
    V Get(const std::string& b, size_t at)
    {
        V v{};
        std::memcpy(&v, b.data() + at, sizeof(V));
        return v;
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
    std::u16string Ascii16(const std::string& s) { return std::u16string(s.begin(), s.end()); }

    // ── 받은 친구 패킷 기록 ──
    struct Row
    {
        int64_t id = 0;
        std::u16string name;
        int online = -1;
    };
    struct Ev
    {
        uint16_t type = 0;
        size_t bytes = 0;
        bool ok = false;                           // 크기가 설계 3-1 과 맞음
        int status = -1;                           // LIST
        std::vector<Row> rows;
        int change = -1;                           // UPDATE
        Row row;
        int reason = -1;                           // FAIL
        std::u16string name;
    };

    std::u16string NameAt(const std::string& b, size_t at)
    {
        std::u16string s;
        for (int i = 0; i < CHAR_NAME_MAX_LEN; ++i)
        {
            const char16_t c = Get<char16_t>(b, at + i * 2);
            if (c == 0)
                break;
            s += c;
        }
        return s;
    }
    Row RowAt(const std::string& b, size_t at) { return Row{ Get<int64_t>(b, at), NameAt(b, at + 8), Get<uint8_t>(b, at + 20) }; }

    bool IsFriend(const Packet& p)
    {
        const auto t = static_cast<uint16_t>(p.type);
        return t == FRIEND_LIST || t == FRIEND_UPDATE || t == FRIEND_FAIL;
    }

    Ev Parse(const Packet& p)
    {
        Ev e;
        e.type = static_cast<uint16_t>(p.type);
        e.bytes = p.bytes.size();
        const std::string& b = p.bytes;
        if (e.type == FRIEND_LIST && b.size() >= LIST_HEAD)
        {
            e.status = Get<uint8_t>(b, 4);
            const int n = Get<uint8_t>(b, 5);
            if (n <= FRIEND_MAX && b.size() == LIST_HEAD + n * ROW_BYTES)
            {
                e.ok = true;
                for (int i = 0; i < n; ++i)
                    e.rows.push_back(RowAt(b, LIST_HEAD + i * ROW_BYTES));
            }
        }
        else if (e.type == FRIEND_UPDATE && b.size() == UPDATE_BYTES)
        {
            e.ok = true;
            e.change = Get<uint8_t>(b, 4);
            e.row = RowAt(b, 5);
        }
        else if (e.type == FRIEND_FAIL && b.size() == FAIL_BYTES)
        {
            e.ok = true;
            e.reason = Get<uint8_t>(b, 4);
            e.name = NameAt(b, 5);
        }
        if (!e.ok)
        {
            ++g_badSize;
            g_badNote = " (종류 " + S(e.type) + " 받은 " + S(static_cast<int64_t>(e.bytes)) + "B)";
        }
        return e;
    }

    const char* ChangeName(int ch)
    {
        static const char* const n[] = { "ADDED", "REMOVED", "ONLINE", "OFFLINE", "REFRESH" };
        return ch >= 0 && ch < 5 ? n[ch] : "?";
    }
    const char* FailName(int r)
    {
        static const char* const n[] = { "", "NOT_FOUND", "SELF", "ALREADY", "FULL", "NOT_FRIEND", "BAD_NAME", "BUSY", "DB_ERROR", "NO_CHARACTER" };
        return r >= 1 && r <= 9 ? n[r] : "?";
    }
    std::string ShowRow(const Row& r) { return Utf8(r.name) + "#" + S(r.id) + " 접속 " + S(r.online); }
    std::string ShowRows(const std::vector<Row>& rows)
    {
        std::string s;
        for (const Row& r : rows)
            s += (s.empty() ? "" : " · ") + ShowRow(r);
        return s.empty() ? "줄 없음" : s;
    }
    std::string ShowEv(const Ev& e)
    {
        if (!e.ok)
            return "(크기 틀림 — 종류 " + S(e.type) + " · " + S(static_cast<int64_t>(e.bytes)) + "B)";
        if (e.type == FRIEND_LIST)
            return std::string("LIST(") + (e.status == ST_UNKNOWN ? "UNKNOWN" : e.status == ST_KNOWN ? "KNOWN" : "?") + " · " + S(static_cast<int64_t>(e.rows.size())) +
                   "줄 · " + S(static_cast<int64_t>(e.bytes)) + "B: " + (e.rows.size() > 4 ? "…" : ShowRows(e.rows)) + ")";
        if (e.type == FRIEND_UPDATE)
            return std::string(ChangeName(e.change)) + "(" + ShowRow(e.row) + ")";
        return "FAIL(" + std::string(FailName(e.reason)) + " " + S(e.reason) + " · 이름 「" + Utf8(e.name) + "」)";
    }

    // ── 사람 하나 = 봇 연결 + 친구 패킷 기록(다시 붙어도 이어진다) ──
    struct Client
    {
        std::string tag;
        Bot bot;
        std::vector<Ev> evs;
        CharLink link;                             // 정식(A · B · C)만
        std::string login;
        int64_t id = 0;
        std::u16string name;
        std::string note;
        explicit Client(std::string t) : tag(std::move(t)) {}
        std::string Show(int at) const { return at < 0 ? "(안 옴)" : ShowEv(evs[static_cast<size_t>(at)]); }
    };
    std::vector<Client*> g_clients;
    std::chrono::steady_clock::time_point g_lastBeat{};

    // 존 세션 시한(60초) — 오래 서 있는 사람(A · C)이 끊기지 않게 5초마다 모두에게
    void Beat()
    {
        const auto now = std::chrono::steady_clock::now();
        if (now - g_lastBeat < std::chrono::seconds(5))
            return;
        g_lastBeat = now;
        for (Client* c : g_clients)
            if (!c->bot.Closed())
                c->bot.Heartbeat();
    }

    // ms 동안 소켓에서 친구 패킷을 온 차례대로 기록에 붙인다 — 다른 종류는 버린다(대기열이 쌓이지 않게). stop 이 참이면 그만
    void Pump(Client& c, int ms, const std::function<bool()>& stop = nullptr)
    {
        Beat();
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
        for (;;)
        {
            while (c.bot.WaitAny(0, [](const Packet& p) { return !IsFriend(p); }))
            {
            }
            while (const auto p = c.bot.WaitAny(0, IsFriend))
                c.evs.push_back(Parse(*p));
            if (stop && stop())
                return;
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(until - std::chrono::steady_clock::now()).count();
            if (left <= 0 || c.bot.Closed())
                return;
            if (const auto p = c.bot.WaitAny(static_cast<int>(left < 50 ? left : 50), IsFriend))
                c.evs.push_back(Parse(*p));
        }
    }

    // from 뒤에 pred 에 맞는 기록이 생길 때까지(ms). 찾은 자리 · 없으면 -1
    int WaitEv(Client& c, size_t from, const std::function<bool(const Ev&)>& pred, int ms)
    {
        int found = -1;
        const auto scan = [&] {
            for (size_t i = from; i < c.evs.size(); ++i)
                if (pred(c.evs[i]))
                {
                    found = static_cast<int>(i);
                    return true;
                }
            return false;
        };
        Pump(c, ms < 50 ? 50 : ms, scan);
        if (found < 0)
            scan();
        return found;
    }

    // 다른 봇 때문에 오는 알림 기다림 — 걸린 시간을 기록에 남긴다(머리 주석 「기다림」)
    int WaitNoteEv(Client& c, size_t from, const std::function<bool(const Ev&)>& pred, int fullMs, const std::string& what)
    {
        const auto t0 = std::chrono::steady_clock::now();
        const int limit = NoteMs(fullMs);
        const int at = WaitEv(c, from, pred, limit);
        g_waits.push_back({ what, Since(t0), limit, at >= 0 });
        return at;
    }

    std::function<bool(const Ev&)> IsList(int status = -1)
    {
        return [status](const Ev& e) { return e.type == FRIEND_LIST && (status < 0 || (e.ok && e.status == status)); };
    }
    std::function<bool(const Ev&)> IsUpd(int64_t id, int change)
    {
        return [id, change](const Ev& e) { return e.type == FRIEND_UPDATE && e.ok && e.row.id == id && e.change == change; };
    }
    // 내 요청의 답 — ADDED · REMOVED 또는 FAIL(크기 틀린 것도 답으로 친다 — 그래야 안 기다린다)
    bool IsAnswer(const Ev& e)
    {
        return e.type == FRIEND_FAIL || (e.type == FRIEND_UPDATE && (!e.ok || e.change == CH_ADDED || e.change == CH_REMOVED));
    }

    int CountUpd(const Client& c, size_t from, int64_t id, int change)
    {
        int n = 0;
        for (size_t i = from; i < c.evs.size(); ++i)
            n += IsUpd(id, change)(c.evs[i]) ? 1 : 0;
        return n;
    }
    int CountType(const Client& c, size_t from, uint16_t type)
    {
        int n = 0;
        for (size_t i = from; i < c.evs.size(); ++i)
            n += c.evs[i].type == type ? 1 : 0;
        return n;
    }
    int CountAnswers(const Client& c, size_t from)
    {
        int n = 0;
        for (size_t i = from; i < c.evs.size(); ++i)
            n += IsAnswer(c.evs[i]) ? 1 : 0;
        return n;
    }
    // 그 사람에 관한 바뀜을 온 차례대로 — 「OFFLINE ONLINE」처럼
    std::string Order(const Client& c, size_t from, int64_t id)
    {
        std::string s;
        for (size_t i = from; i < c.evs.size(); ++i)
            if (c.evs[i].type == FRIEND_UPDATE && c.evs[i].ok && c.evs[i].row.id == id)
                s += (s.empty() ? "" : " ") + std::string(ChangeName(c.evs[i].change)) + "(" + S(c.evs[i].row.online) + ")";
        return s.empty() ? "없음" : s;
    }

    struct Want
    {
        int64_t id;
        std::u16string name;
        int online;
    };
    bool RowsAre(const std::vector<Row>& got, const std::vector<Want>& want)
    {
        if (got.size() != want.size())
            return false;
        for (const Want& w : want)
        {
            const auto it = std::find_if(got.begin(), got.end(), [&](const Row& r) { return r.id == w.id; });
            if (it == got.end() || it->name != w.name || it->online != w.online)
                return false;
        }
        return true;
    }
    bool ListIs(const Client& c, int at, int status, const std::vector<Want>& want)
    {
        if (at < 0)
            return false;
        const Ev& e = c.evs[static_cast<size_t>(at)];
        return e.type == FRIEND_LIST && e.ok && (status < 0 || e.status == status) && RowsAre(e.rows, want);
    }
    bool UpdIs(const Client& c, int at, int change, int64_t id, const std::u16string& name, int online)
    {
        if (at < 0)
            return false;
        const Ev& e = c.evs[static_cast<size_t>(at)];
        return e.type == FRIEND_UPDATE && e.ok && e.change == change && e.row.id == id && e.row.name == name && e.row.online == online;
    }
    bool FailIs(const Client& c, int at, int reason, const std::u16string& name)
    {
        if (at < 0)
            return false;
        const Ev& e = c.evs[static_cast<size_t>(at)];
        return e.type == FRIEND_FAIL && e.ok && e.reason == reason && e.name == name;
    }

    // 목록 at 부터 뒤에 온 바뀜까지 반영한 화면 값(번호 → 접속) — [T9] (머리 주석 ②)
    std::map<int64_t, int> ViewFrom(const Client& c, int at)
    {
        std::map<int64_t, int> v;
        if (at < 0)
            return v;
        for (size_t i = static_cast<size_t>(at); i < c.evs.size(); ++i)
        {
            const Ev& e = c.evs[i];
            if (!e.ok)
                continue;
            if (e.type == FRIEND_LIST)
            {
                v.clear();
                for (const Row& r : e.rows)
                    v[r.id] = r.online;
            }
            else if (e.type == FRIEND_UPDATE)
            {
                if (e.change == CH_ADDED)
                    v[e.row.id] = e.row.online;
                else if (e.change == CH_REMOVED)
                    v.erase(e.row.id);
                else if (v.count(e.row.id))
                    v[e.row.id] = e.row.online;
            }
        }
        return v;
    }
    std::string ShowView(const std::map<int64_t, int>& v, const std::map<int64_t, std::string>& names)
    {
        std::string s;
        for (const auto& [id, on] : v)
        {
            const auto it = names.find(id);
            s += (s.empty() ? "" : " · ") + (it == names.end() ? "#" + S(id) : it->second) + " 접속 " + S(on);
        }
        return s.empty() ? "줄 없음" : s;
    }

    // ── 요청 ──
    std::string ReqBytes(uint16_t type, const std::u16string& name, size_t len = REQ_BYTES)
    {
        std::string b(REQ_BYTES, '\0');
        const uint16_t size = static_cast<uint16_t>(len);
        std::memcpy(&b[0], &size, 2);
        std::memcpy(&b[2], &type, 2);
        for (size_t i = 0; i < name.size() && i < static_cast<size_t>(CHAR_NAME_MAX_LEN); ++i)
            std::memcpy(&b[4 + i * 2], &name[i], 2);
        b.resize(len);
        return b;
    }
    void SendReq(Client& c, uint16_t type, const std::u16string& name)
    {
        Beat();
        (type == FRIEND_ADD ? g_addSent : g_removeSent) += 1;
        const std::string b = ReqBytes(type, name);
        c.bot.SendRaw(b.data(), b.size());
    }
    // 요청 하나 → 답(ADDED · REMOVED · FAIL) 자리. 없으면 -1
    int Ask(Client& c, uint16_t type, const std::u16string& name)
    {
        const size_t from = c.evs.size();
        SendReq(c, type, name);
        return WaitEv(c, from, IsAnswer, AnsMs());
    }

    // ── DB ──
    int64_t DbInt(const Db& db, const std::string& sql)
    {
        const auto r = db.Row(GAME_DB, sql);
        if (r.empty() || r[0].empty() || r[0] == "NULL")
            return -1;
        return std::atoll(r[0].c_str());
    }
    std::string DbText(const Db& db, const std::string& sql)
    {
        bool ok = false;
        std::string out = db.Run(GAME_DB, sql, ok);
        if (!ok)
            return "(못 읽음)";
        while (!out.empty() && (out.back() == '\n' || out.back() == '\r'))
            out.pop_back();
        return out;
    }
    std::string Pair(int64_t owner, int64_t f) { return " WHERE character_id=" + S(owner) + " AND friend_id=" + S(f) + ";"; }

    bool WaitMetric(const ServerSet& set, int mon, const std::string& key, double want, int ms)
    {
        return TestHelp::WaitUntil([&] {
            if (set.Metric(mon, key) == want)
                return true;
            ::Sleep(100);
            return false;
        }, ms);
    }
    bool WaitNoLeaveSave(const ServerSet& set, int mon)
    {
        return TestHelp::WaitUntil([&] {
            if (set.MetricSum(mon, "mmo_db_save_pending_leave") == 0)
                return true;
            ::Sleep(100);
            return false;
        }, GATE_MS);
    }

    // ── 들어오기 · 나가기 ──
    bool Make(Client& c, const Sandbox& sb)
    {
        char token[ACCOUNT_TOKEN_BYTES]{};
        c.login = FreshLoginName();
        const int acc = AccountLogin(sb.P().acc, c.login, token, WAIT_MS);
        if (acc != static_cast<int>(AccountLoginResult::OK)) { c.note = c.tag + " 계정 로그인 " + S(acc) + " "; return false; }
        const int login = c.link.Login(sb.P().chr, token, WAIT_MS);
        if (login != static_cast<int>(CharLoginResult::OK)) { c.note = c.tag + " 캐릭터 서버 로그인 " + S(login) + " "; return false; }
        int made = -1;
        char16_t name[CHAR_NAME_MAX_LEN]{};
        for (int i = 0; i < 3 && made != static_cast<int>(CharCreateResult::OK); ++i)
        {
            FreshCharacterName(name);
            made = c.link.Create(0, name, 1, WAIT_MS, c.id);
        }
        if (made != static_cast<int>(CharCreateResult::OK)) { c.note = c.tag + " 만들기 " + S(made) + " "; return false; }
        c.name.clear();
        for (int i = 0; i < CHAR_NAME_MAX_LEN && name[i] != 0; ++i)
            c.name += name[i];
        return true;
    }

    // 같은 계정으로 다시 로그인 — 캐릭터 서버는 60초 동안 아무것도 안 오는 연결을 끊는다(머리 주석 ⑤)
    bool Relogin(Client& c, const Sandbox& sb, std::string& why)
    {
        char token[ACCOUNT_TOKEN_BYTES]{};
        const int acc = AccountLogin(sb.P().acc, c.login, token, WAIT_MS);
        if (acc != static_cast<int>(AccountLoginResult::OK)) { why = c.tag + " 다시 계정 로그인 " + S(acc); return false; }
        c.link.Close();
        const int login = c.link.Login(sb.P().chr, token, WAIT_MS);
        if (login != static_cast<int>(CharLoginResult::OK)) { why = c.tag + " 다시 캐릭터 서버 로그인 " + S(login); return false; }
        return true;
    }

    // 정식 입장 — 고르기 → 받은 주소(존 1 · 존 2)로 접속 → 입장 번호. addr = 캐릭터 서버가 준 주소
    bool EnterFormal(Client& c, const Sandbox& sb, bool relogin, std::string& why, std::string* addrOut = nullptr)
    {
        if (relogin && !Relogin(c, sb, why))
            return false;
        char code[ENTER_TICKET_MAX_LEN]{};
        std::string addr;
        const int sel = c.link.Select(c.id, 10000, code, addr);
        if (addrOut)
            *addrOut = addr;
        if (sel != static_cast<int>(CharSelectResult::OK)) { why = c.tag + " 고르기 " + S(sel); return false; }
        if (!c.bot.Connect(PortOf(addr)) || !c.bot.EnterTicket(code)) { why = c.tag + " 접속 " + addr; return false; }
        if (!c.bot.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS)) { why = c.tag + " 입장 답 없음"; return false; }
        return true;
    }

    bool EnterDev(Client& c, int port, std::string& why)
    {
        if (!c.bot.Connect(port) || !c.bot.EnterDev(c.id)) { why = c.tag + " 개발용 접속"; return false; }
        if (!c.bot.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS)) { why = c.tag + " 개발용 입장 답 없음"; return false; }
        return true;
    }

    // 끊고 월드 접속 장부에서 빠질 때까지 — 다음 걸음이 퇴장 처리 앞에 끼지 않게(머리 주석 ④)
    bool Leave(Client& c, const ServerSet& set, int worldMon)
    {
        Pump(c, 30);   // 덜 읽은 친구 패킷을 기록에 남기고 끊는다(Connect 가 대기열을 비운다)
        const double before = set.Metric(worldMon, "mmo_world_online");
        c.bot.Close();
        return before > 0 && WaitMetric(set, worldMon, "mmo_world_online", before - 1, GATE_MS);
    }

    // ── 지표 한 벌(존 1 · 존 2 · 월드) — 설계 8절 이름 그대로 ──
    struct Snap
    {
        Metrics z1, z2, w;
    };
    double Val(const Metrics& m, const std::string& key)
    {
        const auto it = m.find(key);
        return it == m.end() ? -1 : it->second;
    }
    double PrefixSum(const Metrics& m, const std::string& prefix)
    {
        double sum = 0;
        bool any = false;
        for (const auto& [k, v] : m)
            if (k.compare(0, prefix.size(), prefix) == 0)
            {
                sum += v;
                any = true;
            }
        return any ? sum : -1;
    }
    double NameSum(const Metrics& m, const std::string& name)
    {
        double sum = 0;
        bool any = false;
        for (const auto& [k, v] : m)
            if (k == name || k.compare(0, name.size() + 1, name + "{") == 0)
            {
                sum += v;
                any = true;
            }
        return any ? sum : -1;
    }
    double Both(double a, double b) { return a < 0 || b < 0 ? -1 : a + b; }
    double Z(const Snap& s, const std::string& key) { return Both(Val(s.z1, key), Val(s.z2, key)); }
    double ZPrefix(const Snap& s, const std::string& prefix) { return Both(PrefixSum(s.z1, prefix), PrefixSum(s.z2, prefix)); }
    double ZName(const Snap& s, const std::string& name) { return Both(NameSum(s.z1, name), NameSum(s.z2, name)); }

    void PrintWaits()
    {
        int64_t missedMs = 0, gotMs = 0;
        int missed = 0;
        for (const WaitNote& w : g_waits)
        {
            (w.got ? gotMs : missedMs) += w.ms;
            missed += w.got ? 0 : 1;
        }
        std::printf("기다림 기록 — 다른 봇 때문에 오는 알림 %d번 기다림 · 받음 %d번(%lld ms) · 못 받음 %d번(%lld ms)%s\n",
                    static_cast<int>(g_waits.size()), static_cast<int>(g_waits.size()) - missed, static_cast<long long>(gotMs), missed,
                    static_cast<long long>(missedMs), g_deaf ? " · 귀 막힘" : "");
        for (const WaitNote& w : g_waits)
            std::printf("  %s %lld ms / 상한 %d ms — %s\n", w.got ? "받음  " : "못 받음", static_cast<long long>(w.ms), w.limit, w.what.c_str());
    }

    int Finish(Sandbox& sb, ServerSet& set)
    {
        for (int n = 1; n <= 15; ++n)
            if (!g_printed.count(n))
                T(n, false, std::string(TITLE[n]) + " — 앞 단계 실패로 못 봄");
        PrintWaits();
        const int rc = TestHelp::Finish("bot_friend");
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
    const auto t0 = std::chrono::steady_clock::now();
    Sandbox sb("friend");
    sb.Ini("MMOServerConfig.ini", "Zone", "PublicWsAddr", "ws://127.0.0.1:" + S(sb.P().zone));
    sb.Ini("MMOServerConfig.zone2.ini", "Zone", "PublicWsAddr", "ws://127.0.0.1:" + S(sb.P().zone2));
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);   // E
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty(), "준비 — 격리 폴더 (존 1 · 존 2 주소 · 존 1 개발용 입장)");
    const size_t iniErrs = sb.Errors().size();
    sb.Ini("MMOServerConfig.zone2.ini", "Zone", "EnterCodeTtlSec", ZONE2_TTL_SEC);   // [T6] 덧칸(머리 주석 ⑩)
    Check(sb.Errors().size() == iniErrs, "준비 — 존 2 입장 번호 시한 " + S(ZONE2_TTL_SEC) + "초 ([T6] 덧칸 — 손넘김 뒤 안 들어감)");

    ServerSet set(sb);
    const int mon1 = sb.P().zoneMon, mon2 = sb.P().zone2Mon, worldMon = sb.P().worldMon;
    const bool up = set.Start(ACCOUNT, sb.P().accMon) && set.Start(CHARACTER, sb.P().chrMon) && set.Start(WORLD, worldMon) &&
                    set.Start(ZONE, mon1, 30000) &&
                    set.Start(ZONE, mon2, 30000, "--config MMOServerConfig.zone2.ini --log-dir logs/zone2", ZONE2);
    Check(up, "준비 — 서버 다섯 기동 (계정 · 캐릭터 · 월드 · 존 1 · 존 2)");
    if (!up)
        return Finish(sb, set);
    Check(WaitMetric(set, sb.P().chrMon, "mmo_zone_registered", 2, 15000), "전제 — 캐릭터 서버에 존 두 대 등록");
    Check(WaitMetric(set, worldMon, "mmo_world_zones", 2, 15000), "전제 — 월드 서버에 존 두 대");

    Db db;
    Client A("A"), B("B"), C("C"), E("E");
    g_clients = { &A, &B, &C, &E };
    const int64_t idD = TestCharacterId(TEST_NO, 2);
    E.id = TestCharacterId(TEST_NO, 1);
    E.name = u"FTSELF";
    const std::u16string nameD = u"FTDEL1";
    std::vector<int64_t> fullIds;
    std::vector<std::u16string> fullNames;
    for (int k = 0; k < FRIEND_MAX; ++k)
    {
        fullIds.push_back(TestCharacterId(TEST_NO, 100 + k));
        fullNames.push_back(Ascii16("FT0" + S(100 + k)));
    }

    const bool made = Make(A, sb) && Make(B, sb) && Make(C, sb);
    Check(made, "준비 — A · B · C 계정 로그인 · 캐릭터 만들기 " + A.note + B.note + C.note);
    if (!made)
        return Finish(sb, set);
    std::map<int64_t, std::string> names = { { A.id, "A" }, { B.id, "B" }, { C.id, "C" } };

    // ── 심기 — 소유 행(E · D · 꽉 참 대상 50) · E 캐릭터 행 · A · B · C 자리 ──
    {
        std::string err;
        std::string roster = "INSERT INTO character_roster (character_id,account_id,slot,name,look) VALUES (" + S(E.id) + ",0,NULL,'FTSELF',X'010000000000'),(" +
                             S(idD) + ",0,NULL,'FTDEL1',X'010000000000')";
        for (int k = 0; k < FRIEND_MAX; ++k)
            roster += ",(" + S(fullIds[k]) + ",0,NULL,'" + Utf8(fullNames[k]) + "',X'010000000000')";
        roster += " ON DUPLICATE KEY UPDATE name=VALUES(name),look=VALUES(look),deleted_at=NULL;\n";
        const bool seeded = db.Exec(GAME_DB,
            roster +
            "DELETE FROM inventory WHERE character_id=" + S(E.id) + ";\n"
            "DELETE FROM characters WHERE character_id=" + S(E.id) + ";\n"
            "INSERT INTO characters (character_id,x,y,map_id,level,exp,job,money) VALUES (" + S(E.id) + ",30,32,0,1,0,1,0);\n"
            "UPDATE characters SET map_id=0,x=30,y=30,owner_zone=1 WHERE character_id IN (" + S(A.id) + "," + S(B.id) + "," + S(C.id) + ");\n",
            &err);
        const int64_t rosterRows = DbInt(db, "SELECT COUNT(*) FROM character_roster WHERE character_id BETWEEN " + S(TestCharacterId(TEST_NO, 0)) + " AND " +
                                                 S(TestCharacterId(TEST_NO, 999)) + " AND deleted_at IS NULL;");
        Check(seeded && rosterRows == 2 + FRIEND_MAX, "준비 — 소유 행 " + S(rosterRows) + "줄 (기대 52 = E · D · 꽉 참 대상 50) · E 캐릭터 행 · A · B · C 마을 30,30 · 존 1 " + Tail(err, 300));

        // 지난 판의 친구 줄 — 구현 전엔 테이블이 없어 실패(칸으로 찍고 멈추지 않는다)
        const std::string lo = S(TestCharacterId(TEST_NO, 0)), hi = S(TestCharacterId(TEST_NO, 999));
        const std::string where = " WHERE character_id BETWEEN " + lo + " AND " + hi + " OR friend_id BETWEEN " + lo + " AND " + hi + ";";
        std::string err2;
        const bool cleared = db.Exec(GAME_DB, "DELETE FROM character_friend" + where, &err2);
        const int64_t left = DbInt(db, "SELECT COUNT(*) FROM character_friend" + where);
        Check(cleared && left == 0, "준비 — 지난 판의 친구 줄 지움 · 남은 줄 " + S(left) + " (기대 0 · -1 = 못 읽음 — 구현 전엔 character_friend 테이블이 없다) " + Tail(err2, 200));
    }

    // ── S1 A · B · C 존 1 입장 · E 개발용 입장 ──
    std::string why;
    const bool in = EnterFormal(A, sb, false, why) && EnterFormal(B, sb, false, why) && EnterFormal(C, sb, false, why) && EnterDev(E, sb.P().zone, why);
    Check(in, "준비 — A · B · C 존 1 입장 · E 개발용 입장 " + why);
    if (!in)
        return Finish(sb, set);
    {
        // 입장 목록 — 이번 판 줄을 지웠으니 넷 다 KNOWN · 0줄(설계 2-1 — 줄이 없고 월드가 붙어 있으면 KNOWN). 넷이 한 시한(5초)을 나눠 쓴다
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(WAIT_MS);
        std::string seen;
        bool all = true;
        for (Client* c : g_clients)
        {
            const int left = static_cast<int>(std::max<int64_t>(50, std::chrono::duration_cast<std::chrono::milliseconds>(until - std::chrono::steady_clock::now()).count()));
            const int at = WaitEv(*c, 0, IsList(), left);
            all = all && ListIs(*c, at, ST_KNOWN, {});
            seen += " " + c->tag + " " + c->Show(at);
        }
        Check(all, "전제 — 입장 목록 A · B · C · E 한 장씩 (기대 KNOWN · 0줄) —" + seen);
    }

    // ── S2 A 가 B 추가 ──
    {
        const size_t a2 = A.evs.size(), b2 = B.evs.size();
        const int r = Ask(A, FRIEND_ADD, B.name);
        if (r < 0)
        {
            g_deaf = true;
            std::printf("  (귀 막힘 — 첫 친구 추가 요청에 %d ms 동안 답 없음 · 뒤 기다림을 %d ms 로 줄인다)\n", WAIT_MS, DEAF_MS);
        }
        const bool added = UpdIs(A, r, CH_ADDED, B.id, B.name, 0);
        T(3, r >= 0 && A.evs[r].type == FRIEND_UPDATE && A.evs[r].ok && A.evs[r].change == CH_ADDED && A.evs[r].row.id == B.id && A.evs[r].row.name == B.name,
          "A 추가 답 ADDED — 번호 = B 의 캐릭터 번호 · 이름 = B 이름 — 온 것 " + A.Show(r) + " (기대 ADDED(" + Utf8(B.name) + "#" + S(B.id) + "))");
        Pump(A, QuietMs());
        Pump(B, 200);
        int onlineB = 0;
        for (size_t i = a2; i < A.evs.size(); ++i)
            onlineB += (A.evs[i].type == FRIEND_UPDATE && A.evs[i].ok && A.evs[i].row.id == B.id && A.evs[i].row.online == 1) ? 1 : 0;
        T(2, added && onlineB == 0 && B.evs.size() == b2,
          "A 가 B 를 추가해도 B 가 A 를 추가하기 전엔 B 접속 0 — ADDED " + A.Show(r) + " (기대 접속 0) · 뒤에 온 B 접속 1 줄 " + S(onlineB) +
              " · 그때 접속 중인 B 가 받은 친구 패킷 " + S(static_cast<int64_t>(B.evs.size() - b2)) + " (기대 0 · 0)");
        const int64_t ab = DbInt(db, "SELECT active FROM character_friend" + Pair(A.id, B.id));
        const int64_t bRows = DbInt(db, "SELECT COUNT(*) FROM character_friend WHERE character_id=" + S(B.id) + ";");
        T(3, ab == 1 && bRows == 0, "DB (A,B) active " + S(ab) + " · B 의 줄 " + S(bRows) + " (기대 1 · 0 — A 의 추가가 B 의 목록을 안 건드림 · -1 = 없음 · 못 읽음)");
    }

    // ── S3 A 가 C 추가 ──
    {
        const int r = Ask(A, FRIEND_ADD, C.name);
        T(3, UpdIs(A, r, CH_ADDED, C.id, C.name, 0), "A 가 C 추가 — ADDED(C, 접속 0) — 온 것 " + A.Show(r));
    }

    // ── S4 C 재접속 — C 는 A 를 추가한 적이 없다 ──
    {
        const size_t a4 = A.evs.size();
        const bool left = Leave(C, set, worldMon);
        const size_t c4 = C.evs.size();
        std::string w;
        const bool back = EnterFormal(C, sb, true, w);
        const int list = back ? WaitEv(C, c4, IsList(), AnsMs()) : -1;
        Pump(A, QuietMs());
        T(2, left && back && list >= 0 && A.evs.size() == a4,
          "C 재접속에 A 는 아무것도 못 받음 — C 의 입장 목록 " + C.Show(list) + "(관측 창의 끝) · A 가 받은 친구 패킷 " + S(static_cast<int64_t>(A.evs.size() - a4)) +
              " (기대 0)" + Pre(left && back, left ? w : "C 가 월드 장부에서 안 빠짐"));
    }

    // ── S5 B 가 A 추가 — 이제 서로 추가함 ──
    {
        const size_t a5 = A.evs.size(), b5 = B.evs.size();
        const int r = Ask(B, FRIEND_ADD, A.name);
        const int ref = WaitEv(B, b5, IsUpd(A.id, CH_REFRESH), NoteMs(NOTE_MS));
        T(3, UpdIs(B, r, CH_ADDED, A.id, A.name, 0) && ref > r && B.evs[ref].row.online == 1,
          "B 가 A 추가 — ADDED(A, 접속 0) 뒤 REFRESH(A, 접속 1) — 온 것 " + B.Show(r) + " → " + B.Show(ref));
        WaitNoteEv(A, a5, IsUpd(B.id, CH_REFRESH), NOTE_MS, "S5 B 가 A 추가 → A 의 REFRESH(B, 접속 1)");
        Pump(A, QuietMs());
        int refresh1 = 0;
        for (size_t i = a5; i < A.evs.size(); ++i)
            refresh1 += (IsUpd(B.id, CH_REFRESH)(A.evs[i]) && A.evs[i].row.online == 1) ? 1 : 0;
        const int online = CountUpd(A, a5, B.id, CH_ONLINE);
        T(2, refresh1 == 1 && online == 0 && A.evs.size() - a5 == 1,
          "B 가 A 를 추가하자 A 에 REFRESH(B, 접속 1) 한 장 · ONLINE 알림 0 — REFRESH(접속 1) " + S(refresh1) + " · ONLINE " + S(online) + " · A 가 받은 친구 패킷 " +
              S(static_cast<int64_t>(A.evs.size() - a5)) + " (기대 1 · 0 · 1) — " + Order(A, a5, B.id));
    }

    // ── S6 B 재접속(존 1) ──
    {
        const size_t a6 = A.evs.size(), c6 = C.evs.size();
        const bool left = Leave(B, set, worldMon);
        WaitNoteEv(A, a6, IsUpd(B.id, CH_OFFLINE), NOTE_MS, "S6 B 나감(존 1) → A 의 OFFLINE(B)");
        const size_t b6 = B.evs.size();
        std::string w;
        const bool back = EnterFormal(B, sb, true, w);
        const int known = back ? WaitEv(B, b6, IsList(ST_KNOWN), AnsMs()) : -1;
        WaitNoteEv(A, a6, IsUpd(B.id, CH_ONLINE), NOTE_MS, "S6 B 들어옴(존 1) → A 의 ONLINE(B)");
        Pump(A, QuietMs());
        Pump(C, 200);
        T(1, ListIs(B, known, ST_KNOWN, { { A.id, A.name, 1 } }), "B 재접속 목록 = {A} — KNOWN 목록 " + B.Show(known) + " (기대 A 접속 1)" + Pre(left && back, left ? w : "B 가 월드 장부에서 안 빠짐"));
        const int off = CountUpd(A, a6, B.id, CH_OFFLINE), on = CountUpd(A, a6, B.id, CH_ONLINE);
        const std::string order = Order(A, a6, B.id);
        T(5, left && back && off == 1 && on == 1 && order == "OFFLINE(0) ONLINE(1)" && C.evs.size() == c6,
          "B 재접속 — A 에 OFFLINE(B) " + S(off) + " · ONLINE(B) " + S(on) + " (기대 1 · 1 · 차례 OFFLINE → ONLINE: 온 것 " + order + ") · C 에 친구 패킷 " +
              S(static_cast<int64_t>(C.evs.size() - c6)) + " (기대 0)" + Pre(left && back, left ? w : "B 가 월드 장부에서 안 빠짐"));
    }

    // ── S7 A 재접속(존 1) — 실패해야 할 칸 ──
    {
        const size_t b7 = B.evs.size();
        const bool left = Leave(A, set, worldMon);
        WaitNoteEv(B, b7, IsUpd(A.id, CH_OFFLINE), NOTE_MS, "S7 A 나감(존 1) → B 의 OFFLINE(A)");
        const size_t a7 = A.evs.size();
        std::string w;
        const bool back = EnterFormal(A, sb, true, w);
        const int first = back ? WaitEv(A, a7, IsList(), AnsMs()) : -1;
        const int known = first >= 0 ? WaitEv(A, static_cast<size_t>(first) + 1, IsList(ST_KNOWN), AnsMs()) : -1;
        T(1, left && back && ListIs(A, first, ST_UNKNOWN, { { B.id, B.name, 0 }, { C.id, C.name, 0 } }) && ListIs(A, known, ST_KNOWN, { { B.id, B.name, 1 }, { C.id, C.name, 0 } }),
          "A 가 다시 들어온 뒤 목록 그대로 — 첫 목록 " + A.Show(first) + " (기대 UNKNOWN · B 접속 0 · C 접속 0 · 이름은 만들 때 이름 " + Utf8(B.name) + " · " +
              Utf8(C.name) + ") · 다음 목록 " + A.Show(known) + " (기대 KNOWN · B 접속 1 · C 접속 0)" + Pre(left && back, left ? w : "A 가 월드 장부에서 안 빠짐"));
        WaitNoteEv(B, b7, IsUpd(A.id, CH_ONLINE), NOTE_MS, "S7 A 들어옴(존 1) → B 의 ONLINE(A)");
        Pump(B, QuietMs());
        const int off = CountUpd(B, b7, A.id, CH_OFFLINE), on = CountUpd(B, b7, A.id, CH_ONLINE);
        const std::string order = Order(B, b7, A.id);
        T(5, left && back && off == 1 && on == 1 && order == "OFFLINE(0) ONLINE(1)",
          "A 재접속 — B 에 OFFLINE(A) " + S(off) + " · ONLINE(A) " + S(on) + " (기대 1 · 1 · 차례 OFFLINE → ONLINE: 온 것 " + order + ")" +
              Pre(left && back, left ? w : "A 가 월드 장부에서 안 빠짐"));
    }

    // ── S8 B 채널 이동 존 1 → 존 2 ──
    bool bOnZone2 = false;
    {
        const size_t a8 = A.evs.size();
        Pump(B, 30);
        MSG_C2S_CHANNEL_MOVE_REQ req{};
        req.visibleNo = TO_ZONE2;
        B.bot.Send(req);
        const auto mv = B.bot.WaitFor<MSG_S2C_CHANNEL_MOVE>(MOVE_WAIT_MS);
        Pump(B, 4000, [&] { return B.bot.Closed(); });   // 존 1 이 옛 연결을 닫는다 — 그 사이 온 친구 패킷도 기록에
        const bool closed = B.bot.Closed();
        const bool moved = mv && closed && PortOf(mv->wsAddr) == sb.P().zone2 && B.bot.Connect(PortOf(mv->wsAddr)) && B.bot.EnterTicket(mv->enterCode) &&
                           B.bot.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS).has_value();
        bOnZone2 = moved;
        Check(moved, std::string("전제 — B 를 존 2 로 옮김 (이동 답 ") + (mv ? std::string(mv->wsAddr) : "안 옴") + " · 존 1 이 옛 연결을 닫음 " + (closed ? "예" : "아니오") + ")");
        const size_t bz = B.evs.size();
        const int first = moved ? WaitEv(B, bz, IsList(), AnsMs()) : -1;
        const int known = moved ? WaitEv(B, bz, IsList(ST_KNOWN), AnsMs()) : -1;
        T(1, ListIs(B, first, ST_UNKNOWN, { { A.id, A.name, 0 } }) && ListIs(B, known, ST_KNOWN, { { A.id, A.name, 1 } }),
          "채널 이동 뒤 존 2 첫 목록 = {A} — " + B.Show(first) + " (기대 UNKNOWN · A 접속 0 — 설계 2-1) · KNOWN 목록 " + B.Show(known) + " (기대 A 접속 1)" +
              Pre(moved, "B 가 존 2 로 못 옮김"));
        Pump(A, QuietMs());   // B 의 존 2 입장 뒤 1.5초 더
        const int on = CountUpd(A, a8, B.id, CH_ONLINE), off = CountUpd(A, a8, B.id, CH_OFFLINE);
        int refresh = 0, refresh0 = 0;
        for (size_t i = a8; i < A.evs.size(); ++i)
            if (IsUpd(B.id, CH_REFRESH)(A.evs[i]))
            {
                ++refresh;
                refresh0 += A.evs[i].row.online != 1 ? 1 : 0;
            }
        T(6, moved && known >= 0 && on == 0 && off == 0 && refresh0 == 0,
          "B 채널 이동 동안 A 의 ONLINE · OFFLINE 수 그대로 — ONLINE(B) " + S(on) + " · OFFLINE(B) " + S(off) + " (기대 0 · 0) · REFRESH(B) " + S(refresh) +
              "장 중 접속 0 " + S(refresh0) + " (기대 0) · 관측 창 = B 의 존 2 KNOWN 목록 " + (known >= 0 ? "도착" : "안 옴") + " 뒤 1.5초" + Pre(moved, "B 가 존 2 로 못 옮김"));
        const double expired = set.Metric(worldMon, "mmo_world_friend_moving_expired_total{result=\"offline\"}");
        const double moving = set.Metric(worldMon, "mmo_world_friend_moving");
        T(6, expired == 0 && moving == 0, "월드 moving_expired{offline} " + I(expired) + " · moving 게이지 " + I(moving) + " (기대 0 · 0 · -1 = 못 읽음)");
    }

    // ── S9 B(존 2) 끊음 ──
    {
        const size_t a9 = A.evs.size();
        Pump(B, 30);
        const double before = set.Metric(worldMon, "mmo_world_online");
        const auto t9 = std::chrono::steady_clock::now();
        B.bot.Close();
        const int off = WaitNoteEv(A, a9, IsUpd(B.id, CH_OFFLINE), NOTE_MS, "S9 B 나감(존 2) → A(존 1) 의 OFFLINE(B)");
        const int64_t ms = off >= 0 ? Since(t9) : -1;
        const bool gate = before > 0 && WaitMetric(set, worldMon, "mmo_world_online", before - 1, GATE_MS);
        Pump(A, QuietMs(1000));
        const int n = CountUpd(A, a9, B.id, CH_OFFLINE);
        T(4, bOnZone2 && gate && off >= 0 && ms <= NOTE_MS && n == 1,
          "존 2 의 B 가 나가면 존 1 의 A 에 OFFLINE(B) 딱 한 장 — " + S(n) + "장 · 끊은 뒤 " + S(ms) + " ms (기대 1 · 2초 안 — 미루지 않음)" +
              Pre(bOnZone2 && gate, bOnZone2 ? "B 가 월드 장부에서 안 빠짐" : "B 가 존 2 로 못 옮김"));
    }

    // ── S9b [T6] 덧칸 — B 를 존 1 에 다시 넣고, 존 2 로 손넘김만 받은 뒤 새 존에 안 들어감(손님 강제 종료 등 · 머리 주석 ⑩) ──
    //   월드는 「옮겨 가는 중」 시한(손넘김 답의 ttlSec = 존 2 EnterCodeTtlSec = ZONE2_TTL_SEC)까지 나감 알림을 미루고, 시한에 접속 장부에 없으면
    //   작별한다(설계 2-5 셋째 경우). 월드 주기가 시한을 안 보면(FriendRelay Tick) A 에게 B 가 영영 접속 1 로 남는다.
    //   S8 뒤에 두는 까닭: S8 의 [T6] 칸이 moving_expired{offline} 0 을 본다
    {
        const bool saved = WaitNoLeaveSave(set, mon2);
        std::string err;
        const bool seeded = db.Exec(GAME_DB, "UPDATE characters SET owner_zone=1 WHERE character_id=" + S(B.id) + ";", &err);
        const size_t a9 = A.evs.size(), b9 = B.evs.size();
        std::string w, addr;
        const bool back = saved && seeded && EnterFormal(B, sb, true, w, &addr);
        const bool onZone1 = back && PortOf(addr) == sb.P().zone;
        const int known = back ? WaitEv(B, b9, IsList(ST_KNOWN), AnsMs()) : -1;
        const int on = back ? WaitNoteEv(A, a9, IsUpd(B.id, CH_ONLINE), NOTE_MS, "S9b B 들어옴(존 1) → A 의 ONLINE(B)") : -1;
        Pump(A, QuietMs(500));
        Check(onZone1 && known >= 0 && on >= 0,
              "전제 — [T6] 덧칸: 존 2 퇴장 저장 끝 · B 를 owner_zone=1 로 심고 고르면 존 1 주소 " + addr + " (기대 포트 " + S(sb.P().zone) + ") · B 의 KNOWN 목록 " +
                  B.Show(known) + " · A 에 ONLINE(B) " + (on >= 0 ? "옴" : "안 옴") + " " + w + Tail(err, 200));

        const char* const EXPIRED = "mmo_world_friend_moving_expired_total{result=\"offline\"}";
        const double exp0 = set.Metric(worldMon, EXPIRED);
        Pump(B, 30);
        Pump(A, 30);
        const size_t am = A.evs.size();
        std::optional<MSG_S2C_CHANNEL_MOVE> mv;
        const auto tMove = std::chrono::steady_clock::now();
        if (onZone1)
        {
            MSG_C2S_CHANNEL_MOVE_REQ req{};
            req.visibleNo = TO_ZONE2;
            B.bot.Send(req);
            mv = B.bot.WaitFor<MSG_S2C_CHANNEL_MOVE>(MOVE_WAIT_MS);
            Pump(B, 4000, [&] { return B.bot.Closed(); });   // 존 1 이 옛 연결을 닫는다 — 새 존(존 2)에는 붙지 않는다
        }
        const bool handed = mv && B.bot.Closed() && PortOf(mv->wsAddr) == sb.P().zone2;
        const int ttlMs = ZONE2_TTL_SEC * 1000;
        const int off = handed ? WaitNoteEv(A, am, IsUpd(B.id, CH_OFFLINE), ttlMs + NOTE_MS, "S9b 손넘김 뒤 안 들어감 → 시한 뒤 A 의 OFFLINE(B)") : -1;
        const int64_t ms = off >= 0 ? Since(tMove) : -1;
        Pump(A, QuietMs());
        const int n = CountUpd(A, am, B.id, CH_OFFLINE);
        if (exp0 >= 0)
            WaitMetric(set, worldMon, EXPIRED, exp0 + 1, g_deaf ? DEAF_MS : GATE_MS);
        const double exp1 = set.Metric(worldMon, EXPIRED);
        const double moving = set.Metric(worldMon, "mmo_world_friend_moving");
        T(6, handed && off >= 0 && ms >= ttlMs - TTL_SLACK_MS && n == 1 && exp0 >= 0 && exp1 == exp0 + 1 && moving == 0,
          "덧칸 — 손넘김 받은 뒤 새 존에 안 들어감 → 시한 뒤 A 에 OFFLINE(B) 딱 한 장 · 월드 moving_expired{offline} +1 — OFFLINE(B) " + S(n) + "장 (기대 1) · 이동 요청부터 " +
              S(ms) + " ms (기대 ≥ " + S(ttlMs - TTL_SLACK_MS) + " — 시한 " + S(ZONE2_TTL_SEC) + "초 전엔 안 옴 · -1 = 안 옴) · moving_expired{offline} " + I(exp0) + " → " +
              I(exp1) + " (기대 +1 · -1 = 못 읽음) · moving 게이지 " + I(moving) + " (기대 0)" +
              Pre(handed, std::string("B 가 손넘김을 못 받음 (이동 답 ") + (mv ? std::string(mv->wsAddr) : "안 옴") + " · 존 1 이 옛 연결을 닫음 " + (B.bot.Closed() ? "예" : "아니오") + ")"));
        Check(WaitNoLeaveSave(set, mon1), "전제 — [T6] 덧칸 뒤 존 1 손넘김 저장 끝 (S10 의 owner_zone=2 를 덮지 않게)");
    }

    // ── S10 B 를 owner_zone=2 로 심고 다시 입장 — 존 2 로 들어온다 ──
    {
        const bool saved = WaitNoLeaveSave(set, mon2);
        std::string err;
        const bool seeded = db.Exec(GAME_DB, "UPDATE characters SET owner_zone=2 WHERE character_id=" + S(B.id) + ";", &err);
        const size_t a10 = A.evs.size(), b10 = B.evs.size();
        std::string w, addr;
        const bool back = EnterFormal(B, sb, true, w, &addr);
        const bool onZone2 = back && PortOf(addr) == sb.P().zone2;
        bOnZone2 = onZone2;
        Check(saved && seeded && onZone2, "전제 — 존 2 퇴장 저장 끝 · B 를 owner_zone=2 로 심고 고르면 존 2 주소 " + addr + " (기대 포트 " + S(sb.P().zone2) + ") " + w + Tail(err, 200));
        const int known = back ? WaitEv(B, b10, IsList(ST_KNOWN), AnsMs()) : -1;
        WaitNoteEv(A, a10, IsUpd(B.id, CH_ONLINE), NOTE_MS, "S10 B 들어옴(존 2) → A(존 1) 의 ONLINE(B)");
        Pump(A, QuietMs());
        const int on = CountUpd(A, a10, B.id, CH_ONLINE);
        T(4, onZone2 && on == 1 && ListIs(B, known, ST_KNOWN, { { A.id, A.name, 1 } }),
          "B 가 존 2 로 들어오면 존 1 의 A 에 ONLINE(B) 딱 한 장 · B 의 KNOWN 목록 A 접속 1 — ONLINE(B) " + S(on) + "장 (기대 1) · " + B.Show(known) +
              Pre(onZone2, "B 가 존 2 로 못 들어옴"));
    }

    // ── S11 A 가 C 삭제 → B(존 2) 가 A 삭제 → B 가 A 다시 추가 ──
    {
        const size_t c11 = C.evs.size();
        const int r = Ask(A, FRIEND_REMOVE, C.name);
        const int64_t ac = DbInt(db, "SELECT active FROM character_friend" + Pair(A.id, C.id));
        const int64_t ab = DbInt(db, "SELECT active FROM character_friend" + Pair(A.id, B.id));
        const int64_t cRows = DbInt(db, "SELECT COUNT(*) FROM character_friend WHERE character_id=" + S(C.id) + ";");
        Pump(C, 200);
        T(3, UpdIs(A, r, CH_REMOVED, C.id, C.name, 0) && ac == 0 && ab == 1 && cRows == 0 && C.evs.size() == c11,
          "A 가 C 삭제 — REMOVED(C) " + A.Show(r) + " · DB (A,C) active " + S(ac) + " · (A,B) " + S(ab) + " 그대로 · C 의 줄 " + S(cRows) +
              " (기대 0 · 1 · 0) · C 가 받은 친구 패킷 " + S(static_cast<int64_t>(C.evs.size() - c11)) + " (기대 0)");
    }
    {
        const size_t a11 = A.evs.size();
        const std::string rmOk = "mmo_friend_results_total{op=\"remove\",result=\"ok\"}";
        const double z2Before = set.Metric(mon2, rmOk);
        const int r = Ask(B, FRIEND_REMOVE, A.name);
        const int ref = WaitNoteEv(A, a11, IsUpd(B.id, CH_REFRESH), NOTE_MS, "S11 B(존 2) 가 A 삭제 → A(존 1) 의 REFRESH(B, 접속 0)");
        Pump(A, QuietMs());
        const double z2After = set.Metric(mon2, rmOk);
        const int off = CountUpd(A, a11, B.id, CH_OFFLINE), refreshes = CountUpd(A, a11, B.id, CH_REFRESH);
        const bool refresh0 = ref >= 0 && A.evs[ref].row.online == 0;
        const bool removed = r >= 0 && B.evs[r].type == FRIEND_UPDATE && B.evs[r].ok && B.evs[r].change == CH_REMOVED && B.evs[r].row.id == A.id && B.evs[r].row.name == A.name;
        T(2, removed && refresh0 && refreshes == 1 && off == 0,
          "B 가 A 를 지우자 A 에 REFRESH(B, 접속 0) · OFFLINE 알림 0 (다른 존에서) — B 의 답 " + B.Show(r) + " · A 가 받은 것 " + Order(A, a11, B.id) +
              " (기대 REFRESH(0) 한 장)" + Pre(bOnZone2, "B 가 존 2 에 없음"));
        T(4, bOnZone2 && z2Before >= 0 && z2After == z2Before + 1 && refresh0,
          "존 2 의 B 가 지운 것이 존 1 의 A 에 닿음 — 존 2 지표 results{remove,ok} " + I(z2Before) + " → " + I(z2After) + " (기대 +1) · 존 1 의 A 에 " + A.Show(ref) +
              " (기대 REFRESH(B 접속 0))" + Pre(bOnZone2, "B 가 존 2 에 없음"));
    }
    {
        const size_t a11 = A.evs.size(), b11 = B.evs.size();
        const int r = Ask(B, FRIEND_ADD, A.name);
        const int refB = WaitEv(B, b11, IsUpd(A.id, CH_REFRESH), NoteMs(NOTE_MS));
        const int ref = WaitNoteEv(A, a11, IsUpd(B.id, CH_REFRESH), NOTE_MS, "S11 B(존 2) 가 A 다시 추가 → A(존 1) 의 REFRESH(B, 접속 1)");
        Pump(A, QuietMs());
        const int64_t rows = DbInt(db, "SELECT COUNT(*) FROM character_friend" + Pair(B.id, A.id));
        const int64_t active = DbInt(db, "SELECT active FROM character_friend" + Pair(B.id, A.id));
        T(12, UpdIs(B, r, CH_ADDED, A.id, A.name, 0) && rows == 1 && active == 1 && ref >= 0 && A.evs[ref].row.online == 1 && CountUpd(A, a11, B.id, CH_REFRESH) == 1,
          "B 가 A 다시 추가 — " + B.Show(r) + " 뒤 " + B.Show(refB) + " · DB (B,A) 줄 수 " + S(rows) + " · active " + S(active) + " (기대 1 · 1) · A 에 " + A.Show(ref) +
              " (기대 REFRESH(B 접속 1) 한 장 — 받은 것 " + Order(A, a11, B.id) + ")");
    }

    // ── S12 거절들 ──
    {
        const std::string aRowsSql = "SELECT GROUP_CONCAT(CONCAT(friend_id,':',active) ORDER BY friend_id) FROM character_friend WHERE character_id=" + S(A.id) + ";";
        const std::string want = B.id < C.id ? S(B.id) + ":1," + S(C.id) + ":0" : S(C.id) + ":0," + S(B.id) + ":1";
        const std::string db0 = DbText(db, aRowsSql);
        const size_t a12 = A.evs.size();
        struct Case
        {
            std::string what;
            uint16_t type;
            std::u16string name;
            int want;
        };
        const std::vector<Case> cases = {
            { "없는 이름 추가", FRIEND_ADD, u"없는친구", FR_NOT_FOUND },
            { "자기 이름 추가", FRIEND_ADD, A.name, FR_SELF },
            { "이미 친구인 B 추가", FRIEND_ADD, B.name, FR_ALREADY },
            { "목록에 없는 C 삭제(S11 에서 지움)", FRIEND_REMOVE, C.name, FR_NOT_FRIEND },
            { "공백 든 이름 추가", FRIEND_ADD, u"a b", FR_BAD_NAME },
            { "빈 이름 추가", FRIEND_ADD, u"", FR_BAD_NAME },
            { "빈 이름 삭제", FRIEND_REMOVE, u"", FR_BAD_NAME },
        };
        int answered = 0;
        for (const Case& k : cases)
        {
            const int r = Ask(A, k.type, k.name);
            answered += r >= 0 ? 1 : 0;
            T(7, FailIs(A, r, k.want, k.name),
              "A " + k.what + " 「" + Utf8(k.name) + "」 → " + FailName(k.want) + "(" + S(k.want) + ") · 돌아온 이름 그대로 — 온 것 " + A.Show(r));
        }
        {
            // 두 요청을 한 번의 send 로 — 둘째는 첫째의 DB 답 전에 처리된다(머리 주석 ③)
            const size_t from = A.evs.size();
            const std::string two = ReqBytes(FRIEND_ADD, u"없는친") + ReqBytes(FRIEND_ADD, u"없는구");
            g_addSent += 2;
            Beat();
            A.bot.SendRaw(two.data(), two.size());
            Pump(A, AnsMs(), [&] { return CountAnswers(A, from) >= 2; });
            int first = -1, second = -1;
            for (size_t i = from; i < A.evs.size(); ++i)
            {
                if (A.evs[i].type != FRIEND_FAIL)
                    continue;
                if (A.evs[i].name == u"없는친" && first < 0) first = static_cast<int>(i);
                if (A.evs[i].name == u"없는구" && second < 0) second = static_cast<int>(i);
            }
            const int got = CountAnswers(A, from);
            answered += got;
            T(7, FailIs(A, second, FR_BUSY, u"없는구") && FailIs(A, first, FR_NOT_FOUND, u"없는친") && got == 2,
              "「없는친」 · 「없는구」 를 한 번의 send 로 붙여 보냄 → 둘째 BUSY(7) · 첫째 NOT_FOUND(1) — 둘째 " + A.Show(second) + " · 첫째 " + A.Show(first) + " · 답 " +
                  S(got) + "장 (기대 2)");
        }
        const int r = Ask(E, FRIEND_ADD, u"ftself");
        T(7, FailIs(E, r, FR_SELF, u"ftself"), "E 대소문자만 다른 내 이름 「ftself」 → SELF(2) · 돌아온 이름 그대로 — 온 것 " + E.Show(r));
        Pump(A, QuietMs());
        const std::string db1 = DbText(db, aRowsSql);
        const int64_t eRows = DbInt(db, "SELECT COUNT(*) FROM character_friend WHERE character_id=" + S(E.id) + ";");
        const int updates = CountType(A, a12, FRIEND_UPDATE);
        const int wantAnswers = static_cast<int>(cases.size()) + 2;
        T(7, db0 == want && db1 == want && updates == 0 && answered == wantAnswers && eRows == 0,
          "거절 뒤 A 의 DB 줄 그대로 · 거절마다 UPDATE 0 장 — DB 앞 「" + db0 + "」 뒤 「" + db1 + "」 (기대 「" + want + "」) · 받은 UPDATE " + S(updates) +
              " (기대 0) · 받은 거절 " + S(answered) + "/" + S(wantAnswers) + " · E 의 줄 " + S(eRows) + " (기대 0)");
    }

    // ── S13 지운 캐릭터 ──
    {
        const int r = Ask(E, FRIEND_ADD, nameD);
        T(13, UpdIs(E, r, CH_ADDED, idD, nameD, 0), "E 가 FTDEL1 추가 → ADDED(D, 접속 0) — 온 것 " + E.Show(r));
        std::string err;
        const bool del = db.Exec(GAME_DB, "UPDATE character_roster SET deleted_at=NOW(3) WHERE character_id=" + S(idD) + ";", &err);
        const bool left = Leave(E, set, worldMon) && WaitNoLeaveSave(set, mon1);
        const size_t e13 = E.evs.size();
        std::string w;
        const bool back = EnterDev(E, sb.P().zone, w);
        const int first = back ? WaitEv(E, e13, IsList(), AnsMs()) : -1;
        T(13, del && left && back && ListIs(E, first, -1, {}),
          "E 재접속 목록에 D 없음 — 첫 목록 " + E.Show(first) + " (기대 0줄 — D 의 소유 행 deleted_at 이 찼다)" +
              Pre(del && left && back, !del ? "deleted_at 못 심음 " + Tail(err, 200) : !left ? "E 가 월드 장부에서 안 빠짐" : w));
        const int r2 = Ask(E, FRIEND_ADD, nameD);
        T(13, FailIs(E, r2, FR_NOT_FOUND, nameD), "E 가 FTDEL1 추가 → NOT_FOUND(1) — 온 것 " + E.Show(r2));
    }

    // ── S14 꽉 참 ──
    {
        int added = 0;
        std::string firstBad;
        for (int k = 0; k < FRIEND_MAX; ++k)
        {
            const int r = Ask(E, FRIEND_ADD, fullNames[k]);
            if (UpdIs(E, r, CH_ADDED, fullIds[k], fullNames[k], 0))
                ++added;
            else if (firstBad.empty())
                firstBad = " · 처음 틀린 것 " + Utf8(fullNames[k]) + " → " + E.Show(r);
        }
        T(8, added == FRIEND_MAX, "E 가 FT0100~FT0149 를 하나씩(답을 받은 뒤 다음) 추가 → ADDED " + S(added) + "/50" + firstBad);
        const int full = Ask(E, FRIEND_ADD, A.name);
        T(8, FailIs(E, full, FR_FULL, A.name), "51번째(A 이름) → FULL(4) · 돌아온 이름 그대로 — 온 것 " + E.Show(full));
        const int64_t ea = DbInt(db, "SELECT COUNT(*) FROM character_friend" + Pair(E.id, A.id));
        const int64_t active = DbInt(db, "SELECT COUNT(*) FROM character_friend WHERE character_id=" + S(E.id) + " AND active=1;");
        T(8, ea == 0 && active == FRIEND_MAX + 1, "FULL 뒤 DB 에 (E, A) 줄 " + S(ea) + " (기대 0) · E 의 active 줄 " + S(active) + " (기대 51 = 50 + 지운 D 1)");

        const bool left = Leave(E, set, worldMon) && WaitNoLeaveSave(set, mon1);
        const size_t e14 = E.evs.size();
        std::string w;
        const bool back = EnterDev(E, sb.P().zone, w);
        const int first = back ? WaitEv(E, e14, IsList(), AnsMs()) : -1;
        bool namesOk = false;
        size_t bytes = 0, rows = 0;
        if (first >= 0)
        {
            const Ev& e = E.evs[first];
            bytes = e.bytes;
            rows = e.rows.size();
            std::vector<Want> want;
            for (int k = 0; k < FRIEND_MAX; ++k)
                want.push_back({ fullIds[k], fullNames[k], 0 });
            namesOk = e.ok && RowsAre(e.rows, want);
        }
        T(1, left && back && first >= 0 && bytes == LIST_FULL_BYTES && rows == FRIEND_MAX && namesOk,
          "E 50명 목록 재접속 — 첫 목록 한 장 " + S(static_cast<int64_t>(rows)) + "줄 · " + S(static_cast<int64_t>(bytes)) + "B (기대 50줄 · 1,056B) · 번호 · 이름 FT0100~FT0149 · 접속 0 " +
              (namesOk ? "맞음" : "다름") + " — " + E.Show(first) + Pre(left && back, left ? w : "E 가 월드 장부에서 안 빠짐"));
    }

    // ── S15 짧은 요청 ──
    for (const uint16_t type : { FRIEND_ADD, FRIEND_REMOVE })
    {
        const bool add = type == FRIEND_ADD;
        const double e0 = set.MetricSum(mon1, "mmo_packet_errors_total");
        const size_t from = A.evs.size();
        const std::string shortReq = ReqBytes(type, u"없는친구", REQ_BYTES - 1);
        Beat();
        A.bot.SendRaw(shortReq.data(), shortReq.size());
        Pump(A, QuietMs());
        const double e1 = set.MetricSum(mon1, "mmo_packet_errors_total");
        const size_t gotShort = A.evs.size() - from;
        const size_t from2 = A.evs.size();
        const int r = Ask(A, type, u"없는친구");
        Pump(A, QuietMs());
        const size_t gotFull = A.evs.size() - from2;
        const int want = add ? FR_NOT_FOUND : FR_NOT_FRIEND;
        T(10, gotShort == 0 && e0 >= 0 && e1 == e0 + 1 && gotFull == 1 && FailIs(A, r, want, u"없는친구"),
          std::string("1바이트 짧은 ") + (add ? "추가" : "삭제") + " 요청 → 답 " + S(static_cast<int64_t>(gotShort)) + " (기대 0) · 존 오류 " + I(e0) + " → " + I(e1) +
              " (기대 +1) · 바로 뒤 온전한 요청엔 답 " + S(static_cast<int64_t>(gotFull)) + " (기대 1 · " + FailName(want) + ") " + A.Show(r));
    }

    // ── S16 지표 대조(월드를 끄기 전 · 존 둘 합) ──
    {
        const int addSent = g_addSent, removeSent = g_removeSent;
        const char* const modes[] = { "login", "resync", "add", "remove", "moving" };
        Snap s;
        const auto take = [&] { s = Snap{ set.Read(mon1), set.Read(mon2), set.Read(worldMon) }; };
        const auto reqAdd = [&] { return Z(s, "mmo_friend_requests_total{op=\"add\"}"); };
        const auto reqRemove = [&] { return Z(s, "mmo_friend_requests_total{op=\"remove\"}"); };
        const auto resAdd = [&] { return ZPrefix(s, "mmo_friend_results_total{op=\"add\","); };
        const auto resRemove = [&] { return ZPrefix(s, "mmo_friend_results_total{op=\"remove\","); };
        const auto watchOk = [&](std::string& note) {
            bool ok = true;
            for (const char* m : modes)
            {
                const double z = Z(s, std::string("mmo_friend_watch_sent_total{mode=\"") + m + "\"}");
                const double w = Val(s.w, std::string("mmo_world_friend_watch_received_total{mode=\"") + m + "\"}");
                ok = ok && z >= 0 && z == w;
                note += std::string(" ") + m + " " + I(z) + "=" + I(w);
            }
            return ok;
        };
        const auto statusSent = [&] { return Val(s.w, "mmo_world_friend_status_sent_total"); };
        const auto statusRecv = [&] { return Z(s, "mmo_friend_world_recv_total{kind=\"status\"}"); };
        const auto noticeSent = [&] { return NameSum(s.w, "mmo_world_friend_notice_sent_total"); };
        const auto noticeRecv = [&] { return Z(s, "mmo_friend_world_recv_total{kind=\"notice\"}"); };
        const auto noticeApplied = [&] { return ZName(s, "mmo_friend_notice_applied_total"); };
        const auto noticeGone = [&] { return Z(s, "mmo_friend_world_gone_total{kind=\"notice\"}"); };
        const auto noticeIgnored = [&] { return Z(s, "mmo_friend_notice_ignored_total"); };
        const auto upd = [&](const char* c) { return Z(s, std::string("mmo_friend_update_sent_total{change=\"") + c + "\"}"); };
        const auto applied = [&](const char* c) { return Z(s, std::string("mmo_friend_notice_applied_total{change=\"") + c + "\"}"); };
        const auto sendFailed = [&] { return Val(s.w, "mmo_world_friend_send_failed_total"); };
        const auto noticeOk = [&] {
            const double sum = noticeApplied() + noticeGone() + noticeIgnored();
            return noticeSent() >= 0 && noticeSent() == noticeRecv() && noticeApplied() >= 0 && noticeGone() >= 0 && noticeIgnored() >= 0 && noticeRecv() == sum;
        };
        const auto allOk = [&] {
            std::string n;
            return reqAdd() >= 0 && reqAdd() == resAdd() && reqRemove() >= 0 && reqRemove() == resRemove() && watchOk(n) && statusSent() >= 0 &&
                   statusSent() == statusRecv() && noticeOk() && upd("online") >= 0 && upd("online") == applied("online") && upd("offline") >= 0 &&
                   upd("offline") == applied("offline") && sendFailed() == 0;
        };
        // 조용해진 뒤 — 세 서버를 차례로 읽는 사이에 길 위에 남은 것이 없게 맞을 때까지 3초 다시 읽는다
        TestHelp::WaitUntil([&] {
            take();
            if (allOk())
                return true;
            ::Sleep(200);
            return false;
        }, 3000);
        T(11, reqAdd() >= 0 && reqAdd() == resAdd(), "존 requests{add} " + I(reqAdd()) + " = Σ results{add,*} " + I(resAdd()) + " (존 둘 합 · -1 = 못 읽음)");
        T(11, reqRemove() >= 0 && reqRemove() == resRemove(), "존 requests{remove} " + I(reqRemove()) + " = Σ results{remove,*} " + I(resRemove()));
        std::string wn;
        const bool wok = watchOk(wn);
        T(11, wok, "존 watch_sent{mode} = 월드 watch_received{mode} —" + wn);
        T(11, statusSent() >= 0 && statusSent() == statusRecv(), "월드 status_sent " + I(statusSent()) + " = 존 world_recv{status} " + I(statusRecv()));
        T(11, noticeOk(), "월드 Σnotice_sent " + I(noticeSent()) + " = 존 world_recv{notice} " + I(noticeRecv()) + " = Σnotice_applied " + I(noticeApplied()) +
                              " + world_gone{notice} " + I(noticeGone()) + " + notice_ignored " + I(noticeIgnored()));
        T(11, upd("online") >= 0 && upd("online") == applied("online") && upd("offline") >= 0 && upd("offline") == applied("offline"),
          "존 update_sent{online} " + I(upd("online")) + " = notice_applied{online} " + I(applied("online")) + " · offline " + I(upd("offline")) + " = " + I(applied("offline")) +
              " (들어옴 · 나감 알림은 NOTICE 에서만 나온다)");
        T(11, sendFailed() == 0, "월드 send_failed " + I(sendFailed()) + " (기대 0)");
        T(11, addSent > 0 && reqAdd() == addSent && reqRemove() == removeSent,
          "지나간 양 — 존 requests{add} " + I(reqAdd()) + " = 시험이 보낸 온전한 추가 " + S(addSent) + " (> 0) · requests{remove} " + I(reqRemove()) + " = 보낸 삭제 " + S(removeSent));
    }

    // ── S17 월드 끄고 다시 켬 ──
    {
        const size_t a17 = A.evs.size(), b17 = B.evs.size();
        Pump(C, 30);
        const size_t c17 = C.evs.size();   // [T9] 덧칸 — 월드를 내리기 전 C 의 기록 자리
        const bool killed = set.Kill(WORLD);
        const bool down = killed && WaitMetric(set, mon1, "mmo_link_up{peer=\"world\"}", 0, 8000) && WaitMetric(set, mon2, "mmo_link_up{peer=\"world\"}", 0, 8000);
        Check(down, "전제 — 월드 서버를 내리면 존 1 · 존 2 의 연결 표시 0");
        const int ua = WaitEv(A, a17, IsList(ST_UNKNOWN), NoteMs(WAIT_MS));
        const int ub = WaitEv(B, b17, IsList(ST_UNKNOWN), NoteMs(WAIT_MS));
        Pump(A, QuietMs(500));
        Pump(B, QuietMs(500));
        const int la = CountType(A, a17, FRIEND_LIST), lb = CountType(B, b17, FRIEND_LIST);
        T(9, la == 1 && lb == 1 && ListIs(A, ua, ST_UNKNOWN, { { B.id, B.name, 0 } }) && ListIs(B, ub, ST_UNKNOWN, { { A.id, A.name, 0 } }),
          "월드를 죽이면 A(존 1) · B(존 2) 가 LIST(UNKNOWN) 한 장씩 · 줄 접속 전부 0 — A 목록 " + S(la) + "장 " + A.Show(ua) + " · B 목록 " + S(lb) + "장 " + B.Show(ub) +
              Pre(down && bOnZone2, !down ? "월드가 안 내려감" : "B 가 존 2 에 없음"));
        const int r = Ask(A, FRIEND_ADD, C.name);
        const int64_t ac = DbInt(db, "SELECT active FROM character_friend" + Pair(A.id, C.id));
        T(9, UpdIs(A, r, CH_ADDED, C.id, C.name, 0) && ac == 1, "월드 없이 A 가 C 추가 → ADDED " + A.Show(r) + " · DB (A,C) active " + S(ac) + " (기대 1)");

        // [T9] 덧칸(머리 주석 ⑦ — 12-16 되돌림 ①: 임시 시험 FriendZeroScratch 의 관측을 옮김) — 친구 0명인 사람과 월드 끊김
        //   X = C (처음부터 친구 0명 · 월드가 있을 때 들어와 KNOWN 0줄을 받았다). 월드 없이 FT0147(접속 안 함)을 첫 친구로 추가한다 — A 는 안 넣는다(넣으면 [T2] 끝 칸이 깨진다)
        //   Y = FT0148 · Z = FT0149 — 꽉 참 대상의 소유 행을 빌려 존 1 에 개발용 입장(대역 21 에 소유 행을 더하면 준비의 「소유 행 52줄」 칸이 다음 판부터 깨진다).
        //   Y 의 친구 줄 (Y,Z) 를 심고 둘 다 월드 없이 들어온 뒤 Y 가 Z 를 지운다 — 둘 다 줄 0 으로 UNKNOWN 을 들고 월드를 기다린다
        Client Y("Y"), Z("Z");
        Y.id = fullIds[48];
        Y.name = fullNames[48];
        Z.id = fullIds[49];
        Z.name = fullNames[49];
        const int64_t xId = fullIds[47];
        const std::u16string xName = fullNames[47];
        Pump(C, 30);
        const int cDown = CountType(C, c17, FRIEND_LIST);   // 줄이 없으면 월드가 내려가도 목록이 안 온다(설계 2-6)
        const size_t c17a = C.evs.size();
        const int cr = down ? Ask(C, FRIEND_ADD, xName) : -1;
        const int cu = cr >= 0 ? WaitEv(C, c17a, IsList(), AnsMs()) : -1;
        Pump(C, QuietMs(500));
        const int cLists = CountType(C, c17a, FRIEND_LIST);
        T(9, cDown == 0 && UpdIs(C, cr, CH_ADDED, xId, xName, 0) && cu > cr && cLists == 1 && ListIs(C, cu, ST_UNKNOWN, { { xId, xName, 0 } }),
          "덧칸 — 월드 없이 친구 0명 C 가 첫 친구 추가 → ADDED 뒤 LIST(UNKNOWN 1줄) 한 장 — 월드가 내려갈 때 C 에 목록 " + S(cDown) + "장 (기대 0 — 줄이 없다) · 답 " +
              C.Show(cr) + " · 뒤 목록 " + S(cLists) + "장 " + C.Show(cu) + " (기대 ADDED(FT0147) 뒤 UNKNOWN · FT0147 접속 0)" + Pre(down, "월드가 안 내려감"));

        std::string errY, wy, wz;
        const bool seededY = db.Exec(GAME_DB, "INSERT INTO character_friend (character_id,friend_id,active) VALUES (" + S(Y.id) + "," + S(Z.id) +
                                                  ",1) ON DUPLICATE KEY UPDATE active=1;", &errY);
        const bool yIn = down && seededY && EnterDev(Y, sb.P().zone, wy);
        const bool zIn = down && EnterDev(Z, sb.P().zone, wz);
        const int yl = yIn ? WaitEv(Y, 0, IsList(), AnsMs()) : -1;
        const int zl = zIn ? WaitEv(Z, 0, IsList(), AnsMs()) : -1;
        const int yr = yl >= 0 ? Ask(Y, FRIEND_REMOVE, Z.name) : -1;
        Pump(Y, QuietMs(500));
        Pump(Z, QuietMs(500));
        Check(yIn && zIn, "전제 — [T9] 덧칸: 월드 없이 Y(FT0148 · 친구 줄 (Y,Z) 심음) · Z(FT0149) 존 1 개발용 입장 " + wy + wz + Tail(errY, 200));
        const size_t c17b = C.evs.size(), y17b = Y.evs.size(), z17b = Z.evs.size();

        const size_t a17b = A.evs.size(), b17b = B.evs.size();
        const bool restarted = set.Start(WORLD, worldMon);
        const bool zones = restarted && WaitMetric(set, worldMon, "mmo_world_zones", 2, 15000);
        Check(zones, "전제 — 월드 서버를 다시 띄우면 존 두 대가 15초 안에 다시 붙음 (mmo_world_zones 2)");
        const int ka = WaitNoteEv(A, a17b, IsList(ST_KNOWN), RESYNC_MS, "S17 월드 다시 뜸 → A 의 LIST(KNOWN)");
        const int kb = WaitNoteEv(B, b17b, IsList(ST_KNOWN), RESYNC_MS, "S17 월드 다시 뜸 → B 의 LIST(KNOWN)");
        Pump(A, QuietMs());
        Pump(B, QuietMs());
        const auto va = ViewFrom(A, ka), vb = ViewFrom(B, kb);
        const std::map<int64_t, int> wantA = { { B.id, 1 }, { C.id, 0 } }, wantB = { { A.id, 1 } };
        T(9, ka >= 0 && kb >= 0 && va == wantA && vb == wantB,
          "다시 붙으면 A 에 LIST(KNOWN) B 접속 1 · C 접속 0 / B 에 LIST(KNOWN) A 접속 1 — A " + A.Show(ka) + " → 뒤 REFRESH 반영 「" + ShowView(va, names) + "」 · B " +
              B.Show(kb) + " → 「" + ShowView(vb, names) + "」 (머리 주석 ② — 두 존이 따로 붙는다)" + Pre(zones, "월드가 다시 안 붙음"));
        const int alerts = CountUpd(A, a17, B.id, CH_ONLINE) + CountUpd(A, a17, B.id, CH_OFFLINE) + CountUpd(A, a17, C.id, CH_ONLINE) + CountUpd(A, a17, C.id, CH_OFFLINE);
        const int alertsB = CountUpd(B, b17, A.id, CH_ONLINE) + CountUpd(B, b17, A.id, CH_OFFLINE);
        T(9, ka >= 0 && kb >= 0 && alerts == 0 && alertsB == 0,
          "끄고 켜는 동안 A · B 의 ONLINE · OFFLINE 수 그대로 — A " + S(alerts) + " · B " + S(alertsB) + " (기대 0 · 0) · 관측 창 = 두 KNOWN 목록 " +
              (ka >= 0 && kb >= 0 ? "도착" : "안 옴") + " 뒤 1.5초");

        // [T9] 덧칸 — 월드가 돌아온 뒤 C · Y · Z (위 「덧칸」 머리)
        const int zk = WaitNoteEv(Z, z17b, IsList(ST_KNOWN), RESYNC_MS, "S17 월드 다시 뜸 → Z(친구 0명) 의 LIST(KNOWN)");
        const int yk = WaitNoteEv(Y, y17b, IsList(ST_KNOWN), RESYNC_MS, "S17 월드 다시 뜸 → Y(줄 다 지움) 의 LIST(KNOWN)");
        const int ck = WaitNoteEv(C, c17b, IsList(ST_KNOWN), RESYNC_MS, "S17 월드 다시 뜸 → C(첫 친구) 의 LIST(KNOWN)");
        Pump(Z, QuietMs(500));
        Pump(Y, QuietMs(500));
        Pump(C, QuietMs(500));
        T(9, ListIs(Z, zl, ST_UNKNOWN, {}) && ListIs(Z, zk, ST_KNOWN, {}),
          "덧칸 — 친구 0명으로 UNKNOWN 받은 Z — 월드 복귀 뒤 KNOWN 0줄 — 월드 없이 들어온 입장 목록 " + Z.Show(zl) + " (기대 UNKNOWN 0줄) · 복귀 뒤 " + Z.Show(zk) +
              " (기대 KNOWN 0줄)" + Pre(zones && zIn, !zIn ? "Z 가 못 들어옴" : "월드가 다시 안 붙음"));
        T(9, ListIs(Y, yl, ST_UNKNOWN, { { Z.id, Z.name, 0 } }) && UpdIs(Y, yr, CH_REMOVED, Z.id, Z.name, 0) && ListIs(Y, yk, ST_KNOWN, {}),
          "덧칸 — 월드 없이 친구를 다 지운 Y — 월드 복귀 뒤 KNOWN 0줄 — 월드 없이 들어온 입장 목록 " + Y.Show(yl) + " (기대 UNKNOWN · Z 접속 0) · Z 삭제 답 " + Y.Show(yr) +
              " (기대 REMOVED) · 복귀 뒤 " + Y.Show(yk) + " (기대 KNOWN 0줄)" + Pre(zones && yIn, !yIn ? "Y 가 못 들어옴" : "월드가 다시 안 붙음"));
        T(9, ListIs(C, ck, ST_KNOWN, { { xId, xName, 0 } }),
          "덧칸 — 월드 없이 첫 친구를 넣은 C — 월드 복귀 뒤 RESYNC 로 KNOWN 1줄 — " + C.Show(ck) + " (기대 FT0147 접속 0)" + Pre(zones, "월드가 다시 안 붙음"));
        const int nc = CountType(C, c17b, FRIEND_LIST), ny = CountType(Y, y17b, FRIEND_LIST), nz = CountType(Z, z17b, FRIEND_LIST);
        const int yzBad = Y.bot.SizeMismatch() + Z.bot.SizeMismatch();
        T(9, zones && nc == 1 && ny == 1 && nz == 1 && yzBad == 0,
          "덧칸 — 복귀 뒤 목록 딱 한 장씩 — C " + S(nc) + " · Y " + S(ny) + " · Z " + S(nz) + "장 (기대 1 · 1 · 1 · 관측 창 = 셋의 KNOWN 기다림 뒤 0.5초) · Y · Z 크기 어긋난 패킷 " +
              S(yzBad) + " (기대 0)" + Pre(zones, "월드가 다시 안 붙음"));
        Y.bot.Close();
        Z.bot.Close();
    }

    // ── S18 존 2 죽임(B 가 거기 있음) ──
    {
        const size_t a18 = A.evs.size();
        const double w0 = set.Metric(worldMon, "mmo_world_friend_watchers");
        Pump(B, 30);
        const bool killed = set.Kill(ZONE2);
        const int off = WaitNoteEv(A, a18, IsUpd(B.id, CH_OFFLINE), ZONE_DEAD_MS, "S18 존 2 죽음 → A(존 1) 의 OFFLINE(B)");
        Pump(A, QuietMs(1000));
        double w1 = -1;
        TestHelp::WaitUntil([&] {
            w1 = set.Metric(worldMon, "mmo_world_friend_watchers");
            if (w1 >= 0 && w1 < w0)
                return true;
            ::Sleep(100);
            return false;
        }, g_deaf ? DEAF_MS : 3000);
        const int n = CountUpd(A, a18, B.id, CH_OFFLINE);
        T(14, killed && bOnZone2 && off >= 0 && n == 1 && w0 > 0 && w1 >= 0 && w1 < w0,
          "존 2 를 죽이면 존 1 의 A 에 OFFLINE(B) 딱 한 장 — " + S(n) + "장 (기대 1 · 5초 안) · 월드 watchers " + I(w0) + " → " + I(w1) + " (기대 감소)" +
              Pre(killed && bOnZone2, !killed ? "존 2 를 못 죽임" : "B 가 존 2 에 없음"));
    }

    // ── S19 끝 ──
    {
        int cRows = 0, cOnline = 0;
        for (const Ev& e : A.evs)
        {
            if (!e.ok)
                continue;
            if (e.type == FRIEND_LIST)
                for (const Row& r : e.rows)
                    if (r.id == C.id)
                    {
                        ++cRows;
                        cOnline += r.online == 1 ? 1 : 0;
                    }
            if (e.type == FRIEND_UPDATE && e.row.id == C.id)
            {
                ++cRows;
                cOnline += e.row.online == 1 ? 1 : 0;
            }
        }
        T(2, cRows > 0 && cOnline == 0,
          "처음부터 끝까지 A 가 C 에 대해 받은 online 1 은 0번 — C 가 실린 줄 " + S(cRows) + "번 (지나간 양 · 기대 > 0) 중 접속 1 " + S(cOnline) + "번 (기대 0)");
        int mismatch = 0;
        std::string notes;
        for (Client* c : g_clients)
        {
            mismatch += c->bot.SizeMismatch();
            notes += c->bot.MismatchNote().empty() ? "" : " " + c->tag + " " + c->bot.MismatchNote();
        }
        T(15, mismatch == 0 && g_badSize == 0,
          "크기 어긋난 패킷 0 — 봇 넷(WireSize.h) " + S(mismatch) + " · 친구 패킷(설계 3-1 크기) " + S(g_badSize) + notes + g_badNote);
        T(15, set.Alive(ACCOUNT) && set.Alive(CHARACTER) && set.Alive(ZONE) && set.Alive(WORLD), "계정 · 캐릭터 · 존 1 서버 끝까지 생존 · 월드는 다시 뜬 것이 생존");
    }
    std::printf("한 바퀴 %lld 초%s\n", static_cast<long long>(Since(t0) / 1000), g_deaf ? " (귀 막힘)" : "");
    return Finish(sb, set);
}
