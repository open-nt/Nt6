// MIT License - see LICENSE
// Menu, MenuItem, MenuSeparator, MenuItemGroup, MenuBar and SystemTrayIcon of Qt.labs.platform, shown by QMenu,
// QAction and QSystemTrayIcon of Nt Widgets.
#include "qquicklabsplatform_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtGui/qaction.h>
#include <QtGui/qcursor.h>
#include <QtGui/qkeysequence.h>
#include <QtQuick/qquickitem.h>
#include <QtQuick/qquickwindow.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qmenu.h>
#include <QtWidgets/qsystemtrayicon.h>

namespace QtLabsPlatformPrivate {

bool haveWidgets() { return qobject_cast<QApplication *>(QCoreApplication::instance()) != nullptr; }

QWindow *windowOf(const QObject *object) {
    for (const QObject *o = object; o; o = o->parent()) {
        if (const auto *item = qobject_cast<const QQuickItem *>(o)) {
            if (item->window())
                return item->window();
        } else if (auto *window = qobject_cast<QWindow *>(const_cast<QObject *>(o))) { // NOLINT(*-const-cast)
            return window;
        }
    }
    return nullptr;
}

} // namespace QtLabsPlatformPrivate

using QtLabsPlatformPrivate::haveWidgets;

// ---- Icon ----

void QQuickLabsPlatformIcon::setName(const QString &name) {
    if (m_name == name)
        return;
    m_name = name;
    emit nameChanged();
    emit iconChanged();
}

void QQuickLabsPlatformIcon::setSource(const QUrl &source) {
    if (m_source == source)
        return;
    m_source = source;
    emit sourceChanged();
    emit iconChanged();
}

void QQuickLabsPlatformIcon::setMask(bool mask) {
    if (m_mask == mask)
        return;
    m_mask = mask;
    emit maskChanged();
    emit iconChanged();
}

QIcon QQuickLabsPlatformIcon::icon() const {
    QIcon fromSource;
    if (!m_source.isEmpty()) {
        const QString scheme = m_source.scheme();
        if (scheme == QLatin1String("qrc"))
            fromSource = QIcon(QLatin1Char(':') + m_source.path());
        else if (m_source.isLocalFile())
            fromSource = QIcon(m_source.toLocalFile());
        else if (scheme.isEmpty())
            fromSource = QIcon(m_source.path());
    }
    if (m_name.isEmpty())
        return fromSource;
    return QIcon::fromTheme(m_name, fromSource);
}

// ---- MenuItem ----

QQuickLabsPlatformMenuItem::QQuickLabsPlatformMenuItem(QObject *parent)
    : QObject(parent), m_icon(new QQuickLabsPlatformIcon(this)) {
    connect(m_icon, &QQuickLabsPlatformIcon::iconChanged, this, &QQuickLabsPlatformMenuItem::sync);
}

QQuickLabsPlatformMenuItem::~QQuickLabsPlatformMenuItem() {
    if (m_group)
        m_group->removeItem(this);
    if (m_menu)
        m_menu->removeItem(this);
}

void QQuickLabsPlatformMenuItem::setMenu(QQuickLabsPlatformMenu *menu) {
    if (m_menu == menu)
        return;
    m_menu = menu;
    emit menuChanged();
}

void QQuickLabsPlatformMenuItem::setSubMenu(QQuickLabsPlatformMenu *menu) {
    if (m_subMenu == menu)
        return;
    m_subMenu = menu;
    sync();
    emit subMenuChanged();
}

void QQuickLabsPlatformMenuItem::setGroup(QQuickLabsPlatformMenuItemGroup *group) {
    if (m_group == group)
        return;
    if (m_group)
        m_group->removeItem(this);
    m_group = group;
    if (group)
        group->addItem(this);
    sync();
    emit groupChanged();
}

void QQuickLabsPlatformMenuItem::setEnabled(bool enabled) {
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    sync();
    emit enabledChanged();
}

void QQuickLabsPlatformMenuItem::setVisible(bool visible) {
    if (m_visible == visible)
        return;
    m_visible = visible;
    sync();
    emit visibleChanged();
}

void QQuickLabsPlatformMenuItem::setSeparator(bool separator) {
    if (m_separator == separator)
        return;
    m_separator = separator;
    sync();
    emit separatorChanged();
}

