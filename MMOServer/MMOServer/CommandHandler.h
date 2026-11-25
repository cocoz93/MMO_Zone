// ==========================================================================
// CCommandHandler — 채팅 명령: '/' 로 시작하는 채팅을 받아 명령 표 · 운영자 권한 · 거절 지표 · 명령 셋(/item · /gm · /die)
//   (10-26 CChatHandler 에서 떼어 냄 — 명령이 늘 때마다 CChatHandler 가 받는 참조가 늘고, /die 가 전투를 부르면 「전투는 모른다」가 깨져서)
//
// [책임]
//  - 명령 틀 — 낱말 나누기 · 이름 → 처리 함수 표(줄마다 쓰는 법 · 쓴 수 지표 칸) · 운영자 권한 · 거절 지표(_chat — 지표 이름은 떼기 전 그대로)
//  - 이름 찾기 — 명령 인자의 이름(아이템 · 뒤에 맵 · 몬스터 · 퀘스트 · 직업)을 번호로 바꾸는 한 함수(띄어쓰기 무시 · 일부만 쳐도 하나로 좁혀지면 받음 · 11-24)
//  - /item(가방에 바로 넣기 — USE_INVENTORY) · /gm(GM 모드 켜고 끄기 — USE_COMBAT) · /die(그 자리에서 쓰러지기 — USE_COMBAT)
//  - /level(레벨을 그 값으로 — 올리기 · 내리기 · USE_EXP. 바꾸기는 스탯 규칙 CStatSystem::SetLevel · 알림과 올렸을 때 저장 요청은 여기 — 처치 보상과 같은 나눔 · 11-24)
//  - /regen(지금 존의 출현 구역을 다 채우기 — 필드 보스 포함 · USE_MONSTER. 깔기는 몬스터 관리자 CMonsterManager::RequestRegenAll · 방 맵은 여기서 거절 · 11-24)
//  - /quest(퀘스트 채움 · 처음 — USE_QUEST. 바꾸기 · 내보내기 · 저장은 CQuestHandler::GmFill · GmReset · 11-24) ·
//    /job(직업 되돌리기 · 바로 그 직업으로 — 토글 없음. 바꾸기는 CJobHandler::GmSetJob — 「한 번뿐」의 운영자 예외 · 11-24)
//  - /party(파티에 부르기 — USE_PARTY) · /accmail(계정 우편 지급의 입구 — USE_MAIL · 검사 · 대기 · 보내기는 CMailHandler)
//  - /help(이 빌드의 명령 표를 쓰는 법으로 한 줄씩 — 토글 없음) · /goto(맵 이름 · 번호로 옮기기 — 토글 없음 · 몬스터 이름이면 그 출현 구역 가운데로 — USE_MONSTER · 옮기기는 CEntryHandler::GmGotoMap)
//
// [경계]
//  '/' 가로채기(방송 안 함)는 CChatHandler::RecvChat 이 하고 여기로 넘긴다. 운영자 표시(_isAdmin)를 세우는 곳은 운영자 아닌 사람의 첫 /gm 한 곳이다(11-25 까지 /test) — 나머지 명령은
//  읽기만 한다. 가방 넣기 판정은 가방(CInventory::TryAdd), 바뀐 칸 내보내기는 CItemHandler, 스탯 다시 세우기는 스탯 규칙,
//  쓰러뜨리기는 공격 흐름(CCombatSystem::Kill — 죽음 처리를 맞아 죽을 때와 같은 길로), 알림 한 줄·내 스탯은 CSelfNotifier, 주변에 보내기는 CSightBroadcaster.
//
// [모르는 것]
//  받은 패킷 · 파티 · 입장 · 저장. 어떤 명령을 더 갖출지 · 권한 단계 · 명령 기록은 아직 안 정했다(운영자 명령 설계는 따로 — 10-26).
//  명령 틀은 토글 없이 늘 있고, 명령 줄만 그 명령이 기대는 토글을 본다. 전투를 끈 빌드(가방도 전투가 있어야 켜진다)에도 /help 한 줄은 남고(토글 없음 · 11-24),
//  표에 없는 '/' 채팅은 「모르는 명령」으로 답한다.
// ==========================================================================
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "BuildConfig.h"     // USE_INVENTORY · USE_COMBAT — 안 읽으면 아래 #if 가 조용히 0 이 된다
#include <Protocol/Protocol.h>   // ChatChar — 명령 낱말 나누기가 받는 글자 형

class CPlayer;
class CSightBroadcaster;
class CSelfNotifier;
class CGameMonitor;
class CMapManager;
#if USE_COMBAT
class CStatSystem;
class CCombatSystem;
#endif
#if USE_INVENTORY
class CItemHandler;
#endif
class CGameDataFiles;
class CEntryHandler;
#if USE_EXP && USE_DB_WORKER
class CCharacterStore;
#endif

