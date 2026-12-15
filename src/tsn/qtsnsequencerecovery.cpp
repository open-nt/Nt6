// MIT License - see LICENSE
#include <QtTsn/qtsnsequencerecovery.h>

/*!
    \class QTsnSequenceRecovery
    \brief The QTsnSequenceRecovery class removes the duplicates that redundant paths deliver (IEEE 802.1CB).
    \since 6.3

    Frame replication and elimination for reliability (FRER) sends each frame of a stream over two
    or more disjoint paths, numbered with the same sequence number, so that the loss of one path
    loses nothing. The receiver passes the first copy of each number and discards the rest:
    QTsnSequenceRecovery is that decision, the sequence recovery function of IEEE 802.1CB.

    \code
    QTsnSequenceRecovery recovery;                 // the vector algorithm, 32 numbers of history
    recovery.setResetTimeout(100000000);           // start again after 100 ms without a frame
    if (recovery.accept(sequenceNumber, clock.now()))
        handle(payload);                           // the first copy; later copies are refused
    \endcode

    The vector algorithm keeps a window of the last historyLength() numbers and passes each number
    in it once, in whatever order the paths deliver them; a number too far from the window is a
    rogue packet and is discarded. The match algorithm only refuses a number equal to the last one
    passed, which suits streams that never reorder. When resetTimeout() passes with nothing passed,
    the function takes any number again, as after a restart of the talker.

    QTsnRedundantUdpSocket replicates and eliminates datagrams with it. Nothing is allocated, so it
    can be used in the real-time loop. Sequence numbers are 16 bits and wrap.

    \differences
    This class is part of Nt only; Qt has no TSN support. The counters are those of the
    \c frerCpsSeqRcvy managed objects of IEEE 802.1CB. The history is at most 64 numbers long, and
    latent error detection is not done.
    \enddifferences

    \sa QTsnRedundantUdpSocket
*/

/*!
    \enum QTsnSequenceRecovery::Algorithm

    How the sequence recovery function decides.

    \value VectorAlgorithm Pass each number in the history window once, in any order.
    \value MatchAlgorithm Discard a number only if it is the one last passed.
*/

/*!
    \variable QTsnSequenceRecovery::MaximumHistoryLength
    The longest history, in sequence numbers.
*/

/*!
    Constructs a sequence recovery function with \a algorithm and a history of \a historyLength
    sequence numbers, which takes any number first.
*/
QTsnSequenceRecovery::QTsnSequenceRecovery(Algorithm algorithm, int historyLength)
    : m_algorithm(algorithm), m_historyLength(qBound(1, historyLength, MaximumHistoryLength)) {}

/*!
    Returns the algorithm.
*/
QTsnSequenceRecovery::Algorithm QTsnSequenceRecovery::algorithm() const { return m_algorithm; }

/*!
    Sets the algorithm to \a algorithm and takes any number next.
*/
void QTsnSequenceRecovery::setAlgorithm(Algorithm algorithm) {
    m_algorithm = algorithm;
    reset();
}

/*!
    Returns how many sequence numbers the vector algorithm remembers.
*/
int QTsnSequenceRecovery::historyLength() const { return m_historyLength; }

/*!
    Sets the history to \a length sequence numbers, from 1 to MaximumHistoryLength, and takes any
    number next. A longer history allows more reordering between the paths; numbers further apart
    than the history are rogue.
*/
void QTsnSequenceRecovery::setHistoryLength(int length) {
    m_historyLength = qBound(1, length, MaximumHistoryLength);
    reset();
}

/*!
    Returns how long, in nanoseconds, the function waits without passing anything before it takes
    any number again, or 0 if it never does.
*/
qint64 QTsnSequenceRecovery::resetTimeout() const { return m_resetTimeout; }

/*!
    Sets the reset timeout to \a nanoseconds; 0 turns it off. The times given to accept() count it.
*/
void QTsnSequenceRecovery::setResetTimeout(qint64 nanoseconds) { m_resetTimeout = qMax<qint64>(0, nanoseconds); }

