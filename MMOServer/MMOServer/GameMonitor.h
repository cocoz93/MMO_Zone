// ==========================================================================
// CGameMonitor — 게임 컨텐츠 지표 저장소
//
// [책임]
//  - 게임 컨텐츠(전투 등)의 지표를 담는다. 담기만 하고 노출은 CMonitorServer가 한다
//
// [왜 코어와 나눴나]
//  CMonitorManager는 ServerCore 서브모듈에 있다. 게임 지표를 거기 넣으면
//  코어를 쓰는 다른 프로젝트까지 쓰지도 않는 필드를 함께 지게 된다.
//  그래서 그릇을 게임 쪽에 따로 두고 상속·포함 없이 독립시킨다 — 코어는 이 파일을 모른다.
//  (Counter만 코어에서 빌려 쓴다. 지표가 아니라 원자 카운터 타입이다)
//
// [소유권]
//  - main()이 값으로 소유, CGameServer/CMonitorServer가 레퍼런스로 참조
//    (CMonitorManager와 같은 방식)
// ==========================================================================
#pragma once

#include "BuildConfig.h"      // USE_MONSTER — 몬스터 카운터 묶음을 토글 안에 둔다
#include "MonitorManager.h"   // Counter — 원자 카운터 타입만 빌려 쓴다 (코어 지표는 참조하지 않음)
#include "Inventory.h"        // USE_INVENTORY — 넣기 결과 사유(InvAddResult) 수만큼 칸을 잡는다
#include "GroundItem.h"       // USE_DROP — 땅에서 빠진 까닭(GroundItemRemoval, 땅 아이템 관리자의 어휘) 수만큼 칸을 잡는다
#include "ItemSystem.h"       // USE_INVENTORY — 쓰기·장착 거절 사유(UseItemReject·EquipReject) 수만큼 칸을 잡는다
#include "SkillSystem.h"      // USE_SKILL — 스킬 거절 사유(SkillReject) 수만큼 칸을 잡는다
#include "Buff.h"             // USE_COMBAT — 버프 표 상한(MAX_BUFF_ROWS)·끝난 사유(BuffEnd) 수만큼 칸을 잡는다
#include "SkillTable.h"       // USE_SKILL — 스킬 표 줄 수 상한(MAX_SKILL_ROWS)만큼 시전 칸을 잡는다
#include "EnterGate.h"        // 입장 번호 판정(EnterCodeResult) 수만큼 칸을 잡는다
#include "MapManager.h"       // 존 이동 요청 결과(ZoneChangeReject — 맵 관리자의 어휘) 수만큼 칸을 잡는다
#include "Zone.h"             // USE_SKILL — 이동 스킬의 갈 자리 거절 까닭(LandCheck — 존의 어휘) 수만큼 칸을 잡는다
#include <Protocol/PartyNoticeName.h>   // 존 서버가 낸 파티 거절의 지표 이름
#include "Room.h"             // USE_PARTY — 방 들어가기 결과(RoomEntryReject) 수만큼 칸을 잡는다
#include "ShopSystem.h"       // USE_SHOP — 사고팔기 거절 사유(ShopReject) 수만큼 칸을 잡는다
#include "StorageSystem.h"    // USE_STORAGE — 창고 거절 사유(StorageReject) 수만큼 칸을 잡는다
#include "EnhanceSystem.h"    // USE_ENHANCE — 강화 거절 사유(EnhanceReject) 수만큼 칸을 잡는다
#include "QuestRules.h"       // USE_QUEST — 퀘스트 거절 사유(QuestReject) 수만큼 칸을 잡는다

// [사유 enum 의 집 — 규칙 하나] 사유는 그것을 정하는 층의 헤더에 산다(10-06, 아키텍처 전수검사 7번).
//   존·엔티티 층이 정하는 것: GroundItemRemoval·PickupReject(GroundItem.h) · ZoneChangeReject(MapManager.h) · InvAddResult(Inventory.h)
//   규칙 클래스가 정하는 것: UseItemReject·EquipReject(ItemSystem.h — 10-08 판정이 게임 서버에서 CItemSystem 으로 옮겨 감) ·
//                          SkillReject(SkillSystem.h)
//   게임 서버가 정하는 것: PickupFail(와이어 enum 그대로 — 정하는 쪽이 패킷을 아는 층이라 변환이 없다) ·
//                        InvLoadSkip·ChatCommandReject·PortalReject(카운터만 쓰는 사유라 여기)
//   여기(카운터)는 COUNT 로 칸을 잡고 이름표를 두는 자리일 뿐, 사유를 정하지 않는다.

#if USE_TRADE
// 거래의 지표 라벨 둘 — 거절(TradeFail)·끝(TradeEnd)은 와이어 enum 그대로다(Protocol.h 거래 절 · TradeSystem.h [와이어 enum 을 그대로 쓴다])
inline const char* TradeFailName(TradeFail r)
{
    static_assert(static_cast<int>(TradeFail::COUNT) == 18, "TradeFail 을 늘렸으면 이름도 붙일 것");
    switch (r)
    {
    case TradeFail::NO_TARGET:        return "no_target";
    case TradeFail::SELF:             return "self";
    case TradeFail::NOT_IN_REACH:     return "not_in_reach";
    case TradeFail::DEAD:             return "dead";
    case TradeFail::TARGET_DEAD:      return "target_dead";
    case TradeFail::TARGET_BUSY:      return "target_busy";
    case TradeFail::SELF_BUSY:        return "self_busy";
    case TradeFail::NO_REQUEST:       return "no_request";
    case TradeFail::NOT_IN_TRADE:     return "not_in_trade";
    case TradeFail::CLOSED:           return "closed";
    case TradeFail::BAD_SLOT:         return "bad_slot";
    case TradeFail::ALREADY_OFFERED:  return "already_offered";
    case TradeFail::NOT_TRADABLE:     return "not_tradable";
    case TradeFail::BAD_COUNT:        return "bad_count";
    case TradeFail::ITEMS_FULL:       return "items_full";
    case TradeFail::NOT_ENOUGH_MONEY: return "not_enough_money";
    case TradeFail::NOT_HERE:         return "not_here";
    case TradeFail::ITEM_CHANGED:     return "item_changed";
    case TradeFail::COUNT:            break;
    }
    return "?";
}

inline const char* TradeEndName(TradeEnd r)
{
    static_assert(static_cast<int>(TradeEnd::COUNT) == 11, "TradeEnd 를 늘렸으면 이름도 붙일 것");
    switch (r)
    {
    case TradeEnd::DONE:         return "done";
    case TradeEnd::CANCELLED:    return "cancelled";
    case TradeEnd::DECLINED:     return "declined";
    case TradeEnd::EXPIRED:      return "expired";
    case TradeEnd::LEFT:         return "left";
    case TradeEnd::DEAD:         return "dead";
    case TradeEnd::NOT_IN_REACH: return "not_in_reach";
    case TradeEnd::BAG_FULL:     return "bag_full";
    case TradeEnd::MONEY_FULL:   return "money_full";
    case TradeEnd::CHANGED:      return "changed";
    case TradeEnd::SAVE_DELAY:   return "save_delay";
    case TradeEnd::COUNT:        break;
    }
    return "?";
}
#endif

#if USE_DUEL
// 결투의 지표 라벨 둘 — 거절(DuelFail)·끝(DuelEnd)은 와이어 enum 그대로다(Protocol.h 결투 절 · 거래와 같은 규칙)
inline const char* DuelFailName(DuelFail r)
{
    static_assert(static_cast<int>(DuelFail::COUNT) == 7, "DuelFail 을 늘렸으면 이름도 붙일 것");
    switch (r)
    {
    case DuelFail::NO_TARGET:   return "no_target";
    case DuelFail::SELF:        return "self";
    case DuelFail::DEAD:        return "dead";
    case DuelFail::TARGET_DEAD: return "target_dead";
    case DuelFail::SELF_BUSY:   return "self_busy";
    case DuelFail::TARGET_BUSY: return "target_busy";
    case DuelFail::NO_REQUEST:  return "no_request";
    case DuelFail::COUNT:       break;
    }
    return "?";
}

inline const char* DuelEndName(DuelEnd r)
{
    static_assert(static_cast<int>(DuelEnd::COUNT) == 5, "DuelEnd 를 늘렸으면 이름도 붙일 것");
    switch (r)
    {
    case DuelEnd::DEFEATED: return "defeated";
    case DuelEnd::DECLINED: return "declined";
    case DuelEnd::EXPIRED:  return "expired";
    case DuelEnd::LEFT:     return "left";
    case DuelEnd::DEAD:     return "dead";
    case DuelEnd::COUNT:    break;
    }
    return "?";
}
#endif

#if USE_MAIL
// 우편의 지표 라벨 둘 — 결과(MailResult)는 와이어 enum 그대로다(Protocol.h 우편 절 · 거래와 같은 규칙). 지표가 모든 값을 0 부터 내보낸다
inline const char* MailResultName(MailResult r)
{
    static_assert(static_cast<int>(MailResult::COUNT) == 28, "MailResult 를 늘렸으면 이름도 붙일 것");
    switch (r)
    {
    case MailResult::OK:               return "ok";
    case MailResult::BUSY:             return "busy";
    case MailResult::NOT_HERE:         return "not_here";
    case MailResult::DEAD:             return "dead";
    case MailResult::NO_CHARACTER:     return "no_character";
    case MailResult::DB_ERROR:         return "db_error";
    case MailResult::BAD_NAME:         return "bad_name";
    case MailResult::BAD_TEXT:         return "bad_text";
    case MailResult::BAD_MONEY:        return "bad_money";
    case MailResult::BAD_SLOT:         return "bad_slot";
    case MailResult::BAD_COUNT:        return "bad_count";
    case MailResult::NOT_TRADABLE:     return "not_tradable";
    case MailResult::NOT_ENOUGH_MONEY: return "not_enough_money";
    case MailResult::NO_TARGET:        return "no_target";
    case MailResult::SELF:             return "self";
    case MailResult::TARGET_DELETED:   return "target_deleted";
    case MailResult::TARGET_FULL:      return "target_full";
    case MailResult::BAG_CHANGED:      return "bag_changed";
    case MailResult::GONE:             return "gone";
    case MailResult::NO_ATTACH:        return "no_attach";
    case MailResult::CANNOT_DELETE:    return "cannot_delete";
    case MailResult::ITEM_UNKNOWN:     return "item_unknown";
    case MailResult::BAG_FULL:         return "bag_full";
    case MailResult::MONEY_FULL:       return "money_full";
    case MailResult::ACC_OFFLINE:      return "acc_offline";
    case MailResult::ACC_TIMEOUT:      return "acc_timeout";
    case MailResult::OTHER_CHARACTER:  return "other_character";
    case MailResult::ENHANCED:         return "enhanced";
    case MailResult::COUNT:            break;
    }
    return "?";
}

inline const char* MailTabName(MailTab t)
{
    static_assert(static_cast<int>(MailTab::COUNT) == 2, "MailTab 을 늘렸으면 이름도 붙일 것");
    switch (t)
    {
    case MailTab::CHARACTER: return "character";
    case MailTab::ACCOUNT:   return "account";
    case MailTab::COUNT:     break;
    }
    return "?";
}
#endif

#if USE_DROP
// 줍기 거절 사유의 지표 라벨 — 와이어 enum(Protocol.h PickupFail) 그대로 센다. 존의 판정(PickupReject)은 게임 서버가
//   와이어 값으로 바꾸고, 가방이 찬 것(TAB_FULL)은 게임 서버가 정하므로 세는 자리가 게임 서버(RecvPickup) 하나다.
inline const char* PickupFailName(PickupFail r)
{
    static_assert(static_cast<int>(PickupFail::COUNT) == 5, "PickupFail 을 늘렸으면 이름도 붙일 것");
    switch (r)
    {
    case PickupFail::DEAD:       return "dead";
    case PickupFail::NO_ITEM:    return "no_item";
    case PickupFail::NOT_OWNER:  return "not_owner";
    case PickupFail::TAB_FULL:   return "tab_full";
    case PickupFail::MONEY_FULL: return "money_full";   // 돈 상한(10-21) — 가방 넣기의 결과라 TAB_FULL 과 같은 자리(RecvPickup)에서 센다
    case PickupFail::COUNT:      break;
    }
    return "?";
}
#endif

// 존 이동 요청 결과의 지표 라벨 — 사유 enum 은 맵 관리자가 정한다(MapManager.h ZoneChangeReject). NONE 칸이 성공이다 —
//   성공·거절을 한 배열로 세야 「요청 수 = 칸의 합」이 되고, 한 분기를 빼먹으면 합이 안 맞아 드러난다. 세는 곳은 RecvZoneChange 한 곳.
inline const char* ZoneChangeResultName(ZoneChangeReject r)
{
    static_assert(static_cast<int>(ZoneChangeReject::COUNT) == 5, "ZoneChangeReject 를 늘렸으면 이름도 붙일 것");
    switch (r)
    {
    case ZoneChangeReject::NONE:      return "ok";
    case ZoneChangeReject::NOT_FOUND: return "not_found";
    case ZoneChangeReject::FULL:      return "full";
    case ZoneChangeReject::SAME_ZONE: return "same_zone";
    case ZoneChangeReject::NOT_ALLOWED: return "not_allowed";
    case ZoneChangeReject::COUNT:     break;
    }
    return "?";
}
constexpr int ZONE_CHANGE_RESULT_COUNT = static_cast<int>(ZoneChangeReject::COUNT);

