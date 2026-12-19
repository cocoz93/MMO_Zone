// ==========================================================================
// SkillSystem — 스킬 쓰기 규칙 (USE_SKILL)
//
// [책임]
//  - 스킬 한 번: 시전자 검사 → 대상 고르기 → 시전 전 체력 잡기 → 비용(체력·마력) 떼기·쿨타임 → 시전 알림 → 효과
//  - 그 과정에서 정한 것(시전·거절 사유·맞힌 수)을 지표(CGameMonitor)로 센다 — CCombatSystem·CItemSystem 과 같은 꼴
//  - 보내기는 하지 않는다 — 시전은 ISkillEvents 로 알리고, 피해·죽음·보상은 CCombatSystem::ApplyHit 가 ICombatEvents 로,
//    지속 효과(걸림·되감김)는 CBuffSystem::Apply 가 IBuffEvents 로 알린다. 되살리기는 ISkillEvents::OnRevive 로 넘긴다(깔기는 몬스터 관리자).
//    거절은 알림이 아니라 돌려주는 값이다(CItemSystem::UseItem 꼴) — 게임 서버가 와이어 SkillFail 로 바꿔 보낸다
//
// [세 칸] 정의 = 스킬 표(CSkillTable — 기획 데이터) · 진행 = 캐릭터마다의 쿨타임·마력·걸린 버프(공격 컴포넌트의 쿨타임·마력 · 효과 컴포넌트 — CharacterComponents.h) · 규칙 = 여기
//   (버프의 규칙은 CBuffSystem — 여기는 걸기만 부른다)
//
// [시전자] CCharacter 다 — 사람도 몬스터(보스)도 같은 규칙으로 쓴다(10-11). 일반 공격(CCombatSystem::PerformAttack)과 같은 꼴.
//   종류로 갈리는 것은 대상 후보 하나뿐이다(SelectTargets). 몬스터가 스킬을 부르는 곳은 CMonsterManager::Think 다(MonsterAI 가 규칙 표에서 고른 번호 — 10-13).
//
// [두 축] 스킬마다 다른 것은 숫자뿐이라 클래스를 스킬마다 두지 않는다. 코드로 늘어나는 것은 둘이다 —
//   대상 종류(SkillTarget → SelectTargets) · 효과 종류(SkillEffect → ApplyEffect). 새 종류 = 그 축의 case 하나.
//   옮기기(MOVE · 12-16)만 효과 전에 하나를 더 본다 — 갈 자리(CheckMoveSpot · BLOCKED). 「뒤」가 대상에 달려 대상 고르기 뒤 · 비용 앞이다.
//
// [비용은 마지막에] 체력·마력·쿨타임은 대상 확인까지 모든 검사를 지난 뒤에만 뗀다 — 거절이면 아무것도 안 바뀐다.
//   시전 시간이 있는 스킬(12-09)은 이 「마지막」이 다 외운 틱이다 — 시작 검사 → 외우는 중(공격 컴포넌트 _cast) → 끝 검사 → 떼기 · 효과(FinishCast).
//   끊기면(CancelCast — 걸음 · 평타 · 쓰러짐 · 떠남) 아무것도 안 뗀다. 틱이 훑는 목록은 받는 쪽이 세션 번호로 든다(CCombatHandler::TickCasts).
//   게임 로직이 한 스레드라 검사와 떼기 사이에 끼어드는 일이 없다. 재료가 생겨도 같은 자리에서 뗀다.
//
// [계층 경계]
//  CCharacter·CZone(넘겨받아 전투에 건네고, 이동 스킬의 갈 자리만 묻는다 — CheckLanding · 12-16)·스킬 표·CCombatSystem·CBuffSystem·CGameMonitor 를 안다. 세션·패킷·CGameServer 는 모른다.
//  객체는 CGameServer 가 멤버로 든다 — CCombatSystem·CBuffSystem 을 참조로 받으므로 그 뒤에 선언한다(멤버는 선언 순서로 세워진다).
// ==========================================================================
#pragma once

#include <Identity/GameIds.h>
#include <cstdint>
#include <vector>

