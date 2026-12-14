// SPDX-License-Identifier: MIT
#include "capture_controller.h"
#include "mainwindow.h"
#include "net/jwt.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QStyleHints>
#include <QDateTime>
#include <QJsonObject>
#include <QTimer>

#include <cstdio>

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
    const QCommandLineOption backendOpt(u"backend"_s, u"Capture backend: rawsocket, pcap, libsniffer, synthetic."_s, u"id"_s);
    const QCommandLineOption ifaceOpt(u"interface"_s, u"Interface to select, e.g. en0."_s, u"name"_s);
    const QCommandLineOption startOpt(u"start"_s, u"Start capturing immediately."_s);
    const QCommandLineOption mintOpt(u"mint-token"_s,
        u"Print a 1-hour stream token signed with $WAREHOUND_STREAM_SECRET and exit."_s, u"subject"_s);
    const QCommandLineOption streamOpt(u"stream"_s, u"Start the live stream server: qt or reactor."_s, u"impl"_s);
    const QCommandLineOption portOpt(u"stream-port"_s, u"Stream server port (default 9555)."_s, u"port"_s, u"9555"_s);
    cli.addOptions({backendOpt, ifaceOpt, startOpt, mintOpt, streamOpt, portOpt});
    cli.process(app);

    if (cli.isSet(mintOpt)) {
        const QByteArray secret = qgetenv("WAREHOUND_STREAM_SECRET");
        if (secret.size() < 16) {
            std::fputs("WAREHOUND_STREAM_SECRET must be set (>= 16 bytes)\n", stderr);
            return 1;
        }
        const QJsonObject claims{{u"sub"_s, cli.value(mintOpt)},
                                 {u"iss"_s, u"warehound"_s},
                                 {u"aud"_s, u"warehound-stream"_s},
                                 {u"scope"_s, u"stream:read"_s},
                                 {u"iat"_s, QDateTime::currentSecsSinceEpoch()},
                                 {u"exp"_s, QDateTime::currentSecsSinceEpoch() + 3600}};
        std::puts(wh::net::jwt::sign(claims, secret).constData());
        return 0;
    }

    // Red border for an invalid display filter (dynamic property selector).
    app.setStyleSheet(u"QLineEdit[invalid=\"true\"] { border: 1px solid #d33; border-radius: 3px; }"_s);

    // Composition root: the only place where concrete classes meet.
    wh::CaptureController controller;
    if (cli.isSet(backendOpt) && !controller.setBackend(cli.value(backendOpt)))
        qWarning("Unknown backend %s", qPrintable(cli.value(backendOpt)));

    wh::MainWindow window(&controller);
    if (cli.isSet(ifaceOpt)) window.selectInterface(cli.value(ifaceOpt));
    window.show();

    if (cli.isSet(streamOpt)) {
        const auto impl = cli.value(streamOpt) == u"reactor" ? wh::CaptureController::StreamImpl::Reactor
                                                             : wh::CaptureController::StreamImpl::QtThreads;
        QString error;
        if (!controller.startStreaming(impl, cli.value(portOpt).toUShort(), &error))
            qWarning("stream server: %s", qPrintable(error));
    }
    if (cli.isSet(startOpt))
        QTimer::singleShot(0, &window, &wh::MainWindow::startCaptureNow);

    return app.exec();
}
