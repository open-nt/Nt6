// MIT License - see LICENSE
#include "qquickcontainer_p.h"

#include "qquickrepeater_p.h"

#include <QtGui/qevent.h>
#include <QtQml/qqml.h>
#include <QtQuick/qquickwindow.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

using QQuickControlPaint::dimmed;

constexpr int itemTypes = QQuickItemChangeListener::ImplicitWidth | QQuickItemChangeListener::ImplicitHeight |
                          QQuickItemChangeListener::Destroyed | QQuickItemChangeListener::Visibility;
// How far a press moves before it becomes a swipe or a drag, in pixels.
constexpr qreal dragThreshold = 10;
constexpr qreal dotSize = 8;
constexpr qreal handleThickness = 6;

struct StandardButtonInfo {
    int which;
    int role;
    const char *text;
};

// The order the standard buttons stand in, left to right.
constexpr StandardButtonInfo standardButtonInfo[] = {
    {QQuickDialogButtonBox::Help, QQuickDialogButtonBox::HelpRole, "Help"},
    {QQuickDialogButtonBox::RestoreDefaults, QQuickDialogButtonBox::ResetRole, "Restore Defaults"},
    {QQuickDialogButtonBox::Reset, QQuickDialogButtonBox::ResetRole, "Reset"},
    {QQuickDialogButtonBox::Discard, QQuickDialogButtonBox::DestructiveRole, "Discard"},
    {QQuickDialogButtonBox::Apply, QQuickDialogButtonBox::ApplyRole, "Apply"},
    {QQuickDialogButtonBox::Yes, QQuickDialogButtonBox::YesRole, "Yes"},
    {QQuickDialogButtonBox::YesToAll, QQuickDialogButtonBox::YesRole, "Yes to All"},
    {QQuickDialogButtonBox::No, QQuickDialogButtonBox::NoRole, "No"},
    {QQuickDialogButtonBox::NoToAll, QQuickDialogButtonBox::NoRole, "No to All"},
    {QQuickDialogButtonBox::Save, QQuickDialogButtonBox::AcceptRole, "Save"},
    {QQuickDialogButtonBox::SaveAll, QQuickDialogButtonBox::AcceptRole, "Save All"},
    {QQuickDialogButtonBox::Open, QQuickDialogButtonBox::AcceptRole, "Open"},
    {QQuickDialogButtonBox::Ok, QQuickDialogButtonBox::AcceptRole, "OK"},
    {QQuickDialogButtonBox::Retry, QQuickDialogButtonBox::AcceptRole, "Retry"},
    {QQuickDialogButtonBox::Ignore, QQuickDialogButtonBox::AcceptRole, "Ignore"},
    {QQuickDialogButtonBox::Abort, QQuickDialogButtonBox::RejectRole, "Abort"},
    {QQuickDialogButtonBox::Close, QQuickDialogButtonBox::RejectRole, "Close"},
    {QQuickDialogButtonBox::Cancel, QQuickDialogButtonBox::RejectRole, "Cancel"},
};

} // namespace

QQuickContainer::QQuickContainer(QQuickItem *parent) : QQuickControl(parent) {
    setDefaultContentItem(new QQuickItem(this));
}

QQuickContainer::~QQuickContainer() {
    // The repeaters outlive this part of the container while the item deletes its children.
    for (const QPointer<QObject> &object : std::as_const(m_data))
        if (qobject_cast<QQuickRepeater *>(object.data()))
            disconnect(object, nullptr, this, nullptr);
    for (QQuickItem *item : std::as_const(m_items))
        QQuickItemPrivate::get(item)->removeChangeListener(this, itemTypes);
    m_items.clear();
}

QQuickItem *QQuickContainer::itemParent() const {
    return contentItem() ? contentItem() : const_cast<QQuickContainer *>(this);
}

QQuickItem *QQuickContainer::itemAt(int index) const { return m_items.value(index); }

qreal QQuickContainer::contentWidth() const {
    return m_contentWidth >= 0 ? m_contentWidth : implicitItemsSize().width();
}

qreal QQuickContainer::contentHeight() const {
    return m_contentHeight >= 0 ? m_contentHeight : implicitItemsSize().height();
}

void QQuickContainer::setContentWidth(qreal width) {
    m_contentWidth = width;
    emit contentWidthChanged();
    updateImplicitSize();
}

void QQuickContainer::resetContentWidth() { setContentWidth(-1); }

void QQuickContainer::setContentHeight(qreal height) {
    m_contentHeight = height;
    emit contentHeightChanged();
    updateImplicitSize();
}

void QQuickContainer::resetContentHeight() { setContentHeight(-1); }

void QQuickContainer::addItem(QQuickItem *item) { insertItem(count(), item); }

void QQuickContainer::insertItem(int index, QQuickItem *item) {
    if (!item || m_items.contains(item))
        return;
    index = std::clamp(index, 0, count());
    if (item->parentItem() != itemParent())
        item->setParentItem(itemParent());
    m_items.insert(index, item);
    QQuickItemPrivate::get(item)->addChangeListener(this, itemTypes);
    itemAdded(index, item);
    emit countChanged();
    emit contentChildrenChanged();
    if (m_currentIndex < 0) {
        setCurrentIndex(0);
    } else if (index <= m_currentIndex) {
        // The current item stays current when an item goes in before it.
        ++m_currentIndex;
        emit currentIndexChanged();
        currentChange();
    }
    itemsChange();
}

