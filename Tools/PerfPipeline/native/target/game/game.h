// 표적 프로그램의 고칠 수 있는 쪽(game) — 틱 고리와 심은 느린 곳 셋(플랜 6.2). core 의 기본 연산을 부르기만 하고 세는 줄은 한 줄도 없다
//   core 가 부르는 입구는 run() 하나다
#pragma once
#include <cstdint>
#include <vector>

#include "core/world.h"

namespace game {

void run();                            // 게임 스레드 — 송신 스레드를 띄우고 틱을 돈 뒤 거둔다
void sendLoop();                       // 송신 스레드
void noteEnqueued(std::uint64_t n);    // 넣은 줄 수 올리기(게임 스레드)

struct Seen { int id; int slot; };     // 시야 안의 개체 — 번호(줄에 쓰는 값)와 칸

struct State {
    std::vector<std::vector<Seen>> views;      // 칸마다 이번 틱 시야(번호 순)
    std::vector<std::vector<Seen>> oldViews;   // 클라마다 지난 틱 시야
    std::vector<core::Batch*> batches;         // 클라마다 이번 틱 알림 묶음
    std::vector<unsigned> inNew, inOld;        // 칸마다 표식(세대 번호) — 들어옴 · 나감 가르기
    unsigned gen = 0;
};

// 틱의 구간들 — tick.cpp 가 차례로 부른다
void handleInputs();
void moveEntities(const State& st);           // S2 가 여기 있다
void computeViews(State& st);                 // S1
void prepareBatches(State& st);               // S3
void buildNotifications(State& st, int tick);
void submitBatches(State& st);

}  // namespace game
