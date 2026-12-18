#include "SkillSystem.h"
#include "CombatTime.h"

#if USE_SKILL

#include <algorithm>         // remove_if — 모양 밖 후보 버리기

#include "SkillTable.h"      // SkillDef · 대상·효과 종류 · IsInShape
#include "GameDataFiles.h"   // 스킬 표
#include "GameMonitor.h"     // 시전·거절 지표
#include "Combat.h"          // MAX_BODY_RADIUS — 범위 스킬 후보 반경에 쓰는 맞는 쪽 반지름 상한
#include "CombatSystem.h"    // FindFrontTarget · CollectCandidates · ApplyHit — 일반 공격과 같이 쓴다
#include "BuffSystem.h"      // Apply — 지속 효과 걸기(효과 축 BUFF)
#include "Character.h"       // 종류 · 컴포넌트 자리 — 시전자는 CCharacter 다
#include "CharacterComponents.h"  // 체력·공격 컴포넌트 — 생사·체력·마력·쿨타임
#include "Zone.h"            // CheckLanding — 이동 스킬이 갈 자리(12-16)
#include <Common/ErrorLog.h> // 이동 자리 없이 효과에 온 결함(ApplyEffect MOVE)
#include <cassert>

namespace
{
    // 시전자가 몬스터인가 — 쓰는 쪽 검사(user)·대상 후보·지표 몫이 전부 이 한 판정으로 갈린다. USE_MONSTER 가 꺼진 빌드엔 몬스터가 없다.
    inline bool IsMonsterCaster(const CCharacter* c)
    {
#if USE_MONSTER
        return c->_kind == CharacterKind::MONSTER;
#else
        (void)c;
        return false;
#endif
    }
}

CSkillSystem::CSkillSystem(const CGameDataFiles& tables, CGameMonitor& gameMonitor, CCombatSystem& combat, CBuffSystem& buff, ISkillEvents& events, const int64_t& nowMs)
    : _tables(tables)
    , _gameMonitor(gameMonitor)
    , _combat(combat)
    , _buff(buff)
    , _events(events)
    , _nowMs(nowMs)
{
}

SkillReject CSkillSystem::UseSkill(CZone* zone, CCharacter* caster, int32_t skillId, uint64_t frame, ActorId targetActorId)
{
    // 지표는 시전자 종류로 갈라 센다 — 사람 몫(_cast·_rejected·_hits)과 몬스터 몫(_monster*)이 따로다(일반 공격이 종류로 갈라 세는 것과 같은 꼴).
    //   안 가르면 몬스터(보스)의 시전이 사람 시전 수에 섞인다. 몬스터가 스킬을 부르는 곳은 CMonsterManager::Think 다.
    const bool byMonster = IsMonsterCaster(caster);
    auto& counters = _gameMonitor._skill;

    // 시전자의 컴포넌트 — 부르는 쪽이 사람 요청 처리 · 몬스터 관리자라 둘 다 든다(사람·몬스터 = 체력 + 공격)
    assert(caster->Health() != nullptr && caster->Attack() != nullptr && "컴포넌트 없는 것이 스킬을 씀 — 부르는 쪽이 사람·몬스터가 아니다");
    CHealthComponent& health = *caster->Health();
    CAttackComponent& attack = *caster->Attack();

    // ── 1) 시전자 검사 — 번호·생사·쿨타임·체력·마력. 뗄 체력은 여기서 세고 4) 가 그대로 뗀다 ──
    const SkillDef* def = nullptr;
    CAttackComponent::SkillBookEntry* entry = nullptr;
    int32_t hpCost = 0;
    SkillReject reject = CheckCaster(health, attack, skillId, def, entry, hpCost);

    // ── 2) 대상 고르기 — 없으면 NO_TARGET. 아직 아무것도 안 뗐다 ──
    if (reject == SkillReject::COUNT)
        reject = SelectTargets(zone, caster, *def, targetActorId);

    // ── 2-1) 갈 자리 — 이동 스킬만(다른 효과는 바로 통과). 못 가면 BLOCKED. 아직 아무것도 안 뗐다 ──
    if (reject == SkillReject::COUNT)
        reject = CheckMoveSpot(zone, caster, *def);

    if (reject != SkillReject::COUNT)
    {
        (byMonster ? counters._monsterRejected : counters._rejected)[static_cast<int>(reject)].Inc();
        return reject;
    }

    // ── 2-2) 시전 시간이 있으면 여기서 멈춘다 — 외우기 시작(12-09 skill-cast-time-plan.md). 비용 · 효과는 다 외운 틱의 FinishCast ──
    //   「비용은 마지막에」를 그대로 잇는다 — 끊긴 주문은 아무것도 안 뗐다. 쿨타임도 다 외운 틱부터 돈다(화면도 SKILL_CAST + castMs 부터 센다).
    if (def->castFrames > 0)
    {
        assert(!byMonster && "몬스터 줄은 castMs 0 만 허용 — SkillTable.cpp 가 읽을 때 막는다");
        attack._cast = CAttackComponent::CastState{ def->skillId, targetActorId, frame + def->castFrames };
        _targets.clear();   // 대상은 끝 검사가 다시 고른다 — 지금 고른 주소를 틱 너머로 들지 않는다(그새 죽어 지워진 몬스터)
        _moveSpotSet = false;   // 갈 자리도 끝 검사가 그때 대상 자리로 다시 잰다 — 시작 때 잰 자리를 틱 너머로 안 든다
        counters._castStarted[def->index].Inc();
        _events.OnCastStart(zone, caster, *def);
        return SkillReject::COUNT;
    }

    Resolve(zone, caster, health, attack, *def, *entry, hpCost, frame, false);
    return SkillReject::COUNT;
}

