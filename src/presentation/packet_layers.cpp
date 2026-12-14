// SPDX-License-Identifier: MIT
#include "packet_layers.h"

#include <QCoreApplication>

namespace wh {
namespace {
QString tr(const char *s) { return QCoreApplication::translate("PacketLayers", s); }
}

QList<PacketLayer> describePacket(const Packet &p)
{
    QList<PacketLayer> out;
    auto add = [&out](PacketLayer &layer, const QString &k, const QString &v) {
        if (!v.isEmpty()) layer.fields.append({k, v});
    };

    PacketLayer frame{tr("Frame %1").arg(p->number), {}};
    add(frame, tr("Arrival time"), p->timestamp.toString(QStringLiteral("yyyy-MM-dd hh:mm:ss.zzz")));
    add(frame, tr("Length"), tr("%1 bytes").arg(p->length));
    out.append(frame);

    if (!p->srcMac.isEmpty()) {
        PacketLayer eth{tr("Ethernet II"), {}};
        add(eth, tr("Source"), p->srcMac);
        add(eth, tr("Destination"), p->dstMac);
        add(eth, tr("Type"), QStringLiteral("0x%1").arg(p->etherType, 4, 16, QLatin1Char('0')));
        out.append(eth);
    }
    if (!p->srcIp.isEmpty()) {
        const QString title = p->etherType == 0x86DD ? tr("Internet Protocol v6")
                            : p->etherType == 0x0806 ? tr("Address Resolution Protocol")
                                                     : tr("Internet Protocol v4");
        PacketLayer ip{title, {}};
        add(ip, tr("Source"), p->srcIp);
        add(ip, tr("Destination"), p->dstIp);
        if (p->ipProto) add(ip, tr("Protocol"), QStringLiteral("%1 (%2)").arg(p->ipProto).arg(p->protocol));
        out.append(ip);
    }
    if (p->srcPort || p->dstPort) {
        PacketLayer l4{p->ipProto == 6 ? tr("Transmission Control Protocol") : tr("User Datagram Protocol"), {}};
        add(l4, tr("Source port"), QString::number(p->srcPort));
        add(l4, tr("Destination port"), QString::number(p->dstPort));
        if (p->ipProto == 6) add(l4, tr("Flags"), QStringLiteral("0x%1").arg(p->tcpFlags, 2, 16, QLatin1Char('0')));
        out.append(l4);
    }
    PacketLayer summary{tr("Summary"), {}};
    add(summary, tr("Info"), p->info);
    out.append(summary);
    return out;
}

}
