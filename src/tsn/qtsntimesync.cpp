// MIT License - see LICENSE
#include <QtTsn/qtsntimesync.h>
#include "qtsnplatform_p.h"

/*!
    \class QTsnTimeSync
    \brief The QTsnTimeSync class reports how the gPTP daemon keeps the clock in step with the grandmaster (IEEE 802.1AS).
    \since 6.3

    Every schedule of a TSN network counts on the clocks of its stations agreeing. On Linux, ptp4l
    synchronises the NIC's PTP clock to the grandmaster and phc2sys the system clock to the NIC's;
    on Zephyr the network stack's gPTP does the first. QTsnTimeSync asks the daemon where it
    stands: whether a grandmaster is present and which, the state of the port, the offset from the
    master and the path delay.

    \code
    QTsnTimeSync sync;                                    // ptp4l at /var/run/ptp4l, domain 0
    const QTsnTimeSync::Status s = sync.status();
    if (!s.valid)
        qWarning() << sync.errorString();                 // for example, ptp4l is not running
    else if (!s.isSynchronized(1000))
        qWarning() << "offset" << s.offsetFromMaster << "ns from"
                   << QTsnTimeSync::clockIdentityText(s.grandmasterIdentity);
    \endcode

    QTsnMonitor polls it with setTimeSync() and signals when synchronisation is gained or lost and
    when the grandmaster changes.

    On Linux status() sends IEEE 1588 management requests (GET of CURRENT_DATA_SET, PORT_DATA_SET,
    PARENT_DATA_SET and linuxptp's TIME_STATUS_NP) to ptp4l's UNIX domain socket, as \c pmc does.
    The socket belongs to root unless ptp4l's \c uds_address says otherwise. The read-only socket
    of linuxptp 4 (\c uds_ro_address, \c /var/run/ptp4lro) answers these requests for anyone; if
    the default socket refuses the program, status() asks that one instead. The domain number must
    be ptp4l's. ptp4l ignores requests whose \c transportSpecific differs from its configuration's
    (1 in linuxptp's \c gPTP.cfg for 802.1AS, otherwise 0); status() tries the other value when the
    first goes unanswered and keeps to the one that was answered.

    On Ubuntu, AppArmor's profile for ptp4l keeps it from answering programs whose socket is not
    under \c /run, so only programs run as root can ask it there.

    \differences
    This class is part of Nt only; Qt has no TSN support. With several ports, ptp4l answers for
    each and the first answer is used. On Zephyr (\c CONFIG_NET_GPTP) the status is read from the
    gPTP stack's data sets, for its first port: the grandmaster, the parent, the steps removed, the
    port's role, its peer delay and rate ratio. Zephyr does not keep the offset from the master, so
    offsetFromMaster is 0 there and Status::isSynchronized() follows the port's role alone.
    serverPath() and domainNumber() are not used.
    \enddifferences

    \sa QTsnMonitor, QTsnClock
*/

/*!
    \enum QTsnTimeSync::PortState

    The state of the PTP port, as IEEE 1588 numbers it.

    \value UnknownState The state is not known.
    \value Initializing The port is starting.
    \value Faulty The port has failed.
    \value Disabled The port is turned off.
    \value Listening The port waits for announce messages.
    \value PreMaster The port is about to become master.
    \value Master The port gives time to its link: this station is the grandmaster or a bridge towards others.
    \value Passive The port neither gives nor takes time, as another path is better.
    \value Uncalibrated The port has found a master and is converging on it.
    \value Slave The port follows the master: the clock is synchronised.
*/

/*!
    \class QTsnTimeSync::Status
    \inmodule NtTsn
    \brief What the gPTP daemon reports, as QTsnTimeSync::status() reads it.
*/

/*!
    \variable QTsnTimeSync::Status::valid
    Whether the daemon answered; the other members mean nothing otherwise.
*/

/*!
    \variable QTsnTimeSync::Status::grandmasterPresent
    Whether the daemon follows a grandmaster other than its own clock.
*/

/*!
    \variable QTsnTimeSync::Status::portState
    The state of the port.
*/

/*!
    \variable QTsnTimeSync::Status::grandmasterIdentity
    The clock identity of the grandmaster, its eight bytes as a number, or 0 if not known.
*/

/*!
    \variable QTsnTimeSync::Status::parentIdentity
    The clock identity of the master the port follows, which is the grandmaster or a bridge
    between, or 0 if not known.
*/

