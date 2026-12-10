// MIT License - see LICENSE
#include "propertysheet_p.h"

#include "uibuilder_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qset.h>
#include <QtGui/qcolor.h>
#include <QtWidgets/qsizepolicy.h>
#include <QtWidgets/qwidget.h>

#include <memory>

using namespace QtUiPrivate;

namespace QtDesignerPrivate {

namespace {

bool isScalar(int type) {
    switch (type) {
    case QMetaType::Bool:
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
    case QMetaType::Double:
    case QMetaType::QString:
    case QMetaType::QSize:
    case QMetaType::QRect:
    case QMetaType::QPoint:
    case QMetaType::QStringList:
    case QMetaType::QColor:
        return true;
    default:
        return false;
    }
}

DomPtr element(const QString &tag, const QString &text = QString()) {
    auto n = std::make_shared<DomNode>();
    n->tag = tag;
    n->text = text;
    return n;
}

void numberChild(DomNode &parent, const char *tag, qlonglong value) {
    parent.append(QString::fromLatin1(tag), QString::number(value));
}

const char *policyName(int policy) {
    switch (policy) {
    case QSizePolicy::Fixed:
        return "Fixed";
    case QSizePolicy::Minimum:
        return "Minimum";
    case QSizePolicy::Maximum:
        return "Maximum";
    case QSizePolicy::Preferred:
        return "Preferred";
    case QSizePolicy::MinimumExpanding:
        return "MinimumExpanding";
    case QSizePolicy::Expanding:
        return "Expanding";
    default:
        return "Ignored";
    }
}

struct Defaults {
    QHash<QString, std::shared_ptr<QWidget>> widgets;
    ~Defaults() = default;
};

Defaults &defaults() {
    static Defaults *d = [] {
        auto *created = new Defaults;
        // The widgets must go before the application does.
        QObject::connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, QCoreApplication::instance(),
                         [created] { created->widgets.clear(); });
        return created;
    }();
    return *d;
}

} // namespace

bool isEditableType(const QMetaProperty &property) {
    if (property.isEnumType() || property.isFlagType())
        return true;
    return isScalar(property.metaType().id()) || property.metaType().id() == qMetaTypeId<QSizePolicy>();
}

QList<PropertyInfo> propertiesOf(const QObject *object) {
    QList<PropertyInfo> result;
    const QMetaObject *mo = object->metaObject();
    // Walk from the object's class to the base, then reverse so that the base classes come first.
    QList<const QMetaObject *> chain;
    for (const QMetaObject *m = mo; m; m = m->superClass())
        chain.prepend(m);
    for (const QMetaObject *m : chain) {
        for (int i = m->propertyOffset(); i < m->propertyCount(); ++i) {
            const QMetaProperty p = m->property(i);
            if (!p.isWritable() || !p.isDesignable(object))
                continue;
            PropertyInfo info;
            info.name = QString::fromLatin1(p.name());
            info.group = QString::fromLatin1(m->className());
            info.meta = p;
            info.editable = isEditableType(p);
            result.append(info);
        }
    }
    return result;
}

QVariant defaultValue(const QString &className, const QString &name) {
    auto &d = defaults();
    auto it = d.widgets.find(className);
    if (it == d.widgets.end()) {
        UiBuilder builder;
        QWidget *w = builder.createWidget(className, nullptr, QString());
        if (!w)
            return {};
        it = d.widgets.insert(className, std::shared_ptr<QWidget>(w));
    }
    return it.value()->property(name.toUtf8().constData());
}

QString enumText(const QMetaProperty &property, const QVariant &value) {
    const QMetaEnum e = property.enumerator();
    const QString scope = QString::fromLatin1(e.scope());
    const QString type = QString::fromLatin1(e.name());
    const QString prefix =
        scope.isEmpty() ? type + QStringLiteral("::") : scope + QStringLiteral("::") + type + QStringLiteral("::");
    if (property.isFlagType()) {
        const QString keys = QString::fromLatin1(e.valueToKeys(value.toInt()));
        QStringList out;
        for (const QString &k : keys.split(QLatin1Char('|'), Qt::SkipEmptyParts))
            out << prefix + k;
        return out.join(QLatin1Char('|'));
    }
    return prefix + QString::fromLatin1(e.valueToKey(value.toInt()));
}

