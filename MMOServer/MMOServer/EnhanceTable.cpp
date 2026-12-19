#include "EnhanceTable.h"

#if USE_ENHANCE

#include <Common/ErrorLog.h>
#include <Data/GameDataCsv.h>
#include <Protocol/Protocol.h>   // ENHANCE_LEVEL_CAP
#include "Item.h"                // MONEY_MAX — 비용 상한

using GameDataCsv::DataLine;
using GameDataCsv::ReadDataLines;
using GameDataCsv::SplitCsv;
using GameDataCsv::ParseInt;

bool CEnhanceTable::Load(const std::string& path)
{
    _rows.clear();

    std::vector<DataLine> lines;
    if (!ReadDataLines(path, lines))
    {
        SLOG_ERROR("[EnhanceTable] 파일을 못 엽니다: {}", path);
        return false;
    }
    if (lines.empty())
    {
        SLOG_ERROR("[EnhanceTable] 값 줄이 하나도 없습니다 — 최고 단계가 0 이면 아무것도 강화할 수 없습니다: {}", path);
        return false;
    }

    std::vector<std::string> cell;
    for (const DataLine& dl : lines)
    {
        // ⓪ 줄 수 — 최고 단계 상한(와이어 u8 · 웹 칸 「+20」)
        if (static_cast<int32_t>(_rows.size()) >= ENHANCE_LEVEL_CAP)
        {
            SLOG_ERROR("[EnhanceTable] {}줄: 줄이 {}개를 넘습니다 — 최고 단계 상한(ENHANCE_LEVEL_CAP)", dl.fileLine, ENHANCE_LEVEL_CAP);
            return false;
        }

        SplitCsv(dl.text, cell);
        if (cell.size() != 4)
        {
            SLOG_ERROR("[EnhanceTable] {}줄: 칸이 {}개입니다 — level,cost,successPct,attack 넷이어야 합니다", dl.fileLine, cell.size());
            return false;
        }

        int64_t level = 0, cost = 0, successPct = 0, attack = 0;
        if (!ParseInt(cell[0], level) || !ParseInt(cell[1], cost) || !ParseInt(cell[2], successPct) || !ParseInt(cell[3], attack))
        {
            SLOG_ERROR("[EnhanceTable] {}줄: 숫자가 아닌 칸이 있습니다 — \"{}\"", dl.fileLine, dl.text);
            return false;
        }

        // ⑴ 단계 — 1부터 빠짐없이 · 겹침 없이(색인이 곧 단계라 구멍이 배열 구멍이 된다)
        const int64_t expected = static_cast<int64_t>(_rows.size()) + 1;
        if (level != expected)
        {
            SLOG_ERROR("[EnhanceTable] {}줄: 단계가 {} 여야 하는데 {} 입니다 — 1부터 빠짐없이 이어져야 합니다", dl.fileLine, expected, level);
            return false;
        }

        // ⑵ 비용 — 1..들 수 있는 돈 상한. 0 이면 공짜 강화, 상한 밖이면 아무도 못 낸다
        if (cost < 1 || cost > MONEY_MAX)
        {
            SLOG_ERROR("[EnhanceTable] {}줄: cost {} 는 1~{} 여야 합니다 (단계 {})", dl.fileLine, cost, MONEY_MAX, level);
            return false;
        }

        // ⑶ 확률 — 0(늘 실패) ~ 100(늘 성공)
        if (successPct < 0 || successPct > 100)
        {
            SLOG_ERROR("[EnhanceTable] {}줄: successPct {} 는 0~100 이어야 합니다 (단계 {})", dl.fileLine, successPct, level);
            return false;
        }

        // ⑷ 공격력 — 0..상한 · 앞 줄 이상(누적값이라 단계가 오르면 줄면 안 된다)
        if (attack < 0 || attack > MAX_ATTACK)
        {
            SLOG_ERROR("[EnhanceTable] {}줄: attack {} 는 0~{} 여야 합니다 (단계 {})", dl.fileLine, attack, MAX_ATTACK, level);
            return false;
        }
        if (!_rows.empty() && attack < _rows.back().attack)
        {
            SLOG_ERROR("[EnhanceTable] {}줄: attack {} 가 앞 단계의 {} 보다 작습니다 — 누적값이라 줄면 안 됩니다 (단계 {})",
                       dl.fileLine, attack, _rows.back().attack, level);
            return false;
        }

        EnhanceRow r;
        r.cost       = cost;
        r.successPct = static_cast<int32_t>(successPct);
        r.attack     = static_cast<int32_t>(attack);
        _rows.push_back(r);
    }

    SLOG_INFO("[EnhanceTable] {} — 최고 단계 {}", path, _rows.size());
    return true;
}

const EnhanceRow* CEnhanceTable::Row(int32_t level) const
{
    if (level < 1 || level > MaxLevel())
        return nullptr;
    return &_rows[static_cast<size_t>(level - 1)];
}

int32_t CEnhanceTable::AttackAt(int32_t level) const
{
    if (level <= 0 || _rows.empty())
        return 0;
    if (level > MaxLevel())
        return _rows.back().attack;   // 표를 줄인 패치 — 마지막 줄 값(헤더 [표보다 높은 단계])
    return _rows[static_cast<size_t>(level - 1)].attack;
}

#endif // USE_ENHANCE
