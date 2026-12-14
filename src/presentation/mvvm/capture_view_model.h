// SPDX-License-Identifier: MIT
#pragma once

#include "capture_controller.h"
#include "filter_session.h"
#include "presentation_state.h"

#include <QAbstractItemModel>
#include <QObject>
#include <QVariantList>
#include <QVariantMap>

namespace wh {

// MVVM view-model: the QML view binds to these properties and calls the invokables.
// It never calls back into the view; every change is a NOTIFY signal.
//
//   QML  --binding/invoke-->  CaptureViewModel  --commands-->  CaptureController
//   QML  <---NOTIFY---------  CaptureViewModel  <--signals---
class CaptureViewModel : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList backends READ backends NOTIFY backendsChanged)
    Q_PROPERTY(int backendIndex READ backendIndex WRITE setBackendIndex NOTIFY backendsChanged)
    Q_PROPERTY(QVariantList interfaces READ interfaces NOTIFY interfacesChanged)
    Q_PROPERTY(int interfaceIndex READ interfaceIndex WRITE setInterfaceIndex NOTIFY interfacesChanged)
    Q_PROPERTY(QString bpf READ bpf WRITE setBpf NOTIFY bpfChanged)

    Q_PROPERTY(QString filterText READ filterText WRITE setFilterText NOTIFY filterTextChanged)
    Q_PROPERTY(FilterKind filterKind READ filterKind NOTIFY filterStateChanged)
    Q_PROPERTY(QString filterHint READ filterHint NOTIFY filterStateChanged)
    Q_PROPERTY(QString filterDetail READ filterDetail NOTIFY filterStateChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY undoChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY undoChanged)

    Q_PROPERTY(bool capturing READ capturing NOTIFY controlsChanged)
    Q_PROPERTY(bool canStart READ canStart NOTIFY controlsChanged)
    Q_PROPERTY(bool canStop READ canStop NOTIFY controlsChanged)
    Q_PROPERTY(bool configEditable READ configEditable NOTIFY controlsChanged)
    Q_PROPERTY(QString caption READ caption NOTIFY controlsChanged)

    Q_PROPERTY(QString statusCaptured READ statusCaptured NOTIFY statusChanged)
    Q_PROPERTY(QString statusShown READ statusShown NOTIFY statusChanged)
    Q_PROPERTY(QString statusDropped READ statusDropped NOTIFY statusChanged)
    Q_PROPERTY(QString statusBackend READ statusBackend NOTIFY statusChanged)

    Q_PROPERTY(QAbstractItemModel *packets READ packets CONSTANT)
    Q_PROPERTY(QString summary READ summary NOTIFY statisticsChanged)
    Q_PROPERTY(QVariantList protocols READ protocols NOTIFY statisticsChanged)
    Q_PROPERTY(QVariantList talkers READ talkers NOTIFY statisticsChanged)
    Q_PROPERTY(QVariantList ports READ ports NOTIFY statisticsChanged)
    Q_PROPERTY(QVariantList packetsPerSecond READ packetsPerSecond NOTIFY statisticsChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY errorOccurred)

public:
    enum class FilterKind { Empty, Valid, Invalid };
    Q_ENUM(FilterKind)

    explicit CaptureViewModel(CaptureController *controller, QObject *parent = nullptr);

    QVariantList backends() const;
    int backendIndex() const;
    void setBackendIndex(int index);
    QVariantList interfaces() const;
    int interfaceIndex() const;
    void setInterfaceIndex(int index);
    QString bpf() const { return m_bpf; }
    void setBpf(const QString &bpf);

    QString filterText() const { return m_filter.text(); }
    void setFilterText(const QString &text);
    FilterKind filterKind() const { return FilterKind(int(m_filter.state().kind)); }
    QString filterHint() const { return m_filter.state().hint; }
    QString filterDetail() const { return m_filter.state().detail; }
    bool canUndo() const;
    bool canRedo() const;

    bool capturing() const { return m_ctl->state() == CaptureController::State::Capturing; }
    bool canStart() const { return m_controls.canStart; }
    bool canStop() const { return m_controls.canStop; }
    bool configEditable() const { return m_controls.configEditable; }
    QString caption() const { return m_controls.caption; }

    QString statusCaptured() const { return m_status.captured; }
    QString statusShown() const { return m_status.shown; }
    QString statusDropped() const { return m_status.dropped; }
    QString statusBackend() const { return m_status.backend; }

    QAbstractItemModel *packets() const { return m_ctl->proxy(); }
    QString summary() const;
    QVariantList protocols() const;
    QVariantList talkers() const;
    QVariantList ports() const;
    QVariantList packetsPerSecond() const;
    QString lastError() const { return m_lastError; }

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void clear();
    Q_INVOKABLE void submitFilter();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE QVariantMap packetDetails(int row) const;   // row of the filtered (proxy) model
    Q_INVOKABLE void restoreSession();
    Q_INVOKABLE void saveSession() const;

signals:
    void backendsChanged();
    void interfacesChanged();
    void bpfChanged();
    void filterTextChanged();
    void filterStateChanged();
    void undoChanged();
    void controlsChanged();
    void statusChanged();
    void statisticsChanged();
    void errorOccurred(const QString &message);

private:
    void reloadInterfaces();
    void updateControls();
    void updateStatus();

    CaptureController *m_ctl;
    FilterSession m_filter;
    QList<capture::InterfaceInfo> m_interfaces;
    QString m_interface;
    QString m_bpf;
    ControlsState m_controls;
    StatusLine m_status;
    QString m_lastError;
};

}
