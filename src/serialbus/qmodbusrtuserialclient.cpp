// MIT License - see LICENSE
#include <QtSerialBus/qmodbusrtuserialclient.h>

#include "qmodbus_p.h"
#include "qmodbusrtu_p.h"

#include <QtCore/qtimer.h>
#include <QtSerialPort/qserialport.h>

using namespace QtSerialBusPrivate;

class QModbusRtuSerialClientPrivate : public QModbusClientPrivate {
public:
    QSerialPort *port = nullptr;
    QByteArray buffer;
    QList<ModbusPending> queue;
    QByteArray frame; // the frame of queue.first() while it waits for its response
    bool waiting = false;
    bool busy = false; // a request is on the line, or the line is resting before the next
    QTimer *responseTimer = nullptr;
    QTimer *silenceTimer = nullptr;
    QTimer *gapTimer = nullptr;
    int interFrameDelay = 0; // as set, in microseconds
    int turnaroundDelay = 100;

    QIODevice *device() const override { return port; }

    int effectiveDelay() const {
        return qMax(interFrameDelay,
                    modbusRtuMinimumDelay(parameters.value(QModbusDevice::SerialBaudRateParameter).toInt()));
    }
    int gapMs() const { return qMax(1, (effectiveDelay() + 999) / 1000); }

    void setup();
    void teardown();
    QModbusReply *enqueue(const QModbusRequest &request, int serverAddress, const QModbusDataUnit &unit,
                          QModbusReply::ReplyType type) override;
    void rest(int msecs);
    void sendNext();
    void readFrames(bool silence);
    void timedOut();
    void abortAll(const QString &text);
};

void QModbusRtuSerialClientPrivate::setup() {
    port = new QSerialPort(q);
    responseTimer = new QTimer(q);
    responseTimer->setSingleShot(true);
    silenceTimer = new QTimer(q);
    silenceTimer->setSingleShot(true);
    gapTimer = new QTimer(q);
    gapTimer->setSingleShot(true);
    QObject::connect(port, &QSerialPort::readyRead, q, [this] {
        buffer.append(port->readAll());
        if (!waiting) {
            buffer.clear(); // nothing was asked
            return;
        }
        readFrames(false);
        if (!buffer.isEmpty())
            silenceTimer->start(qMax(5, 2 * gapMs()));
    });
    QObject::connect(responseTimer, &QTimer::timeout, q, [this] { timedOut(); });
    QObject::connect(silenceTimer, &QTimer::timeout, q, [this] {
        if (waiting)
            readFrames(true);
        buffer.clear();
    });
    QObject::connect(gapTimer, &QTimer::timeout, q, [this] { sendNext(); });
}

void QModbusRtuSerialClientPrivate::teardown() {
    responseTimer->stop();
    silenceTimer->stop();
    gapTimer->stop();
    queue.clear();
    if (port) {
        port->disconnect(q);
        port->close();
        delete port;
        port = nullptr;
    }
}

void QModbusRtuSerialClientPrivate::abortAll(const QString &text) {
    responseTimer->stop();
    silenceTimer->stop();
    gapTimer->stop();
    waiting = false;
    busy = false;
    QList<ModbusPending> aborted;
    aborted.swap(queue);
    for (ModbusPending &pending : aborted) {
        if (pending.type == QModbusReply::Broadcast)
            finishBroadcast(pending.reply);
        else
            finishWithError(pending, QModbusDevice::ReplyAbortedError, text);
    }
}

QModbusReply *QModbusRtuSerialClientPrivate::enqueue(const QModbusRequest &request, int serverAddress,
                                                     const QModbusDataUnit &unit, QModbusReply::ReplyType type) {
    if (serverAddress > 247) {
        setError(QStringLiteral("Invalid server address %1.").arg(serverAddress), QModbusDevice::ProtocolError);
        return nullptr;
    }
    ModbusPending pending;
    pending.request = request;
    pending.serverAddress = serverAddress;
    pending.unit = unit;
    pending.type = serverAddress == 0 ? QModbusReply::Broadcast : type;
    pending.retriesLeft = retries;
    pending.reply = makeReply(pending.type, serverAddress);
    QModbusReply *reply = pending.reply;
    queue.append(pending);
    if (!busy) {
        busy = true;
        rest(0); // send from the event loop, after the caller has connected to the reply
    }
    return reply;
}

