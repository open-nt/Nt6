// MIT License - see LICENSE
//
// The main window of nttsnplanner: the schedule at the top, and below it the gate control list, the streams, the
// interface's settings and the tc commands, with the problems that QTsnConfiguration::validate() and the planner find
// beside them. It opens and saves the JSON that QTsnConfiguration::fromJson() reads.
#pragma once

#include <QtTsn/qtsnconfiguration.h>
#include <QtWidgets/qmainwindow.h>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QSpinBox;
class QTabWidget;
class QTableWidget;
class QTableWidgetItem;

namespace NtTsnPlannerApp {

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
    ScheduleView *scheduleView() const { return m_view; }
    QTableWidget *entriesTable() const { return m_entries; }
    QTableWidget *streamsTable() const { return m_streams; }
    QTabWidget *tabs() const { return m_tabs; }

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
    void addEntry();
    void removeEntry();
    void addStream();
    void removeStream();
    void newFile();
    void open();
    bool save();
    bool saveAs();
    void exportCommands();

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
    QLineEdit *m_interface = nullptr;
    QSpinBox *m_classes = nullptr;
    QLineEdit *m_priorityMap = nullptr;
    QLineEdit *m_queues = nullptr;
    QComboBox *m_offload = nullptr;
    QSpinBox *m_txTimeDelay = nullptr;
    QSpinBox *m_cycleTime = nullptr;
    QLineEdit *m_baseTime = nullptr;
    QSpinBox *m_linkSpeedBox = nullptr;
    QLabel *m_summary = nullptr;
};

} // namespace NtTsnPlannerApp
