// SPDX-License-Identifier: MIT
#include "capture_factory.h"
#include "packet_batcher.h"

#include <QSignalSpy>
#include <algorithm>
#include <QTest>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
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
        QVERIFY(std::any_of(all.cbegin(), all.cend(), [](const BackendInfo &b) { return b.id == u"pcap"; }));
        for (const BackendInfo &b : all) {
            auto src = CaptureBackendFactory::create(b.id);
            QVERIFY2(src, qPrintable(b.id));
            QCOMPARE(src->backendId(), b.id);
        }
        QVERIFY(!CaptureBackendFactory::create(QStringLiteral("nope")));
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
        const int s = ::socket(AF_INET, SOCK_DGRAM, 0);       // plain POSIX: no QtNetwork needed
        sockaddr_in to{};
        to.sin_family = AF_INET;
        to.sin_port = htons(54321);
        to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        for (int i = 0; i < 5; ++i)
            ::sendto(s, "x", 1, 0, reinterpret_cast<const sockaddr *>(&to), sizeof to);
        ::close(s);
        QTRY_VERIFY(ready.count() > 0);
        const Packet p = ready.front().at(0).value<QList<Packet>>().front();
        QCOMPARE(p->dstPort, quint16(54321));
        src->stop();
#endif
    }
};

QTEST_GUILESS_MAIN(TestCapture)
#include "tst_capture.moc"
