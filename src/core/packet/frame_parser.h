// SPDX-License-Identifier: MIT
#pragma once

#include "packet.h"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace wh {

enum class LinkType : int {
    Null       = 0,
    Ethernet   = 1,
    RawIp      = 12,
    RawIp101   = 101,
    LinuxSll   = 113,
};

class FrameParser
{
public:
    static std::optional<Packet> parse(const std::uint8_t *data, std::size_t len,
                                       quint64 number,
                                       const QDateTime &timestamp = QDateTime::currentDateTime(),
                                       LinkType link = LinkType::Ethernet,
                                       bool keepRawBytes = true);

    static QString protocolName(quint8 ipProto);
};

}
