// SPDX-License-Identifier: MIT
#pragma once

#include "capture_source.h"
#include "stats/traffic_stats.h"

#include <QWidget>

class QLabel;
class QTableWidget;
class QLineSeries;
class QValueAxis;
class QPieSeries;
class QHorizontalBarSeries;
class QBarCategoryAxis;

namespace wh {

// View only: renders a TrafficStats snapshot. Knows nothing about capture.
class StatsPanel : public QWidget
{
    Q_OBJECT
public:
    explicit StatsPanel(QWidget *parent = nullptr);
    void render(const TrafficStats &stats, const capture::CaptureCounters &counters, qint64 elapsedMs);

private:
    QLabel               *m_summary;
    QLineSeries          *m_pps;
    QValueAxis           *m_ppsX;
    QValueAxis           *m_ppsY;
    QPieSeries           *m_protocols;
    QHorizontalBarSeries *m_talkers;
    QBarCategoryAxis     *m_talkersY;
    QValueAxis           *m_talkersX;
    QTableWidget         *m_ports;
};

} // namespace wh
