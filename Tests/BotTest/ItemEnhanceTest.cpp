// 봇 테스트 — 장비 강화 (주요 테스트 · 12-16 설계 「장비 강화 설계 — 대장장이 앞에서 돈을 내고 장비 한 개를 +1」 8절).
//   깨지면 돈이 두 번 빠지거나(두 번 누름) · 강화가 두 벌이 되거나 사라지고(정리 · 거래 · 창고) · 다시 접속하면 단계가 0 으로 돌아간다(저장)
//   칸 머리의 [T번호] = 설계 시험 목록 번호. 앞 칸이 실패해도 번호 칸은 건너뛰지 않고 「앞 단계 실패로 못 봄」을 붙여 [FAIL] 로 찍는다.
//     도중에 끝나도 끝(Finish)에서 아직 안 찍힌 번호를 모두 [FAIL] 로 찍는다
//   와이어는 설계 3절의 숫자로 바이트를 직접 놓고 읽는다 — 요청 15B · 결과 8B · 칸 패킷 15B · 목록 줄 11B · 거래 한쪽 230B(거래창 498B).
//     Protocol.h 의 새 구조체 · 바뀐 크기에 기대지 않는다(이름으로 견주면 같이 바뀌어 못 잡고, 구현 전에도 빌드돼야 한다)
//   구현 전 서버: 1150 경로가 없어 결과가 안 온다 → [T1] 「강화 성공 0→1」 이 [FAIL]. 칸 · 목록 패킷이 옛 크기(14B · 10B 줄)라 읽는 칸도 [FAIL].
//     심기 2단계(UPDATE … enhance)는 열이 없어 실패 — 칸으로 찍고 멈추지 않는다. 끝줄 「== bot_item_enhance n/m」 까지 간다
//   격리 사본의 강화 표(설계 8절) = 단계 1 · 2 · 3 — 비용 100 · 200 · 300 · 성공 100% · 0% · 100% · 공격력 3 · 6 · 10(최고 단계 3)
//   사람: A 만 정식 입장(T7 우편 — 개발용 입장이면 NO_CHARACTER 가 칸 검사보다 먼저 · MailSystem.cpp CheckItemDoor) · B~G 개발용
//   차례: T17(존 하나 · 기동 다섯) → T16(DB 만) → 서버 넷 → A 만들기 → 심기 → 입장 → T1 → T2 → T9 → T12 → T10 → T3 → T5 → T7 → T13(A)
//         → T11 → T4 → T8 → T6(+NOT_SMITH) → T13(D) → T15(G 입장) → T14 → T18
//   설계와 다르게 한 것 — 구현 단계가 알 것:
//     ① D 자리 (20,20) → (54,16). (20,20)은 대장장이(42,16)가 든 섹터(크기 20 · MMOServerConfig.ini SectorSize)가 NPC 찾기 범위
//        (반경 상한 10 — NpcLookup::FindAround) 밖이라 구현 뒤에도 NOT_IN_REACH 가 아니라 NO_NPC 가 온다.
//        (54,16)은 대장장이에서 12칸 · 같은 섹터 · 둘레 한 칸까지 안 막힘(BlockTable.csv 맵 0)
//     ② 심기는 서버 넷 기동 · A 만들기 뒤 — A 의 캐릭터 번호를 캐릭터 서버가 매긴다(창고 시험과 같은 차례). 설계 차례는 「심기 → 서버 넷 기동」
//     ③ 거절 결과의 단계(@7)는 설계 3절 규칙대로 기대한다 — 칸 번호가 가방 · 착용 칸이고 찬 칸이면 그 칸 값, 아니면 0.
//        NO_NPC 는 A 칸 2(엄니 단검 +3)로 보내 3 · 창고 칸 500 · 999 · 빈 칸 19 는 0 · NOT_SMITH 는 E 칸 0(+2)으로 보내 2
//     ④ T17 은 거부 문구에 줄 번호까지 본다 — 「[EnhanceTable] L줄」, L = 규칙을 처음 깬 줄의 파일 줄 번호(머리줄이 1줄 · NpcTable 의 dl.fileLine 과 같은 셈).
//        단계 2 빠짐(1 · 3) = 3줄 · successPct 101 = 2줄 · attack 6 → 5 = 4줄 · cost 0 = 3줄. 그 뒤 오류 줄은 감싸는 줄(main.cpp)만이어야 한다(TablesTest ExpectRefusal 과 같은 판정)
//     ⑤ 웹 시험(구현 단계 몫 · bot_web_item_enhance)의 캐릭터 번호 대역은 20 이다 — 설계가 고른 16 은 bot_map36 이 쓴다(12-16 돌려보냄 메모)
//   기다림: 몬스터 · NPC 가 움직여야 하는 칸은 없다(마을 맵 0 · NPC 는 서 있다) — 기다림 상한은 답(2초) · DB 저장(5초) · 기동(30초 · 거부 20초)뿐.
//     12-16 구현 전 판 두 번 모두 한 바퀴 161초(T17 의 거부 넷이 20초씩 다 참 · 강화 요청 20개가 답 2초씩) · 65칸 중 14칸 통과 · [T1] 실패
//   12-16 돌려보냄 2 — 경계 칸 셋을 더했다(구현 단계 · 검토자 허락). 기존 칸 · 기대 · 차례는 그대로이고 새 칸은 T7 · T8 자리 끝에 붙였다.
//     막기 세 줄의 `> 0` 을 `> 1` 로 바꾼 결함을 어느 시험도 못 잡았다(+3 만 보냈다 — build-vs/stage/enhance/check-notes.md 「덧붙여 관측한 빈틈」).
//     [T7] A 칸 0(독니검 +1)을 첨부 → ENHANCED — MailSystem.cpp BeginSend 6-2. A 돈 50 < 수수료 100 이라 `> 1` 이면 8단계 NOT_ENOUGH_MONEY 로 갈린다
//     [T7] 이름 찾는 왕복 사이에 강화됨 → ENHANCED — MailSystem.cpp FinishSend 다시 대조. 새 사람 H(정식 · (46,16) · 돈 1000 · 칸 0 낡은 단검 +0)가
//          A 에게 칸 0 을 첨부하고, 받는 이름 찾기가 기다리는 동안 칸 0 을 강화한다. 시간 맞추기 없이 차례를 못박는다:
//          ① 다른 DB 연결이 명단 테이블(character_roster — 찾기 문장 kMailFindReceiverSql 이 읽는다)을 LOCK TABLES … WRITE 로 쥔다(processlist 로 쥔 것 확인)
//          ② H 가 보낸다 → 존의 찾기 문장이 「Waiting for table metadata lock」 인 것을 processlist 로 확인
//          ③ H 가 강화 → 답(SUCCESS)을 받고 우편 답이 아직 없고 잠금이 아직 쥐어 있음을 확인 ④ 잠금 연결을 KILL 로 끊는다(시간으로 안 풀린다)
//          → 찾기 회신은 ④ 뒤에만 올 수 있어 매 판 같은 차례다. ①~③ 중 하나라도 어긋나면 그 칸은 「준비 실패」로 [FAIL](흔들려 통과하는 길 없음)
//     [T8] C 칸 1(낡은 단검 +1 · 심은 값)을 버림 → ENHANCED(6) · 땅 CREATE 0 — ItemSystem.cpp CheckDiscard
//     새 칸 때문에 바꾼 기존 칸의 기대(모두 [T18]):
//       tried{level="1",result="success"} 3 → 4 · 봇이 받은 1단계 성공 3 → 4 (H 의 강화 0→1 · 표 1단계 100%)
//       money_spent 800 → 900 (H 의 강화 비용 100) · 보낸 강화 요청 = 받은 결과 20 → 21 (H 의 강화 한 번)
//       mmo_inv_discard_rejected_total{reason="enhanced"} +1 → +2 (C 칸 1 버리기 거절)
//       끝까지 연결 유지 일곱 봇 → 여덟 봇 (H 도 끝까지 둔다 — 받은 결과 수를 같은 봇 목록에서 센다)
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <optional>
#include <regex>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Bot.h"
#include "Db.h"
#include "Login.h"
#include "ServerSet.h"

#ifndef BOTTEST_SOURCE
#error "BOTTEST_SOURCE(리포 뿌리)를 CMake 가 넣어 줘야 한다 — T16 이 schema.sql 을 읽는다"
#endif

using namespace BotTest;
using TestHelp::Check;

// 안 바뀌는 와이어만 이름으로 못박는다 — 거래창의 상대 칸 자리(머리 · tradeId · partner)가 여기에 기댄다
static_assert(sizeof(MsgHeader) == 4, "머리 4B");
static_assert(sizeof(PartyPerson) == 30, "거래창 partner 30B — 거래 한쪽이 38B 뒤부터");
static_assert(sizeof(MSG_S2C_MONEY) == 12, "S2C_MONEY 12B");

namespace
{
    constexpr int TEST_NO = 19;                    // 캐릭터 번호 대역 900,000,019,000 ~ (리포에서 안 쓰는 다음 번호 — 12-16 돌려보냄 메모. 설계가 고른 15 는 bot_kiln_cave_snake 가 쓴다)
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr const char* UP_DB = "gamedb_enhance_up_test";   // T16 — 새로 만들고 끝에 지운다
    constexpr const char* ACCOUNT = "AccountServer.exe";
    constexpr const char* CHARACTER = "CharacterServer.exe";
    constexpr const char* WORLD = "WorldServer.exe";
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr const char* TABLE = "EnhanceTable.csv";
    constexpr int WAIT_MS = 5000;                  // 입장 · 거래창처럼 구현 전에도 오는 답
    constexpr int ANSWER_MS = 2000;                // 강화 · 정리 · 거절 답 — 틱 40ms 의 쉰 배(구현 전 실행이 요청마다 5초씩 안 기다리게)
    constexpr int SEND_WAIT_MS = 8000;             // 우편 답(MailTest 와 같은 값)
    constexpr int DB_WAIT_MS = 5000;               // 틱 끝 저장(설계 8절)
    constexpr int QUIET_MS = 500;                  // 답 뒤 칸 · 돈 패킷이 더 안 오는지 지켜보는 시간(설계 8절)
    constexpr int BOOT_OK_MS = 30000;
    constexpr int BOOT_FAIL_MS = 20000;            // 기동 거부 시한 — 표 읽기에서 끝나 보통 1초 안쪽(TablesTest 와 같은 값)
    constexpr int32_t JOB = 1;

    // ── 와이어 — 설계 3절의 숫자 ──
    constexpr uint16_t ENHANCE_REQ = 1150;         // C2S_ITEM_ENHANCE
    constexpr uint16_t ENHANCE_RES = 1151;         // S2C_ITEM_ENHANCE_RESULT
    const MsgType RESULT_TYPE = static_cast<MsgType>(ENHANCE_RES);
    constexpr size_t REQ_BYTES = 15;               // 머리 4 · npcActorId @4 · slot @8 · itemId @10 · level @14
    constexpr size_t RES_BYTES = 8;                // 머리 4 · slot @4 · result @6 · level @7
    constexpr size_t SLOT_BYTES = 15;              // S2C_INVENTORY_SLOT — slot @4 · itemId @6 · count @10 · enhance @14
    constexpr size_t ROW_BYTES = 11;               // InventoryEntry — slot u16 · itemId i32 · count i32 · enhance u8
    constexpr size_t LIST_COUNT_AT = 4, LIST_HEAD = 6;   // S2C_INVENTORY · S2C_STORAGE_LIST — 머리 · u16 개수 · 줄
    constexpr size_t STORAGE_LIST_MAX = LIST_HEAD + 20 * ROW_BYTES;   // 226B
    constexpr size_t TRADE_SIDE_BYTES = 10 + 20 * ROW_BYTES;          // 230B — money i64 · closed u8 · count u8 · 줄 20
    constexpr size_t TRADE_MINE_AT = 4 + 4 + 30;                      // 머리 · tradeId · partner
    constexpr size_t TRADE_THEIRS_AT = TRADE_MINE_AT + TRADE_SIDE_BYTES;
    constexpr size_t TRADE_STATE_BYTES = TRADE_THEIRS_AT + TRADE_SIDE_BYTES;   // 498B
    static_assert(STORAGE_LIST_MAX == 226 && TRADE_SIDE_BYTES == 230 && TRADE_STATE_BYTES == 498, "설계 3절 크기");

    // EnhanceResult — 설계 3절 값(구현 전엔 Protocol.h 에 이름이 없어 숫자로)
    constexpr int R_SUCCESS = 0, R_FAILED = 1, R_DEAD = 2, R_NO_NPC = 3, R_NOT_IN_REACH = 4, R_NOT_SMITH = 5, R_BAD_SLOT = 6,
                  R_ITEM_CHANGED = 7, R_LEVEL_CHANGED = 8, R_NOT_EQUIP = 9, R_IN_TRADE = 10, R_MAX_LEVEL = 11, R_NOT_ENOUGH_MONEY = 12;
    constexpr int RESULTS = 13;
    const char* const RESULT_NAME[RESULTS] = { "SUCCESS", "FAILED", "DEAD", "NO_NPC", "NOT_IN_REACH", "NOT_SMITH", "BAD_SLOT",
                                               "ITEM_CHANGED", "LEVEL_CHANGED", "NOT_EQUIP", "IN_TRADE", "MAX_LEVEL", "NOT_ENOUGH_MONEY" };
    //   존 지표의 사유 라벨(설계 5절) — 0 · 1 은 거절이 아니다
    const char* const REJECT_LABEL[RESULTS] = { "", "", "dead", "no_npc", "not_in_reach", "not_smith", "bad_slot",
                                                "item_changed", "level_changed", "not_equip", "in_trade", "max_level", "not_enough_money" };
    //   설계 T13 의 기대 — 아래 사례를 고치면 여기도 고친다
    constexpr int WANT_REJECTED[RESULTS] = { 0, 0, 1, 1, 1, 1, 3, 1, 2, 1, 1, 1, 2 };
    constexpr int LEVEL_CAP = 20;                  // ENHANCE_LEVEL_CAP — 지표 tried 의 단계 라벨 1..20
    constexpr int MAIL_SEND = 2;                   // MailAction::SEND
    constexpr int MAIL_ENHANCED = 27;              // MailResult::ENHANCED(설계 3절)
    constexpr int DISCARD_ENHANCED = 6;            // DiscardFail::ENHANCED(설계 3절)

