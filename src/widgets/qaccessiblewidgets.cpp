// MIT License - see LICENSE
//
// The interfaces of the standard widgets for assistive technologies: buttons, labels, text fields, range widgets,
// combo boxes, tab bars, menus and item views, and the events that tell assistive technologies when they change.
#include "qaccessiblewidgets_p.h"

#include "gui/qaccessible_p.h"
#include "qwidgetwindow_p.h"

#include <QtCore/qabstractitemmodel.h>
#include <QtCore/qcoreapplication.h>
#include <QtCore/qitemselectionmodel.h>
#include <QtCore/qpointer.h>
#include <QtGui/qaction.h>
#include <QtGui/qkeysequence.h>
#include <QtGui/qtextdocument.h>
#include <QtWidgets/qabstractbutton.h>
#include <QtWidgets/qabstractitemview.h>
#include <QtWidgets/qabstractslider.h>
#include <QtWidgets/qabstractspinbox.h>
#include <QtWidgets/qaccessiblewidget.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qcheckbox.h>
#include <QtWidgets/qcombobox.h>
#include <QtWidgets/qdialog.h>
#include <QtWidgets/qgroupbox.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qlcdnumber.h>
#include <QtWidgets/qlineedit.h>
#include <QtWidgets/qlistview.h>
#include <QtWidgets/qlistwidget.h>
#include <QtWidgets/qtablewidget.h>
#include <QtWidgets/qmenu.h>
#include <QtWidgets/qmenubar.h>
#include <QtWidgets/qplaintextedit.h>
#include <QtWidgets/qprogressbar.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qradiobutton.h>
#include <QtWidgets/qspinbox.h>
#include <QtWidgets/qtabbar.h>
#include <QtWidgets/qtableview.h>
#include <QtWidgets/qtextcursor.h>
#include <QtWidgets/qtoolbutton.h>
#include <QtWidgets/qtreeview.h>

#include <algorithm>
#include <memory>
#include <vector>

namespace QtPrivate {

QList<QWidget *> accessibleChildWidgets(const QWidget *widget) {
    QList<QWidget *> list;
    if (!widget)
        return list;
    for (QObject *c : widget->children()) {
        auto *w = qobject_cast<QWidget *>(c);
        if (w && !w->isWindow())
            list.append(w);
    }
    return list;
}

QString accessibleBuddyText(const QWidget *widget) {
    if (!widget)
        return QString();
    for (QLabel *label : widget->window()->findChildren<QLabel *>(QString()))
        if (label->buddy() == widget)
            return label->text();
    return QString();
}

QString accessibleStripAmp(const QString &text) {
    QString out;
    out.reserve(text.size());
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (text.at(i) == QLatin1Char('&')) {
            if (i + 1 < text.size() && text.at(i + 1) == QLatin1Char('&')) {
                out.append(QLatin1Char('&'));
                ++i;
            }
            continue;
        }
        out.append(text.at(i));
    }
    return out;
}

QString accessibleMnemonic(const QString &text) {
    for (qsizetype i = 0; i + 1 < text.size(); ++i) {
        if (text.at(i) != QLatin1Char('&'))
            continue;
        const QChar next = text.at(i + 1);
        if (next == QLatin1Char('&')) {
            ++i;
            continue;
        }
        if (!next.isSpace())
            return QStringLiteral("Alt+") + next.toUpper();
    }
    return QString();
}

void notifyAccessibleTextChange(QObject *object, const QString &oldText, const QString &newText) {
    if (!object || !QAccessible::isActive() || oldText == newText)
        return;
    const qsizetype limit = std::min(oldText.size(), newText.size());
    qsizetype prefix = 0;
    while (prefix < limit && oldText.at(prefix) == newText.at(prefix))
        ++prefix;
    qsizetype suffix = 0;
    while (suffix < limit - prefix &&
           oldText.at(oldText.size() - 1 - suffix) == newText.at(newText.size() - 1 - suffix))
        ++suffix;
    const QString removed = oldText.mid(prefix, oldText.size() - prefix - suffix);
    const QString inserted = newText.mid(prefix, newText.size() - prefix - suffix);
    const int position = static_cast<int>(prefix);
    if (!removed.isEmpty() && !inserted.isEmpty()) {
        QAccessibleTextUpdateEvent event(object, position, removed, inserted);
        QAccessible::updateAccessibility(&event);
    } else if (!inserted.isEmpty()) {
        QAccessibleTextInsertEvent event(object, position, inserted);
        QAccessible::updateAccessibility(&event);
    } else {
        QAccessibleTextRemoveEvent event(object, position, removed);
        QAccessible::updateAccessibility(&event);
    }
}

void notifyAccessibleFocus(QWidget *widget) {
    if (!widget || !QAccessible::isActive())
        return;
    QAccessibleInterface *iface = QAccessible::queryAccessibleInterface(widget);
    if (!iface)
        return;
    // A view or a menu has the focus on one of its items, which are interfaces without objects of their own.
    if (QAccessibleInterface *focus = iface->focusChild(); focus && focus != iface && !focus->object()) {
        QAccessibleEvent event(focus, QAccessible::Focus);
        QAccessible::updateAccessibility(&event);
        return;
    }
    QAccessibleEvent event(widget, QAccessible::Focus);
    QAccessible::updateAccessibility(&event);
}

} // namespace QtPrivate

namespace {

using QtPrivate::accessibleMnemonic;
using QtPrivate::accessibleStripAmp;

// Connects the signals of a widget once, whichever interface of it is made first or again.
bool firstHook(QObject *object) {
    static const char *const key = "_q_ntAccessibleHooked";
    if (object->property(key).toBool())
        return false;
    object->setProperty(key, true);
    return true;
}

void sendValueChanged(QObject *object, const QVariant &value) {
    if (!QAccessible::isActive())
        return;
    QAccessibleValueChangeEvent event(object, value);
    QAccessible::updateAccessibility(&event);
}

void sendStateChanged(QObject *object, void (*mark)(QAccessible::State &)) {
    if (!QAccessible::isActive())
        return;
    QAccessible::State changed;
    mark(changed);
    QAccessibleStateChangeEvent event(object, changed);
    QAccessible::updateAccessibility(&event);
}

QString plainText(const QString &text, Qt::TextFormat format) {
    if (format == Qt::PlainText || (format != Qt::RichText && !Qt::mightBeRichText(text)))
        return text;
    QString out;
    bool inTag = false;
    for (QChar c : text) {
        if (c == QLatin1Char('<'))
            inTag = true;
        else if (c == QLatin1Char('>'))
            inTag = false;
        else if (!inTag)
            out.append(c);
    }
    out.replace(QStringLiteral("&nbsp;"), QStringLiteral(" "));
    out.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
    out.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
    out.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
    out.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    return out.simplified();
}

// An interface with the role chosen by the factory, for widgets that need nothing more.
class AccessibleWindow : public QAccessibleWidget {
public:
    AccessibleWindow(QWidget *w, QAccessible::Role role) : QAccessibleWidget(w, role) {}
};

class AccessibleButton : public QAccessibleWidget {
public:
    explicit AccessibleButton(QAbstractButton *button) : QAccessibleWidget(button, roleOf(button)) {
        if (firstHook(button))
            QObject::connect(button, &QAbstractButton::toggled, button, [button](bool) {
                sendStateChanged(button, [](QAccessible::State &s) { s.checked = true; });
            });
    }

    static QAccessible::Role roleOf(QAbstractButton *button) {
        if (qobject_cast<QCheckBox *>(button))
            return QAccessible::CheckBox;
        if (qobject_cast<QRadioButton *>(button))
            return QAccessible::RadioButton;
        if (auto *tool = qobject_cast<QToolButton *>(button)) {
            if (tool->menu())
                return tool->popupMode() == QToolButton::MenuButtonPopup ? QAccessible::ButtonDropDown
                                                                         : QAccessible::ButtonMenu;
            return QAccessible::Button;
        }
        if (auto *push = qobject_cast<QPushButton *>(button); push && push->menu())
            return QAccessible::ButtonMenu;
        return QAccessible::Button;
    }

    QAbstractButton *button() const { return static_cast<QAbstractButton *>(widget()); }

    QString text(QAccessible::Text t) const override {
        QAbstractButton *b = button();
        if (!b)
            return QString();
        if (t == QAccessible::Name) {
            QString name = b->accessibleName();
            if (name.isEmpty())
                name = accessibleStripAmp(b->text());
            if (name.isEmpty())
                name = b->toolTip();
            return name;
        }
        if (t == QAccessible::Accelerator) {
            const QString mnemonic = accessibleMnemonic(b->text());
            return mnemonic.isEmpty() ? b->shortcut().toString() : mnemonic;
        }
        return QAccessibleWidget::text(t);
    }

    QAccessible::State state() const override {
        QAccessible::State s = QAccessibleWidget::state();
        QAbstractButton *b = button();
        if (!b)
            return s;
        s.pressed = b->isDown();
        if (b->isCheckable()) {
            s.checkable = true;
            s.checked = b->isChecked();
            if (auto *check = qobject_cast<QCheckBox *>(b); check && check->checkState() == Qt::PartiallyChecked) {
                s.checked = false;
                s.checkStateMixed = true;
            }
        }
        if (auto *push = qobject_cast<QPushButton *>(b)) {
            s.defaultButton = push->isDefault();
            s.hasPopup = push->menu() != nullptr;
        } else if (auto *tool = qobject_cast<QToolButton *>(b)) {
            s.hasPopup = tool->menu() != nullptr;
        }
        return s;
    }

    QStringList actionNames() const override {
        QStringList names;
        QAbstractButton *b = button();
        if (b && b->isEnabled()) {
            if (b->isCheckable() && role() != QAccessible::Button)
                names << QAccessibleActionInterface::toggleAction();
            else
                names << QAccessibleActionInterface::pressAction();
            if (state().hasPopup)
                names << QAccessibleActionInterface::showMenuAction();
        }
        return names + QAccessibleWidget::actionNames();
    }

    void doAction(const QString &actionName) override {
        QAbstractButton *b = button();
        if (!b || !b->isEnabled())
            return;
        if (actionName == QAccessibleActionInterface::pressAction() ||
            actionName == QAccessibleActionInterface::toggleAction()) {
            b->click();
        } else if (actionName == QAccessibleActionInterface::showMenuAction()) {
            if (auto *push = qobject_cast<QPushButton *>(b))
                push->showMenu();
            else if (auto *tool = qobject_cast<QToolButton *>(b))
                tool->showMenu();
        } else {
            QAccessibleWidget::doAction(actionName);
        }
    }

