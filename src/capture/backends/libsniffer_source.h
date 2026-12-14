// SPDX-License-Identifier: MIT
#pragma once

#include "capture_source.h"
#include "packet_batcher.h"

#include <atomic>
#include <memory>

namespace sniff { class Pipeline; }

namespace wh::capture {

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

}
