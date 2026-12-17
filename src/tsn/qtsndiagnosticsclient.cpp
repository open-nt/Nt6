// MIT License - see LICENSE
//
// QTsnDiagnosticsClient: sends QTsnDiagnosticsServer a request and waits for its reply; for a talker test it also
// listens for the device's datagrams while the device sends them, and measures how evenly they arrive.
#include <QtTsn/qtsndiagnosticsclient.h>

#include <QtCore/qelapsedtimer.h>
#include <QtCore/qjsondocument.h>
#include <QtNetwork/qudpsocket.h>
#include <QtTsn/qtsnudpsocket.h>

#include <algorithm>
#include <cmath>
#include <set>
#include <vector>

/*!
    \class QTsnDiagnosticsClient
    \inmodule QtTsn
    \since 6.3
    \brief The QTsnDiagnosticsClient class runs QTsnDiagnostics on a device through its QTsnDiagnosticsServer.

    The client sends one request at a time and blocks until the reply comes or the timeout passes, so a tool calls
    it from a thread of its own. The TSN Planner's Diagnostics tab is such a tool:

    \code
    QTsnDiagnosticsClient client;
    client.setServer(QHostAddress(QStringLiteral("169.254.69.173")));
    QTsnDiagnostics::InterfaceReport iface;
    QTsnDiagnostics::CycleReport cycle;
    if (client.inspectInterface(QStringLiteral("eth0"), &iface) && client.runCycleTest(1000000, 5000, &cycle))
        findings = QTsnDiagnostics::checkPlan(plan, iface, QTsnDiagnostics::TimeSyncReport(), cycle);
    \endcode

    runTalkerTest() asks the device to send a datagram each cycle to a port of this computer, and receives them
    while the test runs. The arrival report measures the spacing of the datagrams by the kernel's receive
    timestamps; unless gPTP keeps this computer's clock and the device's in step, that is all it can measure.

    \differences
    This class is part of Nt only; Qt has no TSN support.
    \enddifferences

    \sa QTsnDiagnosticsServer, QTsnDiagnostics
*/

namespace {

quint64 getLittle(const char *in, int bytes) {
    quint64 value = 0;
    for (int i = bytes - 1; i >= 0; --i)
        value = (value << 8) | static_cast<unsigned char>(in[i]);
    return value;
}

struct Arrival {
    quint32 sequence;
    qint64 time;
};

// Reads every datagram waiting on the listener.
void drain(QTsnUdpSocket &listener, std::vector<Arrival> *arrivals) {
    char buffer[2048];
    for (;;) {
        qint64 timestamp = -1;
        const qint64 n = listener.readDatagram(buffer, sizeof buffer, nullptr, nullptr, &timestamp);
        if (n <= 0)
            return;
        if (n < QTsnDiagnostics::TalkerHeaderSize)
            continue;
        const auto sequence = static_cast<quint32>(getLittle(buffer, 4));
        if (sequence == QTsnDiagnostics::TalkerStartSequence)
            continue;
        arrivals->push_back(Arrival{sequence, timestamp});
    }
}

QTsnDiagnostics::ArrivalReport analyse(const std::vector<Arrival> &arrivals, qint64 cycleTime) {
    QTsnDiagnostics::ArrivalReport report;
    report.expectedSpacing = cycleTime;
    report.received = static_cast<int>(arrivals.size());
    if (arrivals.empty())
        return report;
    std::set<quint32> seen;
    quint32 lowest = arrivals.front().sequence;
    quint32 highest = lowest;
    std::vector<qint64> spacing;
    for (std::size_t i = 0; i < arrivals.size(); ++i) {
        seen.insert(arrivals[i].sequence);
        lowest = std::min(lowest, arrivals[i].sequence);
        highest = std::max(highest, arrivals[i].sequence);
        if (i == 0)
            continue;
        const Arrival &a = arrivals[i - 1];
        const Arrival &b = arrivals[i];
        if (b.sequence < a.sequence)
            ++report.outOfOrder;
        if (b.sequence == a.sequence + 1 && a.time >= 0 && b.time >= 0)
            spacing.push_back(b.time - a.time);
    }
    report.lost = static_cast<int>(static_cast<qint64>(highest - lowest) + 1 - static_cast<qint64>(seen.size()));
    if (spacing.empty())
        return report;
    double sum = 0;
    for (qint64 s : spacing)
        sum += static_cast<double>(s);
    const double mean = sum / static_cast<double>(spacing.size());
    double squares = 0;
    for (qint64 s : spacing)
        squares += (static_cast<double>(s) - mean) * (static_cast<double>(s) - mean);
    std::sort(spacing.begin(), spacing.end());
    report.meanSpacing = static_cast<qint64>(mean);
    report.minSpacing = spacing.front();
    report.maxSpacing = spacing.back();
    report.spacing999 = spacing[static_cast<std::size_t>(0.999 * static_cast<double>(spacing.size() - 1))];
    report.spacingDeviation = static_cast<qint64>(std::sqrt(squares / static_cast<double>(spacing.size())));
    return report;
}

} // namespace

