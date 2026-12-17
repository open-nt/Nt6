// MIT License - see LICENSE
#include "mainwindow.h"

#include "diagnosticspanel.h"
#include "guidewindow.h"

#include "planner.h"
#include "scheduleview.h"

#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qsavefile.h>
#include <QtGui/qevent.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qkeysequence.h>
#include <QtTsn/qtsninterface.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qcheckbox.h>
#include <QtWidgets/qcombobox.h>
#include <QtWidgets/qfiledialog.h>
#include <QtWidgets/qformlayout.h>
#include <QtWidgets/qheaderview.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qlineedit.h>
#include <QtWidgets/qlistwidget.h>
#include <QtWidgets/qmenu.h>
#include <QtWidgets/qmenubar.h>
#include <QtWidgets/qmessagebox.h>
#include <QtWidgets/qplaintextedit.h>
#include <QtWidgets/qscrollarea.h>
#include <QtWidgets/qspinbox.h>
#include <QtWidgets/qsplitter.h>
#include <QtWidgets/qstatusbar.h>
#include <QtWidgets/qtablewidget.h>
#include <QtWidgets/qtabwidget.h>
#include <QtWidgets/qtoolbar.h>

namespace NtTsnPlannerApp {

namespace {

enum EntryColumn { CommandColumn, IntervalColumn, FirstClassColumn };
constexpr int PriorityCount = 16; // socket priorities 0 to 15, the columns of the priority map grid
enum StreamColumn {
    NameColumn,
    DestinationColumn,
    PortColumn,
    PriorityColumn,
    PeriodColumn,
    FrameColumn,
    FramesColumn,
    LatencyColumn,
    ClassColumn,
    BandwidthColumn,
    StreamColumnCount
};

const char *const commandNames[] = {"set", "hold", "release"};

QString micro(qint64 ns) {
    QString s = QString::number(static_cast<double>(ns) / 1000.0, 'f', 3);
    while (s.endsWith(QLatin1Char('0')))
        s.chop(1);
    if (s.endsWith(QLatin1Char('.')))
        s.chop(1);
    return s;
}

bool parseMicro(const QString &text, qint64 *ns) {
    bool ok = false;
    const double v = text.trimmed().toDouble(&ok);
    if (!ok || v < 0)
        return false;
    *ns = qRound64(v * 1000.0);
    return true;
}

// A class's colour, faint enough to read text on, in light and dark palettes alike.
QColor tint(int trafficClass) {
    QColor c = ScheduleView::classColor(trafficClass);
    c.setAlphaF(0.22F);
    return c;
}

// The text of an editable column of a stream's row.
QString streamText(const QTsnStream &s, int column) {
    switch (column) {
    case NameColumn:
        return s.name();
    case DestinationColumn:
        return s.destination().toString();
    case PortColumn:
        return QString::number(s.port());
    case PriorityColumn:
        return QString::number(s.priority());
    case PeriodColumn:
        return micro(s.period());
    case FrameColumn:
        return QString::number(s.maxFrameSize());
    case FramesColumn:
        return QString::number(s.framesPerPeriod());
    case LatencyColumn:
        return micro(s.maxLatency());
    default:
        return QString();
    }
}

QTableWidgetItem *readOnly(const QString &text) {
    auto *item = new QTableWidgetItem(text);
    item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    return item;
}

} // namespace

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    m_view = new ScheduleView;
    m_entries = new QTableWidget;
    m_entries->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_entries->setSelectionMode(QAbstractItemView::SingleSelection);
    m_streams = new QTableWidget(0, StreamColumnCount);
    m_streams->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_streams->setSelectionMode(QAbstractItemView::SingleSelection);
    m_streams->setHorizontalHeaderLabels(
        {QStringLiteral("Name"), QStringLiteral("Destination"), QStringLiteral("Port"), QStringLiteral("Priority"),
         QStringLiteral("Period (µs)"), QStringLiteral("Frame (bytes)"), QStringLiteral("Frames"),
         QStringLiteral("Latency limit (µs)"), QStringLiteral("Class"), QStringLiteral("Mbit/s")});
    m_commands = new QPlainTextEdit;
    m_commands->setReadOnly(true);
    m_commands->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    m_cpp = new QPlainTextEdit;
    m_cpp->setReadOnly(true);
    m_cpp->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_problems = new QListWidget;
    m_summary = new QLabel;
    m_summary->setWordWrap(true);

    m_tabs = new QTabWidget;
    m_tabs->addTab(m_entries, QStringLiteral("Gate Control List"));
    m_tabs->addTab(m_streams, QStringLiteral("Streams"));
    // The settings scroll when the tab is shorter than they are, as with many traffic classes in the priority map grid,
    // rather than being squeezed on top of each other.
    auto *settings = new QScrollArea;
    settings->setWidget(buildSettings());
    settings->setWidgetResizable(true);
    settings->setFrameShape(QFrame::NoFrame);
    m_tabs->addTab(settings, QStringLiteral("Interface"));
    m_tabs->addTab(m_commands, QStringLiteral("tc Commands"));
    m_tabs->addTab(m_cpp, QStringLiteral("C++"));
    m_diagnostics = new DiagnosticsPanel;
    m_tabs->addTab(m_diagnostics, QStringLiteral("Diagnostics"));

    auto *side = new QWidget;
    auto *sideLayout = new QVBoxLayout(side);
    sideLayout->setContentsMargins(0, 0, 0, 0);
    sideLayout->addWidget(new QLabel(QStringLiteral("<b>Problems</b>")));
    sideLayout->addWidget(m_problems, 1);
    sideLayout->addWidget(m_summary);

    auto *bottom = new QSplitter(Qt::Horizontal);
    bottom->addWidget(m_tabs);
    bottom->addWidget(side);
    bottom->setStretchFactor(0, 3);
    bottom->setStretchFactor(1, 2);

    auto *main = new QSplitter(Qt::Vertical);
    main->addWidget(m_view);
    main->addWidget(bottom);
    main->setStretchFactor(0, 2);
    main->setStretchFactor(1, 3);
    main->setSizes({250, 470});
    setCentralWidget(main);

    buildMenus();
    m_view->setFocus(); // so that + and - zoom from the start

