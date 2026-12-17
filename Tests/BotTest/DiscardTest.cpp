// 봇 테스트 — 아이템 버리기 (주요 테스트). 깨지면 아이템이 두 벌이 되거나(가방에 남고 땅에도 생김) 사라진다(가방에서 빠졌는데 땅에 없음)
//   설계 = MyDocs/claude-plans/ai-pipeline-night/phase2-c2-discard-design.md 5절. 와이어 번호 · 크기 · 사유 값은 숫자로 비교한다
//   (이름으로 비교하면 Protocol.h 와 같이 바뀌어 못 잡는다 — 공정 정의 테스트 단계 규칙)
//   1 버리기     : A 금창약 10 중 3 → A 칸 7 · A 와 옆의 B 가 땅 CREATE(DROP · 금창약 · 3 · A 자리) 한 장씩
//   2 남이 줍기  : B 가 주움(A 저장이 확정되기 전이면 NOT_OWNER — 풀릴 때까지 다시) → B 칸 금창약 3 · A 가 DELETE(PICKED · 주운 사람 B)
//   3 그 칸 전부 : 남은 7 을 다 버림 → 칸 빔 · 땅 CREATE 7
//   4 거절       : 빈 칸 · 범위 밖 · 착용 칸 · 개수 0 · −1 · 개수 넘침 · 거래 불가 · 거래창에 올린 칸 → 사유 · 칸 번호 · 칸 패킷 0 · 땅 CREATE 0
//   4b 짧은 요청 : 1바이트 짧게 → 답 없음 · 칸 · 땅 그대로 · 오류 수 +1
//   5 복사 없음  : 거래를 그만둔 뒤 다른 칸에서 2 버리고 끊음 → 다시 들어오면 가방 · DB 가 뺀 뒤 값
//   6 쓰러짐     : 쓰러진 뒤 버리기 → DEAD · 그 칸 번호 · 땅 CREATE 0
//   7 지표 대조  : 버린 개수 · 사유별 거절 수 · 땅에 놓인 수
//   8 저장 순서  : 버린 사람(C)의 저장이 DB 에 확정되기 전에는 남(D)이 못 줍는다 — 확정 전에 남이 줍고 존이 죽으면 둘 다 갖는다(복사).
//                  C 의 characters 행을 다른 DB 연결로 잠가(저장 묶음 첫 문장이 그 행 FOR UPDATE · DBWorker.cpp kOwnerSelectSql) C 저장만 붙잡는다
//                  R1 잠근 채 C 가 1 버림 → D 줍기 NOT_OWNER · R2 C 가 1 더 버리고 본인이 줍기 → 됨 · R3 잠금이 풀리면 D 가 주움 · DB C 4 · D 1
//                  R5 저장 묶음이 둘이면 첫 회신은 첫 묶음이 실은 것만 푼다 — 둘째 것은 둘째 회신까지 D 가 NOT_OWNER · 끝나면 DB C 1 · D 4
//                  설계 phase2-c2-discard-design.md 「저장 순서」 · 플랜 discard-lock-plan.md
//   9 복사 재현  : (R4) 존을 DB 일꾼 둘로 다시 띄우고 E 행을 잠근 채 E 가 1 버림 → F 줍기 시도 → (주웠다면 F 저장 확정까지 기다려) 존 강제 종료
//                  → DB E + F = 5 (6 이면 버린 하나가 둘에 있다 — 고치기 전 코드)
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <functional>
#include <optional>
#include <string>

#include "Bot.h"
#include "Db.h"
#include "ServerSet.h"
// ★ std::thread 를 쓰지 않는다 — 표준 <thread> 안의 <process.h> 가 이 폴더의 Process.h 로 잡혀(파일 이름 대소문자 무시)
//   _beginthreadex 를 못 찾고 컴파일이 깨진다(12-11). 잠금 연결은 스레드 없이 메인 스레드에서 mysql.exe 프로세스로 띄운다(8 LockHolder)

using namespace BotTest;
using TestHelp::Check;

// 와이어 못박기 — 설계서 3절의 숫자(Protocol.h 가 바뀌면 여기서 컴파일이 깨진다)
static_assert(sizeof(MSG_C2S_ITEM_DISCARD) == 14, "C2S_ITEM_DISCARD 14B (설계 3절 10B + 가방 정리 설계의 itemId 4B)");
static_assert(sizeof(MSG_S2C_ITEM_DISCARD_FAIL) == 7, "S2C_ITEM_DISCARD_FAIL 7B (설계 3절)");
static_assert(static_cast<uint16_t>(MsgType::C2S_ITEM_DISCARD) == 1120, "C2S_ITEM_DISCARD 1120 (설계 3절)");
static_assert(static_cast<uint16_t>(MsgType::S2C_ITEM_DISCARD_FAIL) == 1121, "S2C_ITEM_DISCARD_FAIL 1121 (설계 3절)");

namespace
{
    constexpr int TEST_NO = 11;                    // 캐릭터 번호 대역 900,000,011,000 ~
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr int WAIT_MS = 5000;
    constexpr int DB_WAIT_MS = 5000;
    constexpr int QUIET_MS = 500;                  // 거절 뒤 칸 · 땅 패킷이 안 오는지 지켜보는 시간 — 틱 40ms 의 열 배 넘게

    constexpr int32_t POTION = 1;                  // 금창약 — 쓰는 탭 · 99 쌓임 · 거래 가능
    constexpr int32_t HIDE = 3;                    // 뱀 가죽 — 기타 탭. 이 시험의 사본 표에서만 거래 불가(trade 0)로 바꾼다
    constexpr int32_t DAGGER = 4;                  // 낡은 단검 — 장비. 착용 칸 900 에 심는다
    constexpr uint16_t SLOT_A = 100, SLOT_B = 101; // Protocol.h INV_TAB_RANGES — 쓰는 탭 첫 칸 · 둘째 칸
    constexpr uint16_t SLOT_HIDE = 200;            // 기타 탭 첫 칸
    constexpr uint16_t SLOT_WORN = 900;            // 착용 칸(EQUIP_SLOT_FIRST)
    constexpr uint16_t SLOT_OUT = 99;              // 어느 탭 구간에도 없는 번호(장비 0~19 · 쓰는 100~119 · 기타 200~219)
    constexpr int A_POTIONS = 10, B_POTIONS = 5, HIDES = 5;

    // 와이어 값 — 설계서 3절 DiscardFail(숫자로)
    constexpr int DEAD = 0, BAD_SLOT = 1, IN_TRADE = 2, NOT_DROPPABLE = 3, BAD_COUNT = 4;
    constexpr uint8_t APPEAR_DROP = 1;             // GroundItemAppear::DROP
    constexpr uint8_t GONE_PICKED = 1;             // GroundItemGone::PICKED
    constexpr int PICK_NOT_OWNER = 2;              // PickupFail::NOT_OWNER

