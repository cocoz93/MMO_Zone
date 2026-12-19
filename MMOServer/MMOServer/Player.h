#pragma once

#include <Identity/GameIds.h>
#include <Identity/CharacterName.h>        // CHAR_NAME_MAX_LEN
#include <Identity/CharacterLookBlob.h>    // 몸 겉모습
#include <cstdint>
#include <string>
#include <random>
#include <memory>        // 우편 대기 문장 칸(std::unique_ptr<MailDraft>)
#include <vector>        // 버리기 잠금 목록(_discardLocks)

#include "BuildConfig.h" // USE_MAIL — 간접 포함에 기대지 않는다
#include "Character.h"   // CCharacter ← CActor · Direction · MoveState
#include "CharacterComponents.h"   // 컴포넌트를 값으로 든다
#include "SkillTable.h"  // USE_SKILL — MAX_SKILL_BOOK(저장 사본 칸 수). 헤더 안에서 스스로 토글을 본다
#include "Inventory.h"   // USE_INVENTORY — 헤더 안에서 스스로 토글을 본다
#include "RoomLockoutBlob.h"   // 보스방 잠금 목록의 칸 꼴
#include "QuestLog.h"    // USE_QUEST — 헤더 안에서 스스로 토글을 본다
#if USE_FRIEND
#include "FriendBook.h"  // 친구 목록 사본 — 토글을 안 보는 순수 자료라 여기서 가른다
#endif

#if USE_MAIL
struct MailDraft;   // 우편 대기 문장 — 정의는 MailDraft.h(DB 헤더를 여기서 안 읽는다 · 생성자·소멸자가 Player.cpp 에 있어 앞 선언으로 된다)
#endif

// CPlayer — 사람이 조종하는 캐릭터.
//   좌표·섹터·이동은 CActor 에, HP·표시는 CCharacter 에 있다.
//   여기 남은 것은 조종 세션·캐릭터 번호·이동 예산·운영자처럼 "사람이 붙어 있어야" 말이 되는 것뿐이다.
//
// [세션] _sessionId 는 여기에만 있다 — 패킷을 받는 쪽은 플레이어뿐이라 보내는 함수
//        (CSessionHub::SendPacket 과 게임 서버·그 모듈들의 SendXxx)가 전부 CPlayer* 만 받는다. 몬스터를 넘기면 컴파일이 안 된다.
//        섹터 목록(CCharacter*)에서 받는 쪽을 고를 때는 As<CPlayer>(Character.h) 로 확인 후 내려 바꾼다.
class CPlayer : public CCharacter
{
    friend class CSessionHub;  // 세션 칸의 주인 — 칸에 넣을 때 세션을 붙이고, 찾기(재사용 가드)·보내기가 읽는다
    friend class CEntryHandler; // 접속 세션 → 플레이어 관문 — 같은 캐릭터 걷어내기가 옛 세션을 읽어 끊고, 존 이동 요청이 세션 없는 플레이어를 거른다(게임 서버 나누기 12 단계)
    friend class CCharacterStore; // 캐릭터 저장소 — 저장 묶음에 주인(세션)을 적고, 회신과 틱 끝 목록이 그 세션으로 주인을 찾는다(저장 플랜 C)
    friend class CChannelListFlow; // 채널 목록 — 월드 서버의 답이 올 때 세션으로 다시 찾으려고 세션 번호를 적어 둔다
    friend class CChannelMoveFlow; // 다른 존 서버로 채널 바꾸기 — 저장·답을 기다리는 동안 세션 번호로 사람을 다시 찾는다
    friend class CMailHandler;     // 우편 — 우편 잡에 세션 번호를 실어 회신이 오면 그 번호로 사람을 다시 찾는다(USE_MAIL)
    friend class CCombatHandler;   // 외우는 주문 — 외우는 사람을 세션 번호로 들고 틱마다 그 번호로 다시 찾는다(TickCasts · USE_SKILL · 12-09)
    friend class CFriendHandler;   // 친구 — 친구 잡 · 월드 패킷의 받는 사람을 세션 번호로 들고 다시 찾는다(USE_FRIEND · 12-16)

public:
    CPlayer();
    ~CPlayer() override;

