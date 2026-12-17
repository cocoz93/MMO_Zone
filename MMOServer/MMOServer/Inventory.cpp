#include "Inventory.h"

#if USE_INVENTORY

#include <algorithm>
#include <cassert>

#include "ItemTable.h"   // ItemDef · CItemTable(정리 — 아이템마다 쌓임 한도)

namespace
{
    constexpr unsigned TAB_COUNT = static_cast<unsigned>(InvTab::COUNT);

    // 탭의 배열 시작 색인 — 앞 탭들의 칸 수 합. 표에서 그때그때 센다(탭 셋이라 싸다).
    int TabBaseIndex(InvTab tab)
    {
        int base = 0;
        for (unsigned i = 0; i < static_cast<unsigned>(tab); ++i)
            base += INV_TAB_RANGES[i].slotCount;
        return base;
    }

    // 배열 색인 → 그 칸에 드는 아이템의 탭. 착용 칸은 EQUIP — FindInvSlot 과 같은 약속(헤더 주석)
    InvTab TabOfIndex(int index)
    {
        if (IsWornIndex(index))
            return InvTab::EQUIP;
        int end = 0;
        for (unsigned i = 0; i < TAB_COUNT; ++i)
        {
            end += INV_TAB_RANGES[i].slotCount;
            if (index < end)
                return static_cast<InvTab>(i);
        }
        assert(false && "가방 색인이 칸 수를 넘었다");
        return InvTab::COUNT;
    }
}

const char* InvAddResultName(InvAddResult r)
{
    // 값마다 한 줄 — 새 사유를 넣고 여기를 빠뜨리면 아래 단언이 막는다(라벨 없는 카운터가 안 생기게).
    static_assert(static_cast<int>(InvAddResult::COUNT) == 5, "InvAddResult 를 늘렸으면 이름도 붙일 것");
    switch (r)
    {
    case InvAddResult::OK:           return "ok";
    case InvAddResult::TAB_FULL:     return "tab_full";
    case InvAddResult::UNKNOWN_ITEM: return "unknown_item";
    case InvAddResult::BAD_COUNT:    return "bad_count";
    case InvAddResult::MONEY_FULL:   return "money_full";
    case InvAddResult::COUNT:        break;
    }
    return "?";
}

bool FindInvSlot(uint16_t slot, InvTab& outTab, int& outIndex)
{
    int base = 0;
    for (unsigned i = 0; i < TAB_COUNT; ++i)
    {
        const InvTabRange& r = INV_TAB_RANGES[i];
        if (slot >= r.firstSlot && slot < r.firstSlot + r.slotCount)
        {
            outTab   = static_cast<InvTab>(i);
            outIndex = base + (slot - r.firstSlot);
            return true;
        }
        base += r.slotCount;
    }

    // 착용 칸 — 탭은 "그 칸에 드는 아이템의 탭" 인 EQUIP(헤더 주석 참조)
    if (slot >= EQUIP_SLOT_FIRST && slot < EQUIP_SLOT_FIRST + INVENTORY_WORN_SLOTS)
    {
        outTab   = InvTab::EQUIP;
        outIndex = WORN_BASE_INDEX + (slot - EQUIP_SLOT_FIRST);
        return true;
    }
    return false;
}

#if USE_STORAGE
bool FindStorageSlot(uint16_t slot, int& outIndex)
{
    if (slot < STORAGE_SLOT_FIRST || slot >= STORAGE_SLOT_FIRST + STORAGE_SLOTS)
        return false;
    outIndex = STORAGE_BASE_INDEX + (slot - STORAGE_SLOT_FIRST);
    return true;
}
#endif

uint16_t CInventory::SlotNumberOf(int index)
{
    assert(index >= 0 && index < INVENTORY_ARRAY_SLOTS);
    if (IsWornIndex(index))
        return static_cast<uint16_t>(EQUIP_SLOT_FIRST + (index - WORN_BASE_INDEX));
#if USE_STORAGE
    if (IsStorageIndex(index))
        return static_cast<uint16_t>(STORAGE_SLOT_FIRST + (index - STORAGE_BASE_INDEX));
#endif

    int base = 0;
    for (unsigned i = 0; i < TAB_COUNT; ++i)
    {
        const InvTabRange& r = INV_TAB_RANGES[i];
        if (index < base + r.slotCount)
            return static_cast<uint16_t>(r.firstSlot + (index - base));
        base += r.slotCount;
    }
    return 0;   // 닿지 않는다 — 가방 색인이 가방 칸 수 미만이면 위에서 반드시 걸린다
}

