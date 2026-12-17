#include "ItemHandler.h"

#if USE_INVENTORY

#include "SessionHub.h"
#include "SelfNotifier.h"
#include "SightBroadcaster.h"
#include "StatSync.h"         // 물약이 채운 체력·마력 표시 · StatChange
#include "CharacterStore.h"   // USE_DB_WORKER — 가방이 바뀐 틱 끝 저장 요청
#include "ItemSystem.h"
#include "MapManager.h"
#include "Zone.h"
#include "Player.h"
#include "GameMonitor.h"
#include "GameDataFiles.h"
#include "PacketRoutes.h"
#include "SerialBuffer.h"
#include <Protocol/Protocol.h>
#include <Common/ErrorLog.h>
#include <cassert>
#include "PacketBuild.h" // 머리 쓰기·닫기 — 게임 서버 나누기 0-②

using namespace PacketBuild;   // 아래 조립 함수들이 머리 쓰기·닫기를 이름만으로 부른다

// ==========================================================================
// 가방·땅 S2C 조립과 거절 사유 → 와이어 값 — 이 클래스만 부른다(GameServer.cpp 에서 옮김 · 몸·주석 그대로).
//   쓰는 법(스칼라는 << · 고정배열·문자열은 SetData(raw) · pack(1))은 PacketBuild.h 머리의 [규칙] 주석과 같다.
// ==========================================================================
namespace
{
#if USE_DROP
    // 땅 아이템 쪽 사유 → 와이어 값. 사유를 정하는 건 존의 땅 아이템 관리자(GroundItem.h), 패킷 값으로 바꾸는 건 여기 —
    //   위 ToZoneChangeFailReason 과 같은 꼴(10-06, 아키텍처 전수검사 7번). 존 층은 Protocol.h 를 모른다.
    GroundItemGone ToGroundItemGone(GroundItemRemoval why)
    {
        switch (why)
        {
        case GroundItemRemoval::PICKED:  return GroundItemGone::PICKED;
        case GroundItemRemoval::EXPIRED: return GroundItemGone::EXPIRED;
        case GroundItemRemoval::CLEANED:   // 알릴 사람이 없는 사유 — 관리자가 알림을 안 보낸다
        case GroundItemRemoval::COUNT:   break;
        }
        assert(false && "와이어에 안 나가는 사유를 DELETE 로 바꾸려 했다");
        return GroundItemGone::EXPIRED;
    }

