// SPDX-License-Identifier: MIT
#pragma once

#include "packet/packet.h"

#include <QIODevice>
#include <QList>
#include <QString>
#include <QStringList>
#include <functional>
#include <map>
#include <memory>

namespace wh {

class IExporter
{
public:
    virtual ~IExporter() = default;
    virtual QString id() const = 0;
    virtual QString displayName() const = 0;
    virtual QString fileSuffix() const = 0;
    virtual bool write(QIODevice &out, const QList<Packet> &packets, QString *error) const = 0;
};

class ExporterRegistry
{
public:
    using Factory = std::function<std::unique_ptr<IExporter>()>;

    static ExporterRegistry &instance();

    void registerExporter(const QString &id, Factory f);
    std::unique_ptr<IExporter> create(const QString &id) const;
    QStringList ids() const;
    QString fileDialogFilter() const;
    QString idForFilter(const QString &filter) const;

private:
    std::map<QString, Factory> m_factories;
};

std::unique_ptr<IExporter> makeCsvExporter();
std::unique_ptr<IExporter> makeTextExporter();
std::unique_ptr<IExporter> makeJsonLinesExporter();

}
