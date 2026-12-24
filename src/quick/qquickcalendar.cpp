// MIT License - see LICENSE
// MonthGrid, DayOfWeekRow, WeekNumberColumn, CalendarModel and Calendar of QtQuick.Controls.
#include "qquickcalendar_p.h"

#include "qjsbuiltins_p.h"
#include "qjsruntime_p.h"
#include "qqmlengine_p.h"
#include "qqmlmodels_p.h"

#include <QtCore/qdebug.h>
#include <QtGui/qevent.h>
#include <QtQml/qqmlcomponent.h>
#include <QtQml/qqmlcontext.h>
#include <QtQml/qqmlengine.h>

#include <algorithm>
#include <cmath>

namespace {

constexpr int holdDelay = 800;

// The padding and spacing of the calendar controls in the Basic and Fusion styles.
constexpr qreal calendarPadding = 6;
constexpr qreal calendarSpacing = 6;

// The first day shown for a month: the first day of the week of `locale` on or before the first of the month.
QDate firstShown(int year, int month, const QLocale &locale) {
    const QDate first(year, month + 1, 1);
    if (!first.isValid())
        return QDate();
    const int offset = (first.dayOfWeek() - static_cast<int>(locale.firstDayOfWeek()) + 7) % 7;
    return first.addDays(-offset);
}

} // namespace

// QQuickCalendarCells

QQuickCalendarCells::QQuickCalendarCells(int rows, int columns, QQuickItem *parent)
    : QQuickControl(parent), m_rows(rows), m_columns(columns) {
    setPadding(calendarPadding);
    setSpacing(calendarSpacing);
    m_grid = new QQuickItem(this);
    setDefaultContentItem(m_grid);
    connect(this, &QQuickControl::spacingChanged, this, [this] {
        layoutCells();
        updateImplicitSize();
    });
    connect(this, &QQuickControl::availableWidthChanged, this, [this] { layoutCells(); });
    connect(this, &QQuickControl::availableHeightChanged, this, [this] { layoutCells(); });
}

QQuickCalendarCells::~QQuickCalendarCells() { clearCells(); }

void QQuickCalendarCells::setLocale(const QLocale &locale) {
    if (m_locale == locale)
        return;
    m_locale = locale;
    emit localeChanged();
    rebuild();
}

QVariant QQuickCalendarCells::source() const {
    QVariantList list;
    const int n = rows() * columns();
    for (int i = 0; i < n; ++i) {
        QVariantMap e = entry(i);
        e.insert(QStringLiteral("index"), i);
        list.append(e);
    }
    return list;
}

void QQuickCalendarCells::setDelegate(QQmlComponent *delegate) {
    if (m_delegate == delegate)
        return;
    m_delegate = delegate;
    emit delegateChanged();
    rebuild();
}

QList<QQuickItem *> QQuickCalendarCells::cells() const {
    QList<QQuickItem *> list;
    for (const QPointer<QQuickItem> &cell : m_cells)
        list.append(cell.data());
    return list;
}

bool QQuickCalendarCells::defaultVisible(const QVariantMap &entry) const {
    Q_UNUSED(entry)
    return true;
}

void QQuickCalendarCells::clearCells() {
    const QList<QPointer<QQuickItem>> cells = m_cells;
    const QList<QPointer<QQmlContext>> contexts = m_contexts;
    m_cells.clear();
    m_contexts.clear();
    for (const QPointer<QQuickItem> &cell : cells) {
        if (!cell)
            continue;
        if (!m_defaultCells)
            QtQmlPrivate::endObjects(cell);
        cell->setParentItem(nullptr);
        delete cell.data();
    }
    for (const QPointer<QQmlContext> &context : contexts)
        delete context.data();
}

