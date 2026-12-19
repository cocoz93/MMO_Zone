#include "StatSystem.h"

#if USE_COMBAT

#include "Player.h"          // 레벨·경험치·스탯 필드 · 착용 칸(가방)
#include "Monster.h"         // USE_MONSTER — 몬스터 바탕은 표 행(_def). 헤더 안에서 스스로 토글을 본다
#include "MonsterTable.h"    // USE_MONSTER — MonsterDef 의 칸(maxHp·attack·defense)
#include "GameDataFiles.h"   // 레벨 표 · 아이템 표(무기 몫)
#include "GameMonitor.h"     // 레벨업·보정 지표
#include <Common/ErrorLog.h>
#include <cassert>           // 몬스터를 끈 빌드에 몬스터 종류가 오는 일은 없다
#include <cstdint>           // INT32_MAX — std::numeric_limits::max 는 윈도 헤더의 max 매크로에 먹힌다

CStatSystem::CStatSystem(const CGameDataFiles& tables, CGameMonitor& gameMonitor, IStatEvents& events)
    : _tables(tables)
    , _gameMonitor(gameMonitor)
    , _events(events)
{
}

namespace
{
    // 알림을 가르는 값 여섯 — 세우기 전후로 한 번씩 읽어 견준다. NPC 는 컴포넌트가 없어 전부 0(BuildStats 가 단언으로 막는다 — Release 에선 그냥 돌아가 전후 모두 0, 알림 없음).
    struct StatValues
    {
        int32_t hp = 0, maxHp = 0, attack = 0, defense = 0, mp = 0, maxMp = 0;
    };

    StatValues ReadStats(const CCharacter& c)
    {
        StatValues v;
        if (const CHealthComponent* h = c.Health())
        {
            v.hp      = h->Hp();
            v.maxHp   = h->MaxHp();
            v.defense = h->Defense();
        }
        if (const CAttackComponent* a = c.Attack())
        {
            v.attack = a->_attackPower;
#if USE_SKILL   // 마력 칸은 스킬 토글 소유다(CharacterComponents.h) — 끈 빌드에선 0 그대로(12-16 스킬 끈 빌드가 여기서 안 지어졌다)
            v.mp     = a->Mp();
            v.maxMp  = a->MaxMp();
#endif
        }
        return v;
    }

    uint8_t DiffStats(const StatValues& b, const StatValues& a)
    {
        uint8_t changed = 0;
        if (b.hp != a.hp || b.maxHp != a.maxHp)              changed |= StatChange::AROUND_HP;
        if (b.attack != a.attack || b.defense != a.defense)  changed |= StatChange::SELF_STATS;
        if (b.mp != a.mp || b.maxMp != a.maxMp)              changed |= StatChange::SELF_MP;
        return changed;
    }

    // 스탯 하나에 모인 수정치 — 걸린 버프를 다 돈 합·곱
    struct StatMods
    {
        int64_t add = 0;   // add 합
        int64_t pct = 0;   // pct 합
        int64_t mul = 1;   // mul 곱 — 넘치지 않게 INT32_MAX 에서 멈춘다
    };

    void CollectMods(const BuffDef& def, StatMods (&out)[static_cast<int>(BuffStat::COUNT)])
    {
        for (int32_t i = 0; i < def.modCount; ++i)
        {
            const BuffMod& mod = def.mods[i];
            StatMods& s = out[static_cast<int>(mod.stat)];
            switch (mod.kind)
            {
            case BuffModKind::ADD: s.add += mod.value; break;
            case BuffModKind::PCT: s.pct += mod.value; break;
            case BuffModKind::MUL: s.mul = (s.mul * mod.value > INT32_MAX) ? INT32_MAX : s.mul * mod.value; break;
            case BuffModKind::COUNT: break;   // 표 읽기가 막는다 — 여기 오지 않는다
            }
        }
    }

