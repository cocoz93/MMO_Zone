// ==========================================================================
// CEnhanceHandler — 장비 강화 요청 (USE_ENHANCE · 12-16 장비 강화 설계)
//
// [책임]
//  - 받은 패킷 하나(C2S_ITEM_ENHANCE)의 처리기와 그 등록(RegisterRoutes) — 크기가 다르면 분기 표가 버린다(오류 지표 +1)
//  - 요청이 가리킨 NPC 를 주변에서 찾기(NpcLookup::FindAround — 상점 · 창고와 같이 쓴다)
//  - 결과 내보내기 — 돈을 냈으면(성공 · 실패) FlushInventory(칸 패킷 + S2C_MONEY + 틱 끝 저장 요청) 뒤 결과 한 장,
//    거절이면 결과 한 장뿐(S2C_ITEM_ENHANCE_RESULT — 요청 하나에 반드시 한 장)
//
// [경계]
//  판정 · 적용(사유 순서 · 돈 · 굴림 · 단계 · 지표)은 CEnhanceSystem. 칸 내보내기와 저장 요청은 CItemHandler::FlushInventory 한 곳.
//  서버는 「강화 창을 열었다」는 상태를 안 든다 — 요청마다 처음부터 다시 본다(상점 · 창고와 같은 꼴).
// ==========================================================================
#pragma once

#include <Identity/GameIds.h>
#include <cstdint>

#include "BuildConfig.h"   // USE_ENHANCE — 안 읽으면 아래 #if 가 조용히 0 이 된다

#if USE_ENHANCE

class CPlayer;
class CSerialBuffer;
class CPacketRoutes;
class CSessionHub;
class CItemHandler;
class CEnhanceSystem;
class CMapManager;

class CEnhanceHandler
{
public:
    // ★ 참조만 든다 — 부르는 쪽(CGameServer)은 넘기는 것들(세션 허브 · CItemHandler · 강화 규칙 · 맵 관리자)보다 뒤에 이것을 선언해야 한다.
    CEnhanceHandler(CSessionHub& sessionHub, CItemHandler& itemHandler, CEnhanceSystem& enhanceSystem, CMapManager& mapManager)
        : _sessionHub(sessionHub), _itemHandler(itemHandler), _enhanceSystem(enhanceSystem), _mapManager(mapManager) {}

    // 받은 패킷 등록 — 게임 서버의 등록(RegisterRoutes)이 부른다. false = 등록 실패(기동 거절).
    //   강화를 끈 빌드(USE_ENHANCE 0)는 이 클래스가 없어 크기 줄도 없다 — 강화 요청은 분기 표가 조용히 버린다(창고 0 과 같은 꼴).
    bool RegisterRoutes(CPacketRoutes& routes);

private:
    void RecvEnhance(CPlayer* player, CSerialBuffer* pMsg);

    CSessionHub&    _sessionHub;      // 결과 패킷(본인)
    CItemHandler&   _itemHandler;     // 칸 · 돈 내보내기 + 틱 끝 저장 요청 한 곳
    CEnhanceSystem& _enhanceSystem;   // 판정 · 적용
    CMapManager&    _mapManager;      // 그 사람의 존(섹터) 찾기
};

#endif // USE_ENHANCE