SkillReject CSkillSystem::FinishCast(CZone* zone, CCharacter* caster, uint64_t frame)
{
    assert(caster->Health() != nullptr && caster->Attack() != nullptr && "외우는 것은 사람뿐이다");
    assert(!IsMonsterCaster(caster) && "몬스터 줄은 castMs 0 만 허용 — 몬스터는 외우지 않는다");
    CHealthComponent& health = *caster->Health();
    CAttackComponent& attack = *caster->Attack();
    assert(attack.IsCasting() && "부르는 쪽(TickCasts)이 외우는 중인 것만 넘긴다");

    // 시전 중 표시를 먼저 지운다 — 아래 CheckCaster 가 CASTING 으로 막지 않게, 그리고 효과 중에 끊기가 와도(CancelCast) 두 번 안 세게
    const CAttackComponent::CastState cast = attack._cast;
    attack._cast = CAttackComponent::CastState{};
    _moveSpotSet = false;   // 앞 시전이 남긴 자리를 안 쓴다 — 아래 CheckMoveSpot 이 그때 대상 자리로 다시 적는다

    // ── 끝 검사 — 시작 때와 같은 1 · 2 · 2-1. 그새 바뀌었을 수 있다(대상이 쓰러짐 · 멀어짐 · 막힌 칸 앞으로 걸어감 · 마력을 다른 데 씀 · 운영자 /job 되돌리기) ──
    const SkillDef* def = nullptr;
    CAttackComponent::SkillBookEntry* entry = nullptr;
    int32_t hpCost = 0;
    SkillReject reject = CheckCaster(health, attack, cast.skillId, def, entry, hpCost);
    if (reject == SkillReject::COUNT)
        reject = SelectTargets(zone, caster, *def, cast.targetActorId);
    if (reject == SkillReject::COUNT)
        reject = CheckMoveSpot(zone, caster, *def);

    auto& counters = _gameMonitor._skill;
    if (reject != SkillReject::COUNT)
    {
        // 거절 칸은 「SKILL_FAIL 을 보낸 수」다 — 요청 순간 거절과 끝 검사 거절을 같이 센다. 끝 검사 몫은 끊김 칸(END_CHECK)에도 따로 남는다
        counters._rejected[static_cast<int>(reject)].Inc();
        counters._castCancelled[static_cast<int>(CastCancel::END_CHECK)].Inc();
        _events.OnCastCancel(caster, cast.skillId, CastCancel::END_CHECK);
        return reject;
    }

    Resolve(zone, caster, health, attack, *def, *entry, hpCost, frame, true);
    return SkillReject::COUNT;
}

