// MIT License - see LICENSE
#include <QtTsn/qtsncreditshaper.h>

/*!
    \class QTsnCreditShaper
    \brief The QTsnCreditShaper class holds the parameters of a credit-based shaper (IEEE 802.1Qav).
    \since 6.3

    A credit-based shaper spreads the frames of a traffic class out, so that a burst of audio or
    video cannot hold the link for longer than its share. The class gains credit at the idle slope
    while it waits and spends it at the send slope while it sends; it sends only with credit of zero
    or more. forStreams() works the four parameters out from the streams of the class, as Annex L of
    IEEE 802.1Q does:

    \code
    QTsnCreditShaper shaper = QTsnCreditShaper::forStreams({video, audio}, 1000);   // a gigabit link
    configuration.setCreditShaper(1, shaper);                                       // on traffic class 1
    \endcode

    QTsnInterface::apply() installs it as a Linux \c cbs qdisc on the queues of the class.

    \differences
    This class is part of Nt only; Qt has no TSN support. Slopes are in kilobits per second and
    credits in bytes, the units of tc-cbs(8).
    \enddifferences

    \sa QTsnStream, QTsnConfiguration
*/

/*!
    \fn QTsnCreditShaper::QTsnCreditShaper()

    Constructs a shaper with all parameters 0, which is not valid.
*/

/*!
    Constructs a shaper with \a idleSlope and \a sendSlope in kilobits per second and \a hiCredit and
    \a loCredit in bytes.
*/
QTsnCreditShaper::QTsnCreditShaper(qint64 idleSlope, qint64 sendSlope, qint64 hiCredit, qint64 loCredit)
    : m_idleSlope(idleSlope), m_sendSlope(sendSlope), m_hiCredit(hiCredit), m_loCredit(loCredit) {}

/*!
    Returns a shaper for a traffic class that carries \a streams on a link of \a linkSpeed megabits
    per second, where the longest frame of another class that can delay this one is
    \a maxInterferenceSize bytes. The idle slope is the sum of the bandwidths of the streams; the
    other parameters follow from it. Returns a shaper that is not valid if the streams need more
    than the link has.
*/
QTsnCreditShaper QTsnCreditShaper::forStreams(const QList<QTsnStream> &streams, qint64 linkSpeed,
                                              int maxInterferenceSize) {
    qint64 bits = 0;
    int maxFrame = 0;
    for (const QTsnStream &s : streams) {
        bits += s.bandwidth();
        maxFrame = qMax(maxFrame, s.maxFrameSize() + QTsnStream::EthernetOverhead);
    }
    const qint64 port = linkSpeed * 1000; // kbit/s
    const qint64 idle = (bits + 999) / 1000;
    if (port <= 0 || idle <= 0 || idle >= port)
        return QTsnCreditShaper();
    const qint64 send = idle - port;
    const qint64 hi = (static_cast<qint64>(maxInterferenceSize) * idle + port - 1) / port;
    const qint64 lo = -((static_cast<qint64>(maxFrame) * -send + port - 1) / port);
    return QTsnCreditShaper(idle, send, hi, lo);
}

/*!
    Returns the rate at which credit grows while frames wait, in kilobits per second: the bandwidth
    the class reserves.
*/
qint64 QTsnCreditShaper::idleSlope() const { return m_idleSlope; }

/*!
    Sets the idle slope to \a kbitsPerSecond.
*/
void QTsnCreditShaper::setIdleSlope(qint64 kbitsPerSecond) { m_idleSlope = kbitsPerSecond; }

/*!
    Returns the rate at which credit falls while a frame is sent, in kilobits per second: the idle
    slope less the speed of the link, so it is negative.
*/
qint64 QTsnCreditShaper::sendSlope() const { return m_sendSlope; }

/*!
    Sets the send slope to \a kbitsPerSecond.
*/
void QTsnCreditShaper::setSendSlope(qint64 kbitsPerSecond) { m_sendSlope = kbitsPerSecond; }

/*!
    Returns the most credit the class can gain, in bytes.
*/
qint64 QTsnCreditShaper::hiCredit() const { return m_hiCredit; }

/*!
    Sets the most credit the class can gain to \a bytes.
*/
void QTsnCreditShaper::setHiCredit(qint64 bytes) { m_hiCredit = bytes; }

/*!
    Returns the least credit the class can have, in bytes; it is negative.
*/
qint64 QTsnCreditShaper::loCredit() const { return m_loCredit; }

/*!
    Sets the least credit the class can have to \a bytes.
*/
void QTsnCreditShaper::setLoCredit(qint64 bytes) { m_loCredit = bytes; }

/*!
    Returns \c true if the network interface does the shaping, rather than the kernel.
*/
bool QTsnCreditShaper::isOffloaded() const { return m_offload; }

/*!
    Sets whether the network interface does the shaping to \a offload. The driver must support it.
*/
void QTsnCreditShaper::setOffloaded(bool offload) { m_offload = offload; }

/*!
    Returns \c true if the idle slope and high credit are positive and the send slope and low credit
    negative, and all four fit the 32-bit fields of the kernel.
*/
bool QTsnCreditShaper::isValid() const {
    const qint64 limit = 0x7fffffff;
    return m_idleSlope > 0 && m_idleSlope <= limit && m_sendSlope < 0 && m_sendSlope >= -limit && m_hiCredit > 0 &&
           m_hiCredit <= limit && m_loCredit < 0 && m_loCredit >= -limit;
}