// 포털 사용 거절 사유 — CEntryHandler::RecvPortalUse 가 정하고 카운터만 쓴다(와이어 값은 S2C_ZONE_CHANGE_FAIL 의 4·5 로 묶인다 —
//   클라에겐 「없음」과 「다른 맵의 포털」이 같은 답이지만, 세는 쪽에선 갈라 둬야 클라 버그인지 사람 조작인지 읽힌다).
enum class PortalReject : uint8_t
{
    NO_PORTAL,   // 포털 표에 없는 번호
    WRONG_MAP,   // 지금 맵의 포털이 아님
    TOO_FAR,     // 반경 밖
    DEAD,        // 죽은 채 — 답을 안 보낸다(존 이동 요청과 같다)
    ROOM,        // 방 맵 포털인데 방 판정에 걸림 — 사유는 mmo_room_entries_total(Room.h RoomEntryReject). 파티를 끈 빌드는 방 맵 포털이 늘 여기
    COUNT
};

inline const char* PortalRejectName(PortalReject r)
{
    static_assert(static_cast<int>(PortalReject::COUNT) == 5, "PortalReject 를 늘렸으면 이름도 붙일 것");
    switch (r)
    {
    case PortalReject::NO_PORTAL: return "no_portal";
    case PortalReject::WRONG_MAP: return "wrong_map";
    case PortalReject::TOO_FAR:   return "too_far";
    case PortalReject::DEAD:      return "dead";
    case PortalReject::ROOM:      return "room";
    case PortalReject::COUNT:     break;
    }
    return "?";
}
constexpr int PORTAL_REJECT_COUNT = static_cast<int>(PortalReject::COUNT);

#if USE_PARTY
// 방 들어가기 결과 — 판정(Room.h CheckRoomEntry)과 CPartyHandler::EnterRoom(번호 다 참)이 정한다. NONE 칸 = 방을 만들어 옮김
inline const char* RoomEntryResultName(RoomEntryReject r)
{
    static_assert(static_cast<int>(RoomEntryReject::COUNT) == 7, "RoomEntryReject 를 늘렸으면 이름도 붙일 것");
    switch (r)
    {
    case RoomEntryReject::NONE:         return "entered";
    case RoomEntryReject::NOT_IN_PARTY: return "not_in_party";
    case RoomEntryReject::NOT_LEADER:   return "not_leader";
    case RoomEntryReject::NOT_GATHERED: return "not_gathered";
    case RoomEntryReject::DEAD:         return "dead";
    case RoomEntryReject::LOCKED:       return "locked";
    case RoomEntryReject::FULL:         return "full";
    case RoomEntryReject::COUNT:        break;
    }
    return "?";
}

#endif

// 채팅 명령 거절 사유 — 넣기 거절(InvAddResult)과 따로 센다. 명령이 틀린 것과 가방이 찬 것은 다른 사실이다.
//   토글 밖 — 명령 틀(CCommandHandler 의 명령 표)은 늘 있고 명령 줄만 토글을 본다(_chat 묶음 · 게임 서버 나누기 14 단계 전에는 USE_INVENTORY 안).
enum class ChatCommandReject : uint8_t
{
    NOT_ADMIN,         // 운영자가 아니다
    UNKNOWN_COMMAND,   // 모르는 명령
    BAD_ARGS,          // 명령은 맞는데 인자가 틀렸다
    DEAD,              // 쓰러진 채다 — /gm 이 체력을 가득 채우면 부활 절차 없이 되살아난다 · /die 는 이미 쓰러졌다
    AMBIGUOUS_NAME,    // 이름 일부가 둘 이상에 걸렸다(/item 물약 — 후보 이름을 답한다 · 11-24 GM 명령)
    UNKNOWN_NAME,      // 그 이름 · 번호가 없다(/goto 맵 — /item 의 없는 아이템은 넣기 거절 unknown_item 으로 센다 · 그 전부터 그 칸이었다)
    GOTO_REJECTED,     // /goto 가 못 옮겼다 — 방 맵 · 이미 그 맵 · 들어갈 채널 없음 · 도착 자리가 막힌 칸(까닭은 답 글자 · CEntryHandler::GmGotoResult)
    REGEN_REJECTED,    // /regen 을 안 받았다 — 방 맵(방은 한 번만 깔기 · 보스 처치 = 클리어 규칙이 따로 · 11-24)
    QUEST_REJECTED,    // /quest 채움을 못 했다 — 진행 중이 아님 · 모으기 물건이 가방에 안 들어감(까닭은 답 글자 · QuestGmFill)
    SUMMON_REJECTED,   // /summon 을 안 받았다 — 방 보스를 방 밖에서 · 클리어된 방(까닭은 답 글자 · 11-25 바람 플레이 메모 조각 2)
    COUNT
};

inline const char* ChatCommandRejectName(ChatCommandReject r)
{
    static_assert(static_cast<int>(ChatCommandReject::COUNT) == 10, "사유를 늘렸으면 이름도 붙일 것");
    switch (r)
    {
    case ChatCommandReject::NOT_ADMIN:       return "not_admin";
    case ChatCommandReject::UNKNOWN_COMMAND: return "unknown_command";
    case ChatCommandReject::BAD_ARGS:        return "bad_args";
    case ChatCommandReject::DEAD:            return "dead";
    case ChatCommandReject::AMBIGUOUS_NAME:  return "ambiguous_name";
    case ChatCommandReject::UNKNOWN_NAME:    return "unknown_name";
    case ChatCommandReject::GOTO_REJECTED:   return "goto_rejected";
    case ChatCommandReject::REGEN_REJECTED:  return "regen_rejected";
    case ChatCommandReject::QUEST_REJECTED:  return "quest_rejected";
    case ChatCommandReject::SUMMON_REJECTED: return "summon_rejected";
    case ChatCommandReject::COUNT:           break;
    }
    return "?";
}

// 채팅 명령 — 쓴 수를 명령마다 센다(CCommandHandler 명령 표의 줄마다 한 칸). 토글 밖 — 줄이 빠진 빌드의 칸은 0 으로 남는다.
//   운영자 켜기(운영자 아닌 사람의 첫 /gm)는 따로 안 센다 — 표 밖이라서(CommandHandler.cpp Handle). 이어 켜지는 GM 모드는 GM 칸에 센다.
enum class ChatCommand : uint8_t
{
    ITEM,
    GM,
    DIE,
    PARTY,
    ACCMAIL,
    HELP,
    GOTO,
    LEVEL,
    REGEN,
    QUEST,
    JOB,
    SUMMON,
    COUNT
};

inline const char* ChatCommandName(ChatCommand c)
{
    static_assert(static_cast<int>(ChatCommand::COUNT) == 12, "명령을 늘렸으면 이름도 붙일 것");
    switch (c)
    {
    case ChatCommand::ITEM:    return "item";
    case ChatCommand::GM:      return "gm";
    case ChatCommand::DIE:     return "die";
    case ChatCommand::PARTY:   return "party";
    case ChatCommand::ACCMAIL: return "accmail";
    case ChatCommand::HELP:    return "help";
    case ChatCommand::GOTO:    return "goto";
    case ChatCommand::LEVEL:   return "level";
    case ChatCommand::REGEN:   return "regen";
    case ChatCommand::QUEST:   return "quest";
    case ChatCommand::JOB:     return "job";
    case ChatCommand::SUMMON:  return "summon";
    case ChatCommand::COUNT:   break;
    }
    return "?";
}

// 저장 묶음의 계기 — 묶음마다 꼭 하나(계기 칸 합 = 묶음 수). 저장소(CCharacterStore)가 묶음을 만드는 자리에서 정한다.
//   토글 밖 — 저장 지표는 USE_DB_WORKER=0 이어도 0 으로 노출된다(입장 지표와 같은 이유).
enum class SaveTrigger : uint8_t
{
    PERIOD,     // 주기(INI [DB] SavePeriodSec — 판정 참인 전원)
    TICK_END,   // 틱 끝 요청(가방 · 레벨업 · 다시 필요) — 목록의 사람 중 판정 참
    LEAVE,      // 나갈 때 — 떠난 기록의 첫 묶음 · 그 기록을 다시 실은 묶음
    SHUTDOWN,   // 종료 — 전원 + 확정 안 된 떠난 기록
    TRADE,      // 거래 — 두 사람의 짝 묶음(머리 둘을 하나씩 센다 · 실패 뒤 다시 낸 짝 · 종료 때 다시 낸 짝 포함)
    COUNT
};

inline const char* SaveTriggerName(SaveTrigger t)
{
    static_assert(static_cast<int>(SaveTrigger::COUNT) == 5, "SaveTrigger 를 늘렸으면 이름도 붙일 것");
    switch (t)
    {
    case SaveTrigger::PERIOD:   return "period";
    case SaveTrigger::TICK_END: return "tick_end";
    case SaveTrigger::LEAVE:    return "leave";
    case SaveTrigger::SHUTDOWN: return "shutdown";
    case SaveTrigger::TRADE:    return "trade";
    case SaveTrigger::COUNT:    break;
    }
    return "?";
}

// 틱 끝 요청의 사유 — 같은 틱에 한 사람이 여럿 올라와도 목록엔 한 번(그 중복은 안 센다).
// 직업 고르기 결과 — 칸마다 지표 라벨 하나
enum class JobChoose : uint8_t
{
    OK,        // 정해졌다
    ALREADY,   // 이미 고른 캐릭터
    BAD_JOB,   // 표에 없는 번호
    DEAD,      // 쓰러진 채
    COUNT
};

inline const char* JobChooseName(JobChoose r)
{
    static_assert(static_cast<int>(JobChoose::COUNT) == 4, "JobChoose 를 늘렸으면 이름도 붙일 것");
    switch (r)
    {
    case JobChoose::OK:      return "ok";
    case JobChoose::ALREADY: return "already";
    case JobChoose::BAD_JOB: return "bad_job";
    case JobChoose::DEAD:    return "dead";
    case JobChoose::COUNT:   break;
    }
    return "unknown";
}

// 다른 존 서버로 채널 바꾸기의 결과 — 이 갈래가 곧 지표 mmo_channel_move_total{result} 의 줄이다
enum class ChannelMoveResult : uint8_t
{
    OK,            // 입장 번호를 받아 내보냈다
    BUSY,          // 거래 · 거래 짝 고리 · 우편
    DEAD,
    NOT_HERE,      // 방 맵
    NOT_FOUND,     // 모르는 번호
    SAME_ZONE,     // 같은 존 서버 — 그 길은 C2S_ZONE_CHANGE 다
    NOT_ALLOWED,   // 개발용 입장 — 입장 번호를 받을 계정이 없다
    SAVE_FAILED,
    TIMEOUT,       // 저장 확정이 시한 안에 안 왔다
    FULL,          // 목적지 존 서버 정원
    ZONE_DOWN,     // 캐릭터 서버 · 목적지 존 서버에 닿지 못함
    COUNT
};
inline constexpr int CHANNEL_MOVE_RESULT_COUNT = static_cast<int>(ChannelMoveResult::COUNT);

inline const char* ChannelMoveResultName(ChannelMoveResult r)
{
    static_assert(CHANNEL_MOVE_RESULT_COUNT == 11, "ChannelMoveResult 를 늘렸으면 이름도 붙일 것");
    switch (r)
    {
    case ChannelMoveResult::OK:          return "ok";
    case ChannelMoveResult::BUSY:        return "busy";
    case ChannelMoveResult::DEAD:        return "dead";
    case ChannelMoveResult::NOT_HERE:    return "not_here";
    case ChannelMoveResult::NOT_FOUND:   return "not_found";
    case ChannelMoveResult::SAME_ZONE:   return "same_zone";
    case ChannelMoveResult::NOT_ALLOWED: return "not_allowed";
    case ChannelMoveResult::SAVE_FAILED: return "save_failed";
    case ChannelMoveResult::TIMEOUT:     return "timeout";
    case ChannelMoveResult::FULL:        return "full";
    case ChannelMoveResult::ZONE_DOWN:   return "zone_down";
    case ChannelMoveResult::COUNT:       break;
    }
    return "unknown";
}

