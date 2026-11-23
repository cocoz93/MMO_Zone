#include "RewardHandler.h"

#if USE_COMBAT && USE_MONSTER

#include "SelfNotifier.h"
#include "CharacterStore.h"   // USE_DB_WORKER — 레벨업 틱 끝 저장 요청
#include "QuestHandler.h"     // USE_QUEST — 처치 세기 + 오른 줄 내보내기
#include "ItemHandler.h"      // USE_INVENTORY — 바뀐 칸 내보내기 · 땅 아이템 묶음
#include "StatSystem.h"
#include "Zone.h"
#include "Player.h"
#include "Monster.h"
#include "GameMonitor.h"
#include "GameDataFiles.h"    // 맵 표 · 드랍 표(RollDrops — DropTable.h) · 아이템 표
#include <Common/ErrorLog.h>
#include <cassert>
#include <string>
#include <random>             // USE_DROP — 드랍 굴림 난수
#include <algorithm>          // std::find — 필드 보스를 때린 사람(RewardFieldBoss)
#include "MonsterTable.h"     // MonsterDef — 경험치 · 이름(필드 보스 로그)

#if USE_DROP && USE_PARTY
namespace
{
    // 주인 묶음 없음 — 방 보상이 넘쳐 발밑에 놓인 것은 그 사람 한 명 것이다(묶음은 필드 보스 드랍만 — DropLoot)
    const std::vector<CharacterId> NO_OWNER_GROUP;
}
#endif

#if USE_EXP && USE_MONSTER
void CRewardHandler::GrantKillReward(CPlayer* killer, const MonsterDef& monster)
{
    const int32_t reward = monster.exp;   // 잡힌 몬스터 종류의 경험치(몬스터 표)
    {   // 옛 OnDeath 6) 의 몸 그대로(10-17 도우미로 뺌 — 막타 경로와 방 보상이 같이 부른다. killer = 받는 사람)
        // ★ 준 뒤에 센다 — GainExp 는 만렙이면 한 톨도 안 쌓는다.
        //   먼저 세면 만렙 이후 잡은 수만큼 "줬다"가 늘어, 카운터가 실제와 갈린다.
        const int64_t beforeExp = killer->_exp;
        const bool leveled = _statSystem.GainExp(killer, reward);
        const bool gained  = (killer->_exp != beforeExp);

        if (gained)
        {
            _gameMonitor._exp._granted.Inc();
            _gameMonitor._exp._grantedAmount.Add(killer->_exp - beforeExp);

            _selfNotifier.SendExp(killer);

            // 저장 표시는 켜지 않는다 — 늘어난 경험치·레벨은 다음 주기 판정(ShouldSave)이 마지막 저장값(_dbSaved)과 견주어 싣는다.
        }

        if (leveled)
        {
            // 늘어난 체력(본인 + 주변) · 오른 공격력·방어력(본인) · 가득 찬 마력(본인)은 GainExp 의 스탯 세우기가 표시를 남겨
            //   틱 끝 스탯 알림(CStatSync)이 보낸다 — 막대가 옛 최대치로 남지 않는다.

#if USE_DB_WORKER
            // 레벨업은 이 틱 끝에 저장한다 — 다음 주기 저장 전에 서버가 죽어도 오른 레벨이 되돌아가지 않게.
            //   한 행 통째(자리·맵·레벨·경험치·체력·마력)라 그 순간 값이 전부 남고, 같은 틱의 방 보상 칸도 같은 묶음에 실린다.
            if (_characterStore.IsRunning())
                _characterStore.RequestSave(killer, SaveReason::LEVELUP);
#endif
        }
    }

#if USE_QUEST
    // 퀘스트 처치 세기 — 경험치를 받는 사람과 같은 사람 · 같은 자리(퀘스트 플랜 1절 「세는 곳을 RewardHandler 하나에」).
    //   경험치가 안 올라도(만렙 · 경험치 0 몬스터) 센다 — 잡은 것은 잡은 것이다. 즉시 저장은 안 한다(표시만 — 주기 저장에 싣기는 예정 · 퀘스트 조각 5 · 플랜 2-3)
    _questHandler.OnMonsterKill(killer, monster.monsterId);
#endif
}
#endif