    // As<CPlayer> 판정 — Character.h As
    static bool IsA(const CCharacter& c) { return c._kind == CharacterKind::PLAYER; }

    // ── 컴포넌트 — 사람은 셋을 다 든다(CharacterComponents.h). 생성자 몸에서 CCharacter 컴포넌트 자리에 붙인다 ──
    CHealthComponent _health;
    CAttackComponent _attack;
#if USE_COMBAT
    CBuffComponent   _buffs;

    // 틱 끝에 보낼 스탯 몫(StatChange 비트 — StatSystem.h). CStatSync 만 켜고 끈다 — 0 이 아니면 그 목록에 들어 있다(StatSync.h).
    uint8_t _statDirty = 0;
#endif

    bool _isAdmin;        // 운영자 여부

    // ── GM 모드 — 운영자가 채팅 /gm 으로 켜고 끈다(CCommandHandler::RunGmCommand) ──
    //   켜면 속도·최대 체력·공격력을 아래 값으로 — 체력·공격력은 스탯을 세우는 한 곳(CStatSystem::RecalcStats)이 레벨 표 대신 쓴다.
    //   저장하지 않는다 — 접속마다 꺼진 채 시작한다. 존을 넘어도(포털·마을 부활) 같은 CPlayer 라 그대로 켜져 있다.
    //   값은 운영 도구 값이라 기획 표가 아니라 여기 둔다.
    static constexpr int32_t GM_SPEED     = 21;        // 칸/초 — 게임 기본 7([Game] PlayerSpeed)의 3배
    static constexpr int32_t GM_MAX_HP    = 1000000;   // 보스 평타(30)로는 닳지 않는 크기
    static constexpr int32_t GM_ATTACK    = 3000;      // 구렁이(체력 30000 · 방어 0)를 열 대 — 체력 반에서 거는 격노를 볼 틈이 남는다
                                                       //   (10-15 기준. 10-18 부터 구렁이 300 · 뱀왕 1000 이라 둘 다 한 대 — 값을 낮출지는 정하지 않았다)
    bool    _gmMode        = false;
    // 켜기 직전 체력 · 마력 — 끌 때 이 값을 넘지 않게 깎는다(공짜 회복 없음 · CStatSystem::SetGmMode — 11-25 /test 를 /gm 에 합치며).
    //   켤 때만 적는다. 저장하지 않는다(GM 모드와 같이 접속마다 꺼진 채 시작)
    int32_t _gmHpBefore    = 0;
    int32_t _gmMpBefore    = 0;
    int32_t _baseSpeed     = 0;   // 버프·GM 없는 바탕 속도 — 입장 때 정해진다. 지금 속도 _speed 는 스탯 세우기가 이 값으로 세운다(CStatSystem::BuildStats)

    // USE_DB_WORKER: 캐릭터 식별자 (1단계는 스폰 시 서버가 임시 부여, 2단계는 접속 핸드셰이크로 수신)
    CharacterId _characterId = NO_CHARACTER;
    // 진짜 계정 번호 — 입장 번호로 들어온 사람만 값이 있다(입장 대기 명단에서 얻는다). 개발용 입장은 NO_ACCOUNT.
    //   저장 열쇠가 아니다(저장은 위 캐릭터 번호) — 한 계정 한 캐릭터 판정(CEntryHandler)에 쓴다.
    AccountId _accountId = NO_ACCOUNT;
    // USE_DB_WORKER: 마지막 저장 이후 위치가 바뀌었는지 (주기 저장 대상 선별, 저장 후 리셋)
    //   정지·접속·존 변경·경계 클램프 때 켠다. 레벨·경험치·체력·마력은 여기가 아니라 아래 _dbSaved 비교로 본다.
    bool _dbDirty = false;

