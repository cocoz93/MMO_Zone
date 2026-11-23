// 퀘스트 판정 · 사람별 진행 · 처치 세기 시험 (USE_QUEST · 퀘스트 플랜 조각 3) — 서버를 안 띄운다
//   ① 거절 사유마다 그 사유 하나만 걸리는 시험 한 판 — 판마다 사유를 표에 적고, 끝에서 「사유 수만큼 다 한 번씩」을 센다
//   ② 겹치면 먼저 걸리는 쪽 — 플랜 3절의 순서
//   ③ 진행 줄 바꾸기(받기 · 완료 한 번짜리 · 반복 · 포기 · 불러오기) · 바뀐 줄 표시 두 벌
//   ④ 처치 세기 — 목표 수에서 멈춤 · 다른 몬스터 · 진행 중 아님 · 표에서 사라진 퀘스트
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "QuestRules.h"
#include "TestHelp.h"

using TestHelp::Check;

namespace
{
    // ── 시험 표 — 판정은 표 줄(QuestDef)만 보므로 파일 없이 줄을 손으로 만든다 ──
    QuestDef MakeDef(int32_t id, int32_t giver, int32_t turnIn, int32_t minLevel, int32_t prev, bool repeat)
    {
        QuestDef d;
        d.questId = id; d.name = "q" + std::to_string(id);
        d.giverNpcId = giver; d.turnInNpcId = turnIn; d.minLevel = minLevel; d.prevQuestId = prev; d.repeat = repeat;
        return d;
    }
    void AddGoal(QuestDef& d, QuestGoalKind kind, int32_t id, int32_t count)
    {
        d.goals[d.goalCount] = QuestGoal{ kind, id, count };
        ++d.goalCount;
    }

    // 10: NPC 1 이 주고 NPC 2 가 끝낸다 · 레벨 5 · 한 번짜리 · 멧돼지(101) 3 + 뱀 가죽(3) 2
    // 11: 선행 10 · NPC 1 이 주고 끝낸다 · 반복 · 멧돼지 1
    // 12: 반복 · NPC 1 · 뱀(102) 2
    struct Fixture
    {
        QuestDef q10 = MakeDef(10, 1, 2, 5, 0, false);
        QuestDef q11 = MakeDef(11, 1, 1, 1, 10, true);
        QuestDef q12 = MakeDef(12, 1, 1, 1, 0, true);
        Fixture()
        {
            AddGoal(q10, QuestGoalKind::KILL, 101, 3);
            AddGoal(q10, QuestGoalKind::COLLECT, 3, 2);
            AddGoal(q11, QuestGoalKind::KILL, 101, 1);
            AddGoal(q12, QuestGoalKind::KILL, 102, 2);
        }
        const QuestDef* Find(int32_t id) const
        {
            return id == 10 ? &q10 : id == 11 ? &q11 : id == 12 ? &q12 : nullptr;
        }
    };

    QuestAsker Near(int32_t npcId, int32_t level = 10)
    {
        QuestAsker w; w.npc = QuestNpcSeen::IN_REACH; w.npcId = npcId; w.level = level;
        return w;
    }

    const char* Name(QuestReject r)
    {
        switch (r)
        {
        case QuestReject::DEAD:         return "DEAD";
        case QuestReject::NO_NPC:       return "NO_NPC";
        case QuestReject::NOT_IN_REACH: return "NOT_IN_REACH";
        case QuestReject::NOT_GIVER:    return "NOT_GIVER";
        case QuestReject::LEVEL:        return "LEVEL";
        case QuestReject::PREV:         return "PREV";
        case QuestReject::ALREADY:      return "ALREADY";
        case QuestReject::FULL:         return "FULL";
        case QuestReject::IN_TRADE:     return "IN_TRADE";
        case QuestReject::NOT_ACTIVE:   return "NOT_ACTIVE";
        case QuestReject::NOT_DONE:     return "NOT_DONE";
        case QuestReject::NO_ITEM:      return "NO_ITEM";
        case QuestReject::COUNT:        return "통과";
        }
        return "?";
    }

    // 사유마다 「그 사유 하나만 걸리는 판」을 몇 번 돌렸나 — 끝에서 전부 1 이어야 한다
    int g_reasonCases[static_cast<int>(QuestReject::COUNT)] = {};

    void Expect(QuestReject got, QuestReject want, const std::string& what)
    {
        Check(got == want, what + " → " + Name(got) + (got == want ? "" : std::string(" (기대 ") + Name(want) + ")"));
    }
    // 사유 판 — 같은 결과를 기대하되 사유 칸을 센다
    void Reason(QuestReject got, QuestReject want, const std::string& what)
    {
        ++g_reasonCases[static_cast<int>(want)];
        Expect(got, want, std::string("[사유 ") + Name(want) + "] " + what);
    }

