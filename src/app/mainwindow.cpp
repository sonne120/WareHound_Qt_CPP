// SPDX-License-Identifier: MIT
#include "mainwindow.h"

#include "capture_presenter.h"
#include "export/exporters.h"
#include "model/packet_table_model.h"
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
#include <QTimer>
#include <QToolBar>
#include <QUndoStack>
#include <QVBoxLayout>

namespace wh {
namespace {
constexpr int kLayoutVersion = 3;
}

MainWindow::MainWindow(QAbstractItemModel *packets, QWidget *parent) : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("WareHound"));
    resize(1400, 860);
    createActions();
    createMenus();
    createToolBar();
    createCentral(packets);
    createStatusBar();
    restoreLayout();
}

MainWindow::~MainWindow() = default;

void MainWindow::bind(CapturePresenter *presenter)
{
    m_presenter = presenter;
    connect(m_startAct, &QAction::triggered, presenter, &CapturePresenter::onStartRequested);
    connect(m_stopAct, &QAction::triggered, presenter, &CapturePresenter::onStopRequested);
    connect(m_clearAct, &QAction::triggered, presenter, &CapturePresenter::onClearRequested);
    connect(m_backendCombo, &QComboBox::currentIndexChanged, this, [this](int i) {
        if (i >= 0) m_presenter->onBackendSelected(m_backendCombo->itemData(i).toString());
    });
    connect(m_ifaceCombo, &QComboBox::currentIndexChanged, this, [this](int i) {
        m_presenter->onInterfaceSelected(i >= 0 ? m_ifaceCombo->itemData(i).toString() : QString());
    });
    connect(m_bpfEdit, &QLineEdit::textEdited, presenter, &CapturePresenter::onBpfEdited);
    connect(m_filterEdit, &QLineEdit::textEdited, presenter, &CapturePresenter::onFilterEdited);
    connect(m_filterEdit, &QLineEdit::returnPressed, presenter, &CapturePresenter::onFilterSubmitted);

    QUndoStack *undo = presenter->undoStack();
    m_undoAct = undo->createUndoAction(this, tr("&Undo"));
    m_undoAct->setShortcut(QKeySequence::Undo);
    m_redoAct = undo->createRedoAction(this, tr("&Redo"));
    m_redoAct->setShortcut(QKeySequence::Redo);
    m_editMenu->insertActions(m_editMenu->actions().value(0), {m_undoAct, m_redoAct});
}

// ---- ICaptureView -------------------------------------------------------------

void MainWindow::showBackends(const QList<capture::BackendInfo> &backends, const QString &current)
{
    const QSignalBlocker block(m_backendCombo);
    m_backendCombo->clear();
    for (const capture::BackendInfo &b : backends) {
        m_backendCombo->addItem(b.displayName, b.id);
        m_backendCombo->setItemData(m_backendCombo->count() - 1, b.description, Qt::ToolTipRole);
    }
    m_backendCombo->setCurrentIndex(m_backendCombo->findData(current));
}

void MainWindow::showInterfaces(const QList<capture::InterfaceInfo> &interfaces, const QString &current)
{
    const QSignalBlocker block(m_ifaceCombo);
    m_ifaceCombo->clear();
    for (const capture::InterfaceInfo &i : interfaces) m_ifaceCombo->addItem(i.description, i.name);
    if (interfaces.isEmpty()) m_ifaceCombo->addItem(tr("No interfaces (try sudo)"));
    m_ifaceCombo->setCurrentIndex(std::max(0, m_ifaceCombo->findData(current)));
}

void MainWindow::showBpf(const QString &bpf) { m_bpfEdit->setText(bpf); }

void MainWindow::showControls(const ControlsState &s)
{
    m_startAct->setEnabled(s.canStart);
    m_stopAct->setEnabled(s.canStop);
    m_backendCombo->setEnabled(s.configEditable);
    m_ifaceCombo->setEnabled(s.configEditable);
    m_bpfEdit->setEnabled(s.configEditable);
    setWindowTitle(s.caption);
}

void MainWindow::showFilterText(const QString &text)
{
    if (m_filterEdit->text() != text) m_filterEdit->setText(text);   // setText does not emit textEdited
}

void MainWindow::showFilterState(const FilterState &s)
{
    m_filterEdit->setProperty("invalid", s.kind == FilterState::Kind::Invalid);
    m_filterEdit->style()->unpolish(m_filterEdit);          // re-evaluate the [invalid="true"] rule
    m_filterEdit->style()->polish(m_filterEdit);
    m_filterHint->setText(s.hint);
    m_filterHint->setToolTip(s.detail);
}

void MainWindow::showStatus(const StatusLine &s)
{
    m_statusCaptured->setText(s.captured);
    m_statusShown->setText(s.shown);
    m_statusDropped->setText(s.dropped);
    m_statusBackend->setText(s.backend);
}

void MainWindow::showStatistics(const TrafficStats &stats, const capture::CaptureCounters &counters, qint64 elapsedMs)
{
    m_stats->render(stats, counters, elapsedMs);
}

void MainWindow::showMessage(const QString &text) { statusBar()->showMessage(text, 5000); }

