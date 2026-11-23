#include "QuestTable.h"

#if USE_QUEST

#include <unordered_set>

#include <Common/ErrorLog.h>

#include <Data/GameDataCsv.h>
#include "NpcTable.h"       // 주는 · 끝내는 NPC · 대사 말머리 번호 대조
#include "MonsterTable.h"   // KILL 목표의 몬스터 번호 대조
#include "ItemTable.h"      // COLLECT 목표 · 아이템 보상 번호 · 담는 자리 · 쌓임 한도 대조
#include "LevelTable.h"     // minLevel 을 만렙과 대조
#include <Protocol/Protocol.h>   // 와이어 칸 수 · 번호 폭과 표 상한 대조(아래 static_assert)

// 표 상한이 와이어에 들어가는가 — 진행 패킷 progress 칸 수 · questId(u16) · progress(u16)
static_assert(QuestDef::MAX_GOALS == QUEST_GOAL_SLOTS, "목표 칸 수 — QuestDef 와 S2C_QUEST_STATE progress 칸 수가 같아야 한다(DB progress1~3 도)");
static_assert(CQuestTable::MAX_QUEST_ID <= UINT16_MAX, "questId 는 와이어 u16 에 들어가야 한다");
static_assert(CQuestTable::MAX_GOAL_COUNT <= UINT16_MAX, "목표 수는 와이어 progress u16 에 들어가야 한다");

using GameDataCsv::DataLine;
using GameDataCsv::ReadDataLines;
using GameDataCsv::SplitCsv;
using GameDataCsv::ParseInt;

namespace
{
    constexpr size_t QUEST_CELLS  = 20;   // questId … rewardItemCount — 머리줄과 같은 수
    constexpr size_t DIALOG_CELLS = 5;    // questId, stage, page, speaker, text — text 는 줄 끝까지(쉼표가 들어가면 칸이 더 생긴다)

    // 목표 종류 글자 → enum. 빈 칸 = 빈 목표. 모르는 글자면 false
    bool ParseGoalKind(const std::string& s, QuestGoalKind& out)
    {
        if (s.empty())        { out = QuestGoalKind::NONE;    return true; }
        if (s == "KILL")      { out = QuestGoalKind::KILL;    return true; }
        if (s == "COLLECT")   { out = QuestGoalKind::COLLECT; return true; }
        if (s == "TALK")      { out = QuestGoalKind::TALK;    return true; }
        return false;
    }

    // 대사 단계 — OFFER(받기 전) · PROGRESS(진행 중) · DONE(끝낼 때). 색인으로 쓴다
    constexpr int32_t STAGE_COUNT = 3;
    int32_t ParseStage(const std::string& s)
    {
        if (s == "OFFER")    return 0;
        if (s == "PROGRESS") return 1;
        if (s == "DONE")     return 2;
        return -1;
    }
    const char* const STAGE_NAME[STAGE_COUNT] = { "OFFER", "PROGRESS", "DONE" };

    // 칸 쪼개기 + 줄 끝 쉼표 뒤의 빈 칸 — SplitCsv(getline)는 "a,b," 를 두 칸으로 쪼갠다. 퀘스트 표는 칸 수를 딱 맞게 보므로(중간 칸 빠뜨림을 잡으려고)
    //   마지막 칸(rewardItemCount)을 비운 줄이 「칸이 19개」로 거절되지 않게 빈 칸 하나를 채운다
    void SplitKeepLast(const std::string& line, std::vector<std::string>& out)
    {
        SplitCsv(line, out);
        const size_t e = line.find_last_not_of(" \t\r\n");
        if (e != std::string::npos && line[e] == ',')
            out.emplace_back();
    }

    // 빈 칸은 0 으로 읽는 정수 — 빈 목표의 번호 · 수 · 비운 보상 칸
    bool ParseIntOrZero(const std::string& s, int64_t& out)
    {
        if (s.empty()) { out = 0; return true; }
        return ParseInt(s, out);
    }
}

