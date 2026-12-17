#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "BuildConfig.h"
#include <Protocol/Protocol.h>   // InvTab — 아이템이 어느 탭에 들어가나
#include "Item.h"                // MONEY_MAX — 값 상한
#include "BuffTable.h"           // BuffMod · MAX_BUFF_MODS — 장비 mods 는 버프 표와 같은 꼴(12-17)

class CJobTable;

#if USE_INVENTORY

// ==========================================================================
// CItemTable — 아이템 정의 (이름 · 담는 자리 · 탭 · 쌓임 한도 · 회복량(체력·마력) · 값 · 장비의 부위 · 직업 · 요구 레벨 · 능력치)
//
// [어디 것이냐] 기획 데이터다(Run/bin/ItemTable.csv). 가방 안의 "무엇이 몇 개"만 유저 데이터다.
//        웹 클라도 같은 파일을 직접 읽어 이름·그림을 그린다 — 두 벌로 적으면 어긋난다.
//        판정(쌓임 한도·회복량)은 서버만 한다.
//
// [쌓임 한도] 종류로 가르지 않는다 — 규칙은 "같은 아이템이면 maxStack 까지 합친다" 한 줄이고,
//        장비는 maxStack 이 1 이라 저절로 안 쌓인다. 그래서 로드가 "장비인데 1 이 아님"을 막는다.
//
// [색인] 번호가 곧 색인이다. 번호는 성기게 써도 된다(1001·2001 식) — 구멍은 itemId 0 인 빈 행.
//        번호 상한을 두는 이유는 오타 하나(100000)가 배열을 통째로 키우지 않게.
//
// [담는 자리] 아이템은 가방 칸에 담기거나(store = SLOT — 탭이 칸 구간을 정한다) 돈에 더해진다(store = MONEY — 표의 tab 칸 값 money).
//        돈은 탭이 아니다 — 탭은 와이어·DB 의 칸 구간이고(Protocol.h INV_TAB_RANGES), 돈은 칸이 아니라 숫자 하나다.
//        그래서 돈 줄의 tab 은 개수 표시(InvTab::COUNT)이고, 칸 구간을 쓰는 자리(넣기·불러오기·끼우기·쓰기)는 store 를 먼저 가른다.
//        돈 줄은 표에 하나만 · 쌓임 한도 = 땅 한 무더기 최대(MAX_MONEY_STACK) · 값·효과 0 · 장비 칸 빈칸.
// [값] price = 상점이 파는 값(전). 사들이는 값은 상점 규칙이 이 값에서 계산한다(CShopSystem). 0 = 상점에서 사고팔 수 없다.
// [거래] trade = 1 이면 거래창에 올릴 수 있다 · 0 = 못 올린다(던파 거래 제한 플래그 꼴 — trade-plan.md). 판정은 거래 규칙(CTradeSystem)이 묻는다.
//        돈 줄의 값은 쓰지 않는다 — 돈은 칸이 아니라 거래창의 돈 칸으로 옮긴다.
// [장비] 12-17 보호구 · 장신구 — 장비 줄만 slot(부위) · job(0 = 공용) · reqLevel(1~99) · mods(능력치)를 쓴다. 장비가 아닌 줄은 넷 다 빈칸이나 0.
//        능력치를 주는 길은 mods 하나다(옛 attack 칸을 지우고 attack:add:값 으로 옮겼다). mods 는 버프 표와 같은 읽기(ParseStatMods) + 「add 만 · root 금지」.
//        직업 · 레벨은 끼울 때만 본다(CItemSystem::CheckEquip) — 직업은 못 바꾸고 레벨은 안 내려가서(운영자 /level 만 예외 · 벗기지 않는다).
// ==========================================================================
enum class ItemStore : uint8_t
{
    SLOT,    // 가방 칸 — 탭 구간 안
    MONEY,   // 돈 — 가방의 돈 칸에 더한다(칸을 안 쓴다)
};

struct ItemDef
{
    int32_t     itemId   = 0;              // 0 = 이 번호의 아이템은 없다(배열 구멍)
    std::string name;                      // UTF-8. 서버는 로그·명령 답에만 쓴다
    ItemStore   store    = ItemStore::SLOT;   // 어디에 담기나 — 위 [담는 자리]
    InvTab      tab      = InvTab::COUNT;     // 칸 아이템의 탭 · 돈이면 COUNT
    int32_t     maxStack = 0;              // 한 칸에 몇 개까지
    int32_t     healHp   = 0;              // 소비 아이템을 쓰면 채우는 체력 (그 밖은 0)
    int32_t     healMp   = 0;              // 소비 아이템을 쓰면 채우는 마력 (그 밖은 0) — 한 물약 한 효과(healHp 와 둘 다 1 이상이면 로드가 막는다)
    int32_t     price    = 0;              // 상점 값(전) — 위 [값]. 0 = 사고팔 수 없다
    bool        tradable = false;          // 거래창에 올릴 수 있나 — 위 [거래]. 표의 trade 칸(1 · 0)
    // 장비만(위 [장비]) — 장비가 아니면 아래 다섯은 기본값 그대로다
    EquipSlot   equipSlot = EquipSlot::COUNT;  // 끼우면 가는 착용 칸(부위) · 장비가 아니면 COUNT
    int32_t     job       = 0;             // 끼울 수 있는 직업 — 0 = 공용(직업 표 번호만 · 로드가 대조)
    int32_t     reqLevel  = 0;             // 끼울 수 있는 가장 낮은 레벨 1~99 · 장비가 아니면 0
    BuffMod     mods[MAX_BUFF_MODS];       // 끼우면 더하는 능력치 — 모두 add · root 없음(로드가 막는다)
    int32_t     modCount  = 0;             // 장비면 1~MAX_BUFF_MODS

