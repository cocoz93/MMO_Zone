// ==========================================================================
// CJobHandler — 직업 고르기(C2S_CHOOSE_JOB)
//
// [책임]
//  받은 패킷 등록 · 고르기 판정(한 번뿐 · 표에 있는 번호 · 살아 있을 때) · 기술 목록과 스탯을 그 직업으로 세우기 · 고른 순간 저장 요청 · 답(S2C_MY_JOB).
//  고른 순간 주변에 겉모습 한 장(S2C_ACTOR_LOOK — 직업이 남의 화면 그림을 가른다 · 사냥터 조각 10). 처음 보일 때의 직업은 보이기 함수들이 싣는다.
//  운영자 바꾸기(GmSetJob — /job · GM 명령 조각 9): 되돌리기(직업 기술 빼기 · 직업 0 · 스탯) 뒤 고르기 그대로 — 「한 번뿐」의 운영자 예외.
//
// [경계]
//  입장 때 직업을 세우는 것은 CEntryHandler::SpawnPlayer, 입장 때 보내는 것은 CPlayerPlacement::NotifyArrival 이다. 여기는 고르는 순간만.
//  직업이 가르는 값은 표에 있다(레벨 표 · 스킬 표의 job 칸) — 이 파일에 직업 번호를 적지 않는다.
// ==========================================================================
#pragma once

#include <cstdint>

#include "BuildConfig.h"

class CPlayer;
class CSerialBuffer;
class CPacketRoutes;
class CSelfNotifier;
class CSightBroadcaster;
class CMapManager;
class CGameMonitor;
class CGameDataFiles;
class CStatSystem;
class CCharacterStore;
enum class JobChoose : uint8_t;

class CJobHandler
{
public:
    CJobHandler(CSelfNotifier& selfNotifier, CSightBroadcaster& sightBroadcaster, CMapManager& mapManager,
#if USE_COMBAT
                CStatSystem& statSystem,
#endif
#if USE_DB_WORKER
                CCharacterStore& characterStore,
#endif
                CGameMonitor& gameMonitor, const CGameDataFiles& gameDataFiles)
        : _selfNotifier(selfNotifier), _sightBroadcaster(sightBroadcaster), _mapManager(mapManager)
#if USE_COMBAT
        , _statSystem(statSystem)
#endif
#if USE_DB_WORKER
        , _characterStore(characterStore)
#endif
        , _gameMonitor(gameMonitor), _gameDataFiles(gameDataFiles) {}

    bool RegisterRoutes(CPacketRoutes& routes);

    // 운영자 직업 바꾸기(/job — GM 명령 조각 9 · CCommandHandler 가 부른다). 「한 번뿐」의 운영자 예외다(gm-commands-plan.md D2 —
    //   막아 둔 까닭인 쿨타임 회피는 운영자에게 해당 없다). jobId 0 = 안 고른 상태로 되돌리기만(웹은 고르기 창을 다시 띄운다).
    //   jobId 가 있으면 되돌린 뒤 고르기(Choose) 그대로 — 기술 · 가득 채움 · 저장 · 겉모습이 패킷으로 고를 때와 같은 길.
    //   OK = 바꿈 · ALREADY = 이미 그 직업(0 포함) · DEAD = 쓰러진 채(가득 채우기가 부활 절차 없이 되살린다 — /gm 과 같은 거절) ·
    //   BAD_JOB = 표에 없는 번호(부르는 쪽이 표에서 찾아 넘기므로 단언). 답(S2C_MY_JOB)은 바꿨을 때만 · 고르기 지표(_job._choose)는 안 센다(패킷 결과 칸이다)
    JobChoose GmSetJob(CPlayer* player, int32_t jobId);

private:
    void RecvChooseJob(CPlayer* player, CSerialBuffer* pMsg);
    JobChoose Choose(CPlayer* player, int32_t jobId);
    // 되돌리기 — 직업 기술 빼기 · 직업 0 · 스탯 다시 세우기(넘는 몫만 깎음). 저장 · 답 · 겉모습은 부르는 쪽(GmSetJob)
    void ResetJob(CPlayer* player);

    CSelfNotifier& _selfNotifier;
    CSightBroadcaster& _sightBroadcaster;
    CMapManager& _mapManager;
#if USE_COMBAT
    CStatSystem& _statSystem;
#endif
#if USE_DB_WORKER
    CCharacterStore& _characterStore;
#endif
    CGameMonitor& _gameMonitor;
    const CGameDataFiles& _gameDataFiles;
};
