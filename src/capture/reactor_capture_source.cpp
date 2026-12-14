// SPDX-License-Identifier: MIT
#include "reactor_capture_source.h"

Q_LOGGING_CATEGORY(lcCapture, "warehound.capture")

namespace wh::capture {

ReactorCaptureSource::ReactorCaptureSource(QObject *parent) : ICaptureSource(parent)
{
    connect(&m_batcher, &PacketBatcher::batchReady, this, &ICaptureSource::packetsReady);
}

ReactorCaptureSource::~ReactorCaptureSource()
{
    // stop() is final, so calling it from the base destructor is safe only for
    // the parts this class owns; subclasses call stop() in their destructors.
    if (m_thread.joinable()) {
        m_reactor->stop();
        m_thread.join();
    }
}

bool ReactorCaptureSource::start(const CaptureOptions &options)
{
    if (m_running.load()) {
        emit errorOccurred(tr("Capture is already running"));
        return false;
    }
    m_options = options;
    m_received.store(0);
    m_kernelDropped.store(0);

    QString error;
    if (!openDevice(options, &error)) {
        emit errorOccurred(error);
        return false;
    }
    try {
        m_reactor = std::make_unique<io::Reactor>();
    } catch (const std::exception &e) {
        closeDevice();
        emit errorOccurred(tr("Reactor: %1").arg(QString::fromLocal8Bit(e.what())));
        return false;
    }
    m_reactorName = QString::fromLatin1(m_reactor->backendName());

    m_batcher.configure(options.batchInterval, options.maxPending);
    m_batcher.clear();
    m_batcher.start();
    m_running.store(true);
    m_thread = std::thread(&ReactorCaptureSource::threadMain, this);

    qCInfo(lcCapture) << backendId() << "capturing on" << options.interfaceName
                      << "reactor:" << m_reactorName;
    emit started();
    return true;
}

void ReactorCaptureSource::stop()
{
    if (!m_running.exchange(false)) return;
    m_reactor->stop();                        // thread-safe wake-up
    if (m_thread.joinable()) m_thread.join();
    m_reactor.reset();
    closeDevice();
    m_batcher.stop();                         // flush the tail
    emit stopped();
}

CaptureCounters ReactorCaptureSource::counters() const
{
    return {m_received.load(), m_kernelDropped.load(), m_batcher.dropped()};
}

void ReactorCaptureSource::deliver(const std::uint8_t *data, std::size_t len, const QDateTime &ts, LinkType link)
{
    const quint64 n = m_received.fetch_add(1, std::memory_order_relaxed) + 1;
    if (auto p = FrameParser::parse(data, len, n, ts, link, m_options.keepRawBytes))
        m_batcher.push(std::move(*p));
}

void ReactorCaptureSource::threadMain()
{
    try {
        attach(*m_reactor);
        auto nextStats = std::chrono::steady_clock::now();
        while (!m_reactor->stopRequested()) {
            m_reactor->poll(std::chrono::milliseconds(250));
            if (std::chrono::steady_clock::now() >= nextStats) {
                refreshKernelStats();
                nextStats = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
            }
        }
        detach(*m_reactor);
    } catch (const std::exception &e) {
        const QString msg = QString::fromLocal8Bit(e.what());
        qCCritical(lcCapture) << "capture thread failed:" << msg;
        // Back to the GUI thread: the source object lives there.
        QMetaObject::invokeMethod(this, [this, msg] { emit errorOccurred(msg); stop(); }, Qt::QueuedConnection);
    }
}

} // namespace wh::capture
