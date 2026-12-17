// MIT License - see LICENSE
#include "diagnosticspanel.h"

#include "planner.h"

#include <QtCore/qdatetime.h>
#include <QtCore/qjsonarray.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qsavefile.h>
#include <QtCore/qsettings.h>
#include <QtCore/qthread.h>
#include <QtGui/qpainter.h>
#include <QtNetwork/qhostaddress.h>
#include <QtTsn/qtsndiagnosticsclient.h>
#include <QtTsn/qtsninterface.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qcombobox.h>
#include <QtWidgets/qfiledialog.h>
#include <QtWidgets/qformlayout.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qlineedit.h>
#include <QtWidgets/qlistwidget.h>
#include <QtWidgets/qmessagebox.h>
#include <QtWidgets/qplaintextedit.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qspinbox.h>
#include <QtWidgets/qsplitter.h>

#include <cmath>
#include <memory>

namespace NtTsnPlannerApp {

// The wake-up latencies of a cycle test as bars, one for each bucket of QTsnDiagnostics::histogramLimits(), on a
// logarithmic scale so that a few late cycles still show beside thousands on time.
class LatencyHistogram : public QWidget {
public:
    explicit LatencyHistogram(QWidget *parent = nullptr) : QWidget(parent) { setMinimumHeight(140); }

