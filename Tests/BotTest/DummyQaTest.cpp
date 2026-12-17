// 봇 테스트 5-b — 더미 QA (공정의 QA 단계 본체). 부하 더미(MMOStressClient) 수백 명을 격리 서버에 몇 분 붙이고 판정은 기계가 낸다
//   사람이 화면을 보며 「이상 없어 보임」을 고르던 자리를 숫자 판정으로 바꾼다. 판정마다 옆에 「지나간 양」을 같이 찍는다 —
//   0 은 「없었다」와 「못 읽었다」를 안 가른다(지표가 안 읽혀도 0 이 나온다)
//   판정: 서버 생존 · 덤프 0 · 오류 로그 0 · 더미 다 들어옴 · 서버가 끊은 더미 0 · 패킷 해석 실패 0 · 틱 지연 상한 안 · DB 실패 · 유실 0
//   크기: BOTTEST_QA_CLIENTS(기본 300) · BOTTEST_QA_SEC(기본 120) — 실측(부하 한계)이 아니라 「돌려도 깨지는 게 없나」를 보는 크기다
//   ── 위는 바닥 판정이다. 그 위에 **이번에 만든 기능**을 더미가 섞어 쓰고, 그 기능의 지표를 서로 대조한다(12-11 · 설계 phase2-qa-design.md)
//   귓속말: 더미마다 이름 행을 시험 DB 에 심고(개발용 번호 2^31 + i · 이름 QA0000~) 월드 서버를 같이 띄운다 → 더미는 틱마다 따로 굴려
//     아무 번호에게(없는 이름 · 나 포함) 귓속말 → 창 끝 15초 전에 멈춘 뒤 대조: 보냄 = 확인 + 실패 · 존 → 월드 → 존 · 사유별 · 잘못 배달 0 · 겹침 0(말 끝의 순번)
//     없이 돌던 12-10 판은 더미 코드에 귓속말이 0곳이라 귓속말 파일럿의 QA 13/13 이 새 기능을 한 번도 안 지난 통과였다
//   창고(12-11 · 설계 phase2-c3-storage-design.md 8절): 더미 열에 하나 꼴(번호 % STORAGE_EVERY_N == 0)이 「창고꾼」이다. 시험이 창고꾼의 캐릭터 행을
//     주모(NPC 2 · 맵 0 (68,38) · 반경 10) 곁에 심고 가방 쓰는 탭 100 에 금창약 10 을 심는다 → 창고꾼은 걷지 않고 열기 · 맡기기 · 찾기를
//     한 번에 하나씩(답을 받은 뒤 다음) 아무 순서로 섞고, 몇 %는 일부러 틀린다(NPC 번호 0 · 개수 0 · 빈 창고 칸) → 창 끝 15초 전에 멈춘 뒤 대조:
//     S1 전제(주모를 찾음) · S2 보냄 = 성공 + 거절 · S3 더미 = 존(개수 · 사유별) · S4 지나간 양 · S5 더미를 내보낸 뒤 DB 합 10 · S6 DB 실패 0
//   버리기(12-14 · 설계 phase2-c2-discard-design.md): 더미 열에 하나 꼴(번호 % DISCARD_EVERY_N == N / 2)이 「버리기꾼」이다. 시험이 둘씩 같은 자리에 심고
//     가방에 금창약 10 씩 준다 → 제자리에서 버리고 줍는다(짝이 버린 것도 · 저장 확정 전이면 NOT_OWNER) · 몇 %는 일부러 틀린다(개수 밖 · 빈 칸)
//     → 멈춘 뒤엔 줍기만 해 땅을 비운다(땅의 것은 60초 뒤 사라져 개수가 샌다) → 대조: D1 전제 · D2 보냄 = 성공 + 거절 · D3 더미 = 존 · D4 지나간 양 · D5 땅이 빔 · D6 DB 합
//   가방 정리(12-14): 더미 열에 하나 꼴(번호 % SORT_EVERY_N == N / 4)이 「정리꾼」이다. 시험이 흩어진 가방 아홉 줄(세 탭)을 심고 둘씩 손 닿는 자리에 둔다
//     → 정리하고 · 찬 칸 하나를 버려 흩뜨리고 · 주워서 또 정리한다. 앞 사람은 가끔 짝과 거래창을 열어 칸 하나를 잠근 채 정리하고 취소한다
//     → 정리마다 더미가 따로 계산한 배치와 가방을 통째로 견준다 → 대조: G0 심기 · G1 전제 · G2 보냄 = 맞음 · G3 더미 = 존 · G4 지나간 양 · G5 DB 합
//     정리꾼이 버리고 줍는 것 · 정리 끝 표시(일부러 틀린 버리기)는 D2~D5 에 같이 들어간다 — 존 지표가 사람을 안 가른다
//   칸 장부(12-14): 창고꾼 · 버리기꾼 · 정리꾼은 자기가 아는 가방 · 창고 칸을 지표로 낸다 → 내보낸 뒤 DB 줄과 캐릭터 · 칸 · 아이템 · 개수를 하나씩 견준다(C1).
//     합만 보면 두 사람의 창고가 서로 바뀌어도, 아이템 번호가 바뀌어도 맞아떨어진다
//   사냥(12-16 · 설계 「폐가마 굴(맵 35) 뱀 더하기」 4 · 5절): 더미 쉰에 하나 꼴(번호 % HUNT_EVERY_N == N × 3 / 4 — 300명이면 37 · 87 … 여섯)이 「사냥꾼」이다.
//     시험이 맵 35 굴 끝 방(뱀 5 의 출현 구역) 안에 도적 10레벨 · 빈 가방으로 심는다 → 사냥꾼은 열린 상자 안의 뱀을 치고(상자 안에 없으면 상자 가장자리에서
//     사거리에 닿는 상자 밖 뱀 — 12-16) 상자 안에 떨어진 뱀 가죽을 줍는다(상자 밖 것은 두고 더미가 세어 D3 · D5 · H6 에서 뺀다 · 줍기가 먼저 ·
//     창 끝 15초 전부터는 줍기만) → 대조: H0 심기 · H1 전제 · H2 잡은 수 더미 = 서버(굴림 · 죽음 · 경험치 횟수) · H3 경험치 = 80 × 잡음 · H4 줍기 = 성공 + 거절 ·
//     H5 지나간 양 · H6 사냥꾼마다 DB 뱀 가죽 = 그가 주운 개수(개수 대조). 사냥꾼의 줍기는 자기 지표로만 센다 — D3 만 사냥꾼 몫을 더한다(존 땅 지표가 사람을 안 가른다).
//     사냥꾼도 칸 장부를 낸다(C1). 맵이 달라(마을 0 · 굴 35) 다른 일꾼과 땅 아이템이 안 섞인다
//   포털(12-16 · 설계 「폐가마 굴 2층(맵 36)」 6 · 7절): 더미 열에 하나 꼴(번호 % PORTAL_EVERY_N == N − 1 — 300명이면 9 · 19 … 서른)이 「포털꾼」이다.
//     시험이 맵 35 의 823 도착 자리 (23,9)에 금창약 10 · 돈 4321 로 심는다 → 포털꾼은 822 · 823 사이 곧은 길을 걸어가 누르고(맵 35 ↔ 36),
//     가끔 일부러 멀리서 · 다른 맵의 포털을 누른다 → 창 끝 15초 전에 멈추면 모두 어느 쪽 도착 자리에 선다 → 대조: P0 심기 · P1 전제 ·
//     P2 더미 요청 = 결과 · P3 더미 = 존(mmo_portal_*) · P4 지나간 양 · P5 내보낸 뒤 DB 의 가방 · 돈 · 맵 · 자리 = 더미가 센 것(개수 대조). 포털꾼도 칸 장부를 낸다(C1).
//     설계의 자리(번호 % N == N × 3 / 4 — 끝자리 7)는 그 뒤에 들어온 사냥꾼(번호 % 50 == 37)과 겹쳐 N − 1(끝자리 9)로 옮겼다
//   배후 이동(12-16 · 설계 「검사 이동기 배후 이동」 10 · 11절): 더미 열에 하나 꼴(번호 % BLINK_EVERY_N == N − 2 — 300명이면 8 · 18 … 서른)이 「배후꾼」이다.
//     시험이 맵 5 출현 구역 여섯 안(막힌 칸이 없는 것이 서버 규칙)에 직업 1 · 20레벨로 심는다 → 배후꾼은 걷지 않고 멈춘 멧돼지 뒤로 이동 스킬을 쓰고,
//     가끔 일부러 틀린다(대상 0 · 사거리 밖 · 쿨타임 중) → 창 끝 15초 전에 멈춘 뒤 대조: B0 심기 · B1 전제 · B2 보냄 = 성공 + 거절 · B3 더미 = 존 ·
//     B4 지나간 양 · B5 내려선 자리 · B6 마력 장부(DB) · B7 자리 장부(DB). 아이템 · 돈이 오가지 않아 개수 꼬리표는 없다(설계 맨 앞 줄).
//     설계의 자리(번호 % N == N × 3 / 4 — 끝자리 7)는 사냥꾼(번호 % 50 == 37)과 겹쳐 N − 2(끝자리 8)로 옮겼다
//   장비 강화(12-16 · 설계 「장비 강화 — 대장장이 앞에서 돈을 내고 장비 한 개를 +1」 10절): 더미 열에 하나 꼴(번호 % ENHANCE_EVERY_N == N × 3 / 4 — 끝자리 7)이
//     「강화꾼」이다. 사냥꾼(번호 % 50 == 37)이 먼저 가져가 그 번호는 빠진다(300명이면 스물넷). 대장장이 곁에 장비 다섯 · 금창약 5 · 돈 2,000,000 으로 심고,
//     강화꾼은 강화하고 가끔 정리 · 끼우기 · 일부러 틀린다(NPC 0 · 아이템 번호 · 단계 · 금창약 칸 · 빈 칸) → 창 끝 15초 전에 멈춘 뒤 대조:
//     E0 심기 · E1 전제 · E2 보냄 = 답 · E3 더미 = 존 · E4 지나간 양 · E5 확률 · E6 능력치 · E7 돈 · E8 단계 · E9 아이템(E7~E9 = 개수 대조 [개수 bot_item_enhance]).
//     서버는 리포의 강화 표 그대로다(격리 사본을 안 바꾼다). 강화꾼은 칸 장부(C1)를 안 낸다 — 자기 지표(mmo_dummy_enhance_*)로 따로 견준다
//   친구 목록(12-16 · 설계 「친구 목록」 13절): 더미 열에 하나 꼴(번호 % FRIEND_EVERY_N == N − 4 — 끝자리 6 · 300명이면 서른)이 「친구꾼」이다. 자리는 안 심는다(친구는 어디서나 된다).
//     친구꾼끼리 고리 — 이웃 둘(서로 추가할 수 있다) · 남 하나(나를 절대 안 추가한다)를 이름으로 추가 · 삭제하고, 가끔 일부러 틀리고(나 · 없는 이름 · 이미 있음 · 목록에 없음)
//     스스로 끊고 다시 들어온다 → 창 끝 15초 전에 멈추고 8초 뒤 더미가 끝 상태를 견준다 → 대조: F0 지난 줄 지움 · F1 전제 · F2 보냄 = 결과 · F3 더미 = 존 · F4 존 ↔ 월드 ·
//     F5 남에게 안 샘 · F6 다시 들어온 뒤 목록 = 장부 · F7 끝 상태 · F8 지나간 양 · F9 DB = 장부. 아이템 · 돈이 안 오가 개수 꼬리표는 없다(설계 맨 앞 줄).
//     설계의 자리(N × 3 / 4 — 끝자리 7)는 강화꾼이 먼저 써서 N − 4(끝자리 6)로 옮겼다
//   1:1 결투(12-16 · 결투 설계 12절): 더미 열에 하나 꼴(번호 % DUEL_EVERY_N == 3 — 끝자리 3 · 300명이면 서른 = 짝 열다섯)이 「결투꾼」이다. 시험이 짝마다 마을(맵 0) 한 자리에
//     도적 둘(99레벨 도전자 · 1레벨 응수자)을 3칸 떨어뜨려 심는다 → 도전자가 신청(가끔 일부러 틀리게 · 나 · 0번) · 응수자가 받거나 거절 · 열리면 둘이 고른 대상으로 친다 ·
//     도전자가 가끔 열린 결투에서 스스로 끊는다 → 창 끝 15초 전에 새 신청을 멈추고 열린 결투만 바닥까지 → 대조: DU0 심기 · DU1 전제 · DU2 신청 · 답 더미 = 존 ·
//     DU3 끝 더미 = 존 · DU4 타격 더미 = 존 · DU5 쓰러짐 · 이상 0 · DU6 지나간 양 · DU7 더미를 내보낸 뒤 DB 그대로(레벨 · 경험치 · 돈 · 가방 · 자리).
//     아이템 · 돈이 안 오가 개수 꼬리표는 없다(설계 맨 앞 줄 「아니오」). 설계의 자리(N × 3 / 4 — 끝자리 7)는 강화꾼이 먼저 써서 끝자리 3 으로 옮겼다
//   보호구 · 장신구 착용 칸(12-17 · 착용 칸 설계 7절): 더미 열에 하나 꼴(번호 % EQUIP_EVERY_N == 4 — 끝자리 4 · 300명이면 서른)이 「장착꾼」이다. 맵 0 의 떨어진 자리 다섯에
//     A형(차례 짝수 — 직업 1 · 10레벨) · B형(홀수 — 직업 2 · 5레벨)으로 같은 가방(시험 투구 · 갑옷 · 신발 · 목걸이 · 단검 둘 · 금창약 3 · 끼운 독니검)을 심는다.
//     장착꾼은 끼우고(60) · 빼고(30) · 일부러 틀린다(10 — 빈 착용 칸 빼기 · 아이템 번호 +1 · 소비 칸 · 가방 칸 0 을 빼기로). B형에게는 직업 · 레벨 거절이 자연히 난다 →
//     창 끝 15초 전에 멈춘 뒤 대조: Q0 심기 · Q1 전제 · Q2 보냄 = 답 · Q3 더미 = 존 · Q4 지나간 양 · Q5 능력치 끝값 · Q6 불러오기 · Q7 칸 장부 · Q8 아이템
//     (Q7 · Q8 = 개수 대조 [개수 bot_equip_parts]). 장착꾼은 칸 장부(C1)를 안 낸다 — C1 의 뜻이 바뀐다. 자기 지표(mmo_dummy_equip_*)로 따로 견준다
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <iterator>   // std::back_inserter(친구 F9)
#include <map>
#include <set>        // 친구 F9 — (주인, 친구) 줄 묶음
#include <string>
#include <utility>
#include <vector>

#include "Db.h"
#include "ServerSet.h"

using namespace BotTest;
using TestHelp::Check;
namespace fs = std::filesystem;

namespace
{
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr const char* DUMMY = "MMOStressClient.exe";
    constexpr const char* WORLD = "WorldServer.exe";
    constexpr const char* GAME_DB = "gamedb_test";
    // 더미 i 의 캐릭터 번호 = 기본 + i — 개발용 구간(EntryHandler.h DEV_CHARACTER_ID_MIN = 2^31)이고 소유 표 구간(10^12~)보다 아래
    constexpr long long DEV_BASE = 2147483648LL;
    constexpr int WHISPER_PCT = 1;          // 틱(40ms)마다 따로 굴림 — 300명이면 초당 약 75번(채팅 몫 20% 보다 적게)
    constexpr int WHISPER_STOP_BEFORE = 15; // 창 끝 이 초 전에 귓속말을 멈춘다 — 대조를 읽을 때 길 위에 하나도 없게
    const char* const WHISPER_REASONS[] = { "no_target", "self", "empty", "no_world" };   // WhisperFail 1~4 순서
    // 창고 — 300명이면 창고꾼 30명. 몫 10% = 답을 받은 뒤 틱(40ms)마다 굴려 다음 요청(창고꾼 하나가 초당 2번쯤 · 30명이면 초당 60번쯤 — 귓속말 75번과 같은 자릿수)
    constexpr int STORAGE_EVERY_N = 10;
    constexpr int STORAGE_PCT = 10;
    constexpr int32_t POTION = 1;           // 금창약 — 쓰는 탭 · 99 쌓임(ItemTable.csv)
    constexpr int POTIONS = 10;             // 창고꾼마다 심는 개수 — 전부 한 칸에 쌓이는 크기(99 미만)라 가방 · 창고 어느 쪽이든 늘 한 칸
    constexpr int SEED_SLOT = 100;          // 쓰는 탭 첫 칸(Protocol.h INV_TAB_RANGES)
    // 주모 곁의 막히지 않은 칸 셋 — 창고 봇 시험(StorageTest.cpp A · C · D)이 서는 자리. 주모에서 2.2 · 2.2 · 2.8 칸(반경 10 안)
    constexpr int KEEPER_SPOTS[3][2] = { { 67, 40 }, { 69, 40 }, { 66, 40 } };
    constexpr int STORAGE_REASON_COUNT = 10;
    const char* const STORAGE_REASONS[STORAGE_REASON_COUNT] = { "dead", "no_npc", "not_in_reach", "not_storage", "bad_slot", "in_trade", "bad_count", "storage_full", "bag_full", "item_changed" };   // StorageFail 0~9 순서
    constexpr bool STORAGE_MIXED[STORAGE_REASON_COUNT] = { false, true, false, false, true, false, true, false, false, true };   // 더미가 일부러 섞는 넷(no_npc · bad_slot · bad_count · item_changed)
    const char* const STORAGE_OPS[3] = { "open", "put", "take" };
    // 버리기 — 300명이면 버리기꾼 30명 = 짝 15. 몫은 창고와 같은 10%(한 명이 초당 2번쯤)
    constexpr int DISCARD_EVERY_N = 10;
    constexpr int DISCARD_PROB = 10;
    //   짝마다 한 자리 — 마을(맵 0)의 막히지 않은 칸(둘레 한 칸도 · BlockTable.csv). 서로 7칸 넘게 떨어져 줍기 반경(2칸)이 안 겹친다
    constexpr int DISCARD_SPOTS[][2] = { { 20, 20 }, { 34, 20 }, { 41, 20 }, { 76, 20 }, { 20, 27 }, { 34, 27 }, { 41, 27 }, { 62, 27 },
                                         { 76, 27 }, { 20, 34 }, { 41, 34 }, { 20, 41 }, { 34, 41 }, { 48, 41 }, { 20, 55 }, { 41, 55 } };
    constexpr int DISCARD_SPOT_COUNT = static_cast<int>(sizeof(DISCARD_SPOTS) / sizeof(DISCARD_SPOTS[0]));
    constexpr int DISCARD_REASON_COUNT = 7;
    constexpr int PICKUP_REASON_COUNT = 5;
    const char* const DISCARD_REASONS[DISCARD_REASON_COUNT] = { "dead", "bad_slot", "in_trade", "not_droppable", "bad_count", "item_changed", "enhanced" };   // DiscardFail 0~6 순서(6 = 강화된 장비 · 12-16)
    constexpr bool DISCARD_MIXED[DISCARD_REASON_COUNT] = { false, true, false, false, true, true, false };                     // 일부러 섞는 셋(enhanced 는 안 섞는다 — 버리기꾼은 강화 안 한 장비만 든다 · 0 이어야 한다)
    const char* const PICKUP_REASONS[PICKUP_REASON_COUNT] = { "dead", "no_item", "not_owner", "tab_full", "money_full" };        // PickupFail 0~4 순서
    constexpr bool PICKUP_MIXED[PICKUP_REASON_COUNT] = { false, true, true, false, false };                                    // 정상 사용에서 나오는 둘
    // 심는 줄 하나 — 칸 · 아이템 · 개수
    struct SeedRow
    {
        int slot;
        int32_t item;
        int count;
    };
    const std::vector<SeedRow> POTION_BAG = { { SEED_SLOT, POTION, POTIONS } };   // 창고꾼 · 버리기꾼
    // 가방 정리 — 300명이면 정리꾼 30명 = 짝 15. 몫은 위 둘과 같은 10%(한 명이 초당 2번쯤)
    constexpr int SORT_EVERY_N = 10;
    constexpr int SORT_PROB = 10;
    //   세 탭 다 처음부터 흩어져 있다: 장비는 번호가 거꾸로 · 소비와 기타는 같은 아이템이 나뉘어 있고 번호도 뒤섞임 · 금창약 209 와 뱀 가죽 102 는 한 칸(99)을 넘는다
    const std::vector<SeedRow> SORT_BAG = { { 2, 6, 1 }, { 5, 4, 1 },
                                            { 100, 43, 10 }, { 103, 1, 60 }, { 107, 1, 50 }, { 110, 1, 99 },
                                            { 203, 10, 3 }, { 210, 3, 97 }, { 219, 3, 5 } };
    //   짝마다 한 자리 (x,y) — 둘째 사람은 (x+2,y+2). 둘 사이 2.8 칸 = 거래는 닿고(3칸) 줍기는 안 겹친다(2칸). 다른 일꾼의 자리와도 줍기 반경 밖(BlockTable.csv 로 두 칸 다 안 막힘)
    constexpr int SORT_SPOTS[][2] = { { 27, 16 }, { 79, 16 }, { 49, 24 }, { 67, 25 }, { 30, 30 }, { 45, 30 }, { 74, 37 }, { 62, 43 },
                                      { 16, 44 }, { 71, 45 }, { 31, 47 }, { 60, 51 }, { 36, 57 }, { 75, 57 }, { 53, 58 } };
    constexpr int SORT_SPOT_COUNT = static_cast<int>(sizeof(SORT_SPOTS) / sizeof(SORT_SPOTS[0]));
    constexpr int SORT_MATE_STEP = 2;
    const char* const SORT_TAB_NAMES[3] = { "equip", "use", "etc" };
    // 사냥 — 300명이면 사냥꾼 여섯(번호 끝자리 7 — 위 셋의 0 · 5 · 2 와 안 겹친다). 뱀은 3마리 × 15초 리젠이라 여섯이면 이미 한 마리를 서넛이 다툰다
    //   (서른이면 대부분 놀아 새 경로는 안 늘고 막힌 시간만 는다 — 설계 4.1)
    constexpr int HUNT_EVERY_N = 50;
    constexpr int HUNT_MONSTER = 5;          // MonsterTable.csv 5 「뱀」 — 맵 35 굴 끝 방에만 산다(SpawnRegion.csv)
    constexpr int32_t HUNT_ITEM = 3;         // 뱀 가죽 — DropTable.csv 「3,5,60,1,1」(한 마리에 1개 · 60%)
    constexpr int HUNT_EXP = 80;             // 뱀 경험치(원본 기준)
    constexpr int HUNT_MAP = 35;
    constexpr int HUNT_LEVEL = 10;
    constexpr int HUNT_JOB = 2;              // 도적 — 사거리 5(JobTable.csv) · 고른 대상 번호로 친다
    constexpr int HUNT_EXP0 = 4500;          // LevelTable.csv 10레벨 시작 경험치 — 11레벨까지 1000 · 계산 24마리 × 80 ÷ 6명 ≈ 320 이라 레벨업이 안 지나간다(지나가도 누적값이라 H3 은 그대로)
    //   새 구역 [21,26) × [6,11) 안의 열린 칸 여섯 — 한 명씩
    constexpr int HUNT_SPOTS[6][2] = { { 21, 7 }, { 23, 7 }, { 25, 7 }, { 21, 9 }, { 23, 9 }, { 25, 9 } };
    //   움직일 수 있는 상자(칸 · 양끝 포함) — BlockTable 맵 35 줄로 그린 지도에서 다 열린 칸 · 볼록(설계 4.1)
    constexpr int HUNT_BOX_X0 = 19, HUNT_BOX_Y0 = 4, HUNT_BOX_X1 = 27, HUNT_BOX_Y1 = 11;
    //   잡음 하한 — 계산 약 21~24(처음 3 + 15초 리젠 7번 × 3). 잡음 12 이상에서 떨어진 더미가 0 일 확률 0.4¹² ≈ 1.7×10⁻⁵
    constexpr int HUNT_MIN_KILLS = 12;
    // 포털 — 300명이면 포털꾼 30명(번호 끝자리 9 — 위 넷의 0 · 5 · 2 · 사냥꾼 7 과 안 겹친다). 몫은 창고꾼 · 버리기꾼 · 정리꾼과 같은 10%.
    //   섞기 5% · 5%(더미 DummyClient.cpp PORTAL_AWAY_PCT · PORTAL_WRONG_PCT)는 거절 두 사유가 120초 안에 여러 번 나오는 크기다(가늠값)
    constexpr int PORTAL_EVERY_N = 10;
    constexpr int PORTAL_PROB = 10;
    constexpr int64_t PORTAL_MONEY = 4321;
    constexpr int PORTAL_GO = 822, PORTAL_BACK = 823;   // PortalTable.csv — 822 = 맵 35 (23,5) → 36 (24,8) · 823 = 맵 36 (24,4) → 35 (23,9)
    constexpr int PORTAL_MAP_UP = 35, PORTAL_MAP_DOWN = 36;
    //   쉼터 — 맵 35 (23,9) = 823 도착 · 맵 36 (24,8) = 822 도착. 표가 바뀌면 bot_map36 T6 이 먼저 잡는다. 모두 같은 자리에 심는다(포털꾼끼리 다툴 것이 없다)
    constexpr int PORTAL_SPOTS[1][2] = { { 23, 9 } };
    constexpr int PORTAL_REST_DOWN[2] = { 24, 8 };
    // 배후 이동 — 300명이면 배후꾼 30명(번호 끝자리 8 — 위 다섯의 0 · 5 · 2 · 사냥꾼 37 · 포털꾼 9 와 안 겹친다). 몫 10% 는 다른 일꾼과 같다
    constexpr int BLINK_EVERY_N = 10;
    constexpr int BLINK_PROB = 10;
    constexpr int BLINK_LEVEL = 20;          // 마력이 자연 회복되지 않는다(CharacterComponents.h) — Lv20 최대 마력 290 이면 29번, 창 105초 · 쿨타임 8초면 많아야 14번이라 LOW_MP 가 안 난다
    constexpr int BLINK_JOB = 1;             // 9번 줄이 임시로 붙는 근접 직업(설계 1-5)
    constexpr int BLINK_MAP = 5;
    constexpr int BLINK_MONSTER = 101;       // 맵 5 의 몬스터는 멧돼지뿐(SpawnRegion.csv 맵 5 여섯 줄)
    //   맵 5 출현 구역 여섯 [x0,x1) × [y0,y1) — 구역 안은 막힌 칸이 없다(서버 규칙 CBlockTable::TouchesBlocked). 구역마다 다섯 자리 (x0 + 3.5 + 5k, y0 + 8.5)
    constexpr int BLINK_REGIONS[6][4] = { { 11, 19, 39, 36 }, { 50, 19, 78, 36 }, { 21, 43, 49, 60 }, { 60, 43, 88, 60 }, { 7, 66, 35, 83 }, { 46, 66, 74, 83 } };
    constexpr int BLINK_SPOTS_PER_REGION = 5;
    constexpr int BLINK_REASON_COUNT = 9;
    const char* const BLINK_REASONS[BLINK_REASON_COUNT] = { "bad_skill", "dead", "cooldown", "low_hp", "no_target", "low_mp", "out_of_range", "casting", "blocked" };   // 와이어 SkillFail 0~8 순서
    constexpr int BLINK_MIXED[BLINK_REASON_COUNT] = { 0, 0, 1, 0, 1, 0, 1, 0, 2 };   // 1 = 일부러 섞는 셋(> 0 이어야) · 0 = 안 나와야 · 2 = 값만 찍음(blocked — 나무 · 맵 끝 옆 몬스터에서 자연히 날 수 있다)
    const char* const BLINK_KINDS[4] = { "normal", "target0", "far", "cooldown_probe" };
    constexpr float BLINK_POS_TOL = 0.01f;   // DB 자리 대조 — 더미가 마지막으로 안 자리(본인 SYNC_POSITION 은 float 그대로 · 섹터 묶음은 1/512 눈금)
    // 장비 강화(12-16) — 300명이면 강화꾼 스물넷(끝자리 7 · 사냥꾼 37 · 87 … 여섯은 빼고). 몫은 다른 일꾼과 같은 10%
    constexpr int ENHANCE_EVERY_N = 10;
    constexpr int ENHANCE_PROB = 10;
    //   대장장이 (42,16) 에서 4.1칸 안 · 둘레 한 칸까지 안 막힘(BlockTable.csv 맵 0) — 자리마다 연달아 쌓는다(강화꾼은 안 걷고 안 줍는다)
    constexpr int ENHANCE_SPOTS[][2] = { { 44, 16 }, { 40, 16 }, { 42, 18 }, { 46, 16 }, { 38, 16 } };
    constexpr int ENHANCE_SPOT_COUNT = static_cast<int>(sizeof(ENHANCE_SPOTS) / sizeof(ENHANCE_SPOTS[0]));
    //   시간 안에 많아야 약 160번 × 4000 = 64만 — 모자라지 않아 NOT_ENOUGH_MONEY 는 0 이어야 한다(설계 10절)
    constexpr int64_t ENHANCE_MONEY = 2000000;
    //   같은 단검 둘을 다른 아이템 사이에 두어 정리가 단계가 다른 같은 아이템을 옮기게 한다 — 엄니 단검 30 · 낡은 단검 4 둘 · 독니검 31 · 금창약 5 · 끼운 낡은 단검
    const std::vector<SeedRow> ENHANCE_BAG = { { 0, 30, 1 }, { 1, 4, 1 }, { 2, 4, 1 }, { 3, 31, 1 }, { 100, 1, 5 }, { 900, 4, 1 } };
    constexpr int ENHANCE_TABLE_ROWS = 10;     // 리포 Run/bin/EnhanceTable.csv 줄 수 — 더미가 읽은 줄과 견준다(E1)
    constexpr int ENHANCE_LEVEL_LABELS = 20;   // 지표 단계 라벨 1..20(Protocol.h ENHANCE_LEVEL_CAP)
    constexpr int ENHANCE_REASON_COUNT = 11;
    const char* const ENHANCE_REASONS[ENHANCE_REASON_COUNT] = { "dead", "no_npc", "not_in_reach", "not_smith", "bad_slot", "item_changed", "level_changed",
                                                                "not_equip", "in_trade", "max_level", "not_enough_money" };   // 와이어 EnhanceResult 2~12 순서 · 존과 같은 이름
    constexpr int ENHANCE_MIXED[ENHANCE_REASON_COUNT] = { 0, 1, 0, 0, 1, 1, 1, 1, 0, 2, 0 };   // 1 = 일부러 섞는 다섯(> 0) · 0 = 안 나와야 · 2 = 값만 찍음(max_level — 다 올린 사람에게 자연히 난다)
    // 친구 목록(12-16 · 설계 「친구 목록」 13절) — 300명이면 친구꾼 서른(번호 % N == N − 4 · 끝자리 6 — 위 일꾼 0 · 5 · 2 · 37 · 9 · 8 · 7 과 안 겹친다).
    //   설계의 자리(N × 3 / 4 = 7)는 강화꾼이 먼저 썼다. 몫 10% 는 창고 · 버리기 · 정리와 같다(한 명이 초당 2.5번쯤 · 다시 접속은 그 10% 라 서른이면 초당 7.5번쯤 — 계산값)
    constexpr int FRIEND_EVERY_N = 10;
    constexpr int FRIEND_PROB = 10;
    const char* const FRIEND_OPS[2] = { "add", "remove" };
    //   결과 라벨 — 더미는 op 마다 열 칸(0 ok · 1~9 FriendFail) · 존은 op 마다 생길 수 있는 것만(FriendHandler.cpp). mixed 1 = 일부러 섞는 넷(> 0) · 0 = 안 나와야
    struct FriendLabel
    {
        int op;
        const char* result;
        int mixed;   // 1 = > 0 이어야 · 0 = 0 이어야 · 2 = ok(F8 이 따로 본다)
    };
    const FriendLabel FRIEND_LABELS[] = {
        { 0, "ok", 2 }, { 0, "not_found", 1 }, { 0, "self", 1 }, { 0, "already", 1 }, { 0, "full", 0 }, { 0, "bad_name", 0 }, { 0, "busy", 0 }, { 0, "db_error", 0 }, { 0, "no_character", 0 },
        { 1, "ok", 2 }, { 1, "not_friend", 1 }, { 1, "bad_name", 0 }, { 1, "busy", 0 }, { 1, "db_error", 0 }, { 1, "no_character", 0 } };
    //   더미 쪽에만 있는 칸(존이 그 op 에 안 내는 결과) — 0 이어야 한다
    const FriendLabel FRIEND_DUMMY_ONLY[] = { { 0, "not_friend", 0 }, { 1, "not_found", 0 }, { 1, "self", 0 }, { 1, "already", 0 }, { 1, "full", 0 } };
    const char* const FRIEND_MODES[5] = { "login", "resync", "add", "remove", "moving" };
    // 1:1 결투(12-16 · 결투 설계 12절) — 300명이면 결투꾼 서른 = 짝 열다섯(번호 % N == 3 · 끝자리 3 — 위 일꾼 0 · 5 · 2 · 37 · 9 · 8 · 7 · 6 과 안 겹친다).
    //   설계의 자리(N × 3 / 4 = 7)는 강화꾼이 먼저 썼다. 몫 10% 는 다른 일꾼과 같다. 앞에서부터 둘씩 짝 — 앞 사람이 도전자(더미 매니저와 같은 규칙)
    constexpr int DUEL_EVERY_N = 10;
    constexpr int DUEL_PROB = 10;
    constexpr int DUEL_JOB = 2;                       // 도적 — 사거리 5(JobTable.csv) · 고른 대상 번호로 친다
    constexpr int DUEL_LEVEL_CHALLENGER = 99, DUEL_LEVEL_ANSWERER = 1;   // 도전자가 세서 응수자가 바닥(체력 1)에서 멈춘다 — 결투가 빨리 끝나 판 수가 는다
    constexpr long long DUEL_EXP_CHALLENGER = 27095009, DUEL_EXP_ANSWERER = 0;   // LevelTable.csv 각 레벨 시작 경험치
    constexpr int64_t DUEL_MONEY = 100;
    constexpr int DUEL_POTIONS = 3;                   // 쓰는 탭 첫 칸(SEED_SLOT)에 금창약 셋 — 결투는 아무것도 안 바꿔 DU7 이 그대로인지 본다
    constexpr int DUEL_GAP = 3;                       // 응수자는 (x + 3, y) — 도적 사거리 5 안
    //   짝마다 한 자리 (x,y) — 응수자는 (x+3,y). 고른 방법(node 로 계산 · 12-16 다시 잼 — 계산 스크립트는 커밋 안 하는 build-vs/duel-spots.js): 맵 0 BlockTable.csv 로 두 칸과 둘레 한 칸(3 × 6 상자)이 안 막히고 맵 안,
    //   두 칸이 다른 일꾼 자리 · 짝 자리(창고 · 버리기 · 정리(+2,+2) · 강화 — 맵 0 의 54곳)와 유클리드 9칸 넘게, 결투 자리끼리도 9칸 넘게 —
    //   y 작은 줄부터 x 작은 것부터 첫 통과를 집었다(포털 · 사냥 · 배후는 다른 맵). 설계 때의 15곳은 창고 · 버리기 · 정리꾼 자리만 피했다
    constexpr int DUEL_SPOTS[15][2] = { { 1, 1 }, { 22, 1 }, { 35, 1 }, { 48, 1 }, { 61, 1 }, { 74, 1 }, { 11, 7 }, { 55, 10 },
                                        { 68, 10 }, { 1, 13 }, { 1, 23 }, { 2, 32 }, { 1, 41 }, { 2, 50 }, { 6, 59 } };
    constexpr int DUEL_REASON_COUNT = 7;
    const char* const DUEL_REASONS[DUEL_REASON_COUNT] = { "no_target", "self", "dead", "target_dead", "self_busy", "target_busy", "no_request" };   // 와이어 DuelFail 0~6 순서 · 존과 같은 이름
    constexpr bool DUEL_MIXED[DUEL_REASON_COUNT] = { true, true, false, false, false, false, false };   // 도전자가 일부러 섞는 둘(0번 · 나) — 나머지는 0 이어야 한다
    const char* const DUEL_ENDS[5] = { "defeated", "declined", "expired", "left", "dead" };              // 와이어 DuelEnd 0~4 순서 · 존과 같은 이름
    // 보호구 · 장신구 착용 칸(12-17 · 착용 칸 설계 7절) — 300명이면 장착꾼 서른(번호 % N == 4 · 끝자리 4 — 위 일꾼 0 · 5 · 2 · 37 · 9 · 8 · 7 · 6 · 3 과 안 겹친다).
    //   몫 10% 는 다른 일꾼과 같다
    constexpr int EQUIP_EVERY_N = 10;
    constexpr int EQUIP_PROB = 10;
    //   맵 0 에서 둘레 한 칸까지 안 막혔고 다른 일꾼 · 짝 · NPC 자리에서 9칸 넘게 떨어진 곳 — 계산값(build-vs/equip-spots.js · 커밋 안 함 · 12-17 구현 단계가 다시 돌려 같은 다섯).
    //   장착꾼은 서로 아무것도 안 주고받아 한 자리에 여럿 서도 된다. (27,61) 은 포털 1(27,60 · 반경 2) 안이지만 포털은 C2S_PORTAL_USE 를 보내야 탄다 — 장착꾼은 안 보낸다
    constexpr int EQUIP_SPOTS[][2] = { { 27, 61 }, { 64, 62 }, { 44, 66 }, { 72, 67 }, { 82, 67 } };
    constexpr int EQUIP_SPOT_COUNT = static_cast<int>(sizeof(EQUIP_SPOTS) / sizeof(EQUIP_SPOTS[0]));
    //   시험 투구 9001 · 갑옷 9002 · 신발 9003 · 목걸이 9004 · 낡은 단검 4 · 엄니 단검 30 · 금창약 3(소비 칸 100 — 일부러 틀리기) · 끼운 독니검 31
    const std::vector<SeedRow> EQUIP_BAG = { { 0, 9001, 1 }, { 1, 9002, 1 }, { 2, 9003, 1 }, { 3, 9004, 1 }, { 4, 4, 1 }, { 5, 30, 1 }, { 100, POTION, 3 }, { 900, 31, 1 } };
    //   A형 = 다 끼울 수 있다 · B형 = 9001(직업 1 전용) · 9002(요구 레벨 10)를 못 끼운다 — WRONG_JOB · LEVEL_TOO_LOW 가 자연히 난다. 경험치는 사본 레벨 표의 그 레벨 시작값
    constexpr int EQUIP_JOB_A = 1, EQUIP_LEVEL_A = 10, EQUIP_JOB_B = 2, EQUIP_LEVEL_B = 5;
    constexpr int EQUIP_PART_COUNT = 5;
    const char* const EQUIP_PART_NAMES[EQUIP_PART_COUNT] = { "weapon", "head", "body", "feet", "acc" };   // 착용 칸 900~904 · 존 part 라벨 · 아이템 표 slot 글자
    constexpr int EQUIP_REASON_COUNT = 10;
    const char* const EQUIP_REASONS[EQUIP_REASON_COUNT] = { "bad_slot", "empty", "not_equippable", "dead", "cooldown", "tab_full", "in_trade", "item_changed",
                                                            "wrong_job", "level_too_low" };   // 와이어 EquipFail 0~9 순서 · 존과 같은 이름
    constexpr bool EQUIP_MIXED[EQUIP_REASON_COUNT] = { true, true, true, false, false, false, false, true, true, true };   // 섞이는 여섯(> 0) · 안 나와야 할 넷(죽음 · 대기 · 가득 · 거래 — 0)

