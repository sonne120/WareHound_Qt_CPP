// SPDX-License-Identifier: MIT
#include "libsniffer_source.h"

#include "packet/frame_parser.h"

#include <sniff/capture/device_scanner.hpp>
#include <sniff/sniff.hpp>

namespace wh::capture {

LibsnifferSource::LibsnifferSource(QObject *parent) : ICaptureSource(parent)
{
    connect(&m_batcher, &PacketBatcher::batchReady, this, &ICaptureSource::packetsReady);
}

LibsnifferSource::~LibsnifferSource() { stop(); }

QList<InterfaceInfo> LibsnifferSource::interfaces() const
{
    QList<InterfaceInfo> out;
    try {
        const std::vector<std::string> labels = sniff::capture::DeviceScanner::ListDevices();
        for (int i = 0; i < int(labels.size()); ++i)
            out.append({QString::fromStdString(sniff::capture::DeviceScanner::GetDeviceNameAt(i)),
                        QString::fromStdString(labels[std::size_t(i)])});
    } catch (const std::exception &e) {
        qCWarning(lcCapture) << "libsniffer device scan failed:" << e.what();
    }
    return out;
}

bool LibsnifferSource::start(const CaptureOptions &options)
{
    if (m_running.load()) { emit errorOccurred(tr("Capture is already running")); return false; }
    m_options = options;
    m_received.store(0);

    sniff::PipelineConfig cfg;
    cfg.interface_name = options.interfaceName.toStdString();
    cfg.bpf_filter     = options.bpfFilter.toStdString();
    cfg.snaplen        = options.snaplen;
    cfg.num_mappers    = 2;
    cfg.num_reducers   = 2;
    cfg.raw_packet_callback = [this](const uint8_t *data, uint32_t len) {     // libsniffer thread
        const quint64 n = m_received.fetch_add(1, std::memory_order_relaxed) + 1;
        if (auto p = FrameParser::parse(data, len, n, QDateTime::currentDateTime(),
                                        LinkType::Ethernet, m_options.keepRawBytes))
            m_batcher.push(std::move(*p));
    };

    m_batcher.configure(options.batchInterval, options.maxPending);
    m_batcher.clear();
    try {
        m_pipeline = std::make_unique<sniff::Pipeline>(std::move(cfg));
        m_pipeline->start();
    } catch (const std::exception &e) {
        m_pipeline.reset();
        emit errorOccurred(tr("libsniffer: %1").arg(QString::fromLocal8Bit(e.what())));
        return false;
    }
    m_batcher.start();
    m_running.store(true);
    emit started();
    return true;
}

void LibsnifferSource::stop()
{
    if (!m_running.exchange(false)) return;
    if (m_pipeline) {
        m_pipeline->stop();         // joins libsniffer threads: no callbacks after this line
        m_pipeline.reset();
    }
    m_batcher.stop();
    emit stopped();
}

CaptureCounters LibsnifferSource::counters() const
{
    quint64 kernel = 0;
    if (m_pipeline) {
        const auto s = m_pipeline->stats();
        kernel = s.capture_drops + s.shuffle_drops;
    }
    return {m_received.load(), kernel, m_batcher.dropped()};
}

} // namespace wh::capture
