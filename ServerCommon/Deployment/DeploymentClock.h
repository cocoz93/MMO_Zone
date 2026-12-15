#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>

namespace Rollout
{
    // 각 서버는 같은 DB 시각을 기준으로 시작한다. OS 시각 변경은 유예에 반영하지 않는다.
    class DeploymentClock
    {
    public:
        bool Observe(int64_t databaseTime, int64_t monotonic)
        {
            if (databaseTime<=0 || monotonic<0) return false;
            const int64_t offset=databaseTime-monotonic;
            // 여러 묶음의 제어 스레드가 같은 시계를 관측한다. 보정 속도는 조회 횟수와 무관하다.
            std::lock_guard<std::mutex> lock(_calibration);
            const auto prior=_offset.load(std::memory_order_relaxed);
            if (prior==Uninitialized)
            {
                _offset.store(offset,std::memory_order_relaxed);
                _sampleAt=monotonic;
                return true;
            }
            if (offset>prior ? uint64_t(offset)-uint64_t(prior)>2000 : uint64_t(prior)-uint64_t(offset)>2000)
                return false;
            // 단조 시계의 장기 편차만 따라간다. 밀린 시간에 대한 일괄 보정은 하지 않는다.
            if (monotonic-_sampleAt>=5000)
            {
                _sampleAt=monotonic;
                if (offset!=prior)
                    _offset.store(prior+(offset>prior ? 1 : -1),std::memory_order_relaxed);
            }
            return true;
        }

        int64_t Read(int64_t monotonic) const
        {
            const auto offset=_offset.load(std::memory_order_relaxed);
            if (offset==Uninitialized) return 0;
            // 같은 밀리초에 하향 보정해도 이미 공개된 시간보다 뒤로 가지 않는다.
            const auto candidate=offset+monotonic;
            auto last=_last.load(std::memory_order_relaxed);
            while (candidate>last)
                if (_last.compare_exchange_weak(last,candidate,std::memory_order_relaxed)) return candidate;
            return last;
        }
    private:
        static constexpr int64_t Uninitialized=INT64_MIN;
        std::atomic<int64_t> _offset{Uninitialized};
        mutable std::atomic<int64_t> _last{0};
        std::mutex _calibration;
        int64_t _sampleAt=0;
    };
}