    const int32_t HAVE_NONE[QuestDef::MAX_GOALS] = { 0, 0, 0 };
    const int32_t HAVE_ALL[QuestDef::MAX_GOALS]  = { 0, 2, 0 };   // 10 의 COLLECT(목표 2) 2개

    // 10 을 받고 멧돼지를 다 센 진행
    CQuestLog LogWith10Ready(const Fixture& f)
    {
        CQuestLog log;
        log.Begin(10);
        for (int i = 0; i < 3; ++i)
            QuestRules::CountKill(log, 101, [&](int32_t id) { return f.Find(id); });
        return log;
    }

    // ① 사유마다 한 판
    void TestReasons()
    {
        const Fixture f;
        const CQuestLog empty;

        { QuestAsker w = Near(1); w.dead = true;
          Reason(QuestRules::CheckAccept(&f.q10, empty, w), QuestReject::DEAD, "쓰러진 채 받기"); }
        { QuestAsker w; w.level = 10;
          Reason(QuestRules::CheckAccept(&f.q10, empty, w), QuestReject::NO_NPC, "NPC 를 못 찾음"); }
        { QuestAsker w = Near(1); w.npc = QuestNpcSeen::OUT_OF_REACH;
          Reason(QuestRules::CheckAccept(&f.q10, empty, w), QuestReject::NOT_IN_REACH, "손이 안 닿음"); }
        Reason(QuestRules::CheckAccept(&f.q10, empty, Near(2)), QuestReject::NOT_GIVER, "끝내는 NPC(2)에게 받기");
        Reason(QuestRules::CheckAccept(&f.q10, empty, Near(1, 4)), QuestReject::LEVEL, "레벨 4 < 5");
        Reason(QuestRules::CheckAccept(&f.q11, empty, Near(1)), QuestReject::PREV, "선행 10 을 안 끝냄");
        { CQuestLog log; log.Begin(10);
          Reason(QuestRules::CheckAccept(&f.q10, log, Near(1)), QuestReject::ALREADY, "진행 중에 또 받기"); }
        { CQuestLog log;
          for (int32_t id = 100; id < 100 + QUEST_MAX_ACTIVE; ++id)
              log.Begin(id);
          Reason(QuestRules::CheckAccept(&f.q10, log, Near(1)), QuestReject::FULL, "진행 10개에서 받기"); }
        { CQuestLog log = LogWith10Ready(f); QuestAsker w = Near(2); w.bagLocked = true;
          Reason(QuestRules::CheckComplete(&f.q10, log, w, HAVE_ALL), QuestReject::IN_TRADE, "거래 잠금 중 완료"); }
        Reason(QuestRules::CheckComplete(&f.q10, empty, Near(2), HAVE_ALL), QuestReject::NOT_ACTIVE, "안 받은 퀘스트 완료");
        { CQuestLog log; log.Begin(10);
          QuestRules::CountKill(log, 101, [&](int32_t id) { return f.Find(id); });
          Reason(QuestRules::CheckComplete(&f.q10, log, Near(2), HAVE_ALL), QuestReject::NOT_DONE, "멧돼지 1/3 에서 완료"); }
        { CQuestLog log = LogWith10Ready(f); const int32_t have[QuestDef::MAX_GOALS] = { 0, 1, 0 };
          Reason(QuestRules::CheckComplete(&f.q10, log, Near(2), have), QuestReject::NO_ITEM, "뱀 가죽 1/2 에서 완료"); }

        // 사유마다 정확히 한 판 — 판을 빠뜨리거나 같은 사유를 두 번 세면 여기서 진다(시험은 값이 아니라 개수를 본다)
        int covered = 0;
        std::string missing;
        for (int i = 0; i < static_cast<int>(QuestReject::COUNT); ++i)
        {
            if (g_reasonCases[i] == 1)
                ++covered;
            else
                missing += std::string(" ") + Name(static_cast<QuestReject>(i)) + "×" + std::to_string(g_reasonCases[i]);
        }
        Check(covered == static_cast<int>(QuestReject::COUNT),
              "사유 판 " + std::to_string(covered) + "/" + std::to_string(static_cast<int>(QuestReject::COUNT)) + missing);
    }