void QQuickContainer::moveItem(int from, int to) {
    if (from < 0 || from >= count() || to < 0 || to >= count() || from == to)
        return;
    QQuickItem *current = currentItem();
    m_items.move(from, to);
    emit contentChildrenChanged();
    const auto newCurrent = static_cast<int>(m_items.indexOf(current));
    if (newCurrent != m_currentIndex) {
        m_currentIndex = newCurrent;
        emit currentIndexChanged();
    }
    currentChange();
    itemsChange();
}

void QQuickContainer::removeItem(QQuickItem *item) {
    const auto index = m_items.indexOf(item);
    if (index < 0)
        return;
    takeItem(static_cast<int>(index));
    item->setParentItem(nullptr);
}

QQuickItem *QQuickContainer::takeItem(int index) {
    if (index < 0 || index >= count())
        return nullptr;
    QQuickItem *item = m_items.takeAt(index);
    release(item);
    itemRemoved(index, item);
    emit countChanged();
    emit contentChildrenChanged();
    if (m_currentIndex >= count()) {
        setCurrentIndex(count() - 1);
    } else if (index < m_currentIndex) {
        --m_currentIndex;
        emit currentIndexChanged();
        currentChange();
    } else if (index == m_currentIndex) {
        emit currentItemChanged();
        currentChange();
    }
    itemsChange();
    return item;
}

void QQuickContainer::release(QQuickItem *item) { QQuickItemPrivate::get(item)->removeChangeListener(this, itemTypes); }

void QQuickContainer::setCurrentIndex(int index) {
    if (m_currentIndex == index)
        return;
    m_currentIndex = index;
    emit currentIndexChanged();
    emit currentItemChanged();
    currentChange();
}

void QQuickContainer::incrementCurrentIndex() {
    if (m_currentIndex < count() - 1)
        setCurrentIndex(m_currentIndex + 1);
}

void QQuickContainer::decrementCurrentIndex() {
    if (m_currentIndex > 0)
        setCurrentIndex(m_currentIndex - 1);
}

void QQuickContainer::itemAdded(int index, QQuickItem *item) {
    Q_UNUSED(index)
    Q_UNUSED(item)
}

void QQuickContainer::itemRemoved(int index, QQuickItem *item) {
    Q_UNUSED(index)
    Q_UNUSED(item)
}

void QQuickContainer::layoutItems() {}

void QQuickContainer::currentChange() {}

QSizeF QQuickContainer::implicitItemsSize() const {
    qreal w = 0;
    qreal h = 0;
    for (QQuickItem *item : m_items) {
        w = std::max(w, item->implicitWidth());
        h = std::max(h, item->implicitHeight());
    }
    return QSizeF(w, h);
}

void QQuickContainer::itemsChange() {
    if (m_contentWidth < 0)
        emit contentWidthChanged();
    if (m_contentHeight < 0)
        emit contentHeightChanged();
    updateImplicitSize();
    layoutItems();
}

QSizeF QQuickContainer::implicitControlSize() const {
    return QSizeF(std::max(implicitBackgroundWidth(), contentWidth() + leftPadding() + rightPadding()),
                  std::max(implicitBackgroundHeight(), contentHeight() + topPadding() + bottomPadding()));
}

void QQuickContainer::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickControl::geometryChange(newGeometry, oldGeometry);
    layoutItems();
}

void QQuickContainer::componentComplete() {
    QQuickControl::componentComplete();
    itemsChange();
}

void QQuickContainer::itemImplicitWidthChanged(QQuickItem *item) {
    QQuickControl::itemImplicitWidthChanged(item);
    if (m_items.contains(item))
        itemsChange();
}

void QQuickContainer::itemImplicitHeightChanged(QQuickItem *item) {
    QQuickControl::itemImplicitHeightChanged(item);
    if (m_items.contains(item))
        itemsChange();
}

void QQuickContainer::itemVisibilityChanged(QQuickItem *item) {
    QQuickControl::itemVisibilityChanged(item);
    if (m_items.contains(item))
        itemsChange();
}

void QQuickContainer::itemDestroyed(QQuickItem *item) {
    QQuickControl::itemDestroyed(item);
    const auto index = m_items.indexOf(item);
    if (index < 0)
        return;
    m_items.removeAt(index);
    itemRemoved(static_cast<int>(index), item);
    emit countChanged();
    emit contentChildrenChanged();
    if (m_currentIndex >= count())
        setCurrentIndex(count() - 1);
    else if (index < m_currentIndex) {
        --m_currentIndex;
        emit currentIndexChanged();
    }
    itemsChange();
}

void QQuickContainer::watchRepeater(QQuickRepeater *repeater) {
    repeater->setParentItem(itemParent());
    connect(repeater, &QQuickRepeater::itemAdded, this, [this](int, QQuickItem *item) { addItem(item); });
    connect(repeater, &QQuickRepeater::itemRemoved, this, [this](int, QQuickItem *item) {
        const auto index = m_items.indexOf(item);
        if (index >= 0)
            takeItem(static_cast<int>(index));
    });
    for (int i = 0; i < repeater->count(); ++i)
        addItem(repeater->itemAt(i));
}