    // USE_DB_WORKER: 마지막으로 저장 잡에 실은 레벨·경험치·체력·마력·돈·쿨타임 칸 — 주기 저장 판정(CCharacterStore::ShouldSave)이 지금 값과 비교한다.
    //   ★ 비교로 보는 이유 — 레벨·경험치·체력·마력은 바뀌는 자리가 여럿이다(피해·부활·물약·스킬 비용·레벨업·입장 보정).
    //     자리마다 _dbDirty 를 켜면 하나를 빠뜨려도 컴파일·화면이 멀쩡하고, 정지한 사람의 그 변경만 조용히 안 써진다.
    //   위치는 비교하지 않는다 — 이동 중(MOVING)은 매 주기 저장하고, 멈출 때 위 _dbDirty 를 켠다.
    //   쿨타임은 단조 시각 그대로 든다 — 묶은 바이트(실제 시각)로 견주지 않는 까닭은 CCharacterStore::CooldownsChanged.
    //   버프는 안 든다 — 버프만 바뀌었다고 저장하지 않는다(CCharacterStore::CharRowChanged).
    struct DbSavedValues
    {
        int32_t level = 0;
        int64_t exp   = 0;
        int32_t hp    = 0;
        int32_t mp    = 0;
        int64_t money = 0;   // 가진 돈 — 가방을 끈 빌드는 늘 0 끼리 견준다(CCharacterStore::MakeCharRow)
        int32_t job   = 0;
#if USE_SKILL
        int64_t  skillReadyAtMs[MAX_SKILL_BOOK] = {};      // _attack._skillBook 의 readyAtMs 사본 — 칸 = 목록 자리(목록은 입장 때 한 번 채우고 순서가 안 바뀐다 — 고르기는 뒤에 붙이기만. 운영자 /job 되돌리기만 직업 기술을 빼 자리를 당기고 바로 저장(JOB)으로 사본을 다시 맞춘다)
#endif
    };
    DbSavedValues _dbSaved;

    // USE_DB_WORKER: 비행 기록 — 워커에 넘겼고 회신을 아직 못 받은 저장 묶음(캐릭터당 하나). 저장소(CCharacterStore)만 읽고 쓴다.
    //   「표시는 DB 확정 회신 때만 지운다」를 이 칸으로 지킨다 — 실을 때 표시를 여기로 옮기고, 성공 회신에 버리고,
    //   실패 회신에 되살린다(save-unify-plan.md 「비행 기록」 · 상태 전이 표).
    struct DbFlight
    {
        uint32_t      nextNo      = 1;       // 다음 묶음 번호(캐릭터마다 1 부터)
        uint32_t      bundleNo    = 0;       // 비행 중 묶음 번호 · 0 = 비행 없음
        bool          again       = false;   // 비행 중에 계기가 와서 판정이 참이었다 = 다시 필요(성공 회신 뒤 틱 끝에 다시)
        bool          listed      = false;   // 이번 틱 끝 목록에 올라 있다(목록 중복 막기)
        bool          lockRetry = false;     // 배포 행 잠금으로 되돌린 저장
        bool          retryListed = false;   // 재시도 목록에 올라 있다(되살린 묶음 — 목록 중복 막기)
        bool          posDirty    = false;   // 실을 때의 _dbDirty — 실패면 되살린다
        bool          fenced      = false;   // 펜스를 받았다 — 이 메모리는 진실이 아니다. 끊길 때까지 저장을 안 내고, 나갈 때 기록도 안 남긴다
        bool          handoffWanted = false; // 다른 존 서버로 넘어가려 한다 — 다음에 내는 묶음의 번호를 handoffBundleNo 에 적는다
        uint32_t      handoffBundleNo = 0;   // 그 묶음의 번호 · 이 회신이 넘김 저장의 확정이다. 켜기 전에 떠난 묶음은 입력을 막기 전 값이라 안 친다
        bool          paired      = false;   // 짝 고리(거래)가 걸려 있다 — 짝 묶음이 확정될 때까지 혼자 묶음을 안 낸다(CCharacterStore 「짝 저장」)
        DbSavedValues savedBefore;           // 실을 때의 _dbSaved(싣기 전 값) — 실패면 되돌린다
#if USE_INVENTORY
        CInventory::SlotBits slots;          // 실은 가방 칸 — 실패면 가방 저장 표시로 되살리고, 나갈 때·종료 묶음엔 표시와 합쳐 싣는다
#endif
#if USE_MAIL
        std::unique_ptr<MailDraft> mail;     // 실은 우편 문장 — 성공이면 확정 알림(IMailStoreEvents::OnMailSaved) · 실패면 _mailDraft 로 되돌린다
#endif
#if USE_QUEST
        std::vector<QuestProgress> quests;   // 실은 퀘스트 진행 줄 — 실패면 진행 기록의 저장 표시로 되살리고(번호만 본다), 나갈 때·종료 묶음엔 표시와 합쳐 싣는다.
                                             //   가방 칸 비트(slots)와 같은 몫 — 퀘스트를 안 받는 사람(더미 전부)은 늘 비어 있어 자리를 안 쓴다
#endif
    };
    DbFlight _dbFlight;
#if USE_MAIL
    // 우편 대기 문장 — 칸·돈을 줄인 뒤 다음 묶음에 실을 우편 문장(mail-plan.md 5절). 평소 비어 있다(사람마다 약 800바이트를 늘리지 않게).
    //   ready=false = 받는 이름 찾기 왕복 중인 초안이라 묶음에 안 실린다. 저장소(CCharacterStore)가 묶음으로 옮기고 우편 규칙이 채운다.
    std::unique_ptr<MailDraft> _mailDraft;

