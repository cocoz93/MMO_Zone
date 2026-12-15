// 운영체제 손잡이 구현 — platform.h 의 주석 참고
#include "core/platform.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#include <intrin.h>
#include <cwchar>
#else
#include <ctime>
#include <cstdio>
#include <pthread.h>
#include <unistd.h>
#include <sys/syscall.h>
#endif

namespace core {
namespace platform {

#if defined(_WIN32)
CpuMark cpuNow() {
    CpuMark m;
    ULONG64 c = 0;
    QueryThreadCycleTime(GetCurrentThread(), &c);
    m.cycles = c;
    m.tsc = __rdtsc();
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    m.qpc = static_cast<std::uint64_t>(q.QuadPart);
    FILETIME cr, ex, k, u;
    if (GetThreadTimes(GetCurrentThread(), &cr, &ex, &k, &u))
        m.coarse100ns = ((static_cast<std::uint64_t>(k.dwHighDateTime) << 32) | k.dwLowDateTime) +
                        ((static_cast<std::uint64_t>(u.dwHighDateTime) << 32) | u.dwLowDateTime);
    return m;
}
// 스레드 사이클은 TSC 단위로 센다 — 같은 구간의 TSC 와 QPC 로 TSC 속도(ms 당)를 재서 나눈다
double cpuMsBetween(const CpuMark& a, const CpuMark& b) {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    const double ms = static_cast<double>(b.qpc - a.qpc) * 1000.0 / static_cast<double>(f.QuadPart);
    if (ms <= 0.0 || b.tsc <= a.tsc) return 0.0;
    const double tscPerMs = static_cast<double>(b.tsc - a.tsc) / ms;
    return static_cast<double>(b.cycles - a.cycles) / tscPerMs;
}
double cpuMsCoarseBetween(const CpuMark& a, const CpuMark& b) { return static_cast<double>(b.coarse100ns - a.coarse100ns) / 1e4; }
std::uint64_t privateBytes() {
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    pmc.cb = sizeof(pmc);
    if (!GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc))) return 0;
    return pmc.PrivateUsage;
}
// SetThreadDescription 은 윈도 10 1607 부터 — 없는 판에서도 뜨게 이름으로 찾는다
void nameThisThread(const char* name) {
    using Fn = HRESULT(WINAPI*)(HANDLE, PCWSTR);
    const HMODULE k = GetModuleHandleW(L"kernel32.dll");
    const Fn fn = k ? reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(k, "SetThreadDescription"))) : nullptr;
    if (!fn) return;
    wchar_t w[64] = {};
    for (int i = 0; i < 63 && name[i]; ++i) w[i] = static_cast<wchar_t>(name[i]);
    fn(GetCurrentThread(), w);
}
unsigned long threadId() { return GetCurrentThreadId(); }
unsigned long processId() { return GetCurrentProcessId(); }
#else
static std::uint64_t threadNs() {
    timespec ts{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return static_cast<std::uint64_t>(ts.tv_sec) * 1000000000ull + static_cast<std::uint64_t>(ts.tv_nsec);
}
CpuMark cpuNow() {
    CpuMark m;
    m.cycles = threadNs();
    m.coarse100ns = m.cycles / 100;
    return m;
}
double cpuMsBetween(const CpuMark& a, const CpuMark& b) { return static_cast<double>(b.cycles - a.cycles) / 1e6; }
double cpuMsCoarseBetween(const CpuMark& a, const CpuMark& b) { return static_cast<double>(b.coarse100ns - a.coarse100ns) / 1e4; }
std::uint64_t privateBytes() {
    std::FILE* f = std::fopen("/proc/self/statm", "r");
    if (!f) return 0;
    unsigned long long size = 0, resident = 0;
    const int got = std::fscanf(f, "%llu %llu", &size, &resident);
    std::fclose(f);
    return got == 2 ? resident * static_cast<std::uint64_t>(sysconf(_SC_PAGESIZE)) : 0;
}
void nameThisThread(const char* name) { pthread_setname_np(pthread_self(), name); }
unsigned long threadId() { return static_cast<unsigned long>(syscall(SYS_gettid)); }
unsigned long processId() { return static_cast<unsigned long>(getpid()); }
#endif

}  // namespace platform
}  // namespace core
