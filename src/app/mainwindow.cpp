// SPDX-License-Identifier: MIT
#include "mainwindow.h"

#include "export/exporters.h"
#include "filter_command.h"
#include "widgets/packet_details_view.h"
#include "widgets/stats_panel.h"

#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyle>
#include <QTableView>
#include <QToolBar>
#include <QVBoxLayout>

namespace wh {
namespace {
constexpr int kWorkspaceVersion = 2;
constexpr quint16 kDefaultStreamPort = 9555;
} // namespace

MainWindow::MainWindow(CaptureController *controller, QWidget *parent)
    : QMainWindow(parent), m_ctl(controller)
{
    setWindowTitle(QStringLiteral("WareHound"));
    resize(1400, 860);

    createActions();
    createMenus();
    createToolBar();
    createCentral();
    createStatusBar();

    connect(m_ctl, &CaptureController::stateChanged, this, &MainWindow::onStateChanged);
    connect(m_ctl, &CaptureController::errorOccurred, this, [this](const QString &msg) {
        statusBar()->showMessage(msg, 8000);
        QMessageBox::warning(this, tr("Capture error"), msg);
    });
    connect(m_ctl, &CaptureController::statsTick, this, [this] {
        m_stats->render(m_ctl->stats(), m_ctl->counters(), m_ctl->elapsedMs());
        refreshStatus();
    });
    connect(m_ctl, &CaptureController::packetsAppended, this, &MainWindow::refreshStatus);
    connect(m_ctl, &CaptureController::streamChanged, this, [this] {
        const QSignalBlocker block(m_streamAct);             // keep the action in sync, e.g. with --stream
        m_streamAct->setChecked(m_ctl->stream() != nullptr);
        m_streamImplCombo->setEnabled(m_ctl->stream() == nullptr);
        refreshStatus();
    });
    connect(m_ctl, &CaptureController::backendChanged, this, [this] { reloadInterfaces(); refreshStatus(); });

    reloadBackends();
    restoreWorkspace();
    onStateChanged(m_ctl->state());
    refreshStatus();
}

MainWindow::~MainWindow() = default;

// ---- Actions: one QAction per command, shared by menu and toolbar -------
void MainWindow::createActions()
{
    QStyle *st = style();
    m_startAct = new QAction(st->standardIcon(QStyle::SP_MediaPlay), tr("&Start capture"), this);
    m_startAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_E));
    m_startAct->setStatusTip(tr("Start capturing on the selected interface"));
    connect(m_startAct, &QAction::triggered, this, &MainWindow::startCaptureNow);

    m_stopAct = new QAction(st->standardIcon(QStyle::SP_MediaStop), tr("S&top capture"), this);
    m_stopAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Period));
    connect(m_stopAct, &QAction::triggered, m_ctl, &CaptureController::stop);

    m_clearAct = new QAction(st->standardIcon(QStyle::SP_DialogResetButton), tr("&Clear packets"), this);
    m_clearAct->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_K));
    connect(m_clearAct, &QAction::triggered, this, [this] { m_ctl->clear(); m_details->clearView(); refreshStatus(); });

    m_exportAct = new QAction(st->standardIcon(QStyle::SP_DialogSaveButton), tr("&Export…"), this);
    m_exportAct->setShortcut(QKeySequence::SaveAs);
    connect(m_exportAct, &QAction::triggered, this, &MainWindow::exportPackets);

    m_streamAct = new QAction(st->standardIcon(QStyle::SP_DriveNetIcon), tr("Live &stream server"), this);
    m_streamAct->setCheckable(true);
    m_streamAct->setStatusTip(tr("Serve captured packets to other front-ends over TCP (length-prefixed JSON)"));
    connect(m_streamAct, &QAction::toggled, this, &MainWindow::toggleStreaming);

    m_autoScrollAct = new QAction(tr("&Auto-scroll"), this);
    m_autoScrollAct->setCheckable(true);
    m_autoScrollAct->setChecked(true);

    m_undoAct = m_undo.createUndoAction(this, tr("&Undo"));
    m_undoAct->setShortcut(QKeySequence::Undo);
    m_redoAct = m_undo.createRedoAction(this, tr("&Redo"));
    m_redoAct->setShortcut(QKeySequence::Redo);

    m_focusFilterAct = new QAction(tr("&Display filter"), this);
    m_focusFilterAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Slash));
    connect(m_focusFilterAct, &QAction::triggered, this, [this] { m_filterEdit->setFocus(); m_filterEdit->selectAll(); });
}

