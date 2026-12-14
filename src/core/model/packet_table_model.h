// SPDX-License-Identifier: MIT
#pragma once

#include "packet/packet.h"

#include <QAbstractTableModel>
#include <QList>

namespace wh {

class PacketTableModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Column { Number, Time, Source, Destination, Protocol, Length, Info, ColumnCount };
    enum Roles { PacketRole = Qt::UserRole + 1, SortRole };

    explicit PacketTableModel(QObject *parent = nullptr, int capacity = 200'000);

    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation o, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void append(const QList<Packet> &batch);
    void clear();
    Packet packetAt(int row) const;
    const QList<Packet> &packets() const { return m_rows; }

    int capacity() const { return m_capacity; }
    void setCapacity(int capacity);
    quint64 evicted() const { return m_evicted; }

private:
    void evict(int count);

    QList<Packet> m_rows;
    int           m_capacity;
    quint64       m_evicted = 0;
};

}
