// ==========================================================================
// 캐릭터 컴포넌트 — 「무엇을 할 수 있나」 하나에 컴포넌트 하나 (컴포넌트 나누기 · 10-20)
//
// [컴포넌트 셋] 체력(CHealthComponent · 맞는 쪽) · 공격(CAttackComponent · 때리는 쪽) · 효과(CBuffComponent · 지속 효과를 받는 쪽).
//        사람·몬스터는 셋을 다 값으로 들고(Player.h · Monster.h), CCharacter 는 가리키기만 한다(Character.h 컴포넌트 자리).
//        능력이 늘면 컴포넌트가 는다 — 상속을 늘리지 않는다(덫 = 공격만 · 부서지는 문 = 체력만 같은 조합이 상속 없이 된다).
//
// [감추는 칸] 규칙이 있는 칸(체력·마력 — 0 ~ 최대 · 죽음)은 감추고 함수만 연다. 규칙을 쓰는 자리가 여기 하나다.
//        규칙이 없는 칸(공격력 · 쿨타임 · 걸린 버프)은 공개 칸이다 — CCharacter 의 지금 꼴(공개 칸 + 행동은 시스템)과 같다.
//
// [토글] 칸은 원래 칸의 토글을 따른다 — 마력·스킬 쿨타임 = USE_SKILL · 효과 컴포넌트 = USE_COMBAT. 체력 컴포넌트·공격력·일반 쿨타임은 토글 없음.
// ==========================================================================
#pragma once

#include <cstdint>
#include <vector>          // 기술 목록(USE_SKILL)
#include <Identity/GameIds.h>   // ActorId — 외우는 주문의 대상 번호(USE_SKILL)

#include "BuildConfig.h"   // USE_SKILL · USE_COMBAT — 안 읽으면 아래 #if 가 조용히 0 이 된다
#include "Buff.h"          // USE_COMBAT — ActiveBuff(걸린 버프 목록). 같은 규칙

// ── 체력 컴포넌트 — 맞는 쪽 ──
//   체력은 0 ~ 최대. 0 이 되는 순간이 죽음이다 — 체력 0 과 죽음 표시를 TakeDamage 한 곳이 같이 적는다
//   (전에는 체력은 Combat::ApplyDamage, 죽음 표시는 호출자 CCombatSystem::ApplyHit 로 갈라져 「체력 0 인데 산 것」이 칸으로 표현됐다).
class CHealthComponent
{
public:
    int32_t  Hp() const         { return _hp; }
    int32_t  MaxHp() const      { return _maxHp; }
    int32_t  Defense() const    { return _defense; }     // 맞을 때 공격력에서 뺀다(Combat::CalcDamage)
    bool     IsDead() const     { return _isDead; }      // 죽은 상태 (이동·공격 거부, 공격 대상에서 제외)
    uint64_t DeathFrame() const { return _deathFrame; }  // 죽은 프레임 (부활 시점 판정 기준)

    // 피해 — 0 밑이면 0(와이어로 음수 HP 가 나가면 클라 막대가 뒤집힌다). 0 이 되면 죽음 표시까지 하고 true.
    bool TakeDamage(int32_t damage, uint64_t frame);

    // 스킬 비용 — 죽이지 않는다. 「떼고 나서 1 이상」은 부르는 쪽 앞선 검사(CSkillSystem::CheckCaster LOW_HP)가 봤다는 전제.
    void SpendHp(int32_t cost);

    void Heal(int32_t amount);    // 채우기 — 최대 넘으면 최대 (물약)
    void FillToMax();             // 최대로 (레벨업 · 몬스터 생성)
    void ClampToMax();            // 최대를 넘은 것만 깎기 (최대가 낮아졌을 때 — 표를 낮춘 패치 · 효과 풀림)
    void RestoreHp(int32_t saved);// 저장값 넣기 — 0 이하(저장된 적 없음 · 죽은 채 저장은 부르는 쪽이 이미 바꿈)·최대 초과면 최대
    void Revive();                // 부활 — 최대로 · 죽음 지움

    void SetMaxHp(int32_t v)      { _maxHp = v; }       // 체력은 안 건드린다 — 맞추기는 FillToMax · ClampToMax
    void SetDefense(int32_t v)    { _defense = v; }

private:
    // 초기값 0 = 아직 안 정해짐 — 플레이어는 CStatSystem::RecalcStats(레벨 표), 몬스터는 생성자가 채운다(Character.h 주석).
    int32_t  _hp         = 0;   // 현재 체력 (0 이하 = 죽음)
    int32_t  _maxHp      = 0;   // 최대 체력
    int32_t  _defense    = 0;   // 방어력 (최종값)
    bool     _isDead     = false;
    uint64_t _deathFrame = 0;
};

