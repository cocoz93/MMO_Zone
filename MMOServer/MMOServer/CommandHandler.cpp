#include "CommandHandler.h"

#include "SightBroadcaster.h"
#include "MapManager.h"
#include "Zone.h"
#include "Player.h"           // CPlayer · 운영자 표시 · GM 칸 · 체력 컴포넌트 · 가방(Inventory.h — USE_INVENTORY)
#include "PacketBuild.h"      // 머리 쓰기·닫기 · 속도 바뀜(MakeActorSpeed — /gm)
#include "SerialBuffer.h"
#include <Protocol/Protocol.h>
#include <Common/ErrorLog.h>  // SLOG_INFO — /item · /gm · /die 기록
#include <Text/TextUtf.h>     // 대리쌍 가르기(낱말 나누기)
#include <cassert>            // 직렬화 크기 검증
#include <charconv>           // 이름 찾기의 번호 읽기(from_chars — int32 를 넘으면 실패로)
#include <cstring>            // 쓰는 법 찾기(strcmp)
#include "SelfNotifier.h"     // 명령 답(알림 한 줄)
#include "GameMonitor.h"      // 명령 거절 · /gm 켜고 끈 수(_chat)
#include "GameDataFiles.h"    // 아이템 표(/item) · 맵 · 포털 표(/goto)
#include "MapTable.h"         // /goto — 맵 종류(마을 이름)
#include "PortalTable.h"      // /goto — 맵 이름(그 맵으로 들어오는 포털 이름)
#include "EntryHandler.h"     // /goto — 옮기기(GmGotoMap)
#include <unordered_map>      // /goto — 맵 이름 만들기(마을에서 거친 포털 수)
#include <algorithm>          // /goto 몬스터 — 맵마다 넣은 몬스터 거르기(std::find)
#if USE_MONSTER
#include "MonsterTable.h"     // /goto 몬스터 — 몬스터 이름
#include "SpawnRegionTable.h" // /goto 몬스터 — 출현 구역
#include "MonsterManager.h"   // /regen — 존의 몬스터 관리자에 다시 채우기 요청 · /summon — 부르기 요청
#endif
#if USE_COMBAT
#include "StatSystem.h"       // /gm 의 스탯 다시 세우기
#include "CombatSystem.h"     // /die 의 쓰러뜨리기
#endif
#if USE_PARTY
#include "PartyHandler.h"     // /party
#include <Identity/CharacterName.h>
#endif
#if USE_MAIL
#include "MailHandler.h"      // /accmail — 운영자 지급
#endif
#if USE_INVENTORY
#include "ItemHandler.h"
#endif
#if USE_INVENTORY || USE_EXP || USE_MONSTER
#include <Data/GameDataCsv.h> // 채팅 명령 인자를 숫자로 읽는다(표 파서와 같은 규칙 — /item 개수 · /level · /summon 수)
#endif
#if USE_EXP && USE_DB_WORKER
#include "CharacterStore.h"   // /level 로 올렸을 때 틱 끝 저장 요청
#endif
#if USE_QUEST
#include "QuestHandler.h"     // /quest — 채움 · 처음(바꾸기 · 내보내기 · 저장)
#include "QuestSystem.h"      // /quest — 채움 결과(QuestGmFill)
#endif
#include "JobHandler.h"       // /job — 되돌리기 · 바로 그 직업으로(GmSetJob)

using namespace PacketBuild;   // 아래 조립 함수(MakeActorSpeed)가 머리 쓰기·닫기를 이름만으로 부른다

// 채팅 명령 — ChatHandler.cpp 에서 옮김(10-26 · 몸·주석 그대로, 이름 CChatHandler → CCommandHandler · HandleChatCommand → Handle · /die 더함).

// ==========================================================================
// 채팅 명령 — 틀(낱말 나누기 · 표 · 권한 · 거절)은 늘 있고, 명령 줄만 토글을 본다(/item USE_INVENTORY · /gm · /die USE_COMBAT)
// ==========================================================================

namespace
{
    // 채팅(UTF-16) → 낱말들(UTF-8). 한글 인자는 /party 이름 · /accmail 제목 · 본문이 쓴다.
    //   ★ NUL 에서 멈춘다 — 웹·콘솔 클라는 끝에 NUL 을 붙여 보내고(proto.js chat()), RecvChat 의
    //     글자 수는 헤더 크기로 역산해 그 NUL 까지 센다. 안 멈추면 마지막 낱말이 "5\0" 이 되어 숫자로 안 읽힌다.
    //   대리쌍(이모지 같은 BMP 밖 글자 — 두 칸)은 4바이트 한 글자로 옮긴다(/accmail 본문 · mail-plan.md 6절 보내기).
    //   짝 없는 칸은 그 칸 하나를 3바이트로 그대로 둔다 — 받는 쪽(TextUtf::FromUtf8 · CharacterName::FromUtf8)이 대리쌍 영역이라 거절한다.
    void SplitCommandWords(const ChatChar* msg, uint16_t len, std::vector<std::string>& out)
    {
        out.clear();
        std::string cur;
        for (uint16_t i = 0; i < len; ++i)
        {
            const ChatChar c = msg[i];
            if (c == u'\0')
                break;
            if (c == u' ' || c == u'\t')
            {
                if (!cur.empty())
                {
                    out.push_back(cur);
                    cur.clear();
                }
                continue;
            }
            if (c < 0x80)
            {
                cur += static_cast<char>(c);
            }
            else if (c < 0x800)
            {
                cur += static_cast<char>(0xC0 | (c >> 6));
                cur += static_cast<char>(0x80 | (c & 0x3F));
            }
            else if (TextUtf::IsHighSurrogate(c) && i + 1 < len && TextUtf::IsLowSurrogate(msg[i + 1]))
            {
                const uint32_t cp = 0x10000 + ((static_cast<uint32_t>(c) - 0xD800) << 10) + (static_cast<uint32_t>(msg[i + 1]) - 0xDC00);
                cur += static_cast<char>(0xF0 | (cp >> 18));
                cur += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
                cur += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                cur += static_cast<char>(0x80 | (cp & 0x3F));
                ++i;
            }
            else
            {
                cur += static_cast<char>(0xE0 | (c >> 12));
                cur += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
                cur += static_cast<char>(0x80 | (c & 0x3F));
            }
        }
        if (!cur.empty())
            out.push_back(cur);
    }

    // 낱말 [from, to) 를 띄어쓰기 하나로 잇는다 — 여러 낱말 이름(「작은 물약」)을 답에 친 그대로 돌려줄 때
    std::string JoinWords(const std::vector<std::string>& words, size_t from, size_t to)
    {
        std::string out;
        for (size_t i = from; i < to && i < words.size(); ++i)
        {
            if (!out.empty())
                out += ' ';
            out += words[i];
        }
        return out;
    }

    std::string StripSpaces(const std::string& s)
    {
        std::string out;
        out.reserve(s.size());
        for (const char c : s)
            if (c != ' ' && c != '\t')
                out += c;
        return out;
    }

