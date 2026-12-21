// MIT License - see LICENSE
#include "qquickmenu_p.h"

#include <QtGui/qevent.h>
#include <QtQml/qqml.h>
#include <QtQml/qqmlengine.h>
#include <QtQuick/qquickwindow.h>

#include <algorithm>
#include <cmath>

namespace {

using QQuickControlPaint::dimmed;

constexpr int listTypes = QQuickItemChangeListener::ImplicitWidth | QQuickItemChangeListener::ImplicitHeight |
                          QQuickItemChangeListener::Visibility | QQuickItemChangeListener::Destroyed;
constexpr qreal menuWidth = 200;
constexpr qreal defaultDragMargin = 20;

void paintPanel(QPainter *painter, const QSizeF &size) {
    painter->setPen(QPen(QQuickControlColors::border(), 1));
    painter->setBrush(QQuickControlColors::base());
    painter->drawRect(QRectF(QPointF(), size).adjusted(0.5, 0.5, -0.5, -0.5));
}

} // namespace

QQuickMenuItem::QQuickMenuItem(QQuickItem *parent) : QQuickAbstractButton(parent) {
    setPadding(6);
    setLeftPadding(12);
    setRightPadding(12);
    setSpacing(6);
    setFocusPolicy(Qt::NoFocus);
    setAcceptHoverEvents(true);
    setDefaultBackground(makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            if (m_highlighted || isDown())
                painter->fillRect(
                    QRectF(QPointF(), size).adjusted(1, 0, -1, 0),
                    dimmed(isDown() ? QQuickControlColors::buttonDown() : QQuickControlColors::buttonHovered(),
                           isEnabled()));
        },
        menuWidth, 40));
    useDefaultLabel(Qt::AlignLeft | Qt::AlignVCenter);
    QQuickControlVisual *check = makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            if (isCheckable())
                QQuickControlPaint::checkIndicator(painter, size, isChecked() ? Qt::Checked : Qt::Unchecked, isDown(),
                                                   false, isEnabled());
        },
        20, 20);
    setIndicator(check);
    m_ownIndicator = true;
    check->setVisible(false);
    connect(this, &QQuickAbstractButton::checkableChanged, this, [this] {
        if (m_indicator && m_ownIndicator)
            m_indicator->setVisible(isCheckable());
        updateImplicitSize();
        layoutParts();
    });
    QQuickControlVisual *arrow = makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(QPen(dimmed(QQuickControlColors::windowText(), isEnabled()), 1.5, Qt::SolidLine,
                                 Qt::RoundCap, Qt::RoundJoin));
            const QPointF points[] = {{size.width() * 0.35, size.height() * 0.25},
                                      {size.width() * 0.65, size.height() * 0.5},
                                      {size.width() * 0.35, size.height() * 0.75}};
            painter->drawPolyline(points, 3);
        },
        20, 20);
    arrow->setVisible(false);
    m_arrow = arrow;
    m_ownArrow = true;
    // The parts were laid out while the check mark and the arrow still showed.
    layoutParts();
    updateImplicitSize();
    connect(this, &QQuickAbstractButton::clicked, this, [this] { activate(); });
}

void QQuickMenuItem::setHighlighted(bool highlighted) {
    if (m_highlighted == highlighted)
        return;
    m_highlighted = highlighted;
    emit highlightedChanged();
    updateVisuals();
}

void QQuickMenuItem::setArrow(QQuickItem *arrow) {
    if (m_arrow == arrow)
        return;
    if (m_ownArrow)
        delete m_arrow.data();
    m_ownArrow = false;
    m_arrow = arrow;
    if (arrow) {
        arrow->setParentItem(this);
        arrow->setVisible(m_subMenu != nullptr);
    }
    layoutArrow();
    emit arrowChanged();
}

void QQuickMenuItem::setMenu(QQuickMenu *menu) {
    if (m_menu == menu)
        return;
    m_menu = menu;
    emit menuChanged();
}

void QQuickMenuItem::setSubMenu(QQuickMenu *menu) {
    if (m_subMenu == menu)
        return;
    m_subMenu = menu;
    if (menu)
        setText(menu->title());
    if (m_arrow)
        m_arrow->setVisible(menu != nullptr);
    layoutArrow();
    layoutParts();
    emit subMenuChanged();
}

void QQuickMenuItem::activate() {
    if (m_subMenu) {
        if (m_menu)
            m_menu->openSubMenu(this, true);
        return;
    }
    emit triggered();
    if (m_menu)
        m_menu->dismiss();
}

void QQuickMenuItem::buttonChange() { updateVisuals(); }

QColor QQuickMenuItem::defaultLabelColor() const {
    return isEnabled() ? QQuickControlColors::windowText() : QQuickControlColors::disabledText();
}

QRectF QQuickMenuItem::contentRect() const {
    QRectF rect = QQuickAbstractButton::contentRect();
    if (m_arrow && QQuickItemPrivate::get(m_arrow)->explicitVisible)
        rect.setRight(std::max(rect.left(), rect.right() - m_arrow->width() - spacing()));
    return rect;
}

QSizeF QQuickMenuItem::implicitControlSize() const {
    QSizeF size = QQuickAbstractButton::implicitControlSize();
    if (m_arrow && QQuickItemPrivate::get(m_arrow)->explicitVisible)
        size.setWidth(size.width() + m_arrow->implicitWidth() + spacing());
    return size;
}

