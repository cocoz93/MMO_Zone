// 봇 테스트 — 보호구 · 장신구 착용 칸 (주요 테스트 · 12-17 설계 「보호구 · 장신구 착용 칸 설계」 5절).
//   깨지면: 끼우기 · 빼기는 가방 칸과 착용 칸 사이에서 아이템을 옮기는 길이라 틀리면 아이템이 두 벌이 되거나 사라진다 · 다시 접속하면 끼운 것이 빠진다(저장) ·
//           불러올 때 부위가 안 맞는 줄이 게임에 들어오거나 DB 에서 지워진다 · 강화한 투구가 공격력을 올린다
//   칸 머리의 [T번호] = 설계 시험 목록 번호. 앞 칸이 실패해도 번호 칸은 건너뛰지 않고 「앞 단계 실패로 못 봄」을 붙여 [FAIL] 로 찍는다.
//     도중에 끝나도 끝(Finish)에서 아직 안 찍힌 번호를 모두 [FAIL] 로 찍는다(bot_item_enhance 꼴)
//   와이어는 기존 구조체 이름을 쓴다 — 이 건에서 크기가 안 바뀐다(C2S_EQUIP 10B · C2S_UNEQUIP 6B · EQUIP_FAIL 7B · MY_STATS 12B · 칸 15B).
//     새 값만 숫자로 쓴다 — EquipFail 8 WRONG_JOB · 9 LEVEL_TOO_LOW · 착용 칸 901~904(머리 · 몸통 · 발 · 장신구) · 지표 라벨.
//     이름으로 견주면 Protocol.h 와 같이 바뀌어 못 잡고, 구현 전에도 빌드돼야 한다
//   기대값은 격리 사본 표(ItemTable · LevelTable · EnhanceTable · SkillTable · BuffTable)에서 읽는다 — 9001~9004 의 수치는 [가정](자리표시)이라
//     표 값이 바뀌어도 시험이 그대로 맞게. 부위 · 직업 · 요구 레벨의 짜임(9001 = 직업 1 전용 머리 · 9002 = 요구 레벨 10 몸통 …)에는 시험 짜임이 기대므로
//     「[전제] 사본 표」 칸이 따로 본다. 아이템 표는 머리줄의 칸 이름으로 읽는다(옛 꼴 attack 칸이면 무기의 attack:add 로 읽는다 — 구현 전 판의 무기 기대용)
//   구현 전 서버: 표에 9001~9004 가 없어 심은 줄이 불러올 때 빠지고(unknown_item) 착용 칸이 900 하나라 901~904 줄도 빠진다(bad_slot)
//     → A 의 가방 칸 0 끼우기가 EMPTY(1) 로 거절 → [T5] 「시험 투구가 머리 칸(901)으로 감」 이 [FAIL]. 끝줄 「== bot_equip_parts n/m」 까지 간다
//   사람(모두 개발용 입장 · 맵 0 마을 · hp -1 · mp -1 · 존 서버 하나). 자리는 bot_item_enhance 가 실제로 들어가 본 자리(둘레 한 칸까지 안 막힘)를 그대로 썼다
//     A 직업 1 · 10레벨 (44,16)  가방 0:9001 · 1:9002 · 2:9003 · 3:9004 · 4:낡은 단검 · 5:엄니 단검 · 100:금창약×3 · 착용 900:독니검
//     B 직업 2 · 5레벨  (38,16)  가방 0:9001 · 1:9002 · 2:9003
//     C 직업 1 · 1레벨  (42,18)  착용 900:뱀왕의 지팡이 +2 하나뿐(옛 DB 꼴)
//     D 직업 1 · 10레벨 (54,16)  착용 901:9003 · 902:낡은 단검 · 904:9001 · 903:9003 (부위 불일치 셋)
//     E 직업 1 · 10레벨 (40,16) · 대장장이(42,16) 반경 안 · 돈 100000   가방 0:9001 +0 · 착용 900:낡은 단검 +2 · 903:9003 +3(DB 에 손으로)
//     F 직업 1 · 1레벨  (46,16)  지켜보는 사람 — A 와 2칸 · H 와 1칸(같은 섹터)
//     G 직업 1 · 10레벨 (67,40)  가방 0:9004 · 100:금창약×3
//     H 직업 1 · 1레벨  (45,16)  가방 0:9099 — T18 판의 사본 표에만 있는 번호(본 판에서는 안 들어온다)
//   차례: T17(존 하나 · 거부 16) → 심기 → 존 기동(T17 대조군) → C(T1) → D(T13) → F 입장 → A(T16 · T5 · T10 · T4 · T15 · T6 · 다시 끼움)
//         → A 나감 · 다시(T2) → A(T11) → A 나감(T3) → B(T7 · T8 · T9) → E(T12) → G(T14) → T19 → 존 끄기 → T18(9099 를 더한 표로 따로 띄운 판)
//   설계와 다르게 한 것 — 구현 단계가 알 것:
//     ① T11(버프 뒤 무기 바꾸기)을 A 의 다시 접속(T2) 뒤로 옮겼다. 이중공격은 30초 ×2 라 앞에 두면 T6 · 다시 끼움의 능력치 기대와
//        T2 의 「나가기 전과 같다」가 버프가 아직 걸렸나(시간)에 따라 갈린다. T2 뒤에 두면 그 뒤로 A 의 능력치를 보는 칸이 없다
//     ② T2 의 「다섯 칸을 다 끼운 뒤」 = T6 에서 다 뺀 것을 다시 끼운 상태(900:4 · 901:9001 · 902:9002 · 903:9003 · 904:9004 — 설계 그대로의 다섯).
//        T15(착용 칸 버리기)는 901 · 904 가 차 있어야 해서 T6 앞이다
//     ③ T17 의 대조군(정상 표로는 뜸)은 따로 띄우지 않고 본 판 기동으로 본다(같은 표 · 같은 기동 — 기동 한 번 아낌)
//     ④ T13 의 「5초 뒤에도 DB 901 · 902 · 904 줄이 남음」은 D 가 나가 저장이 끝난 뒤(mmo_db_save_pending_leave 0)에 본다 — 나갈 때 행 저장이 늘 돌아 더 센 조건
//     ⑤ T16 에 한 칸을 더했다 — A 가 처음 나가기 전까지 F 가 받은 A 의 ACTOR_LOOK = 무기 칸이 바뀐 셋(4 끼움 · 뺌 0 · 다시 끼움 4)뿐 · 보호구 · 장신구 열둘은 0
//     ⑥ 거부 칸(T17)은 존을 이 파일 안에서 직접 띄운다(Process.h Launch) — /metrics 가 뜨면 바로 끄고 「안 거부」로 찍는다(설계 그대로 · ServerSet.h 는 안 바꿈)
//     ⑦ 「안 받음 · 거절됨」을 보는 칸은 앞의 끼우기가 실제로 됐을 때만 통과한다 — T15(901 · 904 가 T5 에서 끼워졌나) · T16(9001 끼우기 성공 · 보호구 · 장신구 걸음 12/12).
//        안 그러면 끼우기가 거절돼도 「F 가 안 받음」 · 「버리기 BAD_SLOT」 으로 그냥 통과한다(구현 전 판에서 그렇게 통과한 것을 보고 막았다)
//     ⑧ 기대를 사본 표에서 세는 칸(T2 · T10~T14)은 [전제] 사본 표가 어긋나면 값이 맞아 보여도 FAIL 이고 「사본 표 전제 실패」를 붙인다
//   기다림: 답 2초 · 답 뒤 조용함 500ms · 끼우기 사이 1.15초(대기 1초 = 25틱 · 틱 40ms) · 저장 5초 · 기동 30초 · 거부 20초
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Bot.h"
#include "Db.h"
#include "ServerSet.h"

using namespace BotTest;
using TestHelp::Check;

// 이 건에서 안 바뀌는 와이어만 이름으로 못박는다 — 바뀌면 여기서 컴파일이 깨진다(설계 4-2 「크기 단언은 그대로」)
static_assert(sizeof(MSG_C2S_EQUIP) == 10 && sizeof(MSG_C2S_UNEQUIP) == 6 && sizeof(MSG_S2C_EQUIP_FAIL) == 7, "장착 패킷 크기(설계 4-2)");
static_assert(sizeof(MSG_S2C_MY_STATS) == 12 && sizeof(MSG_S2C_INVENTORY_SLOT) == 15 && sizeof(InventoryEntry) == 11, "능력치 · 칸 패킷 크기");
static_assert(static_cast<uint16_t>(MsgType::C2S_EQUIP) == 1039 && static_cast<uint16_t>(MsgType::C2S_UNEQUIP) == 1040 &&
              static_cast<uint16_t>(MsgType::S2C_EQUIP_FAIL) == 1041, "장착 패킷 번호(설계 1절 — 새 번호 없음)");
static_assert(EQUIP_SLOT_FIRST == 900, "착용 칸 첫 번호 900");

namespace
{
    constexpr int TEST_NO = 25;                    // 캐릭터 번호 대역 900,000,025,000 ~ (설계 1절 · 리포에서 쓰는 번호 1~5 · 8 · 9 · 11~24 와 안 겹침)
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr const char* ITEM_CSV = "ItemTable.csv";
    constexpr int WAIT_MS = 5000;                  // 입장 패킷
    constexpr int ANSWER_MS = 2000;                // 끼우기 · 빼기 · 강화 · 버리기 답(설계 5절)
    constexpr int QUIET_MS = 500;                  // 답 뒤 칸 · 능력치 패킷이 더 오는지 지켜보는 시간 — MY_STATS 는 틱 끝이라 칸 패킷 뒤에 온다
    constexpr int GAP_MS = 1150;                   // 끼우기 사이 — 서버 대기 1초(EQUIP_COOLDOWN_FRAMES 25틱) + 틈
    constexpr int DB_WAIT_MS = 5000;               // 틱 끝 저장(설계 5절)
    constexpr int BOOT_OK_MS = 30000;
    constexpr int BOOT_FAIL_MS = 20000;            // 거부 시한 — 표 읽기에서 끝나 보통 1초 안쪽(TablesTest 와 같은 값)

    // ── 와이어 — 새 값은 숫자로(설계 4-2) ──
    constexpr uint16_t WORN = 900, W_HEAD = 901, W_BODY = 902, W_FEET = 903, W_ACC = 904, W_PAST = 905;
    constexpr int PARTS = 5;
    const char* const PART_LABEL[PARTS] = { "weapon", "head", "body", "feet", "acc" };   // 지표 라벨 = 아이템 표 slot 글자(설계 4-3 EquipSlotFileName)
    const char* const PART_NAME[PARTS] = { "무기", "머리", "몸통", "발", "장신구" };
    //   EquipFail 와이어 값 — 0~7 은 지금 값 · 8 · 9 는 설계 4-2 가 끝에 붙인 값
    constexpr int F_BAD_SLOT = 0, F_EMPTY = 1, F_ITEM_CHANGED = 7, F_WRONG_JOB = 8, F_LEVEL_TOO_LOW = 9;
    constexpr int FAILS = 10;
    const char* const FAIL_NAME[FAILS] = { "BAD_SLOT", "EMPTY", "NOT_EQUIPPABLE", "DEAD", "COOLDOWN", "TAB_FULL", "IN_TRADE", "ITEM_CHANGED", "WRONG_JOB", "LEVEL_TOO_LOW" };
    //   존 지표 mmo_equip_rejected_total 의 사유 라벨(와이어 값 차례로 · GameMonitor.h EquipRejectName — 설계 4-3)
    const char* const FAIL_LABEL[FAILS] = { "bad_slot", "empty", "not_equippable", "dead", "cooldown", "tab_full", "in_trade", "item_changed", "wrong_job", "level_too_low" };
    constexpr int ENH_SUCCESS = 0, ENH_FAILED = 1, ENH_NOT_EQUIP = 9;   // EnhanceResult(Protocol.h)
    constexpr int DISCARD_BAD_SLOT = 1;                                 // DiscardFail::BAD_SLOT

    // ── 아이템 · NPC · 스킬 ──
    constexpr int32_t HELM = 9001, ARMOR = 9002, BOOTS = 9003, NECK = 9004, SPEED_BOOTS = 9099;   // 시험용 임시(설계 4-1 · T18)
    constexpr int32_t POTION = 1, DAGGER = 4, STAFF = 6, FANG = 30, VENOM = 31;
    constexpr int32_t SMITH = 3;                   // 대장장이 (42,16) · 반경 10(NpcTable.csv)
    constexpr uint16_t SKILL_DOUBLE = 3;           // 이중공격 — 직업 1 · 자기 버프(SkillTable.csv · 버프 번호는 표의 power)
    //   T18 — 본 판 표는 안 바꾸고 따로 띄운 판의 사본 표 끝에만 더한다(설계 T18)
    const std::string SPEED_ROW = "9099,시험 장화,equip,1,0,137,0,0,1,,feet,0,1,move_speed:add:1";
    constexpr int SPEED_ADD = 1;                   // 위 줄의 move_speed:add

