#pragma once
// 봇 테스트 공용 — 받은 패킷의 크기가 종류와 맞나. 봇이 소켓에서 끊는 순간(Bot::Pump) 모든 패킷에 대 본다
//   왜 — 예전에는 WaitFor<구조체> 로 꺼낸 것만 크기를 봐서, WaitAny · Collect 로 읽거나 아무도 안 꺼낸 패킷의 크기 오류는 「크기 어긋남 0」을 그대로 지나갔다
//   존 서버가 보내는 종류는 전부 여기 있어야 한다 — 없는 종류가 오면 그것도 오류로 센다(새 패킷을 더하면 여기에 한 줄).
//   계정 · 캐릭터 서버 종류(2000번대)는 여기서 안 보고 WaitFor 가 본다
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

#include "Protocol/Protocol.h"

namespace BotTest
{
    enum class WireSize { OK, BAD, NOT_ZONE };

    // 가변 길이(머리 · count · 줄 × count) — 줄 수와 길이가 맞고, 줄 수가 구조체 상한 안인가
    template <typename TCount>
    bool CountedSizeOk(const std::string& bytes, size_t countAt, size_t head, size_t stride, size_t maxCount)
    {
        if (bytes.size() < head)
            return false;
        TCount count = 0;
        std::memcpy(&count, bytes.data() + countAt, sizeof(count));
        return count <= maxCount && bytes.size() == head + static_cast<size_t>(count) * stride;
    }

