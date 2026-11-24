#include "QuestHandler.h"

#if USE_QUEST

#include <cassert>
#include <vector>

#include "QuestSystem.h"
#include "SessionHub.h"       // ★ 위쪽에 — 아래 헤더 묶음 뒤로 내리면 windows.h 의 옛 winsock.h 가 먼저 들어와 sockaddr 재정의로 깨진다(11-23 빌드에서 실제로 깨짐)
#include "SelfNotifier.h"     // 진행 패킷(SendQuestState) · 경험치 알림(SendExp)
#include "ItemHandler.h"      // FlushInventory — 칸 패킷 + S2C_MONEY + 틱 끝 저장 요청 · 땅 아이템 묶음
#include "CharacterStore.h"   // USE_DB_WORKER — 레벨업 틱 끝 저장 요청
#include "GameMonitor.h"      // SaveReason — 저장 계기 이름
#include "MapManager.h"
#include "NpcLookup.h"        // 요청이 가리킨 NPC 를 주변에서 찾기(상점과 같은 찾기)
#include "Zone.h"
#include "Player.h"
#include "PacketRoutes.h"
#include "SerialBuffer.h"
#include <Protocol/Protocol.h>
#include "PacketBuild.h"      // 머리 쓰기·닫기

using namespace PacketBuild;   // 아래 조립 함수가 머리 쓰기·닫기를 이름만으로 부른다

namespace
{
    // 주인 묶음 없음 — 넘친 보상은 그 사람 한 명 것이다(방 보상의 넘침과 같은 값 — RewardHandler.cpp)
    const std::vector<CharacterId> NO_OWNER_GROUP;

    // 퀘스트 거절 사유 → 와이어 값. 사유를 정하는 건 QuestRules(QuestRules.h), 패킷 값으로 바꾸는 건 여기 —
    //   상점의 ToShopFail 과 같은 꼴. 통과(COUNT)는 실패 패킷이 아니다.
    QuestFail ToQuestFail(QuestReject reject)
    {
        static_assert(static_cast<int>(QuestReject::COUNT) == static_cast<int>(QuestFail::COUNT), "사유를 늘렸으면 와이어(QuestFail)와 이 표에도");
        switch (reject)
        {
        case QuestReject::DEAD:         return QuestFail::DEAD;
        case QuestReject::NO_NPC:       return QuestFail::NO_NPC;
        case QuestReject::NOT_IN_REACH: return QuestFail::NOT_IN_REACH;
        case QuestReject::NOT_GIVER:    return QuestFail::NOT_GIVER;
        case QuestReject::LEVEL:        return QuestFail::LEVEL;
        case QuestReject::PREV:         return QuestFail::PREV;
        case QuestReject::ALREADY:      return QuestFail::ALREADY;
        case QuestReject::FULL:         return QuestFail::FULL;
        case QuestReject::IN_TRADE:     return QuestFail::IN_TRADE;
        case QuestReject::NOT_ACTIVE:   return QuestFail::NOT_ACTIVE;
        case QuestReject::NOT_DONE:     return QuestFail::NOT_DONE;
        case QuestReject::NO_ITEM:      return QuestFail::NO_ITEM;
        case QuestReject::COUNT:        break;
        }
        assert(false && "거절이 아닌 결과를 실패 패킷으로 바꾸려 했다");
        return QuestFail::NO_NPC;
    }

    // 필드 순서는 Protocol.h MSG_S2C_QUEST_FAIL 과 글자 그대로 같아야 한다.
    CSerialBuffer* MakeQuestFail(uint16_t questId, QuestFail reason)
    {
        CSerialBuffer* buf = CSerialBuffer::Alloc();
        BeginPacket(buf, MSG_S2C_QUEST_FAIL::TYPE);
        *buf << questId;
        *buf << static_cast<uint8_t>(reason);
        FinalizePacket(buf);
        assert(buf->GetDataSize() == sizeof(MSG_S2C_QUEST_FAIL));
        return buf;
    }
}

bool CQuestHandler::RegisterRoutes(CPacketRoutes& routes)
{
    bool ok = true;
    ok &= routes.OnPlayer(MsgType::C2S_QUEST_ACCEPT,   sizeof(MSG_C2S_QUEST_ACCEPT),   [this](CPlayer* p, CSerialBuffer* m) { RecvAccept(p, m); });
    ok &= routes.OnPlayer(MsgType::C2S_QUEST_COMPLETE, sizeof(MSG_C2S_QUEST_COMPLETE), [this](CPlayer* p, CSerialBuffer* m) { RecvComplete(p, m); });
    ok &= routes.OnPlayer(MsgType::C2S_QUEST_ABANDON,  sizeof(MSG_C2S_QUEST_ABANDON),  [this](CPlayer* p, CSerialBuffer* m) { RecvAbandon(p, m); });
    return ok;
}

void CQuestHandler::OnMonsterKill(CPlayer* player, int32_t monsterId)
{
    if (_questSystem.OnKill(player, monsterId))
        FlushQuests(player);
}

void CQuestHandler::FlushQuests(CPlayer* player)
{
    player->_quests.TakeChanges([&](const QuestProgress& row)
    {
        _selfNotifier.SendQuestState(player, row);
    });
}

