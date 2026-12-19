#pragma once
#include <string>
#include <Windows.h>
#include <cstdio>
#include <cstdlib>      // wcstol (ClientCores 범위 파싱)

struct MMOStressConfig
{
    // ── [Connection] ────────────────────────────────────────────
    std::string serverIp            = "127.0.0.1";
    int         port                = 6000;
    int         clientCount         = 100;
    int         clientsPerThread    = 2000;
    int         reconnectIntervalMs = 1000;
    int         connectTimeoutMs    = 5000;
    unsigned long long affinityMask = 0;   // 클라 프로세스 코어 핀 (0=미적용)

    // ── [Timing] ────────────────────────────────────────────────
    int         loopDelayMs         = 1;
    int         tickIntervalMs      = 40;

    // ── [Scenario] ──────────────────────────────────────────────
    int         moveProbability         = 75;
    int         stopProbability         = 20;
    int         chatProbability         = 20;
    int         zoneChangeProbability   = 5;
    int         heartbeatIntervalSec    = 20;
    int         targetMapId             = 1;
    int         huntMapId               = 0;   // 사냥 맵 번호 — 0 = 안 함(예전 그대로). 0 보다 크면 창고꾼 · 버리기꾼 · 정리꾼 밖의 더미가 그 맵에 머물며 몬스터를 친다(무작위 존 이동은 꺼진다)
    int         whisperProbability      = 0;   // 틱마다 따로 굴리는 귓속말 몫(%) — 0 = 안 함. 이동·채팅 굴림과 따로라 켜도 그 몫은 그대로
    int         storageEveryN           = 0;   // 더미 번호 % N == 0 이 창고꾼(주모 앞에서 창고만 · 안 걷는다) — 0 = 없음. 더미 QA 가 켠다
    int         storageProbability      = 0;   // 창고꾼이 답을 받은 뒤 틱마다 다음 창고 요청을 굴리는 몫(%)
    int         discardEveryN           = 0;   // 더미 번호 % N == N / 2 가 버리기꾼(제자리에서 버리고 줍기만 · 안 걷는다) — 0 = 없음. 더미 QA 가 켠다
    int         discardProbability      = 0;   // 버리기꾼이 답을 받은 뒤 틱마다 다음 요청을 굴리는 몫(%)
    int         sortEveryN              = 0;   // 더미 번호 % N == N / 4 가 정리꾼(제자리에서 가방을 정리 · 흩뜨리기 · 거래 올리기 · 안 걷는다) — 0 = 없음. 더미 QA 가 켠다
    int         sortProbability         = 0;   // 정리꾼이 답을 받은 뒤 틱마다 다음 요청을 굴리는 몫(%)
    int         huntEveryN              = 0;   // 더미 번호 % N == N × 3 / 4 가 사냥꾼(상자 안 몬스터를 잡고 드롭을 줍는다 · 무작위로 안 걷는다) — 0 = 없음. 더미 QA 가 켠다
    int         huntMonsterId           = 0;   // 사냥꾼이 노릴 몬스터 번호(등장 엔트리의 defId) — 0 = 사냥꾼 없음
    int         huntDropItemId          = 0;   // 그 몬스터가 떨어뜨려야 할 아이템 — 다른 것 · 1개가 아닌 더미를 주우면 「이상한 아이템」으로 센다
    int         huntX0                  = 0;   // 사냥꾼이 움직일 수 있는 상자(칸 · 양끝 포함) — 막힌 칸이 없는 볼록한 네모여야 그 안의 직선 걷기가 벽에 안 닿는다
    int         huntY0                  = 0;
    int         huntX1                  = 0;   //   X1 = 0 이면 상자 없음(맵 전체)
    int         huntY1                  = 0;
    int         portalEveryN            = 0;   // 더미 번호 % N == N − 1 이 포털꾼(두 포털을 오가며 누른다 · 무작위로 안 걷는다) — 0 = 없음. 더미 QA 가 켠다
    int         portalProbability       = 0;   // 포털꾼이 도착 자리에 선 동안 틱마다 다음 걸음(걷기 · 일부러 틀린 누르기)을 굴리는 몫(%)
    int         portalGo                = 822; // 포털꾼이 오갈 포털 한 쌍(PortalTable.csv portalId) — 실행 파일 옆 표에서 두 줄을 읽는다
    int         portalBack              = 823;
    int         blinkEveryN             = 0;   // 더미 번호 % N == N − 2 가 배후꾼(멈춘 몬스터 뒤로 이동 스킬을 쓴다 · 무작위로 안 걷는다) — 0 = 없음. 더미 QA 가 켠다(12-16)
    int         blinkProbability        = 0;   // 배후꾼이 쿨타임이 끝난 뒤 틱마다 다음 시전을 굴리는 몫(%)
    int         blinkSkillId            = 0;   // 이동 스킬 번호(SkillTable.csv effect move) — 0 = 배후꾼 없음
    int         blinkCooldownMs         = 0;   // 그 스킬의 cooldownMs — 시전 방송을 받은 뒤 이만큼(+ 틈) 지나야 다음을 보낸다
    int         blinkRange              = 0;   // 그 스킬의 사거리(area 칸) — 고를 대상의 거리 기준
    int         blinkLandGapX100        = 0;   // 대상 중심에서 내려설 자리까지(대상 몸 반지름 + power) × 100 — INI 는 정수만 읽는다
    int         enhanceEveryN           = 0;   // 더미 번호 % N == N × 3 / 4 가 강화꾼(대장장이 앞에서 장비를 강화 · 가끔 정리 · 끼우기 · 안 걷는다) — 0 = 없음. 더미 QA 가 켠다(12-16)
    int         enhanceProbability      = 0;   // 강화꾼이 답을 받은 뒤 틱마다 다음 요청을 굴리는 몫(%)
    int         friendEveryN            = 0;   // 더미 번호 % N == N − 4 가 친구꾼(고리 이웃 둘 · 남 하나를 이름으로 추가 · 삭제 · 일부러 틀림 · 다시 접속 · 안 걷는다) — 0 = 없음. 더미 QA 가 켠다(12-16).
                                               //   5 미만이면 친구꾼이 없다(N − 4 가 창고꾼 자리 0 과 겹친다)
    int         friendProbability       = 0;   // 친구꾼이 답을 받은 뒤 틱마다 다음 요청을 굴리는 몫(%)
    int         duelEveryN              = 0;   // 더미 번호 % N == 3 이 결투꾼(둘씩 짝 · 앞 사람이 신청하는 도전자 · 원거리 평타로 짝만 때림 · 안 걷는다) — 0 = 없음. 더미 QA 가 켠다(12-16).
                                               //   4 미만이면 결투꾼이 없다(끝자리 3 이 없다). 설계는 N × 3 / 4 였으나 그 자리(끝자리 7)는 강화꾼이 먼저 썼다
    int         duelProbability         = 0;   // 도전자가 결투 · 신청이 없을 때 틱마다 다음 신청을 굴리는 몫(%)
    int         equipEveryN             = 0;   // 더미 번호 % N == 4 가 장착꾼(가방 칸과 착용 칸 다섯 사이로 장비를 끼우고 빼고 가끔 일부러 틀린다 · 안 걷는다) — 0 = 없음. 더미 QA 가 켠다(12-17 보호구 · 장신구).
                                               //   5 이하면 장착꾼이 없다(끝자리 4 가 다른 일꾼과 안 겹치게 N > 4 만 받는다)
    int         equipProbability        = 0;   // 장착꾼이 답을 받은 뒤 틱마다 다음 요청을 굴리는 몫(%)