void CSkillSystem::CancelCast(CCharacter* caster, CastCancel reason)
{
    CAttackComponent* attack = caster->Attack();   // NPC 는 공격 컴포넌트가 없다(존을 떠날 때 종류를 안 가리고 온다)
    if (attack == nullptr || !attack->IsCasting())
        return;

    const int32_t skillId = attack->_cast.skillId;
    attack->_cast = CAttackComponent::CastState{};
    _gameMonitor._skill._castCancelled[static_cast<int>(reason)].Inc();
    _events.OnCastCancel(caster, skillId, reason);
}

void CSkillSystem::Resolve(CZone* zone, CCharacter* caster, CHealthComponent& health, CAttackComponent& attack, const SkillDef& def,
                           CAttackComponent::SkillBookEntry& entry, int32_t hpCost, uint64_t frame, bool chanted)
{
    auto& counters = _gameMonitor._skill;

    // ── 3) 시전 전 체력 — 피해 식의 바탕이라 떼기 전에 잡아 둔다 ──
    const int32_t hpBefore = health.Hp();

    // ── 4) 떼기 — 여기까지 왔으면 효과가 반드시 난다(모든 검사를 지났다) ──
    health.SpendHp(hpCost);       // 「떼고 1 이상」은 1) 의 LOW_HP 검사가 이미 봤다
    attack.SpendMp(def.costMp);   // 모자라지 않음은 1) 의 LOW_MP 검사가 이미 봤다
    entry.readyAtMs = _nowMs + CombatTime::DurationMs(def.cooldownFrames);   // 성공했을 때만 — 거절은 쿨타임을 안 건다. entry = 1) 이 찾은 기술 목록 항목
    (IsMonsterCaster(caster) ? counters._monsterCast : counters._cast)[def.index].Inc();

    // ── 5) 시전 알림 — 방송과 시전자 체력·마력 알림은 받는 쪽(게임 서버). 외운 주문은 시작 때 방송이 갔으니 비용 표시만 ──
    if (chanted)
        _events.OnCastDone(zone, caster, def);
    else
        _events.OnCast(zone, caster, def);

    // ── 6) 효과 ──
    ApplyEffect(zone, caster, def, hpBefore, frame);
}

SkillReject CSkillSystem::CheckCaster(const CHealthComponent& health, CAttackComponent& attack,
                                      int32_t skillId, const SkillDef*& outDef,
                                      CAttackComponent::SkillBookEntry*& outEntry, int32_t& outHpCost) const
{
    // SkillReject 의 순서 그대로 본다 — 여럿이 겹치면 먼저 걸린 하나로 답한다(열거 순서가 곧 확인 순서).
    //   번호 0 · 상한 밖 · 표에 없는 번호는 Find 가 다 nullptr 이다.
    outDef = _tables.Skill().Find(skillId);
    if (outDef == nullptr)
        return SkillReject::BAD_SKILL;

    // 이 시전자가 가진 기술인가 — 기술 목록(CAttackComponent::_skillBook)에 있어야 한다.
    //   목록을 채울 때 표의 user 칸으로 갈랐다(사람 = 내 직업의 PLAYER 줄 · 몬스터 = 자기 규칙의 MONSTER 줄) — 그래서 사람이 몬스터 스킬을,
    //   몬스터가 사람 스킬을 쓰려 하면 여기서 막힌다(전에는 user 칸을 직접 견줬다 — 11-01 기술 목록).
    outEntry = attack.FindSkill(outDef->skillId);
    if (outEntry == nullptr)
        return SkillReject::NOT_FOR_CASTER;

    if (health.IsDead())
        return SkillReject::DEAD;

    // 외우는 중이면 다른 스킬은 안 된다(12-09) — 같은 스킬을 다시 눌러도. 비용 · 쿨타임은 다 외운 뒤에 떼므로 이게 없으면 같은 주문을 겹쳐 걸 수 있다.
    //   FinishCast 는 이 검사 전에 시전 중 표시를 지운다(끝 검사가 자기 자신에 걸리지 않게)
    if (attack.IsCasting())
        return SkillReject::CASTING;

    if (_nowMs < outEntry->readyAtMs)
        return SkillReject::COOLDOWN;

    // 체력 비용 — 현재 체력 × % 를 내림, 소모가 있는 스킬이면 최소 1
    outHpCost = 0;
    if (outDef->costHpPct > 0)
    {
        const int64_t cost = static_cast<int64_t>(health.Hp()) * outDef->costHpPct / 100;
        outHpCost = (cost < 1) ? 1 : static_cast<int32_t>(cost);
    }

    // 자기 스킬로는 안 죽는다 — 떼고 나서 1 미만이면 거절(아무것도 안 뗀다)
    if (health.Hp() - outHpCost < 1)
        return SkillReject::LOW_HP;

    // 마력 비용 — 표 값 그대로(고정). 딱 맞으면 쓴다(0 까지 쓸 수 있다 — 체력과 달리 0 이 죽음이 아니다)
    if (attack.Mp() < outDef->costMp)
        return SkillReject::LOW_MP;

    return SkillReject::COUNT;   // 통과
}

