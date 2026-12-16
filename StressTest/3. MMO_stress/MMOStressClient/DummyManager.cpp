#include "DummyManager.h"
#include <Windows.h>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <timeapi.h>
#include <vector>

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "winmm.lib")

namespace
{
    // 포털꾼이 오갈 두 줄 — 실행 파일 옆 PortalTable.csv(서버와 같은 파일 · Run/bin). 값 검사는 서버가 기동 때 했다(PortalTable.cpp) — 여기는 숫자 여덟을 읽기만 한다.
    //   줄 거르기는 GameClient/ClientBlockTable.h 와 같다(UTF-8 BOM · 빈 줄 · '#' 주석 · 첫 글자가 숫자가 아닌 헤더). 칸 = portalId,mapId,x,y,radius,targetMapId,targetX,targetY,name(이름은 안 읽음)
    //   둘 다 찾아야 ok — 못 찾으면 포털꾼은 아무것도 안 보낸다(지표 mmo_dummy_portal_table_ok 0 · 시험 P1 이 잡는다)
    PortalRoute LoadPortalRoute(int goId, int backId)
    {
        PortalRoute route;
        wchar_t exePath[MAX_PATH];
        GetModuleFileNameW(NULL, exePath, MAX_PATH);
        std::wstring path(exePath);
        path = path.substr(0, path.find_last_of(L"\\/") + 1) + L"PortalTable.csv";

        std::ifstream file(path);
        if (!file)
            return route;
        bool gotGo = false, gotBack = false;
        std::string line;
        while (std::getline(file, line))
        {
            if (line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xEF)   // UTF-8 BOM
                line = line.substr(3);
            if (line.empty() || line[0] < '0' || line[0] > '9')
                continue;
            std::vector<double> v;
            std::stringstream ss(line);
            std::string cell;
            while (v.size() < 8 && std::getline(ss, cell, ','))
            {
                char* end = nullptr;
                const double d = std::strtod(cell.c_str(), &end);
                if (end == cell.c_str())
                    break;
                v.push_back(d);
            }
            if (v.size() != 8)
                continue;
            PortalEnd e;
            e.id     = static_cast<int32_t>(v[0]);
            e.map    = static_cast<int32_t>(v[1]);
            e.x      = static_cast<float>(v[2]);
            e.y      = static_cast<float>(v[3]);
            e.radius = static_cast<float>(v[4]);
            e.toMap  = static_cast<int32_t>(v[5]);
            e.toX    = static_cast<float>(v[6]);
            e.toY    = static_cast<float>(v[7]);
            if (e.id == goId)
            {
                route.go = e;
                gotGo    = true;
            }
            else if (e.id == backId)
            {
                route.back = e;
                gotBack    = true;
            }
        }
        route.ok = gotGo && gotBack;
        return route;
    }

    // 강화꾼이 아는 강화 표 — 실행 파일 옆 EnhanceTable.csv(서버와 같은 파일 · Run/bin). 줄 거르기는 위 포털 표와 같다. 칸 = level,cost,successPct,attack
    //   단계가 1부터 이어지는 줄만 받는다 — 어긋나면 그 자리에서 멈춘다(못 읽으면 줄 0 → 강화꾼은 아무것도 안 보낸다 · 지표 mmo_dummy_enhance_table_rows 0 · 시험 E1 이 잡는다)
    EnhanceTableView LoadEnhanceTable()
    {
        EnhanceTableView table;
        wchar_t exePath[MAX_PATH];
        GetModuleFileNameW(NULL, exePath, MAX_PATH);
        std::wstring path(exePath);
        path = path.substr(0, path.find_last_of(L"\\/") + 1) + L"EnhanceTable.csv";

        std::ifstream file(path);
        if (!file)
            return table;
        std::string line;
        while (std::getline(file, line))
        {
            if (line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xEF)   // UTF-8 BOM
                line = line.substr(3);
            if (line.empty() || line[0] < '0' || line[0] > '9')
                continue;
            long long v[4] = {};
            int n = 0;
            std::stringstream ss(line);
            std::string cell;
            while (n < 4 && std::getline(ss, cell, ','))
            {
                char* end = nullptr;
                v[n] = std::strtoll(cell.c_str(), &end, 10);
                if (end == cell.c_str())
                    break;
                ++n;
            }
            if (n != 4 || v[0] != static_cast<long long>(table.rows.size()) + 1)
                break;
            EnhanceTableView::Row r;
            r.cost   = v[1];
            r.pct    = static_cast<int32_t>(v[2]);
            r.attack = static_cast<int32_t>(v[3]);
            table.rows.push_back(r);
        }
        return table;
    }
}