    // 격리 사본 INI 에 키 줄이 없으면 [section] 머리 바로 밑에 「key=0」 을 더한다 — sb.Ini 는 있는 키만 고친다(못 찾으면 오류로 쌓는다).
    //   강화꾼 키(12-16)는 Run/bin/MMOStressConfig.ini(CP949)에 안 넣는다(설계 10절 — 기본값은 더미 코드의 0) — 그래서 시험이 사본에만 줄을 만든다. 더하는 것은 ASCII 한 줄이라 CP949 를 안 깬다
    bool AddIniKey(Sandbox& sb, const std::string& file, const std::string& section, const std::string& key)
    {
        std::string text = sb.ReadTable(file);
        if (text.empty())
            return false;
        std::string probe = text;
        if (SetIniValue(probe, section, key, "0"))
            return true;   // 이미 있다
        const std::string head = "[" + section + "]";
        const size_t at = text.find(head);
        if (at == std::string::npos)
            return false;
        const size_t eol = text.find('\n', at);
        if (eol == std::string::npos)
            return false;
        text.insert(eol + 1, key + "=0\r\n");
        return sb.ReplaceTable(file, text);
    }

    // 강화 표 — level,cost,successPct,attack 에서 단계 → 확률(%) (E5). 서버와 같은 파일을 격리 사본에서 읽는다
    std::map<int, int> ReadEnhancePct(const std::string& text)
    {
        std::map<int, int> out;
        size_t pos = 0;
        while (pos < text.size())
        {
            size_t end = text.find('\n', pos);
            if (end == std::string::npos)
                end = text.size();
            const std::string line = text.substr(pos, end - pos);
            pos = end + 1;
            int level = 0, pct = 0;
            long long cost = 0;
            if (!line.empty() && line[0] >= '0' && line[0] <= '9' && ::sscanf_s(line.c_str(), "%d,%lld,%d", &level, &cost, &pct) == 3)
                out[level] = pct;
        }
        return out;
    }
    constexpr int SAMPLE_MS = 10000;
    // 틱 판정 — 틱 일 시간(mmo_tick_duration_seconds)이 틱 주기 40ms(MMOStressConfig TickIntervalMs · 서버 틱)를 넘으면 다음 틱이 밀린다.
    //   0.1% = 120초 창(틱 약 2,930)에 2번까지 · 30초 창(약 730)이면 0번. 200ms(히스토그램 맨 위 경계 · 5틱)를 넘는 틱은 사람이 끊김으로 느껴 하나도 안 된다
    //   12-10 처음 값 1%(30번)는 근거 없이 정했고, 통과 실행 3번(창 안 틱 2,939 · 733 · 734)에서 40ms 넘음이 0번이라 2분에 20번 밀리는 결함도 통과시켰다 → 조임
    constexpr double OVER_PERIOD_SHARE_MAX = 0.001;

    int EnvInt(const char* name, int fallback)
    {
        char v[32]{};
        const DWORD n = ::GetEnvironmentVariableA(name, v, sizeof(v));   // getenv 는 경고(C4996)가 오류로 막힌다
        return (n > 0 && n < sizeof(v)) ? std::atoi(v) : fallback;
    }

    std::string S(double v)
    {
        char b[32];
        std::snprintf(b, sizeof(b), "%.0f", v);
        return b;
    }

    // 틱 히스토그램 누적값 — 경계 0.04 초(40ms) 이하 · 0.2 초 이하 · 전체
    struct Ticks
    {
        double upTo40 = -1, upTo200 = -1, all = -1;
    };

    Ticks ReadTicks(const ServerSet& set, int mon)
    {
        const Metrics m = set.Read(mon);
        Ticks t;
        for (const auto& [k, v] : m)
        {
            if (k == "mmo_tick_duration_seconds_bucket{le=\"0.04\"}") t.upTo40 = v;
            if (k == "mmo_tick_duration_seconds_bucket{le=\"0.2\"}") t.upTo200 = v;
            if (k == "mmo_tick_duration_seconds_count") t.all = v;
        }
        return t;
    }

    // 로그에서 그 등급 줄 수 — spdlog 꼴 「[시각] [error] [파일:줄] 본문」(Logger.cpp set_pattern)
    int CountLevel(const std::string& log, const std::string& level, std::string& first)
    {
        int n = 0;
        const std::string tag = "] [" + level + "] ";
        for (size_t pos = log.find(tag); pos != std::string::npos; pos = log.find(tag, pos + 1))
        {
            if (++n <= 3)
            {
                const size_t start = log.rfind('\n', pos);
                const size_t end = log.find('\n', pos);
                first += "\n    " + log.substr(start == std::string::npos ? 0 : start + 1,
                                               (end == std::string::npos ? log.size() : end) - (start == std::string::npos ? 0 : start + 1));
            }
        }
        return n;
    }

    // 더미 i 의 이름 — ASCII 6글자(character_roster.name VARCHAR(6) · 와이어 CHAR_NAME_MAX_LEN 6). 한글 이름 칸은 귓속말 봇 시험이 본다
    std::string DummyName(int i)
    {
        char b[16];
        std::snprintf(b, sizeof(b), "QA%04d", i);
        return b;
    }

    // 더미 수만큼 이름 행 — 존은 번호를 들고 온 개발용 입장도 소유 표(character_roster)에서 이름·몸을 읽는다(EntryHandler.cpp readRoster).
    //   몸 = 판 1 · 부위 전부 0(외형 없음 — CharacterLookBlob.h). 빈 값이면 입장마다 「roster look unusable」 경고가 남는다
    bool SeedNames(const Db& db, int clients, std::string& err)
    {
        std::string sql = "INSERT INTO character_roster (character_id,account_id,slot,name,look) VALUES ";
        for (int i = 0; i < clients; ++i)
            sql += (i ? "," : "") + std::string("(") + std::to_string(DEV_BASE + i) + ",0,NULL,'" + DummyName(i) + "',X'010000000000')";
        sql += " ON DUPLICATE KEY UPDATE name=VALUES(name),look=VALUES(look),deleted_at=NULL;";
        return db.Exec(GAME_DB, sql, &err);
    }

    std::string IdList(const std::vector<long long>& ids)
    {
        std::string s;
        for (size_t k = 0; k < ids.size(); ++k)
            s += (k ? "," : "") + std::to_string(ids[k]);
        return s;
    }

    // 창고꾼 · 버리기꾼 · 정리꾼 · 포털꾼 — 캐릭터 행을 정한 자리(mapId)에 두고 가방 · 창고 줄을 지운 뒤 bag 의 줄만 심는다. 개발용 입장도 캐릭터 행과 가방 줄을 읽는다
    //   (DBWorker.cpp 캐릭터 행 → 가방 줄 · 조건 없음). 지난 실행이 남긴 창고 줄을 지워야 S5 의 「창고 금창약 = 맡김 − 찾음」이 0 에서 시작한다
    //   perSpot = 한 자리에 연달아 몇 명(창고꾼 1 · 버리기꾼 2 · 정리꾼 2 · 포털꾼 1) · mateStep = 그 자리의 둘째 사람부터 가로세로로 몇 칸씩 비켜 서나
    //   money = 돈 칸에 넣을 값 · -1 = 돈 칸을 안 건드린다(새 줄은 기본값 · 있던 줄은 그대로 — 포털꾼 전의 셋이 그렇게 심었다)
    bool SeedWorkers(const Db& db, const std::vector<long long>& ids, const int (*spots)[2], int spotCount, int perSpot, int mateStep,
                     const std::vector<SeedRow>& bag, int mapId, int64_t money, std::string& err)
    {
        if (ids.empty())
            return true;
        const bool setMoney = money >= 0;
        std::string chars, inv;
        for (size_t k = 0; k < ids.size(); ++k)
        {
            const int* spot = spots[(k / perSpot) % spotCount];
            const int aside = static_cast<int>(k % perSpot) * mateStep;
            chars += (k ? "," : "") + std::string("(") + std::to_string(ids[k]) + "," + std::to_string(spot[0] + aside) + "," + std::to_string(spot[1] + aside) + "," +
                     std::to_string(mapId) + ",-1" + (setMoney ? "," + std::to_string(money) : std::string()) + ")";
            for (const SeedRow& r : bag)
                inv += (inv.empty() ? "" : ",") + std::string("(") + std::to_string(ids[k]) + "," + std::to_string(r.slot) + "," + std::to_string(r.item) + "," + std::to_string(r.count) + ")";
        }
        const std::string sql =
            "DELETE FROM inventory WHERE character_id IN (" + IdList(ids) + ");\n"
            "INSERT INTO characters (character_id,x,y,map_id,hp" + std::string(setMoney ? ",money" : "") + ") VALUES " + chars +
            " ON DUPLICATE KEY UPDATE x=VALUES(x),y=VALUES(y),map_id=VALUES(map_id),hp=-1" + (setMoney ? ",money=VALUES(money)" : "") + ";\n"
            "INSERT INTO inventory (character_id,slot,item_id,count) VALUES " + inv + ";\n";
        return db.Exec(GAME_DB, sql, &err);
    }

    // 사냥꾼 — 맵 35 굴 끝 방(맵 0 고정인 SeedWorkers 와 따로). 도적 10레벨 · 그 레벨 시작 경험치 · 빈 가방 · 돈 0 — 한 자리에 한 명
    bool SeedHunters(const Db& db, const std::vector<long long>& ids, std::string& err)
    {
        if (ids.empty())
            return true;
        std::string chars;
        for (size_t k = 0; k < ids.size(); ++k)
        {
            const int* spot = HUNT_SPOTS[k % 6];
            chars += (k ? "," : "") + std::string("(") + std::to_string(ids[k]) + "," + std::to_string(spot[0]) + "," + std::to_string(spot[1]) + "," +
                     std::to_string(HUNT_MAP) + "," + std::to_string(HUNT_LEVEL) + "," + std::to_string(HUNT_EXP0) + "," + std::to_string(HUNT_JOB) + ",-1,0)";
        }
        const std::string sql =
            "DELETE FROM inventory WHERE character_id IN (" + IdList(ids) + ");\n"
            "INSERT INTO characters (character_id,x,y,map_id,level,exp,job,hp,money) VALUES " + chars +
            " ON DUPLICATE KEY UPDATE x=VALUES(x),y=VALUES(y),map_id=" + std::to_string(HUNT_MAP) + ",level=" + std::to_string(HUNT_LEVEL) + ",exp=" + std::to_string(HUNT_EXP0) +
            ",job=" + std::to_string(HUNT_JOB) + ",hp=-1,money=0;\n";
        return db.Exec(GAME_DB, sql, &err);
    }

    // 결투꾼 — 짝마다 맵 0 한 자리(DUEL_SPOTS) · 도전자(짝의 앞 사람)는 (x,y) 99레벨 · 응수자는 (x+3,y) 1레벨 · 도적 · 돈 100 · 금창약 셋.
    //   ids 는 더미 번호 차례 — k 짝수가 도전자(더미 매니저가 앞에서부터 둘씩 짝짓는 것과 같다). 홀로 남은 마지막 사람도 같은 자리에 둔다
    bool SeedDuelers(const Db& db, const std::vector<long long>& ids, std::string& err)
    {
        if (ids.empty())
            return true;
        std::string chars, inv;
        for (size_t k = 0; k < ids.size(); ++k)
        {
            const int* spot = DUEL_SPOTS[(k / 2) % 15];
            const bool challenger = (k % 2) == 0;
            chars += (k ? "," : "") + std::string("(") + std::to_string(ids[k]) + "," + std::to_string(spot[0] + (challenger ? 0 : DUEL_GAP)) + "," + std::to_string(spot[1]) +
                     ",0," + std::to_string(challenger ? DUEL_LEVEL_CHALLENGER : DUEL_LEVEL_ANSWERER) + "," + std::to_string(challenger ? DUEL_EXP_CHALLENGER : DUEL_EXP_ANSWERER) +
                     "," + std::to_string(DUEL_JOB) + ",-1," + std::to_string(DUEL_MONEY) + ")";
            inv += (k ? "," : "") + std::string("(") + std::to_string(ids[k]) + "," + std::to_string(SEED_SLOT) + "," + std::to_string(POTION) + "," + std::to_string(DUEL_POTIONS) + ")";
        }
        const std::string sql =
            "DELETE FROM inventory WHERE character_id IN (" + IdList(ids) + ");\n"
            "INSERT INTO characters (character_id,x,y,map_id,level,exp,job,hp,money) VALUES " + chars +
            " ON DUPLICATE KEY UPDATE x=VALUES(x),y=VALUES(y),map_id=0,level=VALUES(level),exp=VALUES(exp),job=VALUES(job),hp=-1,money=VALUES(money);\n"
            "INSERT INTO inventory (character_id,slot,item_id,count) VALUES " + inv + ";\n";
        return db.Exec(GAME_DB, sql, &err);
    }

    // ── 표 읽기(배후 이동 — 격리 사본에서) ──
    //   값 줄 = 첫 칸이 숫자(GameDataCsv 와 같은 규칙) · 끝의 CR 과 첫 줄 BOM 은 뗀다
    std::vector<std::vector<std::string>> CsvRows(const std::string& text)
    {
        std::vector<std::vector<std::string>> rows;
        size_t pos = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
        while (pos < text.size())
        {
            size_t end = text.find('\n', pos);
            if (end == std::string::npos)
                end = text.size();
            std::string line = text.substr(pos, end - pos);
            pos = end + 1;
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (line.empty() || line[0] < '0' || line[0] > '9')
                continue;
            std::vector<std::string> cells;
            size_t p = 0;
            for (;;)
            {
                const size_t comma = line.find(',', p);
                cells.push_back(line.substr(p, comma == std::string::npos ? std::string::npos : comma - p));
                if (comma == std::string::npos)
                    break;
                p = comma + 1;
            }
            rows.push_back(std::move(cells));
        }
        return rows;
    }

    // 이동 스킬 줄 — SkillTable.csv 에서 effect move · user player(빈 칸 포함) · job 1 인 첫 줄. 못 찾으면 id 0
    struct BlinkSkill
    {
        int id = 0, power = -1, cooldownMs = -1, costMp = -1, area = -1;
    };

    BlinkSkill ReadBlinkSkill(const std::string& table)
    {
        BlinkSkill s;
        for (const auto& c : CsvRows(table))
        {
            if (c.size() < 11 || c[3] != "move" || !(c[9].empty() || c[9] == "player") || c[10] != std::to_string(BLINK_JOB))
                continue;
            s.id = std::atoi(c[0].c_str());
            s.power = std::atoi(c[5].c_str());
            s.cooldownMs = std::atoi(c[6].c_str());
            s.costMp = std::atoi(c[7].c_str());
            s.area = std::atoi(c[8].c_str());
            return s;
        }
        return s;
    }

    // 몬스터 몸 반지름(9번째 칸 · 빈 칸 = 0) · 줄이 없으면 -1
    float ReadBodyRadius(const std::string& table, int monsterId)
    {
        for (const auto& c : CsvRows(table))
            if (c[0] == std::to_string(monsterId))
                return c.size() > 8 && !c[8].empty() ? static_cast<float>(std::atof(c[8].c_str())) : 0.0f;
        return -1.0f;
    }

    // 레벨 표 maxMp(6번째 칸) — level · job 줄. 없으면 -1
    int ReadMaxMp(const std::string& table, int level, int job)
    {
        for (const auto& c : CsvRows(table))
            if (c.size() >= 7 && c[0] == std::to_string(level) && c[6] == std::to_string(job))
                return std::atoi(c[5].c_str());
        return -1;
    }

    // 레벨 표 사본의 (직업, 레벨) 줄 — 시작 경험치 · 바탕 최대 체력 · 공격력 · 방어력(칸 = level,requiredExp,maxHp,attackPower,defense,maxMp,job).
    //   그 직업 줄이 없으면 직업 1 줄(LevelTable.csv 머리 주석 · 서버 CLevelTable 과 같은 규칙) · 못 찾으면 exp -1
    struct LevelBase
    {
        long long exp = -1;
        int maxHp = 0, attack = 0, defense = 0;
    };
    LevelBase ReadLevelBase(const std::string& table, int level, int job)
    {
        LevelBase fallback;
        for (const auto& c : CsvRows(table))
        {
            if (c.size() < 5 || c[0] != std::to_string(level))
                continue;
            const int rowJob = (c.size() >= 7 && !c[6].empty()) ? std::atoi(c[6].c_str()) : 1;
            const LevelBase b{ std::atoll(c[1].c_str()), std::atoi(c[2].c_str()), std::atoi(c[3].c_str()), std::atoi(c[4].c_str()) };
            if (rowJob == job)
                return b;
            if (rowJob == 1)
                fallback = b;
        }
        return fallback;
    }

    // 아이템 표 사본의 장비 줄 — 부위(0~4) · mods 의 add 합(공격력 · 방어력 · 최대 체력). 그 밖의 능력치 · add 아닌 항목이 끼면 other(더미 능력치 대조가 덜 보므로 Q1 전제 실패)
    //   칸 = itemId,name,tab,maxStack,healHp,icon,healMp,price,trade,look,slot,job,reqLevel,mods
    struct EquipMods
    {
        int part = -1;
        int attack = 0, defense = 0, maxHp = 0;
        bool other = false;
    };
    std::map<int32_t, EquipMods> ReadEquipMods(const std::string& table)
    {
        std::map<int32_t, EquipMods> out;
        for (const auto& c : CsvRows(table))
        {
            if (c.size() < 14 || c[2] != "equip")
                continue;
            EquipMods m;
            for (int p = 0; p < EQUIP_PART_COUNT; ++p)
                if (c[10] == EQUIP_PART_NAMES[p])
                    m.part = p;
            const std::string& t = c[13];
            size_t b = 0;
            while (b <= t.size())
            {
                const size_t e = t.find(';', b);
                const std::string item = t.substr(b, e == std::string::npos ? std::string::npos : e - b);
                const size_t a1 = item.find(':'), a2 = a1 == std::string::npos ? std::string::npos : item.find(':', a1 + 1);
                const std::string stat = item.substr(0, a1);
                const int v = a2 == std::string::npos ? 0 : std::atoi(item.c_str() + a2 + 1);
                if (a2 == std::string::npos || item.substr(a1 + 1, a2 - a1 - 1) != "add")
                    m.other = true;
                else if (stat == "attack")
                    m.attack += v;
                else if (stat == "defense")
                    m.defense += v;
                else if (stat == "max_hp")
                    m.maxHp += v;
                else
                    m.other = true;
                if (e == std::string::npos)
                    break;
                b = e + 1;
            }
            out[std::atoi(c[0].c_str())] = m;
        }
        return out;
    }

    // 장착꾼 — 맵 0 의 자리 다섯을 돌려 쓴다 · 차례 짝수 = A형(직업 1 · 10레벨) · 홀수 = B형(직업 2 · 5레벨) · 체력 · 마력 가득(-1) · 돈 0 · 쿨타임 · 버프 비움
    //   (지난 실행이 이 번호에 남긴 버프가 있으면 능력치 대조가 배수로 흔들린다). 가방 · 착용 줄은 EQUIP_BAG 만 — 사냥꾼 심기 꼴
    bool SeedEquippers(const Db& db, const std::vector<long long>& ids, long long expA, long long expB, std::string& err)
    {
        if (ids.empty())
            return true;
        std::string chars, inv;
        for (size_t k = 0; k < ids.size(); ++k)
        {
            const int* spot = EQUIP_SPOTS[k % EQUIP_SPOT_COUNT];
            const bool a = (k % 2) == 0;
            chars += (k ? "," : "") + std::string("(") + std::to_string(ids[k]) + "," + std::to_string(spot[0]) + "," + std::to_string(spot[1]) + ",0," +
                     std::to_string(a ? EQUIP_LEVEL_A : EQUIP_LEVEL_B) + "," + std::to_string(a ? expA : expB) + "," + std::to_string(a ? EQUIP_JOB_A : EQUIP_JOB_B) +
                     ",-1,-1,0,'','')";
            for (const SeedRow& r : EQUIP_BAG)
                inv += (inv.empty() ? "" : ",") + std::string("(") + std::to_string(ids[k]) + "," + std::to_string(r.slot) + "," + std::to_string(r.item) + "," + std::to_string(r.count) + ")";
        }
        const std::string sql =
            "DELETE FROM inventory WHERE character_id IN (" + IdList(ids) + ");\n"
            "INSERT INTO characters (character_id,x,y,map_id,level,exp,job,hp,mp,money,skill_cooldowns,buffs) VALUES " + chars +
            " ON DUPLICATE KEY UPDATE x=VALUES(x),y=VALUES(y),map_id=0,level=VALUES(level),exp=VALUES(exp),job=VALUES(job),hp=-1,mp=-1,money=0,skill_cooldowns='',buffs='';\n"
            "INSERT INTO inventory (character_id,slot,item_id,count) VALUES " + inv + ";\n";
        return db.Exec(GAME_DB, sql, &err);
    }

    // 배후꾼 k 번째의 자리 — 출현 구역 여섯 × 다섯 자리를 돌려 쓴다(서른 명 넘으면 겹쳐 선다 — 몬스터 뒤로 옮기면 곧 흩어진다)
    std::pair<double, double> BlinkSpot(size_t k)
    {
        const int* r = BLINK_REGIONS[(k / BLINK_SPOTS_PER_REGION) % 6];
        return { r[0] + 3.5 + 5.0 * static_cast<double>(k % BLINK_SPOTS_PER_REGION), r[1] + 8.5 };
    }

