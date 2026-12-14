// SPDX-License-Identifier: MIT
#pragma once

#include "filter/filter_expr.h"

#include <QSortFilterProxyModel>

namespace wh {

class PacketFilterProxy : public QSortFilterProxyModel
{
    Q_OBJECT
public:
    explicit PacketFilterProxy(QObject *parent = nullptr);

    void setExpression(const filter::Expression &expr);
    const filter::Expression &expression() const { return m_expr; }

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:
    filter::Expression m_expr;
};

}