    // ── 이름 찾기 — 명령이 같이 쓰는 한 함수(아이템 · 뒤에 맵 · 몬스터 · 퀘스트 · 직업 — gm-commands-plan.md 1절 · 11-24) ──
    //   위에서부터 먼저 걸린 규칙으로 정한다.
    //    ① 친 글자가 숫자뿐이면 번호로만 본다 — 그 번호가 후보에 있으면 찾음, 없으면 없음(「100」이 이름 일부로 걸리면 안 된다)
    //    ② 띄어쓰기를 지운 이름이 똑같은 것 — 하나면 찾음(「작은물약」 = 「작은 물약」). 둘 이상이면 후보(같은 이름이 두 번호에 붙은 표)
    //    ③ 띄어쓰기를 지운 이름에 친 글자가 들어 있는 것 — 하나면 찾음(「작은」 → 작은 물약) · 둘 이상이면 후보 · 없으면 없음
    //   ②가 ③보다 먼저라 「큰 물약」은 「큰 물약」을 품은 다른 이름이 생겨도 그대로 찾힌다.
    //   한 번호를 이름 둘로 넣을 수 있다(/goto 몬스터 — 「구렁이」와 「구렁이 뱀굴 2층」). 둘째 이름은 exactOnly — ②에만 걸리고 ③에는 안 걸린다.
    //   그래서 한 번호가 후보에 두 번 들지 않는다 — ③에는 첫째 이름만 가고, ②에는 둘 중 하나만 맞는다(두 이름은 서로 다르다).
    //   ③의 「들어 있다」는 UTF-8 바이트로 본다 — 친 글자도 이름도 온전한 UTF-8 이면 글자 중간에서 걸리는 일은 없다(UTF-8 은 글자 첫 바이트와 이음 바이트가 겹치지 않는다).
    enum class NameMatchResult : uint8_t
    {
        FOUND,
        AMBIGUOUS,
        NOT_FOUND,
    };

    struct NameMatch
    {
        NameMatchResult          result   = NameMatchResult::NOT_FOUND;
        bool                     byNumber = false;   // 친 글자가 숫자였다 — 없음 답을 「없는 … 번호」로
        int32_t                  id       = 0;       // FOUND 일 때
        std::vector<std::string> candidates;         // AMBIGUOUS 일 때 — 후보 이름(표를 돈 순서 · 걸린 이름)
        std::vector<int32_t>     candidateIds;       // AMBIGUOUS 일 때 — 후보 번호(candidates 와 같은 순서 — 답에 다른 글자를 붙일 때)
    };

    // forEach(visit) 가 후보마다 visit(번호, 이름[, exactOnly]) 을 부른다 — 표마다 도는 법이 달라 부르는 쪽이 넘긴다.
    template <class ForEach>
    NameMatch FindByName(const std::string& query, ForEach&& forEach)
    {
        NameMatch m;
        const std::string q = StripSpaces(query);
        if (q.empty())
            return m;

        if (q.find_first_not_of("0123456789") == std::string::npos)
        {
            m.byNumber = true;
            int32_t number = 0;
            const auto [end, ec] = std::from_chars(q.data(), q.data() + q.size(), number);
            if (ec != std::errc() || end != q.data() + q.size())
                return m;   // int32 를 넘는 숫자 — 그런 번호는 없다
            forEach([&](int32_t id, const std::string&, bool = false)
            {
                if (id == number)
                {
                    m.result = NameMatchResult::FOUND;
                    m.id     = id;
                }
            });
            return m;
        }

        std::vector<std::pair<int32_t, std::string>> exact, part;
        forEach([&](int32_t id, const std::string& name, bool exactOnly = false)
        {
            const std::string n = StripSpaces(name);
            if (n == q)
                exact.emplace_back(id, name);
            else if (!exactOnly && n.find(q) != std::string::npos)
                part.emplace_back(id, name);
        });

        const auto& hits = !exact.empty() ? exact : part;
        if (hits.size() == 1)
        {
            m.result = NameMatchResult::FOUND;
            m.id     = hits[0].first;
        }
        else if (hits.size() > 1)
        {
            m.result = NameMatchResult::AMBIGUOUS;
            for (const auto& h : hits)
            {
                m.candidates.push_back(h.second);
                m.candidateIds.push_back(h.first);
            }
        }
        return m;
    }

    // 후보 답 한 줄 — 「아이템 후보 3개: 작은 물약 · 큰 물약 · 마력 물약」. 넷까지만 적고 나머지는 「외 N개」 —
    //   웹 채팅 한 줄은 넘치면 끝을 「…」로 자른다(live.html fitText) — 길게 적어도 안 보인다.
    std::string CandidatesLine(const char* kind, const NameMatch& m)
    {
        constexpr size_t SHOW = 4;
        std::string line = std::string(kind) + " 후보 " + std::to_string(m.candidates.size()) + "개: ";
        for (size_t i = 0; i < m.candidates.size() && i < SHOW; ++i)
        {
            if (i > 0)
                line += " · ";
            line += m.candidates[i];
        }
        if (m.candidates.size() > SHOW)
            line += " 외 " + std::to_string(m.candidates.size() - SHOW) + "개";
        return line;
    }

    // 맵 이름 — 웹 상태줄과 같은 규칙(live.html mapName · entryName — 판정 #3 · 11-24). 마을(town)은 「마을」, 나머지는 그 맵으로 들어오는 포털 가운데
    //   마을에서 포털을 덜 거쳐 닿는 맵에서 출발하는 것의 이름(포털 표 name 칸 그대로 — 들판 · 들판 2층 · 구렁이 굴(파티)). 거친 수가 같으면 표에서 앞 줄.
    //   이름 끝말(「으로」)로 가르지 않는다 — 웹과 같은 까닭(표 문구를 바꿔도 안 깨지게). 마을에서 못 닿는 맵은 이름이 빈 채 — 번호로만 찾힌다.
    //   웹 mapName 은 방 맵을 「파티 방 N」으로 적지만 여기는 포털 이름을 쓴다 — 「/goto 구렁이」가 「없는 맵」이 아니라 방 맵 거절 답을 받게.
    //   돌려주는 순서 = 맵 표 순서. 명령을 칠 때마다 만든다(맵 17 · 포털 32 줄 — 운영자 명령 한 번에 한 번이라 들고 있지 않는다).
    std::vector<std::pair<int32_t, std::string>> BuildMapNames(const CMapTable& maps, const CPortalTable& portals)
    {
        std::unordered_map<int32_t, int> hops;   // 맵 번호 → 마을에서 거친 포털 수
        std::vector<int32_t> frontier;
        for (const MapDef& m : maps.All())
            if (m.kind == MapKind::TOWN)
            {
                hops.emplace(ToInt(m.mapId), 0);
                frontier.push_back(ToInt(m.mapId));
            }
        while (!frontier.empty())   // 너비 우선 — 한 단계씩
        {
            std::vector<int32_t> next;
            for (const int32_t from : frontier)
            {
                const int fromHops = hops.at(from);
                for (const PortalDef& pt : portals.All())
                    if (ToInt(pt.mapId) == from && hops.emplace(ToInt(pt.targetMapId), fromHops + 1).second)
                        next.push_back(ToInt(pt.targetMapId));
            }
            frontier.swap(next);
        }

        std::unordered_map<int32_t, std::pair<int, const std::string*>> entry;   // 맵 번호 → (출발 맵의 거친 수 · 포털 이름)
        for (const PortalDef& pt : portals.All())
        {
            const auto h = hops.find(ToInt(pt.mapId));
            if (h == hops.end())
                continue;
            const auto cur = entry.find(ToInt(pt.targetMapId));
            if (cur == entry.end() || h->second < cur->second.first)
                entry[ToInt(pt.targetMapId)] = { h->second, &pt.name };
        }

        std::vector<std::pair<int32_t, std::string>> out;
        for (const MapDef& m : maps.All())
        {
            const int32_t id = ToInt(m.mapId);
            const auto    e  = entry.find(id);
            const bool defaultTown = m.mapId == maps.All().front().mapId;
            const std::string fallback = m.kind == MapKind::TOWN ? "마을" : "";
            out.emplace_back(id, defaultTown || e == entry.end() ? fallback : *e->second.second);
        }
        return out;
    }

#if USE_MONSTER
    // /goto 몬스터의 갈 자리 — (몬스터 · 맵) 마다 하나: 출현 구역 표에서 그 맵 그 몬스터의 앞 줄 구역 가운데(GM 명령 조각 5 · 11-24).
    //   한 맵에 같은 몬스터 구역이 여럿이면 앞 줄 하나만 — 「그 몬스터가 나오는 자리」를 보러 가는 것이라 어느 구역이든 된다.
    //   가운데 칸은 막힌 칸이 아니다 — 출현 구역은 막힌 칸에 안 닿게 읽을 때 막는다(CBlockTable::CheckSpawnRegions).
    //   순서 = 맵 표 순서 · 그 맵의 구역 순. 몬스터 표에 있어도 출현 구역이 없는 몬스터(지금 표에서는 뱀 1)는 없다.
    struct MonsterSpot
    {
        int32_t     mapId = 0;
        float       x     = 0.0f;   // 구역 가운데
        float       y     = 0.0f;
        std::string name;           // 몬스터 이름(「반달곰」)
        std::string mapName;        // 그 맵 이름(BuildMapNames — 없으면 빈 채)
    };
    std::vector<MonsterSpot> BuildMonsterSpots(const CMonsterTable& monsters, const CSpawnRegionTable& regions,
                                               const std::vector<std::pair<int32_t, std::string>>& mapNames)
    {
        std::vector<MonsterSpot> out;
        for (const auto& [mapId, mapName] : mapNames)
        {
            std::vector<int32_t> seen;   // 이 맵에서 이미 넣은 몬스터 번호
            for (const SpawnRegion& r : regions.RegionsOf(MapId{ mapId }))
            {
                const MonsterDef* def = monsters.Find(r.monsterId);
                if (def == nullptr || std::find(seen.begin(), seen.end(), r.monsterId) != seen.end())
                    continue;
                seen.push_back(r.monsterId);
                out.push_back({ mapId, (static_cast<float>(r.x0) + static_cast<float>(r.x1)) * 0.5f,
                                (static_cast<float>(r.y0) + static_cast<float>(r.y1)) * 0.5f, def->name, mapName });
            }
        }
        return out;
    }
#endif

}

