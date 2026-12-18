// MIT License - see LICENSE
#include "qquickpositioners_p.h"

#include <algorithm>
#include <cmath>
#include <limits>

QQuickBasePositioner::QQuickBasePositioner(QQuickItem *parent) : QQuickItem(parent) {}

QQuickBasePositioner::~QQuickBasePositioner() {
    for (QQuickItem *child : childItems())
        QQuickItemPrivate::get(child)->removeChangeListener(this);
}

void QQuickBasePositioner::setSpacing(qreal spacing) {
    if (qFuzzyCompare(m_spacing, spacing))
        return;
    m_spacing = spacing;
    schedule();
    emit spacingChanged();
}

void QQuickBasePositioner::setPadding(qreal padding) {
    if (qFuzzyCompare(m_padding, padding))
        return;
    m_padding = padding;
    schedule();
    emit paddingChanged();
    if (!m_topSet)
        emit topPaddingChanged();
    if (!m_leftSet)
        emit leftPaddingChanged();
    if (!m_rightSet)
        emit rightPaddingChanged();
    if (!m_bottomSet)
        emit bottomPaddingChanged();
}

qreal QQuickBasePositioner::topPadding() const { return m_topSet ? m_top : m_padding; }
qreal QQuickBasePositioner::leftPadding() const { return m_leftSet ? m_left : m_padding; }
qreal QQuickBasePositioner::rightPadding() const { return m_rightSet ? m_right : m_padding; }
qreal QQuickBasePositioner::bottomPadding() const { return m_bottomSet ? m_bottom : m_padding; }

#define NT_PADDING(Set, Reset, Get, member, flag, signal)                                                              \
    void QQuickBasePositioner::Set(qreal padding) {                                                                    \
        const qreal old = Get();                                                                                       \
        member = padding;                                                                                              \
        flag = true;                                                                                                   \
        if (!qFuzzyCompare(old, padding)) {                                                                            \
            schedule();                                                                                                \
            emit signal();                                                                                             \
        }                                                                                                              \
    }                                                                                                                  \
    void QQuickBasePositioner::Reset() {                                                                               \
        const qreal old = Get();                                                                                       \
        flag = false;                                                                                                  \
        if (!qFuzzyCompare(old, Get())) {                                                                              \
            schedule();                                                                                                \
            emit signal();                                                                                             \
        }                                                                                                              \
    }

NT_PADDING(setTopPadding, resetTopPadding, topPadding, m_top, m_topSet, topPaddingChanged)
NT_PADDING(setLeftPadding, resetLeftPadding, leftPadding, m_left, m_leftSet, leftPaddingChanged)
NT_PADDING(setRightPadding, resetRightPadding, rightPadding, m_right, m_rightSet, rightPaddingChanged)
NT_PADDING(setBottomPadding, resetBottomPadding, bottomPadding, m_bottom, m_bottomSet, bottomPaddingChanged)

#undef NT_PADDING

void QQuickBasePositioner::setPopulate(QQuickTransition *transition) {
    if (m_populate == transition)
        return;
    m_populate = transition;
    emit populateChanged();
}

void QQuickBasePositioner::setMove(QQuickTransition *transition) {
    if (m_move == transition)
        return;
    m_move = transition;
    emit moveChanged();
}

void QQuickBasePositioner::setAdd(QQuickTransition *transition) {
    if (m_add == transition)
        return;
    m_add = transition;
    emit addChanged();
}

void QQuickBasePositioner::forceLayout() { layout(); }

void QQuickBasePositioner::schedule() {
    if (!isComponentComplete())
        return;
    if (window())
        polish();
    else
        layout();
}

void QQuickBasePositioner::watch(QQuickItem *child, bool on) {
    QQuickItemPrivate *cd = QQuickItemPrivate::get(child);
    if (on)
        cd->addChangeListener(this, QQuickItemChangeListener::Geometry | QQuickItemChangeListener::Visibility |
                                        QQuickItemChangeListener::ImplicitWidth |
                                        QQuickItemChangeListener::ImplicitHeight |
                                        QQuickItemChangeListener::SiblingOrder | QQuickItemChangeListener::Destroyed);
    else
        cd->removeChangeListener(this);
}

