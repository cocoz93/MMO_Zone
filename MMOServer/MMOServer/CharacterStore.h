// ==========================================================================
// CCharacterStore — 캐릭터 저장소: DB 워커를 들고 불러오기·저장을 맡는다 (게임 서버 나누기 4 단계 · B3 · USE_DB_WORKER)
//
// [책임]
//  - DB 워커(CDBWorker)의 주인 — 띄우기(Init) · 멈추기(Shutdown: 전원 최종 저장 → 드레인 → 종료)
//  - 저장 — 바뀐 자리는 표시만 하고, 계기 넷(주기 · 틱 끝 요청 · 나갈 때 · 종료)이 묶음 하나(바뀐 캐릭터 행 + 저장 안 된 칸)를 만든다.
//    표시는 DB 확정 회신 때만 지운다(실을 때 비행 기록으로 옮기고 실패면 되살림) · 캐릭터당 비행 중 묶음은 하나 ·
//    나간 사람의 묶음은 떠난 기록으로 들고 확정될 때까지 다시 싣는다(저장 플랜 C — save-unify-plan.md)
//    저장 대상 판정과 「마지막으로 실은 값」 사본(_dbSaved)도 여기서 다룬다
//  - 불러오기 요청 · 회신 꺼내기(ProcessDbResults) — 저장 회신을 먼저 처리하고, 불러오기 결과는 알림(ICharacterLoadEvents)으로 넘긴다
//    (누가 어떻게 들여보낼지는 모른다 · 그 캐릭터의 떠난 기록이 확정 전이면 실패로 넘긴다)
//  - 불러온 행을 캐릭터 칸으로 — 쿨타임·버프 묶음 풀기(UTC → 단조 시각) · 가방 줄 넣기(검사하고 안 맞는 줄은 세고 건너뜀)
//
// [경계]
//  게임 중인 플레이어를 도는 것은 세션 허브(CSessionHub::ForEachPlayer)로 한다. 버프 되살리기는 효과 규칙(CBuffSystem::Restore)에 맡긴다.
//  게임 루프가 틱 시작에 읽은 두 시각으로 UTC와 단조 시각을 변환한다.
//
// [모르는 것]
//  입장 절차(대기표 · 어느 존에 들여보낼지 · 스폰) · 패킷. 불러오기 결과를 받는 쪽은 알림 통로 뒤에 있다(CEntryHandler — 게임 서버 나누기 12 단계).
//  존·세션은 값만 다룬다 — 존 번호를 맵 번호로 바꾸기(CMapManager::GetMapIdFromZoneId)만 빌려 쓰고, 세션 번호는 불러오기 열쇠로 실어 나르기만 한다.
// ==========================================================================
#pragma once

#include <Identity/GameIds.h>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <functional>
#include <vector>

#include "BuildConfig.h"   // USE_DB_WORKER · USE_COMBAT · USE_INVENTORY — 안 읽으면 아래 #if 가 조용히 0 이 된다
#include "CombatTime.h"
#include "DB/DBWorker.h"   // CDBWorker · DBConfig · DBCharRow · DBSaveBundle · DBSaveReply · DBInvRow · DBLoadJob · DBResult

#if USE_DB_WORKER

class CPlayer;
class CSessionHub;
class CGameMonitor;
class CGameDataFiles;
enum class SaveReason : uint8_t;    // 틱 끝 요청의 사유 · 묶음의 계기 — 정의는 지표 라벨과 같이 GameMonitor.h
enum class SaveTrigger : uint8_t;
#if USE_COMBAT
class CBuffSystem;
#endif

// 불러오기 결과를 넘기는 통로 — 받는 쪽이 판정(찾음·없음·실패)하고 들여보낸다(게임 서버 나누기 0-③ ⑷ — 저장소가 입장 절차를 모르게).
//   CEntryHandler 가 구현한다(게임 서버 나누기 12 단계 — 전에는 CGameServer). 시스템 알림(ICombatEvents 등)과 같은 꼴 — 순수 가상이라 빠뜨리면 컴파일이 안 된다.
class ICharacterLoadEvents
{
public:
    virtual ~ICharacterLoadEvents() = default;