void QQuickLabsPlatformMenuItem::setCheckable(bool checkable) {
    if (m_checkable == checkable)
        return;
    m_checkable = checkable;
    sync();
    emit checkableChanged();
}

void QQuickLabsPlatformMenuItem::setChecked(bool checked) {
    if (m_checked == checked)
        return;
    m_checked = checked;
    sync();
    emit checkedChanged();
    if (m_group)
        m_group->itemCheckedChanged(this);
}

void QQuickLabsPlatformMenuItem::setRole(int role) {
    if (m_role == role)
        return;
    m_role = role;
    sync();
    emit roleChanged();
}

QString QQuickLabsPlatformMenuItem::text() const {
    // The item of a submenu shows the title of the submenu.
    if (m_subMenu && m_text.isEmpty())
        return m_subMenu->title();
    return m_text;
}

void QQuickLabsPlatformMenuItem::setText(const QString &text) {
    if (m_text == text)
        return;
    m_text = text;
    sync();
    emit textChanged();
}

void QQuickLabsPlatformMenuItem::setShortcut(const QVariant &shortcut) {
    if (m_shortcut == shortcut)
        return;
    m_shortcut = shortcut;
    sync();
    emit shortcutChanged();
}

void QQuickLabsPlatformMenuItem::setFont(const QFont &font) {
    if (m_font == font)
        return;
    m_font = font;
    sync();
    emit fontChanged();
}

QAction *QQuickLabsPlatformMenuItem::action() {
    if (!m_action) {
        m_action = std::make_unique<QAction>();
        connect(m_action.get(), &QAction::triggered, this, [this] { activate(); });
        connect(m_action.get(), &QAction::hovered, this, [this] {
            emit hovered();
            if (m_group)
                emit m_group->hovered(this);
        });
        sync();
    }
    return m_action.get();
}

bool QQuickLabsPlatformMenuItem::isEffectivelyEnabled() const {
    return m_enabled && (!m_group || m_group->isEnabled()) && (!m_subMenu || m_subMenu->isEnabled());
}

bool QQuickLabsPlatformMenuItem::isEffectivelyVisible() const {
    return m_visible && (!m_group || m_group->isVisible()) && (!m_subMenu || m_subMenu->isVisible());
}

void QQuickLabsPlatformMenuItem::sync() {
    if (!m_action)
        return;
    QAction *a = m_action.get();
    a->setSeparator(m_separator);
    a->setText(text());
    a->setCheckable(m_checkable);
    a->setChecked(m_checked);
    a->setEnabled(isEffectivelyEnabled());
    a->setVisible(isEffectivelyVisible());
    a->setMenuRole(static_cast<QAction::MenuRole>(m_role));
    a->setFont(m_font);
    a->setIcon(m_subMenu && m_icon->name().isEmpty() && m_icon->source().isEmpty() ? m_subMenu->icon()->icon()
                                                                                    : m_icon->icon());
    if (m_shortcut.metaType().id() == QMetaType::Int)
        a->setShortcut(QKeySequence(static_cast<QKeySequence::StandardKey>(m_shortcut.toInt())));
    else
        a->setShortcut(QKeySequence(m_shortcut.toString()));
    a->setMenu(m_subMenu ? m_subMenu->widget() : nullptr);
}

void QQuickLabsPlatformMenuItem::componentComplete() { sync(); }

void QQuickLabsPlatformMenuItem::toggle() {
    if (m_checkable)
        setChecked(!m_checked);
}

void QQuickLabsPlatformMenuItem::activate() {
    // QAction toggles a checkable action before it triggers; the item follows it, except that an exclusive group
    // keeps its checked item checked.
    if (m_checkable && m_action) {
        const bool checked = m_action->isChecked();
        if (!checked && m_group && m_group->isExclusive() && m_group->checkedItem() == this)
            m_action->setChecked(true);
        else
            setChecked(checked);
    }
    emit triggered();
    if (m_group)
        emit m_group->triggered(this);
}

// ---- MenuSeparator ----

QQuickLabsPlatformMenuSeparator::QQuickLabsPlatformMenuSeparator(QObject *parent)
    : QQuickLabsPlatformMenuItem(parent) {
    setSeparator(true);
}