enum class SaveReason : uint8_t
{
    BAG,       // 가방이 바뀌었다(FlushInventory)
    LEVELUP,   // 레벨이 올랐다(GrantKillReward · 퀘스트 보상 · 운영자 /level 올리기 — 내리기는 주기 저장)
    JOB,       // 직업을 골랐다(CJobHandler)
    HANDOFF,   // 다른 존 서버로 넘어가기 전 확정 저장(CChannelMoveFlow)
    ROOM_LOCK, // 보스방 보상과 잠금 — 같은 틱 끝 묶음에 실려 「보상은 받았는데 잠금은 없는」 상태가 안 남는다
    MAIL,      // 우편 보내기 · 받기 — 칸 · 돈과 우편 문장이 같은 묶음에 실린다(mail-plan.md 5절)
    QUEST,     // 퀘스트 받기 · 완료 · 포기 — 사람이 누른 일이라 되돌아가면 안 된다(처치 세기는 표시만 → 주기 · 퀘스트 플랜 2-3)
    AGAIN,     // 비행 중에 계기가 와서 다시 필요가 섰다 — 성공 회신 때
    COUNT
};

inline const char* SaveReasonName(SaveReason r)
{
    static_assert(static_cast<int>(SaveReason::COUNT) == 8, "SaveReason 을 늘렸으면 이름도 붙일 것");
    switch (r)
    {
    case SaveReason::BAG:     return "bag";
    case SaveReason::LEVELUP: return "levelup";
    case SaveReason::JOB:     return "job";
    case SaveReason::ROOM_LOCK: return "room_lock";
    case SaveReason::MAIL:    return "mail";
    case SaveReason::QUEST:   return "quest";
    case SaveReason::HANDOFF: return "handoff";
    case SaveReason::AGAIN:   return "again";
    case SaveReason::COUNT:   break;
    }
    return "?";
}

// 저장 회신을 받은 결과 — 주인(살아 있는 사람 · 떠난 기록)을 찾아 성공·실패로, 못 찾으면 주인 없음.
enum class SaveReplyResult : uint8_t
{
    OK,
    FAILED,
    ORPHAN,    // 주인 없음 — 나간 사람의 비행 중이던 묶음 · 같은 캐릭터 재접속 전의 묶음(번호가 안 맞음)
    FENCED,    // 주인이 다른 존 서버로 옮겨 가 거절됨 — 살아 있는 사람은 끊고 떠난 기록은 지운다
    COUNT
};

inline const char* SaveReplyResultName(SaveReplyResult r)
{
    static_assert(static_cast<int>(SaveReplyResult::COUNT) == 4, "SaveReplyResult 를 늘렸으면 이름도 붙일 것");
    switch (r)
    {
    case SaveReplyResult::OK:     return "ok";
    case SaveReplyResult::FAILED: return "failed";
    case SaveReplyResult::ORPHAN: return "orphan";
    case SaveReplyResult::FENCED: return "fenced";
    case SaveReplyResult::COUNT:  break;
    }
    return "?";
}

#if USE_INVENTORY
// 불러올 때 건너뛴 줄의 사유 — DB 행이 망가졌거나 표가 바뀌어 지금 규칙에 안 맞는 줄. 평소엔 전부 0 이다.
//   칸·아이템 번호 사유는 게임 서버(LoadInventoryRows)가, 탭·개수 사유는 가방(LoadSlot → InvLoadResult)이 정한다.
//   두 층의 사유를 한 카운터로 세므로 라벨은 여기 두고, 가방 사유는 게임 서버가 옮긴다(10-07).
//   ★ 깎아서 넣지 않는다(수량 초과를 한도로 줄이는 식) — 깎으면 무엇이 사라졌는지 아무도 모른다. 세고 건너뛴다.
enum class InvLoadSkip : uint8_t
{
    BAD_SLOT,        // 칸 번호가 어느 탭 구간에도 없다
    UNKNOWN_ITEM,    // 아이템 표에 없는 번호(패치로 지운 아이템)
    WRONG_TAB,       // 아이템의 탭과 칸의 탭이 다르다
    BAD_COUNT,       // 개수가 0 이하이거나 쌓임 한도를 넘는다
    TOO_MANY_ROWS,   // 결과에 다 못 실은 줄(DB_INV_MAX_ROWS 초과)
    BAD_MONEY,       // 캐릭터 행의 돈이 범위 밖(음수 · MONEY_MAX 초과) — 안 넣고 0 으로 시작(원래 값은 로그 · npc-shop-plan.md 따라 나온 것 7)
    BAD_ENHANCE,     // 칸 줄의 강화 단계가 그 아이템에 안 맞음(음수 · 20 초과 · 장비 아닌 줄에 1 이상) — ★ 아이템은 넣고 단계만 0 으로 시작(돈과 같은 규칙 · 원래 값은 로그)
    WRONG_PART,      // 착용 칸에 든 장비의 부위(아이템 표 slot)가 그 칸과 다르다 — WRONG_TAB 과 같은 처리(세고 건너뜀 · DB 줄은 안 지움 · 12-17)
    COUNT
};

inline const char* InvLoadSkipName(InvLoadSkip r)
{
    static_assert(static_cast<int>(InvLoadSkip::COUNT) == 8, "InvLoadSkip 을 늘렸으면 이름도 붙일 것");
    switch (r)
    {
    case InvLoadSkip::BAD_SLOT:      return "bad_slot";
    case InvLoadSkip::UNKNOWN_ITEM:  return "unknown_item";
    case InvLoadSkip::WRONG_TAB:     return "wrong_tab";
    case InvLoadSkip::BAD_COUNT:     return "bad_count";
    case InvLoadSkip::TOO_MANY_ROWS: return "too_many_rows";
    case InvLoadSkip::BAD_MONEY:     return "bad_money";
    case InvLoadSkip::BAD_ENHANCE:   return "bad_enhance";
    case InvLoadSkip::WRONG_PART:    return "wrong_part";
    case InvLoadSkip::COUNT:         break;
    }
    return "?";
}

// 돈이 들어온 길 · 나간 길 — 지표 라벨(mmo_money_in_total{source} · mmo_money_out_total{sink}). 세는 곳은 돈이 실제로 바뀐 자리마다 한 줄
//   (들어옴 = 줍기 · 팔기 · 방 보상 · 운영 명령 /item · 우편 받기 · 나감 = 사기 · 우편 보내기 · 우편 수수료 · 장비 강화). 「넣은 돈 − 뺀 돈 = 지금 가진 돈의 합(접속 중 · 불러온 몫 제외)」을 시험이 맞춘다.
//   우편은 보낸 사람의 돈이 MAIL_SEND 로 나가고 받는 사람이 받을 때 MAIL 로 들어온다 — 그 사이(안 받은 우편)는 DB 에만 있다. 수수료는 사라진다(MAIL_FEE).
//   강화 비용도 사라진다(ENHANCE — 성공 · 실패 모두 · 12-16. 강화 지표 mmo_enhance_money_spent_total 과 같은 값이다).
enum class MoneySource : uint8_t { PICKUP, SELL, REWARD, COMMAND, MAIL, COUNT };
enum class MoneySink   : uint8_t { BUY, MAIL_SEND, MAIL_FEE, ENHANCE, COUNT };

inline const char* MoneySourceName(MoneySource s)
{
    static_assert(static_cast<int>(MoneySource::COUNT) == 5, "MoneySource 를 늘렸으면 이름도 붙일 것");
    switch (s)
    {
    case MoneySource::PICKUP:  return "pickup";
    case MoneySource::SELL:    return "sell";
    case MoneySource::REWARD:  return "reward";
    case MoneySource::COMMAND: return "command";
    case MoneySource::MAIL:    return "mail";
    case MoneySource::COUNT:   break;
    }
    return "?";
}

inline const char* MoneySinkName(MoneySink s)
{
    static_assert(static_cast<int>(MoneySink::COUNT) == 4, "MoneySink 를 늘렸으면 이름도 붙일 것");
    switch (s)
    {
    case MoneySink::BUY:       return "buy";
    case MoneySink::MAIL_SEND: return "mail_send";
    case MoneySink::MAIL_FEE:  return "mail_fee";
    case MoneySink::ENHANCE:   return "enhance";
    case MoneySink::COUNT:     break;
    }
    return "?";
}

// 쓰기·장착 거절의 지표 라벨 — 사유 enum 은 CItemSystem 이 정한다(ItemSystem.h). 와이어 값으로는 게임 서버가 바꾼다.
inline const char* UseItemRejectName(UseItemReject r)
{
    static_assert(static_cast<int>(UseItemReject::COUNT) == 9, "UseItemReject 를 늘렸으면 이름도 붙일 것");
    switch (r)
    {
    case UseItemReject::BAD_SLOT:   return "bad_slot";
    case UseItemReject::EMPTY:      return "empty";
    case UseItemReject::ITEM_CHANGED: return "item_changed";
    case UseItemReject::IN_TRADE:   return "in_trade";
    case UseItemReject::NOT_USABLE: return "not_usable";
    case UseItemReject::DEAD:       return "dead";
    case UseItemReject::COOLDOWN:   return "cooldown";
    case UseItemReject::FULL_HP:    return "full_hp";
    case UseItemReject::FULL_MP:    return "full_mp";
    case UseItemReject::COUNT:      break;
    }
    return "?";
}

inline const char* EquipRejectName(EquipReject r)
{
    static_assert(static_cast<int>(EquipReject::COUNT) == 10, "EquipReject 를 늘렸으면 이름도 붙일 것");
    switch (r)
    {
    case EquipReject::BAD_SLOT:       return "bad_slot";
    case EquipReject::EMPTY:          return "empty";
    case EquipReject::ITEM_CHANGED:   return "item_changed";
    case EquipReject::IN_TRADE:       return "in_trade";
    case EquipReject::NOT_EQUIPPABLE: return "not_equippable";
    case EquipReject::WRONG_JOB:      return "wrong_job";
    case EquipReject::LEVEL_TOO_LOW:  return "level_too_low";
    case EquipReject::DEAD:           return "dead";
    case EquipReject::COOLDOWN:       return "cooldown";
    case EquipReject::TAB_FULL:       return "tab_full";
    case EquipReject::COUNT:          break;
    }
    return "?";
}

#if USE_DROP
inline const char* DiscardRejectName(DiscardReject r)
{
    static_assert(static_cast<int>(DiscardReject::COUNT) == 7, "DiscardReject 를 늘렸으면 이름도 붙일 것");
    switch (r)
    {
    case DiscardReject::DEAD:          return "dead";
    case DiscardReject::BAD_SLOT:      return "bad_slot";
    case DiscardReject::ITEM_CHANGED:  return "item_changed";
    case DiscardReject::IN_TRADE:      return "in_trade";
    case DiscardReject::NOT_DROPPABLE: return "not_droppable";
    case DiscardReject::ENHANCED:      return "enhanced";
    case DiscardReject::BAD_COUNT:     return "bad_count";
    case DiscardReject::COUNT:         break;
    }
    return "?";
}

// 버리기 잠금이 끝난 결말 — 세는 데만 쓴다(와이어에 없다). 정하는 곳은 CItemHandler(OnSaveConfirmed · OnLeavingGame)
enum class DiscardUnlock : uint8_t
{
    RELEASED,    // 버린 사람의 저장이 확정돼 풀었다 — 이제 누구나 줍는다
    GONE,        // 풀 때 이미 땅에 없었다 — 버린 사람이 도로 주웠거나 수명(60초)이 다했다
    ABANDONED,   // 확정을 못 보고 버린 사람이 나갔다(펜스로 끊김 포함) — 안 풀고 둔다. 수명이 다하면 사라진다
    COUNT
};

inline const char* DiscardUnlockName(DiscardUnlock u)
{
    static_assert(static_cast<int>(DiscardUnlock::COUNT) == 3, "DiscardUnlock 을 늘렸으면 이름도 붙일 것");
    switch (u)
    {
    case DiscardUnlock::RELEASED:  return "released";
    case DiscardUnlock::GONE:      return "gone";
    case DiscardUnlock::ABANDONED: return "abandoned";
    case DiscardUnlock::COUNT:     break;
    }
    return "?";
}
#endif
#endif

#if USE_SHOP
// 사고팔기 거절의 지표 라벨 — 사유 enum 은 CShopSystem 이 정한다(ShopSystem.h). 와이어 값으로는 CShopHandler 가 바꾼다.
inline const char* ShopRejectName(ShopReject r)
{
    static_assert(static_cast<int>(ShopReject::COUNT) == 12, "ShopReject 를 늘렸으면 이름도 붙일 것");
    switch (r)
    {
    case ShopReject::DEAD:             return "dead";
    case ShopReject::NO_NPC:           return "no_npc";
    case ShopReject::NOT_IN_REACH:     return "not_in_reach";
    case ShopReject::NOT_SOLD_HERE:    return "not_sold_here";
    case ShopReject::NOT_BOUGHT_HERE:  return "not_bought_here";
    case ShopReject::BAD_SLOT:         return "bad_slot";
    case ShopReject::ITEM_CHANGED:     return "item_changed";
    case ShopReject::IN_TRADE:         return "in_trade";
    case ShopReject::BAD_COUNT:        return "bad_count";
    case ShopReject::NOT_ENOUGH_MONEY: return "not_enough_money";
    case ShopReject::BAG_FULL:         return "bag_full";
    case ShopReject::MONEY_FULL:       return "money_full";
    case ShopReject::COUNT:            break;
    }
    return "?";
}
#endif