    // ── [Monitor] ───────────────────────────────────────────────
    int         monitorPort         = 9101;

    // ── [Test] ──────────────────────────────────────────────────
    int         testDurationSec     = 0;
    int         rampUpIntervalMs    = 0;
    long long   devCharacterIdBase  = 0;   // 0 = 서버가 번호를 붙인다. 아니면 더미 i 가 기본 + i 로 입장(이름 행을 DB 에 심어 둔 시험용)
    int         whisperForSec       = 0;   // 입장 뒤 이 초 동안만 귓속말(0 = 끝없이) — 끝나기 전에 멈춰 길 위의 귓속말을 비우려고
    int         storageForSec       = 0;   // 입장 뒤 이 초 동안만 창고 요청(0 = 끝없이) — 귓속말과 같은 까닭
    int         discardForSec       = 0;   // 입장 뒤 이 초 동안만 버린다(0 = 끝없이) — 그 뒤엔 줍기만 해 땅을 비운다(땅의 것은 60초 뒤 사라진다)
    int         sortForSec          = 0;   // 입장 뒤 이 초 동안만 정리한다(0 = 끝없이) — 그 뒤엔 열린 거래를 취소하고 땅에 둔 것을 줍고 쉰다
    int         huntForSec          = 0;   // 입장 뒤 이 초 동안만 공격한다(0 = 끝없이) — 그 뒤엔 줍기만 해 땅을 비운다(땅의 것은 60초 뒤 사라져 개수가 샌다)
    int         portalForSec        = 0;   // 입장 뒤 이 초 동안만 새로 걷기 · 누르기를 한다(0 = 끝없이) — 걷던 것은 포털까지 가서 누르고 도착 자리에 선다
    int         blinkForSec         = 0;   // 입장 뒤 이 초 동안만 배후 이동을 쓴다(0 = 끝없이) — 끝나기 전에 멈춰 대조를 읽을 때 길 위에 하나도 없게
    int         enhanceForSec       = 0;   // 입장 뒤 이 초 동안만 새 요청을 보낸다(0 = 끝없이) — 그 뒤엔 기다리던 답만 받는다(대조를 읽을 때 길 위에 하나도 없게)
    int         friendForSec        = 0;   // 입장 뒤 이 초 동안만 친구 요청 · 다시 접속(0 = 끝없이) — 귓속말과 같은 까닭 · 멈춘 뒤 8초에 매니저가 끝 상태를 한 번 견준다
    int         duelForSec          = 0;   // 입장 뒤 이 초 동안만 결투 신청 · 일부러 끊기(0 = 끝없이) — 열린 결투는 바닥까지 마저 친다. 대조를 읽을 때 열린 결투 · 신청이 0 이 되게
    int         equipForSec         = 0;   // 입장 뒤 이 초 동안만 끼우기 · 빼기 요청(0 = 끝없이) — 그 뒤엔 기다리던 답만 받는다(대조를 읽을 때 길 위에 하나도 없게)

