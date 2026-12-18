#pragma once

#include <cstdint>
#include <vector>
#include <Identity/GameIds.h>

class CSerialBuffer;
class CLinkConnector;
class CDbConnection;
struct LINK_ZONE_REGISTER;

namespace Rollout
{
    constexpr int Character = -1, World = -2, Account = -3;
    // 2부터 친구 패킷과 번호를 분리하고 장비 강화 단계까지 이전 시 대조한다.
    constexpr unsigned Protocol = 2;
    enum Phase { Staging, Routed, Moving, Paused, Emergency, Finished, Isolated };

    struct View
    {
        int64_t id = 0, revision = 0;
        int source = 0, target = 0, active = 0;
        int64_t probe = 0, deadline = 0, announced = 0;
        int phase = Staging, reserve = 0, budget = 0;
        bool ReadyFor(int zone, int64_t account = 0) const
        {
            if (!id) return true;
            if (phase == Emergency || phase == Isolated) return false;
            return zone == (phase == Staging && account && account == probe ? target : active);
        }
    };

    struct Status
    {
        int sessions = 0, tickets = 0, work = 0, capacity = 0;
        int protectedCount = 0, transferring = 0, slow = 0;
        int tickUs = 0, saveMs = 0;
    };

    // Start/Stop은 서버 수명과 같다. 게임/로비 스레드가 틱 경계에서만 View 교체.
    enum Step { Absent = -1, Reserved = 0, Saved, Claimed, Arrived, Cancelled, SettledSource, SettledTarget, SettledBeforeSpawn };
    struct Move { int64_t wave = 0; int dst = 0; Step step = Absent; bool recoverable = false; };
    Move Lookup(CharacterId id);
    void Reserve(CharacterId id, AccountId account, uint64_t seq);
    void BossDefeated(int zone, int region, int monster, int64_t due);
    int64_t BossDue(int zone, int region, int monster);
    void Confirm(CharacterId id, int64_t wave, uint64_t seq);
    void Cancel(CharacterId id, int64_t wave);
    void Orphan(CharacterId id, uint64_t seq, SessionId session, bool arriving);
    // 아래 함수는 DB 작업자의 기존 트랜잭션 안에서만 실행한다.
    enum class ReleaseResult { New, Confirmed, Error };
    ReleaseResult RecordRelease(void* connection, int64_t id, uint64_t seq, int64_t wave);
    // 쓰기를 모두 마친 뒤 COMMIT 바로 앞에서 부른다.
    bool CanWrite(void* connection, int64_t account = 0);
    // 저장 묶음은 잠금을 기다리지 않고 실패하면 저장소에서 다시 보낸다.
    bool CanSave(void* connection);
    bool CanDeliver(void* connection, int64_t recipient);
    bool CompleteLoad(void* connection, int64_t id);
    enum class LoadReceipt { Retry, Confirmed, Unknown };
    LoadReceipt CheckLoad(void* connection, int64_t id, int64_t session, uint64_t seq);

    // 로비의 단일 자동 커밋 쓰기용. 무점검 기능을 끄면 원래 문장만 실행한다.
    class WriteTransaction
    {
    public:
        explicit WriteTransaction(CDbConnection& db);
        ~WriteTransaction();
        WriteTransaction(const WriteTransaction&) = delete;
        WriteTransaction& operator=(const WriteTransaction&) = delete;
        bool Ready() const { return _ready; }
        bool Commit(int64_t account = 0);
    private:
        CDbConnection& _db;
        bool _ready, _active;
    };
    bool Held(void* connection, int64_t account);
    int64_t RecoverableWave(void* connection, int64_t character, int64_t account);
    int CompletedDestination(void* connection, int64_t character, int64_t account, int64_t wave);
    bool Claim(void* connection, int64_t id, int64_t session, uint64_t previous, uint64_t next, bool& arriving);
    bool Save(void* connection, int64_t id, uint64_t seq, int64_t wave, bool leaving);
    bool Start(int role, unsigned build = 0);
    void Stop();
    bool Enabled();
    bool Halted();
    void Trip();
    int64_t Now();
    int64_t Boot();
    int Role();
    int64_t Id();
    const View& Current();
    const View& ForAccount(int64_t account);
    int GroupCount();
    int SourceAt(int slot);
    void Tick(Status status = {}, int slot = 0, std::vector<CharacterId>* settled = nullptr);
    bool Accepts(int zone, int64_t account = 0);
    bool Registered(int zone);
    void Disconnected(SessionId session);
    void OnlineRows(SessionId session, int count);
    bool Sync(SessionId session, CSerialBuffer* msg);
    bool ReadRegistration(SessionId session, CSerialBuffer* msg, LINK_ZONE_REGISTER& out);
    void SendRegistration(CLinkConnector& connector, const LINK_ZONE_REGISTER& packet);
    void SendSync(CLinkConnector& connector, int count);
}