class CPartyHandler;
class CMailHandler;
#if USE_QUEST
class CQuestHandler;
#endif
class CJobHandler;
enum class ChatCommand : uint8_t;   // GameMonitor.h — 명령 표 줄의 쓴 수 지표 칸

class CCommandHandler
{
public:
    // ★ 참조만 든다 — 부르는 쪽(CGameServer)은 넘기는 것들(CSightBroadcaster · CSelfNotifier · 게임 지표 · 맵 관리자와, 명령이 쓰는 스탯 규칙 ·
    //   공격 흐름 · 틱 번호 · CItemHandler · 기획 데이터)보다 뒤에 이것을 선언해야 한다(멤버는 선언 순서로 세워진다). 생성 중엔 쓰지 않는다.
    //   명령 하나만 쓰는 것은 그 명령의 토글 안에서 받는다 — /gm 의 스탯 규칙 · /die 의 공격 흐름과 틱 번호(USE_COMBAT) · /item 의 CItemHandler(USE_INVENTORY)
    //   · /level 의 캐릭터 저장소(USE_EXP && USE_DB_WORKER) · /quest 의 CQuestHandler(USE_QUEST). /job 의 CJobHandler 는 토글 밖(직업 처리기가 늘 있다).
    //   기획 데이터 · CEntryHandler 는 토글 밖 — /goto(토글 없음)가 맵 · 포털 표로 이름을 찾고 CEntryHandler 로 옮긴다(11-24 · 전에는 /item 만 써서 USE_INVENTORY 안이었다).
    CCommandHandler(CSightBroadcaster& sightBroadcaster, CSelfNotifier& selfNotifier, CGameMonitor& gameMonitor,
#if USE_COMBAT
                    CStatSystem& statSystem, CCombatSystem& combatSystem, const uint64_t& frameCount,
#endif
#if USE_INVENTORY
                    CItemHandler& itemHandler,
#endif
#if USE_PARTY
                    CPartyHandler& partyHandler,
#endif
#if USE_MAIL
                    CMailHandler& mailHandler,
#endif
#if USE_EXP && USE_DB_WORKER
                    CCharacterStore& characterStore,
#endif
#if USE_QUEST
                    CQuestHandler& questHandler,
#endif
                    CJobHandler& jobHandler,
                    const CGameDataFiles& gameDataFiles, CEntryHandler& entryHandler, CMapManager& mapManager)
        : _sightBroadcaster(sightBroadcaster), _selfNotifier(selfNotifier), _gameMonitor(gameMonitor),
#if USE_COMBAT
          _statSystem(statSystem), _combatSystem(combatSystem), _frameCount(frameCount),
#endif
#if USE_INVENTORY
          _itemHandler(itemHandler),
#endif
#if USE_PARTY
          _partyHandler(partyHandler),
#endif
#if USE_MAIL
          _mailHandler(mailHandler),
#endif
#if USE_EXP && USE_DB_WORKER
          _characterStore(characterStore),
#endif
#if USE_QUEST
          _questHandler(questHandler),
#endif
          _jobHandler(jobHandler),
          _gameDataFiles(gameDataFiles), _entryHandler(entryHandler), _mapManager(mapManager) {}

    // '/' 로 시작하는 채팅 — CChatHandler::RecvChat 이 방송하지 않고 넘긴다. 답은 본인에게 S2C_ERROR 한 줄.
    //   명령은 이름 → 처리 함수 표(CommandHandler.cpp COMMANDS). 지금 셋 다 운영자 전용이다. 표는 늘 있고 줄만 토글을 본다.
    //   msg 는 NUL 로 끝맺은 채팅 글자(len = 글자 수 — CChatHandler 가 받은 크기로 역산한 값).
    void Handle(CPlayer* player, const ChatChar* msg, uint16_t len);

    // 채팅 /gm 으로 운영자를 켤 수 있나 — ServerConfig [Zone] AllowDevAdmin. 끄면 운영자 아닌 사람의 /gm 은 「운영자만 쓸 수 있는 명령」이다(전투를 끈 빌드는 「모르는 명령」).
    void SetAllowDevAdmin(bool allow) { _allowDevAdmin = allow; }

private:
    // 명령 표의 한 줄 — 표 자체(COMMANDS)는 CommandHandler.cpp 에 있다(줄마다 그 명령이 기대는 토글을 본다).
    using Runner = void (CCommandHandler::*)(CPlayer*, const std::vector<std::string>&);
    struct Command
    {
        const char* name;    // "/item" — 채팅 첫 낱말과 같아야 한다
        Runner      run;
        const char* usage;   // 쓰는 법 — 인자 거절 답(ReplyUsage)이 읽는다. 「쓰는 법: 」 은 답이 붙인다
        ChatCommand id;      // 쓴 수 지표 칸(GameMonitor _chat._commandUsed)
    };
    static const Command COMMANDS[];

