// MIT License - see LICENSE
#pragma once

// Builds the widgets of a form from its .ui tree. QUiLoader and, later, Designer's preview use it; the functions that
// make objects are virtual, so that they can make others.

#include "ui_dom_p.h"

#include <QtCore/qdir.h>
#include <functional>
#include <QtCore/qhash.h>
#include <QtCore/qmap.h>
#include <QtCore/qvariant.h>

class QAction;
class QActionGroup;
class QIcon;
class QLayout;
class QObject;
class QWidget;

namespace QtUiPrivate {

class UiBuilder {
public:
    UiBuilder() = default;
    virtual ~UiBuilder() = default;

    // The names that createWidget() and createLayout() know.
    static QStringList widgetClasses();
    static QStringList layoutClasses();
    // Classes that something else makes (the custom widget plugins of Designer), for every builder: the names are
    // listed with widgetClasses() and made by createWidget(). Registering a name again replaces its factory.
    // A function that adds a child widget to a parent of a class that the builder does not know as a container (the
    // pages of the widgets of a plugin); it returns true if it did. Designer sets it, from its container extension.
    static void setChildAdder(std::function<bool(QWidget *parent, QWidget *child)> adder);
    static void registerWidgetClass(const QString &className, std::function<QWidget *(QWidget *)> factory);
    static void unregisterWidgetClass(const QString &className);

    virtual QWidget *createWidget(const QString &className, QWidget *parent, const QString &name);
    virtual QLayout *createLayout(const QString &className, QObject *parent, const QString &name);
    virtual QActionGroup *createActionGroup(QObject *parent, const QString &name);
    virtual QAction *createAction(QObject *parent, const QString &name);

    // Builds the form of `ui` (the <ui> element) under `parentWidget`. Returns null and sets errorString() if it
    // cannot.
    QWidget *build(const DomNode &ui, QWidget *parentWidget);
    // Builds one <widget> element and what is below it under `parent`, with no buddies, button groups, tab order or
    // connections: the pieces of a form that the editor adds to a form it already has. `promoted` maps the names of
    // promoted classes to the classes they extend.
    QWidget *buildWidget(const DomNode &widgetNode, QWidget *parent, const QHash<QString, QString> &promoted = {});
    // The widget that was made for each <widget> element.
    QHash<const DomNode *, QWidget *> nodeWidgets;
    // Builds for editing: connections are not made.
    bool designMode = false;

    QDir workingDirectory;
    bool translationEnabled = true;
    QString errorText;

    QObject *objectNamed(const QString &name) const { return m_objects.value(name); }

private:
    struct Context;
    QWidget *widget(const DomNode &node, QWidget *parent, QWidget *forcedTop);
    QLayout *layout(const DomNode &node, QObject *parent, QWidget *parentWidget);
    void layoutItems(const DomNode &node, QLayout *layout, QWidget *parentWidget);
    void actions(const DomNode &node, QObject *parent);
    void applyProperties(QObject *object, const DomNode &node, const QString &className, bool skipCurrent);
    void applyProperty(QObject *object, const QString &name, const DomNode &property);
    void container(QWidget *parent, QWidget *child, const DomNode &childNode);
    void items(QWidget *w, const DomNode &node);
    void finish(const DomNode &ui);
    QVariant value(QObject *object, const QString &name, const DomNode &property);
    QVariant valueOf(const DomNode &element);
    QString translated(const DomValue &v) const;
    QString attribute(const DomNode &node, const char *name, bool *found = nullptr) const;
    QIcon attributeIcon(const DomNode &node, const char *name);

    QHash<QString, QObject *> m_objects;
    static std::function<bool(QWidget *, QWidget *)> &childAdder();
    QHash<QString, QString> m_extends;      // promoted class -> base class
    QHash<QString, QString> m_buddies;      // label name -> buddy name
    QHash<QString, QString> m_buttonGroups; // button name -> group name
    QString m_formClass;
};

// Text of an enum or flags value as the .ui file writes it ("Qt::AlignLeft|Qt::AlignTop") to its keys.
QString stripScope(const QString &key);

} // namespace QtUiPrivate