    // ── 격리 사본의 강화 표(설계 8절) ──
    const std::string TEST_TABLE = "level,cost,successPct,attack\r\n1,100,100,3\r\n2,200,0,6\r\n3,300,100,10\r\n";
    constexpr int ATTACK_L1 = 3;                   // 표 1단계 attack
    constexpr int64_t SPENT_ALL = 100 + 200 + 300 + 100 + 100 + 100;   // T1 · T2 · T9 · T10 · T11 · T7 H(왕복 사이 강화) — 900 (돌려보냄 2 전 800)
    constexpr int SENT_ALL = 21;                   // 보낸 강화 요청(짧은 것 뺌) — 돌려보냄 2 전 20 + T7 H 한 번
    constexpr int L1_SUCCESS = 4;                  // 1단계 성공 — T1 · T10 · T11 · T7 H (돌려보냄 2 전 3)

    // ── 아이템 · NPC (ItemTable.csv · NpcTable.csv) ──
    constexpr int32_t POTION = 1;                  // 금창약 — 쓰는 탭
    constexpr int32_t DAGGER = 4;                  // 낡은 단검 — 공격력 5
    constexpr int32_t FANG = 30;                   // 엄니 단검
    constexpr int32_t VENOM = 31;                  // 독니검 — 공격력 12
    constexpr int DAGGER_ATK = 5, VENOM_ATK = 12;
    constexpr int32_t KEEPER = 2;                  // 주막 주모 (68,38) — 강화 안 함
    constexpr int32_t SMITH = 3;                   // 대장장이 (42,16) · 반경 10
    constexpr int32_t NO_SUCH_ACTOR = 0x7FFFFFFF;
    constexpr uint16_t WORN = 900;
    constexpr uint16_t ST_FIRST = 500;

    // ── 결과 세기 ──
    const char* const TITLE[19] = { "",
        "강화 성공 0→1", "강화 실패는 돈만", "저장과 다시 접속", "정리가 강화를 두 벌로 만들거나 없애지 않음", "거래에서 단계가 따라감",
        "창고에서 단계가 따라감", "우편 막기", "버리기 막기", "두 번 눌러도 돈은 한 번", "능력치에 더해짐", "돈이 모자람", "최고 단계",
        "거절 사유 전부", "짧은 요청", "망가진 단계 불러오기", "옛 DB 올리기", "강화 표 거부", "지표 대조와 지나간 양" };
    std::set<int> g_printed;
    int g_sent = 0;                                // 보낸 강화 요청(제 크기 15B — 짧은 것 뺌)
    int g_got[RESULTS] = {};                       // 받은 결과(값별)
    int g_stray = 0;                               // 값이 0..12 밖이거나 크기가 8B 가 아닌 결과
    std::map<std::pair<int, int>, int> g_tried;    // (시도한 단계, 0 성공 · 1 실패) — 받은 결과로 센다
    std::vector<Bot*> g_bots;

    std::string S(int64_t v) { return std::to_string(v); }

    void T(int n, bool ok, const std::string& text)
    {
        g_printed.insert(n);
        Check(ok, "[T" + S(n) + "] " + TITLE[n] + " — " + text);
    }
    std::string Pre(bool ok, const std::string& why)
    {
        return ok ? std::string{} : " (앞 단계 실패로 못 봄: " + why + ")";
    }

    std::string Tail(const std::string& s, size_t n = 1500) { return s.size() > n ? s.substr(s.size() - n) : s; }

    // ── 칸 ──
    struct Cell
    {
        int32_t item = 0;
        int32_t count = 0;
        int enhance = -1;
        bool operator==(const Cell& o) const { return item == o.item && count == o.count && enhance == o.enhance; }
    };
    using Cells = std::map<uint16_t, Cell>;

    std::string Show(const Cell& c) { return S(c.item) + "x" + S(c.count) + "+" + S(c.enhance); }
    std::string Show(const Cells& c)
    {
        std::string s;
        for (const auto& [slot, cell] : c)
            s += (s.empty() ? "" : " · ") + S(slot) + "=" + Show(cell);
        return s.empty() ? "(없음)" : s;
    }
    Cell At(const Cells& c, uint16_t slot)
    {
        const auto it = c.find(slot);
        return it == c.end() ? Cell{} : it->second;
    }

    template <typename V>
    V Get(const std::string& b, size_t at)
    {
        V v{};
        std::memcpy(&v, b.data() + at, sizeof(V));
        return v;
    }

    // 칸 패킷 한 장 — 15B 가 아니면 ok=false(구현 전 14B)
    struct SlotMsg
    {
        bool ok = false;
        size_t bytes = 0;
        uint16_t slot = 0;
        Cell cell;
    };
    SlotMsg ParseSlot(const Packet& p)
    {
        SlotMsg m;
        m.bytes = p.bytes.size();
        if (p.bytes.size() != SLOT_BYTES)
            return m;
        m.ok = true;
        m.slot = Get<uint16_t>(p.bytes, 4);
        m.cell = { Get<int32_t>(p.bytes, 6), Get<int32_t>(p.bytes, 10), Get<uint8_t>(p.bytes, 14) };
        return m;
    }

    // 줄 목록(입장 가방 · 창고 목록 · 거래 한쪽) — 11B 줄
    bool ParseRows(const std::string& b, size_t countAt, size_t head, Cells& out, int& count)
    {
        out.clear();
        count = -1;
        if (b.size() < head)
            return false;
        const uint16_t n = Get<uint16_t>(b, countAt);
        if (b.size() != head + n * ROW_BYTES)
            return false;
        count = n;
        for (uint16_t i = 0; i < n; ++i)
        {
            const size_t at = head + i * ROW_BYTES;
            out[Get<uint16_t>(b, at)] = { Get<int32_t>(b, at + 2), Get<int32_t>(b, at + 6), Get<uint8_t>(b, at + 10) };
        }
        return true;
    }

    // 거래창 — 498B 판(한쪽 230B · 줄 11B). 돈(mine.money @38)은 옛 판과 같은 자리라 크기와 상관없이 읽는다(진행 기다림용)
    struct SideView
    {
        int64_t money = -1;
        int count = -1;
        std::vector<std::pair<uint16_t, Cell>> rows;
    };
    struct TradeView
    {
        bool ok = false;
        size_t bytes = 0;
        int64_t mineMoney = -1;
        SideView mine, theirs;
    };
    SideView ReadSide(const std::string& b, size_t at)
    {
        SideView s;
        s.money = Get<int64_t>(b, at);
        s.count = Get<uint8_t>(b, at + 9);
        for (int i = 0; i < s.count && i < 20; ++i)
        {
            const size_t r = at + 10 + i * ROW_BYTES;
            s.rows.push_back({ Get<uint16_t>(b, r), Cell{ Get<int32_t>(b, r + 2), Get<int32_t>(b, r + 6), Get<uint8_t>(b, r + 10) } });
        }
        return s;
    }
    TradeView ParseTrade(const Packet& p)
    {
        TradeView v;
        v.bytes = p.bytes.size();
        if (p.bytes.size() >= TRADE_MINE_AT + 8)
            v.mineMoney = Get<int64_t>(p.bytes, TRADE_MINE_AT);
        if (p.bytes.size() != TRADE_STATE_BYTES)
            return v;
        v.ok = true;
        v.mine = ReadSide(p.bytes, TRADE_MINE_AT);
        v.theirs = ReadSide(p.bytes, TRADE_THEIRS_AT);
        return v;
    }

    // ── 강화 요청 ──
    void Beat()
    {
        for (Bot* b : g_bots)
            if (!b->Closed())
                b->Heartbeat();
    }

    std::string EnhanceBytes(int32_t npc, uint16_t slot, int32_t itemId, int level, size_t len = REQ_BYTES)
    {
        std::string b(REQ_BYTES, '\0');
        const uint16_t size = static_cast<uint16_t>(len), type = ENHANCE_REQ;
        const uint8_t lv = static_cast<uint8_t>(level);
        std::memcpy(&b[0], &size, 2);
        std::memcpy(&b[2], &type, 2);
        std::memcpy(&b[4], &npc, 4);
        std::memcpy(&b[8], &slot, 2);
        std::memcpy(&b[10], &itemId, 4);
        std::memcpy(&b[14], &lv, 1);
        b.resize(len);
        return b;
    }

    bool SendEnhance(Bot& bot, int32_t npc, uint16_t slot, int32_t itemId, int level)
    {
        Beat();
        ++g_sent;
        const std::string b = EnhanceBytes(npc, slot, itemId, level);
        return bot.SendRaw(b.data(), b.size());
    }

    struct ResultMsg
    {
        uint16_t slot = 0;
        int result = -1;
        int level = -1;
    };
    std::string Show(const ResultMsg& r)
    {
        const std::string name = (r.result >= 0 && r.result < RESULTS) ? RESULT_NAME[r.result] : "?";
        return name + "(" + S(r.result) + ") 칸 " + S(r.slot) + " 단계 " + S(r.level);
    }

    // 결과 한 장을 센다 — 8B 가 아니면 엉뚱한 것으로
    std::optional<ResultMsg> TallyResult(const Packet& p)
    {
        if (p.bytes.size() != RES_BYTES)
        {
            ++g_stray;
            return std::nullopt;
        }
        ResultMsg r{ Get<uint16_t>(p.bytes, 4), Get<uint8_t>(p.bytes, 6), Get<uint8_t>(p.bytes, 7) };
        if (r.result < 0 || r.result >= RESULTS)
            ++g_stray;
        else
            ++g_got[r.result];
        if (r.result == R_SUCCESS)
            ++g_tried[{ r.level, 0 }];
        else if (r.result == R_FAILED)
            ++g_tried[{ r.level + 1, 1 }];
        return r;
    }

    bool IsAnswer(const Packet& p)
    {
        return p.type == MSG_S2C_INVENTORY_SLOT::TYPE || p.type == MSG_S2C_MONEY::TYPE || p.type == RESULT_TYPE;
    }

