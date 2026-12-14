// SPDX-License-Identifier: MIT
#pragma once

#include <QJsonObject>
#include <QSet>
#include <QString>
#include <chrono>
#include <variant>

namespace wh::net::jwt {

struct Principal
{
    QString       subject;
    QSet<QString> scopes;
    QJsonObject   claims;
};

QByteArray sign(const QJsonObject &claims, const QByteArray &key);
bool constTimeEqual(const QByteArray &a, const QByteArray &b);

struct Verifier
{
    QByteArray key;
    QString    issuer;
    QString    audience;
    std::chrono::seconds leeway{30};

    std::variant<Principal, QString> verify(const QByteArray &token) const;
};

}
