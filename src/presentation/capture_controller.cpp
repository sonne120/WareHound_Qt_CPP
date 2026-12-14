// SPDX-License-Identifier: MIT
#include "capture_controller.h"

#include "export/exporters.h"

#include <QLoggingCategory>
#include <QSaveFile>

Q_LOGGING_CATEGORY(lcApp, "warehound.app")

namespace wh {

CaptureController::CaptureController(QObject *parent)
    : CaptureController(&capture::CaptureBackendFactory::available,
                        [](const QString &id) { return capture::CaptureBackendFactory::create(id); }, parent)
{
}

CaptureController::CaptureController(BackendLister lister, SourceFactory factory, QObject *parent)
    : QObject(parent), m_lister(std::move(lister)), m_factory(std::move(factory)),
      m_model(new PacketTableModel(this)), m_proxy(new PacketFilterProxy(this))
{
    m_proxy->setSourceModel(m_model);
    m_tick.setInterval(1000);
    connect(&m_tick, &QTimer::timeout, this, [this] {
        m_stats.sampleRate();
        emit statsTick();
    });
    if (const auto all = m_lister(); !all.isEmpty()) setBackend(all.front().id);
}

CaptureController::~CaptureController()
{
    stop();
}

bool CaptureController::setBackend(const QString &id)
{
    if (m_state == State::Capturing) return false;
    if (id == m_backendId && m_source) return true;

    auto source = m_factory(id);
    if (!source) {
        qCWarning(lcApp) << "unknown capture backend" << id;
        return false;
    }
    m_source = std::move(source);
    m_backendId = id;

    connect(m_source.get(), &capture::ICaptureSource::packetsReady, this, &CaptureController::onBatch);
    connect(m_source.get(), &capture::ICaptureSource::errorOccurred, this, &CaptureController::errorOccurred);
    connect(m_source.get(), &capture::ICaptureSource::started, this, [this] { setState(State::Capturing); });
    connect(m_source.get(), &capture::ICaptureSource::stopped, this, [this] { setState(State::Idle); });

    emit backendChanged(id);
    return true;
}

QList<capture::InterfaceInfo> CaptureController::interfaces() const
{
    return m_source ? m_source->interfaces() : QList<capture::InterfaceInfo>{};
}

bool CaptureController::start(const capture::CaptureOptions &options)
{
    if (!m_source || m_state == State::Capturing) return false;
    return m_source->start(options);
}

void CaptureController::stop()
{
    if (m_source) m_source->stop();
}

void CaptureController::clear()
{
    m_model->clear();
    m_stats.reset();
    emit statsTick();
}

capture::CaptureCounters CaptureController::counters() const
{
    return m_source ? m_source->counters() : capture::CaptureCounters{};
}

bool CaptureController::applyFilter(const QString &text)
{
    const filter::ParseResult r = filter::parse(text);
    if (!r) return false;
    m_filterText = text;
    m_proxy->setExpression(*r.expression);
    emit filterChanged(text);
    return true;
}

void CaptureController::setState(State s)
{
    if (s == m_state) return;
    m_state = s;
    if (s == State::Capturing) {
        m_stats.reset();
        m_clock.start();
        m_tick.start();
    } else {
        m_lastDurationMs = m_clock.isValid() ? m_clock.elapsed() : 0;
        m_tick.stop();
        emit statsTick();
    }
    emit stateChanged(s);
}

void CaptureController::onBatch(const QList<Packet> &batch)
{
    m_model->append(batch);
    m_stats.addBatch(batch);
    emit packetsAppended(int(batch.size()));
}

bool CaptureController::exportPackets(const QString &path, const QString &exporterId, bool visibleOnly, QString *error) const
{
    const auto exporter = ExporterRegistry::instance().create(exporterId);
    if (!exporter) { if (error) *error = tr("Unknown export format %1").arg(exporterId); return false; }

    QList<Packet> packets;
    if (visibleOnly) {
        packets.reserve(m_proxy->rowCount());
        for (int r = 0; r < m_proxy->rowCount(); ++r)
            packets << m_proxy->index(r, 0).data(PacketTableModel::PacketRole).value<Packet>();
    } else {
        packets = m_model->packets();
    }

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) { if (error) *error = file.errorString(); return false; }
    if (!exporter->write(file, packets, error)) { file.cancelWriting(); return false; }
    if (!file.commit()) { if (error) *error = file.errorString(); return false; }
    qCInfo(lcApp) << "exported" << packets.size() << "packets to" << path;
    return true;
}

}