    // ② 겹칠 때 먼저 걸리는 쪽 + 통과 판
    void TestOrderAndPass()
    {
        const Fixture f;
        const CQuestLog empty;

        { QuestAsker w; w.dead = true; w.npc = QuestNpcSeen::OUT_OF_REACH;
          Expect(QuestRules::CheckAccept(&f.q10, empty, w), QuestReject::DEAD, "받기 — 쓰러짐 + 손 밖 → 쓰러짐 먼저"); }
        Expect(QuestRules::CheckAccept(nullptr, empty, Near(1)), QuestReject::NOT_GIVER, "받기 — 표에 없는 번호");
        { QuestAsker w; w.npc = QuestNpcSeen::OUT_OF_REACH;
          Expect(QuestRules::CheckAccept(nullptr, empty, w), QuestReject::NOT_IN_REACH, "받기 — 표에 없는 번호여도 손 밖이 먼저"); }
        Expect(QuestRules::CheckAccept(&f.q11, empty, Near(1, 0)), QuestReject::LEVEL, "받기 — 레벨 + 선행 둘 다 → 레벨 먼저");
        Expect(QuestRules::CheckAccept(&f.q10, empty, Near(1)), QuestReject::COUNT, "받기 — 통과");

        { CQuestLog log = LogWith10Ready(f); QuestAsker w = Near(2); w.dead = true; w.bagLocked = true;
          Expect(QuestRules::CheckComplete(&f.q10, log, w, HAVE_ALL), QuestReject::DEAD, "완료 — 쓰러짐 + 거래 → 쓰러짐 먼저"); }
        { CQuestLog log = LogWith10Ready(f); QuestAsker w; w.bagLocked = true;
          Expect(QuestRules::CheckComplete(&f.q10, log, w, HAVE_ALL), QuestReject::IN_TRADE, "완료 — 거래 + NPC 없음 → 거래 먼저"); }
        Expect(QuestRules::CheckComplete(&f.q10, empty, Near(1), HAVE_ALL), QuestReject::NOT_GIVER, "완료 — 주는 NPC(1)에게 완료 → 끝내는 NPC 가 아님");
        { CQuestLog log; log.Begin(10);
          Expect(QuestRules::CheckComplete(&f.q10, log, Near(2), HAVE_NONE), QuestReject::NOT_DONE, "완료 — 덜 잡음 + 덜 모음 → 덜 잡음 먼저"); }
        { CQuestLog log = LogWith10Ready(f);
          Expect(QuestRules::CheckComplete(&f.q10, log, Near(2), HAVE_ALL), QuestReject::COUNT, "완료 — 통과"); }

        Expect(QuestRules::CheckAbandon(empty, 10), QuestReject::NOT_ACTIVE, "포기 — 안 받은 퀘스트");
        { CQuestLog log; log.Begin(10);
          Expect(QuestRules::CheckAbandon(log, 10), QuestReject::COUNT, "포기 — 진행 중 통과"); }
    }