// 명령 표 — 이름 → 처리 함수 · 쓰는 법 · 쓴 수 지표 칸(if 사슬 금지 — 명령이 늘면 한 줄 더한다).
//   줄마다 그 명령이 기대는 토글을 본다 — 줄이 빠진 빌드에서 그 명령은 「모르는 명령」이다.
//   쓰는 법은 인자 거절 답(ReplyUsage)이 읽는다 — 명령마다 따로 적던 글자를 여기 한 곳으로 모았다(11-24).
const CCommandHandler::Command CCommandHandler::COMMANDS[] =
{
#if USE_INVENTORY
    { "/item",    &CCommandHandler::RunItemCommand,    "/item <이름|번호> [개수 1~9999]",                                      ChatCommand::ITEM    },
#endif
#if USE_COMBAT
    { "/gm",      &CCommandHandler::RunGmCommand,      "/gm (처음 = 운영자 + 강한 몸 · 다시 = 강한 몸 켜고 끄기 — 인자 없음)",      ChatCommand::GM      },
    { "/die",     &CCommandHandler::RunDieCommand,     "/die (그 자리에서 쓰러진다 — 인자 없음)",                               ChatCommand::DIE     },
#endif
#if USE_EXP
    { "/level",   &CCommandHandler::RunLevelCommand,   "/level <레벨> (1 ~ 최고 레벨 · 올리기 · 내리기)",                       ChatCommand::LEVEL   },
#endif
#if USE_PARTY
    { "/party",   &CCommandHandler::RunPartyCommand,   "/party 이름 (다른 존 서버의 사람도 부른다)",                            ChatCommand::PARTY   },
#endif
#if USE_MAIL
    //   /accmail 의 인자 거절 답은 우편 규칙(CMailSystem — MailSystem.cpp 「쓰는 법: /accmail …」)이 따로 낸다. 이 칸은 그 글자에 「· /accmail confirm」을 더해 둔다(명령 목록에 보일 글자)
    { "/accmail", &CCommandHandler::RunAccMailCommand, "/accmail <계정번호|all> <돈> <아이템:개수,…|-> <제목> <본문…> · /accmail confirm", ChatCommand::ACCMAIL },
#endif
#if USE_MONSTER
    { "/goto",    &CCommandHandler::RunGotoCommand,    "/goto <맵 이름|맵 번호|몬스터 이름> (같은 이름 몬스터는 뒤에 맵 이름)",       ChatCommand::GOTO    },
    { "/regen",   &CCommandHandler::RunRegenCommand,   "/regen (지금 맵의 출현 구역을 다 채운다 — 필드 보스 포함 · 인자 없음)",      ChatCommand::REGEN   },
    { "/summon",  &CCommandHandler::RunSummonCommand,  "/summon <이름|번호> [수 1~20] (내 둘레에 · 필드 보스 포함 · 방 보스는 파티 방에서만)", ChatCommand::SUMMON  },
#else
    { "/goto",    &CCommandHandler::RunGotoCommand,    "/goto <맵 이름|맵 번호>",                                              ChatCommand::GOTO    },
#endif
#if USE_QUEST
    { "/quest",   &CCommandHandler::RunQuestCommand,   "/quest <이름|번호> <채움|처음> (채움 = 목표를 다 채운다 · 처음 = 안 받은 상태로)", ChatCommand::QUEST   },
#endif
    { "/job",     &CCommandHandler::RunJobCommand,     "/job [직업 이름|번호] (없으면 안 고른 상태로 — 고르기 창이 다시 뜬다)",       ChatCommand::JOB     },
    // /help 는 토글 밖이라 표가 비는 빌드가 없다 — 그래서 전에 두던 빈 줄(크기 0 배열 막기 · 전투를 끈 빌드)을 뺐다
    { "/help",    &CCommandHandler::RunHelpCommand,    "/help (이 빌드에 있는 명령과 쓰는 법)",                                  ChatCommand::HELP    },
};

void CCommandHandler::ReplyUsage(CPlayer* player, const char* name)
{
    _gameMonitor._chat._commandRejected[static_cast<int>(ChatCommandReject::BAD_ARGS)].Inc();
    for (const Command& c : COMMANDS)
    {
        if (std::strcmp(c.name, name) == 0)
        {
            _selfNotifier.SendSystemMessage(player, std::string("쓰는 법: ") + c.usage);
            return;
        }
    }
    assert(false && "명령 표에 없는 이름으로 쓰는 법을 찾았다");
}

// /help — 이 빌드의 명령 표를 표 순서대로 한 줄씩(줄 = 쓰는 법 칸 그대로). 토글로 빠진 명령은 표에 없으니 답에도 없다.
//   운영자 전용 — 표의 명령이 다 운영자 전용이라, 운영자가 아닌 사람에게 목록을 보여 줘도 쓸 수 있는 것이 없다.
//   ★ 웹 채팅창은 최근 8줄만 남긴다(live.html chatLog) — 명령이 그보다 많으면 위 줄은 웹에서 밀려 안 보인다(와이어로는 다 간다)
void CCommandHandler::RunHelpCommand(CPlayer* player, const std::vector<std::string>& words)
{
    if (words.size() != 1)
    {
        ReplyUsage(player, "/help");
        return;
    }
    for (const Command& c : COMMANDS)
        _selfNotifier.SendSystemMessage(player, c.usage);
}

