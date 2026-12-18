// 봇 테스트 — 1:1 결투 (주변 회귀 · 12-16 「1:1 결투 — 설계」 10절 시험 목록 T1~T13 · 차례 9-4 S0~S16)
//   신청 → 수락이면 두 사람 사이 평타의 막타가 체력 1 에서 멈추고 결투가 끝난다(진 쪽은 죽음 처리를 안 탄다 — 경험치 · 아이템 · 자리 그대로).
//   맵을 떠나거나 끊기거나 쓰러지면 끝난다. 끼어든 사람 · 몬스터와의 전투, 결투 밖 대인전, 파티 거르기는 지금 규칙 그대로
//   서버 둘 = 월드(T10 의 파티) · 존(개발용 입장 · 운영자 켬). 여덟 명 모두 도적(사거리 5 · 고른 대상만 맞힘)을 맵 1 사냥터의 몬스터 구역 틈에 심는다
//   칸 머리의 [T번호] = 설계 시험 목록 번호. 앞 칸이 실패해도 번호 칸은 건너뛰지 않고 그대로 판정해 [FAIL] 로 찍는다.
//     도중에 멈춰도(서버 기동 실패) 끝에서 아직 안 찍힌 번호 칸을 모두 「못 봄」 [FAIL] 로 찍는다(아래 CELLS)
//   구현 전 서버: 1170 · 1171 처리기가 없어 요청이 등록 안 된 번호로 버려진다(mmo_packet_errors_total 만 오름) — 결투 패킷이 하나도 안 온다.
//     결투가 안 열리니 A 의 여섯째 평타가 B 를 죽인다(남은 체력 0 → S2C_DEATH) → 「[T1] 결투에서 진 B 가 죽지 않음」 이 [FAIL]. 시간에 안 기댄다
//
//   구현 단계가 알 것 — 설계와 다르게 한 것 · 12-16 돌려보냄 메모:
//     ① 패킷 번호 1170~1176 (설계의 1150~1156 은 장비 강화 1150 · 1151, 친구 목록 1160~1164 가 먼저 썼다. 설계의 차례 그대로 +20)
//          1170 C2S_DUEL_REQUEST 8B · 1171 C2S_DUEL_ANSWER 9B · 1172 S2C_DUEL_ASK 42B · 1173 S2C_DUEL_ASK_END 9B ·
//          1174 S2C_DUEL_START 34B · 1175 S2C_DUEL_END 9B · 1176 S2C_DUEL_FAIL 5B
//        이 단계가 Shared/Protocol/Protocol.h 결투 절(번호 · DuelFail · DuelEnd · 구조체 일곱 · 단언 아홉)과 WireSize.h · WireReasons.h 줄을 넣었다(설계 9-2).
//        구현 단계는 이 정의를 고치지 않고 쓴다. 웹 시험 스크립트가 숫자로 박는 번호도 1170 · 1171 (설계 11절의 1150 · 1151 자리)
//     ② 캐릭터 번호 대역 23 (900,000,023,001~008). 웹 시험 bot_web_duel(설계 11절 · 구현 단계 몫)의 대역은 24 — 설계가 고른 15 · 16 은 다른 시험이 쓴다
//     ③ QA 결투꾼(설계 12절)의 자리는 더미 번호 끝자리 3 (N = 10 일 때 i % N == 3). 설계의 「i % N == N × 3 / 4」(끝자리 7)는 강화꾼이 쓴다.
//        지금 차 있는 끝자리 = 0 창고 · 5 버리기 · 2 정리 · 9 포털 · 8 배후 · 7 강화 · 6 친구(%50 == 37 은 사냥) · 비어 있는 것 1 · 3 · 4 중 3.
//        DUEL_SPOTS 15곳은 설계 때 창고 · 버리기 · 정리꾼 자리만 피해 골랐다 — 그 뒤 생긴 포털 · 배후 · 강화 · 친구꾼 자리와의 9칸 거리를 다시 잴 것
//     ④ 친구 목록이 생긴 뒤 이름 있는(소유 행이 있는) 캐릭터는 입장 때 S2C_FRIEND_LIST(1162)를 한 장 받는다. 이 시험의 여덟은 개발용 입장(소유 행 없음)이고,
//        받은 패킷은 종류 번호로만 골라 세므로(WaitFor<결투 구조체> · Collect(결투 종류)) 친구 목록이 와도 결투 패킷으로 세지 않는다
//     ⑤ 귀 막힘 — 첫 결투 답(S1 A→0 의 S2C_DUEL_FAIL)이 3초 안에 안 오면 구현 전 서버로 보고, 뒤의 「와야 할 결투 패킷」 기다림을 300ms 로 줄인다
//        (시간 지남 12초 포함). 「안 와야 한다」를 지켜보는 창(바닥 뒤 4초 · 1.5초)과 결투 밖 패킷(DAMAGE · DEATH · 존 이동) 기다림은 안 줄인다.
//        구현된 서버는 첫 답이 바로 오니 귀 막힘이 안 켜진다 — 켜지면 그 줄이 출력에 찍힌다
//     ⑥ 설계에 없는 준비 칸(번호 없음): 격리 폴더 · 심기 · 기동 · 입장 · B 입장 값 · A/D 운영자 · 몬스터 부름 · 퇴장 반영 셋 · G 되살아남 반영 · 파티
//     ⑦ [T9] 거절 지표의 「거절 동안 requests · opened 그대로」 = 거절 묶음 넷(S1 · S3 · S4 · S14) 앞뒤로 읽은 두 지표 차이의 합 0(못 읽음 -1 이면 실패)
//     ⑧ [T5] END(LEFT, D) 의 D 번호는 맵을 옮기기 전 액터 번호로 본다(떠날 때 끝내는 것이라 그때의 번호)
//     ⑨ [T10] 파티는 H 가 I 를 부르고 I 가 수락한 뒤 H · I 둘 다 파티 정보(2명)를 받을 때까지 기다린다 — 존이 둘을 같은 파티로 안 뒤에 친다
//
//   기다림 — 다른 봇의 접속 · 로그아웃 · 죽음 · 되살아남(12-16 돌려보냄 메모: 알림 기다림이 실패해도 그냥 다음 걸음으로 가지 않는다):
//     결투 알림(END(LEFT) · END(DEAD))을 기다린 뒤, 그것과 따로 서버 지표로 그 일이 끝났는지 확인하고서야 다음 걸음을 보낸다.
//       끊김(E 두 번 · B 한 번) = 동접 게이지 mmo_players_ingame 이 남은 인원으로 내려오고(약 0.5초마다 갱신) 남은 퇴장 저장 mmo_db_save_pending_leave 0 — 상한 5초
//       되살아남(G · B) = mmo_respawns_total 이 하나 오름 — 상한 5초 (죽음 뒤 3초에 마을로 · Combat.h RESPAWN_DELAY_FRAMES)
//       퇴장 셋 · G 되살아남은 구현 전에도 있는 지표라 구현 전 판에서도 맞아야 한다 — 「준비 — … 반영」 칸. B 되살아남은 칸이 아니다(아래)
//     구현 전 판(12-16 · 출력 끝 「기다림 기록」 줄 · --repeat 3 세 판 모두 19/50 · 실패 31칸 같음 · 한 바퀴 53초 · 귀 막힘 켬):
//       E 퇴장 반영 4 · 4 · 4ms / E 두 번째 퇴장 반영 261 · 123 · 132ms / G 되살아남 반영 2,480 · 2,459 · 2,488ms / B 퇴장 반영 375 · 371 · 374ms
//       B 되살아남 반영은 세 판 다 5초 상한에서 못 맞음(5,052 · 5,072 · 5,078ms) — 구현 전에는 S5 에서 B 가 이미 죽어 마을(맵 0)로 갔고,
//       S14 의 A 는 맵 1 이라 B 를 못 쳐 B 가 안 죽는다(되살아남이 없는 것이 맞다). 그래서 이 기다림은 칸으로 두지 않고 [T3] 칸이 판정한다.
//       뒤 걸음(S15 H · I)은 B 와 무관하다. 구현된 서버에서는 S14 에 B 가 죽고 3초 뒤 되살아나 이 기다림이 맞아야 한다
//     그 밖의 긴 기다림(구현 전): 첫 결투 답 3초(귀 막힘 판정) · 바닥 뒤 4초 창 · S14 마을 5초 · S15 1.5초 창 · 평타 DAMAGE 1.5초(S14 · S15 각 한 번 헛돎)
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "Bot.h"
#include "Db.h"
#include "ServerSet.h"

using namespace BotTest;
using TestHelp::Check;

namespace
{
    constexpr int TEST_NO = 23;                    // 캐릭터 번호 대역 900,000,023,000 ~ (리포에서 안 쓰는 다음 번호 — 12-16 돌려보냄 메모. 설계가 고른 15 는 bot_kiln_cave_snake 가 쓴다)
    constexpr const char* GAME_DB = "gamedb_test";
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr const char* WORLD = "WorldServer.exe";

