// 확인용 프로그램(플랜 4.7) — 일부러 경합을 심었다. TSAN 이 여기서 「WARNING: ThreadSanitizer: data race」 를 내야
//   본 검사의 「경고 0건」을 믿는다. 경고가 안 나오면 검사가 꺼진 것(빌드 인자 · 실행 환경)이라 관문은 통과도 막힘도 아닌 「미검증」
//   두 스레드가 잠금 없이 같은 정수를 올린다 — 두 쓰기 사이에 앞뒤 관계가 없어 실제로 겹치지 않아도 TSAN 이 잡는다
#include <cstdio>
#include <thread>

namespace {
int g_shared = 0;   // 일부러 보통 정수 — 두 스레드가 잠금 없이 쓴다
void bump() {
    for (int i = 0; i < 100000; ++i) ++g_shared;
}
}  // namespace

int main() {
    std::thread a(bump), b(bump);
    a.join();
    b.join();
    std::printf("race_check %d\n", g_shared);
    return 0;
}
