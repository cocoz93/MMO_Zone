// perf_sampler — 관리자 권한 없이 도는 사용자 모드 표본 수집기(플랜 7절 조각 3)
//   녹스 tools/sampler/sampler.cpp(스택 걷기 · 부른 쪽 · 줄)와 _out/opt/sampler/nox_sampler.cpp(일한/기다린 표본 가르기 ·
//   기호 미리 올리기)를 옮겨 합쳤다. 정해진 간격마다 대상 프로세스의 스레드를 하나씩 멈추고 RIP 와 스택을 읽은 뒤 다시 돌린다
//   - 지난번 본 뒤로 스레드 사이클(QueryThreadCycleTime)이 안 늘었으면 「기다린 표본」으로 세고 멈추지도 걷지도 않는다
//     단 kSelfCycles 아래로 는 것도 안 는 것으로 본다 — 자는 스레드를 한 번 멈췄다 풀면 그 처리(커널 APC)에 사이클이 들어
//     다음 번에도 「돌았음」으로 보이고, 그래서 또 멈추는 고리가 생긴다(12-15 이 PC 에서 잰 그 자국 = 중앙값 약 17,000 사이클)
//   - 늘었어도 멈춘 자리가 커널 대기 입구(ntdll 의 Nt…Wait… · NtDelayExecution 등)면 「대기 호출 안」으로 따로 센다
//     — 간격의 앞부분만 돌고 잠든 스레드다. 이 둘을 뺀 것이 「일한 표본」이고 순위는 일한 표본으로만 낸다
//   - 기호는 표본을 뜨기 전에 다 올린다(지연 올리기 없음) — 멈춘 사이에 pdb 를 기다리면 멈춘 시간이 길어진다
//   사용: perf_sampler <pid> <seconds> <out.json> [intervalMs=1] [top=40]
//   끝 코드: 0 정상 · 2 사용법 · 3 OpenProcess 실패(권한 — 관리자 없이 못 붙음) · 4 스레드를 못 엶 · 5 SymInitialize 실패 · 6 출력 못 씀
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include <timeapi.h>
#include <dbghelp.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

constexpr int kMaxFrames = 64;
// 멈췄다 푼 자국으로 볼 사이클 — 잰 자국(송신 스레드, 12-15: 하위 5% 11,008 · 중앙 17,280 · 상위 25% 18,236)의 두 배 남짓.
//   약 3GHz 에서 13µs 라 1ms 간격의 1% 남짓 — 이만큼만 돈 스레드를 기다림으로 세어도 일한 표본 순위는 안 바뀐다
constexpr ULONG64 kSelfCycles = 40000;

struct Thread {
    DWORD tid = 0;
    HANDLE h = nullptr;
    ULONG64 lastCycles = 0;
    std::string name;
    std::uint64_t looks = 0, worked = 0, idle = 0, inWait = 0, fail = 0, walkFail = 0;
};

struct Sample {
    DWORD tid;
    std::uint32_t first, count;   // frames[first .. first+count) — 0 번이 RIP, 나머지는 돌아갈 주소
};

struct Sym {
    std::string func, module, file;
    int line = 0;
    bool wait = false;   // 커널 대기 입구
};

std::string baseName(const std::string& p) {
    const size_t s = p.find_last_of("\\/");
    return s == std::string::npos ? p : p.substr(s + 1);
}

std::string json(const std::string& s) {
    std::string o = "\"";
    for (const unsigned char c : s) {
        if (c == '"' || c == '\\') { o.push_back('\\'); o.push_back(static_cast<char>(c)); }
        else if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o.push_back(static_cast<char>(c));
    }
    return o + "\"";
}

std::string narrow(const wchar_t* w) {
    if (!w || !*w) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n > 0 ? n - 1 : 0), '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    return s;
}