void MainWindow::createMenus()
{
    QMenu *file = menuBar()->addMenu(tr("&File"));
    file->addAction(m_exportAct);
    file->addSeparator();
    file->addAction(style()->standardIcon(QStyle::SP_DialogCloseButton), tr("&Quit"), QKeySequence::Quit,
                    this, &QWidget::close);

    QMenu *edit = menuBar()->addMenu(tr("&Edit"));
    edit->addAction(m_undoAct);
    edit->addAction(m_redoAct);
    edit->addSeparator();
    edit->addAction(m_focusFilterAct);

    QMenu *cap = menuBar()->addMenu(tr("&Capture"));
    cap->addActions({m_startAct, m_stopAct, m_clearAct});
    cap->addSeparator();
    cap->addAction(m_streamAct);

    QMenu *view = menuBar()->addMenu(tr("&View"));
    view->addAction(m_autoScrollAct);
    m_statsDock = new QDockWidget(tr("Statistics"), this);
    m_statsDock->setObjectName(QStringLiteral("statsDock"));                // needed by saveState()
    view->addAction(m_statsDock->toggleViewAction());

    QMenu *help = menuBar()->addMenu(tr("&Help"));
    help->addAction(tr("&About WareHound"), this, &MainWindow::showAbout);
    help->addAction(tr("About &Qt"), qApp, &QApplication::aboutQt);
}

void MainWindow::createToolBar()
{
    QToolBar *tb = addToolBar(tr("Capture"));
    tb->setObjectName(QStringLiteral("captureToolBar"));
    tb->setMovable(false);

    tb->addWidget(new QLabel(tr(" Backend ")));
    m_backendCombo = new QComboBox;
    m_backendCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    tb->addWidget(m_backendCombo);
    connect(m_backendCombo, &QComboBox::currentIndexChanged, this, [this](int i) {
        if (i >= 0) m_ctl->setBackend(m_backendCombo->itemData(i).toString());
    });

    tb->addWidget(new QLabel(tr("  Interface ")));
    m_ifaceCombo = new QComboBox;
    m_ifaceCombo->setMinimumWidth(240);
    tb->addWidget(m_ifaceCombo);

    tb->addWidget(new QLabel(tr("  ")));
    m_bpfEdit = new QLineEdit;
    m_bpfEdit->setPlaceholderText(tr("capture filter (BPF), e.g. tcp port 443"));
    m_bpfEdit->setClearButtonEnabled(true);
    m_bpfEdit->setMinimumWidth(220);
    m_bpfEdit->setToolTip(tr("Kernel-side filter: packets that do not match never reach the application"));
    tb->addWidget(m_bpfEdit);

    tb->addSeparator();
    tb->addActions({m_startAct, m_stopAct, m_clearAct});
    tb->addSeparator();
    m_streamImplCombo = new QComboBox;
    m_streamImplCombo->addItem(tr("Qt threads"), int(CaptureController::StreamImpl::QtThreads));
    m_streamImplCombo->addItem(tr("Reactor (epoll/kqueue)"), int(CaptureController::StreamImpl::Reactor));
    m_streamImplCombo->setToolTip(tr("Stream server implementation"));
    tb->addWidget(m_streamImplCombo);
    tb->addAction(m_streamAct);
}

