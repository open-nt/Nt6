// MIT License - see LICENSE
#include "qquicktableviewdelegate_p.h"

#include "qquicktableview_p.h"
#include "qquicktreeview_p.h"

#include <QtGui/qevent.h>
#include <QtGui/qpainterpath.h>
#include <QtQml/qqml.h>

#include <algorithm>

namespace {

// The arrow of a tree's indicator: pointing right when the row is collapsed, down when it is expanded.
void paintTreeIndicator(QPainter *painter, const QSizeF &size, bool expanded, bool enabled) {
    const qreal s = std::min(size.width(), size.height()) * 0.5;
    const QPointF c(size.width() / 2, size.height() / 2);
    QPainterPath arrow;
    if (expanded) {
        arrow.moveTo(c + QPointF(-s / 2, -s / 4));
        arrow.lineTo(c + QPointF(s / 2, -s / 4));
        arrow.lineTo(c + QPointF(0, s / 4 + s / 8));
    } else {
        arrow.moveTo(c + QPointF(-s / 4, -s / 2));
        arrow.lineTo(c + QPointF(s / 4 + s / 8, 0));
        arrow.lineTo(c + QPointF(-s / 4, s / 2));
    }
    arrow.closeSubpath();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);
    painter->setBrush(QQuickControlPaint::dimmed(QQuickControlColors::buttonText(), enabled));
    painter->drawPath(arrow);
}

} // namespace

// QQuickTableViewDelegate

QQuickTableViewDelegate::QQuickTableViewDelegate(QQuickItem *parent) : QQuickItemDelegate(parent) {
    setFocusPolicy(Qt::NoFocus);
    setPadding(8);
    setTopPadding(4);
    setBottomPadding(4);
    setDefaultBackground(makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            const QRectF r(QPointF(), size);
            const QQuickTableView *view = tableView();
            if (view && view->alternatingRows() && m_model.toMap().value(QStringLiteral("row")).toInt() % 2 == 1)
                painter->fillRect(r, QQuickControlColors::window());
            if (m_selected)
                painter->fillRect(r, QQuickControlPaint::dimmed(QQuickControlColors::accent(), isEnabled()));
            else if (isDown())
                painter->fillRect(r, QQuickControlColors::buttonDown());
            else if (isHovered())
                painter->fillRect(r, QQuickControlColors::buttonHovered());
            if (m_current) {
                painter->setPen(QPen(QQuickControlColors::accent(), 1));
                painter->setBrush(Qt::NoBrush);
                painter->drawRect(r.adjusted(0.5, 0.5, -0.5, -0.5));
            }
        },
        50, 24));
}

void QQuickTableViewDelegate::setCurrent(bool current) {
    if (m_current == current)
        return;
    m_current = current;
    emit currentChanged();
    updateVisuals();
}

void QQuickTableViewDelegate::setSelected(bool selected) {
    if (m_selected == selected)
        return;
    m_selected = selected;
    emit selectedChanged();
    setHighlighted(selected);
    updateVisuals();
}

void QQuickTableViewDelegate::setEditing(bool editing) {
    if (m_editing == editing)
        return;
    m_editing = editing;
    emit editingChanged();
    // The editor covers the cell; the text under it is hidden meanwhile.
    if (m_defaultLabel)
        m_defaultLabel->setVisible(!editing);
}

void QQuickTableViewDelegate::setModel(const QVariant &model) {
    m_model = model;
    emit modelChanged();
    updateText();
    updateVisuals();
}

void QQuickTableViewDelegate::updateText() {
    const QVariantMap map = m_model.toMap();
    setText(map.value(QStringLiteral("display")).toString());
}

QQuickTableView *QQuickTableViewDelegate::tableView() const {
    auto *attached = qobject_cast<QQuickTableViewAttached *>(qmlAttachedPropertiesObject<QQuickTableView>(this, false));
    return attached ? attached->view() : nullptr;
}

void QQuickTableViewDelegate::componentComplete() {
    QQuickItemDelegate::componentComplete();
    if (auto *attached =
            qobject_cast<QQuickTableViewAttached *>(qmlAttachedPropertiesObject<QQuickTableView>(this, false)))
        connect(attached, &QQuickTableViewAttached::viewChanged, this, [this] { emit tableViewChanged(); });
    emit tableViewChanged();
}

QColor QQuickTableViewDelegate::defaultLabelColor() const {
    if (!isEnabled())
        return QQuickControlColors::disabledText();
    return m_selected ? QQuickControlColors::accentText() : QQuickControlColors::buttonText();
}

// QQuickTreeViewDelegate

QQuickTreeViewDelegate::QQuickTreeViewDelegate(QQuickItem *parent) : QQuickTableViewDelegate(parent) {
    setSpacing(4);
    setIndicator(makeVisual(
        [this](QPainter *painter, const QSizeF &size) { paintTreeIndicator(painter, size, m_expanded, isEnabled()); },
        16, 16));
    m_ownIndicator = true;
    updateIndent();
}

