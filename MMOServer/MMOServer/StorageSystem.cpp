#include "StorageSystem.h"

#if USE_STORAGE

#include "Player.h"          // 생사 · 가방(가방 칸 · 창고 칸) · 자리
#include "Character.h"       // 말 걸기 칸(Talk) · NPC 의 지금 자리
#include "GameDataFiles.h"   // 아이템 표 · NPC 줄(NpcDef)
#include "GameMonitor.h"     // 창고 지표
#include "Reach.h"           // 손 닿는 범위 식 — 포털 · 상점과 같은 한 곳
#include <cassert>

CStorageSystem::CStorageSystem(const CGameDataFiles& tables, CGameMonitor& gameMonitor)
    : _tables(tables)
    , _gameMonitor(gameMonitor)
{
}

StorageReject CStorageSystem::Rejected(StorageReject reject)
{
    assert(reject != StorageReject::COUNT && "통과를 거절로 세려 했다");
    _gameMonitor._storage._rejected[static_cast<int>(reject)].Inc();
    return reject;
}

// ==========================================================================
// 공통 앞 넷 — 쓰러짐 · NPC(있나 · 손이 닿나 · 창고지기인가)
// ==========================================================================
StorageReject CStorageSystem::CheckNpc(const CPlayer* player, const CCharacter* npc) const
{
    if (player->_health.IsDead())
        return StorageReject::DEAD;

    // 상대는 타입(CNpc)이 아니라 말 걸기 칸으로 가른다 — 상점과 같은 판정(사람 · 몬스터는 말 걸기 칸이 없다)
    const NpcDef* talk = (npc != nullptr) ? npc->Talk() : nullptr;
    if (talk == nullptr)
        return StorageReject::NO_NPC;

    // 반경은 NPC 의 지금 자리에서 — 표 자리가 아니라(움직이는 NPC 가 생겨도 같은 식)
    if (!Reach::InRadius(player->_x, player->_y, npc->_x, npc->_y, static_cast<float>(talk->radius)))
        return StorageReject::NOT_IN_REACH;

    // 창고지기인지는 손이 닿는 것을 본 뒤에 — 상점은 「상점 없는 NPC」를 NO_NPC 로 묶지만 창고는 사유를 따로 둔다(와이어 StorageFail 3)
    if (!talk->storage)
        return StorageReject::NOT_STORAGE;

    return StorageReject::COUNT;
}

// ==========================================================================
// 열기
// ==========================================================================
StorageReject CStorageSystem::Open(const CPlayer* player, const CCharacter* npc)
{
    const StorageReject reject = CheckNpc(player, npc);
    if (reject != StorageReject::COUNT)
        return Rejected(reject);

    _gameMonitor._storage._opened.Inc();   // 통과 = 부르는 쪽이 목록 한 장을 보낸다 — 「연 횟수 = 보낸 목록 수」
    return StorageReject::COUNT;
}

// ==========================================================================
// 맡기기 — 가방 칸 → 창고
// ==========================================================================
StorageReject CStorageSystem::CheckPut(const CPlayer* player, const CCharacter* npc, uint16_t slot, int32_t count, int32_t itemId,
                                       int& outIndex, const ItemDef*& outDef) const
{
    const StorageReject npcReject = CheckNpc(player, npc);
    if (npcReject != StorageReject::COUNT)
        return npcReject;

    // 칸 — 범위 밖 · 착용 칸(끼운 무기는 빼고 맡긴다) · 창고 칸 번호(FindInvSlot 이 모른다) · 빈 칸
    InvTab tab;
    if (!FindInvSlot(slot, tab, outIndex) || IsWornIndex(outIndex))
        return StorageReject::BAD_SLOT;
    const Item& s = player->_inventory.At(outIndex);
    if (s.itemId == 0)
        return StorageReject::BAD_SLOT;
    if (!player->_inventory.HoldsItem(outIndex, itemId))
        return StorageReject::ITEM_CHANGED;   // 화면이 옛것 — 맡기려던 것이 아니다
    // 가방 칸의 아이템은 표에 있다 — 불러오기가 표에 없는 번호를 거르고(UNKNOWN_ITEM) 표는 재시작 없이 안 바뀐다. 닿지 않는 자리라 칸 사유로 둔다
    outDef = _tables.Item().Find(s.itemId);
    assert(outDef != nullptr && outDef->store == ItemStore::SLOT && "가방 칸에는 표에 있는 칸 아이템만 든다");
    if (outDef == nullptr)
        return StorageReject::BAD_SLOT;

    if (player->_inventory.IsLocked(outIndex))
        return StorageReject::IN_TRADE;   // 거래창에 올린 칸 — 맡기면 올린 것이 사라진다

    if (count < 1 || count > s.count)
        return StorageReject::BAD_COUNT;

    return StorageReject::COUNT;   // 통과 — STORAGE_FULL 은 넣어 봐야 안다(Put)
}

