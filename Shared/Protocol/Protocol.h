#pragma once

#include <cstdint>
#include <cstddef>   // offsetof — 가변 패킷의 머리 크기 단언(S2C_PARTY_INFO)
// 와이어 헤더는 서버 코어가 갖는다 — "패킷 앞 2바이트가 길이다"는 전송 계층이 정하는 규약이라
//   게임이 바뀌어도 안 바뀐다. 이 파일이 include 하므로 클라·게임 사용처는 수정 불필요.
#include "../../ServerCore/Network/NetHeader.h"   // MsgHeader · EchoMsgHeader
#include "../Identity/CharacterName.h"             // CHAR_NAME_MAX_LEN — 사람 이름 칸(PartyPerson · S2C_MY_NAME · S2C_ACTOR_NAME)

// 패킷 타입 (혼용 방지를 위해 L7 Msg로 표기)
enum class MsgType : uint16_t
{
	// C2S: Client to Server
	// S2C: Server to Client

    //--------------------------------------------------
    // 에코 (NetWorkLib_EchoTest 모드 전용)
    //--------------------------------------------------
    ECHO = 0,

    //--------------------------------------------------
    // 이동
    //--------------------------------------------------
    C2S_MOVE_START = 1000,  // 클라이언트 → 서버: 이동 시작
    C2S_MOVE_STOP,          // 클라이언트 → 서버: 이동 정지

    S2C_MOVE_START,         // 서버 → 클라이언트: 다른 플레이어 이동 시작
    S2C_MOVE_STOP,          // 서버 → 클라이언트: 다른 플레이어 이동 정지

    //--------------------------------------------------
    // 스폰 / 삭제
    //--------------------------------------------------
    S2C_CREATE_MY_PLAYER,   // 서버 → 클라이언트: 내 캐릭터 생성
    S2C_CREATE_OTHER_PLAYER,// 서버 → 클라이언트: 다른 캐릭터 생성 (시야 진입)
    S2C_DELETE_PLAYER,      // 서버 → 클라이언트: 캐릭터 삭제 (시야 이탈/퇴장)

    //--------------------------------------------------
    // 채팅
    //--------------------------------------------------
    C2S_CHAT,               // 클라이언트 → 서버: 채팅 메시지 전송
    S2C_CHAT,               // 서버 → 클라이언트: 채팅 메시지 브로드캐스트

    //--------------------------------------------------
    // 좌표 보정
    //--------------------------------------------------
    S2C_SYNC_POSITION,  // 서버 → 클라이언트: 좌표 강제 보정

    //--------------------------------------------------
    // 존 정보 / 존 이동
    //--------------------------------------------------
    S2C_ZONE_INFO,        // 서버 → 클라이언트: 존 메타 정보 (맵 크기 등)
    C2S_ZONE_CHANGE,      // 클라이언트 → 서버: 맵 이동 요청
    S2C_ZONE_CHANGE_OK,   // 서버 → 클라이언트: 이동 성공
    S2C_ZONE_CHANGE_FAIL, // 서버 → 클라이언트: 이동 실패

    //--------------------------------------------------
    // 하트비트
    //--------------------------------------------------
    C2S_HEARTBEAT,          // 클라이언트 → 서버: 연결 유지 하트비트

    //--------------------------------------------------
    // 운영자
    //--------------------------------------------------
    C2S_ADMIN_LOGIN,        // 번호 자리만 남았다 — 고정 열쇠를 없앴고 서버가 등록하지 않아 받으면 버린다(11-05). 운영자 켜기는 채팅 /gm(11-25 까지 /test)
    S2C_ADMIN_LOGIN_OK,     // 서버 → 클라이언트: 인증 성공
    S2C_ADMIN_LOGIN_FAIL,   // 서버 → 클라이언트: 인증 실패

    //--------------------------------------------------
    // 에러
    //--------------------------------------------------
    S2C_ERROR,

    //--------------------------------------------------
    // 섹터 묶음 업데이트 (USE_SECTOR_AGGREGATION)
    //--------------------------------------------------
    S2C_SECTOR_UPDATES,     // 서버 → 클라이언트: 한 섹터의 이번 틱 최종 위치/상태 묶음

    //--------------------------------------------------
    // 멤버십 인바운드 묶음 (USE_MEMBERSHIP_INBOUND_BUNDLE)
    //--------------------------------------------------
    S2C_CREATE_PLAYER_BATCH,// 서버 → 클라이언트: 시야 진입 상대 묶음 (mover 전용, CREATE N개→1패킷)
    S2C_DELETE_PLAYER_BATCH,// 서버 → 클라이언트: 시야 이탈 상대 묶음 (mover 전용, DELETE N개→1패킷)

    //--------------------------------------------------
    // 전투 (USE_COMBAT)
    //--------------------------------------------------
    C2S_ATTACK,             // 클라이언트 → 서버: 공격 (근접은 서버가 "앞 한 칸"으로 · 원거리 직업은 클라가 고른 대상)
    S2C_ATTACK,             // 서버 → 클라이언트: 공격 모션 (대상이 없는 헛스윙도 보낸다)
    S2C_DAMAGE,             // 서버 → 클라이언트: 피해 적용 결과
    S2C_DEATH,              // 서버 → 클라이언트: 죽음
    S2C_RESPAWN,            // 서버 → 클라이언트: 부활
    S2C_ACTOR_STATS,        // 서버 → 클라이언트: 스탯 통보 (체력이 바뀔 때 — 물약·레벨업. 등장 순간 체력은 CREATE 가 싣는다)

    //--------------------------------------------------
    // 입장 (USE_LOGIN)
    //--------------------------------------------------
    // ※ 새 타입은 반드시 맨 끝에 붙인다 — 중간에 넣으면 뒤의 값이 전부 한 칸씩 밀려
    //   콘솔·부하·웹·언리얼 네 클라가 조용히 엉뚱한 패킷을 읽는다.
    //   WebClient/proto.js 의 번호표도 같은 값으로 같이 고칠 것.
    C2S_ENTER_GAME,         // 클라이언트 → 서버: 입장 요청 (캐릭터 번호 + 입장권 자리)

    //--------------------------------------------------
    // 경험치·레벨 (USE_EXP)
    //--------------------------------------------------
    S2C_EXP,                // 서버 → 클라이언트: 레벨·경험치 통보 (본인 전용)

    //--------------------------------------------------
    // 인벤토리 (USE_INVENTORY)
    //--------------------------------------------------
    S2C_INVENTORY,          // 서버 → 클라이언트: 가방 전체 (입장 때 한 번 — 빈 칸은 안 싣는다)
    S2C_INVENTORY_SLOT,     // 서버 → 클라이언트: 가방 한 칸이 바뀜 (itemId 0 = 비었음)
    C2S_USE_ITEM,           // 클라이언트 → 서버: 이 칸의 아이템을 쓴다 (지금은 물약만)
    S2C_USE_ITEM_FAIL,      // 서버 → 클라이언트: 쓰기 거절 + 사유 (성공은 칸 갱신·체력 통보가 곧 결과다 — 마력 물약이면 체력 대신 마력 통보)

    //--------------------------------------------------
    // 땅의 아이템·줍기 (USE_DROP)
    //--------------------------------------------------
    S2C_GROUND_ITEM_CREATE, // 서버 → 클라이언트: 땅의 아이템이 보인다 (방금 떨어짐 · 시야에 들어옴)
    S2C_GROUND_ITEM_DELETE, // 서버 → 클라이언트: 땅의 아이템이 안 보인다 (주움 · 사라짐 · 시야 밖)
    C2S_PICKUP,             // 클라이언트 → 서버: 줍기 (몸 없음 — 서버가 2칸 안 가장 가까운 것을 고른다)
    S2C_PICKUP_FAIL,        // 서버 → 클라이언트: 줍기 거절 + 사유 (성공은 DELETE(PICKED, 나)·칸 갱신이 곧 결과다)

    //--------------------------------------------------
    // 스탯·장착 (USE_COMBAT · USE_EQUIP)
    //--------------------------------------------------
    S2C_MY_STATS,           // 서버 → 클라이언트: 내 최종 공격력·방어력 (본인 전용 — 입장·레벨업·끼우기·빼기 때)
    C2S_EQUIP,              // 클라이언트 → 서버: 이 가방 칸의 장비를 끼운다 (무기 칸에 있던 것은 그 칸으로 맞바꾼다)
    C2S_UNEQUIP,            // 클라이언트 → 서버: 이 착용 칸의 장비를 뺀다 (장비 탭의 첫 빈 칸으로)
    S2C_EQUIP_FAIL,         // 서버 → 클라이언트: 끼우기·빼기 거절 + 사유 (성공은 칸 갱신 둘과 S2C_MY_STATS 가 곧 결과다)

    //--------------------------------------------------
    // 스킬 (USE_SKILL)
    //--------------------------------------------------
    C2S_USE_SKILL,          // 클라이언트 → 서버: 이 스킬을 쓴다 (방향은 지금 바라보는 쪽 · 대상 지정 기술만 고른 대상 번호를 싣는다 — 판정은 서버)
    S2C_SKILL_CAST,         // 서버 → 클라이언트: 시전 방송 (시전자 주변, 본인 포함 — 남의 화면에 시전 모양이 그려진다)
    S2C_SKILL_FAIL,         // 서버 → 클라이언트: 스킬 거절 + 사유 (본인 — 거절이면 체력·마력·쿨타임이 그대로다)
    S2C_ACTOR_MP,           // 서버 → 클라이언트: 마력 통보 (본인에게만 — 마력은 스킬 토글 소유)

    //--------------------------------------------------
    // 지속 효과 (USE_COMBAT — 효과 칸은 전투 토글 소유. 거는 쪽은 지금 스킬뿐이고 아이템도 걸 수 있는 틀이다)
    //--------------------------------------------------
    S2C_ACTOR_BUFF,         // 서버 → 클라이언트: 효과 통보 (본인에게만 — 걸림·되감김·만료·죽음·존 이동. remainMs 0 = 풀림)

    //--------------------------------------------------
    // 포털 (토글 없음 — 맵 표처럼 세계 데이터다. 성공은 존 이동과 같은 와이어, 실패는 S2C_ZONE_CHANGE_FAIL 사유 4·5)
    //--------------------------------------------------
    C2S_PORTAL_USE,         // 클라이언트 → 서버: 이 포털로 들어간다 (포털 위에서 상호작용 키 — 같은 맵·반경 안인지는 서버가 본다)

    //--------------------------------------------------
    // 스킬 쿨타임 상태 (USE_SKILL — 쿨타임 칸은 스킬 토글 소유. 저장값을 되살린 입장·존 이동 때)
    //--------------------------------------------------
    S2C_SKILL_COOLDOWN_REMAIN,  // 서버 → 클라이언트: 아직 돌고 있는 쿨타임의 남은 시간 (본인에게만 — 칸마다 한 장, 없으면 0장)

    //--------------------------------------------------
    // 이동 속도 (토글 없음 — 등장 순간의 속도는 CREATE 가 싣는다. 바꾸는 길은 운영자 /gm · 속도 버프)
    //--------------------------------------------------
    S2C_ACTOR_SPEED,            // 서버 → 클라이언트: 속도 통보 (본인 + 주변 — 남의 화면도 그 속도로 앞질러 그린다)

    //--------------------------------------------------
    // 파티 (USE_PARTY — 최대 8명. 고르기는 화면에서 캐릭터를 눌러서 — 캐릭터에 이름이 없다)
    //--------------------------------------------------
    C2S_PARTY_REQUEST,          // 클라이언트 → 서버: 이 사람과 파티 (초대·가입 신청·추천 중 무엇이 갈지는 서버가 두 사람의 처지로 가린다)
    C2S_PARTY_ANSWER,           // 클라이언트 → 서버: 받은 요청(S2C_PARTY_ASK)에 수락·거절
    C2S_PARTY_LEAVE,            // 클라이언트 → 서버: 파티에서 나간다
    C2S_PARTY_KICK,             // 클라이언트 → 서버: 이 파티원을 내보낸다 (파티장만)
    C2S_PARTY_LEADER,           // 클라이언트 → 서버: 이 파티원에게 파티장을 넘긴다 (파티장만)
    C2S_PARTY_DISBAND,          // 클라이언트 → 서버: 파티를 해산한다 (파티장만)
    S2C_PARTY_ASK,              // 서버 → 클라이언트: 답할 요청이 왔다 (받는 사람 — 수락·거절 창)
    S2C_PARTY_ASK_END,          // 서버 → 클라이언트: 그 요청이 무효가 됐다 (받는 사람 — 창을 닫는다)
    S2C_PARTY_NOTICE,           // 서버 → 클라이언트: 보냄·거절 사유·결과 알림 한 줄 (본인)
    S2C_PARTY_INFO,             // 서버 → 클라이언트: 파티 전체 (가입·탈퇴·넘기기·해산 때 파티원 전원 — 빠진 사람에겐 인원 0)
    S2C_PARTY_MEMBER,           // 서버 → 클라이언트: 파티원 한 명의 체력·레벨·맵이 바뀜 (파티원 전원)

    //--------------------------------------------------
    // 상점 (USE_SHOP — 사고팔기 · 말 걸기·메뉴는 웹 혼자라 서버 왕복이 없다) · 돈 (USE_INVENTORY — 돈은 가방의 일부)
    //--------------------------------------------------
    C2S_SHOP_BUY,               // 클라이언트 → 서버: 이 NPC 의 상점에서 이 물건을 몇 개 산다
    C2S_SHOP_SELL,              // 클라이언트 → 서버: 이 NPC 의 상점에 이 가방 칸의 물건을 몇 개 판다
    S2C_SHOP_FAIL,              // 서버 → 클라이언트: 사고팔기 거절 + 사유 (본인 — 성공은 칸 갱신과 S2C_MONEY 가 곧 결과다)
    S2C_MONEY,                  // 서버 → 클라이언트: 가진 돈(최종값 · 본인) — 입장 때 가방 전체 바로 뒤 한 장 · 돈이 바뀔 때마다

    //--------------------------------------------------
    // 거래 (USE_TRADE — 가까이 선 두 사람이 가방 칸·돈을 맞바꾼다 · trade-plan.md)
    //--------------------------------------------------
    C2S_TRADE_REQUEST,          // 클라이언트 → 서버: 이 사람과 거래하자 (화면에서 누른 캐릭터)
    C2S_TRADE_ANSWER,           // 클라이언트 → 서버: 받은 신청(S2C_TRADE_ASK)에 수락·거절
    C2S_TRADE_OFFER,            // 클라이언트 → 서버: 이 가방 칸의 물건을 몇 개 거래창에 올린다 (빼기·줄이기는 없다)
    C2S_TRADE_MONEY,            // 클라이언트 → 서버: 거래창의 돈에 이만큼 더한다 (늘리기만)
    C2S_TRADE_COMMIT,           // 클라이언트 → 서버: 「교환하기」 — 내 쪽을 닫는다(더 못 올림). 둘 다 닫히면 서버가 맞바꾼다
    C2S_TRADE_CANCEL,           // 클라이언트 → 서버: 거래창(또는 내가 보낸 신청)을 그만둔다
    S2C_TRADE_ASK,              // 서버 → 클라이언트: 거래 신청이 왔다 (받는 사람 — 수락·거절 창)
    S2C_TRADE_ASK_END,          // 서버 → 클라이언트: 그 신청이 무효가 됐다 (받는 사람 — 창을 닫는다)
    S2C_TRADE_STATE,            // 서버 → 클라이언트: 거래창 전체(최종값) — 열릴 때 · 바뀔 때마다 두 사람에게
    S2C_TRADE_END,              // 서버 → 클라이언트: 신청·거래가 끝났다 + 사유 (성사 포함)
    S2C_TRADE_FAIL,             // 서버 → 클라이언트: 요청 거절 + 사유 (본인 — 아무것도 안 바뀌었다)

    //--------------------------------------------------
    // 겉모습 (USE_EQUIP — 남의 화면에 그릴 것: 지금은 끼운 무기 · attack-motion-plan.md 3판)
    //--------------------------------------------------
    S2C_ACTOR_LOOK,             // 서버 → 클라이언트: 이 캐릭터의 겉모습 전체 — 남이 화면에 나타날 때 CREATE 바로 뒤(겉모습이 있을 때만) · 끼우기·빼기 뒤 주변

    //--------------------------------------------------
    // 직업 (토글 없음 — 처음 입장 때 한 번 고른다. 0 = 아직 안 고름)
    //--------------------------------------------------
    C2S_CHOOSE_JOB,             // 클라이언트 → 서버: 이 직업으로 정한다 (한 번뿐)
    S2C_MY_JOB,                 // 서버 → 클라이언트: 내 직업 (본인에게만 — 입장 때 · 고르기 답)

    //--------------------------------------------------
    // 기술 효과 대상 (USE_SKILL — 피해가 없는 기술은 DAMAGE 가 안 와서 누가 받았는지 따로 알린다)
    //--------------------------------------------------
    S2C_SKILL_EFFECT,           // 서버 → 클라이언트: 이 기술의 효과가 이 대상에게 났다 (대상 주변 — 회복 · 남에게 건 버프)

    //--------------------------------------------------
    // 이름 · 몸 겉모습 (토글 없음 — 정식 입장으로 들어온 캐릭터만 값이 있다)
    //--------------------------------------------------
    S2C_MY_NAME,                // 서버 → 클라이언트: 내 캐릭터 이름 (본인에게만 — 처음 입장 때 한 번)
    S2C_ACTOR_NAME,             // 서버 → 클라이언트: 남의 이름 (남이 화면에 나타날 때 겉모습 바로 뒤 — 이름이 있는 사람만)
    S2C_MY_LOOK,                // 서버 → 클라이언트: 내 몸 겉모습 (본인에게만 — 처음 입장 때 한 번)

    //--------------------------------------------------
    // 우편 (USE_MAIL — 캐릭터 우편은 플레이어끼리 · 계정 우편은 운영자가 계정에 준다 · mail-plan.md)
    //--------------------------------------------------
    C2S_MAIL_LIST = 1083,       // 클라이언트 → 서버: 이 탭의 목록을 달라 (MailTab)
    C2S_MAIL_READ,              // 클라이언트 → 서버: 이 우편의 본문을 달라
    C2S_MAIL_SEND,              // 클라이언트 → 서버: 캐릭터 우편을 보낸다 (받는 이름 · 제목 · 본문 · 돈 · 가방 칸)
    C2S_MAIL_TAKE,              // 클라이언트 → 서버: 이 캐릭터 우편의 첨부를 받는다 (한 통 통째로)
    C2S_ACCMAIL_TAKE,           // 클라이언트 → 서버: 이 계정 우편의 첨부를 지금 캐릭터로 받는다
    C2S_MAIL_DELETE,            // 클라이언트 → 서버: 이 우편을 지운다 (첨부가 없는 우편만)
    S2C_MAIL_LIST,              // 서버 → 클라이언트: 목록 한 장 (MAIL_LIST_PAGE 줄까지 · 가변 길이)
    S2C_MAIL_BODY,              // 서버 → 클라이언트: 본문 한 통
    S2C_MAIL_RESULT,            // 서버 → 클라이언트: 동작 결과 + 사유 (본인)
    S2C_MAIL_COUNT,             // 서버 → 클라이언트: 탭의 붉은 수 (입장 때 탭마다 한 장)

    //--------------------------------------------------
    // 채널 목록 · 다른 존 서버로 채널 바꾸기 — 1083~1092 는 우편 몫이라 번호를 못박는다
    //--------------------------------------------------
    C2S_CHANNEL_LIST_REQ = 1093, // 클라이언트 → 서버: 이 맵의 채널 목록을 달라
    S2C_CHANNEL_LIST,            // 서버 → 클라이언트: 채널 목록(모든 존 서버)
    C2S_CHANNEL_MOVE_REQ,        // 클라이언트 → 서버: 다른 존 서버의 채널로 바꾸기
    S2C_CHANNEL_MOVE,            // 서버 → 클라이언트: 이 주소로 입장 번호를 들고 다시 접속하라

    //--------------------------------------------------
    // 퀘스트 (USE_QUEST — baram-quest-plan.md 4절) — 말 걸기 · 대사는 웹 혼자(대사 표를 같은 파일로 읽는다). 받기 · 완료 · 포기만 서버가 본다
    //--------------------------------------------------
    C2S_QUEST_ACCEPT,            // 클라이언트 → 서버: 이 NPC 에게서 이 퀘스트를 받는다
    C2S_QUEST_COMPLETE,          // 클라이언트 → 서버: 이 NPC 에게 이 퀘스트를 끝낸다(모은 물건을 내고 보상을 받는다)
    C2S_QUEST_ABANDON,           // 클라이언트 → 서버: 진행 중인 이 퀘스트를 그만둔다(센 수는 버린다)
    S2C_QUEST_STATE,             // 서버 → 클라이언트: 이 퀘스트의 내 진행(최종값) — 입장 때 줄마다 · 받기 · 세기 · 완료 · 포기 뒤 (본인)
    S2C_QUEST_FAIL,              // 서버 → 클라이언트: 받기 · 완료 · 포기 거절 + 사유 (본인 — 아무것도 안 바뀌었다)

    //--------------------------------------------------
    // 스킬 시전 시간 (USE_SKILL · 12-09 skill-cast-time-plan.md) — 스킬 무리(1042~1044) 옆이 비어 있지 않아 퀘스트 뒤(1102)에 붙인다(번호를 안 민다)
    //--------------------------------------------------
    S2C_SKILL_CANCEL,            // 서버 → 클라이언트: 외우던 주문이 끊겼다 (시전자 주변, 본인 포함 — 비용은 안 뗐다)

    //--------------------------------------------------
    // 귓속말 — 이름으로 한 사람에게만. 받는 사람이 다른 존 서버여도 월드 서버가 이름 장부로 찾아 넘긴다
    //   1103~1109 는 비워 둔다(1102 는 스킬 시전 시간 · 다른 작업이 뒤에 잇는 자리) — 번호를 못박는다
    //--------------------------------------------------
    C2S_WHISPER = 1110,          // 클라이언트 → 서버: 이 이름에게 이 말을
    S2C_WHISPER,                 // 서버 → 클라이언트: 귓속말 한 줄 — 받음(보낸 사람 이름) 또는 보냄 확인(받는 사람 이름)
    S2C_WHISPER_FAIL,            // 서버 → 클라이언트: 못 보냄 + 사유 (아무에게도 안 갔다)

    //--------------------------------------------------
    // 아이템 버리기 (USE_DROP) — 가방 칸에서 내 발밑 땅으로(주인 없음 — 누구나 바로 줍는다)
    //   1113~1119 는 비워 둔다(다른 작업이 귓속말 뒤에 잇는 자리) — 번호를 못박는다
    //--------------------------------------------------
    C2S_ITEM_DISCARD = 1120,     // 클라이언트 → 서버: 이 가방 칸에서 몇 개를 내 발밑에 버린다
    S2C_ITEM_DISCARD_FAIL,       // 서버 → 클라이언트: 버리기 거절 + 사유 (아무것도 안 바뀌었다 — 성공은 칸 패킷 + 땅 CREATE(DROP) 가 결과)

    //--------------------------------------------------
    // 창고 (USE_STORAGE) — 창고 NPC 앞에서 가방 ↔ 창고(캐릭터마다 STORAGE_SLOTS 칸) 옮기기
    //   1122~1129 는 비워 둔다(다른 작업이 버리기 뒤에 잇는 자리) — 번호를 못박는다
    //--------------------------------------------------
    C2S_STORAGE_OPEN = 1130,     // 클라이언트 → 서버: 이 NPC(액터 번호)의 창고를 연다 — 답은 목록 한 장 또는 거절
    S2C_STORAGE_LIST,            // 서버 → 클라이언트: 내 창고 전체(찬 칸만) — 열기의 답
    C2S_STORAGE_PUT,             // 클라이언트 → 서버: 이 가방 칸에서 몇 개를 창고에 맡긴다
    C2S_STORAGE_TAKE,            // 클라이언트 → 서버: 이 창고 칸에서 몇 개를 가방으로 찾는다
    S2C_STORAGE_FAIL,            // 서버 → 클라이언트: 열기 · 맡기기 · 찾기 거절 + 사유 (아무것도 안 바뀌었다 — 성공은 바뀐 두 칸의 칸 패킷이 결과)

    //--------------------------------------------------
    // 가방 정리 (USE_INVENTORY) — 탭마다 같은 아이템을 합치고 아이템 번호 순서로 앞 칸부터 채운다
    //   1135~1139 는 비워 둔다(다른 작업이 창고 뒤에 잇는 자리) — 번호를 못박는다
    //   1141~1149 는 비워 둔다(다른 작업이 정리 뒤에 잇는 자리) — 번호를 못박는다
    //--------------------------------------------------
    C2S_INVENTORY_SORT = 1140,   // 클라이언트 → 서버: 가방을 정리한다 (몸 없음 — 답은 바뀐 칸마다 S2C_INVENTORY_SLOT. 거절이 없고, 바뀐 칸이 없으면 답도 없다)

    //--------------------------------------------------
    // 장비 강화 (USE_ENHANCE) — 대장장이 앞에서 돈을 내고 장비 한 칸을 +1(확률)
    //--------------------------------------------------
    C2S_ITEM_ENHANCE = 1150,     // 클라이언트 → 서버: 이 NPC 앞에서 이 칸의 장비를 +1 강화한다
    S2C_ITEM_ENHANCE_RESULT,     // 1151 — 서버 → 클라이언트: 강화 요청 하나에 반드시 한 장(성공 · 실패 · 거절)