#if USE_STORAGE
// 창고 거절의 지표 라벨 — 사유 enum 은 CStorageSystem 이 정한다(StorageSystem.h). 와이어 값으로는 CStorageHandler 가 바꾼다.
inline const char* StorageRejectName(StorageReject r)
{
    static_assert(static_cast<int>(StorageReject::COUNT) == 10, "StorageReject 를 늘렸으면 이름도 붙일 것");
    switch (r)
    {
    case StorageReject::DEAD:         return "dead";
    case StorageReject::NO_NPC:       return "no_npc";
    case StorageReject::NOT_IN_REACH: return "not_in_reach";
    case StorageReject::NOT_STORAGE:  return "not_storage";
    case StorageReject::BAD_SLOT:     return "bad_slot";
    case StorageReject::ITEM_CHANGED: return "item_changed";
    case StorageReject::IN_TRADE:     return "in_trade";
    case StorageReject::BAD_COUNT:    return "bad_count";
    case StorageReject::STORAGE_FULL: return "storage_full";
    case StorageReject::BAG_FULL:     return "bag_full";
    case StorageReject::COUNT:        break;
    }
    return "?";
}
#endif

#if USE_ENHANCE
// 강화 거절의 지표 라벨 — 사유 enum 은 CEnhanceSystem 이 정한다(EnhanceSystem.h). 와이어 값으로는 CEnhanceHandler 가 바꾼다.
inline const char* EnhanceRejectName(EnhanceReject r)
{
    static_assert(static_cast<int>(EnhanceReject::COUNT) == 11, "EnhanceReject 를 늘렸으면 이름도 붙일 것");
    switch (r)
    {
    case EnhanceReject::DEAD:             return "dead";
    case EnhanceReject::NO_NPC:           return "no_npc";
    case EnhanceReject::NOT_IN_REACH:     return "not_in_reach";
    case EnhanceReject::NOT_SMITH:        return "not_smith";
    case EnhanceReject::BAD_SLOT:         return "bad_slot";
    case EnhanceReject::ITEM_CHANGED:     return "item_changed";
    case EnhanceReject::LEVEL_CHANGED:    return "level_changed";
    case EnhanceReject::NOT_EQUIP:        return "not_equip";
    case EnhanceReject::IN_TRADE:         return "in_trade";
    case EnhanceReject::MAX_LEVEL:        return "max_level";
    case EnhanceReject::NOT_ENOUGH_MONEY: return "not_enough_money";
    case EnhanceReject::COUNT:            break;
    }
    return "?";
}
#endif

#if USE_QUEST
// 퀘스트 거절의 지표 라벨 — 사유 enum 은 QuestRules 가 정한다(QuestRules.h). 와이어 값으로는 CQuestHandler 가 바꾼다.
inline const char* QuestRejectName(QuestReject r)
{
    static_assert(static_cast<int>(QuestReject::COUNT) == 12, "QuestReject 를 늘렸으면 이름도 붙일 것");
    switch (r)
    {
    case QuestReject::DEAD:         return "dead";
    case QuestReject::NO_NPC:       return "no_npc";
    case QuestReject::NOT_IN_REACH: return "not_in_reach";
    case QuestReject::NOT_GIVER:    return "not_giver";
    case QuestReject::LEVEL:        return "level";
    case QuestReject::PREV:         return "prev";
    case QuestReject::ALREADY:      return "already";
    case QuestReject::FULL:         return "full";
    case QuestReject::IN_TRADE:     return "in_trade";
    case QuestReject::NOT_ACTIVE:   return "not_active";
    case QuestReject::NOT_DONE:     return "not_done";
    case QuestReject::NO_ITEM:      return "no_item";
    case QuestReject::COUNT:        break;
    }
    return "?";
}

// 불러올 때 건너뛴 진행 줄의 사유 — DB 행이 망가졌거나 표가 바뀌어 지금 규칙에 안 맞는 줄. 평소엔 전부 0 이다(가방 InvLoadSkip 과 같은 꼴).
//   ★ 깎아서 넣지 않는다(센 수를 목표 수로 줄이는 식) — 가방과 같은 규칙. 건너뛴 줄은 DB 에 그대로 남고, 같은 퀘스트를 다시 받으면 덮인다.
//   정하는 곳은 CCharacterStore::LoadQuestRows 한 곳.
enum class QuestLoadSkip : uint8_t
{
    UNKNOWN_QUEST,   // 퀘스트 표에 없는 번호(패치로 지운 퀘스트)
    BAD_STATE,       // 상태가 0 · 1 · 2 밖이거나 끝낸 횟수가 음수
    BAD_PROGRESS,    // 센 수가 음수이거나 그 목표 칸의 목표 수를 넘는다(잡기 목표가 아닌 칸은 0 이어야 한다 · 표를 줄인 패치)
    DUPLICATE_ID,    // 같은 번호가 이미 들어갔다(기본 키라 DB 에선 안 생긴다 — 생기면 진행 기록 쪽 결함) · 이름 끝 _ID = nb30.h 의 DUPLICATE 매크로를 피했다
    TOO_MANY_ROWS,   // 결과에 다 못 실은 줄(DB_QUEST_MAX_ROWS 초과)
    COUNT
};

inline const char* QuestLoadSkipName(QuestLoadSkip r)
{
    static_assert(static_cast<int>(QuestLoadSkip::COUNT) == 5, "QuestLoadSkip 을 늘렸으면 이름도 붙일 것");
    switch (r)
    {
    case QuestLoadSkip::UNKNOWN_QUEST: return "unknown_quest";
    case QuestLoadSkip::BAD_STATE:     return "bad_state";
    case QuestLoadSkip::BAD_PROGRESS:  return "bad_progress";
    case QuestLoadSkip::DUPLICATE_ID:  return "duplicate";
    case QuestLoadSkip::TOO_MANY_ROWS: return "too_many_rows";
    case QuestLoadSkip::COUNT:         break;
    }
    return "?";
}
#endif

#if USE_COMBAT
// 지속 효과의 지표 라벨 — 끝난 사유(BuffEnd — Buff.h). 버프 라벨은 버프 번호 그대로다(BuffCounters::_buffIdOf).
inline const char* BuffEndName(BuffEnd e)
{
    static_assert(static_cast<int>(BuffEnd::COUNT) == 3, "BuffEnd 를 늘렸으면 이름도 붙일 것");
    switch (e)
    {
    case BuffEnd::EXPIRED: return "expired";
    case BuffEnd::DEATH:   return "death";
    case BuffEnd::LEAVE:   return "leave";
    case BuffEnd::COUNT:   break;
    }
    return "?";
}
#endif

#if USE_SKILL
// 스킬 거절의 지표 라벨 — 사유 enum 은 CSkillSystem 이 정한다(SkillSystem.h). 와이어 값으로는 게임 서버가 바꾼다.
//   ★ 위 USE_INVENTORY 블록 밖이어야 한다 — 스킬은 가방과 따로 켜고 끈다(가방을 끈 빌드에서 이름표가 사라졌던 판, 10-10 토글 빌드).
inline const char* SkillRejectName(SkillReject r)
{
    static_assert(static_cast<int>(SkillReject::COUNT) == 10, "SkillReject 를 늘렸으면 이름도 붙일 것");
    switch (r)
    {
    case SkillReject::BAD_SKILL: return "bad_skill";
    case SkillReject::NOT_FOR_CASTER: return "not_for_caster";
    case SkillReject::DEAD:      return "dead";
    case SkillReject::CASTING:   return "casting";
    case SkillReject::COOLDOWN:  return "cooldown";
    case SkillReject::LOW_HP:    return "low_hp";
    case SkillReject::LOW_MP:    return "low_mp";
    case SkillReject::NO_TARGET: return "no_target";
    case SkillReject::OUT_OF_RANGE: return "out_of_range";
    case SkillReject::BLOCKED:   return "blocked";
    case SkillReject::COUNT:     break;
    }
    return "?";
}

// 이동 스킬의 갈 자리 거절 까닭의 지표 라벨(12-16) — 까닭 enum 은 존이 정한다(Zone.h LandCheck). OK 칸은 세지 않는다
inline const char* LandCheckName(LandCheck c)
{
    static_assert(static_cast<int>(LandCheck::COUNT) == 4, "LandCheck 를 늘렸으면 이름도 붙일 것");
    switch (c)
    {
    case LandCheck::OK:           return "ok";
    case LandCheck::OUTSIDE:      return "outside";
    case LandCheck::BLOCKED_CELL: return "blocked_cell";
    case LandCheck::THROUGH_WALL: return "through_wall";
    case LandCheck::COUNT:        break;
    }
    return "?";
}

// 주문이 끊긴 까닭의 지표 라벨(12-09) — 사유 enum 은 CSkillSystem 이 정한다(SkillSystem.h CastCancel)
inline const char* CastCancelName(CastCancel c)
{
    static_assert(static_cast<int>(CastCancel::COUNT) == 5, "CastCancel 을 늘렸으면 이름도 붙일 것");
    switch (c)
    {
    case CastCancel::MOVE:      return "move";
    case CastCancel::ATTACK:    return "attack";
    case CastCancel::DEAD:      return "dead";
    case CastCancel::END_CHECK: return "end_check";
    case CastCancel::LEFT:      return "left";
    case CastCancel::COUNT:     break;
    }
    return "?";
}
#endif

// DB 저장 파이프라인 지표 — DB 워커 스레드가 센다(CDBWorker 가 생성자로 참조를 받는다). 게임 스레드 몫은 CGameMonitor::_save.
//   10-06 코어(CMonitorManager::_db*)에서 옮김 — DB 워커는 게임 프로젝트 구성요소라 그릇도 게임 쪽이어야 한다
//   (아키텍처 전수검사 8번). 노출 이름(mmo_db_*)은 그대로다 — 기존 게이트(mmo_db_dropped_total 0 · queue_depth 지속 상승)가 안 흐려진다.
//   USE_DB_WORKER=0 이어도 남겨 0 으로 노출된다(입장 지표와 같은 이유).
struct alignas(64) DBSaveCounters
{
    static constexpr int MAX_WORKERS = 16;   // 큐 깊이 게이지 배열 상한 — CDBWorker::Start 가 워커 수를 여기에 맞춰 자른다

    Counter _savedJobs;                 // UPSERT 성공 누적(저장 묶음은 묶음 하나에 하나)
    Counter _failedJobs;                // UPSERT 실패 누적(저장 묶음도 같음 — 실패 회신 수)
    Counter _fencedJobs;                // 주인이 달라 거절된 저장 묶음 수(펜스 — 머리마다 하나)
    Counter _droppedJobs;               // 백프레셔 드롭 누적(슬롯 큐 상한 초과 — 저장 묶음은 묶음끼리 센 상한)
    Counter _saveRetried;               // 저장 묶음을 재연결 뒤 묶음째 다시 한 수(성공·실패 무관)
    Counter _saveSlotRows;              // 커밋된 저장 묶음의 칸 줄 수
    Counter _saveCharRows;              // 커밋된 저장 묶음의 캐릭터 행 수(행 비트가 켜진 묶음만 — 뺀 수 = _savedJobs − 이것)
    Counter _saveMailStmts;             // 커밋된 저장 묶음의 우편 문장 수(떠난 기록으로 확정된 것까지 — 게임 스레드의 보냄·받음 수와 대조 · mail-plan.md 5절)
    Counter _saveQuestRows;             // 커밋된 저장 묶음의 퀘스트 진행 줄 수(부하 더미 런은 늘 0 — 퀘스트를 안 받는다 · 퀘스트 플랜 6절)
    Counter _queueDepth[MAX_WORKERS];   // 워커별 게이지: 마지막 배치 인출량
    Counter _workerCount;               // 노출 루프 상한(CDBWorker::Start 에서 설정)
};

class CGameMonitor
{
public:
    CGameMonitor() = default;
    ~CGameMonitor() = default;

    CGameMonitor(const CGameMonitor&) = delete;
    CGameMonitor& operator=(const CGameMonitor&) = delete;

    // ══════════════════════════════════════════════════════════════
    // 전투 (USE_COMBAT)
    //
    // 갱신은 게임 루프 스레드 한 곳뿐이지만, 코어 카운터와 캐시 라인이 겹치지
    // 않도록 alignas(64)로 띄운다 (CMonitorManager의 덩어리 나눔과 같은 규칙)
    // ══════════════════════════════════════════════════════════════
    struct alignas(64) CombatCounters
    {
        Counter _attacksTotal;              // 판정을 통과해 실제로 휘두른 공격

