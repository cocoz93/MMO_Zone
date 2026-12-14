// ==========================================================================
// StorageSystem — 창고 규칙 (USE_STORAGE · phase2-c3-storage-design.md)
//
// [책임]
//  - 열기: 열 수 있나(판정)만 — 목록은 부르는 쪽(CStorageHandler)이 가방의 창고 칸에서 만든다
//  - 맡기기: 맡길 수 있나(판정) → 창고에 넣기(전부 들어갈 때만) → 가방 칸에서 빼기
//  - 찾기: 찾을 수 있나(판정) → 가방에 넣기(TryAdd — 전부 들어갈 때만) → 창고 칸에서 빼기
//  - 그 과정에서 정한 것(연 횟수 · 맡긴 개수 · 찾은 개수 · 거절 사유)을 지표로 센다
//  - 보내기·저장은 하지 않는다 — 바뀐 칸은 가방이 스스로 표시해 두고, 부르는 쪽(CStorageHandler)이
//    FlushInventory(칸 패킷 + 틱 끝 저장 요청)·거절 패킷을 낸다(CShopSystem 과 같은 꼴)
//
// [「두 벌 · 사라짐」을 막는 자리] ⑴ 메모리 — 게임 로직이 스레드 하나라 한 요청의 판정·넣기·빼기가 안 끊기고,
//  넣기(TryAddStorage · TryAdd)는 「전부 아니면 아무것도」라 넣기가 된 뒤에만 뺀다 ⑵ DB — 창고 칸은 가방 배열의 칸이라
//  바뀐 두 칸이 같은 저장 묶음 = 트랜잭션 하나(Inventory.h [창고] — 여기서 새로 만드는 저장 길이 없다).
//
// [계층 경계]
//  CPlayer·CCharacter(말 걸기 칸)·CInventory·아이템 표·CGameMonitor 를 안다. 세션·패킷·CGameServer·존은 모른다.
//  NPC 를 「찾는」 것은 부르는 쪽(NpcLookup::FindAround)이다 — 여기는 찾은 캐릭터(없으면 nullptr)를 받아 판정만 한다.
//  거절 사유는 이 층의 어휘(StorageReject) — 와이어 StorageFail 로 바꾸는 건 CStorageHandler 다(ShopReject → ShopFail 과 같은 꼴).
//  서버는 「창고를 열었다」는 상태를 안 든다 — 맡기기·찾기도 요청마다 NPC 를 처음부터 다시 본다(상점과 같은 꼴).
// ==========================================================================
#pragma once

#include <cstdint>

#include "BuildConfig.h"   // USE_STORAGE — 안 읽으면 아래 #if 가 조용히 0 이 된다

#if USE_STORAGE

class CPlayer;
class CCharacter;
class CGameDataFiles;
class CGameMonitor;
struct ItemDef;

// 창고 거절 사유 — 와이어 StorageFail 과 같은 열(CStorageHandler 가 switch 로 옮긴다).
//   열거 순서가 곧 확인 순서다(설계 4절) — 겹치면 먼저 걸린 하나로 답한다. 통과 = COUNT.
//   NPC 셋(DEAD · NO_NPC · NOT_IN_REACH)은 상점(ShopReject)의 이름 · 순서를 따른다.
enum class StorageReject : uint8_t
{
    DEAD,           // 쓰러져 있다
    NO_NPC,         // 그 번호의 캐릭터를 주변에서 못 찾음 · 말 걸기 칸 없음(NPC 아님)
    NOT_IN_REACH,   // 그 NPC 의 손 닿는 범위(지금 자리 + 표의 반경) 밖
    NOT_STORAGE,    // 창고지기가 아닌 NPC(NPC 표 storage 0)
    BAD_SLOT,       // 맡기기 — 가방 칸이 아니다(범위 밖 · 착용 칸 · 창고 칸) · 빈 칸 / 찾기 — 창고 칸이 아니다 · 빈 칸
    ITEM_CHANGED,   // 맡기기 · 찾기 — 그 칸의 아이템이 요청의 itemId 와 다르다(화면이 옛것) — 와이어 StorageFail 에서는 맨 끝 값이다(끝에만 붙인다)
    IN_TRADE,       // 맡기기 — 거래창에 올린 칸(가방이 잠갔다)
    BAD_COUNT,      // 개수가 1..그 칸 개수 밖
    STORAGE_FULL,   // 맡기기 — 창고에 다 안 들어간다(아무것도 안 바뀐다 · 일부만 맡기기 없음)
    BAG_FULL,       // 찾기 — 가방 그 탭에 다 안 들어간다(아무것도 안 바뀐다 · 일부만 찾기 없음)
    COUNT
};

