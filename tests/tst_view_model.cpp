// SPDX-License-Identifier: MIT
// MVVM: the view-model's properties and NOTIFY signals, as QML would observe them.
#include "capture_view_model.h"
#include "fake_capture.h"

#include <QSignalSpy>
#include <QTest>

using namespace wh;

class TestViewModel : public QObject
{
    Q_OBJECT
private slots:
    void init() { test::isolateSettings(); }

    void propertiesAreReadableThroughTheMetaObject()
    {
        test::FakeRig rig;
        CaptureViewModel vm(&rig.controller);
        // QML only sees what the meta-object exposes.
        QCOMPARE(vm.property("backendIndex").toInt(), 0);
        QCOMPARE(vm.property("backends").toList().size(), 2);
        QCOMPARE(vm.property("interfaces").toList().first().toMap().value(QStringLiteral("name")).toString(),
                 QStringLiteral("eth0"));
        QVERIFY(vm.property("canStart").toBool());
        QVERIFY(vm.property("packets").value<QAbstractItemModel *>() == rig.controller.proxy());
    }

    void writingPropertiesLikeABinding()
    {
        test::FakeRig rig;
        CaptureViewModel vm(&rig.controller);
        QSignalSpy backends(&vm, &CaptureViewModel::backendsChanged);
        QSignalSpy interfaces(&vm, &CaptureViewModel::interfacesChanged);

        QVERIFY(vm.setProperty("backendIndex", 1));
        QCOMPARE(rig.controller.backendId(), QStringLiteral("fake2"));
        QVERIFY(backends.count() >= 1);
        QVERIFY(interfaces.count() >= 1);

        vm.setProperty("interfaceIndex", 1);
        vm.setProperty("bpf", QStringLiteral("icmp"));
        vm.start();
        QCOMPARE(rig.current->lastOptions.interfaceName, QStringLiteral("lo"));
        QCOMPARE(rig.current->lastOptions.bpfFilter, QStringLiteral("icmp"));
    }

    void controlsFollowCaptureState()
    {
        test::FakeRig rig;
        CaptureViewModel vm(&rig.controller);
        QSignalSpy controls(&vm, &CaptureViewModel::controlsChanged);
        vm.start();
        QVERIFY(vm.capturing());
        QVERIFY(!vm.canStart());
        QVERIFY(vm.canStop());
        QVERIFY(!vm.configEditable());
        QCOMPARE(controls.count(), 1);
        vm.stop();
        QVERIFY(vm.canStart());
        QCOMPARE(controls.count(), 2);
    }

    void filterStateAndUndo()
    {
        test::FakeRig rig;
        CaptureViewModel vm(&rig.controller);
        rig.current->deliver(4, 1);
        QSignalSpy state(&vm, &CaptureViewModel::filterStateChanged);
        QSignalSpy text(&vm, &CaptureViewModel::filterTextChanged);
        QSignalSpy undo(&vm, &CaptureViewModel::undoChanged);

        vm.setFilterText(QStringLiteral("tcp and"));
        QCOMPARE(vm.filterKind(), CaptureViewModel::FilterKind::Invalid);
        vm.setFilterText(QStringLiteral("tcp"));
        QCOMPARE(vm.filterKind(), CaptureViewModel::FilterKind::Valid);
        QCOMPARE(state.count(), 2);
        vm.submitFilter();
        QCOMPARE(vm.packets()->rowCount(), 4);
        QVERIFY(vm.canUndo());
        QVERIFY(undo.count() >= 1);

        text.clear();
        vm.undo();
        QCOMPARE(vm.filterText(), QString());
        QCOMPARE(text.count(), 1);                                   // the QML TextField follows
        QCOMPARE(vm.packets()->rowCount(), 5);
        QVERIFY(vm.canRedo());
    }

    void statusAndStatistics()
    {
        test::FakeRig rig;
        CaptureViewModel vm(&rig.controller);
        QSignalSpy status(&vm, &CaptureViewModel::statusChanged);
        vm.start();
        rig.current->deliver(3, 1);
        QVERIFY(status.count() >= 1);
        QCOMPARE(vm.statusCaptured(), QStringLiteral("Captured: 4"));

        QSignalSpy stats(&vm, &CaptureViewModel::statisticsChanged);
        vm.stop();                                                   // stop emits a final stats tick
        QCOMPARE(stats.count(), 1);
        const QVariantList protocols = vm.protocols();
        QCOMPARE(protocols.size(), 2);
        QCOMPARE(protocols.first().toMap().value(QStringLiteral("name")).toString(), QStringLiteral("TCP"));
        QCOMPARE(protocols.first().toMap().value(QStringLiteral("share")).toDouble(), 0.75);
    }

    void packetDetailsForQml()
    {
        test::FakeRig rig;
        CaptureViewModel vm(&rig.controller);
        rig.current->deliver(1, 0);
        const QVariantMap d = vm.packetDetails(0);
        const QVariantList layers = d.value(QStringLiteral("layers")).toList();
        QCOMPARE(layers.first().toMap().value(QStringLiteral("title")).toString(), QStringLiteral("Frame 1"));
        QVERIFY(d.value(QStringLiteral("hex")).toString().startsWith(u"0000"));
        QVERIFY(vm.packetDetails(99).isEmpty());
    }

    void sessionIsSharedWithTheWidgetsFrontEnd()
    {
        {
            test::FakeRig rig;
            CaptureViewModel vm(&rig.controller);
            vm.setBackendIndex(1);
            vm.setInterfaceIndex(1);
            vm.setFilterText(QStringLiteral("udp"));
            vm.submitFilter();
            vm.saveSession();
        }
        const SessionMemento m = SessionMemento::load();
        QCOMPARE(m.backend, QStringLiteral("fake2"));
        QCOMPARE(m.interfaceName, QStringLiteral("lo"));
        QCOMPARE(m.filter, QStringLiteral("udp"));

        test::FakeRig rig;
        CaptureViewModel vm(&rig.controller);
        vm.restoreSession();
        QCOMPARE(vm.backendIndex(), 1);
        QCOMPARE(vm.interfaceIndex(), 1);
        QCOMPARE(vm.filterText(), QStringLiteral("udp"));
    }
};

QTEST_MAIN(TestViewModel)
#include "tst_view_model.moc"