void QQuickMenuItem::layoutArrow() {
    if (!m_arrow)
        return;
    m_arrow->setSize(QSizeF(m_arrow->implicitWidth(), m_arrow->implicitHeight()));
    m_arrow->setPosition(QPointF(width() - rightPadding() - m_arrow->width(),
                                 topPadding() + (availableHeight() - m_arrow->height()) / 2));
}

void QQuickMenuItem::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickAbstractButton::geometryChange(newGeometry, oldGeometry);
    layoutArrow();
}

void QQuickMenuItem::hoverEnterEvent(QHoverEvent *event) {
    QQuickAbstractButton::hoverEnterEvent(event);
    if (!m_menu || !isEnabled())
        return;
    for (int i = 0; i < m_menu->count(); ++i) {
        if (m_menu->itemAt(i) == this) {
            m_menu->setCurrentIndex(i);
            break;
        }
    }
    // A cascading sub-menu opens as the pointer comes to its item.
    if (m_subMenu && m_menu->cascade())
        m_menu->openSubMenu(this, false);
}

QQuickMenuList::QQuickMenuList(QQuickItem *parent) : QQuickItem(parent) {}

QQuickMenuList::~QQuickMenuList() {
    for (QQuickItem *item : std::as_const(items))
        QQuickItemPrivate::get(item)->removeChangeListener(this, listTypes);
}

void QQuickMenuList::insert(int index, QQuickItem *item) {
    item->setParentItem(this);
    items.insert(std::clamp<qsizetype>(index, 0, items.size()), item);
    QQuickItemPrivate::get(item)->addChangeListener(this, listTypes);
    relayout();
}

void QQuickMenuList::remove(QQuickItem *item) {
    if (!items.removeOne(item))
        return;
    QQuickItemPrivate::get(item)->removeChangeListener(this, listTypes);
    relayout();
}

void QQuickMenuList::relayout() {
    if (m_inLayout)
        return;
    m_inLayout = true;
    qreal widest = 0;
    qreal y = 0;
    for (QQuickItem *item : std::as_const(items)) {
        if (!item->isVisible())
            continue;
        widest = std::max(widest, item->implicitWidth());
        y += item->implicitHeight();
    }
    setImplicitWidth(widest);
    setImplicitHeight(y);
    y = 0;
    const qreal w = std::max(width(), widest);
    for (QQuickItem *item : std::as_const(items)) {
        if (!item->isVisible())
            continue;
        item->setPosition(QPointF(0, y));
        item->setSize(QSizeF(w, item->implicitHeight()));
        y += item->implicitHeight();
    }
    m_inLayout = false;
}

void QQuickMenuList::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    relayout();
}

void QQuickMenuList::itemImplicitWidthChanged(QQuickItem *item) {
    Q_UNUSED(item)
    relayout();
}

void QQuickMenuList::itemImplicitHeightChanged(QQuickItem *item) {
    Q_UNUSED(item)
    relayout();
}

void QQuickMenuList::itemVisibilityChanged(QQuickItem *item) {
    Q_UNUSED(item)
    relayout();
}

void QQuickMenuList::itemDestroyed(QQuickItem *item) {
    items.removeOne(item);
    relayout();
}

QQuickMenu::QQuickMenu(QObject *parent) : QQuickPopup(parent), m_list(new QQuickMenuList) {
    // An item is only unparented when its parent item goes, so the menu owns its parts as objects.
    m_list->setParent(this);
    setPadding(0);
    setTopPadding(1);
    setBottomPadding(1);
    setFocus(true);
    setMargins(0);
    setBackground(new QQuickControlVisual(popupItem(), paintPanel, menuWidth, 40));
    setContentItem(m_list);
    // The pane takes its content size from a single child; the list holds many, so it gives the size itself.
    connect(m_list, &QQuickItem::implicitWidthChanged, this, [this] { setContentWidth(m_list->implicitWidth()); });
    connect(m_list, &QQuickItem::implicitHeightChanged, this, [this] { setContentHeight(m_list->implicitHeight()); });
    popupItem()->installEventFilter(this);
    connect(this, &QQuickPopup::aboutToShow, this, [this] { setCurrentIndex(-1); });
    connect(this, &QQuickPopup::closed, this, [this] { closeSubMenus(); });
}

QQuickMenu::~QQuickMenu() {
    // The list lays itself out as the popup item takes its children down; the menu no longer listens.
    disconnect(m_list, nullptr, this, nullptr);
    if (popupItem())
        popupItem()->removeEventFilter(this);
}

void QQuickMenu::setTitle(const QString &title) {
    if (m_title == title)
        return;
    m_title = title;
    emit titleChanged();
}

int QQuickMenu::count() const { return static_cast<int>(m_list->items.size()); }

void QQuickMenu::setCurrentIndex(int index) {
    if (m_currentIndex == index)
        return;
    if (auto *old = qobject_cast<QQuickMenuItem *>(itemAt(m_currentIndex)))
        old->setHighlighted(false);
    m_currentIndex = index;
    if (auto *item = qobject_cast<QQuickMenuItem *>(itemAt(index)))
        item->setHighlighted(true);
    emit currentIndexChanged();
}