#include "BuildConfig.h"   // USE_SKILL — 안 읽으면 아래 #if 가 조용히 0 이 된다
#include "CharacterComponents.h"   // CAttackComponent::SkillBookEntry — CheckCaster 가 기술 목록 항목을 돌려준다(중첩 타입은 앞선 선언으로 못 쓴다)
#include "SkillTable.h"            // MoveSpot — 이동 스킬이 갈 자리를 값으로 든다(_moveSpot) · Direction(OnSkillMove)

#if USE_SKILL

class CZone;
class CCharacter;
class CHealthComponent;
class CGameDataFiles;
class CGameMonitor;
class CCombatSystem;
class CBuffSystem;
struct SkillDef;

// 스킬 거절 사유 — 열거 순서가 곧 확인 순서다(여럿이 겹치면 먼저 걸린 하나로 답한다). 통과 = COUNT.
//   이 층의 어휘다 — 와이어 SkillFail(Protocol.h)로 바꾸는 건 게임 서버다(UseItemReject 와 같은 꼴, 10-06 아키텍처 전수검사 7번).
//   그래서 확인 순서 자리에 새 사유를 끼워도 된다(와이어 쪽은 끝에만 붙인다).
enum class SkillReject : uint8_t
{
    BAD_SKILL,   // 표에 없는 번호(0 · 상한 밖 포함)
    NOT_FOR_CASTER,   // 표에는 있지만 이 시전자 종류의 스킬이 아니다(사람이 몬스터 스킬을 · 몬스터가 사람 스킬을 — SkillDef::user). 와이어로는 BAD_SKILL 값(사람 눈에는 없는 스킬)
    DEAD,        // 죽어 있다
    CASTING,     // 다른 주문을 외우는 중이다(12-09) — 시전 시간이 있는 스킬을 외우는 동안 스킬은 다 거절(같은 스킬을 다시 눌러도). 물약 · 평타는 이 규칙 밖
    COOLDOWN,    // 아직 쿨타임이다
    LOW_HP,      // 체력을 떼고 나면 1 미만이 된다 — 자기 스킬로는 안 죽는다
    LOW_MP,      // 마력이 비용보다 적다(몬스터는 마력이 0 이라 마력 드는 스킬이면 늘 여기 — 그래서 몬스터 스킬 표 읽기가 costMp 0 만 받는다)
    OUT_OF_RANGE,// 대상 지정 기술의 대상이 사거리 밖이다(11-03)
    NO_TARGET,   // 맞을 상대가 없다(사람이 쓰면 몬스터만, 몬스터가 쓰면 사람만 맞는다)
    BLOCKED,     // 갈 자리가 못 가는 칸이다 — 이동 스킬만(CheckMoveSpot · 12-16). 대상을 고른 뒤에 본다(「뒤」는 대상이 있어야 정해진다)
    COUNT
};

// 외우던 주문이 끊긴 까닭(12-09) — 지표 라벨 · 알림에 싣는다. 와이어 SkillCancel(Protocol.h)로 바꾸는 건 게임 서버다(LEFT 는 와이어에 없다 — 안 보낸다).
//   맞는 것으로는 안 끊긴다(skill-cast-time-plan.md 「정한 규칙」 — 끊기는 나중에 기절 · 속박 같은 전용 스킬로).
enum class CastCancel : uint8_t
{
    MOVE,        // 걸었다 — 이동 시작(CMoveHandler::RecvMoveStart) · 걷는 채로 외우기 시작한 주문(CCombatHandler::TickCasts 가 걷는 중이면 끊는다)
    ATTACK,      // 평타를 눌렀다(CCombatHandler::RecvAttack)
    DEAD,        // 쓰러졌다(CCombatHandler::OnDeath)
    END_CHECK,   // 다 외운 순간의 검사에서 걸렸다(CSkillSystem::FinishCast — 그새 대상이 쓰러졌거나 멀어졌다 · 마력이 모자라다 …)
    LEFT,        // 존을 떠났다 · 게임을 나갔다(CGameServer::OnLeavingZone · OnLeavingGame) — 주변은 DELETE 를 받으니 안 보낸다
    COUNT
};

