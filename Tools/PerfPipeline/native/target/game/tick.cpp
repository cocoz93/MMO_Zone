// 틱 고리 — 입력 → 이동 → 시야 → 묶음 준비 → 알림 → 송신 큐. 구간마다 core 에 알리기만 한다(세는 것은 core)
#include <thread>

#include "game/game.h"

namespace game {

void run() {
    State st;
    const int slots = core::slotCount(), clients = core::clientCount();
    st.views.resize(static_cast<size_t>(slots));
    st.oldViews.resize(static_cast<size_t>(clients));
    st.batches.assign(static_cast<size_t>(clients), nullptr);
    st.inNew.assign(static_cast<size_t>(slots), 0);
    st.inOld.assign(static_cast<size_t>(slots), 0);

    std::thread sender(sendLoop);
    for (int t = 0; core::tickBegin(t); ++t) {
        core::phaseBegin(core::kInput);  handleInputs();            core::phaseEnd();
        core::phaseBegin(core::kMove);   moveEntities(st);          core::phaseEnd();
        core::phaseBegin(core::kView);   computeViews(st);          core::phaseEnd();
        core::phaseBegin(core::kBatch);  prepareBatches(st);        core::phaseEnd();
        core::phaseBegin(core::kNotify); buildNotifications(st, t); core::phaseEnd();
        core::phaseBegin(core::kSubmit); submitBatches(st);         core::phaseEnd();
        core::tickEnd(t);
    }
    core::closeQueue();
    sender.join();
}

}  // namespace game
