// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtTsn/qtsnstream.h>

class QTsnCreditShaper {
public:
    QTsnCreditShaper() = default;
    QTsnCreditShaper(qint64 idleSlope, qint64 sendSlope, qint64 hiCredit, qint64 loCredit);

    static QTsnCreditShaper forStreams(const QList<QTsnStream> &streams, qint64 linkSpeed,
                                       int maxInterferenceSize = 1522);

    qint64 idleSlope() const;
    void setIdleSlope(qint64 kbitsPerSecond);
    qint64 sendSlope() const;
    void setSendSlope(qint64 kbitsPerSecond);
    qint64 hiCredit() const;
    void setHiCredit(qint64 bytes);
    qint64 loCredit() const;
    void setLoCredit(qint64 bytes);
    bool isOffloaded() const;
    void setOffloaded(bool offload);

    bool isValid() const;

    friend bool operator==(const QTsnCreditShaper &a, const QTsnCreditShaper &b) noexcept {
        return a.m_idleSlope == b.m_idleSlope && a.m_sendSlope == b.m_sendSlope && a.m_hiCredit == b.m_hiCredit &&
               a.m_loCredit == b.m_loCredit && a.m_offload == b.m_offload;
    }
    friend bool operator!=(const QTsnCreditShaper &a, const QTsnCreditShaper &b) noexcept { return !(a == b); }

private:
    qint64 m_idleSlope = 0;
    qint64 m_sendSlope = 0;
    qint64 m_hiCredit = 0;
    qint64 m_loCredit = 0;
    bool m_offload = false;
};
