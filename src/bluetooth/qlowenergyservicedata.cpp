// MIT License - see LICENSE
#include <QtBluetooth/qlowenergyservicedata.h>

/*!
    \class QLowEnergyServiceData
    \inmodule NtBluetooth
    \brief The QLowEnergyServiceData class describes a service that this device offers as a GATT server.
    \since Nt 6.5

    A service has a type (its UUID), characteristics, and may include other services of this device. Describe it
    and pass it to QLowEnergyController::addService(), which returns the QLowEnergyService that runs it.

    \code
    QLowEnergyServiceData battery;
    battery.setType(QLowEnergyServiceData::ServiceTypePrimary);
    battery.setUuid(QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::BatteryService));
    battery.addCharacteristic(level);
    QLowEnergyService *service = controller->addService(battery);
    \endcode

    \differences
    None known.
    \enddifferences

    \sa QLowEnergyCharacteristicData, QLowEnergyController
*/

/*!
    \enum QLowEnergyServiceData::ServiceType

    Whether clients find the service by itself.

    \value ServiceTypePrimary A primary service, which clients find.
    \value ServiceTypeSecondary A secondary service, which clients find only where another service includes it.
*/

/*!
    \fn QLowEnergyServiceData::QLowEnergyServiceData()

    Constructs an invalid primary service, with a null UUID and no characteristics.
*/

/*!
    \fn QLowEnergyServiceData::ServiceType QLowEnergyServiceData::type() const

    Returns whether the service is primary or secondary. The default is ServiceTypePrimary.

    \sa setType()
*/

/*!
    \fn void QLowEnergyServiceData::setType(QLowEnergyServiceData::ServiceType type)

    Sets whether the service is primary or secondary to \a type.

    \sa type()
*/

/*!
    \fn QBluetoothUuid QLowEnergyServiceData::uuid() const

    Returns the UUID of the type of the service.

    \sa setUuid()
*/

/*!
    \fn void QLowEnergyServiceData::setUuid(const QBluetoothUuid &uuid)

    Sets the UUID of the type of the service to \a uuid.

    \sa uuid()
*/

/*!
    \fn QList<QLowEnergyService *> QLowEnergyServiceData::includedServices() const

    Returns the services of this device that the service includes.

    \sa setIncludedServices(), addIncludedService()
*/

/*!
    \fn void QLowEnergyServiceData::setIncludedServices(const QList<QLowEnergyService *> &services)

    Sets the services of this device that the service includes to \a services: services that
    QLowEnergyController::addService() returned.

    \sa includedServices(), addIncludedService()
*/

/*!
    Adds \a service, a service that QLowEnergyController::addService() returned, to the services that this service
    includes. A null pointer is ignored.

    \sa includedServices()
*/
void QLowEnergyServiceData::addIncludedService(QLowEnergyService *service) {
    if (service)
        m_included.append(service);
}

/*!
    \fn QList<QLowEnergyCharacteristicData> QLowEnergyServiceData::characteristics() const

    Returns the characteristics of the service.

    \sa setCharacteristics(), addCharacteristic()
*/

/*!
    \fn void QLowEnergyServiceData::setCharacteristics(const QList<QLowEnergyCharacteristicData> &characteristics)

    Sets the characteristics of the service to \a characteristics.

    \sa characteristics(), addCharacteristic()
*/

/*!
    Adds \a characteristic to the characteristics of the service, if it is valid.

    \sa characteristics(), QLowEnergyCharacteristicData::isValid()
*/
void QLowEnergyServiceData::addCharacteristic(const QLowEnergyCharacteristicData &characteristic) {
    if (characteristic.isValid())
        m_characteristics.append(characteristic);
}

/*!
    \fn bool QLowEnergyServiceData::isValid() const

    Returns \c true if the service has a UUID; otherwise returns \c false.
*/
