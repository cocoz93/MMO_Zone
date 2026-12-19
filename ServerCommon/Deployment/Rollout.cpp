#include "Rollout.h"

#ifdef _WIN32
#include <winsock2.h>
#endif
#include "Runtime.h"
#include "DeploymentClock.h"
#include <mysql.h>
#include <Db/DbConnection.h>
#include <Link/LinkConnector.h>
#include <Lobby/PacketSend.h>
#include <Protocol/ServerLinkProtocol.h>
#include <Common/ErrorLog.h>
#include <algorithm>
#include <array>
#include <unordered_map>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

namespace Rollout
{
namespace
{
    using std::to_string;
    struct Member { int id = 0; unsigned build = 0; int64_t boot = 0; SessionId peer = NO_SESSION; bool synced = false; int count = 0; };
    struct Sample { Status counts; int synced = 0; int64_t revision = 0, at = 0; };
    struct Respawn { int zone, region, monster; int64_t due; };
    struct Command
    {
        std::string sql;
        std::string cancellation; // 인수 후 스폰 취소일 때만 같은 트랜잭션에 먼저 기록
    };
    struct State
    {
        int role = 0;
        unsigned build = 0;
        int64_t id = 0, boot = 0;
        // nodes는 로비 스레드의 연결, configured는 제어 스레드의 기동 명단이다.
        // 다음 배포의 식별자는 View와 같은 잠금으로 공개한다.
        Member nodes[2];
        std::array<Member,2> configured{}, announcedNodes{};
        Member* Config(int id)
        {
            for (auto& node:configured) if (node.id==id) return &node;
            return nullptr;
        }
        View game, next;
        std::string writeCheck;
        using Moves = std::unordered_map<CharacterId, Move>;
        std::shared_ptr<const Moves> moves, published;
        using Respawns=std::vector<Respawn>;
        std::shared_ptr<const Respawns> bosses, incoming;
        int64_t bossRevision=0, settlementRevision=0;
        std::vector<CharacterId> settled;
        std::vector<Command> commands;
        unsigned lockTimeouts=0; // 제어 스레드 전용
        Sample sample;
        std::mutex mutex;
        std::atomic<bool> stop{ false }, emergency{ false };
        std::thread worker;
        ~State() { stop = true; if (worker.joinable()) worker.join(); }
        int64_t fleet = 0, probe = 0;
        int slot = 0, groupCount = 1;
        bool isolation = false;
        struct Pace
        {
            int maximum=0, saveLimit=0, arrivalLimit=0, pendingLimit=0;
            int allowed=1, stable=0, arrivalMs=0;
            const char* reason="fixed";
        } pace;
        std::atomic<bool> frozen{false};
    };
    // 로비는 배포 묶음마다 독립된 연결과 장부를 쓴다. 존은 자기 묶음만 소유한다.
    // 목록과 계정 배정은 작업자를 띄우기 전에 확정하고 종료할 때까지 바꾸지 않는다.
    State primary;
    std::vector<std::unique_ptr<State>> extra;
    std::vector<State*> groups{&primary};
    std::vector<int64_t> probes;
    std::string globalCheck;
    std::unordered_map<int64_t,int> affinity;
    std::filesystem::path stopFile;
    DeploymentClock deploymentClock;
    int64_t MonotonicMs()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }
    int SlotFor(int64_t account)
    {
        if (probes.empty() || account<=0) return 0;
        const auto selected=affinity.find(account);
        if (selected!=affinity.end()) return selected->second;
        const auto it=std::find(probes.begin(),probes.end(),account);
        return static_cast<int>(it==probes.end() ? static_cast<size_t>(account)%probes.size() : it-probes.begin());
    }
    State& GroupFor(int64_t account)
    {
        return groups.size()==1 ? primary : *groups[SlotFor(account)];
    }
    bool Stopped() { return primary.emergency.load(std::memory_order_acquire); }


    Member* Find(State& state, int zone)
    {
        for (auto& m : state.nodes) if (m.id == zone) return &m;
        return nullptr;
    }

    using Row = std::vector<std::string>;
    int64_t Number(const Row& row, size_t i) { return std::strtoll(row[i].c_str(), nullptr, 10); }

    Row Query(MYSQL* db, const std::string& sql)
    {
        if (mysql_query(db, sql.c_str()) != 0)
            return {};
        MYSQL_RES* result = mysql_store_result(db);
        if (!result) return {};
        Row values;
        while (const auto r = mysql_fetch_row(result))
            for (unsigned i = 0; i < mysql_num_fields(result); ++i)
                values.emplace_back(r[i] ? r[i] : "");
        mysql_free_result(result);
        return values;
    }

    std::string Key(const State& state) { return " WHERE id=" + to_string(state.id); }

    // 서버의 명령 처리만 이 행의 revision을 바꾼다. 늦게 온 이전 명령은 다음 단계에 적용하지 않는다.
    bool Change(State& state, MYSQL* db, const View& v, const std::string& command, const std::string& changes)
    {
        const std::string sql = "UPDATE zone_rollout SET command_name='',revision=revision+1," + changes
            + Key(state) + " AND revision=" + to_string(v.revision) + " AND phase NOT IN (4,6) AND command_name='" + command + "'";
        const bool switching = command=="switch" && changes.find("active_id=target_id")!=std::string::npos;
        // 명령 행을 기다리느라 제어 연결의 소켓 시한을 넘기지 않는다. 실행 결과가
        // 확실히 취소된 잠금 경합만 다음 조회에서 같은 revision으로 다시 판정한다.
        if (switching && (mysql_query(db,"SET TRANSACTION ISOLATION LEVEL READ COMMITTED") ||
                          mysql_query(db,"START TRANSACTION"))) return false;
        const auto retry = [db,switching]() {
            const auto err=mysql_errno(db);
            if (switching && mysql_rollback(db)) return false;
            return err==1205 || err==1213;
        };
        if (mysql_query(db,sql.c_str())) return retry();
        if (!switching) return true;
        if (mysql_affected_rows(db)!=1) return mysql_rollback(db)==0;
        const auto event=to_string(v.id);
        if (mysql_query(db,("DELETE FROM zone_cohort WHERE deployment="+event).c_str()) ||
            mysql_query(db,("INSERT INTO zone_cohort(deployment,node,char_id) SELECT deployment,node,char_id FROM zone_lease WHERE deployment="
                +event+" AND node="+to_string(v.source)).c_str())) return retry();
        return !mysql_commit(db);
    }

    bool Publish(State& state, MYSQL* db, const Sample& s)
    {
        if (!s.at || Now() - s.at > 1500) return true;
        const Status& c = s.counts;
        std::ostringstream sql;
        sql << "REPLACE INTO zone_member VALUES(" << state.id << ',' << state.role << ',' << s.revision
            << ',' << state.boot << ',' << state.build << ',' << s.synced << ',' << c.sessions << ','
            << c.tickets << ',' << c.work << ',' << c.capacity << ',' << c.protectedCount << ','
            << c.transferring << ',' << c.slow << ",NOW(3))";
        if (mysql_query(db, sql.str().c_str())) return false;
        if (state.role<=0 || !state.pace.maximum) return true;
        const auto& p=state.pace;
        std::ostringstream metric;
        metric<<"REPLACE INTO zone_pressure VALUES("<<state.id<<','<<state.role<<','<<state.boot<<','
            <<c.tickUs<<','<<c.saveMs<<','<<c.work<<','<<p.arrivalMs<<','<<state.next.budget
            <<",'"<<p.reason<<"',NOW(3))";
        return !mysql_query(db,metric.str().c_str());
    }

    struct Health
    {
        int synced = 0, remaining = 0, room = 0, busy = 0, slow = 0;
        bool fresh = false, aligned = false;
    };

    Health Inspect(State& state, MYSQL* db, const View& view)
    {
        Health h;
        const Row r = Query(db,
            "SELECT node,revision,synced,sessions+tickets,capacity-sessions-tickets,work+transfers,slow,boot "
            "FROM zone_member WHERE deployment=" + to_string(view.id) + " AND heartbeat>NOW(3)-INTERVAL 3 SECOND");
        if (r.size() != 5*8) return h;
        h.aligned = true;
        int seen = 0;
        for (size_t i = 0; i < r.size(); i += 8)
        {
            const int node = static_cast<int>(Number(r,i));
            if (node == view.source || node == view.target)
            {
                if (Number(r,i+7) != state.Config(node)->boot) return h;
                if (node == view.source)
                {
                    h.remaining = static_cast<int>(Number(r,i+3));
                    h.busy += static_cast<int>(Number(r,i+5));
                }
                else h.room = static_cast<int>(Number(r,i+4));
            }
            else if (node == Character || node == World)
            {
                if (Number(r,i+2) == 3) ++h.synced;
                h.busy += static_cast<int>(Number(r,i+5));
            }
            else if (node != Account) return h;
            ++seen;
            h.slow += static_cast<int>(Number(r,i+6));
            if (Number(r,i+1) != view.revision) h.aligned = false;
        }
        h.fresh = seen == 5 && h.synced == 2;
        return h;
    }