    connect(m_entries, &QTableWidget::itemChanged, this, &MainWindow::entryChanged);
    connect(m_streams, &QTableWidget::itemChanged, this, &MainWindow::streamChanged);
    connect(m_entries, &QTableWidget::itemSelectionChanged, this, [this] {
        if (!m_updating)
            m_view->setSelectedEntry(m_entries->currentRow());
    });
    connect(m_view, &ScheduleView::entrySelected, this, [this](int index) {
        m_tabs->setCurrentWidget(m_entries);
        m_entries->selectRow(index);
    });
    connect(m_view, &ScheduleView::scheduleEdited, this, [this] {
        m_config.setSchedule(m_view->configuration().schedule());
        edited();
    });

    resize(1180, 760);
    statusBar()->showMessage(QStringLiteral(
        "Drag the lines between entries to move their boundaries; the wheel zooms. F1 opens the TSN guide."));
    setConfiguration(exampleConfiguration());
    m_modified = false;
    updateTitle();
}

QTsnConfiguration MainWindow::exampleConfiguration() {
    QTsnConfiguration c;
    c.setInterfaceName(QStringLiteral("eth0"));
    c.setTrafficClassCount(3);
    QList<int> map(16, 2);
    map[3] = 0; // the control loop
    map[4] = 1; // the camera
    c.setPriorityMap(map);
    c.setQueues({{1, 0}, {1, 1}, {1, 2}});
    c.setOffload(QTsnConfiguration::FullOffload);
    QTsnStream control(QStringLiteral("turret control"), QHostAddress(QStringLiteral("239.0.0.1")), 7000, 3, 1000000,
                       128);
    control.setMaxLatency(250000);
    QTsnStream camera(QStringLiteral("driver camera"), QHostAddress(QStringLiteral("239.0.0.10")), 5004, 4, 125000,
                      1400);
    camera.setMaxLatency(2000000);
    c.setStreams({control, camera});
    QString error;
    c.setSchedule(sizedSchedule(c, 1000000, 1000, &error));
    return c;
}

QWidget *MainWindow::buildSettings() {
    auto *page = new QWidget;
    auto *form = new QFormLayout(page);
    m_interface = new QLineEdit;
    m_classes = new QSpinBox;
    m_classes->setRange(1, 8);
    m_priorityMap = new QLineEdit;
    m_priorityMap->setToolTip(
        QStringLiteral("The traffic class of each socket priority, 0 to 15, separated by spaces"));
    m_mapGrid = new QTableWidget(0, PriorityCount);
    m_mapGrid->setSelectionMode(QAbstractItemView::NoSelection);
    m_mapGrid->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_mapGrid->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_mapGrid->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_mapGrid->setToolTip(QStringLiteral("Click a cell to move that priority to that class"));
    connect(m_mapGrid, &QTableWidget::cellClicked, this, &MainWindow::mapCellClicked);
    auto *mapBox = new QWidget;
    auto *mapLayout = new QVBoxLayout(mapBox);
    mapLayout->setContentsMargins(0, 0, 0, 0);
    mapLayout->addWidget(m_mapGrid, 0, Qt::AlignLeft);
    auto *mapNote = new QLabel(QStringLiteral("Columns are socket priorities; • marks one a stream uses. Click a "
                                              "cell to move its priority to that class."));
    mapNote->setWordWrap(true);
    mapNote->setObjectName(QStringLiteral("priorityMapNote"));
    mapLayout->addWidget(mapNote);
    mapLayout->addWidget(m_priorityMap);
    m_queues = new QLineEdit;
    m_queues->setToolTip(QStringLiteral("The queues of each class as count@offset, such as 1@0 1@1 2@2"));
    m_queueGrid = new QTableWidget;
    m_queueGrid->setSelectionMode(QAbstractItemView::NoSelection);
    m_queueGrid->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_queueGrid->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_queueGrid->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_cardQueues = new QSpinBox;
    m_cardQueues->setRange(1, 64);
    m_cardQueues->setValue(m_cardQueueCount);
    m_cardQueues->setToolTip(
        QStringLiteral("The card's transmit queues, as ethtool -l shows them (an Intel i210, i225 or "
                       "i226 has 4); it is not saved"));
    connect(m_cardQueues, &QSpinBox::valueChanged, this, [this](int count) { setCardQueues(count); });
    auto *queueBox = new QWidget;
    auto *queueLayout = new QVBoxLayout(queueBox);
    queueLayout->setContentsMargins(0, 0, 0, 0);
    queueLayout->addWidget(m_queueGrid, 0, Qt::AlignLeft);
    auto *cardRow = new QHBoxLayout;
    cardRow->addWidget(new QLabel(QStringLiteral("The card has")));
    cardRow->addWidget(m_cardQueues);
    cardRow->addWidget(new QLabel(QStringLiteral("transmit queues (ethtool -l).")));
    cardRow->addStretch(1);
    queueLayout->addLayout(cardRow);
    auto *queueNote = new QLabel(QStringLiteral("Set how many queues each class has; they follow on from each other. "
                                                "A class's frames go out through its queues."));
    queueNote->setWordWrap(true);
    queueLayout->addWidget(queueNote);
    queueLayout->addWidget(m_queues);
    m_offload = new QComboBox;
    m_offload->addItems(
        {QStringLiteral("Software scheduling"), QStringLiteral("TxTime assist"), QStringLiteral("Full offload")});
    m_txTimeDelay = new QSpinBox;
    m_txTimeDelay->setRange(0, 100000);
    m_txTimeDelay->setSuffix(QStringLiteral(" µs"));
    m_cycleTime = new QSpinBox;
    m_cycleTime->setRange(0, 10000000);
    m_cycleTime->setSuffix(QStringLiteral(" µs"));
    m_cycleTime->setSpecialValueText(QStringLiteral("sum of the entries"));
    m_baseTime = new QLineEdit;
    m_baseTime->setToolTip(QStringLiteral("Nanoseconds since the TAI epoch; 0 starts at the next whole cycle"));
    m_linkSpeedBox = new QSpinBox;
    m_linkSpeedBox->setRange(10, 100000);
    m_linkSpeedBox->setSuffix(QStringLiteral(" Mbit/s"));
    m_linkSpeedBox->setToolTip(QStringLiteral("The speed the planner works out frame times for; it is not saved"));
    // Frame preemption: the switch, then a box for each class, then verification and the fragment size.
    m_preemption = new QCheckBox(QStringLiteral("Preempt frames (IEEE 802.1Qbu and 802.3br)"));
    m_preemption->setToolTip(QStringLiteral("Lets the frames of express classes interrupt those of preemptible ones, "
                                            "so that a window's guard band shrinks to a fragment"));
    m_preemptVerify = new QCheckBox(QStringLiteral("Verify the link partner"));
    m_preemptVerify->setToolTip(
        QStringLiteral("Check that the other end supports preemption before preempting (verify frames)"));
    m_fragmentSize = new QComboBox;
    for (int size : {60, 124, 188, 252})
        m_fragmentSize->addItem(QStringLiteral("%1 bytes").arg(size), size);
    m_fragmentSize->setToolTip(QStringLiteral("The smallest fragment the MAC sends before it preempts a frame"));
    auto *preemptionBox = new QWidget;
    auto *preemptionLayout = new QVBoxLayout(preemptionBox);
    preemptionLayout->setContentsMargins(0, 0, 0, 0);
    preemptionLayout->addWidget(m_preemption);
    m_preemptibleRow = new QHBoxLayout;
    m_preemptibleRow->addWidget(new QLabel(QStringLiteral("Preemptible:")));
    m_preemptibleRow->addStretch(1);
    preemptionLayout->addLayout(m_preemptibleRow);
    auto *fragmentRow = new QHBoxLayout;
    fragmentRow->addWidget(m_preemptVerify);
    fragmentRow->addSpacing(16);
    fragmentRow->addWidget(new QLabel(QStringLiteral("Smallest fragment:")));
    fragmentRow->addWidget(m_fragmentSize);
    fragmentRow->addStretch(1);
    preemptionLayout->addLayout(fragmentRow);
    m_preemptionNote = new QLabel;
    m_preemptionNote->setWordWrap(true);
    m_preemptionNote->setObjectName(QStringLiteral("preemptionNote"));
    preemptionLayout->addWidget(m_preemptionNote);
    form->addRow(QStringLiteral("Interface:"), m_interface);
    form->addRow(QStringLiteral("Traffic classes:"), m_classes);
    // The grid is sixteen columns wide: it takes the whole width of the tab, under its label.
    form->addRow(new QLabel(QStringLiteral("Priority map:")));
    form->addRow(mapBox);
    form->addRow(new QLabel(QStringLiteral("Queues:")));
    form->addRow(queueBox);
    form->addRow(QStringLiteral("Offload:"), m_offload);
    form->addRow(QStringLiteral("TxTime delay:"), m_txTimeDelay);
    form->addRow(QStringLiteral("Cycle time:"), m_cycleTime);
    form->addRow(QStringLiteral("Base time (ns):"), m_baseTime);
    form->addRow(QStringLiteral("Link speed:"), m_linkSpeedBox);
    form->addRow(new QLabel(QStringLiteral("Frame preemption:")));
    form->addRow(preemptionBox);
    for (QLineEdit *e : {m_interface, m_priorityMap, m_queues, m_baseTime})
        connect(e, &QLineEdit::editingFinished, this, &MainWindow::settingsChanged);
    for (QSpinBox *b : {m_classes, m_txTimeDelay, m_cycleTime, m_linkSpeedBox})
        connect(b, &QSpinBox::valueChanged, this, [this](int) { settingsChanged(); });
    connect(m_offload, &QComboBox::currentIndexChanged, this, [this](int) { settingsChanged(); });
    connect(m_fragmentSize, &QComboBox::currentIndexChanged, this, [this](int) { settingsChanged(); });
    for (QCheckBox *box : {m_preemption, m_preemptVerify})
        connect(box, &QCheckBox::toggled, this, [this](bool) { settingsChanged(); });
    return page;
}

