#include "SkillTable.h"

#if USE_SKILL

#include <utility>   // std::move — 칸 목록을 표 행으로 넘긴다

#include <Common/ErrorLog.h>

#include <Data/GameDataCsv.h>
#include <Data/JobTable.h> // job 칸 대조
#include "LevelTable.h"   // costMp 상한 — 닿을 수 있는 최대 마력(USE_SKILL 은 USE_COMBAT 을 요구하므로 레벨 표가 늘 있다)
#include "BuffTable.h"    // 효과 buff 줄의 버프 번호 대조 — 같은 까닭으로 늘 있다

using GameDataCsv::DataLine;
using GameDataCsv::ReadDataLines;
using GameDataCsv::SplitCsv;
using GameDataCsv::ParseInt;

namespace
{
    // 파일 글자 — SkillTarget · SkillEffect 순서 그대로. 줄 수가 모자라면 아래 단언이 컴파일을 막는다.
    constexpr const char* TARGET_NAMES[] = { "front", "shape", "self", "around", "around_ally", "target" };
    constexpr const char* EFFECT_NAMES[] = { "damage", "buff", "damage_attack", "heal", "revive", "move" };
    constexpr const char* USER_NAMES[]   = { "player", "monster" };
    static_assert(sizeof(TARGET_NAMES) / sizeof(TARGET_NAMES[0]) == static_cast<size_t>(SkillTarget::COUNT),
                  "TARGET_NAMES 는 SkillTarget 마다 한 줄이어야 한다");
    static_assert(sizeof(EFFECT_NAMES) / sizeof(EFFECT_NAMES[0]) == static_cast<size_t>(SkillEffect::COUNT),
                  "EFFECT_NAMES 는 SkillEffect 마다 한 줄이어야 한다");
    static_assert(sizeof(USER_NAMES) / sizeof(USER_NAMES[0]) == static_cast<size_t>(SkillUser::COUNT),
                  "USER_NAMES 는 SkillUser 마다 한 줄이어야 한다");

    // 글자 → 종류. 모르는 글자면 COUNT
    template <class E, size_t N>
    E ParseName(const std::string& s, const char* const (&names)[N])
    {
        for (size_t i = 0; i < N; ++i)
        {
            if (s == names[i])
                return static_cast<E>(i);
        }
        return E::COUNT;
    }

    // area 칸 글자(shape 대상) → 칸 목록. 「앞:옆」 을 ';' 로 이은 것(예: 1:0;2:-1;2:0;2:1). 틀리면 false 와 까닭.
    //   앞 1~MAX_SHAPE_REACH(앞쪽만 — 시전자 자리·뒤는 칸이 아니다) · 옆 ±MAX_SHAPE_REACH · 겹침 금지 · 1~MAX_SHAPE_CELLS 칸.
    bool ParseShape(const std::string& text, std::vector<ShapeCell>& out, std::string& why)
    {
        out.clear();
        size_t begin = 0;
        while (begin <= text.size())
        {
            const size_t end = text.find(';', begin);
            const std::string item = text.substr(begin, (end == std::string::npos ? text.size() : end) - begin);
            const size_t colon = item.find(':');
            int64_t forward = 0, side = 0;
            if (colon == std::string::npos || !ParseInt(item.substr(0, colon), forward) || !ParseInt(item.substr(colon + 1), side))
            {
                why = "칸 \"" + item + "\" 은 「앞:옆」 정수 둘이어야 합니다";
                return false;
            }
            if (forward < 1 || forward > MAX_SHAPE_REACH || side < -MAX_SHAPE_REACH || side > MAX_SHAPE_REACH)
            {
                why = "칸 \"" + item + "\" — 앞은 1~" + std::to_string(MAX_SHAPE_REACH) + ", 옆은 ±" + std::to_string(MAX_SHAPE_REACH) + " 여야 합니다";
                return false;
            }
            for (const ShapeCell& c : out)
            {
                if (c.forward == forward && c.side == side)
                {
                    why = "칸 \"" + item + "\" 이 겹칩니다";
                    return false;
                }
            }
            if (static_cast<int32_t>(out.size()) >= MAX_SHAPE_CELLS)
            {
                why = "칸이 " + std::to_string(MAX_SHAPE_CELLS) + " 개를 넘습니다";
                return false;
            }
            out.push_back(ShapeCell{ static_cast<int8_t>(forward), static_cast<int8_t>(side) });

            if (end == std::string::npos)
                break;
            begin = end + 1;
        }
        return true;
    }
}