// ---- MenuItemGroup ----

QQuickLabsPlatformMenuItemGroup::QQuickLabsPlatformMenuItemGroup(QObject *parent) : QObject(parent) {}

QQuickLabsPlatformMenuItemGroup::~QQuickLabsPlatformMenuItemGroup() {
    const QList<QQuickLabsPlatformMenuItem *> items = itemList();
    m_items.clear();
    for (QQuickLabsPlatformMenuItem *item : items) {
        item->m_group = nullptr;
        item->sync();
    }
}

void QQuickLabsPlatformMenuItemGroup::setEnabled(bool enabled) {
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    syncItems();
    emit enabledChanged();
}

void QQuickLabsPlatformMenuItemGroup::setVisible(bool visible) {
    if (m_visible == visible)
        return;
    m_visible = visible;
    syncItems();
    emit visibleChanged();
}

void QQuickLabsPlatformMenuItemGroup::setExclusive(bool exclusive) {
    if (m_exclusive == exclusive)
        return;
    m_exclusive = exclusive;
    emit exclusiveChanged();
}

void QQuickLabsPlatformMenuItemGroup::setCheckedItem(QQuickLabsPlatformMenuItem *item) {
    if (m_checkedItem == item)
        return;
    QPointer<QQuickLabsPlatformMenuItem> previous = m_checkedItem;
    m_checkedItem = item;
    if (item)
        item->setChecked(true);
    if (previous && m_exclusive)
        previous->setChecked(false);
    emit checkedItemChanged();
}

QList<QQuickLabsPlatformMenuItem *> QQuickLabsPlatformMenuItemGroup::itemList() const {
    QList<QQuickLabsPlatformMenuItem *> items;
    for (const QPointer<QQuickLabsPlatformMenuItem> &item : m_items) {
        if (item)
            items.append(item.data());
    }
    return items;
}

void QQuickLabsPlatformMenuItemGroup::addItem(QQuickLabsPlatformMenuItem *item) {
    if (!item || m_items.contains(item))
        return;
    m_items.append(item);
    if (item->group() != this)
        item->setGroup(this);
    if (item->isChecked())
        itemCheckedChanged(item);
    emit itemsChanged();
}

void QQuickLabsPlatformMenuItemGroup::removeItem(QQuickLabsPlatformMenuItem *item) {
    if (!item || !m_items.removeOne(item))
        return;
    if (item->group() == this) {
        item->m_group = nullptr;
        item->sync();
        emit item->groupChanged();
    }
    if (m_checkedItem == item) {
        m_checkedItem = nullptr;
        emit checkedItemChanged();
    }
    emit itemsChanged();
}

void QQuickLabsPlatformMenuItemGroup::clear() {
    const QList<QQuickLabsPlatformMenuItem *> items = itemList();
    for (QQuickLabsPlatformMenuItem *item : items)
        removeItem(item);
}

void QQuickLabsPlatformMenuItemGroup::itemCheckedChanged(QQuickLabsPlatformMenuItem *item) {
    if (item->isChecked()) {
        if (m_checkedItem == item)
            return;
        QPointer<QQuickLabsPlatformMenuItem> previous = m_checkedItem;
        m_checkedItem = item;
        if (m_exclusive && previous)
            previous->setChecked(false);
        emit checkedItemChanged();
    } else if (m_checkedItem == item) {
        m_checkedItem = nullptr;
        emit checkedItemChanged();
    }
}

void QQuickLabsPlatformMenuItemGroup::syncItems() {
    for (QQuickLabsPlatformMenuItem *item : itemList())
        item->sync();
}

QQmlListProperty<QQuickLabsPlatformMenuItem> QQuickLabsPlatformMenuItemGroup::items() {
    return {this,
            nullptr,
            &QQuickLabsPlatformMenuItemGroup::appendItem,
            &QQuickLabsPlatformMenuItemGroup::itemCount,
            &QQuickLabsPlatformMenuItemGroup::itemAt,
            &QQuickLabsPlatformMenuItemGroup::clearItems};
}

