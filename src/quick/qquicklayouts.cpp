// MIT License - see LICENSE
#include "qquicklayouts_p.h"

#include <QtQml/qqml.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <utility>

namespace {
constexpr qreal infinity = std::numeric_limits<qreal>::infinity();

qreal clampSize(qreal value, qreal minimum, qreal maximum) { return std::max(minimum, std::min(value, maximum)); }
} // namespace

// ---- QQuickLayoutAttached ----

QQuickLayoutAttached::QQuickLayoutAttached(QObject *object) : QObject(object) {}

void QQuickLayoutAttached::invalidate() {
    auto *item = qobject_cast<QQuickItem *>(parent());
    if (!item)
        return;
    if (auto *layout = qobject_cast<QQuickLayout *>(item->parentItem()))
        layout->invalidate();
}

#define NT_LAYOUT_SETTER(Type, Name, member, signal)                                                                   \
    void QQuickLayoutAttached::Name(Type value) {                                                                      \
        if (member == value)                                                                                           \
            return;                                                                                                    \
        member = value;                                                                                                \
        emit signal();                                                                                                 \
        invalidate();                                                                                                  \
    }

NT_LAYOUT_SETTER(qreal, setMinimumWidth, m_minimumWidth, minimumWidthChanged)
NT_LAYOUT_SETTER(qreal, setMinimumHeight, m_minimumHeight, minimumHeightChanged)
NT_LAYOUT_SETTER(qreal, setPreferredWidth, m_preferredWidth, preferredWidthChanged)
NT_LAYOUT_SETTER(qreal, setPreferredHeight, m_preferredHeight, preferredHeightChanged)
NT_LAYOUT_SETTER(qreal, setMaximumWidth, m_maximumWidth, maximumWidthChanged)
NT_LAYOUT_SETTER(qreal, setMaximumHeight, m_maximumHeight, maximumHeightChanged)
NT_LAYOUT_SETTER(int, setRow, m_row, rowChanged)
NT_LAYOUT_SETTER(int, setColumn, m_column, columnChanged)
NT_LAYOUT_SETTER(Qt::Alignment, setAlignment, m_alignment, alignmentChanged)
NT_LAYOUT_SETTER(int, setHorizontalStretchFactor, m_horizontalStretch, horizontalStretchFactorChanged)
NT_LAYOUT_SETTER(int, setVerticalStretchFactor, m_verticalStretch, verticalStretchFactorChanged)
#undef NT_LAYOUT_SETTER

void QQuickLayoutAttached::setRowSpan(int span) {
    span = std::max(span, 1);
    if (m_rowSpan == span)
        return;
    m_rowSpan = span;
    emit rowSpanChanged();
    invalidate();
}

void QQuickLayoutAttached::setColumnSpan(int span) {
    span = std::max(span, 1);
    if (m_columnSpan == span)
        return;
    m_columnSpan = span;
    emit columnSpanChanged();
    invalidate();
}

// A layout inside a layout fills its cell unless it says otherwise.
bool QQuickLayoutAttached::fillWidth() const {
    return m_fillWidthSet ? m_fillWidth : qobject_cast<QQuickLayout *>(parent()) != nullptr;
}

void QQuickLayoutAttached::setFillWidth(bool fill) {
    m_fillWidthSet = true;
    if (m_fillWidth == fill)
        return;
    m_fillWidth = fill;
    emit fillWidthChanged();
    invalidate();
}

bool QQuickLayoutAttached::fillHeight() const {
    return m_fillHeightSet ? m_fillHeight : qobject_cast<QQuickLayout *>(parent()) != nullptr;
}

void QQuickLayoutAttached::setFillHeight(bool fill) {
    m_fillHeightSet = true;
    if (m_fillHeight == fill)
        return;
    m_fillHeight = fill;
    emit fillHeightChanged();
    invalidate();
}

void QQuickLayoutAttached::setMargins(qreal margins) {
    if (m_margins == margins)
        return;
    m_margins = margins;
    emit marginsChanged();
    if (!m_leftSet)
        emit leftMarginChanged();
    if (!m_topSet)
        emit topMarginChanged();
    if (!m_rightSet)
        emit rightMarginChanged();
    if (!m_bottomSet)
        emit bottomMarginChanged();
    invalidate();
}

#define NT_LAYOUT_MARGIN(Name, Reset, member, set, signal)                                                             \
    void QQuickLayoutAttached::Name(qreal margin) {                                                                    \
        const bool changed = !set || member != margin;                                                                 \
        member = margin;                                                                                               \
        set = true;                                                                                                    \
        if (changed) {                                                                                                 \
            emit signal();                                                                                             \
            invalidate();                                                                                              \
        }                                                                                                              \
    }                                                                                                                  \
    void QQuickLayoutAttached::Reset() {                                                                               \
        if (!set)                                                                                                      \
            return;                                                                                                    \
        set = false;                                                                                                   \
        emit signal();                                                                                                 \
        invalidate();                                                                                                  \
    }

