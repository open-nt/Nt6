// MIT License - see LICENSE
#include "qquickpopup_p.h"

#include <QtGui/qevent.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qpainterpath.h>
#include <QtCore/qdebug.h>
#include <QtCore/qscopedpointer.h>
#include <QtQml/qqml.h>
#include <QtQml/qqmlcomponent.h>
#include <QtQml/qqmlcontext.h>
#include <QtQml/qqmlengine.h>

#include <algorithm>
#include <cmath>

namespace {

void paintBox(QPainter *painter, const QSizeF &size, const QColor &fill, const QColor &border) {
    const QRectF rect = QRectF(QPointF(), size).adjusted(0.5, 0.5, -0.5, -0.5);
    painter->setPen(border.isValid() ? QPen(border, 1) : QPen(Qt::NoPen));
    painter->setBrush(fill.isValid() ? QBrush(fill) : QBrush(Qt::NoBrush));
    painter->drawRect(rect);
}

} // namespace

QQuickOverlay::QQuickOverlay(QQuickItem *parent) : QQuickPaintedItem(parent) {
    setZ(1000000);
    setVisible(false);
    setAcceptedMouseButtons(Qt::AllButtons);
    if (parent) {
        setSize(parent->size());
        QQuickItemPrivate::get(parent)->addChangeListener(this, QQuickItemChangeListener::Geometry);
    }
}

QQuickOverlay::~QQuickOverlay() {
    if (QQuickItem *parent = parentItem())
        QQuickItemPrivate::get(parent)->removeChangeListener(this, QQuickItemChangeListener::Geometry);
}

QQuickOverlay *QQuickOverlay::overlay(QQuickWindow *window) {
    if (!window || !window->contentItem())
        return nullptr;
    QQuickItem *content = window->contentItem();
    const QList<QQuickItem *> children = content->childItems();
    for (QQuickItem *child : children) {
        if (auto *found = dynamic_cast<QQuickOverlay *>(child))
            return found;
    }
    return new QQuickOverlay(content);
}

QQuickOverlayAttached *QQuickOverlay::qmlAttachedProperties(QObject *object) {
    return new QQuickOverlayAttached(object);
}

QQuickOverlayAttached::QQuickOverlayAttached(QObject *object) : QObject(object) {
    follow();
    if (auto *popup = qobject_cast<QQuickPopup *>(object))
        connect(popup, &QQuickPopup::parentChanged, this, [this] {
            follow();
            emit overlayChanged();
        });
}

void QQuickOverlayAttached::follow() {
    disconnect(m_windowConnection);
    auto *item = qobject_cast<QQuickItem *>(parent());
    if (auto *popup = qobject_cast<QQuickPopup *>(parent()))
        item = popup->visualParent();
    if (item)
        m_windowConnection = connect(item, &QQuickItem::windowChanged, this, [this] { emit overlayChanged(); });
}

QQuickItem *QQuickOverlayAttached::overlay() const {
    auto *window = qobject_cast<QQuickWindow *>(parent());
    auto *item = qobject_cast<QQuickItem *>(parent());
    if (auto *popup = qobject_cast<QQuickPopup *>(parent()))
        item = popup->visualParent();
    if (item)
        window = item->window();
    return QQuickOverlay::overlay(window);
}

void QQuickOverlay::itemGeometryChanged(QQuickItem *item, const QRectF &oldGeometry) {
    Q_UNUSED(oldGeometry);
    if (item != parentItem())
        return;
    setSize(item->size());
    for (const QPointer<QQuickPopup> &popup : m_popups) {
        if (popup)
            popup->reposition();
    }
}

void QQuickOverlay::addPopup(QQuickPopup *popup) {
    if (m_popups.contains(popup))
        return;
    m_popups.append(popup);
    updateState();
}

void QQuickOverlay::removePopup(QQuickPopup *popup) {
    m_popups.removeAll(popup);
    updateState();
}

void QQuickOverlay::updateState() {
    m_popups.removeAll(QPointer<QQuickPopup>());
    setVisible(!m_popups.isEmpty());
    update();
}

void QQuickOverlay::paint(QPainter *painter) {
    for (const QPointer<QQuickPopup> &popup : m_popups) {
        if (popup && popup->dim()) {
            painter->fillRect(QRectF(QPointF(), size()), QColor(0, 0, 0, 80));
            return;
        }
    }
}

void QQuickOverlay::mousePressEvent(QMouseEvent *event) {
    const QList<QPointer<QQuickPopup>> popups = m_popups;
    bool block = false;
    bool waitForRelease = false;
    for (auto it = popups.crbegin(); it != popups.crend(); ++it) {
        QQuickPopup *popup = *it;
        if (!popup)
            continue;
        const int policy = popup->closePolicy();
        bool close = (policy & QQuickPopup::CloseOnPressOutside) != 0;
        if (!close && (policy & QQuickPopup::CloseOnPressOutsideParent) && popup->visualParent()) {
            QQuickItem *parent = popup->visualParent();
            close = !parent->contains(mapToItem(parent, event->position()));
        }
        if (policy & (QQuickPopup::CloseOnReleaseOutside | QQuickPopup::CloseOnReleaseOutsideParent))
            waitForRelease = true;
        if (popup->isModal())
            block = true;
        if (close)
            popup->closeByPolicy();
        if (popup->isModal())
            break;
    }
    if (block || waitForRelease)
        event->accept();
    else
        event->ignore();
}

void QQuickOverlay::mouseReleaseEvent(QMouseEvent *event) {
    const QList<QPointer<QQuickPopup>> popups = m_popups;
    for (auto it = popups.crbegin(); it != popups.crend(); ++it) {
        QQuickPopup *popup = *it;
        if (!popup)
            continue;
        const int policy = popup->closePolicy();
        bool close = (policy & QQuickPopup::CloseOnReleaseOutside) != 0;
        if (!close && (policy & QQuickPopup::CloseOnReleaseOutsideParent) && popup->visualParent()) {
            QQuickItem *parent = popup->visualParent();
            close = !parent->contains(mapToItem(parent, event->position()));
        }
        const bool modal = popup->isModal();
        if (close)
            popup->closeByPolicy();
        if (modal)
            break;
    }
    event->accept();
}

void QQuickOverlay::wheelEvent(QWheelEvent *event) {
    for (const QPointer<QQuickPopup> &popup : m_popups) {
        if (popup && popup->isModal()) {
            event->accept();
            return;
        }
    }
    event->ignore();
}

QQuickPopupItem::QQuickPopupItem(QQuickPopup *popup) : m_popup(popup) {
    setPadding(12);
    setVisible(false);
    setDefaultBackground(makeVisual([](QPainter *painter, const QSizeF &size) {
        paintBox(painter, size, QQuickControlColors::base(), QQuickControlColors::border());
    }));
}

void QQuickPopupItem::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Escape && (m_popup->closePolicy() & QQuickPopup::CloseOnEscape)) {
        m_popup->closeByPolicy();
        event->accept();
        return;
    }
    QQuickPage::keyPressEvent(event);
}

void QQuickPopupItem::itemChange(ItemChange change, const ItemChangeData &value) {
    QQuickPage::itemChange(change, value);
    if (change == ItemActiveFocusHasChanged)
        emit m_popup->activeFocusChanged();
}