    // ── 결과 세기 ──
    const char* const TITLE[20] = { "",
        "옛 DB 캐릭터가 그대로 열림", "다섯 칸 저장과 다시 접속", "끼우고 빼도 아이템이 늘거나 줄지 않음", "맞바꾸기", "시험 투구가 머리 칸(901)으로 감",
        "빼기", "직업이 다르면 WRONG_JOB", "레벨이 모자라면 LEVEL_TOO_LOW", "거절 차례", "능력치 합", "차례는 바탕 → 장비 → 버프",
        "강화는 무기만 · 강화 몫도 무기 칸만", "불러오기 부위 불일치", "최대 체력 장비와 저장 차례", "착용 칸은 다른 기능이 못 건드림",
        "겉모습은 무기 칸이 바뀔 때만", "표 읽기", "이동 속도 장비", "지표 대조와 지나간 양" };
    constexpr int LAST_T = 19;
    std::set<int> g_printed;
    int g_ok[2][PARTS] = {};                       // 봇이 받은 성공 — [0 끼우기 · 1 빼기][부위] (착용 칸 패킷 한 장 = 성공 한 번)
    int g_rej[FAILS] = {};                         // 봇이 받은 EQUIP_FAIL — 사유별
    int g_rejStray = 0;                            // 사유 값이 0..9 밖
    int g_stray = 0;                               // 요청 앞 비우기에서 걸린 칸 패킷(요청 없이 온 것)
    std::vector<Bot*> g_bots;
    bool g_ready = false;                          // [전제] 사본 표 — 9001~9004 가 시험 짜임대로 있나

    std::string S(int64_t v) { return std::to_string(v); }

    void T(int n, bool ok, const std::string& text, const char* title = nullptr)
    {
        g_printed.insert(n);
        Check(ok, "[T" + S(n) + "] " + (title ? title : TITLE[n]) + " — " + text);
    }
    std::string Pre(bool ok, const std::string& why) { return ok ? std::string{} : " (앞 단계 실패로 못 봄: " + why + ")"; }
    //   기대를 사본 표에서 세는 칸 — [전제] 사본 표가 어긋나면(구현 전 옛 꼴 표 등) 값이 맞아 보여도 기대를 못 믿어 FAIL 로 찍고 그 까닭을 붙인다
    std::string NotReady() { return g_ready ? std::string{} : " (사본 표 전제 실패 — 기대를 못 믿어 FAIL · [전제] 칸 참고)"; }
    std::string Tail(const std::string& s, size_t n = 1500) { return s.size() > n ? s.substr(s.size() - n) : s; }
    int64_t NowMs()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    // ── 칸 ──
    struct Cell
    {
        int32_t item = 0;
        int32_t count = 0;
        int enhance = 0;
        bool operator==(const Cell& o) const { return item == o.item && count == o.count && enhance == o.enhance; }
        bool operator!=(const Cell& o) const { return !(*this == o); }
    };
    using Cells = std::map<uint16_t, Cell>;
    const Cell EMPTY_CELL{};
    Cell One(int32_t item, int enhance = 0) { return Cell{ item, 1, enhance }; }

    std::string Show(const Cell& c) { return c.item == 0 ? std::string("빈칸") : S(c.item) + "x" + S(c.count) + "+" + S(c.enhance); }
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
    void Put(Cells& c, uint16_t slot, const Cell& v)
    {
        if (v.item == 0)
            c.erase(slot);
        else
            c[slot] = v;
    }
    Cells WornOf(const Cells& c)
    {
        Cells w;
        for (const auto& [slot, cell] : c)
            if (slot >= WORN && slot < WORN + PARTS)
                w[slot] = cell;
        return w;
    }
    // 아이템별 개수 묶음 — 칸이 어디든 같은 묶음이면 늘거나 준 것이 없다
    std::map<int32_t, int64_t> BagOf(const Cells& c)
    {
        std::map<int32_t, int64_t> m;
        for (const auto& [slot, cell] : c)
            if (cell.item != 0)
                m[cell.item] += cell.count;
        return m;
    }
    std::string Show(const std::map<int32_t, int64_t>& m)
    {
        std::string s;
        for (const auto& [item, n] : m)
            s += (s.empty() ? "" : " · ") + S(item) + "×" + S(n);
        return s.empty() ? "(없음)" : s;
    }

    // ── 표 읽기 ──
    using Row = std::vector<std::string>;

    // 쉼표로 쪼갠다 — 끝의 빈 칸도 칸으로 남긴다(다시 이어 붙였을 때 줄 모양이 그대로이게)
    Row Split(const std::string& line, char sep = ',')
    {
        Row out;
        size_t pos = 0;
        while (true)
        {
            const size_t at = line.find(sep, pos);
            out.push_back(line.substr(pos, at == std::string::npos ? std::string::npos : at - pos));
            if (at == std::string::npos)
                return out;
            pos = at + 1;
        }
    }
    std::string Join(const Row& cells)
    {
        std::string s;
        for (size_t i = 0; i < cells.size(); ++i)
            s += (i ? "," : "") + cells[i];
        return s;
    }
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
    bool IsDigit(char ch) { return ch >= '0' && ch <= '9'; }

    // 머리줄(첫 칸 = firstHead) + 값 줄(첫 글자가 숫자) — 서버 GameDataCsv 와 같은 선(주석 · 머리줄은 값이 아니다)
    struct Csv
    {
        Row head;
        std::vector<Row> rows;
        int Col(const std::string& name) const
        {
            for (size_t i = 0; i < head.size(); ++i)
                if (head[i] == name)
                    return static_cast<int>(i);
            return -1;
        }
    };
    Csv ReadCsv(const std::string& text, const std::string& firstHead)
    {
        Csv t;
        for (const auto& line : Lines(text))
        {
            if (line[0] == '#')
                continue;
            if (line.compare(0, firstHead.size() + 1, firstHead + ",") == 0)
                t.head = Split(line);
            else if (IsDigit(line[0]))
                t.rows.push_back(Split(line));
        }
        return t;
    }
    std::string CellOf(const Row& r, int c) { return (c >= 0 && c < static_cast<int>(r.size())) ? r[c] : std::string{}; }
    int64_t NumOf(const Row& r, int c, int64_t fallback = 0)
    {
        const std::string s = CellOf(r, c);
        return s.empty() ? fallback : std::atoll(s.c_str());
    }

    // 아이템 표 한 줄 — 장비가 주는 능력치는 add 만 모은다(설계 — 장비 mods 는 add 만)
    struct ItemInfo
    {
        bool found = false;
        std::string tab, slot, modsText;
        int job = 0, reqLevel = 0;
        std::map<std::string, int64_t> add;
        bool modsOk = true;
        int64_t Add(const std::string& stat) const
        {
            const auto it = add.find(stat);
            return it == add.end() ? 0 : it->second;
        }
    };
    std::map<int32_t, ItemInfo> g_items;
    bool g_itemNewShape = false;                   // 머리줄에 mods 칸이 있나(구현 뒤 꼴)

    void LoadItems(const std::string& text)
    {
        g_items.clear();
        const Csv t = ReadCsv(text, "itemId");
        const int cId = t.Col("itemId"), cTab = t.Col("tab"), cSlot = t.Col("slot"), cJob = t.Col("job"), cReq = t.Col("reqLevel"),
                  cMods = t.Col("mods"), cAtk = t.Col("attack");
        g_itemNewShape = cMods >= 0;
        for (const Row& r : t.rows)
        {
            ItemInfo it;
            it.found = true;
            it.tab = CellOf(r, cTab);
            if (cMods >= 0)
            {
                it.slot = CellOf(r, cSlot);
                it.job = static_cast<int>(NumOf(r, cJob));
                it.reqLevel = static_cast<int>(NumOf(r, cReq));
                it.modsText = CellOf(r, cMods);
                if (!it.modsText.empty())
                {
                    for (const auto& m : Split(it.modsText, ';'))
                    {
                        const Row p = Split(m, ':');
                        if (p.size() == 3 && p[1] == "add" && !p[2].empty())
                            it.add[p[0]] += std::atoll(p[2].c_str());
                        else
                            it.modsOk = false;
                    }
                }
            }
            else if (it.tab == "equip")   // 옛 꼴(구현 전) — 장비는 모두 무기 칸 · 공용 · attack 칸
            {
                it.slot = "weapon";
                it.reqLevel = 1;
                it.add["attack"] = NumOf(r, cAtk);
                it.modsText = "attack:add:" + CellOf(r, cAtk) + "(옛 attack 칸)";
            }
            g_items[static_cast<int32_t>(NumOf(r, cId, -1))] = it;
        }
    }
    const ItemInfo& Item(int32_t id)
    {
        static const ItemInfo none;
        const auto it = g_items.find(id);
        return it == g_items.end() ? none : it->second;
    }

    // 레벨 표 — (직업, 레벨) · job 칸 빈칸 = 직업 1 · 줄이 없는 직업은 직업 1 줄(LevelTable.csv 머리 주석)
    struct LevelRow
    {
        int64_t exp = 0, maxHp = 0, attack = 0, defense = 0;
    };
    std::map<std::pair<int, int>, LevelRow> g_levels;
    void LoadLevels(const std::string& text)
    {
        const Csv t = ReadCsv(text, "level");
        const int cLv = t.Col("level"), cExp = t.Col("requiredExp"), cHp = t.Col("maxHp"), cAtk = t.Col("attackPower"), cDef = t.Col("defense"), cJob = t.Col("job");
        for (const Row& r : t.rows)
            g_levels[{ static_cast<int>(NumOf(r, cJob, 1)), static_cast<int>(NumOf(r, cLv)) }] = { NumOf(r, cExp), NumOf(r, cHp), NumOf(r, cAtk), NumOf(r, cDef) };
    }
    std::optional<LevelRow> LevelOf(int job, int level)
    {
        auto it = g_levels.find({ job, level });
        if (it == g_levels.end())
            it = g_levels.find({ 1, level });
        if (it == g_levels.end())
            return std::nullopt;
        return it->second;
    }

    // 강화 표 — 단계 → (비용, 누적 공격력)
    std::map<int, std::pair<int64_t, int64_t>> g_enhance;
    void LoadEnhance(const std::string& text)
    {
        const Csv t = ReadCsv(text, "level");
        const int cLv = t.Col("level"), cCost = t.Col("cost"), cAtk = t.Col("attack");
        for (const Row& r : t.rows)
            g_enhance[static_cast<int>(NumOf(r, cLv))] = { NumOf(r, cCost), NumOf(r, cAtk) };
    }
    int64_t EnhAttack(int level)
    {
        if (level <= 0)
            return 0;
        const auto it = g_enhance.find(level);
        return it == g_enhance.end() ? -1000000 : it->second.second;   // 표에 없으면 터무니없는 값 — 기대가 틀려 칸이 실패로 드러난다
    }
    int64_t EnhCost(int level)
    {
        const auto it = g_enhance.find(level);
        return it == g_enhance.end() ? -1 : it->second.first;
    }

    // 이중공격의 공격력 배수 — 스킬 표 3번의 power = 버프 번호 → 버프 표 그 줄의 attack:mul
    int64_t g_buffMul = -1;
    int g_skillJob = -1;
    void LoadBuffMul(const std::string& skills, const std::string& buffs)
    {
        const Csv s = ReadCsv(skills, "skillId");
        const int sId = s.Col("skillId"), sEff = s.Col("effect"), sPow = s.Col("power"), sJob = s.Col("job");
        std::string buffId;
        for (const Row& r : s.rows)
            if (CellOf(r, sId) == S(SKILL_DOUBLE) && CellOf(r, sEff) == "buff")
            {
                buffId = CellOf(r, sPow);
                g_skillJob = static_cast<int>(NumOf(r, sJob, 0));
            }
        const Csv b = ReadCsv(buffs, "buffId");
        const int bId = b.Col("buffId"), bMods = b.Col("mods");
        for (const Row& r : b.rows)
            if (!buffId.empty() && CellOf(r, bId) == buffId)
                for (const auto& m : Split(CellOf(r, bMods), ';'))
                {
                    const Row p = Split(m, ':');
                    if (p.size() == 3 && p[0] == "attack" && p[1] == "mul")
                        g_buffMul = std::atoll(p[2].c_str());
                }
    }

    // 기대 능력치 — 바탕(레벨 표) + 착용 칸 mods add 합 + 무기 칸 강화 몫, 그 뒤 버프 배수(설계 — 바탕 → 장비 → 버프)
    struct Want
    {
        bool ok = false;
        int64_t attack = 0, defense = 0, maxHp = 0;
        std::string why;
    };
    Want Expected(int job, int level, const Cells& cells, int64_t mul = 1)
    {
        Want w;
        const auto base = LevelOf(job, level);
        if (!base)
        {
            w.why = "레벨 표에 직업 " + S(job) + " · " + S(level) + "레벨 줄 없음";
            return w;
        }
        w.attack = base->attack;
        w.defense = base->defense;
        w.maxHp = base->maxHp;
        for (const auto& [slot, c] : cells)
        {
            if (slot < WORN || slot >= WORN + PARTS || c.item == 0)
                continue;
            const ItemInfo& it = Item(c.item);
            if (!it.found)
            {
                w.why += (w.why.empty() ? "" : " · ") + std::string("아이템 표에 ") + S(c.item) + " 없음";
                continue;
            }
            w.attack += it.Add("attack");
            w.defense += it.Add("defense");
            w.maxHp += it.Add("max_hp");
            if (slot == WORN)
                w.attack += EnhAttack(c.enhance);   // 강화 몫은 무기 칸만(설계 0절 · 사용자 결정)
        }
        w.attack *= mul;
        w.ok = w.why.empty();
        return w;
    }
    std::string Show(const Want& w)
    {
        return w.ok ? "공 " + S(w.attack) + " 방 " + S(w.defense) + " 최대체력 " + S(w.maxHp) : "기대 못 셈(" + w.why + ")";
    }

