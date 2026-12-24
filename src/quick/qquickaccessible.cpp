// MIT License - see LICENSE
#include "qquickaccessible_p.h"

#include "qaccessible_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qmetaobject.h>
#include <QtCore/qpointer.h>
#include <QtGui/qaccessibleobject.h>
#include <QtGui/qguiapplication.h>
#include <QtQml/qqml.h>
#include <QtQuick/qquickitem.h>
#include <QtQuick/qquickwindow.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

// The class names of the controls and items that have a role of their own, from the most derived class up.
QAccessible::Role defaultRole(const QObject *item) {
    static const struct {
        const char *className;
        QAccessible::Role role;
    } table[] = {
        {"QQuickTextField", QAccessible::EditableText},
        {"QQuickTextInput", QAccessible::EditableText},
        {"QQuickTextArea", QAccessible::EditableText},
        {"QQuickTextEdit", QAccessible::EditableText},
        {"QQuickLabel", QAccessible::StaticText},
        {"QQuickText", QAccessible::StaticText},
        {"QQuickCheckBox", QAccessible::CheckBox},
        {"QQuickCheckDelegate", QAccessible::CheckBox},
        {"QQuickSwitch", QAccessible::CheckBox},
        {"QQuickSwitchDelegate", QAccessible::CheckBox},
        {"QQuickRadioButton", QAccessible::RadioButton},
        {"QQuickRadioDelegate", QAccessible::RadioButton},
        {"QQuickTabButton", QAccessible::PageTab},
        {"QQuickMenuItem", QAccessible::MenuItem},
        {"QQuickMenuBarItem", QAccessible::MenuItem},
        {"QQuickItemDelegate", QAccessible::ListItem},
        {"QQuickAbstractButton", QAccessible::Button},
        {"QQuickTabBar", QAccessible::PageTabList},
        {"QQuickMenuBar", QAccessible::MenuBar},
        {"QQuickRangeSlider", QAccessible::Slider},
        {"QQuickSlider", QAccessible::Slider},
        {"QQuickDial", QAccessible::Dial},
        {"QQuickProgressBar", QAccessible::ProgressBar},
        {"QQuickBusyIndicator", QAccessible::Indicator},
        {"QQuickSpinBox", QAccessible::SpinBox},
        {"QQuickComboBox", QAccessible::ComboBox},
        {"QQuickGroupBox", QAccessible::Grouping},
        {"QQuickToolBar", QAccessible::ToolBar},
        {"QQuickScrollBar", QAccessible::ScrollBar},
        {"QQuickScrollIndicator", QAccessible::Indicator},
        {"QQuickPageIndicator", QAccessible::Indicator},
        {"QQuickToolSeparator", QAccessible::Separator},
        {"QQuickMenuSeparator", QAccessible::Separator},
        {"QQuickTumbler", QAccessible::List},
        {"QQuickPopupItem", QAccessible::Dialog},
        {"QQuickPage", QAccessible::Pane},
        {"QQuickFrame", QAccessible::Pane},
        {"QQuickPane", QAccessible::Pane},
    };
    for (const QMetaObject *mo = item->metaObject(); mo; mo = mo->superClass()) {
        const char *name = mo->className();
        for (const auto &entry : table)
            if (std::strcmp(name, entry.className) == 0)
                return entry.role;
    }
    return QAccessible::NoRole;
}

QAccessible::Role roleOf(const QQuickItem *item) {
    if (QQuickAccessibleAttached *a = QQuickAccessibleAttached::attachedOf(item); a && a->roleSet())
        return static_cast<QAccessible::Role>(a->role());
    return defaultRole(item);
}

// Roles whose items show their content themselves: the items inside them are not in the tree.
bool isLeaf(QAccessible::Role role) {
    switch (role) {
    case QAccessible::Button:
    case QAccessible::CheckBox:
    case QAccessible::RadioButton:
    case QAccessible::Slider:
    case QAccessible::Dial:
    case QAccessible::ProgressBar:
    case QAccessible::SpinBox:
    case QAccessible::ComboBox:
    case QAccessible::EditableText:
    case QAccessible::StaticText:
    case QAccessible::MenuItem:
    case QAccessible::PageTab:
    case QAccessible::ListItem:
    case QAccessible::Separator:
    case QAccessible::Indicator:
    case QAccessible::ScrollBar:
    case QAccessible::Graphic:
        return true;
    default:
        return false;
    }
}

