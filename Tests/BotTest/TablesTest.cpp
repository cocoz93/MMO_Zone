// 봇 테스트 — 기획 데이터 표 검사. 표마다 규칙을 어긴 줄을 격리 사본에 심고 서버가 기동을 거부하는지 본다 + 정상 표로는 뜬다(대조군)
//   왜: 표 읽기 검사(…Table.cpp 의 SLOG_ERROR + return false)는 기동 때 한 번만 돈다 — 검사 한 줄이 빠져도 정상 표로는 아무 일이 없고
//       틀린 표가 들어와야 드러난다. 창고 조각(12-11)의 일부러 틀리기에서 NpcTable.cpp storage 검사의 return false → true 가 살아남았다
//   칸마다: 원본 사본의 한 줄을 바꿈(또는 한 줄 덧붙임) → 서버 띄움 → ① 스스로 끝남 · 끝값 ≠ 0 · /metrics 안 뜸(ServerSet::ExpectBootFail)
//           ② 로그의 첫 오류 줄이 그 검사의 문구(줄 번호까지)이고 그 뒤 오류 줄은 감싸는 줄(main.cpp · CharacterServer.cpp)뿐 ③ 원본으로 되돌림
//   ② 를 보는 까닭: 「안 떴다」만 보면 다른 까닭(다른 검사 · 빠진 DLL)으로 죽어도 통과한다 — 심은 줄을 그 검사가 잡아 거기서 멈췄는지를 본다
//       (문구가 「있기만」 한지가 아니라 첫 오류인지 · 뒤가 조용한지를 보는 까닭은 ExpectRefusal 주석)
//   서버: 존 서버(MMOServer)가 읽는 표 16 · 캐릭터 서버가 읽는 외형 표(LookTable.csv — 직업 표는 둘 다 읽어 존에서 본다).
//         SkillFxTable.csv 는 웹만 읽는다(serve.js /data · 서버는 모른다) — 서버 검사가 없어 칸이 없다
//   DB: 정상 기동 둘만 시험 DB(gamedb_test)에 붙는다. 거부 칸은 모두 DB 접속보다 앞에서 끝나 DB 에 안 닿는다
//       (MMOServer main.cpp LoadGameDataFiles → server.Init(맵 크기 대조) → InitDB · CCharacterServer::Start LoadTables → _db.Start)
//   바꿀 값은 되도록 사본에서 읽어 정한다(NPC 1 의 자리 · 돈 줄 번호 · 쌓임 한도 · 만렙 …) — 표가 바뀌어도 규칙 위반이 그대로 위반이게.
//   상한 검사는 상한 + 1 을 심는다(경계 바로 바깥) — 상한을 한 칸 늦추는 결함도 걸리게
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "ServerSet.h"

using namespace BotTest;
using TestHelp::Check;

namespace
{
    constexpr const char* ZONE = "MMOServer.exe";
    constexpr const char* CHARACTER = "CharacterServer.exe";
    constexpr int BOOT_OK_MS = 30000;     // 정상 기동 시한 — 존은 표 16 + DB 접속(다른 봇 테스트와 같은 값)
    constexpr int BOOT_FAIL_MS = 20000;   // 거부 시한 — 표 읽기에서 끝나 보통 1초 안쪽. 넘으면 「안 끝남」으로 본다

    struct Server
    {
        const char* exe;
        int mon;
    };

    using Cells = std::vector<std::string>;