    // ── 지표 ──
    //   라벨 차례와 상관없이 찾는다 — 이름{…} 안에 그 라벨들이 다 있으면. 없으면 fallback
    double Lab(const Metrics& m, const std::string& name, const std::vector<std::pair<std::string, std::string>>& labels, double fallback = -1)
    {
        for (const auto& [k, v] : m)
        {
            if (k.compare(0, name.size() + 1, name + "{") != 0)
                continue;
            bool all = true;
            for (const auto& [lk, lv] : labels)
                all = all && k.find(lk + "=\"" + lv + "\"") != std::string::npos;
            if (all)
                return v;
        }
        return fallback;
    }
    // 판 앞뒤 차 — 끝에 없으면 -1(지표 없음) · 앞에 없으면 0 에서 센다
    double Delta(const Metrics& before, const Metrics& after, const std::string& name, const std::vector<std::pair<std::string, std::string>>& labels)
    {
        const double b = Lab(before, name, labels, 0);
        const double a = Lab(after, name, labels, -1);
        return a < 0 ? -1 : a - b;
    }
    std::string ShowD(double d) { return d < 0 ? std::string("지표 없음") : S(static_cast<int64_t>(d)); }

    // ── DB ──
    int64_t DbInt(const Db& db, const std::string& sql)
    {
        const auto c = db.Row(GAME_DB, sql);
        return c.empty() || c[0].empty() || c[0] == "NULL" ? -1 : std::atoll(c[0].c_str());
    }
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
    std::string ShowDb(const Cells& c, bool ok) { return ok ? Show(c) : std::string("못 읽음"); }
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
    void Beat()
    {
        for (Bot* b : g_bots)
            if (!b->Closed())
                b->Heartbeat();
    }

    template <typename V>
    V Get(const std::string& b, size_t at)
    {
        V v{};
        std::memcpy(&v, b.data() + at, sizeof(V));
        return v;
    }

    // ── 사람 ──
    struct Person
    {
        const char* name = "";
        int64_t id = 0;
        int job = 0, level = 0;
        Bot bot;
        bool in = false;
        MSG_S2C_CREATE_MY_PLAYER me{};
        bool listOk = false;
        Cells list;                                // 입장 목록
        Cells ledger;                              // 봇 장부 — 입장 목록 + 받은 칸 패킷 전부
        Cells model;                               // 기대 장부 — 심은 것 + 의도한 옮김(서버가 틀려도 뒤 칸의 기대가 설계대로 가게)
        int attack = INT_MIN, defense = INT_MIN, hp = -1, maxHp = -1;
        int64_t money = -1;
        int64_t lastOkMs = 0;                      // 마지막 성공(칸 패킷)을 받은 때 — 끼우기 사이를 GAP_MS 로 띄운다
    };

    std::string Where(const Person& p)
    {
        if (!p.in)
            return "(못 들어감)";
        char buf[48];
        std::snprintf(buf, sizeof(buf), "(%.1f,%.1f)", p.me.x, p.me.y);
        return buf;
    }
    bool AtSeat(const Person& p, float x, float y) { return p.in && std::fabs(p.me.x - x) < 0.01f && std::fabs(p.me.y - y) < 0.01f; }

