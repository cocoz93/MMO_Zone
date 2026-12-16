// ==========================================================================
// DuelSystem — 1:1 결투 규칙 (USE_DUEL · 12-16 결투 설계)
//
// [책임]
//  - 신청 표(시간 지남) · 열린 결투 목록 · 요청마다 판정 · 두 사람의 결투 상대 칸(CPlayer::_duelWith) 넣기/지우기
//  - 그 과정에서 정한 것을 지표(CGameMonitor)로 센다
//  - 보내기는 하지 않는다 — CDuelHandler 가 알림(IDuelEvents)을 받아 패킷을 보낸다
//
// [규칙 — 결투 설계 3-2]
//  신청 = 내 화면(주변 9섹터)의 사람에게. 거리 · 맵 종류 제한은 없다. 확인 순서: DEAD → NO_TARGET → SELF → TARGET_DEAD → SELF_BUSY → TARGET_BUSY.
//  신청 · 결투는 사람마다 하나씩 — 보낸 신청 · 받은 신청 · 결투 중 하나라도 있으면 다른 신청을 못 보내고 못 받는다(SELF_BUSY · TARGET_BUSY).
//  결투의 몸은 공격 흐름에 있다 — 두 사람 사이의 한 대가 체력을 0 으로 만들려 하면 CCombatSystem::ApplyHit 이 피해를 「남은 체력 − 1」로 줄이고
//  곧바로 Defeated 를 부른다(죽음 처리를 안 탄다). 그 밖의 타격(끼어든 사람 · 몬스터 · 결투 밖 대인전)은 지금 규칙 그대로다.
//
// [끝나는 계기] 바닥(DEFEATED — Defeated) · 존에서 빠짐(LEFT — 맵 · 채널 이동 · 끊김 · 마을로 부활 — CGameServer::OnLeavingZone 한 곳) ·
//  쓰러짐(DEAD — 끼어든 사람 · 몬스터 · /die). 쓰러짐은 틱에서 본다 — 죽는 길이 여럿이라 자리마다 부르면 하나를 빠뜨려도 티가 안 난다(TradeSystem.h 와 같은 까닭).
//
// [목록은 틱 너머로 주소를 든다] 신청 · 결투의 CPlayer* — 존에서 빠질 때 지운다(OnLeavingZone). 놓기의 떠남(Forget)에서도 한 번 더(두 번 무해).
//
// [계층 경계] CPlayer · CGameMonitor 를 안다. 세션 · 패킷 · 섹터는 모른다 —
//  누른 사람을 주변에서 찾는 일은 CDuelHandler::FindPlayerAround 가 하고 찾은 사람(없으면 nullptr)을 넘긴다.
//  객체는 CGameServer 가 멤버로 든다 — _gameMonitor · 알림 받는 _duelHandler 뒤, 이것을 빌리는 _combatSystem 앞에 선언한다.
//
// [와이어 enum 을 그대로 쓴다] 거절(DuelFail) · 끝(DuelEnd)은 정하는 쪽과 와이어가 1:1 이라 두 벌을 두지 않는다(거래와 같은 꼴).
// ==========================================================================
#pragma once

#include <Identity/GameIds.h>
#include <cstdint>
#include <vector>

#include "BuildConfig.h"          // USE_DUEL — 안 읽으면 아래 #if 가 조용히 0 이 된다
#include <Protocol/Protocol.h>    // DuelFail · DuelEnd

#if USE_DUEL

class CPlayer;
class CCharacter;
class CGameMonitor;

// 결투가 정한 것을 내보낸다 — CDuelHandler 가 구현한다(ITradeEvents 와 같은 꼴). ★ 순수 가상이라 빠뜨리면 컴파일이 안 된다.
class IDuelEvents
{
public:
    virtual ~IDuelEvents() = default;

