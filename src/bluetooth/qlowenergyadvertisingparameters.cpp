// MIT License - see LICENSE
#include <QtBluetooth/qlowenergyadvertisingparameters.h>

/*!
    \class QLowEnergyAdvertisingParameters
    \inmodule NtBluetooth
    \brief The QLowEnergyAdvertisingParameters class holds how a Bluetooth Low Energy peripheral advertises.
    \since Nt 6.5

    The parameters say whether centrals can connect to the peripheral or only scan it, how often it advertises, and
    which centrals it answers. Pass them to QLowEnergyController::startAdvertising() together with the
    QLowEnergyAdvertisingData to advertise. The defaults advertise a peripheral that every central can connect to,
    every 1280 milliseconds.

    \differences
    None known.
    \enddifferences

    \sa QLowEnergyAdvertisingData, QLowEnergyController
*/

/*!
    \enum QLowEnergyAdvertisingParameters::Mode

    The kind of advertising.

    \value AdvInd Centrals can connect to the peripheral and ask it for its scan response.
    \value AdvScanInd Centrals can ask the peripheral for its scan response, but cannot connect to it.
    \value AdvNonConnInd Centrals can neither connect nor ask for the scan response; the peripheral only broadcasts.
*/

/*!
    \enum QLowEnergyAdvertisingParameters::FilterPolicy

    Which centrals the peripheral answers, by the white list.

    \value IgnoreWhiteList All centrals.
    \value UseWhiteListForScanning Only the centrals in the white list can ask for the scan response; all can
           connect.
    \value UseWhiteListForConnecting Only the centrals in the white list can connect; all can ask for the scan
           response.
    \value UseWhiteListForScanningAndConnecting Only the centrals in the white list can ask for the scan response or
           connect.
*/

/*!
    \class QLowEnergyAdvertisingParameters::AddressInfo
    \inmodule NtBluetooth
    \brief The QLowEnergyAdvertisingParameters::AddressInfo struct holds an entry of the white list: the address of a
    central and its kind.
    \since Nt 6.5

    \sa QLowEnergyAdvertisingParameters::setWhiteList()
*/

/*!
    \fn QLowEnergyAdvertisingParameters::AddressInfo::AddressInfo(const QBluetoothAddress &addr, QLowEnergyController::RemoteAddressType t)

    Constructs an entry for the central at the address \a addr, of the kind \a t.
*/

/*!
    \fn QLowEnergyAdvertisingParameters::AddressInfo::AddressInfo()

    Constructs an entry with a null public address.
*/

/*!
    \variable QLowEnergyAdvertisingParameters::AddressInfo::address

    The address of the central.
*/

/*!
    \variable QLowEnergyAdvertisingParameters::AddressInfo::type

    Whether address is a public or a random address. The default is QLowEnergyController::PublicAddress.
*/

/*!
    \fn QLowEnergyAdvertisingParameters::QLowEnergyAdvertisingParameters()

    Constructs the default parameters: mode AdvInd, no white list and an interval of 1280 milliseconds.
*/

/*!
    \fn void QLowEnergyAdvertisingParameters::setMode(QLowEnergyAdvertisingParameters::Mode mode)

    Sets the kind of advertising to \a mode.

    \sa mode()
*/

/*!
    \fn QLowEnergyAdvertisingParameters::Mode QLowEnergyAdvertisingParameters::mode() const

    Returns the kind of advertising. The default is AdvInd.

    \sa setMode()
*/

/*!
    \fn void QLowEnergyAdvertisingParameters::setWhiteList(const QList<QLowEnergyAdvertisingParameters::AddressInfo> &whiteList, QLowEnergyAdvertisingParameters::FilterPolicy policy)

    Sets the white list to \a whiteList, and how the peripheral uses it to \a policy.

    \sa whiteList(), filterPolicy()
*/

/*!
    \fn QList<QLowEnergyAdvertisingParameters::AddressInfo> QLowEnergyAdvertisingParameters::whiteList() const

    Returns the white list: the centrals that filterPolicy() lets through. It is empty by default.

    \sa setWhiteList()
*/

/*!
    \fn QLowEnergyAdvertisingParameters::FilterPolicy QLowEnergyAdvertisingParameters::filterPolicy() const

    Returns how the peripheral uses the white list. The default is IgnoreWhiteList.

    \sa setWhiteList()
*/

/*!
    Sets the range of the advertising interval to \a minimum to \a maximum milliseconds; the Bluetooth stack picks
    an interval in it. If \a maximum is smaller than \a minimum, it is taken to be \a minimum.

    \sa minimumInterval(), maximumInterval()
*/
void QLowEnergyAdvertisingParameters::setInterval(quint16 minimum, quint16 maximum) {
    m_minimumInterval = minimum;
    m_maximumInterval = maximum < minimum ? minimum : maximum;
}

/*!
    \fn int QLowEnergyAdvertisingParameters::minimumInterval() const

    Returns the shortest advertising interval in milliseconds. The default is 1280.

    \sa setInterval(), maximumInterval()
*/

/*!
    \fn int QLowEnergyAdvertisingParameters::maximumInterval() const

    Returns the longest advertising interval in milliseconds. The default is 1280.

    \sa setInterval(), minimumInterval()
*/
