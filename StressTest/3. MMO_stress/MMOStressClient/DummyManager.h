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
    void CheckFriendView(int64_t nowMs);   // 친구꾼 끝 상태 대조 — 멈춘 뒤 한 번(12-16)

    const MMOStressConfig& _config;
    MMOStats&          _stats;
    const int          _clientCount;
    PortalRoute        _portalRoute;   // 포털꾼이 오갈 두 포털(PortalGo · PortalBack) — 만들 때 한 번 읽고 포털꾼에게 주소를 준다
    EnhanceTableView   _enhanceTable;  // 강화꾼이 아는 강화 표(EnhanceTable.csv) — 만들 때 한 번 읽고 강화꾼에게 주소를 준다(12-16)
    EquipTableView     _equipTable;    // 장착꾼이 아는 장비 표(ItemTable.csv 의 equip 줄) — 만들 때 한 번 읽고 장착꾼에게 주소를 준다(12-17)

    std::vector<std::unique_ptr<DummyClient>> _clients;
    std::vector<DummyClient*> _friendRing;   // 친구꾼 차례대로(고리) — 5명 미만이면 비운다(12-16)
    bool              _friendChecked = false;   // 끝 상태 대조를 했다
    int64_t           _friendGoAtMs  = 0;       // 친구꾼이 요청 · 다시 접속을 시작해도 되는 시각(0 = 아직 — 더미가 다 안 들어옴). 친구꾼이 주소를 든다
    bool              _hasDuelers    = false;   // 결투꾼 짝이 하나라도 있다(12-16)
    int64_t           _duelGoAtMs    = 0;       // 결투꾼이 신청 · 일부러 끊기를 시작해도 되는 시각 — 친구꾼과 같은 까닭 · 같은 여유. 결투꾼이 주소를 든다
    std::thread       _networkThread;
    std::atomic<bool> _running{false};

    // RampUp: 점진적 접속 제어
    int     _rampUpCount    = 0;        // 현재까지 접속 허용된 클라이언트 수
    int64_t _lastRampUpMs   = 0;        // 마지막 rampUp 시각
};