    // 공유 DB의 동시 이전 저장 수는 슬롯별 상한 합으로 제한한다. 지연 시 절반으로
    // 줄이고 정상 표본이 네 번 쌓일 때마다 한 건씩 회복한다. 진행 중인 건은 취소하지 않는다.
    bool AdjustPace(State& state, MYSQL* db, View& v, int quota)
    {
        auto& p=state.pace;
        if (!p.maximum || state.role!=v.source) return true;
        const auto metrics=Query(db,"SELECT COUNT(*),MAX(tick_us),MAX(save_ms),SUM(pending) FROM zone_pressure "
            "WHERE deployment="+to_string(v.id)+" AND observed>NOW(3)-INTERVAL 2 SECOND AND ((node="
            +to_string(v.source)+" AND boot="+to_string(state.Config(v.source)->boot)+") OR (node="
            +to_string(v.target)+" AND boot="+to_string(state.Config(v.target)->boot)+"))");
        const auto ages=Query(db,"SELECT COALESCE(MAX(TIMESTAMPDIFF(MICROSECOND,started,NOW(3)) DIV 1000),0) "
            "FROM zone_transfer WHERE deployment="+to_string(v.id)+" AND wave="+to_string(v.announced)+" AND stage IN (1,2)");
        if (metrics.size()!=4 || ages.size()!=1) return false;
        p.arrivalMs=static_cast<int>((std::clamp)(Number(ages,0),int64_t{0},int64_t{3600000}));
        const int cap=(std::min)(quota,p.maximum);
        if (!v.budget || cap<1 || Number(metrics,0)!=2)
        {
            p.reason=!v.budget ? "health" : "missing";
            p.allowed=1;
            p.stable=v.budget=0;
            return true;
        }
        const char* reason = Number(metrics,1)>40000 ? "tick" : Number(metrics,2)>=p.saveLimit ? "save" :
            Number(metrics,3)>=p.pendingLimit ? "pending" : p.arrivalMs>=p.arrivalLimit ? "arrival" : nullptr;
        p.allowed=(std::min)(cap,p.allowed);
        if (reason)
        {
            p.reason=reason;
            p.stable=0;
            p.allowed=(std::max)(1,p.allowed/2);
        }
        else
        {
            if (++p.stable>=4) { p.allowed=(std::min)(p.allowed+1,cap); p.stable=0; }
            p.reason="steady";
        }
        v.budget=p.allowed;
        return true;
    }

    bool Advance(State& state, MYSQL* db, View& v, const Row& r, const Health& h)
    {
        const std::string& action = r[12];
        const int64_t now = Now();
        const bool healthy = h.fresh && h.aligned && h.slow == 0 && h.room >= h.remaining + Number(r,16);
        const bool tested = Number(r,13) == state.Config(v.target)->boot;
        const bool pause = v.phase == Moving && (!h.fresh || h.slow || h.room < h.remaining);
        if (v.phase == Emergency || (action.empty() && !pause)) return true;
        if (action != "" && action != "switch" && action != "start" && action != "pause" &&
            action != "resume" && action != "undo" && action != "reverse" && action != "finish")
            return false;
        std::string change;
        if (pause || (action == "pause" && v.phase == Moving))
            change = "phase=3,remaining=" + to_string((std::max)(int64_t{0}, v.deadline-now)) + ",deadline=0";
        else if (action == "switch" && v.phase == Staging && tested && healthy)
            change = "phase=1,active_id=target_id";
        else if (action == "undo" && v.phase == Routed && h.fresh && h.aligned)
            change = "phase=0,active_id=source_id";
        else if (action == "start" && v.phase == Routed && tested && healthy)
            change = "phase=2,announced=" + to_string(now) + ",deadline=" + to_string(now + Number(r,14));
        else if (action == "resume" && v.phase == Paused && tested && healthy)
            change = "phase=2,deadline=" + to_string(now + Number(r,15));
        else if (action == "finish" && v.phase == Moving && healthy && h.remaining == 0 && h.busy == 0)
        {
            auto pending = Query(db, "SELECT COUNT(*) FROM zone_transfer WHERE deployment=" + to_string(v.id) + " AND stage<3");
            const auto leases = Query(db, "SELECT COUNT(*) FROM zone_lease WHERE deployment="+to_string(v.id)+" AND node="+to_string(v.source));
            const auto unresolved = Query(db, "SELECT COUNT(*) FROM zone_cohort c WHERE c.deployment="+to_string(v.id)
                +" AND c.logged_out=0 AND NOT EXISTS (SELECT 1 FROM zone_transfer t WHERE t.deployment=c.deployment "
                 "AND t.char_id=c.char_id AND t.src=c.node AND t.stage=3 AND t.wave="+to_string(v.announced)+")");
            if (pending.size()==1 && !Number(pending,0) && leases.size()==1 && !Number(leases,0)
                && unresolved.size()==1 && !Number(unresolved,0)) change = "phase=5";
        }
        else if (action == "reverse" && (v.phase == Paused || v.phase == Moving || v.phase == Routed)
                 && h.fresh && h.aligned && !h.busy && !h.slow)
        {
            const auto room = Query(db, "SELECT SUM(IF(node="+to_string(v.source)+",capacity,0)-sessions-tickets) FROM zone_member WHERE deployment="+to_string(v.id)+" AND node>0");
            const auto pending = Query(db, "SELECT COUNT(*) FROM zone_transfer WHERE deployment=" + to_string(v.id) + " AND stage<3");
            if (room.size()==1 && Number(room,0)>=Number(r,16) && pending.size()==1 && !Number(pending,0))
                change = "phase=0,verified=0,source_id="+to_string(v.target)+",target_id="+to_string(v.source)
                    +",active_id="+to_string(v.target)+",source_build="+r[7]+",target_build="+r[6]+",source_boot="+r[9]+",target_boot="+r[8];
        }
        return Change(state, db, v, action, change.empty() ? "result='refused'" : change + ",result='ok'");
    }