void MainWindow::createCentral()
{
    auto *central = new QWidget;
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(6, 6, 6, 0);

    // Display filter row: parsed on every keystroke for feedback, applied after a debounce.
    auto *row = new QHBoxLayout;
    m_filterEdit = new QLineEdit;
    m_filterEdit->setObjectName(QStringLiteral("displayFilter"));
    m_filterEdit->setClearButtonEnabled(true);
    m_filterEdit->setPlaceholderText(tr("display filter: tcp and port 443   |   ip.src == 10.0.0.1   |   dns or arp   |   not icmp   |   len > 1000"));
    m_filterHint = new QLabel;
    m_filterHint->setMinimumWidth(160);
    row->addWidget(new QLabel(tr("Filter")));
    row->addWidget(m_filterEdit, 1);
    row->addWidget(m_filterHint);
    layout->addLayout(row);

    m_filterDebounce.setSingleShot(true);
    m_filterDebounce.setInterval(250);
    connect(m_filterEdit, &QLineEdit::textChanged, this, &MainWindow::onFilterEdited);
    connect(m_filterEdit, &QLineEdit::returnPressed, this, &MainWindow::applyFilterNow);
    connect(&m_filterDebounce, &QTimer::timeout, this, &MainWindow::applyFilterNow);

    m_table = new QTableView;
    m_table->setModel(m_ctl->proxy());
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setSortingEnabled(true);
    m_table->sortByColumn(PacketTableModel::Number, Qt::AscendingOrder);
    m_table->verticalHeader()->hide();
    m_table->verticalHeader()->setDefaultSectionSize(m_table->fontMetrics().height() + 6);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->setWordWrap(false);
    m_table->setColumnWidth(PacketTableModel::Number, 80);
    m_table->setColumnWidth(PacketTableModel::Time, 110);
    m_table->setColumnWidth(PacketTableModel::Source, 170);
    m_table->setColumnWidth(PacketTableModel::Destination, 170);
    m_table->setColumnWidth(PacketTableModel::Protocol, 80);
    m_table->setColumnWidth(PacketTableModel::Length, 70);
    connect(m_table->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &MainWindow::onCurrentRowChanged);
    connect(m_table, &QTableView::doubleClicked, this, &MainWindow::openPacketDialog);
    connect(m_ctl->proxy(), &QAbstractItemModel::rowsInserted, this, &MainWindow::onRowsInserted);

    m_details = new PacketDetailsView;

    m_splitter = new QSplitter(Qt::Vertical);
    m_splitter->addWidget(m_table);
    m_splitter->addWidget(m_details);
    m_splitter->setStretchFactor(0, 3);
    m_splitter->setStretchFactor(1, 2);
    layout->addWidget(m_splitter);
    setCentralWidget(central);

    m_stats = new StatsPanel;
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setWidget(m_stats);
    scroll->setMinimumWidth(360);
    m_statsDock->setWidget(scroll);
    addDockWidget(Qt::RightDockWidgetArea, m_statsDock);
}

void MainWindow::createStatusBar()
{
    m_statusCaptured = new QLabel;
    m_statusShown    = new QLabel;
    m_statusDropped  = new QLabel;
    m_statusBackend  = new QLabel;
    m_statusStream   = new QLabel;
    for (QLabel *l : {m_statusCaptured, m_statusShown, m_statusDropped, m_statusBackend, m_statusStream})
        statusBar()->addPermanentWidget(l);
}

// ---- Behaviour ------------------------------------------------------------
void MainWindow::reloadBackends()
{
    const QSignalBlocker block(m_backendCombo);           // don't recreate sources while filling
    m_backendCombo->clear();
    for (const capture::BackendInfo &b : m_ctl->backends()) {
        m_backendCombo->addItem(b.displayName, b.id);
        m_backendCombo->setItemData(m_backendCombo->count() - 1, b.description, Qt::ToolTipRole);
    }
    m_backendCombo->setCurrentIndex(m_backendCombo->findData(m_ctl->backendId()));
    reloadInterfaces();
}

void MainWindow::reloadInterfaces()
{
    const QString previous = m_ifaceCombo->currentData().toString();
    m_ifaceCombo->clear();
    for (const capture::InterfaceInfo &i : m_ctl->interfaces()) m_ifaceCombo->addItem(i.description, i.name);
    const int idx = m_ifaceCombo->findData(previous);
    if (idx >= 0) m_ifaceCombo->setCurrentIndex(idx);
    m_startAct->setEnabled(m_ifaceCombo->count() > 0 && m_ctl->state() == CaptureController::State::Idle);
    if (m_ifaceCombo->count() == 0) m_ifaceCombo->addItem(tr("No interfaces (try sudo)"));
}

void MainWindow::startCaptureNow()
{
    capture::CaptureOptions o;
    o.interfaceName = m_ifaceCombo->currentData().toString();
    o.bpfFilter     = m_bpfEdit->text().trimmed();
    if (o.interfaceName.isEmpty()) {
        QMessageBox::information(this, tr("No interface"), tr("Select a capture interface first."));
        return;
    }
    if (m_ctl->start(o)) statusBar()->showMessage(tr("Capturing on %1").arg(o.interfaceName), 4000);
}

void MainWindow::selectInterface(const QString &name)
{
    const int i = m_ifaceCombo->findData(name);
    if (i >= 0) m_ifaceCombo->setCurrentIndex(i);
    else statusBar()->showMessage(tr("Interface %1 not found").arg(name), 6000);
}