    // 사람별 우편 상태 — 한 사람의 우편 동작을 한 번에 하나로 묶는다(mail-plan.md 7절 전이 표). IDLE 이 아니면 새 우편 요청을 BUSY 로 거절하고,
    //   거래 신청(CTradeSystem::Busy)과 다른 존 서버로 채널 바꾸기(CChannelMoveFlow::Check)도 BUSY 로 막는다.
    //   바꾸는 쪽 = 우편 규칙(CMailSystem) · 우편 핸들러(잡을 못 넣었을 때 IDLE 로 되돌리기). 이름에 DELETE 를 안 쓴다(윈도 헤더 매크로).
    //   계정 우편 상태(ACC_*)의 답은 서버 간 답(CAccountMailClient — 시한 3초 · 끊기면 바로 끝)이거나 DB 잡 회신이다.
    enum class MailOp : uint8_t
    {
        IDLE,
        LIST,        // LIST 회신을 기다린다
        READ,        // READ_BODY 회신을 기다린다
        ERASE,       // ERASE 회신을 기다린다
        FIND,        // 보내기 — 받는 이름 찾기(FIND_RECEIVER) 회신을 기다린다. 대기 문장은 ready=false 초안
        SEND_SAVE,   // 보내기 — 칸·돈을 줄였다. 문장이 든 묶음의 성공 회신을 기다린다(실패면 다시 실려 상태 유지)
        TAKE_READ,   // 받기 — READ_ONE 회신을 기다린다
        TAKE_SAVE,   // 받기 — 가방에 넣었다. 묶음의 성공 회신을 기다린다
        ACC_LIST,         // 계정 우편 목록 — 한 장(LIST_ACK)을 기다린다. 더 있으면 다음 장을 묻는다(최대 MAIL_LIST_MAX 통)
        ACC_READ,         // 계정 우편 읽기 — READ_ACK 를 기다린다
        ACC_TAKE_READ,    // 계정 우편 받기 — 읽기 답(READ_ACK)으로 그 우편의 상태를 본다
        ACC_CHECK_MOVED,  // 계정 우편 받기 — 「이미 옮겼나」(FIND_MOVED) 회신을 기다린다. 입장 때 이어서 처리도 여기서 시작한다
        ACC_OTHER_NAME,   // 계정 우편 받기 — 받는 중인 다른 캐릭터의 이름(FIND_NAME) 회신을 기다린다
        ACC_CLAIM,        // 계정 우편 받기 — 받는 중 표시(CLAIM_ACK) 답을 기다린다
        ACC_TAKE_SAVE,    // 계정 우편 받기 — 가방에 넣었다. 묶음의 성공 회신을 기다린다(확정되면 DONE 을 보낸다)
        ACC_ERASE,        // 계정 우편 지우기 — ERASE_ACK 를 기다린다
    };
    MailOp _mailOp = MailOp::IDLE;
    // 입장 때 이어서 처리 중인 계정 우편 받기 — 결과를 action=RESUME 으로 알리고, 끝나면 수를 다시 묻는다(mail-plan.md 6절 「입장 때 다시 처리」).
    //   켜는 곳 = CMailSystem::BeginAccResume · 끄는 곳 = End · Confirm(상태가 IDLE 로 갈 때 같이)
    bool _mailResume = false;
#endif
    bool     _channelListAsking = false;   // 채널 목록을 월드 서버에 묻는 중 — CChannelListFlow 만 쓴다