    // 8 저장 순서 — C · D 는 앞 칸들이 땅에 남긴 금창약(A 자리 30,30)에서 줍기 거리(2칸) 밖에 둔다
    constexpr int C_POTIONS = 5;
    constexpr int LOCK_SEC = 5;                    // C 행을 쥐는 시간 — R1 · R2 가 그 안에 끝난다(둘 다 패킷 왕복 몇 번)
    // 다른 연결이 행을 쥐고 SLEEP 중인가 — 잠금 연결의 트랜잭션은 SLEEP 동안 이 문장이 보인다
    constexpr const char* HELD_SQL = "SELECT COUNT(*) FROM information_schema.innodb_trx WHERE trx_query LIKE 'DO SLEEP%';";
    // 행을 기다리는 트랜잭션 수 — R5 가 줄 선 순서를 이것으로 확인한다
    constexpr const char* QUEUED_SQL = "SELECT COUNT(*) FROM information_schema.innodb_trx WHERE trx_state='LOCK WAIT';";
    constexpr int R5_LOCK_SEC = 3;                 // R5 가 두 번 이어 쥐는 시간 — 한 번 안에 조회 · 줍기 몇 번이 끝난다

    // 12-17 보호구 · 장신구 착용 칸 — 아이템 표의 attack 칸(7번째)을 지워 뒤 칸이 한 자리씩 당겨졌다. 끝에 붙은 slot · job · reqLevel · mods 빈칸은 앞머리 찾기라 안 적는다
    const std::string HIDE_ROW = "3,뱀 가죽,etc,99,0,136,0,40,1,";
    const std::string HIDE_ROW_NO_TRADE = "3,뱀 가죽,etc,99,0,136,0,40,0,";

    std::string g_a, g_b, g_c, g_d, g_e, g_f;

    std::string S(int64_t v) { return std::to_string(v); }
    std::string F(float v)
    {
        char b[32];
        std::snprintf(b, sizeof(b), "%.2f", v);
        return b;
    }

    int64_t DbInt(const Db& db, const std::string& sql)
    {
        const auto c = db.Row(GAME_DB, sql);
        return c.empty() ? -1 : std::atoll(c[0].c_str());
    }
    int64_t DbItem(const Db& db, const std::string& id, int32_t item)
    {
        return DbInt(db, "SELECT COALESCE(SUM(count),0) FROM inventory WHERE character_id=" + id + " AND item_id=" + S(item) + ";");
    }
    int64_t DbSlot(const Db& db, const std::string& id, uint16_t slot)
    {
        return DbInt(db, "SELECT COALESCE(SUM(count),0) FROM inventory WHERE character_id=" + id + " AND slot=" + S(slot) + ";");
    }

    bool WaitDb(const std::function<bool()>& pred, int ms)
    {
        return TestHelp::WaitUntil([&] {
            if (pred())
                return true;
            ::Sleep(200);
            return false;
        }, ms);
    }

    void Idle(Bot& bot, int ms)
    {
        bot.WaitAny(ms, [](const Packet&) { return false; });   // 받기만 한다(세지 않음)
    }

    struct Entered
    {
        MSG_S2C_CREATE_MY_PLAYER me{};
        int slotA = -1, slotB = -1, hide = -1, worn = -1;   // 입장 목록의 칸 개수(없으면 0)
    };

