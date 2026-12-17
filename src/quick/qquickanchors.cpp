// MIT License - see LICENSE
#include "qquickanchors_p.h"

#include <cmath>

QQuickAnchors::QQuickAnchors(QQuickItem *item, QObject *parent) : QObject(parent), m_item(item) { relisten(); }

QQuickAnchors::~QQuickAnchors() {
    for (QQuickItem *watched : std::as_const(m_watched))
        QQuickItemPrivate::get(watched)->removeChangeListener(this);
}

void QQuickAnchors::setLine(int index, const QQuickAnchorLine &line) {
    if (m_lines[index] == line)
        return;
    m_lines[index] = line;
    relisten();
    update();
    switch (index) {
    case 0:
        emit leftChanged();
        break;
    case 1:
        emit rightChanged();
        break;
    case 2:
        emit horizontalCenterChanged();
        break;
    case 3:
        emit topChanged();
        break;
    case 4:
        emit bottomChanged();
        break;
    case 5:
        emit verticalCenterChanged();
        break;
    default:
        emit baselineChanged();
        break;
    }
}

void QQuickAnchors::relisten() {
    for (QQuickItem *watched : std::as_const(m_watched))
        QQuickItemPrivate::get(watched)->removeChangeListener(this);
    m_watched.clear();
    auto watch = [this](QQuickItem *item) {
        if (item && !m_watched.contains(item))
            m_watched.append(item);
    };
    watch(m_item);
    for (const QQuickAnchorLine &line : m_lines)
        watch(line.item);
    watch(m_fill);
    watch(m_centerIn);
    for (QQuickItem *watched : std::as_const(m_watched)) {
        int types = QQuickItemChangeListener::Destroyed | QQuickItemChangeListener::Parent;
        if (watched != m_item)
            types |= QQuickItemChangeListener::Geometry;
        QQuickItemPrivate::get(watched)->addChangeListener(this, types);
    }
}

qreal QQuickAnchors::linePosition(const QQuickAnchorLine &line, bool horizontal) const {
    QQuickItem *target = line.item;
    QQuickItem *parent = m_item->parentItem();
    QPointF origin;
    if (target != parent)
        origin = parent ? target->mapToItem(parent, QPointF(0, 0)) : target->position();
    switch (line.anchorLine) {
    case QQuickAnchorLine::Left:
        return origin.x();
    case QQuickAnchorLine::Right:
        return origin.x() + target->width();
    case QQuickAnchorLine::HCenter:
        return origin.x() + target->width() / 2;
    case QQuickAnchorLine::Top:
        return origin.y();
    case QQuickAnchorLine::Bottom:
        return origin.y() + target->height();
    case QQuickAnchorLine::VCenter:
        return origin.y() + target->height() / 2;
    case QQuickAnchorLine::Baseline:
        return origin.y() + target->baselineOffset();
    default:
        return horizontal ? origin.x() : origin.y();
    }
}

static bool isValidLine(const QQuickAnchorLine &line, bool horizontal) {
    if (!line.item)
        return false;
    const int mask = horizontal ? QQuickAnchorLine::Horizontal_Mask : QQuickAnchorLine::Vertical_Mask;
    return (line.anchorLine & mask) != 0;
}

