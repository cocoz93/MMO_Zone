#include "DuelHandler.h"

#if USE_DUEL

#include "SessionHub.h"
#include "MapManager.h"
#include "Zone.h"
#include "Player.h"
#include "GameMonitor.h"
#include "PacketRoutes.h"
#include "SerialBuffer.h"
#include <Protocol/Protocol.h>
#include <cassert>
#include "PacketBuild.h"   // 머리 쓰기 · 닫기 · 사람 정보 쓰기(WritePartyPerson — 결투도 거래와 같은 30B 구조체를 싣는다)

using namespace PacketBuild;

// ==========================================================================
// 결투 S2C 조립 — 이 클래스만 부른다. 쓰는 법은 PacketBuild.h 머리의 [규칙] 주석과 같다(스칼라는 << · pack(1)).
// ==========================================================================
namespace
{
    CSerialBuffer* MakeDuelAsk(uint32_t requestId, const CPlayer* from, uint32_t remainMs)
    {
        CSerialBuffer* buf = CSerialBuffer::Alloc();
        BeginPacket(buf, MSG_S2C_DUEL_ASK::TYPE);
        *buf << static_cast<uint32_t>(requestId);
        WritePartyPerson(buf, from);
        *buf << static_cast<uint32_t>(remainMs);
        FinalizePacket(buf);
        assert(buf->GetDataSize() == sizeof(MSG_S2C_DUEL_ASK));
        return buf;
    }

    CSerialBuffer* MakeDuelAskEnd(uint32_t requestId, DuelEnd why)
    {
        CSerialBuffer* buf = CSerialBuffer::Alloc();
        BeginPacket(buf, MSG_S2C_DUEL_ASK_END::TYPE);
        *buf << static_cast<uint32_t>(requestId);
        *buf << static_cast<uint8_t>(why);
        FinalizePacket(buf);
        assert(buf->GetDataSize() == sizeof(MSG_S2C_DUEL_ASK_END));
        return buf;
    }

    CSerialBuffer* MakeDuelStart(const CPlayer* opponent)
    {
        CSerialBuffer* buf = CSerialBuffer::Alloc();
        BeginPacket(buf, MSG_S2C_DUEL_START::TYPE);
        WritePartyPerson(buf, opponent);
        FinalizePacket(buf);
        assert(buf->GetDataSize() == sizeof(MSG_S2C_DUEL_START));
        return buf;
    }

    CSerialBuffer* MakeDuelEnd(DuelEnd why, ActorId actorId)
    {
        CSerialBuffer* buf = CSerialBuffer::Alloc();
        BeginPacket(buf, MSG_S2C_DUEL_END::TYPE);
        *buf << static_cast<uint8_t>(why);
        *buf << static_cast<int>(actorId);
        FinalizePacket(buf);
        assert(buf->GetDataSize() == sizeof(MSG_S2C_DUEL_END));
        return buf;
    }

    CSerialBuffer* MakeDuelFail(DuelFail why)
    {
        CSerialBuffer* buf = CSerialBuffer::Alloc();
        BeginPacket(buf, MSG_S2C_DUEL_FAIL::TYPE);
        *buf << static_cast<uint8_t>(why);
        FinalizePacket(buf);
        assert(buf->GetDataSize() == sizeof(MSG_S2C_DUEL_FAIL));
        return buf;
    }
}

bool CDuelHandler::RegisterRoutes(CPacketRoutes& routes)
{
    bool ok = true;
    // 이 두 줄이 없으면 결투 요청이 조용히 버려진다(등록 안 된 번호는 OnReceived 가 버리고 _packetErrors 만 올린다)
    ok &= routes.OnPlayer(MsgType::C2S_DUEL_REQUEST, sizeof(MSG_C2S_DUEL_REQUEST), [this](CPlayer* p, CSerialBuffer* m) { RecvDuelRequest(p, m); });
    ok &= routes.OnPlayer(MsgType::C2S_DUEL_ANSWER,  sizeof(MSG_C2S_DUEL_ANSWER),  [this](CPlayer* p, CSerialBuffer* m) { RecvDuelAnswer(p, m); });
    return ok;
}

// ==========================================================================
// 받기 — 규칙에 그대로 넘긴다(신청만 누른 사람을 주변에서 찾아 넘긴다)
// ==========================================================================
void CDuelHandler::RecvDuelRequest(CPlayer* player, CSerialBuffer* pMsg)
{
    MSG_C2S_DUEL_REQUEST recvMsg{};
    pMsg->GetData(reinterpret_cast<char*>(&recvMsg), sizeof(recvMsg));
    _duelSystem.Request(player, FindPlayerAround(player, ActorId{ recvMsg.targetId }), _frameCount);
}

void CDuelHandler::RecvDuelAnswer(CPlayer* player, CSerialBuffer* pMsg)
{
    MSG_C2S_DUEL_ANSWER recvMsg{};
    pMsg->GetData(reinterpret_cast<char*>(&recvMsg), sizeof(recvMsg));
    _duelSystem.Answer(player, recvMsg.requestId, recvMsg.accept != 0);
}

CPlayer* CDuelHandler::FindPlayerAround(CPlayer* player, ActorId actorId)
{
    CZone* zone = _mapManager.GetZone(player->_zoneId);
    if (zone == nullptr)
        return nullptr;

    // 어느 9칸인가(시야 규칙)는 섹터 관리자가 정한다(GetAroundSectorList) — 사람 목록만 본다(몬스터 · NPC 를 눌러도 NO_TARGET)
    const CSectorManager& sectors = zone->GetSectorManager();
    CSectorManager::SectorPos around[CSectorManager::MAX_AROUND_SECTORS];
    int32_t aroundCount = 0;
    sectors.GetAroundSectorList(player->_sectorX, player->_sectorY, around, aroundCount);
    for (int32_t i = 0; i < aroundCount; ++i)
    {
        for (CPlayer* other : sectors.GetSectorPlayers(around[i].x, around[i].y))
        {
            if (other->_actorId == actorId)
                return other;
        }
    }
    return nullptr;
}

// ==========================================================================
// 결투 알림 (IDuelEvents)
// ==========================================================================
void CDuelHandler::OnDuelAsk(CPlayer* to, uint32_t requestId, const CPlayer* from, uint32_t remainMs)
{
    _sessionHub.SendPacket(to, MakeDuelAsk(requestId, from, remainMs));
    _gameMonitor._duel._askSent.Inc();
}

void CDuelHandler::OnDuelAskEnd(CPlayer* to, uint32_t requestId, DuelEnd why)
{
    _sessionHub.SendPacket(to, MakeDuelAskEnd(requestId, why));
    _gameMonitor._duel._askEndSent.Inc();
}

void CDuelHandler::OnDuelStart(CPlayer* to, const CPlayer* opponent)
{
    _sessionHub.SendPacket(to, MakeDuelStart(opponent));
    _gameMonitor._duel._startSent.Inc();
}

void CDuelHandler::OnDuelEnd(CPlayer* to, DuelEnd why, ActorId actorId)
{
    _sessionHub.SendPacket(to, MakeDuelEnd(why, actorId));
    _gameMonitor._duel._endSent.Inc();
}

void CDuelHandler::OnDuelFail(CPlayer* to, DuelFail why)
{
    _sessionHub.SendPacket(to, MakeDuelFail(why));   // 세기는 규칙 쪽(CDuelSystem::Fail — 사유별)
}

#endif // USE_DUEL