NT_LAYOUT_MARGIN(setLeftMargin, resetLeftMargin, m_left, m_leftSet, leftMarginChanged)
NT_LAYOUT_MARGIN(setTopMargin, resetTopMargin, m_top, m_topSet, topMarginChanged)
NT_LAYOUT_MARGIN(setRightMargin, resetRightMargin, m_right, m_rightSet, rightMarginChanged)
NT_LAYOUT_MARGIN(setBottomMargin, resetBottomMargin, m_bottom, m_bottomSet, bottomMarginChanged)
#undef NT_LAYOUT_MARGIN

// ---- QQuickLayout ----

QQuickLayout::QQuickLayout(QQuickItem *parent) : QQuickItem(parent) {}

QQuickLayout::~QQuickLayout() {
    for (QQuickItem *child : childItems())
        QQuickItemPrivate::get(child)->removeChangeListener(this);
}

QQuickLayoutAttached *QQuickLayout::qmlAttachedProperties(QObject *object) { return new QQuickLayoutAttached(object); }

QQuickLayout::Hints QQuickLayout::hints(QQuickItem *item, Qt::Orientation orientation) {
    const bool horizontal = orientation == Qt::Horizontal;
    auto *attached = qobject_cast<QQuickLayoutAttached *>(qmlAttachedPropertiesObject<QQuickLayout>(item, false));
    const auto *layout = qobject_cast<QQuickLayout *>(item);
    Hints h;
    const qreal implicit = horizontal ? item->implicitWidth() : item->implicitHeight();
    h.preferred = implicit;
    h.maximum = infinity;
    h.fill = layout != nullptr;
    bool minimumSet = false;
    bool maximumSet = false;
    if (attached) {
        const qreal preferred = horizontal ? attached->preferredWidth() : attached->preferredHeight();
        if (preferred >= 0)
            h.preferred = preferred;
        h.minimum = horizontal ? attached->minimumWidth() : attached->minimumHeight();
        h.maximum = horizontal ? attached->maximumWidth() : attached->maximumHeight();
        minimumSet = horizontal ? attached->isMinimumWidthSet() : attached->isMinimumHeightSet();
        maximumSet = horizontal ? attached->isMaximumWidthSet() : attached->isMaximumHeightSet();
        h.fill = horizontal ? attached->fillWidth() : attached->fillHeight();
        h.stretch = horizontal ? attached->horizontalStretchFactor() : attached->verticalStretchFactor();
        h.marginBefore = horizontal ? attached->leftMargin() : attached->topMargin();
        h.marginAfter = horizontal ? attached->rightMargin() : attached->bottomMargin();
    }
    if (layout && h.fill) {
        // A layout grows and shrinks as far as its items can, unless it has limits of its own.
        const Limits own = layout->limits(orientation);
        if (!minimumSet)
            h.minimum = std::min({own.minimum, h.preferred, h.maximum});
        if (!maximumSet)
            h.maximum = std::max(own.maximum, h.preferred);
    }
    h.maximum = std::max(h.maximum, h.minimum);
    h.preferred = clampSize(h.preferred, h.minimum, h.maximum);
    // An item that does not fill keeps its preferred size.
    if (!h.fill) {
        h.minimum = h.preferred;
        h.maximum = h.preferred;
    }
    return h;
}

QQuickLayout::Hints QQuickLayout::cellHints(Hints h) {
    const qreal margins = h.marginBefore + h.marginAfter;
    h.minimum += margins;
    h.preferred += margins;
    h.maximum += margins;
    h.marginBefore = h.marginAfter = 0;
    return h;
}