    bool Read(State& state, MYSQL* db, bool init)
    {
        Row r = Query(db, "SELECT revision,source_id,target_id,active_id,phase,probe_id,source_build,target_build,"
            "source_boot,target_boot,announced,deadline,command_name,verified,grace_ms,remaining,headroom,protocol_id,CAST(UNIX_TIMESTAMP(NOW(3))*1000 AS UNSIGNED) FROM zone_rollout" + Key(state));
        if (r.size()!=19 || Number(r,17)!=Protocol || !deploymentClock.Observe(Number(r,18),MonotonicMs())) return false;
        View v;
        v.id = state.id;
        v.revision = Number(r,0);
        v.source = static_cast<int>(Number(r,1));
        v.target = static_cast<int>(Number(r,2));
        v.active = static_cast<int>(Number(r,3));
        v.phase = static_cast<int>(Number(r,4));
        v.probe = Number(r,5);
        v.announced = Number(r,10);
        v.deadline = Number(r,11);
        if (v.phase < Staging || v.phase > Isolated) return false;
        if (init)
        {
            for (int i = 0; i < 2; ++i)
                state.nodes[i] = Member{static_cast<int>(Number(r,1+i)), static_cast<unsigned>(Number(r,6+i)), Number(r,8+i)};
            state.configured=state.announcedNodes={state.nodes[0],state.nodes[1]};
            Member* self = Find(state, state.role);
            if (state.role>0 && (!self || state.build != self->build || state.boot != self->boot)) return false;
            state.probe=v.probe;
            state.game = state.next = v;
        }
        if (v.phase == Emergency) Trip();
        if (init && state.role>0)
        {
            const auto limits=Query(db,"SELECT max_parallel,save_ms,arrival_ms,db_pending FROM zone_flow WHERE deployment="+to_string(v.id));
            if (mysql_errno(db) || (!limits.empty() && limits.size()!=4)) return false;
            if (!limits.empty())
                state.pace={static_cast<int>(Number(limits,0)),static_cast<int>(Number(limits,1)),
                    static_cast<int>(Number(limits,2)),static_cast<int>(Number(limits,3))};
        }
        int quota=state.pace.maximum;
        if (state.fleet)
        {
            const auto scope=Query(db,"SELECT f.halted,g.compatible_boot,g.approved_boot,f.max_saves FROM zone_fleet f "
                "JOIN zone_fleet_group g ON g.fleet=f.id WHERE f.id="+to_string(state.fleet)
                +" AND g.deployment="+to_string(state.id)+" AND g.slot="+to_string(state.slot));
            if (scope.size()!=4 || Number(scope,0) || state.probe!=v.probe) return false;
            const int total=static_cast<int>(Number(scope,3));
            if (total<state.groupCount) return false;
            quota=total/state.groupCount+(state.slot<total%state.groupCount ? 1 : 0);
            if (Number(scope,1)!=Number(r,9) || Number(scope,2)!=Number(r,9)) r[13]="0";
        }
        if (v.phase==Isolated)
        {
            if (!state.fleet || !state.isolation) return false;
            state.frozen=true;
        }
        if (v.phase!=Emergency && v.phase!=Isolated)
        {
            // 기동 전인 존과 정식으로 종료한 출발지는 제외한다. 같은 배포 안에서 한번
            // 서비스한 존은 DB 연결이 끊기면 이전 소유권을 보존한 채 점검으로 전환한다.
            const auto prefix="zone."+to_string(v.id)+".";
            const auto live=[&](int node) { return "IS_USED_LOCK('"+prefix+to_string(node)+"') IS NOT NULL"; };
            std::string required;
            if (v.phase==Staging)
                required=live(v.active)+" OR NOT EXISTS(SELECT 1 FROM zone_member WHERE deployment="
                    +to_string(v.id)+" AND node="+to_string(v.active)+")";
            else
            {
                required=live(Character)+" AND "+live(World)+" AND "+live(Account)+" AND "+live(v.target);
                if (v.phase!=Finished) required+=" AND "+live(v.source);
            }
            const auto alive=Query(db,"SELECT "+required);
            if (alive.size()!=1 || Number(alive,0)==0)
            {
                // 직전 조회와 동시에 정상 종료가 승인된 경우 새 단계를 다시 읽는다.
                const auto check=Query(db,"SELECT revision FROM zone_rollout"+Key(state));
                if (check.size()!=1) return false;
                if (Number(check,0)!=v.revision) return true;
                // 공통 서버가 정상이면서 DB가 이전 소유자의 쓰기를 차단할 수 있는 경우에만 격리한다.
                if (!state.isolation || alive.size()!=1) return false;
                const auto common=Query(db,"SELECT "+live(Character)+" AND "+live(World)+" AND "+live(Account));
                if (common.size()!=1 || !Number(common,0)) return false;
                const auto invalid=Query(db,"SELECT EXISTS(SELECT 1 FROM zone_lease WHERE deployment="+to_string(v.id)
                    +" AND NOT ((node="+r[1]+" AND boot="+r[8]+") OR (node="+r[2]+" AND boot="+r[9]+")))"
                    +" OR EXISTS(SELECT 1 FROM zone_transfer WHERE deployment="+to_string(v.id)
                    +" AND stage<3 AND (src_boot<>"+r[8]+" OR dst_boot<>"+r[9]+"))");
                if (invalid.size()!=1 || Number(invalid,0)) return false;
                if (mysql_query(db,("UPDATE zone_rollout SET phase=6,command_name='',result='isolated',revision=revision+1"
                    +Key(state)+" AND revision="+to_string(v.revision)+" AND phase NOT IN (4,6)").c_str()))
                    return mysql_errno(db)==1205 || mysql_errno(db)==1213;
                state.frozen=true;
                return true;
            }
        }
        for (int i = 0; i < 2; ++i)
        {
            auto* node=state.Config(static_cast<int>(Number(r,1+i)));
            if (!node) return false;
            if (node->boot==Number(r,8+i) && node->build==Number(r,6+i)) continue;
            // 정상 종료를 관측한 서버만 비워진 자리의 새 기동 번호를 받는다. 기존 가동 존은 그대로다.
            if (!state.fleet || i!=1 || state.role==v.target || state.next.phase!=Finished ||
                v.phase!=Staging || v.source!=state.next.target || v.active!=v.source ||
                v.target!=state.next.source || v.revision!=state.next.revision+1 || Number(r,13)!=0) return false;
            const auto ticket=Query(db,"SELECT next_boot,next_build,active_boot FROM zone_cycle WHERE deployment="+
                to_string(v.id)+" AND revision="+to_string(v.revision));
            if (ticket.size()!=3 || Number(ticket,0)!=Number(r,9) || Number(ticket,1)!=Number(r,7) ||
                Number(ticket,2)!=Number(r,8)) return false;
            *node=Member{v.target,static_cast<unsigned>(Number(r,7)),Number(r,9)};
            state.pace.allowed=1;
            state.pace.stable=0;
        }
        if (!init && state.role != Account && state.role != World && v.phase!=Emergency && v.phase!=Isolated && v.phase!=Finished)
        {
            Health h = Inspect(state, db, v);
            if (v.phase != Staging && state.role == v.target)
            {
                // 출발지에서 퇴장한 뒤 인수를 기다리는 동안에도 파티원의 자리를 일반 입장에 내주지 않는다.
                v.reserve=h.fresh ? h.remaining : 1000000000;
                if (h.fresh && v.announced && (v.phase==Moving || v.phase==Paused))
                {
                    const auto transit=Query(db,"SELECT COUNT(*) FROM zone_transfer t WHERE deployment="+to_string(v.id)+
                        " AND wave="+to_string(v.announced)+" AND (stage=1 OR (stage=2 AND NOT EXISTS "
                        "(SELECT 1 FROM zone_lease l WHERE l.char_id=t.char_id)))");
                    if (transit.size()!=1) return false;
                    v.reserve+=static_cast<int>(Number(transit,0));
                }
            }
            if (v.phase == Moving && h.fresh && h.aligned && !h.slow && h.room >= h.remaining)
                v.budget = 1;
            if (v.phase==Moving && !AdjustPace(state,db,v,quota)) return false;
            if (state.lockTimeouts) v.budget=0;
            if (state.role == Character && !Advance(state, db, v, r, h)) return false;
        }
        // 배포 종료와 역방향 준비 때만 읽는다. 새 버전에서 출현을 풀기 전에 시각까지 함께 공개한다.
        std::shared_ptr<State::Respawns> times;
        if (state.role>0 && (v.phase==Finished || v.phase==Staging) && state.bossRevision!=v.revision)
        {
            auto rows=Query(db,"SELECT zone_id,region_id,monster_id,due_ms FROM zone_boss_respawn WHERE deployment="+to_string(v.id));
            if (mysql_errno(db) || rows.size()%4) return false;
            times=std::make_shared<State::Respawns>();
            for (size_t i=0;i<rows.size();i+=4)
                times->push_back({static_cast<int>(Number(rows,i)),static_cast<int>(Number(rows,i+1)),
                    static_cast<int>(Number(rows,i+2)),Number(rows,i+3)});
            state.bossRevision=v.revision;
        }
        // 정상 이전 때는 파티 유지를 위해 출발지의 월드 퇴장을 보내지 않는다.
        // 운영자가 저장 후 이탈을 확정한 건만 같은 공지의 출발지에서 정리한다.
        std::vector<CharacterId> settled;
        const bool check=state.role==World && state.settlementRevision!=v.revision &&
            (v.phase==Paused || v.phase==Moving);
        if (check)
        {
            const auto ids=Query(db,"SELECT t.char_id FROM zone_transfer t JOIN zone_cohort c ON "
                "c.deployment=t.deployment AND c.char_id=t.char_id AND c.node=t.src AND c.logged_out=1 "
                "WHERE t.deployment="+to_string(v.id)+" AND t.wave="+to_string(v.announced)+
                " AND t.src="+to_string(v.source)+" AND t.src_boot="+r[8]+" AND t.stage IN(5,6,7)");
            if (mysql_errno(db)) return false;
            for (size_t i=0;i<ids.size();++i) settled.push_back(CharacterId{Number(ids,i)});
            state.settlementRevision=v.revision;
        }
        std::lock_guard<std::mutex> lock(state.mutex);
        if (check || (v.phase!=Paused && v.phase!=Moving)) state.settled.swap(settled);
        if (times) state.incoming=times;
        state.announcedNodes=state.configured;
        state.next = v;
        return true;
    }

    void Enqueue(std::string sql, std::string cancellation={})
    {
        auto& state=primary;
        std::lock_guard<std::mutex> lock(state.mutex);
        state.commands.push_back({std::move(sql),std::move(cancellation)});
    }