    // 쉼표로 쪼갠다 — 끝의 빈 칸도 칸으로 남긴다(서버 SplitCsv 와 다름). 다시 이어 붙였을 때 줄 모양이 그대로이게
    Cells Split(const std::string& line)
    {
        Cells out;
        size_t pos = 0;
        while (true)
        {
            const size_t comma = line.find(',', pos);
            out.push_back(line.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos));
            if (comma == std::string::npos)
                return out;
            pos = comma + 1;
        }
    }

    std::string Join(const Cells& cells)
    {
        std::string s;
        for (size_t i = 0; i < cells.size(); ++i)
            s += (i ? "," : "") + cells[i];
        return s;
    }

    struct Row
    {
        bool found = false;
        size_t begin = 0, end = 0;   // 줄 내용 [begin, end) — 줄 끝 CR LF 는 뺀다
        int line = 0;                // 파일 줄 번호(1부터) — 서버 로그의 「N줄」과 같은 셈
        Cells cells;
    };

    using RowPred = std::function<bool(const Cells&)>;

    // 값 줄 중 조건에 맞는 첫 줄 — 값 줄 = 첫 글자가 숫자(서버 GameDataCsv::ReadDataLines 와 같은 선 · 주석 · 머리줄은 건너뛴다)
    Row FindRow(const std::string& text, const RowPred& pred)
    {
        size_t pos = 0;
        int no = 0;
        while (pos < text.size())
        {
            size_t end = text.find('\n', pos);
            if (end == std::string::npos)
                end = text.size();
            ++no;
            size_t lineEnd = end;
            if (lineEnd > pos && text[lineEnd - 1] == '\r')
                --lineEnd;
            if (lineEnd > pos && std::isdigit(static_cast<unsigned char>(text[pos])))
            {
                Cells cells = Split(text.substr(pos, lineEnd - pos));
                if (pred(cells))
                    return Row{ true, pos, lineEnd, no, cells };
            }
            pos = end + 1;
        }
        return Row{};
    }

    // 줄 고르기 — 첫 칸들이 이 값들인 줄 · 칸 i 가 v 인 줄 · 아무 첫 값 줄
    RowPred Key(const Cells& key)
    {
        return [key](const Cells& c) {
            if (c.size() < key.size())
                return false;
            for (size_t i = 0; i < key.size(); ++i)
                if (c[i] != key[i])
                    return false;
            return true;
        };
    }
    RowPred CellIs(size_t i, const std::string& v)
    {
        return [i, v](const Cells& c) { return c.size() > i && c[i] == v; };
    }
    RowPred First()
    {
        return [](const Cells&) { return true; };
    }

    // 고른 줄의 칸 하나 — 없으면 빈 글자
    std::string CellOf(const std::string& text, const RowPred& pred, size_t i)
    {
        const Row r = FindRow(text, pred);
        return r.found && r.cells.size() > i ? r.cells[i] : std::string{};
    }

    // 편집 — 바꾼 줄의 파일 줄 번호를 돌려준다(0 = 바꿀 줄을 못 찾음)
    using Edit = std::function<int(std::string&)>;

    // 고른 줄의 칸 cell 을 value 로 — 칸이 모자라면 빈 칸을 채운다(끝의 빈 칸을 안 쓰는 줄의 뒤쪽 칸)
    Edit Set(const RowPred& pred, size_t cell, const std::string& value)
    {
        return [=](std::string& text) {
            const Row r = FindRow(text, pred);
            if (!r.found)
                return 0;
            Cells c = r.cells;
            if (c.size() <= cell)
                c.resize(cell + 1);
            c[cell] = value;
            text.replace(r.begin, r.end - r.begin, Join(c));
            return r.line;
        };
    }

    // 줄 하나를 끝에 덧붙인다 — 파일의 줄 끝 꼴(CRLF · LF)을 따른다
    Edit Append(const std::string& row)
    {
        return [=](std::string& text) {
            const std::string eol = text.find("\r\n") != std::string::npos ? "\r\n" : "\n";
            if (!text.empty() && text.back() != '\n')
                text += eol;
            int line = 1;
            for (const char ch : text)
                line += ch == '\n';
            text += row + eol;
            return line;
        };
    }

    std::string Tail(const std::string& s, size_t n = 1200)
    {
        return s.size() > n ? s.substr(s.size() - n) : s;
    }

    std::string S(int64_t v) { return std::to_string(v); }

    bool IsDigits(const std::string& s)
    {
        if (s.empty() || s.size() > 15)
            return false;
        for (const char ch : s)
            if (!std::isdigit(static_cast<unsigned char>(ch)))
                return false;
        return true;
    }

    // 숫자 칸 + 1 — 숫자가 아니면 빈 글자(그 칸은 「바꿀 줄을 못 찾음」으로 떨어진다)
    std::string Plus1(const std::string& s)
    {
        return IsDigits(s) ? S(std::stoll(s) + 1) : std::string{};
    }

    // 값 줄 전부에서 칸 i 의 가장 큰 정수 · 조건에 맞는 줄 수
    int64_t MaxCell(const std::string& text, size_t i)
    {
        int64_t best = -1;
        FindRow(text, [&](const Cells& c) {
            if (c.size() > i && IsDigits(c[i]))
                best = std::max<int64_t>(best, std::stoll(c[i]));
            return false;
        });
        return best;
    }
    int CountRows(const std::string& text, const RowPred& pred)
    {
        int n = 0;
        FindRow(text, [&](const Cells& c) {
            n += pred(c) ? 1 : 0;
            return false;
        });
        return n;
    }

    Edit NoEdit()
    {
        return [](std::string&) { return 0; };
    }

    std::string ReplaceAll(std::string s, const std::string& from, const std::string& to)
    {
        for (size_t at = s.find(from); at != std::string::npos; at = s.find(from, at + to.size()))
            s.replace(at, from.size(), to);
        return s;
    }

    // 로그의 오류 줄 — "[시각] [error] [파일.cpp:줄] 내용". 파일 이름(file)과 내용(text)을 떼어 둔다
    struct ErrorLine
    {
        std::string file, text;
    };
    std::vector<ErrorLine> ErrorLines(const std::string& log)
    {
        static const std::string TAG = "] [error] [";
        std::vector<ErrorLine> out;
        size_t pos = 0;
        while (pos < log.size())
        {
            size_t end = log.find('\n', pos);
            if (end == std::string::npos)
                end = log.size();
            std::string line = log.substr(pos, end - pos);
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            const size_t at = line.find(TAG);
            if (at != std::string::npos)
            {
                const size_t from = at + TAG.size();
                const size_t colon = line.find(':', from);
                const size_t close = line.find("] ", from);
                out.push_back({ colon == std::string::npos ? std::string{} : line.substr(from, colon - from),
                                close == std::string::npos ? line : line.substr(close + 2) });
            }
            pos = end + 1;
        }
        return out;
    }

    // 감싸는 줄 — 표 검사가 거부한 뒤 「표를 못 읽음 · 기동 실패」를 한 번 더 찍는 자리(그 자체는 검사가 아니다)
    bool IsWrapper(const std::string& file)
    {
        return file == "main.cpp" || file == "CharacterServer.cpp";
    }

    bool g_kept = false;

    // 한 칸 — 표 하나를 바꿔 끼우고 띄워 거부를 본다. 끝나면 원본으로 되돌린다
    //   expects 의 {L} = 바꾼 줄 번호. 전부 로그에 있어야 한다
    void ExpectRefusal(Sandbox& sb, ServerSet& set, const Server& srv, const std::string& csv, const Edit& edit,
                       std::vector<std::string> expects, const std::string& what)
    {
        const std::string label = csv + " " + what;
        const std::string original = sb.ReadTable(csv);
        std::string changed = original;
        const int line = original.empty() ? 0 : edit(changed);
        if (line <= 0 || changed == original)
        {
            Check(false, label + " — 바꿀 줄을 못 찾음(표 모양이 바뀌었나 · 사본 " + S(static_cast<int64_t>(original.size())) + "B)");
            return;
        }
        for (std::string& e : expects)
            e = ReplaceAll(e, "{L}", S(line));

        DWORD code = 0;
        const bool swapped = sb.ReplaceTable(csv, changed);
        const bool refused = swapped && set.ExpectBootFail(srv.exe, srv.mon, BOOT_FAIL_MS, code);
        if (set.Alive(srv.exe))   // 거부 안 하고 떴으면 다음 칸이 같은 포트로 못 뜬다 — 여기서 끈다(띄운 손잡이로)
            set.Kill(srv.exe);
        const std::string log = swapped ? set.Log(srv.exe) : std::string{};
        std::string missing;
        for (const std::string& e : expects)
            if (log.find(e) == std::string::npos)
                missing += " 「" + e + "」";

        // 그 검사가 기동을 멈췄나 — 첫 오류 줄이 기대 문구이고, 그 뒤 오류 줄은 감싸는 줄뿐이어야 한다.
        //   문구가 로그에 「있기만」 하면 모자란다: 검사가 문구를 찍고 넘어가면(return false → true) 그 표가 덜 읽힌 채 다음 표로 가고,
        //   뒤의 다른 검사(예: 퀘스트의 주는 NPC)가 대신 거부해 끝값도 1 이 된다 — 12-11 일부러 틀리기에서 NpcTable.cpp:110 이 그렇게 살아남았다
        const std::vector<ErrorLine> errors = ErrorLines(log);
        bool firstIsIt = !errors.empty();
        for (const std::string& e : expects)
            firstIsIt = firstIsIt && errors.front().text.find(e) != std::string::npos;
        std::string later;
        int laterCount = 0;
        for (size_t i = 1; i < errors.size(); ++i)
        {
            if (IsWrapper(errors[i].file))
                continue;
            if (laterCount++ == 0)
                later = errors[i].text;
        }
        const bool stopped = firstIsIt && laterCount == 0;
        const bool restored = sb.ReplaceTable(csv, original) && sb.ReadTable(csv) == original;

        // 끝값은 부호 있게 찍는다 — 시한 안에 안 끝났으면 ExpectBootFail 이 -1 로 둔다
        const std::string exitText = "끝값 " + S(static_cast<int32_t>(code));
        std::string note = !swapped ? "사본을 못 바꿈" : refused ? exitText : "안 끝났거나 떴거나 끝값 0 · " + exitText;
        if (!missing.empty())
            note += " · 로그에 없음:" + missing;
        else if (!firstIsIt)
            note += " · 첫 오류 줄이 다른 검사: " + (errors.empty() ? std::string("(오류 줄 없음)") : errors.front().text);
        else if (laterCount > 0)
            note += " · 문구는 찍고 안 멈춤 — 뒤에 다른 검사 오류 " + S(laterCount) + "줄(첫 줄: " + later + ")";
        else
            note += " · 첫 오류 줄 = 거부 문구 · 뒤엔 감싸는 줄만";
        if (!restored)
            note += " · 원본 복구 실패";
        Check(refused && stopped && restored, label + " (" + S(line) + "줄) → 기동 거부 (" + note + ")");
        if (!(refused && stopped))
        {
            std::printf("--- %s 로그 끝\n%s\n", srv.exe, Tail(log).c_str());
            if (!g_kept)
            {
                sb.Keep();
                g_kept = true;
            }
        }
    }
}

