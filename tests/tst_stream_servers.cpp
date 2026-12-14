// SPDX-License-Identifier: MIT
// One protocol, two implementations (Qt threads vs. epoll/kqueue reactor):
// the same data-driven tests run against both through IStreamPublisher.
#include "io/reactor_stream_server.h"
#include "net/frame_codec.h"
#include "net/jwt.h"
#include "net/stream_server.h"
#include "packet/frame_parser.h"
#include "test_frames.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpSocket>
#include <QTest>

using namespace wh;

namespace {
const QByteArray kSecret = "test-secret";

std::unique_ptr<net::IStreamPublisher> makeServer(const QString &impl, bool withAuth, int authTimeoutMs = 5000)
{
    std::optional<net::jwt::Verifier> v;
    if (withAuth) v = net::jwt::Verifier{kSecret, QStringLiteral("warehound"), QStringLiteral("warehound-stream")};
    if (impl == u"qt") {
        net::StreamServer::Options o;
        o.verifier = v;
        o.authTimeoutMs = authTimeoutMs;
        return std::make_unique<net::StreamServer>(o);
    }
    io::ReactorStreamServer::Options o;
    o.verifier = v;
    o.authTimeoutMs = authTimeoutMs;
    return std::make_unique<io::ReactorStreamServer>(o);
}

QByteArray token(const QString &scope, qint64 ttl = 300)
{
    return net::jwt::sign({{QStringLiteral("sub"), QStringLiteral("tester")},
                           {QStringLiteral("iss"), QStringLiteral("warehound")},
                           {QStringLiteral("aud"), QStringLiteral("warehound-stream")},
                           {QStringLiteral("scope"), scope},
                           {QStringLiteral("exp"), QDateTime::currentSecsSinceEpoch() + ttl}},
                          kSecret);
}

// Minimal blocking client built on the same FrameCodec.
class Client
{
public:
    bool connectTo(quint16 port)
    {
        m_sock.connectToHost(QHostAddress::LocalHost, port);
        return m_sock.waitForConnected(3000);
    }
    void send(const QByteArray &msg)
    {
        m_sock.write(QByteArray::fromStdString(net::FrameCodec::encode(msg.toStdString())));
        m_sock.flush();
    }
    // Next frame, waiting up to `ms`. Empty optional on timeout/disconnect.
    // Waits with QTest::qWait, not waitForReadyRead: the Qt server's acceptor
    // lives on this (main) thread and needs the event loop to hand sockets off.
    std::optional<QByteArray> next(int ms = 3000)
    {
        QDeadlineTimer deadline(ms);
        for (;;) {
            if (auto f = m_codec.next()) return QByteArray::fromStdString(*f);
            if (m_sock.bytesAvailable() > 0) { m_codec.feed(m_sock.readAll().toStdString()); continue; }
            if (deadline.hasExpired() || m_sock.state() == QAbstractSocket::UnconnectedState) return std::nullopt;
            QTest::qWait(5);
        }
    }
    QJsonObject nextJson(int ms = 3000)
    {
        const auto f = next(ms);
        return f ? QJsonDocument::fromJson(*f).object() : QJsonObject();
    }
    bool waitClosed(int ms)
    {
        QDeadlineTimer deadline(ms);
        while (m_sock.state() != QAbstractSocket::UnconnectedState && !deadline.hasExpired()) QTest::qWait(5);
        return m_sock.state() == QAbstractSocket::UnconnectedState;
    }

private:
    QTcpSocket m_sock;
    net::FrameCodec m_codec;
};

QList<Packet> batch(int n)
{
    QList<Packet> out;
    const QByteArray f = test::ethernetIpv4(6, 20, 51000, 443, TcpFlag::ACK);
    for (int i = 0; i < n; ++i)
        out << *FrameParser::parse(reinterpret_cast<const std::uint8_t *>(f.constData()), std::size_t(f.size()), quint64(i + 1));
    return out;
}
} // namespace

class TestStreamServers : public QObject
{
    Q_OBJECT
private slots:
    void impl_data()
    {
        QTest::addColumn<QString>("impl");
        QTest::newRow("qt-threads") << QStringLiteral("qt");
        QTest::newRow("reactor")    << QStringLiteral("reactor");
    }