SkillReject CSkillSystem::SelectTargets(CZone* zone, CCharacter* caster, const SkillDef& def, ActorId targetActorId)
{
    _targets.clear();

    // 후보는 시전자 종류로 고른다 — 일반 공격(CombatSystem.cpp PerformAttack 의 3) 대상 고르기)과 같은 식.
    //   사람이 쓰면 맞을 수 있는 나머지 목록(지금은 몬스터뿐 — 사람은 사람의 스킬에 안 맞는다),
    //   몬스터가 쓰면 플레이어 목록(몬스터는 몬스터를 못 때린다 — 빠뜨리면 일반 공격에서 실제로 났던 뱀→뱀 결함이 스킬로 다시 난다).
    //   몬스터 쪽(PLAYERS)은 CMonsterManager::Think 가 부르는 보스 스킬이 탄다(10-13).
    const bool byMonster = IsMonsterCaster(caster);
    const CCombatSystem::CandidateList which = byMonster ? CCombatSystem::CandidateList::PLAYERS : CCombatSystem::CandidateList::HITTABLES;

    switch (def.target)
    {
    case SkillTarget::FRONT:
    {
        // 일반 공격과 같은 함수 — 후보 목록만 위에서 고른 것.
        //   시체만 있었는지(sawDead)는 지금 안 가른다 — 없으면 NO_TARGET 하나. 사유를 가를 날 쓸 값이다.
        bool sawDead = false;
        if (CCharacter* target = _combat.FindFrontTarget(zone, caster, which, sawDead))
            _targets.push_back(target);
        break;
    }

    case SkillTarget::SHAPE:
    {
        // 칸 목록이 닿는 반경(shapeReach)의 후보를 다 모은 뒤 모양 밖을 버린다 — 맞히기는 ApplyEffect(다 고른 뒤)다.
        //   기준은 시전자의 실제 좌표와 바라보는 쪽(IsInShape). 한 칸에 여럿이면 다 남는다(맞는 수 상한 없음, 10-11).
        //   몸이 큰 시전자·대상은 칸을 두 몸의 가장자리 사이로 잰다(IsInShape) — 훑는 반경도 몸 크기만큼 넓힌다. 맞는 쪽 반지름은 후보를 보기 전엔
        //   모르므로 상한으로 넓히되, PLAYERS 목록은 사람뿐이라 반지름이 0 이다(사람은 0 고정 — CCharacter::_bodyRadius)
        const float targetRadiusMax = (which == CCombatSystem::CandidateList::PLAYERS) ? 0.0f : Combat::MAX_BODY_RADIUS;
        _combat.CollectCandidates(zone, caster->_x, caster->_y, ShapeScanRadius(def.shapeReach, caster->_bodyRadius, targetRadiusMax),
                                  which, caster, _targets);
        const float     casterX = caster->_x;
        const float     casterY = caster->_y;
        const Direction facing  = caster->_direction;
        const float     casterRadius = caster->_bodyRadius;
        _targets.erase(std::remove_if(_targets.begin(), _targets.end(), [&](const CCharacter* t)
        {
            return !IsInShape(facing, t->_x - casterX, t->_y - casterY, def.shape, casterRadius, t->_bodyRadius);
        }), _targets.end());
        break;
    }

    case SkillTarget::AROUND:
    {
        // 둘레 원 안의 후보 전부 — SHAPE 와 같이 넉넉한 반경으로 모은 뒤 밖을 버린다. 맞히기는 ApplyEffect(다 고른 뒤)다.
        //   훑는 반경 = 반경 + 시전자 반지름 + 맞는 쪽 반지름 상한. 후보는 위 which — 사람이 쓰면 HITTABLES, 몬스터(필드 보스, 11-23)가 쓰면 PLAYERS.
        //   PLAYERS 는 사람뿐이라 반지름이 0 이어서 상한을 더해도 더 넓게 훑을 뿐 결과는 같다(밖은 아래에서 버림)
        const float scanRadius = static_cast<float>(def.aroundRadius) + caster->_bodyRadius + Combat::MAX_BODY_RADIUS;
        _combat.CollectCandidates(zone, caster->_x, caster->_y, scanRadius, which, caster, _targets);
        const float casterX = caster->_x;
        const float casterY = caster->_y;
        const float casterRadius = caster->_bodyRadius;
        _targets.erase(std::remove_if(_targets.begin(), _targets.end(), [&](const CCharacter* t)
        {
            return !IsInAround(t->_x - casterX, t->_y - casterY, def.aroundRadius, casterRadius, t->_bodyRadius);
        }), _targets.end());
        break;
    }

    case SkillTarget::AROUND_ALLY:
    {
        // 자신 + 둘레 파티원 — 자신은 늘 들어 NO_TARGET 이 안 난다. 몸 반지름은 사람이라 0 이지만 재는 식은 AROUND 와 같다
        _combat.CollectAllies(zone, caster->_x, caster->_y, static_cast<float>(def.aroundRadius) + caster->_bodyRadius, caster, _targets);
        const float casterX = caster->_x;
        const float casterY = caster->_y;
        const float casterRadius = caster->_bodyRadius;
        _targets.erase(std::remove_if(_targets.begin(), _targets.end(), [&](const CCharacter* t)
        {
            return !IsInAround(t->_x - casterX, t->_y - casterY, def.aroundRadius, casterRadius, t->_bodyRadius);
        }), _targets.end());
        break;
    }

    case SkillTarget::TARGET:
    {
        // 화면에서 고른 대상 하나 — 번호는 클라가 보냈으니 믿지 않는다. 찾기는 원거리 평타와 같은 한 함수(CCombatSystem::FindChosenTarget — 사냥터 조각 11 에서 옮겼다).
        //   사거리 밖을 「대상 없음」과 가르려고 사거리보다 넓게(클라 시야) 훑는다. 거리는 AROUND 와 같이 몸 가장자리 사이로 잰다.
        //   못 찾으면 NO_TARGET(없는 번호 · 쓰러짐 · 시야 밖 · 다른 존 · 사람·NPC · 같은 파티) · 찾았는데 멀면 OUT_OF_RANGE.
        //   기술은 시체를 따로 안 센다 — 평타와 달리 「대상 없음」 하나로 둔다(옮기기 전과 같다).
        CCharacter* chosen = nullptr;
        switch (_combat.FindChosenTarget(zone, caster, which, targetActorId, def.aroundRadius, chosen))
        {
        case CCombatSystem::ChosenTarget::OK:
            _targets.push_back(chosen);
            break;
        case CCombatSystem::ChosenTarget::NOT_FOUND:
        case CCombatSystem::ChosenTarget::DEAD:
            return SkillReject::NO_TARGET;
        case CCombatSystem::ChosenTarget::OUT_OF_RANGE:
            return SkillReject::OUT_OF_RANGE;
        }
        break;
    }

    case SkillTarget::SELF:
        // 자기 자신 — 후보 목록(which)을 안 본다. 살아 있음은 1) 의 DEAD 검사가 봤다. 늘 하나라 NO_TARGET 이 안 난다
        _targets.push_back(caster);
        break;

    case SkillTarget::COUNT:
        break;   // 표 읽기가 막는다(SkillTable.cpp ⑶) — 여기 오지 않는다
    }

    return _targets.empty() ? SkillReject::NO_TARGET : SkillReject::COUNT;
}

