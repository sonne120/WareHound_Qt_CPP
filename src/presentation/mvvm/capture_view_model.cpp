// SPDX-License-Identifier: MIT
#include "capture_view_model.h"

#include "packet/hexdump.h"
#include "packet_layers.h"

namespace wh {

CaptureViewModel::CaptureViewModel(CaptureController *controller, QObject *parent)
    : QObject(parent), m_ctl(controller), m_filter(controller)
{
    connect(m_ctl, &CaptureController::stateChanged, this, [this] { updateControls(); updateStatus(); });
    connect(m_ctl, &CaptureController::backendChanged, this, [this] {
        emit backendsChanged();
        reloadInterfaces();
        updateStatus();
    });
    connect(m_ctl, &CaptureController::packetsAppended, this, &CaptureViewModel::updateStatus);
    connect(m_ctl, &CaptureController::statsTick, this, [this] {
        emit statisticsChanged();
        updateStatus();
    });
    connect(m_ctl, &CaptureController::errorOccurred, this, [this](const QString &msg) {
        m_lastError = msg;
        emit errorOccurred(msg);
    });

    connect(&m_filter, &FilterSession::stateChanged, this, &CaptureViewModel::filterStateChanged);
    connect(&m_filter, &FilterSession::textReplaced, this, &CaptureViewModel::filterTextChanged);
    connect(&m_filter, &FilterSession::applied, this, &CaptureViewModel::updateStatus);
    connect(m_filter.undoStack(), &QUndoStack::indexChanged, this, &CaptureViewModel::undoChanged);

    reloadInterfaces();
    updateStatus();
}

QVariantList CaptureViewModel::backends() const
{
    QVariantList out;
    for (const auto &b : m_ctl->backends())
        out.append(QVariantMap{{QStringLiteral("id"), b.id},
                               {QStringLiteral("name"), b.displayName},
                               {QStringLiteral("description"), b.description}});
    return out;
}

int CaptureViewModel::backendIndex() const
{
    const auto all = m_ctl->backends();
    for (int i = 0; i < all.size(); ++i)
        if (all[i].id == m_ctl->backendId()) return i;
    return -1;
}

void CaptureViewModel::setBackendIndex(int index)
{
    const auto all = m_ctl->backends();
    if (index < 0 || index >= all.size() || index == backendIndex()) return;
    if (!m_ctl->setBackend(all[index].id)) emit backendsChanged();   // rejected: bindings snap back
}

QVariantList CaptureViewModel::interfaces() const
{
    QVariantList out;
    for (const auto &i : m_interfaces)
        out.append(QVariantMap{{QStringLiteral("name"), i.name}, {QStringLiteral("label"), i.description}});
    return out;
}

int CaptureViewModel::interfaceIndex() const
{
    for (int i = 0; i < m_interfaces.size(); ++i)
        if (m_interfaces[i].name == m_interface) return i;
    return -1;
}

void CaptureViewModel::setInterfaceIndex(int index)
{
    if (index < 0 || index >= m_interfaces.size() || m_interfaces[index].name == m_interface) return;
    m_interface = m_interfaces[index].name;
    emit interfacesChanged();
    updateControls();
}

void CaptureViewModel::setBpf(const QString &bpf)
{
    if (bpf == m_bpf) return;
    m_bpf = bpf;
    emit bpfChanged();
}

void CaptureViewModel::setFilterText(const QString &text)
{
    if (text == m_filter.text()) return;
    m_filter.edit(text);
    emit filterTextChanged();
}

bool CaptureViewModel::canUndo() const { return m_filter.undoStack()->canUndo(); }
bool CaptureViewModel::canRedo() const { return m_filter.undoStack()->canRedo(); }

QString CaptureViewModel::summary() const
{
    return summaryHtml(m_ctl->stats(), m_ctl->counters(), m_ctl->elapsedMs());
}

QVariantList CaptureViewModel::protocols() const
{
    const auto &s = m_ctl->stats();
    QVariantList out;
    for (const auto &r : s.topProtocols(8))
        out.append(QVariantMap{{QStringLiteral("name"), r.key},
                               {QStringLiteral("packets"), qulonglong(r.counter.packets)},
                               {QStringLiteral("share"), s.totalPackets() ? double(r.counter.packets) / double(s.totalPackets()) : 0.0}});
    return out;
}

QVariantList CaptureViewModel::talkers() const
{
    const auto &s = m_ctl->stats();
    QVariantList out;
    const auto rows = s.topTalkers(6);
    const double max = rows.isEmpty() ? 1.0 : double(rows.front().counter.packets);
    for (const auto &r : rows)
        out.append(QVariantMap{{QStringLiteral("name"), r.key},
                               {QStringLiteral("packets"), qulonglong(r.counter.packets)},
                               {QStringLiteral("share"), double(r.counter.packets) / max}});
    return out;
}

QVariantList CaptureViewModel::ports() const
{
    QVariantList out;
    for (const auto &r : m_ctl->stats().topPorts(10))
        out.append(QVariantMap{{QStringLiteral("name"), r.key},
                               {QStringLiteral("packets"), qulonglong(r.counter.packets)},
                               {QStringLiteral("bytes"), TrafficStats::formatBytes(r.counter.bytes)}});
    return out;
}

QVariantList CaptureViewModel::packetsPerSecond() const
{
    QVariantList out;
    for (const quint64 v : m_ctl->stats().packetsPerSecond()) out.append(qulonglong(v));
    return out;
}

void CaptureViewModel::start()
{
    if (!canStart()) return;
    capture::CaptureOptions o;
    o.interfaceName = m_interface;
    o.bpfFilter = m_bpf.trimmed();
    m_ctl->start(o);
}

void CaptureViewModel::stop() { m_ctl->stop(); }

void CaptureViewModel::clear()
{
    m_ctl->clear();
    updateStatus();
}

void CaptureViewModel::submitFilter() { m_filter.submit(); }
void CaptureViewModel::undo() { m_filter.undo(); }
void CaptureViewModel::redo() { m_filter.redo(); }

QVariantMap CaptureViewModel::packetDetails(int row) const
{
    const QModelIndex idx = m_ctl->proxy()->index(row, 0);
    if (!idx.isValid()) return {};
    const Packet p = idx.data(PacketTableModel::PacketRole).value<Packet>();
    QVariantList layers;
    for (const PacketLayer &l : describePacket(p)) {
        QVariantList fields;
        for (const auto &[k, v] : l.fields)
            fields.append(QVariantMap{{QStringLiteral("name"), k}, {QStringLiteral("value"), v}});
        layers.append(QVariantMap{{QStringLiteral("title"), l.title}, {QStringLiteral("fields"), fields}});
    }
    return {{QStringLiteral("layers"), layers},
            {QStringLiteral("hex"), p->raw.isEmpty() ? tr("(raw bytes were not kept)") : hexDump(p->raw)}};
}

void CaptureViewModel::restoreSession()
{
    const SessionMemento s = SessionMemento::load();
    if (!s.backend.isEmpty()) m_ctl->setBackend(s.backend);
    m_interface = s.interfaceName;
    reloadInterfaces();
    setBpf(s.bpf);
    if (!s.filter.isEmpty()) m_filter.restore(s.filter);
}

void CaptureViewModel::saveSession() const
{
    SessionMemento{m_ctl->backendId(), m_interface, m_bpf, m_filter.appliedText()}.save();
}

void CaptureViewModel::reloadInterfaces()
{
    m_interfaces = m_ctl->interfaces();
    const bool known = std::any_of(m_interfaces.cbegin(), m_interfaces.cend(),
                                   [this](const auto &i) { return i.name == m_interface; });
    if (!known) m_interface = m_interfaces.isEmpty() ? QString() : m_interfaces.front().name;
    emit interfacesChanged();
    updateControls();
}

void CaptureViewModel::updateControls()
{
    const ControlsState c = controlsFor(*m_ctl, m_interface);
    if (c == m_controls) return;
    m_controls = c;
    emit controlsChanged();
}

void CaptureViewModel::updateStatus()
{
    const StatusLine s = statusFor(*m_ctl);
    if (s == m_status) return;
    m_status = s;
    emit statusChanged();
}

}
