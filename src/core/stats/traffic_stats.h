// SPDX-License-Identifier: MIT
#pragma once

#include "packet/packet.h"

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QString>
#include <deque>

namespace wh {

struct Counter
{
    quint64 packets = 0;
    quint64 bytes   = 0;
};

struct RankedRow
{
    QString key;
    Counter counter;
};

// Pure aggregation: fed with batches on the GUI thread, sampled once a
// second by the stats panel. No widgets, no timers -> trivially testable.
class TrafficStats
{
public:
    explicit TrafficStats(int rateWindowSeconds = 60) : m_window(rateWindowSeconds) {}

    void add(const Packet &p);
    void addBatch(const QList<Packet> &batch);
    void reset();

    // Call once per second: closes the current rate bucket.
    void sampleRate();

    quint64 totalPackets() const { return m_total.packets; }
    quint64 totalBytes() const { return m_total.bytes; }
    const std::deque<quint64> &packetsPerSecond() const { return m_pps; }

    QList<RankedRow> topProtocols(int n = 16) const { return top(m_protocols, n); }
    QList<RankedRow> topTalkers(int n = 8) const    { return top(m_talkers, n); }
    QList<RankedRow> topPorts(int n = 10) const     { return top(m_ports, n); }
    int uniqueTalkers() const { return int(m_talkers.size()); }
    int protocolCount() const { return int(m_protocols.size()); }

    static QString formatBytes(quint64 bytes);

private:
    static QList<RankedRow> top(const QHash<QString, Counter> &h, int n);

    int                       m_window;
    Counter                   m_total;
    quint64                   m_lastSampleTotal = 0;
    std::deque<quint64>       m_pps;
    QHash<QString, Counter>   m_protocols;
    QHash<QString, Counter>   m_talkers;
    QHash<QString, Counter>   m_ports;
};

} // namespace wh