        // 거부는 사유별로 가른다 — 한 통에 담으면 제일 흔한 하나가 나머지를 삼켜서
        //   "헛스윙이 많은 건지 쿨타임에 막힌 건지"를 못 읽는다.
        Counter _attacksRejectedCooldown;   // 거부: 쿨타임이 안 찼다
        Counter _attacksRejectedDeadSelf;   // 거부: 공격자가 죽어 있다
        Counter _attacksRejectedNoTarget;   // 거부: 사거리·방향 안에 아무도 없다 (헛스윙)
        Counter _attacksRejectedDeadTarget; // 거부: 앞에 있는 것(원거리면 고른 것)이 이미 시체다
        Counter _attacksRejectedOutOfRange; // 거부: 원거리 평타의 고른 대상이 사거리 밖이다(사냥터 조각 11 — 근접은 이 사유가 없다)

        Counter _deathsTotal;               // HP가 0 이하로 떨어진 횟수
        Counter _respawnsTotal;             // 부활 횟수 (deaths와 같거나 1 적은 것이 정상)
        // 부활 자리 — 둘의 합 = _respawnsTotal(TickRespawn 한 곳이 셋을 같이 센다). 제자리 = 죽은 맵에서 그대로,
        //   마을로 = 다른 맵(마을)으로 옮겨 감
        Counter _respawnInPlace;
        Counter _respawnToTown;

        // 피해가 최소 1 로 올려진 타격 — 공격력 − 방어력이 1 미만이었다. ★ 위 값들과 달리 때린 쪽을 안 가른다
        //   (뱀이 방어력 높은 사람을 문 것도 센다). 지금 레벨 표로는 안 닿아 평소 0 이다.
        Counter _damageFloored;

        // S2C_MY_STATS 보낸 수 — SendMyStats 한 곳에서만 센다. 입장마다 1 이라 더미 시험의 분모다.
        //   그 뒤로는 공격력·방어력이 실제로 바뀐 틱마다 1(틱 끝 스탯 알림 CStatSync — 레벨업 · 장착 · GM · 효과). 안 바뀐 장착은 안 센다.
        Counter _myStatsSent;
    } _combat;

#if USE_COMBAT
    // ══════════════════════════════════════════════════════════════
    // 지속 효과 (USE_COMBAT) — 세는 곳은 CBuffSystem 안이다(걸림·되감김 = Apply, 되살림 = Restore, 끝남 = Tick·ClearAll·Forget).
    //   ★ 등식(조용해진 뒤): Σ _applied + Σ _restored = Σ _ended + _active — 끝나는 자리가 셋이라 사유마다 한 칸이다(드랍 등식과 같은 꼴).
    //     켜지는 자리도 둘이다(스킬로 걸림 · 입장 때 DB 저장값으로 되살림) — 되살림을 안 세면 그 효과가 끝날 때 오른쪽만 늘어 등식이 깨진다.
    //     한 자리라도 안 세면 등식이 영영 안 맞는다. _refreshed 는 등식 밖이다(칸이 이미 켜져 있어 _active 가 안 변한다).
    //   칸 = 버프 표의 안쪽 순번(BuffDef::index) · 노출 라벨은 버프 번호(_buffIdOf — 기동 때 한 번 · CGameServer::LoadGameDataFiles). 스킬 지표와 같은 꼴.
    //   토글 안에 두는 까닭 — 칸 수(MAX_BUFF_ROWS·BuffEnd)가 Buff.h 의 토글 안에 있다(스킬 카운터와 같은 꼴).
    // ══════════════════════════════════════════════════════════════
    struct alignas(64) BuffCounters
    {
        Counter _applied[MAX_BUFF_ROWS];                        // 새로 걸림, 버프별
        Counter _refreshed[MAX_BUFF_ROWS];                      // 걸려 있는 버프를 다시 걸음(되감기 — 시간만 다시), 버프별
        Counter _restored[MAX_BUFF_ROWS];                       // 입장 때 DB 저장값으로 되살림(CBuffSystem::Restore), 버프별 — 걸림과 따로 센다
        Counter _ended[static_cast<int>(BuffEnd::COUNT)];      // 끝남, 사유별(만료·죽음·퇴장)
        Counter _active;                                        // [게이지] 지금 걸려 있는 버프 수(전원 합계) — 걸 때 +1, 끝낼 때 −1

        int32_t _buffRows = 0;                                  // 표 줄 수 — 노출이 이만큼만 찍는다
        int32_t _buffIdOf[MAX_BUFF_ROWS] = {};                  // 칸(안쪽 순번) → 버프 번호(노출 라벨)

        // S2C_ACTOR_BUFF 보낸 수 — SendActorBuff 한 곳에서만 센다(_myStatsSent 와 같은 꼴). 걸림·되감김·만료·죽음·존 이동마다 1.
        Counter _actorBuffSent;
    } _buff;
#endif

#if USE_MONSTER
    // ══════════════════════════════════════════════════════════════
    // 몬스터 (USE_MONSTER)
    //
    // ★ 위 _combat 과 나누는 이유 — 위 값들은 기존 A/B 실측의 기준선이다.
    //   몬스터를 같은 통에 섞으면 USE_MONSTER=0/1 사이에서 "같은 이름의 두 값이
    //   다른 것을 세는" 상태가 되어 비교가 성립하지 않는다.
    //
    // ★ 가르는 기준이 둘이다 — 공격은 때린 쪽, 죽음·부활은 당한 쪽으로 간다.
    //   죽음을 때린 쪽으로 가르면 "플레이어가 뱀을 죽인 것"이 플레이어 죽음으로 세어진다.
    // ══════════════════════════════════════════════════════════════
    struct alignas(64) MonsterCounters
    {
        Counter _attacksTotal;      // 몬스터가 휘두른 공격
        Counter _attacksRejected;   // 몬스터 공격이 거부된 수 — 사유를 안 가른다.
                                    //   AI 가 쿨타임·사거리를 먼저 보고 시도하므로 거의 0 이어야 한다.
                                    //   0 이 아니게 되면 그 전제가 깨진 것이고, 그때 사유별로 가른다.
        Counter _deathsTotal;       // 몬스터가 죽은 횟수

        Counter _stateTransitions;  // AI 상태 전이 총수 — 한 상태가 나머지를 삼키면 여기가 먼저 멈춘다
        Counter _thinkCalls;        // 판단을 실제로 돌린 횟수 (0 이면 AI 가 아예 안 도는 것)

        Counter _spawnedTotal;          // 깐 몬스터 수 — 처음 깔기와 주기 리젠·되살리기·운영자 소환(11-25) 공통.
                                        //   깐 수 − 죽은 수(_deathsTotal) = 지금 몬스터 수(빈 채널 정리로 같이 사라진 것과
                                        //   방 클리어로 사라진 것 — mmo_room_minions_cleared_total — 만 예외).
                                        //   지운 수는 따로 안 센다 — 죽는 순간 지우므로 죽은 수와 늘 같다
                                        //   (사람 근처를 피해 다시 뽑던 카운터 둘은 그 검사와 함께 없앴다 — 10-09)
        Counter _revivedTotal;          // 되살리기 스킬(SkillEffect::REVIVE)로 깐 수 — _spawnedTotal 에도 든다. 세는 곳은 몬스터 관리자의 리젠(RegenDue)
        Counter _summonedTotal;         // 운영자 소환(/summon)으로 깐 수 — _spawnedTotal 에도 든다. 세는 곳은 몬스터 관리자의 소환 깔기(SpawnSummons · 11-25)

        // 맞으면 반격(사냥터 조각 6, 11-23) — CMonster::_lastAttackerId 를 드는 수와 놓는 수.
        //   든 수 = 때린 사람이 없던 몬스터가 플레이어에게 맞고 산 수(맞힌 뒤 처리 CCombatSystem::ApplyHit). 든 동안 다른 사람이 때려도 안 바뀐다
        //   놓은 수 = 판단(CMonsterManager::Think)이 시야가 비어 그 사람을 찾다가 못 찾아 지운 수 — 죽음 · 존을 떠남 · 추적 포기 거리 밖.
        //   든 수 − 놓은 수 ≠ 지금 든 몬스터 수 — 든 채 죽은 몬스터(대개 그 사람이 잡은 것)는 놓지 않고 사라진다
        Counter _retaliateStarted;
        Counter _retaliateDropped;

        // 필드 보스 보상(사냥터 조각 8, 11-23 — CRewardHandler::RewardFieldBoss). 등식: 맞춘 수 + 빠진 수 = 죽을 때 그 보스의 때린 사람 목록 길이의 합
        //   맞춘 수 = 때린 사람 중 죽을 때 그 존에 있어 경험치를 받은 사람 수 · 빠진 수 = 그 사이 존을 떠난 사람 수(CMonster::_hitters 는 번호라 남아 있다)
        Counter _fieldBossKills;          // 사람이 잡은 필드 보스 수
        Counter _fieldBossRewarded;
        Counter _fieldBossHittersGone;
    } _monster;
#endif

    // ── NPC (토글 없음 — 맵·포털처럼 세계 데이터) ──
    //   존의 첫 틱마다 그 맵의 NPC 표 줄 수만큼 깐다(CNpcManager::Tick → CNpcHandler::OnNpcSpawn 에서 센다).
    //   NPC 는 안 죽고 다시 안 깔리므로 깐 수 = 만들어진 존들의 NPC 합 — 새 채널마다 그 맵 줄 수만큼 는다.
    struct alignas(64) NpcCounters
    {
        Counter _spawned;   // 깐 NPC 누계
    } _npc;

#if USE_EXP
    // ══════════════════════════════════════════════════════════════
    // 경험치·레벨 (USE_EXP)
    //   ★ _levelClamped 는 "행이 표 밖 레벨을 들고 있었다"를 센다. 표를 줄인 패치 뒤에나
    //     오르는 값이라 평소엔 0 이어야 한다. 접근자가 조용히 clamp 하지 않고 여기서 세는 이유다.
    // ══════════════════════════════════════════════════════════════
    struct alignas(64) ExpCounters
    {
        Counter _granted;        // 경험치를 준 횟수 (몬스터를 잡은 막타 수와 같다)
        Counter _grantedAmount;  // 준 경험치 총량
        Counter _levelUps;       // 레벨이 오른 횟수 (한 번에 여러 칸 올라도 1)
        Counter _levelClamped;   // 불러온 레벨이 표 밖이라 내린 수
    } _exp;
#endif

#if USE_INVENTORY
    // ══════════════════════════════════════════════════════════════
    // 인벤토리 (USE_INVENTORY)
    //   ★ 거절은 사유마다 한 칸(배열) — 한 통에 담으면 제일 흔한 하나(가득)가 나머지를 삼킨다.
    //     배열로 둔 이유는 사유가 늘어도 노출 쪽이 표를 돌며 빠짐없이 내보내게 하려는 것이다.
    //   ★ 칸 패킷 수는 FlushInventory 한 곳에서만 센다 — 칸을 바꾸는 길이 몇이든 내보내는 길은 하나다.
    // ══════════════════════════════════════════════════════════════
    struct alignas(64) InventoryCounters
    {
        Counter _itemsAdded;                                                  // 넣은 아이템 개수(칸 수가 아니라 개수) — 돈은 빼고(금액이라 단위가 다름 → _moneyIn)
        Counter _addRejected[static_cast<int>(InvAddResult::COUNT)];          // 넣기 거절, 사유별 ([OK] 칸은 안 쓴다)
        // 채팅 명령 거절 · /gm 켜고 끈 수는 채팅 묶음(_chat)으로 갔다 — 명령 틀이 토글 밖으로 나가서(게임 서버 나누기 14 단계)
        Counter _slotUpdatesSent;                                            // 칸 패킷(S2C_INVENTORY_SLOT) 보낸 수
        Counter _snapshotsSent;                                               // 전체 목록(S2C_INVENTORY) 보낸 수 — 입장마다 1
        Counter _itemsUsed;                                                   // 쓴 아이템 개수(성공)
        Counter _useRejected[static_cast<int>(UseItemReject::COUNT)];         // 쓰기 거절, 사유별
        Counter _sorts;                                                       // 받은 정리 요청 수 — 거절이 없어 요청 = 처리
        Counter _sortSlotsChanged;                                            // 정리로 값이 달라진 칸 수 — 둘로 나눠야 0 일 때 「요청이 안 옴」과 「이미 정리돼 있음」이 갈린다
#if USE_DROP
        Counter _itemsDiscarded;                                              // 버린 아이템 개수(성공 — 칸 수가 아니라 개수). 땅에 놓인 덩이 수는 _drop._dropped 가 같이 센다
        Counter _discardRejected[static_cast<int>(DiscardReject::COUNT)];     // 버리기 거절, 사유별
        Counter _discardLocks;                                                // 잠가 놓은 덩이 수 — DB 를 켰을 때 버리기 성공마다 1(끄면 잠그지 않는다)
        Counter _discardUnlocks[static_cast<int>(DiscardUnlock::COUNT)];      // 잠금이 끝난 덩이, 결말별. 저장 회신을 기다리는 수 = _discardLocks − 셋의 합
#endif