    QStringList keyBindingsForAction(const QString &actionName) const override {
        if (actionName == QAccessibleActionInterface::pressAction() ||
            actionName == QAccessibleActionInterface::toggleAction()) {
            const QString key = text(QAccessible::Accelerator);
            if (!key.isEmpty())
                return {key};
        }
        return {};
    }
};

class AccessibleLabel : public QAccessibleWidget {
public:
    explicit AccessibleLabel(QLabel *label)
        : QAccessibleWidget(label, label->text().isEmpty() && !label->pixmap().isNull() ? QAccessible::Graphic
                                                                                        : QAccessible::StaticText) {}

    QLabel *label() const { return static_cast<QLabel *>(widget()); }

    QString text(QAccessible::Text t) const override {
        QLabel *l = label();
        if (!l)
            return QString();
        if (t == QAccessible::Name) {
            const QString name = l->accessibleName();
            return name.isEmpty() ? accessibleStripAmp(plainText(l->text(), l->textFormat())) : name;
        }
        if (t == QAccessible::Value)
            return plainText(l->text(), l->textFormat());
        if (t == QAccessible::Accelerator)
            return l->buddy() ? accessibleMnemonic(l->text()) : QString();
        return QAccessibleWidget::text(t);
    }

    QAccessible::State state() const override {
        QAccessible::State s = QAccessibleWidget::state();
        s.focusable = false;
        s.readOnly = true;
        return s;
    }

    QList<std::pair<QAccessibleInterface *, QAccessible::Relation>>
    relations(QAccessible::Relation match) const override {
        QList<std::pair<QAccessibleInterface *, QAccessible::Relation>> list = QAccessibleWidget::relations(match);
        QLabel *l = label();
        if (l && l->buddy() && (match & QAccessible::Labelled))
            if (QAccessibleInterface *buddy = QAccessible::queryAccessibleInterface(l->buddy()))
                list.append({buddy, QAccessible::Labelled});
        return list;
    }
};

class AccessibleLcd : public QAccessibleWidget {
public:
    explicit AccessibleLcd(QLCDNumber *lcd) : QAccessibleWidget(lcd, QAccessible::StaticText) {}
    QString text(QAccessible::Text t) const override {
        auto *lcd = static_cast<QLCDNumber *>(widget());
        if (lcd && (t == QAccessible::Name || t == QAccessible::Value) && lcd->accessibleName().isEmpty())
            return QString::number(lcd->value());
        return QAccessibleWidget::text(t);
    }
};

// What text fields share: the text, the cursor and the selection, through the functions a subclass gives.
class AccessibleTextBase : public QAccessibleWidget,
                           public QAccessibleTextInterface,
                           public QAccessibleEditableTextInterface {
public:
    using QAccessibleWidget::QAccessibleWidget;

    virtual QString content() const = 0;
    virtual void setContent(const QString &text, int cursor) = 0;
    virtual int cursor() const = 0;
    virtual int anchor() const = 0;
    virtual void select(int anchor, int position) = 0;
    virtual bool readOnly() const = 0;

    void *interface_cast(QAccessible::InterfaceType type) override {
        if (type == QAccessible::TextInterface)
            return static_cast<QAccessibleTextInterface *>(this);
        if (type == QAccessible::EditableTextInterface && !readOnly())
            return static_cast<QAccessibleEditableTextInterface *>(this);
        return QAccessibleWidget::interface_cast(type);
    }

    QString text(QAccessible::Text t) const override {
        if (t == QAccessible::Value)
            return content();
        return QAccessibleWidget::text(t);
    }

    void setText(QAccessible::Text t, const QString &text) override {
        if (t == QAccessible::Value && !readOnly())
            setContent(text, static_cast<int>(text.size()));
    }

    QAccessible::State state() const override {
        QAccessible::State s = QAccessibleWidget::state();
        s.readOnly = readOnly();
        s.editable = !readOnly();
        s.selectableText = true;
        return s;
    }

    // QAccessibleTextInterface
    void selection(int selectionIndex, int *startOffset, int *endOffset) const override {
        int start = 0;
        int end = 0;
        if (selectionIndex == 0 && cursor() != anchor()) {
            start = std::min(cursor(), anchor());
            end = std::max(cursor(), anchor());
        }
        if (startOffset)
            *startOffset = start;
        if (endOffset)
            *endOffset = end;
    }
    int selectionCount() const override { return cursor() != anchor() ? 1 : 0; }
    void addSelection(int startOffset, int endOffset) override { setSelection(0, startOffset, endOffset); }
    void removeSelection(int selectionIndex) override {
        if (selectionIndex == 0)
            select(cursor(), cursor());
    }
    void setSelection(int selectionIndex, int startOffset, int endOffset) override {
        if (selectionIndex != 0)
            return;
        const int n = characterCount();
        select(std::clamp(startOffset, 0, n), std::clamp(endOffset, 0, n));
    }
    int cursorPosition() const override { return cursor(); }
    void setCursorPosition(int position) override {
        const int p = std::clamp(position, 0, characterCount());
        select(p, p);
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
        if (readOnly())
            return;
        QString all = content();
        const int start = std::clamp(startOffset, 0, static_cast<int>(all.size()));
        const int end = std::clamp(endOffset, start, static_cast<int>(all.size()));
        all.replace(start, end - start, text);
        setContent(all, start + static_cast<int>(text.size()));
    }
};

class AccessibleLineEdit : public AccessibleTextBase {
public:
    explicit AccessibleLineEdit(QLineEdit *edit) : AccessibleTextBase(edit, QAccessible::EditableText) {
        if (!firstHook(edit))
            return;
        auto last = std::make_shared<QString>(edit->displayText());
        QObject::connect(edit, &QLineEdit::textChanged, edit, [edit, last](const QString &) {
            const QString now = edit->displayText();
            QtPrivate::notifyAccessibleTextChange(edit, *last, now);
            *last = now;
        });
        QObject::connect(edit, &QLineEdit::cursorPositionChanged, edit, [edit](int, int position) {
            if (!QAccessible::isActive())
                return;
            QAccessibleTextCursorEvent event(edit, position);
            QAccessible::updateAccessibility(&event);
        });
        QObject::connect(edit, &QLineEdit::selectionChanged, edit, [edit] {
            if (!QAccessible::isActive())
                return;
            const int start = edit->hasSelectedText() ? edit->selectionStart() : -1;
            const int end = edit->hasSelectedText() ? edit->selectionStart() + edit->selectionLength() : -1;
            QAccessibleTextSelectionEvent event(edit, start, end);
            QAccessible::updateAccessibility(&event);
        });
    }

    QLineEdit *edit() const { return static_cast<QLineEdit *>(widget()); }

    // A password field gives its echo characters, never the password.
    QString content() const override { return edit() ? edit()->displayText() : QString(); }
    void setContent(const QString &text, int cursor) override {
        if (QLineEdit *e = edit(); e && e->echoMode() == QLineEdit::Normal) {
            e->setText(text);
            e->setCursorPosition(cursor);
        }
    }
    int cursor() const override { return edit() ? edit()->cursorPosition() : 0; }
    int anchor() const override {
        QLineEdit *e = edit();
        if (!e || !e->hasSelectedText())
            return cursor();
        const int start = e->selectionStart();
        const int end = start + e->selectionLength();
        return e->cursorPosition() == start ? end : start;
    }
    void select(int anchor, int position) override {
        QLineEdit *e = edit();
        if (!e)
            return;
        if (anchor == position)
            e->setCursorPosition(position);
        else
            e->setSelection(anchor, position - anchor);
    }
    bool readOnly() const override { return !edit() || edit()->isReadOnly(); }

    QAccessible::State state() const override {
        QAccessible::State s = AccessibleTextBase::state();
        if (QLineEdit *e = edit())
            s.passwordEdit = e->echoMode() != QLineEdit::Normal;
        return s;
    }

    QRect characterRect(int offset) const override {
        QLineEdit *e = edit();
        if (!e)
            return QRect();
        // Approximate: the text starts after the frame's margin and is not scrolled.
        const QFontMetrics metrics(e->font());
        const QString shown = e->displayText();
        const int x = 4 + metrics.horizontalAdvance(shown.left(offset));
        const int width = offset < shown.size() ? metrics.horizontalAdvance(shown.at(offset)) : 1;
        const int y = std::max(0, (e->height() - metrics.height()) / 2);
        return QRect(e->mapToGlobal(QPoint(x, y)), QSize(width, metrics.height()));
    }

    int offsetAtPoint(const QPoint &point) const override {
        QLineEdit *e = edit();
        return e ? e->cursorPositionAt(e->mapFromGlobal(point)) : -1;
    }
};

class AccessibleTextEdit : public AccessibleTextBase {
public:
    explicit AccessibleTextEdit(QPlainTextEdit *edit) : AccessibleTextBase(edit, QAccessible::EditableText) {
        if (!firstHook(edit))
            return;
        auto last = std::make_shared<QString>(edit->toPlainText());
        QObject::connect(edit, &QPlainTextEdit::textChanged, edit, [edit, last] {
            const QString now = edit->toPlainText();
            QtPrivate::notifyAccessibleTextChange(edit, *last, now);
            *last = now;
        });
        QObject::connect(edit, &QPlainTextEdit::cursorPositionChanged, edit, [edit] {
            if (!QAccessible::isActive())
                return;
            QAccessibleTextCursorEvent event(edit, edit->textCursor().position());
            QAccessible::updateAccessibility(&event);
        });
        QObject::connect(edit, &QPlainTextEdit::selectionChanged, edit, [edit] {
            if (!QAccessible::isActive())
                return;
            const QTextCursor c = edit->textCursor();
            const bool has = c.selectionStart() != c.selectionEnd();
            QAccessibleTextSelectionEvent event(edit, has ? c.selectionStart() : -1, has ? c.selectionEnd() : -1);
            QAccessible::updateAccessibility(&event);
        });
    }

    QPlainTextEdit *edit() const { return static_cast<QPlainTextEdit *>(widget()); }

    QString content() const override { return edit() ? edit()->toPlainText() : QString(); }
    void setContent(const QString &text, int cursor) override {
        QPlainTextEdit *e = edit();
        if (!e)
            return;
        e->setPlainText(text);
        select(cursor, cursor);
    }
    int cursor() const override { return edit() ? edit()->textCursor().position() : 0; }
    int anchor() const override { return edit() ? edit()->textCursor().anchor() : 0; }
    void select(int anchor, int position) override {
        QPlainTextEdit *e = edit();
        if (!e)
            return;
        QTextCursor c = e->textCursor();
        c.setPosition(anchor);
        c.setPosition(position, QTextCursor::KeepAnchor);
        e->setTextCursor(c);
    }
    bool readOnly() const override { return !edit() || edit()->isReadOnly(); }

    QAccessible::State state() const override {
        QAccessible::State s = AccessibleTextBase::state();
        s.multiLine = true;
        return s;
    }