    //--------------------------------------------------
    // 친구 목록 (USE_FRIEND) — 이름으로 추가 · 삭제 · 접속 여부 · 들어옴 · 나감 알림. 접속 여부는 상대도 나를 추가했을 때만 보인다
    //   1152~1159 는 비워 둔다(다른 작업이 강화 뒤에 잇는 자리) — 번호를 못박는다(12-16 친구 목록 설계 · 1150 무리는 장비 강화가 먼저 썼다)
    //--------------------------------------------------
    C2S_FRIEND_ADD = 1160,       // 클라이언트 → 서버: 이 이름을 내 친구 목록에 더한다 (답은 S2C_FRIEND_UPDATE(ADDED) 또는 S2C_FRIEND_FAIL)
    C2S_FRIEND_REMOVE,           // 1161 — 클라이언트 → 서버: 내 목록의 이 이름(목록에 적힌 그대로)을 뺀다 (답은 S2C_FRIEND_UPDATE(REMOVED) 또는 S2C_FRIEND_FAIL)
    S2C_FRIEND_LIST,             // 1162 — 서버 → 클라이언트: 내 친구 목록 전체 + 접속 여부를 아는지(입장 · 월드 답 · 월드 끊김)
    S2C_FRIEND_UPDATE,           // 1163 — 서버 → 클라이언트: 목록 한 줄의 바뀜(내 요청의 답 · 들어옴 · 나감 알림 · 알림 없는 갱신)
    S2C_FRIEND_FAIL,             // 1164 — 서버 → 클라이언트: 추가 · 삭제 거절 + 사유 (아무것도 안 바뀌었다)

    //--------------------------------------------------
    // 1:1 결투 (USE_DUEL) — 신청 · 수락하면 두 사람 사이 평타의 막타가 체력 1 에서 멈추고 결투가 끝난다(진 쪽은 죽음 처리를 안 탄다).
    //   맵 · 채널 이동 · 끊김 · 쓰러짐으로도 끝난다. 다른 사람 · 몬스터와의 전투 규칙은 그대로
    //   1165~1169 는 비워 둔다(다른 작업이 친구 목록 뒤에 잇는 자리) — 번호를 못박는다
    //   (12-16 결투 설계 · 돌려보냄 메모 — 1150 무리는 장비 강화, 1160 무리는 친구 목록이 먼저 썼다. 설계의 차례 그대로 +20)
    //--------------------------------------------------
    C2S_DUEL_REQUEST = 1170,     // 클라이언트 → 서버: 이 사람(액터 번호)에게 결투를 신청한다 (답은 받는 사람에게 S2C_DUEL_ASK 또는 나에게 S2C_DUEL_FAIL)
    C2S_DUEL_ANSWER,             // 1171 — 클라이언트 → 서버: 받은 결투 신청에 답한다(수락 1 · 거절 0)
    S2C_DUEL_ASK,                // 1172 — 서버 → 받는 사람: 결투 신청이 왔다(신청 번호 · 신청한 사람 · 남은 ms)
    S2C_DUEL_ASK_END,            // 1173 — 서버 → 받는 사람: 그 신청이 무효가 됐다(EXPIRED · LEFT · DEAD — 창을 닫는다)
    S2C_DUEL_START,              // 1174 — 서버 → 두 사람: 결투가 열렸다(상대)
    S2C_DUEL_END,                // 1175 — 서버 → 결투 단계면 두 사람 · 신청 단계면 신청한 사람: 끝남 + 사유 + 그 사람
    S2C_DUEL_FAIL,               // 1176 — 서버 → 본인: 신청 · 답 거절 + 사유 (아무것도 안 바뀌었다)

    // 존 서버 교체 — 공지와 응답, 유예 중 던전 입장 확인 (UpdateWire.h · proto.js)
    S2C_UPDATE = 1180,
    C2S_UPDATE_REPLY,
    C2S_UPDATE_ROOM
};

// 패킷 헤더(MsgHeader · EchoMsgHeader)는 NetHeader.h 로 분리했다 — 전송 계층이
//   게임 패킷 정의를 보지 않게 하려는 것. 이 파일이 NetHeader.h 를 include하므로 사용처는 그대로다.
#pragma pack(push, 1)

// NetWorkLib_EchoTest: MsgHeader(4byte) + uint64_t 에코 값
constexpr uint16_t ECHO_BODY_SIZE  = static_cast<uint16_t>(sizeof(uint64_t));
constexpr uint16_t ECHO_TOTAL_SIZE = static_cast<uint16_t>(sizeof(MsgHeader) + sizeof(uint64_t));

//==================================================
// 이동
//==================================================

// C2S: 이동 시작 (방향키 누름)
struct MSG_C2S_MOVE_START
{
    MsgHeader header;
    uint8_t direction;    // Direction enum
    float x;              // 클라이언트 예측 좌표 (서버 허용 범위 내 수용)
    float y;
};

// C2S: 이동 정지 (방향키 뗌)
struct MSG_C2S_MOVE_STOP
{
    MsgHeader header;
    uint8_t direction;    // 마지막 방향 (캐릭터가 바라보는 방향)
    float x;              // 정지 시점 좌표
    float y;
};

// S2C: 다른 플레이어 이동 시작
struct MSG_S2C_MOVE_START
{
    static constexpr MsgType TYPE = MsgType::S2C_MOVE_START;
    MsgHeader header;
    int32_t playerId;     // 이동하는 플레이어
    uint8_t direction;
    float x;              // 이동 시작 시점 좌표
    float y;

    MSG_S2C_MOVE_START() : header{ sizeof(*this), TYPE }, playerId(0), direction(0), x(0), y(0) {}
};

// S2C: 다른 플레이어 이동 정지
struct MSG_S2C_MOVE_STOP
{
    static constexpr MsgType TYPE = MsgType::S2C_MOVE_STOP;
    MsgHeader header;
    int32_t playerId;
    uint8_t direction;
    float x;              // 정지 좌표
    float y;

    MSG_S2C_MOVE_STOP() : header{ sizeof(*this), TYPE }, playerId(0), direction(0), x(0), y(0) {}
};

//==================================================
// 스폰 / 삭제
//==================================================

// 표시 문자(displayChar)의 예약 값 — 사람이 아닌 것의 「부류」. 어느 몬스터·NPC 인지는 등장 엔트리의 defId(아래 CreatePlayerEntry)다.
//   플레이어는 서버가 'A'~'Z','a'~'z','0'~'9' 62 종만 부여하므로(CalcDisplayChar) 0x20 미만이 통째로 비어 있다.
//   클라는 0x20 미만이면 사람으로 안 그리고(사람 글자·파티 고르기에서 빠짐), 부류 값으로 몬스터·NPC 를 가른 뒤 defId 로 표 줄을 찾는다.
//   ★ 예전엔 이 한 바이트에 몬스터 종류(0x01~0x0F)를 실었다 — 종류가 15 를 못 넘고, NPC 의 이름·생김새·메뉴처럼 실을 자리가 없는
//     정보가 생겨 defId 를 따로 둔다(NPC·상점 플랜 4판).
constexpr uint8_t DISPLAY_MONSTER = 0x01;   // 몬스터 — defId = 몬스터 표(MonsterTable.csv) monsterId
constexpr uint8_t DISPLAY_NPC     = 0x02;   // NPC — defId = NPC 표(NpcTable.csv) npcId

// 등장할 때 같이 알아야 하는 상태 — CREATE 셋(MY·OTHER·묶음 엔트리)이 같은 구조체로 싣는다(MY 는 맨 끝 · 엔트리는 defId 바로 앞).
//   캐릭터가 화면에 생기는 순간 체력까지 완성된다. 예전엔 CREATE 뒤에 S2C_ACTOR_STATS 를 따로 붙였는데,
//   그 줄을 송신 경로마다 기억해야 해서 한 경로에서 빠뜨린 적이 있다(남의 체력 막대만 안 뜸).
//   ★ 넣는 기준 = "남의 화면에 그려지는가". 본인만 보는 수치(MP·공격력 등)는 여기 말고 본인 전용 패킷으로
//     (S2C_EXP 와 같은 꼴) — 여기 넣으면 시야에 들어오는 모든 캐릭터·몬스터가 그 값을 실어 나른다.
//   전투가 꺼진 빌드(USE_COMBAT=0)는 둘 다 0 — 클라는 maxHp <= 0 이면 막대를 안 그린다.
struct ActorSnapshot
{
    int32_t hp;       // 현재 체력
    int32_t maxHp;    // 최대 체력
};
static_assert(sizeof(ActorSnapshot) == 8,
    "ActorSnapshot 을 늘렸으면 같이 고칠 것: PacketBuild.h WriteSnapshot · WebClient/proto.js readSnap · "
    "아래 CREATE 크기 단언 셋 · 묶음 상한 CREATE_PLAYER_BATCH_MAX_ENTRIES");

// S2C: 내 캐릭터 생성 (접속 직후)
struct MSG_S2C_CREATE_MY_PLAYER
{
    static constexpr MsgType TYPE = MsgType::S2C_CREATE_MY_PLAYER;
    MsgHeader header;
    int32_t playerId;
    uint8_t direction;
    uint8_t displayChar;  // 서버 권위 표시 문자 (ASCII: A-Z, a-z, 0-9)
    uint8_t colorIndex;   // 서버 권위 색상 인덱스 (0-6)
    float x;
    float y;
    int32_t speed;
    ActorSnapshot snap;   // 등장 상태(체력) — 맨 끝

    MSG_S2C_CREATE_MY_PLAYER() : header{ sizeof(*this), TYPE }, playerId(0), direction(0), displayChar('A'), colorIndex(0), x(0), y(0), speed(0), snap{} {}
};

// 스폰 사유 (S2C_CREATE_OTHER_PLAYER 전용)
enum class SpawnReason : uint8_t
{
    NORMAL = 0,         // 걸어서 시야 진입
    ZONE_TRANSFER = 1,  // 존/채널 이동으로 등장
    CONNECT = 2,        // 최초 접속으로 등장
    SPAWN = 3           // 월드에 새로 생김
};

// 다른 캐릭터 한 명분 (31B, pack(1)) — CREATE_OTHER 의 몸통이자 묶음(S2C_CREATE_PLAYER_BATCH)의 엔트리.
//   두 패킷이 이 구조체 하나를 같이 쓴다 — 칸을 늘리면 여기 한 곳 · 서버 WriteCreateEntry(PacketBuild.h) · 콘솔 클라 PushCreateOther ·
//   proto.js readCreateEntry. 예전엔 CREATE_OTHER 와 묶음 엔트리가 같은 칸을 따로 적고 「바디와 동일」 주석으로 맞췄다.
struct CreatePlayerEntry
{
    int32_t playerId;
    uint8_t direction;    // Direction enum
    uint8_t moveState;    // MoveState enum (진입 시 이동 중일 수 있음)
    uint8_t displayChar;  // 서버 권위 표시 문자 (ASCII: A-Z, a-z, 0-9) · 0x20 미만 = 부류(DISPLAY_MONSTER · DISPLAY_NPC)
    uint8_t colorIndex;   // 서버 권위 색상 인덱스 (0-6)
    uint8_t spawnReason;  // SpawnReason enum (등장 사유)
    float   x;
    float   y;
    int32_t speed;
    ActorSnapshot snap;   // 등장 상태(체력)
    uint16_t defId;       // 정의 번호 — 몬스터 = monsterId · NPC = npcId · 사람 = 0 (부류는 displayChar). 맨 끝(10-21 덧붙임)
};
static_assert(sizeof(CreatePlayerEntry) == 31, "한 명분은 31B (proto.js 의 CREATE_ENTRY_BYTES 와 맞출 것)");

// S2C: 다른 캐릭터 생성 (시야 진입)
struct MSG_S2C_CREATE_OTHER_PLAYER
{
    static constexpr MsgType TYPE = MsgType::S2C_CREATE_OTHER_PLAYER;
    MsgHeader header;
    CreatePlayerEntry entry;   // 한 명분 — 묶음 엔트리와 같은 구조체

