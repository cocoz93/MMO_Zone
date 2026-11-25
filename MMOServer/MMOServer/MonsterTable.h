#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "BuildConfig.h"

#if USE_MONSTER

// ==========================================================================
// CMonsterTable — 몬스터 종류별 사양 (Run/bin/MonsterTable.csv)
//
// [어디 것이냐] 기획 데이터다. 「뱀의 최대 체력은 얼마」는 전원 공통이라 여기,
//        「이 뱀이 지금 몇 남았나」는 몬스터 객체(CMonster — 체력 컴포넌트)다.
//        몬스터는 생길 때 자기 행을 가리키고 능력치를 복사해 간다(CMonster 생성자).
//
// [색인] 번호가 곧 색인이다(아이템 표와 같은 꼴). 0 = 없음, 구멍은 monsterId 0 인 빈 행.
//        스폰 표·드랍 표가 이 번호로 몬스터를 가리키고, 읽을 때 이 표와 대조한다(CGameDataFiles::LoadAll 순서).
//
// [겉모습] 서버는 그림을 모른다 — 표의 여덟째 칸 sprite(웹 그림 이름)는 웹만 읽고 서버는 건너뛴다.
//        와이어에는 번호(monsterId)가 등장 엔트리의 defId 로 실리고(CMonsterHandler::OnMonsterSpawn), 웹이 같은 표에서 그 번호의 sprite 를 찾는다.
//        (10-21 전에는 display 칸 = 표시 문자 값 0x01~0x0F 였다 — 종류 15 상한이 있었다)
//
// [속도 상한은 여기서 안 본다] 판단 주기가 전제하는 상한(MonsterAI::MAX_SPEED)은 AI 사정이라
//        게임 서버가 표를 읽은 직후 대조한다(CheckSpeed). 시야 상한(MonsterAI::SIGHT_RANGE)도 같다(CheckSight).
// ==========================================================================
struct MonsterDef
{
    int32_t     monsterId = 0;   // 0 = 이 번호의 몬스터는 없다(배열 구멍)
    std::string name;            // UTF-8. 서버는 로그와 방 보상 알림 한 줄(CRewardHandler::RewardRoom — 「구렁이 보상 — …」)에 쓴다
    int32_t     maxHp     = 0;
    int32_t     attack    = 0;   // 물 때 공격력
    int32_t     defense   = 0;   // 맞을 때 빼는 값
    int32_t     speed     = 0;   // 칸/초
    int32_t     exp       = 0;   // 잡은 사람에게 주는 경험치
    float       bodyRadius = 0.0f;   // 몸 반지름(칸) — 0 이면 점. 사거리 판정이 중심 거리에서 이만큼 뺀다. 표의 아홉째 칸(옛 줄은 없어도 0)
    bool        boss      = false;   // 방 보스 — 방 맵에서 죽으면 그 방이 클리어된다(CCombatHandler::OnDeath — 방 안 전원 보상 · 잠금 · 나머지 몬스터 사라짐).
                                     //   표의 열째 칸(없거나 비면 0). 「방 맵에만 · 방 맵마다 하나 · count 1」은 스폰 표 읽기가 본다(CSpawnRegionTable::Load)
    float       sightRange = SIGHT_DEFAULT;   // 시야(칸) — 이 안의 산 플레이어를 먼저 쫓는다. 0 = 먼저 안 덤빔(맞으면 반격만 — CMonster::_lastAttackerId).
                                              //   표의 열한째 칸(없거나 비면 SIGHT_DEFAULT = AI 기본 시야 MonsterAI::SIGHT_RANGE). 위쪽 한도는 AI 사정이라 CheckSight
    bool        fieldBoss = false;   // 필드 보스(사냥터 조각 8, 11-23) — 보상이 막타 한 명이 아니라 한 번이라도 때린 사람 각자다
                                     //   (경험치 전액 — CRewardHandler::RewardFieldBoss · 땅 드랍을 먼저 주울 묶음 — DropLoot · 때린 사람 = CMonster::_hitters).
                                     //   표의 열두째 칸(없거나 비면 0). 방 보스(boss)와 같이 켤 수 없다 — 방 보스의 보상은 방 안 사람 각자라 길이 둘이 된다
    int32_t     attackFrames = 0;   // 평타 간격(틱) — 표의 열셋째 칸 attackSec(초)을 틱으로 반올림한 값(바람 플레이 메모 조각 10, 11-25).
                                    //   0 = 칸이 비었다 → 사람과 같은 기본 간격(Combat::ATTACK_COOLDOWN_FRAMES · 0.48초). 생김새마다 무는 빠르기를 달리 하려고 뒀다
    int32_t     fileLine  = 0;   // 대조(CheckSpeed · CheckSight)에서 틀렸을 때 가리킬 줄