    // 불러오기 결과 1건 처리 — 판정 후 스폰. 회신 큐에서 꺼낸 차례대로 온다.
    //   result 는 이 부름 동안만 살아 있다(회신 큐 원소 — 들고 있으면 안 된다). nowNs = 꺼낸 순간(지연 계측의 끝).
    virtual void OnCharacterLoaded(const DBResult& result, int64_t nowNs) = 0;
};

#if USE_MAIL
// 우편의 DB 회신을 넘기는 통로 — 받는 쪽(CMailHandler)이 사람을 다시 찾아 우편 절차를 잇는다(mail-plan.md 5절 · 8절).
//   저장소는 우편 규칙을 모른다 — 회신을 꺼낸 차례대로 넘기기만 한다(불러오기 결과 통로와 같은 꼴).
class IMailStoreEvents
{
public:
    virtual ~IMailStoreEvents() = default;

    // 우편 잡 회신 1건 — reply 는 이 부름 동안만 살아 있다(회신 큐 원소)
    virtual void OnMailDbReply(const DBMailReply& reply) = 0;
    // 우편 문장이 실린 묶음이 확정됐다 — player = 살아 있는 사람 · nullptr = 떠난 기록으로 확정(사람은 없지만 계정 우편 받기는
    //   계정 서버에 끝났다고 알려야 한다 — mail-plan.md 6절 7번). stmt 는 이 부름 동안만 살아 있다.
    virtual void OnMailSaved(CPlayer* player, const DBMailStmt& stmt) = 0;
};
#endif

#if USE_FRIEND
// 친구의 DB 회신을 넘기는 통로 — 받는 쪽(CFriendHandler)이 사람을 다시 찾아 추가 · 삭제를 끝낸다(12-16 친구 목록 설계 4-2절).
//   저장소는 친구 규칙을 모른다 — 회신을 꺼낸 차례대로 넘기기만 한다(우편 회신 통로와 같은 꼴).
class IFriendStoreEvents
{
public:
    virtual ~IFriendStoreEvents() = default;
    // 친구 잡 회신 1건 — reply 는 이 부름 동안만 살아 있다(회신 큐 원소)
    virtual void OnFriendDbReply(const DBFriendReply& reply) = 0;
};
#endif

class CCharacterStore
{
public:
    // ★ 참조만 든다 — 부르는 쪽(CGameServer)은 넘기는 것들(세션 허브 · 게임 지표 · 기획 데이터 · 효과 규칙 · 전투 시각)보다 뒤에
    //   이것을 선언해야 한다(멤버는 선언 순서로 세워진다). 생성 중엔 쓰지 않는다.
    CCharacterStore(CSessionHub& sessionHub, CGameMonitor& gameMonitor, const CGameDataFiles& gameDataFiles,
#if USE_COMBAT
                    CBuffSystem& buffSystem,
#endif
                    const CombatTime& combatTime, ICharacterLoadEvents& loadEvents
#if USE_MAIL
                    , IMailStoreEvents& mailEvents
#endif
#if USE_FRIEND
                    , IFriendStoreEvents& friendEvents
#endif
                    )
        : _sessionHub(sessionHub), _gameMonitor(gameMonitor), _gameDataFiles(gameDataFiles)
#if USE_COMBAT
        , _buffSystem(buffSystem)
#endif
        , _combatTime(combatTime), _loadEvents(loadEvents)
#if USE_MAIL
        , _mailEvents(mailEvents)
#endif
#if USE_FRIEND
        , _friendEvents(friendEvents)
#endif
    {}

    // DB 저장 파이프라인 초기화. Start() 전에 호출(CGameServer::InitDB 가 넘긴다). 세 값은 1 이상 — 아니면 false(기동 거절).
    bool Init(const DBConfig& dbConfig, int savePeriodSec, int retrySec, int reconnectMinSec, int workerCount, int queueMax, ZoneServerId zoneServerId);
    // 게임 스레드 종료 후(단일 스레드 시점) 전원 최종 저장 → 드레인 → 워커 종료. 워커가 없으면 아무 일도 안 한다.
    void Shutdown();
    // 워커가 떠 있나 — 띄우기 전·실패·멈춘 뒤는 false. 저장·불러오기를 부르는 쪽이 먼저 본다.
    bool IsRunning() const { return _dbWorker != nullptr; }

