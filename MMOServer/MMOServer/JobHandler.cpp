#include "JobHandler.h"

#include "SessionHub.h"
#include "SelfNotifier.h"
#include "SightBroadcaster.h"  // 고른 직업을 주변에(겉모습)
#include "MapManager.h"
#include "Zone.h"
#include "StatSystem.h"       // USE_COMBAT
#include "Player.h"
#include "GameMonitor.h"
#include "GameDataFiles.h"
#include "PacketRoutes.h"
#include "SerialBuffer.h"
#if USE_DB_WORKER
#include "CharacterStore.h"
#endif
#include <Protocol/Protocol.h>
#include <Common/ErrorLog.h>
#include "PacketBuild.h"      // MakeActorLook · LookOf
#include <algorithm>          // 운영자 되돌리기의 직업 기술 빼기(remove_if)
#include <cassert>

using namespace PacketBuild;

bool CJobHandler::RegisterRoutes(CPacketRoutes& routes)
{
    return routes.OnPlayer(MsgType::C2S_CHOOSE_JOB, sizeof(MSG_C2S_CHOOSE_JOB), [this](CPlayer* p, CSerialBuffer* m) { RecvChooseJob(p, m); });
}

// 답은 결과와 상관없이 언제나 지금 값 한 장 — 거절 패킷을 따로 두지 않는다(Protocol.h 「직업」)
void CJobHandler::RecvChooseJob(CPlayer* player, CSerialBuffer* pMsg)
{
    MSG_C2S_CHOOSE_JOB recvMsg{};
    pMsg->GetData(reinterpret_cast<char*>(&recvMsg), sizeof(recvMsg));

    const JobChoose result = Choose(player, recvMsg.jobId);
    _gameMonitor._job._choose[static_cast<int>(result)].Inc();
    _selfNotifier.SendMyJob(player);
}

JobChoose CJobHandler::Choose(CPlayer* player, int32_t jobId)
{
    // 한 번뿐 — 바꾸는 길은 없다(직업마다 스탯·기술이 달라 되돌리면 쿨타임 회피 같은 틈이 생긴다)
    //   운영자 /job 만 예외다 — GmSetJob 이 되돌린 뒤 여기를 부른다(D2 · 11-24)
    if (player->_job != 0)
        return JobChoose::ALREADY;
    if (!_gameDataFiles.Jobs().Has(jobId))
        return JobChoose::BAD_JOB;
#if USE_COMBAT
    // 쓰러진 채 고르면 아래 가득 채우기가 죽은 채 체력을 채운다
    if (player->_health.IsDead())
        return JobChoose::DEAD;
#endif

    player->_job = jobId;
#if USE_SKILL
    // 고르기 전에 이미 든 것(job 칸이 빈 공용 기술)은 AddSkill 이 건너뛴다
    for (int32_t skillId : _gameDataFiles.Skill().PlayerSkillIdsOf(jobId))
        player->_attack.AddSkill(skillId);
#endif
#if USE_COMBAT
    // 가득 채운다 — 직업 줄의 최대치로 시작한다. 알림은 틱 끝 스탯 알림(CStatSync)이 보낸다
    _statSystem.RecalcStats(player, true);
#endif
#if USE_DB_WORKER
    // 고른 순간 저장 — 안 그러면 다음 주기 전에 서버가 죽었을 때 다시 고르는 창이 뜬다
    _characterStore.RequestSave(player, SaveReason::JOB);
#endif
    SLOG_INFO("[JOB] 고름 (character={}, job={})", player->_characterId, jobId);

    // 겉모습 — 주변에(본인 빼고 — 본인은 S2C_MY_JOB 으로 안다). 직업이 남의 화면 그림을 가른다(웹 live.html rigOf)
    //   끼우기·벗기 뒤의 같은 방송(CItemHandler · ItemHandler.cpp 「겉모습」)과 같은 꼴 — 처음 보일 때의 직업은 보이기 함수들이 싣는다
    if (CZone* zone = _mapManager.GetZone(player->_zoneId))
        _sightBroadcaster.BroadcastAroundSector(zone, player, MakeActorLook(player, LookOf(player)), true);
    return JobChoose::OK;
}

void CJobHandler::ResetJob(CPlayer* player)
{
#if USE_SKILL
    // 직업 기술만 뺀다 — job 칸이 빈 공용 기술은 고르기 전에도 들므로 남긴다(입장 · 고르기와 같은 규칙 · SkillTable.h job 칸).
    //   뺀 기술의 쿨타임도 같이 사라진다 — 다시 고르면 0 에서 시작한다(D2 — 운영자라 괜찮다).
    //   ★ 목록 자리가 당겨진다 — 저장 사본(Player.h _dbSaved.skillReadyFrame)은 자리로 견주므로, 부르는 쪽의 바로 저장(JOB)이
    //     묶음을 실을 때 사본을 다시 맞춘다(CCharacterStore::RecordSaved)
    const CSkillTable& skills = _gameDataFiles.Skill();
    std::vector<CAttackComponent::SkillBookEntry>& book = player->_attack._skillBook;
    book.erase(std::remove_if(book.begin(), book.end(), [&](const CAttackComponent::SkillBookEntry& e)
    {
        const SkillDef* def = skills.Find(e.skillId);
        return def != nullptr && def->job != 0;
    }), book.end());
#endif
    player->_job = 0;
#if USE_COMBAT
    // 넘는 몫만 깎는다(refill=false — /gm 끄기와 같다). 직업 0 은 기본 직업 줄을 쓴다(LevelTable.h · CJobTable::BASE_JOB).
    //   바뀐 체력 · 공격력 · 마력 알림은 틱 끝 스탯 알림(CStatSync)
    _statSystem.RecalcStats(player, false);
#endif
}

JobChoose CJobHandler::GmSetJob(CPlayer* player, int32_t jobId)
{
    assert((jobId == 0 || _gameDataFiles.Jobs().Has(jobId)) && "번호는 부르는 쪽이 직업 표에서 찾았다");
    if (jobId != 0 && !_gameDataFiles.Jobs().Has(jobId))
        return JobChoose::BAD_JOB;
    if (player->_job == jobId)
        return JobChoose::ALREADY;
#if USE_COMBAT
    if (player->_health.IsDead())
        return JobChoose::DEAD;
#endif

    const int32_t before = player->_job;
    if (before != 0)
        ResetJob(player);
    if (jobId != 0)
    {
        // 고르기 그대로 — 기술 · 가득 채움 · 저장(JOB) · 겉모습 · 로그
        const JobChoose r = Choose(player, jobId);
        assert(r == JobChoose::OK && "직업 0 · 표에 있음 · 살아 있음을 위에서 봤다");
        (void)r;
    }
    else
    {
#if USE_DB_WORKER
        // 되돌린 순간 저장 — 고르기와 같은 까닭(안 그러면 서버가 죽었을 때 옛 직업으로 돌아온다)
        _characterStore.RequestSave(player, SaveReason::JOB);
#endif
        if (CZone* zone = _mapManager.GetZone(player->_zoneId))
            _sightBroadcaster.BroadcastAroundSector(zone, player, MakeActorLook(player, LookOf(player)), true);
    }
    SLOG_INFO("[GM] /job (character={}) {} -> {}", player->_characterId, before, jobId);
    _selfNotifier.SendMyJob(player);
    return JobChoose::OK;
}
