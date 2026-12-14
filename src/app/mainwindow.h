// SPDX-License-Identifier: MIT
#pragma once

#include "capture_controller.h"

#include <QMainWindow>
#include <QTimer>
#include <QUndoStack>

class QAction;
class QComboBox;
class QLabel;
class QLineEdit;
class QSplitter;
class QTableView;

namespace wh {

class PacketDetailsView;
class StatsPanel;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(CaptureController *controller, QWidget *parent = nullptr);
    ~MainWindow() override;

    void startCaptureNow();
    void selectInterface(const QString &name);          // also used by --auto-start

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void createActions();
    void createMenus();
    void createToolBar();
    void createCentral();
    void createStatusBar();

    void reloadBackends();
    void reloadInterfaces();
    void onStateChanged(CaptureController::State s);
    void onFilterEdited();
    void applyFilterNow();
    void setFilterTextSilently(const QString &text);
    void onRowsInserted();
    void onCurrentRowChanged(const QModelIndex &current);
    void openPacketDialog(const QModelIndex &index);
    void exportPackets();
    void toggleStreaming(bool on);
    void refreshStatus();
    void showAbout();

    // Memento: the whole workspace is saved/restored as one versioned snapshot.
    void saveWorkspace() const;
    void restoreWorkspace();

    CaptureController *m_ctl;
    QUndoStack         m_undo;

    QAction *m_startAct = nullptr, *m_stopAct = nullptr, *m_clearAct = nullptr;
    QAction *m_exportAct = nullptr, *m_streamAct = nullptr, *m_autoScrollAct = nullptr;
    QAction *m_undoAct = nullptr, *m_redoAct = nullptr, *m_focusFilterAct = nullptr;

    QComboBox  *m_backendCombo = nullptr;
    QComboBox  *m_ifaceCombo = nullptr;
    QLineEdit  *m_bpfEdit = nullptr;
    QComboBox  *m_streamImplCombo = nullptr;
    QLineEdit  *m_filterEdit = nullptr;
    QLabel     *m_filterHint = nullptr;
    QTimer      m_filterDebounce;
    QString     m_appliedFilter;
    bool        m_settingFilter = false;

    QSplitter         *m_splitter = nullptr;
    QTableView        *m_table = nullptr;
    PacketDetailsView *m_details = nullptr;
    StatsPanel        *m_stats = nullptr;
    QDockWidget       *m_statsDock = nullptr;

    QLabel *m_statusCaptured = nullptr, *m_statusShown = nullptr, *m_statusDropped = nullptr;
    QLabel *m_statusBackend = nullptr, *m_statusStream = nullptr;
};

} // namespace wh
