#include "QuestLog.h"

#if USE_QUEST

#include <algorithm>
#include <cassert>
#include <iterator>   // std::begin · end — Reset 의 센 수 칸

const QuestProgress* CQuestLog::Find(int32_t questId) const
{
    for (const Row& r : _rows)
    {
        if (r.p.questId == questId)
            return &r.p;
    }
    return nullptr;
}

bool CQuestLog::HasFinished(int32_t questId) const
{
    const QuestProgress* p = Find(questId);
    return p != nullptr && (p->state == QuestState::DONE || p->doneCount > 0);
}

CQuestLog::Row* CQuestLog::FindRow(int32_t questId)
{
    for (Row& r : _rows)
    {
        if (r.p.questId == questId)
            return &r;
    }
    return nullptr;
}

CQuestLog::Row& CQuestLog::Touch(int32_t questId)
{
    if (Row* r = FindRow(questId))
        return *r;
    _rows.emplace_back();
    _rows.back().p.questId = questId;
    return _rows.back();
}

void CQuestLog::Mark(Row& r)
{
    r.changed = true;
    r.unsaved = true;
    _anyChanged = true;
    _anyUnsaved = true;
}

void CQuestLog::RemoveActive(int32_t questId)
{
    const auto it = std::find(_active.begin(), _active.end(), questId);
    assert(it != _active.end() && "진행 중 목록과 줄 상태가 어긋났다");
    if (it != _active.end())
        _active.erase(it);   // 받은 순서를 지킨다(추적 줄 차례) — 열 개라 당겨 옮겨도 싸다
}

void CQuestLog::Begin(int32_t questId)
{
    Row& r = Touch(questId);
    assert(r.p.state != QuestState::ACTIVE && "이미 진행 중 — QuestRules ALREADY 가 막는다");
    r.p.state = QuestState::ACTIVE;
    for (uint16_t& v : r.p.progress)
        v = 0;
    _active.push_back(questId);
    Mark(r);
}

bool CQuestLog::AddProgress(int32_t questId, int goal, uint16_t cap)
{
    assert(goal >= 0 && goal < QUEST_GOAL_SLOTS);
    Row* r = FindRow(questId);
    if (r == nullptr || r->p.state != QuestState::ACTIVE || r->p.progress[goal] >= cap)
        return false;
    ++r->p.progress[goal];
    Mark(*r);
    return true;
}

void CQuestLog::Finish(int32_t questId, bool repeat)
{
    Row* r = FindRow(questId);
    assert(r != nullptr && r->p.state == QuestState::ACTIVE && "진행 중이 아님 — QuestRules NOT_ACTIVE 가 막는다");
    if (r == nullptr)
        return;
    if (repeat)
    {
        r->p.state = QuestState::NONE;
        ++r->p.doneCount;
    }
    else
        r->p.state = QuestState::DONE;
    for (uint16_t& v : r->p.progress)
        v = 0;
    RemoveActive(questId);
    Mark(*r);
}

void CQuestLog::Abandon(int32_t questId)
{
    Row* r = FindRow(questId);
    assert(r != nullptr && r->p.state == QuestState::ACTIVE && "진행 중이 아님 — QuestRules NOT_ACTIVE 가 막는다");
    if (r == nullptr)
        return;
    r->p.state = QuestState::NONE;
    for (uint16_t& v : r->p.progress)
        v = 0;
    RemoveActive(questId);
    Mark(*r);
}

bool CQuestLog::SetProgress(int32_t questId, int goal, uint16_t value)
{
    assert(goal >= 0 && goal < QUEST_GOAL_SLOTS);
    Row* r = FindRow(questId);
    if (r == nullptr || r->p.state != QuestState::ACTIVE || r->p.progress[goal] == value)
        return false;
    r->p.progress[goal] = value;
    Mark(*r);
    return true;
}

bool CQuestLog::Reset(int32_t questId)
{
    Row* r = FindRow(questId);
    if (r == nullptr)
        return false;
    const bool zero = std::all_of(std::begin(r->p.progress), std::end(r->p.progress), [](uint16_t v) { return v == 0; });
    if (r->p.state == QuestState::NONE && r->p.doneCount == 0 && zero)
        return false;   // 이미 받은 적 없는 줄과 같은 값
    if (r->p.state == QuestState::ACTIVE)
        RemoveActive(questId);
    r->p.state     = QuestState::NONE;
    r->p.doneCount = 0;
    for (uint16_t& v : r->p.progress)
        v = 0;
    Mark(*r);
    return true;
}

bool CQuestLog::Load(const QuestProgress& row)
{
    if (FindRow(row.questId) != nullptr)
        return false;
    _rows.push_back(Row{ row });
    // 진행 중 줄은 상한을 넘어도 넣는다 — 표를 고쳐 상한을 낮춘 뒤라도 진행을 버리지 않는다(넘은 동안 새로 받기가 FULL)
    if (row.state == QuestState::ACTIVE)
        _active.push_back(row.questId);
    return true;
}

void CQuestLog::TakeUnsaved(std::vector<QuestProgress>& out)
{
    if (!_anyUnsaved)
        return;
    for (Row& r : _rows)
    {
        if (r.unsaved)
        {
            r.unsaved = false;
            out.push_back(r.p);
        }
    }
    _anyUnsaved = false;
}

void CQuestLog::MarkUnsaved(const std::vector<QuestProgress>& rows)
{
    for (const QuestProgress& q : rows)
    {
        if (Row* r = FindRow(q.questId))
        {
            r->unsaved = true;
            _anyUnsaved = true;
        }
    }
}

#endif // USE_QUEST
