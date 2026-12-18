#pragma once

#include <Protocol/Protocol.h>

namespace UpdateWire
{
    constexpr MsgType Notice = MsgType::S2C_UPDATE;
    constexpr MsgType ConfirmRoom = MsgType::C2S_UPDATE_ROOM;
    constexpr MsgType Reply = MsgType::C2S_UPDATE_REPLY;
    enum Kind : uint8_t { NoticeOnly = 1, Freeze, Arrival, Complete, Hold, Maintenance, Room };
#pragma pack(push, 1)
    struct Ack { MsgHeader header; uint8_t kind; int64_t wave; };
#pragma pack(pop)
    static_assert(sizeof(Ack)==13);
}
