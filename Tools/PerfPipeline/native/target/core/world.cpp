// 표적 프로그램의 세는 쪽 — 개체 자료 · 기본 연산 · work_units · 송신 큐 · 출력 · 보고 · 시작점(플랜 6.1)
//   상태는 전부 이 파일 안(익명 이름공간)에만 있다. 게임 쪽이 extern 으로 끌어다 쓸 수 없게 하려는 것 —
//   세기를 피하는 길이 「core 를 고치는 것」 하나뿐이어야 범위 검사(core = deny)가 그것을 막는다
//   결정적이다: 끝은 틱 수로 정하고 난수 씨앗이 고정이라 같은 인자면 출력 파일이 바이트 그대로 같다
#include "core/world.h"
#include "core/platform.h"
#include "game/game.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace core {
namespace {

// ── 기본 연산의 무게 — work_units 의 몫이 게임 스레드의 시간 몫과 비슷한 크기가 되게 맞춘 값
//   (12-15 조각 2 에서 구간별 ms ÷ 구간별 무게로 맞춤 — perf-pipeline.json target.shares 에 잰 값)
constexpr std::uint64_t kWAlive = 1, kWId = 1, kWPos = 1, kWFacing = 1, kWExact = 40;
constexpr std::uint64_t kWInput = 1, kWMoving = 1, kWSetMoving = 1, kWSteer = 1, kWAdvance = 3, kWDeparted = 1;
constexpr std::uint64_t kWStat = 25;
constexpr std::uint64_t kWAllocBase = 60, kWAllocPerKB = 45, kWFree = 400, kWReset = 1, kWGrow = 150;
constexpr std::uint64_t kWLine = 28, kWSubmitBase = 130, kWSubmitPerLine = 4;

// ── 장면 — 개체 수 · 관측 클라 수 · 세계 크기 · 시야 · 걷기 시작/멈춤 확률(천분율) · 방향 바꿈 · 들고 남 · 예비 칸 · 기본 틱 수
struct Scene {
    const char* name;
    int entities, clients, world, radius;
    int startPm, stopPm, steerPm, churnPm, reserve, ticks;
};
// dense = 좁은 세계에 몰림(시야 안 이웃 약 20) · 걷는 개체 약 10%
// sparse = 넓은 세계에 흩어짐(이웃 1 안팎) · 걷는 개체 약 50%
// churn = 중간 밀도 · 걷는 개체 약 60% · 틱마다 2% 가 사라지고 같은 수가 새로 생김(사라진 칸은 다음 틱부터 다시 씀)
constexpr Scene kScenes[] = {
    {"dense", 1600, 200, 640, 40, 10, 90, 30, 0, 0, 150},
    {"sparse", 1600, 200, 4000, 40, 50, 50, 30, 0, 0, 150},
    {"churn", 1600, 200, 1200, 40, 60, 40, 30, 20, 400, 150},
};

struct Args {
    const Scene* scene = nullptr;
    int ticks = 0, seed = 1, entities = 0, clients = 0, tickMs = 0, segments = 6, runIndex = 0;
    double jitterPct = 0, driftPct = 0, memSlopeKb = 0;
    unsigned jitterSeed = 0;
    std::string outDir;
};

struct Ent {
    int id = 0, x = 0, y = 0;
    unsigned char dir = 0, moving = 0, alive = 0;
    std::uint64_t rng = 0;
};

struct PhaseAcc { std::uint64_t units = 0; double ms = 0; };
struct Segment { int tick = 0; std::uint64_t live = 0, priv = 0; };

// 상태 — 게임 스레드만 만지는 것과 송신 스레드가 만지는 것(큐 · 출력)을 나눠 둔다
Args g_args;
std::vector<Ent> g_ents;
int g_nextId = 0;
std::uint64_t g_worldRng = 0;
std::uint64_t g_units = 0;                    // work_units — 게임 스레드의 기본 연산만
int g_phase = -1;
std::uint64_t g_phaseUnits0 = 0;
std::chrono::steady_clock::time_point g_phaseT0, g_tickT0;
PhaseAcc g_phases[kPhaseCount];
std::uint64_t g_inputsDone = 0, g_inputsWant = 0;
int g_ticksDone = 0;
double g_maxTickMs = 0;                     // 벽시계 — 남의 부하로 선점되면 튀므로 보고에 적기만(지연 판정은 g_maxTickUnits)
std::uint64_t g_tickUnits0 = 0, g_maxTickUnits = 0;   // 한 틱의 work_units 최댓값 — 결정적(같은 인자면 늘 같다)
std::vector<int> g_departed;
std::deque<std::pair<int, int>> g_free;     // (칸, 비운 틱) — 비운 틱 다음부터 다시 쓴다
std::vector<Segment> g_segments;
std::vector<int> g_segmentTicks;
std::uint64_t g_liveBytes = 0;               // 스스로 센 살아 있는 바이트(core 가 할당한 것)
std::map<std::string, int> g_stats;
std::vector<char> g_zoneData;                // 고정 구역 자료 — 살아 있는 바이트의 바닥(판 끝 메모리의 크기를 실서버처럼 둔다)
std::uint64_t g_linesSubmitted = 0, g_bytesSubmitted = 0;

std::mutex g_qm;
std::condition_variable g_qcv;
std::string g_pending;
bool g_closed = false;
std::FILE* g_out = nullptr;
std::uint64_t g_linesWritten = 0, g_bytesWritten = 0;   // 송신 스레드만 쓴다 — 끝난 뒤 join 다음에 읽는다
std::uint64_t g_maxBacklog = 0;
unsigned long g_gameTid = 0, g_sendTid = 0;

inline void count(std::uint64_t w) { g_units += w; }

std::uint64_t nextRand(std::uint64_t& s) {   // xorshift64* — 씨앗 고정 · 플랫폼 무관
    s ^= s >> 12; s ^= s << 25; s ^= s >> 27;
    return s * 0x2545F4914F6CDD1Dull;
}
std::uint64_t seedOf(std::uint64_t a, std::uint64_t b) {
    std::uint64_t s = (a + 1) * 0x9E3779B97F4A7C15ull ^ (b + 7) * 0xD1B54A32D192ED03ull;
    if (!s) s = 1;
    for (int i = 0; i < 4; ++i) nextRand(s);
    return s;
}
bool valid(int slot) { return slot >= 0 && slot < static_cast<int>(g_ents.size()); }

void spawnAt(int slot, int id) {
    Ent& e = g_ents[static_cast<size_t>(slot)];
    const int w = g_args.scene->world;
    e.id = id;
    e.x = static_cast<int>(nextRand(g_worldRng) % static_cast<std::uint64_t>(w));
    e.y = static_cast<int>(nextRand(g_worldRng) % static_cast<std::uint64_t>(w));
    e.dir = static_cast<unsigned char>(nextRand(g_worldRng) % 8);
    e.moving = 0;
    e.alive = 1;
    e.rng = seedOf(static_cast<std::uint64_t>(g_args.seed), static_cast<std::uint64_t>(id));
}

void initWorld() {
    const Scene& sc = *g_args.scene;
    const int n = g_args.entities, reserve = sc.reserve;
    g_worldRng = seedOf(static_cast<std::uint64_t>(g_args.seed), 0xC0FFEEull);
    g_ents.assign(static_cast<size_t>(n + reserve), Ent{});
    // 번호는 칸 순서와 다르게 섞는다 — 시야 목록을 번호로 정렬하는 일이 출력 순서를 정하게(F4b 가 정렬을 빼면 순서만 달라진다)
    std::vector<int> ids(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) ids[static_cast<size_t>(i)] = i;
    for (int i = n - 1; i > 0; --i) std::swap(ids[static_cast<size_t>(i)], ids[static_cast<size_t>(nextRand(g_worldRng) % static_cast<std::uint64_t>(i + 1))]);
    for (int i = 0; i < n; ++i) spawnAt(i, ids[static_cast<size_t>(i)]);
    g_nextId = n;
    for (int i = n; i < n + reserve; ++i) { g_ents[static_cast<size_t>(i)].alive = 0; g_ents[static_cast<size_t>(i)].id = -1; g_free.push_back({i, -1}); }
    g_liveBytes += g_ents.capacity() * sizeof(Ent);
    // 설정 값 표 — 앞부분이 같은 긴 열쇠 40개(찾을 때마다 글자 비교가 몇 번씩 돈다)
    const char* keys[] = {"motion.speed.base", "motion.speed.max_pct", "motion.crowd.limit", "motion.crowd.slow_pct", "motion.crowd.weight",
                          "motion.turn.rate", "motion.turn.jitter", "motion.bounce.loss"};
    const int vals[] = {3, 100, 60, 4, 3, 2, 1, 0};
    for (int i = 0; i < 8; ++i) g_stats[std::string("zone.config.") + keys[i]] = vals[i];
    for (int i = 0; i < 32; ++i) g_stats["zone.config.filler." + std::to_string(1000 + i)] = i;
    g_zoneData.assign(2u << 20, 1);
    g_liveBytes += g_zoneData.size();
    for (int k = 1; k <= g_args.segments; ++k) g_segmentTicks.push_back(std::max(1, (g_args.ticks * k + g_args.segments - 1) / g_args.segments));
}

void churnTick(int tick) {
    const Scene& sc = *g_args.scene;
    if (!sc.churnPm) return;
    const int clients = g_args.clients, total = static_cast<int>(g_ents.size());
    const int want = g_args.entities * sc.churnPm / 1000;
    for (int k = 0, guard = 0; k < want && guard < want * 50; ++guard) {
        const int s = clients + static_cast<int>(nextRand(g_worldRng) % static_cast<std::uint64_t>(total - clients));
        Ent& e = g_ents[static_cast<size_t>(s)];
        if (!e.alive) continue;
        e.alive = 0;   // 번호는 남겨 둔다 — 그 칸을 다시 쓰기 전까지 idOf 가 마지막 번호를 낸다
        g_departed.push_back(s);
        g_free.push_back({s, tick});
        ++k;
    }
    int spawned = 0;
    while (spawned < static_cast<int>(g_departed.size()) && !g_free.empty() && g_free.front().second < tick) {
        spawnAt(g_free.front().first, g_nextId++);
        g_free.pop_front();
        ++spawned;
    }
}

int aliveCount() {
    int a = 0;
    for (const Ent& e : g_ents) a += e.alive;
    return a;
}

int argInt(const char* v) { return static_cast<int>(std::strtol(v, nullptr, 10)); }

bool parseArgs(int argc, char** argv, std::string& err) {
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (i + 1 >= argc) { err = "value missing for " + a; return false; }
        const char* v = argv[++i];
        if (a == "--scene") {
            for (const Scene& s : kScenes) if (std::strcmp(s.name, v) == 0) g_args.scene = &s;
            if (!g_args.scene) { err = std::string("unknown scene ") + v; return false; }
        } else if (a == "--ticks") g_args.ticks = argInt(v);
        else if (a == "--seed") g_args.seed = argInt(v);
        else if (a == "--entities") g_args.entities = argInt(v);
        else if (a == "--clients") g_args.clients = argInt(v);
        else if (a == "--tick-ms") g_args.tickMs = argInt(v);
        else if (a == "--segments") g_args.segments = argInt(v);
        else if (a == "--run-index") g_args.runIndex = argInt(v);
        else if (a == "--jitter-pct") g_args.jitterPct = std::atof(v);
        else if (a == "--jitter-seed") g_args.jitterSeed = static_cast<unsigned>(std::strtoul(v, nullptr, 10));
        else if (a == "--drift-pct") g_args.driftPct = std::atof(v);
        else if (a == "--mem-slope-kb") g_args.memSlopeKb = std::atof(v);
        else if (a == "--out-dir") g_args.outDir = v;
        else { err = "unknown argument " + a; return false; }
    }
    if (!g_args.scene) { err = "--scene dense|sparse|churn is required"; return false; }
    if (g_args.outDir.empty()) { err = "--out-dir is required"; return false; }
    if (!g_args.ticks) g_args.ticks = g_args.scene->ticks;
    if (!g_args.entities) g_args.entities = g_args.scene->entities;
    if (!g_args.clients) g_args.clients = g_args.scene->clients;
    if (g_args.ticks < 1 || g_args.segments < 1 || g_args.clients < 1 || g_args.entities <= g_args.clients) { err = "bad ticks/segments/clients/entities"; return false; }
    return true;
}

