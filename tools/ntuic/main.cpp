// MIT License - see LICENSE
//
// ntuic: the user interface compiler of Nt. It reads a Qt Widgets Designer form (.ui, version 4.0) and writes a C++
// header with the class Ui::<Class> that builds the form: setupUi() and retranslateUi(), as Qt's uic does. The
// command line is that of uic that CMake's AUTOUIC uses: -o file, -tr function, --include header, --postfix text,
// --no-autoconnection, -g cpp, -h, -v.
//
// It reads the form with the tree of src/uitools/ui_dom_p.h and writes what src/uitools/uibuilder.cpp builds at run
// time, so that a form behaves the same compiled and loaded.

#include "ui_dom_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qmap.h>
#include <QtCore/qset.h>
#include <QtCore/qtextstream.h>

#include <cstdio>
#include <functional>

using namespace QtUiPrivate;

namespace {

QString childText(const DomNode &node, const char *name) {
    const DomNode *c = node.child(QLatin1String(name));
    return c ? c->text.trimmed() : QString();
}

QString stripScope(const QString &key) {
    const qsizetype colon = key.lastIndexOf(QLatin1String("::"));
    return colon < 0 ? key : key.mid(colon + 2);
}

// A C++ string literal for the UTF-8 bytes of `s`, with everything but printable ASCII as octal escapes.
QString literal(const QString &s) {
    const QByteArray bytes = s.toUtf8();
    QString out = QStringLiteral("\"");
    bool lastOctal = false;
    for (const char ch : bytes) {
        const auto c = static_cast<unsigned char>(ch);
        if (c == '"' || c == '\\') {
            out += QLatin1Char('\\');
            out += QChar(c);
            lastOctal = false;
        } else if (c == '\n') {
            out += QStringLiteral("\\n");
            lastOctal = false;
        } else if (c == '\r') {
            out += QStringLiteral("\\r");
            lastOctal = false;
        } else if (c == '\t') {
            out += QStringLiteral("\\t");
            lastOctal = false;
        } else if (c < 0x20 || c >= 0x7f || (lastOctal && c >= '0' && c <= '9')) {
            out += QStringLiteral("\\%1").arg(c, 3, 8, QLatin1Char('0'));
            lastOctal = true;
        } else {
            out += QChar(c);
            lastOctal = false;
        }
    }
    return out + QLatin1Char('"');
}

QString capitalized(QString s) {
    if (!s.isEmpty())
        s[0] = s.at(0).toUpper();
    return s;
}

// The header that declares a class of Nt Widgets, Nt GUI or Nt Core, for the classes of the widget box.
QString headerOf(const QString &cls) {
    static const QMap<QString, QString> special = {
        {QStringLiteral("QVBoxLayout"), QStringLiteral("QtWidgets/qboxlayout.h")},
        {QStringLiteral("QHBoxLayout"), QStringLiteral("QtWidgets/qboxlayout.h")},
        {QStringLiteral("QDateEdit"), QStringLiteral("QtWidgets/qdatetimeedit.h")},
        {QStringLiteral("QTimeEdit"), QStringLiteral("QtWidgets/qdatetimeedit.h")},
        {QStringLiteral("QDoubleSpinBox"), QStringLiteral("QtWidgets/qspinbox.h")},
        {QStringLiteral("QSpacerItem"), QStringLiteral("QtWidgets/qlayoutitem.h")},
        {QStringLiteral("QAction"), QStringLiteral("QtGui/qaction.h")},
        {QStringLiteral("QActionGroup"), QStringLiteral("QtGui/qactiongroup.h")},
        {QStringLiteral("QKeySequence"), QStringLiteral("QtGui/qkeysequence.h")},
    };
    const auto it = special.constFind(cls);
    if (it != special.cend())
        return it.value();
    return QStringLiteral("QtWidgets/") + cls.toLower() + QStringLiteral(".h");
}

struct Member {
    QString cls;
    QString name;
};

class Generator {
public:
    Generator(const DomNode &ui, QString tr, bool autoconnect) : m_ui(ui), m_tr(std::move(tr)), m_auto(autoconnect) {}

    QString run(const QString &fileName, const QString &postfix, const QStringList &extraIncludes, QString *error);

private:
    // Names and classes
    QString unique(const QString &base);
    QString identifier(const QString &name, const QString &fallback);
    QString translate(const DomValue &v) const;
    QString baseClass(const QString &cls) const;
    void use(const QString &cls);

    // Values
    QString expr(const DomNode &element, QStringList &pre, const QString &owner, const QString &property);
    QString value(const DomNode &property, const QString &owner, QStringList &pre, bool *translatable = nullptr);

    // Walking the form
    void widget(const DomNode &node, const QString &parentVar, const QString &parentCls, bool root,
                const DomNode *parentNode);
    void layout(const DomNode &node, const QString &parentExpr, const QString &parentWidget, bool topOfWidget);
    void layoutItems(const DomNode &node, const QString &layoutVar, const QString &layoutCls, const QString &widgetVar);
    void actions(const DomNode &node, const QString &parentVar);
    void properties(const DomNode &node, const QString &var, const QString &cls, bool deferCurrent, bool isLayout);
    void setProperty(const DomNode &property, const QString &var, const QString &cls, bool isLayout);
    void container(const QString &parentVar, const QString &parentCls, const QString &childVar, const QString &childCls,
                   const DomNode &childNode);
    void items(const DomNode &node, const QString &var, const QString &cls);
    QString attributeText(const DomNode &node, const char *name, QStringList &pre, bool *translated,
                          bool *found = nullptr);

    void line(const QString &text) { m_setup << QStringLiteral("        ") + text; }
    void retr(const QString &text) { m_retr << QStringLiteral("        ") + text; }

