// SPDX-License-Identifier: MIT
#pragma once

#include "packet/packet.h"

#include <QList>
#include <QMutex>
#include <QObject>
#include <QTimer>
#include <atomic>
#include <chrono>

namespace wh::capture {

class PacketBatcher : public QObject
{
    Q_OBJECT
public:
    explicit PacketBatcher(QObject *parent = nullptr);

    void configure(std::chrono::milliseconds interval, int maxPending);
    void push(Packet p);
    void start();
    void stop();
    void clear();

    quint64 dropped() const { return m_dropped.load(std::memory_order_relaxed); }

signals:
    void batchReady(const QList<wh::Packet> &batch);

private:
    void flush();

    QTimer               m_timer;
    QMutex               m_mutex;
    QList<Packet>        m_pending;
    int                  m_maxPending = 100'000;
    std::atomic<quint64> m_dropped{0};
};

}