        // ── DB 불러오기 (USE_DB_WORKER) — 게임 스레드가 센다. 칸 저장은 저장 묶음 지표(_save · _db)가 센다 ──
        Counter _loadedSlots;                                                 // 불러와 가방에 넣은 칸 수(착용 칸 · 창고 칸 포함 — 같은 테이블 · 같은 배열)
        Counter _loadSkipped[static_cast<int>(InvLoadSkip::COUNT)];           // 불러올 때 건너뛴 줄, 사유별 — 평소 0

        // ── 돈 (가방의 일부) — 금액(전)을 더한다(횟수가 아니라). 위 MoneySource · MoneySink ──
        Counter _moneyIn[static_cast<int>(MoneySource::COUNT)];
        Counter _moneyOut[static_cast<int>(MoneySink::COUNT)];
    } _inventory;

#if USE_EQUIP
    // ══════════════════════════════════════════════════════════════
    // 장착 (USE_EQUIP) — 성공은 방향마다 한 칸, 거절은 사유마다 한 칸(배열).
    //   세는 곳은 CItemSystem::Equip 한 곳이다(끼우기·빼기가 같은 길을 탄다).
    // ══════════════════════════════════════════════════════════════
    struct alignas(64) EquipCounters
    {
        Counter _equipped;                                          // 끼우기 성공
        Counter _unequipped;                                        // 빼기 성공
        Counter _rejected[static_cast<int>(EquipReject::COUNT)];    // 거절, 사유별
        Counter _byPart[2][INVENTORY_WORN_SLOTS];                   // 성공, [0 끼우기 · 1 빼기][부위] — Σ부위 = 위 방향 칸(12-17 보호구 · 장신구)
    } _equip;
#endif

#if USE_SHOP
    // ══════════════════════════════════════════════════════════════
    // 상점 (USE_SHOP) — 성공은 요청마다 한 칸(사기 · 팔기), 거절은 사유마다 한 칸(배열). 돈은 위 _inventory 의 들어옴·나감(금액).
    //   세는 곳은 CShopSystem::Buy · Sell 한 곳씩 — 「사유 칸 합 = 거절 수」.
    // ══════════════════════════════════════════════════════════════
    struct alignas(64) ShopCounters
    {
        Counter _bought;                                            // 사기 성공(요청 수 — 개수가 아니라)
        Counter _sold;                                              // 팔기 성공(요청 수)
        Counter _rejected[static_cast<int>(ShopReject::COUNT)];     // 거절, 사유별
    } _shop;
#endif

#if USE_STORAGE
    // ══════════════════════════════════════════════════════════════
    // 창고 (USE_STORAGE) — 맡기기 · 찾기는 개수(칸 수 · 요청 수가 아니라), 열기는 보낸 목록 수, 거절은 사유마다 한 칸(배열 · 열기 · 맡기기 · 찾기 합).
    //   세는 곳은 CStorageSystem::Open · Put · Take 한 곳씩 — 「사유 칸 합 = 거절 수」 · 「맡긴 개수 − 찾은 개수 = 창고에 늘어난 개수」.
    // ══════════════════════════════════════════════════════════════
    struct alignas(64) StorageCounters
    {
        Counter _put;                                                  // 맡긴 아이템 개수(성공)
        Counter _taken;                                                // 찾은 아이템 개수(성공)
        Counter _opened;                                               // 열기 성공 = 보낸 창고 목록(S2C_STORAGE_LIST) 수
        Counter _rejected[static_cast<int>(StorageReject::COUNT)];     // 거절, 사유별
    } _storage;
#endif

#if USE_ENHANCE
    // ══════════════════════════════════════════════════════════════
    // 장비 강화 (USE_ENHANCE) — 돈을 낸 시도는 목표 단계 · 결과마다 한 칸, 거절은 사유마다 한 칸(배열). 쓴 돈은 금액(전).
    //   세는 곳은 CEnhanceSystem::Try 한 곳 — 「사유 칸 합 = 거절 수」 · 「success + fail = 돈을 낸 요청 수」 · 「쓴 돈 = 돈 나감{enhance}」.
    // ══════════════════════════════════════════════════════════════
    struct alignas(64) EnhanceCounters
    {
        Counter _tried[ENHANCE_LEVEL_CAP + 1][2];                      // [목표 단계 1..20][0 성공 · 1 실패] — [0] 줄은 안 쓴다
        Counter _moneySpent;                                           // 강화에 쓴 돈(전) — 성공 · 실패 모두
        Counter _rejected[static_cast<int>(EnhanceReject::COUNT)];     // 거절, 사유별(돈 안 냄)
    } _enhance;
#endif
#endif

#if USE_QUEST
    // ══════════════════════════════════════════════════════════════
    // 퀘스트 (USE_QUEST) — 성공은 요청마다 한 칸(받기 · 완료 · 포기), 거절은 사유마다 한 칸(배열).
    //   세는 곳은 CQuestSystem::Accept · Complete · Abandon · OnKill 한 곳씩 — 「사유 칸 합 = 거절 수」. 보낸 진행 패킷은 CSelfNotifier::SendQuestState 한 곳.
    // ══════════════════════════════════════════════════════════════
    struct alignas(64) QuestCounters
    {
        Counter _accepted;                                          // 받기 성공
        Counter _completed;                                         // 완료 성공
        Counter _abandoned;                                         // 포기 성공
        Counter _rejected[static_cast<int>(QuestReject::COUNT)];    // 거절, 사유별(받기 · 완료 · 포기 합)
        Counter _killsCounted;                                      // 처치 중 진행 줄 하나 이상을 올린 수(보상 받는 사람마다 — 막타 · 방 · 필드 보스)
        Counter _rewardToGround;                                    // 완료 보상 중 가방 · 돈에 안 들어가 발밑 땅으로 간 무더기 수
        Counter _stateSent;                                         // 보낸 S2C_QUEST_STATE(바뀐 줄 · 입장 목록)
        Counter _loadedRows;                                        // 입장 때 DB 에서 진행 기록으로 넣은 줄(CCharacterStore::LoadQuestRows)
        Counter _loadSkipped[static_cast<int>(QuestLoadSkip::COUNT)];   // 불러올 때 건너뛴 줄, 사유별 — 평소 0
    } _quest;
#endif

#if USE_DROP
    // ══════════════════════════════════════════════════════════════
    // 드랍 — 땅의 아이템 (USE_DROP)
    //   ★ 등식(조용해진 뒤): _dropped = _removed[PICKED] + _removed[EXPIRED] + _removed[CLEANED] + _groundItems(게이지)
    //     땅에서 빼는 자리가 셋이라 한 곳만 안 세도 등식이 깨진다 — 그래서 빼는 몫은 사유마다 한 칸이다.
    // ══════════════════════════════════════════════════════════════
    struct alignas(64) DropCounters
    {
        Counter _rolls;         // 드랍 표를 굴린 수 = 사람이 몬스터를 잡은 수 (아무것도 안 떨어져도 1)
        Counter _dropped;       // 땅에 생긴 아이템 수 (한 번 굴려 여럿이면 여럿)
        Counter _removed[static_cast<int>(GroundItemRemoval::COUNT)];   // 땅에서 빠진 수, 사유별
        Counter _groundItems;   // [게이지] 지금 땅에 있는 수(전 존 합계) — 존마다 땅 아이템 관리자가 바꾸는 자리에서 더하고 뺀다
        Counter _pickupRejected[static_cast<int>(PickupFail::COUNT)];   // 줍기 거절, 사유별
        Counter _lateMoverDeletes;   // 같은 틱에 섹터를 넘은 사람에게 보정으로 보낸 DELETE 수
    } _drop;
#endif

#if USE_SKILL
    // ══════════════════════════════════════════════════════════════
    // 스킬 (USE_SKILL) — 시전·맞힌 수는 스킬마다, 거절은 사유마다 한 칸(배열).
    //   스킬 칸 = 표가 읽을 때 매긴 안쪽 순번(SkillDef::index — 파일 순서). 스킬 번호는 이름표라 색인으로 못 쓴다(11-01 기술 목록 · 띄엄띄엄 · u16).
    //   노출 라벨은 그대로 스킬 번호다 — 칸마다 번호를 _skillIdOf 에 적어 둔다(기동 때 한 번 · CGameServer::LoadGameDataFiles).
    //   세는 곳은 CSkillSystem 안이다(시전·거절 = UseSkill, 맞힌 수 = ApplyEffect). 시전 = 비용을 뗀 수(모든 검사를 지났다), 거절 = 아무것도 안 뗀 수.
    //   죽인 수는 여기서 안 센다 — 맞힌 뒤 처리(ApplyHit)가 일반 공격과 같은 죽음 지표로 센다.
    // ══════════════════════════════════════════════════════════════
    struct alignas(64) SkillCounters
    {
        Counter _cast[MAX_SKILL_ROWS];                              // 시전 성공, 스킬별(칸 = 안쪽 순번)
        Counter _rejected[static_cast<int>(SkillReject::COUNT)];    // 거절, 사유별
        Counter _castStarted[MAX_SKILL_ROWS];                       // 외우기 시작, 스킬별(12-09 — 시전 시간이 있는 스킬만). 다 외워 비용을 뗀 것은 위 _cast 에 든다
        Counter _castCancelled[static_cast<int>(CastCancel::COUNT)];   // 끊긴 주문, 사유별 — 끊는 자리마다 사유가 달라 한 자리를 빠뜨리면 그 칸만 0 이다.
                                                                    //   등식(조용해진 뒤) = 외운 스킬의 _castStarted 합 = 그 스킬들의 _cast 합 + _castCancelled 합
        Counter _hits[MAX_SKILL_ROWS];                              // 스킬로 맞힌 대상 수, 스킬별 — 범위 스킬은 한 시전에 여럿. 피해 스킬만(지속 효과는 _buff 가 센다)
        Counter _moves[MAX_SKILL_ROWS];                             // 이동 스킬로 실제로 옮긴 수, 스킬별(12-16). 세는 곳 = CCombatHandler::OnSkillMove(옮기기를 부른 뒤).
                                                                    //   등식 = 이동 줄의 _cast 와 같다(비용을 뗀 시전마다 한 번 옮긴다)
        Counter _moveBlocked[static_cast<int>(LandCheck::COUNT)];   // 이동 스킬의 갈 자리 거절, 까닭별(Zone.h LandCheck — OK 칸은 안 쓴다). 세는 곳 = CSkillSystem::CheckMoveSpot.
                                                                    //   등식 = 셋의 합이 _rejected[BLOCKED] 와 같다(시작 · 끝 검사 둘 다)

        // 몬스터(보스)가 쓴 몫 — 위 셋과 같은 칸 모양이다. 위 셋은 **사람 몫** 그대로 두고(이름·뜻 불변 — 대시보드 호환) 몬스터 것은 따로 센다.
        //   안 가르면 보스의 시전이 사람 시전 수에 섞인다(SkillSystem.cpp UseSkill 의 약속, 10-13). 가르는 곳은 CSkillSystem 한 곳(시전자 종류).
        Counter _monsterCast[MAX_SKILL_ROWS];
        Counter _monsterRejected[static_cast<int>(SkillReject::COUNT)];
        Counter _monsterHits[MAX_SKILL_ROWS];

        // 칸 → 스킬 번호(노출 라벨). 기동 때 표를 읽은 직후 한 번 적고(지표 HTTP 스레드가 뜨기 전) 그 뒤로 안 바뀐다 — 그래서 원자 변수가 아니다.
        //   _skillRows = 적힌 칸 수(표의 줄 수). 그 밖의 칸은 안 쓴다
        int32_t _skillIdOf[MAX_SKILL_ROWS] = {};
        int32_t _skillRows = 0;

        // S2C_ACTOR_MP 보낸 수 — SendActorMp 한 곳에서만 센다(_combat._myStatsSent 와 같은 꼴). 입장·존 이동마다 1,
        //   그 뒤로는 레벨업·마력 소모·마력 물약이 있었던 틱마다 1(틱 끝 스탯 알림 CStatSync — 한 틱에 둘이면 1).
        //   마력은 스킬 토글 소유라 여기 둔다.
        Counter _actorMpSent;

        // S2C_SKILL_COOLDOWN_REMAIN 보낸 수 — SendActiveSkillCooldowns 한 곳에서만 센다. 입장·존 이동 때 돌고 있는 쿨타임 칸마다 1.
        Counter _cooldownRemainSent;
    } _skill;
#endif

