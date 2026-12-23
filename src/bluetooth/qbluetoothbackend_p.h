// MIT License - see LICENSE
#pragma once

#include <QtBluetooth/qbluetoothdevicediscoveryagent.h>
#include <QtBluetooth/qbluetoothdeviceinfo.h>
#include <QtBluetooth/qlowenergycharacteristic.h>
#include <QtBluetooth/qlowenergycontroller.h>

#include <memory>

// The platform side of Nt Bluetooth: Bluetooth Low Energy scanning and the GATT client. BlueZ over D-Bus on Linux
// (qbluetoothbackend_bluez.cpp), android.bluetooth through NtActivity on Android (qbluetoothbackend_android.cpp).
// The public classes talk to a backend through these interfaces; a backend reports back through the listener,
// on the thread of the object that made it. Attributes are named by backend ids (a D-Bus object path, an Android
// instance id), which the public classes never show.
namespace QtBluetoothPrivate {

struct GattDescriptor {
    QBluetoothUuid uuid;
    QByteArray value;
    QString id;
};

struct GattCharacteristic {
    QBluetoothUuid uuid;
    QLowEnergyCharacteristic::PropertyTypes properties;
    QByteArray value;
    QString id;
    QList<GattDescriptor> descriptors;
};

struct GattService {
    QBluetoothUuid uuid;
    QString id;
    bool primary = true;
    QList<GattCharacteristic> characteristics;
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

    // Scans for Low Energy devices for timeoutMs (0: until stop()), then scanFinished().
    virtual void start(int timeoutMs) = 0;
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

// Null when this platform has no Low Energy support.
std::unique_ptr<ScanBackend> createScanBackend(ScanBackend::Listener *listener);
std::unique_ptr<CentralBackend> createCentralBackend(const QBluetoothDeviceInfo &device,
                                                     CentralBackend::Listener *listener);
QBluetoothDeviceDiscoveryAgent::DiscoveryMethods supportedDiscoveryMethods();

} // namespace QtBluetoothPrivate
