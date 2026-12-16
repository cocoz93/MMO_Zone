#pragma once
#include "WinSockDef.h"
#include <vector>
#include <memory>
#include <thread>
#include <atomic>
#include <string>
#include "DummyClient.h"
#include "MMOStressConfig.h"
#include "MMOStats.h"

class DummyManager
{
public:
    DummyManager(const MMOStressConfig& config, MMOStats& stats, int clientCount);
    ~DummyManager();

    void Start();
    void Stop();

private:
    void NetworkLoop();

    const MMOStressConfig& _config;
    MMOStats&          _stats;
    const int          _clientCount;
    PortalRoute        _portalRoute;   // 포털꾼이 오갈 두 포털(PortalGo · PortalBack) — 만들 때 한 번 읽고 포털꾼에게 주소를 준다
    EnhanceTableView   _enhanceTable;  // 강화꾼이 아는 강화 표(EnhanceTable.csv) — 만들 때 한 번 읽고 강화꾼에게 주소를 준다(12-16)

    std::vector<std::unique_ptr<DummyClient>> _clients;
    std::thread       _networkThread;
    std::atomic<bool> _running{false};

    // RampUp: 점진적 접속 제어
    int     _rampUpCount    = 0;        // 현재까지 접속 허용된 클라이언트 수
    int64_t _lastRampUpMs   = 0;        // 마지막 rampUp 시각
};
