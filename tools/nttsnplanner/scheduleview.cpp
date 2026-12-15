// MIT License - see LICENSE
#include "scheduleview.h"

#include "planner.h"

#include <QtGui/qevent.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qpainter.h>
#include <QtWidgets/qtooltip.h>

namespace NtTsnPlannerApp {

namespace {

constexpr double LabelWidth = 150;
constexpr double TopMargin = 46; // the entry strip and the time axis
constexpr double BottomMargin = 26;
constexpr double RightMargin = 16;
constexpr double BoundaryReach = 5; // pixels either side of a boundary that grab it

} // namespace

ScheduleView::ScheduleView(QWidget *parent) : QWidget(parent) {
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

void ScheduleView::setConfiguration(const QTsnConfiguration &configuration, qint64 linkSpeed) {
    m_configuration = configuration;
    m_linkSpeed = linkSpeed;
    if (m_selected >= m_configuration.schedule().entries().size())
        m_selected = -1;
    updateGeometry();
    update();
}

void ScheduleView::setSelectedEntry(int index) {
    if (m_selected == index)
        return;
    m_selected = index;
    update();
}

QColor ScheduleView::classColor(int trafficClass) {
    // Distinct hues that read on light and dark backgrounds; class 0, usually control, is the warm one.
    static const QColor colors[] = {QColor(0xd9, 0x77, 0x06), QColor(0x25, 0x63, 0xeb), QColor(0x05, 0x96, 0x69),
                                    QColor(0x7c, 0x3a, 0xed), QColor(0xdb, 0x27, 0x77), QColor(0x08, 0x91, 0xb2),
                                    QColor(0x65, 0xa3, 0x0d), QColor(0x6b, 0x72, 0x80)};
    return colors[static_cast<std::size_t>(trafficClass) % (sizeof colors / sizeof colors[0])];
}

int ScheduleView::rowCount() const { return qMax(1, m_configuration.trafficClassCount()); }

double ScheduleView::rowHeight() const {
    const double available = height() - TopMargin - BottomMargin;
    return qBound(22.0, available / rowCount(), 44.0);
}

QRectF ScheduleView::timeArea() const {
    return QRectF(LabelWidth, TopMargin, qMax(10.0, width() - LabelWidth - RightMargin), rowHeight() * rowCount());
}

double ScheduleView::xForTime(qint64 time) const {
    const qint64 cycle = m_configuration.schedule().effectiveCycleTime();
    const QRectF area = timeArea();
    if (cycle <= 0)
        return area.left();
    return area.left() + area.width() * static_cast<double>(time) / static_cast<double>(cycle);
}

qint64 ScheduleView::timeForX(double x) const {
    const qint64 cycle = m_configuration.schedule().effectiveCycleTime();
    const QRectF area = timeArea();
    if (cycle <= 0 || area.width() <= 0)
        return 0;
    return static_cast<qint64>((x - area.left()) / area.width() * static_cast<double>(cycle));
}

int ScheduleView::boundaryAt(double x) const {
    const QList<QTsnSchedule::Entry> entries = m_configuration.schedule().entries();
    qint64 at = 0;
    for (qsizetype i = 0; i + 1 < entries.size(); ++i) {
        at += entries.at(i).interval;
        if (qAbs(xForTime(at) - x) <= BoundaryReach)
            return static_cast<int>(i);
    }
    return -1;
}

int ScheduleView::entryAt(double x) const {
    const QList<QTsnSchedule::Entry> entries = m_configuration.schedule().entries();
    const qint64 t = timeForX(x);
    const qint64 cycle = m_configuration.schedule().effectiveCycleTime();
    if (t < 0 || t >= cycle)
        return -1;
    qint64 at = 0;
    for (qsizetype i = 0; i < entries.size(); ++i) {
        const bool last = i == entries.size() - 1;
        const qint64 end = last ? cycle : at + entries.at(i).interval;
        if (t < end)
            return static_cast<int>(i);
        at = end;
    }
    return -1;
}

QSize ScheduleView::sizeHint() const {
    return QSize(900, static_cast<int>(TopMargin + BottomMargin + 34 * rowCount()));
}

QSize ScheduleView::minimumSizeHint() const {
    return QSize(400, static_cast<int>(TopMargin + BottomMargin + 22 * rowCount()));
}

void ScheduleView::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QPalette pal = palette();
    p.fillRect(rect(), pal.color(QPalette::Base));
    const QTsnSchedule schedule = m_configuration.schedule();
    const QRectF area = timeArea();
    const double rowH = rowHeight();
    const QFontMetrics fm(font());
    const QColor text = pal.color(QPalette::Text);
    QColor faint = text;
    faint.setAlphaF(0.55F);

    if (schedule.isEmpty()) {
        p.setPen(faint);
        p.drawText(rect(), Qt::AlignCenter,
                   QStringLiteral(
                       "No schedule: add entries, or size one from the streams with Schedule ▸ Size from Streams."));
        return;
    }

    const qint64 cycle = schedule.effectiveCycleTime();
    const QList<QTsnSchedule::Entry> entries = schedule.entries();

    // The entry strip: one cell for each entry, with its number and length.
    qint64 at = 0;
    for (qsizetype i = 0; i < entries.size(); ++i) {
        const bool last = i == entries.size() - 1;
        const qint64 end = last ? cycle : at + entries.at(i).interval;
        const QRectF cell(xForTime(at), 4, xForTime(end) - xForTime(at), 20);
        QColor fill = pal.color(QPalette::AlternateBase);
        if (i == m_selected)
            fill = pal.color(QPalette::Highlight);
        p.fillRect(cell.adjusted(0.5, 0, -0.5, 0), fill);
        p.setPen(i == m_selected ? pal.color(QPalette::HighlightedText) : text);
        const QString label = QStringLiteral("%1 · %2").arg(i + 1).arg(formatDuration(end - at));
        if (fm.horizontalAdvance(label) + 6 < cell.width())
            p.drawText(cell, Qt::AlignCenter, label);
        else if (fm.horizontalAdvance(QString::number(i + 1)) + 4 < cell.width())
            p.drawText(cell, Qt::AlignCenter, QString::number(i + 1));
        at = end;
    }

    // The rows: the label, the closed lane and the open windows.
    for (int tc = 0; tc < rowCount(); ++tc) {
        const QRectF row(area.left(), area.top() + tc * rowH, area.width(), rowH);
        const QRectF lane = row.adjusted(0, 4, 0, -4);
        p.fillRect(lane, pal.color(QPalette::AlternateBase));
        p.setPen(text);
        const qint64 demand = classDemand(m_configuration, tc, cycle, m_linkSpeed);
        const QList<std::pair<qint64, qint64>> open = windows(schedule, tc);
        qint64 openTime = 0;
        for (const std::pair<qint64, qint64> &w : open)
            openTime += w.second - w.first;
        p.drawText(QRectF(8, row.top(), LabelWidth - 14, rowH), Qt::AlignVCenter | Qt::AlignLeft,
                   QStringLiteral("Class %1").arg(tc));
        const QColor color = classColor(tc);
        for (const std::pair<qint64, qint64> &w : open) {
            const QRectF block(xForTime(w.first), lane.top(), xForTime(w.second) - xForTime(w.first), lane.height());
            QColor light = color;
            light.setAlphaF(0.35F);
            p.fillRect(block, light);
            // The part of the window that the class's frames fill, spread over its windows.
            if (demand > 0 && openTime > 0) {
                const double share = qMin(1.0, static_cast<double>(demand) / static_cast<double>(openTime));
                p.fillRect(QRectF(block.left(), block.top(), block.width() * share, block.height()), color);
            }
        }
        if (demand > 0) {
            const QString use = openTime > 0 ? QStringLiteral("%1%").arg(qRound(100.0 * static_cast<double>(demand) /
                                                                                static_cast<double>(openTime)))
                                             : QStringLiteral("no window");
            p.setPen(faint);
            p.drawText(QRectF(8, row.top(), LabelWidth - 14, rowH), Qt::AlignVCenter | Qt::AlignRight, use);
        }
    }

    // The boundaries between entries, and the time axis.
    at = 0;
    QPen line(text);
    line.setWidthF(1);
    for (qsizetype i = 0; i + 1 < entries.size(); ++i) {
        at += entries.at(i).interval;
        const double x = xForTime(at);
        line.setColor(i == m_dragging ? pal.color(QPalette::Highlight) : faint);
        line.setWidthF(i == m_dragging ? 2.5 : 1);
        p.setPen(line);
        p.drawLine(QPointF(x, 26), QPointF(x, area.bottom()));
    }
    p.setPen(faint);
    p.drawLine(QPointF(area.left(), area.bottom() + 2), QPointF(area.right(), area.bottom() + 2));
    for (int i = 0; i <= 4; ++i) {
        const qint64 t = cycle * i / 4;
        const double x = xForTime(t);
        p.drawLine(QPointF(x, area.bottom() + 2), QPointF(x, area.bottom() + 6));
        const QString s = formatDuration(t);
        const double w = fm.horizontalAdvance(s);
        const double left = i == 0 ? x : (i == 4 ? x - w : x - w / 2);
        p.drawText(QPointF(left, area.bottom() + 6 + fm.ascent()), s);
    }
    p.drawText(QRectF(8, TopMargin - 20, LabelWidth, 18), Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("Cycle %1").arg(formatDuration(cycle)));
}

void ScheduleView::mousePressEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton)
        return;
    const double x = event->position().x();
    const int boundary = boundaryAt(x);
    if (boundary >= 0) {
        m_dragging = boundary;
        m_dragOrigin = timeForX(x);
        update();
        return;
    }
    const int entry = entryAt(x);
    if (entry >= 0) {
        setSelectedEntry(entry);
        emit entrySelected(entry);
    }
}