class CStorageSystem
{
public:
    // 표는 게임 서버가 든 것을 참조한다 — 기동 때 LoadGameDataFiles 가 채운 뒤에만 부른다.
    CStorageSystem(const CGameDataFiles& tables, CGameMonitor& gameMonitor);

    // 열기 — npc = 요청이 가리킨 캐릭터(부르는 쪽이 주변에서 찾았다 · 못 찾았으면 nullptr).
    //   확인 순서: DEAD → NO_NPC → NOT_IN_REACH → NOT_STORAGE. 통과면 COUNT(연 횟수를 센다) — 부르는 쪽이 목록 한 장을 보낸다.
    StorageReject Open(const CPlayer* player, const CCharacter* npc);

    // 맡기기 — slot = 가방 칸 번호(INV_TAB_RANGES). 창고 자리는 여기서 고른다(같은 아이템 덜 찬 창고 칸부터 · 없으면 빈 칸).
    //   itemId = 그 칸에 있다고 보는 아이템(확인에만 쓴다 — 찾기도 같다).
    //   확인 순서: (열기의 넷) → BAD_SLOT → ITEM_CHANGED → IN_TRADE → BAD_COUNT → STORAGE_FULL. 통과면 COUNT.
    //   성공 = 창고에 count 개 → 가방 칸에서 count 개 빼기(두 칸 표시). 부르는 쪽이 FlushInventory 로 내보낸다.
    //   거래 불가 아이템도 맡길 수 있다 — 내 창고라 남에게 안 간다(버리기와 다른 점 · 설계 4절).
    StorageReject Put(CPlayer* player, const CCharacter* npc, uint16_t slot, int32_t count, int32_t itemId);

    // 찾기 — slot = 창고 칸 번호(STORAGE_SLOT_FIRST~). 가방 자리는 넣기(TryAdd)가 고른다(줍기 · 사기와 같은 넣기).
    //   확인 순서: (열기의 넷) → BAD_SLOT → ITEM_CHANGED → BAD_COUNT → BAG_FULL. 통과면 COUNT.
    //   성공 = 가방에 count 개 → 창고 칸에서 count 개 빼기. 부르는 쪽이 FlushInventory 로 내보낸다.
    StorageReject Take(CPlayer* player, const CCharacter* npc, uint16_t slot, int32_t count, int32_t itemId);

private:
    // 열기·맡기기·찾기 공통 앞 넷(DEAD · NO_NPC · NOT_IN_REACH · NOT_STORAGE) — 통과면 COUNT
    StorageReject CheckNpc(const CPlayer* player, const CCharacter* npc) const;
    // 판정 — 위 순서대로 보고 먼저 걸린 하나. STORAGE_FULL · BAG_FULL 은 판정이 아니라 넣기의 결과라 Put · Take 가 본다(상점 BAG_FULL 과 같은 꼴)
    StorageReject CheckPut(const CPlayer* player, const CCharacter* npc, uint16_t slot, int32_t count, int32_t itemId,
                           int& outIndex, const ItemDef*& outDef) const;
    StorageReject CheckTake(const CPlayer* player, const CCharacter* npc, uint16_t slot, int32_t count, int32_t itemId,
                            int& outIndex, const ItemDef*& outDef) const;
    // 거절 세기 — 사유 칸 하나 올리고 그대로 돌려준다(「사유 칸 합 = 거절 수」 — 세는 곳은 이것 한 곳)
    StorageReject Rejected(StorageReject reject);

    const CGameDataFiles& _tables;
    CGameMonitor&         _gameMonitor;
};

#endif // USE_STORAGE