void QQuickMenu::setCascade(bool cascade) {
    if (m_cascade == cascade)
        return;
    m_cascade = cascade;
    emit cascadeChanged();
}

void QQuickMenu::resetCascade() { setCascade(true); }

void QQuickMenu::setOverlap(qreal overlap) {
    if (qFuzzyCompare(1 + m_overlap, 1 + overlap))
        return;
    m_overlap = overlap;
    emit overlapChanged();
}

void QQuickMenu::setParentMenu(QQuickMenu *menu) {
    if (m_parentMenu == menu)
        return;
    m_parentMenu = menu;
    emit parentMenuChanged();
}

QQuickItem *QQuickMenu::itemAt(int index) const { return m_list->items.value(index); }

void QQuickMenu::addItem(QQuickItem *item) { insertItem(count(), item); }

void QQuickMenu::insertItem(int index, QQuickItem *item) {
    if (!item || m_list->items.contains(item))
        return;
    if (!item->parent())
        item->setParent(m_list);
    m_list->insert(index, item);
    itemInserted(item);
    emit countChanged();
}

void QQuickMenu::itemInserted(QQuickItem *item) {
    if (auto *menuItem = qobject_cast<QQuickMenuItem *>(item))
        menuItem->setMenu(this);
}

void QQuickMenu::moveItem(int from, int to) {
    if (from < 0 || from >= count() || to < 0 || to >= count() || from == to)
        return;
    m_list->items.move(from, to);
    m_list->relayout();
}

void QQuickMenu::removeItem(QQuickItem *item) {
    const auto index = m_list->items.indexOf(item);
    if (index < 0)
        return;
    if (QQuickItem *taken = takeItem(static_cast<int>(index)))
        taken->deleteLater();
}

QQuickItem *QQuickMenu::takeItem(int index) {
    QQuickItem *item = itemAt(index);
    if (!item)
        return nullptr;
    m_list->remove(item);
    if (auto *menuItem = qobject_cast<QQuickMenuItem *>(item))
        menuItem->setMenu(nullptr);
    item->setParentItem(nullptr);
    if (m_currentIndex >= count())
        setCurrentIndex(-1);
    emit countChanged();
    return item;
}

QQuickAction *QQuickMenu::actionAt(int index) const {
    auto *item = qobject_cast<QQuickAbstractButton *>(itemAt(index));
    return item ? item->action() : nullptr;
}

void QQuickMenu::addAction(QQuickAction *action) { insertAction(count(), action); }

void QQuickMenu::insertAction(int index, QQuickAction *action) {
    if (!action)
        return;
    auto *item = new QQuickMenuItem;
    item->setAction(action);
    insertItem(index, item);
}

void QQuickMenu::removeAction(QQuickAction *action) {
    for (int i = 0; i < count(); ++i) {
        if (actionAt(i) == action) {
            removeItem(itemAt(i));
            return;
        }
    }
}

QQuickAction *QQuickMenu::takeAction(int index) {
    QQuickAction *action = actionAt(index);
    if (!action)
        return nullptr;
    removeItem(itemAt(index));
    return action;
}

QQuickMenu *QQuickMenu::menuAt(int index) const {
    auto *item = qobject_cast<QQuickMenuItem *>(itemAt(index));
    return item ? item->subMenu() : nullptr;
}

void QQuickMenu::addMenu(QQuickMenu *menu) { insertMenu(count(), menu); }

void QQuickMenu::insertMenu(int index, QQuickMenu *menu) {
    if (!menu)
        return;
    auto *item = new QQuickMenuItem;
    item->setSubMenu(menu);
    connect(menu, &QQuickMenu::titleChanged, item, [item, menu] { item->setText(menu->title()); });
    menu->setParentMenu(this);
    insertItem(index, item);
}

void QQuickMenu::removeMenu(QQuickMenu *menu) {
    if (!menu)
        return;
    for (int i = 0; i < count(); ++i) {
        if (menuAt(i) == menu) {
            menu->setParentMenu(nullptr);
            removeItem(itemAt(i));
            return;
        }
    }
}

QQuickMenu *QQuickMenu::takeMenu(int index) {
    QQuickMenu *menu = menuAt(index);
    if (!menu)
        return nullptr;
    menu->setParentMenu(nullptr);
    removeItem(itemAt(index));
    return menu;
}

void QQuickMenu::popup(const QVariant &a, const QVariant &b, const QVariant &c) {
    QList<QVariant> args;
    for (const QVariant &arg : {a, b, c})
        if (arg.isValid())
            args.append(arg);
    if (!args.isEmpty()) {
        if (auto *item = qobject_cast<QQuickItem *>(args.first().value<QObject *>())) {
            setParentItem(item);
            args.removeFirst();
        }
    }
    if (args.size() == 1 && args.first().canConvert<QPointF>()) {
        const QPointF point = args.first().toPointF();
        setX(point.x());
        setY(point.y());
    } else if (args.size() >= 2) {
        setX(args.at(0).toReal());
        setY(args.at(1).toReal());
    }
    open();
}

void QQuickMenu::dismiss() {
    QQuickMenu *top = this;
    while (top->m_parentMenu)
        top = top->m_parentMenu;
    top->closeSubMenus();
    top->close();
}

void QQuickMenu::closeByPolicy() { close(); }