    // 인자 거절 — 그 명령 줄의 쓰는 법을 답하고 거절 지표(BAD_ARGS)를 센다. 명령마다 같은 두 줄을 적던 것을 모았다
    void ReplyUsage(CPlayer* player, const char* name);

    void RunHelpCommand(CPlayer* player, const std::vector<std::string>& words);   // /help — 이 빌드의 명령 표를 쓰는 법으로 한 줄씩(토글 없음)
    void RunGotoCommand(CPlayer* player, const std::vector<std::string>& words);   // /goto <맵 이름|번호|몬스터 이름> — 그 맵으로 · 그 몬스터가 나오는 자리로(토글 없음 · 몬스터는 USE_MONSTER)
    void RunJobCommand(CPlayer* player, const std::vector<std::string>& words);    // /job [직업 이름|번호] — 되돌리기 · 바로 그 직업으로(CJobHandler::GmSetJob · 토글 없음)

#if USE_PARTY
    void RunPartyCommand(CPlayer* player, const std::vector<std::string>& words);  // /party <이름> — 파티에 부르기
#endif
#if USE_MAIL
    void RunAccMailCommand(CPlayer* player, const std::vector<std::string>& words);   // /accmail — 계정 우편 지급(CMailHandler::RunAdminSend)
#endif
#if USE_INVENTORY
    void RunItemCommand(CPlayer* player, const std::vector<std::string>& words);   // /item <이름|번호> [개수] — 가방에 바로 넣기
#endif
#if USE_COMBAT
    void RunGmCommand(CPlayer* player, const std::vector<std::string>& words);     // /gm — GM 모드 켜고 끄기(Player.h GM 칸)
    void RunDieCommand(CPlayer* player, const std::vector<std::string>& words);    // /die — 그 자리에서 쓰러지기(CCombatSystem::Kill)
#endif
#if USE_EXP
    void RunLevelCommand(CPlayer* player, const std::vector<std::string>& words);  // /level <레벨> — 레벨을 그 값으로(CStatSystem::SetLevel)
#endif
#if USE_MONSTER
    void RunRegenCommand(CPlayer* player, const std::vector<std::string>& words);  // /regen — 지금 존의 출현 구역을 다 채우기(CMonsterManager::RequestRegenAll)
    void RunSummonCommand(CPlayer* player, const std::vector<std::string>& words); // /summon <이름|번호> [수] — 내 둘레에 몬스터 부르기(CMonsterManager::RequestSummon)
#endif
#if USE_QUEST
    void RunQuestCommand(CPlayer* player, const std::vector<std::string>& words);  // /quest <이름|번호> <채움|처음> — 퀘스트 채움 · 처음(CQuestHandler::GmFill · GmReset)
#endif

    CSightBroadcaster&     _sightBroadcaster;   // /gm 의 체력·속도 알림(본인 + 주변)
    CSelfNotifier&         _selfNotifier;       // 명령 답(알림 한 줄) · /gm 의 내 스탯·마력
    CGameMonitor&          _gameMonitor;        // 명령 거절 · /gm 켜고 끈 수(_chat) · /item 넣은 수(_inventory)
#if USE_COMBAT
    CStatSystem&           _statSystem;         // /gm 의 스탯 다시 세우기
    CCombatSystem&         _combatSystem;       // /die 의 쓰러뜨리기
    const uint64_t&        _frameCount;         // 게임 루프의 틱 번호 — 빌린 것, 읽기만(/die 의 죽은 프레임 = 부활 시각의 기준)
#endif
#if USE_INVENTORY
    CItemHandler&          _itemHandler;        // /item 뒤 바뀐 칸 내보내기(칸 패킷 + DB)
#endif
    const CGameDataFiles&  _gameDataFiles;      // 아이템 표(/item 이름 찾기) · 맵 · 포털 표 · 몬스터 · 출현 구역 표(/goto 이름 찾기) · 퀘스트 표(/quest) · 직업 표(/job)
    CEntryHandler&         _entryHandler;       // /goto 의 옮기기(GmGotoMap)
#if USE_PARTY
    CPartyHandler&         _partyHandler;       // /party 이름
#endif
#if USE_MAIL
    CMailHandler&          _mailHandler;        // /accmail
#endif
#if USE_EXP && USE_DB_WORKER
    CCharacterStore&       _characterStore;     // /level 로 올렸을 때 틱 끝 저장 요청(SaveReason::LEVELUP — 처치 보상과 같은 길)
#endif
#if USE_QUEST
    CQuestHandler&         _questHandler;       // /quest 채움 · 처음
#endif
    CJobHandler&           _jobHandler;         // /job 되돌리기 · 바로 그 직업으로
    CMapManager&           _mapManager;         // 존 찾기(/gm · /die · /regen) · 방 맵인가(/regen)
    bool                   _allowDevAdmin = false;   // SetAllowDevAdmin
};
