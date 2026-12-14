// SPDX-License-Identifier: MIT
// MVP: the presenter's UI decisions, checked against a recording fake view. No widgets.
#include "capture_presenter.h"
#include "capture_view.h"
#include "fake_capture.h"

#include <QTest>

using namespace wh;

class FakeView : public ICaptureView
{
public:
    void showBackends(const QList<capture::BackendInfo> &b, const QString &c) override { backends = b; currentBackend = c; }
    void showInterfaces(const QList<capture::InterfaceInfo> &i, const QString &c) override { interfaces = i; currentInterface = c; }
    void showBpf(const QString &b) override { bpf = b; }
    void showControls(const ControlsState &s) override { controls = s; ++controlsUpdates; }
    void showFilterText(const QString &t) override { filterText = t; }
    void showFilterState(const FilterState &s) override { filter = s; }
    void showStatus(const StatusLine &s) override { status = s; }
    void showStatistics(const TrafficStats &s, const capture::CaptureCounters &, qint64) override { statsPackets = s.totalPackets(); }
    void showMessage(const QString &t) override { messages << t; }
    void showError(const QString &title, const QString &) override { errors << title; }
    void clearPacketDetails() override { ++detailsCleared; }

    QList<capture::BackendInfo> backends;
    QString currentBackend;
    QList<capture::InterfaceInfo> interfaces;
    QString currentInterface, bpf, filterText;
    ControlsState controls;
    int controlsUpdates = 0;
    FilterState filter;
    StatusLine status;
    quint64 statsPackets = 0;
    QStringList messages, errors;
    int detailsCleared = 0;
};

class TestPresenter : public QObject
{
    Q_OBJECT
private slots:
    void init() { test::isolateSettings(); }

    void attachRendersInitialState()
    {
        test::FakeRig rig;
        FakeView view;
        CapturePresenter p(&view, &rig.controller);
        p.attach();
        QCOMPARE(view.backends.size(), 2);
        QCOMPARE(view.currentBackend, QStringLiteral("fake"));
        QCOMPARE(view.currentInterface, QStringLiteral("eth0"));       // first interface preselected
        QVERIFY(view.controls.canStart);
        QVERIFY(!view.controls.canStop);
        QVERIFY(view.controls.configEditable);
        QCOMPARE(view.status.backend, QStringLiteral("Fake A"));
    }

    void startAndStopDriveTheControls()
    {
        test::FakeRig rig;
        FakeView view;
        CapturePresenter p(&view, &rig.controller);
        p.attach();
        p.onInterfaceSelected(QStringLiteral("lo"));
        p.onBpfEdited(QStringLiteral("  tcp port 443 "));
        p.onStartRequested();

        QCOMPARE(rig.current->lastOptions.interfaceName, QStringLiteral("lo"));
        QCOMPARE(rig.current->lastOptions.bpfFilter, QStringLiteral("tcp port 443"));
        QVERIFY(!view.controls.canStart);
        QVERIFY(view.controls.canStop);
        QVERIFY(!view.controls.configEditable);                      // can't switch backend mid-capture
        QVERIFY(view.controls.caption.contains(u"lo"));

        rig.current->deliver(3, 2);
        QCOMPARE(view.status.captured, QStringLiteral("Captured: 5"));
        QCOMPARE(view.status.shown, QStringLiteral("Shown: 5 / 5"));

        p.onStopRequested();
        QVERIFY(view.controls.canStart);
        QCOMPARE(view.statsPackets, quint64(5));                     // final stats pushed on stop
    }

    void startWithoutInterfaceIsAnError()
    {
        test::FakeRig rig;
        FakeView view;
        CapturePresenter p(&view, &rig.controller);
        p.attach();
        p.onInterfaceSelected(QString());
        QVERIFY(!view.controls.canStart);
        p.onStartRequested();
        QCOMPARE(view.errors, QStringList{QStringLiteral("No interface")});
    }