void MainWindow::buildMenus() {
    QMenu *file = menuBar()->addMenu(QStringLiteral("&File"));
    QToolBar *bar = addToolBar(QStringLiteral("File"));
    QAction *newAction = file->addAction(QStringLiteral("&New"), this, &MainWindow::newFile);
    newAction->setShortcut(QKeySequence::New);
    QAction *openAction = file->addAction(QStringLiteral("&Open…"), this, &MainWindow::open);
    openAction->setShortcut(QKeySequence::Open);
    QAction *saveAction = file->addAction(QStringLiteral("&Save"), this, [this] { save(); });
    saveAction->setShortcut(QKeySequence::Save);
    file->addAction(QStringLiteral("Save &As…"), this, [this] { saveAs(); });
    file->addSeparator();
    file->addAction(QStringLiteral("&Export tc Commands…"), this, &MainWindow::exportCommands);
    file->addAction(QStringLiteral("Export C&++ Header…"), this, &MainWindow::exportCpp);
    file->addSeparator();
    QAction *quit = file->addAction(QStringLiteral("&Quit"), this, &QWidget::close);
    quit->setShortcut(QKeySequence::Quit);
    bar->addAction(newAction);
    bar->addAction(openAction);
    bar->addAction(saveAction);

    QMenu *schedule = menuBar()->addMenu(QStringLiteral("&Schedule"));
    QAction *size = schedule->addAction(QStringLiteral("&Size from Streams"), this, [this] { sizeFromStreams(); });
    schedule->addSeparator();
    schedule->addAction(QStringLiteral("&Add Entry"), this, &MainWindow::addEntry);
    schedule->addAction(QStringLiteral("&Remove Entry"), this, &MainWindow::removeEntry);
    QMenu *streams = menuBar()->addMenu(QStringLiteral("S&treams"));
    streams->addAction(QStringLiteral("&Add Stream"), this, &MainWindow::addStream);
    streams->addAction(QStringLiteral("&Remove Stream"), this, &MainWindow::removeStream);
    QMenu *view = menuBar()->addMenu(QStringLiteral("&View"));
    QAction *zoomIn = view->addAction(QStringLiteral("Zoom &In"), m_view, &ScheduleView::zoomIn);
    zoomIn->setShortcut(QKeySequence::ZoomIn);
    QAction *zoomOut = view->addAction(QStringLiteral("Zoom &Out"), m_view, &ScheduleView::zoomOut);
    zoomOut->setShortcut(QKeySequence::ZoomOut);
    QAction *wholeCycle = view->addAction(QStringLiteral("&Whole Cycle"), m_view, &ScheduleView::resetZoom);
    wholeCycle->setShortcut(QKeySequence(QStringLiteral("Ctrl+0")));
    QMenu *help = menuBar()->addMenu(QStringLiteral("&Help"));
    QAction *guide = help->addAction(QStringLiteral("&TSN Guide"), this, [this] { showGuide(); });
    guide->setShortcut(QKeySequence::HelpContents);
    help->addAction(QStringLiteral("&Tutorial: Planning a Schedule"), this,
                    [this] { showGuide(QStringLiteral("tutorial.html")); });
    help->addAction(QStringLiteral("&Glossary"), this, [this] { showGuide(QStringLiteral("glossary.html")); });
    bar->addSeparator();
    bar->addAction(size);
    bar->addSeparator();
    bar->addAction(guide);
}

