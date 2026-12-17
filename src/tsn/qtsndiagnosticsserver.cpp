// MIT License - see LICENSE
//
// QTsnDiagnosticsServer: answers QTsnDiagnosticsClient's requests on a device, one JSON object in a UDP datagram
// each way, and runs the tests of QTsnDiagnostics on the server's thread.
#include <QtTsn/qtsndiagnosticsserver.h>

#include <QtCore/qjsonarray.h>
#include <QtCore/qjsondocument.h>
#include <QtNetwork/qudpsocket.h>
#include <QtTsn/qtsndiagnostics.h>
#include <QtTsn/qtsninterface.h>

/*!
    \class QTsnDiagnosticsServer
    \inmodule QtTsn
    \since 6.3
    \brief The QTsnDiagnosticsServer class lets a tool run QTsnDiagnostics on a device over the network.

    A device application, or a probe firmware, creates a server and calls listen(); the TSN Planner (or any
    QTsnDiagnosticsClient) can then inspect its interface and gPTP port, and run cycle and talker tests on it.
    Each request and each reply is a JSON object in one UDP datagram:

    \code
    QTsnDiagnosticsServer server;
    server.setInterfaceName(QStringLiteral("eth0"));
    server.listen();                      // UDP port 47480 on every IPv4 address
    return app.exec();
    \endcode

    A request has a \c request member and an \c id, which the reply repeats, with \c ok and either the report or
    an \c error:

    \table
    \header \li Request \li Members \li Reply
    \row \li \c hello \li \li \c platform, \c version, \c interfaces and \c defaultInterface
    \row \li \c interface \li \c interface, \c clockCheck (ms) \li \c report: QTsnDiagnostics::InterfaceReport
    \row \li \c timeSync \li \li \c report: QTsnDiagnostics::TimeSyncReport
    \row \li \c cycleTest \li \c interface, \c cycleTime (ns), \c cycles, \c lateThreshold (ns)
         \li \c report: QTsnDiagnostics::CycleReport
    \row \li \c talk \li as \c cycleTest, and \c port, \c address (by default the sender's), \c priority, \c payloadSize
         \li \c report: QTsnDiagnostics::CycleReport
    \endtable

    The tests run on the server's thread and block it, and its event loop, for their whole length: run the server
    on the thread, and at the priority, that will run the real cycle. Tests are limited to maximumCycles() cycles,
    and to cycle times from 10 microseconds to 1 second.

    The server has no authentication: run it on the device's test or TSN network only, not on a network that
    others can reach.

    \differences
    This class is part of Nt only; Qt has no TSN support.
    \enddifferences

    \sa QTsnDiagnosticsClient, QTsnDiagnostics
*/

/*!
    \variable QTsnDiagnosticsServer::DefaultPort
    \brief The UDP port the server listens on unless told otherwise: 47480.
*/

/*!
    \fn void QTsnDiagnosticsServer::requestHandled(const QString &request, bool ok)

    This signal is emitted after the server has answered a request named \a request; \a ok is \c false if it
    answered with an error.
*/

namespace {

constexpr qint64 MinimumCycleTime = 10000;
constexpr qint64 MaximumCycleTime = 1000000000;

QJsonObject failure(const QString &text) {
    QJsonObject reply;
    reply[QStringLiteral("ok")] = false;
    reply[QStringLiteral("error")] = text;
    return reply;
}

QJsonObject success(const QJsonObject &report) {
    QJsonObject reply;
    reply[QStringLiteral("ok")] = true;
    reply[QStringLiteral("report")] = report;
    return reply;
}

} // namespace

/*!
    Constructs a server with the given \a parent. It does not listen until listen() is called.
*/
QTsnDiagnosticsServer::QTsnDiagnosticsServer(QObject *parent) : QObject(parent) {}

/*!
    Destroys the server, closing its socket.
*/
QTsnDiagnosticsServer::~QTsnDiagnosticsServer() { close(); }

/*!
    Listens for requests on UDP \a port of \a address. Returns \c false and sets errorString() if the port cannot
    be bound.
*/
bool QTsnDiagnosticsServer::listen(const QHostAddress &address, quint16 port) {
    close();
    m_socket = new QUdpSocket(this);
    if (!m_socket->bind(address, port)) {
        m_errorString = m_socket->errorString();
        delete m_socket;
        m_socket = nullptr;
        return false;
    }
    connect(m_socket, &QUdpSocket::readyRead, this, &QTsnDiagnosticsServer::readPending);
    m_errorString.clear();
    return true;
}

/*!
    Stops listening.
*/
void QTsnDiagnosticsServer::close() {
    delete m_socket;
    m_socket = nullptr;
}

/*!
    Returns \c true if the server is listening.
*/
bool QTsnDiagnosticsServer::isListening() const { return m_socket != nullptr; }

/*!
    Returns the port the server listens on, or 0 if it does not.
*/
quint16 QTsnDiagnosticsServer::serverPort() const { return m_socket ? m_socket->localPort() : 0; }

/*!
    Returns the interface that requests without one are about. If it is empty, the first interface that
    QTsnInterface::interfaceNames() lists is used.
*/
QString QTsnDiagnosticsServer::interfaceName() const { return m_interfaceName; }

/*!
    Sets the interface that requests without one are about to \a name.
*/
void QTsnDiagnosticsServer::setInterfaceName(const QString &name) { m_interfaceName = name; }

