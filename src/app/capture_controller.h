// SPDX-License-Identifier: MIT
#pragma once

#include "capture_factory.h"
#include "filter/filter_expr.h"
#include "model/packet_filter_proxy.h"
#include "model/packet_table_model.h"
#include "net/stream_publisher.h"
#include "stats/traffic_stats.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <memory>

namespace wh {

// Controller of the MVC triad and Facade (Ezust 16.3) over capture,
// models, statistics, export and streaming. The window talks to this one
// class; it never touches a capture backend or a socket directly.
class CaptureController : public QObject
{
    Q_OBJECT
public:
    enum class State { Idle, Capturing };
    Q_ENUM(State)

    enum class StreamImpl { QtThreads, Reactor };
    Q_ENUM(StreamImpl)

    explicit CaptureController(QObject *parent = nullptr);
    ~CaptureController() override;

    // models (owned)
    PacketTableModel *model() const { return m_model; }
    PacketFilterProxy *proxy() const { return m_proxy; }
    const TrafficStats &stats() const { return m_stats; }

    // capture
    QList<capture::BackendInfo> backends() const { return capture::CaptureBackendFactory::available(); }
    QString backendId() const { return m_backendId; }
    bool setBackend(const QString &id);
    QList<capture::InterfaceInfo> interfaces() const;
    bool start(const capture::CaptureOptions &options);
    void stop();
    void clear();
    State state() const { return m_state; }
    capture::CaptureCounters counters() const;
    qint64 elapsedMs() const { return m_state == State::Capturing ? m_clock.elapsed() : m_lastDurationMs; }

    // display filter
    filter::ParseResult validateFilter(const QString &text) const { return filter::parse(text); }
    bool applyFilter(const QString &text);
    QString filterText() const { return m_filterText; }

    // export (QSaveFile: atomic, never a half-written file)
    bool exportPackets(const QString &path, const QString &exporterId, bool visibleOnly, QString *error) const;

    // live stream to other front-ends
    bool startStreaming(StreamImpl impl, quint16 port, QString *error);
    void stopStreaming();
    const net::IStreamPublisher *stream() const { return m_stream.get(); }

signals:
    void stateChanged(wh::CaptureController::State state);
    void backendChanged(const QString &id);
    void errorOccurred(const QString &message);
    void packetsAppended(int count);
    void statsTick();
    void filterChanged(const QString &text);
    void streamChanged();

private:
    void onBatch(const QList<Packet> &batch);
    void setState(State s);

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
    std::unique_ptr<net::IStreamPublisher>    m_stream;
};

} // namespace wh