    static constexpr float SIGHT_DEFAULT = -1.0f;   // 칸이 비었다 — AI 기본 시야를 쓴다(MonsterAI::SightOf). 표는 AI 를 모른다(헤더 [속도 상한])
};

class CMonsterTable
{
public:
    static constexpr int32_t MAX_MONSTER_ID = 10000;     // 오타 하나(100000)가 배열을 통째로 키우지 않게
    static constexpr int32_t MAX_VALUE      = 1000000;   // 능력치·경험치 상한 — 피해·경험치 계산이 int32 를 넘지 않게
    // 평타 간격 attackSec 의 범위(초). 틱(40ms)으로 5 ~ 75. 오타를 거르는 울타리다 — 0.48 을 48 로 적으면 48초에 한 번 무는 몬스터가 조용히 생기고,
    //   0.04 로 적으면 매 틱 문다. 짐작한 값(0.4 ~ 1.2)과 보스(0.8 ~ 1.0)가 넉넉히 안에 든다
    static constexpr double  MIN_ATTACK_SEC = 0.2;
    static constexpr double  MAX_ATTACK_SEC = 3.0;

    // 파일을 읽어 표를 세운다. 실패하면 false 이고 까닭을 로그로 남긴다 — main 이 서버를 안 띄운다.
    bool Load(const std::string& path);

    // 없는 번호면 nullptr — 스폰 표·드랍 표가 번호를 대조하는 길이다.
    const MonsterDef* Find(int32_t monsterId) const
    {
        if (monsterId <= 0 || monsterId >= static_cast<int32_t>(_rows.size()))
            return nullptr;
        const MonsterDef& d = _rows[static_cast<size_t>(monsterId)];
        return d.monsterId == 0 ? nullptr : &d;
    }

    // 속도 대조 — 모든 몬스터가 maxSpeed 이하인가. 넘는 줄마다 로그를 남기고 false.
    bool CheckSpeed(int32_t maxSpeed) const;

    // 시야 대조 — 시야 칸을 적은 몬스터가 모두 maxSight 이하인가(빈 칸은 기본 시야라 안 본다). 넘는 줄마다 로그를 남기고 false.
    //   한도는 AI 사정이다 — 판단 주기 × 최고 속도 ≤ 시야(MonsterAI.h 단언) · 몬스터 스킬 사거리 ≤ 시야(MonsterSkillTable.cpp 단언)가
    //   기본 시야를 전제로 짜여, 그보다 넓은 시야는 그 전제를 다시 따져야 한다.
    bool CheckSight(float maxSight) const;

    int32_t Count() const { return _count; }

    // 번호를 도는 끝(그 번호는 없다) — 1 부터 여기 앞까지 Find 로 돈다. 이름 찾기(/summon — CCommandHandler)가 쓴다(아이템 표 IdEnd 와 같은 꼴)
    int32_t IdEnd() const { return static_cast<int32_t>(_rows.size()); }

private:
    std::vector<MonsterDef> _rows;   // 색인 = 몬스터 번호. 구멍은 monsterId 0
    int32_t _count = 0;              // 실제로 정의된 몬스터 수
};

#endif // USE_MONSTER