void QQuickBasePositioner::componentComplete() {
    QQuickItem::componentComplete();
    layout();
}

void QQuickBasePositioner::itemChange(ItemChange change, const ItemChangeData &value) {
    if (change == ItemChildAddedChange && value.item) {
        watch(value.item, true);
        schedule();
    } else if (change == ItemChildRemovedChange && value.item) {
        watch(value.item, false);
        schedule();
    }
    QQuickItem::itemChange(change, value);
}

void QQuickBasePositioner::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (dependsOnSize() && !m_inLayout && newGeometry.size() != oldGeometry.size())
        schedule();
}

void QQuickBasePositioner::updatePolish() { layout(); }

void QQuickBasePositioner::itemGeometryChanged(QQuickItem *item, const QRectF &oldGeometry) {
    if (!m_inLayout && item->size() != oldGeometry.size())
        schedule();
}

void QQuickBasePositioner::itemVisibilityChanged(QQuickItem *) { schedule(); }
void QQuickBasePositioner::itemImplicitWidthChanged(QQuickItem *) { schedule(); }
void QQuickBasePositioner::itemImplicitHeightChanged(QQuickItem *) { schedule(); }
void QQuickBasePositioner::itemSiblingOrderChanged(QQuickItem *) { schedule(); }
void QQuickBasePositioner::itemDestroyed(QQuickItem *item) { QQuickItemPrivate::get(item)->removeChangeListener(this); }

void QQuickBasePositioner::layout() {
    if (m_inLayout || !isComponentComplete())
        return;
    m_inLayout = true;
    QList<QQuickItem *> items;
    for (QQuickItem *child : childItems())
        if (child->isVisible() && child->width() > 0 && child->height() > 0)
            items.append(child);
    const QSizeF size = doPositioning(items);
    setImplicitSize(size.width(), size.height());
    m_inLayout = false;
    emit positioningComplete();
}

QQuickColumn::QQuickColumn(QQuickItem *parent) : QQuickBasePositioner(parent) {}
QQuickColumn::~QQuickColumn() = default;

QSizeF QQuickColumn::doPositioning(const QList<QQuickItem *> &items) {
    qreal y = topPadding();
    qreal widest = 0;
    for (qsizetype i = 0; i < items.size(); ++i) {
        QQuickItem *item = items.at(i);
        item->setPosition(QPointF(leftPadding(), y));
        widest = std::max(widest, item->width());
        y += item->height();
        if (i + 1 < items.size())
            y += spacing();
    }
    return QSizeF(leftPadding() + widest + rightPadding(), y + bottomPadding());
}

QQuickRow::QQuickRow(QQuickItem *parent) : QQuickBasePositioner(parent) {}
QQuickRow::~QQuickRow() = default;

void QQuickRow::setLayoutDirection(Qt::LayoutDirection direction) {
    if (m_direction == direction)
        return;
    m_direction = direction;
    schedule();
    emit layoutDirectionChanged();
    emit effectiveLayoutDirectionChanged();
}

QSizeF QQuickRow::doPositioning(const QList<QQuickItem *> &items) {
    qreal total = 0;
    qreal tallest = 0;
    for (const QQuickItem *item : items) {
        total += item->width();
        tallest = std::max(tallest, item->height());
    }
    if (items.size() > 1)
        total += spacing() * qreal(items.size() - 1);
    const qreal fullWidth = leftPadding() + total + rightPadding();
    const bool rtl = m_direction == Qt::RightToLeft;
    const qreal right = (widthValid() ? width() : fullWidth) - rightPadding();
    qreal x = rtl ? right : leftPadding();
    for (QQuickItem *item : items) {
        if (rtl) {
            x -= item->width();
            item->setPosition(QPointF(x, topPadding()));
            x -= spacing();
        } else {
            item->setPosition(QPointF(x, topPadding()));
            x += item->width() + spacing();
        }
    }
    return QSizeF(fullWidth, topPadding() + tallest + bottomPadding());
}

