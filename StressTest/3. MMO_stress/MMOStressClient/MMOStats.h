#pragma once
#include <atomic>
#include <cstdint>
#include <cstring>
#include <climits>

struct MMOStats
{
    // ── 접속 상태 ───────────────────────────────────────────────
    std::atomic<int>     connectedCount      {0};   // 현재 TCP 연결 수
    std::atomic<int>     readyCount           {0};   // S2C_CREATE_MY_PLAYER 수신 완료 수

    // ── 접속 누적 ───────────────────────────────────────────────
    std::atomic<int64_t> connectTotal         {0};   // 총 접속 성공 횟수 (OnConnected에서만 증가)
    std::atomic<int64_t> connectFail          {0};   // 접속 실패 횟수

    // ── 에러 ────────────────────────────────────────────────────
    std::atomic<int64_t> disconnectFromServer {0};   // 서버 측 연결 종료 횟수

    // ── PPS (누적 카운터, 1초 간격으로 차분 계산) ────────────────
    std::atomic<int64_t> sendPackets          {0};
    std::atomic<int64_t> recvPackets          {0};
    std::atomic<int64_t> sendBytes            {0};
    std::atomic<int64_t> recvBytes            {0};

    // ── 행동 카운터 (누적) ──────────────────────────────────────
    std::atomic<int64_t> moveStartSent        {0};
    std::atomic<int64_t> moveStopSent         {0};
    std::atomic<int64_t> heartbeatSent        {0};
    std::atomic<int64_t> chatSent             {0};
    std::atomic<int64_t> zoneChangeSent       {0};
    std::atomic<int64_t> zoneChangeFail       {0};
    std::atomic<int64_t> sendBufferFull       {0};   // 송신 버퍼 오버플로우 횟수
    std::atomic<int64_t> recvBufferOverflow  {0};   // 수신 링버퍼 오버플로우 횟수
    std::atomic<int64_t> sendError           {0};   // 송신 소켓 에러 횟수
    std::atomic<int64_t> packetParseFail     {0};   // 패킷 파싱 실패 횟수

    // ── 귓속말 (누적) — 더미 QA 가 존 · 월드 지표와 대조한다: 보냄 = 확인 + 실패 · 받음 = 존 배달 ──
    static constexpr int WHISPER_FAIL_SLOTS = 5;   // WhisperFail 1~4 · 0 칸은 안 쓴다
    std::atomic<int64_t> whisperSent          {0};
    std::atomic<int64_t> whisperEcho          {0};   // 보냄 확인(dir = SENT)
    std::atomic<int64_t> whisperRecv          {0};   // 받음(dir = RECEIVED)
    std::atomic<int64_t> whisperMisdelivered  {0};   // 받은 말 속 받는 번호가 내가 아님
    std::atomic<int64_t> whisperFail[WHISPER_FAIL_SLOTS] = {};

    // ── 창고 (누적) — 더미 QA 가 존 mmo_storage_* 와 대조한다: 보냄 = 성공 + 거절 · 맡긴/찾은 개수 · 사유별 거절 ──
    static constexpr int STORAGE_OPS        = 3;   // 열기 · 맡기기 · 찾기(DummyClient::StorageOp 순서)
    static constexpr int STORAGE_FAIL_SLOTS = 9;   // StorageFail 0~8(DummyClient.cpp 가 와이어 값과 맞는지 본다)
    std::atomic<int64_t> storageWorkers       {0};   // 창고꾼 수 — 매니저가 만들 때 더한다(게이지)
    std::atomic<int64_t> storageKeeperSeen    {0};   // 주모(NPC 2)의 액터 번호를 찾은 창고꾼 수(더미마다 한 번)
    std::atomic<int64_t> storageSent[STORAGE_OPS] = {};
    std::atomic<int64_t> storageOk[STORAGE_OPS]   = {};   // 열기 = 목록 · 맡기기 · 찾기 = 칸 패킷 두 장
    std::atomic<int64_t> storagePutItems      {0};   // 성공한 맡기기의 개수 합
    std::atomic<int64_t> storageTakenItems    {0};   // 성공한 찾기의 개수 합
    std::atomic<int64_t> storageRejected[STORAGE_FAIL_SLOTS] = {};
    std::atomic<int64_t> storageNoAnswer      {0};   // 5초 안에 답이 없었거나 답 전에 끊긴 요청
    std::atomic<int64_t> storageUnexpected    {0};   // 기대와 다른 답(사유 · 칸 · 옮겨진 개수 · 목록 내용) · 안 기다리는 답