    // 순서 고정 — 바탕 + 장비 → add 합 → pct 합(내림) → mul 곱. int64 로 세고 [lowest, INT32_MAX] 로 자른다.
    //   넘침 — 값 2^31 미만 · add 합 1600만 · pct 합 16000 이라 pct 까지 int64 안이고, mul 앞에서 값을 자르므로 2^31 × 2^31 도 안이다.
    int32_t ApplyMods(int32_t base, const StatMods& m, int32_t lowest)
    {
        int64_t v = (static_cast<int64_t>(base) + m.add) * (100 + m.pct) / 100;
        if (v > INT32_MAX)
            v = INT32_MAX;
        v *= m.mul;
        if (v > INT32_MAX)
            v = INT32_MAX;
        return (v < lowest) ? lowest : static_cast<int32_t>(v);
    }
}

// 세우고 → 전후를 견줘 바뀐 몫만 알린다. 보내기는 받는 쪽(CStatSync)이 틱 끝에 한 번 — 한 틱에 여러 번 세워도 한 장씩이다.
void CStatSystem::RecalcStats(CCharacter* character, bool refill)
{
    const StatValues before = ReadStats(*character);
    BuildStats(character, refill);
    // GM 동안 가득 채울 일(레벨업 · 직업 고르기)이 왔으면 끌 때도 가득이다 — 켜기 전 값(SetGmMode)에 묶으면 GM 이 아니었어도 받았을 채움을 잃는다
    //   (11-25 g1_gm 실측: 켠 채 레벨 10 → 11 이 끈 뒤 1520/1600 으로 남았다). 「가득」은 최대치 이상 아무 값 — 끌 때 깎기가 안 걸린다
    if (refill)
    {
        if (CPlayer* player = As<CPlayer>(character); player != nullptr && player->_gmMode)
        {
            player->_gmHpBefore = INT32_MAX;
            player->_gmMpBefore = INT32_MAX;
        }
    }
    const uint8_t changed = DiffStats(before, ReadStats(*character));
    if (changed != 0)
        _events.OnStatsChanged(character, changed);
}

// GM 모드 — 켤 때 적고 끌 때 그 값을 넘지 않게(헤더). 전후 비교는 RecalcStats 와 같은 한 번.
void CStatSystem::SetGmMode(CPlayer* player, bool on)
{
    assert(!player->_health.IsDead() && "쓰러진 채 GM 을 바꿈 — 부르는 쪽이 거절한다");
    const StatValues before = ReadStats(*player);
    if (on)
    {
        player->_gmHpBefore = player->_health.Hp();
#if USE_SKILL
        player->_gmMpBefore = player->_attack.Mp();
#endif
    }
    player->_gmMode = on;
    BuildStats(player, on);   // 켜기 = 가득 채움 · 끄기 = 레벨 표 최대치를 넘은 몫만 깎음(RecalcStats 를 안 거쳐 위 「가득」 표시가 안 선다)
    if (!on)
    {
        // 켜기 전 값보다 많으면 그 값으로 — RestoreHp · RestoreMp 의 규칙(0 이하 · 최대 초과 = 가득)에 안 걸린다:
        //   켜기 전 체력은 산 채라 1 이상이고, 여기 오는 것은 지금 값(최대 이하)보다 작을 때뿐이다. 마력 0 은 그대로 0
        if (player->_health.Hp() > player->_gmHpBefore)
            player->_health.RestoreHp(player->_gmHpBefore);
#if USE_SKILL
        if (player->_attack.Mp() > player->_gmMpBefore)
            player->_attack.RestoreMp(player->_gmMpBefore);
#endif
    }
    const uint8_t changed = DiffStats(before, ReadStats(*player));
    if (changed != 0)
        _events.OnStatsChanged(player, changed);
}