    // ── 저장 — 바뀐 자리는 표시만, 계기 넷이 묶음 하나(바뀐 캐릭터 행 + 저장 안 된 칸)를 만든다(save-unify-plan.md · save-skip-row-plan.md) ──
    //   틱 끝 요청 — 목록에 올리기만 한다(세션 번호로 · 같은 틱 중복은 한 번). 같은 틱 끝 TickSaves 가 판정해 묶음을 넣는다.
    void RequestSave(CPlayer* player, SaveReason reason);
    //   틱 끝 — 주기(그 틱이면 판정 참인 전원 · 실패한 떠난 기록 다시 싣기) → 목록. GameServer 틱의 마지막 일.
    void TickSaves();
    //   나갈 때 — 마지막 묶음(행 + 표시 칸 ∪ 비행 칸)을 떠난 기록으로 바로 큐에. 부른 뒤 플레이어가 해제된다(ReleasePlayer).
    //   ★ 짝 고리가 걸려 있으면 떠난 기록을 붙잡는다(큐에 안 넣음 — 아래 「짝 저장」).
    void SaveOnLeave(CPlayer* player);

    // ── 짝 저장 (거래 · trade-plan.md 「저장 — 왜 붙잡나」) ──
    //   두 사람의 맞바꾼 가방은 짝 묶음 하나 = 트랜잭션 하나로 쓴다(따로 쓰다 그 사이 죽으면 복사·증발).
    //   짝 묶음은 한 큐(두 캐릭터 중 작은 번호의 워커)에만 들어가 다른 쪽 사람의 순서를 큐가 못 지킨다 — 그래서 「한 캐릭터의 DB 쓰기는
    //   늘 하나만 떠 있다」를 짝에도 지킨다: 짝 고리가 걸린 동안 두 사람의 혼자 묶음(주기 · 틱 끝)도, 떠난 기록도 안 낸다(붙잡음).
    //   성공 회신 = 고리를 풀고 붙잡아 둔 것을 낸다 · 실패 회신 = 다음 주기에 짝째로 다시(혼자씩 따로 쓰는 길이 없다).
    //   종료 = 고리가 걸린 짝은 두 사람의 최종을 짝 묶음으로 같은 큐에(떠 있던 짝 묶음 뒤에 줄 선다).
    //   맞바꾸기 직전에 묻는다 — 둘 다 떠 있는 묶음이 없고 고리도 없나(워커가 없으면 늘 참). 거짓이면 부르는 쪽이 다음 틱으로 미룬다.
    bool CanSaveTradeNow(const CPlayer* a, const CPlayer* b) const;
    //   맞바꾼 바로 뒤(같은 틱) — 고리를 걸고 짝 묶음을 낸다. 큐가 거절해도 고리는 남아 다음 주기에 다시 낸다. 워커가 없으면 아무 일도 안 한다.
    void SaveTrade(CPlayer* a, CPlayer* b);

#if USE_INVENTORY
    // 불러온 가방 줄을 검사해 넣는다 — 칸 범위·아이템 표·탭·쌓임 한도. 안 맞는 줄은 세고 건너뛴다(깎아 넣지 않는다).
    //   바뀐 칸 표시를 안 켠다(DB 와 같은 값) — 건너뛴 줄은 DB 에 그대로 남고, 그 칸에 새 아이템이 들어오면 덮인다.
    void LoadInventoryRows(CPlayer* player, const DBResult& result);
#endif
#if USE_QUEST
    // 불러온 퀘스트 진행 줄을 검사해 진행 기록에 넣는다 — 표에 있는 번호 · 상태 값 · 센 수가 목표 수 안. 안 맞는 줄은 세고 건너뛴다(깎아 넣지 않는다 —
    //   가방과 같은 규칙). 저장 표시를 안 켠다(DB 와 같은 값). 입장 목록(S2C_QUEST_STATE)은 그 뒤 NotifyArrival 이 보낸다.
    void LoadQuestRows(CPlayer* player, const DBResult& result);
#endif