    // ── 수신 오버플로 진단 ──────────────────────────────────────
    // 끊김 원인이 "서버가 한 번에 몰아 보냄"인지 "클라가 오래 안 읽음"인지 가른다.
    // 앞 3개는 recvBufferOverflow로 나누면 오버플로 사건만의 평균이 된다(같은 사건 집합이라 짝이 맞음).
    // 뒤 2개는 정상 수신까지 포함한 대조군 — 오버플로 때 값이 특별한지 보려면 비교 대상이 필요하다.
    std::atomic<int64_t> ovfGapMsSum         {0};   // 오버플로 시점의 "직전 수신 후 경과(ms)" 합
    std::atomic<int64_t> ovfBytesSum         {0};   // 오버플로 시점까지 이번 OnRecv가 커널에서 꺼낸 바이트 합
    std::atomic<int64_t> ovfRecvCalls        {0};   // 오버플로 시점까지의 recv 호출 횟수 합
    std::atomic<int64_t> recvGapMaxMs        {0};   // 전체 OnRecv의 "직전 수신 후 경과" 최댓값
    std::atomic<int64_t> recvChunkMaxBytes   {0};   // 전체 OnRecv 한 번이 꺼낸 총 바이트 최댓값

    // ── RTT (누적 통계) ─────────────────────────────────────────
    std::atomic<int64_t> rttSumMs             {0};
    std::atomic<int64_t> rttSamples           {0};
    std::atomic<int64_t> rttMaxMs             {0};
    std::atomic<int64_t> rttMinMs             {LLONG_MAX};

    // ── RTT 히스토그램 ──────────────────────────────────────────
    // 버킷 경계(ms): 1, 5, 10, 20, 50, 100, 200, 500, 1000, +Inf
    static constexpr int    RTT_BUCKET_COUNT = 10;
    static constexpr double RTT_BUCKET_BOUNDS[RTT_BUCKET_COUNT - 1] = {
        1.0, 5.0, 10.0, 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0
    };
    std::atomic<int64_t> rttBuckets[RTT_BUCKET_COUNT] = {};

    // ── 더미 루프 비용 (계측기 포화 진단) ───────────────────────
    // NetworkLoop 1바퀴 work 시간(Sleep 제외, ms). 서버 tick_duration의 더미판.
    // 부하 따라 치솟으면 select 단일스레드가 트래픽에 밀린다는 신호 = RTT 오염 출처.
    std::atomic<int64_t> loopSumMs            {0};
    std::atomic<int64_t> loopSamples          {0};
    std::atomic<int64_t> loopMaxMs            {0};

    // 버킷 경계(ms): 1, 2, 5, 10, 20, 50, 100, 200, 500, +Inf
    static constexpr int    LOOP_BUCKET_COUNT = 10;
    static constexpr double LOOP_BUCKET_BOUNDS[LOOP_BUCKET_COUNT - 1] = {
        1.0, 2.0, 5.0, 10.0, 20.0, 50.0, 100.0, 200.0, 500.0
    };
    std::atomic<int64_t> loopBuckets[LOOP_BUCKET_COUNT] = {};
};

// ── 스레드 로컬 통계 누적기 ─────────────────────────────────────
// DummyManager 스레드에서 루프마다 누적 후 MMOStats에 flush
struct StatsLocal
{
    // 게이지 델타 (양수/음수 모두 가능)
    int connectedDelta      = 0;
    int readyDelta          = 0;

    // 카운터 (누적)
    int64_t connectTotal         = 0;
    int64_t connectFail          = 0;
    int64_t disconnectFromServer = 0;
    int64_t sendPackets          = 0;
    int64_t recvPackets          = 0;
    int64_t sendBytes            = 0;
    int64_t recvBytes            = 0;
    int64_t moveStartSent        = 0;
    int64_t moveStopSent         = 0;
    int64_t heartbeatSent        = 0;
    int64_t chatSent             = 0;
    int64_t zoneChangeSent       = 0;
    int64_t zoneChangeFail       = 0;
    int64_t sendBufferFull       = 0;
    int64_t recvBufferOverflow  = 0;
    int64_t sendError           = 0;
    int64_t packetParseFail     = 0;