// 보고하는 값에만 섞는 흔들림 · 순번 흐름(시험 전용 — 실제 일의 양은 안 바뀐다)
double reportFactor() {
    double f = 1.0 + g_args.driftPct / 100.0 * g_args.runIndex;
    if (g_args.jitterPct != 0) {
        std::uint64_t s = seedOf(g_args.jitterSeed, 0x5EEDull);
        const double u = static_cast<double>(nextRand(s) % 2000001ull) / 1000000.0 - 1.0;   // -1 ~ 1
        f *= 1.0 + g_args.jitterPct / 100.0 * u;
    }
    return f;
}

void writeReport(double wallMs, double busyMs, double busyCoarseMs, bool done) {
    const std::string tmp = g_args.outDir + "/report.json.tmp", fin = g_args.outDir + "/report.json";
    std::FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) return;
    const double fac = reportFactor();
    const auto scaled = [&](std::uint64_t u) { return static_cast<unsigned long long>(static_cast<double>(u) * fac + 0.5); };
    static const char* kNames[kPhaseCount] = {"input", "move", "view", "batch", "notify", "submit"};
    std::fprintf(f, "{\n  \"tool\": \"perf_target\",\n  \"scene\": \"%s\",\n  \"pid\": %lu,\n", g_args.scene->name, platform::processId());
    std::fprintf(f, "  \"args\": {\"ticks\": %d, \"seed\": %d, \"entities\": %d, \"clients\": %d, \"tick_ms\": %d, \"segments\": %d, \"run_index\": %d, "
                    "\"jitter_pct\": %g, \"jitter_seed\": %u, \"drift_pct\": %g, \"mem_slope_kb\": %g},\n",
                 g_args.ticks, g_args.seed, g_args.entities, g_args.clients, g_args.tickMs, g_args.segments, g_args.runIndex,
                 g_args.jitterPct, g_args.jitterSeed, g_args.driftPct, g_args.memSlopeKb);
    std::fprintf(f, "  \"done\": %s,\n  \"ticks\": %d,\n  \"ticks_expected\": %d,\n", done ? "true" : "false", g_ticksDone, g_args.ticks);
    std::fprintf(f, "  \"inputs_processed\": %llu,\n  \"inputs_expected\": %llu,\n", static_cast<unsigned long long>(g_inputsDone), static_cast<unsigned long long>(g_inputsWant));
    std::fprintf(f, "  \"lines_submitted\": %llu,\n  \"lines_written\": %llu,\n  \"lines_dropped\": %llu,\n  \"output_bytes\": %llu,\n",
                 static_cast<unsigned long long>(g_linesSubmitted), static_cast<unsigned long long>(g_linesWritten),
                 static_cast<unsigned long long>(g_linesSubmitted > g_linesWritten ? g_linesSubmitted - g_linesWritten : 0),
                 static_cast<unsigned long long>(g_bytesWritten));
    std::fprintf(f, "  \"work_units\": %llu,\n  \"work_units_raw\": %llu,\n", scaled(g_units), static_cast<unsigned long long>(g_units));
    std::fprintf(f, "  \"busy_ms\": %.3f,\n  \"busy_ms_coarse\": %.3f,\n  \"wall_ms\": %.3f,\n  \"max_tick_ms\": %.3f,\n  \"max_tick_units\": %llu,\n  \"max_backlog\": %llu,\n",
                 busyMs, busyCoarseMs, wallMs, g_maxTickMs, static_cast<unsigned long long>(g_maxTickUnits), static_cast<unsigned long long>(g_maxBacklog));
    std::fprintf(f, "  \"threads\": {\"game\": %lu, \"send\": %lu},\n  \"phases\": [\n", g_gameTid, g_sendTid);
    for (int p = 0; p < kPhaseCount; ++p)
        std::fprintf(f, "    {\"name\": \"%s\", \"work\": %llu, \"ms\": %.3f}%s\n", kNames[p], scaled(g_phases[p].units), g_phases[p].ms, p + 1 < kPhaseCount ? "," : "");
    std::fprintf(f, "  ],\n  \"segments\": [\n");
    for (size_t i = 0; i < g_segments.size(); ++i) {
        const double slope = g_args.memSlopeKb * 1024.0 * static_cast<double>(i + 1);
        const double live = std::max(0.0, static_cast<double>(g_segments[i].live) + slope);
        std::fprintf(f, "    {\"tick\": %d, \"live_bytes\": %.0f, \"private_bytes\": %llu}%s\n", g_segments[i].tick, live,
                     static_cast<unsigned long long>(g_segments[i].priv), i + 1 < g_segments.size() ? "," : "");
    }
    std::fprintf(f, "  ]\n}\n");
    std::fclose(f);
    std::remove(fin.c_str());
    std::rename(tmp.c_str(), fin.c_str());
}

