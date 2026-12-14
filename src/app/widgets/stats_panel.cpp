// SPDX-License-Identifier: MIT
#include "stats_panel.h"

#include <QBarCategoryAxis>
#include <QBarSet>
#include <QChart>
#include <QChartView>
#include <QGroupBox>
#include <QHeaderView>
#include <QHorizontalBarSeries>
#include <QLabel>
#include <QLineSeries>
#include <QPieSeries>
#include <QPieSlice>
#include <QTableWidget>
#include <QValueAxis>
#include <QVBoxLayout>

namespace wh {
namespace {

QChartView *chartView(QChart *chart, int minHeight)
{
    chart->setMargins(QMargins(2, 2, 2, 2));
    chart->setBackgroundRoundness(0);
    auto *v = new QChartView(chart);
    v->setRenderHint(QPainter::Antialiasing);
    v->setMinimumHeight(minHeight);
    return v;
}

QGroupBox *boxed(const QString &title, QWidget *w)
{
    auto *box = new QGroupBox(title);
    auto *l = new QVBoxLayout(box);
    l->setContentsMargins(4, 4, 4, 4);
    l->addWidget(w);
    return box;
}

} // namespace

StatsPanel::StatsPanel(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);

    m_summary = new QLabel(tr("No capture yet."));
    m_summary->setTextFormat(Qt::RichText);
    m_summary->setWordWrap(true);
    layout->addWidget(boxed(tr("Capture summary"), m_summary));

    auto *pps = new QChart;
    pps->legend()->hide();
    m_pps = new QLineSeries;
    pps->addSeries(m_pps);
    m_ppsX = new QValueAxis;
    m_ppsX->setRange(-60, 0);
    m_ppsX->setLabelFormat(QStringLiteral("%d"));
    m_ppsY = new QValueAxis;
    m_ppsY->setLabelFormat(QStringLiteral("%d"));
    pps->addAxis(m_ppsX, Qt::AlignBottom);
    pps->addAxis(m_ppsY, Qt::AlignLeft);
    m_pps->attachAxis(m_ppsX);
    m_pps->attachAxis(m_ppsY);
    layout->addWidget(boxed(tr("Packets / second (last 60 s)"), chartView(pps, 160)));

    auto *proto = new QChart;
    proto->legend()->setAlignment(Qt::AlignRight);
    m_protocols = new QPieSeries;
    m_protocols->setHoleSize(0.4);
    proto->addSeries(m_protocols);
    layout->addWidget(boxed(tr("Protocols"), chartView(proto, 180)));

    auto *talk = new QChart;
    talk->legend()->hide();
    m_talkers = new QHorizontalBarSeries;
    talk->addSeries(m_talkers);
    m_talkersY = new QBarCategoryAxis;
    QFont small = m_talkersY->labelsFont();                 // eight IPv4/IPv6 labels must fit unelided
    small.setPointSizeF(small.pointSizeF() * 0.85);
    m_talkersY->setLabelsFont(small);
    m_talkersX = new QValueAxis;
    m_talkersX->setLabelFormat(QStringLiteral("%d"));
    talk->addAxis(m_talkersX, Qt::AlignBottom);
    talk->addAxis(m_talkersY, Qt::AlignLeft);
    m_talkers->attachAxis(m_talkersX);
    m_talkers->attachAxis(m_talkersY);
    layout->addWidget(boxed(tr("Top talkers (source IP)"), chartView(talk, 280)));

    m_ports = new QTableWidget(0, 3);
    m_ports->setHorizontalHeaderLabels({tr("Port"), tr("Packets"), tr("Bytes")});
    m_ports->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_ports->setSelectionMode(QAbstractItemView::NoSelection);
    m_ports->verticalHeader()->hide();
    m_ports->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_ports->setMinimumHeight(160);
    layout->addWidget(boxed(tr("Top ports"), m_ports));
    layout->addStretch();
}

void StatsPanel::render(const TrafficStats &s, const capture::CaptureCounters &c, qint64 elapsedMs)
{
    const double secs = elapsedMs / 1000.0;
    const double pps  = secs > 0 ? s.totalPackets() / secs : 0;
    const double mbps = secs > 0 ? s.totalBytes() * 8.0 / (secs * 1e6) : 0;
    m_summary->setText(tr("<b>Packets:</b> %1 &nbsp; <b>Data:</b> %2<br>"
                          "<b>Duration:</b> %3 s &nbsp; <b>Rate:</b> %4 pkt/s, %5 Mbit/s<br>"
                          "<b>Talkers:</b> %6 &nbsp; <b>Protocols:</b> %7<br>"
                          "<b>Dropped:</b> kernel %8, UI queue %9")
                           .arg(s.totalPackets()).arg(TrafficStats::formatBytes(s.totalBytes()))
                           .arg(secs, 0, 'f', 1).arg(pps, 0, 'f', 1).arg(mbps, 0, 'f', 3)
                           .arg(s.uniqueTalkers()).arg(s.protocolCount())
                           .arg(c.kernelDropped).arg(c.queueDropped));

    // packets/sec: newest sample at x = 0
    QList<QPointF> pts;
    const auto &h = s.packetsPerSecond();
    double maxY = 1;
    for (std::size_t i = 0; i < h.size(); ++i) {
        pts.append(QPointF(double(i) - double(h.size() - 1), double(h[i])));
        maxY = std::max(maxY, double(h[i]));
    }
    m_pps->replace(pts);
    m_ppsY->setRange(0, maxY * 1.2);

    m_protocols->clear();
    for (const RankedRow &r : s.topProtocols(10)) {
        const double pct = s.totalPackets() ? 100.0 * r.counter.packets / s.totalPackets() : 0;
        m_protocols->append(QStringLiteral("%1 %2%").arg(r.key).arg(pct, 0, 'f', 1), double(r.counter.packets));
    }

    m_talkers->clear();
    auto *set = new QBarSet(tr("packets"));
    QStringList cats;
    double maxX = 1;
    const QList<RankedRow> talkers = s.topTalkers(8);
    for (auto it = talkers.crbegin(); it != talkers.crend(); ++it) {     // axis lists bottom-up
        *set << double(it->counter.packets);
        cats << it->key;
        maxX = std::max(maxX, double(it->counter.packets));
    }
    m_talkers->append(set);
    m_talkersY->clear();
    m_talkersY->append(cats);
    m_talkersX->setRange(0, maxX * 1.1);

    const QList<RankedRow> ports = s.topPorts(10);
    m_ports->setRowCount(int(ports.size()));
    for (int i = 0; i < ports.size(); ++i) {
        auto cell = [](const QString &t, bool right) {
            auto *item = new QTableWidgetItem(t);
            if (right) item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            return item;
        };
        m_ports->setItem(i, 0, cell(ports[i].key, false));
        m_ports->setItem(i, 1, cell(QString::number(ports[i].counter.packets), true));
        m_ports->setItem(i, 2, cell(TrafficStats::formatBytes(ports[i].counter.bytes), true));
    }
}

} // namespace wh