namespace {

// How cells of the sizes `sizes` share extra space; a cell that is not in `candidates` gets none. The shares add
// up to 1, or are all 0 if no cell can take any. Without stretch factors, cells grow in proportion to their sizes.
// With them, the cells with a factor grow first, those that set none grow once these cannot, and a factor of 0 keeps
// a cell as it is. A cell whose share of the factors is larger than its share of the sizes gets more than its factor
// alone gives it, so that the sizes approach the factors sooner. These are the proportions measured in Qt Quick
// Layouts: exact for two cells, otherwise close.
QList<qreal> growthShares(const QList<QQuickLayout::Hints> &items, const QList<qreal> &sizes, QList<bool> candidates) {
    const qsizetype count = items.size();
    QList<qreal> shares(count, 0.0);
    const auto weight = [&](qsizetype i) { return std::max(sizes[i], 1.0); };
    const bool stretched =
        std::any_of(items.begin(), items.end(), [](const QQuickLayout::Hints &h) { return h.stretch > 0; });
    qreal totalStretch = 0;
    for (qsizetype i = 0; i < count; ++i)
        if (candidates[i])
            totalStretch += std::max(items[i].stretch, 0);
    if (stretched && totalStretch <= 0)
        for (qsizetype i = 0; i < count; ++i)
            candidates[i] = candidates[i] && items[i].stretch < 0;
    qreal totalSize = 0;
    for (qsizetype i = 0; i < count; ++i)
        if (candidates[i])
            totalSize += weight(i);
    if (totalSize <= 0)
        return shares;
    if (totalStretch <= 0) {
        for (qsizetype i = 0; i < count; ++i)
            if (candidates[i])
                shares[i] = weight(i) / totalSize;
        return shares;
    }
    qreal total = 1;
    qreal behind = 1;     // The factors of the cells that are not ahead of their sizes,
    qreal behindSize = 0; // and the sizes of these cells.
    for (qsizetype i = 0; i < count; ++i) {
        if (!candidates[i])
            continue;
        const qreal factor = std::max(items[i].stretch, 0) / totalStretch;
        const qreal size = weight(i) / totalSize;
        if (factor > size) {
            const qreal bonus = 2 * (factor - size) / (1 - size);
            shares[i] = factor + bonus;
            total += bonus;
            behind -= factor;
        } else {
            behindSize += weight(i);
        }
    }
    qreal used = 0;
    for (qsizetype i = 0; i < count; ++i) {
        if (!candidates[i])
            continue;
        if (items[i].stretch <= 0)
            shares[i] = 0;
        else if (shares[i] <= 0)
            shares[i] = behind * weight(i) / behindSize;
        shares[i] /= total;
        used += shares[i];
    }
    for (qreal &share : shares)
        share /= used;
    return shares;
}

void growCells(const QList<QQuickLayout::Hints> &items, QList<qreal> &sizes, qreal extra) {
    // Up to the maximum sizes first.
    for (int round = 0; round < 32 && extra > 1e-9; ++round) {
        QList<bool> candidates;
        for (qsizetype i = 0; i < items.size(); ++i)
            candidates.append(sizes[i] < items[i].maximum);
        const QList<qreal> shares = growthShares(items, sizes, candidates);
        qreal used = 0;
        for (qsizetype i = 0; i < items.size(); ++i) {
            const qreal grown = std::min(sizes[i] + extra * shares[i], std::max(items[i].maximum, sizes[i]));
            used += grown - sizes[i];
            sizes[i] = grown;
        }
        if (used <= 0)
            break;
        extra -= used;
    }
    // The cells take the space that no item can fill, and the items are aligned in them.
    if (extra > 1e-9) {
        const QList<qreal> shares = growthShares(items, sizes, QList<bool>(items.size(), true));
        for (qsizetype i = 0; i < items.size(); ++i)
            sizes[i] += extra * shares[i];
    }
}

void shrinkCells(const QList<QQuickLayout::Hints> &items, QList<qreal> &sizes, qreal deficit) {
    // Toward the minimum sizes. Cells that can give more give more than in proportion at first, and all reach
    // their minimum sizes together.
    for (int round = 0; round < 32 && deficit > 1e-9; ++round) {
        qreal room = 0;
        qreal weights = 0;
        for (qsizetype i = 0; i < items.size(); ++i) {
            const qreal r = std::max(sizes[i] - items[i].minimum, 0.0);
            room += r;
            weights += r * std::sqrt(r);
        }
        if (room <= 1e-9)
            break;
        const qreal taken = std::min(deficit, room);
        const qreal even = 1 - std::sqrt(1 - taken / room);
        qreal used = 0;
        for (qsizetype i = 0; i < items.size(); ++i) {
            const qreal r = std::max(sizes[i] - items[i].minimum, 0.0);
            const qreal share = even * r / room + (1 - even) * r * std::sqrt(r) / weights;
            const qreal cut = std::min(taken * share, r);
            sizes[i] -= cut;
            used += cut;
        }
        deficit -= used;
    }
}

} // namespace

QList<qreal> QQuickLayout::distribute(const QList<Hints> &items, qreal available, qreal spacing) {
    QList<qreal> sizes;
    if (items.isEmpty())
        return sizes;
    const qreal space = available - spacing * static_cast<qreal>(items.size() - 1);
    qreal total = 0;
    for (const Hints &h : items) {
        sizes.append(h.preferred);
        total += h.preferred;
    }
    if (space > total)
        growCells(items, sizes, space - total);
    else if (space < total)
        shrinkCells(items, sizes, total - space);
    return sizes;
}

