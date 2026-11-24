#pragma once

#include <cstdint>
#include <vector>

#include "BuildConfig.h"   // USE_QUEST — 안 읽으면 아래 #if 가 조용히 0 이 된다

#if USE_QUEST

#include <Protocol/Protocol.h>   // QuestState · QUEST_GOAL_SLOTS — 와이어 · DB 와 같은 값

// ==========================================================================
// CQuestLog — 한 사람의 퀘스트 진행(정본) · CPlayer::_quests (USE_QUEST · 퀘스트 플랜 1절)
//
// [무엇] 퀘스트 번호 → 상태 · 목표마다 센 수 · 반복 퀘스트를 끝낸 횟수. 한 번이라도 손댄 퀘스트만 줄이 있다(포기한 줄도 NONE 으로 남는다 —
//        DB 줄을 안 지우는 것과 같은 꼴 · 퀘스트 플랜 2-2).
// [바꾸는 쪽] CQuestSystem 하나(받기 · 세기 · 완료 · 포기 · 운영자 채움 · 처음)와 불러오기(Load). 규칙은 모른다 — 「받아도 되나」는 QuestRules 가 본다.
// [바뀐 줄] 스스로 적어 둔다 — 화면용(S2C_QUEST_STATE 를 보낼 줄)과 저장용(DB 에 실을 줄) 두 벌. 가방의 바뀐 칸과 같은 꼴(Inventory.h).
//        화면용은 CQuestHandler 가 보내며 지우고, 저장용은 캐릭터 저장소가 묶음에 실으며 가져간다(실패하면 MarkUnsaved 로 되돌린다).
// [진행 중 목록] 받은 순서의 번호 목록을 따로 든다(상한 QUEST_MAX_ACTIVE) — 처치마다 세기가 이것만 훑는다.
//        끝낸 퀘스트 줄은 컨텐츠가 늘면 계속 쌓이는데, 처치는 사냥 중 계속 일어나서 전체 줄을 훑으면 그 수에 비례한다.
// ==========================================================================
struct QuestProgress
{
    int32_t    questId   = 0;
    QuestState state     = QuestState::NONE;
    uint16_t   progress[QUEST_GOAL_SLOTS] = {};   // 목표마다 센 수(KILL 만 센다 — COLLECT 는 완료 때 가방에서 센다 · TALK 은 0)
    int32_t    doneCount = 0;                     // 반복 퀘스트를 끝낸 횟수(한 번짜리는 끝내면 DONE 이고 이 값은 0 그대로)
};

class CQuestLog
{
public:
    // 없으면 nullptr — 한 번도 손 안 댄 퀘스트
    const QuestProgress* Find(int32_t questId) const;
    // 끝낸 적이 있나 — 한 번짜리 DONE 이거나 반복 퀘스트를 한 번 이상 끝냈다(선행 퀘스트 판정)
    bool HasFinished(int32_t questId) const;
    int32_t ActiveCount() const { return static_cast<int32_t>(_active.size()); }
    // 진행 중인 퀘스트 번호(받은 순) — 세기가 훑는다
    const std::vector<int32_t>& ActiveIds() const { return _active; }

    // ── 바꾸기 — CQuestSystem 만 부른다(되는지는 QuestRules 가 이미 봤다 — 어기면 단언) ──
    // 받기 — ACTIVE · 센 수 0. 반복 퀘스트를 다시 받으면 끝낸 횟수는 그대로
    void Begin(int32_t questId);
    // 목표 goal 의 센 수를 1 올린다 — cap(목표 수)이면 안 올리고 false. 진행 중인 줄만
    bool AddProgress(int32_t questId, int goal, uint16_t cap);
    // 완료 — 한 번짜리 = DONE · 반복 = NONE 으로 돌리고 끝낸 횟수 +1. 센 수는 0
    void Finish(int32_t questId, bool repeat);
    // 포기 — NONE · 센 수 0(버린다). 끝낸 횟수는 그대로
    void Abandon(int32_t questId);
    // 운영자 채움(/quest … 채움 — GM 명령 조각 9) — 목표 goal 의 센 수를 value 로. 진행 중인 줄만 · 이미 그 값이면 false(표시 안 켬)
    bool SetProgress(int32_t questId, int goal, uint16_t value);
    // 운영자 처음(/quest … 처음) — 받은 적 없는 줄로(NONE · 센 수 0 · 끝낸 횟수 0 · 진행 중이면 진행 목록에서 뺌).
    //   줄은 지우지 않고 NONE 으로 남긴다(포기와 같은 꼴 — DB 줄을 안 지운다). 줄이 없거나 이미 그 상태면 false(표시 안 켬)
    bool Reset(int32_t questId);

    // ── 불러오기 ── 표시를 안 켠다(DB 와 같은 값). 같은 번호가 이미 있으면 false(안 넣음 — 부르는 쪽이 센다)
    bool Load(const QuestProgress& row);

    // ── 바뀐 줄 ──
    bool HasChanges() const { return _anyChanged; }
    // 화면용 — 바뀐 줄마다 fn(const QuestProgress&) 을 부르고 표시를 지운다(CQuestHandler 만)
    template <class Fn>
    void TakeChanges(Fn&& fn)
    {
        if (!_anyChanged)
            return;
        for (Row& r : _rows)
        {
            if (r.changed)
            {
                r.changed = false;
                fn(static_cast<const QuestProgress&>(r.p));
            }
        }
        _anyChanged = false;
    }
    bool HasUnsaved() const { return _anyUnsaved; }
    // 저장용 — 저장 안 된 줄의 지금 값을 out 에 덧붙이고 표시를 지운다(캐릭터 저장소만)
    void TakeUnsaved(std::vector<QuestProgress>& out);
    // DB 가 실패를 회신했을 때 — 그 번호들을 다시 「저장 안 됨」으로. 값은 지금 값이 실린다(실패한 값보다 같거나 새 값)
    void MarkUnsaved(const std::vector<QuestProgress>& rows);

    // 입장 목록 — 줄마다 fn(const QuestProgress&)(NONE 줄 포함 — 보낼지는 부르는 쪽이 고른다)
    template <class Fn>
    void ForEach(Fn&& fn) const
    {
        for (const Row& r : _rows)
            fn(r.p);
    }
    int32_t RowCount() const { return static_cast<int32_t>(_rows.size()); }

private:
    struct Row
    {
        QuestProgress p;
        bool changed = false;   // 화면용
        bool unsaved = false;   // 저장용
    };

    Row* FindRow(int32_t questId);
    Row& Touch(int32_t questId);   // 없으면 NONE 줄을 만든다
    void Mark(Row& r);
    void RemoveActive(int32_t questId);

    std::vector<Row>     _rows;      // 손댄 순 — 몇십 줄(끝낸 퀘스트가 쌓여도 받기 · 완료 · 포기 때만 훑는다)
    std::vector<int32_t> _active;    // 진행 중 번호(받은 순)
    bool _anyChanged = false;
    bool _anyUnsaved = false;
};

#endif // USE_QUEST
