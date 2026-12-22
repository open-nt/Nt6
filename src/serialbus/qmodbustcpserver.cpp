// MIT License - see LICENSE
#include <QtSerialBus/qmodbustcpserver.h>

#include "qmodbus_p.h"

#include <QtCore/qpointer.h>
#include <QtNetwork/qhostaddress.h>
#include <QtNetwork/qtcpserver.h>
#include <QtNetwork/qtcpsocket.h>

class QModbusTcpServerPrivate : public QModbusServerPrivate {
public:
    QTcpServer *listener = nullptr;
    QHash<QTcpSocket *, QByteArray> clients;
    QModbusTcpConnectionObserver *observer = nullptr;

    QModbusTcpServer *tcpServer() const { return static_cast<QModbusTcpServer *>(q); }
    void accept();
    void readRequests(QTcpSocket *socket);
    void dropClient(QTcpSocket *socket, bool notify);
    void closeAll(bool notify);
};

void QModbusTcpServerPrivate::accept() {
    while (listener->hasPendingConnections()) {
        QTcpSocket *socket = listener->nextPendingConnection();
        if (!socket)
            break;
        if (observer && !observer->acceptNewConnection(socket)) {
            socket->abort();
            socket->deleteLater();
            continue;
        }
        clients.insert(socket, QByteArray());
        QPointer<QTcpSocket> guard(socket);
        QObject::connect(socket, &QTcpSocket::readyRead, q, [this, guard] {
            if (guard)
                readRequests(guard);
        });
        QObject::connect(socket, &QTcpSocket::disconnected, q, [this, guard] {
            if (guard)
                dropClient(guard, true);
        });
    }
}

void QModbusTcpServerPrivate::dropClient(QTcpSocket *socket, bool notify) {
    if (!clients.remove(socket))
        return;
    socket->disconnect(q);
    if (notify)
        emit tcpServer() -> modbusClientDisconnected(socket);
    socket->abort();
    socket->deleteLater();
}

void QModbusTcpServerPrivate::closeAll(bool notify) {
    const QList<QTcpSocket *> sockets = clients.keys();
    for (QTcpSocket *socket : sockets)
        dropClient(socket, notify);
}

void QModbusTcpServerPrivate::readRequests(QTcpSocket *socket) {
    auto it = clients.find(socket);
    if (it == clients.end())
        return;
    it->append(socket->readAll());
    while (true) {
        it = clients.find(socket);
        if (it == clients.end())
            return;
        QByteArray &buffer = *it;
        if (buffer.size() < 8)
            return;
        auto byte = [&buffer](qsizetype i) { return static_cast<quint8>(buffer.at(i)); };
        const int length = (byte(4) << 8) | byte(5);
        if (length < 2 || length > 254) {
            ++commErrors;
            buffer.clear();
            return;
        }
        const qsizetype total = 6 + length;
        if (buffer.size() < total)
            return;
        const QByteArray header = buffer.left(7);
        const bool modbus = byte(2) == 0 && byte(3) == 0;
        const QModbusRequest request(static_cast<QModbusPdu::FunctionCode>(byte(7)), buffer.mid(8, total - 8));
        buffer.remove(0, total);
        if (!modbus) {
            ++commErrors;
            continue;
        }
        const QModbusResponse response = process(request, false);
        if (!response.isValid() || !clients.contains(socket))
            continue;
        QByteArray adu = header;
        const int responseLength = response.size() + 1;
        adu[4] = static_cast<char>(responseLength >> 8);
        adu[5] = static_cast<char>(responseLength & 0xff);
        adu.append(
            static_cast<char>(response.functionCode() | (response.isException() ? QModbusPdu::ExceptionByte : 0)));
        adu.append(response.data());
        socket->write(adu);
    }
}

/*!
    \class QModbusTcpConnectionObserver
    \inmodule NtSerialBus
    \brief The QModbusTcpConnectionObserver class decides which clients may connect to a
    QModbusTcpServer.
    \since 6.0

    \code
    class LocalOnly : public QModbusTcpConnectionObserver {
    public:
        bool acceptNewConnection(QTcpSocket *newClient) override {
            return newClient->peerAddress().isLoopback();
        }
    };
    \endcode

    \differences
    None known.
    \enddifferences

    \sa QModbusTcpServer::installConnectionObserver()
*/

/*!
    Destroys the observer.
*/
QModbusTcpConnectionObserver::~QModbusTcpConnectionObserver() = default;

/*!
    \fn bool QModbusTcpConnectionObserver::acceptNewConnection(QTcpSocket *newClient)

    Returns \c true to let \a newClient, a client that has just connected, talk to the server, or
    \c false to close its connection.
*/