/*!
    Constructs a client for a server on this computer, at QTsnDiagnosticsServer::DefaultPort.
*/
QTsnDiagnosticsClient::QTsnDiagnosticsClient() = default;

/*!
    Sends requests to the server at \a address and UDP \a port from now on.
*/
void QTsnDiagnosticsClient::setServer(const QHostAddress &address, quint16 port) {
    m_address = address;
    m_port = port;
}

/*!
    Returns the address of the server.
*/
QHostAddress QTsnDiagnosticsClient::serverAddress() const { return m_address; }

/*!
    Returns the UDP port of the server.
*/
quint16 QTsnDiagnosticsClient::serverPort() const { return m_port; }

/*!
    Sets how long to wait for a reply, beyond the length of a test, to \a msecs milliseconds; 3000 by default.
*/
void QTsnDiagnosticsClient::setTimeout(int msecs) { m_timeout = qMax(1, msecs); }

/*!
    Returns how long the client waits for a reply, beyond the length of a test, in milliseconds.
*/
int QTsnDiagnosticsClient::timeout() const { return m_timeout; }

/*!
    Sends \a request, with an \c id of its own, and returns the server's reply. Waits for timeout() milliseconds
    and \a extraMsecs more. Returns an empty object, and sets errorString(), if no reply came; a reply with \c ok
    false also sets errorString() to its \c error.
*/
QJsonObject QTsnDiagnosticsClient::request(const QJsonObject &request, int extraMsecs) {
    QUdpSocket socket;
    if (!socket.bind(QHostAddress(m_address.protocol() == QAbstractSocket::IPv6Protocol ? QHostAddress::AnyIPv6
                                                                                        : QHostAddress::AnyIPv4),
                     0)) {
        m_errorString = socket.errorString();
        return QJsonObject();
    }
    QJsonObject message = request;
    const int id = m_nextId++;
    message[QStringLiteral("id")] = id;
    if (socket.writeDatagram(QJsonDocument(message).toJson(QJsonDocument::Compact), m_address, m_port) < 0) {
        m_errorString = socket.errorString();
        return QJsonObject();
    }
    QElapsedTimer timer;
    timer.start();
    const qint64 limit = static_cast<qint64>(m_timeout) + qMax(0, extraMsecs);
    while (timer.elapsed() < limit) {
        if (!socket.hasPendingDatagrams() &&
            !socket.waitForReadyRead(static_cast<int>(qMax<qint64>(1, limit - timer.elapsed()))))
            continue;
        while (socket.hasPendingDatagrams()) {
            QByteArray data(static_cast<qsizetype>(qMax<qint64>(socket.pendingDatagramSize(), 0)), '\0');
            if (socket.readDatagram(data.data(), data.size()) < 0)
                break;
            const QJsonObject reply = QJsonDocument::fromJson(data).object();
            if (reply.value(QStringLiteral("id")).toInt() != id)
                continue;
            m_errorString = reply.value(QStringLiteral("ok")).toBool()
                                ? QString()
                                : reply.value(QStringLiteral("error")).toString();
            return reply;
        }
    }
    m_errorString = QStringLiteral("no reply from %1:%2").arg(m_address.toString()).arg(m_port);
    return QJsonObject();
}

/*!
    Asks the server what it runs on, and stores the reply in \a info: \c platform, \c version, \c interfaces and
    \c defaultInterface. Returns \c false if it did not answer.
*/
bool QTsnDiagnosticsClient::hello(QJsonObject *info) {
    QJsonObject r;
    r[QStringLiteral("request")] = QStringLiteral("hello");
    const QJsonObject reply = request(r);
    if (!reply.value(QStringLiteral("ok")).toBool())
        return false;
    if (info)
        *info = reply;
    return true;
}

/*!
    Has the server inspect its interface \a interfaceName (its default one if empty), checking the clock for
    \a clockCheckMsecs milliseconds, and stores the result in \a report. Returns \c false if it did not answer.
*/
bool QTsnDiagnosticsClient::inspectInterface(const QString &interfaceName, QTsnDiagnostics::InterfaceReport *report,
                                             int clockCheckMsecs) {
    QJsonObject r;
    r[QStringLiteral("request")] = QStringLiteral("interface");
    if (!interfaceName.isEmpty())
        r[QStringLiteral("interface")] = interfaceName;
    r[QStringLiteral("clockCheck")] = clockCheckMsecs;
    const QJsonObject reply = request(r, clockCheckMsecs);
    if (!reply.value(QStringLiteral("ok")).toBool())
        return false;
    if (report)
        *report = QTsnDiagnostics::interfaceReportFromJson(reply.value(QStringLiteral("report")).toObject());
    return true;
}

/*!
    Has the server report its gPTP port, and stores the result in \a report. Returns \c false if it did not answer.
*/
bool QTsnDiagnosticsClient::inspectTimeSync(QTsnDiagnostics::TimeSyncReport *report) {
    QJsonObject r;
    r[QStringLiteral("request")] = QStringLiteral("timeSync");
    const QJsonObject reply = request(r);
    if (!reply.value(QStringLiteral("ok")).toBool())
        return false;
    if (report)
        *report = QTsnDiagnostics::timeSyncReportFromJson(reply.value(QStringLiteral("report")).toObject());
    return true;
}

