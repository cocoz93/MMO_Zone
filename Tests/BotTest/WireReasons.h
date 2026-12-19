#pragma once
// 봇 테스트 공용 — 거절 사유 · 결과의 와이어 번호를 숫자로 박는다. 어긋나면 봇 테스트가 빌드되지 않는다
//   왜 — 테스트가 사유를 서버와 같은 이름(ShopFail::BAG_FULL)으로 견주면, Protocol.h 에서 순서가 바뀌어도 둘이 같이 바뀌어 통과한다.
//     그런데 웹은 번호로 읽어 엉뚱한 안내를 띄운다. 번호를 여기 한 곳에 박아 이름으로 견주는 테스트 전부를 묶는다
//   값의 출처 = 웹 사본 WebClient/proto.js 의 목록 자리(존 서버 쪽) · 만들기 화면이 읽는 번호(계정 · 캐릭터 서버 쪽)
//   사유를 끝에 새로 붙이면 여기에도 한 줄 더한다. 이미 있는 줄의 숫자를 고쳐야 한다면 웹이 깨지는 변경이다
#include "Protocol/AccountProtocol.h"
#include "Protocol/CharacterProtocol.h"
#include "Protocol/Protocol.h"

#define WIRE(Enum, Name, Value) static_assert(static_cast<int>(Enum::Name) == (Value), #Enum "::" #Name " 의 와이어 번호가 바뀌었다 — 웹 사본과 어긋난다")

// UseItemFail — proto.js USE_FAIL
WIRE(UseItemFail, BAD_SLOT, 0);
WIRE(UseItemFail, EMPTY, 1);
WIRE(UseItemFail, NOT_USABLE, 2);
WIRE(UseItemFail, DEAD, 3);
WIRE(UseItemFail, COOLDOWN, 4);
WIRE(UseItemFail, FULL_HP, 5);
WIRE(UseItemFail, FULL_MP, 6);
WIRE(UseItemFail, IN_TRADE, 7);
WIRE(UseItemFail, ITEM_CHANGED, 8);

// PickupFail — proto.js PICKUP_FAIL
WIRE(PickupFail, DEAD, 0);
WIRE(PickupFail, NO_ITEM, 1);
WIRE(PickupFail, NOT_OWNER, 2);
WIRE(PickupFail, TAB_FULL, 3);
WIRE(PickupFail, MONEY_FULL, 4);

// EquipFail — proto.js EQUIP_FAIL
WIRE(EquipFail, BAD_SLOT, 0);
WIRE(EquipFail, EMPTY, 1);
WIRE(EquipFail, NOT_EQUIPPABLE, 2);
WIRE(EquipFail, DEAD, 3);
WIRE(EquipFail, COOLDOWN, 4);
WIRE(EquipFail, TAB_FULL, 5);
WIRE(EquipFail, IN_TRADE, 6);
WIRE(EquipFail, ITEM_CHANGED, 7);
WIRE(EquipFail, WRONG_JOB, 8);       // 12-17 보호구 · 장신구 — 끼울 때 직업 · 레벨
WIRE(EquipFail, LEVEL_TOO_LOW, 9);

// SkillFail — proto.js SKILL_FAIL
WIRE(SkillFail, BAD_SKILL, 0);
WIRE(SkillFail, DEAD, 1);
WIRE(SkillFail, COOLDOWN, 2);
WIRE(SkillFail, LOW_HP, 3);
WIRE(SkillFail, NO_TARGET, 4);
WIRE(SkillFail, LOW_MP, 5);
WIRE(SkillFail, OUT_OF_RANGE, 6);
WIRE(SkillFail, CASTING, 7);
WIRE(SkillFail, BLOCKED, 8);