    const DomNode &m_ui;
    QString m_tr;
    bool m_auto;
    QString m_formClass;
    QString m_rootVar;
    QString m_rootCls;
    QList<Member> m_members;
    QSet<QString> m_names;
    QSet<QString> m_includes;
    QMap<QString, QString> m_extends;
    QMap<QString, QString> m_headers;
    QMap<QString, QString> m_classOf;  // object name -> class
    QMap<QString, QString> m_variable; // object name -> variable
    QMap<QString, QString> m_buttonGroups;
    QStringList m_setup;
    QStringList m_retr;
    QStringList m_after; // statements after the whole form: buddies, button groups, tab order, connections
    int m_temp = 0;
    QString m_error;
};

QString Generator::unique(const QString &base) {
    QString name = base;
    for (int i = 1; m_names.contains(name); ++i)
        name = base + QString::number(i);
    m_names.insert(name);
    return name;
}

QString Generator::identifier(const QString &name, const QString &fallback) {
    QString id;
    for (const QChar c : name)
        id += (c.isLetterOrNumber() || c == QLatin1Char('_')) ? c : QLatin1Char('_');
    if (id.isEmpty() || id.at(0).isDigit())
        id = fallback + id;
    return unique(id);
}

QString Generator::baseClass(const QString &cls) const {
    QString base = cls;
    while (m_extends.contains(base))
        base = m_extends.value(base);
    return base;
}

void Generator::use(const QString &cls) {
    if (m_headers.contains(cls)) {
        m_includes.insert(m_headers.value(cls));
        return;
    }
    if (m_extends.contains(cls))
        use(m_extends.value(cls));
    else
        m_includes.insert(QStringLiteral("<") + headerOf(cls) + QStringLiteral(">"));
}

QString Generator::translate(const DomValue &v) const {
    if (v.notr)
        return QStringLiteral("QString::fromUtf8(") + literal(v.text) + QLatin1Char(')');
    return QStringLiteral("%1(%2, %3, %4)")
        .arg(m_tr, literal(m_formClass), literal(v.text),
             v.comment.isEmpty() ? QStringLiteral("nullptr") : literal(v.comment));
}

// The C++ expression for a typed element. Statements it needs before it go to `pre`.
QString Generator::expr(const DomNode &n, QStringList &pre, const QString &owner, const QString &property) {
    Q_UNUSED(owner)
    Q_UNUSED(property)
    const QString &t = n.tag;
    const DomNode holder{QStringLiteral("property"), {}, {}, {std::make_shared<DomNode>(n)}};
    const DomValue v = readValue(holder);
    auto num = [](double d) {
        QString s = QString::number(d, 'g', 17);
        return s;
    };
    switch (v.kind) {
    case DomValue::String:
        return translate(v);
    case DomValue::Bool:
        return v.number != 0 ? QStringLiteral("true") : QStringLiteral("false");
    case DomValue::Number:
        if (t == QLatin1String("longlong"))
            return v.text + QStringLiteral("LL");
        if (t == QLatin1String("uint"))
            return v.text + QStringLiteral("u");
        if (t == QLatin1String("ulonglong"))
            return v.text + QStringLiteral("ULL");
        return v.text;
    case DomValue::Double:
        return num(v.number).contains(QLatin1Char('.')) || num(v.number).contains(QLatin1Char('e'))
                   ? num(v.number)
                   : num(v.number) + QStringLiteral(".0");
    case DomValue::Enum:
        return v.text;
    case DomValue::Set: {
        QStringList keys = v.text.split(QLatin1Char('|'), Qt::SkipEmptyParts);
        for (QString &k : keys)
            k = k.trimmed();
        return QStringLiteral("(") + keys.join(QLatin1String(" | ")) + QLatin1Char(')');
    }
    case DomValue::Rect:
        return QStringLiteral("%1(%2, %3, %4, %5)")
            .arg(t == QLatin1String("rectf") ? QStringLiteral("QRectF") : QStringLiteral("QRect"))
            .arg(t == QLatin1String("rectf") ? num(v.x) : QString::number(int(v.x)))
            .arg(t == QLatin1String("rectf") ? num(v.y) : QString::number(int(v.y)))
            .arg(t == QLatin1String("rectf") ? num(v.w) : QString::number(int(v.w)))
            .arg(t == QLatin1String("rectf") ? num(v.h) : QString::number(int(v.h)));
    case DomValue::Size:
        return QStringLiteral("%1(%2, %3)")
            .arg(t == QLatin1String("sizef") ? QStringLiteral("QSizeF") : QStringLiteral("QSize"))
            .arg(t == QLatin1String("sizef") ? num(v.w) : QString::number(int(v.w)))
            .arg(t == QLatin1String("sizef") ? num(v.h) : QString::number(int(v.h)));
    case DomValue::Point:
        return QStringLiteral("%1(%2, %3)")
            .arg(t == QLatin1String("pointf") ? QStringLiteral("QPointF") : QStringLiteral("QPoint"))
            .arg(t == QLatin1String("pointf") ? num(v.x) : QString::number(int(v.x)))
            .arg(t == QLatin1String("pointf") ? num(v.y) : QString::number(int(v.y)));
    case DomValue::Color:
        return v.a == 255 ? QStringLiteral("QColor(%1, %2, %3)").arg(v.r).arg(v.g).arg(v.b)
                          : QStringLiteral("QColor(%1, %2, %3, %4)").arg(v.r).arg(v.g).arg(v.b).arg(v.a);
    case DomValue::SizePolicy: {
        static const char *const names[] = {"Fixed",     "Minimum", "Maximum", "Preferred", "MinimumExpanding",
                                            "Expanding", "Ignored"};
        static const int values[] = {0, 1, 4, 5, 3, 7, 13};
        auto policy = [&](int value) {
            for (int i = 0; i < 7; ++i)
                if (values[i] == value)
                    return QStringLiteral("QSizePolicy::") + QLatin1String(names[i]);
            return QStringLiteral("QSizePolicy::Preferred");
        };
        const QString name = QStringLiteral("sizePolicy%1").arg(m_temp++);
        pre << QStringLiteral("QSizePolicy %1(%2, %3);").arg(name, policy(v.hsizetype), policy(v.vsizetype));
        pre << QStringLiteral("%1.setHorizontalStretch(%2);").arg(name).arg(v.horstretch);
        pre << QStringLiteral("%1.setVerticalStretch(%2);").arg(name).arg(v.verstretch);
        return name;
    }
    default:
        break;
    }
    auto text = [&](const char *name) { return childText(n, name); };
    if (t == QLatin1String("font")) {
        const QString name = QStringLiteral("font%1").arg(m_temp++);
        pre << QStringLiteral("QFont %1;").arg(name);
        if (n.child(QStringLiteral("family")))
            pre << QStringLiteral("%1.setFamily(QString::fromUtf8(%2));").arg(name, literal(text("family")));
        if (n.child(QStringLiteral("pointsize")))
            pre << QStringLiteral("%1.setPointSize(%2);").arg(name, text("pointsize"));
        if (n.child(QStringLiteral("pixelsize")))
            pre << QStringLiteral("%1.setPixelSize(%2);").arg(name, text("pixelsize"));
        if (n.child(QStringLiteral("weight")))
            pre << QStringLiteral("%1.setWeight(static_cast<QFont::Weight>(%2));").arg(name, text("weight"));
        for (const char *flag : {"bold", "italic", "underline"})
            if (n.child(QLatin1String(flag)))
                pre << QStringLiteral("%1.set%2(%3);").arg(name, capitalized(QLatin1String(flag)), text(flag));
        if (n.child(QStringLiteral("strikeout")))
            pre << QStringLiteral("%1.setStrikeOut(%2);").arg(name, text("strikeout"));
        return name;
    }
    if (t == QLatin1String("brush") || t == QLatin1String("palette")) {
        auto brush = [&](const DomNode &b) {
            const QString style = stripScope(b.attribute(QStringLiteral("brushstyle"), QStringLiteral("SolidPattern")));
            QString color = QStringLiteral("QColor()");
            if (const DomNode *c = b.child(QStringLiteral("color"))) {
                color = QStringLiteral("QColor(%1, %2, %3, %4)")
                            .arg(childText(*c, "red"), childText(*c, "green"), childText(*c, "blue"),
                                 c->hasAttribute(QStringLiteral("alpha")) ? c->attribute(QStringLiteral("alpha"))
                                                                          : QStringLiteral("255"));
            }
            return QStringLiteral("QBrush(%1, Qt::%2)").arg(color, style);
        };
        if (t == QLatin1String("brush"))
            return brush(n);
        const QString name = QStringLiteral("palette%1").arg(m_temp++);
        pre << QStringLiteral("QPalette %1;").arg(name);
        static const char *const roles[] = {
            "WindowText", "Button",      "Light",         "Midlight", "Dark",        "Mid",         "Text",
            "BrightText", "ButtonText",  "Base",          "Window",   "Shadow",      "Highlight",   "HighlightedText",
            "Link",       "LinkVisited", "AlternateBase", "NoRole",   "ToolTipBase", "ToolTipText", "PlaceholderText"};
        const struct {
            const char *tag;
            const char *group;
        } groups[] = {{"active", "Active"}, {"inactive", "Inactive"}, {"disabled", "Disabled"}};
        for (const auto &g : groups) {
            const DomNode *group = n.child(QLatin1String(g.tag));
            if (!group)
                continue;
            for (const DomNode *role : group->childrenNamed(QStringLiteral("colorrole"))) {
                const DomNode *b = role->child(QStringLiteral("brush"));
                const QString r = role->attribute(QStringLiteral("role"));
                bool known = false;
                for (const char *known_role : roles)
                    known = known || r == QLatin1String(known_role);
                if (b && known)
                    pre << QStringLiteral("%1.setBrush(QPalette::%2, QPalette::%3, %4);")
                               .arg(name, QLatin1String(g.group), r, brush(*b));
            }
        }
        return name;
    }
    if (t == QLatin1String("stringlist")) {
        QStringList parts;
        for (const DomNode *s : n.childrenNamed(QStringLiteral("string"))) {
            DomValue sv;
            sv.text = s->text;
            sv.notr = s->attribute(QStringLiteral("notr")) == QLatin1String("true");
            sv.comment = s->attribute(QStringLiteral("comment"));
            parts << translate(sv);
        }
        return parts.isEmpty() ? QStringLiteral("QStringList()")
                               : QStringLiteral("QStringList() << ") + parts.join(QLatin1String(" << "));
    }
    if (t == QLatin1String("url"))
        return QStringLiteral("QUrl(QString::fromUtf8(%1))").arg(literal(text("string")));
    if (t == QLatin1String("date"))
        return QStringLiteral("QDate(%1, %2, %3)").arg(text("year"), text("month"), text("day"));
    if (t == QLatin1String("time"))
        return QStringLiteral("QTime(%1, %2, %3)").arg(text("hour"), text("minute"), text("second"));
    if (t == QLatin1String("datetime"))
        return QStringLiteral("QDateTime(QDate(%1, %2, %3), QTime(%4, %5, %6))")
            .arg(text("year"), text("month"), text("day"), text("hour"), text("minute"), text("second"));
    if (t == QLatin1String("char"))
        return QStringLiteral("QChar(%1)").arg(text("unicode"));
    if (t == QLatin1String("cursor"))
        return QStringLiteral("QCursor(static_cast<Qt::CursorShape>(%1))").arg(n.text.trimmed());
    if (t == QLatin1String("cursorShape"))
        return QStringLiteral("QCursor(%1)").arg(n.text.trimmed());
    if (t == QLatin1String("pixmap"))
        return QStringLiteral("QPixmap(QString::fromUtf8(%1))").arg(literal(n.text.trimmed()));
    if (t == QLatin1String("iconset")) {
        const QString name = QStringLiteral("icon%1").arg(m_temp++);
        if (n.hasAttribute(QStringLiteral("theme")))
            pre << QStringLiteral("QIcon %1 = QIcon::fromTheme(QString::fromUtf8(%2));")
                       .arg(name, literal(n.attribute(QStringLiteral("theme"))));
        else
            pre << QStringLiteral("QIcon %1;").arg(name);
        static const struct {
            const char *tag;
            const char *mode;
            const char *state;
        } files[] = {{"normaloff", "Normal", "Off"},     {"normalon", "Normal", "On"},
                     {"disabledoff", "Disabled", "Off"}, {"disabledon", "Disabled", "On"},
                     {"activeoff", "Active", "Off"},     {"activeon", "Active", "On"},
                     {"selectedoff", "Selected", "Off"}, {"selectedon", "Selected", "On"}};
        const bool themed = n.hasAttribute(QStringLiteral("theme"));
        for (const auto &f : files) {
            const DomNode *c = n.child(QLatin1String(f.tag));
            if (!c || c->text.trimmed().isEmpty())
                continue;
            if (themed && QLatin1String(f.mode) == QLatin1String("Normal") &&
                QLatin1String(f.state) == QLatin1String("Off"))
                continue;
            pre << QStringLiteral("%1.addFile(QString::fromUtf8(%2), QSize(), QIcon::%3, QIcon::%4);")
                       .arg(name, literal(c->text.trimmed()), QLatin1String(f.mode), QLatin1String(f.state));
        }
        return name;
    }
    if (t == QLatin1String("locale"))
        return QStringLiteral("QLocale()");
    return QStringLiteral("QVariant()");
}

// The expression of a <property>, with statements for it in `pre`. *translatable says whether it is a string that
// goes to retranslateUi().
QString Generator::value(const DomNode &property, const QString &owner, QStringList &pre, bool *translatable) {
    if (translatable)
        *translatable = false;
    if (property.children.isEmpty())
        return QString();
    const DomNode &e = *property.children.first();
    const QString name = property.attribute(QStringLiteral("name"));
    if (e.tag == QLatin1String("string") && e.attribute(QStringLiteral("notr")) != QLatin1String("true") &&
        translatable)
        *translatable = true;
    return expr(e, pre, owner, name);
}

void Generator::setProperty(const DomNode &property, const QString &var, const QString &cls, bool isLayout) {
    const QString name = property.attribute(QStringLiteral("name"));
    if (property.children.isEmpty())
        return;
    const DomNode &e = *property.children.first();
    QStringList pre;
    bool translatable = false;
    QString v = value(property, var, pre, &translatable);
    const bool stdset = property.attribute(QStringLiteral("stdset")) != QLatin1String("0");
    // A label's buddy is set once everything exists.
    if (name == QLatin1String("buddy") &&
        (cls == QLatin1String("QLabel") || baseClass(cls) == QLatin1String("QLabel"))) {
        m_after << QStringLiteral("        %1->setBuddy(%2);")
                       .arg(var, m_variable.value(e.text.trimmed(), e.text.trimmed()));
        return;
    }
    QString statement;
    if (!stdset) {
        statement = QStringLiteral("%1->setProperty(%2, QVariant::fromValue(%3));").arg(var, literal(name), v);
    } else if (isLayout && (name == QLatin1String("leftMargin") || name == QLatin1String("topMargin") ||
                            name == QLatin1String("rightMargin") || name == QLatin1String("bottomMargin"))) {
        return; // done together, by layout()
    } else if (name == QLatin1String("shortcut")) {
        statement = QStringLiteral("%1->setShortcut(QKeySequence(%2));").arg(var, v);
    } else if (e.tag == QLatin1String("set") || e.tag == QLatin1String("enum")) {
        statement = QStringLiteral("%1->set%2(%3);").arg(var, capitalized(name), v);
    } else if (e.tag == QLatin1String("pixmap") && name == QLatin1String("windowIcon")) {
        statement = QStringLiteral("%1->setWindowIcon(QIcon(%2));").arg(var, v);
    } else if (e.tag == QLatin1String("cstring")) {
        statement = QStringLiteral("%1->set%2(%3);").arg(var, capitalized(name), v);
    } else {
        statement = QStringLiteral("%1->set%2(%3);").arg(var, capitalized(name), v);
    }
    QStringList &sink = translatable ? m_retr : m_setup;
    for (const QString &p : pre)
        sink << QStringLiteral("        ") + p;
    sink << QStringLiteral("        ") + statement;
}

void Generator::properties(const DomNode &node, const QString &var, const QString &cls, bool deferCurrent,
                           bool isLayout) {
    for (const DomNode *p : node.childrenNamed(QStringLiteral("property"))) {
        const QString name = p->attribute(QStringLiteral("name"));
        if (deferCurrent && (name == QLatin1String("currentIndex") || name == QLatin1String("currentRow")))
            continue;
        setProperty(*p, var, cls, isLayout);
    }
}

QString Generator::attributeText(const DomNode &node, const char *name, QStringList &pre, bool *translated,
                                 bool *found) {
    for (const DomNode *a : node.childrenNamed(QStringLiteral("attribute"))) {
        if (a->attribute(QStringLiteral("name")) != QLatin1String(name))
            continue;
        if (found)
            *found = true;
        if (a->children.isEmpty())
            return QString();
        const DomNode &e = *a->children.first();
        if (translated)
            *translated =
                e.tag == QLatin1String("string") && e.attribute(QStringLiteral("notr")) != QLatin1String("true");
        if (e.tag == QLatin1String("string") || e.tag == QLatin1String("iconset"))
            return expr(e, pre, QString(), QString());
        return e.text.trimmed();
    }
    if (found)
        *found = false;
    return QString();
}

void Generator::actions(const DomNode &node, const QString &parentVar) {
    const QString name = node.attribute(QStringLiteral("name"));
    if (node.tag == QLatin1String("actiongroup")) {
        const QString var = identifier(name, QStringLiteral("actionGroup"));
        m_members.append({QStringLiteral("QActionGroup"), var});
        m_variable.insert(name, var);
        m_classOf.insert(name, QStringLiteral("QActionGroup"));
        use(QStringLiteral("QActionGroup"));
        line(QStringLiteral("%1 = new QActionGroup(%2);").arg(var, parentVar));
        line(QStringLiteral("%1->setObjectName(QString::fromUtf8(%2));").arg(var, literal(name)));
        properties(node, var, QStringLiteral("QActionGroup"), false, false);
        for (const DomNode *a : node.childrenNamed(QStringLiteral("action"))) {
            actions(*a, parentVar);
            line(QStringLiteral("%1->setActionGroup(%2);")
                     .arg(m_variable.value(a->attribute(QStringLiteral("name"))), var));
        }
        return;
    }
    const QString var = identifier(name, QStringLiteral("action"));
    m_members.append({QStringLiteral("QAction"), var});
    m_variable.insert(name, var);
    m_classOf.insert(name, QStringLiteral("QAction"));
    use(QStringLiteral("QAction"));
    line(QStringLiteral("%1 = new QAction(%2);").arg(var, parentVar));
    line(QStringLiteral("%1->setObjectName(QString::fromUtf8(%2));").arg(var, literal(name)));
    properties(node, var, QStringLiteral("QAction"), false, false);
}

void Generator::container(const QString &p, const QString &pcls, const QString &c, const QString &ccls,
                          const DomNode &childNode) {
    const QString pb = baseClass(pcls), cb = baseClass(ccls);
    QStringList pre;
    auto area = [&](const char *attribute, const QString &fallback, const QString &enumName) {
        bool found = false;
        QStringList scratch;
        const QString a = attributeText(childNode, attribute, scratch, nullptr, &found);
        if (!found)
            return fallback;
        bool ok = false;
        a.toInt(&ok);
        if (ok)
            return QStringLiteral("static_cast<Qt::%1>(%2)").arg(enumName, a);
        return a.startsWith(QLatin1String("Qt::")) ? a : QStringLiteral("Qt::") + a;
    };
    if (pb == QLatin1String("QMainWindow")) {
        if (cb == QLatin1String("QMenuBar"))
            line(QStringLiteral("%1->setMenuBar(%2);").arg(p, c));
        else if (cb == QLatin1String("QStatusBar"))
            line(QStringLiteral("%1->setStatusBar(%2);").arg(p, c));
        else if (cb == QLatin1String("QToolBar")) {
            const QString a = area("toolBarArea", QStringLiteral("Qt::TopToolBarArea"), QStringLiteral("ToolBarArea"));
            QStringList scratch;
            if (attributeText(childNode, "toolBarBreak", scratch, nullptr) == QLatin1String("true"))
                line(QStringLiteral("%1->addToolBarBreak(%2);").arg(p, a));
            line(QStringLiteral("%1->addToolBar(%2, %3);").arg(p, a, c));
        } else if (cb == QLatin1String("QDockWidget"))
            line(QStringLiteral("%1->addDockWidget(%2, %3);")
                     .arg(p,
                          area("dockWidgetArea", QStringLiteral("Qt::LeftDockWidgetArea"),
                               QStringLiteral("DockWidgetArea")),
                          c));
        else
            line(QStringLiteral("%1->setCentralWidget(%2);").arg(p, c));
    } else if (pb == QLatin1String("QTabWidget")) {
        bool translated = false;
        QStringList scratch;
        const QString title = attributeText(childNode, "title", scratch, &translated);
        QStringList iconPre;
        QString icon = attributeText(childNode, "icon", iconPre, nullptr);
        for (const QString &s : iconPre)
            line(s);
        line(QStringLiteral("%1->addTab(%2, %3, QString());")
                 .arg(p, c, icon.isEmpty() ? QStringLiteral("QIcon()") : icon));
        if (!title.isEmpty())
            retr(QStringLiteral("%1->setTabText(%1->indexOf(%2), %3);").arg(p, c, title));
        for (const auto &pair :
             {std::make_pair("toolTip", "setTabToolTip"), std::make_pair("whatsThis", "setTabWhatsThis")}) {
            QStringList s2;
            bool tr2 = false, found = false;
            const QString text = attributeText(childNode, pair.first, s2, &tr2, &found);
            if (found && !text.isEmpty())
                retr(QStringLiteral("%1->%2(%1->indexOf(%3), %4);").arg(p, QLatin1String(pair.second), c, text));
        }
    } else if (pb == QLatin1String("QToolBox")) {
        QStringList scratch;
        bool translated = false;
        const QString label = attributeText(childNode, "label", scratch, &translated);
        line(QStringLiteral("%1->addItem(%2, QString());").arg(p, c));
        if (!label.isEmpty())
            retr(QStringLiteral("%1->setItemText(%1->indexOf(%2), %3);").arg(p, c, label));
        QStringList s2;
        bool tr2 = false, found = false;
        const QString tip = attributeText(childNode, "toolTip", s2, &tr2, &found);
        if (found && !tip.isEmpty())
            retr(QStringLiteral("%1->setItemToolTip(%1->indexOf(%2), %3);").arg(p, c, tip));
    } else if (pb == QLatin1String("QStackedWidget") || pb == QLatin1String("QSplitter")) {
        line(QStringLiteral("%1->addWidget(%2);").arg(p, c));
    } else if (pb == QLatin1String("QScrollArea") || pb == QLatin1String("QDockWidget")) {
        line(QStringLiteral("%1->setWidget(%2);").arg(p, c));
    } else if (pb == QLatin1String("QMdiArea")) {
        line(QStringLiteral("%1->addSubWindow(%2);").arg(p, c));
    } else if (pb == QLatin1String("QToolBar")) {
        line(QStringLiteral("%1->addWidget(%2);").arg(p, c));
    }
}

void Generator::items(const DomNode &node, const QString &var, const QString &cls) {
    const QString base = baseClass(cls);
    auto itemProperty = [&](const DomNode &item, const char *property, int column, QStringList &pre,
                            bool *translatable) -> QString {
        int occurrence = 0;
        for (const DomNode *p : item.childrenNamed(QStringLiteral("property"))) {
            if (p->attribute(QStringLiteral("name")) != QLatin1String(property))
                continue;
            const int thisColumn =
                p->hasAttribute(QStringLiteral("column")) ? p->attribute(QStringLiteral("column")).toInt() : occurrence;
            ++occurrence;
            if (column >= 0 && thisColumn != column)
                continue;
            return value(*p, var, pre, translatable);
        }
        return QString();
    };
    if (base == QLatin1String("QComboBox")) {
        int i = 0;
        for (const DomNode *item : node.childrenNamed(QStringLiteral("item"))) {
            QStringList pre;
            bool tr = false;
            const QString text = itemProperty(*item, "text", -1, pre, &tr);
            QStringList iconPre;
            const QString icon = itemProperty(*item, "icon", -1, iconPre, nullptr);
            for (const QString &s : iconPre)
                line(s);
            line(icon.isEmpty() ? QStringLiteral("%1->addItem(QString());").arg(var)
                                : QStringLiteral("%1->addItem(%2, QString());").arg(var, icon));
            if (!text.isEmpty())
                retr(QStringLiteral("%1->setItemText(%2, %3);").arg(var).arg(i).arg(text));
            ++i;
        }
    } else if (base == QLatin1String("QListWidget")) {
        int i = 0;
        for (const DomNode *item : node.childrenNamed(QStringLiteral("item"))) {
            const QString it = QStringLiteral("__qlistwidgetitem%1").arg(m_temp++);
            line(QStringLiteral("[[maybe_unused]] QListWidgetItem *%1 = new QListWidgetItem(%2);").arg(it, var));
            for (const auto &entry :
                 {std::make_pair("text", "setText"), std::make_pair("toolTip", "setToolTip"),
                  std::make_pair("whatsThis", "setWhatsThis"), std::make_pair("statusTip", "setStatusTip"),
                  std::make_pair("icon", "setIcon"), std::make_pair("font", "setFont")}) {
                QStringList pre;
                bool tr = false;
                const QString v = itemProperty(*item, entry.first, -1, pre, &tr);
                if (v.isEmpty())
                    continue;
                QStringList &sink = tr ? m_retr : m_setup;
                for (const QString &s : pre)
                    sink << QStringLiteral("        ") + s;
                sink << QStringLiteral("        ") +
                            (tr ? QStringLiteral("%1->item(%2)->%3(%4);")
                                      .arg(var)
                                      .arg(i)
                                      .arg(QLatin1String(entry.second), v)
                                : QStringLiteral("%1->%2(%3);").arg(it, QLatin1String(entry.second), v));
            }
            ++i;
        }
    } else if (base == QLatin1String("QTreeWidget")) {
        const auto columns = node.childrenNamed(QStringLiteral("column"));
        line(QStringLiteral("%1->setColumnCount(%2);").arg(var).arg(columns.size()));
        line(QStringLiteral("QTreeWidgetItem *%1header = new QTreeWidgetItem();").arg(var));
        for (int c = 0; c < int(columns.size()); ++c) {
            QStringList pre;
            bool tr = false;
            const QString text = itemProperty(*columns.at(c), "text", -1, pre, &tr);
            if (!text.isEmpty())
                retr(QStringLiteral("%1->headerItem()->setText(%2, %3);").arg(var).arg(c).arg(text));
        }
        line(QStringLiteral("%1->setHeaderItem(%2header);").arg(var, var));
        std::function<void(const DomNode &, const QString &, const QString &)> add =
            [&](const DomNode &parentNode, const QString &parentExpr, const QString &accessor) {
                int index = 0;
                for (const DomNode *item : parentNode.childrenNamed(QStringLiteral("item"))) {
                    const QString it = QStringLiteral("__qtreewidgetitem%1").arg(m_temp++);
                    line(QStringLiteral("[[maybe_unused]] QTreeWidgetItem *%1 = new QTreeWidgetItem(%2);")
                             .arg(it, parentExpr));
                    const QString mine = accessor.isEmpty() ? QStringLiteral("%1->topLevelItem(%2)").arg(var).arg(index)
                                                            : QStringLiteral("%1->child(%2)").arg(accessor).arg(index);
                    for (int c = 0; c < int(columns.size()); ++c) {
                        for (const auto &entry :
                             {std::make_pair("text", "setText"), std::make_pair("toolTip", "setToolTip"),
                              std::make_pair("icon", "setIcon")}) {
                            QStringList pre;
                            bool tr = false;
                            const QString v = itemProperty(*item, entry.first, c, pre, &tr);
                            if (v.isEmpty())
                                continue;
                            QStringList &sink = tr ? m_retr : m_setup;
                            for (const QString &s : pre)
                                sink << QStringLiteral("        ") + s;
                            sink << QStringLiteral("        ") + (tr ? QStringLiteral("%1->%2(%3, %4);")
                                                                           .arg(mine, QLatin1String(entry.second))
                                                                           .arg(c)
                                                                           .arg(v)
                                                                     : QStringLiteral("%1->%2(%3, %4);")
                                                                           .arg(it, QLatin1String(entry.second))
                                                                           .arg(c)
                                                                           .arg(v));
                        }
                    }
                    add(*item, it, mine);
                    ++index;
                }
            };
        add(node, var, QString());
    } else if (base == QLatin1String("QTableWidget")) {
        const auto columns = node.childrenNamed(QStringLiteral("column"));
        const auto rows = node.childrenNamed(QStringLiteral("row"));
        line(QStringLiteral("%1->setColumnCount(%2);").arg(var).arg(columns.size()));
        line(QStringLiteral("%1->setRowCount(%2);").arg(var).arg(rows.size()));
        for (int c = 0; c < int(columns.size()); ++c) {
            QStringList pre;
            bool tr = false;
            const QString text = itemProperty(*columns.at(c), "text", -1, pre, &tr);
            line(QStringLiteral("%1->setHorizontalHeaderItem(%2, new QTableWidgetItem());").arg(var).arg(c));
            if (!text.isEmpty())
                retr(QStringLiteral("%1->horizontalHeaderItem(%2)->setText(%3);").arg(var).arg(c).arg(text));
        }
        for (int r = 0; r < int(rows.size()); ++r) {
            QStringList pre;
            bool tr = false;
            const QString text = itemProperty(*rows.at(r), "text", -1, pre, &tr);
            line(QStringLiteral("%1->setVerticalHeaderItem(%2, new QTableWidgetItem());").arg(var).arg(r));
            if (!text.isEmpty())
                retr(QStringLiteral("%1->verticalHeaderItem(%2)->setText(%3);").arg(var).arg(r).arg(text));
        }
        for (const DomNode *item : node.childrenNamed(QStringLiteral("item"))) {
            const int row = item->attribute(QStringLiteral("row")).toInt(),
                      column = item->attribute(QStringLiteral("column")).toInt();
            line(QStringLiteral("%1->setItem(%2, %3, new QTableWidgetItem());").arg(var).arg(row).arg(column));
            for (const auto &entry : {std::make_pair("text", "setText"), std::make_pair("toolTip", "setToolTip"),
                                      std::make_pair("icon", "setIcon")}) {
                QStringList pre;
                bool tr = false;
                const QString v = itemProperty(*item, entry.first, -1, pre, &tr);
                if (v.isEmpty())
                    continue;
                QStringList &sink = tr ? m_retr : m_setup;
                for (const QString &s : pre)
                    sink << QStringLiteral("        ") + s;
                sink << QStringLiteral("        ") + QStringLiteral("%1->item(%2, %3)->%4(%5);")
                                                         .arg(var)
                                                         .arg(row)
                                                         .arg(column)
                                                         .arg(QLatin1String(entry.second), v);
            }
        }
    }
    // The attributes of the headers of item views.
    for (const DomNode *a : node.childrenNamed(QStringLiteral("attribute"))) {
        const QString name = a->attribute(QStringLiteral("name"));
        QString header, property;
        if (name.startsWith(QLatin1String("horizontalHeader")) && base == QLatin1String("QTableWidget")) {
            header = QStringLiteral("horizontalHeader()");
            property = name.mid(16);
        } else if (name.startsWith(QLatin1String("verticalHeader")) && base == QLatin1String("QTableWidget")) {
            header = QStringLiteral("verticalHeader()");
            property = name.mid(14);
        } else if (name.startsWith(QLatin1String("header")) && base == QLatin1String("QTreeWidget")) {
            header = QStringLiteral("header()");
            property = name.mid(6);
        }
        if (header.isEmpty() || property.isEmpty() || a->children.isEmpty())
            continue;
        use(QStringLiteral("QHeaderView"));
        QStringList pre;
        const QString v = expr(*a->children.first(), pre, var, property);
        for (const QString &s : pre)
            line(s);
        line(QStringLiteral("%1->%2->set%3(%4);").arg(var, header, property, v));
    }
}

void Generator::widget(const DomNode &node, const QString &parentVar, const QString &parentCls, bool root,
                       const DomNode *parentNode) {
    Q_UNUSED(parentNode)
    const QString cls = node.attribute(QStringLiteral("class"));
    const QString name = node.attribute(QStringLiteral("name"));
    use(cls);
    QString var;
    if (root) {
        var = m_rootVar;
        line(QStringLiteral("if (%1->objectName().isEmpty())").arg(var));
        line(QStringLiteral("    %1->setObjectName(QString::fromUtf8(%2));").arg(var, literal(name)));
    } else {
        var = identifier(name, QStringLiteral("widget"));
        m_members.append({cls, var});
        line(QStringLiteral("%1 = new %2(%3);").arg(var, cls, parentVar));
        line(QStringLiteral("%1->setObjectName(QString::fromUtf8(%2));").arg(var, literal(name)));
    }
    m_variable.insert(name, var);
    m_classOf.insert(name, cls);
    properties(node, var, cls, true, false);
    for (const auto &c : node.children)
        if (c->tag == QLatin1String("action") || c->tag == QLatin1String("actiongroup"))
            actions(*c, var);
    for (const auto &childPtr : node.children) {
        const DomNode &child = *childPtr;
        if (child.tag == QLatin1String("widget")) {
            widget(child, var, cls, false, &node);
            container(var, cls, m_variable.value(child.attribute(QStringLiteral("name"))),
                      child.attribute(QStringLiteral("class")), child);
        } else if (child.tag == QLatin1String("layout")) {
            layout(child, var, var, true);
        }
    }
    items(node, var, cls);
    for (const DomNode *add : node.childrenNamed(QStringLiteral("addaction"))) {
        const QString target = add->attribute(QStringLiteral("name"));
        const QString base = baseClass(cls);
        if (target == QLatin1String("separator")) {
            if (base == QLatin1String("QMenu") || base == QLatin1String("QToolBar") ||
                base == QLatin1String("QMenuBar"))
                line(QStringLiteral("%1->addSeparator();").arg(var));
            else {
                const QString sep = unique(QStringLiteral("separator"));
                m_members.append({QStringLiteral("QAction"), sep});
                line(QStringLiteral("%1 = new QAction(%2);").arg(sep, var));
                line(QStringLiteral("%1->setSeparator(true);").arg(sep));
                line(QStringLiteral("%1->addAction(%2);").arg(var, sep));
                use(QStringLiteral("QAction"));
            }
            continue;
        }
        const QString targetCls = m_classOf.value(target);
        const QString targetVar = m_variable.value(target, target);
        if (baseClass(targetCls) == QLatin1String("QMenu"))
            line(QStringLiteral("%1->addAction(%2->menuAction());").arg(var, targetVar));
        else
            line(QStringLiteral("%1->addAction(%2);").arg(var, targetVar));
    }
    for (const DomNode *p : node.childrenNamed(QStringLiteral("property"))) {
        const QString pname = p->attribute(QStringLiteral("name"));
        if (pname == QLatin1String("currentIndex") || pname == QLatin1String("currentRow"))
            setProperty(*p, var, cls, false);
    }
    Q_UNUSED(parentCls)
}

void Generator::layout(const DomNode &node, const QString &parentExpr, const QString &parentWidget, bool topOfWidget) {
    const QString cls = node.attribute(QStringLiteral("class"));
    const QString name = node.attribute(QStringLiteral("name"));
    use(cls);
    const QString var = identifier(name, cls.mid(1, 1).toLower() + cls.mid(2));
    m_members.append({cls, var});
    m_variable.insert(name, var);
    m_classOf.insert(name, cls);
    line(QStringLiteral("%1 = new %2(%3);").arg(var, cls, topOfWidget ? parentExpr : QString()));
    line(QStringLiteral("%1->setObjectName(QString::fromUtf8(%2));").arg(var, literal(name)));
    properties(node, var, cls, false, true);
    // Margins are set together, as the loader does.
    static const char *const sides[] = {"leftMargin", "topMargin", "rightMargin", "bottomMargin"};
    QString margin[4];
    bool any = false;
    for (const DomNode *p : node.childrenNamed(QStringLiteral("property")))
        for (int i = 0; i < 4; ++i)
            if (p->attribute(QStringLiteral("name")) == QLatin1String(sides[i]) && !p->children.isEmpty()) {
                margin[i] = p->children.first()->text.trimmed();
                any = true;
            }
    if (any) {
        for (QString &m : margin)
            if (m.isEmpty())
                m = QStringLiteral("%1->contentsMargins().").arg(var);
        line(QStringLiteral("%1->setContentsMargins(%2, %3, %4, %5);")
                 .arg(var, margin[0].endsWith(QLatin1Char('.')) ? margin[0] + QStringLiteral("left()") : margin[0],
                      margin[1].endsWith(QLatin1Char('.')) ? margin[1] + QStringLiteral("top()") : margin[1],
                      margin[2].endsWith(QLatin1Char('.')) ? margin[2] + QStringLiteral("right()") : margin[2],
                      margin[3].endsWith(QLatin1Char('.')) ? margin[3] + QStringLiteral("bottom()") : margin[3]));
    }
    layoutItems(node, var, cls, parentWidget);
}

void Generator::layoutItems(const DomNode &node, const QString &l, const QString &cls, const QString &widgetVar) {
    const bool box = cls == QLatin1String("QVBoxLayout") || cls == QLatin1String("QHBoxLayout");
    const bool grid = cls == QLatin1String("QGridLayout");
    const bool form = cls == QLatin1String("QFormLayout");
    const bool stacked = cls == QLatin1String("QStackedLayout");
    for (const DomNode *item : node.childrenNamed(QStringLiteral("item"))) {
        if (item->children.isEmpty())
            continue;
        const DomNode &content = *item->children.first();
        const QString row = item->attribute(QStringLiteral("row"), QStringLiteral("0"));
        const QString column = item->attribute(QStringLiteral("column"), QStringLiteral("0"));
        const QString rowSpan = item->attribute(QStringLiteral("rowspan"), QStringLiteral("1"));
        const QString colSpan = item->attribute(QStringLiteral("colspan"), QStringLiteral("1"));
        QString alignment;
        if (item->hasAttribute(QStringLiteral("alignment"))) {
            QStringList keys = item->attribute(QStringLiteral("alignment")).split(QLatin1Char('|'), Qt::SkipEmptyParts);
            for (QString &k : keys)
                k = k.trimmed();
            alignment = QStringLiteral("Qt::Alignment(") + keys.join(QLatin1String(" | ")) + QLatin1Char(')');
        }
        QString what; // an expression of the item
        enum { Widget, Layout, Spacer } kind = Widget;
        if (content.tag == QLatin1String("widget")) {
            widget(content, widgetVar, QString(), false, nullptr);
            what = m_variable.value(content.attribute(QStringLiteral("name")));
        } else if (content.tag == QLatin1String("layout")) {
            kind = Layout;
            layout(content, QString(), widgetVar, false);
            what = m_variable.value(content.attribute(QStringLiteral("name")));
        } else if (content.tag == QLatin1String("spacer")) {
            kind = Spacer;
            const QString sname = content.attribute(QStringLiteral("name"));
            const QString var = identifier(sname, QStringLiteral("spacerItem"));
            m_members.append({QStringLiteral("QSpacerItem"), var});
            use(QStringLiteral("QSpacerItem"));
            QString orientation = QStringLiteral("Qt::Horizontal"), sizeType = QStringLiteral("QSizePolicy::Expanding");
            QString w = QStringLiteral("0"), h = QStringLiteral("0");
            for (const DomNode *p : content.childrenNamed(QStringLiteral("property"))) {
                const QString pn = p->attribute(QStringLiteral("name"));
                if (p->children.isEmpty())
                    continue;
                const DomNode &e = *p->children.first();
                if (pn == QLatin1String("orientation"))
                    orientation = e.text.trimmed();
                else if (pn == QLatin1String("sizeType"))
                    sizeType = e.text.trimmed();
                else if (pn == QLatin1String("sizeHint")) {
                    w = childText(e, "width");
                    h = childText(e, "height");
                }
            }
            if (!sizeType.contains(QLatin1String("::")))
                sizeType = QStringLiteral("QSizePolicy::") + sizeType;
            const bool horizontal = stripScope(orientation) == QLatin1String("Horizontal");
            line(QStringLiteral("%1 = new QSpacerItem(%2, %3, %4, %5);")
                     .arg(var, w, h, horizontal ? sizeType : QStringLiteral("QSizePolicy::Minimum"),
                          horizontal ? QStringLiteral("QSizePolicy::Minimum") : sizeType));
            what = var;
        } else {
            continue;
        }
        const QString al = alignment.isEmpty() ? QString() : QStringLiteral(", ") + alignment;
        if (box) {
            if (kind == Widget)
                line(QStringLiteral("%1->addWidget(%2%3);")
                         .arg(l, what, alignment.isEmpty() ? QString() : QStringLiteral(", 0, ") + alignment));
            else if (kind == Layout)
                line(QStringLiteral("%1->addLayout(%2);").arg(l, what));
            else
                line(QStringLiteral("%1->addItem(%2);").arg(l, what));
        } else if (grid) {
            const QString position = QStringLiteral("%1, %2").arg(row, column);
            const QString span = QStringLiteral("%1, %2, %3, %4").arg(row, column, rowSpan, colSpan);
            const QString method = kind == Widget   ? QStringLiteral("addWidget")
                                   : kind == Layout ? QStringLiteral("addLayout")
                                                    : QStringLiteral("addItem");
            const bool spanned = rowSpan != QLatin1String("1") || colSpan != QLatin1String("1");
            if (spanned || !alignment.isEmpty())
                line(QStringLiteral("%1->%2(%3, %4%5);")
                         .arg(l, method, what, span, al.isEmpty() && kind != Layout ? QString() : al));
            else
                line(QStringLiteral("%1->%2(%3, %4);").arg(l, method, what, position));
        } else if (form) {
            const QString role = colSpan == QLatin1String("2") && column == QLatin1String("0")
                                     ? QStringLiteral("QFormLayout::SpanningRole")
                                 : column == QLatin1String("0") ? QStringLiteral("QFormLayout::LabelRole")
                                 : column == QLatin1String("1") ? QStringLiteral("QFormLayout::FieldRole")
                                                                : QStringLiteral("QFormLayout::SpanningRole");
            const QString method = kind == Widget   ? QStringLiteral("setWidget")
                                   : kind == Layout ? QStringLiteral("setLayout")
                                                    : QStringLiteral("setItem");
            line(QStringLiteral("%1->%2(%3, %4, %5);").arg(l, method, row, role, what));
        } else if (stacked) {
            if (kind == Widget)
                line(QStringLiteral("%1->addWidget(%2);").arg(l, what));
        }
    }
    auto numbers = [](const QString &list) {
        QStringList values;
        for (const QString &part : list.split(QLatin1Char(','), Qt::SkipEmptyParts))
            values << part.trimmed();
        return values;
    };
    if (box) {
        const QStringList stretch = numbers(node.attribute(QStringLiteral("stretch")));
        for (int i = 0; i < stretch.size(); ++i)
            line(QStringLiteral("%1->setStretch(%2, %3);").arg(l).arg(i).arg(stretch.at(i)));
    }
    if (grid) {
        const struct {
            const char *attribute;
            const char *setter;
        } lists[] = {{"rowstretch", "setRowStretch"},
                     {"columnstretch", "setColumnStretch"},
                     {"rowminimumheight", "setRowMinimumHeight"},
                     {"columnminimumwidth", "setColumnMinimumWidth"}};
        for (const auto &entry : lists) {
            const QStringList values = numbers(node.attribute(QLatin1String(entry.attribute)));
            for (int i = 0; i < values.size(); ++i)
                line(QStringLiteral("%1->%2(%3, %4);").arg(l, QLatin1String(entry.setter)).arg(i).arg(values.at(i)));
        }
    }
}

QString Generator::run(const QString &fileName, const QString &postfix, const QStringList &extraIncludes,
                       QString *error) {
    m_formClass = childText(m_ui, "class");
    const DomNode *top = m_ui.child(QStringLiteral("widget"));
    if (!top) {
        *error = QStringLiteral("the form has no widget");
        return QString();
    }
    m_rootCls = top->attribute(QStringLiteral("class"));
    m_rootVar = top->attribute(QStringLiteral("name"));
    if (m_formClass.isEmpty())
        m_formClass = m_rootVar;
    m_names.insert(m_rootVar);
    for (const char *reserved : {"setupUi", "retranslateUi", "Ui_", "QObject", "QMetaObject"})
        m_names.insert(QLatin1String(reserved));
    if (const DomNode *custom = m_ui.child(QStringLiteral("customwidgets")))
        for (const DomNode *c : custom->childrenNamed(QStringLiteral("customwidget"))) {
            const QString cls = childText(*c, "class");
            const QString extends = childText(*c, "extends");
            if (!extends.isEmpty())
                m_extends.insert(cls, extends);
            const QString header = childText(*c, "header");
            if (!header.isEmpty()) {
                const bool global = c->child(QStringLiteral("header")) &&
                                    c->child(QStringLiteral("header"))->attribute(QStringLiteral("location")) ==
                                        QLatin1String("global");
                m_headers.insert(cls, global ? QStringLiteral("<") + header + QStringLiteral(">")
                                             : QStringLiteral("\"") + header + QStringLiteral("\""));
            }
        }
    use(m_rootCls);
    widget(*top, m_rootVar, QString(), true, nullptr);

    // Buddies were collected as they were seen; button groups, tab order and connections follow.
    std::function<void(const DomNode &)> groups = [&](const DomNode &n) {
        if (n.tag == QLatin1String("widget")) {
            QStringList scratch;
            bool found = false;
            QString g;
            for (const DomNode *a : n.childrenNamed(QStringLiteral("attribute")))
                if (a->attribute(QStringLiteral("name")) == QLatin1String("buttonGroup") && !a->children.isEmpty()) {
                    found = true;
                    g = a->children.first()->text.trimmed();
                }
            if (found && !g.isEmpty())
                m_buttonGroups.insert(n.attribute(QStringLiteral("name")), g);
        }
        for (const auto &c : n.children)
            groups(*c);
    };
    groups(*top);
    if (const DomNode *bg = m_ui.child(QStringLiteral("buttongroups"))) {
        use(QStringLiteral("QButtonGroup"));
        for (const DomNode *g : bg->childrenNamed(QStringLiteral("buttongroup"))) {
            const QString name = g->attribute(QStringLiteral("name"));
            const QString var = identifier(name, QStringLiteral("buttonGroup"));
            m_members.append({QStringLiteral("QButtonGroup"), var});
            m_variable.insert(name, var);
            m_after << QStringLiteral("        %1 = new QButtonGroup(%2);").arg(var, m_rootVar);
            m_after << QStringLiteral("        %1->setObjectName(QString::fromUtf8(%2));").arg(var, literal(name));
        }
        for (auto it = m_buttonGroups.cbegin(); it != m_buttonGroups.cend(); ++it)
            m_after << QStringLiteral("        %1->addButton(%2);")
                           .arg(m_variable.value(it.value()), m_variable.value(it.key()));
    }
    if (const DomNode *stops = m_ui.child(QStringLiteral("tabstops"))) {
        QString previous;
        for (const DomNode *s : stops->childrenNamed(QStringLiteral("tabstop"))) {
            const QString current = m_variable.value(s->text.trimmed(), s->text.trimmed());
            if (!previous.isEmpty())
                m_after << QStringLiteral("        QWidget::setTabOrder(%1, %2);").arg(previous, current);
            previous = current;
        }
    }
    QStringList connections;
    if (const DomNode *cs = m_ui.child(QStringLiteral("connections"))) {
        for (const DomNode *c : cs->childrenNamed(QStringLiteral("connection"))) {
            const QString s = childText(*c, "sender"), r = childText(*c, "receiver");
            connections << QStringLiteral("        QObject::connect(%1, SIGNAL(%2), %3, SLOT(%4));")
                               .arg(m_variable.value(s, s), childText(*c, "signal"), m_variable.value(r, r),
                                    childText(*c, "slot"));
        }
    }

    const QString base = QFileInfo(fileName).completeBaseName();
    const QString guard = QStringLiteral("UI_%1%2_H").arg(base.toUpper(), postfix.toUpper());
    QString out;
    QTextStream o(&out);
    o << "// Form generated from reading UI file '" << QFileInfo(fileName).fileName() << "' by ntuic.\n";
    o << "// Changes made to this file are lost when the .ui file is compiled again.\n\n";
    o << "#ifndef " << guard << "\n#define " << guard << "\n\n";
    o << "#include <QtCore/QVariant>\n#include <QtCore/qcoreapplication.h>\n#include <QtCore/qdatetime.h>\n#include "
         "<QtCore/qurl.h>\n";
    o << "#include <QtGui/qbrush.h>\n#include <QtGui/qcolor.h>\n#include <QtGui/qcursor.h>\n#include "
         "<QtGui/qfont.h>\n#include <QtGui/qicon.h>\n#include <QtGui/qpalette.h>\n#include <QtGui/qpixmap.h>\n#include "
         "<QtWidgets/qsizepolicy.h>\n";
    o << "#include <QtWidgets/qwidget.h>\n";
    QStringList includes = QStringList(m_includes.cbegin(), m_includes.cend());
    includes.sort();
    for (const QString &i : includes)
        o << "#include " << i << "\n";
    for (const QString &i : extraIncludes)
        o << "#include "
          << (i.startsWith(QLatin1Char('<')) || i.startsWith(QLatin1Char('"')) ? i : QStringLiteral("\"%1\"").arg(i))
          << "\n";
    o << "\nclass Ui_" << m_formClass << postfix << " {\npublic:\n";
    for (const Member &m : m_members)
        o << "    " << m.cls << " *" << m.name << ";\n";
    o << "\n    void setupUi(" << baseClass(m_rootCls) << " *" << m_rootVar << ") {\n";
    for (const QString &s : m_setup)
        o << s << "\n";
    o << "\n        retranslateUi(" << m_rootVar << ");\n";
    for (const QString &s : m_after)
        o << s << "\n";
    for (const QString &s : connections)
        o << s << "\n";
    if (m_auto)
        o << "\n        QMetaObject::connectSlotsByName(" << m_rootVar << ");\n";
    o << "    }\n\n    void retranslateUi(" << baseClass(m_rootCls) << " *" << m_rootVar << ") {\n";
    for (const QString &s : m_retr)
        o << s << "\n";
    if (m_retr.isEmpty())
        o << "        Q_UNUSED(" << m_rootVar << ")\n";
    o << "    }\n};\n\nnamespace Ui {\nclass " << m_formClass << postfix << " : public Ui_" << m_formClass << postfix
      << " {};\n}\n\n#endif // " << guard << "\n";
    return out;
}

void usage() {
    std::fputs(
        "Usage: ntuic [options] <file.ui>\n"
        "  -o, --output <file>      Write the header to this file (default: standard output).\n"
        "  -tr, --tr <function>     Use this function for translated strings (default: QCoreApplication::translate).\n"
        "  --include <header>       Add an #include to the header.\n"
        "  --postfix <text>         Append the text to the class name.\n"
        "  --no-autoconnection      Do not call QMetaObject::connectSlotsByName().\n"
        "  -g, --generator <name>   Only cpp is supported.\n"
        "  -h, --help               Show this help.\n"
        "  -v, --version            Show the version.\n",
        stderr);
}

} // namespace