QuestGmFill CQuestHandler::GmFill(CPlayer* player, int32_t questId)
{
    const QuestGmFill r = _questSystem.GmFill(player, questId);
    const bool rows = player->_quests.HasChanges();
    _itemHandler.FlushInventory(player);   // 모으기 물건 — 칸 패킷 + 틱 끝 저장 요청(BAG). 안 넣었으면 아무것도 안 간다
    FlushQuests(player);
#if USE_DB_WORKER
    // 받기 · 완료 · 포기와 같은 까닭(Finish) — 사람이 누른 일이라 서버가 죽어도 되돌아가면 안 된다
    if (rows && _characterStore.IsRunning())
        _characterStore.RequestSave(player, SaveReason::QUEST);
#else
    (void)rows;
#endif
    return r;
}

bool CQuestHandler::GmReset(CPlayer* player, int32_t questId)
{
    if (!_questSystem.GmReset(player, questId))
        return false;
    FlushQuests(player);
#if USE_DB_WORKER
    if (_characterStore.IsRunning())
        _characterStore.RequestSave(player, SaveReason::QUEST);
#endif
    return true;
}

void CQuestHandler::Finish(CPlayer* player, int32_t questId, QuestReject reject)
{
    if (reject != QuestReject::COUNT)
    {
        _sessionHub.SendPacket(player, MakeQuestFail(static_cast<uint16_t>(questId), ToQuestFail(reject)));
        return;
    }
    // 성공 알림은 따로 없다 — 진행 패킷이 결과다(Protocol.h S2C_QUEST_STATE 주석)
    FlushQuests(player);
#if USE_DB_WORKER
    // 받기 · 완료 · 포기는 이 틱 끝에 저장한다 — 사람이 누른 일이라 서버가 죽어도 되돌아가면 안 된다(퀘스트 플랜 2-3).
    //   대화 보상만 있는 완료는 칸 · 돈 · 레벨이 안 바뀌어 다른 계기가 없다 — 이 줄이 없으면 5분 주기까지 진행 줄이 안 나간다.
    //   같은 틱의 다른 요청(레벨업 · 가방 내보내기)과는 저장소가 한 묶음으로 합친다. 처치 세기는 여기를 안 탄다(표시만 → 주기)
    if (_characterStore.IsRunning())
        _characterStore.RequestSave(player, SaveReason::QUEST);
#endif
}

void CQuestHandler::FinishReward(CPlayer* player, const QuestCompleteResult& result)
{
    // 경험치 — 늘었을 때만 알림(만렙이면 안 는다 · 몬스터 경험치와 같은 판정 — RewardHandler.cpp GrantKillReward)
    if (player->_exp != result.expBefore)
        _selfNotifier.SendExp(player);
#if USE_DB_WORKER
    // 레벨업은 이 틱 끝에 저장한다 — 몬스터 경험치와 같은 까닭(RewardHandler.cpp). 오른 스탯 알림은 스탯 세우기 표시 → CStatSync
    if (result.leveled && _characterStore.IsRunning())
        _characterStore.RequestSave(player, SaveReason::LEVELUP);
#endif

    // 칸 · 돈 — 뺀 모은 물건 · 넣은 보상이 같은 내보내기 한 번(칸 패킷 + 돈 + 틱 끝 저장 요청 하나 · 묶음 하나)
    _itemHandler.FlushInventory(player);

    // 넘친 보상 — 그 사람 발밑 땅에 그 사람 것으로(방 보상의 넘침과 같은 길 · 주인 규칙 그대로 — GroundItemManager.h)
    if (!result.overflow.empty())
    {
        CZone* zone = _mapManager.GetZone(player->_zoneId);
        assert(zone != nullptr && "요청을 낸 사람은 존에 있다");
        if (zone != nullptr)
            zone->GetGroundItemManager().Drop(_itemHandler.MakeGroundItemContext(), result.overflow, player->_x, player->_y,
                                              player->_characterId, NO_OWNER_GROUP, _frameCount);
    }
}

void CQuestHandler::RecvAccept(CPlayer* player, CSerialBuffer* pMsg)
{
    MSG_C2S_QUEST_ACCEPT recvMsg{};
    pMsg->GetData(reinterpret_cast<char*>(&recvMsg), sizeof(recvMsg));

    const CCharacter* npc = NpcLookup::FindAround(_mapManager, player, ActorId{ recvMsg.npcActorId });
    Finish(player, recvMsg.questId, _questSystem.Accept(player, npc, recvMsg.questId));
}

void CQuestHandler::RecvComplete(CPlayer* player, CSerialBuffer* pMsg)
{
    MSG_C2S_QUEST_COMPLETE recvMsg{};
    pMsg->GetData(reinterpret_cast<char*>(&recvMsg), sizeof(recvMsg));

    const CCharacter* npc = NpcLookup::FindAround(_mapManager, player, ActorId{ recvMsg.npcActorId });
    QuestCompleteResult result;
    const QuestReject r = _questSystem.Complete(player, npc, recvMsg.questId, result);
    if (r == QuestReject::COUNT)
        FinishReward(player, result);   // 보상이 먼저 — 웹이 진행 패킷(DONE)을 받을 때 가방 · 돈 · 경험치가 이미 새 값이다
    Finish(player, recvMsg.questId, r);
}

void CQuestHandler::RecvAbandon(CPlayer* player, CSerialBuffer* pMsg)
{
    MSG_C2S_QUEST_ABANDON recvMsg{};
    pMsg->GetData(reinterpret_cast<char*>(&recvMsg), sizeof(recvMsg));

    Finish(player, recvMsg.questId, _questSystem.Abandon(player, recvMsg.questId));
}

#endif // USE_QUEST
