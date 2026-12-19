#include "EnhanceHandler.h"

#if USE_ENHANCE

#include "EnhanceSystem.h"
#include "ItemHandler.h"     // FlushInventory — 칸 패킷 + S2C_MONEY + 틱 끝 저장 요청
#include "SessionHub.h"
#include "MapManager.h"
#include "NpcLookup.h"       // 요청이 가리킨 NPC 를 주변에서 찾기(상점 · 창고와 같이 쓴다)
#include "Player.h"
#include "PacketRoutes.h"
#include "SerialBuffer.h"
#include <Protocol/Protocol.h>
#include <cassert>
#include "PacketBuild.h"     // 머리 쓰기·닫기

using namespace PacketBuild;   // 아래 조립 함수가 머리 쓰기·닫기를 이름만으로 부른다

namespace
{
    // 강화 거절 사유 → 와이어 값. 사유를 정하는 건 CEnhanceSystem(EnhanceSystem.h), 패킷 값으로 바꾸는 건 여기 —
    //   StorageHandler.cpp 의 ToStorageFail 과 같은 꼴. 통과(COUNT)는 성공 · 실패로 따로 간다.
    EnhanceResult ToEnhanceResult(EnhanceReject reject)
    {
        static_assert(static_cast<int>(EnhanceReject::COUNT) + 2 == static_cast<int>(EnhanceResult::COUNT),
                      "사유를 늘렸으면 와이어(EnhanceResult — 성공 · 실패 둘 뒤)와 이 표에도");
        switch (reject)
        {
        case EnhanceReject::DEAD:             return EnhanceResult::DEAD;
        case EnhanceReject::NO_NPC:           return EnhanceResult::NO_NPC;
        case EnhanceReject::NOT_IN_REACH:     return EnhanceResult::NOT_IN_REACH;
        case EnhanceReject::NOT_SMITH:        return EnhanceResult::NOT_SMITH;
        case EnhanceReject::BAD_SLOT:         return EnhanceResult::BAD_SLOT;
        case EnhanceReject::ITEM_CHANGED:     return EnhanceResult::ITEM_CHANGED;
        case EnhanceReject::LEVEL_CHANGED:    return EnhanceResult::LEVEL_CHANGED;
        case EnhanceReject::NOT_EQUIP:        return EnhanceResult::NOT_EQUIP;
        case EnhanceReject::IN_TRADE:         return EnhanceResult::IN_TRADE;
        case EnhanceReject::MAX_LEVEL:        return EnhanceResult::MAX_LEVEL;
        case EnhanceReject::NOT_ENOUGH_MONEY: return EnhanceResult::NOT_ENOUGH_MONEY;
        case EnhanceReject::COUNT:            break;
        }
        assert(false && "거절이 아닌 결과를 거절 값으로 바꾸려 했다");
        return EnhanceResult::NO_NPC;
    }

    // 필드 순서는 Protocol.h MSG_S2C_ITEM_ENHANCE_RESULT 와 글자 그대로 같아야 한다.
    CSerialBuffer* MakeEnhanceResult(uint16_t slot, EnhanceResult result, uint8_t level)
    {
        CSerialBuffer* buf = CSerialBuffer::Alloc();
        BeginPacket(buf, MSG_S2C_ITEM_ENHANCE_RESULT::TYPE);
        *buf << static_cast<uint16_t>(slot);
        *buf << static_cast<uint8_t>(result);
        *buf << static_cast<uint8_t>(level);
        FinalizePacket(buf);
        assert(buf->GetDataSize() == sizeof(MSG_S2C_ITEM_ENHANCE_RESULT));
        return buf;
    }
}

bool CEnhanceHandler::RegisterRoutes(CPacketRoutes& routes)
{
    // 크기 줄 — 15B 가 아니면 분기 표가 버린다(오류 지표 +1 · 답 없음). 이 줄이 없으면 강화 요청이 조용히 버려진다
    return routes.OnPlayer(MsgType::C2S_ITEM_ENHANCE, sizeof(MSG_C2S_ITEM_ENHANCE), [this](CPlayer* p, CSerialBuffer* m) { RecvEnhance(p, m); });
}

void CEnhanceHandler::RecvEnhance(CPlayer* player, CSerialBuffer* pMsg)
{
    MSG_C2S_ITEM_ENHANCE recvMsg{};
    pMsg->GetData(reinterpret_cast<char*>(&recvMsg), sizeof(recvMsg));

    const CCharacter* npc = NpcLookup::FindAround(_mapManager, player, ActorId{ recvMsg.npcActorId });
    const EnhanceOutcome out = _enhanceSystem.Try(player, npc, recvMsg.slot, recvMsg.itemId, recvMsg.level);
    if (out.reject != EnhanceReject::COUNT)
    {
        // 거절 — 결과 한 장뿐. 아무것도 안 바뀌었다(칸 · 돈 패킷 없음)
        _sessionHub.SendPacket(player, MakeEnhanceResult(recvMsg.slot, ToEnhanceResult(out.reject), out.level));
        return;
    }
    // 돈을 냈다(성공 · 실패) — 칸 패킷(성공만) → S2C_MONEY → 결과 차례(Protocol.h 강화 절). 저장 요청은 하나 · 묶음 하나
    _itemHandler.FlushInventory(player);
    _sessionHub.SendPacket(player, MakeEnhanceResult(recvMsg.slot, out.success ? EnhanceResult::SUCCESS : EnhanceResult::FAILED, out.level));
}

#endif // USE_ENHANCE
