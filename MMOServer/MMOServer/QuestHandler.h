// ==========================================================================
// CQuestHandler — 퀘스트: 받기 · 완료 · 포기 요청 · 진행 내보내기 · 처치 세기 받기 (USE_QUEST · 퀘스트 플랜 1 · 3절)
//
// [책임]
//  - 받은 패킷 셋의 처리기와 그 등록(RegisterRoutes — 받기 · 완료 · 포기) — 컨텐츠 모듈이 자기 줄을 등록한다
//  - 요청이 가리킨 NPC 를 주변에서 찾기(NpcLookup::FindAround — 상점과 같은 찾기)
//  - 결과 내보내기 — 거절이면 S2C_QUEST_FAIL(사유 · 와이어 값으로 옮겨서) · 통과면 바뀐 진행 줄(FlushQuests)
//    완료는 그 앞에 보상 뒤처리: 가방 · 돈 내보내기(FlushInventory — 칸 패킷 + S2C_MONEY + 틱 끝 저장 요청) · 경험치 알림 ·
//    레벨업 틱 끝 저장 · 가방에 안 들어간 보상은 발밑 땅에 그 사람 것으로(방 보상과 같은 길)
//  - 바뀐 진행 줄 내보내기(FlushQuests — 줄마다 S2C_QUEST_STATE 한 장 · 최종값) — 진행을 바꾸는 길이 늘어도 내보내는 길은 여기 하나다
//    (가방의 CItemHandler::FlushInventory 와 같은 꼴 · 패킷을 만드는 곳은 CSelfNotifier::SendQuestState)
//  - 처치 한 번 받기(OnMonsterKill — 보상을 받는 사람마다 CRewardHandler 가 부른다) → 세기(CQuestSystem) → 오른 줄 내보내기
//  - 운영자 채움 · 처음(GmFill · GmReset — /quest · GM 명령 조각 9) → 규칙(CQuestSystem) → 바뀐 칸 · 진행 줄 내보내기 · 틱 끝 저장
//
// [경계]
//  판정 · 적용 · 지표는 CQuestSystem, 진행 줄 보관은 CPlayer::_quests(CQuestLog). 입장 목록은 도착 차례(CPlayerPlacement::NotifyArrival)가
//  CSelfNotifier::SendQuestList 로 보낸다. 서버는 「NPC 창을 열었다」는 상태를 안 든다 — 요청마다 처음부터 다시 본다(상점과 같다).
//  진행 줄의 저장(받기 · 포기 · 완료의 틱 끝 저장 요청과 묶음 싣기)은 예정 — 퀘스트 조각 5. 처치 세기는 표시만 남긴다(플랜 2-3).
//
// [모르는 것]
//  전투 · 누가 보상을 받나(CRewardHandler 가 고른다) · 퀘스트 규칙 · 대사(웹 혼자 — 서버 왕복 없음).
// ==========================================================================
#pragma once

#include <Identity/GameIds.h>
#include <cstdint>

#include "BuildConfig.h"   // USE_QUEST · USE_DB_WORKER — 안 읽으면 아래 #if 가 조용히 0 이 된다

#if USE_QUEST

class CPlayer;
class CSerialBuffer;
class CPacketRoutes;
class CSessionHub;
class CSelfNotifier;
class CItemHandler;
class CQuestSystem;
class CMapManager;
#if USE_DB_WORKER
class CCharacterStore;
#endif
enum class QuestReject : uint8_t;
enum class QuestGmFill : uint8_t;
struct QuestCompleteResult;