void QModbusRtuSerialClientPrivate::rest(int msecs) { gapTimer->start(msecs); }

void QModbusRtuSerialClientPrivate::sendNext() {
    while (!queue.isEmpty() && !queue.first().reply)
        queue.removeFirst(); // the reply was deleted before its request went out
    if (queue.isEmpty() || state != QModbusDevice::ConnectedState) {
        busy = false;
        return;
    }
    busy = true;
    ModbusPending &pending = queue.first();
    frame = modbusRtuFrame(pending.serverAddress, pending.request);
    buffer.clear();
    port->write(frame);
    if (pending.type == QModbusReply::Broadcast) {
        ModbusPending done = queue.takeFirst();
        finishBroadcast(done.reply);
        rest(qMax(gapMs(), turnaroundDelay));
        return;
    }
    waiting = true;
    responseTimer->start(timeout);
}

void QModbusRtuSerialClientPrivate::readFrames(bool silence) {
    while (waiting && !queue.isEmpty() && buffer.size() >= 4) {
        const bool exception = (static_cast<quint8>(buffer.at(1)) & QModbusPdu::ExceptionByte) != 0;
        qsizetype total = exception ? 5 : modbusRtuFrameSize(buffer, false);
        if (total < 0) {
            if (!silence)
                return;
            total = buffer.size();
        }
        if (buffer.size() < total)
            return;
        const QByteArray received = buffer.left(total);
        buffer.remove(0, total);
        ModbusPending &pending = queue.first();
        const quint16 crc = modbusCrc16(received.left(total - 2));
        if (static_cast<quint8>(received.at(total - 2)) != (crc & 0xffu) ||
            static_cast<quint8>(received.at(total - 1)) != (crc >> 8)) {
            addIntermediateError(pending, QModbusDevice::IntermediateError::ResponseCrcError);
            buffer.clear();
            return;
        }
        const QModbusResponse response(static_cast<QModbusPdu::FunctionCode>(static_cast<quint8>(received.at(1))),
                                       received.mid(2, total - 4));
        if (static_cast<quint8>(received.at(0)) != pending.serverAddress ||
            response.functionCode() != pending.request.functionCode()) {
            addIntermediateError(pending, QModbusDevice::IntermediateError::ResponseRequestMismatch);
            continue;
        }
        responseTimer->stop();
        silenceTimer->stop();
        waiting = false;
        buffer.clear();
        ModbusPending done = queue.takeFirst();
        rest(gapMs());
        finishWithResponse(done, response);
        return;
    }
}

void QModbusRtuSerialClientPrivate::timedOut() {
    if (!waiting || queue.isEmpty())
        return;
    ModbusPending &pending = queue.first();
    if (pending.retriesLeft > 0 && pending.reply) {
        --pending.retriesLeft;
        buffer.clear();
        port->write(frame);
        responseTimer->start(timeout);
        return;
    }
    waiting = false;
    ModbusPending done = queue.takeFirst();
    rest(gapMs());
    finishWithError(done, QModbusDevice::TimeoutError, QStringLiteral("Request timeout."));
}