    // 요청 앞 — 지난 칸 · 돈 · 결과 · 능력치 패킷을 비운다(결과는 세고 버린다)
    void Drop(Bot& bot)
    {
        bot.WaitAny(30, [](const Packet&) { return false; });
        bot.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, 0);
        bot.Collect(MSG_S2C_MONEY::TYPE, 0);
        bot.Collect(MSG_S2C_MY_STATS::TYPE, 0);
        for (const auto& p : bot.Collect(RESULT_TYPE, 0))
            TallyResult(p);
    }

    // 강화 답 — 결과가 want 장 올 때까지(ANSWER_MS) 칸 · 돈 · 결과를 온 차례대로 모으고, 그 뒤 QUIET_MS 동안 더 온 것을 따로 센다
    struct Answer
    {
        std::string order;                         // S 칸 · M 돈 · R 결과 · s/r 크기가 틀린 칸/결과
        std::vector<std::pair<uint16_t, Cell>> cells;
        std::vector<int64_t> money;
        std::vector<ResultMsg> results;
        int badSize = 0;
        int extraCells = 0, extraMoney = 0, extraResults = 0;
    };
    void Take(Answer& a, const Packet& p, bool extra)
    {
        if (p.type == MSG_S2C_INVENTORY_SLOT::TYPE)
        {
            const SlotMsg m = ParseSlot(p);
            if (extra)
                ++a.extraCells;
            else if (m.ok)
                a.cells.push_back({ m.slot, m.cell });
            if (!m.ok)
                ++a.badSize;
            a.order += m.ok ? 'S' : 's';
        }
        else if (p.type == MSG_S2C_MONEY::TYPE)
        {
            if (extra)
                ++a.extraMoney;
            else
                a.money.push_back(Get<int64_t>(p.bytes, 4));
            a.order += 'M';
        }
        else
        {
            const auto r = TallyResult(p);
            if (extra)
                ++a.extraResults;
            else if (r)
                a.results.push_back(*r);
            if (!r)
                ++a.badSize;
            a.order += r ? 'R' : 'r';
        }
    }
    Answer Await(Bot& bot, int want)
    {
        Answer a;
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ANSWER_MS);
        while (static_cast<int>(a.results.size()) < want)
        {
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(until - std::chrono::steady_clock::now()).count();
            if (left <= 0)
                break;
            const auto p = bot.WaitAny(static_cast<int>(left), IsAnswer);
            if (!p)
                break;
            Take(a, *p, false);
        }
        if (static_cast<int>(a.results.size()) >= want)
        {
            a.order += '|';
            const auto quiet = std::chrono::steady_clock::now() + std::chrono::milliseconds(QUIET_MS);
            for (;;)
            {
                const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(quiet - std::chrono::steady_clock::now()).count();
                if (left <= 0)
                    break;
                const auto p = bot.WaitAny(static_cast<int>(left), IsAnswer);
                if (!p)
                    break;
                Take(a, *p, true);
            }
        }
        return a;
    }
    std::string Show(const Answer& a)
    {
        std::string s = "받은 차례 " + (a.order.empty() ? std::string("(없음)") : a.order) + " ·";
        for (const auto& [slot, c] : a.cells)
            s += " 칸 " + S(slot) + "=" + Show(c);
        for (const auto m : a.money)
            s += " 돈 " + S(m);
        for (const auto& r : a.results)
            s += " 결과 " + Show(r);
        if (a.results.empty())
            s += " 결과 없음(" + S(ANSWER_MS) + "ms)";
        s += " · 뒤에 더 옴 칸 " + S(a.extraCells) + " 돈 " + S(a.extraMoney) + " 결과 " + S(a.extraResults) + " · 크기 틀림 " + S(a.badSize);
        return s;
    }
    bool QuietAfter(const Answer& a) { return a.extraCells == 0 && a.extraMoney == 0 && a.extraResults == 0 && a.badSize == 0; }
    bool IsResult(const Answer& a, size_t i, int result, uint16_t slot, int level)
    {
        return a.results.size() > i && a.results[i].result == result && a.results[i].slot == slot && a.results[i].level == level;
    }

    // 거절 한 번 — 결과 한 장(사유 · 칸 번호 · 단계) · 칸 · 돈 패킷 0
    void Reject(int tNo, Bot& bot, int32_t npc, uint16_t slot, int32_t itemId, int level, int want, int wantLevel, const std::string& what, const std::string& pre = "")
    {
        Drop(bot);
        SendEnhance(bot, npc, slot, itemId, level);
        const Answer a = Await(bot, 1);
        const bool ok = pre.empty() && a.results.size() == 1 && IsResult(a, 0, want, slot, wantLevel) && a.cells.empty() && a.money.empty() && QuietAfter(a);
        T(tNo, ok, std::string(RESULT_NAME[want]) + " — " + what + " → " + Show(a) + " (기대 결과 " + RESULT_NAME[want] + "(" + S(want) + ") 칸 " + S(slot) +
                   " 단계 " + S(wantLevel) + " · 칸 · 돈 패킷 0)" + pre);
    }

    // 칸 패킷 모음 — 첫 장을 firstMs 까지 기다리고 그 뒤 QUIET_MS 동안
    struct Slots
    {
        int packets = 0;
        int bad = 0;
        Cells cells;
    };
    Slots SlotsFor(Bot& bot, int firstMs)
    {
        Slots s;
        std::vector<Packet> all;
        if (const auto first = bot.WaitRaw(MSG_S2C_INVENTORY_SLOT::TYPE, firstMs))
        {
            all.push_back(*first);
            for (auto& p : bot.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, QUIET_MS))
                all.push_back(std::move(p));
        }
        for (const auto& p : all)
        {
            ++s.packets;
            const SlotMsg m = ParseSlot(p);
            if (!m.ok)
                ++s.bad;
            else
                s.cells[m.slot] = m.cell;
        }
        return s;
    }
    std::string Show(const Slots& s) { return "칸 패킷 " + S(s.packets) + "장(크기 틀림 " + S(s.bad) + ") " + Show(s.cells); }

    // ── DB ──
    std::vector<std::string> Lines(const std::string& s)
    {
        std::vector<std::string> out;
        size_t pos = 0;
        while (pos < s.size())
        {
            size_t end = s.find('\n', pos);
            if (end == std::string::npos)
                end = s.size();
            std::string line = s.substr(pos, end - pos);
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (!line.empty())
                out.push_back(line);
            pos = end + 1;
        }
        return out;
    }
    int64_t DbInt(const Db& db, const std::string& dbName, const std::string& sql)
    {
        const auto c = db.Row(dbName, sql);
        return c.empty() || c[0].empty() || c[0] == "NULL" ? -1 : std::atoll(c[0].c_str());
    }
    int64_t DbMoney(const Db& db, int64_t id) { return DbInt(db, GAME_DB, "SELECT money FROM characters WHERE character_id=" + S(id) + ";"); }
    // 찬 칸만(item_id<>0) — 칸 → (아이템, 개수, 단계). 못 읽으면(구현 전 — enhance 열 없음) ok=false
    Cells DbCells(const Db& db, int64_t id, bool& ok, const std::string& where = "1=1")
    {
        Cells c;
        const std::string out = db.Run(GAME_DB, "SELECT slot,item_id,count,enhance FROM inventory WHERE character_id=" + S(id) +
                                                " AND item_id<>0 AND (" + where + ") ORDER BY slot;", ok);
        if (!ok)
            return c;
        for (const auto& l : Lines(out))
        {
            int slot = 0, item = 0, count = 0, enh = 0;
            if (sscanf_s(l.c_str(), "%d\t%d\t%d\t%d", &slot, &item, &count, &enh) == 4)
                c[static_cast<uint16_t>(slot)] = { item, count, enh };
        }
        return c;
    }
    std::string ShowDb(const Cells& c, bool ok) { return ok ? Show(c) : std::string("못 읽음(enhance 열 없음?)"); }

    bool WaitDb(const std::function<bool()>& pred, int ms)
    {
        return TestHelp::WaitUntil([&] {
            if (pred())
                return true;
            ::Sleep(200);
            return false;
        }, ms);
    }

    void Idle(Bot& bot, int ms) { bot.WaitAny(ms, [](const Packet&) { return false; }); }

    // ── T7 왕복 사이 — 다른 DB 연결이 명단 테이블을 쓰기 잠금으로 쥔다(돌려보냄 2 · 머리 주석 ①~④) ──
    //   존의 받는 이름 찾기(DBWorker.cpp kMailFindReceiverSql — FROM character_roster)는 일반 SELECT 라 행 잠금(FOR UPDATE)에는 안 막히고
    //   테이블 잠금(메타데이터 잠금)에만 막힌다 — 그래서 LOCK TABLES … WRITE.
    //   SLEEP 은 풀기 상한일 뿐 — 정상 판은 Release 가 그 연결을 KILL 해서 푼다. 시간이 차서 풀리는 일이 차례를 정하지 않는다
    //   ★ 메인 스레드에서 열린 조회 파이프가 없을 때 띄운다(DiscardTest.cpp LockHolder 와 같은 까닭 — 상속된 파이프 끝이 조회를 붙잡는다)
    constexpr int ROSTER_LOCK_SEC = 61;
    constexpr const char* ROSTER_HELD_SQL = "SELECT COUNT(*) FROM information_schema.PROCESSLIST WHERE INFO LIKE 'DO SLEEP(61)%';";
    constexpr const char* ROSTER_ID_SQL = "SELECT ID FROM information_schema.PROCESSLIST WHERE INFO LIKE 'DO SLEEP(61)%' LIMIT 1;";
    //   잠금을 기다리는 연결 수 — 그 사이 명단을 읽는 것은 존의 찾기 문장뿐이다(입장 · 만들기가 없다). 준비된 문장의 INFO 글자에 기대지 않고 상태만 본다
    constexpr const char* ROSTER_WAIT_SQL = "SELECT COUNT(*) FROM information_schema.PROCESSLIST WHERE STATE='Waiting for table metadata lock' AND DB='gamedb_test';";
    struct RosterLock
    {
        const Db& db;
        PROCESS_INFORMATION pi{};
        explicit RosterLock(const Db& d) : db(d) {}

        bool Start()
        {
            const std::string sql = "LOCK TABLES character_roster WRITE;\nDO SLEEP(" + std::to_string(ROSTER_LOCK_SEC) + ");\nUNLOCK TABLES;\n";
            SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
            HANDLE inR = nullptr, inW = nullptr;
            if (!::CreatePipe(&inR, &inW, &sa, 0))
                return false;
            ::SetHandleInformation(inW, HANDLE_FLAG_INHERIT, 0);
            HANDLE nul = ::CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
            STARTUPINFOW si{};
            si.cb = sizeof(si);
            si.dwFlags = STARTF_USESTDHANDLES;
            si.hStdInput = inR;
            si.hStdOutput = nul;
            si.hStdError = nul;
            const std::wstring exe = db.Exe();
            std::wstring cmd = L"\"" + exe + L"\" --login-path=mmo_root -N -B " + Widen(GAME_DB);
            const BOOL ok = ::CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
            ::CloseHandle(inR);
            if (nul != INVALID_HANDLE_VALUE)
                ::CloseHandle(nul);
            if (ok)
            {
                DWORD written = 0;
                ::WriteFile(inW, sql.data(), static_cast<DWORD>(sql.size()), &written, nullptr);
            }
            ::CloseHandle(inW);
            return ok != FALSE;
        }
        // 잠금 연결을 끊는다 — 끊긴 연결의 테이블 잠금은 서버가 바로 푼다. 풀렸으면(쥔 문장이 processlist 에서 사라졌으면) true
        bool Release()
        {
            if (!pi.hProcess)
                return false;
            const int64_t id = DbInt(db, GAME_DB, ROSTER_ID_SQL);
            if (id > 0)
                db.Exec(GAME_DB, "KILL " + std::to_string(id) + ";");
            if (::WaitForSingleObject(pi.hProcess, 5000) != WAIT_OBJECT_0)
                ::TerminateProcess(pi.hProcess, 1);   // 클라가 죽으면 연결이 닫혀 잠금도 풀린다
            ::CloseHandle(pi.hThread);
            ::CloseHandle(pi.hProcess);
            pi = {};
            return id > 0 && WaitDb([&] { return DbInt(db, GAME_DB, ROSTER_HELD_SQL) == 0; }, 3000);
        }
        ~RosterLock()   // 중간에 빠져나가도 잠금 · 프로세스를 남기지 않는다
        {
            if (pi.hProcess)
                Release();
        }
    };

    // ── 입장 ──
    struct Person
    {
        CharLink link;
        std::string login;
        int64_t id = 0;
        char16_t name[CHAR_NAME_MAX_LEN]{};
        std::string note;
    };

    bool Make(Person& p, const Sandbox& sb)
    {
        char token[ACCOUNT_TOKEN_BYTES]{};
        p.login = FreshLoginName();
        const int acc = AccountLogin(sb.P().acc, p.login, token, WAIT_MS);
        if (acc != static_cast<int>(AccountLoginResult::OK))
        {
            p.note = "계정 로그인 " + S(acc);
            return false;
        }
        const int login = p.link.Login(sb.P().chr, token, WAIT_MS);
        if (login != static_cast<int>(CharLoginResult::OK))
        {
            p.note = "캐릭터 서버 로그인 " + S(login);
            return false;
        }
        int made = -1;
        for (int i = 0; i < 3 && made != static_cast<int>(CharCreateResult::OK); ++i)
        {
            FreshCharacterName(p.name);
            made = p.link.Create(0, p.name, JOB, WAIT_MS, p.id);
        }
        if (made != static_cast<int>(CharCreateResult::OK))
        {
            p.note = "만들기 " + S(made);
            return false;
        }
        return true;
    }

    // 같은 계정으로 다시 로그인 — 캐릭터 서버는 60초 동안 아무것도 안 오는 연결을 끊는다(창고 시험과 같은 까닭)
    bool Relogin(Person& p, const Sandbox& sb, std::string& why)
    {
        char token[ACCOUNT_TOKEN_BYTES]{};
        const int acc = AccountLogin(sb.P().acc, p.login, token, WAIT_MS);
        if (acc != static_cast<int>(AccountLoginResult::OK))
        {
            why = "다시 계정 로그인 " + S(acc);
            return false;
        }
        p.link.Close();
        const int login = p.link.Login(sb.P().chr, token, WAIT_MS);
        if (login != static_cast<int>(CharLoginResult::OK))
        {
            why = "다시 캐릭터 서버 로그인 " + S(login);
            return false;
        }
        return true;
    }

    struct Entered
    {
        MSG_S2C_CREATE_MY_PLAYER me{};
        bool listOk = false;
        size_t listBytes = 0;
        int listCount = -1;
        Cells bag;
        int64_t money = -1;
        int attack = INT_MIN;
    };

    std::optional<Entered> AfterEnter(Bot& bot)
    {
        const auto me = bot.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS);
        if (!me)
            return std::nullopt;
        Entered e;
        e.me = *me;
        if (const auto inv = bot.WaitRaw(MSG_S2C_INVENTORY::TYPE, WAIT_MS))
        {
            e.listBytes = inv->bytes.size();
            e.listOk = ParseRows(inv->bytes, LIST_COUNT_AT, LIST_HEAD, e.bag, e.listCount);
        }
        if (const auto m = bot.WaitFor<MSG_S2C_MONEY>(WAIT_MS))
            e.money = m->money;
        if (const auto st = bot.WaitFor<MSG_S2C_MY_STATS>(WAIT_MS))
            e.attack = st->attack;
        return e;
    }
    std::string ShowList(const Entered& e)
    {
        return "목록 " + S(static_cast<int64_t>(e.listBytes)) + "B " + (e.listOk ? S(e.listCount) + "줄 " + Show(e.bag) : std::string("(11B 줄로 못 읽음)"));
    }

    std::optional<Entered> EnterDev(Bot& bot, int port, int64_t id)
    {
        if (!bot.Connect(port) || !bot.EnterDev(id))
            return std::nullopt;
        return AfterEnter(bot);
    }

    std::optional<Entered> EnterTicket(Bot& bot, Person& p, int port, std::string& why)
    {
        char code[ENTER_TICKET_MAX_LEN]{};
        const int sel = p.link.Select(p.id, 10000, code);
        if (sel != static_cast<int>(CharSelectResult::OK))
        {
            why = "고르기 " + S(sel);
            return std::nullopt;
        }
        if (!bot.Connect(port) || !bot.EnterTicket(code))
        {
            why = "존 접속";
            return std::nullopt;
        }
        auto e = AfterEnter(bot);
        if (!e)
            why = "존 입장";
        return e;
    }

    bool At(const Entered& e, float x, float y) { return std::fabs(e.me.x - x) < 0.01f && std::fabs(e.me.y - y) < 0.01f; }
    std::string Where(const std::optional<Entered>& e)
    {
        if (!e)
            return "(못 들어감)";
        char buf[48];
        std::snprintf(buf, sizeof(buf), "(%.1f,%.1f)", e->me.x, e->me.y);
        return buf;
    }

    // 등장 엔트리에서 그 NPC 표 번호의 액터 번호(창고 시험과 같은 찾기). 없으면 0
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

    // ── 창고 ──
    void StorageOpen(Bot& bot, int32_t npc)
    {
        Beat();
        MSG_C2S_STORAGE_OPEN m{};
        m.npcActorId = npc;
        bot.Send(m);
    }
    struct Listed
    {
        bool got = false, ok = false;
        size_t bytes = 0;
        int count = -1;
        Cells cells;
    };
    Listed ReadStorageList(Bot& bot, int ms)
    {
        Listed l;
        const auto p = bot.WaitRaw(MSG_S2C_STORAGE_LIST::TYPE, ms);
        if (!p)
            return l;
        l.got = true;
        l.bytes = p->bytes.size();
        l.ok = ParseRows(p->bytes, LIST_COUNT_AT, LIST_HEAD, l.cells, l.count);
        return l;
    }
    std::string Show(const Listed& l)
    {
        if (!l.got)
            return "목록 안 옴";
        return "목록 " + S(static_cast<int64_t>(l.bytes)) + "B " + (l.ok ? S(l.count) + "줄 " + Show(l.cells) : std::string("(11B 줄로 못 읽음)"));
    }

    // ── 표 거부 판정(TablesTest 와 같은 꼴) ──
    struct ErrorLine
    {
        std::string file, text;
    };
    std::vector<ErrorLine> ErrorLines(const std::string& log)
    {
        static const std::string TAG = "] [error] [";
        std::vector<ErrorLine> out;
        for (const auto& line : Lines(log))
        {
            const size_t at = line.find(TAG);
            if (at == std::string::npos)
                continue;
            const size_t from = at + TAG.size();
            const size_t colon = line.find(':', from);
            const size_t close = line.find("] ", from);
            out.push_back({ colon == std::string::npos ? std::string{} : line.substr(from, colon - from),
                            close == std::string::npos ? line : line.substr(close + 2) });
        }
        return out;
    }
    bool IsWrapper(const std::string& file) { return file == "main.cpp"; }

    bool g_kept = false;
    void KeepOnce(Sandbox& sb)
    {
        if (!g_kept)
        {
            sb.Keep();
            g_kept = true;
        }
    }

    // ── T17 강화 표 거부 — 존 하나만, 표를 넷으로 망가뜨려 띄운다 ──
    void RunT17(Sandbox& sb, ServerSet& set)
    {
        const int mon = sb.P().zoneMon;
        struct Broken
        {
            const char* what;
            std::string table;
            int line;
        };
        const std::string head = "level,cost,successPct,attack\r\n";
        const Broken cases[] = {
            { "단계 2 빠짐(1 · 3)", head + "1,100,100,3\r\n3,300,100,10\r\n", 3 },
            { "successPct 101", head + "1,100,101,3\r\n2,200,0,6\r\n3,300,100,10\r\n", 2 },
            { "attack 이 앞 줄보다 작음(6 → 5)", head + "1,100,100,3\r\n2,200,0,6\r\n3,300,100,5\r\n", 4 },
            { "cost 0", head + "1,100,100,3\r\n2,0,0,6\r\n3,300,100,10\r\n", 3 },
        };
        for (const auto& c : cases)
        {
            const std::string want = "[EnhanceTable] " + S(c.line) + "줄";
            DWORD code = 0;
            const bool swapped = sb.ReplaceTable(TABLE, c.table) && sb.ReadTable(TABLE) == c.table;
            const bool refused = swapped && set.ExpectBootFail(ZONE, mon, BOOT_FAIL_MS, code);
            if (set.Alive(ZONE))   // 거부 안 하고 떴으면 다음 칸이 같은 포트로 못 뜬다
                set.Kill(ZONE);
            const std::string log = swapped ? set.Log(ZONE) : std::string{};
            const auto errors = ErrorLines(log);
            const bool firstIsIt = !errors.empty() && errors.front().text.find(want) != std::string::npos;
            int later = 0;
            std::string laterText;
            for (size_t i = 1; i < errors.size(); ++i)
            {
                if (IsWrapper(errors[i].file))
                    continue;
                if (later++ == 0)
                    laterText = errors[i].text;
            }
            std::string note = !swapped ? "사본을 못 바꿈" : refused ? "끝값 " + S(static_cast<int32_t>(code)) : "안 끝났거나 떴거나 끝값 0 · 끝값 " + S(static_cast<int32_t>(code));
            note += " · 오류 줄 " + S(static_cast<int64_t>(errors.size()));
            if (!firstIsIt)
                note += " · 첫 오류 줄이 「" + want + "」 아님: " + (errors.empty() ? std::string("(오류 줄 없음)") : errors.front().text);
            else if (later > 0)
                note += " · 문구는 찍고 안 멈춤 — 뒤에 다른 오류 " + S(later) + "줄(첫 줄: " + laterText + ")";
            else
                note += " · 첫 오류 줄 = 거부 문구 · 뒤엔 감싸는 줄만";
            const bool ok = refused && firstIsIt && later == 0;
            T(17, ok, std::string(c.what) + " (" + S(c.line) + "줄) → 존 기동 거부 (" + note + ")");
            if (!ok)
            {
                std::printf("--- 존 로그 끝 (%s)\n%s\n", c.what, Tail(log, 800).c_str());
                KeepOnce(sb);
            }
        }
        const bool restored = sb.ReplaceTable(TABLE, TEST_TABLE) && sb.ReadTable(TABLE) == TEST_TABLE;
        const bool up = restored && set.Start(ZONE, mon, BOOT_OK_MS);
        T(17, up, std::string("원래 시험 표로 되돌리면 뜸 — ") + (restored ? "표 되돌림" : "표 못 되돌림") + " · " + (up ? "/metrics 답함" : "안 뜸"));
        if (set.Alive(ZONE))
            set.Kill(ZONE);
    }

    // ── T16 옛 DB 올리기 — DB 만 ──
    std::string Schema()
    {
        const std::string text = ReadBytes(fs::path(BOTTEST_SOURCE) / "MMOServer" / "MMOServer" / "DB" / "schema.sql");
        return std::regex_replace(text, std::regex("\\bgamedb\\b"), UP_DB);   // DbUpgradeTest 2단계와 같은 방법(정보 스키마의 'gamedb' 글자도 같이)
    }
    void RunT16(const Db& db)
    {
        const std::string drop = std::string("DROP DATABASE IF EXISTS ") + UP_DB + ";\n";
        // 옛 모양 = 이 시험을 쓴 날(12-16)의 schema.sql inventory — enhance 없음
        const std::string oldInventory =
            "CREATE TABLE inventory (\n"
            "    character_id BIGINT      NOT NULL,\n"
            "    slot       INT         NOT NULL,\n"
            "    item_id    INT         NOT NULL DEFAULT 0,\n"
            "    count      INT         NOT NULL DEFAULT 0,\n"
            "    updated_at DATETIME(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3) ON UPDATE CURRENT_TIMESTAMP(3),\n"
            "    PRIMARY KEY (character_id, slot)\n"
            ") ENGINE=InnoDB;\n"
            "INSERT INTO inventory (character_id, slot, item_id, count) VALUES (1, 0, 4, 1);\n";
        std::string err;
        bool made = db.Exec(GAME_DB, drop + "CREATE DATABASE " + UP_DB + " DEFAULT CHARACTER SET utf8mb4;\n", &err);
        made = made && db.Exec(UP_DB, oldInventory, &err);
        const int64_t oldCols = made ? DbInt(db, UP_DB, std::string("SELECT COUNT(*) FROM information_schema.COLUMNS WHERE TABLE_SCHEMA='") + UP_DB +
                                                       "' AND TABLE_NAME='inventory';") : -1;
        T(16, made && oldCols == 5, std::string("준비 — ") + UP_DB + " 새로 만듦 · 옛 모양 inventory 열 " + S(oldCols) + " (기대 5 · enhance 없음) + 줄 하나 " + Tail(err, 300));

        const std::string schema = Schema();
        err.clear();
        const bool first = made && !schema.empty() && db.Exec(UP_DB, schema, &err);
        const auto col = db.Row(UP_DB, std::string("SELECT DATA_TYPE, IS_NULLABLE, IFNULL(COLUMN_DEFAULT,'(없음)'), ORDINAL_POSITION FROM information_schema.COLUMNS "
                                                   "WHERE TABLE_SCHEMA='") + UP_DB + "' AND TABLE_NAME='inventory' AND COLUMN_NAME='enhance';");
        const int64_t countPos = DbInt(db, UP_DB, std::string("SELECT ORDINAL_POSITION FROM information_schema.COLUMNS WHERE TABLE_SCHEMA='") + UP_DB +
                                                  "' AND TABLE_NAME='inventory' AND COLUMN_NAME='count';");
        const bool shape = col.size() == 4 && col[0] == "int" && col[1] == "NO" && col[2] == "0" && countPos > 0 && std::atoll(col[3].c_str()) == countPos + 1;
        const int64_t oldRow = DbInt(db, UP_DB, "SELECT enhance FROM inventory WHERE character_id=1 AND slot=0;");
        const int64_t rows = DbInt(db, UP_DB, "SELECT COUNT(*) FROM inventory;");
        const std::string colText = col.size() == 4 ? col[0] + " · NULL " + col[1] + " · 기본 " + col[2] + " · 자리 " + col[3] : std::string("열 없음");
        T(16, first && shape && oldRow == 0 && rows == 1,
          std::string("리포 schema.sql(이름만 바꿈)을 덮음 ") + (first ? "오류 없음" : "실패 " + Tail(err, 300)) + " → enhance " + colText +
              " (기대 int · NO · 0 · count 자리 " + S(countPos) + " + 1) · 옛 줄 enhance " + S(oldRow) + " (기대 0) · 줄 " + S(rows) + " (기대 1)");
        err.clear();
        const bool second = first && db.Exec(UP_DB, schema, &err);
        const int64_t enhanceCols = DbInt(db, UP_DB, std::string("SELECT COUNT(*) FROM information_schema.COLUMNS WHERE TABLE_SCHEMA='") + UP_DB +
                                                     "' AND TABLE_NAME='inventory' AND COLUMN_NAME='enhance';");
        T(16, second && enhanceCols == 1, std::string("한 번 더 덮어도 ") + (second ? "오류 없음" : "실패 " + Tail(err, 300)) + " · enhance 열 " + S(enhanceCols) + "개 (기대 1)");
        err.clear();
        const bool dropped = db.Exec(GAME_DB, drop, &err);
        const int64_t left = DbInt(db, GAME_DB, std::string("SELECT COUNT(*) FROM information_schema.SCHEMATA WHERE SCHEMA_NAME='") + UP_DB + "';");
        T(16, dropped && left == 0, std::string("끝에 ") + UP_DB + " 지움 — 남은 DB " + S(left) + " (기대 0) " + Tail(err, 300));
    }

    int Finish(Sandbox& sb, ServerSet& set)
    {
        for (int n = 1; n <= 18; ++n)
            if (!g_printed.count(n))
                T(n, false, "앞 단계 실패로 못 봄 — 이 칸까지 못 옴");
        g_bots.clear();
        const int rc = TestHelp::Finish("bot_item_enhance");
        if (rc != 0)
        {
            std::printf("--- 존 로그 끝\n%s\n", Tail(set.Log(ZONE)).c_str());
            KeepOnce(sb);
        }
        return rc;
    }
}