void QQuickAnchors::update() {
    if (m_updating || !m_item)
        return;
    m_updating = true;
    QQuickItem *parent = m_item->parentItem();

    auto targetRect = [parent](QQuickItem *target) {
        const QPointF origin =
            target == parent ? QPointF() : (parent ? target->mapToItem(parent, QPointF(0, 0)) : target->position());
        return QRectF(origin, target->size());
    };

    // Horizontal.
    if (m_fill) {
        const QRectF r = targetRect(m_fill);
        m_item->setX(r.x() + leftMargin());
        m_item->setWidth(r.width() - leftMargin() - rightMargin());
    } else if (m_centerIn) {
        const QRectF r = targetRect(m_centerIn);
        qreal x = r.x() + r.width() / 2 - m_item->width() / 2 + m_hOffset;
        m_item->setX(m_alignWhenCentered ? std::round(x) : x);
    } else {
        const bool hasLeft = isValidLine(m_lines[0], true);
        const bool hasRight = isValidLine(m_lines[1], true);
        const bool hasCenter = isValidLine(m_lines[2], true);
        const qreal l = hasLeft ? linePosition(m_lines[0], true) + leftMargin() : 0;
        const qreal r = hasRight ? linePosition(m_lines[1], true) - rightMargin() : 0;
        const qreal c = hasCenter ? linePosition(m_lines[2], true) + m_hOffset : 0;
        if (hasLeft && hasRight) {
            m_item->setX(l);
            m_item->setWidth(r - l);
        } else if (hasLeft && hasCenter) {
            m_item->setX(l);
            m_item->setWidth(2 * (c - l));
        } else if (hasRight && hasCenter) {
            m_item->setWidth(2 * (r - c));
            m_item->setX(r - m_item->width());
        } else if (hasLeft) {
            m_item->setX(l);
        } else if (hasRight) {
            m_item->setX(r - m_item->width());
        } else if (hasCenter) {
            const qreal x = c - m_item->width() / 2;
            m_item->setX(m_alignWhenCentered ? std::round(x) : x);
        }
    }

    // Vertical.
    if (m_fill) {
        const QRectF r = targetRect(m_fill);
        m_item->setY(r.y() + topMargin());
        m_item->setHeight(r.height() - topMargin() - bottomMargin());
    } else if (m_centerIn) {
        const QRectF r = targetRect(m_centerIn);
        qreal y = r.y() + r.height() / 2 - m_item->height() / 2 + m_vOffset;
        m_item->setY(m_alignWhenCentered ? std::round(y) : y);
    } else {
        const bool hasTop = isValidLine(m_lines[3], false);
        const bool hasBottom = isValidLine(m_lines[4], false);
        const bool hasCenter = isValidLine(m_lines[5], false);
        const bool hasBaseline = isValidLine(m_lines[6], false);
        const qreal t = hasTop ? linePosition(m_lines[3], false) + topMargin() : 0;
        const qreal b = hasBottom ? linePosition(m_lines[4], false) - bottomMargin() : 0;
        const qreal c = hasCenter ? linePosition(m_lines[5], false) + m_vOffset : 0;
        if (hasTop && hasBottom) {
            m_item->setY(t);
            m_item->setHeight(b - t);
        } else if (hasTop && hasCenter) {
            m_item->setY(t);
            m_item->setHeight(2 * (c - t));
        } else if (hasBottom && hasCenter) {
            m_item->setHeight(2 * (b - c));
            m_item->setY(b - m_item->height());
        } else if (hasTop) {
            m_item->setY(t);
        } else if (hasBottom) {
            m_item->setY(b - m_item->height());
        } else if (hasCenter) {
            const qreal y = c - m_item->height() / 2;
            m_item->setY(m_alignWhenCentered ? std::round(y) : y);
        } else if (hasBaseline) {
            m_item->setY(linePosition(m_lines[6], false) + m_baselineOffset - m_item->baselineOffset());
        }
    }
    m_updating = false;
}

void QQuickAnchors::setMargins(qreal margins) {
    if (qFuzzyCompare(margins, m_margins) && !(qFuzzyIsNull(margins) != qFuzzyIsNull(m_margins)))
        return;
    m_margins = margins;
    update();
    emit marginsChanged();
    if (!m_leftSet)
        emit leftMarginChanged();
    if (!m_rightSet)
        emit rightMarginChanged();
    if (!m_topSet)
        emit topMarginChanged();
    if (!m_bottomSet)
        emit bottomMarginChanged();
}

