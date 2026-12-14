// SPDX-License-Identifier: MIT
#include "traffic_stats.h"

#include <algorithm>

namespace wh {

void TrafficStats::add(const Packet &p)
{
    const PacketFields &f = p.fields();
    m_total.packets += 1;
    m_total.bytes   += f.length;

    auto bump = [&](QHash<QString, Counter> &h, const QString &key) {
        Counter &c = h[key];
        c.packets += 1;
        c.bytes   += f.length;
    };
    bump(m_protocols, f.protocol.isEmpty() ? QStringLiteral("Other") : f.protocol);
    if (!f.srcIp.isEmpty()) bump(m_talkers, f.srcIp);
    if (f.srcPort) bump(m_ports, QString::number(f.srcPort));
    if (f.dstPort && f.dstPort != f.srcPort) bump(m_ports, QString::number(f.dstPort));
}

void TrafficStats::addBatch(const QList<Packet> &batch)
{
    for (const Packet &p : batch) add(p);
}

void TrafficStats::reset()
{
    *this = TrafficStats(m_window);
}

void TrafficStats::sampleRate()
{
    m_pps.push_back(m_total.packets - m_lastSampleTotal);
    m_lastSampleTotal = m_total.packets;
    while (int(m_pps.size()) > m_window) m_pps.pop_front();
}

QList<RankedRow> TrafficStats::top(const QHash<QString, Counter> &h, int n)
{
    QList<RankedRow> rows;
    rows.reserve(h.size());
    for (auto it = h.cbegin(); it != h.cend(); ++it) rows.append({it.key(), it.value()});
    const int k = std::min<int>(n, int(rows.size()));
    std::partial_sort(rows.begin(), rows.begin() + k, rows.end(), [](const RankedRow &a, const RankedRow &b) {
        return a.counter.packets != b.counter.packets ? a.counter.packets > b.counter.packets : a.key < b.key;
    });
    rows.resize(k);
    return rows;
}

QString TrafficStats::formatBytes(quint64 bytes)
{
    constexpr double KB = 1024.0, MB = KB * 1024, GB = MB * 1024;
    if (bytes >= GB) return QStringLiteral("%1 GB").arg(bytes / GB, 0, 'f', 2);
    if (bytes >= MB) return QStringLiteral("%1 MB").arg(bytes / MB, 0, 'f', 2);
    if (bytes >= KB) return QStringLiteral("%1 KB").arg(bytes / KB, 0, 'f', 2);
    return QStringLiteral("%1 B").arg(bytes);
}

} // namespace wh