int main()
{
    Sandbox sb("item_enhance");
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);   // B~G
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevAdmin", 1);   // D 의 /gm · /die
    const bool tableSet = sb.ReplaceTable(TABLE, TEST_TABLE);
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty() && tableSet, "격리 폴더 준비 — 개발용 입장 · 운영자 켬 · 시험 강화 표(1→100% · 2→0% · 3→100% · 비용 100 · 200 · 300 · 공격력 3 · 6 · 10)");

    ServerSet set(sb);
    Db db;
    const int port = sb.P().zone;
    const int mon = sb.P().zoneMon;

    // ── T17 · T16 — 서버 넷보다 먼저 ──
    RunT17(sb, set);
    RunT16(db);

    const bool up = set.Start(ACCOUNT, sb.P().accMon) && set.Start(CHARACTER, sb.P().chrMon) &&
                    set.Start(WORLD, sb.P().worldMon) && set.Start(ZONE, mon, BOOT_OK_MS);
    Check(up, "서버 넷 기동 (계정 · 캐릭터 · 월드 · 존 — 시험 강화 표)");
    if (!up)
        return Finish(sb, set);

    Person a;
    const bool madeA = Make(a, sb);
    Check(madeA, "A 계정 로그인 · 캐릭터 만들기 " + a.note);
    if (!madeA)
        return Finish(sb, set);

    // ── 심기(설계 8절 표) — 모두 마을(맵 0) · 둘레 한 칸까지 막히지 않은 자리 ──
    const int64_t idA = a.id;
    const int64_t idB = TestCharacterId(TEST_NO, 2), idC = TestCharacterId(TEST_NO, 3), idD = TestCharacterId(TEST_NO, 4);
    const int64_t idE = TestCharacterId(TEST_NO, 5), idF = TestCharacterId(TEST_NO, 6), idG = TestCharacterId(TEST_NO, 7);
    const std::string devIds = S(idB) + "," + S(idC) + "," + S(idD) + "," + S(idE) + "," + S(idF) + "," + S(idG);
    const std::string allIds = S(idA) + "," + devIds;
    auto row = [](int64_t id, int slot, int item, int count) { return "(" + S(id) + "," + S(slot) + "," + S(item) + "," + S(count) + ")"; };
    const std::string rows =
        row(idA, 0, DAGGER, 1) + "," + row(idA, 1, DAGGER, 1) + "," + row(idA, 2, FANG, 1) + "," + row(idA, 100, POTION, 5) + "," + row(idA, WORN, VENOM, 1) + "," +
        row(idC, 0, DAGGER, 1) + "," + row(idC, 1, DAGGER, 1) + "," +
        row(idD, 0, DAGGER, 1) + "," +
        row(idE, 0, DAGGER, 1) + "," +
        row(idF, 0, FANG, 1) + "," + row(idF, 1, DAGGER, 1) + "," + row(idF, 2, DAGGER, 1) + "," +
        row(idG, 0, DAGGER, 1) + "," + row(idG, 1, DAGGER, 1) + "," + row(idG, 100, POTION, 3);
    std::string err;
    const bool seeded = db.Exec(GAME_DB,
        "INSERT INTO characters (character_id,x,y,map_id,level,exp,hp,mp,money,owner_zone,owner_seq) VALUES "
        "(" + S(idA) + ",44,16,0,1,0,-1,-1,10000,0,0) "
        "ON DUPLICATE KEY UPDATE x=VALUES(x), y=VALUES(y), map_id=0, hp=-1, mp=-1, money=VALUES(money);\n"
        "DELETE FROM inventory WHERE character_id IN (" + allIds + ");\n"
        "DELETE FROM characters WHERE character_id IN (" + devIds + ");\n"
        "INSERT INTO characters (character_id, x, y, map_id, level, exp, job, money) VALUES "
        "(" + S(idB) + ",45,16,0,1,0,1,0),(" + S(idC) + ",40,16,0,1,0,1,150),(" + S(idD) + ",54,16,0,1,0,1,1000),"
        "(" + S(idE) + ",67,40,0,1,0,1,1000),(" + S(idF) + ",38,16,0,1,0,1,0),(" + S(idG) + ",42,18,0,1,0,1,0);\n"
        "INSERT INTO inventory (character_id, slot, item_id, count) VALUES " + rows + ";\n",
        &err);
    const int64_t rows0 = DbInt(db, GAME_DB, "SELECT COUNT(*) FROM inventory WHERE character_id IN (" + allIds + ");");
    Check(seeded && rows0 == 15, "심기 1단계 — 일곱 사람 · 가방 줄 " + S(rows0) + " (기대 15) " + Tail(err, 300));
    if (!seeded)
        return Finish(sb, set);
    // 2단계 — 단계만 따로(구현 전엔 열이 없어 여기만 실패한다 — 멈추지 않는다)
    err.clear();
    auto lv = [](int64_t id, int slot, int enh) { return "UPDATE inventory SET enhance=" + S(enh) + " WHERE character_id=" + S(id) + " AND slot=" + S(slot) + ";\n"; };
    const bool leveled = db.Exec(GAME_DB,
        lv(idA, 1, 2) + lv(idA, 2, 3) + lv(idC, 1, 1) + lv(idE, 0, 2) + lv(idF, 1, 3) + lv(idG, 0, 99) + lv(idG, 1, 3) + lv(idG, 100, 1), &err);
    const int64_t enhSum = DbInt(db, GAME_DB, "SELECT COALESCE(SUM(enhance),-1) FROM inventory WHERE character_id IN (" + allIds + ");");
    Check(leveled && enhSum == 2 + 3 + 1 + 2 + 3 + 99 + 3 + 1,
          "심기 2단계 — UPDATE inventory SET enhance … 단계 합 " + S(enhSum) + " (기대 114 · 구현 전엔 enhance 열이 없어 실패) " + Tail(err, 200));

    // 지표 기준 — 막 뜬 존이라 0 이어야 하지만 차이로 본다
    const double discardEnh0 = set.Metric(mon, "mmo_inv_discard_rejected_total{reason=\"enhanced\"}", 0);
    const double badEnh0 = set.Metric(mon, "mmo_inv_load_skipped_total{reason=\"bad_enhance\"}", 0);

    Bot zA, zB, zC, zD, zE, zF, zG;
    g_bots = { &zA, &zB, &zC, &zD, &zE, &zF, &zG };

    // ── 입장 ──
    std::string why;
    auto inA = EnterTicket(zA, a, port, why);
    const int32_t smithA = inA ? FindNpc(zA, SMITH) : 0;
    const auto inB = EnterDev(zB, port, idB);
    const auto inC = EnterDev(zC, port, idC);
    const auto inD = EnterDev(zD, port, idD);
    const auto inE = EnterDev(zE, port, idE);
    const auto inF = EnterDev(zF, port, idF);
    const int32_t smithC = inC ? FindNpc(zC, SMITH) : 0;
    const int32_t smithD = inD ? FindNpc(zD, SMITH) : 0;
    const int32_t keeperE = inE ? FindNpc(zE, KEEPER) : 0;
    const bool seats = inA && At(*inA, 44, 16) && inB && At(*inB, 45, 16) && inC && At(*inC, 40, 16) && inD && At(*inD, 54, 16) &&
                       inE && At(*inE, 67, 40) && inF && At(*inF, 38, 16);
    Check(seats, "입장 — A " + Where(inA) + (inA ? "" : " " + why) + " · B " + Where(inB) + " · C " + Where(inC) + " · D " + Where(inD) + " · E " + Where(inE) +
                 " · F " + Where(inF) + " (기대 (44,16) (45,16) (40,16) (54,16) (67,40) (38,16))");
    Check(smithA != 0 && smithC != 0 && smithD != 0 && keeperE != 0,
          "NPC 가 보임 — A · C · D 의 대장장이 " + S(smithA) + " · " + S(smithC) + " · " + S(smithD) + " · E 의 주모 " + S(keeperE));

    const Cells wantA0 = { { 0, { DAGGER, 1, 0 } }, { 1, { DAGGER, 1, 2 } }, { 2, { FANG, 1, 3 } }, { 100, { POTION, 5, 0 } }, { WORN, { VENOM, 1, 0 } } };
    const int attackA = inA ? inA->attack : INT_MIN;   // 설계 T10 의 a — 독니검(12) · 강화 0
    Check(inA && inA->listOk && inA->bag == wantA0 && inA->money == 10000 && attackA != INT_MIN,
          "A 입장 목록 · 돈 · 공격력 — " + (inA ? ShowList(*inA) + " · 돈 " + S(inA->money) + " · 공격력 " + S(attackA) : std::string("못 들어감")) +
              " (기대 11B 줄 " + Show(wantA0) + " · 10000)");
    const bool aReady = inA && smithA != 0;
    const std::string aWhy = !inA ? "A 입장 못 함 " + why : "A 에게 대장장이가 안 보임";

    // ── T1 강화 성공 0→1 ──
    {
        Answer an;
        if (aReady)
        {
            Drop(zA);
            SendEnhance(zA, smithA, 0, DAGGER, 0);
            an = Await(zA, 1);
        }
        const bool ok = aReady && an.order == "SMR|" && an.cells.size() == 1 && an.cells[0].first == 0 && an.cells[0].second == Cell{ DAGGER, 1, 1 } &&
                        an.money.size() == 1 && an.money[0] == 9900 && IsResult(an, 0, R_SUCCESS, 0, 1) && QuietAfter(an);
        T(1, ok, "A 칸 0(낡은 단검 +0) level 0 → " + Show(an) + " (기대 차례 SMR — 칸 0=4x1+1 → 돈 9900 → 결과 SUCCESS(0) 칸 0 단계 1 · 뒤에 더 옴 0)" + Pre(aReady, aWhy));
    }

    // ── T2 강화 실패는 돈만 ──
    {
        Answer an;
        if (aReady)
        {
            Drop(zA);
            SendEnhance(zA, smithA, 0, DAGGER, 1);
            an = Await(zA, 1);
        }
        const bool ok = aReady && an.cells.empty() && an.money.size() == 1 && an.money[0] == 9700 && an.results.size() == 1 && IsResult(an, 0, R_FAILED, 0, 1) && QuietAfter(an);
        T(2, ok, "A 칸 0(+1) level 1 · 1→2 줄 0% → " + Show(an) + " (기대 돈 9700 → 결과 FAILED(1) 칸 0 단계 1 · 칸 패킷 0)" + Pre(aReady, aWhy));
    }

    // ── T9 두 번 눌러도 돈은 한 번 ──
    {
        Answer an;
        if (aReady)
        {
            Drop(zA);
            SendEnhance(zA, smithA, 1, DAGGER, 2);
            SendEnhance(zA, smithA, 1, DAGGER, 2);   // 답을 안 기다리고 한 번 더
            an = Await(zA, 2);
        }
        const bool ok = aReady && an.results.size() == 2 && IsResult(an, 0, R_SUCCESS, 1, 3) && IsResult(an, 1, R_LEVEL_CHANGED, 1, 3) &&
                        an.money.size() == 1 && an.money[0] == 9400 && an.cells.size() == 1 && an.cells[0].first == 1 && an.cells[0].second == Cell{ DAGGER, 1, 3 } && QuietAfter(an);
        T(9, ok, "A 칸 1(+2) level 2 를 두 번 → " + Show(an) + " (기대 결과 SUCCESS 칸 1 단계 3 · LEVEL_CHANGED(8) 칸 1 단계 3 · 돈 패킷 한 장 9400 · 칸 패킷 한 장 1=4x1+3)" + Pre(aReady, aWhy));
    }

    // ── T12 최고 단계 ──
    if (aReady)
        Reject(12, zA, smithA, 2, FANG, 3, R_MAX_LEVEL, 3, "A 칸 2(엄니 단검 +3 = 표 마지막) level 3 · 돈 그대로");
    else
        T(12, false, "A 칸 2 MAX_LEVEL" + Pre(false, aWhy));

    // ── T10 능력치에 더해짐 ──
    {
        Answer an;
        std::optional<MSG_S2C_MY_STATS> st1, st2;
        Slots eq;
        if (aReady)
        {
            Drop(zA);
            SendEnhance(zA, smithA, WORN, VENOM, 0);
            an = Await(zA, 1);
            st1 = zA.WaitFor<MSG_S2C_MY_STATS>(ANSWER_MS);
        }
        const bool ok1 = aReady && IsResult(an, 0, R_SUCCESS, WORN, 1) && an.cells.size() == 1 && an.cells[0].first == WORN && an.cells[0].second == Cell{ VENOM, 1, 1 } &&
                         an.money.size() == 1 && an.money[0] == 9300 && st1 && st1->attack == attackA + ATTACK_L1;
        T(10, ok1, "착용 칸 900(독니검 +0) level 0 → " + Show(an) + " · MY_STATS 공격력 " + (st1 ? S(st1->attack) : std::string("안 옴")) + " (기대 SUCCESS 단계 1 · 900=31x1+1 · 돈 9300 · 공격력 a+3 = " +
                       S(attackA + ATTACK_L1) + ")" + Pre(aReady, aWhy));
        if (aReady)
        {
            Drop(zA);
            Beat();
            MSG_C2S_EQUIP e{};
            e.slot = 0;
            e.itemId = DAGGER;
            zA.Send(e);
            eq = SlotsFor(zA, ANSWER_MS);
            st2 = zA.WaitFor<MSG_S2C_MY_STATS>(ANSWER_MS);
        }
        const int want2 = attackA - VENOM_ATK + DAGGER_ATK + ATTACK_L1;
        const bool ok2 = aReady && eq.packets == 2 && eq.bad == 0 && At(eq.cells, WORN) == Cell{ DAGGER, 1, 1 } && At(eq.cells, 0) == Cell{ VENOM, 1, 1 } && st2 && st2->attack == want2;
        T(10, ok2, "칸 0(낡은 단검 +1)을 끼움 → " + Show(eq) + " · MY_STATS 공격력 " + (st2 ? S(st2->attack) : std::string("안 옴")) + " (기대 2장 900=4x1+1 · 0=31x1+1 · 공격력 a−12+5+3 = " +
                       S(want2) + ")" + Pre(aReady, aWhy));
    }

    // ── T3 저장과 다시 접속 ──
    const Cells wantA3 = { { 0, { VENOM, 1, 1 } }, { 1, { DAGGER, 1, 3 } }, { 2, { FANG, 1, 3 } }, { 100, { POTION, 5, 0 } }, { WORN, { DAGGER, 1, 1 } } };
    {
        bool okDb = false;
        Cells dbA;
        int64_t moneyA = -1;
        const bool saved = WaitDb([&] {
            dbA = DbCells(db, idA, okDb);
            moneyA = DbMoney(db, idA);
            return okDb && dbA == wantA3 && moneyA == 9300;
        }, DB_WAIT_MS);
        T(3, saved, "DB A " + ShowDb(dbA, okDb) + " · characters.money " + S(moneyA) + " (기대 " + Show(wantA3) + " · 9300)");
    }
    bool aBack = false;
    {
        zA.Close();
        const bool left = WaitDb([&] { return set.MetricSum(mon, "mmo_db_save_pending_leave") == 0; }, DB_WAIT_MS);
        std::string why2;
        std::optional<Entered> back;
        if (inA && Relogin(a, sb, why2))
            back = EnterTicket(zA, a, port, why2);
        aBack = back.has_value();
        T(3, back && back->listOk && back->bag == wantA3 && back->money == 9300 && At(*back, 44, 16),
          std::string("A 나갔다(남은 저장 ") + (left ? "0" : "있음") + ") 다시 들어옴 " + Where(back) + " — " + (back ? ShowList(*back) + " · 돈 " + S(back->money) : why2) +
              " (기대 11B 줄 " + Show(wantA3) + " · 9300)" + Pre(inA.has_value(), aWhy));
        const int want = attackA - VENOM_ATK + DAGGER_ATK + ATTACK_L1;
        T(10, back && back->attack == want, "다시 들어온 입장 공격력 " + (back ? S(back->attack) : std::string("못 들어옴")) + " (기대 a−4 = " + S(want) + ")");
    }
    const bool aOn = aBack && smithA != 0;
    const std::string aOnWhy = aBack ? "A 에게 대장장이가 안 보임" : "A 다시 입장 못 함";

    // ── T5 거래에서 단계가 따라감 ──
    {
        const bool pre = aOn && inB.has_value();
        const std::string preWhy = !inB ? "B 입장 못 함" : aOnWhy;
        bool opened = false;
        if (pre)
        {
            Beat();
            MSG_C2S_TRADE_REQUEST req{};
            req.targetId = inB->me.playerId;
            zA.Send(req);
            if (const auto ask = zB.WaitFor<MSG_S2C_TRADE_ASK>(WAIT_MS))
            {
                MSG_C2S_TRADE_ANSWER ans{};
                ans.requestId = ask->requestId;
                ans.accept = 1;
                zB.Send(ans);
                opened = zA.WaitRaw(MSG_S2C_TRADE_STATE::TYPE, WAIT_MS).has_value() && zB.WaitRaw(MSG_S2C_TRADE_STATE::TYPE, WAIT_MS).has_value();
            }
        }
        TradeView seen;
        if (opened)
        {
            MSG_C2S_TRADE_OFFER offer{};
            offer.slot = 1;
            offer.count = 1;
            offer.itemId = DAGGER;
            zA.Send(offer);
            zB.WaitRaw(MSG_S2C_TRADE_STATE::TYPE, WAIT_MS, [&](const Packet& p) {
                const TradeView v = ParseTrade(p);
                if (!v.ok || v.theirs.count != 1)
                {
                    seen.bytes = v.bytes;   // 무엇을 받았나는 남긴다
                    return false;
                }
                seen = v;
                return true;
            });
        }
        const bool rowOk = seen.ok && seen.theirs.count == 1 && seen.theirs.rows.size() == 1 && seen.theirs.rows[0].first == 1 &&
                           seen.theirs.rows[0].second == Cell{ DAGGER, 1, 3 };
        T(5, pre && opened && rowOk,
          std::string("A 가 칸 1(낡은 단검 +3)을 올림 → B 가 받은 거래창 ") + S(static_cast<int64_t>(seen.bytes)) + "B · 상대 쪽 " +
              (seen.ok ? S(seen.theirs.count) + "줄" + (seen.theirs.rows.empty() ? std::string() : " 첫 줄 칸 " + S(seen.theirs.rows[0].first) + "=" + Show(seen.theirs.rows[0].second))
                       : std::string("(498B 판으로 못 읽음)")) +
              " (기대 498B · 1줄 · 칸 1=4x1+3)" + Pre(pre && opened, pre ? "거래창이 안 열림" : preWhy));

        if (opened)
            Reject(5, zA, smithA, 1, DAGGER, 3, R_IN_TRADE, 3, "거래창에 올린 칸 1(+3) level 3 · 돈 그대로");
        else
            T(5, false, "IN_TRADE" + Pre(false, pre ? "거래창이 안 열림" : preWhy));

        bool lockedMoney = false;
        if (opened)
        {
            Beat();
            MSG_C2S_TRADE_MONEY m{};
            m.amount = 9250;
            zA.Send(m);
            lockedMoney = zA.WaitRaw(MSG_S2C_TRADE_STATE::TYPE, WAIT_MS, [](const Packet& p) { return ParseTrade(p).mineMoney == 9250; }).has_value();
        }
        if (lockedMoney)
            Reject(5, zA, smithA, 0, VENOM, 1, R_NOT_ENOUGH_MONEY, 1, "거래창에 돈 9250 을 올려 쓸 수 있는 돈 50 · 칸 0(독니검 +1) level 1 · 비용 200");
        else
            T(5, false, "NOT_ENOUGH_MONEY" + Pre(false, opened ? "거래창에 돈 9250 이 안 올라감" : "거래창이 안 열림"));

        std::optional<MSG_S2C_TRADE_END> endA, endB;
        std::optional<Packet> slotB, slotA;
        std::optional<MSG_S2C_MONEY> moneyA, moneyB;
        if (opened)
        {
            Drop(zA);
            Drop(zB);
            Beat();
            zA.Send(MSG_C2S_TRADE_COMMIT{});
            zB.Send(MSG_C2S_TRADE_COMMIT{});
            endA = zA.WaitFor<MSG_S2C_TRADE_END>(WAIT_MS);
            endB = zB.WaitFor<MSG_S2C_TRADE_END>(WAIT_MS);
            slotB = zB.WaitRaw(MSG_S2C_INVENTORY_SLOT::TYPE, WAIT_MS, [](const Packet& p) { return p.bytes.size() >= 6 && Get<uint16_t>(p.bytes, 4) == 0; });
            slotA = zA.WaitRaw(MSG_S2C_INVENTORY_SLOT::TYPE, WAIT_MS, [](const Packet& p) { return p.bytes.size() >= 6 && Get<uint16_t>(p.bytes, 4) == 1; });
            moneyA = zA.WaitFor<MSG_S2C_MONEY>(WAIT_MS);
            moneyB = zB.WaitFor<MSG_S2C_MONEY>(WAIT_MS);
        }
        const uint8_t DONE = static_cast<uint8_t>(TradeEnd::DONE);
        const SlotMsg sb0 = slotB ? ParseSlot(*slotB) : SlotMsg{};
        const SlotMsg sa1 = slotA ? ParseSlot(*slotA) : SlotMsg{};
        T(5, opened && endA && endB && endA->reason == DONE && endB->reason == DONE && sb0.ok && sb0.cell == Cell{ DAGGER, 1, 3 } &&
                 sa1.ok && sa1.cell == Cell{ 0, 0, 0 } && moneyA && moneyA->money == 50 && moneyB && moneyB->money == 9250,
          "둘 다 교환하기 → 끝 사유 " + S(endA ? endA->reason : -1) + "," + S(endB ? endB->reason : -1) + " · B 칸 0 " +
              (slotB ? S(static_cast<int64_t>(sb0.bytes)) + "B " + (sb0.ok ? Show(sb0.cell) : std::string("-")) : std::string("안 옴")) + " · A 칸 1 " +
              (slotA ? S(static_cast<int64_t>(sa1.bytes)) + "B " + (sa1.ok ? Show(sa1.cell) : std::string("-")) : std::string("안 옴")) + " · A 돈 " +
              S(moneyA ? moneyA->money : -1) + " · B 돈 " + S(moneyB ? moneyB->money : -1) +
              " (기대 DONE(0) 둘 · 15B 4x1+3 · 15B 0x0+0 · 50 · 9250)" + Pre(opened, pre ? "거래창이 안 열림" : preWhy));

        bool okB = false;
        Cells dbB;
        int64_t aSlot1Item = -2, aSlot1Enh = -2, mA = -1, mB = -1;
        const bool saved = WaitDb([&] {
            dbB = DbCells(db, idB, okB);
            const auto r = db.Row(GAME_DB, "SELECT item_id, enhance FROM inventory WHERE character_id=" + S(idA) + " AND slot=1;");
            aSlot1Item = r.size() == 2 ? std::atoll(r[0].c_str()) : -1;   // 줄 없음 = -1 (빈 칸으로 본다)
            aSlot1Enh = r.size() == 2 ? std::atoll(r[1].c_str()) : -1;
            mA = DbMoney(db, idA);
            mB = DbMoney(db, idB);
            const bool aEmpty = (aSlot1Item == 0 && aSlot1Enh == 0) || (r.empty() && okB);
            return okB && dbB == Cells{ { 0, { DAGGER, 1, 3 } } } && aEmpty && mA == 50 && mB == 9250;
        }, DB_WAIT_MS);
        T(5, saved, "DB B " + ShowDb(dbB, okB) + " · A 칸 1 item_id " + S(aSlot1Item) + " enhance " + S(aSlot1Enh) + " · 돈 A " + S(mA) + " · B " + S(mB) +
                    " (기대 B 0=4x1+3 · A 칸 1 item_id 0 enhance 0(줄 없음 −1 도 빔) · 50 · 9250)");
    }

    // ── T7 우편 막기 ──
    {
        std::optional<MSG_S2C_MAIL_RESULT> r;
        bool quiet = false;
        if (aOn)
        {
            Drop(zA);
            Beat();
            MSG_C2S_MAIL_SEND m{};
            char16_t to[CHAR_NAME_MAX_LEN];
            FreshCharacterName(to);   // 글자 규칙만 맞으면 된다 — 칸 검사가 이름 찾기 왕복보다 먼저(MailSystem.cpp BeginSend)
            std::memcpy(m.toName, to, sizeof(m.toName));
            const std::u16string title = u"강화";
            for (size_t i = 0; i < title.size(); ++i)
                m.title[i] = title[i];
            m.itemCount = 1;
            m.items[0].slot = 2;
            m.items[0].count = 1;
            m.items[0].itemId = FANG;
            zA.Send(m);
            r = zA.WaitFor<MSG_S2C_MAIL_RESULT>(SEND_WAIT_MS, [](const MSG_S2C_MAIL_RESULT& x) { return x.action == MAIL_SEND; });
            quiet = zA.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, QUIET_MS).empty() & zA.Collect(MSG_S2C_MONEY::TYPE, 0).empty();
        }
        const int64_t mails = DbInt(db, GAME_DB, "SELECT COUNT(*) FROM character_mail WHERE from_character_id=" + S(idA) + ";");
        T(7, aOn && r && r->result == MAIL_ENHANCED && quiet && mails == 0,
          "A(정식) 칸 2(엄니 단검 +3) 첨부 → 결과 " + S(r ? r->result : -1) + " (기대 ENHANCED 27) · 칸 · 돈 패킷 " + (quiet ? "없음" : "옴") + " · A 가 보낸 우편 줄 " + S(mails) +
              " (기대 0)" + Pre(aOn, aOnWhy));
    }

    // 우편 한 통 — 칸 하나를 첨부해 보낸다(돌려보냄 2 의 새 칸들)
    auto sendMail = [](Bot& bot, const char16_t* toName, uint16_t slot, int32_t itemId) {
        Beat();
        MSG_C2S_MAIL_SEND m{};
        std::memcpy(m.toName, toName, sizeof(m.toName));
        const std::u16string title = u"강화";
        for (size_t i = 0; i < title.size(); ++i)
            m.title[i] = title[i];
        m.itemCount = 1;
        m.items[0].slot = slot;
        m.items[0].count = 1;
        m.items[0].itemId = itemId;
        bot.Send(m);
    };
    auto isSend = [](const MSG_S2C_MAIL_RESULT& x) { return x.action == MAIL_SEND; };

    // ── T7 우편 막기 — 경계 +1 (돌려보냄 2 · BeginSend 6-2 의 `> 0` → `> 1` 을 잡는 칸) ──
    //   A 돈 50 < 수수료 100 — `> 1` 이면 6-2 를 지나 8단계 NOT_ENOUGH_MONEY 가 온다(27 이 아니다)
    {
        std::optional<MSG_S2C_MAIL_RESULT> r;
        bool quiet = false;
        if (aOn)
        {
            Drop(zA);
            char16_t to[CHAR_NAME_MAX_LEN];
            FreshCharacterName(to);   // 글자 규칙만 맞으면 된다 — 6-2 가 이름 찾기보다 먼저
            sendMail(zA, to, 0, VENOM);
            r = zA.WaitFor<MSG_S2C_MAIL_RESULT>(SEND_WAIT_MS, isSend);
            quiet = zA.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, QUIET_MS).empty() & zA.Collect(MSG_S2C_MONEY::TYPE, 0).empty();
        }
        const int64_t mails = DbInt(db, GAME_DB, "SELECT COUNT(*) FROM character_mail WHERE from_character_id=" + S(idA) + ";");
        T(7, aOn && r && r->result == MAIL_ENHANCED && quiet && mails == 0,
          "A(정식) 칸 0(독니검 +1 — 경계 바로 위) 첨부 → 결과 " + S(r ? r->result : -1) + " (기대 ENHANCED 27) · 칸 · 돈 패킷 " + (quiet ? "없음" : "옴") + " · A 가 보낸 우편 줄 " +
              S(mails) + " (기대 0)" + Pre(aOn, aOnWhy));
    }

    // ── T7 우편 막기 — 이름 찾는 왕복 사이에 강화됨 (돌려보냄 2 · FinishSend 다시 대조의 `> 0` → `> 1` 을 잡는 칸 · 머리 주석 ①~④) ──
    Bot zH;
    {
        Person h;
        const bool madeH = Make(h, sb);
        const int64_t idH = h.id;
        std::string errH;
        const bool seededH = madeH && db.Exec(GAME_DB,
            "INSERT INTO characters (character_id,x,y,map_id,level,exp,hp,mp,money,owner_zone,owner_seq) VALUES "
            "(" + S(idH) + ",46,16,0,1,0,-1,-1,1000,0,0) "
            "ON DUPLICATE KEY UPDATE x=VALUES(x), y=VALUES(y), map_id=0, hp=-1, mp=-1, money=VALUES(money);\n"
            "DELETE FROM inventory WHERE character_id=" + S(idH) + ";\n"
            "INSERT INTO inventory (character_id, slot, item_id, count) VALUES (" + S(idH) + ",0," + S(DAGGER) + ",1);\n", &errH);
        std::string whyH;
        std::optional<Entered> inH;
        if (seededH)
            inH = EnterTicket(zH, h, port, whyH);
        const int32_t smithH = inH ? FindNpc(zH, SMITH) : 0;
        if (inH)
            g_bots.push_back(&zH);   // 끝까지 둔다 — Beat · [T18] 받은 결과 수 · 연결 유지가 같은 목록을 본다
        const Cells wantH0 = { { 0, { DAGGER, 1, 0 } } };
        const bool hReady = inH && inH->listOk && inH->bag == wantH0 && inH->money == 1000 && At(*inH, 46, 16) && smithH != 0;
        Check(hReady, "T7 왕복 준비 — H 만들기 " + (madeH ? std::string("OK") : h.note) + " · 심기 " + (seededH ? "OK" : Tail(errH, 200)) + " · 입장 " + Where(inH) +
                          (inH ? " " + ShowList(*inH) + " · 돈 " + S(inH->money) : " " + whyH) + " · 대장장이 " + S(smithH) + " (기대 (46,16) · 0=4x1+0 · 1000)");

        RosterLock lock(db);
        bool held = false, blocked = false, early = false, stillHeld = false, released = false;
        Answer an;
        std::optional<MSG_S2C_MAIL_RESULT> r;
        bool quiet = false;
        const ULONGLONG t0 = ::GetTickCount64();
        int64_t waitMs = -1;
        if (hReady)
        {
            Drop(zH);
            held = lock.Start() && WaitDb([&] { return DbInt(db, GAME_DB, ROSTER_HELD_SQL) == 1; }, 3000);   // ① 쥐었다 — LOCK TABLES 다음 문장(SLEEP)에 와 있다
        }
        if (held)
        {
            sendMail(zH, a.name, 0, DAGGER);
            blocked = WaitDb([&] { return DbInt(db, GAME_DB, ROSTER_WAIT_SQL) >= 1; }, 3000);   // ② 존의 찾기 문장이 잠금을 기다린다
            waitMs = static_cast<int64_t>(::GetTickCount64() - t0);
        }
        if (blocked)
        {
            SendEnhance(zH, smithH, 0, DAGGER, 0);   // ③ 왕복 사이에 칸 0 을 +1 로
            an = Await(zH, 1);
            early = zH.WaitFor<MSG_S2C_MAIL_RESULT>(50, isSend).has_value();   // 풀기 전에 우편 답이 왔으면 잠금이 찾기를 못 막은 것
            stillHeld = DbInt(db, GAME_DB, ROSTER_HELD_SQL) == 1;
        }
        if (hReady)
            released = lock.Release();   // ④ 끊어서 푼다 — 찾기 회신은 이 뒤에만 온다
        if (blocked && !early)
        {
            Beat();
            r = zH.WaitFor<MSG_S2C_MAIL_RESULT>(SEND_WAIT_MS, isSend);
            quiet = zH.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, QUIET_MS).empty() & zH.Collect(MSG_S2C_MONEY::TYPE, 0).empty();
        }
        const bool enhanced = an.results.size() == 1 && IsResult(an, 0, R_SUCCESS, 0, 1) && an.cells.size() == 1 && an.cells[0].first == 0 &&
                              an.cells[0].second == Cell{ DAGGER, 1, 1 } && an.money.size() == 1 && an.money[0] == 900;
        const bool order = held && blocked && enhanced && !early && stillHeld && released;
        std::string orderNote = std::string("① 잠금 쥠 ") + (held ? "예" : "아니오") + " · ② 찾기가 잠금 대기 " + (blocked ? "예 (" + S(waitMs) + "ms)" : "아니오") +
                                " · ③ 강화 " + Show(an) + " · 풀기 전 우편 답 " + (early ? "옴" : "없음") + " · 그때 잠금 " + (stillHeld ? "쥐어 있음" : "없음") +
                                " · ④ 끊어서 풂 " + (released ? "예" : "아니오");
        T(7, order, "왕복 사이 강화 준비 — " + orderNote + " (기대 예 · 예 · SUCCESS 칸 0 단계 1 · 0=4x1+1 · 돈 900 · 없음 · 쥐어 있음 · 예)" +
                        Pre(hReady, "H 준비 실패"));
        const int64_t mailsH = DbInt(db, GAME_DB, "SELECT COUNT(*) FROM character_mail WHERE from_character_id=" + S(idH) + ";");
        T(7, order && r && r->result == MAIL_ENHANCED && quiet && mailsH == 0,
          "H(정식) 칸 0(낡은 단검 +0)을 A 에게 첨부 → 이름 찾는 사이 +1 로 강화 → 결과 " + S(r ? r->result : -1) + " (기대 ENHANCED 27 — 다시 대조) · 칸 · 돈 패킷 " +
              (quiet ? "없음" : "옴") + " · H 가 보낸 우편 줄 " + S(mailsH) + " (기대 0)" + Pre(order, "왕복 차례를 못 만듦"));
        bool okH = false;
        Cells dbH;
        int64_t moneyH = -1;
        const bool savedH = WaitDb([&] {
            dbH = DbCells(db, idH, okH);
            moneyH = DbMoney(db, idH);
            return okH && dbH == Cells{ { 0, { DAGGER, 1, 1 } } } && moneyH == 900;
        }, DB_WAIT_MS);
        T(7, order && savedH, "DB H " + ShowDb(dbH, okH) + " · 돈 " + S(moneyH) + " (기대 0=4x1+1 · 900 — 칸 · 수수료 안 나감)" + Pre(order, "왕복 차례를 못 만듦"));
    }

    // ── T13 거절 사유 전부 — A 몫 ──
    if (aOn)
    {
        Reject(13, zA, NO_SUCH_ACTOR, 2, FANG, 3, R_NO_NPC, 3, "NPC 번호 0x7FFFFFFF · A 칸 2(+3)");
        Reject(13, zA, smithA, 500, FANG, 0, R_BAD_SLOT, 0, "창고 칸 500");
        Reject(13, zA, smithA, 999, FANG, 0, R_BAD_SLOT, 0, "칸 999");
        Reject(13, zA, smithA, 19, FANG, 0, R_BAD_SLOT, 0, "빈 칸 19");
        Reject(13, zA, smithA, 2, VENOM, 3, R_ITEM_CHANGED, 3, "칸 2(엄니 단검)에 itemId 31");
        Reject(13, zA, smithA, 2, FANG, 2, R_LEVEL_CHANGED, 3, "칸 2(+3)에 level 2");
        Reject(13, zA, smithA, 100, POTION, 0, R_NOT_EQUIP, 0, "칸 100 금창약");
    }
    else
        T(13, false, "A 몫(NO_NPC · BAD_SLOT 셋 · ITEM_CHANGED · LEVEL_CHANGED · NOT_EQUIP)" + Pre(false, aOnWhy));

    // ── T11 돈이 모자람 ──
    {
        const bool pre = inC && smithC != 0;
        Answer an;
        if (pre)
        {
            Drop(zC);
            SendEnhance(zC, smithC, 0, DAGGER, 0);
            an = Await(zC, 1);
        }
        T(11, pre && IsResult(an, 0, R_SUCCESS, 0, 1) && an.cells.size() == 1 && an.cells[0].first == 0 && an.cells[0].second == Cell{ DAGGER, 1, 1 } &&
                  an.money.size() == 1 && an.money[0] == 50 && QuietAfter(an),
          "C 칸 0(+0) level 0 → " + Show(an) + " (기대 SUCCESS 단계 1 · 0=4x1+1 · 돈 150→50)" + Pre(pre, inC ? "C 에게 대장장이가 안 보임" : "C 입장 못 함"));
        if (pre)
            Reject(11, zC, smithC, 1, DAGGER, 1, R_NOT_ENOUGH_MONEY, 1, "C 칸 1(+1 · 비용 200) · 돈 50 그대로");
        else
            T(11, false, "NOT_ENOUGH_MONEY" + Pre(false, inC ? "C 에게 대장장이가 안 보임" : "C 입장 못 함"));
    }

    // ── T4 정리가 강화를 두 벌로 만들거나 없애지 않음 ──
    {
        const Cells wantF = { { 0, { DAGGER, 1, 3 } }, { 1, { DAGGER, 1, 0 } }, { 2, { FANG, 1, 0 } } };
        Slots s1, s2;
        if (inF)
        {
            Drop(zF);
            Beat();
            zF.Send(MSG_C2S_INVENTORY_SORT{});
            s1 = SlotsFor(zF, ANSWER_MS);
        }
        T(4, inF && s1.packets == 3 && s1.bad == 0 && s1.cells == wantF,
          "F [엄니 +0 · 단검 +3 · 단검 +0] 정리 → " + Show(s1) + " (기대 3장 " + Show(wantF) + ")" + Pre(inF.has_value(), "F 입장 못 함"));
        bool okF = false;
        Cells dbF;
        const bool saved = WaitDb([&] {
            dbF = DbCells(db, idF, okF);
            return okF && dbF == wantF;
        }, DB_WAIT_MS);
        std::multiset<std::pair<int, int>> pairs;
        for (const auto& [slot, c] : dbF)
            pairs.insert({ c.item, c.enhance });
        const std::multiset<std::pair<int, int>> wantPairs = { { DAGGER, 3 }, { DAGGER, 0 }, { FANG, 0 } };
        T(4, saved && pairs == wantPairs, "DB F " + ShowDb(dbF, okF) + " · (아이템, 단계) 묶음 " + S(static_cast<int64_t>(pairs.size())) + "개 (기대 " + Show(wantF) +
                                              " · {(4,3),(4,0),(30,0)} 그대로)");
        if (inF)
        {
            Drop(zF);
            Beat();
            zF.Send(MSG_C2S_INVENTORY_SORT{});
            s2 = SlotsFor(zF, ANSWER_MS);
        }
        T(4, inF && s2.packets == 0, "한 번 더 정리 → " + Show(s2) + " (기대 0장 — 바뀐 칸 없음)" + Pre(inF.has_value(), "F 입장 못 함"));
    }

    // ── T8 버리기 막기 ──
    {
        std::optional<MSG_S2C_ITEM_DISCARD_FAIL> f;
        size_t ground = 0, cells = 0;
        if (inF)
        {
            Drop(zF);
            zF.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 0);
            Beat();
            MSG_C2S_ITEM_DISCARD d{};
            d.slot = 0;
            d.count = 1;
            d.itemId = DAGGER;
            zF.Send(d);
            f = zF.WaitFor<MSG_S2C_ITEM_DISCARD_FAIL>(ANSWER_MS);
            ground = zF.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, QUIET_MS).size();
            cells = zF.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, 0).size();
        }
        T(8, inF && f && f->reason == DISCARD_ENHANCED && f->slot == 0 && ground == 0 && cells == 0,
          "F 칸 0(낡은 단검 +3) 버리기 → 거절 " + (f ? "사유 " + S(f->reason) + " 칸 " + S(f->slot) : std::string("안 옴")) + " · 땅 CREATE " + S(static_cast<int64_t>(ground)) +
              " · 칸 패킷 " + S(static_cast<int64_t>(cells)) + " (기대 ENHANCED 6 · 칸 0 · 0 · 0)" + Pre(inF.has_value(), "F 입장 못 함"));
        Slots s;
        std::optional<MSG_S2C_ITEM_DISCARD_FAIL> f2;
        size_t ground2 = 0;
        if (inF)
        {
            Drop(zF);
            Beat();
            MSG_C2S_ITEM_DISCARD d{};
            d.slot = 1;
            d.count = 1;
            d.itemId = DAGGER;
            zF.Send(d);
            s = SlotsFor(zF, ANSWER_MS);
            ground2 = zF.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, QUIET_MS).size();
            f2 = zF.WaitFor<MSG_S2C_ITEM_DISCARD_FAIL>(0);
        }
        T(8, inF && !f2 && s.packets == 1 && s.bad == 0 && At(s.cells, 1) == Cell{ 0, 0, 0 } && ground2 == 1,
          "대조 — 칸 1(낡은 단검 +0) 버리기 → " + Show(s) + " · 땅 CREATE " + S(static_cast<int64_t>(ground2)) + " · 거절 " + (f2 ? "옴 " + S(f2->reason) : std::string("없음")) +
              " (기대 1장 1=0x0+0 · 1 · 없음)" + Pre(inF.has_value(), "F 입장 못 함"));
    }

    // ── T8 버리기 막기 — 경계 +1 (돌려보냄 2 · CheckDiscard 의 `> 0` → `> 1` 을 잡는 칸) ──
    //   C 칸 1 = 심은 낡은 단검 +1(T11 의 NOT_ENOUGH_MONEY 로 그대로). C 는 이 뒤 칸에 안 나온다
    {
        std::optional<MSG_S2C_ITEM_DISCARD_FAIL> f;
        size_t ground = 0, cells = 0;
        if (inC)
        {
            Drop(zC);
            zC.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 0);   // 위 대조 칸에서 F 가 버린 단검(C 시야 안)
            Beat();
            MSG_C2S_ITEM_DISCARD d{};
            d.slot = 1;
            d.count = 1;
            d.itemId = DAGGER;
            zC.Send(d);
            f = zC.WaitFor<MSG_S2C_ITEM_DISCARD_FAIL>(ANSWER_MS);
            ground = zC.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, QUIET_MS).size();
            cells = zC.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, 0).size();
        }
        T(8, inC && f && f->reason == DISCARD_ENHANCED && f->slot == 1 && ground == 0 && cells == 0,
          "C 칸 1(낡은 단검 +1 — 경계 바로 위) 버리기 → 거절 " + (f ? "사유 " + S(f->reason) + " 칸 " + S(f->slot) : std::string("안 옴")) + " · 땅 CREATE " +
              S(static_cast<int64_t>(ground)) + " · 칸 패킷 " + S(static_cast<int64_t>(cells)) + " (기대 ENHANCED 6 · 칸 1 · 0 · 0)" + Pre(inC.has_value(), "C 입장 못 함"));
    }

    // ── T6 창고에서 단계가 따라감 (+ T13 NOT_SMITH) ──
    {
        const bool pre = inE && keeperE != 0;
        const std::string preWhy = inE ? "E 에게 주모가 안 보임" : "E 입장 못 함";
        Listed l0, l1;
        Slots put, take;
        if (pre)
        {
            StorageOpen(zE, keeperE);
            l0 = ReadStorageList(zE, WAIT_MS);
            Drop(zE);
            Beat();
            MSG_C2S_STORAGE_PUT m{};
            m.npcActorId = keeperE;
            m.slot = 0;
            m.count = 1;
            m.itemId = DAGGER;
            zE.Send(m);
            put = SlotsFor(zE, ANSWER_MS);
        }
        T(6, pre && l0.ok && l0.count == 0 && put.packets == 2 && put.bad == 0 && At(put.cells, 0) == Cell{ 0, 0, 0 } && At(put.cells, ST_FIRST) == Cell{ DAGGER, 1, 2 },
          "E 가 주모에게 칸 0(낡은 단검 +2) 맡김 — 처음 " + Show(l0) + " → " + Show(put) + " (기대 0줄 · 2장 0=0x0+0 · 500=4x1+2)" + Pre(pre, preWhy));
        if (pre)
        {
            StorageOpen(zE, keeperE);
            l1 = ReadStorageList(zE, WAIT_MS);
        }
        T(6, pre && l1.ok && l1.count == 1 && l1.bytes == LIST_HEAD + ROW_BYTES && l1.bytes <= STORAGE_LIST_MAX && At(l1.cells, ST_FIRST) == Cell{ DAGGER, 1, 2 },
          "다시 열기 → " + Show(l1) + " (기대 17B(226B 이하 · 11B 줄) · 1줄 500=4x1+2)" + Pre(pre, preWhy));
        bool okE = false;
        Cells dbE;
        const bool saved = WaitDb([&] {
            dbE = DbCells(db, idE, okE);
            return okE && dbE == Cells{ { ST_FIRST, { DAGGER, 1, 2 } } };
        }, DB_WAIT_MS);
        T(6, saved, "DB E " + ShowDb(dbE, okE) + " (기대 500=4x1+2 만 — 가방 칸 0 빔)");
        if (pre)
        {
            Drop(zE);
            Beat();
            MSG_C2S_STORAGE_TAKE m{};
            m.npcActorId = keeperE;
            m.slot = ST_FIRST;
            m.count = 1;
            m.itemId = DAGGER;
            zE.Send(m);
            take = SlotsFor(zE, ANSWER_MS);
        }
        T(6, pre && take.packets == 2 && take.bad == 0 && At(take.cells, ST_FIRST) == Cell{ 0, 0, 0 } && At(take.cells, 0) == Cell{ DAGGER, 1, 2 },
          "500 에서 찾음 → " + Show(take) + " (기대 2장 500=0x0+0 · 0=4x1+2)" + Pre(pre, preWhy));
        if (pre)
            Reject(13, zE, keeperE, 0, DAGGER, 2, R_NOT_SMITH, 2, "E 가 주모(강화 안 함) 번호로 · 칸 0(+2)");
        else
            T(13, false, "NOT_SMITH" + Pre(false, preWhy));
    }

    // ── T13 거절 사유 전부 — D 몫(반경 밖 → 쓰러짐) ──
    {
        const bool pre = inD && smithD != 0;
        const std::string preWhy = inD ? "D 에게 대장장이가 안 보임" : "D 입장 못 함";
        if (pre)
            Reject(13, zD, smithD, 0, DAGGER, 0, R_NOT_IN_REACH, 0, "D (54,16) 대장장이에서 12칸(반경 10 밖 · 같은 섹터 — 머리 주석 ①)");
        else
            T(13, false, "NOT_IN_REACH" + Pre(false, preWhy));
        bool admin = false;
        if (pre)
        {
            admin = zD.BecomeAdmin(WAIT_MS);
            zD.Chat(u"/die");
            Idle(zD, 500);
        }
        if (pre && admin)
            Reject(13, zD, smithD, 0, DAGGER, 0, R_DEAD, 0, "D 가 /gm · /die 뒤");
        else
            T(13, false, "DEAD" + Pre(false, pre ? "D 운영자 켜기 실패" : preWhy));
    }
    {
        std::string got, want;
        bool same = true;
        for (int r = R_DEAD; r < RESULTS; ++r)
        {
            got += (got.empty() ? "" : " · ") + std::string(RESULT_NAME[r]) + " " + S(g_got[r]);
            want += (want.empty() ? "" : " · ") + S(WANT_REJECTED[r]);
            same = same && g_got[r] == WANT_REJECTED[r];
        }
        T(13, same && g_stray == 0, "받은 거절 수 " + got + " (기대 " + want + ") · 엉뚱한 결과 " + S(g_stray));
    }

    // ── T15 망가진 단계 불러오기 ──
    {
        const auto inG = EnterDev(zG, port, idG);
        const double bad1 = set.Metric(mon, "mmo_inv_load_skipped_total{reason=\"bad_enhance\"}", -1);
        const Cells wantG = { { 0, { DAGGER, 1, 0 } }, { 1, { DAGGER, 1, 3 } }, { 100, { POTION, 3, 0 } } };
        T(15, inG && inG->listOk && inG->bag == wantG && At(*inG, 42, 18),
          "G 입장 " + Where(inG) + " — " + (inG ? ShowList(*inG) : std::string("못 들어감")) + " (기대 11B 줄 " + Show(wantG) + " — 0 의 99 는 20 넘어 0 · 100 금창약은 장비 아니라 0 · 1 은 그대로)");
        T(15, bad1 - badEnh0 == 2, "mmo_inv_load_skipped_total{reason=\"bad_enhance\"} " + S(static_cast<int64_t>(badEnh0)) + " → " + S(static_cast<int64_t>(bad1)) +
                                       " (기대 +2 · 없으면 -1) · 아이템 셋 다 들어옴 " + (inG && inG->listOk && inG->listCount == 3 ? "예" : "아니오"));
    }

    // ── T14 짧은 요청 ──
    {
        const double errors0 = set.MetricSum(mon, "mmo_packet_errors_total", -1);
        bool quiet = false;
        if (aOn)
        {
            Drop(zA);
            Beat();
            const std::string b = EnhanceBytes(smithA, 0, VENOM, 1, REQ_BYTES - 1);   // 14B — 머리의 크기도 14
            zA.SendRaw(b.data(), b.size());
            quiet = zA.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, QUIET_MS).empty() & zA.Collect(MSG_S2C_MONEY::TYPE, 0).empty() & zA.Collect(RESULT_TYPE, 0).empty();
        }
        const double errors = set.MetricSum(mon, "mmo_packet_errors_total", -1);
        T(14, aOn && quiet && errors0 >= 0 && errors == errors0 + 1,
          std::string("종류 1150 을 14B 로 → 결과 · 칸 · 돈 패킷 ") + (quiet ? "없음" : "옴") + " · 존 오류 수 " + S(static_cast<int64_t>(errors0)) + " → " +
              S(static_cast<int64_t>(errors)) + " (기대 +1)" + Pre(aOn, aOnWhy));
    }

    // ── T18 지표 대조와 지나간 양 ──
    {
        const Metrics m = set.Read(mon);
        auto val = [&](const std::string& k) {
            const auto it = m.find(k);
            return it == m.end() ? -1.0 : it->second;
        };
        auto tried = [](int level, const char* result) {
            return "mmo_enhance_tried_total{level=\"" + S(level) + "\",result=\"" + result + "\"}";
        };
        int triedLines = 0;
        double triedOther = 0;
        for (const auto& [k, v] : m)
        {
            if (k.compare(0, 24, "mmo_enhance_tried_total{") != 0)
                continue;
            ++triedLines;
            if (k != tried(1, "success") && k != tried(2, "fail") && k != tried(3, "success"))
                triedOther += v;
        }
        const double t1s = val(tried(1, "success")), t2f = val(tried(2, "fail")), t3s = val(tried(3, "success"));
        const int botOther = [&] {
            int n = 0;
            for (const auto& [k, v] : g_tried)
                if (k != std::make_pair(1, 0) && k != std::make_pair(2, 1) && k != std::make_pair(3, 0))
                    n += v;
            return n;
        }();
        T(18, t1s == L1_SUCCESS && t2f == 1 && t3s == 1 && triedOther == 0 && triedLines == LEVEL_CAP * 2 &&
                  g_tried[{ 1, 0 }] == L1_SUCCESS && g_tried[{ 2, 1 }] == 1 && g_tried[{ 3, 0 }] == 1 && botOther == 0,
          "존 tried 1·성공 " + S(static_cast<int64_t>(t1s)) + " · 2·실패 " + S(static_cast<int64_t>(t2f)) + " · 3·성공 " + S(static_cast<int64_t>(t3s)) + " · 나머지 합 " +
              S(static_cast<int64_t>(triedOther)) + " (읽은 줄 " + S(triedLines) + " · 기대 40 = 20단계 × 2) / 봇이 받은 결과 " + S(g_tried[{ 1, 0 }]) + " · " + S(g_tried[{ 2, 1 }]) +
              " · " + S(g_tried[{ 3, 0 }]) + " · 나머지 " + S(botOther) + " (기대 " + S(L1_SUCCESS) + " · 1 · 1 · 0 — 1단계 성공 = T1 · T10 · T11 · T7 H)");
        const double spent = val("mmo_enhance_money_spent_total");
        T(18, spent == static_cast<double>(SPENT_ALL), "mmo_enhance_money_spent_total " + S(static_cast<int64_t>(spent)) + " (기대 900 = 100 + 200 + 300 + 100 + 100 + 100(T7 H) · 없으면 -1)");
        std::string diff;
        int rejLines = 0;
        bool rejOk = true;
        for (int r = R_DEAD; r < RESULTS; ++r)
        {
            const double v = val(std::string("mmo_enhance_rejected_total{reason=\"") + REJECT_LABEL[r] + "\"}");
            rejLines += v >= 0 ? 1 : 0;
            rejOk = rejOk && v == WANT_REJECTED[r] && g_got[r] == WANT_REJECTED[r];
            diff += (diff.empty() ? "" : " · ") + std::string(REJECT_LABEL[r]) + " " + S(static_cast<int64_t>(v)) + "/" + S(g_got[r]);
        }
        T(18, rejOk && rejLines == RESULTS - 2, "존 rejected / 봇이 받은 거절 — " + diff + " (기대 T13 의 수 · 읽은 줄 " + S(rejLines) + " · 기대 11)");
        const double discardEnh = val("mmo_inv_discard_rejected_total{reason=\"enhanced\"}");
        T(18, discardEnh - discardEnh0 == 2, "mmo_inv_discard_rejected_total{reason=\"enhanced\"} " + S(static_cast<int64_t>(discardEnh0)) + " → " + S(static_cast<int64_t>(discardEnh)) +
                                              " (기대 +2 = T8 F 칸 0(+3) · C 칸 1(+1) · 없으면 -1)");
        int received = 0;
        for (Bot* b : g_bots)
            received += b->Count(RESULT_TYPE);
        T(18, g_sent == received && g_sent == SENT_ALL, "보낸 강화 요청(짧은 것 뺌) " + S(g_sent) + " = 받은 결과 " + S(received) + " (기대 " + S(SENT_ALL) + " = " + S(SENT_ALL) + ")");
        const double dbFailed = set.MetricSum(mon, "mmo_db_failed_total", -1);
        T(18, dbFailed == 0, "mmo_db_failed_total " + S(static_cast<int64_t>(dbFailed)) + " (기대 0)");
        int mismatch = 0;
        std::string notes, cut;
        const char* names = "ABCDEFGH";   // H = T7 왕복 칸(돌려보냄 2)
        for (size_t i = 0; i < g_bots.size(); ++i)
        {
            mismatch += g_bots[i]->SizeMismatch();
            notes += g_bots[i]->MismatchNote();
            Idle(*g_bots[i], 20);
            if (g_bots[i]->Closed())
                cut += names[i];
        }
        T(18, mismatch == 0, "크기가 어긋난 패킷 0 — " + S(mismatch) + " " + notes);
        T(18, cut.empty() && g_bots.size() == 8 && set.Alive(ZONE), "끝까지 " +S(static_cast<int64_t>(g_bots.size())) + "봇 연결 유지 (기대 8 · 끊긴 봇 " + (cut.empty() ? std::string("없음") : cut) + ") · 존 서버 살아 있음 " + (set.Alive(ZONE) ? "예" : "아니오"));
    }

    for (Bot* b : g_bots)
        b->Close();
    return Finish(sb, set);
}
