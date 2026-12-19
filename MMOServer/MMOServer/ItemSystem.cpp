#include "ItemSystem.h"

#if USE_INVENTORY

#include "Player.h"          // 생사·체력·대기시간 필드 · 가방
#include "GameDataFiles.h"   // 아이템 표
#include "GameMonitor.h"     // 쓰기·장착 지표
#include "StatSystem.h"      // 장착 뒤 공격력 다시 세우기

CItemSystem::CItemSystem(const CGameDataFiles& tables, CGameMonitor& gameMonitor, CStatSystem& statSystem)
    : _tables(tables)
    , _gameMonitor(gameMonitor)
    , _statSystem(statSystem)
{
}

// ==========================================================================
// 아이템 쓰기 (지금은 물약만)
// ==========================================================================
UseItemReject CItemSystem::CheckUseItem(const CPlayer* player, uint16_t slot, int32_t itemId, uint64_t frame, int& outIndex, const ItemDef*& outDef) const
{
    // UseItemReject 의 순서 그대로 본다 — 여럿이 겹치면 먼저 걸린 하나로 답한다(열거 순서가 곧 확인 순서).
    InvTab tab;
    if (!FindInvSlot(slot, tab, outIndex))
        return UseItemReject::BAD_SLOT;

    const Item& s = player->_inventory.At(outIndex);
    if (s.itemId == 0)
        return UseItemReject::EMPTY;

    if (!player->_inventory.HoldsItem(outIndex, itemId))
        return UseItemReject::ITEM_CHANGED;   // 화면이 옛것 — 정리 등으로 다른 아이템이 들어온 칸

    if (player->_inventory.IsLocked(outIndex))
        return UseItemReject::IN_TRADE;   // 거래창에 올린 물약 — 마시면 올린 개수가 바뀐다

    // 표에서 사라진 번호(패치로 지운 아이템)도 여기서 "못 쓴다"로 떨어진다.
    //   「이 빌드에서 쓸 수 있나」는 표 쪽 한 곳(ItemDef::IsUsable)에 묻는다 — 스킬을 끈 빌드의 마력 물약도 여기서 떨어진다.
    //   표 읽기는 다른 물음(HasEffect — 효과 칸이 있나)을 묻는다(ItemTable.h 의 IsUsable 주석).
    outDef = _tables.Item().Find(s.itemId);
    if (outDef == nullptr || !outDef->IsUsable())
        return UseItemReject::NOT_USABLE;

    if (player->_health.IsDead())
        return UseItemReject::DEAD;

    if (frame < player->_itemUseReadyFrame)
        return UseItemReject::COOLDOWN;

    // 가득이면 안 줄인다 — 물약만 날리게 두지 않는다. 가득 판정은 그 물약이 채우는 쪽만 본다(한 물약 한 효과 — 표 읽기가 막는다).
    //   예전엔 종류를 안 보고 체력만 봐서, 만피일 때 마력 물약까지 FULL_HP 로 막혔을 자리다(10-10 플랜).
    if (outDef->healHp > 0 && player->_health.Hp() >= player->_health.MaxHp())
        return UseItemReject::FULL_HP;
#if USE_SKILL
    if (outDef->healMp > 0 && player->_attack.Mp() >= player->_attack.MaxMp())
        return UseItemReject::FULL_MP;
#endif

    return UseItemReject::COUNT;   // 통과
}

UseItemReject CItemSystem::UseItem(CPlayer* player, uint16_t slot, int32_t itemId, uint64_t frame, const ItemDef*& outUsed)
{
    outUsed = nullptr;
    int index = -1;
    const ItemDef* def = nullptr;
    const UseItemReject reject = CheckUseItem(player, slot, itemId, frame, index, def);
    if (reject != UseItemReject::COUNT)
    {
        _gameMonitor._inventory._useRejected[static_cast<int>(reject)].Inc();
        return reject;
    }

    // ── 성공 — 물약이 채우는 쪽을 채우고(최대치에서 멈춘다) 한 개 줄이고 대기시간을 건다 ──
    //   std::min 은 윈도 헤더의 min 매크로에 먹힌다
    if (def->healHp > 0)
    {
#ifdef MMO_TEST_ROLL_PATCH
        player->_health.Heal(def->healHp + 25);   // 순차 배포 호환 시험 실행본에만 적용
#else
        player->_health.Heal(def->healHp);   // 최대 넘으면 최대 — 규칙은 체력 컴포넌트
#endif
    }
#if USE_SKILL
    if (def->healMp > 0)   // 스킬을 끈 빌드에선 여기 안 온다 — IsUsable 이 NOT_USABLE 로 막는다
    {
        player->_attack.GainMp(def->healMp);   // 최대 넘으면 최대 — 규칙은 공격 컴포넌트
    }
#endif
    player->_inventory.Remove(index, 1);
    player->_itemUseReadyFrame = frame + ITEM_USE_COOLDOWN_FRAMES;   // 성공했을 때만 — 거절은 대기시간을 안 건다
    _gameMonitor._inventory._itemsUsed.Inc();
    outUsed = def;
    return UseItemReject::COUNT;
}