void QQuickLabsPlatformMenuItemGroup::appendItem(QQmlListProperty<QQuickLabsPlatformMenuItem> *list,
                                                 QQuickLabsPlatformMenuItem *item) {
    static_cast<QQuickLabsPlatformMenuItemGroup *>(list->object)->addItem(item);
}

qsizetype QQuickLabsPlatformMenuItemGroup::itemCount(QQmlListProperty<QQuickLabsPlatformMenuItem> *list) {
    return static_cast<QQuickLabsPlatformMenuItemGroup *>(list->object)->itemList().size();
}

QQuickLabsPlatformMenuItem *QQuickLabsPlatformMenuItemGroup::itemAt(QQmlListProperty<QQuickLabsPlatformMenuItem> *list,
                                                                     qsizetype index) {
    return static_cast<QQuickLabsPlatformMenuItemGroup *>(list->object)->itemList().value(index);
}

void QQuickLabsPlatformMenuItemGroup::clearItems(QQmlListProperty<QQuickLabsPlatformMenuItem> *list) {
    static_cast<QQuickLabsPlatformMenuItemGroup *>(list->object)->clear();
}

// ---- Menu ----

QQuickLabsPlatformMenu::QQuickLabsPlatformMenu(QObject *parent)
    : QObject(parent), m_menuItem(new QQuickLabsPlatformMenuItem(this)), m_icon(new QQuickLabsPlatformIcon(this)) {
    m_menuItem->setSubMenu(this);
    connect(m_icon, &QQuickLabsPlatformIcon::iconChanged, this, [this] {
        syncWidget();
        m_menuItem->sync();
    });
}

QQuickLabsPlatformMenu::~QQuickLabsPlatformMenu() {
    if (m_parentMenu)
        m_parentMenu->removeMenu(this);
    if (m_menuBar)
        m_menuBar->removeMenu(this);
    if (m_systemTrayIcon && m_systemTrayIcon->menu() == this)
        m_systemTrayIcon->setMenu(nullptr);
    // The items outlive the menu when they belong to something else.
    for (const QPointer<QQuickLabsPlatformMenuItem> &item : std::as_const(m_items)) {
        if (item)
            item->setMenu(nullptr);
    }
    m_items.clear();
    // The actions of the items belong to them, not to the menu.
    if (m_widget)
        m_widget->clear();
    m_menuItem->m_subMenu = nullptr;
}

QQmlListProperty<QObject> QQuickLabsPlatformMenu::data() {
    return {this,
            nullptr,
            &QQuickLabsPlatformMenu::appendData,
            &QQuickLabsPlatformMenu::dataCount,
            &QQuickLabsPlatformMenu::dataAt,
            &QQuickLabsPlatformMenu::clearData};
}

void QQuickLabsPlatformMenu::appendData(QQmlListProperty<QObject> *list, QObject *object) {
    if (!object)
        return;
    auto *self = static_cast<QQuickLabsPlatformMenu *>(list->object);
    if (auto *submenu = qobject_cast<QQuickLabsPlatformMenu *>(object))
        self->addMenu(submenu);
    else if (auto *item = qobject_cast<QQuickLabsPlatformMenuItem *>(object))
        self->addItem(item);
    else if (!object->parent())
        object->setParent(self);
    self->m_data.append(object);
}

qsizetype QQuickLabsPlatformMenu::dataCount(QQmlListProperty<QObject> *list) {
    return static_cast<QQuickLabsPlatformMenu *>(list->object)->m_data.size();
}

QObject *QQuickLabsPlatformMenu::dataAt(QQmlListProperty<QObject> *list, qsizetype index) {
    return static_cast<QQuickLabsPlatformMenu *>(list->object)->m_data.value(index);
}

void QQuickLabsPlatformMenu::clearData(QQmlListProperty<QObject> *list) {
    auto *self = static_cast<QQuickLabsPlatformMenu *>(list->object);
    self->m_data.clear();
    self->clear();
}

QQmlListProperty<QQuickLabsPlatformMenuItem> QQuickLabsPlatformMenu::items() {
    return {this,
            nullptr,
            &QQuickLabsPlatformMenu::appendItem,
            &QQuickLabsPlatformMenu::itemCount,
            &QQuickLabsPlatformMenu::itemAt,
            &QQuickLabsPlatformMenu::clearItems};
}

