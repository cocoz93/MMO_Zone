#include "StorageHandler.h"

#if USE_STORAGE

#include "StorageSystem.h"
#include "ItemHandler.h"     // FlushInventory — 칸 패킷 + 틱 끝 저장 요청
#include "SessionHub.h"
#include "MapManager.h"
#include "NpcLookup.h"       // 요청이 가리킨 NPC 를 주변에서 찾기(상점 · 퀘스트와 같이 쓴다)
#include "Player.h"
#include "Inventory.h"       // 창고 칸 색인(STORAGE_BASE_INDEX · INVENTORY_ARRAY_SLOTS)
#include "PacketRoutes.h"
#include "SerialBuffer.h"
#include <Protocol/Protocol.h>
#include <cassert>
#include <cstddef>
#include "PacketBuild.h"     // 머리 쓰기·닫기

using namespace PacketBuild;   // 아래 조립 함수가 머리 쓰기·닫기를 이름만으로 부른다

namespace
{
    // 창고 거절 사유 → 와이어 값. 사유를 정하는 건 CStorageSystem(StorageSystem.h), 패킷 값으로 바꾸는 건 여기 —
    //   ShopHandler.cpp 의 ToShopFail 과 같은 꼴. 통과(COUNT)는 실패 패킷이 아니다.
    StorageFail ToStorageFail(StorageReject reject)
    {
        static_assert(static_cast<int>(StorageReject::COUNT) == static_cast<int>(StorageFail::COUNT), "사유를 늘렸으면 와이어(StorageFail)와 이 표에도");
        switch (reject)
        {
        case StorageReject::DEAD:         return StorageFail::DEAD;
        case StorageReject::NO_NPC:       return StorageFail::NO_NPC;
        case StorageReject::NOT_IN_REACH: return StorageFail::NOT_IN_REACH;
        case StorageReject::NOT_STORAGE:  return StorageFail::NOT_STORAGE;
        case StorageReject::BAD_SLOT:     return StorageFail::BAD_SLOT;
        case StorageReject::ITEM_CHANGED: return StorageFail::ITEM_CHANGED;
        case StorageReject::IN_TRADE:     return StorageFail::IN_TRADE;
        case StorageReject::BAD_COUNT:    return StorageFail::BAD_COUNT;
        case StorageReject::STORAGE_FULL: return StorageFail::STORAGE_FULL;
        case StorageReject::BAG_FULL:     return StorageFail::BAG_FULL;
        case StorageReject::COUNT:        break;
        }
        assert(false && "거절이 아닌 결과를 실패 패킷으로 바꾸려 했다");
        return StorageFail::NO_NPC;
    }

    // 필드 순서는 Protocol.h MSG_S2C_STORAGE_FAIL 과 글자 그대로 같아야 한다.
    CSerialBuffer* MakeStorageFail(uint16_t slot, StorageFail reason)
    {
        CSerialBuffer* buf = CSerialBuffer::Alloc();
        BeginPacket(buf, MSG_S2C_STORAGE_FAIL::TYPE);
        *buf << static_cast<uint16_t>(slot);
        *buf << static_cast<uint8_t>(reason);
        FinalizePacket(buf);
        assert(buf->GetDataSize() == sizeof(MSG_S2C_STORAGE_FAIL));
        return buf;
    }

    // 내 창고 — 가변 길이, 빈 칸은 안 싣는다. count 를 먼저 세어 앞에 쓴다(입장 목록 MakeInventory 와 같은 꼴).
    //   필드 순서는 Protocol.h InventoryEntry 와 글자 그대로 같아야 한다(칸 패킷 MakeInventorySlot 과 같은 주의).
    CSerialBuffer* MakeStorageList(const CInventory& inv)
    {
        int count = 0;
        for (int i = STORAGE_BASE_INDEX; i < INVENTORY_ARRAY_SLOTS; ++i)
        {
            if (inv.At(i).itemId != 0)
                ++count;
        }

        CSerialBuffer* buf = CSerialBuffer::Alloc();
        BeginPacket(buf, MSG_S2C_STORAGE_LIST::TYPE);
        *buf << static_cast<uint16_t>(count);
        for (int i = STORAGE_BASE_INDEX; i < INVENTORY_ARRAY_SLOTS; ++i)
        {
            const Item& s = inv.At(i);
            if (s.itemId == 0)
                continue;
            *buf << static_cast<uint16_t>(CInventory::SlotNumberOf(i));
            *buf << static_cast<int>(s.itemId);
            *buf << static_cast<int>(s.count);
            *buf << static_cast<uint8_t>(s.enhance);   // 강화 단계(InventoryEntry 끝) — 맡긴 장비의 단계가 창고 창에 보인다
        }
        FinalizePacket(buf);
        assert(buf->GetDataSize() ==
            offsetof(MSG_S2C_STORAGE_LIST, entries) + static_cast<size_t>(count) * sizeof(InventoryEntry));
        return buf;
    }
}

