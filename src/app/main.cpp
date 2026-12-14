// SPDX-License-Identifier: MIT
#include "capture_controller.h"
#include "capture_presenter.h"
#include "mainwindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>


using namespace Qt::StringLiterals;

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName(u"Sonne"_s);
    QApplication::setOrganizationDomain(u"github.com/sonne120"_s);
    QApplication::setApplicationName(u"WareHound"_s);
    QApplication::setApplicationVersion(QStringLiteral(WAREHOUND_VERSION));

    qRegisterMetaType<wh::Packet>();
    qRegisterMetaType<QList<wh::Packet>>();

    QCommandLineParser cli;
    cli.setApplicationDescription(u"Qt 6 network packet analyzer"_s);
    cli.addHelpOption();
    cli.addVersionOption();
    const QCommandLineOption backendOpt(u"backend"_s, u"Capture backend: rawsocket (Linux), pcap, libsniffer."_s, u"id"_s);
    const QCommandLineOption ifaceOpt(u"interface"_s, u"Interface to select, e.g. en0."_s, u"name"_s);
    const QCommandLineOption startOpt(u"start"_s, u"Start capturing immediately."_s);
    cli.addOptions({backendOpt, ifaceOpt, startOpt});
    cli.process(app);

    app.setStyleSheet(u"QLineEdit[invalid=\"true\"] { border: 1px solid #d33; border-radius: 3px; }"_s);

    // Composition root: Model façade, Passive View and Presenter meet only here.
    wh::CaptureController controller;
    wh::MainWindow window(controller.proxy());
    wh::CapturePresenter presenter(&window, &controller);
    window.bind(&presenter);
    presenter.attach();

    if (cli.isSet(backendOpt)) presenter.onBackendSelected(cli.value(backendOpt));
    if (cli.isSet(ifaceOpt)) presenter.selectInterface(cli.value(ifaceOpt));
    window.show();

    if (cli.isSet(startOpt))
        QTimer::singleShot(0, &presenter, &wh::CapturePresenter::onStartRequested);

    return app.exec();
}
