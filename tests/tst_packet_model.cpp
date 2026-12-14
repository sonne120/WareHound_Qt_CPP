// SPDX-License-Identifier: MIT
#include "export/exporters.h"
#include "filter/filter_expr.h"
#include "model/packet_filter_proxy.h"
#include "model/packet_table_model.h"
#include "packet/frame_parser.h"
#include "stats/traffic_stats.h"
#include "test_frames.h"

#include <QAbstractItemModelTester>
#include <QBuffer>
#include <QSignalSpy>
#include <QTest>

using namespace wh;

static QList<Packet> makeBatch(int n, quint64 start = 1)
{
    QList<Packet> out;
    for (int i = 0; i < n; ++i) {
        const QByteArray f = i % 2 ? test::ethernetIpv4(17, 8, 53000, 53) : test::ethernetIpv4(6, 20, 51000, 443, TcpFlag::ACK);
        out << *FrameParser::parse(reinterpret_cast<const std::uint8_t *>(f.constData()), std::size_t(f.size()), start + quint64(i));
    }
    return out;
}

class TestPacketModel : public QObject
{
    Q_OBJECT
private slots:
    void contractHolds()
    {
        PacketTableModel model(nullptr, 50);
        QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        model.append(makeBatch(30));
        model.append(makeBatch(40, 31));          // overflows: evicts the oldest 20
        QCOMPARE(model.rowCount(), 50);
        QCOMPARE(model.evicted(), quint64(20));
        QCOMPARE(model.packetAt(0)->number, quint64(21));
        model.clear();
        QCOMPARE(model.rowCount(), 0);
    }

    void batchLargerThanCapacityKeepsTail()
    {
        PacketTableModel model(nullptr, 10);
        model.append(makeBatch(25));
        QCOMPARE(model.rowCount(), 10);
        QCOMPARE(model.packetAt(9)->number, quint64(25));
    }

    void proxyFiltersIncrementally()
    {
        PacketTableModel model;
        PacketFilterProxy proxy;
        proxy.setSourceModel(&model);
        QAbstractItemModelTester tester(&proxy, QAbstractItemModelTester::FailureReportingMode::QtTest);

        proxy.setExpression(*filter::parse(QStringLiteral("dns")).expression);
        model.append(makeBatch(10));
        QCOMPARE(proxy.rowCount(), 5);
        model.append(makeBatch(4, 11));
        QCOMPARE(proxy.rowCount(), 7);
        proxy.setExpression({});
        QCOMPARE(proxy.rowCount(), 14);
    }

    void statsRanking()
    {
        TrafficStats s(3);
        s.addBatch(makeBatch(10));
        QCOMPARE(s.totalPackets(), quint64(10));
        const auto top = s.topProtocols();
        QCOMPARE(top.size(), 2);
        QCOMPARE(top.front().counter.packets, quint64(5));
        for (int i = 0; i < 5; ++i) s.sampleRate();
        QCOMPARE(int(s.packetsPerSecond().size()), 3);              // window bounded
        QCOMPARE(TrafficStats::formatBytes(1536), QStringLiteral("1.50 KB"));
    }

    void csvEscapesQuotesWithoutMutatingPackets()
    {
        QList<Packet> batch = makeBatch(1);
        batch[0].edit().info = QStringLiteral("say \"hi\", ok");
        const Packet original = batch[0];
        QBuffer buf;
        buf.open(QIODevice::WriteOnly);
        auto csv = ExporterRegistry::instance().create(QStringLiteral("csv"));
        QVERIFY(csv->write(buf, batch, nullptr));
        QVERIFY(buf.data().contains("\"say \"\"hi\"\", ok\""));
        QCOMPARE(original->info, QStringLiteral("say \"hi\", ok"));   // the old exporter modified the packet
    }

    void registryLists()
    {
        const QStringList ids = ExporterRegistry::instance().ids();
        QVERIFY(ids.contains(QStringLiteral("csv")) && ids.contains(QStringLiteral("jsonl")));
        QCOMPARE(ExporterRegistry::instance().idForFilter(QStringLiteral("JSON Lines (*.jsonl)")), QStringLiteral("jsonl"));
    }

    void flyweightCopyIsShallow()
    {
        const Packet a = makeBatch(1).front();
        Packet b = a;
        QCOMPARE(a->raw.constData(), b->raw.constData());          // same buffer
        b.edit().info = QStringLiteral("changed");                    // detach on write
        QVERIFY(a->info != b->info);
    }
};

QTEST_MAIN(TestPacketModel)
#include "tst_packet_model.moc"
