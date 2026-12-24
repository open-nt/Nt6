// MIT License - see LICENSE
#pragma once

#include <QtBluetooth/qbluetoothdeviceinfo.h>
#include <QtBluetooth/qbluetoothuuid.h>
#include <QtCore/qlist.h>
#include <QtCore/qmap.h>
#include <QtCore/qmetatype.h>
#include <QtCore/qvariant.h>

class QDebug;

class QBluetoothServiceInfo {
public:
    enum AttributeId : quint16 {
        ServiceRecordHandle = 0x0000,
        ServiceClassIds = 0x0001,
        ServiceRecordState = 0x0002,
        ServiceId = 0x0003,
        ProtocolDescriptorList = 0x0004,
        BrowseGroupList = 0x0005,
        LanguageBaseAttributeIdList = 0x0006,
        ServiceInfoTimeToLive = 0x0007,
        ServiceAvailability = 0x0008,
        BluetoothProfileDescriptorList = 0x0009,
        DocumentationUrl = 0x000A,
        ClientExecutableUrl = 0x000B,
        IconUrl = 0x000C,
        AdditionalProtocolDescriptorList = 0x000D,
        PrimaryLanguageBase = 0x0100,
        ServiceName = PrimaryLanguageBase + 0x0000,
        ServiceDescription = PrimaryLanguageBase + 0x0001,
        ServiceProvider = PrimaryLanguageBase + 0x0002
    };

    enum Protocol { UnknownProtocol, L2capProtocol, RfcommProtocol };

    class Sequence : public QList<QVariant> {
    public:
        Sequence() = default;
        Sequence(const QList<QVariant> &list) : QList<QVariant>(list) {}
    };

    class Alternative : public QList<QVariant> {
    public:
        Alternative() = default;
        Alternative(const QList<QVariant> &list) : QList<QVariant>(list) {}
    };

    QBluetoothServiceInfo() = default;

    bool isValid() const { return !m_attributes.isEmpty(); }
    bool isComplete() const { return m_attributes.contains(ProtocolDescriptorList); }

    void setDevice(const QBluetoothDeviceInfo &info) { m_device = info; }
    QBluetoothDeviceInfo device() const { return m_device; }

    void setAttribute(quint16 attributeId, const QVariant &value);
    void setAttribute(quint16 attributeId, const QBluetoothUuid &value);
    void setAttribute(quint16 attributeId, const Sequence &value);
    void setAttribute(quint16 attributeId, const Alternative &value);
    QVariant attribute(quint16 attributeId) const { return m_attributes.value(attributeId); }
    QList<quint16> attributes() const { return m_attributes.keys(); }
    bool contains(quint16 attributeId) const { return m_attributes.contains(attributeId); }
    void removeAttribute(quint16 attributeId) { m_attributes.remove(attributeId); }

    Protocol socketProtocol() const;
    int protocolServiceMultiplexer() const;
    int serverChannel() const;
    Sequence protocolDescriptor(QBluetoothUuid::ProtocolUuid protocol) const;

    bool isRegistered() const;
    bool registerService(const QBluetoothAddress &localAdapter = QBluetoothAddress());
    bool unregisterService();

    void setServiceName(const QString &name) { setAttribute(ServiceName, QVariant(name)); }
    QString serviceName() const { return attribute(ServiceName).toString(); }
    void setServiceDescription(const QString &description) { setAttribute(ServiceDescription, QVariant(description)); }
    QString serviceDescription() const { return attribute(ServiceDescription).toString(); }
    void setServiceProvider(const QString &provider) { setAttribute(ServiceProvider, QVariant(provider)); }
    QString serviceProvider() const { return attribute(ServiceProvider).toString(); }

    void setServiceAvailability(quint8 availability) {
        setAttribute(ServiceAvailability, QVariant::fromValue(availability));
    }
    quint8 serviceAvailability() const { return attribute(ServiceAvailability).value<quint8>(); }

    void setServiceUuid(const QBluetoothUuid &uuid) { setAttribute(ServiceId, uuid); }
    QBluetoothUuid serviceUuid() const { return attribute(ServiceId).value<QBluetoothUuid>(); }

    QList<QBluetoothUuid> serviceClassUuids() const;

private:
    QBluetoothDeviceInfo m_device;
    QMap<quint16, QVariant> m_attributes;
    quint64 m_registration = 0; // the record in the registry of registered services, or 0
};

QDebug operator<<(QDebug debug, const QBluetoothServiceInfo &info);

Q_DECLARE_METATYPE(QBluetoothServiceInfo)
Q_DECLARE_METATYPE(QBluetoothServiceInfo::Sequence)
Q_DECLARE_METATYPE(QBluetoothServiceInfo::Alternative)