bool isA(const QObject *object, const char *className) {
    for (const QMetaObject *mo = object->metaObject(); mo; mo = mo->superClass())
        if (std::strcmp(mo->className(), className) == 0)
            return true;
    return false;
}

bool hasProperty(const QObject *object, const char *name) { return object->metaObject()->indexOfProperty(name) >= 0; }

void collectChildren(const QQuickItem *item, QList<QQuickItem *> *out) {
    QList<QQuickItem *> children = item->childItems();
    for (QQuickItem *c : children) {
        if (!c->isVisible())
            continue;
        if (QtPrivate::isAccessibleQuickItem(c))
            out->append(c);
        else
            collectChildren(c, out);
    }
}

QList<QQuickItem *> accessibleChildren(const QQuickItem *item) {
    QList<QQuickItem *> list;
    if (item && !(QtPrivate::isAccessibleQuickItem(item) && isLeaf(roleOf(item))))
        collectChildren(item, &list);
    return list;
}

// The nearest ancestor of `item` that is in the tree, or nullptr if it is at the top of its window.
QQuickItem *accessibleParent(const QQuickItem *item) {
    for (QQuickItem *p = item ? item->parentItem() : nullptr; p; p = p->parentItem())
        if (QtPrivate::isAccessibleQuickItem(p))
            return p;
    return nullptr;
}

QQuickItem *nearestAccessible(QQuickItem *item) {
    for (QQuickItem *i = item; i; i = i->parentItem())
        if (QtPrivate::isAccessibleQuickItem(i))
            return i;
    return nullptr;
}

QRect globalRect(const QQuickItem *item) {
    if (!item || !item->window())
        return QRect();
    const QRectF scene = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
    const QPoint origin = item->window()->mapToGlobal(QPoint(0, 0));
    return QRect(origin.x() + static_cast<int>(std::lround(scene.x())),
                 origin.y() + static_cast<int>(std::lround(scene.y())), static_cast<int>(std::lround(scene.width())),
                 static_cast<int>(std::lround(scene.height())));
}