void ScheduleView::mouseMoveEvent(QMouseEvent *event) {
    const double x = event->position().x();
    if (m_dragging >= 0) {
        const qint64 t = timeForX(x);
        // Whole microseconds, as people plan them.
        const qint64 delta = (t - m_dragOrigin) / 1000 * 1000;
        if (delta != 0) {
            QTsnSchedule schedule = m_configuration.schedule();
            const qint64 moved = moveBoundary(&schedule, m_dragging, delta);
            if (moved != 0) {
                m_dragOrigin += moved;
                m_configuration.setSchedule(schedule);
                update();
                emit scheduleEdited();
            }
        }
        return;
    }
    const int boundary = boundaryAt(x);
    setCursor(boundary >= 0 ? Qt::SizeHorCursor : Qt::ArrowCursor);
    const int entry = entryAt(x);
    if (entry >= 0) {
        const QTsnSchedule::Entry e = m_configuration.schedule().entries().at(entry);
        QStringList open;
        for (int tc = 0; tc < m_configuration.trafficClassCount() && tc < 32; ++tc)
            if (e.gateMask & (1U << tc))
                open << QString::number(tc);
        setToolTip(QStringLiteral("Entry %1: %2, classes %3 open")
                       .arg(entry + 1)
                       .arg(formatDuration(e.interval),
                            open.isEmpty() ? QStringLiteral("none") : open.join(QLatin1String(", "))));
    } else {
        setToolTip(QString());
    }
}

void ScheduleView::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton && m_dragging >= 0) {
        m_dragging = -1;
        update();
    }
}

} // namespace NtTsnPlannerApp