// ==========================================================================
// 정리 — 순서와 합치기는 가방의 규칙이다(CInventory::SortTab). 여기는 세 탭을 시키고 센다
// ==========================================================================
int CItemSystem::SortBag(CPlayer* player)
{
    int changed = 0;
    for (int tab = 0; tab < static_cast<int>(InvTab::COUNT); ++tab)
        changed += player->_inventory.SortTab(static_cast<InvTab>(tab), _tables.Item());
    _gameMonitor._inventory._sorts.Inc();
    _gameMonitor._inventory._sortSlotsChanged.Add(changed);
    return changed;
}

#if USE_EQUIP
// ==========================================================================
// 장착 — 끼우기·빼기는 "칸 둘 맞바꾸기" 하나다(CInventory::SwapSlots).
//   저장은 가방 길 그대로(부르는 쪽의 FlushInventory → 그 틱 끝 묶음). 두 칸은 한 묶음 = 트랜잭션 하나라 함께 써지거나
//   함께 안 써진다 — 사이에 서버가 죽어도 무기를 잃거나 복제하지 않는다(저장 플랜 C — 예전엔 칸마다 문장 하나라 틈이 있었다).
// ==========================================================================
EquipReject CItemSystem::CheckEquip(const CPlayer* player, uint16_t slot, int32_t itemId, bool unequip, uint64_t frame, int& outFrom, int& outTo) const
{
    // EquipReject 의 순서 그대로 본다 — 여럿이 겹치면 먼저 걸린 하나로 답한다(열거 순서가 곧 확인 순서).
    const CInventory& inv = player->_inventory;

    // BAD_SLOT — 끼우기는 "가방 칸", 빼기는 "착용 칸" 이어야 한다
    InvTab tab;
    if (!FindInvSlot(slot, tab, outFrom) || IsWornIndex(outFrom) != unequip)
        return EquipReject::BAD_SLOT;

    // EMPTY
    const Item& s = inv.At(outFrom);
    if (s.itemId == 0)
        return EquipReject::EMPTY;

    // ITEM_CHANGED — 끼우기만. 빼기 요청에는 번호가 없다(착용 칸은 하나뿐 · 정리가 안 건드린다)
    if (!unequip && !inv.HoldsItem(outFrom, itemId))
        return EquipReject::ITEM_CHANGED;

    // IN_TRADE — 거래창에 올린 칸. 빼기의 착용 칸은 올릴 수 없어(CTradeSystem) 늘 안 잠겨 있고, 맞바꿀 상대(빈 칸)도 빈 칸이라 안 잠겨 있다
    if (inv.IsLocked(outFrom))
        return EquipReject::IN_TRADE;

    // NOT_EQUIPPABLE — 끼우기만. 물약 칸을 보내도 여기서 걸린다(가방 칸이면 탭을 안 가린다 — 선언 주석)
    //   표에서 사라진 번호도 여기로 떨어진다. 착용 칸의 것은 불러오기가 이미 그 부위 장비만 들였다.
    const ItemDef* def = nullptr;
    if (!unequip)
    {
        def = _tables.Item().Find(s.itemId);
        if (def == nullptr || def->tab != InvTab::EQUIP)
            return EquipReject::NOT_EQUIPPABLE;

        // WRONG_JOB — 0 = 공용. 직업을 아직 안 고른 사람(_job 0)은 직업 전용 장비를 못 끼운다(설계 3절 5)
        if (def->job != 0 && def->job != player->_job)
            return EquipReject::WRONG_JOB;

        // LEVEL_TOO_LOW — 끼울 때만 본다(레벨은 안 내려간다 · 예외인 운영자 /level 도 벗기지 않는다)
        if (player->_level < def->reqLevel)
            return EquipReject::LEVEL_TOO_LOW;
    }

    if (player->_health.IsDead())
        return EquipReject::DEAD;

    if (frame < player->_equipReadyFrame)
        return EquipReject::COOLDOWN;

    // 맞바꿀 상대 — 끼우기는 그 아이템 부위의 착용 칸(비었든 찼든 · 찼으면 맞바꾼다), 빼기는 장비 탭의 첫 빈 칸
    if (!unequip)
    {
        outTo = WornIndexOf(def->equipSlot);   // 장비 줄의 부위는 표 읽기가 다섯 중 하나로 못박았다(ItemTable.cpp ⑻-4)
        return EquipReject::COUNT;
    }
    outTo = inv.FirstEmptyInTab(InvTab::EQUIP);
    if (outTo < 0)
        return EquipReject::TAB_FULL;   // 아무것도 안 바꾼다 — 무기는 그대로 끼워져 있다
    return EquipReject::COUNT;
}