DummyManager::DummyManager(const MMOStressConfig& config, MMOStats& stats, int clientCount)
    : _config(config)
    , _stats(stats)
    , _clientCount(clientCount)
{
    _clients.reserve(clientCount);
    // 포털꾼이 있을 때만 표를 읽는다 — 지표 라벨(맵 · 포털 번호)도 여기서 적는다(못 읽은 맵은 -1)
    if (config.portalEveryN > 0)
    {
        _portalRoute = LoadPortalRoute(config.portalGo, config.portalBack);
        _stats.portalTableOk.store(_portalRoute.ok ? 1 : 0, std::memory_order_relaxed);
        _stats.portalId[0].store(config.portalGo, std::memory_order_relaxed);
        _stats.portalId[1].store(config.portalBack, std::memory_order_relaxed);
        _stats.portalMap[0].store(_portalRoute.go.map, std::memory_order_relaxed);
        _stats.portalMap[1].store(_portalRoute.back.map, std::memory_order_relaxed);
    }
    // 강화꾼이 있을 때만 표를 읽는다 — 읽은 줄 수를 지표로(못 읽으면 0)
    if (config.enhanceEveryN > 0)
    {
        _enhanceTable = LoadEnhanceTable();
        _stats.enhanceTableRows.store(_enhanceTable.MaxLevel(), std::memory_order_relaxed);
    }
    DummyClient* sorterAlone = nullptr;   // 짝을 기다리는 정리꾼
    for (int i = 0; i < clientCount; ++i)
    {
        _clients.push_back(std::make_unique<DummyClient>());
        _clients.back()->SetIdentity(i, config.devCharacterIdBase != 0 ? config.devCharacterIdBase + i : 0);
        // 창고꾼 — 시험(DummyQaTest)이 같은 규칙(번호 % N == 0)으로 그 캐릭터 행을 주모 곁에 심는다
        if (config.storageEveryN > 0 && i % config.storageEveryN == 0)
        {
            _clients.back()->SetStorageWorker(true);
            _stats.storageWorkers.fetch_add(1, std::memory_order_relaxed);
        }
        // 버리기꾼 — 같은 시험이 같은 규칙(번호 % N == N / 2)으로 둘씩 같은 자리에 심는다. 창고꾼과 겹치면 창고꾼이다
        else if (config.discardEveryN > 0 && i % config.discardEveryN == config.discardEveryN / 2)
        {
            _clients.back()->SetDiscardWorker(true);
            _stats.discardWorkers.fetch_add(1, std::memory_order_relaxed);
        }
        // 정리꾼 — 같은 시험이 같은 규칙(번호 % N == N / 4)으로 둘씩 손 닿는 자리에 심는다. 앞에서부터 둘씩 짝 — 앞 사람이 거래를 신청한다.
        //   짝은 늘 이 매니저(네트워크 스레드 하나)의 더미라 서로 읽어도 잠금이 없다. 홀로 남은 마지막 정리꾼은 거래만 안 한다
        else if (config.sortEveryN > 0 && i % config.sortEveryN == config.sortEveryN / 4)
        {
            DummyClient* me = _clients.back().get();
            me->SetSortWorker(true);
            _stats.sortWorkers.fetch_add(1, std::memory_order_relaxed);
            if (sorterAlone == nullptr)
            {
                sorterAlone = me;
            }
            else
            {
                sorterAlone->SetSortPartner(me, true);
                me->SetSortPartner(sorterAlone, false);
                sorterAlone = nullptr;
            }
        }
        // 사냥꾼 — 같은 시험이 같은 규칙(번호 % N == N × 3 / 4)으로 사냥터(맵 35 굴 끝 방)에 심는다. N = 50 이면 번호 끝자리가 7 이라 위 셋(0 · 5 · 2)과 안 겹친다
        else if (config.huntEveryN > 0 && config.huntMonsterId > 0 && i % config.huntEveryN == config.huntEveryN * 3 / 4)
        {
            _clients.back()->SetHuntWorker(true);
            _stats.huntWorkers.fetch_add(1, std::memory_order_relaxed);
        }
        // 포털꾼 — 같은 시험이 같은 규칙(번호 % N == N − 1)으로 맵 35 의 823 도착 자리에 심는다. N = 10 이면 끝자리 9 라 위 넷(0 · 5 · 2 · 사냥꾼 7)과 안 겹친다
        //   (설계는 N × 3 / 4 = 7 이었으나 사냥꾼(번호 % 50 == 37 — 끝자리 7)이 먼저 들어와 그 자리를 쓴다)
        else if (config.portalEveryN > 0 && i % config.portalEveryN == config.portalEveryN - 1)
        {
            _clients.back()->SetPortalWorker(&_portalRoute);
            _stats.portalWorkers.fetch_add(1, std::memory_order_relaxed);
        }
        // 배후꾼 — 같은 시험이 같은 규칙(번호 % N == N − 2)으로 맵 5 출현 구역 안에 심는다(12-16). N = 10 이면 끝자리 8 이라 위 다섯(0 · 5 · 2 · 사냥꾼 37 · 포털꾼 9)과 안 겹친다
        //   (설계는 N × 3 / 4 = 7 이었으나 그 자리는 사냥꾼(번호 % 50 == 37)이 쓴다 — 겹치면 위 갈래가 먼저 가져가 시험이 센 수와 어긋난다)
        else if (config.blinkEveryN >= 2 && config.blinkSkillId > 0 && i % config.blinkEveryN == config.blinkEveryN - 2)
        {
            _clients.back()->SetBlinkWorker(true);
            _stats.blinkWorkers.fetch_add(1, std::memory_order_relaxed);
        }
        // 강화꾼 — 같은 시험이 같은 규칙(번호 % N == N × 3 / 4)으로 대장장이 곁에 심는다(12-16). N = 10 이면 끝자리 7 이라 창고 0 · 버리기 5 · 정리 2 · 포털 9 · 배후 8 과 안 겹친다.
        //   사냥꾼(번호 % 50 == 37 — 끝자리 7)이 위 갈래에서 먼저 가져가므로 그 번호는 강화꾼이 아니다 — 시험도 같은 규칙으로 센다
        else if (config.enhanceEveryN > 0 && i % config.enhanceEveryN == (config.enhanceEveryN * 3) / 4)
        {
            _clients.back()->SetEnhanceWorker(&_enhanceTable);
            _stats.enhanceWorkers.fetch_add(1, std::memory_order_relaxed);
        }
    }
}