    // ── 기다림 ──
    constexpr int WAIT_MS = 5000;           // 입장 · 운영자 · 존 이동 같은 내 요청의 답
    constexpr int DUEL_WAIT_MS = 3000;      // 와야 할 결투 패킷(설계 9-2)
    constexpr int DEAF_MS = 300;            // 귀 막힘(머리 주석 ⑤)이면 와야 할 결투 패킷 기다림
    constexpr int EXPIRE_WAIT_MS = 12000;   // 신청 대기 10초(설계 3-2 ⑥) + 틱 여유 — 설계 S9
    constexpr int HIT_WAIT_MS = 1500;       // 평타 한 대의 DAMAGE · S2C_ATTACK
    constexpr int DEATH_WAIT_MS = 3000;     // 남은 0 뒤 S2C_DEATH
    constexpr int AFTER_FLOOR_MS = 4000;    // 바닥 뒤 「안 온다」 창 — 마지막 타격부터. 부활 3초보다 길게(설계 S6)
    constexpr int QUIET_MS = 1500;          // 그 밖의 「안 온다」 창(설계 S15)
    constexpr int TOWN_WAIT_MS = 5000;      // 죽은 뒤 마을로(설계 S14 — 죽음부터 셈)
    constexpr int SETTLE_MS = 300;          // 소켓에 와 있는 것을 다 읽어 들이는 짧은 받기
    constexpr int LEAVE_WAIT_MS = 5000;     // 퇴장 · 되살아남이 서버 지표에 반영(머리 주석 「기다림」)
    constexpr int DB_WAIT_MS = 5000;
    constexpr int PARTY_WAIT_MS = 2500;     // 파티 요청 · 정보(월드 경유 — RoomRewardTest 와 같은 값)
    constexpr int LINK_WAIT_MS = 10000;

    // ── 평타 ──
    constexpr int ATTACK_GAP_MS = 600;      // 서버 쿨타임 480ms(Combat.h)보다 길게 — 쿨타임 거절이 안 나게(설계 9-3)
    constexpr int MAX_SWINGS = 10;          // 바닥까지 최대 몇 대(설계 S5)

    // ── 표 값(원본 기준 — LevelTable.csv 도적 줄 · MonsterTable.csv) ──
    constexpr int JOB_THIEF = 2;
    constexpr int LV99 = 99;
    constexpr int64_t EXP_LV99 = 27095009;  // 누적 경험치(LevelTable.h)
    constexpr int32_t HP_LV1 = 680;         // 도적 1 최대 체력
    constexpr int32_t HIT_99_ON_1 = 119;    // 도적 99 공격 119 − 도적 1 방어 0
    constexpr int32_t HIT_1_ON_99 = 1;      // 도적 1 공격 11 − 도적 99 방어 19 → 최소 1
    constexpr int FLOOR_SWING = 6;          // 680 = 119 × 5 + 85 → 여섯째가 막타(지금 표)
    constexpr int32_t MONSTER = 111;        // 맵 1 뱀 — 시야 0(먼저 안 덤빔) · 체력 90
    // PickSummonPos는 가로·세로를 각각 뽑는다. 모서리도 포함하고 구역의 다른 뱀은 거른다.
    constexpr bool InSummonBox(float dx, float dy)
    {
        constexpr float LIMIT = 3.0f;   // CMonsterManager::SUMMON_RADIUS
        return -LIMIT <= dx && dx <= LIMIT && -LIMIT <= dy && dy <= LIMIT;
    }
    static_assert(InSummonBox(2.9f, -2.9f) && !InSummonBox(3.1f, 0) && !InSummonBox(0, -3.1f));

    constexpr int MAP_TOWN = 0, MAP_FIELD = 1;
    constexpr int32_t POTION = 1;           // 금창약
    constexpr uint16_t USE_FIRST_SLOT = 100;
    constexpr int64_t B_EXP = 50;
    constexpr int64_t B_MONEY = 500;
    constexpr int B_POTIONS = 5;
    constexpr uint32_t NO_SUCH_REQUEST = 12345;

    constexpr int FAIL_COUNT = static_cast<int>(DuelFail::COUNT);
    constexpr int END_COUNT = static_cast<int>(DuelEnd::COUNT);
    // 지표 이름표 값(설계 7절 — 소문자) · DuelFail · DuelEnd 차례
    const char* const FAIL_NAMES[] = { "no_target", "self", "dead", "target_dead", "self_busy", "target_busy", "no_request" };
    const char* const END_NAMES[] = { "defeated", "declined", "expired", "left", "dead" };
    static_assert(sizeof(FAIL_NAMES) / sizeof(FAIL_NAMES[0]) == static_cast<size_t>(FAIL_COUNT), "DuelFail 이 늘면 이름표도 같이");
    static_assert(sizeof(END_NAMES) / sizeof(END_NAMES[0]) == static_cast<size_t>(END_COUNT), "DuelEnd 가 늘면 이름표도 같이");
    // 지금 흐름에서 봇이 받아야 할 거절 수(설계 T9) — S1 A→0 · S4 C→몬스터 = no_target 2, 나머지 여섯 각 1
    constexpr int FLOW_FAILS[FAIL_COUNT] = { 2, 1, 1, 1, 1, 1, 1 };

    // ── 칸(설계 10절 문구 그대로) — 끝에서 안 찍힌 것을 「못 봄」으로 찍는다 ──
    const std::string T1_ALIVE = "[T1] 결투에서 진 B 가 죽지 않음 — 막타 피해 = 직전 남은 체력 − 1 (지금 표 84) · 남은 체력 1 · S2C_DEATH(B) 0장 · S2C_RESPAWN(B) 0장";
    const std::string T1_END = "[T1] 결투 끝 알림 — A · B 둘 다 S2C_DUEL_END(DEFEATED, 진 사람 B)";
    const std::string T1_STAY = "[T1] 4초 뒤에도 B 는 맵 1 그대로 — ZONE_INFO · ZONE_CHANGE_OK 0장 · A 가 받은 B 의 DELETE 0장";
    const std::string T1_METRIC = "[T1] 서버 지표 — mmo_deaths_total · mmo_respawns_total 기준값 그대로 · mmo_duel_ended_total{why=\"defeated\"} 1 · mmo_duel_floored_total 1";
    const std::string T2_PACKETS = "[T2] 결투 동안 B 에게 경험치 · 돈 · 가방 칸 패킷 0장";
    const std::string T2_DB = "[T2] DB — B 의 hp 1(0 아님) · map_id 1 · level 1 · exp 50 · money 500 · 금창약 5";
    const std::string T2_REENTER = "[T2] B 다시 입장 — 맵 1 · 체력 1/680 · 레벨 1 · 경험치 50 · 돈 500 · 금창약 5";
    const std::string T3_PLAIN = "[T3] 끝난 뒤 A→B 평타는 안 줄어듦 — 피해 119 · 남은 0 · S2C_DEATH(B)";
    const std::string T3_DEATH = "[T3] 보통 죽음 처리 — B 가 5초 안에 마을(맵 0)로 부활 · mmo_deaths_total · mmo_respawns_total 기준 + 2";
    const std::string T4_HITS = "[T4] 결투 밖 A 의 타격은 안 줄어듦 — G 에게 119 여섯 번 · 남은 0 · S2C_DEATH(G)";
    const std::string T4_END = "[T4] 쓰러지면 결투 끝 — C · G 둘 다 S2C_DUEL_END(DEAD, G) · mmo_duel_ended_total{why=\"dead\"} 1";
    const std::string T5_LEAVE = "[T5] 맵 이동 — D 에게 ZONE_CHANGE_OK · C · D 둘 다 S2C_DUEL_END(LEFT, D)";
    const std::string T5_NEXT = "[T5] 끝난 C 는 바로 새 결투 — C→E 신청이 거절 없이 ASK · START";
    const std::string T6_DROP = "[T6] 결투 중 끊김 — C 에게 S2C_DUEL_END(LEFT, E)";
    const std::string T6_ASKED = "[T6] 신청을 받은 채 끊김 — C 에게 S2C_DUEL_END(LEFT, E) · mmo_duel_pending_requests 0";
    const std::string T6_FRESH = "[T6] 다시 들어온 E 는 결투 상태 없음 — E→C 신청이 C 에게 ASK(신청자 = E 의 새 번호)";
    const std::string T7_ASK = "[T7] 신청 — B 에게 S2C_DUEL_ASK(신청자 A · 남은 9,000~10,000ms)";
    const std::string T7_ACCEPT = "[T7] 수락 — A · B 둘 다 S2C_DUEL_START(상대 번호 맞음)";
    const std::string T7_DECLINE = "[T7] 거절 — C 에게 S2C_DUEL_END(DECLINED, D) · START 0장";
    const std::string T7_EXPIRE = "[T7] 시간 지남 — 12초 안에 C 에게 END(EXPIRED) · D 에게 ASK_END(EXPIRED, 같은 신청 번호)";
    const std::string T8_BA = "[T8] B→A 두 대 들어감 — 피해 1 · 1(최소 피해)";
    const std::string T8_AB = "[T8] 바닥 전 A→B 다섯 대는 보통 피해 — 119 × 5";
    const std::string T9_NO_TARGET = "[T9] NO_TARGET — 번호 0 · 몬스터 번호";
    const std::string T9_SELF = "[T9] SELF — 나에게 신청";
    const std::string T9_NO_REQUEST = "[T9] NO_REQUEST — 없는 신청 번호에 답";
    const std::string T9_BUSY = "[T9] TARGET_BUSY · SELF_BUSY — 결투 중인 B 에게 · 결투 중인 A 가";
    const std::string T9_DEAD = "[T9] DEAD · TARGET_DEAD — 쓰러진 B 가 · 쓰러진 B 에게";
    const std::string T9_METRIC = "[T9] 거절 지표 — mmo_duel_fail_total 사유별 = 봇이 받은 S2C_DUEL_FAIL 수 (지금 흐름: no_target 2 · 나머지 여섯 각 1) · 거절 동안 requests · opened 그대로";
    const std::string T10_OUT = "[T10] 결투 밖 같은 파티 — H 의 평타가 I 에게 안 들어감(원거리 대상 0 · DAMAGE 0장)";
    const std::string T10_IN = "[T10] 결투 안 같은 파티 — 들어가고 바닥에서 END(DEFEATED, I) · S2C_DEATH(I) 0장";
    const std::string T11_MONSTER = "[T11] 결투 중인 A 가 부른 몬스터 111 을 때리면 보통대로 — 피해 119 · S2C_DEATH(몬스터)";
    const std::string T12_EQ = "[T12] 등식 — requests 9 = opened 5 + Σ requests_ended 4 + pending 0 · opened 5 = Σ ended 5 + active 0";
    const std::string T12_PAIRS = "[T12] floored = ended{defeated} (2) · ask_sent = requests (9) · start_sent = 2 × opened (10)";
    const std::string T12_HITS = "[T12] mmo_duel_hits_total = 결투 중 봇이 본 두 사람 사이 DAMAGE 수 (지금 흐름 14 = B→A 2 · A→B 6 · H→I 6)";
    const std::string T12_WHY = "[T12] 끝 사유별 — ended defeated 2 · left 2 · dead 1 · requests_ended declined 2 · expired 1 · left 1";
    // 12-16 구현 단계가 더한 칸 — 구현 변이에서 지표를 내보내는 사유 반복의 경계(< → <=)가 못 잡혀서(배열 밖 값을 이름표 하나 더 붙여 찍는다)
    const std::string T12_LABELS = "[T12] 사유별 지표 이름표 칸 수 — fail_total 7 · ended_total 5 · requests_ended_total 5 · 모두 사유 이름 그대로 · 남는 칸 0";
    const std::string T13_SIZE = "[T13] 크기가 어긋난 패킷 0 (봇 여덟 · 다시 들어온 봇 포함)";
    const std::string T13_ERRORS = "[T13] 서버가 버린 패킷 0 — mmo_packet_errors_total";
    const std::string T13_ALIVE = "[T13] 존 · 월드 서버가 끝까지 살아 있음 · mmo_db_failed_total 0";

