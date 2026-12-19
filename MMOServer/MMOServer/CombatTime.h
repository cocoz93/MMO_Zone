#pragma once

#include <cstdint>
#include "BuildConfig.h"

// 게임 스레드가 한 틱에 한 번 읽는다. 판정은 단조 시각으로 하고 DB 경계에서만 UTC로 바꾼다.
// 시간 단위는 모두 ms다. 두 시각은 같은 틱 시작점이라 저장이 늦어져도 대기 시간을 더하지 않는다.
struct CombatTime
{
    int64_t nowMs = 0;
    int64_t utcMs = 0;

    // 표가 정한 최초 지속 시간의 올림은 유지한다. 서버 간 이동 때는 다시 올리지 않는다.
    static constexpr int64_t DurationMs(uint64_t frames)
    {
        return static_cast<int64_t>(frames) * FRAME_INTERVAL_MS;
    }

    int64_t ToUtc(int64_t deadlineMs) const
    {
        return utcMs + (deadlineMs - nowMs);
    }

    // 0은 만료 또는 지속 시간 0이다. 잘못된 DB 값도 현재 표의 지속 시간을 넘지 못한다.
    int64_t Restore(int64_t deadlineUtcMs, uint64_t maxFrames) const
    {
        if (deadlineUtcMs <= utcMs || maxFrames == 0)
            return 0;
        const int64_t remaining = deadlineUtcMs - utcMs;
        const int64_t limit = DurationMs(maxFrames);
        return nowMs + (remaining < limit ? remaining : limit);
    }
};
