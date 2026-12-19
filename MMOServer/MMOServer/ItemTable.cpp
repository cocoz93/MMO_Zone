#include "ItemTable.h"

#if USE_INVENTORY

#include <utility>   // move — 다 본 행을 표에 넣을 때

#include <Common/ErrorLog.h>

#include <Data/GameDataCsv.h>
#include <Data/JobTable.h>   // 장비 줄의 job 칸 대조

using GameDataCsv::DataLine;
using GameDataCsv::ReadDataLines;
using GameDataCsv::SplitCsv;
using GameDataCsv::ParseInt;

namespace
{
    struct TabNames { const char* file; const char* display; };

    // InvTab 순서 그대로 — 줄 수가 모자라면 아래 단언이 컴파일을 막는다.
    constexpr TabNames TAB_NAMES[] = {
        { "equip", "장비" },
        { "use",   "소비" },
        { "etc",   "기타" },
    };
    static_assert(sizeof(TAB_NAMES) / sizeof(TAB_NAMES[0]) == static_cast<unsigned>(InvTab::COUNT),
                  "TAB_NAMES 는 InvTab 마다 한 줄이어야 한다");

    struct PartNames { const char* file; const char* display; };

    // EquipSlot 순서 그대로(Protocol.h — 칸 번호 900~904 순서) — 줄 수가 모자라면 아래 단언이 컴파일을 막는다.
    constexpr PartNames PART_NAMES[] = {
        { "weapon", "무기" },
        { "head",   "머리" },
        { "body",   "몸통" },
        { "feet",   "발" },
        { "acc",    "장신구" },
    };
    static_assert(sizeof(PART_NAMES) / sizeof(PART_NAMES[0]) == static_cast<unsigned>(EquipSlot::COUNT),
                  "PART_NAMES 는 EquipSlot 마다 한 줄이어야 한다");

    // 글자 → 부위. 모르는 글자면 EquipSlot::COUNT
    EquipSlot ParsePart(const std::string& s)
    {
        for (unsigned i = 0; i < static_cast<unsigned>(EquipSlot::COUNT); ++i)
        {
            if (s == PART_NAMES[i].file)
                return static_cast<EquipSlot>(i);
        }
        return EquipSlot::COUNT;
    }

    // job · reqLevel 칸 — 빈칸은 0 으로 읽는다(장비가 아닌 줄은 빈칸이나 0). 숫자가 아니면 false
    bool ParseIntOrBlank(const std::string& s, int64_t& out)
    {
        if (s.empty())
        {
            out = 0;
            return true;
        }
        return ParseInt(s, out);
    }

    // mods 글자의 index 번째 항목(';' 로 나눈 차례) — 오류 문구에 파일 글자 그대로 싣는다(ParseStatMods 의 out[i] 와 같은 차례)
    std::string ModItemText(const std::string& text, int32_t index)
    {
        size_t begin = 0;
        for (int32_t i = 0; i < index; ++i)
        {
            const size_t end = text.find(';', begin);
            if (end == std::string::npos)
                return std::string();
            begin = end + 1;
        }
        const size_t end = text.find(';', begin);
        return text.substr(begin, (end == std::string::npos ? text.size() : end) - begin);
    }

    // 글자 → 탭. 모르는 글자면 InvTab::COUNT
    InvTab ParseTab(const std::string& s)
    {
        for (unsigned i = 0; i < static_cast<unsigned>(InvTab::COUNT); ++i)
        {
            if (s == TAB_NAMES[i].file)
                return static_cast<InvTab>(i);
        }
        return InvTab::COUNT;
    }
}

const char* InvTabFileName(InvTab tab)
{
    const unsigned i = static_cast<unsigned>(tab);
    return i < static_cast<unsigned>(InvTab::COUNT) ? TAB_NAMES[i].file : "?";
}

const char* InvTabDisplayName(InvTab tab)
{
    const unsigned i = static_cast<unsigned>(tab);
    return i < static_cast<unsigned>(InvTab::COUNT) ? TAB_NAMES[i].display : "?";
}