    // 입장 — 묶음을 풀어 UTC → 단조 시각으로 칸을 채운다(SpawnPlayer).
    //   cooldownsAndBuffs = 불러온 행(찾음 분기에서만 — nullptr 이면 되살릴 것 없음) · dropBuffs = 죽은 채 저장된 행이라 버프는 버린다
    //   (전에는 입장 배치 구조체(지금 CEntryHandler::EnterPlacement)를 통째로 받았다 — 저장소가 입장 구조체를 모르게 쓰는 두 칸만 받는다, 4 단계).
    void RestoreCooldownsAndBuffs(CPlayer* player, const DBResult* cooldownsAndBuffs, bool dropBuffs);
    void RestoreRoomLockouts(CPlayer* player, const DBResult* loaded);   // 입장 — 보스방 잠금을 풀어 캐릭터에 담는다(지난 칸은 뺀다)

    // ── 다른 존 서버로 넘기기 ──
    //   넘김 저장의 회신을 받을 곳 — 메인 스레드, Start 전. 인자 = 그 사람 · 확정이면 true
    int Outstanding() const { return static_cast<int>(_inflightCount + _leaveRecords.size() + _pairs.size()); }
    void SetHandoffSaved(std::function<void(CPlayer*, bool)> handoffSaved) { _handoffSaved = std::move(handoffSaved); }
    //   저장 없이 나갈 때 — 비행 중 묶음의 게이지만 내린다. 회신은 주인 없음으로 떨어진다. 값은 넘김 저장이 이미 확정했다
    void LeaveWithoutSave(CPlayer* player);

    // ── 저장 확정 기다리기 (버리기 잠금 — CItemHandler) ──
    //   지금 바꾼 것을 실을 첫 묶음의 번호. 번호는 묶음을 만들 때 저장 안 된 칸을 떼어 가며 함께 매기고(PrepareBundle),
    //   실패한 묶음의 칸은 다음 묶음으로 되살아난다(AbortBundle) — 그래서 이 번호 「이상」인 묶음의 OK 회신이 오면 지금 바꾼 것은 DB 에 확정됐다.
    uint32_t NextBundleNo(const CPlayer* player) const;
    //   회신 번호가 기다리던 번호 이상인가 — 번호가 UINT32_MAX 뒤 1 로 돌아가도 맞게 뺄셈의 부호로 본다
    static bool BundleCovers(uint32_t replyNo, uint32_t needNo) { return static_cast<int32_t>(replyNo - needNo) >= 0; }
    //   살아 있는 사람의 묶음(혼자 · 짝의 한쪽 — 짝은 한 트랜잭션이다)이 OK 로 돌아올 때마다 — 메인 스레드, Start 전. 인자 = 그 사람 · 그 묶음 번호
    void SetSaveConfirmed(std::function<void(CPlayer*, uint32_t)> saveConfirmed) { _saveConfirmed = std::move(saveConfirmed); }

    // DB 왕복 — 캐릭터 불러오기 (요청은 워커 큐로, 결과는 회신 큐로 돌아와 다음 틱에 꺼낸다)
    //   readRoster · readQuests · readFriends = 소유 표 · 퀘스트 진행 · 친구 목록도 읽나(DBLoadJob 주석 — 셋 다 부하 더미의 DB 왕복을 그대로 두려고 가른다)
    bool RequestCharacterLoad(SessionId sessionId, CharacterId characterId, bool readRoster, bool readQuests, bool readFriends);   // 조회 1건 투입 + 계수. false = 거절됨(결과가 안 온다)
#if USE_MAIL
    // DB 왕복 — 우편 잡(읽기·표시). 회신은 다음 틱 이후 _mailEvents 로. false = 워커 없음·거절(회신이 안 온다 — 부르는 쪽이 그 자리에서 닫는다)
    bool RequestMailJob(const DBMailJob& job);
#endif
#if USE_FRIEND
    // DB 왕복 — 친구 잡(추가 · 삭제). 회신은 다음 틱 이후 _friendEvents 로. false = 워커 없음·거절(회신이 안 온다 — 부르는 쪽이 BUSY 로 닫는다)
    bool RequestFriendJob(const DBFriendJob& job);
#endif
    void ProcessDbResults();                                           // 틱마다: 회신 큐를 통째로 꺼내 종류별로 넘긴다(불러오기 → _loadEvents · 우편 → _mailEvents)

private:
    std::function<void(CPlayer*, bool)> _handoffSaved;   // 넘김 저장 회신을 받는 쪽(CChannelMoveFlow)
    std::function<void(CPlayer*, uint32_t)> _saveConfirmed;   // 저장 확정(OK 회신)을 받는 쪽(CItemHandler — 버리기 잠금)