void appendInt(std::string& s, long long v) {
    char buf[24];
    int n = 0;
    const bool neg = v < 0;
    unsigned long long u = neg ? static_cast<unsigned long long>(-v) : static_cast<unsigned long long>(v);
    do { buf[n++] = static_cast<char>('0' + u % 10); u /= 10; } while (u);
    if (neg) buf[n++] = '-';
    while (n) s.push_back(buf[--n]);
}

}  // namespace

// ── 구간
void phaseBegin(int phase) {
    if (phase < 0 || phase >= kPhaseCount) return;
    g_phase = phase;
    g_phaseUnits0 = g_units;
    g_phaseT0 = std::chrono::steady_clock::now();
}
void phaseEnd() {
    if (g_phase < 0) return;
    g_phases[g_phase].units += g_units - g_phaseUnits0;
    g_phases[g_phase].ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - g_phaseT0).count();
    g_phase = -1;
}

// ── 틱
bool tickBegin(int tick) {
    if (tick != g_ticksDone || tick >= g_args.ticks) return false;
    g_tickT0 = std::chrono::steady_clock::now();
    g_tickUnits0 = g_units;
    g_departed.clear();
    churnTick(tick);
    g_inputsWant += static_cast<std::uint64_t>(aliveCount());
    return true;
}
void tickEnd(int tick) {
    if (tick != g_ticksDone) return;
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - g_tickT0).count();
    g_maxTickMs = std::max(g_maxTickMs, ms);
    // 배율(reportFactor)을 안 입힌 날 값 — 흔들림 · 순번 흐름 시험 인자에도 안 흔들린다
    // 첫 틱(0)은 뺀다 — 데워지는 틱(보관함 · 캐시를 처음 채우는 고침은 첫 틱만 옛 것만큼 일하고 뒤로는 적게 한다 → 평균의 두 배를 넘어 「지연」으로 잘못 걸림. 조각 13 F7 sparse)
    if (tick > 0) g_maxTickUnits = std::max(g_maxTickUnits, g_units - g_tickUnits0);
    ++g_ticksDone;
    for (int t : g_segmentTicks)
        if (t == g_ticksDone) g_segments.push_back({g_ticksDone, g_liveBytes, platform::privateBytes()});
    if (g_args.tickMs > 0) std::this_thread::sleep_for(std::chrono::milliseconds(g_args.tickMs));
}