// /goto <맵 이름|맵 번호|몬스터 이름> — 그 맵으로 · 그 몬스터가 나오는 자리로(GM 명령 조각 4 · 5 · 11-24).
//   이름 → 번호는 여기(이름 찾기 한 함수 · 맵 이름은 BuildMapNames · 몬스터 자리는 BuildMonsterSpots), 옮기기 판정과 옮기기는
//   CEntryHandler::GmGotoMap(존 이동 요청의 운영자 맵 지정과 같은 길). 옮기면 S2C_ZONE_CHANGE_OK 가 먼저 가고 이 답이 뒤에 간다
//   (같은 맵 몬스터는 존 안에서 옮겨 S2C_SYNC_POSITION 이 먼저 — 조각 6).
//   찾는 무더기 = 맵 + 몬스터 자리. 번호 = 맵 번호(몬스터 자리는 음수 번호로 넣어 숫자로는 안 걸린다 — 맵 번호와 안 섞이게).
//   몬스터 자리는 이름 둘로 넣는다 — 몬스터 이름과, 정확히만 걸리는 「몬스터 이름 + 맵 이름」(같은 이름 몬스터 — 구렁이 — 를 맵으로 고르는 길).
void CCommandHandler::RunGotoCommand(CPlayer* player, const std::vector<std::string>& words)
{
    if (words.size() < 2)
    {
        ReplyUsage(player, "/goto");
        return;
    }
    const std::string query = JoinWords(words, 1, words.size());
    const auto names = BuildMapNames(_gameDataFiles.Maps(), _gameDataFiles.Portals());
    const auto mapLabel = [&](int32_t mapId)   // 답에 적을 맵 이름 — 이름이 없는 맵은 「맵 N」
    {
        for (const auto& [id, name] : names)
            if (id == mapId && !name.empty())
                return name;
        return "맵 " + std::to_string(mapId);
    };
#if USE_MONSTER
    const auto spots = BuildMonsterSpots(_gameDataFiles.Monsters(), _gameDataFiles.SpawnRegions(), names);
    const auto spotOf = [&](int32_t id) -> const MonsterSpot* { return id < 0 ? &spots[static_cast<size_t>(-id - 1)] : nullptr; };
#endif
    NameMatch match = FindByName(query, [&](auto&& visit)
    {
        for (const auto& [id, name] : names)
            visit(id, name, false);
#if USE_MONSTER
        for (size_t i = 0; i < spots.size(); ++i)
        {
            const int32_t id = -static_cast<int32_t>(i) - 1;
            visit(id, spots[i].name, false);
            if (!spots[i].mapName.empty())
                visit(id, spots[i].name + spots[i].mapName, true);
        }
#endif
    });

    if (match.result == NameMatchResult::AMBIGUOUS)
    {
        // 후보 글자 — 맵은 맵 이름, 몬스터는 「이름(맵 이름)」(같은 이름 몬스터가 어느 맵 것인지 보이게). 종류가 섞이면 「갈 곳」
        int monstersIn = 0;
        for (size_t i = 0; i < match.candidateIds.size(); ++i)
        {
            const int32_t id = match.candidateIds[i];
#if USE_MONSTER
            if (const MonsterSpot* sp = spotOf(id))
            {
                match.candidates[i] = sp->name + "(" + mapLabel(sp->mapId) + ")";
                ++monstersIn;
                continue;
            }
#endif
            match.candidates[i] = mapLabel(id);
        }
        const char* kind = monstersIn == 0 ? "맵" : monstersIn == static_cast<int>(match.candidateIds.size()) ? "몬스터" : "갈 곳";
        _gameMonitor._chat._commandRejected[static_cast<int>(ChatCommandReject::AMBIGUOUS_NAME)].Inc();
        _selfNotifier.SendSystemMessage(player, CandidatesLine(kind, match));
        return;
    }
    if (match.result == NameMatchResult::NOT_FOUND)
    {
#if USE_MONSTER
        constexpr const char* NOT_FOUND_NAME = "없는 맵 · 몬스터 이름입니다: ";
#else
        constexpr const char* NOT_FOUND_NAME = "없는 맵 이름입니다: ";
#endif
        _gameMonitor._chat._commandRejected[static_cast<int>(ChatCommandReject::UNKNOWN_NAME)].Inc();
        _selfNotifier.SendSystemMessage(player, std::string(match.byNumber ? "없는 맵 번호입니다: " : NOT_FOUND_NAME) + query);
        return;
    }

    // 갈 맵 · 도착 자리 · 답에 적을 이름 — 맵이면 「숲 2층 (맵 9)」, 몬스터면 「덩굴 반달곰 (숲 3층 · 맵 10)」
    int32_t mapId = match.id;
    std::string label = mapLabel(mapId) + " (맵 " + std::to_string(mapId) + ")";
    const CEntryHandler::GmArrival* at = nullptr;
#if USE_MONSTER
    CEntryHandler::GmArrival arrival{};   // at 이 가리킨다 — GmGotoMap 부를 때까지 살아 있어야 한다
    if (const MonsterSpot* sp = spotOf(match.id))
    {
        mapId   = sp->mapId;
        label   = sp->name + " (" + mapLabel(mapId) + " · 맵 " + std::to_string(mapId) + ")";
        arrival = { sp->x, sp->y };
        at      = &arrival;
    }
#endif

    const CEntryHandler::GmGotoResult result = _entryHandler.GmGotoMap(player, MapId{ mapId }, at);
    switch (result)
    {
    case CEntryHandler::GmGotoResult::MOVED:
        SLOG_INFO("[CMD] /goto {} (character={}) -> map {} ({:.1f}, {:.1f})", query, player->_characterId, mapId, player->_x, player->_y);
        _selfNotifier.SendSystemMessage(player, "옮겼습니다: " + label);
        return;
    case CEntryHandler::GmGotoResult::DEAD:
        _gameMonitor._chat._commandRejected[static_cast<int>(ChatCommandReject::DEAD)].Inc();
        _selfNotifier.SendSystemMessage(player, "쓰러진 채로는 옮길 수 없습니다");
        return;
    case CEntryHandler::GmGotoResult::ROOM_MAP:
        _gameMonitor._chat._commandRejected[static_cast<int>(ChatCommandReject::GOTO_REJECTED)].Inc();
        _selfNotifier.SendSystemMessage(player, "파티 방은 /goto 로 못 갑니다(파티로 포털을 지나 들어갈 것): " + label);
        return;
    case CEntryHandler::GmGotoResult::SAME_ZONE:
        _gameMonitor._chat._commandRejected[static_cast<int>(ChatCommandReject::GOTO_REJECTED)].Inc();
        _selfNotifier.SendSystemMessage(player, "이미 그 맵에 있습니다: " + label);
        return;
    case CEntryHandler::GmGotoResult::NO_ZONE:
        _gameMonitor._chat._commandRejected[static_cast<int>(ChatCommandReject::GOTO_REJECTED)].Inc();
        _selfNotifier.SendSystemMessage(player, "들어갈 채널이 없습니다: " + label);
        return;
    case CEntryHandler::GmGotoResult::BAD_SPOT:
        _gameMonitor._chat._commandRejected[static_cast<int>(ChatCommandReject::GOTO_REJECTED)].Inc();
        _selfNotifier.SendSystemMessage(player, "도착 자리가 막힌 칸입니다: " + label);
        return;
    }
}

