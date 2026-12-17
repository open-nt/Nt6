// MIT License - see LICENSE
//
// The Diagnostics tab of nttsnplanner: inspects this computer's interface, or a device's through its
// QTsnDiagnosticsServer, runs cycle and talker tests, and checks the plan against what it found.
#pragma once

#include <QtCore/qjsonobject.h>
#include <QtTsn/qtsnconfiguration.h>
#include <QtTsn/qtsndiagnostics.h>
#include <QtWidgets/qwidget.h>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QThread;

namespace NtTsnPlannerApp {

class LatencyHistogram;

class DiagnosticsPanel : public QWidget {
    Q_OBJECT
public:
    enum Target { ThisComputer, Device };
    enum Action { Inspect, CycleTest, TalkerTest };

    // What the panel has found out; each part only once it was measured.
    struct Results {
        bool haveInterface = false;
        QTsnDiagnostics::InterfaceReport interfaceReport;
        bool haveTimeSync = false;
        QTsnDiagnostics::TimeSyncReport timeSync;
        bool haveCycle = false;
        QTsnDiagnostics::CycleReport cycle;
        bool haveArrivals = false;
        QTsnDiagnostics::ArrivalReport arrivals;
        QString deviceInfo;
        QStringList deviceInterfaces;
        QString error;
    };

    explicit DiagnosticsPanel(QWidget *parent = nullptr);
    ~DiagnosticsPanel() override;

    void setPlan(const QTsnConfiguration &plan);
    void setTarget(Target target);
    Target target() const;
    void setDevice(const QString &address, quint16 port);
    void setCycles(int cycles);
    // The interface to inspect; empty means the plan's. The list offers this computer's interfaces, or the device's
    // once Inspect has reached it.
    void setInterfaceName(const QString &name);
    // The port this computer listens on in a talker test.
    void setListenPort(quint16 port);

    // Starts an action on a thread of its own; finished() follows. Returns false if one is running, or the action
    // needs a device and the target is this computer.
    bool start(Action action);
    bool isRunning() const { return m_thread != nullptr; }

    void setResults(const Results &results);
    const Results &results() const { return m_results; }
    QList<QTsnDiagnostics::Finding> findings() const;
    QListWidget *findingsList() const { return m_findings; }
    QComboBox *interfaceBox() const { return m_interface; }
    QString detailsText() const;
    QJsonObject reportJson() const;
    bool saveReport(const QString &fileName, QString *error = nullptr) const;

Q_SIGNALS:
    void finished();

private:
    void refresh();
    void updateControls();
    void saveReportAs();
    QString interfaceName() const;
    qint64 cycleTime() const;
    int talkerPriority() const;
    // The target, the device, the interface and the test sizes, kept with QSettings under "diagnostics" so that
    // they come back after a restart.
    void loadSettings();
    void saveSettings() const;
    // Fills the interface list with this computer's interfaces, or those the device named in its hello.
    void fillInterfaces();

    QTsnConfiguration m_plan;
    Results m_results;
    QThread *m_thread = nullptr;
    QComboBox *m_target = nullptr;
    QLineEdit *m_address = nullptr;
    QSpinBox *m_port = nullptr;
    QComboBox *m_interface = nullptr;
    QStringList m_deviceInterfaces;
    QSpinBox *m_cycles = nullptr;
    QSpinBox *m_listenPort = nullptr;
    QPushButton *m_inspect = nullptr;
    QPushButton *m_cycleTest = nullptr;
    QPushButton *m_talkerTest = nullptr;
    QPushButton *m_save = nullptr;
    QLabel *m_status = nullptr;
    QListWidget *m_findings = nullptr;
    LatencyHistogram *m_histogram = nullptr;
    QPlainTextEdit *m_details = nullptr;
};

} // namespace NtTsnPlannerApp
