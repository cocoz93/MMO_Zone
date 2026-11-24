#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "BuildConfig.h"   // USE_QUEST — 안 읽으면 아래 #if 가 조용히 0 이 된다

#if USE_QUEST

class CNpcTable;
class CMonsterTable;
class CItemTable;
class CLevelTable;

// ==========================================================================
// CQuestTable — 퀘스트 (Run/bin/QuestTable.csv) + 대사 (Run/bin/QuestDialog.csv) · USE_QUEST
//
// [무엇] 퀘스트 표 한 줄 = 「이 NPC 가 주고 · 이 NPC 에게 끝내고 · 이 레벨부터 · 이 퀘스트를 끝낸 뒤 · 목표 셋까지 · 보상」.
//        사람별 진행은 여기 없다(CQuestLog — 퀘스트 플랜 조각 3). 이름 · 대사는 웹이 같은 파일을 읽어 그린다(serve.js /data — 퀘스트 플랜 조각 7).
//        서버는 판정에 글이 필요 없어 대사 표는 기동 검사만 한다 — 퀘스트마다 받기 전 대사(OFFER) 한 장 이상 · 장 번호가 1부터 빈틈없이.
//
// [목표 셋] 처음부터 셋까지 — 나중에 늘리면 DB 열(progress1~3)과 진행 패킷(progress u16 × 3)을 다시 바꿔야 한다(퀘스트 플랜 2-1).
//        앞에서부터 채운다(목표 1 이 비면 안 되고, 빈 목표 뒤에 목표가 오면 안 된다) — 진행 칸 번호가 목표 번호와 같아야 해서.
//        KILL = 몬스터 번호 · 수 / COLLECT = 아이템 번호 · 수(완료 때 가방에서 세고 뺀다) / TALK = 번호 · 수 비움(끝내는 NPC 에게 가서 말하기)
//
// [대조] NPC 표 · 몬스터 표 · 아이템 표 · 레벨 표를 먼저 읽고 그 결과를 받는다(GameDataFiles::LoadAll 순서).
//        선행 퀘스트(prevQuestId)는 표를 다 읽은 뒤에 본다 — 있는 번호인가 · 고리가 돌지 않나(돌면 그 고리의 퀘스트는 아무도 못 받는다).
// ==========================================================================
enum class QuestGoalKind : uint8_t
{
    NONE    = 0,   // 빈 목표 칸
    KILL    = 1,
    COLLECT = 2,
    TALK    = 3,
};

struct QuestGoal
{
    QuestGoalKind kind  = QuestGoalKind::NONE;
    int32_t       id    = 0;   // KILL = 몬스터 번호 · COLLECT = 아이템 번호 · TALK = 0
    int32_t       count = 0;   // TALK = 0
};

struct QuestDef
{
    static constexpr int32_t MAX_GOALS = 3;   // 위 [목표 셋]

    int32_t     questId         = 0;
    std::string name;                     // 제목 — 웹이 그린다. 서버는 로그와 운영자 /quest 이름 찾기에만 쓴다
    int32_t     giverNpcId      = 0;      // 주는 NPC(NPC 표)
    int32_t     turnInNpcId     = 0;      // 끝내는 NPC(NPC 표) — 같아도 된다
    int32_t     minLevel        = 1;
    int32_t     prevQuestId     = 0;      // 0 = 선행 없음
    bool        repeat          = false;  // 끝낸 뒤 다시 받기(사용자 11-22 「반복가능 퀘스트와 1회만 가능퀘스트 나누면 될듯」)
    QuestGoal   goals[MAX_GOALS];
    int32_t     goalCount       = 0;      // 앞에서부터 찬 목표 수(1~3)
    int64_t     rewardExp       = 0;
    int64_t     rewardMoney     = 0;
    int32_t     rewardItemId    = 0;      // 0 = 아이템 보상 없음
    int32_t     rewardItemCount = 0;
    int32_t     fileLine        = 0;      // 틀렸을 때 가리킬 줄
};

class CQuestTable
{
public:
    static constexpr int32_t MAX_QUEST_ID   = 10000;   // 와이어 questId(u16)에 들어가야 한다 · 번호가 곧 색인이라 오타 하나가 배열을 키우지 않게
    static constexpr int32_t MAX_GOAL_COUNT = 65535;   // 진행 패킷 progress(u16) — 이보다 큰 목표 수는 와이어에 못 싣는다

    // 두 파일을 읽어 표를 세운다. 실패하면 false 이고 까닭을 로그로 남긴다 — main 이 서버를 안 띄운다.
    //   npcs · monsters · items · levels — 번호 · 레벨을 대조할 표(먼저 읽은 것)
    bool Load(const std::string& questPath, const std::string& dialogPath,
              const CNpcTable& npcs, const CMonsterTable& monsters, const CItemTable& items, const CLevelTable& levels);

    // 없는 번호면 nullptr
    const QuestDef* Find(int32_t questId) const;
    // 파일 순서 그대로 — NPC 창이 「이 NPC 가 주는 퀘스트」를 고를 때 훑는다(몇십 줄이라 NPC별 색인을 따로 두지 않는다)
    const std::vector<QuestDef>& All() const { return _rows; }
    int32_t DialogPageCount() const { return _dialogPages; }

private:
    bool LoadQuests(const std::string& path, const CNpcTable& npcs, const CMonsterTable& monsters, const CItemTable& items, const CLevelTable& levels);
    bool CheckPrev() const;
    bool LoadDialog(const std::string& path, const CNpcTable& npcs);

    std::vector<QuestDef> _rows;    // 파일 순서
    std::vector<int32_t>  _index;   // 색인 = 퀘스트 번호 → _rows 자리 + 1 (0 = 없음)
    int32_t _dialogPages = 0;
};

#endif // USE_QUEST