    QRect characterRect(int offset) const override {
        QPlainTextEdit *e = edit();
        if (!e)
            return QRect();
        QTextCursor c = e->textCursor();
        c.setPosition(std::clamp(offset, 0, characterCount()));
        const QRect r = e->cursorRect(c);
        QWidget *viewport = e->viewport();
        return QRect((viewport ? viewport : e)->mapToGlobal(r.topLeft()), QSize(std::max(1, r.width()), r.height()));
    }

    int offsetAtPoint(const QPoint &point) const override {
        QPlainTextEdit *e = edit();
        if (!e)
            return -1;
        QWidget *viewport = e->viewport();
        return e->cursorForPosition((viewport ? viewport : e)->mapFromGlobal(point)).position();
    }
};

class AccessibleSlider : public QAccessibleWidget, public QAccessibleValueInterface {
public:
    explicit AccessibleSlider(QAbstractSlider *slider) : QAccessibleWidget(slider, roleOf(slider)) {
        if (firstHook(slider))
            QObject::connect(slider, &QAbstractSlider::valueChanged, slider,
                             [slider](int value) { sendValueChanged(slider, value); });
    }

    static QAccessible::Role roleOf(QAbstractSlider *slider) {
        const QByteArray name = slider->metaObject()->className();
        for (const QMetaObject *mo = slider->metaObject(); mo; mo = mo->superClass()) {
            const QByteArray cn = mo->className();
            if (cn == "QScrollBar")
                return QAccessible::ScrollBar;
            if (cn == "QDial")
                return QAccessible::Dial;
        }
        return QAccessible::Slider;
    }

    QAbstractSlider *slider() const { return static_cast<QAbstractSlider *>(widget()); }

    void *interface_cast(QAccessible::InterfaceType type) override {
        if (type == QAccessible::ValueInterface)
            return static_cast<QAccessibleValueInterface *>(this);
        return QAccessibleWidget::interface_cast(type);
    }

    QString text(QAccessible::Text t) const override {
        if (t == QAccessible::Value && slider())
            return QString::number(slider()->value());
        return QAccessibleWidget::text(t);
    }

    QStringList actionNames() const override {
        QStringList names;
        if (slider() && slider()->isEnabled())
            names << QAccessibleActionInterface::increaseAction() << QAccessibleActionInterface::decreaseAction();
        return names + QAccessibleWidget::actionNames();
    }

    void doAction(const QString &actionName) override {
        QAbstractSlider *s = slider();
        if (!s || !s->isEnabled())
            return;
        if (actionName == QAccessibleActionInterface::increaseAction())
            s->setValue(s->value() + s->singleStep());
        else if (actionName == QAccessibleActionInterface::decreaseAction())
            s->setValue(s->value() - s->singleStep());
        else
            QAccessibleWidget::doAction(actionName);
    }

    QVariant currentValue() const override { return slider() ? slider()->value() : 0; }
    void setCurrentValue(const QVariant &value) override {
        if (slider())
            slider()->setValue(value.toInt());
    }
    QVariant maximumValue() const override { return slider() ? slider()->maximum() : 0; }
    QVariant minimumValue() const override { return slider() ? slider()->minimum() : 0; }
    QVariant minimumStepSize() const override { return slider() ? slider()->singleStep() : 0; }
};

class AccessibleSpinBox : public QAccessibleWidget, public QAccessibleValueInterface {
public:
    explicit AccessibleSpinBox(QAbstractSpinBox *box) : QAccessibleWidget(box, QAccessible::SpinBox) {
        if (!firstHook(box))
            return;
        if (auto *spin = qobject_cast<QSpinBox *>(box))
            QObject::connect(spin, &QSpinBox::valueChanged, spin, [spin](int value) { sendValueChanged(spin, value); });
        else if (auto *dspin = qobject_cast<QDoubleSpinBox *>(box))
            QObject::connect(dspin, &QDoubleSpinBox::valueChanged, dspin,
                             [dspin](double value) { sendValueChanged(dspin, value); });
    }

    QAbstractSpinBox *box() const { return static_cast<QAbstractSpinBox *>(widget()); }
    bool numeric() const { return qobject_cast<QSpinBox *>(box()) || qobject_cast<QDoubleSpinBox *>(box()); }

    void *interface_cast(QAccessible::InterfaceType type) override {
        if (type == QAccessible::ValueInterface && numeric())
            return static_cast<QAccessibleValueInterface *>(this);
        return QAccessibleWidget::interface_cast(type);
    }

    QString text(QAccessible::Text t) const override {
        if (t == QAccessible::Value && box())
            return box()->text();
        return QAccessibleWidget::text(t);
    }

    QStringList actionNames() const override {
        QStringList names;
        if (box() && box()->isEnabled())
            names << QAccessibleActionInterface::increaseAction() << QAccessibleActionInterface::decreaseAction();
        return names + QAccessibleWidget::actionNames();
    }

    void doAction(const QString &actionName) override {
        QAbstractSpinBox *b = box();
        if (!b || !b->isEnabled())
            return;
        if (actionName == QAccessibleActionInterface::increaseAction())
            b->stepUp();
        else if (actionName == QAccessibleActionInterface::decreaseAction())
            b->stepDown();
        else
            QAccessibleWidget::doAction(actionName);
    }

    QVariant currentValue() const override { return box() ? box()->property("value") : QVariant(); }
    void setCurrentValue(const QVariant &value) override {
        if (box())
            box()->setProperty("value", value);
    }
    QVariant maximumValue() const override { return box() ? box()->property("maximum") : QVariant(); }
    QVariant minimumValue() const override { return box() ? box()->property("minimum") : QVariant(); }
    QVariant minimumStepSize() const override { return box() ? box()->property("singleStep") : QVariant(); }
};

class AccessibleProgressBar : public QAccessibleWidget, public QAccessibleValueInterface {
public:
    explicit AccessibleProgressBar(QProgressBar *bar) : QAccessibleWidget(bar, QAccessible::ProgressBar) {
        if (firstHook(bar))
            QObject::connect(bar, &QProgressBar::valueChanged, bar, [bar](int value) { sendValueChanged(bar, value); });
    }

    QProgressBar *bar() const { return static_cast<QProgressBar *>(widget()); }

    void *interface_cast(QAccessible::InterfaceType type) override {
        if (type == QAccessible::ValueInterface)
            return static_cast<QAccessibleValueInterface *>(this);
        return QAccessibleWidget::interface_cast(type);
    }

    QString text(QAccessible::Text t) const override {
        if (t == QAccessible::Value && bar())
            return bar()->text();
        return QAccessibleWidget::text(t);
    }

    QAccessible::State state() const override {
        QAccessible::State s = QAccessibleWidget::state();
        s.readOnly = true;
        return s;
    }

    QVariant currentValue() const override { return bar() ? bar()->value() : 0; }
    void setCurrentValue(const QVariant &value) override { (void)value; }
    QVariant maximumValue() const override { return bar() ? bar()->maximum() : 0; }
    QVariant minimumValue() const override { return bar() ? bar()->minimum() : 0; }
    QVariant minimumStepSize() const override { return 0; }
};

class AccessibleComboBox : public QAccessibleWidget {
public:
    explicit AccessibleComboBox(QComboBox *box) : QAccessibleWidget(box, QAccessible::ComboBox) {
        if (firstHook(box))
            QObject::connect(box, &QComboBox::currentIndexChanged, box,
                             [box](int) { sendValueChanged(box, box->currentText()); });
    }

    QComboBox *box() const { return static_cast<QComboBox *>(widget()); }

    QString text(QAccessible::Text t) const override {
        QComboBox *b = box();
        if (!b)
            return QString();
        if (t == QAccessible::Value)
            return b->currentText();
        if (t == QAccessible::Name && b->accessibleName().isEmpty()) {
            const QString buddy = accessibleStripAmp(QtPrivate::accessibleBuddyText(b));
            return buddy.isEmpty() ? b->currentText() : buddy;
        }
        return QAccessibleWidget::text(t);
    }

    QAccessible::State state() const override {
        QAccessible::State s = QAccessibleWidget::state();
        QComboBox *b = box();
        if (!b)
            return s;
        s.hasPopup = true;
        s.expandable = true;
        const bool open = b->view() && b->view()->window()->isVisible() && b->view()->window() != b->window();
        s.expanded = open;
        s.collapsed = !open;
        s.editable = b->isEditable();
        return s;
    }

    QStringList actionNames() const override {
        QStringList names;
        if (box() && box()->isEnabled())
            names << QAccessibleActionInterface::showMenuAction() << QAccessibleActionInterface::pressAction();
        return names + QAccessibleWidget::actionNames();
    }

    void doAction(const QString &actionName) override {
        QComboBox *b = box();
        if (!b || !b->isEnabled())
            return;
        if (actionName == QAccessibleActionInterface::showMenuAction() ||
            actionName == QAccessibleActionInterface::pressAction())
            b->showPopup();
        else
            QAccessibleWidget::doAction(actionName);
    }
};

class AccessibleGroupBox : public QAccessibleWidget {
public:
    explicit AccessibleGroupBox(QGroupBox *box) : QAccessibleWidget(box, QAccessible::Grouping) {
        if (firstHook(box))
            QObject::connect(box, &QGroupBox::toggled, box,
                             [box](bool) { sendStateChanged(box, [](QAccessible::State &s) { s.checked = true; }); });
    }

    QGroupBox *box() const { return static_cast<QGroupBox *>(widget()); }

    QString text(QAccessible::Text t) const override {
        QGroupBox *b = box();
        if (b && t == QAccessible::Name && b->accessibleName().isEmpty())
            return accessibleStripAmp(b->title());
        if (b && t == QAccessible::Accelerator)
            return accessibleMnemonic(b->title());
        return QAccessibleWidget::text(t);
    }

    QAccessible::State state() const override {
        QAccessible::State s = QAccessibleWidget::state();
        if (QGroupBox *b = box(); b && b->isCheckable()) {
            s.checkable = true;
            s.checked = b->isChecked();
        }
        return s;
    }

    QAccessible::Role role() const override {
        QGroupBox *b = box();
        return b && b->isCheckable() ? QAccessible::CheckBox : QAccessible::Grouping;
    }

    QStringList actionNames() const override {
        QStringList names;
        if (QGroupBox *b = box(); b && b->isEnabled() && b->isCheckable())
            names << QAccessibleActionInterface::toggleAction();
        return names + QAccessibleWidget::actionNames();
    }

