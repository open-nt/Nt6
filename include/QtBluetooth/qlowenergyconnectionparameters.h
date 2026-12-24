// MIT License - see LICENSE
#pragma once

#include <QtCore/qmetatype.h>

class QLowEnergyConnectionParameters {
public:
    QLowEnergyConnectionParameters() = default;

    void setIntervalRange(double minimum, double maximum);
    double minimumInterval() const { return m_minimumInterval; }
    double maximumInterval() const { return m_maximumInterval; }

    void setLatency(int latency) { m_latency = latency; }
    int latency() const { return m_latency; }

    void setSupervisionTimeout(int timeout) { m_supervisionTimeout = timeout; }
    int supervisionTimeout() const { return m_supervisionTimeout; }

    friend bool operator==(const QLowEnergyConnectionParameters &a, const QLowEnergyConnectionParameters &b) {
        return a.m_minimumInterval == b.m_minimumInterval && a.m_maximumInterval == b.m_maximumInterval &&
               a.m_latency == b.m_latency && a.m_supervisionTimeout == b.m_supervisionTimeout;
    }
    friend bool operator!=(const QLowEnergyConnectionParameters &a, const QLowEnergyConnectionParameters &b) {
        return !(a == b);
    }

private:
    double m_minimumInterval = 7.5;
    double m_maximumInterval = 4000;
    int m_latency = 0;
    int m_supervisionTimeout = 32000;
};

Q_DECLARE_METATYPE(QLowEnergyConnectionParameters)