void QQuickLayout::place(QQuickItem *item, const QRectF &cell, Qt::Alignment defaultAlignment,
                         Qt::LayoutDirection direction) {
    auto *attached = qobject_cast<QQuickLayoutAttached *>(qmlAttachedPropertiesObject<QQuickLayout>(item, false));
    Qt::Alignment alignment = attached ? attached->alignment() : Qt::Alignment();
    if (!(alignment & Qt::AlignHorizontal_Mask))
        alignment |= defaultAlignment & Qt::AlignHorizontal_Mask;
    if (!(alignment & Qt::AlignVertical_Mask))
        alignment |= defaultAlignment & Qt::AlignVertical_Mask;
    // From right to left, left and right change places.
    if (direction == Qt::RightToLeft && (alignment & (Qt::AlignLeft | Qt::AlignRight)))
        alignment ^= Qt::AlignLeft | Qt::AlignRight;
    const Hints hh = hints(item, Qt::Horizontal);
    const Hints vh = hints(item, Qt::Vertical);
    const QRectF inner = cell.adjusted(hh.marginBefore, vh.marginBefore, -hh.marginAfter, -vh.marginAfter);
    const qreal width = hh.fill ? clampSize(inner.width(), hh.minimum, hh.maximum)
                                : std::min(hh.preferred, std::max(inner.width(), hh.minimum));
    const qreal height = vh.fill ? clampSize(inner.height(), vh.minimum, vh.maximum)
                                 : std::min(vh.preferred, std::max(inner.height(), vh.minimum));
    qreal x = inner.x();
    if (alignment & Qt::AlignRight)
        x = inner.right() - width;
    else if (alignment & Qt::AlignHCenter)
        x = inner.x() + (inner.width() - width) / 2;
    qreal y = inner.y();
    if (alignment & Qt::AlignBottom)
        y = inner.bottom() - height;
    else if (alignment & Qt::AlignVCenter)
        y = inner.y() + (inner.height() - height) / 2;
    item->setPosition(QPointF(std::round(x), std::round(y)));
    item->setSize(QSizeF(width, height));
}

QList<QQuickItem *> QQuickLayout::layoutItems() const {
    QList<QQuickItem *> items;
    for (QQuickItem *child : childItems())
        if (includes(child))
            items.append(child);
    return items;
}

void QQuickLayout::invalidate() {
    if (!isComponentComplete() || m_inLayout)
        return;
    if (window())
        polish();
    else
        rearrange();
}

void QQuickLayout::rearrange() {
    if (m_inLayout)
        return;
    m_inLayout = true;
    const QList<QQuickItem *> items = layoutItems();
    const QRectF before(0, 0, width(), height());
    const QSizeF implicit = arrange(items, before);
    setImplicitSize(implicit.width(), implicit.height());
    // Taking its implicit size may have resized the layout: place the items again in the new size.
    if (QSizeF(width(), height()) != before.size())
        arrange(items, QRectF(0, 0, width(), height()));
    m_inLayout = false;
    updateLimits();
}

// The layout around this one sizes it by what its items allow: tell it when that changes.
void QQuickLayout::updateLimits() {
    auto *outer = qobject_cast<QQuickLayout *>(parentItem());
    if (!outer)
        return;
    const Limits width = limits(Qt::Horizontal);
    const Limits height = limits(Qt::Vertical);
    if (width == m_widthLimits && height == m_heightLimits)
        return;
    m_widthLimits = width;
    m_heightLimits = height;
    outer->invalidate();
}

void QQuickLayout::watch(QQuickItem *child, bool on) {
    QQuickItemPrivate *cd = QQuickItemPrivate::get(child);
    if (on)
        cd->addChangeListener(this, QQuickItemChangeListener::Geometry | QQuickItemChangeListener::Visibility |
                                        QQuickItemChangeListener::ImplicitWidth |
                                        QQuickItemChangeListener::ImplicitHeight |
                                        QQuickItemChangeListener::SiblingOrder | QQuickItemChangeListener::Destroyed);
    else
        cd->removeChangeListener(this);
}

void QQuickLayout::componentComplete() {
    QQuickItem::componentComplete();
    rearrange();
}

void QQuickLayout::itemChange(ItemChange change, const ItemChangeData &value) {
    if (change == ItemChildAddedChange && value.item) {
        watch(value.item, true);
        invalidate();
    } else if (change == ItemChildRemovedChange && value.item) {
        watch(value.item, false);
        invalidate();
    }
    QQuickItem::itemChange(change, value);
}

void QQuickLayout::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size())
        invalidate();
}

void QQuickLayout::updatePolish() { rearrange(); }