/*!
    \variable QTsnTimeSync::Status::grandmasterPriority1
    The grandmaster's priority1, or -1 if not known.
*/

/*!
    \variable QTsnTimeSync::Status::grandmasterPriority2
    The grandmaster's priority2, or -1 if not known.
*/

/*!
    \variable QTsnTimeSync::Status::grandmasterClockClass
    The grandmaster's clock class (6 locked to GPS, 248 free-running), or -1 if not known.
*/

/*!
    \variable QTsnTimeSync::Status::stepsRemoved
    How many bridges are between this station and the grandmaster, or -1 if not known.
*/

/*!
    \variable QTsnTimeSync::Status::offsetFromMaster
    The offset of the clock from its master in nanoseconds, as last measured.
*/

/*!
    \variable QTsnTimeSync::Status::meanPathDelay
    The mean delay of the path to the master in nanoseconds.
*/

/*!
    \variable QTsnTimeSync::Status::peerMeanPathDelay
    The mean delay of the link to the neighbour in nanoseconds, measured with the peer-to-peer
    mechanism of gPTP.
*/

/*!
    \variable QTsnTimeSync::Status::rateRatio
    The ratio of the grandmaster's frequency to the local clock's, 1.0 when they agree.
*/

/*!
    \variable QTsnTimeSync::Status::ingressTime
    When the last synchronisation message arrived, in nanoseconds by the local clock, or -1.
*/

/*!
    Returns \c true if the status is valid, the port follows a master (or is the grandmaster's own
    port), and the offset from the master is at most \a threshold nanoseconds either way.
*/
bool QTsnTimeSync::Status::isSynchronized(qint64 threshold) const {
    if (!valid)
        return false;
    if (portState == Master && !grandmasterPresent)
        return true; // this station is the grandmaster
    return portState == Slave && offsetFromMaster <= threshold && offsetFromMaster >= -threshold;
}

/*!
    Constructs an object that asks ptp4l at \c /var/run/ptp4l, or at its read-only socket
    \c /var/run/ptp4lro if the first refuses the program, in domain 0.
*/
QTsnTimeSync::QTsnTimeSync() : m_serverPath(QStringLiteral("/var/run/ptp4l")) {}

/*!
    Returns the path of ptp4l's management socket.
*/
QString QTsnTimeSync::serverPath() const { return m_serverPath; }

/*!
    Asks ptp4l at \a path, the \c uds_address or \c uds_ro_address of its configuration.
*/
void QTsnTimeSync::setServerPath(const QString &path) { m_serverPath = path; }

/*!
    Returns the PTP domain number of the requests.
*/
int QTsnTimeSync::domainNumber() const { return m_domain; }

/*!
    Sets the PTP domain number of the requests to \a domain, 0 to 255; it must be ptp4l's.
*/
void QTsnTimeSync::setDomainNumber(int domain) { m_domain = qBound(0, domain, 255); }

/*!
    Returns how long, in milliseconds, each request waits for its answer.
*/
int QTsnTimeSync::timeout() const { return m_timeout; }

/*!
    Makes each request wait \a msecs milliseconds for its answer. status() makes up to five requests, one of
    them again with the other \c transportSpecific.
*/
void QTsnTimeSync::setTimeout(int msecs) { m_timeout = qMax(0, msecs); }

/*!
    Asks the daemon for its status. If it does not answer, the status is not valid and
    errorString() says why. It blocks for up to five times timeout(), ten if it asks the read-only
    socket too.
*/
QTsnTimeSync::Status QTsnTimeSync::status() {
    m_errorString.clear();
    Status s;
    if (!QtTsnPrivate::queryTimeSync(m_serverPath, m_domain, m_timeout, &s, &m_errorString))
        s.valid = false;
    return s;
}

/*!
    Returns a description of the last error, or an empty string.
*/
QString QTsnTimeSync::errorString() const { return m_errorString; }

/*!
    Returns \a identity as PTP tools write a clock identity: eight hexadecimal bytes, such as
    \c 001b21.fffe.0a1b2c.
*/
QString QTsnTimeSync::clockIdentityText(quint64 identity) {
    const QString hex = QStringLiteral("%1").arg(identity, 16, 16, QLatin1Char('0'));
    return hex.left(6) + QLatin1Char('.') + hex.mid(6, 4) + QLatin1Char('.') + hex.mid(10);
}