QQuickGrid::QQuickGrid(QQuickItem *parent) : QQuickBasePositioner(parent) {
    connect(this, &QQuickBasePositioner::spacingChanged, this, [this] {
        if (!m_rowSpacingSet)
            emit rowSpacingChanged();
        if (!m_columnSpacingSet)
            emit columnSpacingChanged();
    });
}

QQuickGrid::~QQuickGrid() = default;

void QQuickGrid::setRows(int rows) {
    if (m_rows == rows)
        return;
    m_rows = rows;
    schedule();
    emit rowsChanged();
}

void QQuickGrid::setColumns(int columns) {
    if (m_columns == columns)
        return;
    m_columns = columns;
    schedule();
    emit columnsChanged();
}

void QQuickGrid::setRowSpacing(qreal spacing) {
    const qreal old = rowSpacing();
    m_rowSpacing = spacing;
    m_rowSpacingSet = true;
    if (!qFuzzyCompare(old, spacing)) {
        schedule();
        emit rowSpacingChanged();
    }
}

void QQuickGrid::resetRowSpacing() {
    const qreal old = rowSpacing();
    m_rowSpacingSet = false;
    if (!qFuzzyCompare(old, rowSpacing())) {
        schedule();
        emit rowSpacingChanged();
    }
}

void QQuickGrid::setColumnSpacing(qreal spacing) {
    const qreal old = columnSpacing();
    m_columnSpacing = spacing;
    m_columnSpacingSet = true;
    if (!qFuzzyCompare(old, spacing)) {
        schedule();
        emit columnSpacingChanged();
    }
}

void QQuickGrid::resetColumnSpacing() {
    const qreal old = columnSpacing();
    m_columnSpacingSet = false;
    if (!qFuzzyCompare(old, columnSpacing())) {
        schedule();
        emit columnSpacingChanged();
    }
}

void QQuickGrid::setFlow(Flow flow) {
    if (m_flow == flow)
        return;
    m_flow = flow;
    schedule();
    emit flowChanged();
}

void QQuickGrid::setLayoutDirection(Qt::LayoutDirection direction) {
    if (m_direction == direction)
        return;
    m_direction = direction;
    schedule();
    emit layoutDirectionChanged();
    emit effectiveLayoutDirectionChanged();
}

void QQuickGrid::setHItemAlign(HAlignment alignment) {
    if (m_hAlign == alignment)
        return;
    m_hAlign = alignment;
    schedule();
    emit horizontalAlignmentChanged(alignment);
}

void QQuickGrid::setVItemAlign(VAlignment alignment) {
    if (m_vAlign == alignment)
        return;
    m_vAlign = alignment;
    schedule();
    emit verticalAlignmentChanged(alignment);
}

