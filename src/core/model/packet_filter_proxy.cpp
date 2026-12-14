// SPDX-License-Identifier: MIT
#include "packet_filter_proxy.h"

#include "model/packet_table_model.h"

namespace wh {

PacketFilterProxy::PacketFilterProxy(QObject *parent) : QSortFilterProxyModel(parent)
{
    setSortRole(PacketTableModel::SortRole);
    setDynamicSortFilter(true);
}

void PacketFilterProxy::setExpression(const filter::Expression &expr)
{
    m_expr = expr;
    invalidateFilter();
}

bool PacketFilterProxy::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    if (m_expr.isEmpty()) return true;
    const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
    return m_expr.matches(idx.data(PacketTableModel::PacketRole).value<Packet>());
}

} // namespace wh