// ── 공격 컴포넌트 — 때리는 쪽 ──
//   공격력·방어력(방어력은 체력 컴포넌트)은 "최종값"이다 — CStatSystem::RecalcStats 가 「바탕(플레이어 = 레벨 표 · 몬스터 = 몬스터 표) + 착용 장비(플레이어)
//   → 지속 효과(효과 컴포넌트)」 순서로 세운다. 몬스터는 생성자가 표 값을 먼저 넣고, 효과가 걸리면 같은 함수가 표 값에서 다시 세운다.
//   때릴 때마다 다시 세지 않는다(바뀌는 자리가 입장·레벨업·끼우기·빼기·효과 걸림·풀림뿐이라 때리는 경로는 필드만 읽는다).
//   피해 = Combat::CalcDamage(때린 쪽 _attackPower, 맞는 쪽 Defense()) — 최소 1.
//   마력은 스킬만 쓰므로 스킬 쿨타임과 같이 여기 둔다 — 체력과 같은 꼴의 규칙(채우기 · 최대 맞추기 · 저장)이라 함수 이름도 같은 꼴이다.
class CAttackComponent
{
public:
    int32_t  _attackPower     = 0;   // 공격력 (최종값)
    int32_t  _attackRange     = 0;   // 평타 사거리(칸, 몸 가장자리 사이). 0 = 근접(앞 한 칸 — Combat::ATTACK_RANGE · 정면 판정) · 1 이상 = 고른 대상을 이 거리까지(방향 무관).
                                     //   사람 = 직업 표 attackRange(CStatSystem::BuildStats — 직업을 고르면 다시 선다) · 몬스터 = 0(몬스터 원거리는 기술로 — 사냥터 조각 11)
    uint64_t _lastAttackFrame = 0;   // 마지막 공격 프레임 (쿨타임 판정 — 틱 번호 기준). 0 = 아직 한 번도 안 휘둘렀다. 근접·원거리 평타가 이 하나를 같이 쓴다
    uint64_t _attackCooldownFrames = 0;   // 평타 간격(틱). 0 = 기본(Combat::ATTACK_COOLDOWN_FRAMES) — 읽는 길은 Combat::CooldownOf 하나.
                                          //   사람은 늘 0 · 몬스터만 표의 attackSec 칸을 틱으로 바꿔 넣는다(CMonster 생성자 — 바람 플레이 메모 조각 10)

#if USE_SKILL
    // 가진 기술 하나 — 기술 번호와 그 기술을 다시 쓸 수 있는 단조 시각(ms)(0 = 바로 쓸 수 있다).
    struct SkillBookEntry
    {
        int32_t  skillId    = 0;
        int64_t  readyAtMs = 0;
    };

    // 기술 목록 — 이 캐릭터가 가진 기술과 각자의 쿨타임(11-01 — 기술 번호를 배열 칸에서 뗐다. 전에는 번호가 곧 쿨타임 배열 칸이었다).
    //   쿨타임은 가진 기술의 상태라 항목이 든다. 직업·배우기·기술 레벨이 오면 같은 항목에 붙는다.
    //   채우기: 사람 = 입장 때 표에서 내 직업의 기술(job 칸이 빈 공용 포함 — CEntryHandler::SpawnPlayer) · 직업을 고를 때(CJobHandler) · 몬스터 = 자기 규칙의 기술(CMonsterManager::Spawn).
    //   빼기: 운영자 /job 되돌리기만(CJobHandler::ResetJob — 직업 기술만 · GM 명령 조각 9).
    //   목록에 없는 기술은 못 쓴다(CSkillSystem::CheckCaster NOT_FOR_CASTER). 한 캐릭터 ≤ MAX_SKILL_BOOK(SkillTable.h).
    //   쿨타임은 성공했을 때만 앞으로 민다(CSkillSystem::UseSkill — 거절은 쿨타임을 안 건다).
    //   사람 것은 DB 에 저장한다(characters.skill_cooldowns — 접속을 끊어도 실제 시각으로 계속 돈다 · CCharacterStore::PackCooldownsAndBuffs).
    //   일반 공격 쿨타임(_lastAttackFrame)과 따로 센다 — 스킬을 써도 일반 공격은 안 막힌다(10-10 기본값).
    //   몬스터·보스도 스킬을 쓴다(10-11) — 그래서 사람·몬스터가 같은 컴포넌트를 든다. 시전자는 CCharacter 다(SkillSystem.h).
    //   찾기는 앞에서부터 훑는다 — 몇 개뿐이고 시전·몬스터 판단 때만 찾는다(틱마다 전원을 훑는 곳이 없다).
    std::vector<SkillBookEntry> _skillBook;

    SkillBookEntry* FindSkill(int32_t skillId)
    {
        for (SkillBookEntry& e : _skillBook)
        {
            if (e.skillId == skillId)
                return &e;
        }
        return nullptr;
    }
    const SkillBookEntry* FindSkill(int32_t skillId) const
    {
        return const_cast<CAttackComponent*>(this)->FindSkill(skillId);
    }

    // 목록에 넣기 — 이미 있으면 그대로(쿨타임을 안 건드린다)
    void AddSkill(int32_t skillId)
    {
        if (FindSkill(skillId) == nullptr)
            _skillBook.push_back(SkillBookEntry{ skillId, 0 });
    }

