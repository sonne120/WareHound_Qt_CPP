// SPDX-License-Identifier: MIT
#pragma once

#include "capture_view.h"

#include <QMainWindow>

class QAbstractItemModel;
class QAction;
class QComboBox;
class QDockWidget;
class QLabel;
class QLineEdit;
class QMenu;
class QSplitter;
class QTableView;

namespace wh {

class CapturePresenter;
class PacketDetailsView;
class StatsPanel;

// MVP Passive View: renders what CapturePresenter tells it and forwards user intents.
// Only pure view concerns stay here: layout, auto-scroll, dialogs, window geometry.
class MainWindow : public QMainWindow, public ICaptureView
{
    Q_OBJECT
public:
    explicit MainWindow(QAbstractItemModel *packets, QWidget *parent = nullptr);
    ~MainWindow() override;

    void bind(CapturePresenter *presenter);

    void showBackends(const QList<capture::BackendInfo> &backends, const QString &current) override;
    void showInterfaces(const QList<capture::InterfaceInfo> &interfaces, const QString &current) override;
    void showBpf(const QString &bpf) override;
    void showControls(const ControlsState &state) override;
    void showFilterText(const QString &text) override;
    void showFilterState(const FilterState &state) override;
    void showStatus(const StatusLine &status) override;
    void showStatistics(const TrafficStats &stats, const capture::CaptureCounters &counters, qint64 elapsedMs) override;
    void showMessage(const QString &text) override;
    void showError(const QString &title, const QString &text) override;
    void clearPacketDetails() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void createActions();
    void createMenus();
    void createToolBar();
    void createCentral(QAbstractItemModel *packets);
    void createStatusBar();

    void onRowsInserted();
    void onCurrentRowChanged(const QModelIndex &current);
    void openPacketDialog(const QModelIndex &index);
    void exportPackets();
    void showAbout();
    void saveLayout() const;
    void restoreLayout();

    CapturePresenter *m_presenter = nullptr;
    QMenu *m_editMenu = nullptr;

    QAction *m_startAct = nullptr, *m_stopAct = nullptr, *m_clearAct = nullptr;
    QAction *m_exportAct = nullptr, *m_autoScrollAct = nullptr;
    QAction *m_undoAct = nullptr, *m_redoAct = nullptr, *m_focusFilterAct = nullptr;

    QComboBox *m_backendCombo = nullptr;
    QComboBox *m_ifaceCombo = nullptr;
    QLineEdit *m_bpfEdit = nullptr;
    QLineEdit *m_filterEdit = nullptr;
    QLabel    *m_filterHint = nullptr;

    QSplitter         *m_splitter = nullptr;
    QTableView        *m_table = nullptr;
    PacketDetailsView *m_details = nullptr;
    StatsPanel        *m_stats = nullptr;
    QDockWidget       *m_statsDock = nullptr;

    QLabel *m_statusCaptured = nullptr, *m_statusShown = nullptr, *m_statusDropped = nullptr;
    QLabel *m_statusBackend = nullptr;
};

}
