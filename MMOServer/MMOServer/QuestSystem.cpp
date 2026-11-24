#include "QuestSystem.h"

#if USE_QUEST

#include <algorithm>
#include <cassert>

#include "Player.h"          // 생사 · 레벨 · 경험치 · 가방 · 자리 · 진행(_quests)
#include "Character.h"       // 말 걸기 칸(Talk) · NPC 의 지금 자리
#include "GameDataFiles.h"   // 퀘스트 표 · 아이템 표 · NPC 줄(NpcDef)
#include "StatSystem.h"      // GainExp — 몬스터 경험치와 같은 길
#include "Reach.h"           // 손 닿는 범위 식 — 상점 · 포털과 같은 한 곳
#include "GameMonitor.h"     // 성공 · 거절 · 처치 세기 · 땅으로 간 보상(_quest)

CQuestSystem::CQuestSystem(const CGameDataFiles& tables, CStatSystem& statSystem, CGameMonitor& gameMonitor)
    : _tables(tables)
    , _statSystem(statSystem)
    , _gameMonitor(gameMonitor)
{
}

QuestReject CQuestSystem::Count(QuestReject r)
{
    if (r != QuestReject::COUNT)
        _gameMonitor._quest._rejected[static_cast<int>(r)].Inc();
    return r;
}

QuestAsker CQuestSystem::Ask(const CPlayer* player, const CCharacter* npc) const
{
    QuestAsker who;
    who.dead      = player->_health.IsDead();
    who.bagLocked = player->_inventory.HasLocks();
    who.level     = player->_level;

    // 퀘스트를 주고받는 상대는 타입(CNpc)이 아니라 말 걸기 칸으로 가른다 — 상점과 같은 판정(ShopSystem.cpp CheckNpc)
    const NpcDef* talk = (npc != nullptr) ? npc->Talk() : nullptr;
    if (talk == nullptr)
        who.npc = QuestNpcSeen::NOT_FOUND;
    else if (!Reach::InRadius(player->_x, player->_y, npc->_x, npc->_y, static_cast<float>(talk->radius)))
        who.npc = QuestNpcSeen::OUT_OF_REACH;   // 반경은 NPC 의 지금 자리에서(표 자리가 아니라)
    else
    {
        who.npc   = QuestNpcSeen::IN_REACH;
        who.npcId = talk->npcId;
    }
    return who;
}

int32_t CQuestSystem::CountInBag(const CInventory& bag, int32_t itemId)
{
    int32_t n = 0;
    for (int i = 0; i < INVENTORY_TOTAL_SLOTS; ++i)   // 가방 칸만 — 착용 칸(WORN_BASE_INDEX~)은 끼운 무기라 모은 물건으로 안 센다
    {
        const Item& s = bag.At(i);
        if (s.itemId == itemId)
            n += s.count;
    }
    return n;
}

void CQuestSystem::RemoveFromBag(CInventory& bag, int32_t itemId, int32_t count)
{
    int32_t left = count;
    for (int i = 0; i < INVENTORY_TOTAL_SLOTS && left > 0; ++i)
    {
        const Item& s = bag.At(i);
        if (s.itemId != itemId)
            continue;
        assert(!bag.IsLocked(i) && "거래 잠금 칸 — 판정(IN_TRADE)이 막는다");
        const int32_t take = (std::min)(left, s.count);   // 괄호 — GameMonitor.h 가 끌고 오는 windows.h 의 min 매크로를 피한다
        bag.Remove(i, take);   // 칸이 바뀐 표시는 가방이 스스로(FlushInventory 가 내보낸다)
        left -= take;
    }
    assert(left == 0 && "가방에 다 있는지는 판정(NO_ITEM)이 봤다");
}

QuestReject CQuestSystem::Accept(CPlayer* player, const CCharacter* npc, int32_t questId)
{
    const QuestDef* def = _tables.Quests().Find(questId);
    const QuestReject r = Count(QuestRules::CheckAccept(def, player->_quests, Ask(player, npc)));
    if (r != QuestReject::COUNT)
        return r;
    player->_quests.Begin(questId);
    _gameMonitor._quest._accepted.Inc();
    return QuestReject::COUNT;
}