    void doAction(const QString &actionName) override {
        QGroupBox *b = box();
        if (b && b->isEnabled() && b->isCheckable() && actionName == QAccessibleActionInterface::toggleAction())
            b->setChecked(!b->isChecked());
        else
            QAccessibleWidget::doAction(actionName);
    }
};

// The interfaces of the parts of a widget that have no object of their own: tabs, menu items, view items. They are
// registered with the cache by their container, which deletes them.
class AccessiblePart : public QAccessibleInterface, public QAccessibleActionInterface {
public:
    QObject *object() const override { return nullptr; }
    QAccessibleInterface *childAt(int x, int y) const override {
        (void)x;
        (void)y;
        return nullptr;
    }
    QAccessibleInterface *child(int index) const override {
        (void)index;
        return nullptr;
    }
    int childCount() const override { return 0; }
    int indexOfChild(const QAccessibleInterface *child) const override {
        (void)child;
        return -1;
    }
    void setText(QAccessible::Text t, const QString &text) override {
        (void)t;
        (void)text;
    }
    void *interface_cast(QAccessible::InterfaceType type) override {
        if (type == QAccessible::ActionInterface)
            return static_cast<QAccessibleActionInterface *>(this);
        return nullptr;
    }
    QStringList keyBindingsForAction(const QString &actionName) const override {
        (void)actionName;
        return {};
    }
};

// The parts of a container, made on demand and kept by a key until the container's interface goes.
template <typename Key> class PartCache {
public:
    ~PartCache() { clear(); }
    QAccessibleInterface *find(const Key &key) const {
        for (const auto &entry : m_entries)
            if (entry.first == key)
                return QAccessible::accessibleInterface(entry.second);
        return nullptr;
    }
    QAccessibleInterface *insert(const Key &key, QAccessibleInterface *iface) {
        m_entries.push_back({key, QAccessible::registerAccessibleInterface(iface)});
        return iface;
    }
    template <typename Pred> void prune(Pred stale) {
        for (auto it = m_entries.begin(); it != m_entries.end();) {
            if (stale(it->first)) {
                QAccessible::deleteAccessibleInterface(it->second);
                it = m_entries.erase(it);
            } else {
                ++it;
            }
        }
    }
    void clear() {
        const auto entries = std::move(m_entries);
        m_entries.clear();
        for (const auto &entry : entries)
            QAccessible::deleteAccessibleInterface(entry.second);
    }

private:
    std::vector<std::pair<Key, QAccessible::Id>> m_entries;
};

class AccessibleTab : public AccessiblePart {
public:
    AccessibleTab(QTabBar *bar, int index) : m_bar(bar), m_index(index) {}

    bool isValid() const override { return m_bar && m_index < m_bar->count(); }
    QWindow *window() const override { return m_bar ? m_bar->window()->windowHandle() : nullptr; }
    QAccessibleInterface *parent() const override { return QAccessible::queryAccessibleInterface(m_bar.data()); }
    QString text(QAccessible::Text t) const override {
        if (!isValid())
            return QString();
        if (t == QAccessible::Name)
            return accessibleStripAmp(m_bar->tabText(m_index));
        if (t == QAccessible::Description)
            return m_bar->tabToolTip(m_index);
        if (t == QAccessible::Accelerator)
            return accessibleMnemonic(m_bar->tabText(m_index));
        return QString();
    }
    QRect rect() const override {
        if (!isValid())
            return QRect();
        const QRect r = m_bar->tabRect(m_index);
        return QRect(m_bar->mapToGlobal(r.topLeft()), r.size());
    }
    QAccessible::Role role() const override { return QAccessible::PageTab; }
    QAccessible::State state() const override {
        QAccessible::State s;
        if (!isValid()) {
            s.invalid = true;
            return s;
        }
        s.selectable = true;
        s.selected = m_bar->currentIndex() == m_index;
        s.disabled = !m_bar->isEnabled() || !m_bar->isTabEnabled(m_index);
        s.focusable = m_bar->focusPolicy() != Qt::NoFocus;
        s.focused = s.selected && m_bar->hasFocus();
        s.invisible = !m_bar->isVisible();
        return s;
    }
    QStringList actionNames() const override {
        return isValid() && m_bar->isTabEnabled(m_index) ? QStringList{QAccessibleActionInterface::pressAction()}
                                                         : QStringList();
    }
    void doAction(const QString &actionName) override {
        if (isValid() && actionName == QAccessibleActionInterface::pressAction())
            m_bar->setCurrentIndex(m_index);
    }

private:
    QPointer<QTabBar> m_bar;
    int m_index;
};

class AccessibleTabBar : public QAccessibleWidget {
public:
    explicit AccessibleTabBar(QTabBar *bar) : QAccessibleWidget(bar, QAccessible::PageTabList) {
        if (firstHook(bar))
            QObject::connect(bar, &QTabBar::currentChanged, bar, [bar](int index) {
                if (!QAccessible::isActive() || index < 0)
                    return;
                QAccessibleEvent selection(bar, QAccessible::Selection);
                selection.setChild(index);
                QAccessible::updateAccessibility(&selection);
                if (bar->hasFocus())
                    QtPrivate::notifyAccessibleFocus(bar);
            });
    }

    QTabBar *bar() const { return static_cast<QTabBar *>(widget()); }

    int childCount() const override { return bar() ? bar()->count() : 0; }
    QAccessibleInterface *child(int index) const override {
        QTabBar *b = bar();
        if (!b || index < 0 || index >= b->count())
            return nullptr;
        m_tabs.prune([b](int i) { return i >= b->count(); });
        if (QAccessibleInterface *tab = m_tabs.find(index))
            return tab;
        return m_tabs.insert(index, new AccessibleTab(b, index));
    }
    int indexOfChild(const QAccessibleInterface *child) const override {
        for (int i = 0; i < childCount(); ++i)
            if (this->child(i) == child)
                return i;
        return -1;
    }
    QAccessibleInterface *focusChild() const override {
        QTabBar *b = bar();
        if (b && b->hasFocus() && b->currentIndex() >= 0)
            return child(b->currentIndex());
        return nullptr;
    }

private:
    mutable PartCache<int> m_tabs;
};

QString shortcutText(const QAction *action) {
    if (!action)
        return QString();
    const QString mnemonic = accessibleMnemonic(action->text());
    return mnemonic.isEmpty() ? action->shortcut().toString(QKeySequence::NativeText) : mnemonic;
}

class AccessibleMenuItem : public AccessiblePart {
public:
    AccessibleMenuItem(QWidget *owner, QAction *action) : m_owner(owner), m_action(action) {}

    QAction *action() const { return m_action.data(); }

    bool isValid() const override { return m_owner && m_action; }
    QWindow *window() const override { return m_owner ? m_owner->window()->windowHandle() : nullptr; }
    QAccessibleInterface *parent() const override { return QAccessible::queryAccessibleInterface(m_owner.data()); }
    QString text(QAccessible::Text t) const override {
        if (!isValid())
            return QString();
        if (t == QAccessible::Name)
            return accessibleStripAmp(m_action->text());
        if (t == QAccessible::Description)
            return m_action->toolTip();
        if (t == QAccessible::Accelerator)
            return shortcutText(m_action);
        return QString();
    }
    QRect rect() const override {
        if (!isValid())
            return QRect();
        QRect r;
        if (auto *menu = qobject_cast<QMenu *>(m_owner.data()))
            r = menu->actionGeometry(m_action);
        else if (auto *bar = qobject_cast<QMenuBar *>(m_owner.data()))
            r = bar->actionGeometry(m_action);
        return QRect(m_owner->mapToGlobal(r.topLeft()), r.size());
    }
    QAccessible::Role role() const override {
        return m_action && m_action->isSeparator() ? QAccessible::Separator : QAccessible::MenuItem;
    }
    QAccessible::State state() const override {
        QAccessible::State s;
        if (!isValid()) {
            s.invalid = true;
            return s;
        }
        QAction *active = nullptr;
        if (auto *menu = qobject_cast<QMenu *>(m_owner.data()))
            active = menu->activeAction();
        else if (auto *bar = qobject_cast<QMenuBar *>(m_owner.data()))
            active = bar->activeAction();
        s.disabled = !m_action->isEnabled();
        s.checkable = m_action->isCheckable();
        s.checked = m_action->isChecked();
        s.hasPopup = m_action->menu() != nullptr;
        s.focusable = !m_action->isSeparator();
        s.selectable = !m_action->isSeparator();
        s.focused = s.selected = active == m_action;
        s.invisible = !m_action->isVisible() || !m_owner->isVisible();
        return s;
    }
    QStringList actionNames() const override {
        if (!isValid() || m_action->isSeparator() || !m_action->isEnabled())
            return {};
        if (m_action->menu())
            return {QAccessibleActionInterface::showMenuAction()};
        return {QAccessibleActionInterface::pressAction()};
    }
    void doAction(const QString &actionName) override {
        if (!isValid() || !m_action->isEnabled())
            return;
        if (actionName == QAccessibleActionInterface::pressAction()) {
            if (auto *menu = qobject_cast<QMenu *>(m_owner.data()))
                menu->hide();
            m_action->trigger();
        } else if (actionName == QAccessibleActionInterface::showMenuAction()) {
            if (auto *menu = qobject_cast<QMenu *>(m_owner.data()))
                menu->setActiveAction(m_action);
            else if (auto *bar = qobject_cast<QMenuBar *>(m_owner.data()))
                bar->setActiveAction(m_action);
        }
    }
    QStringList keyBindingsForAction(const QString &actionName) const override {
        (void)actionName;
        const QString key = shortcutText(m_action);
        return key.isEmpty() ? QStringList() : QStringList{key};
    }

private:
    QPointer<QWidget> m_owner;
    QPointer<QAction> m_action;
};

class AccessibleMenu : public QAccessibleWidget {
public:
    AccessibleMenu(QWidget *menu, QAccessible::Role role) : QAccessibleWidget(menu, role) {
        if (!firstHook(menu))
            return;
        if (auto *m = qobject_cast<QMenu *>(menu)) {
            QObject::connect(m, &QMenu::hovered, m, [m](QAction *) { QtPrivate::notifyAccessibleFocus(m); });
            QObject::connect(m, &QMenu::aboutToShow, m,
                             [m] { QtPrivate::notifyAccessible(m, QAccessible::PopupMenuStart); });
            QObject::connect(m, &QMenu::aboutToHide, m,
                             [m] { QtPrivate::notifyAccessible(m, QAccessible::PopupMenuEnd); });
        } else if (auto *bar = qobject_cast<QMenuBar *>(menu)) {
            QObject::connect(bar, &QMenuBar::hovered, bar, [bar](QAction *) { QtPrivate::notifyAccessibleFocus(bar); });
        }
    }

    QList<QAction *> items() const {
        QList<QAction *> list;
        if (QWidget *w = widget())
            for (QAction *a : w->actions())
                if (a->isVisible())
                    list.append(a);
        return list;
    }

    QString text(QAccessible::Text t) const override {
        if (auto *menu = qobject_cast<QMenu *>(widget());
            menu && t == QAccessible::Name && menu->accessibleName().isEmpty())
            return accessibleStripAmp(menu->title());
        return QAccessibleWidget::text(t);
    }