void MainWindow::onStateChanged(CaptureController::State s)
{
    const bool capturing = s == CaptureController::State::Capturing;
    m_startAct->setEnabled(!capturing && m_ifaceCombo->currentData().isValid());
    m_stopAct->setEnabled(capturing);
    m_backendCombo->setEnabled(!capturing);
    m_ifaceCombo->setEnabled(!capturing);
    m_bpfEdit->setEnabled(!capturing);
    setWindowTitle(capturing ? tr("WareHound — capturing on %1").arg(m_ifaceCombo->currentData().toString())
                             : QStringLiteral("WareHound"));
    refreshStatus();
}

void MainWindow::onFilterEdited()
{
    if (m_settingFilter) return;
    const filter::ParseResult r = m_ctl->validateFilter(m_filterEdit->text());
    m_filterEdit->setProperty("invalid", !r);
    m_filterEdit->style()->unpolish(m_filterEdit);           // re-evaluate the [invalid="true"] QSS rule
    m_filterEdit->style()->polish(m_filterEdit);
    if (!r) {
        m_filterHint->setText(tr("⚠ %1").arg(r.error->message));
        m_filterHint->setToolTip(tr("at character %1").arg(r.error->position + 1));
        m_filterDebounce.stop();
        return;
    }
    m_filterHint->setText(r.expression->isEmpty() ? QString() : tr("✓ valid"));
    m_filterHint->setToolTip(r.expression->toString());
    m_filterDebounce.start();
}

void MainWindow::applyFilterNow()
{
    m_filterDebounce.stop();
    const QString text = m_filterEdit->text().trimmed();
    if (text == m_appliedFilter || !m_ctl->validateFilter(text)) return;
    m_undo.push(new SetFilterCommand(m_appliedFilter, text, [this](const QString &t) {
        m_appliedFilter = t;
        m_ctl->applyFilter(t);
        setFilterTextSilently(t);
        refreshStatus();
    }));
}

void MainWindow::setFilterTextSilently(const QString &text)
{
    if (m_filterEdit->text().trimmed() == text) return;
    m_settingFilter = true;
    m_filterEdit->setText(text);
    m_settingFilter = false;
}

void MainWindow::onRowsInserted()
{
    if (!m_autoScrollAct->isChecked()) return;
    // Follow the tail only if the user has not scrolled away from it.
    QScrollBar *bar = m_table->verticalScrollBar();
    if (bar->value() >= bar->maximum() - 3 * m_table->verticalHeader()->defaultSectionSize())
        QTimer::singleShot(0, m_table, &QTableView::scrollToBottom);
}

void MainWindow::onCurrentRowChanged(const QModelIndex &current)
{
    if (!current.isValid()) { m_details->clearView(); return; }
    m_details->showPacket(current.data(PacketTableModel::PacketRole).value<Packet>());
}

void MainWindow::openPacketDialog(const QModelIndex &index)
{
    if (!index.isValid()) return;
    const Packet p = index.data(PacketTableModel::PacketRole).value<Packet>();
    auto *dlg = new QDialog(this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);                 // no leak per double-click
    dlg->setWindowTitle(tr("Packet #%1").arg(p->number));
    dlg->resize(760, 620);
    auto *view = new PacketDetailsView(dlg);
    view->showPacket(p);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dlg);
    connect(buttons, &QDialogButtonBox::rejected, dlg, &QDialog::reject);
    auto *l = new QVBoxLayout(dlg);
    l->addWidget(view);
    l->addWidget(buttons);
    dlg->open();                                             // window-modal, does not block the event loop
}

void MainWindow::exportPackets()
{
    const ExporterRegistry &reg = ExporterRegistry::instance();
    QString selected;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString path = QFileDialog::getSaveFileName(this, tr("Export packets"),
                                                      dir + QStringLiteral("/warehound-capture"),
                                                      reg.fileDialogFilter(), &selected);
    if (path.isEmpty()) return;

    const bool visibleOnly = !m_appliedFilter.isEmpty()
        && QMessageBox::question(this, tr("Export"), tr("Export only the packets matching the current filter?"))
               == QMessageBox::Yes;
    QString error;
    if (!m_ctl->exportPackets(path, reg.idForFilter(selected), visibleOnly, &error))
        QMessageBox::critical(this, tr("Export failed"), error);
    else
        statusBar()->showMessage(tr("Exported to %1").arg(path), 5000);
}

