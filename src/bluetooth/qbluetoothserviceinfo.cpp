// MIT License - see LICENSE
#include <QtBluetooth/qbluetoothserviceinfo.h>

#include <QtCore/qdebug.h>
#include <QtCore/qurl.h>

/*!
    \class QBluetoothServiceInfo
    \inmodule NtBluetooth
    \brief The QBluetoothServiceInfo class holds the service record of a classic Bluetooth service.
    \since Nt 6.5

    A classic Bluetooth device describes each service that it offers with a record of the Service Discovery Protocol
    (SDP): a set of attributes, each a 16-bit AttributeId and a value. QBluetoothServiceDiscoveryAgent finds the
    records of a remote device as QBluetoothServiceInfo objects, and registerService() publishes a record of this
    device, so that others can find a QBluetoothServer.

    The value of an attribute is a QVariant that holds a number (\c quint8, \c quint16, \c quint32, \c quint64 or
    the signed types), a \c bool, a QString, a QByteArray, a QUrl, a QBluetoothUuid, or a Sequence or an Alternative,
    lists of further values. The most important attribute is the protocol descriptor list, which tells how to
    connect: a Sequence with a Sequence for each protocol, which starts with the UUID of the protocol and goes on
    with its parameters. A service on RFCOMM channel 3 has this list:

    \code
    QBluetoothServiceInfo::Sequence protocols;
    QBluetoothServiceInfo::Sequence l2cap;
    l2cap << QVariant::fromValue(QBluetoothUuid(QBluetoothUuid::ProtocolUuid::L2cap));
    protocols.append(QVariant::fromValue(l2cap));
    QBluetoothServiceInfo::Sequence rfcomm;
    rfcomm << QVariant::fromValue(QBluetoothUuid(QBluetoothUuid::ProtocolUuid::Rfcomm)) << QVariant::fromValue(quint8(3));
    protocols.append(QVariant::fromValue(rfcomm));
    info.setAttribute(QBluetoothServiceInfo::ProtocolDescriptorList, protocols);
    \endcode

    socketProtocol(), serverChannel() and protocolServiceMultiplexer() read it back.

    \differences
    None known.
    \enddifferences

    \sa QBluetoothServiceDiscoveryAgent, QBluetoothServer, QBluetoothSocket
*/

/*!
    \enum QBluetoothServiceInfo::AttributeId

    The attributes of a service record that Bluetooth defines. Any other 16-bit number can name an attribute too.

    \value ServiceRecordHandle The handle of the record on its server, a \c quint32.
    \value ServiceClassIds The service classes that the service belongs to, a Sequence of QBluetoothUuid.
    \value ServiceRecordState A number that changes whenever the record changes, a \c quint32.
    \value ServiceId The UUID that names this one service, a QBluetoothUuid.
    \value ProtocolDescriptorList The protocols to connect with, a Sequence of a Sequence for each protocol.
    \value BrowseGroupList The browse groups that the service is listed in, a Sequence of QBluetoothUuid.
    \value LanguageBaseAttributeIdList The languages of the text attributes and where their attribute IDs start.
    \value ServiceInfoTimeToLive How many seconds the record is expected to stay valid, a \c quint32.
    \value ServiceAvailability How much of the service is free, from 0 (none) to 0xff (all), a \c quint8.
    \value BluetoothProfileDescriptorList The profiles that the service follows, with their versions.
    \value DocumentationUrl A URL of documentation about the service.
    \value ClientExecutableUrl A URL where a client for the service can be found.
    \value IconUrl A URL of an icon for the service.
    \value AdditionalProtocolDescriptorList Further protocol descriptor lists, for services that need several
           channels.
    \value PrimaryLanguageBase The first attribute ID of the text attributes in the primary language.
    \value ServiceName The name of the service, a QString, in the primary language.
    \value ServiceDescription A description of the service, a QString, in the primary language.
    \value ServiceProvider The name of the provider of the service, a QString, in the primary language.
*/