SkillReject CSkillSystem::CheckMoveSpot(CZone* zone, CCharacter* caster, const SkillDef& def)
{
    if (def.effect != SkillEffect::MOVE)
        return SkillReject::COUNT;

    _moveSpotSet = false;
    // 대상은 하나 — 효과 move 는 target 종류만(표 읽기가 막는다 · SkillTable.cpp ⑸). SelectTargets 가 통과했으니 비지 않았다
    assert(_targets.size() == 1 && "move 는 target 종류(고른 대상 하나)만 — 표 읽기가 막는다");
    if (_targets.size() != 1)
        return SkillReject::NO_TARGET;
    const CCharacter* target = _targets.front();

    // 뒤 자리 — 시전자 → 대상 줄의 너머 4방향(SkillTable.h BehindTarget). 갈 수 있나는 대상 중심에서 잰다(벽에 붙은 큰 몸 대상의 뒤가 벽 건너편이면 막는다)
    const MoveSpot spot = BehindTarget(caster->_x, caster->_y, caster->_direction, target->_x, target->_y,
                                       caster->_bodyRadius, target->_bodyRadius, def.power);
    const LandCheck land = zone->CheckLanding(target->_x, target->_y, spot.x, spot.y);
    if (land != LandCheck::OK)
    {
        _gameMonitor._skill._moveBlocked[static_cast<int>(land)].Inc();   // 까닭마다 한 칸 — 합 = _rejected[BLOCKED](부른 쪽이 센다)
        return SkillReject::BLOCKED;
    }

    _moveSpot    = spot;
    _moveSpotSet = true;
    return SkillReject::COUNT;
}