    // 실행 파일 경로 기준으로 MMOStressConfig.ini 로드
    bool Load()
    {
        wchar_t exePath[MAX_PATH];
        GetModuleFileNameW(NULL, exePath, MAX_PATH);

        std::wstring iniPath(exePath);
        size_t pos = iniPath.find_last_of(L"\\/");
        iniPath = iniPath.substr(0, pos + 1) + L"MMOStressConfig.ini";

        // 파일 존재 확인
        DWORD attr = GetFileAttributesW(iniPath.c_str());
        if (attr == INVALID_FILE_ATTRIBUTES)
        {
            wprintf(L"[Config] MMOStressConfig.ini not found. Using defaults.\n");
            PrintConfig();
            return false;
        }

        const wchar_t* path = iniPath.c_str();

        // [Connection]
        // 기본값도 멤버 현재값(구조체 기본값)에서 가져온다 — 정수 키와 동일하게
        // 기본값 정의처를 구조체 한 곳으로 단일화 (string이라 wide 변환 1단계 경유)
        wchar_t defIp[256];
        MultiByteToWideChar(CP_ACP, 0, serverIp.c_str(), -1, defIp, 256);
        wchar_t buf[256];
        GetPrivateProfileStringW(L"Connection", L"ServerIp", defIp, buf, 256, path);
        char mbBuf[256];
        WideCharToMultiByte(CP_ACP, 0, buf, -1, mbBuf, 256, nullptr, nullptr);
        serverIp = mbBuf;

        // 기본값(nDefault)은 멤버의 현재값(= 구조체 기본값)을 그대로 전달한다.
        // → 기본값 정의처를 구조체 한 곳으로 단일화: "파일 없음"과 "키 누락"이
        //   항상 동일한 값을 가지며, 양쪽 기본값이 어긋나는 일을 원천 차단한다.
        port                = GetPrivateProfileIntW(L"Connection", L"Port", port, path);
        clientCount         = GetPrivateProfileIntW(L"Connection", L"ClientCount", clientCount, path);
        clientsPerThread    = GetPrivateProfileIntW(L"Connection", L"ClientsPerThread", clientsPerThread, path);
        reconnectIntervalMs = GetPrivateProfileIntW(L"Connection", L"ReconnectIntervalMs", reconnectIntervalMs, path);
        connectTimeoutMs    = GetPrivateProfileIntW(L"Connection", L"ConnectTimeoutMs", connectTimeoutMs, path);

        // ClientCores: 물리코어 범위("6-9") → 논리코어 비트마스크 (HT 형제 자동 포함)
        // 서버와 코어가 겹치지 않게 잡아 한 PC 동시 측정 시 격리한다.
        wchar_t coresBuf[64];
        GetPrivateProfileStringW(L"Connection", L"ClientCores", L"", coresBuf, 64, path);
        affinityMask = ParsePhysicalCoreMask(coresBuf);

        // [Timing]
        loopDelayMs         = GetPrivateProfileIntW(L"Timing", L"LoopDelayMs", loopDelayMs, path);
        tickIntervalMs      = GetPrivateProfileIntW(L"Timing", L"TickIntervalMs", tickIntervalMs, path);

        // [Scenario]
        moveProbability         = GetPrivateProfileIntW(L"Scenario", L"MoveProbability", moveProbability, path);
        stopProbability         = GetPrivateProfileIntW(L"Scenario", L"StopProbability", stopProbability, path);
        chatProbability         = GetPrivateProfileIntW(L"Scenario", L"ChatProbability", chatProbability, path);
        zoneChangeProbability   = GetPrivateProfileIntW(L"Scenario", L"ZoneChangeProbability", zoneChangeProbability, path);
        heartbeatIntervalSec    = GetPrivateProfileIntW(L"Scenario", L"HeartbeatIntervalSec", heartbeatIntervalSec, path);
        targetMapId             = GetPrivateProfileIntW(L"Scenario", L"TargetMapId", targetMapId, path);
        huntMapId               = GetPrivateProfileIntW(L"Scenario", L"HuntMapId", huntMapId, path);
        whisperProbability      = GetPrivateProfileIntW(L"Scenario", L"WhisperProbability", whisperProbability, path);
        storageEveryN           = GetPrivateProfileIntW(L"Scenario", L"StorageEveryN", storageEveryN, path);
        storageProbability      = GetPrivateProfileIntW(L"Scenario", L"StorageProbability", storageProbability, path);
        discardEveryN           = GetPrivateProfileIntW(L"Scenario", L"DiscardEveryN", discardEveryN, path);
        discardProbability      = GetPrivateProfileIntW(L"Scenario", L"DiscardProbability", discardProbability, path);
        sortEveryN              = GetPrivateProfileIntW(L"Scenario", L"SortEveryN", sortEveryN, path);
        sortProbability         = GetPrivateProfileIntW(L"Scenario", L"SortProbability", sortProbability, path);
        huntEveryN              = GetPrivateProfileIntW(L"Scenario", L"HuntEveryN", huntEveryN, path);
        huntMonsterId           = GetPrivateProfileIntW(L"Scenario", L"HuntMonsterId", huntMonsterId, path);
        huntDropItemId          = GetPrivateProfileIntW(L"Scenario", L"HuntDropItemId", huntDropItemId, path);
        huntX0                  = GetPrivateProfileIntW(L"Scenario", L"HuntX0", huntX0, path);
        huntY0                  = GetPrivateProfileIntW(L"Scenario", L"HuntY0", huntY0, path);
        huntX1                  = GetPrivateProfileIntW(L"Scenario", L"HuntX1", huntX1, path);
        huntY1                  = GetPrivateProfileIntW(L"Scenario", L"HuntY1", huntY1, path);
        portalEveryN            = GetPrivateProfileIntW(L"Scenario", L"PortalEveryN", portalEveryN, path);
        portalProbability       = GetPrivateProfileIntW(L"Scenario", L"PortalProbability", portalProbability, path);
        portalGo                = GetPrivateProfileIntW(L"Scenario", L"PortalGo", portalGo, path);
        portalBack              = GetPrivateProfileIntW(L"Scenario", L"PortalBack", portalBack, path);
        blinkEveryN             = GetPrivateProfileIntW(L"Scenario", L"BlinkEveryN", blinkEveryN, path);
        blinkProbability        = GetPrivateProfileIntW(L"Scenario", L"BlinkProbability", blinkProbability, path);
        blinkSkillId            = GetPrivateProfileIntW(L"Scenario", L"BlinkSkillId", blinkSkillId, path);
        blinkCooldownMs         = GetPrivateProfileIntW(L"Scenario", L"BlinkCooldownMs", blinkCooldownMs, path);
        blinkRange              = GetPrivateProfileIntW(L"Scenario", L"BlinkRange", blinkRange, path);
        blinkLandGapX100        = GetPrivateProfileIntW(L"Scenario", L"BlinkLandGapX100", blinkLandGapX100, path);
        enhanceEveryN           = GetPrivateProfileIntW(L"Scenario", L"EnhanceEveryN", enhanceEveryN, path);
        enhanceProbability      = GetPrivateProfileIntW(L"Scenario", L"EnhanceProbability", enhanceProbability, path);
        friendEveryN            = GetPrivateProfileIntW(L"Scenario", L"FriendEveryN", friendEveryN, path);
        friendProbability       = GetPrivateProfileIntW(L"Scenario", L"FriendProbability", friendProbability, path);
        duelEveryN              = GetPrivateProfileIntW(L"Scenario", L"DuelEveryN", duelEveryN, path);
        duelProbability         = GetPrivateProfileIntW(L"Scenario", L"DuelProbability", duelProbability, path);
        equipEveryN             = GetPrivateProfileIntW(L"Scenario", L"EquipEveryN", equipEveryN, path);
        equipProbability        = GetPrivateProfileIntW(L"Scenario", L"EquipProbability", equipProbability, path);

        // [Monitor]
        monitorPort         = GetPrivateProfileIntW(L"Monitor", L"MonitorPort", monitorPort, path);

        // [Test]
        testDurationSec     = GetPrivateProfileIntW(L"Test", L"TestDurationSec", testDurationSec, path);
        rampUpIntervalMs    = GetPrivateProfileIntW(L"Test", L"RampUpIntervalMs", rampUpIntervalMs, path);
        // 2^31 이상이라 Int 읽기(UINT)로는 못 받는다 — 글자로 읽어 64비트로
        wchar_t baseBuf[32]{};
        GetPrivateProfileStringW(L"Test", L"DevCharacterIdBase", L"0", baseBuf, 32, path);
        devCharacterIdBase  = _wcstoi64(baseBuf, nullptr, 10);
        whisperForSec       = GetPrivateProfileIntW(L"Test", L"WhisperForSec", whisperForSec, path);
        storageForSec       = GetPrivateProfileIntW(L"Test", L"StorageForSec", storageForSec, path);
        discardForSec       = GetPrivateProfileIntW(L"Test", L"DiscardForSec", discardForSec, path);
        sortForSec          = GetPrivateProfileIntW(L"Test", L"SortForSec", sortForSec, path);
        huntForSec          = GetPrivateProfileIntW(L"Test", L"HuntForSec", huntForSec, path);
        portalForSec        = GetPrivateProfileIntW(L"Test", L"PortalForSec", portalForSec, path);
        blinkForSec         = GetPrivateProfileIntW(L"Test", L"BlinkForSec", blinkForSec, path);
        enhanceForSec       = GetPrivateProfileIntW(L"Test", L"EnhanceForSec", enhanceForSec, path);
        friendForSec        = GetPrivateProfileIntW(L"Test", L"FriendForSec", friendForSec, path);
        duelForSec          = GetPrivateProfileIntW(L"Test", L"DuelForSec", duelForSec, path);
        equipForSec         = GetPrivateProfileIntW(L"Test", L"EquipForSec", equipForSec, path);

        wprintf(L"[Config] Loaded from MMOStressConfig.ini\n");
        PrintConfig();
        return true;
    }

private:
    // "6-9" 또는 "3" 형태의 물리코어 범위 → 논리코어 비트마스크.
    // 가정: 물리코어 k = 논리코어 2k, 2k+1 (Intel HT 표준 매핑).
    // 빈 문자열·숫자 아님 → 0(미적용).
    static unsigned long long ParsePhysicalCoreMask(const wchar_t* s)
    {
        if (!s) return 0;
        wchar_t* end = nullptr;
        long first = wcstol(s, &end, 10);
        if (end == s) return 0;                          // 숫자로 시작 안 함
        long last = first;
        if (*end == L'-') last = wcstol(end + 1, &end, 10);
        if (first < 0 || last < first) return 0;
        if (last > 31) last = 31;                        // 64비트 마스크 상한 (물리코어 0~31)
        unsigned long long mask = 0;
        for (long k = first; k <= last; ++k)
            mask |= (0x3ull << (2 * k));                 // HT 형제 2논리코어
        return mask;
    }