/*!
    \enum QBluetoothServiceInfo::Protocol

    The protocol that a socket connects to the service with.

    \value UnknownProtocol Neither RFCOMM nor L2CAP, or not known.
    \value L2capProtocol L2CAP.
    \value RfcommProtocol RFCOMM.
*/

/*!
    \class QBluetoothServiceInfo::Sequence
    \inmodule NtBluetooth
    \brief The QBluetoothServiceInfo::Sequence class holds a list of attribute values that all apply.
    \since Nt 6.5

    A sequence is a QList of QVariant, which may hold further sequences. Put it in a QVariant with
    QVariant::fromValue().

    \sa QBluetoothServiceInfo::Alternative
*/

/*!
    \fn QBluetoothServiceInfo::Sequence::Sequence()

    Constructs an empty sequence.
*/

/*!
    \fn QBluetoothServiceInfo::Sequence::Sequence(const QList<QVariant> &list)

    Constructs a sequence of the values in \a list.
*/

/*!
    \class QBluetoothServiceInfo::Alternative
    \inmodule NtBluetooth
    \brief The QBluetoothServiceInfo::Alternative class holds a list of attribute values of which one is to be
    chosen.
    \since Nt 6.5

    An alternative is a QList of QVariant. Put it in a QVariant with QVariant::fromValue().

    \sa QBluetoothServiceInfo::Sequence
*/

/*!
    \fn QBluetoothServiceInfo::Alternative::Alternative()

    Constructs an empty alternative.
*/

/*!
    \fn QBluetoothServiceInfo::Alternative::Alternative(const QList<QVariant> &list)

    Constructs an alternative of the values in \a list.
*/

/*!
    \fn QBluetoothServiceInfo::QBluetoothServiceInfo()

    Constructs an empty, invalid service record.
*/

/*!
    \fn bool QBluetoothServiceInfo::isValid() const

    Returns \c true if the record has at least one attribute; otherwise returns \c false.

    \sa isComplete()
*/

/*!
    \fn bool QBluetoothServiceInfo::isComplete() const

    Returns \c true if the record has a protocol descriptor list, which says how to connect to the service;
    otherwise returns \c false.

    \sa isValid()
*/

/*!
    \fn void QBluetoothServiceInfo::setDevice(const QBluetoothDeviceInfo &info)

    Sets the device that offers the service to \a info.

    \sa device()
*/

/*!
    \fn QBluetoothDeviceInfo QBluetoothServiceInfo::device() const

    Returns the device that offers the service, as service discovery found it.

    \sa setDevice()
*/

/*!
    Sets the attribute \a attributeId to \a value. A record that is registered already is not changed on the server
    until registerService() is called again.

    \sa attribute(), removeAttribute()
*/
void QBluetoothServiceInfo::setAttribute(quint16 attributeId, const QVariant &value) {
    m_attributes.insert(attributeId, value);
}

/*!
    \overload

    Sets the attribute \a attributeId to the UUID \a value.
*/
void QBluetoothServiceInfo::setAttribute(quint16 attributeId, const QBluetoothUuid &value) {
    setAttribute(attributeId, QVariant::fromValue(value));
}

/*!
    \overload

    Sets the attribute \a attributeId to the sequence \a value.
*/
void QBluetoothServiceInfo::setAttribute(quint16 attributeId, const Sequence &value) {
    setAttribute(attributeId, QVariant::fromValue(value));
}

/*!
    \overload

    Sets the attribute \a attributeId to the alternative \a value.
*/
void QBluetoothServiceInfo::setAttribute(quint16 attributeId, const Alternative &value) {
    setAttribute(attributeId, QVariant::fromValue(value));
}

/*!
    \fn QVariant QBluetoothServiceInfo::attribute(quint16 attributeId) const

    Returns the value of the attribute \a attributeId, or an invalid QVariant if the record does not have it.

    \sa setAttribute(), contains()
*/

/*!
    \fn QList<quint16> QBluetoothServiceInfo::attributes() const

    Returns the IDs of the attributes of the record, in ascending order.
*/

