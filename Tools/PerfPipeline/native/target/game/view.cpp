// 시야 계산 — 반지름 안이고 바라보는 쪽 200° 안에 있는 개체. 결과는 번호 순으로 정렬해 둔다(알림 줄의 순서가 이것을 따른다)
#include <algorithm>
#include <cmath>

#include "game/game.h"

namespace game {
namespace {
// 바라보는 쪽 0~7 의 단위 벡터
const double kFx[8] = {1.0, 0.7071067811865476, 0.0, -0.7071067811865476, -1.0, -0.7071067811865476, 0.0, 0.7071067811865476};
const double kFy[8] = {0.0, 0.7071067811865476, 1.0, 0.7071067811865476, 0.0, -0.7071067811865476, -1.0, -0.7071067811865476};
const double kConeCos = -0.17364817766693033;   // cos 100° — 반각 100° = 시야 200°
}  // namespace

// S1 — 개체마다 개체 전부를 훑는 이중 고리
PERF_NOINLINE void computeViews(State& st) {
    const int n = core::slotCount();
    const double r = core::viewRadius();
    for (int i = 0; i < n; ++i) {
        std::vector<Seen>& v = st.views[static_cast<size_t>(i)];
        v.clear();
        int xi = 0, yi = 0;
        if (!core::posOf(i, xi, yi)) continue;
        const int f = core::facing(i);
        for (int j = 0; j < n; ++j) {
            int xj = 0, yj = 0;
            if (j == i || !core::posOf(j, xj, yj)) continue;
            const double dx = static_cast<double>(xj - xi), dy = static_cast<double>(yj - yi);
            const double d = std::sqrt(dx * dx + dy * dy);
            if (d > r) continue;
            if (d > 0.0 && dx * kFx[f] + dy * kFy[f] < kConeCos * d) continue;
            v.push_back({core::idOf(j), j});
        }
        std::sort(v.begin(), v.end(), [](const Seen& a, const Seen& b) { return a.id < b.id; });
    }
}

}  // namespace game