#if USE_EXP && USE_MONSTER
// 필드 보스 경험치(RewardHandler.h 선언 주석 · 사냥터 조각 8). OnDeath 가 몬스터를 지우기 "앞"에 부른다 — boss 는 아직 살아 있는 객체다.
void CRewardHandler::RewardFieldBoss(CZone* zone, CMonster* boss)
{
    // 받는 사람 = 이 존의 사람 중 때린 사람 목록에 있는 사람. 목록을 먼저 떠 둔다 — 방 보상과 같은 까닭(도는 목록의 주인이 존이다)
    const std::vector<CharacterId>& hitters = boss->_hitters;
    _fieldBossPeople.clear();
    for (CCharacter* c : zone->GetCharacters())
    {
        CPlayer* p = As<CPlayer>(c);
        if (p != nullptr && std::find(hitters.begin(), hitters.end(), p->_characterId) != hitters.end())
            _fieldBossPeople.push_back(p);
    }

    for (CPlayer* p : _fieldBossPeople)
        GrantKillReward(p, boss->_def);   // 경험치 전액 — 나누지 않는다(사용자 11-22 「한번이라도 때리면」 · 경험치는 내 기본값, 플랜 15줄)

    // 등식: 받은 수 + 빠진 수 = 때린 사람 목록 길이(같은 사람은 한 줄 — ApplyHit). 존에 같은 캐릭터가 둘일 수 없어 받은 수가 목록보다 클 수 없다
    const int64_t rewarded = static_cast<int64_t>(_fieldBossPeople.size());
    const int64_t gone     = static_cast<int64_t>(hitters.size()) - rewarded;
    assert(gone >= 0 && "때린 사람 목록에 없는 사람이 보상을 받았다");
    _gameMonitor._monster._fieldBossKills.Inc();
    _gameMonitor._monster._fieldBossRewarded.Add(rewarded);
    _gameMonitor._monster._fieldBossHittersGone.Add(gone);
    SLOG_INFO("[FieldBoss] zone {} — {} 보상 {}명 (때린 사람 {} · 존을 떠난 사람 {})", zone->GetZoneId(), boss->_def.name, rewarded, hitters.size(), gone);
}
#endif

#if USE_PARTY && USE_MONSTER
// 방 보상(RewardHandler.h 선언 주석 · room-plan.md 「흐름」). OnDeath 가 몬스터를 지우기 "앞"에 부른다 — monster 는 아직 살아 있는 객체다.
void CRewardHandler::RewardRoom(CZone* zone, CMonster* monster)
{
    const MapDef* map = _gameDataFiles.Maps().Find(zone->GetMapId());
    assert(map != nullptr && map->kind == MapKind::INSTANCE && "방 맵에서만 부른다 — OnDeath 의 IsRoomMap");
    const int64_t nowMs = RoomLockoutBlob::NowMs();   // 잠금은 실제 시각이다 — 접속을 끊어도 흐르고 존 서버끼리 같은 값을 본다
    const int64_t lockUntilMs = nowMs + static_cast<int64_t>(map != nullptr ? map->lockoutSec : 0) * 1000;

    // 받는 사람 = 지금 이 존(방)의 캐릭터 중 사람 — 쓰러진 사람도 존에 있다(부활이 옮겨 가기 전까지). 목록을 먼저 떠 둔다 —
    //   보상 중에 존 목록이 바뀌는 길은 없지만(레벨업 방송 · 가방 패킷은 존을 안 바꾼다) 도는 목록의 주인이 존이다
    //   (보스 한 마리에 한 번이라 할당을 아끼지 않는다 — 운영자가 구경하러 들어와 있어도 빠지는 사람이 없게 상한을 두지 않는다)
    std::vector<CPlayer*> people;
    for (CCharacter* c : zone->GetCharacters())
    {
        if (CPlayer* p = As<CPlayer>(c))
            people.push_back(p);
    }
    const int32_t count = static_cast<int32_t>(people.size());

#if USE_DROP
    thread_local std::mt19937 rng{ std::random_device{}() };   // DropLoot 와 같은 꼴(게임 스레드 전용)
#endif
    for (int32_t i = 0; i < count; ++i)
    {
        CPlayer* p = people[i];
        // 알림은 줄을 나눈다 — 머리 한 줄(경험치) + 아이템마다 한 줄. 채팅 칸(웹)이 긴 줄 끝을 「…」로 잘라 한 줄에 다 담으면 뒤 아이템이 안 보인다
        std::string head = monster->_def.name + " 보상 —";

#if USE_EXP
        const int64_t beforeExp = p->_exp;
        GrantKillReward(p, monster->_def);   // 경험치 전액 — 나누지 않는다(room-plan.md 「사람이 정할 것」 3)
        head += " 경험치 " + std::to_string(p->_exp - beforeExp);   // 만렙이면 0
#endif
        _selfNotifier.SendSystemMessage(p, head);

#if USE_DROP
        // 드랍 표를 사람마다 따로 굴린다 → 가방에 바로(줍기와 같은 TryAdd · FlushInventory) — 넘치면 그 사람 발밑 땅에 그 사람 것으로
        //   (땅의 주인 규칙 그대로 — 10초 본인 먼저, GroundItemManager.h). 굴림 수는 필드 계수(_drop._rolls = 잡은 수)에 안 넣는다
        RollDrops(_gameDataFiles.Drop().RowsOf(monster->_def.monsterId), rng, _lootBuffer);
        _roomOverflow.clear();
        for (const Item& it : _lootBuffer)
        {
            const ItemDef* def = _gameDataFiles.Item().Find(it.itemId);
            if (def == nullptr)
            {
                assert(false && "드랍 표 로드가 아이템 표에 없는 번호를 막는다");
                continue;
            }
            const InvAddResult r = p->_inventory.TryAdd(*def, it.count);
            if (r == InvAddResult::OK)
            {
                // 아이템 개수 카운터(가방 넣은 수 · 방 보상 가방 몫)는 칸에 드는 아이템만 — 돈의 개수는 금액(전)이라 단위가 달라 돈 들어옴에만 센다
                if (def->store == ItemStore::MONEY)
                    _gameMonitor._inventory._moneyIn[static_cast<int>(MoneySource::REWARD)].Add(it.count);   // 개수 = 금액(전)
                else
                {
                    _gameMonitor._inventory._itemsAdded.Add(it.count);   // /item · 줍기와 같은 카운터 — 가방에 들어간 개수
                    _gameMonitor._room._rewardItemsBag.Add(it.count);
                }
                _selfNotifier.SendSystemMessage(p, "얻음 — " + def->name + " ×" + std::to_string(it.count));
            }
            else
            {
                // 넘친 것은 그 사람 발밑 땅에 그 사람 것으로 — 가방 그 탭이 가득이든 돈이 상한이든 같은 길. 알림 문구만 사유별
                _gameMonitor._inventory._addRejected[static_cast<int>(r)].Inc();
                if (def->store != ItemStore::MONEY)   // 땅 몫 개수도 아이템만(위와 같은 까닭) — 넘친 돈은 땅 무더기 수(_drop._dropped)에만 든다
                    _gameMonitor._room._rewardItemsGround.Add(it.count);
                _roomOverflow.push_back(it);
                const char* why = (r == InvAddResult::MONEY_FULL) ? "돈이 넘쳐 발밑에 — " : "가방이 차서 발밑에 — ";
                _selfNotifier.SendSystemMessage(p, why + def->name + " ×" + std::to_string(it.count));
            }
        }
        _itemHandler.FlushInventory(p);   // 칸 패킷 + 그 틱 끝 저장 요청(줍기와 같은 길 · 레벨업과 같은 묶음) — 바뀐 칸이 없으면 아무것도 안 간다
        if (!_roomOverflow.empty())
            zone->GetGroundItemManager().Drop(_itemHandler.MakeGroundItemContext(), _roomOverflow, p->_x, p->_y, p->_characterId, NO_OWNER_GROUP, _frameCount);
#endif

        // 잠금은 캐릭터 데이터다 — 이 틱 끝 묶음에 보상과 같이 실린다. 서버가 죽어도 「보상은 받았는데 잠금은 없는」 상태가 안 남는다(world-server-plan.md 5.10)
        LockRoom(p, zone->GetMapId(), lockUntilMs, nowMs);
#if USE_DB_WORKER
        p->_dbDirty = true;
        if (_characterStore.IsRunning())
            _characterStore.RequestSave(p, SaveReason::ROOM_LOCK);
#endif
        _gameMonitor._room._rewards.Inc();
    }

    SLOG_INFO("[Room] zone {} — {} 보상 {}명 (잠금 {}초)", zone->GetZoneId(), monster->_def.name, count, map != nullptr ? map->lockoutSec : 0);
}
#endif

