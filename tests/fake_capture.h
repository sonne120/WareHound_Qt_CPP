// SPDX-License-Identifier: MIT
#pragma once

#include "capture_controller.h"
#include "packet/frame_parser.h"
#include "test_frames.h"

#include <QSettings>
#include <QStandardPaths>

namespace wh::test {

// Test double for ICaptureSource: no sockets, the test decides when packets "arrive".
class FakeSource : public capture::ICaptureSource
{
public:
    explicit FakeSource(QString id) : m_id(std::move(id)) {}

    QString backendId() const override { return m_id; }
    QList<capture::InterfaceInfo> interfaces() const override
    {
        return {{QStringLiteral("eth0"), QStringLiteral("eth0 (fake)")}, {QStringLiteral("lo"), QStringLiteral("lo (fake)")}};
    }
    bool start(const capture::CaptureOptions &o) override
    {
        if (failNextStart) { emit errorOccurred(QStringLiteral("permission denied")); return false; }
        lastOptions = o;
        m_running = true;
        emit started();
        return true;
    }
    void stop() override
    {
        if (!m_running) return;
        m_running = false;
        emit stopped();
    }
    bool isRunning() const override { return m_running; }
    capture::CaptureCounters counters() const override { return {m_received, 0, 0}; }

    void deliver(int tcp, int udp)
    {
        QList<Packet> batch;
        auto add = [&](const QByteArray &f) {
            batch << *FrameParser::parse(reinterpret_cast<const std::uint8_t *>(f.constData()), std::size_t(f.size()),
                                         ++m_received);
        };
        for (int i = 0; i < tcp; ++i) add(ethernetIpv4(6, 20, 51000, 443, TcpFlag::ACK));
        for (int i = 0; i < udp; ++i) add(ethernetIpv4(17, 8, 53000, 53));
        emit packetsReady(batch);
    }

    capture::CaptureOptions lastOptions;
    bool failNextStart = false;

private:
    QString m_id;
    bool m_running = false;
    quint64 m_received = 0;
};

// Controller wired to two fake backends; `current` always points at the live source.
struct FakeRig
{
    FakeSource *current = nullptr;
    CaptureController controller{
        [] {
            return QList<capture::BackendInfo>{{QStringLiteral("fake"), QStringLiteral("Fake A"), QStringLiteral("test")},
                                               {QStringLiteral("fake2"), QStringLiteral("Fake B"), QStringLiteral("test")}};
        },
        [this](const QString &id) -> std::unique_ptr<capture::ICaptureSource> {
            if (!id.startsWith(u"fake")) return nullptr;
            auto s = std::make_unique<FakeSource>(id);
            current = s.get();
            return s;
        }};
};

inline void isolateSettings()
{
    QStandardPaths::setTestModeEnabled(true);
    QSettings().clear();
}

}
