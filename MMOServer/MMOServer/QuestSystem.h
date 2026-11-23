// ==========================================================================
// QuestSystem — 퀘스트 받기 · 세기 · 완료 · 포기 (USE_QUEST · 퀘스트 플랜 1 · 3절)
//
// [책임]
//  - 사람의 진행(CPlayer::_quests)을 바꾸는 곳은 여기 하나다(불러오기 빼고) — 판정은 QuestRules, 줄 보관은 CQuestLog.
//  - 요청한 사람과 NPC 에서 판정 재료(QuestAsker)를 채운다 — 쓰러짐 · 가방 거래 잠금 · 레벨 · NPC 를 찾았나 · 손이 닿나(상점과 같은 식).
//  - 완료 = ⑴ 모은 물건 빼기 → ⑵ 경험치 → ⑶ 돈 → ⑷ 아이템 → ⑸ 상태 바꾸기(퀘스트 플랜 3절 3).
//    빼기를 먼저 하는 까닭 — 모은 물건이 비운 칸에 보상이 들어갈 수 있다(같은 탭이면). 넣기가 먼저면 가방이 꽉 찬 사람은 보상이 땅에 떨어진다.
//  - 가방 · 돈에 안 들어간 보상은 결과(QuestCompleteResult::overflow)로 돌려준다 — 땅에 놓기는 존을 아는 부르는 쪽(CQuestHandler)이
//    방 보상과 같은 길(CGroundItemManager::Drop · 그 사람 것)로 한다. 여기는 존을 모른다(상점과 같은 경계).
//
// [보내기 · 저장] 하지 않는다 — 바뀐 줄은 CQuestLog 가, 바뀐 칸 · 돈은 가방이 스스로 표시해 둔다.
//  부르는 쪽(CQuestHandler)이 진행 패킷 · 가방 내보내기(FlushInventory) · 경험치 알림 · 그 틱 끝 저장 요청을 낸다(퀘스트 플랜 2-3).
//
// [계층 경계]
//  CPlayer · CCharacter(말 걸기 칸) · CInventory · 기획 표 · CStatSystem(경험치)을 안다. 세션 · 패킷 · 존 · DB 는 모른다.
//  NPC 를 「찾는」 것은 부르는 쪽(존의 섹터를 아는 쪽)이다 — 여기는 찾은 캐릭터(없으면 nullptr)를 받는다(CShopSystem 과 같은 꼴).
// ==========================================================================
#pragma once

#include <cstdint>
#include <vector>

#include "BuildConfig.h"   // USE_QUEST — 안 읽으면 아래 #if 가 조용히 0 이 된다

#if USE_QUEST

#include "Item.h"          // Item — 넘친 보상
#include "QuestRules.h"    // QuestReject · QuestAsker

class CPlayer;
class CCharacter;
class CInventory;
class CGameDataFiles;
class CStatSystem;
class CGameMonitor;

// 완료 결과 — 판정을 통과했을 때만 채운다
struct QuestCompleteResult
{
    int64_t           expBefore = 0;       // 보상 전 경험치 — 부르는 쪽이 「늘었나」를 보고 경험치 알림을 낸다
    bool              leveled   = false;   // 레벨이 올랐다(GainExp) — 부르는 쪽이 레벨업 저장 이유를 고른다
    std::vector<Item> overflow;            // 가방 · 돈에 안 들어간 보상 — 부르는 쪽이 발밑 땅에 그 사람 것으로 놓는다
};

class CQuestSystem
{
public:
    // 표는 게임 서버가 든 것을 참조한다 — 기동 때 LoadGameDataFiles 가 채운 뒤에만 부른다.
    //   성공 · 거절 · 처치 세기 · 땅으로 간 보상은 여기서 센다(GameMonitor _quest — 상점 CShopSystem 과 같은 자리)
    CQuestSystem(const CGameDataFiles& tables, CStatSystem& statSystem, CGameMonitor& gameMonitor);

    // 받기 — npc = 요청이 가리킨 캐릭터(부르는 쪽이 주변에서 찾았다 · 못 찾았으면 nullptr). 순서는 QuestRules::CheckAccept. 통과면 COUNT.
    QuestReject Accept(CPlayer* player, const CCharacter* npc, int32_t questId);

    // 완료 — 통과면 COUNT 이고 out 을 채운다. 순서는 QuestRules::CheckComplete
    QuestReject Complete(CPlayer* player, const CCharacter* npc, int32_t questId, QuestCompleteResult& out);

    // 포기 — 진행 중이면 COUNT
    QuestReject Abandon(CPlayer* player, int32_t questId);

    // 처치 하나 — 보상을 받는 사람마다 CRewardHandler 가 부른다(퀘스트 플랜 3절 2 · 조각 4). 센 수가 하나라도 올랐으면 true
    bool OnKill(CPlayer* player, int32_t monsterId);

    // 가방(착용 칸 빼고)에 든 그 물건 수 — 완료 판정의 COLLECT 재료
    static int32_t CountInBag(const CInventory& bag, int32_t itemId);

private:
    QuestAsker Ask(const CPlayer* player, const CCharacter* npc) const;
    // 거절이면 사유 칸을 세고 그대로 돌려준다(통과 COUNT 는 안 센다)
    QuestReject Count(QuestReject r);
    // 가방(착용 칸 빼고)에서 그 물건을 count 개 뺀다 — 칸 번호 작은 칸부터. 있는지는 판정이 봤다(어기면 단언)
    static void RemoveFromBag(CInventory& bag, int32_t itemId, int32_t count);

    const CGameDataFiles& _tables;
    CStatSystem&          _statSystem;
    CGameMonitor&         _gameMonitor;
};

#endif // USE_QUEST