const char* EquipSlotFileName(EquipSlot slot)
{
    const unsigned i = static_cast<unsigned>(slot);
    return i < static_cast<unsigned>(EquipSlot::COUNT) ? PART_NAMES[i].file : "?";
}

bool CItemTable::Load(const std::string& path, const CJobTable& jobs)
{
    _rows.clear();
    _count = 0;
    _moneyId = 0;

    std::vector<DataLine> lines;
    if (!ReadDataLines(path, lines))
    {
        SLOG_ERROR("[ItemTable] 파일을 못 엽니다: {}", path);
        return false;
    }
    if (lines.empty())
    {
        SLOG_ERROR("[ItemTable] 값 줄이 하나도 없습니다: {}", path);
        return false;
    }

    int32_t perTab[static_cast<int>(InvTab::COUNT)] = {};
    int32_t perPart[static_cast<int>(EquipSlot::COUNT)] = {};   // 부위별 장비 수 — 끝 로그
    int32_t moneyRows = 0;   // 돈 줄 수 — 하나만(헤더 [담는 자리])
    std::vector<std::string> cell;
    for (const DataLine& dl : lines)
    {
        SplitCsv(dl.text, cell);
        // ⑴-0 칸 수 — 아홉(itemId~trade) 이상 · 열넷(look~mods 까지) 이하. SplitCsv 가 맨 끝 빈 칸 하나를 버려서
        //   「장비가 아닌 줄의 끝 빈칸 넷」이 13칸으로 올 수 있다 — 모자란 끝 칸은 빈칸으로 채운다(12-17 보호구 · 장신구)
        if (cell.size() < COL_MIN || cell.size() > COL_MAX)
        {
            SLOG_ERROR("[ItemTable] {}줄: 칸이 {}개입니다 — itemId,name,tab,maxStack,healHp,icon,healMp,price,trade 아홉은 있어야 하고 look,slot,job,reqLevel,mods 까지 열넷을 넘으면 안 됩니다",
                       dl.fileLine, cell.size());
            return false;
        }
        cell.resize(COL_MAX);

        int64_t itemId = 0, maxStack = 0, healHp = 0, icon = 0, healMp = 0, price = 0, trade = 0;
        if (!ParseInt(cell[0], itemId) || !ParseInt(cell[3], maxStack) ||
            !ParseInt(cell[4], healHp) || !ParseInt(cell[5], icon) ||
            !ParseInt(cell[6], healMp) || !ParseInt(cell[7], price) || !ParseInt(cell[8], trade))
        {
            SLOG_ERROR("[ItemTable] {}줄: 숫자여야 하는 칸이 숫자가 아닙니다 — \"{}\"", dl.fileLine, dl.text);
            return false;
        }

        // ⑴ 번호 — 1 이상 · 상한 이하 · 중복 없음. 번호가 곧 색인이다
        if (itemId <= 0 || itemId > MAX_ITEM_ID)
        {
            SLOG_ERROR("[ItemTable] {}줄: 아이템 번호 {} 는 1~{} 여야 합니다", dl.fileLine, itemId, MAX_ITEM_ID);
            return false;
        }
        if (itemId < static_cast<int64_t>(_rows.size()) && _rows[static_cast<size_t>(itemId)].itemId != 0)
        {
            SLOG_ERROR("[ItemTable] {}줄: 아이템 번호 {} 가 겹칩니다", dl.fileLine, itemId);
            return false;
        }

        // ⑵ 이름 — 클라가 그릴 게 없다
        if (cell[1].empty())
        {
            SLOG_ERROR("[ItemTable] {}줄: 이름이 비어 있습니다 (아이템 {})", dl.fileLine, itemId);
            return false;
        }

        // ⑶ 탭 — 모르는 글자면 칸 구간이 안 정해진다. money 는 탭이 아니라 담는 자리다(헤더 [담는 자리] — 돈 줄의 tab 은 COUNT)
        const bool   isMoney = (cell[2] == "money");
        const InvTab tab     = isMoney ? InvTab::COUNT : ParseTab(cell[2]);
        if (!isMoney && tab == InvTab::COUNT)
        {
            SLOG_ERROR("[ItemTable] {}줄: 모르는 탭 \"{}\" — equip · use · etc · money 중 하나여야 합니다",
                       dl.fileLine, cell[2]);
            return false;
        }
        if (isMoney && ++moneyRows > 1)
        {
            SLOG_ERROR("[ItemTable] {}줄: 돈(money) 줄이 둘째입니다 — 돈 줄은 하나만 (아이템 {})", dl.fileLine, itemId);
            return false;
        }

        // ⑷ 쌓임 한도 — 1 미만이면 넣을 수가 없다. 장비는 1 이어야 한다(장비는 안 쌓인다). 돈은 땅 한 무더기 최대까지
        const int64_t stackMax = isMoney ? MAX_MONEY_STACK : MAX_STACK;
        if (maxStack < 1 || maxStack > stackMax)
        {
            SLOG_ERROR("[ItemTable] {}줄: maxStack {} 는 1~{} 여야 합니다 (아이템 {})",
                       dl.fileLine, maxStack, stackMax, itemId);
            return false;
        }
        if (tab == InvTab::EQUIP && maxStack != 1)
        {
            SLOG_ERROR("[ItemTable] {}줄: 장비는 maxStack 이 1 이어야 합니다 — 지금 {} (아이템 {})",
                       dl.fileLine, maxStack, itemId);
            return false;
        }

        // ⑸ 회복량 — 음수 금지. 「소비 아이템은 써서 무슨 일이 일어나야 한다」는 아래 ⑻ 이 ItemDef::HasEffect 로 본다
        if (healHp < 0 || healMp < 0)
        {
            SLOG_ERROR("[ItemTable] {}줄: healHp {} · healMp {} 는 0 이상이어야 합니다 (아이템 {})", dl.fileLine, healHp, healMp, itemId);
            return false;
        }
        //    한 물약 한 효과 — 둘 다 채우는 줄은 거부한다(10-10). 성공 알림이 효과마다 받는 사람이 달라서
        //    (체력은 주변 방송, 마력은 본인만) 한 줄에 둘이면 알림이 「둘 중 하나」가 아니라 조합이 된다.
        if (healHp > 0 && healMp > 0)
        {
            SLOG_ERROR("[ItemTable] {}줄: healHp {} 와 healMp {} 가 둘 다 있습니다 — 한 물약은 한 효과만 (아이템 {})",
                       dl.fileLine, healHp, healMp, itemId);
            return false;
        }
        //    소비가 아닌 줄은 회복량이 0 — 끼우거나 담기만 하는 아이템의 회복량은 아무 일도 안 한다. 옛 꼴 줄(attack 칸이 있던 열 칸)을
        //    그대로 두면 attack 값이 healMp 자리로 당겨지는데, 이 검사가 그것을 잡는다(12-17). 돈 줄은 아래 ⑻ 이 같은 것을 본다
        if (!isMoney && tab != InvTab::USE && (healHp != 0 || healMp != 0))
        {
            SLOG_ERROR("[ItemTable] {}줄: 소비가 아닌 줄은 healHp · healMp 가 0 이어야 합니다 — 지금 {} · {} (아이템 {})",
                       dl.fileLine, healHp, healMp, itemId);
            return false;
        }

        // ⑹ 그림 번호 — 서버는 안 쓰지만 음수면 웹 클라가 그릴 칸을 못 찾는다
        if (icon < 0)
        {
            SLOG_ERROR("[ItemTable] {}줄: icon {} 는 0 이상이어야 합니다 (아이템 {})", dl.fileLine, icon, itemId);
            return false;
        }

        // ⑻ 값 — 0~돈 상한. 돈 줄은 효과·값이 없다(쓰거나 사고팔 물건이 아니라 돈 그 자체)
        if (price < 0 || price > MONEY_MAX)
        {
            SLOG_ERROR("[ItemTable] {}줄: price {} 는 0~{} 여야 합니다 (아이템 {})", dl.fileLine, price, MONEY_MAX, itemId);
            return false;
        }
        if (isMoney && (healHp != 0 || healMp != 0 || price != 0))
        {
            SLOG_ERROR("[ItemTable] {}줄: 돈(money) 줄은 healHp · healMp · price 가 0 이어야 합니다 — 지금 {} · {} · {} (아이템 {})",
                       dl.fileLine, healHp, healMp, price, itemId);
            return false;
        }

        // ⑻-2 거래 — 1(올릴 수 있다) 또는 0(못 올린다). 그 밖의 값은 오타다(2 를 「더 잘 된다」로 읽게 두지 않는다)
        if (trade != 0 && trade != 1)
        {
            SLOG_ERROR("[ItemTable] {}줄: trade {} 는 0 또는 1 이어야 합니다 (아이템 {})", dl.fileLine, trade, itemId);
            return false;
        }

        ItemDef d;
        const std::string& slotText = cell[COL_SLOT];
        const std::string& jobText  = cell[COL_JOB];
        const std::string& lvText   = cell[COL_REQ_LEVEL];
        const std::string& modsText = cell[COL_MODS];

        // ⑻-3 장비가 아닌 줄 — slot · job · reqLevel · mods 가 빈칸이나 0(끼울 수 없는 아이템의 장비 값은 아무 일도 안 한다 · ⑸ 와 같은 결)
        if (tab != InvTab::EQUIP)
        {
            int64_t job = 0, reqLevel = 0;
            if (!slotText.empty() || !ParseIntOrBlank(jobText, job) || job != 0 ||
                !ParseIntOrBlank(lvText, reqLevel) || reqLevel != 0 || !modsText.empty())
            {
                SLOG_ERROR("[ItemTable] {}줄: 장비가 아닌 줄은 slot · job · reqLevel · mods 가 빈칸이나 0 이어야 합니다 (아이템 {})",
                           dl.fileLine, itemId);
                return false;
            }
        }
        // ⑻-4 장비 줄 — 부위 → 직업 → 요구 레벨 → 능력치 차례(시험이 첫 오류 줄의 문구를 대조한다)
        else
        {
            d.equipSlot = ParsePart(slotText);
            if (slotText.empty())
            {
                SLOG_ERROR("[ItemTable] {}줄: 장비는 slot 이 있어야 합니다 — weapon · head · body · feet · acc (아이템 {})", dl.fileLine, itemId);
                return false;
            }
            if (d.equipSlot == EquipSlot::COUNT)
            {
                SLOG_ERROR("[ItemTable] {}줄: 모르는 부위 \"{}\" — weapon · head · body · feet · acc 중 하나여야 합니다 (아이템 {})",
                           dl.fileLine, slotText, itemId);
                return false;
            }
            // 직업 — 0 = 공용 · 그 밖은 직업 표 번호(빈칸도 공용으로 읽는다)
            int64_t job = 0;
            if (!ParseIntOrBlank(jobText, job) ||
                (job != 0 && (job < 0 || job > CJobTable::MAX_JOB_ID || !jobs.Has(static_cast<int32_t>(job)))))
            {
                SLOG_ERROR("[ItemTable] {}줄: job \"{}\" 가 직업 표(JobTable.csv)에 없습니다 — 0(공용)이나 직업 번호 (아이템 {})",
                           dl.fileLine, jobText, itemId);
                return false;
            }
            int64_t reqLevel = 0;
            if (!ParseInt(lvText, reqLevel) || reqLevel < MIN_REQ_LEVEL || reqLevel > MAX_REQ_LEVEL)
            {
                SLOG_ERROR("[ItemTable] {}줄: reqLevel \"{}\" 는 {}~{} 여야 합니다 (아이템 {})",
                           dl.fileLine, lvText, MIN_REQ_LEVEL, MAX_REQ_LEVEL, itemId);
                return false;
            }
            // 능력치 — 하나 이상(아무것도 안 주는 장비는 오타 · 버프 표 ⑷ 와 같은 규칙) · 버프 표와 같은 읽기 + add 만 · root 금지
            if (modsText.empty())
            {
                SLOG_ERROR("[ItemTable] {}줄: mods 항목이 비어 있습니다 — 장비는 능력치를 하나 이상 (아이템 {})", dl.fileLine, itemId);
                return false;
            }
            std::string why;
            if (!ParseStatMods(modsText, d.mods, d.modCount, why))
            {
                SLOG_ERROR("[ItemTable] {}줄: mods {} (아이템 {})", dl.fileLine, why, itemId);
                return false;
            }
            for (int32_t i = 0; i < d.modCount; ++i)
            {
                // 장비 몫은 바탕에 더하는 값이라 add 만 — pct · mul 은 버프 몫의 차례(CStatSystem::BuildStats)다
                if (d.mods[i].kind != BuffModKind::ADD)
                {
                    SLOG_ERROR("[ItemTable] {}줄: mods 항목 \"{}\" — 장비는 add 만 됩니다 (아이템 {})", dl.fileLine, ModItemText(modsText, i), itemId);
                    return false;
                }
                // 묶임은 걸리고 풀리는 상태다 — 끼운 동안 내내 못 움직이는 장비는 뜻이 없다
                if (d.mods[i].stat == BuffStat::ROOT)
                {
                    SLOG_ERROR("[ItemTable] {}줄: mods 항목 \"{}\" — 장비는 root 를 못 씁니다 (아이템 {})", dl.fileLine, ModItemText(modsText, i), itemId);
                    return false;
                }
            }
            d.job      = static_cast<int32_t>(job);
            d.reqLevel = static_cast<int32_t>(reqLevel);
        }

        d.itemId   = static_cast<int32_t>(itemId);
        d.name     = cell[1];
        d.store    = isMoney ? ItemStore::MONEY : ItemStore::SLOT;
        d.tab      = tab;
        d.maxStack = static_cast<int32_t>(maxStack);
        d.healHp   = static_cast<int32_t>(healHp);
        d.healMp   = static_cast<int32_t>(healMp);
        d.price    = static_cast<int32_t>(price);
        d.tradable = (trade == 1);

        // ⑼ 소비 아이템은 써서 무슨 일이 일어나야 한다 — 「효과가 있나」는 ItemDef::HasEffect 하나만 답한다.
        //    「이 빌드에서 쓸 수 있나」(IsUsable)를 묻지 않는 까닭 — 스킬을 끈 빌드도 마력 물약 줄을 받아야 서버가 뜬다(ItemTable.h)
        if (d.tab == InvTab::USE && !d.HasEffect())
        {
            SLOG_ERROR("[ItemTable] {}줄: 소비 아이템인데 쓸 효과가 없습니다 — healHp 나 healMp 가 1 이상이어야 합니다 (아이템 {})",
                       dl.fileLine, itemId);
            return false;
        }

        if (static_cast<int64_t>(_rows.size()) <= itemId)
            _rows.resize(static_cast<size_t>(itemId) + 1);
        _rows[static_cast<size_t>(itemId)] = std::move(d);
        ++_count;
        if (isMoney)
            _moneyId = static_cast<int32_t>(itemId);
        if (!isMoney)
            ++perTab[static_cast<int>(tab)];   // 돈 줄의 탭은 COUNT — 색인으로 쓰면 배열 밖이다
        if (tab == InvTab::EQUIP)
            ++perPart[static_cast<int>(_rows[static_cast<size_t>(itemId)].equipSlot)];
    }

    // 탭별 개수 — 탭 이름을 박아 쓰지 않고 표를 돈다(넷째 탭이 생겨도 로그에서 안 빠진다)
    std::string byTab;
    for (unsigned i = 0; i < static_cast<unsigned>(InvTab::COUNT); ++i)
    {
        if (i > 0)
            byTab += " · ";
        byTab += TAB_NAMES[i].display;
        byTab += ' ';
        byTab += std::to_string(perTab[i]);
    }
    std::string byPart;   // 부위별 장비 수 — 탭과 같은 꼴로 표를 돈다
    for (unsigned i = 0; i < static_cast<unsigned>(EquipSlot::COUNT); ++i)
    {
        if (i > 0)
            byPart += " · ";
        byPart += PART_NAMES[i].display;
        byPart += ' ';
        byPart += std::to_string(perPart[i]);
    }
    SLOG_INFO("[ItemTable] {} — 아이템 {}개 ({} · 돈 {}) · 장비 {}", path, _count, byTab, moneyRows, byPart);
    return true;
}

#endif // USE_INVENTORY
