// SPDX-License-Identifier: MIT
#include "capture_factory.h"
#include "backends/synthetic_source.h"
#include "packet_batcher.h"

#include <QSignalSpy>
#include <QTest>
#include <QUdpSocket>
#include <unistd.h>

using namespace wh;
using namespace wh::capture;

class TestCapture : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase() { qRegisterMetaType<QList<Packet>>(); }

    void factoryListsBackends()
    {
        const auto all = CaptureBackendFactory::available();
        QVERIFY(!all.isEmpty());
        QCOMPARE(all.back().id, QStringLiteral("synthetic"));
        for (const BackendInfo &b : all) {
            auto src = CaptureBackendFactory::create(b.id);
            QVERIFY2(src, qPrintable(b.id));
            QCOMPARE(src->backendId(), b.id);
        }
        QVERIFY(!CaptureBackendFactory::create(QStringLiteral("nope")));
    }

    void syntheticEndToEnd()
    {
        SyntheticSource src;
        src.setPacketsPerSecond(2000);
        QSignalSpy ready(&src, &ICaptureSource::packetsReady);
        QSignalSpy started(&src, &ICaptureSource::started);
        CaptureOptions o;
        o.interfaceName = src.interfaces().front().name;
        QVERIFY(src.start(o));
        QCOMPARE(started.count(), 1);
        QTRY_VERIFY(ready.count() >= 3);
        src.stop();
        QVERIFY(!src.isRunning());

        quint64 last = 0;
        for (const auto &args : std::as_const(ready))
            for (const Packet &p : args.at(0).value<QList<Packet>>()) {
                QVERIFY(p->number > last);                   // strictly increasing
                last = p->number;
                QVERIFY(!p->protocol.isEmpty());
            }
        QCOMPARE(src.counters().received, last);
    }

    void batcherDropsWhenFull()
    {
        PacketBatcher batcher;
        batcher.configure(std::chrono::milliseconds(20), 10);
        QSignalSpy ready(&batcher, &PacketBatcher::batchReady);
        for (int i = 0; i < 25; ++i) batcher.push(Packet());
        QCOMPARE(batcher.dropped(), quint64(15));
        batcher.start();
        QTRY_COMPARE(ready.count(), 1);
        QCOMPARE(ready.front().at(0).value<QList<Packet>>().size(), 10);
    }

    // Real AF_PACKET + epoll capture on loopback: needs CAP_NET_RAW.
    void rawSocketOnLoopback()
    {
#ifndef Q_OS_LINUX
        QSKIP("AF_PACKET is Linux-only");
#else
        if (::geteuid() != 0) QSKIP("needs root / CAP_NET_RAW");
        auto src = CaptureBackendFactory::create(QStringLiteral("rawsocket"));
        QSignalSpy ready(src.get(), &ICaptureSource::packetsReady);
        CaptureOptions o;
        o.interfaceName = QStringLiteral("lo");
        o.bpfFilter = QStringLiteral("udp port 54321");
        QVERIFY(src->start(o));
        QUdpSocket s;
        for (int i = 0; i < 5; ++i) s.writeDatagram("x", QHostAddress::LocalHost, 54321);
        QTRY_VERIFY(ready.count() > 0);
        const Packet p = ready.front().at(0).value<QList<Packet>>().front();
        QCOMPARE(p->dstPort, quint16(54321));
        src->stop();
#endif
    }
};

QTEST_GUILESS_MAIN(TestCapture)
#include "tst_capture.moc"