// 스킬이 일을 할 때 부르는 알림 — CCombatHandler 가 구현한다(패킷 조립·송신 — 게임 서버 나누기 9 단계). ICombatEvents 와 같은 꼴.
//   ★ 순수 가상이라 하나를 빠뜨리면 컴파일이 안 된다.
class ISkillEvents
{
public:
    virtual ~ISkillEvents() = default;

    // 시전했다 — 비용(체력·마력·쿨타임)을 뗀 뒤, 효과를 적용하기 "전"에 온다.
    //   → S2C_SKILL_CAST(주변). 줄어든 체력(주변)·마력(시전자 본인만 — 사람일 때)은 표시만 하고 틱 끝 CStatSync 가 보낸다.
    //   ★ 효과(피해·죽음·보상)는 이 뒤에 ICombatEvents 로 따로 온다 — 와이어 순서가 시전 → 피해 → (틱 끝) 시전자 체력·마력이다.
    //     지속 효과는 IBuffEvents 로 온다 — 시전 → ACTOR_BUFF → (틱 끝) 시전자 체력·공격력·마력.
    virtual void OnCast(CZone* zone, CCharacter* caster, const SkillDef& def) = 0;

    // ── 시전 시간이 있는 스킬(SkillDef::castFrames > 0 · 12-09) — 위 OnCast 한 번이 셋으로 나뉜다 ──
    // 외우기 시작했다 — 시작 검사(시전자 · 대상)를 지났고 아무것도 안 뗐다. → S2C_SKILL_CAST(주변 — 지금과 같은 장. 화면은 표의 castMs 만큼 그림을 늘린다)
    //   받는 쪽은 시전자를 틱이 훑을 목록에 넣는다(CCombatHandler::TickCasts — endFrame 이 되면 CSkillSystem::FinishCast 를 부른다).
    virtual void OnCastStart(CZone* zone, CCharacter* caster, const SkillDef& def) = 0;

    // 다 외웠다 — 끝 검사를 지나 비용을 뗐고, 효과를 적용하기 "전"이다. 방송은 없다(시작 때 SKILL_CAST 가 이미 갔다) — 비용 표시만(OnCast 의 뒤 절반)
    virtual void OnCastDone(CZone* zone, CCharacter* caster, const SkillDef& def) = 0;

    // 끊겼다 — 아무것도 안 뗐다. → S2C_SKILL_CANCEL(주변 — 본인 화면은 쿨타임 표시를 지운다). LEFT 면 안 보낸다.
    //   END_CHECK 의 사유(SkillFail)는 FinishCast 가 돌려주는 값이다 — 본인에게 SKILL_FAIL 은 부른 쪽(CCombatHandler::TickCasts)이 보낸다.
    virtual void OnCastCancel(CCharacter* caster, int32_t skillId, CastCancel reason) = 0;

    // 되살려라 — 효과 REVIVE(시전 알림 뒤). 이 존에서 죽은 monsterId 를 빈 점 수만큼 되살리는 일을 받는 쪽이 존의 몬스터 관리자에 요청한다
    //   (CMonsterManager::RequestRevive — 깔기는 다음 틱). 이 층은 몬스터 관리자를 모른다([계층 경계]) — 그래서 알림이다.
    //   몬스터를 끈 빌드에선 받는 쪽이 아무것도 안 한다(되살리기 줄은 user=monster 라 몬스터가 없으면 아무도 안 쓴다).
    virtual void OnRevive(CZone* zone, CCharacter* caster, int32_t monsterId) = 0;

    // 옮겨라 — 효과 MOVE(시전 알림 뒤 · 12-16 검사 이동기). 자리 · 바라볼 쪽은 이 층이 정했고 갈 수 있는지도 봤다(CheckMoveSpot).
    //   옮기기 · 저장 표시 · 알림은 받는 쪽(CPlayerPlacement::MoveWithinZone) — 이 층은 배치를 모른다([계층 경계]). 시전자는 사람뿐이다(표 읽기가 막는다)
    virtual void OnSkillMove(CZone* zone, CCharacter* caster, const SkillDef& def, float x, float y, Direction face) = 0;