void QQuickLayout::itemGeometryChanged(QQuickItem *item, const QRectF &oldGeometry) {
    if (!m_inLayout && item->size() != oldGeometry.size())
        invalidate();
}
void QQuickLayout::itemVisibilityChanged(QQuickItem *) { invalidate(); }
void QQuickLayout::itemImplicitWidthChanged(QQuickItem *) { invalidate(); }
void QQuickLayout::itemImplicitHeightChanged(QQuickItem *) { invalidate(); }
void QQuickLayout::itemSiblingOrderChanged(QQuickItem *) { invalidate(); }
void QQuickLayout::itemDestroyed(QQuickItem *item) { QQuickItemPrivate::get(item)->removeChangeListener(this); }

// ---- RowLayout and ColumnLayout ----

QQuickLinearLayout::QQuickLinearLayout(Qt::Orientation orientation, QQuickItem *parent)
    : QQuickLayout(parent), m_orientation(orientation) {}

void QQuickLinearLayout::setSpacing(qreal spacing) {
    if (m_spacing == spacing)
        return;
    m_spacing = spacing;
    emit spacingChanged();
    invalidate();
}

void QQuickLinearLayout::setLayoutDirection(Qt::LayoutDirection direction) {
    if (m_direction == direction)
        return;
    m_direction = direction;
    emit layoutDirectionChanged();
    invalidate();
}

void QQuickLinearLayout::setUniformCellSizes(bool uniform) {
    if (m_uniform == uniform)
        return;
    m_uniform = uniform;
    emit uniformCellSizesChanged();
    invalidate();
}

QSizeF QQuickLinearLayout::arrange(const QList<QQuickItem *> &items, const QRectF &rect) {
    const bool horizontal = m_orientation == Qt::Horizontal;
    const Qt::Orientation cross = horizontal ? Qt::Vertical : Qt::Horizontal;
    QList<Hints> main;
    qreal implicitMain = 0;
    qreal implicitCross = 0;
    qreal largest = 0;
    qreal minimum = 0;
    for (QQuickItem *item : items) {
        main.append(cellHints(hints(item, m_orientation)));
        largest = std::max(largest, main.last().preferred);
        minimum = std::max(minimum, main.last().minimum);
        implicitMain += main.last().preferred;
        implicitCross = std::max(implicitCross, cellHints(hints(item, cross)).preferred);
    }
    const auto count = static_cast<qreal>(items.size());
    if (m_uniform)
        implicitMain = largest * count;
    const qreal spacings = items.isEmpty() ? 0 : m_spacing * (count - 1);
    implicitMain += spacings;

    const qreal length = horizontal ? rect.width() : rect.height();
    // Cells of one size share the space evenly, but keep to the largest minimum size.
    const qreal even = std::max((length - spacings) / std::max(count, 1.0), minimum);
    const QList<qreal> sizes = m_uniform ? QList<qreal>(items.size(), even) : distribute(main, length, m_spacing);
    const bool mirrored = horizontal && m_direction == Qt::RightToLeft;
    qreal position = 0;
    for (qsizetype i = 0; i < items.size(); ++i) {
        const qreal cell = sizes[i];
        QRectF r;
        if (horizontal) {
            const qreal x = mirrored ? rect.width() - position - cell : position;
            r = QRectF(rect.x() + x, rect.y(), cell, rect.height());
        } else {
            r = QRectF(rect.x(), rect.y() + position, rect.width(), cell);
        }
        place(items[i], r, Qt::AlignLeft | Qt::AlignVCenter, m_direction);
        position += cell + m_spacing;
    }
    return horizontal ? QSizeF(implicitMain, implicitCross) : QSizeF(implicitCross, implicitMain);
}

QQuickLayout::Limits QQuickLinearLayout::limits(Qt::Orientation orientation) const {
    const QList<QQuickItem *> items = layoutItems();
    Limits l;
    if (items.isEmpty())
        return l;
    l.maximum = 0;
    const bool along = orientation == m_orientation;
    for (QQuickItem *item : items) {
        const Hints h = cellHints(hints(item, orientation));
        l.minimum = along && !m_uniform ? l.minimum + h.minimum : std::max(l.minimum, h.minimum);
        l.maximum = along && !m_uniform ? l.maximum + h.maximum : std::max(l.maximum, h.maximum);
    }
    if (along) {
        const auto count = static_cast<qreal>(items.size());
        const qreal cells = m_uniform ? count : 1;
        l.minimum = l.minimum * cells + m_spacing * (count - 1);
        l.maximum = l.maximum * cells + m_spacing * (count - 1);
    }
    return l;
}

// ---- GridLayout ----

QQuickGridLayout::QQuickGridLayout(QQuickItem *parent) : QQuickLayout(parent) {}