    // ③ 진행 줄 바꾸기
    void TestLog()
    {
        const Fixture f;

        // 한 번짜리 — 끝내면 DONE · 다시 못 받음 · 선행으로 인정
        {
            CQuestLog log = LogWith10Ready(f);
            log.Finish(10, false);
            const QuestProgress* p = log.Find(10);
            Check(p != nullptr && p->state == QuestState::DONE && p->doneCount == 0 && p->progress[0] == 0, "한 번짜리 완료 → DONE · 끝낸 횟수 0 · 센 수 0");
            Check(log.ActiveCount() == 0 && log.HasFinished(10), "완료 뒤 진행 0 · 끝낸 것으로 인정");
            Expect(QuestRules::CheckAccept(&f.q10, log, Near(1)), QuestReject::ALREADY, "한 번짜리 다시 받기");
            Expect(QuestRules::CheckAccept(&f.q11, log, Near(1)), QuestReject::COUNT, "선행 10 을 끝낸 뒤 11 받기");
        }
        // 반복 — 끝내면 NONE · 끝낸 횟수 +1 · 다시 받으면 끝낸 횟수 그대로
        {
            CQuestLog log;
            log.Begin(12);
            log.Finish(12, true);
            const QuestProgress* p = log.Find(12);
            Check(p != nullptr && p->state == QuestState::NONE && p->doneCount == 1, "반복 완료 → NONE · 끝낸 횟수 1");
            Expect(QuestRules::CheckAccept(&f.q12, log, Near(1)), QuestReject::COUNT, "반복 다시 받기");
            log.Begin(12);
            p = log.Find(12);
            Check(p->state == QuestState::ACTIVE && p->doneCount == 1, "다시 받아도 끝낸 횟수 1 그대로");
            Check(log.HasFinished(12), "반복을 한 번 끝냈으면 선행으로 인정");
        }
        // 포기 — NONE · 센 수 버림 · 진행 목록에서 빠짐(받은 순서는 남은 것끼리 그대로)
        {
            CQuestLog log;
            log.Begin(10); log.Begin(11); log.Begin(12);
            QuestRules::CountKill(log, 101, [&](int32_t id) { return f.Find(id); });
            log.Abandon(11);
            const QuestProgress* p = log.Find(11);
            Check(p != nullptr && p->state == QuestState::NONE && p->progress[0] == 0, "포기 → NONE · 센 수 0");
            Check(log.ActiveCount() == 2 && log.ActiveIds()[0] == 10 && log.ActiveIds()[1] == 12, "포기 뒤 진행 목록 10 · 12(받은 순)");
            Check(log.Find(10)->progress[0] == 1, "다른 퀘스트의 센 수는 그대로");
        }
        // 불러오기 — 표시 안 켬 · 같은 번호 두 번 거절 · 진행 줄은 진행 목록에
        {
            CQuestLog log;
            QuestProgress a; a.questId = 10; a.state = QuestState::ACTIVE; a.progress[0] = 2;
            QuestProgress b; b.questId = 12; b.state = QuestState::NONE; b.doneCount = 7;
            Check(log.Load(a) && log.Load(b), "불러오기 두 줄");
            Check(!log.Load(a), "같은 번호 두 번 → 거절");
            Check(!log.HasChanges() && !log.HasUnsaved(), "불러오기는 바뀐 줄 표시를 안 켠다");
            Check(log.ActiveCount() == 1 && log.ActiveIds()[0] == 10, "불러온 진행 줄 → 진행 목록");
            Check(log.HasFinished(12) && log.RowCount() == 2, "불러온 반복 끝낸 횟수 7 → 선행 인정");
        }
        // 바뀐 줄 표시 두 벌 — 화면용은 보내며 지우고, 저장용은 실으며 가져가고 실패하면 되돌린다
        {
            CQuestLog log;
            log.Begin(10); log.Begin(12);
            int sent = 0;
            log.TakeChanges([&](const QuestProgress&) { ++sent; });
            Check(sent == 2 && !log.HasChanges(), "화면용 — 받은 두 줄을 한 번씩 · 그 뒤 비움");
            QuestRules::CountKill(log, 999, [&](int32_t id) { return f.Find(id); });
            Check(!log.HasChanges(), "아무 목표도 아닌 몬스터 → 바뀐 줄 없음");
            std::vector<QuestProgress> rows;
            log.TakeUnsaved(rows);
            Check(rows.size() == 2 && !log.HasUnsaved(), "저장용 — 두 줄을 가져감 · 그 뒤 비움");
            log.MarkUnsaved(rows);
            std::vector<QuestProgress> again;
            log.TakeUnsaved(again);
            Check(again.size() == 2, "저장 실패 회신 → 두 줄이 다시 실림");
        }
    }

    // ④ 처치 세기
    void TestCountKill()
    {
        const Fixture f;
        const auto find = [&](int32_t id) { return f.Find(id); };

        {
            CQuestLog log;
            Check(!QuestRules::CountKill(log, 101, find), "진행 중 없음 → 안 셈");
        }
        {
            CQuestLog log;
            log.Begin(10); log.Begin(11);
            Check(QuestRules::CountKill(log, 101, find), "멧돼지 → 두 퀘스트가 같이 셈");
            Check(log.Find(10)->progress[0] == 1 && log.Find(11)->progress[0] == 1, "10 · 11 각 1");
            QuestRules::CountKill(log, 101, find);
            QuestRules::CountKill(log, 101, find);
            Check(log.Find(10)->progress[0] == 3 && log.Find(11)->progress[0] == 1, "11 은 목표 1 에서 멈춤 · 10 은 3");
            Check(!QuestRules::CountKill(log, 101, find), "둘 다 다 셌으면 안 오름(false)");
            Check(log.Find(10)->progress[0] == 3, "목표 3 에서 멈춤");
            Check(log.Find(10)->progress[1] == 0, "COLLECT 칸은 처치로 안 셈");
            Check(!QuestRules::CountKill(log, 102, find), "목표가 아닌 몬스터 → 안 셈");
        }
        {
            CQuestLog log;
            log.Begin(10);
            log.Begin(77);   // 표에서 사라진 퀘스트(진행만 남음)
            Check(QuestRules::CountKill(log, 101, find) && log.Find(77)->progress[0] == 0, "표에 없는 진행 줄은 건너뛰고 나머지는 셈");
        }
        {
            CQuestLog log;
            log.Begin(12);
            log.Abandon(12);
            Check(!QuestRules::CountKill(log, 102, find), "포기한 퀘스트 → 안 셈");
        }
    }
}

int main()
{
    TestReasons();
    TestOrderAndPass();
    TestLog();
    TestCountKill();
    return TestHelp::Finish("quest_rule_test");
}
