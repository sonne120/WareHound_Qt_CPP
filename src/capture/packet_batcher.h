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

// Producer/consumer hand-off between a capture thread and the GUI thread.
// push() is called from any thread (short critical section); a QTimer on the
// owner's thread swaps the buffer and emits one batch. When the GUI falls
// behind, packets are dropped and counted instead of growing memory.
class PacketBatcher : public QObject
{
    Q_OBJECT
public:
    explicit PacketBatcher(QObject *parent = nullptr);

    void configure(std::chrono::milliseconds interval, int maxPending);
    void push(Packet p);                 // thread-safe
    void start();                        // owner thread
    void stop();                         // owner thread; flushes what is pending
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

} // namespace wh::capture
