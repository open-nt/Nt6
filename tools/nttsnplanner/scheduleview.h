// MIT License - see LICENSE
//
// The picture at the top of nttsnplanner's window: one cycle of the gate schedule, a row for each traffic class,
// its open windows in the class's colour with how much of them the class's streams use, and the entries above.
// Dragging the line between two entries moves the boundary between them. The wheel zooms in and out around the
// pointer; Shift and the wheel, a sideways swipe and the scroll bar under the rows move along a zoomed-in cycle.
// Zoomed out past the whole cycle, the schedule repeats, up to four cycles. With the focus, + and - zoom in and out
// and 0 shows the whole cycle.
#pragma once

#include <QtTsn/qtsnconfiguration.h>
#include <QtWidgets/qwidget.h>

class QScrollBar;

namespace NtTsnPlannerApp {

class ScheduleView : public QWidget {
    Q_OBJECT
public:
    explicit ScheduleView(QWidget *parent = nullptr);

    void setConfiguration(const QTsnConfiguration &configuration, qint64 linkSpeed);
    QTsnConfiguration configuration() const { return m_configuration; }

    void setSelectedEntry(int index);
    int selectedEntry() const { return m_selected; }

    // Where things are drawn, for the tests and for hit testing.
    QRectF timeArea() const;
    double xForTime(qint64 time) const;
    qint64 timeForX(double x) const;
    int boundaryAt(double x) const;
    int entryAt(double x) const;

    // Zoom: 1 shows the whole cycle; 4 shows a quarter of it, starting at viewStart(); 0.25, the least, shows the
    // cycle four times over.
    double zoom() const { return m_zoom; }
    static double minimumZoom();
    double maximumZoom() const;
    // Sets the zoom to \a zoom, keeping the time under \a anchorX where it is (the middle of the view if negative).
    void setZoom(double zoom, double anchorX = -1);
    void zoomIn();
    void zoomOut();
    void resetZoom();
    qint64 viewStart() const { return m_viewStart; }
    void setViewStart(qint64 start);
    qint64 visibleSpan() const;
    QScrollBar *scrollBar() const { return m_scrollBar; }

    static QColor classColor(int trafficClass);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

Q_SIGNALS:
    void entrySelected(int index);
    // The boundary after entry `index` was dragged; the schedule in configuration() has moved.
    void scheduleEdited();
    void zoomChanged(double zoom);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    int rowCount() const;
    double rowHeight() const;
    double bottomMargin() const;
    void clampView();
    void syncScrollBar();

    QTsnConfiguration m_configuration;
    qint64 m_linkSpeed = 1000;
    int m_selected = -1;
    int m_dragging = -1;
    qint64 m_dragOrigin = 0;
    double m_zoom = 1;
    qint64 m_viewStart = 0;
    QScrollBar *m_scrollBar = nullptr;
    bool m_syncing = false;
};

} // namespace NtTsnPlannerApp