    // 일반 명령은 한 문장이다. 인수 뒤 스폰 취소는 증명과 권한 해제가 함께 확정돼야 한다.
    // 재시도 가능한 오류도 ROLLBACK이 확인된 뒤에만 호출자에게 돌려준다.
    unsigned ExecuteCommand(MYSQL* db, const Command& command)
    {
        if (command.cancellation.empty())
            return mysql_query(db,command.sql.c_str()) ? mysql_errno(db) : 0;
        constexpr unsigned failed=1;
        if (mysql_query(db,"START TRANSACTION")) return failed;
        const auto abort=[db](unsigned error) {
            return mysql_rollback(db) ? 1u : error;
        };
        if (mysql_query(db,command.cancellation.c_str())) return abort(mysql_errno(db));
        if (mysql_affected_rows(db)!=1) return abort(failed);
        if (mysql_query(db,command.sql.c_str())) return abort(mysql_errno(db));
        if (mysql_affected_rows(db)!=1) return abort(failed);
        if (!CanWrite(db))
        {
            const auto err=mysql_errno(db);
            return abort(err ? err : failed);
        }
        return mysql_commit(db) ? failed : 0;
    }

    bool Refresh(State& state, MYSQL* db)
    {
        std::vector<Command> jobs;
        {
            std::lock_guard<std::mutex> lock(state.mutex);
            jobs.swap(state.commands);
        }
        for (auto it=jobs.begin();it!=jobs.end();++it)
        {
            if (state.frozen || Stopped()) return false;
            const auto err=ExecuteCommand(db,*it);
            if (!err) continue;
            // 취소가 확정된 잠금 경합만 재시도한다. 이미 성공한 앞부분은 다시 보내지 않는다.
            if (err!=1205 && err!=1213 && err!=3572) return false;
            std::lock_guard<std::mutex> lock(state.mutex);
            state.commands.insert(state.commands.begin(),std::make_move_iterator(it),std::make_move_iterator(jobs.end()));
            ++state.lockTimeouts;
            return true;
        }
        // 지속 경합을 알렸다면 같은 행의 잠금이 풀린 뒤 일시정지까지 신호를 유지한다.
        if (state.lockTimeouts<3 || state.next.phase!=Moving) state.lockTimeouts=0;
        if (state.role == Account) return true;
        auto moves = std::make_shared<State::Moves>();
        const auto r = Query(db,"SELECT char_id,wave,dst,stage,(stage=1 OR (stage=2 AND NOT EXISTS (SELECT 1 FROM zone_lease l WHERE l.char_id=t.char_id))) FROM zone_transfer t WHERE deployment="
            + to_string(state.id) + " AND stage<3");
        if (mysql_errno(db) || r.size()%5) return false;
        for (size_t i=0; i<r.size(); i+=5)
            if (!moves->emplace(CharacterId{Number(r,i)}, Move{Number(r,i+1),static_cast<int>(Number(r,i+2)),
                static_cast<Step>(Number(r,i+3)),Number(r,i+4)!=0}).second) return false;
        std::lock_guard<std::mutex> lock(state.mutex);
        state.published = moves;
        return true;
    }

    // 역방향 전환은 허용하되, 같은 배포 번호로 다음 빌드가 들어간 뒤에는 이전 작업자가 덮어쓰지 않는다.
    bool RecordEmergency(const State& state, MYSQL* db)
    {
        const auto matches = [](const Member& node, const char* side) {
            const std::string column = std::string("r.") + side;
            return column + "_id=" + to_string(node.id) + " AND " + column + "_boot=" + to_string(node.boot)
                + " AND " + column + "_build=" + to_string(node.build);
        };
        const auto& a = state.configured[0];
        const auto& b = state.configured[1];
        std::string scope = " WHERE r.id=" + to_string(state.id) + " AND r.protocol_id=" + to_string(Protocol)
            + " AND r.probe_id=" + to_string(state.probe)
            + " AND ((" + matches(a,"source") + " AND " + matches(b,"target") + ") OR ("
            + matches(b,"source") + " AND " + matches(a,"target") + "))";
        std::string tables = "zone_rollout r LEFT JOIN zone_fleet_group g ON g.deployment=r.id";
        if (state.fleet)
        {
            tables += " JOIN zone_fleet f ON f.id=g.fleet";
            scope += " AND f.id=" + to_string(state.fleet) + " AND g.slot=" + to_string(state.slot);
            // 개별 묶음 기록이 지연돼도 전체 쓰기 차단부터 확정한다.
            if (mysql_query(db, ("UPDATE " + tables + " SET f.halted=1" + scope + " AND f.halted=0").c_str())) return false;
            scope += " AND f.halted=1";
        }
        else scope += " AND g.deployment IS NULL";

        // 응답을 잃고 재시도하거나 여러 서버가 동시에 감지해도 revision은 한 번만 올린다.
        if (mysql_query(db, ("UPDATE " + tables + " SET r.phase=4,r.revision=r.revision+1,r.command_name='',r.result='emergency'"
            + scope + " AND r.phase<>4").c_str())) return false;
        const auto row = Query(db, "SELECT r.phase FROM " + tables + scope);
        return row.size()==1 && Number(row,0)==Emergency;
    }

    void MaintainEmergency(State& state, CDbConnection& connection)
    {
        bool recorded = &state!=&primary;
        bool confirmed = false;
        int retrySeconds = 1;
        do
        {
            if (!recorded)
            {
                // DB 단절 중에는 DB에 점검 의사를 남길 수 없다. 같은 배포의 재기동을 로컬에서도 차단한다.
                const auto begin = MonotonicMs();
                std::ofstream out(stopFile,std::ios::trunc);
                out<<state.id<<' '<<state.boot<<' '<<Now()<<'\n';
                out.close();
                recorded=out.good();
                if (!recorded) SLOG_ERROR("[Rollout] maintenance marker write failed");
                const auto elapsed = MonotonicMs()-begin;
                if (elapsed>=500) SLOG_WARN("[Rollout] slow maintenance marker deployment={} node={} ms={}", state.id,state.role,elapsed);
            }
            if (!confirmed)
            {
                // 새 연결은 점검 기록 전용이다. GET_LOCK, 이전 명령, 서비스 루프는 재개하지 않는다.
                const auto begin = MonotonicMs();
                if (!connection.IsOpen()) connection.Open();
                auto db = static_cast<MYSQL*>(connection.Handle());
                confirmed = db && !mysql_query(db,"SET SESSION innodb_lock_wait_timeout=1") && RecordEmergency(state,db);
                if (confirmed)
                    SLOG_INFO("[Rollout] emergency confirmed deployment={} node={} ms={}",state.id,state.role,MonotonicMs()-begin);
                else
                {
                    const auto error = db ? mysql_errno(db) : 0;
                    const char* reason = !db ? "connect" : (error ? "sql" : "deployment_mismatch");
                    SLOG_ERROR("[Rollout] emergency unconfirmed deployment={} node={} reason={} mysql={} ms={} retry_s={}",
                        state.id,state.role,reason,error,MonotonicMs()-begin,retrySeconds);
                    connection.Close();
                }
            }
            if (confirmed && recorded) return;
            for (int n=0; n<retrySeconds*10 && !state.stop; ++n)
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            retrySeconds = (std::min)(retrySeconds*2,8);
        } while (!state.stop);
    }

    void Run(State& state, CDbConnection* connection)
    {
        std::unique_ptr<CDbConnection> owner(connection);
        auto db = static_cast<MYSQL*>(connection->Handle());
        const auto threadId = mysql_thread_id(db);
        const auto check = [&](const char* step, auto operation) {
            const auto begin = MonotonicMs();
            const bool ok = operation();
            const auto elapsed = MonotonicMs()-begin;
            if (!ok)
            {
                Trip();
                SLOG_ERROR("[Rollout] control unavailable, local freeze (mysql={}) deployment={} node={} step={} ms={} connection={}",
                    mysql_errno(db),state.id,state.role,step,elapsed,threadId);
            }
            else if (elapsed>=500)
                SLOG_WARN("[Rollout] slow control deployment={} node={} step={} ms={} connection={}",
                    state.id,state.role,step,elapsed,threadId);
            return ok;
        };
        while (!state.stop && !Stopped())
        {
            Sample copy;
            {
                std::lock_guard<std::mutex> lock(state.mutex);
                copy = state.sample;
                if (!state.commands.empty()) ++copy.counts.work;
                if (state.lockTimeouts>=3) copy.counts.slow=1;
            }
            if (!check("read",[&]{ return Read(state,db,false); }) ||
                (!Stopped() && !check("publish",[&]{ return Publish(state,db,copy); })) ||
                (!Stopped() && !state.frozen && !check("refresh",[&]{ return Refresh(state,db); })))
            {
                // 실패한 연결의 트랜잭션이나 세션 상태를 점검 기록에 넘기지 않는다.
                connection->Close();
                break;
            }
            if (!Stopped()) std::this_thread::sleep_for(std::chrono::milliseconds(150));
        }
        if (Stopped()) MaintainEmergency(state,*connection);
    }

}