    std::optional<Entered> Enter(Bot& bot, int port, int64_t id)
    {
        if (!bot.Connect(port) || !bot.EnterDev(id))
            return std::nullopt;
        const auto me = bot.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS);
        if (!me)
            return std::nullopt;
        Entered e;
        e.me = *me;
        if (const auto inv = bot.WaitRaw(MSG_S2C_INVENTORY::TYPE, WAIT_MS))
        {
            bool ok = false;
            const auto entries = InventoryEntries(*inv, ok);
            if (ok)
            {
                e.slotA = e.slotB = e.hide = e.worn = 0;
                for (const auto& it : entries)
                {
                    if (it.slot == SLOT_A && it.itemId == POTION) e.slotA = it.count;
                    if (it.slot == SLOT_B && it.itemId == POTION) e.slotB = it.count;
                    if (it.slot == SLOT_HIDE && it.itemId == HIDE) e.hide = it.count;
                    if (it.slot == SLOT_WORN && it.itemId == DAGGER) e.worn = it.count;
                }
            }
        }
        return e;
    }

    // itemId = 그 칸에 있다고 보는 아이템 — 다르면 서버가 ITEM_CHANGED 로 거절한다(그 거절은 BagSortTest 가 본다)
    bool Discard(Bot& bot, uint16_t slot, int32_t count, int32_t itemId)
    {
        MSG_C2S_ITEM_DISCARD m{};
        m.header.size = sizeof(m);
        m.header.type = MSG_C2S_ITEM_DISCARD::TYPE;
        m.slot = slot;
        m.count = count;
        m.itemId = itemId;
        return bot.SendRaw(&m, sizeof(m));
    }

    // 줍기 한 번 — 그 아이템의 칸 패킷이 오면 그 칸 개수(count), 거절이 오면 사유(reason). 안 온 쪽은 -1
    struct PickResult
    {
        int count = -1;
        int reason = -1;
    };
    PickResult PickOnce(Bot& bot, int32_t itemId)
    {
        PickResult r;
        bot.Send(MSG_C2S_PICKUP{});
        const auto p = bot.WaitAny(WAIT_MS, [&](const Packet& q) {
            if (q.type == MSG_S2C_PICKUP_FAIL::TYPE)
                return q.bytes.size() == sizeof(MSG_S2C_PICKUP_FAIL);
            if (q.type != MSG_S2C_INVENTORY_SLOT::TYPE || q.bytes.size() != sizeof(MSG_S2C_INVENTORY_SLOT))
                return false;
            MSG_S2C_INVENTORY_SLOT m;
            std::memcpy(&m, q.bytes.data(), sizeof(m));
            return m.itemId == itemId;
        });
        if (!p)
            return r;
        if (p->type == MSG_S2C_PICKUP_FAIL::TYPE)
        {
            MSG_S2C_PICKUP_FAIL f;
            std::memcpy(&f, p->bytes.data(), sizeof(f));
            r.reason = f.reason;
        }
        else
        {
            MSG_S2C_INVENTORY_SLOT m;
            std::memcpy(&m, p->bytes.data(), sizeof(m));
            r.count = m.count;
        }
        return r;
    }

    // 풀릴 때까지 줍기 — NOT_OWNER(버린 사람의 저장이 아직 확정 전)면 100ms 뒤 다시. 다른 거절이면 그대로 돌려준다
    PickResult PickUntilUnlocked(Bot& bot, int32_t itemId, int ms, int& notOwner)
    {
        notOwner = 0;
        PickResult r;
        TestHelp::WaitUntil([&] {
            r = PickOnce(bot, itemId);
            if (r.reason != PICK_NOT_OWNER)
                return true;
            ++notOwner;
            ::Sleep(100);
            return false;
        }, ms);
        return r;
    }

    // 거절 한 번 — 사유와 요청 칸 번호를 돌려주고, 그 뒤 칸 패킷(본인) · 땅 CREATE(본인 · 옆 사람)가 안 왔는지 같이 본다. 거절이 안 오면 -1
    struct Reject
    {
        int reason = -1;
        int slot = -1;
        bool changed = false;
    };
    Reject Rejected(Bot& a, Bot& watcher)
    {
        Reject r;
        if (const auto f = a.WaitFor<MSG_S2C_ITEM_DISCARD_FAIL>(WAIT_MS))
        {
            r.reason = f->reason;
            r.slot = f->slot;
        }
        r.changed = !a.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, QUIET_MS).empty() |
                    !a.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 0).empty() |
                    !watcher.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 100).empty();   // 0ms 는 소켓을 안 읽는다 — 지켜보는 봇은 위에서 안 읽었다
        return r;
    }

    std::string Tail(const std::string& s, size_t n = 1500)
    {
        return s.size() > n ? s.substr(s.size() - n) : s;
    }

    int Fail(Sandbox& sb, ServerSet& set)
    {
        std::printf("--- 존 로그 끝\n%s\n", Tail(set.Log(ZONE)).c_str());
        sb.Keep();
        return TestHelp::Finish("bot_item_discard");
    }

    std::string Rejects(const char* reason) { return std::string("mmo_inv_discard_rejected_total{reason=\"") + reason + "\"}"; }
    // 8 — 다른 DB 연결이 한 캐릭터의 characters 행을 sec 초 동안 쥔다(mysql.exe 가 SLEEP 동안 안 끝난다)
    //   ★ 메인 스레드에서 띄우고 기다리지 않는다. 다른 스레드에서 RunCapture 로 띄우면, 그때 메인 스레드가 열어 둔 DB 조회의
    //   상속되는 파이프 끝(RunCapture 의 outW)을 이 프로세스가 물려받아 그 조회가 잠금이 끝날 때까지 출력 끝을 못 본다
    //   (12-11 — 잠금 확인 조회 한 번이 5047ms 걸려 잠금이 풀린 뒤에야 시험이 시작됐다). 여기서는 띄우는 순간 열린 파이프가 없다.
    //   출력은 버리고 성공은 끝 코드로 본다
    struct LockHolder
    {
        PROCESS_INFORMATION pi{};

        bool Start(const Db& db, const std::string& characterId, int sec)
        {
            const std::string sql = "START TRANSACTION;\nSELECT character_id FROM characters WHERE character_id=" + characterId + " FOR UPDATE;\n"
                                    "DO SLEEP(" + std::to_string(sec) + ");\nCOMMIT;\n";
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
        // 끝날 때까지 기다린다 — 끝 코드 0 이면 true. 시한을 넘기면 죽이고 false
        bool Join(DWORD timeoutMs)
        {
            if (!pi.hProcess)
                return false;
            if (::WaitForSingleObject(pi.hProcess, timeoutMs) != WAIT_OBJECT_0)
                ::TerminateProcess(pi.hProcess, 1);
            DWORD code = 1;
            ::GetExitCodeProcess(pi.hProcess, &code);
            ::CloseHandle(pi.hThread);
            ::CloseHandle(pi.hProcess);
            pi = {};
            return code == 0;
        }
        ~LockHolder() { Join(LOCK_SEC * 1000 + 5000); }   // 중간에 빠져나가도 프로세스를 남기지 않는다
    };

    std::string Unlocks(const char* result) { return std::string("mmo_inv_discard_unlocks_total{result=\"") + result + "\"}"; }
}