void MainWindow::showError(const QString &title, const QString &text)
{
    statusBar()->showMessage(text, 8000);
    QMessageBox::warning(this, title, text);
}

void MainWindow::clearPacketDetails() { m_details->clearView(); }

// ---- construction ---------------------------------------------------------------

void MainWindow::createActions()
{
    QStyle *st = style();
    m_startAct = new QAction(st->standardIcon(QStyle::SP_MediaPlay), tr("&Start capture"), this);
    m_startAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_E));
    m_startAct->setStatusTip(tr("Start capturing on the selected interface"));

    m_stopAct = new QAction(st->standardIcon(QStyle::SP_MediaStop), tr("S&top capture"), this);
    m_stopAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Period));

    m_clearAct = new QAction(st->standardIcon(QStyle::SP_DialogResetButton), tr("&Clear packets"), this);
    m_clearAct->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_K));

    m_exportAct = new QAction(st->standardIcon(QStyle::SP_DialogSaveButton), tr("&Export…"), this);
    m_exportAct->setShortcut(QKeySequence::SaveAs);
    connect(m_exportAct, &QAction::triggered, this, &MainWindow::exportPackets);

    m_autoScrollAct = new QAction(tr("&Auto-scroll"), this);
    m_autoScrollAct->setCheckable(true);
    m_autoScrollAct->setChecked(true);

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

    m_editMenu = menuBar()->addMenu(tr("&Edit"));
    m_editMenu->addSeparator();
    m_editMenu->addAction(m_focusFilterAct);

    QMenu *cap = menuBar()->addMenu(tr("&Capture"));
    cap->addActions({m_startAct, m_stopAct, m_clearAct});

    QMenu *view = menuBar()->addMenu(tr("&View"));
    view->addAction(m_autoScrollAct);
    m_statsDock = new QDockWidget(tr("Statistics"), this);
    m_statsDock->setObjectName(QStringLiteral("statsDock"));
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
}

void MainWindow::createCentral(QAbstractItemModel *packets)
{
    auto *central = new QWidget;
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(6, 6, 6, 0);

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

    m_table = new QTableView;
    m_table->setModel(packets);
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
    connect(packets, &QAbstractItemModel::rowsInserted, this, &MainWindow::onRowsInserted);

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
    for (QLabel *l : {m_statusCaptured, m_statusShown, m_statusDropped, m_statusBackend})
        statusBar()->addPermanentWidget(l);
}

// ---- pure view behaviour --------------------------------------------------------

void MainWindow::onRowsInserted()
{
    if (!m_autoScrollAct->isChecked()) return;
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
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle(tr("Packet #%1").arg(p->number));
    dlg->resize(760, 620);
    auto *view = new PacketDetailsView(dlg);
    view->showPacket(p);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dlg);
    connect(buttons, &QDialogButtonBox::rejected, dlg, &QDialog::reject);
    auto *l = new QVBoxLayout(dlg);
    l->addWidget(view);
    l->addWidget(buttons);
    dlg->open();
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
    const bool visibleOnly = m_presenter->hasActiveFilter()
        && QMessageBox::question(this, tr("Export"), tr("Export only the packets matching the current filter?"))
               == QMessageBox::Yes;
    m_presenter->onExportRequested(path, reg.idForFilter(selected), visibleOnly);
}

void MainWindow::showAbout()
{
    QMessageBox::about(this, tr("About WareHound"),
        tr("<h3>WareHound %1</h3>"
           "<p>Network packet analyzer: Qt %2 Widgets, libpcap, raw AF_PACKET sockets "
           "and an epoll/kqueue reactor, optional libsniffer pipeline.</p>")
            .arg(QApplication::applicationVersion(), QString::fromLatin1(qVersion())));
}

void MainWindow::saveLayout() const
{
    QSettings s;
    s.beginGroup(QStringLiteral("layout"));
    s.setValue(QStringLiteral("version"), kLayoutVersion);
    s.setValue(QStringLiteral("geometry"), saveGeometry());
    s.setValue(QStringLiteral("state"), saveState(kLayoutVersion));
    s.setValue(QStringLiteral("splitter"), m_splitter->saveState());
    s.setValue(QStringLiteral("columns"), m_table->horizontalHeader()->saveState());
    s.setValue(QStringLiteral("autoScroll"), m_autoScrollAct->isChecked());
}

void MainWindow::restoreLayout()
{
    QSettings s;
    s.beginGroup(QStringLiteral("layout"));
    if (s.value(QStringLiteral("version")).toInt() != kLayoutVersion) return;
    restoreGeometry(s.value(QStringLiteral("geometry")).toByteArray());
    restoreState(s.value(QStringLiteral("state")).toByteArray(), kLayoutVersion);
    m_splitter->restoreState(s.value(QStringLiteral("splitter")).toByteArray());
    m_table->horizontalHeader()->restoreState(s.value(QStringLiteral("columns")).toByteArray());
    m_autoScrollAct->setChecked(s.value(QStringLiteral("autoScroll"), true).toBool());
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_presenter) m_presenter->onClosing();
    saveLayout();
    event->accept();
}

}