    bool ShouldSave(const CPlayer* player) const;        // 저장 대상 판정(CharRowChanged||저장 안 된 가방 칸 · 퀘스트 줄) — 주기·틱 끝
    bool CharRowChanged(const CPlayer* player) const;    // 캐릭터 행 판정(MOVING||dirty||레벨·경험치·체력·마력·돈·쿨타임 칸이 _dbSaved 와 다름 — 버프는 안 본다)
    DBCharRow MakeCharRow(const CPlayer* player) const;  // 캐릭터 행 값 — 위치·레벨·경험치·체력·마력·쿨타임·버프·돈 스냅샷(묶음 머리 · 판정 공용)
    static void RecordSaved(CPlayer* player, const DBCharRow& row);      // 「마지막으로 실은 값」 사본(_dbSaved) 갱신 — 묶음을 만들 때
    void SaveAllPlayers();                     // 종료: 전원 최종 저장(안전망, dirty 무관) — 떠난 기록으로

    // ── 저장 묶음 · 비행 기록 · 떠난 기록 ──
    //   묶음 하나를 만든다 — 표시를 비행 기록으로 옮기고 머리·칸 줄을 채운다(넣기 전). 넣기가 거절되면 AbortBundle 이 되돌린다.
    //   mails = 우편 문장을 붙일 벡터 — 대기 문장이 준비돼 있으면 비행 기록으로 옮기고 여기에 값을 붙인다(머리의 mailBegin · mailCount).
    //   nullptr = 우편을 실을 수 없는 묶음(짝 묶음) — 그때 대기 문장이 있으면 규칙 위반이다(assert · ERROR 로그 · 문장은 대기에 남는다)
    //   quests = 진행 줄을 붙일 벡터 — 칸 줄(rows)과 같은 꼴(머리의 questBegin · questCount)
    void PrepareBundle(CPlayer* player, DBSaveBundle& head, std::vector<DBInvRow>& rows, std::vector<DBQuestRow>& quests,
                       std::vector<DBMailStmt>* mails);
    void AbortBundle(CPlayer* player);                                   // 넣기 거절 — 비행 기록을 표시로 되돌림
    void CommitBundle(CPlayer* player, const DBSaveBundle& head, SaveTrigger trigger);   // 넣기 받음 — 비행 중으로
    bool SendBundle(CPlayer* player, SaveTrigger trigger);               // 주기·틱 끝 하나 — 비행 중이면 다시 필요만. 반환 = 큐가 받았나
    void OnSaveReply(const DBSaveReply& reply);                          // 회신 하나 — 살아 있는 사람 · 떠난 기록 · 주인 없음
    void FillFinalRows(CPlayer* player, std::vector<DBInvRow>& rows, std::vector<DBQuestRow>& quests);   // 나갈 때·종료 — 표시 칸 ∪ 비행 칸 · 표시 진행 줄 ∪ 비행 진행 줄(최종값)
    void LeaveFinal(CPlayer* player, SaveTrigger trigger);                // 나갈 때·종료 — 마지막 묶음을 떠난 기록으로(짝이면 붙잡음)
    void SetInflight(int delta);                                          // 비행 중 게이지

    // 떠난 기록 — 나간 사람의 마지막 묶음. 플레이어가 해제되므로 저장소가 캐릭터 열쇠로 든다(캐릭터당 하나).
    //   비행(큐에 있음) / 실패(다음 주기 · 같은 캐릭터 불러오기 앞에 다시 싣는다). 성공 회신에 지운다.
    struct LeaveRecord
    {
        DBSaveBundle            head{};
        std::vector<DBInvRow>   rows;
        std::vector<DBQuestRow> quests;            // 진행 줄(최종값) — 칸 줄과 같은 꼴. 퀘스트를 끈 빌드는 늘 비어 있다
        bool                  lockRetry = false;
        bool                  inFlight = false;
        bool                  paired   = false;   // 짝 고리에 걸려 붙잡힘 — 혼자 안 낸다(짝 묶음의 한쪽으로만 · 고리가 풀리면 혼자)
        std::unique_ptr<DBMailStmt> mail;          // 함께 실을 우편 문장(비행 중이던 것 · 준비된 대기 문장 — mail-plan.md 5절). 없으면 nullptr
    };
    void PutLeaveRecord(DBSaveBundle head, std::vector<DBInvRow>&& rows, std::vector<DBQuestRow>&& quests, SaveTrigger trigger,
                        bool hold = false, std::unique_ptr<DBMailStmt> mail = nullptr);
    void SendLeaveRecord(LeaveRecord& rec, SaveTrigger trigger);