int CInventory::CountNonEmpty() const
{
    // 가방 + 착용 칸만 — 입장 목록(SelfNotifier MakeInventory)이 같은 구간을 돌며 싣는다. 창고 칸까지 세면 개수와 실은 칸이 어긋난다
    int n = 0;
    for (int i = 0; i < INVENTORY_ALL_SLOTS; ++i)
    {
        if (_slots[i].itemId != 0)
            ++n;
    }
    return n;
}

InvAddResult CInventory::TryAdd(const ItemDef& def, int32_t count, uint8_t enhance)
{
    if (count < 1)
        return InvAddResult::BAD_COUNT;

    // 담는 자리 — 돈이면 칸 구간을 안 쓴다(돈 줄의 탭은 개수 표시라 아래 구간 계산에 넣으면 배열 밖이다 · 헤더 [돈])
    switch (def.store)
    {
    case ItemStore::MONEY:
        assert(enhance == 0 && "돈에는 단계가 없다");
        return TryAddMoney(count) ? InvAddResult::OK : InvAddResult::MONEY_FULL;
    case ItemStore::SLOT:
        break;
    }

    assert(def.maxStack >= 1);   // 표 로드가 막는다(ItemTable.cpp ⑷)
    const int begin = TabBaseIndex(def.tab);
    const int end   = begin + INV_TAB_RANGES[static_cast<unsigned>(def.tab)].slotCount;
    return FillRange(begin, end, def, count, enhance) ? InvAddResult::OK : InvAddResult::TAB_FULL;
}

#if USE_STORAGE
bool CInventory::TryAddStorage(const ItemDef& def, int32_t count, uint8_t enhance)
{
    assert(count >= 1 && def.store == ItemStore::SLOT && def.maxStack >= 1 && "개수 · 돈 줄은 부르는 쪽(창고 규칙)이 걸렀다");
    return FillRange(STORAGE_BASE_INDEX, INVENTORY_ARRAY_SLOTS, def, count, enhance);
}
#endif

bool CInventory::EnhanceFits(const ItemDef& def, int32_t enhance)
{
    if (enhance < 0 || enhance > ENHANCE_LEVEL_CAP)
        return false;
    return enhance == 0 || (def.store == ItemStore::SLOT && def.tab == InvTab::EQUIP && def.maxStack == 1);
}

bool CInventory::FillRange(int begin, int end, const ItemDef& def, int32_t count, uint8_t enhance)
{
    // 단계가 붙은 넣기는 장비 한 개뿐이다 — 쌓이는 칸에 단계가 붙으면 ⑵ 가 단계가 다른 칸에 부어 단계가 섞인다(헤더 TryAdd)
    assert((enhance == 0 || (def.maxStack == 1 && count == 1)) && "단계는 장비 한 개에만");

    // ⑴ 먼저 다 들어가는지만 본다 — 여기서는 한 칸도 안 바꾼다(전부 들어갈 때만 넣는다)
    int64_t room = 0;
    for (int i = begin; i < end; ++i)
    {
        const Item& s = _slots[i];
        if (IsLocked(i))
            continue;                          // 거래창에 올린 칸 — 안 쌓는다(헤더 [거래 잠금])
        if (s.itemId == def.itemId)
            room += def.maxStack - s.count;   // 같은 아이템이 든 칸의 남은 자리
        else if (s.itemId == 0)
            room += def.maxStack;              // 빈 칸 하나에 한도만큼
    }
    if (room < count)
        return false;

    // ⑵ 덜 찬 칸부터(칸 번호 순) 채운다
    int32_t left = count;
    for (int i = begin; i < end && left > 0; ++i)
    {
        Item& s = _slots[i];
        if (s.itemId != def.itemId || s.count >= def.maxStack || IsLocked(i))
            continue;
        const int32_t put = (def.maxStack - s.count < left) ? def.maxStack - s.count : left;
        s.count += put;
        left    -= put;
        MarkChanged(i);
    }

    // ⑶ 남으면 빈 칸(칸 번호 순)에 새로 놓는다
    for (int i = begin; i < end && left > 0; ++i)
    {
        Item& s = _slots[i];
        if (s.itemId != 0)
            continue;
        const int32_t put = (def.maxStack < left) ? def.maxStack : left;
        s.itemId  = def.itemId;
        s.count   = put;
        s.enhance = enhance;   // 빈 칸은 Remove 가 Item{} 로 비워 0 이다 — 새로 놓는 칸의 단계는 넘겨받은 값(창고 · 거래가 옮겨 온 단계)
        left     -= put;
        MarkChanged(i);
    }

    assert(left == 0);   // ⑴ 에서 자리를 셌으므로 반드시 다 들어간다
    return true;
}