namespace {

// The changes of an item that a popup placed by it follows.
constexpr int followedChanges =
    QQuickItemChangeListener::Geometry | QQuickItemChangeListener::Parent | QQuickItemChangeListener::Destroyed;

} // namespace

void QQuickPopupFollower::follow(QQuickItem *item) {
    QList<QQuickItem *> chain;
    for (QQuickItem *link = item; link; link = link->parentItem())
        chain.append(link);
    if (chain == m_chain)
        return;
    for (QQuickItem *link : std::as_const(m_chain))
        QQuickItemPrivate::get(link)->removeChangeListener(this, followedChanges);
    m_chain = chain;
    for (QQuickItem *link : std::as_const(m_chain))
        QQuickItemPrivate::get(link)->addChangeListener(this, followedChanges);
}

void QQuickPopupFollower::itemGeometryChanged(QQuickItem *item, const QRectF &oldGeometry) {
    Q_UNUSED(item);
    Q_UNUSED(oldGeometry);
    m_popup->reposition();
}

void QQuickPopupFollower::itemParentChanged(QQuickItem *item, QQuickItem *parent) {
    Q_UNUSED(item);
    Q_UNUSED(parent);
    m_popup->reposition(); // Follows the new ancestors.
}

void QQuickPopupFollower::itemDestroyed(QQuickItem *item) {
    QQuickItemPrivate::get(item)->removeChangeListener(this, followedChanges);
    m_chain.removeAll(item);
}

QQuickPopup::QQuickPopup(QObject *parent) : QObject(parent), m_item(new QQuickPopupItem(this)), m_follower(this) {
    m_item->setParent(this);
    connect(m_item, &QQuickItem::implicitWidthChanged, this, [this] {
        emit implicitWidthChanged();
        sizeChange();
    });
    connect(m_item, &QQuickItem::implicitHeightChanged, this, [this] {
        emit implicitHeightChanged();
        sizeChange();
    });
    connect(m_item, &QQuickItem::widthChanged, this, [this] {
        emit widthChanged();
        emit availableWidthChanged();
        reposition();
    });
    connect(m_item, &QQuickItem::heightChanged, this, [this] {
        emit heightChanged();
        emit availableHeightChanged();
        reposition();
    });
    connect(m_item, &QQuickControl::paddingChanged, this, [this] { emit paddingChanged(); });
    connect(m_item, &QQuickControl::topPaddingChanged, this, [this] { emit paddingChanged(); });
    connect(m_item, &QQuickControl::leftPaddingChanged, this, [this] { emit paddingChanged(); });
    connect(m_item, &QQuickControl::rightPaddingChanged, this, [this] { emit paddingChanged(); });
    connect(m_item, &QQuickControl::bottomPaddingChanged, this, [this] { emit paddingChanged(); });
    connect(m_item, &QQuickControl::fontChanged, this, [this] { emit fontChanged(); });
    connect(m_item, &QQuickControl::backgroundChanged, this, [this] { emit backgroundChanged(); });
    connect(m_item, &QQuickControl::contentItemChanged, this, [this] { emit contentItemChanged(); });
    connect(m_item, &QQuickPane::contentWidthChanged, this, [this] { emit contentWidthChanged(); });
    connect(m_item, &QQuickPane::contentHeightChanged, this, [this] { emit contentHeightChanged(); });
    connect(m_item, &QQuickPane::contentChildrenChanged, this, [this] { emit contentChildrenChanged(); });
    connect(m_item, &QQuickItem::opacityChanged, this, [this] { emit opacityChanged(); });
    sizeChange();
}

QQuickPopup::~QQuickPopup() {
    const QtQuickPrivate::TreeEnd end(this);
    if (m_overlay)
        m_overlay->removePopup(this);
    disconnect(m_parentConnection);
    QObject::disconnect(m_item, nullptr, this, nullptr);
    delete m_item;
    m_item = nullptr;
}

void QQuickPopup::setX(qreal x) {
    if (qFuzzyCompare(m_x, x))
        return;
    m_x = x;
    reposition();
}

void QQuickPopup::setY(qreal y) {
    if (qFuzzyCompare(m_y, y))
        return;
    m_y = y;
    reposition();
}

void QQuickPopup::setZ(qreal z) {
    if (qFuzzyCompare(m_z, z))
        return;
    m_z = z;
    m_item->setZ(z);
    emit zChanged();
}

qreal QQuickPopup::width() const { return m_item->width(); }

void QQuickPopup::setWidth(qreal width) {
    m_width = width;
    sizeChange();
}

void QQuickPopup::resetWidth() {
    m_width = -1;
    sizeChange();
}

qreal QQuickPopup::height() const { return m_item->height(); }

void QQuickPopup::setHeight(qreal height) {
    m_height = height;
    sizeChange();
}

void QQuickPopup::resetHeight() {
    m_height = -1;
    sizeChange();
}

void QQuickPopup::sizeChange() {
    if (!m_item)
        return;
    m_item->setSize(
        QSizeF(m_width >= 0 ? m_width : m_item->implicitWidth(), m_height >= 0 ? m_height : m_item->implicitHeight()));
}

qreal QQuickPopup::implicitWidth() const { return m_item->implicitWidth(); }
void QQuickPopup::setImplicitWidth(qreal width) { m_item->setImplicitWidth(width); }
qreal QQuickPopup::implicitHeight() const { return m_item->implicitHeight(); }
void QQuickPopup::setImplicitHeight(qreal height) { m_item->setImplicitHeight(height); }
qreal QQuickPopup::contentWidth() const { return m_item->contentWidth(); }
void QQuickPopup::setContentWidth(qreal width) { m_item->setContentWidth(width); }
qreal QQuickPopup::contentHeight() const { return m_item->contentHeight(); }
void QQuickPopup::setContentHeight(qreal height) { m_item->setContentHeight(height); }
qreal QQuickPopup::availableWidth() const { return m_item->availableWidth(); }
qreal QQuickPopup::availableHeight() const { return m_item->availableHeight(); }
qreal QQuickPopup::padding() const { return m_item->padding(); }
void QQuickPopup::setPadding(qreal padding) { m_item->setPadding(padding); }
qreal QQuickPopup::topPadding() const { return m_item->topPadding(); }
void QQuickPopup::setTopPadding(qreal padding) { m_item->setTopPadding(padding); }
qreal QQuickPopup::leftPadding() const { return m_item->leftPadding(); }
void QQuickPopup::setLeftPadding(qreal padding) { m_item->setLeftPadding(padding); }
qreal QQuickPopup::rightPadding() const { return m_item->rightPadding(); }
void QQuickPopup::setRightPadding(qreal padding) { m_item->setRightPadding(padding); }
qreal QQuickPopup::bottomPadding() const { return m_item->bottomPadding(); }
void QQuickPopup::setBottomPadding(qreal padding) { m_item->setBottomPadding(padding); }

void QQuickPopup::setMargins(qreal margins) {
    if (qFuzzyCompare(m_margins, margins))
        return;
    m_margins = margins;
    reposition();
    emit marginsChanged();
}