// /job [직업 이름|번호] — 인자 없음 = 직업을 안 고른 상태로(웹이 고르기 창을 다시 띄운다) · 있으면 바로 그 직업으로(GM 명령 조각 9 · 11-24).
//   직업마다 그림 · 평타 · 기술을 오가며 보려고 넣었다. 바꾸기는 CJobHandler::GmSetJob(되돌리기 + 고르기 그대로 — 「한 번뿐」의 운영자 예외 ·
//   gm-commands-plan.md D2), 여기는 이름 찾기와 답 글자. 토글 없음 — 직업 처리기 · 직업 표가 늘 있다.
void CCommandHandler::RunJobCommand(CPlayer* player, const std::vector<std::string>& words)
{
    const CJobTable& table = _gameDataFiles.Jobs();
    const auto jobName = [&](int32_t jobId) -> std::string
    {
        if (jobId == 0)
            return "없음";
        for (const CJobTable::JobDef& j : table.All())
            if (j.jobId == jobId)
                return j.name;
        return "직업 " + std::to_string(jobId);   // 표를 고쳐 그 줄이 없어진 채 들어온 캐릭터 — 번호로 적는다
    };

    int32_t jobId = 0;
    if (words.size() >= 2)
    {
        const std::string query = JoinWords(words, 1, words.size());
        const NameMatch   match = FindByName(query, [&](auto&& visit)
        {
            for (const CJobTable::JobDef& j : table.All())
                visit(j.jobId, j.name);
        });
        if (match.result == NameMatchResult::AMBIGUOUS)
        {
            _gameMonitor._chat._commandRejected[static_cast<int>(ChatCommandReject::AMBIGUOUS_NAME)].Inc();
            _selfNotifier.SendSystemMessage(player, CandidatesLine("직업", match));
            return;
        }
        if (match.result == NameMatchResult::NOT_FOUND)
        {
            _gameMonitor._chat._commandRejected[static_cast<int>(ChatCommandReject::UNKNOWN_NAME)].Inc();
            _selfNotifier.SendSystemMessage(player, std::string(match.byNumber ? "없는 직업 번호입니다: " : "없는 직업 이름입니다: ") + query);
            return;
        }
        jobId = match.id;
    }

    const int32_t before = player->_job;
    switch (_jobHandler.GmSetJob(player, jobId))
    {
    case JobChoose::OK:
        _selfNotifier.SendSystemMessage(player, "직업 " + jobName(before) + " → " + jobName(jobId));
        return;
    case JobChoose::ALREADY:
        _selfNotifier.SendSystemMessage(player, jobId == 0 ? std::string("이미 직업을 안 고른 상태입니다") : "이미 " + jobName(jobId) + " 입니다");
        return;
    case JobChoose::DEAD:
        _gameMonitor._chat._commandRejected[static_cast<int>(ChatCommandReject::DEAD)].Inc();
        _selfNotifier.SendSystemMessage(player, "쓰러진 채로는 직업을 바꿀 수 없습니다");
        return;
    case JobChoose::BAD_JOB:   // 위 이름 찾기가 표에서 고른 번호다
    case JobChoose::COUNT:
        assert(false && "GmSetJob 이 표에서 찾은 번호에 BAD_JOB · COUNT 를 돌려줄 수는 없다");
        return;
    }
}

void CCommandHandler::Handle(CPlayer* player, const ChatChar* msg, uint16_t len)
{
    CGameMonitor::ChatCounters& counters = _gameMonitor._chat;

    // 명령은 사람이 치는 것이라 드물다 — 할당을 아끼지 않는다
    std::vector<std::string> words;
    SplitCommandWords(msg, len, words);
    const std::string cmd = words.empty() ? std::string("/") : words[0];   // 첫 글자가 '/' 라 비지 않는다

    // /gm 의 운영자 켜기 — 운영자가 아닌 사람의 첫 /gm 이 운영자를 켠다(사용자 결정 11-04 의 /test 를 11-25 「/gm 이랑 /test 통합해줘」로 /gm 하나에 합침).
    //   표 밖인 까닭: 표의 명령은 전부 아래 운영자 검사를 지나는데, 이것은 그 검사를 통과하게 만드는 쪽이다.
    //   켠 뒤에는 아래 표의 /gm 줄로 이어 GM 모드(강한 몸)도 켠다 — 첫 /gm = 운영자 + 강한 몸. 다시 치면 강한 몸만 끄고 운영자는 접속 동안 남는다(같은 줄의 토글).
    //   꺼져 있으면(AllowDevAdmin=0) 이 길을 안 타고 표의 /gm 줄이 「운영자만 쓸 수 있는 명령」으로 거절한다(전투를 끈 빌드는 표에 줄이 없어 「모르는 명령」). 로그인 서버가 붙으면 계정 권한으로 옮긴다.
    if (_allowDevAdmin && cmd == "/gm" && words.size() == 1 && !player->_isAdmin)
    {
        player->_isAdmin = true;
        _selfNotifier.SendAdminOn(player);
        SLOG_INFO("[CMD] /gm -> admin on (actor={}, character={})", player->_actorId, player->_characterId);
#if !USE_COMBAT
        return;   // 강한 몸(GM 모드)은 전투 토글 안이다 — 전투를 끈 빌드의 /gm 은 운영자만 켠다(표에 /gm 줄이 없다)
#endif
    }

    // 명령 표(COMMANDS — 이 파일 위)에서 찾는다.
    //   지금 명령은 전부 운영자 전용이라 권한은 표에서 찾은 뒤 한 번 본다. 누구나 쓰는 명령이 생기면 칸을 더한다.
    const Command* found = nullptr;
    for (const Command& c : COMMANDS)
    {
        if (cmd == c.name)
        {
            found = &c;
            break;
        }
    }

    if (found == nullptr)
    {
        counters._commandRejected[static_cast<int>(ChatCommandReject::UNKNOWN_COMMAND)].Inc();
        _selfNotifier.SendSystemMessage(player, "모르는 명령입니다: " + cmd);
        return;
    }

    if (!player->_isAdmin)
    {
        counters._commandRejected[static_cast<int>(ChatCommandReject::NOT_ADMIN)].Inc();
        _selfNotifier.SendSystemMessage(player, "운영자만 쓸 수 있는 명령입니다: " + cmd);
        return;
    }

    counters._commandUsed[static_cast<int>(found->id)].Inc();
    (this->*(found->run))(player, words);
}

#if USE_PARTY
// /party <이름> — 이름으로 파티에 부른다. 찾기 · 초대 규칙은 월드 서버 몫이다
void CCommandHandler::RunPartyCommand(CPlayer* player, const std::vector<std::string>& words)
{
    char16_t name[CHAR_NAME_MAX_LEN];
    if (words.size() != 2 || !CharacterName::FromUtf8(words[1].data(), words[1].size(), name))
    {
        ReplyUsage(player, "/party");
        return;
    }
    _partyHandler.InviteByName(player, name);
    SLOG_INFO("[CMD] /party {} (character={})", words[1], player->_characterId);
}
#endif

#if USE_MAIL
// /accmail — 운영자의 계정 우편 지급(mail-plan.md 6절 보내기). 인자 검사 · 전 계정 대기 · 보내기 · 답은 우편 처리기 몫이다
//   (답이 서버 간 왕복 뒤에 와서 그때 운영자를 다시 찾아야 하고, 30초 대기도 우편 처리기가 든다). 여기는 표의 입구다.
void CCommandHandler::RunAccMailCommand(CPlayer* player, const std::vector<std::string>& words)
{
    if (!_mailHandler.RunAdminSend(player, words))
        _gameMonitor._chat._commandRejected[static_cast<int>(ChatCommandReject::BAD_ARGS)].Inc();
}
#endif

