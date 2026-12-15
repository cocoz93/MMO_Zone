// 입력 처리와 이동 — 몰린 곳에서는 느려지고, 너무 몰리면 옆으로 돌아 걷기 시작한다(모든 개체의 시야가 움직임에 쓰인다)
#include <algorithm>

#include "game/game.h"

namespace game {

void handleInputs() {
    const int n = core::slotCount();
    for (int s = 0; s < n; ++s) {
        if (!core::alive(s)) continue;
        const int in = core::nextInput(s);
        if (in == 1) core::setMoving(s, !core::moving(s));
        else if (in >= 2) core::steer(s, in - 2);
    }
}

// S2 — 틱마다 · 개체마다 같은 열쇠를 설정 값 표에서 다시 찾는다(이웃마다 한 번 더)
PERF_NOINLINE void moveEntities(const State& st) {
    const int n = core::slotCount();
    for (int s = 0; s < n; ++s) {
        if (!core::alive(s)) continue;
        const int base = core::stat("motion.speed.base");
        const int maxPct = core::stat("motion.speed.max_pct");
        const int limit = core::stat("motion.crowd.limit");
        const int slowPct = core::stat("motion.crowd.slow_pct");
        int crowd = 0;
        const std::vector<Seen>& v = st.views[static_cast<size_t>(s)];
        for (size_t k = 0; k < v.size(); ++k) crowd += core::stat("motion.crowd.weight");
        if (crowd > limit) {
            core::steer(s, core::facing(s) + 2);
            if (!core::moving(s)) core::setMoving(s, true);
        }
        if (!core::moving(s)) continue;
        const int pct = std::max(20, maxPct - crowd * slowPct / 10);
        core::advance(s, std::max(1, base * pct / 100));
    }
}

}  // namespace game