class AccessibleQuickItem : public QAccessibleObject,
                            public QAccessibleActionInterface,
                            public QAccessibleValueInterface,
                            public QAccessibleTextInterface,
                            public QAccessibleEditableTextInterface {
public:
    explicit AccessibleQuickItem(QQuickItem *item) : QAccessibleObject(item) { QQuickAccessibleNotifier::watch(item); }

    QQuickItem *item() const { return static_cast<QQuickItem *>(object()); }
    QQuickAccessibleAttached *attached() const { return QQuickAccessibleAttached::attachedOf(item()); }

    bool isRange() const {
        const QAccessible::Role r = role();
        return (r == QAccessible::Slider || r == QAccessible::Dial || r == QAccessible::SpinBox ||
                r == QAccessible::ProgressBar || r == QAccessible::ScrollBar) &&
               item() && hasProperty(item(), "value");
    }
    bool isTextField() const { return item() && isA(item(), "QQuickTextInput"); }

    void *interface_cast(QAccessible::InterfaceType type) override {
        switch (type) {
        case QAccessible::ActionInterface:
            return static_cast<QAccessibleActionInterface *>(this);
        case QAccessible::ValueInterface:
            return isRange() ? static_cast<QAccessibleValueInterface *>(this) : nullptr;
        case QAccessible::TextInterface:
            return isTextField() ? static_cast<QAccessibleTextInterface *>(this) : nullptr;
        case QAccessible::EditableTextInterface:
            return isTextField() && !item()->property("readOnly").toBool()
                       ? static_cast<QAccessibleEditableTextInterface *>(this)
                       : nullptr;
        default:
            return nullptr;
        }
    }

    QWindow *window() const override { return item() ? item()->window() : nullptr; }

    QAccessibleInterface *parent() const override {
        QQuickItem *i = item();
        if (!i)
            return nullptr;
        if (QQuickItem *p = accessibleParent(i))
            return QAccessible::queryAccessibleInterface(p);
        return QAccessible::queryAccessibleInterface(i->window());
    }
    QAccessibleInterface *child(int index) const override {
        const QList<QQuickItem *> list = accessibleChildren(item());
        return index >= 0 && index < list.size() ? QAccessible::queryAccessibleInterface(list.at(index)) : nullptr;
    }
    int childCount() const override { return static_cast<int>(accessibleChildren(item()).size()); }
    int indexOfChild(const QAccessibleInterface *child) const override {
        if (!child)
            return -1;
        auto *c = qobject_cast<QQuickItem *>(child->object());
        return c ? static_cast<int>(accessibleChildren(item()).indexOf(c)) : -1;
    }
    QAccessibleInterface *focusChild() const override {
        QQuickItem *i = item();
        QQuickWindow *w = i ? i->window() : nullptr;
        QQuickItem *focus = w ? nearestAccessible(w->activeFocusItem()) : nullptr;
        if (!focus)
            return nullptr;
        if (focus == i)
            return QAccessible::queryAccessibleInterface(focus);
        for (QQuickItem *c : accessibleChildren(i))
            if (c == focus || c->isAncestorOf(focus))
                return QAccessible::queryAccessibleInterface(c);
        return nullptr;
    }

    QRect rect() const override { return globalRect(item()); }
    QAccessible::Role role() const override { return item() ? roleOf(item()) : QAccessible::NoRole; }

    QString text(QAccessible::Text t) const override {
        QQuickItem *i = item();
        if (!i)
            return QString();
        QQuickAccessibleAttached *a = attached();
        switch (t) {
        case QAccessible::Name: {
            if (a && a->nameSet())
                return a->name();
            if (isTextField() || role() == QAccessible::EditableText)
                return i->property("placeholderText").toString();
            for (const char *p : {"text", "title"})
                if (hasProperty(i, p)) {
                    QString s = i->property(p).toString();
                    s.remove(QLatin1Char('&'));
                    if (!s.isEmpty())
                        return s;
                }
            return QString();
        }
        case QAccessible::Description:
            return a ? a->description() : QString();
        case QAccessible::Value:
            if (isTextField())
                return i->property("displayText").toString();
            if (role() == QAccessible::EditableText)
                return i->property("text").toString();
            if (hasProperty(i, "displayText"))
                return i->property("displayText").toString();
            if (isRange())
                return QString::number(i->property("value").toDouble());
            return QString();
        case QAccessible::Identifier:
            return a && !a->id().isEmpty() ? a->id() : i->objectName();
        default:
            return QString();
        }
    }
    void setText(QAccessible::Text t, const QString &text) override {
        if (t == QAccessible::Value && isTextField() && !item()->property("readOnly").toBool())
            item()->setProperty("text", text);
        else if (t == QAccessible::Name)
            if (QQuickAccessibleAttached *a = attached())
                a->setName(text);
    }

    QAccessible::State state() const override {
        QAccessible::State s;
        QQuickItem *i = item();
        if (!i) {
            s.invalid = true;
            return s;
        }
        if (QQuickAccessibleAttached *a = attached())
            s = a->state();
        s.invisible = !i->isVisible() || !i->window() || !i->window()->isVisible();
        s.disabled = !i->isEnabled();
        if (i->hasActiveFocus())
            s.focused = true;
        if (i->activeFocusOnTab() || hasProperty(i, "focusPolicy"))
            s.focusable = true;
        if (hasProperty(i, "checkable") && i->property("checkable").toBool())
            s.checkable = true;
        if (hasProperty(i, "checked") && i->property("checked").toBool())
            s.checked = true;
        const QAccessible::Role r = role();
        if (r == QAccessible::CheckBox || r == QAccessible::RadioButton)
            s.checkable = true;
        if (hasProperty(i, "checkState") && i->property("checkState").toInt() == Qt::PartiallyChecked) {
            s.checked = false;
            s.checkStateMixed = true;
        }
        if (hasProperty(i, "pressed") && i->property("pressed").toBool())
            s.pressed = true;
        if (isTextField()) {
            const bool readOnly = i->property("readOnly").toBool();
            s.readOnly = readOnly;
            s.editable = !readOnly;
            s.selectableText = true;
            s.focusable = true;
            s.passwordEdit = i->property("echoMode").toInt() != 0;
        } else if (r == QAccessible::EditableText && hasProperty(i, "readOnly")) {
            // TextEdit and TextArea: several lines.
            const bool readOnly = i->property("readOnly").toBool();
            s.readOnly = readOnly;
            s.editable = !readOnly;
            s.multiLine = true;
            s.focusable = true;
        }
        if (r == QAccessible::ComboBox) {
            s.hasPopup = true;
            s.editable = s.editable || (hasProperty(i, "editable") && i->property("editable").toBool());
        }
        if (r == QAccessible::PageTab || r == QAccessible::ListItem) {
            s.selectable = true;
            if (hasProperty(i, "checked") && i->property("checked").toBool()) {
                s.selected = true;
                s.checked = r != QAccessible::PageTab && s.checked;
            }
        }
        return s;
    }

    // QAccessibleActionInterface
    QStringList actionNames() const override {
        QStringList names;
        QQuickItem *i = item();
        if (!i || !i->isEnabled())
            return names;
        const QAccessible::Role r = role();
        QQuickAccessibleAttached *a = attached();
        auto add = [&names](const QString &name) {
            if (!names.contains(name))
                names.append(name);
        };
        if (r == QAccessible::Button || r == QAccessible::PageTab || r == QAccessible::MenuItem ||
            r == QAccessible::ListItem || r == QAccessible::ComboBox || (a && a->handles(pressAction())))
            add(pressAction());
        if (r == QAccessible::CheckBox || r == QAccessible::RadioButton || (a && a->handles(toggleAction())))
            add(toggleAction());
        if (isRange() && r != QAccessible::ProgressBar) {
            add(increaseAction());
            add(decreaseAction());
        } else if (a) {
            if (a->handles(increaseAction()))
                add(increaseAction());
            if (a->handles(decreaseAction()))
                add(decreaseAction());
        }
        if (a)
            for (const QString &n : {scrollUpAction(), scrollDownAction(), scrollLeftAction(), scrollRightAction(),
                                     previousPageAction(), nextPageAction()})
                if (a->handles(n))
                    add(n);
        if (i->activeFocusOnTab() || isTextField() || hasProperty(i, "focusPolicy"))
            add(setFocusAction());
        return names;
    }

    void doAction(const QString &actionName) override {
        QQuickItem *i = item();
        if (!i || !i->isEnabled())
            return;
        if (QQuickAccessibleAttached *a = attached(); a && a->doAction(actionName))
            return;
        if (actionName == setFocusAction()) {
            i->forceActiveFocus();
        } else if (actionName == pressAction()) {
            if (role() == QAccessible::ComboBox)
                QMetaObject::invokeMethod(i, "popup");
            else
                QMetaObject::invokeMethod(i, "click");
        } else if (actionName == toggleAction()) {
            if (!QMetaObject::invokeMethod(i, "toggle"))
                QMetaObject::invokeMethod(i, "click");
        } else if (actionName == increaseAction()) {
            if (!QMetaObject::invokeMethod(i, "increase"))
                step(1);
        } else if (actionName == decreaseAction()) {
            if (!QMetaObject::invokeMethod(i, "decrease"))
                step(-1);
        }
    }

    QStringList keyBindingsForAction(const QString &actionName) const override {
        (void)actionName;
        return {};
    }

    // QAccessibleValueInterface
    void step(int direction) {
        const double stepSize = minimumStepSize().toDouble();
        setCurrentValue(currentValue().toDouble() + direction * (stepSize > 0 ? stepSize : 1.0));
    }
    QVariant currentValue() const override { return item() ? item()->property("value") : QVariant(); }
    void setCurrentValue(const QVariant &value) override {
        QQuickItem *i = item();
        if (!i)
            return;
        const double v = std::clamp(value.toDouble(), std::min(minimumValue().toDouble(), maximumValue().toDouble()),
                                    std::max(minimumValue().toDouble(), maximumValue().toDouble()));
        i->setProperty("value", v);
    }
    QVariant maximumValue() const override {
        QQuickItem *i = item();
        return i ? (hasProperty(i, "to") ? i->property("to") : i->property("maximum")) : QVariant();
    }
    QVariant minimumValue() const override {
        QQuickItem *i = item();
        return i ? (hasProperty(i, "from") ? i->property("from") : i->property("minimum")) : QVariant();
    }
    QVariant minimumStepSize() const override {
        QQuickItem *i = item();
        return i && hasProperty(i, "stepSize") ? i->property("stepSize") : QVariant(0);
    }

    // QAccessibleTextInterface (text fields); a password field gives its echo characters.
    QString content() const { return item() ? item()->property("displayText").toString() : QString(); }
    void selection(int selectionIndex, int *startOffset, int *endOffset) const override {
        int start = 0;
        int end = 0;
        if (selectionIndex == 0 && item()) {
            start = item()->property("selectionStart").toInt();
            end = item()->property("selectionEnd").toInt();
        }
        if (startOffset)
            *startOffset = start;
        if (endOffset)
            *endOffset = end;
    }
    int selectionCount() const override {
        return item() && item()->property("selectionStart").toInt() != item()->property("selectionEnd").toInt() ? 1 : 0;
    }
    void addSelection(int startOffset, int endOffset) override { setSelection(0, startOffset, endOffset); }
    void removeSelection(int selectionIndex) override {
        if (selectionIndex == 0 && item())
            QMetaObject::invokeMethod(item(), "deselect");
    }
    void setSelection(int selectionIndex, int startOffset, int endOffset) override {
        if (selectionIndex == 0 && item())
            QMetaObject::invokeMethod(item(), "select", Q_ARG(int, startOffset), Q_ARG(int, endOffset));
    }
    int cursorPosition() const override { return item() ? item()->property("cursorPosition").toInt() : 0; }
    void setCursorPosition(int position) override {
        if (item())
            item()->setProperty("cursorPosition", std::clamp(position, 0, characterCount()));
    }
    QString text(int startOffset, int endOffset) const override {
        const QString all = content();
        const int start = std::clamp(startOffset, 0, static_cast<int>(all.size()));
        const int end = std::clamp(endOffset, start, static_cast<int>(all.size()));
        return all.mid(start, end - start);
    }
    int characterCount() const override { return static_cast<int>(content().size()); }
    QRect characterRect(int offset) const override {
        (void)offset;
        return rect();
    }
    int offsetAtPoint(const QPoint &point) const override {
        (void)point;
        return -1;
    }
    void scrollToSubstring(int startIndex, int endIndex) override { setSelection(0, startIndex, endIndex); }
    QString attributes(int offset, int *startOffset, int *endOffset) const override {
        if (startOffset)
            *startOffset = offset;
        if (endOffset)
            *endOffset = offset;
        return QString();
    }

    // QAccessibleEditableTextInterface
    void deleteText(int startOffset, int endOffset) override { replaceText(startOffset, endOffset, QString()); }
    void insertText(int offset, const QString &text) override { replaceText(offset, offset, text); }
    void replaceText(int startOffset, int endOffset, const QString &text) override {
        QQuickItem *i = item();
        if (!i || i->property("readOnly").toBool() || i->property("echoMode").toInt() != 0)
            return;
        QString all = i->property("text").toString();
        const int start = std::clamp(startOffset, 0, static_cast<int>(all.size()));
        const int end = std::clamp(endOffset, start, static_cast<int>(all.size()));
        all.replace(start, end - start, text);
        i->setProperty("text", all);
        i->setProperty("cursorPosition", start + static_cast<int>(text.size()));
    }
};