    // 귓속말
    int64_t whisperSent          = 0;
    int64_t whisperEcho          = 0;
    int64_t whisperRecv          = 0;
    int64_t whisperMisdelivered  = 0;
    int64_t whisperFail[MMOStats::WHISPER_FAIL_SLOTS] = {};

    // 창고
    int64_t storageKeeperSeen    = 0;
    int64_t storageSent[MMOStats::STORAGE_OPS] = {};
    int64_t storageOk[MMOStats::STORAGE_OPS]   = {};
    int64_t storagePutItems      = 0;
    int64_t storageTakenItems    = 0;
    int64_t storageRejected[MMOStats::STORAGE_FAIL_SLOTS] = {};
    int64_t storageNoAnswer      = 0;
    int64_t storageUnexpected    = 0;

    // 수신 오버플로 진단
    int64_t ovfGapMsSum         = 0;
    int64_t ovfBytesSum         = 0;
    int64_t ovfRecvCalls        = 0;
    int64_t recvGapMaxMs        = 0;
    int64_t recvChunkMaxBytes   = 0;

    // RTT
    int64_t rttSumMs    = 0;
    int64_t rttSamples  = 0;
    int64_t rttMaxMs    = 0;
    int64_t rttMinMs    = LLONG_MAX;
    int64_t rttBuckets[MMOStats::RTT_BUCKET_COUNT] = {};

    // 더미 루프 비용
    int64_t loopSumMs   = 0;
    int64_t loopSamples = 0;
    int64_t loopMaxMs   = 0;
    int64_t loopBuckets[MMOStats::LOOP_BUCKET_COUNT] = {};

    void RecordLoop(int64_t ms)
    {
        loopSumMs += ms;
        loopSamples += 1;
        if (ms > loopMaxMs) loopMaxMs = ms;

        double dMs = static_cast<double>(ms);
        for (int i = 0; i < MMOStats::LOOP_BUCKET_COUNT - 1; ++i)
        {
            if (dMs <= MMOStats::LOOP_BUCKET_BOUNDS[i])
            {
                loopBuckets[i] += 1;
                return;
            }
        }
        loopBuckets[MMOStats::LOOP_BUCKET_COUNT - 1] += 1;
    }

    // OnRecv 한 번이 끝날 때마다 호출 — 정상 종료·오버플로 모두 포함(대조군이 되려면 전량이어야 한다)
    void RecordRecvChunk(int64_t gapMs, int64_t bytes)
    {
        if (gapMs > recvGapMaxMs)      recvGapMaxMs = gapMs;
        if (bytes > recvChunkMaxBytes) recvChunkMaxBytes = bytes;
    }

    void RecordRtt(int64_t ms)
    {
        rttSumMs += ms;
        rttSamples += 1;
        if (ms > rttMaxMs) rttMaxMs = ms;
        if (ms < rttMinMs) rttMinMs = ms;

        double dMs = static_cast<double>(ms);
        for (int i = 0; i < MMOStats::RTT_BUCKET_COUNT - 1; ++i)
        {
            if (dMs <= MMOStats::RTT_BUCKET_BOUNDS[i])
            {
                rttBuckets[i] += 1;
                return;
            }
        }
        rttBuckets[MMOStats::RTT_BUCKET_COUNT - 1] += 1;
    }