    int childCount() const override { return static_cast<int>(items().size()); }
    QAccessibleInterface *child(int index) const override {
        const QList<QAction *> list = items();
        if (index < 0 || index >= list.size())
            return nullptr;
        QAction *action = list.at(index);
        m_items.prune([](const QPointer<QAction> &a) { return a.isNull(); });
        if (QAccessibleInterface *item = m_items.find(QPointer<QAction>(action)))
            return item;
        return m_items.insert(QPointer<QAction>(action), new AccessibleMenuItem(widget(), action));
    }
    int indexOfChild(const QAccessibleInterface *child) const override {
        if (!child || child->object())
            return -1;
        const QList<QAction *> list = items();
        for (int i = 0; i < list.size(); ++i)
            if (m_items.find(QPointer<QAction>(list.at(i))) == child)
                return i;
        return -1;
    }
    QAccessibleInterface *focusChild() const override {
        QAction *active = nullptr;
        if (auto *menu = qobject_cast<QMenu *>(widget()))
            active = menu->activeAction();
        else if (auto *bar = qobject_cast<QMenuBar *>(widget()))
            active = bar->activeAction();
        const int index = static_cast<int>(items().indexOf(active));
        return index >= 0 ? child(index) : QAccessibleWidget::focusChild();
    }

private:
    mutable PartCache<QPointer<QAction>> m_items;
};

class AccessibleViewItem : public AccessiblePart, public QAccessibleTableCellInterface {
public:
    AccessibleViewItem(QAbstractItemView *view, const QModelIndex &index, QAccessible::Role role)
        : m_view(view), m_index(index), m_role(role) {}

    QModelIndex index() const { return m_index; }
    QModelIndex firstColumn() const {
        const QModelIndex i = m_index;
        return i.sibling(i.row(), 0);
    }

    bool isValid() const override { return m_view && m_index.isValid(); }
    QWindow *window() const override { return m_view ? m_view->window()->windowHandle() : nullptr; }
    QAccessibleInterface *parent() const override { return QAccessible::queryAccessibleInterface(m_view.data()); }
    void *interface_cast(QAccessible::InterfaceType type) override {
        if (type == QAccessible::TableCellInterface && m_role == QAccessible::Cell)
            return static_cast<QAccessibleTableCellInterface *>(this);
        return AccessiblePart::interface_cast(type);
    }
    QString text(QAccessible::Text t) const override {
        if (!isValid())
            return QString();
        const QModelIndex i = m_index;
        if (t == QAccessible::Name) {
            const QString accessible = i.data(Qt::AccessibleTextRole).toString();
            return accessible.isEmpty() ? i.data(Qt::DisplayRole).toString() : accessible;
        }
        if (t == QAccessible::Description) {
            const QString accessible = i.data(Qt::AccessibleDescriptionRole).toString();
            return accessible.isEmpty() ? i.data(Qt::ToolTipRole).toString() : accessible;
        }
        if (t == QAccessible::Help)
            return i.data(Qt::WhatsThisRole).toString();
        return QString();
    }
    QRect rect() const override {
        if (!isValid())
            return QRect();
        const QRect r = m_view->visualRect(m_index);
        QWidget *viewport = m_view->viewport();
        return QRect((viewport ? viewport : m_view.data())->mapToGlobal(r.topLeft()), r.size());
    }
    QAccessible::Role role() const override { return m_role; }
    QAccessible::State state() const override {
        QAccessible::State s;
        if (!isValid()) {
            s.invalid = true;
            return s;
        }
        const Qt::ItemFlags flags = m_index.flags();
        s.disabled = !(flags & Qt::ItemIsEnabled) || !m_view->isEnabled();
        s.selectable = (flags & Qt::ItemIsSelectable) && m_view->selectionMode() != QAbstractItemView::NoSelection;
        QItemSelectionModel *selection = m_view->selectionModel();
        s.selected = selection && selection->isSelected(m_index);
        s.focusable = true;
        s.focused = m_view->hasFocus() && m_view->currentIndex() == m_index;
        s.editable = flags.testFlag(Qt::ItemIsEditable);
        if (flags & Qt::ItemIsUserCheckable) {
            s.checkable = true;
            const auto check = static_cast<Qt::CheckState>(m_index.data(Qt::CheckStateRole).toInt());
            s.checked = check == Qt::Checked;
            s.checkStateMixed = check == Qt::PartiallyChecked;
        }
        if (auto *tree = qobject_cast<QTreeView *>(m_view.data());
            tree && m_index.model()->hasChildren(firstColumn())) {
            s.expandable = true;
            s.expanded = tree->isExpanded(firstColumn());
            s.collapsed = !s.expanded;
        }
        s.invisible = !m_view->isVisible();
        return s;
    }
    QStringList actionNames() const override {
        QStringList names;
        if (!isValid())
            return names;
        if (state().selectable)
            names << QAccessibleActionInterface::pressAction();
        if (state().checkable)
            names << QAccessibleActionInterface::toggleAction();
        if (state().expandable)
            names << (state().expanded ? QStringLiteral("Collapse") : QStringLiteral("Expand"));
        return names;
    }
    void doAction(const QString &actionName) override {
        if (!isValid())
            return;
        if (actionName == QAccessibleActionInterface::pressAction()) {
            m_view->setCurrentIndex(m_index);
        } else if (actionName == QAccessibleActionInterface::toggleAction()) {
            const auto check = static_cast<Qt::CheckState>(m_index.data(Qt::CheckStateRole).toInt());
            const_cast<QAbstractItemModel *>(m_index.model())
                ->setData(m_index, check == Qt::Checked ? Qt::Unchecked : Qt::Checked, Qt::CheckStateRole);
        } else if (auto *tree = qobject_cast<QTreeView *>(m_view.data())) {
            if (actionName == QLatin1String("Expand"))
                tree->expand(firstColumn());
            else if (actionName == QLatin1String("Collapse"))
                tree->collapse(firstColumn());
        }
    }

