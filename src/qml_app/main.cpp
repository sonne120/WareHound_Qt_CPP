// SPDX-License-Identifier: MIT
#include "capture_controller.h"
#include "capture_view_model.h"

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QUrl>

using namespace Qt::StringLiterals;

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName(u"Sonne"_s);
    QGuiApplication::setOrganizationDomain(u"github.com/sonne120"_s);
    QGuiApplication::setApplicationName(u"WareHound"_s);
    QGuiApplication::setApplicationVersion(QStringLiteral(WAREHOUND_VERSION));
    QQuickStyle::setStyle(u"Fusion"_s);

    qRegisterMetaType<wh::Packet>();
    qRegisterMetaType<QList<wh::Packet>>();

    QCommandLineParser cli;
    cli.setApplicationDescription(u"WareHound, QML front-end (MVVM)"_s);
    cli.addHelpOption();
    const QCommandLineOption startOpt(u"start"_s, u"Start capturing immediately."_s);
    cli.addOption(startOpt);
    cli.process(app);

    // Composition root: the same Model façade as the Widgets app, a different View.
    wh::CaptureController controller;
    wh::CaptureViewModel viewModel(&controller);
    viewModel.restoreSession();
    qmlRegisterSingletonInstance("WareHound", 1, 0, "Capture", &viewModel);
    qmlRegisterUncreatableType<wh::CaptureViewModel>("WareHound", 1, 0, "CaptureViewModel", u"enums only"_s);

    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); },
                     Qt::QueuedConnection);
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    engine.loadFromModule(u"WareHoundUi"_s, u"Main"_s);
#else
    engine.load(QUrl(u"qrc:/WareHoundUi/qml/Main.qml"_s));
#endif
    if (cli.isSet(startOpt)) viewModel.start();

    const int rc = app.exec();
    viewModel.saveSession();
    return rc;
}