    // 외우는 중인 주문 한 벌(12-09 skill-cast-time-plan.md) — 시전 시간이 있는 스킬(SkillDef::castFrames > 0)을 쓰면 여기 적고,
    //   endFrame 이 된 틱에 CSkillSystem::FinishCast 가 끝 검사 → 비용 → 효과를 낸다. skillId 0 = 안 외운다.
    //   넣고 지우는 자리는 CSkillSystem(UseSkill · FinishCast · CancelCast)뿐이다. 사람만 외운다 — 몬스터 줄은 castMs 0 만 허용(SkillTable.cpp).
    //   한 사람에 한 벌이다 — 외우는 중에 다른 스킬은 거절(SkillReject::CASTING). 저장하지 않는다(나가면 끊긴다 — 비용을 안 뗐으니 잃는 것이 없다).
    struct CastState
    {
        int32_t  skillId       = 0;
        ActorId  targetActorId = NO_ACTOR;   // 대상 지정 기술(SkillTarget::TARGET)이 고른 대상 — 끝 검사가 다시 찾는다(그새 쓰러졌거나 멀어졌으면 거절)
        uint64_t endFrame      = 0;          // 이 틱이 되면 끝 검사(시작 틱 + castFrames)
    };
    CastState _cast;

    bool IsCasting() const { return _cast.skillId != 0; }

    // 마력 — 스킬 비용(SkillDef::costMp)으로 쓰고 마력 물약으로만 찬다(자연 회복 없음 — 체력과 같다, 10-01).
    //   플레이어는 CStatSystem::RecalcStats 가 레벨 표 maxMp 로 세운다. 몬스터는 0 이다(몬스터 스킬은 비용 0 만 허용 — 마력 칸은 몬스터 표에 없다).
    //   부활해도 그대로다(Combat::Respawn 은 체력만 채운다). 체력과 같이 DB 에 저장한다(characters.mp — 들어올 때 CStatSystem::RestoreHpMp).
    //   스킬 토글 소유다 — 마력을 쓰는 곳이 스킬뿐이라서.

    int32_t Mp() const    { return _mp; }
    int32_t MaxMp() const { return _maxMp; }

    void SpendMp(int32_t cost);    // 스킬 비용 — 「모자라지 않음」은 앞선 검사(CSkillSystem::CheckCaster LOW_MP)가 봤다는 전제
    void GainMp(int32_t amount);   // 채우기 — 최대 넘으면 최대 (마력 물약)
    void FillMpToMax();            // 최대로 (레벨업)
    void ClampMpToMax();           // 최대를 넘은 것만 깎기
    void RestoreMp(int32_t saved); // 저장값 넣기 — 음수(저장된 적 없음)·최대 초과면 최대. 0 은 그대로(다 쓰고 나간 값 — 마력 0 은 살아 있다)
    void SetMaxMp(int32_t v)       { _maxMp = v; }

private:
    int32_t _mp    = 0;   // 현재 마력 — 몬스터는 0(몬스터 스킬은 비용 0 만 허용)
    int32_t _maxMp = 0;   // 최대 마력
#endif
};

#if USE_COMBAT
// ── 효과 컴포넌트 — 지속 효과를 받는 쪽 ──
//   걸린 버프 목록(Buff.h ActiveBuff — 버프 번호·끝나는 프레임, 값은 버프 표). 넣고 빼는 자리는 CBuffSystem(걸기·되살리기·만료·죽음·퇴장)뿐 — 여기서 직접 손대지 않는다.
//   최종 스탯은 RecalcStats 가 이 목록과 버프 표를 읽어 세운다. 몬스터도 같은 목록이다(보스가 스킬로 자기에게 거는 버프 — MonsterAI 가 고르고 CMonsterManager 가 CSkillSystem 을 부른다).
//   전투 토글 소유다 — 거는 쪽이 스킬만이 아니라서(아이템도 걸 수 있는 틀).
//   사람 것은 DB 에 저장한다(characters.buffs — 실제 시각으로 묶어 접속하지 않은 동안에도 흐른다 · CCharacterStore::PackCooldownsAndBuffs).
class CBuffComponent
{
public:
    std::vector<ActiveBuff> _activeBuffs;   // 걸린 버프 — 같은 번호는 하나뿐 · 순서는 뜻이 없다. 길이 ≤ MAX_BUFF_ROWS(Buff.h)

    // 찾기는 앞에서부터 훑는다 — 몇 개뿐이고 걸기·풀기·스탯 세우기 때만 찾는다(틱마다 전원을 훑는 곳이 없다 — 기술 목록과 같은 꼴)
    ActiveBuff* Find(int32_t buffId);
    const ActiveBuff* Find(int32_t buffId) const;

    bool AnyActive() const { return !_activeBuffs.empty(); }   // 걸린 것이 하나라도 있나 — CBuffSystem 의 효과 목록(_buffed)에 들어 있어야 하는가
};
#endif