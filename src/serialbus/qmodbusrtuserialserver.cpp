// MIT License - see LICENSE
#include <QtSerialBus/qmodbusrtuserialserver.h>

#include "qmodbus_p.h"
#include "qmodbusrtu_p.h"

#include <QtCore/qtimer.h>
#include <QtSerialPort/qserialport.h>

using namespace QtSerialBusPrivate;

class QModbusRtuSerialServerPrivate : public QModbusServerPrivate {
public:
    QSerialPort *port = nullptr;
    QByteArray buffer;
    QTimer *silenceTimer = nullptr;
    int interFrameDelay = 0;

    QIODevice *device() const override { return port; }
    int effectiveDelay() const {
        return qMax(interFrameDelay,
                    modbusRtuMinimumDelay(parameters.value(QModbusDevice::SerialBaudRateParameter).toInt()));
    }

    void setup();
    void teardown();
    void readRequests(bool silence);
};

void QModbusRtuSerialServerPrivate::setup() {
    port = new QSerialPort(q);
    silenceTimer = new QTimer(q);
    silenceTimer->setSingleShot(true);
    QObject::connect(port, &QSerialPort::readyRead, q, [this] {
        buffer.append(port->readAll());
        readRequests(false);
        if (!buffer.isEmpty())
            silenceTimer->start(qMax(5, 2 * qMax(1, (effectiveDelay() + 999) / 1000)));
    });
    QObject::connect(silenceTimer, &QTimer::timeout, q, [this] {
        readRequests(true);
        if (!buffer.isEmpty())
            ++commErrors;
        buffer.clear();
    });
}

void QModbusRtuSerialServerPrivate::teardown() {
    silenceTimer->stop();
    if (port) {
        port->disconnect(q);
        port->close();
        delete port;
        port = nullptr;
    }
}

void QModbusRtuSerialServerPrivate::readRequests(bool silence) {
    while (buffer.size() >= 4) {
        qsizetype total = modbusRtuFrameSize(buffer, true);
        if (total < 0) {
            if (!silence)
                return;
            total = buffer.size();
        }
        if (buffer.size() < total)
            return;
        const QByteArray received = buffer.left(total);
        buffer.remove(0, total);
        const quint16 crc = modbusCrc16(received.left(total - 2));
        if (static_cast<quint8>(received.at(total - 2)) != (crc & 0xffu) ||
            static_cast<quint8>(received.at(total - 1)) != (crc >> 8)) {
            ++commErrors;
            buffer.clear(); // resynchronize on the next frame
            return;
        }
        const int address = static_cast<quint8>(received.at(0));
        if (address != serverAddress && address != 0)
            continue; // a frame for another server
        const QModbusRequest request(static_cast<QModbusPdu::FunctionCode>(static_cast<quint8>(received.at(1))),
                                     received.mid(2, total - 4));
        const QModbusResponse response = process(request, address == 0);
        if (response.isValid() && port && port->isOpen())
            port->write(modbusRtuFrame(serverAddress, response));
    }
}

/*!
    \class QModbusRtuSerialServer
    \inmodule NtSerialBus
    \brief The QModbusRtuSerialServer class is a Modbus server that talks Modbus RTU on a serial
    line.
    \since 6.2

    The server answers the requests to its serverAddress() and carries out broadcasts (to address
    0) without answering them:

    \code
    QModbusRtuSerialServer server;
    server.setConnectionParameter(QModbusDevice::SerialPortNameParameter, QStringLiteral("ttyS1"));
    server.setServerAddress(17);
    server.setMap({{QModbusDataUnit::InputRegisters, {QModbusDataUnit::InputRegisters, 0, 16}}});
    server.connectDevice();
    \endcode

    \differences
    Frames whose size cannot be known from their function code end at a silence of two inter-frame
    delays (at least 5 ms), timed by the event loop.
    \enddifferences

    \sa QModbusRtuSerialClient, QModbusServer
*/

/*!
    Constructs a Modbus RTU server with the given \a parent.
*/
QModbusRtuSerialServer::QModbusRtuSerialServer(QObject *parent)
    : QModbusRtuSerialServer(*new QModbusRtuSerialServerPrivate, parent) {}

/*!
    \internal

    Constructs a Modbus RTU server with the private object \a dd and the given \a parent.
*/
QModbusRtuSerialServer::QModbusRtuSerialServer(QModbusRtuSerialServerPrivate &dd, QObject *parent)
    : QModbusServer(dd, parent) {
    dd.setup();
}

/*!
    Destroys the server, closing its serial port.
*/
QModbusRtuSerialServer::~QModbusRtuSerialServer() {
    static_cast<QModbusRtuSerialServerPrivate *>(devicePrivate())->teardown();
}

/*!
    \reimp

    Returns \c true while the server processes a request to address 0.
*/
bool QModbusRtuSerialServer::processesBroadcast() const { return QModbusServer::processesBroadcast(); }

/*!
    Returns the silence between frames, in microseconds: the value set with setInterFrameDelay(),
    or the minimum for the baud rate, whichever is longer.

    \sa setInterFrameDelay()
*/
int QModbusRtuSerialServer::interFrameDelay() const {
    return static_cast<QModbusRtuSerialServerPrivate *>(devicePrivate())->effectiveDelay();
}

/*!
    Sets the silence between frames to \a microseconds; a value below the minimum of the baud rate
    gives the minimum.

    \sa interFrameDelay()
*/
void QModbusRtuSerialServer::setInterFrameDelay(int microseconds) {
    static_cast<QModbusRtuSerialServerPrivate *>(devicePrivate())->interFrameDelay = qMax(0, microseconds);
}

/*!
    \reimp

    Opens the serial port of the SerialPortNameParameter with the serial parameters.
*/
bool QModbusRtuSerialServer::open() {
    auto *d = static_cast<QModbusRtuSerialServerPrivate *>(devicePrivate());
    if (!openModbusRtuPort(d->port, d))
        return false;
    d->buffer.clear();
    setState(ConnectedState);
    return true;
}

/*!
    \reimp

    Closes the serial port.
*/
void QModbusRtuSerialServer::close() {
    auto *d = static_cast<QModbusRtuSerialServerPrivate *>(devicePrivate());
    d->silenceTimer->stop();
    d->port->close();
    d->buffer.clear();
    setState(UnconnectedState);
}

/*!
    \reimp
*/
QModbusResponse QModbusRtuSerialServer::processRequest(const QModbusPdu &request) {
    return QModbusServer::processRequest(request);
}

#include "moc_qmodbusrtuserialserver.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