// 스레드 이름(SetThreadDescription 으로 붙인 것) — 윈도 10 1607 부터라 이름으로 찾는다
std::string threadName(HANDLE h) {
    using Fn = HRESULT(WINAPI*)(HANDLE, PWSTR*);
    static const Fn fn = [] {
        const HMODULE k = GetModuleHandleW(L"kernel32.dll");
        return k ? reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(k, "GetThreadDescription"))) : nullptr;
    }();
    if (!fn) return {};
    PWSTR w = nullptr;
    if (FAILED(fn(h, &w)) || !w) return {};
    std::string s = narrow(w);
    LocalFree(w);
    return s;
}

// 커널 대기 입구 — 사용자 모드 문맥이 이 함수의 syscall 자리에 멈춰 있으면 그 스레드는 커널에서 기다리는 중이다
bool isWaitStub(const std::string& module, const std::string& name) {
    std::string m = module;
    std::transform(m.begin(), m.end(), m.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (m != "ntdll" && m != "win32u") return false;
    if (name.size() < 3 || !(name.compare(0, 2, "Nt") == 0 || name.compare(0, 2, "Zw") == 0)) return false;
    return name.find("Wait") != std::string::npos || name.find("DelayExecution") != std::string::npos ||
           name.find("RemoveIoCompletion") != std::string::npos || name.find("ReplyWaitReceivePort") != std::string::npos ||
           name.find("AlertThreadByThreadId") != std::string::npos;
}

Sym resolve(HANDLE hp, DWORD64 a) {
    Sym r;
    alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 1024] = {};
    auto* si = reinterpret_cast<SYMBOL_INFO*>(buf);
    si->SizeOfStruct = sizeof(SYMBOL_INFO);
    si->MaxNameLen = 1024;
    IMAGEHLP_MODULE64 mi{};
    mi.SizeOfStruct = sizeof(mi);
    const bool haveMod = SymGetModuleInfo64(hp, a, &mi) != FALSE;
    r.module = haveMod ? mi.ModuleName : "?";
    DWORD64 disp = 0;
    std::string bare;
    if (SymFromAddr(hp, a, &disp, si)) {
        bare = si->Name;
        r.func = r.module + "!" + bare;
    } else {
        char t[96];
        std::snprintf(t, sizeof t, "%s+0x%llx", r.module.c_str(), static_cast<unsigned long long>(haveMod ? a - mi.BaseOfImage : a));
        r.func = t;
    }
    r.wait = isWaitStub(r.module, bare);
    IMAGEHLP_LINE64 ln{};
    ln.SizeOfStruct = sizeof(ln);
    DWORD ld = 0;
    if (SymGetLineFromAddr64(hp, a, &ld, &ln)) {
        r.file = ln.FileName;
        r.line = static_cast<int>(ln.LineNumber);
    }
    return r;
}

// 스레드 목록 새로 고침 — 표본 도중에 생긴 스레드도 잡는다(붙는 순간 아직 게임 스레드가 없을 수 있다)
void refreshThreads(DWORD pid, std::vector<Thread>& ths, std::set<DWORD>& known) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    THREADENTRY32 te{};
    te.dwSize = sizeof(te);
    if (Thread32First(snap, &te)) {
        do {
            if (te.th32OwnerProcessID != pid || known.count(te.th32ThreadID)) continue;
            known.insert(te.th32ThreadID);
            HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, te.th32ThreadID);
            if (!h) continue;
            Thread t;
            t.tid = te.th32ThreadID;
            t.h = h;
            QueryThreadCycleTime(h, &t.lastCycles);
            t.name = threadName(h);
            ths.push_back(t);
        } while (Thread32Next(snap, &te));
    }
    CloseHandle(snap);
}

double secondsSince(const LARGE_INTEGER& t0, const LARGE_INTEGER& f) {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return static_cast<double>(t.QuadPart - t0.QuadPart) / static_cast<double>(f.QuadPart);
}

using Counts = std::map<std::string, std::uint64_t>;