void QQuickMenu::closeSubMenus() {
    for (int i = 0; i < count(); ++i) {
        if (QQuickMenu *sub = menuAt(i); sub && sub->isVisible()) {
            sub->closeSubMenus();
            sub->close();
        }
    }
}

void QQuickMenu::openSubMenu(QQuickMenuItem *item, bool focus) {
    QQuickMenu *sub = item ? item->subMenu() : nullptr;
    if (!sub)
        return;
    for (int i = 0; i < count(); ++i)
        if (QQuickMenu *other = menuAt(i); other && other != sub && other->isVisible())
            other->close();
    sub->setParentMenu(this);
    sub->setParentItem(item);
    if (m_cascade) {
        sub->setX(item->width() - m_overlap);
        sub->setY(-sub->topPadding());
    } else {
        sub->setX((item->width() - sub->width()) / 2);
        sub->setY(0);
    }
    sub->open();
    if (focus) {
        sub->setCurrentIndex(sub->count() > 0 ? 0 : -1);
        sub->forceActiveFocus();
    }
}

void QQuickMenu::moveCurrent(int step) {
    const int n = count();
    if (n <= 0)
        return;
    int index = m_currentIndex;
    for (int tries = 0; tries < n; ++tries) {
        index = index < 0 ? (step > 0 ? 0 : n - 1) : (index + step + n) % n;
        auto *item = qobject_cast<QQuickMenuItem *>(itemAt(index));
        if (item && item->isEnabled() && item->isVisible()) {
            setCurrentIndex(index);
            return;
        }
    }
}

bool QQuickMenu::eventFilter(QObject *watched, QEvent *event) {
    if (watched != popupItem() || event->type() != QEvent::KeyPress)
        return QQuickPopup::eventFilter(watched, event);
    auto *key = static_cast<QKeyEvent *>(event);
    switch (key->key()) {
    case Qt::Key_Down:
        moveCurrent(1);
        return true;
    case Qt::Key_Up:
        moveCurrent(-1);
        return true;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space:
        if (auto *item = qobject_cast<QQuickAbstractButton *>(itemAt(m_currentIndex)); item && item->isEnabled())
            item->click();
        return true;
    case Qt::Key_Right:
        if (auto *item = qobject_cast<QQuickMenuItem *>(itemAt(m_currentIndex)); item && item->subMenu())
            openSubMenu(item, true);
        return true;
    case Qt::Key_Left:
        if (m_parentMenu) {
            close();
            m_parentMenu->forceActiveFocus();
            return true;
        }
        return false;
    default:
        return false;
    }
}

QQmlListProperty<QObject> QQuickMenu::menuContentData() {
    return QQmlListProperty<QObject>(this, nullptr, dataAppend, dataCount, dataAt, nullptr);
}

void QQuickMenu::dataAppend(QQmlListProperty<QObject> *prop, QObject *object) {
    auto *menu = static_cast<QQuickMenu *>(prop->object);
    if (!object)
        return;
    // Sub-menus and actions declared in a menu belong to it.
    if (!object->parent() && !qobject_cast<QQuickItem *>(object))
        object->setParent(menu);
    menu->m_data.append(object);
    if (auto *sub = qobject_cast<QQuickMenu *>(object))
        menu->addMenu(sub);
    else if (auto *action = qobject_cast<QQuickAction *>(object))
        menu->addAction(action);
    else if (auto *item = qobject_cast<QQuickItem *>(object))
        menu->addItem(item);
}

qsizetype QQuickMenu::dataCount(QQmlListProperty<QObject> *prop) {
    return static_cast<QQuickMenu *>(prop->object)->m_data.size();
}

QObject *QQuickMenu::dataAt(QQmlListProperty<QObject> *prop, qsizetype index) {
    return static_cast<QQuickMenu *>(prop->object)->m_data.value(index).data();
}

QQuickMenuBarItem::QQuickMenuBarItem(QQuickItem *parent) : QQuickAbstractButton(parent) {
    setPadding(6);
    setLeftPadding(12);
    setRightPadding(12);
    setFocusPolicy(Qt::NoFocus);
    setAcceptHoverEvents(true);
    setDefaultBackground(makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            if (m_highlighted || isDown())
                painter->fillRect(QRectF(QPointF(), size), dimmed(isDown() ? QQuickControlColors::buttonDown()
                                                                           : QQuickControlColors::buttonHovered(),
                                                                  isEnabled()));
        },
        20, 40));
    useDefaultLabel(Qt::AlignCenter);
    connect(this, &QQuickAbstractButton::clicked, this, [this] {
        emit triggered();
        if (m_menuBar)
            m_menuBar->openMenuOf(this);
    });
}

void QQuickMenuBarItem::setMenuBar(QQuickMenuBar *bar) {
    if (m_menuBar == bar)
        return;
    m_menuBar = bar;
    emit menuBarChanged();
}

void QQuickMenuBarItem::setMenu(QQuickMenu *menu) {
    if (m_menu == menu)
        return;
    if (m_menu)
        disconnect(m_menu, nullptr, this, nullptr);
    m_menu = menu;
    if (menu) {
        setText(menu->title());
        connect(menu, &QQuickMenu::titleChanged, this, [this] {
            if (m_menu)
                setText(m_menu->title());
        });
        connect(menu, &QQuickPopup::openedChanged, this, [this] { setHighlighted(m_menu && m_menu->isOpened()); });
    }
    emit menuChanged();
}

