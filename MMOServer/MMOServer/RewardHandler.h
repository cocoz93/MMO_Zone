// ==========================================================================
// CRewardHandler — 처치 보상: 몬스터 경험치 · 드랍 굴림 · 방 보상 (게임 서버 나누기 8 단계 · C5 · USE_COMBAT && USE_MONSTER)
//
// [책임]
//  - 처치 보상 한 사람 몫 한 곳(GrantKillReward — 몬스터 경험치: 준 뒤에 세기 · 경험치 알림 · 레벨업이면 즉시 저장. 레벨업 스탯은 스탯 세우기가 표시해 CStatSync 가 보낸다
//    + 퀘스트 처치 세기(USE_QUEST — 보상을 받는 사람 = 퀘스트 수를 받는 사람을 이 한 곳에서 지킨다 · 퀘스트 플랜 1절))
//  - 드랍 굴림(DropLoot — 표를 굴려 존의 땅 아이템 관리자에 넘긴다 · 주인 = 막타 캐릭터, 필드 보스면 + 때린 사람 묶음)
//  - 필드 보스 경험치(RewardFieldBoss — 한 번이라도 때린 사람 중 존에 남은 사람 각자 전액 · 11-23 사냥터 조각 8)
//  - 방 보상(RewardRoom — 방 안 사람 각자: 경험치 전액 · 드랍을 가방에 바로 · 넘치면 발밑 땅 · 다시 들어가기 잠금 · 채팅 알림 줄)
//
// [경계]
//  누가 보상을 받나(막타 길인가 방 길인가 필드 보스 길인가)는 부르는 쪽(처치 알림 OnDeath)이 고른다 — 여기는 고른 대로 준다.
//  경험치·레벨 규칙은 CStatSystem, 무엇이 떨어지나는 순수 함수 RollDrops(DropTable.h), 땅에 놓기는 존의 CGroundItemManager.
//  보내기는 다른 모듈에 맡긴다 — 경험치·알림 줄(본인 알림) · 레벨업 스탯(스탯 알림 CStatSync — 스탯 세우기가 표시) · 가방 칸(CItemHandler). 즉시 저장은 캐릭터 저장소, 잠금 표는 CPartyHandler.
//
// [모르는 것]
//  공격 판정·죽음 처리·부활. 세션·패킷 분기·입장 절차.
// ==========================================================================
#pragma once

#include <cstdint>
#include <vector>

#include "BuildConfig.h"     // USE_COMBAT · USE_MONSTER · USE_EXP · USE_DROP · USE_PARTY · USE_DB_WORKER — 안 읽으면 아래 #if 가 조용히 0 이 된다

#if USE_COMBAT && USE_MONSTER

#include "Item.h"            // Item — 굴림 결과 버퍼(멤버 재사용)

class CZone;
class CPlayer;
class CMonster;
class CSelfNotifier;
class CStatSystem;
class CGameMonitor;
class CGameDataFiles;
#if USE_DB_WORKER
class CCharacterStore;
#endif
#if USE_DROP
class CItemHandler;
#endif
#if USE_QUEST
class CQuestHandler;
#endif
struct MonsterDef;