QQmlListProperty<QObject> QQuickContainer::contentData() {
    return QQmlListProperty<QObject>(this, nullptr, contentDataAppend, contentDataCount, contentDataAt,
                                     contentDataClear);
}

void QQuickContainer::contentDataAppend(QQmlListProperty<QObject> *prop, QObject *object) {
    auto *container = static_cast<QQuickContainer *>(prop->object);
    if (!object)
        return;
    container->m_data.append(object);
    if (auto *repeater = qobject_cast<QQuickRepeater *>(object)) {
        container->watchRepeater(repeater);
        return;
    }
    if (auto *item = qobject_cast<QQuickItem *>(object)) {
        container->addItem(item);
        return;
    }
    QQmlListProperty<QObject> resources = container->resources();
    resources.append(&resources, object);
}

qsizetype QQuickContainer::contentDataCount(QQmlListProperty<QObject> *prop) {
    return static_cast<QQuickContainer *>(prop->object)->m_data.size();
}

QObject *QQuickContainer::contentDataAt(QQmlListProperty<QObject> *prop, qsizetype index) {
    return static_cast<QQuickContainer *>(prop->object)->m_data.value(index).data();
}

void QQuickContainer::contentDataClear(QQmlListProperty<QObject> *prop) {
    auto *container = static_cast<QQuickContainer *>(prop->object);
    container->m_data.clear();
    while (container->count() > 0)
        container->removeItem(container->itemAt(0));
}

QQmlListProperty<QQuickItem> QQuickContainer::contentChildren() {
    return QQmlListProperty<QQuickItem>(this, nullptr, nullptr, contentChildrenCount, contentChildrenAt, nullptr);
}

qsizetype QQuickContainer::contentChildrenCount(QQmlListProperty<QQuickItem> *prop) {
    return static_cast<QQuickContainer *>(prop->object)->m_items.size();
}

QQuickItem *QQuickContainer::contentChildrenAt(QQmlListProperty<QQuickItem> *prop, qsizetype index) {
    return static_cast<QQuickContainer *>(prop->object)->m_items.value(index);
}

QQuickSwipeViewAttached::QQuickSwipeViewAttached(QObject *parent) : QObject(parent) {
    // A page already in a view learns its place now; others learn it when the view takes them.
    auto *item = qobject_cast<QQuickItem *>(parent);
    QQuickItem *holder = item ? item->parentItem() : nullptr;
    auto *view = qobject_cast<QQuickSwipeView *>(holder ? holder->parentItem() : nullptr);
    if (view && view->indexOfItem(item) >= 0)
        update(view, view->indexOfItem(item), view->currentIndex());
}

void QQuickSwipeViewAttached::update(QQuickSwipeView *view, int index, int current) {
    const bool wasCurrent = isCurrentItem();
    const bool wasNext = isNextItem();
    const bool wasPrevious = isPreviousItem();
    const bool viewChange = m_view != view;
    const bool indexChange = m_index != index;
    m_view = view;
    m_index = index;
    m_current = current;
    if (viewChange)
        emit viewChanged();
    if (indexChange)
        emit indexChanged();
    if (wasCurrent != isCurrentItem())
        emit isCurrentItemChanged();
    if (wasNext != isNextItem())
        emit isNextItemChanged();
    if (wasPrevious != isPreviousItem())
        emit isPreviousItemChanged();
}

QQuickSwipeView::QQuickSwipeView(QQuickItem *parent) : QQuickContainer(parent) {
    setAcceptedMouseButtons(Qt::LeftButton);
    setFiltersChildMouseEvents(true);
    setClip(true);
}

QQuickSwipeViewAttached *QQuickSwipeView::qmlAttachedProperties(QObject *object) {
    return new QQuickSwipeViewAttached(object);
}

void QQuickSwipeView::setInteractive(bool interactive) {
    if (m_interactive == interactive)
        return;
    m_interactive = interactive;
    emit interactiveChanged();
}

void QQuickSwipeView::setOrientation(Qt::Orientation orientation) {
    if (m_orientation == orientation)
        return;
    m_orientation = orientation;
    emit orientationChanged();
    layoutItems();
}

void QQuickSwipeView::itemAdded(int index, QQuickItem *item) {
    Q_UNUSED(index)
    Q_UNUSED(item)
    updateAttached();
}

void QQuickSwipeView::itemRemoved(int index, QQuickItem *item) {
    Q_UNUSED(index)
    if (auto *attached =
            qobject_cast<QQuickSwipeViewAttached *>(qmlAttachedPropertiesObject<QQuickSwipeView>(item, false)))
        attached->update(nullptr, -1, -1);
    updateAttached();
}

void QQuickSwipeView::currentChange() {
    m_offset = 0;
    layoutItems();
    updateAttached();
}

void QQuickSwipeView::updateAttached() {
    const QList<QQuickItem *> &list = items();
    for (qsizetype i = 0; i < list.size(); ++i) {
        if (auto *attached = qobject_cast<QQuickSwipeViewAttached *>(
                qmlAttachedPropertiesObject<QQuickSwipeView>(list.at(i), false)))
            attached->update(this, static_cast<int>(i), currentIndex());
    }
}