void QQuickMenuBarItem::setHighlighted(bool highlighted) {
    if (m_highlighted == highlighted)
        return;
    m_highlighted = highlighted;
    emit highlightedChanged();
    updateVisuals();
}

void QQuickMenuBarItem::buttonChange() { updateVisuals(); }

void QQuickMenuBarItem::hoverEnterEvent(QHoverEvent *event) {
    QQuickAbstractButton::hoverEnterEvent(event);
    // While a menu of the bar is open, the pointer moves the open menu from title to title.
    if (m_menuBar && m_menuBar->openMenu() && m_menuBar->openMenu() != m_menu)
        m_menuBar->openMenuOf(this);
}

QQuickMenuBar::QQuickMenuBar(QQuickItem *parent) : QQuickContainer(parent) {
    setDefaultBackground(makeVisual(
        [](QPainter *painter, const QSizeF &size) {
            painter->fillRect(QRectF(QPointF(), size), QQuickControlColors::window());
            painter->fillRect(QRectF(0, size.height() - 1, size.width(), 1), QQuickControlColors::mid());
        },
        40, 40));
}

QQuickMenu *QQuickMenuBar::menuAt(int index) const {
    auto *item = qobject_cast<QQuickMenuBarItem *>(itemAt(index));
    return item ? item->menu() : nullptr;
}

void QQuickMenuBar::addMenu(QQuickMenu *menu) { insertMenu(count(), menu); }

void QQuickMenuBar::insertMenu(int index, QQuickMenu *menu) {
    if (!menu)
        return;
    auto *item = new QQuickMenuBarItem(this);
    item->setMenu(menu);
    insertItem(index, item);
    emit menusChanged();
}

void QQuickMenuBar::removeMenu(QQuickMenu *menu) {
    for (int i = 0; i < count(); ++i) {
        if (menuAt(i) == menu) {
            QQuickItem *item = itemAt(i);
            removeItem(item);
            item->deleteLater();
            emit menusChanged();
            return;
        }
    }
}

QQuickMenu *QQuickMenuBar::takeMenu(int index) {
    QQuickMenu *menu = menuAt(index);
    if (!menu)
        return nullptr;
    QQuickItem *item = itemAt(index);
    removeItem(item);
    item->deleteLater();
    emit menusChanged();
    return menu;
}

// Puts the menu of `item` under it, also for a menu that open() shows without a click on its title.
void QQuickMenuBar::placeMenu(QQuickMenuBarItem *item) {
    if (QQuickMenu *menu = item->menu()) {
        menu->setParentItem(item);
        menu->setX(0);
        menu->setY(item->height());
    }
}

void QQuickMenuBar::openMenuOf(QQuickMenuBarItem *item) {
    QQuickMenu *menu = item ? item->menu() : nullptr;
    if (m_openMenu && m_openMenu != menu)
        m_openMenu->dismiss();
    if (!menu)
        return;
    if (menu->isVisible()) {
        menu->dismiss();
        return;
    }
    placeMenu(item);
    m_openMenu = menu;
    menu->open();
}

void QQuickMenuBar::itemAdded(int index, QQuickItem *item) {
    Q_UNUSED(index)
    if (auto *barItem = qobject_cast<QQuickMenuBarItem *>(item)) {
        barItem->setMenuBar(this);
        if (QQuickMenu *menu = barItem->menu())
            connect(menu, &QQuickPopup::closed, this, [this, menu] {
                if (m_openMenu == menu)
                    m_openMenu = nullptr;
            });
    }
}

void QQuickMenuBar::itemRemoved(int index, QQuickItem *item) {
    Q_UNUSED(index)
    if (auto *barItem = qobject_cast<QQuickMenuBarItem *>(item)) {
        barItem->setMenuBar(nullptr);
        if (QQuickMenu *menu = barItem->menu()) {
            disconnect(menu, nullptr, this, nullptr);
            if (menu->parentItem() == barItem)
                menu->setParentItem(nullptr);
        }
    }
}

QSizeF QQuickMenuBar::implicitItemsSize() const {
    qreal w = 0;
    qreal h = 0;
    for (QQuickItem *item : items()) {
        if (!item->isVisible())
            continue;
        w += item->implicitWidth();
        h = std::max(h, item->implicitHeight());
    }
    return QSizeF(w, h);
}

void QQuickMenuBar::layoutItems() {
    if (QQuickItem *parent = itemParent(); parent != this) {
        parent->setPosition(QPointF(leftPadding(), topPadding()));
        parent->setSize(QSizeF(availableWidth(), availableHeight()));
    }
    qreal x = 0;
    for (QQuickItem *item : items()) {
        if (!item->isVisible())
            continue;
        item->setPosition(QPointF(x, 0));
        item->setSize(QSizeF(item->implicitWidth(), availableHeight()));
        if (auto *barItem = qobject_cast<QQuickMenuBarItem *>(item);
            barItem && barItem->menu() && !barItem->menu()->isVisible())
            placeMenu(barItem);
        x += item->implicitWidth();
    }
}

