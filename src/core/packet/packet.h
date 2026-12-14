// SPDX-License-Identifier: MIT
#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QMetaType>
#include <QSharedData>
#include <QSharedDataPointer>
#include <QString>

namespace wh {

namespace TcpFlag {
inline constexpr quint8 FIN = 0x01;
inline constexpr quint8 SYN = 0x02;
inline constexpr quint8 RST = 0x04;
inline constexpr quint8 PSH = 0x08;
inline constexpr quint8 ACK = 0x10;
inline constexpr quint8 URG = 0x20;
}

struct PacketFields
{
    quint64    number    = 0;
    QDateTime  timestamp;
    quint32    length    = 0;

    QString    srcMac, dstMac;
    quint16    etherType = 0;

    QString    srcIp, dstIp;
    quint8     ipProto   = 0;
    quint16    srcPort   = 0, dstPort = 0;
    quint8     tcpFlags  = 0;

    QString    protocol;
    QString    info;
    QByteArray raw;
};

class PacketData : public QSharedData, public PacketFields
{
public:
    PacketData() = default;
    explicit PacketData(PacketFields f) : PacketFields(std::move(f)) {}
};

class Packet
{
public:
    Packet() : d(new PacketData) {}
    explicit Packet(PacketFields fields) : d(new PacketData(std::move(fields))) {}

    const PacketFields &fields() const { return *d; }
    const PacketFields *operator->() const { return d.constData(); }
    PacketFields &edit() { return *d; }

    bool hasPorts() const { return d->ipProto == 6 || d->ipProto == 17; }
    bool hasFlag(quint8 flag) const { return (d->tcpFlags & flag) != 0; }

private:
    QSharedDataPointer<PacketData> d;
};

}

Q_DECLARE_METATYPE(wh::Packet)
