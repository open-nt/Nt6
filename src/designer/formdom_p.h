// MIT License - see LICENSE
#pragma once

// Small helpers for the .ui tree that the form window and its structural edits share.

#include "propertysheet_p.h"
#include "uibuilder_p.h"
#include "ui_dom_p.h"

#include <QtCore/qbuffer.h>
#include <QtCore/qhash.h>
#include <QtCore/qset.h>
#include <QtWidgets/qgroupbox.h>
#include <QtWidgets/qwidget.h>

#include <cmath>
#include <memory>

namespace QtDesignerPrivate {

using namespace QtUiPrivate;

// The domXml() of the plugin classes, by class: the properties and the size that a dropped widget starts with.
inline QHash<QString, QString> &pluginDomXml() {
    static QHash<QString, QString> xml;
    return xml;
}

// Gives the new widget node the properties of the domXml() of its class; the geometry only sets *size, if given.
inline void applyPluginDefaults(DomNode &widget, const QString &className, QSize *size = nullptr) {
    const QString text = pluginDomXml().value(className);
    if (text.isEmpty())
        return;
    QByteArray bytes = text.toUtf8();
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::ReadOnly);
    const DomPtr ui = readUi(&buffer, nullptr);
    const DomNode *from = !ui                                  ? nullptr
                          : ui->tag == QLatin1String("widget") ? ui.get()
                                                               : ui->child(QStringLiteral("widget"));
    if (!from)
        return;
    for (const DomNode *prop : from->childrenNamed(QStringLiteral("property"))) {
        const QString name = prop->attribute(QStringLiteral("name"));
        if (name == QLatin1String("geometry")) {
            const DomNode *rect = prop->child(QStringLiteral("rect"));
            const DomNode *w = rect ? rect->child(QStringLiteral("width")) : nullptr;
            const DomNode *h = rect ? rect->child(QStringLiteral("height")) : nullptr;
            if (size && w && h && w->text.toInt() > 0 && h->text.toInt() > 0)
                *size = QSize(w->text.toInt(), h->text.toInt());
            continue;
        }
        widget.children.removeIf([&](const DomPtr &c) {
            return c->tag == QLatin1String("property") && c->attribute(QStringLiteral("name")) == name;
        });
        widget.children.append(std::make_shared<DomNode>(*prop));
    }
}

inline DomNode *findParent(DomNode &root, const DomNode *node) {
    for (const auto &c : root.children) {
        if (c.get() == node)
            return &root;
        if (DomNode *p = findParent(*c, node))
            return p;
    }
    return nullptr;
}

inline DomPtr sharedIn(const DomPtr &root, const DomNode *node) {
    for (const auto &c : root->children) {
        if (c.get() == node)
            return c;
        if (DomPtr found = sharedIn(c, node))
            return found;
    }
    return nullptr;
}

inline int propertyIndex(const DomNode &widget, const QString &name) {
    for (int i = 0; i < widget.children.size(); ++i) {
        const DomNode &c = *widget.children.at(i);
        if (c.tag == QLatin1String("property") && c.attribute(QStringLiteral("name")) == name)
            return i;
    }
    return -1;
}

// Properties come first among the children of a widget, then the attributes, the layout and the widgets.
inline int propertyInsertPosition(const DomNode &widget) {
    int i = 0;
    while (i < widget.children.size() && widget.children.at(i)->tag == QLatin1String("property"))
        ++i;
    return i;
}

inline DomPtr rectElement(const QString &name, const QRect &r) {
    auto p = std::make_shared<DomNode>();
    p->tag = QStringLiteral("property");
    p->setAttribute(QStringLiteral("name"), name);
    DomNode *rect = p->append(QStringLiteral("rect"));
    rect->append(QStringLiteral("x"), QString::number(r.x()));
    rect->append(QStringLiteral("y"), QString::number(r.y()));
    rect->append(QStringLiteral("width"), QString::number(r.width()));
    rect->append(QStringLiteral("height"), QString::number(r.height()));
    return p;
}

inline QRect geometryOf(const DomNode &widget) {
    const int i = propertyIndex(widget, QStringLiteral("geometry"));
    if (i < 0)
        return {};
    const DomValue v = readValue(*widget.children.at(i));
    return QRect(int(v.x), int(v.y), int(v.w), int(v.h));
}

inline void collectNames(const DomNode &n, QSet<QString> &names) {
    static const QSet<QString> tags{QStringLiteral("widget"),      QStringLiteral("layout"),
                                    QStringLiteral("action"),      QStringLiteral("actiongroup"),
                                    QStringLiteral("buttongroup"), QStringLiteral("spacer")};
    if (tags.contains(n.tag) && n.hasAttribute(QStringLiteral("name")))
        names.insert(n.attribute(QStringLiteral("name")));
    for (const auto &c : n.children)
        collectNames(*c, names);
}

inline void collectWidgetNodes(const DomNode &n, QList<const DomNode *> &out) {
    if (n.tag == QLatin1String("widget"))
        out.append(&n);
    for (const auto &c : n.children)
        collectWidgetNodes(*c, out);
}

inline QString defaultText(const QString &className) {
    static const QHash<QString, QString> texts{
        {QStringLiteral("QPushButton"), QStringLiteral("PushButton")},
        {QStringLiteral("QToolButton"), QStringLiteral("...")},
        {QStringLiteral("QLabel"), QStringLiteral("TextLabel")},
        {QStringLiteral("QCheckBox"), QStringLiteral("CheckBox")},
        {QStringLiteral("QRadioButton"), QStringLiteral("RadioButton")},
        {QStringLiteral("QGroupBox"), QStringLiteral("GroupBox")},
        {QStringLiteral("QCommandLinkButton"), QStringLiteral("CommandLinkButton")}};
    return texts.value(className);
}

inline QSize initialSize(const QString &className, const QString &text) {
    UiBuilder builder;
    std::unique_ptr<QWidget> w(builder.createWidget(className, nullptr, QString()));
    if (!w)
        return QSize(100, 30);
    if (!text.isEmpty())
        w->setProperty("text", text);
    if (auto *box = qobject_cast<QGroupBox *>(w.get()))
        box->setTitle(text);
    QSize hint = w->sizeHint();
    static const QSet<QString> containers{QStringLiteral("QWidget"),        QStringLiteral("QFrame"),
                                          QStringLiteral("QGroupBox"),      QStringLiteral("QTabWidget"),
                                          QStringLiteral("QStackedWidget"), QStringLiteral("QToolBox"),
                                          QStringLiteral("QScrollArea"),    QStringLiteral("QMdiArea")};
    if (!hint.isValid() || hint.width() < 20 || hint.height() < 20)
        hint = hint.expandedTo(QSize(100, 100));
    else if (containers.contains(className))
        hint = hint.expandedTo(QSize(100, 80));
    return hint;
}

inline int snapValue(int v, int grid) {
    if (grid <= 1)
        return v;
    return int(std::lround(double(v) / grid)) * grid;
}

inline bool valuesEqual(const QMetaProperty &p, const QVariant &a, const QVariant &b) {
    if (a == b)
        return true;
    if (p.isEnumType() || p.isFlagType())
        return a.toInt() == b.toInt();
    return a.metaType() != b.metaType() && a.toString() == b.toString();
}

} // namespace QtDesignerPrivate
