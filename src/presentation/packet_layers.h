
#pragma once

#include "packet/packet.h"

#include <QList>
#include <QPair>
#include <QString>

namespace wh {


struct PacketLayer
{
    QString title;
    QList<QPair<QString, QString>> fields;
};

QList<PacketLayer> describePacket(const Packet &p);

}