/*!
    \fn bool QBluetoothServiceInfo::contains(quint16 attributeId) const

    Returns \c true if the record has the attribute \a attributeId; otherwise returns \c false.
*/

/*!
    \fn void QBluetoothServiceInfo::removeAttribute(quint16 attributeId)

    Removes the attribute \a attributeId from the record.

    \sa setAttribute()
*/

/*!
    Returns the protocol that a socket connects to the service with: RfcommProtocol if the protocol descriptor list
    has RFCOMM, else L2capProtocol if it has L2CAP, else UnknownProtocol.

    \sa serverChannel(), protocolServiceMultiplexer()
*/
QBluetoothServiceInfo::Protocol QBluetoothServiceInfo::socketProtocol() const {
    if (!protocolDescriptor(QBluetoothUuid::ProtocolUuid::Rfcomm).isEmpty())
        return RfcommProtocol;
    if (!protocolDescriptor(QBluetoothUuid::ProtocolUuid::L2cap).isEmpty())
        return L2capProtocol;
    return UnknownProtocol;
}

/*!
    Returns the L2CAP protocol service multiplexer (PSM) of the service, from its protocol descriptor list. Returns 0
    if the list has L2CAP without a PSM, as for a service on RFCOMM, and -1 if it does not have L2CAP.

    \sa serverChannel(), socketProtocol()
*/
int QBluetoothServiceInfo::protocolServiceMultiplexer() const {
    const Sequence parameters = protocolDescriptor(QBluetoothUuid::ProtocolUuid::L2cap);
    if (parameters.isEmpty())
        return -1;
    if (parameters.size() < 2)
        return 0;
    return static_cast<int>(parameters.at(1).toUInt());
}

/*!
    Returns the RFCOMM channel of the service, from its protocol descriptor list. Returns 0 if the list has RFCOMM
    without a channel, and -1 if it does not have RFCOMM.

    \sa protocolServiceMultiplexer(), socketProtocol()
*/
int QBluetoothServiceInfo::serverChannel() const {
    const Sequence parameters = protocolDescriptor(QBluetoothUuid::ProtocolUuid::Rfcomm);
    if (parameters.isEmpty())
        return -1;
    if (parameters.size() < 2)
        return 0;
    return static_cast<int>(parameters.at(1).toUInt());
}

/*!
    Returns the entry of the protocol \a protocol in the protocol descriptor list: a sequence that starts with the
    UUID of the protocol, followed by its parameters, such as the channel of RFCOMM. Returns an empty sequence if the
    list does not have the protocol.

    \sa serverChannel(), protocolServiceMultiplexer()
*/
QBluetoothServiceInfo::Sequence QBluetoothServiceInfo::protocolDescriptor(QBluetoothUuid::ProtocolUuid protocol) const {
    const QVariant list = attribute(ProtocolDescriptorList);
    if (list.userType() != qMetaTypeId<Sequence>())
        return Sequence();
    const QBluetoothUuid wanted(protocol);
    const Sequence protocols = list.value<Sequence>();
    for (const QVariant &entry : protocols) {
        if (entry.userType() != qMetaTypeId<Sequence>())
            continue;
        const Sequence descriptor = entry.value<Sequence>();
        if (descriptor.isEmpty() || descriptor.at(0).userType() != qMetaTypeId<QBluetoothUuid>())
            continue;
        if (descriptor.at(0).value<QBluetoothUuid>() == wanted)
            return descriptor;
    }
    return Sequence();
}

/*!
    \fn void QBluetoothServiceInfo::setServiceName(const QString &name)

    Sets the name of the service, the attribute ServiceName, to \a name.

    \sa serviceName()
*/

/*!
    \fn QString QBluetoothServiceInfo::serviceName() const

    Returns the name of the service, the attribute ServiceName.

    \sa setServiceName()
*/

/*!
    \fn void QBluetoothServiceInfo::setServiceDescription(const QString &description)

    Sets the description of the service, the attribute ServiceDescription, to \a description.

    \sa serviceDescription()
*/

/*!
    \fn QString QBluetoothServiceInfo::serviceDescription() const

    Returns the description of the service, the attribute ServiceDescription.

    \sa setServiceDescription()
*/