QSizeF QQuickSwipeView::implicitItemsSize() const {
    QQuickItem *item = currentItem();
    return item ? QSizeF(item->implicitWidth(), item->implicitHeight()) : QSizeF();
}

void QQuickSwipeView::layoutItems() {
    const QList<QQuickItem *> &list = items();
    const QSizeF page(availableWidth(), availableHeight());
    if (QQuickItem *parent = itemParent(); parent != this) {
        parent->setPosition(QPointF(leftPadding(), topPadding()));
        parent->setSize(page);
    }
    const qreal step = isHorizontal() ? page.width() : page.height();
    for (qsizetype i = 0; i < list.size(); ++i) {
        QQuickItem *item = list.at(i);
        const qreal at = static_cast<qreal>(i - currentIndex()) * step + m_offset;
        item->setSize(page);
        item->setPosition(isHorizontal() ? QPointF(at, 0) : QPointF(0, at));
        // Only the current page and its neighbours can show, so the others are not drawn.
        item->setVisible(std::abs(i - currentIndex()) <= 1);
    }
}

void QQuickSwipeView::press(const QPointF &pos) {
    m_pressed = true;
    m_dragging = false;
    m_pressPos = pos;
}

bool QQuickSwipeView::move(const QPointF &pos) {
    if (!m_pressed)
        return false;
    const qreal delta = along(pos) - along(m_pressPos);
    if (!m_dragging) {
        const qreal across = isHorizontal() ? pos.y() - m_pressPos.y() : pos.x() - m_pressPos.x();
        if (std::abs(delta) < dragThreshold || std::abs(delta) < std::abs(across))
            return false;
        m_dragging = true;
    }
    // At the ends the pages give only a little, to show there is nothing more.
    qreal offset = delta;
    if ((currentIndex() <= 0 && offset > 0) || (currentIndex() >= count() - 1 && offset < 0))
        offset /= 3;
    m_offset = offset;
    layoutItems();
    return true;
}

void QQuickSwipeView::release(const QPointF &pos) {
    const bool dragged = m_dragging;
    m_pressed = false;
    m_dragging = false;
    if (!dragged)
        return;
    const qreal delta = along(pos) - along(m_pressPos);
    const qreal page = isHorizontal() ? availableWidth() : availableHeight();
    int index = currentIndex();
    if (delta < -page / 4 && index < count() - 1)
        ++index;
    else if (delta > page / 4 && index > 0)
        --index;
    m_offset = 0;
    if (index != currentIndex())
        setCurrentIndex(index);
    else
        layoutItems();
}

bool QQuickSwipeView::childMouseEventFilter(QQuickItem *item, QEvent *event) {
    Q_UNUSED(item)
    if (!m_interactive || !isEnabled())
        return false;
    switch (event->type()) {
    case QEvent::MouseButtonPress:
        press(static_cast<QMouseEvent *>(event)->position());
        return false;
    case QEvent::MouseMove: {
        QQuickItem *grabber = window() ? window()->mouseGrabberItem() : nullptr;
        if (grabber && grabber != this && grabber->keepMouseGrab() && !m_dragging)
            return false;
        if (move(static_cast<QMouseEvent *>(event)->position())) {
            if (grabber != this)
                grabMouse();
            return true;
        }
        return false;
    }
    case QEvent::MouseButtonRelease:
        if (m_dragging) {
            release(static_cast<QMouseEvent *>(event)->position());
            return true;
        }
        m_pressed = false;
        return false;
    default:
        return false;
    }
}

void QQuickSwipeView::mousePressEvent(QMouseEvent *event) {
    if (!m_interactive) {
        event->ignore();
        return;
    }
    press(event->position());
    event->accept();
}

void QQuickSwipeView::mouseMoveEvent(QMouseEvent *event) {
    move(event->position());
    event->accept();
}

void QQuickSwipeView::mouseReleaseEvent(QMouseEvent *event) {
    release(event->position());
    event->accept();
}

void QQuickSwipeView::mouseUngrabEvent() {
    if (!m_dragging)
        return;
    m_pressed = false;
    m_dragging = false;
    m_offset = 0;
    layoutItems();
}

QQuickPageIndicator::QQuickPageIndicator(QQuickItem *parent) : QQuickControl(parent) {
    setPadding(6);
    setSpacing(6);
    setDefaultContentItem(makeVisual([this](QPainter *painter, const QSizeF &size) {
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(Qt::NoPen);
        const qreal total = m_count * dotSize + std::max(0, m_count - 1) * spacing();
        qreal x = (size.width() - total) / 2;
        const qreal y = (size.height() - dotSize) / 2;
        for (int i = 0; i < m_count; ++i) {
            QColor color = QQuickControlColors::windowText();
            color.setAlphaF(i == m_currentIndex ? 0.95 : 0.35);
            painter->setBrush(dimmed(color, isEnabled()));
            painter->drawEllipse(QRectF(x, y, dotSize, dotSize));
            x += dotSize + spacing();
        }
    }));
}

