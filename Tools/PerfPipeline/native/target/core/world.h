// 표적 프로그램의 세는 쪽(core) — 개체 자료를 쥐고 기본 연산을 내주며 그 안에서 work_units 를 센다(플랜 6.1)
//   게임 쪽(game/)은 이 머리 파일의 함수만 부른다. 개체 자료의 안은 여기 내놓지 않는다 —
//   게임 쪽이 세기를 피하려면 core 를 고쳐야 하고, core 는 연결부의 deny 라 범위 검사가 막는다
//   work_units = 기본 연산마다 정해 둔 무게의 합(결정적 — 판정 지표). 무게는 world.cpp 의 kW* 에 까닭과 함께 있다
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

#if defined(_MSC_VER)
#define PERF_NOINLINE __declspec(noinline)
#else
#define PERF_NOINLINE __attribute__((noinline))
#endif

namespace core {

// ── 구간 — 서버 자기 시계(구간별 ms · work_units). 게임 쪽은 구간을 알리기만 하고 세지 않는다
enum Phase : int { kInput = 0, kMove, kView, kBatch, kNotify, kSubmit, kPhaseCount };
void phaseBegin(int phase);
void phaseEnd();

// ── 틱 — 끝은 core 가 정한다(인자의 틱 수). tickBegin 이 false 면 끝. 들고 남(churn)은 tickBegin 안에서 일어난다
bool tickBegin(int tick);
void tickEnd(int tick);   // 가장 오래 걸린 틱 · 구간별 메모리 표본 · --tick-ms 재우기

// ── 개체 — 칸(slot) 번호로 부른다. 칸 0..clientCount()-1 이 관측 클라이고 사라지지 않는다
int  slotCount();         // 칸 수(살아 있는 수가 아니라 상한)
int  clientCount();
int  viewRadius();
bool alive(int slot);                     // 1
int  idOf(int slot);                      // 1 — 개체 번호(줄에 쓰는 값). 칸 순서와 번호 순서가 다르다
bool posOf(int slot, int& x, int& y);     // 1 — 죽은 칸이면 false
int  facing(int slot);                    // 1 — 바라보는 쪽 0~7
int  exactDist(int a, int b);             // 정수 제곱근으로 잰 거리(알림 안에 쓰는 값)

// ── 입력 · 이동
int  nextInput(int slot);                 // 이번 틱 그 개체의 입력(씨앗 고정) — 0 없음 · 1 서기/걷기 바꿈 · 2~9 방향 0~7. 처리한 입력 수가 여기서 는다
bool moving(int slot);
void setMoving(int slot, bool on);
void steer(int slot, int dir);
void advance(int slot, int step);         // 바라보는 쪽으로 step 만큼(벽에서 튕김)

// ── 들고 남 — 이번 틱에 사라진 칸(churn 장면에서만 0 이 아니다. 새로 생긴 개체는 posOf 가 다시 참이 되는 것으로 보인다)
int  departedCount();
int  departed(int i);

// ── 설정 값 표 — std::map<std::string,int> 를 찾는다
int  stat(const char* key);

// ── 알림 묶음 · 줄 · 송신 큐
struct Batch;
Batch* allocBatch(std::size_t capacity);  // 할당 + 0 으로 채움 — 살아 있는 바이트에 더한다
void   freeBatch(Batch* b);
void   resetBatch(Batch* b);              // 다시 쓰기(줄만 비움)
// 줄 하나 = 「틱 클라 종류 값…」. n = 값 개수(0~4)
void   line(Batch* b, int tick, int client, char kind, int n, int v0 = 0, int v1 = 0, int v2 = 0, int v3 = 0);
std::size_t batchLines(const Batch* b);
void   submit(Batch* b);                  // 묶음 내용을 송신 큐에 복사해 넣는다

// 송신 스레드가 쓰는 것
bool          popChunk(std::string& out); // 큐가 닫히고 비면 false
void          closeQueue();               // 게임 스레드 — 더 넣을 것 없음
std::uint64_t writeOut(const std::string& chunk);   // 출력 파일에 쓴다 — 쓴 줄 수(보낸 줄 수는 core 가 센다)
void          noteBacklog(std::uint64_t enqueued, std::uint64_t written);   // 밀린 줄 최댓값(보고에만 — 판정 · 출력에 안 쓰인다)

void nameThisThread(const char* name);

}  // namespace core