    bool IsEquip() const { return tab == InvTab::EQUIP; }

    // 효과가 있나 — 표 읽기가 묻는다(소비 아이템인데 효과 칸이 다 0이면 거부). 빌드와 무관하다 — 한 표를 모든 빌드가 읽는다.
    bool HasEffect() const { return healHp > 0 || healMp > 0; }

    // 이 빌드에서 쓸 수 있나 — 사용 판정(CItemSystem::CheckUseItem)이 묻는다. 이 물음의 답은 여기 하나다(10-08 2차 검사 8번).
    //   마력 회복은 스킬(USE_SKILL)을 켠 빌드에서만 친다 — 마력이 없는 빌드에서 마력 물약은 NOT_USABLE 이다(표는 받아 준다).
    //   예전엔 표 읽기와 사용 판정이 같은 조건을 따로 적어, 한쪽만 풀면 「표는 받아 주는데 못 쓰는 아이템」이 생길 수 있었다.
    //   그래서 한 함수로 모았는데, 마력이 생기며 두 물음의 답이 빌드마다 달라졌다(10-11) — 하나로 두면 스킬을 끈 빌드가
    //   마력 물약 줄에서 표 읽기를 거부해 서버가 안 뜨거나, 그걸 피하려고 사용 판정에 조건을 따로 적게 된다.
    //   그래서 물음마다 한 곳(위 HasEffect · 이 함수)에서 답한다. 효과(버프 등)가 늘면 두 함수를 같이 넓힌다.
    bool IsUsable() const
    {
#if USE_SKILL
        return tab == InvTab::USE && (healHp > 0 || healMp > 0);
#else
        return tab == InvTab::USE && healHp > 0;
#endif
    }
};

class CItemTable
{
public:
    static constexpr int32_t MAX_ITEM_ID = 10000;
    static constexpr int32_t MAX_STACK       = 9999;     // 칸 아이템의 쌓임 한도 상한
    static constexpr int32_t MAX_MONEY_STACK = 100000;   // 돈 줄의 쌓임 한도 상한 = 땅 한 무더기 최대(원본 「바닥에 버릴 수 있는 돈 10만전」)
    static constexpr int32_t MIN_REQ_LEVEL   = 1;        // 장비 reqLevel 범위 — 사용자 결정(12-17). 만렙(레벨 표)과 따로 둔다 — 표 읽기 차례가 레벨 표에 안 묶이게
    static constexpr int32_t MAX_REQ_LEVEL   = 99;
    // 칸 자리 — 머리줄 itemId,name,tab,maxStack,healHp,icon,healMp,price,trade,look,slot,job,reqLevel,mods(열넷)
    static constexpr size_t  COL_SLOT = 10, COL_JOB = 11, COL_REQ_LEVEL = 12, COL_MODS = 13;
    static constexpr size_t  COL_MIN  = 9;    // itemId~trade — look 부터는 끝이 비면 SplitCsv 가 맨 끝 빈 칸을 떨군다
    static constexpr size_t  COL_MAX  = 14;

    // 파일을 읽어 표를 세운다. 실패하면 false 이고 까닭을 로그로 남긴다 — main 이 서버를 안 띄운다.
    //   jobs = 장비 줄의 job 칸을 대조할 직업 표(먼저 읽혀 있어야 한다 — CGameDataFiles::LoadAll)
    bool Load(const std::string& path, const CJobTable& jobs);

    // 없는 번호면 nullptr — 명령·불러오기가 "없는 아이템"을 가르는 유일한 길이다.
    const ItemDef* Find(int32_t itemId) const
    {
        if (itemId <= 0 || itemId >= static_cast<int32_t>(_rows.size()))
            return nullptr;
        const ItemDef& d = _rows[static_cast<size_t>(itemId)];
        return d.itemId == 0 ? nullptr : &d;
    }

    int32_t Count() const { return _count; }
    // 번호 범위의 끝(가장 큰 번호 + 1) — 이름으로 찾는 명령(/item 작은 물약)이 1 부터 여기 앞까지 Find 로 돈다(구멍은 Find 가 nullptr)
    int32_t IdEnd() const { return static_cast<int32_t>(_rows.size()); }
    // 돈 줄의 번호 — 표에 돈 줄이 없으면 0. 돈을 땅에 놓을 때 쓴다(퀘스트 돈 보상이 넘쳐 발밑에 놓일 때 — 드랍 표는 번호를 표에 직접 적는다)
    int32_t MoneyItemId() const { return _moneyId; }

private:
    std::vector<ItemDef> _rows;   // 색인 = 아이템 번호. 구멍은 itemId 0
    int32_t _count = 0;           // 실제로 정의된 아이템 수
    int32_t _moneyId = 0;         // 돈 줄의 번호(하나만 — 둘째는 Load 가 거절) · 0 = 없음
};

// 탭의 파일 속 이름(equip·use·etc)과 사람이 읽는 이름(장비·소비·기타) — InvTab 순서.
//   글자 → enum 은 이 표를 돈다(탭마다 if 를 쓰지 않는다).
const char* InvTabFileName(InvTab tab);
const char* InvTabDisplayName(InvTab tab);

// 부위의 파일 속 이름(weapon · head · body · feet · acc) — EquipSlot 순서. 지표 라벨(mmo_equip_part_total{part})도 이 글자다.
//   범위 밖이면 "?"
const char* EquipSlotFileName(EquipSlot slot);

#endif // USE_INVENTORY
