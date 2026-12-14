// SPDX-License-Identifier: MIT
#include "filter/filter_expr.h"
#include "packet/frame_parser.h"
#include "test_frames.h"

#include <QTest>

using namespace wh;

class TestFilter : public QObject
{
    Q_OBJECT
    Packet m_tcp, m_dns, m_arp;

private slots:
    void initTestCase()
    {
        auto mk = [](const QByteArray &f) {
            return *FrameParser::parse(reinterpret_cast<const std::uint8_t *>(f.constData()), std::size_t(f.size()), 1);
        };
        m_tcp = mk(test::ethernetIpv4(6, 20 + 1000, 51000, 443, TcpFlag::ACK));
        m_dns  = mk(test::ethernetIpv4(17, 8, 53000, 53));
        m_arp  = mk(test::arpRequest());
    }

    void matches_data()
    {
        QTest::addColumn<QString>("expr");
        QTest::addColumn<bool>("tcp");
        QTest::addColumn<bool>("dns");
        QTest::addColumn<bool>("arp");

        QTest::newRow("empty")              << QString()                          << true  << true  << true;
        QTest::newRow("protocol word")      << QStringLiteral("tcp")              << true  << false << false;
        QTest::newRow("udp matches dns")    << QStringLiteral("udp")              << false << true  << false;
        QTest::newRow("bare port")          << QStringLiteral("443")              << true  << false << false;
        QTest::newRow("bpf style port")     << QStringLiteral("port 53")          << false << true  << false;
        QTest::newRow("or")                 << QStringLiteral("dns or arp")       << false << true  << true;
        QTest::newRow("implicit and")       << QStringLiteral("tcp 443")          << true  << false << false;
        QTest::newRow("not")                << QStringLiteral("not arp")          << true  << true  << false;
        QTest::newRow("ip.src ==")          << QStringLiteral("ip.src == 10.0.0.1") << true << true << false;
        QTest::newRow("ip.addr")            << QStringLiteral("ip.addr == 192.168.1.7") << false << false << true;
        QTest::newRow("len >")              << QStringLiteral("len > 500")        << true  << false << false;
        QTest::newRow("parens")             << QStringLiteral("(tcp or dns) and not port 53") << true << false << false;
        QTest::newRow("contains")           << QStringLiteral("info contains who") << false << false << true;
        QTest::newRow("free text")          << QStringLiteral("192.168.1")        << true  << true  << true;
        QTest::newRow("!= on any field")    << QStringLiteral("port != 443")      << false << true  << false;
        QTest::newRow("&& ||")              << QStringLiteral("tcp && port 443 || arp") << true << false << true;
    }

    void matches()
    {
        QFETCH(QString, expr);
        QFETCH(bool, tcp);
        QFETCH(bool, dns);
        QFETCH(bool, arp);
        const filter::ParseResult r = filter::parse(expr);
        QVERIFY2(r, qPrintable(r.error ? r.error->message : QString()));
        QCOMPARE(r.expression->matches(m_tcp), tcp);
        QCOMPARE(r.expression->matches(m_dns), dns);
        QCOMPARE(r.expression->matches(m_arp), arp);
    }

    void errors_data()
    {
        QTest::addColumn<QString>("expr");
        QTest::addColumn<int>("position");
        QTest::newRow("missing paren")   << QStringLiteral("(tcp or udp")   << 11;
        QTest::newRow("dangling op")     << QStringLiteral("ip.src ==")     << 9;
        QTest::newRow("bad number")      << QStringLiteral("port == https") << 8;
        QTest::newRow("quote")           << QStringLiteral("\"abc")         << 0;
        QTest::newRow("stray paren")     << QStringLiteral("tcp )")         << 4;
    }

    void errors()
    {
        QFETCH(QString, expr);
        QFETCH(int, position);
        const filter::ParseResult r = filter::parse(expr);
        QVERIFY(!r);
        QCOMPARE(r.error->position, position);
    }

    void canonicalForm()
    {
        QCOMPARE(filter::parse(QStringLiteral("tcp and not port 22 or arp")).expression->toString(),
                 QStringLiteral("((proto == tcp and not port == 22) or proto == arp)"));
    }
};

QTEST_APPLESS_MAIN(TestFilter)
#include "tst_filter.moc"