DummyManager::~DummyManager()
{
    Stop();
}

void DummyManager::Start()
{
    _running = true;
    _networkThread = std::thread(&DummyManager::NetworkLoop, this);
}

void DummyManager::Stop()
{
    _running = false;
    if (_networkThread.joinable())
        _networkThread.join();
}

// ─────────────────────────────────────────────────────────────────
// Network Thread
// ─────────────────────────────────────────────────────────────────
void DummyManager::NetworkLoop()
{
    // BATCH는 키우지 말 것. Windows FD_SET/FD_ISSET이 O(fd_count)라
    // 배치당 비용이 O(B^2) → B를 키우면 시스콜은 줄지만 비교가 더 빨리 늘어 손해.
    // 더 큰 확장은 WSAPoll/IOCP로.
    const int   BATCH          = 64;
    const int   total          = _clientCount;
    const auto& ip             = _config.serverIp;
    const int   port           = _config.port;
    const int   loopDelayMs    = _config.loopDelayMs;
    const int   reconnectDelay = _config.reconnectIntervalMs;

    // Sleep(1)이 실제 1ms에 가깝게 동작하도록 타이머 해상도 설정
    timeBeginPeriod(1);

    const int rampUpMs = _config.rampUpIntervalMs;

    // rampUp 비활성(0) → 전체 허용, 활성 → 1개부터 시작
    _rampUpCount  = (rampUpMs <= 0) ? total : 1;
    _lastRampUpMs = DummyClient::NowMs();

    StatsLocal local;

    while (_running)
    {
        int64_t nowMs = DummyClient::NowMs();

        // ── RampUp: 점진적 접속 허용 수 증가 ─────────────────────
        if (rampUpMs > 0 && _rampUpCount < total)
        {
            if (nowMs - _lastRampUpMs >= rampUpMs)
            {
                ++_rampUpCount;
                _lastRampUpMs = nowMs;
            }
        }

        // ── 1. DISCONNECTED 클라이언트 접속 시도 ──────────────────
        for (int i = 0; i < _rampUpCount; ++i)
        {
            auto& c = *_clients[i];
            if (c.IsReadyToConnect(nowMs))
                c.StartConnect(ip, port, local, reconnectDelay);
        }

        // ── 1.5. CONNECTING 타임아웃 체크 ────────────────────────
        for (int i = 0; i < total; ++i)
        {
            auto& c = *_clients[i];
            if (c.IsConnectTimedOut(nowMs, _config.connectTimeoutMs))
                c.OnConnectFailed(local, reconnectDelay);
        }

        // ── 2. select() 배치 루프 (읽기/연결완료 감지) ───────────
        for (int base = 0; base < total; base += BATCH)
        {
            int end = (std::min)(base + BATCH, total);

            fd_set readSet, writeSet, exceptSet;
            FD_ZERO(&readSet);
            FD_ZERO(&writeSet);
            FD_ZERO(&exceptSet);
            bool hasAny = false;

            for (int i = base; i < end; ++i)
            {
                auto& c = *_clients[i];
                SOCKET s = c.GetSocket();
                if (s == INVALID_SOCKET) continue;

                if (c.IsConnected())
                {
                    FD_SET(s, &readSet);
                    hasAny = true;
                }
                else if (c.IsConnecting())
                {
                    FD_SET(s, &writeSet);
                    FD_SET(s, &exceptSet);
                    hasAny = true;
                }
            }

            if (!hasAny) continue;

            timeval tv;
            tv.tv_sec  = 0;
            tv.tv_usec = 0;
            select(0, &readSet, &writeSet, &exceptSet, &tv);

            for (int i = base; i < end; ++i)
            {
                auto& c = *_clients[i];
                SOCKET s = c.GetSocket();
                if (s == INVALID_SOCKET) continue;

                if (c.IsConnecting())
                {
                    if (FD_ISSET(s, &exceptSet))
                    {
                        c.OnConnectFailed(local, reconnectDelay);
                    }
                    else if (FD_ISSET(s, &writeSet))
                    {
                        c.OnConnected(local, reconnectDelay);
                    }
                }

                if (c.IsConnected() && FD_ISSET(s, &readSet))
                {
                    c.OnRecv(local, reconnectDelay);
                    if (c.IsConnected())
                        c.ProcessPackets(local, _config);
                }
            }
        }

        // ── 3. Tick + Heartbeat + FlushSend ──────────────────────
        for (int i = 0; i < total; ++i)
        {
            auto& c = *_clients[i];
            if (!c.IsConnected()) continue;

            c.Tick(local, _config, nowMs);
            c.CheckHeartbeat(local, _config.heartbeatIntervalSec, nowMs);
            c.FlushSend(local, reconnectDelay);
        }

        // ── 4. 루프 work 시간 기록 (Sleep 제외) → 글로벌 flush ──
        // nowMs = 이 바퀴 시작 시각(상단). Sleep 전까지가 실제 처리 비용 = 더미 포화 진단.
        local.RecordLoop(DummyClient::NowMs() - nowMs);
        local.Flush(_stats);

        // ── 5. 루프 딜레이 ────────────────────────────────────────
        Sleep(static_cast<DWORD>(loopDelayMs));
    }

    timeEndPeriod(1);
}