class CRewardHandler
{
public:
    // ★ 참조만 든다 — 부르는 쪽(CGameServer)은 넘기는 것들(본인 알림(CSelfNotifier) · 저장소 · CItemHandler · CPartyHandler · 스탯 규칙 · 게임 지표 · 기획 데이터 · 틱 번호)보다
    //   뒤에 이것을 선언해야 한다(멤버는 선언 순서로 세워진다). 생성 중엔 쓰지 않는다.
    CRewardHandler(CSelfNotifier& selfNotifier,
#if USE_DB_WORKER
                   CCharacterStore& characterStore,
#endif
#if USE_DROP
                   CItemHandler& itemHandler,
#endif
#if USE_QUEST
                   CQuestHandler& questHandler,
#endif
                   CStatSystem& statSystem, CGameMonitor& gameMonitor, const CGameDataFiles& gameDataFiles, const uint64_t& frameCount)
        : _selfNotifier(selfNotifier)
#if USE_DB_WORKER
        , _characterStore(characterStore)
#endif
#if USE_DROP
        , _itemHandler(itemHandler)
#endif
#if USE_QUEST
        , _questHandler(questHandler)
#endif
        , _statSystem(statSystem), _gameMonitor(gameMonitor), _gameDataFiles(gameDataFiles), _frameCount(frameCount) {}

#if USE_EXP && USE_MONSTER
    // 처치 보상 한 사람 몫 한 곳 — 막타 경로(OnDeath 6) · 방 보상(RewardRoom) · 필드 보스(RewardFieldBoss)가 받는 사람마다 부른다.
    //   ⑴ 몬스터 경험치(그 종류의 표 값) — 준 뒤에 세고, 오르면 바로 저장한다(오른 스탯 알림은 CStatSync)
    //   ⑵ 퀘스트 처치 세기(USE_QUEST) — 경험치가 0 이어도(만렙 · 경험치 없는 몬스터) 센다. 드랍은 여기 밖(길마다 받는 사람이 달라서)
    void GrantKillReward(CPlayer* player, const MonsterDef& monster);
#endif

#if USE_EXP && USE_MONSTER
    // 필드 보스 경험치(몬스터 표 fieldBoss · 사냥터 조각 8) — OnDeath 가 막타 한 명 경로(GrantKillReward) 대신 부른다.
    //   그 보스를 한 번이라도 때린 사람(CMonster::_hitters) 중 지금 이 존에 있는 사람 각자에게 전액(나누지 않는다 — 방 보상과 같은 꼴).
    //   쓰러져 부활을 기다리는 사람도 존에 있어 받는다. 그 사이 존을 떠난 사람은 빠진다(빠진 수를 센다 — GameMonitor _monster).
    //   드랍은 따로 — 한 번 굴려 땅에, 주인 묶음 = 때린 사람(DropLoot)
    void RewardFieldBoss(CZone* zone, CMonster* boss);
#endif

#if USE_PARTY && USE_MONSTER
    // 방 보상(Room.h) — 방 맵의 보스(몬스터 표 boss)가 죽으면 OnDeath 가 막타 경로(경험치·드랍) 대신 부른다. 방(존) 안 사람 각자
    //   (쓰러져 부활을 기다리는 사람 포함 — 아직 방에 있다): ⑴ 경험치 전액 ⑵ 드랍 표를 따로 굴려 가방에 바로, 넘치면 그 사람 발밑 땅에 그 사람 것으로
    //   ⑶ 다시 들어가기 잠금(맵 표 lockoutSec) ⑷ 채팅 [System] 줄 — 경험치 한 줄 + 아이템마다 한 줄. 막타·피해 기록은 안 본다(room-plan.md 「정해진 것」).
    void RewardRoom(CZone* zone, CMonster* monster);
#endif

#if USE_DROP
    // 사람이 몬스터를 잡으면 부른다(OnDeath 의 경험치 블록 뒤 — 같은 조건).
    //   표의 줄마다 굴리고, 결과를 존의 관리자에게 넘겨 땅에 놓는다(아이템마다 OnGroundItemDrop 으로 돌아온다).
    //   주인 = 막타 친 캐릭터 — 굴림은 잡은 사람에게 주는 보상이라 경험치와 같은 이 클래스에서 한다.
    //   필드 보스면 주인 묶음 = 그 보스를 때린 사람(CMonster::_hitters — 일반 몬스터는 비어 있어 주인 한 명 그대로). 굴림은 한 번이다
    void DropLoot(CZone* zone, CPlayer* killer, CMonster* monster);
#endif

private:
    CSelfNotifier&        _selfNotifier;       // 경험치 · 알림 줄(본인에게)
#if USE_DB_WORKER
    CCharacterStore&      _characterStore;     // 레벨업 틱 끝 저장 요청
#endif
#if USE_DROP
    CItemHandler&         _itemHandler;        // 바뀐 칸 내보내기 · 땅 아이템 묶음
#endif
#if USE_QUEST
    CQuestHandler&        _questHandler;       // 퀘스트 처치 세기 + 오른 줄 내보내기
#endif
    CStatSystem&          _statSystem;         // 경험치·레벨 규칙
    CGameMonitor&         _gameMonitor;        // 경험치 · 드랍 · 가방 · 방 지표
    const CGameDataFiles& _gameDataFiles;      // 맵 표(잠금 시간) · 드랍 표 · 아이템 표
    const uint64_t&       _frameCount;         // 게임 루프의 틱 번호 — 빌린 것, 읽기만(잠금이 풀리는 틱 · 땅 수명)

#if USE_EXP && USE_MONSTER
    std::vector<CPlayer*> _fieldBossPeople;   // 필드 보스 경험치를 받을 사람 — 존 목록을 다 훑은 뒤 준다(RewardFieldBoss · 멤버 재사용)
#endif
#if USE_DROP
    std::vector<Item> _lootBuffer;   // 한 마리분 굴림 결과 (멤버 재사용 — 죽을 때마다 할당하지 않게)
#if USE_PARTY
    std::vector<Item> _roomOverflow; // 방 보상 중 가방이 차서 못 넣은 것 — 그 사람 발밑 땅으로(RewardRoom · 멤버 재사용)
#endif
#endif
};

#endif // USE_COMBAT && USE_MONSTER