bool CSkillTable::Load(const std::string& path, const CLevelTable& levels, const CBuffTable& buffs, const CJobTable& jobs)
{
    _rows.clear();
    _rowById.clear();

    // 사람이 닿을 수 있는 가장 큰 최대 마력 — costMp 가 이보다 크면 어느 레벨에서도 못 쓴다(아래 ⑺).
    //   만렙 값이 아니라 전 레벨의 최댓값이다 — 표가 레벨마다 늘지 않아도 맞게.
    const int32_t highestMaxMp = levels.HighestMaxMp();

    std::vector<DataLine> lines;
    if (!ReadDataLines(path, lines))
    {
        SLOG_ERROR("[SkillTable] 파일을 못 엽니다: {}", path);
        return false;
    }
    if (lines.empty())
    {
        SLOG_ERROR("[SkillTable] 값 줄이 하나도 없습니다: {}", path);
        return false;
    }

    std::vector<std::string> cell;
    for (const DataLine& dl : lines)
    {
        SplitCsv(dl.text, cell);
        if (cell.size() < 8)
        {
            SLOG_ERROR("[SkillTable] {}줄: 칸이 {}개입니다 — skillId,name,target,effect,costHpPct,power,cooldownMs,costMp 여덟(+ area, user)이 필요합니다",
                       dl.fileLine, cell.size());
            return false;
        }
        // 아홉째 area 칸은 shape 대상(칸 목록)·around 대상(반경)만, 열째 user 칸은 몬스터 스킬만 쓴다. 끝의 빈 칸은 SplitCsv 가 안 담으므로
        //   front·self 사람 줄은 여덟, 어검술·대지 울림 줄은 아홉, 몬스터 스킬 줄은 열 칸으로 온다(여덟만 요구하고 나머지는 비면 빈 것으로 본다)
        const std::string areaText     = (cell.size() > 8) ? cell[8] : std::string();
        const std::string userText     = (cell.size() > 9) ? cell[9] : std::string();
        const std::string jobText      = (cell.size() > 10) ? cell[10] : std::string();   // 열한째 — 빈 칸 = 모든 직업(공용 기술)
        const std::string castText     = (cell.size() > 11) ? cell[11] : std::string();   // 열두째 — 시전 시간(ms). 빈 칸 = 0 = 바로 나감(옛 꼴)

        int64_t skillId = 0, costHpPct = 0, power = 0, cooldownMs = 0, costMp = 0;
        if (!ParseInt(cell[0], skillId) || !ParseInt(cell[4], costHpPct) || !ParseInt(cell[5], power) || !ParseInt(cell[6], cooldownMs) ||
            !ParseInt(cell[7], costMp))
        {
            SLOG_ERROR("[SkillTable] {}줄: 숫자여야 하는 칸이 숫자가 아닙니다 — \"{}\"", dl.fileLine, dl.text);
            return false;
        }

        // ⑴ 번호 — 1~MAX_SKILL_ID(와이어 u16) · 중복 없음 · 줄 수 상한. 번호는 이름표라 띄엄띄엄이어도 된다(색인이 아니다)
        if (skillId <= 0 || skillId > MAX_SKILL_ID)
        {
            SLOG_ERROR("[SkillTable] {}줄: 스킬 번호 {} 는 1~{} 여야 합니다", dl.fileLine, skillId, MAX_SKILL_ID);
            return false;
        }
        if (_rowById.count(static_cast<int32_t>(skillId)) != 0)
        {
            SLOG_ERROR("[SkillTable] {}줄: 스킬 번호 {} 가 겹칩니다", dl.fileLine, skillId);
            return false;
        }
        if (static_cast<int32_t>(_rows.size()) >= MAX_SKILL_ROWS)
        {
            SLOG_ERROR("[SkillTable] {}줄: 스킬 줄이 {} 개를 넘습니다 — 지표 칸 수(MAX_SKILL_ROWS)를 올릴 것 (스킬 {})", dl.fileLine, MAX_SKILL_ROWS, skillId);
            return false;
        }

        // ⑵ 이름 — 웹이 그릴 이름이 없다
        if (cell[1].empty())
        {
            SLOG_ERROR("[SkillTable] {}줄: 이름이 비어 있습니다 (스킬 {})", dl.fileLine, skillId);
            return false;
        }

        // ⑶ 대상 종류 · 효과 종류 — 모르는 글자면 무엇을 할지가 안 정해진다
        const SkillTarget target = ParseName<SkillTarget>(cell[2], TARGET_NAMES);
        if (target == SkillTarget::COUNT)
        {
            SLOG_ERROR("[SkillTable] {}줄: 모르는 target \"{}\" — front · shape · self · around · around_ally · target 중 하나여야 합니다 (스킬 {})", dl.fileLine, cell[2], skillId);
            return false;
        }
        const SkillEffect effect = ParseName<SkillEffect>(cell[3], EFFECT_NAMES);
        if (effect == SkillEffect::COUNT)
        {
            SLOG_ERROR("[SkillTable] {}줄: 모르는 effect \"{}\" — damage · buff · damage_attack · heal · revive · move 중 하나여야 합니다 (스킬 {})", dl.fileLine, cell[3], skillId);
            return false;
        }

        // ⑶-2 쓰는 쪽 — 빈 칸은 사람(옛 줄이 그대로 사람 스킬). 모르는 글자면 누가 쓰는지가 안 정해진다
        SkillUser user = SkillUser::PLAYER;
        if (!userText.empty())
        {
            user = ParseName<SkillUser>(userText, USER_NAMES);
            if (user == SkillUser::COUNT)
            {
                SLOG_ERROR("[SkillTable] {}줄: 모르는 user \"{}\" — player · monster 중 하나이거나 비워야 합니다 (스킬 {})", dl.fileLine, userText, skillId);
                return false;
            }
        }

        // ⑶-3 직업 — 빈 칸은 모든 직업. 표에 없는 번호는 거부(아무도 못 쓰는 기술이 조용히 생긴다) · 몬스터 줄은 비운다
        int64_t job = 0;
        if (!jobText.empty())
        {
            if (!ParseInt(jobText, job) || !jobs.Has(static_cast<int32_t>(job)))
            {
                SLOG_ERROR("[SkillTable] {}줄: job \"{}\" 가 직업 표(JobTable.csv)에 없습니다 (스킬 {})", dl.fileLine, jobText, skillId);
                return false;
            }
            if (user == SkillUser::MONSTER)
            {
                SLOG_ERROR("[SkillTable] {}줄: user monster 줄은 job 을 비워야 합니다 (스킬 {})", dl.fileLine, skillId);
                return false;
            }
        }

        // ⑷ 체력 비용 — 0~99. 100 이면 떼고 나서 늘 0 이라 영영 못 쓰는 스킬이 된다(LOW_HP — 자기 스킬로는 안 죽는다)
        if (costHpPct < 0 || costHpPct > 99)
        {
            SLOG_ERROR("[SkillTable] {}줄: costHpPct {} 는 0~99 여야 합니다 (스킬 {})", dl.fileLine, costHpPct, skillId);
            return false;
        }

        // ⑸ 위력·대상 짝 — 효과마다 뜻이 다르다
        switch (effect)
        {
        case SkillEffect::DAMAGE:
            // 피해가 소모보다 작으면 안 된다 — 체력을 떼고 그보다 약하게 때리는 스킬은 기획상 이상하다(10-01)
            if (power < 1 || power > MAX_POWER || power < costHpPct)
            {
                SLOG_ERROR("[SkillTable] {}줄: damage 의 power {} 는 1~{} 이고 costHpPct({}) 이상이어야 합니다 (스킬 {})",
                           dl.fileLine, power, MAX_POWER, costHpPct, skillId);
                return false;
            }
            // 자기·아군을 때리는 스킬은 없다 — 「자기 스킬로는 안 죽는다」(LOW_HP) 규칙의 연장
            if (target == SkillTarget::SELF || target == SkillTarget::AROUND_ALLY)
            {
                SLOG_ERROR("[SkillTable] {}줄: damage 는 target {} 와 짝지을 수 없습니다 (스킬 {})", dl.fileLine, cell[2], skillId);
                return false;
            }
            break;

        case SkillEffect::DAMAGE_ATK:
            // 위력 = 시전자 공격력의 % — 1~MAX_POWER(100 = 일반 공격과 같은 공격값). DAMAGE 와 달리 체력 비용과 위력을 견주지 않는다
            //   (공격값이 체력에서 안 나오므로 「소모보다 약하게 때림」이 생기지 않는다 — 비용이 있는 DAMAGE_ATK 는 사람 스킬이 쓰는 날을 위해 막지 않는다)
            if (power < 1 || power > MAX_POWER)
            {
                SLOG_ERROR("[SkillTable] {}줄: damage_attack 의 power {} 는 1~{} 여야 합니다 (스킬 {})", dl.fileLine, power, MAX_POWER, skillId);
                return false;
            }
            if (target == SkillTarget::SELF || target == SkillTarget::AROUND_ALLY)
            {
                SLOG_ERROR("[SkillTable] {}줄: damage_attack 은 target {} 와 짝지을 수 없습니다 (스킬 {})", dl.fileLine, cell[2], skillId);
                return false;
            }
            break;

        case SkillEffect::BUFF:
            // 위력 = 버프 번호 — 버프 표에 있어야 한다(지속·값은 그 줄 몫) · 대상은 자기 · 고른 상대 · 자기와 파티원
            if (power < 1 || power > MAX_BUFF_ID || buffs.Find(static_cast<int32_t>(power)) == nullptr)
            {
                SLOG_ERROR("[SkillTable] {}줄: buff 의 power(버프 번호) {} 가 버프 표(BuffTable.csv)에 없습니다 (스킬 {})", dl.fileLine, power, skillId);
                return false;
            }
            if (target != SkillTarget::SELF && target != SkillTarget::TARGET && target != SkillTarget::AROUND_ALLY)
            {
                SLOG_ERROR("[SkillTable] {}줄: buff 는 target self · target · around_ally 여야 합니다 — \"{}\" (스킬 {})", dl.fileLine, cell[2], skillId);
                return false;
            }
            break;

        case SkillEffect::HEAL:
            // 위력 = 대상 최대 체력의 % — 1~100. 대상은 자기 · 자기와 파티원(몬스터를 고쳐 주는 기술은 없다)
            if (power < 1 || power > 100)
            {
                SLOG_ERROR("[SkillTable] {}줄: heal 의 power {} 는 1~100 이어야 합니다 (스킬 {})", dl.fileLine, power, skillId);
                return false;
            }
            if (target != SkillTarget::SELF && target != SkillTarget::AROUND_ALLY)
            {
                SLOG_ERROR("[SkillTable] {}줄: heal 은 target self · around_ally 여야 합니다 — \"{}\" (스킬 {})", dl.fileLine, cell[2], skillId);
                return false;
            }
            break;

        case SkillEffect::REVIVE:
            // 위력 = 되살릴 몬스터 번호 — 1 이상(있는지·보스 아닌지·같은 맵에 깔리는지는 몬스터 스킬 표 읽기가 본다 — 이 표는 몬스터 표를 모른다).
            //   대상은 자기 자신(누구를 맞히는 스킬이 아니다) · 쓰는 쪽은 몬스터만(사람이 쓰면 몬스터를 부르는 사람이 된다)
            if (power < 1)
            {
                SLOG_ERROR("[SkillTable] {}줄: revive 의 power(되살릴 몬스터 번호) {} 는 1 이상이어야 합니다 (스킬 {})", dl.fileLine, power, skillId);
                return false;
            }
            if (target != SkillTarget::SELF)
            {
                SLOG_ERROR("[SkillTable] {}줄: revive 는 target self 여야 합니다 — \"{}\" (스킬 {})", dl.fileLine, cell[2], skillId);
                return false;
            }
            if (user != SkillUser::MONSTER)
            {
                SLOG_ERROR("[SkillTable] {}줄: revive 는 user monster 여야 합니다 — 사람은 몬스터를 되살리지 않습니다 (스킬 {})", dl.fileLine, skillId);
                return false;
            }
            break;

        case SkillEffect::MOVE:
            // 위력 = 대상 몸 가장자리에서 몇 칸 뒤 — 1~MAX_MOVE_GAP(12-16). 「뒤」는 고른 대상이 있어야 정해진다 — 대상은 target 만.
            //   쓰는 쪽은 사람만 — 몬스터 AI 에 순간 이동 상태가 없다(몬스터 이동기는 그때 연다). 아래 셋의 문구는 bot_skill_blink T15 가 로그에서 찾는다
            if (power < 1 || power > MAX_MOVE_GAP)
            {
                SLOG_ERROR("[SkillTable] {}줄: move 의 power(대상 몸 뒤 칸 수) {} 는 1~{} 이어야 합니다 (스킬 {})", dl.fileLine, power, MAX_MOVE_GAP, skillId);
                return false;
            }
            if (target != SkillTarget::TARGET)
            {
                SLOG_ERROR("[SkillTable] {}줄: move 는 target target 이어야 합니다 — \"{}\" (스킬 {})", dl.fileLine, cell[2], skillId);
                return false;
            }
            if (user != SkillUser::PLAYER)
            {
                SLOG_ERROR("[SkillTable] {}줄: move 는 user player 여야 합니다 — 몬스터는 순간 이동하지 않습니다 (스킬 {})", dl.fileLine, skillId);
                return false;
            }
            break;

        case SkillEffect::COUNT:
            return false;   // 위 ⑶ 이 이미 걸렀다 — 여기 오지 않는다
        }

        // ⑹ 쿨타임 — 음수 금지 · 상한(오타)
        if (cooldownMs < 0 || cooldownMs > MAX_COOLDOWN_MS)
        {
            SLOG_ERROR("[SkillTable] {}줄: cooldownMs {} 는 0~{} 여야 합니다 (스킬 {})", dl.fileLine, cooldownMs, MAX_COOLDOWN_MS, skillId);
            return false;
        }

        // ⑹-2 시전 시간(주문 외우는 시간, 12-09) — 빈 칸 = 0 · 0~MAX_CAST_MS. 몬스터 줄은 0 만 — 몬스터 AI(CMonsterManager::Think)는 시전 중 상태를 모른다
        //   (시전 중에 걷거나 평타를 치면 끊겨야 하는데 AI 가 그걸 안 지킨다). 보스의 긴 주문은 AI 에 시전 중 상태를 붙일 때 연다
        int64_t castMs = 0;
        if (!castText.empty() && !ParseInt(castText, castMs))
        {
            SLOG_ERROR("[SkillTable] {}줄: castMs \"{}\" 가 숫자가 아닙니다 (스킬 {})", dl.fileLine, castText, skillId);
            return false;
        }
        if (castMs < 0 || castMs > MAX_CAST_MS)
        {
            SLOG_ERROR("[SkillTable] {}줄: castMs {} 는 0~{} 여야 합니다 (스킬 {})", dl.fileLine, castMs, MAX_CAST_MS, skillId);
            return false;
        }
        if (user == SkillUser::MONSTER && castMs != 0)
        {
            SLOG_ERROR("[SkillTable] {}줄: user monster 줄은 castMs 를 비우거나 0 이어야 합니다 (스킬 {})", dl.fileLine, skillId);
            return false;
        }

        // ⑺ 마력 비용 — 0~닿을 수 있는 최대 마력. 넘으면 어느 레벨에서도 못 쓰는 스킬이 된다(LOW_MP — ⑷ 의 99 와 같은 까닭)
        if (costMp < 0 || costMp > highestMaxMp)
        {
            SLOG_ERROR("[SkillTable] {}줄: costMp {} 는 0~{}(레벨 표의 가장 큰 maxMp) 여야 합니다 (스킬 {})",
                       dl.fileLine, costMp, highestMaxMp, skillId);
            return false;
        }

        // ⑻ 범위 칸(area) — shape 대상은 칸 목록, around 대상은 반경이 반드시 있고, 다른 대상은 비어 있어야 한다(안 쓰이는 값이 뜻을 가진 척하지 않게)
        std::vector<ShapeCell> shape;
        int64_t aroundRadius = 0;
        switch (target)
        {
        case SkillTarget::FRONT:
        case SkillTarget::SELF:
            if (!areaText.empty())
            {
                SLOG_ERROR("[SkillTable] {}줄: target {} 는 area 칸을 비워야 합니다 — \"{}\" (스킬 {})", dl.fileLine, cell[2], areaText, skillId);
                return false;
            }
            break;

        case SkillTarget::SHAPE:
        {
            std::string why;
            if (areaText.empty())
                why = "칸이 비어 있습니다";
            if (!why.empty() || !ParseShape(areaText, shape, why))
            {
                SLOG_ERROR("[SkillTable] {}줄: shape {} (스킬 {})", dl.fileLine, why, skillId);
                return false;
            }
            break;
        }

        case SkillTarget::AROUND:
        case SkillTarget::AROUND_ALLY:
        case SkillTarget::TARGET:
            // 반경(around · around_ally) · 사거리(target) — 같은 칸 · 같은 상한. 상한 뜻은 MAX_AROUND_RADIUS
            if (!ParseInt(areaText, aroundRadius) || aroundRadius < 1 || aroundRadius > MAX_AROUND_RADIUS)
            {
                SLOG_ERROR("[SkillTable] {}줄: target {} 의 area 칸은 반경·사거리 1~{} 이어야 합니다 — \"{}\" (스킬 {})", dl.fileLine, cell[2], MAX_AROUND_RADIUS, areaText, skillId);
                return false;
            }
            // 몬스터 쓰임은 around 만 연다(11-23 조각 7 — 필드 보스의 앞발 내리치기 · 둘레 치기). 몬스터 규칙의 maxDist 가 반경 이하인지는
            //   MonsterSkillTable.cpp 가 본다(둘 다 두 몸 가장자리 사이 거리 — IsInAround · PickSkill). 맞는 쪽은 시전자 종류로 갈린다(SkillSystem SelectTargets — 몬스터가 쓰면 사람)
            //   around_ally(파티원) · target(사람이 화면에서 고른 몬스터)은 몬스터에게 뜻이 없어 그대로 막는다
            if (user == SkillUser::MONSTER && target != SkillTarget::AROUND)
            {
                SLOG_ERROR("[SkillTable] {}줄: target {} 는 user monster 와 짝지을 수 없습니다 (스킬 {})", dl.fileLine, cell[2], skillId);
                return false;
            }
            break;

        case SkillTarget::COUNT:
            return false;   // 위 ⑶ 이 이미 걸렀다 — 여기 오지 않는다
        }

        _rowById[static_cast<int32_t>(skillId)] = _rows.size();

        _rows.emplace_back();
        SkillDef& d = _rows.back();
        d.skillId        = static_cast<int32_t>(skillId);
        d.index          = static_cast<int32_t>(_rows.size()) - 1;
        d.name           = cell[1];
        d.target         = target;
        d.effect         = effect;
        d.user           = user;
        d.job            = static_cast<int32_t>(job);
        d.costHpPct      = static_cast<int32_t>(costHpPct);
        d.costMp         = static_cast<int32_t>(costMp);
        d.power          = static_cast<int32_t>(power);
        d.cooldownMs     = static_cast<int32_t>(cooldownMs);
        // 올림 — 480ms 면 12틱(일반 공격 쿨타임과 같다). 내림이면 틱 주기를 바꿀 때 쿨타임이 짧아질 수 있다
        d.cooldownFrames = static_cast<uint64_t>((cooldownMs + FRAME_INTERVAL_MS - 1) / FRAME_INTERVAL_MS);
        d.castMs         = static_cast<int32_t>(castMs);
        d.castFrames     = static_cast<uint64_t>((castMs + FRAME_INTERVAL_MS - 1) / FRAME_INTERVAL_MS);   // 쿨타임과 같은 올림 — 짧아지지 않게
        d.shapeReach     = ShapeReach(shape);
        d.shape          = std::move(shape);
        d.aroundRadius   = static_cast<int32_t>(aroundRadius);
    }

    // ⑼ 한 캐릭터의 기술 수 — 사람은 공용 줄(job 칸이 빔) + 자기 직업 줄을 기술 목록에 든다(입장 때). 그 수가 DB 쿨타임 묶음에 들어가야 한다(MAX_SKILL_BOOK).
    //   넘는 표는 여기서 서버를 안 띄운다 — 그래서 저장에서 빠지는 쿨타임이 없다(빠지면 다시 접속만으로 쿨타임이 풀린다).
    //   표 전체가 아니라 직업마다 센다 — 직업이 늘어도 한 사람이 가진 수는 그대로다. 줄을 다 읽은 뒤에 세는 까닭은 공용 줄이 직업 줄 뒤에 올 수 있어서다.
    int32_t playerRows = 0, commonRows = 0;
    std::unordered_map<int32_t, int32_t> rowsByJob;
    for (const SkillDef& d : _rows)
    {
        if (d.user != SkillUser::PLAYER)
            continue;
        ++playerRows;
        if (d.job == 0)
            ++commonRows;
        else
            ++rowsByJob[d.job];
    }
    if (commonRows > MAX_SKILL_BOOK)
    {
        SLOG_ERROR("[SkillTable] 공용 기술이 {}개입니다 — 한 캐릭터의 기술 목록 상한 {}(MAX_SKILL_BOOK · DB 묶음 크기)", commonRows, MAX_SKILL_BOOK);
        return false;
    }
    for (const auto& jobRows : rowsByJob)
    {
        if (commonRows + jobRows.second > MAX_SKILL_BOOK)
        {
            SLOG_ERROR("[SkillTable] 직업 {} 의 기술이 {}개입니다(공용 {} + 직업 {}) — 한 캐릭터의 기술 목록 상한 {}(MAX_SKILL_BOOK · DB 묶음 크기)",
                       jobRows.first, commonRows + jobRows.second, commonRows, jobRows.second, MAX_SKILL_BOOK);
            return false;
        }
    }

    SLOG_INFO("[SkillTable] {} — 스킬 {}개 (사람 {}개)", path, _rows.size(), playerRows);
    return true;
}

std::vector<int32_t> CSkillTable::PlayerSkillIdsOf(int32_t job) const
{
    std::vector<int32_t> ids;
    for (const SkillDef& d : _rows)
    {
        if (d.user == SkillUser::PLAYER && (d.job == 0 || d.job == job))
            ids.push_back(d.skillId);
    }
    return ids;
}

#endif // USE_SKILL