// ==========================================================================
// 스탯 — 최대 체력·공격력·방어력을 세우는 한 곳
//   공격력·방어력은 최종값을 필드에 둔다(Character.h [전투 스탯]). 때리는 경로는 필드만 읽는다.
//   순서 = 바탕(종류로 갈림) → 장비(플레이어) → 지속 효과(공통 — 버프 표의 수정 항목). 효과를 맨 뒤에 두는 까닭 — 장착이 이 함수를 다시 부르는데,
//   효과가 앞에 있으면 무기를 바꾸는 순간 효과가 사라진다.
//   플레이어 바탕은 레벨 표 하나다 — 표는 전투(USE_COMBAT)가 켜지면 늘 읽는다(경험치를 꺼도 1레벨 줄은 바탕 스탯이라 필요).
//   코드 상수(CHARACTER_DEFAULT_*)는 10-06 에 없앴다 — 표와 두 벌이었고, 전투를 끈 빌드는 스탯을 안 보낸다(WriteSnapshot 0).
//   몬스터 바탕은 몬스터 표 행(_def) — 생성자(Monster.cpp)가 넣는 것과 같은 복사다(식이 아니라 복사라 두 곳에 둔다, 10-12).
//   효과가 풀릴 때 돌아갈 「바탕」이 여기서 다시 선다 — 생성자 값을 필드에 두고 거기서 곱하면 풀 때 나눌 수밖에 없고, 그건 반올림이 남는다.
// ==========================================================================
void CStatSystem::BuildStats(CCharacter* character, bool refill)
{
    // ── 1) 바탕 — 종류마다 표가 다르다. 경우가 둘이라 switch 다(하나가 나머지를 삼키지 않게) ──
    int32_t baseSpeed = character->_speed;   // 속도 바탕 — 사람·몬스터만 세운다(아래). 버프가 없으면 이 값이 그대로 지금 속도다
    switch (character->_kind)
    {
    case CharacterKind::PLAYER:
    {
        CPlayer* player = As<CPlayer>(character);
        const CLevelTable& table = _tables.Level();
        CHealthComponent& health = player->_health;
        CAttackComponent& attack = player->_attack;
        baseSpeed = player->_gmMode ? CPlayer::GM_SPEED : player->_baseSpeed;
        health.SetMaxHp(table.MaxHp(player->_job, player->_level));
        attack._attackPower = table.AttackPower(player->_job, player->_level);
        attack._attackRange = _tables.Jobs().AttackRange(player->_job);   // 근접(0)·원거리 — 레벨·장비·효과가 안 바꾼다. 직업을 고르면 이 함수가 다시 불려 따라온다
        health.SetDefense(table.Defense(player->_job, player->_level));
        // GM 모드(운영자 /gm) — 최대 체력·공격력의 바탕만 GM 값으로 바꾼다. 방어력·마력은 레벨 표 그대로,
        //   장비 몫·지속 효과는 아래에서 그 위에 그대로 얹는다(끼우거나 효과가 걸려도 GM 이 안 풀린다).
        if (player->_gmMode)
        {
            health.SetMaxHp(CPlayer::GM_MAX_HP);
            attack._attackPower = CPlayer::GM_ATTACK;
        }
#if USE_SKILL
        attack.SetMaxMp(table.MaxMp(player->_job, player->_level));   // 장비 몫(max_mp)은 아래 USE_EQUIP 블록이 더한다
#endif

#if USE_EQUIP
        // 착용 칸의 몫 — 칸 다섯마다 아이템 표 mods(장비는 add 만 · 표 읽기가 막는다)를 능력치마다 합해 바탕에 더한다(12-17 보호구 · 장신구).
        //   표에서 사라진 번호(패치로 지운 아이템)는 더하지 않는다 — 불러오기가 이미 건너뛰므로 평소엔 안 닿는다.
        //   합은 int64 로 세고 더한 뒤 자른다(ApplyMods — 공격력 · 방어력 · 최대 마력 0 · 최대 체력 · 속도 1 아래로 안 간다). 음수 add 장비도 표는 받는다.
        //   이 블록이 아래 2) 지속 효과보다 앞이다 — 순서 = 바탕 → 장비 → 버프(사용자 결정 · 버프 배수가 장비 몫까지 곱한다)
        {
            static_assert(static_cast<int>(BuffStat::COUNT) == 6, "BuffStat 을 늘렸으면 장비 몫에도 그 스탯의 줄을 넣을 것");
            StatMods equip[static_cast<int>(BuffStat::COUNT)];   // add 만 쓴다(pct 0 · mul 1 그대로)
            for (int w = 0; w < INVENTORY_WORN_SLOTS; ++w)
            {
                const Item& worn = player->_inventory.At(WornIndexOf(static_cast<EquipSlot>(w)));
                if (worn.itemId == 0)
                    continue;
                if (const ItemDef* def = _tables.Item().Find(worn.itemId))
                {
                    for (int32_t m = 0; m < def->modCount; ++m)
                        equip[static_cast<int>(def->mods[m].stat)].add += def->mods[m].value;
                }
#if USE_ENHANCE
                // 강화 몫 — 무기 칸만(사용자 결정 12-17 · 보호구는 강화가 막히고, DB 를 손으로 고쳐 단계가 붙은 보호구도 여기서 안 더한다).
                //   가방에 든 장비는 안 더한다(장비 강화 설계 0절). 표의 attack 은 그 단계의 누적값이다(EnhanceTable.h)
                if (static_cast<EquipSlot>(w) == EquipSlot::WEAPON)
                    equip[static_cast<int>(BuffStat::ATTACK)].add += _tables.Enhance().AttackAt(worn.enhance);
#endif
            }
            attack._attackPower = ApplyMods(attack._attackPower, equip[static_cast<int>(BuffStat::ATTACK)], 0);
            health.SetDefense(ApplyMods(health.Defense(), equip[static_cast<int>(BuffStat::DEFENSE)], 0));
            health.SetMaxHp(ApplyMods(health.MaxHp(), equip[static_cast<int>(BuffStat::MAX_HP)], 1));   // 최대 체력 0 이면 살아 있을 수 없다
#if USE_SKILL
            attack.SetMaxMp(ApplyMods(attack.MaxMp(), equip[static_cast<int>(BuffStat::MAX_MP)], 0));
#endif
            baseSpeed = ApplyMods(baseSpeed, equip[static_cast<int>(BuffStat::MOVE_SPEED)], 1);   // 속도 바탕에 얹는다 — 바뀌면 끼우기 처리(CItemHandler::ApplyEquip)가 주변에 알린다
        }
#endif
        break;
    }

    case CharacterKind::MONSTER:
    {
#if USE_MONSTER
        // 몬스터 표 행 — 생성자가 넣은 것과 같은 값(Monster.cpp 생성자와 서로 가리킨다). 마력은 안 건드린다(몬스터는 마력 0 — 몬스터 스킬은 비용 0 만 허용한다, MonsterSkillTable.h).
        //   보스의 자기 버프(격노)가 이 분기를 탄다 — 효과가 걸리면 이 바탕에서 다시 세우고 배수를 곱한다(공격력 10 → 20 → 풀리면 10, 10-14 실서버로 확인).
        CMonster* monster = As<CMonster>(character);
        const MonsterDef& def = monster->_def;
        monster->_health.SetMaxHp(def.maxHp);
        monster->_attack._attackPower = def.attack;
        monster->_health.SetDefense(def.defense);
        baseSpeed = def.speed;
#else
        assert(false && "몬스터를 끈 빌드에 몬스터가 있을 수 없다");
#endif
        break;
    }

    case CharacterKind::NPC:
        // NPC 는 스탯이 없다(컴포넌트가 없다 — 맞지도 때리지도 않는다). 스탯을 세우는 자리(입장 · 레벨업 · 장비 · GM · 효과)는 NPC 를 안 받는다.
        //   여기 닿으면 부르는 쪽 잘못이다 — 아래 공통 꼬리가 컴포넌트를 꺼내기 전에 돌아간다(Release 에서 널 역참조로 죽지 않게).
        assert(false && "NPC 의 스탯을 세움 — 부르는 쪽이 사람·몬스터가 아니다");
        return;
    }

    // 공통 꼬리의 컴포넌트 — 스탯을 세우는 것은 사람·몬스터뿐이라 컴포넌트 셋이 늘 있다(부르는 쪽 = 입장 · 레벨업 · 장비 · GM · 효과 걸림·풀림)
    assert(character->Health() != nullptr && character->Attack() != nullptr && "컴포넌트 없는 것의 스탯을 세움");
    CHealthComponent& health = *character->Health();
    CAttackComponent& attack = *character->Attack();

    // ── 2) 지속 효과 — 바탕 + 장비 "뒤". 걸린 버프 목록은 CBuffSystem 만 넣고 뺀다(CharacterComponents.h CBuffComponent) ──
    //   걸린 것이 없으면 아무것도 안 건드린다(보통).
    assert(character->Buffs() != nullptr && "효과 컴포넌트 없는 것의 스탯을 세움");
    character->_speed  = baseSpeed;
    character->_rooted = false;
    if (character->Buffs()->AnyActive())
    {
        static_assert(static_cast<int>(BuffStat::COUNT) == 6, "BuffStat 을 늘렸으면 아래에 그 스탯의 줄을 넣을 것");
        StatMods mods[static_cast<int>(BuffStat::COUNT)];
        for (const ActiveBuff& active : character->Buffs()->_activeBuffs)
        {
            // 표에 있는 번호만 걸린다(거는 쪽 · 되살리기가 대조했다)
            if (const BuffDef* def = _tables.Buffs().Find(active.buffId))
                CollectMods(*def, mods);
        }
        attack._attackPower = ApplyMods(attack._attackPower, mods[static_cast<int>(BuffStat::ATTACK)], 0);
        health.SetDefense(ApplyMods(health.Defense(), mods[static_cast<int>(BuffStat::DEFENSE)], 0));
        health.SetMaxHp(ApplyMods(health.MaxHp(), mods[static_cast<int>(BuffStat::MAX_HP)], 1));   // 최대 체력 0 이면 살아 있을 수 없다
#if USE_SKILL
        attack.SetMaxMp(ApplyMods(attack.MaxMp(), mods[static_cast<int>(BuffStat::MAX_MP)], 0));
#endif
        character->_speed  = ApplyMods(baseSpeed, mods[static_cast<int>(BuffStat::MOVE_SPEED)], 1);   // 0 이면 걷는 상태로 멈춰 보인다 — 멈추는 일은 묶임이 맡는다
        character->_rooted = mods[static_cast<int>(BuffStat::ROOT)].add > 0;
    }

    // ── 3) 체력·마력 맞추기 ──
    // 레벨이 올랐을 때만 채운다. 입장은 false 로 최대치만 세우고, DB 가 들고 있던 체력·마력은 RestoreHpMp 가 넣는다.
    //   효과 걸림·풀림도 false(최대치만 맞춘다 — 최대를 올리는 버프여도 지금 값은 안 올린다).
    if (refill)
        health.FillToMax();
    else
        health.ClampToMax();   // 표를 낮춘 패치 뒤엔 들고 있던 체력이 최대를 넘을 수 있다

#if USE_SKILL
    // 마력도 같은 줄 — 레벨업만 채우고, 입장·끼우기·빼기는 최대치만 맞춘다(입장 값은 RestoreHpMp). 몬스터는 둘 다 0 이라 아무 일 없다
    if (refill)
        attack.FillMpToMax();
    else
        attack.ClampMpToMax();
#endif
}