    MSG_S2C_CREATE_OTHER_PLAYER() : header{ sizeof(*this), TYPE }, entry{} {}
};
static_assert(sizeof(MSG_S2C_CREATE_MY_PLAYER)    == 31, "CREATE_MY 는 31B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_CREATE_OTHER_PLAYER) == 35, "CREATE_OTHER 는 35B (proto.js 와 맞출 것)");

// S2C: 캐릭터 삭제 (시야 이탈 / 퇴장)
struct MSG_S2C_DELETE_PLAYER
{
    static constexpr MsgType TYPE = MsgType::S2C_DELETE_PLAYER;
    MsgHeader header;
    int32_t playerId;

    MSG_S2C_DELETE_PLAYER() : header{ sizeof(*this), TYPE }, playerId(0) {}
};

//==================================================
// 채팅
//==================================================

// 채팅 문자 타입 — 폭이 OS마다 달라지면 안 되므로 char16_t로 고정한다.
//   wchar_t는 Windows 2바이트 / 리눅스 4바이트라, 그대로 쓰면 같은 구조체가 OS마다
//   다른 크기가 되어 와이어 포맷이 어긋난다(Windows 클라 ↔ 리눅스 서버가 깨진다).
//   Windows에서는 원래 2바이트였으므로 이 교체로 와이어 포맷은 바뀌지 않는다.
using ChatChar = char16_t;
constexpr int32_t CHAT_MSG_MAX_LEN = 512; // ChatChar 기준 글자 수 (1024바이트, 양 OS 동일)

// C2S: 채팅 메시지
struct MSG_C2S_CHAT
{
    MsgHeader header;
    ChatChar message[CHAT_MSG_MAX_LEN];
};

// S2C: 채팅 메시지 (발신자 정보 포함)
struct MSG_S2C_CHAT
{
    static constexpr MsgType TYPE = MsgType::S2C_CHAT;
    MsgHeader header;
    int32_t playerId;     // 발신자
    uint8_t displayChar;  // 발신자 표시 문자
    uint8_t colorIndex;   // 발신자 색상 인덱스
    ChatChar message[CHAT_MSG_MAX_LEN];

    MSG_S2C_CHAT() : header{ sizeof(*this), TYPE }, playerId(0), displayChar('A'), colorIndex(0), message{} {}
};

//==================================================
// 좌표 보정
//==================================================

// S2C: 서버 권위 좌표 강제 동기화 (자기 자신 + 타인 주기적 동기화 겸용)
struct MSG_S2C_SYNC_POSITION
{
    static constexpr MsgType TYPE = MsgType::S2C_SYNC_POSITION;
    MsgHeader header;
    int32_t playerId;
    float x;
    float y;

    MSG_S2C_SYNC_POSITION() : header{ sizeof(*this), TYPE }, playerId(0), x(0), y(0) {}
};

//==================================================
// 섹터 묶음 업데이트 (USE_SECTOR_AGGREGATION)
//==================================================

// 좌표 양자화 — 섹터 묶음 엔트리에서만 쓰는 전송 표현. 서버 내부 계산은 float 그대로다.
//   맵이 120타일인데 좌표를 float(4B)으로 실어 보내던 것을 1/512타일 단위의 uint16(2B)으로 바꾼다.
//   오차는 최대 ±1/1024타일(0.00098) — 한 틱 이동량(속도30 × 40ms = 1.2타일)의 0.08%라 클라 보간에 묻힌다.
constexpr float POS_QUANT_SCALE     = 512.0f;
constexpr float POS_QUANT_INV_SCALE = 1.0f / 512.0f;   // 2의 거듭제곱이라 나눗셈 오차 없음

// 양자화 값이 uint16에 담기는 맵 크기 상한. 좌표 최댓값은 (맵크기 - 1)이므로 (128-1) × 512 = 65,024 ≤ 65,535.
// 129부터는 넘쳐서 좌표가 조용히 깨진다 — 게임 서버가 맵 등록 전에 막는다(CGameServer::Init, RegisterMap 직전).
constexpr int32_t POS_QUANT_MAX_MAP_SIZE = 128;

// 좌표 → 양자화 값. 반올림(+0.5f)이어야 한다. 절삭이면 오차가 늘 음수 쪽으로만 생겨서,
// 클라가 이 좌표를 받아 자기 위치로 삼고 다시 MOVE_START로 보고하는 왕복마다
// 좌표가 한 방향으로 밀린다(수용 경로는 CGameServer::RecvMoveStart).
inline uint16_t QuantizePos(float v)
{
    if (v < 0.0f) v = 0.0f;   // 음수의 uint16 캐스팅은 정의되지 않음. 상한은 POS_QUANT_MAX_MAP_SIZE가 담당
    return static_cast<uint16_t>(v * POS_QUANT_SCALE + 0.5f);
}

// 양자화 값 → 좌표
inline float DequantizePos(uint16_t q)
{
    return static_cast<float>(q) * POS_QUANT_INV_SCALE;
}

// 방향·이동상태 한 바이트에 담기 — 하위 니블 Direction(0~4), 상위 니블 MoveState(0~1).
//   비트가 아니라 니블로 가른 건 패킷을 16진수로 덤프할 때 두 값이 자리로 구분돼서다.
inline uint8_t PackDirState(uint8_t direction, uint8_t moveState)
{
    return static_cast<uint8_t>((direction & 0x0F) | (moveState << 4));
}
inline uint8_t UnpackDir(uint8_t packed)   { return static_cast<uint8_t>(packed & 0x0F); }
inline uint8_t UnpackState(uint8_t packed) { return static_cast<uint8_t>(packed >> 4); }

// 묶음 1엔트리 — 한 플레이어의 이번 틱 최종 상태 (9B, pack(1))
//   필드명을 x/y가 아니라 qx/qy로 둔 건, 양자화 값을 좌표로 착각해 쓰는 코드를 컴파일 단계에서 걸러내려는 것이다.
struct SectorUpdateEntry
{
    int32_t  playerId;
    uint16_t qx;          // QuantizePos(x) — 복원은 DequantizePos
    uint16_t qy;          // QuantizePos(y)
    uint8_t  dirState;    // PackDirState(Direction, MoveState)
};

// 한 섹터 최대 엔트리 수. 패킷이 MAX_PACKET_SIZE(1458B)를 넘지 않게:
//   ※ 기준은 1460이 아니라 1458 — CSerialBuffer는 1460B를 잡지만 선두 2B가 길이 헤더 자리다.
//   엔트리가 9B로 줄어 (1458 - 헤더4 - count2) / 9 = 161개까지 들어가지만 100을 유지한다.
//   배달 단위까지 같이 바꾸면 엔트리 축소 효과와 청크 분할 변화가 A/B에 섞인다(100개 × 9B = 906B로 한 패킷에 넉넉하다).
// 균등 부하 평균 섹터 ~55명이라 평소엔 1패킷, 초과 시 청크 분할
constexpr int SECTOR_UPDATE_MAX_ENTRIES = 100;

// S2C: 한 섹터의 이번 틱 변경분 묶음 (이동 1건당 즉시 전달을 대체)
// 가변 길이 — 와이어에는 header + count + SectorUpdateEntry × count 만 실린다.
// entries는 최대치 배열로 선언하되 빌더가 count개만 직렬화하고 header.size를 백패치한다.
struct MSG_S2C_SECTOR_UPDATES
{
    static constexpr MsgType TYPE = MsgType::S2C_SECTOR_UPDATES;
    MsgHeader header;
    uint16_t  count;
    SectorUpdateEntry entries[SECTOR_UPDATE_MAX_ENTRIES];

    MSG_S2C_SECTOR_UPDATES() : header{ sizeof(*this), TYPE }, count(0), entries{} {}
};

//==================================================
// 멤버십 인바운드 묶음 (USE_MEMBERSHIP_INBOUND_BUNDLE)
//==================================================

// 묶음 1엔트리 — 시야에 들어온 상대 1명의 생성 정보는 CreatePlayerEntry(위 CREATE_OTHER 의 몸통과 같은 구조체).
//   클라가 엔트리를 기존 CREATE 이벤트로 분해한다.

// 묶음 1엔트리 — 시야에서 나간 상대 1명 (4B, MSG_S2C_DELETE_PLAYER 바디와 동일)
struct DeletePlayerBatchEntry
{
    int32_t playerId;
};

// 배치당 최대 엔트리 수. 패킷이 MAX_PACKET_SIZE(1458B)를 넘지 않게 (SECTOR_UPDATE_MAX_ENTRIES와 동일 정책):
//   CREATE: (1458 - 헤더4 - count2) / 엔트리31 = 최대 46개 → 여유 두고 44.
//           (엔트리가 21B 일 때는 69 → 64, 29B 일 때는 50 → 48 이었다. 넘는지는 SightBroadcaster.cpp 의 static_assert 가 본다)
//   DELETE: (1458 - 6) / 엔트리4 = 최대 363개 → 여유 두고 350.
// 초과분은 서버가 청크 분할 송신
constexpr int CREATE_PLAYER_BATCH_MAX_ENTRIES = 44;
constexpr int DELETE_PLAYER_BATCH_MAX_ENTRIES = 350;

// S2C: 시야 진입 상대 묶음 — 인바운드(상대→나) CREATE N개를 mover 1명에게 1패킷으로.
// 가변 길이 — 와이어에는 header + count + CreatePlayerEntry × count 만 실린다.
// entries는 최대치 배열로 선언하되 빌더가 count개만 직렬화하고 header.size를 백패치한다.
struct MSG_S2C_CREATE_PLAYER_BATCH
{
    static constexpr MsgType TYPE = MsgType::S2C_CREATE_PLAYER_BATCH;
    MsgHeader header;
    uint16_t  count;
    CreatePlayerEntry entries[CREATE_PLAYER_BATCH_MAX_ENTRIES];

    MSG_S2C_CREATE_PLAYER_BATCH() : header{ sizeof(*this), TYPE }, count(0), entries{} {}
};

// S2C: 시야 이탈 상대 묶음 — 인바운드(상대→나) DELETE N개를 mover 1명에게 1패킷으로.
struct MSG_S2C_DELETE_PLAYER_BATCH
{
    static constexpr MsgType TYPE = MsgType::S2C_DELETE_PLAYER_BATCH;
    MsgHeader header;
    uint16_t  count;
    DeletePlayerBatchEntry entries[DELETE_PLAYER_BATCH_MAX_ENTRIES];

    MSG_S2C_DELETE_PLAYER_BATCH() : header{ sizeof(*this), TYPE }, count(0), entries{} {}
};

//==================================================
// 존 정보 / 존 이동
//==================================================

// S2C: 존 메타 정보 (존 입장/이동 시 CREATE_MY_PLAYER 앞에 전송)
struct MSG_S2C_ZONE_INFO
{
    static constexpr MsgType TYPE = MsgType::S2C_ZONE_INFO;
    MsgHeader header;
    int32_t mapId;
    int32_t channelIndex;
    int32_t mapWidth;
    int32_t mapHeight;
    int32_t sectorSize;

    MSG_S2C_ZONE_INFO() : header{ sizeof(*this), TYPE }, mapId(0), channelIndex(0), mapWidth(0), mapHeight(0), sectorSize(0) {}
};

// C2S: 맵 이동 / 채널 이동 요청
struct MSG_C2S_ZONE_CHANGE
{
    MsgHeader header;
    int32_t targetMapId;
    int32_t targetChannelIndex = -1; // -1: 자동배정(기존 동작), 0 이상: 지정 채널
};

// S2C: 맵 이동 성공
struct MSG_S2C_ZONE_CHANGE_OK
{
    static constexpr MsgType TYPE = MsgType::S2C_ZONE_CHANGE_OK;
    MsgHeader header;
    int32_t mapId;
    int32_t channelIndex;
    int32_t playerId;
    uint8_t displayChar;  // 서버 권위 표시 문자
    uint8_t colorIndex;   // 서버 권위 색상 인덱스
    uint8_t direction;    // 서버 권위 방향 (Direction enum)
    float x;
    float y;

    MSG_S2C_ZONE_CHANGE_OK() : header{ sizeof(*this), TYPE }, mapId(0), channelIndex(0), playerId(0), displayChar('A'), colorIndex(0), direction(0), x(0), y(0) {}
};

// S2C: 맵 이동 실패 — 존 이동 요청(C2S_ZONE_CHANGE)과 포털 사용(C2S_PORTAL_USE)이 같이 쓴다
struct MSG_S2C_ZONE_CHANGE_FAIL
{
    static constexpr MsgType TYPE = MsgType::S2C_ZONE_CHANGE_FAIL;
    MsgHeader header;
    uint8_t reason;  // 0: 존재하지 않는 맵/채널, 1: 모든 채널 가득 참, 2: 이미 해당 채널, 3: 다른 맵 지정은 운영자만,
                     // 4: 포털에서 멂(반경 밖), 5: 포털 없음(없는 번호 · 지금 맵의 포털이 아님),
                     // 다른 존 서버로 채널 바꾸기(C2S_CHANNEL_MOVE_REQ)만 — 6: 진행 중인 동작이 있음, 7: 쓰러져 있음,
                     // 8: 방 맵에서는 못 바꿈, 9: 저장 실패 · 시한, 10: 목적지 존 서버에 닿지 못함

    MSG_S2C_ZONE_CHANGE_FAIL() : header{ sizeof(*this), TYPE }, reason(0) {}
};

//==================================================
// 운영자
//==================================================

constexpr int32_t ADMIN_KEY_MAX_LEN = 64;

// C2S: 운영자 인증 요청
struct MSG_C2S_ADMIN_LOGIN
{
    MsgHeader header;
    char key[ADMIN_KEY_MAX_LEN];
};

// S2C: 운영자 인증 성공
struct MSG_S2C_ADMIN_LOGIN_OK
{
    static constexpr MsgType TYPE = MsgType::S2C_ADMIN_LOGIN_OK;
    MsgHeader header;

    MSG_S2C_ADMIN_LOGIN_OK() : header{ sizeof(*this), TYPE } {}
};

// S2C: 운영자 인증 실패
struct MSG_S2C_ADMIN_LOGIN_FAIL
{
    static constexpr MsgType TYPE = MsgType::S2C_ADMIN_LOGIN_FAIL;
    MsgHeader header;

    MSG_S2C_ADMIN_LOGIN_FAIL() : header{ sizeof(*this), TYPE } {}
};

//==================================================
// 하트비트
//==================================================

// C2S: 연결 유지 하트비트 (페이로드 없음)
struct MSG_C2S_HEARTBEAT
{
    MsgHeader header;
};

//==================================================
// 에러
//==================================================

// S2C: 에러 응답
struct MSG_S2C_ERROR
{
    static constexpr MsgType TYPE = MsgType::S2C_ERROR;
    MsgHeader header;
    char message[256];

    MSG_S2C_ERROR() : header{ sizeof(*this), TYPE }, message{} {}
};

//==================================================
// 전투 (USE_COMBAT)
//==================================================
// 기존 구조체는 맨 끝에 덧붙이기만 한다 — Protocol.h 한 벌을 콘솔·부하·웹·언리얼 네 클라가 같이 쓴다.
//   낱개 패킷은 끝에 붙은 필드를 옛 파서가 몰라도 최소 크기 검사(size >= sizeof)로 앞부분을 그대로 읽는다.
//   가변 묶음의 엔트리는 다르다 — 보폭이 바뀌어 옛 파서는 둘째 엔트리부터 엉뚱한 자리를 읽는다.
//   그래서 엔트리를 늘리면 모든 파서(콘솔 sizeof · 웹 proto.js 보폭)를 같은 커밋에서 고친다.
//   체력은 처음엔 CREATE 에 자리가 없어 S2C_ACTOR_STATS 로 뒤따라 보냈다가, 송신 경로 한 곳에서
//   빠뜨린 사고 뒤로 CREATE 끝(ActorSnapshot)에 싣는다.

// C2S: 공격 — 방향은 서버가 알고 있다. 대상은 직업이 정한다(JobTable.csv attackRange):
//   근접(0) = 서버가 "앞 한 칸"으로 고르고 targetId 는 안 본다 · 원거리(살수) = 클라가 고른 targetId 를 사거리로 재 본다(CCombatSystem::FindChosenTarget).
//   옛 꼴(머리만 4B)도 받는다 — targetId 0 과 같다(CombatHandler.cpp RegisterRoutes)
struct MSG_C2S_ATTACK
{
    MsgHeader header;
    int32_t targetId = 0;   // 고른 대상 액터 번호 · 0 = 안 고름
};

// S2C: 공격 모션 — 대상이 없어도(헛스윙) 보낸다. 클라가 휘두르는(원거리면 던지는) 그림을 그리는 용도.
struct MSG_S2C_ATTACK
{
    static constexpr MsgType TYPE = MsgType::S2C_ATTACK;
    MsgHeader header;
    int32_t attackerId;
    uint8_t direction;    // Direction enum (휘두른 방향 — 원거리로 맞히면 대상 쪽으로 돈 방향)
    int32_t targetId;     // 원거리 평타로 맞을 상대(클라가 수리검을 날린다) · 근접·헛방은 0 — 피해는 뒤따르는 S2C_DAMAGE 가 따로 싣는다

    MSG_S2C_ATTACK() : header{ sizeof(*this), TYPE }, attackerId(0), direction(0), targetId(0) {}
};

// S2C: 피해 적용 결과
struct MSG_S2C_DAMAGE
{
    static constexpr MsgType TYPE = MsgType::S2C_DAMAGE;
    MsgHeader header;
    int32_t targetId;
    int32_t attackerId;
    int32_t damage;
    int32_t remainHp;     // 적용 후 남은 체력. 0이면 S2C_DEATH가 뒤따른다

    MSG_S2C_DAMAGE() : header{ sizeof(*this), TYPE }, targetId(0), attackerId(0), damage(0), remainHp(0) {}
};

// S2C: 죽음
struct MSG_S2C_DEATH
{
    static constexpr MsgType TYPE = MsgType::S2C_DEATH;
    MsgHeader header;
    int32_t targetId;

    MSG_S2C_DEATH() : header{ sizeof(*this), TYPE }, targetId(0) {}
};

// S2C: 부활 (제자리·만피). 좌표를 싣는 건 나중에 부활 지점이 바뀌어도 와이어가 그대로이게 하려는 것.
struct MSG_S2C_RESPAWN
{
    static constexpr MsgType TYPE = MsgType::S2C_RESPAWN;
    MsgHeader header;
    int32_t targetId;
    float x;
    float y;
    int32_t hp;

    MSG_S2C_RESPAWN() : header{ sizeof(*this), TYPE }, targetId(0), x(0), y(0), hp(0) {}
};

// S2C: 스탯 통보 — 체력이 바뀔 때(물약·레벨업) 본인과 주변에 보낸다.
//   등장 순간의 체력은 여기가 아니라 CREATE 끝의 ActorSnapshot 이 싣는다.
struct MSG_S2C_ACTOR_STATS
{
    static constexpr MsgType TYPE = MsgType::S2C_ACTOR_STATS;
    MsgHeader header;
    int32_t actorId;
    int32_t hp;
    int32_t maxHp;

    MSG_S2C_ACTOR_STATS() : header{ sizeof(*this), TYPE }, actorId(0), hp(0), maxHp(0) {}
};

//==================================================
// 입장 (USE_LOGIN)
//==================================================

// 입장 번호 칸 — 캐릭터 서버가 캐릭터 고르기 때 낸 일회용 번호를 웹이 싣는다. 존 서버는 이 번호를
//   입장 대기 명단(CEnterGate)에서 찾아 캐릭터 번호를 얻는다 — 일회용이라 쓰면 지운다.
//   비어 있으면 개발용 입장([Zone] AllowDevEnter=1)일 때만 devCharacterId 로 들어온다 — 콘솔·부하 더미가 이렇게 들어온다.
//   칸 크기는 CEnterGate::CODE_BYTES 와 같아야 한다(EntryHandler.cpp 의 static_assert).
constexpr int32_t ENTER_TICKET_MAX_LEN = 64;

// C2S: 입장 요청 — 접속 직후 한 번. 이 패킷이 와야 서버가 캐릭터를 불러온다.
struct MSG_C2S_ENTER_GAME
{
    MsgHeader header;
    int64_t   devCharacterId;                 // 0 = "번호를 지정하지 않음"(서버가 붙인다). "새 캐릭터"라는 뜻은 아니다
    char      ticket[ENTER_TICKET_MAX_LEN];   // 입장 번호 — 전부 0 이면 개발용 입장(위 주석)
};

//==================================================
// 경험치·레벨 (USE_EXP)
//==================================================

// S2C: 레벨·경험치 통보 — 본인에게만 보낸다.
//   남의 레벨은 화면에 안 띄운다. 띄우려면 CREATE 계열에 자리가 필요한데 그건 구조체 변경이라 안 한다.
//   ★ 값 넷을 다 실어 보내는 이유 — 클라가 레벨 표를 안 갖게 한다. 표는 서버 것이고,
//     클라는 막대를 그릴 분자·분모만 있으면 된다.
//       분자 = exp - levelBaseExp, 분모 = nextLevelExp - levelBaseExp
//   ★ 만렙에서는 nextLevelExp 가 0 이다. 클라는 0 을 보면 나누지 말고 "MAX" 로 그린다
//     (마지막 레벨의 값을 그대로 넣어 가득 찬 막대처럼 보이게 하는 것보다 덜 헷갈린다).
//   레벨업에 별도 타입을 안 판다 — level 이 달라진 것으로 알 수 있고, 늘어난 체력은
//     기존 S2C_ACTOR_STATS 를 다시 보내면 된다.
struct MSG_S2C_EXP
{
    static constexpr MsgType TYPE = MsgType::S2C_EXP;
    MsgHeader header;
    int32_t level;
    int64_t exp;             // 지금까지 얻은 총 누적 (레벨 안에서 다시 0부터 세지 않는다)
    int64_t levelBaseExp;    // 지금 레벨에 도달할 때의 누적 = 막대의 0 점
    int64_t nextLevelExp;    // 다음 레벨에 필요한 누적. 만렙이면 0

    MSG_S2C_EXP() : header{ sizeof(*this), TYPE }, level(1), exp(0), levelBaseExp(0), nextLevelExp(0) {}
};

//==================================================
// 인벤토리 (USE_INVENTORY)
//==================================================

// 탭과 칸 번호 — 칸 번호가 곧 DB 열쇠(캐릭터, 칸)다.
//   탭마다 번호 구간을 띄워 둔다(장비 0~ · 소비 100~ · 기타 200~). 그래서 탭을 늘려도, 한 탭의
//   칸 수를 늘려도 기존 칸 번호가 안 밀리고 DB 를 고칠 일이 없다.
//   탭 하나 더 = 아래 enum 한 줄 + 구간 한 줄 + 클라 탭 하나.
//   ★ 칸 번호 → 탭을 가를 때 탭마다 if 를 쓰지 말고 이 표를 돈다 — 넷째 탭이 오면 if 하나가 나머지를 삼킨다.
//   ★ WebClient/proto.js 에 같은 표를 옮겨 둔다 — 한쪽만 고치면 웹이 엉뚱한 탭에 그린다.
enum class InvTab : uint8_t
{
    EQUIP,   // 장비 — 쌓이지 않는다(아이템 표의 maxStack 이 1)
    USE,     // 소비 — 물약
    ETC,     // 기타 — 재료
    COUNT
};

struct InvTabRange
{
    uint16_t firstSlot;   // 이 탭 첫 칸의 번호
    uint16_t slotCount;   // 이 탭의 칸 수
};

// InvTab 순서 그대로. 구간은 겹치지 않고 오름차순이어야 한다(아래 단언이 막는다).
constexpr InvTabRange INV_TAB_RANGES[] = {
    {   0, 20 },   // EQUIP
    { 100, 20 },   // USE
    { 200, 20 },   // ETC
};
constexpr int INVENTORY_TOTAL_SLOTS = 60;   // 위 칸 수의 합 — 가방 배열·전체 목록 패킷의 크기

static_assert(sizeof(INV_TAB_RANGES) / sizeof(INV_TAB_RANGES[0]) == static_cast<unsigned>(InvTab::COUNT),
              "INV_TAB_RANGES 는 InvTab 마다 한 줄이어야 한다");

constexpr bool InvTabRangesAreValid()
{
    int total = 0;
    for (unsigned i = 0; i < sizeof(INV_TAB_RANGES) / sizeof(INV_TAB_RANGES[0]); ++i)
    {
        if (INV_TAB_RANGES[i].slotCount == 0)
            return false;
        if (i > 0 && INV_TAB_RANGES[i].firstSlot <
                     INV_TAB_RANGES[i - 1].firstSlot + INV_TAB_RANGES[i - 1].slotCount)
            return false;   // 앞 탭 구간과 겹친다
        total += INV_TAB_RANGES[i].slotCount;
    }
    return total == INVENTORY_TOTAL_SLOTS;
}
static_assert(InvTabRangesAreValid(), "탭 구간이 겹치거나 칸 수의 합이 INVENTORY_TOTAL_SLOTS 와 다르다");

// 착용 칸 (USE_EQUIP) — 가방 탭과 따로 센다. 칸 번호 = EQUIP_SLOT_FIRST + EquipSlot 이고, 가방과 같은 DB 테이블에 같은 열쇠(캐릭터, 칸)로 들어간다.
//   ★ 탭(InvTab)으로 넣지 않는 이유 — InvTab 은 "아이템이 어느 가방 탭에 들어가나"라 아이템 표의 글자(equip·use·etc)와 묶여 있다.
//     착용 칸을 탭으로 넣으면 아이템 표가 "착용" 탭을 받게 된다.
//   부위 다섯(12-17 보호구 · 장신구) — 장비 아이템은 아이템 표 slot 칸(weapon · head · body · feet · acc)의 부위 칸으로 간다.
//     ★ 순서 = 칸 번호 900~904 = DB 열쇠라 바꾸지 않는다. 아이템 표 slot 글자 순서(ItemTable.cpp PART_NAMES)와 같다. 새 부위는 COUNT 앞에만 붙인다.
//   ★ WebClient/proto.js 에 같은 값을 옮겨 둔다.
enum class EquipSlot : uint8_t
{
    WEAPON,   // 900
    HEAD,     // 901
    BODY,     // 902
    FEET,     // 903
    ACC,      // 904 장신구
    COUNT
};
constexpr uint16_t EQUIP_SLOT_FIRST     = 900;
constexpr int      INVENTORY_WORN_SLOTS = static_cast<int>(EquipSlot::COUNT);
constexpr int      INVENTORY_ALL_SLOTS  = INVENTORY_TOTAL_SLOTS + INVENTORY_WORN_SLOTS;   // 가방 + 착용 — 전체 목록 패킷의 최대 칸 수
static_assert(INVENTORY_WORN_SLOTS == 5, "proto.js EQUIP_SLOT 와 맞출 것");

static_assert(EQUIP_SLOT_FIRST >= INV_TAB_RANGES[static_cast<unsigned>(InvTab::COUNT) - 1].firstSlot +
                                  INV_TAB_RANGES[static_cast<unsigned>(InvTab::COUNT) - 1].slotCount,
              "착용 칸 번호가 가방 탭 구간과 겹친다");

// 가방 한 칸 (11B, pack(1)) — 칸 상태 전부(무엇 · 몇 개 · 강화 단계). 거래창 한쪽(TradeSide)과 창고 목록도 같은 줄을 쓴다
struct InventoryEntry
{
    uint16_t slot;     // 칸 번호 (위 구간 안)
    int32_t  itemId;   // 아이템 번호 (Run/bin/ItemTable.csv). 0 = 빈 칸 — 전체 목록에는 안 실린다
    int32_t  count;    // 개수 (1 ~ 그 아이템의 maxStack)
    uint8_t  enhance;  // 강화 단계 (0 ~ ENHANCE_LEVEL_CAP) — 빈 칸은 0 · 장비가 아니면 늘 0(12-16 장비 강화)
};

// S2C: 가방 전체 — 입장 때 한 번.
//   가변 길이 — 와이어에는 header + count + InventoryEntry × count 만 실린다(빈 칸은 안 싣는다).
//   ★ 빈 가방이어도 한 장 간다(count 0). 부하 더미도 받으므로 더미가 이 타입을 몰라서는 안 된다.
//   착용 칸(900~)도 같은 목록에 실린다 — 칸 번호로 가방인지 착용인지 가른다.
struct MSG_S2C_INVENTORY
{
    static constexpr MsgType TYPE = MsgType::S2C_INVENTORY;
    MsgHeader      header;
    uint16_t       count;
    InventoryEntry entries[INVENTORY_ALL_SLOTS];

    MSG_S2C_INVENTORY() : header{ sizeof(*this), TYPE }, count(0), entries{} {}
};

// S2C: 가방 한 칸이 바뀜 — 넣기·쓰기 모두 이것 하나로 알린다. 칸의 "최종값"이다(증감 아님).
//   강화 단계도 이 한 장에 실린다(15B) — 뒤따르는 패킷으로 따로 보내면 보내는 길마다 그 패킷을 기억해야 한다(ActorSnapshot 위 주석과 같은 까닭)
struct MSG_S2C_INVENTORY_SLOT
{
    static constexpr MsgType TYPE = MsgType::S2C_INVENTORY_SLOT;
    MsgHeader header;
    uint16_t  slot;      // @4
    int32_t   itemId;    // @6 — 0 = 이 칸이 비었다
    int32_t   count;     // @10
    uint8_t   enhance;   // @14 — 강화 단계(빈 칸 · 장비 아님 = 0)

    MSG_S2C_INVENTORY_SLOT() : header{ sizeof(*this), TYPE }, slot(0), itemId(0), count(0), enhance(0) {}
};
static_assert(sizeof(InventoryEntry) == 11, "가방 칸 한 줄은 11B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_INVENTORY_SLOT) == 15 && offsetof(MSG_S2C_INVENTORY_SLOT, enhance) == 14,
              "S2C_INVENTORY_SLOT 은 15B · 단계 @14 (proto.js 와 맞출 것)");

// 아이템 쓰기 거절 사유 — 서버는 위에서부터 차례로 보고 먼저 걸린 하나로 답한다(순서가 곧 확인 순서).
//   ★ 값이 와이어에 실린다 — 중간에 끼우지 말고 끝(COUNT 앞)에만 붙인다. WebClient/proto.js 에 같은 순서로 옮겨 둔다.
enum class UseItemFail : uint8_t
{
    BAD_SLOT,     // 칸 번호가 어느 탭 구간에도 없다
    EMPTY,        // 빈 칸
    NOT_USABLE,   // 쓸 수 있는 아이템이 아니다(소비 탭이 아니거나 효과가 없다)
    DEAD,         // 죽어 있다
    COOLDOWN,     // 아직 대기 중이다(지난번에 쓴 지 1초가 안 됐다)
    FULL_HP,      // 체력이 가득 — 물약을 안 줄인다
    FULL_MP,      // 마력이 가득 — 마력 물약을 안 줄인다
    IN_TRADE,     // 거래창에 올린 칸 — ★ 끝에 붙였지만 서버는 EMPTY 바로 뒤에 본다(확인 순서는 서버 UseItemReject 순서 · ItemSystem.h)
    ITEM_CHANGED, // 그 칸의 아이템이 요청의 itemId 와 다르다(화면이 옛것) — ★ 끝에 붙였지만 서버는 EMPTY 바로 뒤 · IN_TRADE 앞에 본다
    COUNT
};

// ── 칸을 가리키는 요청의 itemId — 쓰기 · 끼우기 · 팔기 · 거래 올리기 · 우편 첨부 · 버리기 · 창고 맡기기 · 찾기 여덟이 같은 규칙이다 ──
//   「그 칸에 이 아이템이 있다고 보고 보낸다」 — 서버는 지금 칸과 다르면 거절한다(ITEM_CHANGED · 우편은 BAG_CHANGED). 확인에만 쓴다:
//   무엇이 몇 개인지는 서버의 가방이 정한다. 0 이나 음수도 건너뛰지 않고 다른 번호와 똑같이 거절한다. 늘 맨 뒤에 둔다(앞 칸의 자리가 안 바뀌게).

// C2S: 이 칸의 아이템을 쓴다
struct MSG_C2S_USE_ITEM
{
    static constexpr MsgType TYPE = MsgType::C2S_USE_ITEM;
    MsgHeader header;
    uint16_t  slot;
    int32_t   itemId;   // 그 칸에 있다고 보는 아이템(위 「칸을 가리키는 요청의 itemId」)
};
static_assert(sizeof(MSG_C2S_USE_ITEM) == 10, "C2S_USE_ITEM 은 머리 4B + 칸 2B + 아이템 4B (proto.js 와 맞출 것)");

// S2C: 쓰기 거절 — 성공은 따로 안 알린다(칸 패킷과 체력 패킷 S2C_ACTOR_STATS 가 곧 결과다.
//   마력 물약이면 체력 패킷 대신 S2C_ACTOR_MP — 본인에게만)
struct MSG_S2C_USE_ITEM_FAIL
{
    static constexpr MsgType TYPE = MsgType::S2C_USE_ITEM_FAIL;
    MsgHeader header;
    uint16_t  slot;
    uint8_t   reason;   // UseItemFail

    MSG_S2C_USE_ITEM_FAIL() : header{ sizeof(*this), TYPE }, slot(0), reason(0) {}
};

//==================================================
// 땅의 아이템·줍기 (USE_DROP)
//==================================================

// 땅의 아이템 번호(groundId)는 액터 번호(playerId·actorId)와 따로 센다 — 같은 값이 겹쳐도 된다.
//   ★ 아래 enum 셋은 값이 와이어에 실린다 — 중간에 끼우지 말고 끝(COUNT 앞)에만 붙인다.
//     WebClient/proto.js 에 같은 순서로 옮겨 둔다.

// 땅의 아이템이 보이게 된 까닭 — 클라는 DROP 이면 떨어지는 그림을 그린다
enum class GroundItemAppear : uint8_t
{
    SEEN = 0,   // 이미 땅에 있던 것이 시야에 들어왔다 (섹터를 넘음 · 입장)
    DROP = 1,   // 방금 떨어졌다 (몬스터가 죽음 · 가방에서 버림)
};

// 땅의 아이템이 안 보이게 된 까닭
enum class GroundItemGone : uint8_t
{
    OUT_OF_SIGHT = 0,   // 내가 섹터를 넘어 안 보이게 됐다 — 땅에는 그대로 있다
    PICKED       = 1,   // 누가 주웠다 (pickerId)
    EXPIRED      = 2,   // 오래 안 주워 사라졌다
};

// 줍기 거절 사유 — 서버는 위에서부터 차례로 보고 먼저 걸린 하나로 답한다(순서가 곧 확인 순서).
//   TAB_FULL · MONEY_FULL 은 판정이 아니라 가방 넣기(CInventory::TryAdd)의 결과다. ★ 값이 와이어에 실린다 — 끝(COUNT 앞)에만 붙인다.
enum class PickupFail : uint8_t
{
    DEAD,        // 죽어 있다
    NO_ITEM,     // 2칸 안에 땅의 아이템이 없다
    NOT_OWNER,   // 2칸 안에 있긴 한데 전부 남의 것이다 (막타 친 사람의 우선 시간 안)
    TAB_FULL,    // 고른 것이 가방 그 탭에 다 안 들어간다 — 아이템은 땅에 그대로
    MONEY_FULL,  // 고른 것이 돈인데 받으면 들 수 있는 돈(1억)을 넘는다 — 돈은 땅에 그대로 (10-21)
    COUNT
};

// S2C: 땅의 아이템 생성 — 떨어질 때 · 시야에 들어올 때.
//   주인은 싣지 않는다 — 실으면 캐릭터 번호가 새거나, "내 것" 표시가 받는 사람마다 달라져 한 장을 여럿에게 못 보낸다.
//   남의 것은 주워 보면 NOT_OWNER 로 안다.
//   ★ 같은 groundId 가 두 번 올 수 있다(같은 틱에 섹터를 넘은 사람) — 클라는 groundId 로 덮어쓴다.
struct MSG_S2C_GROUND_ITEM_CREATE
{
    static constexpr MsgType TYPE = MsgType::S2C_GROUND_ITEM_CREATE;
    MsgHeader header;
    int32_t groundId;
    int32_t itemId;    // Run/bin/ItemTable.csv
    int32_t count;
    float   x;
    float   y;
    uint8_t reason;    // GroundItemAppear

    MSG_S2C_GROUND_ITEM_CREATE() : header{ sizeof(*this), TYPE }, groundId(0), itemId(0), count(0), x(0), y(0), reason(0) {}
};

// S2C: 땅의 아이템 삭제 — 모르는 groundId 면 클라는 버린다(시야를 넘나든 경우에 생긴다).
//   주운 사람도 이 패킷을 받는다(pickerId = 자기 번호) — 클라는 자기 땅 목록에서 무엇을 몇 개 주웠는지 안다.
struct MSG_S2C_GROUND_ITEM_DELETE
{
    static constexpr MsgType TYPE = MsgType::S2C_GROUND_ITEM_DELETE;
    MsgHeader header;
    int32_t groundId;
    uint8_t reason;     // GroundItemGone
    int32_t pickerId;   // PICKED 면 주운 액터 번호, 아니면 0

    MSG_S2C_GROUND_ITEM_DELETE() : header{ sizeof(*this), TYPE }, groundId(0), reason(0), pickerId(0) {}
};

// C2S: 줍기 — 몸이 없다. 서버가 2칸 안에서 주울 수 있는 가장 가까운 것 하나를 고른다
//   (클라 셋이 같은 거리 판정을 따로 짜지 않게).
struct MSG_C2S_PICKUP
{
    static constexpr MsgType TYPE = MsgType::C2S_PICKUP;
    MsgHeader header;
};

// S2C: 줍기 거절 — 성공은 따로 안 알린다(주운 사람에게도 GROUND_ITEM_DELETE(PICKED) 와 칸 패킷이 곧 결과다)
struct MSG_S2C_PICKUP_FAIL
{
    static constexpr MsgType TYPE = MsgType::S2C_PICKUP_FAIL;
    MsgHeader header;
    uint8_t reason;   // PickupFail
    int32_t itemId;   // TAB_FULL · MONEY_FULL 이면 고른 아이템(클라가 어느 탭이 찼는지 · 돈이 넘쳤는지 안다), 아니면 0

    MSG_S2C_PICKUP_FAIL() : header{ sizeof(*this), TYPE }, reason(0), itemId(0) {}
};

// 와이어 크기 — WebClient/proto.js 가 오프셋을 손으로 옮겨 적으므로, 크기가 바뀌면 여기서 먼저 멈춘다
static_assert(sizeof(MSG_S2C_GROUND_ITEM_CREATE) == 25, "GROUND_ITEM_CREATE 는 25B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_GROUND_ITEM_DELETE) == 13, "GROUND_ITEM_DELETE 는 13B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_C2S_PICKUP)             == 4,  "C2S_PICKUP 은 헤더뿐");
static_assert(sizeof(MSG_S2C_PICKUP_FAIL)        == 9,  "PICKUP_FAIL 은 9B (proto.js 와 맞출 것)");

