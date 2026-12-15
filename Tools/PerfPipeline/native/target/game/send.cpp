// 송신 스레드 — 큐에서 꺼내 출력 파일에 쓴다(쓰기 · 세기는 core). 밀린 줄 수를 보고에 남긴다
#include <atomic>
#include <string>

#include "game/game.h"

namespace game {
namespace {
// 넣은 줄 수 — 게임 스레드가 올리고 송신 스레드가 읽는다. 출력에 안 쓰이는 집계 값(밀린 줄 최댓값 보고에만)
std::atomic<std::uint64_t> g_enqueued{0};
}  // namespace

void noteEnqueued(std::uint64_t n) { g_enqueued += n; }

void sendLoop() {
    core::nameThisThread("perf-send");
    std::string chunk;
    std::uint64_t written = 0;
    while (core::popChunk(chunk)) {
        written += core::writeOut(chunk);
        const std::uint64_t enqueued = g_enqueued;
        core::noteBacklog(enqueued, written);
    }
}

}  // namespace game
