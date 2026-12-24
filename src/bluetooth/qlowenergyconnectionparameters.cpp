// MIT License - see LICENSE
#include <QtBluetooth/qlowenergyconnectionparameters.h>

/*!
    \class QLowEnergyConnectionParameters
    \inmodule NtBluetooth
    \brief The QLowEnergyConnectionParameters class holds the timing of a Bluetooth Low Energy connection.
    \since Nt 6.5

    A connection between a central and a peripheral exchanges data at connection events, one every connection
    interval. A short interval answers fast, a long one saves power. The peripheral may skip events (its latency),
    and the connection is lost when nothing is heard for the supervision timeout. Pass the parameters wanted to
    QLowEnergyController::requestConnectionUpdate(); the other side may choose others.

    \differences
    None known.
    \enddifferences

    \sa QLowEnergyController
*/

/*!
    \fn QLowEnergyConnectionParameters::QLowEnergyConnectionParameters()

    Constructs the parameters that leave most to the other side: an interval from 7.5 to 4000 milliseconds, no
    latency and a supervision timeout of 32000 milliseconds.
*/

/*!
    Sets the range that the connection interval should be in to \a minimum to \a maximum milliseconds. Bluetooth
    allows intervals from 7.5 to 4000 milliseconds, in steps of 1.25 milliseconds. If \a maximum is smaller than
    \a minimum, it is taken to be \a minimum.

    \sa minimumInterval(), maximumInterval()
*/
void QLowEnergyConnectionParameters::setIntervalRange(double minimum, double maximum) {
    m_minimumInterval = minimum;
    m_maximumInterval = maximum < minimum ? minimum : maximum;
}

/*!
    \fn double QLowEnergyConnectionParameters::minimumInterval() const

    Returns the shortest connection interval wanted, in milliseconds. The default is 7.5.

    \sa setIntervalRange()
*/

/*!
    \fn double QLowEnergyConnectionParameters::maximumInterval() const

    Returns the longest connection interval wanted, in milliseconds. The default is 4000.

    \sa setIntervalRange()
*/

/*!
    \fn void QLowEnergyConnectionParameters::setLatency(int latency)

    Sets the number of connection events that the peripheral may skip to \a latency, from 0 to 499.

    \sa latency()
*/

/*!
    \fn int QLowEnergyConnectionParameters::latency() const

    Returns the number of connection events that the peripheral may skip. The default is 0.

    \sa setLatency()
*/

/*!
    \fn void QLowEnergyConnectionParameters::setSupervisionTimeout(int timeout)

    Sets the time after which a connection with nothing heard is lost to \a timeout milliseconds, from 100 to 32000.
    It must be longer than the largest interval times one more than the latency, twice over.

    \sa supervisionTimeout()
*/

/*!
    \fn int QLowEnergyConnectionParameters::supervisionTimeout() const

    Returns the time in milliseconds after which a connection with nothing heard is lost. The default is 32000.

    \sa setSupervisionTimeout()
*/
