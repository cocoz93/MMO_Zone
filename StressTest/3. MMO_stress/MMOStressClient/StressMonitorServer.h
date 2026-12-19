#pragma once

#include <WinSock2.h>
#include <Windows.h>
#include <thread>
#include <string>
#include <sstream>
#include <iomanip>
#include <memory>
#include <atomic>
#include <cstdio>
#include <climits>

#include "../../../ServerCore/Base/ThirdParty/httplib.h"
#include "MMOStats.h"

class StressMonitorServer
{
public:
    explicit StressMonitorServer(const MMOStats& stats, int port = 9101)
        : _stats(stats), _port(port) {}

    ~StressMonitorServer() { Stop(); }

    StressMonitorServer(const StressMonitorServer&) = delete;
    StressMonitorServer& operator=(const StressMonitorServer&) = delete;

    bool Start()
    {
        _svr = std::make_unique<httplib::Server>();

        _svr->Get("/metrics", [this](const httplib::Request&, httplib::Response& res) {
            res.set_content(BuildMetricsText(),
                            "text/plain; version=0.0.4; charset=utf-8");
        });

        _httpThread = std::thread([this]() { HttpThreadFunc(); });
        return true;
    }

    void Stop()
    {
        _stopFlag = true;
        if (_svr) _svr->stop();
        if (_httpThread.joinable()) _httpThread.join();
        _svr.reset();
    }

private:
    void HttpThreadFunc()
    {
        static const int RETRY_INTERVAL_SEC = 5;

        while (!_stopFlag)
        {
            wprintf(L"[StressMonitor] Listening on port %d\n", _port);
            bool ok = _svr->listen("0.0.0.0", _port);

            if (_stopFlag) break;

            if (!ok)
            {
                wprintf(L"[StressMonitor] listen failed on port %d. Retrying in %ds...\n",
                        _port, RETRY_INTERVAL_SEC);

                for (int i = 0; i < RETRY_INTERVAL_SEC * 10 && !_stopFlag; ++i)
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
        }

        wprintf(L"[StressMonitor] Stopped\n");
    }

    // ══════════════════════════════════════════════════════════════
    // Prometheus exposition format 생성
    // ══════════════════════════════════════════════════════════════

    std::string BuildMetricsText()
    {
        std::ostringstream ss;

        // ── 게이지 ──
        ss << "# HELP mmo_dummy_connected_clients Current connected clients\n";
        ss << "# TYPE mmo_dummy_connected_clients gauge\n";
        ss << "mmo_dummy_connected_clients " << _stats.connectedCount.load(std::memory_order_relaxed) << "\n\n";

        ss << "# HELP mmo_dummy_ready_clients Clients that received CREATE_MY_PLAYER\n";
        ss << "# TYPE mmo_dummy_ready_clients gauge\n";
        ss << "mmo_dummy_ready_clients " << _stats.readyCount.load(std::memory_order_relaxed) << "\n\n";

        // ── 카운터 ──
        WriteCounter(ss, "mmo_dummy_send_packets_total",
                     "Total sent packets", _stats.sendPackets);
        WriteCounter(ss, "mmo_dummy_recv_packets_total",
                     "Total received packets", _stats.recvPackets);
        WriteCounter(ss, "mmo_dummy_send_bytes_total",
                     "Total sent bytes", _stats.sendBytes);
        WriteCounter(ss, "mmo_dummy_recv_bytes_total",
                     "Total received bytes", _stats.recvBytes);
        WriteCounter(ss, "mmo_dummy_connect_total",
                     "Total successful connections", _stats.connectTotal);
        WriteCounter(ss, "mmo_dummy_connect_fail_total",
                     "Total connection failures", _stats.connectFail);
        WriteCounter(ss, "mmo_dummy_disconnect_from_server_total",
                     "Total server-initiated disconnects", _stats.disconnectFromServer);
        WriteCounter(ss, "mmo_dummy_move_start_total",
                     "Total MoveStart sent", _stats.moveStartSent);
        WriteCounter(ss, "mmo_dummy_move_stop_total",
                     "Total MoveStop sent", _stats.moveStopSent);
        WriteCounter(ss, "mmo_dummy_heartbeat_total",
                     "Total Heartbeat sent", _stats.heartbeatSent);
        WriteCounter(ss, "mmo_dummy_chat_total",
                     "Total Chat sent", _stats.chatSent);
        WriteCounter(ss, "mmo_dummy_zone_change_total",
                     "Total ZoneChange sent", _stats.zoneChangeSent);
        WriteCounter(ss, "mmo_dummy_zone_change_fail_total",
                     "Total ZoneChange failures", _stats.zoneChangeFail);
        WriteCounter(ss, "mmo_dummy_send_buffer_full_total",
                     "Total send buffer full events", _stats.sendBufferFull);
        WriteCounter(ss, "mmo_dummy_recv_buffer_overflow_total",
                     "Total recv buffer overflow disconnects", _stats.recvBufferOverflow);
        WriteCounter(ss, "mmo_dummy_send_error_total",
                     "Total send error disconnects", _stats.sendError);
        WriteCounter(ss, "mmo_dummy_packet_parse_fail_total",
                     "Total packet parse failure disconnects", _stats.packetParseFail);

        // ── 귓속말 — 존 mmo_whisper_* · 월드 mmo_world_whisper_* 와 대조하는 더미 쪽 장부 ──
        WriteCounter(ss, "mmo_dummy_whisper_sent_total",
                     "Total whispers sent", _stats.whisperSent);
        WriteCounter(ss, "mmo_dummy_whisper_echo_total",
                     "Total whisper sent-confirmations received", _stats.whisperEcho);
        WriteCounter(ss, "mmo_dummy_whisper_recv_total",
                     "Total whispers received", _stats.whisperRecv);
        WriteCounter(ss, "mmo_dummy_whisper_misdelivered_total",
                     "Total received whispers addressed to someone else", _stats.whisperMisdelivered);
        WriteCounter(ss, "mmo_dummy_whisper_duplicate_total",
                     "Total whispers or sent-confirmations received twice", _stats.whisperDuplicate);
        {
            static constexpr const char* REASONS[MMOStats::WHISPER_FAIL_SLOTS] = { "", "no_target", "self", "empty", "no_world" };   // WhisperFail 순서
            ss << "# HELP mmo_dummy_whisper_fail_total Total whisper failures received, by reason\n";
            ss << "# TYPE mmo_dummy_whisper_fail_total counter\n";
            for (int i = 1; i < MMOStats::WHISPER_FAIL_SLOTS; ++i)
                ss << "mmo_dummy_whisper_fail_total{reason=\"" << REASONS[i] << "\"} " << _stats.whisperFail[i].load(std::memory_order_relaxed) << "\n";
            ss << "\n";
        }

        // ── 창고 — 존 mmo_storage_* 와 대조하는 더미 쪽 장부(창고꾼만 센다) ──
        ss << "# HELP mmo_dummy_storage_workers Dummies acting as storage workers\n";
        ss << "# TYPE mmo_dummy_storage_workers gauge\n";
        ss << "mmo_dummy_storage_workers " << _stats.storageWorkers.load(std::memory_order_relaxed) << "\n\n";
        WriteCounter(ss, "mmo_dummy_storage_keeper_seen_total",
                     "Storage workers that found the storage keeper actor", _stats.storageKeeperSeen);
        {
            static constexpr const char* OPS[MMOStats::STORAGE_OPS] = { "open", "put", "take" };   // DummyClient::StorageOp 순서
            ss << "# HELP mmo_dummy_storage_sent_total Total storage requests sent, by op\n";
            ss << "# TYPE mmo_dummy_storage_sent_total counter\n";
            for (int i = 0; i < MMOStats::STORAGE_OPS; ++i)
                ss << "mmo_dummy_storage_sent_total{op=\"" << OPS[i] << "\"} " << _stats.storageSent[i].load(std::memory_order_relaxed) << "\n";
            ss << "\n";
            ss << "# HELP mmo_dummy_storage_ok_total Total storage requests answered with success, by op\n";
            ss << "# TYPE mmo_dummy_storage_ok_total counter\n";
            for (int i = 0; i < MMOStats::STORAGE_OPS; ++i)
                ss << "mmo_dummy_storage_ok_total{op=\"" << OPS[i] << "\"} " << _stats.storageOk[i].load(std::memory_order_relaxed) << "\n";
            ss << "\n";
        }
        WriteCounter(ss, "mmo_dummy_storage_put_items_total",
                     "Total items put into storage (successful puts)", _stats.storagePutItems);
        WriteCounter(ss, "mmo_dummy_storage_taken_items_total",
                     "Total items taken from storage (successful takes)", _stats.storageTakenItems);
        {
            static constexpr const char* REASONS[MMOStats::STORAGE_FAIL_SLOTS] = {
                "dead", "no_npc", "not_in_reach", "not_storage", "bad_slot", "in_trade", "bad_count", "storage_full", "bag_full", "item_changed" };   // StorageFail 순서 · 존 mmo_storage_rejected_total 과 같은 이름
            ss << "# HELP mmo_dummy_storage_rejected_total Total storage rejections received, by reason\n";
            ss << "# TYPE mmo_dummy_storage_rejected_total counter\n";
            for (int i = 0; i < MMOStats::STORAGE_FAIL_SLOTS; ++i)
                ss << "mmo_dummy_storage_rejected_total{reason=\"" << REASONS[i] << "\"} " << _stats.storageRejected[i].load(std::memory_order_relaxed) << "\n";
            ss << "\n";
        }
        WriteCounter(ss, "mmo_dummy_storage_no_answer_total",
                     "Storage requests with no answer in time or cut by a disconnect", _stats.storageNoAnswer);
        WriteCounter(ss, "mmo_dummy_storage_unexpected_total",
                     "Storage answers that differ from what was expected", _stats.storageUnexpected);

        // ── 버리기 · 줍기 — 존 mmo_inv_discard* · mmo_ground_items* 와 대조하는 더미 쪽 장부(버리기꾼 · 정리꾼이 센다) ──
        ss << "# HELP mmo_dummy_discard_workers Dummies acting as discard workers\n";
        ss << "# TYPE mmo_dummy_discard_workers gauge\n";
        ss << "mmo_dummy_discard_workers " << _stats.discardWorkers.load(std::memory_order_relaxed) << "\n\n";
        {
            static constexpr const char* OPS[MMOStats::GROUND_OPS] = { "discard", "pickup" };   // DummyClient::GroundOp 순서
            static constexpr const char* DISCARD_REASONS[MMOStats::DISCARD_FAIL_SLOTS] = { "dead", "bad_slot", "in_trade", "not_droppable", "bad_count", "item_changed" };   // DiscardFail 순서 · 존과 같은 이름
            static constexpr const char* PICKUP_REASONS[MMOStats::PICKUP_FAIL_SLOTS] = { "dead", "no_item", "not_owner", "tab_full", "money_full" };          // PickupFail 순서 · 존과 같은 이름
            const auto WriteAll = [&](const char* name, const char* help, const char* label, const char* const* values, const std::atomic<int64_t>* v, int n) {
                ss << "# HELP " << name << " " << help << "\n";
                ss << "# TYPE " << name << " counter\n";
                for (int i = 0; i < n; ++i)
                    ss << name << "{" << label << "=\"" << values[i] << "\"} " << v[i].load(std::memory_order_relaxed) << "\n";
                ss << "\n";
            };
            WriteAll("mmo_dummy_ground_sent_total", "Total discard and pickup requests sent, by op", "op", OPS, _stats.groundSent, MMOStats::GROUND_OPS);
            WriteAll("mmo_dummy_ground_ok_total", "Total discard and pickup requests answered with success, by op", "op", OPS, _stats.groundOk, MMOStats::GROUND_OPS);
            WriteAll("mmo_dummy_ground_items_total", "Total items discarded or picked up (successful requests), by op", "op", OPS, _stats.groundItems, MMOStats::GROUND_OPS);
            WriteAll("mmo_dummy_discard_rejected_total", "Total discard rejections received, by reason", "reason", DISCARD_REASONS, _stats.discardRejected, MMOStats::DISCARD_FAIL_SLOTS);
            WriteAll("mmo_dummy_pickup_rejected_total", "Total pickup rejections received, by reason", "reason", PICKUP_REASONS, _stats.pickupRejected, MMOStats::PICKUP_FAIL_SLOTS);
        }
        WriteCounter(ss, "mmo_dummy_ground_no_answer_total",
                     "Discard or pickup requests with no answer in time or cut by a disconnect", _stats.groundNoAnswer);
        WriteCounter(ss, "mmo_dummy_ground_unexpected_total",
                     "Discard or pickup answers that differ from what was expected", _stats.groundUnexpected);

        // ── 가방 정리 — 존 mmo_inv_sort* · mmo_trade_* 와 대조하는 더미 쪽 장부(정리꾼만 센다) ──
        ss << "# HELP mmo_dummy_sort_workers Dummies acting as bag sort workers\n";
        ss << "# TYPE mmo_dummy_sort_workers gauge\n";
        ss << "mmo_dummy_sort_workers " << _stats.sortWorkers.load(std::memory_order_relaxed) << "\n\n";
        WriteCounter(ss, "mmo_dummy_sort_sent_total", "Total bag sort requests sent", _stats.sortSent);
        WriteCounter(ss, "mmo_dummy_sort_ok_total", "Bag sorts whose result matched the layout the dummy computed", _stats.sortOk);
        WriteCounter(ss, "mmo_dummy_sort_wrong_total", "Bag sorts whose result differed, and slot packets nobody waited for", _stats.sortWrong);
        WriteCounter(ss, "mmo_dummy_sort_no_answer_total", "Bag sorts or trade steps with no answer in time or cut by a disconnect", _stats.sortNoAnswer);
        WriteCounter(ss, "mmo_dummy_sort_slots_changed_total", "Total slot packets received as bag sort answers", _stats.sortSlotsChanged);
        {
            static constexpr const char* TABS[MMOStats::SORT_TABS] = { "equip", "use", "etc" };   // INV_TAB_RANGES 순서
            ss << "# HELP mmo_dummy_sort_tab_changed_total Bag sorts that changed at least one slot of the tab\n";
            ss << "# TYPE mmo_dummy_sort_tab_changed_total counter\n";
            for (int i = 0; i < MMOStats::SORT_TABS; ++i)
                ss << "mmo_dummy_sort_tab_changed_total{tab=\"" << TABS[i] << "\"} " << _stats.sortTabChanged[i].load(std::memory_order_relaxed) << "\n";
            ss << "\n";
        }
        WriteCounter(ss, "mmo_dummy_sort_merged_total", "Bag sorts that left fewer filled slots", _stats.sortMerged);
        WriteCounter(ss, "mmo_dummy_sort_no_change_total", "Bag sorts that changed no slot", _stats.sortNoChange);
        WriteCounter(ss, "mmo_dummy_sort_locked_total", "Bag sorts that skipped a trade-locked slot which would have changed", _stats.sortLocked);
        ss << "# HELP mmo_dummy_sort_trades_total Trade windows the sort workers opened and cancelled, counted by the asking side\n";
        ss << "# TYPE mmo_dummy_sort_trades_total counter\n";
        ss << "mmo_dummy_sort_trades_total{step=\"opened\"} " << _stats.sortTradesOpened.load(std::memory_order_relaxed) << "\n";
        ss << "mmo_dummy_sort_trades_total{step=\"cancelled\"} " << _stats.sortTradesCancelled.load(std::memory_order_relaxed) << "\n\n";
        WriteCounter(ss, "mmo_dummy_sort_trade_unexpected_total", "Trade packets that differ from what the sort workers expected", _stats.sortTradeUnexpected);

        // ── 사냥 — HuntMapId > 0 일 때만 오른다. 공격 보냄과 맞힘을 나란히 내보내 「보냈는데 안 맞는다」를 가른다 ──
        WriteCounter(ss, "mmo_dummy_hunt_admin_ask_total", "Admin-on requests (/gm twice) the hunters sent, once per connection", _stats.huntAdminAsk);
        WriteCounter(ss, "mmo_dummy_hunt_admin_on_total", "Admin-on answers (S2C_ADMIN_LOGIN_OK) the hunters received", _stats.huntAdminOn);
        WriteCounter(ss, "mmo_dummy_hunt_enter_total", "First arrivals in the hunt map per connection", _stats.huntEnter);
        WriteCounter(ss, "mmo_dummy_hunt_reenter_total", "Arrivals in the hunt map again within the same connection (after dying in town etc.)", _stats.huntReenter);
        WriteCounter(ss, "mmo_dummy_hunt_attack_total", "Total attacks the hunters sent", _stats.huntAttackSent);
        WriteCounter(ss, "mmo_dummy_hunt_attack_hit_total", "Damage packets whose attacker was the hunter itself", _stats.huntAttackHit);
        WriteCounter(ss, "mmo_dummy_hunt_target_skip_total", "Targets set aside for a while (could not reach, or missed in a row)", _stats.huntTargetSkip);
        WriteCounter(ss, "mmo_dummy_hunt_monster_death_seen_total", "Deaths of known monsters, counted by every hunter that saw them", _stats.huntMonsterDeathSeen);
        WriteCounter(ss, "mmo_dummy_hunt_self_death_total", "Deaths of the hunters themselves", _stats.huntSelfDeath);
        WriteCounter(ss, "mmo_dummy_hunt_pickup_total", "Pickups sent after a monster the hunter attacked died nearby", _stats.huntPickupSent);
        {
            static constexpr const char* PICKUP_REASONS[MMOStats::PICKUP_FAIL_SLOTS] = { "dead", "no_item", "not_owner", "tab_full", "money_full" };   // PickupFail 순서 · 위 버리기꾼 줍기와 같은 이름
            ss << "# HELP mmo_dummy_hunt_pickup_rejected_total Hunter pickup rejections received, by reason\n";
            ss << "# TYPE mmo_dummy_hunt_pickup_rejected_total counter\n";
            for (int i = 0; i < MMOStats::PICKUP_FAIL_SLOTS; ++i)
                ss << "mmo_dummy_hunt_pickup_rejected_total{reason=\"" << PICKUP_REASONS[i] << "\"} " << _stats.huntPickupRejected[i].load(std::memory_order_relaxed) << "\n";
            ss << "\n";
        }
        {
            // MSG_S2C_ZONE_CHANGE_FAIL::reason 순서(Protocol.h) — 6~10 은 채널 바꾸기 전용이라 존 이동에선 안 와야 한다
            static constexpr const char* REASONS[MMOStats::ZONE_CHANGE_FAIL_SLOTS] = {
                "no_map", "full", "same_channel", "admin_only", "portal_far", "no_portal", "busy", "dead", "room_map", "save_fail", "unreachable" };
            ss << "# HELP mmo_dummy_zone_change_fail_reason_total ZoneChange failures received, by reason (all dummies)\n";
            ss << "# TYPE mmo_dummy_zone_change_fail_reason_total counter\n";
            for (int i = 0; i < MMOStats::ZONE_CHANGE_FAIL_SLOTS; ++i)
                ss << "mmo_dummy_zone_change_fail_reason_total{reason=\"" << REASONS[i] << "\"} " << _stats.zoneChangeFailReason[i].load(std::memory_order_relaxed) << "\n";
            ss << "\n";
        }

        // ── 칸 장부 — 창고꾼 · 버리기꾼 · 정리꾼이 아는 자기 칸. 내보낸 뒤 DB 줄과 하나씩 견준다(셋을 안 켜면 사람 수 0 · 줄 없음) ──
        {
            std::lock_guard<std::mutex> lock(_stats.viewLock);
            ss << "# HELP mmo_dummy_item_views Dummies that reported their bag and storage cells\n";
            ss << "# TYPE mmo_dummy_item_views gauge\n";
            ss << "mmo_dummy_item_views " << _stats.views.size() << "\n\n";
            ss << "# HELP mmo_dummy_item_cell Items in one bag or storage cell as the dummy knows it\n";
            ss << "# TYPE mmo_dummy_item_cell gauge\n";
            for (const auto& v : _stats.views)
                for (const auto& c : v.second)
                    ss << "mmo_dummy_item_cell{character=\"" << v.first << "\",slot=\"" << c.first << "\",item=\"" << c.second.itemId << "\"} " << c.second.count << "\n";
            ss << "\n";
        }

        // ── 수신 오버플로 진단 ──
        // 아래 3개를 recv_buffer_overflow_total로 나누면 오버플로 사건만의 평균이 된다.
        WriteCounter(ss, "mmo_dummy_ovf_gap_ms_sum",
                     "Sum of gap since previous recv, at overflow moments (ms)", _stats.ovfGapMsSum);
        WriteCounter(ss, "mmo_dummy_ovf_bytes_sum",
                     "Sum of bytes drained from kernel in that OnRecv, at overflow moments", _stats.ovfBytesSum);
        WriteCounter(ss, "mmo_dummy_ovf_recv_calls_sum",
                     "Sum of recv() call counts in that OnRecv, at overflow moments", _stats.ovfRecvCalls);

        // ── RTT 게이지 ──
        ss << "# HELP mmo_dummy_rtt_max_seconds Worst RTT observed\n";
        ss << "# TYPE mmo_dummy_rtt_max_seconds gauge\n";
        ss << std::fixed << std::setprecision(6);
        ss << "mmo_dummy_rtt_max_seconds "
           << (static_cast<double>(_stats.rttMaxMs.load(std::memory_order_relaxed)) / 1000.0) << "\n\n";

        {
            int64_t minVal = _stats.rttMinMs.load(std::memory_order_relaxed);
            ss << "# HELP mmo_dummy_rtt_min_seconds Best RTT observed\n";
            ss << "# TYPE mmo_dummy_rtt_min_seconds gauge\n";
            if (minVal < LLONG_MAX)
                ss << "mmo_dummy_rtt_min_seconds "
                   << (static_cast<double>(minVal) / 1000.0) << "\n\n";
            else
                ss << "mmo_dummy_rtt_min_seconds 0\n\n";
        }
        ss << std::defaultfloat;

        // ── RTT 히스토그램 ──
        WriteRttHistogram(ss);

        // ── 더미 루프 비용 (계측기 포화 진단) ──
        ss << "# HELP mmo_dummy_loop_max_seconds Worst NetworkLoop iteration work time\n";
        ss << "# TYPE mmo_dummy_loop_max_seconds gauge\n";
        ss << std::fixed << std::setprecision(6);
        ss << "mmo_dummy_loop_max_seconds "
           << (static_cast<double>(_stats.loopMaxMs.load(std::memory_order_relaxed)) / 1000.0) << "\n\n";
        ss << std::defaultfloat;

        WriteLoopHistogram(ss);

        // ── 수신 대조군 게이지 (정상 수신까지 전량 포함) ──
        ss << "# HELP mmo_dummy_recv_gap_max_seconds Worst gap between consecutive OnRecv calls\n";
        ss << "# TYPE mmo_dummy_recv_gap_max_seconds gauge\n";
        ss << std::fixed << std::setprecision(6);
        ss << "mmo_dummy_recv_gap_max_seconds "
           << (static_cast<double>(_stats.recvGapMaxMs.load(std::memory_order_relaxed)) / 1000.0) << "\n\n";
        ss << std::defaultfloat;

        ss << "# HELP mmo_dummy_recv_chunk_max_bytes Most bytes drained from kernel in one OnRecv\n";
        ss << "# TYPE mmo_dummy_recv_chunk_max_bytes gauge\n";
        ss << "mmo_dummy_recv_chunk_max_bytes "
           << _stats.recvChunkMaxBytes.load(std::memory_order_relaxed) << "\n\n";

        return ss.str();
    }

    static void WriteCounter(std::ostringstream& ss,
                              const char* name, const char* help,
                              const std::atomic<int64_t>& value)
    {
        ss << "# HELP " << name << " " << help << "\n";
        ss << "# TYPE " << name << " counter\n";
        ss << name << " " << value.load(std::memory_order_relaxed) << "\n\n";
    }

    void WriteRttHistogram(std::ostringstream& ss)
    {
        // 비누적 버킷 스냅샷
        int64_t raw[MMOStats::RTT_BUCKET_COUNT];
        for (int i = 0; i < MMOStats::RTT_BUCKET_COUNT; ++i)
            raw[i] = _stats.rttBuckets[i].load(std::memory_order_relaxed);

        // 누적 변환
        int64_t cum[MMOStats::RTT_BUCKET_COUNT];
        cum[0] = raw[0];
        for (int i = 1; i < MMOStats::RTT_BUCKET_COUNT; ++i)
            cum[i] = cum[i - 1] + raw[i];

        int64_t rttCount = _stats.rttSamples.load(std::memory_order_relaxed);
        int64_t rttSumMs = _stats.rttSumMs.load(std::memory_order_relaxed);

        // 버킷 경계 (밀리초 → 초)
        static const char* leBounds[] = {
            "0.001", "0.005", "0.01", "0.02", "0.05",
            "0.1", "0.2", "0.5", "1.0"
        };

        ss << "# HELP mmo_dummy_rtt_seconds Chat round-trip time\n";
        ss << "# TYPE mmo_dummy_rtt_seconds histogram\n";

        for (int i = 0; i < MMOStats::RTT_BUCKET_COUNT - 1; ++i)
        {
            ss << "mmo_dummy_rtt_seconds_bucket{le=\""
               << leBounds[i] << "\"} " << cum[i] << "\n";
        }
        ss << "mmo_dummy_rtt_seconds_bucket{le=\"+Inf\"} "
           << cum[MMOStats::RTT_BUCKET_COUNT - 1] << "\n";

        ss << std::fixed << std::setprecision(6);
        ss << "mmo_dummy_rtt_seconds_sum "
           << (static_cast<double>(rttSumMs) / 1000.0) << "\n";
        ss << std::defaultfloat;

        ss << "mmo_dummy_rtt_seconds_count " << rttCount << "\n\n";
    }

    void WriteLoopHistogram(std::ostringstream& ss)
    {
        // 더미 NetworkLoop 1바퀴 work 시간(Sleep 제외). 서버 mmo_tick_duration의 더미판.
        // 부하 따라 치솟으면 select 단일스레드 포화 → RTT 신뢰 불가. 비누적 → 누적 변환.
        int64_t raw[MMOStats::LOOP_BUCKET_COUNT];
        for (int i = 0; i < MMOStats::LOOP_BUCKET_COUNT; ++i)
            raw[i] = _stats.loopBuckets[i].load(std::memory_order_relaxed);

        int64_t cum[MMOStats::LOOP_BUCKET_COUNT];
        cum[0] = raw[0];
        for (int i = 1; i < MMOStats::LOOP_BUCKET_COUNT; ++i)
            cum[i] = cum[i - 1] + raw[i];

        int64_t loopCount = _stats.loopSamples.load(std::memory_order_relaxed);
        int64_t loopSumMs = _stats.loopSumMs.load(std::memory_order_relaxed);

        // 버킷 경계 (밀리초 → 초), LOOP_BUCKET_BOUNDS와 일치
        static const char* leBounds[] = {
            "0.001", "0.002", "0.005", "0.01", "0.02",
            "0.05", "0.1", "0.2", "0.5"
        };

        ss << "# HELP mmo_dummy_loop_duration_seconds NetworkLoop iteration work time (excl. sleep)\n";
        ss << "# TYPE mmo_dummy_loop_duration_seconds histogram\n";

        for (int i = 0; i < MMOStats::LOOP_BUCKET_COUNT - 1; ++i)
        {
            ss << "mmo_dummy_loop_duration_seconds_bucket{le=\""
               << leBounds[i] << "\"} " << cum[i] << "\n";
        }
        ss << "mmo_dummy_loop_duration_seconds_bucket{le=\"+Inf\"} "
           << cum[MMOStats::LOOP_BUCKET_COUNT - 1] << "\n";

        ss << std::fixed << std::setprecision(6);
        ss << "mmo_dummy_loop_duration_seconds_sum "
           << (static_cast<double>(loopSumMs) / 1000.0) << "\n";
        ss << std::defaultfloat;

        ss << "mmo_dummy_loop_duration_seconds_count " << loopCount << "\n\n";
    }

private:
    const MMOStats& _stats;
    int _port;
    std::atomic<bool> _stopFlag{false};
    std::unique_ptr<httplib::Server> _svr;
    std::thread _httpThread;
};