QFont QQuickPopup::font() const { return m_item->font(); }
void QQuickPopup::setFont(const QFont &font) { m_item->setFont(font); }
qreal QQuickPopup::opacity() const { return m_item->opacity(); }
void QQuickPopup::setOpacity(qreal opacity) { m_item->setOpacity(opacity); }
QQuickItem *QQuickPopup::background() const { return m_item->background(); }
void QQuickPopup::setBackground(QQuickItem *background) { m_item->setBackground(background); }
QQuickItem *QQuickPopup::contentItem() const { return m_item->contentItem(); }
void QQuickPopup::setContentItem(QQuickItem *item) { m_item->setContentItem(item); }
QQmlListProperty<QObject> QQuickPopup::contentData() { return m_item->contentData(); }
QQmlListProperty<QQuickItem> QQuickPopup::contentChildren() { return m_item->contentChildren(); }
bool QQuickPopup::hasActiveFocus() const { return m_item->hasActiveFocus(); }

void QQuickPopup::setParentItem(QQuickItem *parent) {
    if (m_parentItem == parent)
        return;
    disconnect(m_parentConnection);
    m_parentItem = parent;
    if (parent)
        m_parentConnection = connect(parent, &QQuickItem::windowChanged, this, [this] {
            if (m_visible && !m_overlay)
                open();
            reposition();
        });
    reposition();
    emit parentChanged();
}

QQuickPopupAnchors *QQuickPopup::anchors() {
    if (!m_anchors) {
        m_anchors = new QQuickPopupAnchors(this);
        connect(m_anchors, &QQuickPopupAnchors::centerInChanged, this, [this] { reposition(); });
    }
    return m_anchors;
}

void QQuickPopupAnchors::setCenterIn(QQuickItem *item) {
    if (m_centerIn == item)
        return;
    m_centerIn = item;
    emit centerInChanged();
}

// Moves the popup without changing the position that was asked for: x and y read where it is.
void QQuickPopup::setEffectivePosition(const QPointF &position) {
    const bool x = !qFuzzyCompare(m_effective.x() + 1, position.x() + 1);
    const bool y = !qFuzzyCompare(m_effective.y() + 1, position.y() + 1);
    m_effective = position;
    if (x)
        emit xChanged();
    if (y)
        emit yChanged();
}

QQuickItem *QQuickPopup::visualParent() const {
    if (m_parentItem)
        return m_parentItem;
    for (QObject *object = QObject::parent(); object; object = object->parent()) {
        // One made in a container is placed in its content, as the items made there are.
        if (auto *pane = qobject_cast<QQuickPane *>(object); pane && pane->contentItem())
            return pane->contentItem();
        if (auto *item = qobject_cast<QQuickItem *>(object))
            return item;
        if (auto *popup = qobject_cast<QQuickPopup *>(object); popup && popup->contentItem())
            return popup->contentItem();
        if (auto *window = qobject_cast<QQuickApplicationWindow *>(object))
            return window->applicationContentItem();
        if (auto *window = qobject_cast<QQuickWindow *>(object))
            return window->contentItem();
    }
    return nullptr;
}

void QQuickPopup::reposition() {
    if (!m_item)
        return;
    if (!m_overlay) {
        // A closed popup is centered when it opens.
        if (!isCentered())
            showRequestedPosition();
        return;
    }
    QQuickItem *parent = visualParent();
    QQuickItem *center = m_anchors ? m_anchors->centerIn() : nullptr;
    QQuickItem *origin = center == m_overlay ? center : parent;
    m_follower.follow(origin);
    if (center && center != parent && center != m_overlay) {
        qWarning("QML Popup: Popup can only be centered within its immediate parent or Overlay.overlay");
        m_item->setPosition(QPointF());
        setEffectivePosition(QPointF());
        return;
    }
    QPointF effective(m_x, m_y);
    if (center)
        // The center line is on a whole pixel, as in Qt; the popup need not be.
        effective = QPointF(std::round(center->width() / 2) - m_item->width() / 2,
                            std::round(center->height() / 2) - m_item->height() / 2);
    const QPointF wanted = origin ? origin->mapToItem(m_overlay, effective) : effective;
    QPointF pos = wanted;
    if (m_margins >= 0) {
        const qreal maxX = m_overlay->width() - m_item->width() - m_margins;
        const qreal maxY = m_overlay->height() - m_item->height() - m_margins;
        pos.setX(std::max(m_margins, std::min(pos.x(), maxX)));
        pos.setY(std::max(m_margins, std::min(pos.y(), maxY)));
    }
    if (pos != wanted)
        effective = origin ? origin->mapFromItem(m_overlay, pos) : pos;
    m_item->setPosition(pos);
    setEffectivePosition(effective);
}

void QQuickPopup::setVisible(bool visible) {
    if (visible)
        open();
    else
        close();
}

void QQuickPopup::open() {
    if (!m_complete) {
        m_pendingVisible = true;
        return;
    }
    if (m_visible && m_overlay)
        return;
    QQuickItem *parent = visualParent();
    QQuickOverlay *overlay = parent ? QQuickOverlay::overlay(parent->window()) : nullptr;
    if (!overlay && !m_parentItem && parent) {
        m_parentItem = parent;
        m_parentConnection = connect(parent, &QQuickItem::windowChanged, this, [this] {
            if (m_visible && !m_overlay)
                open();
        });
    }
    const bool wasVisible = m_visible;
    if (!wasVisible)
        emit aboutToShow();
    m_visible = true;
    if (overlay) {
        m_overlay = overlay;
        m_item->setParentItem(overlay);
        sizeChange();
        reposition();
        overlay->addPopup(this);
        m_item->setVisible(true);
        if (m_focus)
            m_item->forceActiveFocus(Qt::PopupFocusReason);
    }
    if (!wasVisible) {
        emit visibleChanged();
        emit openedChanged();
        emit opened();
    }
}

void QQuickPopup::close() {
    m_pendingVisible = false;
    if (!m_visible)
        return;
    emit aboutToHide();
    m_visible = false;
    if (m_item->hasActiveFocus())
        m_item->setFocus(false);
    m_item->setVisible(false);
    if (m_overlay) {
        m_overlay->removePopup(this);
        m_item->setParentItem(nullptr);
        m_overlay = nullptr;
        m_follower.follow(nullptr);
    }
    emit visibleChanged();
    emit openedChanged();
    emit closed();
}

void QQuickPopup::closeByPolicy() { close(); }

void QQuickPopup::forceActiveFocus() { m_item->forceActiveFocus(Qt::OtherFocusReason); }

void QQuickPopup::setModal(bool modal) {
    if (m_modal == modal)
        return;
    const bool oldDim = dim();
    m_modal = modal;
    if (m_overlay)
        m_overlay->update();
    emit modalChanged();
    if (oldDim != dim())
        emit dimChanged();
}

void QQuickPopup::setDim(bool dim) {
    const bool old = this->dim();
    m_hasDim = true;
    m_dim = dim;
    if (old != dim) {
        if (m_overlay)
            m_overlay->update();
        emit dimChanged();
    }
}

void QQuickPopup::resetDim() {
    const bool old = dim();
    m_hasDim = false;
    if (old != dim()) {
        if (m_overlay)
            m_overlay->update();
        emit dimChanged();
    }
}