void QQuickPageIndicator::setCount(int count) {
    count = std::max(0, count);
    if (m_count == count)
        return;
    m_count = count;
    emit countChanged();
    updateImplicitSize();
    updateVisuals();
}

void QQuickPageIndicator::setCurrentIndex(int index) {
    if (m_currentIndex == index)
        return;
    m_currentIndex = index;
    emit currentIndexChanged();
    updateVisuals();
}

void QQuickPageIndicator::setInteractive(bool interactive) {
    if (m_interactive == interactive)
        return;
    m_interactive = interactive;
    setAcceptedMouseButtons(interactive ? Qt::LeftButton : Qt::NoButton);
    emit interactiveChanged();
}

QSizeF QQuickPageIndicator::implicitControlSize() const {
    const qreal total = m_count * dotSize + std::max(0, m_count - 1) * spacing();
    return QSizeF(std::max(implicitBackgroundWidth(), total + leftPadding() + rightPadding()),
                  std::max(implicitBackgroundHeight(), dotSize + topPadding() + bottomPadding()));
}

int QQuickPageIndicator::dotAt(const QPointF &point) const {
    if (m_count <= 0)
        return -1;
    const qreal total = m_count * dotSize + std::max(0, m_count - 1) * spacing();
    const qreal start = leftPadding() + (availableWidth() - total) / 2;
    const qreal pitch = dotSize + spacing();
    const auto index = static_cast<int>(std::floor((point.x() - start + spacing() / 2) / pitch));
    return std::clamp(index, 0, m_count - 1);
}

void QQuickPageIndicator::mousePressEvent(QMouseEvent *event) {
    if (!m_interactive) {
        event->ignore();
        return;
    }
    event->accept();
}

void QQuickPageIndicator::mouseReleaseEvent(QMouseEvent *event) {
    if (!m_interactive) {
        event->ignore();
        return;
    }
    const int index = dotAt(event->position());
    if (index >= 0)
        setCurrentIndex(index);
    event->accept();
}

QQuickDialogButtonBoxAttached::QQuickDialogButtonBoxAttached(QObject *parent) : QObject(parent) {}

void QQuickDialogButtonBoxAttached::setButtonRole(int role) {
    if (m_role == role)
        return;
    m_role = role;
    emit buttonRoleChanged();
}

QQuickDialogButtonBox::QQuickDialogButtonBox(QQuickItem *parent) : QQuickContainer(parent) {
    setPadding(12);
    setSpacing(6);
    setDefaultBackground(makeVisual([](QPainter *painter, const QSizeF &size) {
        painter->fillRect(QRectF(QPointF(), size), QQuickControlColors::window());
    }));
}

QQuickDialogButtonBoxAttached *QQuickDialogButtonBox::qmlAttachedProperties(QObject *object) {
    return new QQuickDialogButtonBoxAttached(object);
}

void QQuickDialogButtonBox::setStandardButtons(int buttons) {
    if (m_standardButtons == buttons)
        return;
    m_standardButtons = buttons;
    const QMap<int, QPointer<QQuickAbstractButton>> old = m_standard;
    m_standard.clear();
    for (const QPointer<QQuickAbstractButton> &button : old) {
        if (button) {
            removeItem(button);
            delete button.data();
        }
    }
    for (const StandardButtonInfo &info : standardButtonInfo) {
        if (!(buttons & info.which))
            continue;
        auto *button = new QQuickButton(this);
        button->setText(QString::fromLatin1(info.text));
        m_standard.insert(info.which, button);
        addItem(button);
    }
    emit standardButtonsChanged();
}

QQuickAbstractButton *QQuickDialogButtonBox::standardButton(int button) const { return m_standard.value(button); }

int QQuickDialogButtonBox::roleOf(QQuickItem *button) const {
    for (auto it = m_standard.cbegin(); it != m_standard.cend(); ++it) {
        if (it.value() != button)
            continue;
        for (const StandardButtonInfo &info : standardButtonInfo)
            if (info.which == it.key())
                return info.role;
    }
    if (auto *attached = qobject_cast<QQuickDialogButtonBoxAttached *>(
            qmlAttachedPropertiesObject<QQuickDialogButtonBox>(button, false)))
        return attached->buttonRole();
    return InvalidRole;
}

void QQuickDialogButtonBox::setPosition(Position position) {
    if (m_position == position)
        return;
    m_position = position;
    emit positionChanged();
}

void QQuickDialogButtonBox::setAlignment(int alignment) {
    if (m_alignment == alignment)
        return;
    m_alignment = alignment;
    emit alignmentChanged();
    layoutItems();
}

void QQuickDialogButtonBox::resetAlignment() { setAlignment(0); }

void QQuickDialogButtonBox::setButtonLayout(ButtonLayout layout) {
    if (m_layout == layout)
        return;
    m_layout = layout;
    emit buttonLayoutChanged();
}

void QQuickDialogButtonBox::itemAdded(int index, QQuickItem *item) {
    Q_UNUSED(index)
    if (auto *button = qobject_cast<QQuickAbstractButton *>(item))
        connect(button, &QQuickAbstractButton::clicked, this, [this, button] { buttonClicked(button); });
}