//==================================================
// 스탯·장착 (USE_COMBAT · USE_EQUIP)
//==================================================

// S2C: 내 최종 공격력·방어력 — 본인에게만. 입장·레벨업·끼우기·빼기 때 보낸다(존 이동 때는 값이 안 바뀌어 안 보낸다).
//   "최종" = 레벨 표 + 착용 칸 mods 합(+ 무기 칸 강화 몫) + 버프. 클라는 합을 계산하지 않는다 — 장비가 얼마를 보태는지는 아이템 표로 보여 주기만 한다.
//   ★ 부하 더미도 입장 때 반드시 한 장 받는다 — 더미가 이 타입을 몰라서는 안 된다.
struct MSG_S2C_MY_STATS
{
    static constexpr MsgType TYPE = MsgType::S2C_MY_STATS;
    MsgHeader header;
    int32_t   attack;
    int32_t   defense;

    MSG_S2C_MY_STATS() : header{ sizeof(*this), TYPE }, attack(0), defense(0) {}
};

// 끼우기·빼기 거절 사유 — 서버는 위에서부터 차례로 보고 먼저 걸린 하나로 답한다(순서가 곧 확인 순서).
//   끼우기에만 있는 것(NOT_EQUIPPABLE)과 빼기에만 있는 것(TAB_FULL)이 한 벌에 같이 있다.
//   ★ 값이 와이어에 실린다 — 중간에 끼우지 말고 끝(COUNT 앞)에만 붙인다. WebClient/proto.js 에 같은 순서로 옮겨 둔다.
enum class EquipFail : uint8_t
{
    BAD_SLOT,         // 끼우기: 그런 가방 칸이 없다(없는 번호 · 착용 칸 번호) · 빼기: 착용 칸이 아니다
    EMPTY,            // 빈 칸
    NOT_EQUIPPABLE,   // 끼우기: 장비 아이템이 아니다 — 물약 칸을 보내도 여기다(물약 쓰기의 NOT_USABLE 과 같은 꼴) · 표에서 사라진 번호 포함
    DEAD,             // 죽어 있다
    COOLDOWN,         // 아직 대기 중이다(지난번에 끼우거나 뺀 지 1초가 안 됐다)
    TAB_FULL,         // 빼기: 장비 탭에 빈 칸이 없다 — 아무것도 안 바뀐다
    IN_TRADE,         // 끼우기: 거래창에 올린 칸 — ★ 끝에 붙였지만 서버는 EMPTY 바로 뒤에 본다(서버 EquipReject 순서 · ItemSystem.h)
    ITEM_CHANGED,     // 끼우기: 그 칸의 아이템이 요청의 itemId 와 다르다 — ★ 끝에 붙였지만 서버는 EMPTY 바로 뒤 · IN_TRADE 앞에 본다
    WRONG_JOB,        // 끼우기: 그 직업 전용 장비다(직업을 아직 안 고른 사람 포함) — ★ 끝에 붙였지만 서버는 NOT_EQUIPPABLE 바로 뒤에 본다
    LEVEL_TOO_LOW,    // 끼우기: 레벨이 아이템 표 reqLevel 보다 낮다 — ★ 끝에 붙였지만 서버는 WRONG_JOB 바로 뒤에 본다
    COUNT
};

// C2S: 이 가방 칸의 장비를 끼운다 — 그 아이템 부위(아이템 표 slot)의 착용 칸과 맞바꾼다
struct MSG_C2S_EQUIP
{
    static constexpr MsgType TYPE = MsgType::C2S_EQUIP;
    MsgHeader header;
    uint16_t  slot;   // 가방 칸 번호 (다른 탭 칸이면 NOT_EQUIPPABLE)
    int32_t   itemId; // 그 칸에 있다고 보는 아이템(MSG_C2S_USE_ITEM 위 주석)
};

// C2S: 이 착용 칸의 장비를 뺀다
struct MSG_C2S_UNEQUIP
{
    static constexpr MsgType TYPE = MsgType::C2S_UNEQUIP;
    MsgHeader header;
    uint16_t  slot;   // 착용 칸 번호 (900~904 · EQUIP_SLOT_FIRST + EquipSlot)
};

// S2C: 끼우기·빼기 거절 — 성공은 따로 안 알린다(칸 갱신 둘과 S2C_MY_STATS 가 곧 결과다)
struct MSG_S2C_EQUIP_FAIL
{
    static constexpr MsgType TYPE = MsgType::S2C_EQUIP_FAIL;
    MsgHeader header;
    uint16_t  slot;     // 요청에 실려 온 칸 번호 그대로
    uint8_t   reason;   // EquipFail

    MSG_S2C_EQUIP_FAIL() : header{ sizeof(*this), TYPE }, slot(0), reason(0) {}
};

static_assert(sizeof(MSG_S2C_MY_STATS)   == 12, "MY_STATS 는 12B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_C2S_EQUIP)      == 10, "C2S_EQUIP 은 10B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_C2S_UNEQUIP)    == 6,  "C2S_UNEQUIP 은 6B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_EQUIP_FAIL) == 7,  "EQUIP_FAIL 은 7B (proto.js 와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::S2C_EQUIP_FAIL) == 1041, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");   // 문구에 긴 줄표를 쓰지 말 것 — 콘솔 클라가 CP949 로 읽어 C4566 경고

//==================================================
// 스킬 (USE_SKILL)
//==================================================

// 스킬 거절 사유 — 서버는 위에서부터 차례로 보고 먼저 걸린 하나로 답한다(순서가 곧 확인 순서).
//   ★ 값이 와이어에 실린다 — 중간에 끼우지 말고 끝(COUNT 앞)에만 붙인다. WebClient/proto.js 에 같은 순서로 옮겨 둔다.
//   서버 안의 판정 사유(SkillReject, SkillSystem.h)와 두 벌이다 — 판정 쪽은 확인 순서 자리에 끼울 수 있고, 여기는 끝에만 붙인다.
enum class SkillFail : uint8_t
{
    BAD_SKILL,   // 표에 없는 번호
    DEAD,        // 죽어 있다
    COOLDOWN,    // 아직 쿨타임이다
    LOW_HP,      // 체력을 떼고 나면 1 미만이 된다 — 자기 스킬로는 안 죽는다
    NO_TARGET,   // 맞을 몬스터가 없다(사람은 스킬에 안 맞는다) — 대상 지정 기술이면 그 대상이 없거나 쓰러졌다
    LOW_MP,      // 마력이 비용보다 적다 — 판정은 LOW_HP 다음, NO_TARGET 앞이다(와이어 값만 끝에 붙였다)
    OUT_OF_RANGE, // 대상 지정 기술의 대상이 사거리 밖이다(11-03)
    CASTING,     // 다른 주문을 외우는 중이다 — 시전 시간이 있는 스킬(SkillTable.csv castMs)을 외우는 동안 다른 스킬은 거절(12-09)
    BLOCKED,     // 갈 자리가 못 가는 칸이다(맵 밖 · 막힌 칸 · 대상과 그 자리 사이에 막힌 칸) — 이동 스킬(effect move). 판정은 NO_TARGET 다음(와이어 값만 끝에)
    COUNT
};

// 주문이 끊긴 까닭 — S2C_SKILL_CANCEL 에 싣는다(12-09). 맞는 것으로는 안 끊긴다(skill-cast-time-plan.md 「정한 규칙」)
//   존을 떠나거나 나갈 때는 이 장을 안 보낸다 — 주변은 그 캐릭터를 지우는 장(DELETE)을 받으니 그릴 것이 없다
enum class SkillCancel : uint8_t
{
    MOVE,        // 걷기 시작
    ATTACK,      // 평타
    DEAD,        // 쓰러짐
    END_CHECK,   // 다 외운 순간의 검사에서 걸림(대상이 쓰러졌거나 사거리 밖 · 마력 모자람 …) — 본인에게는 까닭이 SKILL_FAIL 로 따로 간다
    COUNT
};

// C2S: 이 스킬을 쓴다 — 방향은 지금 바라보는 쪽. 대상 고르기는 표의 target 칸을 따른다.
//   targetActorId = 대상 지정 기술(target)만 쓰는 값 — 화면에서 고른 몬스터 번호. 다른 기술은 0 이고 서버가 안 본다.
//     클라가 보낸 번호는 믿지 않는다 — 같은 존 · 살아 있음 · 몬스터 · 사거리를 서버가 다시 본다(CSkillSystem::SelectTargets)
struct MSG_C2S_USE_SKILL
{
    static constexpr MsgType TYPE = MsgType::C2S_USE_SKILL;
    MsgHeader header;
    int32_t   targetActorId;   // 대상 지정 기술의 대상(11-03 추가) · 나머지 기술은 0
    uint16_t  skillId;   // 스킬 표 번호(1~) — 11-01 u8 → u16(번호를 배열 칸에서 뗐다 · 표 번호 상한 MAX_SKILL_ID)
};

// S2C: 시전 — 시전자 주변(본인 포함)에 방송. 맞은 결과는 따로 온다(S2C_DAMAGE · S2C_DEATH …).
//   시전자 체력 소모(S2C_ACTOR_STATS)와 마력 소모(S2C_ACTOR_MP — 시전자 본인에게만)는 같은 틱 끝에 따른다(스탯 알림 CStatSync).
//   쿨타임은 안 싣는다 — 클라가 표의 cooldownMs 로 이 장을 받은 순간부터 센다.
struct MSG_S2C_SKILL_CAST
{
    static constexpr MsgType TYPE = MsgType::S2C_SKILL_CAST;
    MsgHeader header;
    int32_t   casterId;
    uint16_t  skillId;
    uint8_t   direction;   // Direction enum (시전한 방향 — 시전 모양을 그쪽으로 그린다)

    MSG_S2C_SKILL_CAST() : header{ sizeof(*this), TYPE }, casterId(0), skillId(0), direction(0) {}
};

// S2C: 스킬 거절 — 본인에게만. 거절이면 체력·마력·쿨타임이 그대로다(비용은 모든 검사를 지난 뒤에만 뗀다)
struct MSG_S2C_SKILL_FAIL
{
    static constexpr MsgType TYPE = MsgType::S2C_SKILL_FAIL;
    MsgHeader header;
    uint16_t  skillId;   // 요청에 실려 온 번호 그대로
    uint8_t   reason;    // SkillFail

    MSG_S2C_SKILL_FAIL() : header{ sizeof(*this), TYPE }, skillId(0), reason(0) {}
};

// S2C: 외우던 주문이 끊겼다 — 시전자 주변(본인 포함)에 방송(12-09). 시작 때 간 SKILL_CAST 의 그림을 멈춘다.
//   비용(체력 · 마력 · 쿨타임)은 다 외운 순간에만 떼므로 끊긴 주문은 아무것도 안 뗐다 — 본인 화면은 쿨타임 표시를 지운다.
struct MSG_S2C_SKILL_CANCEL
{
    static constexpr MsgType TYPE = MsgType::S2C_SKILL_CANCEL;
    MsgHeader header;
    int32_t   casterId;
    uint16_t  skillId;     // 외우던 스킬 — 본인 화면이 어느 칸의 쿨타임 표시를 지울지 안다
    uint8_t   reason;      // SkillCancel

    MSG_S2C_SKILL_CANCEL() : header{ sizeof(*this), TYPE }, casterId(0), skillId(0), reason(0) {}
};

static_assert(sizeof(MSG_C2S_USE_SKILL)  == 10, "C2S_USE_SKILL 은 10B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_SKILL_CAST) == 11, "SKILL_CAST 는 11B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_SKILL_CANCEL) == 11, "SKILL_CANCEL 은 11B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_SKILL_FAIL) == 7,  "SKILL_FAIL 은 7B (proto.js 와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::S2C_SKILL_FAIL) == 1044, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");

// S2C: 마력 통보 — 접속·존 이동·레벨업·스킬 마력 소모·마력 물약 때 보낸다.
//   ★ 받는 사람 = 본인만 — 방송 함수로 보내지 말 것. 이름 앞머리(ACTOR_)가 같은 S2C_ACTOR_STATS 는 주변 방송이라
//     습관대로 방송하기 쉽다(그러면 남의 마력이 새고, 시전마다 주변 전원에게 한 장씩 간다). 남의 마력은 화면에 안 그린다.
//   ★ CCharacter 에 있는 값은 대상 번호를 싣는다 — 메시지가 「누구의 마력」을 스스로 말하고, 받는 사람은 보내는 쪽이 정한다.
//     본인 전용인데 번호가 없는 S2C_MY_STATS 는 이 원칙 전에 생긴 알려진 예외다.
//   부하 더미도 입장 때 반드시 한 장 받는다 — 더미가 이 타입을 몰라서는 안 된다(S2C_MY_STATS 와 같은 함정).
struct MSG_S2C_ACTOR_MP
{
    static constexpr MsgType TYPE = MsgType::S2C_ACTOR_MP;
    MsgHeader header;
    int32_t actorId;
    int32_t mp;
    int32_t maxMp;

    MSG_S2C_ACTOR_MP() : header{ sizeof(*this), TYPE }, actorId(0), mp(0), maxMp(0) {}
};

static_assert(sizeof(MSG_S2C_ACTOR_MP) == 16, "ACTOR_MP 는 16B (proto.js 와 맞출 것)");

// S2C: 지속 효과 통보 — 걸림·되감김(시간만 다시)·만료·죽음(풀림)·존 이동(살아 있는 효과마다 한 장) 때 보낸다.
//   remainMs 0 = 풀렸다(만료·죽음). buffId = 버프 표 번호(Run/bin/BuffTable.csv) — 무엇을 얼마나 바꾸는지는 클라가 같은 표에서 읽는다(스킬 번호와 같은 길).
//   공격력이 바뀐 숫자는 S2C_MY_STATS 가 곧 뒤따른다 — 이 패킷은 「무엇이 걸렸고 언제 풀리나」만 말한다.
//   ★ 받는 사람 = 본인만 — 방송 함수로 보내지 말 것(S2C_ACTOR_MP 와 같은 함정 — 남의 효과는 화면에 안 그린다).
//   ★ CCharacter 에 있는 값은 대상 번호를 싣는다(S2C_ACTOR_MP 주석의 원칙).
//   부하 더미에겐 올 일이 없다(본인만, 더미는 스킬을 안 쓴다) — 크기 등록은 전례대로 해 둔다.
struct MSG_S2C_ACTOR_BUFF
{
    static constexpr MsgType TYPE = MsgType::S2C_ACTOR_BUFF;
    MsgHeader header;
    int32_t  actorId;
    uint16_t buffId;     // 버프 표 번호
    uint32_t remainMs;   // 남은 시간(ms) — 0 = 풀림

    MSG_S2C_ACTOR_BUFF() : header{ sizeof(*this), TYPE }, actorId(0), buffId(0), remainMs(0) {}
};

static_assert(sizeof(MSG_S2C_ACTOR_BUFF) == 14, "ACTOR_BUFF 는 14B (proto.js 와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::S2C_ACTOR_BUFF) == 1046, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");

// C2S: 포털 사용 — 포털 위에서 상호작용 키를 눌렀을 때 한 번. 어디로 가는지는 서버 포털 표(PortalTable.csv)가 정한다 — 클라는 번호만 보낸다.
//   서버가 보는 것 = 살아 있나 · 지금 맵의 포털인가 · 반경 안인가. 성공하면 존 이동과 같은 와이어(ZONE_INFO → ZONE_CHANGE_OK → …),
//   실패하면 S2C_ZONE_CHANGE_FAIL(4 포털에서 멂 · 5 포털 없음). 죽은 채 보내면 답이 없다(존 이동 요청과 같다).
struct MSG_C2S_PORTAL_USE
{
    static constexpr MsgType TYPE = MsgType::C2S_PORTAL_USE;
    MsgHeader header;
    int32_t portalId;   // PortalTable.csv 의 portalId

    MSG_C2S_PORTAL_USE() : header{ sizeof(*this), TYPE }, portalId(0) {}
};

static_assert(sizeof(MSG_C2S_PORTAL_USE) == 8, "PORTAL_USE 는 8B (proto.js 와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::C2S_PORTAL_USE) == 1047, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");

// S2C: 남은 스킬 쿨타임 — 접속·존 이동 때, 아직 돌고 있는 쿨타임 칸마다 한 장(없으면 0장).
//   쿨타임이 「시작됐다」는 사건이 아니라 「이만큼 남았다」는 상태다. 시전 순간의 쿨타임은 지금처럼 클라가
//   S2C_SKILL_CAST 를 받은 순간부터 표의 cooldownMs 로 센다 — 이 장은 그 계산을 이어받을 수 없을 때
//   (다시 접속해 서버가 저장값으로 되살렸을 때 · 존을 넘을 때) 클라의 계산을 서버 값으로 맞춘다.
//   ★ 받는 사람 = 본인만 — 방송 함수로 보내지 말 것(S2C_ACTOR_MP 와 같은 함정).
//   ★ CCharacter 에 있는 값은 대상 번호를 싣는다(S2C_ACTOR_MP 주석의 원칙).
//   부하 더미에겐 올 일이 없다(본인만, 더미는 스킬을 안 쓴다) — 크기 등록은 전례대로 해 둔다.
struct MSG_S2C_SKILL_COOLDOWN_REMAIN
{
    static constexpr MsgType TYPE = MsgType::S2C_SKILL_COOLDOWN_REMAIN;
    MsgHeader header;
    int32_t  actorId;
    uint16_t skillId;    // 스킬 표 번호(1~)
    uint32_t remainMs;   // 남은 시간(ms) — 늘 1 이상(끝난 쿨타임은 안 보낸다)

    MSG_S2C_SKILL_COOLDOWN_REMAIN() : header{ sizeof(*this), TYPE }, actorId(0), skillId(0), remainMs(0) {}
};

static_assert(sizeof(MSG_S2C_SKILL_COOLDOWN_REMAIN) == 14, "SKILL_COOLDOWN_REMAIN 은 14B (proto.js 와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::S2C_SKILL_COOLDOWN_REMAIN) == 1048, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");

// S2C: 이동 속도 — 캐릭터의 속도가 바뀌었을 때(운영자 /gm 켬·끔 · 속도 버프 걸림·풀림).
//   등장 순간의 속도는 CREATE 가 싣는다(CREATE_MY_PLAYER · CREATE_OTHER 의 speed). 이 장은 그 뒤에 바뀐 값을 알린다 —
//   클라는 받은 속도로 서버 틱 사이를 앞질러 그리므로(웹 live.html advance), 안 알리면 옛 속도로 그리다 서버 좌표에 끌려간다.
//   받는 사람 = 본인 + 주변(BroadcastAroundSector, excludeSelf=false — S2C_ACTOR_STATS 와 같은 꼴).
//   ★ 부하 더미도 주변이면 받는다 — 크기 등록을 빠뜨리면 그 더미가 끊긴다(S2C_SKILL_CAST 와 같은 함정).
struct MSG_S2C_ACTOR_SPEED
{
    static constexpr MsgType TYPE = MsgType::S2C_ACTOR_SPEED;
    MsgHeader header;
    int32_t actorId;
    int32_t speed;     // 칸/초 — CREATE 의 speed 와 같은 단위

    MSG_S2C_ACTOR_SPEED() : header{ sizeof(*this), TYPE }, actorId(0), speed(0) {}
};

static_assert(sizeof(MSG_S2C_ACTOR_SPEED) == 12, "ACTOR_SPEED 는 12B (proto.js 와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::S2C_ACTOR_SPEED) == 1049, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");

//==================================================
// 파티 (USE_PARTY)
//==================================================
// 규칙(10-17 사용자 결정) — 최대 8명 · 받는 사람은 늘 수락해야 들어간다 · 파티원이 부른 사람은 파티장 승인을 먼저 거친다 ·
//   파티 밖 사람의 가입 신청은 파티장이 수락하면 바로 들어간다(신청이 곧 본인 동의) · 끊겨도 파티에 남는다(오프라인 — 월드 서버가 캐릭터 번호로 든다) · 저장하지 않는다.
//   규칙의 몸은 월드 서버 CPartySystem(WorldServer/PartySystem.h) — 여기는 와이어만.
//   ★ 캐릭터에 이름이 없다 — 사람은 번호(actorId)와 머리 위 글자·색(CREATE 와 같은 값)으로만 가리킨다. 글자는 62종이라 겹칠 수 있다.
//   ★ 부하 더미도 받을 수 있다 — 사람이 더미를 눌러 초대하면 더미에게 S2C_PARTY_ASK 가 간다. 더미에 S2C 다섯을 다 등록할 것(DummyClient.cpp).
constexpr int PARTY_MAX_MEMBERS = 8;   // 사용자 결정 값(10-16) — S2C_PARTY_INFO 의 줄 수 상한이기도 하다

// 받은 요청의 종류 — 무엇에 답하는지. ★ 값이 와이어에 실린다 — 끝(COUNT 앞)에만 붙인다. WebClient/proto.js 에 같은 순서로 옮겨 둔다.
enum class PartyAskKind : uint8_t
{
    INVITE,    // from 이 나를 파티에 초대했다 — 수락하면 들어간다(from 이 파티가 없었으면 from 이 파티장인 새 파티). about = 추천한 파티원(없으면 0)
    APPLY,     // from 이 우리 파티에 가입을 신청했다(받는 사람 = 파티장) — 수락하면 from 이 바로 들어간다
    SUGGEST,   // 파티원 from 이 about 을 초대하자고 한다(받는 사람 = 파티장) — 수락하면 about 에게 INVITE 가 간다
    COUNT
};

// 알림 번호 — 내 요청이 갔나 · 왜 안 갔나 · 무슨 일이 일어났나. 웹이 번호로 한글 한 줄을 고른다(live.html).
//   ★ 값이 와이어에 실린다 — 끝(COUNT 앞)에만 붙인다. WebClient/proto.js 에 같은 순서로 옮겨 둔다.
//   S2C_PARTY_ASK_END 의 사유도 이 번호다(EXPIRED · CANCELLED).
enum class PartyNotice : uint8_t
{
    // ★ 아래 주석의 actorId 는 S2C_PARTY_NOTICE 의 who(관련 사람)를 가리킨다 — 다른 존 서버 사람이면 who.actorId 는 0 이고 who.characterId 로 가린다
    // 보냄 — 내 요청이 상대에게 갔다(actorId = 받는 사람: 초대면 대상 · 신청이면 그 파티장 · 추천이면 내 파티장)
    //   추천을 파티장이 승인하면 추천한 사람에게 SENT_INVITE(actorId = 초대받은 사람)가 간다
    SENT_INVITE,
    SENT_APPLY,
    SENT_SUGGEST,
    // 거절 — 내 요청이 안 갔다(아무것도 안 바뀐다)
    NO_TARGET,       // 그런 사람이 내 화면(주변 9섹터)에 없다 — 몬스터를 골라도 여기다
    SELF,            // 나 자신
    SAME_PARTY,      // 이미 같은 파티다
    BOTH_IN_PARTY,   // 나도 상대도 파티에 있다(다른 파티)
    FULL,            // 파티가 꽉 찼다(PARTY_MAX_MEMBERS)
    NOT_LEADER,      // 파티장만 할 수 있다
    NOT_IN_PARTY,    // 내가 파티에 없다
    NOT_MEMBER,      // 대상이 우리 파티원이 아니다
    TARGET_BUSY,     // 받을 사람이 다른 요청에 답하는 중이다(받은 요청은 한 번에 하나)
    SELF_BUSY,       // 내가 보낸 요청이 아직 답을 기다린다(보낸 요청도 한 번에 하나)
    NO_REQUEST,      // 답한 요청이 없다(이미 끝났거나 내 것이 아니다)
    // 결과 — 요청·파티에 일어난 일
    DECLINED,        // actorId 가 거절했다
    EXPIRED,         // 시간이 지났다(WorldServer/PartySystem.h ASK_TIMEOUT_MS) · 월드 서버가 끊겨 요청이 사라졌다
    CANCELLED,       // 요청이 무효가 됐다(보낸·받은 사람이 나감 · 그새 처지가 바뀜)
    JOINED,          // actorId 가 파티에 들어왔다(본인이면 내가 들어갔다)
    LEFT,            // actorId 가 나갔다(끊김은 나감이 아니다 — 오프라인으로 남는다)
    KICKED,          // actorId 가 내보내졌다(본인이면 내가 내보내졌다)
    LEADER,          // actorId 가 파티장이 됐다
    DISBANDED,       // 파티가 해산됐다(파티장이 해산 · 한 명만 남음)
    // 방 들어가기 거절 — 파티장이 방 맵(파티 전용 방) 포털을 썼을 때 파티장에게(actorId = 막는 파티원). 아무도 안 옮겨진다.
    //   파티가 없거나 파티장이 아니면 위 NOT_IN_PARTY · NOT_LEADER 를 그대로 쓴다. 방 번호가 다 찼으면 S2C_ZONE_CHANGE_FAIL 1 이다
    ROOM_NOT_GATHERED, // actorId 가 다른 존(다른 맵 · 같은 맵 다른 채널)에 있다 — 전원이 파티장과 같은 존이어야 같이 들어간다
    ROOM_DEAD,         // actorId 가 쓰러져 있다
    ROOM_LOCKED,       // actorId 가 그 방 맵의 다시 들어가기 잠금 중이다(보상을 받은 뒤 MapTable.csv lockoutSec 동안)
    // 월드 서버 연결이 없어 파티를 바꿀 수 없다(UseServerLink=0 · [World] 없음 · 끊김 · 복원 중). 있던 파티는 사본으로 계속 돈다
    NO_WORLD,
    COUNT
};

