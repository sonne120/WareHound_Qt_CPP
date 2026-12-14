// SPDX-License-Identifier: MIT
#pragma once

#include "packet.h"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace wh {

// pcap link-layer types we understand (values of DLT_* / LINKTYPE_*).
enum class LinkType : int {
    Null       = 0,    // BSD loopback: 4-byte host-order address family
    Ethernet   = 1,
    RawIp      = 12,   // DLT_RAW on most platforms
    RawIp101   = 101,  // LINKTYPE_RAW
    LinuxSll   = 113,  // Linux "cooked" capture v1
};

// Pure, allocation-light parser: no Qt event loop, no I/O, safe on any thread.
// Every length is bounds-checked; a truncated frame yields a partially
// filled Packet instead of a crash.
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

} // namespace wh