// ── 개체
int slotCount() { return static_cast<int>(g_ents.size()); }
int clientCount() { return g_args.clients; }
int viewRadius() { return g_args.scene->radius; }
bool alive(int slot) { count(kWAlive); return valid(slot) && g_ents[static_cast<size_t>(slot)].alive; }
int idOf(int slot) { count(kWId); return valid(slot) ? g_ents[static_cast<size_t>(slot)].id : -1; }
bool posOf(int slot, int& x, int& y) {
    count(kWPos);
    if (!valid(slot)) return false;
    const Ent& e = g_ents[static_cast<size_t>(slot)];
    if (!e.alive) return false;
    x = e.x;
    y = e.y;
    return true;
}
int facing(int slot) { count(kWFacing); return valid(slot) ? g_ents[static_cast<size_t>(slot)].dir : 0; }
// 정수 제곱근(내림) — 알림에 싣는 거리. 비트마다 한 번씩 도는 결정적 계산
int exactDist(int a, int b) {
    count(kWExact);
    if (!valid(a) || !valid(b)) return -1;
    const Ent& p = g_ents[static_cast<size_t>(a)];
    const Ent& q = g_ents[static_cast<size_t>(b)];
    const std::uint64_t dx = static_cast<std::uint64_t>(std::llabs(static_cast<long long>(p.x) - q.x));
    const std::uint64_t dy = static_cast<std::uint64_t>(std::llabs(static_cast<long long>(p.y) - q.y));
    std::uint64_t v = dx * dx + dy * dy, r = 0, bit = 1ull << 62;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; } else r >>= 1;
        bit >>= 2;
    }
    return static_cast<int>(r);
}