void CSkillSystem::ApplyEffect(CZone* zone, CCharacter* caster, const SkillDef& def, int32_t hpBefore, uint64_t frame)
{
    switch (def.effect)
    {
    case SkillEffect::DAMAGE:
        // 공격값 = 시전 전 체력 × power% (내림). 방어력은 ApplyHit 가 뺀다(일반 공격과 같은 식)
        HitTargets(zone, caster, def, static_cast<int32_t>(static_cast<int64_t>(hpBefore) * def.power / 100), frame);
        break;

    case SkillEffect::DAMAGE_ATK:
        // 공격값 = 시전자 공격력(최종값) × power% (내림) — 체력이 식에 안 들어간다(몬스터·보스가 체력이 줄어도 같은 힘으로 친다).
        //   공격력 최종값은 RecalcStats 가 세운 칸이라 효과(이중공격)가 걸려 있으면 그 값이다. 방어력은 ApplyHit 가 뺀다
        //   × 12 ÷ 평타 간격(틱): 평타가 느린 몬스터는 표 공격력이 「한 입 × 간격 ÷ 12」로 커져 있다(표 attackSec — 초당 평타 피해를 맞춘 값).
        //   기술은 쿨타임이 따로라 그 공격력을 그대로 곱하면 간격만큼 세진다(도깨비 대장 20틱 → 둘레 치기 1.67배) — 기본 간격 한 입으로 되돌려 곱한다.
        //   사람 · 간격 칸이 빈 몬스터는 12 ÷ 12 라 값이 그대로다
        HitTargets(zone, caster, def, static_cast<int32_t>(static_cast<int64_t>(caster->Attack()->_attackPower) * def.power * static_cast<int64_t>(Combat::ATTACK_COOLDOWN_FRAMES)
                                                           / (100 * static_cast<int64_t>(Combat::CooldownOf(*caster->Attack())))), frame);
        break;

    case SkillEffect::BUFF:
    {
        // 대상(self · target · around_ally — 표 읽기가 막는다)마다 power 번 버프를 걸거나 되감는다(같은 번호는 시간만 다시 — 값·지속은 버프 표 몫).
        //   스탯 다시 세우기는 CBuffSystem 이 한다. ACTOR_BUFF 는 그 자리에서(CCombatHandler::OnBuffChanged) 나가고, 바뀐 스탯과 시전자 마력은
        //   표시만 남아 틱 끝 CStatSync 가 보낸다(OnCast 의 SELF_MP 도 같다). 와이어 = SKILL_CAST → 대상마다 (속도·묶임 변화 알림) → ACTOR_BUFF(사람만) → SKILL_EFFECT(self 제외)
        //   → (틱 끝) 바뀐 스탯 → ACTOR_MP. 이중공격 = SKILL_CAST → ACTOR_BUFF → (틱 끝) MY_STATS → ACTOR_MP.
        //   _hits 는 안 센다 — 「맞힌 수」는 피해 스킬 것이다. 걸린 수는 mmo_buff_applied_total·refreshed 가 센다.
        for (CCharacter* target : _targets)
        {
            _buff.Apply(target, def.power, _nowMs);
            if (def.target != SkillTarget::SELF)   // 자기에게만 거는 것은 시전이 곧 대상이다 — 와이어를 안 늘린다
                _events.OnSkillEffect(zone, caster, def, target);
        }
        break;
    }

    case SkillEffect::HEAL:
    {
        // 대상 자신의 최대 체력 기준 — 시전자 체력이 아니다. 후보는 살아 있는 사람뿐이다(CollectAllies · 시전자는 1) 의 DEAD 검사)
        //   이미 가득이어도 비용은 든다(거절하면 파티원 하나만 다친 때 못 쓰는 기술이 된다)
        for (CCharacter* target : _targets)
        {
            assert(target->Health() != nullptr && "회복 대상은 사람이다");
            CHealthComponent& h = *target->Health();
            const int64_t amount = static_cast<int64_t>(h.MaxHp()) * def.power / 100;
            h.Heal(amount < 1 ? 1 : static_cast<int32_t>(amount));
            _events.OnHealed(target);
            _events.OnSkillEffect(zone, caster, def, target);
        }
        break;
    }

    case SkillEffect::REVIVE:
        // 되살리기 — 직접 깔지 않고 알린다. 몬스터의 시전은 관리자의 판단 순회 안이라 여기서 깔면 순회가 깨지고,
        //   이 층은 관리자를 모른다(헤더 [계층 경계]). 대상(self)은 안 쓴다 — 누구를 맞히는 스킬이 아니다. _hits 도 안 센다(되살린 수는 관리자가 센다)
        _events.OnRevive(zone, caster, def.power);
        break;

    case SkillEffect::MOVE:
        // 옮기기 — 자리는 효과 전에 CheckMoveSpot 이 정하고 봤다. 옮기기 · 저장 표시 · 알림은 받는 쪽(배치)이다(헤더 [계층 경계]).
        //   _hits 는 안 센다(피해 스킬 몫) — 옮긴 수는 받는 쪽이 센다(_moves). 자리는 이 호출 안에서만 산다 — 쓰고 바로 지운다
        if (!_moveSpotSet)
        {
            SLOG_ERROR("[Skill] 이동 자리 없이 효과 — CheckMoveSpot 을 안 거침 (스킬 {})", def.skillId);
            assert(false && "이동 스킬이 CheckMoveSpot 을 안 거치고 효과에 왔다");
            break;
        }
        _events.OnSkillMove(zone, caster, def, _moveSpot.x, _moveSpot.y, _moveSpot.face);
        _moveSpotSet = false;
        break;

    case SkillEffect::COUNT:
        break;   // 표 읽기가 막는다 — 여기 오지 않는다
    }

    _targets.clear();   // 해제된 몬스터를 가리키는 칸을 남기지 않는다
}

void CSkillSystem::HitTargets(CZone* zone, CCharacter* caster, const SkillDef& def, int32_t attackValue, uint64_t frame)
{
    // ★ 다 고른 뒤 하나씩 — 몬스터가 죽으면 ApplyHit 안(OnDeath)에서 해제되고 섹터 목록에서 빠진다.
    //   버퍼의 그 칸은 이 뒤로 안 읽는다(한 대상은 한 번만 맞는다).
    //   맞힌 수는 시전자 종류로 갈라 센다(UseSkill 의 시전·거절과 같은 몫)
    Counter* hits = IsMonsterCaster(caster) ? _gameMonitor._skill._monsterHits : _gameMonitor._skill._hits;
    for (CCharacter* target : _targets)
    {
        hits[def.index].Inc();   // 맞힌 대상마다 1 — ApplyHit 앞에서 센다(몬스터면 그 안에서 해제된다). 칸 = 표의 안쪽 순번
        _combat.ApplyHit(zone, caster, target, attackValue, frame);
    }
}

#endif // USE_SKILL
