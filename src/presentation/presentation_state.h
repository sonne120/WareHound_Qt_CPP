#pragma once

#include "capture_controller.h"

#include <QString>

namespace wh {

// View-independent snapshots that both the presenter and the view-model publish.

struct ControlsState
{
    bool canStart = false;
    bool canStop = false;
    bool configEditable = true;    // backend, interface and BPF can be changed
    QString caption;

    bool operator==(const ControlsState &) const = default;
};

struct StatusLine
{
    QString captured;
    QString shown;
    QString dropped;
    QString backend;

    bool operator==(const StatusLine &) const = default;
};

ControlsState controlsFor(const CaptureController &ctl, const QString &interfaceName);
StatusLine statusFor(const CaptureController &ctl);
QString backendDisplayName(const CaptureController &ctl);
QString summaryHtml(const TrafficStats &stats, const capture::CaptureCounters &counters, qint64 elapsedMs);

// Memento of the capture session, stored in QSettings and shared by both front-ends.
struct SessionMemento
{
    QString backend;
    QString interfaceName;
    QString bpf;
    QString filter;

    static SessionMemento load();
    void save() const;
};

}