    PickupFail ToPickupFail(PickupReject reject)
    {
        switch (reject)
        {
        case PickupReject::DEAD:      return PickupFail::DEAD;
        case PickupReject::NO_ITEM:   return PickupFail::NO_ITEM;
        case PickupReject::NOT_OWNER: return PickupFail::NOT_OWNER;
        case PickupReject::NONE:      break;
        }
        assert(false && "거절이 아닌 결과를 실패 패킷으로 바꾸려 했다");
        return PickupFail::NO_ITEM;
    }
#endif

#if USE_INVENTORY
    // 쓰기·장착 거절 사유 → 와이어 값. 사유를 정하는 건 CItemSystem(ItemSystem.h), 패킷 값으로 바꾸는 건 여기 —
    //   위 ToPickupFail 과 같은 꼴(10-08, 아키텍처 2차 검사 2번). 통과(COUNT)는 실패 패킷이 아니다.
    UseItemFail ToUseItemFail(UseItemReject reject)
    {
        switch (reject)
        {
        case UseItemReject::BAD_SLOT:   return UseItemFail::BAD_SLOT;
        case UseItemReject::EMPTY:      return UseItemFail::EMPTY;
        case UseItemReject::ITEM_CHANGED: return UseItemFail::ITEM_CHANGED;
        case UseItemReject::IN_TRADE:   return UseItemFail::IN_TRADE;
        case UseItemReject::NOT_USABLE: return UseItemFail::NOT_USABLE;
        case UseItemReject::DEAD:       return UseItemFail::DEAD;
        case UseItemReject::COOLDOWN:   return UseItemFail::COOLDOWN;
        case UseItemReject::FULL_HP:    return UseItemFail::FULL_HP;
        case UseItemReject::FULL_MP:    return UseItemFail::FULL_MP;
        case UseItemReject::COUNT:      break;
        }
        assert(false && "거절이 아닌 결과를 실패 패킷으로 바꾸려 했다");
        return UseItemFail::BAD_SLOT;
    }

#if USE_EQUIP
    EquipFail ToEquipFail(EquipReject reject)
    {
        switch (reject)
        {
        case EquipReject::BAD_SLOT:       return EquipFail::BAD_SLOT;
        case EquipReject::EMPTY:          return EquipFail::EMPTY;
        case EquipReject::ITEM_CHANGED:   return EquipFail::ITEM_CHANGED;
        case EquipReject::IN_TRADE:       return EquipFail::IN_TRADE;
        case EquipReject::NOT_EQUIPPABLE: return EquipFail::NOT_EQUIPPABLE;
        case EquipReject::WRONG_JOB:      return EquipFail::WRONG_JOB;
        case EquipReject::LEVEL_TOO_LOW:  return EquipFail::LEVEL_TOO_LOW;
        case EquipReject::DEAD:           return EquipFail::DEAD;
        case EquipReject::COOLDOWN:       return EquipFail::COOLDOWN;
        case EquipReject::TAB_FULL:       return EquipFail::TAB_FULL;
        case EquipReject::COUNT:          break;
        }
        assert(false && "거절이 아닌 결과를 실패 패킷으로 바꾸려 했다");
        return EquipFail::BAD_SLOT;
    }
#endif
#endif

    // ── 인벤토리 (USE_INVENTORY) ──
    //   필드 순서는 Protocol.h 의 InventoryEntry·MSG_S2C_INVENTORY_SLOT 와 글자 그대로 같아야 한다.

    CSerialBuffer* MakeInventorySlot(uint16_t slot, int32_t itemId, int32_t count, uint8_t enhance)
    {
        CSerialBuffer* buf = CSerialBuffer::Alloc();
        BeginPacket(buf, MSG_S2C_INVENTORY_SLOT::TYPE);
        *buf << static_cast<uint16_t>(slot);
        *buf << static_cast<int>(itemId);
        *buf << static_cast<int>(count);
        *buf << static_cast<uint8_t>(enhance);   // 강화 단계 — 칸 상태 한 장에 같이(Protocol.h MSG_S2C_INVENTORY_SLOT)
        FinalizePacket(buf);
        assert(buf->GetDataSize() == sizeof(MSG_S2C_INVENTORY_SLOT));
        return buf;
    }

    CSerialBuffer* MakeUseItemFail(uint16_t slot, UseItemFail reason)
    {
        CSerialBuffer* buf = CSerialBuffer::Alloc();
        BeginPacket(buf, MSG_S2C_USE_ITEM_FAIL::TYPE);
        *buf << static_cast<uint16_t>(slot);
        *buf << static_cast<uint8_t>(reason);
        FinalizePacket(buf);
        assert(buf->GetDataSize() == sizeof(MSG_S2C_USE_ITEM_FAIL));
        return buf;
    }

#if USE_EQUIP
    CSerialBuffer* MakeEquipFail(uint16_t slot, EquipFail reason)
    {
        CSerialBuffer* buf = CSerialBuffer::Alloc();
        BeginPacket(buf, MSG_S2C_EQUIP_FAIL::TYPE);
        *buf << static_cast<uint16_t>(slot);
        *buf << static_cast<uint8_t>(reason);
        FinalizePacket(buf);
        assert(buf->GetDataSize() == sizeof(MSG_S2C_EQUIP_FAIL));
        return buf;
    }
#endif

#if USE_DROP
    CSerialBuffer* MakePickupFail(PickupFail reason, int32_t itemId)
    {
        CSerialBuffer* buf = CSerialBuffer::Alloc();
        BeginPacket(buf, MSG_S2C_PICKUP_FAIL::TYPE);
        *buf << static_cast<uint8_t>(reason);
        *buf << static_cast<int32_t>(itemId);
        FinalizePacket(buf);
        assert(buf->GetDataSize() == sizeof(MSG_S2C_PICKUP_FAIL));
        return buf;
    }