void QQuickAnchors::setLeftMargin(qreal m) {
    m_leftSet = true;
    m_left = m;
    update();
    emit leftMarginChanged();
}

void QQuickAnchors::resetLeftMargin() {
    m_leftSet = false;
    update();
    emit leftMarginChanged();
}

void QQuickAnchors::setRightMargin(qreal m) {
    m_rightSet = true;
    m_right = m;
    update();
    emit rightMarginChanged();
}

void QQuickAnchors::resetRightMargin() {
    m_rightSet = false;
    update();
    emit rightMarginChanged();
}

void QQuickAnchors::setTopMargin(qreal m) {
    m_topSet = true;
    m_top = m;
    update();
    emit topMarginChanged();
}

void QQuickAnchors::resetTopMargin() {
    m_topSet = false;
    update();
    emit topMarginChanged();
}

void QQuickAnchors::setBottomMargin(qreal m) {
    m_bottomSet = true;
    m_bottom = m;
    update();
    emit bottomMarginChanged();
}

void QQuickAnchors::resetBottomMargin() {
    m_bottomSet = false;
    update();
    emit bottomMarginChanged();
}

void QQuickAnchors::setHorizontalCenterOffset(qreal o) {
    m_hOffset = o;
    update();
    emit horizontalCenterOffsetChanged();
}

void QQuickAnchors::setVerticalCenterOffset(qreal o) {
    m_vOffset = o;
    update();
    emit verticalCenterOffsetChanged();
}

void QQuickAnchors::setBaselineOffset(qreal o) {
    m_baselineOffset = o;
    update();
    emit baselineOffsetChanged();
}

void QQuickAnchors::setFill(QQuickItem *item) {
    if (m_fill == item)
        return;
    m_fill = item;
    relisten();
    update();
    emit fillChanged();
}

void QQuickAnchors::setCenterIn(QQuickItem *item) {
    if (m_centerIn == item)
        return;
    m_centerIn = item;
    relisten();
    update();
    emit centerInChanged();
}

void QQuickAnchors::setAlignWhenCentered(bool aligned) {
    if (m_alignWhenCentered == aligned)
        return;
    m_alignWhenCentered = aligned;
    update();
    emit centerAlignedChanged();
}

QQuickAnchors::Anchors QQuickAnchors::usedAnchors() const {
    Anchors used;
    static const Anchor flags[7] = {LeftAnchor,   RightAnchor,   HCenterAnchor, TopAnchor,
                                    BottomAnchor, VCenterAnchor, BaselineAnchor};
    for (int i = 0; i < 7; ++i)
        if (m_lines[i].item)
            used |= flags[i];
    if (m_fill)
        used |= Anchors(LeftAnchor | RightAnchor | TopAnchor | BottomAnchor);
    if (m_centerIn)
        used |= Anchors(HCenterAnchor | VCenterAnchor);
    return used;
}

bool QQuickAnchors::isHorizontallyAnchored() const { return (usedAnchors() & Horizontal_Mask) != 0; }

bool QQuickAnchors::isVerticallyAnchored() const { return (usedAnchors() & Vertical_Mask) != 0; }

void QQuickAnchors::itemGeometryChanged(QQuickItem *item, const QRectF &oldGeometry) {
    (void)item;
    (void)oldGeometry;
    update();
}

void QQuickAnchors::itemParentChanged(QQuickItem *item, QQuickItem *parent) {
    (void)item;
    (void)parent;
    update();
}

void QQuickAnchors::itemDestroyed(QQuickItem *item) {
    if (item == m_item)
        return;
    for (QQuickAnchorLine &line : m_lines)
        if (line.item == item)
            line = QQuickAnchorLine();
    if (m_fill == item)
        m_fill = nullptr;
    if (m_centerIn == item)
        m_centerIn = nullptr;
    QQuickItemPrivate::get(item)->removeChangeListener(this);
    m_watched.removeAll(item);
}

#include "moc_qquickanchors_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
