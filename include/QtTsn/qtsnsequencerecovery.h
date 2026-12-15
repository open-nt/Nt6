// MIT License - see LICENSE
#pragma once

#include <QtCore/qglobal.h>

class QTsnSequenceRecovery {
public:
    enum Algorithm { VectorAlgorithm, MatchAlgorithm };

    static constexpr int MaximumHistoryLength = 64;

    explicit QTsnSequenceRecovery(Algorithm algorithm = VectorAlgorithm, int historyLength = 32);

    Algorithm algorithm() const;
    void setAlgorithm(Algorithm algorithm);
    int historyLength() const;
    void setHistoryLength(int length);
    qint64 resetTimeout() const;
    void setResetTimeout(qint64 nanoseconds);

    bool accept(quint16 sequenceNumber, qint64 now = -1);
    void reset();

    bool isTakingAny() const;
    quint16 recoverySequenceNumber() const;

    quint64 passedPackets() const;
    quint64 discardedPackets() const;
    quint64 outOfOrderPackets() const;
    quint64 roguePackets() const;
    quint64 lostPackets() const;
    quint64 resets() const;
    void clearCounters();

private:
    quint64 m_history = 0;
    quint64 m_passed = 0;
    quint64 m_discarded = 0;
    quint64 m_outOfOrder = 0;
    quint64 m_rogue = 0;
    quint64 m_lost = 0;
    quint64 m_resets = 0;
    qint64 m_resetTimeout = 0;
    qint64 m_lastPass = -1;
    Algorithm m_algorithm;
    int m_historyLength;
    int m_span = 0;
    quint16 m_recovery = 0;
    bool m_takeAny = true;
};