    // 버리기 거절 사유 → 와이어 값. 사유를 정하는 건 CItemSystem(ItemSystem.h), 패킷 값으로 바꾸는 건 여기(ToPickupFail 과 같은 꼴)
    DiscardFail ToDiscardFail(DiscardReject reject)
    {
        switch (reject)
        {
        case DiscardReject::DEAD:          return DiscardFail::DEAD;
        case DiscardReject::BAD_SLOT:      return DiscardFail::BAD_SLOT;
        case DiscardReject::ITEM_CHANGED:  return DiscardFail::ITEM_CHANGED;
        case DiscardReject::IN_TRADE:      return DiscardFail::IN_TRADE;
        case DiscardReject::NOT_DROPPABLE: return DiscardFail::NOT_DROPPABLE;
        case DiscardReject::ENHANCED:      return DiscardFail::ENHANCED;
        case DiscardReject::BAD_COUNT:     return DiscardFail::BAD_COUNT;
        case DiscardReject::COUNT:         break;
        }
        assert(false && "거절이 아닌 결과를 실패 패킷으로 바꾸려 했다");
        return DiscardFail::BAD_SLOT;
    }

    CSerialBuffer* MakeDiscardFail(uint16_t slot, DiscardFail reason)
    {
        CSerialBuffer* buf = CSerialBuffer::Alloc();
        BeginPacket(buf, MSG_S2C_ITEM_DISCARD_FAIL::TYPE);
        *buf << static_cast<uint16_t>(slot);
        *buf << static_cast<uint8_t>(reason);
        FinalizePacket(buf);
        assert(buf->GetDataSize() == sizeof(MSG_S2C_ITEM_DISCARD_FAIL));
        return buf;
    }
#endif // USE_DROP
}

// 받은 패킷 등록 — 줄마다 옛 크기 표의 함정 주석을 그대로 옮겼다(게임 서버 나누기 0-④ 의 등록에서 이 클래스 몫 넷 · 6 단계). 버리기 · 정리는 그 뒤에 더했다.
bool CItemHandler::RegisterRoutes(CPacketRoutes& routes)
{
    bool ok = true;
#if USE_INVENTORY
    // 이 줄이 없으면 물약 쓰기가 조용히 버려진다(등록 안 된 번호는 OnReceived 가 조용히 버린다 — 답도 로그도 없다).
    ok &= routes.OnPlayer(MsgType::C2S_USE_ITEM, sizeof(MSG_C2S_USE_ITEM), [this](CPlayer* p, CSerialBuffer* m) { RecvUseItem(p, m); });
    // 정리도 가방만 있으면 된다 — 아래 USE_EQUIP · USE_DROP 블록에 넣으면 그 기능을 끈 빌드에서 정리가 조용히 죽는다.
    ok &= routes.OnPlayer(MsgType::C2S_INVENTORY_SORT, sizeof(MSG_C2S_INVENTORY_SORT),   // 몸 없음 — 헤더뿐
                           [this](CPlayer* p, CSerialBuffer* m) { RecvSort(p, m); });
#endif
#if USE_EQUIP
    // 이 두 줄이 없으면 끼우기·빼기가 조용히 버려진다(위 물약과 같은 함정 — 거절 패킷도 안 간다).
    ok &= routes.OnPlayer(MsgType::C2S_EQUIP,   sizeof(MSG_C2S_EQUIP),   [this](CPlayer* p, CSerialBuffer* m) { RecvEquip(p, m); });
    ok &= routes.OnPlayer(MsgType::C2S_UNEQUIP, sizeof(MSG_C2S_UNEQUIP), [this](CPlayer* p, CSerialBuffer* m) { RecvUnequip(p, m); });
#endif
#if USE_DROP
    ok &= routes.OnPlayer(MsgType::C2S_PICKUP, sizeof(MSG_C2S_PICKUP),   // 몸 없음 — 헤더뿐
                           [this](CPlayer* p, CSerialBuffer* m) { RecvPickup(p, m); });
    // 이 줄이 없으면 버리기가 조용히 버려진다(위 물약과 같은 함정 — 거절 패킷도 안 간다).
    ok &= routes.OnPlayer(MsgType::C2S_ITEM_DISCARD, sizeof(MSG_C2S_ITEM_DISCARD),
                           [this](CPlayer* p, CSerialBuffer* m) { RecvDiscard(p, m); });
#endif
    return ok;
}