// 사람 하나를 가리키는 구조체 — 캐릭터 번호·액터 번호·글자·색·레벨·이름(30B, pack(1))
//   파티의 열쇠는 characterId 다. actorId 는 존 서버마다 따로 세서(CSessionHub::AllocActorId) 받는 사람과 같은 존 서버일 때만 채운다(아니면 0)
//   이름은 파티창·요청 창이 다른 맵 사람도 그려야 해서 여기에 싣는다 — 시야 패킷(S2C_ACTOR_NAME)으로는 시야 밖 사람의 이름을 모른다.
//   이름이 없는 사람(소유 표에 없는 옛 행 · 더미)은 이름 칸이 전부 0 이고 웹은 글자 한 자로 보여 준다.
struct PartyPerson
{
    int64_t characterId;  // 0 = 없음
    int32_t actorId;      // 0 = 없음 · 다른 존 서버 사람
    uint8_t displayChar;  // CREATE 의 displayChar 와 같은 값
    uint8_t colorIndex;   // CREATE 의 colorIndex 와 같은 값
    int32_t level;
    ChatChar name[CHAR_NAME_MAX_LEN];   // 6칸을 다 쓰면 끝 표시 0 이 없다 — 글자 수는 앞에서 세어 0 까지(CharacterName.h)
};

// 파티원 한 줄 — 파티창이 그리는 것(45B, pack(1)). 맵이 달라도 온다(파티는 존을 넘는다).
//   ★ 늘리면 S2C_PARTY_INFO 의 보폭이 바뀐다 — proto.js PARTY_MEMBER_BYTES 를 같은 커밋에서 고칠 것(가변 묶음 엔트리 규칙, 위 전투 절 머리말).
struct PartyMemberEntry
{
    PartyPerson who;
    int32_t     hp;
    int32_t     maxHp;
    int32_t     mapId;   // 지금 있는 맵(MapTable.csv)
    uint16_t    visibleChannel;   // 보이는 채널 번호(ChannelNumber::ToVisible) — 방 맵과 오프라인은 0
    uint8_t     online;           // 1 = 접속 중 · 0 = 오프라인(파티에는 남아 있다)
};

// C2S: 이 사람과 파티 — 화면에서 누른 캐릭터. 서버가 두 사람의 처지로 셋 중 하나를 보낸다(PartyAskKind · 결과는 S2C_PARTY_NOTICE SENT_*)
struct MSG_C2S_PARTY_REQUEST
{
    static constexpr MsgType TYPE = MsgType::C2S_PARTY_REQUEST;
    MsgHeader header;
    int32_t   targetId;   // 누른 액터 번호
};

// C2S: 받은 요청에 답한다
struct MSG_C2S_PARTY_ANSWER
{
    static constexpr MsgType TYPE = MsgType::C2S_PARTY_ANSWER;
    MsgHeader header;
    uint32_t  requestId;  // S2C_PARTY_ASK 의 번호 그대로
    uint8_t   accept;     // 1 = 수락 · 0 = 거절
};

// C2S: 파티에서 나간다 — 몸 없음. 파티장이 나가면 가입 순서 다음 사람이 파티장, 한 명만 남으면 해산
struct MSG_C2S_PARTY_LEAVE
{
    static constexpr MsgType TYPE = MsgType::C2S_PARTY_LEAVE;
    MsgHeader header;
};

// C2S: 이 파티원을 내보낸다(파티장만) — 맵이 달라도 된다
struct MSG_C2S_PARTY_KICK
{
    static constexpr MsgType TYPE = MsgType::C2S_PARTY_KICK;
    MsgHeader header;
    int64_t   targetCharacterId;   // 파티 창의 줄 — 다른 존 서버 파티원 · 오프라인 파티원도 지정한다
};

// C2S: 이 파티원에게 파티장을 넘긴다(파티장만)
struct MSG_C2S_PARTY_LEADER
{
    static constexpr MsgType TYPE = MsgType::C2S_PARTY_LEADER;
    MsgHeader header;
    int64_t   targetCharacterId;   // 파티 창의 줄 — 오프라인 파티원이면 TARGET_BUSY 다
};

// C2S: 파티를 해산한다(파티장만) — 몸 없음
struct MSG_C2S_PARTY_DISBAND
{
    static constexpr MsgType TYPE = MsgType::C2S_PARTY_DISBAND;
    MsgHeader header;
};

// S2C: 답할 요청이 왔다 — 받는 사람에게만. 답은 C2S_PARTY_ANSWER(requestId).
//   remainMs 가 지나면 서버가 S2C_PARTY_ASK_END(EXPIRED)로 닫는다 — 클라는 남은 초를 그리기만 한다.
struct MSG_S2C_PARTY_ASK
{
    static constexpr MsgType TYPE = MsgType::S2C_PARTY_ASK;
    MsgHeader   header;
    uint32_t    requestId;
    uint8_t     kind;       // PartyAskKind
    PartyPerson from;       // 요청을 만든 사람(초대한 사람 · 신청한 사람 · 추천한 파티원)
    PartyPerson about;      // SUGGEST = 초대하자는 사람 · INVITE = 추천한 파티원(없으면 actorId 0) · APPLY = 없음(0)
    uint32_t    remainMs;

    MSG_S2C_PARTY_ASK() : header{ sizeof(*this), TYPE }, requestId(0), kind(0), from{}, about{}, remainMs(0) {}
};

// S2C: 그 요청이 무효가 됐다 — 받는 사람에게만(창을 닫는다). 받은 사람이 답해서 끝난 요청에는 안 온다
struct MSG_S2C_PARTY_ASK_END
{
    static constexpr MsgType TYPE = MsgType::S2C_PARTY_ASK_END;
    MsgHeader header;
    uint32_t  requestId;
    uint8_t   reason;     // PartyNotice — EXPIRED · CANCELLED

    MSG_S2C_PARTY_ASK_END() : header{ sizeof(*this), TYPE }, requestId(0), reason(0) {}
};

// S2C: 알림 한 줄 — 본인에게만. 뜻은 PartyNotice 주석
struct MSG_S2C_PARTY_NOTICE
{
    static constexpr MsgType TYPE = MsgType::S2C_PARTY_NOTICE;
    MsgHeader header;
    uint8_t     code;     // PartyNotice
    PartyPerson who;      // 관련 사람(없으면 전부 0) — 이름을 실어 웹이 화면 밖 사람도 부른다

    MSG_S2C_PARTY_NOTICE() : header{ sizeof(*this), TYPE }, code(0), who{} {}
};

// S2C: 파티 전체 — 가입·탈퇴·내보냄·넘기기·해산 때 파티원 전원에게(빠진 사람에게도 한 장 — count 0 · partyId 0 = 파티 없음).
//   가변 길이 — 와이어에는 header + partyId + leaderId + count + PartyMemberEntry × count 만 실린다(가입 순서).
//   ★ 부하 더미는 파티에 들 일이 없지만(답을 안 한다) 전례대로 최소 크기를 등록한다.
struct MSG_S2C_PARTY_INFO
{
    static constexpr MsgType TYPE = MsgType::S2C_PARTY_INFO;
    MsgHeader        header;
    int32_t          partyId;    // 0 = 파티 없음
    int64_t          leaderCharacterId;   // 파티장 캐릭터 번호
    uint8_t          count;
    PartyMemberEntry entries[PARTY_MAX_MEMBERS];

    MSG_S2C_PARTY_INFO() : header{ sizeof(*this), TYPE }, partyId(0), leaderCharacterId(0), count(0), entries{} {}
};

// S2C: 파티원 한 명의 체력·최대 체력·레벨·맵이 바뀜 — 파티원 전원에게(본인 줄도 온다). 서버가 0.5초마다 지난번 보낸 값과 견줘 바뀐 줄만 보낸다.
struct MSG_S2C_PARTY_MEMBER
{
    static constexpr MsgType TYPE = MsgType::S2C_PARTY_MEMBER;
    MsgHeader        header;
    PartyMemberEntry entry;

    MSG_S2C_PARTY_MEMBER() : header{ sizeof(*this), TYPE }, entry{} {}
};

static_assert(sizeof(PartyPerson)           == 30, "PartyPerson 은 30B (proto.js 와 맞출 것)");
static_assert(sizeof(PartyMemberEntry)      == 45, "PartyMemberEntry 는 45B (proto.js PARTY_MEMBER_BYTES 와 맞출 것)");
static_assert(sizeof(MSG_C2S_PARTY_REQUEST) == 8,  "C2S_PARTY_REQUEST 는 8B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_C2S_PARTY_ANSWER)  == 9,  "C2S_PARTY_ANSWER 는 9B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_C2S_PARTY_LEAVE)   == 4,  "C2S_PARTY_LEAVE 는 헤더뿐");
static_assert(sizeof(MSG_C2S_PARTY_KICK)    == 12, "C2S_PARTY_KICK 은 12B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_C2S_PARTY_LEADER)  == 12, "C2S_PARTY_LEADER 는 12B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_C2S_PARTY_DISBAND) == 4,  "C2S_PARTY_DISBAND 는 헤더뿐");
static_assert(sizeof(MSG_S2C_PARTY_ASK)     == 73, "PARTY_ASK 는 73B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_PARTY_ASK_END) == 9,  "PARTY_ASK_END 는 9B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_PARTY_NOTICE)  == 35, "PARTY_NOTICE 는 35B (proto.js 와 맞출 것)");
static_assert(offsetof(MSG_S2C_PARTY_INFO, entries) == 17, "PARTY_INFO 머리는 17B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_PARTY_INFO)    == 17 + 45 * PARTY_MAX_MEMBERS, "PARTY_INFO 는 머리 17B + 45B x 인원");
static_assert(sizeof(MSG_S2C_PARTY_MEMBER)  == 49, "PARTY_MEMBER 는 49B (proto.js 와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::C2S_PARTY_REQUEST) == 1050, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::S2C_PARTY_MEMBER)  == 1060, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");

//==================================================
// 상점 (USE_SHOP) · 돈 (USE_INVENTORY) — npc-shop-plan.md 4판
//==================================================
//   말 걸기(인사·메뉴)는 웹이 등장 때 받은 defId 로 NPC 표(NpcTable.csv)를 찾아 혼자 연다 — 판정할 것이 없어 서버 왕복이 없다.
//   사고팔기는 요청마다 서버가 처음부터 다시 본다 — 서버는 「상점을 열었다」는 상태를 안 든다(멀어지면 다음 요청이 NOT_IN_REACH).
//   성공 알림은 따로 없다 — 칸 패킷(S2C_INVENTORY_SLOT)과 돈 패킷(S2C_MONEY)이 결과다(물약 쓰기·줍기와 같은 꼴).

// 사고팔기 거절 사유 — 확인 순서는 사기·팔기마다 다르다(CShopSystem · 플랜 「흐름」). ★ 값이 와이어에 실린다 — 끝(COUNT 앞)에만 붙인다.
enum class ShopFail : uint8_t
{
    DEAD,              // 쓰러져 있다
    NO_NPC,            // 주변에 그 번호의 캐릭터가 없다 · NPC 가 아니다(말 걸기 칸 없음) · 상점이 없는 NPC
    NOT_IN_REACH,      // 그 NPC 가 있지만 손이 안 닿는다(반경 밖)
    NOT_SOLD_HERE,     // 사기 — 그 상점이 이 물건을 안 판다(표에 없는 번호 포함)
    NOT_BOUGHT_HERE,   // 팔기 — 그 상점이 이 물건을 안 사들인다
    BAD_SLOT,          // 팔기 — 빈 칸 · 착용 칸 · 칸 번호 범위 밖
    BAD_COUNT,         // 개수가 1..한도 밖(사기 = 그 물건 maxStack · 팔기 = 그 칸 개수)
    NOT_ENOUGH_MONEY,  // 사기 — 값 × 개수가 가진 돈보다 많다
    BAG_FULL,          // 사기 — 가방 그 탭에 다 안 들어간다(아무것도 안 바뀐다)
    MONEY_FULL,        // 팔기 — 받으면 들 수 있는 돈(1억)을 넘는다(아무것도 안 바뀐다)
    IN_TRADE,          // 팔기 — 거래창에 올린 칸 — ★ 끝에 붙였지만 서버는 BAD_SLOT 바로 뒤에 본다(서버 ShopReject 순서 · ShopSystem.h)
    ITEM_CHANGED,      // 팔기 — 그 칸의 아이템이 요청의 itemId 와 다르다 — ★ 끝에 붙였지만 서버는 BAD_SLOT 바로 뒤 · IN_TRADE 앞에 본다
    COUNT
};

// C2S: 사기 — 이 NPC(액터 번호)의 상점에서 이 물건을 count 개
struct MSG_C2S_SHOP_BUY
{
    static constexpr MsgType TYPE = MsgType::C2S_SHOP_BUY;
    MsgHeader header;
    int32_t   npcActorId;   // 등장 엔트리의 playerId(NPC 의 액터 번호) — NPC 표 번호(defId)가 아니다
    int32_t   itemId;       // Run/bin/ItemTable.csv
    int32_t   count;
};

// C2S: 팔기 — 이 NPC 의 상점에 이 가방 칸(INV_TAB_RANGES 의 칸 번호)의 물건을 count 개
struct MSG_C2S_SHOP_SELL
{
    static constexpr MsgType TYPE = MsgType::C2S_SHOP_SELL;
    MsgHeader header;
    int32_t   npcActorId;
    uint16_t  slot;
    int32_t   count;
    int32_t   itemId;   // 그 칸에 있다고 보는 아이템(MSG_C2S_USE_ITEM 위 주석)
};

// S2C: 사고팔기 거절
struct MSG_S2C_SHOP_FAIL
{
    static constexpr MsgType TYPE = MsgType::S2C_SHOP_FAIL;
    MsgHeader header;
    uint8_t   reason;   // ShopFail

    MSG_S2C_SHOP_FAIL() : header{ sizeof(*this), TYPE }, reason(0) {}
};

// S2C: 가진 돈 — 최종값(증감이 아니라 두 번 와도 같다). 입장 때 가방 전체(S2C_INVENTORY) 바로 뒤 한 장 · 돈이 바뀐 내보내기마다
//   ★ 부하 더미도 입장 때 이 한 장을 반드시 받는다 — 더미의 크기 표(DummyClient::GetPacketSize)에 없으면 전원이 접속하자마자 끊긴다.
struct MSG_S2C_MONEY
{
    static constexpr MsgType TYPE = MsgType::S2C_MONEY;
    MsgHeader header;
    int64_t   money;

    MSG_S2C_MONEY() : header{ sizeof(*this), TYPE }, money(0) {}
};

static_assert(sizeof(MSG_C2S_SHOP_BUY)  == 16, "C2S_SHOP_BUY 는 16B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_C2S_SHOP_SELL) == 18, "C2S_SHOP_SELL 은 18B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_SHOP_FAIL) == 5,  "SHOP_FAIL 은 5B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_MONEY)     == 12, "MONEY 는 12B (proto.js 와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::C2S_SHOP_BUY) == 1061, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::S2C_MONEY)    == 1064, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");

//==================================================
// 거래 (USE_TRADE) — trade-plan.md
//==================================================
// 규칙(10-26 사용자 결정) — 마을·사냥터에서만(파티 방 안 됨) · 가방 칸 최대 TRADE_MAX_ITEMS + 돈 · 「교환하기」 한 버튼 · 누른 사람 쪽만 닫힘(더 못 올림) · 상대는 닫기 전까지 계속 올린다 ·
//   둘 다 눌러야 성사 · 올린 것은 못 뺀다(같은 칸 두 번 · 개수 줄이기 · 돈 깎기 없음 — 돈은 「더할 액수」로만 받는다).
//   그래서 내가 누른 뒤 상대가 할 수 있는 건 더 올리기뿐이다 — 내가 본 것보다 덜 받는 일이 없다. 잘못 올렸으면 취소하고 다시.
//   규칙의 몸은 서버 CTradeSystem(TradeSystem.h) — 여기는 와이어만. 사람은 번호(actorId)와 글자·색·이름으로 가리킨다(파티 절 PartyPerson).
//   ★ 부하 더미·콘솔 클라도 받을 수 있다 — 웹 사람이 그 캐릭터를 눌러 신청하면 S2C_TRADE_ASK 가, 시간이 지나면 S2C_TRADE_ASK_END 가 간다.
//     둘 다 S2C 다섯을 다 등록할 것(DummyClient.cpp · GameClient/ClientNetwork.cpp).
constexpr int TRADE_MAX_ITEMS = 20;   // 사용자 결정 값(10-26) — 가방 한 탭 칸 수와 같다(웹이 같은 칸 배치를 쓴다). S2C_TRADE_STATE 의 줄 수 상한이기도 하다

// 요청 거절 사유 (S2C_TRADE_FAIL — 본인). ★ 값이 와이어에 실린다 — 끝(COUNT 앞)에만 붙인다. WebClient/proto.js 에 같은 순서로 옮겨 둔다.
enum class TradeFail : uint8_t
{
    NO_TARGET,         // 신청 — 그런 사람이 내 화면(주변 섹터)에 없다 · 사람이 아니다(몬스터·NPC)
    SELF,              // 신청 — 나 자신
    NOT_IN_REACH,      // 신청·수락 — 손이 안 닿는다(서버 TradeSystem.h TRADE_REACH)
    DEAD,              // 내가 쓰러져 있다
    TARGET_DEAD,       // 상대가 쓰러져 있다
    TARGET_BUSY,       // 상대가 거래 중이거나 다른 신청을 주고받는 중이다
    SELF_BUSY,         // 내가 거래 중이거나 보낸·받은 신청이 아직 답을 기다린다
    NO_REQUEST,        // 수락·거절 — 답할 신청이 없다(이미 끝났거나 내 것이 아니다)
    NOT_IN_TRADE,      // 올리기·돈·교환하기 — 거래창이 없다
    CLOSED,            // 올리기·돈·교환하기 — 내 쪽은 이미 닫았다(교환하기를 눌렀다)
    BAD_SLOT,          // 올리기 — 빈 칸 · 착용 칸(900~) · 칸 번호 범위 밖
    ALREADY_OFFERED,   // 올리기 — 이미 올린 칸(같은 칸은 한 번만 — 더 얹기도 안 된다)
    NOT_TRADABLE,      // 올리기 — 거래할 수 없는 물건(ItemTable.csv trade 0)
    BAD_COUNT,         // 올리기 — 개수가 1..그 칸 개수 밖 · 돈 — 더할 액수가 1 미만
    ITEMS_FULL,        // 올리기 — 이미 TRADE_MAX_ITEMS 칸을 올렸다
    NOT_ENOUGH_MONEY,  // 돈 — 더할 액수가 쓸 수 있는 돈(가진 돈 − 이미 올린 돈)보다 많다
    NOT_HERE,          // 신청 — 이 맵에서는 거래할 수 없다(마을·사냥터만 — 파티 방 안 됨 · 10-26 사용자 결정)
    ITEM_CHANGED,      // 올리기 — 그 칸의 아이템이 요청의 itemId 와 다르다 — ★ 끝에 붙였지만 서버는 BAD_SLOT 바로 뒤에 본다(TradeSystem.cpp Offer)
    COUNT
};

// 신청·거래가 끝난 사유 (S2C_TRADE_END — 두 사람 · S2C_TRADE_ASK_END — 받는 사람). ★ 값이 와이어에 실린다 — 끝(COUNT 앞)에만 붙인다.
//   맞바꾸기에서 나는 실패(NOT_IN_REACH 아래 다섯)는 「아무것도 안 바뀌었다」 — 빼기가 없어 창을 열어 둬도 고칠 길이 없으므로 거래를 끝낸다.
enum class TradeEnd : uint8_t
{
    DONE,          // 맞바꿨다
    CANCELLED,     // actorId 가 그만뒀다(거래창 취소 · 보낸 신청 거두기)
    DECLINED,      // actorId 가 신청을 거절했다 (신청한 사람에게)
    EXPIRED,       // 신청에 답이 없어 시간이 지났다
    LEFT,          // actorId 가 존에서 빠졌다(끊김 · 맵 이동)
    DEAD,          // actorId 가 쓰러졌다
    NOT_IN_REACH,  // 둘 다 눌렀을 때 손이 안 닿았다
    BAG_FULL,      // actorId 의 가방에 받을 것이 다 안 들어간다
    MONEY_FULL,    // actorId 가 받으면 들 수 있는 돈(1억)을 넘는다
    CHANGED,       // 올린 칸이 그새 바뀌었다 — 잠근 칸이라 있으면 안 된다(서버 결함 신호 · 로그 ERROR)
    SAVE_DELAY,    // 두 사람 저장이 밀려 맞바꾸지 못했다(서버 TradeSystem.h TRADE_SAVE_WAIT_FRAMES)
    COUNT
};

// 거래창 한쪽 (230B, pack(1)) — 올린 순서대로 count 줄(그 뒤 줄은 0). 칸 한 줄은 가방 칸과 같은 꼴(InventoryEntry —
//   slot = 그 사람 가방의 칸 번호 · 웹은 내 쪽 칸 번호로 가방 그림에 「올림」 표시를 하고 상대 쪽 칸 번호는 안 쓴다).
struct TradeSide
{
    int64_t        money;     // 올린 돈(합)
    uint8_t        closed;    // 1 = 교환하기를 눌렀다(더 못 올림)
    uint8_t        count;     // items 중 쓰는 줄 수(0 ~ TRADE_MAX_ITEMS)
    InventoryEntry items[TRADE_MAX_ITEMS];
};

// C2S: 이 사람과 거래하자 — 화면에서 누른 캐릭터
struct MSG_C2S_TRADE_REQUEST
{
    static constexpr MsgType TYPE = MsgType::C2S_TRADE_REQUEST;
    MsgHeader header;
    int32_t   targetId;   // 누른 액터 번호
};

// C2S: 받은 신청에 답한다
struct MSG_C2S_TRADE_ANSWER
{
    static constexpr MsgType TYPE = MsgType::C2S_TRADE_ANSWER;
    MsgHeader header;
    uint32_t  requestId;  // S2C_TRADE_ASK 의 번호 그대로
    uint8_t   accept;     // 1 = 수락 · 0 = 거절
};

// C2S: 이 가방 칸(INV_TAB_RANGES 의 칸 번호)의 물건을 count 개 올린다 — 같은 칸은 한 번만
struct MSG_C2S_TRADE_OFFER
{
    static constexpr MsgType TYPE = MsgType::C2S_TRADE_OFFER;
    MsgHeader header;
    uint16_t  slot;
    int32_t   count;
    int32_t   itemId;   // 그 칸에 있다고 보는 아이템(MSG_C2S_USE_ITEM 위 주석)
};

// C2S: 거래창의 돈에 amount 를 더한다 — 증가분이다(최종값이 아니다 · 깎는 길이 없다)
struct MSG_C2S_TRADE_MONEY
{
    static constexpr MsgType TYPE = MsgType::C2S_TRADE_MONEY;
    MsgHeader header;
    int64_t   amount;
};

// C2S: 「교환하기」 — 몸 없음. 내 쪽이 닫힌다(되돌리기 없음 — 그만두려면 취소)
struct MSG_C2S_TRADE_COMMIT
{
    static constexpr MsgType TYPE = MsgType::C2S_TRADE_COMMIT;
    MsgHeader header;
};

// C2S: 그만둔다 — 몸 없음. 거래창이 있으면 거래를, 없으면 내가 보낸 신청을 거둔다
struct MSG_C2S_TRADE_CANCEL
{
    static constexpr MsgType TYPE = MsgType::C2S_TRADE_CANCEL;
    MsgHeader header;
};

// S2C: 거래 신청이 왔다 — 받는 사람에게만. 답은 C2S_TRADE_ANSWER(requestId).
//   remainMs 가 지나면 서버가 S2C_TRADE_ASK_END(EXPIRED)로 닫는다 — 클라는 남은 초를 그리기만 한다(파티 신청과 같은 꼴).
struct MSG_S2C_TRADE_ASK
{
    static constexpr MsgType TYPE = MsgType::S2C_TRADE_ASK;
    MsgHeader   header;
    uint32_t    requestId;
    PartyPerson from;       // 신청한 사람
    uint32_t    remainMs;

    MSG_S2C_TRADE_ASK() : header{ sizeof(*this), TYPE }, requestId(0), from{}, remainMs(0) {}
};

// S2C: 그 신청이 무효가 됐다 — 받는 사람에게만(창을 닫는다). 받은 사람이 답해서 끝난 신청에는 안 온다
struct MSG_S2C_TRADE_ASK_END
{
    static constexpr MsgType TYPE = MsgType::S2C_TRADE_ASK_END;
    MsgHeader header;
    uint32_t  requestId;
    uint8_t   reason;     // TradeEnd — EXPIRED · CANCELLED · LEFT · DEAD

    MSG_S2C_TRADE_ASK_END() : header{ sizeof(*this), TYPE }, requestId(0), reason(0) {}
};

// S2C: 거래창 전체 — 최종값(두 번 와도 같다). 열릴 때 · 올리기·돈·교환하기마다 두 사람에게(각자 mine = 자기 쪽).
//   고정 길이 — 줄 수가 적어도 TRADE_MAX_ITEMS 줄을 다 싣는다(450B · 바뀔 때만 가서 가변으로 줄일 값이 작다).
struct MSG_S2C_TRADE_STATE
{
    static constexpr MsgType TYPE = MsgType::S2C_TRADE_STATE;
    MsgHeader   header;
    uint32_t    tradeId;    // 이 거래창의 번호(서버가 매김 · 0 은 안 씀) — 웹이 새 창인지 가른다
    PartyPerson partner;    // 상대
    TradeSide   mine;
    TradeSide   theirs;