    // 짝 고리 — 거래 한 건의 확정 안 된 저장. 쪽마다 살아 있는 사람(세션) 또는 떠난 기록(캐릭터 열쇠)이다.
    struct PairLink
    {
        CharacterId  character[2]  = {};
        SessionId  session[2]  = {};      // 살아 있으면 세션 번호 · 0 = 나갔다(그쪽 최종 = 붙잡힌 떠난 기록)
        uint32_t bundleNo[2] = {};      // 떠 있는 짝 묶음의 머리 번호 — 회신 짝 맞추기(inFlight 일 때만 뜻이 있다)
        bool     replied[2]  = {};
        bool     ok          = true;    // 받은 회신이 다 성공인가(트랜잭션 하나라 둘은 같다)
        bool     fenced      = false;   // 받은 회신에 펜스가 있나 — 있으면 다시 싣지 않고 고리를 푼다
        bool     lockRetry   = false;
        bool     inFlight    = false;
    };
    PairLink* FindPair(CharacterId characterId, int* outSide = nullptr);
    bool SendPair(PairLink& link, SaveTrigger trigger);   // 짝 묶음 하나를 낸다 — 반환 = 큐가 받았나
    void OnPairReply(const DBSaveReply& reply);           // 회신이 떠 있는 짝 묶음의 머리면 고리에 적고, 둘 다 오면 푼다(ProcessDbResults — OnSaveReply 바로 뒤)
    void TickPeriodSaves();    // 주기 — 이번 틱 차례의 칸만 판정
    void TickRetrySaves();     // 재시도 — RetrySec 마다 되살린 묶음 · 떠난 기록 · 짝
    void TickListedSaves();    // 틱 끝 목록 — 즉시 저장 계기
    void MarkRetry(CPlayer* player);   // 되살린 묶음을 재시도 목록에 올린다
    void FencePairSide(CharacterId characterId, SessionId sessionId);     // 펜스로 풀린 한쪽 — 거래 결과가 든 메모리는 끊고 붙잡힌 기록은 버린다
    void ReleasePairSide(CharacterId characterId, SessionId sessionId);   // 고리가 풀린 한쪽 — 혼자 묶음·붙잡힌 떠난 기록을 다시 흐르게

    // 쿨타임·버프 ↔ DB 묶음(characters.skill_cooldowns · buffs, 형식은 CooldownBuffBlob.h). 게임 안은 단조 시각, DB는 UTC다.
    void PackCooldownsAndBuffs(const CPlayer* player, DBCharRow& row) const;      // 저장 — 돌고 있는 칸을 단조 시각 → UTC으로 묶는다(MakeCharRow)
    static bool CooldownsChanged(const CPlayer* player);                          // 주기 판정 — 쿨타임 칸이 마지막 저장 때 사본(_dbSaved)과 다른가(단조 시각끼리)
    static void RecordSavedCooldowns(CPlayer* player);                            // 지금 쿨타임 칸을 _dbSaved 사본으로(RecordSaved · 입장)

    CSessionHub&          _sessionHub;      // 게임 중인 플레이어 돌기(주기·종료 저장)
    CGameMonitor&         _gameMonitor;     // 입장(불러오기·되살리기) · 가방 불러오기 · DB 지표 그릇
    const CGameDataFiles& _gameDataFiles;   // 스킬 표(쿨타임 되살리기) · 버프 표(버프 되살리기) · 아이템 표(가방 줄 검사)
#if USE_COMBAT
    CBuffSystem&          _buffSystem;      // 버프 되살리기(Restore — 목록·지표는 그쪽이 맡는다)
#endif
    const CombatTime&     _combatTime;      // 틱 시작에 읽은 단조 시각과 UTC
    ICharacterLoadEvents& _loadEvents;      // 불러오기 결과를 받는 쪽
#if USE_MAIL
    IMailStoreEvents&     _mailEvents;      // 우편 잡 회신 · 우편 문장 확정을 받는 쪽(CMailHandler)
#endif
#if USE_FRIEND
    IFriendStoreEvents&   _friendEvents;    // 친구 잡 회신을 받는 쪽(CFriendHandler)
#endif