void CItemHandler::FlushInventory(CPlayer* player)
{
    CInventory& inv = player->_inventory;
    inv.TakeChanges([&](int index)
    {
        // 칸의 "최종값"을 보낸다 — 증감이 아니라서 같은 칸이 두 번 가도 결과가 같다
        const Item& s = inv.At(index);
        const uint16_t slotNo = CInventory::SlotNumberOf(index);
        _sessionHub.SendPacket(player, MakeInventorySlot(slotNo, s.itemId, s.count, s.enhance));
        _gameMonitor._inventory._slotUpdatesSent.Inc();
    });

    // 돈 — 바뀌었으면 최종값 한 장(만드는 곳은 본인 알림 한 곳 — SelfNotifier::SendMoney). 칸과 같은 요청에서 바뀌어도 패킷은 따로, 저장 묶음은 하나다
    const bool moneyChanged = inv.TakeMoneyChange();
    if (moneyChanged)
        _selfNotifier.SendMoney(player);

#if USE_DB_WORKER
    // DB 는 이 틱 끝에 — 가방이 스스로 켠 저장 표시(CInventory::HasUnsaved)를 저장소가 한 묶음으로 싣는다(캐릭터 행은 바뀌었을 때만 같이).
    //   같은 요청에서 바뀐 체력·경험치도 같은 묶음이라 강제 종료 뒤에도 같은 순간으로 돌아온다(물약 · 방 보상 — 저장 플랜 C).
    //   빈 칸은 행을 지우지 않고 itemId 0 으로 덮는다(DB 계정에 DELETE 권한이 없다).
    //   돈은 캐릭터 행의 열이라 칸 표시가 없다 — 바뀌었으면 같은 사유(가방 — 돈은 가방의 일부)로 요청하고, 묶음에 싣는 판정은
    //   저장소가 마지막으로 실은 값과 견준다(ShouldSave). 사고팔기처럼 칸·돈이 같이 바뀌어도 요청은 하나 · 묶음은 하나 = 트랜잭션 하나.
    if (_characterStore.IsRunning() && (inv.HasUnsaved() || moneyChanged))
        _characterStore.RequestSave(player, SaveReason::BAG);
#endif
}

