// Made by nttsnplanner from the planner's test. Export it again after changing the plan.
//
// The TSN configuration of eth1, built in code for a device that does not read JSON:
//
//     QTsnInterface nic(QStringLiteral("eth1"));
//     if (!nic.apply(richTsnConfiguration()))
//         qWarning() << nic.errorString();
#pragma once

#include <QtTsn/qtsnconfiguration.h>

inline QTsnConfiguration richTsnConfiguration() {
    QTsnConfiguration c;
    c.setInterfaceName(QStringLiteral("eth1"));
    c.setTrafficClassCount(3);
    c.setPriorityMap({2, 2, 2, 0, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2});
    c.setQueues({{1, 0}, {1, 1}, {2, 2}});
    c.setOffload(QTsnConfiguration::FullOffload);
    QTsnSchedule schedule;
    schedule.setBaseTime(Q_INT64_C(1765750000000000123));
    schedule.setCycleTime(1000000);
    schedule.setCycleTimeExtension(5000);
    schedule.appendEntry(0x1, 100000, QTsnSchedule::SetAndHold);
    schedule.appendEntry(0x2, 300000, QTsnSchedule::SetAndRelease);
    schedule.appendEntry(0x4, 600000);
    c.setSchedule(schedule);
    c.setLaunchTimes({{0, 150000, true, true}});
    {
        QTsnCreditShaper shaper(184576, -815424, 281, -1176);
        shaper.setOffloaded(true);
        c.setCreditShaper(1, shaper);
    }
    QTsnConfiguration::FramePreemption preemption;
    preemption.enabled = true;
    preemption.verify = false;
    preemption.verifyTime = 20;
    preemption.minimumFragmentSize = 188;
    preemption.preemptibleClasses = {2};
    c.setFramePreemption(preemption);
    QList<QTsnStream> streams;
    {
        QTsnStream s(QStringLiteral("control \"loop\" \\ 1"), QHostAddress(QStringLiteral("239.0.0.1")), 7000, 3, 1000000, 128);
        s.setMaxLatency(250000);
        streams.append(s);
    }
    {
        QTsnStream s(QStringLiteral("vidéo"), QHostAddress(QStringLiteral("239.0.0.10")), 5004, 4, 125000, 1400);
        s.setRole(QTsnStream::Listener);
        s.setVlanId(3);
        s.setFramesPerPeriod(2);
        streams.append(s);
    }
    c.setStreams(streams);
    return c;
}