QString MainWindow::chapterForCurrentTab() const {
    QWidget *tab = m_tabs->currentWidget();
    if (tab == m_entries)
        return QStringLiteral("gates.html");
    if (tab == m_streams)
        return QStringLiteral("streams.html");
    if (tab == m_commands || tab == m_cpp)
        return QStringLiteral("linux.html");
    if (tab == m_diagnostics)
        return QStringLiteral("diagnostics.html");
    return QStringLiteral("classes.html"); // the Interface tab: classes, the priority map and queues
}

GuideWindow *MainWindow::showGuide(const QString &chapter) {
    if (!m_guide)
        m_guide = new GuideWindow(this);
    m_guide->showChapter(chapter.isEmpty() ? chapterForCurrentTab() : chapter);
    m_guide->show();
    m_guide->raise();
    m_guide->activateWindow();
    return m_guide;
}

void MainWindow::setConfiguration(const QTsnConfiguration &configuration) {
    m_config = configuration;
    refresh();
}

void MainWindow::setLinkSpeed(qint64 megabitsPerSecond) {
    m_linkSpeed = megabitsPerSecond;
    refresh();
}

void MainWindow::refresh() {
    m_updating = true;
    const QTsnSchedule schedule = m_config.schedule();
    const QList<QTsnSchedule::Entry> entries = schedule.entries();
    const int classes = m_config.trafficClassCount();

    m_entries->setColumnCount(FirstClassColumn + classes);
    QStringList headers{QStringLiteral("Command"), QStringLiteral("Interval (µs)")};
    for (int tc = 0; tc < classes; ++tc)
        headers << QStringLiteral("Class %1").arg(tc);
    m_entries->setHorizontalHeaderLabels(headers);
    m_entries->setRowCount(static_cast<int>(entries.size()));
    for (int row = 0; row < entries.size(); ++row) {
        const QTsnSchedule::Entry &e = entries.at(row);
        m_entries->setItem(row, CommandColumn,
                           new QTableWidgetItem(QLatin1String(commandNames[static_cast<int>(e.command)])));
        m_entries->setItem(row, IntervalColumn, new QTableWidgetItem(micro(e.interval)));
        for (int tc = 0; tc < classes; ++tc) {
            auto *item = new QTableWidgetItem;
            item->setFlags((item->flags() | Qt::ItemIsUserCheckable) & ~Qt::ItemIsEditable);
            item->setCheckState((e.gateMask >> tc) & 1U ? Qt::Checked : Qt::Unchecked);
            item->setBackground(tint(tc));
            m_entries->setItem(row, FirstClassColumn + tc, item);
        }
    }

    const QList<QTsnStream> streams = m_config.streams();
    m_streams->setRowCount(static_cast<int>(streams.size()));
    for (int row = 0; row < streams.size(); ++row) {
        const QTsnStream &s = streams.at(row);
        for (int column = NameColumn; column <= LatencyColumn; ++column)
            m_streams->setItem(row, column, new QTableWidgetItem(streamText(s, column)));
        const int tc = m_config.trafficClassForPriority(s.priority());
        auto *cls = readOnly(tc >= 0 ? QString::number(tc) : QStringLiteral("—"));
        if (tc >= 0)
            cls->setBackground(tint(tc));
        m_streams->setItem(row, ClassColumn, cls);
        m_streams->setItem(row, BandwidthColumn,
                           readOnly(QString::number(static_cast<double>(s.bandwidth()) / 1e6, 'f', 1)));
    }

    m_interface->setText(m_config.interfaceName());
    m_classes->setValue(classes);
    QStringList map;
    for (int tc : m_config.priorityMap())
        map << QString::number(tc);
    m_priorityMap->setText(map.join(QLatin1Char(' ')));
    refreshMapGrid();
    QStringList queues;
    for (const QTsnConfiguration::QueueRange &q : m_config.queues())
        queues << QStringLiteral("%1@%2").arg(q.count).arg(q.offset);
    m_queues->setText(queues.join(QLatin1Char(' ')));
    refreshQueueGrid();
    m_offload->setCurrentIndex(static_cast<int>(m_config.offload()));
    m_txTimeDelay->setValue(static_cast<int>(m_config.txTimeDelay() / 1000));
    m_txTimeDelay->setEnabled(m_config.offload() == QTsnConfiguration::TxTimeAssist);
    m_cycleTime->setValue(static_cast<int>(schedule.cycleTime() / 1000));
    m_baseTime->setText(QString::number(schedule.baseTime()));
    m_linkSpeedBox->setValue(static_cast<int>(m_linkSpeed));
    refreshPreemption();
    m_updating = false;
    refreshDerived();
}

void MainWindow::refreshPreemption() {
    const QTsnConfiguration::FramePreemption fp = m_config.framePreemption();
    const int classes = m_config.trafficClassCount();
    // A box for each class, made again when the number of classes changes.
    while (m_preemptibleChecks.size() > classes)
        delete m_preemptibleChecks.takeLast();
    while (m_preemptibleChecks.size() < classes) {
        const int tc = static_cast<int>(m_preemptibleChecks.size());
        auto *box = new QCheckBox(QStringLiteral("Class %1").arg(tc));
        box->setToolTip(QStringLiteral("Frames of class %1 may be interrupted by express frames").arg(tc));
        connect(box, &QCheckBox::toggled, this, [this](bool) { settingsChanged(); });
        // Before the stretch at the end of the row.
        m_preemptibleRow->insertWidget(m_preemptibleRow->count() - 1, box);
        m_preemptibleChecks.append(box);
    }
    // Preemption is on while any class is preemptible.
    const bool enabled = fp.preemptibleClasses != 0;
    m_preemption->setChecked(enabled);
    for (int tc = 0; tc < classes; ++tc) {
        m_preemptibleChecks.at(tc)->setChecked(m_config.isPreemptible(tc));
        m_preemptibleChecks.at(tc)->setEnabled(enabled);
    }
    m_preemptVerify->setChecked(fp.verify);
    m_preemptVerify->setEnabled(enabled);
    const int fragment = m_fragmentSize->findData(fp.minFragmentSize);
    m_fragmentSize->setCurrentIndex(fragment >= 0 ? fragment : 0);
    m_fragmentSize->setEnabled(enabled);
    const qint64 full = guardBand(m_linkSpeed);
    const qint64 fragmentTime = preemptionGuardBand(m_linkSpeed, fp.minFragmentSize);
    m_preemptionNote->setText(
        QStringLiteral("Express classes wait for at most a fragment of a preemptible frame: the guard band before "
                       "their windows drops from %1 to %2 when every class without streams is preemptible. Needs full "
                       "offload and a card with a MAC merge layer (ethtool --show-mm).")
            .arg(formatDuration(full), formatDuration(fragmentTime)));
}