    void captureErrorsReachTheView()
    {
        test::FakeRig rig;
        FakeView view;
        CapturePresenter p(&view, &rig.controller);
        p.attach();
        rig.current->failNextStart = true;
        p.onStartRequested();
        QCOMPARE(view.errors, QStringList{QStringLiteral("Capture error")});
        QVERIFY(view.controls.canStart);
    }

    void filterValidationDebounceAndUndo()
    {
        test::FakeRig rig;
        FakeView view;
        CapturePresenter p(&view, &rig.controller);
        p.attach();
        rig.current->deliver(3, 2);

        p.onFilterEdited(QStringLiteral("(tcp"));
        QCOMPARE(view.filter.kind, FilterState::Kind::Invalid);
        QCOMPARE(view.filter.errorPosition, 4);
        QTest::qWait(FilterSession::kDebounceMs + 100);
        QCOMPARE(rig.controller.proxy()->rowCount(), 5);              // invalid: never applied

        p.onFilterEdited(QStringLiteral("dns"));
        QCOMPARE(view.filter.kind, FilterState::Kind::Valid);
        QCOMPARE(rig.controller.proxy()->rowCount(), 5);              // not yet: debounce pending
        QTRY_COMPARE(rig.controller.proxy()->rowCount(), 2);
        QCOMPARE(view.status.shown, QStringLiteral("Shown: 2 / 5"));
        QVERIFY(p.hasActiveFilter());

        p.onFilterEdited(QStringLiteral("tcp"));
        p.onFilterSubmitted();                                       // Enter: no waiting
        QCOMPARE(rig.controller.proxy()->rowCount(), 3);

        p.undoStack()->undo();                                       // back to "dns"
        QCOMPARE(view.filterText, QStringLiteral("dns"));
        QCOMPARE(rig.controller.proxy()->rowCount(), 2);
        p.undoStack()->undo();                                       // back to no filter
        QCOMPARE(view.filterText, QString());
        QCOMPARE(view.filter.kind, FilterState::Kind::Empty);
        QCOMPARE(rig.controller.proxy()->rowCount(), 5);
    }

    void sessionMementoRoundTrip()
    {
        {
            test::FakeRig rig;
            FakeView view;
            CapturePresenter p(&view, &rig.controller);
            p.attach();
            p.onBackendSelected(QStringLiteral("fake2"));
            QCOMPARE(view.currentBackend, QStringLiteral("fake2"));
            p.onInterfaceSelected(QStringLiteral("lo"));
            p.onBpfEdited(QStringLiteral("udp"));
            p.onFilterEdited(QStringLiteral("port 53"));
            p.onFilterSubmitted();
            p.onClosing();
        }
        test::FakeRig rig;
        FakeView view;
        CapturePresenter p(&view, &rig.controller);
        p.attach();
        QCOMPARE(view.currentBackend, QStringLiteral("fake2"));
        QCOMPARE(view.currentInterface, QStringLiteral("lo"));
        QCOMPARE(view.bpf, QStringLiteral("udp"));
        QCOMPARE(view.filterText, QStringLiteral("port 53"));
        QCOMPARE(rig.controller.filterText(), QStringLiteral("port 53"));
    }

    void backendCannotChangeWhileCapturing()
    {
        test::FakeRig rig;
        FakeView view;
        CapturePresenter p(&view, &rig.controller);
        p.attach();
        p.onStartRequested();
        p.onBackendSelected(QStringLiteral("fake2"));
        QCOMPARE(view.currentBackend, QStringLiteral("fake"));        // combo snapped back
        QCOMPARE(view.errors.size(), 1);
    }

    void clearResetsDetails()
    {
        test::FakeRig rig;
        FakeView view;
        CapturePresenter p(&view, &rig.controller);
        p.attach();
        rig.current->deliver(2, 0);
        p.onClearRequested();
        QCOMPARE(view.detailsCleared, 1);
        QCOMPARE(view.status.shown, QStringLiteral("Shown: 0 / 0"));
    }
};

QTEST_MAIN(TestPresenter)
#include "tst_presenter.moc"
