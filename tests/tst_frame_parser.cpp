// SPDX-License-Identifier: MIT
#include "packet/frame_parser.h"
#include "test_frames.h"

#include <QTest>

using namespace wh;

class TestFrameParser : public QObject
{
    Q_OBJECT
    static Packet parse(const QByteArray &f, LinkType link = LinkType::Ethernet)
    {
        auto p = FrameParser::parse(reinterpret_cast<const std::uint8_t *>(f.constData()), std::size_t(f.size()),
                                    1, QDateTime::currentDateTime(), link);
        return p ? *p : Packet();
    }

private slots:
    void tcpSynAck()
    {
        const Packet p = parse(test::ethernetIpv4(6, 20, 51000, 443, TcpFlag::SYN | TcpFlag::ACK));
        QCOMPARE(p->protocol, QStringLiteral("TCP"));
        QCOMPARE(p->srcIp, QStringLiteral("10.0.0.1"));
        QCOMPARE(p->dstIp, QStringLiteral("192.168.1.20"));
        QCOMPARE(p->srcPort, quint16(51000));
        QCOMPARE(p->dstPort, quint16(443));
        QVERIFY(p.hasFlag(TcpFlag::SYN) && p.hasFlag(TcpFlag::ACK));
        QVERIFY(p->info.contains(QStringLiteral("[SYN, ACK]")));
        QCOMPARE(p->srcMac, QStringLiteral("66:77:88:99:aa:bb"));
    }

    void vlanTaggedUdpDns()
    {
        const Packet p = parse(test::ethernetIpv4(17, 8, 53000, 53, 0, /*vlan*/ true));
        QCOMPARE(p->protocol, QStringLiteral("DNS"));
        QCOMPARE(p->dstPort, quint16(53));
    }

    void ipv6WithHopByHopHeader()
    {
        const Packet p = parse(test::ethernetIpv6Udp(5000, 6000, true));
        QCOMPARE(p->ipProto, quint8(17));
        QCOMPARE(p->srcIp, QStringLiteral("fe80::1"));
        QCOMPARE(p->dstIp, QStringLiteral("2001:db8::2"));
        QCOMPARE(p->srcPort, quint16(5000));
        QCOMPARE(p->dstPort, quint16(6000));
    }

    void arp()
    {
        const Packet p = parse(test::arpRequest());
        QCOMPARE(p->protocol, QStringLiteral("ARP"));
        QCOMPARE(p->info, QStringLiteral("Who has 192.168.1.7? Tell 192.168.1.1"));
    }

    void nonFirstFragmentHasNoPorts()
    {
        QByteArray f = test::ethernetIpv4(6, 20, 1234, 80, TcpFlag::SYN);
        test::put16(f, 14 + 6, 0x0010);                         // fragment offset 16
        const Packet p = parse(f);
        QCOMPARE(p->srcPort, quint16(0));
        QVERIFY(p->info.endsWith(QStringLiteral("(fragment)")));
    }

    void bsdLoopbackLinkType()
    {
        const QByteArray eth = test::ethernetIpv4(17, 8, 1, 2);
        QByteArray f = QByteArray("\x02\x00\x00\x00", 4) + eth.mid(14);    // AF_INET, little-endian host
        const Packet p = parse(f, LinkType::Null);
        QCOMPARE(p->protocol, QStringLiteral("UDP"));
        QCOMPARE(p->srcIp, QStringLiteral("10.0.0.1"));
    }

    // Every prefix of a valid frame must parse without crashing (fuzz-lite).
    void truncatedFramesNeverCrash()
    {
        const QByteArray frames[] = {test::ethernetIpv4(6, 20, 1, 2), test::ethernetIpv6Udp(1, 2, true), test::arpRequest()};
        for (const QByteArray &full : frames)
            for (int n = 0; n <= full.size(); ++n)
                FrameParser::parse(reinterpret_cast<const std::uint8_t *>(full.constData()), std::size_t(n), 1);
        QVERIFY(true);
    }

    void benchmarkParse()
    {
        const QByteArray f = test::ethernetIpv4(6, 20, 51000, 443, TcpFlag::ACK);
        const QDateTime now = QDateTime::currentDateTime();
        QBENCHMARK {
            auto p = FrameParser::parse(reinterpret_cast<const std::uint8_t *>(f.constData()), std::size_t(f.size()), 1, now,
                                        LinkType::Ethernet, false);
            Q_UNUSED(p);
        }
    }
};

QTEST_APPLESS_MAIN(TestFrameParser)
#include "tst_frame_parser.moc"
