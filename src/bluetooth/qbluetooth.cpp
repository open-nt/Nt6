// MIT License - see LICENSE
#include <QtBluetooth/qbluetooth.h>

/*!
    \module NtBluetooth
    \title Nt Bluetooth C++ Classes
    \brief Classes that find Bluetooth devices, talk to them and act as Bluetooth Low Energy devices.
    \cmaketarget Nt::Bluetooth

    Nt Bluetooth has the API of Qt Bluetooth. QBluetoothDeviceDiscoveryAgent finds the devices around, classic and
    Low Energy, and describes each with a QBluetoothDeviceInfo. QBluetoothServiceDiscoveryAgent finds the services
    that a classic device offers, as QBluetoothServiceInfo records, and QBluetoothSocket and QBluetoothServer talk to
    them over RFCOMM and L2CAP. QLowEnergyController connects to a Bluetooth Low Energy device as a central, reads and
    writes its characteristics through QLowEnergyService, or makes this device a peripheral that advertises
    services described with QLowEnergyServiceData. QBluetoothLocalDevice controls the local adapter.

    On Linux it uses the BlueZ daemon, over Nt D-Bus, and the kernel's Bluetooth sockets, so it needs no
    libbluetooth, neither its library nor its headers. On Android it uses android.bluetooth, for Bluetooth Low
    Energy in the central role only. Elsewhere the classes report that the platform is not supported.

    Qt 6 has no QML types for Bluetooth, and neither has Nt.

    See \l{Using Nt Bluetooth} for a walk through.
*/

/*!
    \namespace QBluetooth
    \inmodule NtBluetooth
    \brief The QBluetooth namespace holds the security flags of Bluetooth connections and the access constraints of
    attributes.
    \since Nt 6.5

    It also comes with the type \c QLowEnergyHandle, a \c quint16 that holds the handle of an attribute on a
    Bluetooth Low Energy device: a service, a characteristic or a descriptor.

    \differences
    None known. \c QLowEnergyHandle is declared by the same header, \c qbluetooth.h, as in Qt.
    \enddifferences

    \sa QBluetoothSocket, QLowEnergyDescriptorData, QLowEnergyCharacteristicData
*/

/*!
    \enum QBluetooth::Security

    The security that a Bluetooth connection asks for, as QBluetoothSocket::setPreferredSecurityFlags() and
    QBluetoothServer::setSecurityFlags() take it.

    \value NoSecurity The connection needs no security.
    \value Authorization The connection needs to be authorized by the user.
    \value Authentication The connection needs authentication: the two devices must be paired.
    \value Encryption The connection needs to be encrypted. This implies authentication.
    \value Secure The connection needs a secure link key, made with Secure Simple Pairing and protected from a man in
           the middle.
*/

/*!
    \typedef QBluetooth::SecurityFlags

    A QFlags of QBluetooth::Security values.
*/

/*!
    \enum QBluetooth::AttAccessConstraint

    The constraints on reading or writing an attribute of a GATT server that this device runs, as
    QLowEnergyCharacteristicData and QLowEnergyDescriptorData take them.

    \value AttAuthorizationRequired The client must be authorized to access the attribute.
    \value AttAuthenticationRequired The client must be authenticated, its link paired, to access the attribute.
    \value AttEncryptionRequired The link to the client must be encrypted to access the attribute.
*/

/*!
    \typedef QBluetooth::AttAccessConstraints

    A QFlags of QBluetooth::AttAccessConstraint values.
*/