// ==========================================================================
// 입장 — 저장된 체력·마력 넣기
//   최대치는 저장하지 않는다 — 레벨 표·장비로 다시 세우는 값이라, 표를 낮춘 패치·장비 변화 뒤엔 저장값이 최대를 넘을 수 있다.
//   그래서 RecalcStats 가 최대치를 세운 "뒤"에 불러 넘은 몫을 깎는다(EntryHandler.cpp SpawnPlayer 의 순서).
// ==========================================================================
void CStatSystem::RestoreHpMp(CHealthComponent& health, CAttackComponent& attack, int32_t hp, int32_t mp)
{
    // 체력 — 0 이하는 가득. 음수는 「저장된 적 없음」, 0(죽은 채 저장)은 부르는 쪽이 부활 규칙으로 이미 바꿨다(헤더 주석).
    health.RestoreHp(hp);

#if USE_SKILL
    // 마력 — 음수만 가득. 0 은 다 쓰고 나간 값이라 그대로 둔다(체력과 다르다 — 마력 0 은 살아 있다).
    attack.RestoreMp(mp);
#else
    (void)attack;
    (void)mp;
#endif
}

#if USE_EXP
// ==========================================================================
// 경험치·레벨
//   표(CLevelTable)는 기획 데이터라 파일에서 왔고, 여기서는 읽기만 한다.
//   ★ 누적 기준 — _exp 는 "지금까지 얻은 총합"이고 표의 필요치도 같은 기준이다.
//     레벨 안에서 다시 0부터 세지 않아서 레벨업이 한 줄이고 넘친 경험치가 안 사라진다.
// ==========================================================================

