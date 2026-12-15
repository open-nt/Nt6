// MIT License - see LICENSE
#include "scheduleview.h"

#include "planner.h"

#include <QtGui/qevent.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qpainter.h>
#include <QtWidgets/qscrollbar.h>
#include <QtWidgets/qtooltip.h>

#include <cmath>

namespace NtTsnPlannerApp {

namespace {

constexpr double LabelWidth = 150;
constexpr double TopMargin = 46; // the entry strip and the time axis
constexpr double BottomMargin = 26;
constexpr double RightMargin = 16;
constexpr double BoundaryReach = 5; // pixels either side of a boundary that grab it
constexpr double ZoomStep = 1.5;    // one Zoom In
constexpr double MaxZoom = 10000;
constexpr double MinZoom = 0.25;        // zoomed out, the schedule repeats: four cycles across the view
constexpr qint64 MinVisibleSpan = 1000; // never show less than a microsecond across the view
constexpr int ScrollUnits = 1000000;    // the scroll bar's range is the cycle in this many steps

} // namespace

ScheduleView::ScheduleView(QWidget *parent) : QWidget(parent) {
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    setFocusPolicy(Qt::WheelFocus);
    m_scrollBar = new QScrollBar(Qt::Horizontal, this);
    m_scrollBar->hide();
    connect(m_scrollBar, &QScrollBar::valueChanged, this, [this](int value) {
        if (m_syncing)
            return;
        const qint64 cycle = m_configuration.schedule().effectiveCycleTime();
        setViewStart(static_cast<qint64>(static_cast<double>(value) / ScrollUnits * static_cast<double>(cycle)));
    });
}

double ScheduleView::minimumZoom() { return MinZoom; }

double ScheduleView::maximumZoom() const {
    const qint64 cycle = m_configuration.schedule().effectiveCycleTime();
    if (cycle <= MinVisibleSpan)
        return 1;
    return qMin(MaxZoom, static_cast<double>(cycle) / static_cast<double>(MinVisibleSpan));
}

qint64 ScheduleView::visibleSpan() const {
    const qint64 cycle = m_configuration.schedule().effectiveCycleTime();
    return qMax<qint64>(1, static_cast<qint64>(std::llround(static_cast<double>(cycle) / m_zoom)));
}

void ScheduleView::setZoom(double zoom, double anchorX) {
    zoom = qBound(MinZoom, zoom, maximumZoom());
    const QRectF area = timeArea();
    if (anchorX < area.left() || anchorX > area.right())
        anchorX = area.center().x();
    const qint64 anchorTime = timeForX(anchorX);
    const double fraction = area.width() > 0 ? (anchorX - area.left()) / area.width() : 0.5;
    const bool changed = !qFuzzyCompare(zoom, m_zoom);
    m_zoom = zoom;
    m_viewStart = anchorTime - static_cast<qint64>(fraction * static_cast<double>(visibleSpan()));
    clampView();
    syncScrollBar();
    update();
    if (changed)
        emit zoomChanged(m_zoom);
}

void ScheduleView::zoomIn() { setZoom(m_zoom * ZoomStep); }

void ScheduleView::zoomOut() { setZoom(m_zoom / ZoomStep); }

void ScheduleView::resetZoom() { setZoom(1); }

void ScheduleView::setViewStart(qint64 start) {
    if (m_viewStart == start)
        return;
    m_viewStart = start;
    clampView();
    syncScrollBar();
    update();
}

void ScheduleView::clampView() {
    const qint64 cycle = m_configuration.schedule().effectiveCycleTime();
    m_zoom = qBound(MinZoom, m_zoom, maximumZoom());
    m_viewStart = qBound<qint64>(0, m_viewStart, qMax<qint64>(0, cycle - visibleSpan()));
}

double ScheduleView::bottomMargin() const {
    return BottomMargin + (m_zoom > 1 ? m_scrollBar->sizeHint().height() + 2 : 0);
}

void ScheduleView::syncScrollBar() {
    const bool zoomed = m_zoom > 1;
    const qint64 cycle = m_configuration.schedule().effectiveCycleTime();
    if (zoomed && cycle > 0) {
        m_syncing = true;
        const int page = qMax(1, static_cast<int>(ScrollUnits / m_zoom));
        m_scrollBar->setRange(0, ScrollUnits - page);
        m_scrollBar->setPageStep(page);
        m_scrollBar->setSingleStep(qMax(1, page / 10));
        m_scrollBar->setValue(static_cast<int>(
            std::llround(static_cast<double>(m_viewStart) / static_cast<double>(cycle) * ScrollUnits)));
        m_syncing = false;
        const QRectF area = timeArea();
        const int h = m_scrollBar->sizeHint().height();
        m_scrollBar->setGeometry(static_cast<int>(area.left()), static_cast<int>(area.bottom() + BottomMargin),
                                 static_cast<int>(area.width()), h);
    }
    if (m_scrollBar->isVisible() != zoomed) {
        m_scrollBar->setVisible(zoomed);
        updateGeometry();
    }
}

void ScheduleView::setConfiguration(const QTsnConfiguration &configuration, qint64 linkSpeed) {
    m_configuration = configuration;
    m_linkSpeed = linkSpeed;
    if (m_selected >= m_configuration.schedule().entries().size())
        m_selected = -1;
    clampView();
    syncScrollBar();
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
    const double available = height() - TopMargin - bottomMargin();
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
    return area.left() + area.width() * static_cast<double>(time - m_viewStart) / static_cast<double>(visibleSpan());
}

qint64 ScheduleView::timeForX(double x) const {
    const qint64 cycle = m_configuration.schedule().effectiveCycleTime();
    const QRectF area = timeArea();
    if (cycle <= 0 || area.width() <= 0)
        return 0;
    return m_viewStart + static_cast<qint64>((x - area.left()) / area.width() * static_cast<double>(visibleSpan()));
}

int ScheduleView::boundaryAt(double x) const {
    const QRectF area = timeArea();
    if (x < area.left() - BoundaryReach || x > area.right() + BoundaryReach)
        return -1;
    const QList<QTsnSchedule::Entry> entries = m_configuration.schedule().entries();
    const qint64 cycle = m_configuration.schedule().effectiveCycleTime();
    if (cycle <= 0)
        return -1;
    // In each repeat of the cycle that shows.
    for (qint64 base = m_viewStart / cycle * cycle; base < m_viewStart + visibleSpan(); base += cycle) {
        qint64 at = base;
        for (qsizetype i = 0; i + 1 < entries.size(); ++i) {
            at += entries.at(i).interval;
            if (qAbs(xForTime(at) - x) <= BoundaryReach)
                return static_cast<int>(i);
        }
    }
    return -1;
}

int ScheduleView::entryAt(double x) const {
    const QRectF area = timeArea();
    if (x < area.left() || x > area.right())
        return -1;
    const QList<QTsnSchedule::Entry> entries = m_configuration.schedule().entries();
    const qint64 cycle = m_configuration.schedule().effectiveCycleTime();
    if (cycle <= 0 || timeForX(x) < 0)
        return -1;
    const qint64 t = timeForX(x) % cycle; // the same entry in every repeat of the cycle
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
    return QSize(900, static_cast<int>(TopMargin + bottomMargin() + 34 * rowCount()));
}

QSize ScheduleView::minimumSizeHint() const {
    return QSize(400, static_cast<int>(TopMargin + bottomMargin() + 22 * rowCount()));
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

    // Everything that moves with the time is clipped to the columns of the time area.
    const QRectF timeColumns(area.left(), 0, area.width() + 1, height());
    p.save();
    p.setClipRect(timeColumns);

    // Zoomed out, the cycle repeats: everything is drawn once for each repeat that shows.
    QList<qint64> bases;
    for (qint64 base = m_viewStart / cycle * cycle; base < m_viewStart + visibleSpan(); base += cycle)
        bases.append(base);

    // The entry strip: one cell for each entry, with its number and length, centred in the part that shows.
    for (const qint64 base : bases) {
        qint64 at = base;
        for (qsizetype i = 0; i < entries.size(); ++i) {
            const bool last = i == entries.size() - 1;
            const qint64 end = last ? base + cycle : at + entries.at(i).interval;
            const QRectF cell(xForTime(at), 4, xForTime(end) - xForTime(at), 20);
            QColor fill = pal.color(QPalette::AlternateBase);
            if (i == m_selected)
                fill = pal.color(QPalette::Highlight);
            p.fillRect(cell.adjusted(0.5, 0, -0.5, 0), fill);
            p.setPen(i == m_selected ? pal.color(QPalette::HighlightedText) : text);
            const QRectF shown = cell.intersected(QRectF(area.left(), cell.top(), area.width(), cell.height()));
            const QString label = QStringLiteral("%1 · %2").arg(i + 1).arg(formatDuration(end - at));
            if (fm.horizontalAdvance(label) + 6 < shown.width())
                p.drawText(shown, Qt::AlignCenter, label);
            else if (fm.horizontalAdvance(QString::number(i + 1)) + 4 < shown.width())
                p.drawText(shown, Qt::AlignCenter, QString::number(i + 1));
            at = end;
        }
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
        p.setClipping(false);
        p.drawText(QRectF(8, row.top(), LabelWidth - 14, rowH), Qt::AlignVCenter | Qt::AlignLeft,
                   QStringLiteral("Class %1").arg(tc));
        p.setClipRect(timeColumns);
        const QColor color = classColor(tc);
        for (const qint64 base : bases)
            for (const std::pair<qint64, qint64> &w : open) {
                const QRectF block(xForTime(base + w.first), lane.top(),
                                   xForTime(base + w.second) - xForTime(base + w.first), lane.height());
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
            p.setClipping(false);
            p.drawText(QRectF(8, row.top(), LabelWidth - 14, rowH), Qt::AlignVCenter | Qt::AlignRight, use);
            p.setClipRect(timeColumns);
        }
    }

    // The boundaries between entries, the start of each repeat of the cycle, and the time axis.
    QPen line(text);
    line.setWidthF(1);
    for (const qint64 base : bases) {
        if (base > 0) {
            // The start of a repeat: a light dashed line that frames the cycle without standing out, from the
            // entries down past the time axis and its labels.
            QColor frame = text;
            frame.setAlphaF(0.35F);
            QPen dashed(frame, 1, Qt::DashLine);
            p.setPen(dashed);
            p.drawLine(QPointF(xForTime(base), 0), QPointF(xForTime(base), area.bottom() + 12 + fm.height()));
        }
        qint64 at = base;
        for (qsizetype i = 0; i + 1 < entries.size(); ++i) {
            at += entries.at(i).interval;
            const double x = xForTime(at);
            line.setColor(i == m_dragging ? pal.color(QPalette::Highlight) : faint);
            line.setWidthF(i == m_dragging ? 2.5 : 1);
            p.setPen(line);
            p.drawLine(QPointF(x, 26), QPointF(x, area.bottom()));
        }
    }
    p.restore();
    p.setPen(faint);
    p.drawLine(QPointF(area.left(), area.bottom() + 2), QPointF(area.right(), area.bottom() + 2));
    // Ticks at round times (1, 2 or 5 times a power of ten) across what shows, about four of them; at exactly the
    // whole cycle, its quarters.
    const qint64 span = visibleSpan();
    qint64 step = cycle / 4;
    if (!qFuzzyCompare(m_zoom, 1.0)) {
        const double rough = static_cast<double>(span) / 4;
        const double power = std::pow(10.0, std::floor(std::log10(rough)));
        const double unit = rough / power;
        step = qMax<qint64>(1, static_cast<qint64>(power * (unit < 1.5 ? 1 : unit < 3.5 ? 2 : unit < 7.5 ? 5 : 10)));
    }
    double lastRight = area.left() - 1000;
    for (qint64 t = (m_viewStart + step - 1) / step * step; t <= m_viewStart + span && step > 0; t += step) {
        const double x = xForTime(t);
        p.drawLine(QPointF(x, area.bottom() + 2), QPointF(x, area.bottom() + 6));
        const QString s = formatDuration(t);
        const double w = fm.horizontalAdvance(s);
        const double left = qBound(area.left(), x - w / 2, area.right() - w);
        if (left < lastRight + 8)
            continue;
        // On a clear ground, so that the dashed line at the start of a repeat passes behind the label.
        p.fillRect(QRectF(left - 2, area.bottom() + 7, w + 4, fm.height()), pal.color(QPalette::Base));
        p.drawText(QPointF(left, area.bottom() + 6 + fm.ascent()), s);
        lastRight = left + w;
    }
    p.drawText(QRectF(8, TopMargin - 20, LabelWidth, 18), Qt::AlignLeft | Qt::AlignVCenter,
               m_zoom > 1 ? QStringLiteral("Cycle %1 · ×%2").arg(formatDuration(cycle)).arg(m_zoom, 0, 'g', 3)
               : m_zoom < 1
                   ? QStringLiteral("Cycle %1 · %2 cycles").arg(formatDuration(cycle)).arg(1 / m_zoom, 0, 'g', 3)
                   : QStringLiteral("Cycle %1").arg(formatDuration(cycle)));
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

void ScheduleView::wheelEvent(QWheelEvent *event) {
    // The wheel zooms around the pointer: 120 eighths of a degree, one notch, by about a fifth. Shift and the wheel, a
    // sideways wheel or a sideways swipe move along the cycle when it is zoomed in.
    const QPoint angle = event->angleDelta();
    const QPoint pixels = event->pixelDelta();
    const bool shift = event->modifiers() & Qt::ShiftModifier;
    const bool sideways = angle.x() != 0 && qAbs(angle.x()) >= qAbs(angle.y());
    if (!shift && !sideways) {
        if (angle.y() != 0)
            setZoom(m_zoom * std::pow(ZoomStep, angle.y() / 240.0), event->position().x());
        event->accept();
        return;
    }
    if (m_zoom <= 1) {
        event->ignore();
        return;
    }
    // By pixels from a touchpad, or a tenth of the view for each notch of a wheel.
    const QRectF area = timeArea();
    double move = 0;
    if (!pixels.isNull() && area.width() > 0) {
        const int d = pixels.x() != 0 ? pixels.x() : pixels.y();
        move = -d / area.width() * static_cast<double>(visibleSpan());
    } else {
        const int d = angle.x() != 0 ? angle.x() : angle.y();
        move = -d / 120.0 * static_cast<double>(visibleSpan()) / 10.0;
    }
    setViewStart(m_viewStart + static_cast<qint64>(move));
    event->accept();
}

void ScheduleView::keyPressEvent(QKeyEvent *event) {
    // + and - with no Ctrl; = is + without Shift on most keyboards. Ctrl+0 and the rest are the View menu's.
    const Qt::KeyboardModifiers mods = event->modifiers() & ~(Qt::ShiftModifier | Qt::KeypadModifier);
    if (mods == Qt::NoModifier) {
        switch (event->key()) {
        case Qt::Key_Plus:
        case Qt::Key_Equal:
            zoomIn();
            event->accept();
            return;
        case Qt::Key_Minus:
            zoomOut();
            event->accept();
            return;
        case Qt::Key_0:
            resetZoom();
            event->accept();
            return;
        default:
            break;
        }
    }
    QWidget::keyPressEvent(event);
}

void ScheduleView::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    syncScrollBar();
}

} // namespace NtTsnPlannerApp