    // QAccessibleTableCellInterface
    bool isSelected() const override { return state().selected; }
    QList<QAccessibleInterface *> columnHeaderCells() const override { return {}; }
    QList<QAccessibleInterface *> rowHeaderCells() const override { return {}; }
    int columnIndex() const override { return m_index.column(); }
    int rowIndex() const override { return m_index.row(); }
    int columnExtent() const override { return 1; }
    int rowExtent() const override { return 1; }
    QAccessibleInterface *table() const override { return parent(); }

private:
    QPointer<QAbstractItemView> m_view;
    QPersistentModelIndex m_index;
    QAccessible::Role m_role;
};

class AccessibleItemView : public QAccessibleWidget,
                           public QAccessibleSelectionInterface,
                           public QAccessibleTableInterface {
public:
    explicit AccessibleItemView(QAbstractItemView *view) : QAccessibleWidget(view, roleOf(view)) {
        if (!firstHook(view))
            return;
        // The selection model may change; the first one is watched, and focus changes reach the view anyway.
        if (QItemSelectionModel *selection = view->selectionModel()) {
            QObject::connect(selection, &QItemSelectionModel::currentChanged, view,
                             [view](const QModelIndex &, const QModelIndex &) {
                                 if (view->hasFocus())
                                     QtPrivate::notifyAccessibleFocus(view);
                             });
            QObject::connect(selection, &QItemSelectionModel::selectionChanged, view,
                             [view](const QItemSelection &, const QItemSelection &) {
                                 QtPrivate::notifyAccessible(view, QAccessible::SelectionWithin);
                             });
        }
    }

    static QAccessible::Role roleOf(QAbstractItemView *view) {
        if (qobject_cast<QTreeView *>(view))
            return QAccessible::Tree;
        if (qobject_cast<QTableView *>(view))
            return QAccessible::Table;
        return QAccessible::List;
    }

    QAbstractItemView *view() const { return static_cast<QAbstractItemView *>(widget()); }

    QAccessible::Role itemRole() const {
        switch (role()) {
        case QAccessible::Tree:
            return QAccessible::TreeItem;
        case QAccessible::Table:
            return QAccessible::Cell;
        default:
            return QAccessible::ListItem;
        }
    }

    // The items the view shows, in the order of its children.
    QList<QModelIndex> indexes() const {
        QList<QModelIndex> list;
        QAbstractItemView *v = view();
        QAbstractItemModel *model = v ? v->model() : nullptr;
        if (!model)
            return list;
        const QModelIndex root = v->rootIndex();
        if (auto *tree = qobject_cast<QTreeView *>(v)) {
            std::vector<QModelIndex> stack;
            for (int r = model->rowCount(root) - 1; r >= 0; --r)
                stack.push_back(model->index(r, 0, root));
            while (!stack.empty()) {
                const QModelIndex i = stack.back();
                stack.pop_back();
                if (tree->isRowHidden(i.row(), i.parent()))
                    continue;
                list.append(i);
                if (tree->isExpanded(i))
                    for (int r = model->rowCount(i) - 1; r >= 0; --r)
                        stack.push_back(model->index(r, 0, i));
            }
        } else if (qobject_cast<QTableView *>(v)) {
            const int rows = model->rowCount(root);
            const int columns = model->columnCount(root);
            for (int r = 0; r < rows; ++r)
                for (int c = 0; c < columns; ++c)
                    list.append(model->index(r, c, root));
        } else {
            auto *listView = qobject_cast<QListView *>(v);
            const int column = listView ? listView->modelColumn() : 0;
            for (int r = 0; r < model->rowCount(root); ++r) {
                if (listView && listView->isRowHidden(r))
                    continue;
                list.append(model->index(r, column, root));
            }
        }
        return list;
    }

    QAccessibleInterface *itemFor(const QModelIndex &index) const {
        if (!index.isValid())
            return nullptr;
        m_items.prune([](const QPersistentModelIndex &i) { return !i.isValid(); });
        const QPersistentModelIndex key(index);
        if (QAccessibleInterface *item = m_items.find(key))
            return item;
        return m_items.insert(key, new AccessibleViewItem(view(), index, itemRole()));
    }

    void *interface_cast(QAccessible::InterfaceType type) override {
        if (type == QAccessible::SelectionInterface)
            return static_cast<QAccessibleSelectionInterface *>(this);
        if (type == QAccessible::TableInterface && role() == QAccessible::Table)
            return static_cast<QAccessibleTableInterface *>(this);
        return QAccessibleWidget::interface_cast(type);
    }

    QAccessible::State state() const override {
        QAccessible::State s = QAccessibleWidget::state();
        if (QAbstractItemView *v = view()) {
            s.multiSelectable = v->selectionMode() == QAbstractItemView::MultiSelection;
            s.extSelectable = v->selectionMode() == QAbstractItemView::ExtendedSelection ||
                              v->selectionMode() == QAbstractItemView::ContiguousSelection;
        }
        return s;
    }

    int childCount() const override { return static_cast<int>(indexes().size()); }
    QAccessibleInterface *child(int index) const override {
        const QList<QModelIndex> list = indexes();
        if (index < 0 || index >= list.size())
            return nullptr;
        return itemFor(list.at(index));
    }
    int indexOfChild(const QAccessibleInterface *child) const override {
        if (!child || child->object() || child->role() != itemRole())
            return -1;
        const QModelIndex i = static_cast<const AccessibleViewItem *>(child)->index();
        return static_cast<int>(indexes().indexOf(i));
    }
    QAccessibleInterface *childAt(int x, int y) const override {
        QAbstractItemView *v = view();
        if (!v)
            return nullptr;
        QWidget *viewport = v->viewport() ? v->viewport() : v;
        const QModelIndex i = v->indexAt(viewport->mapFromGlobal(QPoint(x, y)));
        return i.isValid() ? itemFor(i) : QAccessibleWidget::childAt(x, y);
    }
    QAccessibleInterface *focusChild() const override {
        QAbstractItemView *v = view();
        if (v && v->hasFocus() && v->currentIndex().isValid())
            return itemFor(v->currentIndex());
        return QAccessibleWidget::focusChild();
    }

    // QAccessibleSelectionInterface
    QList<QModelIndex> selectedIndexes() const {
        QAbstractItemView *v = view();
        QItemSelectionModel *selection = v ? v->selectionModel() : nullptr;
        if (!selection)
            return {};
        QList<QModelIndex> list = selection->selectedIndexes();
        if (role() != QAccessible::Table) {
            const int column = role() == QAccessible::List && qobject_cast<QListView *>(v)
                                   ? static_cast<QListView *>(v)->modelColumn()
                                   : 0;
            list.erase(std::remove_if(list.begin(), list.end(),
                                      [column](const QModelIndex &i) { return i.column() != column; }),
                       list.end());
        }
        return list;
    }
    int selectedItemCount() const override { return static_cast<int>(selectedIndexes().size()); }
    QList<QAccessibleInterface *> selectedItems() const override {
        QList<QAccessibleInterface *> items;
        for (const QModelIndex &i : selectedIndexes())
            items.append(itemFor(i));
        return items;
    }
    bool select(QAccessibleInterface *childItem) override { return change(childItem, true); }
    bool unselect(QAccessibleInterface *childItem) override { return change(childItem, false); }
    bool selectAll() override {
        QAbstractItemView *v = view();
        if (!v || v->selectionMode() == QAbstractItemView::NoSelection ||
            v->selectionMode() == QAbstractItemView::SingleSelection)
            return false;
        v->selectAll();
        return true;
    }
    bool clear() override {
        QAbstractItemView *v = view();
        if (!v || !v->selectionModel())
            return false;
        v->selectionModel()->clearSelection();
        return true;
    }

    // QAccessibleTableInterface (tables only)
    QAccessibleInterface *caption() const override { return nullptr; }
    QAccessibleInterface *summary() const override { return nullptr; }
    QAccessibleInterface *cellAt(int row, int column) const override {
        QAbstractItemView *v = view();
        QAbstractItemModel *model = v ? v->model() : nullptr;
        return model ? itemFor(model->index(row, column, v->rootIndex())) : nullptr;
    }
    int selectedCellCount() const override { return selectedItemCount(); }
    QList<QAccessibleInterface *> selectedCells() const override { return selectedItems(); }
    QString columnDescription(int column) const override {
        QAbstractItemModel *model = view() ? view()->model() : nullptr;
        return model ? model->headerData(column, Qt::Horizontal).toString() : QString();
    }
    QString rowDescription(int row) const override {
        QAbstractItemModel *model = view() ? view()->model() : nullptr;
        return model ? model->headerData(row, Qt::Vertical).toString() : QString();
    }
    QList<int> selectedColumns() const override {
        QList<int> list;
        for (int c = 0; c < columnCount(); ++c)
            if (isColumnSelected(c))
                list.append(c);
        return list;
    }
    QList<int> selectedRows() const override {
        QList<int> list;
        for (int r = 0; r < rowCount(); ++r)
            if (isRowSelected(r))
                list.append(r);
        return list;
    }
    int selectedColumnCount() const override { return static_cast<int>(selectedColumns().size()); }
    int selectedRowCount() const override { return static_cast<int>(selectedRows().size()); }
    int columnCount() const override {
        QAbstractItemModel *model = view() ? view()->model() : nullptr;
        return model ? model->columnCount(view()->rootIndex()) : 0;
    }
    int rowCount() const override {
        QAbstractItemModel *model = view() ? view()->model() : nullptr;
        return model ? model->rowCount(view()->rootIndex()) : 0;
    }
    bool isColumnSelected(int column) const override {
        if (rowCount() == 0)
            return false;
        for (int r = 0; r < rowCount(); ++r)
            if (!isCellSelected(r, column))
                return false;
        return true;
    }
    bool isRowSelected(int row) const override {
        if (columnCount() == 0)
            return false;
        for (int c = 0; c < columnCount(); ++c)
            if (!isCellSelected(row, c))
                return false;
        return true;
    }
    bool selectRow(int row) override { return changeRange(row, 0, row, columnCount() - 1, true); }
    bool selectColumn(int column) override { return changeRange(0, column, rowCount() - 1, column, true); }
    bool unselectRow(int row) override { return changeRange(row, 0, row, columnCount() - 1, false); }
    bool unselectColumn(int column) override { return changeRange(0, column, rowCount() - 1, column, false); }
    void modelChange(QAccessibleTableModelChangeEvent *event) override {
        (void)event;
        m_items.clear();
    }

private:
    bool isCellSelected(int row, int column) const {
        QAbstractItemView *v = view();
        if (!v || !v->model() || !v->selectionModel())
            return false;
        return v->selectionModel()->isSelected(v->model()->index(row, column, v->rootIndex()));
    }

    bool change(QAccessibleInterface *childItem, bool on) {
        QAbstractItemView *v = view();
        if (!v || !childItem || childItem->role() != itemRole() || !v->selectionModel() ||
            v->selectionMode() == QAbstractItemView::NoSelection)
            return false;
        const QModelIndex i = static_cast<AccessibleViewItem *>(childItem)->index();
        if (!i.isValid())
            return false;
        QItemSelectionModel::SelectionFlags flags = on ? QItemSelectionModel::Select : QItemSelectionModel::Deselect;
        if (on && v->selectionMode() == QAbstractItemView::SingleSelection)
            flags = QItemSelectionModel::ClearAndSelect;
        v->selectionModel()->select(i, flags);
        return true;
    }

    bool changeRange(int top, int left, int bottom, int right, bool on) {
        QAbstractItemView *v = view();
        if (!v || !v->model() || !v->selectionModel() || top < 0 || left < 0 || bottom < top || right < left ||
            v->selectionMode() == QAbstractItemView::NoSelection)
            return false;
        for (int r = top; r <= bottom; ++r)
            for (int c = left; c <= right; ++c)
                v->selectionModel()->select(v->model()->index(r, c, v->rootIndex()),
                                            on ? QItemSelectionModel::Select : QItemSelectionModel::Deselect);
        return true;
    }

    mutable PartCache<QPersistentModelIndex> m_items;
};

// The item widgets that keep their items themselves (QListWidget, QTableWidget), whose items are cells by row and
// column.
class AccessibleCellsView : public QAccessibleWidget,
                            public QAccessibleSelectionInterface,
                            public QAccessibleTableInterface {
public:
    AccessibleCellsView(QAbstractItemView *view, QAccessible::Role role) : QAccessibleWidget(view, role) {}

    virtual int rows() const = 0;
    virtual int columns() const = 0;
    virtual bool rowHidden(int row) const = 0;
    virtual QString cellText(int row, int column, QAccessible::Text t) const = 0;
    virtual QRect cellRect(int row, int column) const = 0; // in the viewport
    virtual bool cellSelected(int row, int column) const = 0;
    virtual void selectCell(int row, int column, bool on) = 0;
    virtual bool cellCurrent(int row, int column) const = 0;
    virtual void makeCurrent(int row, int column) = 0;
    virtual Qt::ItemFlags cellFlags(int row, int column) const = 0;
    virtual int cellCheck(int row, int column) const = 0; // a Qt::CheckState, or -1
    virtual void setCellCheck(int row, int column, Qt::CheckState state) = 0;
    virtual QString header(int section, Qt::Orientation orientation) const = 0;
    virtual QPoint cellAtPoint(const QPoint &viewportPoint) const = 0; // (column, row), or (-1, -1)

    QAbstractItemView *view() const { return static_cast<QAbstractItemView *>(widget()); }
    QAccessible::Role cellRole() const {
        return role() == QAccessible::Table ? QAccessible::Cell : QAccessible::ListItem;
    }

    QList<QPoint> cells() const { // as (column, row)
        QList<QPoint> list;
        for (int r = 0; r < rows(); ++r) {
            if (rowHidden(r))
                continue;
            for (int c = 0; c < columns(); ++c)
                list.append(QPoint(c, r));
        }
        return list;
    }

    QAccessibleInterface *cell(int row, int column) const;

    void *interface_cast(QAccessible::InterfaceType type) override {
        if (type == QAccessible::SelectionInterface)
            return static_cast<QAccessibleSelectionInterface *>(this);
        if (type == QAccessible::TableInterface && role() == QAccessible::Table)
            return static_cast<QAccessibleTableInterface *>(this);
        return QAccessibleWidget::interface_cast(type);
    }

    QAccessible::State state() const override {
        QAccessible::State s = QAccessibleWidget::state();
        if (QAbstractItemView *v = view()) {
            s.multiSelectable = v->selectionMode() == QAbstractItemView::MultiSelection;
            s.extSelectable = v->selectionMode() == QAbstractItemView::ExtendedSelection ||
                              v->selectionMode() == QAbstractItemView::ContiguousSelection;
        }
        return s;
    }

    int childCount() const override { return static_cast<int>(cells().size()); }
    QAccessibleInterface *child(int index) const override {
        const QList<QPoint> list = cells();
        return index >= 0 && index < list.size() ? cell(list.at(index).y(), list.at(index).x()) : nullptr;
    }
    int indexOfChild(const QAccessibleInterface *child) const override;
    QAccessibleInterface *childAt(int x, int y) const override {
        QAbstractItemView *v = view();
        if (!v)
            return nullptr;
        QWidget *viewport = v->viewport() ? v->viewport() : v;
        const QPoint at = cellAtPoint(viewport->mapFromGlobal(QPoint(x, y)));
        return at.x() >= 0 && at.y() >= 0 ? cell(at.y(), at.x()) : QAccessibleWidget::childAt(x, y);
    }
    QAccessibleInterface *focusChild() const override {
        QAbstractItemView *v = view();
        if (v && v->hasFocus())
            for (const QPoint &p : cells())
                if (cellCurrent(p.y(), p.x()))
                    return cell(p.y(), p.x());
        return QAccessibleWidget::focusChild();
    }

    // QAccessibleSelectionInterface
    QList<QPoint> selectedCellPoints() const {
        QList<QPoint> list;
        for (const QPoint &p : cells())
            if (cellSelected(p.y(), p.x()))
                list.append(p);
        return list;
    }
    int selectedItemCount() const override { return static_cast<int>(selectedCellPoints().size()); }
    QList<QAccessibleInterface *> selectedItems() const override {
        QList<QAccessibleInterface *> list;
        for (const QPoint &p : selectedCellPoints())
            list.append(cell(p.y(), p.x()));
        return list;
    }
    bool select(QAccessibleInterface *childItem) override { return change(childItem, true); }
    bool unselect(QAccessibleInterface *childItem) override { return change(childItem, false); }
    bool selectAll() override {
        QAbstractItemView *v = view();
        if (!v || v->selectionMode() == QAbstractItemView::NoSelection ||
            v->selectionMode() == QAbstractItemView::SingleSelection)
            return false;
        for (const QPoint &p : cells())
            selectCell(p.y(), p.x(), true);
        return true;
    }
    bool clear() override {
        for (const QPoint &p : cells())
            selectCell(p.y(), p.x(), false);
        return true;
    }

    // QAccessibleTableInterface
    QAccessibleInterface *caption() const override { return nullptr; }
    QAccessibleInterface *summary() const override { return nullptr; }
    QAccessibleInterface *cellAt(int row, int column) const override {
        return row >= 0 && row < rows() && column >= 0 && column < columns() ? cell(row, column) : nullptr;
    }
    int selectedCellCount() const override { return selectedItemCount(); }
    QList<QAccessibleInterface *> selectedCells() const override { return selectedItems(); }
    QString columnDescription(int column) const override { return header(column, Qt::Horizontal); }
    QString rowDescription(int row) const override { return header(row, Qt::Vertical); }
    QList<int> selectedColumns() const override {
        QList<int> list;
        for (int c = 0; c < columns(); ++c)
            if (isColumnSelected(c))
                list.append(c);
        return list;
    }
    QList<int> selectedRows() const override {
        QList<int> list;
        for (int r = 0; r < rows(); ++r)
            if (isRowSelected(r))
                list.append(r);
        return list;
    }
    int selectedColumnCount() const override { return static_cast<int>(selectedColumns().size()); }
    int selectedRowCount() const override { return static_cast<int>(selectedRows().size()); }
    int columnCount() const override { return columns(); }
    int rowCount() const override { return rows(); }
    bool isColumnSelected(int column) const override {
        if (rows() == 0)
            return false;
        for (int r = 0; r < rows(); ++r)
            if (!cellSelected(r, column))
                return false;
        return true;
    }
    bool isRowSelected(int row) const override {
        if (columns() == 0)
            return false;
        for (int c = 0; c < columns(); ++c)
            if (!cellSelected(row, c))
                return false;
        return true;
    }
    bool selectRow(int row) override { return range(row, 0, row, columns() - 1, true); }
    bool selectColumn(int column) override { return range(0, column, rows() - 1, column, true); }
    bool unselectRow(int row) override { return range(row, 0, row, columns() - 1, false); }
    bool unselectColumn(int column) override { return range(0, column, rows() - 1, column, false); }
    void modelChange(QAccessibleTableModelChangeEvent *event) override {
        (void)event;
        m_cells.clear();
    }

private:
    bool change(QAccessibleInterface *childItem, bool on);
    bool range(int top, int left, int bottom, int right, bool on) {
        QAbstractItemView *v = view();
        if (!v || v->selectionMode() == QAbstractItemView::NoSelection || top < 0 || left < 0 || bottom < top ||
            right < left || bottom >= rows() || right >= columns())
            return false;
        selectRange(top, left, bottom, right, on);
        // A table that selects one cell at a time cannot select a row of several.
        for (int r = top; r <= bottom; ++r)
            for (int c = left; c <= right; ++c)
                if (cellSelected(r, c) != on)
                    return false;
        return true;
    }

protected:
    virtual void selectRange(int top, int left, int bottom, int right, bool on) {
        for (int r = top; r <= bottom; ++r)
            for (int c = left; c <= right; ++c)
                selectCell(r, c, on);
    }

private:
    mutable PartCache<QPoint> m_cells;
};

class AccessibleCell : public AccessiblePart, public QAccessibleTableCellInterface {
public:
    AccessibleCell(AccessibleCellsView *owner, QAbstractItemView *view, int row, int column)
        : m_view(view), m_row(row), m_column(column) {
        (void)owner;
    }