/*!
    Decides on a frame numbered \a sequenceNumber that arrived at \a now nanoseconds, by any clock,
    or at an unknown time if \a now is negative. Returns \c true if the frame is to be passed on and
    \c false if it is a duplicate or a rogue packet.
*/
bool QTsnSequenceRecovery::accept(quint16 sequenceNumber, qint64 now) {
    if (m_resetTimeout > 0 && now >= 0 && m_lastPass >= 0 && !m_takeAny && now - m_lastPass >= m_resetTimeout) {
        m_takeAny = true;
        ++m_resets;
    }
    auto pass = [&] {
        m_recovery = sequenceNumber;
        m_takeAny = false;
        if (now >= 0)
            m_lastPass = now;
        ++m_passed;
        return true;
    };
    if (m_takeAny) {
        m_history = 1;
        m_span = 1;
        return pass();
    }
    const int delta = static_cast<qint16>(static_cast<quint16>(sequenceNumber - m_recovery));
    if (m_algorithm == MatchAlgorithm) {
        if (delta == 0) {
            ++m_discarded;
            return false;
        }
        if (delta != 1)
            ++m_outOfOrder;
        return pass();
    }
    if (delta >= m_historyLength || -delta >= m_historyLength) {
        ++m_rogue;
        ++m_discarded;
        return false;
    }
    if (delta <= 0) {
        const quint64 bit = quint64(1) << -delta;
        if (m_history & bit) {
            ++m_discarded;
            return false;
        }
        m_history |= bit;
        ++m_outOfOrder;
        ++m_passed;
        if (now >= 0)
            m_lastPass = now;
        return true;
    }
    if (delta != 1)
        ++m_outOfOrder;
    const quint64 window = m_historyLength == 64 ? ~quint64(0) : (quint64(1) << m_historyLength) - 1;
    // Numbers that leave the window without having arrived are lost; positions before the first
    // number passed (m_span) were never expected.
    for (int i = 0; i < delta; ++i) {
        const int leaving = m_historyLength - 1 - i;
        if (leaving < m_span && !(m_history & (quint64(1) << leaving)))
            ++m_lost;
    }
    m_history = ((m_history << delta) | 1) & window;
    m_span = qMin(m_historyLength, m_span + delta);
    return pass();
}

/*!
    Forgets the history, so that the next frame is passed whatever its number. The counters stay.
*/
void QTsnSequenceRecovery::reset() {
    m_takeAny = true;
    m_history = 0;
    m_span = 0;
    m_lastPass = -1;
}

/*!
    Returns \c true if the next frame is passed whatever its number: at first, after reset(), and
    after the reset timeout.
*/
bool QTsnSequenceRecovery::isTakingAny() const { return m_takeAny; }

/*!
    Returns the highest sequence number passed, the edge of the history window.
*/
quint16 QTsnSequenceRecovery::recoverySequenceNumber() const { return m_recovery; }

/*!
    Returns how many frames were passed.
*/
quint64 QTsnSequenceRecovery::passedPackets() const { return m_passed; }

/*!
    Returns how many frames were discarded, duplicates and rogue packets together.
*/
quint64 QTsnSequenceRecovery::discardedPackets() const { return m_discarded; }

/*!
    Returns how many frames were passed out of order: not one more than the number before.
*/
quint64 QTsnSequenceRecovery::outOfOrderPackets() const { return m_outOfOrder; }

/*!
    Returns how many frames were discarded because their number was outside the history window.
*/
quint64 QTsnSequenceRecovery::roguePackets() const { return m_rogue; }

/*!
    Returns how many sequence numbers left the history window without any copy having arrived: the
    frames that every path lost.
*/
quint64 QTsnSequenceRecovery::lostPackets() const { return m_lost; }

/*!
    Returns how many times the reset timeout made the function take any number again.
*/
quint64 QTsnSequenceRecovery::resets() const { return m_resets; }

/*!
    Sets every counter to zero.
*/
void QTsnSequenceRecovery::clearCounters() { m_passed = m_discarded = m_outOfOrder = m_rogue = m_lost = m_resets = 0; }