void CItemHandler::RecvUseItem(CPlayer* player, CSerialBuffer* pMsg)
{
    MSG_C2S_USE_ITEM recvMsg{};
    pMsg->GetData(reinterpret_cast<char*>(&recvMsg), sizeof(recvMsg));

    // 판정·적용(체력·마력·개수·대기시간)·세기는 CItemSystem — 여기는 결과를 패킷으로 바꿔 내보내기만 한다
    const ItemDef* used = nullptr;
    const UseItemReject reject = _itemSystem.UseItem(player, recvMsg.slot, recvMsg.itemId, _frameCount, used);
    if (reject != UseItemReject::COUNT)
    {
        _sessionHub.SendPacket(player, MakeUseItemFail(recvMsg.slot, ToUseItemFail(reject)));
        return;
    }

    // 칸 갱신(본인) → 채운 쪽 표시. 효과마다 받는 사람이 다르다(10-11) — 한 물약 한 효과라 둘 중 하나만 간다.
    //   체력이면 본인 + 주변(남의 머리 위 막대도 차야 한다 — 레벨업 때 체력 방송과 같은 꼴),
    //   마력이면 본인에게만(S2C_ACTOR_MP — 남의 마력은 화면에 안 그린다). 보내기는 틱 끝 스탯 알림(CStatSync).
    //   ★ 칸 패킷이 통보보다 앞선다(시험이 이 순서로 "이 값이 물약 몫"을 가린다) — 통보가 틱 끝이라 늘 뒤다.
    FlushInventory(player);
    uint8_t healed = 0;
    if (used->healHp > 0) healed |= StatChange::AROUND_HP;
#if USE_SKILL
    if (used->healMp > 0) healed |= StatChange::SELF_MP;
#endif
    _statSync.Mark(player, healed);
}

void CItemHandler::RecvSort(CPlayer* player, CSerialBuffer* /*pMsg*/)   // 몸이 없다 — 헤더뿐
{
    // 순서 · 합치기는 가방의 규칙이고 세는 것은 CItemSystem 이다. 바뀐 칸이 없으면 칸 패킷 · 저장 요청이 하나도 안 나간다
    _itemSystem.SortBag(player);
    FlushInventory(player);
}

#if USE_EQUIP
// ==========================================================================
// 장착 — 판정·맞바꾸기·대기시간·스탯은 CItemSystem::Equip(ItemSystem.cpp), 여기는 받기와 내보내기만
// ==========================================================================
void CItemHandler::RecvEquip(CPlayer* player, CSerialBuffer* pMsg)
{
    MSG_C2S_EQUIP recvMsg{};
    pMsg->GetData(reinterpret_cast<char*>(&recvMsg), sizeof(recvMsg));
    ApplyEquip(player, recvMsg.slot, recvMsg.itemId, false);
}

void CItemHandler::RecvUnequip(CPlayer* player, CSerialBuffer* pMsg)
{
    MSG_C2S_UNEQUIP recvMsg{};
    pMsg->GetData(reinterpret_cast<char*>(&recvMsg), sizeof(recvMsg));
    ApplyEquip(player, recvMsg.slot, 0, true);   // 빼기는 번호를 안 본다(요청에 없다)
}

void CItemHandler::ApplyEquip(CPlayer* player, uint16_t slot, int32_t itemId, bool unequip)
{
    // 바뀌기 전 — 무기 칸(겉모습)과 속도(move_speed 장비)를 적어 두고 성공 뒤에 견준다
    const int32_t weaponBefore = player->_inventory.At(WornIndexOf(EquipSlot::WEAPON)).itemId;
    const int32_t speedBefore  = player->_speed;
    const EquipReject reject = _itemSystem.Equip(player, slot, itemId, unequip, _frameCount);
    if (reject != EquipReject::COUNT)
    {
        _sessionHub.SendPacket(player, MakeEquipFail(slot, ToEquipFail(reject)));
        return;
    }

    // 칸 패킷 둘(DB 는 틱 끝 묶음 하나). 새 공격력은 CItemSystem::Equip 이 다시 세울 때 표시가 남아 틱 끝 스탯 알림(CStatSync)이 보낸다
    //   (공격력이 그대로면 안 보낸다). ★ 칸 패킷이 MY_STATS 보다 앞선다(클라가 무기 칸을 먼저 알고 숫자를 채운다) — MY_STATS 가 틱 끝이라 늘 뒤다.
    FlushInventory(player);

    // 겉모습 — 주변에(본인 빼고 — 본인은 위 칸 패킷으로 안다). 벗어서 맨몸이 돼도 보낸다(0 — 받는 쪽이 무기를 지운다 · Protocol.h 겉모습 절)
    //   남에게 처음 보일 때의 겉모습은 보이기 함수들이 등장 바로 뒤에 붙인다(SightBroadcaster.cpp 「보이기」) — 여기는 바뀔 때뿐
    //   ★ 무기 칸이 바뀔 때만 — 남의 화면에 그리는 것은 무기뿐이라 보호구 · 장신구를 끼울 때 보내면 같은 값을 다시 보내는 셈이다(설계 3절 7)
    // 속도 — move_speed 장비로 속도가 바뀌면 주변에(본인 포함 — 본인 화면의 걸음도 이 값을 따른다 · /gm 과 같은 한 줄 · 설계 3절 2)
    const bool lookChanged  = player->_inventory.At(WornIndexOf(EquipSlot::WEAPON)).itemId != weaponBefore;
    const bool speedChanged = player->_speed != speedBefore;
    if (!lookChanged && !speedChanged)
        return;
    if (CZone* zone = _mapManager.GetZone(player->_zoneId))
    {
        if (lookChanged)
            _sightBroadcaster.BroadcastAroundSector(zone, player, MakeActorLook(player, LookOf(player)), true);
        if (speedChanged)
            _sightBroadcaster.BroadcastAroundSector(zone, player, MakeActorSpeed(player->_actorId, player->_speed), false);
    }
}
#endif // USE_EQUIP