class AccessibleQuickWindow : public QAccessibleObject {
public:
    explicit AccessibleQuickWindow(QQuickWindow *window) : QAccessibleObject(window) {}

    QQuickWindow *quickWindow() const { return static_cast<QQuickWindow *>(object()); }

    QWindow *window() const override { return quickWindow(); }
    QAccessibleInterface *parent() const override {
        return QAccessible::queryAccessibleInterface(QCoreApplication::instance());
    }
    QList<QQuickItem *> children() const {
        QQuickWindow *w = quickWindow();
        return w ? accessibleChildren(w->contentItem()) : QList<QQuickItem *>();
    }
    QAccessibleInterface *child(int index) const override {
        const QList<QQuickItem *> list = children();
        return index >= 0 && index < list.size() ? QAccessible::queryAccessibleInterface(list.at(index)) : nullptr;
    }
    int childCount() const override { return static_cast<int>(children().size()); }
    int indexOfChild(const QAccessibleInterface *child) const override {
        if (!child)
            return -1;
        auto *c = qobject_cast<QQuickItem *>(child->object());
        return c ? static_cast<int>(children().indexOf(c)) : -1;
    }
    QAccessibleInterface *focusChild() const override {
        QQuickWindow *w = quickWindow();
        QQuickItem *focus = w ? nearestAccessible(w->activeFocusItem()) : nullptr;
        return focus ? QAccessible::queryAccessibleInterface(focus) : nullptr;
    }
    QString text(QAccessible::Text t) const override {
        QQuickWindow *w = quickWindow();
        if (w && t == QAccessible::Name)
            return w->title();
        return QString();
    }
    QRect rect() const override {
        QQuickWindow *w = quickWindow();
        return w ? QRect(w->mapToGlobal(QPoint(0, 0)), w->size()) : QRect();
    }
    QAccessible::Role role() const override { return QAccessible::Window; }
    QAccessible::State state() const override {
        QAccessible::State s;
        QQuickWindow *w = quickWindow();
        if (!w) {
            s.invalid = true;
            return s;
        }
        s.active = w->isActive();
        s.invisible = !w->isVisible();
        s.movable = true;
        s.sizeable = true;
        return s;
    }
};