void QQuickCalendarCells::rebuild() {
    if (!isComponentComplete())
        return;
    clearCells();
    const int n = rows() * columns();
    m_defaultCells = !m_delegate;
    for (int i = 0; i < n; ++i) {
        QVariantMap props = entry(i);
        props.insert(QStringLiteral("index"), i);
        if (!m_delegate) {
            // The built-in cell: centred text in the control's font.
            auto *text = new QQuickText(m_grid);
            text->setFont(font());
            text->setColor(isEnabled() ? QQuickControlColors::windowText() : QQuickControlColors::disabledText());
            text->setHAlign(QQuickText::AlignHCenter);
            text->setVAlign(QQuickText::AlignVCenter);
            text->setText(defaultText(props));
            text->setOpacity(defaultVisible(props) ? 1 : 0);
            m_cells.append(text);
            m_contexts.append(nullptr);
            continue;
        }
        QQmlContext *outer = m_delegate->creationContext() ? m_delegate->creationContext() : qmlContext(this);
        if (!outer) {
            m_cells.append(nullptr);
            m_contexts.append(nullptr);
            continue;
        }
        auto *context = new QQmlContext(outer);
        QVariantMap model = props;
        props.insert(QStringLiteral("model"), model);
        for (auto it = props.cbegin(); it != props.cend(); ++it)
            context->setContextProperty(it.key(), it.value());
        QObject *object = m_delegate->beginCreate(context);
        auto *item = qobject_cast<QQuickItem *>(object);
        if (!item) {
            if (object)
                qWarning() << metaObject()->className() << ": the delegate must make an Item";
            else
                qWarning().noquote() << m_delegate->errorString();
            delete object;
            delete context;
            m_cells.append(nullptr);
            m_contexts.append(nullptr);
            continue;
        }
        context->setParent(item);
        QtQuickPrivate::setRequiredProperties(m_delegate, item, props);
        item->setParentItem(m_grid);
        m_delegate->completeCreate();
        m_cells.append(item);
        m_contexts.append(context);
    }
    layoutCells();
    updateImplicitSize();
    emit sourceChanged();
}

void QQuickCalendarCells::layoutCells() {
    const int cols = columns();
    const int rowCount = rows();
    if (cols <= 0 || rowCount <= 0)
        return;
    const qreal s = spacing();
    const qreal w = std::max<qreal>(0, (availableWidth() - s * (cols - 1)) / cols);
    const qreal h = std::max<qreal>(0, (availableHeight() - s * (rowCount - 1)) / rowCount);
    for (qsizetype i = 0; i < m_cells.size(); ++i) {
        QQuickItem *cell = m_cells.at(i);
        if (!cell)
            continue;
        const auto row = static_cast<int>(i / cols);
        const auto column = static_cast<int>(i % cols);
        cell->setPosition(QPointF(column * (w + s), row * (h + s)));
        cell->setSize(QSizeF(w, h));
    }
}

int QQuickCalendarCells::cellAt(const QPointF &pos) const {
    for (qsizetype i = 0; i < m_cells.size(); ++i) {
        QQuickItem *cell = m_cells.at(i);
        if (cell && cell->contains(cell->mapFromItem(this, pos)))
            return static_cast<int>(i);
    }
    return -1;
}

QSizeF QQuickCalendarCells::implicitControlSize() const {
    // The grid asks for room for its largest cell in every cell.
    qreal cellW = 0;
    qreal cellH = 0;
    for (const QPointer<QQuickItem> &cell : m_cells) {
        if (!cell)
            continue;
        cellW = std::max(cellW, cell->implicitWidth());
        cellH = std::max(cellH, cell->implicitHeight());
    }
    const qreal s = spacing();
    const qreal contentW = cellW * columns() + s * (columns() - 1);
    const qreal contentH = cellH * rows() + s * (rows() - 1);
    return QSizeF(std::max(implicitBackgroundWidth(), contentW + leftPadding() + rightPadding()),
                  std::max(implicitBackgroundHeight(), contentH + topPadding() + bottomPadding()));
}

void QQuickCalendarCells::componentComplete() {
    QQuickControl::componentComplete();
    rebuild();
}

