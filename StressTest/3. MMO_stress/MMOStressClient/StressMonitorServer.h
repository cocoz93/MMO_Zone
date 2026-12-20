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
            static constexpr const char* DISCARD_REASONS[MMOStats::DISCARD_FAIL_SLOTS] = { "dead", "bad_slot", "in_trade", "not_droppable", "bad_count", "item_changed", "enhanced" };   // DiscardFail 순서 · 존과 같은 이름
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
        WriteCounter(ss, "mmo_dummy_map_hunt_admin_ask_total", "Admin-on requests (/gm twice) the hunters sent, once per connection", _stats.mapHuntAdminAsk);
        WriteCounter(ss, "mmo_dummy_map_hunt_admin_on_total", "Admin-on answers (S2C_ADMIN_LOGIN_OK) the hunters received", _stats.mapHuntAdminOn);
        WriteCounter(ss, "mmo_dummy_map_hunt_enter_total", "First arrivals in the hunt map per connection", _stats.mapHuntEnter);
        WriteCounter(ss, "mmo_dummy_map_hunt_reenter_total", "Arrivals in the hunt map again within the same connection (after dying in town etc.)", _stats.mapHuntReenter);
        WriteCounter(ss, "mmo_dummy_map_hunt_attack_total", "Total attacks the hunters sent", _stats.mapHuntAttackSent);
        WriteCounter(ss, "mmo_dummy_map_hunt_attack_hit_total", "Damage packets whose attacker was the hunter itself", _stats.mapHuntAttackHit);
        WriteCounter(ss, "mmo_dummy_map_hunt_hit_person_total", "Hits whose victim was not a known monster, i.e. another dummy (hunters use the ranged job, so this should be 0)", _stats.mapHuntHitPerson);
        WriteCounter(ss, "mmo_dummy_map_hunt_target_skip_total", "Targets set aside for a while (could not reach, or missed in a row)", _stats.mapHuntTargetSkip);
        WriteCounter(ss, "mmo_dummy_map_hunt_monster_death_seen_total", "Deaths of known monsters, counted by every hunter that saw them", _stats.mapHuntMonsterDeathSeen);
        WriteCounter(ss, "mmo_dummy_map_hunt_self_death_total", "Deaths of the hunters themselves", _stats.mapHuntSelfDeath);
        WriteCounter(ss, "mmo_dummy_map_hunt_pickup_total", "Pickups sent after a monster the hunter attacked died nearby", _stats.mapHuntPickupSent);
        {
            static constexpr const char* PICKUP_REASONS[MMOStats::PICKUP_FAIL_SLOTS] = { "dead", "no_item", "not_owner", "tab_full", "money_full" };   // PickupFail 순서 · 위 버리기꾼 줍기와 같은 이름
            ss << "# HELP mmo_dummy_map_hunt_pickup_rejected_total Hunter pickup rejections received, by reason\n";
            ss << "# TYPE mmo_dummy_map_hunt_pickup_rejected_total counter\n";
            for (int i = 0; i < MMOStats::PICKUP_FAIL_SLOTS; ++i)
                ss << "mmo_dummy_map_hunt_pickup_rejected_total{reason=\"" << PICKUP_REASONS[i] << "\"} " << _stats.mapHuntPickupRejected[i].load(std::memory_order_relaxed) << "\n";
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

        // ── 사냥 — 존 mmo_drop_rolls · mmo_monster_deaths · mmo_exp_granted* · mmo_ground_items* 와 대조하는 더미 쪽 장부(사냥꾼만 센다) ──
        ss << "# HELP mmo_dummy_hunt_workers Dummies acting as hunters\n";
        ss << "# TYPE mmo_dummy_hunt_workers gauge\n";
        ss << "mmo_dummy_hunt_workers " << _stats.huntWorkers.load(std::memory_order_relaxed) << "\n\n";
        WriteCounter(ss, "mmo_dummy_hunt_seen_total", "Hunters that saw the monster they hunt (once per dummy)", _stats.huntSeen);
        WriteCounter(ss, "mmo_dummy_hunt_attacks_total", "Total attacks the hunters sent", _stats.huntAttacks);
        WriteCounter(ss, "mmo_dummy_hunt_kills_total", "Monsters the hunters landed the last hit on", _stats.huntKills);
        WriteCounter(ss, "mmo_dummy_hunt_exp_total", "Total exp the hunters received", _stats.huntExp);
        WriteCounter(ss, "mmo_dummy_hunt_pickup_sent_total", "Total pickup requests the hunters sent", _stats.huntPickupSent);
        WriteCounter(ss, "mmo_dummy_hunt_pickup_ok_total", "Hunter pickups answered with a slot packet and the ground item gone to them", _stats.huntPickupOk);
        WriteCounter(ss, "mmo_dummy_hunt_pickup_items_total", "Total items the hunters picked up", _stats.huntPickupItems);
        {
            static constexpr const char* PICKUP_REASONS[MMOStats::PICKUP_FAIL_SLOTS] = { "dead", "no_item", "not_owner", "tab_full", "money_full" };   // PickupFail 순서 · 존과 같은 이름
            ss << "# HELP mmo_dummy_hunt_pickup_rejected_total Total hunter pickup rejections received, by reason\n";
            ss << "# TYPE mmo_dummy_hunt_pickup_rejected_total counter\n";
            for (int i = 0; i < MMOStats::PICKUP_FAIL_SLOTS; ++i)
                ss << "mmo_dummy_hunt_pickup_rejected_total{reason=\"" << PICKUP_REASONS[i] << "\"} " << _stats.huntPickupRejected[i].load(std::memory_order_relaxed) << "\n";
            ss << "\n";
        }
        WriteCounter(ss, "mmo_dummy_hunt_odd_items_total", "Hunter pickups that were not one piece of the expected item, or did not grow the bag by that", _stats.huntOddItems);
        WriteCounter(ss, "mmo_dummy_hunt_no_answer_total", "Hunter pickups with no answer in time or cut by a disconnect", _stats.huntNoAnswer);
        WriteCounter(ss, "mmo_dummy_hunt_unexpected_total", "Hunter answers nobody waited for, and last hits on monsters the hunter did not know", _stats.huntUnexpected);
        WriteCounter(ss, "mmo_dummy_hunt_deaths_total", "Hunters that died", _stats.huntDeaths);
        {
            std::lock_guard<std::mutex> lock(_stats.viewLock);
            ss << "# HELP mmo_dummy_hunt_picked Items one hunter picked up so far\n";
            ss << "# TYPE mmo_dummy_hunt_picked gauge\n";
            for (const auto& h : _stats.huntPicked)
                ss << "mmo_dummy_hunt_picked{character=\"" << h.first << "\"} " << h.second << "\n";
            ss << "\n";

            // 사냥꾼이 본 땅 더미(groundId 로 겹침 없이) — where = 떨어진 자리가 상자(여백 0) 안 · 밖. 남김 = 아무도 안 주운 것(시간이 지나 사라짐 + 아직 땅에)
            int64_t piles[2] = {}, left[2] = {};
            for (const auto& p : _stats.huntPiles)
            {
                if ((p.second & MMOStats::HUNT_PILE_SEEN) == 0)
                    continue;   // 주웠다는 삭제만 받고 생성을 못 본 것 — 없어야 하지만 「본 수」에는 안 넣는다
                const int w = (p.second & MMOStats::HUNT_PILE_OUT) != 0 ? 1 : 0;
                piles[w] += 1;
                if ((p.second & MMOStats::HUNT_PILE_PICKED) == 0)
                    left[w] += 1;
            }
            ss << "# HELP mmo_dummy_hunt_piles_total Ground piles the hunters saw on their map (each groundId once), by where they lie against the hunt box\n";
            ss << "# TYPE mmo_dummy_hunt_piles_total counter\n";
            ss << "mmo_dummy_hunt_piles_total{where=\"in\"} " << piles[0] << "\n";
            ss << "mmo_dummy_hunt_piles_total{where=\"out\"} " << piles[1] << "\n\n";
            ss << "# HELP mmo_dummy_hunt_piles_left_total Of those, piles nobody picked up (expired or still lying)\n";
            ss << "# TYPE mmo_dummy_hunt_piles_left_total counter\n";
            ss << "mmo_dummy_hunt_piles_left_total{where=\"in\"} " << left[0] << "\n";
            ss << "mmo_dummy_hunt_piles_left_total{where=\"out\"} " << left[1] << "\n\n";
        }
        WriteCounter(ss, "mmo_dummy_hunt_out_attacks_total", "Hunter attacks on a target outside the inner hunt box (only when no target is inside)", _stats.huntOutAttacks);
        WriteCounter(ss, "mmo_dummy_hunt_out_kills_total", "Of those targets, the ones the hunters landed the last hit on", _stats.huntOutKills);

        // ── 포털 — 존 mmo_portal_used_total · mmo_portal_rejected_total 과 대조하는 더미 쪽 장부(포털꾼만 센다) ──
        //   맵 · 포털 라벨은 매니저가 표에서 읽은 번호다(이번 더미 QA 설정이면 맵 35 · 36 · 포털 822 · 823). 못 읽었으면 -1
        {
            const auto Gauge = [&](const char* name, const char* help, int64_t v) {
                ss << "# HELP " << name << " " << help << "\n";
                ss << "# TYPE " << name << " gauge\n";
                ss << name << " " << v << "\n\n";
            };
            Gauge("mmo_dummy_portal_workers", "Dummies acting as portal workers", _stats.portalWorkers.load(std::memory_order_relaxed));
            Gauge("mmo_dummy_portal_table_ok", "1 if both portal rows were read from PortalTable.csv", _stats.portalTableOk.load(std::memory_order_relaxed));
            const std::string map0 = std::to_string(_stats.portalMap[0].load(std::memory_order_relaxed));
            const std::string map1 = std::to_string(_stats.portalMap[1].load(std::memory_order_relaxed));
            const std::string id0 = std::to_string(_stats.portalId[0].load(std::memory_order_relaxed));
            const std::string id1 = std::to_string(_stats.portalId[1].load(std::memory_order_relaxed));
            const std::string enterLabels[MMOStats::PORTAL_ENTER_SLOTS] = { map0, map1, "other" };
            static constexpr const char* KINDS[MMOStats::PORTAL_KINDS] = { "use", "far", "wrong" };                 // DummyClient::PortalKind 순서
            static constexpr const char* REASONS[MMOStats::PORTAL_REJECT_SLOTS] = { "too_far", "no_portal", "other" };   // 거절 사유 4 · 5 · 그 밖
            ss << "# HELP mmo_dummy_portal_entered_total Portal workers by the map of their first zone info after connecting\n";
            ss << "# TYPE mmo_dummy_portal_entered_total counter\n";
            for (int i = 0; i < MMOStats::PORTAL_ENTER_SLOTS; ++i)
                ss << "mmo_dummy_portal_entered_total{map=\"" << enterLabels[i] << "\"} " << _stats.portalEntered[i].load(std::memory_order_relaxed) << "\n";
            ss << "\n";
            ss << "# HELP mmo_dummy_portal_sent_total Total portal uses sent, by kind (use = walked into reach · far = on purpose out of reach · wrong = on purpose the other map's portal)\n";
            ss << "# TYPE mmo_dummy_portal_sent_total counter\n";
            for (int i = 0; i < MMOStats::PORTAL_KINDS; ++i)
                ss << "mmo_dummy_portal_sent_total{kind=\"" << KINDS[i] << "\"} " << _stats.portalSent[i].load(std::memory_order_relaxed) << "\n";
            ss << "\n";
            ss << "# HELP mmo_dummy_portal_ok_total Portal uses that arrived on the expected map and spot, by portal\n";
            ss << "# TYPE mmo_dummy_portal_ok_total counter\n";
            ss << "mmo_dummy_portal_ok_total{portal=\"" << id0 << "\"} " << _stats.portalOk[0].load(std::memory_order_relaxed) << "\n";
            ss << "mmo_dummy_portal_ok_total{portal=\"" << id1 << "\"} " << _stats.portalOk[1].load(std::memory_order_relaxed) << "\n\n";
            WriteCounter(ss, "mmo_dummy_portal_wrong_arrival_total", "Portal successes on another map or spot, and on-purpose wrong uses that succeeded", _stats.portalWrongArrival);
            ss << "# HELP mmo_dummy_portal_rejected_total Total portal rejections received, by reason\n";
            ss << "# TYPE mmo_dummy_portal_rejected_total counter\n";
            for (int i = 0; i < MMOStats::PORTAL_REJECT_SLOTS; ++i)
                ss << "mmo_dummy_portal_rejected_total{reason=\"" << REASONS[i] << "\"} " << _stats.portalRejected[i].load(std::memory_order_relaxed) << "\n";
            ss << "\n";
            WriteCounter(ss, "mmo_dummy_portal_no_answer_total", "Portal uses with no answer in time or cut by a disconnect", _stats.portalNoAnswer);
            WriteCounter(ss, "mmo_dummy_portal_unexpected_total", "Portal answers nobody waited for", _stats.portalUnexpected);
            WriteCounter(ss, "mmo_dummy_portal_wall_stops_total", "Times the server stopped a portal worker walking to the portal", _stats.portalWallStops);
            WriteCounter(ss, "mmo_dummy_portal_lost_total", "Portal workers on a map with neither portal (once per connection)", _stats.portalLost);
            WriteCounter(ss, "mmo_dummy_portal_bag_changes_total", "Bag, slot and money packets portal workers received after the one of each on entering", _stats.portalBagChanges);
            ss << "# HELP mmo_dummy_portal_on_map Portal workers now on the map of each portal\n";
            ss << "# TYPE mmo_dummy_portal_on_map gauge\n";
            ss << "mmo_dummy_portal_on_map{map=\"" << map0 << "\"} " << _stats.portalOnMap[0].load(std::memory_order_relaxed) << "\n";
            ss << "mmo_dummy_portal_on_map{map=\"" << map1 << "\"} " << _stats.portalOnMap[1].load(std::memory_order_relaxed) << "\n\n";
        }

        // ── 배후 이동(12-16) — 존 mmo_skill_cast_total · mmo_skill_moves_total · mmo_skill_rejected_total 과 대조하는 더미 쪽 장부(배후꾼만 센다) ──
        {
            ss << "# HELP mmo_dummy_blink_workers Dummies acting as blink workers\n";
            ss << "# TYPE mmo_dummy_blink_workers gauge\n";
            ss << "mmo_dummy_blink_workers " << _stats.blinkWorkers.load(std::memory_order_relaxed) << "\n\n";
            WriteCounter(ss, "mmo_dummy_blink_saw_monster_total", "Blink workers that saw a monster (once per dummy)", _stats.blinkSawMonster);
            static constexpr const char* KINDS[MMOStats::BLINK_KINDS] = { "normal", "target0", "far", "cooldown_probe" };   // DummyClient::BlinkKind 순서
            ss << "# HELP mmo_dummy_blink_sent_total Total blink casts sent, by kind (normal = a stopped monster in reach · target0 = no target · far = on purpose out of range · cooldown_probe = on purpose during the cooldown)\n";
            ss << "# TYPE mmo_dummy_blink_sent_total counter\n";
            for (int i = 0; i < MMOStats::BLINK_KINDS; ++i)
                ss << "mmo_dummy_blink_sent_total{kind=\"" << KINDS[i] << "\"} " << _stats.blinkSent[i].load(std::memory_order_relaxed) << "\n";
            ss << "\n";
            WriteCounter(ss, "mmo_dummy_blink_ok_total", "Blink casts answered with the cast broadcast and the caster's own position sync", _stats.blinkOk);
            //   와이어 SkillFail 0~8 순서 · 존 mmo_skill_rejected_total 과 같은 이름(존의 not_for_caster 는 와이어로 bad_skill 이다)
            static constexpr const char* REASONS[MMOStats::BLINK_FAIL_SLOTS] = { "bad_skill", "dead", "cooldown", "low_hp", "no_target", "low_mp", "out_of_range", "casting", "blocked" };
            ss << "# HELP mmo_dummy_blink_rejected_total Total blink rejections received, by wire reason\n";
            ss << "# TYPE mmo_dummy_blink_rejected_total counter\n";
            for (int i = 0; i < MMOStats::BLINK_FAIL_SLOTS; ++i)
                ss << "mmo_dummy_blink_rejected_total{reason=\"" << REASONS[i] << "\"} " << _stats.blinkRejected[i].load(std::memory_order_relaxed) << "\n";
            ss << "\n";
            WriteCounter(ss, "mmo_dummy_blink_no_answer_total", "Blink casts with no answer in time or cut by a disconnect", _stats.blinkNoAnswer);
            WriteCounter(ss, "mmo_dummy_blink_unexpected_total", "Blink answers other than the expected ones, or nobody waited for", _stats.blinkUnexpected);
            WriteCounter(ss, "mmo_dummy_blink_bad_landing_total", "Blink successes whose landing spot is off the spot behind the target by more than 0.6 tiles", _stats.blinkBadLanding);
            std::lock_guard<std::mutex> lock(_stats.viewLock);
            ss << "# HELP mmo_dummy_blink_char One blink worker's own ledger - successes, last known own position, last mana\n";
            ss << "# TYPE mmo_dummy_blink_char gauge\n";
            for (const auto& b : _stats.blinkChars)
            {
                const std::string who = std::to_string(b.first);
                ss << "mmo_dummy_blink_char{character=\"" << who << "\",field=\"ok\"} " << b.second.ok << "\n";
                ss << "mmo_dummy_blink_char{character=\"" << who << "\",field=\"x\"} " << b.second.x << "\n";
                ss << "mmo_dummy_blink_char{character=\"" << who << "\",field=\"y\"} " << b.second.y << "\n";
                ss << "mmo_dummy_blink_char{character=\"" << who << "\",field=\"mp\"} " << b.second.mp << "\n";
            }
            ss << "\n";
        }

        // ── 장비 강화(12-16) — 존 mmo_enhance_tried_total · rejected_total · money_spent_total 과 대조하는 더미 쪽 장부(강화꾼만 센다) ──
        {
            ss << "# HELP mmo_dummy_enhance_workers Dummies acting as enhance workers\n";
            ss << "# TYPE mmo_dummy_enhance_workers gauge\n";
            ss << "mmo_dummy_enhance_workers " << _stats.enhanceWorkers.load(std::memory_order_relaxed) << "\n\n";
            ss << "# HELP mmo_dummy_enhance_table_rows Rows of EnhanceTable.csv the dummies read (0 = not read - enhance workers do nothing)\n";
            ss << "# TYPE mmo_dummy_enhance_table_rows gauge\n";
            ss << "mmo_dummy_enhance_table_rows " << _stats.enhanceTableRows.load(std::memory_order_relaxed) << "\n\n";
            WriteCounter(ss, "mmo_dummy_enhance_smith_seen_total", "Enhance workers that saw the smith (once per dummy)", _stats.enhanceSmithSeen);
            WriteCounter(ss, "mmo_dummy_enhance_sent_total", "Total enhance requests sent (on-purpose wrong ones included)", _stats.enhanceSent);
            ss << "# HELP mmo_dummy_enhance_result_total Enhance requests that paid, by target level and result\n";
            ss << "# TYPE mmo_dummy_enhance_result_total counter\n";
            for (int lv = 1; lv < MMOStats::ENHANCE_LEVELS; ++lv)
            {
                ss << "mmo_dummy_enhance_result_total{level=\"" << lv << "\",result=\"success\"} " << _stats.enhanceResult[lv][0].load(std::memory_order_relaxed) << "\n";
                ss << "mmo_dummy_enhance_result_total{level=\"" << lv << "\",result=\"fail\"} " << _stats.enhanceResult[lv][1].load(std::memory_order_relaxed) << "\n";
            }
            ss << "\n";
            //   와이어 EnhanceResult 2~12 순서 · 존 mmo_enhance_rejected_total 과 같은 이름
            static constexpr const char* REASONS[MMOStats::ENHANCE_RESULTS] = { "success", "failed", "dead", "no_npc", "not_in_reach", "not_smith", "bad_slot",
                                                                                "item_changed", "level_changed", "not_equip", "in_trade", "max_level", "not_enough_money" };
            ss << "# HELP mmo_dummy_enhance_rejected_total Total enhance rejections received, by wire reason\n";
            ss << "# TYPE mmo_dummy_enhance_rejected_total counter\n";
            for (int i = 2; i < MMOStats::ENHANCE_RESULTS; ++i)
                ss << "mmo_dummy_enhance_rejected_total{reason=\"" << REASONS[i] << "\"} " << _stats.enhanceRejected[i].load(std::memory_order_relaxed) << "\n";
            ss << "\n";
            WriteCounter(ss, "mmo_dummy_enhance_no_answer_total", "Enhance, sort or equip requests with no answer in time or cut by a disconnect", _stats.enhanceNoAnswer);
            WriteCounter(ss, "mmo_dummy_enhance_unexpected_total", "Enhance answers other than expected, slot or money packets nobody waited for, sorts with a wrong layout", _stats.enhanceUnexpected);
            WriteCounter(ss, "mmo_dummy_enhance_money_spent_total", "Money (jeon) the enhance workers paid - success and fail alike", _stats.enhanceMoneySpent);
            WriteCounter(ss, "mmo_dummy_enhance_ledger_checks_total", "Times an enhance worker compared its (item, level) ledger with its cells", _stats.enhanceLedgerChecks);
            WriteCounter(ss, "mmo_dummy_enhance_ledger_mismatch_total", "Ledger checks whose (item, level) counts differed - a level doubled or vanished", _stats.enhanceLedgerMismatch);
            WriteCounter(ss, "mmo_dummy_enhance_worn_success_total", "Enhance successes on the worn slot (900)", _stats.enhanceWornSuccess);
            WriteCounter(ss, "mmo_dummy_enhance_stats_ok_total", "Worn successes followed in 500 ms by MY_STATS whose attack rose by the table step", _stats.enhanceStatsOk);
            WriteCounter(ss, "mmo_dummy_enhance_stats_wrong_total", "Worn successes without that MY_STATS or with another attack change", _stats.enhanceStatsWrong);
            WriteCounter(ss, "mmo_dummy_enhance_sort_sent_total", "Bag sorts the enhance workers sent", _stats.enhanceSortSent);
            WriteCounter(ss, "mmo_dummy_enhance_sort_slots_total", "Slot packets the enhance workers received as sort answers", _stats.enhanceSortSlots);
            WriteCounter(ss, "mmo_dummy_enhance_equip_total", "Equips the enhance workers made (two slot packets each)", _stats.enhanceEquip);
            std::lock_guard<std::mutex> lock(_stats.viewLock);
            ss << "# HELP mmo_dummy_enhance_money One enhance worker's last S2C_MONEY\n";
            ss << "# TYPE mmo_dummy_enhance_money gauge\n";
            for (const auto& e : _stats.enhanceChars)
                ss << "mmo_dummy_enhance_money{character=\"" << e.first << "\"} " << e.second.money << "\n";
            ss << "\n# HELP mmo_dummy_enhance_spent Money one enhance worker paid for enhancing (kept over reconnects)\n";
            ss << "# TYPE mmo_dummy_enhance_spent gauge\n";
            for (const auto& e : _stats.enhanceChars)
                ss << "mmo_dummy_enhance_spent{character=\"" << e.first << "\"} " << e.second.spent << "\n";
            ss << "\n# HELP mmo_dummy_enhance_cell One enhance worker's known cell - the value is the enhance level\n";
            ss << "# TYPE mmo_dummy_enhance_cell gauge\n";
            for (const auto& e : _stats.enhanceChars)
                for (const auto& c : e.second.cells)
                    ss << "mmo_dummy_enhance_cell{character=\"" << e.first << "\",slot=\"" << c.first << "\",item=\"" << c.second.itemId << "\"} " << static_cast<int>(c.second.enhance) << "\n";
            ss << "\n";
        }

        // ── 보호구 · 장신구 착용 칸(12-17) — 존 mmo_equip_total · mmo_equip_part_total · mmo_equip_rejected_total 과 대조하는 더미 쪽 장부(장착꾼만 센다) ──
        {
            static constexpr const char* OPS[MMOStats::EQUIP_OPS] = { "equip", "unequip" };                       // 존 op 라벨과 같은 이름
            static constexpr const char* PARTS[MMOStats::EQUIP_PARTS] = { "weapon", "head", "body", "feet", "acc" };   // 존 part 라벨 · 아이템 표 slot 글자
            static constexpr const char* REASONS[MMOStats::EQUIP_FAILS] = { "bad_slot", "empty", "not_equippable", "dead", "cooldown", "tab_full",
                                                                            "in_trade", "item_changed", "wrong_job", "level_too_low" };   // 와이어 EquipFail 0~9 순서 · 존과 같은 이름
            ss << "# HELP mmo_dummy_equip_workers Dummies acting as equip workers\n";
            ss << "# TYPE mmo_dummy_equip_workers gauge\n";
            ss << "mmo_dummy_equip_workers " << _stats.equipWorkers.load(std::memory_order_relaxed) << "\n\n";
            ss << "# HELP mmo_dummy_equip_table_rows Equip rows of ItemTable.csv the dummies read (0 = not read - equip workers do nothing)\n";
            ss << "# TYPE mmo_dummy_equip_table_rows gauge\n";
            ss << "mmo_dummy_equip_table_rows " << _stats.equipTableRows.load(std::memory_order_relaxed) << "\n\n";
            ss << "# HELP mmo_dummy_equip_sent_total Equip / unequip requests sent (on-purpose wrong ones included)\n";
            ss << "# TYPE mmo_dummy_equip_sent_total counter\n";
            for (int op = 0; op < MMOStats::EQUIP_OPS; ++op)
                ss << "mmo_dummy_equip_sent_total{op=\"" << OPS[op] << "\"} " << _stats.equipSent[op].load(std::memory_order_relaxed) << "\n";
            ss << "\n# HELP mmo_dummy_equip_ok_total Equip / unequip requests answered by two slot packets, by worn slot\n";
            ss << "# TYPE mmo_dummy_equip_ok_total counter\n";
            for (int op = 0; op < MMOStats::EQUIP_OPS; ++op)
                for (int part = 0; part < MMOStats::EQUIP_PARTS; ++part)
                    ss << "mmo_dummy_equip_ok_total{op=\"" << OPS[op] << "\",part=\"" << PARTS[part] << "\"} " << _stats.equipOk[op][part].load(std::memory_order_relaxed) << "\n";
            ss << "\n# HELP mmo_dummy_equip_rejected_total Equip rejections received with the expected reason, by wire reason\n";
            ss << "# TYPE mmo_dummy_equip_rejected_total counter\n";
            for (int i = 0; i < MMOStats::EQUIP_FAILS; ++i)
                ss << "mmo_dummy_equip_rejected_total{reason=\"" << REASONS[i] << "\"} " << _stats.equipRejected[i].load(std::memory_order_relaxed) << "\n";
            ss << "\n";
            WriteCounter(ss, "mmo_dummy_equip_no_answer_total", "Equip / unequip requests with no answer in 2 s or cut by a disconnect", _stats.equipNoAnswer);
            WriteCounter(ss, "mmo_dummy_equip_unexpected_total", "Equip answers other than expected, slot packets nobody waited for, slot pairs other than the expected swap", _stats.equipUnexpected);
            WriteCounter(ss, "mmo_dummy_equip_stats_ok_total", "Equip successes whose attack, defense and max HP changed by the table step (and only then)", _stats.equipStatsOk);
            WriteCounter(ss, "mmo_dummy_equip_stats_wrong_total", "Equip successes with a missing, extra or wrong MY_STATS / ACTOR_STATS", _stats.equipStatsWrong);
            WriteCounter(ss, "mmo_dummy_equip_ledger_checks_total", "Times an equip worker compared its (item, count) ledger with its first item list", _stats.equipLedgerChecks);
            WriteCounter(ss, "mmo_dummy_equip_ledger_mismatch_total", "Ledger checks that differed - an item appeared or vanished", _stats.equipLedgerMismatch);
            std::lock_guard<std::mutex> lock(_stats.viewLock);
            ss << "# HELP mmo_dummy_equip_cell One equip worker's known cell - the value is the count\n";
            ss << "# TYPE mmo_dummy_equip_cell gauge\n";
            for (const auto& e : _stats.equipChars)
                for (const auto& c : e.second.cells)
                    ss << "mmo_dummy_equip_cell{character=\"" << e.first << "\",slot=\"" << c.first << "\",item=\"" << c.second.itemId << "\"} " << c.second.count << "\n";
            ss << "\n# HELP mmo_dummy_equip_stat One equip worker's last attack, defense (MY_STATS) and max HP (own ACTOR_STATS) - only once all three arrived\n";
            ss << "# TYPE mmo_dummy_equip_stat gauge\n";
            for (const auto& e : _stats.equipChars)
            {
                const EquipCharView& v = e.second;
                if (v.attack == INT32_MIN || v.defense == INT32_MIN || v.maxHp < 0)
                    continue;
                ss << "mmo_dummy_equip_stat{character=\"" << e.first << "\",stat=\"attack\"} " << v.attack << "\n";
                ss << "mmo_dummy_equip_stat{character=\"" << e.first << "\",stat=\"defense\"} " << v.defense << "\n";
                ss << "mmo_dummy_equip_stat{character=\"" << e.first << "\",stat=\"max_hp\"} " << v.maxHp << "\n";
            }
            ss << "\n";
        }

        // ── 친구 목록(12-16) — 존 mmo_friend_* · 월드 mmo_world_friend_* 와 대조하는 더미 쪽 장부(친구꾼만 센다 · 목록 받음은 모든 더미) ──
        {
            static constexpr const char* OPS[MMOStats::FRIEND_OPS] = { "add", "remove" };   // 존 op 라벨과 같은 이름
            static constexpr const char* RESULTS[MMOStats::FRIEND_RESULTS] = { "ok", "not_found", "self", "already", "full", "not_friend", "bad_name", "busy", "db_error", "no_character" };   // 0 ok · 1~9 FriendFail · 존과 같은 이름
            static constexpr const char* CHANGES[MMOStats::FRIEND_CHANGES] = { "added", "removed", "online", "offline", "refresh" };
            ss << "# HELP mmo_dummy_friend_workers Dummies acting as friend workers\n";
            ss << "# TYPE mmo_dummy_friend_workers gauge\n";
            ss << "mmo_dummy_friend_workers " << _stats.friendWorkers.load(std::memory_order_relaxed) << "\n\n";
            ss << "# HELP mmo_dummy_friend_sent_total Friend requests sent, by op\n";
            ss << "# TYPE mmo_dummy_friend_sent_total counter\n";
            for (int op = 0; op < MMOStats::FRIEND_OPS; ++op)
                ss << "mmo_dummy_friend_sent_total{op=\"" << OPS[op] << "\"} " << _stats.friendSent[op].load(std::memory_order_relaxed) << "\n";
            ss << "\n# HELP mmo_dummy_friend_result_total Friend answers received, by op and result\n";
            ss << "# TYPE mmo_dummy_friend_result_total counter\n";
            for (int op = 0; op < MMOStats::FRIEND_OPS; ++op)
                for (int r = 0; r < MMOStats::FRIEND_RESULTS; ++r)
                    ss << "mmo_dummy_friend_result_total{op=\"" << OPS[op] << "\",result=\"" << RESULTS[r] << "\"} " << _stats.friendResult[op][r].load(std::memory_order_relaxed) << "\n";
            ss << "\n";
            WriteCounter(ss, "mmo_dummy_friend_no_answer_total", "Friend requests with no answer in 5 s or cut by a disconnect, and KNOWN lists late over 3 s", _stats.friendNoAnswer);
            WriteCounter(ss, "mmo_dummy_friend_odd_total", "ADDED, REMOVED or FAIL with no request waiting, or for another name or id", _stats.friendOdd);
            WriteCounter(ss, "mmo_dummy_friend_unexpected_total", "Friend answers other than expected", _stats.friendUnexpected);
            WriteCounter(ss, "mmo_dummy_friend_list_recv_total", "Friend lists received (every named dummy gets one on entering)", _stats.friendListRecv);
            ss << "# HELP mmo_dummy_friend_update_recv_total Friend row updates received, by change\n";
            ss << "# TYPE mmo_dummy_friend_update_recv_total counter\n";
            for (int c = 0; c < MMOStats::FRIEND_CHANGES; ++c)
                ss << "mmo_dummy_friend_update_recv_total{change=\"" << CHANGES[c] << "\"} " << _stats.friendUpdateRecv[c].load(std::memory_order_relaxed) << "\n";
            ss << "\n";
            WriteCounter(ss, "mmo_dummy_friend_relogin_total", "Friend workers that disconnected on purpose and came back", _stats.friendRelogin);
            WriteCounter(ss, "mmo_dummy_friend_relogin_checked_total", "First lists after coming back compared with the dummy's own ledger", _stats.friendReloginChecked);
            WriteCounter(ss, "mmo_dummy_friend_relogin_mismatch_total", "Those first lists whose ids or names differed from the ledger", _stats.friendReloginMismatch);
            WriteCounter(ss, "mmo_dummy_friend_leak_total", "Updates or online flags about the stranger who never adds this dummy", _stats.friendLeak);
            WriteCounter(ss, "mmo_dummy_friend_misdelivered_total", "Online flags for someone not in the dummy's ledger", _stats.friendMisdelivered);
            WriteCounter(ss, "mmo_dummy_friend_online_seen_total", "Rows seen online (passed volume)", _stats.friendOnlineSeen);
            ss << "# HELP mmo_dummy_friend_view_checked End state compared once, 8 s after friend requests stopped (0 or 1)\n";
            ss << "# TYPE mmo_dummy_friend_view_checked gauge\n";
            ss << "mmo_dummy_friend_view_checked " << _stats.friendViewChecked.load(std::memory_order_relaxed) << "\n\n";
            ss << "# HELP mmo_dummy_friend_view_rows Rows the friend workers showed at the end check\n";
            ss << "# TYPE mmo_dummy_friend_view_rows gauge\n";
            ss << "mmo_dummy_friend_view_rows " << _stats.friendViewRows.load(std::memory_order_relaxed) << "\n\n";
            ss << "# HELP mmo_dummy_friend_view_wrong Rows or row sets that differed from the expectation at the end check\n";
            ss << "# TYPE mmo_dummy_friend_view_wrong gauge\n";
            ss << "mmo_dummy_friend_view_wrong " << _stats.friendViewWrong.load(std::memory_order_relaxed) << "\n\n";
            ss << "# HELP mmo_dummy_friend_view_mutual_online Rows expected online at the end check (both added each other, friend online)\n";
            ss << "# TYPE mmo_dummy_friend_view_mutual_online gauge\n";
            ss << "mmo_dummy_friend_view_mutual_online " << _stats.friendViewMutualOnline.load(std::memory_order_relaxed) << "\n\n";
            std::lock_guard<std::mutex> lock(_stats.viewLock);
            ss << "# HELP mmo_dummy_friend_row One friend in a friend worker's own ledger\n";
            ss << "# TYPE mmo_dummy_friend_row gauge\n";
            for (const auto& f : _stats.friendRows)
                for (const int64_t id : f.second)
                    ss << "mmo_dummy_friend_row{character=\"" << f.first << "\",friend=\"" << id << "\"} 1\n";
            ss << "\n";
        }

        // ── 1:1 결투(12-16) — 존 mmo_duel_* 와 대조하는 더미 쪽 장부(결투꾼만 센다 · 결투 설계 12-1) ──
        {
            static constexpr const char* OPS[MMOStats::DUEL_OPS]     = { "request", "answer", "attack" };
            static constexpr const char* FAILS[MMOStats::DUEL_FAILS] = { "no_target", "self", "dead", "target_dead", "self_busy", "target_busy", "no_request" };   // 와이어 DuelFail 차례(존 reason 라벨과 같은 글자)
            static constexpr const char* ENDS[MMOStats::DUEL_ENDS]   = { "defeated", "declined", "expired", "left", "dead" };                                       // 와이어 DuelEnd 차례(존 why 라벨과 같은 글자)
            static constexpr const char* SIDES[2]                    = { "dealt", "taken" };
            ss << "# HELP mmo_dummy_duel_workers Dummies acting as duel workers\n";
            ss << "# TYPE mmo_dummy_duel_workers gauge\n";
            ss << "mmo_dummy_duel_workers " << _stats.duelWorkers.load(std::memory_order_relaxed) << "\n\n";
            ss << "# HELP mmo_dummy_duel_sent_total Duel packets sent, by op\n";
            ss << "# TYPE mmo_dummy_duel_sent_total counter\n";
            for (int i = 0; i < MMOStats::DUEL_OPS; ++i)
                ss << "mmo_dummy_duel_sent_total{op=\"" << OPS[i] << "\"} " << _stats.duelSent[i].load(std::memory_order_relaxed) << "\n";
            ss << "\n# HELP mmo_dummy_duel_fail_total S2C_DUEL_FAIL received, by reason\n";
            ss << "# TYPE mmo_dummy_duel_fail_total counter\n";
            for (int i = 0; i < MMOStats::DUEL_FAILS; ++i)
                ss << "mmo_dummy_duel_fail_total{reason=\"" << FAILS[i] << "\"} " << _stats.duelFail[i].load(std::memory_order_relaxed) << "\n";
            ss << "\n";
            WriteCounter(ss, "mmo_dummy_duel_asks_total", "S2C_DUEL_ASK received", _stats.duelAsks);
            WriteCounter(ss, "mmo_dummy_duel_declined_total", "Duel requests the answering worker declined", _stats.duelDeclined);
            WriteCounter(ss, "mmo_dummy_duel_started_total", "S2C_DUEL_START received (both sides count)", _stats.duelStarted);
            ss << "# HELP mmo_dummy_duel_end_seen_total S2C_DUEL_END received, by why\n";
            ss << "# TYPE mmo_dummy_duel_end_seen_total counter\n";
            for (int i = 0; i < MMOStats::DUEL_ENDS; ++i)
                ss << "mmo_dummy_duel_end_seen_total{why=\"" << ENDS[i] << "\"} " << _stats.duelEndSeen[i].load(std::memory_order_relaxed) << "\n";
            ss << "\n";
            WriteCounter(ss, "mmo_dummy_duel_left_total", "Challengers that disconnected on purpose during a duel", _stats.duelLeft);
            ss << "# HELP mmo_dummy_duel_hits_total DAMAGE between duel partners seen, by side\n";
            ss << "# TYPE mmo_dummy_duel_hits_total counter\n";
            for (int i = 0; i < 2; ++i)
                ss << "mmo_dummy_duel_hits_total{side=\"" << SIDES[i] << "\"} " << _stats.duelHits[i].load(std::memory_order_relaxed) << "\n";
            ss << "\n";
            WriteCounter(ss, "mmo_dummy_duel_zero_hp_total", "Hits from the duel partner that left 0 hp (must stay 0)", _stats.duelZeroHp);
            WriteCounter(ss, "mmo_dummy_duel_self_death_total", "S2C_DEATH about the duel worker itself (must stay 0)", _stats.duelSelfDeath);
            WriteCounter(ss, "mmo_dummy_duel_self_respawn_total", "S2C_RESPAWN about the duel worker itself (must stay 0)", _stats.duelSelfRespawn);
            WriteCounter(ss, "mmo_dummy_duel_no_answer_total", "Duel requests with no answer in 5 s, attacks with no echo in 3 s, or cut by a disconnect", _stats.duelNoAnswer);
            WriteCounter(ss, "mmo_dummy_duel_unexpected_total", "Duel packets that should not happen in this run, or a refusal reason other than expected", _stats.duelUnexpected);
            WriteCounter(ss, "mmo_dummy_duel_wrong_total", "Opponent, loser or swing target id that is not the partner", _stats.duelWrong);
        }

        // ── 칸 장부 — 창고꾼 · 버리기꾼 · 정리꾼 · 사냥꾼이 아는 자기 칸. 내보낸 뒤 DB 줄과 하나씩 견준다(넷을 안 켜면 사람 수 0 · 줄 없음) ──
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