    void Flush(MMOStats& g)
    {
        if (connectedDelta != 0)       g.connectedCount.fetch_add(connectedDelta, std::memory_order_relaxed);
        if (readyDelta != 0)           g.readyCount.fetch_add(readyDelta, std::memory_order_relaxed);
        if (connectTotal != 0)         g.connectTotal.fetch_add(connectTotal, std::memory_order_relaxed);
        if (connectFail != 0)          g.connectFail.fetch_add(connectFail, std::memory_order_relaxed);
        if (disconnectFromServer != 0) g.disconnectFromServer.fetch_add(disconnectFromServer, std::memory_order_relaxed);
        if (sendPackets != 0)          g.sendPackets.fetch_add(sendPackets, std::memory_order_relaxed);
        if (recvPackets != 0)          g.recvPackets.fetch_add(recvPackets, std::memory_order_relaxed);
        if (sendBytes != 0)            g.sendBytes.fetch_add(sendBytes, std::memory_order_relaxed);
        if (recvBytes != 0)            g.recvBytes.fetch_add(recvBytes, std::memory_order_relaxed);
        if (moveStartSent != 0)        g.moveStartSent.fetch_add(moveStartSent, std::memory_order_relaxed);
        if (moveStopSent != 0)         g.moveStopSent.fetch_add(moveStopSent, std::memory_order_relaxed);
        if (heartbeatSent != 0)        g.heartbeatSent.fetch_add(heartbeatSent, std::memory_order_relaxed);
        if (chatSent != 0)            g.chatSent.fetch_add(chatSent, std::memory_order_relaxed);
        if (zoneChangeSent != 0)       g.zoneChangeSent.fetch_add(zoneChangeSent, std::memory_order_relaxed);
        if (zoneChangeFail != 0)       g.zoneChangeFail.fetch_add(zoneChangeFail, std::memory_order_relaxed);
        if (sendBufferFull != 0)       g.sendBufferFull.fetch_add(sendBufferFull, std::memory_order_relaxed);
        if (recvBufferOverflow != 0)  g.recvBufferOverflow.fetch_add(recvBufferOverflow, std::memory_order_relaxed);
        if (sendError != 0)           g.sendError.fetch_add(sendError, std::memory_order_relaxed);
        if (packetParseFail != 0)     g.packetParseFail.fetch_add(packetParseFail, std::memory_order_relaxed);
        if (whisperSent != 0)         g.whisperSent.fetch_add(whisperSent, std::memory_order_relaxed);
        if (whisperEcho != 0)         g.whisperEcho.fetch_add(whisperEcho, std::memory_order_relaxed);
        if (whisperRecv != 0)         g.whisperRecv.fetch_add(whisperRecv, std::memory_order_relaxed);
        if (whisperMisdelivered != 0) g.whisperMisdelivered.fetch_add(whisperMisdelivered, std::memory_order_relaxed);
        for (int i = 0; i < MMOStats::WHISPER_FAIL_SLOTS; ++i)
            if (whisperFail[i] != 0)  g.whisperFail[i].fetch_add(whisperFail[i], std::memory_order_relaxed);
        if (storageKeeperSeen != 0)   g.storageKeeperSeen.fetch_add(storageKeeperSeen, std::memory_order_relaxed);
        for (int i = 0; i < MMOStats::STORAGE_OPS; ++i)
        {
            if (storageSent[i] != 0)  g.storageSent[i].fetch_add(storageSent[i], std::memory_order_relaxed);
            if (storageOk[i] != 0)    g.storageOk[i].fetch_add(storageOk[i], std::memory_order_relaxed);
        }
        if (storagePutItems != 0)     g.storagePutItems.fetch_add(storagePutItems, std::memory_order_relaxed);
        if (storageTakenItems != 0)   g.storageTakenItems.fetch_add(storageTakenItems, std::memory_order_relaxed);
        for (int i = 0; i < MMOStats::STORAGE_FAIL_SLOTS; ++i)
            if (storageRejected[i] != 0) g.storageRejected[i].fetch_add(storageRejected[i], std::memory_order_relaxed);
        if (storageNoAnswer != 0)     g.storageNoAnswer.fetch_add(storageNoAnswer, std::memory_order_relaxed);
        if (storageUnexpected != 0)   g.storageUnexpected.fetch_add(storageUnexpected, std::memory_order_relaxed);

        if (rttSumMs != 0)    g.rttSumMs.fetch_add(rttSumMs, std::memory_order_relaxed);
        if (rttSamples != 0)  g.rttSamples.fetch_add(rttSamples, std::memory_order_relaxed);

        // RTT max (CAS)
        if (rttMaxMs > 0)
        {
            int64_t cur = g.rttMaxMs.load(std::memory_order_relaxed);
            while (rttMaxMs > cur && !g.rttMaxMs.compare_exchange_weak(cur, rttMaxMs, std::memory_order_relaxed)) {}
        }
        // RTT min (CAS)
        if (rttMinMs < LLONG_MAX)
        {
            int64_t cur = g.rttMinMs.load(std::memory_order_relaxed);
            while (rttMinMs < cur && !g.rttMinMs.compare_exchange_weak(cur, rttMinMs, std::memory_order_relaxed)) {}
        }

        for (int i = 0; i < MMOStats::RTT_BUCKET_COUNT; ++i)
        {
            if (rttBuckets[i] != 0)
                g.rttBuckets[i].fetch_add(rttBuckets[i], std::memory_order_relaxed);
        }

        // 더미 루프 비용
        if (loopSumMs != 0)   g.loopSumMs.fetch_add(loopSumMs, std::memory_order_relaxed);
        if (loopSamples != 0) g.loopSamples.fetch_add(loopSamples, std::memory_order_relaxed);
        if (loopMaxMs > 0)
        {
            int64_t cur = g.loopMaxMs.load(std::memory_order_relaxed);
            while (loopMaxMs > cur && !g.loopMaxMs.compare_exchange_weak(cur, loopMaxMs, std::memory_order_relaxed)) {}
        }
        for (int i = 0; i < MMOStats::LOOP_BUCKET_COUNT; ++i)
        {
            if (loopBuckets[i] != 0)
                g.loopBuckets[i].fetch_add(loopBuckets[i], std::memory_order_relaxed);
        }

        // 수신 오버플로 진단
        if (ovfGapMsSum != 0)  g.ovfGapMsSum.fetch_add(ovfGapMsSum, std::memory_order_relaxed);
        if (ovfBytesSum != 0)  g.ovfBytesSum.fetch_add(ovfBytesSum, std::memory_order_relaxed);
        if (ovfRecvCalls != 0) g.ovfRecvCalls.fetch_add(ovfRecvCalls, std::memory_order_relaxed);
        if (recvGapMaxMs > 0)
        {
            int64_t cur = g.recvGapMaxMs.load(std::memory_order_relaxed);
            while (recvGapMaxMs > cur && !g.recvGapMaxMs.compare_exchange_weak(cur, recvGapMaxMs, std::memory_order_relaxed)) {}
        }
        if (recvChunkMaxBytes > 0)
        {
            int64_t cur = g.recvChunkMaxBytes.load(std::memory_order_relaxed);
            while (recvChunkMaxBytes > cur && !g.recvChunkMaxBytes.compare_exchange_weak(cur, recvChunkMaxBytes, std::memory_order_relaxed)) {}
        }

        Reset();
    }

