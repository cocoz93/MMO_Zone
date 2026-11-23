// ==========================================================================
// NpcLookup — 요청이 가리킨 액터를 그 사람 주변에서 찾기 (상점 · 퀘스트가 같이 쓴다)
//
// [책임]
//  액터 번호 → 그 사람의 존에서 NPC 반경 상한(CNpcTable::MAX_RADIUS) 안 섹터만 훑어 찾은 캐릭터. 못 찾으면 nullptr.
//  세 목록(사람 · 맞을 수 있는 것 · 그 밖)을 다 본다 — 싸우는 NPC 가 생겨도 같은 찾기다.
//
// [경계]
//  NPC 인지 · 손이 닿는지는 판정 쪽(말 걸기 칸 · Reach::InRadius)이 가른다 — 여기는 「주변에 그 번호가 있나」만.
//  CShopHandler 안에 있던 것을 퀘스트(CQuestHandler)가 같이 쓰게 꺼냈다(11-23 퀘스트 조각 6 — 몸은 그대로).
// ==========================================================================
#pragma once

#include <Identity/GameIds.h>

class CPlayer;
class CCharacter;
class CMapManager;

namespace NpcLookup
{
    const CCharacter* FindAround(CMapManager& mapManager, const CPlayer* player, ActorId actorId);
}