/*!
    Returns the most cycles a test may run; 100000 by default.
*/
int QTsnDiagnosticsServer::maximumCycles() const { return m_maximumCycles; }

/*!
    Sets the most cycles a test may run to \a cycles.
*/
void QTsnDiagnosticsServer::setMaximumCycles(int cycles) { m_maximumCycles = qMax(1, cycles); }

/*!
    Returns why the last listen() failed.
*/
QString QTsnDiagnosticsServer::errorString() const { return m_errorString; }

/*!
    Answers \a request, as if it had come from \a sender, and returns the reply. The server calls this for each
    datagram; an application can also call it directly, for instance for requests that reach it another way.
*/
QJsonObject QTsnDiagnosticsServer::handleRequest(const QJsonObject &request, const QHostAddress &sender) {
    const QString name = request.value(QStringLiteral("request")).toString();
    QString iface = request.value(QStringLiteral("interface")).toString();
    if (iface.isEmpty())
        iface = m_interfaceName;
    if (iface.isEmpty()) {
        const QStringList names = QTsnInterface::interfaceNames();
        if (!names.isEmpty())
            iface = names.first();
    }

    QJsonObject reply;
    if (name == QLatin1String("hello")) {
        reply[QStringLiteral("ok")] = true;
        reply[QStringLiteral("platform")] = QTsnDiagnostics::inspectInterface(iface, 0).platform;
        reply[QStringLiteral("version")] = QString::fromLatin1(qVersion());
        reply[QStringLiteral("interfaces")] = QJsonArray::fromStringList(QTsnInterface::interfaceNames());
        reply[QStringLiteral("defaultInterface")] = iface;
    } else if (name == QLatin1String("interface")) {
        const int check = qBound(0, request.value(QStringLiteral("clockCheck")).toInt(1000), 10000);
        reply = success(QTsnDiagnostics::toJson(QTsnDiagnostics::inspectInterface(iface, check)));
    } else if (name == QLatin1String("timeSync")) {
        reply = success(QTsnDiagnostics::toJson(QTsnDiagnostics::inspectTimeSync()));
    } else if (name == QLatin1String("cycleTest") || name == QLatin1String("talk")) {
        const auto cycleTime = static_cast<qint64>(request.value(QStringLiteral("cycleTime")).toDouble(1e6));
        const int cycles = request.value(QStringLiteral("cycles")).toInt(5000);
        const auto late = static_cast<qint64>(request.value(QStringLiteral("lateThreshold")).toDouble(50000));
        QTsnClock clock = QTsnInterface(iface).clock();
        if (!clock.isValid())
            clock = QTsnClock::systemClock();
        if (cycleTime < MinimumCycleTime || cycleTime > MaximumCycleTime)
            reply = failure(QStringLiteral("cycle time %1 ns is outside 10 µs to 1 s").arg(cycleTime));
        else if (cycles < 1 || cycles > m_maximumCycles)
            reply = failure(QStringLiteral("%1 cycles: from 1 to %2").arg(cycles).arg(m_maximumCycles));
        else if (name == QLatin1String("cycleTest"))
            reply = success(QTsnDiagnostics::toJson(QTsnDiagnostics::runCycleTest(clock, cycleTime, cycles, late)));
        else {
            QTsnDiagnostics::TalkerOptions talker;
            const QString address = request.value(QStringLiteral("address")).toString();
            talker.address = address.isEmpty() ? sender : QHostAddress(address);
            talker.port = static_cast<quint16>(request.value(QStringLiteral("port")).toInt());
            talker.priority = request.value(QStringLiteral("priority")).toInt(-1);
            talker.payloadSize =
                qBound(QTsnDiagnostics::TalkerHeaderSize, request.value(QStringLiteral("payloadSize")).toInt(32), 1472);
            talker.interfaceName = iface;
            if (talker.address.isNull() || talker.port == 0)
                reply = failure(QStringLiteral("talk needs a port, and an address unless the request has one"));
            else
                reply = success(
                    QTsnDiagnostics::toJson(QTsnDiagnostics::runTalkerTest(clock, cycleTime, cycles, talker, late)));
        }
    } else {
        reply = failure(QStringLiteral("unknown request \"%1\"").arg(name));
    }
    if (request.contains(QStringLiteral("id")))
        reply[QStringLiteral("id")] = request.value(QStringLiteral("id"));
    Q_EMIT requestHandled(name, reply.value(QStringLiteral("ok")).toBool());
    return reply;
}

void QTsnDiagnosticsServer::readPending() {
    while (m_socket && m_socket->hasPendingDatagrams()) {
        const qint64 size = m_socket->pendingDatagramSize();
        QByteArray data(static_cast<qsizetype>(qMax<qint64>(size, 0)), '\0');
        QHostAddress sender;
        quint16 port = 0;
        if (m_socket->readDatagram(data.data(), data.size(), &sender, &port) < 0)
            break;
        QJsonParseError error{};
        const QJsonDocument document = QJsonDocument::fromJson(data, &error);
        QJsonObject reply;
        if (!document.isObject())
            reply = failure(QStringLiteral("not a JSON object: %1").arg(error.errorString()));
        else
            reply = handleRequest(document.object(), sender);
        if (m_socket)
            m_socket->writeDatagram(QJsonDocument(reply).toJson(QJsonDocument::Compact), sender, port);
    }
}

#include "moc_qtsndiagnosticsserver.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