void QQuickCalendarCells::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickControl::geometryChange(newGeometry, oldGeometry);
    layoutCells();
}

void QQuickCalendarCells::fontChange() {
    QQuickControl::fontChange();
    if (m_defaultCells)
        for (const QPointer<QQuickItem> &cell : std::as_const(m_cells))
            if (auto *text = qobject_cast<QQuickText *>(cell.data()))
                text->setFont(font());
    updateImplicitSize();
}

// QQuickMonthGrid

QQuickMonthGrid::QQuickMonthGrid(QQuickItem *parent)
    : QQuickCalendarCells(6, 7, parent), m_month(QDate::currentDate().month() - 1),
      m_year(QDate::currentDate().year()) {
    setAcceptedMouseButtons(Qt::LeftButton);
    m_holdTimer.setSingleShot(true);
    m_holdTimer.setInterval(holdDelay);
    connect(&m_holdTimer, &QTimer::timeout, this, [this] {
        if (m_pressedCell < 0)
            return;
        m_held = true;
        emit pressAndHold(dateAt(m_pressedCell));
    });
    connect(this, &QQuickCalendarCells::localeChanged, this, [this] {
        if (!m_hasTitle)
            emit titleChanged();
    });
}

QQuickMonthGrid::~QQuickMonthGrid() = default;

void QQuickMonthGrid::setMonth(int month) {
    if (month < 0 || month > 11) {
        qWarning() << "MonthGrid: month" << month << "is not between 0 and 11";
        return;
    }
    if (m_month == month)
        return;
    m_month = month;
    emit monthChanged();
    if (!m_hasTitle)
        emit titleChanged();
    rebuild();
}

void QQuickMonthGrid::setYear(int year) {
    if (year < -271820 || year > 275759 || year == 0) {
        qWarning() << "MonthGrid: year" << year << "is out of range";
        return;
    }
    if (m_year == year)
        return;
    m_year = year;
    emit yearChanged();
    if (!m_hasTitle)
        emit titleChanged();
    rebuild();
}

QString QQuickMonthGrid::title() const {
    if (m_hasTitle)
        return m_title;
    return QStringLiteral("%1 %2").arg(locale().standaloneMonthName(m_month + 1)).arg(m_year);
}

void QQuickMonthGrid::setTitle(const QString &title) {
    if (m_hasTitle && m_title == title)
        return;
    m_title = title;
    m_hasTitle = true;
    emit titleChanged();
}

QDate QQuickMonthGrid::dateAt(int index) const {
    const QDate first = firstShown(m_year, m_month, locale());
    return first.isValid() ? first.addDays(index) : QDate();
}

QVariantMap QQuickMonthGrid::entry(int index) const {
    const QDate date = dateAt(index);
    QVariantMap e;
    e.insert(QStringLiteral("date"), date);
    e.insert(QStringLiteral("day"), date.day());
    e.insert(QStringLiteral("today"), date == QDate::currentDate());
    e.insert(QStringLiteral("weekNumber"), date.weekNumber());
    e.insert(QStringLiteral("month"), date.month() - 1);
    e.insert(QStringLiteral("year"), date.year());
    return e;
}

QString QQuickMonthGrid::defaultText(const QVariantMap &entry) const {
    return QString::number(entry.value(QStringLiteral("day")).toInt());
}

bool QQuickMonthGrid::defaultVisible(const QVariantMap &entry) const {
    // The built-in cells show the days of the month only, as in Qt.
    return entry.value(QStringLiteral("month")).toInt() == m_month;
}

void QQuickMonthGrid::mousePressEvent(QMouseEvent *event) {
    QQuickControl::mousePressEvent(event);
    m_pressedCell = cellAt(event->position());
    m_held = false;
    if (m_pressedCell >= 0) {
        emit pressed(dateAt(m_pressedCell));
        m_holdTimer.start();
    }
    event->accept();
}