    // 다른 존 서버로 채널 바꾸는 중 — IDLE 이 아니면 CGameServer::OnReceived 가 이 사람의 입력을 버린다.
    //   저장 뒤에 값이 바뀌면 그 값은 사라지므로 막는다(world-server-plan.md 5.7)
    enum class ChannelMoveOp : uint8_t
    {
        IDLE,
        SAVING,   // 확정 저장을 기다린다
        ASKING,   // 캐릭터 서버의 입장 번호를 기다린다
        ARRIVING, // 목적지에서 도착 응답과 DB 확정을 기다린다
    };
    ChannelMoveOp _moveOp = ChannelMoveOp::IDLE;

    // USE_DB_WORKER: 주인 열 둘 — 불러올 때 받은 값을 들고 있다가 저장 묶음마다 싣는다. DB 의 값과 다르면 저장이 거절된다(펜스 · CDBWorker::RunBundleOnce)
    int32_t  _ownerZone = 0;
    uint64_t _ownerSeq  = 0;

    // 보스방 다시 들어가기 잠금 — 캐릭터 데이터다. 존 서버 메모리에 두면 다른 존 서버로 옮겨 피한다(world-server-plan.md 5.10).
    //   넣기·판정은 Room.h, 저장·불러오기는 CCharacterStore. 칸은 많아야 RoomLockoutBlob::MAX_SLOTS
    std::vector<RoomLockoutBlob::Lockout> _roomLockouts;

    // ── 레벨과 경험치 ──
    // 사람만 쌓는다. CCharacter 에 안 올리는 이유 — 몬스터가 레벨을 쓸 자리가 아직 없고,
    //   몬스터가 주는 경험치는 몬스터의 레벨이 아니라 종류별 기획 값이다(Monster.h 의 경계 물음과 같은 결).
    // ★ _exp 는 "지금까지 얻은 총합"이고 표의 필요치도 같은 기준이다 — 레벨 안에서 다시 0부터 안 센다.
    //   그래서 레벨업 판정이 한 줄이고, 한 번에 여러 레벨이 올라도 넘친 경험치가 안 사라진다.
    int32_t _level = 1;
    int64_t _exp   = 0;

    // ── 직업 ── JobTable.csv 번호. 0 = 아직 안 고름(입장은 된다 — 공용 기술만, 스탯은 기본 직업 줄). 정해지면 안 바뀐다(CJobHandler).
    //   CCharacter 에 안 올리는 이유는 레벨과 같다. 직업이 가르는 값은 표에 있고 이 칸은 번호뿐이다(JobTable.h [클래스 없음]).
    int32_t _job = 0;