    // 배후꾼 — 맵 5 출현 구역 안 · 직업 1 · 20레벨 · 경험치 0 · 체력 · 마력 가득(-1) · 쿨타임 · 버프 비움(지난 실행이 남긴 쿨타임 · 마력을 지운다)
    bool SeedBlinkers(const Db& db, const std::vector<long long>& ids, std::string& err)
    {
        if (ids.empty())
            return true;
        std::string chars;
        char b[64];
        for (size_t k = 0; k < ids.size(); ++k)
        {
            const auto [x, y] = BlinkSpot(k);
            std::snprintf(b, sizeof(b), "%.1f,%.1f", x, y);
            chars += (k ? "," : "") + std::string("(") + std::to_string(ids[k]) + "," + b + "," + std::to_string(BLINK_MAP) + "," + std::to_string(BLINK_LEVEL) + ",0," +
                     std::to_string(BLINK_JOB) + ",-1,-1,'','')";
        }
        const std::string sql =
            "INSERT INTO characters (character_id,x,y,map_id,level,exp,job,hp,mp,skill_cooldowns,buffs) VALUES " + chars +
            " ON DUPLICATE KEY UPDATE x=VALUES(x),y=VALUES(y),map_id=VALUES(map_id),level=VALUES(level),exp=0,job=VALUES(job),hp=-1,mp=-1,skill_cooldowns='',buffs='';\n";
        return db.Exec(GAME_DB, sql, &err);
    }

    // 더미가 낸 배후꾼 장부 — mmo_dummy_blink_char{character="…",field="ok|x|y|mp"}
    struct BlinkView
    {
        double ok = -1, x = -1, y = -1, mp = -1;
    };

    std::map<long long, BlinkView> BlinkViews(const Metrics& m)
    {
        static const std::string PREFIX = "mmo_dummy_blink_char{character=\"";
        std::map<long long, BlinkView> out;
        for (const auto& [k, v] : m)
        {
            if (k.compare(0, PREFIX.size(), PREFIX) != 0)
                continue;
            const size_t idEnd = k.find('"', PREFIX.size());
            const size_t fieldAt = k.find("field=\"", idEnd);
            if (idEnd == std::string::npos || fieldAt == std::string::npos)
                continue;
            const long long who = std::atoll(k.substr(PREFIX.size(), idEnd - PREFIX.size()).c_str());
            const std::string field = k.substr(fieldAt + 7, k.find('"', fieldAt + 7) - (fieldAt + 7));
            BlinkView& view = out[who];
            if (field == "ok") view.ok = v;
            else if (field == "x") view.x = v;
            else if (field == "y") view.y = v;
            else if (field == "mp") view.mp = v;
        }
        return out;
    }

    int64_t DbInt(const Db& db, const std::string& sql)
    {
        const auto c = db.Row(GAME_DB, sql);
        return c.empty() ? -1 : std::atoll(c[0].c_str());
    }

    // 정리꾼마다 아이템별 합이 심은 그대로인 사람 수 — 모두의 합만 보면 한 사람의 것이 다른 사람에게 가도 맞아떨어진다
    std::string WholeBagSql(const std::string& ids, const std::vector<SeedRow>& bag)
    {
        std::map<int32_t, int> sum;
        for (const SeedRow& r : bag)
            sum[r.item] += r.count;
        std::string same;
        int total = 0;
        for (const auto& [item, count] : sum)
        {
            same += " AND SUM(IF(item_id=" + std::to_string(item) + ",count,0))=" + std::to_string(count);
            total += count;
        }
        return "SELECT COUNT(*) FROM (SELECT character_id FROM inventory WHERE character_id IN (" + ids + ") AND item_id<>0 GROUP BY character_id HAVING SUM(count)=" +
               std::to_string(total) + same + ") t;";
    }

    // DB 를 기다리는 조건 — 질의마다 mysql.exe 를 띄우므로 200ms 쉬며 본다
    bool WaitDb(const std::function<bool()>& pred, int ms)
    {
        return TestHelp::WaitUntil([&] {
            if (pred())
                return true;
            ::Sleep(200);
            return false;
        }, ms);
    }

    // ── 칸 장부 — (캐릭터 번호, 칸) → (아이템, 개수). 빈 칸은 없다 ──
    using Ledger = std::map<std::pair<long long, int>, std::pair<int, long long>>;

    // 더미가 아는 칸 — mmo_dummy_item_cell{character="…",slot="…",item="…"} 개수
    Ledger DummyLedger(const Metrics& m)
    {
        Ledger l;
        for (const auto& [k, v] : m)
        {
            long long who = 0;
            int slot = 0, item = 0;
            if (::sscanf_s(k.c_str(), "mmo_dummy_item_cell{character=\"%lld\",slot=\"%d\",item=\"%d\"}", &who, &slot, &item) == 3)
                l[{ who, slot }] = { item, static_cast<long long>(v) };
        }
        return l;
    }

    // DB 의 칸 — 같은 사람들의 가방 · 창고 줄 전부(착용 칸은 이 더미들이 안 쓴다 — 있으면 다른 줄로 드러난다)
    bool DbLedger(const Db& db, const std::string& ids, Ledger& out)
    {
        bool ok = false;
        const std::string text = db.Run(GAME_DB, "SELECT character_id,slot,item_id,count FROM inventory WHERE character_id IN (" + ids + ") AND item_id<>0 AND count>0;", ok);
        out.clear();
        size_t pos = 0;
        while (ok && pos < text.size())
        {
            size_t end = text.find('\n', pos);
            if (end == std::string::npos)
                end = text.size();
            long long who = 0, count = 0;
            int slot = 0, item = 0;
            if (::sscanf_s(text.substr(pos, end - pos).c_str(), "%lld\t%d\t%d\t%lld", &who, &slot, &item, &count) != 4)
                return false;
            out[{ who, slot }] = { item, count };
            pos = end + 1;
        }
        return ok;
    }

    // 다른 칸 수와 앞 셋(더미 / DB)
    int LedgerDiff(const Ledger& a, const Ledger& b, std::string& note)
    {
        Ledger keys = a;
        keys.insert(b.begin(), b.end());
        int diff = 0;
        for (const auto& [key, ignored] : keys)
        {
            const auto ia = a.find(key), ib = b.find(key);
            const std::pair<int, long long> va = ia == a.end() ? std::pair<int, long long>{} : ia->second;
            const std::pair<int, long long> vb = ib == b.end() ? std::pair<int, long long>{} : ib->second;
            if (va == vb)
                continue;
            if (++diff <= 3)
                note += " · " + std::to_string(key.first) + " 칸 " + std::to_string(key.second) + " 더미 " + std::to_string(va.first) + "x" + std::to_string(va.second) +
                        " / DB " + std::to_string(vb.first) + "x" + std::to_string(vb.second);
        }
        return diff;
    }

    int CountLines(const std::string& s)
    {
        int n = 0;
        for (char c : s)
            n += (c == '\n');
        return n;
    }
}