void CInventory::Remove(int index, int32_t count)
{
    assert(index >= 0 && index < INVENTORY_ARRAY_SLOTS);   // 창고 칸도 — 찾기(CStorageSystem::Take)가 창고 칸에서 뺀다
    Item& s = _slots[index];
    assert(s.itemId != 0 && count >= 1 && count <= s.count);   // 부르는 쪽(물약 쓰기 · 팔기)이 빈 칸 · 개수를 이미 거절했다
    assert(!IsLocked(index) && "거래창에 올린 칸 — 부르는 쪽이 IN_TRADE 로 거절했다");
    s.count -= count;
    if (s.count <= 0)
        s = Item{};   // 남은 게 없다 — 칸을 비운다(단계까지 — 묵은 단계가 빈 칸에 남아 다음에 놓이는 아이템에 붙지 않게). 칸 패킷은 itemId 0 으로 나간다
    MarkChanged(index);
}

void CInventory::SetEnhance(int index, uint8_t level)
{
    assert(index >= 0 && index < INVENTORY_ALL_SLOTS && "가방 · 착용 칸만 — 창고 칸은 강화 요청이 못 가리킨다(FindInvSlot)");
    Item& s = _slots[index];
    assert(s.itemId != 0 && s.count == 1 && level <= ENHANCE_LEVEL_CAP && "찬 장비 칸만 — 부르는 쪽(CEnhanceSystem)이 봤다");
    assert(!IsLocked(index) && "거래창에 올린 칸 — 부르는 쪽이 IN_TRADE 로 거절했다");
    s.enhance = level;
    MarkChanged(index);
}

bool CInventory::TryAddMoney(int64_t amount)
{
    assert(amount >= 1);
    if (amount > MONEY_MAX - _money)   // _money + amount > MONEY_MAX 를 넘침 없이
        return false;
    _money += amount;
    _moneyChanged = true;
    return true;
}

void CInventory::SpendMoney(int64_t amount)
{
    assert(amount >= 1 && amount <= SpendableMoney());   // 판정(CShopSystem)이 이미 봤다 — 거래창에 잠근 돈은 못 쓴다
    _money -= amount;
    _moneyChanged = true;
}

void CInventory::LoadMoney(int64_t money)
{
    assert(money >= 0 && money <= MONEY_MAX);   // 저장소가 범위를 봤다(망가진 값은 안 넣는다)
    _money = money;
}

void CInventory::SwapSlots(int a, int b)
{
    assert(a >= 0 && a < INVENTORY_ALL_SLOTS && b >= 0 && b < INVENTORY_ALL_SLOTS && a != b);
    assert(!IsLocked(a) && !IsLocked(b) && "거래창에 올린 칸 — 부르는 쪽이 IN_TRADE 로 거절했다");
    const Item t = _slots[a];
    _slots[a] = _slots[b];
    _slots[b] = t;
    MarkChanged(a);
    MarkChanged(b);
}

void CInventory::LockSlot(int index)
{
    assert(index >= 0 && index < INVENTORY_ALL_SLOTS && !IsWornIndex(index));
    assert(_slots[index].itemId != 0 && !IsLocked(index) && "빈 칸 · 이미 올린 칸은 판정(CTradeSystem)이 거절했다");
    _locked.set(static_cast<size_t>(index));
}

void CInventory::LockMoney(int64_t amount)
{
    assert(amount >= 1 && amount <= SpendableMoney() && "판정(CTradeSystem)이 봤다");
    _lockedMoney += amount;
}

void CInventory::UnlockAll()
{
    _locked.reset();
    _lockedMoney = 0;
}

int CInventory::FirstEmptyInTab(InvTab tab) const
{
    const int begin = TabBaseIndex(tab);
    const int end   = begin + INV_TAB_RANGES[static_cast<unsigned>(tab)].slotCount;
    for (int i = begin; i < end; ++i)
    {
        if (_slots[i].itemId == 0)
            return i;
    }
    return -1;
}