    // 피해가 없는 효과가 이 대상에게 났다(회복 · 남에게 건 버프) → 대상 주변에 S2C_SKILL_EFFECT. 자기에게만 거는 버프는 안 온다.
    virtual void OnSkillEffect(CZone* zone, CCharacter* caster, const SkillDef& def, CCharacter* target) = 0;

    // 회복했다 → 틱 끝 스탯 알림(체력 — 본인 + 주변)
    virtual void OnHealed(CCharacter* target) = 0;
};

class CSkillSystem
{
public:
    // 표는 게임 서버가 든 것을 참조한다 — 기동 때 LoadGameDataFiles 가 채운 뒤에만 부른다.
    CSkillSystem(const CGameDataFiles& tables, CGameMonitor& gameMonitor, CCombatSystem& combat, CBuffSystem& buff, ISkillEvents& events, const int64_t& nowMs);

    // 몬스터의 기술 선택과 실제 시전이 같은 시각으로 쿨타임을 판정한다.
    int64_t NowMs() const { return _nowMs; }

    // 스킬 한 번 — 통과면 COUNT(비용을 떼고 효과까지 냈다), 아니면 거절 사유(아무것도 안 바뀌었다).
    //   skillId 는 와이어에서 온 값 그대로 넣어도 된다(표에 없으면 BAD_SKILL). frame = CGameServer::_frameCount.
    //   targetActorId = 대상 지정 기술(SkillTarget::TARGET)의 대상 — 와이어 값 그대로 넣어도 된다(SelectTargets 가 다시 본다). 다른 기술은 안 본다.
    //   시전 시간이 있는 스킬(castFrames > 0)이면 통과 = 「외우기 시작」이다 — 시작 검사(1 · 2)만 하고 시전 중으로 적은 뒤 OnCastStart(비용 · 효과는 FinishCast).
    SkillReject UseSkill(CZone* zone, CCharacter* caster, int32_t skillId, uint64_t frame, ActorId targetActorId = NO_ACTOR);

    // 다 외웠다(12-09) — 부르는 쪽(CCombatHandler::TickCasts)이 frame >= _cast.endFrame 인 시전자에게 한 번 부른다.
    //   시전 중 표시를 지우고 1 · 2 를 다시 본 뒤(그새 바뀌었을 수 있다 — 대상이 쓰러짐 · 멀어짐 · 마력) 통과면 떼기 → OnCastDone → 효과, COUNT.
    //   걸리면 아무것도 안 떼고 OnCastCancel(END_CHECK) — 돌려준 사유를 부른 쪽이 본인에게 SKILL_FAIL 로 보낸다.
    SkillReject FinishCast(CZone* zone, CCharacter* caster, uint64_t frame);

    // 주문 끊기(12-09) — 외우는 중이 아니면 아무것도 안 한다(그래서 끊는 자리는 묻지 않고 부른다 · 두 번 불러도 무해).
    //   끊는 자리마다 사유가 다르다(CastCancel 주석) — 지표는 사유마다 한 칸이라 한 자리를 빠뜨리면 그 칸이 0 으로 남는다.
    void CancelCast(CCharacter* caster, CastCancel reason);

private:
    // 1) 시전자 — 번호·가진 기술인가·생사·외우는 중인가·쿨타임·체력·마력. 통과면 COUNT 이고 outDef 에 스킬, outEntry 에 시전자 기술 목록의 그 항목
    //    (4) 가 쿨타임을 거기에 건다), outHpCost 에 뗄 체력(4) 가 그대로 뗀다).
    //    뗄 마력은 표 값 그대로(SkillDef::costMp)라 따로 돌려주지 않는다.
    //    시전자의 컴포넌트(체력·공격)은 UseSkill 이 입구에서 한 번 꺼내 넘긴다. 공격 컴포넌트가 const 가 아닌 까닭은 항목을 돌려주려고다(검사는 아무것도 안 바꾼다).
    SkillReject CheckCaster(const CHealthComponent& health, CAttackComponent& attack,
                            int32_t skillId, const SkillDef*& outDef,
                            CAttackComponent::SkillBookEntry*& outEntry, int32_t& outHpCost) const;