bool CStorageHandler::RegisterRoutes(CPacketRoutes& routes)
{
    bool ok = true;
    ok &= routes.OnPlayer(MsgType::C2S_STORAGE_OPEN, sizeof(MSG_C2S_STORAGE_OPEN), [this](CPlayer* p, CSerialBuffer* m) { RecvOpen(p, m); });
    ok &= routes.OnPlayer(MsgType::C2S_STORAGE_PUT,  sizeof(MSG_C2S_STORAGE_PUT),  [this](CPlayer* p, CSerialBuffer* m) { RecvPut(p, m); });
    ok &= routes.OnPlayer(MsgType::C2S_STORAGE_TAKE, sizeof(MSG_C2S_STORAGE_TAKE), [this](CPlayer* p, CSerialBuffer* m) { RecvTake(p, m); });
    return ok;
}

void CStorageHandler::Finish(CPlayer* player, uint16_t slot, StorageReject reject)
{
    if (reject != StorageReject::COUNT)
    {
        _sessionHub.SendPacket(player, MakeStorageFail(slot, ToStorageFail(reject)));
        return;
    }
    // 성공 알림은 따로 없다 — 바뀐 두 칸(가방 칸 · 창고 칸)의 칸 패킷이 결과다(버리기 · 팔기와 같은 꼴). 두 칸이 바뀌어도 저장 요청은 하나 · 묶음 하나
    _itemHandler.FlushInventory(player);
}

void CStorageHandler::RecvOpen(CPlayer* player, CSerialBuffer* pMsg)
{
    MSG_C2S_STORAGE_OPEN recvMsg{};
    pMsg->GetData(reinterpret_cast<char*>(&recvMsg), sizeof(recvMsg));

    const CCharacter* npc = NpcLookup::FindAround(_mapManager, player, ActorId{ recvMsg.npcActorId });
    const StorageReject reject = _storageSystem.Open(player, npc);
    if (reject != StorageReject::COUNT)
    {
        _sessionHub.SendPacket(player, MakeStorageFail(0, ToStorageFail(reject)));   // 열기는 칸이 없어 0(Protocol.h MSG_S2C_STORAGE_FAIL)
        return;
    }
    _sessionHub.SendPacket(player, MakeStorageList(player->_inventory));
}

void CStorageHandler::RecvPut(CPlayer* player, CSerialBuffer* pMsg)
{
    MSG_C2S_STORAGE_PUT recvMsg{};
    pMsg->GetData(reinterpret_cast<char*>(&recvMsg), sizeof(recvMsg));

    const CCharacter* npc = NpcLookup::FindAround(_mapManager, player, ActorId{ recvMsg.npcActorId });
    Finish(player, recvMsg.slot, _storageSystem.Put(player, npc, recvMsg.slot, recvMsg.count, recvMsg.itemId));
}

void CStorageHandler::RecvTake(CPlayer* player, CSerialBuffer* pMsg)
{
    MSG_C2S_STORAGE_TAKE recvMsg{};
    pMsg->GetData(reinterpret_cast<char*>(&recvMsg), sizeof(recvMsg));

    const CCharacter* npc = NpcLookup::FindAround(_mapManager, player, ActorId{ recvMsg.npcActorId });
    Finish(player, recvMsg.slot, _storageSystem.Take(player, npc, recvMsg.slot, recvMsg.count, recvMsg.itemId));
}

#endif // USE_STORAGE