int CInventory::SortTab(InvTab tab, const CItemTable& items)
{
    const int begin = TabBaseIndex(tab);
    const int end   = begin + INV_TAB_RANGES[static_cast<unsigned>(tab)].slotCount;

    // ⑴ 안 잠긴 칸의 색인을 앞에서부터 모으고, 그중 찬 칸은 복사본에 담는다 — 가방은 ⑷ 까지 안 건드린다
    int  places[INVENTORY_TOTAL_SLOTS];
    Item kept[INVENTORY_TOTAL_SLOTS];
    int  placeCount = 0;
    int  keptCount  = 0;
    for (int i = begin; i < end; ++i)
    {
        if (IsLocked(i))
            continue;                          // 거래창에 올린 칸 — 자리도 개수도 그대로 둔다(헤더 [거래 잠금])
        places[placeCount++] = i;
        if (_slots[i].itemId != 0)
            kept[keptCount++] = _slots[i];
    }

    // ⑵ 앞 칸부터, 같은 아이템의 뒤 칸 개수를 한도까지 옮겨 붓는다
    int64_t before = 0;
    for (int i = 0; i < keptCount; ++i)
        before += kept[i].count;
    for (int i = 0; i < keptCount; ++i)
    {
        const ItemDef* def = items.Find(kept[i].itemId);
        if (def == nullptr)
            continue;                          // 표에 없는 번호 — 한도를 모르니 안 합친다(불러오기가 걸러 평소에는 없다)
        for (int j = i + 1; j < keptCount && kept[i].count < def->maxStack; ++j)
        {
            if (kept[j].itemId != kept[i].itemId)
                continue;
            // 단계가 붙은 칸은 합치지 않는다 — 단계는 쌓임 1 인 장비에만 붙어(EnhanceFits) 여기 닿지 않는다(한도 1 이면 위 조건이 이미 멈춘다)
            assert(kept[i].enhance == 0 && kept[j].enhance == 0 && "단계가 붙은 칸을 합치려 했다");
            if (kept[i].enhance != 0 || kept[j].enhance != 0)
                continue;
            const int32_t move = (std::min)(def->maxStack - kept[i].count, kept[j].count);   // 괄호 — 윈도 헤더의 min 매크로를 피한다
            kept[i].count += move;
            kept[j].count -= move;
        }
    }
    keptCount = static_cast<int>(std::remove_if(kept, kept + keptCount, [](const Item& it) { return it.count <= 0; }) - kept);

    // ⑶ 아이템 번호 오름차순 · 같은 아이템은 많이 든 칸이 먼저 · 그다음 강화 높은 칸이 먼저. Item 째로 옮긴다 — 단계가 같이 따라간다(Item.h [강화])
    std::stable_sort(kept, kept + keptCount, [](const Item& a, const Item& b)
    {
        if (a.itemId != b.itemId)
            return a.itemId < b.itemId;
        if (a.count != b.count)
            return a.count > b.count;
        return a.enhance > b.enhance;
    });

    // ⑷ 안 잠긴 칸에 앞부터 쓴다 — 남은 칸은 빈 칸. 값이 그대로인 칸은 안 건드린다(칸 패킷 · 저장이 안 나간다)
    assert(keptCount <= placeCount);
    int     changed = 0;
    int64_t after   = 0;
    for (int i = 0; i < placeCount; ++i)
    {
        const Item next = (i < keptCount) ? kept[i] : Item{};
        after += next.count;
        Item& s = _slots[places[i]];
        // 셋 다 같을 때만 건너뛴다 — 단계를 빼면 [단검+3 → 단검+0] 자리를 같은 값으로 보고 건너뛰어 +3 이 두 칸에 남는다(헤더 SortTab)
        if (s.itemId == next.itemId && s.count == next.count && s.enhance == next.enhance)
            continue;
        s = next;
        MarkChanged(places[i]);
        ++changed;
    }
    assert(before == after && "정리 앞뒤 개수 합이 다르다 — 아이템이 사라지거나 늘었다");
    (void)before; (void)after;
    return changed;
}

InvLoadResult CInventory::LoadSlot(int index, const ItemDef& def, int32_t count, uint8_t enhance)
{
    assert(index >= 0 && index < INVENTORY_ARRAY_SLOTS);
    assert(EnhanceFits(def, enhance) && "단계는 부르는 쪽(LoadInventoryRows)이 봤다 — 안 맞으면 0 으로 넘긴다");
#if USE_STORAGE
    const bool storage = IsStorageIndex(index);
#else
    const bool storage = false;
#endif
    // 창고 칸은 탭을 안 본다 — 돈 줄만 거른다(헤더 [창고]). TabOfIndex 는 창고 색인을 모른다(가방 · 착용 칸의 탭만)
    if (storage ? def.store != ItemStore::SLOT : def.tab != TabOfIndex(index))
        return InvLoadResult::WRONG_TAB;   // 무기 칸에 물약·재료가 든 줄도 여기서 걸린다
    // 착용 칸은 부위까지 — 탭이 맞아도(장비) 머리 칸에 신발이 든 줄은 못 들인다. 패치로 아이템 부위를 바꾼 줄도 여기서 걸린다(12-17)
    if (IsWornIndex(index) && def.equipSlot != static_cast<EquipSlot>(index - WORN_BASE_INDEX))
        return InvLoadResult::WRONG_PART;
    if (count <= 0 || count > def.maxStack)
        return InvLoadResult::BAD_COUNT;

    _slots[index].itemId  = def.itemId;
    _slots[index].count   = count;
    _slots[index].enhance = enhance;
    // 바뀐 칸 표시를 안 켠다 — DB 에서 온 값 그대로라 다시 쓸 일도, 클라에 칸 패킷을 보낼 일도 없다
    //   (입장 때 전체 목록 한 장이 간다).
    return InvLoadResult::OK;
}

#endif // USE_INVENTORY