void QQuickMonthGrid::mouseMoveEvent(QMouseEvent *event) {
    const int cell = cellAt(event->position());
    if (cell != m_pressedCell) {
        // Pressing moves to the cell under the pointer, as in Qt.
        m_holdTimer.stop();
        m_pressedCell = cell;
        m_held = false;
        if (cell >= 0) {
            emit pressed(dateAt(cell));
            m_holdTimer.start();
        }
    }
    event->accept();
}

void QQuickMonthGrid::mouseReleaseEvent(QMouseEvent *event) {
    m_holdTimer.stop();
    const int cell = cellAt(event->position());
    if (cell >= 0) {
        emit released(dateAt(cell));
        if (cell == m_pressedCell && !m_held)
            emit clicked(dateAt(cell));
    }
    m_pressedCell = -1;
    m_held = false;
    event->accept();
}

void QQuickMonthGrid::mouseUngrabEvent() {
    m_holdTimer.stop();
    m_pressedCell = -1;
    m_held = false;
}

// QQuickDayOfWeekRow

QQuickDayOfWeekRow::QQuickDayOfWeekRow(QQuickItem *parent) : QQuickCalendarCells(1, 7, parent) {}

QQuickDayOfWeekRow::~QQuickDayOfWeekRow() = default;

QVariantMap QQuickDayOfWeekRow::entry(int index) const {
    const QLocale l = locale();
    const int day = (static_cast<int>(l.firstDayOfWeek()) - 1 + index) % 7 + 1;
    QVariantMap e;
    e.insert(QStringLiteral("day"), day);
    e.insert(QStringLiteral("longName"), l.standaloneDayName(day, QLocale::LongFormat));
    e.insert(QStringLiteral("shortName"), l.standaloneDayName(day, QLocale::ShortFormat));
    e.insert(QStringLiteral("narrowName"), l.standaloneDayName(day, QLocale::NarrowFormat));
    return e;
}

QString QQuickDayOfWeekRow::defaultText(const QVariantMap &entry) const {
    return entry.value(QStringLiteral("shortName")).toString();
}

// QQuickWeekNumberColumn

QQuickWeekNumberColumn::QQuickWeekNumberColumn(QQuickItem *parent)
    : QQuickCalendarCells(6, 1, parent), m_month(QDate::currentDate().month() - 1),
      m_year(QDate::currentDate().year()) {}

QQuickWeekNumberColumn::~QQuickWeekNumberColumn() = default;

void QQuickWeekNumberColumn::setMonth(int month) {
    if (month < 0 || month > 11) {
        qWarning() << "WeekNumberColumn: month" << month << "is not between 0 and 11";
        return;
    }
    if (m_month == month)
        return;
    m_month = month;
    emit monthChanged();
    rebuild();
}

void QQuickWeekNumberColumn::setYear(int year) {
    if (year < -271820 || year > 275759 || year == 0) {
        qWarning() << "WeekNumberColumn: year" << year << "is out of range";
        return;
    }
    if (m_year == year)
        return;
    m_year = year;
    emit yearChanged();
    rebuild();
}

QVariantMap QQuickWeekNumberColumn::entry(int index) const {
    // The week of a row is the ISO week that most of its days are in: that of its fourth day.
    const QDate first = firstShown(m_year, m_month, locale());
    QVariantMap e;
    e.insert(QStringLiteral("weekNumber"), first.isValid() ? first.addDays(index * 7 + 3).weekNumber() : 0);
    return e;
}

QString QQuickWeekNumberColumn::defaultText(const QVariantMap &entry) const {
    return QString::number(entry.value(QStringLiteral("weekNumber")).toInt());
}

// QQuickCalendarModel

QQuickCalendarModel::QQuickCalendarModel(QObject *parent)
    : QAbstractListModel(parent), m_from(1, 1, 1), m_to(275759, 12, 31) {
    populate(m_from, m_to);
}

QQuickCalendarModel::~QQuickCalendarModel() = default;