void MainWindow::refreshDerived() {
    m_view->setConfiguration(m_config, m_linkSpeed);
    m_problems->clear();
    const QStringList problems = this->problems();
    if (problems.isEmpty()) {
        auto *ok =
            new QListWidgetItem(QStringLiteral("✔ No problems: the configuration is valid and every stream fits."));
        m_problems->addItem(ok);
    } else {
        m_problems->addItems(problems);
    }
    const QTsnSchedule schedule = m_config.schedule();
    const qint64 cycle = schedule.effectiveCycleTime();
    QStringList lines;
    for (int tc = 0; tc < m_config.trafficClassCount(); ++tc) {
        const qint64 demand = classDemand(m_config, tc, cycle, m_linkSpeed);
        lines << QStringLiteral("Class %1: open %2, frames %3")
                     .arg(tc)
                     .arg(formatDuration(schedule.gateOpenTime(tc)), formatDuration(demand));
    }
    m_summary->setText(lines.join(QLatin1Char('\n')));
    m_commands->setPlainText(trafficControlText());
    m_cpp->setPlainText(cppText());
    m_diagnostics->setPlan(m_config);
}

QStringList MainWindow::problems() const {
    QStringList all = m_config.validate();
    all << plannerWarnings(m_config, m_linkSpeed);
    all.removeAll(QStringLiteral("no interface"));
    int used = 0;
    for (const QTsnConfiguration::QueueRange &q : m_config.queues())
        used = qMax(used, q.offset + q.count);
    if (used > m_cardQueueCount)
        all << QStringLiteral("the traffic classes use %1 queues; the card has %2").arg(used).arg(m_cardQueueCount);
    if (m_config.interfaceName().isEmpty())
        all.prepend(QStringLiteral("no interface name"));
    return all;
}

QString MainWindow::trafficControlText() const {
    return QStringLiteral("#!/bin/sh\n# Made by nttsnplanner; needs CAP_NET_ADMIN.\n") +
           QTsnInterface::trafficControlCommands(m_config).join(QLatin1Char('\n')) + QLatin1Char('\n');
}

QString MainWindow::cppText() const {
    const QString source = m_fileName.isEmpty() ? QStringLiteral("an unsaved plan") : QFileInfo(m_fileName).fileName();
    return cppHeader(m_config, cppFunctionName(m_fileName), source);
}

void MainWindow::edited() {
    m_modified = true;
    updateTitle();
    refreshDerived();
}

void MainWindow::entryChanged(QTableWidgetItem *item) {
    if (m_updating)
        return;
    QTsnSchedule schedule = m_config.schedule();
    QList<QTsnSchedule::Entry> entries = schedule.entries();
    const int row = item->row();
    if (row < 0 || row >= entries.size())
        return;
    QTsnSchedule::Entry &e = entries[row];
    const int column = item->column();
    bool ok = true;
    if (column == CommandColumn) {
        const QString text = item->text().trimmed().toLower();
        ok = false;
        for (int i = 0; i < 3; ++i) {
            if (text == QLatin1String(commandNames[i])) {
                e.command = static_cast<QTsnSchedule::Command>(i);
                ok = true;
            }
        }
    } else if (column == IntervalColumn) {
        qint64 ns = 0;
        ok = parseMicro(item->text(), &ns) && ns > 0;
        if (ok)
            e.interval = ns;
    } else {
        const quint32 bit = 1U << (column - FirstClassColumn);
        e.gateMask = item->checkState() == Qt::Checked ? (e.gateMask | bit) : (e.gateMask & ~bit);
    }
    if (!ok) {
        statusBar()->showMessage(QStringLiteral("\"%1\" is not valid here").arg(item->text()), 4000);
        // Put the old value back in this item: the table is in the middle of telling us about it, so it must not be
        // rebuilt here.
        const QTsnSchedule::Entry old = m_config.schedule().entries().at(row);
        m_updating = true;
        item->setText(column == CommandColumn ? QLatin1String(commandNames[static_cast<int>(old.command)])
                                              : micro(old.interval));
        m_updating = false;
        return;
    }
    schedule.setEntries(entries);
    m_config.setSchedule(schedule);
    edited();
    m_view->setSelectedEntry(row);
}

void MainWindow::streamChanged(QTableWidgetItem *item) {
    if (m_updating)
        return;
    QList<QTsnStream> streams = m_config.streams();
    const int row = item->row();
    if (row < 0 || row >= streams.size())
        return;
    QTsnStream &s = streams[row];
    const QString text = item->text().trimmed();
    bool ok = true;
    qint64 ns = 0;
    switch (item->column()) {
    case NameColumn:
        s.setName(text);
        break;
    case DestinationColumn: {
        const QHostAddress a(text);
        ok = !a.isNull();
        if (ok)
            s.setDestination(a);
        break;
    }
    case PortColumn: {
        const uint port = text.toUInt(&ok);
        ok = ok && port <= 65535;
        if (ok)
            s.setPort(static_cast<quint16>(port));
        break;
    }
    case PriorityColumn: {
        const int p = text.toInt(&ok);
        ok = ok && p >= 0 && p <= 15;
        if (ok)
            s.setPriority(p);
        break;
    }
    case PeriodColumn:
        ok = parseMicro(text, &ns) && ns > 0;
        if (ok)
            s.setPeriod(ns);
        break;
    case FrameColumn: {
        const int bytes = text.toInt(&ok);
        ok = ok && bytes > 0 && bytes <= 9000;
        if (ok)
            s.setMaxFrameSize(bytes);
        break;
    }
    case FramesColumn: {
        const int frames = text.toInt(&ok);
        ok = ok && frames > 0;
        if (ok)
            s.setFramesPerPeriod(frames);
        break;
    }
    case LatencyColumn:
        ok = parseMicro(text, &ns);
        if (ok)
            s.setMaxLatency(ns);
        break;
    default:
        return;
    }
    if (!ok) {
        statusBar()->showMessage(QStringLiteral("\"%1\" is not valid here").arg(text), 4000);
        // Put the old value back in this item; the table must not be rebuilt while it is telling us about it.
        m_updating = true;
        item->setText(streamText(m_config.streams().at(row), item->column()));
        m_updating = false;
        return;
    }
    m_config.setStreams(streams);
    m_modified = true;
    updateTitle();
    // The class and bandwidth columns follow from what changed: update them in place.
    m_updating = true;
    const int tc = m_config.trafficClassForPriority(s.priority());
    if (QTableWidgetItem *cls = m_streams->item(row, ClassColumn)) {
        cls->setText(tc >= 0 ? QString::number(tc) : QStringLiteral("—"));
        cls->setBackground(tc >= 0 ? QBrush(tint(tc)) : QBrush());
    }
    if (QTableWidgetItem *bw = m_streams->item(row, BandwidthColumn))
        bw->setText(QString::number(static_cast<double>(s.bandwidth()) / 1e6, 'f', 1));
    m_updating = false;
    refreshDerived();
}

