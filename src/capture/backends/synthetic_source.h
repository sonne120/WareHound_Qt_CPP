// SPDX-License-Identifier: MIT
#pragma once

#include "capture_source.h"
#include "packet_batcher.h"

#include <QRandomGenerator>
#include <QTimer>
#include <atomic>

namespace wh::capture {

// Generates realistic Ethernet frames (TCP/UDP/DNS/ARP/ICMP/IPv6) at a fixed
// rate and runs them through the real FrameParser. Needs no privileges:
// used for demos, UI work and the end-to-end tests.
class SyntheticSource final : public ICaptureSource
{
    Q_OBJECT
public:
    explicit SyntheticSource(QObject *parent = nullptr);
    ~SyntheticSource() override;

    QString backendId() const override { return QStringLiteral("synthetic"); }
    QList<InterfaceInfo> interfaces() const override;
    bool start(const CaptureOptions &options) override;
    void stop() override;
    bool isRunning() const override { return m_timer.isActive(); }
    CaptureCounters counters() const override;

    void setPacketsPerSecond(int pps) { m_pps = pps; }
    static QByteArray makeFrame(QRandomGenerator &rng, quint64 n);

private:
    void tick();

    PacketBatcher        m_batcher;
    QTimer               m_timer;
    QRandomGenerator     m_rng{0x5748};
    CaptureOptions       m_options;
    int                  m_pps = 400;
    double               m_carry = 0;
    std::atomic<quint64> m_received{0};
};

} // namespace wh::capture
