// SPDX-License-Identifier: MIT
#include "capture_presenter.h"

#include "capture_view.h"
#include "presentation_state.h"

namespace wh {

CapturePresenter::CapturePresenter(ICaptureView *view, CaptureController *controller, QObject *parent)
    : QObject(parent), m_view(view), m_ctl(controller), m_filter(controller)
{
    connect(m_ctl, &CaptureController::stateChanged, this, [this] { refreshControls(); refreshStatus(); });
    connect(m_ctl, &CaptureController::backendChanged, this, [this] {
        m_view->showBackends(m_ctl->backends(), m_ctl->backendId());
        reloadInterfaces();
        refreshStatus();
    });
    connect(m_ctl, &CaptureController::packetsAppended, this, &CapturePresenter::refreshStatus);
    connect(m_ctl, &CaptureController::statsTick, this, [this] { refreshStatistics(); refreshStatus(); });
    connect(m_ctl, &CaptureController::errorOccurred, this, [this](const QString &msg) {
        m_view->showError(tr("Capture error"), msg);
    });

    connect(&m_filter, &FilterSession::stateChanged, this, [this](const FilterState &s) { m_view->showFilterState(s); });
    connect(&m_filter, &FilterSession::textReplaced, this, [this](const QString &t) { m_view->showFilterText(t); });
    connect(&m_filter, &FilterSession::applied, this, &CapturePresenter::refreshStatus);
}

void CapturePresenter::attach()
{
    const SessionMemento saved = SessionMemento::load();
    if (!saved.backend.isEmpty()) m_ctl->setBackend(saved.backend);
    m_view->showBackends(m_ctl->backends(), m_ctl->backendId());

    m_interface = saved.interfaceName;
    reloadInterfaces();
    m_bpf = saved.bpf;
    m_view->showBpf(m_bpf);
    if (!saved.filter.isEmpty()) m_filter.restore(saved.filter);
    m_view->showFilterState(m_filter.state());

    refreshControls();
    refreshStatus();
    refreshStatistics();
}

void CapturePresenter::onBackendSelected(const QString &id)
{
    if (id == m_ctl->backendId()) return;
    if (!m_ctl->setBackend(id)) {
        m_view->showBackends(m_ctl->backends(), m_ctl->backendId());   // snap the combo back
        m_view->showError(tr("Backend"), tr("Cannot switch backend to %1").arg(id));
    }
}

void CapturePresenter::onInterfaceSelected(const QString &name)
{
    m_interface = name;
    refreshControls();
}

void CapturePresenter::selectInterface(const QString &name)
{
    const auto list = m_ctl->interfaces();
    if (std::none_of(list.cbegin(), list.cend(), [&](const auto &i) { return i.name == name; })) {
        m_view->showMessage(tr("Interface %1 not found").arg(name));
        return;
    }
    m_interface = name;
    m_view->showInterfaces(list, m_interface);
    refreshControls();
}

void CapturePresenter::onBpfEdited(const QString &bpf) { m_bpf = bpf.trimmed(); }

void CapturePresenter::onStartRequested()
{
    if (m_interface.isEmpty()) {
        m_view->showError(tr("No interface"), tr("Select a capture interface first."));
        return;
    }
    capture::CaptureOptions o;
    o.interfaceName = m_interface;
    o.bpfFilter = m_bpf;
    if (m_ctl->start(o)) m_view->showMessage(tr("Capturing on %1").arg(m_interface));
}

void CapturePresenter::onStopRequested() { m_ctl->stop(); }

void CapturePresenter::onClearRequested()
{
    m_ctl->clear();
    m_view->clearPacketDetails();
    refreshStatus();
}

void CapturePresenter::onFilterEdited(const QString &text) { m_filter.edit(text); }

void CapturePresenter::onFilterSubmitted() { m_filter.submit(); }

bool CapturePresenter::onExportRequested(const QString &path, const QString &exporterId, bool visibleOnly)
{
    QString error;
    if (!m_ctl->exportPackets(path, exporterId, visibleOnly, &error)) {
        m_view->showError(tr("Export failed"), error);
        return false;
    }
    m_view->showMessage(tr("Exported to %1").arg(path));
    return true;
}

void CapturePresenter::onClosing()
{
    m_ctl->stop();
    SessionMemento{m_ctl->backendId(), m_interface, m_bpf, m_filter.appliedText()}.save();
}

void CapturePresenter::reloadInterfaces()
{
    const auto list = m_ctl->interfaces();
    const bool known = std::any_of(list.cbegin(), list.cend(), [this](const auto &i) { return i.name == m_interface; });
    if (!known) m_interface = list.isEmpty() ? QString() : list.front().name;
    m_view->showInterfaces(list, m_interface);
    refreshControls();
}

void CapturePresenter::refreshControls() { m_view->showControls(controlsFor(*m_ctl, m_interface)); }

void CapturePresenter::refreshStatus() { m_view->showStatus(statusFor(*m_ctl)); }

void CapturePresenter::refreshStatistics()
{
    m_view->showStatistics(m_ctl->stats(), m_ctl->counters(), m_ctl->elapsedMs());
}

}
