// SPDX-License-Identifier: MIT
#pragma once

#include "capture_source.h"
#include "packet_batcher.h"

#include <atomic>
#include <memory>

namespace sniff { class Pipeline; }

namespace wh::capture {

// Adapter over libsniffer's lock-free Mapper/Shuffler/Reducer pipeline.
// libsniffer calls raw_packet_callback on its capture thread; we parse there
// and hand packets to the GUI through the PacketBatcher.
class LibsnifferSource final : public ICaptureSource
{
    Q_OBJECT
public:
    explicit LibsnifferSource(QObject *parent = nullptr);
    ~LibsnifferSource() override;

    QString backendId() const override { return QStringLiteral("libsniffer"); }
    QList<InterfaceInfo> interfaces() const override;
    bool start(const CaptureOptions &options) override;
    void stop() override;
    bool isRunning() const override { return m_running.load(); }
    CaptureCounters counters() const override;

private:
    PacketBatcher                    m_batcher;
    std::unique_ptr<sniff::Pipeline> m_pipeline;
    CaptureOptions                   m_options;
    std::atomic<bool>                m_running{false};
    std::atomic<quint64>             m_received{0};
};

} // namespace wh::capture
