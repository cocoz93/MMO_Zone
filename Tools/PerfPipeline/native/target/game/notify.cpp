// 알림 — 클라마다 이번 틱 시야를 지난 틱과 견줘 들어옴(E) · 나감(L) · 사라짐(X) · 상태(S) 줄을 만든다
//   줄 순서: 클라는 칸 순서, 한 클라 안에서는 X → E(이번 시야 순) → L(지난 시야 순) → S
#include <cstddef>

#include "game/game.h"

namespace game {
namespace {
const std::size_t kBatchBytes = 32u << 10;   // 클라 하나의 한 틱 알림 묶음

// 나간 개체 정리 — 이번 틱에 세계에서 사라진 개체를 지난 시야에서 빼고 「사라짐」을 알린다. churn 장면에서만 탄다
void dropDeparted(State& st, int tick) {
    const int clients = core::clientCount(), nd = core::departedCount();
    for (int k = 0; k < clients; ++k) {
        std::vector<Seen>& old = st.oldViews[static_cast<size_t>(k)];
        const int me = core::idOf(k);
        for (int i = 0; i < nd; ++i) {
            const int d = core::departed(i);
            for (size_t p = 0; p < old.size(); ++p) {
                if (old[p].slot != d) continue;
                core::line(st.batches[static_cast<size_t>(k)], tick, me, 'X', 1, old[p].id);
                old.erase(old.begin() + static_cast<std::ptrdiff_t>(p));
                break;
            }
        }
    }
}
}  // namespace

// S3 — 틱마다 클라마다 묶음을 새로 할당한다
PERF_NOINLINE void prepareBatches(State& st) {
    const int clients = core::clientCount();
    for (int k = 0; k < clients; ++k) st.batches[static_cast<size_t>(k)] = core::allocBatch(kBatchBytes);
}

void buildNotifications(State& st, int tick) {
    if (core::departedCount() > 0) dropDeparted(st, tick);
    const int clients = core::clientCount();
    for (int k = 0; k < clients; ++k) {
        core::Batch* b = st.batches[static_cast<size_t>(k)];
        const int me = core::idOf(k);
        const std::vector<Seen>& now = st.views[static_cast<size_t>(k)];
        std::vector<Seen>& old = st.oldViews[static_cast<size_t>(k)];
        const unsigned g = ++st.gen;
        for (const Seen& s : now) st.inNew[static_cast<size_t>(s.slot)] = g;
        for (const Seen& s : old) st.inOld[static_cast<size_t>(s.slot)] = g;
        for (const Seen& s : now) {
            if (st.inOld[static_cast<size_t>(s.slot)] == g) continue;
            int x = 0, y = 0;
            core::posOf(s.slot, x, y);
            core::line(b, tick, me, 'E', 4, s.id, x, y, core::exactDist(k, s.slot));
        }
        for (const Seen& s : old)
            if (st.inNew[static_cast<size_t>(s.slot)] != g) core::line(b, tick, me, 'L', 1, s.id);
        int x = 0, y = 0;
        core::posOf(k, x, y);
        core::line(b, tick, me, 'S', 3, static_cast<int>(now.size()), x, y);
        old = now;
    }
}

void submitBatches(State& st) {
    for (core::Batch*& b : st.batches) {
        core::submit(b);
        noteEnqueued(core::batchLines(b));
        core::freeBatch(b);
        b = nullptr;
    }
}

}  // namespace game