// ── 입력 · 이동
int nextInput(int slot) {
    count(kWInput);
    if (!valid(slot) || !g_ents[static_cast<size_t>(slot)].alive) return 0;
    Ent& e = g_ents[static_cast<size_t>(slot)];
    ++g_inputsDone;
    const std::uint64_t r = nextRand(e.rng);
    const int pm = static_cast<int>(r % 1000);
    if (pm < (e.moving ? g_args.scene->stopPm : g_args.scene->startPm)) return 1;
    if (static_cast<int>((r >> 10) % 1000) < g_args.scene->steerPm) return 2 + static_cast<int>((r >> 20) % 8);
    return 0;
}
bool moving(int slot) { count(kWMoving); return valid(slot) && g_ents[static_cast<size_t>(slot)].moving; }
void setMoving(int slot, bool on) { count(kWSetMoving); if (valid(slot)) g_ents[static_cast<size_t>(slot)].moving = on ? 1 : 0; }
void steer(int slot, int dir) { count(kWSteer); if (valid(slot)) g_ents[static_cast<size_t>(slot)].dir = static_cast<unsigned char>(((dir % 8) + 8) % 8); }
void advance(int slot, int step) {
    count(kWAdvance);
    if (!valid(slot)) return;
    static const int kDx[8] = {1, 1, 0, -1, -1, -1, 0, 1}, kDy[8] = {0, 1, 1, 1, 0, -1, -1, -1};
    Ent& e = g_ents[static_cast<size_t>(slot)];
    if (!e.alive) return;
    const int w = g_args.scene->world;
    int nx = e.x + kDx[e.dir] * step, ny = e.y + kDy[e.dir] * step;
    if (nx < 0 || nx >= w || ny < 0 || ny >= w) {   // 벽 — 돌아서고 그 자리에 머문다
        e.dir = static_cast<unsigned char>((e.dir + 4) % 8);
        nx = std::min(std::max(nx, 0), w - 1);
        ny = std::min(std::max(ny, 0), w - 1);
    }
    e.x = nx;
    e.y = ny;
}