void QQuickPopup::setFocus(bool focus) {
    if (m_focus == focus)
        return;
    m_focus = focus;
    if (focus && m_visible && m_overlay)
        m_item->forceActiveFocus(Qt::PopupFocusReason);
    emit focusChanged();
}

void QQuickPopup::setClosePolicy(int policy) {
    if (m_closePolicy == policy)
        return;
    m_closePolicy = policy;
    emit closePolicyChanged();
}

void QQuickPopup::resetClosePolicy() { setClosePolicy(CloseOnEscape | CloseOnPressOutside); }

void QQuickPopup::classBegin() { m_complete = false; }

void QQuickPopup::componentComplete() {
    m_complete = true;
    if (m_pendingVisible) {
        m_pendingVisible = false;
        open();
    }
}

QQuickDialogButtonRow::QQuickDialogButtonRow(QQuickItem *parent) : QQuickItem(parent) {}

QQuickDialogButtonRow::~QQuickDialogButtonRow() {
    for (QQuickButton *button : m_buttons)
        QQuickItemPrivate::get(button)->removeChangeListener(this, -1);
}

void QQuickDialogButtonRow::setButtons(const QList<QQuickButton *> &buttons) {
    constexpr int types = QQuickItemChangeListener::ImplicitWidth | QQuickItemChangeListener::ImplicitHeight;
    for (QQuickButton *button : m_buttons)
        QQuickItemPrivate::get(button)->removeChangeListener(this, types);
    m_buttons = buttons;
    for (QQuickButton *button : m_buttons) {
        button->setParentItem(this);
        QQuickItemPrivate::get(button)->addChangeListener(this, types);
    }
    relayout();
}

void QQuickDialogButtonRow::relayout() {
    constexpr qreal padding = 12;
    constexpr qreal spacing = 6;
    qreal total = 0;
    qreal tallest = 0;
    for (QQuickButton *button : m_buttons) {
        total += button->implicitWidth();
        tallest = std::max(tallest, button->implicitHeight());
    }
    if (!m_buttons.isEmpty())
        total += spacing * static_cast<qreal>(m_buttons.size() - 1);
    setImplicitSize(m_buttons.isEmpty() ? 0 : total + 2 * padding, m_buttons.isEmpty() ? 0 : tallest + 2 * padding);
    qreal x = std::max(padding, width() - padding - total);
    for (QQuickButton *button : m_buttons) {
        button->setPosition(QPointF(x, padding));
        button->setSize(QSizeF(button->implicitWidth(), tallest));
        x += button->implicitWidth() + spacing;
    }
}

void QQuickDialogButtonRow::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (!qFuzzyCompare(newGeometry.width(), oldGeometry.width()))
        relayout();
}

void QQuickDialogButtonRow::itemImplicitWidthChanged(QQuickItem *item) {
    Q_UNUSED(item);
    relayout();
}

void QQuickDialogButtonRow::itemImplicitHeightChanged(QQuickItem *item) {
    Q_UNUSED(item);
    relayout();
}

namespace {

struct StandardButtonInfo {
    int which;
    const char *text;
};

// The order the buttons stand in, left to right.
constexpr StandardButtonInfo standardButtonInfo[] = {
    {QQuickDialog::Help, "Help"},
    {QQuickDialog::RestoreDefaults, "Restore Defaults"},
    {QQuickDialog::Reset, "Reset"},
    {QQuickDialog::Discard, "Discard"},
    {QQuickDialog::Apply, "Apply"},
    {QQuickDialog::Yes, "Yes"},
    {QQuickDialog::YesToAll, "Yes to All"},
    {QQuickDialog::No, "No"},
    {QQuickDialog::NoToAll, "No to All"},
    {QQuickDialog::Save, "Save"},
    {QQuickDialog::SaveAll, "Save All"},
    {QQuickDialog::Open, "Open"},
    {QQuickDialog::Ok, "OK"},
    {QQuickDialog::Retry, "Retry"},
    {QQuickDialog::Ignore, "Ignore"},
    {QQuickDialog::Abort, "Abort"},
    {QQuickDialog::Close, "Close"},
    {QQuickDialog::Cancel, "Cancel"},
};

} // namespace

QQuickDialog::QQuickDialog(QObject *parent) : QQuickPopup(parent) {
    auto *title = new QQuickLabel(m_item);
    QFont font = title->font();
    font.setBold(true);
    title->setFont(font);
    title->setPadding(12);
    title->setElideMode(QQuickText::ElideRight);
    title->setVisible(false);
    m_titleLabel = title;
    m_item->setHeader(title);
    auto *box = new QQuickDialogButtonRow(m_item);
    box->setVisible(false);
    m_buttonBox = box;
    m_item->setFooter(box);
}

void QQuickDialog::setTitle(const QString &title) {
    if (m_title == title)
        return;
    m_title = title;
    if (m_titleLabel) {
        m_titleLabel->setText(title);
        m_titleLabel->setVisible(!title.isEmpty());
    }
    emit titleChanged();
}

QQuickItem *QQuickDialog::header() const { return m_item->header(); }

void QQuickDialog::setHeader(QQuickItem *header) {
    if (m_item->header() == header)
        return;
    QQuickItem *old = m_item->header();
    m_item->setHeader(header);
    if (old && old == m_titleLabel)
        old->deleteLater();
    emit headerChanged();
}

QQuickItem *QQuickDialog::footer() const { return m_item->footer(); }

void QQuickDialog::setFooter(QQuickItem *footer) {
    if (m_item->footer() == footer)
        return;
    QQuickItem *old = m_item->footer();
    m_item->setFooter(footer);
    if (old && old == m_buttonBox)
        old->deleteLater();
    emit footerChanged();
}

void QQuickDialog::setStandardButtons(int buttons) {
    if (m_standardButtons == buttons)
        return;
    m_standardButtons = buttons;
    for (const QPointer<QQuickButton> &button : m_buttons)
        delete button.data();
    m_buttons.clear();
    QList<QQuickButton *> ordered;
    for (const StandardButtonInfo &info : standardButtonInfo) {
        if (!(buttons & info.which))
            continue;
        auto *button = new QQuickButton(m_buttonBox ? static_cast<QQuickItem *>(m_buttonBox) : m_item);
        button->setText(QString::fromLatin1(info.text));
        const int which = info.which;
        connect(button, &QQuickAbstractButton::clicked, this, [this, which] { buttonClicked(which); });
        m_buttons.insert(which, button);
        ordered.append(button);
    }
    if (m_buttonBox) {
        m_buttonBox->setButtons(ordered);
        m_buttonBox->setVisible(!ordered.isEmpty());
    }
    emit standardButtonsChanged();
}

QQuickButton *QQuickDialog::standardButton(int which) const { return m_buttons.value(which); }

void QQuickDialog::buttonClicked(int which) {
    switch (which) {
    case Ok:
    case Save:
    case SaveAll:
    case Open:
    case Yes:
    case YesToAll:
    case Retry:
    case Ignore:
        accept();
        break;
    case Cancel:
    case Close:
    case Abort:
    case No:
    case NoToAll:
        reject();
        break;
    case Apply:
        emit applied();
        break;
    case Reset:
    case RestoreDefaults:
        emit reset();
        break;
    case Discard:
        emit discarded();
        reject();
        break;
    case Help:
        emit helpRequested();
        break;
    default:
        break;
    }
}