    void setReport(const QTsnDiagnostics::CycleReport &report, bool valid) {
        m_report = report;
        m_valid = valid;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        const QRect area = rect().adjusted(4, 4, -4, -4);
        p.setPen(palette().color(QPalette::WindowText));
        if (!m_valid || m_report.histogram.isEmpty()) {
            p.drawText(area, Qt::AlignCenter, QStringLiteral("Run a cycle test to see when the thread woke."));
            return;
        }
        const QList<qint64> limits = QTsnDiagnostics::histogramLimits();
        const int buckets = static_cast<int>(m_report.histogram.size());
        const int labelHeight = fontMetrics().height();
        // The counts above the bars, the bands in microseconds under them, and what the numbers are under those.
        const int top = area.top() + labelHeight;
        const int bottom = area.bottom() - 2 * labelHeight;
        const int width = area.width() / qMax(1, buckets);
        int highest = 1;
        for (int n : m_report.histogram)
            highest = qMax(highest, n);
        const double scale = std::log10(static_cast<double>(highest) + 1.0);
        // The bands' labels in a smaller font if the widest does not fit under its bar.
        QFont labelFont = font();
        const QString widest = QStringLiteral(">%1").arg(limits.last() / 1000);
        if (QFontMetrics(labelFont).horizontalAdvance(widest) > width - 2 && labelFont.pointSizeF() > 0)
            labelFont.setPointSizeF(labelFont.pointSizeF() * 0.8);
        for (int i = 0; i < buckets; ++i) {
            const int n = m_report.histogram[i];
            const QRect slot(area.left() + i * width, top, width, bottom - top);
            const int h = n > 0 ? qMax(2, static_cast<int>(std::log10(static_cast<double>(n) + 1.0) / scale *
                                                           static_cast<double>(slot.height())))
                                : 0;
            // A band is late if it reaches past the threshold.
            const bool late = i >= limits.size() || limits[i] > m_report.lateThreshold;
            p.fillRect(QRect(slot.left() + 2, slot.bottom() - h, slot.width() - 4, h),
                       late ? QColor(0xd9, 0x53, 0x4f) : palette().color(QPalette::Highlight));
            if (n > 0)
                p.drawText(QRect(slot.left() - width / 2, slot.bottom() - h - labelHeight, 2 * width, labelHeight),
                           Qt::AlignCenter, QString::number(n));
            const QString label =
                i < limits.size() ? QString::number(limits[i] / 1000) : QStringLiteral(">%1").arg(limits.last() / 1000);
            p.setFont(labelFont);
            p.drawText(QRect(slot.left(), bottom, slot.width(), labelHeight), Qt::AlignCenter, label);
            p.setFont(font());
        }
        p.drawText(QRect(area.left(), bottom + labelHeight, area.width(), labelHeight), Qt::AlignCenter,
                   QStringLiteral("wake-ups late by up to … µs"));
    }

private:
    QTsnDiagnostics::CycleReport m_report;
    bool m_valid = false;
};

namespace {

QString capabilityText(QTsnInterface::Capabilities caps) {
    QStringList names;
    const std::pair<QTsnInterface::Capability, const char *> all[] = {
        {QTsnInterface::SoftwareTimestamps, "software timestamps"},
        {QTsnInterface::HardwareTransmitTimestamps, "hardware transmit timestamps"},
        {QTsnInterface::HardwareReceiveTimestamps, "hardware receive timestamps"},
        {QTsnInterface::HardwareClock, "PTP clock"},
        {QTsnInterface::MultipleQueues, "several queues"},
        {QTsnInterface::HardwareScheduling, "802.1Qbv offload"},
        {QTsnInterface::HardwareCreditShaping, "802.1Qav offload"},
        {QTsnInterface::HardwareLaunchTime, "launch-time offload"},
        {QTsnInterface::FramePreemption, "frame preemption"}};
    for (const auto &[flag, name] : all) {
        if (caps & flag)
            names << QString::fromLatin1(name);
    }
    return names.isEmpty() ? QStringLiteral("none") : names.join(QStringLiteral(", "));
}

const char *portStateText(QTsnTimeSync::PortState state) {
    static const char *const names[] = {"unknown",    "initializing", "faulty",  "disabled",     "listening",
                                        "pre-master", "master",       "passive", "uncalibrated", "slave"};
    const int i = static_cast<int>(state);
    return i >= 0 && i < 10 ? names[i] : "unknown";
}

} // namespace

DiagnosticsPanel::DiagnosticsPanel(QWidget *parent) : QWidget(parent) {
    m_target = new QComboBox;
    m_target->addItems({QStringLiteral("This computer"), QStringLiteral("Device")});
    m_address = new QLineEdit;
    m_address->setPlaceholderText(QStringLiteral("address of a device running QTsnDiagnosticsServer"));
    m_port = new QSpinBox;
    m_port->setRange(1, 65535);
    m_port->setValue(QTsnDiagnosticsServer::DefaultPort);
    m_interface = new QComboBox;
    m_interface->setEditable(true);
    m_interface->setInsertPolicy(QComboBox::NoInsert);
    m_interface->lineEdit()->setPlaceholderText(QStringLiteral("the plan's interface"));
    m_cycles = new QSpinBox;
    m_cycles->setRange(10, 100000);
    m_cycles->setSingleStep(1000);
    m_cycles->setValue(5000);
    m_listenPort = new QSpinBox;
    m_listenPort->setRange(1024, 65535);
    m_listenPort->setValue(QTsnDiagnosticsServer::DefaultPort + 1);

    auto *where = new QHBoxLayout;
    where->addWidget(m_target);
    where->addWidget(m_address, 1);
    where->addWidget(new QLabel(QStringLiteral("port")));
    where->addWidget(m_port);
    auto *form = new QFormLayout;
    form->addRow(QStringLiteral("Target"), where);
    form->addRow(QStringLiteral("Interface"), m_interface);
    auto *test = new QHBoxLayout;
    test->addWidget(m_cycles);
    test->addWidget(new QLabel(QStringLiteral("cycles of the plan's cycle time; talker datagrams to port")));
    test->addWidget(m_listenPort);
    test->addStretch(1);
    form->addRow(QStringLiteral("Tests"), test);

    m_inspect = new QPushButton(QStringLiteral("Inspect"));
    m_inspect->setToolTip(QStringLiteral("The interface, its clock and offloads, and gPTP"));
    m_cycleTest = new QPushButton(QStringLiteral("Cycle Test"));
    m_cycleTest->setToolTip(QStringLiteral("How late a thread on the interface's clock wakes for each cycle"));
    m_talkerTest = new QPushButton(QStringLiteral("Talker Test"));
    m_talkerTest->setToolTip(QStringLiteral("The device sends a datagram each cycle to this computer, which "
                                            "measures how evenly they arrive"));
    m_save = new QPushButton(QStringLiteral("Save Report…"));
    m_status = new QLabel;
    m_status->setWordWrap(true);
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(m_inspect);
    buttons->addWidget(m_cycleTest);
    buttons->addWidget(m_talkerTest);
    buttons->addWidget(m_save);
    buttons->addWidget(m_status, 1);

    m_findings = new QListWidget;
    m_findings->setWordWrap(true);
    m_histogram = new LatencyHistogram;
    m_histogram->setObjectName(QStringLiteral("latencyHistogram"));
    m_details = new QPlainTextEdit;
    m_details->setReadOnly(true);
    m_details->setLineWrapMode(QPlainTextEdit::WidgetWidth);

    auto *right = new QSplitter(Qt::Vertical);
    right->addWidget(m_histogram);
    right->addWidget(m_details);
    auto *split = new QSplitter(Qt::Horizontal);
    split->addWidget(m_findings);
    split->addWidget(right);
    split->setStretchFactor(0, 1);
    split->setStretchFactor(1, 1);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addLayout(buttons);
    layout->addWidget(split, 1);

    connect(m_target, &QComboBox::currentIndexChanged, this, [this](int) {
        fillInterfaces();
        updateControls();
    });
    connect(m_inspect, &QPushButton::clicked, this, [this] { start(Inspect); });
    connect(m_cycleTest, &QPushButton::clicked, this, [this] { start(CycleTest); });
    connect(m_talkerTest, &QPushButton::clicked, this, [this] { start(TalkerTest); });
    connect(m_save, &QPushButton::clicked, this, &DiagnosticsPanel::saveReportAs);
    loadSettings();
    fillInterfaces();
    updateControls();
    refresh();
    // Saved as they change, so that nothing is lost however the program ends.
    const auto save = [this] { saveSettings(); };
    connect(m_target, &QComboBox::currentIndexChanged, this, save);
    connect(m_address, &QLineEdit::textChanged, this, save);
    connect(m_port, &QSpinBox::valueChanged, this, save);
    connect(m_interface, &QComboBox::currentTextChanged, this, save);
    connect(m_cycles, &QSpinBox::valueChanged, this, save);
    connect(m_listenPort, &QSpinBox::valueChanged, this, save);
}

void DiagnosticsPanel::loadSettings() {
    QSettings settings;
    settings.beginGroup(QStringLiteral("diagnostics"));
    m_target->setCurrentIndex(settings.value(QStringLiteral("target")).toString() == QLatin1String("device") ? 1 : 0);
    m_address->setText(settings.value(QStringLiteral("address")).toString());
    m_port->setValue(settings.value(QStringLiteral("port"), int(QTsnDiagnosticsServer::DefaultPort)).toInt());
    m_interface->setEditText(settings.value(QStringLiteral("interface")).toString());
    m_cycles->setValue(settings.value(QStringLiteral("cycles"), 5000).toInt());
    m_listenPort->setValue(
        settings.value(QStringLiteral("listenPort"), int(QTsnDiagnosticsServer::DefaultPort) + 1).toInt());
    m_deviceInterfaces = settings.value(QStringLiteral("deviceInterfaces")).toStringList();
}

void DiagnosticsPanel::saveSettings() const {
    QSettings settings;
    settings.beginGroup(QStringLiteral("diagnostics"));
    settings.setValue(QStringLiteral("target"),
                      target() == Device ? QStringLiteral("device") : QStringLiteral("computer"));
    settings.setValue(QStringLiteral("address"), m_address->text().trimmed());
    settings.setValue(QStringLiteral("port"), m_port->value());
    settings.setValue(QStringLiteral("interface"), m_interface->currentText().trimmed());
    settings.setValue(QStringLiteral("cycles"), m_cycles->value());
    settings.setValue(QStringLiteral("listenPort"), m_listenPort->value());
    settings.setValue(QStringLiteral("deviceInterfaces"), m_deviceInterfaces);
}

void DiagnosticsPanel::fillInterfaces() {
    // Keeps the name chosen if the target has an interface of that name; otherwise the field goes back to empty,
    // the plan's interface here or the server's own on a device, rather than ask the device for one of ours.
    const QStringList names = target() == Device ? m_deviceInterfaces : QTsnInterface::interfaceNames();
    QString text = m_interface->currentText();
    if (!names.contains(text))
        text.clear();
    m_interface->blockSignals(true);
    m_interface->clear();
    m_interface->addItems(names);
    m_interface->setEditText(text);
    m_interface->blockSignals(false);
}

DiagnosticsPanel::~DiagnosticsPanel() {
    if (m_thread) {
        m_thread->wait();
        delete m_thread;
    }
}

void DiagnosticsPanel::setPlan(const QTsnConfiguration &plan) {
    m_plan = plan;
    refresh();
}

void DiagnosticsPanel::setTarget(Target target) { m_target->setCurrentIndex(target == Device ? 1 : 0); }

DiagnosticsPanel::Target DiagnosticsPanel::target() const {
    return m_target->currentIndex() == 1 ? Device : ThisComputer;
}

void DiagnosticsPanel::setDevice(const QString &address, quint16 port) {
    m_address->setText(address);
    m_port->setValue(port);
}

void DiagnosticsPanel::setCycles(int cycles) { m_cycles->setValue(cycles); }

void DiagnosticsPanel::setInterfaceName(const QString &name) { m_interface->setEditText(name); }

void DiagnosticsPanel::setListenPort(quint16 port) { m_listenPort->setValue(port); }

QString DiagnosticsPanel::interfaceName() const {
    const QString chosen = m_interface->currentText().trimmed();
    return chosen.isEmpty() ? m_plan.interfaceName() : chosen;
}

qint64 DiagnosticsPanel::cycleTime() const {
    const qint64 cycle = m_plan.schedule().effectiveCycleTime();
    return cycle > 0 ? cycle : 1000000;
}

int DiagnosticsPanel::talkerPriority() const {
    const QList<QTsnStream> streams = m_plan.streams();
    return streams.isEmpty() ? -1 : streams.first().priority();
}

void DiagnosticsPanel::updateControls() {
    const bool device = target() == Device;
    const bool idle = m_thread == nullptr;
    m_address->setEnabled(device && idle);
    m_port->setEnabled(device && idle);
    m_listenPort->setEnabled(device && idle);
    m_inspect->setEnabled(idle);
    m_cycleTest->setEnabled(idle);
    m_talkerTest->setEnabled(idle && device);
    m_save->setEnabled(idle);
}

bool DiagnosticsPanel::start(Action action) {
    if (m_thread)
        return false;
    const bool device = target() == Device;
    if (action == TalkerTest && !device)
        return false;
    const QHostAddress address(m_address->text().trimmed());
    if (device && address.isNull()) {
        m_status->setText(QStringLiteral("Enter the device's address."));
        return false;
    }
    const auto port = static_cast<quint16>(m_port->value());
    const auto listenPort = static_cast<quint16>(m_listenPort->value());
    // On a device an empty field means the interface its server was given, which may be named otherwise than the
    // plan's; checkPlan() says so if it is.
    const QString iface = device && m_interface->currentText().trimmed().isEmpty() ? QString() : interfaceName();
    const qint64 cycle = cycleTime();
    const int cycles = m_cycles->value();
    const int priority = talkerPriority();

    auto out = std::make_shared<Results>();
    m_thread = QThread::create([=] {
        QTsnDiagnosticsClient client;
        client.setServer(address, port);
        switch (action) {
        case Inspect:
            if (device) {
                QJsonObject info;
                if (!client.hello(&info)) {
                    out->error = client.errorString();
                    return;
                }
                out->deviceInterfaces = info.value(QStringLiteral("interfaces")).toVariant().toStringList();
                out->deviceInfo = QStringLiteral("%1, Nt %2, interfaces %3")
                                      .arg(info.value(QStringLiteral("platform")).toString(),
                                           info.value(QStringLiteral("version")).toString(),
                                           info.value(QStringLiteral("interfaces"))
                                               .toVariant()
                                               .toStringList()
                                               .join(QStringLiteral(", ")));
                out->haveInterface = client.inspectInterface(iface, &out->interfaceReport);
                out->haveTimeSync = client.inspectTimeSync(&out->timeSync);
                if (!out->haveInterface || !out->haveTimeSync)
                    out->error = client.errorString();
            } else {
                out->interfaceReport = QTsnDiagnostics::inspectInterface(iface);
                out->haveInterface = true;
                out->timeSync = QTsnDiagnostics::inspectTimeSync();
                out->haveTimeSync = true;
            }
            break;
        case CycleTest:
            if (device) {
                out->haveCycle = client.runCycleTest(cycle, cycles, &out->cycle);
                if (!out->haveCycle)
                    out->error = client.errorString();
            } else {
                QTsnClock clock = QTsnInterface(iface).clock();
                if (!clock.isValid())
                    clock = QTsnClock::systemClock();
                out->cycle = QTsnDiagnostics::runCycleTest(clock, cycle, cycles);
                out->haveCycle = true;
            }
            break;
        case TalkerTest:
            out->haveCycle = client.runTalkerTest(cycle, cycles, listenPort, &out->cycle, &out->arrivals, priority);
            out->haveArrivals = out->haveCycle;
            if (!out->haveCycle)
                out->error = client.errorString();
            break;
        }
    });
    connect(m_thread, &QThread::finished, this, [this, out, action] {
        m_thread->deleteLater();
        m_thread = nullptr;
        if (out->haveInterface) {
            m_results.haveInterface = true;
            m_results.interfaceReport = out->interfaceReport;
        }
        if (out->haveTimeSync) {
            m_results.haveTimeSync = true;
            m_results.timeSync = out->timeSync;
        }
        if (!out->deviceInfo.isEmpty() || action == Inspect)
            m_results.deviceInfo = out->deviceInfo;
        if (!out->deviceInterfaces.isEmpty()) {
            m_results.deviceInterfaces = out->deviceInterfaces;
            m_deviceInterfaces = out->deviceInterfaces;
            fillInterfaces();
            saveSettings();
        }
        if (out->haveCycle) {
            m_results.haveCycle = true;
            m_results.cycle = out->cycle;
            m_results.haveArrivals = out->haveArrivals;
            m_results.arrivals = out->arrivals;
        }
        m_results.error = out->error;
        m_status->setText(out->error.isEmpty() ? QStringLiteral("Done.") : out->error);
        updateControls();
        refresh();
        Q_EMIT finished();
    });
    m_status->setText(action == Inspect
                          ? QStringLiteral("Inspecting…")
                          : QStringLiteral("Running %1 cycles of %2…").arg(cycles).arg(formatDuration(cycle)));
    m_thread->start();
    updateControls();
    return true;
}

void DiagnosticsPanel::setResults(const Results &results) {
    m_results = results;
    refresh();
}

QList<QTsnDiagnostics::Finding> DiagnosticsPanel::findings() const {
    if (!m_results.haveInterface)
        return {};
    return QTsnDiagnostics::checkPlan(m_plan, m_results.interfaceReport,
                                      m_results.haveTimeSync ? m_results.timeSync : QTsnDiagnostics::TimeSyncReport(),
                                      m_results.haveCycle ? m_results.cycle : QTsnDiagnostics::CycleReport());
}

void DiagnosticsPanel::refresh() {
    m_findings->clear();
    const QList<QTsnDiagnostics::Finding> list = findings();
    if (list.isEmpty()) {
        m_findings->addItem(QStringLiteral("Inspect this computer or a device to check the plan against it."));
    } else {
        // Problems first, then warnings, then information.
        for (int severity = QTsnDiagnostics::Problem; severity >= QTsnDiagnostics::Information; --severity) {
            for (const QTsnDiagnostics::Finding &f : list) {
                if (f.severity != severity)
                    continue;
                const QString mark = f.severity == QTsnDiagnostics::Problem   ? QStringLiteral("✖ ")
                                     : f.severity == QTsnDiagnostics::Warning ? QStringLiteral("⚠ ")
                                                                              : QStringLiteral("• ");
                auto *item = new QListWidgetItem(mark + f.text);
                if (f.severity == QTsnDiagnostics::Problem)
                    item->setForeground(QColor(0xd9, 0x53, 0x4f));
                else if (f.severity == QTsnDiagnostics::Warning)
                    item->setForeground(QColor(0xc0, 0x80, 0x00));
                m_findings->addItem(item);
            }
        }
    }
    m_histogram->setReport(m_results.cycle, m_results.haveCycle);
    m_details->setPlainText(detailsText());
}

QString DiagnosticsPanel::detailsText() const {
    QStringList out;
    if (!m_results.deviceInfo.isEmpty())
        out << QStringLiteral("Device: %1").arg(m_results.deviceInfo);
    if (m_results.haveInterface) {
        const QTsnDiagnostics::InterfaceReport &r = m_results.interfaceReport;
        out << QStringLiteral("Interface %1 on %2: %3")
                   .arg(r.interfaceName, r.platform, r.exists ? QStringLiteral("present") : QStringLiteral("missing"));
        if (r.exists) {
            out << QStringLiteral("  Offers: %1").arg(capabilityText(r.capabilities));
            out << QStringLiteral("  Transmit queues: %1").arg(r.transmitQueues);
            out << QStringLiteral("  Clock: %1%2")
                       .arg(r.clockDevice.isEmpty() ? QStringLiteral("none") : r.clockDevice,
                            r.hardwareClock ? QStringLiteral(" (PTP hardware clock)") : QString());
            if (r.clockRateMeasured)
                out << QStringLiteral("  Rate against the system clock: %1 ppm").arg(r.clockRate, 0, 'f', 2);
        }
        if (!r.error.isEmpty())
            out << QStringLiteral("  %1").arg(r.error);
    }
    if (m_results.haveTimeSync) {
        const QTsnDiagnostics::TimeSyncReport &t = m_results.timeSync;
        if (!t.available) {
            out << QStringLiteral("gPTP: %1").arg(t.error.isEmpty() ? QStringLiteral("no answer") : t.error);
        } else {
            const QTsnTimeSync::Status &s = t.status;
            out << QStringLiteral("gPTP: port %1, grandmaster %2%3")
                       .arg(QString::fromLatin1(portStateText(s.portState)),
                            QTsnTimeSync::clockIdentityText(s.grandmasterIdentity),
                            s.grandmasterPresent ? QString() : QStringLiteral(" (none present)"));
            out << QStringLiteral("  Offset %1, peer delay %2, rate ratio %3")
                       .arg(formatDuration(s.offsetFromMaster), formatDuration(s.peerMeanPathDelay))
                       .arg(s.rateRatio, 0, 'f', 9);
        }
    }
    if (m_results.haveCycle) {
        const QTsnDiagnostics::CycleReport &c = m_results.cycle;
        out << QStringLiteral("Cycle test: %1 cycles of %2, %3 missed")
                   .arg(c.cycles)
                   .arg(formatDuration(c.cycleTime))
                   .arg(c.missedCycles);
        out << QStringLiteral("  Wake-up latency: median %1, 99% %2, 99.9% %3, worst %4")
                   .arg(formatDuration(c.medianLatency), formatDuration(c.latency99), formatDuration(c.latency999),
                        formatDuration(c.maxLatency));
        out << QStringLiteral("  Late (over %1): %2 cycles in %3 bursts%4")
                   .arg(formatDuration(c.lateThreshold))
                   .arg(c.lateCycles)
                   .arg(c.lateBursts)
                   .arg(c.lateBursts >= 2 ? QStringLiteral(", about %1 cycles apart").arg(c.lateBurstSpacing)
                                          : QString());
        if (c.datagramsSent > 0 || c.sendErrors > 0)
            out << QStringLiteral("  Talker: %1 datagrams sent, %2 failed").arg(c.datagramsSent).arg(c.sendErrors);
    }
    if (m_results.haveArrivals) {
        const QTsnDiagnostics::ArrivalReport &a = m_results.arrivals;
        out << QStringLiteral("Arrivals here: %1 received, %2 lost, %3 out of order")
                   .arg(a.received)
                   .arg(a.lost)
                   .arg(a.outOfOrder);
        out << QStringLiteral("  Spacing: mean %1 (expected %2), deviation %3, shortest %4, 99.9% %5, longest %6")
                   .arg(formatDuration(a.meanSpacing), formatDuration(a.expectedSpacing),
                        formatDuration(a.spacingDeviation), formatDuration(a.minSpacing), formatDuration(a.spacing999),
                        formatDuration(a.maxSpacing));
        out << QStringLiteral("  By this computer's %1 receive timestamps; without gPTP between the two clocks only "
                              "the spacing can be measured.")
                   .arg(a.hardwareTimestamps ? QStringLiteral("hardware") : QStringLiteral("software"));
    }
    return out.join(QLatin1Char('\n'));
}

QJsonObject DiagnosticsPanel::reportJson() const {
    QJsonObject o;
    o[QStringLiteral("created")] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    o[QStringLiteral("plan")] = QJsonDocument::fromJson(m_plan.toJson()).object();
    if (!m_results.deviceInfo.isEmpty())
        o[QStringLiteral("device")] = m_results.deviceInfo;
    if (m_results.haveInterface)
        o[QStringLiteral("interface")] = QTsnDiagnostics::toJson(m_results.interfaceReport);
    if (m_results.haveTimeSync)
        o[QStringLiteral("timeSync")] = QTsnDiagnostics::toJson(m_results.timeSync);
    if (m_results.haveCycle)
        o[QStringLiteral("cycle")] = QTsnDiagnostics::toJson(m_results.cycle);
    if (m_results.haveArrivals)
        o[QStringLiteral("arrivals")] = QTsnDiagnostics::toJson(m_results.arrivals);
    QJsonArray list;
    for (const QTsnDiagnostics::Finding &f : findings())
        list.append(QTsnDiagnostics::toJson(f));
    o[QStringLiteral("findings")] = list;
    return o;
}

bool DiagnosticsPanel::saveReport(const QString &fileName, QString *error) const {
    QSaveFile file(fileName);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    file.write(QJsonDocument(reportJson()).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}

void DiagnosticsPanel::saveReportAs() {
    const QString name =
        QFileDialog::getSaveFileName(this, QStringLiteral("Save Diagnostics Report"),
                                     QStringLiteral("tsn-diagnostics.json"), QStringLiteral("JSON (*.json)"));
    if (name.isEmpty())
        return;
    QString error;
    if (!saveReport(name, &error))
        QMessageBox::warning(this, QStringLiteral("Save Diagnostics Report"), error);
}

} // namespace NtTsnPlannerApp
