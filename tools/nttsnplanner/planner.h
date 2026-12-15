// MIT License - see LICENSE
//
// The arithmetic of nttsnplanner, apart from its window: how long each traffic class needs its gate open in a cycle,
// a schedule sized from the streams, moving the boundary between two entries, and warnings that validate() does not
// give (a stream that may wait for its window longer than its latency allows).
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtTsn/qtsnconfiguration.h>

namespace NtTsnPlannerApp {

// The time a full-size frame of another class takes on the link (1522 bytes and the Ethernet overhead): a window
// needs this much more, as a guard band, unless frame preemption cuts it short.
qint64 guardBand(qint64 linkSpeed);
// The time the longest piece of a preempted frame takes, with fragments of at least `minimumFragmentSize` bytes: the
// fragment itself, its check sequence, the 63 bytes that may be too few to split off, the preamble and the gap.
qint64 preemptionGuardBand(qint64 linkSpeed, int minimumFragmentSize);
// The guard band before a window of `trafficClass`: preemptionGuardBand() when frame preemption is on, the class is
// express and every class that carries no streams (the ones that may be sending when the window opens) is
// preemptible; otherwise guardBand().
qint64 guardBand(const QTsnConfiguration &configuration, int trafficClass, qint64 linkSpeed);

// The time, in nanoseconds, that the streams of `trafficClass` need on the link in each cycle of `cycle`.
qint64 classDemand(const QTsnConfiguration &configuration, int trafficClass, qint64 cycle, qint64 linkSpeed);

// The traffic classes that carry streams, in order.
QList<int> scheduledClasses(const QTsnConfiguration &configuration);

// A schedule of `cycle` nanoseconds with one window for each class that carries streams, sized to its demand plus a
// guard band and rounded up to a microsecond, and the rest of the cycle for the other classes. Returns an empty
// schedule and sets `error` if the windows do not fit.
QTsnSchedule sizedSchedule(const QTsnConfiguration &configuration, qint64 cycle, qint64 linkSpeed, QString *error);

// Moves the boundary after entry `index` by `delta` nanoseconds: entry `index` grows and the next one shrinks, or the
// other way round. Neither is left shorter than `minimum`. Returns the delta that was applied.
qint64 moveBoundary(QTsnSchedule *schedule, int index, qint64 delta, qint64 minimum = 1000);

// Where in each cycle the gate of `trafficClass` opens: the start of each window, in nanoseconds from the start of
// the cycle, with windows that run on across entries joined.
QList<std::pair<qint64, qint64>> windows(const QTsnSchedule &schedule, int trafficClass);

// Problems that validate() does not report: streams whose class has no window, streams with more than one frame a
// cycle that may wait between windows longer than their maximum latency, and windows too short for their frames and a
// guard band.
QStringList plannerWarnings(const QTsnConfiguration &configuration, qint64 linkSpeed);

// The name of the function that cppHeader() writes for the plan saved as `fileName`: "vehicle-eth0.json" gives
// vehicleEth0TsnConfiguration, and no name gives tsnConfiguration.
QString cppFunctionName(const QString &fileName);
// A C++ header with an inline function `function` that builds `configuration` with QTsnConfiguration's setters, for a
// device that does not read JSON. `source` names the plan in the header's comment.
QString cppHeader(const QTsnConfiguration &configuration, const QString &function, const QString &source);
// "1.25 ms", "300 µs", "750 ns": a duration as people read it.
QString formatDuration(qint64 nanoseconds);

} // namespace NtTsnPlannerApp
