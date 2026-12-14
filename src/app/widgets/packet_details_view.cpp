// SPDX-License-Identifier: MIT
#include "packet_details_view.h"

#include "packet/hexdump.h"
#include "packet_layers.h"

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
    for (const PacketLayer &layer : describePacket(p)) {
        auto *item = new QTreeWidgetItem(m_tree, {layer.title});
        QFont f = item->font(0);
        f.setBold(true);
        item->setFont(0, f);
        for (const auto &[k, v] : layer.fields) new QTreeWidgetItem(item, {k, v});
        item->setExpanded(true);
    }
    m_hex->setPlainText(p->raw.isEmpty() ? tr("(raw bytes were not kept)") : hexDump(p->raw));
}

}
