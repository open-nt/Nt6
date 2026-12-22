// MIT License - see LICENSE
//
// The private classes of Nt's Modbus: the state of a device, the request queue of a client and the data of a server,
// which the transports (TCP and RTU) derive from. Not part of the API.
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qhash.h>
#include <QtCore/qpointer.h>
#include <QtCore/qvariant.h>
#include <QtSerialBus/qmodbusclient.h>
#include <QtSerialBus/qmodbusdataunit.h>
#include <QtSerialBus/qmodbusdevice.h>
#include <QtSerialBus/qmodbuspdu.h>
#include <QtSerialBus/qmodbusreply.h>
#include <QtSerialBus/qmodbusserver.h>

class QIODevice;

namespace QtSerialBusPrivate {

// The CRC-16 of Modbus RTU (polynomial 0xA001 reflected, initial value 0xFFFF), sent low byte first.
quint16 modbusCrc16(const QByteArray &data);

// A request waiting for its response.
struct ModbusPending {
    QModbusRequest request;
    int serverAddress = 0;
    QModbusDataUnit unit; // what a Common request read or wrote
    QModbusReply::ReplyType type = QModbusReply::Common;
    QPointer<QModbusReply> reply;
    int retriesLeft = 0;
};

} // namespace QtSerialBusPrivate

class QModbusDevicePrivate {
public:
    QModbusDevicePrivate() = default;
    QModbusDevicePrivate(const QModbusDevicePrivate &) = delete;
    QModbusDevicePrivate &operator=(const QModbusDevicePrivate &) = delete;
    virtual ~QModbusDevicePrivate();

    virtual QIODevice *device() const { return nullptr; }

    QModbusDevice *q = nullptr;
    QModbusDevice::State state = QModbusDevice::UnconnectedState;
    QModbusDevice::Error error = QModbusDevice::NoError;
    QString errorString;
    QHash<int, QVariant> parameters;

    // Called by the transports; they reach the protected members of the device through these.
    void setState(QModbusDevice::State newState);
    void setError(const QString &text, QModbusDevice::Error code);
};

class QModbusClientPrivate : public QModbusDevicePrivate {
public:
    int timeout = 1000;
    int retries = 3;

    QModbusClient *client() const { return static_cast<QModbusClient *>(q); }

    // Queues request for the transport; returns the reply, or nullptr after setting an error on the device.
    virtual QModbusReply *enqueue(const QModbusRequest &request, int serverAddress, const QModbusDataUnit &unit,
                                  QModbusReply::ReplyType type);

    // Completes pending with response: a result, or an error for an exception or a response that does not fit.
    void finishWithResponse(QtSerialBusPrivate::ModbusPending &pending, const QModbusResponse &response);
    // Completes pending with error.
    void finishWithError(QtSerialBusPrivate::ModbusPending &pending, QModbusDevice::Error code, const QString &text);
    static void addIntermediateError(QtSerialBusPrivate::ModbusPending &pending, QModbusDevice::IntermediateError code);
    // A new reply for a request, parented to the client.
    QModbusReply *makeReply(QModbusReply::ReplyType type, int serverAddress);
    static void finishBroadcast(QModbusReply *reply);
};

class QModbusServerPrivate : public QModbusDevicePrivate {
public:
    int serverAddress = 1;
    QHash<int, QVariant> options;
    QModbusDataUnitMap map;
    bool broadcast = false; // whether the request being processed is a broadcast

    // Counters of the diagnostics function.
    quint16 busMessages = 0;
    quint16 commErrors = 0;
    quint16 exceptionErrors = 0;
    quint16 serverMessages = 0;
    quint16 noResponses = 0;
    quint16 busyCount = 0;

    QModbusServer *server() const { return static_cast<QModbusServer *>(q); }
    void initOptions();
    // Processes request as the transports receive it. Returns an invalid response when nothing is to be sent back.
    QModbusResponse process(const QModbusPdu &request, bool isBroadcast);
    QModbusResponse processStandard(const QModbusPdu &request);
};
