// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qvariant.h>

#include <memory>

class QIODevice;
class QModbusDevicePrivate;

class QModbusDevice : public QObject {
    Q_OBJECT
public:
    enum Error {
        NoError,
        ReadError,
        WriteError,
        ConnectionError,
        ConfigurationError,
        TimeoutError,
        ProtocolError,
        ReplyAbortedError,
        UnknownError,
        InvalidResponseError
    };
    Q_ENUM(Error)

    enum State { UnconnectedState, ConnectingState, ConnectedState, ClosingState };
    Q_ENUM(State)

    enum ConnectionParameter {
        SerialPortNameParameter,
        SerialParityParameter,
        SerialBaudRateParameter,
        SerialDataBitsParameter,
        SerialStopBitsParameter,
        NetworkPortParameter,
        NetworkAddressParameter
    };
    Q_ENUM(ConnectionParameter)

    enum class IntermediateError : quint8 { ResponseCrcError, ResponseRequestMismatch };
    Q_ENUM(IntermediateError)

    explicit QModbusDevice(QObject *parent = nullptr);
    ~QModbusDevice() override;

    QVariant connectionParameter(ConnectionParameter parameter) const;
    void setConnectionParameter(ConnectionParameter parameter, const QVariant &value);

    bool connectDevice();
    void disconnectDevice();

    State state() const;
    Error error() const;
    QString errorString() const;

    QIODevice *device() const;

signals:
    /*!
        This signal is emitted when the error \a error occurs.

        \sa error(), errorString()
    */
    void errorOccurred(QModbusDevice::Error error) { emitSignal(&QModbusDevice::errorOccurred, error); }
    /*!
        This signal is emitted when the state of the device changes to \a state.

        \sa state()
    */
    void stateChanged(QModbusDevice::State state) { emitSignal(&QModbusDevice::stateChanged, state); }

protected:
    explicit QModbusDevice(QModbusDevicePrivate &dd, QObject *parent = nullptr);

    void setState(QModbusDevice::State newState);
    void setError(const QString &errorText, QModbusDevice::Error error);

    virtual bool open() = 0;
    virtual void close() = 0;

    QModbusDevicePrivate *devicePrivate() const { return d_ptr.get(); }

private:
    std::unique_ptr<QModbusDevicePrivate> d_ptr;
};

Q_DECLARE_METATYPE(QModbusDevice::Error)
Q_DECLARE_METATYPE(QModbusDevice::State)
Q_DECLARE_METATYPE(QModbusDevice::ConnectionParameter)
Q_DECLARE_METATYPE(QModbusDevice::IntermediateError)