void QQuickCalendarModel::setFrom(const QDate &from) {
    if (!from.isValid()) {
        qWarning() << "CalendarModel: the date from which to count must be valid";
        return;
    }
    if (m_from == from)
        return;
    if (m_to.isValid() && from > m_to) {
        qWarning() << "CalendarModel: from must not be after to";
        return;
    }
    m_from = from;
    emit fromChanged();
    populate(m_from, m_to);
}

void QQuickCalendarModel::setTo(const QDate &to) {
    if (!to.isValid()) {
        qWarning() << "CalendarModel: the date to which to count must be valid";
        return;
    }
    if (m_to == to)
        return;
    if (m_from.isValid() && to < m_from) {
        qWarning() << "CalendarModel: to must not be before from";
        return;
    }
    m_to = to;
    emit toChanged();
    populate(m_from, m_to);
}

void QQuickCalendarModel::populate(const QDate &from, const QDate &to) {
    const int count =
        from.isValid() && to.isValid() ? (to.year() - from.year()) * 12 + (to.month() - from.month()) + 1 : 0;
    const int n = std::max(0, count);
    if (n == m_count) {
        if (n > 0)
            emit dataChanged(index(0, 0), index(n - 1, 0));
        return;
    }
    beginResetModel();
    m_count = n;
    endResetModel();
    emit countChanged();
}

int QQuickCalendarModel::monthAt(int index) const {
    if (index < 0 || index >= m_count)
        return -1;
    return (m_from.month() - 1 + index) % 12;
}

int QQuickCalendarModel::yearAt(int index) const {
    if (index < 0 || index >= m_count)
        return -1;
    return m_from.year() + (m_from.month() - 1 + index) / 12;
}

int QQuickCalendarModel::indexOf(const QDate &date) const {
    if (!date.isValid())
        return -1;
    return indexOf(date.year(), date.month() - 1);
}

int QQuickCalendarModel::indexOf(int year, int month) const {
    const int index = (year - m_from.year()) * 12 + month - (m_from.month() - 1);
    return index >= 0 && index < m_count ? index : -1;
}

int QQuickCalendarModel::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : m_count; }

QVariant QQuickCalendarModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= m_count)
        return QVariant();
    if (role == MonthRole)
        return monthAt(index.row());
    if (role == YearRole)
        return yearAt(index.row());
    return QVariant();
}

QHash<int, QByteArray> QQuickCalendarModel::roleNames() const {
    return {{MonthRole, QByteArrayLiteral("month")}, {YearRole, QByteArrayLiteral("year")}};
}

namespace {

// Qt.locale(name): a locale to give to the calendar types, as QML sees it, with its name.
void installLocaleHelper(QtJSPrivate::Runtime *rt) {
    using QtJSPrivate::Object;
    using QtJSPrivate::Value;
    const Value qtValue = rt->getFromObject(rt->global, QStringLiteral("Qt"), Value::object(rt->global));
    if (!qtValue.isObject())
        return;
    Object *qt = qtValue.asObject();
    if (rt->getFromObject(qt, QStringLiteral("locale"), qtValue).isObject())
        return;
    QtJSPrivate::addMethod(*rt, qt, QStringLiteral("locale"), 1,
                           [](QtJSPrivate::Runtime &r, const Value &, const QtJSPrivate::Values &args, Object *) {
                               const QLocale locale =
                                   args.empty() || args[0].isUndefined() ? QLocale() : QLocale(r.toString(args[0]));
                               Value v = r.fromVariant(QVariant::fromValue(locale));
                               if (v.isObject())
                                   v.asObject()->setOwn(QStringLiteral("name"), Value::string(locale.name()));
                               return v;
                           });
}

// Qt.locale() comes with the calendar types, which the Controls module registers; that keeps this file in a static
// link.
struct Installer {
    Installer() {
        QtQmlPrivate::addEngineInitializer([](QtQmlPrivate::EngineData *data) { installLocaleHelper(data->rt); });
    }
};

const Installer installer;

} // namespace

#include "moc_qquickcalendar_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