#if USE_DROP
GroundItemContext CItemHandler::MakeGroundItemContext()
{
    return GroundItemContext{ *this, _gameMonitor };
}

// 게임 루프 5(빈 채널 정리)의 콜백에 있던 몸 그대로(게임 서버 나누기 14 단계) — 묶음은 정리 한 번에 하나 만들던 것을 존마다 만든다(참조 둘뿐이다)
void CItemHandler::OnErasingZone(CZone* zone)
{
    zone->GetGroundItemManager().ForgetAll(MakeGroundItemContext());   // 땅의 아이템은 세기만 — 목록은 존과 함께 사라진다(알릴 사람이 없다)
}

// ── 땅 아이템 알림과 번호 부탁 (IGroundItemEvents) ── 패킷 조립·송신은 이 파일 것을 그대로 쓴다.

int32_t CItemHandler::AllocGroundId()
{
    return _nextGroundId++;
}

void CItemHandler::OnGroundItemDrop(CZone* zone, const CGroundItem& item, int32_t sectorX, int32_t sectorY)
{
    _sightBroadcaster.BroadcastGroundItemCreate(zone, item, sectorX, sectorY);   // 주변에 CREATE(DROP) — 몸은 CSightBroadcaster 로 옮겼다(3 단계)
}

void CItemHandler::OnGroundItemGone(CZone* zone, int32_t sectorX, int32_t sectorY,
                                   int32_t groundId, GroundItemRemoval why, ActorId pickerId)
{
    const GroundItemGone wire = ToGroundItemGone(why);   // 사유 → 와이어 값은 여기서 — 관리자는 패킷을 모른다

    // 주변 + 같은 틱 이동자에게 DELETE — 몸은 CSightBroadcaster 로 옮겼다(3 단계)
    _sightBroadcaster.BroadcastGroundItemDelete(zone, sectorX, sectorY, groundId, wire, pickerId);
}

void CItemHandler::TickGroundItems()
{
    if (++_groundItemScanCounter < GROUND_ITEM_SCAN_FRAMES)
        return;
    _groundItemScanCounter = 0;

    // 훑기는 존마다 관리자가 — 땅에 아무것도 없는 존은 거기서 바로 끝난다
    const GroundItemContext ctx = MakeGroundItemContext();
    _mapManager.ForEachZone([&](CZone* zone)
    {
        zone->GetGroundItemManager().TickExpire(ctx, _frameCount);
    });
}

