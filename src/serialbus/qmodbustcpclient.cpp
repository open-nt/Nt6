// MIT License - see LICENSE
#include <QtSerialBus/qmodbustcpclient.h>

#include "qmodbus_p.h"

#include <QtCore/qtimer.h>
#include <QtNetwork/qtcpsocket.h>

using QtSerialBusPrivate::ModbusPending;

class QModbusTcpClientPrivate : public QModbusClientPrivate {
public:
    struct Entry {
        ModbusPending pending;
        QByteArray adu;
        QTimer *timer = nullptr;
    };

    QTcpSocket *socket = nullptr;
    QByteArray buffer;
    quint16 nextTransaction = 0;
    QHash<quint16, Entry> entries;

    QIODevice *device() const override { return socket; }

    void setup();
    void teardown();
    QModbusReply *enqueue(const QModbusRequest &request, int serverAddress, const QModbusDataUnit &unit,
                          QModbusReply::ReplyType type) override;
    void readResponses();
    void timedOut(quint16 transaction);
    void abortAll(const QString &text);
    void connectionLost(const QString &text);
};

void QModbusTcpClientPrivate::setup() {
    socket = new QTcpSocket(q);
    QObject::connect(socket, &QTcpSocket::connected, q, [this] {
        buffer.clear();
        setState(QModbusDevice::ConnectedState);
    });
    QObject::connect(socket, &QTcpSocket::disconnected, q, [this] {
        if (state != QModbusDevice::UnconnectedState)
            connectionLost(QStringLiteral("The connection to the server was closed."));
    });
    QObject::connect(socket, &QTcpSocket::errorOccurred, q, [this](QAbstractSocket::SocketError) {
        if (state == QModbusDevice::ConnectingState) {
            setError(socket->errorString(), QModbusDevice::ConnectionError);
            setState(QModbusDevice::UnconnectedState);
        } else if (state == QModbusDevice::ConnectedState) {
            connectionLost(socket->errorString());
        }
    });
    QObject::connect(socket, &QTcpSocket::readyRead, q, [this] { readResponses(); });
}

void QModbusTcpClientPrivate::teardown() {
    for (Entry &entry : entries)
        entry.timer->stop();
    entries.clear();
    if (socket) {
        socket->disconnect(q);
        socket->abort();
        delete socket;
        socket = nullptr;
    }
}

void QModbusTcpClientPrivate::connectionLost(const QString &text) {
    setError(text, QModbusDevice::ConnectionError);
    abortAll(QStringLiteral("Reply aborted due to connection closure."));
    setState(QModbusDevice::UnconnectedState);
}

void QModbusTcpClientPrivate::abortAll(const QString &text) {
    QHash<quint16, Entry> aborted;
    aborted.swap(entries);
    for (Entry &entry : aborted) {
        entry.timer->stop();
        entry.timer->deleteLater();
        finishWithError(entry.pending, QModbusDevice::ReplyAbortedError, text);
    }
}

QModbusReply *QModbusTcpClientPrivate::enqueue(const QModbusRequest &request, int serverAddress,
                                               const QModbusDataUnit &unit, QModbusReply::ReplyType type) {
    const quint16 transaction = nextTransaction++;
    QByteArray adu;
    adu.append(static_cast<char>(transaction >> 8));
    adu.append(static_cast<char>(transaction & 0xffu));
    adu.append('\0');
    adu.append('\0');
    const int length = request.size() + 1;
    adu.append(static_cast<char>(length >> 8));
    adu.append(static_cast<char>(length & 0xff));
    adu.append(static_cast<char>(serverAddress));
    adu.append(static_cast<char>(request.functionCode()));
    adu.append(request.data());

    Entry entry;
    entry.pending.request = request;
    entry.pending.serverAddress = serverAddress;
    entry.pending.unit = unit;
    entry.pending.type = type;
    entry.pending.retriesLeft = retries;
    entry.pending.reply = makeReply(type, serverAddress);
    entry.adu = adu;
    entry.timer = new QTimer(q);
    entry.timer->setSingleShot(true);
    QObject::connect(entry.timer, &QTimer::timeout, q, [this, transaction] { timedOut(transaction); });
    QModbusReply *reply = entry.pending.reply;
    entries.insert(transaction, entry);
    if (socket->write(adu) != adu.size()) {
        Entry failed = entries.take(transaction);
        failed.timer->deleteLater();
        reply->deleteLater();
        setError(socket->errorString(), QModbusDevice::WriteError);
        return nullptr;
    }
    entries[transaction].timer->start(timeout);
    return reply;
}

void QModbusTcpClientPrivate::timedOut(quint16 transaction) {
    auto it = entries.find(transaction);
    if (it == entries.end())
        return;
    if (it->pending.retriesLeft > 0) {
        --it->pending.retriesLeft;
        socket->write(it->adu);
        it->timer->start(timeout);
        return;
    }
    Entry entry = entries.take(transaction);
    entry.timer->deleteLater();
    finishWithError(entry.pending, QModbusDevice::TimeoutError, QStringLiteral("Request timeout."));
}