QAccessibleInterface *quickFactory(const QString &key, QObject *object) {
    if (key == QLatin1String("QQuickWindow"))
        if (auto *window = qobject_cast<QQuickWindow *>(object))
            return new AccessibleQuickWindow(window);
    if (key == QLatin1String("QQuickItem"))
        if (auto *item = qobject_cast<QQuickItem *>(object))
            return new AccessibleQuickItem(item);
    return nullptr;
}

QObject *quickWindowRoot(QWindow *window) { return qobject_cast<QQuickWindow *>(window); }

void sendStateChanged(QObject *item, void (*mark)(QAccessible::State &)) {
    if (!item || !QAccessible::isActive())
        return;
    QAccessible::State changed;
    mark(changed);
    QAccessibleStateChangeEvent event(item, changed);
    QAccessible::updateAccessibility(&event);
}

} // namespace

namespace QtPrivate {

void registerQuickAccessibility() {
    static const bool done = [] {
        registerBuiltinAccessibleFactory(quickFactory);
        registerAccessibleWindowRoot(quickWindowRoot);
        return true;
    }();
    (void)done;
}

bool isAccessibleQuickItem(const QQuickItem *item) {
    if (!item)
        return false;
    if (QQuickAccessibleAttached *a = QQuickAccessibleAttached::attachedOf(item); a && a->ignored())
        return false;
    return roleOf(item) != QAccessible::NoRole;
}

void notifyQuickAccessibleFocus(QQuickWindow *window) {
    if (!window || !QAccessible::isActive())
        return;
    if (QQuickItem *focus = nearestAccessible(window->activeFocusItem()))
        QtPrivate::notifyAccessible(focus, QAccessible::Focus);
}

} // namespace QtPrivate