#if USE_COMBAT
// /gm — GM 모드 켜고 끄기(토글). 값과 저장하지 않는 까닭은 Player.h 의 GM 칸.
//   켜면 속도·최대 체력·공격력을 GM 값으로 바꾸고 체력·마력을 가득 채운다. 끄면 속도를 되돌리고 스탯을 레벨 표로 다시 세운다
//   (체력·마력은 넘는 몫만 깎는다 — RecalcStats refill=false).
//   알림은 레벨업과 같은 셋(체력 본인+주변 · 공격력 본인 · 마력 본인)에 속도(본인+주변)를 더한다 — 남의 화면도 그 속도로 앞질러 그린다.
void CCommandHandler::RunGmCommand(CPlayer* player, const std::vector<std::string>& words)
{
    CGameMonitor::ChatCounters& counters = _gameMonitor._chat;

    if (words.size() != 1)
    {
        ReplyUsage(player, "/gm");
        return;
    }

    // 쓰러진 채 켜면 아래 「가득 채움」이 부활 절차(마을로 보내기 · 부활 방송) 없이 되살린다 — 거절한다.
    //   끄기도 같이 막는다(쓰러진 채로는 상태를 안 바꾼다는 한 줄 규칙 — 부활하면 그때 끄면 된다).
    if (player->_health.IsDead())
    {
        counters._commandRejected[static_cast<int>(ChatCommandReject::DEAD)].Inc();
        _selfNotifier.SendSystemMessage(player, "쓰러진 채로는 GM 모드를 바꿀 수 없습니다");
        return;
    }

    // 속도도 아래 스탯 세우기가 세운다(GM 이면 GM_SPEED · 아니면 바탕 속도 — 속도 버프는 그 위에)
    // 켤 때만 가득 채운다 · 끌 때는 켜기 전 체력 · 마력을 넘지 않게(11-25 — CStatSystem::SetGmMode). 바뀐 체력·공격력·마력은 여기서 표시가 남아
    //   틱 끝 스탯 알림(CStatSync)이 보낸다 — 끌 때 안 바뀐 마력은 안 간다
    _statSystem.SetGmMode(player, !player->_gmMode);
    counters._gmToggled[player->_gmMode ? 1 : 0].Inc();

    // 속도 — 위 스탯 세우기가 값을 세웠지만 틱 끝 스탯 알림(CStatSync)은 속도를 안 싣는다 — 여기서 바로 주변에
    if (CZone* zone = _mapManager.GetZone(player->_zoneId))
        _sightBroadcaster.BroadcastAroundSector(zone, player, MakeActorSpeed(player->_actorId, player->_speed), false);

    SLOG_INFO("[GM] /gm (character={}, player={}) -> {} (speed {}, maxHp {}, attack {})",
              player->_characterId, player->_actorId, player->_gmMode ? "on" : "off",
              player->_speed, player->_health.MaxHp(), player->_attack._attackPower);
    // 웹 채팅창 한 줄(400px)에 값이 다 들어가는 길이로 — 길면 끝이 「…」로 잘려 공격력이 안 보인다(10-16 헤드리스 사진)
    _selfNotifier.SendSystemMessage(player, std::string(player->_gmMode ? "GM 켬" : "GM 끔")
        + " — 속도 " + std::to_string(player->_speed) + " · 체력 " + std::to_string(player->_health.MaxHp())
        + " · 공격력 " + std::to_string(player->_attack._attackPower));
}

// /die — 그 자리에서 쓰러지기(10-26). 쓰러짐이 끝내는 것(거래 · 효과)을 몬스터 없이 바로 보려고 넣었다.
//   맞지 않고 죽는 길(CCombatSystem::Kill) — 죽음 표시 · 걷기 멈춤 · 죽음 계수 · 죽은 목록 · DEATH 방송 · 효과 풀림이 맞아 죽을 때와 같은 한 길이고,
//   부활도 같다(CCombatHandler::TickRespawn 의 부활 대기열). 피해 방송(DAMAGE)은 없다 — 맞은 게 아니라서.
void CCommandHandler::RunDieCommand(CPlayer* player, const std::vector<std::string>& words)
{
    CGameMonitor::ChatCounters& counters = _gameMonitor._chat;

    if (words.size() != 1)
    {
        ReplyUsage(player, "/die");
        return;
    }

    if (player->_health.IsDead())
    {
        counters._commandRejected[static_cast<int>(ChatCommandReject::DEAD)].Inc();
        _selfNotifier.SendSystemMessage(player, "이미 쓰러져 있습니다");
        return;
    }

    // CChatHandler::RecvChat 은 존을 찾은 뒤에만 명령을 넘긴다 — 없을 수 없지만 /gm 과 같이 본다
    CZone* zone = _mapManager.GetZone(player->_zoneId);
    if (zone == nullptr)
        return;

    _combatSystem.Kill(zone, player, _frameCount);

    SLOG_INFO("[GM] /die (character={}, player={})", player->_characterId, player->_actorId);
    _selfNotifier.SendSystemMessage(player, "쓰러졌습니다 (/die)");
}
#endif // USE_COMBAT

#if USE_EXP
// /level <레벨> — 레벨을 그 값으로(올리기 · 내리기 · GM 명령 조각 7 · 11-24). 층마다 권장 레벨 · 그 레벨 스탯을 바로 보려고 넣었다.
//   바꾸기는 스탯 규칙(CStatSystem::SetLevel — 올리기는 GainExp 길), 경험치 알림 · 저장 요청은 여기 — 처치 보상(CRewardHandler::GrantKillReward)과 같은 나눔.
//   바뀐 체력 · 공격력 · 방어력 · 마력은 스탯 세우기가 남긴 표시로 틱 끝 스탯 알림(CStatSync)이 보낸다.
//   쓰러져 있어도 받는다 — 올리기는 GainExp 가 쓰러진 사람을 안 채우고(방 보상과 같은 규칙), 내리기는 넘은 몫만 깎아 체력 0 은 0 이다.
void CCommandHandler::RunLevelCommand(CPlayer* player, const std::vector<std::string>& words)
{
    int64_t level = 0;
    if (words.size() != 2 || !GameDataCsv::ParseInt(words[1], level))
    {
        ReplyUsage(player, "/level");
        return;
    }
    // 범위 밖은 쓰는 법이 아니라 범위를 답한다 — 쓰는 법 칸은 고정 글자라 최고 레벨(레벨 표)을 못 싣는다
    const int32_t maxLevel = _gameDataFiles.Level().MaxLevel();
    if (level < 1 || level > maxLevel)
    {
        _gameMonitor._chat._commandRejected[static_cast<int>(ChatCommandReject::BAD_ARGS)].Inc();
        _selfNotifier.SendSystemMessage(player, "레벨은 1 ~ " + std::to_string(maxLevel) + " 입니다: " + words[1]);
        return;
    }
    const int32_t before = player->_level;
    if (level == before)
    {
        _selfNotifier.SendSystemMessage(player, "이미 레벨 " + std::to_string(before) + " 입니다");
        return;
    }

    const bool raised = _statSystem.SetLevel(player, static_cast<int32_t>(level));
    _selfNotifier.SendExp(player);
#if USE_DB_WORKER
    // 올렸으면 이 틱 끝에 저장 — 처치 보상의 레벨업과 같은 길(RewardHandler.cpp). 내린 것은 주기 저장 · 나갈 때 저장이 싣는다
    //   (CCharacterStore::CharRowChanged 가 레벨 · 경험치를 마지막 저장값과 견준다)
    if (raised && _characterStore.IsRunning())
        _characterStore.RequestSave(player, SaveReason::LEVELUP);
#endif

    SLOG_INFO("[GM] /level (character={}, player={}) {} -> {} (exp {}, maxHp {}, attack {})",
              player->_characterId, player->_actorId, before, player->_level,
              player->_exp, player->_health.MaxHp(), player->_attack._attackPower);
    _selfNotifier.SendSystemMessage(player, "레벨 " + std::to_string(before) + " → " + std::to_string(player->_level)
        + " — 체력 " + std::to_string(player->_health.MaxHp()) + " · 공격력 " + std::to_string(player->_attack._attackPower));
}
#endif // USE_EXP