void QQuickDialog::setResult(int result) {
    if (m_result == result)
        return;
    m_result = result;
    emit resultChanged();
}

void QQuickDialog::closeByPolicy() { reject(); }

void QQuickDialog::accept() { done(Accepted); }

void QQuickDialog::reject() { done(Rejected); }

void QQuickDialog::done(int result) {
    setResult(result);
    close();
    if (result == Accepted)
        emit accepted();
    else if (result == Rejected)
        emit rejected();
}

QQuickComboList::QQuickComboList(QQuickComboBox *combo) : m_combo(combo) {
    setAcceptedMouseButtons(Qt::LeftButton);
    setAcceptHoverEvents(true);
}

qreal QQuickComboList::rowHeight() const { return QFontMetricsF(m_combo->font()).height() + 16; }

void QQuickComboList::updateSize() {
    qreal widest = 0;
    const QFontMetricsF metrics(m_combo->font());
    for (int i = 0; i < m_combo->count(); ++i)
        widest = std::max(widest, metrics.horizontalAdvance(m_combo->textAt(i)) + 20);
    setImplicitSize(widest, rowHeight() * static_cast<qreal>(m_combo->count()));
    update();
}

int QQuickComboList::rowAt(qreal y) const {
    if (y < 0)
        return -1;
    const int row = static_cast<int>(y / rowHeight());
    return row < m_combo->count() ? row : -1;
}

void QQuickComboList::paint(QPainter *painter) {
    const qreal row = rowHeight();
    painter->setFont(m_combo->font());
    for (int i = 0; i < m_combo->count(); ++i) {
        const QRectF rect(0, row * static_cast<qreal>(i), width(), row);
        const bool highlighted = i == m_combo->highlightedIndex();
        if (highlighted)
            painter->fillRect(rect, QQuickControlColors::accent());
        painter->setPen(highlighted ? QQuickControlColors::accentText() : QQuickControlColors::windowText());
        painter->drawText(rect.adjusted(10, 0, -10, 0), Qt::AlignLeft | Qt::AlignVCenter, m_combo->textAt(i));
    }
}

void QQuickComboList::mousePressEvent(QMouseEvent *event) {
    m_combo->setHighlightedIndex(rowAt(event->position().y()));
    event->accept();
}

void QQuickComboList::mouseReleaseEvent(QMouseEvent *event) {
    const int row = contains(event->position()) ? rowAt(event->position().y()) : -1;
    event->accept();
    if (row >= 0) {
        m_combo->activate(row);
        m_combo->popup()->close();
    }
}

void QQuickComboList::hoverMoveEvent(QHoverEvent *event) {
    const int row = rowAt(event->position().y());
    if (row >= 0)
        m_combo->setHighlightedIndex(row);
}

void QQuickComboList::hoverLeaveEvent(QHoverEvent *event) { Q_UNUSED(event); }

namespace {

constexpr qreal comboIndicatorWidth = 28;

} // namespace

QQuickComboBox::QQuickComboBox(QQuickItem *parent) : QQuickControl(parent), m_popup(new QQuickPopup(this)) {
    setPadding(6);
    setLeftPadding(10);
    setRightPadding(10);
    setFocusPolicy(Qt::StrongFocus);
    setAcceptedMouseButtons(Qt::LeftButton);
    setDefaultBackground(makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            QColor fill = m_flat ? QColor() : QQuickControlColors::button();
            if (isDown())
                fill = QQuickControlColors::buttonDown();
            else if (isHovered() && !m_flat)
                fill = QQuickControlColors::buttonHovered();
            painter->setRenderHint(QPainter::Antialiasing);
            const QRectF rect = QRectF(QPointF(), size).adjusted(0.5, 0.5, -0.5, -0.5);
            painter->setPen(hasVisualFocus() ? QPen(QQuickControlColors::accent(), 2)
                                             : (m_flat ? QPen(Qt::NoPen) : QPen(QQuickControlColors::border(), 1)));
            painter->setBrush(fill.isValid() ? QBrush(fill) : QBrush(Qt::NoBrush));
            painter->drawRoundedRect(rect, 2, 2);
        },
        140, 40));
    auto *indicator = makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            painter->setRenderHint(QPainter::Antialiasing);
            const QPointF centre(size.width() / 2, size.height() / 2);
            QPainterPath arrow;
            arrow.moveTo(centre + QPointF(-5, -2.5));
            arrow.lineTo(centre + QPointF(5, -2.5));
            arrow.lineTo(centre + QPointF(0, 3.5));
            arrow.closeSubpath();
            painter->fillPath(arrow,
                              isEnabled() ? QQuickControlColors::windowText() : QQuickControlColors::disabledText());
        },
        comboIndicatorWidth, 40);
    m_indicator = indicator;
    m_ownIndicator = true;
    auto *label = makeLabel(QString());
    label->setVAlign(QQuickText::AlignVCenter);
    label->setElideMode(QQuickText::ElideRight);
    setDefaultContentItem(label);

    m_popup->setPadding(1);
    m_popup->setClosePolicy(QQuickPopup::CloseOnEscape | QQuickPopup::CloseOnPressOutsideParent);
    m_popup->setParentItem(this);
    auto *list = new QQuickComboList(this);
    list->setParent(m_popup);
    m_list = list;
    m_popup->setContentItem(list);
    connect(m_popup, &QQuickPopup::visibleChanged, this, [this] {
        if (m_popup->isVisible()) {
            m_popup->setY(height());
            m_popup->setWidth(width());
            setHighlightedIndex(m_currentIndex);
        }
        updateVisuals();
        emit downChanged();
    });
}

QQuickComboBox::~QQuickComboBox() {
    delete m_popup;
    m_popup = nullptr;
}

void QQuickComboBox::setModel(const QVariant &model) {
    m_model = model;
    rebuild();
    emit modelChanged();
}

void QQuickComboBox::rebuild() {
    const int oldCount = count();
    const QString oldText = currentText();
    const QVariant oldValue = currentValue();
    m_entries.clear();
    if (m_model.canConvert<QVariantList>() && m_model.typeId() != QMetaType::QString) {
        m_entries = m_model.toList();
    } else if (m_model.typeId() == QMetaType::QStringList) {
        for (const QString &text : m_model.toStringList())
            m_entries.append(text);
    } else if (m_model.typeId() == QMetaType::Int || m_model.typeId() == QMetaType::Double ||
               m_model.typeId() == QMetaType::LongLong) {
        const int n = std::max(0, m_model.toInt());
        for (int i = 0; i < n; ++i)
            m_entries.append(i);
    }
    if (m_list)
        m_list->updateSize();
    if (oldCount != count())
        emit countChanged();
    if (!isComponentComplete())
        return;
    if (m_currentIndex >= count())
        setCurrentIndex(count() > 0 ? 0 : -1);
    else if (m_currentIndex < 0 && count() > 0)
        setCurrentIndex(0);
    else {
        if (oldText != currentText())
            textChange();
        if (oldValue != currentValue())
            emit currentValueChanged();
    }
}