// ShopFail — proto.js SHOP_FAIL
WIRE(ShopFail, DEAD, 0);
WIRE(ShopFail, NO_NPC, 1);
WIRE(ShopFail, NOT_IN_REACH, 2);
WIRE(ShopFail, NOT_SOLD_HERE, 3);
WIRE(ShopFail, NOT_BOUGHT_HERE, 4);
WIRE(ShopFail, BAD_SLOT, 5);
WIRE(ShopFail, BAD_COUNT, 6);
WIRE(ShopFail, NOT_ENOUGH_MONEY, 7);
WIRE(ShopFail, BAG_FULL, 8);
WIRE(ShopFail, MONEY_FULL, 9);
WIRE(ShopFail, IN_TRADE, 10);
WIRE(ShopFail, ITEM_CHANGED, 11);

// TradeFail — proto.js TRADE_FAIL
WIRE(TradeFail, NO_TARGET, 0);
WIRE(TradeFail, SELF, 1);
WIRE(TradeFail, NOT_IN_REACH, 2);
WIRE(TradeFail, DEAD, 3);
WIRE(TradeFail, TARGET_DEAD, 4);
WIRE(TradeFail, TARGET_BUSY, 5);
WIRE(TradeFail, SELF_BUSY, 6);
WIRE(TradeFail, NO_REQUEST, 7);
WIRE(TradeFail, NOT_IN_TRADE, 8);
WIRE(TradeFail, CLOSED, 9);
WIRE(TradeFail, BAD_SLOT, 10);
WIRE(TradeFail, ALREADY_OFFERED, 11);
WIRE(TradeFail, NOT_TRADABLE, 12);
WIRE(TradeFail, BAD_COUNT, 13);
WIRE(TradeFail, ITEMS_FULL, 14);
WIRE(TradeFail, NOT_ENOUGH_MONEY, 15);
WIRE(TradeFail, NOT_HERE, 16);
WIRE(TradeFail, ITEM_CHANGED, 17);

// TradeEnd — proto.js TRADE_END
WIRE(TradeEnd, DONE, 0);
WIRE(TradeEnd, CANCELLED, 1);
WIRE(TradeEnd, DECLINED, 2);
WIRE(TradeEnd, EXPIRED, 3);
WIRE(TradeEnd, LEFT, 4);
WIRE(TradeEnd, DEAD, 5);
WIRE(TradeEnd, NOT_IN_REACH, 6);
WIRE(TradeEnd, BAG_FULL, 7);
WIRE(TradeEnd, MONEY_FULL, 8);
WIRE(TradeEnd, CHANGED, 9);
WIRE(TradeEnd, SAVE_DELAY, 10);

// MailResult — proto.js MAIL_RESULT
WIRE(MailResult, OK, 0);
WIRE(MailResult, BUSY, 1);
WIRE(MailResult, NOT_HERE, 2);
WIRE(MailResult, DEAD, 3);
WIRE(MailResult, NO_CHARACTER, 4);
WIRE(MailResult, DB_ERROR, 5);
WIRE(MailResult, BAD_NAME, 6);
WIRE(MailResult, BAD_TEXT, 7);
WIRE(MailResult, BAD_MONEY, 8);
WIRE(MailResult, BAD_SLOT, 9);
WIRE(MailResult, BAD_COUNT, 10);
WIRE(MailResult, NOT_TRADABLE, 11);
WIRE(MailResult, NOT_ENOUGH_MONEY, 12);
WIRE(MailResult, NO_TARGET, 13);
WIRE(MailResult, SELF, 14);
WIRE(MailResult, TARGET_DELETED, 15);
WIRE(MailResult, TARGET_FULL, 16);
WIRE(MailResult, BAG_CHANGED, 17);
WIRE(MailResult, GONE, 18);
WIRE(MailResult, NO_ATTACH, 19);
WIRE(MailResult, CANNOT_DELETE, 20);
WIRE(MailResult, ITEM_UNKNOWN, 21);
WIRE(MailResult, BAG_FULL, 22);
WIRE(MailResult, MONEY_FULL, 23);
WIRE(MailResult, ACC_OFFLINE, 24);
WIRE(MailResult, ACC_TIMEOUT, 25);
WIRE(MailResult, OTHER_CHARACTER, 26);
WIRE(MailResult, ENHANCED, 27);