/*!
    Has the server run a cycle test of \a cycles cycles of \a cycleTime nanoseconds, counting wake-ups later than
    \a lateThreshold nanoseconds as late, and stores the result in \a report. Blocks for the length of the test.
    Returns \c false if the server did not answer or refused.
*/
bool QTsnDiagnosticsClient::runCycleTest(qint64 cycleTime, int cycles, QTsnDiagnostics::CycleReport *report,
                                         qint64 lateThreshold) {
    QJsonObject r;
    r[QStringLiteral("request")] = QStringLiteral("cycleTest");
    r[QStringLiteral("cycleTime")] = static_cast<double>(cycleTime);
    r[QStringLiteral("cycles")] = cycles;
    r[QStringLiteral("lateThreshold")] = static_cast<double>(lateThreshold);
    const QJsonObject reply = request(r, static_cast<int>(cycleTime * cycles / 1000000));
    if (!reply.value(QStringLiteral("ok")).toBool())
        return false;
    if (report)
        *report = QTsnDiagnostics::cycleReportFromJson(reply.value(QStringLiteral("report")).toObject());
    return true;
}

/*!
    Has the server run a talker test of \a cycles cycles of \a cycleTime nanoseconds, sending its datagrams of
    \a payloadSize bytes, with socket priority \a priority (-1 to leave it), to UDP \a listenPort of this computer.
    Stores the server's cycle report in \a report and what arrived in \a arrivals. Blocks for the length of the
    test. Returns \c false if the listener port cannot be bound or the server did not answer.
*/
bool QTsnDiagnosticsClient::runTalkerTest(qint64 cycleTime, int cycles, quint16 listenPort,
                                          QTsnDiagnostics::CycleReport *report,
                                          QTsnDiagnostics::ArrivalReport *arrivals, int priority, int payloadSize) {
    QTsnUdpSocket listener;
    if (!listener.bind(QHostAddress(QHostAddress::AnyIPv4), listenPort)) {
        m_errorString = listener.errorString();
        return false;
    }
    listener.setTimestamping(QTsnUdpSocket::SoftwareReceiveTimestamps);

    QUdpSocket socket;
    if (!socket.bind(QHostAddress(QHostAddress::AnyIPv4), 0)) {
        m_errorString = socket.errorString();
        return false;
    }
    QJsonObject message;
    message[QStringLiteral("request")] = QStringLiteral("talk");
    message[QStringLiteral("cycleTime")] = static_cast<double>(cycleTime);
    message[QStringLiteral("cycles")] = cycles;
    message[QStringLiteral("port")] = listenPort;
    message[QStringLiteral("priority")] = priority;
    message[QStringLiteral("payloadSize")] = payloadSize;
    const int id = m_nextId++;
    message[QStringLiteral("id")] = id;
    if (socket.writeDatagram(QJsonDocument(message).toJson(QJsonDocument::Compact), m_address, m_port) < 0) {
        m_errorString = socket.errorString();
        return false;
    }

    // Read the datagrams as they come (a socket's buffer would not hold a whole test), and look for the reply
    // between them.
    std::vector<Arrival> received;
    received.reserve(static_cast<std::size_t>(qMax(0, cycles)));
    QElapsedTimer timer;
    timer.start();
    const qint64 limit = static_cast<qint64>(m_timeout) + cycleTime * cycles / 1000000 + 5000;
    QJsonObject reply;
    while (timer.elapsed() < limit && reply.isEmpty()) {
        if (listener.waitForReadyRead(5))
            drain(listener, &received);
        while (socket.hasPendingDatagrams()) {
            QByteArray data(static_cast<qsizetype>(qMax<qint64>(socket.pendingDatagramSize(), 0)), '\0');
            if (socket.readDatagram(data.data(), data.size()) < 0)
                break;
            const QJsonObject r = QJsonDocument::fromJson(data).object();
            if (r.value(QStringLiteral("id")).toInt() == id)
                reply = r;
        }
    }
    // The last datagrams may still be on their way.
    if (listener.waitForReadyRead(200))
        drain(listener, &received);
    if (reply.isEmpty()) {
        m_errorString = QStringLiteral("no reply from %1:%2").arg(m_address.toString()).arg(m_port);
        return false;
    }
    if (!reply.value(QStringLiteral("ok")).toBool()) {
        m_errorString = reply.value(QStringLiteral("error")).toString();
        return false;
    }
    m_errorString.clear();
    if (report)
        *report = QTsnDiagnostics::cycleReportFromJson(reply.value(QStringLiteral("report")).toObject());
    if (arrivals)
        *arrivals = analyse(received, cycleTime);
    return true;
}

/*!
    Returns why the last request failed.
*/
QString QTsnDiagnosticsClient::errorString() const { return m_errorString; }