    inline WireSize CheckWireSize(MsgType type, const std::string& bytes, std::string& note)
    {
        const auto judge = [&](bool ok, const std::string& want) {
            if (ok)
                return WireSize::OK;
            note = "종류 " + std::to_string(static_cast<int>(type)) + " 받은 " + std::to_string(bytes.size()) + "B · " + want;
            return WireSize::BAD;
        };
        switch (type)
        {
#define FIXED(T) case MsgType::T: return judge(bytes.size() == sizeof(MSG_##T), "구조체 " + std::to_string(sizeof(MSG_##T)) + "B");
        FIXED(S2C_MOVE_START)
        FIXED(S2C_MOVE_STOP)
        FIXED(S2C_CREATE_MY_PLAYER)
        FIXED(S2C_CREATE_OTHER_PLAYER)
        FIXED(S2C_DELETE_PLAYER)
        FIXED(S2C_SYNC_POSITION)
        FIXED(S2C_ZONE_INFO)
        FIXED(S2C_ZONE_CHANGE_OK)
        FIXED(S2C_ZONE_CHANGE_FAIL)
        FIXED(S2C_ADMIN_LOGIN_OK)
        FIXED(S2C_ADMIN_LOGIN_FAIL)
        FIXED(S2C_ERROR)
        FIXED(S2C_ATTACK)
        FIXED(S2C_DAMAGE)
        FIXED(S2C_DEATH)
        FIXED(S2C_RESPAWN)
        FIXED(S2C_ACTOR_STATS)
        FIXED(S2C_EXP)
        FIXED(S2C_INVENTORY_SLOT)
        FIXED(S2C_USE_ITEM_FAIL)
        FIXED(S2C_GROUND_ITEM_CREATE)
        FIXED(S2C_GROUND_ITEM_DELETE)
        FIXED(S2C_PICKUP_FAIL)
        FIXED(S2C_MY_STATS)
        FIXED(S2C_EQUIP_FAIL)
        FIXED(S2C_SKILL_CAST)
        FIXED(S2C_SKILL_FAIL)
        FIXED(S2C_ACTOR_MP)
        FIXED(S2C_ACTOR_BUFF)
        FIXED(S2C_SKILL_COOLDOWN_REMAIN)
        FIXED(S2C_SKILL_CANCEL)   // 12-09 시전 시간 때 빠졌다 — 외우다 끊긴 주문(주변 방송). bot_skill_blink T13 이 처음 받아 T16 에 걸림(12-16)
        FIXED(S2C_ACTOR_SPEED)
        FIXED(S2C_PARTY_ASK)
        FIXED(S2C_PARTY_ASK_END)
        FIXED(S2C_PARTY_NOTICE)
        FIXED(S2C_PARTY_MEMBER)
        FIXED(S2C_SHOP_FAIL)
        FIXED(S2C_MONEY)
        FIXED(S2C_TRADE_ASK)
        FIXED(S2C_TRADE_ASK_END)
        FIXED(S2C_TRADE_STATE)
        FIXED(S2C_TRADE_END)
        FIXED(S2C_TRADE_FAIL)
        FIXED(S2C_ACTOR_LOOK)
        FIXED(S2C_MY_JOB)
        FIXED(S2C_SKILL_EFFECT)
        FIXED(S2C_MY_NAME)
        FIXED(S2C_ACTOR_NAME)
        FIXED(S2C_MY_LOOK)
        FIXED(S2C_MAIL_BODY)
        FIXED(S2C_MAIL_RESULT)
        FIXED(S2C_MAIL_COUNT)
        FIXED(S2C_CHANNEL_MOVE)
        FIXED(S2C_QUEST_STATE)
        FIXED(S2C_QUEST_FAIL)
        FIXED(S2C_WHISPER)
        FIXED(S2C_WHISPER_FAIL)
        FIXED(S2C_ITEM_DISCARD_FAIL)
        FIXED(S2C_STORAGE_FAIL)
        FIXED(S2C_ITEM_ENHANCE_RESULT)   // 12-16 장비 강화 — 요청 하나에 결과 한 장(8B)
        FIXED(S2C_FRIEND_UPDATE)         // 12-16 친구 목록 — 줄 하나의 바뀜(26B)
        FIXED(S2C_FRIEND_FAIL)           // 12-16 친구 목록 — 거절(17B)
        FIXED(S2C_DUEL_ASK)              // 12-16 1:1 결투 — 신청이 왔다(42B)
        FIXED(S2C_DUEL_ASK_END)          // 12-16 1:1 결투 — 신청 무효(9B)
        FIXED(S2C_DUEL_START)            // 12-16 1:1 결투 — 열림(34B)
        FIXED(S2C_DUEL_END)              // 12-16 1:1 결투 — 끝남(9B)
        FIXED(S2C_DUEL_FAIL)             // 12-16 1:1 결투 — 거절(5B)
#undef FIXED
#define COUNTED(T, TCount) case MsgType::T: return judge(CountedSizeOk<TCount>(bytes, offsetof(MSG_##T, count), offsetof(MSG_##T, entries), \
            sizeof(MSG_##T::entries[0]), sizeof(MSG_##T::entries) / sizeof(MSG_##T::entries[0])), "줄 수와 길이가 안 맞음");
        COUNTED(S2C_SECTOR_UPDATES, uint16_t)
        COUNTED(S2C_CREATE_PLAYER_BATCH, uint16_t)
        COUNTED(S2C_DELETE_PLAYER_BATCH, uint16_t)
        COUNTED(S2C_INVENTORY, uint16_t)
        COUNTED(S2C_PARTY_INFO, uint8_t)
        COUNTED(S2C_CHANNEL_LIST, uint16_t)
        COUNTED(S2C_STORAGE_LIST, uint16_t)
        COUNTED(S2C_FRIEND_LIST, uint8_t)   // 12-16 친구 목록 — 이름 있는 캐릭터는 입장 때 한 장(머리 6B + 줄 21B × count)
#undef COUNTED
        case MsgType::S2C_MAIL_LIST:
            return judge(CountedSizeOk<uint8_t>(bytes, offsetof(MSG_S2C_MAIL_LIST, count), offsetof(MSG_S2C_MAIL_LIST, lines), sizeof(MailLine), MAIL_LIST_PAGE), "줄 수와 길이가 안 맞음");
        case MsgType::S2C_CHAT:   // 머리 + 글자 + 끝 0 하나 (ChatHandler.cpp SendChatPacket)
        {
            const size_t head = offsetof(MSG_S2C_CHAT, message);
            ChatChar last = 1;
            if (bytes.size() >= head + sizeof(ChatChar))
                std::memcpy(&last, bytes.data() + bytes.size() - sizeof(ChatChar), sizeof(last));
            return judge(bytes.size() <= sizeof(MSG_S2C_CHAT) && (bytes.size() - head) % sizeof(ChatChar) == 0 && last == 0, "글자 길이가 안 맞거나 끝 0 이 없음");
        }
        default:
            if (static_cast<int>(type) >= 2000)
                return WireSize::NOT_ZONE;
            return judge(false, "크기 표에 없는 종류(WireSize.h 에 더할 것)");
        }
    }
}
