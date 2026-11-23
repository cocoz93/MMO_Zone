// ==========================================================================
// CQuestHandler — 퀘스트: 진행 내보내기 · 처치 세기 받기 (USE_QUEST · 퀘스트 플랜 1 · 3절)
//
// [책임]
//  - 바뀐 진행 줄 내보내기(FlushQuests — 줄마다 S2C_QUEST_STATE 한 장 · 최종값) — 진행을 바꾸는 길이 늘어도 내보내는 길은 여기 하나다
//    (가방의 CItemHandler::FlushInventory 와 같은 꼴)
//  - 처치 한 번 받기(OnMonsterKill — 보상을 받는 사람마다 CRewardHandler 가 부른다) → 세기(CQuestSystem) → 오른 줄 내보내기
//  - (예정 · 퀘스트 조각 6) 받기 · 완료 · 포기 요청 처리기와 그 등록 · NPC 찾기 · 거절 패킷 · 입장 목록
//
// [경계]
//  판정 · 적용은 CQuestSystem, 진행 줄 보관은 CPlayer::_quests(CQuestLog). 저장은 안 건드린다 —
//  처치 세기는 표시만 남긴다 — 그 표시를 주기 저장이 싣는 것은 예정(퀘스트 조각 5 · 플랜 2-3).
//
// [모르는 것]
//  전투 · 누가 보상을 받나(CRewardHandler 가 고른다) · 퀘스트 규칙.
// ==========================================================================
#pragma once

#include <cstdint>

#include "BuildConfig.h"   // USE_QUEST — 안 읽으면 아래 #if 가 조용히 0 이 된다

#if USE_QUEST

class CPlayer;
class CSessionHub;
class CQuestSystem;

class CQuestHandler
{
public:
    // ★ 참조만 든다 — 부르는 쪽(CGameServer)은 넘기는 것들(세션 허브 · 퀘스트 규칙)보다 뒤에 이것을 선언해야 한다.
    CQuestHandler(CSessionHub& sessionHub, CQuestSystem& questSystem)
        : _sessionHub(sessionHub), _questSystem(questSystem) {}

    // 처치 하나 — 보상을 받는 사람마다(막타 · 방 보상 · 필드 보스 셋 다 CRewardHandler::GrantKillReward 한 곳에서).
    //   센 수가 오른 줄만 내보낸다. 진행 중인 퀘스트가 없는 사람(부하 더미 전부)은 세기의 첫 줄에서 돌아간다.
    void OnMonsterKill(CPlayer* player, int32_t monsterId);

    // 바뀐 진행 줄을 줄마다 S2C_QUEST_STATE 로(바뀐 줄이 없으면 아무것도 안 간다)
    void FlushQuests(CPlayer* player);

private:
    CSessionHub&  _sessionHub;    // 진행 패킷(본인)
    CQuestSystem& _questSystem;   // 세기
};

#endif // USE_QUEST
