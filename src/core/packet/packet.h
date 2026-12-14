// SPDX-License-Identifier: MIT
#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QMetaType>
#include <QSharedData>
#include <QSharedDataPointer>
#include <QString>

namespace wh {

// TCP flag bits exactly as they appear in byte 13 of the TCP header.
namespace TcpFlag {
inline constexpr quint8 FIN = 0x01;
inline constexpr quint8 SYN = 0x02;
inline constexpr quint8 RST = 0x04;
inline constexpr quint8 PSH = 0x08;
inline constexpr quint8 ACK = 0x10;
inline constexpr quint8 URG = 0x20;
} // namespace TcpFlag

// Plain fields of a parsed frame. One canonical name per field
// (the old PacketData kept srcIp/sourceIP aliases that drifted apart).
struct PacketFields
{
    quint64    number    = 0;      // 1-based capture order
    QDateTime  timestamp;
    quint32    length    = 0;      // bytes on the wire (captured length)

    QString    srcMac, dstMac;
    quint16    etherType = 0;

    QString    srcIp, dstIp;       // empty for non-IP frames
    quint8     ipProto   = 0;      // IP protocol number (6 TCP, 17 UDP, ...)
    quint16    srcPort   = 0, dstPort = 0;
    quint8     tcpFlags  = 0;      // TcpFlag bits

    QString    protocol;           // short display name: "TCP", "ARP", "ICMPv6"...
    QString    info;               // one-line human summary
    QByteArray raw;                // captured bytes (for the hex dump)
};

class PacketData : public QSharedData, public PacketFields
{
public:
    PacketData() = default;
    explicit PacketData(PacketFields f) : PacketFields(std::move(f)) {}
};

// Flyweight / implicitly shared value type (see "Introduction to Design
// Patterns in C++ with Qt", 11.5). Copies are O(1) and safe to pass through
// queued signals between threads; a write detaches.
class Packet
{
public:
    Packet() : d(new PacketData) {}
    explicit Packet(PacketFields fields) : d(new PacketData(std::move(fields))) {}

    const PacketFields &fields() const { return *d; }
    const PacketFields *operator->() const { return d.constData(); }
    PacketFields &edit() { return *d; }            // detaches if shared

    bool hasPorts() const { return d->ipProto == 6 || d->ipProto == 17; }
    bool hasFlag(quint8 flag) const { return (d->tcpFlags & flag) != 0; }

private:
    QSharedDataPointer<PacketData> d;
};

} // namespace wh

Q_DECLARE_METATYPE(wh::Packet)