void CItemHandler::RecvPickup(CPlayer* player, CSerialBuffer* /*pMsg*/)   // 몸이 없다 — 헤더뿐
{
    CZone* zone = _mapManager.GetZone(player->_zoneId);
    if (zone == nullptr)
        return;

    CGroundItemManager& groundItems = zone->GetGroundItemManager();
    CGroundItemManager::PickupTarget at;
    const PickupReject reject = groundItems.FindPickup(player, _frameCount, at);   // 존의 판정(그 층의 어휘)
    PickupFail fail = (reject == PickupReject::NONE) ? PickupFail::COUNT : ToPickupFail(reject);   // 와이어 값으로는 여기서
    int32_t failItemId = 0;

    if (reject == PickupReject::NONE)
    {
        const CGroundItem& g = groundItems.GetSectorItems(at.sectorX, at.sectorY)[at.index];
        const ItemDef* def = _gameDataFiles.Item().Find(g.item.itemId);
        if (def == nullptr)
        {
            assert(false && "드랍 표 로드가 아이템 표에 없는 번호를 막는다");
            return;
        }

        // ★ 가방 넣기가 먼저, 땅에서 빼기가 나중 — 반대면 가득 찬 가방에서 아이템이 사라진다
        const InvAddResult r = player->_inventory.TryAdd(*def, g.item.count);
        if (r == InvAddResult::OK)
        {
            if (def->store == ItemStore::MONEY)
                _gameMonitor._inventory._moneyIn[static_cast<int>(MoneySource::PICKUP)].Add(g.item.count);   // 돈 무더기 — 개수 = 금액(전)
            else
                _gameMonitor._inventory._itemsAdded.Add(g.item.count);   // /item 과 같은 카운터 — 가방에 들어간 개수(돈은 단위가 달라 위에만)
            groundItems.Remove(MakeGroundItemContext(), at.sectorX, at.sectorY, at.index,
                               GroundItemRemoval::PICKED, player->_actorId);
            FlushInventory(player);   // 칸 패킷 + 그 틱 끝 저장 요청
            return;
        }

        // 드랍 아이템은 표에 있고 개수 1 이상이라 TryAdd 가 돌려줄 거절은 둘 — 그 탭이 가득(칸 아이템) · 돈 상한(돈 아이템).
        //   둘 다 아이템은 땅에 그대로. 그 밖의 값은 올 수 없다(위 두 조건이 막는다) — 경우를 하나로 뭉치지 않고 다 적는다
        _gameMonitor._inventory._addRejected[static_cast<int>(r)].Inc();
        switch (r)
        {
        case InvAddResult::TAB_FULL:   fail = PickupFail::TAB_FULL;   break;
        case InvAddResult::MONEY_FULL: fail = PickupFail::MONEY_FULL; break;
        case InvAddResult::OK:
        case InvAddResult::UNKNOWN_ITEM:
        case InvAddResult::BAD_COUNT:
        case InvAddResult::COUNT:
            assert(false && "드랍 아이템 넣기는 가득 · 돈 상한 말고 거절할 수 없다");
            fail = PickupFail::TAB_FULL;
            break;
        }
        failItemId = g.item.itemId;   // 클라가 어느 탭이 찼는지 · 돈이 넘쳤는지 안다
    }

    _gameMonitor._drop._pickupRejected[static_cast<int>(fail)].Inc();
    _sessionHub.SendPacket(player, MakePickupFail(fail, failItemId));
}