QSizeF QQuickGrid::doPositioning(const QList<QQuickItem *> &items) {
    const qsizetype count = items.size();
    qsizetype columns = m_columns > 0 ? m_columns : 0;
    qsizetype rows = m_rows > 0 ? m_rows : 0;
    if (columns == 0 && rows == 0)
        columns = 4;
    if (columns == 0)
        columns = std::max<qsizetype>(1, (count + rows - 1) / rows);
    if (rows == 0)
        rows = std::max<qsizetype>(1, (count + columns - 1) / columns);
    QList<qreal> widths(columns, 0);
    QList<qreal> heights(rows, 0);
    auto cellOf = [this, columns, rows](qsizetype i) {
        return m_flow == LeftToRight ? std::pair<qsizetype, qsizetype>(i / columns, i % columns)
                                     : std::pair<qsizetype, qsizetype>(i % rows, i / rows);
    };
    for (qsizetype i = 0; i < count; ++i) {
        const auto [row, column] = cellOf(i);
        if (row >= rows || column >= columns)
            continue;
        widths[column] = std::max(widths[column], items.at(i)->width());
        heights[row] = std::max(heights[row], items.at(i)->height());
    }
    // Rows and columns with no items take no space.
    QList<qreal> xs(columns, 0);
    QList<qreal> ys(rows, 0);
    qreal x = leftPadding();
    qsizetype usedColumns = 0;
    for (qsizetype c = 0; c < columns; ++c) {
        xs[c] = x;
        if (widths[c] > 0) {
            x += widths[c] + columnSpacing();
            ++usedColumns;
        }
    }
    qreal y = topPadding();
    qsizetype usedRows = 0;
    for (qsizetype r = 0; r < rows; ++r) {
        ys[r] = y;
        if (heights[r] > 0) {
            y += heights[r] + rowSpacing();
            ++usedRows;
        }
    }
    const qreal contentWidth = usedColumns > 0 ? x - columnSpacing() - leftPadding() : 0;
    const qreal contentHeight = usedRows > 0 ? y - rowSpacing() - topPadding() : 0;
    const qreal fullWidth = leftPadding() + contentWidth + rightPadding();
    const bool rtl = m_direction == Qt::RightToLeft;
    const qreal outerWidth = widthValid() ? width() : fullWidth;
    for (qsizetype i = 0; i < count; ++i) {
        const auto [row, column] = cellOf(i);
        if (row >= rows || column >= columns)
            continue;
        QQuickItem *item = items.at(i);
        qreal ix = xs[column];
        qreal iy = ys[row];
        const qreal freeX = widths[column] - item->width();
        const qreal freeY = heights[row] - item->height();
        if (m_hAlign == AlignHCenter)
            ix += freeX / 2;
        else if (m_hAlign == AlignRight)
            ix += freeX;
        if (m_vAlign == AlignVCenter)
            iy += freeY / 2;
        else if (m_vAlign == AlignBottom)
            iy += freeY;
        if (rtl)
            ix = outerWidth - ix - item->width();
        item->setPosition(QPointF(ix, iy));
    }
    return QSizeF(fullWidth, topPadding() + contentHeight + bottomPadding());
}

QQuickFlow::QQuickFlow(QQuickItem *parent) : QQuickBasePositioner(parent) {}
QQuickFlow::~QQuickFlow() = default;

void QQuickFlow::setFlow(Flow flow) {
    if (m_flow == flow)
        return;
    m_flow = flow;
    schedule();
    emit flowChanged();
}

void QQuickFlow::setLayoutDirection(Qt::LayoutDirection direction) {
    if (m_direction == direction)
        return;
    m_direction = direction;
    schedule();
    emit layoutDirectionChanged();
    emit effectiveLayoutDirectionChanged();
}

QSizeF QQuickFlow::doPositioning(const QList<QQuickItem *> &items) {
    const bool horizontal = m_flow == LeftToRight;
    const qreal limit = horizontal ? (widthValid() ? width() - rightPadding() : std::numeric_limits<qreal>::max())
                                   : (heightValid() ? height() - bottomPadding() : std::numeric_limits<qreal>::max());
    qreal x = leftPadding();
    qreal y = topPadding();
    qreal lineExtent = 0; // the height of a row, or the width of a column
    qreal maxX = leftPadding();
    qreal maxY = topPadding();
    const bool rtl = m_direction == Qt::RightToLeft && horizontal;
    for (QQuickItem *item : items) {
        if (horizontal) {
            if (x > leftPadding() && x + item->width() > limit) {
                x = leftPadding();
                y += lineExtent + spacing();
                lineExtent = 0;
            }
            const qreal px = rtl ? width() - x - item->width() : x;
            item->setPosition(QPointF(px, y));
            x += item->width();
            maxX = std::max(maxX, x);
            x += spacing();
            lineExtent = std::max(lineExtent, item->height());
            maxY = std::max(maxY, y + item->height());
        } else {
            if (y > topPadding() && y + item->height() > limit) {
                y = topPadding();
                x += lineExtent + spacing();
                lineExtent = 0;
            }
            item->setPosition(QPointF(x, y));
            y += item->height();
            maxY = std::max(maxY, y);
            y += spacing();
            lineExtent = std::max(lineExtent, item->width());
            maxX = std::max(maxX, x + item->width());
        }
    }
    return QSizeF(maxX + rightPadding(), maxY + bottomPadding());
}

#include "moc_qquickpositioners_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