    const std::vector<std::string> CELLS = {
        T1_ALIVE, T1_END, T1_STAY, T1_METRIC, T2_PACKETS, T2_DB, T2_REENTER, T3_PLAIN, T3_DEATH, T4_HITS, T4_END,
        T5_LEAVE, T5_NEXT, T6_DROP, T6_ASKED, T6_FRESH, T7_ASK, T7_ACCEPT, T7_DECLINE, T7_EXPIRE, T8_BA, T8_AB,
        T9_NO_TARGET, T9_SELF, T9_NO_REQUEST, T9_BUSY, T9_DEAD, T9_METRIC, T10_OUT, T10_IN, T11_MONSTER,
        T12_EQ, T12_PAIRS, T12_HITS, T12_WHY, T12_LABELS, T13_SIZE, T13_ERRORS, T13_ALIVE,
    };

    std::set<std::string> g_said;
    bool g_deaf = false;
    int g_failSeen[FAIL_COUNT] = {};

    std::string S(int64_t v) { return std::to_string(v); }
    std::string F(double v)
    {
        char b[32];
        std::snprintf(b, sizeof(b), "%.1f", v);
        return b;
    }
    int64_t NowMs()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }
    int Left(int64_t since, int ms)
    {
        const int64_t left = ms - (NowMs() - since);
        return left > 0 ? static_cast<int>(left) : 0;
    }
    int DuelMs(int ms = DUEL_WAIT_MS) { return g_deaf ? DEAF_MS : ms; }

    void Cell(const std::string& key, bool ok, const std::string& seen)
    {
        g_said.insert(key);
        Check(ok, key + " | 본 값: " + seen);
    }

    struct Person
    {
        const char* name;
        int n;
        int x, y;
        int level;
        int64_t exp;
        int64_t money;
        int potions;
        int64_t id = 0;
        Bot bot;
        int32_t actor = 0;
        float px = 0, py = 0;
        int64_t lastAttackMs = 0;

        Person(const char* nm, int nn, int xx, int yy, int lv, int64_t ex, int64_t mo, int po)
            : name(nm), n(nn), x(xx), y(yy), level(lv), exp(ex), money(mo), potions(po)
        {
        }
    };

    struct Entered
    {
        bool ok = false;
        int map = -1;
        int32_t hp = -1, maxHp = -1;
        int level = -1;
        int64_t exp = -1, money = -1;
        int potions = -1;
        std::string Text() const
        {
            return "맵 " + S(map) + " · 체력 " + S(hp) + "/" + S(maxHp) + " · 레벨 " + S(level) + " · 경험치 " + S(exp) +
                   " · 돈 " + S(money) + " · 금창약 " + S(potions);
        }
    };

    // 개발용 입장 — 내 캐릭터 · 존 정보 · 경험치 · 돈 · 가방을 다 받을 때까지(입장 묶음이 뒤 칸의 「0장」에 안 섞이게)
    Entered Enter(Person& p, int port)
    {
        Entered e;
        if (!p.bot.Connect(port) || !p.bot.EnterDev(p.id))
            return e;
        const auto me = p.bot.WaitFor<MSG_S2C_CREATE_MY_PLAYER>(WAIT_MS);
        if (!me)
            return e;
        e.ok = true;
        p.actor = me->playerId;
        p.px = me->x;
        p.py = me->y;
        e.hp = me->snap.hp;
        e.maxHp = me->snap.maxHp;
        if (const auto z = p.bot.WaitFor<MSG_S2C_ZONE_INFO>(WAIT_MS))
            e.map = z->mapId;
        if (const auto x = p.bot.WaitFor<MSG_S2C_EXP>(WAIT_MS))
        {
            e.level = x->level;
            e.exp = x->exp;
        }
        if (const auto m = p.bot.WaitFor<MSG_S2C_MONEY>(WAIT_MS))
            e.money = m->money;
        if (const auto inv = p.bot.WaitRaw(MSG_S2C_INVENTORY::TYPE, WAIT_MS))
        {
            bool ok = false;
            const auto entries = InventoryEntries(*inv, ok);
            if (ok)
            {
                e.potions = 0;
                for (const auto& it : entries)
                    if (it.itemId == POTION)
                        e.potions += it.count;
            }
        }
        return e;
    }

    // 소켓에 와 있는 것을 ms 동안 읽어 대기열에 넣는다(꺼내지 않는다) — 받은 수(Count)를 읽기 전에
    void Settle(Person& p, int ms) { p.bot.WaitAny(ms, [](const Packet&) { return false; }); }

    // 대기열에서 그 종류를 다 꺼낸다(ms 동안 더 받으며) — 크기가 틀린 것은 Pump 가 이미 셌다
    template <typename T>
    std::vector<T> Take(Person& p, int ms)
    {
        std::vector<T> out;
        for (const Packet& k : p.bot.Collect(static_cast<MsgType>(T::TYPE), ms))
        {
            if (k.bytes.size() != sizeof(T))
                continue;
            T v{};
            std::memcpy(&v, k.bytes.data(), sizeof(T));
            out.push_back(v);
        }
        return out;
    }

    // ── 결투 패킷 ──
    void Request(Person& from, int32_t target)
    {
        MSG_C2S_DUEL_REQUEST m{};
        m.targetId = target;
        from.bot.Send(m);
    }
    void Answer(Person& p, uint32_t requestId, bool accept)
    {
        MSG_C2S_DUEL_ANSWER m{};
        m.requestId = requestId;
        m.accept = accept ? 1 : 0;
        p.bot.Send(m);
    }
    void Tally(uint8_t reason)
    {
        if (reason < FAIL_COUNT)
            ++g_failSeen[reason];
    }
    std::optional<MSG_S2C_DUEL_FAIL> WaitFail(Person& p, int ms)
    {
        const auto f = p.bot.WaitFor<MSG_S2C_DUEL_FAIL>(ms);
        if (f)
            Tally(f->reason);
        return f;
    }
    bool Is(const std::optional<MSG_S2C_DUEL_FAIL>& f, DuelFail want) { return f && f->reason == static_cast<uint8_t>(want); }
    std::string FailText(const std::optional<MSG_S2C_DUEL_FAIL>& f)
    {
        if (!f)
            return "FAIL 안 옴";
        return f->reason < FAIL_COUNT ? std::string("FAIL ") + FAIL_NAMES[f->reason] : "FAIL 사유 " + S(f->reason);
    }
    std::optional<MSG_S2C_DUEL_ASK> WaitAsk(Person& to, int32_t fromActor, int ms)
    {
        return to.bot.WaitFor<MSG_S2C_DUEL_ASK>(ms, [fromActor](const MSG_S2C_DUEL_ASK& m) { return m.from.actorId == fromActor; });
    }
    std::optional<MSG_S2C_DUEL_START> WaitStart(Person& p, int32_t opponent, int ms)
    {
        return p.bot.WaitFor<MSG_S2C_DUEL_START>(ms, [opponent](const MSG_S2C_DUEL_START& m) { return m.opponent.actorId == opponent; });
    }
    std::optional<MSG_S2C_DUEL_END> WaitEnd(Person& p, DuelEnd why, int32_t actor, int ms)
    {
        return p.bot.WaitFor<MSG_S2C_DUEL_END>(ms, [why, actor](const MSG_S2C_DUEL_END& m) {
            return m.reason == static_cast<uint8_t>(why) && m.actorId == actor;
        });
    }
    std::string Got(bool v) { return v ? "옴" : "안 옴"; }

    // from 이 to 에게 신청 → to 가 수락 → 둘 다 START. 신청이 안 오면 답도 START 기다림도 안 한다(칸은 실패로 찍힌다)
    struct Opened
    {
        std::optional<MSG_S2C_DUEL_ASK> ask;
        bool startFrom = false, startTo = false;
        bool Ok() const { return ask && startFrom && startTo; }
        std::string Text() const { return "ASK " + Got(ask.has_value()) + " · START 신청자 " + Got(startFrom) + " · 받은 사람 " + Got(startTo); }
    };
    Opened Open(Person& from, Person& to)
    {
        Opened o;
        Request(from, to.actor);
        o.ask = WaitAsk(to, from.actor, DuelMs());
        if (!o.ask)
            return o;
        Answer(to, o.ask->requestId, true);
        o.startFrom = WaitStart(from, to.actor, DuelMs()).has_value();
        o.startTo = WaitStart(to, from.actor, DuelMs()).has_value();
        return o;
    }

    // ── 평타 ──
    void Attack(Person& p, int32_t target)
    {
        const int64_t wait = ATTACK_GAP_MS - (NowMs() - p.lastAttackMs);
        if (wait > 0)
            ::Sleep(static_cast<DWORD>(wait));
        MSG_C2S_ATTACK m{};
        m.targetId = target;
        p.bot.Send(m, MsgType::C2S_ATTACK);
        p.lastAttackMs = NowMs();
    }
    std::optional<MSG_S2C_DAMAGE> WaitHit(Person& watcher, int32_t attacker, int32_t target)
    {
        return watcher.bot.WaitFor<MSG_S2C_DAMAGE>(HIT_WAIT_MS, [attacker, target](const MSG_S2C_DAMAGE& m) {
            return m.attackerId == attacker && m.targetId == target;
        });
    }
    struct Swing
    {
        int32_t damage, remain;
    };
    // atk 가 target 을 친다 — DAMAGE 를 받을 때마다 다음 한 대. 남은 체력이 1 이하거나 DAMAGE 가 안 오면 멈춘다(최대 MAX_SWINGS · 설계 S5)
    std::vector<Swing> SwingToFloor(Person& atk, int32_t target, int64_t& lastHitMs)
    {
        std::vector<Swing> out;
        for (int i = 0; i < MAX_SWINGS; ++i)
        {
            Attack(atk, target);
            const auto d = WaitHit(atk, atk.actor, target);
            if (!d)
                break;
            out.push_back({ d->damage, d->remainHp });
            lastHitMs = NowMs();
            if (d->remainHp <= 1)
                break;
        }
        return out;
    }
    std::string SwingText(const std::vector<Swing>& sw)
    {
        std::string s = S(static_cast<int64_t>(sw.size())) + "대 [";
        for (size_t i = 0; i < sw.size(); ++i)
            s += (i ? " " : "") + S(sw[i].damage) + "→" + S(sw[i].remain);
        return s + "]";
    }
    // 막타가 바닥에서 멈췄나 — 마지막 피해 = 직전 남은 체력 − 1 · 남은 1
    bool Floored(const std::vector<Swing>& sw, int32_t startHp)
    {
        if (sw.empty())
            return false;
        const int32_t prev = sw.size() >= 2 ? sw[sw.size() - 2].remain : startHp;
        return sw.back().remain == 1 && sw.back().damage == prev - 1;
    }
    // 앞 n 대가 보통 피해(dmg)로 startHp 에서 차례로 깎였나
    bool Plain(const std::vector<Swing>& sw, size_t n, int32_t dmg, int32_t startHp)
    {
        if (sw.size() < n)
            return false;
        int32_t hp = startHp;
        for (size_t i = 0; i < n; ++i)
        {
            hp = std::max(0, hp - dmg);
            if (sw[i].damage != dmg || sw[i].remain != hp)
                return false;
        }
        return true;
    }

    int CountTarget(const std::vector<MSG_S2C_DEATH>& v, int32_t who)
    {
        return static_cast<int>(std::count_if(v.begin(), v.end(), [who](const MSG_S2C_DEATH& m) { return m.targetId == who; }));
    }
    int CountTarget(const std::vector<MSG_S2C_RESPAWN>& v, int32_t who)
    {
        return static_cast<int>(std::count_if(v.begin(), v.end(), [who](const MSG_S2C_RESPAWN& m) { return m.targetId == who; }));
    }
    int CountTarget(const std::vector<MSG_S2C_DAMAGE>& v, int32_t who)
    {
        return static_cast<int>(std::count_if(v.begin(), v.end(), [who](const MSG_S2C_DAMAGE& m) { return m.targetId == who; }));
    }
    // watcher 가 받은 「who 를 지움」 — 한 명 꼴 · 묶음 꼴 둘 다
    int DeletesOf(Person& watcher, int32_t who)
    {
        int n = 0;
        for (const auto& m : Take<MSG_S2C_DELETE_PLAYER>(watcher, 0))
            n += m.playerId == who ? 1 : 0;
        for (const Packet& k : watcher.bot.Collect(MSG_S2C_DELETE_PLAYER_BATCH::TYPE, 0))
        {
            bool ok = false;
            for (const DeletePlayerBatchEntry& e : CountedEntries<MSG_S2C_DELETE_PLAYER_BATCH, DeletePlayerBatchEntry>(k, ok))
                n += e.playerId == who ? 1 : 0;
        }
        return n;
    }

    // ── 서버 지표 ──
    double M(ServerSet& set, int mon, const std::string& key) { return set.Metric(mon, key); }
    double MSum(ServerSet& set, int mon, const std::string& name) { return set.MetricSum(mon, name); }
    std::string Why(const char* name, const char* label, const char* value) { return std::string(name) + "{" + label + "=\"" + value + "\"}"; }

    // 거절 묶음 앞뒤 — requests · opened 가 그대로인가(머리 주석 ⑦)
    struct ReqOpen
    {
        double requests, opened;
    };
    ReqOpen ReadReqOpen(ServerSet& set, int mon) { return { M(set, mon, "mmo_duel_requests_total"), M(set, mon, "mmo_duel_opened_total") }; }
    bool g_rejectReadable = true;
    double g_rejectDrift = 0;
    void AddRejectWindow(const ReqOpen& a, const ReqOpen& b)
    {
        if (a.requests < 0 || a.opened < 0 || b.requests < 0 || b.opened < 0)
            g_rejectReadable = false;
        g_rejectDrift += std::fabs(b.requests - a.requests) + std::fabs(b.opened - a.opened);
    }

    // 퇴장이 서버에 반영될 때까지 — 동접 게이지가 want 로 내려오고 남은 퇴장 저장 0. 걸린 ms(못 맞으면 음수)
    int64_t WaitLeaveDone(ServerSet& set, int mon, int want)
    {
        const int64_t t0 = NowMs();
        const bool ok = TestHelp::WaitUntil([&] {
            if (M(set, mon, "mmo_players_ingame") == want && MSum(set, mon, "mmo_db_save_pending_leave") == 0)
                return true;
            ::Sleep(100);
            return false;
        }, LEAVE_WAIT_MS);
        return ok ? NowMs() - t0 : -(NowMs() - t0);
    }
    // 되살아남이 서버에 반영될 때까지 — mmo_respawns_total ≥ want. 걸린 ms(못 맞으면 음수)
    int64_t WaitRespawns(ServerSet& set, int mon, double want)
    {
        const int64_t t0 = NowMs();
        const bool ok = TestHelp::WaitUntil([&] {
            if (MSum(set, mon, "mmo_respawns_total") >= want)
                return true;
            ::Sleep(100);
            return false;
        }, LEAVE_WAIT_MS);
        return ok ? NowMs() - t0 : -(NowMs() - t0);
    }

    int64_t DbInt(const Db& db, const std::string& sql)
    {
        const auto c = db.Row(GAME_DB, sql);
        return c.empty() || c[0].empty() ? -1 : std::atoll(c[0].c_str());
    }

    // 파티장 leader 가 m 을 부르고 m 이 수락 → 둘 다 파티 정보(2명)를 받는다(RoomRewardTest Join 과 같은 길 · 월드 경유)
    bool JoinParty(Person& leader, Person& m, std::string& note)
    {
        MSG_C2S_PARTY_REQUEST req{};
        req.targetId = m.actor;
        leader.bot.Send(req);
        const auto ask = m.bot.WaitFor<MSG_S2C_PARTY_ASK>(PARTY_WAIT_MS);
        if (!ask)
        {
            note = " · " + std::string(m.name) + " 가 파티 요청을 못 받음";
            return false;
        }
        MSG_C2S_PARTY_ANSWER ans{};
        ans.requestId = ask->requestId;
        ans.accept = 1;
        m.bot.Send(ans);
        // 파티 정보는 가변 길이 — 인원 칸이 uint8 이라 CountedEntries(uint16 count)는 못 쓴다
        const auto two = [](const Packet& p) {
            const size_t head = offsetof(MSG_S2C_PARTY_INFO, entries);
            if (p.bytes.size() < head)
                return false;
            const uint8_t count = static_cast<uint8_t>(p.bytes[offsetof(MSG_S2C_PARTY_INFO, count)]);
            return count == 2 && p.bytes.size() == head + count * sizeof(PartyMemberEntry);
        };
        const bool mine = m.bot.WaitRaw(MSG_S2C_PARTY_INFO::TYPE, PARTY_WAIT_MS, two).has_value();
        const bool lead = leader.bot.WaitRaw(MSG_S2C_PARTY_INFO::TYPE, PARTY_WAIT_MS, two).has_value();
        note = " · 파티 정보 " + std::string(leader.name) + " " + Got(lead) + " · " + m.name + " " + Got(mine);
        return mine && lead;
    }

    std::string Tail(const std::string& s, size_t n = 1500)
    {
        return s.size() > n ? s.substr(s.size() - n) : s;
    }
}

