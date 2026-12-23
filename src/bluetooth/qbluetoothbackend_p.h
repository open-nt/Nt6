// MIT License - see LICENSE
#pragma once

#include <QtBluetooth/qbluetooth.h>
#include <QtBluetooth/qbluetoothdevicediscoveryagent.h>
#include <QtBluetooth/qbluetoothdeviceinfo.h>
#include <QtBluetooth/qbluetoothsocket.h>
#include <QtBluetooth/qlowenergyadvertisingdata.h>
#include <QtBluetooth/qlowenergyadvertisingparameters.h>
#include <QtBluetooth/qlowenergycharacteristic.h>
#include <QtBluetooth/qlowenergycontroller.h>

#include <memory>

// The platform side of Nt Bluetooth: device scans, the GATT client and the GATT server. BlueZ over D-Bus on Linux
// (qbluetoothbackend_bluez.cpp, and qlowenergyperipheral_bluez.cpp for the server), android.bluetooth through
// NtActivity on Android (qbluetoothbackend_android.cpp; no server).
// The public classes talk to a backend through these interfaces; a backend reports back through the listener,
// on the thread of the object that made it. Attributes are named by backend ids (a D-Bus object path, an Android
// instance id), which the public classes never show.
namespace QtBluetoothPrivate {

struct GattDescriptor {
    QBluetoothUuid uuid;
    QByteArray value;
    QString id;
    // The rest only for a local descriptor, in the peripheral role.
    bool readable = true;
    bool writable = false;
    QBluetooth::AttAccessConstraints readConstraints = {};
    QBluetooth::AttAccessConstraints writeConstraints = {};
};

struct GattCharacteristic {
    QBluetoothUuid uuid;
    QLowEnergyCharacteristic::PropertyTypes properties;
    QByteArray value;
    QString id;
    QList<GattDescriptor> descriptors;
    // The rest only for a local characteristic, in the peripheral role.
    QBluetooth::AttAccessConstraints readConstraints = {};
    QBluetooth::AttAccessConstraints writeConstraints = {};
    int minimumLength = 0;
    int maximumLength = 512;
};

struct GattService {
    QBluetoothUuid uuid;
    QString id;
    bool primary = true;
    QList<GattCharacteristic> characteristics;
    QList<QString> includes; // the ids of the local services this local service includes
};

class ScanBackend {
public:
    class Listener {
    public:
        virtual ~Listener() = default;
        virtual void scanFound(const QBluetoothDeviceInfo &info) = 0;
        virtual void scanFinished() = 0;
        virtual void scanFailed(QBluetoothDeviceDiscoveryAgent::Error error, const QString &text) = 0;
    };

    explicit ScanBackend(Listener *listener) : m_listener(listener) {}
    virtual ~ScanBackend() = default;
    ScanBackend(const ScanBackend &) = delete;
    ScanBackend &operator=(const ScanBackend &) = delete;

    // Scans for devices with methods (among supportedDiscoveryMethods()) for timeoutMs (0: until stop()), then
    // scanFinished().
    virtual void start(int timeoutMs, QBluetoothDeviceDiscoveryAgent::DiscoveryMethods methods) = 0;
    virtual void stop() = 0;

protected:
    Listener *listener() const { return m_listener; }

private:
    Listener *m_listener;
};

class CentralBackend {
public:
    class Listener {
    public:
        virtual ~Listener() = default;
        virtual void centralConnected() = 0;
        virtual void centralDisconnected() = 0;
        virtual void centralFailed(QLowEnergyController::Error error, const QString &text) = 0;
        virtual void centralServices(const QList<GattService> &services) = 0; // uuids and ids
        virtual void centralDetails(const GattService &service) = 0;          // with its characteristics
        virtual void centralDetailsFailed(const QString &serviceId) = 0;
        virtual void centralWritten(const QString &characteristicId, const QByteArray &value, bool ok) = 0;
        virtual void centralRead(const QString &characteristicId, const QByteArray &value, bool ok) = 0;
        virtual void centralChanged(const QString &characteristicId, const QByteArray &value) = 0;
        virtual void centralNotifySet(const QString &characteristicId, const QByteArray &cccd, bool ok) = 0;
        virtual void centralDescriptorWritten(const QString &descriptorId, const QByteArray &value, bool ok) = 0;
        virtual void centralDescriptorRead(const QString &descriptorId, const QByteArray &value, bool ok) = 0;
        virtual void centralMtu(int mtu) = 0;
    };

    explicit CentralBackend(Listener *listener) : m_listener(listener) {}
    virtual ~CentralBackend() = default;
    CentralBackend(const CentralBackend &) = delete;
    CentralBackend &operator=(const CentralBackend &) = delete;