void MainWindow::toggleStreaming(bool on)
{
    if (!on) { m_ctl->stopStreaming(); m_streamImplCombo->setEnabled(true); return; }
    const auto impl = CaptureController::StreamImpl(m_streamImplCombo->currentData().toInt());
    QString error;
    if (!m_ctl->startStreaming(impl, kDefaultStreamPort, &error)) {
        const QSignalBlocker block(m_streamAct);
        m_streamAct->setChecked(false);
        QMessageBox::warning(this, tr("Stream server"), tr("Could not listen on port %1: %2").arg(kDefaultStreamPort).arg(error));
        return;
    }
    m_streamImplCombo->setEnabled(false);
}

void MainWindow::refreshStatus()
{
    const auto c = m_ctl->counters();
    m_statusCaptured->setText(tr("Captured: %1").arg(c.received));
    m_statusShown->setText(tr("Shown: %1 / %2").arg(m_ctl->proxy()->rowCount()).arg(m_ctl->model()->rowCount()));
    m_statusDropped->setText(tr("Dropped: %1").arg(c.kernelDropped + c.queueDropped));
    m_statusBackend->setText(m_backendCombo->currentText());
    if (const auto *s = m_ctl->stream())
        m_statusStream->setText(tr("Stream :%1 — %2 client(s)").arg(s->port()).arg(s->clients()));
    else
        m_statusStream->clear();
}

void MainWindow::showAbout()
{
    QMessageBox::about(this, tr("About WareHound"),
        tr("<h3>WareHound %1</h3>"
           "<p>Network packet analyzer: Qt %2 Widgets, libpcap, raw AF_PACKET sockets "
           "and an epoll/kqueue reactor, optional libsniffer pipeline.</p>"
           "<p>Live stream server on TCP %3 (length-prefixed JSON, optional JWT).</p>")
            .arg(QApplication::applicationVersion(), QString::fromLatin1(qVersion()))
            .arg(kDefaultStreamPort));
}

// ---- Memento ---------------------------------------------------------------
void MainWindow::saveWorkspace() const
{
    QSettings s;
    s.beginGroup(QStringLiteral("workspace"));
    s.setValue(QStringLiteral("version"), kWorkspaceVersion);
    s.setValue(QStringLiteral("geometry"), saveGeometry());
    s.setValue(QStringLiteral("state"), saveState(kWorkspaceVersion));
    s.setValue(QStringLiteral("splitter"), m_splitter->saveState());
    s.setValue(QStringLiteral("columns"), m_table->horizontalHeader()->saveState());
    s.setValue(QStringLiteral("backend"), m_ctl->backendId());
    s.setValue(QStringLiteral("interface"), m_ifaceCombo->currentData());
    s.setValue(QStringLiteral("bpf"), m_bpfEdit->text());
    s.setValue(QStringLiteral("filter"), m_appliedFilter);
    s.setValue(QStringLiteral("autoScroll"), m_autoScrollAct->isChecked());
    s.setValue(QStringLiteral("streamImpl"), m_streamImplCombo->currentIndex());
    s.endGroup();
}

void MainWindow::restoreWorkspace()
{
    QSettings s;
    s.beginGroup(QStringLiteral("workspace"));
    if (s.value(QStringLiteral("version")).toInt() != kWorkspaceVersion) return;   // old snapshot: ignore

    restoreGeometry(s.value(QStringLiteral("geometry")).toByteArray());
    restoreState(s.value(QStringLiteral("state")).toByteArray(), kWorkspaceVersion);
    m_splitter->restoreState(s.value(QStringLiteral("splitter")).toByteArray());
    m_table->horizontalHeader()->restoreState(s.value(QStringLiteral("columns")).toByteArray());

    const int b = m_backendCombo->findData(s.value(QStringLiteral("backend")));
    if (b >= 0) m_backendCombo->setCurrentIndex(b);       // triggers setBackend + reloadInterfaces
    const int i = m_ifaceCombo->findData(s.value(QStringLiteral("interface")));
    if (i >= 0) m_ifaceCombo->setCurrentIndex(i);
    m_bpfEdit->setText(s.value(QStringLiteral("bpf")).toString());
    m_autoScrollAct->setChecked(s.value(QStringLiteral("autoScroll"), true).toBool());
    m_streamImplCombo->setCurrentIndex(s.value(QStringLiteral("streamImpl"), 0).toInt());

    const QString f = s.value(QStringLiteral("filter")).toString();
    if (!f.isEmpty() && m_ctl->applyFilter(f)) {
        m_appliedFilter = f;
        setFilterTextSilently(f);
    }
    s.endGroup();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    m_ctl->stop();
    saveWorkspace();
    event->accept();
}

} // namespace wh