DomPtr propertyElement(const QMetaProperty &property, const QVariant &value, const DomNode *previous) {
    auto p = element(QStringLiteral("property"));
    p->setAttribute(QStringLiteral("name"), QString::fromLatin1(property.name()));
    const int type = property.metaType().id();
    if (property.isFlagType()) {
        p->children.append(element(QStringLiteral("set"), enumText(property, value)));
    } else if (property.isEnumType()) {
        p->children.append(element(QStringLiteral("enum"), enumText(property, value)));
    } else if (type == QMetaType::Bool) {
        p->children.append(
            element(QStringLiteral("bool"), value.toBool() ? QStringLiteral("true") : QStringLiteral("false")));
    } else if (type == QMetaType::Int) {
        p->children.append(element(QStringLiteral("number"), QString::number(value.toInt())));
    } else if (type == QMetaType::UInt) {
        p->children.append(element(QStringLiteral("uint"), QString::number(value.toUInt())));
    } else if (type == QMetaType::LongLong) {
        p->children.append(element(QStringLiteral("longlong"), QString::number(value.toLongLong())));
    } else if (type == QMetaType::ULongLong) {
        p->children.append(element(QStringLiteral("ulonglong"), QString::number(value.toULongLong())));
    } else if (type == QMetaType::Double) {
        p->children.append(element(QStringLiteral("double"), QString::number(value.toDouble(), 'g', 15)));
    } else if (type == QMetaType::QString) {
        auto s = element(QStringLiteral("string"), value.toString());
        if (previous)
            if (const DomNode *old = previous->child(QStringLiteral("string"))) {
                for (const auto &a : old->attributes)
                    s->setAttribute(a.first, a.second);
            }
        p->children.append(s);
    } else if (type == QMetaType::QStringList) {
        auto list = element(QStringLiteral("stringlist"));
        for (const QString &s : value.toStringList())
            list->append(QStringLiteral("string"), s);
        p->children.append(list);
    } else if (type == QMetaType::QSize) {
        auto s = element(QStringLiteral("size"));
        numberChild(*s, "width", value.toSize().width());
        numberChild(*s, "height", value.toSize().height());
        p->children.append(s);
    } else if (type == QMetaType::QPoint) {
        auto s = element(QStringLiteral("point"));
        numberChild(*s, "x", value.toPoint().x());
        numberChild(*s, "y", value.toPoint().y());
        p->children.append(s);
    } else if (type == QMetaType::QRect) {
        const QRect r = value.toRect();
        auto s = element(QStringLiteral("rect"));
        numberChild(*s, "x", r.x());
        numberChild(*s, "y", r.y());
        numberChild(*s, "width", r.width());
        numberChild(*s, "height", r.height());
        p->children.append(s);
    } else if (type == QMetaType::QColor) {
        const QColor c = value.value<QColor>();
        auto s = element(QStringLiteral("color"));
        if (c.alpha() != 255)
            s->setAttribute(QStringLiteral("alpha"), QString::number(c.alpha()));
        numberChild(*s, "red", c.red());
        numberChild(*s, "green", c.green());
        numberChild(*s, "blue", c.blue());
        p->children.append(s);
    } else if (type == qMetaTypeId<QSizePolicy>()) {
        const auto sp = value.value<QSizePolicy>();
        auto s = element(QStringLiteral("sizepolicy"));
        s->setAttribute(QStringLiteral("hsizetype"), QString::fromLatin1(policyName(sp.horizontalPolicy())));
        s->setAttribute(QStringLiteral("vsizetype"), QString::fromLatin1(policyName(sp.verticalPolicy())));
        numberChild(*s, "horstretch", sp.horizontalStretch());
        numberChild(*s, "verstretch", sp.verticalStretch());
        p->children.append(s);
    } else {
        return nullptr;
    }
    return p;
}

QString uniqueName(const QString &className, const QSet<QString> &used) {
    QString base = className;
    if (base.size() > 1 && base.at(0) == QLatin1Char('Q') && base.at(1).isUpper())
        base.remove(0, 1);
    if (!base.isEmpty())
        base[0] = base.at(0).toLower();
    if (!used.contains(base))
        return base;
    for (int n = 2;; ++n) {
        const QString candidate = base + QLatin1Char('_') + QString::number(n);
        if (!used.contains(candidate))
            return candidate;
    }
}

} // namespace QtDesignerPrivate