// Accessible: what an item is to assistive technologies, set in QML as Accessible.role, Accessible.name and the rest.
QQuickAccessibleAttached::QQuickAccessibleAttached(QObject *parent) : QObject(parent) {
    if (auto *item = qobject_cast<QQuickItem *>(parent))
        QQuickAccessibleNotifier::watch(item);
}

QQuickAccessibleAttached::~QQuickAccessibleAttached() = default;

QQuickAccessibleAttached *QQuickAccessibleAttached::qmlAttachedProperties(QObject *object) {
    return new QQuickAccessibleAttached(object);
}

QQuickAccessibleAttached *QQuickAccessibleAttached::attachedOf(const QObject *item) {
    return item ? qobject_cast<QQuickAccessibleAttached *>(
                      qmlAttachedPropertiesObject<QQuickAccessibleAttached>(item, false))
                : nullptr;
}

void QQuickAccessibleAttached::setRole(Role role) {
    m_roleSet = true;
    if (m_role == role)
        return;
    m_role = role;
    emit roleChanged();
    QtPrivate::notifyAccessible(parent(), QAccessible::ObjectReorder);
}

void QQuickAccessibleAttached::setName(const QString &name) {
    m_nameSet = true;
    if (m_name == name)
        return;
    m_name = name;
    emit nameChanged();
    QtPrivate::notifyAccessible(parent(), QAccessible::NameChanged);
}