void QModbusTcpClientPrivate::readResponses() {
    buffer.append(socket->readAll());
    while (buffer.size() >= 7) {
        auto byte = [this](qsizetype i) { return static_cast<quint8>(buffer.at(i)); };
        const int length = (byte(4) << 8) | byte(5);
        if (length < 2 || length > 254 || byte(2) != 0 || byte(3) != 0) {
            // Not Modbus TCP: give up on the stream until it carries frames again.
            buffer.clear();
            return;
        }
        const qsizetype total = 6 + length;
        if (buffer.size() < total)
            return;
        const auto transaction = static_cast<quint16>((byte(0) << 8) | byte(1));
        const int unitId = byte(6);
        const QModbusResponse response(static_cast<QModbusPdu::FunctionCode>(byte(7)), buffer.mid(8, total - 8));
        buffer.remove(0, total);

        auto it = entries.find(transaction);
        if (it == entries.end())
            continue; // a response to a request that has timed out or been aborted
        if (unitId != it->pending.serverAddress || response.functionCode() != it->pending.request.functionCode()) {
            addIntermediateError(it->pending, QModbusDevice::IntermediateError::ResponseRequestMismatch);
            continue;
        }
        Entry entry = entries.take(transaction);
        entry.timer->stop();
        entry.timer->deleteLater();
        finishWithResponse(entry.pending, response);
    }
}

/*!
    \class QModbusTcpClient
    \inmodule NtSerialBus
    \brief The QModbusTcpClient class is a Modbus client that talks Modbus TCP.
    \since 6.0

    Set the address and port of the server with setConnectionParameter() (by default
    \c 127.0.0.1 and 502) and connect:

    \code
    QModbusTcpClient client;
    client.setConnectionParameter(QModbusDevice::NetworkAddressParameter, QStringLiteral("192.168.1.20"));
    client.setConnectionParameter(QModbusDevice::NetworkPortParameter, 502);
    client.setTimeout(500);
    QObject::connect(&client, &QModbusDevice::stateChanged, [&client](QModbusDevice::State state) {
        if (state != QModbusDevice::ConnectedState)
            return;
        QModbusReply *reply = client.sendReadRequest(QModbusDataUnit(QModbusDataUnit::InputRegisters, 0, 8), 1);
        ...
    });
    client.connectDevice();
    \endcode

    Requests are sent at once, each with a transaction identifier of its own, so that several can
    wait for their responses at the same time. The server address of a request is the unit
    identifier of the Modbus TCP header, which gateways use to reach the servers behind them.

    \differences
    A server address of 0 is sent as the unit identifier 0, as any other; it does not make the
    request a broadcast.
    \enddifferences

    \sa QModbusTcpServer, QModbusClient
*/

/*!
    Constructs a Modbus TCP client with the given \a parent.
*/
QModbusTcpClient::QModbusTcpClient(QObject *parent) : QModbusTcpClient(*new QModbusTcpClientPrivate, parent) {}

/*!
    \internal

    Constructs a Modbus TCP client with the private object \a dd and the given \a parent.
*/
QModbusTcpClient::QModbusTcpClient(QModbusTcpClientPrivate &dd, QObject *parent) : QModbusClient(dd, parent) {
    dd.setup();
}

/*!
    Destroys the client, closing its connection.
*/
QModbusTcpClient::~QModbusTcpClient() { static_cast<QModbusTcpClientPrivate *>(devicePrivate())->teardown(); }

/*!
    \reimp

    Connects to the server of the NetworkAddressParameter and NetworkPortParameter. The client
    reaches ConnectedState once the connection is made.
*/
bool QModbusTcpClient::open() {
    auto *d = static_cast<QModbusTcpClientPrivate *>(devicePrivate());
    bool ok = false;
    const int port = connectionParameter(NetworkPortParameter).toInt(&ok);
    const QString address = connectionParameter(NetworkAddressParameter).toString();
    if (!ok || port < 0 || port > 0xffff || address.isEmpty()) {
        setError(QStringLiteral("The network address or port is not valid."), ConfigurationError);
        return false;
    }
    d->socket->abort();
    d->buffer.clear();
    d->socket->connectToHost(address, static_cast<quint16>(port));
    return true;
}

/*!
    \reimp

    Closes the connection; the requests that wait for a response fail with ReplyAbortedError.
*/
void QModbusTcpClient::close() {
    auto *d = static_cast<QModbusTcpClientPrivate *>(devicePrivate());
    d->abortAll(QStringLiteral("Reply aborted due to connection closure."));
    setState(UnconnectedState);
    d->socket->abort();
}

#include "moc_qmodbustcpclient.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