#define NT_GRID_SETTER(Type, Name, member, signal)                                                                     \
    void QQuickGridLayout::Name(Type value) {                                                                          \
        if (member == value)                                                                                           \
            return;                                                                                                    \
        member = value;                                                                                                \
        emit signal();                                                                                                 \
        invalidate();                                                                                                  \
    }

NT_GRID_SETTER(qreal, setColumnSpacing, m_columnSpacing, columnSpacingChanged)
NT_GRID_SETTER(qreal, setRowSpacing, m_rowSpacing, rowSpacingChanged)
NT_GRID_SETTER(int, setColumns, m_columns, columnsChanged)
NT_GRID_SETTER(int, setRows, m_rows, rowsChanged)
NT_GRID_SETTER(Flow, setFlow, m_flow, flowChanged)
NT_GRID_SETTER(Qt::LayoutDirection, setLayoutDirection, m_direction, layoutDirectionChanged)
NT_GRID_SETTER(bool, setUniformCellWidths, m_uniformWidths, uniformCellWidthsChanged)
NT_GRID_SETTER(bool, setUniformCellHeights, m_uniformHeights, uniformCellHeightsChanged)
#undef NT_GRID_SETTER

namespace {

struct Cell {
    QQuickItem *item = nullptr;
    int row = 0;
    int column = 0;
    int rowSpan = 1;
    int columnSpan = 1;
};

// The sizes of the columns or rows of a grid: each takes the largest of its items, and grows with the others under an
// item that spans them until that item fits.
QList<QQuickLayout::Hints> trackHints(const QList<Cell> &cells, int count, Qt::Orientation orientation, qreal spacing,
                                      bool uniform) {
    const bool horizontal = orientation == Qt::Horizontal;
    QList<QQuickLayout::Hints> tracks(count);
    QList<bool> own(count, false); // Whether an item is in the track alone.
    for (const Cell &cell : cells) {
        const int span = horizontal ? cell.columnSpan : cell.rowSpan;
        if (span != 1)
            continue;
        const int index = horizontal ? cell.column : cell.row;
        const QQuickLayout::Hints h = QQuickLayout::cellHints(QQuickLayout::hints(cell.item, orientation));
        QQuickLayout::Hints &t = tracks[index];
        t.minimum = std::max(t.minimum, h.minimum);
        t.preferred = std::max(t.preferred, h.preferred);
        t.maximum = std::max(t.maximum, h.maximum);
        t.stretch = std::max(t.stretch, h.stretch);
        own[index] = true;
    }
    for (const Cell &cell : cells) {
        const int span = horizontal ? cell.columnSpan : cell.rowSpan;
        if (span == 1)
            continue;
        const int first = horizontal ? cell.column : cell.row;
        const int last = std::min(first + span, count) - 1;
        const QQuickLayout::Hints h = QQuickLayout::cellHints(QQuickLayout::hints(cell.item, orientation));
        const qreal spacings = spacing * static_cast<qreal>(last - first);
        QList<QQuickLayout::Hints> under;
        qreal minimum = spacings;
        qreal preferred = spacings;
        qreal maximum = spacings;
        for (int i = first; i <= last; ++i) {
            QQuickLayout::Hints &t = tracks[i];
            // A track with no item of its own takes what the item that spans it wants.
            if (!own[i]) {
                t.stretch = std::max(t.stretch, h.stretch);
                if (h.maximum > h.preferred)
                    t.maximum = h.maximum;
            }
            under.append(t);
            if (!own[i])
                under.last().maximum = infinity;
            minimum += t.minimum;
            preferred += t.preferred;
            maximum += under.last().maximum;
        }
        // An item that can shrink does not widen tracks that cannot grow; one that cannot does.
        const qreal need = std::min(h.preferred, std::max(maximum, h.minimum));
        if (need > preferred) {
            const QList<qreal> sizes = QQuickLayout::distribute(under, need, spacing);
            for (int i = first; i <= last; ++i)
                tracks[i].preferred = sizes[i - first];
            preferred = need;
        }
        if (h.minimum > minimum && preferred > minimum) {
            const qreal part = std::min((h.minimum - minimum) / (preferred - minimum), 1.0);
            for (int i = first; i <= last; ++i)
                tracks[i].minimum += (tracks[i].preferred - tracks[i].minimum) * part;
        }
    }
    QQuickLayout::Hints largest;
    for (QQuickLayout::Hints &t : tracks) {
        t.maximum = std::max(t.maximum, t.preferred);
        largest.minimum = std::max(largest.minimum, t.minimum);
        largest.preferred = std::max(largest.preferred, t.preferred);
        largest.maximum = std::max(largest.maximum, t.maximum);
    }
    if (uniform)
        std::fill(tracks.begin(), tracks.end(), largest);
    return tracks;
}

// Finds each item's cell: the one it names, or the next free one in the flow by rows or by columns, of which a row
// or column has `limit` if that is positive.
QList<Cell> gridCells(const QList<QQuickItem *> &items, bool byRows, int limit) {
    std::set<std::pair<int, int>> taken;
    QList<Cell> cells;
    int cursorRow = 0;
    int cursorColumn = 0;
    const auto advance = [&]() {
        if (byRows) {
            if (limit > 0 && ++cursorColumn >= limit) {
                cursorColumn = 0;
                ++cursorRow;
            } else if (limit <= 0) {
                ++cursorColumn;
            }
        } else {
            if (limit > 0 && ++cursorRow >= limit) {
                cursorRow = 0;
                ++cursorColumn;
            } else if (limit <= 0) {
                ++cursorRow;
            }
        }
    };
    const auto fits = [&](int row, int column, int rowSpan, int columnSpan) {
        for (int r = row; r < row + rowSpan; ++r)
            for (int c = column; c < column + columnSpan; ++c)
                if (taken.count({r, c}))
                    return false;
        return true;
    };
    for (QQuickItem *item : items) {
        auto *attached = qobject_cast<QQuickLayoutAttached *>(qmlAttachedPropertiesObject<QQuickLayout>(item, false));
        Cell cell;
        cell.item = item;
        cell.rowSpan = attached ? attached->rowSpan() : 1;
        cell.columnSpan = attached ? attached->columnSpan() : 1;
        if (byRows && limit > 0)
            cell.columnSpan = std::min(cell.columnSpan, limit);
        if (!byRows && limit > 0)
            cell.rowSpan = std::min(cell.rowSpan, limit);
        if (attached && attached->row() >= 0 && attached->column() >= 0) {
            cell.row = attached->row();
            cell.column = attached->column();
        } else {
            if (attached && byRows && attached->row() >= 0 && attached->row() > cursorRow) {
                cursorRow = attached->row();
                cursorColumn = 0;
            }
            if (attached && attached->column() >= 0) {
                if (byRows) {
                    if (attached->column() < cursorColumn)
                        ++cursorRow;
                    cursorColumn = attached->column();
                }
            }
            for (int guard = 0; guard < 100000; ++guard) {
                const bool overflows =
                    limit > 0 && (byRows ? cursorColumn + cell.columnSpan > limit : cursorRow + cell.rowSpan > limit);
                if (!overflows && fits(cursorRow, cursorColumn, cell.rowSpan, cell.columnSpan))
                    break;
                advance();
            }
            cell.row = cursorRow;
            cell.column = cursorColumn;
        }
        for (int r = cell.row; r < cell.row + cell.rowSpan; ++r)
            for (int c = cell.column; c < cell.column + cell.columnSpan; ++c)
                taken.insert({r, c});
        cells.append(cell);
    }
    return cells;
}

// The number of columns or rows that the cells take.
int trackCount(const QList<Cell> &cells, Qt::Orientation orientation) {
    int count = 0;
    for (const Cell &cell : cells)
        count =
            std::max(count, orientation == Qt::Horizontal ? cell.column + cell.columnSpan : cell.row + cell.rowSpan);
    return count;
}

} // namespace