Move Lookup(CharacterId id)
{
    for (auto* group:groups) if (group->moves && !group->frozen)
    {
        auto it = group->moves->find(id);
        if (it!=group->moves->end()) return it->second;
    }
    return {};
}

static std::string Match(int64_t id)
{
    return " WHERE deployment=" + to_string(Id()) + " AND char_id=" + to_string(id);
}

void Reserve(CharacterId id, AccountId account, uint64_t seq)
{
    const auto& v = Current();
    if (Halted() || v.source != Role() || v.phase != Moving) return;
    std::ostringstream s;
    s << "INSERT INTO zone_transfer(deployment,wave,char_id,account_id,src,dst,src_boot,dst_boot,owner_seq,stage) "
      << "SELECT r.id,r.announced,l.char_id,l.account_id,l.node,r.target_id,l.boot,r.target_boot,l.owner_seq,0 "
      << "FROM zone_lease l JOIN zone_rollout r ON l.deployment=r.id WHERE r.phase=2 AND r.id=" << v.id
      << " AND r.announced=" << v.announced << " AND l.node=r.source_id AND r.source_boot=l.boot AND l.boot=" << Boot()
      << " AND l.char_id=" << ToInt(id) << " AND l.account_id=" << ToInt(account) << " AND l.owner_seq=" << seq
      << " ON DUPLICATE KEY UPDATE stage=IF(stage=4,0,stage)";
    Enqueue(s.str());
}

void BossDefeated(int zone, int region, int monster, int64_t due)
{
    if (!Enabled() || Halted()) return;
    const auto& v=Current();
    if (Role()!=(v.phase==Finished ? v.target : v.source)) return;
    std::ostringstream s;
    s << "INSERT INTO zone_boss_respawn VALUES(" << Id() << ',' << zone << ',' << region << ',' << monster
      << ',' << due << ") ON DUPLICATE KEY UPDATE due_ms=" << due;
    Enqueue(s.str());
}

int64_t BossDue(int zone, int region, int monster)
{
    if (primary.bosses)
        for (const auto& b : *primary.bosses)
            if (zone==b.zone && region==b.region && monster==b.monster) return b.due;
    return 0;
}

void Confirm(CharacterId id, int64_t wave, uint64_t seq)
{
    Enqueue("UPDATE zone_transfer SET stage=3"+Match(ToInt(id))+" AND stage=2 AND dst_boot="+to_string(Boot())
        +" AND owner_seq+1="+to_string(seq)+" AND wave="+to_string(wave));
}
void Cancel(CharacterId id, int64_t wave)
{
    Enqueue("UPDATE zone_transfer SET stage=4"+Match(ToInt(id))+" AND stage=0 AND src_boot="+to_string(Boot())
        +" AND wave="+to_string(wave));
}
void Orphan(CharacterId id, uint64_t seq, SessionId session, bool arriving)
{
    if (!Enabled()) return;
    // 입장권을 썼지만 스폰 전에 끊겼다. 같은 기동·세션·소유 순번으로 획득한 권한만 걷는다.
    const auto guard=" WHERE l.deployment="+to_string(Id())+" AND l.node="+to_string(Role())+
        " AND l.char_id="+to_string(ToInt(id))+" AND l.boot="+to_string(Boot())+
        " AND l.owner_seq="+to_string(seq)+" AND l.session_id="+to_string(ToInt(session));
    if (!arriving)
    {
        Enqueue("DELETE l,c FROM zone_lease l LEFT JOIN zone_cohort c ON c.deployment=l.deployment "
            "AND c.node=l.node AND c.char_id=l.char_id AND c.logged_out=0"+guard);
        return;
    }
    // 목적지 인수 중이면 출발지 명단은 남긴다. 이 기록만으로 도착이나 퇴장을 확정하지 않는다.
    Enqueue("DELETE l FROM zone_lease l"+guard,
        "INSERT INTO zone_entry_cancel(deployment,wave,char_id,boot,owner_seq) "
        "SELECT l.deployment,t.wave,l.char_id,l.boot,l.owner_seq FROM zone_lease l JOIN zone_transfer t "
        "ON t.deployment=l.deployment AND t.char_id=l.char_id AND t.account_id=l.account_id AND t.stage=2 "
        "AND t.dst=l.node AND t.dst_boot=l.boot AND t.owner_seq+1=l.owner_seq"+guard+" FOR UPDATE");
}

bool CanDeliver(void* connection, int64_t recipient)
{
    if (!primary.fleet) return true;
    auto* db=static_cast<MYSQL*>(connection);
    const auto account=Query(db,"SELECT account_id FROM character_roster WHERE deleted_at IS NULL AND character_id="
        +to_string(recipient)+" FOR SHARE NOWAIT");
    if (account.size()!=1) return false;
    const auto phase=Query(db,"SELECT r.phase FROM zone_fleet_group g JOIN zone_rollout r ON r.id=g.deployment WHERE g.fleet="
        +to_string(primary.fleet)+" AND g.slot="+to_string(SlotFor(Number(account,0)))+" FOR SHARE NOWAIT");
    return phase.size()==1 && Number(phase,0)!=Emergency && Number(phase,0)!=Isolated;
}

static bool CheckWrite(void* connection, int64_t account, bool canWait)
{
    if (!Enabled()) return true;
    if (Halted() || !connection) return false;
    // 이 잠금은 최종 확인부터 커밋까지만 잡는다. 점검이 먼저 확정됐다면 앞선 쓰기를 전부 되돌린다.
    auto* db=static_cast<MYSQL*>(connection);
    // DB 소켓 시한에 걸리기 전에 잠금 경합을 구분한다. 대기로 실패한 거래는 호출자가
    // 전부 되돌린다. 공유 잠금을 얻은 뒤에는 COMMIT까지 유지한다.
    // 입장·로비 요청은 일시적인 운영 명령과 겹쳐도 한 요청 전체에서 최대 400ms만 기다린다.
    // 저장·우편 발송은 캐릭터 행을 잡고 대기하지 않는다.
    const auto deadline=canWait ? MonotonicMs()+400 : 0;
    const auto allowed=[db,deadline](const std::string& sql,bool fleet) {
        for (int64_t wait=1;;wait=(std::min)(wait*2,int64_t{32}))
        {
            const auto row=Query(db,sql);
            if (row.size()==1)
            {
                const auto value=Number(row,0);
                if (fleet ? value!=0 : value==Emergency) { Trip(); return false; }
                return fleet || value!=Isolated;
            }
            const auto err=mysql_errno(db);
            if (err==1205 || err==1213) return false;
            if (err!=3572) { Trip(); return false; } // ER_LOCK_NOWAIT
            if (!deadline || Halted()) return false;
            const auto left=deadline-MonotonicMs();
            if (left<=0) return false;
            std::this_thread::sleep_for(std::chrono::milliseconds((std::min)(left,wait)));
        }
    };
    if (primary.fleet && !allowed(globalCheck,true)) return false;
    const auto& group=GroupFor(account);
    if (group.frozen) return false;
    if (account==0 && groups.size()>1)
    {
        // 전체 우편 등 공용 쓰기는 묶음 하나라도 격리됐으면 되돌린다.
        for (const auto* entry:groups)
            if (!allowed(entry->writeCheck,false)) return false;
    }
    else if (!allowed(group.writeCheck,false)) return false;
    return !Halted();
}

bool CanWrite(void* connection, int64_t account) { return CheckWrite(connection,account,true); }
bool CanSave(void* connection) { return CheckWrite(connection,0,false); }

WriteTransaction::WriteTransaction(CDbConnection& db)
    : _db(db), _ready(!Enabled() || (!Halted() && db.Exec("START TRANSACTION"))),
      _active(Enabled() && _ready)
{
}

WriteTransaction::~WriteTransaction()
{
    if (_active && _db.IsOpen() && !_db.Exec("ROLLBACK")) _db.Close();
}

bool WriteTransaction::Commit(int64_t account)
{
    if (!_active) return _ready;
    if (!CanWrite(_db.Handle(),account) || !_db.Exec("COMMIT")) return false;
    _active=false;
    return true;
}

bool Held(void* connection, int64_t account)
{
    if (!Enabled()) return false;
    const auto r=Query(static_cast<MYSQL*>(connection),"SELECT EXISTS(SELECT 1 FROM zone_lease WHERE account_id="
        +to_string(account)+") OR EXISTS(SELECT 1 FROM zone_transfer WHERE deployment="+to_string(GroupFor(account).id)
        +" AND account_id="+to_string(account)+" AND stage<3)");
    return r.size()!=1 || Number(r,0)!=0;
}