    AccessibleCellsView *owner() const {
        return static_cast<AccessibleCellsView *>(QAccessible::queryAccessibleInterface(m_view.data()));
    }
    int row() const { return m_row; }
    int column() const { return m_column; }

    bool isValid() const override {
        AccessibleCellsView *o = m_view ? owner() : nullptr;
        return o && m_row < o->rows() && m_column < o->columns();
    }
    void *interface_cast(QAccessible::InterfaceType type) override {
        if (type == QAccessible::TableCellInterface && role() == QAccessible::Cell)
            return static_cast<QAccessibleTableCellInterface *>(this);
        return AccessiblePart::interface_cast(type);
    }
    QWindow *window() const override { return m_view ? m_view->window()->windowHandle() : nullptr; }
    QAccessibleInterface *parent() const override { return QAccessible::queryAccessibleInterface(m_view.data()); }
    QString text(QAccessible::Text t) const override {
        return isValid() ? owner()->cellText(m_row, m_column, t) : QString();
    }
    QRect rect() const override {
        if (!isValid())
            return QRect();
        const QRect r = owner()->cellRect(m_row, m_column);
        QWidget *viewport = m_view->viewport() ? m_view->viewport() : m_view.data();
        return QRect(viewport->mapToGlobal(r.topLeft()), r.size());
    }
    QAccessible::Role role() const override { return m_view ? owner()->cellRole() : QAccessible::NoRole; }
    QAccessible::State state() const override {
        QAccessible::State s;
        if (!isValid()) {
            s.invalid = true;
            return s;
        }
        AccessibleCellsView *o = owner();
        const Qt::ItemFlags flags = o->cellFlags(m_row, m_column);
        s.disabled = !flags.testFlag(Qt::ItemIsEnabled) || !m_view->isEnabled();
        s.selectable =
            flags.testFlag(Qt::ItemIsSelectable) && m_view->selectionMode() != QAbstractItemView::NoSelection;
        s.selected = o->cellSelected(m_row, m_column);
        s.focusable = true;
        s.focused = m_view->hasFocus() && o->cellCurrent(m_row, m_column);
        s.editable = flags.testFlag(Qt::ItemIsEditable);
        const int check = o->cellCheck(m_row, m_column);
        if (check >= 0 || flags.testFlag(Qt::ItemIsUserCheckable)) {
            s.checkable = true;
            s.checked = check == Qt::Checked;
            s.checkStateMixed = check == Qt::PartiallyChecked;
        }
        s.invisible = !m_view->isVisible();
        return s;
    }
    QStringList actionNames() const override {
        QStringList names;
        if (!isValid())
            return names;
        const QAccessible::State s = state();
        if (s.selectable)
            names << QAccessibleActionInterface::pressAction();
        if (s.checkable)
            names << QAccessibleActionInterface::toggleAction();
        return names;
    }
    void doAction(const QString &actionName) override {
        if (!isValid())
            return;
        AccessibleCellsView *o = owner();
        if (actionName == QAccessibleActionInterface::pressAction())
            o->makeCurrent(m_row, m_column);
        else if (actionName == QAccessibleActionInterface::toggleAction())
            o->setCellCheck(m_row, m_column,
                            o->cellCheck(m_row, m_column) == Qt::Checked ? Qt::Unchecked : Qt::Checked);
    }

    // QAccessibleTableCellInterface
    bool isSelected() const override { return isValid() && owner()->cellSelected(m_row, m_column); }
    QList<QAccessibleInterface *> columnHeaderCells() const override { return {}; }
    QList<QAccessibleInterface *> rowHeaderCells() const override { return {}; }
    int columnIndex() const override { return m_column; }
    int rowIndex() const override { return m_row; }
    int columnExtent() const override { return 1; }
    int rowExtent() const override { return 1; }
    QAccessibleInterface *table() const override { return parent(); }

private:
    QPointer<QAbstractItemView> m_view;
    int m_row;
    int m_column;
};

QAccessibleInterface *AccessibleCellsView::cell(int row, int column) const {
    const int r = rows();
    const int c = columns();
    m_cells.prune([r, c](const QPoint &p) { return p.y() >= r || p.x() >= c; });
    if (QAccessibleInterface *found = m_cells.find(QPoint(column, row)))
        return found;
    return m_cells.insert(QPoint(column, row),
                          new AccessibleCell(const_cast<AccessibleCellsView *>(this), view(), row, column));
}

int AccessibleCellsView::indexOfChild(const QAccessibleInterface *child) const {
    if (!child || child->object() || child->role() != cellRole() || child->parent() != this)
        return -1;
    const auto *c = static_cast<const AccessibleCell *>(child);
    return static_cast<int>(cells().indexOf(QPoint(c->column(), c->row())));
}

bool AccessibleCellsView::change(QAccessibleInterface *childItem, bool on) {
    QAbstractItemView *v = view();
    if (!v || !childItem || childItem->object() || childItem->role() != cellRole() || childItem->parent() != this ||
        v->selectionMode() == QAbstractItemView::NoSelection)
        return false;
    const auto *c = static_cast<const AccessibleCell *>(childItem);
    if (on && v->selectionMode() == QAbstractItemView::SingleSelection)
        clear();
    selectCell(c->row(), c->column(), on);
    return true;
}

class AccessibleListWidget : public AccessibleCellsView {
public:
    explicit AccessibleListWidget(QListWidget *list) : AccessibleCellsView(list, QAccessible::List) {
        if (!firstHook(list))
            return;
        QObject::connect(list, &QListWidget::currentRowChanged, list, [list](int) {
            if (list->hasFocus())
                QtPrivate::notifyAccessibleFocus(list);
        });
        QObject::connect(list, &QListWidget::itemSelectionChanged, list,
                         [list] { QtPrivate::notifyAccessible(list, QAccessible::SelectionWithin); });
    }
    QListWidget *list() const { return static_cast<QListWidget *>(widget()); }
    QListWidgetItem *item(int row) const { return list() ? list()->item(row) : nullptr; }