void QQuickDialogButtonBox::itemRemoved(int index, QQuickItem *item) {
    Q_UNUSED(index)
    disconnect(item, nullptr, this, nullptr);
}

void QQuickDialogButtonBox::buttonClicked(QQuickAbstractButton *button) {
    emit clicked(button);
    switch (roleOf(button)) {
    case AcceptRole:
    case YesRole:
        emit accepted();
        break;
    case RejectRole:
    case NoRole:
        emit rejected();
        break;
    case ApplyRole:
        emit applied();
        break;
    case ResetRole:
        emit reset();
        break;
    case DestructiveRole:
        emit discarded();
        emit rejected();
        break;
    case HelpRole:
        emit helpRequested();
        break;
    default:
        break;
    }
}

QSizeF QQuickDialogButtonBox::implicitItemsSize() const {
    qreal widest = 0;
    qreal tallest = 0;
    int shown = 0;
    for (QQuickItem *item : items()) {
        if (!item->isVisible())
            continue;
        widest = std::max(widest, item->implicitWidth());
        tallest = std::max(tallest, item->implicitHeight());
        ++shown;
    }
    return QSizeF(shown > 0 ? widest * shown + spacing() * (shown - 1) : 0, tallest);
}

void QQuickDialogButtonBox::layoutItems() {
    QList<QQuickItem *> shown;
    qreal widest = 0;
    for (QQuickItem *item : items()) {
        if (item->isVisible()) {
            shown.append(item);
            widest = std::max(widest, item->implicitWidth());
        }
    }
    if (QQuickItem *parent = itemParent(); parent != this) {
        parent->setPosition(QPointF(leftPadding(), topPadding()));
        parent->setSize(QSizeF(availableWidth(), availableHeight()));
    }
    if (shown.isEmpty())
        return;
    const auto n = static_cast<qreal>(shown.size());
    const qreal gaps = spacing() * (n - 1);
    // With no alignment the buttons share the width; otherwise each takes the width of the widest and the row
    // goes to the side asked for.
    const qreal each = m_alignment == 0 ? (availableWidth() - gaps) / n : widest;
    const qreal row = each * n + gaps;
    qreal x = 0;
    if ((m_alignment & Qt::AlignRight) != 0)
        x = availableWidth() - row;
    else if ((m_alignment & Qt::AlignHCenter) != 0)
        x = (availableWidth() - row) / 2;
    for (QQuickItem *item : std::as_const(shown)) {
        item->setPosition(QPointF(x, 0));
        item->setSize(QSizeF(std::max<qreal>(0, each), availableHeight()));
        x += each + spacing();
    }
}

QQuickSplitViewAttached::QQuickSplitViewAttached(QObject *parent) : QObject(parent) {}

void QQuickSplitViewAttached::changed() {
    auto *item = qobject_cast<QQuickItem *>(parent());
    for (QQuickItem *p = item ? item->parentItem() : nullptr; p; p = p->parentItem()) {
        if (auto *view = qobject_cast<QQuickSplitView *>(p)) {
            view->relayout();
            return;
        }
    }
}

void QQuickSplitViewAttached::setMinimumWidth(qreal width) {
    if (qFuzzyCompare(1 + m_minimumWidth, 1 + width))
        return;
    m_minimumWidth = width;
    emit minimumWidthChanged();
    changed();
}

void QQuickSplitViewAttached::setMinimumHeight(qreal height) {
    if (qFuzzyCompare(1 + m_minimumHeight, 1 + height))
        return;
    m_minimumHeight = height;
    emit minimumHeightChanged();
    changed();
}

void QQuickSplitViewAttached::setPreferredWidth(qreal width) {
    if (qFuzzyCompare(1 + m_preferredWidth, 1 + width))
        return;
    m_preferredWidth = width;
    emit preferredWidthChanged();
    changed();
}

void QQuickSplitViewAttached::setPreferredHeight(qreal height) {
    if (qFuzzyCompare(1 + m_preferredHeight, 1 + height))
        return;
    m_preferredHeight = height;
    emit preferredHeightChanged();
    changed();
}

void QQuickSplitViewAttached::setMaximumWidth(qreal width) {
    if (qFuzzyCompare(1 + m_maximumWidth, 1 + width))
        return;
    m_maximumWidth = width;
    emit maximumWidthChanged();
    changed();
}

void QQuickSplitViewAttached::setMaximumHeight(qreal height) {
    if (qFuzzyCompare(1 + m_maximumHeight, 1 + height))
        return;
    m_maximumHeight = height;
    emit maximumHeightChanged();
    changed();
}

void QQuickSplitViewAttached::setFillWidth(bool fill) {
    if (m_fillWidth == fill)
        return;
    m_fillWidth = fill;
    emit fillWidthChanged();
    changed();
}

void QQuickSplitViewAttached::setFillHeight(bool fill) {
    if (m_fillHeight == fill)
        return;
    m_fillHeight = fill;
    emit fillHeightChanged();
    changed();
}

QQuickSplitView::QQuickSplitView(QQuickItem *parent) : QQuickContainer(parent) {
    setAcceptedMouseButtons(Qt::LeftButton);
    setAcceptHoverEvents(true);
    setFiltersChildMouseEvents(true);
}

QQuickSplitView::~QQuickSplitView() = default;