QSizeF QQuickGridLayout::arrange(const QList<QQuickItem *> &items, const QRectF &rect) {
    const bool byRows = m_flow == LeftToRight;
    const QList<Cell> cells = gridCells(items, byRows, byRows ? m_columns : m_rows);
    const int columnCount = trackCount(cells, Qt::Horizontal);
    const int rowCount = trackCount(cells, Qt::Vertical);
    const QList<Hints> columns = trackHints(cells, columnCount, Qt::Horizontal, m_columnSpacing, m_uniformWidths);
    const QList<Hints> rows = trackHints(cells, rowCount, Qt::Vertical, m_rowSpacing, m_uniformHeights);
    QSizeF implicit(0, 0);
    for (const Hints &h : columns)
        implicit.rwidth() += h.preferred;
    for (const Hints &h : rows)
        implicit.rheight() += h.preferred;
    if (columnCount > 0)
        implicit.rwidth() += m_columnSpacing * (columnCount - 1);
    if (rowCount > 0)
        implicit.rheight() += m_rowSpacing * (rowCount - 1);

    const QList<qreal> widths = distribute(columns, rect.width(), m_columnSpacing);
    const QList<qreal> heights = distribute(rows, rect.height(), m_rowSpacing);
    QList<qreal> xs;
    qreal x = 0;
    for (qreal w : widths) {
        xs.append(x);
        x += w + m_columnSpacing;
    }
    QList<qreal> ys;
    qreal y = 0;
    for (qreal h : heights) {
        ys.append(y);
        y += h + m_rowSpacing;
    }
    for (const Cell &cell : cells) {
        const int lastColumn = cell.column + cell.columnSpan - 1;
        const int lastRow = cell.row + cell.rowSpan - 1;
        qreal left = xs[cell.column];
        const qreal width = xs[lastColumn] + widths[lastColumn] - left;
        const qreal top = ys[cell.row];
        const qreal height = ys[lastRow] + heights[lastRow] - top;
        if (m_direction == Qt::RightToLeft)
            left = rect.width() - left - width;
        place(cell.item, QRectF(rect.x() + left, rect.y() + top, width, height), Qt::AlignLeft | Qt::AlignVCenter,
              m_direction);
    }
    return implicit;
}