QuestReject CQuestSystem::Complete(CPlayer* player, const CCharacter* npc, int32_t questId, QuestCompleteResult& out)
{
    const QuestDef* def = _tables.Quests().Find(questId);
    int32_t have[QuestDef::MAX_GOALS] = {};
    if (def != nullptr)
    {
        for (int g = 0; g < def->goalCount; ++g)
        {
            if (def->goals[g].kind == QuestGoalKind::COLLECT)
                have[g] = CountInBag(player->_inventory, def->goals[g].id);
        }
    }
    const QuestReject r = Count(QuestRules::CheckComplete(def, player->_quests, Ask(player, npc), have));
    if (r != QuestReject::COUNT)
        return r;

    CInventory& bag = player->_inventory;

    // ⑴ 모은 물건 빼기 — 목표마다 다른 물건이다(같은 목표 두 번은 표 읽기가 막는다 · QuestTable.cpp ⑽-나)
    for (int g = 0; g < def->goalCount; ++g)
    {
        if (def->goals[g].kind == QuestGoalKind::COLLECT)
            RemoveFromBag(bag, def->goals[g].id, def->goals[g].count);
    }

    // ⑵ 경험치 — 몬스터 경험치와 같은 GainExp(만렙이면 한 톨도 안 쌓인다). 알림 · 레벨업 저장은 부르는 쪽
    out.expBefore = player->_exp;
    if (def->rewardExp > 0)
        out.leveled = _statSystem.GainExp(player, def->rewardExp);

    // ⑶ 돈 — 들 수 있는 돈(MONEY_MAX)을 넘으면 통째로 땅에 한 무더기(반만 받지 않는다 — 넣기의 MONEY_FULL 과 같은 규칙).
    //   돈 줄 번호 · 한 무더기 한도는 표 읽기가 봤다(QuestTable.cpp ⑾-나)
    if (def->rewardMoney > 0 && !bag.TryAddMoney(def->rewardMoney))
        out.overflow.push_back(Item{ _tables.Item().MoneyItemId(), static_cast<int32_t>(def->rewardMoney) });

    // ⑷ 아이템 — 「전부 아니면 아무것도」(TryAdd)라 안 들어가면 통째로 땅에
    if (def->rewardItemId != 0)
    {
        const ItemDef* item = _tables.Item().Find(def->rewardItemId);
        assert(item != nullptr && "표 읽기가 막는다(QuestTable.cpp ⑿)");
        if (item != nullptr && bag.TryAdd(*item, def->rewardItemCount) != InvAddResult::OK)
            out.overflow.push_back(Item{ def->rewardItemId, def->rewardItemCount });
    }

    // ⑸ 상태 — 한 번짜리 = DONE · 반복 = NONE 으로 돌리고 끝낸 횟수 +1
    player->_quests.Finish(questId, def->repeat);
    _gameMonitor._quest._completed.Inc();
    _gameMonitor._quest._rewardToGround.Add(static_cast<int64_t>(out.overflow.size()));
    return QuestReject::COUNT;
}

QuestReject CQuestSystem::Abandon(CPlayer* player, int32_t questId)
{
    const QuestReject r = Count(QuestRules::CheckAbandon(player->_quests, questId));
    if (r != QuestReject::COUNT)
        return r;
    player->_quests.Abandon(questId);
    _gameMonitor._quest._abandoned.Inc();
    return QuestReject::COUNT;
}

bool CQuestSystem::OnKill(CPlayer* player, int32_t monsterId)
{
    const bool raised = QuestRules::CountKill(player->_quests, monsterId,
                                              [this](int32_t questId) { return _tables.Quests().Find(questId); });
    if (raised)
        _gameMonitor._quest._killsCounted.Inc();
    return raised;
}

QuestGmFill CQuestSystem::GmFill(CPlayer* player, int32_t questId)
{
    const QuestDef* def = _tables.Quests().Find(questId);
    assert(def != nullptr && "번호는 부르는 쪽이 퀘스트 표에서 찾았다");
    const QuestProgress* mine = player->_quests.Find(questId);
    if (def == nullptr || mine == nullptr || mine->state != QuestState::ACTIVE)
        return QuestGmFill::NOT_ACTIVE;

    bool anyGoal = false, filled = false, bagFull = false;
    for (int g = 0; g < def->goalCount; ++g)
    {
        const QuestGoal& goal = def->goals[g];
        if (goal.kind == QuestGoalKind::KILL)
        {
            anyGoal = true;
            // 목표 수 ≤ 65535 는 표 읽기가 봤다(QuestTable::MAX_GOAL_COUNT — 와이어 progress u16)
            filled |= player->_quests.SetProgress(questId, g, static_cast<uint16_t>(goal.count));
        }
        else if (goal.kind == QuestGoalKind::COLLECT)
        {
            anyGoal = true;
            const int32_t missing = goal.count - CountInBag(player->_inventory, goal.id);
            if (missing <= 0)
                continue;
            const ItemDef* item = _tables.Item().Find(goal.id);
            assert(item != nullptr && "표 읽기가 막는다(QuestTable.cpp — 모으기 물건 번호)");
            if (item != nullptr && player->_inventory.TryAdd(*item, missing) == InvAddResult::OK)
            {
                _gameMonitor._inventory._itemsAdded.Add(missing);
                filled = true;
            }
            else
                bagFull = true;
        }
    }
    if (bagFull)
        return QuestGmFill::BAG_FULL;
    if (!anyGoal)
        return QuestGmFill::NO_GOAL;
    return filled ? QuestGmFill::FILLED : QuestGmFill::ALREADY_FULL;
}

bool CQuestSystem::GmReset(CPlayer* player, int32_t questId)
{
    return player->_quests.Reset(questId);
}

#endif // USE_QUEST
