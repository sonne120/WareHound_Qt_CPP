// SPDX-License-Identifier: MIT
#include "jwt.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMessageAuthenticationCode>
#include <optional>

namespace wh::net::jwt {
namespace {

QByteArray b64url(const QByteArray &d)
{
    return d.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}

std::optional<QByteArray> unb64url(const QByteArray &s)
{
    auto r = QByteArray::fromBase64Encoding(s, QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors);
    if (!r) return std::nullopt;
    return *r;
}

QByteArray hmac(const QByteArray &input, const QByteArray &key)
{
    return QMessageAuthenticationCode::hash(input, key, QCryptographicHash::Sha256);
}

} // namespace

bool constTimeEqual(const QByteArray &a, const QByteArray &b)
{
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (qsizetype i = 0; i < a.size(); ++i) diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    return diff == 0;
}

QByteArray sign(const QJsonObject &claims, const QByteArray &key)
{
    const QByteArray header  = b64url(R"({"alg":"HS256","typ":"JWT"})");
    const QByteArray payload = b64url(QJsonDocument(claims).toJson(QJsonDocument::Compact));
    const QByteArray input   = header + '.' + payload;
    return input + '.' + b64url(hmac(input, key));
}

std::variant<Principal, QString> Verifier::verify(const QByteArray &token) const
{
    const QList<QByteArray> parts = token.trimmed().split('.');
    if (parts.size() != 3) return QStringLiteral("malformed token");

    const auto hdr = unb64url(parts[0]);
    const auto pl  = unb64url(parts[1]);
    const auto sig = unb64url(parts[2]);
    if (!hdr || !pl || !sig) return QStringLiteral("bad base64");

    // 1. Algorithm is fixed by the server, never taken from the token.
    if (QJsonDocument::fromJson(*hdr).object().value(QStringLiteral("alg")).toString() != u"HS256")
        return QStringLiteral("unexpected alg");

    // 2. Signature, compared in constant time.
    if (!constTimeEqual(hmac(parts[0] + '.' + parts[1], key), *sig))
        return QStringLiteral("bad signature");

    // 3. Lifetime.
    const QJsonObject c = QJsonDocument::fromJson(*pl).object();
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    if (!c.contains(QStringLiteral("exp")) || c[QStringLiteral("exp")].toInteger() + leeway.count() < now)
        return QStringLiteral("token expired");
    if (c.contains(QStringLiteral("nbf")) && c[QStringLiteral("nbf")].toInteger() - leeway.count() > now)
        return QStringLiteral("token not yet valid");

    // 4. Who issued it and for whom.
    if (!issuer.isEmpty() && c[QStringLiteral("iss")].toString() != issuer)
        return QStringLiteral("wrong issuer");
    if (!audience.isEmpty()) {
        const QJsonValue aud = c[QStringLiteral("aud")];
        const bool ok = aud.isArray() ? aud.toArray().contains(audience) : aud.toString() == audience;
        if (!ok) return QStringLiteral("wrong audience");
    }

    Principal p;
    p.subject = c[QStringLiteral("sub")].toString();
    const QStringList scopes = c[QStringLiteral("scope")].toString().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    p.scopes = QSet<QString>(scopes.cbegin(), scopes.cend());
    p.claims = c;
    return p;
}

} // namespace wh::net::jwt