#if USE_MONSTER
// /regen — 지금 존(이 맵 · 이 채널)의 출현 구역을 다 채운다(GM 명령 조각 8 · 11-24). 잡은 필드 보스(리젠 30분)를 바로 다시 보려고 넣었다.
//   깔기는 몬스터 관리자(CMonsterManager::RequestRegenAll — 표시만 세우고 다음 틱의 리젠이 빈 점마다 하나 · 깐 수는 mmo_monster_spawned_total).
//   살아 있는 몬스터는 안 늘어난다 — 점 하나에 하나라서(빈 점만 채운다).
//   방 맵은 거절 — 방은 처음 한 번만 깔고 보스를 잡으면 클리어다(다시 채우면 그 규칙을 건너뛰게 된다).
void CCommandHandler::RunRegenCommand(CPlayer* player, const std::vector<std::string>& words)
{
    if (words.size() != 1)
    {
        ReplyUsage(player, "/regen");
        return;
    }

    // CChatHandler::RecvChat 은 존을 찾은 뒤에만 명령을 넘긴다 — 없을 수 없지만 /die 와 같이 본다
    CZone* zone = _mapManager.GetZone(player->_zoneId);
    if (zone == nullptr)
        return;

    const int32_t mapId = ToInt(zone->GetMapId());
    if (_mapManager.IsRoomMap(zone->GetMapId()))
    {
        _gameMonitor._chat._commandRejected[static_cast<int>(ChatCommandReject::REGEN_REJECTED)].Inc();
        _selfNotifier.SendSystemMessage(player, "파티 방에서는 /regen 을 못 씁니다 (맵 " + std::to_string(mapId) + ")");
        return;
    }

    const int32_t vacant = zone->GetMonsterManager().RequestRegenAll();
    SLOG_INFO("[GM] /regen (character={}, player={}) zone {} map {} vacant {}",
              player->_characterId, player->_actorId, zone->GetZoneId(), mapId, vacant);
    _selfNotifier.SendSystemMessage(player, vacant > 0
        ? "빈 자리 " + std::to_string(vacant) + "곳에 몬스터를 다시 깝니다 (맵 " + std::to_string(mapId) + ")"
        : "빈 자리가 없습니다 (맵 " + std::to_string(mapId) + ")");
}

// /summon <이름|번호> [수] — 내 둘레에 몬스터 부르기(바람 플레이 메모 조각 2 · 11-25 사용자 「gm 키고 원하는 몬스터 소환 보스포함」).
//   이름 · 수 나누기는 /item 과 같다 — 마지막 낱말이 정수이고 앞에 낱말이 둘 이상이면 그것이 수, 아니면 다 이름이고 수는 1.
//   깔기는 몬스터 관리자(CMonsterManager::RequestSummon — 쌓기만 · 다음 틱에 깜). 소환된 것은 출현 구역이 없어 죽으면 다시 안 나온다.
//   방 보스(몬스터 표 boss — 뱀왕)는 파티 방에서만 — 방 밖에서 잡히면 방 클리어 규칙(CCombatHandler::OnDeath 의 방 분기)이 안 타고
//   막타 한 명 보상으로 끝나, 「방 보스 = 방을 끝내는 몬스터」라는 표의 뜻이 흐려진다. 필드 보스(fieldBoss)는 어디서나 된다(때린 사람 각자 보상 — 맵과 무관).
//   같은 이름 몬스터(뱀 1 · 111)는 후보 줄에 번호를 붙인다 — 번호로 다시 치게(/summon 111).
void CCommandHandler::RunSummonCommand(CPlayer* player, const std::vector<std::string>& words)
{
    if (words.size() < 2)
    {
        ReplyUsage(player, "/summon");
        return;
    }
    int64_t count   = 1;
    size_t  nameEnd = words.size();
    int64_t last    = 0;
    if (words.size() >= 3 && GameDataCsv::ParseInt(words.back(), last))
    {
        count   = last;
        nameEnd = words.size() - 1;
    }
    if (count < 1 || count > CMonsterManager::MAX_SUMMON_PER_REQUEST)
    {
        ReplyUsage(player, "/summon");
        return;
    }
    const std::string query = JoinWords(words, 1, nameEnd);

    const CMonsterTable& table = _gameDataFiles.Monsters();
    NameMatch match = FindByName(query, [&](auto&& visit)
    {
        for (int32_t id = 1; id < table.IdEnd(); ++id)
            if (const MonsterDef* d = table.Find(id))
                visit(id, d->name);
    });
    if (match.result == NameMatchResult::AMBIGUOUS)
    {
        for (size_t i = 0; i < match.candidates.size(); ++i)
            match.candidates[i] += "(번호 " + std::to_string(match.candidateIds[i]) + ")";
        _gameMonitor._chat._commandRejected[static_cast<int>(ChatCommandReject::AMBIGUOUS_NAME)].Inc();
        _selfNotifier.SendSystemMessage(player, CandidatesLine("몬스터", match));
        return;
    }
    const MonsterDef* def = match.result == NameMatchResult::FOUND ? table.Find(match.id) : nullptr;
    if (def == nullptr)
    {
        _gameMonitor._chat._commandRejected[static_cast<int>(ChatCommandReject::UNKNOWN_NAME)].Inc();
        _selfNotifier.SendSystemMessage(player, std::string(match.byNumber ? "없는 몬스터 번호입니다: " : "없는 몬스터 이름입니다: ") + query);
        return;
    }

    // CChatHandler::RecvChat 은 존을 찾은 뒤에만 명령을 넘긴다 — 없을 수 없지만 /regen 과 같이 본다
    CZone* zone = _mapManager.GetZone(player->_zoneId);
    if (zone == nullptr)
        return;
    const int32_t mapId = ToInt(zone->GetMapId());
    const bool    room  = _mapManager.IsRoomMap(zone->GetMapId());
    if (def->boss && !room)
    {
        _gameMonitor._chat._commandRejected[static_cast<int>(ChatCommandReject::SUMMON_REJECTED)].Inc();
        // 이름을 앞에 떼어 둔다 — 「뱀왕은」처럼 붙이면 받침 없는 이름에서 「은 · 는」이 틀린다
        _selfNotifier.SendSystemMessage(player, def->name + " — 방 보스는 파티 방에서만 부를 수 있습니다 (맵 " + std::to_string(mapId) + ")");
        return;
    }
    if (!zone->GetMonsterManager().RequestSummon(def->monsterId, player->_x, player->_y, static_cast<int32_t>(count)))
    {
        _gameMonitor._chat._commandRejected[static_cast<int>(ChatCommandReject::SUMMON_REJECTED)].Inc();
        _selfNotifier.SendSystemMessage(player, "끝난 방에서는 부를 수 없습니다 (맵 " + std::to_string(mapId) + ")");
        return;
    }
    SLOG_INFO("[GM] /summon (character={}, player={}) zone {} map {} -> {} x{} (monster {}) at ({:.1f}, {:.1f})",
              player->_characterId, player->_actorId, zone->GetZoneId(), mapId, def->name, count, def->monsterId, player->_x, player->_y);
    _selfNotifier.SendSystemMessage(player, def->name + " " + std::to_string(count) + "마리를 부릅니다 (맵 " + std::to_string(mapId) + ")");
}
#endif // USE_MONSTER