int main()
{
    const int clients = EnvInt("BOTTEST_QA_CLIENTS", 300);
    const int seconds = EnvInt("BOTTEST_QA_SEC", 120);

    Sandbox sb("dummy_qa");
    sb.Ini("MMOServerConfig.ini", "Zone", "AllowDevEnter", 1);   // 더미는 개발용 입장(번호 0 = 서버가 붙임 · DummyClient.cpp)
    sb.Ini("MMOStressConfig.ini", "Connection", "Port", sb.P().zone);
    sb.Ini("MMOStressConfig.ini", "Connection", "ClientCount", clients);
    sb.Ini("MMOStressConfig.ini", "Connection", "ClientsPerThread", clients);
    sb.Ini("MMOStressConfig.ini", "Monitor", "MonitorPort", sb.P().dummyMon);
    sb.Ini("MMOStressConfig.ini", "Test", "TestDurationSec", 0);   // 끝은 이 테스트가 정한다
    sb.Ini("MMOStressConfig.ini", "Scenario", "WhisperProbability", WHISPER_PCT);
    sb.Ini("MMOStressConfig.ini", "Test", "DevCharacterIdBase", std::to_string(DEV_BASE));
    const int whisperSec = seconds > WHISPER_STOP_BEFORE + 5 ? seconds - WHISPER_STOP_BEFORE : 5;
    sb.Ini("MMOStressConfig.ini", "Test", "WhisperForSec", whisperSec);
    sb.Ini("MMOStressConfig.ini", "Scenario", "StorageEveryN", STORAGE_EVERY_N);
    sb.Ini("MMOStressConfig.ini", "Scenario", "StorageProbability", STORAGE_PCT);
    sb.Ini("MMOStressConfig.ini", "Test", "StorageForSec", whisperSec);   // 귓속말과 같은 까닭 · 같은 값 — 창 끝 15초 전에 멈춰 대조를 읽을 때 길 위에 하나도 없게
    sb.Ini("MMOStressConfig.ini", "Scenario", "DiscardEveryN", DISCARD_EVERY_N);
    sb.Ini("MMOStressConfig.ini", "Scenario", "DiscardProbability", DISCARD_PROB);
    sb.Ini("MMOStressConfig.ini", "Test", "DiscardForSec", whisperSec);   // 같은 값 — 남은 15초 동안 줍기만 해 땅을 비운다
    sb.Ini("MMOStressConfig.ini", "Scenario", "SortEveryN", SORT_EVERY_N);
    sb.Ini("MMOStressConfig.ini", "Scenario", "SortProbability", SORT_PROB);
    sb.Ini("MMOStressConfig.ini", "Test", "SortForSec", whisperSec);   // 같은 값 — 남은 15초 동안 열린 거래를 취소하고 땅에 둔 것을 줍는다
    sb.Ini("MMOStressConfig.ini", "Scenario", "HuntEveryN", HUNT_EVERY_N);
    sb.Ini("MMOStressConfig.ini", "Scenario", "HuntMonsterId", HUNT_MONSTER);
    sb.Ini("MMOStressConfig.ini", "Scenario", "HuntDropItemId", HUNT_ITEM);
    sb.Ini("MMOStressConfig.ini", "Scenario", "HuntX0", HUNT_BOX_X0);
    sb.Ini("MMOStressConfig.ini", "Scenario", "HuntY0", HUNT_BOX_Y0);
    sb.Ini("MMOStressConfig.ini", "Scenario", "HuntX1", HUNT_BOX_X1);
    sb.Ini("MMOStressConfig.ini", "Scenario", "HuntY1", HUNT_BOX_Y1);
    sb.Ini("MMOStressConfig.ini", "Test", "HuntForSec", whisperSec);   // 같은 값 — 남은 15초 동안 줍기만 해 상자 안 땅을 비운다(막타 주인 우선 10초가 그 안에 풀린다)
    sb.Ini("MMOStressConfig.ini", "Scenario", "PortalEveryN", PORTAL_EVERY_N);
    sb.Ini("MMOStressConfig.ini", "Scenario", "PortalProbability", PORTAL_PROB);
    sb.Ini("MMOStressConfig.ini", "Scenario", "PortalGo", PORTAL_GO);
    sb.Ini("MMOStressConfig.ini", "Scenario", "PortalBack", PORTAL_BACK);
    sb.Ini("MMOStressConfig.ini", "Test", "PortalForSec", whisperSec);   // 같은 값 — 남은 15초 동안 걷던 것을 마치고 도착 자리에 선다(대조를 읽을 때 길 위에 하나도 없게)
    //   배후꾼 — 스킬 번호 · 쿨타임 · 사거리 · 내려설 거리는 격리 사본 표에서 읽는다(못 읽으면 스킬 번호 0 = 배후꾼 없음 → B0 이 실패)
    const BlinkSkill blink = ReadBlinkSkill(sb.ReadTable("SkillTable.csv"));
    const float blinkBoarRadius = ReadBodyRadius(sb.ReadTable("MonsterTable.csv"), BLINK_MONSTER);
    const int blinkMaxMp = ReadMaxMp(sb.ReadTable("LevelTable.csv"), BLINK_LEVEL, BLINK_JOB);
    const bool blinkTables = blink.id > 0 && blink.power >= 1 && blink.cooldownMs >= 0 && blink.costMp >= 0 && blink.area >= 1 && blinkBoarRadius >= 0 && blinkMaxMp > 0;
    sb.Ini("MMOStressConfig.ini", "Scenario", "BlinkEveryN", BLINK_EVERY_N);
    sb.Ini("MMOStressConfig.ini", "Scenario", "BlinkProbability", BLINK_PROB);
    sb.Ini("MMOStressConfig.ini", "Scenario", "BlinkSkillId", blinkTables ? blink.id : 0);
    sb.Ini("MMOStressConfig.ini", "Scenario", "BlinkCooldownMs", blinkTables ? blink.cooldownMs : 0);
    sb.Ini("MMOStressConfig.ini", "Scenario", "BlinkRange", blinkTables ? blink.area : 0);
    sb.Ini("MMOStressConfig.ini", "Scenario", "BlinkLandGapX100", blinkTables ? static_cast<int>(std::lround((blinkBoarRadius + blink.power) * 100.0f)) : 0);
    sb.Ini("MMOStressConfig.ini", "Test", "BlinkForSec", whisperSec);   // 같은 값 — 창 끝 15초 전에 멈춘다(대조를 읽을 때 길 위에 하나도 없게)
    AddIniKey(sb, "MMOStressConfig.ini", "Scenario", "EnhanceEveryN");   // 못 더하면 아래 sb.Ini 가 오류를 쌓아 「격리 폴더 준비」 칸이 빨갛다
    AddIniKey(sb, "MMOStressConfig.ini", "Scenario", "EnhanceProbability");
    AddIniKey(sb, "MMOStressConfig.ini", "Test", "EnhanceForSec");
    sb.Ini("MMOStressConfig.ini", "Scenario", "EnhanceEveryN", ENHANCE_EVERY_N);
    sb.Ini("MMOStressConfig.ini", "Scenario", "EnhanceProbability", ENHANCE_PROB);
    sb.Ini("MMOStressConfig.ini", "Test", "EnhanceForSec", whisperSec);   // 같은 값 — 창 끝 15초 전에 새 요청을 멈추고 기다리던 답만 받는다
    AddIniKey(sb, "MMOStressConfig.ini", "Scenario", "FriendEveryN");   // 강화꾼 키와 같은 까닭(Run/bin 의 INI 는 CP949 라 안 넣는다 · 기본값은 더미 코드의 0)
    AddIniKey(sb, "MMOStressConfig.ini", "Scenario", "FriendProbability");
    AddIniKey(sb, "MMOStressConfig.ini", "Test", "FriendForSec");
    sb.Ini("MMOStressConfig.ini", "Scenario", "FriendEveryN", FRIEND_EVERY_N);
    sb.Ini("MMOStressConfig.ini", "Scenario", "FriendProbability", FRIEND_PROB);
    sb.Ini("MMOStressConfig.ini", "Test", "FriendForSec", whisperSec);   // 같은 값 — 창 끝 15초 전에 멈춘다(대조를 읽을 때 길 위에 하나도 없게 · 멈춘 뒤 8초에 더미가 끝 상태를 견준다)
    AddIniKey(sb, "MMOStressConfig.ini", "Scenario", "DuelEveryN");   // 강화꾼 · 친구꾼 키와 같은 까닭(Run/bin 의 INI 는 CP949 라 안 넣는다 · 기본값은 더미 코드의 0)
    AddIniKey(sb, "MMOStressConfig.ini", "Scenario", "DuelProbability");
    AddIniKey(sb, "MMOStressConfig.ini", "Test", "DuelForSec");
    sb.Ini("MMOStressConfig.ini", "Scenario", "DuelEveryN", DUEL_EVERY_N);
    sb.Ini("MMOStressConfig.ini", "Scenario", "DuelProbability", DUEL_PROB);
    AddIniKey(sb, "MMOStressConfig.ini", "Scenario", "EquipEveryN");   // 강화꾼 · 친구꾼 · 결투꾼 키와 같은 까닭(Run/bin 의 INI 는 CP949 라 안 넣는다 · 기본값은 더미 코드의 0)
    AddIniKey(sb, "MMOStressConfig.ini", "Scenario", "EquipProbability");
    AddIniKey(sb, "MMOStressConfig.ini", "Test", "EquipForSec");
    sb.Ini("MMOStressConfig.ini", "Scenario", "EquipEveryN", EQUIP_EVERY_N);
    sb.Ini("MMOStressConfig.ini", "Scenario", "EquipProbability", EQUIP_PROB);
    sb.Ini("MMOStressConfig.ini", "Test", "EquipForSec", whisperSec);   // 같은 값 — 창 끝 15초 전에 새 요청을 멈추고 기다리던 답만 받는다(대조를 읽을 때 길 위에 하나도 없게)
    sb.Ini("MMOStressConfig.ini", "Test", "DuelForSec", whisperSec);   // 같은 값 — 창 끝 15초 전에 새 신청 · 일부러 끊기를 멈추고 열린 결투만 바닥까지 친다(대조를 읽을 때 열린 결투 · 신청 0)
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty(), "격리 폴더 준비 — 더미 " + std::to_string(clients) + "명 · " + std::to_string(seconds) + "초");

    Db db;
    std::string seedErr;
    Check(SeedNames(db, clients, seedErr), "더미 이름 행 " + std::to_string(clients) + "개 심기 (" + DummyName(0) + "~) " + seedErr);

    // F0 — 지난 실행의 친구 줄을 지운다(더미 번호 대역 · 주인 · 친구 둘 다). 남으면 입장 목록이 장부와 달라 F6 · F9 가 흔들린다. 지나간 양 = 지운 줄 수
    const std::string friendRange = "BETWEEN " + std::to_string(DEV_BASE) + " AND " + std::to_string(DEV_BASE + clients - 1);
    const std::string friendWhere = " WHERE character_id " + friendRange + " OR friend_id " + friendRange + ";";
    const int64_t friendBefore = DbInt(db, "SELECT COUNT(*) FROM character_friend" + friendWhere);
    std::string friendErr;
    const bool friendCleared = db.Exec(GAME_DB, "DELETE FROM character_friend" + friendWhere, &friendErr);
    const int64_t friendLeft = DbInt(db, "SELECT COUNT(*) FROM character_friend" + friendWhere);
    Check(friendCleared && friendBefore >= 0 && friendLeft == 0,
          "F0 지난 친구 줄 지움 — 지운 줄 " + S(static_cast<double>(friendBefore)) + " · 남은 줄 " + S(static_cast<double>(friendLeft)) + " (기대 0 · -1 = 못 읽음) " + friendErr);
    //   친구꾼 = 더미 번호 N−4 · 2N−4 … (더미 매니저와 같은 규칙 · 300명 · N 10 이면 6 · 16 … 296)
    std::vector<long long> friendIds;
    for (int i = FRIEND_EVERY_N - 4; i < clients; i += FRIEND_EVERY_N)
        friendIds.push_back(DEV_BASE + i);
    const int friendWorkers = static_cast<int>(friendIds.size());
    const std::string friendList = friendWorkers > 0 ? IdList(friendIds) : std::string("0");

    // 창고꾼 = 더미 번호 0 · N · 2N … (더미가 같은 규칙으로 자기 몫을 정한다 — DummyManager)
    std::vector<long long> workerIds;
    for (int i = 0; i < clients; i += STORAGE_EVERY_N)
        workerIds.push_back(DEV_BASE + i);
    const int workers = static_cast<int>(workerIds.size());
    const std::string workerList = IdList(workerIds);
    std::string storageErr;
    const bool storageSeeded = SeedWorkers(db, workerIds, KEEPER_SPOTS, 3, 1, 0, POTION_BAG, 0, -1, storageErr);
    const int64_t seededSum = DbInt(db, "SELECT COALESCE(SUM(count),0) FROM inventory WHERE character_id IN (" + workerList + ") AND item_id=" + std::to_string(POTION) + ";");
    const int64_t seededRows = DbInt(db, "SELECT COUNT(*) FROM inventory WHERE character_id IN (" + workerList + ");");
    Check(storageSeeded && seededSum == static_cast<int64_t>(workers) * POTIONS && seededRows == workers,
          "창고꾼 " + std::to_string(workers) + "명 심기 — 주모 곁 자리 · 가방 금창약 합 " + S(static_cast<double>(seededSum)) + " · 줄 " + S(static_cast<double>(seededRows)) +
          " (기대 " + std::to_string(workers * POTIONS) + " · " + std::to_string(workers) + ") " + storageErr);

    // 버리기꾼 = 더미 번호 N/2 · N + N/2 … — 앞에서부터 둘씩 짝(같은 자리)
    std::vector<long long> discardIds;
    for (int i = DISCARD_EVERY_N / 2; i < clients; i += DISCARD_EVERY_N)
        discardIds.push_back(DEV_BASE + i);
    const int discarders = static_cast<int>(discardIds.size());
    const std::string discardList = IdList(discardIds);
    std::string discardErr;
    const bool discardSeeded = discarders >= 2 && SeedWorkers(db, discardIds, DISCARD_SPOTS, DISCARD_SPOT_COUNT, 2, 0, POTION_BAG, 0, -1, discardErr);
    const int64_t discardSum = discardSeeded ? DbInt(db, "SELECT COALESCE(SUM(count),0) FROM inventory WHERE character_id IN (" + discardList + ") AND item_id=" + std::to_string(POTION) + ";") : -1;
    Check(discardSeeded && discardSum == static_cast<int64_t>(discarders) * POTIONS,
          "버리기꾼 " + std::to_string(discarders) + "명 심기 — 둘씩 같은 자리 · 가방 금창약 합 " + S(static_cast<double>(discardSum)) + " (기대 " + std::to_string(discarders * POTIONS) + ") " + discardErr);

    // 정리꾼 = 더미 번호 N/4 · N + N/4 … — 앞에서부터 둘씩 짝(앞 사람이 거래를 신청한다)
    std::vector<long long> sortIds;
    for (int i = SORT_EVERY_N / 4; i < clients; i += SORT_EVERY_N)
        sortIds.push_back(DEV_BASE + i);
    const int sorters = static_cast<int>(sortIds.size());
    const std::string sortList = IdList(sortIds);
    const std::string sortWholeSql = WholeBagSql(sortList, SORT_BAG);
    std::string sortErr;
    const bool sortSeeded = sorters >= 2 && SeedWorkers(db, sortIds, SORT_SPOTS, SORT_SPOT_COUNT, 2, SORT_MATE_STEP, SORT_BAG, 0, -1, sortErr);
    const int64_t sortRows = sortSeeded ? DbInt(db, "SELECT COUNT(*) FROM inventory WHERE character_id IN (" + sortList + ");") : -1;
    const int64_t sortWhole = sortSeeded ? DbInt(db, sortWholeSql) : -1;
    const int64_t sortRowsWant = static_cast<int64_t>(sorters) * static_cast<int64_t>(SORT_BAG.size());
    Check(sortSeeded && sortRows == sortRowsWant && sortWhole == sorters,
          "G0 정리꾼 " + std::to_string(sorters) + "명 심기 — 둘씩 손 닿는 자리 · 가방 줄 " + S(static_cast<double>(sortRows)) + " (기대 " + S(static_cast<double>(sortRowsWant)) +
          ") · 아이템별 합이 맞는 사람 " + S(static_cast<double>(sortWhole)) + " (기대 " + std::to_string(sorters) + ") " + sortErr);

    // 사냥꾼 = 더미 번호 N×3/4 · N + N×3/4 … (300명 · N 50 이면 37 · 87 · 137 · 187 · 237 · 287)
    std::vector<long long> huntIds;
    for (int i = HUNT_EVERY_N * 3 / 4; i < clients; i += HUNT_EVERY_N)
        huntIds.push_back(DEV_BASE + i);
    const int hunters = static_cast<int>(huntIds.size());
    const std::string huntList = hunters > 0 ? IdList(huntIds) : std::string("0");
    std::string huntErr;
    const bool huntSeeded = hunters >= 1 && SeedHunters(db, huntIds, huntErr);
    const int64_t huntRows = huntSeeded ? DbInt(db, "SELECT COUNT(*) FROM characters WHERE character_id IN (" + huntList + ") AND map_id=" + std::to_string(HUNT_MAP) +
                                                    " AND level=" + std::to_string(HUNT_LEVEL) + " AND job=" + std::to_string(HUNT_JOB) + ";") : -1;
    const int64_t huntInv = huntSeeded ? DbInt(db, "SELECT COUNT(*) FROM inventory WHERE character_id IN (" + huntList + ");") : -1;
    Check(huntSeeded && huntRows == hunters && huntInv == 0,
          "H0 사냥꾼 " + std::to_string(hunters) + "명 심기 — 맵 35 굴 끝 방 · 도적 10레벨 줄 " + S(static_cast<double>(huntRows)) + " (기대 " + std::to_string(hunters) +
          ") · 가방 줄 " + S(static_cast<double>(huntInv)) + " (기대 0)" + (hunters >= 1 ? "" : " · 더미 수를 38 이상으로") + " " + huntErr);

    // 포털꾼 = 더미 번호 N−1 · 2N−1 … (300명 · N 10 이면 9 · 19 … 299) — 모두 맵 35 의 823 도착 자리 (23,9) · 금창약 10 · 돈 4321
    std::vector<long long> portalIds;
    for (int i = PORTAL_EVERY_N - 1; i < clients; i += PORTAL_EVERY_N)
        portalIds.push_back(DEV_BASE + i);
    const int portalers = static_cast<int>(portalIds.size());
    const std::string portalList = portalers > 0 ? IdList(portalIds) : std::string("0");
    std::string portalErr;
    const bool portalSeeded = portalers >= 1 && SeedWorkers(db, portalIds, PORTAL_SPOTS, 1, 1, 0, POTION_BAG, PORTAL_MAP_UP, PORTAL_MONEY, portalErr);
    const auto portalSeedRow = portalSeeded ? db.Row(GAME_DB,
        "SELECT (SELECT COUNT(*) FROM characters WHERE character_id IN (" + portalList + ") AND map_id=" + std::to_string(PORTAL_MAP_UP) + " AND ABS(x-" +
        std::to_string(PORTAL_SPOTS[0][0]) + ")<0.01 AND ABS(y-" + std::to_string(PORTAL_SPOTS[0][1]) + ")<0.01),"
        "(SELECT COALESCE(SUM(count),0) FROM inventory WHERE character_id IN (" + portalList + ") AND item_id=" + std::to_string(POTION) + "),"
        "(SELECT COALESCE(SUM(money),0) FROM characters WHERE character_id IN (" + portalList + "));") : std::vector<std::string>{};
    const int64_t pSeedRows = portalSeedRow.size() == 3 ? std::atoll(portalSeedRow[0].c_str()) : -1;
    const int64_t pSeedPotions = portalSeedRow.size() == 3 ? std::atoll(portalSeedRow[1].c_str()) : -1;
    const int64_t pSeedMoney = portalSeedRow.size() == 3 ? std::atoll(portalSeedRow[2].c_str()) : -1;
    Check(portalSeeded && pSeedRows == portalers && pSeedPotions == static_cast<int64_t>(portalers) * POTIONS && pSeedMoney == static_cast<int64_t>(portalers) * PORTAL_MONEY,
          "P0 포털꾼 " + std::to_string(portalers) + "명 심기 — 맵 35 (23,9) 줄 " + S(static_cast<double>(pSeedRows)) + " · 금창약 합 " + S(static_cast<double>(pSeedPotions)) +
          " · 돈 합 " + S(static_cast<double>(pSeedMoney)) + " (기대 " + std::to_string(portalers) + " · " + std::to_string(portalers * POTIONS) + " · " +
          S(static_cast<double>(portalers * PORTAL_MONEY)) + ")" + (portalers >= 1 ? "" : " · 더미 수를 10 이상으로") + " " + portalErr);

    // 배후꾼 = 더미 번호 N−2 · 2N−2 … (300명 · N 10 이면 8 · 18 … 298) — 맵 5 출현 구역 안 · 직업 1 · 20레벨
    std::vector<long long> blinkIds;
    for (int i = BLINK_EVERY_N - 2; i < clients; i += BLINK_EVERY_N)
        blinkIds.push_back(DEV_BASE + i);
    const int blinkers = static_cast<int>(blinkIds.size());
    const std::string blinkList = blinkers > 0 ? IdList(blinkIds) : std::string("0");
    std::string blinkErr;
    const bool blinkSeeded = blinkers >= 1 && SeedBlinkers(db, blinkIds, blinkErr);
    const int64_t bSeedRows = blinkSeeded ? DbInt(db, "SELECT COUNT(*) FROM characters WHERE character_id IN (" + blinkList + ") AND map_id=" + std::to_string(BLINK_MAP) +
                                                      " AND level=" + std::to_string(BLINK_LEVEL) + " AND job=" + std::to_string(BLINK_JOB) + " AND mp=-1;") : -1;
    Check(blinkTables && blinkSeeded && bSeedRows == blinkers,
          "B0 배후꾼 " + std::to_string(blinkers) + "명 심기 — 맵 5 출현 구역 안 · 직업 1 · 20레벨 · 마력 가득 줄 " + S(static_cast<double>(bSeedRows)) + " (기대 " + std::to_string(blinkers) +
          ") · 표에서 읽은 이동 스킬 " + std::to_string(blink.id) + "(power " + std::to_string(blink.power) + " · 쿨타임 " + std::to_string(blink.cooldownMs) + "ms · 마력 " +
          std::to_string(blink.costMp) + " · 사거리 " + std::to_string(blink.area) + ") · 멧돼지 몸 반지름 " + std::to_string(blinkBoarRadius) + " · 20레벨 최대 마력 " +
          std::to_string(blinkMaxMp) + (blinkTables ? "" : " · ★ 표를 못 읽음") + (blinkers >= 1 ? "" : " · 더미 수를 9 이상으로") + " " + blinkErr);

    // 강화꾼 = 더미 번호 N×3/4 · N + N×3/4 … 에서 사냥꾼(번호 % 50 == 37)을 뺀 것 — 더미 매니저와 같은 규칙(사냥꾼 갈래가 먼저다 · DummyManager.cpp)
    std::vector<long long> enhanceIds;
    for (int i = ENHANCE_EVERY_N * 3 / 4; i < clients; i += ENHANCE_EVERY_N)
        if (i % HUNT_EVERY_N != HUNT_EVERY_N * 3 / 4)
            enhanceIds.push_back(DEV_BASE + i);
    const int enhancers = static_cast<int>(enhanceIds.size());
    const std::string enhanceList = enhancers > 0 ? IdList(enhanceIds) : std::string("0");
    std::string enhanceErr;
    const bool enhanceSeeded = enhancers >= 1 && SeedWorkers(db, enhanceIds, ENHANCE_SPOTS, ENHANCE_SPOT_COUNT, 1, 0, ENHANCE_BAG, 0, ENHANCE_MONEY, enhanceErr);
    const auto enhanceSeedRow = enhanceSeeded ? db.Row(GAME_DB,
        "SELECT (SELECT COUNT(*) FROM inventory WHERE character_id IN (" + enhanceList + ") AND item_id<>0),"
        "(SELECT COALESCE(SUM(enhance),0) FROM inventory WHERE character_id IN (" + enhanceList + ")),"
        "(SELECT COALESCE(SUM(money),0) FROM characters WHERE character_id IN (" + enhanceList + "));") : std::vector<std::string>{};
    const int64_t eSeedRows = enhanceSeedRow.size() == 3 ? std::atoll(enhanceSeedRow[0].c_str()) : -1;
    const int64_t eSeedEnh = enhanceSeedRow.size() == 3 ? std::atoll(enhanceSeedRow[1].c_str()) : -1;
    const int64_t eSeedMoney = enhanceSeedRow.size() == 3 ? std::atoll(enhanceSeedRow[2].c_str()) : -1;
    const int64_t eRowsWant = static_cast<int64_t>(enhancers) * static_cast<int64_t>(ENHANCE_BAG.size());
    Check(enhanceSeeded && eSeedRows == eRowsWant && eSeedEnh == 0 && eSeedMoney == static_cast<int64_t>(enhancers) * ENHANCE_MONEY,
          "E0 강화꾼 " + std::to_string(enhancers) + "명 심기 — 대장장이 곁 · 줄 " + S(static_cast<double>(eSeedRows)) + " (기대 " + S(static_cast<double>(eRowsWant)) +
          " = 강화꾼 × 6) · 단계 합 " + S(static_cast<double>(eSeedEnh)) + " (기대 0) · 돈 합 " + S(static_cast<double>(eSeedMoney)) + " (기대 " +
          S(static_cast<double>(enhancers) * ENHANCE_MONEY) + " = 강화꾼 × 2,000,000)" + (enhancers >= 1 ? "" : " · 더미 수를 8 이상으로") + " " + enhanceErr);

    // 결투꾼 = 더미 번호 3 · N + 3 … — 더미 매니저와 같은 규칙(위 일꾼 갈래 어느 것과도 안 겹쳐 빼는 번호가 없다 · DummyManager.cpp). 앞에서부터 둘씩 짝
    std::vector<long long> duelIds;
    for (int i = 3; i < clients; i += DUEL_EVERY_N)
        duelIds.push_back(DEV_BASE + i);
    const int duelers = static_cast<int>(duelIds.size());
    const int duelPairs = duelers / 2;
    std::vector<long long> duelChallengerIds, duelAnswererIds;
    for (int k = 0; k < duelPairs * 2; ++k)
        (k % 2 == 0 ? duelChallengerIds : duelAnswererIds).push_back(duelIds[k]);
    const std::string duelList = duelers > 0 ? IdList(duelIds) : std::string("0");
    const std::string duelChallengerList = duelPairs > 0 ? IdList(duelChallengerIds) : std::string("0");
    const std::string duelAnswererList = duelPairs > 0 ? IdList(duelAnswererIds) : std::string("0");
    std::string duelErr;
    const bool duelSeeded = duelPairs >= 1 && SeedDuelers(db, duelIds, duelErr);
    //   심은 값 그대로인 사람 — 도전자(99레벨 · 그 경험치) · 응수자(1레벨 · 0) · 도적 · 맵 0 · 돈 100 · 금창약 셋(한 칸)
    const std::string duelSameSql = "SELECT "
        "(SELECT COUNT(*) FROM characters WHERE character_id IN (" + duelChallengerList + ") AND level=" + std::to_string(DUEL_LEVEL_CHALLENGER) + " AND exp=" +
        std::to_string(DUEL_EXP_CHALLENGER) + " AND job=" + std::to_string(DUEL_JOB) + " AND map_id=0 AND money=" + std::to_string(DUEL_MONEY) + "),"
        "(SELECT COUNT(*) FROM characters WHERE character_id IN (" + duelAnswererList + ") AND level=" + std::to_string(DUEL_LEVEL_ANSWERER) + " AND exp=" +
        std::to_string(DUEL_EXP_ANSWERER) + " AND job=" + std::to_string(DUEL_JOB) + " AND map_id=0 AND money=" + std::to_string(DUEL_MONEY) + "),"
        "(SELECT COUNT(*) FROM inventory WHERE character_id IN (" + duelList + ") AND slot=" + std::to_string(SEED_SLOT) + " AND item_id=" + std::to_string(POTION) +
        " AND count=" + std::to_string(DUEL_POTIONS) + "),"
        "(SELECT COUNT(*) FROM inventory WHERE character_id IN (" + duelList + ") AND item_id<>0 AND count>0);";
    const auto duelSeedRow = duelSeeded ? db.Row(GAME_DB, duelSameSql) : std::vector<std::string>{};
    const int64_t duSeedC = duelSeedRow.size() == 4 ? std::atoll(duelSeedRow[0].c_str()) : -1;
    const int64_t duSeedA = duelSeedRow.size() == 4 ? std::atoll(duelSeedRow[1].c_str()) : -1;
    const int64_t duSeedPot = duelSeedRow.size() == 4 ? std::atoll(duelSeedRow[2].c_str()) : -1;
    const int64_t duSeedRows = duelSeedRow.size() == 4 ? std::atoll(duelSeedRow[3].c_str()) : -1;
    Check(duelSeeded && duSeedC == duelPairs && duSeedA == duelPairs && duSeedPot == duelers && duSeedRows == duelers,
          "DU0 결투꾼 " + std::to_string(duelers) + "명(짝 " + std::to_string(duelPairs) + ") 심기 — 99레벨 도전자 " + S(static_cast<double>(duSeedC)) + " · 1레벨 응수자 " +
          S(static_cast<double>(duSeedA)) + " (기대 " + std::to_string(duelPairs) + " · " + std::to_string(duelPairs) + ") · 금창약 셋 줄 " + S(static_cast<double>(duSeedPot)) +
          " · 가방 줄 " + S(static_cast<double>(duSeedRows)) + " (기대 " + std::to_string(duelers) + " · " + std::to_string(duelers) + ")" +
          (duelPairs >= 1 ? "" : " · 더미 수를 14 이상으로") + " " + duelErr);

    // 장착꾼 = 더미 번호 4 · N + 4 … — 더미 매니저와 같은 규칙(위 일꾼 갈래 어느 것과도 안 겹쳐 빼는 번호가 없다 · DummyManager.cpp). 차례 짝수 = A형
    std::vector<long long> equipIds, equipAIds, equipBIds;
    for (int i = 4; i < clients; i += EQUIP_EVERY_N)
        equipIds.push_back(DEV_BASE + i);
    for (size_t k = 0; k < equipIds.size(); ++k)
        (k % 2 == 0 ? equipAIds : equipBIds).push_back(equipIds[k]);
    const int equippers = static_cast<int>(equipIds.size());
    const std::string equipList = equippers > 0 ? IdList(equipIds) : std::string("0");
    const LevelBase eqBaseA = ReadLevelBase(sb.ReadTable("LevelTable.csv"), EQUIP_LEVEL_A, EQUIP_JOB_A);
    const LevelBase eqBaseB = ReadLevelBase(sb.ReadTable("LevelTable.csv"), EQUIP_LEVEL_B, EQUIP_JOB_B);
    std::string equipErr;
    const bool equipSeeded = equippers >= 1 && eqBaseA.exp >= 0 && eqBaseB.exp >= 0 && SeedEquippers(db, equipIds, eqBaseA.exp, eqBaseB.exp, equipErr);
    const std::string eqAList = equipAIds.empty() ? std::string("0") : IdList(equipAIds), eqBList = equipBIds.empty() ? std::string("0") : IdList(equipBIds);
    const auto equipSeedRow = equipSeeded ? db.Row(GAME_DB,
        "SELECT (SELECT COUNT(*) FROM inventory WHERE character_id IN (" + equipList + ") AND item_id<>0 AND count>0),"
        "(SELECT COUNT(*) FROM characters WHERE character_id IN (" + eqAList + ") AND job=" + std::to_string(EQUIP_JOB_A) + " AND level=" + std::to_string(EQUIP_LEVEL_A) + " AND map_id=0),"
        "(SELECT COUNT(*) FROM characters WHERE character_id IN (" + eqBList + ") AND job=" + std::to_string(EQUIP_JOB_B) + " AND level=" + std::to_string(EQUIP_LEVEL_B) + " AND map_id=0);")
        : std::vector<std::string>{};
    const int64_t qSeedRows = equipSeedRow.size() == 3 ? std::atoll(equipSeedRow[0].c_str()) : -1;
    const int64_t qSeedA = equipSeedRow.size() == 3 ? std::atoll(equipSeedRow[1].c_str()) : -1;
    const int64_t qSeedB = equipSeedRow.size() == 3 ? std::atoll(equipSeedRow[2].c_str()) : -1;
    const int64_t qRowsWant = static_cast<int64_t>(equippers) * static_cast<int64_t>(EQUIP_BAG.size());
    Check(equipSeeded && qSeedRows == qRowsWant && qSeedA == static_cast<int64_t>(equipAIds.size()) && qSeedB == static_cast<int64_t>(equipBIds.size()),
          "Q0 장착꾼 " + std::to_string(equippers) + "명 심기 — 가방 · 착용 줄 " + S(static_cast<double>(qSeedRows)) + " (기대 " + S(static_cast<double>(qRowsWant)) + " = 장착꾼 × " +
          std::to_string(EQUIP_BAG.size()) + ") · A형(직업 1 · 10레벨) " + S(static_cast<double>(qSeedA)) + " · B형(직업 2 · 5레벨) " + S(static_cast<double>(qSeedB)) + " (기대 " +
          std::to_string(equipAIds.size()) + " · " + std::to_string(equipBIds.size()) + ") · 사본 레벨 표 시작 경험치 " + S(static_cast<double>(eqBaseA.exp)) + " · " +
          S(static_cast<double>(eqBaseB.exp)) + (equippers >= 1 ? "" : " · 더미 수를 5 이상으로") + " " + equipErr);

    ServerSet set(sb);
    const int mon = sb.P().zoneMon;
    const int dmon = sb.P().dummyMon;
    const int wmon = sb.P().worldMon;
    const bool worldUp = set.Start(WORLD, wmon);
    const bool zoneUp = worldUp && set.Start(ZONE, mon, 30000);
    const bool dummyUp = zoneUp && set.Start(DUMMY, dmon, 20000);
    Check(worldUp && zoneUp && dummyUp, "월드 · 존 서버 · 더미 기동");
    if (!worldUp || !zoneUp || !dummyUp)
    {
        sb.Keep();
        return TestHelp::Finish("bot_dummy_qa");
    }

    // 다 들어올 때까지(램프업) — 판정 창은 그 뒤부터. 기동 · 입장의 무거운 틱을 창에서 뺀다
    const bool allIn = TestHelp::WaitUntil([&] { return set.Metric(mon, "mmo_players_ingame", 0) >= clients || !set.Alive(ZONE); }, 60000);
    Check(allIn && set.Alive(ZONE), "더미 다 들어옴 — 게임 안 " + S(set.Metric(mon, "mmo_players_ingame")) + "명 (기대 " + std::to_string(clients) + ")");

    // 전제 — 귓속말 칸이 헛통과(전부 「없음」 실패로 맞아떨어짐)하지 않게: 월드에 존이 붙었고 명부에 더미가 다 있다
    const bool ledger = TestHelp::WaitUntil([&] { return set.Metric(wmon, "mmo_world_zones", 0) == 1 && set.Metric(wmon, "mmo_world_online", 0) >= clients; }, 15000);
    Check(ledger, "전제 — 월드에 존 " + S(set.Metric(wmon, "mmo_world_zones")) + " · 명부 " + S(set.Metric(wmon, "mmo_world_online")) + "명 (기대 1 · " + std::to_string(clients) + ")");

    // S1 전제 — 창고꾼이 주모를 찾았다(등장 엔트리의 NPC 2 액터 번호). 못 찾은 창고꾼은 요청을 안 보내 아래 창고 칸이 「0 = 0」으로 헛통과한다.
    //   더미가 센 창고꾼 수도 시험이 정한 수와 맞아야 한다 — 설정 키를 못 읽으면 둘 다 0 으로 맞아떨어진다
    const bool keeperSeen = TestHelp::WaitUntil([&] { return set.Metric(dmon, "mmo_dummy_storage_keeper_seen_total", 0) >= workers; }, 15000);
    const double dWorkers = set.Metric(dmon, "mmo_dummy_storage_workers");
    Check(keeperSeen && dWorkers == workers,
          "S1 전제 — 더미가 센 창고꾼 " + S(dWorkers) + " · 주모를 찾은 창고꾼 " + S(set.Metric(dmon, "mmo_dummy_storage_keeper_seen_total")) +
          " (기대 " + std::to_string(workers) + " · " + std::to_string(workers) + ")");

    // D1 전제 — 더미가 센 버리기꾼 수(설정 키를 못 읽으면 0 — 아래 버리기 칸이 「0 = 0」으로 헛통과한다)
    const double dDiscarders = set.Metric(dmon, "mmo_dummy_discard_workers");
    Check(dDiscarders == discarders, "D1 전제 — 더미가 센 버리기꾼 " + S(dDiscarders) + " (기대 " + std::to_string(discarders) + ")");

    // G1 전제 — 더미가 센 정리꾼 수(같은 까닭)
    const double dSorters = set.Metric(dmon, "mmo_dummy_sort_workers");
    Check(dSorters == sorters, "G1 전제 — 더미가 센 정리꾼 " + S(dSorters) + " (기대 " + std::to_string(sorters) + ")");

    // H1 전제 — 더미가 센 사냥꾼 수 · 뱀(5)을 본 사냥꾼 수(등장 엔트리). 못 보면 아래 사냥 칸이 「0 = 0」으로 헛통과한다
    const bool huntersSaw = TestHelp::WaitUntil([&] { return set.Metric(dmon, "mmo_dummy_hunt_seen_total", 0) >= hunters; }, 15000);
    const double dHunters = set.Metric(dmon, "mmo_dummy_hunt_workers");
    const double dHuntSeen = set.Metric(dmon, "mmo_dummy_hunt_seen_total");
    Check(huntersSaw && dHunters == hunters && dHuntSeen == hunters,
          "H1 전제 — 더미가 센 사냥꾼 " + S(dHunters) + " · 뱀(5)을 본 사냥꾼 " + S(dHuntSeen) + " (기대 " + std::to_string(hunters) + " · " + std::to_string(hunters) + ")");

    // P1 전제 — 더미가 센 포털꾼 수 · 표 읽음 · 처음 들어온 맵. 표를 못 읽거나 심기가 어긋나면 아래 포털 칸이 「0 = 0」으로 헛통과한다
    const std::string upLabel = "{map=\"" + std::to_string(PORTAL_MAP_UP) + "\"}", downLabel = "{map=\"" + std::to_string(PORTAL_MAP_DOWN) + "\"}";
    const bool portalersIn = TestHelp::WaitUntil([&] { return set.Metric(dmon, "mmo_dummy_portal_entered_total" + upLabel, 0) >= portalers; }, 15000);
    const double dPortalers = set.Metric(dmon, "mmo_dummy_portal_workers"), dPortalTable = set.Metric(dmon, "mmo_dummy_portal_table_ok");
    const double dEnterUp = set.Metric(dmon, "mmo_dummy_portal_entered_total" + upLabel), dEnterDown = set.Metric(dmon, "mmo_dummy_portal_entered_total" + downLabel);
    const double dEnterOther = set.Metric(dmon, "mmo_dummy_portal_entered_total{map=\"other\"}");
    Check(portalersIn && dPortalers == portalers && dPortalTable == 1 && dEnterUp == portalers && dEnterDown == 0 && dEnterOther == 0,
          "P1 전제 — 더미가 센 포털꾼 " + S(dPortalers) + " · 표 읽음 " + S(dPortalTable) + " · 처음 들어온 맵 35 " + S(dEnterUp) + " · 36 " + S(dEnterDown) + " · 그 밖 " + S(dEnterOther) +
          " (기대 " + std::to_string(portalers) + " · 1 · " + std::to_string(portalers) + " · 0 · 0)");

    // B1 전제 — 더미가 센 배후꾼 수 · 몬스터를 본 배후꾼 수(20초 안). 설정 키를 못 읽으면 둘 다 0 으로 맞아떨어지므로 시험이 정한 수와 견준다
    const bool blinkersSaw = TestHelp::WaitUntil([&] { return set.Metric(dmon, "mmo_dummy_blink_saw_monster_total", 0) >= blinkers; }, 20000);
    const double dBlinkers = set.Metric(dmon, "mmo_dummy_blink_workers"), dBlinkSaw = set.Metric(dmon, "mmo_dummy_blink_saw_monster_total");
    Check(blinkersSaw && blinkers >= 1 && dBlinkers == blinkers && dBlinkSaw == blinkers,
          "B1 전제 — 더미가 센 배후꾼 " + S(dBlinkers) + " · 몬스터를 본 배후꾼 " + S(dBlinkSaw) + " (기대 " + std::to_string(blinkers) + " · " + std::to_string(blinkers) + ")");

    // E1 전제 — 더미가 센 강화꾼 수 · 15초 안에 대장장이(NPC 3)를 찾은 강화꾼 · 더미가 읽은 강화 표 줄 수. 못 읽거나 못 찾으면 아래 강화 칸이 「0 = 0」으로 헛통과한다
    const bool smithSeen = TestHelp::WaitUntil([&] { return set.Metric(dmon, "mmo_dummy_enhance_smith_seen_total", 0) >= enhancers; }, 15000);
    const double dEnhancers = set.Metric(dmon, "mmo_dummy_enhance_workers"), dSmithSeen = set.Metric(dmon, "mmo_dummy_enhance_smith_seen_total");
    const double dEnhTable = set.Metric(dmon, "mmo_dummy_enhance_table_rows");
    Check(smithSeen && enhancers >= 1 && dEnhancers == enhancers && dSmithSeen == enhancers && dEnhTable == ENHANCE_TABLE_ROWS,
          "E1 전제 — 더미가 센 강화꾼 " + S(dEnhancers) + " · 대장장이를 찾은 강화꾼 " + S(dSmithSeen) + " · 더미가 읽은 강화 표 줄 " + S(dEnhTable) + " (기대 " +
          std::to_string(enhancers) + " · " + std::to_string(enhancers) + " · " + std::to_string(ENHANCE_TABLE_ROWS) + ")");

    const Ticks t0 = ReadTicks(set, mon);
    const double moves0 = set.Metric(dmon, "mmo_dummy_move_start_total", 0);
    bool zoneAlive = true, dummyAlive = true;
    double queueMax = 0;
    for (int elapsed = 0; elapsed < seconds * 1000; elapsed += SAMPLE_MS)
    {
        ::Sleep(SAMPLE_MS);
        zoneAlive = zoneAlive && set.Alive(ZONE);
        dummyAlive = dummyAlive && set.Alive(DUMMY);
        if (!zoneAlive)
            break;
        const double q = set.MetricSum(mon, "mmo_db_queue_depth", 0);
        queueMax = q > queueMax ? q : queueMax;
        std::printf("  [진행] %3d초 · 게임 안 %s명 · 서버가 끊은 더미 %s · DB 큐 %s · 귓속말 보냄 %s · 창고 요청 %s · 버리기/줍기 %s · 정리 %s · 사냥 잡음 %s · 땅 %s · 포털 %s · 배후 성공 %s · 강화 보냄 %s · 친구 요청 %s · 결투 열림 %s · 결투 타격 %s\n", (elapsed + SAMPLE_MS) / 1000,
                    S(set.Metric(mon, "mmo_players_ingame")).c_str(), S(set.Metric(dmon, "mmo_dummy_disconnect_from_server_total")).c_str(), S(q).c_str(),
                    S(set.Metric(dmon, "mmo_dummy_whisper_sent_total")).c_str(), S(set.MetricSum(dmon, "mmo_dummy_storage_sent_total")).c_str(),
                    S(set.MetricSum(dmon, "mmo_dummy_ground_sent_total")).c_str(), S(set.Metric(dmon, "mmo_dummy_sort_sent_total")).c_str(),
                    S(set.Metric(dmon, "mmo_dummy_hunt_kills_total")).c_str(), S(set.Metric(mon, "mmo_ground_items")).c_str(),
                    S(set.MetricSum(dmon, "mmo_dummy_portal_ok_total")).c_str(), S(set.Metric(dmon, "mmo_dummy_blink_ok_total")).c_str(),
                    S(set.Metric(dmon, "mmo_dummy_enhance_sent_total")).c_str(), S(set.MetricSum(dmon, "mmo_dummy_friend_sent_total")).c_str(),
                    S(set.Metric(mon, "mmo_duel_opened_total")).c_str(), S(set.Metric(mon, "mmo_duel_hits_total")).c_str());
    }
    const Ticks t1 = ReadTicks(set, mon);

    // ── 판정 ──
    Check(zoneAlive, "존 서버가 끝까지 살아 있음");
    Check(dummyAlive, "더미 클라가 끝까지 살아 있음");
    Check(set.Alive(WORLD), "월드 서버가 끝까지 살아 있음");

    int dumps = 0;
    std::error_code ec;
    if (fs::exists(sb.Bin() / "CrashDump", ec))
        for (const auto& e : fs::directory_iterator(sb.Bin() / "CrashDump", ec))
            dumps += e.path().extension() == ".dmp";
    Check(dumps == 0, "크래시 덤프 0 (" + std::to_string(dumps) + ")");

    const std::string log = set.Log(ZONE);
    std::string firstErrors;
    const int errors = CountLevel(log, "error", firstErrors) + CountLevel(log, "critical", firstErrors);
    Check(errors == 0 && CountLines(log) > 0, "존 로그 error · critical 0 (" + std::to_string(errors) + "줄 / 지나간 " + std::to_string(CountLines(log)) + "줄)" + firstErrors);

    const double connects = set.Metric(dmon, "mmo_dummy_connect_total");
    const double connectFail = set.Metric(dmon, "mmo_dummy_connect_fail_total");
    const double cut = set.Metric(dmon, "mmo_dummy_disconnect_from_server_total");
    const double moves = set.Metric(dmon, "mmo_dummy_move_start_total") - moves0;
    const double recv = set.Metric(dmon, "mmo_dummy_recv_packets_total");
    Check(connects >= clients && connectFail == 0, "접속 " + S(connects) + " · 접속 실패 " + S(connectFail) + " (기대 " + std::to_string(clients) + " 이상 · 0)");
    Check(cut == 0 && moves > 0, "서버가 끊은 더미 0 (" + S(cut) + " / 창 안 걷기 " + S(moves) + "번)");
    const double parseFail = set.Metric(dmon, "mmo_dummy_packet_parse_fail_total");
    const double overflow = set.Metric(dmon, "mmo_dummy_recv_buffer_overflow_total");
    const double sendErr = set.Metric(dmon, "mmo_dummy_send_error_total");
    Check(parseFail == 0 && overflow == 0 && sendErr == 0 && recv > 0,
          "패킷 해석 실패 · 받기 넘침 · 보내기 오류 0 (" + S(parseFail) + " · " + S(overflow) + " · " + S(sendErr) + " / 받은 패킷 " + S(recv) + ")");

    // 서버가 버린 패킷(크기 미달 · 등록 안 된 번호) — 끊지도 로그를 남기지도 않고 오류 수만 센다(GameServer.cpp OnReceived)
    //   12-10 일부러 틀리기 ④(채팅 최소 크기를 틀리게 → 채팅이 전부 버려짐)가 이 칸 없이 12/12 로 통과해서 더함. -1 = 못 읽음
    const double dropped = set.MetricSum(mon, "mmo_packet_errors_total");
    const double serverRecv = set.MetricSum(mon, "mmo_recv_packets_total");
    Check(dropped == 0 && serverRecv > 0, "서버가 버린 패킷 0 (" + S(dropped) + " / 서버가 받은 패킷 " + S(serverRecv) + ")");

    const double ticks = t1.all - t0.all;
    const double over40 = (t1.all - t1.upTo40) - (t0.all - t0.upTo40);
    const double over200 = (t1.all - t1.upTo200) - (t0.all - t0.upTo200);
    // 여섯 값이 다 읽혔고 차이가 음수가 아닐 때만 판정한다 — 시작 값 하나가 -1 이면 차이가 1 커지거나 줄어 조용히 틀린다
    const bool tickRead = t0.all >= 0 && t0.upTo40 >= 0 && t0.upTo200 >= 0 && t1.all >= 0 && t1.upTo40 >= 0 && t1.upTo200 >= 0 && over40 >= 0 && over200 >= 0;
    Check(tickRead && ticks > 0 && over40 <= ticks * OVER_PERIOD_SHARE_MAX && over200 == 0,
          "틱 지연 — 40ms 넘음 " + S(over40) + " · 200ms 넘음 " + S(over200) + " / 창 안 틱 " + S(ticks) + " (기대 " + S(std::floor(ticks * OVER_PERIOD_SHARE_MAX)) + "번(0.1%) 이하 · 0)");

    Check(set.MetricSum(mon, "mmo_db_failed_total") == 0 && set.MetricSum(mon, "mmo_db_save_lost_total") == 0,
          "DB 실패 · 유실 0 (DB 큐 최대 " + S(queueMax) + ")");

    // ── 귓속말 대조 — 더미는 입장 뒤 whisperSec 초에 멈췄다(창 끝 15초 전). 읽는 값은 전부 누적값이다 ──
    //   -1 = 못 읽음. 등식이 -1 끼리 맞아떨어지지 않게 「지나간 양」 칸(W7)이 보냄 ≥ 더미 수를 따로 본다
    {
        const auto D = [&](const std::string& k) { return set.Metric(dmon, k); };
        const auto Z = [&](const std::string& k) { return set.Metric(mon, k); };
        const auto W = [&](const std::string& k) { return set.Metric(wmon, k); };
        const double dSent = D("mmo_dummy_whisper_sent_total"), dEcho = D("mmo_dummy_whisper_echo_total");
        const double dRecv = D("mmo_dummy_whisper_recv_total"), dWrong = D("mmo_dummy_whisper_misdelivered_total");
        const double dTwice = D("mmo_dummy_whisper_duplicate_total");
        double dFail[4], zFail[4], dFailSum = 0, zFailSum = 0;
        for (int r = 0; r < 4; ++r)
        {
            const std::string label = std::string("{reason=\"") + WHISPER_REASONS[r] + "\"}";
            dFail[r] = D("mmo_dummy_whisper_fail_total" + label);
            zFail[r] = Z("mmo_whisper_fail_total" + label);
            dFailSum += dFail[r];
            zFailSum += zFail[r];
        }
        const double zSent = Z("mmo_whisper_sent_total"), zEcho = Z("mmo_whisper_echoed_total"), zDeliv = Z("mmo_whisper_delivered_total");
        const double zGoneS = Z("mmo_whisper_gone_total{side=\"sender\"}"), zGoneR = Z("mmo_whisper_gone_total{side=\"receiver\"}");
        const double wGot = W("mmo_world_whisper_received_total"), wFwd = W("mmo_world_whisper_forwarded_total");
        const double wNone = W("mmo_world_whisper_no_target_total"), wFail = W("mmo_world_whisper_send_failed_total");
        std::printf("  [귓속말] 더미 보냄 %s · 확인 %s · 받음 %s · 실패 %s(없음 %s · 나 %s · 빈 말 %s · 월드 끊김 %s) · 잘못 배달 %s\n",
                    S(dSent).c_str(), S(dEcho).c_str(), S(dRecv).c_str(), S(dFailSum).c_str(), S(dFail[0]).c_str(), S(dFail[1]).c_str(), S(dFail[2]).c_str(), S(dFail[3]).c_str(), S(dWrong).c_str());
        std::printf("  [귓속말] 존 넘김 %s · 확인 %s · 배달 %s · 실패 %s · 떠난 뒤 %s/%s · 월드 받음 %s · 넘김 %s · 없음 %s · 보내기 실패 %s\n",
                    S(zSent).c_str(), S(zEcho).c_str(), S(zDeliv).c_str(), S(zFailSum).c_str(), S(zGoneS).c_str(), S(zGoneR).c_str(),
                    S(wGot).c_str(), S(wFwd).c_str(), S(wNone).c_str(), S(wFail).c_str());

        Check(dSent >= 0 && dSent == dEcho + dFailSum,
              "W2 더미 보냄 = 확인 + 실패 (" + S(dSent) + " = " + S(dEcho) + " + " + S(dFailSum) + ") — 답 없는 귓속말 0");
        Check(zSent >= 0 && zSent == wGot && wGot == wFwd + wNone + wFail,
              "W3 존 넘김 = 월드 받음 = 넘김 + 없음 + 보내기 실패 (" + S(zSent) + " = " + S(wGot) + " = " + S(wFwd) + " + " + S(wNone) + " + " + S(wFail) + ")");
        Check(dRecv >= 0 && dRecv == zDeliv && zDeliv == wFwd && dEcho == zEcho && zGoneS == 0 && zGoneR == 0,
              "W4 더미 받음 = 존 배달 = 월드 넘김 (" + S(dRecv) + " = " + S(zDeliv) + " = " + S(wFwd) + ") · 더미 확인 = 존 확인 (" + S(dEcho) + " = " + S(zEcho) + ") · 떠난 뒤 0");
        bool reasonsMatch = dFail[0] == wNone;
        std::string reasonNote;
        for (int r = 0; r < 4; ++r)
        {
            reasonsMatch = reasonsMatch && dFail[r] == zFail[r];
            reasonNote += std::string(r ? " · " : "") + WHISPER_REASONS[r] + " " + S(dFail[r]) + "/" + S(zFail[r]);
        }
        Check(reasonsMatch, "W5 실패 사유별 더미 = 존 (" + reasonNote + ") · 없음 = 월드 없음 (" + S(wNone) + ")");
        Check(dWrong == 0 && dRecv > 0, "W6 잘못 배달 0 (" + S(dWrong) + " / 받은 귓속말 " + S(dRecv) + ") — 말 속 받는 번호가 나인가");
        // 총량 대조(W2 · W4)는 하나 빠지고 하나 겹치면 서로 가린다 — 겹침이 0 이면 총량이 맞을 때 빠진 것도 0 이다
        Check(dTwice == 0 && dRecv > 0 && dEcho > 0, "W8 겹친 귓속말 0 (" + S(dTwice) + " / 받음 " + S(dRecv) + " · 확인 " + S(dEcho) + ") — 같은 보낸 번호 · 순번이 두 번 왔나");
        Check(dSent >= clients && dRecv > 0 && dFail[0] > 0 && dFail[1] > 0 && dFail[2] == 0 && dFail[3] == 0,
              "W7 지나간 양 — 보냄 " + S(dSent) + "(기대 " + std::to_string(clients) + " 이상) · 받음 " + S(dRecv) + " · 없음 " + S(dFail[0]) + " · 나 " + S(dFail[1]) +
              " (기대 > 0) · 빈 말 " + S(dFail[2]) + " · 월드 끊김 " + S(dFail[3]) + " (기대 0)");
    }

    // ── 친구 대조(12-16 · 설계 「친구 목록」 13-5) — 친구꾼은 입장 뒤 whisperSec 초에 멈췄고, 멈춘 뒤 8초에 더미가 끝 상태를 한 번 견줬다(창 끝 15초 전 · 한 번에 요청 하나) ──
    //   더미가 친구 요청을 내는 유일한 손님이라 존 지표의 기준값을 안 뺀다. -1 = 못 읽음 — 칸마다 「다 읽혔나」를 같이 본다.
    //   아이템 · 돈이 안 오가 개수 꼬리표 칸은 없다(설계 맨 앞 줄 「아니오」)
    {
        const auto D = [&](const std::string& k) { return set.Metric(dmon, k); };
        const auto Z = [&](const std::string& k) { return set.Metric(mon, k); };
        const auto W = [&](const std::string& k) { return set.Metric(wmon, k); };
        bool read = true;
        const auto R = [&](double v) { read = read && v >= 0; return v; };
        const auto label = [](const FriendLabel& l) { return std::string("{op=\"") + FRIEND_OPS[l.op] + "\",result=\"" + l.result + "\"}"; };

        // F1 전제 — 더미가 센 친구꾼 = 시험이 센 수(번호 % 10 == 6) · 5 이상(고리의 「남」이 이웃과 안 겹치는 최소)
        const double dWorkersF = D("mmo_dummy_friend_workers");
        Check(dWorkersF == friendWorkers && friendWorkers >= 5,
              "F1 전제 — 더미가 센 친구꾼 " + S(dWorkersF) + " (기대 " + std::to_string(friendWorkers) + " · 5 이상" + (friendWorkers >= 5 ? "" : " — 더미 수를 50 이상으로") + ")");

        // F2 더미 쪽 짝 — op 마다 보냄 = Σ 결과 · 답 없음 0 · 엉뚱한 답 0 · 기대와 다른 답 0
        double dSent[2], dResultSum[2] = { 0, 0 };
        for (int op = 0; op < 2; ++op)
            dSent[op] = R(D(std::string("mmo_dummy_friend_sent_total{op=\"") + FRIEND_OPS[op] + "\"}"));
        for (const FriendLabel& l : FRIEND_LABELS)
            dResultSum[l.op] += R(D("mmo_dummy_friend_result_total" + label(l)));
        for (const FriendLabel& l : FRIEND_DUMMY_ONLY)
            dResultSum[l.op] += R(D("mmo_dummy_friend_result_total" + label(l)));
        const double dNoAns = R(D("mmo_dummy_friend_no_answer_total")), dOdd = R(D("mmo_dummy_friend_odd_total")), dUnexp = R(D("mmo_dummy_friend_unexpected_total"));
        Check(read && dSent[0] == dResultSum[0] && dSent[1] == dResultSum[1] && dNoAns == 0 && dOdd == 0 && dUnexp == 0,
              "F2 더미 보냄 = Σ 결과 — 추가 " + S(dSent[0]) + " = " + S(dResultSum[0]) + " · 삭제 " + S(dSent[1]) + " = " + S(dResultSum[1]) + " · 답 없음 " + S(dNoAns) +
              " · 엉뚱한 답 " + S(dOdd) + " · 기대와 다른 답 " + S(dUnexp) + " (기대 0 · 0 · 0)");

        // F3 더미 = 존 — op 마다 보냄 = 존 requests · op · 결과마다 더미 = 존 · 존이 안 내는 결과는 더미도 0
        double zReq[2];
        for (int op = 0; op < 2; ++op)
            zReq[op] = R(Z(std::string("mmo_friend_requests_total{op=\"") + FRIEND_OPS[op] + "\"}"));
        bool resultsMatch = true;
        std::string resultNote;
        for (const FriendLabel& l : FRIEND_LABELS)
        {
            const double d = R(D("mmo_dummy_friend_result_total" + label(l))), z = R(Z("mmo_friend_results_total" + label(l)));
            resultsMatch = resultsMatch && d == z;
            resultNote += std::string(resultNote.empty() ? "" : " · ") + FRIEND_OPS[l.op] + "/" + l.result + " " + S(d) + "/" + S(z);
        }
        bool dummyOnlyZero = true;
        for (const FriendLabel& l : FRIEND_DUMMY_ONLY)
            dummyOnlyZero = dummyOnlyZero && D("mmo_dummy_friend_result_total" + label(l)) == 0;
        std::printf("  [친구] 더미 보냄 추가 %s · 삭제 %s · 결과 더미/존 %s\n", S(dSent[0]).c_str(), S(dSent[1]).c_str(), resultNote.c_str());
        Check(read && dSent[0] == zReq[0] && dSent[1] == zReq[1] && resultsMatch && dummyOnlyZero,
              "F3 더미 = 존 — 요청 추가 " + S(dSent[0]) + "/" + S(zReq[0]) + " · 삭제 " + S(dSent[1]) + "/" + S(zReq[1]) + " · 결과 " + (resultsMatch ? "같음" : "다름 (" + resultNote + ")") +
              " · 존이 안 내는 결과 더미 0 " + (dummyOnlyZero ? "예" : "아니오"));

        // F4 존 ↔ 월드 — 모드마다 존 watch_sent = 월드 watch_received(resync · moving 은 0 — 월드를 안 끄고 채널을 안 옮긴다) · STATUS · NOTICE 짝
        bool modesOk = true;
        std::string modeNote;
        for (int m = 0; m < 5; ++m)
        {
            const std::string lb = std::string("{mode=\"") + FRIEND_MODES[m] + "\"}";
            const double z = R(Z("mmo_friend_watch_sent_total" + lb)), w = R(W("mmo_world_friend_watch_received_total" + lb));
            modesOk = modesOk && z == w && (m != 1 && m != 4 ? true : z == 0);
            modeNote += std::string(m ? " · " : "") + FRIEND_MODES[m] + " " + S(z) + "/" + S(w);
        }
        const double wStatus = R(W("mmo_world_friend_status_sent_total")), zStatus = R(Z("mmo_friend_world_recv_total{kind=\"status\"}"));
        double wNotice = 0;
        for (const char* c : { "online", "offline", "refresh" })
            wNotice += R(W(std::string("mmo_world_friend_notice_sent_total{change=\"") + c + "\"}"));
        double zApplied = 0;
        for (const char* c : { "online", "offline", "refresh" })
            zApplied += R(Z(std::string("mmo_friend_notice_applied_total{change=\"") + c + "\"}"));
        const double zNotice = R(Z("mmo_friend_world_recv_total{kind=\"notice\"}")), zGone = R(Z("mmo_friend_world_gone_total{kind=\"notice\"}"));
        const double zIgnored = R(Z("mmo_friend_notice_ignored_total"));
        const double wFailed = R(W("mmo_world_friend_send_failed_total")), wStale = R(W("mmo_world_friend_watch_stale_total"));
        Check(read && modesOk, "F4 존 watch_sent = 월드 watch_received (" + modeNote + ") · resync · moving 0");
        Check(read && wStatus == zStatus && wStatus > 0, "F4 월드 status_sent " + S(wStatus) + " = 존 world_recv{status} " + S(zStatus) + " (> 0)");
        Check(read && wNotice == zNotice && zNotice == zApplied + zGone + zIgnored,
              "F4 월드 Σnotice_sent " + S(wNotice) + " = 존 world_recv{notice} " + S(zNotice) + " = Σnotice_applied " + S(zApplied) + " + world_gone " + S(zGone) + " + notice_ignored " + S(zIgnored));
        Check(read && wFailed == 0 && wStale == 0, "F4 월드 send_failed " + S(wFailed) + " · watch_stale " + S(wStale) + " (기대 0 · 0)");

        // F5 남에게 안 샘 — 남(나를 절대 안 추가하는 사람)에 관한 알림 · 장부 밖 사람의 접속 1 이 0. 지나간 양 = 본 접속 1 · 받은 바뀜 줄
        const double dLeak = R(D("mmo_dummy_friend_leak_total")), dMis = R(D("mmo_dummy_friend_misdelivered_total")), dOnline = R(D("mmo_dummy_friend_online_seen_total"));
        double dUpdates = 0;
        for (const char* c : { "added", "removed", "online", "offline", "refresh" })
            dUpdates += R(D(std::string("mmo_dummy_friend_update_recv_total{change=\"") + c + "\"}"));
        Check(read && dLeak == 0 && dMis == 0 && dOnline > 0 && dUpdates > 0,
              "F5 남에게 안 샘 — 남에 관한 것 " + S(dLeak) + " · 장부 밖 접속 1 " + S(dMis) + " (기대 0 · 0) · 지나간 양 접속 1 " + S(dOnline) + " · 받은 바뀜 줄 " + S(dUpdates) + " (기대 > 0)");

        // F6 다시 접속한 뒤 목록 = 더미 장부 — 목록이 DB 에 남아 다시 들어와도 그대로인가(섞어 쓰는 중에)
        const double dRelogin = R(D("mmo_dummy_friend_relogin_total")), dChecked = R(D("mmo_dummy_friend_relogin_checked_total"));
        const double dMismatch = R(D("mmo_dummy_friend_relogin_mismatch_total"));
        Check(read && dMismatch == 0 && dChecked == dRelogin && dRelogin > 0,
              "F6 다시 들어온 뒤 첫 목록 = 더미 장부 — 다름 " + S(dMismatch) + " (기대 0) · 견줌 " + S(dChecked) + " = 다시 접속 " + S(dRelogin) + " (> 0)");

        // F7 끝 상태 — 친구꾼 W 가 보는 줄 Y 마다 접속 = (Y 의 장부에 W) && Y 가 들어와 있음 · W 의 줄 집합 = W 의 장부
        const double vChecked = R(D("mmo_dummy_friend_view_checked")), vWrong = R(D("mmo_dummy_friend_view_wrong"));
        const double vRows = R(D("mmo_dummy_friend_view_rows")), vMutual = R(D("mmo_dummy_friend_view_mutual_online"));
        Check(read && vChecked == 1 && vWrong == 0 && vRows > 0 && vMutual > 0,
              "F7 끝 상태 — 견줌 " + S(vChecked) + " · 틀림 " + S(vWrong) + " (기대 1 · 0) · 본 줄 " + S(vRows) + " · 서로 추가 · 접속 중 " + S(vMutual) + " (기대 > 0)");

        // F8 지나간 양 — 성공 둘 · 섞은 넷 > 0 · 안 섞은 다섯 0 · 들어옴 · 나감 알림 > 0 · 더미가 받은 목록 = 존이 보낸 목록(≥ 더미 수)
        bool mixedSeen = true, otherZero = true;
        std::string mixedNote, otherNote;
        double addOk = -1, removeOk = -1;
        for (const FriendLabel& l : FRIEND_LABELS)
        {
            const double z = Z("mmo_friend_results_total" + label(l));
            if (l.mixed == 2)
                (l.op == 0 ? addOk : removeOk) = z;
            else if (l.mixed == 1)
            {
                mixedSeen = mixedSeen && z > 0;
                mixedNote += std::string(mixedNote.empty() ? "" : " · ") + l.result + " " + S(z);
            }
            else
            {
                otherZero = otherZero && z == 0;
                otherNote += std::string(otherNote.empty() ? "" : " · ") + FRIEND_OPS[l.op] + "/" + l.result + " " + S(z);
            }
        }
        const double zOnline = R(Z("mmo_friend_update_sent_total{change=\"online\"}")), zOffline = R(Z("mmo_friend_update_sent_total{change=\"offline\"}"));
        double zLists = 0;
        for (const char* w : { "enter", "world_reply", "world_down" })
            zLists += R(Z(std::string("mmo_friend_list_sent_total{why=\"") + w + "\"}"));
        const double dLists = R(D("mmo_dummy_friend_list_recv_total"));
        Check(read && addOk > 0 && removeOk > 0 && mixedSeen && otherZero && zOnline > 0 && zOffline > 0 && dLists == zLists && dLists >= clients,
              "F8 지나간 양 — 성공 추가 " + S(addOk) + " · 삭제 " + S(removeOk) + " · 섞은 넷 " + mixedNote + " (기대 > 0) · 안 섞은 다섯 " + otherNote + " (기대 0) · 들어옴 알림 " + S(zOnline) +
              " · 나감 알림 " + S(zOffline) + " (기대 > 0) · 더미가 받은 목록 " + S(dLists) + " = 존이 보낸 목록 " + S(zLists) + " (기대 같음 · " + std::to_string(clients) + " 이상)");
    }

    // ── 창고 대조 — 창고꾼은 입장 뒤 whisperSec 초에 멈췄다(창 끝 15초 전). 한 번에 요청 하나라 멈춘 뒤 길 위에 남은 것이 없다 ──
    //   존 지표는 이 서버가 뜬 뒤의 누적이고 창고를 쓰는 것은 창고꾼뿐이라 기준값을 안 뺀다. -1 = 못 읽음 — 칸마다 「다 읽혔나」를 같이 본다
    double stPut = -1, stTaken = -1;   // S5 가 DB 창고 금창약과 견준다
    {
        const auto D = [&](const std::string& k) { return set.Metric(dmon, k); };
        const auto Z = [&](const std::string& k) { return set.Metric(mon, k); };
        bool read = true;
        const auto R = [&](double v) { read = read && v >= 0; return v; };
        double dSent[3], dOk[3], dSentSum = 0, dOkSum = 0;
        for (int o = 0; o < 3; ++o)
        {
            const std::string label = std::string("{op=\"") + STORAGE_OPS[o] + "\"}";
            dSent[o] = R(D("mmo_dummy_storage_sent_total" + label));
            dOk[o] = R(D("mmo_dummy_storage_ok_total" + label));
            dSentSum += dSent[o];
            dOkSum += dOk[o];
        }
        double dRej[STORAGE_REASON_COUNT], zRej[STORAGE_REASON_COUNT], dRejSum = 0;
        for (int r = 0; r < STORAGE_REASON_COUNT; ++r)
        {
            const std::string label = std::string("{reason=\"") + STORAGE_REASONS[r] + "\"}";
            dRej[r] = R(D("mmo_dummy_storage_rejected_total" + label));
            zRej[r] = R(Z("mmo_storage_rejected_total" + label));
            dRejSum += dRej[r];
        }
        const double dPutN = R(D("mmo_dummy_storage_put_items_total")), dTakeN = R(D("mmo_dummy_storage_taken_items_total"));
        const double dNoAnswer = R(D("mmo_dummy_storage_no_answer_total")), dOdd = R(D("mmo_dummy_storage_unexpected_total"));
        const double zPut = R(Z("mmo_storage_put_total")), zTake = R(Z("mmo_storage_taken_total")), zOpen = R(Z("mmo_storage_opened_total"));
        std::string rejNote;
        for (int r = 0; r < STORAGE_REASON_COUNT; ++r)
            rejNote += std::string(r ? " · " : "") + STORAGE_REASONS[r] + " " + S(dRej[r]) + "/" + S(zRej[r]);
        std::printf("  [창고] 더미 요청 %s(열기 %s · 맡기기 %s · 찾기 %s) · 성공 %s(%s · %s · %s) · 거절 %s · 답 없음 %s · 예상 밖 답 %s\n",
                    S(dSentSum).c_str(), S(dSent[0]).c_str(), S(dSent[1]).c_str(), S(dSent[2]).c_str(), S(dOkSum).c_str(), S(dOk[0]).c_str(), S(dOk[1]).c_str(), S(dOk[2]).c_str(),
                    S(dRejSum).c_str(), S(dNoAnswer).c_str(), S(dOdd).c_str());
        std::printf("  [창고] 맡긴 개수 더미 %s / 존 %s · 찾은 개수 %s / %s · 연 횟수 %s / %s · 거절 더미/존 %s\n",
                    S(dPutN).c_str(), S(zPut).c_str(), S(dTakeN).c_str(), S(zTake).c_str(), S(dOk[0]).c_str(), S(zOpen).c_str(), rejNote.c_str());

        Check(read && dSentSum == dOkSum + dRejSum && dNoAnswer == 0 && dOdd == 0,
              "S2 더미 요청 = 성공 + 거절 (" + S(dSentSum) + " = " + S(dOkSum) + " + " + S(dRejSum) + ") · 답 없음 " + S(dNoAnswer) + " · 예상 밖 답 " + S(dOdd) + " (기대 0 · 0)");
        bool reasonsMatch = true;
        for (int r = 0; r < STORAGE_REASON_COUNT; ++r)
            reasonsMatch = reasonsMatch && dRej[r] == zRej[r];
        Check(read && dPutN == zPut && dTakeN == zTake && dOk[0] == zOpen && reasonsMatch,
              "S3 더미 = 존 — 맡긴 개수 " + S(dPutN) + "/" + S(zPut) + " · 찾은 개수 " + S(dTakeN) + "/" + S(zTake) + " · 연 횟수 " + S(dOk[0]) + "/" + S(zOpen) +
              " · 사유별 거절 " + (reasonsMatch ? "같음" : "다름 (" + rejNote + ")"));
        bool mixedSeen = true, otherZero = true;
        std::string mixedNote, otherNote;
        for (int r = 0; r < STORAGE_REASON_COUNT; ++r)
        {
            if (STORAGE_MIXED[r])
                mixedSeen = mixedSeen && dRej[r] > 0;
            else
                otherZero = otherZero && dRej[r] == 0 && zRej[r] == 0;   // 설계 8절의 넷(not_storage · in_trade · bag_full · dead)에 not_in_reach · storage_full 도 — 창고꾼은 안 걷고 금창약 10 뿐
            std::string& note = STORAGE_MIXED[r] ? mixedNote : otherNote;
            note += std::string(note.empty() ? "" : " · ") + STORAGE_REASONS[r] + " " + S(dRej[r]);
        }
        Check(dSentSum >= workers && dOk[0] > 0 && dOk[1] > 0 && dOk[2] > 0 && dPutN > 0 && dTakeN > 0 && mixedSeen && otherZero,
              "S4 지나간 양 — 요청 " + S(dSentSum) + "(기대 " + std::to_string(workers) + " 이상) · 성공 열기 " + S(dOk[0]) + " · 맡기기 " + S(dOk[1]) + "(" + S(dPutN) + "개) · 찾기 " +
              S(dOk[2]) + "(" + S(dTakeN) + "개) · 섞은 사유 " + mixedNote + " (기대 > 0) · 안 섞은 사유 " + otherNote + " (기대 0)");
        stPut = dPutN;
        stTaken = dTakeN;
    }

    // ── 버리기 대조 — 버리기꾼은 whisperSec 초 뒤 줍기만 하다가 「2칸 안에 없음」을 듣고 멈췄다. 이 서버의 땅 아이템은 버리기꾼 · 정리꾼의 것과 사냥꾼이 맵 35 에서 잡은 뱀의 드롭이다 ──
    //   사냥꾼의 줍기는 자기 지표(mmo_dummy_hunt_*)로만 센다 → 존 지표와 견주는 D3 만 그 몫을 더한다. D2 · D4 · D5 는 버리기꾼 · 정리꾼 몫 그대로
    double groundOkD = -1, groundZDropped = -1, groundHuntLeft = -1;   // H6 이 「존 땅 더미 − 버린 수 − 사냥꾼이 상자 밖에 둔 수 = 사냥꾼이 주운 수」로 쓴다
    {
        bool read = true;
        const auto D = [&](const std::string& k) { const double v = set.Metric(dmon, k); read = read && v >= 0; return v; };
        const auto Z = [&](const std::string& k) { const double v = set.Metric(mon, k); read = read && v >= 0; return v; };
        const double sentD = D("mmo_dummy_ground_sent_total{op=\"discard\"}"), sentP = D("mmo_dummy_ground_sent_total{op=\"pickup\"}");
        const double okD = D("mmo_dummy_ground_ok_total{op=\"discard\"}"), okP = D("mmo_dummy_ground_ok_total{op=\"pickup\"}");
        const double itemsD = D("mmo_dummy_ground_items_total{op=\"discard\"}"), itemsP = D("mmo_dummy_ground_items_total{op=\"pickup\"}");
        const double noAnswer = D("mmo_dummy_ground_no_answer_total"), odd = D("mmo_dummy_ground_unexpected_total");
        const double hOk = D("mmo_dummy_hunt_pickup_ok_total"), hItems = D("mmo_dummy_hunt_pickup_items_total");   // 사냥꾼 몫
        //   사냥꾼이 본 땅 더미(groundId 로 겹침 없이 · where = 상자 안 · 밖)와 그중 아무도 안 주운 것(12-16) — 사냥꾼은 상자 밖 뱀도 치지만 줍기는 상자 안만이라
        //   상자 밖 드롭은 땅에 남거나 60초 뒤 사라진다. 그 몫을 더미가 직접 세어 D3 · D5 · H6 에서 뺀다(존 수로 빼면 「남은 것 = 남은 것」이 돼 아무것도 안 본다)
        const double hPilesIn = D("mmo_dummy_hunt_piles_total{where=\"in\"}"), hPilesOut = D("mmo_dummy_hunt_piles_total{where=\"out\"}");
        const double hLeftIn = D("mmo_dummy_hunt_piles_left_total{where=\"in\"}"), hLeftOut = D("mmo_dummy_hunt_piles_left_total{where=\"out\"}");
        const double hLeft = hLeftIn + hLeftOut;
        double rejD = 0, rejP = 0;
        bool reasonsMatch = true, mixedSeen = true, otherZero = true;
        std::string note, mixedNote, otherNote;
        //   hunter = 존 사유별 칸에 더할 사냥꾼 더미 지표 이름(없으면 nullptr). 나와야 하는 사유는 버리기꾼 · 정리꾼 몫만 보고, 안 나와야 하는 사유는 사냥꾼 몫까지 0 이어야 한다
        const auto Reasons = [&](const char* what, const char* dummy, const char* hunter, const char* zone, const char* const* names, const bool* mixed, int count, double& sum) {
            for (int r = 0; r < count; ++r)
            {
                const std::string label = std::string("{reason=\"") + names[r] + "\"}";
                const double d = D(dummy + label), z = Z(zone + label);
                const double h = hunter != nullptr ? D(hunter + label) : 0;
                sum += d;
                reasonsMatch = reasonsMatch && d + h == z;
                if (mixed[r])
                    mixedSeen = mixedSeen && d > 0;
                else
                    otherZero = otherZero && d == 0 && h == 0;
                const std::string one = std::string(what) + " " + names[r] + " " + S(d) + (hunter != nullptr ? "+사냥꾼 " + S(h) : "");
                note += std::string(note.empty() ? "" : " · ") + one + "/" + S(z);
                std::string& n = mixed[r] ? mixedNote : otherNote;
                n += std::string(n.empty() ? "" : " · ") + one;
            }
        };
        Reasons("버리기", "mmo_dummy_discard_rejected_total", nullptr, "mmo_inv_discard_rejected_total", DISCARD_REASONS, DISCARD_MIXED, DISCARD_REASON_COUNT, rejD);
        Reasons("줍기", "mmo_dummy_pickup_rejected_total", "mmo_dummy_hunt_pickup_rejected_total", "mmo_pickup_rejected_total", PICKUP_REASONS, PICKUP_MIXED, PICKUP_REASON_COUNT, rejP);
        const double zItemsD = Z("mmo_inv_items_discarded_total"), zItemsP = Z("mmo_inv_items_added_total");
        const double zDropped = Z("mmo_ground_items_dropped_total"), zPicked = Z("mmo_ground_items_removed_total{reason=\"picked\"}");
        const double zExpired = Z("mmo_ground_items_removed_total{reason=\"expired\"}"), zGround = Z("mmo_ground_items");
        const double locks = Z("mmo_inv_discard_locks_total"), released = Z("mmo_inv_discard_unlocks_total{result=\"released\"}");
        const double gone = Z("mmo_inv_discard_unlocks_total{result=\"gone\"}"), abandoned = Z("mmo_inv_discard_unlocks_total{result=\"abandoned\"}");
        std::printf("  [버리기] 더미 버리기 %s(성공 %s · %s개) · 줍기 %s(성공 %s · %s개) · 거절 더미/존 %s · 잠금 %s = 풀림 %s + 이미 주움 %s\n",
                    S(sentD).c_str(), S(okD).c_str(), S(itemsD).c_str(), S(sentP).c_str(), S(okP).c_str(), S(itemsP).c_str(), note.c_str(),
                    S(locks).c_str(), S(released).c_str(), S(gone).c_str());

        Check(read && sentD == okD + rejD && sentP == okP + rejP && noAnswer == 0 && odd == 0,
              "D2 더미 요청 = 성공 + 거절 — 버리기 " + S(sentD) + " = " + S(okD) + " + " + S(rejD) + " · 줍기 " + S(sentP) + " = " + S(okP) + " + " + S(rejP) +
              " · 답 없음 " + S(noAnswer) + " · 예상 밖 답 " + S(odd) + " (기대 0 · 0)");
        //   땅 더미 = 버린 수 + 뱀 드롭 수 — 뱀 드롭 = 사냥꾼이 주운 것(한 더미 한 번) + 사냥꾼이 상자 밖에 둔 것(더미가 groundId 로 센 남김 · 12-16).
        //   사냥꾼이 본 더미 수(겹침 없이) = 주움 + 남김 이어야 한다 — 주운 것을 「남김」으로 잘못 세거나 못 본 더미가 있으면 여기서 걸린다
        Check(read && okD + hOk + hLeft == zDropped && hPilesIn + hPilesOut == hOk + hLeft && okP + hOk == zPicked && itemsD == zItemsD && itemsP + hItems == zItemsP && reasonsMatch,
              "D3 더미 = 존 — 버린 수 + 사냥꾼 주움 + 사냥꾼이 남김 " + S(okD) + "+" + S(hOk) + "+" + S(hLeft) + "/" + S(zDropped) + " · 사냥꾼이 본 더미 " + S(hPilesIn) + "+" + S(hPilesOut) +
              " = 주움 + 남김 " + S(hOk + hLeft) + " · (" + S(itemsD) + "/" + S(zItemsD) + "개) · 주운 수 " + S(okP) + "+" + S(hOk) + "/" + S(zPicked) +
              "(" + S(itemsP) + "+" + S(hItems) + "/" + S(zItemsP) + "개) · 사유별 거절 " + (reasonsMatch ? "같음" : "다름 (" + note + ")"));
        Check(okD >= discarders + sorters && okP > 0 && itemsD > 0 && mixedSeen && otherZero,
              "D4 지나간 양 — 버림 " + S(okD) + "(기대 " + std::to_string(discarders + sorters) + " 이상) · 주움 " + S(okP) + " · 나와야 하는 사유 " + mixedNote + " (기대 > 0) · 안 나와야 하는 사유 " + otherNote + " (기대 0)");
        //   남은 땅 + 사라짐 = 사냥꾼이 상자 밖에 둔 뱀 드롭(더미가 센 수) · 상자 안에 둔 것 0 — 버린 것 · 상자 안 드롭이 하나라도 남거나 사라지면 왼쪽이 커진다(12-16).
        //   두 존 수를 합쳐 보는 까닭: 더미 · 존 지표를 읽는 사이에 상자 밖 더미가 60초가 차 「땅 → 사라짐」으로 옮겨도 합은 그대로다
        Check(read && zGround + zExpired == hLeftOut && hLeftIn == 0 && itemsD == itemsP && locks == okD && locks == released + gone && abandoned == 0,
              "D5 땅이 빔 — 남은 땅 아이템 " + S(zGround) + " + 시간이 지나 사라짐 " + S(zExpired) + " = 사냥꾼이 상자 밖에 둔 뱀 드롭 " + S(hLeftOut) + " (기대 같음) · 상자 안에 둔 것 " +
              S(hLeftIn) + " (기대 0) · 버린 개수 " + S(itemsD) + " = 주운 개수 " + S(itemsP) +
              " · 잠금 " + S(locks) + " = 풀림 " + S(released) + " + 이미 주움 " + S(gone) + " · 잠긴 채 나감 " + S(abandoned) + " (기대 0)");
        groundOkD = okD;
        groundZDropped = zDropped;
        groundHuntLeft = hLeft;
    }

    // ── 가방 정리 대조 — 정리꾼은 whisperSec 초 뒤 열린 거래를 취소하고 땅에 둔 것을 줍고 멈췄다. 이 서버에서 정리 · 거래를 하는 것은 정리꾼뿐이다 ──
    {
        bool read = true;
        const auto D = [&](const std::string& k) { const double v = set.Metric(dmon, k); read = read && v >= 0; return v; };
        const auto Z = [&](const std::string& k) { const double v = set.Metric(mon, k); read = read && v >= 0; return v; };
        const double sent = D("mmo_dummy_sort_sent_total"), ok = D("mmo_dummy_sort_ok_total"), wrong = D("mmo_dummy_sort_wrong_total");
        const double noAnswer = D("mmo_dummy_sort_no_answer_total"), tradeOdd = D("mmo_dummy_sort_trade_unexpected_total");
        const double slots = D("mmo_dummy_sort_slots_changed_total"), merged = D("mmo_dummy_sort_merged_total");
        const double noChange = D("mmo_dummy_sort_no_change_total"), locked = D("mmo_dummy_sort_locked_total");
        const double opened = D("mmo_dummy_sort_trades_total{step=\"opened\"}"), cancelled = D("mmo_dummy_sort_trades_total{step=\"cancelled\"}");
        const double zSorts = Z("mmo_inv_sorts_total"), zSlots = Z("mmo_inv_sort_slots_changed_total");
        const double zOpened = Z("mmo_trade_opened_total"), zCancelled = Z("mmo_trade_ended_total{why=\"cancelled\"}");
        bool tabsSeen = true;
        std::string tabNote;
        for (const char* name : SORT_TAB_NAMES)
        {
            const double v = D(std::string("mmo_dummy_sort_tab_changed_total{tab=\"") + name + "\"}");
            tabsSeen = tabsSeen && v > 0;
            tabNote += std::string(tabNote.empty() ? "" : " · ") + name + " " + S(v);
        }
        std::printf("  [정리] 더미 보냄 %s · 맞음 %s · 틀림 %s · 답 없음 %s · 바뀐 칸 %s(%s) · 합쳐짐 %s · 바뀐 칸 0 %s · 잠긴 칸 건너뜀 %s · 거래 엶 %s · 취소 %s · 예상 밖 %s\n",
                    S(sent).c_str(), S(ok).c_str(), S(wrong).c_str(), S(noAnswer).c_str(), S(slots).c_str(), tabNote.c_str(), S(merged).c_str(), S(noChange).c_str(),
                    S(locked).c_str(), S(opened).c_str(), S(cancelled).c_str(), S(tradeOdd).c_str());

        Check(read && sent == ok && wrong == 0 && noAnswer == 0 && tradeOdd == 0,
              "G2 더미 정리 = 맞음 (" + S(sent) + " = " + S(ok) + ") — 가방 통째 · 바뀐 칸만 한 번씩 · 틀림 " + S(wrong) + " · 답 없음 " + S(noAnswer) + " · 예상 밖 거래 " + S(tradeOdd) + " (기대 0 · 0 · 0)");
        //   강화꾼도 정리를 보낸다(12-16) — 존의 정리 수 · 바뀐 칸 수 = 정리꾼 몫 + 강화꾼 몫
        const double eSorts = D("mmo_dummy_enhance_sort_sent_total"), eSlots = D("mmo_dummy_enhance_sort_slots_total");
        Check(read && sent + eSorts == zSorts && slots + eSlots == zSlots && opened == zOpened && cancelled == zCancelled,
              "G3 더미 = 존 — 정리 " + S(sent) + " + 강화꾼 " + S(eSorts) + " / 존 " + S(zSorts) + " · 바뀐 칸 " + S(slots) + " + 강화꾼 " + S(eSlots) + " / 존 " + S(zSlots) +
              " · 연 거래 " + S(opened) + "/" + S(zOpened) + " · 취소 " + S(cancelled) + "/" + S(zCancelled));
        Check(sent >= sorters && slots > 0 && tabsSeen && merged > 0 && noChange > 0 && locked > 0,
              "G4 지나간 양 — 정리 " + S(sent) + "(기대 " + std::to_string(sorters) + " 이상) · 바뀐 칸 " + S(slots) + " · 탭이 바뀐 정리 " + tabNote + " · 합쳐짐 " + S(merged) +
              " · 바뀐 칸 0 " + S(noChange) + " · 잠긴 칸 건너뜀 " + S(locked) + " (기대 모두 > 0)");
    }

    // ── 사냥 대조 — 사냥꾼은 whisperSec 초 뒤 줍기만 하다가 상자 안 땅을 비웠다. 이 서버에서 몬스터를 때리는 것은 사냥꾼뿐이다(다른 일꾼 중엔 결투꾼만 공격한다 — 사람끼리라 떨어지는 것이 없다 · 12-16) ──
    //   존 지표는 이 서버가 뜬 뒤의 누적이라 기준값을 안 뺀다. -1 = 못 읽음 — 등식이 -1 끼리 맞지 않게 칸마다 「다 읽혔나」를 같이 본다
    {
        bool read = true;
        const auto D = [&](const std::string& k) { const double v = set.Metric(dmon, k); read = read && v >= 0; return v; };
        const auto Z = [&](const std::string& k) { const double v = set.Metric(mon, k); read = read && v >= 0; return v; };
        const double kills = D("mmo_dummy_hunt_kills_total"), attacks = D("mmo_dummy_hunt_attacks_total"), expGot = D("mmo_dummy_hunt_exp_total");
        const double sent = D("mmo_dummy_hunt_pickup_sent_total"), ok = D("mmo_dummy_hunt_pickup_ok_total"), items = D("mmo_dummy_hunt_pickup_items_total");
        const double oddItems = D("mmo_dummy_hunt_odd_items_total"), noAnswer = D("mmo_dummy_hunt_no_answer_total"), odd = D("mmo_dummy_hunt_unexpected_total");
        const double deaths = D("mmo_dummy_hunt_deaths_total");
        const double outAttacks = D("mmo_dummy_hunt_out_attacks_total"), outKills = D("mmo_dummy_hunt_out_kills_total");
        double rej = 0;
        std::string rejNote;
        for (int r = 0; r < PICKUP_REASON_COUNT; ++r)
        {
            const double v = D(std::string("mmo_dummy_hunt_pickup_rejected_total{reason=\"") + PICKUP_REASONS[r] + "\"}");
            rej += v;
            rejNote += std::string(r ? " · " : "") + PICKUP_REASONS[r] + " " + S(v);
        }
        const double zRolls = Z("mmo_drop_rolls_total"), zDeaths = Z("mmo_monster_deaths_total");
        const double zExpN = Z("mmo_exp_granted_total"), zExpAmount = Z("mmo_exp_granted_amount_total");
        std::printf("  [사냥] 더미 공격 %s · 잡음 %s · 경험치 %s · 줍기 %s(성공 %s · %s개 · 거절 %s) · 이상한 아이템 %s · 답 없음 %s · 예상 밖 %s · 쓰러짐 %s\n",
                    S(attacks).c_str(), S(kills).c_str(), S(expGot).c_str(), S(sent).c_str(), S(ok).c_str(), S(items).c_str(), rejNote.c_str(), S(oddItems).c_str(),
                    S(noAnswer).c_str(), S(odd).c_str(), S(deaths).c_str());
        std::printf("  [사냥] 존 드롭 굴림 %s · 몬스터 죽음 %s · 경험치 준 횟수 %s · 준 양 %s\n", S(zRolls).c_str(), S(zDeaths).c_str(), S(zExpN).c_str(), S(zExpAmount).c_str());
        //   상자 밖 갈래(12-16 · 안쪽 상자에 뱀이 없을 때 상자 밖 가장 가까운 뱀) — 판마다 몇 번 탔는지. 뱀이 상자 안에만 있던 판은 0 이 정상이라 칸으로 묶지 않는다
        std::printf("  [사냥] 상자 밖 뱀 공격 %s · 그중 잡음 %s\n", S(outAttacks).c_str(), S(outKills).c_str());

        Check(read && kills == zRolls && kills == zDeaths && kills == zExpN,
              "H2 잡은 수 더미 = 서버 — 더미 잡음 " + S(kills) + " · 존 드롭 굴림 " + S(zRolls) + " · 몬스터 죽음 " + S(zDeaths) + " · 경험치 준 횟수 " + S(zExpN));
        Check(read && expGot == zExpAmount && expGot == HUNT_EXP * kills,
              "H3 경험치 더미 = 서버 = 80 × 잡음 — 더미 " + S(expGot) + " · 존 " + S(zExpAmount) + " · 80 × " + S(kills) + " = " + S(HUNT_EXP * kills));
        Check(read && sent == ok + rej && noAnswer == 0 && odd == 0 && oddItems == 0 && items == ok,
              "H4 줍기 — 요청 " + S(sent) + " = 성공 " + S(ok) + " + 거절 " + S(rej) + " (" + rejNote + ") · 답 없음 " + S(noAnswer) + " · 예상 밖 " + S(odd) +
              " · 이상한 아이템 " + S(oddItems) + " (기대 0 · 0 · 0) · 주운 개수 " + S(items) + " = 성공 수 (한 더미 한 개)");
        Check(kills >= HUNT_MIN_KILLS && ok >= 1 && attacks >= kills && deaths == 0,
              "H5 지나간 양 — 잡음 " + S(kills) + " (기대 " + std::to_string(HUNT_MIN_KILLS) + " 이상) · 주운 더미 " + S(ok) + " (기대 1 이상) · 공격 " + S(attacks) +
              " (기대 잡음 이상) · 쓰러진 사냥꾼 " + S(deaths) + " (기대 0)");
    }

    // ── 포털 대조 — 포털꾼은 whisperSec 초 뒤 새로 걷거나 누르지 않고, 걷던 것은 포털까지 가서 눌러 도착 자리에 섰다(창 끝 15초 전). 한 번에 누르기 하나라 길 위에 남은 것이 없다 ──
    //   이 서버에서 PORTAL_USE 를 보내는 것은 포털꾼뿐이라(다른 더미는 포털을 안 쓴다 — DummyClient.cpp SendPortalUse 한 곳) 존 지표의 기준값을 안 뺀다.
    //   -1 = 못 읽음 — 등식이 -1 끼리 맞지 않게 칸마다 「다 읽혔나」를 같이 본다
    {
        bool read = true;
        const auto D = [&](const std::string& k) { const double v = set.Metric(dmon, k); read = read && v >= 0; return v; };
        const auto Z = [&](const std::string& k) { const double v = set.Metric(mon, k); read = read && v >= 0; return v; };
        const double use = D("mmo_dummy_portal_sent_total{kind=\"use\"}"), away = D("mmo_dummy_portal_sent_total{kind=\"far\"}");
        const double wrong = D("mmo_dummy_portal_sent_total{kind=\"wrong\"}");
        const double okGo = D("mmo_dummy_portal_ok_total{portal=\"" + std::to_string(PORTAL_GO) + "\"}");
        const double okBack = D("mmo_dummy_portal_ok_total{portal=\"" + std::to_string(PORTAL_BACK) + "\"}");
        const double wrongArrival = D("mmo_dummy_portal_wrong_arrival_total");
        const double rejFar = D("mmo_dummy_portal_rejected_total{reason=\"too_far\"}"), rejNone = D("mmo_dummy_portal_rejected_total{reason=\"no_portal\"}");
        const double rejOther = D("mmo_dummy_portal_rejected_total{reason=\"other\"}");
        const double noAnswer = D("mmo_dummy_portal_no_answer_total"), odd = D("mmo_dummy_portal_unexpected_total");
        const double wallStops = D("mmo_dummy_portal_wall_stops_total"), lost = D("mmo_dummy_portal_lost_total");
        const double onUp = D("mmo_dummy_portal_on_map" + upLabel), onDown = D("mmo_dummy_portal_on_map" + downLabel);
        const double zUsed = Z("mmo_portal_used_total");
        const double zTooFar = Z("mmo_portal_rejected_total{reason=\"too_far\"}"), zWrongMap = Z("mmo_portal_rejected_total{reason=\"wrong_map\"}");
        const double zNoPortal = Z("mmo_portal_rejected_total{reason=\"no_portal\"}"), zDead = Z("mmo_portal_rejected_total{reason=\"dead\"}");
        const double zRoom = Z("mmo_portal_rejected_total{reason=\"room\"}");
        std::printf("  [포털] 더미 누름 걸어서 %s · 멀리서 %s · 다른 맵 %s · 맞는 도착 822 %s · 823 %s · 다른 도착 %s · 거절 멂 %s · 없음 %s · 그 밖 %s · 답 없음 %s · 예상 밖 %s · 벽 %s · 길 잃음 %s · 지금 맵 35 %s · 36 %s\n",
                    S(use).c_str(), S(away).c_str(), S(wrong).c_str(), S(okGo).c_str(), S(okBack).c_str(), S(wrongArrival).c_str(), S(rejFar).c_str(), S(rejNone).c_str(),
                    S(rejOther).c_str(), S(noAnswer).c_str(), S(odd).c_str(), S(wallStops).c_str(), S(lost).c_str(), S(onUp).c_str(), S(onDown).c_str());
        std::printf("  [포털] 존 넘김 %s · 거절 멂 %s · 다른 맵 %s · 없는 번호 %s · 쓰러짐 %s · 방 %s\n",
                    S(zUsed).c_str(), S(zTooFar).c_str(), S(zWrongMap).c_str(), S(zNoPortal).c_str(), S(zDead).c_str(), S(zRoom).c_str());

        Check(read && use == okGo + okBack + wrongArrival && away == rejFar && wrong == rejNone && rejOther == 0 && noAnswer == 0 && odd == 0 && wrongArrival == 0 &&
              wallStops == 0 && lost == 0,
              "P2 더미 요청 = 결과 — 걸어서 누름 " + S(use) + " = 맞는 도착 " + S(okGo) + "+" + S(okBack) + " + 다른 도착 " + S(wrongArrival) + " · 멀리서 " + S(away) + " = 멂 " + S(rejFar) +
              " · 다른 맵 " + S(wrong) + " = 포털 없음 " + S(rejNone) + " · 그 밖 거절 " + S(rejOther) + " · 답 없음 " + S(noAnswer) + " · 예상 밖 " + S(odd) + " · 다른 도착 " +
              S(wrongArrival) + " · 벽 " + S(wallStops) + " · 길 잃음 " + S(lost) + " (기대 모두 0)");
        Check(read && okGo + okBack + wrongArrival == zUsed && away == zTooFar && wrong == zWrongMap && zNoPortal == 0 && zDead == 0 && zRoom == 0,
              "P3 더미 = 존 — 성공 " + S(okGo + okBack + wrongArrival) + "/" + S(zUsed) + " · 멂 " + S(away) + "/" + S(zTooFar) + " · 다른 맵 " + S(wrong) + "/" + S(zWrongMap) +
              " · 존의 없는 번호 " + S(zNoPortal) + " · 쓰러짐 " + S(zDead) + " · 방 " + S(zRoom) + " (기대 0 · 0 · 0)");
        Check(okGo >= portalers && okBack >= portalers && away > 0 && wrong > 0 && onUp >= 0 && onDown >= 0 && onUp + onDown == portalers,
              "P4 지나간 양 — 822 로 내려감 " + S(okGo) + " · 823 으로 올라옴 " + S(okBack) + " (기대 각 " + std::to_string(portalers) + " 이상) · 멀리서 " + S(away) + " · 다른 맵 " + S(wrong) +
              " (기대 > 0) · 지금 맵 35 " + S(onUp) + " + 36 " + S(onDown) + " = " + S(onUp + onDown) + " (기대 " + std::to_string(portalers) + ")");
    }

    // ── 배후 이동 대조 — 배후꾼은 whisperSec 초 뒤 새로 안 보냈다(창 끝 15초 전). 한 번에 시전 하나라 길 위에 남은 것이 없다 ──
    //   이 서버에서 스킬을 쓰는 사람은 배후꾼뿐이라(다른 더미는 스킬을 안 쓴다 — DummyClient.cpp SendBlink 한 곳 · 몬스터 시전은 mmo_monster_skill_* 로 따로) 존 지표의 기준값을 안 뺀다.
    //   -1 = 못 읽음 — 등식이 -1 끼리 맞지 않게 칸마다 「다 읽혔나」를 같이 본다
    {
        bool read = true;
        const auto D = [&](const std::string& k) { const double v = set.Metric(dmon, k); read = read && v >= 0; return v; };
        const auto Z = [&](const std::string& k) { const double v = set.Metric(mon, k); read = read && v >= 0; return v; };
        const std::string skillLabel = "{skill=\"" + std::to_string(blink.id) + "\"}";
        double sent[4], sentSum = 0;
        std::string sentNote;
        for (int k = 0; k < 4; ++k)
        {
            sent[k] = D(std::string("mmo_dummy_blink_sent_total{kind=\"") + BLINK_KINDS[k] + "\"}");
            sentSum += sent[k];
            sentNote += std::string(k ? " · " : "") + BLINK_KINDS[k] + " " + S(sent[k]);
        }
        const double ok = D("mmo_dummy_blink_ok_total"), noAnswer = D("mmo_dummy_blink_no_answer_total"), odd = D("mmo_dummy_blink_unexpected_total");
        const double badLanding = D("mmo_dummy_blink_bad_landing_total");
        double rej[BLINK_REASON_COUNT], zRej[BLINK_REASON_COUNT], rejSum = 0;
        bool reasonsMatch = true, mixedSeen = true, otherZero = true;
        std::string rejNote, mixedNote, otherNote;
        for (int r = 0; r < BLINK_REASON_COUNT; ++r)
        {
            const std::string label = std::string("{reason=\"") + BLINK_REASONS[r] + "\"}";
            rej[r] = D("mmo_dummy_blink_rejected_total" + label);
            //   존의 거절 사유 — 와이어 BAD_SKILL 은 존의 bad_skill + not_for_caster 둘이다(CombatHandler.cpp ToSkillFail). 나머지는 이름이 같다
            zRej[r] = Z("mmo_skill_rejected_total" + label) + (r == 0 ? Z("mmo_skill_rejected_total{reason=\"not_for_caster\"}") : 0.0);
            rejSum += rej[r];
            reasonsMatch = reasonsMatch && rej[r] == zRej[r];
            if (BLINK_MIXED[r] == 1)
                mixedSeen = mixedSeen && rej[r] > 0;
            else if (BLINK_MIXED[r] == 0)
                otherZero = otherZero && rej[r] == 0 && zRej[r] == 0;
            rejNote += std::string(r ? " · " : "") + BLINK_REASONS[r] + " " + S(rej[r]) + "/" + S(zRej[r]);
            std::string& n = BLINK_MIXED[r] == 1 ? mixedNote : otherNote;
            if (BLINK_MIXED[r] != 2)
                n += std::string(n.empty() ? "" : " · ") + BLINK_REASONS[r] + " " + S(rej[r]);
        }
        const double zCast = Z("mmo_skill_cast_total" + skillLabel), zMoves = Z("mmo_skill_moves_total" + skillLabel);
        const double zStarted = Z("mmo_skill_cast_started_total" + skillLabel);
        const double zBlocked = Z("mmo_skill_rejected_total{reason=\"blocked\"}");
        const double zOutside = Z("mmo_skill_move_blocked_total{why=\"outside\"}"), zCell = Z("mmo_skill_move_blocked_total{why=\"blocked_cell\"}");
        const double zWall = Z("mmo_skill_move_blocked_total{why=\"through_wall\"}");
        std::printf("  [배후] 더미 보냄 %s(%s) · 성공 %s · 거절 %s · 답 없음 %s · 예상 밖 %s · 내려선 자리 어긋남 %s\n", S(sentSum).c_str(), sentNote.c_str(), S(ok).c_str(),
                    S(rejSum).c_str(), S(noAnswer).c_str(), S(odd).c_str(), S(badLanding).c_str());
        std::printf("  [배후] 존 시전 %s · 옮김 %s · 외우기 시작 %s · 거절 더미/존 %s · 갈 자리 거절 맵 밖 %s · 막힌 칸 %s · 벽 너머 %s\n", S(zCast).c_str(), S(zMoves).c_str(),
                    S(zStarted).c_str(), rejNote.c_str(), S(zOutside).c_str(), S(zCell).c_str(), S(zWall).c_str());

        Check(read && sentSum == ok + rejSum && noAnswer == 0 && odd == 0,
              "B2 더미 보냄 = 성공 + 거절 (" + S(sentSum) + " = " + S(ok) + " + " + S(rejSum) + ") · 답 없음 " + S(noAnswer) + " · 예상 밖 답 " + S(odd) + " (기대 0 · 0)");
        Check(read && ok == zCast && zCast == zMoves && reasonsMatch && zOutside + zCell + zWall == zBlocked && zStarted == 0,
              "B3 더미 = 존 — 성공 " + S(ok) + " = 존 시전 " + S(zCast) + " = 존 옮김 " + S(zMoves) + " · 사유별 거절 " + (reasonsMatch ? "같음" : "다름 (" + rejNote + ")") +
              " · 갈 자리 거절 까닭 합 " + S(zOutside + zCell + zWall) + " = 존 blocked " + S(zBlocked) + " · 외우기 시작 " + S(zStarted) + " (기대 0 — 표 castMs 0)");
        Check(ok >= blinkers && mixedSeen && otherZero,
              "B4 지나간 양 — 성공 " + S(ok) + " (기대 " + std::to_string(blinkers) + " 이상) · 섞은 사유 " + mixedNote + " (기대 > 0) · 안 섞은 사유 " + otherNote + " (기대 0) · blocked " +
              S(rej[8]) + " (값만 — 막힌 칸 옆 몬스터에서 자연히 난다)");
        Check(read && badLanding == 0 && ok > 0,
              "B5 내려선 자리 — 대상 뒤 거리 · 옆 0.6 칸을 벗어난 성공 " + S(badLanding) + " / 성공 " + S(ok) + " (기대 0)");
    }

    // ── 장비 강화 대조(12-16) — 강화꾼은 whisperSec 초 뒤 새 요청을 멈추고 기다리던 답만 받았다. 이 서버에서 강화하는 것은 강화꾼뿐이다 ──
    double enhSuccessDummy = -1, enhSuccessZone = -1;   // E8 이 DB 단계 합과 견준다
    {
        bool read = true;
        const auto D = [&](const std::string& k) { const double v = set.Metric(dmon, k); read = read && v >= 0; return v; };
        const auto Z = [&](const std::string& k) { const double v = set.Metric(mon, k); read = read && v >= 0; return v; };
        const double sent = D("mmo_dummy_enhance_sent_total"), noAnswer = D("mmo_dummy_enhance_no_answer_total"), odd = D("mmo_dummy_enhance_unexpected_total");
        const double spent = D("mmo_dummy_enhance_money_spent_total"), zSpent = Z("mmo_enhance_money_spent_total");
        const double checks = D("mmo_dummy_enhance_ledger_checks_total"), mismatch = D("mmo_dummy_enhance_ledger_mismatch_total");
        const double worn = D("mmo_dummy_enhance_worn_success_total"), statsOk = D("mmo_dummy_enhance_stats_ok_total"), statsWrong = D("mmo_dummy_enhance_stats_wrong_total");
        const double sorts = D("mmo_dummy_enhance_sort_sent_total"), sortSlots = D("mmo_dummy_enhance_sort_slots_total"), equips = D("mmo_dummy_enhance_equip_total");
        const std::map<int, int> pct = ReadEnhancePct(sb.ReadTable("EnhanceTable.csv"));
        double succ = 0, fail = 0, zSucc = 0, zFail = 0, level1Fail = -1;
        bool levelsMatch = true, probOk = true;
        int probLevels = 0;
        std::string levelNote, probNote;
        for (int lv = 1; lv <= ENHANCE_LEVEL_LABELS; ++lv)
        {
            const std::string ls = "{level=\"" + std::to_string(lv) + "\",result=\"success\"}", lf = "{level=\"" + std::to_string(lv) + "\",result=\"fail\"}";
            const double s = D("mmo_dummy_enhance_result_total" + ls), fl = D("mmo_dummy_enhance_result_total" + lf);
            const double zs = Z("mmo_enhance_tried_total" + ls), zf = Z("mmo_enhance_tried_total" + lf);
            succ += s;
            fail += fl;
            zSucc += zs;
            zFail += zf;
            levelsMatch = levelsMatch && s == zs && fl == zf;
            if (lv == 1)
                level1Fail = fl;
            if (s + fl > 0 || zs + zf > 0)
                levelNote += std::string(levelNote.empty() ? "" : " · ") + "+" + std::to_string(lv) + " " + S(s) + "/" + S(fl) + (s == zs && fl == zf ? "" : " (존 " + S(zs) + "/" + S(zf) + ")");
            // E5 — 시도가 100번 이상인 단계마다 |성공률 − 표 확률| ≤ 4·√(p(1−p)/n) + 0.02(설계 10절)
            const double n = s + fl;
            const auto pt = pct.find(lv);
            if (n >= 100 && pt != pct.end())
            {
                const double p = pt->second / 100.0, rate = s / n, tol = 4.0 * std::sqrt(p * (1.0 - p) / n) + 0.02;
                const bool lvOk = std::fabs(rate - p) <= tol;
                probOk = probOk && lvOk;
                ++probLevels;
                char buf[96];
                std::snprintf(buf, sizeof(buf), "+%d %.3f/%.2f(±%.3f · n %.0f)%s", lv, rate, p, tol, n, lvOk ? "" : " ★");
                probNote += std::string(probNote.empty() ? "" : " · ") + buf;
            }
        }
        double rejSum = 0;
        bool reasonsMatch = true, mixedSeen = true, otherZero = true;
        std::string rejNote, mixedNote, otherNote, maxNote;
        for (int r = 0; r < ENHANCE_REASON_COUNT; ++r)
        {
            const std::string label = std::string("{reason=\"") + ENHANCE_REASONS[r] + "\"}";
            const double v = D("mmo_dummy_enhance_rejected_total" + label), zv = Z("mmo_enhance_rejected_total" + label);
            rejSum += v;
            reasonsMatch = reasonsMatch && v == zv;
            if (ENHANCE_MIXED[r] == 1)
                mixedSeen = mixedSeen && v > 0;
            else if (ENHANCE_MIXED[r] == 0)
                otherZero = otherZero && v == 0 && zv == 0;
            rejNote += std::string(r ? " · " : "") + ENHANCE_REASONS[r] + " " + S(v) + "/" + S(zv);
            std::string& note = ENHANCE_MIXED[r] == 1 ? mixedNote : ENHANCE_MIXED[r] == 0 ? otherNote : maxNote;
            note += std::string(note.empty() ? "" : " · ") + ENHANCE_REASONS[r] + " " + S(v);
        }
        enhSuccessDummy = succ;
        enhSuccessZone = zSucc;
        std::printf("  [강화] 더미 보냄 %s · 성공 %s · 실패 %s · 거절 %s · 답 없음 %s · 예상 밖 %s · 쓴 돈 %s/%s · 장부 견줌 %s · 어긋남 %s · 착용 성공 %s · 능력치 맞음 %s · 틀림 %s · 정리 %s(칸 %s) · 끼우기 %s\n",
                    S(sent).c_str(), S(succ).c_str(), S(fail).c_str(), S(rejSum).c_str(), S(noAnswer).c_str(), S(odd).c_str(), S(spent).c_str(), S(zSpent).c_str(), S(checks).c_str(),
                    S(mismatch).c_str(), S(worn).c_str(), S(statsOk).c_str(), S(statsWrong).c_str(), S(sorts).c_str(), S(sortSlots).c_str(), S(equips).c_str());
        std::printf("  [강화] 단계별 성공/실패 %s\n  [강화] 거절 더미/존 %s\n", levelNote.c_str(), rejNote.c_str());

        Check(read && sent == succ + fail + rejSum && noAnswer == 0 && odd == 0 && mismatch == 0 && checks > 0,
              "E2 더미 보냄 = 답 (" + S(sent) + " = 성공 " + S(succ) + " + 실패 " + S(fail) + " + 거절 " + S(rejSum) + ") · 답 없음 " + S(noAnswer) + " · 예상 밖 " + S(odd) +
              " · 단계 장부 어긋남 " + S(mismatch) + " / 견줌 " + S(checks) + " (기대 0 · 0 · 0 / > 0)");
        Check(read && levelsMatch && reasonsMatch && spent == zSpent && succ == zSucc && fail == zFail,
              "E3 더미 = 존 — 단계 · 결과마다 " + std::string(levelsMatch ? "같음" : "다름") + " (성공 " + S(succ) + "/" + S(zSucc) + " · 실패 " + S(fail) + "/" + S(zFail) +
              ") · 사유별 거절 " + (reasonsMatch ? "같음" : "다름 (" + rejNote + ")") + " · 쓴 돈 " + S(spent) + "/" + S(zSpent));
        Check(sent >= enhancers && succ > 0 && fail > 0 && worn > 0 && sorts > 0 && equips > 0 && mixedSeen && otherZero,
              "E4 지나간 양 — 보냄 " + S(sent) + " (기대 " + std::to_string(enhancers) + " 이상) · 성공 " + S(succ) + " · 실패 " + S(fail) + " · 착용 칸 성공 " + S(worn) + " · 정리 " +
              S(sorts) + " · 끼우기 " + S(equips) + " (기대 모두 > 0) · 섞은 사유 " + mixedNote + " (기대 > 0) · 안 섞은 사유 " + otherNote + " (기대 0) · " + maxNote + " (값만)");
        Check(probOk && probLevels >= 3 && level1Fail == 0,
              "E5 확률 — 시도 100번 이상인 단계 " + std::to_string(probLevels) + "개 (기대 3 이상) " + probNote + " · 1단계(100%) 실패 " + S(level1Fail) + " (기대 0)");
        Check(read && worn > 0 && statsOk == worn && statsWrong == 0,
              "E6 능력치 — 끼운 무기 강화 성공 " + S(worn) + " = 뒤따른 공격력 알림이 표의 차와 같음 " + S(statsOk) + " · 틀림 " + S(statsWrong) + " (기대 같음 · 0)");
    }

    // 칸 장부 — 더미를 내보내기 전에 읽는다(내보내면 지표도 사라진다). 장부를 낸 사람 수가 맞아야 「없는 칸 = 안 낸 사람」이 아니다
    const Metrics dummyLast = set.Read(dmon);
    const Ledger dummyCells = DummyLedger(dummyLast);
    const auto viewsAt = dummyLast.find("mmo_dummy_item_views");
    const double views = viewsAt == dummyLast.end() ? -1 : viewsAt->second;
    //   사냥꾼마다 주운 개수 — mmo_dummy_hunt_picked{character="…"} (H6 이 그 사람의 DB 뱀 가죽과 견준다)
    std::map<long long, long long> huntPicked;
    for (const auto& [k, v] : dummyLast)
    {
        long long who = 0;
        if (::sscanf_s(k.c_str(), "mmo_dummy_hunt_picked{character=\"%lld\"}", &who) == 1)
            huntPicked[who] = static_cast<long long>(v);
    }
    //   포털꾼 — 지금 선 맵의 사람 수 · 입장 뒤 받은 가방 · 칸 · 돈 패킷 수 · 더미가 아는 금창약 합(칸 장부). P5 가 DB 와 견준다(-1 = 못 읽음)
    const auto LastOf = [&](const std::string& k) { const auto it = dummyLast.find(k); return it == dummyLast.end() ? -1.0 : it->second; };
    const double lastOnUp = LastOf("mmo_dummy_portal_on_map" + upLabel), lastOnDown = LastOf("mmo_dummy_portal_on_map" + downLabel);
    const double lastBagChanges = LastOf("mmo_dummy_portal_bag_changes_total");
    long long portalViewPotions = 0;
    for (const auto& [key, cell] : dummyCells)
        if (cell.first == POTION && std::find(portalIds.begin(), portalIds.end(), key.first) != portalIds.end())
            portalViewPotions += cell.second;
    //   배후꾼 — 사람마다 성공 수 · 마지막으로 안 자기 자리 · 마력(B6 · B7 이 DB 와 견준다)
    const std::map<long long, BlinkView> blinkViews = BlinkViews(dummyLast);
    //   강화꾼 — 사람마다 마지막 돈 · 쓴 돈 · 아는 칸의 단계(E7 · E8 이 DB 와 견준다). 칸 = (캐릭터, 칸) → (아이템, 단계)
    std::map<long long, double> enhMoneyOf, enhSpentOf;
    std::map<std::pair<long long, int>, std::pair<int, int>> enhCellOf;
    for (const auto& [k, v] : dummyLast)
    {
        long long who = 0;
        int slot = 0, item = 0;
        if (::sscanf_s(k.c_str(), "mmo_dummy_enhance_money{character=\"%lld\"}", &who) == 1)
            enhMoneyOf[who] = v;
        else if (::sscanf_s(k.c_str(), "mmo_dummy_enhance_spent{character=\"%lld\"}", &who) == 1)
            enhSpentOf[who] = v;
        else if (::sscanf_s(k.c_str(), "mmo_dummy_enhance_cell{character=\"%lld\",slot=\"%d\",item=\"%d\"}", &who, &slot, &item) == 3)
            enhCellOf[{ who, slot }] = { item, static_cast<int>(v) };
    }
    //   친구꾼 — 사람마다 아는 자기 친구(장부). F9 가 더미를 내보낸 뒤 DB character_friend active 줄과 견준다
    std::set<std::pair<long long, long long>> friendRowsDummy;
    for (const auto& [k, v] : dummyLast)
    {
        long long who = 0, mate = 0;
        if (v == 1 && ::sscanf_s(k.c_str(), "mmo_dummy_friend_row{character=\"%lld\",friend=\"%lld\"}", &who, &mate) == 2)
            friendRowsDummy.insert({ who, mate });
    }

    // ── 결투 대조(12-16 · 결투 설계 12-2) — 결투꾼은 입장 뒤 whisperSec 초에 새 신청 · 일부러 끊기를 멈추고 열린 결투만 바닥까지 쳤다(창 끝 15초 전) ──
    //   이 서버에서 결투를 신청 · 받는 손님은 결투꾼뿐이라 존 지표의 기준값을 안 뺀다. -1 = 못 읽음 — 칸마다 「다 읽혔나」를 같이 본다.
    //   아이템 · 돈이 안 오가 개수 꼬리표 칸은 없다(설계 맨 앞 줄 「아니오」) — DB 가 심은 그대로인지는 DU7 이 더미를 내보낸 뒤 본다
    {
        bool read = true;
        const auto D = [&](const std::string& k) { const double v = set.Metric(dmon, k); read = read && v >= 0; return v; };
        const auto Z = [&](const std::string& k) { const double v = set.Metric(mon, k); read = read && v >= 0; return v; };
        const auto lab = [](const char* key, const char* v) { return std::string("{") + key + "=\"" + v + "\"}"; };

        // DU1 전제 — 더미가 센 결투꾼 = 시험이 센 수(번호 % 10 == 3) · 짝 1 이상. 못 읽거나 짝이 없으면 아래 칸이 「0 = 0」으로 헛통과한다
        const double dWorkers = set.Metric(dmon, "mmo_dummy_duel_workers");
        Check(dWorkers == duelers && duelPairs >= 1,
              "DU1 전제 — 더미가 센 결투꾼 " + S(dWorkers) + " (기대 " + std::to_string(duelers) + " · 짝 " + std::to_string(duelPairs) + " — 1 이상)");

        const double dReq = D("mmo_dummy_duel_sent_total" + lab("op", "request")), dAns = D("mmo_dummy_duel_sent_total" + lab("op", "answer"));
        const double dAtk = D("mmo_dummy_duel_sent_total" + lab("op", "attack"));
        const double dAsks = D("mmo_dummy_duel_asks_total"), dDeclined = D("mmo_dummy_duel_declined_total"), dStarted = D("mmo_dummy_duel_started_total");
        const double dLeft = D("mmo_dummy_duel_left_total");
        const double dDealt = D("mmo_dummy_duel_hits_total" + lab("side", "dealt")), dTaken = D("mmo_dummy_duel_hits_total" + lab("side", "taken"));
        const double dZero = D("mmo_dummy_duel_zero_hp_total"), dDeath = D("mmo_dummy_duel_self_death_total"), dRespawn = D("mmo_dummy_duel_self_respawn_total");
        const double dNoAns = D("mmo_dummy_duel_no_answer_total"), dUnexp = D("mmo_dummy_duel_unexpected_total"), dWrong = D("mmo_dummy_duel_wrong_total");
        double dFailSum = 0, zFailSum = 0;
        bool failsMatch = true, mixedSeen = true, otherZero = true;
        std::string failNote;
        for (int r = 0; r < DUEL_REASON_COUNT; ++r)
        {
            const double d = D("mmo_dummy_duel_fail_total" + lab("reason", DUEL_REASONS[r])), z = Z("mmo_duel_fail_total" + lab("reason", DUEL_REASONS[r]));
            dFailSum += d;
            zFailSum += z;
            failsMatch = failsMatch && d == z;
            if (DUEL_MIXED[r])
                mixedSeen = mixedSeen && d > 0;
            else
                otherZero = otherZero && d == 0;
            failNote += std::string(r ? " · " : "") + DUEL_REASONS[r] + " " + S(d) + "/" + S(z);
        }
        double dEnd[5], zEnded[5], zReqEnded[5], zEndedSum = 0, zReqEndedSum = 0;
        std::string endNote;
        for (int w = 0; w < 5; ++w)
        {
            dEnd[w] = D("mmo_dummy_duel_end_seen_total" + lab("why", DUEL_ENDS[w]));
            zEnded[w] = Z("mmo_duel_ended_total" + lab("why", DUEL_ENDS[w]));
            zReqEnded[w] = Z("mmo_duel_requests_ended_total" + lab("why", DUEL_ENDS[w]));
            zEndedSum += zEnded[w];
            zReqEndedSum += zReqEnded[w];
            endNote += std::string(w ? " · " : "") + DUEL_ENDS[w] + " " + S(dEnd[w]) + "/" + S(zEnded[w]) + "/" + S(zReqEnded[w]);
        }
        const double zReq = Z("mmo_duel_requests_total"), zOpened = Z("mmo_duel_opened_total"), zPending = Z("mmo_duel_pending_requests"), zActive = Z("mmo_duel_active");
        const double zHits = Z("mmo_duel_hits_total"), zFloored = Z("mmo_duel_floored_total"), zAskSent = Z("mmo_duel_ask_sent_total");
        const double zAskEnd = Z("mmo_duel_ask_end_sent_total"), zStartSent = Z("mmo_duel_start_sent_total");
        std::printf("  [결투] 더미 신청 %s(일부러 틀림 섞음) · 받은 신청 %s · 답 %s(거절 %s) · START 받음 %s · 일부러 끊음 %s · 휘두름 %s · 타격 넣음 %s · 받음 %s\n",
                    S(dReq).c_str(), S(dAsks).c_str(), S(dAns).c_str(), S(dDeclined).c_str(), S(dStarted).c_str(), S(dLeft).c_str(), S(dAtk).c_str(), S(dDealt).c_str(), S(dTaken).c_str());
        std::printf("  [결투] 존 신청 %s · ASK 보냄 %s · ASK_END 보냄 %s · 열림 %s · START 보냄 %s · 타격 %s · 바닥 %s · 신청 표 %s · 열린 결투 %s\n",
                    S(zReq).c_str(), S(zAskSent).c_str(), S(zAskEnd).c_str(), S(zOpened).c_str(), S(zStartSent).c_str(), S(zHits).c_str(), S(zFloored).c_str(),
                    S(zPending).c_str(), S(zActive).c_str());
        std::printf("  [결투] 거절 사유 더미/존 %s\n  [결투] 끝 까닭 더미 END/존 결투 끝/존 신청 끝 %s\n", failNote.c_str(), endNote.c_str());

        // DU2 신청 · 답 더미 = 존 — 보낸 신청 = 존이 표에 넣은 신청 + Σ 존 거절(답은 거절될 일이 없다) · 받은 신청 = 존 신청 = ASK 보냄 ·
        //   보낸 답 = 존 열림 + 존 거절당한 신청 · 응수자 거절 = 존 거절당한 신청 · 사유마다 더미 = 존
        Check(read && dReq == zReq + zFailSum && dAsks == zReq && zAskSent == zReq && dAns == zOpened + zReqEnded[1] && dDeclined == zReqEnded[1] && failsMatch,
              "DU2 신청 · 답 더미 = 존 — 보낸 신청 " + S(dReq) + " = 존 신청 " + S(zReq) + " + 존 거절 " + S(zFailSum) + " · 받은 신청 " + S(dAsks) + " = ASK 보냄 " + S(zAskSent) +
              " · 보낸 답 " + S(dAns) + " = 열림 " + S(zOpened) + " + 거절당함 " + S(zReqEnded[1]) + " · 응수자 거절 " + S(dDeclined) + " · 사유별 더미/존 (" + failNote + ")");
        // DU3 끝 더미 = 존 — START 받음 = 존 START 보냄 = 2 × 열림 · 바닥 END 받음 = 2 × 바닥 끝 · 거절 END = 거절당한 신청 · 떠남 END = 떠남 끝 = 일부러 끊음 ·
        //   존 등식(GameMonitor.h DuelCounters) 신청 = 열림 + Σ 신청 끝 + 신청 표 · 열림 = Σ 결투 끝 + 열린 결투 · 조용해진 뒤 신청 표 · 열린 결투 0
        Check(read && dStarted == zStartSent && zStartSent == 2 * zOpened && dEnd[0] == 2 * zEnded[0] && dEnd[1] == zReqEnded[1] && dEnd[3] == zEnded[3] && dLeft == zEnded[3] &&
              zReq == zOpened + zReqEndedSum + zPending && zOpened == zEndedSum + zActive && zPending == 0 && zActive == 0,
              "DU3 끝 더미 = 존 — START 받음 " + S(dStarted) + " = 보냄 " + S(zStartSent) + " = 2 × 열림 " + S(zOpened) + " · 바닥 END " + S(dEnd[0]) + " = 2 × " + S(zEnded[0]) +
              " · 거절 END " + S(dEnd[1]) + " = " + S(zReqEnded[1]) + " · 떠남 END " + S(dEnd[3]) + " = 떠남 끝 " + S(zEnded[3]) + " = 일부러 끊음 " + S(dLeft) +
              " · 신청 표 " + S(zPending) + " · 열린 결투 " + S(zActive) + " (기대 0 · 0)");
        // DU4 타격 더미 = 존 — 넣음(때린 더미가 셈) = 받음(맞은 더미가 셈) = 존 결투 타격 · 바닥 = 바닥 끝 · 남은 체력 0 인 타격 0
        Check(read && dDealt == zHits && dTaken == zHits && zFloored == zEnded[0] && dZero == 0,
              "DU4 타격 더미 = 존 — 넣음 " + S(dDealt) + " · 받음 " + S(dTaken) + " = 존 " + S(zHits) + " · 바닥 " + S(zFloored) + " = 바닥 끝 " + S(zEnded[0]) +
              " · 남은 체력 0 " + S(dZero) + " (기대 0)");
        // DU5 쓰러짐 · 이상 0 — 결투꾼은 죽지 않고 되살아나지 않는다 · 답 없음 · 예상 밖 · 번호 틀림 0 · 존의 시간 지남 · 쓰러짐 · 신청 단계 떠남 0
        Check(read && dDeath == 0 && dRespawn == 0 && dNoAns == 0 && dUnexp == 0 && dWrong == 0 && zEnded[2] == 0 && zEnded[4] == 0 && zReqEnded[2] == 0 &&
              zReqEnded[3] == 0 && zReqEnded[4] == 0 && zAskEnd == 0 && dEnd[2] == 0 && dEnd[4] == 0,
              "DU5 쓰러짐 · 이상 0 — 내 죽음 " + S(dDeath) + " · 되살아남 " + S(dRespawn) + " · 답 없음 " + S(dNoAns) + " · 예상 밖 " + S(dUnexp) + " · 번호 틀림 " + S(dWrong) +
              " · 존 시간 지남/쓰러짐 끝 " + S(zEnded[2] + zReqEnded[2]) + "/" + S(zEnded[4] + zReqEnded[4]) + " · 신청 단계 떠남 " + S(zReqEnded[3]) + " · ASK_END " + S(zAskEnd) + " (기대 모두 0)" +
              " · 지나간 양: 진 결투 " + S(zEnded[0]) + " · 맞은 타격 " + S(dTaken));
        // DU6 지나간 양 — 신청 · 열림 · 바닥 끝은 짝 수 이상(짝마다 한 번은 지나감 — 결투 설계 12-2 DU6) · 타격 · 거절 · 일부러 끊음 > 0 ·
        //   일부러 섞는 사유 둘이 다 지나갔다 · 안 섞는 사유 0 · 휘두름 ≥ 넣은 타격
        Check(duelPairs >= 1 && zReq >= duelPairs && zOpened >= duelPairs && zEnded[0] >= duelPairs && zHits > 0 && zReqEnded[1] > 0 && dLeft > 0 && mixedSeen && otherZero &&
                  dAtk >= dDealt,
              "DU6 지나간 양 — 신청 " + S(zReq) + " · 열림 " + S(zOpened) + " · 바닥 끝 " + S(zEnded[0]) + " (기대 짝 " + std::to_string(duelPairs) + " 이상) · 타격 " + S(zHits) +
              " · 거절 " + S(zReqEnded[1]) + " · 일부러 끊음 " + S(dLeft) + " (기대 > 0) · 섞은 사유(no_target · self) " + (mixedSeen ? "다 나옴" : "★ 빠짐") + " · 안 섞는 사유 " + (otherZero ? "0" : "★ 나옴") +
              " · 휘두름 " + S(dAtk) + " ≥ 넣은 타격 " + S(dDealt));
    }

    // ── 보호구 · 장신구 착용 칸 대조(12-17 · 착용 칸 설계 7절) — 장착꾼은 입장 뒤 whisperSec 초에 새 요청을 멈추고 기다리던 답만 받았다(창 끝 15초 전) ──
    //   이 서버에서 끼우고 빼는 손님은 장착꾼과 강화꾼(끼우기만 · 무기만)뿐이라 존 지표의 기준값을 안 뺀다. -1 = 못 읽음 — 칸마다 「다 읽혔나」를 같이 본다
    const std::map<int32_t, EquipMods> eqMods = ReadEquipMods(sb.ReadTable("ItemTable.csv"));
    std::map<long long, std::map<std::string, double>> eqStatOf;          // 장착꾼 → 마지막 attack · defense · max_hp (Q5 가 DB 와 견준다) — 더미를 내보내기 전 지표
    std::map<std::pair<long long, int>, std::pair<int, int>> eqCellOf;    // (장착꾼, 칸) → (아이템, 개수) (Q7)
    for (const auto& [k, v] : dummyLast)
    {
        long long who = 0;
        int slot = 0, item = 0;
        char stat[16] = {};
        if (::sscanf_s(k.c_str(), "mmo_dummy_equip_stat{character=\"%lld\",stat=\"%15[a-z_]\"}", &who, stat, static_cast<unsigned>(sizeof(stat))) == 2)
            eqStatOf[who][stat] = v;
        else if (::sscanf_s(k.c_str(), "mmo_dummy_equip_cell{character=\"%lld\",slot=\"%d\",item=\"%d\"}", &who, &slot, &item) == 3)
            eqCellOf[{ who, slot }] = { item, static_cast<int>(v) };
    }
    {
        bool read = true;
        const auto D = [&](const std::string& k) { const double v = set.Metric(dmon, k); read = read && v >= 0; return v; };
        const auto Z = [&](const std::string& k) { const double v = set.Metric(mon, k); read = read && v >= 0; return v; };
        // Q1 전제 — 더미가 센 장착꾼 · 읽은 장비 줄이 시험이 센 것과 같고, 심은 장비 일곱이 표에 있고 mods 가 공격력 · 방어력 · 최대 체력뿐 · 다 들어와 능력치 셋을 받음
        const double dWorkers = D("mmo_dummy_equip_workers"), dRows = D("mmo_dummy_equip_table_rows");
        int seedKnown = 0, seedWant = 0;
        for (const SeedRow& r : EQUIP_BAG)
        {
            if (r.item == POTION)
                continue;
            ++seedWant;
            const auto it = eqMods.find(r.item);
            seedKnown += (it != eqMods.end() && !it->second.other && it->second.part >= 0) ? 1 : 0;
        }
        int statLines = 0;
        for (const auto& [who, m] : eqStatOf)
            statLines += static_cast<int>(m.size());
        Check(read && equippers >= 1 && dWorkers == equippers && dRows == static_cast<double>(eqMods.size()) && !eqMods.empty() && seedKnown == seedWant &&
                  statLines == equippers * 3,
              "Q1 전제 — 더미가 센 장착꾼 " + S(dWorkers) + " (기대 " + std::to_string(equippers) + ") · 더미가 읽은 장비 줄 " + S(dRows) + " = 사본 표 장비 줄 " +
              std::to_string(eqMods.size()) + " · 표에 있고 mods 가 공격력 · 방어력 · 최대 체력 add 뿐인 심은 장비 " + std::to_string(seedKnown) + "/" + std::to_string(seedWant) +
              " · 능력치 줄 " + std::to_string(statLines) + " (기대 장착꾼 × 3 = " + std::to_string(equippers * 3) + ")");

        // Q2 더미 보냄 = 답 — 요청마다 성공(칸 패킷 둘) 하나나 기대한 거절 하나 · 답 없음 · 예상 밖 · 능력치 틀림 · 아이템 묶음 다름 0
        const char* const OPS[2] = { "equip", "unequip" };
        double sent = 0, ok = 0, rej = 0, okP[2][EQUIP_PART_COUNT] = {}, rejR[EQUIP_REASON_COUNT] = {};
        for (int op = 0; op < 2; ++op)
        {
            sent += D(std::string("mmo_dummy_equip_sent_total{op=\"") + OPS[op] + "\"}");
            for (int p = 0; p < EQUIP_PART_COUNT; ++p)
            {
                okP[op][p] = D(std::string("mmo_dummy_equip_ok_total{op=\"") + OPS[op] + "\",part=\"" + EQUIP_PART_NAMES[p] + "\"}");
                ok += okP[op][p];
            }
        }
        for (int r = 0; r < EQUIP_REASON_COUNT; ++r)
        {
            rejR[r] = D(std::string("mmo_dummy_equip_rejected_total{reason=\"") + EQUIP_REASONS[r] + "\"}");
            rej += rejR[r];
        }
        const double noAns = D("mmo_dummy_equip_no_answer_total"), odd = D("mmo_dummy_equip_unexpected_total");
        const double statsOk = D("mmo_dummy_equip_stats_ok_total"), statsWrong = D("mmo_dummy_equip_stats_wrong_total");
        const double checks = D("mmo_dummy_equip_ledger_checks_total"), mismatch = D("mmo_dummy_equip_ledger_mismatch_total");
        Check(read && sent == ok + rej && noAns == 0 && odd == 0 && statsWrong == 0 && mismatch == 0 && checks > 0,
              "Q2 더미 보냄 = 답 — 보냄 " + S(sent) + " = 성공 " + S(ok) + " + 거절 " + S(rej) + " · 답 없음 " + S(noAns) + " · 예상 밖 " + S(odd) + " · 능력치 틀림 " + S(statsWrong) +
              " · 아이템 묶음 다름 " + S(mismatch) + " (기대 같음 · 0 · 0 · 0 · 0) · 묶음 대조 " + S(checks) + " (기대 > 0)");

        // Q3 더미 = 존 — 끼우기는 강화꾼 끼우기(무기만)를 더한다. 부위별 · 사유별 열 칸 모두
        const double enhEquip = D("mmo_dummy_enhance_equip_total");
        const double zEq = Z("mmo_equip_total{op=\"equip\"}"), zUn = Z("mmo_equip_total{op=\"unequip\"}");
        double okEq = 0, okUn = 0;
        int partDiff = 0, rejDiff = 0;
        std::string partNote, rejNote;
        double zRej[EQUIP_REASON_COUNT] = {};
        for (int p = 0; p < EQUIP_PART_COUNT; ++p)
        {
            okEq += okP[0][p];
            okUn += okP[1][p];
            for (int op = 0; op < 2; ++op)
            {
                const double zp = Z(std::string("mmo_equip_part_total{op=\"") + OPS[op] + "\",part=\"" + EQUIP_PART_NAMES[p] + "\"}");
                const double want = okP[op][p] + (op == 0 && p == 0 ? enhEquip : 0);
                if (zp != want && ++partDiff <= 3)
                    partNote += std::string(" · ") + OPS[op] + "/" + EQUIP_PART_NAMES[p] + " 존 " + S(zp) + " ≠ 더미 " + S(want);
            }
        }
        for (int r = 0; r < EQUIP_REASON_COUNT; ++r)
        {
            zRej[r] = Z(std::string("mmo_equip_rejected_total{reason=\"") + EQUIP_REASONS[r] + "\"}");
            if (zRej[r] != rejR[r] && ++rejDiff <= 3)
                rejNote += std::string(" · ") + EQUIP_REASONS[r] + " 존 " + S(zRej[r]) + " ≠ 더미 " + S(rejR[r]);
        }
        Check(read && zEq == okEq + enhEquip && zUn == okUn && partDiff == 0 && rejDiff == 0,
              "Q3 더미 = 존 — 끼우기 존 " + S(zEq) + " = 장착꾼 " + S(okEq) + " + 강화꾼 " + S(enhEquip) + " · 빼기 존 " + S(zUn) + " = 장착꾼 " + S(okUn) +
              " · 부위별 다른 칸 " + std::to_string(partDiff) + " · 사유별 다른 칸 " + std::to_string(rejDiff) + " (기대 0 · 0)" + partNote + rejNote);

        // Q4 지나간 양 — 부위 다섯 모두 끼우기 · 빼기 성공 > 0 · 섞는 사유 여섯 > 0 · 안 나와야 할 넷 더미 · 존 0 · 능력치 맞음 > 0
        bool allParts = true, mixedSeen = true, otherZero = true;
        std::string partsNote, mixedNote, otherNote;
        for (int p = 0; p < EQUIP_PART_COUNT; ++p)
        {
            allParts = allParts && okP[0][p] > 0 && okP[1][p] > 0;
            partsNote += std::string(p ? " · " : "") + EQUIP_PART_NAMES[p] + " " + S(okP[0][p]) + "/" + S(okP[1][p]);
        }
        for (int r = 0; r < EQUIP_REASON_COUNT; ++r)
        {
            if (EQUIP_MIXED[r])
            {
                mixedSeen = mixedSeen && rejR[r] > 0;
                mixedNote += std::string(mixedNote.empty() ? "" : " · ") + EQUIP_REASONS[r] + " " + S(rejR[r]);
            }
            else
            {
                otherZero = otherZero && rejR[r] == 0 && zRej[r] == 0;
                otherNote += std::string(otherNote.empty() ? "" : " · ") + EQUIP_REASONS[r] + " " + S(rejR[r]) + "/" + S(zRej[r]);
            }
        }
        Check(read && sent >= equippers && allParts && mixedSeen && otherZero && statsOk > 0,
              "Q4 지나간 양 — 보냄 " + S(sent) + " (기대 " + std::to_string(equippers) + " 이상) · 부위별 끼우기/빼기 성공 " + partsNote + " (기대 모두 > 0) · 섞은 사유 " + mixedNote +
              " (기대 > 0) · 안 나와야 할 사유 더미/존 " + otherNote + " (기대 0) · 능력치 맞음 " + S(statsOk) + " (기대 > 0)");
    }

    // ── 창고 S5 · S6 — 더미를 내보낸다(나갈 때 저장) → 존이 비고 남은 저장이 0 이 된 뒤 DB 를 읽는다. 위 칸은 전부 더미 지표를 다 읽은 뒤다 ──
    {
        const bool killed = set.Kill(DUMMY);
        const bool emptied = killed && TestHelp::WaitUntil([&] { return set.Metric(mon, "mmo_players_ingame", -1) == 0; }, 20000);
        const bool settled = emptied && WaitDb([&] {
            return set.Metric(mon, "mmo_db_save_pending_leave", -1) == 0 && set.Metric(mon, "mmo_db_save_inflight", -1) == 0;
        }, 20000);
        // 창고꾼마다 금창약 합(가방 + 창고)이 10 인 수 · 전체 합 · 창고 칸(500~519)의 금창약 · 찬 창고 줄 수 — 빈 칸은 행을 안 지우고 0 으로 덮는다(ItemHandler.cpp FlushInventory)
        const std::string sql =
            "SELECT (SELECT COUNT(*) FROM (SELECT character_id, SUM(count) s FROM inventory WHERE character_id IN (" + workerList + ") AND item_id=" + std::to_string(POTION) +
            " GROUP BY character_id) t WHERE t.s=" + std::to_string(POTIONS) + "),"
            "(SELECT COALESCE(SUM(count),0) FROM inventory WHERE character_id IN (" + workerList + ") AND item_id=" + std::to_string(POTION) + "),"
            "(SELECT COALESCE(SUM(count),0) FROM inventory WHERE character_id IN (" + workerList + ") AND item_id=" + std::to_string(POTION) + " AND slot BETWEEN 500 AND 519),"
            "(SELECT COUNT(*) FROM inventory WHERE character_id IN (" + workerList + ") AND item_id<>0 AND count>0 AND slot BETWEEN 500 AND 519);";
        long long whole = -1, sum = -1, stored = -1, rows = -1;
        const auto readDb = [&] {
            const auto c = db.Row(GAME_DB, sql);
            if (c.size() == 4)
            {
                whole = std::atoll(c[0].c_str());
                sum = std::atoll(c[1].c_str());
                stored = std::atoll(c[2].c_str());
                rows = std::atoll(c[3].c_str());
            }
            return whole == workers && sum == static_cast<long long>(workers) * POTIONS && stored == stPut - stTaken;
        };
        WaitDb(readDb, 10000);
        Check(settled && stPut >= 0 && stTaken >= 0 && whole == workers && sum == static_cast<long long>(workers) * POTIONS && rows >= 1 && stored == stPut - stTaken,
              "S5 복사 없음(DB) — 더미를 내보낸 뒤 금창약 합 10 인 창고꾼 " + S(static_cast<double>(whole)) + "/" + std::to_string(workers) + " · 전체 " +
              S(static_cast<double>(sum)) + " (기대 " + std::to_string(workers * POTIONS) + ") · 찬 창고 줄 " + S(static_cast<double>(rows)) + " (기대 1 이상) · 창고 금창약 " +
              S(static_cast<double>(stored)) + " = 맡김 − 찾음 " + S(stPut - stTaken) + (settled ? "" : " · ★ 존이 안 비었거나 나갈 때 저장이 안 끝남"));
        const double failed = set.MetricSum(mon, "mmo_db_failed_total"), lost = set.MetricSum(mon, "mmo_db_save_lost_total");
        Check(failed == 0 && lost == 0, "S6 DB 실패 " + S(failed) + " · 유실 " + S(lost) + " — 나갈 때 저장까지 (기대 0 · 0)");

        // D6 — 짝끼리 주고받아 한 사람의 개수는 달라져도 모두의 합은 처음 그대로(땅은 D5 에서 비었다)
        const int64_t after = DbInt(db, "SELECT COALESCE(SUM(count),0) FROM inventory WHERE character_id IN (" + discardList + ") AND item_id=" + std::to_string(POTION) + ";");
        const int64_t moved = DbInt(db, "SELECT COUNT(*) FROM (SELECT character_id, SUM(count) s FROM inventory WHERE character_id IN (" + discardList + ") AND item_id=" +
                                        std::to_string(POTION) + " GROUP BY character_id) t WHERE t.s<>" + std::to_string(POTIONS) + ";");
        Check(settled && after == static_cast<int64_t>(discarders) * POTIONS && moved > 0,
              "D6 복사 없음(DB) — 버리기꾼 금창약 합 " + S(static_cast<double>(after)) + " (기대 " + std::to_string(discarders * POTIONS) + ") · 처음과 개수가 달라진 사람 " +
              S(static_cast<double>(moved)) + " (기대 1 이상 — 짝의 것을 주웠다)");

        // G5 — 정리꾼은 자기 것만 버리고 줍고 거래는 늘 취소한다 → 한 사람 한 사람의 아이템별 합이 심은 그대로
        const int64_t sortAfter = DbInt(db, sortWholeSql);
        Check(settled && sortAfter == sorters,
              "G5 복사 · 사라짐 없음(DB) — 아이템별 합이 심은 그대로인 정리꾼 " + S(static_cast<double>(sortAfter)) + " (기대 " + std::to_string(sorters) + ")");

        // H6 — 개수 대조(창고 S5 의 「창고 금창약 = 맡김 − 찾음」과 같은 방식). 사냥꾼은 빈 가방으로 들어갔다 →
        //   사람마다 DB 뱀 가죽 = 더미가 센 그 사람의 주운 개수 · 합 = 존 땅 더미 − 버린 수 − 사냥꾼이 상자 밖에 둔 수(D5 가 그 밖엔 남은 것 · 사라진 것이 없음을 봤다 · 한 더미 한 개) · 다른 아이템 줄 0
        {
            bool huntDbOk = false;
            const std::string text = db.Run(GAME_DB,
                "SELECT character_id, COALESCE(SUM(IF(item_id=" + std::to_string(HUNT_ITEM) + ",count,0)),0), SUM(IF(item_id NOT IN (0," + std::to_string(HUNT_ITEM) +
                ") AND count>0,1,0)) FROM inventory WHERE character_id IN (" + huntList + ") GROUP BY character_id;", huntDbOk);
            std::map<long long, long long> dbHide;
            long long dbOther = 0;
            size_t pos = 0;
            while (huntDbOk && pos < text.size())
            {
                size_t end = text.find('\n', pos);
                if (end == std::string::npos)
                    end = text.size();
                long long who = 0, hide = 0, other = 0;
                if (::sscanf_s(text.substr(pos, end - pos).c_str(), "%lld\t%lld\t%lld", &who, &hide, &other) == 3)
                {
                    dbHide[who] = hide;
                    dbOther += other;
                }
                else if (end > pos)
                    huntDbOk = false;   // 읽을 수 없는 줄 — 「못 읽음」을 0 으로 치지 않는다
                pos = end + 1;
            }
            int same = 0, pickedRead = 0;
            long long dbSum = 0, pickedSum = 0;
            std::string huntNote;
            for (const long long id : huntIds)
            {
                const auto p = huntPicked.find(id);
                const long long picked = p == huntPicked.end() ? -1 : p->second;   // -1 = 더미가 그 사람 줄을 안 냄
                const long long inDb = dbHide.count(id) ? dbHide[id] : 0;          // 줄이 없는 사람은 0(빈 가방으로 심었다)
                pickedRead += picked >= 0 ? 1 : 0;
                pickedSum += picked > 0 ? picked : 0;
                dbSum += inDb;
                if (picked == inDb)
                    ++same;
                else if (huntNote.size() < 200)
                    huntNote += " · " + std::to_string(id) + " 더미 " + std::to_string(picked) + " / DB " + std::to_string(inDb);
            }
            const double fromGround = groundZDropped >= 0 && groundOkD >= 0 && groundHuntLeft >= 0 ? groundZDropped - groundOkD - groundHuntLeft : -1;
            Check(settled && huntDbOk && hunters >= 1 && pickedRead == hunters && same == hunters && dbSum == pickedSum && static_cast<double>(dbSum) == fromGround && dbOther == 0,
                  "[개수 bot_kiln_cave_snake] H6 복사 · 사라짐 없음(DB) — DB 뱀 가죽 = 그 사람이 주운 개수인 사냥꾼 " + std::to_string(same) + "/" + std::to_string(hunters) +
                  " (더미가 줄을 낸 사람 " + std::to_string(pickedRead) + ") · DB 합 " + std::to_string(dbSum) + " = 더미 주운 개수 합 " + std::to_string(pickedSum) +
                  " = 존 땅 더미 − 버린 수 − 사냥꾼이 남김 " + S(fromGround) + " · 다른 아이템 줄 " + std::to_string(dbOther) + " (기대 0)" + huntNote);
        }

        // P5 — 개수 대조(창고 S5 의 「창고 금창약 = 맡김 − 찾음」과 같은 방식). 포털꾼은 금창약 10 · 돈 4321 로 들어가 포털만 오갔다 →
        //   DB 금창약 합 = 심은 10N = 더미가 아는 금창약 합(칸 장부) · 더미가 센 입장 뒤 가방 · 칸 · 돈 바뀜 0(포털로 오간 것 0) · 금창약 10 인 사람 N · 돈 4321 인 사람 N ·
        //   다른 아이템 줄 0 · DB 의 (맵 36 · 24,8) 줄 = 더미가 센 맵 36 사람 수 · (맵 35 · 23,9) 줄 = 맵 35 사람 수 · 그 밖 자리 0.
        //   멈춘 뒤 포털꾼은 걷던 것을 마치고 도착 자리에 섰으므로 자리를 정확히(오차 0.01) 견준다
        {
            const std::string L = portalList, potion = std::to_string(POTION);
            const std::string sql = "SELECT "
                "(SELECT COALESCE(SUM(count),0) FROM inventory WHERE character_id IN (" + L + ") AND item_id=" + potion + "),"
                "(SELECT COUNT(*) FROM (SELECT character_id, SUM(count) s FROM inventory WHERE character_id IN (" + L + ") AND item_id=" + potion + " GROUP BY character_id) t WHERE t.s=" +
                std::to_string(POTIONS) + "),"
                "(SELECT COUNT(*) FROM characters WHERE character_id IN (" + L + ") AND money=" + std::to_string(PORTAL_MONEY) + "),"
                "(SELECT COUNT(*) FROM characters WHERE character_id IN (" + L + ") AND map_id=" + std::to_string(PORTAL_MAP_DOWN) + " AND ABS(x-" + std::to_string(PORTAL_REST_DOWN[0]) +
                ")<0.01 AND ABS(y-" + std::to_string(PORTAL_REST_DOWN[1]) + ")<0.01),"
                "(SELECT COUNT(*) FROM characters WHERE character_id IN (" + L + ") AND map_id=" + std::to_string(PORTAL_MAP_UP) + " AND ABS(x-" + std::to_string(PORTAL_SPOTS[0][0]) +
                ")<0.01 AND ABS(y-" + std::to_string(PORTAL_SPOTS[0][1]) + ")<0.01),"
                "(SELECT COUNT(*) FROM characters WHERE character_id IN (" + L + ")),"
                "(SELECT COUNT(*) FROM inventory WHERE character_id IN (" + L + ") AND item_id NOT IN (0," + potion + ") AND count>0);";
            long long potions = -1, tens = -1, rich = -1, atDown = -1, atUp = -1, rows = -1, otherItems = -1;
            const auto readDb = [&] {
                const auto c = db.Row(GAME_DB, sql);
                if (c.size() == 7)
                {
                    potions = std::atoll(c[0].c_str());
                    tens = std::atoll(c[1].c_str());
                    rich = std::atoll(c[2].c_str());
                    atDown = std::atoll(c[3].c_str());
                    atUp = std::atoll(c[4].c_str());
                    rows = std::atoll(c[5].c_str());
                    otherItems = std::atoll(c[6].c_str());
                }
                return potions == static_cast<long long>(portalers) * POTIONS && atDown == static_cast<long long>(lastOnDown) && atUp == static_cast<long long>(lastOnUp);
            };
            WaitDb(readDb, 10000);
            const long long seeded = static_cast<long long>(portalers) * POTIONS;
            const long long elsewhere = rows >= 0 && atDown >= 0 && atUp >= 0 ? rows - atDown - atUp : -1;
            Check(settled && portalers >= 1 && lastBagChanges == 0 && potions == seeded && potions == portalViewPotions && tens == portalers && rich == portalers && otherItems == 0 &&
                  rows == portalers && lastOnUp >= 0 && lastOnDown >= 0 && atDown == static_cast<long long>(lastOnDown) && atUp == static_cast<long long>(lastOnUp) && elsewhere == 0,
                  "[개수 bot_map36] P5 포털을 넘어도 가방 · 돈 · 자리 그대로(DB) — 금창약 합 " + std::to_string(potions) + " = 심은 " + std::to_string(seeded) + " = 더미가 아는 " +
                  std::to_string(portalViewPotions) + " · 더미가 센 입장 뒤 가방 · 돈 바뀜 " + S(lastBagChanges) + " (기대 0) · 금창약 10 인 사람 " + std::to_string(tens) +
                  " · 돈 4321 인 사람 " + std::to_string(rich) + " (기대 " + std::to_string(portalers) + ") · 다른 아이템 줄 " + std::to_string(otherItems) + " (기대 0) · 맵 36 (24,8) 줄 " +
                  std::to_string(atDown) + " = 더미가 센 맵 36 " + S(lastOnDown) + " · 맵 35 (23,9) 줄 " + std::to_string(atUp) + " = 더미가 센 맵 35 " + S(lastOnUp) +
                  " · 그 밖 자리 " + std::to_string(elsewhere) + " (기대 0 · 줄 " + std::to_string(rows) + "/" + std::to_string(portalers) + ")");
        }

        // B6 · B7 — 배후꾼의 마력 · 자리 장부(DB). 배후꾼은 20레벨 · 마력 가득으로 들어가 배후 이동만 썼다(마력은 자연 회복이 없다) →
        //   사람마다 DB 마력(-1 = 가득 = 최대 마력) = 최대 마력 − 비용 × 그 사람의 성공 수 · 합도 같은 식 / DB 자리 = 더미가 마지막으로 안 자기 자리(0.01 안) · 맵 5.
        //   거절에도 마력을 떼거나, 옮긴 자리를 저장 표시 없이 두는 결함이 여기서 걸린다
        {
            bool blinkDbOk = false;
            const std::string text = db.Run(GAME_DB, "SELECT character_id, mp, x, y, map_id FROM characters WHERE character_id IN (" + blinkList + ");", blinkDbOk);
            struct Row
            {
                long long mp = -2;
                double x = -1, y = -1;
                int map = -1;
            };
            std::map<long long, Row> rows;
            size_t pos = 0;
            while (blinkDbOk && pos < text.size())
            {
                size_t end = text.find('\n', pos);
                if (end == std::string::npos)
                    end = text.size();
                long long who = 0, mp = 0;
                double x = 0, y = 0;
                int map = 0;
                if (::sscanf_s(text.substr(pos, end - pos).c_str(), "%lld\t%lld\t%lf\t%lf\t%d", &who, &mp, &x, &y, &map) == 5)
                    rows[who] = Row{ mp, x, y, map };
                else if (end > pos)
                    blinkDbOk = false;   // 읽을 수 없는 줄 — 「못 읽음」을 0 으로 치지 않는다
                pos = end + 1;
            }
            int mpSame = 0, posSame = 0, viewRead = 0;
            long long spent = 0, okSum = 0;
            std::string mpNote, posNote;
            for (const long long id : blinkIds)
            {
                const auto v = blinkViews.find(id);
                const auto r = rows.find(id);
                const bool haveView = v != blinkViews.end() && v->second.ok >= 0 && v->second.x >= 0 && v->second.y >= 0;
                viewRead += haveView ? 1 : 0;
                if (!haveView || r == rows.end())
                {
                    if (mpNote.size() < 200)
                        mpNote += " · " + std::to_string(id) + (haveView ? " DB 줄 없음" : " 더미 장부 없음");
                    continue;
                }
                const long long dbMp = r->second.mp < 0 ? blinkMaxMp : r->second.mp;
                const long long ok = static_cast<long long>(v->second.ok);
                const long long want = blinkMaxMp - static_cast<long long>(blink.costMp) * ok;
                spent += blinkMaxMp - dbMp;
                okSum += ok;
                if (dbMp == want)
                    ++mpSame;
                else if (mpNote.size() < 200)
                    mpNote += " · " + std::to_string(id) + " DB 마력 " + std::to_string(dbMp) + " / 기대 " + std::to_string(want) + "(성공 " + std::to_string(ok) + ")";
                if (std::fabs(r->second.x - v->second.x) <= BLINK_POS_TOL && std::fabs(r->second.y - v->second.y) <= BLINK_POS_TOL && r->second.map == BLINK_MAP)
                    ++posSame;
                else if (posNote.size() < 200)
                    posNote += " · " + std::to_string(id) + " DB (" + S(r->second.x * 100) + "," + S(r->second.y * 100) + ")/100 맵 " + std::to_string(r->second.map) +
                               " · 더미 (" + S(v->second.x * 100) + "," + S(v->second.y * 100) + ")/100";
            }
            Check(settled && blinkDbOk && blinkers >= 1 && viewRead == blinkers && mpSame == blinkers && spent == static_cast<long long>(blink.costMp) * okSum,
                  "B6 마력 장부(DB) — DB 마력 = 최대 " + std::to_string(blinkMaxMp) + " − 비용 " + std::to_string(blink.costMp) + " × 그 사람의 성공 수인 배후꾼 " + std::to_string(mpSame) + "/" +
                  std::to_string(blinkers) + " (더미가 장부를 낸 사람 " + std::to_string(viewRead) + ") · 쓴 마력 합 " + std::to_string(spent) + " = 비용 × 성공 합 " +
                  std::to_string(static_cast<long long>(blink.costMp) * okSum) + mpNote);
            Check(settled && blinkDbOk && blinkers >= 1 && posSame == blinkers,
                  "B7 자리 장부(DB) — DB x · y = 더미가 마지막으로 안 자기 자리(0.01 안) · 맵 5 인 배후꾼 " + std::to_string(posSame) + "/" + std::to_string(blinkers) + posNote);
        }

        // E7 · E8 · E9 — 강화꾼의 돈 · 단계 · 아이템(DB) — 개수 대조(창고 S5 의 「창고 금창약 = 맡김 − 찾음」과 같은 방식).
        //   더미가 직접 센 것(사람마다 쓴 돈 · 마지막 돈 · 아는 칸의 단계)을 더미를 내보낸 뒤의 DB 와 견준다. 강화는 돈만 쓰고 아이템을 만들거나 없애지 않는다
        {
            const double zSpentNow = set.Metric(mon, "mmo_enhance_money_spent_total", -1);
            bool moneyRead = false;
            const std::string mtext = db.Run(GAME_DB, "SELECT character_id, money FROM characters WHERE character_id IN (" + enhanceList + ");", moneyRead);
            int moneySame = 0;
            long long dbMoneySum = 0;
            std::string moneyNote;
            size_t pos = 0;
            while (moneyRead && pos < mtext.size())
            {
                size_t end = mtext.find('\n', pos);
                if (end == std::string::npos)
                    end = mtext.size();
                long long who = 0, money = 0;
                if (::sscanf_s(mtext.substr(pos, end - pos).c_str(), "%lld\t%lld", &who, &money) == 2)
                {
                    dbMoneySum += money;
                    const auto gm = enhMoneyOf.find(who), gs = enhSpentOf.find(who);
                    const bool same = gm != enhMoneyOf.end() && gs != enhSpentOf.end() && static_cast<double>(money) == gm->second &&
                                      static_cast<double>(money) == static_cast<double>(ENHANCE_MONEY) - gs->second;
                    if (same)
                        ++moneySame;
                    else if (moneyNote.size() < 300)
                        moneyNote += " · " + std::to_string(who) + " DB " + std::to_string(money) + " / 더미 돈 " + (gm == enhMoneyOf.end() ? std::string("없음") : S(gm->second)) +
                                     " · 2,000,000 − 쓴 돈 " + (gs == enhSpentOf.end() ? std::string("없음") : S(static_cast<double>(ENHANCE_MONEY) - gs->second));
                }
                pos = end + 1;
            }
            const double moneyWant = static_cast<double>(enhancers) * ENHANCE_MONEY - zSpentNow;
            Check(settled && moneyRead && moneySame == enhancers && zSpentNow > 0 && static_cast<double>(dbMoneySum) == moneyWant,
                  "[개수 bot_item_enhance] E7 돈 — 더미를 내보낸 뒤 DB money = 그 더미의 마지막 돈 = 2,000,000 − 그 더미가 쓴 돈인 강화꾼 " + std::to_string(moneySame) + "/" +
                  std::to_string(enhancers) + " · DB 합 " + S(static_cast<double>(dbMoneySum)) + " = 강화꾼 × 2,000,000 − 존 쓴 돈 " + S(zSpentNow) + " → " + S(moneyWant) + moneyNote);

            // E8 — DB (캐릭터, 칸, item_id, enhance) 줄이 더미가 아는 칸과 하나씩 같다 · DB 단계 합 = 더미 성공 합 = 존 성공 합
            bool cellRead = false;
            const std::string ctext = db.Run(GAME_DB, "SELECT character_id, slot, item_id, enhance FROM inventory WHERE character_id IN (" + enhanceList + ") AND item_id<>0 AND count>0;", cellRead);
            std::map<std::pair<long long, int>, std::pair<int, int>> dbCell;
            long long dbEnhSum = 0;
            pos = 0;
            while (cellRead && pos < ctext.size())
            {
                size_t end = ctext.find('\n', pos);
                if (end == std::string::npos)
                    end = ctext.size();
                long long who = 0;
                int slot = 0, item = 0, enh = 0;
                if (::sscanf_s(ctext.substr(pos, end - pos).c_str(), "%lld\t%d\t%d\t%d", &who, &slot, &item, &enh) == 4)
                {
                    dbCell[{ who, slot }] = { item, enh };
                    dbEnhSum += enh;
                }
                pos = end + 1;
            }
            std::map<std::pair<long long, int>, std::pair<int, int>> keys = dbCell;
            keys.insert(enhCellOf.begin(), enhCellOf.end());
            int cellDiff = 0;
            std::string cellNote;
            for (const auto& [key, ignored] : keys)
            {
                const auto a = enhCellOf.find(key), b = dbCell.find(key);
                if (a != enhCellOf.end() && b != dbCell.end() && a->second == b->second)
                    continue;
                if (++cellDiff <= 3)
                    cellNote += " · " + std::to_string(key.first) + " 칸 " + std::to_string(key.second) + " 더미 " +
                                (a == enhCellOf.end() ? std::string("없음") : std::to_string(a->second.first) + "+" + std::to_string(a->second.second)) + " / DB " +
                                (b == dbCell.end() ? std::string("없음") : std::to_string(b->second.first) + "+" + std::to_string(b->second.second));
            }
            Check(settled && cellRead && cellDiff == 0 && static_cast<int64_t>(dbCell.size()) == eRowsWant && static_cast<double>(dbEnhSum) == enhSuccessDummy &&
                      enhSuccessDummy == enhSuccessZone && enhSuccessDummy > 0,
                  "[개수 bot_item_enhance] E8 단계 — DB (캐릭터, 칸, 아이템, 단계) 줄 " + std::to_string(dbCell.size()) + " (기대 " + S(static_cast<double>(eRowsWant)) +
                  " = 강화꾼 × 6) · 더미가 아는 칸과 다른 줄 " + std::to_string(cellDiff) + " (기대 0) · DB 단계 합 " + S(static_cast<double>(dbEnhSum)) + " = 더미 성공 합 " +
                  S(enhSuccessDummy) + " = 존 성공 합 " + S(enhSuccessZone) + cellNote);

            // E9 — 강화꾼마다 아이템별 개수가 심은 그대로(낡은 단검 3 · 엄니 단검 1 · 독니검 1 · 금창약 5) — 강화 · 정리 · 끼우기는 아이템을 만들거나 없애지 않는다
            const int64_t enhWhole = DbInt(db, WholeBagSql(enhanceList, ENHANCE_BAG));
            Check(settled && enhWhole == enhancers,
                  "[개수 bot_item_enhance] E9 아이템 — 아이템별 개수가 심은 그대로(낡은 단검 3 · 엄니 단검 1 · 독니검 1 · 금창약 5)인 강화꾼 " + S(static_cast<double>(enhWhole)) + "/" +
                  std::to_string(enhancers));
        }

        // F9 — 친구꾼의 DB 줄 = 더미 장부(내보낸 뒤 · 저장이 끝난 뒤). 친구 줄은 저장 묶음 밖(요청마다 DB 답 뒤에 성공)이라 내보내기와 상관없지만 같은 자리에서 본다
        {
            bool friendRead = false;
            const std::string ftext = db.Run(GAME_DB, "SELECT character_id, friend_id FROM character_friend WHERE character_id IN (" + friendList + ") AND active=1;", friendRead);
            std::set<std::pair<long long, long long>> friendRowsDb;
            size_t pos = 0;
            while (friendRead && pos < ftext.size())
            {
                size_t end = ftext.find('\n', pos);
                if (end == std::string::npos)
                    end = ftext.size();
                long long who = 0, mate = 0;
                if (::sscanf_s(ftext.substr(pos, end - pos).c_str(), "%lld\t%lld", &who, &mate) == 2)
                    friendRowsDb.insert({ who, mate });
                pos = end + 1;
            }
            std::vector<std::pair<long long, long long>> onlyDb, onlyDummy;
            std::set_difference(friendRowsDb.begin(), friendRowsDb.end(), friendRowsDummy.begin(), friendRowsDummy.end(), std::back_inserter(onlyDb));
            std::set_difference(friendRowsDummy.begin(), friendRowsDummy.end(), friendRowsDb.begin(), friendRowsDb.end(), std::back_inserter(onlyDummy));
            std::string note;
            for (size_t k = 0; k < onlyDb.size() && k < 3; ++k)
                note += " · DB 에만 " + std::to_string(onlyDb[k].first) + "→" + std::to_string(onlyDb[k].second);
            for (size_t k = 0; k < onlyDummy.size() && k < 3; ++k)
                note += " · 더미에만 " + std::to_string(onlyDummy[k].first) + "→" + std::to_string(onlyDummy[k].second);
            Check(settled && friendRead && onlyDb.empty() && onlyDummy.empty() && !friendRowsDb.empty(),
                  "F9 DB = 더미 장부 — 친구꾼의 active 줄 " + std::to_string(friendRowsDb.size()) + " · 더미 장부 줄 " + std::to_string(friendRowsDummy.size()) + " · 다른 줄 " +
                  std::to_string(onlyDb.size() + onlyDummy.size()) + " (기대 0 · 줄 > 0)" + note);
        }

        // DU7 — 결투는 아무것도 안 바꾼다(설계 맨 앞 줄 「아이템 · 돈이 오감: 아니오」 · 진 쪽은 죽음 처리를 안 탄다). 더미를 내보낸 뒤
        //   존의 열린 결투 · 신청 표 0 · DB 의 결투꾼이 심은 값 그대로(레벨 · 경험치 · 직업 · 맵 0 · 돈 100 · 금창약 셋 한 줄 · 다른 가방 줄 0) · 자리도 그대로(결투꾼은 안 걷는다 · 오차 0.01)
        {
            const double zActiveOut = set.Metric(mon, "mmo_duel_active"), zPendingOut = set.Metric(mon, "mmo_duel_pending_requests");
            std::string posSql = "SELECT COUNT(*) FROM characters WHERE map_id=0 AND (";
            for (size_t k = 0; k < duelIds.size(); ++k)
            {
                const int* spot = DUEL_SPOTS[(k / 2) % 15];
                posSql += std::string(k ? " OR " : "") + "(character_id=" + std::to_string(duelIds[k]) + " AND ABS(x-" + std::to_string(spot[0] + (k % 2 == 0 ? 0 : DUEL_GAP)) +
                          ")<0.01 AND ABS(y-" + std::to_string(spot[1]) + ")<0.01)";
            }
            posSql += duelIds.empty() ? "0);" : ");";
            long long sameC = -1, sameA = -1, pots = -1, bagRows = -1, atSpot = -1;
            // 체력 — 죽은 채 저장(hp 0)인 결투꾼 0 · 진 채 살아서 저장(hp 1)인 응수자 1 이상(지나간 양 — 결투 설계 12-2 DU7)
            const std::string deadSql = "SELECT COUNT(*) FROM characters WHERE character_id IN (" + duelList + ") AND hp=0;";
            const std::string atOneSql = "SELECT COUNT(*) FROM characters WHERE character_id IN (" + duelAnswererList + ") AND hp=1;";
            long long deadSaved = -1, atOne = -1;
            const auto readDb = [&] {
                const auto c = db.Row(GAME_DB, duelSameSql);
                if (c.size() == 4)
                {
                    sameC = std::atoll(c[0].c_str());
                    sameA = std::atoll(c[1].c_str());
                    pots = std::atoll(c[2].c_str());
                    bagRows = std::atoll(c[3].c_str());
                }
                atSpot = DbInt(db, posSql);
                deadSaved = DbInt(db, deadSql);
                atOne = DbInt(db, atOneSql);
                return sameC == duelPairs && sameA == duelPairs && pots == duelers && bagRows == duelers && atSpot == duelers && deadSaved == 0 && atOne >= 1;
            };
            WaitDb(readDb, 10000);
            Check(settled && duelPairs >= 1 && zActiveOut == 0 && zPendingOut == 0 && sameC == duelPairs && sameA == duelPairs && pots == duelers && bagRows == duelers && atSpot == duelers &&
                      deadSaved == 0 && atOne >= 1,
                  "DU7 결투 뒤 그대로(DB) — 더미를 내보낸 뒤 존 열린 결투 " + S(zActiveOut) + " · 신청 표 " + S(zPendingOut) + " (기대 0 · 0) · 심은 그대로인 도전자 " +
                  std::to_string(sameC) + " · 응수자 " + std::to_string(sameA) + " (기대 " + std::to_string(duelPairs) + ") · 금창약 셋 줄 " + std::to_string(pots) +
                  " · 가방 줄 " + std::to_string(bagRows) + " · 제자리 " + std::to_string(atSpot) + " (기대 " + std::to_string(duelers) + ") · hp 0 으로 저장 " +
                  std::to_string(deadSaved) + " (기대 0) · hp 1 로 저장된 응수자 " + std::to_string(atOne) + " (기대 1 이상)");
        }

        // 장착꾼 Q5 ~ Q8 — 더미를 내보낸 뒤(나갈 때 저장이 끝난 뒤) DB 가방 · 착용 줄을 읽어 더미가 직접 센 것과 견준다
        {
            std::map<std::pair<long long, int>, std::pair<int, int>> dbEq;   // (캐릭터, 칸) → (아이템, 개수)
            bool eqRead = false;
            const std::string etext = db.Run(GAME_DB, "SELECT character_id, slot, item_id, count FROM inventory WHERE character_id IN (" + equipList +
                                                          ") AND item_id<>0 AND count>0;", eqRead);
            size_t pos = 0;
            while (eqRead && pos < etext.size())
            {
                size_t end = etext.find('\n', pos);
                if (end == std::string::npos)
                    end = etext.size();
                long long who = 0;
                int slot = 0, item = 0, count = 0;
                if (::sscanf_s(etext.substr(pos, end - pos).c_str(), "%lld\t%d\t%d\t%d", &who, &slot, &item, &count) == 4)
                    dbEq[{ who, slot }] = { item, count };
                pos = end + 1;
            }

            // Q5 능력치 끝값 — 더미의 마지막 공격력 · 방어력 · 최대 체력 = 사본 레벨 표(직업, 레벨) 바탕 + DB 착용 줄의 mods 합(장착꾼은 강화 · 버프가 없다)
            int statSame = 0;
            std::string statNote;
            for (size_t k = 0; k < equipIds.size(); ++k)
            {
                const long long id = equipIds[k];
                const LevelBase& base = (k % 2 == 0) ? eqBaseA : eqBaseB;
                long long atk = base.attack, def = base.defense, hp = base.maxHp;
                for (int w = 0; w < EQUIP_PART_COUNT; ++w)
                {
                    const auto cell = dbEq.find({ id, 900 + w });
                    if (cell == dbEq.end())
                        continue;
                    const auto m = eqMods.find(cell->second.first);
                    if (m == eqMods.end())
                        continue;
                    atk += m->second.attack;
                    def += m->second.defense;
                    hp += m->second.maxHp;
                }
                const auto s = eqStatOf.find(id);
                const auto get = [&](const char* n) { if (s == eqStatOf.end()) return -1.0; const auto it = s->second.find(n); return it == s->second.end() ? -1.0 : it->second; };
                const double da = get("attack"), dd = get("defense"), dh = get("max_hp");
                if (da == atk && dd == def && dh == hp)
                    ++statSame;
                else if (statNote.size() < 300)
                    statNote += " · " + std::to_string(id) + " 더미 " + S(da) + "/" + S(dd) + "/" + S(dh) + " ≠ 표 " + std::to_string(atk) + "/" + std::to_string(def) + "/" + std::to_string(hp);
            }
            Check(settled && eqRead && equippers >= 1 && statSame == equippers,
                  "Q5 능력치 끝값 — 더미의 마지막 공격력/방어력/최대 체력 = 레벨 표 바탕 + DB 착용 줄 mods 합인 장착꾼 " + std::to_string(statSame) + "/" + std::to_string(equippers) + statNote);

            // Q6 불러오기 — 부위가 칸과 다른 줄 0(시험 · 더미가 그런 줄을 안 만든다) · 지나간 양: 장착꾼 가방을 다 읽었다
            const double wrongPart = set.Metric(mon, "mmo_inv_load_skipped_total{reason=\"wrong_part\"}", -1), loadedSlots = set.Metric(mon, "mmo_inv_loaded_slots_total", -1);
            Check(wrongPart == 0 && loadedSlots >= static_cast<double>(qRowsWant),
                  "Q6 불러오기 — 존 wrong_part 건너뜀 " + S(wrongPart) + " (기대 0) · 불러온 칸 " + S(loadedSlots) + " (기대 장착꾼 × 8 = " + S(static_cast<double>(qRowsWant)) + " 이상)");

            // Q7 칸 장부 — DB (캐릭터, 칸, 아이템, 개수) 줄이 더미가 아는 칸과 하나씩 같다 · 줄 수 = 장착꾼 × 8(끼우기 · 빼기는 옮기기만 — 줄이 늘거나 줄지 않는다)
            std::map<std::pair<long long, int>, std::pair<int, int>> keys = dbEq;
            keys.insert(eqCellOf.begin(), eqCellOf.end());
            int cellDiff = 0;
            std::string cellNote;
            for (const auto& [key, ignored] : keys)
            {
                const auto a = eqCellOf.find(key), b = dbEq.find(key);
                if (a != eqCellOf.end() && b != dbEq.end() && a->second == b->second)
                    continue;
                if (++cellDiff <= 3)
                    cellNote += " · " + std::to_string(key.first) + " 칸 " + std::to_string(key.second) + " 더미 " +
                                (a == eqCellOf.end() ? std::string("없음") : std::to_string(a->second.first) + "x" + std::to_string(a->second.second)) + " / DB " +
                                (b == dbEq.end() ? std::string("없음") : std::to_string(b->second.first) + "x" + std::to_string(b->second.second));
            }
            Check(settled && eqRead && cellDiff == 0 && static_cast<int64_t>(dbEq.size()) == qRowsWant && !eqCellOf.empty(),
                  "[개수 bot_equip_parts] Q7 칸 장부 — DB (캐릭터, 칸, 아이템, 개수) 줄 " + std::to_string(dbEq.size()) + " (기대 " + S(static_cast<double>(qRowsWant)) +
                  " = 장착꾼 × 8) · 더미가 아는 칸 " + std::to_string(eqCellOf.size()) + " · 다른 칸 " + std::to_string(cellDiff) + " (기대 0)" + cellNote);

            // Q8 아이템 — 장착꾼마다 아이템별 개수가 심은 그대로 · DB 착용 줄의 아이템 부위 = 그 칸 · B형 머리 칸에 시험 투구 · 몸통 칸에 시험 갑옷이 없다(직업 · 레벨 거절이 지켜짐)
            const int64_t eqWhole = DbInt(db, WholeBagSql(equipList, EQUIP_BAG));
            int partBad = 0, bForbidden = 0;
            for (const auto& [key, cell] : dbEq)
            {
                if (key.second < 900 || key.second >= 900 + EQUIP_PART_COUNT)
                    continue;
                const auto m = eqMods.find(cell.first);
                partBad += (m == eqMods.end() || m->second.part != key.second - 900) ? 1 : 0;
                const bool isB = std::find(equipBIds.begin(), equipBIds.end(), key.first) != equipBIds.end();
                bForbidden += (isB && ((key.second == 901 && cell.first == 9001) || (key.second == 902 && cell.first == 9002))) ? 1 : 0;
            }
            Check(settled && eqRead && eqWhole == equippers && partBad == 0 && bForbidden == 0,
                  "[개수 bot_equip_parts] Q8 아이템 — 아이템별 개수가 심은 그대로인 장착꾼 " + S(static_cast<double>(eqWhole)) + "/" + std::to_string(equippers) +
                  " · 부위가 칸과 다른 착용 줄 " + std::to_string(partBad) + " · B형 901 = 9001 · 902 = 9002 줄 " + std::to_string(bForbidden) + " (기대 0 · 0)");
        }

        // C1 — 사람 · 칸 · 아이템 · 개수를 하나씩
        Ledger dbCells;
        const int keepers = workers + discarders + sorters + hunters + portalers;   // 칸 장부를 내는 사람
        const bool dbRead = DbLedger(db, workerList + "," + discardList + "," + sortList + "," + huntList + "," + portalList, dbCells);
        std::string diffNote;
        const int diff = LedgerDiff(dummyCells, dbCells, diffNote);
        Check(settled && dbRead && views == keepers && !dummyCells.empty() && diff == 0,
              "C1 칸 대조 — 장부를 낸 더미 " + S(views) + " (기대 " + std::to_string(keepers) + ") · 더미가 아는 칸 " + std::to_string(dummyCells.size()) + " = DB 줄 " +
              std::to_string(dbCells.size()) + " · 다른 칸 " + std::to_string(diff) + " (기대 0)" + diffNote);
    }

    const int rc = TestHelp::Finish("bot_dummy_qa");
    if (rc != 0)
    {
        const std::string tail = log.size() > 1500 ? log.substr(log.size() - 1500) : log;
        std::printf("--- 존 로그 끝\n%s\n", tail.c_str());
        const std::string wlog = set.Log(WORLD);
        std::printf("--- 월드 로그 끝\n%s\n", (wlog.size() > 1500 ? wlog.substr(wlog.size() - 1500) : wlog).c_str());
        sb.Keep();
    }
    return rc;
}