QQuickLayout::Limits QQuickGridLayout::limits(Qt::Orientation orientation) const {
    const bool byRows = m_flow == LeftToRight;
    const bool horizontal = orientation == Qt::Horizontal;
    const QList<Cell> cells = gridCells(layoutItems(), byRows, byRows ? m_columns : m_rows);
    Limits l;
    if (cells.isEmpty())
        return l;
    const qreal spacing = horizontal ? m_columnSpacing : m_rowSpacing;
    const QList<Hints> tracks = trackHints(cells, trackCount(cells, orientation), orientation, spacing,
                                           horizontal ? m_uniformWidths : m_uniformHeights);
    l.minimum = l.maximum = spacing * static_cast<qreal>(tracks.size() - 1);
    for (const Hints &h : tracks) {
        l.minimum += h.minimum;
        l.maximum += h.maximum;
    }
    return l;
}

// ---- StackLayout ----

QQuickStackLayout::QQuickStackLayout(QQuickItem *parent) : QQuickLayout(parent) {}

void QQuickStackLayout::setCurrentIndex(int index) {
    m_explicitIndex = true;
    if (m_currentIndex == index)
        return;
    m_currentIndex = index;
    updateVisibility();
    emit currentIndexChanged();
}

QQuickItem *QQuickStackLayout::itemAt(int index) const {
    const QList<QQuickItem *> items = childItems();
    return index >= 0 && index < items.size() ? items.at(index) : nullptr;
}

void QQuickStackLayout::itemChange(ItemChange change, const ItemChangeData &value) {
    QQuickLayout::itemChange(change, value);
    if (change != ItemChildAddedChange && change != ItemChildRemovedChange)
        return;
    const int count = static_cast<int>(childItems().size());
    if (count != m_count) {
        m_count = count;
        emit countChanged();
    }
    if (!m_explicitIndex && m_currentIndex < 0 && m_count > 0) {
        m_currentIndex = 0;
        emit currentIndexChanged();
    }
    updateVisibility();
}

void QQuickStackLayout::updateVisibility() {
    const QList<QQuickItem *> items = childItems();
    for (qsizetype i = 0; i < items.size(); ++i)
        items[i]->setVisible(i == m_currentIndex);
}

QSizeF QQuickStackLayout::arrange(const QList<QQuickItem *> &items, const QRectF &rect) {
    QSizeF implicit(0, 0);
    for (QQuickItem *item : items) {
        const Hints h = hints(item, Qt::Horizontal);
        const Hints v = hints(item, Qt::Vertical);
        implicit = implicit.expandedTo(
            QSizeF(h.preferred + h.marginBefore + h.marginAfter, v.preferred + v.marginBefore + v.marginAfter));
        // Every page fills the stack, unless it limits its own size.
        const QRectF inner = rect.adjusted(h.marginBefore, v.marginBefore, -h.marginAfter, -v.marginAfter);
        item->setPosition(inner.topLeft());
        item->setSize(QSizeF(std::max(inner.width(), 0.0), std::max(inner.height(), 0.0)));
    }
    return implicit;
}

// A stack takes any size, down to the minimum sizes that its pages set.
QQuickLayout::Limits QQuickStackLayout::limits(Qt::Orientation orientation) const {
    Limits l;
    for (QQuickItem *item : layoutItems()) {
        auto *attached = qobject_cast<QQuickLayoutAttached *>(qmlAttachedPropertiesObject<QQuickLayout>(item, false));
        if (!attached)
            continue;
        const qreal minimum = orientation == Qt::Horizontal
                                  ? attached->minimumWidth() + attached->leftMargin() + attached->rightMargin()
                                  : attached->minimumHeight() + attached->topMargin() + attached->bottomMargin();
        l.minimum = std::max(l.minimum, minimum);
    }
    return l;
}

#include "moc_qquicklayouts_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