    void openServerStreamsPackets_data() { impl_data(); }
    void openServerStreamsPackets()
    {
        QFETCH(QString, impl);
        auto server = makeServer(impl, false);
        QString err;
        QVERIFY2(server->startListening(QHostAddress::LocalHost, 0, &err), qPrintable(err));
        QVERIFY(server->port() != 0);

        Client c;
        QVERIFY(c.connectTo(server->port()));
        const QJsonObject hello = c.nextJson();
        QCOMPARE(hello.value(u"type").toString(), QStringLiteral("hello"));
        QCOMPARE(hello.value(u"auth").toBool(), false);
        QTRY_COMPARE(server->clients(), 1);

        server->publish(batch(3));
        const QJsonObject msg = c.nextJson();
        QCOMPARE(msg.value(u"type").toString(), QStringLiteral("packets"));
        QCOMPARE(msg.value(u"items").toArray().size(), 3);
        QCOMPARE(msg.value(u"items").toArray().at(0).toObject().value(u"dport").toInt(), 443);

        c.send("PING");
        QCOMPARE(c.next().value_or(QByteArray()), QByteArray("PONG"));
        server->stopListening();
        QVERIFY(c.waitClosed(3000));
    }

    void authRequiredBeforeData_data() { impl_data(); }
    void authRequiredBeforeData()
    {
        QFETCH(QString, impl);
        auto server = makeServer(impl, true);
        QVERIFY(server->startListening(QHostAddress::LocalHost, 0, nullptr));
        Client c;
        QVERIFY(c.connectTo(server->port()));
        QCOMPARE(c.nextJson().value(u"auth").toBool(), true);

        server->publish(batch(1));                      // not authenticated: must not receive it
        QVERIFY(!c.next(300));

        c.send("AUTH " + token(QStringLiteral("stream:read")));
        QCOMPARE(c.nextJson().value(u"type").toString(), QStringLiteral("authenticated"));
        server->publish(batch(2));
        QCOMPARE(c.nextJson().value(u"items").toArray().size(), 2);
    }

    void wrongScopeIsRejected_data() { impl_data(); }
    void wrongScopeIsRejected()
    {
        QFETCH(QString, impl);
        auto server = makeServer(impl, true);
        QVERIFY(server->startListening(QHostAddress::LocalHost, 0, nullptr));
        Client c;
        QVERIFY(c.connectTo(server->port()));
        c.nextJson();
        c.send("AUTH " + token(QStringLiteral("admin")));
        QCOMPARE(c.nextJson().value(u"type").toString(), QStringLiteral("error"));
        QVERIFY(c.waitClosed(3000));
    }

    void silentClientTimesOut_data() { impl_data(); }
    void silentClientTimesOut()
    {
        QFETCH(QString, impl);
        auto server = makeServer(impl, true, 300);
        QVERIFY(server->startListening(QHostAddress::LocalHost, 0, nullptr));
        Client c;
        QVERIFY(c.connectTo(server->port()));
        c.nextJson();
        QVERIFY(c.waitClosed(3000));
        QTRY_COMPARE(server->clients(), 0);
    }

    void manyClientsFanOut_data() { impl_data(); }
    void manyClientsFanOut()
    {
        QFETCH(QString, impl);
        auto server = makeServer(impl, false);
        QVERIFY(server->startListening(QHostAddress::LocalHost, 0, nullptr));
        std::vector<std::unique_ptr<Client>> clients;
        for (int i = 0; i < 8; ++i) {
            clients.push_back(std::make_unique<Client>());
            QVERIFY(clients.back()->connectTo(server->port()));
            clients.back()->nextJson();
        }
        QTRY_COMPARE(server->clients(), 8);
        server->publish(batch(5));
        for (auto &c : clients) QCOMPARE(c->nextJson().value(u"items").toArray().size(), 5);
    }
};

QTEST_GUILESS_MAIN(TestStreamServers)
#include "tst_stream_servers.moc"