    void PrintConfig() const
    {
        wprintf(L"  ── Connection ──\n");
        wprintf(L"  ServerIp          : %hs\n", serverIp.c_str());
        wprintf(L"  Port              : %d\n", port);
        wprintf(L"  ClientCount       : %d\n", clientCount);
        wprintf(L"  ClientsPerThread  : %d\n", clientsPerThread);
        wprintf(L"  ReconnectMs       : %d\n", reconnectIntervalMs);
        wprintf(L"  ConnectTimeoutMs  : %d\n", connectTimeoutMs);
        wprintf(L"  AffinityMask      : 0x%llX\n", affinityMask);
        wprintf(L"  ── Timing ──\n");
        wprintf(L"  LoopDelayMs       : %d\n", loopDelayMs);
        wprintf(L"  TickIntervalMs    : %d\n", tickIntervalMs);
        wprintf(L"  ── Scenario ──\n");
        wprintf(L"  MoveProbability   : %d\n", moveProbability);
        wprintf(L"  StopProbability   : %d\n", stopProbability);
        wprintf(L"  ChatProbability   : %d\n", chatProbability);
        wprintf(L"  ZoneChangeProbab  : %d\n", zoneChangeProbability);
        wprintf(L"  HeartbeatSec      : %d\n", heartbeatIntervalSec);
        wprintf(L"  TargetMapId       : %d\n", targetMapId);
        wprintf(L"  HuntMapId         : %d\n", huntMapId);
        wprintf(L"  WhisperProbab     : %d\n", whisperProbability);
        wprintf(L"  StorageEveryN     : %d\n", storageEveryN);
        wprintf(L"  StorageProbab     : %d\n", storageProbability);
        wprintf(L"  DiscardEveryN     : %d\n", discardEveryN);
        wprintf(L"  DiscardProbab     : %d\n", discardProbability);
        wprintf(L"  SortEveryN        : %d\n", sortEveryN);
        wprintf(L"  SortProbab        : %d\n", sortProbability);
        wprintf(L"  HuntEveryN        : %d\n", huntEveryN);
        wprintf(L"  HuntMonsterId     : %d\n", huntMonsterId);
        wprintf(L"  HuntDropItemId    : %d\n", huntDropItemId);
        wprintf(L"  HuntBox           : %d,%d - %d,%d\n", huntX0, huntY0, huntX1, huntY1);
        wprintf(L"  PortalEveryN      : %d\n", portalEveryN);
        wprintf(L"  PortalProbab      : %d\n", portalProbability);
        wprintf(L"  PortalGo          : %d\n", portalGo);
        wprintf(L"  PortalBack        : %d\n", portalBack);
        wprintf(L"  BlinkEveryN       : %d\n", blinkEveryN);
        wprintf(L"  BlinkProbab       : %d\n", blinkProbability);
        wprintf(L"  BlinkSkill        : %d (cooldown %d ms · range %d · land gap x100 %d)\n", blinkSkillId, blinkCooldownMs, blinkRange, blinkLandGapX100);
        wprintf(L"  EnhanceEveryN     : %d\n", enhanceEveryN);
        wprintf(L"  EnhanceProbab     : %d\n", enhanceProbability);
        wprintf(L"  FriendEveryN      : %d\n", friendEveryN);
        wprintf(L"  FriendProbab      : %d\n", friendProbability);
        wprintf(L"  DuelEveryN        : %d\n", duelEveryN);
        wprintf(L"  DuelProbab        : %d\n", duelProbability);
        wprintf(L"  EquipEveryN       : %d\n", equipEveryN);
        wprintf(L"  EquipProbab       : %d\n", equipProbability);
        wprintf(L"  ── Monitor ──\n");
        wprintf(L"  MonitorPort       : %d\n", monitorPort);
        wprintf(L"  ── Test ──\n");
        wprintf(L"  TestDurationSec   : %d\n", testDurationSec);
        wprintf(L"  RampUpIntervalMs  : %d\n", rampUpIntervalMs);
        wprintf(L"  DevCharacterIdBase: %lld\n", devCharacterIdBase);
        wprintf(L"  WhisperForSec     : %d\n", whisperForSec);
        wprintf(L"  StorageForSec     : %d\n", storageForSec);
        wprintf(L"  DiscardForSec     : %d\n", discardForSec);
        wprintf(L"  SortForSec        : %d\n", sortForSec);
        wprintf(L"  HuntForSec        : %d\n", huntForSec);
        wprintf(L"  PortalForSec      : %d\n", portalForSec);
        wprintf(L"  BlinkForSec       : %d\n", blinkForSec);
        wprintf(L"  EnhanceForSec     : %d\n", enhanceForSec);
        wprintf(L"  FriendForSec      : %d\n", friendForSec);
        wprintf(L"  DuelForSec        : %d\n", duelForSec);
        wprintf(L"  EquipForSec       : %d\n", equipForSec);
    }
};
