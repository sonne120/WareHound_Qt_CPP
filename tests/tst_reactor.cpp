// SPDX-License-Identifier: MIT
#include "io/reactor.h"

#include <QTest>
#include <atomic>
#include <thread>
#include <unistd.h>

using namespace wh::io;
using namespace std::chrono_literals;

Q_DECLARE_METATYPE(Reactor::Backend)

class TestReactor : public QObject
{
    Q_OBJECT
    static std::pair<Fd, Fd> makePipe()
    {
        int p[2];
        if (::pipe(p) != 0) qFatal("pipe");
        return {Fd(p[0]), Fd(p[1])};
    }

private slots:
    // The same suite runs against every backend available on this OS.
    void backends_data()
    {
        QTest::addColumn<Reactor::Backend>("backend");
        for (Reactor::Backend b : Reactor::availableBackends())
            QTest::newRow(Reactor::name(b)) << b;
    }

    void readableDispatch_data() { backends_data(); }
    void readableDispatch()
    {
        QFETCH(Reactor::Backend, backend);
        Reactor r(backend);
        auto [rd, wr] = makePipe();
        int calls = 0;
        r.add(rd.get(), Event::Readable, [&](std::uint32_t ev) {
            QVERIFY(ev & Event::Readable);
            char buf[16];
            QCOMPARE(::read(rd.get(), buf, sizeof buf), ssize_t(3));
            ++calls;
        });
        QCOMPARE(r.poll(10ms), 0);                              // nothing yet: times out
        QCOMPARE(::write(wr.get(), "abc", 3), ssize_t(3));
        QCOMPARE(r.poll(1000ms), 1);
        QCOMPARE(calls, 1);
    }

    void removeInsideHandler_data() { backends_data(); }
    void removeInsideHandler()
    {
        QFETCH(Reactor::Backend, backend);
        Reactor r(backend);
        auto [rd1, wr1] = makePipe();
        auto [rd2, wr2] = makePipe();
        int second = 0;
        // Whichever fires first removes the other: the other must not be called.
        r.add(rd1.get(), Event::Readable, [&, fd2 = rd2.get(), fd1 = rd1.get()](std::uint32_t) { r.remove(fd2); r.remove(fd1); });
        r.add(rd2.get(), Event::Readable, [&, fd2 = rd2.get(), fd1 = rd1.get()](std::uint32_t) { ++second; r.remove(fd1); r.remove(fd2); });
        ::write(wr1.get(), "x", 1);
        ::write(wr2.get(), "y", 1);
        r.poll(1000ms);
        QCOMPARE(r.size(), std::size_t(0));
        QVERIFY(second <= 1);
    }

    void writableInterest_data() { backends_data(); }
    void writableInterest()
    {
        QFETCH(Reactor::Backend, backend);
        Reactor r(backend);
        auto [rd, wr] = makePipe();
        bool writable = false;
        r.add(wr.get(), Event::Writable, [&](std::uint32_t ev) { writable = ev & Event::Writable; });
        r.poll(1000ms);
        QVERIFY(writable);
    }

    void stopAndPostFromAnotherThread_data() { backends_data(); }
    void stopAndPostFromAnotherThread()
    {
        QFETCH(Reactor::Backend, backend);
        Reactor r(backend);
        std::atomic<int> tasks{0};
        std::thread t([&] { r.run(); });              // blocks in epoll_wait/kevent/poll forever
        for (int i = 0; i < 100; ++i) r.post([&] { ++tasks; });
        QTRY_COMPARE(tasks.load(), 100);
        r.stop();
        t.join();                                     // would hang if the wake-up did not work
        QVERIFY(r.stopRequested());
    }
};

QTEST_APPLESS_MAIN(TestReactor)
#include "tst_reactor.moc"