class CQuestHandler
{
public:
    // ★ 참조만 든다 — 부르는 쪽(CGameServer)은 넘기는 것들(세션 허브 · 본인 알림 · CItemHandler · 저장소 · 퀘스트 규칙 · 맵 관리자 · 틱 번호)보다
    //   뒤에 이것을 선언해야 한다(멤버는 선언 순서로 세워진다). 생성 중엔 쓰지 않는다.
    CQuestHandler(CSessionHub& sessionHub, CSelfNotifier& selfNotifier, CItemHandler& itemHandler,
#if USE_DB_WORKER
                  CCharacterStore& characterStore,
#endif
                  CQuestSystem& questSystem, CMapManager& mapManager, const uint64_t& frameCount)
        : _sessionHub(sessionHub), _selfNotifier(selfNotifier), _itemHandler(itemHandler)
#if USE_DB_WORKER
        , _characterStore(characterStore)
#endif
        , _questSystem(questSystem), _mapManager(mapManager), _frameCount(frameCount) {}

    // 받은 패킷 등록 — 받기 · 완료 · 포기. 게임 서버의 등록(RegisterRoutes)이 부른다. false = 등록 실패(기동 거절).
    //   퀘스트를 끈 빌드(USE_QUEST 0)는 이 클래스가 없어 크기 줄도 없다 — 요청은 분기 표가 조용히 버린다(상점과 같은 꼴).
    bool RegisterRoutes(CPacketRoutes& routes);

    // 처치 하나 — 보상을 받는 사람마다(막타 · 방 보상 · 필드 보스 셋 다 CRewardHandler::GrantKillReward 한 곳에서).
    //   센 수가 오른 줄만 내보낸다. 진행 중인 퀘스트가 없는 사람(부하 더미 전부)은 세기의 첫 줄에서 돌아간다.
    void OnMonsterKill(CPlayer* player, int32_t monsterId);

    // 바뀐 진행 줄을 줄마다 S2C_QUEST_STATE 로(바뀐 줄이 없으면 아무것도 안 간다)
    void FlushQuests(CPlayer* player);

    // 운영자 채움 · 처음(/quest — GM 명령 조각 9 · CCommandHandler 가 부른다). 바꾸기는 규칙(CQuestSystem::GmFill · GmReset),
    //   내보내기 · 저장은 받기 · 완료 · 포기와 같은 길 — 바뀐 칸(채움의 모으기 물건) · 진행 줄을 내보내고 진행 줄이 바뀌었으면 이 틱 끝 저장(SaveReason::QUEST).
    //   답 글자는 부르는 쪽이 결과로 고른다.
    QuestGmFill GmFill(CPlayer* player, int32_t questId);
    bool GmReset(CPlayer* player, int32_t questId);

private:
    void RecvAccept(CPlayer* player, CSerialBuffer* pMsg);
    void RecvComplete(CPlayer* player, CSerialBuffer* pMsg);
    void RecvAbandon(CPlayer* player, CSerialBuffer* pMsg);

    // 결과 내보내기 — 거절이면 S2C_QUEST_FAIL(요청의 번호 그대로) · 통과(COUNT)면 FlushQuests
    void Finish(CPlayer* player, int32_t questId, QuestReject reject);
    // 완료가 통과했을 때 보상 뒤처리(가방 · 돈 · 경험치 · 레벨업 저장 · 넘친 보상 땅) — 진행 줄보다 먼저 내보낸다
    void FinishReward(CPlayer* player, const QuestCompleteResult& result);

    CSessionHub&     _sessionHub;      // 거절 패킷(본인)
    CSelfNotifier&   _selfNotifier;    // 진행 패킷 · 경험치 알림(본인)
    CItemHandler&    _itemHandler;     // 칸 · 돈 내보내기 + 틱 끝 저장 요청 한 곳 · 땅 아이템 묶음
#if USE_DB_WORKER
    CCharacterStore& _characterStore;  // 레벨업 틱 끝 저장 요청
#endif
    CQuestSystem&    _questSystem;     // 판정 · 적용 · 세기
    CMapManager&     _mapManager;      // NPC 찾기 · 넘친 보상을 놓을 존
    const uint64_t&  _frameCount;      // 게임 루프의 틱 번호 — 빌린 것, 읽기만(땅 수명)
};

#endif // USE_QUEST