int main()
{
    const int64_t startMs = NowMs();
    Sandbox sb("duel");
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevAdmin", 1);
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty(), "준비 — 격리 폴더 (개발용 입장 · 운영자 켬)");

    // 설계 9-3 — 모두 도적 · 맵 1 몬스터 구역(5~55 · 65~115) 사이 틈. 거리 A–B 3 · A–G 2.8 · C–D 3 · C–E 2.2 · C–G 2.8 · H–I 1(사거리 5 안)
    Person A("A", 1, 58, 60, LV99, EXP_LV99, 0, 0);
    Person B("B", 2, 61, 60, 1, B_EXP, B_MONEY, B_POTIONS);
    Person C("C", 3, 58, 64, LV99, EXP_LV99, 0, 0);
    Person D("D", 4, 61, 64, 1, 0, 0, 0);
    Person E("E", 5, 59, 62, 1, 0, 0, 0);
    Person G("G", 6, 60, 62, 1, 0, 0, 0);
    Person H("H", 7, 61, 62, LV99, EXP_LV99, 0, 0);
    Person I("I", 8, 62, 62, 1, 0, 0, 0);
    std::vector<Person*> all = { &A, &B, &C, &D, &E, &G, &H, &I };

    Db db;
    std::string ids, rows;
    for (Person* p : all)
    {
        p->id = TestCharacterId(TEST_NO, p->n);
        ids += (ids.empty() ? "" : ",") + S(p->id);
        rows += std::string(rows.empty() ? "" : ",") + "(" + S(p->id) + "," + S(p->x) + "," + S(p->y) + "," + S(MAP_FIELD) + ",-1," +
                S(p->level) + "," + S(p->exp) + "," + S(JOB_THIEF) + "," + S(p->money) + ")";
    }
    std::string err;
    const bool seeded = db.Exec(GAME_DB,
        "DELETE FROM inventory WHERE character_id IN (" + ids + ");\n"
        "DELETE FROM characters WHERE character_id IN (" + ids + ");\n"
        "INSERT INTO characters (character_id,x,y,map_id,hp,level,exp,job,money) VALUES " + rows + ";\n"
        "INSERT INTO inventory (character_id, slot, item_id, count) VALUES (" + S(B.id) + "," + S(USE_FIRST_SLOT) + "," + S(POTION) + "," + S(B_POTIONS) + ");\n",
        &err);
    Check(seeded, "준비 — 여덟 명 심기 (맵 1 · 도적 · 체력 가득 · A C H 레벨 99 · B 레벨 1 경험치 50 돈 500 금창약 5) " + err);

    ServerSet set(sb);
    const int port = sb.P().zone, mon = sb.P().zoneMon;
    const bool up = seeded && set.Start(WORLD, sb.P().worldMon) && set.Start(ZONE, mon, 30000) &&
                    TestHelp::WaitUntil([&] { ::Sleep(100); return M(set, mon, "mmo_link_up{peer=\"world\"}") == 1; }, LINK_WAIT_MS);
    Check(up, "준비 — 서버 기동 (월드 · 존) · 존 → 월드 연결");

    std::string runNote;   // 기다림 기록(머리 주석 「기다림」)
    if (up)
    {
        // ── S0 입장 · 기준값 ──
        bool allIn = true;
        Entered inB;
        std::string actors;
        for (Person* p : all)
        {
            const Entered e = Enter(*p, port);
            allIn = allIn && e.ok;
            actors += std::string(actors.empty() ? "" : " · ") + p->name + " " + S(p->actor);
            if (p == &B)
                inB = e;
        }
        int inGame = static_cast<int>(all.size());
        Check(allIn, "준비 — 여덟 명 입장 (액터 " + actors + ")");
        Check(inB.ok && inB.map == MAP_FIELD && inB.hp == HP_LV1 && inB.maxHp == HP_LV1 && inB.level == 1 && inB.exp == B_EXP &&
                  inB.money == B_MONEY && inB.potions == B_POTIONS,
              "준비 — B 입장 값 맵 1 · 체력 680/680 · 레벨 1 · 경험치 50 · 돈 500 · 금창약 5 | 본 값: " + inB.Text());
        const double deaths0 = MSum(set, mon, "mmo_deaths_total");
        const double respawns0 = MSum(set, mon, "mmo_respawns_total");

        // ── S1 거절 사유 셋 ──
        int hitsSeen = 0;   // 결투 중 봇이 본 두 사람 사이 DAMAGE 수([T12])
        {
            const ReqOpen before = ReadReqOpen(set, mon);
            Request(A, 0);
            const auto f1 = WaitFail(A, DUEL_WAIT_MS);
            if (!f1)
            {
                g_deaf = true;
                std::printf("  귀 막힘 — 첫 결투 답(A→0 의 S2C_DUEL_FAIL)이 %d ms 안에 안 옴: 구현 전 서버로 보고 뒤의 결투 패킷 기다림을 %d ms 로 줄인다\n",
                            DUEL_WAIT_MS, DEAF_MS);
            }
            Request(A, A.actor);
            const auto f2 = WaitFail(A, DuelMs());
            Answer(B, NO_SUCH_REQUEST, true);
            const auto f3 = WaitFail(B, DuelMs());
            AddRejectWindow(before, ReadReqOpen(set, mon));
            Cell(T9_SELF, Is(f2, DuelFail::SELF), "A→A " + FailText(f2));
            Cell(T9_NO_REQUEST, Is(f3, DuelFail::NO_REQUEST), "B 가 신청 번호 " + S(NO_SUCH_REQUEST) + " 에 수락 " + FailText(f3));

            // ── S2 신청 · 수락 ── (B 의 「결투 동안」 받은 수 기준은 여기 — 입장 묶음을 다 읽어 들인 뒤)
            Settle(B, SETTLE_MS);
            const int expB0 = B.bot.Count(MsgType::S2C_EXP);
            const int moneyB0 = B.bot.Count(MsgType::S2C_MONEY);
            const int slotB0 = B.bot.Count(MsgType::S2C_INVENTORY_SLOT);
            const Opened ab = Open(A, B);
            Cell(T7_ASK, ab.ask && ab.ask->from.actorId == A.actor && ab.ask->remainMs >= 9000 && ab.ask->remainMs <= 10000,
                 ab.ask ? "신청자 " + S(ab.ask->from.actorId) + "(A " + S(A.actor) + ") · 남은 " + S(ab.ask->remainMs) + "ms · 신청 번호 " + S(ab.ask->requestId)
                        : "ASK 안 옴");
            Cell(T7_ACCEPT, ab.Ok(), ab.Text() + " (상대 번호로 골라 기다림 — A 쪽 B " + S(B.actor) + " · B 쪽 A " + S(A.actor) + ")");

            // ── S3 바쁨 ──
            const ReqOpen b3 = ReadReqOpen(set, mon);
            Request(C, B.actor);
            const auto f4 = WaitFail(C, DuelMs());
            Request(A, C.actor);
            const auto f5 = WaitFail(A, DuelMs());
            AddRejectWindow(b3, ReadReqOpen(set, mon));
            Cell(T9_BUSY, Is(f4, DuelFail::TARGET_BUSY) && Is(f5, DuelFail::SELF_BUSY), "C→B " + FailText(f4) + " · A→C " + FailText(f5));

            // ── S4 몬스터 ──
            const bool adminA = A.bot.BecomeAdmin(WAIT_MS, false);
            Settle(A, SETTLE_MS);
            A.bot.Collect(MSG_S2C_CREATE_OTHER_PLAYER::TYPE, 0);   // 입장 때 본 구역의 뱀 — 부른 뱀과 안 섞이게 버린다
            A.bot.Collect(MSG_S2C_CREATE_PLAYER_BATCH::TYPE, 0);
            A.bot.Chat(u"/summon 111");
            std::optional<CreatePlayerEntry> mob;
            A.bot.WaitAny(WAIT_MS, [&](const Packet& p) {
                for (const auto& e : CreateEntries(p))
                    if (e.displayChar == DISPLAY_MONSTER && e.defId == MONSTER && InSummonBox(e.x - A.px, e.y - A.py))
                    {
                        mob = e;
                        return true;
                    }
                return false;
            });
            Check(adminA && mob.has_value(), "준비 — A 운영자(강한 몸 끔) · /summon 111 → A 기준 가로·세로 각 3칸 안에 뱀 등장 (운영자 " + Got(adminA) +
                                                 " · 뱀 " + (mob ? S(mob->playerId) + " @" + F(mob->x) + "," + F(mob->y) : std::string("안 보임")) + ")");
            const int32_t mobId = mob ? mob->playerId : -1;
            const ReqOpen b4 = ReadReqOpen(set, mon);
            Request(C, mobId);
            const auto f6 = WaitFail(C, DuelMs());
            AddRejectWindow(b4, ReadReqOpen(set, mon));
            Cell(T9_NO_TARGET, Is(f1, DuelFail::NO_TARGET) && Is(f6, DuelFail::NO_TARGET) && mob.has_value(),
                 "A→0 " + FailText(f1) + " · C→뱀 " + S(mobId) + " " + FailText(f6));

            Attack(A, mobId);
            const auto hitMob = WaitHit(A, A.actor, mobId);
            const auto mobDeath = A.bot.WaitFor<MSG_S2C_DEATH>(DEATH_WAIT_MS, [mobId](const MSG_S2C_DEATH& m) { return m.targetId == mobId; });
            Cell(T11_MONSTER, mob && hitMob && hitMob->damage == HIT_99_ON_1 && hitMob->remainHp == 0 && mobDeath,
                 "DAMAGE " + (hitMob ? S(hitMob->damage) + " · 남은 " + S(hitMob->remainHp) : std::string("안 옴")) + " · 뱀 DEATH " + Got(mobDeath.has_value()) +
                     " · 그때 A 는 결투 " + (ab.Ok() ? "중" : "안 열림"));

            // ── S5 결투 타격 ──
            const double deathsS5 = MSum(set, mon, "mmo_deaths_total");
            const double respawnsS5 = MSum(set, mon, "mmo_respawns_total");
            Settle(A, SETTLE_MS);
            Take<MSG_S2C_DAMAGE>(A, 0);   // 뱀 타격의 남은 것 — 아래 A→B 를 셀 때 안 섞이게
            std::vector<std::optional<MSG_S2C_DAMAGE>> ba;
            for (int i = 0; i < 2; ++i)
            {
                Attack(B, A.actor);
                ba.push_back(WaitHit(B, B.actor, A.actor));
            }
            hitsSeen += static_cast<int>(std::count_if(ba.begin(), ba.end(), [](const auto& d) { return d.has_value(); }));
            Cell(T8_BA, ba[0] && ba[1] && ba[0]->damage == HIT_1_ON_99 && ba[1]->damage == HIT_1_ON_99,
                 "피해 " + (ba[0] ? S(ba[0]->damage) : std::string("안 옴")) + " · " + (ba[1] ? S(ba[1]->damage) : std::string("안 옴")));

            int64_t lastHitMs = NowMs();
            const std::vector<Swing> sw = SwingToFloor(A, B.actor, lastHitMs);
            hitsSeen += static_cast<int>(sw.size());
            Cell(T8_AB, Plain(sw, FLOOR_SWING - 1, HIT_99_ON_1, HP_LV1), SwingText(sw) + " (피해→남은)");

            // ── S6 결투 끝 확인 ──
            const auto endA = WaitEnd(A, DuelEnd::DEFEATED, B.actor, DuelMs());
            const auto endB = WaitEnd(B, DuelEnd::DEFEATED, B.actor, DuelMs());
            Settle(B, std::max(SETTLE_MS, Left(lastHitMs, AFTER_FLOOR_MS)));   // 마지막 타격부터 4초 — 부활(3초)이 있었다면 이 안에 온다
            const int deathB = CountTarget(Take<MSG_S2C_DEATH>(B, 0), B.actor);
            const int respawnB = CountTarget(Take<MSG_S2C_RESPAWN>(B, 0), B.actor);
            const size_t zoneInfoB = Take<MSG_S2C_ZONE_INFO>(B, 0).size();
            const size_t zoneOkB = Take<MSG_S2C_ZONE_CHANGE_OK>(B, 0).size();
            Settle(A, SETTLE_MS);
            const int deleteB = DeletesOf(A, B.actor);
            const int32_t prevHp = sw.size() >= 2 ? sw[sw.size() - 2].remain : HP_LV1;
            Cell(T1_ALIVE, Floored(sw, HP_LV1) && deathB == 0 && respawnB == 0,
                 "막타 피해 " + (sw.empty() ? std::string("없음") : S(sw.back().damage)) + " (직전 남은 " + S(prevHp) + " − 1 = " + S(prevHp - 1) + ") · 남은 " +
                     (sw.empty() ? std::string("없음") : S(sw.back().remain)) + " · S2C_DEATH(B) " + S(deathB) + "장 · S2C_RESPAWN(B) " + S(respawnB) + "장");
            Cell(T1_END, endA && endB, "A " + Got(endA.has_value()) + " · B " + Got(endB.has_value()));
            Cell(T1_STAY, zoneInfoB == 0 && zoneOkB == 0 && deleteB == 0,
                 "ZONE_INFO " + S(static_cast<int64_t>(zoneInfoB)) + "장 · ZONE_CHANGE_OK " + S(static_cast<int64_t>(zoneOkB)) + "장 · A 가 받은 B 의 DELETE " + S(deleteB) + "장");
            const double deaths6 = MSum(set, mon, "mmo_deaths_total");
            const double respawns6 = MSum(set, mon, "mmo_respawns_total");
            const double defeated6 = M(set, mon, Why("mmo_duel_ended_total", "why", "defeated"));
            const double floored6 = M(set, mon, "mmo_duel_floored_total");
            Cell(T1_METRIC, deathsS5 >= 0 && deaths6 == deathsS5 && respawnsS5 >= 0 && respawns6 == respawnsS5 && defeated6 == 1 && floored6 == 1,
                 "deaths " + F(deathsS5) + "→" + F(deaths6) + " · respawns " + F(respawnsS5) + "→" + F(respawns6) + " · ended{defeated} " + F(defeated6) +
                     " · floored " + F(floored6) + " (-1 = 못 읽음)");

            // ── S7 잃은 것 없음(화면) ──
            const int expB = B.bot.Count(MsgType::S2C_EXP) - expB0;
            const int moneyB = B.bot.Count(MsgType::S2C_MONEY) - moneyB0;
            const int slotB = B.bot.Count(MsgType::S2C_INVENTORY_SLOT) - slotB0;
            Cell(T2_PACKETS, expB == 0 && moneyB == 0 && slotB == 0,
                 "S2C_EXP " + S(expB) + "장 · S2C_MONEY " + S(moneyB) + "장 · S2C_INVENTORY_SLOT " + S(slotB) + "장 (S2 부터)");
        }

        // ── S8 거절 ──
        {
            Request(C, D.actor);
            const auto ask = WaitAsk(D, C.actor, DuelMs());
            if (ask)
                Answer(D, ask->requestId, false);
            const auto endC = WaitEnd(C, DuelEnd::DECLINED, D.actor, DuelMs());
            const size_t startC = Take<MSG_S2C_DUEL_START>(C, SETTLE_MS).size();
            const size_t startD = Take<MSG_S2C_DUEL_START>(D, 0).size();
            Cell(T7_DECLINE, ask && endC && startC == 0 && startD == 0,
                 "D 의 ASK " + Got(ask.has_value()) + " · C 의 END(DECLINED, D) " + Got(endC.has_value()) + " · START C " +
                     S(static_cast<int64_t>(startC)) + "장 · D " + S(static_cast<int64_t>(startD)) + "장");
        }

        // ── S9 시간 지남 ──
        {
            const int64_t t9 = NowMs();
            Request(C, D.actor);
            const auto ask = WaitAsk(D, C.actor, DuelMs());
            const uint32_t id = ask ? ask->requestId : 0;
            const auto endC = C.bot.WaitFor<MSG_S2C_DUEL_END>(g_deaf ? DEAF_MS : Left(t9, EXPIRE_WAIT_MS),
                                                              [](const MSG_S2C_DUEL_END& m) { return m.reason == static_cast<uint8_t>(DuelEnd::EXPIRED); });
            const auto endD = D.bot.WaitFor<MSG_S2C_DUEL_ASK_END>(g_deaf ? DEAF_MS : std::max(SETTLE_MS, Left(t9, EXPIRE_WAIT_MS)),
                                                                  [id](const MSG_S2C_DUEL_ASK_END& m) {
                                                                      return m.reason == static_cast<uint8_t>(DuelEnd::EXPIRED) && m.requestId == id;
                                                                  });
            Cell(T7_EXPIRE, ask && endC && endD,
                 "D 의 ASK " + Got(ask.has_value()) + " (신청 번호 " + S(id) + ") · C 의 END(EXPIRED) " + Got(endC.has_value()) +
                     " · D 의 ASK_END(EXPIRED, 같은 번호) " + Got(endD.has_value()) + " · 신청부터 " + S(NowMs() - t9) + "ms");
        }

        // ── S10 맵 떠남 ──
        {
            const Opened cd = Open(C, D);
            const bool adminD = D.bot.BecomeAdmin(WAIT_MS, false);
            Check(adminD, "준비 — D 운영자(강한 몸 끔 — 맵을 지정하는 이동은 운영자만 · EntryHandler.cpp RecvZoneChange)");
            const int32_t dBefore = D.actor;   // 머리 주석 ⑧ — 떠날 때의 번호
            MSG_C2S_ZONE_CHANGE zc{};
            zc.targetMapId = MAP_TOWN;
            zc.targetChannelIndex = -1;
            D.bot.Send(zc, MsgType::C2S_ZONE_CHANGE);
            const auto okD = D.bot.WaitFor<MSG_S2C_ZONE_CHANGE_OK>(WAIT_MS);
            if (okD)
                D.actor = okD->playerId;
            const auto endC = WaitEnd(C, DuelEnd::LEFT, dBefore, DuelMs());
            const auto endD = WaitEnd(D, DuelEnd::LEFT, dBefore, DuelMs());
            Cell(T5_LEAVE, cd.Ok() && okD && okD->mapId == MAP_TOWN && endC && endD,
                 "결투 열기: " + cd.Text() + " · D 의 ZONE_CHANGE_OK " + (okD ? "맵 " + S(okD->mapId) : std::string("안 옴")) + " · C 의 END(LEFT, D) " +
                     Got(endC.has_value()) + " · D 의 END(LEFT, D) " + Got(endD.has_value()));

            Request(C, E.actor);
            const auto askE = WaitAsk(E, C.actor, DuelMs());
            int failC = 0;
            for (const auto& f : Take<MSG_S2C_DUEL_FAIL>(C, SETTLE_MS))
            {
                Tally(f.reason);
                ++failC;
            }
            bool stC = false, stE = false;
            if (askE)
            {
                Answer(E, askE->requestId, true);
                stC = WaitStart(C, E.actor, DuelMs()).has_value();
                stE = WaitStart(E, C.actor, DuelMs()).has_value();
            }
            Cell(T5_NEXT, askE && failC == 0 && stC && stE,
                 "E 의 ASK " + Got(askE.has_value()) + " · C 가 받은 FAIL " + S(failC) + "장 · START C " + Got(stC) + " · E " + Got(stE));
        }

        // ── S11 접속 끊김 ──
        int64_t waitE1 = 0, waitE2 = 0, waitG = 0, waitB = 0, waitB2 = 0;
        {
            const int32_t e1 = E.actor;
            E.bot.Close();
            --inGame;
            const auto endC = WaitEnd(C, DuelEnd::LEFT, e1, DuelMs());
            Cell(T6_DROP, endC.has_value(), "C 의 END(LEFT, E " + S(e1) + ") " + Got(endC.has_value()));
            waitE1 = WaitLeaveDone(set, mon, inGame);
            Check(waitE1 >= 0, "준비 — E 퇴장 반영 (mmo_players_ingame " + S(inGame) + " · 남은 퇴장 저장 0 · " + S(waitE1 < 0 ? -waitE1 : waitE1) + "ms)");

            const Entered e2 = Enter(E, port);
            if (e2.ok)
                ++inGame;
            Request(C, E.actor);
            const auto askE = WaitAsk(E, C.actor, DuelMs());
            const int32_t e2Actor = E.actor;
            E.bot.Close();   // 답하기 전에 끊는다
            if (e2.ok)
                --inGame;
            const auto endC2 = WaitEnd(C, DuelEnd::LEFT, e2Actor, DuelMs());
            const double pending = M(set, mon, "mmo_duel_pending_requests");
            Cell(T6_ASKED, e2.ok && askE && endC2 && pending == 0,
                 "E 다시 입장 " + Got(e2.ok) + " · E 의 ASK " + Got(askE.has_value()) + " · C 의 END(LEFT, E " + S(e2Actor) + ") " + Got(endC2.has_value()) +
                     " · pending " + F(pending));
            waitE2 = WaitLeaveDone(set, mon, inGame);
            Check(waitE2 >= 0, "준비 — E 두 번째 퇴장 반영 (mmo_players_ingame " + S(inGame) + " · 남은 퇴장 저장 0 · " + S(waitE2 < 0 ? -waitE2 : waitE2) + "ms)");

            const Entered e3 = Enter(E, port);
            if (e3.ok)
                ++inGame;
            Request(E, C.actor);
            const auto askC = WaitAsk(C, E.actor, DuelMs());
            Cell(T6_FRESH, e3.ok && askC && askC->from.actorId == E.actor,
                 "E 다시 입장 " + Got(e3.ok) + " (새 번호 " + S(E.actor) + ") · C 의 ASK " + (askC ? "신청자 " + S(askC->from.actorId) : std::string("안 옴")));
            if (askC)
            {
                Answer(C, askC->requestId, false);
                WaitEnd(E, DuelEnd::DECLINED, C.actor, DuelMs());   // 거절 알림을 꺼내 둔다(판정은 [T12] 지표)
            }
        }

        // ── S12 끼어든 사람 ──
        {
            const Opened cg = Open(C, G);
            const double respawns12 = MSum(set, mon, "mmo_respawns_total");
            Settle(A, SETTLE_MS);
            Take<MSG_S2C_DAMAGE>(A, 0);
            Take<MSG_S2C_DEATH>(A, 0);
            int64_t lastHitMs = NowMs();
            const std::vector<Swing> sw = SwingToFloor(A, G.actor, lastHitMs);
            const auto deathG = A.bot.WaitFor<MSG_S2C_DEATH>(DEATH_WAIT_MS, [&](const MSG_S2C_DEATH& m) { return m.targetId == G.actor; });
            Cell(T4_HITS, Plain(sw, FLOOR_SWING, HIT_99_ON_1, HP_LV1) && sw.size() == static_cast<size_t>(FLOOR_SWING) && sw.back().remain == 0 && deathG,
                 SwingText(sw) + " (피해→남은) · S2C_DEATH(G) " + Got(deathG.has_value()));
            const auto endC = WaitEnd(C, DuelEnd::DEAD, G.actor, DuelMs());
            const auto endG = WaitEnd(G, DuelEnd::DEAD, G.actor, DuelMs());
            const double endedDead = M(set, mon, Why("mmo_duel_ended_total", "why", "dead"));
            Cell(T4_END, cg.Ok() && endC && endG && endedDead == 1,
                 "결투 열기: " + cg.Text() + " · C " + Got(endC.has_value()) + " · G " + Got(endG.has_value()) + " · ended{dead} " + F(endedDead));
            waitG = WaitRespawns(set, mon, respawns12 + 1);
            Check(waitG >= 0, "준비 — G 되살아남 반영 (mmo_respawns_total " + F(respawns12) + " + 1 · " + S(waitG < 0 ? -waitG : waitG) + "ms)");
        }

        // ── S13 다시 입장 · DB ──
        {
            B.bot.Close();
            --inGame;
            waitB = WaitLeaveDone(set, mon, inGame);
            Check(waitB >= 0, "준비 — B 퇴장 반영 (mmo_players_ingame " + S(inGame) + " · 남은 퇴장 저장 0 · " + S(waitB < 0 ? -waitB : waitB) + "ms)");
            const std::string id = S(B.id);
            int64_t hp = -1, map = -1, level = -1, exp = -1, money = -1, potions = -1;
            const bool same = TestHelp::WaitUntil([&] {
                const auto row = db.Row(GAME_DB, "SELECT hp, map_id, level, exp, money FROM characters WHERE character_id=" + id + ";");
                if (row.size() >= 5)
                {
                    hp = std::atoll(row[0].c_str());
                    map = std::atoll(row[1].c_str());
                    level = std::atoll(row[2].c_str());
                    exp = std::atoll(row[3].c_str());
                    money = std::atoll(row[4].c_str());
                }
                potions = DbInt(db, "SELECT COALESCE(SUM(count),0) FROM inventory WHERE character_id=" + id + " AND item_id=" + S(POTION) + ";");
                if (hp == 1 && map == MAP_FIELD && level == 1 && exp == B_EXP && money == B_MONEY && potions == B_POTIONS)
                    return true;
                ::Sleep(200);
                return false;
            }, DB_WAIT_MS);
            Cell(T2_DB, same, "hp " + S(hp) + " · map_id " + S(map) + " · level " + S(level) + " · exp " + S(exp) + " · money " + S(money) + " · 금창약 " + S(potions));

            const Entered again = Enter(B, port);
            if (again.ok)
                ++inGame;
            Cell(T2_REENTER, again.ok && again.map == MAP_FIELD && again.hp == 1 && again.maxHp == HP_LV1 && again.level == 1 && again.exp == B_EXP &&
                                 again.money == B_MONEY && again.potions == B_POTIONS,
                 again.ok ? again.Text() : std::string("입장 실패"));
        }

        // ── S14 끝난 뒤 대인전 ──
        {
            const double respawns14 = MSum(set, mon, "mmo_respawns_total");
            Settle(A, SETTLE_MS);
            Take<MSG_S2C_DAMAGE>(A, 0);
            Attack(A, B.actor);
            const auto hit = WaitHit(A, A.actor, B.actor);
            const auto death = B.bot.WaitFor<MSG_S2C_DEATH>(DEATH_WAIT_MS, [&](const MSG_S2C_DEATH& m) { return m.targetId == B.actor; });
            const int64_t deadAt = NowMs();
            Cell(T3_PLAIN, hit && hit->damage == HIT_99_ON_1 && hit->remainHp == 0 && death,
                 "피해 " + (hit ? S(hit->damage) + " · 남은 " + S(hit->remainHp) : std::string("DAMAGE 안 옴")) + " · S2C_DEATH(B) " + Got(death.has_value()));

            const ReqOpen b14 = ReadReqOpen(set, mon);
            Request(B, A.actor);
            const auto f7 = WaitFail(B, DuelMs());
            Request(A, B.actor);
            const auto f8 = WaitFail(A, DuelMs());
            AddRejectWindow(b14, ReadReqOpen(set, mon));
            Cell(T9_DEAD, Is(f7, DuelFail::DEAD) && Is(f8, DuelFail::TARGET_DEAD),
                 "B→A " + FailText(f7) + " · A→B " + FailText(f8) + " · 죽음 뒤 " + S(NowMs() - deadAt) + "ms 안");

            const auto town = B.bot.WaitAny(std::max(SETTLE_MS, Left(deadAt, TOWN_WAIT_MS)), [](const Packet& p) {
                if (p.type == MSG_S2C_ZONE_CHANGE_OK::TYPE && p.bytes.size() == sizeof(MSG_S2C_ZONE_CHANGE_OK))
                {
                    MSG_S2C_ZONE_CHANGE_OK m{};
                    std::memcpy(&m, p.bytes.data(), sizeof(m));
                    return m.mapId == MAP_TOWN;
                }
                if (p.type == MSG_S2C_ZONE_INFO::TYPE && p.bytes.size() == sizeof(MSG_S2C_ZONE_INFO))
                {
                    MSG_S2C_ZONE_INFO m{};
                    std::memcpy(&m, p.bytes.data(), sizeof(m));
                    return m.mapId == MAP_TOWN;
                }
                return false;
            });
            const int64_t townMs = NowMs() - deadAt;
            waitB2 = WaitRespawns(set, mon, respawns14 + 1);
            const double deaths14 = MSum(set, mon, "mmo_deaths_total");
            const double respawnsNow = MSum(set, mon, "mmo_respawns_total");
            Cell(T3_DEATH, town.has_value() && deaths0 >= 0 && deaths14 == deaths0 + 2 && respawns0 >= 0 && respawnsNow == respawns0 + 2,
                 "마을로 " + (town ? "옮겨짐 " + S(townMs) + "ms" : std::string("안 옮겨짐")) + " · deaths " + F(deaths0) + "→" + F(deaths14) + " · respawns " +
                     F(respawns0) + "→" + F(respawnsNow) + " (기대 각 +2)");
        }

        // ── S15 파티원 결투 ──
        {
            std::string note;
            const bool party = JoinParty(H, I, note);
            Check(party, "준비 — H · I 파티 (H 가 부르고 I 수락 · 월드 경유)" + note);
            Settle(H, SETTLE_MS);
            Take<MSG_S2C_ATTACK>(H, 0);
            Take<MSG_S2C_DAMAGE>(H, 0);
            Attack(H, I.actor);
            const auto swing = H.bot.WaitFor<MSG_S2C_ATTACK>(HIT_WAIT_MS, [&](const MSG_S2C_ATTACK& m) { return m.attackerId == H.actor; });
            const int dmgI = CountTarget(Take<MSG_S2C_DAMAGE>(H, QUIET_MS), I.actor);
            Cell(T10_OUT, party && swing && swing->targetId == 0 && dmgI == 0,
                 "파티 " + Got(party) + " · S2C_ATTACK(H) " + (swing ? "원거리 대상 " + S(swing->targetId) : std::string("안 옴")) + " · DAMAGE(I) " + S(dmgI) + "장");

            const Opened hi = Open(H, I);
            int64_t lastHitMs = NowMs();
            const std::vector<Swing> sw = SwingToFloor(H, I.actor, lastHitMs);
            hitsSeen += static_cast<int>(sw.size());
            const auto endH = WaitEnd(H, DuelEnd::DEFEATED, I.actor, DuelMs());
            const auto endI = WaitEnd(I, DuelEnd::DEFEATED, I.actor, DuelMs());
            Settle(I, std::max(SETTLE_MS, Left(lastHitMs, QUIET_MS)));
            const int deathI = CountTarget(Take<MSG_S2C_DEATH>(I, 0), I.actor);
            Cell(T10_IN, hi.Ok() && Floored(sw, HP_LV1) && endH && endI && deathI == 0,
                 "결투 열기: " + hi.Text() + " · " + SwingText(sw) + " · END H " + Got(endH.has_value()) + " · I " + Got(endI.has_value()) +
                     " · S2C_DEATH(I) " + S(deathI) + "장");
        }

        // ── S16 마무리 — 지표 대조 ──
        for (Person* p : all)
        {
            if (p->bot.Closed())
                continue;
            Settle(*p, 50);
            for (const auto& f : Take<MSG_S2C_DUEL_FAIL>(*p, 0))   // 아무도 안 기다린 거절까지 센다
                Tally(f.reason);
        }
        {
            bool same = true, readable = true, flow = true;
            std::string seen;
            for (int r = 0; r < FAIL_COUNT; ++r)
            {
                const double v = M(set, mon, Why("mmo_duel_fail_total", "reason", FAIL_NAMES[r]));
                readable = readable && v >= 0;
                same = same && v == g_failSeen[r];
                flow = flow && g_failSeen[r] == FLOW_FAILS[r];
                seen += std::string(r ? " · " : "") + FAIL_NAMES[r] + " 지표 " + F(v) + "/봇 " + S(g_failSeen[r]);
            }
            Cell(T9_METRIC, readable && same && flow && g_rejectReadable && g_rejectDrift == 0,
                 seen + " · 거절 묶음 넷 앞뒤 requests · opened 차이 합 " + F(g_rejectDrift) + (g_rejectReadable ? "" : " (못 읽음 있음)"));
        }
        {
            const double requests = M(set, mon, "mmo_duel_requests_total");
            const double opened = M(set, mon, "mmo_duel_opened_total");
            const double reqEnded = MSum(set, mon, "mmo_duel_requests_ended_total");
            const double pending = M(set, mon, "mmo_duel_pending_requests");
            const double ended = MSum(set, mon, "mmo_duel_ended_total");
            const double active = M(set, mon, "mmo_duel_active");
            const bool read = requests >= 0 && opened >= 0 && reqEnded >= 0 && pending >= 0 && ended >= 0 && active >= 0;
            Cell(T12_EQ, read && requests == opened + reqEnded + pending && opened == ended + active && requests == 9 && opened == 5 && reqEnded == 4 &&
                             pending == 0 && ended == 5 && active == 0,
                 "requests " + F(requests) + " · opened " + F(opened) + " · Σ requests_ended " + F(reqEnded) + " · pending " + F(pending) + " · Σ ended " +
                     F(ended) + " · active " + F(active) + " (-1 = 못 읽음)");

            const double floored = M(set, mon, "mmo_duel_floored_total");
            const double defeated = M(set, mon, Why("mmo_duel_ended_total", "why", "defeated"));
            const double askSent = M(set, mon, "mmo_duel_ask_sent_total");
            const double startSent = M(set, mon, "mmo_duel_start_sent_total");
            Cell(T12_PAIRS, floored >= 0 && floored == defeated && floored == 2 && askSent >= 0 && askSent == requests && askSent == 9 && startSent >= 0 &&
                                startSent == 2 * opened && startSent == 10,
                 "floored " + F(floored) + " · ended{defeated} " + F(defeated) + " · ask_sent " + F(askSent) + " · requests " + F(requests) + " · start_sent " +
                     F(startSent) + " · opened " + F(opened));

            const double hits = M(set, mon, "mmo_duel_hits_total");
            Cell(T12_HITS, hits >= 0 && hits == hitsSeen && hitsSeen == 14, "mmo_duel_hits_total " + F(hits) + " · 봇이 본 수 " + S(hitsSeen));

            double e[END_COUNT], q[END_COUNT];
            std::string why;
            for (int w = 0; w < END_COUNT; ++w)
            {
                e[w] = M(set, mon, Why("mmo_duel_ended_total", "why", END_NAMES[w]));
                q[w] = M(set, mon, Why("mmo_duel_requests_ended_total", "why", END_NAMES[w]));
                why += std::string(w ? " · " : "") + END_NAMES[w] + " " + F(e[w]) + "/" + F(q[w]);
            }
            const int kDef = static_cast<int>(DuelEnd::DEFEATED), kDec = static_cast<int>(DuelEnd::DECLINED), kExp = static_cast<int>(DuelEnd::EXPIRED),
                      kLeft = static_cast<int>(DuelEnd::LEFT), kDead = static_cast<int>(DuelEnd::DEAD);
            Cell(T12_WHY, e[kDef] == 2 && e[kLeft] == 2 && e[kDead] == 1 && q[kDec] == 2 && q[kExp] == 1 && q[kLeft] == 1,
                 "사유 ended/requests_ended — " + why + " (-1 = 못 읽음)");

            // 이름표 칸 수 — 이름 붙은 칸(사유 이름표 그대로)과 그 지표의 모든 칸을 따로 센다. 둘이 같아야 남는 칸(이상한 이름표)이 없다
            const Metrics all = set.Read(mon);
            std::string labelNote;
            bool labelsOk = true;
            const auto countLabels = [&](const char* name, const char* label, const char* const* names, int n) {
                int known = 0, total = 0;
                const std::string head = std::string(name) + "{";
                for (const auto& kv : all)
                    if (kv.first.compare(0, head.size(), head) == 0)
                        ++total;
                for (int i = 0; i < n; ++i)
                    if (all.count(Why(name, label, names[i])))
                        ++known;
                labelsOk = labelsOk && known == n && total == n;
                labelNote += std::string(labelNote.empty() ? "" : " · ") + name + " 이름 칸 " + S(known) + " / 모든 칸 " + S(total) + " (기대 " + S(n) + ")";
            };
            countLabels("mmo_duel_fail_total", "reason", FAIL_NAMES, FAIL_COUNT);
            countLabels("mmo_duel_ended_total", "why", END_NAMES, END_COUNT);
            countLabels("mmo_duel_requests_ended_total", "why", END_NAMES, END_COUNT);
            Cell(T12_LABELS, !all.empty() && labelsOk, labelNote + (all.empty() ? " · 지표를 못 읽음" : ""));
        }
        {
            int bad = 0;
            std::string note;
            for (Person* p : all)
            {
                bad += p->bot.SizeMismatch();
                if (p->bot.SizeMismatch())
                    note += std::string(" ") + p->name + ": " + p->bot.MismatchNote();
            }
            Cell(T13_SIZE, bad == 0, S(bad) + "장" + note);
            const double errors = MSum(set, mon, "mmo_packet_errors_total");
            Cell(T13_ERRORS, errors == 0, F(errors) + " (-1 = 못 읽음)");
            const double dbFailed = MSum(set, mon, "mmo_db_failed_total");
            const bool zoneAlive = set.Alive(ZONE), worldAlive = set.Alive(WORLD);
            Cell(T13_ALIVE, zoneAlive && worldAlive && dbFailed == 0,
                 "존 " + std::string(zoneAlive ? "삶" : "죽음") + " · 월드 " + (worldAlive ? "삶" : "죽음") + " · db_failed " + F(dbFailed));
        }

        auto ms = [](int64_t v) { return v < 0 ? "못 맞음(" + S(-v) + "ms)" : S(v) + "ms"; };
        runNote = "E 퇴장 반영 " + ms(waitE1) + " · E 두 번째 퇴장 반영 " + ms(waitE2) + " · G 되살아남 반영 " + ms(waitG) + " · B 퇴장 반영 " + ms(waitB) +
                  " · B 되살아남 반영 " + ms(waitB2) + " · 귀 막힘 " + (g_deaf ? "켬" : "안 켬");
        for (Person* p : all)
            p->bot.Close();
    }

    // 도중에 멈췄으면 안 찍힌 번호 칸을 실패로 찍는다(앞 칸이 실패해도 번호 칸은 빠지지 않게)
    for (const std::string& key : CELLS)
        if (!g_said.count(key))
            Cell(key, false, "앞 단계(서버 기동)에서 멈춰 못 봄");

    std::printf("기다림 기록 — %s · 한 바퀴 %llds\n", runNote.empty() ? "판 안 돎" : runNote.c_str(),
                static_cast<long long>((NowMs() - startMs) / 1000));
    const int rc = TestHelp::Finish("bot_duel");
    if (rc != 0)
    {
        std::printf("--- 존 로그 끝\n%s\n", Tail(set.Log(ZONE)).c_str());
        sb.Keep();
    }
    return rc;
}
