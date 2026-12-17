// MIT License - see LICENSE
//
// The main window of nttsnplanner: the schedule at the top, and below it the gate control list, the streams, the
// interface's settings and the tc commands, with the problems that QTsnConfiguration::validate() and the planner find
// beside them. It opens and saves the JSON that QTsnConfiguration::fromJson() reads.
#pragma once

#include <QtTsn/qtsnconfiguration.h>
#include <QtWidgets/qmainwindow.h>

class QCheckBox;
class QComboBox;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QSpinBox;
class QTabWidget;
class QTableWidget;
class QTableWidgetItem;

namespace NtTsnPlannerApp {

class DiagnosticsPanel;
class GuideWindow;
class ScheduleView;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

    // A configuration to start from: three traffic classes, a control loop and a camera, a schedule sized for them.
    static QTsnConfiguration exampleConfiguration();

    bool openFile(const QString &fileName);
    bool saveFile(const QString &fileName);
    QString fileName() const { return m_fileName; }

    QTsnConfiguration configuration() const { return m_config; }
    void setConfiguration(const QTsnConfiguration &configuration);
    qint64 linkSpeed() const { return m_linkSpeed; }
    void setLinkSpeed(qint64 megabitsPerSecond);

    // Replaces the schedule with one sized from the streams (Schedule > Size from Streams). Returns false, and shows
    // why in the status bar, if the streams do not fit in the cycle.
    bool sizeFromStreams();

    QStringList problems() const;
    QString trafficControlText() const;
    // The plan as a C++ header that builds it with QTsnConfiguration's setters, for a device that does not read JSON;
    // the C++ tab shows it and File > Export C++ Header saves it.
    QString cppText() const;
    QPlainTextEdit *cppView() const { return m_cpp; }
    ScheduleView *scheduleView() const { return m_view; }
    QTableWidget *entriesTable() const { return m_entries; }
    QTableWidget *streamsTable() const { return m_streams; }
    // The priority map as a grid on the Interface tab: a row for each class, a column for each priority, a dot where
    // the priority goes; a click in another row moves the priority to that class.
    QTableWidget *priorityMapGrid() const { return m_mapGrid; }
    // The queues as a grid on the Interface tab: a row for each class, with a box for how many transmit queues it has
    // and a column for each queue of the card, marked in the colour of the class that owns it. The classes' queues
    // follow on from each other, as taprio and mqprio need.
    QTableWidget *queueGrid() const { return m_queueGrid; }
    // Sets how many queues of class `trafficClass` has, and packs the classes' queues one after another.
    void setQueueCount(int trafficClass, int count);
    // How many transmit queues the card has (ethtool -l); more in the plan is a problem. Not saved, like the link speed.
    int cardQueues() const { return m_cardQueueCount; }
    void setCardQueues(int count);
    QTabWidget *tabs() const { return m_tabs; }
    // The Diagnostics tab: checks the plan against this computer or a device running QTsnDiagnosticsServer.
    DiagnosticsPanel *diagnosticsPanel() const { return m_diagnostics; }
    // Frame preemption on the Interface tab: the switch, a box for each class that makes it preemptible, verification
    // and the smallest fragment.
    QCheckBox *preemptionCheck() const { return m_preemption; }
    QList<QCheckBox *> preemptibleChecks() const { return m_preemptibleChecks; }
    QCheckBox *preemptionVerifyCheck() const { return m_preemptVerify; }
    QComboBox *fragmentSizeBox() const { return m_fragmentSize; }

    // Opens the TSN guide (Help > TSN Guide, F1) at `chapter` ("gates.html"), or, if empty, at the chapter about the
    // tab that is showing. Returns the guide's window, which stays open beside the planner.
    GuideWindow *showGuide(const QString &chapter = QString());
    // The chapter about the tab that is showing.
    QString chapterForCurrentTab() const;

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void buildMenus();
    QWidget *buildSettings();
    void refresh();
    void refreshDerived();
    void edited();
    bool maybeSave();
    void updateTitle();

    void entryChanged(QTableWidgetItem *item);
    void streamChanged(QTableWidgetItem *item);
    void settingsChanged();
    void refreshMapGrid();
    void refreshQueueGrid();
    void refreshPreemption();
    void mapCellClicked(int row, int column);
    void addEntry();
    void removeEntry();
    void addStream();
    void removeStream();
    void newFile();
    void open();
    bool save();
    bool saveAs();
    void exportCommands();
    void exportCpp();

    QTsnConfiguration m_config;
    QString m_fileName;
    qint64 m_linkSpeed = 1000;
    bool m_modified = false;
    bool m_updating = false;

    ScheduleView *m_view = nullptr;
    QTabWidget *m_tabs = nullptr;
    QTableWidget *m_entries = nullptr;
    QTableWidget *m_streams = nullptr;
    QListWidget *m_problems = nullptr;
    QPlainTextEdit *m_commands = nullptr;
    QPlainTextEdit *m_cpp = nullptr;
    DiagnosticsPanel *m_diagnostics = nullptr;
    QLineEdit *m_interface = nullptr;
    QSpinBox *m_classes = nullptr;
    QLineEdit *m_priorityMap = nullptr;
    QTableWidget *m_mapGrid = nullptr;
    QLineEdit *m_queues = nullptr;
    QTableWidget *m_queueGrid = nullptr;
    QSpinBox *m_cardQueues = nullptr;
    int m_cardQueueCount = 4;
    QComboBox *m_offload = nullptr;
    QCheckBox *m_preemption = nullptr;
    QList<QCheckBox *> m_preemptibleChecks;
    QHBoxLayout *m_preemptibleRow = nullptr;
    QCheckBox *m_preemptVerify = nullptr;
    QComboBox *m_fragmentSize = nullptr;
    QLabel *m_preemptionNote = nullptr;
    QSpinBox *m_txTimeDelay = nullptr;
    QSpinBox *m_cycleTime = nullptr;
    QLineEdit *m_baseTime = nullptr;
    QSpinBox *m_linkSpeedBox = nullptr;
    QLabel *m_summary = nullptr;
    GuideWindow *m_guide = nullptr;
};

} // namespace NtTsnPlannerApp
