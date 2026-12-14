// SPDX-License-Identifier: MIT
#pragma once

#include "packet/packet.h"

#include <QHostAddress>
#include <QList>
#include <QString>

namespace wh::net {

class IStreamPublisher
{
public:
    virtual ~IStreamPublisher() = default;
    virtual QString implementationName() const = 0;
    virtual bool startListening(const QHostAddress &address, quint16 port, QString *error) = 0;
    virtual void stopListening() = 0;
    virtual bool isListening() const = 0;
    virtual quint16 port() const = 0;
    virtual void publish(const QList<Packet> &batch) = 0;
    virtual int clients() const = 0;
    virtual quint64 dropped() const = 0;
};

}