void CItemHandler::RecvDiscard(CPlayer* player, CSerialBuffer* pMsg)
{
    MSG_C2S_ITEM_DISCARD recvMsg{};
    pMsg->GetData(reinterpret_cast<char*>(&recvMsg), sizeof(recvMsg));

    CZone* zone = _mapManager.GetZone(player->_zoneId);
    if (zone == nullptr)
        return;   // 줍기와 같은 방어 — 가방을 건드리기 전에 끝낸다

    Item dropped;
    const DiscardReject reject = _itemSystem.Discard(player, recvMsg.slot, recvMsg.count, recvMsg.itemId, dropped);
    if (reject != DiscardReject::COUNT)
    {
        _sessionHub.SendPacket(player, MakeDiscardFail(recvMsg.slot, ToDiscardFail(reject)));
        return;
    }

    // 가방에서 뺀 뒤 땅에 — DropDiscarded 는 실패 길이 없어(땅 수 상한 없음) 둘 사이에 빠지는 길이 없다. 같은 틱 한 함수 안이다.
    //   땅에는 바로 놓되 주인 = 버린 사람 · 그의 저장이 DB 에 확정될 때까지 남은 못 줍는다(버리기 잠금 — 설계 phase2-c2 「저장 순서」).
    //   남이 먼저 줍고 그 저장이 먼저 확정된 채 존이 죽으면 둘 다 갖는다. 거래(짝 저장) · 우편(확정 뒤 알림)과 같은 까닭이다.
    //   DB 를 끈 빌드 · 저장소가 안 도는 때는 확정이 오지 않으니 잠그지 않는다(주인 없음 = 누구나 바로).
#if USE_DB_WORKER
    const bool waitSave = _characterStore.IsRunning();
#else
    const bool waitSave = false;
#endif
    const CGroundItemManager::Placed at = zone->GetGroundItemManager().DropDiscarded(
        MakeGroundItemContext(), dropped, player->_x, player->_y, waitSave ? player->_characterId : NO_CHARACTER, _frameCount);
#if USE_DB_WORKER
    if (waitSave)
    {
        // 지금 바뀐 칸은 다음에 만드는 묶음(이 번호 이상)이 싣는다 — 그 OK 회신이 OnSaveConfirmed 로 온다
        CPlayer::DiscardLock lock;
        lock.groundId = at.groundId;
        lock.zoneId   = player->_zoneId;
        lock.sectorX  = at.sectorX;
        lock.sectorY  = at.sectorY;
        lock.needNo   = _characterStore.NextBundleNo(player);
        player->_discardLocks.push_back(lock);
        _gameMonitor._inventory._discardLocks.Inc();
    }
#else
    (void)at;
#endif
    FlushInventory(player);   // 칸 패킷 + 그 틱 끝 저장 요청 — 성공 알림은 따로 없다(칸 패킷 + 땅 CREATE 가 결과)
}

#if USE_DB_WORKER
void CItemHandler::OnSaveConfirmed(CPlayer* player, uint32_t bundleNo)
{
    std::vector<CPlayer::DiscardLock>& locks = player->_discardLocks;
    for (size_t i = 0; i < locks.size();)
    {
        const CPlayer::DiscardLock& lock = locks[i];
        if (!CCharacterStore::BundleCovers(bundleNo, lock.needNo))
        {
            ++i;   // 버린 뒤에 낸 묶음이 아직 안 돌아왔다
            continue;
        }
        CZone* zone = _mapManager.GetZone(lock.zoneId);   // 채널이 지워졌으면 없다 — 땅도 같이 사라졌다
        const bool released = zone != nullptr && zone->GetGroundItemManager().Unlock(lock.groundId, lock.sectorX, lock.sectorY, _frameCount);
        _gameMonitor._inventory._discardUnlocks[static_cast<int>(released ? DiscardUnlock::RELEASED : DiscardUnlock::GONE)].Inc();
        locks[i] = locks.back();   // 순서가 뜻이 없어 자리 바꿔 빼기 — 당겨 온 것을 아직 안 봤으니 i 를 올리지 않는다
        locks.pop_back();
    }
}

void CItemHandler::OnLeavingGame(CPlayer* player)
{
    if (player->_discardLocks.empty())
        return;
    _gameMonitor._inventory._discardUnlocks[static_cast<int>(DiscardUnlock::ABANDONED)].Add(static_cast<int64_t>(player->_discardLocks.size()));
    player->_discardLocks.clear();
}
#endif
#endif // USE_DROP

#endif // USE_INVENTORY