void QQuickLabsPlatformMenu::appendItem(QQmlListProperty<QQuickLabsPlatformMenuItem> *list,
                                        QQuickLabsPlatformMenuItem *item) {
    static_cast<QQuickLabsPlatformMenu *>(list->object)->addItem(item);
}

qsizetype QQuickLabsPlatformMenu::itemCount(QQmlListProperty<QQuickLabsPlatformMenuItem> *list) {
    return static_cast<QQuickLabsPlatformMenu *>(list->object)->itemList().size();
}

QQuickLabsPlatformMenuItem *QQuickLabsPlatformMenu::itemAt(QQmlListProperty<QQuickLabsPlatformMenuItem> *list,
                                                            qsizetype index) {
    return static_cast<QQuickLabsPlatformMenu *>(list->object)->itemList().value(index);
}

void QQuickLabsPlatformMenu::clearItems(QQmlListProperty<QQuickLabsPlatformMenuItem> *list) {
    static_cast<QQuickLabsPlatformMenu *>(list->object)->clear();
}

QList<QQuickLabsPlatformMenuItem *> QQuickLabsPlatformMenu::itemList() const {
    QList<QQuickLabsPlatformMenuItem *> items;
    for (const QPointer<QQuickLabsPlatformMenuItem> &item : m_items) {
        if (item)
            items.append(item.data());
    }
    return items;
}

void QQuickLabsPlatformMenu::setMenuBar(QQuickLabsPlatformMenuBar *menuBar) {
    if (m_menuBar == menuBar)
        return;
    m_menuBar = menuBar;
    emit menuBarChanged();
}

void QQuickLabsPlatformMenu::setParentMenu(QQuickLabsPlatformMenu *menu) {
    if (m_parentMenu == menu)
        return;
    m_parentMenu = menu;
    emit parentMenuChanged();
}

void QQuickLabsPlatformMenu::setSystemTrayIcon(QQuickLabsPlatformSystemTrayIcon *icon) {
    if (m_systemTrayIcon == icon)
        return;
    m_systemTrayIcon = icon;
    emit systemTrayIconChanged();
}

void QQuickLabsPlatformMenu::setEnabled(bool enabled) {
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    syncWidget();
    m_menuItem->sync();
    emit enabledChanged();
}

void QQuickLabsPlatformMenu::setVisible(bool visible) {
    if (m_visible == visible)
        return;
    m_visible = visible;
    m_menuItem->sync();
    emit visibleChanged();
}

void QQuickLabsPlatformMenu::setMinimumWidth(int width) {
    if (m_minimumWidth == width)
        return;
    m_minimumWidth = width;
    syncWidget();
    emit minimumWidthChanged();
}

void QQuickLabsPlatformMenu::setType(int type) {
    if (m_type == type)
        return;
    m_type = type;
    emit typeChanged();
}

void QQuickLabsPlatformMenu::setTitle(const QString &title) {
    if (m_title == title)
        return;
    m_title = title;
    syncWidget();
    m_menuItem->sync();
    emit titleChanged();
    emit m_menuItem->textChanged();
}

void QQuickLabsPlatformMenu::setFont(const QFont &font) {
    if (m_font == font)
        return;
    m_font = font;
    syncWidget();
    emit fontChanged();
}

QMenu *QQuickLabsPlatformMenu::widget() {
    if (!m_widget && haveWidgets()) {
        m_widget = std::make_unique<QMenu>();
        connect(m_widget.get(), &QMenu::aboutToShow, this, &QQuickLabsPlatformMenu::aboutToShow);
        connect(m_widget.get(), &QMenu::aboutToHide, this, &QQuickLabsPlatformMenu::aboutToHide);
        syncWidget();
        rebuild();
    }
    return m_widget.get();
}

void QQuickLabsPlatformMenu::syncWidget() {
    if (!m_widget)
        return;
    m_widget->setTitle(m_title);
    m_widget->setIcon(m_icon->icon());
    m_widget->setEnabled(m_enabled);
    m_widget->setFont(m_font);
    m_widget->setMinimumWidth(m_minimumWidth > 0 ? m_minimumWidth : 0);
}

void QQuickLabsPlatformMenu::rebuild() {
    if (!m_widget)
        return;
    m_widget->clear();
    for (QQuickLabsPlatformMenuItem *item : itemList())
        m_widget->addAction(item->action());
}

