// SPDX-License-Identifier: MIT
#include "net/frame_codec.h"
#include "net/jwt.h"

#include <QDateTime>
#include <QTest>

using wh::net::FrameCodec;

class TestFrameCodec : public QObject
{
    Q_OBJECT
private slots:
    void roundTrip_data()
    {
        QTest::addColumn<int>("chunk");
        QTest::newRow("whole")   << 1'000'000;
        QTest::newRow("1 byte")  << 1;
        QTest::newRow("3 bytes") << 3;          // splits the 4-byte header
        QTest::newRow("4 KiB")   << 4096;
    }

    void roundTrip()
    {
        QFETCH(int, chunk);
        const std::vector<std::string> msgs{"hello", "", "\xd0\xbf\xd1\x80\xd0\xb8\xd0\xb2\xd0\xb5\xd1\x82", std::string(70000, 'x')};
        std::string wire;
        for (const auto &m : msgs) wire += FrameCodec::encode(m);

        FrameCodec dec;
        std::vector<std::string> got;
        for (std::size_t off = 0; off < wire.size(); off += std::size_t(chunk)) {
            dec.feed(std::string_view(wire).substr(off, std::size_t(chunk)));
            while (auto f = dec.next()) got.push_back(*f);
        }
        QVERIFY(got == msgs);
        QCOMPARE(dec.buffered(), std::size_t(0));
    }

    void oversizedFrameThrows()
    {
        FrameCodec dec(16);
        dec.feed(FrameCodec::encode(std::string(17, 'x')));
        QVERIFY_THROWS_EXCEPTION(std::length_error, dec.next());
    }

    void jwtVerify_data()
    {
        QTest::addColumn<QByteArray>("key");
        QTest::addColumn<qint64>("expOffset");
        QTest::addColumn<QString>("aud");
        QTest::addColumn<QString>("error");
        QTest::newRow("valid")        << QByteArray("secret") << qint64(300)  << QStringLiteral("api") << QString();
        QTest::newRow("expired")      << QByteArray("secret") << qint64(-300) << QStringLiteral("api") << QStringLiteral("token expired");
        QTest::newRow("wrong key")    << QByteArray("other")  << qint64(300)  << QStringLiteral("api") << QStringLiteral("bad signature");
        QTest::newRow("wrong aud")    << QByteArray("secret") << qint64(300)  << QStringLiteral("x")   << QStringLiteral("wrong audience");
    }

    void jwtVerify()
    {
        QFETCH(QByteArray, key);
        QFETCH(qint64, expOffset);
        QFETCH(QString, aud);
        QFETCH(QString, error);
        const QJsonObject claims{{QStringLiteral("sub"), QStringLiteral("vitah")}, {QStringLiteral("iss"), QStringLiteral("wh")},
                                 {QStringLiteral("aud"), aud}, {QStringLiteral("scope"), QStringLiteral("stream:read")},
                                 {QStringLiteral("exp"), QDateTime::currentSecsSinceEpoch() + expOffset}};
        const wh::net::jwt::Verifier v{"secret", QStringLiteral("wh"), QStringLiteral("api")};
        const auto r = v.verify(wh::net::jwt::sign(claims, key));
        if (error.isEmpty()) {
            QVERIFY(std::holds_alternative<wh::net::jwt::Principal>(r));
            QVERIFY(std::get<wh::net::jwt::Principal>(r).scopes.contains(QStringLiteral("stream:read")));
        } else {
            QCOMPARE(std::get<QString>(r), error);
        }
    }

    void jwtRejectsAlgNone()
    {
        const QByteArray token = QByteArray(R"({"alg":"none"})").toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals)
                               + '.' + QByteArray(R"({"exp":9999999999})").toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals) + ".";
        const wh::net::jwt::Verifier v{"secret", {}, {}};
        QCOMPARE(std::get<QString>(v.verify(token)), QStringLiteral("unexpected alg"));   // never trust the header
    }
};

QTEST_APPLESS_MAIN(TestFrameCodec)
#include "tst_frame_codec.moc"
