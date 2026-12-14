// SPDX-License-Identifier: MIT
#pragma once

#include "packet/packet.h"

#include <QHostAddress>
#include <QList>
#include <QString>

namespace wh::net {

// Common face of the two stream-server implementations:
//   StreamServer         - Qt sockets, acceptor + N QThread I/O workers
//   ReactorStreamServer  - raw POSIX sockets on our epoll/kqueue Reactor
// The controller depends on this interface only (Dependency Inversion).
class IStreamPublisher
{
public:
    virtual ~IStreamPublisher() = default;
    virtual QString implementationName() const = 0;
    virtual bool startListening(const QHostAddress &address, quint16 port, QString *error) = 0;
    virtual void stopListening() = 0;
    virtual bool isListening() const = 0;
    virtual quint16 port() const = 0;
    virtual void publish(const QList<Packet> &batch) = 0;     // GUI thread
    virtual int clients() const = 0;
    virtual quint64 dropped() const = 0;
};

} // namespace wh::net