void QQuickLabsPlatformMenu::componentComplete() { m_complete = true; }

void QQuickLabsPlatformMenu::addItem(QQuickLabsPlatformMenuItem *item) { insertItem(int(m_items.size()), item); }

void QQuickLabsPlatformMenu::insertItem(int index, QQuickLabsPlatformMenuItem *item) {
    if (!item || m_items.contains(item))
        return;
    if (item->menu() && item->menu() != this)
        item->menu()->removeItem(item);
    const qsizetype at = qBound(qsizetype(0), qsizetype(index), m_items.size());
    m_items.insert(at, item);
    item->setMenu(this);
    if (QQuickLabsPlatformMenu *submenu = item->subMenu()) {
        if (submenu != this)
            submenu->setParentMenu(this);
    }
    if (m_widget) {
        QAction *before = nullptr;
        const QList<QQuickLabsPlatformMenuItem *> items = itemList();
        const qsizetype position = items.indexOf(item);
        if (position + 1 < items.size())
            before = items.at(position + 1)->action();
        m_widget->insertAction(before, item->action());
    }
    emit itemsChanged();
}

void QQuickLabsPlatformMenu::removeItem(QQuickLabsPlatformMenuItem *item) {
    if (!item || !m_items.removeOne(item))
        return;
    if (m_widget && item->m_action)
        m_widget->removeAction(item->m_action.get());
    if (item->menu() == this)
        item->setMenu(nullptr);
    if (QQuickLabsPlatformMenu *submenu = item->subMenu()) {
        if (submenu->parentMenu() == this)
            submenu->setParentMenu(nullptr);
    }
    emit itemsChanged();
}

void QQuickLabsPlatformMenu::addMenu(QQuickLabsPlatformMenu *submenu) { insertMenu(int(m_items.size()), submenu); }

void QQuickLabsPlatformMenu::insertMenu(int index, QQuickLabsPlatformMenu *submenu) {
    if (!submenu || submenu == this)
        return;
    insertItem(index, submenu->menuItem());
}

void QQuickLabsPlatformMenu::removeMenu(QQuickLabsPlatformMenu *submenu) {
    if (submenu)
        removeItem(submenu->menuItem());
}

void QQuickLabsPlatformMenu::clear() {
    const QList<QQuickLabsPlatformMenuItem *> items = itemList();
    if (items.isEmpty())
        return;
    for (QQuickLabsPlatformMenuItem *item : items)
        removeItem(item);
}

void QQuickLabsPlatformMenu::open() { popupAt(QCursor::pos(), nullptr); }

void QQuickLabsPlatformMenu::open(QObject *targetOrItem) {
    if (auto *item = qobject_cast<QQuickLabsPlatformMenuItem *>(targetOrItem)) {
        popupAt(QCursor::pos(), item);
        return;
    }
    open(targetOrItem, nullptr);
}

void QQuickLabsPlatformMenu::open(QObject *target, QObject *item) {
    auto *menuItem = qobject_cast<QQuickLabsPlatformMenuItem *>(item);
    auto *targetItem = qobject_cast<QQuickItem *>(target);
    if (!targetItem || !targetItem->window()) {
        popupAt(QCursor::pos(), menuItem);
        return;
    }
    // The menu opens at the top left corner of the target.
    const QPointF scene = targetItem->mapToScene(QPointF(0, 0));
    popupAt(targetItem->window()->mapToGlobal(scene.toPoint()), menuItem);
}

void QQuickLabsPlatformMenu::popupAt(const QPoint &globalPos, QQuickLabsPlatformMenuItem *item) {
    QMenu *menu = widget();
    if (!menu)
        return;
    QAction *at = item && item->menu() == this ? item->action() : nullptr;
    menu->popup(globalPos, at);
}

void QQuickLabsPlatformMenu::close() {
    if (m_widget)
        m_widget->hide();
}

// ---- MenuBar ----

QQuickLabsPlatformMenuBar::QQuickLabsPlatformMenuBar(QObject *parent) : QObject(parent) {}

