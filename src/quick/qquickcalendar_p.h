// MIT License - see LICENSE
#pragma once

#include "qquickcontrol_p.h"

#include <QtCore/qabstractitemmodel.h>
#include <QtCore/qdatetime.h>
#include <QtCore/qlocale.h>
#include <QtCore/qtimer.h>

class QQmlComponent;
class QQmlContext;

// The calendar types of QtQuick.Controls (Qt 6.3 moved them there from Qt.labs.calendar): MonthGrid,
// DayOfWeekRow, WeekNumberColumn, CalendarModel and the Calendar enumerations.

// Calendar: the months, as Calendar.January ... Calendar.December, numbered from 0 as in JavaScript.
class QQuickCalendar : public QObject {
    Q_OBJECT

public:
    enum Month { January, February, March, April, May, June, July, August, September, October, November, December };
    Q_ENUM(Month)

    explicit QQuickCalendar(QObject *parent = nullptr) : QObject(parent) {}
};

// The base of the three calendar controls: cells made from a delegate, or from a built-in text item, for the
// entries of a small model, laid out in a grid of equal cells.
class QQuickCalendarCells : public QQuickControl {
    Q_OBJECT
    Q_PROPERTY(QLocale locale READ locale WRITE setLocale NOTIFY localeChanged)
    Q_PROPERTY(QVariant source READ source NOTIFY sourceChanged)
    Q_PROPERTY(QQmlComponent *delegate READ delegate WRITE setDelegate NOTIFY delegateChanged)

public:
    QQuickCalendarCells(int rows, int columns, QQuickItem *parent);
    ~QQuickCalendarCells() override;

    QLocale locale() const { return m_locale; }
    void setLocale(const QLocale &locale);
    // The entries of the cells, as the delegates see them in "model".
    QVariant source() const;
    QQmlComponent *delegate() const { return m_delegate; }
    void setDelegate(QQmlComponent *delegate);

    // The cells, in the order of the entries.
    QList<QQuickItem *> cells() const;

signals:
    void localeChanged() { emitSignal(&QQuickCalendarCells::localeChanged); }
    void sourceChanged() { emitSignal(&QQuickCalendarCells::sourceChanged); }
    void delegateChanged() { emitSignal(&QQuickCalendarCells::delegateChanged); }

protected:
    int rows() const { return m_rows; }
    int columns() const { return m_columns; }
    // The context properties of cell `index`: what "model" holds, besides index.
    virtual QVariantMap entry(int index) const = 0;
    // The text of the built-in cell of an entry, and whether it shows.
    virtual QString defaultText(const QVariantMap &entry) const = 0;
    virtual bool defaultVisible(const QVariantMap &entry) const;

    // Makes the cells again, after the entries changed.
    void rebuild();
    // The index of the cell at `pos`, in the control's coordinates, or -1.
    int cellAt(const QPointF &pos) const;

    void componentComplete() override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void fontChange() override;
    QSizeF implicitControlSize() const override;

private:
    void clearCells();
    void layoutCells();

    int m_rows;
    int m_columns;
    QLocale m_locale;
    QPointer<QQmlComponent> m_delegate;
    QQuickItem *m_grid = nullptr;
    QList<QPointer<QQuickItem>> m_cells;
    QList<QPointer<QQmlContext>> m_contexts;
    bool m_defaultCells = false;
};

// MonthGrid: the days of a month in a grid of six weeks, from the first day of the week of the locale.
class QQuickMonthGrid : public QQuickCalendarCells {
    Q_OBJECT
    Q_PROPERTY(int month READ month WRITE setMonth NOTIFY monthChanged)
    Q_PROPERTY(int year READ year WRITE setYear NOTIFY yearChanged)
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY titleChanged)

public:
    explicit QQuickMonthGrid(QQuickItem *parent = nullptr);
    ~QQuickMonthGrid() override;

    int month() const { return m_month; }
    void setMonth(int month);
    int year() const { return m_year; }
    void setYear(int year);
    QString title() const;
    void setTitle(const QString &title);

    // The date of cell `index`: the first is the first day of the week on or before the first of the month.
    QDate dateAt(int index) const;

