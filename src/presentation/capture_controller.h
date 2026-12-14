// SPDX-License-Identifier: MIT
#pragma once

#include "capture_factory.h"
#include "filter/filter_expr.h"
#include "model/packet_filter_proxy.h"
#include "model/packet_table_model.h"
#include "stats/traffic_stats.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <functional>
#include <memory>

namespace wh {

class CaptureController : public QObject
{
    Q_OBJECT
public:
    enum class State { Idle, Capturing };
    Q_ENUM(State)

    // Injected so tests can drive the controller with a fake capture source.
    using BackendLister = std::function<QList<capture::BackendInfo>()>;
    using SourceFactory = std::function<std::unique_ptr<capture::ICaptureSource>(const QString &id)>;

    explicit CaptureController(QObject *parent = nullptr);
    CaptureController(BackendLister lister, SourceFactory factory, QObject *parent = nullptr);
    ~CaptureController() override;

    PacketTableModel *model() const { return m_model; }
    PacketFilterProxy *proxy() const { return m_proxy; }
    const TrafficStats &stats() const { return m_stats; }

    QList<capture::BackendInfo> backends() const { return m_lister(); }
    QString backendId() const { return m_backendId; }
    bool setBackend(const QString &id);
    QList<capture::InterfaceInfo> interfaces() const;
    bool start(const capture::CaptureOptions &options);
    void stop();
    void clear();
    State state() const { return m_state; }
    capture::CaptureCounters counters() const;
    qint64 elapsedMs() const { return m_state == State::Capturing ? m_clock.elapsed() : m_lastDurationMs; }

    filter::ParseResult validateFilter(const QString &text) const { return filter::parse(text); }
    bool applyFilter(const QString &text);
    QString filterText() const { return m_filterText; }

    bool exportPackets(const QString &path, const QString &exporterId, bool visibleOnly, QString *error) const;

signals:
    void stateChanged(wh::CaptureController::State state);
    void backendChanged(const QString &id);
    void errorOccurred(const QString &message);
    void packetsAppended(int count);
    void statsTick();
    void filterChanged(const QString &text);

private:
    void onBatch(const QList<Packet> &batch);
    void setState(State s);

    BackendLister                             m_lister;
    SourceFactory                             m_factory;
    PacketTableModel                         *m_model;
    PacketFilterProxy                        *m_proxy;
    TrafficStats                              m_stats;
    std::unique_ptr<capture::ICaptureSource>  m_source;
    QString                                   m_backendId;
    State                                     m_state = State::Idle;
    QTimer                                    m_tick;
    QElapsedTimer                             m_clock;
    qint64                                    m_lastDurationMs = 0;
    QString                                   m_filterText;
};

}