int main()
{
    Sandbox sb("tables");
    for (const auto& e : sb.Errors())
        std::printf("  %s\n", e.c_str());
    Check(sb.Errors().empty(), "격리 폴더 준비 (복사 · 포트 · 시험 DB)");

    ServerSet set(sb);
    const Server zone{ ZONE, sb.P().zoneMon };
    const Server character{ CHARACTER, sb.P().chrMon };

    // ── 대조군 — 손대지 않은 표로는 뜬다. 이게 깨지면 아래 거부 칸도 믿을 수 없다(사본 · DLL · DB 문제로 죽는 것과 못 가른다)
    {
        const bool up = set.Start(ZONE, zone.mon, BOOT_OK_MS);
        const std::string log = set.Log(ZONE);
        const bool readAll = log.find("[GameData] 기획 데이터 파일을 모두 읽었습니다") != std::string::npos;
        Check(up && readAll, std::string("정상 표 → 존 서버가 뜬다 (/metrics 응답 ") + (up ? "있음" : "없음") + " · 로그 「[GameData] 기획 데이터 파일을 모두 읽었습니다」 " +
                                 (readAll ? "있음" : "없음") + ")");
        if (!up || !readAll)
        {
            std::printf("--- 존 로그 끝\n%s\n", Tail(log).c_str());
            sb.Keep();
            g_kept = true;
        }
        set.Kill(ZONE);

        const bool chrUp = set.Start(CHARACTER, character.mon, BOOT_OK_MS);
        Check(chrUp, std::string("정상 표 → 캐릭터 서버가 뜬다 (/metrics 응답 ") + (chrUp ? "있음" : "없음") + ")");
        if (!chrUp)
        {
            std::printf("--- 캐릭터 서버 로그 끝\n%s\n", Tail(set.Log(CHARACTER)).c_str());
            sb.Keep();
            g_kept = true;
        }
        set.Kill(CHARACTER);
    }

    // 다른 표에서 읽어 두는 값 — 사본(원본과 같은 바이트)에서
    const std::string maps = sb.ReadTable("MapTable.csv");
    const std::string items = sb.ReadTable("ItemTable.csv");
    const std::string npcs = sb.ReadTable("NpcTable.csv");
    const std::string spawns = sb.ReadTable("SpawnRegion.csv");
    const std::string skills = sb.ReadTable("SkillTable.csv");
    const std::string drops = sb.ReadTable("DropTable.csv");
    const std::string townId = CellOf(maps, CellIs(3, "town"), 0);
    const std::string roomId = CellOf(maps, CellIs(3, "instance"), 0);
    const std::string moneyId = CellOf(items, CellIs(2, "money"), 0);
    const Row npc1 = FindRow(npcs, Key({ "1" }));
    const Row spawn1 = FindRow(spawns, First());
    const Row drop1 = FindRow(drops, First());
    const std::string playerSkill = CellOf(skills, CellIs(9, "player"), 0);
    const std::string levels = sb.ReadTable("LevelTable.csv");
    const int64_t topLevel = MaxCell(levels, 0);   // 만렙 — 레벨 표의 가장 큰 level(CLevelTable::MaxLevel 은 이보다 클 수 없다)
    const int64_t topMp = MaxCell(levels, 5);      // 레벨 표의 가장 큰 maxMp(CLevelTable::HighestMaxMp — 스킬 costMp 상한)

    // ── 맵 표 — 방 잠금 · 권장 레벨 ↔ 레벨 표 만렙 · 크기 ↔ 와이어 좌표 상한(GameServer.cpp)
    ExpectRefusal(sb, set, zone, "MapTable.csv", Set(Key({ roomId }), 8, "0"),
                  { "[MapTable] {L}줄: 방 맵(instance)은 lockoutSec 이 1~" }, "방 맵 lockoutSec 0");
    // 만렙 + 1 — 맵 표 자체 상한(MAX_REC_LEVEL 1000)보다 작아 맵 표 읽기는 지나가고, 레벨 표가 선 뒤의 만렙 대조(CheckRecLevels)에서 걸린다
    {
        const std::string recTop = topLevel > 0 ? S(topLevel + 1) : "";
        const RowPred withRec = [](const Cells& c) { return c.size() > 10 && c[3] == "dungeon" && !c[9].empty(); };
        ExpectRefusal(sb, set, zone, "MapTable.csv", recTop.empty() ? NoEdit() : Set(withRec, 10, recTop),
                      { "[MapTable] {L}줄: 권장 레벨 ", "~" + recTop + " — 위가 만렙(" }, "권장 레벨 위 " + recTop + "(만렙 + 1 — 레벨 표 대조)");
    }
    ExpectRefusal(sb, set, zone, "MapTable.csv", Set(CellIs(3, "dungeon"), 1, "129"),
                  { "[GameServer] 맵 ", " 크기 129×", "와이어 좌표 눈금" }, "던전 폭 129(와이어 상한 POS_QUANT_MAX_MAP_SIZE 128 + 1)");

    // ── 포털 표 — 같은 맵으로 가는 포털 · 도착 자리가 맵 밖(가는 맵 폭 = 0~폭-1 의 바로 바깥)
    {
        const std::string portals = sb.ReadTable("PortalTable.csv");
        const Row p = FindRow(portals, First());
        const std::string from = p.found ? p.cells[1] : "";
        const std::string toWidth = p.found ? CellOf(maps, Key({ p.cells[5] }), 1) : "";
        ExpectRefusal(sb, set, zone, "PortalTable.csv", Set(First(), 5, from),
                      { "[PortalTable] {L}줄: 맵 " + from + " → " + from + " — 같은 맵으로 가는 포털은 만들지 않습니다" }, "같은 맵으로 가는 포털");
        ExpectRefusal(sb, set, zone, "PortalTable.csv", toWidth.empty() ? NoEdit() : Set(First(), 6, toWidth),
                      { "[PortalTable] {L}줄: 도착 자리 (" + toWidth + "," }, "도착 x " + toWidth + "(가는 맵 폭 — 맵 밖)");
    }

    // ── 막힌 칸 표 — 사각형이 맵 밖 · NPC 자리를 막음 · 스폰 구역에 닿음(뒤 둘은 표끼리 대조 — CheckPlaces · CheckSpawnRegions)
    {
        const std::string townWidth = CellOf(maps, Key({ townId }), 1);
        ExpectRefusal(sb, set, zone, "BlockTable.csv", townWidth.empty() ? NoEdit() : Append(townId + ",1,1," + townWidth + ",1,bottest"),
                      { "[BlockTable] {L}줄: 사각형 (1,1)~(" + townWidth + ",1) 가 맵 " + townId }, "사각형 끝 x " + townWidth + "(마을 폭 — 맵 밖)");
    }
    if (npc1.found && npc1.cells.size() > 3)
    {
        const std::string& m = npc1.cells[1];
        const std::string& x = npc1.cells[2];
        const std::string& y = npc1.cells[3];
        ExpectRefusal(sb, set, zone, "BlockTable.csv", Append(m + "," + x + "," + y + "," + x + "," + y + ",bottest"),
                      { "[BlockTable] NPC 1: 자리 (맵 " + m + " · " + x + "," + y + ") 가 막힌 칸입니다(NpcTable.csv " + S(npc1.line) + "줄)" }, "NPC 1 자리를 막음");
    }
    else
        Check(false, "BlockTable.csv NPC 1 자리를 막음 — NpcTable.csv 에서 NPC 1 줄을 못 찾음");
    if (spawn1.found && spawn1.cells.size() > 4)
    {
        const Cells& c = spawn1.cells;
        ExpectRefusal(sb, set, zone, "BlockTable.csv", Append(c[0] + "," + c[1] + "," + c[2] + "," + c[1] + "," + c[2] + ",bottest"),
                      { "[BlockTable] 스폰 구역 (맵 " + c[0] + " · [" + c[1] + "," + c[3] + ")×[" + c[2] + "," + c[4] + ")) 이 막힌 칸에 닿습니다(SpawnRegion.csv " + S(spawn1.line) + "줄)" },
                      "스폰 구역 모서리를 막음");
    }
    else
        Check(false, "BlockTable.csv 스폰 구역 모서리를 막음 — SpawnRegion.csv 첫 줄을 못 찾음");

    // ── 직업 표(존 · 캐릭터 서버가 같이 읽는다 — 존에서 본다) — 번호 겹침 · 원거리 사거리 상한
    {
        const std::string firstJob = CellOf(sb.ReadTable("JobTable.csv"), First(), 0);
        ExpectRefusal(sb, set, zone, "JobTable.csv", Append(firstJob + ",bottest,0"),
                      { "[JobTable] {L}줄: 직업 번호 " + firstJob + " 가 겹칩니다" }, "직업 번호 겹침");
        ExpectRefusal(sb, set, zone, "JobTable.csv", Set(First(), 2, "11"),
                      { "[JobTable] {L}줄: attackRange \"11\" 는 0~10" }, "attackRange 11(상한 MAX_ATTACK_RANGE 10 + 1)");
    }

    // ── 레벨 표 — 필요 경험치가 안 늘어남 · 직업 번호 ↔ 직업 표
    {
        const std::string exp2 = CellOf(levels, Key({ "2" }), 1);
        ExpectRefusal(sb, set, zone, "LevelTable.csv", Set(Key({ "3" }), 1, exp2),
                      { "[LevelTable] {L}줄: requiredExp 가 안 늘어납니다" }, "3레벨 requiredExp = 2레벨 값(" + exp2 + ")");
        ExpectRefusal(sb, set, zone, "LevelTable.csv", Set(First(), 6, "99"),
                      { "[LevelTable] {L}줄: job \"99\" 가 직업 표(JobTable.csv)에 없습니다" }, "job 99(직업 표에 없음)");
    }

    // ── 아이템 표 — 거래 칸 0·1 밖 · 효과 없는 소비 아이템 · 쌓이는 장비
    //   trade 칸 = 열 8 — 12-17 보호구 · 장신구 착용 칸에서 attack 칸(열 6)을 지워 한 칸 당겨졌다(전 열 9)
    ExpectRefusal(sb, set, zone, "ItemTable.csv", Set(CellIs(2, "use"), 8, "2"),
                  { "[ItemTable] {L}줄: trade 2 는 0 또는 1" }, "trade 2");
    ExpectRefusal(sb, set, zone, "ItemTable.csv", Set(CellIs(2, "use"), 4, "0"),
                  { "[ItemTable] {L}줄: 소비 아이템인데 쓸 효과가 없습니다" }, "소비 아이템 healHp 0 · healMp 0");
    ExpectRefusal(sb, set, zone, "ItemTable.csv", Set(CellIs(2, "equip"), 3, "5"),
                  { "[ItemTable] {L}줄: 장비는 maxStack 이 1 이어야 합니다" }, "장비 maxStack 5");

    // ── 상점 표 — 아이템 ↔ 아이템 표 · 돈 줄을 사고팖
    ExpectRefusal(sb, set, zone, "ShopTable.csv", Set(First(), 1, "9999"),
                  { "[ShopTable] {L}줄: 아이템 9999 가 아이템 표(ItemTable.csv)에 없습니다" }, "아이템 9999(아이템 표에 없음)");
    ExpectRefusal(sb, set, zone, "ShopTable.csv", Set(First(), 1, moneyId),
                  { "[ShopTable] {L}줄: 아이템 " + moneyId + " (", "은 돈 줄입니다" }, "돈 줄(아이템 " + moneyId + ")을 사고팖");

    // ── NPC 표 — 창고 칸 0·1 밖(창고 조각에서 살아남은 결함 · NpcTable.cpp:107-110) · 상점 ↔ 상점 표 · 반경 상한
    ExpectRefusal(sb, set, zone, "NpcTable.csv", Set(Key({ "1" }), 9, "2"),
                  { "[NpcTable] {L}줄: storage 2 는 0 또는 1 이어야 합니다" }, "NPC 1 storage 2");
    ExpectRefusal(sb, set, zone, "NpcTable.csv", Set(Key({ "1" }), 8, "999"),
                  { "[NpcTable] {L}줄: 상점 999 가 상점 표(ShopTable.csv)에 없습니다" }, "NPC 1 shopId 999(상점 표에 없음)");
    ExpectRefusal(sb, set, zone, "NpcTable.csv", Set(Key({ "1" }), 4, "11"),
                  { "[NpcTable] {L}줄: 반경 11 는 1~" }, "NPC 1 반경 11");

    // ── 몬스터 표 — 보스 칸 0·1 밖 · 속도 ↔ AI 상한 · 시야 ↔ AI 상한(뒤 둘은 GameServer::LoadGameDataFiles 가 부르는 CheckSpeed · CheckSight)
    ExpectRefusal(sb, set, zone, "MonsterTable.csv", Set(First(), 9, "2"),
                  { "[MonsterTable] {L}줄: boss 2 는 0 · 1" }, "boss 2");
    //   상한 15 · 6 은 표가 아니라 MonsterAI.h(MAX_SPEED · SIGHT_RANGE) 값이다 — 바뀌면 이 두 칸도 같이 바꾼다
    ExpectRefusal(sb, set, zone, "MonsterTable.csv", Set(First(), 5, "16"),
                  { "[MonsterTable] {L}줄: speed 16 는 15 이하여야 합니다" }, "speed 16(AI 상한 15 + 1)");
    ExpectRefusal(sb, set, zone, "MonsterTable.csv", Set(First(), 10, "7"),
                  { "[MonsterTable] {L}줄: sightRange 7 는 6 이하여야 합니다" }, "sightRange 7(AI 시야 6 + 1)");

    // ── 스폰 표 — 몬스터 ↔ 몬스터 표 · 마을에 몬스터 · 방 맵 리젠
    ExpectRefusal(sb, set, zone, "SpawnRegion.csv", Set(First(), 5, "9999"),
                  { "[SpawnRegion] {L}줄: 몬스터 9999 는 몬스터 표(MonsterTable.csv)에 없습니다" }, "몬스터 9999(몬스터 표에 없음)");
    if (spawn1.found && spawn1.cells.size() > 5)
        ExpectRefusal(sb, set, zone, "SpawnRegion.csv", Append(townId + ",1,1,5,5," + spawn1.cells[5] + ",1,3"),
                      { "[SpawnRegion] 마을 맵 " + townId + " (MapTable.csv ", "을 가리키는 구역이 1개 있습니다" }, "마을 맵에 구역");
    else
        Check(false, "SpawnRegion.csv 마을 맵에 구역 — 첫 줄을 못 찾음");
    ExpectRefusal(sb, set, zone, "SpawnRegion.csv", Set(Key({ roomId }), 7, "5"),
                  { "[SpawnRegion] {L}줄: 방 맵 " + roomId + " 의 구역은 regenSec 0(한 번만)이어야 합니다 — 지금 5" }, "방 맵 구역 regenSec 5");

    // ── 드랍 표 — 확률 0 · 개수 ↔ 그 아이템의 쌓임 한도
    {
        const std::string stack = drop1.found ? CellOf(items, Key({ drop1.cells[0] }), 3) : "";
        const std::string over = Plus1(stack);
        ExpectRefusal(sb, set, zone, "DropTable.csv", Set(First(), 2, "0"),
                      { "[DropTable] {L}줄: chance 0 — 0 보다 크고 100 이하여야 합니다" }, "chance 0");
        ExpectRefusal(sb, set, zone, "DropTable.csv", over.empty() ? NoEdit() : Set(First(), 4, over),
                      { "[DropTable] {L}줄: 개수 ", "~" + over + " — 1 ≤ min ≤ max ≤ " + stack }, "max " + over + "(쌓임 한도 " + stack + " 넘음)");
    }

    // ── 퀘스트 표 — 선행 고리 · 주는 NPC ↔ NPC 표
    {
        const std::string quests = sb.ReadTable("QuestTable.csv");
        // 선행이 있는 퀘스트 Q(선행 P) — P 의 선행을 Q 로 바꾸면 P → Q → P 고리. 검사(CheckPrev)는 위에서부터 보므로 둘 중 위 줄에서 걸린다
        const Row q = FindRow(quests, [](const Cells& c) { return c.size() > 5 && c[5] != "0" && !c[5].empty(); });
        const std::string qId = q.found ? q.cells[0] : "";
        const std::string pId = q.found ? q.cells[5] : "";
        const Row p = FindRow(quests, Key({ pId }));
        const bool pFirst = p.found && p.line < q.line;
        const std::string cycleAt = "[QuestTable] " + S(pFirst ? p.line : q.line) + "줄: 선행 고리가 돕니다 — 퀘스트 " + (pFirst ? pId : qId);
        ExpectRefusal(sb, set, zone, "QuestTable.csv", q.found && p.found ? Set(Key({ pId }), 5, qId) : NoEdit(),
                      { cycleAt }, "선행 고리(퀘스트 " + pId + " ↔ " + qId + ")");
        ExpectRefusal(sb, set, zone, "QuestTable.csv", Set(First(), 2, "9999"),
                      { "[QuestTable] {L}줄: 주는 NPC(giverNpcId) 9999 가 NPC 표(NpcTable.csv)에 없습니다" }, "주는 NPC 9999(NPC 표에 없음)");
    }

    // ── 퀘스트 대사 표 — 장 번호 빈틈 · 모르는 단계
    //   빈틈: 첫 대사 묶음(퀘스트 · 단계)의 1장을 「장 수 + 1」로 — 장은 그대로 N개인데 가장 큰 번호가 N+1 이 된다
    {
        const std::string dialog = sb.ReadTable("QuestDialog.csv");
        const Row d = FindRow(dialog, CellIs(2, "1"));
        const std::string dq = d.found ? d.cells[0] : "", stage = d.found ? d.cells[1] : "";
        const int pages = d.found ? CountRows(dialog, Key({ dq, stage })) : 0;
        const std::string gap = S(pages + 1);
        ExpectRefusal(sb, set, zone, "QuestDialog.csv", d.found ? Set(CellIs(2, "1"), 2, gap) : NoEdit(),
                      { "[QuestDialog] 퀘스트 " + dq + " 의 " + stage + " 대사 — 장 " + S(pages) + "개 · 가장 큰 장 번호 " + gap }, "퀘스트 " + dq + " " + stage + " 1장 → " + gap + "장(빈틈)");
        ExpectRefusal(sb, set, zone, "QuestDialog.csv", Set(First(), 1, "LATER"),
                      { "[QuestDialog] {L}줄: 퀘스트 ", " · 단계 \"LATER\"" }, "단계 LATER");
    }

    // ── 버프 표 — 수정 항목 값 범위 · 지속 0
    ExpectRefusal(sb, set, zone, "BuffTable.csv", Set(First(), 3, "attack:mul:1"),
                  { "[BuffTable] {L}줄: mods 항목 \"attack:mul:1\" — 값이 범위 밖입니다" }, "mods attack:mul:1");
    ExpectRefusal(sb, set, zone, "BuffTable.csv", Set(First(), 2, "0"),
                  { "[BuffTable] {L}줄: durationMs 0 는 1~" }, "durationMs 0");

    // ── 스킬 표 — 버프 번호 ↔ 버프 표 · 마력 비용 ↔ 레벨 표의 가장 큰 maxMp
    ExpectRefusal(sb, set, zone, "SkillTable.csv", Set(CellIs(3, "buff"), 5, "9999"),
                  { "[SkillTable] {L}줄: buff 의 power(버프 번호) 9999 가 버프 표(BuffTable.csv)에 없습니다" }, "buff 스킬 power 9999(버프 표에 없음)");
    {
        const std::string mpOver = topMp >= 0 ? S(topMp + 1) : "";
        ExpectRefusal(sb, set, zone, "SkillTable.csv", mpOver.empty() ? NoEdit() : Set(CellIs(9, "player"), 7, mpOver),
                      { "[SkillTable] {L}줄: costMp " + mpOver + " 는 0~" + S(topMp) + "(레벨 표의 가장 큰 maxMp)" }, "costMp " + mpOver + "(레벨 표 가장 큰 maxMp + 1)");
    }

    // ── 몬스터 스킬 표 — 사람 스킬을 몬스터에 · 체력 조건 0
    ExpectRefusal(sb, set, zone, "MonsterSkill.csv", Set(First(), 1, playerSkill),
                  { "[MonsterSkillTable] {L}줄: 스킬 " + playerSkill + "(", "은 user=monster 가 아닙니다" }, "사람 스킬 " + playerSkill + " 을 몬스터 규칙에");
    ExpectRefusal(sb, set, zone, "MonsterSkill.csv", Set(First(), 3, "0"),
                  { "[MonsterSkillTable] {L}줄: hpBelowPct 0 는 1~100" }, "hpBelowPct 0");

    // ── 외형 표(캐릭터 서버) — 모르는 부위 · 같은 번호 두 줄
    {
        const std::string looks = sb.ReadTable("LookTable.csv");
        const Row l = FindRow(looks, First());
        ExpectRefusal(sb, set, character, "LookTable.csv", Set(First(), 1, "hat"),
                      { "[LookTable] {L}행: 모르는 부위 'hat'" }, "부위 hat");
        ExpectRefusal(sb, set, character, "LookTable.csv", l.found ? Append(Join(l.cells)) : NoEdit(),
                      { "[LookTable] {L}행: 같은 번호가 두 번 나옴" }, "첫 줄을 한 번 더");
    }

    return TestHelp::Finish("bot_tables");
}
