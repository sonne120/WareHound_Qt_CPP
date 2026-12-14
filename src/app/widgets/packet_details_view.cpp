// SPDX-License-Identifier: MIT
#include "packet_details_view.h"

#include "packet/hexdump.h"

#include <QFontDatabase>
#include <QHeaderView>
#include <QPlainTextEdit>
#include <QTreeWidget>

namespace wh {

PacketDetailsView::PacketDetailsView(QWidget *parent) : QTabWidget(parent)
{
    const QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);

    m_tree = new QTreeWidget;
    m_tree->setColumnCount(2);
    m_tree->setHeaderLabels({tr("Field"), tr("Value")});
    m_tree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_tree->setAlternatingRowColors(true);

    m_hex = new QPlainTextEdit;
    m_hex->setReadOnly(true);
    m_hex->setFont(mono);
    m_hex->setLineWrapMode(QPlainTextEdit::NoWrap);

    addTab(m_tree, tr("Details"));
    addTab(m_hex, tr("Hex dump"));
}

void PacketDetailsView::clearView()
{
    m_tree->clear();
    m_hex->clear();
}

void PacketDetailsView::showPacket(const Packet &p)
{
    m_tree->clear();
    auto layer = [this](const QString &title) {
        auto *item = new QTreeWidgetItem(m_tree, {title});
        QFont f = item->font(0);
        f.setBold(true);
        item->setFont(0, f);
        item->setExpanded(true);
        return item;
    };
    auto field = [](QTreeWidgetItem *parent, const QString &k, const QString &v) {
        if (!v.isEmpty()) new QTreeWidgetItem(parent, {k, v});
    };

    auto *frame = layer(tr("Frame %1").arg(p->number));
    field(frame, tr("Arrival time"), p->timestamp.toString(QStringLiteral("yyyy-MM-dd hh:mm:ss.zzz")));
    field(frame, tr("Length"), tr("%1 bytes").arg(p->length));

    if (!p->srcMac.isEmpty()) {
        auto *eth = layer(tr("Ethernet II"));
        field(eth, tr("Source"), p->srcMac);
        field(eth, tr("Destination"), p->dstMac);
        field(eth, tr("Type"), QStringLiteral("0x%1").arg(p->etherType, 4, 16, QLatin1Char('0')));
    }
    if (!p->srcIp.isEmpty()) {
        auto *ip = layer(p->etherType == 0x86DD ? tr("Internet Protocol v6") : p->etherType == 0x0806
                                                   ? tr("Address Resolution Protocol") : tr("Internet Protocol v4"));
        field(ip, tr("Source"), p->srcIp);
        field(ip, tr("Destination"), p->dstIp);
        if (p->ipProto) field(ip, tr("Protocol"), QStringLiteral("%1 (%2)").arg(p->ipProto).arg(p->protocol));
    }
    if (p->srcPort || p->dstPort) {
        auto *l4 = layer(p->ipProto == 6 ? tr("Transmission Control Protocol") : tr("User Datagram Protocol"));
        field(l4, tr("Source port"), QString::number(p->srcPort));
        field(l4, tr("Destination port"), QString::number(p->dstPort));
        if (p->ipProto == 6) field(l4, tr("Flags"), QStringLiteral("0x%1").arg(p->tcpFlags, 2, 16, QLatin1Char('0')));
    }
    field(layer(tr("Summary")), tr("Info"), p->info);
    m_hex->setPlainText(p->raw.isEmpty() ? tr("(raw bytes were not kept)") : hexDump(p->raw));
}

} // namespace wh