bool CStatSystem::ClampLevelToTable(CPlayer* player)
{
    const CLevelTable& table = _tables.Level();
    const int32_t maxLevel = table.MaxLevel();

    if (player->_level >= 1 && player->_level <= maxLevel)
        return false;

    SLOG_WARN("[EXP] level out of table -> clamp (character={}, level={}, table max={})",
              player->_characterId, player->_level, maxLevel);
    player->_level = (player->_level < 1) ? 1 : maxLevel;
    _gameMonitor._exp._levelClamped.Inc();
    return true;
}

bool CStatSystem::GainExp(CPlayer* player, int64_t amount)
{
    const CLevelTable& table = _tables.Level();
    const int32_t maxLevel = table.MaxLevel();

    // 만렙이면 더 안 쌓는다 — 쌓아 봐야 쓸 데가 없고, 숫자만 끝없이 커진다.
    if (player->_level >= maxLevel)
        return false;

    if (amount > 0)
        player->_exp += amount;

    // ★ 앞의 level < maxLevel 이 없으면 만렙에서 table[maxLevel + 1] 을 읽어 배열 밖이다.
    //   한 번에 여러 레벨이 오를 수 있으므로 if 가 아니라 while 이다.
    const int32_t before = player->_level;
    while (player->_level < maxLevel && player->_exp >= table.RequiredExp(player->_level + 1))
        ++player->_level;

    if (player->_level == before)
        return false;

    // 오르면 체력·마력을 가득 채운다 — 쓰러져 있으면 안 채운다. 방 보상(CRewardHandler::RewardRoom)은 부활을 기다리는 사람에게도 가는데,
    //   채우면 「쓰러졌는데 체력이 있다」가 되고 그 채로 저장되면 「죽은 채 저장 = 체력 0」 규칙(입장 때 부활 판정)이 깨진다. 부활이 채운다
    RecalcStats(player, !player->_health.IsDead());
    _gameMonitor._exp._levelUps.Inc();
    return true;
}

bool CStatSystem::SetLevel(CPlayer* player, int32_t level)
{
    const CLevelTable& table = _tables.Level();
    assert(level >= 1 && level <= table.MaxLevel() && level != player->_level);

    const int64_t startExp = table.RequiredExp(level);
    if (level > player->_level)
    {
        // 지금 경험치는 지금 레벨 다음 칸보다 적다(GainExp 의 while 이 그렇게 남긴다) — 그래서 모자란 몫은 늘 양수이고,
        //   필요 경험치가 단조 증가라(LevelTable.cpp ⑷) 시작값에 딱 맞추면 그 레벨에서 멈춘다
        GainExp(player, startExp - player->_exp);
        return true;
    }

    player->_level = level;
    player->_exp   = startExp;
    RecalcStats(player, false);
    return false;
}
#endif // USE_EXP

#endif // USE_COMBAT