QString QQuickComboBox::textAt(int index) const {
    if (index < 0 || index >= count())
        return QString();
    const QVariant &entry = m_entries.at(index);
    const QString role = m_textRole.isEmpty() ? QStringLiteral("text") : m_textRole;
    if (entry.typeId() == QMetaType::QVariantMap) {
        const QVariantMap map = entry.toMap();
        return map.contains(role) ? map.value(role).toString() : QString();
    }
    if (QObject *object = entry.value<QObject *>())
        return object->property(role.toUtf8().constData()).toString();
    return entry.toString();
}

QVariant QQuickComboBox::valueAt(int index) const {
    if (index < 0 || index >= count())
        return QVariant();
    const QVariant &entry = m_entries.at(index);
    if (m_valueRole.isEmpty())
        return entry.typeId() == QMetaType::QVariantMap ? QVariant() : entry;
    if (entry.typeId() == QMetaType::QVariantMap)
        return entry.toMap().value(m_valueRole);
    if (QObject *object = entry.value<QObject *>())
        return object->property(m_valueRole.toUtf8().constData());
    return QVariant();
}

int QQuickComboBox::find(const QString &text) const {
    for (int i = 0; i < count(); ++i) {
        if (textAt(i) == text)
            return i;
    }
    return -1;
}

int QQuickComboBox::indexOfValue(const QVariant &value) const {
    for (int i = 0; i < count(); ++i) {
        if (valueAt(i) == value)
            return i;
    }
    return -1;
}

void QQuickComboBox::setCurrentIndex(int index) {
    if (!isComponentComplete()) {
        m_pendingIndex = index;
        return;
    }
    if (index < -1 || index >= count())
        index = -1;
    if (m_currentIndex == index)
        return;
    const QVariant oldValue = currentValue();
    m_currentIndex = index;
    emit currentIndexChanged();
    textChange();
    if (oldValue != currentValue())
        emit currentValueChanged();
}

void QQuickComboBox::componentComplete() {
    QQuickControl::componentComplete();
    if (m_pendingIndex >= -1) {
        const int index = m_pendingIndex;
        m_pendingIndex = -2;
        setCurrentIndex(index);
    } else if (m_currentIndex < 0 && count() > 0) {
        setCurrentIndex(0);
    }
}

void QQuickComboBox::textChange() {
    emit currentTextChanged();
    if (!m_hasDisplayText) {
        if (m_defaultLabel)
            m_defaultLabel->setText(displayText());
        emit displayTextChanged();
    }
}

void QQuickComboBox::setHighlightedIndex(int index) {
    if (m_highlightedIndex == index)
        return;
    m_highlightedIndex = index;
    if (m_list)
        m_list->update();
    emit highlightedIndexChanged();
    if (index >= 0)
        emit highlighted(index);
}

void QQuickComboBox::activate(int index) {
    if (index < 0 || index >= count())
        return;
    setCurrentIndex(index);
    emit activated(index);
}

QString QQuickComboBox::displayText() const { return m_hasDisplayText ? m_displayText : currentText(); }

void QQuickComboBox::setDisplayText(const QString &text) {
    if (m_hasDisplayText && m_displayText == text)
        return;
    m_hasDisplayText = true;
    m_displayText = text;
    if (m_defaultLabel)
        m_defaultLabel->setText(text);
    emit displayTextChanged();
}

void QQuickComboBox::resetDisplayText() {
    if (!m_hasDisplayText)
        return;
    m_hasDisplayText = false;
    m_displayText.clear();
    if (m_defaultLabel)
        m_defaultLabel->setText(currentText());
    emit displayTextChanged();
}

void QQuickComboBox::setTextRole(const QString &role) {
    if (m_textRole == role)
        return;
    m_textRole = role;
    if (m_list)
        m_list->updateSize();
    textChange();
    emit textRoleChanged();
}

void QQuickComboBox::setValueRole(const QString &role) {
    if (m_valueRole == role)
        return;
    m_valueRole = role;
    emit valueRoleChanged();
    emit currentValueChanged();
}

bool QQuickComboBox::isDown() const {
    if (m_down >= 0)
        return m_down != 0;
    return m_pressed || (m_popup && m_popup->isVisible());
}

void QQuickComboBox::setDown(bool down) {
    const int value = down ? 1 : 0;
    if (m_down == value)
        return;
    m_down = value;
    updateVisuals();
    emit downChanged();
}

void QQuickComboBox::resetDown() {
    if (m_down < 0)
        return;
    m_down = -1;
    updateVisuals();
    emit downChanged();
}

void QQuickComboBox::setFlat(bool flat) {
    if (m_flat == flat)
        return;
    m_flat = flat;
    updateVisuals();
    emit flatChanged();
}

void QQuickComboBox::setIndicator(QQuickItem *indicator) {
    if (m_indicator == indicator)
        return;
    if (m_ownIndicator && m_indicator) {
        m_visuals.removeAll(QPointer<QQuickControlVisual>(static_cast<QQuickControlVisual *>(m_indicator.data())));
        m_indicator->deleteLater();
    }
    m_ownIndicator = false;
    m_indicator = indicator;
    if (indicator)
        indicator->setParentItem(this);
    layoutIndicator();
    layoutParts();
    updateImplicitSize();
    emit indicatorChanged();
}

void QQuickComboBox::layoutIndicator() {
    if (!m_indicator)
        return;
    const qreal w = m_indicator->implicitWidth();
    const qreal h = std::min(height(), std::max(m_indicator->implicitHeight(), height()));
    m_indicator->setPosition(QPointF(width() - rightPadding() - w + 4, (height() - h) / 2));
    m_indicator->setSize(QSizeF(w, h));
}

QRectF QQuickComboBox::contentRect() const {
    QRectF rect = QQuickControl::contentRect();
    if (m_indicator)
        rect.setWidth(std::max<qreal>(0, rect.width() - m_indicator->implicitWidth()));
    return rect;
}

QSizeF QQuickComboBox::implicitControlSize() const {
    QSizeF size = QQuickControl::implicitControlSize();
    qreal widest = 0;
    if (m_defaultLabel) {
        const QFontMetricsF metrics(font());
        for (int i = 0; i < count(); ++i)
            widest = std::max(widest, metrics.horizontalAdvance(textAt(i)));
        widest += leftPadding() + rightPadding() + (m_indicator ? m_indicator->implicitWidth() : 0);
    }
    return QSizeF(std::max(size.width(), widest), size.height());
}

void QQuickComboBox::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickControl::geometryChange(newGeometry, oldGeometry);
    layoutIndicator();
    if (m_popup && m_popup->isVisible()) {
        m_popup->setY(newGeometry.height());
        m_popup->setWidth(newGeometry.width());
    }
}

void QQuickComboBox::fontChange() {
    QQuickControl::fontChange();
    m_popup->setFont(font());
    if (m_list)
        m_list->updateSize();
}

void QQuickComboBox::setPressed(bool pressed) {
    if (m_pressed == pressed)
        return;
    m_pressed = pressed;
    updateVisuals();
    emit pressedChanged();
    emit downChanged();
}

void QQuickComboBox::mousePressEvent(QMouseEvent *event) {
    QQuickControl::mousePressEvent(event);
    setPressed(true);
    event->accept();
}

