#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "BuildConfig.h"   // USE_ENHANCE — 안 읽으면 아래 #if 가 조용히 0 이 된다

#if USE_ENHANCE

// ==========================================================================
// CEnhanceTable — 장비 강화 표 (Run/bin/EnhanceTable.csv · 12-16 장비 강화 설계 1절)
//
// [무엇] 한 줄 = 「단계 level−1 → level 시도」. 성공하든 실패하든 cost 를 내고, successPct % 로 성공한다.
//        attack 은 그 단계인 무기가 더하는 공격력의 합(누적)이다 — 단계마다 더하는 몫이 아니다.
//        줄 수가 곧 최고 단계다(코드 상한 ENHANCE_LEVEL_CAP 20 — 와이어 u8 · 웹 칸에 「+20」까지 들어간다).
//        웹도 같은 파일을 읽는다(serve.js /data/EnhanceTable.csv) — 비용 · 확률을 창에 보인다.
//
// [거부하면 안 띄운다] 줄 0개 · 20개 초과 · 칸이 4개가 아님 · level 이 1부터 빠짐없이 이어지지 않음 · cost 1..MONEY_MAX 밖 ·
//        successPct 0..100 밖 · attack 0..10000 밖이거나 앞 줄보다 작음. 문구는 「[EnhanceTable] N줄: …」 — N 은 파일 줄 번호(다른 표와 같다).
//
// [표보다 높은 단계] 표를 줄인 패치 뒤에는 DB 에 표 최대보다 높은 단계(20 이하)가 남을 수 있다 — 불러오기는 그대로 넣는다.
//        공격력은 마지막 줄 값(AttackAt) · 강화 요청은 MAX_LEVEL 이다(CEnhanceSystem).
//
// [토글] USE_ENHANCE 를 끈 빌드는 이 표를 안 읽는다 — 칸의 단계(Item::enhance)는 남지만 공격력에 안 더한다(BuildConfig.h).
// ==========================================================================
struct EnhanceRow
{
    int64_t cost       = 0;   // 한 번 시도의 비용(전) — 성공 · 실패 모두 낸다
    int32_t successPct = 0;   // 성공 확률(%) 0..100
    int32_t attack     = 0;   // 이 단계인 끼운 무기가 더하는 공격력(누적)
};

class CEnhanceTable
{
public:
    static constexpr int32_t MAX_ATTACK = 10000;   // attack 칸 상한 — 오타 하나가 공격력을 터뜨리지 않게

    // 파일을 읽어 표를 세운다. 실패하면 false 이고 까닭을 로그로 남긴다 — main 이 서버를 안 띄운다.
    bool Load(const std::string& path);

    // 표의 최고 단계(= 줄 수 · 1..ENHANCE_LEVEL_CAP)
    int32_t MaxLevel() const { return static_cast<int32_t>(_rows.size()); }

    // 단계 level 로 가는 시도의 줄(1..MaxLevel). 밖이면 nullptr
    const EnhanceRow* Row(int32_t level) const;

    // 그 단계인 끼운 무기가 더하는 공격력 — 0 이면 0, 1..최고면 그 줄, 최고를 넘으면 마지막 줄 값(위 [표보다 높은 단계])
    int32_t AttackAt(int32_t level) const;

private:
    std::vector<EnhanceRow> _rows;   // [0] = 단계 1
};

#endif // USE_ENHANCE
