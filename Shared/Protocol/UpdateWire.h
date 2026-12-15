#pragma once

#include <Protocol/Protocol.h>

namespace UpdateWire
{
    constexpr MsgType Notice = static_cast<MsgType>(1160);
    constexpr MsgType ConfirmRoom = static_cast<MsgType>(1162);
    constexpr MsgType Reply = static_cast<MsgType>(1161);
    enum Kind : uint8_t { NoticeOnly = 1, Freeze, Arrival, Complete, Hold, Maintenance, Room };
#pragma pack(push, 1)
    struct Ack { MsgHeader header; uint8_t kind; int64_t wave; };
#pragma pack(pop)
    static_assert(sizeof(Ack)==13);
}