    bool Enter(Person& p, int port, std::string& why)
    {
        p.in = false;
        p.listOk = false;
        p.list.clear();
        p.attack = p.defense = INT_MIN;
        p.money = -1;
        if (!p.bot.Connect(port) || !p.bot.EnterDev(p.id))
        {
            why = std::string(p.name) + " 존 접속 못 함";
            return false;
        }
        const auto me = p.bot.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS);
        if (!me)
        {
            why = std::string(p.name) + " CREATE_MY_PLAYER 안 옴";
            return false;
        }
        p.me = *me;
        p.hp = me->snap.hp;
        p.maxHp = me->snap.maxHp;
        if (const auto inv = p.bot.WaitRaw(MSG_S2C_INVENTORY::TYPE, WAIT_MS))
        {
            bool ok = false;
            const auto entries = InventoryEntries(*inv, ok);
            if (ok)
            {
                p.listOk = true;
                for (const auto& e : entries)
                    p.list[e.slot] = { e.itemId, e.count, e.enhance };
            }
        }
        p.ledger = p.list;
        if (const auto m = p.bot.WaitFor<MSG_S2C_MONEY>(WAIT_MS))
            p.money = m->money;
        if (const auto st = p.bot.WaitFor<MSG_S2C_MY_STATS>(WAIT_MS))
        {
            p.attack = st->attack;
            p.defense = st->defense;
        }
        p.lastOkMs = 0;
        p.in = true;
        return true;
    }
    std::string ShowEntry(const Person& p)
    {
        if (!p.in)
            return "못 들어감";
        return std::string("목록 ") + (p.listOk ? Show(p.list) : std::string("(못 읽음)")) + " · 공 " + S(p.attack) + " 방 " + S(p.defense) +
               " · 체력 " + S(p.hp) + "/" + S(p.maxHp);
    }

    // 나간다 — 저장이 다 끝날 때까지(남은 나감 저장 0) 기다린다
    bool Leave(Person& p, ServerSet& set, int mon)
    {
        p.bot.Close();
        p.in = false;
        ::Sleep(300);   // 서버가 끊김을 알아챌 틈 — 그 전엔 남은 저장이 아직 0 이다
        return WaitDb([&] { return set.MetricSum(mon, "mmo_db_save_pending_leave") == 0; }, DB_WAIT_MS);
    }

    // ── 답 모으기 ──
    struct Reply
    {
        std::vector<std::pair<uint16_t, Cell>> slots;            // 칸 패킷(온 차례)
        int badSize = 0;
        std::vector<std::pair<uint16_t, int>> fails;              // EQUIP_FAIL (칸, 사유)
        std::vector<std::pair<int, int>> stats;                   // MY_STATS (공, 방)
        std::vector<std::pair<int, int>> hps;                     // 내 ACTOR_STATS (체력, 최대 체력)
        std::vector<std::pair<uint16_t, int>> discards;           // ITEM_DISCARD_FAIL (칸, 사유)
        std::vector<std::tuple<uint16_t, int, int>> enhances;     // ITEM_ENHANCE_RESULT (칸, 결과, 단계)
        std::vector<int64_t> money;                               // S2C_MONEY
        std::vector<std::pair<uint16_t, int>> useFails;           // USE_ITEM_FAIL (칸, 사유) — 물약이 거절되면 무엇 때문인지 찍으려고
        int grounds = 0;                                          // 땅 아이템 CREATE
        std::string order;                                        // S 칸 · F 거절 · M 능력치 · H 체력 · D 버리기 거절 · E 강화 결과 · $ 돈 · U 쓰기 거절 · G 땅 · | 조용함 시작
    };
    std::string Show(const Reply& r)
    {
        std::string s = "받은 차례 " + (r.order.empty() ? std::string("(없음)") : r.order);
        for (const auto& [slot, c] : r.slots)
            s += " · 칸 " + S(slot) + "=" + Show(c);
        for (const auto& [slot, why] : r.fails)
            s += " · 거절(칸 " + S(slot) + " 사유 " + S(why) + (why >= 0 && why < FAILS ? std::string(" ") + FAIL_NAME[why] : std::string()) + ")";
        for (const auto& [a, d] : r.stats)
            s += " · MY_STATS 공 " + S(a) + " 방 " + S(d);
        for (const auto& [h, m] : r.hps)
            s += " · 체력 " + S(h) + "/" + S(m);
        for (const auto& [slot, why] : r.discards)
            s += " · 버리기 거절(칸 " + S(slot) + " 사유 " + S(why) + ")";
        for (const auto& [slot, res, lv] : r.enhances)
            s += " · 강화 결과(칸 " + S(slot) + " 결과 " + S(res) + " 단계 " + S(lv) + ")";
        for (const auto m : r.money)
            s += " · 돈 " + S(m);
        if (r.grounds)
            s += " · 땅 CREATE " + S(r.grounds);
        if (r.badSize)
            s += " · 크기 틀림 " + S(r.badSize);
        return s;
    }

    bool Mine(const Person& p, const Packet& q)
    {
        switch (q.type)
        {
        case MsgType::S2C_INVENTORY_SLOT:
        case MsgType::S2C_EQUIP_FAIL:
        case MsgType::S2C_MY_STATS:
        case MsgType::S2C_ITEM_DISCARD_FAIL:
        case MsgType::S2C_ITEM_ENHANCE_RESULT:
        case MsgType::S2C_MONEY:
        case MsgType::S2C_GROUND_ITEM_CREATE:
            return true;
        case MsgType::S2C_ACTOR_STATS:
            return q.bytes.size() == sizeof(MSG_S2C_ACTOR_STATS) && Get<int32_t>(q.bytes, offsetof(MSG_S2C_ACTOR_STATS, actorId)) == p.me.playerId;
        default:
            return false;
        }
    }

    // 한 장을 받아 둔다 — 칸 패킷은 봇 장부에도 반영한다
    void Take(Person& p, Reply& r, const Packet& q)
    {
        switch (q.type)
        {
        case MsgType::S2C_INVENTORY_SLOT:
            if (q.bytes.size() != sizeof(MSG_S2C_INVENTORY_SLOT))
            {
                ++r.badSize;
                r.order += 's';
                return;
            }
            {
                MSG_S2C_INVENTORY_SLOT m{};
                std::memcpy(&m, q.bytes.data(), sizeof(m));
                const Cell c{ m.itemId, m.count, m.enhance };
                r.slots.push_back({ m.slot, c });
                Put(p.ledger, m.slot, c);
                r.order += 'S';
            }
            return;
        case MsgType::S2C_EQUIP_FAIL:
            if (q.bytes.size() == sizeof(MSG_S2C_EQUIP_FAIL))
            {
                r.fails.push_back({ Get<uint16_t>(q.bytes, offsetof(MSG_S2C_EQUIP_FAIL, slot)), Get<uint8_t>(q.bytes, offsetof(MSG_S2C_EQUIP_FAIL, reason)) });
                r.order += 'F';
            }
            else
                ++r.badSize;
            return;
        case MsgType::S2C_MY_STATS:
            if (q.bytes.size() == sizeof(MSG_S2C_MY_STATS))
            {
                r.stats.push_back({ Get<int32_t>(q.bytes, offsetof(MSG_S2C_MY_STATS, attack)), Get<int32_t>(q.bytes, offsetof(MSG_S2C_MY_STATS, defense)) });
                p.attack = r.stats.back().first;
                p.defense = r.stats.back().second;
                r.order += 'M';
            }
            else
                ++r.badSize;
            return;
        case MsgType::S2C_ACTOR_STATS:
            r.hps.push_back({ Get<int32_t>(q.bytes, offsetof(MSG_S2C_ACTOR_STATS, hp)), Get<int32_t>(q.bytes, offsetof(MSG_S2C_ACTOR_STATS, maxHp)) });
            p.hp = r.hps.back().first;
            p.maxHp = r.hps.back().second;
            r.order += 'H';
            return;
        case MsgType::S2C_ITEM_DISCARD_FAIL:
            if (q.bytes.size() == sizeof(MSG_S2C_ITEM_DISCARD_FAIL))
            {
                r.discards.push_back({ Get<uint16_t>(q.bytes, offsetof(MSG_S2C_ITEM_DISCARD_FAIL, slot)), Get<uint8_t>(q.bytes, offsetof(MSG_S2C_ITEM_DISCARD_FAIL, reason)) });
                r.order += 'D';
            }
            else
                ++r.badSize;
            return;
        case MsgType::S2C_ITEM_ENHANCE_RESULT:
            if (q.bytes.size() == sizeof(MSG_S2C_ITEM_ENHANCE_RESULT))
            {
                r.enhances.push_back({ Get<uint16_t>(q.bytes, 4), Get<uint8_t>(q.bytes, 6), Get<uint8_t>(q.bytes, 7) });
                r.order += 'E';
            }
            else
                ++r.badSize;
            return;
        case MsgType::S2C_MONEY:
            if (q.bytes.size() == sizeof(MSG_S2C_MONEY))
            {
                r.money.push_back(Get<int64_t>(q.bytes, offsetof(MSG_S2C_MONEY, money)));
                p.money = r.money.back();
                r.order += '$';
            }
            else
                ++r.badSize;
            return;
        case MsgType::S2C_GROUND_ITEM_CREATE:
            ++r.grounds;
            r.order += 'G';
            return;
        default:
            return;
        }
    }

    // 성공 · 거절을 센다(T19 대조용) — 착용 칸 패킷 한 장 = 성공 한 번(맞바꾸기 · 빼기 모두 착용 칸이 한 장)
    void Absorb(Person& p, const Reply& r, bool unequip)
    {
        for (const auto& [slot, why] : r.fails)
        {
            if (why >= 0 && why < FAILS)
                ++g_rej[why];
            else
                ++g_rejStray;
        }
        bool any = false;
        for (const auto& [slot, c] : r.slots)
            if (slot >= WORN && slot < WORN + PARTS)
            {
                ++g_ok[unequip ? 1 : 0][slot - WORN];
                any = true;
            }
        if (any)
            p.lastOkMs = NowMs();
    }

    // 요청 앞 — 지난 패킷을 비운다(칸 패킷은 봇 장부에 반영하고 「요청 없이 온 것」으로 센다 · 거절은 세어 둔다)
    void Drain(Person& p)
    {
        Idle(p.bot, 30);
        Reply stale;
        while (const auto q = p.bot.WaitAny(0, [&](const Packet& x) { return Mine(p, x); }))
            Take(p, stale, *q);
        g_stray += static_cast<int>(stale.slots.size());
        Absorb(p, stale, false);
        p.bot.Collect(MsgType::S2C_ACTOR_STATS, 0);   // 남의 체력 알림은 버린다
    }

    // 답 — done 이 참이 될 때까지(ANSWER_MS) 모으고, 그 뒤 quietMs 동안 더 온 것도 모은다
    Reply Await(Person& p, const std::function<bool(const Reply&)>& done, int quietMs = QUIET_MS)
    {
        Reply r;
        const int64_t until = NowMs() + ANSWER_MS;
        while (!done(r))
        {
            const int64_t left = until - NowMs();
            if (left <= 0)
                break;
            const auto q = p.bot.WaitAny(static_cast<int>(left), [&](const Packet& x) { return Mine(p, x); });
            if (!q)
                break;
            Take(p, r, *q);
        }
        if (done(r) && quietMs > 0)
        {
            r.order += '|';
            const int64_t quiet = NowMs() + quietMs;
            for (;;)
            {
                const int64_t left = quiet - NowMs();
                if (left <= 0)
                    break;
                const auto q = p.bot.WaitAny(static_cast<int>(left), [&](const Packet& x) { return Mine(p, x); });
                if (!q)
                    break;
                Take(p, r, *q);
            }
        }
        return r;
    }
    bool Answered(const Reply& r) { return r.slots.size() >= 2 || !r.fails.empty(); }

    void SendEquip(Person& p, uint16_t slot, int32_t itemId)
    {
        Beat();
        MSG_C2S_EQUIP m{};
        m.slot = slot;
        m.itemId = itemId;
        p.bot.Send(m);
    }
    void SendUnequip(Person& p, uint16_t slot)
    {
        Beat();
        MSG_C2S_UNEQUIP m{};
        m.slot = slot;
        p.bot.Send(m);
    }

    // 끼우기 · 빼기 한 번 — 지난 성공에서 GAP_MS 를 띄우고(서버 대기 1초) 보내고 답을 모은다
    Reply Act(Person& p, bool unequip, uint16_t slot, int32_t itemId = 0)
    {
        if (p.lastOkMs > 0)
        {
            const int64_t wait = p.lastOkMs + GAP_MS - NowMs();
            if (wait > 0)
                Idle(p.bot, static_cast<int>(wait));
        }
        Drain(p);
        if (unequip)
            SendUnequip(p, slot);
        else
            SendEquip(p, slot, itemId);
        Reply r = Await(p, Answered);
        Absorb(p, r, unequip);
        return r;
    }

    // 맞바꾼 칸 패킷이 딱 둘이고 그 두 칸이 기대 값인가(거절 · 크기 틀림 0) — 둘뿐이면 나머지 칸은 그대로다
    bool IsSwap(const Reply& r, uint16_t a, const Cell& ca, uint16_t b, const Cell& cb)
    {
        if (r.slots.size() != 2 || !r.fails.empty() || r.badSize != 0)
            return false;
        Cells got;
        for (const auto& [slot, c] : r.slots)
            got[slot] = c;
        return got.size() == 2 && got.count(a) && got.count(b) && got[a] == ca && got[b] == cb;
    }
    // 거절 한 장 — 그 칸 · 그 사유 · 칸 패킷 · 능력치 0
    bool IsFail(const Reply& r, uint16_t slot, int reason)
    {
        return r.fails.size() == 1 && r.fails[0].first == slot && r.fails[0].second == reason && r.slots.empty() && r.stats.empty() && r.hps.empty() && r.badSize == 0;
    }
    std::string FailText(int reason) { return std::string(FAIL_NAME[reason]) + "(" + S(reason) + ")"; }

    // 기대 장부 — 끼우기(가방 칸 bag → 착용 칸 worn, 있던 것은 가방 칸으로) · 빼기(착용 칸 → 장비 탭 가장 낮은 빈 칸)
    void ModelSwap(Cells& m, uint16_t a, uint16_t b)
    {
        const Cell ca = At(m, a), cb = At(m, b);
        Put(m, a, cb);
        Put(m, b, ca);
    }
    uint16_t FirstEmptyEquipTab(const Cells& m)
    {
        for (uint16_t s = 0; s < 20; ++s)   // 장비 탭 0~19(Protocol.h INV_TAB_RANGES)
            if (At(m, s).item == 0)
                return s;
        return 0xFFFF;
    }

    // ── F(지켜보는 사람)가 받은 A 의 겉모습 ──
    std::vector<int> LooksOf(Person& f, int32_t actorId, int ms)
    {
        std::vector<int> out;
        if (!f.in)
            return out;
        for (const auto& q : f.bot.Collect(MsgType::S2C_ACTOR_LOOK, ms))
            if (q.bytes.size() == sizeof(MSG_S2C_ACTOR_LOOK) && Get<int32_t>(q.bytes, offsetof(MSG_S2C_ACTOR_LOOK, actorId)) == actorId)
                out.push_back(Get<uint16_t>(q.bytes, offsetof(MSG_S2C_ACTOR_LOOK, look) + offsetof(ActorLook, weaponItemId)));
        return out;
    }
    std::string Show(const std::vector<int>& v)
    {
        std::string s;
        for (const int x : v)
            s += (s.empty() ? "" : " · ") + S(x);
        return "[" + s + "]";
    }

    // ── A 의 한 걸음 — 칸 패킷 · 능력치(T10) · F 의 겉모습(T16) ──
    struct Step
    {
        Reply r;
        uint16_t a = 0, b = 0;                     // 기대 칸 둘
        Cell ca, cb;
        bool swapOk = false;
        bool statsOk = false;
        std::string statsText;
        std::vector<int> looks;                    // F 가 받은 A 의 무기 번호
    };
    std::vector<int> g_looksA;                     // A 가 처음 나가기 전까지 F 가 받은 A 의 겉모습 전부(T16 덧칸)

    Step DoStep(Person& a, Person& f, bool unequip, uint16_t slot, int32_t itemId, uint16_t worn, int lookMs)
    {
        Step s;
        const Cells before = a.model;
        if (unequip)
        {
            s.a = slot;
            s.b = FirstEmptyEquipTab(a.model);
            s.ca = EMPTY_CELL;
            s.cb = At(a.model, slot);
            if (s.b != 0xFFFF)
                ModelSwap(a.model, s.a, s.b);
        }
        else
        {
            s.a = worn;
            s.b = slot;
            s.ca = At(a.model, slot);
            s.cb = At(a.model, worn);
            ModelSwap(a.model, s.a, s.b);
        }
        const int hpBefore = a.hp;
        if (f.in)
            LooksOf(f, a.me.playerId, 0);   // 앞의 것은 이 걸음 몫이 아니다(앞 걸음이 이미 셌다)
        s.r = Act(a, unequip, slot, itemId);
        s.swapOk = IsSwap(s.r, s.a, s.ca, s.b, s.cb);
        s.looks = LooksOf(f, a.me.playerId, lookMs);
        g_looksA.insert(g_looksA.end(), s.looks.begin(), s.looks.end());

        // T10 — 공 · 방이 바뀌면 MY_STATS 한 장(그 값) · 안 바뀌면 0 장 · 최대 체력이 바뀌면 내 ACTOR_STATS 한 장(체력 그대로 · 새 최대) · 안 바뀌면 0 장
        const Want wb = Expected(a.job, a.level, before), wa = Expected(a.job, a.level, a.model);
        const bool statsChange = wb.attack != wa.attack || wb.defense != wa.defense;
        const bool hpChange = wb.maxHp != wa.maxHp;
        const int64_t hpWant = hpBefore < wa.maxHp ? hpBefore : wa.maxHp;
        const bool okStats = statsChange ? (s.r.stats.size() == 1 && s.r.stats[0].first == wa.attack && s.r.stats[0].second == wa.defense) : s.r.stats.empty();
        const bool okHp = hpChange ? (s.r.hps.size() == 1 && s.r.hps[0].first == hpWant && s.r.hps[0].second == wa.maxHp) : s.r.hps.empty();
        s.statsOk = wb.ok && wa.ok && g_ready && okStats && okHp;
        s.statsText = "기대 " + Show(wa) + " (MY_STATS " + (statsChange ? "한 장" : "안 옴") + " · 내 ACTOR_STATS " +
                      (hpChange ? "한 장 체력 " + S(hpWant) + "/" + S(wa.maxHp) : std::string("안 옴")) + ") · 받음 MY_STATS " + S(static_cast<int64_t>(s.r.stats.size())) + "장" +
                      (s.r.stats.empty() ? std::string() : " 공 " + S(s.r.stats.back().first) + " 방 " + S(s.r.stats.back().second)) + " · ACTOR_STATS " +
                      S(static_cast<int64_t>(s.r.hps.size())) + "장" + (s.r.hps.empty() ? std::string() : " " + S(s.r.hps.back().first) + "/" + S(s.r.hps.back().second)) +
                      (g_ready ? std::string() : " (사본 표 전제 실패)");
        return s;
    }
    std::string ShowStep(const Step& s)
    {
        return Show(s.r) + " (기대 칸 패킷 딱 둘 — " + S(s.a) + "=" + Show(s.ca) + " · " + S(s.b) + "=" + Show(s.cb) + ")";
    }

    // ── 강화 · 버리기 · 물약 ──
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
    Reply Enhance(Person& p, int32_t npc, uint16_t slot, int32_t itemId, int level)
    {
        Drain(p);
        Beat();
        MSG_C2S_ITEM_ENHANCE m{};
        m.npcActorId = npc;
        m.slot = slot;
        m.itemId = itemId;
        m.level = static_cast<uint8_t>(level);
        p.bot.Send(m);
        return Await(p, [](const Reply& r) { return !r.enhances.empty(); });
    }
    Reply Discard(Person& p, uint16_t slot, int32_t itemId)
    {
        Drain(p);
        Beat();
        MSG_C2S_ITEM_DISCARD m{};
        m.slot = slot;
        m.count = 1;
        m.itemId = itemId;
        p.bot.Send(m);
        return Await(p, [](const Reply& r) { return !r.discards.empty(); });
    }

    // ── T17 표 읽기 — 존 하나를 이 파일에서 직접 띄운다(/metrics 가 뜨면 바로 끄고 「안 거부」) ──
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

    struct BootTry
    {
        bool launched = false, ended = false, sawMetrics = false;
        DWORD code = static_cast<DWORD>(-1);
        std::string log;
    };
    BootTry TryBoot(Sandbox& sb, ServerSet& set, int no)
    {
        BootTry r;
        Job job;   // 이 칸이 끝나면 남은 것을 같이 죽인다
        PROCESS_INFORMATION pi{};
        const fs::path logPath = sb.Root() / ("MMOServer.exe.t17-" + S(no) + ".log");
        if (!Launch((sb.Bin() / ZONE).wstring(), L"", sb.Bin().wstring(), logPath.wstring(), job.Handle(), pi))
            return r;
        r.launched = true;
        const int64_t until = NowMs() + BOOT_FAIL_MS;
        while (NowMs() < until)
        {
            if (::WaitForSingleObject(pi.hProcess, 0) == WAIT_OBJECT_0)
            {
                r.ended = true;
                ::GetExitCodeProcess(pi.hProcess, &r.code);
                break;
            }
            if (!set.Read(sb.P().zoneMon).empty())
            {
                r.sawMetrics = true;   // 표를 받아 떴다 — 기다리지 않고 끈다(구현 전 서버가 칸마다 20초를 쓰면 8분 상한을 넘는다)
                break;
            }
            ::Sleep(100);
        }
        if (!r.ended)
        {
            ::TerminateProcess(pi.hProcess, 9);
            ::WaitForSingleObject(pi.hProcess, 5000);
        }
        ::CloseHandle(pi.hThread);
        ::CloseHandle(pi.hProcess);
        r.log = ReadBytes(logPath);
        return r;
    }

    // 표 편집 — 고른 줄(첫 칸 = key · 또는 칸 i = v)의 파일 줄 번호를 돌려준다(0 = 못 찾음). 줄 번호는 머리 주석까지 센 파일 줄(서버 로그의 「N줄」)
    using Pick = std::function<bool(const Row&)>;
    using Edit = std::function<int(std::string&)>;
    Pick Key(const std::string& k)
    {
        return [k](const Row& c) { return !c.empty() && c[0] == k; };
    }
    Pick CellIs(size_t i, const std::string& v)
    {
        return [i, v](const Row& c) { return c.size() > i && c[i] == v; };
    }
    Edit EditRow(const Pick& pick, const std::function<void(Row&)>& change)
    {
        return [=](std::string& text) {
            size_t pos = 0;
            int no = 0;
            while (pos < text.size())
            {
                size_t end = text.find('\n', pos);
                if (end == std::string::npos)
                    end = text.size();
                ++no;
                size_t lineEnd = end;
                if (lineEnd > pos && text[lineEnd - 1] == '\r')
                    --lineEnd;
                if (lineEnd > pos && IsDigit(text[pos]))
                {
                    Row c = Split(text.substr(pos, lineEnd - pos));
                    if (pick(c))
                    {
                        change(c);
                        text.replace(pos, lineEnd - pos, Join(c));
                        return no;
                    }
                }
                pos = end + 1;
            }
            return 0;
        };
    }
    Edit SetCell(const Pick& pick, size_t cell, const std::string& value)
    {
        return EditRow(pick, [=](Row& c) {
            if (c.size() <= cell)
                c.resize(cell + 1);
            c[cell] = value;
        });
    }
    Edit AddCell(const Pick& pick, const std::string& value)
    {
        return EditRow(pick, [=](Row& c) { c.push_back(value); });
    }
    std::string ReplaceAll(std::string s, const std::string& from, const std::string& to)
    {
        for (size_t at = s.find(from); at != std::string::npos; at = s.find(from, at + to.size()))
            s.replace(at, from.size(), to);
        return s;
    }

    void RunT17(Sandbox& sb, ServerSet& set)
    {
        // 열 번호 = 새 꼴(설계 T17) — 6 healMp · 10 slot · 11 job · 12 reqLevel · 13 mods
        const std::string NOT_EQUIP = "[ItemTable] {L}줄: 장비가 아닌 줄은 slot · job · reqLevel · mods 가 빈칸이나 0 이어야 합니다";
        struct Case
        {
            std::string what;
            Edit edit;
            std::string want;
        };
        const Case cases[] = {
            { "낡은 단검 slot 빈칸", SetCell(Key("4"), 10, ""), "[ItemTable] {L}줄: 장비는 slot 이 있어야 합니다" },
            { "낡은 단검 slot \"hand\"", SetCell(Key("4"), 10, "hand"), "[ItemTable] {L}줄: 모르는 부위 \"hand\"" },
            { "금창약 slot \"head\"", SetCell(Key("1"), 10, "head"), NOT_EQUIP },
            { "금창약 job \"1\"", SetCell(Key("1"), 11, "1"), NOT_EQUIP },
            { "뱀 가죽 mods \"attack:add:1\"", SetCell(Key("3"), 13, "attack:add:1"), NOT_EQUIP },
            { "돈 reqLevel \"1\"", SetCell(CellIs(2, "money"), 12, "1"), NOT_EQUIP },
            { "낡은 단검 job \"99\"", SetCell(Key("4"), 11, "99"), "[ItemTable] {L}줄: job \"99\" 가 직업 표(JobTable.csv)에 없습니다" },
            { "낡은 단검 reqLevel \"0\"", SetCell(Key("4"), 12, "0"), "[ItemTable] {L}줄: reqLevel \"0\" 는 1~99" },
            { "낡은 단검 reqLevel \"100\"", SetCell(Key("4"), 12, "100"), "[ItemTable] {L}줄: reqLevel \"100\" 는 1~99" },
            { "낡은 단검 mods 빈칸", SetCell(Key("4"), 13, ""), "[ItemTable] {L}줄: mods 항목이 비어 있습니다" },
            { "낡은 단검 mods 같은 능력치 두 번", SetCell(Key("4"), 13, "attack:add:5;attack:add:1"),
              "[ItemTable] {L}줄: mods 항목 \"attack:add:1\" 의 스탯·방식이 겹칩니다" },
            { "낡은 단검 mods 다섯 개", SetCell(Key("4"), 13, "attack:add:1;defense:add:1;max_hp:add:1;max_mp:add:1;move_speed:add:1"),
              "[ItemTable] {L}줄: mods 항목이 4 개를 넘습니다" },
            { "낡은 단검 mods \"attack:pct:10\"", SetCell(Key("4"), 13, "attack:pct:10"), "[ItemTable] {L}줄: mods 항목 \"attack:pct:10\" — 장비는 add 만 됩니다" },
            { "낡은 단검 mods \"root:add:1\"", SetCell(Key("4"), 13, "root:add:1"), "[ItemTable] {L}줄: mods 항목 \"root:add:1\" — 장비는 root 를 못 씁니다" },
            { "낡은 단검 healMp 5", SetCell(Key("4"), 6, "5"), "[ItemTable] {L}줄: 소비가 아닌 줄은 healHp · healMp 가 0 이어야 합니다" },
            { "낡은 단검 끝에 칸 하나 더(,x)", AddCell(Key("4"), "x"), "[ItemTable] {L}줄: 칸이 15개입니다" },
        };
        const std::string original = sb.ReadTable(ITEM_CSV);
        int no = 0;
        for (const auto& c : cases)
        {
            ++no;
            std::string changed = original;
            const int line = original.empty() ? 0 : c.edit(changed);
            if (line <= 0 || changed == original)
            {
                //   줄은 찾았는데 그 칸이 이미 그 값 = 칸 자리가 설계의 새 꼴이 아님(구현 전 옛 꼴이면 열 6 이 attack 이라 낡은 단검은 이미 5)
                T(17, false, c.what + (line > 0 ? " — " + S(line) + "줄 그 칸이 이미 그 값(표가 새 꼴 14칸이 아닌가 · 사본 " : " — 바꿀 줄을 못 찾음(표 모양이 바뀌었나 · 사본 ") +
                                 S(static_cast<int64_t>(original.size())) + "B)");
                continue;
            }
            const std::string want = ReplaceAll(c.want, "{L}", S(line));
            const bool swapped = sb.ReplaceTable(ITEM_CSV, changed) && sb.ReadTable(ITEM_CSV) == changed;
            const BootTry b = swapped ? TryBoot(sb, set, no) : BootTry{};
            const bool refused = b.ended && !b.sawMetrics && b.code != 0;
            const auto errors = ErrorLines(b.log);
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
            const bool restored = sb.ReplaceTable(ITEM_CSV, original) && sb.ReadTable(ITEM_CSV) == original;
            std::string note = !swapped ? "사본을 못 바꿈" : !b.launched ? "못 띄움" : b.sawMetrics ? "안 거부 — 표를 받아 떴다(/metrics 답함 · 바로 끔)"
                             : refused ? "끝값 " + S(static_cast<int32_t>(b.code)) : "안 끝났거나 끝값 0 · 끝값 " + S(static_cast<int32_t>(b.code));
            note += " · 오류 줄 " + S(static_cast<int64_t>(errors.size()));
            if (!firstIsIt)
                note += " · 첫 오류 줄이 「" + want + "」 아님: " + (errors.empty() ? std::string("(오류 줄 없음)") : errors.front().text);
            else if (later > 0)
                note += " · 문구는 찍고 안 멈춤 — 뒤에 다른 오류 " + S(later) + "줄(첫 줄: " + laterText + ")";
            else
                note += " · 첫 오류 줄 = 거부 문구 · 뒤엔 감싸는 줄만";
            if (!restored)
                note += " · 원본 복구 실패";
            const bool ok = refused && firstIsIt && later == 0 && restored;
            T(17, ok, c.what + " (" + S(line) + "줄) → 존 기동 거부 (" + note + ")");
            if (!ok && !b.sawMetrics)
            {
                std::printf("--- 존 로그 끝 (%s)\n%s\n", c.what.c_str(), Tail(b.log, 600).c_str());
                KeepOnce(sb);
            }
        }
    }

    int Finish(Sandbox& sb, ServerSet& set)
    {
        for (int n = 1; n <= LAST_T; ++n)
            if (!g_printed.count(n))
                T(n, false, "앞 단계 실패로 못 봄 — 이 칸까지 못 옴");
        g_bots.clear();
        const int rc = TestHelp::Finish("bot_equip_parts");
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
    Sandbox sb("equip_parts");
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);   // 모두 개발용 입장
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty(), "격리 폴더 준비 — 개발용 입장 켬 · 시험 DB · 포트");

    ServerSet set(sb);
    Db db;
    const int port = sb.P().zone;
    const int mon = sb.P().zoneMon;

    // ── 사본 표 읽기 · [전제] ──
    LoadItems(sb.ReadTable(ITEM_CSV));
    LoadLevels(sb.ReadTable("LevelTable.csv"));
    LoadEnhance(sb.ReadTable("EnhanceTable.csv"));
    LoadBuffMul(sb.ReadTable("SkillTable.csv"), sb.ReadTable("BuffTable.csv"));
    {
        const ItemInfo &h = Item(HELM), &ar = Item(ARMOR), &bo = Item(BOOTS), &ne = Item(NECK);
        auto armorStats = [](const ItemInfo& it) {
            bool ok = it.modsOk && !it.add.empty();
            for (const auto& [stat, v] : it.add)
                ok = ok && (stat == "attack" || stat == "defense" || stat == "max_hp");   // 그 밖이 끼면 능력치 대조가 덜 본다
            return ok;
        };
        std::string why;
        auto need = [&](bool ok, const std::string& what) {
            if (!ok)
                why += (why.empty() ? "" : " · ") + what;
        };
        need(g_itemNewShape, "머리줄에 mods 칸 없음(옛 꼴)");
        need(h.found && h.tab == "equip" && h.slot == "head" && h.job == 1 && h.reqLevel <= 10, "9001 = 직업 1 전용 머리 · 요구 레벨 ≤ 10");
        need(ar.found && ar.tab == "equip" && ar.slot == "body" && ar.job == 0 && ar.reqLevel > 5 && ar.reqLevel <= 10, "9002 = 공용 몸통 · 요구 레벨 6~10(B 5레벨 < · A 10레벨 ≥)");
        need(bo.found && bo.tab == "equip" && bo.slot == "feet" && bo.job == 0 && bo.reqLevel <= 5, "9003 = 공용 발 · 요구 레벨 ≤ 5");
        need(ne.found && ne.tab == "equip" && ne.slot == "acc" && ne.job == 0 && ne.reqLevel <= 10 && ne.Add("max_hp") > 0, "9004 = 공용 장신구 · 최대 체력 > 0");
        need(armorStats(h) && armorStats(ar) && armorStats(bo) && armorStats(ne), "9001~9004 mods 가 attack · defense · max_hp 의 add 만");
        need(!Item(SPEED_BOOTS).found, "9099 가 본 판 표에 없음(T18 만의 번호)");
        for (const int32_t w : { DAGGER, STAFF, FANG, VENOM })
            need(Item(w).found && Item(w).slot == "weapon" && Item(w).job == 0 && Item(w).reqLevel == 1, "무기 " + S(w) + " = weapon · 공용 · 요구 레벨 1");
        need(LevelOf(1, 1) && LevelOf(1, 10) && LevelOf(2, 5), "레벨 표 직업 1 · 1/10레벨 · 직업 2 · 5레벨");
        need(EnhCost(3) > 0 && EnhAttack(2) >= 0 && EnhAttack(3) >= 0, "강화 표 2 · 3단계");
        need(g_buffMul >= 2 && g_skillJob == 1, "스킬 표 3 = 직업 1 버프 · 버프 표 attack:mul");
        g_ready = why.empty();
        Check(g_ready, "[전제] 사본 표 — 9001 머리(직업 " + S(h.job) + " · 레벨 " + S(h.reqLevel) + " · " + h.modsText + ") · 9002 몸통(직업 " + S(ar.job) + " · 레벨 " +
                           S(ar.reqLevel) + " · " + ar.modsText + ") · 9003 발(" + bo.modsText + ") · 9004 장신구(" + ne.modsText + ") · 이중공격 ×" + S(g_buffMul) +
                           (why.empty() ? std::string() : " — 어긋남: " + why));
    }

    // ── T17 — 존 하나 · 심기 앞 ──
    RunT17(sb, set);

    // ── 심기(설계 5절) — 대역 25 의 줄을 지우고 넣는다 ──
    Person A, B, C, D, E, F, G, H;
    struct Seat
    {
        Person* p;
        const char* name;
        int n, job, level, x, y;
        int64_t money;
    };
    const Seat seats[] = { { &A, "A", 1, 1, 10, 44, 16, 0 }, { &B, "B", 2, 2, 5, 38, 16, 0 }, { &C, "C", 3, 1, 1, 42, 18, 0 }, { &D, "D", 4, 1, 10, 54, 16, 0 },
                           { &E, "E", 5, 1, 10, 40, 16, 100000 }, { &F, "F", 6, 1, 1, 46, 16, 0 }, { &G, "G", 7, 1, 10, 67, 40, 0 }, { &H, "H", 8, 1, 1, 45, 16, 0 } };
    std::string chars;
    for (const auto& s : seats)
    {
        s.p->name = s.name;
        s.p->id = TestCharacterId(TEST_NO, s.n);
        s.p->job = s.job;
        s.p->level = s.level;
        const auto lv = LevelOf(s.job, s.level);
        chars += std::string(chars.empty() ? "" : ",") + "(" + S(s.p->id) + "," + S(s.x) + "," + S(s.y) + ",0," + S(s.level) + "," + S(lv ? lv->exp : 0) + "," +
                 S(s.job) + ",-1,-1," + S(s.money) + ")";
        g_bots.push_back(&s.p->bot);
    }
    A.model = { { 0, One(HELM) }, { 1, One(ARMOR) }, { 2, One(BOOTS) }, { 3, One(NECK) }, { 4, One(DAGGER) }, { 5, One(FANG) }, { 100, { POTION, 3, 0 } }, { WORN, One(VENOM) } };
    B.model = { { 0, One(HELM) }, { 1, One(ARMOR) }, { 2, One(BOOTS) } };
    C.model = { { WORN, One(STAFF, 2) } };
    D.model = { { W_HEAD, One(BOOTS) }, { W_BODY, One(DAGGER) }, { W_ACC, One(HELM) }, { W_FEET, One(BOOTS) } };   // 심은 줄(부위 불일치 셋)
    E.model = { { 0, One(HELM) }, { WORN, One(DAGGER, 2) }, { W_FEET, One(BOOTS, 3) } };
    G.model = { { 0, One(NECK) }, { 100, { POTION, 3, 0 } } };
    H.model = { { 0, One(SPEED_BOOTS) } };
    std::string rows;
    int rowCount = 0;
    for (const auto& s : seats)
        for (const auto& [slot, c] : s.p->model)
        {
            rows += std::string(rows.empty() ? "" : ",") + "(" + S(s.p->id) + "," + S(slot) + "," + S(c.item) + "," + S(c.count) + "," + S(c.enhance) + ")";
            ++rowCount;
        }
    const std::string band = "character_id BETWEEN " + S(TestCharacterId(TEST_NO, 0)) + " AND " + S(TestCharacterId(TEST_NO, 999));
    std::string err;
    const bool seeded = db.Exec(GAME_DB,
        "DELETE FROM inventory WHERE " + band + ";\n"
        "DELETE FROM characters WHERE " + band + ";\n"
        "INSERT INTO characters (character_id, x, y, map_id, level, exp, job, hp, mp, money) VALUES " + chars + ";\n"
        "INSERT INTO inventory (character_id, slot, item_id, count, enhance) VALUES " + rows + ";\n",
        &err);
    const int64_t rows0 = DbInt(db, "SELECT COUNT(*) FROM inventory WHERE " + band + ";");
    Check(seeded && rows0 == rowCount, "심기 — 여덟 사람 · inventory 줄 " + S(rows0) + " (기대 " + S(rowCount) + ") " + Tail(err, 300));
    if (!seeded)
        return Finish(sb, set);

    // ── 존 기동 — T17 대조군(정상 표로는 뜸) ──
    const bool up = set.Start(ZONE, mon, BOOT_OK_MS);
    T(17, up, std::string("원래 사본 표로는 뜸(대조군) — ") + (up ? "/metrics 답함" : "안 뜸"));
    if (!up)
        return Finish(sb, set);
    const Metrics m0 = set.Read(mon);   // T19 판 앞

    std::string why;

    // ── T1 옛 DB 캐릭터(C) ──
    {
        const double skip0 = set.MetricSum(mon, "mmo_inv_load_skipped_total", 0);
        const bool in = Enter(C, port, why);
        const double skip1 = set.MetricSum(mon, "mmo_inv_load_skipped_total", 0);
        const Want w = Expected(C.job, C.level, C.model);
        const bool ok = in && C.listOk && C.list == C.model && w.ok && C.attack == w.attack && C.defense == w.defense && skip1 - skip0 == 0;
        T(1, ok, "C(900 = 뱀왕의 지팡이 +2 줄 하나뿐) 입장 → " + ShowEntry(C) + " · 불러오기 건너뜀 +" + S(static_cast<int64_t>(skip1 - skip0)) + " (기대 목록 " + Show(C.model) +
                     " · " + Show(w) + " · 건너뜀 +0)" + Pre(in, why));
        Leave(C, set, mon);
    }

    // ── T13 불러오기 부위 불일치(D) ──
    {
        const std::vector<std::pair<std::string, std::string>> wp = { { "reason", "wrong_part" } };
        const Metrics before = set.Read(mon);
        const bool in = Enter(D, port, why);
        const double d = Delta(before, set.Read(mon), "mmo_inv_load_skipped_total", wp);
        const Cells wantD = { { W_FEET, One(BOOTS) } };
        T(13, in && D.listOk && D.list == wantD, "D 입장 목록 " + (in ? (D.listOk ? Show(D.list) : std::string("(못 읽음)")) : why) + " (기대 " + Show(wantD) +
                                                     " — 901 발 · 902 무기 · 904 머리는 빠짐)");
        T(13, in && d == 3, "mmo_inv_load_skipped_total{reason=\"wrong_part\"} +" + ShowD(d) + " (기대 +3)" + Pre(in, why));
        const Want w = Expected(D.job, D.level, wantD);
        T(13, in && g_ready && w.ok && D.attack == w.attack && D.defense == w.defense,
          "D 능력치 공 " + S(D.attack) + " 방 " + S(D.defense) + " (기대 " + Show(w) + " — 바탕 + 903 몫만)" + Pre(in, why) + NotReady());
        Reply r;
        if (in)
            r = Act(D, true, W_HEAD);
        T(13, in && IsFail(r, W_HEAD, F_EMPTY), "D 가 901 을 뺌 → " + Show(r) + " (기대 " + FailText(F_EMPTY) + " · 칸 901)" + Pre(in, why));
        const bool left = Leave(D, set, mon);
        bool okDb = false;
        const Cells keep = { { W_HEAD, One(BOOTS) }, { W_BODY, One(DAGGER) }, { W_ACC, One(HELM) } };
        const Cells dbD = DbCells(db, D.id, okDb, "slot IN (901,902,904)");
        T(13, okDb && dbD == keep, std::string("D 가 나가 저장이 끝난 뒤(남은 저장 ") + (left ? "0" : "있음") + ") DB 901 · 902 · 904 줄 " + ShowDb(dbD, okDb) +
                                       " (기대 " + Show(keep) + " — 지우지 않음)");
    }

    // ── F 입장(지켜보는 사람) → A 입장 ──
    const bool fIn = Enter(F, port, why);
    Check(fIn && AtSeat(F, 46, 16), "F 입장 " + Where(F) + " (기대 (46,16))" + (fIn ? "" : " " + why));
    const bool aIn = Enter(A, port, why);
    const std::string aWhy = aIn ? "" : why;
    const Cells seedA = A.model;
    Check(aIn && AtSeat(A, 44, 16), "A 입장 " + Where(A) + " (기대 (44,16))" + (aIn ? "" : " " + why));
    {
        const Want w = Expected(A.job, A.level, A.model);
        T(10, aIn && g_ready && w.ok && A.attack == w.attack && A.defense == w.defense && A.maxHp == w.maxHp,
          "A 입장 능력치 공 " + S(A.attack) + " 방 " + S(A.defense) + " 최대체력 " + S(A.maxHp) + " (기대 " + Show(w) + " — 바탕 + 독니검)" + Pre(aIn, aWhy) + NotReady());
        T(3, aIn && A.listOk && BagOf(A.list) == BagOf(seedA),
          "A 처음 입장 목록의 묶음 " + (aIn && A.listOk ? Show(BagOf(A.list)) : std::string("(못 읽음)")) + " (기대 심은 묶음 " + Show(BagOf(seedA)) + ")" + Pre(aIn, aWhy));
    }
    if (fIn && aIn)
        LooksOf(F, A.me.playerId, 300);   // A 가 F 앞에 나타날 때 온 겉모습(독니검) — 걸음 몫이 아니다

    // ── T5 · T10 · T16 — 시험 아이템 넷을 차례로 끼움 ──
    //   placed · armorSteps — 「안 받았다」 · 「버리기가 거절됐다」는 끼우기가 실제로 됐을 때만 뜻이 있다(구현 전엔 끼우기가 거절돼 그냥 통과하던 칸 · T15 · T16)
    bool placed[PARTS] = {};                       // T5 에서 그 부위 칸에 실제로 끼워졌나
    int armorSteps = 0;                            // A 가 처음 나가기 전 보호구 · 장신구 끼우기 · 빼기 성공 수(T5 넷 · T6 넷 · 다시 끼움 넷 = 12)
    {
        const struct
        {
            uint16_t bag;
            int32_t item;
            uint16_t worn;
            const char* title;
        } fours[] = { { 0, HELM, W_HEAD, nullptr },
                      { 1, ARMOR, W_BODY, "시험 갑옷이 몸통 칸(902)으로 감" },
                      { 2, BOOTS, W_FEET, "시험 신발이 발 칸(903)으로 감" },
                      { 3, NECK, W_ACC, "시험 목걸이가 장신구 칸(904)으로 감" } };
        for (const auto& f : fours)
        {
            Step s;
            if (aIn)
                s = DoStep(A, F, false, f.bag, f.item, f.worn, f.item == HELM ? QUIET_MS : 100);
            else
                ModelSwap(A.model, f.worn, f.bag);
            placed[f.worn - WORN] = aIn && s.swapOk;
            armorSteps += aIn && s.swapOk ? 1 : 0;
            T(5, aIn && s.swapOk, "A 가 가방 " + S(f.bag) + "(" + S(f.item) + ")을 끼움 → " + (aIn ? ShowStep(s) : std::string()) + Pre(aIn, aWhy), f.title);
            T(10, aIn && s.statsOk, S(f.item) + " 끼움 → " + (aIn ? s.statsText : std::string()) + Pre(aIn, aWhy));
            if (f.item == HELM)
                T(16, aIn && fIn && s.swapOk && s.looks.empty(),
                  "A 가 9001(머리)을 끼움 → F 가 " + S(QUIET_MS * 2) + "ms 안에 받은 A 의 ACTOR_LOOK " + Show(s.looks) + " (기대 없음)" +
                      Pre(aIn && fIn && s.swapOk, !aIn ? aWhy : !fIn ? std::string("F 입장 못 함") : std::string("9001 끼우기가 안 됨(T5) — 끼우지 않아서 안 받은 것일 수 있음")));
        }
    }

    // ── T4 맞바꾸기 — 독니검이 낀 채 낡은 단검(가방 4)을 끼움 ──
    {
        Step s;
        if (aIn)
            s = DoStep(A, F, false, 4, DAGGER, WORN, 300);
        else
            ModelSwap(A.model, WORN, 4);
        T(4, aIn && s.swapOk && s.cb == One(VENOM), "A 가 가방 4(낡은 단검)를 끼움 → " + (aIn ? ShowStep(s) : std::string()) + Pre(aIn, aWhy));
        T(10, aIn && s.statsOk, "독니검 → 낡은 단검 → " + (aIn ? s.statsText : std::string()) + Pre(aIn, aWhy));
        T(16, aIn && fIn && s.looks.size() == 1 && s.looks[0] == DAGGER, "A 가 무기를 바꿈 → F 가 받은 A 의 ACTOR_LOOK 무기 " + Show(s.looks) + " (기대 [4] 한 장)" +
                                                                            Pre(aIn && fIn, aIn ? "F 입장 못 함" : aWhy));
    }

    // ── T15 착용 칸은 버리기가 못 건드림 ──
    for (const auto& [slot, item] : { std::pair<uint16_t, int32_t>{ W_HEAD, HELM }, std::pair<uint16_t, int32_t>{ W_ACC, NECK } })
    {
        Reply r;
        if (aIn)
            r = Discard(A, slot, item);
        const bool worn = placed[slot - WORN];   // 빈 칸이면 BAD_SLOT 이 「착용 칸이라서」인지 「빈 칸 · 모르는 칸이라서」인지 못 가른다
        const bool ok = aIn && worn && r.discards.size() == 1 && r.discards[0].first == slot && r.discards[0].second == DISCARD_BAD_SLOT && r.grounds == 0 && r.slots.empty();
        T(15, ok, "A 가 끼운 " + S(slot) + "(" + S(item) + ")을 버림 → " + Show(r) + " (기대 버리기 거절 BAD_SLOT(1) 칸 " + S(slot) + " · 땅 CREATE 0 · 칸 패킷 0)" +
                      Pre(aIn && worn, !aIn ? aWhy : S(slot) + " 끼우기가 안 됨(T5) — 빈 칸 버리기라 착용 칸 막기를 못 봄"));
    }

    // ── T6 빼기 — 다섯 칸을 하나씩 · 장비 탭의 가장 낮은 빈 칸으로 ──
    for (const uint16_t w : { WORN, W_HEAD, W_BODY, W_FEET, W_ACC })
    {
        Step s;
        if (aIn)
            s = DoStep(A, F, true, w, 0, w, w == WORN ? 300 : 100);
        else
            ModelSwap(A.model, w, FirstEmptyEquipTab(A.model));
        if (w != WORN)
            armorSteps += aIn && s.swapOk ? 1 : 0;
        T(6, aIn && s.swapOk, "A 가 " + S(w) + "(" + PART_NAME[w - WORN] + ")을 뺌 → " + (aIn ? ShowStep(s) : std::string()) + Pre(aIn, aWhy));
        T(10, aIn && s.statsOk, S(w) + " 뺌 → " + (aIn ? s.statsText : std::string()) + Pre(aIn, aWhy));
        if (w == WORN)
            T(16, aIn && fIn && s.looks.size() == 1 && s.looks[0] == 0, "A 가 무기를 뺌 → F 가 받은 A 의 ACTOR_LOOK 무기 " + Show(s.looks) + " (기대 [0] 한 장)" +
                                                                       Pre(aIn && fIn, aIn ? "F 입장 못 함" : aWhy));
    }
    {
        const struct
        {
            bool unequip;
            uint16_t slot;
            int reason;
            const char* what;
        } bad[] = { { true, W_HEAD, F_EMPTY, "빈 착용 칸 901 을 뺌" },
                    { true, 0, F_BAD_SLOT, "가방 칸 번호 0 을 빼기로 보냄" },
                    { true, W_PAST, F_BAD_SLOT, "905(착용 칸 밖)를 뺌" },
                    { false, W_HEAD, F_BAD_SLOT, "착용 칸 901 을 끼우기로 보냄" } };
        for (const auto& b : bad)
        {
            Reply r;
            if (aIn)
                r = Act(A, b.unequip, b.slot, 0);
            T(6, aIn && IsFail(r, b.slot, b.reason), std::string(b.what) + " → " + Show(r) + " (기대 " + FailText(b.reason) + " · 칸 " + S(b.slot) + " · 칸 패킷 0)" + Pre(aIn, aWhy));
        }
    }

    // ── 다시 끼움(T2 앞) — 900:4 · 901:9001 · 902:9002 · 903:9003 · 904:9004 ──
    {
        const struct
        {
            uint16_t bag;
            int32_t item;
            uint16_t worn;
        } again[] = { { 0, DAGGER, WORN }, { 1, HELM, W_HEAD }, { 2, ARMOR, W_BODY }, { 3, BOOTS, W_FEET }, { 6, NECK, W_ACC } };
        int okCount = 0;
        std::string notes;
        for (const auto& g : again)
        {
            Step s;
            if (aIn)
                s = DoStep(A, F, false, g.bag, g.item, g.worn, g.worn == WORN ? 300 : 100);
            else
                ModelSwap(A.model, g.worn, g.bag);
            okCount += s.swapOk ? 1 : 0;
            if (g.worn != WORN)
                armorSteps += aIn && s.swapOk ? 1 : 0;
            if (!s.swapOk)
                notes += " · 가방 " + S(g.bag) + "→" + S(g.worn) + ": " + (aIn ? ShowStep(s) : std::string("못 함"));
            T(10, aIn && s.statsOk, "다시 끼움 " + S(g.item) + " → " + (aIn ? s.statsText : std::string()) + Pre(aIn, aWhy));
        }
        T(2, aIn && okCount == 5, "T6 에서 뺀 다섯을 다시 끼움 — 맞은 것 " + S(okCount) + "/5" + notes + Pre(aIn, aWhy));
        T(16, aIn && fIn && armorSteps == 12 && g_looksA == std::vector<int>({ DAGGER, 0, DAGGER }),
          "A 가 처음 나가기 전까지 F 가 받은 A 의 ACTOR_LOOK 무기 " + Show(g_looksA) + " · 보호구 · 장신구 끼우기 · 빼기 성공 " + S(armorSteps) +
              "/12 (기대 [4 · 0 · 4] — 무기 칸이 바뀐 셋뿐 · 보호구 · 장신구 열둘은 0)" +
              Pre(aIn && fIn && armorSteps == 12, !aIn ? aWhy : !fIn ? std::string("F 입장 못 함") : std::string("보호구 · 장신구 걸음이 덜 됨 — 0 장이 「안 보내서」인지 「안 끼워서」인지 못 가름")));
    }

    // ── T2 다섯 칸 저장과 다시 접속 ──
    bool aBack = false;
    {
        const int atk = A.attack, def = A.defense, maxHp = A.maxHp;
        const Want w = Expected(A.job, A.level, A.model);
        const Cells wantWorn = WornOf(A.model);
        const bool left = aIn && Leave(A, set, mon);
        bool okDb = false;
        Cells dbWorn;
        const bool saved = aIn && WaitDb([&] {
            dbWorn = DbCells(db, A.id, okDb, "slot BETWEEN 900 AND 904");
            return okDb && dbWorn == wantWorn;
        }, DB_WAIT_MS);
        T(2, saved, std::string("A 가 나감(남은 저장 ") + (left ? "0" : "있음") + ") → DB 900~904 " + ShowDb(dbWorn, okDb) + " (기대 " + Show(wantWorn) + ")" + Pre(aIn, aWhy));
        const bool back = aIn && Enter(A, port, why);
        aBack = back;
        const bool listSame = back && A.listOk && A.list == A.model;
        T(2, listSame && WornOf(A.list) == wantWorn,
          "다시 들어온 입장 목록 " + (back ? (A.listOk ? Show(A.list) : std::string("(못 읽음)")) : why) + " (기대 " + Show(A.model) + ")" + Pre(aIn, aWhy));
        T(2, back && g_ready && w.ok && A.attack == atk && A.defense == def && A.maxHp == maxHp && A.attack == w.attack && A.defense == w.defense && A.maxHp == w.maxHp,
          "다시 들어온 능력치 공 " + S(A.attack) + " 방 " + S(A.defense) + " 최대체력 " + S(A.maxHp) + " (기대 나가기 전 공 " + S(atk) + " 방 " + S(def) + " 최대체력 " + S(maxHp) +
              " = " + Show(w) + ")" + Pre(aIn, aWhy) + NotReady());
    }

    // ── T11 차례는 바탕 → 장비 → 버프 (A 의 다시 접속 뒤 — 머리 주석 ①) ──
    {
        std::vector<std::pair<int, int>> got;
        const Want w1 = Expected(A.job, A.level, A.model, g_buffMul);
        if (aBack)
        {
            Drain(A);
            Beat();
            MSG_C2S_USE_SKILL m{};
            m.targetActorId = 0;
            m.skillId = SKILL_DOUBLE;
            A.bot.Send(m);
            const Reply r = Await(A, [](const Reply& x) { return !x.stats.empty(); });
            got = r.stats;
        }
        T(11, aBack && g_ready && w1.ok && got.size() == 1 && got[0].first == w1.attack,
          "A 가 이중공격(스킬 3)을 검 → MY_STATS " + (got.empty() ? std::string("안 옴") : "공 " + S(got.back().first)) + " (기대 (바탕 + 장비 공격력) × " + S(g_buffMul) + " = " +
              S(w1.attack) + ")" + Pre(aBack, "A 다시 입장 못 함") + NotReady());
        Step s;
        if (aBack)
            s = DoStep(A, F, false, 5, FANG, WORN, 100);
        else
            ModelSwap(A.model, WORN, 5);
        const Want w2 = Expected(A.job, A.level, A.model, g_buffMul);
        const Want plain = Expected(A.job, A.level, A.model);
        const auto base = LevelOf(A.job, A.level);
        const int64_t wrong = base ? base->attack * g_buffMul + (plain.attack - base->attack) : -1;   // 장비를 버프 뒤에 더하면 바탕×배수 + 장비
        const bool ok = aBack && s.swapOk && g_ready && w2.ok && s.r.stats.size() == 1 && s.r.stats[0].first == w2.attack;
        T(11, ok, "버프가 걸린 채 무기를 엄니 단검(가방 5)으로 바꿈 → " + (aBack ? Show(s.r) : std::string()) + " (기대 칸 900=" + S(FANG) + " · 4 가 가방 5 · 공 " + S(w2.attack) +
                      " — 차례가 틀리면 " + S(wrong) + ")" + Pre(aBack, "A 다시 입장 못 함") + NotReady());
    }

    // ── T3 끼우고 빼도 아이템이 늘거나 줄지 않음 — 처음 입장 목록 · 봇 장부 · 끝 DB ──
    {
        const bool left = aBack && Leave(A, set, mon);
        bool okDb = false;
        Cells dbA;
        const bool same = aIn && WaitDb([&] {
            dbA = DbCells(db, A.id, okDb);
            return okDb && dbA == A.ledger;
        }, DB_WAIT_MS);
        const auto seedBag = BagOf(seedA);
        T(3, aIn && BagOf(A.ledger) == seedBag && A.ledger == A.model,
          "A 봇 장부(입장 목록 + 받은 칸 패킷 전부) " + Show(A.ledger) + " — 묶음 " + Show(BagOf(A.ledger)) + " (기대 묶음 " + Show(seedBag) + " · 칸까지 " + Show(A.model) +
              " · 요청 없이 온 칸 패킷 " + S(g_stray) + ")" + Pre(aIn, aWhy));
        T(3, same && BagOf(dbA) == seedBag,
          std::string("A 가 나간 뒤(남은 저장 ") + (left ? "0" : "있음") + ") 끝 DB " + ShowDb(dbA, okDb) + " — 묶음 " + Show(BagOf(dbA)) + " (기대 봇 장부와 같음 · 묶음 " +
              Show(seedBag) + ")" + Pre(aIn, aWhy));
    }

    // ── T7 · T8 · T9 — B(직업 2 · 5레벨) ──
    {
        const bool in = Enter(B, port, why);
        const std::string bWhy = in ? "" : why;
        Check(in && B.listOk && B.list == B.model, "B 입장 목록 " + (in ? (B.listOk ? Show(B.list) : std::string("(못 읽음)")) : why) + " (기대 " + Show(B.model) + ")");
        const std::vector<std::pair<std::string, std::string>> wj = { { "reason", "wrong_job" } }, ll = { { "reason", "level_too_low" } };
        {
            const Metrics before = set.Read(mon);
            Reply r;
            if (in)
                r = Act(B, false, 0, HELM);
            const double d = Delta(before, set.Read(mon), "mmo_equip_rejected_total", wj);
            bool okDb = false;
            const Cells dbB = DbCells(db, B.id, okDb);
            T(7, in && IsFail(r, 0, F_WRONG_JOB) && d == 1 && okDb && dbB == B.model,
              "B 가 9001(직업 1 전용)을 끼움 → " + Show(r) + " · wrong_job +" + ShowD(d) + " · DB " + ShowDb(dbB, okDb) + " (기대 " + FailText(F_WRONG_JOB) +
                  " 칸 0 · 칸 패킷 · MY_STATS 0 · +1 · DB 그대로 " + Show(B.model) + ")" + Pre(in, bWhy));
        }
        {
            const Metrics before = set.Read(mon);
            Reply r;
            if (in)
                r = Act(B, false, 1, ARMOR);
            const double d = Delta(before, set.Read(mon), "mmo_equip_rejected_total", ll);
            T(8, in && IsFail(r, 1, F_LEVEL_TOO_LOW) && d == 1,
              "B(5레벨)가 9002(요구 레벨 " + S(Item(ARMOR).reqLevel) + ")를 끼움 → " + Show(r) + " · level_too_low +" + ShowD(d) + " (기대 " + FailText(F_LEVEL_TOO_LOW) +
                  " 칸 1 · 칸 패킷 0 · +1)" + Pre(in, bWhy));
        }
        // 대조군(T8) + 그 1초 안에 거절 셋(T9) — 대기(COOLDOWN)보다 직업 · 레벨이 먼저, 그보다 ITEM_CHANGED 가 먼저
        {
            Reply ok, after;
            int64_t sentGap = -1;
            if (in)
            {
                Drain(B);
                SendEquip(B, 2, BOOTS);
                ok = Await(B, [](const Reply& x) { return x.slots.size() >= 2 || !x.fails.empty(); }, 0);
                if (ok.slots.size() >= 2)
                {
                    const int64_t t0 = NowMs();
                    SendEquip(B, 0, HELM);
                    SendEquip(B, 1, ARMOR);
                    SendEquip(B, 1, HELM);   // 칸 1 은 9002 — 화면이 옛것
                    sentGap = NowMs() - t0;
                    after = Await(B, [](const Reply& x) { return x.fails.size() >= 3; });
                }
                Absorb(B, ok, false);
                Absorb(B, after, false);
            }
            ModelSwap(B.model, W_FEET, 2);
            T(8, in && IsSwap(ok, W_FEET, One(BOOTS), 2, EMPTY_CELL), "대조군 — B 가 9003(공용 · 요구 레벨 " + S(Item(BOOTS).reqLevel) + ")을 끼움 → " + Show(ok) +
                                                                     " (기대 칸 패킷 둘 903=9003x1+0 · 2=빈칸)" + Pre(in, bWhy));
            const bool order = after.fails.size() == 3 && after.fails[0] == std::pair<uint16_t, int>(0, F_WRONG_JOB) &&
                               after.fails[1] == std::pair<uint16_t, int>(1, F_LEVEL_TOO_LOW) && after.fails[2] == std::pair<uint16_t, int>(1, F_ITEM_CHANGED);
            const bool ready = ok.slots.size() >= 2 && sentGap >= 0 && sentGap < 900;
            T(9, in && ready && order && after.slots.empty() && after.badSize == 0,
              "대조군 성공을 받자마자(" + (sentGap >= 0 ? S(sentGap) + "ms 안에" : std::string("못 보냄")) + ") 9001 · 9002 · 칸 1 에 itemId 9001 을 보냄 → " + Show(after) + " (기대 " + FailText(F_WRONG_JOB) + " 칸 0 · " +
                  FailText(F_LEVEL_TOO_LOW) + " 칸 1 · " + FailText(F_ITEM_CHANGED) + " 칸 1 — COOLDOWN(4) 아님 · 칸 패킷 0)" +
                  Pre(in && ready, in ? "대조군 끼우기가 안 됨 — 1초 안의 차례를 못 만듦" : bWhy));
        }
        Leave(B, set, mon);
    }

    // ── T12 강화는 무기만 · 강화 몫도 무기 칸만 — E ──
    {
        const bool in = Enter(E, port, why);
        const std::string eWhy = in ? "" : why;
        const int32_t smith = in ? FindNpc(E.bot, SMITH) : 0;
        const Want w = Expected(E.job, E.level, E.model);
        T(12, in && E.listOk && E.list == E.model && g_ready && w.ok && E.attack == w.attack && E.defense == w.defense,
          "E 입장 → " + ShowEntry(E) + " (기대 목록 " + Show(E.model) + " · " + Show(w) + " — 공격력 = 바탕 + 단검 + 강화 2단계 · 903 의 +3 몫 없음)" + Pre(in, eWhy) + NotReady());
        const bool ready = in && smith != 0;
        const std::string rWhy = in ? "E 에게 대장장이가 안 보임" : eWhy;
        const std::vector<std::pair<std::string, std::string>> ne = { { "reason", "not_equip" } };
        const Metrics before = set.Read(mon);
        Reply r1, r2;
        if (ready)
        {
            r1 = Enhance(E, smith, 0, HELM, 0);
            r2 = Enhance(E, smith, W_FEET, BOOTS, 3);
        }
        const double d = Delta(before, set.Read(mon), "mmo_enhance_rejected_total", ne);
        auto isNotEquip = [](const Reply& r, uint16_t slot, int level) {
            return r.enhances.size() == 1 && std::get<0>(r.enhances[0]) == slot && std::get<1>(r.enhances[0]) == ENH_NOT_EQUIP && std::get<2>(r.enhances[0]) == level &&
                   r.money.empty() && r.slots.empty() && r.badSize == 0;
        };
        T(12, ready && isNotEquip(r1, 0, 0), "가방 0(9001 +0) 강화 → " + Show(r1) + " (기대 결과 NOT_EQUIP(9) 칸 0 단계 0 · 돈 · 칸 패킷 0)" + Pre(ready, rWhy));
        T(12, ready && isNotEquip(r2, W_FEET, 3), "착용 903(9003 +3) 강화 → " + Show(r2) + " (기대 결과 NOT_EQUIP(9) 칸 903 단계 3 · 돈 · 칸 패킷 0)" + Pre(ready, rWhy));
        T(12, ready && d == 2, "mmo_enhance_rejected_total{reason=\"not_equip\"} +" + ShowD(d) + " (기대 +2)" + Pre(ready, rWhy));
        const int64_t money0 = E.money;
        Reply r3;
        if (ready)
            r3 = Enhance(E, smith, WORN, DAGGER, 2);
        const int64_t wantMoney = money0 - EnhCost(3);
        bool ok3 = r3.enhances.size() == 1 && std::get<0>(r3.enhances[0]) == WORN && r3.money.size() == 1 && r3.money[0] == wantMoney && r3.badSize == 0;
        if (ok3 && std::get<1>(r3.enhances[0]) == ENH_SUCCESS)
            ok3 = std::get<2>(r3.enhances[0]) == 3 && r3.slots.size() == 1 && r3.slots[0].first == WORN && r3.slots[0].second == One(DAGGER, 3);
        else if (ok3)
            ok3 = std::get<1>(r3.enhances[0]) == ENH_FAILED && std::get<2>(r3.enhances[0]) == 2 && r3.slots.empty();
        T(12, ready && ok3, "대조군 — 착용 900(낡은 단검 +2) 강화 → " + Show(r3) + " (기대 SUCCESS(단계 3 · 칸 900=4x1+3) 나 FAILED(단계 2 · 칸 패킷 0) · 돈 " + S(money0) + " − 3단계 비용 " +
                                  S(EnhCost(3)) + " = " + S(wantMoney) + ")" + Pre(ready, rWhy));
        Leave(E, set, mon);
    }

    // ── T14 최대 체력 장비와 저장 차례 — G ──
    {
        const bool in = Enter(G, port, why);
        const std::string gWhy = in ? "" : why;
        const int hp0 = G.hp;
        Reply r;
        if (in)
            r = Act(G, false, 0, NECK);
        ModelSwap(G.model, W_ACC, 0);
        const Want w = Expected(G.job, G.level, G.model);
        T(14, in && g_ready && w.ok && IsSwap(r, W_ACC, One(NECK), 0, EMPTY_CELL) && r.hps.size() == 1 && r.hps[0].first == hp0 && r.hps[0].second == w.maxHp,
          "G(체력 " + S(hp0) + ")가 9004 를 끼움 → " + Show(r) + " (기대 904=9004 · 0=빈칸 · 내 ACTOR_STATS 한 장 체력 " + S(hp0) + " 그대로 / 최대 " + S(w.maxHp) + ")" + Pre(in, gWhy) + NotReady());
        Reply u;
        if (in)
        {
            Drain(G);
            Beat();
            MSG_C2S_USE_ITEM m{};
            m.slot = 100;
            m.itemId = POTION;
            G.bot.Send(m);
            u = Await(G, [](const Reply& x) { return !x.slots.empty() && !x.hps.empty(); });
        }
        T(14, in && w.ok && !u.hps.empty() && u.hps.back().first == w.maxHp && u.hps.back().second == w.maxHp && u.slots.size() == 1 && u.slots[0].second == Cell{ POTION, 2, 0 },
          "금창약(칸 100)을 씀 → " + Show(u) + " (기대 칸 100=1x2+0 · 체력 " + S(w.maxHp) + "/" + S(w.maxHp) + " — 새 최대까지 참)" + Pre(in, gWhy));
        const bool left = in && Leave(G, set, mon);
        const int64_t dbHp = in ? DbInt(db, "SELECT hp FROM characters WHERE character_id=" + S(G.id) + ";") : -1;
        const bool back = in && Enter(G, port, why);
        T(14, back && w.ok && G.hp == w.maxHp && G.maxHp == w.maxHp,
          std::string("G 가 나갔다(남은 저장 ") + (left ? "0" : "있음") + " · DB hp " + S(dbHp) + ") 다시 들어옴 → 체력 " + S(G.hp) + "/" + S(G.maxHp) + " (기대 " + S(w.maxHp) + "/" +
              S(w.maxHp) + " — 불러오기 → 능력치 세우기 → 체력 넣기 차례가 깨지면 바탕 최대로 깎인다)" + Pre(in, gWhy));
        if (back)
            Leave(G, set, mon);
    }

    // ── T19 지표 대조와 지나간 양 ──
    {
        if (F.in)
            Idle(F.bot, 30);
        const Metrics m1 = set.Read(mon);
        std::string text;
        bool okOp = true;
        int okSum[2] = {};
        for (int op = 0; op < 2; ++op)
        {
            for (int p = 0; p < PARTS; ++p)
                okSum[op] += g_ok[op][p];
            const double d = Delta(m0, m1, "mmo_equip_total", { { "op", op ? "unequip" : "equip" } });
            okOp = okOp && d == okSum[op];
            text += std::string(op ? " · " : "") + (op ? "unequip " : "equip ") + ShowD(d) + "(봇 " + S(okSum[op]) + ")";
        }
        T(19, okOp, "mmo_equip_total{op} 판 앞뒤 차 " + text + " (기대 = 봇이 받은 성공 수)");
        bool okPart = true;
        text.clear();
        for (int op = 0; op < 2; ++op)
        {
            double sum = 0;
            bool any = true;
            for (int p = 0; p < PARTS; ++p)
            {
                const double d = Delta(m0, m1, "mmo_equip_part_total", { { "op", op ? "unequip" : "equip" }, { "part", PART_LABEL[p] } });
                okPart = okPart && d == g_ok[op][p];
                any = any && d >= 0;
                sum += d < 0 ? 0 : d;
                text += std::string(text.empty() ? "" : " · ") + (op ? "unequip/" : "equip/") + PART_LABEL[p] + " " + ShowD(d) + "(봇 " + S(g_ok[op][p]) + ")";
            }
            okPart = okPart && any && sum == okSum[op];
        }
        T(19, okPart, "mmo_equip_part_total{op,part} 판 앞뒤 차 " + text + " (기대 = 봇이 받은 부위별 성공 · Σ part = op 합)");
        bool okRej = g_rejStray == 0;
        text.clear();
        int rejSum = 0;
        for (int i = 0; i < FAILS; ++i)
        {
            const double d = Delta(m0, m1, "mmo_equip_rejected_total", { { "reason", FAIL_LABEL[i] } });
            okRej = okRej && d == g_rej[i];
            rejSum += g_rej[i];
            text += std::string(i ? " · " : "") + FAIL_LABEL[i] + " " + ShowD(d) + "(봇 " + S(g_rej[i]) + ")";
        }
        T(19, okRej, "mmo_equip_rejected_total{reason} 판 앞뒤 차 " + text + " · 사유 값이 0..9 밖 " + S(g_rejStray) + " (기대 = 봇이 받은 EQUIP_FAIL 사유별 수)");
        bool allParts = true;
        for (int p = 0; p < PARTS; ++p)
            allParts = allParts && g_ok[0][p] > 0;
        T(19, okSum[0] >= 10 && allParts && rejSum > 0,
          "지나간 양 — 끼우기 성공 " + S(okSum[0]) + " (기대 ≥ 10) · 부위 다섯 모두 > 0 " + (allParts ? "예" : "아니오") + " · 거절 " + S(rejSum) + " (기대 > 0)");
        int mismatch = 0;
        std::string note;
        size_t received = 0;
        for (const Person* p : { &A, &B, &C, &D, &E, &F, &G })
        {
            mismatch += p->bot.SizeMismatch();
            received += p->bot.Received();
            if (p->bot.SizeMismatch() && note.empty())
                note = std::string(" · 첫 어긋남 ") + p->name + ": " + p->bot.MismatchNote();
        }
        T(19, mismatch == 0 && received > 0, "봇 일곱이 받은 패킷 " + S(static_cast<int64_t>(received)) + "장 중 크기 어긋남 " + S(mismatch) + " (기대 0 · WireSize)" + note);
    }

    // ── 본 판 끝 — 다 나가고 존을 끈다 ──
    if (F.in)
        Leave(F, set, mon);
    set.Kill(ZONE);

    // ── T18 이동 속도 장비 — 9099 를 더한 사본 표로 따로 띄운 판 ──
    {
        const std::string original = sb.ReadTable(ITEM_CSV);
        std::string withRow = original;
        const std::string eol = withRow.find("\r\n") != std::string::npos ? "\r\n" : "\n";
        if (!withRow.empty() && withRow.back() != '\n')
            withRow += eol;
        withRow += SPEED_ROW + eol;
        const bool swapped = sb.ReplaceTable(ITEM_CSV, withRow) && sb.ReadTable(ITEM_CSV) == withRow;
        const bool up2 = swapped && set.Start(ZONE, mon, BOOT_OK_MS);
        const bool fIn2 = up2 && Enter(F, port, why);
        const bool hIn = up2 && Enter(H, port, why);
        const bool ready = up2 && fIn2 && hIn && H.listOk && At(H.list, 0) == One(SPEED_BOOTS);
        const std::string rWhy = !swapped ? "사본 표를 못 바꿈" : !up2 ? "9099 를 더한 표로 존이 안 뜸" : !(fIn2 && hIn) ? why : "H 입장 목록에 9099 없음 " + ShowEntry(H);
        const int speed0 = H.in ? H.me.speed : -1;
        auto speeds = [](Person& who, int32_t actorId, int ms) {
            std::vector<int> v;
            for (const auto& q : who.bot.Collect(MsgType::S2C_ACTOR_SPEED, ms))
                if (q.bytes.size() == sizeof(MSG_S2C_ACTOR_SPEED) && Get<int32_t>(q.bytes, offsetof(MSG_S2C_ACTOR_SPEED, actorId)) == actorId)
                    v.push_back(Get<int32_t>(q.bytes, offsetof(MSG_S2C_ACTOR_SPEED, speed)));
            return v;
        };
        Reply r1, r2;
        std::vector<int> h1, f1, h2, f2;
        if (ready)
        {
            speeds(H, H.me.playerId, 0);
            speeds(F, H.me.playerId, 100);
            r1 = Act(H, false, 0, SPEED_BOOTS);
            h1 = speeds(H, H.me.playerId, 100);
            f1 = speeds(F, H.me.playerId, 300);
            r2 = Act(H, true, W_FEET);
            h2 = speeds(H, H.me.playerId, 100);
            f2 = speeds(F, H.me.playerId, 300);
        }
        const std::vector<int> up1 = { speed0 + SPEED_ADD }, back1 = { speed0 };
        T(18, ready && IsSwap(r1, W_FEET, One(SPEED_BOOTS), 0, EMPTY_CELL) && h1 == up1 && f1 == up1,
          "H(입장 속도 " + S(speed0) + ")가 9099(move_speed:add:" + S(SPEED_ADD) + ")를 끼움 → " + Show(r1) + " · ACTOR_SPEED H " + Show(h1) + " · F " + Show(f1) + " (기대 903=9099 · 둘 다 [" +
              S(speed0 + SPEED_ADD) + "])" + Pre(ready, rWhy));
        T(18, ready && IsSwap(r2, W_FEET, EMPTY_CELL, 0, One(SPEED_BOOTS)) && h2 == back1 && f2 == back1,
          "H 가 903 을 뺌 → " + Show(r2) + " · ACTOR_SPEED H " + Show(h2) + " · F " + Show(f2) + " (기대 0=9099 · 둘 다 [" + S(speed0) + "])" + Pre(ready, rWhy));
        if (H.in)
            Leave(H, set, mon);
        if (F.in)
            Leave(F, set, mon);
        const bool restored = sb.ReplaceTable(ITEM_CSV, original) && sb.ReadTable(ITEM_CSV) == original;
        Check(restored, "T18 뒤 사본 표 되돌림");
        set.Kill(ZONE);
    }

    return Finish(sb, set);
}