StorageReject CStorageSystem::Put(CPlayer* player, const CCharacter* npc, uint16_t slot, int32_t count, int32_t itemId)
{
    int index = -1;
    const ItemDef* def = nullptr;
    const StorageReject reject = CheckPut(player, npc, slot, count, itemId, index, def);
    if (reject != StorageReject::COUNT)
        return Rejected(reject);

    // 넣기가 먼저, 빼기가 나중 — 창고 넣기는 「전부 아니면 아무것도」라, 안 들어가면 가방도 그대로다(사기와 같은 순서)
    //   단계를 넘긴다 — 번호와 개수만 넘기면 맡긴 장비가 +0 이 된다(Item.h [강화])
    if (!player->_inventory.TryAddStorage(*def, count, player->_inventory.At(index).enhance))
        return Rejected(StorageReject::STORAGE_FULL);

    player->_inventory.Remove(index, count);
    _gameMonitor._storage._put.Add(count);
    return StorageReject::COUNT;
}

// ==========================================================================
// 찾기 — 창고 칸 → 가방
// ==========================================================================
StorageReject CStorageSystem::CheckTake(const CPlayer* player, const CCharacter* npc, uint16_t slot, int32_t count, int32_t itemId,
                                        int& outIndex, const ItemDef*& outDef) const
{
    const StorageReject npcReject = CheckNpc(player, npc);
    if (npcReject != StorageReject::COUNT)
        return npcReject;

    // 칸 — 창고 칸 번호(500~)가 아니다(가방 칸 번호 · 구간 밖) · 빈 칸
    if (!FindStorageSlot(slot, outIndex))
        return StorageReject::BAD_SLOT;
    const Item& s = player->_inventory.At(outIndex);
    if (s.itemId == 0)
        return StorageReject::BAD_SLOT;
    if (!player->_inventory.HoldsItem(outIndex, itemId))
        return StorageReject::ITEM_CHANGED;   // 화면이 옛것 — 찾으려던 것이 아니다
    // 창고 칸의 아이템도 표에 있는 칸 아이템뿐이다 — 불러오기가 표에 없는 번호 · 돈 줄을 거르고(LoadSlot) 맡기기는 가방 칸에서만 온다
    outDef = _tables.Item().Find(s.itemId);
    assert(outDef != nullptr && outDef->store == ItemStore::SLOT && "창고 칸에는 표에 있는 칸 아이템만 든다");
    if (outDef == nullptr)
        return StorageReject::BAD_SLOT;

    if (count < 1 || count > s.count)
        return StorageReject::BAD_COUNT;

    return StorageReject::COUNT;   // 통과 — BAG_FULL 은 넣어 봐야 안다(Take)
}

StorageReject CStorageSystem::Take(CPlayer* player, const CCharacter* npc, uint16_t slot, int32_t count, int32_t itemId)
{
    int index = -1;
    const ItemDef* def = nullptr;
    const StorageReject reject = CheckTake(player, npc, slot, count, itemId, index, def);
    if (reject != StorageReject::COUNT)
        return Rejected(reject);

    // 넣기가 먼저, 빼기가 나중 — 넣기는 「전부 아니면 아무것도」라, 안 들어가면 창고도 그대로다
    //   단계를 넘긴다 — 맡길 때 따라온 단계가 가방으로 돌아온다
    const InvAddResult added = player->_inventory.TryAdd(*def, count, player->_inventory.At(index).enhance);
    if (added != InvAddResult::OK)
    {
        assert(added == InvAddResult::TAB_FULL && "개수 · 담는 자리(칸 아이템)는 판정이 봤다 — 남는 거절은 자리 모자람뿐");
        return Rejected(StorageReject::BAG_FULL);
    }

    player->_inventory.Remove(index, count);
    _gameMonitor._storage._taken.Add(count);
    return StorageReject::COUNT;
}

#endif // USE_STORAGE