    virtual void connectToDevice() = 0;
    virtual void disconnectFromDevice() = 0;
    virtual void discoverServices() = 0;
    virtual void discoverDetails(const QString &serviceId) = 0;
    virtual void write(const QString &characteristicId, const QByteArray &value, bool withResponse) = 0;
    virtual void read(const QString &characteristicId) = 0;
    // Notifications or indications on or off, as the value of the characteristic's client configuration (CCCD).
    virtual void setNotify(const QString &characteristicId, const QByteArray &cccd) = 0;
    virtual void writeDescriptor(const QString &descriptorId, const QByteArray &value) = 0;
    virtual void readDescriptor(const QString &descriptorId) = 0;

protected:
    Listener *listener() const { return m_listener; }

private:
    Listener *m_listener;
};

// The peripheral role: local GATT services, offered to centrals while the controller advertises. Attributes are
// named by the ids the controller gives them; the backend keeps its own copy of their values, for the centrals.
class PeripheralBackend {
public:
    class Listener {
    public:
        virtual ~Listener() = default;
        virtual void peripheralAdvertising() = 0;
        virtual void peripheralAdvertisingStopped() = 0; // the platform stopped it
        virtual void peripheralFailed(QLowEnergyController::Error error, const QString &text) = 0;
        virtual void peripheralConnected(const QBluetoothDeviceInfo &central) = 0;
        virtual void peripheralDisconnected() = 0;
        // A central wrote a characteristic or a descriptor (a client configuration descriptor too: its value
        // says whether notifications or indications are on).
        virtual void peripheralWritten(const QString &characteristicId, const QByteArray &value) = 0;
        virtual void peripheralDescriptorWritten(const QString &descriptorId, const QByteArray &value) = 0;
    };

    explicit PeripheralBackend(Listener *listener) : m_listener(listener) {}
    virtual ~PeripheralBackend() = default;
    PeripheralBackend(const PeripheralBackend &) = delete;
    PeripheralBackend &operator=(const PeripheralBackend &) = delete;

    virtual void addService(const GattService &service) = 0;
    virtual void startAdvertising(const QLowEnergyAdvertisingParameters &parameters,
                                  const QLowEnergyAdvertisingData &data,
                                  const QLowEnergyAdvertisingData &scanResponse) = 0;
    virtual void stopAdvertising() = 0;
    // The application changed a value: the backend keeps it, and notifies or indicates it to a central that
    // asked for that.
    virtual void setValue(const QString &characteristicId, const QByteArray &value) = 0;
    virtual void setDescriptorValue(const QString &descriptorId, const QByteArray &value) = 0;
    virtual void disconnectFromDevice() = 0;

protected:
    Listener *listener() const { return m_listener; }

private:
    Listener *m_listener;
};

// Null when this platform has no Low Energy support.
// An RFCOMM client connection, for QBluetoothSocket where the platform does the connecting (Android; on Linux
// QBluetoothSocket uses kernel sockets itself). A backend reports back only through its listener, never from its
// destructor or close().
class SocketBackend {
public:
    class Listener {
    public:
        virtual ~Listener() = default;
        virtual void socketConnected(quint16 channel) = 0;
        virtual void socketData(const QByteArray &data) = 0;
        virtual void socketWritten(qint64 bytes) = 0;
        virtual void socketClosed() = 0; // by the other side
        virtual void socketFailed(QBluetoothSocket::SocketError error, const QString &text) = 0;
    };

    explicit SocketBackend(Listener *listener) : m_listener(listener) {}
    virtual ~SocketBackend() = default;
    SocketBackend(const SocketBackend &) = delete;
    SocketBackend &operator=(const SocketBackend &) = delete;

    // Connects to the service with this UUID, finding its channel.
    virtual void connectToUuid(const QBluetoothAddress &address, const QBluetoothUuid &uuid) = 0;
    // Connects to an RFCOMM channel.
    virtual void connectToPort(const QBluetoothAddress &address, quint16 channel) = 0;
    virtual void write(const QByteArray &data) = 0;
    virtual qint64 bytesToWrite() const = 0;
    virtual void close() = 0;

protected:
    Listener *listener() const { return m_listener; }

private:
    Listener *m_listener;
};

std::unique_ptr<SocketBackend> createSocketBackend(SocketBackend::Listener *listener);

std::unique_ptr<ScanBackend> createScanBackend(ScanBackend::Listener *listener);
std::unique_ptr<CentralBackend> createCentralBackend(const QBluetoothDeviceInfo &device,
                                                     CentralBackend::Listener *listener);
// Null when this platform has no Low Energy peripheral role.
std::unique_ptr<PeripheralBackend> createPeripheralBackend(const QBluetoothAddress &localDevice,
                                                           PeripheralBackend::Listener *listener);
QBluetoothDeviceDiscoveryAgent::DiscoveryMethods supportedDiscoveryMethods();

} // namespace QtBluetoothPrivate