QQmlListProperty<QQuickMenu> QQuickMenuBar::menus() {
    return QQmlListProperty<QQuickMenu>(this, nullptr, menusAppend, menusCount, menusAt, menusClear);
}

void QQuickMenuBar::menusAppend(QQmlListProperty<QQuickMenu> *prop, QQuickMenu *menu) {
    auto *bar = static_cast<QQuickMenuBar *>(prop->object);
    if (menu && !menu->parent())
        menu->setParent(bar);
    bar->addMenu(menu);
}

qsizetype QQuickMenuBar::menusCount(QQmlListProperty<QQuickMenu> *prop) {
    auto *bar = static_cast<QQuickMenuBar *>(prop->object);
    qsizetype n = 0;
    for (int i = 0; i < bar->count(); ++i)
        if (bar->menuAt(i))
            ++n;
    return n;
}

QQuickMenu *QQuickMenuBar::menusAt(QQmlListProperty<QQuickMenu> *prop, qsizetype index) {
    auto *bar = static_cast<QQuickMenuBar *>(prop->object);
    for (int i = 0; i < bar->count(); ++i) {
        if (QQuickMenu *menu = bar->menuAt(i)) {
            if (index == 0)
                return menu;
            --index;
        }
    }
    return nullptr;
}

void QQuickMenuBar::menusClear(QQmlListProperty<QQuickMenu> *prop) {
    auto *bar = static_cast<QQuickMenuBar *>(prop->object);
    for (int i = bar->count() - 1; i >= 0; --i)
        if (QQuickMenu *menu = bar->menuAt(i))
            bar->removeMenu(menu);
}

QQmlListProperty<QObject> QQuickMenuBar::barContentData() {
    return QQmlListProperty<QObject>(this, nullptr, dataAppend, dataCount, dataAt, nullptr);
}

void QQuickMenuBar::dataAppend(QQmlListProperty<QObject> *prop, QObject *object) {
    auto *bar = static_cast<QQuickMenuBar *>(prop->object);
    if (auto *menu = qobject_cast<QQuickMenu *>(object)) {
        if (!menu->parent())
            menu->setParent(bar);
        bar->addMenu(menu);
        return;
    }
    QQmlListProperty<QObject> data = bar->contentData();
    data.append(&data, object);
}

qsizetype QQuickMenuBar::dataCount(QQmlListProperty<QObject> *prop) {
    return static_cast<QQuickMenuBar *>(prop->object)->count();
}

QObject *QQuickMenuBar::dataAt(QQmlListProperty<QObject> *prop, qsizetype index) {
    return static_cast<QQuickMenuBar *>(prop->object)->itemAt(static_cast<int>(index));
}

QQuickToolTipAttached::QQuickToolTipAttached(QObject *parent) : QObject(parent) {
    m_delayTimer.setSingleShot(true);
    connect(&m_delayTimer, &QTimer::timeout, this, [this] { showNow(); });
}

QQuickToolTip *QQuickToolTipAttached::toolTip() const {
    return QQuickToolTip::shared(qobject_cast<QQuickItem *>(parent()));
}

void QQuickToolTipAttached::setText(const QString &text) {
    if (m_text == text)
        return;
    m_text = text;
    emit textChanged();
    if (QQuickToolTip *tip = m_visible ? toolTip() : nullptr; tip && tip->parentItem() == parent()) {
        tip->setText(text);
        tip->placeAbove();
    }
}

void QQuickToolTipAttached::setDelay(int delay) {
    if (m_delay == delay)
        return;
    m_delay = delay;
    emit delayChanged();
}

void QQuickToolTipAttached::setTimeout(int timeout) {
    if (m_timeout == timeout)
        return;
    m_timeout = timeout;
    emit timeoutChanged();
}

void QQuickToolTipAttached::setVisible(bool visible) {
    if (m_visible == visible)
        return;
    m_visible = visible;
    emit visibleChanged();
    if (visible) {
        if (m_delay > 0)
            m_delayTimer.start(m_delay);
        else
            showNow();
        return;
    }
    m_delayTimer.stop();
    if (QQuickToolTip *tip = toolTip(); tip && tip->parentItem() == parent())
        tip->hide();
}

void QQuickToolTipAttached::showNow() {
    QQuickToolTip *tip = toolTip();
    auto *item = qobject_cast<QQuickItem *>(parent());
    if (!tip || !item || !m_visible)
        return;
    disconnect(tip, &QQuickPopup::closed, this, nullptr);
    tip->setParentItem(item);
    tip->setText(m_text);
    tip->setTimeout(m_timeout);
    tip->setDelay(0);
    tip->placeAbove();
    tip->open();
    connect(tip, &QQuickPopup::closed, this, [this, tip] {
        disconnect(tip, &QQuickPopup::closed, this, nullptr);
        if (m_visible) {
            m_visible = false;
            emit visibleChanged();
        }
    });
}

void QQuickToolTipAttached::show(const QString &text, int ms) {
    setText(text);
    setTimeout(ms);
    if (m_visible) {
        showNow();
        return;
    }
    setVisible(true);
}

void QQuickToolTipAttached::hide() { setVisible(false); }