QQuickSplitViewAttached *QQuickSplitView::qmlAttachedProperties(QObject *object) {
    return new QQuickSplitViewAttached(object);
}

void QQuickSplitView::setOrientation(Qt::Orientation orientation) {
    if (m_orientation == orientation)
        return;
    m_orientation = orientation;
    emit orientationChanged();
    itemsChange();
}

void QQuickSplitView::relayout() { itemsChange(); }

void QQuickSplitView::setResizing(bool resizing) {
    if (m_resizing == resizing)
        return;
    m_resizing = resizing;
    emit resizingChanged();
}

void QQuickSplitView::itemAdded(int index, QQuickItem *item) {
    Q_UNUSED(index)
    Q_UNUSED(item)
    syncHandles();
}

void QQuickSplitView::itemRemoved(int index, QQuickItem *item) {
    Q_UNUSED(index)
    Q_UNUSED(item)
    syncHandles();
}

void QQuickSplitView::syncHandles() {
    const auto needed = std::max<qsizetype>(0, items().size() - 1);
    while (m_handles.size() > needed)
        delete m_handles.takeLast().data();
    while (m_handles.size() < needed) {
        const auto index = static_cast<int>(m_handles.size());
        QQuickControlVisual *handle = makeVisual(
            [this, index](QPainter *painter, const QSizeF &size) {
                QColor color = QQuickControlColors::mid();
                if (index == m_dragHandle)
                    color = QQuickControlColors::accent();
                else if (index == m_hoveredHandle)
                    color = color.darker(115);
                painter->fillRect(QRectF(QPointF(), size), color);
            },
            handleThickness, handleThickness);
        handle->setZ(1);
        m_handles.append(handle);
    }
}

QQuickSplitView::Limits QQuickSplitView::limitsOf(QQuickItem *item) const {
    Limits limits;
    const bool horizontal = m_orientation == Qt::Horizontal;
    limits.preferred = horizontal ? item->implicitWidth() : item->implicitHeight();
    limits.maximum = std::numeric_limits<qreal>::infinity();
    if (auto *attached =
            qobject_cast<QQuickSplitViewAttached *>(qmlAttachedPropertiesObject<QQuickSplitView>(item, false))) {
        const qreal minimum = horizontal ? attached->minimumWidth() : attached->minimumHeight();
        const qreal preferred = horizontal ? attached->preferredWidth() : attached->preferredHeight();
        const qreal maximum = horizontal ? attached->maximumWidth() : attached->maximumHeight();
        if (minimum >= 0)
            limits.minimum = minimum;
        if (preferred >= 0)
            limits.preferred = preferred;
        if (maximum >= 0)
            limits.maximum = maximum;
        limits.fill = horizontal ? attached->fillWidth() : attached->fillHeight();
    }
    limits.maximum = std::max(limits.maximum, limits.minimum);
    limits.preferred = std::clamp(limits.preferred, limits.minimum, limits.maximum);
    return limits;
}

int QQuickSplitView::fillIndex() const {
    const QList<QQuickItem *> &list = items();
    int last = -1;
    for (qsizetype i = 0; i < list.size(); ++i) {
        if (!list.at(i)->isVisible())
            continue;
        last = static_cast<int>(i);
        if (limitsOf(list.at(i)).fill)
            return last;
    }
    // Without an item that fills, the last one does.
    return last;
}

QSizeF QQuickSplitView::implicitItemsSize() const {
    qreal along = 0;
    qreal across = 0;
    int shown = 0;
    const bool horizontal = m_orientation == Qt::Horizontal;
    for (QQuickItem *item : items()) {
        if (!item->isVisible())
            continue;
        along += limitsOf(item).preferred;
        across = std::max(across, horizontal ? item->implicitHeight() : item->implicitWidth());
        ++shown;
    }
    along += std::max(0, shown - 1) * handleThickness;
    return horizontal ? QSizeF(along, across) : QSizeF(across, along);
}

void QQuickSplitView::layoutItems() {
    if (QQuickItem *parent = itemParent(); parent != this) {
        parent->setPosition(QPointF(leftPadding(), topPadding()));
        parent->setSize(QSizeF(availableWidth(), availableHeight()));
    }
    const QList<QQuickItem *> &list = items();
    const bool horizontal = m_orientation == Qt::Horizontal;
    const qreal length = horizontal ? availableWidth() : availableHeight();
    const qreal across = horizontal ? availableHeight() : availableWidth();
    const int fill = fillIndex();
    QList<qreal> sizes(list.size(), 0);
    qreal used = 0;
    int shown = 0;
    for (qsizetype i = 0; i < list.size(); ++i) {
        if (!list.at(i)->isVisible())
            continue;
        ++shown;
        if (i == fill)
            continue;
        sizes[i] = limitsOf(list.at(i)).preferred;
        used += sizes[i];
    }
    used += std::max(0, shown - 1) * handleThickness;
    if (fill >= 0) {
        const Limits limits = limitsOf(list.at(fill));
        sizes[fill] = std::clamp(length - used, limits.minimum, limits.maximum);
    }
    m_handlePositions.clear();
    qreal at = 0;
    qsizetype handle = 0;
    int placed = 0;
    for (qsizetype i = 0; i < list.size(); ++i) {
        QQuickItem *item = list.at(i);
        if (!item->isVisible())
            continue;
        item->setPosition(horizontal ? QPointF(at, 0) : QPointF(0, at));
        item->setSize(horizontal ? QSizeF(sizes[i], across) : QSizeF(across, sizes[i]));
        at += sizes[i];
        if (++placed < shown && handle < m_handles.size()) {
            QQuickControlVisual *visual = m_handles.at(handle);
            const qreal x = (horizontal ? leftPadding() : topPadding()) + at;
            if (visual) {
                visual->setVisible(true);
                visual->setPosition(horizontal ? QPointF(x, topPadding()) : QPointF(leftPadding(), x));
                visual->setSize(horizontal ? QSizeF(handleThickness, across) : QSizeF(across, handleThickness));
            }
            m_handlePositions.append(x);
            at += handleThickness;
            ++handle;
        }
    }
    for (; handle < m_handles.size(); ++handle)
        if (m_handles.at(handle))
            m_handles.at(handle)->setVisible(false);
}

