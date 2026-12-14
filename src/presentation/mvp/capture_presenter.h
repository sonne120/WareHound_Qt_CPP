// SPDX-License-Identifier: MIT
#pragma once

#include "capture_controller.h"
#include "filter_session.h"

#include <QObject>

namespace wh {

class ICaptureView;

// MVP presenter: all UI decisions live here, so they are unit-tested with a fake view.
//
//   View --intent--> Presenter --commands--> CaptureController (Model façade)
//   View <--show*--- Presenter <--signals---
class CapturePresenter : public QObject
{
    Q_OBJECT
public:
    CapturePresenter(ICaptureView *view, CaptureController *controller, QObject *parent = nullptr);

    void attach();                                   // first render + restore the saved session

    void onBackendSelected(const QString &id);
    void onInterfaceSelected(const QString &name);
    void selectInterface(const QString &name);       // programmatic, e.g. --interface
    void onBpfEdited(const QString &bpf);
    void onStartRequested();
    void onStopRequested();
    void onClearRequested();
    void onFilterEdited(const QString &text);
    void onFilterSubmitted();
    bool onExportRequested(const QString &path, const QString &exporterId, bool visibleOnly);
    void onClosing();

    bool hasActiveFilter() const { return !m_filter.appliedText().isEmpty(); }
    QString interfaceName() const { return m_interface; }
    QUndoStack *undoStack() { return m_filter.undoStack(); }
    FilterSession &filter() { return m_filter; }

private:
    void reloadInterfaces();
    void refreshControls();
    void refreshStatus();
    void refreshStatistics();

    ICaptureView      *m_view;
    CaptureController *m_ctl;
    FilterSession      m_filter;
    QString            m_interface;
    QString            m_bpf;
};

}
