
#include "presentation_state.h"

#include <QCoreApplication>
#include <QSettings>

namespace wh {
namespace {
QString tr(const char *s) { return QCoreApplication::translate("Presentation", s); }
constexpr int kSessionVersion = 1;
}

QString backendDisplayName(const CaptureController &ctl)
{
    for (const auto &b : ctl.backends())
        if (b.id == ctl.backendId()) return b.displayName;
    return ctl.backendId();
}

ControlsState controlsFor(const CaptureController &ctl, const QString &interfaceName)
{
    const bool capturing = ctl.state() == CaptureController::State::Capturing;
    ControlsState c;
    c.canStart = !capturing && !interfaceName.isEmpty();
    c.canStop = capturing;
    c.configEditable = !capturing;
    c.caption = capturing ? tr("WareHound — capturing on %1").arg(interfaceName) : QStringLiteral("WareHound");
    return c;
}

StatusLine statusFor(const CaptureController &ctl)
{
    const auto c = ctl.counters();
    return {tr("Captured: %1").arg(c.received),
            tr("Shown: %1 / %2").arg(ctl.proxy()->rowCount()).arg(ctl.model()->rowCount()),
            tr("Dropped: %1").arg(c.kernelDropped + c.queueDropped),
            backendDisplayName(ctl)};
}

QString summaryHtml(const TrafficStats &s, const capture::CaptureCounters &c, qint64 elapsedMs)
{
    const double secs = elapsedMs / 1000.0;
    const double pps  = secs > 0 ? s.totalPackets() / secs : 0;
    const double mbps = secs > 0 ? s.totalBytes() * 8.0 / (secs * 1e6) : 0;
    return tr("<b>Packets:</b> %1 &nbsp; <b>Data:</b> %2<br>"
              "<b>Duration:</b> %3 s &nbsp; <b>Rate:</b> %4 pkt/s, %5 Mbit/s<br>"
              "<b>Talkers:</b> %6 &nbsp; <b>Protocols:</b> %7<br>"
              "<b>Dropped:</b> kernel %8, UI queue %9")
        .arg(s.totalPackets()).arg(TrafficStats::formatBytes(s.totalBytes()))
        .arg(secs, 0, 'f', 1).arg(pps, 0, 'f', 1).arg(mbps, 0, 'f', 3)
        .arg(s.uniqueTalkers()).arg(s.protocolCount())
        .arg(c.kernelDropped).arg(c.queueDropped);
}

SessionMemento SessionMemento::load()
{
    QSettings s;
    s.beginGroup(QStringLiteral("session"));
    if (s.value(QStringLiteral("version")).toInt() != kSessionVersion) return {};
    return {s.value(QStringLiteral("backend")).toString(), s.value(QStringLiteral("interface")).toString(),
            s.value(QStringLiteral("bpf")).toString(), s.value(QStringLiteral("filter")).toString()};
}

void SessionMemento::save() const
{
    QSettings s;
    s.beginGroup(QStringLiteral("session"));
    s.setValue(QStringLiteral("version"), kSessionVersion);
    s.setValue(QStringLiteral("backend"), backend);
    s.setValue(QStringLiteral("interface"), interfaceName);
    s.setValue(QStringLiteral("bpf"), bpf);
    s.setValue(QStringLiteral("filter"), filter);
}

}
