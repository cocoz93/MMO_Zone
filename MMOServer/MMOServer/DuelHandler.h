// ==========================================================================
// CDuelHandler — 1:1 결투: 결투 요청과 결투 알림 (USE_DUEL · 12-16 결투 설계)
//
// [책임]
//  - 받은 패킷 둘의 처리기와 그 등록(RegisterRoutes — 신청 · 답)
//  - 신청이 가리킨 사람을 주변에서 찾기(액터 번호 → 그 사람 · 주변 9섹터의 사람 목록)
//  - 결투 알림(IDuelEvents)을 패킷으로 바꿔 보내기 · 보낸 수 세기
//
// [경계]
//  판정 · 신청 표 · 결투 목록은 CDuelSystem. 바닥에서 멈추기는 공격 흐름(CCombatSystem::ApplyHit)이 하고 CDuelSystem::Defeated 를 부른다.
//  결투 규칙 객체와 그 틱(CDuelSystem::Tick) · 퇴장 정리(OnLeavingZone · Forget)는 게임 서버가 든다 — 이 클래스는 그 참조를 빌려 부르고, 그 알림을 받는다.
//
// [모르는 것]
//  전투 · 파티 · 거래 · 저장. 누가 무엇을 할 수 있나는 규칙 몫이다.
// ==========================================================================
#pragma once

#include <Identity/GameIds.h>
#include <cstdint>

#include "BuildConfig.h"     // USE_DUEL — 안 읽으면 아래 #if 가 조용히 0 이 된다

#if USE_DUEL

#include "DuelSystem.h"      // IDuelEvents

class CPlayer;
class CSerialBuffer;
class CPacketRoutes;
class CSessionHub;
class CMapManager;
class CGameMonitor;

// 결투 알림(IDuelEvents)은 공개 상속 — 게임 서버가 결투 규칙(_duelSystem)에 이것을 알림 받는 쪽으로 꽂는다(CTradeHandler 와 같은 꼴).
class CDuelHandler : public IDuelEvents
{
public:
    // ★ 참조만 든다 — 부르는 쪽(CGameServer)은 넘기는 것들(세션 허브 · 맵 관리자 · 게임 지표 · 틱 번호)보다 뒤에 이것을 선언해야 한다.
    //   결투 규칙(duelSystem)만 거꾸로 이것보다 뒤에 세워진다 — 그 알림 받는 쪽이 이 클래스라서. 그래서 생성 중엔 아무것도 쓰지 않는다.
    CDuelHandler(CSessionHub& sessionHub, CDuelSystem& duelSystem, CMapManager& mapManager, CGameMonitor& gameMonitor, const uint64_t& frameCount)
        : _sessionHub(sessionHub), _duelSystem(duelSystem), _mapManager(mapManager), _gameMonitor(gameMonitor), _frameCount(frameCount) {}

    // 받은 패킷 등록 — 결투 요청 둘. 게임 서버의 등록(RegisterRoutes)이 부른다. false = 등록 실패(기동 거절).
    bool RegisterRoutes(CPacketRoutes& routes);

private:
    void RecvDuelRequest(CPlayer* player, CSerialBuffer* pMsg);
    void RecvDuelAnswer(CPlayer* player, CSerialBuffer* pMsg);

    // 내 주변 9섹터의 사람 중 이 번호 — 없으면 nullptr. 몬스터 · NPC 는 안 본다(사람 목록만).
    //   ★ CTradeHandler::FindPlayerAround 와 같은 판정을 본떴다 — 같은 판정을 쓰는 곳이 셋째로 생기면 그때 공용으로 뺀다(결투 설계 6-1)
    CPlayer* FindPlayerAround(CPlayer* player, ActorId actorId);

    // 결투 알림 (IDuelEvents) — 뜻은 DuelSystem.h. 보내는 수는 여기서 센다(_gameMonitor._duel 의 …Sent). 거절은 규칙 쪽이 사유별로 센다
    void OnDuelAsk(CPlayer* to, uint32_t requestId, const CPlayer* from, uint32_t remainMs) override;
    void OnDuelAskEnd(CPlayer* to, uint32_t requestId, DuelEnd why) override;
    void OnDuelStart(CPlayer* to, const CPlayer* opponent) override;
    void OnDuelEnd(CPlayer* to, DuelEnd why, ActorId actorId) override;
    void OnDuelFail(CPlayer* to, DuelFail why) override;

    CSessionHub&    _sessionHub;    // 결투 패킷(한 사람에게)
    CDuelSystem&    _duelSystem;    // 결투 규칙 — 빌린 것(게임 서버가 들고, 이 클래스보다 뒤에 세워진다)
    CMapManager&    _mapManager;    // 존 찾기(주변 9섹터)
    CGameMonitor&   _gameMonitor;   // 보낸 수
    const uint64_t& _frameCount;    // 게임 루프의 틱 번호 — 빌린 것, 읽기만(신청 시간)
};

#endif // USE_DUEL