void MainWindow::refreshMapGrid() {
    const int classes = m_config.trafficClassCount();
    const QList<int> map = m_config.priorityMap();
    const QList<QTsnStream> streams = m_config.streams();
    const bool updating = m_updating;
    m_updating = true;
    m_mapGrid->setRowCount(classes);
    QStringList rows;
    for (int tc = 0; tc < classes; ++tc)
        rows << QStringLiteral("Class %1").arg(tc);
    m_mapGrid->setVerticalHeaderLabels(rows);
    QStringList columns;
    for (int prio = 0; prio < PriorityCount; ++prio) {
        // The streams that send with this priority, for the header mark and the tooltips.
        QStringList users;
        for (const QTsnStream &s : streams)
            if (s.priority() == prio)
                users << s.name();
        columns << (users.isEmpty() ? QString::number(prio) : QStringLiteral("%1•").arg(prio));
        const int mapped = prio < map.size() ? map.at(prio) : -1;
        for (int tc = 0; tc < classes; ++tc) {
            auto *item = new QTableWidgetItem;
            item->setTextAlignment(Qt::AlignCenter);
            QString tip = QStringLiteral("Priority %1").arg(prio);
            if (tc == mapped) {
                item->setText(QStringLiteral("●"));
                item->setForeground(ScheduleView::classColor(tc));
                item->setBackground(tint(tc));
                tip += QStringLiteral(" goes to class %1").arg(tc);
            } else {
                tip += QStringLiteral(": click to move it to class %1").arg(tc);
            }
            if (!users.isEmpty())
                tip += QStringLiteral("\nUsed by %1").arg(users.join(QLatin1String(", ")));
            item->setToolTip(tip);
            m_mapGrid->setItem(tc, prio, item);
        }
    }
    m_mapGrid->setHorizontalHeaderLabels(columns);
    // Small square cells, and the grid exactly as big as its cells, so that every class shows without scrolling.
    const QFontMetrics fm = m_mapGrid->fontMetrics();
    const int CellWidth = qMax(24, fm.horizontalAdvance(QStringLiteral("15•")) + 10);
    const int CellHeight = qMax(22, fm.height() + 8);
    m_mapGrid->horizontalHeader()->setStretchLastSection(false);
    for (int prio = 0; prio < PriorityCount; ++prio)
        m_mapGrid->setColumnWidth(prio, CellWidth);
    for (int tc = 0; tc < classes; ++tc)
        m_mapGrid->setRowHeight(tc, CellHeight);
    // As big as the sections really are, whatever the style made of the sizes asked for.
    const int frame = 2 * m_mapGrid->frameWidth();
    m_mapGrid->setFixedSize(
        m_mapGrid->verticalHeader()->sizeHint().width() + m_mapGrid->horizontalHeader()->length() + frame,
        m_mapGrid->horizontalHeader()->sizeHint().height() + m_mapGrid->verticalHeader()->length() + frame);
    m_updating = updating;
}

void MainWindow::refreshQueueGrid() {
    const int classes = m_config.trafficClassCount();
    const QList<QTsnConfiguration::QueueRange> queues = m_config.queues();
    int used = 0;
    for (const QTsnConfiguration::QueueRange &q : queues)
        used = qMax(used, q.offset + q.count);
    const int columns = qMax(m_cardQueueCount, used);
    const bool updating = m_updating;
    m_updating = true;
    m_queueGrid->setRowCount(classes);
    m_queueGrid->setColumnCount(1 + columns);
    QStringList rows;
    for (int tc = 0; tc < classes; ++tc)
        rows << QStringLiteral("Class %1").arg(tc);
    m_queueGrid->setVerticalHeaderLabels(rows);
    QStringList headers{QStringLiteral("Queues")};
    for (int q = 0; q < columns; ++q)
        headers << (q < m_cardQueueCount ? QString::number(q) : QStringLiteral("%1!").arg(q));
    m_queueGrid->setHorizontalHeaderLabels(headers);
    for (int tc = 0; tc < classes; ++tc) {
        const QTsnConfiguration::QueueRange range = queues.value(tc, {0, -1});
        // The spin boxes stay from one refresh to the next: one may be what is calling.
        auto *count = qobject_cast<QSpinBox *>(m_queueGrid->cellWidget(tc, 0));
        if (!count) {
            count = new QSpinBox;
            count->setRange(1, 16);
            count->setToolTip(QStringLiteral("How many transmit queues class %1 has").arg(tc));
            connect(count, &QSpinBox::valueChanged, this, [this, tc](int value) {
                if (!m_updating)
                    setQueueCount(tc, value);
            });
            m_queueGrid->setCellWidget(tc, 0, count);
        }
        count->setValue(qMax(1, range.count));
        for (int q = 0; q < columns; ++q) {
            auto *item = new QTableWidgetItem;
            item->setTextAlignment(Qt::AlignCenter);
            const bool owned = q >= range.offset && q < range.offset + range.count;
            QString tip = QStringLiteral("Queue %1").arg(q);
            if (owned) {
                item->setText(QStringLiteral("●"));
                item->setForeground(ScheduleView::classColor(tc));
                item->setBackground(tint(tc));
                tip += QStringLiteral(" carries class %1").arg(tc);
            }
            if (q >= m_cardQueueCount)
                tip += QStringLiteral("; the card has only %1 queues").arg(m_cardQueueCount);
            item->setToolTip(tip);
            m_queueGrid->setItem(tc, 1 + q, item);
        }
    }
    const QFontMetrics fm = m_queueGrid->fontMetrics();
    const int cellWidth = qMax(24, fm.horizontalAdvance(QStringLiteral("15!")) + 10);
    m_queueGrid->horizontalHeader()->setStretchLastSection(false);
    m_queueGrid->setColumnWidth(0, qMax(80, fm.horizontalAdvance(QStringLiteral("Queues")) + 60));
    for (int q = 0; q < columns; ++q)
        m_queueGrid->setColumnWidth(1 + q, cellWidth);
    for (int tc = 0; tc < classes; ++tc)
        m_queueGrid->setRowHeight(tc, qMax(fm.height() + 10, m_queueGrid->cellWidget(tc, 0)->sizeHint().height()));
    const int frame = 2 * m_queueGrid->frameWidth();
    m_queueGrid->setFixedSize(
        m_queueGrid->verticalHeader()->sizeHint().width() + m_queueGrid->horizontalHeader()->length() + frame,
        m_queueGrid->horizontalHeader()->sizeHint().height() + m_queueGrid->verticalHeader()->length() + frame);
    m_updating = updating;
}