#if USE_DROP
// 드랍 굴림 — 땅의 아이템(값)과 놓기·수명·주인·줍기 고르기·개수는 존마다 든 CGroundItemManager(GroundItemManager.h) ·
//   그 알림과 줍기는 CItemHandler. 여기는 무엇이 떨어질지 굴려 관리자에 넘기기만(게임 서버 나누기 8 단계).
void CRewardHandler::DropLoot(CZone* zone, CPlayer* killer, CMonster* monster)
{
    _gameMonitor._drop._rolls.Inc();   // 아무것도 안 떨어져도 1 — "잡은 수"와 같아야 한다

    // 게임 스레드 전용 — 서버의 다른 난수 자리와 같은 꼴. 굴림 자체는 순수 함수(DropTable.h RollDrops)
    thread_local std::mt19937 rng{ std::random_device{}() };
    RollDrops(_gameDataFiles.Drop().RowsOf(monster->_def.monsterId), rng, _lootBuffer);
    if (_lootBuffer.empty())
        return;

    // 땅에 놓기는 존의 관리자가 — 아이템마다 OnGroundItemDrop 으로 돌아와 주변에 CREATE(DROP)
    //   주인 묶음 = 때린 사람(필드 보스만 차 있다 — CMonster::_hitters · 일반 몬스터는 빈 목록이라 막타 한 명 그대로)
    zone->GetGroundItemManager().Drop(_itemHandler.MakeGroundItemContext(), _lootBuffer, monster->_x, monster->_y,
                                      killer->_characterId, monster->_hitters, _frameCount);
}
#endif // USE_DROP

#endif // USE_COMBAT && USE_MONSTER