    // ══════════════════════════════════════════════════════════════
    // 입장 — 캐릭터 불러오기 (USE_DB_WORKER)
    //
    // ★ 전부 게임 루프 스레드가 센다. DB 워커는 결과에 코드만 실어 보내고, 세는 일은
    //   게임 루프가 결과를 꺼낼 때 한다 → 쓰는 스레드가 하나고, 저장 지표(_db — 10-06 코어에서 옮김)의
    //   mmo_db_saved_total·mmo_db_failed_total 은 계속 "저장"만 센다(같은 이름이 두 가지를
    //   세면 기존 게이트가 흐려진다).
    //
    // ★ 맞아야 하는 등식 — 조용해진 뒤 requested = found + newCharacter + failed + orphaned.
    //   왼쪽은 요청을 넣는 자리, 오른쪽은 결과를 꺼내는 자리에서 따로 센다. 그래서 워커가
    //   어느 분기에서 결과를 빠뜨리면 등식이 영영 안 맞는다. 분기마다 카운터를 둔 이유다 —
    //   한 통에 담으면 제일 흔한 하나(찾음)가 나머지를 삼킨다.
    //
    // USE_DB_WORKER=0 이어도 카운터는 남아 0 으로 노출된다(전투 카운터와 같은 이유 —
    //   "꺼진 것"과 "노출을 빠뜨린 것"이 화면에서 똑같아 보이지 않게).
    //   단 _inGame 하나는 예외다 — 토글과 무관하게 게임 루프가 늘 갱신하므로 실제 인원이 나온다.
    // ══════════════════════════════════════════════════════════════
    struct alignas(64) EnterCounters
    {
        Counter _requested;      // 조회를 워커 큐에 넣은 수
        Counter _rejected;       // 불러오기 상한에 걸려 큐에 못 넣은 수 (requested 에 안 들어간다)

        Counter _found;          // 결과: 행이 있었다
        Counter _newCharacter;   // 결과: 행이 없었다 (새 캐릭터 — 정상)
        Counter _failed;         // 결과: 조회 실패 ("없음"과 섞이면 안 되는 분기)
        Counter _orphaned;       // 결과가 왔는데 주인(세션)이 이미 나가고 없다 — 코드는 안 본다

        // [2단계] 등식 밖의 여섯 — 위 등식에 더하지 않는다.
        Counter _fallback;       // 찾았지만 맵·좌표가 못 쓸 값이라 그 맵의 시작 위치(시작 구역 · 없으면 무작위)에 넣었다 (_found 의 부분집합)
        Counter _deadRespawn;    // 찾았지만 죽은 채 저장된 행(체력 0)이라 부활 규칙대로 가득 채워 넣었다 — 마을 밖이면 마을 시작 구역 (_found 의 부분집합)
        Counter _duplicate;      // [입장] 같은 캐릭터가 이미 있어 옛 세션을 걷어낸 수 (게임 중·불러오는 중 양쪽)
        Counter _pending;        // [게이지] 지금 불러오는 중인 세션 수. 조용해지면 0 — 안 내려가면 대기표가 샌 것이다
        Counter _waiting;        // [게이지] 접속은 했는데 입장 요청을 아직 안 보낸 세션 수 (USE_LOGIN=1 에서만 0 이 아니다)
                                 //   ★ _pending 과 합치지 않는다 — 막히는 까닭이 다르다(클라 결함 / DB 이상).
                                 //   합치면 아래 등식은 그대로 서지만 "입장 요청을 안 보내는 클라"를 못 본다.
                                 //   네트워크 계층의 유휴 타임아웃은 하트비트만 보내도 갱신돼서 이런 세션을 안 끊는다.
                                 //   그래서 이 게이지가 그 구멍의 탐지기다 — 올라가서 안 내려오면 쓸어내기를 넣는다.
        Counter _inGame;         // [게이지] 지금 게임 중인 플레이어 수 (존 정원 카운터의 합, 약 0.5초마다 갱신)
                                 //   조용해지면 동접(mmo_session_count) = _inGame + _pending + _waiting 이어야 한다.
                                 //   세션은 없는데 플레이어만 남은 것(나간 세션의 결과로 스폰된 유령)은 이 등식으로만 보인다.
        Counter _zones;          // [게이지] 지금 있는 존(채널·방) 수 — 위 _inGame 과 같은 순회·같은 주기
        Counter _zonesIdle;      // [게이지] 그중 쉬는 존(사람 0 — CZone::IsIdle · 걷기·몬스터 판단 건너뜀). 사람이 다 나가면 _zones 와 같아야 한다
        Counter _channelsClosed; // 지운 일반 맵 동적 채널 — 비고 유예(ChannelIdleCloseSec)가 지나서(CFieldMap::CloseIdleChannels). 방은 _room._closed
                                 //   사람이 다 나가고 유예 + 1분이 지나면 _zones = 일반 맵 수 + 열린 방 수로 돌아와야 한다

        // [입장 번호] 판정 갈래별 수 — 위 등식 밖이다(입장 요청 단위라 불러오기 결과와 단위가 다르다).
        Counter _codeResult[static_cast<int>(EnterCodeResult::COUNT)];
        Counter _codePending;    // [게이지] 입장 대기 명단 — 예고를 받고 아직 안 들어온 번호 수(만료 전). 정원에 들어가는 값

        // [쿨타임·버프 되살리기] 칸 단위 — 위 등식과 무관하다(행 하나에 칸이 여럿). 세는 곳은 CCharacterStore::RestoreCooldownsAndBuffs 한 곳.
        //   버프를 되살린 수는 여기가 아니라 _buff._restored 다 — 버프 등식(켜짐 = 끝남 + 지금)의 한 항이라 거기서 센다.
        //   죽은 채 저장된 행의 버프는 풀지 않고 버린다 — 칸 단위로 안 세고 행 단위 _deadRespawn 이 센다.
        Counter _cooldownRestored;   // 되살린 쿨타임 칸
        Counter _timerExpired;       // 저장값이 이미 지나 버린 칸(쿨타임·버프) — 접속하지 않은 동안 끝났다(정상)
        Counter _timerSkipped;       // 내용이 틀려 건너뛴 칸 — 표에 없는 스킬·버프 번호 · 기술 목록에 없는 번호 · 같은 번호가 둘
        Counter _timerBad;           // 형식이 틀려 통째로 버린 열(쿨타임 열·버프 열 따로 1씩) — 버전 모름 · 길이 불일치 · 버퍼보다 긴 값(잘림)
        Counter _cooldownOldFormat;  // 옛 판(1 — 스킬 번호 1바이트)으로 읽은 쿨타임 열 — 버리지 않고 읽어 다음 저장에 새 판(2)으로 옮긴다(11-01).
        Counter _buffOldFormat;      // 옛 판(1 — 종류 + 값)으로 읽은 버프 열 — 같은 규칙으로 옮긴다(11-02).
                                     //   행 단위(열 하나에 1). 옛 행이 다 한 번씩 들어왔다 나가면 더는 안 오른다

        // 요청 → 결과 수령 지연. 평균은 튄 값을 못 보므로 구간별 개수로 담는다(비누적, 노출 때 누적 변환).
        //   개수 합 = 꺼낸 결과 전부 = found + newCharacter + failed + orphaned (등식의 둘째 대조군).
        //   첫 경계가 40ms 가 아니라 50ms 인 이유: 결과는 "다음 틱"에 꺼내므로 정상값이 틱 주기(40ms)
        //   바로 위에 몰린다(실측 평균 40.5ms). 경계를 40 에 두면 같은 정상값이 두 칸으로 갈려 읽을 수 없다.
        //   첫 칸 = "다음 틱에 돌아왔다"로 읽는다.
        static constexpr int     LATENCY_BUCKET_COUNT = 5;   // 마지막 칸 = +Inf
        static constexpr int64_t LATENCY_BOUNDS_US[LATENCY_BUCKET_COUNT - 1] = { 50000, 100000, 500000, 2000000 };
        static constexpr const char* LATENCY_LE[LATENCY_BUCKET_COUNT - 1]    = { "0.05", "0.1", "0.5", "2" };
        Counter _latencyBuckets[LATENCY_BUCKET_COUNT];
        Counter _latencySumUs;

        void RecordLatencyUs(int64_t us)
        {
            if (us < 0)
                us = 0;
            int i = 0;
            while (i < LATENCY_BUCKET_COUNT - 1 && us > LATENCY_BOUNDS_US[i])
                ++i;
            _latencyBuckets[i].Inc();
            _latencySumUs.Add(us);
        }
    } _enter;

    // ══════════════════════════════════════════════════════════════
    // 저장 묶음 — 게임 스레드 몫(저장소 CCharacterStore 가 센다). 워커 몫(성공·실패·재시도·칸 줄)은 아래 _db.
    //   등식(조용해진 뒤) — Σ txn = _db._savedJobs + _db._failedJobs + _db._fencedJobs = Σ reply(모든 묶음이 회신을 받는다).
    //   USE_DB_WORKER=0 이어도 0 으로 노출된다(위 _enter 와 같은 이유).
    // ══════════════════════════════════════════════════════════════
    struct alignas(64) SaveCounters
    {
        Counter _txn[static_cast<int>(SaveTrigger::COUNT)];          // 큐가 받은 묶음, 계기별 — 묶음마다 하나
        Counter _request[static_cast<int>(SaveReason::COUNT)];       // 틱 끝 요청(목록에 올린 수), 사유별
        Counter _reply[static_cast<int>(SaveReplyResult::COUNT)];    // 받은 회신, 결과별
        Counter _inflight;       // [게이지] 비행 중 묶음이 있는 살아 있는 캐릭터 수 — 접속자 수에 붙어 안 내려가면 DB 가 못 따라간다
        Counter _pendingLeave;   // [게이지] 확정 안 된 떠난 기록 수 — 조용해지면 0
        Counter _retry;          // 재시도(RetrySec)가 다시 실은 횟수 — 되살린 묶음 · 떠난 기록 · 짝(짝은 하나로 센다)
        Counter _lost;           // 종료 때 끝내 못 쓴 묶음(드레인 뒤 마지막 꺼내기에서 실패 · 회신 없음) — 0 이어야 한다
    } _save;

    // ══════════════════════════════════════════════════════════════
    // 섹터·존 — 이 게임의 규칙 이름이 든 지표. 10-06 코어 GameLoopCounters 에서 옮김(아키텍처 전수검사 8번).
    //   코어에 남긴 것은 어느 게임 루프에나 있는 값(틱·단계 시간·이벤트 큐·브로드캐스트 호출·비용·분포)뿐이다.
    //   게임 루프 스레드만 쓴다(틱 끝에 한 번 더한다).
    // ══════════════════════════════════════════════════════════════
    struct alignas(64) SectorCounters
    {
        Counter _zoneChangeCount;       // 존 이동 횟수 — 옮기는 한 곳(TransferPlayer)이 센다. 까닭(요청·포털·부활)을 안 가린다

        // 존 이동 요청(C2S_ZONE_CHANGE) 결과 — 칸 = ZoneChangeReject(NONE = 성공). 칸의 합 = 목적지를 고른 요청 수(RecvZoneChange 한 곳).
        //   그 앞에서 버린 요청(죽은 채 · 세션·존 없음)은 답도 안 가고 여기에도 안 든다
        Counter _zoneChangeResults[ZONE_CHANGE_RESULT_COUNT];

        // 멤버십 변경(섹터 이동·입장·퇴장) CREATE/DELETE 복사 횟수 — _broadcastTargets(계측 대상 복사)와 비교해
        //   비계측 복사의 비중을 가늠한다.
        Counter _membershipSends;

        // 멤버십 변경 송신 시간(µs) — 틱 끝 섹터 이동 구간 전용. game_logic 단계에 섞여 있던 것을 분리해 잰다.
        //   접속·퇴장(BroadcastEnter/LeaveZone)은 네트워크 단계라 안 들어간다.
        Counter _membershipCostUs;

        // 같은 틱 이동자 쌍 보정 건수 — 틱 끝 일괄 통보가 놓친 CREATE/DELETE 를 보충한 수.
        //   0 에 수렴하면 보정이 불필요한 부하, 지속 증가면 정상(이동자 밀집도에 비례).
        Counter _membershipPairFixes;

        // C2S_MOVE_START 좌표 수용을 이동량 예산 초과로 거부한 횟수 — 정직한 클라는 0.
        //   0 이 아니면 치트 시도이거나 예산 계수(MOVE_BUDGET_SLACK)가 빡빡하다는 신호.
        Counter _moveBudgetRejects;

        // C2S_MOVE_START 좌표 수용을 「서버 자리 → 보낸 자리 사이에 막힌 칸」으로 거부한 횟수 — 정직한 클라는 0(서버와 같은 막힌 칸으로 미리 걷는다).
        //   0 이 아니면 벽 너머 좌표를 보낸 치트이거나 클라의 막힌 칸이 서버 표와 어긋났다는 신호(BlockTable.csv · 웹 /data 사본).
        Counter _moveWallRejects;
    } _sector;

    // ══════════════════════════════════════════════════════════════
    // 포털 — 세는 곳은 RecvPortalUse 한 곳. 칸의 합(_used + Σ _rejected) = 받은 C2S_PORTAL_USE 수(방어 분기 둘 빼고 — 그 함수 주석).
    //   토글 없음 — 맵 표처럼 세계 데이터다(PortalTable.h). 포털 표가 비면 늘 0 이다.
    // ══════════════════════════════════════════════════════════════
    struct alignas(64) PortalCounters
    {
        Counter _used;                              // 포털로 옮겨 감
        Counter _rejected[PORTAL_REJECT_COUNT];     // 거절, 사유별(PortalReject)
    } _portal;

