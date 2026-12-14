// SPDX-License-Identifier: MIT
#pragma once

#include "capture_source.h"
#include "capture_factory.h"
#include "filter_session.h"
#include "presentation_state.h"
#include "stats/traffic_stats.h"

#include <QList>
#include <QString>

namespace wh {

// MVP, Passive View: everything the presenter may tell the screen.
// The view decides nothing; it renders what it is given and forwards user intents.
class ICaptureView
{
public:
    virtual ~ICaptureView() = default;

    virtual void showBackends(const QList<capture::BackendInfo> &backends, const QString &current) = 0;
    virtual void showInterfaces(const QList<capture::InterfaceInfo> &interfaces, const QString &current) = 0;
    virtual void showBpf(const QString &bpf) = 0;
    virtual void showControls(const ControlsState &state) = 0;
    virtual void showFilterText(const QString &text) = 0;
    virtual void showFilterState(const FilterState &state) = 0;
    virtual void showStatus(const StatusLine &status) = 0;
    virtual void showStatistics(const TrafficStats &stats, const capture::CaptureCounters &counters, qint64 elapsedMs) = 0;
    virtual void showMessage(const QString &text) = 0;
    virtual void showError(const QString &title, const QString &text) = 0;
    virtual void clearPacketDetails() = 0;
};

}
