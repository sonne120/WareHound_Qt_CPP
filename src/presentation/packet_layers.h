// SPDX-License-Identifier: MIT
#pragma once

#include "packet/packet.h"

#include <QList>
#include <QPair>
#include <QString>

namespace wh {

// Protocol layers of one packet as plain data; rendered by the Widgets tree and by QML.
struct PacketLayer
{
    QString title;
    QList<QPair<QString, QString>> fields;
};

QList<PacketLayer> describePacket(const Packet &p);

}