/*!
    \class QModbusTcpServer
    \inmodule NtSerialBus
    \brief The QModbusTcpServer class is a Modbus server that talks Modbus TCP.
    \since 6.0

    The server listens on the address and port of its connection parameters (by default
    \c 127.0.0.1 and 502; ports below 1024 need privileges on most systems) and answers any number
    of clients:

    \code
    QModbusTcpServer server;
    server.setMap({{QModbusDataUnit::HoldingRegisters, {QModbusDataUnit::HoldingRegisters, 0, 64}}});
    server.setConnectionParameter(QModbusDevice::NetworkAddressParameter, QStringLiteral("0.0.0.0"));
    server.setConnectionParameter(QModbusDevice::NetworkPortParameter, 1502);
    if (!server.connectDevice())
        qWarning() << server.errorString();
    \endcode

    The functions of serial lines (Read Exception Status, Diagnostics, Get Comm Event Counter, Get
    Comm Event Log and Report Server ID) are answered with IllegalFunction, as the Modbus TCP
    specification asks.

    \differences
    The server answers requests of any unit identifier and echoes it, whatever serverAddress() is.
    device() returns nullptr.
    \enddifferences

    \sa QModbusTcpClient, QModbusServer
*/

/*!
    Constructs a Modbus TCP server with the given \a parent.
*/
QModbusTcpServer::QModbusTcpServer(QObject *parent) : QModbusTcpServer(*new QModbusTcpServerPrivate, parent) {}

/*!
    \internal

    Constructs a Modbus TCP server with the private object \a dd and the given \a parent.
*/
QModbusTcpServer::QModbusTcpServer(QModbusTcpServerPrivate &dd, QObject *parent) : QModbusServer(dd, parent) {}

/*!
    Destroys the server, closing its connections.
*/
QModbusTcpServer::~QModbusTcpServer() {
    auto *d = static_cast<QModbusTcpServerPrivate *>(devicePrivate());
    d->closeAll(false);
    if (d->listener) {
        d->listener->disconnect(this);
        d->listener->close();
    }
}

/*!
    Installs \a observer, which decides for each new client whether it may stay connected. The
    server does not take ownership of it; nullptr removes the observer.
*/
void QModbusTcpServer::installConnectionObserver(QModbusTcpConnectionObserver *observer) {
    static_cast<QModbusTcpServerPrivate *>(devicePrivate())->observer = observer;
}

/*!
    \reimp

    Listens on the NetworkAddressParameter and NetworkPortParameter. Returns \c false, with
    ConnectionError, if it cannot.
*/
bool QModbusTcpServer::open() {
    auto *d = static_cast<QModbusTcpServerPrivate *>(devicePrivate());
    bool ok = false;
    const int port = connectionParameter(NetworkPortParameter).toInt(&ok);
    const QHostAddress address(connectionParameter(NetworkAddressParameter).toString());
    if (!ok || port < 0 || port > 0xffff || address.isNull()) {
        setError(QStringLiteral("The network address or port is not valid."), ConfigurationError);
        return false;
    }
    if (!d->listener) {
        d->listener = new QTcpServer(this);
        QObject::connect(d->listener, &QTcpServer::newConnection, this, [d] { d->accept(); });
    }
    if (!d->listener->listen(address, static_cast<quint16>(port))) {
        setError(d->listener->errorString(), ConnectionError);
        return false;
    }
    setState(ConnectedState);
    return true;
}

/*!
    \reimp

    Stops listening and closes the connections of all clients.
*/
void QModbusTcpServer::close() {
    auto *d = static_cast<QModbusTcpServerPrivate *>(devicePrivate());
    d->closeAll(true);
    if (d->listener)
        d->listener->close();
    setState(UnconnectedState);
}

/*!
    \reimp

    Answers the functions of serial lines with IllegalFunction and passes the others on to
    QModbusServer::processRequest().
*/
QModbusResponse QModbusTcpServer::processRequest(const QModbusPdu &request) {
    switch (request.functionCode()) {
    case QModbusPdu::ReadExceptionStatus:
    case QModbusPdu::Diagnostics:
    case QModbusPdu::GetCommEventCounter:
    case QModbusPdu::GetCommEventLog:
    case QModbusPdu::ReportServerId:
        return QModbusExceptionResponse(request.functionCode(), QModbusPdu::IllegalFunction);
    default:
        return QModbusServer::processRequest(request);
    }
}

#include "moc_qmodbustcpserver.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