int main(int argc, char **argv) {
    QString input, output, tr = QStringLiteral("QCoreApplication::translate"), postfix;
    QStringList includes;
    bool autoconnect = true;
    for (int i = 1; i < argc; ++i) {
        const QString a = QString::fromLocal8Bit(argv[i]);
        auto next = [&]() { return i + 1 < argc ? QString::fromLocal8Bit(argv[++i]) : QString(); };
        if (a == QLatin1String("-h") || a == QLatin1String("--help")) {
            usage();
            return 0;
        } else if (a == QLatin1String("-v") || a == QLatin1String("--version")) {
#ifdef NT_VERSION_STRING
            std::printf("ntuic %s\n", NT_VERSION_STRING);
#else
            std::printf("ntuic\n");
#endif
            return 0;
        } else if (a == QLatin1String("-o") || a == QLatin1String("--output")) {
            output = next();
        } else if (a == QLatin1String("-tr") || a == QLatin1String("--tr")) {
            tr = next();
        } else if (a == QLatin1String("--include")) {
            includes << next();
        } else if (a == QLatin1String("--postfix")) {
            postfix = next();
        } else if (a == QLatin1String("--no-autoconnection")) {
            autoconnect = false;
        } else if (a == QLatin1String("-g") || a == QLatin1String("--generator")) {
            if (next() != QLatin1String("cpp")) {
                std::fputs("ntuic: only the cpp generator exists\n", stderr);
                return 1;
            }
        } else if (a.startsWith(QLatin1String("-o")) && a.size() > 2) {
            output = a.mid(2);
        } else if (a.startsWith(QLatin1Char('-'))) {
            // Options of uic that change nothing here (-d, -a, --no-protection, ...) are accepted.
            if (a == QLatin1String("-d") || a == QLatin1String("--dependencies") ||
                a == QLatin1String("--no-protection") || a == QLatin1String("-p") ||
                a == QLatin1String("--no-implicit-includes") || a == QLatin1String("-s") ||
                a == QLatin1String("--star-comments"))
                continue;
            std::fprintf(stderr, "ntuic: unknown option %s\n", argv[i]);
            usage();
            return 1;
        } else {
            input = a;
        }
    }
    if (input.isEmpty()) {
        usage();
        return 1;
    }
    QFile in(input);
    if (!in.open(QIODevice::ReadOnly)) {
        std::fprintf(stderr, "ntuic: cannot open %s\n", qPrintable(input));
        return 1;
    }
    QString error;
    const DomPtr ui = readUi(&in, &error);
    if (!ui) {
        std::fprintf(stderr, "%s: %s\n", qPrintable(input), qPrintable(error));
        return 1;
    }
    Generator generator(*ui, tr, autoconnect);
    const QString text = generator.run(input, postfix, includes, &error);
    if (text.isEmpty()) {
        std::fprintf(stderr, "%s: %s\n", qPrintable(input), qPrintable(error));
        return 1;
    }
    if (output.isEmpty()) {
        std::fputs(text.toUtf8().constData(), stdout);
        return 0;
    }
    QFile out(output);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        std::fprintf(stderr, "ntuic: cannot write %s\n", qPrintable(output));
        return 1;
    }
    out.write(text.toUtf8());
    return 0;
}
