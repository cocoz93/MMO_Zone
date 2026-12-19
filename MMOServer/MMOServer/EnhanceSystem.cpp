#include "EnhanceSystem.h"

#if USE_ENHANCE

#include "Player.h"          // 생사 · 가방(칸 · 돈 · 잠금) · 자리
#include "Character.h"       // 말 걸기 칸(Talk) · NPC 의 지금 자리
#include "GameDataFiles.h"   // 강화 표 · 아이템 표 · NPC 줄(NpcDef)
#include "GameMonitor.h"     // 강화 지표 · 돈 나감
#include "StatSystem.h"      // 끼운 무기가 강화되면 스탯 다시 세우기
#include "Reach.h"           // 손 닿는 범위 식 — 포털 · 상점 · 창고와 같은 한 곳
#include <cassert>

CEnhanceSystem::CEnhanceSystem(const CGameDataFiles& tables, CGameMonitor& gameMonitor, CStatSystem& statSystem)
    : _tables(tables)
    , _gameMonitor(gameMonitor)
    , _statSystem(statSystem)
{
}

void CEnhanceSystem::CountRejected(EnhanceReject reject)
{
    assert(reject != EnhanceReject::COUNT && "통과를 거절로 세려 했다");
    _gameMonitor._enhance._rejected[static_cast<int>(reject)].Inc();
}

EnhanceReject CEnhanceSystem::Check(const CPlayer* player, const CCharacter* npc, uint16_t slot, int32_t itemId, uint8_t level,
                                    int& outIndex) const
{
    // ① NPC 넷 — 쓰러짐 · 있나 · 손이 닿나 · 대장장이인가(창고 CheckNpc 와 같은 차례)
    if (player->_health.IsDead())
        return EnhanceReject::DEAD;
    const NpcDef* talk = (npc != nullptr) ? npc->Talk() : nullptr;   // 사람 · 몬스터는 말 걸기 칸이 없다
    if (talk == nullptr)
        return EnhanceReject::NO_NPC;
    if (!Reach::InRadius(player->_x, player->_y, npc->_x, npc->_y, static_cast<float>(talk->radius)))
        return EnhanceReject::NOT_IN_REACH;
    if (!talk->enhance)
        return EnhanceReject::NOT_SMITH;

    // ② 칸 — 가방 칸 · 착용 칸만(창고 칸 번호는 FindInvSlot 이 몰라 저절로 여기) · 빈 칸
    const CInventory& inv = player->_inventory;
    InvTab tab;
    if (!FindInvSlot(slot, tab, outIndex) || inv.At(outIndex).itemId == 0)
        return EnhanceReject::BAD_SLOT;

    // ③ · ④ 화면이 본 것과 같은가 — 아이템 · 단계(두 번 누름은 여기서 돈 없이 끝난다)
    if (!inv.HoldsItem(outIndex, itemId))
        return EnhanceReject::ITEM_CHANGED;
    if (inv.At(outIndex).enhance != level)
        return EnhanceReject::LEVEL_CHANGED;

    // ⑤ 무기인가 — 가방 칸의 아이템은 표에 있다(불러오기가 표에 없는 번호를 거른다). 표에서 사라진 번호도 장비가 아닌 것으로.
    //   무기 칸 아이템만 강화된다(사용자 결정 12-17) — 보호구 · 장신구도 NOT_EQUIP(뜻을 「무기가 아니다」로 넓혔다 · 와이어 값 그대로)
    const ItemDef* def = _tables.Item().Find(inv.At(outIndex).itemId);
    if (def == nullptr || def->tab != InvTab::EQUIP || def->equipSlot != EquipSlot::WEAPON)
        return EnhanceReject::NOT_EQUIP;

    // ⑥ 거래창에 올린 칸 — 단계가 바뀌면 상대가 본 것과 받는 것이 달라진다
    if (inv.IsLocked(outIndex))
        return EnhanceReject::IN_TRADE;

    // ⑦ 최고 단계 — 표의 마지막(또는 그 위 · 표를 줄인 패치)
    const CEnhanceTable& table = _tables.Enhance();
    if (static_cast<int32_t>(level) >= table.MaxLevel())
        return EnhanceReject::MAX_LEVEL;

    // ⑧ 돈 — 거래창에 잠근 돈은 못 쓴다
    const EnhanceRow* row = table.Row(level + 1);
    assert(row != nullptr && "⑦ 이 level < MaxLevel 을 봤다");
    if (row == nullptr || row->cost > inv.SpendableMoney())
        return EnhanceReject::NOT_ENOUGH_MONEY;

    return EnhanceReject::COUNT;   // 통과
}

EnhanceOutcome CEnhanceSystem::Try(CPlayer* player, const CCharacter* npc, uint16_t slot, int32_t itemId, uint8_t level)
{
    EnhanceOutcome out;
    int index = -1;
    out.reject = Check(player, npc, slot, itemId, level, index);
    if (out.reject != EnhanceReject::COUNT)
    {
        CountRejected(out.reject);
        // 결과의 단계 — 칸 번호가 가방 · 착용 칸이고 찬 칸이면 그 칸 값, 아니면 0(와이어 결과 @7). NPC 거절도 칸을 본다(화면이 단계를 맞춰 그린다)
        InvTab tab;
        int at = -1;
        if (FindInvSlot(slot, tab, at) && player->_inventory.At(at).itemId != 0)
            out.level = player->_inventory.At(at).enhance;
        return out;
    }

    CInventory& inv = player->_inventory;
    const EnhanceRow& row = *_tables.Enhance().Row(level + 1);

    // ⑨ 돈 — 성공하든 실패하든 낸다
    inv.SpendMoney(row.cost);
    _gameMonitor._enhance._moneySpent.Add(row.cost);
    _gameMonitor._inventory._moneyOut[static_cast<int>(MoneySink::ENHANCE)].Add(row.cost);   // 돈 나간 길 — 「넣은 돈 − 뺀 돈 = 가진 돈」 대조(GameMonitor.h MoneySink)

    // ⑩ 굴림 — 0..99 중 successPct 미만이면 성공(0% = 늘 실패 · 100% = 늘 성공)
    std::uniform_int_distribution<int> roll(0, 99);
    out.success = roll(_rng) < row.successPct;

    // ⑪ 성공이면 단계 +1 — 칸 패킷 · 저장은 가방 표시로(FlushInventory). 끼운 무기면 공격력이 바뀐다 — 알림은 틱 끝 S2C_MY_STATS(CStatSync)
    if (out.success)
    {
        inv.SetEnhance(index, static_cast<uint8_t>(level + 1));
        if (IsWornIndex(index))
            _statSystem.RecalcStats(player, false);
    }
    out.level = inv.At(index).enhance;

    // ⑫ 시도 — 목표 단계(level+1) · 결과마다(「success + fail = 돈을 낸 요청 수」)
    _gameMonitor._enhance._tried[level + 1][out.success ? 0 : 1].Inc();
    return out;
}

#endif // USE_ENHANCE