void MainWindow::setQueueCount(int trafficClass, int count) {
    QList<QTsnConfiguration::QueueRange> queues = m_config.queues();
    if (trafficClass < 0 || trafficClass >= m_config.trafficClassCount() || count < 1)
        return;
    while (queues.size() < m_config.trafficClassCount())
        queues.append({1, 0});
    queues[trafficClass].count = count;
    // One after another, as taprio and mqprio need.
    int offset = 0;
    for (QTsnConfiguration::QueueRange &q : queues) {
        q.count = qMax(1, q.count);
        q.offset = offset;
        offset += q.count;
    }
    if (queues == m_config.queues())
        return;
    m_config.setQueues(queues);
    m_modified = true;
    updateTitle();
    refresh();
}

void MainWindow::setCardQueues(int count) {
    if (count == m_cardQueueCount || count < 1)
        return;
    m_cardQueueCount = count;
    if (m_cardQueues->value() != count)
        m_cardQueues->setValue(count);
    refreshQueueGrid();
    refreshDerived();
}

void MainWindow::mapCellClicked(int row, int column) {
    if (m_updating || row < 0 || row >= m_config.trafficClassCount() || column < 0 || column >= PriorityCount)
        return;
    QList<int> map = m_config.priorityMap();
    while (map.size() < PriorityCount)
        map.append(0);
    if (map.at(column) == row)
        return;
    map[column] = row;
    m_config.setPriorityMap(map);
    m_modified = true;
    updateTitle();
    refresh();
}

void MainWindow::settingsChanged() {
    if (m_updating)
        return;
    QTsnConfiguration c = m_config;
    c.setInterfaceName(m_interface->text().trimmed());
    const int classes = m_classes->value();
    if (classes != c.trafficClassCount()) {
        // A new number of classes: one queue each, and priorities of classes that went away to the last class.
        c.setTrafficClassCount(classes);
        QList<QTsnConfiguration::QueueRange> queues;
        for (int tc = 0; tc < classes; ++tc)
            queues.append({1, tc});
        c.setQueues(queues);
        QList<int> map = c.priorityMap();
        for (int &tc : map)
            tc = qMin(tc, classes - 1);
        c.setPriorityMap(map);
    } else {
        QList<int> map;
        for (const QString &part : m_priorityMap->text().split(QLatin1Char(' '), Qt::SkipEmptyParts))
            map << part.toInt();
        c.setPriorityMap(map);
        QList<QTsnConfiguration::QueueRange> queues;
        for (const QString &part : m_queues->text().split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
            const QStringList pair = part.split(QLatin1Char('@'));
            if (pair.size() == 2)
                queues.append({pair.at(0).toInt(), pair.at(1).toInt()});
        }
        c.setQueues(queues);
    }
    c.setOffload(static_cast<QTsnConfiguration::Offload>(m_offload->currentIndex()));
    c.setTxTimeDelay(static_cast<qint64>(m_txTimeDelay->value()) * 1000);
    QTsnConfiguration::FramePreemption fp = c.framePreemption();
    const bool enable = m_preemption->isChecked();
    fp.verify = m_preemptVerify->isChecked();
    fp.minFragmentSize = m_fragmentSize->currentData().toInt();
    fp.preemptibleClasses = 0;
    for (int tc = 0; enable && tc < m_preemptibleChecks.size() && tc < c.trafficClassCount() && tc < 32; ++tc) {
        if (m_preemptibleChecks.at(tc)->isChecked())
            fp.preemptibleClasses |= 1U << tc;
    }
    // Preemption is on while a class is preemptible, so turning it on with no class chosen makes the classes without
    // streams preemptible, as is usual, or else the last class.
    if (enable && !m_config.framePreemption().preemptibleClasses && !fp.preemptibleClasses) {
        const QList<int> scheduled = scheduledClasses(c);
        for (int tc = 0; tc < c.trafficClassCount() && tc < 32; ++tc) {
            if (!scheduled.contains(tc))
                fp.preemptibleClasses |= 1U << tc;
        }
        if (!fp.preemptibleClasses && c.trafficClassCount() > 1)
            fp.preemptibleClasses = 1U << (c.trafficClassCount() - 1);
    }
    c.setFramePreemption(fp);
    QTsnSchedule schedule = c.schedule();
    schedule.setCycleTime(static_cast<qint64>(m_cycleTime->value()) * 1000);
    bool ok = false;
    const qint64 base = m_baseTime->text().trimmed().toLongLong(&ok);
    if (ok && base >= 0)
        schedule.setBaseTime(base);
    c.setSchedule(schedule);
    m_linkSpeed = m_linkSpeedBox->value();
    if (c == m_config) {
        refreshDerived();
        return;
    }
    m_config = c;
    m_modified = true;
    updateTitle();
    refresh();
}

bool MainWindow::sizeFromStreams() {
    qint64 cycle = m_config.schedule().effectiveCycleTime();
    if (cycle <= 0) {
        for (const QTsnStream &s : m_config.streams())
            cycle = qMax(cycle, s.period());
    }
    QString error;
    const QTsnSchedule schedule = sizedSchedule(m_config, cycle, m_linkSpeed, &error);
    if (schedule.isEmpty()) {
        statusBar()->showMessage(QStringLiteral("Cannot size the schedule: %1").arg(error), 6000);
        return false;
    }
    m_config.setSchedule(schedule);
    m_modified = true;
    updateTitle();
    refresh();
    statusBar()->showMessage(QStringLiteral("Sized %1 windows for %2 streams in a %3 cycle")
                                 .arg(schedule.entries().size() - 1)
                                 .arg(m_config.streams().size())
                                 .arg(formatDuration(cycle)),
                             6000);
    return true;
}