    int rows() const override { return list() ? list()->count() : 0; }
    int columns() const override { return 1; }
    bool rowHidden(int row) const override { return list() && list()->isRowHidden(row); }
    QString cellText(int row, int column, QAccessible::Text t) const override {
        (void)column;
        QListWidgetItem *i = item(row);
        if (!i)
            return QString();
        if (t == QAccessible::Name) {
            const QString accessible = i->data(Qt::AccessibleTextRole).toString();
            return accessible.isEmpty() ? i->text() : accessible;
        }
        if (t == QAccessible::Description) {
            const QString accessible = i->data(Qt::AccessibleDescriptionRole).toString();
            return accessible.isEmpty() ? i->toolTip() : accessible;
        }
        if (t == QAccessible::Help)
            return i->whatsThis();
        return QString();
    }
    QRect cellRect(int row, int column) const override {
        (void)column;
        QListWidgetItem *i = item(row);
        return i ? list()->visualItemRect(i) : QRect();
    }
    bool cellSelected(int row, int column) const override {
        (void)column;
        QListWidgetItem *i = item(row);
        return i && i->isSelected();
    }
    void selectCell(int row, int column, bool on) override {
        (void)column;
        if (QListWidgetItem *i = item(row))
            i->setSelected(on);
    }
    bool cellCurrent(int row, int column) const override {
        (void)column;
        return list() && list()->currentRow() == row;
    }
    void makeCurrent(int row, int column) override {
        (void)column;
        if (list())
            list()->setCurrentRow(row);
    }
    Qt::ItemFlags cellFlags(int row, int column) const override {
        (void)column;
        QListWidgetItem *i = item(row);
        return i ? i->flags() : Qt::ItemFlags();
    }
    int cellCheck(int row, int column) const override {
        (void)column;
        QListWidgetItem *i = item(row);
        if (!i || !i->data(Qt::CheckStateRole).isValid())
            return -1;
        return static_cast<int>(i->checkState());
    }
    void setCellCheck(int row, int column, Qt::CheckState state) override {
        (void)column;
        if (QListWidgetItem *i = item(row))
            i->setCheckState(state);
    }
    QString header(int section, Qt::Orientation orientation) const override {
        (void)section;
        (void)orientation;
        return QString();
    }
    QPoint cellAtPoint(const QPoint &viewportPoint) const override {
        QListWidgetItem *i = list() ? list()->itemAt(viewportPoint) : nullptr;
        return i ? QPoint(0, list()->row(i)) : QPoint(-1, -1);
    }
};

class AccessibleTableWidget : public AccessibleCellsView {
public:
    explicit AccessibleTableWidget(QTableWidget *table) : AccessibleCellsView(table, QAccessible::Table) {
        if (!firstHook(table))
            return;
        QObject::connect(table, &QTableWidget::currentCellChanged, table, [table](int, int, int, int) {
            if (table->hasFocus())
                QtPrivate::notifyAccessibleFocus(table);
        });
        QObject::connect(table, &QTableWidget::itemSelectionChanged, table,
                         [table] { QtPrivate::notifyAccessible(table, QAccessible::SelectionWithin); });
    }
    QTableWidget *table() const { return static_cast<QTableWidget *>(widget()); }
    QTableWidgetItem *item(int row, int column) const { return table() ? table()->item(row, column) : nullptr; }

    int rows() const override { return table() ? table()->rowCount() : 0; }
    int columns() const override { return table() ? table()->columnCount() : 0; }
    bool rowHidden(int row) const override { return table() && table()->isRowHidden(row); }
    QString cellText(int row, int column, QAccessible::Text t) const override {
        QTableWidgetItem *i = item(row, column);
        if (!i)
            return QString();
        if (t == QAccessible::Name) {
            const QString accessible = i->data(Qt::AccessibleTextRole).toString();
            return accessible.isEmpty() ? i->text() : accessible;
        }
        if (t == QAccessible::Description) {
            const QString accessible = i->data(Qt::AccessibleDescriptionRole).toString();
            return accessible.isEmpty() ? i->toolTip() : accessible;
        }
        return QString();
    }
    QRect cellRect(int row, int column) const override {
        QTableWidget *t = table();
        if (!t)
            return QRect();
        int x = 0;
        for (int c = 0; c < column; ++c)
            x += t->isColumnHidden(c) ? 0 : t->columnWidth(c);
        int y = 0;
        for (int r = 0; r < row; ++r)
            y += t->isRowHidden(r) ? 0 : t->rowHeight(r);
        return QRect(x, y, t->columnWidth(column), t->rowHeight(row));
    }
    bool cellSelected(int row, int column) const override {
        QTableWidget *t = table();
        if (!t)
            return false;
        for (const QTableWidgetSelectionRange &r : t->selectedRanges())
            if (row >= r.topRow() && row <= r.bottomRow() && column >= r.leftColumn() && column <= r.rightColumn())
                return true;
        return false;
    }
    void selectCell(int row, int column, bool on) override { selectRange(row, column, row, column, on); }
    void selectRange(int top, int left, int bottom, int right, bool on) override {
        if (QTableWidget *t = table())
            t->setRangeSelected(QTableWidgetSelectionRange(top, left, bottom, right), on);
    }
    bool cellCurrent(int row, int column) const override {
        return table() && table()->currentRow() == row && table()->currentColumn() == column;
    }
    void makeCurrent(int row, int column) override {
        if (table())
            table()->setCurrentCell(row, column);
    }
    Qt::ItemFlags cellFlags(int row, int column) const override {
        QTableWidgetItem *i = item(row, column);
        return i ? i->flags() : Qt::ItemFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    }
    int cellCheck(int row, int column) const override {
        QTableWidgetItem *i = item(row, column);
        if (!i || !i->data(Qt::CheckStateRole).isValid())
            return -1;
        return static_cast<int>(i->checkState());
    }
    void setCellCheck(int row, int column, Qt::CheckState state) override {
        if (QTableWidgetItem *i = item(row, column))
            i->setCheckState(state);
    }
    QString header(int section, Qt::Orientation orientation) const override {
        QTableWidget *t = table();
        QTableWidgetItem *i = !t                              ? nullptr
                              : orientation == Qt::Horizontal ? t->horizontalHeaderItem(section)
                                                              : t->verticalHeaderItem(section);
        return i ? i->text() : QString();
    }
    QPoint cellAtPoint(const QPoint &viewportPoint) const override {
        QTableWidget *t = table();
        if (!t)
            return QPoint(-1, -1);
        return QPoint(t->columnAt(viewportPoint.x()), t->rowAt(viewportPoint.y()));
    }
};

// The interface of a widget: the most derived class of it that Nt Widgets knows decides. The key is one class name
// of the walk from the most derived class up, so a custom subclass gets the interface of its nearest standard base.
QAccessibleInterface *widgetFactory(const QString &key, QObject *object) {
    auto *w = qobject_cast<QWidget *>(object);
    if (!w)
        return nullptr;
    const QByteArray k = key.toLatin1();
    if (k == "QAbstractButton" || k == "QPushButton" || k == "QCheckBox" || k == "QRadioButton" || k == "QToolButton" ||
        k == "QCommandLinkButton")
        return new AccessibleButton(static_cast<QAbstractButton *>(w));
    if (k == "QLabel")
        return new AccessibleLabel(static_cast<QLabel *>(w));
    if (k == "QLCDNumber")
        return new AccessibleLcd(static_cast<QLCDNumber *>(w));
    if (k == "QLineEdit")
        return new AccessibleLineEdit(static_cast<QLineEdit *>(w));
    if (k == "QPlainTextEdit" || k == "QTextEdit" || k == "QTextBrowser")
        return new AccessibleTextEdit(static_cast<QPlainTextEdit *>(w));
    if (k == "QAbstractSlider" || k == "QSlider" || k == "QScrollBar" || k == "QDial")
        return new AccessibleSlider(static_cast<QAbstractSlider *>(w));
    if (k == "QAbstractSpinBox" || k == "QSpinBox" || k == "QDoubleSpinBox" || k == "QDateTimeEdit" ||
        k == "QDateEdit" || k == "QTimeEdit")
        return new AccessibleSpinBox(static_cast<QAbstractSpinBox *>(w));
    if (k == "QProgressBar")
        return new AccessibleProgressBar(static_cast<QProgressBar *>(w));
    if (k == "QComboBox" || k == "QFontComboBox")
        return new AccessibleComboBox(static_cast<QComboBox *>(w));
    if (k == "QGroupBox")
        return new AccessibleGroupBox(static_cast<QGroupBox *>(w));
    if (k == "QTabBar")
        return new AccessibleTabBar(static_cast<QTabBar *>(w));
    if (k == "QMenu")
        return new AccessibleMenu(w, QAccessible::PopupMenu);
    if (k == "QMenuBar")
        return new AccessibleMenu(w, QAccessible::MenuBar);
    if (k == "QListWidget")
        return new AccessibleListWidget(static_cast<QListWidget *>(w));
    if (k == "QTableWidget")
        return new AccessibleTableWidget(static_cast<QTableWidget *>(w));
    if (k == "QListView" || k == "QTreeView" || k == "QTreeWidget" || k == "QTableView" || k == "QUndoView")
        return new AccessibleItemView(static_cast<QAbstractItemView *>(w));
    if (k == "QDialog" || k == "QMessageBox" || k == "QFileDialog" || k == "QColorDialog" || k == "QFontDialog" ||
        k == "QInputDialog" || k == "QProgressDialog" || k == "QErrorMessage" || k == "QWizard")
        return new AccessibleWindow(w, w->isWindow() ? QAccessible::Dialog : QAccessible::Client);
    if (k == "QMainWindow")
        return new AccessibleWindow(w, QAccessible::Window);
    if (k == "QStatusBar")
        return new AccessibleWindow(w, QAccessible::StatusBar);
    if (k == "QToolBar")
        return new AccessibleWindow(w, QAccessible::ToolBar);
    if (k == "QSplitter")
        return new AccessibleWindow(w, QAccessible::Splitter);
    if (k == "QStackedWidget" || k == "QMdiArea")
        return new AccessibleWindow(w, QAccessible::LayeredPane);
    if (k == "QScrollArea" || k == "QAbstractScrollArea" || k == "QTabWidget" || k == "QToolBox")
        return new AccessibleWindow(w, w->isWindow() ? QAccessible::Window : QAccessible::Pane);
    if (k == "QDockWidget" || k == "QMdiSubWindow")
        return new AccessibleWindow(w, QAccessible::Window);
    if (k == "QFrame" && w->isWindow())
        return new AccessibleWindow(w, QAccessible::Window);
    if (k == "QWidget")
        return new AccessibleWindow(w, w->isWindow() ? QAccessible::Window : QAccessible::Client);
    return nullptr;
}

QObject *widgetWindowRoot(QWindow *window) {
    if (auto *ww = dynamic_cast<QWidgetWindow *>(window))
        return ww->widget();
    return nullptr;
}

} // namespace

void QtPrivate::registerWidgetAccessibility() {
    QtPrivate::registerBuiltinAccessibleFactory(widgetFactory);
    QtPrivate::registerAccessibleWindowRoot(widgetWindowRoot);
}
