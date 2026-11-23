#include "NpcLookup.h"

#include "MapManager.h"
#include "Zone.h"
#include "SectorManager.h"
#include "Player.h"
#include "NpcTable.h"        // MAX_RADIUS — NPC 를 찾는 섹터 범위

namespace NpcLookup
{
const CCharacter* FindAround(CMapManager& mapManager, const CPlayer* player, ActorId actorId)
{
    const CZone* zone = mapManager.GetZone(player->_zoneId);
    if (zone == nullptr)
        return nullptr;

    // 반경 상한만큼의 섹터만 참조로 훑는다(줍기 · 공격 대상 찾기와 같은 꼴 — 복사 0). 상한 밖의 같은 번호는 「주변에 없음」이다
    const CSectorManager& sectors = zone->GetSectorManager();
    const CCharacter* found = nullptr;
    sectors.ForEachSectorInRange(player->_x, player->_y, static_cast<float>(CNpcTable::MAX_RADIUS), [&](int32_t sx, int32_t sy)
    {
        if (found != nullptr)
            return;
        sectors.ForEachInSector(sx, sy, [&](const CCharacter* c)
        {
            if (found == nullptr && c->_actorId == actorId)
                found = c;
        });
    });
    return found;
}
}