    MSG_S2C_TRADE_STATE() : header{ sizeof(*this), TYPE }, tradeId(0), partner{}, mine{}, theirs{} {}
};

// S2C: 신청·거래가 끝났다 — 거래창이 있었으면 두 사람에게, 신청 단계면 신청한 사람에게(DECLINED · EXPIRED · CANCELLED · LEFT · DEAD)
struct MSG_S2C_TRADE_END
{
    static constexpr MsgType TYPE = MsgType::S2C_TRADE_END;
    MsgHeader header;
    uint8_t   reason;     // TradeEnd
    int32_t   actorId;    // 끝낸 사람(DONE 이면 상대 · 없으면 0)

    MSG_S2C_TRADE_END() : header{ sizeof(*this), TYPE }, reason(0), actorId(0) {}
};

// S2C: 요청 거절 — 본인에게만. 아무것도 안 바뀌었다
struct MSG_S2C_TRADE_FAIL
{
    static constexpr MsgType TYPE = MsgType::S2C_TRADE_FAIL;
    MsgHeader header;
    uint8_t   reason;     // TradeFail

    MSG_S2C_TRADE_FAIL() : header{ sizeof(*this), TYPE }, reason(0) {}
};

static_assert(sizeof(TradeSide)              == 230, "TradeSide 는 230B (proto.js TRADE_SIDE_BYTES 와 맞출 것)");
static_assert(sizeof(MSG_C2S_TRADE_REQUEST)  == 8,   "C2S_TRADE_REQUEST 는 8B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_C2S_TRADE_ANSWER)   == 9,   "C2S_TRADE_ANSWER 는 9B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_C2S_TRADE_OFFER)    == 14,  "C2S_TRADE_OFFER 는 14B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_C2S_TRADE_MONEY)    == 12,  "C2S_TRADE_MONEY 는 12B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_C2S_TRADE_COMMIT)   == 4,   "C2S_TRADE_COMMIT 은 헤더뿐");
static_assert(sizeof(MSG_C2S_TRADE_CANCEL)   == 4,   "C2S_TRADE_CANCEL 은 헤더뿐");
static_assert(sizeof(MSG_S2C_TRADE_ASK)      == 42,  "TRADE_ASK 는 42B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_TRADE_ASK_END)  == 9,   "TRADE_ASK_END 는 9B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_TRADE_STATE)    == 498, "TRADE_STATE 는 498B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_TRADE_END)      == 9,   "TRADE_END 는 9B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_TRADE_FAIL)     == 5,   "TRADE_FAIL 은 5B (proto.js 와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::C2S_TRADE_REQUEST) == 1065, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::S2C_TRADE_FAIL)    == 1075, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");

//==================================================
// 겉모습 (USE_EQUIP) — 남의 화면에 그릴 것(attack-motion-plan.md 3판)
//==================================================
// 등장 패킷(CreatePlayerEntry)에 싣지 않고 따로 보내는 까닭 — 등장은 누구에게나 필요한 것(번호·자리·방향·종류·체력)만 담는다.
//   겉모습은 컨텐츠마다 칸이 는다(무기 → 옷 · 직업 …). 등장에 넣으면 모든 등장이 커지고(겉모습 없는 부하 더미까지)
//   한 묶음에 담기는 인원(CREATE_PLAYER_BATCH_MAX_ENTRIES)이 준다 — 무기 2B 만 더해도 묶음이 패킷 상한에 꼭 찬다(44 × 33 + 6 = 1,458).
//   ★ 칸은 이 묶음에 늘린다 — 부위마다 패킷 종류를 새로 만들지 않는다(받는 쪽 등록이 이번 한 번으로 끝나게).
// 언제 오나 — ① 남이 내 화면에 나타날 때 그 CREATE 바로 뒤(같은 송신 큐라 순서대로 닿는다) — 겉모습이 하나라도 있을 때만(맨몸이면 안 온다)
//             ② 그 사람이 끼우거나 벗은 뒤 주변에(본인 빼고 — 본인은 가방 칸 패킷으로 안다). 벗어서 맨몸이 돼도 온다(0 으로)
//             ③ 그 사람이 직업을 고른 순간 주변에(본인 빼고 — 본인은 S2C_MY_JOB 으로 안다 · JobHandler.cpp)
//   직업도 칸이라 직업이 있으면 맨손이어도 ①이 온다 — DB 행에 직업이 있는 부하 더미끼리도 오간다(사냥터 조각 10)
//   받는 쪽은 모르는 액터 번호면 버린다 — 등장보다 먼저 닿아도 등장 뒤에 다시 오는 값(①)이 맞다.
//   맨몸 = 모든 칸 0. 본인 겉모습은 안 온다(무기는 가방 900 칸이 있고, 몸은 처음 입장 때 S2C_MY_LOOK 한 장으로 안다).
// 몸 겉모습 — 고른 외형 번호(LookTable.csv). 캐릭터 서버의 만들기에서 정해져 존에서는 안 바뀐다 · 존은 표 번호를 판정하지 않고 옮기기만 한다.
//   6B 인 까닭 — 지금 부위 5개 + 빈자리 1. 칸을 늘려도 ActorLook · S2C_MY_LOOK 두 곳의 크기 단언이 알려 준다.
struct BodyLook
{
    uint8_t gender;     // 0 = 외형 없음(소유 표에 없는 옛 행 · 더미) — 웹은 지금까지처럼 해시로 고른 조합을 그린다
    uint8_t skin;
    uint8_t hair;
    uint8_t top;
    uint8_t bottom;
    uint8_t reserved;   // 언제나 0
};
static_assert(sizeof(BodyLook) == 6, "BodyLook 은 6B (proto.js readBody 와 맞출 것)");

struct ActorLook
{
    uint16_t weaponItemId;   // 끼운 무기 아이템 번호(ItemTable.csv) · 0 = 맨손. 무엇으로 그리나는 아이템 표 look 칸(웹) — 서버는 번호만
    BodyLook body;           // 고른 몸 겉모습 · gender 0 = 없음
    uint16_t jobId;          // 직업 번호(JobTable.csv · S2C_MY_JOB 과 같은 번호) · 0 = 아직 안 고름. 웹이 직업마다 다른 몸 그림을 고른다(baram-hunt-plan.md 조각 9·10)
};
static_assert(sizeof(ActorLook) == 10, "ActorLook 은 10B (proto.js readLook 과 맞출 것)");

struct MSG_S2C_ACTOR_LOOK
{
    static constexpr MsgType TYPE = MsgType::S2C_ACTOR_LOOK;
    MsgHeader header;
    int32_t   actorId;
    ActorLook look;

    MSG_S2C_ACTOR_LOOK() : header{ sizeof(*this), TYPE }, actorId(0), look{} {}
};
static_assert(sizeof(MSG_S2C_ACTOR_LOOK) == 18, "ACTOR_LOOK 은 18B (proto.js 와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::S2C_ACTOR_LOOK) == 1076, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");

//==================================================
// 직업 (토글 없음 — 직업 표·캐릭터 칸도 토글이 없다 · job-fx-master-plan.md)
//==================================================
// 직업 번호 = Run/bin/JobTable.csv 의 jobId. 0 = 아직 안 고름 — 웹이 고르는 창을 띄운다.
// 고르기는 한 번뿐이다. 거절 패킷을 따로 두지 않는다 — 서버가 언제나 MY_JOB 으로 지금 값을 돌려주므로(이미 고른 캐릭터 · 없는 번호 · 쓰러진 채)
//   클라는 받은 값으로 화면을 맞추면 된다. 거절 사유는 지표(mmo_job_choose_total)에 남는다.
struct MSG_C2S_CHOOSE_JOB
{
    static constexpr MsgType TYPE = MsgType::C2S_CHOOSE_JOB;
    MsgHeader header;
    uint16_t  jobId;

    MSG_C2S_CHOOSE_JOB() : header{ sizeof(*this), TYPE }, jobId(0) {}
};

// 내 직업 — 본인에게만. 입장 때 한 장 + 고르기 요청의 답으로 한 장 + 운영자 /job 으로 바꿨을 때 한 장(0 이면 웹이 고르기 창을 다시 띄운다). 기술 막대는 웹이 이 값과 스킬 표의 job 칸으로 고른다.
//   ★ 입장 때 반드시 오므로 부하 더미에 등록이 빠지면 전원이 접속하자마자 떨어진다(MY_STATS 와 같은 함정).
struct MSG_S2C_MY_JOB
{
    static constexpr MsgType TYPE = MsgType::S2C_MY_JOB;
    MsgHeader header;
    uint16_t  jobId;

    MSG_S2C_MY_JOB() : header{ sizeof(*this), TYPE }, jobId(0) {}
};
static_assert(sizeof(MSG_C2S_CHOOSE_JOB) == 6, "C2S_CHOOSE_JOB 은 6B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_MY_JOB)     == 6, "MY_JOB 은 6B (proto.js 와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::S2C_MY_JOB) == 1078, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");

//==================================================
// 기술 효과 대상 (USE_SKILL)
//==================================================
// 대상마다 한 장 — 대상 주변에(본인 포함). 와이어 순서 = S2C_SKILL_CAST → 이 장들 → (틱 끝) 체력·마력.
//   왜 — 피해 기술은 DAMAGE 의 때린 쪽으로 대상을 안다. 회복·속박·수호는 DAMAGE 가 없어 웹이 그림을 어디에 띄울지 모른다.
//   자기에게만 거는 버프(target self)는 안 보낸다 — SKILL_CAST 가 곧 대상을 말한다.
//   ★ 사람이 곁에서 쓰면 더미도 받는다 — 등록이 빠지면 근처 더미가 전부 떨어진다(SKILL_CAST 와 같은 함정).
struct MSG_S2C_SKILL_EFFECT
{
    static constexpr MsgType TYPE = MsgType::S2C_SKILL_EFFECT;
    MsgHeader header;
    int32_t   casterId;
    int32_t   targetId;
    uint16_t  skillId;

    MSG_S2C_SKILL_EFFECT() : header{ sizeof(*this), TYPE }, casterId(0), targetId(0), skillId(0) {}
};
static_assert(sizeof(MSG_S2C_SKILL_EFFECT) == 14, "SKILL_EFFECT 는 14B (proto.js 와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::S2C_SKILL_EFFECT) == 1079, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");

//==================================================
// 이름 · 몸 겉모습 (토글 없음 — 값은 정식 입장으로 들어온 캐릭터만 있다)
//==================================================
// 이름도 등장 패킷에 안 싣는다 — 까닭은 겉모습 절과 같다(묶음이 패킷 상한에 꼭 차 있다 · 더미 바이트가 그대로여야 한다).
//   남의 이름 = 등장 → 겉모습 → 이름 순서로 같은 송신 큐에 넣는다. 이름이 없는 사람에게는 안 보낸다.
//   ★ 사람이 곁에 나타나면 더미도 받는다 — 등록이 빠지면 근처 더미가 전부 떨어진다(ACTOR_LOOK 과 같은 함정).
//   내 이름·내 몸은 처음 입장 때 한 번뿐이다(존 이동 때 안 온다) — 받는 쪽은 존 이동을 넘어 들고 있을 것.
struct MSG_S2C_MY_NAME
{
    static constexpr MsgType TYPE = MsgType::S2C_MY_NAME;
    MsgHeader header;
    ChatChar  name[CHAR_NAME_MAX_LEN];

    MSG_S2C_MY_NAME() : header{ sizeof(*this), TYPE }, name{} {}
};

struct MSG_S2C_ACTOR_NAME
{
    static constexpr MsgType TYPE = MsgType::S2C_ACTOR_NAME;
    MsgHeader header;
    int32_t   actorId;
    ChatChar  name[CHAR_NAME_MAX_LEN];

    MSG_S2C_ACTOR_NAME() : header{ sizeof(*this), TYPE }, actorId(0), name{} {}
};

struct MSG_S2C_MY_LOOK
{
    static constexpr MsgType TYPE = MsgType::S2C_MY_LOOK;
    MsgHeader header;
    BodyLook  body;

    MSG_S2C_MY_LOOK() : header{ sizeof(*this), TYPE }, body{} {}
};
static_assert(sizeof(MSG_S2C_MY_NAME)    == 16, "MY_NAME 은 16B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_ACTOR_NAME) == 20, "ACTOR_NAME 은 20B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_MY_LOOK)    == 10, "MY_LOOK 은 10B (proto.js 와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::S2C_MY_NAME) == 1080, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::S2C_MY_LOOK) == 1082, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");

//==================================================
// 우편 (USE_MAIL) — mail-plan.md
//==================================================
// 탭 둘 — 계정 우편(운영자가 계정에 준다 · accountdb · 계정 서버가 읽고 쓴다) · 캐릭터 우편(플레이어끼리 · gamedb · 존 서버가 읽고 쓴다).
//   규칙의 몸은 서버 CMailSystem(MailSystem.h) — 여기는 와이어만. 존 서버는 우편 목록을 메모리에 두지 않는다 — 요청마다 DB 에서 읽는다.
//   글자 칸은 UTF-16(ChatChar) 고정 칸이고 글자가 끝난 뒤 칸은 전부 0 이다. 칸 수 = 글자 수 상한(maxlength 와 같은 단위 · 대리쌍은 2칸).
//   ★ 부하 더미는 개발용 입장으로 들어와 우편이 전부 거절되고 입장 때 수도 안 온다. 그래도 S2C 넷을 다 등록할 것(전례 · DummyClient.cpp · GameClient/ClientNetwork.cpp).
constexpr int MAIL_MAX_ITEMS = 8;     // 첨부 칸 상한 — 사용자 결정(11-05)
constexpr int MAIL_TITLE_MAX = 20;    // 제목 칸 — 사용자 결정(11-05). 1자 이상 · 줄바꿈 안 됨
constexpr int MAIL_BODY_MAX  = 200;   // 본문 칸 — 사용자 결정(11-05). 비어도 됨 · 줄바꿈은 1자로 센다(11-10)
constexpr int MAIL_LIST_PAGE = 10;    // 목록 한 장의 줄 수 — 머리 8B + 138B × 10 = 1,388B 가 패킷 상한 1,458B 안에 든다
constexpr int MAIL_LIST_MAX  = 100;   // 한 번에 보여 주는 통 수 — 계정 우편을 받을 때 50통 상한을 안 봐서 50 을 넘을 수 있다

// tab 칸 값
enum class MailTab : uint8_t
{
    CHARACTER,   // 캐릭터 우편(오른쪽 탭)
    ACCOUNT,     // 계정 우편(왼쪽 탭 · 창을 열면 이 탭)
    COUNT
};

// S2C_MAIL_RESULT 의 action — 무엇의 결과인가
enum class MailAction : uint8_t
{
    LIST,
    READ,
    SEND,
    TAKE,        // 캐릭터 우편 받기
    ACC_TAKE,    // 계정 우편 받기
    ERASE,       // 캐릭터 우편 지우기 — DELETE 는 윈도 헤더의 매크로라 안 쓴다
    ACC_ERASE,   // 계정 우편 지우기
    RESUME,      // 입장 때 이어서 끝낸 계정 우편 받기(앞선 시도가 「받는 중」으로 남았던 것)
    COUNT
};

// 결과 · 거절 사유. ★ 값이 와이어에 실린다 — 끝(COUNT 앞)에만 붙인다. WebClient/proto.js 에 같은 순서로 옮겨 둔다.
//   거절이면 아무것도 안 바뀌었다(받기의 BAG_FULL 이면 우편이 그대로 남는다).
enum class MailResult : uint8_t
{
    OK,
    BUSY,              // 앞 우편 동작이 진행 중 · 거래 신청이나 거래창 · 거래 저장(짝 고리)이 아직 · DB 잡 큐 가득
    NOT_HERE,          // 파티 방 — 우편은 마을 · 사냥터에서만(거래와 같은 규칙)
    DEAD,              // 쓰러져 있다
    NO_CHARACTER,      // 개발용 입장(캐릭터 번호 · 이름이 없다)
    DB_ERROR,          // DB 실패
    BAD_NAME,          // 받는 이름이 이름 글자 규칙에 어긋난다
    BAD_TEXT,          // 제목이 비었거나 공백뿐 · 제어 문자 · 깨진 글자(홀로 남은 대리쌍) · 글자가 끝난 뒤 칸에 값
    BAD_MONEY,         // 돈이 0 미만이거나 상한 초과
    BAD_SLOT,          // 칸 수 초과 · 범위 밖 · 착용 칸 · 빈 칸 · 같은 칸 두 번
    BAD_COUNT,         // 개수가 1 ~ 그 칸 개수 밖
    NOT_TRADABLE,      // 거래할 수 없는 아이템(ItemTable.csv trade 0)
    NOT_ENOUGH_MONEY,  // 돈 + 수수료가 쓸 수 있는 돈보다 많다
    NO_TARGET,         // 그런 이름의 캐릭터가 없다
    SELF,              // 나 자신 — 같은 계정의 다른 캐릭터에게는 보낼 수 있다
    TARGET_DELETED,    // 지움 표시된 캐릭터
    TARGET_FULL,       // 받는 사람의 우편함이 가득 찼다(안 받고 안 지운 우편 수)
    BAG_CHANGED,       // 첨부할 칸이 바뀌었다 — 보낼 때 이미 다른 아이템(요청의 itemId 와 다름)이거나, 이름 찾기 왕복 사이에 바뀌었다
    GONE,              // 없음 · 이미 받음 · 기한 지남 · 지움
    NO_ATTACH,         // 글만 있는 우편의 받기(버튼이 흐려 보통은 안 온다)
    CANNOT_DELETE,     // 지우기 — 첨부가 남았거나 받는 중이거나 이미 없다
    ITEM_UNKNOWN,      // 아이템 표에 없는 첨부 · 첨부 바이트 깨짐 — 우편은 남는다
    BAG_FULL,          // 가방이 모자란다 — 우편은 남는다
    MONEY_FULL,        // 받으면 들 수 있는 돈을 넘는다 — 우편은 남는다
    ACC_OFFLINE,       // 계정 우편 — 월드 서버 연결이 없다(UseServerLink=0 포함)
    ACC_TIMEOUT,       // 계정 우편 — 시한 안에 답을 못 받았다(처리 중일 수 있다 — 다시 열면 이어진다)
    OTHER_CHARACTER,   // 계정 우편 — 다른 캐릭터가 받는 중이다(name 에 그 이름 · 그 캐릭터로 들어가면 이어진다)
    ENHANCED,          // 강화된 장비는 우편으로 못 보냄 — 보낼 때 이미 강화됨 · 이름을 찾는 왕복 사이에 강화됨(첨부 형식에 단계 자리가 없다 · 12-16 장비 강화)
    COUNT
};

// S2C_MAIL_COUNT 의 known
enum class MailCountKind : uint8_t
{
    UNKNOWN,   // 못 읽었다(계정 서버가 꺼져 있다 등) — 웹은 표시를 비워 둔다. 0 을 「없음」으로 읽지 않게
    EXACT,     // count 가 정확한 수다
    ARRIVED,   // 새 우편 한 통이 왔다(world-server-plan 7단계 신호) — 웹은 count 를 안 보고 그 탭의 수에 1 을 더한다
    COUNT
};

// 첨부 한 칸 (보내기 — 내 가방 칸 번호와 보낼 개수)
struct MailSendSlot
{
    uint16_t slot;    // INV_TAB_RANGES 의 칸 번호
    int32_t  count;   // 1 ~ 그 칸 개수(일부만 보내기 됨)
    int32_t  itemId;  // 그 칸에 있다고 보는 아이템(MSG_C2S_USE_ITEM 위 주석 · 다르면 BAG_CHANGED)
};

// 첨부 한 칸 (목록 — 아이템 번호와 개수)
struct MailItemEntry
{
    int32_t itemId;   // ItemTable.csv
    int32_t count;
};

// 목록 한 줄 = 본문만 뺀 전부 — 줄을 누르면 첨부를 다시 안 묻는다
struct MailLine
{
    int64_t       mailId;
    int64_t       money;
    ChatChar      fromName[CHAR_NAME_MAX_LEN];   // 보낸 사람 — 비면 운영자(계정 우편 · 계정 우편에서 온 줄)
    ChatChar      title[MAIL_TITLE_MAX];
    uint32_t      remainSec;   // 기한까지 남은 초 — DB 가 계산한다(클라 시계와 무관). 「받는 중」은 기한과 무관해 0 일 수 있다
    uint8_t       flags;       // MAIL_LINE_READ · MAIL_LINE_CLAIMING
    uint8_t       itemCount;   // items 중 쓰는 줄 수(0 ~ MAIL_MAX_ITEMS)
    MailItemEntry items[MAIL_MAX_ITEMS];
};
constexpr uint8_t MAIL_LINE_READ     = 0x01;   // 읽었다
constexpr uint8_t MAIL_LINE_CLAIMING = 0x02;   // 계정 우편 — 받는 중(앞선 받기가 안 끝났다)

// C2S: 이 탭의 목록 — 답은 S2C_MAIL_LIST 여러 장(first 로 시작 · more 0 으로 끝)
struct MSG_C2S_MAIL_LIST
{
    static constexpr MsgType TYPE = MsgType::C2S_MAIL_LIST;
    MsgHeader header;
    uint8_t   tab;   // MailTab

    MSG_C2S_MAIL_LIST() : header{ sizeof(*this), TYPE }, tab(0) {}
};

// C2S: 이 우편의 본문 — 답은 S2C_MAIL_BODY(없으면 S2C_MAIL_RESULT(READ, GONE))
struct MSG_C2S_MAIL_READ
{
    static constexpr MsgType TYPE = MsgType::C2S_MAIL_READ;
    MsgHeader header;
    uint8_t   tab;
    int64_t   mailId;

    MSG_C2S_MAIL_READ() : header{ sizeof(*this), TYPE }, tab(0), mailId(0) {}
};

// C2S: 캐릭터 우편 보내기 — 답은 S2C_MAIL_RESULT(SEND). 결과는 DB 확정 뒤에 온다(칸 · 돈은 먼저 줄어 보인다)
struct MSG_C2S_MAIL_SEND
{
    static constexpr MsgType TYPE = MsgType::C2S_MAIL_SEND;
    MsgHeader    header;
    ChatChar     toName[CHAR_NAME_MAX_LEN];
    ChatChar     title[MAIL_TITLE_MAX];
    ChatChar     body[MAIL_BODY_MAX];
    int64_t      money;       // 보낼 돈(수수료는 따로 뗀다)
    uint8_t      itemCount;   // items 중 쓰는 줄 수(0 ~ MAIL_MAX_ITEMS)
    MailSendSlot items[MAIL_MAX_ITEMS];

    MSG_C2S_MAIL_SEND() : header{ sizeof(*this), TYPE }, toName{}, title{}, body{}, money(0), itemCount(0), items{} {}
};

// C2S: 캐릭터 우편 받기 · 계정 우편 받기 — 답은 S2C_MAIL_RESULT(TAKE · ACC_TAKE)
struct MSG_C2S_MAIL_TAKE
{
    static constexpr MsgType TYPE = MsgType::C2S_MAIL_TAKE;
    MsgHeader header;
    int64_t   mailId;

    MSG_C2S_MAIL_TAKE() : header{ sizeof(*this), TYPE }, mailId(0) {}
};

struct MSG_C2S_ACCMAIL_TAKE
{
    static constexpr MsgType TYPE = MsgType::C2S_ACCMAIL_TAKE;
    MsgHeader header;
    int64_t   mailId;

    MSG_C2S_ACCMAIL_TAKE() : header{ sizeof(*this), TYPE }, mailId(0) {}
};

// C2S: 지우기 — 답은 S2C_MAIL_RESULT(ERASE · ACC_ERASE)
struct MSG_C2S_MAIL_DELETE
{
    static constexpr MsgType TYPE = MsgType::C2S_MAIL_DELETE;
    MsgHeader header;
    uint8_t   tab;
    int64_t   mailId;

    MSG_C2S_MAIL_DELETE() : header{ sizeof(*this), TYPE }, tab(0), mailId(0) {}
};

// S2C: 목록 한 장 — 가변 길이(머리 8B + MailLine × count). first 1 이면 웹이 그 탭 목록을 비우고, more 0 이면 마지막 장이다
struct MSG_S2C_MAIL_LIST
{
    static constexpr MsgType TYPE = MsgType::S2C_MAIL_LIST;
    MsgHeader header;
    uint8_t   tab;
    uint8_t   first;
    uint8_t   more;
    uint8_t   count;
    MailLine  lines[MAIL_LIST_PAGE];

    MSG_S2C_MAIL_LIST() : header{ sizeof(*this), TYPE }, tab(0), first(0), more(0), count(0), lines{} {}
};

// S2C: 본문 한 통 — 웹은 기억해 두고 같은 우편을 다시 눌러도 왕복하지 않는다
struct MSG_S2C_MAIL_BODY
{
    static constexpr MsgType TYPE = MsgType::S2C_MAIL_BODY;
    MsgHeader header;
    uint8_t   tab;
    int64_t   mailId;
    ChatChar  body[MAIL_BODY_MAX];

    MSG_S2C_MAIL_BODY() : header{ sizeof(*this), TYPE }, tab(0), mailId(0), body{} {}
};

