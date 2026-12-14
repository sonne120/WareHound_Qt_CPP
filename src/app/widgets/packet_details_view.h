// SPDX-License-Identifier: MIT
#pragma once

#include "packet/packet.h"

#include <QTabWidget>

class QTreeWidget;
class QPlainTextEdit;

namespace wh {

// Layered dissection (Frame / Ethernet / IP / Transport) plus hex dump.
class PacketDetailsView : public QTabWidget
{
    Q_OBJECT
public:
    explicit PacketDetailsView(QWidget *parent = nullptr);
    void showPacket(const Packet &packet);
    void clearView();

private:
    QTreeWidget    *m_tree;
    QPlainTextEdit *m_hex;
};

} // namespace wh