QQuickToolTip::QQuickToolTip(QObject *parent) : QQuickPopup(parent) {
    setPadding(6);
    setMargins(6);
    setClosePolicy(CloseOnEscape | CloseOnPressOutsideParent | CloseOnReleaseOutsideParent);
    popupItem()->setBackground(new QQuickControlVisual(
        popupItem(),
        [](QPainter *painter, const QSizeF &size) {
            painter->setPen(QPen(QQuickControlColors::border(), 1));
            painter->setBrush(QQuickControlColors::window());
            painter->drawRect(QRectF(QPointF(), size).adjusted(0.5, 0.5, -0.5, -0.5));
        },
        0, 0));
    auto *label = new QQuickLabel(popupItem());
    label->setWrapMode(QQuickText::Wrap);
    m_label = label;
    setContentItem(label);
    m_timeoutTimer.setSingleShot(true);
    connect(&m_timeoutTimer, &QTimer::timeout, this, [this] { close(); });
    m_delayTimer.setSingleShot(true);
    connect(&m_delayTimer, &QTimer::timeout, this, [this] { open(); });
    connect(this, &QQuickPopup::opened, this, [this] {
        if (m_timeout > 0)
            m_timeoutTimer.start(m_timeout);
    });
    connect(this, &QQuickPopup::closed, this, [this] { m_timeoutTimer.stop(); });
}

QQuickToolTipAttached *QQuickToolTip::qmlAttachedProperties(QObject *object) {
    return new QQuickToolTipAttached(object);
}

QQuickToolTip *QQuickToolTip::shared(QQuickItem *item) {
    if (!item)
        return nullptr;
    // One tool tip per engine, as in Qt; items made outside an engine share one per window.
    QObject *owner = qmlEngine(item);
    if (!owner)
        owner = item->window();
    if (!owner)
        owner = item;
    const QString name = QStringLiteral("_nt_shared_tooltip");
    for (QObject *child : owner->children())
        if (auto *tip = qobject_cast<QQuickToolTip *>(child); tip && tip->objectName() == name)
            return tip;
    auto *tip = new QQuickToolTip(owner);
    tip->setObjectName(name);
    return tip;
}

void QQuickToolTip::setText(const QString &text) {
    if (m_text == text)
        return;
    m_text = text;
    if (m_label)
        m_label->setText(text);
    emit textChanged();
}

void QQuickToolTip::setDelay(int delay) {
    if (m_delay == delay)
        return;
    m_delay = delay;
    emit delayChanged();
}

void QQuickToolTip::setTimeout(int timeout) {
    if (m_timeout == timeout)
        return;
    m_timeout = timeout;
    if (isOpened()) {
        if (timeout > 0)
            m_timeoutTimer.start(timeout);
        else
            m_timeoutTimer.stop();
    }
    emit timeoutChanged();
}

void QQuickToolTip::placeAbove() {
    QQuickItem *parent = parentItem();
    if (!parent)
        return;
    setX((parent->width() - implicitWidth()) / 2);
    setY(-implicitHeight() - 3);
}

void QQuickToolTip::show(const QString &text, int ms) {
    setText(text);
    setTimeout(ms);
    if (m_delay > 0)
        m_delayTimer.start(m_delay);
    else
        open();
}

void QQuickToolTip::hide() {
    m_delayTimer.stop();
    close();
}

QQuickDrawerEdge::QQuickDrawerEdge(QQuickDrawer *drawer, QQuickItem *parent) : QQuickItem(parent), m_drawer(drawer) {
    setAcceptedMouseButtons(Qt::LeftButton);
    setZ(999999);
    place();
}

void QQuickDrawerEdge::place() {
    QQuickItem *window = parentItem();
    if (!window)
        return;
    const qreal margin = m_drawer->isInteractive() ? m_drawer->dragMargin() : 0;
    setVisible(margin > 0);
    switch (m_drawer->edge()) {
    case Qt::LeftEdge:
        setPosition(QPointF(0, 0));
        setSize(QSizeF(margin, window->height()));
        break;
    case Qt::RightEdge:
        setPosition(QPointF(window->width() - margin, 0));
        setSize(QSizeF(margin, window->height()));
        break;
    case Qt::TopEdge:
        setPosition(QPointF(0, 0));
        setSize(QSizeF(window->width(), margin));
        break;
    case Qt::BottomEdge:
        setPosition(QPointF(0, window->height() - margin));
        setSize(QSizeF(window->width(), margin));
        break;
    }
}

void QQuickDrawerEdge::mousePressEvent(QMouseEvent *event) {
    if (!m_drawer->isInteractive() || m_drawer->isVisible()) {
        event->ignore();
        return;
    }
    m_pressPos = mapToScene(event->position());
    m_dragging = false;
    event->accept();
}

void QQuickDrawerEdge::mouseMoveEvent(QMouseEvent *event) {
    const QPointF pos = mapToScene(event->position());
    qreal delta = 0;
    switch (m_drawer->edge()) {
    case Qt::LeftEdge:
        delta = pos.x() - m_pressPos.x();
        break;
    case Qt::RightEdge:
        delta = m_pressPos.x() - pos.x();
        break;
    case Qt::TopEdge:
        delta = pos.y() - m_pressPos.y();
        break;
    case Qt::BottomEdge:
        delta = m_pressPos.y() - pos.y();
        break;
    }
    if (!m_dragging && delta > 0) {
        m_dragging = true;
        setKeepMouseGrab(true);
        m_drawer->open();
    }
    if (m_dragging) {
        const qreal extent = m_drawer->extent();
        m_drawer->setPosition(extent > 0 ? delta / extent : 1);
    }
    event->accept();
}