    // 3~6) 통과한 시전의 뒤 절반 — 시전 전 체력 → 떼기 · 쿨타임 → 시전 알림 → 효과. 바로 나가는 스킬(UseSkill)과 다 외운 주문(FinishCast)이 같이 쓴다.
    //   chanted = 다 외운 주문(시작 때 SKILL_CAST 가 갔다 → OnCastDone) · 아니면 OnCast(방송 + 비용 표시)
    void Resolve(CZone* zone, CCharacter* caster, CHealthComponent& health, CAttackComponent& attack, const SkillDef& def,
                 CAttackComponent::SkillBookEntry& entry, int32_t hpCost, uint64_t frame, bool chanted);

    // 2) 대상 축 — _targets 를 채운다. 하나도 없으면 NO_TARGET, 있으면 COUNT.
    SkillReject SelectTargets(CZone* zone, CCharacter* caster, const SkillDef& def, ActorId targetActorId);

    // 2-1) 갈 자리 — 효과 MOVE 만(다른 효과는 바로 COUNT). 고른 대상의 뒤(BehindTarget)를 세어 존에 묻고(CZone::CheckLanding)
    //   못 가면 BLOCKED(까닭은 지표 _moveBlocked 칸마다), 가면 _moveSpot 에 적고 COUNT. 대상을 고른 뒤 · 비용 전 — 거절이면 아무것도 안 뗀다.
    //   시작 검사(UseSkill)와 끝 검사(FinishCast)가 같이 부른다 — 외우는 동안 대상이 움직였으면 끝에서 그때 자리로 다시 잰다.
    SkillReject CheckMoveSpot(CZone* zone, CCharacter* caster, const SkillDef& def);

    // 6) 효과 축 — _targets 에 효과를 내고 버퍼를 비운다. hpBefore = 비용을 떼기 전 체력(피해 식의 바탕).
    void ApplyEffect(CZone* zone, CCharacter* caster, const SkillDef& def, int32_t hpBefore, uint64_t frame);

    // 피해 효과 둘(DAMAGE · DAMAGE_ATK)이 같이 쓰는 몸 — 공격값만 효과마다 다르고 맞히는 방식은 같다(맞힌 수를 세고 ApplyHit).
    void HitTargets(CZone* zone, CCharacter* caster, const SkillDef& def, int32_t attackValue, uint64_t frame);

    const CGameDataFiles& _tables;
    CGameMonitor&         _gameMonitor;
    CCombatSystem&        _combat;   // 대상 찾기(FindFrontTarget · CollectCandidates)와 맞힌 뒤 처리(ApplyHit)를 일반 공격과 같이 쓴다
    CBuffSystem&          _buff;     // 지속 효과 걸기(Apply) — 효과 축 BUFF_* 가 부른다. 스탯 다시 세우기·알림은 그쪽 몫
    ISkillEvents&         _events;
    const int64_t&        _nowMs;   // 게임 루프의 단조 시각

    // 대상 버퍼 — 다 고른 뒤 하나씩 적용한다(섹터 목록을 도는 중에 맞히면 죽은 몬스터가 목록에서 빠져 순회가 깨진다).
    //   멤버로 두고 재사용한다(시전마다 할당하지 않게). 적용 뒤 비운다 — 해제된 몬스터를 가리키는 칸을 남기지 않는다.
    std::vector<CCharacter*> _targets;

    // 이동 스킬이 갈 자리 — CheckMoveSpot 이 적고 ApplyEffect(MOVE)가 쓰고 지운다. 한 호출(UseSkill · FinishCast) 안에서만 산다 —
    //   한 틱에 여러 사람이 시전하면 덮이므로 틱 너머로 들지 않는다(외우기 시작 · FinishCast 첫머리에서 지운다).
    //   그래서 끝 검사에서 CheckMoveSpot 을 빠뜨리면 「안 옮겨짐 + 오류 로그」로 드러난다(ApplyEffect).
    MoveSpot _moveSpot{};
    bool     _moveSpotSet = false;
};

#endif // USE_SKILL