    // ── 이름 · 몸 겉모습 ── 정식 입장으로 들어온 캐릭터만 값이 있다(character_roster 를 읽어 세운다 · EntryHandler).
    //   둘 다 입장 뒤 안 바뀐다. 비어 있으면(첫 칸 0 · gender 0) 이름·몸 패킷을 안 보낸다 — 옛 행과 더미의 바이트가 그대로다.
    //   와이어 칸(Protocol.h BodyLook)을 직접 안 드는 까닭 — DB 칸을 읽는 형식은 CharacterLookBlob 한 곳이 안다.
    char16_t _name[CHAR_NAME_MAX_LEN] = {};
    CharacterLookBlob::Look _body{};

#if USE_PARTY
    // ── 파티 ── 0 = 파티 없음. 쓰는 곳은 CPartyCopy 뿐이다(월드 서버의 명단을 받을 때). 저장하지 않는다(접속마다 0 — 월드 서버의 명단이 채운다).
    //   파티원 목록의 진실은 월드 서버 CPartySystem 이고 이것은 사본이다 — 공격 후보 거르기(CombatSystem.cpp)가 매번 파티 목록을 안 뒤지게 한다.
    int32_t _partyId = 0;
#endif

#if USE_DUEL
    // ── 결투 상대 ── NO_ACTOR = 결투 없음. 쓰는 곳은 CDuelSystem 뿐이다(열 때 서로 넣고 끝낼 때 지운다). 저장하지 않는다(접속마다 없음).
    //   결투 목록의 진실은 CDuelSystem 이고 이것은 사본이다 — 공격 흐름(CombatSystem.cpp)이 「서로 결투 상대인가」를 목록을 안 뒤지고 본다(_partyId 와 같은 꼴)
    ActorId _duelWith = NO_ACTOR;
#endif

    // C2S_MOVE_START 좌표 수용의 초당 이동량 예산 (치트 방지).
    //   수용은 IDLE 전이 때마다 일어나므로 STOP/START 연타로 무제한 순간이동이 가능했다.
    //   경과 시간만큼 자기 속도에 비례해 적립하고, 수용한 거리만큼 차감한다.
    //   초기값 0 + 프레임 0 = 첫 수용 시 경과가 커서 상한까지 적립됨(스폰 직후 만충과 동일).
    float    _moveBudget = 0.0f;       // 남은 예산 (타일)
    uint64_t _moveBudgetFrame = 0;     // 마지막 적립 프레임 (CGameServer::_frameCount 기준)

#if USE_INVENTORY
    // ── 가방 ──
    // 사람만 갖는다(몬스터가 떨어뜨리는 것은 몬스터의 가방이 아니라 종류별 기획 값이 된다).
    //   칸을 바꾼 자리는 반드시 CItemHandler::FlushInventory 를 불러야 클라·DB 에 나간다.
    //   ★ 맨 끝에 두는 이유 — 칸 61개(가방 60 + 무기 칸, 약 500B · 창고를 켜면 81개로 더 크다)라 앞에 끼우면 이동 쪽 필드들이 캐시 줄 여러 개 뒤로 밀린다.
    //     가방은 명령·물약 때만 본다.
    CInventory _inventory;

