// SPDX-License-Identifier: MIT
#include "exporters.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>

namespace wh {
namespace {

QString csvField(const QString &s)
{
    if (!s.contains(QLatin1Char(',')) && !s.contains(QLatin1Char('"')) && !s.contains(QLatin1Char('\n')))
        return s;
    QString q = s;
    q.replace(QLatin1Char('"'), QStringLiteral("\"\""));
    return QLatin1Char('"') + q + QLatin1Char('"');
}

class CsvExporter final : public IExporter
{
public:
    QString id() const override { return QStringLiteral("csv"); }
    QString displayName() const override { return QStringLiteral("CSV"); }
    QString fileSuffix() const override { return QStringLiteral("csv"); }
    bool write(QIODevice &out, const QList<Packet> &packets, QString *) const override
    {
        QTextStream s(&out);
        s << "No.,Time,Source,Src port,Destination,Dst port,Protocol,Length,Info\n";
        for (const Packet &p : packets) {
            s << p->number << ',' << p->timestamp.toString(Qt::ISODateWithMs) << ','
              << csvField(p->srcIp) << ',' << p->srcPort << ','
              << csvField(p->dstIp) << ',' << p->dstPort << ','
              << csvField(p->protocol) << ',' << p->length << ',' << csvField(p->info) << '\n';
        }
        s.flush();
        return s.status() == QTextStream::Ok;
    }
};

class TextExporter final : public IExporter
{
public:
    QString id() const override { return QStringLiteral("txt"); }
    QString displayName() const override { return QStringLiteral("Text report"); }
    QString fileSuffix() const override { return QStringLiteral("txt"); }
    bool write(QIODevice &out, const QList<Packet> &packets, QString *) const override
    {
        QTextStream s(&out);
        s << "WareHound capture report\n"
          << "Generated: " << QDateTime::currentDateTime().toString(Qt::ISODate) << '\n'
          << "Packets:   " << packets.size() << '\n' << QString(80, QLatin1Char('=')) << "\n\n";
        for (const Packet &p : packets) {
            s << "Packet #" << p->number << '\n'
              << "  Time:     " << p->timestamp.toString(QStringLiteral("hh:mm:ss.zzz")) << '\n'
              << "  Protocol: " << p->protocol << '\n'
              << "  Source:   " << p->srcIp << ':' << p->srcPort << " (" << p->srcMac << ")\n"
              << "  Dest:     " << p->dstIp << ':' << p->dstPort << " (" << p->dstMac << ")\n"
              << "  Length:   " << p->length << " bytes\n"
              << "  Info:     " << p->info << '\n' << QString(80, QLatin1Char('-')) << '\n';
        }
        s.flush();
        return s.status() == QTextStream::Ok;
    }
};

class JsonLinesExporter final : public IExporter
{
public:
    QString id() const override { return QStringLiteral("jsonl"); }
    QString displayName() const override { return QStringLiteral("JSON Lines"); }
    QString fileSuffix() const override { return QStringLiteral("jsonl"); }
    bool write(QIODevice &out, const QList<Packet> &packets, QString *error) const override
    {
        for (const Packet &p : packets) {
            const QJsonObject o{
                {QStringLiteral("no"), qint64(p->number)},
                {QStringLiteral("ts"), p->timestamp.toString(Qt::ISODateWithMs)},
                {QStringLiteral("src"), p->srcIp}, {QStringLiteral("sport"), p->srcPort},
                {QStringLiteral("dst"), p->dstIp}, {QStringLiteral("dport"), p->dstPort},
                {QStringLiteral("proto"), p->protocol}, {QStringLiteral("len"), qint64(p->length)},
                {QStringLiteral("info"), p->info},
            };
            if (out.write(QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n') < 0) {
                if (error) *error = out.errorString();
                return false;
            }
        }
        return true;
    }
};

} // namespace

Q_GLOBAL_STATIC(ExporterRegistry, g_registry)

ExporterRegistry &ExporterRegistry::instance()
{
    ExporterRegistry *r = g_registry();
    static const bool builtins = [r] {
        r->registerExporter(QStringLiteral("csv"), makeCsvExporter);
        r->registerExporter(QStringLiteral("txt"), makeTextExporter);
        r->registerExporter(QStringLiteral("jsonl"), makeJsonLinesExporter);
        return true;
    }();
    Q_UNUSED(builtins);
    return *r;
}

void ExporterRegistry::registerExporter(const QString &id, Factory f) { m_factories[id] = std::move(f); }

std::unique_ptr<IExporter> ExporterRegistry::create(const QString &id) const
{
    const auto it = m_factories.find(id);
    return it == m_factories.end() ? nullptr : it->second();
}

QStringList ExporterRegistry::ids() const
{
    QStringList out;
    for (const auto &[id, f] : m_factories) out << id;
    return out;
}

QString ExporterRegistry::fileDialogFilter() const
{
    QStringList parts;
    for (const auto &[id, f] : m_factories) {
        const auto e = f();
        parts << QStringLiteral("%1 (*.%2)").arg(e->displayName(), e->fileSuffix());
    }
    return parts.join(QStringLiteral(";;"));
}

QString ExporterRegistry::idForFilter(const QString &filter) const
{
    for (const auto &[id, f] : m_factories)
        if (filter.contains(QStringLiteral("*.") + f()->fileSuffix())) return id;
    return QStringLiteral("csv");
}

std::unique_ptr<IExporter> makeCsvExporter()       { return std::make_unique<CsvExporter>(); }
std::unique_ptr<IExporter> makeTextExporter()      { return std::make_unique<TextExporter>(); }
std::unique_ptr<IExporter> makeJsonLinesExporter() { return std::make_unique<JsonLinesExporter>(); }

} // namespace wh
