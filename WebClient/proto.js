// Wire protocol for the IOCP MMO server, ported 1:1 from Shared/Protocol/Protocol.h
// #pragma pack(1), little-endian. Shared by the Node probe and the browser client.
(function (global) {
  "use strict";
  const MSG = {
    ECHO:0,
    C2S_MOVE_START:1000, C2S_MOVE_STOP:1001,
    S2C_MOVE_START:1002, S2C_MOVE_STOP:1003,
    S2C_CREATE_MY_PLAYER:1004, S2C_CREATE_OTHER_PLAYER:1005, S2C_DELETE_PLAYER:1006,
    C2S_CHAT:1007, S2C_CHAT:1008,
    S2C_SYNC_POSITION:1009,
    S2C_ZONE_INFO:1010, C2S_ZONE_CHANGE:1011, S2C_ZONE_CHANGE_OK:1012, S2C_ZONE_CHANGE_FAIL:1013,
    C2S_HEARTBEAT:1014,
    C2S_ADMIN_LOGIN:1015, S2C_ADMIN_LOGIN_OK:1016, S2C_ADMIN_LOGIN_FAIL:1017,
    S2C_ERROR:1018,
    S2C_SECTOR_UPDATES:1019, S2C_CREATE_PLAYER_BATCH:1020, S2C_DELETE_PLAYER_BATCH:1021,
    // 전투 (USE_COMBAT) — 번호가 한 칸만 밀려도 조용히 엉뚱한 패킷을 읽으므로 Protocol.h 와 나란히 볼 것
    C2S_ATTACK:1022, S2C_ATTACK:1023, S2C_DAMAGE:1024, S2C_DEATH:1025,
    S2C_RESPAWN:1026, S2C_ACTOR_STATS:1027,
    // 입장 (USE_LOGIN) — 접속 직후 한 번 보낸다. 새 타입은 늘 끝에만 붙는다
    C2S_ENTER_GAME:1028,
    // 경험치·레벨 (USE_EXP) — 본인 전용
    S2C_EXP:1029,
    // 인벤토리 (USE_INVENTORY) — 본인 전용. 가방 전체는 입장 때 한 번, 칸 갱신은 바뀔 때마다
    S2C_INVENTORY:1030, S2C_INVENTORY_SLOT:1031,
    C2S_USE_ITEM:1032, S2C_USE_ITEM_FAIL:1033,
    // 땅의 아이템·줍기 (USE_DROP) — 땅 번호(groundId)는 액터 번호와 따로 센다
    S2C_GROUND_ITEM_CREATE:1034, S2C_GROUND_ITEM_DELETE:1035,
    C2S_PICKUP:1036, S2C_PICKUP_FAIL:1037,
    // 스탯·장착 (USE_COMBAT · USE_EQUIP) — 내 스탯은 본인 전용. 끼우기·빼기 성공은 칸 갱신 둘 + MY_STATS 가 곧 결과다
    S2C_MY_STATS:1038, C2S_EQUIP:1039, C2S_UNEQUIP:1040, S2C_EQUIP_FAIL:1041,
    // 스킬 (USE_SKILL) — 방향은 서버가 정한다 · 대상 지정 기술만 고른 번호를 싣는다(판정은 서버). 시전은 주변 방송, 거절은 본인에게만
    C2S_USE_SKILL:1042, S2C_SKILL_CAST:1043, S2C_SKILL_FAIL:1044,
    // 마력 (USE_SKILL) — 본인에게만 온다. 대상 번호를 싣는다(ACTOR_STATS 와 같은 꼴)
    S2C_ACTOR_MP:1045,
    // 지속 효과 (USE_COMBAT) — 본인에게만 온다. 걸림·되감김·만료·죽음·존 이동, remainMs 0 = 풀림. 공격력 숫자는 MY_STATS 가 뒤따른다
    S2C_ACTOR_BUFF:1046,
    // 포털 (토글 없음) — 포털 위에서 상호작용 키. 성공은 존 이동과 같은 와이어(ZONE_INFO → ZONE_CHANGE_OK), 실패는 ZONE_CHANGE_FAIL 사유 4·5
    C2S_PORTAL_USE:1047,
    // 스킬 쿨타임 상태 (USE_SKILL) — 본인에게만 온다. 입장·존 이동 때 아직 돌고 있는 칸마다 한 장(남은 ms). 시전 순간의 쿨타임은 지금처럼 SKILL_CAST 로 센다
    S2C_SKILL_COOLDOWN_REMAIN:1048,
    // 이동 속도 (토글 없음) — 본인 + 주변. 등장 순간의 속도는 CREATE 가 싣고, 이 장은 그 뒤에 바뀐 값(운영자 /gm 켬·끔 · 속도 버프 걸림·풀림)
    S2C_ACTOR_SPEED:1049,
    // 파티 (USE_PARTY) — 고르기는 화면에서 캐릭터를 눌러서(캐릭터에 이름이 없다). 무엇이 갈지(초대·신청·추천)는 서버가 가린다
    C2S_PARTY_REQUEST:1050, C2S_PARTY_ANSWER:1051, C2S_PARTY_LEAVE:1052, C2S_PARTY_KICK:1053, C2S_PARTY_LEADER:1054, C2S_PARTY_DISBAND:1055,
    S2C_PARTY_ASK:1056, S2C_PARTY_ASK_END:1057, S2C_PARTY_NOTICE:1058, S2C_PARTY_INFO:1059, S2C_PARTY_MEMBER:1060,
    // 상점 (USE_SHOP) · 돈 (USE_INVENTORY) — 말 걸기·메뉴는 웹 혼자(서버 왕복 없음). 사고팔기는 요청마다 서버가 다시 본다
    C2S_SHOP_BUY:1061, C2S_SHOP_SELL:1062, S2C_SHOP_FAIL:1063, S2C_MONEY:1064,
    // 거래 (USE_TRADE) — 고르기는 화면에서 캐릭터를 눌러서. 「교환하기」 한 버튼(누른 쪽만 닫힘) · 올린 것은 못 뺀다(늘리기만)
    C2S_TRADE_REQUEST:1065, C2S_TRADE_ANSWER:1066, C2S_TRADE_OFFER:1067, C2S_TRADE_MONEY:1068, C2S_TRADE_COMMIT:1069, C2S_TRADE_CANCEL:1070,
    S2C_TRADE_ASK:1071, S2C_TRADE_ASK_END:1072, S2C_TRADE_STATE:1073, S2C_TRADE_END:1074, S2C_TRADE_FAIL:1075,
    // 겉모습 (USE_EQUIP) — 남이 화면에 나타날 때 CREATE 바로 뒤(겉모습이 있을 때만) · 끼우기·빼기 뒤 주변. 모르는 번호면 버린다
    S2C_ACTOR_LOOK:1076,
    // 직업 (토글 없음) — 처음 입장 때 한 번 고른다. MY_JOB 은 본인에게만(입장 때 · 고르기 답), 0 = 아직 안 고름
    C2S_CHOOSE_JOB:1077, S2C_MY_JOB:1078,
    // 기술 효과 대상 (USE_SKILL) — 피해 없는 기술(회복 · 남에게 건 버프)의 대상. 대상 주변에 대상마다 한 장
    S2C_SKILL_EFFECT:1079,
    // 이름 · 몸 겉모습 — 정식 입장으로 들어온 캐릭터만. MY_* 는 처음 입장 때 본인에게 한 번, ACTOR_NAME 은 남이 나타날 때 겉모습 바로 뒤
    S2C_MY_NAME:1080, S2C_ACTOR_NAME:1081, S2C_MY_LOOK:1082,
    // 우편 (USE_MAIL) — 탭 둘(MAIL_TAB). 존 서버는 목록을 안 들고 요청마다 DB 에서 읽는다. 결과는 MAIL_RESULT 한 장(본인)
    C2S_MAIL_LIST:1083, C2S_MAIL_READ:1084, C2S_MAIL_SEND:1085, C2S_MAIL_TAKE:1086, C2S_ACCMAIL_TAKE:1087, C2S_MAIL_DELETE:1088,
    S2C_MAIL_LIST:1089, S2C_MAIL_BODY:1090, S2C_MAIL_RESULT:1091, S2C_MAIL_COUNT:1092,
    // 채널 목록 · 다른 존 서버로 채널 바꾸기 — 1083~1092 는 우편 몫
    C2S_CHANNEL_LIST_REQ:1093, S2C_CHANNEL_LIST:1094, C2S_CHANNEL_MOVE_REQ:1095, S2C_CHANNEL_MOVE:1096,
    // 퀘스트 (USE_QUEST) — 말 걸기 · 대사는 웹 혼자(QuestDialog.csv). 받기 · 완료 · 포기만 서버가 본다. STATE 는 최종값(본인)
    C2S_QUEST_ACCEPT:1097, C2S_QUEST_COMPLETE:1098, C2S_QUEST_ABANDON:1099, S2C_QUEST_STATE:1100, S2C_QUEST_FAIL:1101,
    // 스킬 시전 시간 (USE_SKILL · 12-09) — 외우던 주문이 끊겼다(주변 방송). 시작은 지금처럼 SKILL_CAST 한 장
    S2C_SKILL_CANCEL:1102,
    // 귓속말 — 이름으로 한 사람에게만. 1102 는 스킬 시전 시간 · 1103~1109 는 다른 작업 몫이라 1110 부터(Protocol.h 와 같은 번호)
    C2S_WHISPER:1110, S2C_WHISPER:1111, S2C_WHISPER_FAIL:1112,
    // 아이템 버리기 (USE_DROP) — 가방 칸 → 내 발밑 땅. 1113~1119 는 비워 둔다(Protocol.h 와 같은 번호)
    C2S_ITEM_DISCARD:1120, S2C_ITEM_DISCARD_FAIL:1121,
    // 창고 (USE_STORAGE) — 창고 NPC 앞에서 가방 ↔ 창고 20칸. 1122~1129 는 비워 둔다(Protocol.h 와 같은 번호)
    C2S_STORAGE_OPEN:1130, S2C_STORAGE_LIST:1131, C2S_STORAGE_PUT:1132, C2S_STORAGE_TAKE:1133, S2C_STORAGE_FAIL:1134,
    // 가방 정리 (USE_INVENTORY) — 요청 하나에 세 탭. 답은 바뀐 칸의 S2C_INVENTORY_SLOT 뿐. 1135~1139 는 비워 둔다(Protocol.h 와 같은 번호)
    C2S_INVENTORY_SORT:1140,
    // 장비 강화 (USE_ENHANCE) — 대장장이 앞에서 장비 한 칸을 +1. 답은 요청마다 결과 한 장(성공이면 그 앞에 칸 · 돈 패킷). 1141~1149 는 비워 둔다(Protocol.h 와 같은 번호)
    C2S_ITEM_ENHANCE:1150, S2C_ITEM_ENHANCE_RESULT:1151,
    // 친구 목록 (USE_FRIEND) — 이름으로 추가 · 삭제. 접속 여부는 상대도 나를 추가했을 때만 보인다. 1152~1159 는 비워 둔다(Protocol.h 와 같은 번호)
    C2S_FRIEND_ADD:1160, C2S_FRIEND_REMOVE:1161, S2C_FRIEND_LIST:1162, S2C_FRIEND_UPDATE:1163, S2C_FRIEND_FAIL:1164,
    // 1:1 결투 (USE_DUEL) — 신청 · 수락하면 두 사람 사이 평타의 막타가 체력 1 에서 멈추고 결투가 끝난다. 1165~1169 는 비워 둔다(Protocol.h 와 같은 번호)
    C2S_DUEL_REQUEST:1170, C2S_DUEL_ANSWER:1171, S2C_DUEL_ASK:1172, S2C_DUEL_ASK_END:1173, S2C_DUEL_START:1174, S2C_DUEL_END:1175, S2C_DUEL_FAIL:1176,
    // 존 서버 업데이트 — 채널 이동을 전후한 안내와 응답 (UpdateWire.h)
    S2C_UPDATE:1180, C2S_UPDATE_REPLY:1181, C2S_UPDATE_ROOM:1182
  };
  // 파티 — Protocol.h PartyAskKind · PartyNotice 순서 그대로(값이 와이어에 실린다). 한글 문구는 live.html 이 이름으로 고른다
  const PARTY_ASK_KIND = ['INVITE','APPLY','SUGGEST'];
  const PARTY_NOTICE = ['SENT_INVITE','SENT_APPLY','SENT_SUGGEST',
    'NO_TARGET','SELF','SAME_PARTY','BOTH_IN_PARTY','FULL','NOT_LEADER','NOT_IN_PARTY','NOT_MEMBER','TARGET_BUSY','SELF_BUSY','NO_REQUEST',
    'DECLINED','EXPIRED','CANCELLED','JOINED','LEFT','KICKED','LEADER','DISBANDED',
    'ROOM_NOT_GATHERED','ROOM_DEAD','ROOM_LOCKED','NO_WORLD'];
  const PARTY_MAX_MEMBERS = 8;      // Protocol.h PARTY_MAX_MEMBERS — INFO 줄 수 상한
  const PARTY_MEMBER_BYTES = 45;    // Protocol.h PartyMemberEntry = PartyPerson 30 + hp·maxHp·mapId 12 + visibleChannel 2 + online 1
  // 아이템 쓰기 거절 사유 — Protocol.h UseItemFail 순서 그대로(값이 와이어에 실린다). 서버가 이 순서로 보고 먼저 걸린 하나를 보낸다
  const USE_FAIL = ['BAD_SLOT','EMPTY','NOT_USABLE','DEAD','COOLDOWN','FULL_HP','FULL_MP','IN_TRADE','ITEM_CHANGED'];
  // 땅의 아이템 — Protocol.h GroundItemAppear · GroundItemGone · PickupFail 순서 그대로(값이 와이어에 실린다)
  const GROUND_APPEAR = ['SEEN','DROP'];
  const GROUND_GONE   = ['OUT_OF_SIGHT','PICKED','EXPIRED'];
  const PICKUP_FAIL   = ['DEAD','NO_ITEM','NOT_OWNER','TAB_FULL','MONEY_FULL'];
  // 사고팔기 거절 사유 — Protocol.h ShopFail 순서 그대로(값이 와이어에 실린다). 한글 문구는 live.html 이 이름으로 고른다
  const SHOP_FAIL = ['DEAD','NO_NPC','NOT_IN_REACH','NOT_SOLD_HERE','NOT_BOUGHT_HERE','BAD_SLOT','BAD_COUNT','NOT_ENOUGH_MONEY','BAG_FULL','MONEY_FULL','IN_TRADE','ITEM_CHANGED'];
  // 거래 — Protocol.h TradeFail · TradeEnd 순서 그대로(값이 와이어에 실린다). 한글 문구는 live.html 이 이름으로 고른다
  const TRADE_FAIL = ['NO_TARGET','SELF','NOT_IN_REACH','DEAD','TARGET_DEAD','TARGET_BUSY','SELF_BUSY','NO_REQUEST','NOT_IN_TRADE','CLOSED',
    'BAD_SLOT','ALREADY_OFFERED','NOT_TRADABLE','BAD_COUNT','ITEMS_FULL','NOT_ENOUGH_MONEY','NOT_HERE','ITEM_CHANGED'];
  const TRADE_END = ['DONE','CANCELLED','DECLINED','EXPIRED','LEFT','DEAD','NOT_IN_REACH','BAG_FULL','MONEY_FULL','CHANGED','SAVE_DELAY'];
  const TRADE_MAX_ITEMS = 20;       // Protocol.h TRADE_MAX_ITEMS — 거래창 한쪽 줄 수 상한
  const TRADE_SIDE_BYTES = 230;     // Protocol.h TradeSide = money i64 · closed u8 · count u8 · 칸 줄(11B — 강화 단계 포함) × TRADE_MAX_ITEMS
  // 우편 — Protocol.h MailTab · MailAction · MailResult · MailCountKind 순서 그대로(값이 와이어에 실린다). 한글 문구는 live.html 이 이름으로 고른다
  const MAIL_TAB = { CHARACTER:0, ACCOUNT:1 };
  const MAIL_ACTION = ['LIST','READ','SEND','TAKE','ACC_TAKE','ERASE','ACC_ERASE','RESUME'];
  const MAIL_RESULT = ['OK','BUSY','NOT_HERE','DEAD','NO_CHARACTER','DB_ERROR','BAD_NAME','BAD_TEXT','BAD_MONEY','BAD_SLOT','BAD_COUNT',
    'NOT_TRADABLE','NOT_ENOUGH_MONEY','NO_TARGET','SELF','TARGET_DELETED','TARGET_FULL','BAG_CHANGED','GONE','NO_ATTACH','CANNOT_DELETE',
    'ITEM_UNKNOWN','BAG_FULL','MONEY_FULL','ACC_OFFLINE','ACC_TIMEOUT','OTHER_CHARACTER','ENHANCED'];
  const MAIL_COUNT_KIND = ['UNKNOWN','EXACT','ARRIVED'];
  // 퀘스트 — Protocol.h QuestState · QuestFail 순서 그대로(값이 와이어에 실린다). 한글 문구는 live.html 이 이름으로 고른다
  const QUEST_STATE = ['NONE','ACTIVE','DONE'];
  const QUEST_FAIL = ['DEAD','NO_NPC','NOT_IN_REACH','NOT_GIVER','LEVEL','PREV','ALREADY','FULL','IN_TRADE','NOT_ACTIVE','NOT_DONE','NO_ITEM'];
  const QUEST_MAX_ACTIVE = 10;      // Protocol.h QUEST_MAX_ACTIVE — 동시에 진행할 수 있는 수(웹은 받기 단추를 미리 막는 데만 쓴다 · 판정은 서버)
  const QUEST_GOAL_SLOTS = 3;       // Protocol.h QUEST_GOAL_SLOTS — STATE 의 progress 칸 수
  const MAIL_MAX_ITEMS = 8;         // Protocol.h MAIL_MAX_ITEMS — 첨부 칸 상한
  const MAIL_TITLE_MAX = 20;        // Protocol.h MAIL_TITLE_MAX — 제목 칸(UTF-16 칸 · maxlength 와 같은 단위)
  const WHISPER_MAX_LEN = 100;      // Protocol.h WHISPER_MAX_LEN — 귓속말 말 칸
  const WHISPER_DIR = ['RECEIVED','SENT'];                              // Protocol.h WhisperDir — 0 받음 · 1 보냄 확인
  const WHISPER_FAIL = ['','NO_TARGET','SELF','EMPTY','NO_WORLD'];   // Protocol.h WhisperFail — 값이 곧 자리(0 은 안 쓴다)
  const DISCARD_FAIL = ['DEAD','BAD_SLOT','IN_TRADE','NOT_DROPPABLE','BAD_COUNT','ITEM_CHANGED','ENHANCED'];   // Protocol.h DiscardFail 순서 그대로
  // 장비 강화 — Protocol.h EnhanceResult 순서 그대로(값이 와이어에 실린다). 0 성공 · 1 실패(돈만 잃음) · 2 이상은 거절(서버 판정 순서). 한글 문구는 live.html 이 이름으로 고른다
  const ENHANCE_RESULT = ['SUCCESS','FAILED','DEAD','NO_NPC','NOT_IN_REACH','NOT_SMITH','BAD_SLOT','ITEM_CHANGED','LEVEL_CHANGED','NOT_EQUIP','IN_TRADE','MAX_LEVEL','NOT_ENOUGH_MONEY'];
  const ENHANCE_LEVEL_CAP = 20;     // Protocol.h ENHANCE_LEVEL_CAP — 단계 상한(와이어 u8 · 강화 표 줄 수 상한)
  // 친구 목록 — Protocol.h FriendChange · FriendFail · FriendListStatus 순서 그대로(값이 와이어에 실린다). 한글 문구는 live.html 이 이름으로 고른다
  const FRIEND_MAX = 50;            // Protocol.h FRIEND_LIST_MAX — 한 사람의 친구 상한(목록 줄 수 상한)
  const FRIEND_ROW_BYTES = 21;      // Protocol.h FriendEntry = characterId i64 · name u16×6 · online u8
  const FRIEND_CHANGE = ['ADDED','REMOVED','ONLINE','OFFLINE','REFRESH'];
  const FRIEND_FAIL = ['','NOT_FOUND','SELF','ALREADY','FULL','NOT_FRIEND','BAD_NAME','BUSY','DB_ERROR','NO_CHARACTER'];   // 값이 곧 자리(0 은 안 쓴다)
  const FRIEND_STATUS = ['UNKNOWN','KNOWN'];
  const DUEL_FAIL = ['NO_TARGET','SELF','DEAD','TARGET_DEAD','SELF_BUSY','TARGET_BUSY','NO_REQUEST'];   // Protocol.h DuelFail 순서 그대로
  const DUEL_END = ['DEFEATED','DECLINED','EXPIRED','LEFT','DEAD'];                                       // Protocol.h DuelEnd 순서 그대로
  const STORAGE_FAIL = ['DEAD','NO_NPC','NOT_IN_REACH','NOT_STORAGE','BAD_SLOT','IN_TRADE','BAD_COUNT','STORAGE_FULL','BAG_FULL','ITEM_CHANGED'];   // Protocol.h StorageFail 순서 그대로
  const STORAGE_SLOT_FIRST = 500, STORAGE_SLOTS = 20;   // Protocol.h — 창고 칸 번호 500~519(가방 탭과 착용 칸 900 사이). 칸 패킷이 이 구간이면 창고 칸이다
  const MAIL_BODY_MAX = 200;        // Protocol.h MAIL_BODY_MAX — 본문 칸(줄바꿈도 1칸)
  const MAIL_LINE_BYTES = 138;      // Protocol.h MailLine = mailId i64 · money i64 · fromName u16×6 · title u16×20 · remainSec u32 · flags u8 · itemCount u8 · 칸(8B) × 8
  const MAIL_LINE_READ = 0x01, MAIL_LINE_CLAIMING = 0x02;   // Protocol.h MAIL_LINE_* — flags 비트
  // 가방 탭 구간 — Protocol.h INV_TAB_RANGES 사본(InvTab 순서: 장비·소비·기타). 칸 번호가 곧 DB 열쇠라
  //   한쪽만 고치면 웹이 엉뚱한 탭에 그린다 — Protocol.h 와 나란히 볼 것.
  const INV_TAB_RANGES = [ { first:0, n:20 }, { first:100, n:20 }, { first:200, n:20 } ];
  // 착용 칸 — Protocol.h EQUIP_SLOT_FIRST + EquipSlot 사본(12-17 부위 다섯). 가방 탭과 따로 세고, 가방과 같은 칸 목록(S2C_INVENTORY)에 실려 온다
  const EQUIP_SLOT = { WEAPON:900, HEAD:901, BODY:902, FEET:903, ACC:904 };
  // 부위 글자 — 아이템 표 slot 칸 · EquipSlot 순서(색인 i = 칸 900+i) · 서버 지표 라벨 part 와 같은 글자
  const EQUIP_PARTS = ['weapon','head','body','feet','acc'];
  // 끼우기·빼기 거절 사유 — Protocol.h EquipFail 순서 그대로(값이 와이어에 실린다)
  const EQUIP_FAIL = ['BAD_SLOT','EMPTY','NOT_EQUIPPABLE','DEAD','COOLDOWN','TAB_FULL','IN_TRADE','ITEM_CHANGED','WRONG_JOB','LEVEL_TOO_LOW'];
  // 스킬 거절 사유 — Protocol.h SkillFail 순서 그대로(값이 와이어에 실린다). 거절이면 체력·마력·쿨타임이 그대로다
  const SKILL_FAIL = ['BAD_SKILL','DEAD','COOLDOWN','LOW_HP','NO_TARGET','LOW_MP','OUT_OF_RANGE','CASTING','BLOCKED'];
  // 주문이 끊긴 까닭 — Protocol.h SkillCancel 순서 그대로(12-09). 맞는 것으로는 안 끊긴다
  const SKILL_CANCEL = ['MOVE','ATTACK','DEAD','END_CHECK'];
  // 맵 이동 실패 사유 — Protocol.h MSG_S2C_ZONE_CHANGE_FAIL 의 reason 주석 순서 그대로(존 이동 요청 · 포털 공통)
  const ZONE_FAIL = ['NOT_FOUND','FULL','SAME_ZONE','NOT_ALLOWED','TOO_FAR','NO_PORTAL','BUSY','DEAD','NOT_HERE','SAVE_FAILED','ZONE_DOWN'];
  // 표시 문자의 부류 값 — Protocol.h DISPLAY_MONSTER · DISPLAY_NPC 사본. 0x20 미만이면 사람이 아니고, 어느 몬스터·NPC 인지는 등장 엔트리의 defId
  const DISPLAY_MONSTER = 0x01;
  const DISPLAY_NPC     = 0x02;
  const NAME =Object.fromEntries(Object.entries(MSG).map(([k,v])=>[v,k]));
  const DIR = { NONE:0, UP:1, DOWN:2, LEFT:3, RIGHT:4 };  // Player.h
  const MOVE = { IDLE:0, MOVING:1 };
  const POS_QUANT_INV = 1 / 512;   // SectorUpdateEntry ships coords as uint16 ticks (Protocol.h POS_QUANT_SCALE)
  const U16LE = new TextDecoder('utf-16le');
  const U8 = new TextDecoder('utf-8');

  // 등장 상태 구조체 — Protocol.h ActorSnapshot(CREATE_MY 는 맨 끝 · 엔트리는 defId 앞). 필드를 늘리면 여기와 아래 묶음 보폭을 같이 고칠 것
  function readSnap(dv, o) { return { hp:dv.getInt32(o,true), maxHp:dv.getInt32(o+4,true) }; }
  const CREATE_ENTRY_BYTES = 31;   // Protocol.h CreatePlayerEntry = 몸통 21 + ActorSnapshot 8 + defId 2
  // 남의 캐릭터 한 명분 — Protocol.h CreatePlayerEntry. CREATE_OTHER 의 몸통이자 묶음 엔트리라 둘이 이것 하나를 부른다
  //   defId = 몬스터 번호(MonsterTable.csv) · NPC 번호(NpcTable.csv) · 사람 0 — 어느 표인지는 displayChar 의 부류(DISPLAY_*)
  function readCreateEntry(dv, o) {
    return { playerId:dv.getInt32(o,true), direction:dv.getUint8(o+4), moveState:dv.getUint8(o+5),
      displayChar:dv.getUint8(o+6), colorIndex:dv.getUint8(o+7), spawnReason:dv.getUint8(o+8),
      x:dv.getFloat32(o+9,true), y:dv.getFloat32(o+13,true), speed:dv.getInt32(o+17,true),
      ...readSnap(dv, o+21), defId:dv.getUint16(o+29,true) };
  }
  // 이름 칸 — u16 6칸(Protocol.h CHAR_NAME_MAX_LEN). 6글자면 끝 표시 0 이 없다 — 0 에서 끝내되 6칸을 넘지 않는다. 이름 없음 = ''
  const NAME_CELLS = 6;
  function readName(dv, o) {
    let s = '';
    for (let i = 0; i < NAME_CELLS; i++) { const c = dv.getUint16(o+i*2,true); if (!c) break; s += String.fromCharCode(c); }
    return s;
  }
  // 글자 칸 n 칸 — 0 에서 끝낸다(우편 제목 · 본문). 대리쌍은 칸 그대로 이어 붙여 JS 문자열이 된다
  function readCells(dv, o, n) {
    let s = '';
    for (let i = 0; i < n; i++) { const c = dv.getUint16(o+i*2,true); if (!c) break; s += String.fromCharCode(c); }
    return s;
  }
  // 친구 줄 — Protocol.h FriendEntry 21B. characterId 는 문자열로 든다(파티 characterId 와 같은 까닭 — 53비트를 넘는다)
  function readFriendRow(dv, o) {
    return { characterId: dv.getBigInt64(o,true).toString(), name: readName(dv, o+8), online: dv.getUint8(o+20) !== 0 };
  }
  // 글자 칸 쓰기 — n 칸까지(넘치면 자른다 · 남은 칸은 ArrayBuffer 의 0 그대로). 대리쌍을 반으로 자르면 서버가 BAD_TEXT 로 거절한다
  function writeCells(d, o, str, n) {
    const s = String(str||'');
    const len = Math.min(s.length, n);
    for (let i = 0; i < len; i++) d.setUint16(o+i*2, s.charCodeAt(i), true);
  }
  // 우편 목록 한 줄 — Protocol.h MailLine 138B. mailId 는 문자열로 든다(파티 characterId 와 같은 까닭)
  function readMailLine(dv, o) {
    let n = dv.getUint8(o+73); if (n > MAIL_MAX_ITEMS) n = MAIL_MAX_ITEMS;
    const items = [];
    for (let i=0;i<n;i++){ const e=o+74+i*8; items.push({ itemId:dv.getInt32(e,true), count:dv.getInt32(e+4,true) }); }
    const flags = dv.getUint8(o+72);
    return { mailId:dv.getBigInt64(o,true).toString(), money:Number(dv.getBigInt64(o+8,true)), fromName:readName(dv, o+16),
      title:readCells(dv, o+28, MAIL_TITLE_MAX), remainSec:dv.getUint32(o+68,true),
      read:(flags & MAIL_LINE_READ)!==0, claiming:(flags & MAIL_LINE_CLAIMING)!==0, items };
  }
  // 몸 겉모습 — Protocol.h BodyLook 6B = gender · skin · hair · top · bottom · 빈자리. gender 0 = 외형 없음(해시로 그린다)
  function readBody(dv, o) {
    return { gender:dv.getUint8(o), skin:dv.getUint8(o+1), hair:dv.getUint8(o+2), top:dv.getUint8(o+3), bottom:dv.getUint8(o+4) };
  }
  // 겉모습 구조체 — Protocol.h ActorLook 10B = weaponItemId u16(0 = 맨손) · BodyLook 6B · jobId u16(0 = 안 고름). 칸을 늘리면 여기 한 곳(ACTOR_LOOK 크기 단언이 알려 준다)
  function readLook(dv, o) { return { weaponItemId:dv.getUint16(o,true), body:readBody(dv, o+2), jobId:dv.getUint16(o+8,true) }; }
  // 파티원 정보 구조체 — Protocol.h PartyPerson 30B = characterId i64 · actorId i32(같은 존 서버일 때만, 아니면 0) · displayChar u8 · colorIndex u8 · level i32 · 이름 u16×6.
  //   characterId 는 문자열로 든다 — Number 로 바꾸면 2^53 을 넘는 번호가 깨진다
  function readPartyPerson(dv, o) {
    return { characterId:dv.getBigInt64(o,true).toString(), actorId:dv.getInt32(o+8,true), displayChar:dv.getUint8(o+12), colorIndex:dv.getUint8(o+13), level:dv.getInt32(o+14,true), name:readName(dv, o+18) };
  }
  // 파티원 한 줄 — Protocol.h PartyMemberEntry 45B = PartyPerson 30 · hp i32 · maxHp i32 · mapId i32 · visibleChannel u16(방 맵과 오프라인은 0) · online u8. INFO 의 줄이자 MEMBER 의 몸통
  function readPartyMember(dv, o) {
    return { ...readPartyPerson(dv, o), hp:dv.getInt32(o+30,true), maxHp:dv.getInt32(o+34,true), mapId:dv.getInt32(o+38,true), visibleChannel:dv.getUint16(o+42,true), online:dv.getUint8(o+44)!==0 };
  }
  // 거래창 한쪽 — Protocol.h TradeSide 230B. 칸 줄은 가방 칸과 같은 꼴(slot u16 · itemId i32 · count i32 · enhance u8 = 11B). count 는 상한으로 한 번 더 막는다
  function readTradeSide(dv, o) {
    let count = dv.getUint8(o+9); if (count > TRADE_MAX_ITEMS) count = TRADE_MAX_ITEMS;
    const items = [];
    for (let i=0;i<count;i++){ const e=o+10+i*11; items.push({ slot:dv.getUint16(e,true), itemId:dv.getInt32(e+2,true), count:dv.getInt32(e+6,true), enhance:dv.getUint8(e+10) }); }
    return { money:Number(dv.getBigInt64(o,true)), closed:dv.getUint8(o+8)!==0, items };
  }

  // ---- decode one packet body (dv positioned at packet start, total = header.size) ----
  function decodePacket(dv, base, size) {
    const type = dv.getUint16(base + 2, true);
    const p = { type, name: NAME[type] || ('?' + type) };
    const o = base + 4; // after header
    switch (type) {
      case MSG.S2C_ZONE_INFO:
        p.mapId=dv.getInt32(o,true); p.channelIndex=dv.getInt32(o+4,true);
        p.mapWidth=dv.getInt32(o+8,true); p.mapHeight=dv.getInt32(o+12,true); p.sectorSize=dv.getInt32(o+16,true);
        break;
      // ZONE_CHANGE_OK 23B = mapId i32 · channelIndex i32 · playerId i32 · displayChar u8 · colorIndex u8 · direction u8 · x f32 · y f32
      //   존을 옮긴 내 자리 — 체력은 안 싣는다(존을 옮겨도 그대로다)
      case MSG.S2C_ZONE_CHANGE_OK:
        p.mapId=dv.getInt32(o,true); p.channelIndex=dv.getInt32(o+4,true); p.playerId=dv.getInt32(o+8,true);
        p.displayChar=dv.getUint8(o+12); p.colorIndex=dv.getUint8(o+13); p.direction=dv.getUint8(o+14);
        p.x=dv.getFloat32(o+15,true); p.y=dv.getFloat32(o+19,true); break;
      //   ZONE_CHANGE_FAIL 1B = reason u8 (ZONE_FAIL)
      case MSG.S2C_ZONE_CHANGE_FAIL:
        p.reason=dv.getUint8(o); p.reasonName=ZONE_FAIL[p.reason] || ('?'+p.reason); break;
      case MSG.S2C_CREATE_MY_PLAYER:
        p.playerId=dv.getInt32(o,true); p.direction=dv.getUint8(o+4);
        p.displayChar=dv.getUint8(o+5); p.colorIndex=dv.getUint8(o+6);
        p.x=dv.getFloat32(o+7,true); p.y=dv.getFloat32(o+11,true); p.speed=dv.getInt32(o+15,true);
        Object.assign(p, readSnap(dv, o+19));
        break;
      case MSG.S2C_CREATE_OTHER_PLAYER:
        Object.assign(p, readCreateEntry(dv, o));
        break;
      case MSG.S2C_DELETE_PLAYER:
        p.playerId=dv.getInt32(o,true); break;
      case MSG.S2C_MOVE_START:
      case MSG.S2C_MOVE_STOP:
        p.playerId=dv.getInt32(o,true); p.direction=dv.getUint8(o+4);
        p.x=dv.getFloat32(o+5,true); p.y=dv.getFloat32(o+9,true); break;
      case MSG.S2C_SYNC_POSITION:
        p.playerId=dv.getInt32(o,true); p.x=dv.getFloat32(o+4,true); p.y=dv.getFloat32(o+8,true); break;
      case MSG.S2C_CHAT: {
        p.playerId=dv.getInt32(o,true); p.displayChar=dv.getUint8(o+4); p.colorIndex=dv.getUint8(o+5);
        // wchar_t[] UTF-16LE from o+6 .. end, includes trailing NUL code unit
        const bytes = size - 10; // header4 + pid4 + 2 flag bytes = 10
        let s = '';
        if (bytes > 0) {
          const sub = new Uint8Array(dv.buffer, dv.byteOffset + o + 6, bytes);
          s = U16LE.decode(sub);
          const nul = s.indexOf('\u0000'); if (nul >= 0) s = s.slice(0, nul);
        }
        p.message = s; break;
      }
      case MSG.S2C_SECTOR_UPDATES: {
        const count = dv.getUint16(o, true); p.count = count; p.entries = [];
        let e = o + 2;
        for (let i=0;i<count;i++){
          const ds = dv.getUint8(e+8);   // low nibble = Direction, high nibble = MoveState
          p.entries.push({ playerId:dv.getInt32(e,true),
            x:dv.getUint16(e+4,true)*POS_QUANT_INV, y:dv.getUint16(e+6,true)*POS_QUANT_INV,
            direction:ds & 0x0F, moveState:ds >> 4 }); e += 9;
        }
        break;
      }
      case MSG.S2C_CREATE_PLAYER_BATCH: {
        const count = dv.getUint16(o, true); p.count = count; p.entries = [];
        let e = o + 2;
        for (let i=0;i<count;i++){
          p.entries.push(readCreateEntry(dv, e)); e += CREATE_ENTRY_BYTES;
        }
        break;
      }
      case MSG.S2C_DELETE_PLAYER_BATCH: {
        const count = dv.getUint16(o, true); p.count = count; p.entries = [];
        let e = o + 2;
        for (let i=0;i<count;i++){ p.entries.push({ playerId:dv.getInt32(e,true) }); e += 4; }
        break;
      }
      case MSG.S2C_ERROR: {
        // char[256] UTF-8 — 서버가 한글 답(채팅 명령 등)을 보낸다. 'ascii' 로 풀면 한글이 깨진다.
        //   NUL 에서 자른다 — 뒤는 0 으로 채워져 있다.
        const sub = new Uint8Array(dv.buffer, dv.byteOffset + o, size - 4);
        const s = U8.decode(sub); const nul = s.indexOf('\u0000');
        p.message = nul >= 0 ? s.slice(0, nul) : s; break;
      }
      // ---- 전투 (USE_COMBAT) — 필드 순서는 Protocol.h 의 구조체 그대로 ----
      case MSG.S2C_ATTACK:                       // 헛스윙도 온다 (휘두르는 그림용)
        // targetId = 원거리 평타(살수)로 맞을 상대 · 근접과 헛방은 0. 옛 서버(9B — 대상 칸 없음)면 0 으로 읽는다
        p.attackerId=dv.getInt32(o,true); p.direction=dv.getUint8(o+4);
        p.targetId = size>=13 ? dv.getInt32(o+5,true) : 0; break;
      case MSG.S2C_DAMAGE:
        p.targetId=dv.getInt32(o,true); p.attackerId=dv.getInt32(o+4,true);
        p.damage=dv.getInt32(o+8,true); p.remainHp=dv.getInt32(o+12,true); break;
      case MSG.S2C_DEATH:
        p.targetId=dv.getInt32(o,true); break;
      case MSG.S2C_RESPAWN:
        p.targetId=dv.getInt32(o,true);
        p.x=dv.getFloat32(o+4,true); p.y=dv.getFloat32(o+8,true); p.hp=dv.getInt32(o+12,true); break;
      case MSG.S2C_ACTOR_STATS:                  // 체력 갱신(물약·레벨업) — 등장 순간 체력은 CREATE 가 싣는다
        p.actorId=dv.getInt32(o,true); p.hp=dv.getInt32(o+4,true); p.maxHp=dv.getInt32(o+8,true); break;
      // ---- 경험치·레벨 (USE_EXP) — 본인 전용. 표는 서버 것이라 막대의 분자·분모가 같이 온다 ----
      //   #pragma pack(1) 이라 int32 뒤에 int64 가 곧바로 붙는다(패딩 없음) → 오프셋 4,8,16,24
      //   nextLevelExp 가 0 이면 만렙 — 나누지 말고 MAX 로 그린다
      case MSG.S2C_EXP:
        p.level=dv.getInt32(o,true);
        p.exp=Number(dv.getBigInt64(o+4,true));
        p.levelBaseExp=Number(dv.getBigInt64(o+12,true));
        p.nextLevelExp=Number(dv.getBigInt64(o+20,true)); break;
      // ---- 인벤토리 (USE_INVENTORY) — 칸 한 개 = slot u16 + itemId i32 + count i32 + enhance u8 = 11B (pack(1) · 12-16 강화 단계) ----
      //   전체 목록은 빈 칸을 안 싣는다. count 는 header.size 로 한 번 더 막는다(서버 이상 시 넘겨 읽지 않게).
      case MSG.S2C_INVENTORY: {
        let count = dv.getUint16(o, true);
        const avail = Math.floor((size - 6) / 11); if (count > avail) count = avail;
        p.count = count; p.entries = [];
        let e = o + 2;
        for (let i=0;i<count;i++){ p.entries.push({ slot:dv.getUint16(e,true), itemId:dv.getInt32(e+2,true), count:dv.getInt32(e+6,true), enhance:dv.getUint8(e+10) }); e += 11; }
        break;
      }
      case MSG.S2C_INVENTORY_SLOT:               // 칸의 최종값(15B) — itemId 0 = 비었다 · enhance = 강화 단계(장비 아님 · 빈 칸 = 0)
        p.slot=dv.getUint16(o,true); p.itemId=dv.getInt32(o+2,true); p.count=dv.getInt32(o+6,true); p.enhance=dv.getUint8(o+10); break;
      case MSG.S2C_USE_ITEM_FAIL:                // 성공은 따로 안 온다 — 칸 갱신과 S2C_ACTOR_STATS(마력 물약이면 S2C_ACTOR_MP)가 곧 결과다
        p.slot=dv.getUint16(o,true); p.reason=dv.getUint8(o+2); p.reasonName=USE_FAIL[p.reason] || ('?'+p.reason); break;
      // ---- 땅의 아이템 (USE_DROP) — pack(1) 이라 int32·float 뒤 uint8 이 곧바로 붙는다 ----
      //   CREATE 25B = groundId i32 · itemId i32 · count i32 · x f32 · y f32 · reason u8 (Protocol.h static_assert)
      //   같은 groundId 가 두 번 올 수 있다 — 받는 쪽은 덮어쓴다. 주인은 안 실린다
      case MSG.S2C_GROUND_ITEM_CREATE:
        p.groundId=dv.getInt32(o,true); p.itemId=dv.getInt32(o+4,true); p.count=dv.getInt32(o+8,true);
        p.x=dv.getFloat32(o+12,true); p.y=dv.getFloat32(o+16,true);
        p.reason=dv.getUint8(o+20); p.reasonName=GROUND_APPEAR[p.reason] || ('?'+p.reason); break;
      //   DELETE 13B = groundId i32 · reason u8 · pickerId i32 (PICKED 일 때 주운 캐릭터, 아니면 0). 모르는 번호면 받는 쪽이 버린다
      case MSG.S2C_GROUND_ITEM_DELETE:
        p.groundId=dv.getInt32(o,true); p.reason=dv.getUint8(o+4); p.reasonName=GROUND_GONE[p.reason] || ('?'+p.reason);
        p.pickerId=dv.getInt32(o+5,true); break;
      //   PICKUP_FAIL 9B = reason u8 · itemId i32 (TAB_FULL 이면 고른 아이템 — 어느 탭이 찼는지 안다). 성공은 DELETE(PICKED, 나)
      case MSG.S2C_PICKUP_FAIL:
        p.reason=dv.getUint8(o); p.reasonName=PICKUP_FAIL[p.reason] || ('?'+p.reason); p.itemId=dv.getInt32(o+1,true); break;
      // ---- 스탯·장착 (USE_COMBAT · USE_EQUIP) ----
      //   MY_STATS 12B = attack i32 · defense i32 — 최종값(레벨 표 + 착용 장비). 클라는 합을 계산하지 않는다
      case MSG.S2C_MY_STATS:
        p.attack=dv.getInt32(o,true); p.defense=dv.getInt32(o+4,true); break;
      //   EQUIP_FAIL 7B = slot u16 · reason u8 (요청에 실린 칸 번호 그대로)
      case MSG.S2C_EQUIP_FAIL:
        p.slot=dv.getUint16(o,true); p.reason=dv.getUint8(o+2); p.reasonName=EQUIP_FAIL[p.reason] || ('?'+p.reason); break;
      // ---- 스킬 (USE_SKILL) ----
      //   SKILL_CAST 11B = casterId i32 · skillId u16 · direction u8 — 시전자 주변 방송(본인 포함). 쿨타임은 표의 cooldownMs 로 받은 순간부터 센다
      case MSG.S2C_SKILL_CAST:
        p.casterId=dv.getInt32(o,true); p.skillId=dv.getUint16(o+4,true); p.direction=dv.getUint8(o+6); break;
      //   SKILL_FAIL 7B = skillId u16 · reason u8 (요청에 실린 번호 그대로)
      case MSG.S2C_SKILL_FAIL:
        p.skillId=dv.getUint16(o,true); p.reason=dv.getUint8(o+2); p.reasonName=SKILL_FAIL[p.reason] || ('?'+p.reason); break;
      //   SKILL_CANCEL 11B = casterId i32 · skillId u16 · reason u8 (SKILL_CANCEL) — 시전자 주변 방송(본인 포함). 끊긴 주문은 비용을 안 뗐다
      case MSG.S2C_SKILL_CANCEL:
        p.casterId=dv.getInt32(o,true); p.skillId=dv.getUint16(o+4,true); p.reason=dv.getUint8(o+6); p.reasonName=SKILL_CANCEL[p.reason] || ('?'+p.reason); break;
      //   ACTOR_MP 16B = actorId i32 · mp i32 · maxMp i32 — 본인에게만(접속·존 이동·레벨업·스킬 소모·마력 물약)
      case MSG.S2C_ACTOR_MP:
        p.actorId=dv.getInt32(o,true); p.mp=dv.getInt32(o+4,true); p.maxMp=dv.getInt32(o+8,true); break;
      //   ACTOR_BUFF 14B = actorId i32 · buffId u16 · remainMs u32 — 본인에게만(걸림·되감김·만료·죽음·존 이동). remainMs 0 = 풀림
      case MSG.S2C_ACTOR_BUFF:
        p.actorId=dv.getInt32(o,true); p.buffId=dv.getUint16(o+4,true); p.remainMs=dv.getUint32(o+6,true); break;
      //   SKILL_COOLDOWN_REMAIN 14B = actorId i32 · skillId u16 · remainMs u32 — 본인에게만(입장·존 이동). remainMs 는 늘 1 이상
      case MSG.S2C_SKILL_COOLDOWN_REMAIN:
        p.actorId=dv.getInt32(o,true); p.skillId=dv.getUint16(o+4,true); p.remainMs=dv.getUint32(o+6,true); break;
      //   SKILL_EFFECT 14B = casterId i32 · targetId i32 · skillId u16 — 대상 주변
      case MSG.S2C_SKILL_EFFECT:
        p.casterId=dv.getInt32(o,true); p.targetId=dv.getInt32(o+4,true); p.skillId=dv.getUint16(o+8,true); break;
      //   MY_JOB 6B = jobId u16 — 본인에게만(입장 때 · 고르기 답). 0 = 아직 안 고름
      case MSG.S2C_MY_JOB:
        p.jobId=dv.getUint16(o,true); break;
      //   ACTOR_SPEED 12B = actorId i32 · speed i32(칸/초 — CREATE 의 speed 와 같은 단위) — 본인 + 주변
      case MSG.S2C_ACTOR_SPEED:
        p.actorId=dv.getInt32(o,true); p.speed=dv.getInt32(o+4,true); break;
      // ---- 파티 (USE_PARTY) ----
      //   PARTY_ASK 73B = requestId u32 · kind u8 · from PartyPerson(30) · about PartyPerson(30) · remainMs u32 — 받는 사람에게만
      case MSG.S2C_PARTY_ASK:
        p.requestId=dv.getUint32(o,true); p.kind=dv.getUint8(o+4); p.kindName=PARTY_ASK_KIND[p.kind] || ('?'+p.kind);
        p.from=readPartyPerson(dv, o+5); p.about=readPartyPerson(dv, o+35); p.remainMs=dv.getUint32(o+65,true); break;
      //   PARTY_ASK_END 9B = requestId u32 · reason u8 (PARTY_NOTICE — EXPIRED · CANCELLED). 창을 닫는다
      case MSG.S2C_PARTY_ASK_END:
        p.requestId=dv.getUint32(o,true); p.reason=dv.getUint8(o+4); p.reasonName=PARTY_NOTICE[p.reason] || ('?'+p.reason); break;
      //   PARTY_NOTICE 35B = code u8 (PARTY_NOTICE) · who PartyPerson(30) (관련 사람, 없으면 characterId "0") — 이름이 실려 화면 밖 사람도 부른다
      case MSG.S2C_PARTY_NOTICE:
        p.code=dv.getUint8(o); p.codeName=PARTY_NOTICE[p.code] || ('?'+p.code); p.who=readPartyPerson(dv, o+1); break;
      //   PARTY_INFO 가변 = partyId i32 · leaderCharacterId i64 · count u8 · 파티원 줄(45B) × count — count 0 = 파티 없음.
      //   count 는 header.size 와 상한으로 한 번 더 막는다(서버 이상 시 넘겨 읽지 않게 — S2C_INVENTORY 와 같은 꼴)
      case MSG.S2C_PARTY_INFO: {
        p.partyId=dv.getInt32(o,true); p.leaderId=dv.getBigInt64(o+4,true).toString();
        let count=dv.getUint8(o+12);
        const avail=Math.floor((size-17)/PARTY_MEMBER_BYTES); if(count>avail) count=avail; if(count>PARTY_MAX_MEMBERS) count=PARTY_MAX_MEMBERS;
        p.count=count; p.members=[];
        for(let i=0;i<count;i++) p.members.push(readPartyMember(dv, o+13+i*PARTY_MEMBER_BYTES));
        break;
      }
      //   PARTY_MEMBER 49B = 파티원 한 줄(45B) — 바뀐 사람만(0.5초마다 서버가 견준다)
      case MSG.S2C_PARTY_MEMBER:
        Object.assign(p, readPartyMember(dv, o)); break;
      // ---- 상점 · 돈 ----
      case MSG.S2C_SHOP_FAIL:
        p.reason=dv.getUint8(o); p.reasonName=SHOP_FAIL[p.reason] || ('?'+p.reason); break;
      case MSG.S2C_MONEY:   // int64 최종값 — 상한 1억이라 Number 로 옮겨도 정확하다
        p.money=Number(dv.getBigInt64(o,true)); break;
      // ---- 거래 (USE_TRADE) ----
      //   TRADE_ASK 42B = requestId u32 · from PartyPerson(30) · remainMs u32 — 받는 사람에게만
      case MSG.S2C_TRADE_ASK:
        p.requestId=dv.getUint32(o,true); p.from=readPartyPerson(dv, o+4); p.remainMs=dv.getUint32(o+34,true); break;
      //   TRADE_ASK_END 9B = requestId u32 · reason u8 (TRADE_END). 창을 닫는다
      case MSG.S2C_TRADE_ASK_END:
        p.requestId=dv.getUint32(o,true); p.reason=dv.getUint8(o+4); p.reasonName=TRADE_END[p.reason] || ('?'+p.reason); break;
      //   TRADE_STATE 458B = tradeId u32 · partner PartyPerson(30) · mine TradeSide(210) · theirs TradeSide(210) — 최종값
      case MSG.S2C_TRADE_STATE:
        p.tradeId=dv.getUint32(o,true); p.partner=readPartyPerson(dv, o+4);
        p.mine=readTradeSide(dv, o+34); p.theirs=readTradeSide(dv, o+34+TRADE_SIDE_BYTES); break;
      //   TRADE_END 9B = reason u8 (TRADE_END) · actorId i32 (끝낸 사람 · 없으면 0)
      case MSG.S2C_TRADE_END:
        p.reason=dv.getUint8(o); p.reasonName=TRADE_END[p.reason] || ('?'+p.reason); p.actorId=dv.getInt32(o+1,true); break;
      case MSG.S2C_TRADE_FAIL:
        p.reason=dv.getUint8(o); p.reasonName=TRADE_FAIL[p.reason] || ('?'+p.reason); break;
      // ---- 겉모습 (USE_EQUIP) ----
      //   ACTOR_LOOK 18B = actorId i32 · ActorLook(weaponItemId u16 · BodyLook 6B · jobId u16) — 칸이 늘면 readLook 한 곳
      case MSG.S2C_ACTOR_LOOK:
        p.actorId=dv.getInt32(o,true); p.look=readLook(dv, o+4); break;
      // ---- 이름 · 몸 겉모습 ----
      //   MY_NAME 16B = 이름 u16×6 · ACTOR_NAME 20B = actorId i32 · 이름 u16×6 · MY_LOOK 10B = BodyLook 6B
      case MSG.S2C_MY_NAME:
        p.name=readName(dv, o); break;
      case MSG.S2C_ACTOR_NAME:
        p.actorId=dv.getInt32(o,true); p.name=readName(dv, o+4); break;
      case MSG.S2C_MY_LOOK:
        p.body=readBody(dv, o); break;
      // ---- 우편 (USE_MAIL) ----
      //   MAIL_LIST 머리 8B = tab u8 · first u8 · more u8 · count u8 · MailLine 138B × count(가변 — 10줄까지)
      case MSG.S2C_MAIL_LIST: {
        p.tab=dv.getUint8(o); p.first=dv.getUint8(o+1)!==0; p.more=dv.getUint8(o+2)!==0;
        let n=dv.getUint8(o+3); if (n > Math.floor((size-8)/MAIL_LINE_BYTES)) n = Math.floor((size-8)/MAIL_LINE_BYTES);
        p.lines=[]; for(let i=0;i<n;i++) p.lines.push(readMailLine(dv, o+4+i*MAIL_LINE_BYTES));
        break;
      }
      //   MAIL_BODY 413B = tab u8 · mailId i64 · body u16×200
      case MSG.S2C_MAIL_BODY:
        p.tab=dv.getUint8(o); p.mailId=dv.getBigInt64(o+1,true).toString(); p.body=readCells(dv, o+9, MAIL_BODY_MAX); break;
      //   MAIL_RESULT 26B = action u8 (MAIL_ACTION) · result u8 (MAIL_RESULT) · mailId i64 · name u16×6(OTHER_CHARACTER 일 때 받는 중인 캐릭터)
      case MSG.S2C_MAIL_RESULT:
        p.action=dv.getUint8(o); p.actionName=MAIL_ACTION[p.action] || ('?'+p.action);
        p.result=dv.getUint8(o+1); p.resultName=MAIL_RESULT[p.result] || ('?'+p.result);
        p.mailId=dv.getBigInt64(o+2,true).toString(); p.name=readName(dv, o+10); break;
      //   MAIL_COUNT 8B = tab u8 · known u8 (MAIL_COUNT_KIND) · count u16
      case MSG.S2C_MAIL_COUNT:
        p.tab=dv.getUint8(o); p.known=dv.getUint8(o+1); p.knownName=MAIL_COUNT_KIND[p.known] || ('?'+p.known); p.count=dv.getUint16(o+2,true); break;
      // ---- 채널 ----
      //   CHANNEL_LIST 머리 14B = zoneServerId i32 · channelBlock i32 · count u16 · 줄 6B(visibleNo i32 · players u16)
      case MSG.S2C_CHANNEL_LIST: {
        p.zoneServerId=dv.getInt32(o,true); p.channelBlock=dv.getInt32(o+4,true);
        const n=dv.getUint16(o+8,true); p.channels=[];
        for(let i=0;i<n;i++){ const q=o+10+i*6; p.channels.push({ visibleNo:dv.getInt32(q,true), players:dv.getUint16(q+4,true) }); }
        break;
      }
      //   CHANNEL_MOVE 132B = wsAddr char[64] · enterCode 64바이트 — 입장 번호는 글자가 아니라 바이트 그대로 enterGame 에 넘긴다
      case MSG.S2C_CHANNEL_MOVE: {
        let addr=''; for(let i=0;i<64;i++){ const c=dv.getUint8(o+i); if(!c) break; addr+=String.fromCharCode(c); }
        p.wsAddr=addr; p.enterCode=new Uint8Array(dv.buffer.slice(dv.byteOffset+o+64, dv.byteOffset+o+128));
        break;
      }
      // ---- 퀘스트 (USE_QUEST) ----
      //   QUEST_STATE 15B = questId u16 · state u8 (QUEST_STATE) · progress u16 × 3 · doneCount u16 — 최종값(두 번 와도 같다)
      case MSG.S2C_QUEST_STATE:
        p.questId=dv.getUint16(o,true); p.state=dv.getUint8(o+2); p.stateName=QUEST_STATE[p.state] || ('?'+p.state);
        p.progress=[]; for(let i=0;i<QUEST_GOAL_SLOTS;i++) p.progress.push(dv.getUint16(o+3+i*2,true));
        p.doneCount=dv.getUint16(o+3+QUEST_GOAL_SLOTS*2,true); break;
      //   QUEST_FAIL 7B = questId u16(요청에 실려 온 번호) · reason u8 (QUEST_FAIL)
      case MSG.S2C_QUEST_FAIL:
        p.questId=dv.getUint16(o,true); p.reason=dv.getUint8(o+2); p.reasonName=QUEST_FAIL[p.reason] || ('?'+p.reason); break;
      // ---- 귓속말 ----
      //   WHISPER 217B = dir u8 (WHISPER_DIR) · name u16×6 → p.who(받음 = 보낸 사람 · 보냄 확인 = 받는 사람 · p.name 은 패킷 이름이라 안 덮는다) · message u16×100
      case MSG.S2C_WHISPER:
        p.dir=dv.getUint8(o); p.dirName=WHISPER_DIR[p.dir] || ('?'+p.dir); p.who=readName(dv, o+1); p.message=readCells(dv, o+13, WHISPER_MAX_LEN); break;
      //   WHISPER_FAIL 17B = reason u8 (WHISPER_FAIL) · toName u16×6(보내려던 이름)
      case MSG.S2C_WHISPER_FAIL:
        p.reason=dv.getUint8(o); p.reasonName=WHISPER_FAIL[p.reason] || ('?'+p.reason); p.toName=readName(dv, o+1); break;
      // ---- 아이템 버리기 ----
      //   ITEM_DISCARD_FAIL 7B = slot u16(요청에 실려 온 칸) · reason u8 (DISCARD_FAIL)
      case MSG.S2C_ITEM_DISCARD_FAIL:
        p.slot=dv.getUint16(o,true); p.reason=dv.getUint8(o+2); p.reasonName=DISCARD_FAIL[p.reason] || ('?'+p.reason); break;
      // ---- 창고 ----
      //   STORAGE_LIST 가변 = count u16 · 칸(slot u16 · itemId i32 · count i32 · enhance u8 = 11B) × count — 찬 칸만 실린다(빠진 창고 칸은 비었다)
      //   count 는 header.size 와 STORAGE_SLOTS 로 한 번 더 막는다(서버 이상 시 넘겨 읽지 않게 — S2C_INVENTORY 와 같은 꼴)
      case MSG.S2C_STORAGE_LIST: {
        let count = dv.getUint16(o, true);
        const avail = Math.min(STORAGE_SLOTS, Math.floor((size - 6) / 11)); if (count > avail) count = avail;
        p.count = count; p.entries = [];
        let e = o + 2;
        for (let i=0;i<count;i++){ p.entries.push({ slot:dv.getUint16(e,true), itemId:dv.getInt32(e+2,true), count:dv.getInt32(e+6,true), enhance:dv.getUint8(e+10) }); e += 11; }
        break;
      }
      //   STORAGE_FAIL 7B = slot u16(요청에 실려 온 칸 · 열기는 0) · reason u8 (STORAGE_FAIL)
      case MSG.S2C_UPDATE:
        p.kind=dv.getUint8(o); p.wave=Number(dv.getBigInt64(o+1,true));
        p.deadline=Number(dv.getBigInt64(o+9,true)); p.target=dv.getInt32(o+17,true); break;
      case MSG.S2C_STORAGE_FAIL:
        p.slot=dv.getUint16(o,true); p.reason=dv.getUint8(o+2); p.reasonName=STORAGE_FAIL[p.reason] || ('?'+p.reason); break;
      // ---- 장비 강화 (USE_ENHANCE) ----
      //   ITEM_ENHANCE_RESULT 8B = slot u16(요청의 칸 그대로) · result u8 (ENHANCE_RESULT) · level u8(처리 뒤 그 칸의 단계 · 가방 · 착용 칸이 아니거나 빈 칸이면 0)
      case MSG.S2C_ITEM_ENHANCE_RESULT:
        p.slot=dv.getUint16(o,true); p.result=dv.getUint8(o+2); p.level=dv.getUint8(o+3); p.resultName=ENHANCE_RESULT[p.result] || ('?'+p.result); break;
      // ---- 친구 목록 (USE_FRIEND) ----
      //   줄 21B = characterId i64(문자열로 — 53비트를 넘는다) · name u16×6 · online u8(1 = 접속 중이고 상대도 나를 추가함)
      //   FRIEND_LIST 가변 = status u8 (FRIEND_STATUS) · count u8 · 줄 × count — count 는 header.size 와 FRIEND_MAX 로 한 번 더 막는다
      case MSG.S2C_FRIEND_LIST: {
        p.status=dv.getUint8(o); p.statusName=FRIEND_STATUS[p.status] || ('?'+p.status);
        let count=dv.getUint8(o+1);
        const avail=Math.min(FRIEND_MAX, Math.floor((size-6)/FRIEND_ROW_BYTES)); if (count > avail) count = avail;
        p.rows=[]; for(let i=0;i<count;i++) p.rows.push(readFriendRow(dv, o+2+i*FRIEND_ROW_BYTES));
        break;
      }
      //   FRIEND_UPDATE 26B = change u8 (FRIEND_CHANGE) · 줄 21B
      case MSG.S2C_FRIEND_UPDATE:
        p.change=dv.getUint8(o); p.changeName=FRIEND_CHANGE[p.change] || ('?'+p.change); p.row=readFriendRow(dv, o+1); break;
      //   FRIEND_FAIL 17B = reason u8 (FRIEND_FAIL) · name u16×6(요청에 적힌 이름 그대로)
      case MSG.S2C_FRIEND_FAIL:
        p.reason=dv.getUint8(o); p.reasonName=FRIEND_FAIL[p.reason] || ('?'+p.reason); p.who=readName(dv, o+1); break;
      // ---- 1:1 결투 (USE_DUEL) ----
      //   DUEL_ASK 42B = requestId u32 · from PartyPerson(30) · remainMs u32 — 받는 사람에게만(TRADE_ASK 와 같은 읽기)
      case MSG.S2C_DUEL_ASK:
        p.requestId=dv.getUint32(o,true); p.from=readPartyPerson(dv, o+4); p.remainMs=dv.getUint32(o+34,true); break;
      //   DUEL_ASK_END 9B = requestId u32 · reason u8 (DUEL_END — EXPIRED · LEFT · DEAD). 창을 닫는다
      case MSG.S2C_DUEL_ASK_END:
        p.requestId=dv.getUint32(o,true); p.reason=dv.getUint8(o+4); p.reasonName=DUEL_END[p.reason] || ('?'+p.reason); break;
      //   DUEL_START 34B = opponent PartyPerson(30)
      case MSG.S2C_DUEL_START:
        p.opponent=readPartyPerson(dv, o); break;
      //   DUEL_END 9B = reason u8 (DUEL_END) · actorId i32 (거절한 · 진 · 떠난 · 쓰러진 사람 · 시간 지남은 0)
      case MSG.S2C_DUEL_END:
        p.reason=dv.getUint8(o); p.reasonName=DUEL_END[p.reason] || ('?'+p.reason); p.actorId=dv.getInt32(o+1,true); break;
      //   DUEL_FAIL 5B = reason u8 (DUEL_FAIL)
      case MSG.S2C_DUEL_FAIL:
        p.reason=dv.getUint8(o); p.reasonName=DUEL_FAIL[p.reason] || ('?'+p.reason); break;
      default: break; // ADMIN_* etc. — not needed for the view
    }
    return p;
  }

  // ---- stream reassembler: TCP is a byte stream; WS frames != packet boundaries ----
  function Reassembler(onPacket) {
    let buf = new Uint8Array(0);
    this.push = (chunk) => {
      const u8 = chunk instanceof Uint8Array ? chunk : new Uint8Array(chunk);
      const merged = new Uint8Array(buf.length + u8.length);
      merged.set(buf, 0); merged.set(u8, buf.length); buf = merged;
      let off = 0;
      const dv = new DataView(buf.buffer, buf.byteOffset, buf.byteLength);
      while (buf.length - off >= 4) {
        const size = dv.getUint16(off, true);
        if (size < 4 || size > 4096) { off = buf.length; break; } // corrupt -> drop
        if (buf.length - off < size) break;                       // wait for more
        try { onPacket(decodePacket(dv, off, size)); } catch (e) { /* skip bad packet */ }
        off += size;
      }
      buf = off > 0 ? buf.slice(off) : buf;
    };
  }

  // ---- encoders (C2S) ----
  function hdr(size, type){ const b=new ArrayBuffer(size); const d=new DataView(b); d.setUint16(0,size,true); d.setUint16(2,type,true); return {b,d}; }
  const enc = {
    heartbeat(){ return hdr(4, MSG.C2S_HEARTBEAT).b; },
    // C2S_ENTER_GAME: header(4) + int64 devCharacterId + char ticket[64] = 76B.
    //   devCharacterId 0 = "번호를 지정하지 않음" → 서버가 새 번호를 붙인다(새로고침마다 다른 캐릭터).
    // ticket = 캐릭터 서버가 준 입장 번호(64바이트) — 없으면 0 칸 그대로(개발용 입장. ArrayBuffer 가 0 으로 채워져 나온다)
    enterGame(devCharacterId, ticket){ const {b,d}=hdr(76,MSG.C2S_ENTER_GAME); d.setBigInt64(4, BigInt(devCharacterId||0), true); if(ticket) new Uint8Array(d.buffer, d.byteOffset+12, 64).set(ticket.subarray(0,64)); return b; },
    // C2S_CHANNEL_LIST_REQ: header(4) + mapId i32 = 8B
    updateReply(kind,wave){ const {b,d}=hdr(13,MSG.C2S_UPDATE_REPLY); d.setUint8(4,kind); d.setBigInt64(5,BigInt(wave),true); return b; },
    channelListReq(mapId){ const {b,d}=hdr(8,MSG.C2S_CHANNEL_LIST_REQ); d.setInt32(4, mapId, true); return b; },
    // C2S_CHANNEL_MOVE_REQ: header(4) + visibleNo i32 = 8B
    channelMoveReq(visibleNo){ const {b,d}=hdr(8,MSG.C2S_CHANNEL_MOVE_REQ); d.setInt32(4, visibleNo, true); return b; },
    // ---- 퀘스트 (USE_QUEST) ----
    // C2S_QUEST_ACCEPT · COMPLETE: header(4) + npcActorId i32 + questId u16 = 10B · npcActorId = 등장 엔트리의 playerId(NPC 표 번호 아님)
    questAccept(npcActorId, questId){ const {b,d}=hdr(10,MSG.C2S_QUEST_ACCEPT); d.setInt32(4, npcActorId, true); d.setUint16(8, questId, true); return b; },
    questComplete(npcActorId, questId){ const {b,d}=hdr(10,MSG.C2S_QUEST_COMPLETE); d.setInt32(4, npcActorId, true); d.setUint16(8, questId, true); return b; },
    // C2S_QUEST_ABANDON: header(4) + questId u16 = 6B — NPC 없이(퀘스트 창에서)
    questAbandon(questId){ const {b,d}=hdr(6,MSG.C2S_QUEST_ABANDON); d.setUint16(4, questId, true); return b; },
    // C2S_ZONE_CHANGE: header(4) + targetMapId i32 + targetChannelIndex i32 = 12B — 같은 존 서버 안의 채널로 옮길 때
    zoneChange(mapId, channelIndex){ const {b,d}=hdr(12,MSG.C2S_ZONE_CHANGE); d.setInt32(4, mapId, true); d.setInt32(8, channelIndex, true); return b; },
    // C2S_ATTACK: header(4) + targetId i32 = 8B — 방향은 서버가 들고 있다. 대상은 원거리 직업(살수)만 본다(0 = 안 고름 · 근접은 서버가 "앞 한 칸"으로 고른다)
    attack(targetId){ const {b,d}=hdr(8,MSG.C2S_ATTACK); d.setInt32(4, targetId|0, true); return b; },
    // 칸을 가리키는 요청 여덟(쓰기 · 끼우기 · 버리기 · 맡기기 · 찾기 · 팔기 · 거래 올리기 · 우편 첨부)의 itemId = 그 칸에 있다고 보는 아이템 번호.
    //   누른 순간 화면이 알던 번호를 싣는다 — 정리 등으로 그 칸이 바뀌었으면 서버가 ITEM_CHANGED 로 거절한다(우편만 BAG_CHANGED)
    // C2S_USE_ITEM: header(4) + slot u16 + itemId i32 = 10B
    useItem(slot, itemId){ const {b,d}=hdr(10,MSG.C2S_USE_ITEM); d.setUint16(4, slot, true); d.setInt32(6, itemId, true); return b; },
    // C2S_INVENTORY_SORT: 몸 없음 = 4B — 세 탭을 다 정리한다(합치기 · 순서는 서버가 정한다)
    inventorySort(){ const {b}=hdr(4,MSG.C2S_INVENTORY_SORT); return b; },
    // C2S_ITEM_ENHANCE 15B = header(4) · npcActorId i32 · slot u16(가방 칸 · 착용 칸 900) · itemId i32 · level u8(그 칸의 지금 단계라고 보는 값)
    //   level 이 서버의 칸 단계와 다르면 LEVEL_CHANGED(돈을 안 뗀다) — 두 번 눌러도 돈은 한 번
    itemEnhance(npcActorId, slot, itemId, level){ const {b,d}=hdr(15,MSG.C2S_ITEM_ENHANCE); d.setInt32(4, npcActorId, true); d.setUint16(8, slot, true); d.setInt32(10, itemId, true); d.setUint8(14, level & 0xFF); return b; },
    // C2S_PICKUP: 바디 없음 — 서버가 2칸 안에서 주울 수 있는 가장 가까운 것 하나를 고른다
    pickup(){ return hdr(4, MSG.C2S_PICKUP).b; },
    // C2S_EQUIP: header(4) + slot u16 + itemId i32 = 10B — 가방 칸(장비 탭)
    equip(slot, itemId){ const {b,d}=hdr(10,MSG.C2S_EQUIP); d.setUint16(4, slot, true); d.setInt32(6, itemId, true); return b; },
    // C2S_UNEQUIP: header(4) + slot u16 = 6B — 착용 칸(EQUIP_SLOT 900~904). 번호를 안 싣는다(칸 번호가 곧 부위 · 정리가 안 건드린다)
    unequip(slot){ const {b,d}=hdr(6,MSG.C2S_UNEQUIP); d.setUint16(4, slot, true); return b; },
    // C2S_USE_SKILL: header(4) + targetActorId i32 + skillId u16 = 10B — 대상 지정 기술만 고른 몬스터 번호, 나머지는 0(서버가 안 본다). 판정은 서버
    // C2S_CHOOSE_JOB: header(4) + jobId u16 = 6B — 답은 언제나 S2C_MY_JOB(거절이면 지금 값 그대로)
    chooseJob(jobId){ const {b,d}=hdr(6,MSG.C2S_CHOOSE_JOB); d.setUint16(4, jobId, true); return b; },
    useSkill(skillId, targetActorId=0){ const {b,d}=hdr(10,MSG.C2S_USE_SKILL); d.setInt32(4, targetActorId, true); d.setUint16(8, skillId, true); return b; },
    // C2S_PORTAL_USE: header(4) + portalId i32 = 8B — 어디로 가는지는 서버 포털 표가 정한다(클라는 번호만)
    updateRoom(portalId,deadline){ const {b,d}=hdr(16,MSG.C2S_UPDATE_ROOM); d.setInt32(4,portalId,true); d.setBigInt64(8,BigInt(deadline),true); return b; },
    portalUse(portalId){ const {b,d}=hdr(8,MSG.C2S_PORTAL_USE); d.setInt32(4, portalId, true); return b; },
    // ---- 파티 (USE_PARTY) ----
    // C2S_PARTY_REQUEST: header(4) + targetId i32 = 8B — 화면에서 누른 캐릭터. 무엇이 갈지는 서버가 가린다
    partyRequest(targetId){ const {b,d}=hdr(8,MSG.C2S_PARTY_REQUEST); d.setInt32(4, targetId, true); return b; },
    // C2S_SHOP_BUY: header(4) + npcActorId i32 + itemId i32 + count i32 = 16B · npcActorId = 등장 엔트리의 playerId(NPC 표 번호 아님)
    shopBuy(npcActorId, itemId, count){ const {b,d}=hdr(16,MSG.C2S_SHOP_BUY); d.setInt32(4, npcActorId, true); d.setInt32(8, itemId, true); d.setInt32(12, count, true); return b; },
    // C2S_SHOP_SELL: header(4) + npcActorId i32 + slot u16 + count i32 + itemId i32 = 18B (slot = 가방 칸 번호)
    // C2S_ITEM_DISCARD 14B = header(4) · slot u16 · count i32 · itemId i32
    itemDiscard(slot, count, itemId){ const {b,d}=hdr(14,MSG.C2S_ITEM_DISCARD); d.setUint16(4, slot, true); d.setInt32(6, count, true); d.setInt32(10, itemId, true); return b; },
    // ---- 창고 (USE_STORAGE) — npcActorId = 등장 엔트리의 playerId(NPC 표 번호 아님 · 상점과 같은 꼴) ----
    // C2S_STORAGE_OPEN 8B = header(4) · npcActorId i32
    storageOpen(npcActorId){ const {b,d}=hdr(8,MSG.C2S_STORAGE_OPEN); d.setInt32(4, npcActorId, true); return b; },
    // C2S_STORAGE_PUT 18B = header(4) · npcActorId i32 · slot u16(가방 칸) · count i32 · itemId i32
    storagePut(npcActorId, slot, count, itemId){ const {b,d}=hdr(18,MSG.C2S_STORAGE_PUT); d.setInt32(4, npcActorId, true); d.setUint16(8, slot, true); d.setInt32(10, count, true); d.setInt32(14, itemId, true); return b; },
    // C2S_STORAGE_TAKE 18B = header(4) · npcActorId i32 · slot u16(창고 칸 500~) · count i32 · itemId i32
    storageTake(npcActorId, slot, count, itemId){ const {b,d}=hdr(18,MSG.C2S_STORAGE_TAKE); d.setInt32(4, npcActorId, true); d.setUint16(8, slot, true); d.setInt32(10, count, true); d.setInt32(14, itemId, true); return b; },
    shopSell(npcActorId, slot, count, itemId){ const {b,d}=hdr(18,MSG.C2S_SHOP_SELL); d.setInt32(4, npcActorId, true); d.setUint16(8, slot, true); d.setInt32(10, count, true); d.setInt32(14, itemId, true); return b; },
    // C2S_PARTY_ANSWER: header(4) + requestId u32 + accept u8 = 9B
    partyAnswer(requestId, accept){ const {b,d}=hdr(9,MSG.C2S_PARTY_ANSWER); d.setUint32(4, requestId>>>0, true); d.setUint8(8, accept?1:0); return b; },
    // C2S_PARTY_LEAVE · DISBAND: 몸 없음 / KICK · LEADER: header(4) + targetCharacterId i64 = 12B (파티장만 — 다른 존 서버 파티원과 오프라인 파티원도 지정한다)
    partyLeave(){ return hdr(4, MSG.C2S_PARTY_LEAVE).b; },
    partyKick(characterId){ const {b,d}=hdr(12,MSG.C2S_PARTY_KICK); d.setBigInt64(4, BigInt(characterId), true); return b; },
    partyLeader(characterId){ const {b,d}=hdr(12,MSG.C2S_PARTY_LEADER); d.setBigInt64(4, BigInt(characterId), true); return b; },
    partyDisband(){ return hdr(4, MSG.C2S_PARTY_DISBAND).b; },
    // ---- 거래 (USE_TRADE) ----
    // C2S_TRADE_REQUEST: header(4) + targetId i32 = 8B · ANSWER: + requestId u32 + accept u8 = 9B
    tradeRequest(targetId){ const {b,d}=hdr(8,MSG.C2S_TRADE_REQUEST); d.setInt32(4, targetId, true); return b; },
    tradeAnswer(requestId, accept){ const {b,d}=hdr(9,MSG.C2S_TRADE_ANSWER); d.setUint32(4, requestId>>>0, true); d.setUint8(8, accept?1:0); return b; },
    // C2S_TRADE_OFFER: header(4) + slot u16 + count i32 + itemId i32 = 14B · MONEY: + amount i64 = 12B(더할 액수 — 증가분)
    tradeOffer(slot, count, itemId){ const {b,d}=hdr(14,MSG.C2S_TRADE_OFFER); d.setUint16(4, slot, true); d.setInt32(6, count, true); d.setInt32(10, itemId, true); return b; },
    tradeMoney(amount){ const {b,d}=hdr(12,MSG.C2S_TRADE_MONEY); d.setBigInt64(4, BigInt(Math.trunc(amount)), true); return b; },
    // C2S_TRADE_COMMIT(교환하기) · CANCEL: 몸 없음
    tradeCommit(){ return hdr(4, MSG.C2S_TRADE_COMMIT).b; },
    tradeCancel(){ return hdr(4, MSG.C2S_TRADE_CANCEL).b; },
    // ---- 우편 (USE_MAIL) ----
    // C2S_MAIL_LIST: header(4) + tab u8 = 5B · READ · DELETE: + tab u8 + mailId i64 = 13B · TAKE · ACCMAIL_TAKE: + mailId i64 = 12B
    mailList(tab){ const {b,d}=hdr(5,MSG.C2S_MAIL_LIST); d.setUint8(4, tab); return b; },
    mailRead(tab, mailId){ const {b,d}=hdr(13,MSG.C2S_MAIL_READ); d.setUint8(4, tab); d.setBigInt64(5, BigInt(mailId), true); return b; },
    mailTake(mailId){ const {b,d}=hdr(12,MSG.C2S_MAIL_TAKE); d.setBigInt64(4, BigInt(mailId), true); return b; },
    accMailTake(mailId){ const {b,d}=hdr(12,MSG.C2S_ACCMAIL_TAKE); d.setBigInt64(4, BigInt(mailId), true); return b; },
    mailDelete(tab, mailId){ const {b,d}=hdr(13,MSG.C2S_MAIL_DELETE); d.setUint8(4, tab); d.setBigInt64(5, BigInt(mailId), true); return b; },
    // C2S_MAIL_SEND 545B = header(4) · toName u16×6 · title u16×20 · body u16×200 · money i64 · itemCount u8 · 칸(slot u16 · count i32 · itemId i32) × 8
    //   items = [{slot, count, itemId}] — itemId 는 첨부할 때 그 칸에 있던 아이템. 8칸을 넘는 것은 자른다(서버도 BAD_SLOT 으로 본다)
    mailSend(toName, title, body, money, items){
      const {b,d}=hdr(545,MSG.C2S_MAIL_SEND);
      writeCells(d, 4, toName, NAME_CELLS); writeCells(d, 16, title, MAIL_TITLE_MAX); writeCells(d, 56, body, MAIL_BODY_MAX);
      d.setBigInt64(456, BigInt(Math.trunc(money||0)), true);
      const list = (items||[]).slice(0, MAIL_MAX_ITEMS);
      d.setUint8(464, list.length);
      list.forEach((it, i)=>{ d.setUint16(465+i*10, it.slot, true); d.setInt32(467+i*10, it.count, true); d.setInt32(471+i*10, it.itemId, true); });
      return b;
    },
    moveStart(dir,x,y){ const {b,d}=hdr(13,MSG.C2S_MOVE_START); d.setUint8(4,dir); d.setFloat32(5,x,true); d.setFloat32(9,y,true); return b; },
    moveStop(dir,x,y){ const {b,d}=hdr(13,MSG.C2S_MOVE_STOP); d.setUint8(4,dir); d.setFloat32(5,x,true); d.setFloat32(9,y,true); return b; },
    // C2S_WHISPER 216B = header(4) · toName u16×6 · message u16×100 — 넘치면 자른다
    whisper(toName, text){ const {b,d}=hdr(216,MSG.C2S_WHISPER); writeCells(d, 4, toName, NAME_CELLS); writeCells(d, 16, text, WHISPER_MAX_LEN); return b; },
    // ---- 친구 목록 (USE_FRIEND) ----
    // C2S_FRIEND_ADD · REMOVE 16B = header(4) · name u16×6 — 넘치면 자른다. 삭제는 목록에 적힌 이름 그대로 보낸다(서버가 글자 그대로 비교)
    friendAdd(name){ const {b,d}=hdr(16,MSG.C2S_FRIEND_ADD); writeCells(d, 4, name, NAME_CELLS); return b; },
    friendRemove(name){ const {b,d}=hdr(16,MSG.C2S_FRIEND_REMOVE); writeCells(d, 4, name, NAME_CELLS); return b; },
    // ---- 1:1 결투 (USE_DUEL) ----
    // C2S_DUEL_REQUEST: header(4) + targetId i32 = 8B · ANSWER: + requestId u32 + accept u8 = 9B
    duelRequest(targetId){ const {b,d}=hdr(8,MSG.C2S_DUEL_REQUEST); d.setInt32(4, targetId, true); return b; },
    duelAnswer(requestId, accept){ const {b,d}=hdr(9,MSG.C2S_DUEL_ANSWER); d.setUint32(4, requestId>>>0, true); d.setUint8(8, accept?1:0); return b; },
    // C2S_CHAT: header + wchar_t[] UTF-16LE, 널 종단 포함, (len+1)*2 바이트만 전송 (서버가 header.size로 역산)
    chat(str){
      const s = (str||'').slice(0,511);            // 버퍼 512(널포함) 안으로
      const size = 4 + (s.length+1)*2;
      const {b,d} = hdr(size, MSG.C2S_CHAT);
      let o=4; for(let i=0;i<s.length;i++){ d.setUint16(o, s.charCodeAt(i), true); o+=2; }
      d.setUint16(o, 0, true);                       // NUL terminator
      return b;
    }
  };

  const API = { MSG, NAME, DIR, MOVE, INV_TAB_RANGES, EQUIP_SLOT, EQUIP_PARTS, USE_FAIL, EQUIP_FAIL, SKILL_FAIL, SKILL_CANCEL, ZONE_FAIL, GROUND_APPEAR, GROUND_GONE, PICKUP_FAIL,
                PARTY_ASK_KIND, PARTY_NOTICE, PARTY_MAX_MEMBERS, DISPLAY_MONSTER, DISPLAY_NPC, CREATE_ENTRY_BYTES, SHOP_FAIL,
                TRADE_FAIL, TRADE_END, TRADE_MAX_ITEMS,
                MAIL_TAB, MAIL_ACTION, MAIL_RESULT, MAIL_COUNT_KIND, MAIL_MAX_ITEMS, MAIL_TITLE_MAX, MAIL_BODY_MAX, MAIL_LINE_READ, MAIL_LINE_CLAIMING,
                QUEST_STATE, QUEST_FAIL, QUEST_MAX_ACTIVE, QUEST_GOAL_SLOTS,
                WHISPER_MAX_LEN, WHISPER_DIR, WHISPER_FAIL,
                DISCARD_FAIL, ENHANCE_RESULT, ENHANCE_LEVEL_CAP,
                FRIEND_MAX, FRIEND_CHANGE, FRIEND_FAIL, FRIEND_STATUS,
                DUEL_FAIL, DUEL_END,
                STORAGE_FAIL, STORAGE_SLOT_FIRST, STORAGE_SLOTS,
                decodePacket, Reassembler, enc };
  if (typeof module !== 'undefined' && module.exports) module.exports = API;
  else global.Proto = API;
})(typeof window !== 'undefined' ? window : globalThis);