void QQuickAccessibleAttached::setDescription(const QString &description) {
    if (m_description == description)
        return;
    m_description = description;
    emit descriptionChanged();
    QtPrivate::notifyAccessible(parent(), QAccessible::DescriptionChanged);
}

void QQuickAccessibleAttached::setId(const QString &id) {
    if (m_id == id)
        return;
    m_id = id;
    emit idChanged();
    QtPrivate::notifyAccessible(parent(), QAccessible::IdentifierChanged);
}

void QQuickAccessibleAttached::setIgnored(bool ignored) {
    if (m_ignored == ignored)
        return;
    m_ignored = ignored;
    emit ignoredChanged();
    QtPrivate::notifyAccessible(parent(), QAccessible::ObjectReorder);
}

void QQuickAccessibleAttached::stateChanged(void (*mark)(QAccessible::State &)) { sendStateChanged(parent(), mark); }

#define NT_ACCESSIBLE_STATE(setter, field, signal)                                                                     \
    void QQuickAccessibleAttached::setter(bool on) {                                                                   \
        if (bool(m_state.field) == on)                                                                                 \
            return;                                                                                                    \
        m_state.field = on;                                                                                            \
        emit signal(on);                                                                                               \
        stateChanged([](QAccessible::State &s) { s.field = true; });                                                   \
    }

NT_ACCESSIBLE_STATE(setCheckable, checkable, checkableChanged)
NT_ACCESSIBLE_STATE(setChecked, checked, checkedChanged)
NT_ACCESSIBLE_STATE(setEditable, editable, editableChanged)
NT_ACCESSIBLE_STATE(setFocusable, focusable, focusableChanged)
NT_ACCESSIBLE_STATE(setFocused, focused, focusedChanged)
NT_ACCESSIBLE_STATE(setMultiLine, multiLine, multiLineChanged)
NT_ACCESSIBLE_STATE(setReadOnly, readOnly, readOnlyChanged)
NT_ACCESSIBLE_STATE(setSelected, selected, selectedChanged)
NT_ACCESSIBLE_STATE(setSelectable, selectable, selectableChanged)
NT_ACCESSIBLE_STATE(setPressed, pressed, pressedChanged)
NT_ACCESSIBLE_STATE(setCheckStateMixed, checkStateMixed, checkStateMixedChanged)
NT_ACCESSIBLE_STATE(setDefaultButton, defaultButton, defaultButtonChanged)
NT_ACCESSIBLE_STATE(setPasswordEdit, passwordEdit, passwordEditChanged)
NT_ACCESSIBLE_STATE(setSelectableText, selectableText, selectableTextChanged)
NT_ACCESSIBLE_STATE(setSearchEdit, searchEdit, searchEditChanged)

#undef NT_ACCESSIBLE_STATE

