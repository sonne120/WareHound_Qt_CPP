// SPDX-License-Identifier: MIT
#include "capture_controller.h"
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

    wh::CaptureController controller;
    if (cli.isSet(backendOpt) && !controller.setBackend(cli.value(backendOpt)))
        qWarning("Unknown backend %s", qPrintable(cli.value(backendOpt)));

    wh::MainWindow window(&controller);
    if (cli.isSet(ifaceOpt)) window.selectInterface(cli.value(ifaceOpt));
    window.show();

    if (cli.isSet(startOpt))
        QTimer::singleShot(0, &window, &wh::MainWindow::startCaptureNow);

    return app.exec();
}