    void Reset()
    {
        connectedDelta = 0;
        readyDelta = 0;
        connectTotal = 0;
        connectFail = 0;
        disconnectFromServer = 0;
        sendPackets = 0;
        recvPackets = 0;
        sendBytes = 0;
        recvBytes = 0;
        moveStartSent = 0;
        moveStopSent = 0;
        heartbeatSent = 0;
        chatSent = 0;
        zoneChangeSent = 0;
        zoneChangeFail = 0;
        sendBufferFull = 0;
        recvBufferOverflow = 0;
        sendError = 0;
        packetParseFail = 0;
        whisperSent = 0;
        whisperEcho = 0;
        whisperRecv = 0;
        whisperMisdelivered = 0;
        std::memset(whisperFail, 0, sizeof(whisperFail));
        storageKeeperSeen = 0;
        std::memset(storageSent, 0, sizeof(storageSent));
        std::memset(storageOk, 0, sizeof(storageOk));
        storagePutItems = 0;
        storageTakenItems = 0;
        std::memset(storageRejected, 0, sizeof(storageRejected));
        storageNoAnswer = 0;
        storageUnexpected = 0;
        rttSumMs = 0;
        rttSamples = 0;
        rttMaxMs = 0;
        rttMinMs = LLONG_MAX;
        std::memset(rttBuckets, 0, sizeof(rttBuckets));
        loopSumMs = 0;
        loopSamples = 0;
        loopMaxMs = 0;
        std::memset(loopBuckets, 0, sizeof(loopBuckets));
        ovfGapMsSum = 0;
        ovfBytesSum = 0;
        ovfRecvCalls = 0;
        recvGapMaxMs = 0;
        recvChunkMaxBytes = 0;
    }
};