QQuickLabsPlatformMenuBar::~QQuickLabsPlatformMenuBar() {
    for (const QPointer<QQuickLabsPlatformMenu> &menu : std::as_const(m_menus)) {
        if (menu)
            menu->setMenuBar(nullptr);
    }
}

QQmlListProperty<QObject> QQuickLabsPlatformMenuBar::data() {
    return {this,
            nullptr,
            &QQuickLabsPlatformMenuBar::appendData,
            &QQuickLabsPlatformMenuBar::dataCount,
            &QQuickLabsPlatformMenuBar::dataAt,
            &QQuickLabsPlatformMenuBar::clearData};
}

void QQuickLabsPlatformMenuBar::appendData(QQmlListProperty<QObject> *list, QObject *object) {
    if (!object)
        return;
    auto *self = static_cast<QQuickLabsPlatformMenuBar *>(list->object);
    if (auto *menu = qobject_cast<QQuickLabsPlatformMenu *>(object))
        self->addMenu(menu);
    else if (!object->parent())
        object->setParent(self);
    self->m_data.append(object);
}

qsizetype QQuickLabsPlatformMenuBar::dataCount(QQmlListProperty<QObject> *list) {
    return static_cast<QQuickLabsPlatformMenuBar *>(list->object)->m_data.size();
}

QObject *QQuickLabsPlatformMenuBar::dataAt(QQmlListProperty<QObject> *list, qsizetype index) {
    return static_cast<QQuickLabsPlatformMenuBar *>(list->object)->m_data.value(index);
}

void QQuickLabsPlatformMenuBar::clearData(QQmlListProperty<QObject> *list) {
    auto *self = static_cast<QQuickLabsPlatformMenuBar *>(list->object);
    self->m_data.clear();
    self->clear();
}

QQmlListProperty<QQuickLabsPlatformMenu> QQuickLabsPlatformMenuBar::menus() {
    return {this,
            nullptr,
            &QQuickLabsPlatformMenuBar::appendMenu,
            &QQuickLabsPlatformMenuBar::menuCount,
            &QQuickLabsPlatformMenuBar::menuAt,
            &QQuickLabsPlatformMenuBar::clearMenus};
}

void QQuickLabsPlatformMenuBar::appendMenu(QQmlListProperty<QQuickLabsPlatformMenu> *list,
                                           QQuickLabsPlatformMenu *menu) {
    static_cast<QQuickLabsPlatformMenuBar *>(list->object)->addMenu(menu);
}

qsizetype QQuickLabsPlatformMenuBar::menuCount(QQmlListProperty<QQuickLabsPlatformMenu> *list) {
    return static_cast<QQuickLabsPlatformMenuBar *>(list->object)->menuList().size();
}

QQuickLabsPlatformMenu *QQuickLabsPlatformMenuBar::menuAt(QQmlListProperty<QQuickLabsPlatformMenu> *list,
                                                          qsizetype index) {
    return static_cast<QQuickLabsPlatformMenuBar *>(list->object)->menuList().value(index);
}

void QQuickLabsPlatformMenuBar::clearMenus(QQmlListProperty<QQuickLabsPlatformMenu> *list) {
    static_cast<QQuickLabsPlatformMenuBar *>(list->object)->clear();
}

QList<QQuickLabsPlatformMenu *> QQuickLabsPlatformMenuBar::menuList() const {
    QList<QQuickLabsPlatformMenu *> menus;
    for (const QPointer<QQuickLabsPlatformMenu> &menu : m_menus) {
        if (menu)
            menus.append(menu.data());
    }
    return menus;
}

QWindow *QQuickLabsPlatformMenuBar::window() const {
    if (m_windowSet)
        return m_window;
    return QtLabsPlatformPrivate::windowOf(parent());
}

void QQuickLabsPlatformMenuBar::setWindow(QWindow *window) {
    if (m_windowSet && m_window == window)
        return;
    m_windowSet = true;
    m_window = window;
    emit windowChanged();
}

void QQuickLabsPlatformMenuBar::componentComplete() {
    if (!m_windowSet && window())
        emit windowChanged();
}

void QQuickLabsPlatformMenuBar::addMenu(QQuickLabsPlatformMenu *menu) { insertMenu(int(m_menus.size()), menu); }