void QQuickComboBox::mouseReleaseEvent(QMouseEvent *event) {
    const bool inside = contains(event->position());
    setPressed(false);
    event->accept();
    if (!inside)
        return;
    if (m_popup->isVisible())
        m_popup->close();
    else
        m_popup->open();
}

void QQuickComboBox::mouseUngrabEvent() { setPressed(false); }

void QQuickComboBox::keyPressEvent(QKeyEvent *event) {
    const bool open = m_popup->isVisible();
    switch (event->key()) {
    case Qt::Key_Up:
        if (open)
            setHighlightedIndex(std::max(0, m_highlightedIndex - 1));
        else
            decrementCurrentIndex();
        break;
    case Qt::Key_Down:
        if (open)
            setHighlightedIndex(std::min(count() - 1, m_highlightedIndex + 1));
        else
            incrementCurrentIndex();
        break;
    case Qt::Key_Space:
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (open) {
            activate(m_highlightedIndex);
            m_popup->close();
        } else {
            m_popup->open();
        }
        break;
    case Qt::Key_Escape:
        if (!open) {
            event->ignore();
            return;
        }
        m_popup->close();
        break;
    default:
        event->ignore();
        return;
    }
    event->accept();
}

void QQuickComboBox::wheelEvent(QWheelEvent *event) {
    if (m_popup->isVisible()) {
        event->ignore();
        return;
    }
    if (event->angleDelta().y() > 0)
        decrementCurrentIndex();
    else if (event->angleDelta().y() < 0)
        incrementCurrentIndex();
    event->accept();
}

void QQuickComboBox::incrementCurrentIndex() {
    if (m_currentIndex + 1 < count())
        activate(m_currentIndex + 1);
}

void QQuickComboBox::decrementCurrentIndex() {
    if (m_currentIndex > 0)
        activate(m_currentIndex - 1);
}

QQuickStackView::QQuickStackView(QQuickItem *parent) : QQuickControl(parent) {
    setFlag(ItemClipsChildrenToShape, true);
}

QQuickStackView::~QQuickStackView() {
    const QList<Entry> stack = m_stack;
    m_stack.clear();
    for (const Entry &entry : stack)
        release(entry);
}

QQuickItem *QQuickStackView::currentItem() const { return m_stack.isEmpty() ? nullptr : m_stack.last().item.data(); }

QQuickItem *QQuickStackView::get(int index) const {
    if (index < 0 || index >= depth())
        return nullptr;
    return m_stack.at(index).item.data();
}

void QQuickStackView::setInitialItem(const QVariant &item) {
    m_initialItem = item;
    if (isComponentComplete() && m_stack.isEmpty())
        push(item);
}

void QQuickStackView::componentComplete() {
    QQuickControl::componentComplete();
    if (m_stack.isEmpty() && m_initialItem.isValid())
        push(m_initialItem);
}

bool QQuickStackView::makeEntry(const QVariant &item, const QVariant &properties, Entry *entry) {
    const QVariantMap props = properties.toMap();
    QObject *object = item.value<QObject *>();
    QQmlComponent *component = qobject_cast<QQmlComponent *>(object);
    QScopedPointer<QQmlComponent> urlComponent;
    if (!object && (item.typeId() == QMetaType::QString || item.typeId() == QMetaType::QUrl)) {
        QQmlEngine *engine = qmlEngine(this);
        if (!engine) {
            qWarning("StackView: no QML engine to load %s", qPrintable(item.toString()));
            return false;
        }
        QUrl url = item.toUrl();
        if (QQmlContext *context = qmlContext(this))
            url = context->resolvedUrl(url);
        urlComponent.reset(new QQmlComponent(engine, url));
        component = urlComponent.data();
    }
    if (component) {
        if (component->isError()) {
            qWarning().noquote() << "StackView:" << component->errorString();
            return false;
        }
        QQmlContext *context = component->creationContext() ? component->creationContext() : qmlContext(this);
        if (!context && qmlEngine(this))
            context = qmlEngine(this)->rootContext();
        QObject *created = component->beginCreate(context);
        auto *createdItem = qobject_cast<QQuickItem *>(created);
        if (!createdItem) {
            if (created)
                component->completeCreate();
            delete created;
            qWarning("StackView: the component did not make an Item");
            return false;
        }
        if (!props.isEmpty())
            component->setInitialProperties(createdItem, props);
        createdItem->setParent(this);
        createdItem->setParentItem(this);
        component->completeCreate();
        entry->item = createdItem;
        entry->owned = true;
        return true;
    }
    auto *quickItem = qobject_cast<QQuickItem *>(object);
    if (!quickItem) {
        qWarning("StackView: push() takes an Item, a Component or a URL");
        return false;
    }
    entry->item = quickItem;
    entry->originalParent = quickItem->parent();
    entry->originalParentItem = quickItem->parentItem();
    entry->owned = false;
    for (auto it = props.cbegin(); it != props.cend(); ++it)
        quickItem->setProperty(it.key().toUtf8().constData(), it.value());
    quickItem->setParentItem(this);
    return true;
}

void QQuickStackView::release(const Entry &entry) {
    QQuickItem *item = entry.item;
    if (!item)
        return;
    if (entry.owned) {
        item->setVisible(false);
        item->setParentItem(nullptr);
        item->deleteLater();
        return;
    }
    item->setParentItem(entry.originalParentItem);
    if (entry.originalParent && item->parent() != entry.originalParent)
        item->setParent(entry.originalParent);
}

void QQuickStackView::layoutItem(QQuickItem *item) {
    if (!item)
        return;
    item->setPosition(QPointF(leftPadding(), topPadding()));
    item->setSize(QSizeF(availableWidth(), availableHeight()));
}

void QQuickStackView::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickControl::geometryChange(newGeometry, oldGeometry);
    for (const Entry &entry : m_stack)
        layoutItem(entry.item);
}

void QQuickStackView::stackChange(int oldDepth, QQuickItem *oldCurrent) {
    QQuickItem *current = currentItem();
    for (const Entry &entry : m_stack) {
        if (entry.item)
            entry.item->setVisible(entry.item == current);
    }
    layoutItem(current);
    if (oldDepth != depth()) {
        emit depthChanged();
        if ((oldDepth == 0) != isEmpty())
            emit emptyChanged();
    }
    if (oldCurrent != current)
        emit currentItemChanged();
}

QQuickItem *QQuickStackView::push(const QVariant &item) { return push(item, QVariant()); }

QQuickItem *QQuickStackView::push(const QVariant &item, const QVariant &properties) {
    Entry entry;
    if (!makeEntry(item, properties, &entry))
        return nullptr;
    const int oldDepth = depth();
    QQuickItem *oldCurrent = currentItem();
    m_stack.append(entry);
    stackChange(oldDepth, oldCurrent);
    return entry.item;
}

QQuickItem *QQuickStackView::pop() {
    if (depth() <= 1)
        return nullptr;
    const int oldDepth = depth();
    QQuickItem *oldCurrent = currentItem();
    const Entry entry = m_stack.takeLast();
    stackChange(oldDepth, oldCurrent);
    QQuickItem *popped = entry.owned ? nullptr : entry.item.data();
    release(entry);
    return popped;
}