// 복구 키가 사라진 경우에는 인증된 계정과 캐릭터의 현재 인계 기록만 허용한다.
// 출발지의 저장이 확정됐거나, 목적지 인수 뒤 해당 소유권이 해제된 경우에 한한다.
int64_t RecoverableWave(void* connection, int64_t character, int64_t account)
{
    if (!Enabled() || Halted()) return 0;
    std::ostringstream sql;
    sql << "SELECT t.wave FROM zone_transfer t JOIN zone_rollout r ON r.id=t.deployment "
        << "JOIN characters c ON c.character_id=t.char_id "
        << "LEFT JOIN zone_lease l ON l.account_id=t.account_id "
        << "WHERE t.deployment=" << GroupFor(account).id << " AND t.char_id=" << character << " AND t.account_id=" << account
        << " AND r.phase IN (2,3) AND t.wave=r.announced AND t.dst=r.active_id AND t.dst_boot=r.target_boot "
        << "AND t.src_boot=r.source_boot AND ("
        << "(t.stage=1 AND l.deployment=t.deployment AND l.char_id=t.char_id AND l.boot=t.src_boot "
        << "AND l.owner_seq=t.owner_seq AND c.owner_seq=t.owner_seq AND c.owner_zone=t.src) OR "
        << "(t.stage=2 AND l.account_id IS NULL AND c.owner_seq=t.owner_seq+1 AND c.owner_zone=t.dst))";
    const auto row=Query(static_cast<MYSQL*>(connection),sql.str());
    return row.size()==1 ? Number(row,0) : 0;
}

// 조작 재개 통지가 유실됐을 때만 DB 작업자에서 조회한다. 도착 뒤의 퇴장 저장까지
// 확정됐고 동일 계정에 다른 세션이 없을 때, 현재 배포의 같은 목적지로만 보낸다.
int CompletedDestination(void* connection, int64_t character, int64_t account, int64_t wave)
{
    if (!Enabled() || Halted()) return 0;
    std::ostringstream sql;
    sql << "SELECT t.dst FROM zone_transfer t JOIN zone_rollout r ON r.id=t.deployment "
        << "JOIN character_roster p ON p.character_id=t.char_id AND p.account_id=t.account_id AND p.deleted_at IS NULL "
        << "JOIN characters c ON c.character_id=t.char_id AND c.owner_zone=t.dst "
        << "JOIN zone_release x ON x.deployment=t.deployment AND x.boot=t.dst_boot AND x.char_id=t.char_id "
        << "AND x.owner_seq=c.owner_seq AND x.wave=0 "
        << "WHERE t.deployment=" << GroupFor(account).id << " AND t.char_id=" << character << " AND t.account_id=" << account
        << " AND t.wave=" << wave << " AND r.announced=t.wave AND r.active_id=t.dst AND r.target_boot=t.dst_boot "
        << "AND r.phase IN (2,3,5) AND t.stage=3 AND t.updated>NOW(3)-INTERVAL 180 SECOND "
        << "AND NOT EXISTS(SELECT 1 FROM zone_lease WHERE account_id=t.account_id)";
    const auto row=Query(static_cast<MYSQL*>(connection),sql.str());
    return row.size()==1 ? static_cast<int>(Number(row,0)) : 0;
}

// 가방·장비·창고는 같은 표의 슬롯이다. JSON 객체로 묶어 행 순서와 문자열 집계 길이에 의존하지 않는다.
// character_id 행을 잠근 기존 트랜잭션에서만 호출한다. 주기 저장은 이 경로를 거치지 않는다.
static std::string Cargo(int64_t id)
{
    return "(SELECT UNHEX(SHA2(CAST(JSON_ARRAY(c.money,c.exp,c.level,c.job,HEX(c.room_lockouts),"
        "(SELECT JSON_OBJECTAGG(i.slot,JSON_ARRAY(i.item_id,i.count,i.enhance)) FROM inventory i "
        "WHERE i.character_id=c.character_id AND i.count>0),"
        "(SELECT JSON_OBJECTAGG(q.quest_id,JSON_ARRAY(q.state,q.progress1,q.progress2,q.progress3,q.done_count)) "
        "FROM character_quest q WHERE q.character_id=c.character_id)) AS CHAR),256)) "
        "FROM characters c WHERE c.character_id="+to_string(id)+")";
}

bool Claim(void* connection, int64_t id, int64_t session, uint64_t previous, uint64_t next, bool& arriving)
{
    auto db = static_cast<MYSQL*>(connection);
    auto leases = Query(db,"SELECT deployment,boot,owner_seq,session_id FROM zone_lease WHERE char_id="+to_string(id)+" FOR UPDATE");
    if (mysql_errno(db)) return false;
    auto transfer=Query(db,"SELECT stage,src_boot,dst_boot,owner_seq FROM zone_transfer"+Match(id)+" AND stage<3 FOR UPDATE");
    if (mysql_errno(db)) return false;
    // 인수한 세션은 게임 스레드가 다음 배포 명단을 받기 전부터 입력을 막아야 한다.
    arriving = !transfer.empty();
    if (!leases.empty())
    {
        if (leases.size()!=4 || Number(leases,0)!=Id() || transfer.size()!=4 ||
            Number(transfer,0)!=Saved || Number(transfer,1)!=Number(leases,1) || Number(transfer,2)!=Boot() ||
            static_cast<uint64_t>(Number(transfer,3))!=previous || Number(leases,2)!=Number(transfer,3)) return false;
        const auto seal="UPDATE zone_cargo c JOIN zone_transfer t ON c.deployment=t.deployment AND c.char_id=t.char_id "
            "AND c.wave=t.wave AND c.src_boot=t.src_boot AND c.owner_seq=t.owner_seq SET c.verified=1 "
            "WHERE c.deployment="+to_string(Id())+" AND c.char_id="+to_string(id)+
            " AND t.stage=1 AND c.verified=0 AND c.digest="+Cargo(id);
        if (mysql_query(db,seal.c_str())) return false;
        if (mysql_affected_rows(db)!=1)
        {
            SLOG_ERROR("[Rollout] transfer cargo mismatch character={}",id);
            Trip();
            return false;
        }
        if (mysql_query(db,("UPDATE zone_transfer SET stage=2"+Match(id)+" AND stage=1").c_str()) ||
            mysql_affected_rows(db)!=1) return false;
        if (mysql_query(db,("DELETE FROM zone_lease"+Match(id)).c_str())) return false;
    }
    else if (!transfer.empty())
    {
        if (transfer.size()!=4 || Number(transfer,0)!=Claimed || Number(transfer,2)!=Boot() ||
            static_cast<uint64_t>(Number(transfer,3))+1!=previous) return false;
        if (mysql_query(db,("UPDATE zone_transfer SET owner_seq=owner_seq+1"+Match(id)+" AND stage=2").c_str()) ||
            mysql_affected_rows(db)!=1) return false;
    }
    std::ostringstream sql;
    sql << "INSERT INTO zone_lease SELECT character_id,account_id," << Id() << ',' << Role() << ',' << Boot()
        << ',' << next << ',' << session << " FROM character_roster WHERE character_id=" << id << " AND deleted_at IS NULL FOR SHARE";
    if (mysql_query(db,sql.str().c_str()) || mysql_affected_rows(db)!=1) return false;
    return true;
}

LoadReceipt CheckLoad(void* connection, int64_t id, int64_t session, uint64_t seq)
{
    // 커밋 응답만 유실되면 직전 불러오기가 이미 저장 권한을 획득했다.
    // 새 연결의 잠금 읽기로 이전 트랜잭션이 끝나기를 기다린다. 순번이 그대로일 때만 재시도한다.
    if (!connection || !seq || Halted()) return LoadReceipt::Unknown;
    std::ostringstream sql;
    sql << "SELECT c.owner_seq=" << (seq-1) << ",c.owner_seq=" << seq
        << " AND c.owner_zone=" << Role() << " AND l.owner_seq=c.owner_seq AND l.node=c.owner_zone"
        << " AND l.deployment=" << Id() << " AND l.boot=" << Boot() << " AND l.session_id=" << session
        << " FROM characters c LEFT JOIN zone_lease l ON l.char_id=c.character_id"
        << " WHERE c.character_id=" << id << " FOR SHARE";
    const auto row=Query(static_cast<MYSQL*>(connection),sql.str());
    if (row.size()!=2 || Halted()) return LoadReceipt::Unknown;
    if (Number(row,1)==1) return LoadReceipt::Confirmed;
    return Number(row,0)==1 ? LoadReceipt::Retry : LoadReceipt::Unknown;
}