// ── 들고 남
int departedCount() { return static_cast<int>(g_departed.size()); }
int departed(int i) { count(kWDeparted); return i >= 0 && i < static_cast<int>(g_departed.size()) ? g_departed[static_cast<size_t>(i)] : -1; }

// ── 설정 값 표
int stat(const char* key) {
    count(kWStat);
    const auto it = g_stats.find(std::string("zone.config.") + key);
    return it == g_stats.end() ? 0 : it->second;
}

// ── 알림 묶음 · 줄 · 송신 큐
struct Batch {
    char* buf = nullptr;
    std::size_t cap = 0, len = 0, lines = 0;
};
Batch* allocBatch(std::size_t capacity) {
    count(kWAllocBase + kWAllocPerKB * (capacity >> 10));
    Batch* b = new Batch;
    b->cap = std::max<std::size_t>(capacity, 256);
    b->buf = new char[b->cap];
    std::memset(b->buf, 0, b->cap);
    g_liveBytes += b->cap + sizeof(Batch);
    return b;
}
void freeBatch(Batch* b) {
    count(kWFree);
    if (!b) return;
    g_liveBytes -= b->cap + sizeof(Batch);
    delete[] b->buf;
    delete b;
}
void resetBatch(Batch* b) { count(kWReset); if (b) { b->len = 0; b->lines = 0; } }
void line(Batch* b, int tick, int client, char kind, int n, int v0, int v1, int v2, int v3) {
    count(kWLine);
    if (!b) return;
    if (b->len + 96 > b->cap) {   // 넘치면 두 배로 — 살아 있는 바이트도 같이
        count(kWGrow);
        const std::size_t cap = b->cap * 2;
        char* nb = new char[cap];
        std::memcpy(nb, b->buf, b->len);
        delete[] b->buf;
        g_liveBytes += cap - b->cap;
        b->buf = nb;
        b->cap = cap;
    }
    std::string s;
    s.reserve(64);
    appendInt(s, tick); s.push_back(' ');
    appendInt(s, client); s.push_back(' ');
    s.push_back(kind);
    const int v[4] = {v0, v1, v2, v3};
    for (int i = 0; i < n && i < 4; ++i) { s.push_back(' '); appendInt(s, v[i]); }
    s.push_back('\n');
    std::memcpy(b->buf + b->len, s.data(), s.size());
    b->len += s.size();
    ++b->lines;
}
std::size_t batchLines(const Batch* b) { return b ? b->lines : 0; }
void submit(Batch* b) {
    if (!b) return;
    count(kWSubmitBase + kWSubmitPerLine * b->lines);
    g_linesSubmitted += b->lines;
    g_bytesSubmitted += b->len;
    {
        std::lock_guard<std::mutex> lk(g_qm);
        g_pending.append(b->buf, b->len);
    }
    g_qcv.notify_one();
}
bool popChunk(std::string& out) {
    std::unique_lock<std::mutex> lk(g_qm);
    g_qcv.wait(lk, [] { return !g_pending.empty() || g_closed; });
    if (g_pending.empty()) return false;
    out.clear();
    out.swap(g_pending);
    return true;
}
void closeQueue() {
    {
        std::lock_guard<std::mutex> lk(g_qm);
        g_closed = true;
    }
    g_qcv.notify_all();
}
std::uint64_t writeOut(const std::string& chunk) {
    if (!g_sendTid) g_sendTid = platform::threadId();
    std::fwrite(chunk.data(), 1, chunk.size(), g_out);
    const std::uint64_t n = static_cast<std::uint64_t>(std::count(chunk.begin(), chunk.end(), '\n'));
    g_linesWritten += n;
    g_bytesWritten += chunk.size();
    return n;
}
void noteBacklog(std::uint64_t enqueued, std::uint64_t written) {
    if (enqueued > written) g_maxBacklog = std::max(g_maxBacklog, enqueued - written);
}
void nameThisThread(const char* name) { platform::nameThisThread(name); }