void QQuickDrawerEdge::mouseReleaseEvent(QMouseEvent *event) {
    if (m_dragging) {
        if (m_drawer->position() >= 0.5)
            m_drawer->setPosition(1);
        else
            m_drawer->close();
    }
    m_dragging = false;
    setKeepMouseGrab(false);
    event->accept();
}

void QQuickDrawerEdge::mouseUngrabEvent() {
    if (m_dragging && m_drawer->position() < 0.5)
        m_drawer->close();
    m_dragging = false;
}

QQuickDrawer::QQuickDrawer(QObject *parent) : QQuickPopup(parent) {
    setModal(true);
    setPadding(0);
    connect(this, &QQuickPopup::aboutToShow, this, [this] {
        // A drawer dragged open by its edge follows the drag; any other way it opens all the way.
        if (!m_edgeItem || !m_edgeItem->isDragging())
            setPosition(1);
    });
    connect(this, &QQuickPopup::closed, this, [this] { setPosition(0); });
    connect(this, &QQuickPopup::parentChanged, this, [this] { makeEdge(); });
}

QQuickDrawer::~QQuickDrawer() { delete m_edgeItem.data(); }

void QQuickDrawer::setEdge(Qt::Edge edge) {
    if (m_edge == edge)
        return;
    m_edge = edge;
    emit edgeChanged();
    if (m_edgeItem)
        m_edgeItem->place();
    reposition();
}

void QQuickDrawer::setPosition(qreal position) {
    position = std::clamp<qreal>(position, 0, 1);
    if (qFuzzyCompare(1 + m_position, 1 + position))
        return;
    m_position = position;
    emit positionChanged();
    reposition();
}

void QQuickDrawer::setDragMargin(qreal margin) {
    if (qFuzzyCompare(1 + m_dragMargin, 1 + margin))
        return;
    m_dragMargin = margin;
    emit dragMarginChanged();
    if (m_edgeItem)
        m_edgeItem->place();
}

void QQuickDrawer::resetDragMargin() { setDragMargin(-1); }

void QQuickDrawer::setInteractive(bool interactive) {
    if (m_interactive == interactive)
        return;
    m_interactive = interactive;
    emit interactiveChanged();
    if (m_edgeItem)
        m_edgeItem->place();
}

qreal QQuickDrawer::extent() const { return m_edge == Qt::LeftEdge || m_edge == Qt::RightEdge ? width() : height(); }

QQuickItem *QQuickDrawer::anchorItem() const {
    QQuickItem *parent = parentItem();
    for (QObject *object = QObject::parent(); !parent && object; object = object->parent()) {
        if (auto *item = qobject_cast<QQuickItem *>(object))
            parent = item;
        else if (auto *window = qobject_cast<QQuickWindow *>(object))
            return window->contentItem();
    }
    return parent;
}

QQuickItem *QQuickDrawer::windowItem() const {
    QQuickItem *anchor = anchorItem();
    return anchor && anchor->window() ? anchor->window()->contentItem() : nullptr;
}

void QQuickDrawer::makeEdge() {
    // The edge goes on the window, so it waits for the item the drawer belongs to to be in one.
    disconnect(m_windowConnection);
    if (QQuickItem *anchor = anchorItem())
        m_windowConnection = connect(anchor, &QQuickItem::windowChanged, this, [this] { makeEdge(); });
    QQuickItem *content = windowItem();
    if (!content) {
        delete m_edgeItem.data();
        return;
    }
    if (m_edgeItem && m_edgeItem->parentItem() == content) {
        m_edgeItem->place();
        return;
    }
    delete m_edgeItem.data();
    m_edgeItem = new QQuickDrawerEdge(this, content);
    connect(content, &QQuickItem::widthChanged, m_edgeItem.data(), [this] { m_edgeItem->place(); });
    connect(content, &QQuickItem::heightChanged, m_edgeItem.data(), [this] { m_edgeItem->place(); });
}

void QQuickDrawer::componentComplete() {
    QQuickPopup::componentComplete();
    if (m_dragMargin < 0)
        m_dragMargin = defaultDragMargin;
    makeEdge();
}

void QQuickDrawer::reposition() {
    showRequestedPosition();
    QQuickItem *overlay = popupItem() ? popupItem()->parentItem() : nullptr;
    if (!overlay || m_placing)
        return;
    m_placing = true;
    QQuickPopupItem *item = popupItem();
    const qreal w = overlay->width();
    const qreal h = overlay->height();
    switch (m_edge) {
    case Qt::LeftEdge:
        item->setHeight(h);
        item->setPosition(QPointF(-item->width() + item->width() * m_position, 0));
        break;
    case Qt::RightEdge:
        item->setHeight(h);
        item->setPosition(QPointF(w - item->width() * m_position, 0));
        break;
    case Qt::TopEdge:
        item->setWidth(w);
        item->setPosition(QPointF(0, -item->height() + item->height() * m_position));
        break;
    case Qt::BottomEdge:
        item->setWidth(w);
        item->setPosition(QPointF(0, h - item->height() * m_position));
        break;
    }
    m_placing = false;
}

#include "moc_qquickmenu_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
