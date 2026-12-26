// 운영체제 손잡이 — 스레드 CPU 시간 · 개인 메모리 · 스레드 이름. 윈도(MSVC · 측정 · 표본)와 리눅스(g++ · TSAN) 양쪽에서 같은 소스가 빌드되게 여기만 갈라 둔다
#pragma once
#include <cstdint>

namespace core {
namespace platform {

// 이 스레드가 쓴 CPU 시간 — 정밀(윈도: 스레드 사이클 ÷ TSC 속도) · 거친 값(윈도: GetThreadTimes — 클럭 틱 단위로만 오른다)
//   둘을 같이 보고에 내서 정밀 값이 엉뚱하면 드러나게 한다(계측을 먼저 의심)
struct CpuMark { std::uint64_t cycles = 0, tsc = 0, qpc = 0, coarse100ns = 0; };
CpuMark cpuNow();
double  cpuMsBetween(const CpuMark& a, const CpuMark& b);         // 정밀
double  cpuMsCoarseBetween(const CpuMark& a, const CpuMark& b);   // 거친 값
std::uint64_t privateBytes();   // 프로세스 개인 메모리(못 읽으면 0 — 보고에서 live_bytes 와 같이 본다)
void    nameThisThread(const char* name);
unsigned long threadId();
unsigned long processId();

}  // namespace platform
}  // namespace core