namespace {

const char *signalOf(const QString &name) {
    static const struct {
        const QString &(*action)();
        const char *signal;
    } fixed[] = {{&QAccessibleActionInterface::pressAction, "pressAction()"},
                 {&QAccessibleActionInterface::toggleAction, "toggleAction()"},
                 {&QAccessibleActionInterface::increaseAction, "increaseAction()"},
                 {&QAccessibleActionInterface::decreaseAction, "decreaseAction()"}};
    for (const auto &entry : fixed)
        if (name == entry.action())
            return entry.signal;
    if (name == QAccessibleActionInterface::scrollUpAction())
        return "scrollUpAction()";
    if (name == QAccessibleActionInterface::scrollDownAction())
        return "scrollDownAction()";
    if (name == QAccessibleActionInterface::scrollLeftAction())
        return "scrollLeftAction()";
    if (name == QAccessibleActionInterface::scrollRightAction())
        return "scrollRightAction()";
    if (name == QAccessibleActionInterface::previousPageAction())
        return "previousPageAction()";
    if (name == QAccessibleActionInterface::nextPageAction())
        return "nextPageAction()";
    return nullptr;
}

} // namespace

bool QQuickAccessibleAttached::handles(const QString &name) const {
    const char *signal = signalOf(name);
    if (!signal)
        return false;
    const int index = metaObject()->indexOfSignal(signal);
    return index >= 0 && isSignalConnected(metaObject()->method(index));
}

bool QQuickAccessibleAttached::doAction(const QString &name) {
    if (!handles(name))
        return false;
    const int index = metaObject()->indexOfSignal(signalOf(name));
    return metaObject()->method(index).invoke(this);
}

void QQuickAccessibleAttached::announce(const QString &message, int politeness) {
    if (!QAccessible::isActive())
        return;
    QAccessibleAnnouncementEvent event(parent(), message);
    event.setPoliteness(politeness == Assertive ? QAccessible::AnnouncementPoliteness::Assertive
                                                : QAccessible::AnnouncementPoliteness::Polite);
    QAccessible::updateAccessibility(&event);
}

QQuickAccessibleNotifier *QQuickAccessibleNotifier::instance() {
    static QQuickAccessibleNotifier *notifier = new QQuickAccessibleNotifier; // NOLINT: lives as long as the program
    return notifier;
}

void QQuickAccessibleNotifier::watch(QQuickItem *item) {
    if (!item || item->property("_q_ntAccessibleHooked").toBool())
        return;
    item->setProperty("_q_ntAccessibleHooked", true);
    QQuickAccessibleNotifier *self = instance();
    const QMetaObject *mo = item->metaObject();
    static const struct {
        const char *property;
        const char *slot;
    } watched[] = {{"checked", "checkedChanged()"},  {"checkState", "checkedChanged()"}, {"value", "valueChanged()"},
                   {"displayText", "textChanged()"}, {"text", "nameChanged()"},          {"title", "nameChanged()"}};
    for (const auto &w : watched) {
        const int index = mo->indexOfProperty(w.property);
        if (index < 0)
            continue;
        const QMetaProperty property = mo->property(index);
        if (!property.hasNotifySignal())
            continue;
        const int slot = self->metaObject()->indexOfSlot(w.slot);
        QObject::connect(item, property.notifySignal(), self, self->metaObject()->method(slot));
    }
}

void QQuickAccessibleNotifier::checkedChanged() {
    sendStateChanged(sender(), [](QAccessible::State &s) { s.checked = true; });
}

void QQuickAccessibleNotifier::valueChanged() {
    QObject *item = sender();
    if (!item || !QAccessible::isActive())
        return;
    QAccessibleValueChangeEvent event(item, item->property("value"));
    QAccessible::updateAccessibility(&event);
}

void QQuickAccessibleNotifier::textChanged() {
    QObject *item = sender();
    if (!item || !QAccessible::isActive())
        return;
    // The text of a field: the change since what the last event said, from the property kept on the item.
    const QString now = item->property("displayText").toString();
    const QString before = item->property("_q_ntAccessibleText").toString();
    item->setProperty("_q_ntAccessibleText", now);
    if (before == now)
        return;
    QAccessibleTextUpdateEvent event(item, 0, before, now);
    QAccessible::updateAccessibility(&event);
}

void QQuickAccessibleNotifier::nameChanged() {
    QObject *item = sender();
    if (!item || isA(item, "QQuickTextInput"))
        return;
    QQuickAccessibleAttached *a = QQuickAccessibleAttached::attachedOf(item);
    if (!a || !a->nameSet())
        QtPrivate::notifyAccessible(item, QAccessible::NameChanged);
}

#include "moc_qquickaccessible_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
