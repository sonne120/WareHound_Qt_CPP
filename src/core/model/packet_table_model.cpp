// SPDX-License-Identifier: MIT
#include "packet_table_model.h"

#include <QBrush>
#include <QColor>

namespace wh {
namespace {

QColor protocolTint(const QString &proto)
{
    // Very light tints that still read in dark mode with the default palette text.
    if (proto == u"TCP")                       return QColor(231, 239, 253);
    if (proto == u"UDP" || proto == u"QUIC")   return QColor(232, 246, 236);
    if (proto == u"DNS" || proto == u"mDNS")   return QColor(240, 236, 250);
    if (proto == u"ARP")                       return QColor(252, 244, 222);
    if (proto.startsWith(u"ICMP"))             return QColor(252, 232, 232);
    return {};
}

} // namespace

PacketTableModel::PacketTableModel(QObject *parent, int capacity)
    : QAbstractTableModel(parent), m_capacity(std::max(1, capacity))
{
}

int PacketTableModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

int PacketTableModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QVariant PacketTableModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};
    const Packet &p = m_rows.at(index.row());

    switch (role) {
    case Qt::DisplayRole:
        switch (index.column()) {
        case Number:      return QString::number(p->number);
        case Time:        return p->timestamp.toString(QStringLiteral("hh:mm:ss.zzz"));
        case Source:      return p->srcIp.isEmpty() ? p->srcMac : p->srcIp;
        case Destination: return p->dstIp.isEmpty() ? p->dstMac : p->dstIp;
        case Protocol:    return p->protocol;
        case Length:      return QString::number(p->length);
        case Info:        return p->info;
        }
        break;
    case SortRole:
        switch (index.column()) {
        case Number: return QVariant::fromValue(p->number);
        case Time:   return p->timestamp;
        case Length: return p->length;
        default:     return data(index, Qt::DisplayRole);
        }
    case Qt::TextAlignmentRole:
        if (index.column() == Number || index.column() == Length)
            return int(Qt::AlignRight | Qt::AlignVCenter);
        break;
    case Qt::BackgroundRole:
        if (const QColor c = protocolTint(p->protocol); c.isValid()) return QBrush(c);
        break;
    case Qt::ForegroundRole:
        if (protocolTint(p->protocol).isValid()) return QBrush(QColor(30, 30, 30));
        if (p.hasFlag(TcpFlag::RST)) return QBrush(QColor(180, 30, 30));
        break;
    case Qt::ToolTipRole:
        return p->info;
    case PacketRole:
        return QVariant::fromValue(p);
    }
    return {};
}

QVariant PacketTableModel::headerData(int section, Qt::Orientation o, int role) const
{
    if (o != Qt::Horizontal || role != Qt::DisplayRole) return {};
    switch (section) {
    case Number:      return tr("No.");
    case Time:        return tr("Time");
    case Source:      return tr("Source");
    case Destination: return tr("Destination");
    case Protocol:    return tr("Protocol");
    case Length:      return tr("Length");
    case Info:        return tr("Info");
    }
    return {};
}

QHash<int, QByteArray> PacketTableModel::roleNames() const
{
    auto r = QAbstractTableModel::roleNames();
    r.insert(PacketRole, "packet");
    return r;
}

void PacketTableModel::append(const QList<Packet> &batch)
{
    if (batch.isEmpty()) return;

    // A batch bigger than the capacity: keep only its tail.
    const qsizetype take = std::min<qsizetype>(batch.size(), m_capacity);
    const qsizetype overflow = m_rows.size() + take - m_capacity;
    if (overflow > 0) evict(int(overflow));

    const int first = int(m_rows.size());
    beginInsertRows({}, first, first + int(take) - 1);
    m_rows.append(batch.mid(batch.size() - take));
    endInsertRows();
}

void PacketTableModel::evict(int count)
{
    count = std::min<int>(count, int(m_rows.size()));
    if (count <= 0) return;
    beginRemoveRows({}, 0, count - 1);
    m_rows.remove(0, count);
    endRemoveRows();
    m_evicted += quint64(count);
}

void PacketTableModel::clear()
{
    beginResetModel();
    m_rows.clear();
    m_evicted = 0;
    endResetModel();
}

Packet PacketTableModel::packetAt(int row) const
{
    return (row >= 0 && row < m_rows.size()) ? m_rows.at(row) : Packet();
}

void PacketTableModel::setCapacity(int capacity)
{
    m_capacity = std::max(1, capacity);
    if (m_rows.size() > m_capacity) evict(int(m_rows.size() - m_capacity));
}

} // namespace wh