/*!
    \fn void QBluetoothServiceInfo::setServiceProvider(const QString &provider)

    Sets the provider of the service, the attribute ServiceProvider, to \a provider.

    \sa serviceProvider()
*/

/*!
    \fn QString QBluetoothServiceInfo::serviceProvider() const

    Returns the provider of the service, the attribute ServiceProvider.

    \sa setServiceProvider()
*/

/*!
    \fn void QBluetoothServiceInfo::setServiceAvailability(quint8 availability)

    Sets how much of the service is free, the attribute ServiceAvailability, to \a availability: 0 for none, 0xff
    for all.

    \sa serviceAvailability()
*/

/*!
    \fn quint8 QBluetoothServiceInfo::serviceAvailability() const

    Returns how much of the service is free, the attribute ServiceAvailability: 0 for none, 0xff for all.

    \sa setServiceAvailability()
*/

/*!
    \fn void QBluetoothServiceInfo::setServiceUuid(const QBluetoothUuid &uuid)

    Sets the UUID that names this one service, the attribute ServiceId, to \a uuid.

    \sa serviceUuid()
*/

/*!
    \fn QBluetoothUuid QBluetoothServiceInfo::serviceUuid() const

    Returns the UUID that names this one service, the attribute ServiceId, or a null UUID.

    \sa setServiceUuid()
*/

/*!
    Returns the service classes that the service belongs to, from the attribute ServiceClassIds.
*/
QList<QBluetoothUuid> QBluetoothServiceInfo::serviceClassUuids() const {
    QList<QBluetoothUuid> uuids;
    const QVariant classes = attribute(ServiceClassIds);
    if (classes.userType() != qMetaTypeId<Sequence>())
        return uuids;
    const Sequence sequence = classes.value<Sequence>();
    for (const QVariant &entry : sequence)
        if (entry.userType() == qMetaTypeId<QBluetoothUuid>())
            uuids.append(entry.value<QBluetoothUuid>());
    return uuids;
}

namespace {

void writeValue(QDebug &debug, const QVariant &value, int depth) {
    const QString indent(depth * 2, QLatin1Char(' '));
    const int type = value.userType();
    if (type == qMetaTypeId<QBluetoothServiceInfo::Sequence>() ||
        type == qMetaTypeId<QBluetoothServiceInfo::Alternative>()) {
        const bool sequence = type == qMetaTypeId<QBluetoothServiceInfo::Sequence>();
        const QList<QVariant> items = sequence ? QList<QVariant>(value.value<QBluetoothServiceInfo::Sequence>())
                                               : QList<QVariant>(value.value<QBluetoothServiceInfo::Alternative>());
        debug << '\n' << indent << (sequence ? "Sequence" : "Alternative");
        for (const QVariant &item : items)
            writeValue(debug, item, depth + 1);
        return;
    }
    debug << '\n' << indent;
    if (type == qMetaTypeId<QBluetoothUuid>())
        debug << value.value<QBluetoothUuid>().toString();
    else if (type == QMetaType::QByteArray)
        debug << value.toByteArray().toHex();
    else if (type == QMetaType::QUrl)
        debug << value.toUrl().toString();
    else if (type == QMetaType::Bool)
        debug << (value.toBool() ? "true" : "false");
    else if (type == QMetaType::QString)
        debug << value.toString();
    else
        debug << value.toLongLong();
}

} // namespace

/*
    Writes the record to the debug stream: each attribute ID in hexadecimal, and its value, sequences and
    alternatives indented.
*/
QDebug operator<<(QDebug debug, const QBluetoothServiceInfo &info) {
    QDebugStateSaver saver(debug);
    debug.noquote().nospace();
    const QList<quint16> ids = info.attributes();
    for (quint16 id : ids) {
        debug << "(Attribute 0x" << QString::number(id, 16).rightJustified(4, QLatin1Char('0')) << ')';
        writeValue(debug, info.attribute(id), 1);
        debug << '\n';
    }
    return debug;
}