    // 아이템을 다시 쓸 수 있는 프레임(CGameServer::_frameCount 기준) — 성공했을 때만 앞으로 민다.
    //   서버가 틱 수로 잰다(클라 연타·매크로로 물약을 한꺼번에 마시지 못하게). 0 = 바로 쓸 수 있다.
    uint64_t _itemUseReadyFrame = 0;

#if USE_DROP && USE_DB_WORKER
    // 버리기 잠금 — 내가 버린 땅 아이템 중 내 저장이 아직 DB 에 확정 안 된 것. 그동안 남은 못 줍는다(나는 줍는다 · CGroundItemManager::DropDiscarded).
    //   넣는 곳 CItemHandler::RecvDiscard · 푸는 곳 CItemHandler::OnSaveConfirmed(needNo 이상인 묶음의 OK 회신) ·
    //   나갈 때 남은 것은 CItemHandler::OnLeavingGame 이 센다(풀지 않는다 — 확정됐는지 모른다. 60초 뒤 사라진다).
    //   평소 비어 있다(버린 뒤 저장 왕복 동안만 — 12-11 실측 가운데 52ms) — 할당은 버릴 때만
    struct DiscardLock
    {
        int32_t  groundId = 0;
        ZoneId   zoneId   = NO_ZONE;   // 버린 존 — 그 사이 맵을 옮겨도 그 존에서 찾는다
        int32_t  sectorX  = 0;
        int32_t  sectorY  = 0;
        uint32_t needNo   = 0;   // 이 번호 이상인 묶음의 OK 회신이 확정이다(CCharacterStore::NextBundleNo)
    };
    std::vector<DiscardLock> _discardLocks;
#endif

#if USE_EQUIP
    // 다시 끼우거나 뺄 수 있는 프레임 — 물약과 따로 센다(물약 직후에 무기를 바꿔도 안 막히게).
    //   성공했을 때만 앞으로 민다. 연타 한 번이 칸 패킷 둘이라 사람당 초당 상한을 두는 것이다
    //   (DB 는 틱 끝 묶음 하나라 연타가 저장 수를 늘리진 않는다 — 저장 플랜 C 전에는 「DB 두 줄」도 까닭이었다).
    uint64_t _equipReadyFrame = 0;
#endif
#endif

#if USE_QUEST
    // ── 퀘스트 진행 ── 정본(QuestLog.h). 바꾸는 곳은 CQuestSystem 하나(불러오기 빼고). 처치마다 세기가 진행 중 목록만 훑는다.
    //   맨 끝에 두는 까닭 — 가방과 같다(받기 · 완료 · 처치 때만 본다 · 이동 쪽 필드를 밀지 않게)
    CQuestLog _quests;
#endif

#if USE_FRIEND
    // ── 친구 목록 ── 사본(정본은 DB character_friend · FriendBook.h). 고치는 곳은 CFriendHandler 하나. 요청 · 알림 때만 본다 — 맨 끝(가방과 같은 까닭)
    CFriendBook _friends;
#endif

private:
    // 이 플레이어를 조종하는 네트워크 세션. -1 = 아직 없음 — 스폰 경로(CEntryHandler::SpawnPlayer)가
    //   EnterZone → 세션 부여(CSessionHub::AddPlayer) 순이라 EnterZone 시점엔 잠시 -1 이다. SendPacket 이 이 값을 검사한다.
    SessionId _sessionId = NO_SESSION;
};

#if USE_PARTY
// 캐릭터의 파티 번호 — 사람이면 _partyId, 몬스터면 0(파티가 없다). 공격 후보 거르기(CombatSystem.cpp 후보 함수 둘)가
//   「때린 쪽과 같은 파티인가」를 볼 때 쓴다 — 0 은 「파티 없음」이라 0 끼리는 같은 파티가 아니다(부르는 쪽이 때린 쪽 0 을 먼저 거른다).
inline int32_t PartyIdOf(const CCharacter* c)
{
    const CPlayer* p = As<CPlayer>(c);
    return (p != nullptr) ? p->_partyId : 0;
}
#endif

#if USE_DUEL
// 두 캐릭터가 서로를 결투 상대로 드나 — 둘 다 사람이고 서로의 _duelWith 가 상대의 번호일 때만 참(한쪽만 들면 거짓).
//   공격 흐름(CombatSystem.cpp — 맞힌 뒤 처리 · 파티 거르기 둘)이 결투 처리를 열지 볼 때 쓴다. 몬스터 · NPC 는 늘 거짓
inline bool IsDuelPair(const CCharacter* a, const CCharacter* b)
{
    const CPlayer* pa = As<CPlayer>(a);
    const CPlayer* pb = As<CPlayer>(b);
    return pa != nullptr && pb != nullptr && pa != pb
        && pa->_duelWith != NO_ACTOR && pa->_duelWith == pb->_actorId && pb->_duelWith == pa->_actorId;
}
#endif