void QQuickLabsPlatformMenuBar::insertMenu(int index, QQuickLabsPlatformMenu *menu) {
    if (!menu || m_menus.contains(menu))
        return;
    if (menu->menuBar() && menu->menuBar() != this)
        menu->menuBar()->removeMenu(menu);
    m_menus.insert(qBound(qsizetype(0), qsizetype(index), m_menus.size()), menu);
    menu->setMenuBar(this);
    emit menusChanged();
}

void QQuickLabsPlatformMenuBar::removeMenu(QQuickLabsPlatformMenu *menu) {
    if (!menu || !m_menus.removeOne(menu))
        return;
    if (menu->menuBar() == this)
        menu->setMenuBar(nullptr);
    emit menusChanged();
}

void QQuickLabsPlatformMenuBar::clear() {
    for (QQuickLabsPlatformMenu *menu : menuList())
        removeMenu(menu);
}

// ---- SystemTrayIcon ----

QQuickLabsPlatformSystemTrayIcon::QQuickLabsPlatformSystemTrayIcon(QObject *parent)
    : QObject(parent), m_icon(new QQuickLabsPlatformIcon(this)) {
    connect(m_icon, &QQuickLabsPlatformIcon::iconChanged, this, &QQuickLabsPlatformSystemTrayIcon::sync);
}

QQuickLabsPlatformSystemTrayIcon::~QQuickLabsPlatformSystemTrayIcon() {
    if (m_menu && m_menu->systemTrayIcon() == this)
        m_menu->setSystemTrayIcon(nullptr);
}

bool QQuickLabsPlatformSystemTrayIcon::isAvailable() const {
    return haveWidgets() && QSystemTrayIcon::isSystemTrayAvailable();
}

bool QQuickLabsPlatformSystemTrayIcon::supportsMessages() const {
    return haveWidgets() && QSystemTrayIcon::supportsMessages();
}

void QQuickLabsPlatformSystemTrayIcon::setVisible(bool visible) {
    if (m_visible == visible)
        return;
    m_visible = visible;
    sync();
    emit visibleChanged();
}

void QQuickLabsPlatformSystemTrayIcon::setTooltip(const QString &tooltip) {
    if (m_tooltip == tooltip)
        return;
    m_tooltip = tooltip;
    sync();
    emit tooltipChanged();
}

void QQuickLabsPlatformSystemTrayIcon::setMenu(QQuickLabsPlatformMenu *menu) {
    if (m_menu == menu)
        return;
    if (m_menu && m_menu->systemTrayIcon() == this)
        m_menu->setSystemTrayIcon(nullptr);
    m_menu = menu;
    if (menu)
        menu->setSystemTrayIcon(this);
    sync();
    emit menuChanged();
}

QRect QQuickLabsPlatformSystemTrayIcon::geometry() const { return m_tray ? m_tray->geometry() : QRect(); }

void QQuickLabsPlatformSystemTrayIcon::componentComplete() {
    m_complete = true;
    sync();
}

void QQuickLabsPlatformSystemTrayIcon::show() { setVisible(true); }

void QQuickLabsPlatformSystemTrayIcon::hide() { setVisible(false); }

void QQuickLabsPlatformSystemTrayIcon::showMessage(const QString &title, const QString &message, int icon,
                                                   int msecs) {
    if (m_tray)
        m_tray->showMessage(title, message, static_cast<QSystemTrayIcon::MessageIcon>(icon), msecs);
}

void QQuickLabsPlatformSystemTrayIcon::sync() {
    if (!m_complete || !haveWidgets())
        return;
    if (!m_tray) {
        if (!m_visible)
            return;
        m_tray = std::make_unique<QSystemTrayIcon>();
        connect(m_tray.get(), &QSystemTrayIcon::activated, this,
                [this](QSystemTrayIcon::ActivationReason reason) { emit activated(int(reason)); });
        connect(m_tray.get(), &QSystemTrayIcon::messageClicked, this,
                &QQuickLabsPlatformSystemTrayIcon::messageClicked);
    }
    m_tray->setIcon(m_icon->icon());
    m_tray->setToolTip(m_tooltip);
    m_tray->setContextMenu(m_menu ? m_menu->widget() : nullptr);
    m_tray->setVisible(m_visible);
    emit geometryChanged();
}