    virtual void OnDuelAsk(CPlayer* to, uint32_t requestId, const CPlayer* from, uint32_t remainMs) = 0;   // S2C_DUEL_ASK
    virtual void OnDuelAskEnd(CPlayer* to, uint32_t requestId, DuelEnd why) = 0;                         // S2C_DUEL_ASK_END
    virtual void OnDuelStart(CPlayer* to, const CPlayer* opponent) = 0;                                  // S2C_DUEL_START
    virtual void OnDuelEnd(CPlayer* to, DuelEnd why, ActorId actorId) = 0;                               // S2C_DUEL_END
    virtual void OnDuelFail(CPlayer* to, DuelFail why) = 0;                                              // S2C_DUEL_FAIL
};

class CDuelSystem
{
public:
    // 신청을 기다리는 시간 — 10초. ★ 임시값(거래와 같은 값 · TradeSystem.h ASK_TIMEOUT_FRAMES — 결투 설계 3-3 ⑥)
    static constexpr uint64_t ASK_TIMEOUT_FRAMES = 10ull * FRAME_PER_SEC;

    CDuelSystem(CGameMonitor& gameMonitor, IDuelEvents& events);

    // 화면에서 누른 사람에게 신청 — target 은 CDuelHandler 가 주변에서 찾은 사람(없으면 nullptr → NO_TARGET)
    void Request(CPlayer* me, CPlayer* target, uint64_t frame);
    // 받은 신청에 답한다 — 수락이면 결투가 열린다(두 사람에게 START)
    void Answer(CPlayer* me, uint32_t requestId, bool accept);

    // 바닥 — CCombatSystem::ApplyHit 이 결투 상대 사이의 한 대를 체력 1 에서 멈춘 직후 부른다. 결투를 DEFEATED(진 사람 = loser)로 끝낸다
    void Defeated(CCharacter* winner, CCharacter* loser);

    // 틱마다 1회 — 신청 시간 지남 · 쓰러짐(신청 · 결투). 둘 다 비면 바로 끝난다(부하 시험엔 결투가 없다).
    void Tick(uint64_t frame);

    // 존에서 빠짐(끊김 · 맵 · 채널 이동 · 마을로 부활) — 낀 신청 · 결투를 끝낸다(LEFT). 이 사람에게도 보낸다(맵 이동이면 아직 접속 중이다)
    void OnLeavingZone(CPlayer* player);
    // 떠남 — 위와 같되 이 사람에게는 안 보낸다(세션이 없다). 두 번 불러도 무해
    void Forget(CPlayer* player);

    bool Busy(const CPlayer* p) const;   // 보낸 · 받은 신청 · 결투 중 하나라도 있나

private:
    struct PendingDuel
    {
        uint32_t id          = 0;
        CPlayer* from        = nullptr;
        CPlayer* to          = nullptr;
        uint64_t expireFrame = 0;
    };
    struct OpenDuel
    {
        CPlayer* a = nullptr;   // 신청한 사람
        CPlayer* b = nullptr;   // 받은 사람
    };

    void Fail(CPlayer* to, DuelFail why);   // 거절 — 사유별로 세고 보낸다

    // 신청 표에서 i 번째를 뺀다 — 끝난 까닭을 센다(받아들여진 것은 _opened 가 센다). 알림은 부르는 쪽 몫
    PendingDuel TakeRequest(size_t i, DuelEnd why, bool accepted);
    // 결투를 끝낸다 — 두 사람의 결투 상대 칸을 지우고, 두 사람(skip 빼고)에게 END(why, actorId)
    void EndDuel(size_t i, DuelEnd why, ActorId actorId, const CPlayer* skip);
    // 이 사람이 낀 결투의 자리 — 없으면 _duels.size()
    size_t DuelIndexOf(const CPlayer* p) const;
    // 이 사람이 낀 신청 · 결투를 다 끝낸다(OnLeavingZone · Forget 공용) — skipSelf 면 이 사람에게는 안 보낸다
    void Drop(CPlayer* player, DuelEnd why, bool skipSelf);

    CGameMonitor& _gameMonitor;
    IDuelEvents&  _events;

    std::vector<PendingDuel> _requests;   // 신청 표 — 사람마다 하나라 접속자 수로 묶인다
    std::vector<OpenDuel>    _duels;      // 열린 결투
    uint32_t _nextRequestId = 1;          // 0 은 안 쓴다(돌아 감기면 1 부터)
};

#endif // USE_DUEL