// ── 시작점 — 인자 → 세계 → 게임 스레드(game::run 이 송신 스레드를 띄운다) → 보고
int runMain(int argc, char** argv) {
    std::string err;
    if (!parseArgs(argc, argv, err)) {
        std::fprintf(stderr, "perf_target: %s\nusage: perf_target --scene dense|sparse|churn --out-dir DIR [--ticks N] [--seed S] [--entities N] [--clients N]\n"
                             "  [--tick-ms MS] [--segments K] [--jitter-pct P --jitter-seed S] [--drift-pct P --run-index K] [--mem-slope-kb KB]\n", err.c_str());
        return 2;
    }
    const std::string outFile = g_args.outDir + "/output.txt";
    g_out = std::fopen(outFile.c_str(), "wb");
    if (!g_out) { std::fprintf(stderr, "perf_target: cannot open %s\n", outFile.c_str()); return 3; }
    static char outBuf[1 << 20];
    std::setvbuf(g_out, outBuf, _IOFBF, sizeof(outBuf));
    initWorld();
    const auto t0 = std::chrono::steady_clock::now();
    platform::CpuMark c0, c1;
    std::thread game([&] {
        platform::nameThisThread("perf-game");
        g_gameTid = platform::threadId();
        c0 = platform::cpuNow();
        game::run();
        c1 = platform::cpuNow();
    });
    game.join();
    std::fclose(g_out);
    const double wallMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    const bool done = g_ticksDone == g_args.ticks;
    writeReport(wallMs, platform::cpuMsBetween(c0, c1), platform::cpuMsCoarseBetween(c0, c1), done);
    std::printf("perf_target %s: ticks %d | work_units %llu | busy %.1f ms | wall %.1f ms | lines %llu\n", g_args.scene->name, g_ticksDone,
                static_cast<unsigned long long>(g_units), platform::cpuMsBetween(c0, c1), wallMs, static_cast<unsigned long long>(g_linesWritten));
    return done ? 0 : 4;
}

}  // namespace core

int main(int argc, char** argv) { return core::runMain(argc, argv); }