int QQuickSplitView::handleAt(const QPointF &point) const {
    const qreal along = m_orientation == Qt::Horizontal ? point.x() : point.y();
    for (qsizetype i = 0; i < m_handlePositions.size(); ++i) {
        const qreal start = m_handlePositions.at(i);
        if (along >= start - 2 && along <= start + handleThickness + 2)
            return static_cast<int>(i);
    }
    return -1;
}

bool QQuickSplitView::childMouseEventFilter(QQuickItem *item, QEvent *event) {
    // A press on a handle drags the handle even where an item's children lie under it.
    if (event->type() != QEvent::MouseButtonPress || !isEnabled())
        return false;
    auto *mouse = static_cast<QMouseEvent *>(event);
    const QPointF pos = mouse->position();
    Q_UNUSED(item)
    if (handleAt(pos) < 0)
        return false;
    QMouseEvent local(QEvent::MouseButtonPress, pos, mouse->globalPosition(), mouse->button(), mouse->buttons(),
                      mouse->modifiers());
    local.setTimestamp(mouse->timestamp());
    mousePressEvent(&local);
    grabMouse();
    return true;
}

void QQuickSplitView::mousePressEvent(QMouseEvent *event) {
    const int handle = handleAt(event->position());
    if (handle < 0) {
        event->ignore();
        return;
    }
    const QList<QQuickItem *> &list = items();
    // The handle resizes the item on the side away from the item that fills.
    QList<QQuickItem *> shown;
    for (QQuickItem *item : list)
        if (item->isVisible())
            shown.append(item);
    const int fill = static_cast<int>(shown.indexOf(list.value(fillIndex())));
    QQuickItem *resized = fill > handle ? shown.value(handle) : shown.value(handle + 1);
    if (!resized) {
        event->ignore();
        return;
    }
    m_dragHandle = handle;
    m_dragStart = m_orientation == Qt::Horizontal ? event->position().x() : event->position().y();
    m_dragSize = m_orientation == Qt::Horizontal ? resized->width() : resized->height();
    setKeepMouseGrab(true);
    setResizing(true);
    updateVisuals();
    event->accept();
}

void QQuickSplitView::mouseMoveEvent(QMouseEvent *event) {
    if (m_dragHandle < 0) {
        event->ignore();
        return;
    }
    QList<QQuickItem *> shown;
    for (QQuickItem *item : items())
        if (item->isVisible())
            shown.append(item);
    const int fill = static_cast<int>(shown.indexOf(items().value(fillIndex())));
    const bool before = fill > m_dragHandle;
    QQuickItem *resized = before ? shown.value(m_dragHandle) : shown.value(m_dragHandle + 1);
    if (!resized)
        return;
    const qreal along = m_orientation == Qt::Horizontal ? event->position().x() : event->position().y();
    const qreal delta = along - m_dragStart;
    const Limits limits = limitsOf(resized);
    const qreal size = std::clamp(m_dragSize + (before ? delta : -delta), limits.minimum, limits.maximum);
    auto *attached =
        qobject_cast<QQuickSplitViewAttached *>(qmlAttachedPropertiesObject<QQuickSplitView>(resized, true));
    if (m_orientation == Qt::Horizontal)
        attached->setPreferredWidth(size);
    else
        attached->setPreferredHeight(size);
    event->accept();
}

void QQuickSplitView::mouseReleaseEvent(QMouseEvent *event) {
    if (m_dragHandle < 0) {
        event->ignore();
        return;
    }
    m_dragHandle = -1;
    setKeepMouseGrab(false);
    setResizing(false);
    updateVisuals();
    event->accept();
}

void QQuickSplitView::mouseUngrabEvent() {
    m_dragHandle = -1;
    setKeepMouseGrab(false);
    setResizing(false);
    updateVisuals();
}

void QQuickSplitView::hoverMoveEvent(QHoverEvent *event) {
    const int handle = handleAt(event->position());
    if (handle != m_hoveredHandle) {
        m_hoveredHandle = handle;
        updateVisuals();
    }
    QQuickContainer::hoverMoveEvent(event);
}

#include "moc_qquickcontainer_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
