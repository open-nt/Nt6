// MIT License - see LICENSE
#include <algorithm>
#include "uibuilder_p.h"
#include "uilocale_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdatetime.h>
#include <QtCore/qmetaobject.h>
#include <QtCore/qurl.h>
#include <QtGui/qaction.h>
#include <QtGui/qactiongroup.h>
#include <QtGui/qbrush.h>
#include <QtGui/qcolor.h>
#include <QtGui/qcursor.h>
#include <QtGui/qfont.h>
#include <QtGui/qicon.h>
#include <QtGui/qkeysequence.h>
#include <QtGui/qpalette.h>
#include <QtGui/qpixmap.h>
#include <QtWidgets/QtWidgets>

#include <functional>

namespace QtUiPrivate {

namespace {

using WidgetFactory = std::function<QWidget *(QWidget *)>;

template <typename T> WidgetFactory make() {
    return [](QWidget *parent) -> QWidget * { return new T(parent); };
}

QList<std::pair<QString, WidgetFactory>> &registeredWidgets() {
    static QList<std::pair<QString, WidgetFactory>> table;
    return table;
}

const QList<std::pair<QString, WidgetFactory>> &widgetTable() {
    static const QList<std::pair<QString, WidgetFactory>> table = {
        {QStringLiteral("QWidget"), make<QWidget>()},
        {QStringLiteral("QDialog"), make<QDialog>()},
        {QStringLiteral("QMainWindow"), make<QMainWindow>()},
        {QStringLiteral("QFrame"), make<QFrame>()},
        {QStringLiteral("QLabel"), make<QLabel>()},
        {QStringLiteral("QPushButton"), make<QPushButton>()},
        {QStringLiteral("QToolButton"), make<QToolButton>()},
        {QStringLiteral("QRadioButton"), make<QRadioButton>()},
        {QStringLiteral("QCheckBox"), make<QCheckBox>()},
        {QStringLiteral("QCommandLinkButton"), make<QCommandLinkButton>()},
        {QStringLiteral("QDialogButtonBox"), make<QDialogButtonBox>()},
        {QStringLiteral("QLineEdit"), make<QLineEdit>()},
        {QStringLiteral("QTextEdit"), make<QTextEdit>()},
        {QStringLiteral("QPlainTextEdit"), make<QPlainTextEdit>()},
        {QStringLiteral("QTextBrowser"), make<QTextBrowser>()},
        {QStringLiteral("QComboBox"), make<QComboBox>()},
        {QStringLiteral("QFontComboBox"), make<QFontComboBox>()},
        {QStringLiteral("QSpinBox"), make<QSpinBox>()},
        {QStringLiteral("QDoubleSpinBox"), make<QDoubleSpinBox>()},
        {QStringLiteral("QDateEdit"), make<QDateEdit>()},
        {QStringLiteral("QTimeEdit"), make<QTimeEdit>()},
        {QStringLiteral("QDateTimeEdit"), make<QDateTimeEdit>()},
        {QStringLiteral("QDial"), make<QDial>()},
        {QStringLiteral("QSlider"), make<QSlider>()},
        {QStringLiteral("QScrollBar"), make<QScrollBar>()},
        {QStringLiteral("QProgressBar"), make<QProgressBar>()},
        {QStringLiteral("QLCDNumber"), make<QLCDNumber>()},
        {QStringLiteral("QCalendarWidget"), make<QCalendarWidget>()},
        {QStringLiteral("QKeySequenceEdit"), make<QKeySequenceEdit>()},
        {QStringLiteral("QGroupBox"), make<QGroupBox>()},
        {QStringLiteral("QTabWidget"), make<QTabWidget>()},
        {QStringLiteral("QStackedWidget"), make<QStackedWidget>()},
        {QStringLiteral("QToolBox"), make<QToolBox>()},
        {QStringLiteral("QScrollArea"), make<QScrollArea>()},
        {QStringLiteral("QSplitter"), make<QSplitter>()},
        {QStringLiteral("QMdiArea"), make<QMdiArea>()},
        {QStringLiteral("QWizard"), make<QWizard>()},
        {QStringLiteral("QWizardPage"), make<QWizardPage>()},
        {QStringLiteral("QDockWidget"), make<QDockWidget>()},
        {QStringLiteral("QMenuBar"), make<QMenuBar>()},
        {QStringLiteral("QMenu"), make<QMenu>()},
        {QStringLiteral("QToolBar"), make<QToolBar>()},
        {QStringLiteral("QStatusBar"), make<QStatusBar>()},
        {QStringLiteral("QListView"), make<QListView>()},
        {QStringLiteral("QTreeView"), make<QTreeView>()},
        {QStringLiteral("QTableView"), make<QTableView>()},
        {QStringLiteral("QColumnView"), make<QColumnView>()},
        {QStringLiteral("QUndoView"), make<QUndoView>()},
        {QStringLiteral("QListWidget"), make<QListWidget>()},
        {QStringLiteral("QTreeWidget"), make<QTreeWidget>()},
        {QStringLiteral("QTableWidget"), make<QTableWidget>()},
        {QStringLiteral("QGraphicsView"), make<QGraphicsView>()},
    };
    return table;
}

const QStringList &layoutNames() {
    static const QStringList names = {QStringLiteral("QVBoxLayout"), QStringLiteral("QHBoxLayout"),
                                      QStringLiteral("QGridLayout"), QStringLiteral("QFormLayout"),
                                      QStringLiteral("QStackedLayout")};
    return names;
}

// The value of the key `key` of the enumeration `enumName` in `mo`, or -1.
int enumValue(const QMetaObject *mo, const char *enumName, const QString &key) {
    const int index = mo->indexOfEnumerator(enumName);
    if (index < 0)
        return -1;
    bool ok = false;
    const int v = mo->enumerator(index).keysToValue(stripScope(key).toUtf8().constData(), &ok);
    return ok ? v : -1;
}

// The value of a QSizePolicy::Policy by its name, "QSizePolicy::Expanding" or "Expanding".
int policyValue(const QString &key) {
    static const struct {
        const char *name;
        QSizePolicy::Policy value;
    } policies[] = {{"Fixed", QSizePolicy::Fixed},
                    {"Minimum", QSizePolicy::Minimum},
                    {"Maximum", QSizePolicy::Maximum},
                    {"Preferred", QSizePolicy::Preferred},
                    {"MinimumExpanding", QSizePolicy::MinimumExpanding},
                    {"Expanding", QSizePolicy::Expanding},
                    {"Ignored", QSizePolicy::Ignored}};
    const QString name = stripScope(key);
    for (const auto &p : policies)
        if (name == QLatin1String(p.name))
            return p.value;
    return QSizePolicy::Expanding;
}

// A set as the file writes it, "Qt::AlignLeft|Qt::AlignTop", with every scope removed.
QByteArray stripScopes(const QString &text) {
    QStringList keys = text.split(QLatin1Char('|'), Qt::SkipEmptyParts);
    for (QString &k : keys)
        k = stripScope(k.trimmed());
    return keys.join(QLatin1Char('|')).toUtf8();
}

QString childText(const DomNode &node, const char *name) {
    const DomNode *c = node.child(QLatin1String(name));
    return c ? c->text.trimmed() : QString();
}

QColor colorOf(const DomNode &color) {
    QColor c(color.child(QStringLiteral("red")) ? childText(color, "red").toInt() : 0,
             color.child(QStringLiteral("green")) ? childText(color, "green").toInt() : 0,
             color.child(QStringLiteral("blue")) ? childText(color, "blue").toInt() : 0);
    if (color.hasAttribute(QStringLiteral("alpha")))
        c.setAlpha(color.attribute(QStringLiteral("alpha")).toInt());
    return c;
}

QBrush brushOf(const DomNode &brush) {
    const QString style = brush.attribute(QStringLiteral("brushstyle"), QStringLiteral("SolidPattern"));
    int s = enumValue(&Qt::staticMetaObject, "BrushStyle", style);
    if (s < 0)
        s = Qt::SolidPattern;
    QColor c;
    if (const DomNode *color = brush.child(QStringLiteral("color")))
        c = colorOf(*color);
    return QBrush(c, static_cast<Qt::BrushStyle>(s));
}

QPalette paletteOf(const DomNode &node) {
    QPalette palette;
    const struct {
        const char *tag;
        QPalette::ColorGroup group;
    } groups[] = {{"active", QPalette::Active}, {"inactive", QPalette::Inactive}, {"disabled", QPalette::Disabled}};
    static const char *const roles[] = {
        "WindowText", "Button",      "Light",         "Midlight", "Dark",        "Mid",         "Text",
        "BrightText", "ButtonText",  "Base",          "Window",   "Shadow",      "Highlight",   "HighlightedText",
        "Link",       "LinkVisited", "AlternateBase", "NoRole",   "ToolTipBase", "ToolTipText", "PlaceholderText",
        "Accent"};
    for (const auto &g : groups) {
        const DomNode *group = node.child(QLatin1String(g.tag));
        if (!group)
            continue;
        for (const DomNode *role : group->childrenNamed(QStringLiteral("colorrole"))) {
            const QString name = role->attribute(QStringLiteral("role"));
            const DomNode *brush = role->child(QStringLiteral("brush"));
            if (!brush)
                continue;
            for (int i = 0; i < int(sizeof roles / sizeof *roles); ++i)
                if (name == QLatin1String(roles[i])) {
                    palette.setBrush(g.group, static_cast<QPalette::ColorRole>(i), brushOf(*brush));
                    break;
                }
        }
    }
    return palette;
}

QFont fontOf(const DomNode &node) {
    QFont f;
    if (node.child(QStringLiteral("family")))
        f.setFamily(childText(node, "family"));
    if (node.child(QStringLiteral("pointsize")))
        f.setPointSize(childText(node, "pointsize").toInt());
    if (node.child(QStringLiteral("pixelsize")))
        f.setPixelSize(childText(node, "pixelsize").toInt());
    if (node.child(QStringLiteral("weight")))
        f.setWeight(static_cast<QFont::Weight>(childText(node, "weight").toInt()));
    if (node.child(QStringLiteral("bold")))
        f.setBold(childText(node, "bold") == QLatin1String("true"));
    if (node.child(QStringLiteral("italic")))
        f.setItalic(childText(node, "italic") == QLatin1String("true"));
    if (node.child(QStringLiteral("underline")))
        f.setUnderline(childText(node, "underline") == QLatin1String("true"));
    if (node.child(QStringLiteral("strikeout")))
        f.setStrikeOut(childText(node, "strikeout") == QLatin1String("true"));
    return f;
}

} // namespace

QString stripScope(const QString &key) {
    const qsizetype colon = key.lastIndexOf(QLatin1String("::"));
    return colon < 0 ? key : key.mid(colon + 2);
}

QStringList UiBuilder::widgetClasses() {
    QStringList names;
    for (const auto &e : widgetTable())
        names.append(e.first);
    for (const auto &e : registeredWidgets())
        if (!names.contains(e.first))
            names.append(e.first);
    return names;
}

void UiBuilder::registerWidgetClass(const QString &className, std::function<QWidget *(QWidget *)> factory) {
    unregisterWidgetClass(className);
    registeredWidgets().append({className, std::move(factory)});
}

void UiBuilder::unregisterWidgetClass(const QString &className) {
    registeredWidgets().removeIf([&](const auto &e) { return e.first == className; });
}

QStringList UiBuilder::layoutClasses() { return layoutNames(); }

QWidget *UiBuilder::createWidget(const QString &className, QWidget *parent, const QString &name) {
    for (const auto &e : widgetTable())
        if (e.first == className) {
            QWidget *w = e.second(parent);
            w->setObjectName(name);
            return w;
        }
    for (const auto &e : registeredWidgets())
        if (e.first == className) {
            QWidget *w = e.second(parent);
            if (w)
                w->setObjectName(name);
            return w;
        }
    return nullptr;
}

QLayout *UiBuilder::createLayout(const QString &className, QObject *parent, const QString &name) {
    QWidget *w = qobject_cast<QWidget *>(parent);
    QLayout *layout = nullptr;
    if (className == QLatin1String("QVBoxLayout"))
        layout = w ? new QVBoxLayout(w) : new QVBoxLayout;
    else if (className == QLatin1String("QHBoxLayout"))
        layout = w ? new QHBoxLayout(w) : new QHBoxLayout;
    else if (className == QLatin1String("QGridLayout"))
        layout = w ? new QGridLayout(w) : new QGridLayout;
    else if (className == QLatin1String("QFormLayout"))
        layout = w ? new QFormLayout(w) : new QFormLayout;
    else if (className == QLatin1String("QStackedLayout"))
        layout = w ? new QStackedLayout(w) : new QStackedLayout;
    if (layout)
        layout->setObjectName(name);
    return layout;
}

QActionGroup *UiBuilder::createActionGroup(QObject *parent, const QString &name) {
    auto *group = new QActionGroup(parent);
    group->setObjectName(name);
    return group;
}

QAction *UiBuilder::createAction(QObject *parent, const QString &name) {
    auto *action = new QAction(parent);
    action->setObjectName(name);
    return action;
}

QString UiBuilder::translated(const DomValue &v) const {
    if (!translationEnabled || v.notr || v.text.isEmpty())
        return v.text;
    const QByteArray context = m_formClass.toUtf8();
    const QByteArray text = v.text.toUtf8();
    const QByteArray comment = v.comment.toUtf8();
    return QCoreApplication::translate(context.constData(), text.constData(), comment.constData());
}

// The value of a typed element as a QVariant, whatever property it is for.
QVariant UiBuilder::valueOf(const DomNode &n) {
    const DomNode holder{QStringLiteral("property"), {}, {}, {std::make_shared<DomNode>(n)}};
    const DomValue v = readValue(holder);
    const QString &t = n.tag;
    switch (v.kind) {
    case DomValue::String:
        return translated(v);
    case DomValue::Bool:
        return v.number != 0;
    case DomValue::Number:
        if (t == QLatin1String("longlong"))
            return qlonglong(v.number);
        if (t == QLatin1String("uint"))
            return uint(v.number);
        if (t == QLatin1String("ulonglong"))
            return qulonglong(v.number);
        return int(v.number);
    case DomValue::Double:
        return v.number;
    case DomValue::Rect:
        if (t == QLatin1String("rectf"))
            return QRectF(v.x, v.y, v.w, v.h);
        return QRect(int(v.x), int(v.y), int(v.w), int(v.h));
    case DomValue::Size:
        if (t == QLatin1String("sizef"))
            return QSizeF(v.w, v.h);
        return QSize(int(v.w), int(v.h));
    case DomValue::Point:
        if (t == QLatin1String("pointf"))
            return QPointF(v.x, v.y);
        return QPoint(int(v.x), int(v.y));
    case DomValue::SizePolicy: {
        QSizePolicy p(static_cast<QSizePolicy::Policy>(v.hsizetype), static_cast<QSizePolicy::Policy>(v.vsizetype));
        p.setHorizontalStretch(v.horstretch);
        p.setVerticalStretch(v.verstretch);
        return QVariant::fromValue(p);
    }
    case DomValue::Color:
        return QColor(v.r, v.g, v.b, v.a);
    case DomValue::Enum:
    case DomValue::Set:
        return stripScope(v.text);
    default:
        break;
    }
    if (t == QLatin1String("font"))
        return QVariant::fromValue(fontOf(n));
    if (t == QLatin1String("brush"))
        return QVariant::fromValue(brushOf(n));
    if (t == QLatin1String("palette"))
        return QVariant::fromValue(paletteOf(n));
    if (t == QLatin1String("stringlist")) {
        QStringList list;
        for (const DomNode *s : n.childrenNamed(QStringLiteral("string"))) {
            DomValue sv;
            sv.text = s->text;
            sv.notr = s->attribute(QStringLiteral("notr")) == QLatin1String("true");
            sv.comment = s->attribute(QStringLiteral("comment"));
            list.append(translated(sv));
        }
        return list;
    }
    if (t == QLatin1String("locale")) {
        const QLocale::Language language = localeLanguage(n.attribute(QStringLiteral("language")));
        const QString country = n.hasAttribute(QStringLiteral("country")) ? n.attribute(QStringLiteral("country"))
                                                                          : n.attribute(QStringLiteral("territory"));
        return QLocale(language, localeTerritory(country));
    }
    if (t == QLatin1String("url"))
        return QUrl(childText(n, "string"));
    if (t == QLatin1String("date"))
        return QDate(childText(n, "year").toInt(), childText(n, "month").toInt(), childText(n, "day").toInt());
    if (t == QLatin1String("time"))
        return QTime(childText(n, "hour").toInt(), childText(n, "minute").toInt(), childText(n, "second").toInt());
    if (t == QLatin1String("datetime"))
        return QDateTime(
            QDate(childText(n, "year").toInt(), childText(n, "month").toInt(), childText(n, "day").toInt()),
            QTime(childText(n, "hour").toInt(), childText(n, "minute").toInt(), childText(n, "second").toInt()));
    if (t == QLatin1String("char"))
        return QChar(childText(n, "unicode").toInt());
    if (t == QLatin1String("cursor"))
        return QVariant::fromValue(QCursor(static_cast<Qt::CursorShape>(n.text.trimmed().toInt())));
    if (t == QLatin1String("cursorShape")) {
        const int s = enumValue(&Qt::staticMetaObject, "CursorShape", n.text.trimmed());
        return QVariant::fromValue(QCursor(static_cast<Qt::CursorShape>(s < 0 ? 0 : s)));
    }
    if (t == QLatin1String("pixmap")) {
        QString path = n.text.trimmed();
        if (!path.startsWith(QLatin1Char(':')) && QDir::isRelativePath(path))
            path = workingDirectory.absoluteFilePath(path);
        return QVariant::fromValue(QPixmap(path));
    }
    if (t == QLatin1String("iconset")) {
        QIcon icon;
        static const struct {
            const char *tag;
            QIcon::Mode mode;
            QIcon::State state;
        } files[] = {{"normaloff", QIcon::Normal, QIcon::Off},     {"normalon", QIcon::Normal, QIcon::On},
                     {"disabledoff", QIcon::Disabled, QIcon::Off}, {"disabledon", QIcon::Disabled, QIcon::On},
                     {"activeoff", QIcon::Active, QIcon::Off},     {"activeon", QIcon::Active, QIcon::On},
                     {"selectedoff", QIcon::Selected, QIcon::Off}, {"selectedon", QIcon::Selected, QIcon::On}};
        if (n.hasAttribute(QStringLiteral("theme")))
            icon = QIcon::fromTheme(n.attribute(QStringLiteral("theme")));
        const bool themed = !icon.isNull();
        for (const auto &f : files) {
            const DomNode *c = n.child(QLatin1String(f.tag));
            if (!c || c->text.trimmed().isEmpty())
                continue;
            QString path = c->text.trimmed();
            if (!path.startsWith(QLatin1Char(':')) && QDir::isRelativePath(path))
                path = workingDirectory.absoluteFilePath(path);
            if (!themed || f.mode != QIcon::Normal || f.state != QIcon::Off)
                icon.addFile(path, QSize(), f.mode, f.state);
            else if (themed)
                continue;
        }
        if (!themed && icon.isNull() && n.child(QStringLiteral("normaloff"))) {
            QString path = childText(n, "normaloff");
            if (!path.isEmpty())
                icon = QIcon(path);
        }
        return QVariant::fromValue(icon);
    }
    return QVariant();
}

QVariant UiBuilder::value(QObject *object, const QString &name, const DomNode &property) {
    if (property.children.isEmpty())
        return QVariant();
    const DomNode &element = *property.children.first();
    const QMetaObject *mo = object->metaObject();
    const QByteArray key = name.toUtf8();
    const int index = mo->indexOfProperty(key.constData());
    QVariant v = valueOf(element);
    if (index < 0)
        return v;
    const QMetaProperty p = mo->property(index);
    if (element.tag == QLatin1String("enum") || element.tag == QLatin1String("set")) {
        const QMetaEnum e = p.enumerator();
        if (e.isValid()) {
            bool ok = false;
            const int n = e.keysToValue(stripScopes(element.text.trimmed()).constData(), &ok);
            if (ok)
                return n;
        }
        return v;
    }
    const QMetaType type = p.metaType();
    if (type.id() == QMetaType::QKeySequence && v.metaType().id() == QMetaType::QString)
        return QVariant::fromValue(QKeySequence(v.toString()));
    if (type.id() == QMetaType::QIcon && v.metaType().id() == QMetaType::QPixmap)
        return QVariant::fromValue(QIcon(v.value<QPixmap>()));
    if (type.id() == QMetaType::QString && v.metaType().id() != QMetaType::QString)
        return v;
    if (v.metaType() != type && type.isValid() && v.canConvert(type))
        v.convert(type);
    return v;
}

void UiBuilder::applyProperty(QObject *object, const QString &name, const DomNode &property) {
    const QVariant v = value(object, name, property);
    if (!v.isValid())
        return;
    if (name == QLatin1String("buddy") && qobject_cast<QLabel *>(object)) {
        m_buddies.insert(object->objectName(), v.toString());
        return;
    }
    object->setProperty(name.toUtf8().constData(), v);
}

void UiBuilder::applyProperties(QObject *object, const DomNode &node, const QString &className, bool skipCurrent) {
    Q_UNUSED(className)
    auto *layout = qobject_cast<QLayout *>(object);
    int margins[4] = {-1, -1, -1, -1};
    bool haveMargins = false;
    for (const DomNode *property : node.childrenNamed(QStringLiteral("property"))) {
        const QString name = property->attribute(QStringLiteral("name"));
        if (skipCurrent && (name == QLatin1String("currentIndex") || name == QLatin1String("currentRow") ||
                            name == QLatin1String("currentId")))
            continue;
        if (layout) {
            static const char *const names[] = {"leftMargin", "topMargin", "rightMargin", "bottomMargin"};
            bool handled = false;
            for (int i = 0; i < 4; ++i)
                if (name == QLatin1String(names[i])) {
                    margins[i] = value(object, name, *property).toInt();
                    haveMargins = handled = true;
                }
            if (handled)
                continue;
        }
        applyProperty(object, name, *property);
    }
    if (layout && haveMargins) {
        const QMargins m = layout->contentsMargins();
        layout->setContentsMargins(margins[0] < 0 ? m.left() : margins[0], margins[1] < 0 ? m.top() : margins[1],
                                   margins[2] < 0 ? m.right() : margins[2], margins[3] < 0 ? m.bottom() : margins[3]);
    }
}

QString UiBuilder::attribute(const DomNode &node, const char *name, bool *found) const {
    for (const DomNode *a : node.childrenNamed(QStringLiteral("attribute")))
        if (a->attribute(QStringLiteral("name")) == QLatin1String(name)) {
            if (found)
                *found = true;
            if (const DomNode *str = a->child(QStringLiteral("string"))) {
                DomValue v;
                v.text = str->text;
                v.notr = str->attribute(QStringLiteral("notr")) == QLatin1String("true");
                v.comment = str->attribute(QStringLiteral("comment"));
                return translated(v);
            }
            if (!a->children.isEmpty())
                return a->children.first()->text.trimmed();
            return a->text;
        }
    if (found)
        *found = false;
    return QString();
}

QIcon UiBuilder::attributeIcon(const DomNode &node, const char *name) {
    for (const DomNode *a : node.childrenNamed(QStringLiteral("attribute")))
        if (a->attribute(QStringLiteral("name")) == QLatin1String(name) && !a->children.isEmpty())
            return valueOf(*a->children.first()).value<QIcon>();
    return QIcon();
}

QWidget *UiBuilder::widget(const DomNode &node, QWidget *parent, QWidget *) {
    const QString className = node.attribute(QStringLiteral("class"));
    const QString name = node.attribute(QStringLiteral("name"));
    QWidget *w = createWidget(className, parent, name);
    // A promoted class is made as the class it extends if nothing makes it.
    for (QString base = className; !w && m_extends.contains(base);) {
        base = m_extends.value(base);
        w = createWidget(base, parent, name);
    }
    if (!w) {
        errorText = QStringLiteral("the class %1 of the widget %2 is not known").arg(className, name);
        return nullptr;
    }
    if (w->objectName().isEmpty() && !name.isEmpty())
        w->setObjectName(name);
    m_objects.insert(name, w);
    nodeWidgets.insert(&node, w);

    applyProperties(w, node, className, true);

    // The actions come first: the menus and tool bars among the children add them by name.
    for (const auto &childPtr : node.children)
        if (childPtr->tag == QLatin1String("action") || childPtr->tag == QLatin1String("actiongroup"))
            actions(*childPtr, w);
    // The children: the layout and the widgets (pages, tool bars, ...).
    for (const auto &childPtr : node.children) {
        const DomNode &child = *childPtr;
        if (child.tag == QLatin1String("widget")) {
            QWidget *c = widget(child, w, nullptr);
            if (!c)
                return nullptr;
            container(w, c, child);
        } else if (child.tag == QLatin1String("layout")) {
            if (!layout(child, w, w))
                return nullptr;
        }
    }
    items(w, node);
    for (const DomNode *add : node.childrenNamed(QStringLiteral("addaction"))) {
        const QString target = add->attribute(QStringLiteral("name"));
        if (target == QLatin1String("separator")) {
            if (auto *menu = qobject_cast<QMenu *>(w))
                menu->addSeparator();
            else if (auto *bar = qobject_cast<QToolBar *>(w))
                bar->addSeparator();
            else if (auto *menubar = qobject_cast<QMenuBar *>(w))
                menubar->addSeparator();
            else {
                auto *sep = new QAction(w);
                sep->setSeparator(true);
                w->addAction(sep);
            }
            continue;
        }
        QObject *o = m_objects.value(target);
        if (auto *menu = qobject_cast<QMenu *>(o))
            w->addAction(menu->menuAction());
        else if (auto *action = qobject_cast<QAction *>(o))
            w->addAction(action);
    }
    // The properties that need the pages and the items to be there.
    for (const DomNode *property : node.childrenNamed(QStringLiteral("property"))) {
        const QString pname = property->attribute(QStringLiteral("name"));
        if (pname == QLatin1String("currentIndex") || pname == QLatin1String("currentRow") ||
            pname == QLatin1String("currentId"))
            applyProperty(w, pname, *property);
    }
    return w;
}

void UiBuilder::container(QWidget *parent, QWidget *child, const DomNode &childNode) {
    if (auto *window = qobject_cast<QMainWindow *>(parent)) {
        if (auto *bar = qobject_cast<QMenuBar *>(child)) {
            window->setMenuBar(bar);
        } else if (auto *status = qobject_cast<QStatusBar *>(child)) {
            window->setStatusBar(status);
        } else if (auto *tool = qobject_cast<QToolBar *>(child)) {
            bool found = false;
            const QString area = attribute(childNode, "toolBarArea", &found);
            int a = Qt::TopToolBarArea;
            if (found) {
                bool ok = false;
                a = area.toInt(&ok);
                if (!ok)
                    a = enumValue(&Qt::staticMetaObject, "ToolBarArea", area);
            }
            if (attribute(childNode, "toolBarBreak") == QLatin1String("true"))
                window->addToolBarBreak(static_cast<Qt::ToolBarArea>(a));
            window->addToolBar(static_cast<Qt::ToolBarArea>(a), tool);
        } else if (auto *dock = qobject_cast<QDockWidget *>(child)) {
            bool found = false;
            const QString area = attribute(childNode, "dockWidgetArea", &found);
            int a = Qt::LeftDockWidgetArea;
            if (found) {
                bool ok = false;
                a = area.toInt(&ok);
                if (!ok)
                    a = enumValue(&Qt::staticMetaObject, "DockWidgetArea", area);
            }
            window->addDockWidget(static_cast<Qt::DockWidgetArea>(a), dock);
        } else {
            window->setCentralWidget(child);
        }
    } else if (auto *tabs = qobject_cast<QTabWidget *>(parent)) {
        const int i = tabs->addTab(child, attributeIcon(childNode, "icon"), attribute(childNode, "title"));
        const QString tip = attribute(childNode, "toolTip");
        if (!tip.isEmpty())
            tabs->setTabToolTip(i, tip);
        const QString whats = attribute(childNode, "whatsThis");
        if (!whats.isEmpty())
            tabs->setTabWhatsThis(i, whats);
    } else if (auto *box = qobject_cast<QToolBox *>(parent)) {
        const int i = box->addItem(child, attribute(childNode, "label"));
        if (const QIcon icon = attributeIcon(childNode, "icon"); !icon.isNull())
            box->setItemIcon(i, icon);
        const QString tip = attribute(childNode, "toolTip");
        if (!tip.isEmpty())
            box->setItemToolTip(i, tip);
    } else if (auto *stack = qobject_cast<QStackedWidget *>(parent)) {
        stack->addWidget(child);
    } else if (auto *scroll = qobject_cast<QScrollArea *>(parent)) {
        scroll->setWidget(child);
    } else if (auto *splitter = qobject_cast<QSplitter *>(parent)) {
        splitter->addWidget(child);
    } else if (auto *dock = qobject_cast<QDockWidget *>(parent)) {
        dock->setWidget(child);
    } else if (auto *wizard = qobject_cast<QWizard *>(parent)) {
        if (auto *page = qobject_cast<QWizardPage *>(child))
            wizard->addPage(page);
    } else if (auto *mdi = qobject_cast<QMdiArea *>(parent)) {
        mdi->addSubWindow(child);
    } else if (auto *toolbar = qobject_cast<QToolBar *>(parent)) {
        toolbar->addWidget(child);
    } else if (childAdder()) {
        childAdder()(parent, child);
    }
}

std::function<bool(QWidget *, QWidget *)> &UiBuilder::childAdder() {
    static std::function<bool(QWidget *, QWidget *)> adder;
    return adder;
}

void UiBuilder::setChildAdder(std::function<bool(QWidget *parent, QWidget *child)> adder) {
    childAdder() = std::move(adder);
}

QLayout *UiBuilder::layout(const DomNode &node, QObject *parent, QWidget *parentWidget) {
    const QString className = node.attribute(QStringLiteral("class"));
    const QString name = node.attribute(QStringLiteral("name"));
    QLayout *l = createLayout(className, parent, name);
    if (!l) {
        errorText = QStringLiteral("the layout class %1 of %2 is not known").arg(className, name);
        return nullptr;
    }
    if (l->objectName().isEmpty() && !name.isEmpty())
        l->setObjectName(name);
    m_objects.insert(name, l);
    applyProperties(l, node, className, false);
    layoutItems(node, l, parentWidget);
    return l;
}

void UiBuilder::layoutItems(const DomNode &node, QLayout *l, QWidget *parentWidget) {
    auto *box = qobject_cast<QBoxLayout *>(l);
    auto *grid = qobject_cast<QGridLayout *>(l);
    auto *form = qobject_cast<QFormLayout *>(l);
    auto *stacked = qobject_cast<QStackedLayout *>(l);
    auto items = node.childrenNamed(QStringLiteral("item"));
    if (form) // a form layout takes its rows in order, so a row is not set before the ones above it
        std::stable_sort(items.begin(), items.end(), [](const DomNode *a, const DomNode *b) {
            return a->attribute(QStringLiteral("row")).toInt() < b->attribute(QStringLiteral("row")).toInt();
        });
    for (const DomNode *item : items) {
        if (item->children.isEmpty())
            continue;
        const DomNode &content = *item->children.first();
        const int row = item->attribute(QStringLiteral("row")).toInt();
        const int column = item->attribute(QStringLiteral("column")).toInt();
        const int rowSpan =
            item->hasAttribute(QStringLiteral("rowspan")) ? item->attribute(QStringLiteral("rowspan")).toInt() : 1;
        const int colSpan =
            item->hasAttribute(QStringLiteral("colspan")) ? item->attribute(QStringLiteral("colspan")).toInt() : 1;
        Qt::Alignment alignment;
        if (item->hasAttribute(QStringLiteral("alignment"))) {
            const int a = enumValue(&Qt::staticMetaObject, "Alignment", item->attribute(QStringLiteral("alignment")));
            if (a > 0)
                alignment = Qt::Alignment::fromInt(a);
        }
        QWidget *w = nullptr;
        QLayout *sub = nullptr;
        QSpacerItem *spacer = nullptr;
        if (content.tag == QLatin1String("widget")) {
            w = widget(content, parentWidget, nullptr);
            if (!w)
                return;
        } else if (content.tag == QLatin1String("layout")) {
            sub = layout(content, nullptr, parentWidget);
            if (!sub)
                return;
        } else if (content.tag == QLatin1String("spacer")) {
            int orientation = Qt::Horizontal, sizeType = QSizePolicy::Expanding;
            QSize hint(0, 0);
            for (const DomNode *p : content.childrenNamed(QStringLiteral("property"))) {
                const QString pn = p->attribute(QStringLiteral("name"));
                if (p->children.isEmpty())
                    continue;
                const DomNode &e = *p->children.first();
                if (pn == QLatin1String("orientation"))
                    orientation = enumValue(&Qt::staticMetaObject, "Orientation", e.text.trimmed());
                else if (pn == QLatin1String("sizeType"))
                    sizeType = policyValue(e.text.trimmed());
                else if (pn == QLatin1String("sizeHint"))
                    hint = valueOf(e).toSize();
            }
            const auto policy = static_cast<QSizePolicy::Policy>(sizeType);
            spacer = orientation == Qt::Horizontal
                         ? new QSpacerItem(hint.width(), hint.height(), policy, QSizePolicy::Minimum)
                         : new QSpacerItem(hint.width(), hint.height(), QSizePolicy::Minimum, policy);
        } else {
            continue;
        }
        if (box) {
            if (w)
                box->addWidget(w, 0, alignment);
            else if (sub)
                box->addLayout(sub);
            else
                box->addItem(spacer);
        } else if (grid) {
            if (w)
                grid->addWidget(w, row, column, rowSpan, colSpan, alignment);
            else if (sub)
                grid->addLayout(sub, row, column, rowSpan, colSpan, alignment);
            else
                grid->addItem(spacer, row, column, rowSpan, colSpan, alignment);
        } else if (form) {
            // A widget that spans the row is column 0 with colspan 2.
            const auto role =
                colSpan == 2 && column == 0 ? QFormLayout::SpanningRole : static_cast<QFormLayout::ItemRole>(column);
            if (w)
                form->setWidget(row, role, w);
            else if (sub)
                form->setLayout(row, role, sub);
            else
                form->setItem(row, role, spacer);
        } else if (stacked) {
            if (w)
                stacked->addWidget(w);
        }
    }
    auto numbers = [](const QString &list) {
        QList<int> values;
        for (const QString &part : list.split(QLatin1Char(','), Qt::SkipEmptyParts))
            values.append(part.trimmed().toInt());
        return values;
    };
    if (box) {
        const QList<int> stretch = numbers(node.attribute(QStringLiteral("stretch")));
        for (int i = 0; i < int(stretch.size()); ++i)
            box->setStretch(i, stretch.at(i));
    }
    if (grid) {
        const QList<int> rows = numbers(node.attribute(QStringLiteral("rowstretch")));
        for (int i = 0; i < int(rows.size()); ++i)
            grid->setRowStretch(i, rows.at(i));
        const QList<int> columns = numbers(node.attribute(QStringLiteral("columnstretch")));
        for (int i = 0; i < int(columns.size()); ++i)
            grid->setColumnStretch(i, columns.at(i));
        const QList<int> rowMin = numbers(node.attribute(QStringLiteral("rowminimumheight")));
        for (int i = 0; i < int(rowMin.size()); ++i)
            grid->setRowMinimumHeight(i, rowMin.at(i));
        const QList<int> columnMin = numbers(node.attribute(QStringLiteral("columnminimumwidth")));
        for (int i = 0; i < int(columnMin.size()); ++i)
            grid->setColumnMinimumWidth(i, columnMin.at(i));
    }
}

void UiBuilder::actions(const DomNode &node, QObject *parent) {
    const QString name = node.attribute(QStringLiteral("name"));
    if (node.tag == QLatin1String("actiongroup")) {
        QActionGroup *group = createActionGroup(parent, name);
        if (!group)
            return;
        m_objects.insert(name, group);
        applyProperties(group, node, QString(), false);
        for (const DomNode *a : node.childrenNamed(QStringLiteral("action"))) {
            actions(*a, parent);
            if (auto *action = qobject_cast<QAction *>(m_objects.value(a->attribute(QStringLiteral("name")))))
                action->setActionGroup(group);
        }
        return;
    }
    QAction *action = createAction(parent, name);
    if (!action)
        return;
    m_objects.insert(name, action);
    applyProperties(action, node, QString(), false);
}

void UiBuilder::items(QWidget *w, const DomNode &node) {
    // The value of the property `property` of an item. In a tree item a property that is repeated is that of the next
    // column, if it does not say which with a column attribute.
    auto itemValue = [&](const DomNode &item, const char *property, int column = -1) -> QVariant {
        int occurrence = 0;
        for (const DomNode *p : item.childrenNamed(QStringLiteral("property"))) {
            if (p->attribute(QStringLiteral("name")) != QLatin1String(property))
                continue;
            const int thisColumn =
                p->hasAttribute(QStringLiteral("column")) ? p->attribute(QStringLiteral("column")).toInt() : occurrence;
            ++occurrence;
            if (column >= 0 && thisColumn != column)
                continue;
            if (p->children.isEmpty())
                return QVariant();
            const DomNode &e = *p->children.first();
            if (e.tag == QLatin1String("set") || e.tag == QLatin1String("enum")) {
                if (QByteArray(property) == "textAlignment")
                    return enumValue(&Qt::staticMetaObject, "Alignment", e.text.trimmed());
                if (QByteArray(property) == "checkState")
                    return enumValue(&Qt::staticMetaObject, "CheckState", e.text.trimmed());
                if (QByteArray(property) == "flags")
                    return enumValue(&Qt::staticMetaObject, "ItemFlags", e.text.trimmed());
            }
            return valueOf(e);
        }
        return QVariant();
    };
    if (auto *combo = qobject_cast<QComboBox *>(w)) {
        for (const DomNode *item : node.childrenNamed(QStringLiteral("item"))) {
            const QVariant icon = itemValue(*item, "icon");
            combo->addItem(icon.isValid() ? icon.value<QIcon>() : QIcon(), itemValue(*item, "text").toString());
        }
    } else if (auto *list = qobject_cast<QListWidget *>(w)) {
        for (const DomNode *item : node.childrenNamed(QStringLiteral("item"))) {
            auto *it = new QListWidgetItem(list);
            it->setText(itemValue(*item, "text").toString());
            if (QVariant v = itemValue(*item, "icon"); v.isValid())
                it->setIcon(v.value<QIcon>());
            if (QVariant v = itemValue(*item, "toolTip"); v.isValid())
                it->setToolTip(v.toString());
            if (QVariant v = itemValue(*item, "whatsThis"); v.isValid())
                it->setWhatsThis(v.toString());
            if (QVariant v = itemValue(*item, "statusTip"); v.isValid())
                it->setStatusTip(v.toString());
            if (QVariant v = itemValue(*item, "font"); v.isValid())
                it->setFont(v.value<QFont>());
            if (QVariant v = itemValue(*item, "textAlignment"); v.isValid())
                it->setTextAlignment(static_cast<Qt::AlignmentFlag>(v.toInt()));
            if (QVariant v = itemValue(*item, "checkState"); v.isValid())
                it->setCheckState(static_cast<Qt::CheckState>(v.toInt()));
        }
    } else if (auto *tree = qobject_cast<QTreeWidget *>(w)) {
        const auto columns = node.childrenNamed(QStringLiteral("column"));
        tree->setColumnCount(int(columns.size()));
        QStringList labels;
        for (const DomNode *c : columns)
            labels.append(itemValue(*c, "text").toString());
        tree->setHeaderLabels(labels);
        std::function<void(const DomNode &, QTreeWidgetItem *)> addItems = [&](const DomNode &parentNode,
                                                                               QTreeWidgetItem *parentItem) {
            for (const DomNode *item : parentNode.childrenNamed(QStringLiteral("item"))) {
                auto *it = parentItem ? new QTreeWidgetItem(parentItem) : new QTreeWidgetItem(tree);
                for (int col = 0; col < int(columns.size()); ++col) {
                    if (QVariant v = itemValue(*item, "text", col); v.isValid())
                        it->setText(col, v.toString());
                    if (QVariant v = itemValue(*item, "icon", col); v.isValid())
                        it->setIcon(col, v.value<QIcon>());
                    if (QVariant v = itemValue(*item, "toolTip", col); v.isValid())
                        it->setToolTip(col, v.toString());
                }
                addItems(*item, it);
            }
        };
        addItems(node, nullptr);
    } else if (auto *table = qobject_cast<QTableWidget *>(w)) {
        const auto columns = node.childrenNamed(QStringLiteral("column"));
        const auto rows = node.childrenNamed(QStringLiteral("row"));
        table->setColumnCount(int(columns.size()));
        table->setRowCount(int(rows.size()));
        for (int i = 0; i < int(columns.size()); ++i) {
            auto *h = new QTableWidgetItem(itemValue(*columns.at(i), "text").toString());
            table->setHorizontalHeaderItem(i, h);
        }
        for (int i = 0; i < int(rows.size()); ++i) {
            auto *h = new QTableWidgetItem(itemValue(*rows.at(i), "text").toString());
            table->setVerticalHeaderItem(i, h);
        }
        for (const DomNode *item : node.childrenNamed(QStringLiteral("item"))) {
            const int row = item->attribute(QStringLiteral("row")).toInt();
            const int column = item->attribute(QStringLiteral("column")).toInt();
            auto *it = new QTableWidgetItem(itemValue(*item, "text").toString());
            if (QVariant v = itemValue(*item, "icon"); v.isValid())
                it->setIcon(v.value<QIcon>());
            if (QVariant v = itemValue(*item, "toolTip"); v.isValid())
                it->setToolTip(v.toString());
            table->setItem(row, column, it);
        }
    }
    // The attributes of the headers of the item views: horizontalHeaderVisible, headerDefaultSectionSize, ...
    for (const DomNode *a : node.childrenNamed(QStringLiteral("attribute"))) {
        const QString name = a->attribute(QStringLiteral("name"));
        QObject *header = nullptr;
        QString property;
        if (name.startsWith(QLatin1String("horizontalHeader"))) {
            property = name.mid(16);
            if (auto *t = qobject_cast<QTableView *>(w))
                header = t->horizontalHeader();
        } else if (name.startsWith(QLatin1String("verticalHeader"))) {
            property = name.mid(14);
            if (auto *t = qobject_cast<QTableView *>(w))
                header = t->verticalHeader();
        } else if (name.startsWith(QLatin1String("header"))) {
            property = name.mid(6);
            if (auto *t = qobject_cast<QTreeView *>(w))
                header = t->header();
        }
        if (header && !property.isEmpty() && !a->children.isEmpty()) {
            // "DefaultSectionSize" is the property defaultSectionSize of the header.
            property[0] = property.at(0).toLower();
            header->setProperty(property.toUtf8().constData(), valueOf(*a->children.first()));
        }
    }
}

void UiBuilder::finish(const DomNode &ui) {
    // Buddies.
    for (auto it = m_buddies.cbegin(); it != m_buddies.cend(); ++it) {
        auto *label = qobject_cast<QLabel *>(m_objects.value(it.key()));
        auto *buddy = qobject_cast<QWidget *>(m_objects.value(it.value()));
        if (label && buddy)
            label->setBuddy(buddy);
    }
    // Button groups: the buttons say which group they are in, by an attribute.
    if (const DomNode *groups = ui.child(QStringLiteral("buttongroups"))) {
        for (const DomNode *g : groups->childrenNamed(QStringLiteral("buttongroup"))) {
            auto *group = new QButtonGroup(qobject_cast<QObject *>(m_objects.value(m_formClass)));
            const QString name = g->attribute(QStringLiteral("name"));
            group->setObjectName(name);
            m_objects.insert(name, group);
            applyProperties(group, *g, QString(), false);
        }
    }
    for (QObject *o : m_objects) {
        auto *button = qobject_cast<QAbstractButton *>(o);
        if (!button)
            continue;
        const auto it = m_buttonGroups.constFind(button->objectName());
        if (it != m_buttonGroups.cend())
            if (auto *group = qobject_cast<QButtonGroup *>(m_objects.value(it.value())))
                group->addButton(button);
    }
    // Tab order.
    if (const DomNode *stops = ui.child(QStringLiteral("tabstops"))) {
        QWidget *previous = nullptr;
        for (const DomNode *s : stops->childrenNamed(QStringLiteral("tabstop"))) {
            auto *w = qobject_cast<QWidget *>(m_objects.value(s->text.trimmed()));
            if (!w)
                continue;
            if (previous)
                QWidget::setTabOrder(previous, w);
            previous = w;
        }
    }
    // Connections.
    if (designMode)
        return;
    if (const DomNode *connections = ui.child(QStringLiteral("connections"))) {
        for (const DomNode *c : connections->childrenNamed(QStringLiteral("connection"))) {
            QObject *sender = m_objects.value(childText(*c, "sender"));
            QObject *receiver = m_objects.value(childText(*c, "receiver"));
            const QByteArray signal = childText(*c, "signal").toUtf8();
            const QByteArray slot = childText(*c, "slot").toUtf8();
            if (sender && receiver && !signal.isEmpty() && !slot.isEmpty())
                QObject::connect(sender, ("2" + signal).constData(), receiver, ("1" + slot).constData());
        }
    }
}

QWidget *UiBuilder::buildWidget(const DomNode &widgetNode, QWidget *parent, const QHash<QString, QString> &promoted) {
    errorText.clear();
    m_extends = promoted;
    return widget(widgetNode, parent, nullptr);
}

QWidget *UiBuilder::build(const DomNode &ui, QWidget *parentWidget) {
    errorText.clear();
    nodeWidgets.clear();
    m_objects.clear();
    m_buddies.clear();
    m_buttonGroups.clear();
    m_extends.clear();
    m_formClass = childText(ui, "class");
    if (const DomNode *custom = ui.child(QStringLiteral("customwidgets")))
        for (const DomNode *c : custom->childrenNamed(QStringLiteral("customwidget"))) {
            const QString extends = childText(*c, "extends");
            if (!extends.isEmpty())
                m_extends.insert(childText(*c, "class"), extends);
        }
    const DomNode *top = ui.child(QStringLiteral("widget"));
    if (!top) {
        errorText = QStringLiteral("the form has no widget");
        return nullptr;
    }
    // Which group a button belongs to is an attribute of the button.
    std::function<void(const DomNode &)> collect = [&](const DomNode &n) {
        if (n.tag == QLatin1String("widget")) {
            const QString group = attribute(n, "buttonGroup");
            if (!group.isEmpty())
                m_buttonGroups.insert(n.attribute(QStringLiteral("name")), group);
        }
        for (const auto &c : n.children)
            collect(*c);
    };
    collect(*top);
    QWidget *w = widget(*top, parentWidget, nullptr);
    if (!w)
        return nullptr;
    if (!m_objects.contains(m_formClass))
        m_objects.insert(m_formClass, w);
    finish(ui);
    return w;
}

} // namespace QtUiPrivate