    // DB 저장 파이프라인 — 워커(실행기)와 주기 계수
    std::unique_ptr<CDBWorker> _dbWorker;
    int _dbSavePeriodFrames = 0;     // SavePeriodSec × FRAME_PER_SEC (InitDB에서 설정)
    int _dbSaveFrameCounter  = 0;    // 이번 틱의 칸 차례(0 ~ 주기 틱 수 - 1)
    int _dbRetryFrames = 0;          // RetrySec × FRAME_PER_SEC (InitDB에서 설정)
    int _dbRetryFrameCounter = 0;
    bool _lockRetryPending = false;  // 게임 스레드 전용. 배포 행 경합이 없으면 추가 순회를 건너뛴다.

    // 회신 큐에서 통째로 꺼내 받는 로컬 버퍼 (멤버 재사용 — 워커 쪽 벡터와 맞바꾸므로 양쪽 용량이 보존된다.
    //   _localEvents 와 같은 방식). 접근은 게임 스레드 단독.
    std::vector<DBResult> _dbResults;
    std::vector<DBSaveReply> _dbSaveReplies;   // 저장 회신 — 위와 같은 맞바꿈 버퍼(한 락에 같이 꺼낸다)
    std::vector<DBMailReply> _dbMailReplies;   // 우편 잡 회신 — 같은 맞바꿈 버퍼(우편을 끈 빌드는 늘 비어 있다)
    std::vector<DBFriendReply> _dbFriendReplies;   // 친구 잡 회신 — 같은 맞바꿈 버퍼(친구를 끈 빌드는 늘 비어 있다)

    // 저장 묶음 — 접근은 게임 스레드 단독(종료 때는 게임 스레드 join 뒤 메인 스레드 단독)
    std::vector<SessionId>                       _retrySessions;     // 되살린 묶음의 주인 — 다음 재시도 때 다시 판정한다
    std::vector<SessionId>                       _tickEndSessions;   // 이번 틱 끝 목록(세션 번호 — 같은 틱에 나간 사람은 틱 끝에 못 찾아 건너뜀)
    std::unordered_map<CharacterId, LeaveRecord>   _leaveRecords;      // 캐릭터 → 떠난 기록
    uint32_t                                   _leaveSeq = 0;      // 떠난 기록 묶음 번호(실을 때마다 새로 — 늦게 온 옛 회신이 새 시도를 확정하지 않게)
    int64_t                                    _inflightCount = 0; // 비행 중 묶음이 있는 살아 있는 캐릭터 수(게이지의 원본)
    std::vector<DBSaveBundle>                  _batchHeads;        // 주기·종료 묶음 머리 — 멤버 재사용(매 주기 할당 회피)
    std::vector<DBInvRow>                      _batchRows;         // 그 칸 줄(머리의 slotBegin 이 가리킨다)
    std::vector<DBQuestRow>                    _batchQuests;       // 그 진행 줄(머리의 questBegin · questCount 가 가리킨다)
    std::vector<DBMailStmt>                    _batchMails;        // 그 우편 문장(머리의 mailBegin · mailCount 가 가리킨다)
    std::vector<CPlayer*>                      _batchOwners;       // _batchHeads 와 나란한 주인(거절 때 되돌릴 사람)
    std::vector<size_t>                        _batchRefused;      // 거절된 색인
    std::vector<PairLink>                      _pairs;             // 걸린 짝 고리 — 많아야 동시에 확정을 기다리는 거래 수
    std::vector<DBInvRow>                      _pairRows[2];       // 짝 묶음 쪽마다 칸 줄 — 멤버 재사용(SendPair)
    std::vector<DBQuestRow>                    _pairQuests[2];     // 짝 묶음 쪽마다 진행 줄 — 같은 꼴
};

#endif // USE_DB_WORKER