// MailCountKind — proto.js MAIL_COUNT_KIND
WIRE(MailCountKind, UNKNOWN, 0);
WIRE(MailCountKind, EXACT, 1);
WIRE(MailCountKind, ARRIVED, 2);

// QuestFail — proto.js QUEST_FAIL
WIRE(QuestFail, DEAD, 0);
WIRE(QuestFail, NO_NPC, 1);
WIRE(QuestFail, NOT_IN_REACH, 2);
WIRE(QuestFail, NOT_GIVER, 3);
WIRE(QuestFail, LEVEL, 4);
WIRE(QuestFail, PREV, 5);
WIRE(QuestFail, ALREADY, 6);
WIRE(QuestFail, FULL, 7);
WIRE(QuestFail, IN_TRADE, 8);
WIRE(QuestFail, NOT_ACTIVE, 9);
WIRE(QuestFail, NOT_DONE, 10);
WIRE(QuestFail, NO_ITEM, 11);

// WhisperFail — proto.js WHISPER_FAIL
WIRE(WhisperFail, NO_TARGET, 1);
WIRE(WhisperFail, SELF, 2);
WIRE(WhisperFail, EMPTY, 3);
WIRE(WhisperFail, NO_WORLD, 4);

// DiscardFail — proto.js DISCARD_FAIL
WIRE(DiscardFail, DEAD, 0);
WIRE(DiscardFail, BAD_SLOT, 1);
WIRE(DiscardFail, IN_TRADE, 2);
WIRE(DiscardFail, NOT_DROPPABLE, 3);
WIRE(DiscardFail, BAD_COUNT, 4);
WIRE(DiscardFail, ITEM_CHANGED, 5);
WIRE(DiscardFail, ENHANCED, 6);

// StorageFail — proto.js STORAGE_FAIL
WIRE(StorageFail, DEAD, 0);
WIRE(StorageFail, NO_NPC, 1);
WIRE(StorageFail, NOT_IN_REACH, 2);
WIRE(StorageFail, NOT_STORAGE, 3);
WIRE(StorageFail, BAD_SLOT, 4);
WIRE(StorageFail, IN_TRADE, 5);
WIRE(StorageFail, BAD_COUNT, 6);
WIRE(StorageFail, STORAGE_FULL, 7);
WIRE(StorageFail, BAG_FULL, 8);
WIRE(StorageFail, ITEM_CHANGED, 9);

// EnhanceResult — proto.js ENHANCE_RESULT (12-16 장비 강화)
WIRE(EnhanceResult, SUCCESS, 0);
WIRE(EnhanceResult, FAILED, 1);
WIRE(EnhanceResult, DEAD, 2);
WIRE(EnhanceResult, NO_NPC, 3);
WIRE(EnhanceResult, NOT_IN_REACH, 4);
WIRE(EnhanceResult, NOT_SMITH, 5);
WIRE(EnhanceResult, BAD_SLOT, 6);
WIRE(EnhanceResult, ITEM_CHANGED, 7);
WIRE(EnhanceResult, LEVEL_CHANGED, 8);
WIRE(EnhanceResult, NOT_EQUIP, 9);
WIRE(EnhanceResult, IN_TRADE, 10);
WIRE(EnhanceResult, MAX_LEVEL, 11);
WIRE(EnhanceResult, NOT_ENOUGH_MONEY, 12);

// FriendFail · FriendChange · FriendListStatus — proto.js FRIEND_FAIL · FRIEND_CHANGE · FRIEND_STATUS (12-16 친구 목록)
WIRE(FriendFail, NOT_FOUND, 1);
WIRE(FriendFail, SELF, 2);
WIRE(FriendFail, ALREADY, 3);
WIRE(FriendFail, FULL, 4);
WIRE(FriendFail, NOT_FRIEND, 5);
WIRE(FriendFail, BAD_NAME, 6);
WIRE(FriendFail, BUSY, 7);
WIRE(FriendFail, DB_ERROR, 8);
WIRE(FriendFail, NO_CHARACTER, 9);
WIRE(FriendChange, ADDED, 0);
WIRE(FriendChange, REMOVED, 1);
WIRE(FriendChange, ONLINE, 2);
WIRE(FriendChange, OFFLINE, 3);
WIRE(FriendChange, REFRESH, 4);
WIRE(FriendListStatus, UNKNOWN, 0);
WIRE(FriendListStatus, KNOWN, 1);