    // 다른 존 서버로 채널 바꾸기 — 받은 요청 하나가 결과 하나로 끝난다(CChannelMoveFlow 한 곳이 센다)
    struct alignas(64) ChannelMoveCounters
    {
        Counter _result[CHANNEL_MOVE_RESULT_COUNT];
    } _channelMove;

    // ═════════════════════════════════════════
    // 직업 고르기 — 세는 곳은 CJobHandler::RecvChooseJob 한 곳. 칸의 합 = 받은 C2S_CHOOSE_JOB 수. 토글 없음(직업 칸이 늘 있다)
    // ═════════════════════════════════════════
    struct alignas(64) JobCounters
    {
        Counter _choose[static_cast<int>(JobChoose::COUNT)];
    } _job;

    // ══════════════════════════════════════════════════════════════
    // 채팅 명령 — 세는 곳은 CCommandHandler(명령 표 · /gm · /die · /item 의 인자 거절 · 10-26 CChatHandler 에서 떼어 냄).
    //   토글 없음 — 명령 틀은 늘 있고 명령 줄만 토글을 본다(/item USE_INVENTORY · /gm USE_COMBAT). 줄이 빠진 빌드의 칸은 0 으로 남는다.
    //   게임 서버 나누기 14 단계 전에는 인벤토리 묶음(_inventory) 안에 있었다 — 노출 이름(mmo_chat_*)은 그대로.
    // ══════════════════════════════════════════════════════════════
    struct alignas(64) ChatCounters
    {
        Counter _commandRejected[static_cast<int>(ChatCommandReject::COUNT)]; // 채팅 명령 거절, 사유별
        Counter _commandUsed[static_cast<int>(ChatCommand::COUNT)];           // 명령마다 쓴 수 — 운영자 확인을 지나 처리 함수까지 간 수(인자 거절도 센다 · 거절 까닭은 위 사유별)
        Counter _gmToggled[2];                                                // /gm 으로 바꾼 수 — [0] 끔 · [1] 켬(바뀐 뒤 상태로 센다)
    } _chat;

#if USE_PARTY
    // ══════════════════════════════════════════════════════════════
    // 파티 (USE_PARTY) — 규칙의 지표는 월드 서버(WorldServer/WorldMetrics.h)다. 여기는 존 서버가 정한 거절과 파티원 거르기만 센다
    // ══════════════════════════════════════════════════════════════
    struct alignas(64) PartyCounters
    {
        Counter _notices[static_cast<int>(PartyNotice::COUNT)];                   // 존 서버가 낸 거절, 번호별 — NO_TARGET · NO_WORLD · 방 거절
        // 공격 후보에서 같은 파티라 건너뛴 수 — 후보 함수가 둘이라 둘(세는 자리도 분기마다 따로다).
        //   Front = FindFrontTarget(평타·백호참 — 사거리 안의 파티원) · Area = CollectCandidates(범위 스킬 — 모양 판정 전, 훑은 반경 안의 파티원)
        Counter _mateSkippedFront;
        Counter _mateSkippedArea;
    } _party;

    // ══════════════════════════════════════════════════════════════
    // 파티 전용 방 (USE_PARTY — 방은 파티 위에 선다) — 세는 곳은 CPartyHandler(포털 방 분기 EnterRoom · 방 닫힘 OnErasingZone · 잠금 넣기·훑기) ·
    //   CRewardHandler(방 보상 RewardRoom) · CCombatHandler(방 클리어 OnDeath) · CMonsterHandler(사라짐 OnMonsterVanish).
    //   ★ 등식 둘: _entries[entered] = _closed + _active · Σ _entries(entered 뺀 칸) = mmo_portal_rejected_total{reason="room"}
    // ══════════════════════════════════════════════════════════════
    struct alignas(64) RoomCounters
    {
        Counter _active;                                                  // [게이지] 지금 열린 방 수
        Counter _entries[static_cast<int>(RoomEntryReject::COUNT)];       // 방 포털 결과, 칸별(RoomEntryReject — NONE 칸 = 방을 만들어 옮김)
        Counter _moved;                                                   // 방으로 옮긴 사람 수(파티장 포함)
        Counter _closed;                                                  // 지운 방(빈 채널 정리)
        Counter _rewards;                                                 // 방 보상을 받은 사람 수 — 보스 한 마리에 방 안 사람 수만큼(RewardRoom)
        Counter _rewardItemsBag;                                          // 방 보상으로 가방에 바로 들어간 아이템 개수(돈은 빼고 — 금액은 _inventory._moneyIn)
        Counter _rewardItemsGround;                                       // 가방이 차서 그 사람 발밑 땅으로 간 개수(땅 계수 _drop._dropped 에도 들어간다 · 돈은 빼고)
        Counter _cleared;                                                 // 클리어된 방 = 방에서 죽은 보스 수(OnDeath 의 방 분기 — 몬스터 표 boss)
        Counter _minionsCleared;                                          // 클리어로 사라진 몬스터 수(OnMonsterVanish — 방에서 깐 수 = 잡힌 수 + 이것 + 방이 닫힐 때 남은 수)
    } _room;
#endif

#if USE_TRADE
    // ══════════════════════════════════════════════════════════════
    // 거래 (USE_TRADE) — 세는 곳은 CTradeSystem 안(보내기 몫 넷만 CTradeHandler 의 알림 함수 한 곳씩).
    //   ★ 등식 둘(조용해진 뒤): _requests = _opened + Σ _requestsEnded + _pending · _opened = Σ _ended + _active
    // ══════════════════════════════════════════════════════════════
    struct alignas(64) TradeCounters
    {
        Counter _requests;                                                // 신청 표에 넣은 수
        Counter _requestsEnded[static_cast<int>(TradeEnd::COUNT)];        // 거래창이 안 되고 끝난 신청, 까닭별(DECLINED · EXPIRED · CANCELLED · LEFT · DEAD)
        Counter _pending;                                                 // [게이지] 지금 신청 표 크기
        Counter _opened;                                                  // 열린 거래창(수락된 신청)
        Counter _ended[static_cast<int>(TradeEnd::COUNT)];                // 끝난 거래창, 까닭별 — 성사는 DONE 칸
        Counter _active;                                                  // [게이지] 지금 열린 거래창 수
        Counter _fails[static_cast<int>(TradeFail::COUNT)];               // 요청 거절, 사유별(S2C_TRADE_FAIL 보낸 수와 같다)
        Counter _itemsMoved;                                              // 성사로 옮긴 아이템 개수(두 방향 합)
        Counter _moneyMoved;                                              // 성사로 옮긴 돈(두 방향 합)
        Counter _saveWaits;                                               // 둘 다 닫혔는데 저장 쪽이 못 받아 미룬 틱 수
        Counter _askSent;                                                 // S2C_TRADE_ASK 보낸 수 — _requests 와 같아야 한다
        Counter _askEndSent;                                              // S2C_TRADE_ASK_END 보낸 수
        Counter _stateSent;                                               // S2C_TRADE_STATE 보낸 수
        Counter _endSent;                                                 // S2C_TRADE_END 보낸 수
    } _trade;
#endif

#if USE_DUEL
    // ══════════════════════════════════════════════════════════════
    // 1:1 결투 (USE_DUEL) — 세는 곳은 CDuelSystem 안(_hits 는 CCombatSystem::ApplyHit 의 결투 처리 · 보내기 몫 넷은 CDuelHandler 의 알림 함수 한 곳씩).
    //   ★ 등식(조용해진 뒤): _requests = _opened + Σ _requestsEnded + _pending · _opened = Σ _ended + _active ·
    //     _floored = _ended[DEFEATED] · _askSent = _requests · _startSent = 2 × _opened.
    //     _endSent 로는 등식을 안 세운다 — 끊긴 사람에게 보낸 것도 세어 흔들린다
    // ══════════════════════════════════════════════════════════════
    struct alignas(64) DuelCounters
    {
        Counter _requests;                                                // 신청 표에 넣은 수
        Counter _requestsEnded[static_cast<int>(DuelEnd::COUNT)];         // 결투가 안 열리고 끝난 신청, 까닭별(DECLINED · EXPIRED · LEFT · DEAD)
        Counter _pending;                                                 // [게이지] 지금 신청 표 크기
        Counter _opened;                                                  // 열린 결투(수락된 신청)
        Counter _ended[static_cast<int>(DuelEnd::COUNT)];                 // 끝난 결투, 까닭별(DEFEATED · LEFT · DEAD)
        Counter _active;                                                  // [게이지] 지금 열린 결투 수
        Counter _fails[static_cast<int>(DuelFail::COUNT)];                // 요청 거절, 사유별(S2C_DUEL_FAIL 보낸 수와 같다)
        Counter _hits;                                                    // 결투 상대에게 들어간 타격(바닥에서 멈춘 것 포함)
        Counter _floored;                                                 // 바닥(체력 1)에서 멈춘 타격 — 결투를 끝낸 한 대
        Counter _askSent;                                                 // S2C_DUEL_ASK 보낸 수 — _requests 와 같아야 한다
        Counter _askEndSent;                                              // S2C_DUEL_ASK_END 보낸 수
        Counter _startSent;                                               // S2C_DUEL_START 보낸 수 — 2 × _opened
        Counter _endSent;                                                 // S2C_DUEL_END 보낸 수(끊긴 사람에게 보낸 것도 센다)
    } _duel;
#endif

#if USE_MAIL
    // ══════════════════════════════════════════════════════════════
    // 우편 (USE_MAIL) — 세는 곳: 성사 둘(_sent · _taken)은 가방을 바꾼 함수(CMailSystem::FinishSend · ApplyTake) ·
    //   나머지는 패킷을 보내는 CMailHandler 한 곳씩.
    //   ★ 대조(조용해진 뒤): _sent + Σ _taken 를 확정된 우편 문장 수(mmo_db_save_mail_stmts_total)와 맞춰 본다.
    //     비행 중에 나간 사람의 문장은 묶음과 떠난 기록에 두 번 실릴 수 있어 확정 쪽이 그만큼 클 수 있다(mail-plan.md 5절 「한 사람에게 우편 문장은 많아야 하나다」).
    // ══════════════════════════════════════════════════════════════
    struct alignas(64) MailCounters
    {
        Counter _sent;                                                    // 보내기 성사 — 칸·돈을 줄이고 문장을 대기로 올린 수
        Counter _taken[static_cast<int>(MailTab::COUNT)];                 // 받기 성사, 탭별 — 가방에 넣고 문장을 대기로 올린 수
        Counter _erased[static_cast<int>(MailTab::COUNT)];                // 지우기 성사, 탭별
        Counter _rejected[static_cast<int>(MailResult::COUNT)];           // 거절 결과 패킷, 사유별(OK 칸은 늘 0)
        Counter _resultSent;                                              // S2C_MAIL_RESULT 보낸 수(성공 포함)
        Counter _listPagesSent;                                           // S2C_MAIL_LIST 보낸 장 수(빈 목록도 한 장)
        Counter _bodySent;                                                // S2C_MAIL_BODY 보낸 수
        Counter _countSent;                                               // S2C_MAIL_COUNT 보낸 수
        Counter _lateReplies;                                             // 버린 회신(DB 잡 · 계정 우편 서버 간 답) — 주인이 나갔거나(정상) 상태가 그 회신을 안 기다렸다(오류 로그도 남김)
        Counter _unclaimed;                                               // 계정 우편 — 다시 판정이 거절해 받는 중 표시 풀기(UNCLAIM)를 보낸 수
        Counter _resumed;                                                 // 계정 우편 — 입장 때 이어서 처리를 시작한 수(이 캐릭터가 받는 중인 행이 남아 있었다)
        // 도착 신호(world-server-plan.md 5.6) — 대조: _signalSent + _signalNotSent = 확정된 보내기 문장 수(OnMailSaved SEND_INSERT)
        Counter _signalSent;                                              // 캐릭터 우편 도착 신호(LINK_MAIL_ARRIVED)를 월드 서버로 보낸 수
        Counter _signalNotSent;                                           // 그 신호를 못 보낸 수 — 월드 서버 연결 없음(UseServerLink=0 포함)
        Counter _signalReceived[static_cast<int>(MailTab::COUNT)];        // 월드 서버가 넘긴 신호, 탭별(캐릭터 = 3032 · 계정 = 3033) — 받을 사람이 없어도 센다
        Counter _arrivedShown[static_cast<int>(MailTab::COUNT)];          // 신호로 보낸 S2C_MAIL_COUNT(ARRIVED), 탭별 — _countSent 에도 들어간다
    } _mail;
#endif

    // DB 저장 파이프라인 — 정의는 위 DBSaveCounters(DB 워커가 참조로 받는다)
    DBSaveCounters _db;
};