/*!
    \class QModbusRtuSerialClient
    \inmodule NtSerialBus
    \brief The QModbusRtuSerialClient class is a Modbus client that talks Modbus RTU on a serial
    line.
    \since 6.2

    Set the serial port and its settings with setConnectionParameter() (by default 19200 baud, 8
    data bits, even parity and one stop bit, as Modbus asks) and connect:

    \code
    QModbusRtuSerialClient client;
    client.setConnectionParameter(QModbusDevice::SerialPortNameParameter, QStringLiteral("ttyUSB0"));
    client.setConnectionParameter(QModbusDevice::SerialBaudRateParameter, QSerialPort::Baud115200);
    if (!client.connectDevice())
        qWarning() << client.errorString();
    QModbusReply *reply = client.sendReadRequest(QModbusDataUnit(QModbusDataUnit::HoldingRegisters, 0, 4), 17);
    \endcode

    A serial line carries one request at a time: requests wait in a queue for the response to the
    one before, and the client leaves interFrameDelay() of silence between frames. A request to
    server address 0 is a broadcast: every server carries it out, none answers, its reply finishes
    as soon as it is sent, and the next request waits turnaroundDelay().

    The end of a response is found from its function code and byte count; for functions whose size
    cannot be known, from a silence of two inter-frame delays (at least 5 ms).

    \differences
    The silent intervals are timed by the event loop, to the millisecond, so a line that is shared
    with other clients may need a longer interFrameDelay().
    \enddifferences

    \sa QModbusRtuSerialServer, QModbusClient
*/

/*!
    Constructs a Modbus RTU client with the given \a parent.
*/
QModbusRtuSerialClient::QModbusRtuSerialClient(QObject *parent)
    : QModbusRtuSerialClient(*new QModbusRtuSerialClientPrivate, parent) {}

/*!
    \internal

    Constructs a Modbus RTU client with the private object \a dd and the given \a parent.
*/
QModbusRtuSerialClient::QModbusRtuSerialClient(QModbusRtuSerialClientPrivate &dd, QObject *parent)
    : QModbusClient(dd, parent) {
    dd.setup();
}

/*!
    Destroys the client, closing its serial port.
*/
QModbusRtuSerialClient::~QModbusRtuSerialClient() {
    static_cast<QModbusRtuSerialClientPrivate *>(devicePrivate())->teardown();
}

/*!
    Returns the silence between frames, in microseconds: the value set with setInterFrameDelay(),
    or the minimum for the baud rate (3.5 characters, or 1750 microseconds above 19200 baud),
    whichever is longer.

    \sa setInterFrameDelay()
*/
int QModbusRtuSerialClient::interFrameDelay() const {
    return static_cast<QModbusRtuSerialClientPrivate *>(devicePrivate())->effectiveDelay();
}

/*!
    Sets the silence between frames to \a microseconds. A value below the minimum of the baud rate,
    such as 0, gives the minimum.

    \sa interFrameDelay()
*/
void QModbusRtuSerialClient::setInterFrameDelay(int microseconds) {
    static_cast<QModbusRtuSerialClientPrivate *>(devicePrivate())->interFrameDelay = qMax(0, microseconds);
}

/*!
    Returns how long the client waits after a broadcast before it sends the next request, in
    milliseconds; 100 by default.

    \sa setTurnaroundDelay()
*/
int QModbusRtuSerialClient::turnaroundDelay() const {
    return static_cast<QModbusRtuSerialClientPrivate *>(devicePrivate())->turnaroundDelay;
}

/*!
    Sets how long the client waits after a broadcast to \a turnaroundDelay milliseconds.

    \sa turnaroundDelay()
*/
void QModbusRtuSerialClient::setTurnaroundDelay(int turnaroundDelay) {
    static_cast<QModbusRtuSerialClientPrivate *>(devicePrivate())->turnaroundDelay = qMax(0, turnaroundDelay);
}

/*!
    \reimp

    Opens the serial port of the SerialPortNameParameter with the serial parameters.
*/
bool QModbusRtuSerialClient::open() {
    auto *d = static_cast<QModbusRtuSerialClientPrivate *>(devicePrivate());
    if (!openModbusRtuPort(d->port, d))
        return false;
    d->buffer.clear();
    setState(ConnectedState);
    return true;
}

/*!
    \reimp

    Closes the serial port; the requests in the queue fail with ReplyAbortedError.
*/
void QModbusRtuSerialClient::close() {
    auto *d = static_cast<QModbusRtuSerialClientPrivate *>(devicePrivate());
    d->abortAll(QStringLiteral("Reply aborted due to connection closure."));
    d->port->close();
    setState(UnconnectedState);
}

#include "moc_qmodbusrtuserialclient.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