// S2C: 동작 결과 — 본인에게만. name = OTHER_CHARACTER 일 때 받는 중인 캐릭터의 이름(그 밖엔 비어 있다)
struct MSG_S2C_MAIL_RESULT
{
    static constexpr MsgType TYPE = MsgType::S2C_MAIL_RESULT;
    MsgHeader header;
    uint8_t   action;   // MailAction
    uint8_t   result;   // MailResult
    int64_t   mailId;   // 받기 · 지우기 · 읽기의 대상(웹이 그 줄을 목록에서 뺀다) · 없으면 0
    ChatChar  name[CHAR_NAME_MAX_LEN];

    MSG_S2C_MAIL_RESULT() : header{ sizeof(*this), TYPE }, action(0), result(0), mailId(0), name{} {}
};

// S2C: 붉은 수 — 입장 때 탭마다 한 장. 수 = 안 읽었거나 아이템 · 돈을 아직 안 받은 우편(두 탭 같은 기준 · 11-11)
struct MSG_S2C_MAIL_COUNT
{
    static constexpr MsgType TYPE = MsgType::S2C_MAIL_COUNT;
    MsgHeader header;
    uint8_t   tab;
    uint8_t   known;   // MailCountKind
    uint16_t  count;

    MSG_S2C_MAIL_COUNT() : header{ sizeof(*this), TYPE }, tab(0), known(0), count(0) {}
};

static_assert(sizeof(MailSendSlot)         == 10,   "MailSendSlot 은 10B (proto.js 와 맞출 것)");
static_assert(sizeof(MailItemEntry)        == 8,    "MailItemEntry 는 8B (proto.js 와 맞출 것)");
static_assert(sizeof(MailLine)             == 138,  "MailLine 은 138B (proto.js MAIL_LINE_BYTES 와 맞출 것)");
static_assert(sizeof(MSG_C2S_MAIL_LIST)    == 5,    "C2S_MAIL_LIST 는 5B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_C2S_MAIL_READ)    == 13,   "C2S_MAIL_READ 는 13B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_C2S_MAIL_SEND)    == 545,  "C2S_MAIL_SEND 는 545B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_C2S_MAIL_TAKE)    == 12,   "C2S_MAIL_TAKE 는 12B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_C2S_ACCMAIL_TAKE) == 12,   "C2S_ACCMAIL_TAKE 는 12B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_C2S_MAIL_DELETE)  == 13,   "C2S_MAIL_DELETE 는 13B (proto.js 와 맞출 것)");
static_assert(offsetof(MSG_S2C_MAIL_LIST, lines) == 8, "MAIL_LIST 머리는 8B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_MAIL_LIST)    == 1388, "MAIL_LIST 는 머리 8B + 138B x 10 (패킷 상한 1,458B 안)");
static_assert(sizeof(MSG_S2C_MAIL_BODY)    == 413,  "MAIL_BODY 는 413B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_MAIL_RESULT)  == 26,   "MAIL_RESULT 는 26B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_MAIL_COUNT)   == 8,    "MAIL_COUNT 는 8B (proto.js 와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::C2S_MAIL_LIST)  == 1083, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::S2C_MAIL_COUNT) == 1092, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");

// ──────────────────────────────────────────
// 채널 목록 · 다른 존 서버로 채널 바꾸기(world-server-plan.md 5.7)
// ──────────────────────────────────────────

// 목록 줄 상한 — (1458 − 머리 14) ÷ 6 = 240. 존 서버 두 대의 채널(구간 100씩)을 다 담고 남는다
constexpr int32_t CHANNEL_LIST_MAX = 240;
constexpr int32_t CHANNEL_WS_ADDR_BYTES = 64;   // 존 서버 웹 주소 칸 — LINK_WS_ADDR_BYTES 와 같아야 한다

// C2S: 이 맵의 채널 목록을 달라 — 답은 S2C_CHANNEL_LIST
struct MSG_C2S_CHANNEL_LIST_REQ
{
    static constexpr MsgType TYPE = MsgType::C2S_CHANNEL_LIST_REQ;
    MsgHeader header;
    int32_t   mapId;

    MSG_C2S_CHANNEL_LIST_REQ() : header{ sizeof(*this), TYPE }, mapId(0) {}
};

struct ChannelListEntry
{
    int32_t  visibleNo;   // 보이는 채널 번호(ChannelNumber.h)
    uint16_t players;     // 인원 — 이번 화면은 안 쓴다(혼잡도 표시는 웹만 고치면 된다)
};

// S2C: 채널 목록 — 가변 길이(header + zoneServerId + channelBlock + count + 줄 × count). 방 맵이면 0줄이다.
//   zoneServerId · channelBlock 은 웹이 화면 위 줄에 같은 번호를 쓰고, 고른 번호가 이 존 서버인지 가르는 데 쓴다
struct MSG_S2C_CHANNEL_LIST
{
    static constexpr MsgType TYPE = MsgType::S2C_CHANNEL_LIST;
    MsgHeader        header;
    int32_t          zoneServerId;
    int32_t          channelBlock;
    uint16_t         count;
    ChannelListEntry entries[CHANNEL_LIST_MAX];

    MSG_S2C_CHANNEL_LIST() : header{ sizeof(*this), TYPE }, zoneServerId(0), channelBlock(0), count(0), entries{} {}
};

// C2S: 다른 존 서버의 채널로 바꾸기 — 같은 존 서버면 C2S_ZONE_CHANGE 를 쓴다
struct MSG_C2S_CHANNEL_MOVE_REQ
{
    static constexpr MsgType TYPE = MsgType::C2S_CHANNEL_MOVE_REQ;
    MsgHeader header;
    int32_t   visibleNo;

    MSG_C2S_CHANNEL_MOVE_REQ() : header{ sizeof(*this), TYPE }, visibleNo(0) {}
};

// S2C: 이 주소로 입장 번호를 들고 다시 접속하라 — 받으면 웹이 지금 연결을 닫는다
struct MSG_S2C_CHANNEL_MOVE
{
    static constexpr MsgType TYPE = MsgType::S2C_CHANNEL_MOVE;
    MsgHeader header;
    char      wsAddr[CHANNEL_WS_ADDR_BYTES];
    char      enterCode[ENTER_TICKET_MAX_LEN];

    MSG_S2C_CHANNEL_MOVE() : header{ sizeof(*this), TYPE }, wsAddr{}, enterCode{} {}
};

static_assert(sizeof(MSG_C2S_CHANNEL_LIST_REQ) == 8, "CHANNEL_LIST_REQ 는 8B (proto.js 와 맞출 것)");
static_assert(sizeof(ChannelListEntry) == 6, "ChannelListEntry 는 6B (proto.js 와 맞출 것)");
static_assert(offsetof(MSG_S2C_CHANNEL_LIST, entries) == 14, "CHANNEL_LIST 머리는 14B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_CHANNEL_LIST) == 14 + 6 * CHANNEL_LIST_MAX, "CHANNEL_LIST 는 머리 14B + 6B x 줄 수");
static_assert(sizeof(MSG_C2S_CHANNEL_MOVE_REQ) == 8, "CHANNEL_MOVE_REQ 는 8B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_CHANNEL_MOVE) == 132, "CHANNEL_MOVE 는 132B (proto.js 와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::C2S_CHANNEL_LIST_REQ) == 1093, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::S2C_CHANNEL_MOVE) == 1096, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");

//==================================================
// 퀘스트 (USE_QUEST) — baram-quest-plan.md 3 · 4절
//==================================================
//   퀘스트는 번호(questId — Run/bin/QuestTable.csv)로 가리킨다. 이름 · 목표 · 대사는 웹이 같은 표를 읽어 그린다 — 와이어에 글이 없다.
//   받기 · 완료는 요청마다 서버가 처음부터 다시 본다 — 서버는 「NPC 창을 열었다」는 상태를 안 든다(멀어지면 다음 요청이 NOT_IN_REACH · 상점과 같은 꼴).
//   성공 알림은 따로 없다 — S2C_QUEST_STATE 가 결과다(완료의 보상은 칸 패킷 · S2C_MONEY · 경험치 패킷이 따로 온다).

// 한 사람의 퀘스트 상태 — DB character_quest.state 와 같은 값(퀘스트 플랜 2-2). ★ 값이 와이어에 실린다 — 끝에만 붙인다.
enum class QuestState : uint8_t
{
    NONE,     // 안 받았다 · 포기했다 · 반복 퀘스트를 끝내 다시 받을 수 있다(doneCount 로 가른다)
    ACTIVE,   // 진행 중 — progress 가 센 수
    DONE,     // 한 번짜리를 끝냈다 — 다시 못 받는다
    COUNT
};

// 받기 · 완료 · 포기 거절 사유 — 확인 순서는 동작마다 다르다(퀘스트 플랜 3절 · 판정은 서버 CQuestSystem 이 맡는다 — 퀘스트 플랜 조각 3). ★ 값이 와이어에 실린다 — 끝(COUNT 앞)에만 붙인다.
enum class QuestFail : uint8_t
{
    DEAD,           // 쓰러져 있다
    NO_NPC,         // 주변에 그 번호의 캐릭터가 없다 · NPC 가 아니다(말 걸기 칸 없음)
    NOT_IN_REACH,   // 그 NPC 가 있지만 손이 안 닿는다(반경 밖 — 상점과 같은 반경)
    NOT_GIVER,      // 받기 = 이 NPC 가 주는 퀘스트가 아니다 · 완료 = 이 NPC 가 끝내는 퀘스트가 아니다(표에 없는 번호 포함)
    LEVEL,          // 받기 — 레벨이 minLevel 밑이다
    PREV,           // 받기 — 선행 퀘스트를 아직 안 끝냈다
    ALREADY,        // 받기 — 이미 진행 중이다 · 한 번짜리를 이미 끝냈다
    FULL,           // 받기 — 진행 중인 퀘스트가 상한(QUEST_MAX_ACTIVE)이다
    IN_TRADE,       // 완료 — 거래창이 열려 있다(모은 물건을 가방에서 빼야 한다 · 상점 팔기와 같은 까닭)
    NOT_ACTIVE,     // 완료 · 포기 — 진행 중인 퀘스트가 아니다
    NOT_DONE,       // 완료 — 잡을 몬스터를 다 못 셌다
    NO_ITEM,        // 완료 — 모을 물건이 가방에 다 없다
    COUNT
};

// 한 사람이 동시에 진행할 수 있는 퀘스트 수 — 추적 줄과 퀘스트 창이 한 화면에 들어오는 수(퀘스트 플랜 3절 1)
constexpr int32_t QUEST_MAX_ACTIVE = 10;
// 목표 칸 수 — 서버 QuestDef::MAX_GOALS · DB progress1~3 과 같아야 한다(늘리면 셋 다 바꾼다 · 퀘스트 플랜 2-1)
constexpr int32_t QUEST_GOAL_SLOTS = 3;

// C2S: 받기 — 이 NPC(액터 번호)에게서 이 퀘스트를
struct MSG_C2S_QUEST_ACCEPT
{
    static constexpr MsgType TYPE = MsgType::C2S_QUEST_ACCEPT;
    MsgHeader header;
    int32_t   npcActorId;   // 등장 엔트리의 playerId(NPC 의 액터 번호) — NPC 표 번호(defId)가 아니다
    uint16_t  questId;      // Run/bin/QuestTable.csv (1..CQuestTable::MAX_QUEST_ID)

    MSG_C2S_QUEST_ACCEPT() : header{ sizeof(*this), TYPE }, npcActorId(0), questId(0) {}
};

// C2S: 완료 — 이 NPC(끝내는 NPC)에게 이 퀘스트를. 말 전하기(TALK) 목표는 이 요청이 곧 「가서 말했다」다
struct MSG_C2S_QUEST_COMPLETE
{
    static constexpr MsgType TYPE = MsgType::C2S_QUEST_COMPLETE;
    MsgHeader header;
    int32_t   npcActorId;
    uint16_t  questId;

    MSG_C2S_QUEST_COMPLETE() : header{ sizeof(*this), TYPE }, npcActorId(0), questId(0) {}
};

// C2S: 포기 — 어디서든(NPC 없이 퀘스트 창에서)
struct MSG_C2S_QUEST_ABANDON
{
    static constexpr MsgType TYPE = MsgType::C2S_QUEST_ABANDON;
    MsgHeader header;
    uint16_t  questId;

    MSG_C2S_QUEST_ABANDON() : header{ sizeof(*this), TYPE }, questId(0) {}
};

// S2C: 이 퀘스트의 내 진행 — 최종값(증감이 아니라 두 번 와도 같다)
struct MSG_S2C_QUEST_STATE
{
    static constexpr MsgType TYPE = MsgType::S2C_QUEST_STATE;
    MsgHeader header;
    uint16_t  questId;
    uint8_t   state;                        // QuestState
    uint16_t  progress[QUEST_GOAL_SLOTS];   // 목표마다 센 수 — 목표 번호와 같은 칸(빈 목표는 0) · 상한은 목표 수(CQuestTable::MAX_GOAL_COUNT = u16 끝)
    uint16_t  doneCount;                    // 반복 퀘스트를 끝낸 횟수 — DB 는 INT 라 65535 에서 멈춰 싣는다

    MSG_S2C_QUEST_STATE() : header{ sizeof(*this), TYPE }, questId(0), state(0), progress{}, doneCount(0) {}
};

// S2C: 받기 · 완료 · 포기 거절
struct MSG_S2C_QUEST_FAIL
{
    static constexpr MsgType TYPE = MsgType::S2C_QUEST_FAIL;
    MsgHeader header;
    uint16_t  questId;   // 요청에 실려 온 번호 그대로(웹이 어느 줄의 거절인지 안다)
    uint8_t   reason;    // QuestFail

    MSG_S2C_QUEST_FAIL() : header{ sizeof(*this), TYPE }, questId(0), reason(0) {}
};

static_assert(sizeof(MSG_C2S_QUEST_ACCEPT)   == 10, "C2S_QUEST_ACCEPT 는 10B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_C2S_QUEST_COMPLETE) == 10, "C2S_QUEST_COMPLETE 는 10B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_C2S_QUEST_ABANDON)  == 6,  "C2S_QUEST_ABANDON 은 6B (proto.js 와 맞출 것)");
static_assert(offsetof(MSG_S2C_QUEST_STATE, progress) == 7, "QUEST_STATE 의 progress 는 7B 자리 (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_QUEST_STATE)    == 15, "QUEST_STATE 는 15B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_QUEST_FAIL)     == 7,  "QUEST_FAIL 은 7B (proto.js 와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::C2S_QUEST_ACCEPT) == 1097, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::S2C_QUEST_FAIL)   == 1101, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");

//==================================================
// 귓속말 (whisper-design.md)
//==================================================

constexpr int WHISPER_MAX_LEN = 100;   // 말 칸 글자 수 — 채팅 칸과 같은 짜임(고정 칸 · 끝 0 없이 꽉 찰 수 있다)

enum class WhisperDir : uint8_t
{
    RECEIVED = 0,   // 남이 나에게 — name = 보낸 사람
    SENT     = 1,   // 내가 남에게(보냄 확인) — name = 받는 사람
};

enum class WhisperFail : uint8_t
{
    NO_TARGET = 1,   // 그 이름으로 접속 중인 사람이 없다(없는 이름 · 나감)
    SELF      = 2,   // 나에게
    EMPTY     = 3,   // 말이 비었다(또는 이름이 비었다)
    NO_WORLD  = 4,   // 월드 서버와 끊겨 사람을 찾을 수 없다
};

// C2S: 이 이름에게 이 말을
struct MSG_C2S_WHISPER
{
    static constexpr MsgType TYPE = MsgType::C2S_WHISPER;
    MsgHeader header;
    ChatChar  toName[CHAR_NAME_MAX_LEN];
    ChatChar  message[WHISPER_MAX_LEN];

    MSG_C2S_WHISPER() : header{ sizeof(*this), TYPE }, toName{}, message{} {}
};

// S2C: 귓속말 한 줄 — 받는 사람에게는 RECEIVED, 보낸 사람에게는 SENT(채팅 창에 「→ 이름」 줄을 그리려고)
struct MSG_S2C_WHISPER
{
    static constexpr MsgType TYPE = MsgType::S2C_WHISPER;
    MsgHeader header;
    uint8_t   dir;                         // WhisperDir
    ChatChar  name[CHAR_NAME_MAX_LEN];
    ChatChar  message[WHISPER_MAX_LEN];

    MSG_S2C_WHISPER() : header{ sizeof(*this), TYPE }, dir(0), name{}, message{} {}
};

// S2C: 못 보냄 — 보낸 사람에게만
struct MSG_S2C_WHISPER_FAIL
{
    static constexpr MsgType TYPE = MsgType::S2C_WHISPER_FAIL;
    MsgHeader header;
    uint8_t   reason;                      // WhisperFail
    ChatChar  toName[CHAR_NAME_MAX_LEN];   // 보내려던 이름(웹이 「누구에게 못 보냈다」를 적는다)

    MSG_S2C_WHISPER_FAIL() : header{ sizeof(*this), TYPE }, reason(0), toName{} {}
};

static_assert(sizeof(MSG_C2S_WHISPER)      == 216, "C2S_WHISPER 는 머리 4B + 이름 12B + 말 200B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_WHISPER)      == 217, "S2C_WHISPER 는 머리 4B + 방향 1B + 이름 12B + 말 200B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_WHISPER_FAIL) == 17,  "S2C_WHISPER_FAIL 은 머리 4B + 사유 1B + 이름 12B (proto.js 와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::C2S_WHISPER)      == 1110, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::S2C_WHISPER_FAIL) == 1112, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");

//==================================================
// 아이템 버리기 (USE_DROP) — 가방 칸 → 내 발밑 땅. 땅에 놓인 뒤는 몬스터 드랍과 같은 땅 아이템이다(주인 없음 · 60초)
//==================================================

// 버리기 거절 사유 — 서버 판정 순서 그대로(겹치면 먼저 걸린 하나). 와이어 값 — 끝에만 붙인다
enum class DiscardFail : uint8_t
{
    DEAD          = 0,   // 쓰러져 있다
    BAD_SLOT      = 1,   // 칸 번호 범위 밖 · 착용 칸(900~ — 빼고 버린다) · 빈 칸
    IN_TRADE      = 2,   // 거래창에 올린 칸(가방이 잠갔다)
    NOT_DROPPABLE = 3,   // 거래 불가 아이템(땅에 놓으면 남이 주워 거래를 우회한다) · 표에서 사라진 번호
    BAD_COUNT     = 4,   // 개수가 1..그 칸 개수 밖
    ITEM_CHANGED  = 5,   // 그 칸의 아이템이 요청의 itemId 와 다르다 — ★ 끝에 붙였지만 서버는 BAD_SLOT 바로 뒤 · IN_TRADE 앞에 본다(ItemSystem.h DiscardReject)
    ENHANCED      = 6,   // 강화된 장비는 못 버림 — 땅 아이템이 단계를 못 싣는다(12-16 장비 강화). 서버는 NOT_DROPPABLE 바로 뒤에 본다
    COUNT
};

// C2S: 이 가방 칸에서 count 개를 내 발밑에 버린다
struct MSG_C2S_ITEM_DISCARD
{
    static constexpr MsgType TYPE = MsgType::C2S_ITEM_DISCARD;
    MsgHeader header;
    uint16_t  slot;    // 가방 칸 번호(INV_TAB_RANGES)
    int32_t   count;
    int32_t   itemId;  // 그 칸에 있다고 보는 아이템(MSG_C2S_USE_ITEM 위 주석)

    MSG_C2S_ITEM_DISCARD() : header{ sizeof(*this), TYPE }, slot(0), count(0), itemId(0) {}
};

// S2C: 버리기 거절 — 본인에게만. 아무것도 안 바뀌었다
struct MSG_S2C_ITEM_DISCARD_FAIL
{
    static constexpr MsgType TYPE = MsgType::S2C_ITEM_DISCARD_FAIL;
    MsgHeader header;
    uint16_t  slot;    // 요청에 실려 온 칸 번호 그대로
    uint8_t   reason;  // DiscardFail

    MSG_S2C_ITEM_DISCARD_FAIL() : header{ sizeof(*this), TYPE }, slot(0), reason(0) {}
};

static_assert(sizeof(MSG_C2S_ITEM_DISCARD)      == 14, "C2S_ITEM_DISCARD 는 머리 4B + 칸 2B + 개수 4B + 아이템 4B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_ITEM_DISCARD_FAIL) == 7,  "S2C_ITEM_DISCARD_FAIL 은 머리 4B + 칸 2B + 사유 1B (proto.js 와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::C2S_ITEM_DISCARD)      == 1120, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::S2C_ITEM_DISCARD_FAIL) == 1121, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");

//==================================================
// 창고 (USE_STORAGE) — phase2-c3-storage-design.md. 창고 NPC 앞에서 가방 ↔ 창고. 캐릭터마다 STORAGE_SLOTS 칸 · 맵을 옮겨도 · 다시 들어와도 남는다
//==================================================
//   창고 칸은 가방 · 착용과 같은 DB 테이블에 같은 열쇠(캐릭터, 칸)로 들어간다 — 칸 번호 구간만 다르다.
//   입장 때 전체 목록(S2C_INVENTORY)에는 안 실린다 — 열 때 S2C_STORAGE_LIST 로 간다. 칸이 바뀐 결과는 가방과 같은 S2C_INVENTORY_SLOT(칸 번호 500~)이다.
//   서버는 「창고를 열었다」는 상태를 안 든다 — 맡기기 · 찾기도 요청마다 NPC 를 처음부터 다시 본다(상점과 같은 꼴).
//   ★ WebClient/proto.js 에 같은 값을 옮겨 둔다.
constexpr uint16_t STORAGE_SLOT_FIRST = 500;   // 창고 칸 번호 = 500 ~ 500 + STORAGE_SLOTS - 1
constexpr int      STORAGE_SLOTS      = 20;

static_assert(STORAGE_SLOT_FIRST >= INV_TAB_RANGES[static_cast<unsigned>(InvTab::COUNT) - 1].firstSlot +
                                    INV_TAB_RANGES[static_cast<unsigned>(InvTab::COUNT) - 1].slotCount,
              "창고 칸 번호가 가방 탭 구간과 겹친다");
static_assert(STORAGE_SLOT_FIRST + STORAGE_SLOTS <= EQUIP_SLOT_FIRST, "창고 칸 번호가 착용 칸(900~)과 겹친다");
static_assert(STORAGE_SLOT_FIRST == 500 && STORAGE_SLOTS == 20, "창고 칸 500~519 (설계 3절 · proto.js 와 맞출 것)");

// 열기 · 맡기기 · 찾기 거절 사유 — 서버 판정 순서 그대로(겹치면 먼저 걸린 하나). NPC 셋은 상점(ShopFail)의 이름 · 순서를 따른다. 와이어 값 — 끝에만 붙인다
enum class StorageFail : uint8_t
{
    DEAD         = 0,   // 쓰러져 있다
    NO_NPC       = 1,   // 주변에 그 번호의 캐릭터가 없다 · NPC 가 아니다(말 걸기 칸 없음)
    NOT_IN_REACH = 2,   // 그 NPC 가 있지만 손이 안 닿는다(반경 밖)
    NOT_STORAGE  = 3,   // 창고지기가 아닌 NPC(NPC 표 storage 0)
    BAD_SLOT     = 4,   // 맡기기 — 가방 칸이 아니다(범위 밖 · 착용 칸 · 창고 칸) · 빈 칸 / 찾기 — 창고 칸이 아니다 · 빈 칸
    IN_TRADE     = 5,   // 맡기기 — 거래창에 올린 칸(가방이 잠갔다)
    BAD_COUNT    = 6,   // 개수가 1..그 칸 개수 밖
    STORAGE_FULL = 7,   // 맡기기 — 창고에 다 안 들어간다(같은 아이템 덜 찬 칸 + 빈 칸 · 일부만 맡기기 없음)
    BAG_FULL     = 8,   // 찾기 — 가방 그 탭에 다 안 들어간다(일부만 찾기 없음)
    ITEM_CHANGED = 9,   // 맡기기 · 찾기 — 그 칸의 아이템이 요청의 itemId 와 다르다 — ★ 끝에 붙였지만 서버는 BAD_SLOT 바로 뒤 · IN_TRADE 앞에 본다(StorageSystem.h)
    COUNT
};

// C2S: 이 NPC 의 창고를 연다 — 답은 S2C_STORAGE_LIST 한 장 또는 S2C_STORAGE_FAIL(칸 0)
struct MSG_C2S_STORAGE_OPEN
{
    static constexpr MsgType TYPE = MsgType::C2S_STORAGE_OPEN;
    MsgHeader header;
    int32_t   npcActorId;   // 등장 엔트리의 playerId(NPC 의 액터 번호) — NPC 표 번호(defId)가 아니다(MSG_C2S_SHOP_BUY 와 같은 꼴)

    MSG_C2S_STORAGE_OPEN() : header{ sizeof(*this), TYPE }, npcActorId(0) {}
};

// S2C: 내 창고 전체 — 열기의 답(본인).
//   가변 길이 — 와이어에는 header + count + InventoryEntry × count 만 실린다(빈 칸은 안 싣는다 · S2C_INVENTORY 와 같은 꼴).
//   ★ 빈 창고여도 한 장 간다(count 0). 실리지 않은 창고 칸은 비었다.
struct MSG_S2C_STORAGE_LIST
{
    static constexpr MsgType TYPE = MsgType::S2C_STORAGE_LIST;
    MsgHeader      header;
    uint16_t       count;
    InventoryEntry entries[STORAGE_SLOTS];   // slot = 창고 칸 번호(STORAGE_SLOT_FIRST~)

    MSG_S2C_STORAGE_LIST() : header{ sizeof(*this), TYPE }, count(0), entries{} {}
};