bool CQuestTable::Load(const std::string& questPath, const std::string& dialogPath,
                       const CNpcTable& npcs, const CMonsterTable& monsters, const CItemTable& items, const CLevelTable& levels)
{
    _rows.clear();
    _index.clear();
    _dialogPages = 0;

    if (!LoadQuests(questPath, npcs, monsters, items, levels))
        return false;
    // ★ 표를 다 읽은 "뒤" — 선행 번호가 뒤쪽 줄을 가리켜도 된다
    if (!CheckPrev())
        return false;
    if (!LoadDialog(dialogPath, npcs))
        return false;

    SLOG_INFO("[QuestTable] {} — 퀘스트 {}개 · 대사 {}장({})", questPath, _rows.size(), _dialogPages, dialogPath);
    return true;
}

bool CQuestTable::LoadQuests(const std::string& path, const CNpcTable& npcs, const CMonsterTable& monsters, const CItemTable& items, const CLevelTable& levels)
{
    std::vector<DataLine> lines;
    if (!ReadDataLines(path, lines))
    {
        SLOG_ERROR("[QuestTable] 파일을 못 엽니다: {}", path);
        return false;
    }
    // 값 줄 0 은 된다 — 퀘스트 없는 세계(그러면 대사 표도 값 줄이 없어야 한다 — 없는 퀘스트 번호라 아래 ⒂ 에서 걸린다)

    std::vector<std::string> cell;
    for (const DataLine& dl : lines)
    {
        SplitKeepLast(dl.text, cell);
        if (cell.size() != QUEST_CELLS)
        {
            SLOG_ERROR("[QuestTable] {}줄: 칸이 {}개입니다 — {}개여야 합니다(questId … rewardItemCount · 이름에 쉼표 금지)", dl.fileLine, cell.size(), QUEST_CELLS);
            return false;
        }

        // 숫자 칸 — 이름(1) · 목표 종류(7 · 10 · 13)를 뺀 전부. 목표 번호 · 수와 보상 칸은 비워도 된다(0)
        int64_t v[QUEST_CELLS] = {};
        bool numOk = true;
        for (size_t i = 0; i < QUEST_CELLS; ++i)
        {
            if (i == 1 || i == 7 || i == 10 || i == 13)
                continue;
            const bool mayBeEmpty = i >= 8;   // 목표 번호 · 수(8 · 9 · 11 · 12 · 14 · 15)와 보상(16~19)
            if (!(mayBeEmpty ? ParseIntOrZero(cell[i], v[i]) : ParseInt(cell[i], v[i])))
                numOk = false;
        }
        if (!numOk)
        {
            SLOG_ERROR("[QuestTable] {}줄: 숫자여야 하는 칸이 숫자가 아닙니다 — \"{}\"", dl.fileLine, dl.text);
            return false;
        }

        QuestDef q;
        q.fileLine = dl.fileLine;

        // ⑴ 퀘스트 번호 — 1 이상 · 상한 이하 · 두 줄 금지. 번호가 곧 색인이다
        if (v[0] < 1 || v[0] > MAX_QUEST_ID)
        {
            SLOG_ERROR("[QuestTable] {}줄: 퀘스트 번호 {} 는 1~{} 여야 합니다", dl.fileLine, v[0], MAX_QUEST_ID);
            return false;
        }
        q.questId = static_cast<int32_t>(v[0]);
        if (Find(q.questId) != nullptr)
        {
            SLOG_ERROR("[QuestTable] {}줄: 퀘스트 {} 줄이 둘입니다", dl.fileLine, q.questId);
            return false;
        }

        // ⑵ 이름 — 비우지 않는다(웹 퀘스트 창 · 추적 줄의 제목)
        q.name = cell[1];
        if (q.name.empty())
        {
            SLOG_ERROR("[QuestTable] {}줄: 퀘스트 {} 의 이름이 비었습니다", dl.fileLine, q.questId);
            return false;
        }

        // ⑶ 주는 · 끝내는 NPC — NPC 표에 있다
        for (const int idx : { 2, 3 })
        {
            if (v[idx] <= 0 || v[idx] > CNpcTable::MAX_NPC_ID || npcs.Find(static_cast<int32_t>(v[idx])) == nullptr)
            {
                SLOG_ERROR("[QuestTable] {}줄: {} {} 가 NPC 표(NpcTable.csv)에 없습니다 (퀘스트 {})",
                           dl.fileLine, idx == 2 ? "주는 NPC(giverNpcId)" : "끝내는 NPC(turnInNpcId)", v[idx], q.questId);
                return false;
            }
        }
        q.giverNpcId  = static_cast<int32_t>(v[2]);
        q.turnInNpcId = static_cast<int32_t>(v[3]);

        // ⑷ 레벨 — 1 ~ 만렙(만렙보다 높으면 아무도 못 받는다)
        if (v[4] < 1 || v[4] > levels.MaxLevel())
        {
            SLOG_ERROR("[QuestTable] {}줄: minLevel {} 는 1~{}(레벨 표 만렙) 여야 합니다 (퀘스트 {})", dl.fileLine, v[4], levels.MaxLevel(), q.questId);
            return false;
        }
        q.minLevel = static_cast<int32_t>(v[4]);

        // ⑸ 선행 — 0 이상 · 자기 자신 금지(있는 번호인가 · 고리는 다 읽은 뒤 CheckPrev)
        if (v[5] < 0 || v[5] > MAX_QUEST_ID || v[5] == v[0])
        {
            SLOG_ERROR("[QuestTable] {}줄: prevQuestId {} — 0(선행 없음)이거나 다른 퀘스트 번호(1~{})여야 합니다 (퀘스트 {})", dl.fileLine, v[5], MAX_QUEST_ID, q.questId);
            return false;
        }
        q.prevQuestId = static_cast<int32_t>(v[5]);

        // ⑹ 반복 — 0(한 번만) · 1(끝낸 뒤 다시 받기)
        if (v[6] != 0 && v[6] != 1)
        {
            SLOG_ERROR("[QuestTable] {}줄: repeat {} 는 0 · 1 이어야 합니다 (퀘스트 {})", dl.fileLine, v[6], q.questId);
            return false;
        }
        q.repeat = v[6] == 1;

        // ⑺~⑽ 목표 셋 — 헤더 [목표 셋]
        bool talkSeen = false;
        for (int32_t g = 0; g < QuestDef::MAX_GOALS; ++g)
        {
            const size_t kc = 7 + static_cast<size_t>(g) * 3;   // 종류 칸 · 번호 칸 = +1 · 수 칸 = +2
            QuestGoal goal;
            // ⑺ 종류 글자
            if (!ParseGoalKind(cell[kc], goal.kind))
            {
                SLOG_ERROR("[QuestTable] {}줄: 목표 {} 종류 \"{}\" — KILL · COLLECT · TALK 이거나 비워야 합니다 (퀘스트 {})", dl.fileLine, g + 1, cell[kc], q.questId);
                return false;
            }
            const int64_t id = v[kc + 1], count = v[kc + 2];
            // ⑻ 앞에서부터 채움 — 목표 1 은 꼭 · 빈 목표 뒤에 목표 금지 · 빈 목표는 번호 · 수도 비움
            if (goal.kind == QuestGoalKind::NONE)
            {
                if (g == 0 || id != 0 || count != 0)
                {
                    SLOG_ERROR("[QuestTable] {}줄: 목표 {} — {} (퀘스트 {})", dl.fileLine, g + 1,
                               g == 0 ? "목표 1 은 비울 수 없습니다" : "종류가 빈 목표는 번호 · 수도 비워야 합니다", q.questId);
                    return false;
                }
                continue;
            }
            if (q.goalCount != g)
            {
                SLOG_ERROR("[QuestTable] {}줄: 목표 {} — 빈 목표 뒤에 목표가 있습니다(앞에서부터 채웁니다) (퀘스트 {})", dl.fileLine, g + 1, q.questId);
                return false;
            }
            // ⑼ TALK — 번호 · 수 비움 · 주는 NPC 와 끝내는 NPC 가 달라야 뜻이 있다(같으면 받자마자 끝난다) · 한 퀘스트에 하나
            if (goal.kind == QuestGoalKind::TALK)
            {
                if (id != 0 || count != 0 || q.giverNpcId == q.turnInNpcId || talkSeen)
                {
                    SLOG_ERROR("[QuestTable] {}줄: 목표 {} TALK — 번호 · 수를 비우고, 주는 NPC 와 끝내는 NPC 가 달라야 하고, 한 퀘스트에 하나입니다 (퀘스트 {})",
                               dl.fileLine, g + 1, q.questId);
                    return false;
                }
                talkSeen = true;
            }
            else
            {
                // ⑽ KILL · COLLECT — 수 1 ~ 와이어 상한 · 번호가 그 표에 있다 · COLLECT 는 돈 줄 금지(돈은 가방 칸이 아니라 세어 뺄 수 없다)
                if (count < 1 || count > MAX_GOAL_COUNT)
                {
                    SLOG_ERROR("[QuestTable] {}줄: 목표 {} 수 {} 는 1~{} 여야 합니다 (퀘스트 {})", dl.fileLine, g + 1, count, MAX_GOAL_COUNT, q.questId);
                    return false;
                }
                if (goal.kind == QuestGoalKind::KILL)
                {
                    if (id <= 0 || id > CMonsterTable::MAX_MONSTER_ID || monsters.Find(static_cast<int32_t>(id)) == nullptr)
                    {
                        SLOG_ERROR("[QuestTable] {}줄: 목표 {} KILL 몬스터 {} 가 몬스터 표(MonsterTable.csv)에 없습니다 (퀘스트 {})", dl.fileLine, g + 1, id, q.questId);
                        return false;
                    }
                }
                else
                {
                    const ItemDef* def = (id > 0 && id <= CItemTable::MAX_ITEM_ID) ? items.Find(static_cast<int32_t>(id)) : nullptr;
                    if (def == nullptr || def->store == ItemStore::MONEY)
                    {
                        SLOG_ERROR("[QuestTable] {}줄: 목표 {} COLLECT 아이템 {} — {} (퀘스트 {})", dl.fileLine, g + 1, id,
                                   def == nullptr ? "아이템 표(ItemTable.csv)에 없습니다" : "돈 줄입니다(돈은 모아 올 물건이 아니다)", q.questId);
                        return false;
                    }
                }
                // ⑽-나 같은 목표 두 번 금지 — 같은 몬스터 KILL 둘이면 한 마리가 두 칸에 다 세이고, 같은 물건 COLLECT 둘이면
                //   완료 판정은 칸마다 따로 「가방에 N 개 있나」를 봐 통과하는데 빼기는 두 칸 몫을 다 빼려 해 모자란다(Q-3 에서 막음)
                for (int k = 0; k < g; ++k)
                {
                    if (q.goals[k].kind == goal.kind && q.goals[k].id == static_cast<int32_t>(id))
                    {
                        SLOG_ERROR("[QuestTable] {}줄: 목표 {} 가 목표 {} 와 같습니다({} {}) — 수를 한 목표에 합칠 것 (퀘스트 {})",
                                   dl.fileLine, g + 1, k + 1, cell[kc], id, q.questId);
                        return false;
                    }
                }
            }
            goal.id    = static_cast<int32_t>(id);
            goal.count = static_cast<int32_t>(count);
            q.goals[g] = goal;
            ++q.goalCount;
        }

        // ⑾ 경험치 · 돈 보상 — 0 이상 · 돈은 땅 한 무더기 상한 이하(들 수 있는 돈을 넘으면 발밑 땅에 그 사람 것으로 한 무더기 — 방 보상과 같은 길 · CQuestSystem)
        if (v[16] < 0 || v[17] < 0 || v[17] > CItemTable::MAX_MONEY_STACK)
        {
            SLOG_ERROR("[QuestTable] {}줄: rewardExp {} · rewardMoney {} — 0 이상 · 돈은 {} 이하여야 합니다 (퀘스트 {})",
                       dl.fileLine, v[16], v[17], CItemTable::MAX_MONEY_STACK, q.questId);
            return false;
        }
        // ⑾-나 돈 보상이 있으면 아이템 표에 돈 줄이 있고 그 한 무더기 한도(maxStack) 이하 — 넘친 돈을 땅에 놓을 번호 · 한 무더기가 그 줄이다(Q-3 에서 더함)
        if (v[17] > 0)
        {
            const ItemDef* money = items.Find(items.MoneyItemId());
            if (money == nullptr || v[17] > money->maxStack)
            {
                SLOG_ERROR("[QuestTable] {}줄: rewardMoney {} — {} (퀘스트 {})", dl.fileLine, v[17],
                           money == nullptr ? std::string("아이템 표에 돈(money) 줄이 없습니다") : "돈 줄 한 무더기 한도 " + std::to_string(money->maxStack) + " 를 넘습니다",
                           q.questId);
                return false;
            }
        }
        q.rewardExp   = v[16];
        q.rewardMoney = v[17];

        // ⑿ 아이템 보상 — 번호 0 이면 개수도 0 · 아니면 표에 있고 돈 줄이 아니고(돈은 rewardMoney) 1 ~ 그 아이템 쌓임 한도(한 칸에 들어간다)
        const int64_t rid = v[18], rcount = v[19];
        if (rid == 0)
        {
            if (rcount != 0)
            {
                SLOG_ERROR("[QuestTable] {}줄: rewardItemId 가 0 인데 rewardItemCount 가 {} 입니다 (퀘스트 {})", dl.fileLine, rcount, q.questId);
                return false;
            }
        }
        else
        {
            const ItemDef* def = (rid > 0 && rid <= CItemTable::MAX_ITEM_ID) ? items.Find(static_cast<int32_t>(rid)) : nullptr;
            if (def == nullptr || def->store == ItemStore::MONEY || rcount < 1 || rcount > def->maxStack)
            {
                SLOG_ERROR("[QuestTable] {}줄: 아이템 보상 {} × {} — 아이템 표에 있고 · 돈 줄이 아니고(돈은 rewardMoney) · 개수 1~쌓임 한도여야 합니다 (퀘스트 {})",
                           dl.fileLine, rid, rcount, q.questId);
                return false;
            }
        }
        q.rewardItemId    = static_cast<int32_t>(rid);
        q.rewardItemCount = static_cast<int32_t>(rcount);

        if (static_cast<int32_t>(_index.size()) <= q.questId)
            _index.resize(static_cast<size_t>(q.questId) + 1, 0);
        _rows.push_back(q);
        _index[static_cast<size_t>(q.questId)] = static_cast<int32_t>(_rows.size());
    }
    return true;
}