EquipReject CItemSystem::Equip(CPlayer* player, uint16_t slot, int32_t itemId, bool unequip, uint64_t frame)
{
    int from = -1, to = -1;
    const EquipReject reject = CheckEquip(player, slot, itemId, unequip, frame, from, to);
    if (reject != EquipReject::COUNT)
    {
        _gameMonitor._equip._rejected[static_cast<int>(reject)].Inc();
        return reject;
    }

    // ── 성공 — 칸 둘을 맞바꾸고 대기시간을 건다(성공했을 때만 — 거절은 안 건다) ──
    player->_inventory.SwapSlots(from, to);
    player->_equipReadyFrame = frame + EQUIP_COOLDOWN_FRAMES;
    if (unequip) _gameMonitor._equip._unequipped.Inc();
    else         _gameMonitor._equip._equipped.Inc();
    // 부위별 — 끼우기는 들어간 칸(to), 빼기는 비운 칸(from). 둘 다 착용 칸이라 부위 = 색인 − WORN_BASE_INDEX
    _gameMonitor._equip._byPart[unequip ? 1 : 0][(unequip ? from : to) - WORN_BASE_INDEX].Inc();

    // 장비가 바뀌었으니 능력치를 다시 세운다 — 체력·마력은 그대로다(refill=false — 최대치만 맞춘다. 최대 체력 장비를 끼워도 채우지 않는다).
    //   ★ 여기서 세우는 이유 — 「끼우면 공격력이 다시 선다」는 장착 규칙이라, 다른 길이 장착을 불러도 빠뜨릴 수 없게.
    //     보내지는 않으므로 와이어 순서(칸 패킷 → S2C_MY_STATS)는 부르는 쪽이 그대로 지킨다.
    _statSystem.RecalcStats(player, false);
    return EquipReject::COUNT;
}
#endif // USE_EQUIP

#if USE_DROP
// ==========================================================================
// 버리기 — 가방 칸에서 빼기까지. 땅에 놓기는 부르는 쪽(존을 아는 CItemHandler)이 한다.
// ==========================================================================
DiscardReject CItemSystem::CheckDiscard(const CPlayer* player, uint16_t slot, int32_t count, int32_t itemId, int& outIndex) const
{
    // DiscardReject 의 순서 그대로 본다 — 여럿이 겹치면 먼저 걸린 하나로 답한다.
    if (player->_health.IsDead())
        return DiscardReject::DEAD;

    // 칸 — 범위 밖 · 착용 칸 · 빈 칸. 착용 칸 번호(900~)도 FindInvSlot 이 색인으로 바꿔 주므로 따로 거른다
    InvTab tab;
    if (!FindInvSlot(slot, tab, outIndex) || IsWornIndex(outIndex))
        return DiscardReject::BAD_SLOT;
    const Item& s = player->_inventory.At(outIndex);
    if (s.itemId == 0)
        return DiscardReject::BAD_SLOT;

    if (!player->_inventory.HoldsItem(outIndex, itemId))
        return DiscardReject::ITEM_CHANGED;   // 화면이 옛것 — 버리려던 것이 아니다

    if (player->_inventory.IsLocked(outIndex))
        return DiscardReject::IN_TRADE;

    // 거래 불가면 땅에 못 놓는다 — 남이 주우면 거래를 우회한 것이 된다. 표에서 사라진 번호도 여기로 떨어진다
    const ItemDef* def = _tables.Item().Find(s.itemId);
    if (def == nullptr || !def->tradable)
        return DiscardReject::NOT_DROPPABLE;

    // 강화된 장비는 못 버린다 — 땅 아이템(S2C_GROUND_ITEM_CREATE · 줍기의 TryAdd)에 단계 자리가 없어 줍는 사람이 +0 을 받는다
    if (s.enhance > 0)
        return DiscardReject::ENHANCED;

    if (count < 1 || count > s.count)
        return DiscardReject::BAD_COUNT;

    return DiscardReject::COUNT;   // 통과
}

DiscardReject CItemSystem::Discard(CPlayer* player, uint16_t slot, int32_t count, int32_t itemId, Item& outItem)
{
    int index = -1;
    const DiscardReject reject = CheckDiscard(player, slot, count, itemId, index);
    if (reject != DiscardReject::COUNT)
    {
        _gameMonitor._inventory._discardRejected[static_cast<int>(reject)].Inc();
        return reject;
    }

    outItem.itemId = player->_inventory.At(index).itemId;   // 빼기 전에 읽는다 — 다 빼면 칸이 비어 번호가 0 이 된다
    outItem.count  = count;
    player->_inventory.Remove(index, count);
    _gameMonitor._inventory._itemsDiscarded.Add(count);
    return DiscardReject::COUNT;
}
#endif // USE_DROP

#endif // USE_INVENTORY
