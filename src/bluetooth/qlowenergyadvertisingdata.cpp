// MIT License - see LICENSE
#include <QtBluetooth/qlowenergyadvertisingdata.h>

/*!
    \class QLowEnergyAdvertisingData
    \inmodule NtBluetooth
    \brief The QLowEnergyAdvertisingData class holds what a Bluetooth Low Energy peripheral advertises.
    \since Nt 6.5

    A peripheral tells centrals around about itself in advertisements: its name, the services it offers, data of its
    manufacturer, whether it can be discovered and the power it sends with. Fill an object with these and pass it to
    QLowEnergyController::startAdvertising(), together with QLowEnergyAdvertisingParameters.

    \code
    QLowEnergyAdvertisingData data;
    data.setDiscoverability(QLowEnergyAdvertisingData::DiscoverabilityGeneral);
    data.setLocalName(QStringLiteral("Thermometer"));
    data.setServices({QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::HealthThermometer)});
    controller->startAdvertising(QLowEnergyAdvertisingParameters(), data);
    \endcode

    An advertisement holds at most 31 bytes; what does not fit can go in the scan response, a second object passed
    to startAdvertising(). setRawData() replaces all the fields with bytes of your own.

    \differences
    None known.
    \enddifferences

    \sa QLowEnergyAdvertisingParameters, QLowEnergyController
*/

/*!
    \enum QLowEnergyAdvertisingData::Discoverability

    Whether centrals that scan for devices to discover see the peripheral.

    \value DiscoverabilityNone The peripheral advertises without being discoverable.
    \value DiscoverabilityLimited The peripheral is discoverable for a limited time only, as after a button press.
    \value DiscoverabilityGeneral The peripheral is discoverable.
*/

/*!
    \fn QLowEnergyAdvertisingData::QLowEnergyAdvertisingData()

    Constructs empty advertising data: no name, no services, no manufacturer data and not discoverable.
*/

/*!
    \fn void QLowEnergyAdvertisingData::setLocalName(const QString &name)

    Sets the name that the peripheral advertises to \a name.

    \sa localName()
*/

/*!
    \fn QString QLowEnergyAdvertisingData::localName() const

    Returns the name that the peripheral advertises, or an empty string for none.

    \sa setLocalName()
*/

/*!
    \fn quint16 QLowEnergyAdvertisingData::invalidManufacturerId()

    Returns the manufacturer ID that stands for no manufacturer, 0xffff, which manufacturerId() returns until
    setManufacturerData() is called.
*/

/*!
    \fn void QLowEnergyAdvertisingData::setManufacturerData(quint16 id, const QByteArray &data)

    Sets the manufacturer data that the peripheral advertises to \a data, for the manufacturer with the company
    identifier \a id that the Bluetooth SIG assigned.

    \sa manufacturerId(), manufacturerData()
*/

/*!
    \fn quint16 QLowEnergyAdvertisingData::manufacturerId() const

    Returns the manufacturer ID of the manufacturer data, or invalidManufacturerId() if there is none.

    \sa setManufacturerData()
*/

/*!
    \fn QByteArray QLowEnergyAdvertisingData::manufacturerData() const

    Returns the manufacturer data that the peripheral advertises.

    \sa setManufacturerData()
*/

/*!
    \fn void QLowEnergyAdvertisingData::setIncludePowerLevel(bool doInclude)

    Sets whether the advertisement includes the power the peripheral sends with to \a doInclude, so that centrals
    can estimate how far away it is.

    \sa includePowerLevel()
*/

/*!
    \fn bool QLowEnergyAdvertisingData::includePowerLevel() const

    Returns \c true if the advertisement includes the power the peripheral sends with; otherwise returns \c false,
    the default.

    \sa setIncludePowerLevel()
*/

/*!
    \fn void QLowEnergyAdvertisingData::setDiscoverability(QLowEnergyAdvertisingData::Discoverability mode)

    Sets whether centrals discover the peripheral to \a mode.

    \sa discoverability()
*/

/*!
    \fn QLowEnergyAdvertisingData::Discoverability QLowEnergyAdvertisingData::discoverability() const

    Returns whether centrals discover the peripheral. The default is DiscoverabilityNone.

    \sa setDiscoverability()
*/

/*!
    \fn void QLowEnergyAdvertisingData::setServices(const QList<QBluetoothUuid> &services)

    Sets the UUIDs of the services that the peripheral advertises to \a services.

    \sa services()
*/

/*!
    \fn QList<QBluetoothUuid> QLowEnergyAdvertisingData::services() const

    Returns the UUIDs of the services that the peripheral advertises.

    \sa setServices()
*/

/*!
    \fn void QLowEnergyAdvertisingData::setRawData(const QByteArray &data)

    Sets the bytes to advertise to \a data, as Bluetooth lays out the fields of an advertisement. If they are not
    empty, they are advertised as they are, and the other fields of this object are ignored.

    \sa rawData()
*/

/*!
    \fn QByteArray QLowEnergyAdvertisingData::rawData() const

    Returns the bytes that are advertised instead of the other fields, or an empty QByteArray.

    \sa setRawData()
*/