void QQuickTreeViewDelegate::setTreeView(QQuickTreeView *view) {
    if (m_treeView == view)
        return;
    m_treeView = view;
    emit treeViewChanged();
}

void QQuickTreeViewDelegate::setIsTreeNode(bool isTreeNode) {
    if (m_isTreeNode == isTreeNode)
        return;
    m_isTreeNode = isTreeNode;
    emit isTreeNodeChanged();
    updateIndent();
}

void QQuickTreeViewDelegate::setExpanded(bool expanded) {
    if (m_expanded == expanded)
        return;
    m_expanded = expanded;
    emit expandedChanged();
    updateVisuals();
}

void QQuickTreeViewDelegate::setHasChildren(bool hasChildren) {
    if (m_hasChildren == hasChildren)
        return;
    m_hasChildren = hasChildren;
    emit hasChildrenChanged();
    updateIndent();
}

void QQuickTreeViewDelegate::setDepth(int depth) {
    if (m_depth == depth)
        return;
    m_depth = depth;
    emit depthChanged();
    updateIndent();
}

void QQuickTreeViewDelegate::setIndentation(qreal indentation) {
    if (qFuzzyCompare(m_indentation + 1, indentation + 1))
        return;
    m_indentation = indentation;
    emit indentationChanged();
    updateIndent();
}

void QQuickTreeViewDelegate::setLeftMargin(qreal margin) {
    if (qFuzzyCompare(m_leftMargin + 1, margin + 1))
        return;
    m_leftMargin = margin;
    emit leftMarginChanged();
    updateIndent();
}

void QQuickTreeViewDelegate::setRightMargin(qreal margin) {
    if (qFuzzyCompare(m_rightMargin + 1, margin + 1))
        return;
    m_rightMargin = margin;
    emit rightMarginChanged();
    updateIndent();
}

void QQuickTreeViewDelegate::updateIndent() {
    // Rows without children keep the indicator's room, so that their text lines up with that of their siblings.
    qreal left = m_leftMargin;
    if (m_isTreeNode) {
        left += m_depth * m_indentation;
        if (m_indicator)
            left += m_indicator->implicitWidth() + spacing();
    }
    setLeftPadding(left);
    setRightPadding(m_rightMargin);
    if (m_indicator)
        m_indicator->setVisible(m_isTreeNode && m_hasChildren);
    QQuickTreeViewDelegate::layoutIndicator(); // also from the constructor
}

QRectF QQuickTreeViewDelegate::contentRect() const {
    return QQuickControl::contentRect(); // NOLINT(bugprone-parent-virtual-call): the padding makes room already
}

QSizeF QQuickTreeViewDelegate::implicitControlSize() const {
    return QQuickControl::implicitControlSize(); // NOLINT(bugprone-parent-virtual-call): as contentRect()
}

QRectF QQuickTreeViewDelegate::indicatorRect() const {
    if (!m_indicator)
        return {};
    return QRectF(m_indicator->position(), m_indicator->size());
}

void QQuickTreeViewDelegate::layoutIndicator() {
    if (!m_indicator)
        return;
    if (m_ownIndicator) {
        m_indicator->setWidth(m_indicator->implicitWidth());
        m_indicator->setHeight(m_indicator->implicitHeight());
    }
    const qreal x = m_leftMargin + m_depth * m_indentation;
    m_indicator->setPosition(QPointF(x, topPadding() + (availableHeight() - m_indicator->height()) / 2));
}

void QQuickTreeViewDelegate::mousePressEvent(QMouseEvent *event) {
    m_pressOnIndicator = m_isTreeNode && m_hasChildren && m_indicator && m_indicator->isVisible() &&
                         indicatorRect().contains(event->position());
    QQuickTableViewDelegate::mousePressEvent(event);
}

void QQuickTreeViewDelegate::mouseReleaseEvent(QMouseEvent *event) {
    const bool toggle = m_pressOnIndicator && indicatorRect().contains(event->position());
    m_pressOnIndicator = false;
    QPointer<QQuickTreeView> view = m_treeView;
    int row = -1;
    if (toggle && view && view->pointerNavigationEnabled()) {
        const QPointF center = mapToItem(view->contentItem(), QPointF(width() / 2, height() / 2));
        row = view->cellAtPosition(center, false).y();
    }
    QQuickTableViewDelegate::mouseReleaseEvent(event);
    if (row >= 0 && view)
        view->toggleExpanded(row);
}

/*
    \qmltype TreeViewDelegate
    \inqmlmodule QtQuick.Controls
    \brief A cell of a TreeView with an indicator that expands and collapses its row.

    Implemented by QQuickTreeViewDelegate; see the Nt Quick overview for what is supported.
*/

#include "moc_qquicktableviewdelegate_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