bool CompleteLoad(void* connection, int64_t id)
{
    if (!Enabled()) return true;
    if (!CanWrite(connection)) return false;
    auto* db=static_cast<MYSQL*>(connection);
    // 전환 전에 수락했지만 명단을 만든 뒤에 사용된 입장권도 포함한다.
    const auto late="INSERT INTO zone_cohort(deployment,node,char_id) SELECT id,source_id,"+to_string(id)
        +" FROM zone_rollout"+Key(primary)+" AND source_id="+to_string(Role())
        +" AND phase IN (1,2,3) ON DUPLICATE KEY UPDATE logged_out=0";
    return !mysql_query(db,late.c_str());
}

// 캐릭터 행 잠금 뒤, 묶음의 첫 쓰기 전에 호출한다. 행·가방·소유권을 되돌리면 이 기록도 사라진다.
// 퇴장 재시도마다 달라지는 bundleNo 대신 입장마다 바뀌는 owner_seq와 기동 번호를 쓴다.
ReleaseResult RecordRelease(void* connection, int64_t id, uint64_t seq, int64_t wave)
{
    auto db=static_cast<MYSQL*>(connection);
    std::ostringstream sql;
    sql << "INSERT INTO zone_release(deployment,boot,char_id,owner_seq,wave) VALUES("
        << Id() << ',' << Boot() << ',' << id << ',' << seq << ',' << wave << ')';
    if (!mysql_query(db,sql.str().c_str())) return ReleaseResult::New;
    // 중복 키인 경우만 이전 커밋을 확인한다. 다른 오류를 완료로 오인하지 않는다.
    if (mysql_errno(db)!=1062) return ReleaseResult::Error;
    const auto found=Query(db,"SELECT wave FROM zone_release"+Match(id)+" AND boot="+to_string(Boot())
        +" AND owner_seq="+to_string(seq)+" FOR SHARE");
    if (found.size()==1 && Number(found,0)==wave) return ReleaseResult::Confirmed;
    if (!mysql_errno(db)) Trip();
    return ReleaseResult::Error;
}

bool Save(void* connection, int64_t id, uint64_t seq, int64_t wave, bool leaving)
{
    auto db=static_cast<MYSQL*>(connection);
    const auto guard=Match(id)+" AND boot="+to_string(Boot())+" AND owner_seq="+to_string(seq);
    const auto lock=Query(db,"SELECT node FROM zone_lease"+guard+" FOR UPDATE");
    if (lock.size()!=1 || Number(lock,0)!=Role())
    {
        if (!mysql_errno(db)) Trip();
        return false;
    }
    if (wave)
    {
        const auto seal="INSERT INTO zone_cargo(deployment,wave,char_id,src_boot,owner_seq,digest) VALUES("+
            to_string(Id())+","+to_string(wave)+","+to_string(id)+","+to_string(Boot())+","+to_string(seq)+","+Cargo(id)+")";
        if (mysql_query(db,seal.c_str())) return false;
        auto s=Match(id)+" AND wave="+to_string(wave)+" AND src_boot="+to_string(Boot())+" AND owner_seq="+to_string(seq);
        if (mysql_query(db,("UPDATE zone_transfer SET stage=1"+s+" AND stage=0").c_str())) return false;
        if (mysql_affected_rows(db)!=1)
        {
            const auto found=Query(db,"SELECT stage FROM zone_transfer"+s);
            if (found.size()!=1 || Number(found,0)!=Saved) return false;
        }
    }
    // 연결 종료 후 재시도된 이전 저장도 출발지 권한을 인수할 때까지 보존한다.
    if (leaving && !wave)
    {
        if (mysql_query(db,("UPDATE zone_transfer SET stage=4"+Match(id)+" AND stage=0 AND src_boot="+to_string(Boot())).c_str())) return false;
        if (mysql_query(db,("UPDATE zone_cohort SET logged_out=1"+Match(id)+" AND node="+to_string(Role())).c_str())) return false;
        return !mysql_query(db,("DELETE FROM zone_lease"+guard).c_str()) && mysql_affected_rows(db)==1;
    }
    return true;
}

int64_t Now()
{
    const auto time=deploymentClock.Read(MonotonicMs());
    if (time) return time;
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}
bool Enabled() { return primary.id != 0; }
int64_t Boot() { return primary.boot; }
int Role() { return primary.role; }
int64_t Id() { return primary.id; }
bool Halted() { return Stopped() || (primary.role>0 && primary.frozen); }
void Trip() { if (Enabled()) primary.emergency.store(true, std::memory_order_release); }
const View& Current() { return primary.game; }
const View& ForAccount(int64_t account) { return GroupFor(account).game; }
int GroupCount() { return static_cast<int>(groups.size()); }
int SourceAt(int slot) { return groups[slot]->game.source; }

