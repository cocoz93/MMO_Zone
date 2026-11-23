#include "QuestHandler.h"

#if USE_QUEST

#include <algorithm>
#include <cassert>

#include "QuestSystem.h"
#include "SessionHub.h"
#include "Player.h"
#include "SerialBuffer.h"
#include <Protocol/Protocol.h>
#include "PacketBuild.h"     // 머리 쓰기·닫기

using namespace PacketBuild;   // 아래 조립 함수가 머리 쓰기·닫기를 이름만으로 부른다

namespace
{
    // 필드 순서는 Protocol.h MSG_S2C_QUEST_STATE 와 글자 그대로 같아야 한다.
    //   센 수는 목표 수에서 멈추고 목표 수 상한이 65535 라 그대로 들어간다(QuestTable.cpp static_assert). 끝낸 횟수만 65535 에서 멈춰 싣는다(와이어 칸이 uint16)
    CSerialBuffer* MakeQuestState(const QuestProgress& row)
    {
        CSerialBuffer* buf = CSerialBuffer::Alloc();
        BeginPacket(buf, MSG_S2C_QUEST_STATE::TYPE);
        *buf << static_cast<uint16_t>(row.questId);
        *buf << static_cast<uint8_t>(row.state);
        for (uint16_t v : row.progress)
            *buf << v;
        *buf << static_cast<uint16_t>(std::min<int32_t>(row.doneCount, UINT16_MAX));
        FinalizePacket(buf);
        assert(buf->GetDataSize() == sizeof(MSG_S2C_QUEST_STATE));
        return buf;
    }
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
        _sessionHub.SendPacket(player, MakeQuestState(row));
    });
}

#endif // USE_QUEST