QQuickItem *QQuickStackView::pop(const QVariant &item) {
    auto *target = qobject_cast<QQuickItem *>(item.value<QObject *>());
    if (depth() <= 1)
        return nullptr;
    if (!target)
        target = m_stack.first().item;
    bool found = false;
    for (const Entry &entry : m_stack)
        found = found || entry.item == target;
    if (!found)
        return nullptr;
    const int oldDepth = depth();
    QQuickItem *oldCurrent = currentItem();
    QList<Entry> popped;
    while (depth() > 1 && currentItem() != target)
        popped.append(m_stack.takeLast());
    stackChange(oldDepth, oldCurrent);
    QQuickItem *result = popped.isEmpty() || popped.first().owned ? nullptr : popped.first().item.data();
    for (const Entry &entry : popped)
        release(entry);
    return result;
}

QQuickItem *QQuickStackView::replace(const QVariant &item) { return replace(item, QVariant()); }

QQuickItem *QQuickStackView::replace(const QVariant &item, const QVariant &properties) {
    Entry entry;
    if (!makeEntry(item, properties, &entry))
        return nullptr;
    const int oldDepth = depth();
    QQuickItem *oldCurrent = currentItem();
    Entry old;
    const bool hadTop = !m_stack.isEmpty();
    if (hadTop)
        old = m_stack.takeLast();
    m_stack.append(entry);
    stackChange(oldDepth, oldCurrent);
    if (hadTop)
        release(old);
    return entry.item;
}

void QQuickStackView::clear() {
    if (m_stack.isEmpty())
        return;
    const int oldDepth = depth();
    QQuickItem *oldCurrent = currentItem();
    const QList<Entry> stack = m_stack;
    m_stack.clear();
    stackChange(oldDepth, oldCurrent);
    for (const Entry &entry : stack)
        release(entry);
}

QQuickApplicationWindow::QQuickApplicationWindow(QWindow *parent)
    : QQuickWindowQmlImpl(parent), m_content(new QQuickItem(contentItem())) {
    auto *background = new QQuickControlVisual(
        contentItem(),
        [](QPainter *painter, const QSizeF &size) {
            painter->fillRect(QRectF(QPointF(), size), QQuickControlColors::window());
        },
        0, 0);
    background->setZ(-1);
    m_background = background;
    QQuickItemPrivate::get(contentItem())->addChangeListener(this, QQuickItemChangeListener::Geometry);
    relayout();
}

QQuickApplicationWindow::~QQuickApplicationWindow() {
    constexpr int types = QQuickItemChangeListener::ImplicitHeight | QQuickItemChangeListener::Visibility;
    for (const QPointer<QQuickItem> &bar : {m_header, m_footer, m_menuBar})
        if (bar)
            QQuickItemPrivate::get(bar)->removeChangeListener(this, types);
    if (contentItem())
        QQuickItemPrivate::get(contentItem())->removeChangeListener(this, QQuickItemChangeListener::Geometry);
}

void QQuickApplicationWindow::setBar(QPointer<QQuickItem> &bar, QQuickItem *item) {
    constexpr int types = QQuickItemChangeListener::ImplicitHeight | QQuickItemChangeListener::Visibility;
    if (bar)
        QQuickItemPrivate::get(bar)->removeChangeListener(this, types);
    bar = item;
    if (item) {
        item->setParentItem(contentItem());
        QQuickItemPrivate::get(item)->addChangeListener(this, types);
    }
    relayout();
}

void QQuickApplicationWindow::setHeader(QQuickItem *header) {
    if (m_header == header)
        return;
    setBar(m_header, header);
    emit headerChanged();
}

void QQuickApplicationWindow::setFooter(QQuickItem *footer) {
    if (m_footer == footer)
        return;
    setBar(m_footer, footer);
    emit footerChanged();
}

void QQuickApplicationWindow::setMenuBar(QQuickItem *menuBar) {
    if (m_menuBar == menuBar)
        return;
    setBar(m_menuBar, menuBar);
    emit menuBarChanged();
}

void QQuickApplicationWindow::setBackground(QQuickItem *background) {
    if (m_background == background)
        return;
    if (m_background && dynamic_cast<QQuickControlVisual *>(m_background.data()))
        m_background->deleteLater();
    m_background = background;
    if (background) {
        background->setParentItem(contentItem());
        background->setZ(-1);
    }
    relayout();
    emit backgroundChanged();
}

void QQuickApplicationWindow::setFont(const QFont &font) {
    if (m_font == font)
        return;
    m_font = font;
    emit fontChanged();
}

void QQuickApplicationWindow::relayout() {
    QQuickItem *root = contentItem();
    if (!root)
        return;
    const qreal w = root->width();
    const qreal h = root->height();
    if (m_background) {
        m_background->setPosition(QPointF());
        m_background->setSize(QSizeF(w, h));
    }
    qreal top = 0;
    for (const QPointer<QQuickItem> &bar : {m_menuBar, m_header}) {
        if (!bar || !bar->isVisible())
            continue;
        bar->setPosition(QPointF(0, top));
        bar->setSize(QSizeF(w, bar->implicitHeight()));
        top += bar->height();
    }
    qreal bottom = h;
    if (m_footer && m_footer->isVisible()) {
        m_footer->setSize(QSizeF(w, m_footer->implicitHeight()));
        bottom -= m_footer->height();
        m_footer->setPosition(QPointF(0, bottom));
    }
    m_content->setPosition(QPointF(0, top));
    m_content->setSize(QSizeF(w, std::max<qreal>(0, bottom - top)));
}

void QQuickApplicationWindow::itemGeometryChanged(QQuickItem *item, const QRectF &oldGeometry) {
    if (item == contentItem() && item->size() != oldGeometry.size())
        relayout();
}

void QQuickApplicationWindow::itemImplicitHeightChanged(QQuickItem *item) {
    Q_UNUSED(item);
    relayout();
}

void QQuickApplicationWindow::itemVisibilityChanged(QQuickItem *item) {
    Q_UNUSED(item);
    relayout();
}

QQmlListProperty<QObject> QQuickApplicationWindow::contentData() {
    return QQmlListProperty<QObject>(this, nullptr, &QQuickApplicationWindow::contentDataAppend,
                                     &QQuickApplicationWindow::contentDataCount,
                                     &QQuickApplicationWindow::contentDataAt, nullptr);
}

void QQuickApplicationWindow::contentDataAppend(QQmlListProperty<QObject> *prop, QObject *object) {
    auto *window = static_cast<QQuickApplicationWindow *>(prop->object);
    if (auto *item = qobject_cast<QQuickItem *>(object)) {
        item->setParentItem(window->m_content);
        return;
    }
    QQmlListProperty<QObject> data = window->data();
    data.append(&data, object);
}

qsizetype QQuickApplicationWindow::contentDataCount(QQmlListProperty<QObject> *prop) {
    auto *window = static_cast<QQuickApplicationWindow *>(prop->object);
    return window->m_content->childItems().size();
}

QObject *QQuickApplicationWindow::contentDataAt(QQmlListProperty<QObject> *prop, qsizetype index) {
    auto *window = static_cast<QQuickApplicationWindow *>(prop->object);
    return window->m_content->childItems().value(index);
}

#include "moc_qquickpopup_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