void MainWindow::addEntry() {
    QTsnSchedule schedule = m_config.schedule();
    const int classes = m_config.trafficClassCount();
    schedule.appendEntry(classes >= 32 ? 0xffffffffU : (1U << classes) - 1, 100000);
    m_config.setSchedule(schedule);
    m_modified = true;
    updateTitle();
    refresh();
    m_entries->selectRow(static_cast<int>(schedule.entries().size()) - 1);
}

void MainWindow::removeEntry() {
    const int row = m_entries->currentRow();
    QTsnSchedule schedule = m_config.schedule();
    QList<QTsnSchedule::Entry> entries = schedule.entries();
    if (row < 0 || row >= entries.size())
        return;
    entries.removeAt(row);
    schedule.setEntries(entries);
    m_config.setSchedule(schedule);
    m_modified = true;
    updateTitle();
    refresh();
}

void MainWindow::addStream() {
    QList<QTsnStream> streams = m_config.streams();
    streams.append(QTsnStream(QStringLiteral("stream %1").arg(streams.size() + 1),
                              QHostAddress(QStringLiteral("239.0.0.%1").arg(streams.size() + 20)), 6000, 0, 1000000,
                              256));
    m_config.setStreams(streams);
    m_modified = true;
    updateTitle();
    refresh();
    m_tabs->setCurrentWidget(m_streams);
    m_streams->selectRow(static_cast<int>(streams.size()) - 1);
}

void MainWindow::removeStream() {
    const int row = m_streams->currentRow();
    QList<QTsnStream> streams = m_config.streams();
    if (row < 0 || row >= streams.size())
        return;
    streams.removeAt(row);
    m_config.setStreams(streams);
    m_modified = true;
    updateTitle();
    refresh();
}

bool MainWindow::openFile(const QString &fileName) {
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) {
        statusBar()->showMessage(QStringLiteral("Cannot open %1: %2").arg(fileName, file.errorString()), 6000);
        return false;
    }
    QString error;
    const QTsnConfiguration c = QTsnConfiguration::fromJson(file.readAll(), &error);
    if (!error.isEmpty()) {
        statusBar()->showMessage(QStringLiteral("%1: %2").arg(fileName, error), 6000);
        return false;
    }
    m_fileName = fileName;
    setConfiguration(c);
    m_modified = false;
    updateTitle();
    return true;
}

bool MainWindow::saveFile(const QString &fileName) {
    QSaveFile file(fileName);
    if (!file.open(QIODevice::WriteOnly) || file.write(m_config.toJson()) < 0 || !file.commit()) {
        statusBar()->showMessage(QStringLiteral("Cannot save %1: %2").arg(fileName, file.errorString()), 6000);
        return false;
    }
    m_fileName = fileName;
    m_modified = false;
    updateTitle();
    statusBar()->showMessage(QStringLiteral("Saved %1").arg(fileName), 4000);
    return true;
}

void MainWindow::newFile() {
    if (!maybeSave())
        return;
    m_fileName.clear();
    setConfiguration(exampleConfiguration());
    m_modified = false;
    updateTitle();
}

void MainWindow::open() {
    if (!maybeSave())
        return;
    const QString name = QFileDialog::getOpenFileName(this, QStringLiteral("Open TSN Configuration"), QString(),
                                                      QStringLiteral("TSN configurations (*.json);;All files (*)"));
    if (!name.isEmpty())
        openFile(name);
}

bool MainWindow::save() { return m_fileName.isEmpty() ? saveAs() : saveFile(m_fileName); }

bool MainWindow::saveAs() {
    const QString name = QFileDialog::getSaveFileName(this, QStringLiteral("Save TSN Configuration"),
                                                      m_fileName.isEmpty() ? QStringLiteral("tsn.json") : m_fileName,
                                                      QStringLiteral("TSN configurations (*.json)"));
    return !name.isEmpty() && saveFile(name);
}

void MainWindow::exportCpp() {
    const QString base = m_fileName.isEmpty() ? QStringLiteral("tsn-%1").arg(m_config.interfaceName())
                                              : QFileInfo(m_fileName).completeBaseName();
    const QString name = QFileDialog::getSaveFileName(this, QStringLiteral("Export C++ Header"),
                                                      base + QStringLiteral(".h"), QStringLiteral("C++ headers (*.h)"));
    if (name.isEmpty())
        return;
    QSaveFile file(name);
    if (file.open(QIODevice::WriteOnly) && file.write(cppText().toUtf8()) >= 0 && file.commit())
        statusBar()->showMessage(QStringLiteral("Exported %1").arg(name), 4000);
    else
        statusBar()->showMessage(QStringLiteral("Cannot write %1: %2").arg(name, file.errorString()), 6000);
}

void MainWindow::exportCommands() {
    const QString name = QFileDialog::getSaveFileName(this, QStringLiteral("Export tc Commands"),
                                                      QStringLiteral("tsn-%1.sh").arg(m_config.interfaceName()),
                                                      QStringLiteral("Shell scripts (*.sh)"));
    if (name.isEmpty())
        return;
    QSaveFile file(name);
    if (file.open(QIODevice::WriteOnly) && file.write(trafficControlText().toUtf8()) >= 0 && file.commit())
        statusBar()->showMessage(QStringLiteral("Exported %1").arg(name), 4000);
    else
        statusBar()->showMessage(QStringLiteral("Cannot write %1: %2").arg(name, file.errorString()), 6000);
}

bool MainWindow::maybeSave() {
    if (!m_modified)
        return true;
    const QMessageBox::StandardButton answer =
        QMessageBox::warning(this, QStringLiteral("nttsnplanner"), QStringLiteral("Save the changes to the plan?"),
                             QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (answer == QMessageBox::Save)
        return save();
    return answer == QMessageBox::Discard;
}

void MainWindow::closeEvent(QCloseEvent *event) {
    if (maybeSave())
        event->accept();
    else
        event->ignore();
}

void MainWindow::updateTitle() {
    const QString name = m_fileName.isEmpty() ? QStringLiteral("untitled.json") : QFileInfo(m_fileName).fileName();
    setWindowTitle(QStringLiteral("%1%2 — TSN Planner").arg(name, m_modified ? QStringLiteral("*") : QString()));
}

} // namespace NtTsnPlannerApp
