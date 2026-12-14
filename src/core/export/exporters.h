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

// Strategy for writing packets to a stream. The UI never writes files itself:
// it asks the registry for an exporter and hands it a QSaveFile.
class IExporter
{
public:
    virtual ~IExporter() = default;
    virtual QString id() const = 0;                 // "csv"
    virtual QString displayName() const = 0;        // "CSV (comma separated)"
    virtual QString fileSuffix() const = 0;         // "csv"
    virtual bool write(QIODevice &out, const QList<Packet> &packets, QString *error) const = 0;
};

// Factory Method + registry (Ezust 16.1): exporters are created by id, so a
// new format is one registerExporter() call and no UI change.
class ExporterRegistry
{
public:
    using Factory = std::function<std::unique_ptr<IExporter>()>;

    static ExporterRegistry &instance();          // Q_GLOBAL_STATIC-backed

    void registerExporter(const QString &id, Factory f);
    std::unique_ptr<IExporter> create(const QString &id) const;
    QStringList ids() const;
    QString fileDialogFilter() const;              // "CSV (*.csv);;Text (*.txt)"
    QString idForFilter(const QString &filter) const;

private:
    std::map<QString, Factory> m_factories;
};

// Built-ins
std::unique_ptr<IExporter> makeCsvExporter();
std::unique_ptr<IExporter> makeTextExporter();
std::unique_ptr<IExporter> makeJsonLinesExporter();

} // namespace wh