std::vector<std::pair<std::string, std::uint64_t>> ranked(const Counts& m, size_t top) {
    std::vector<std::pair<std::string, std::uint64_t>> v(m.begin(), m.end());
    std::stable_sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    if (v.size() > top) v.resize(top);
    return v;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "usage: perf_sampler <pid> <seconds> <out.json> [intervalMs=1] [top=40]\n");
        return 2;
    }
    const DWORD pid = static_cast<DWORD>(std::strtoul(argv[1], nullptr, 10));
    const double seconds = std::atof(argv[2]);
    const char* outPath = argv[3];
    const int intervalMs = argc > 4 ? std::max(0, std::atoi(argv[4])) : 1;
    const size_t top = argc > 5 ? static_cast<size_t>(std::max(1, std::atoi(argv[5]))) : 40;
    if (!pid || seconds <= 0) { std::fprintf(stderr, "perf_sampler: bad pid or seconds\n"); return 2; }
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);   // 멈춘 사이를 짧게

    HANDLE hp = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    if (!hp) { std::fprintf(stderr, "perf_sampler: OpenProcess %lu failed %lu\n", pid, GetLastError()); return 3; }

    std::vector<Thread> ths;
    std::set<DWORD> known;
    refreshThreads(pid, ths, known);
    if (ths.empty()) { std::fprintf(stderr, "perf_sampler: no threads opened for pid %lu (error %lu)\n", pid, GetLastError()); return 4; }

    // 기호 먼저 — 실행 파일 폴더(pdb 가 옆에 있다)를 기호 경로로
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_LOAD_LINES | SYMOPT_FAIL_CRITICAL_ERRORS);
    char img[MAX_PATH * 2] = {};
    DWORD il = static_cast<DWORD>(sizeof(img));
    std::string image, dir;
    if (QueryFullProcessImageNameA(hp, 0, img, &il)) {
        image = img;
        const size_t cut = image.find_last_of('\\');
        dir = cut == std::string::npos ? std::string() : image.substr(0, cut);
    }
    LARGE_INTEGER f, t0;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t0);
    if (!SymInitialize(hp, dir.empty() ? nullptr : dir.c_str(), TRUE)) {
        std::fprintf(stderr, "perf_sampler: SymInitialize failed %lu\n", GetLastError());
        return 5;
    }
    const double symSec = secondsSince(t0, f);

    std::vector<DWORD64> frames;
    std::vector<Sample> samples;
    frames.reserve(static_cast<size_t>(seconds * 1000.0) * 24 + 4096);
    samples.reserve(static_cast<size_t>(seconds * 1000.0) * 2 + 1024);
    double walkSec = 0, lastRefresh = 0;
    std::uint64_t loops = 0;
    timeBeginPeriod(1);
    QueryPerformanceCounter(&t0);
    for (;;) {
        const double now = secondsSince(t0, f);
        if (now >= seconds) break;
        if (now - lastRefresh >= 0.25) {   // 새 스레드 · 새 모듈
            refreshThreads(pid, ths, known);
            SymRefreshModuleList(hp);
            lastRefresh = now;
        }
        for (Thread& th : ths) {
            ++th.looks;
            ULONG64 c = 0;
            if (!QueryThreadCycleTime(th.h, &c)) { ++th.fail; continue; }
            const bool ran = c - th.lastCycles > kSelfCycles;
            th.lastCycles = c;
            if (!ran) { ++th.idle; continue; }   // 간격 내내 기다림 — CPU 위에 없었다
            if (SuspendThread(th.h) == static_cast<DWORD>(-1)) { ++th.fail; continue; }
            alignas(16) CONTEXT ctx{};
            ctx.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
            if (GetThreadContext(th.h, &ctx)) {
                LARGE_INTEGER w0, w1;
                QueryPerformanceCounter(&w0);
                Sample s{th.tid, static_cast<std::uint32_t>(frames.size()), 0};
                frames.push_back(ctx.Rip);
                STACKFRAME64 sf{};
                sf.AddrPC.Offset = ctx.Rip;
                sf.AddrPC.Mode = AddrModeFlat;
                sf.AddrFrame.Offset = ctx.Rbp;
                sf.AddrFrame.Mode = AddrModeFlat;
                sf.AddrStack.Offset = ctx.Rsp;
                sf.AddrStack.Mode = AddrModeFlat;
                alignas(16) CONTEXT wc = ctx;   // StackWalk64 는 넘긴 문맥을 바꾼다
                int n = 0;
                while (n < kMaxFrames &&
                       StackWalk64(IMAGE_FILE_MACHINE_AMD64, hp, th.h, &sf, &wc, nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr)) {
                    if (sf.AddrPC.Offset == 0) break;
                    if (n > 0 || sf.AddrPC.Offset != ctx.Rip) frames.push_back(sf.AddrPC.Offset);
                    ++n;
                }
                s.count = static_cast<std::uint32_t>(frames.size() - s.first);
                if (s.count < 2) ++th.walkFail;
                samples.push_back(s);
                QueryPerformanceCounter(&w1);
                walkSec += static_cast<double>(w1.QuadPart - w0.QuadPart) / static_cast<double>(f.QuadPart);
            } else {
                ++th.fail;
            }
            ResumeThread(th.h);
        }
        ++loops;
        Sleep(static_cast<DWORD>(intervalMs));
    }
    timeEndPeriod(1);
    const double elapsed = secondsSince(t0, f);
    SymRefreshModuleList(hp);

    // 기호 풀기 — 0 번 틀은 RIP 그대로, 나머지는 돌아갈 주소 − 1(= 부른 자리)
    std::unordered_map<DWORD64, Sym> cache;
    auto at = [&](const Sample& s, std::uint32_t i) -> const Sym& {
        const DWORD64 a = i == 0 ? frames[s.first] : frames[s.first + i] - 1;
        auto it = cache.find(a);
        if (it == cache.end()) it = cache.emplace(a, resolve(hp, a)).first;
        return it->second;
    };
    for (const Sample& s : samples) {
        Thread* th = nullptr;
        for (Thread& t : ths) if (t.tid == s.tid) th = &t;
        if (!th) continue;
        if (at(s, 0).wait) ++th->inWait; else ++th->worked;
    }

    FILE* o = nullptr;
    if (fopen_s(&o, outPath, "wb") != 0 || !o) { std::fprintf(stderr, "perf_sampler: cannot write %s\n", outPath); return 6; }
    std::fprintf(o, "{\n  \"tool\": \"perf_sampler\",\n  \"pid\": %lu,\n  \"image\": %s,\n  \"seconds\": %.3f,\n  \"interval_ms\": %d,\n  \"loops\": %llu,\n",
                 pid, json(image).c_str(), elapsed, intervalMs, static_cast<unsigned long long>(loops));
    std::fprintf(o, "  \"symbols_sec\": %.3f,\n  \"walk_sec\": %.3f,\n  \"distinct_addresses\": %zu,\n  \"threads\": [\n", symSec, walkSec, cache.size());
    std::vector<Thread*> order;
    for (Thread& th : ths) order.push_back(&th);
    std::stable_sort(order.begin(), order.end(), [](const Thread* a, const Thread* b) { return a->worked > b->worked; });
    for (size_t k = 0; k < order.size(); ++k) {
        const Thread* th = order[k];
        Counts self, selfLine, incl, callers, folded;
        std::map<std::string, Counts> lineOf, callerOf;
        std::map<std::string, std::string> fileOf;
        for (const Sample& s : samples) {
            if (s.tid != th->tid || at(s, 0).wait) continue;
            const Sym& leaf = at(s, 0);
            ++self[leaf.func];
            const std::string leafLine = leaf.file.empty() ? "?" : baseName(leaf.file) + ":" + std::to_string(leaf.line);
            ++selfLine[leafLine + "\t" + leaf.func];
            ++lineOf[leaf.func][leafLine];
            if (!leaf.file.empty()) fileOf[leaf.func] = leaf.file;
            if (s.count > 1) {
                const Sym& c = at(s, 1);
                const std::string cl = c.func + "\t" + (c.file.empty() ? "?" : baseName(c.file) + ":" + std::to_string(c.line));
                ++callerOf[leaf.func][cl];
            }
            std::set<std::string> seen;
            std::string fold;
            for (std::uint32_t i = 0; i < s.count; ++i) {
                const Sym& y = at(s, i);
                if (seen.insert(y.func).second) ++incl[y.func];
                const std::string fr = y.func + (y.file.empty() ? "" : "@" + baseName(y.file) + ":" + std::to_string(y.line));
                fold = i == 0 ? fr : fr + ";" + fold;   // 바깥 → 안쪽(접은 스택 관례)
            }
            ++folded[fold];
        }
        const double w = th->worked ? static_cast<double>(th->worked) : 1.0;
        std::fprintf(o, "    {\"tid\": %lu, \"name\": %s, \"looks\": %llu, \"worked\": %llu, \"waited\": %llu, \"waited_idle\": %llu, \"waited_in_call\": %llu, \"failed\": %llu, \"walk_failed\": %llu,\n",
                     th->tid, json(th->name).c_str(), static_cast<unsigned long long>(th->looks), static_cast<unsigned long long>(th->worked),
                     static_cast<unsigned long long>(th->idle + th->inWait), static_cast<unsigned long long>(th->idle), static_cast<unsigned long long>(th->inWait),
                     static_cast<unsigned long long>(th->fail), static_cast<unsigned long long>(th->walkFail));
        std::fprintf(o, "     \"self\": [");
        const auto selfTop = ranked(self, top);
        for (size_t i = 0; i < selfTop.size(); ++i) {
            const auto& e = selfTop[i];
            const auto ln = ranked(lineOf[e.first], 1);
            const auto cl = ranked(callerOf[e.first], 1);
            std::string caller, callerLine;
            if (!cl.empty()) { const size_t tab = cl[0].first.find('\t'); caller = cl[0].first.substr(0, tab); callerLine = cl[0].first.substr(tab + 1); }
            std::fprintf(o, "%s\n       {\"function\": %s, \"samples\": %llu, \"share\": %.4f, \"file\": %s, \"top_line\": %s, \"caller\": %s, \"caller_line\": %s}",
                         i ? "," : "", json(e.first).c_str(), static_cast<unsigned long long>(e.second), static_cast<double>(e.second) / w,
                         json(fileOf.count(e.first) ? fileOf[e.first] : "").c_str(), json(ln.empty() ? "?" : ln[0].first).c_str(),
                         json(caller).c_str(), json(callerLine).c_str());
        }
        std::fprintf(o, "],\n     \"self_lines\": [");
        const auto lineTop = ranked(selfLine, top);
        for (size_t i = 0; i < lineTop.size(); ++i) {
            const size_t tab = lineTop[i].first.find('\t');
            std::fprintf(o, "%s\n       {\"line\": %s, \"function\": %s, \"samples\": %llu, \"share\": %.4f}", i ? "," : "",
                         json(lineTop[i].first.substr(0, tab)).c_str(), json(lineTop[i].first.substr(tab + 1)).c_str(),
                         static_cast<unsigned long long>(lineTop[i].second), static_cast<double>(lineTop[i].second) / w);
        }
        std::fprintf(o, "],\n     \"inclusive\": [");
        const auto inclTop = ranked(incl, top);
        for (size_t i = 0; i < inclTop.size(); ++i)
            std::fprintf(o, "%s\n       {\"function\": %s, \"samples\": %llu, \"share\": %.4f}", i ? "," : "", json(inclTop[i].first).c_str(),
                         static_cast<unsigned long long>(inclTop[i].second), static_cast<double>(inclTop[i].second) / w);
        std::fprintf(o, "],\n     \"stacks\": [");
        const auto foldTop = ranked(folded, top * 4);
        for (size_t i = 0; i < foldTop.size(); ++i)
            std::fprintf(o, "%s\n       {\"stack\": %s, \"samples\": %llu}", i ? "," : "", json(foldTop[i].first).c_str(), static_cast<unsigned long long>(foldTop[i].second));
        std::fprintf(o, "]}%s\n", k + 1 < order.size() ? "," : "");
    }
    std::fprintf(o, "  ]\n}\n");
    std::fclose(o);
    SymCleanup(hp);
    for (Thread& th : ths) CloseHandle(th.h);
    CloseHandle(hp);
    std::printf("[sampler] done | samples %zu | loops %llu | %s\n", samples.size(), static_cast<unsigned long long>(loops), outPath);
    return 0;
}
