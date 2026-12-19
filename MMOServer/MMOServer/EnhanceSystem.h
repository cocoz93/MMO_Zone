// ==========================================================================
// EnhanceSystem — 장비 강화 규칙 (USE_ENHANCE · 12-16 장비 강화 설계)
//
// [책임]
//  - 강화할 수 있나(판정 — 아래 EnhanceReject 순서) → 비용 내기 → 확률 굴리기 → 성공이면 그 칸 단계 +1
//  - 끼운 무기가 강화됐으면 스탯을 다시 세운다(CStatSystem::RecalcStats — 알림은 틱 끝 CStatSync)
//  - 그 과정에서 정한 것(단계 · 결과마다 시도 · 쓴 돈 · 거절 사유)을 지표로 센다
//  - 보내기 · 저장은 하지 않는다 — 바뀐 칸 · 돈은 가방이 스스로 표시해 두고, 부르는 쪽(CEnhanceHandler)이
//    FlushInventory(칸 패킷 + S2C_MONEY + 틱 끝 저장 요청) · 결과 패킷을 낸다(CStorageSystem 과 같은 꼴)
//
// [돈이 두 번 빠지지 않는 자리] 요청에 「지금 단계라고 보는 값(level)」이 실려 온다 — 칸의 단계와 다르면 LEVEL_CHANGED(돈을 안 뗀다).
//  두 번 누른 둘째 요청은 첫 요청이 올린 단계를 보고 거절된다. 게임 로직이 스레드 하나라 한 요청의 판정 · 돈 · 단계가 안 끊긴다.
//
// [실패] 낸 돈만 잃는다 — 단계와 아이템은 그대로다(설계 0절). 깨짐 · 단계 내림은 없다.
//
// [계층 경계]
//  CPlayer · CCharacter(말 걸기 칸) · CInventory · 강화 표 · 아이템 표 · CStatSystem · CGameMonitor 를 안다. 세션 · 패킷 · 존은 모른다.
//  NPC 를 「찾는」 것은 부르는 쪽(NpcLookup::FindAround)이다 — 여기는 찾은 캐릭터(없으면 nullptr)를 받아 판정만 한다.
//  거절 사유는 이 층의 어휘(EnhanceReject) — 와이어 EnhanceResult 로 바꾸는 건 CEnhanceHandler 다.
// ==========================================================================
#pragma once

#include <cstdint>
#include <random>

#include "BuildConfig.h"   // USE_ENHANCE — 안 읽으면 아래 #if 가 조용히 0 이 된다

#if USE_ENHANCE

class CPlayer;
class CCharacter;
class CGameDataFiles;
class CGameMonitor;
class CStatSystem;

// 강화 거절 사유 — 열거 순서가 곧 확인 순서다(설계 5절 ①~⑧). 통과 = COUNT. 와이어 EnhanceResult 2.. 와 같은 열(CEnhanceHandler 가 switch 로 옮긴다).
enum class EnhanceReject : uint8_t
{
    DEAD,               // 쓰러져 있다
    NO_NPC,             // 그 번호의 캐릭터를 주변에서 못 찾음 · 말 걸기 칸 없음(NPC 아님)
    NOT_IN_REACH,       // 그 NPC 의 손 닿는 범위(지금 자리 + 표의 반경) 밖
    NOT_SMITH,          // 강화를 안 하는 NPC(NPC 표 enhance 0)
    BAD_SLOT,           // 가방 칸 · 착용 칸이 아니다(범위 밖 · 창고 칸 500~ — FindInvSlot 이 모른다) · 빈 칸
    ITEM_CHANGED,       // 그 칸의 아이템이 요청의 itemId 와 다르다(화면이 옛것)
    LEVEL_CHANGED,      // 그 칸의 단계가 요청의 level 과 다르다(화면이 옛것 · 두 번 누름) — 돈을 안 뗀다
    NOT_EQUIP,          // 무기가 아니다(물약 칸 · 보호구 · 장신구 등 — 12-17 뜻을 넓힘 · 지표 라벨 not_equip 은 그대로)
    IN_TRADE,           // 거래창에 올린 칸(가방이 잠갔다) — 올린 것이 바뀌면 거래가 깨진다
    MAX_LEVEL,          // 이미 표의 마지막 단계(또는 그 위 — 표를 줄인 패치)
    NOT_ENOUGH_MONEY,   // 비용 > 쓸 수 있는 돈(가진 돈 − 거래창에 잠근 돈)
    COUNT
};

// 한 요청의 결과 — 거절이면 reject 가 사유(통과면 COUNT)
struct EnhanceOutcome
{
    EnhanceReject reject  = EnhanceReject::COUNT;
    bool          success = false;   // 통과했을 때만 뜻이 있다 — 돈을 냈고 확률에 이겼나
    uint8_t       level   = 0;       // 처리 뒤 그 칸의 단계 — 칸 번호가 가방 · 착용 칸이고 찬 칸이면 그 칸 값, 아니면 0(와이어 결과 @7)
};

class CEnhanceSystem
{
public:
    // 표는 게임 서버가 든 것을 참조한다 — 기동 때 LoadGameDataFiles 가 채운 뒤에만 부른다.
    CEnhanceSystem(const CGameDataFiles& tables, CGameMonitor& gameMonitor, CStatSystem& statSystem);

    // 강화 한 번 — npc = 요청이 가리킨 캐릭터(부르는 쪽이 주변에서 찾았다 · 못 찾았으면 nullptr).
    //   slot = 가방 칸(0~ · 100~ · 200~) 또는 착용 칸 900. itemId · level = 그 칸에 있다고 보는 아이템 · 단계(확인에만 쓴다).
    //   확인 순서: DEAD → NO_NPC → NOT_IN_REACH → NOT_SMITH → BAD_SLOT → ITEM_CHANGED → LEVEL_CHANGED → NOT_EQUIP → IN_TRADE → MAX_LEVEL → NOT_ENOUGH_MONEY.
    //   통과 = 비용을 내고(성공 · 실패 모두) 확률을 굴려 성공이면 단계 +1. 끼운 무기면 스탯을 다시 세운다.
    //   부르는 쪽이 돈을 냈으면(통과) FlushInventory 로 내보내고, 어느 쪽이든 결과 패킷 한 장을 보낸다.
    EnhanceOutcome Try(CPlayer* player, const CCharacter* npc, uint16_t slot, int32_t itemId, uint8_t level);

private:
    // 판정 — 위 순서대로 보고 먼저 걸린 하나. 통과면 COUNT 이고 outIndex 에 그 칸
    EnhanceReject Check(const CPlayer* player, const CCharacter* npc, uint16_t slot, int32_t itemId, uint8_t level, int& outIndex) const;
    // 거절 세기 — 사유 칸 하나 올린다(「사유 칸 합 = 거절 수」 — 세는 곳은 이것 한 곳)
    void CountRejected(EnhanceReject reject);

    const CGameDataFiles& _tables;
    CGameMonitor&         _gameMonitor;
    CStatSystem&          _statSystem;
    std::mt19937          _rng{ std::random_device{}() };   // 성공 굴림 — 게임 스레드에서만 쓴다
};

#endif // USE_ENHANCE