signals:
    void monthChanged() { emitSignal(&QQuickMonthGrid::monthChanged); }
    void yearChanged() { emitSignal(&QQuickMonthGrid::yearChanged); }
    void titleChanged() { emitSignal(&QQuickMonthGrid::titleChanged); }
    void pressed(QDate date) { emitSignal(&QQuickMonthGrid::pressed, date); }
    void released(QDate date) { emitSignal(&QQuickMonthGrid::released, date); }
    void clicked(QDate date) { emitSignal(&QQuickMonthGrid::clicked, date); }
    void pressAndHold(QDate date) { emitSignal(&QQuickMonthGrid::pressAndHold, date); }

protected:
    QVariantMap entry(int index) const override;
    QString defaultText(const QVariantMap &entry) const override;
    bool defaultVisible(const QVariantMap &entry) const override;

    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;

private:
    int m_month;
    int m_year;
    QString m_title;
    bool m_hasTitle = false;
    int m_pressedCell = -1;
    bool m_held = false;
    QTimer m_holdTimer;
};

// DayOfWeekRow: the names of the days of the week, from the first day of the week of the locale.
class QQuickDayOfWeekRow : public QQuickCalendarCells {
    Q_OBJECT

public:
    explicit QQuickDayOfWeekRow(QQuickItem *parent = nullptr);
    ~QQuickDayOfWeekRow() override;

protected:
    QVariantMap entry(int index) const override;
    QString defaultText(const QVariantMap &entry) const override;
};

// WeekNumberColumn: the ISO 8601 week numbers of the six weeks a MonthGrid of the same month shows.
class QQuickWeekNumberColumn : public QQuickCalendarCells {
    Q_OBJECT
    Q_PROPERTY(int month READ month WRITE setMonth NOTIFY monthChanged)
    Q_PROPERTY(int year READ year WRITE setYear NOTIFY yearChanged)

public:
    explicit QQuickWeekNumberColumn(QQuickItem *parent = nullptr);
    ~QQuickWeekNumberColumn() override;

    int month() const { return m_month; }
    void setMonth(int month);
    int year() const { return m_year; }
    void setYear(int year);

signals:
    void monthChanged() { emitSignal(&QQuickWeekNumberColumn::monthChanged); }
    void yearChanged() { emitSignal(&QQuickWeekNumberColumn::yearChanged); }

protected:
    QVariantMap entry(int index) const override;
    QString defaultText(const QVariantMap &entry) const override;

private:
    int m_month;
    int m_year;
};

// CalendarModel: the months from one date to another, one entry each, with the roles month and year.
class QQuickCalendarModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QDate from READ from WRITE setFrom NOTIFY fromChanged)
    Q_PROPERTY(QDate to READ to WRITE setTo NOTIFY toChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Roles { MonthRole = Qt::UserRole + 1, YearRole };

    explicit QQuickCalendarModel(QObject *parent = nullptr);
    ~QQuickCalendarModel() override;

    QDate from() const { return m_from; }
    void setFrom(const QDate &from);
    QDate to() const { return m_to; }
    void setTo(const QDate &to);

    Q_INVOKABLE int monthAt(int index) const;
    Q_INVOKABLE int yearAt(int index) const;
    Q_INVOKABLE int indexOf(const QDate &date) const;
    Q_INVOKABLE int indexOf(int year, int month) const;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

signals:
    void fromChanged() { emitSignal(&QQuickCalendarModel::fromChanged); }
    void toChanged() { emitSignal(&QQuickCalendarModel::toChanged); }
    void countChanged() { emitSignal(&QQuickCalendarModel::countChanged); }

private:
    void populate(const QDate &from, const QDate &to);

    QDate m_from;
    QDate m_to;
    int m_count = 0;
};