// DuelFail · DuelEnd — proto.js DUEL_FAIL · DUEL_END (12-16 1:1 결투 설계 4절 · 봇 시험 bot_duel 이 먼저 박았다)
WIRE(DuelFail, NO_TARGET, 0);
WIRE(DuelFail, SELF, 1);
WIRE(DuelFail, DEAD, 2);
WIRE(DuelFail, TARGET_DEAD, 3);
WIRE(DuelFail, SELF_BUSY, 4);
WIRE(DuelFail, TARGET_BUSY, 5);
WIRE(DuelFail, NO_REQUEST, 6);
WIRE(DuelEnd, DEFEATED, 0);
WIRE(DuelEnd, DECLINED, 1);
WIRE(DuelEnd, EXPIRED, 2);
WIRE(DuelEnd, LEFT, 3);
WIRE(DuelEnd, DEAD, 4);

// AccountLoginResult — AccountProtocol.h
WIRE(AccountLoginResult, OK, 0);
WIRE(AccountLoginResult, BAD_FORM, 1);
WIRE(AccountLoginResult, LOGIN_DISABLED, 2);
WIRE(AccountLoginResult, BUSY, 3);
WIRE(AccountLoginResult, DB_FAIL, 4);

// CharLoginResult — CharacterProtocol.h
WIRE(CharLoginResult, OK, 0);
WIRE(CharLoginResult, BAD_TOKEN, 1);
WIRE(CharLoginResult, EXPIRED, 2);
WIRE(CharLoginResult, SERVER_DOWN, 3);
WIRE(CharLoginResult, BUSY, 4);
WIRE(CharLoginResult, DB_FAIL, 5);

// CharCreateResult — CharacterProtocol.h
WIRE(CharCreateResult, OK, 0);
WIRE(CharCreateResult, TAKEN, 1);
WIRE(CharCreateResult, BAD_FORM, 2);
WIRE(CharCreateResult, BAD_JOB, 3);
WIRE(CharCreateResult, BAD_LOOK, 4);
WIRE(CharCreateResult, SLOT_TAKEN, 5);
WIRE(CharCreateResult, BUSY, 6);
WIRE(CharCreateResult, DB_FAIL, 7);

// CharDeleteResult — CharacterProtocol.h
WIRE(CharDeleteResult, OK, 0);
WIRE(CharDeleteResult, NOT_MINE, 1);
WIRE(CharDeleteResult, IN_GAME, 2);
WIRE(CharDeleteResult, BUSY, 3);
WIRE(CharDeleteResult, DB_FAIL, 4);

// CharRestoreResult — CharacterProtocol.h
WIRE(CharRestoreResult, OK, 0);
WIRE(CharRestoreResult, NOT_MINE, 1);
WIRE(CharRestoreResult, EXPIRED, 2);
WIRE(CharRestoreResult, BUSY, 3);
WIRE(CharRestoreResult, DB_FAIL, 4);

// CharSelectResult — CharacterProtocol.h
WIRE(CharSelectResult, OK, 0);
WIRE(CharSelectResult, NOT_MINE, 1);
WIRE(CharSelectResult, DELETED, 2);
WIRE(CharSelectResult, ZONE_DOWN, 3);
WIRE(CharSelectResult, ZONE_FULL, 4);
WIRE(CharSelectResult, BUSY, 5);
WIRE(CharSelectResult, DB_FAIL, 6);
WIRE(CharSelectResult, DUPLICATE_LOGIN, 7);

#undef WIRE
