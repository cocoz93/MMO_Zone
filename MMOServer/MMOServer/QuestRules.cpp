#include "QuestRules.h"

#if USE_QUEST

namespace QuestRules
{
namespace
{
    // NPC 앞 셋(못 찾음 · 손 밖 · 이 NPC 의 퀘스트가 아님) — 받기와 완료가 같은 차례로 본다. 통과 = COUNT
    QuestReject CheckNpc(const QuestDef* def, const QuestAsker& who, bool turnIn)
    {
        if (who.npc == QuestNpcSeen::NOT_FOUND)
            return QuestReject::NO_NPC;
        if (who.npc == QuestNpcSeen::OUT_OF_REACH)
            return QuestReject::NOT_IN_REACH;
        if (def == nullptr || (turnIn ? def->turnInNpcId : def->giverNpcId) != who.npcId)
            return QuestReject::NOT_GIVER;
        return QuestReject::COUNT;
    }
}

QuestReject CheckAccept(const QuestDef* def, const CQuestLog& log, const QuestAsker& who)
{
    if (who.dead)
        return QuestReject::DEAD;

    const QuestReject npc = CheckNpc(def, who, false);
    if (npc != QuestReject::COUNT)
        return npc;

    if (who.level < def->minLevel)
        return QuestReject::LEVEL;
    if (def->prevQuestId != 0 && !log.HasFinished(def->prevQuestId))
        return QuestReject::PREV;

    // 진행 중이면 한 번짜리든 반복이든 ALREADY. 끝낸 것은 한 번짜리만(DONE) — 반복은 끝내면 NONE 으로 돌아와 다시 받는다
    const QuestProgress* mine = log.Find(def->questId);
    if (mine != nullptr && (mine->state == QuestState::ACTIVE || mine->state == QuestState::DONE))
        return QuestReject::ALREADY;

    if (log.ActiveCount() >= QUEST_MAX_ACTIVE)
        return QuestReject::FULL;

    return QuestReject::COUNT;
}

QuestReject CheckComplete(const QuestDef* def, const CQuestLog& log, const QuestAsker& who, const int32_t (&have)[QuestDef::MAX_GOALS])
{
    if (who.dead)
        return QuestReject::DEAD;
    if (who.bagLocked)
        return QuestReject::IN_TRADE;

    const QuestReject npc = CheckNpc(def, who, true);
    if (npc != QuestReject::COUNT)
        return npc;

    const QuestProgress* mine = log.Find(def->questId);
    if (mine == nullptr || mine->state != QuestState::ACTIVE)
        return QuestReject::NOT_ACTIVE;

    // 잡기를 먼저 본다 — 둘 다 모자라면 NOT_DONE 이 먼저 나간다(플랜 3절 3 의 순서 「KILL 을 다 셌다 → COLLECT 가 가방에 다 있다」)
    for (int g = 0; g < def->goalCount; ++g)
    {
        if (def->goals[g].kind == QuestGoalKind::KILL && mine->progress[g] < def->goals[g].count)
            return QuestReject::NOT_DONE;
    }
    for (int g = 0; g < def->goalCount; ++g)
    {
        if (def->goals[g].kind == QuestGoalKind::COLLECT && have[g] < def->goals[g].count)
            return QuestReject::NO_ITEM;
    }
    return QuestReject::COUNT;
}

QuestReject CheckAbandon(const CQuestLog& log, int32_t questId)
{
    const QuestProgress* mine = log.Find(questId);
    if (mine == nullptr || mine->state != QuestState::ACTIVE)
        return QuestReject::NOT_ACTIVE;
    return QuestReject::COUNT;
}
}

#endif // USE_QUEST
