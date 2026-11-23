#pragma once

#include <cstdint>

#include "BuildConfig.h"   // USE_QUEST — 안 읽으면 아래 #if 가 조용히 0 이 된다

#if USE_QUEST

#include "QuestTable.h"   // QuestDef · QuestGoalKind
#include "QuestLog.h"     // CQuestLog

// ==========================================================================
// QuestRules — 받기 · 완료 · 포기 판정과 처치 세기 (USE_QUEST · 퀘스트 플랜 3절)
//
// [왜 따로 떼었나] 판정은 「표 한 줄 + 그 사람의 진행 + 요청한 사람에 대해 본 것(QuestAsker)」만 있으면 된다.
//        CPlayer · 존 · 가방을 안 받게 두어 서버를 안 띄우고 사유마다 시험한다(Tests/QuestRuleTest.cpp).
//        사람과 NPC 에서 QuestAsker 를 채우는 일 · 가방 세기 · 보상 넣기는 CQuestSystem 이 한다.
// [순서] 겹치면 먼저 걸린 하나로 답한다(상점과 같은 꼴). 통과 = COUNT.
// ==========================================================================

// 거절 사유 — 와이어 QuestFail 과 같은 열(CQuestHandler 가 switch 로 옮긴다 · 상점의 ShopReject → ShopFail 과 같은 꼴)
enum class QuestReject : uint8_t
{
    DEAD,           // 쓰러져 있다
    NO_NPC,         // 그 번호의 캐릭터를 주변에서 못 찾음 · 말 걸기 칸 없음(NPC 아님)
    NOT_IN_REACH,   // 그 NPC 의 손 닿는 범위(지금 자리 + 표의 반경) 밖
    NOT_GIVER,      // 받기 = 이 NPC 가 주는 퀘스트가 아니다 · 완료 = 이 NPC 가 끝내는 퀘스트가 아니다(표에 없는 번호 포함)
    LEVEL,          // 받기 — 레벨이 minLevel 밑
    PREV,           // 받기 — 선행 퀘스트를 아직 안 끝냈다
    ALREADY,        // 받기 — 이미 진행 중 · 한 번짜리를 이미 끝냈다
    FULL,           // 받기 — 진행 중인 퀘스트가 상한(QUEST_MAX_ACTIVE)
    IN_TRADE,       // 완료 — 가방에 거래 잠금이 있다(모은 물건을 빼야 한다 — 상점 팔기 · 물약 쓰기의 IN_TRADE 와 같은 까닭)
    NOT_ACTIVE,     // 완료 · 포기 — 진행 중이 아니다
    NOT_DONE,       // 완료 — 잡을 몬스터를 다 못 셌다
    NO_ITEM,        // 완료 — 모을 물건이 가방에 다 없다
    COUNT
};

// 요청한 NPC 를 어떻게 찾았나 — 찾기(주변 섹터)와 반경 식은 부르는 쪽이 한다(상점의 CheckNpc 와 같은 판정)
enum class QuestNpcSeen : uint8_t
{
    NOT_FOUND,      // 못 찾음 · NPC 가 아님
    OUT_OF_REACH,   // 찾았지만 손이 안 닿는다
    IN_REACH,       // 손이 닿는다 — npcId 가 그 NPC 의 표 번호 (NEAR · FAR 는 윈도 헤더 매크로라 못 쓴다)
};

// 요청한 사람에 대해 부르는 쪽(CQuestSystem)이 본 것
struct QuestAsker
{
    bool         dead      = false;
    bool         bagLocked = false;   // 가방에 거래 잠금(칸 · 돈)이 하나라도 있다 — CInventory::HasLocks
    int32_t      level     = 1;
    QuestNpcSeen npc       = QuestNpcSeen::NOT_FOUND;
    int32_t      npcId     = 0;       // npc == IN_REACH 일 때만 뜻이 있다(NPC 표 번호)
};

namespace QuestRules
{
    // 받기 — def = 요청한 번호의 표 줄(없으면 nullptr).
    //   순서: DEAD → NO_NPC → NOT_IN_REACH → NOT_GIVER → LEVEL → PREV → ALREADY → FULL (퀘스트 플랜 3절 1)
    QuestReject CheckAccept(const QuestDef* def, const CQuestLog& log, const QuestAsker& who);

    // 완료 — have[i] = 목표 i 가 COLLECT 일 때 가방에 든 그 물건 수(거래 잠금 칸 빼고 · 부르는 쪽이 센다). 다른 목표 칸은 안 본다.
    //   순서: DEAD → IN_TRADE → NO_NPC → NOT_IN_REACH → NOT_GIVER → NOT_ACTIVE → NOT_DONE → NO_ITEM (퀘스트 플랜 3절 3)
    //   TALK 목표는 볼 것이 없다 — 끝내는 NPC 에게 이 요청을 낸 것이 곧 「가서 말했다」다
    QuestReject CheckComplete(const QuestDef* def, const CQuestLog& log, const QuestAsker& who, const int32_t (&have)[QuestDef::MAX_GOALS]);

    // 포기 — 진행 중이면 통과(NPC 없이 어디서든 · 쓰러져 있어도 — 아무것도 안 얻는 동작이라)
    QuestReject CheckAbandon(const CQuestLog& log, int32_t questId);

    // 처치 하나를 센다 — 진행 중인 퀘스트마다 KILL 목표가 그 몬스터면 1 을 더한다(목표 수에서 멈춤). 하나라도 올랐으면 true.
    //   findDef(questId) → const QuestDef*(표에서 사라진 번호면 nullptr — 그 줄은 안 센다).
    //   진행 중인 퀘스트가 없는 사람(부하 더미 전부)은 첫 줄에서 돌아간다(퀘스트 플랜 3절 2).
    template <class FindDef>
    bool CountKill(CQuestLog& log, int32_t monsterId, FindDef&& findDef)
    {
        if (log.ActiveCount() == 0)
            return false;
        bool any = false;
        for (const int32_t questId : log.ActiveIds())
        {
            const QuestDef* def = findDef(questId);
            if (def == nullptr)
                continue;
            for (int g = 0; g < def->goalCount; ++g)
            {
                const QuestGoal& goal = def->goals[g];
                if (goal.kind == QuestGoalKind::KILL && goal.id == monsterId)
                    any |= log.AddProgress(questId, g, static_cast<uint16_t>(goal.count));
            }
        }
        return any;
    }
}

#endif // USE_QUEST