static bool OpenGroup(State& state, const DBConfig& config, std::vector<std::unique_ptr<CDbConnection>>& connections)
{
    const int role=primary.role;
    state.role = role;
    state.build = primary.build;
    // 계정 DB에서도 같은 인스턴스의 게임 DB 장부를 잠근다.
    if (config.database.find('`')!=std::string::npos) return false;
    state.writeCheck="SELECT phase FROM `"+config.database+"`.zone_rollout"+Key(state)+" FOR SHARE NOWAIT";
    auto connection = std::make_unique<CDbConnection>(config);
    if (!connection->Open()) return false;
    auto db = static_cast<MYSQL*>(connection->Handle());
    const Row lock = Query(db, "SELECT GET_LOCK('zone." + to_string(state.id) + "." + to_string(role) + "',0)");
    if (lock.size()!=1 || lock.front()!="1" ||
        mysql_query(db,"SET SESSION innodb_lock_wait_timeout=1") || !Read(state, db, true) || Halted())
    {
        SLOG_ERROR("[Rollout] incompatible, unavailable or duplicate (node={}, build={})", role, state.build);
        return false;
    }
    if (role>0)
    {
        if (state.frozen) return false;
        // 패치 전에 장부를 준비하지 않은 경우 첫 스폰 취소까지 기다리지 않고 기동을 거절한다.
        Query(db,"SELECT deployment,wave,char_id,boot,owner_seq,cancelled_at FROM zone_entry_cancel LIMIT 0");
        if (mysql_errno(db))
        {
            SLOG_ERROR("[Rollout] missing or incompatible zone_entry_cancel (mysql={})",mysql_errno(db));
            return false;
        }
        const auto& view=state.game;
        if (view.phase==Finished && role==view.source) return false;
        if (role==view.active || view.phase!=Staging)
        {
            // 첫 틱보다 빠른 재기동도 감지한다. GET_LOCK을 얻은 뒤이므로 살아 있는
            // 프로세스에 대한 중복 기동 거절과 구별된다. revision 0은 준비 승인이 아니다.
            const auto prior=Query(db,"SELECT EXISTS(SELECT 1 FROM zone_member WHERE deployment="
                +to_string(view.id)+" AND node="+to_string(role)+")");
            if (prior.size()!=1) return false;
            if (Number(prior,0))
            {
                if (state.isolation) return false;
                mysql_query(db,("UPDATE zone_rollout SET phase=4,revision=revision+1,command_name='',result='emergency'"
                    +Key(state)+" AND phase<>4").c_str());
                return false;
            }
            if (!Publish(state, db,Sample{{},0,0,Now()})) return false;
        }
    }
    if (role>0 && state.fleet)
    {
        try
        {
            const auto kit=Runtime::Measure();
            const auto stamp=to_string(state.id)+","+to_string(role)+","+to_string(state.boot)+","+to_string(state.build)
                +",'"+kit.executable+"','"+kit.tables+"','"+kit.settings+"'";
            if (mysql_query(db,("INSERT INTO zone_runtime VALUES("+stamp+") ON DUPLICATE KEY UPDATE boot=boot").c_str())) return false;
            const auto check=Query(db,"SELECT node,build,executable,tables_digest,settings FROM zone_runtime WHERE deployment="
                +to_string(state.id)+" AND boot="+to_string(state.boot));
            if (check.size()!=5 || Number(check,0)!=role || Number(check,1)!=state.build ||
                check[2]!=kit.executable || check[3]!=kit.tables || check[4]!=kit.settings) return false;
        }
        catch (const std::exception& e)
        {
            SLOG_ERROR("[Rollout] package check failed: {}", e.what());
            return false;
        }
    }
    connections.push_back(std::move(connection));
    return true;
}
bool Start(int role, unsigned build)
{
#ifdef _WIN32
    char file[32768];
    const auto len = GetEnvironmentVariableA("MMO_ROLLING", file, sizeof(file));
    if (!len) return true;
    if (len >= sizeof(file)) return false;
#else
    const char* file = std::getenv("MMO_ROLLING");
    if (!file || !*file) return true;
#endif
    DBConfig config;
    std::ifstream input(file);
    if (!(input >> primary.id >> primary.boot >> config.host >> config.port >> config.user >> config.database)
        || primary.id <= 0 || role == 0) return false;
    input.ignore(4096, '\n');
    if (!std::getline(input, config.password) || config.password.empty()) return false;
    config.connectTimeoutSec = 2;
    // 1초로 설정한 행 잠금 만료 응답이 2초에 걸치는 경우에도 소켓 오류와 구분한다.
    config.rwTimeoutSec = 3;
    primary.role=role;
    primary.build=build;
    std::string marker;
    if (input>>marker)
    {
        if (marker!="fleet" || !(input>>primary.fleet) || primary.fleet<=0) return false;
    }
    stopFile=std::filesystem::path(file).parent_path()/("maintenance-"+to_string(primary.fleet?primary.fleet:primary.id)+".hold");
    std::error_code fileError;
    if (std::filesystem::exists(stopFile,fileError) || fileError) return false;
    if (config.database.find('`')!=std::string::npos) return false;
    CDbConnection catalog(config);
    if (!catalog.Open()) return false;
    auto* db=static_cast<MYSQL*>(catalog.Handle());
    const auto membership=Query(db,"SELECT fleet FROM zone_fleet_group WHERE deployment="+to_string(primary.id));
    if (mysql_errno(db) || (primary.fleet ? membership.size()!=1 || Number(membership,0)!=primary.fleet : !membership.empty()))
        return false;
    if (primary.fleet)
    {
        const auto rows=Query(db,"SELECT g.slot,g.deployment,f.group_count,f.allow_isolation,r.probe_id,"
            "r.source_id,r.target_id FROM zone_fleet_group g JOIN zone_fleet f ON f.id=g.fleet "
            "JOIN zone_rollout r ON r.id=g.deployment WHERE g.fleet="+to_string(primary.fleet)+" AND f.halted=0 ORDER BY g.slot");
        if (rows.empty() || rows.size()!=7*static_cast<size_t>(Number(rows,2)) || Number(rows,2)>64) return false;
        std::vector<int64_t> nodes;
        for (size_t i=0;i<rows.size();i+=7)
        {
            if (Number(rows,i)!=static_cast<int64_t>(i/7) || Number(rows,i+4)<=0 ||
                std::find(probes.begin(),probes.end(),Number(rows,i+4))!=probes.end()) return false;
            probes.push_back(Number(rows,i+4));
            for (const int k:{5,6})
            {
                auto id=Number(rows,i+k);
                if (std::find(nodes.begin(),nodes.end(),id)!=nodes.end()) return false;
                nodes.push_back(id);
            }
            const auto deployment=Number(rows,i+1);
            State* group=&primary;
            if (deployment!=primary.id)
            {
                if (role>0) continue;
                extra.push_back(std::make_unique<State>());
                group=extra.back().get();
                group->id=deployment;
                group->fleet=primary.fleet;
                groups.push_back(group);
            }
            group->slot=static_cast<int>(i/7);
            group->groupCount=static_cast<int>(Number(rows,2));
            group->isolation=Number(rows,3)!=0;
        }
        if (primary.groupCount<2 || (role<0 && primary.slot!=0)) return false;
        const auto routes=Query(db,"SELECT account_id,slot FROM zone_affinity WHERE fleet="+to_string(primary.fleet));
        if (mysql_errno(db) || routes.size()%2) return false;
        for (size_t n=0;n<routes.size();n+=2)
        {
            const auto account=Number(routes,n),slot=Number(routes,n+1);
            if (slot<0 || slot>=primary.groupCount || account<=0 ||
                std::find(probes.begin(),probes.end(),account)!=probes.end()) return false;
            affinity.emplace(account,static_cast<int>(slot));
        }
        globalCheck="SELECT halted FROM `"+config.database+"`.zone_fleet WHERE id="+to_string(primary.fleet)+" FOR SHARE NOWAIT";
    }
    std::vector<std::unique_ptr<CDbConnection>> connections;
    for (auto* group:groups)
        if (!OpenGroup(*group,config,connections)) return false;
    for (size_t i=0;i<groups.size();++i)
        groups[i]->worker=std::thread(Run,std::ref(*groups[i]),connections[i].release());
    return true;
}

void Stop()
{
    for (auto* group:groups) group->stop=true;
    for (auto* group:groups) if (group->worker.joinable()) group->worker.join();
}

void Tick(Status status, int slot, std::vector<CharacterId>* settled)
{
    if (!Enabled()) return;
    auto& state=*groups[slot];
    std::lock_guard<std::mutex> lock(state.mutex);
    if (state.game.revision!=state.next.revision)
        for (int n=0;n<2;++n)
            if (state.nodes[n].boot!=state.announcedNodes[n].boot)
                state.nodes[n]=state.announcedNodes[n];
    const int synced = (state.nodes[0].synced ? 1 : 0) | (state.nodes[1].synced ? 2 : 0);
    state.game = state.next;
    state.moves = state.published;
    if (settled) state.settled.swap(*settled);
    state.bosses = state.incoming;
    state.sample = {status, synced, state.game.revision, Now()};
}

bool Registered(int zone)
{
    if (!Enabled() || primary.role>0) return true;
    for (auto* group:groups)
        if (auto* node=Find(*group,zone)) return !group->frozen && node->synced;
    return false;
}
bool Accepts(int zone, int64_t account)
{
    if (!Enabled()) return true;
    if (Halted()) return false;
    for (auto* group:groups)
        if (const auto* node=Find(*group,zone))
            return !group->frozen && (primary.role>0 || node->synced) &&
                (!account || SlotFor(account)==group->slot) && group->game.ReadyFor(zone,account);
    return false;
}

void Disconnected(SessionId session)
{
    if (!Enabled()) return;
    for (auto* group:groups) for (auto& m : group->nodes)
        if (m.peer == session) { m.peer = NO_SESSION; m.synced = false; }
}
void OnlineRows(SessionId session, int count)
{
    if (!Enabled()) return;
    for (auto* group:groups) for (auto& m : group->nodes)
        if (m.peer==session && !m.synced) m.count+=count;
}
bool Sync(SessionId session, CSerialBuffer* msg)
{
    LINK_DEPLOY_SYNC packet{};
    if (!Enabled() || !PacketSend::Read(msg, packet)) return false;
    for (auto* group:groups) for (auto& m : group->nodes)
        if (m.peer == session && !m.synced && m.count==packet.count && m.boot == static_cast<int64_t>(packet.boot))
        {
            m.synced = true;
            return true;
        }
    return false;
}
bool ReadRegistration(SessionId session, CSerialBuffer* msg, LINK_ZONE_REGISTER& out)
{
    if (!Enabled())
        return PacketSend::Read(msg, out) && static_cast<uint16_t>(out.header.type)==LINK_ZONE_REGISTER::TYPE;
    LINK_DEPLOY_REGISTER packet{};
    if (!PacketSend::Read(msg,packet) || static_cast<uint16_t>(packet.header.type)!=packet.TYPE ||
        packet.protocol != Protocol) return false;
    auto it=std::find_if(groups.begin(),groups.end(),[&](const State* group){
        return packet.deployment==static_cast<uint64_t>(group->id);
    });
    if (it==groups.end() || (*it)->frozen) return false;
    Member* m = Find(**it,packet.zone.zoneServerId);
    if (!m || packet.build != m->build || packet.boot != static_cast<uint64_t>(m->boot) ||
        packet.zone.maxClients<=0 || m->peer!=NO_SESSION) return false;
    for (auto* group:groups) for (const auto& other : group->nodes) if (other.peer == session) return false;
    m->count=0;
    m->peer = session;
    m->synced = false;
    out = packet.zone;
    return true;
}
void SendRegistration(CLinkConnector& connector, const LINK_ZONE_REGISTER& packet)
{
    if (!Enabled()) { connector.Send(packet); return; }
    LINK_DEPLOY_REGISTER request{};
    request.deployment = primary.id;
    request.boot = primary.boot;
    request.build = primary.build;
    request.protocol = Protocol;
    request.zone = packet;
    connector.Send(request);
}
void SendSync(CLinkConnector& connector, int count)
{
    if (!Enabled()) return;
    LINK_DEPLOY_SYNC packet{};
    packet.boot = primary.boot;
    packet.count = count;
    connector.Send(packet);
}
}
