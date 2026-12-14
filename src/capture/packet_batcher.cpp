// SPDX-License-Identifier: MIT
#include "packet_batcher.h"

#include <QMutexLocker>

namespace wh::capture {

PacketBatcher::PacketBatcher(QObject *parent) : QObject(parent)
{
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &PacketBatcher::flush);
    configure(std::chrono::milliseconds(50), 100'000);
}

void PacketBatcher::configure(std::chrono::milliseconds interval, int maxPending)
{
    m_timer.setInterval(interval);
    m_maxPending = maxPending;
}

void PacketBatcher::push(Packet p)
{
    QMutexLocker lock(&m_mutex);
    if (m_pending.size() >= m_maxPending) {
        m_dropped.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    m_pending.push_back(std::move(p));
}

void PacketBatcher::start()
{
    m_dropped.store(0);
    m_timer.start();
}

void PacketBatcher::stop()
{
    m_timer.stop();
    flush();
}

void PacketBatcher::clear()
{
    QMutexLocker lock(&m_mutex);
    m_pending.clear();
}

void PacketBatcher::flush()
{
    QList<Packet> batch;
    {
        QMutexLocker lock(&m_mutex);
        if (m_pending.isEmpty()) return;
        batch.swap(m_pending);
    }
    emit batchReady(batch);
}

} // namespace wh::capture
