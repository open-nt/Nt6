// MIT License - see LICENSE
#pragma once

#include <QtCore/qstring.h>

class QTsnTimeSync {
public:
    enum PortState {
        UnknownState,
        Initializing,
        Faulty,
        Disabled,
        Listening,
        PreMaster,
        Master,
        Passive,
        Uncalibrated,
        Slave
    };

    struct Status {
        bool valid = false;
        bool grandmasterPresent = false;
        PortState portState = UnknownState;
        quint64 grandmasterIdentity = 0;
        quint64 parentIdentity = 0;
        int grandmasterPriority1 = -1;
        int grandmasterPriority2 = -1;
        int grandmasterClockClass = -1;
        int stepsRemoved = -1;
        qint64 offsetFromMaster = 0;
        qint64 meanPathDelay = 0;
        qint64 peerMeanPathDelay = 0;
        double rateRatio = 1.0;
        qint64 ingressTime = -1;

        bool isSynchronized(qint64 threshold = 1000) const;
    };

    QTsnTimeSync();

    QString serverPath() const;
    void setServerPath(const QString &path);
    int domainNumber() const;
    void setDomainNumber(int domain);
    int timeout() const;
    void setTimeout(int msecs);

    Status status();
    QString errorString() const;

    static QString clockIdentityText(quint64 identity);

private:
    QString m_serverPath;
    QString m_errorString;
    int m_domain = 0;
    int m_timeout = 200;
};