#if USE_QUEST
// /quest <이름|번호> <채움|처음> — 바로 완료할 수 있게 채우기 · 안 받은 상태로 되돌리기(GM 명령 조각 9 · 11-24). 시험용 퀘스트를 NPC 와 오가며 다시 보려고 넣었다.
//   마지막 낱말이 할 일이고 그 앞이 다 이름이다(「/quest 멧돼지 잡기 채움」). 채움은 진행 중인 퀘스트만 — 받기는 NPC 에게서(받기 판정 · 받은 수를 건너뛰지 않게).
//   바꾸기 · 내보내기 · 저장은 CQuestHandler(GmFill · GmReset), 여기는 이름 찾기와 답 글자.
void CCommandHandler::RunQuestCommand(CPlayer* player, const std::vector<std::string>& words)
{
    const std::string& action = words.back();
    if (words.size() < 3 || (action != "채움" && action != "처음"))
    {
        ReplyUsage(player, "/quest");
        return;
    }
    const std::string query = JoinWords(words, 1, words.size() - 1);

    const CQuestTable& table = _gameDataFiles.Quests();
    const NameMatch    match = FindByName(query, [&](auto&& visit)
    {
        for (const QuestDef& q : table.All())
            visit(q.questId, q.name);
    });
    if (match.result == NameMatchResult::AMBIGUOUS)
    {
        _gameMonitor._chat._commandRejected[static_cast<int>(ChatCommandReject::AMBIGUOUS_NAME)].Inc();
        _selfNotifier.SendSystemMessage(player, CandidatesLine("퀘스트", match));
        return;
    }
    const QuestDef* def = match.result == NameMatchResult::FOUND ? table.Find(match.id) : nullptr;
    if (def == nullptr)
    {
        _gameMonitor._chat._commandRejected[static_cast<int>(ChatCommandReject::UNKNOWN_NAME)].Inc();
        _selfNotifier.SendSystemMessage(player, std::string(match.byNumber ? "없는 퀘스트 번호입니다: " : "없는 퀘스트 이름입니다: ") + query);
        return;
    }

    if (action == "처음")
    {
        const bool reset = _questHandler.GmReset(player, def->questId);
        SLOG_INFO("[GM] /quest {} reset (character={}) -> {}", def->questId, player->_characterId, reset ? "done" : "already");
        _selfNotifier.SendSystemMessage(player, (reset ? "처음으로 돌렸습니다: " : "이미 처음 상태입니다: ") + def->name);
        return;
    }

    const QuestGmFill r = _questHandler.GmFill(player, def->questId);
    SLOG_INFO("[GM] /quest {} fill (character={}) -> {}", def->questId, player->_characterId, static_cast<int>(r));
    switch (r)
    {
    case QuestGmFill::FILLED:
        _selfNotifier.SendSystemMessage(player, "채웠습니다 — NPC 에게 완료할 수 있습니다: " + def->name);
        return;
    case QuestGmFill::NOT_ACTIVE:
        _gameMonitor._chat._commandRejected[static_cast<int>(ChatCommandReject::QUEST_REJECTED)].Inc();
        _selfNotifier.SendSystemMessage(player, "진행 중이 아닙니다 — NPC 에게 받은 뒤 채울 것: " + def->name);
        return;
    case QuestGmFill::NO_GOAL:
        _selfNotifier.SendSystemMessage(player, "채울 목표가 없습니다 — 끝내는 NPC 에게 가면 끝: " + def->name);
        return;
    case QuestGmFill::ALREADY_FULL:
        _selfNotifier.SendSystemMessage(player, "이미 다 채웠습니다: " + def->name);
        return;
    case QuestGmFill::BAG_FULL:
        _gameMonitor._chat._commandRejected[static_cast<int>(ChatCommandReject::QUEST_REJECTED)].Inc();
        _selfNotifier.SendSystemMessage(player, "가방에 자리가 없어 모으기 물건을 못 넣었습니다: " + def->name);
        return;
    }
}
#endif // USE_QUEST

#if USE_INVENTORY
// /item <이름|번호> [개수] — 개수를 안 적으면 1. 가방에 바로 넣는다(드랍이 생기기 전까지 가방을 채우던 길).
//   이름은 띄어쓰기를 무시하고 일부만 쳐도 하나로 좁혀지면 받는다(이름 찾기 FindByName — 11-24 GM 명령).
void CCommandHandler::RunItemCommand(CPlayer* player, const std::vector<std::string>& words)
{
    CGameMonitor::InventoryCounters& counters = _gameMonitor._inventory;

    // 마지막 낱말이 정수이고 그 앞에 낱말이 둘 이상이면(/item 다음에 이름 + 개수) 그것이 개수다 — 「/item 작은 물약 5」 · 「/item 2 3」.
    //   아니면 /item 뒤가 다 이름이고 개수는 1 — 「/item 작은 물약」 · 「/item 5」(번호 5 를 하나).
    //   그래서 숫자 낱말로 끝나는 이름은 개수를 꼭 붙여야 한다(지금 표엔 없다).
    if (words.size() < 2)
    {
        ReplyUsage(player, "/item");   // 명령 거절은 채팅 묶음 — 넣기 거절과 다른 사실
        return;
    }
    int64_t count   = 1;
    size_t  nameEnd = words.size();
    int64_t last    = 0;
    if (words.size() >= 3 && GameDataCsv::ParseInt(words.back(), last))
    {
        count   = last;
        nameEnd = words.size() - 1;
    }
    if (count < 1 || count > 9999)
    {
        ReplyUsage(player, "/item");
        return;
    }
    const std::string query = JoinWords(words, 1, nameEnd);

    const CItemTable& table = _gameDataFiles.Item();
    const NameMatch   match = FindByName(query, [&](auto&& visit)
    {
        for (int32_t id = 1; id < table.IdEnd(); ++id)
            if (const ItemDef* d = table.Find(id))
                visit(id, d->name);
    });

    if (match.result == NameMatchResult::AMBIGUOUS)
    {
        _gameMonitor._chat._commandRejected[static_cast<int>(ChatCommandReject::AMBIGUOUS_NAME)].Inc();
        _selfNotifier.SendSystemMessage(player, CandidatesLine("아이템", match));
        return;
    }
    const ItemDef* def = match.result == NameMatchResult::FOUND ? table.Find(match.id) : nullptr;
    if (def == nullptr)
    {
        // 번호로 쳤든 이름으로 쳤든 「없는 아이템」은 같은 사실 — 넣기 거절 칸 하나에 센다(번호만 받던 때와 같은 칸)
        counters._addRejected[static_cast<int>(InvAddResult::UNKNOWN_ITEM)].Inc();
        _selfNotifier.SendSystemMessage(player, std::string(match.byNumber ? "없는 아이템 번호입니다: " : "없는 아이템 이름입니다: ") + query);
        return;
    }

    const InvAddResult result = player->_inventory.TryAdd(*def, static_cast<int32_t>(count));
    switch (result)
    {
    case InvAddResult::OK:
        // 개수(_itemsAdded)는 칸에 드는 아이템만 — 돈의 개수는 금액(전)이라 단위가 달라 돈 들어옴에만 센다
        if (def->store == ItemStore::MONEY)
            counters._moneyIn[static_cast<int>(MoneySource::COMMAND)].Add(count);   // 개수 = 금액(전)
        else
            counters._itemsAdded.Add(count);
        SLOG_INFO("[ITEM] /item (character={}, player={}) -> {} x{} (item {})",
                  player->_characterId, player->_actorId, def->name, count, def->itemId);
        _itemHandler.FlushInventory(player);
        return;

    case InvAddResult::TAB_FULL:
        _selfNotifier.SendSystemMessage(player, std::string("가방에 자리가 없습니다 — ") + InvTabDisplayName(def->tab)
                                  + " 탭에 " + def->name + " " + std::to_string(count) + "개를 다 둘 수 없습니다");
        break;

    case InvAddResult::MONEY_FULL:     // 돈 아이템 — 받으면 상한을 넘는다(아무것도 안 바뀜)
        _selfNotifier.SendSystemMessage(player, "돈이 넘칩니다 — 들 수 있는 돈은 " + std::to_string(MONEY_MAX) + " 전까지입니다(지금 "
                                  + std::to_string(player->_inventory.Money()) + ")");
        break;

    case InvAddResult::UNKNOWN_ITEM:   // TryAdd 는 이 둘을 안 돌려준다 — 위에서 이미 걸렀다
    case InvAddResult::BAD_COUNT:
        _selfNotifier.SendSystemMessage(player, std::string("넣지 못했습니다: ") + InvAddResultName(result));
        break;

    case InvAddResult::COUNT:          // 값이 아니라 개수 표시 — 아래 배열 색인으로 쓰면 범위 밖이다
        assert(false && "TryAdd 가 COUNT 를 돌려줄 수는 없다");
        return;
    }
    counters._addRejected[static_cast<int>(result)].Inc();
}
#endif // USE_INVENTORY