bool CQuestTable::CheckPrev() const
{
    for (const QuestDef& q : _rows)
    {
        // ⒀ 선행이 있는 번호인가 · 고리가 돌지 않나 — 선행을 따라가며 센다. 퀘스트 수보다 길게 이어지면 돈다
        if (q.prevQuestId == 0)
            continue;
        if (Find(q.prevQuestId) == nullptr)
        {
            SLOG_ERROR("[QuestTable] {}줄: 선행 퀘스트 {} 가 표에 없습니다 (퀘스트 {})", q.fileLine, q.prevQuestId, q.questId);
            return false;
        }
        int32_t steps = 0;
        for (const QuestDef* p = Find(q.prevQuestId); p != nullptr; p = p->prevQuestId == 0 ? nullptr : Find(p->prevQuestId))
        {
            if (p->questId == q.questId || ++steps > static_cast<int32_t>(_rows.size()))
            {
                SLOG_ERROR("[QuestTable] {}줄: 선행 고리가 돕니다 — 퀘스트 {} 가 자기 선행의 선행에 있습니다(아무도 못 받는다)", q.fileLine, q.questId);
                return false;
            }
        }
    }
    return true;
}

bool CQuestTable::LoadDialog(const std::string& path, const CNpcTable& npcs)
{
    std::vector<DataLine> lines;
    if (!ReadDataLines(path, lines))
    {
        SLOG_ERROR("[QuestDialog] 파일을 못 엽니다: {}", path);
        return false;
    }

    // 퀘스트 자리(_rows 순서)마다 단계별로 본 장 번호의 최댓값 · 장 수 — 빈틈이 없으면 둘이 같다
    std::vector<int32_t> maxPage(_rows.size() * STAGE_COUNT, 0), pages(_rows.size() * STAGE_COUNT, 0);
    std::unordered_set<uint64_t> seen;   // (퀘스트 자리 · 단계, 장) — 같은 장 두 줄을 그 줄에서 잡는다
    std::vector<std::string> cell;
    for (const DataLine& dl : lines)
    {
        SplitKeepLast(dl.text, cell);
        // ⒁ 칸 — 다섯 이상(대사에 쉼표가 있으면 더 생긴다 — 서버는 다섯째부터를 안 읽는다) · 대사 비움 금지
        if (cell.size() < DIALOG_CELLS || cell[4].empty())
        {
            SLOG_ERROR("[QuestDialog] {}줄: 칸이 {}개이거나 대사(text)가 비었습니다 — questId,stage,page,speaker,text", dl.fileLine, cell.size());
            return false;
        }
        int64_t qid = 0, page = 0, speaker = 0;
        if (!ParseInt(cell[0], qid) || !ParseInt(cell[2], page) || !ParseInt(cell[3], speaker))
        {
            SLOG_ERROR("[QuestDialog] {}줄: questId · page · speaker 가 숫자가 아닙니다 — \"{}\"", dl.fileLine, dl.text);
            return false;
        }
        // ⒂ 퀘스트 번호 · 단계 · 장 · 말머리 — 퀘스트 표에 있다 · OFFER · PROGRESS · DONE · 1 이상 · 0(나) 이거나 NPC 표에 있다
        const QuestDef* q = (qid >= 1 && qid <= MAX_QUEST_ID) ? Find(static_cast<int32_t>(qid)) : nullptr;
        const int32_t stage = ParseStage(cell[1]);
        const bool speakerOk = speaker == 0 || (speaker > 0 && speaker <= CNpcTable::MAX_NPC_ID && npcs.Find(static_cast<int32_t>(speaker)) != nullptr);
        if (q == nullptr || stage < 0 || page < 1 || page > MAX_GOAL_COUNT || !speakerOk)
        {
            SLOG_ERROR("[QuestDialog] {}줄: 퀘스트 {} · 단계 \"{}\" · 장 {} · 말머리 {} — 퀘스트 표에 있는 번호 · OFFER/PROGRESS/DONE · 1 이상 · 0(나) 이거나 NPC 표 번호여야 합니다",
                       dl.fileLine, qid, cell[1], page, speaker);
            return false;
        }
        const size_t at = static_cast<size_t>(_index[static_cast<size_t>(q->questId)] - 1) * STAGE_COUNT + static_cast<size_t>(stage);
        // ⒄-가 같은 장 두 줄 금지 — 어느 줄을 보일지 모른다
        if (!seen.insert((static_cast<uint64_t>(at) << 16) | static_cast<uint64_t>(page)).second)
        {
            SLOG_ERROR("[QuestDialog] {}줄: 퀘스트 {} 의 {} 대사 {}장이 둘입니다", dl.fileLine, q->questId, STAGE_NAME[stage], page);
            return false;
        }
        ++pages[at];
        if (page > maxPage[at])
            maxPage[at] = static_cast<int32_t>(page);
        ++_dialogPages;
    }

    for (size_t r = 0; r < _rows.size(); ++r)
    {
        const QuestDef& q = _rows[r];
        // ⒃ 받기 전 대사(OFFER) 한 장 이상 — 웹이 그 마지막 장에 「받기」 단추를 단다
        if (pages[r * STAGE_COUNT + 0] == 0)
        {
            SLOG_ERROR("[QuestDialog] 퀘스트 {} ({}줄) 의 받기 전 대사(OFFER)가 없습니다 — 한 장 이상 있어야 받을 수 있습니다", q.questId, q.fileLine);
            return false;
        }
        // ⒄-나 장 번호가 1 부터 빈틈없이 — 겹침은 위(⒄-가)에서 막았으니 장 수 = 가장 큰 장 번호면 1 ~ 그 번호가 다 있다
        for (int32_t s = 0; s < STAGE_COUNT; ++s)
        {
            const size_t at = r * STAGE_COUNT + static_cast<size_t>(s);
            if (pages[at] != maxPage[at])
            {
                SLOG_ERROR("[QuestDialog] 퀘스트 {} 의 {} 대사 — 장 {}개 · 가장 큰 장 번호 {} · 장 번호는 1 부터 빈틈없이 매깁니다",
                           q.questId, STAGE_NAME[s], pages[at], maxPage[at]);
                return false;
            }
        }
    }
    return true;
}

const QuestDef* CQuestTable::Find(int32_t questId) const
{
    if (questId <= 0 || questId >= static_cast<int32_t>(_index.size()))
        return nullptr;
    const int32_t at = _index[static_cast<size_t>(questId)];
    return at == 0 ? nullptr : &_rows[static_cast<size_t>(at - 1)];
}

#endif // USE_QUEST