// C2S: 이 가방 칸에서 count 개를 창고에 맡긴다 — 자리는 서버가 고른다(같은 아이템 덜 찬 창고 칸부터 · 없으면 첫 빈 칸)
struct MSG_C2S_STORAGE_PUT
{
    static constexpr MsgType TYPE = MsgType::C2S_STORAGE_PUT;
    MsgHeader header;
    int32_t   npcActorId;
    uint16_t  slot;    // 가방 칸 번호(INV_TAB_RANGES)
    int32_t   count;
    int32_t   itemId;  // 그 칸에 있다고 보는 아이템(MSG_C2S_USE_ITEM 위 주석)

    MSG_C2S_STORAGE_PUT() : header{ sizeof(*this), TYPE }, npcActorId(0), slot(0), count(0), itemId(0) {}
};

// C2S: 이 창고 칸에서 count 개를 가방으로 찾는다 — 가방 자리는 서버가 고른다(줍기 · 사기와 같은 넣기)
struct MSG_C2S_STORAGE_TAKE
{
    static constexpr MsgType TYPE = MsgType::C2S_STORAGE_TAKE;
    MsgHeader header;
    int32_t   npcActorId;
    uint16_t  slot;    // 창고 칸 번호(STORAGE_SLOT_FIRST~)
    int32_t   count;
    int32_t   itemId;  // 그 창고 칸에 있다고 보는 아이템(MSG_C2S_USE_ITEM 위 주석)

    MSG_C2S_STORAGE_TAKE() : header{ sizeof(*this), TYPE }, npcActorId(0), slot(0), count(0), itemId(0) {}
};

// S2C: 열기 · 맡기기 · 찾기 거절 — 본인에게만. 아무것도 안 바뀌었다
struct MSG_S2C_STORAGE_FAIL
{
    static constexpr MsgType TYPE = MsgType::S2C_STORAGE_FAIL;
    MsgHeader header;
    uint16_t  slot;    // 요청에 실려 온 칸 번호 그대로(열기는 칸이 없어 0)
    uint8_t   reason;  // StorageFail

    MSG_S2C_STORAGE_FAIL() : header{ sizeof(*this), TYPE }, slot(0), reason(0) {}
};

static_assert(sizeof(MSG_C2S_STORAGE_OPEN) == 8,   "C2S_STORAGE_OPEN 은 머리 4B + NPC 액터 4B (proto.js 와 맞출 것)");
static_assert(offsetof(MSG_S2C_STORAGE_LIST, entries) == 6, "STORAGE_LIST 머리는 머리 4B + 개수 2B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_STORAGE_LIST) == 226, "S2C_STORAGE_LIST 는 머리 4B + 개수 2B + 칸 11B x 20 (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_C2S_STORAGE_PUT)  == 18,  "C2S_STORAGE_PUT 은 머리 4B + NPC 액터 4B + 칸 2B + 개수 4B + 아이템 4B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_C2S_STORAGE_TAKE) == 18,  "C2S_STORAGE_TAKE 는 머리 4B + NPC 액터 4B + 칸 2B + 개수 4B + 아이템 4B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_STORAGE_FAIL) == 7,   "S2C_STORAGE_FAIL 은 머리 4B + 칸 2B + 사유 1B (proto.js 와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::C2S_STORAGE_OPEN) == 1130, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::S2C_STORAGE_FAIL) == 1134, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");

//==================================================
// 가방 정리 (USE_INVENTORY) — 장비 · 소비 · 기타 탭마다 같은 아이템을 한 칸 한도까지 합치고, 아이템 번호 오름차순으로 앞 칸부터 채운다
//==================================================
//   순서와 합치기는 서버가 정한다(CInventory::SortTab) — 웹은 요청만 보내고 칸 패킷을 받아 그린다.
//   답 = 값이 달라진 칸마다 S2C_INVENTORY_SLOT 한 장(최종값). 이미 정리된 가방 · 빈 가방이면 한 장도 안 간다. 거절이 없어 실패 패킷도 없다.
//   거래창에 올린 칸은 제자리에 두고 나머지만 정리한다. 착용 칸 · 창고 칸은 안 건드린다.

// C2S: 가방을 정리한다 — 몸 없음(세 탭을 한 번에)
struct MSG_C2S_INVENTORY_SORT
{
    static constexpr MsgType TYPE = MsgType::C2S_INVENTORY_SORT;
    MsgHeader header;

    MSG_C2S_INVENTORY_SORT() : header{ sizeof(*this), TYPE } {}
};

static_assert(sizeof(MSG_C2S_INVENTORY_SORT) == 4, "C2S_INVENTORY_SORT 는 헤더뿐 (proto.js 와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::C2S_INVENTORY_SORT) == 1140, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");

//==================================================
// 장비 강화 (USE_ENHANCE) — 대장장이(NPC 표 enhance 1) 앞에서 돈을 내고 장비 한 칸을 +1. 확률로 성공 · 실패(12-16 장비 강화 설계)
//==================================================
//   비용 · 확률 · 단계별 공격력은 강화 표(Run/bin/EnhanceTable.csv · 서버 CEnhanceTable · 웹 serve.js /data/EnhanceTable.csv)가 정한다.
//   실패하면 낸 돈만 잃는다 — 단계와 아이템은 그대로다. 단계는 칸 상태의 일부라 칸 패킷 · 입장 목록 · 창고 목록 · 거래창에 같이 실린다(InventoryEntry).
//   한 요청의 답이 오는 차례:
//     성공 — 칸 패킷 한 장(새 단계) → S2C_MONEY → RESULT(SUCCESS). 착용 칸이었으면 그 틱 끝에 S2C_MY_STATS(CStatSync)
//     실패 — S2C_MONEY → RESULT(FAILED). 칸 패킷은 없다
//     거절 — RESULT(사유) 한 장뿐. 칸 · 돈 패킷은 없다
//   성공에도 결과 패킷을 따로 보내는 까닭 — 실패도 돈 패킷만 와서, 화면 · 봇 · 더미가 「끝났다 · 성공인가」를 가를 수 없다(우편 MailResult OK 와 같은 꼴).

constexpr int ENHANCE_LEVEL_CAP = 20;   // 단계 상한 — 와이어 u8 · 강화 표 줄 수 상한 · 불러오기가 받는 상한(웹 칸에 「+20」까지 들어간다)

// 강화 결과 — 값이 와이어에 실린다. 끝(COUNT 앞)에만 붙인다. 2 이상은 서버 판정 순서 그대로(겹치면 먼저 걸린 하나 · EnhanceSystem.h EnhanceReject)
enum class EnhanceResult : uint8_t
{
    SUCCESS          = 0,  // 돈을 냈고 단계 +1
    FAILED           = 1,  // 돈을 냈고 확률에 졌다 — 단계 · 아이템 그대로
    DEAD             = 2,  // 쓰러져 있다
    NO_NPC           = 3,  // 주변에 그 번호가 없다 · NPC 가 아니다
    NOT_IN_REACH     = 4,  // 그 NPC 의 손 닿는 범위 밖
    NOT_SMITH        = 5,  // 강화를 안 하는 NPC(NpcTable enhance 0)
    BAD_SLOT         = 6,  // 가방 칸 · 착용 칸이 아니다(범위 밖 · 창고 칸 500~) · 빈 칸
    ITEM_CHANGED     = 7,  // 그 칸 아이템 ≠ 요청 itemId
    LEVEL_CHANGED    = 8,  // 그 칸 단계 ≠ 요청 level(화면이 옛것 · 두 번 누름) — 돈을 안 뗀다
    NOT_EQUIP        = 9,  // 무기가 아니다(물약 칸 · 보호구 · 장신구 등 — 12-17 뜻을 넓힘 · 값 그대로)
    IN_TRADE         = 10, // 거래창에 올린 칸
    MAX_LEVEL        = 11, // 이미 표의 마지막 단계(또는 그 위)
    NOT_ENOUGH_MONEY = 12, // 비용 > 쓸 수 있는 돈(가진 돈 − 거래창에 잠근 돈)
    COUNT
};

// C2S: 이 NPC 앞에서 이 칸의 장비를 +1 강화한다
struct MSG_C2S_ITEM_ENHANCE
{
    static constexpr MsgType TYPE = MsgType::C2S_ITEM_ENHANCE;
    MsgHeader header;
    int32_t   npcActorId;   // @4 — 등장 엔트리의 playerId(NPC 표 번호 아님 · 상점 · 창고와 같은 꼴)
    uint16_t  slot;         // @8 — 가방 칸(0~ · 100~ · 200~) 또는 착용 칸 900
    int32_t   itemId;       // @10 — 그 칸에 있다고 보는 아이템(MSG_C2S_USE_ITEM 위 주석)
    uint8_t   level;        // @14 — 그 칸의 지금 단계라고 보는 값(같지 않으면 LEVEL_CHANGED — 돈을 안 뗀다 · 두 번 누름 막기)

    MSG_C2S_ITEM_ENHANCE() : header{ sizeof(*this), TYPE }, npcActorId(0), slot(0), itemId(0), level(0) {}
};

// S2C: 강화 결과 — 요청 하나에 반드시 한 장(본인)
struct MSG_S2C_ITEM_ENHANCE_RESULT
{
    static constexpr MsgType TYPE = MsgType::S2C_ITEM_ENHANCE_RESULT;
    MsgHeader header;
    uint16_t  slot;     // @4 — 요청의 칸 번호 그대로
    uint8_t   result;   // @6 — EnhanceResult
    uint8_t   level;    // @7 — 처리 뒤 그 칸의 단계. 칸 번호가 가방 · 착용 칸이고 찬 칸이면 그 칸 값, 아니면 0

    MSG_S2C_ITEM_ENHANCE_RESULT() : header{ sizeof(*this), TYPE }, slot(0), result(0), level(0) {}
};

static_assert(ENHANCE_LEVEL_CAP <= 255, "단계가 와이어 u8 에 들어가야 한다");
static_assert(sizeof(MSG_C2S_ITEM_ENHANCE) == 15, "C2S_ITEM_ENHANCE 는 머리 4B + NPC 액터 4B + 칸 2B + 아이템 4B + 단계 1B (proto.js 와 맞출 것)");
static_assert(offsetof(MSG_C2S_ITEM_ENHANCE, itemId) == 10 && offsetof(MSG_C2S_ITEM_ENHANCE, level) == 14, "C2S_ITEM_ENHANCE 칸 자리 (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_ITEM_ENHANCE_RESULT) == 8, "S2C_ITEM_ENHANCE_RESULT 는 머리 4B + 칸 2B + 결과 1B + 단계 1B (proto.js 와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::C2S_ITEM_ENHANCE)        == 1150, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::S2C_ITEM_ENHANCE_RESULT) == 1151, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");

//==================================================
// 친구 목록 (USE_FRIEND) — 12-16 친구 목록 설계
//==================================================
//   한쪽 목록 — 추가에는 상대 동의가 없다(내 목록은 나 혼자 정한다). 대신 접속 여부와 들어옴 · 나감 알림은 상대도 나를 추가했을 때만 보인다
//   (상대가 나를 추가한 것을 곧 동의로 본다 — 규칙은 월드 서버 WorldServer/FriendWatch.h). 상대가 나를 안 추가했으면 그 줄은 늘 「접속 안 함」이다.
//   「상대가 나를 추가했나」는 화면에 안 싣는다 — 그 값을 주면 상대가 접속한 동안에만 값이 바로잡혀 그 자체로 접속이 샌다(설계 0절).
//   목록은 DB(character_friend)에 남는다. 다른 존 서버(채널)의 친구도 월드 서버가 찾는다 — 같은 존 서버 친구도 월드를 거친다.
//   한 요청의 답: 추가 = UPDATE(ADDED) 또는 FAIL · 삭제 = UPDATE(REMOVED) 또는 FAIL. 요청은 한 번에 하나(앞 요청의 DB 답 전에 온 요청은 BUSY).
//   입장 때 목록 한 장(줄이 있으면 UNKNOWN · 월드 답이 오면 KNOWN 한 장 더). 월드가 끊기면 UNKNOWN 한 장 · 다시 붙으면 KNOWN 한 장(알림 없이).

constexpr int FRIEND_LIST_MAX = 50;   // 한 사람의 친구 상한 — 목록 한 장 6 + 50 × 21 = 1,056B ≤ 코어 상한 1,458B. 줄에 4B 칸(레벨 등)을 더해도 6 + 50 × 25 = 1,256B 라 맞도록 50(설계 0절)

// 목록 한 줄 — 21B
struct FriendEntry
{
    int64_t  characterId;
    ChatChar name[CHAR_NAME_MAX_LEN];   // DB 의 정식 표기(삭제 요청은 이 글자 그대로 보낸다)
    uint8_t  online;                    // 1 = 접속 중이고 상대도 나를 추가함 · 0 = 그 밖(접속 안 함 · 상대가 나를 안 추가함 · 모름)
};

// 목록의 접속 여부를 아는지 — UNKNOWN 이면 online 은 전부 0 이다(월드 확인 전 · 월드 연결 없음)
enum class FriendListStatus : uint8_t
{
    UNKNOWN = 0,
    KNOWN   = 1,
};

// 한 줄의 바뀜 — ADDED · REMOVED = 내 요청의 성공 답 · ONLINE · OFFLINE = 들어옴 · 나감 알림(화면에 알림 줄) · REFRESH = 알림 없이 줄만 갱신
//   (값이 서버 간 패킷 LinkFriendChange 와 같다 — FriendHandler.cpp 가 static_assert 로 맞춘다)
enum class FriendChange : uint8_t
{
    ADDED   = 0,
    REMOVED = 1,
    ONLINE  = 2,
    OFFLINE = 3,
    REFRESH = 4,
};

// 거절 사유 — 0 은 안 쓴다(귓속말과 같은 꼴). 추가는 아래 차례로 본다(먼저 걸린 하나 · FriendHandler.cpp)
enum class FriendFail : uint8_t
{
    NOT_FOUND    = 1,   // 그 이름의 캐릭터가 없다(지운 캐릭터 포함)
    SELF         = 2,   // 내 이름(대소문자만 다른 것 포함)
    ALREADY      = 3,   // 이미 목록에 있다
    FULL         = 4,   // 목록이 FRIEND_LIST_MAX 명
    NOT_FRIEND   = 5,   // 삭제 — 목록에 그 이름이 없다(글자 그대로 비교)
    BAD_NAME     = 6,   // 이름 규칙(2~6글자 한글 · 영문 · 숫자) 밖 · 빈 이름
    BUSY         = 7,   // 앞 요청을 처리하는 중 · DB 큐가 가득
    DB_ERROR     = 8,   // DB 를 못 읽었다 · 못 썼다
    NO_CHARACTER = 9,   // 이름 없는 입장(자동 번호 개발용 입장 · 소유 행 없음) — 목록을 쓸 수 없다
};

// C2S: 이 이름을 친구로 — 이름 칸은 첫 0 뒤를 서버가 0 으로 다시 채운다
struct MSG_C2S_FRIEND_ADD
{
    static constexpr MsgType TYPE = MsgType::C2S_FRIEND_ADD;
    MsgHeader header;
    ChatChar  name[CHAR_NAME_MAX_LEN];

    MSG_C2S_FRIEND_ADD() : header{ sizeof(*this), TYPE }, name{} {}
};

// C2S: 내 목록의 이 이름을 뺀다 — 목록에 적힌 이름 그대로(서버는 글자 그대로 비교한다 · 웹이 목록에서 대소문자를 무시하고 골라 그 이름을 보낸다)
struct MSG_C2S_FRIEND_REMOVE
{
    static constexpr MsgType TYPE = MsgType::C2S_FRIEND_REMOVE;
    MsgHeader header;
    ChatChar  name[CHAR_NAME_MAX_LEN];

    MSG_C2S_FRIEND_REMOVE() : header{ sizeof(*this), TYPE }, name{} {}
};

// S2C: 목록 전체 — 가변(머리 6B + 줄 21B × count). status 가 count 앞이다(봇 시험 WireSize.h 의 COUNTED 꼴)
struct MSG_S2C_FRIEND_LIST
{
    static constexpr MsgType TYPE = MsgType::S2C_FRIEND_LIST;
    MsgHeader   header;
    uint8_t     status;                  // FriendListStatus
    uint8_t     count;
    FriendEntry entries[FRIEND_LIST_MAX];     // 앞 count 줄만 보낸다
};

// S2C: 한 줄의 바뀜
struct MSG_S2C_FRIEND_UPDATE
{
    static constexpr MsgType TYPE = MsgType::S2C_FRIEND_UPDATE;
    MsgHeader   header;
    uint8_t     change;   // FriendChange
    FriendEntry entry;    // REMOVED 면 뺀 줄 그대로(online 0)

    MSG_S2C_FRIEND_UPDATE() : header{ sizeof(*this), TYPE }, change(0), entry{} {}
};

// S2C: 거절 — 요청에 적힌 이름 그대로 돌려준다(웹이 「누구를 못 더했다」를 적는다)
struct MSG_S2C_FRIEND_FAIL
{
    static constexpr MsgType TYPE = MsgType::S2C_FRIEND_FAIL;
    MsgHeader header;
    uint8_t   reason;                    // FriendFail
    ChatChar  name[CHAR_NAME_MAX_LEN];

    MSG_S2C_FRIEND_FAIL() : header{ sizeof(*this), TYPE }, reason(0), name{} {}
};

static_assert(sizeof(FriendEntry) == 21, "친구 줄은 번호 8B + 이름 12B + 접속 1B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_C2S_FRIEND_ADD) == 16, "C2S_FRIEND_ADD 는 머리 4B + 이름 12B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_C2S_FRIEND_REMOVE) == 16, "C2S_FRIEND_REMOVE 는 머리 4B + 이름 12B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_FRIEND_LIST) == 1056, "S2C_FRIEND_LIST 는 머리 4B + 상태 1B + 줄 수 1B + 줄 21B × 50 (proto.js 와 맞출 것)");
static_assert(offsetof(MSG_S2C_FRIEND_LIST, entries) == 6, "S2C_FRIEND_LIST 줄은 6B 뒤부터 (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_FRIEND_LIST) <= 1458, "목록 한 장이 코어 패킷 상한(IOCPServer.h)을 넘는다");
static_assert(sizeof(MSG_S2C_FRIEND_UPDATE) == 26, "S2C_FRIEND_UPDATE 는 머리 4B + 바뀜 1B + 줄 21B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_FRIEND_FAIL) == 17, "S2C_FRIEND_FAIL 은 머리 4B + 사유 1B + 이름 12B (proto.js 와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::C2S_FRIEND_ADD)  == 1160, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::S2C_FRIEND_FAIL) == 1164, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");

//==================================================
// 1:1 결투 (USE_DUEL) — 12-16 결투 설계 4절
//   신청 → 수락 → 결투 → 끝. 「신청 · 답 · 신청 무효 · 끝 · 거절」 틀은 거래(위 TRADE)를 본떴다
//   봇 시험 bot_duel 이 구현 전에 이 정의를 먼저 넣었다 — 구현 단계는 번호 · 크기를 바꾸지 않고 쓴다(바꾸면 시험도 같이 바뀌어 대조가 무의미)
//   사유 값은 와이어에 실린다 — 새 값은 끝(COUNT 앞)에만 붙인다(웹 사본 proto.js · Tests/BotTest/WireReasons.h 와 같은 차례)
//==================================================
enum class DuelFail : uint8_t
{
    NO_TARGET   = 0,   // 대상을 못 찾음 — 0 · 없는 번호 · 몬스터 · NPC · 다른 존(내 화면 = 주변 9섹터의 사람만)
    SELF        = 1,   // 나 자신에게 신청
    DEAD        = 2,   // 내가 쓰러져 있다
    TARGET_DEAD = 3,   // 상대가 쓰러져 있다
    SELF_BUSY   = 4,   // 내가 보낸 신청 · 받은 신청 · 결투 중 하나라도 있다
    TARGET_BUSY = 5,   // 상대가 그렇다
    NO_REQUEST  = 6,   // 답 — 그 번호가 나에게 온 신청이 아니다
    COUNT
};

enum class DuelEnd : uint8_t
{
    DEFEATED = 0,   // actorId(진 사람)의 체력이 1 에서 멈췄다 — 죽음 처리를 안 탄다
    DECLINED = 1,   // actorId 가 신청을 거절했다 (신청한 사람에게)
    EXPIRED  = 2,   // 신청에 답이 없어 시간이 지났다 (actorId 0)
    LEFT     = 3,   // actorId 가 존에서 빠졌다(맵 · 채널 이동 · 끊김 · 마을로 부활)
    DEAD     = 4,   // actorId 가 쓰러졌다(끼어든 사람 · 몬스터 · /die)
    COUNT
};

// C2S: 이 사람과 결투하자 — 화면에서 누른 캐릭터
struct MSG_C2S_DUEL_REQUEST
{
    static constexpr MsgType TYPE = MsgType::C2S_DUEL_REQUEST;
    MsgHeader header;
    int32_t   targetId;   // 누른 액터 번호
};

// C2S: 받은 결투 신청에 답한다
struct MSG_C2S_DUEL_ANSWER
{
    static constexpr MsgType TYPE = MsgType::C2S_DUEL_ANSWER;
    MsgHeader header;
    uint32_t  requestId;  // S2C_DUEL_ASK 의 번호 그대로
    uint8_t   accept;     // 1 = 수락 · 0 = 거절
};

// S2C: 결투 신청이 왔다 — 받는 사람에게만
struct MSG_S2C_DUEL_ASK
{
    static constexpr MsgType TYPE = MsgType::S2C_DUEL_ASK;
    MsgHeader   header;
    uint32_t    requestId;
    PartyPerson from;       // 신청한 사람
    uint32_t    remainMs;   // 답할 수 있는 남은 시간

    MSG_S2C_DUEL_ASK() : header{ sizeof(*this), TYPE }, requestId(0), from{}, remainMs(0) {}
};

// S2C: 그 신청이 무효가 됐다 — 받는 사람에게만(창을 닫는다). 받은 사람이 답해서 끝난 신청에는 안 온다
struct MSG_S2C_DUEL_ASK_END
{
    static constexpr MsgType TYPE = MsgType::S2C_DUEL_ASK_END;
    MsgHeader header;
    uint32_t  requestId;
    uint8_t   reason;     // DuelEnd — EXPIRED · LEFT · DEAD

    MSG_S2C_DUEL_ASK_END() : header{ sizeof(*this), TYPE }, requestId(0), reason(0) {}
};

// S2C: 결투가 열렸다 — 두 사람에게(각자 상대)
struct MSG_S2C_DUEL_START
{
    static constexpr MsgType TYPE = MsgType::S2C_DUEL_START;
    MsgHeader   header;
    PartyPerson opponent;

    MSG_S2C_DUEL_START() : header{ sizeof(*this), TYPE }, opponent{} {}
};

// S2C: 신청 · 결투가 끝났다 — 결투 단계면 두 사람에게, 신청 단계면 신청한 사람에게(DECLINED · EXPIRED · LEFT · DEAD)
//   바닥에서 멈춘 타격의 DAMAGE(주변 방송)보다 먼저 도착할 수 있다 — 받는 쪽은 둘의 차례에 기대지 않는다
struct MSG_S2C_DUEL_END
{
    static constexpr MsgType TYPE = MsgType::S2C_DUEL_END;
    MsgHeader header;
    uint8_t   reason;     // DuelEnd
    int32_t   actorId;    // 거절한 · 진 · 떠난 · 쓰러진 사람(EXPIRED 면 0)

    MSG_S2C_DUEL_END() : header{ sizeof(*this), TYPE }, reason(0), actorId(0) {}
};

// S2C: 요청 거절 — 본인에게만. 아무것도 안 바뀌었다
struct MSG_S2C_DUEL_FAIL
{
    static constexpr MsgType TYPE = MsgType::S2C_DUEL_FAIL;
    MsgHeader header;
    uint8_t   reason;     // DuelFail

    MSG_S2C_DUEL_FAIL() : header{ sizeof(*this), TYPE }, reason(0) {}
};

// 단언 문구에 긴 줄표를 쓰지 않는다 — 콘솔 클라가 이 파일을 CP949 로 읽어 C4566 경고가 난다(위 S2C_EQUIP_FAIL 번호 단언 줄의 주석)
static_assert(sizeof(MSG_C2S_DUEL_REQUEST) == 8,  "C2S_DUEL_REQUEST 는 머리 4B + 대상 4B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_C2S_DUEL_ANSWER)  == 9,  "C2S_DUEL_ANSWER 는 머리 4B + 신청 번호 4B + 수락 1B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_DUEL_ASK)     == 42, "S2C_DUEL_ASK 는 머리 4B + 신청 번호 4B + 사람 30B + 남은 ms 4B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_DUEL_ASK_END) == 9,  "S2C_DUEL_ASK_END 는 머리 4B + 신청 번호 4B + 사유 1B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_DUEL_START)   == 34, "S2C_DUEL_START 는 머리 4B + 사람 30B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_DUEL_END)     == 9,  "S2C_DUEL_END 는 머리 4B + 사유 1B + 사람 4B (proto.js 와 맞출 것)");
static_assert(sizeof(MSG_S2C_DUEL_FAIL)    == 5,  "S2C_DUEL_FAIL 은 머리 4B + 사유 1B (proto.js 와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::C2S_DUEL_REQUEST) == 1170, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");
static_assert(static_cast<uint16_t>(MsgType::S2C_DUEL_FAIL)    == 1176, "새 타입 번호가 밀렸다 (proto.js 번호표와 맞출 것)");

#pragma pack(pop)
