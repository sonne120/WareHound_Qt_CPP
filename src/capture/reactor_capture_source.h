// SPDX-License-Identifier: MIT
#pragma once

#include "capture_source.h"
#include "packet/frame_parser.h"
#include "packet_batcher.h"
#include "io/reactor.h"

#include <atomic>
#include <memory>
#include <thread>

namespace wh::capture {

class ReactorCaptureSource : public ICaptureSource
{
    Q_OBJECT
public:
    explicit ReactorCaptureSource(QObject *parent = nullptr);
    ~ReactorCaptureSource() override;

    bool start(const CaptureOptions &options) final;
    void stop() final;
    bool isRunning() const final { return m_running.load(); }
    CaptureCounters counters() const override;

    QString reactorBackend() const { return m_reactorName; }

protected:
    virtual bool openDevice(const CaptureOptions &options, QString *error) = 0;
    virtual void attach(io::Reactor &reactor) = 0;
    virtual void detach(io::Reactor &reactor) = 0;
    virtual void closeDevice() = 0;
    virtual void refreshKernelStats() {}

    void deliver(const std::uint8_t *data, std::size_t len, const QDateTime &ts, LinkType link);
    void addKernelDrops(quint64 n) { m_kernelDropped.store(n, std::memory_order_relaxed); }
    const CaptureOptions &options() const { return m_options; }

private:
    void threadMain();

    CaptureOptions                m_options;
    PacketBatcher                 m_batcher;
    std::unique_ptr<io::Reactor>  m_reactor;
    std::thread                   m_thread;
    std::atomic<bool>             m_running{false};
    std::atomic<quint64>          m_received{0};
    std::atomic<quint64>          m_kernelDropped{0};
    QString                       m_reactorName;
};

}