int main()
{
    Sandbox sb("item_discard");
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevAdmin", 1);   // 6 /die
    std::string items = sb.ReadTable("ItemTable.csv");
    const size_t at = items.find(HIDE_ROW);
    const bool swapped = at != std::string::npos && items.find(HIDE_ROW, at + 1) == std::string::npos &&
                         sb.ReplaceTable("ItemTable.csv", items.replace(at, HIDE_ROW.size(), HIDE_ROW_NO_TRADE));
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty() && swapped, "격리 폴더 준비 (개발용 입장 · 운영자 켬 · 사본 표의 뱀 가죽을 거래 불가로)");

    Db db;
    const int64_t idA = TestCharacterId(TEST_NO, 1);
    const int64_t idB = TestCharacterId(TEST_NO, 2);
    const int64_t idC = TestCharacterId(TEST_NO, 3);
    const int64_t idD = TestCharacterId(TEST_NO, 4);
    g_a = std::to_string(idA);
    g_b = std::to_string(idB);
    g_c = std::to_string(idC);
    g_d = std::to_string(idD);
    const int64_t idE = TestCharacterId(TEST_NO, 5);   // 9 — 존을 다시 띄운 뒤라 C · D 와 같은 자리여도 땅이 비어 있다
    const int64_t idF = TestCharacterId(TEST_NO, 6);
    g_e = std::to_string(idE);
    g_f = std::to_string(idF);
    const std::string all = g_a + "," + g_b + "," + g_c + "," + g_d + "," + g_e + "," + g_f;
    std::string err;
    const bool seeded = db.Exec(GAME_DB,
        "DELETE FROM inventory WHERE character_id IN (" + all + ");\n"
        "DELETE FROM characters WHERE character_id IN (" + all + ");\n"
        "INSERT INTO characters (character_id, x, y, map_id, level, exp, job, money) VALUES "
        "(" + g_a + ",30,30,1,1,0,1,0),(" + g_b + ",31,30,1,1,0,1,0),(" + g_c + ",30,36,1,1,0,1,0),(" + g_d + ",31,36,1,1,0,1,0),"
        "(" + g_e + ",30,36,1,1,0,1,0),(" + g_f + ",31,36,1,1,0,1,0);\n"
        "INSERT INTO inventory (character_id, slot, item_id, count) VALUES "
        "(" + g_a + "," + S(SLOT_A) + "," + S(POTION) + "," + S(A_POTIONS) + "),"
        "(" + g_a + "," + S(SLOT_B) + "," + S(POTION) + "," + S(B_POTIONS) + "),"
        "(" + g_a + "," + S(SLOT_HIDE) + "," + S(HIDE) + "," + S(HIDES) + "),"
        "(" + g_a + "," + S(SLOT_WORN) + "," + S(DAGGER) + ",1),"
        "(" + g_c + "," + S(SLOT_A) + "," + S(POTION) + "," + S(C_POTIONS) + "),"
        "(" + g_e + "," + S(SLOT_A) + "," + S(POTION) + "," + S(C_POTIONS) + ");\n",
        &err);
    Check(seeded, "시험 캐릭터 여섯 심기 — A (30,30) 금창약 10 · 5 · 뱀 가죽 5 · 착용 단검 / B (31,30) 빈 가방 / C · E (30,36) 금창약 5 / D · F (31,36) 빈 가방 " + err);

    ServerSet set(sb);
    const int port = sb.P().zone;
    const int mon = sb.P().zoneMon;
    if (!seeded || !swapped || !set.Start(ZONE, mon, 30000))
    {
        Check(false, "존 서버 기동");
        return Fail(sb, set);
    }

    const double discarded0 = set.Metric(mon, "mmo_inv_items_discarded_total", 0);
    const double dropped0 = set.Metric(mon, "mmo_ground_items_dropped_total", 0);
    const double ground0 = set.Metric(mon, "mmo_ground_items", 0);   // 지금 땅에 있는 수(게이지) — 7 에서 놓인 셋 − 주운 하나
    const char* REASONS[] = { "dead", "bad_slot", "in_trade", "not_droppable", "bad_count" };   // DiscardFail 순서
    double rejected0[5] = {};
    for (int i = 0; i < 5; ++i)
        rejected0[i] = set.Metric(mon, Rejects(REASONS[i]), 0);

    {
        Bot b, a;
        const auto inB = Enter(b, port, idB);
        const auto inA = Enter(a, port, idA);
        Check(inA && inB, "A · B 입장");
        if (!inA || !inB)
            return Fail(sb, set);
        Check(inA->slotA == A_POTIONS && inA->slotB == B_POTIONS && inA->hide == HIDES && inA->worn == 1,
              "입장 때 A 칸 " + S(inA->slotA) + " · " + S(inA->slotB) + " · 뱀 가죽 " + S(inA->hide) + " · 착용 " + S(inA->worn) + " (DB 에 심은 값)");
        Idle(a, 300);
        Idle(b, 300);
        a.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 0);
        b.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 0);

        // ── 1 버리기 ──
        Discard(a, SLOT_A, 3, POTION);
        const auto s1 = a.WaitFor<MSG_S2C_INVENTORY_SLOT>(WAIT_MS, [](const MSG_S2C_INVENTORY_SLOT& m) { return m.slot == SLOT_A; });
        Check(s1 && s1->itemId == POTION && s1->count == A_POTIONS - 3, "1 3개 버림 → A 칸 " + S(s1 ? s1->count : -1) + " (기대 7)");
        const auto gA = a.WaitFor<MSG_S2C_GROUND_ITEM_CREATE>(WAIT_MS);
        const auto gB = b.WaitFor<MSG_S2C_GROUND_ITEM_CREATE>(WAIT_MS);
        Check(gA && gA->itemId == POTION && gA->count == 3 && gA->reason == APPEAR_DROP,
              "1 A 가 땅 CREATE(DROP · 금창약 3) 를 봄 (개수 " + S(gA ? gA->count : -1) + " · 까닭 " + S(gA ? gA->reason : -1) + ")");
        Check(gB && gA && gB->groundId == gA->groundId && gB->count == 3, "1 옆의 B 도 같은 땅 아이템을 봄");
        Check(gA && std::fabs(gA->x - inA->me.x) < 0.5f && std::fabs(gA->y - inA->me.y) < 0.5f,
              "1 놓인 자리 = A 자리 (" + F(gA ? gA->x : -1) + "," + F(gA ? gA->y : -1) + " · A " + F(inA->me.x) + "," + F(inA->me.y) + ")");
        Idle(a, 200);
        Check(a.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 0).empty() && b.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 100).empty(),
              "1 땅 CREATE 는 한 장씩 (더 없음)");

        // ── 2 남이 줍기 — A 저장이 확정되기 전이면 NOT_OWNER(그 틈은 8 이 본다) · 풀릴 때까지 다시 ──
        int notOwner2 = 0;
        const PickResult picked = PickUntilUnlocked(b, POTION, WAIT_MS, notOwner2);
        Check(picked.count == 3, "2 B 가 주움 → B 칸 금창약 " + S(picked.count) + " (기대 3) · 다른 거절 " + S(picked.reason) +
                                 " · 그 전 NOT_OWNER " + S(notOwner2) + "번(0 도 된다 — A 저장이 먼저 확정됨)");
        const auto gone = a.WaitFor<MSG_S2C_GROUND_ITEM_DELETE>(WAIT_MS);
        Check(gone && gA && gone->groundId == gA->groundId && gone->reason == GONE_PICKED && gone->pickerId == inB->me.playerId,
              "2 A 가 DELETE(PICKED · 주운 사람 B) 를 봄");

        // ── 3 그 칸 전부 ──
        Discard(a, SLOT_A, A_POTIONS - 3, POTION);
        const auto s3 = a.WaitFor<MSG_S2C_INVENTORY_SLOT>(WAIT_MS, [](const MSG_S2C_INVENTORY_SLOT& m) { return m.slot == SLOT_A; });
        Check(s3 && s3->itemId == 0 && s3->count == 0, "3 남은 7 다 버림 → 칸 빔 (아이템 " + S(s3 ? s3->itemId : -1) + " · 개수 " + S(s3 ? s3->count : -1) + ")");
        const auto g3 = b.WaitFor<MSG_S2C_GROUND_ITEM_CREATE>(WAIT_MS);
        Check(g3 && g3->itemId == POTION && g3->count == A_POTIONS - 3, "3 땅 CREATE 금창약 " + S(g3 ? g3->count : -1) + " (기대 7)");
        Idle(a, 200);
        a.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 0);
        b.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 0);

        // ── 4 거절 — 아무것도 안 바뀐다 ──
        struct Case { uint16_t slot; int32_t count; int32_t itemId; int want; const char* what; };
        const Case cases[] = {
            { SLOT_A,    1,              POTION, BAD_SLOT,      "빈 칸" },
            { SLOT_OUT,  1,              POTION, BAD_SLOT,      "범위 밖 칸 99" },
            { SLOT_WORN, 1,              DAGGER, BAD_SLOT,      "착용 칸 900" },
            { SLOT_B,    0,              POTION, BAD_COUNT,     "개수 0" },
            { SLOT_B,    -1,             POTION, BAD_COUNT,     "개수 −1" },
            { SLOT_B,    B_POTIONS + 1,  POTION, BAD_COUNT,     "개수가 칸보다 많음" },
            { SLOT_HIDE, 1,              HIDE,   NOT_DROPPABLE, "거래 불가 아이템" },
        };
        for (const auto& c : cases)
        {
            Discard(a, c.slot, c.count, c.itemId);
            const Reject r = Rejected(a, b);
            Check(r.reason == c.want && r.slot == c.slot && !r.changed,
                  std::string("4 ") + c.what + " → 사유 " + S(r.reason) + " (기대 " + S(c.want) + ") · 칸 " + S(r.slot) + " · 칸/땅 패킷 " + (r.changed ? "옴" : "없음"));
        }

        // ── 4b 짧은 요청 — 서버가 처리기에 안 넘기고 버린다 ──
        {
            const double errors0 = set.MetricSum(mon, "mmo_packet_errors_total");
            MSG_C2S_ITEM_DISCARD m{};
            m.slot = SLOT_B;
            m.count = 1;
            m.itemId = POTION;
            a.SendShort(m);
            const bool quiet = a.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, QUIET_MS).empty() & a.Collect(MSG_S2C_ITEM_DISCARD_FAIL::TYPE, 0).empty() &
                               a.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 0).empty() & b.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 100).empty();
            const double errors = set.MetricSum(mon, "mmo_packet_errors_total");
            Check(quiet && errors0 >= 0 && errors == errors0 + 1,
                  std::string("4b 1바이트 짧은 요청 → 답 · 칸 · 땅 패킷 ") + (quiet ? "없음" : "옴") + " · 존 오류 수 " + S(static_cast<int64_t>(errors0)) +
                  " → " + S(static_cast<int64_t>(errors)) + " (기대 +1)");
        }

        // 거래창에 올린 칸 — A 가 B 에게 거래를 열고 둘째 칸 1개를 올린 뒤 버리기
        MSG_C2S_TRADE_REQUEST req{};
        req.targetId = inB->me.playerId;
        a.Send(req);
        bool opened = false;
        if (const auto ask = b.WaitFor<MSG_S2C_TRADE_ASK>(WAIT_MS))
        {
            MSG_C2S_TRADE_ANSWER ans{};
            ans.requestId = ask->requestId;
            ans.accept = 1;
            b.Send(ans);
            opened = a.WaitFor<MSG_S2C_TRADE_STATE>(WAIT_MS).has_value();
        }
        MSG_C2S_TRADE_OFFER offer{};
        offer.slot = SLOT_B;
        offer.count = 1;
        offer.itemId = POTION;
        a.Send(offer);
        const bool offered = a.WaitFor<MSG_S2C_TRADE_STATE>(WAIT_MS, [](const MSG_S2C_TRADE_STATE& m) { return m.mine.count == 1; }).has_value();
        Check(opened && offered, "4 거래창 열고 둘째 칸 1개 올림");
        a.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, 300);   // 올리기가 칸 패킷을 낸다면 여기서 비운다 — 아래 거절 판정과 섞이지 않게
        Discard(a, SLOT_B, 1, POTION);
        const Reject rt = Rejected(a, b);
        Check(rt.reason == IN_TRADE && rt.slot == SLOT_B && !rt.changed,
              "4 거래창에 올린 칸 → 사유 " + S(rt.reason) + " (기대 " + S(IN_TRADE) + ") · 칸 " + S(rt.slot) + " · 칸/땅 패킷 " + (rt.changed ? "옴" : "없음"));
        a.Send(MSG_C2S_TRADE_CANCEL{});
        Check(a.WaitFor<MSG_S2C_TRADE_END>(WAIT_MS).has_value(), "4 거래 그만둠");
        Idle(a, 200);

        // ── 5 복사 없음 — 그만둔 뒤(잠금 풀림) 둘째 칸에서 딱 1 버리고 곧바로 끊는다 ──
        //   1 = 개수 아래 끝(웹 오른쪽 클릭의 기본값). 1 · 3 에서 「3개」 · 「칸 전부」는 이미 본다 — 일부러 틀리기에서 `count < 1` → `<= 1` 을 못 잡아 더함
        a.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, 0);
        Discard(a, SLOT_B, 1, POTION);
        const auto s5 = a.WaitFor<MSG_S2C_INVENTORY_SLOT>(WAIT_MS, [](const MSG_S2C_INVENTORY_SLOT& m) { return m.slot == SLOT_B; });
        Check(s5 && s5->count == B_POTIONS - 1, "5 거래를 그만둔 뒤 1 버림 → 칸 " + S(s5 ? s5->count : -1) + " (기대 4 · 잠금 풀림)");
        Check(a.SizeMismatch() == 0 && b.SizeMismatch() == 0, "크기가 어긋난 패킷 0 " + a.MismatchNote() + b.MismatchNote());
        a.Close();
        b.Close();
    }

    Check(WaitDb([&] { return set.MetricSum(mon, "mmo_db_save_pending_leave") == 0; }, DB_WAIT_MS), "5 나간 뒤 남은 저장 0");
    Check(WaitDb([&] { return DbItem(db, g_a, POTION) == B_POTIONS - 1 && DbSlot(db, g_a, SLOT_B) == B_POTIONS - 1; }, DB_WAIT_MS),
          "5 DB A 금창약 " + S(DbItem(db, g_a, POTION)) + " · 둘째 칸 " + S(DbSlot(db, g_a, SLOT_B)) + " (기대 4 · 4 — 버린 11 은 가방에 없다)");
    Check(DbItem(db, g_a, HIDE) == HIDES && DbItem(db, g_a, DAGGER) == 1 && DbItem(db, g_b, POTION) == 3,
          "5 DB 거절된 것 그대로(뱀 가죽 " + S(DbItem(db, g_a, HIDE)) + " · 단검 " + S(DbItem(db, g_a, DAGGER)) + ") · B 가 주운 금창약 " + S(DbItem(db, g_b, POTION)));

    {
        Bot a2;
        const auto in2 = Enter(a2, port, idA);
        Check(in2 && in2->slotA == 0 && in2->slotB == B_POTIONS - 1 && in2->hide == HIDES && in2->worn == 1,
              "5 다시 입장 — 칸 " + S(in2 ? in2->slotA : -1) + " · " + S(in2 ? in2->slotB : -1) + " (기대 0 · 4) · 뱀 가죽 · 단검 그대로");

        // ── 6 쓰러짐 ──
        const bool admin = a2.BecomeAdmin(WAIT_MS);
        a2.Chat(u"/die");
        Idle(a2, 500);
        a2.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, 0);
        a2.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 0);   // 다시 들어올 때 본 땅 아이템(1~5 가 남긴 것)
        Discard(a2, SLOT_B, 1, POTION);
        int deadReason = -1, deadSlot = -1;
        if (const auto f = a2.WaitFor<MSG_S2C_ITEM_DISCARD_FAIL>(WAIT_MS))
        {
            deadReason = f->reason;
            deadSlot = f->slot;
        }
        const bool changed = !a2.Collect(MSG_S2C_INVENTORY_SLOT::TYPE, QUIET_MS).empty() | !a2.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 0).empty();
        Check(admin && deadReason == DEAD && deadSlot == SLOT_B && !changed,
              "6 쓰러진 뒤 버리기 → 사유 " + S(deadReason) + " (기대 " + S(DEAD) + ") · 칸 " + S(deadSlot) + " (기대 " + S(SLOT_B) + ") · 칸/땅 패킷 " + (changed ? "옴" : "없음"));
        Check(a2.SizeMismatch() == 0, "크기가 어긋난 패킷 0 " + a2.MismatchNote());
    }

    // ── 7 지표 대조 ──
    const int wantRejected[5] = { 1, 3, 1, 1, 3 };   // dead · bad_slot · in_trade · not_droppable · bad_count
    Check(WaitDb([&] { return set.Metric(mon, "mmo_inv_items_discarded_total", 0) - discarded0 == 3 + 7 + 1; }, DB_WAIT_MS),
          "7 버린 개수 지표 +" + S(static_cast<int64_t>(set.Metric(mon, "mmo_inv_items_discarded_total", 0) - discarded0)) + " (기대 11)");
    Check(set.Metric(mon, "mmo_ground_items_dropped_total", 0) - dropped0 == 3,
          "7 땅에 놓인 수 +" + S(static_cast<int64_t>(set.Metric(mon, "mmo_ground_items_dropped_total", 0) - dropped0)) + " (기대 3 — 성공한 버리기 셋)");
    // 게이지 — 일부러 틀리기(12-11)에서 버리기의 게이지 +1 을 +2 로 바꿔도 아무 칸이 안 걸려 더함. 60초 사라짐 전이다(여기까지 몇 초)
    Check(set.Metric(mon, "mmo_ground_items", 0) - ground0 == 3 - 1,
          "7 지금 땅에 있는 수 +" + S(static_cast<int64_t>(set.Metric(mon, "mmo_ground_items", 0) - ground0)) + " (기대 2 — 놓인 셋 − B 가 주운 하나)");
    for (int i = 0; i < 5; ++i)
    {
        const double d = set.Metric(mon, Rejects(REASONS[i]), 0) - rejected0[i];
        Check(d == wantRejected[i], std::string("7 거절 지표 ") + REASONS[i] + " +" + S(static_cast<int64_t>(d)) + " (기대 " + S(wantRejected[i]) + ")");
    }

    // ── 8 저장 순서 — 버린 사람(C)의 저장이 DB 에 확정되기 전에는 남(D)이 못 줍는다 ──
    {
        const double locks0 = set.Metric(mon, "mmo_inv_discard_locks_total", 0);
        const double released0 = set.Metric(mon, Unlocks("released"), 0);
        const double gone0 = set.Metric(mon, Unlocks("gone"), 0);
        Bot c, d;
        const auto inD = Enter(d, port, idD);
        const auto inC = Enter(c, port, idC);
        Check(inC && inD && inC->slotA == C_POTIONS, "8 C · D 입장 — C 칸 " + S(inC ? inC->slotA : -1) + " (기대 " + S(C_POTIONS) + ")");
        if (!inC || !inD)
            return Fail(sb, set);
        Idle(c, 300);
        Idle(d, 300);
        c.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 0);
        d.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 0);

        // C 행을 다른 DB 연결이 LOCK_SEC 동안 쥔다 — C 의 저장 묶음은 첫 문장(그 행 FOR UPDATE)에서 기다린다. 게임 루프는 안 멈춘다
        const ULONGLONG tLock = ::GetTickCount64();
        LockHolder holder;
        const bool started = holder.Start(db, g_c, LOCK_SEC);
        const bool held = started && WaitDb([&] { return DbInt(db, HELD_SQL) == 1; }, 3000);
        Check(held, "8 C 행 잠금 잡음 (다른 DB 연결 · " + S(LOCK_SEC) + "초) · " + S(static_cast<int64_t>(::GetTickCount64() - tLock)) + "ms");

        // R1 — C 가 1 버린다. C 저장은 붙잡혀 있다. D 가 주우면 확정 전에 C(DB) · D 둘 다 갖는 틈이다
        Discard(c, SLOT_A, 1, POTION);
        const auto r1s = c.WaitFor<MSG_S2C_INVENTORY_SLOT>(WAIT_MS, [](const MSG_S2C_INVENTORY_SLOT& m) { return m.slot == SLOT_A; });
        const auto r1g = d.WaitFor<MSG_S2C_GROUND_ITEM_CREATE>(WAIT_MS);
        Idle(d, 300);   // 저장이 안 붙잡혔다면 이 사이(왕복 수십 ms)에 확정돼 풀린다 — 그래도 NOT_OWNER 면 잠금이 저장 확정을 기다린 것
        const PickResult r1 = PickOnce(d, POTION);
        // 붙잡혔다는 증거 — 잠금이 아직 있고 DB 의 C 는 버리기 전 그대로(5). 둘 중 하나라도 아니면 이 판의 R1 은 저장 순서를 못 본 것
        const int64_t stillHeld = DbInt(db, HELD_SQL);
        const int64_t dbC = DbItem(db, g_c, POTION);
        const double inflight = set.MetricSum(mon, "mmo_db_save_inflight", -1);
        Check(r1s && r1s->count == C_POTIONS - 1 && r1g && stillHeld == 1 && dbC == C_POTIONS && r1.reason == PICK_NOT_OWNER && r1.count == -1,
              "8 R1 C 저장이 붙잡힌 동안 D 줍기 → 사유 " + S(r1.reason) + " (기대 NOT_OWNER " + S(PICK_NOT_OWNER) + ") · D 칸 " + S(r1.count) +
              " (기대 -1) · C 칸 " + S(r1s ? r1s->count : -1) + " · 땅 CREATE " + (r1g ? "봄" : "없음") + " · 붙잡힘 증거: 잠금 " + S(stillHeld) +
              " (기대 1) · DB C " + S(dbC) + " (기대 " + S(C_POTIONS) + ") · 비행 중 저장 " + S(static_cast<int64_t>(inflight)) + " · 잠금 뒤 " +
              S(static_cast<int64_t>(::GetTickCount64() - tLock)) + "ms");

        // R2 — 1 더 버리고 C 본인이 줍는다. 버린 사람은 언제든 다시 줍는다(그 아이템은 C 의 DB 에도 아직 있다)
        Discard(c, SLOT_A, 1, POTION);
        const auto r2s = c.WaitFor<MSG_S2C_INVENTORY_SLOT>(WAIT_MS, [](const MSG_S2C_INVENTORY_SLOT& m) { return m.slot == SLOT_A; });
        c.WaitFor<MSG_S2C_GROUND_ITEM_CREATE>(WAIT_MS);
        const PickResult r2 = PickOnce(c, POTION);
        Check(r2s && r2s->count == C_POTIONS - 2 && r2.count == C_POTIONS - 1,
              "8 R2 붙잡힌 동안 C 본인 줍기 → C 칸 " + S(r2s ? r2s->count : -1) + " → " + S(r2.count) + " (기대 3 → 4) · 거절 " + S(r2.reason));

        // R3 — 잠금이 풀리면 C 저장이 확정되고 남은 하나가 풀린다
        Check(holder.Join(LOCK_SEC * 1000 + 5000), "8 잠금 연결이 끝남 (끝 코드 0)");
        int notOwner3 = 0;
        const PickResult r3 = PickUntilUnlocked(d, POTION, WAIT_MS, notOwner3);
        Check(r3.count == 1, "8 R3 잠금이 풀린 뒤 D 줍기 → D 칸 " + S(r3.count) + " (기대 1) · 다른 거절 " + S(r3.reason) + " · 그 전 NOT_OWNER " + S(notOwner3) + "번");
        const double dl = set.Metric(mon, "mmo_inv_discard_locks_total", 0) - locks0;
        const double dr = set.Metric(mon, Unlocks("released"), 0) - released0;
        const double dg = set.Metric(mon, Unlocks("gone"), 0) - gone0;
        Check(dl == 2 && dr == 1 && dg == 1, "8 잠금 지표 — 건 것 +" + S(static_cast<int64_t>(dl)) + " · 풀림 +" + S(static_cast<int64_t>(dr)) +
                                           " · 풀 때 이미 없음 +" + S(static_cast<int64_t>(dg)) + " (기대 2 · 1 · 1 — 하나는 C 가 도로 주웠다)");

        // R5 — 저장 묶음이 둘일 때 첫 회신은 첫 묶음이 실은 것만 푼다. 첫 회신에 전부 풀면 둘째 것은 C 의 DB 에도 남은 채 남이 줍는다(복사)
        //   순서를 만드는 법: 연결 1 이 C 행을 쥐고 → C 의 첫 묶음이 그 뒤에 줄 서고 → 연결 2 가 또 그 뒤에 줄 선다(행 잠금은 온 순서대로 준다).
        //   연결 1 이 놓으면 첫 묶음이 확정되고 곧바로 연결 2 가 쥐므로 둘째 묶음은 반드시 붙잡힌다 — 때를 맞출 틈이 없다
        {
            const double lock5 = set.Metric(mon, "mmo_inv_discard_locks_total", 0);
            const double rel5 = set.Metric(mon, Unlocks("released"), 0);
            LockHolder first, second;
            const bool held1 = first.Start(db, g_c, R5_LOCK_SEC) && WaitDb([&] { return DbInt(db, HELD_SQL) == 1; }, 3000);
            Discard(c, SLOT_A, 1, POTION);
            const auto s1 = c.WaitFor<MSG_S2C_INVENTORY_SLOT>(WAIT_MS, [](const MSG_S2C_INVENTORY_SLOT& m) { return m.slot == SLOT_A; });
            const bool queued1 = WaitDb([&] { return DbInt(db, QUEUED_SQL) == 1; }, 2000);   // 첫 묶음이 이미 떠났다 — 다음 버리기는 둘째 묶음이 싣는다
            Discard(c, SLOT_A, 2, POTION);
            const auto s2 = c.WaitFor<MSG_S2C_INVENTORY_SLOT>(WAIT_MS, [](const MSG_S2C_INVENTORY_SLOT& m) { return m.slot == SLOT_A; });
            const bool queued2 = second.Start(db, g_c, R5_LOCK_SEC) && WaitDb([&] { return DbInt(db, QUEUED_SQL) == 2; }, 2000);
            const int64_t heldStill = DbInt(db, HELD_SQL);
            Check(held1 && queued1 && queued2 && heldStill == 1 && s1 && s1->count == 3 && s2 && s2->count == 1,
                  "8 R5 전제 — 연결 1 이 쥠 " + S(heldStill) + " · 그 뒤에 첫 묶음 " + (queued1 ? "섬" : "안 섬") + " · 연결 2 " + (queued2 ? "섬" : "안 섬") +
                  " · C 칸 " + S(s1 ? s1->count : -1) + " → " + S(s2 ? s2->count : -1) + " (기대 1 · 섬 · 섬 · 3 → 1)");

            const bool released1 = first.Join(R5_LOCK_SEC * 1000 + 5000) && WaitDb([&] { return DbInt(db, HELD_SQL) == 1; }, 2000);
            int wait5 = 0;
            const PickResult p1 = PickUntilUnlocked(d, POTION, 2000, wait5);
            const PickResult p2 = PickOnce(d, POTION);
            const int64_t held2 = DbInt(db, HELD_SQL);
            const int64_t dbC5 = DbItem(db, g_c, POTION);
            Check(released1 && p1.count == 2 && p2.reason == PICK_NOT_OWNER && p2.count == -1 && held2 == 1 && dbC5 == 3,
                  "8 R5 첫 회신 뒤 — D 가 첫 것을 주움 칸 " + S(p1.count) + " (기대 2) · 둘째 것은 사유 " + S(p2.reason) + " 칸 " + S(p2.count) + " (기대 NOT_OWNER " +
                  S(PICK_NOT_OWNER) + " · -1) · 붙잡힘 증거: 잠금 " + S(held2) + " (기대 1) · DB C " + S(dbC5) + " (기대 3 — 첫 묶음만 확정)");

            const bool released2 = second.Join(R5_LOCK_SEC * 1000 + 5000);
            const PickResult p3 = PickUntilUnlocked(d, POTION, WAIT_MS, wait5);
            const double dl5 = set.Metric(mon, "mmo_inv_discard_locks_total", 0) - lock5;
            const double dr5 = set.Metric(mon, Unlocks("released"), 0) - rel5;
            Check(released2 && p3.count == 4 && dl5 == 2 && dr5 == 2,
                  "8 R5 둘째 회신 뒤 — D 가 둘째 것(2)을 주움 칸 " + S(p3.count) + " (기대 4) · 건 것 +" + S(static_cast<int64_t>(dl5)) + " · 풀림 +" +
                  S(static_cast<int64_t>(dr5)) + " (기대 2 · 2)");
        }
        Check(c.SizeMismatch() == 0 && d.SizeMismatch() == 0, "8 크기가 어긋난 패킷 0 " + c.MismatchNote() + d.MismatchNote());
        c.Close();
        d.Close();
    }
    Check(WaitDb([&] { return set.MetricSum(mon, "mmo_db_save_pending_leave") == 0 && DbItem(db, g_c, POTION) == C_POTIONS - 4 &&
                              DbItem(db, g_d, POTION) == 4; }, DB_WAIT_MS),
          "8 나간 뒤 DB C 금창약 " + S(DbItem(db, g_c, POTION)) + " · D " + S(DbItem(db, g_d, POTION)) + " (기대 1 · 4 — 넷은 땅에서 D 로 옮겨 갔다)");

    Check(set.MetricSum(mon, "mmo_db_failed_total") == 0, "DB 저장 실패 0");
    Check(set.Alive(ZONE), "1~8 동안 서버가 살아 있음");

    // ── 9 복사 재현(R4) — 버린 사람(E)의 저장이 붙잡힌 채 남(F)이 줍고, F 저장이 먼저 확정된 뒤 존이 죽으면 둘 다 갖는가 ──
    //   존을 DB 일꾼 둘로 다시 띄운다 — 저장 묶음은 캐릭터 번호 % 일꾼 수로 일꾼을 고르고(DBWorker.h) E · F 는 번호가 이웃이라 다른 일꾼이다.
    //   일꾼 하나면 F 저장이 붙잡힌 E 저장 뒤에 줄 서서 「F 가 먼저 확정」을 못 만든다. 일꾼 하나에서도 E 의 앞 묶음이 비행 중이면
    //   E 의 다음 묶음이 그 회신 뒤로 밀려 F 가 먼저 확정될 수 있지만, 그 틈은 DB 왕복 한 번이라 시험으로 붙잡지 못한다 — 순서만 일꾼 둘로 만든다
    {
        Check(idE % 2 != idF % 2, "9 E · F 가 다른 DB 일꾼 (번호 % 2 = " + S(idE % 2) + " · " + S(idF % 2) + ")");
        Check(set.Kill(ZONE), "9 존 끔 — DB 일꾼 둘로 다시 띄우려고 (앞 칸 저장은 위에서 DB 로 확인함)");
        if (!sb.Ini("MMOServerConfig.ini", "DB", "Workers", 2) || !set.Start(ZONE, mon, 30000))
        {
            Check(false, "9 존 다시 띄움 (DB 일꾼 2)");
            return Fail(sb, set);
        }
        Bot e, f;
        const auto inF = Enter(f, port, idF);
        const auto inE = Enter(e, port, idE);
        Check(inE && inF && inE->slotA == C_POTIONS, "9 E · F 입장 — E 칸 " + S(inE ? inE->slotA : -1) + " (기대 " + S(C_POTIONS) + ")");
        if (!inE || !inF)
            return Fail(sb, set);
        Idle(e, 300);
        Idle(f, 300);
        e.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 0);
        f.Collect(MSG_S2C_GROUND_ITEM_CREATE::TYPE, 0);

        LockHolder holder;
        const bool held = holder.Start(db, g_e, LOCK_SEC) && WaitDb([&] { return DbInt(db, HELD_SQL) == 1; }, 3000);
        Check(held, "9 E 행 잠금 잡음 (다른 DB 연결 · " + S(LOCK_SEC) + "초)");

        Discard(e, SLOT_A, 1, POTION);
        const auto s9 = e.WaitFor<MSG_S2C_INVENTORY_SLOT>(WAIT_MS, [](const MSG_S2C_INVENTORY_SLOT& m) { return m.slot == SLOT_A; });
        const auto g9 = f.WaitFor<MSG_S2C_GROUND_ITEM_CREATE>(WAIT_MS);
        Idle(f, 300);
        const PickResult r4 = PickOnce(f, POTION);
        // 주웠다면 F 저장이 DB 에 확정될 때까지 기다린다(F 의 일꾼은 안 붙잡혔다). 못 주웠으면 DB F 는 0 그대로라 1초만 본다(잠금 5초 안)
        const bool fSaved = WaitDb([&] { return DbItem(db, g_f, POTION) == 1; }, r4.count == 1 ? DB_WAIT_MS : 1000);
        const int64_t stillHeld = DbInt(db, HELD_SQL);
        const int64_t dbE = DbItem(db, g_e, POTION);
        const int64_t dbF = DbItem(db, g_f, POTION);
        const bool alive = set.Alive(ZONE);   // 이미 죽어 있었으면 아래 강제 종료는 아무것도 안 본 것
        Check(s9 && s9->count == C_POTIONS - 1 && g9 && stillHeld == 1 && dbE == C_POTIONS && r4.reason == PICK_NOT_OWNER && r4.count == -1 && dbF == 0 && alive,
              "9 죽이기 전 — E 칸 " + S(s9 ? s9->count : -1) + " (기대 4) · F 가 땅 CREATE " + (g9 ? "봄" : "못 봄") +
              " · F 줍기 사유 " + S(r4.reason) + " 칸 " + S(r4.count) + " (기대 NOT_OWNER " + S(PICK_NOT_OWNER) + " · -1) · 붙잡힘 증거: 잠금 " + S(stillHeld) +
              " (기대 1) · DB E " + S(dbE) + " · F " + S(dbF) + " (기대 " + S(C_POTIONS) + " · 0) · 존 " + (alive ? "살아 있음" : "죽어 있음"));
        Check(set.Kill(ZONE), std::string("9 존 강제 종료 — 그 직전 DB F 확정 ") + (fSaved ? "됨" : "안 됨"));
        Check(holder.Join(LOCK_SEC * 1000 + 5000), "9 잠금 연결이 끝남 (끝 코드 0)");
        // 죽은 존의 E 묶음은 잠금을 얻어도 COMMIT 을 못 보내 되감긴다 — 그 트랜잭션이 사라진 뒤에 DB 를 읽는다
        const bool settled = WaitDb([&] {
            return DbInt(db, "SELECT COUNT(*) FROM information_schema.innodb_trx WHERE trx_mysql_thread_id <> CONNECTION_ID();") == 0;
        }, 10000);
        const int64_t e9 = DbItem(db, g_e, POTION);
        const int64_t f9 = DbItem(db, g_f, POTION);
        Check(settled && e9 == C_POTIONS && f9 == 0,   // 합만 보면 읽기 실패(-1)나 엉뚱한 쪽으로 옮겨 간 것이 섞여도 맞을 수 있다
              "9 R4 복사 없음 — DB E " + S(e9) + " · F " + S(f9) + " (기대 " + S(C_POTIONS) +
              " · 0 — F 가 1 이면 버린 하나가 E(DB) · F 둘에 있다) · 남은 트랜잭션 " + (settled ? "0" : "있음"));
        Check(e.SizeMismatch() == 0 && f.SizeMismatch() == 0, "9 크기가 어긋난 패킷 0 " + e.MismatchNote() + f.MismatchNote());
    }

    const int rc = TestHelp::Finish("bot_item_discard");
    if (rc != 0)
    {
        std::printf("--- 존 로그 끝\n%s\n", Tail(set.Log(ZONE)).c_str());
        sb.Keep();
    }
    return rc;
}
