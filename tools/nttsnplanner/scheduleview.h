// MIT License - see LICENSE
//
// The picture at the top of nttsnplanner's window: one cycle of the gate schedule, a row for each traffic class,
// its open windows in the class's colour with how much of them the class's streams use, and the entries above.
// Dragging the line between two entries moves the boundary between them.
#pragma once

#include <QtTsn/qtsnconfiguration.h>
#include <QtWidgets/qwidget.h>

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

    static QColor classColor(int trafficClass);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

Q_SIGNALS:
    void entrySelected(int index);
    // The boundary after entry `index` was dragged; the schedule in configuration() has moved.
    void scheduleEdited();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    int rowCount() const;
    double rowHeight() const;

    QTsnConfiguration m_configuration;
    qint64 m_linkSpeed = 1000;
    int m_selected = -1;
    int m_dragging = -1;
    qint64 m_dragOrigin = 0;
};

} // namespace NtTsnPlannerApp
