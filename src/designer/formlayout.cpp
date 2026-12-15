// MIT License - see LICENSE
// The structural edits of the form window: laying out, breaking layouts, dropping into layouts, moving widgets between
// containers. Each runs on a copy of the .ui tree and is one undo step that swaps the whole tree and builds the
// widgets again, so that the widgets are always what the tree says.
#include "formdom_p.h"
#include "formwindow_p.h"
#include "uibuilder_p.h"

#include <QtCore/qregularexpression.h>
#include <QtGui/qundostack.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qcombobox.h>
#include <QtWidgets/qformlayout.h>
#include <QtWidgets/qgridlayout.h>
#include <QtWidgets/qlistwidget.h>
#include <QtWidgets/qmainwindow.h>
#include <QtWidgets/qmenu.h>
#include <QtWidgets/qsplitter.h>
#include <QtWidgets/qtablewidget.h>
#include <QtWidgets/qtreewidget.h>
#include <QtWidgets/qwizard.h>
#include <QtDesigner/extension.h>
#include <QtWidgets/qmdiarea.h>
#include <QtWidgets/qmdisubwindow.h>
#include <QtWidgets/qstackedwidget.h>
#include <QtWidgets/qtabwidget.h>
#include <QtWidgets/qtoolbar.h>
#include <QtWidgets/qtoolbox.h>

#include <algorithm>
#include <functional>
#include <memory>

namespace QtDesignerPrivate {

namespace {

DomNode *findWidget(DomNode &n, const QString &name) {
    if (n.tag == QLatin1String("widget") && n.attribute(QStringLiteral("name")) == name)
        return &n;
    for (const auto &c : n.children)
        if (DomNode *f = findWidget(*c, name))
            return f;
    return nullptr;
}

DomNode *findLayout(DomNode &n, const QString &name) {
    if (n.tag == QLatin1String("layout") && n.attribute(QStringLiteral("name")) == name)
        return &n;
    for (const auto &c : n.children)
        if (DomNode *f = findLayout(*c, name))
            return f;
    return nullptr;
}

QString nameOf(const DomNode &n) { return n.attribute(QStringLiteral("name")); }

DomPtr makeNode(const QString &tag, const QString &text = QString()) {
    auto n = std::make_shared<DomNode>();
    n->tag = tag;
    n->text = text;
    return n;
}

DomPtr makeItem(const DomPtr &content, int row = -1, int column = -1, int rowSpan = 1, int colSpan = 1) {
    DomPtr item = makeNode(QStringLiteral("item"));
    if (row >= 0) {
        item->setAttribute(QStringLiteral("row"), QString::number(row));
        item->setAttribute(QStringLiteral("column"), QString::number(column));
        if (rowSpan > 1)
            item->setAttribute(QStringLiteral("rowspan"), QString::number(rowSpan));
        if (colSpan > 1)
            item->setAttribute(QStringLiteral("colspan"), QString::number(colSpan));
    }
    item->children.append(content);
    return item;
}

DomPtr numberProperty(const QString &name, int value) {
    DomPtr p = makeNode(QStringLiteral("property"));
    p->setAttribute(QStringLiteral("name"), name);
    p->append(QStringLiteral("number"), QString::number(value));
    return p;
}

void removeGeometry(DomNode &w) {
    const int i = propertyIndex(w, QStringLiteral("geometry"));
    if (i >= 0)
        w.children.removeAt(i);
}

void setGeometryNode(DomNode &w, const QRect &r) {
    const int i = propertyIndex(w, QStringLiteral("geometry"));
    if (i >= 0)
        w.children[i] = rectElement(QStringLiteral("geometry"), r);
    else
        w.children.insert(propertyInsertPosition(w), rectElement(QStringLiteral("geometry"), r));
}

QString freeName(const QString &base, const QSet<QString> &used) {
    if (!used.contains(base))
        return base;
    for (int n = 2;; ++n)
        if (!used.contains(base + QLatin1Char('_') + QString::number(n)))
            return base + QLatin1Char('_') + QString::number(n);
}

QString layoutClass(LayoutKind kind) {
    switch (kind) {
    case LayoutKind::Horizontal:
        return QStringLiteral("QHBoxLayout");
    case LayoutKind::Vertical:
        return QStringLiteral("QVBoxLayout");
    case LayoutKind::Grid:
        return QStringLiteral("QGridLayout");
    default:
        return QStringLiteral("QFormLayout");
    }
}

QString layoutBaseName(const QString &cls) {
    if (cls == QLatin1String("QHBoxLayout"))
        return QStringLiteral("horizontalLayout");
    if (cls == QLatin1String("QVBoxLayout"))
        return QStringLiteral("verticalLayout");
    if (cls == QLatin1String("QGridLayout"))
        return QStringLiteral("gridLayout");
    return QStringLiteral("formLayout");
}

// A widget to arrange, with the rectangle it has in its container.
struct Entry {
    QString name;
    DomPtr node;
    QRect rect;
};

// The sorted starting points of the rows or columns; values closer than `tolerance` are one.
QList<int> clusterStarts(QList<int> values, int tolerance) {
    std::sort(values.begin(), values.end());
    QList<int> out;
    for (int v : values)
        if (out.isEmpty() || v - out.last() > tolerance)
            out.append(v);
    return out;
}

int clusterIndex(const QList<int> &starts, int value, int tolerance) {
    int index = 0;
    for (int i = 0; i < starts.size(); ++i)
        if (starts.at(i) <= value + tolerance)
            index = i;
    return index;
}

// The <layout> that arranges the entries; the widgets are moved into it, without their geometry.
DomPtr buildLayout(LayoutKind kind, QList<Entry> entries, const QString &name, const QSize &containerSize) {
    DomPtr layout = makeNode(QStringLiteral("layout"));
    layout->setAttribute(QStringLiteral("class"), layoutClass(kind));
    layout->setAttribute(QStringLiteral("name"), name);
    for (Entry &e : entries)
        removeGeometry(*e.node);
    switch (kind) {
    case LayoutKind::Horizontal:
    case LayoutKind::Vertical: {
        const bool horizontal = kind == LayoutKind::Horizontal;
        std::stable_sort(entries.begin(), entries.end(), [&](const Entry &a, const Entry &b) {
            return horizontal ? (a.rect.x() != b.rect.x() ? a.rect.x() < b.rect.x() : a.rect.y() < b.rect.y())
                              : (a.rect.y() != b.rect.y() ? a.rect.y() < b.rect.y() : a.rect.x() < b.rect.x());
        });
        for (const Entry &e : entries)
            layout->children.append(makeItem(e.node));
        break;
    }
    case LayoutKind::Grid: {
        QList<int> lefts, tops;
        for (const Entry &e : entries) {
            lefts << e.rect.left();
            tops << e.rect.top();
        }
        const int tolerance = 6;
        const QList<int> cols = clusterStarts(lefts, tolerance), rows = clusterStarts(tops, tolerance);
        for (const Entry &e : entries) {
            const int c = clusterIndex(cols, e.rect.left(), tolerance), r = clusterIndex(rows, e.rect.top(), tolerance);
            int cs = 1, rs = 1;
            for (int s : cols)
                if (s > e.rect.left() + tolerance && s < e.rect.right() - tolerance)
                    ++cs;
            for (int s : rows)
                if (s > e.rect.top() + tolerance && s < e.rect.bottom() - tolerance)
                    ++rs;
            layout->children.append(makeItem(e.node, r, c, rs, cs));
        }
        break;
    }
    default: {
        std::stable_sort(entries.begin(), entries.end(),
                         [](const Entry &a, const Entry &b) { return a.rect.y() < b.rect.y(); });
        // Widgets whose centre is in the vertical extent of the first of a row belong to the row.
        int row = 0;
        for (qsizetype i = 0; i < entries.size();) {
            const Entry &first = entries.at(i);
            QList<Entry> inRow{first};
            qsizetype j = i + 1;
            while (j < entries.size() && entries.at(j).rect.center().y() <= first.rect.bottom() &&
                   entries.at(j).rect.center().y() >= first.rect.top()) {
                inRow << entries.at(j);
                ++j;
            }
            std::sort(inRow.begin(), inRow.end(),
                      [](const Entry &a, const Entry &b) { return a.rect.x() < b.rect.x(); });
            if (inRow.size() == 1) {
                const Entry &only = inRow.first();
                if (only.rect.width() * 10 > containerSize.width() * 6)
                    layout->children.append(makeItem(only.node, row, 0, 1, 2)); // spans the row
                else
                    layout->children.append(makeItem(only.node, row, 1));
                ++row;
            } else {
                layout->children.append(makeItem(inRow.at(0).node, row, 0));
                layout->children.append(makeItem(inRow.at(1).node, row, 1));
                ++row;
                for (qsizetype k = 2; k < inRow.size(); ++k)
                    layout->children.append(makeItem(inRow.at(k).node, row++, 1));
            }
            i = j;
        }
        break;
    }
    }
    return layout;
}

void removeNodes(DomNode &parent, const QList<DomPtr> &nodes) {
    parent.children.removeIf([&](const DomPtr &c) { return nodes.contains(c); });
}

// What the form says about widgets that are gone: the tab order, the connections, the buddies.
void pruneReferences(DomNode &ui, const QSet<QString> &gone) {
    if (DomNode *stops = ui.child(QStringLiteral("tabstops")))
        stops->children.removeIf([&](const DomPtr &c) { return gone.contains(c->text.trimmed()); });
    if (DomNode *connections = ui.child(QStringLiteral("connections")))
        connections->children.removeIf([&](const DomPtr &c) {
            for (const char *tag : {"sender", "receiver"})
                if (const DomNode *e = c->child(QString::fromLatin1(tag)))
                    if (gone.contains(e->text.trimmed()))
                        return true;
            return false;
        });
    std::function<void(DomNode &)> buddies = [&](DomNode &n) {
        n.children.removeIf([&](const DomPtr &c) {
            return c->tag == QLatin1String("property") &&
                   c->attribute(QStringLiteral("name")) == QLatin1String("buddy") && !c->children.isEmpty() &&
                   gone.contains(c->children.first()->text.trimmed());
        });
        for (const auto &c : n.children)
            buddies(*c);
    };
    buddies(ui);
}

// The widget nodes below a layout, in the order of the layout, and the layout items that hold them.
void layoutWidgets(const DomNode &layout, QList<DomPtr> &widgets) {
    for (const auto &item : layout.children) {
        if (item->tag != QLatin1String("item") || item->children.isEmpty())
            continue;
        const DomPtr &content = item->children.first();
        if (content->tag == QLatin1String("widget"))
            widgets.append(content);
        else if (content->tag == QLatin1String("layout"))
            layoutWidgets(*content, widgets);
    }
}

// Where in the <layout> the new item goes, as the number of the child.
void applySlot(DomNode &layout, const DropSlot &s, const DomPtr &content) {
    QList<int> itemChildren;
    for (int i = 0; i < layout.children.size(); ++i)
        if (layout.children.at(i)->tag == QLatin1String("item"))
            itemChildren << i;
    auto number = [](const DomNode &n, const char *attribute, int fallback) {
        return n.hasAttribute(QString::fromLatin1(attribute)) ? n.attribute(QString::fromLatin1(attribute)).toInt()
                                                              : fallback;
    };
    if (s.kind == DropSlot::Box) {
        const int index = std::clamp(s.index, 0, int(itemChildren.size()));
        const int pos = index < itemChildren.size() ? itemChildren.at(index)
                        : itemChildren.isEmpty()    ? int(layout.children.size())
                                                    : itemChildren.last() + 1;
        layout.children.insert(pos, makeItem(content));
        if (layout.hasAttribute(QStringLiteral("stretch"))) {
            QStringList parts = layout.attribute(QStringLiteral("stretch")).split(QLatin1Char(','));
            parts.insert(std::min(index, int(parts.size())), QStringLiteral("0"));
            layout.setAttribute(QStringLiteral("stretch"), parts.join(QLatin1Char(',')));
        }
    } else if (s.kind == DropSlot::Grid) {
        for (int i : itemChildren) {
            DomNode &item = *layout.children.at(i);
            const int r = number(item, "row", 0), c = number(item, "column", 0);
            const int rs = number(item, "rowspan", 1), cs = number(item, "colspan", 1);
            if (s.newRow) {
                if (r >= s.row)
                    item.setAttribute(QStringLiteral("row"), QString::number(r + 1));
                else if (r + rs > s.row)
                    item.setAttribute(QStringLiteral("rowspan"), QString::number(rs + 1));
            }
            if (s.newColumn) {
                if (c >= s.column)
                    item.setAttribute(QStringLiteral("column"), QString::number(c + 1));
                else if (c + cs > s.column)
                    item.setAttribute(QStringLiteral("colspan"), QString::number(cs + 1));
            }
        }
        layout.children.append(makeItem(content, s.row, s.column));
    } else if (s.kind == DropSlot::Form) {
        for (int i : itemChildren) {
            DomNode &item = *layout.children.at(i);
            const int r = number(item, "row", 0);
            if (r >= s.index)
                item.setAttribute(QStringLiteral("row"), QString::number(r + 1));
        }
        layout.children.append(makeItem(content, s.index, 1));
    }
}

QSet<QString> allNames(const DomNode &ui) {
    QSet<QString> used;
    collectNames(ui, used);
    if (const DomNode *cls = ui.child(QStringLiteral("class")))
        used.insert(cls->text.trimmed());
    return used;
}

DomPtr widgetNode(const QString &className, const QString &name, const QRect *geometry) {
    DomPtr node = makeNode(QStringLiteral("widget"));
    node->setAttribute(QStringLiteral("class"), className);
    node->setAttribute(QStringLiteral("name"), name);
    if (geometry)
        node->children.append(rectElement(QStringLiteral("geometry"), *geometry));
    const QString text = defaultText(className);
    if (!text.isEmpty()) {
        DomPtr p = makeNode(QStringLiteral("property"));
        p->setAttribute(QStringLiteral("name"),
                        className == QLatin1String("QGroupBox") ? QStringLiteral("title") : QStringLiteral("text"));
        p->append(QStringLiteral("string"), text);
        node->children.append(p);
    }
    applyPluginDefaults(*node, className);
    return node;
}

DomPtr emptyLayout(const QString &className, const QString &name) {
    DomPtr layout = makeNode(QStringLiteral("layout"));
    layout->setAttribute(QStringLiteral("class"), className);
    layout->setAttribute(QStringLiteral("name"), name);
    return layout;
}

DomPtr spacerNode(bool horizontal, const QString &name) {
    DomPtr s = makeNode(QStringLiteral("spacer"));
    s->setAttribute(QStringLiteral("name"), name);
    DomPtr orientation = makeNode(QStringLiteral("property"));
    orientation->setAttribute(QStringLiteral("name"), QStringLiteral("orientation"));
    orientation->append(QStringLiteral("enum"), horizontal ? QStringLiteral("Qt::Orientation::Horizontal")
                                                           : QStringLiteral("Qt::Orientation::Vertical"));
    s->children.append(orientation);
    DomPtr hint = makeNode(QStringLiteral("property"));
    hint->setAttribute(QStringLiteral("name"), QStringLiteral("sizeHint"));
    hint->setAttribute(QStringLiteral("stdset"), QStringLiteral("0"));
    DomNode *size = hint->append(QStringLiteral("size"));
    size->append(QStringLiteral("width"), horizontal ? QStringLiteral("40") : QStringLiteral("20"));
    size->append(QStringLiteral("height"), horizontal ? QStringLiteral("20") : QStringLiteral("40"));
    s->children.append(hint);
    return s;
}

const QStringList layoutPropertyNames{QStringLiteral("leftMargin"),     QStringLiteral("topMargin"),
                                      QStringLiteral("rightMargin"),    QStringLiteral("bottomMargin"),
                                      QStringLiteral("spacing"),        QStringLiteral("horizontalSpacing"),
                                      QStringLiteral("verticalSpacing")};

class ModelCommand : public QUndoCommand {
public:
    ModelCommand(FormWindow *fw, DomPtr before, DomPtr after, QStringList selBefore, QStringList selAfter,
                 const QString &text)
        : QUndoCommand(text), m_fw(fw), m_before(std::move(before)), m_after(std::move(after)),
          m_selBefore(std::move(selBefore)), m_selAfter(std::move(selAfter)) {}
    void redo() override { m_fw->replaceUi(m_after, m_selAfter); }
    void undo() override { m_fw->replaceUi(m_before, m_selBefore); }

private:
    FormWindow *m_fw;
    DomPtr m_before, m_after;
    QStringList m_selBefore, m_selAfter;
};

} // namespace

bool FormWindow::isLayoutClass(const QString &className) {
    return className == QLatin1String("QVBoxLayout") || className == QLatin1String("QHBoxLayout") ||
           className == QLatin1String("QGridLayout") || className == QLatin1String("QFormLayout");
}

bool FormWindow::isSpacerClass(const QString &className) {
    return className == QLatin1String("@HorizontalSpacer") || className == QLatin1String("@VerticalSpacer");
}

QWidget *FormWindow::insertLayoutWidget(const QString &className, QWidget *parent, const QPoint &pos) {
    const QString parentName = parent->objectName();
    const QSize g = m_snap ? m_grid : QSize(1, 1);
    const QPoint at(int(std::lround(double(pos.x()) / g.width())) * g.width(),
                    int(std::lround(double(pos.y()) / g.height())) * g.height());
    QString name;
    pushModelEdit(tr("Insert Layout"), [&](DomNode &ui, QStringList &selection) {
        DomNode *p = findWidget(ui, parentName);
        if (!p)
            return false;
        const QSet<QString> used = allNames(ui);
        name = freeName(QStringLiteral("layoutWidget"), used);
        const QRect geometry(at, QSize(100, 80));
        DomPtr wrapper = widgetNode(QStringLiteral("QWidget"), name, &geometry);
        QSet<QString> withWrapper = used;
        withWrapper.insert(name);
        DomPtr layout = emptyLayout(className, freeName(layoutBaseName(className), withWrapper));
        int at2 = 0;
        for (const char *margin : {"leftMargin", "topMargin", "rightMargin", "bottomMargin"})
            layout->children.insert(at2++, numberProperty(QString::fromLatin1(margin), 0));
        wrapper->children.append(layout);
        p->children.append(wrapper);
        selection = {name};
        return true;
    });
    return name.isEmpty() ? nullptr : widgetNamed(name);
}

void FormWindow::replaceUi(const DomPtr &ui, const QStringList &selectedNames) {
    m_ui = cloneNode(*ui);
    rebuildWidgets(selectedNames);
}

void FormWindow::rebuildWidgets(const QStringList &selectedNames) {
    UiBuilder builder;
    builder.designMode = true;
    QWidget *main = builder.build(*m_ui, this);
    if (!main)
        return;
    const auto old = m_nodeOf.keys();
    for (const QWidget *w : old)
        emit objectRemoved(const_cast<QWidget *>(w));
    m_selection.clear();
    m_nodeOf.clear();
    m_widgetOf.clear();
    delete m_main;
    m_main = main;
    main->setWindowFlags(Qt::Widget);
    main->move(0, 0);
    registerWidgets(builder.nodeWidgets);
    main->show();
    raiseOverlay();
    fitToMain();
    QList<QWidget *> picked;
    for (const QString &n : selectedNames)
        if (QWidget *w = widgetNamed(n))
            picked << w;
    m_selection = picked;
    emit selectionChanged();
    noteStructureChanged();
}

void FormWindow::pushModelEdit(const QString &text,
                               const std::function<bool(DomNode &ui, QStringList &selection)> &transform) {
    if (!m_ui)
        return;
    DomPtr before = cloneNode(*m_ui), after = cloneNode(*m_ui);
    QStringList selAfter;
    if (!transform(*after, selAfter))
        return;
    QStringList selBefore;
    for (const QWidget *w : m_selection)
        selBefore << w->objectName();
    m_stack->push(new ModelCommand(this, before, after, selBefore, selAfter, text));
}

// ---------------------------------------------------------------------------------------------------- pages

namespace {

enum class PageKind { None, Tab, Stack, Box, Wizard, Mdi, Plugin };

PageKind pageKindOf(const QWidget *w) {
    if (qobject_cast<const QTabWidget *>(w))
        return PageKind::Tab;
    if (qobject_cast<const QStackedWidget *>(w))
        return PageKind::Stack;
    if (qobject_cast<const QToolBox *>(w))
        return PageKind::Box;
    if (qobject_cast<const QWizard *>(w))
        return PageKind::Wizard;
    if (qobject_cast<const QMdiArea *>(w))
        return PageKind::Mdi;
    // A widget of a plugin that has a container extension.
    if (w && FormWindow::extensionManager() &&
        qt_extension<QDesignerContainerExtension>(FormWindow::extensionManager(), const_cast<QWidget *>(w)))
        return PageKind::Plugin;
    return PageKind::None;
}

QList<DomNode *> pageNodes(DomNode &owner) {
    QList<DomNode *> pages;
    for (const DomPtr &c : owner.children)
        if (c->tag == QLatin1String("widget"))
            pages << c.get();
    return pages;
}

// The owners whose current page is not a property: the pages of an MDI area and of a plugin widget.
bool isPlainPages(const DomNode &owner) {
    const QString cls = owner.attribute(QStringLiteral("class"));
    static const QSet<QString> known{QStringLiteral("QTabWidget"), QStringLiteral("QStackedWidget"),
                                     QStringLiteral("QToolBox"), QStringLiteral("QWizard")};
    return !known.contains(cls);
}

void setCurrentIndexNode(DomNode &owner, int index) {
    // A wizard names its current page by id, and its pages have the ids 0, 1, 2... in the order they were added.
    const QString name = owner.attribute(QStringLiteral("class")) == QLatin1String("QWizard")
                             ? QStringLiteral("currentId")
                             : QStringLiteral("currentIndex");
    const int i = propertyIndex(owner, name);
    if (i >= 0)
        owner.children.removeAt(i);
    if (index > 0 && !isPlainPages(owner))
        owner.children.insert(i >= 0 ? i : propertyInsertPosition(owner), numberProperty(name, index));
}

DomPtr attributeNode(const QString &name, const QString &text) {
    DomPtr a = makeNode(QStringLiteral("attribute"));
    a->setAttribute(QStringLiteral("name"), name);
    a->append(QStringLiteral("string"), text);
    return a;
}

} // namespace

QWidget *FormWindow::pagesOwner(QWidget *widget) const {
    if (!widget)
        return nullptr;
    if (pageKindOf(widget) != PageKind::None)
        return widget;
    QWidget *p = formParent(widget);
    return p && pageKindOf(p) != PageKind::None ? p : nullptr;
}

int FormWindow::pageIndex(QWidget *page) const {
    QWidget *owner = pagesOwner(page);
    if (!owner || owner == page)
        return -1;
    if (auto *tabs = qobject_cast<QTabWidget *>(owner))
        return tabs->indexOf(page);
    if (auto *stack = qobject_cast<QStackedWidget *>(owner))
        return stack->indexOf(page);
    if (auto *wizard = qobject_cast<QWizard *>(owner)) {
        const QList<int> ids = wizard->pageIds();
        for (int i = 0; i < ids.size(); ++i)
            if (wizard->page(ids.at(i)) == page)
                return i;
        return -1;
    }
    if (auto *mdi = qobject_cast<QMdiArea *>(owner)) {
        const auto windows = mdi->subWindowList(QMdiArea::CreationOrder);
        for (qsizetype i = 0; i < windows.size(); ++i)
            if (windows.at(i)->widget() == page)
                return int(i);
        return -1;
    }
    if (auto *ext = qt_extension<QDesignerContainerExtension>(FormWindow::extensionManager(), owner)) {
        for (int i = 0; i < ext->count(); ++i)
            if (ext->widget(i) == page)
                return i;
        return -1;
    }
    return qobject_cast<QToolBox *>(owner)->indexOf(page);
}

QWidget *FormWindow::insertPage(QWidget *owner, int index) {
    const PageKind kind = pageKindOf(owner);
    if (kind == PageKind::None || !nodeOf(owner))
        return nullptr;
    const QString ownerName = owner->objectName();
    QString newName;
    pushModelEdit(tr("Add Page"), [&](DomNode &ui, QStringList &selection) {
        DomNode *o = findWidget(ui, ownerName);
        if (!o)
            return false;
        const QList<DomNode *> pages = pageNodes(*o);
        const int at = index < 0 || index > pages.size() ? int(pages.size()) : index;
        newName = freeName(kind == PageKind::Tab ? QStringLiteral("tab") : QStringLiteral("page"), allNames(ui));
        const QRect mdiRect(0, 0, 200, 120);
        DomPtr page = widgetNode(kind == PageKind::Wizard ? QStringLiteral("QWizardPage") : QStringLiteral("QWidget"),
                                 newName, kind == PageKind::Mdi || kind == PageKind::Plugin ? &mdiRect : nullptr);
        const QString number = QString::number(pages.size() + 1);
        if (kind == PageKind::Tab)
            page->children.append(attributeNode(QStringLiteral("title"), tr("Tab %1").arg(number)));
        else if (kind == PageKind::Box)
            page->children.append(attributeNode(QStringLiteral("label"), tr("Page %1").arg(number)));
        else if (kind == PageKind::Wizard) {
            DomPtr title = makeNode(QStringLiteral("property"));
            title->setAttribute(QStringLiteral("name"), QStringLiteral("title"));
            title->append(QStringLiteral("string"), tr("Page %1").arg(number));
            page->children.append(title);
        }
        // Before the page that is there, or after the last widget child.
        auto childIndex = [&](const DomNode *n) {
            for (qsizetype i = 0; i < o->children.size(); ++i)
                if (o->children.at(i).get() == n)
                    return i;
            return qsizetype(o->children.size() - 1);
        };
        qsizetype position = o->children.size();
        if (at < pages.size())
            position = childIndex(pages.at(at));
        else if (!pages.isEmpty())
            position = childIndex(pages.last()) + 1;
        o->children.insert(position, page);
        setCurrentIndexNode(*o, at);
        selection = {newName};
        return true;
    });
    return widgetNamed(newName);
}

void FormWindow::removePage(QWidget *owner, int index) {
    if (pageKindOf(owner) == PageKind::None || !nodeOf(owner))
        return;
    const QString ownerName = owner->objectName();
    pushModelEdit(tr("Delete Page"), [&](DomNode &ui, QStringList &selection) {
        DomNode *o = findWidget(ui, ownerName);
        if (!o)
            return false;
        const QList<DomNode *> pages = pageNodes(*o);
        if (index < 0 || index >= pages.size())
            return false;
        QSet<QString> gone;
        std::function<void(const DomNode &)> collect = [&](const DomNode &n) {
            if (n.tag == QLatin1String("widget"))
                gone.insert(nameOf(n));
            for (const DomPtr &c : n.children)
                collect(*c);
        };
        collect(*pages.at(index));
        DomNode *victim = pages.at(index);
        o->children.removeIf([&](const DomPtr &c) { return c.get() == victim; });
        pruneReferences(ui, gone);
        setCurrentIndexNode(*o, qMin(index, int(pages.size()) - 2));
        selection = {ownerName};
        return true;
    });
}

void FormWindow::movePage(QWidget *owner, int from, int to) {
    if (pageKindOf(owner) == PageKind::None || !nodeOf(owner))
        return;
    const QString ownerName = owner->objectName();
    pushModelEdit(tr("Change Page Order"), [&](DomNode &ui, QStringList &selection) {
        DomNode *o = findWidget(ui, ownerName);
        if (!o)
            return false;
        const QList<DomNode *> pages = pageNodes(*o);
        if (from == to || from < 0 || to < 0 || from >= pages.size() || to >= pages.size())
            return false;
        QList<DomPtr> order;
        for (DomNode *p : pages)
            for (const DomPtr &c : o->children)
                if (c.get() == p)
                    order << c;
        order.move(from, to);
        // The widget children keep their places among the other children.
        qsizetype k = 0;
        for (DomPtr &c : o->children)
            if (c->tag == QLatin1String("widget"))
                c = order.at(k++);
        setCurrentIndexNode(*o, to);
        selection = {order.at(to)->attribute(QStringLiteral("name"))};
        return true;
    });
}

// ------------------------------------------------------------------------------------------------- main window

namespace {

DomNode *childWidgetOfClass(DomNode &parent, const QString &cls) {
    for (const DomPtr &c : parent.children)
        if (c->tag == QLatin1String("widget") && c->attribute(QStringLiteral("class")) == cls)
            return c.get();
    return nullptr;
}

// The name of a thing made from a title: prefix + the words of the title, as Designer does (menuFile, actionSave_As).
QString nameFromTitle(const QString &prefix, const QString &title) {
    QString name = prefix;
    bool upper = true;
    for (const QChar c : title) {
        if (!c.isLetterOrNumber()) {
            upper = true;
            continue;
        }
        name += upper ? c.toUpper() : c;
        upper = false;
    }
    return name == prefix ? prefix + QStringLiteral("_") : name;
}

// Where a new part goes: after the last child widget.
qsizetype afterWidgets(const DomNode &n) {
    qsizetype at = 0;
    for (qsizetype i = 0; i < n.children.size(); ++i)
        if (n.children.at(i)->tag == QLatin1String("widget"))
            at = i + 1;
    return at;
}

} // namespace

bool FormWindow::isMainWindow(const QWidget *widget) const { return qobject_cast<const QMainWindow *>(widget); }

bool FormWindow::hasMenuBar(const QWidget *mainWindow) const {
    const DomNode *n = nodeOf(mainWindow);
    for (const DomNode *c : n ? n->childrenNamed(QStringLiteral("widget")) : QList<const DomNode *>())
        if (c->attribute(QStringLiteral("class")) == QLatin1String("QMenuBar"))
            return true;
    return false;
}

bool FormWindow::hasStatusBar(const QWidget *mainWindow) const {
    const DomNode *n = nodeOf(mainWindow);
    for (const DomNode *c : n ? n->childrenNamed(QStringLiteral("widget")) : QList<const DomNode *>())
        if (c->attribute(QStringLiteral("class")) == QLatin1String("QStatusBar"))
            return true;
    return false;
}

void FormWindow::setMenuBar(QWidget *mainWindow, bool present) {
    if (!isMainWindow(mainWindow) || !nodeOf(mainWindow) || hasMenuBar(mainWindow) == present)
        return;
    const QString owner = mainWindow->objectName();
    const int width = mainWindow->width();
    pushModelEdit(present ? tr("Create Menu Bar") : tr("Remove Menu Bar"), [&](DomNode &ui, QStringList &selection) {
        DomNode *w = findWidget(ui, owner);
        if (!w)
            return false;
        if (present) {
            const QString name = freeName(QStringLiteral("menubar"), allNames(ui));
            DomPtr bar = widgetNode(QStringLiteral("QMenuBar"), name, nullptr);
            bar->children.append(rectElement(QStringLiteral("geometry"), QRect(0, 0, width, 30)));
            w->children.insert(afterWidgets(*w), bar);
        } else {
            DomNode *bar = childWidgetOfClass(*w, QStringLiteral("QMenuBar"));
            QSet<QString> gone;
            std::function<void(const DomNode &)> collect = [&](const DomNode &n) {
                if (n.tag == QLatin1String("widget"))
                    gone.insert(nameOf(n));
                for (const DomPtr &c : n.children)
                    collect(*c);
            };
            collect(*bar);
            w->children.removeIf([&](const DomPtr &c) { return c.get() == bar; });
            pruneReferences(ui, gone);
        }
        selection = {owner};
        return true;
    });
}

void FormWindow::setStatusBar(QWidget *mainWindow, bool present) {
    if (!isMainWindow(mainWindow) || !nodeOf(mainWindow) || hasStatusBar(mainWindow) == present)
        return;
    const QString owner = mainWindow->objectName();
    pushModelEdit(present ? tr("Create Status Bar") : tr("Remove Status Bar"),
                  [&](DomNode &ui, QStringList &selection) {
                      DomNode *w = findWidget(ui, owner);
                      if (!w)
                          return false;
                      if (present) {
                          const QString name = freeName(QStringLiteral("statusbar"), allNames(ui));
                          w->children.insert(afterWidgets(*w), widgetNode(QStringLiteral("QStatusBar"), name, nullptr));
                      } else {
                          DomNode *bar = childWidgetOfClass(*w, QStringLiteral("QStatusBar"));
                          w->children.removeIf([&](const DomPtr &c) { return c.get() == bar; });
                      }
                      selection = {owner};
                      return true;
                  });
}

QWidget *FormWindow::addToolBar(QWidget *mainWindow, const QString &area) {
    if (!isMainWindow(mainWindow) || !nodeOf(mainWindow))
        return nullptr;
    const QString owner = mainWindow->objectName();
    QString newName;
    pushModelEdit(tr("Add Tool Bar"), [&](DomNode &ui, QStringList &selection) {
        DomNode *w = findWidget(ui, owner);
        if (!w)
            return false;
        newName = freeName(QStringLiteral("toolBar"), allNames(ui));
        DomPtr bar = widgetNode(QStringLiteral("QToolBar"), newName, nullptr);
        DomPtr windowTitle = makeNode(QStringLiteral("property"));
        windowTitle->setAttribute(QStringLiteral("name"), QStringLiteral("windowTitle"));
        windowTitle->append(QStringLiteral("string"), newName);
        bar->children.append(windowTitle);
        DomPtr areaAttr = makeNode(QStringLiteral("attribute"));
        areaAttr->setAttribute(QStringLiteral("name"), QStringLiteral("toolBarArea"));
        areaAttr->append(QStringLiteral("enum"), QStringLiteral("Qt::") + area);
        bar->children.append(areaAttr);
        DomPtr breakAttr = makeNode(QStringLiteral("attribute"));
        breakAttr->setAttribute(QStringLiteral("name"), QStringLiteral("toolBarBreak"));
        breakAttr->append(QStringLiteral("bool"), QStringLiteral("false"));
        bar->children.append(breakAttr);
        w->children.insert(afterWidgets(*w), bar);
        selection = {newName};
        return true;
    });
    return widgetNamed(newName);
}

QWidget *FormWindow::addDockWidget(QWidget *mainWindow, const QString &area) {
    if (!isMainWindow(mainWindow) || !nodeOf(mainWindow))
        return nullptr;
    const QString owner = mainWindow->objectName();
    QString newName;
    pushModelEdit(tr("Add Dock Widget"), [&](DomNode &ui, QStringList &selection) {
        DomNode *w = findWidget(ui, owner);
        if (!w)
            return false;
        const QSet<QString> used = allNames(ui);
        newName = freeName(QStringLiteral("dockWidget"), used);
        DomPtr dock = widgetNode(QStringLiteral("QDockWidget"), newName, nullptr);
        DomPtr title = makeNode(QStringLiteral("property"));
        title->setAttribute(QStringLiteral("name"), QStringLiteral("windowTitle"));
        title->append(QStringLiteral("string"), newName);
        dock->children.append(title);
        DomPtr areaAttr = makeNode(QStringLiteral("attribute"));
        areaAttr->setAttribute(QStringLiteral("name"), QStringLiteral("dockWidgetArea"));
        areaAttr->append(QStringLiteral("number"),
                         QString::number(area == QLatin1String("RightDockWidgetArea")    ? 2
                                         : area == QLatin1String("TopDockWidgetArea")    ? 4
                                         : area == QLatin1String("BottomDockWidgetArea") ? 8
                                                                                         : 1));
        dock->children.append(areaAttr);
        dock->children.append(
            widgetNode(QStringLiteral("QWidget"), freeName(newName + QStringLiteral("Contents"), used), nullptr));
        w->children.insert(afterWidgets(*w), dock);
        selection = {newName};
        return true;
    });
    return widgetNamed(newName);
}

QObject *FormWindow::addMenu(QWidget *mainWindow, const QString &title) {
    if (!isMainWindow(mainWindow) || !nodeOf(mainWindow) || title.trimmed().isEmpty())
        return nullptr;
    if (!hasMenuBar(mainWindow))
        setMenuBar(mainWindow, true);
    const QString owner = mainWindow->objectName();
    QString newName;
    pushModelEdit(tr("Add Menu"), [&](DomNode &ui, QStringList &selection) {
        DomNode *w = findWidget(ui, owner);
        DomNode *bar = w ? childWidgetOfClass(*w, QStringLiteral("QMenuBar")) : nullptr;
        if (!bar)
            return false;
        newName = freeName(nameFromTitle(QStringLiteral("menu"), title), allNames(ui));
        DomPtr menu = makeNode(QStringLiteral("widget"));
        menu->setAttribute(QStringLiteral("class"), QStringLiteral("QMenu"));
        menu->setAttribute(QStringLiteral("name"), newName);
        DomPtr titleProperty = makeNode(QStringLiteral("property"));
        titleProperty->setAttribute(QStringLiteral("name"), QStringLiteral("title"));
        titleProperty->append(QStringLiteral("string"), title);
        menu->children.append(titleProperty);
        bar->children.insert(afterWidgets(*bar), menu);
        DomPtr add = makeNode(QStringLiteral("addaction"));
        add->setAttribute(QStringLiteral("name"), newName);
        bar->children.append(add);
        selection = {owner};
        return true;
    });
    QPointer<QObject> found;
    for (QWidget *w : formWidgets())
        if (w->objectName() == newName)
            found = w;
    return found;
}

void FormWindow::addMenuAction(QWidget *mainWindow, const QString &menuName, const QString &text) {
    if (!isMainWindow(mainWindow) || !nodeOf(mainWindow))
        return;
    const QString owner = mainWindow->objectName();
    pushModelEdit(tr("Add Action"), [&](DomNode &ui, QStringList &selection) {
        DomNode *w = findWidget(ui, owner);
        DomNode *menu = w ? findWidget(*w, menuName) : nullptr;
        if (!menu)
            return false;
        DomPtr add = makeNode(QStringLiteral("addaction"));
        if (text.isEmpty()) {
            add->setAttribute(QStringLiteral("name"), QStringLiteral("separator"));
        } else {
            const QString name = freeName(nameFromTitle(QStringLiteral("action"), text), allNames(ui));
            DomPtr action = makeNode(QStringLiteral("action"));
            action->setAttribute(QStringLiteral("name"), name);
            DomPtr textProperty = makeNode(QStringLiteral("property"));
            textProperty->setAttribute(QStringLiteral("name"), QStringLiteral("text"));
            textProperty->append(QStringLiteral("string"), text);
            action->children.append(textProperty);
            // Actions are listed before the widgets that use them, after the other actions.
            qsizetype at = 0;
            for (qsizetype i = 0; i < w->children.size(); ++i)
                if (w->children.at(i)->tag == QLatin1String("action"))
                    at = i + 1;
            if (at == 0)
                at = afterWidgets(*w);
            w->children.insert(at, action);
            add->setAttribute(QStringLiteral("name"), name);
        }
        menu->children.append(add);
        selection = {owner};
        return true;
    });
}

// ----------------------------------------------------------------------------------------------------- actions

namespace {

DomNode *actionNodeIn(DomNode &ui, const QString &name) {
    DomNode *result = nullptr;
    std::function<void(DomNode &)> walk = [&](DomNode &n) {
        if (n.tag == QLatin1String("action") && nameOf(n) == name)
            result = &n;
        for (const auto &c : n.children)
            walk(*c);
    };
    walk(ui);
    return result;
}

void collectActions(const DomNode &n, QList<const DomNode *> &out) {
    if (n.tag == QLatin1String("action"))
        out << &n;
    for (const auto &c : n.children)
        collectActions(*c, out);
}

QString propertyText(const DomNode &action, const char *name, const char *tag) {
    for (const DomNode *p : action.childrenNamed(QStringLiteral("property")))
        if (p->attribute(QStringLiteral("name")) == QLatin1String(name)) {
            if (const DomNode *v = p->child(QLatin1String(tag)))
                return v->text.trimmed();
            if (const DomNode *icon = p->child(QStringLiteral("iconset")))
                if (const DomNode *off = icon->child(QStringLiteral("normaloff")))
                    return off->text.trimmed();
        }
    return {};
}

void writeActionProperties(DomNode &action, const ActionInfo &info) {
    static const char *const names[] = {"text", "toolTip", "shortcut", "icon", "checkable"};
    action.children.removeIf([&](const DomPtr &c) {
        if (c->tag != QLatin1String("property"))
            return false;
        const QString n = c->attribute(QStringLiteral("name"));
        for (const char *known : names)
            if (n == QLatin1String(known))
                return true;
        return false;
    });
    auto add = [&](const char *name, const DomPtr &value) {
        DomPtr p = makeNode(QStringLiteral("property"));
        p->setAttribute(QStringLiteral("name"), QLatin1String(name));
        p->children.append(value);
        action.children.append(p);
    };
    if (!info.text.isEmpty())
        add("text", makeNode(QStringLiteral("string"), info.text));
    if (!info.toolTip.isEmpty())
        add("toolTip", makeNode(QStringLiteral("string"), info.toolTip));
    if (!info.shortcut.isEmpty())
        add("shortcut", makeNode(QStringLiteral("string"), info.shortcut));
    if (!info.icon.isEmpty()) {
        DomPtr icon = makeNode(QStringLiteral("iconset"));
        icon->append(QStringLiteral("normaloff"), info.icon);
        add("icon", icon);
    }
    if (info.checkable)
        add("checkable", makeNode(QStringLiteral("bool"), QStringLiteral("true")));
}

} // namespace

QStringList FormWindow::actionNames() const {
    QStringList names;
    QList<const DomNode *> found;
    if (m_ui)
        collectActions(*m_ui, found);
    for (const DomNode *n : found)
        names << nameOf(*n);
    return names;
}

ActionInfo FormWindow::actionInfo(const QString &name) const {
    ActionInfo info;
    QList<const DomNode *> found;
    if (m_ui)
        collectActions(*m_ui, found);
    for (const DomNode *n : found)
        if (nameOf(*n) == name) {
            info.name = name;
            info.text = propertyText(*n, "text", "string");
            info.toolTip = propertyText(*n, "toolTip", "string");
            info.shortcut = propertyText(*n, "shortcut", "string");
            info.icon = propertyText(*n, "icon", "iconset");
            info.checkable = propertyText(*n, "checkable", "bool") == QLatin1String("true");
        }
    return info;
}

QStringList FormWindow::actionUsers(const QString &name) const {
    QStringList users;
    std::function<void(const DomNode &, const QString &)> walk = [&](const DomNode &n, const QString &owner) {
        QString here = owner;
        if (n.tag == QLatin1String("widget"))
            here = nameOf(n);
        if (n.tag == QLatin1String("addaction") && nameOf(n) == name && !users.contains(owner))
            users << owner;
        for (const auto &c : n.children)
            walk(*c, here);
    };
    if (m_ui)
        walk(*m_ui, QString());
    return users;
}

QString FormWindow::addAction(const ActionInfo &info) {
    if (!m_ui || !m_main || (info.name.isEmpty() && info.text.isEmpty()))
        return {};
    QString result;
    pushModelEdit(tr("Add Action"), [&](DomNode &ui, QStringList &selection) {
        DomNode *w = findWidget(ui, m_main->objectName());
        if (!w)
            return false;
        const QSet<QString> used = allNames(ui);
        if (!info.name.isEmpty() && used.contains(info.name))
            return false;
        result = info.name.isEmpty() ? freeName(nameFromTitle(QStringLiteral("action"), info.text), used) : info.name;
        DomPtr action = makeNode(QStringLiteral("action"));
        action->setAttribute(QStringLiteral("name"), result);
        writeActionProperties(*action, info);
        qsizetype at = 0;
        for (qsizetype i = 0; i < w->children.size(); ++i)
            if (w->children.at(i)->tag == QLatin1String("action"))
                at = i + 1;
        if (at == 0)
            at = afterWidgets(*w);
        w->children.insert(at, action);
        for (const QWidget *s : selectedWidgets())
            selection << s->objectName();
        return true;
    });
    return result;
}

bool FormWindow::changeAction(const QString &name, const ActionInfo &info) {
    if (!actionNames().contains(name) || info.name.isEmpty())
        return false;
    if (info.name != name && allNames(*m_ui).contains(info.name))
        return false;
    if (actionInfo(name).text == info.text && actionInfo(name).toolTip == info.toolTip &&
        actionInfo(name).shortcut == info.shortcut && actionInfo(name).icon == info.icon &&
        actionInfo(name).checkable == info.checkable && info.name == name)
        return true;
    pushModelEdit(tr("Change Action"), [&](DomNode &ui, QStringList &selection) {
        DomNode *a = actionNodeIn(ui, name);
        if (!a)
            return false;
        writeActionProperties(*a, info);
        if (info.name != name) {
            std::function<void(DomNode &)> rename = [&](DomNode &n) {
                if ((n.tag == QLatin1String("action") || n.tag == QLatin1String("addaction")) && nameOf(n) == name)
                    n.setAttribute(QStringLiteral("name"), info.name);
                for (const auto &c : n.children)
                    rename(*c);
            };
            rename(ui);
        }
        for (const QWidget *s : selectedWidgets())
            selection << s->objectName();
        return true;
    });
    return true;
}

void FormWindow::removeAction(const QString &name) {
    if (!actionNames().contains(name))
        return;
    pushModelEdit(tr("Delete Action"), [&](DomNode &ui, QStringList &selection) {
        std::function<void(DomNode &)> strip = [&](DomNode &n) {
            n.children.removeIf([&](const DomPtr &c) {
                return (c->tag == QLatin1String("action") || c->tag == QLatin1String("addaction")) &&
                       nameOf(*c) == name;
            });
            for (const auto &c : n.children)
                strip(*c);
        };
        strip(ui);
        for (const QWidget *s : selectedWidgets())
            selection << s->objectName();
        return true;
    });
}

bool FormWindow::addActionTo(const QString &action, const QString &widgetName) {
    if (!actionNames().contains(action) || actionUsers(action).contains(widgetName) || !widgetNamed(widgetName))
        return false;
    const QWidget *target = widgetNamed(widgetName);
    if (!qobject_cast<const QMenu *>(target) && !qobject_cast<const QToolBar *>(target))
        return false;
    pushModelEdit(tr("Add Action to %1").arg(widgetName), [&](DomNode &ui, QStringList &selection) {
        DomNode *w = findWidget(ui, widgetName);
        if (!w)
            return false;
        DomPtr add = makeNode(QStringLiteral("addaction"));
        add->setAttribute(QStringLiteral("name"), action);
        w->children.append(add);
        for (const QWidget *s : selectedWidgets())
            selection << s->objectName();
        return true;
    });
    return true;
}

void FormWindow::removeActionFrom(const QString &action, const QString &widgetName) {
    if (!actionUsers(action).contains(widgetName))
        return;
    pushModelEdit(tr("Remove Action from %1").arg(widgetName), [&](DomNode &ui, QStringList &selection) {
        DomNode *w = findWidget(ui, widgetName);
        if (!w)
            return false;
        w->children.removeIf(
            [&](const DomPtr &c) { return c->tag == QLatin1String("addaction") && nameOf(*c) == action; });
        for (const QWidget *s : selectedWidgets())
            selection << s->objectName();
        return true;
    });
}

// ------------------------------------------------------------------------------------------------------ promote

QString FormWindow::promotedBase(const QWidget *widget) const {
    const DomNode *n = nodeOf(widget);
    return n ? promotedClasses().value(classNameOf(*n)) : QString();
}

// The customwidgets element of the form, made (before the tab stops and the other late elements) if there is none.
static DomNode *customWidgetsNode(DomNode &ui) {
    if (DomNode *custom = ui.child(QStringLiteral("customwidgets")))
        return custom;
    DomPtr created = makeNode(QStringLiteral("customwidgets"));
    qsizetype at = ui.children.size();
    for (qsizetype i = 0; i < ui.children.size(); ++i) {
        const QString &tag = ui.children.at(i)->tag;
        if (tag == QLatin1String("tabstops") || tag == QLatin1String("resources") ||
            tag == QLatin1String("connections") || tag == QLatin1String("designerdata")) {
            at = i;
            break;
        }
    }
    ui.children.insert(at, created);
    return created.get();
}

bool FormWindow::promote(QWidget *widget, const QString &className, const QString &header) {
    const DomNode *current = nodeOf(widget);
    if (!current || widget == m_main || !promotedBase(widget).isEmpty())
        return false;
    static const QRegularExpression identifier(QStringLiteral("^[A-Za-z_][A-Za-z0-9_:]*$"));
    if (!identifier.match(className).hasMatch() || QtUiPrivate::UiBuilder::widgetClasses().contains(className) ||
        header.trimmed().isEmpty())
        return false;
    const QString base = classNameOf(*current);
    // Only the classes that the editor can make are bases; a class that the form already promotes keeps its base.
    if (const QString known = promotedClasses().value(className); !known.isEmpty() && known != base)
        return false;
    const QString name = widget->objectName();
    pushModelEdit(tr("Promote %1 to %2").arg(name, className), [&](DomNode &ui, QStringList &selection) {
        DomNode *w = findWidget(ui, name);
        if (!w)
            return false;
        w->setAttribute(QStringLiteral("class"), className);
        DomNode *custom = customWidgetsNode(ui);
        bool listed = false;
        for (const DomNode *c : custom->childrenNamed(QStringLiteral("customwidget")))
            if (const DomNode *cls = c->child(QStringLiteral("class")); cls && cls->text.trimmed() == className)
                listed = true;
        if (!listed) {
            DomPtr entry = makeNode(QStringLiteral("customwidget"));
            entry->append(QStringLiteral("class"), className);
            entry->append(QStringLiteral("extends"), base);
            entry->append(QStringLiteral("header"), header.trimmed());
            custom->children.append(entry);
        }
        selection = {name};
        return true;
    });
    return true;
}

void FormWindow::demote(QWidget *widget) {
    const QString base = promotedBase(widget);
    if (base.isEmpty())
        return;
    const QString name = widget->objectName();
    pushModelEdit(tr("Demote %1").arg(name), [&](DomNode &ui, QStringList &selection) {
        DomNode *w = findWidget(ui, name);
        if (!w)
            return false;
        const QString promoted = w->attribute(QStringLiteral("class"));
        w->setAttribute(QStringLiteral("class"), base);
        // The entry goes when no other widget uses the class.
        bool used = false;
        std::function<void(const DomNode &)> look = [&](const DomNode &n) {
            if (n.tag == QLatin1String("widget") && n.attribute(QStringLiteral("class")) == promoted)
                used = true;
            for (const DomPtr &c : n.children)
                look(*c);
        };
        look(ui);
        if (!used)
            if (DomNode *custom = ui.child(QStringLiteral("customwidgets"))) {
                custom->children.removeIf([&](const DomPtr &c) {
                    const DomNode *cls = c->child(QStringLiteral("class"));
                    return cls && cls->text.trimmed() == promoted;
                });
                if (custom->children.isEmpty())
                    ui.children.removeIf([&](const DomPtr &c) { return c.get() == custom; });
            }
        selection = {name};
        return true;
    });
}

// -------------------------------------------------------------------------------------------------------- morph

QStringList FormWindow::morphTargets(const QWidget *widget) const {
    const DomNode *n = nodeOf(widget);
    if (!n || widget == m_main)
        return {};
    static const QList<QStringList> groups{
        {QStringLiteral("QPushButton"), QStringLiteral("QToolButton"), QStringLiteral("QCheckBox"),
         QStringLiteral("QRadioButton"), QStringLiteral("QCommandLinkButton")},
        {QStringLiteral("QLineEdit"), QStringLiteral("QTextEdit"), QStringLiteral("QPlainTextEdit")},
        {QStringLiteral("QSpinBox"), QStringLiteral("QDoubleSpinBox"), QStringLiteral("QSlider"),
         QStringLiteral("QDial"), QStringLiteral("QScrollBar")},
        {QStringLiteral("QComboBox"), QStringLiteral("QFontComboBox")},
        {QStringLiteral("QListView"), QStringLiteral("QTreeView"), QStringLiteral("QTableView"),
         QStringLiteral("QColumnView"), QStringLiteral("QListWidget"), QStringLiteral("QTreeWidget"),
         QStringLiteral("QTableWidget")},
        {QStringLiteral("QWidget"), QStringLiteral("QFrame"), QStringLiteral("QGroupBox")}};
    const QString cls = classNameOf(*n);
    const QStringList available = QtUiPrivate::UiBuilder::widgetClasses();
    for (const QStringList &g : groups)
        if (g.contains(cls)) {
            QStringList out;
            for (const QString &c : g)
                if (c != cls && available.contains(c))
                    out << c;
            return out;
        }
    return {};
}

void FormWindow::morph(QWidget *widget, const QString &className) {
    if (!morphTargets(widget).contains(className))
        return;
    const QString name = widget->objectName();
    // A new widget of the class knows which properties exist.
    QtUiPrivate::UiBuilder probeBuilder;
    std::unique_ptr<QWidget> probe(probeBuilder.createWidget(className, nullptr, QString()));
    if (!probe)
        return;
    pushModelEdit(tr("Morph %1 into %2").arg(name, className), [&](DomNode &ui, QStringList &selection) {
        DomNode *w = findWidget(ui, name);
        if (!w)
            return false;
        w->setAttribute(QStringLiteral("class"), className);
        w->children.removeIf([&](const DomPtr &c) {
            if (c->tag != QLatin1String("property") || c->attribute(QStringLiteral("stdset")) == QLatin1String("0"))
                return false;
            const QByteArray prop = c->attribute(QStringLiteral("name")).toUtf8();
            return probe->metaObject()->indexOfProperty(prop.constData()) < 0;
        });
        selection = {name};
        return true;
    });
}

// -------------------------------------------------------------------------------------------------------- items

bool FormWindow::hasItems(const QWidget *widget) const {
    return qobject_cast<const QComboBox *>(widget) || qobject_cast<const QListWidget *>(widget);
}

namespace {

// The texts of the children with the tag (item, column, row) of a widget, and the same written back; what else the
// children hold stays with the children that keep their places.
QStringList textsOf(const DomNode *n, const QString &tag) {
    QStringList texts;
    if (!n)
        return texts;
    for (const DomNode *item : n->childrenNamed(tag)) {
        QString text;
        for (const DomNode *p : item->childrenNamed(QStringLiteral("property")))
            if (p->attribute(QStringLiteral("name")) == QLatin1String("text"))
                if (const DomNode *s = p->child(QStringLiteral("string")))
                    text = s->text;
        texts << text;
    }
    return texts;
}

void setTextsOf(DomNode &w, const QString &tag, const QStringList &texts) {
    QList<DomPtr> old;
    qsizetype first = w.children.size();
    for (qsizetype i = 0; i < w.children.size(); ++i)
        if (w.children.at(i)->tag == tag) {
            if (old.isEmpty())
                first = i;
            old << w.children.at(i);
        }
    w.children.removeIf([&](const DomPtr &c) { return c->tag == tag; });
    qsizetype at = qMin(first, qsizetype(w.children.size()));
    for (qsizetype i = 0; i < texts.size(); ++i) {
        DomPtr item = i < old.size() ? old.at(i) : makeNode(tag);
        DomNode *textProperty = nullptr;
        for (const DomPtr &p : item->children)
            if (p->tag == QLatin1String("property") && p->attribute(QStringLiteral("name")) == QLatin1String("text"))
                textProperty = p.get();
        if (!textProperty) {
            DomPtr p = makeNode(QStringLiteral("property"));
            p->setAttribute(QStringLiteral("name"), QStringLiteral("text"));
            p->append(QStringLiteral("string"), texts.at(i));
            item->children.prepend(p);
        } else if (DomNode *str = textProperty->child(QStringLiteral("string"))) {
            str->text = texts.at(i);
        }
        w.children.insert(at++, item);
    }
}

} // namespace

QStringList FormWindow::items(const QWidget *widget) const {
    return hasItems(widget) ? textsOf(nodeOf(widget), QStringLiteral("item")) : QStringList();
}

void FormWindow::setItems(QWidget *widget, const QStringList &texts) {
    if (!hasItems(widget) || !nodeOf(widget) || items(widget) == texts)
        return;
    const QString name = widget->objectName();
    pushModelEdit(tr("Change Items of %1").arg(name), [&](DomNode &ui, QStringList &selection) {
        DomNode *w = findWidget(ui, name);
        if (!w)
            return false;
        setTextsOf(*w, QStringLiteral("item"), texts);
        selection = {name};
        return true;
    });
}

bool FormWindow::hasHeaders(const QWidget *widget, bool rows) const {
    return qobject_cast<const QTreeWidget *>(widget) ? !rows : qobject_cast<const QTableWidget *>(widget) != nullptr;
}

QStringList FormWindow::headers(const QWidget *widget, bool rows) const {
    return hasHeaders(widget, rows) ? textsOf(nodeOf(widget), rows ? QStringLiteral("row") : QStringLiteral("column"))
                                    : QStringList();
}

void FormWindow::setHeaders(QWidget *widget, bool rows, const QStringList &texts) {
    if (!hasHeaders(widget, rows) || !nodeOf(widget) || headers(widget, rows) == texts)
        return;
    const QString name = widget->objectName();
    const QString tag = rows ? QStringLiteral("row") : QStringLiteral("column");
    pushModelEdit(rows ? tr("Change Rows of %1").arg(name) : tr("Change Columns of %1").arg(name),
                  [&](DomNode &ui, QStringList &selection) {
                      DomNode *w = findWidget(ui, name);
                      if (!w)
                          return false;
                      setTextsOf(*w, tag, texts);
                      selection = {name};
                      return true;
                  });
}

namespace {

QStringList textPropertiesOf(const DomNode &item) {
    QStringList texts;
    for (const DomNode *p : item.childrenNamed(QStringLiteral("property")))
        if (p->attribute(QStringLiteral("name")) == QLatin1String("text")) {
            const DomNode *s = p->child(QStringLiteral("string"));
            texts << (s ? s->text : QString());
        }
    return texts;
}

// Gives the item these texts, one text property for each, in front of its other properties.
void setTextProperties(DomNode &item, const QStringList &texts) {
    item.children.removeIf([](const DomPtr &c) {
        return c->tag == QLatin1String("property") && c->attribute(QStringLiteral("name")) == QLatin1String("text");
    });
    qsizetype at = 0;
    for (const QString &t : texts) {
        DomPtr p = makeNode(QStringLiteral("property"));
        p->setAttribute(QStringLiteral("name"), QStringLiteral("text"));
        p->append(QStringLiteral("string"), t);
        item.children.insert(at++, p);
    }
}

QList<TreeItemData> readTreeItems(const DomNode &parent) {
    QList<TreeItemData> list;
    for (const DomNode *item : parent.childrenNamed(QStringLiteral("item"))) {
        TreeItemData d;
        d.texts = textPropertiesOf(*item);
        d.children = readTreeItems(*item);
        list << d;
    }
    return list;
}

// Writes the items below `parent`: the nodes at the same place are kept and get the new texts.
void writeTreeItems(DomNode &parent, const QList<TreeItemData> &items, int columns) {
    QList<DomPtr> old;
    qsizetype first = parent.children.size();
    for (qsizetype i = 0; i < parent.children.size(); ++i)
        if (parent.children.at(i)->tag == QLatin1String("item")) {
            if (old.isEmpty())
                first = i;
            old << parent.children.at(i);
        }
    parent.children.removeIf([](const DomPtr &c) { return c->tag == QLatin1String("item"); });
    qsizetype at = qMin(first, qsizetype(parent.children.size()));
    for (qsizetype i = 0; i < items.size(); ++i) {
        DomPtr node = i < old.size() ? old.at(i) : makeNode(QStringLiteral("item"));
        QStringList texts = items.at(i).texts;
        while (texts.size() < columns)
            texts << QString();
        setTextProperties(*node, texts.mid(0, qMax(columns, 1)));
        writeTreeItems(*node, items.at(i).children, columns);
        parent.children.insert(at++, node);
    }
}

} // namespace

QList<TreeItemData> FormWindow::treeItems(const QWidget *widget) const {
    const DomNode *n = qobject_cast<const QTreeWidget *>(widget) ? nodeOf(widget) : nullptr;
    return n ? readTreeItems(*n) : QList<TreeItemData>();
}

void FormWindow::setTreeItems(QWidget *widget, const QList<TreeItemData> &items) {
    auto *tree = qobject_cast<QTreeWidget *>(widget);
    if (!tree || !nodeOf(widget))
        return;
    const QString name = widget->objectName();
    const int columns = int(headers(widget, false).size());
    pushModelEdit(tr("Change Items of %1").arg(name), [&](DomNode &ui, QStringList &selection) {
        DomNode *w = findWidget(ui, name);
        if (!w)
            return false;
        writeTreeItems(*w, items, columns);
        selection = {name};
        return true;
    });
}

QList<TableCell> FormWindow::tableCells(const QWidget *widget) const {
    QList<TableCell> cells;
    const DomNode *n = qobject_cast<const QTableWidget *>(widget) ? nodeOf(widget) : nullptr;
    if (!n)
        return cells;
    for (const DomNode *item : n->childrenNamed(QStringLiteral("item"))) {
        TableCell c;
        c.row = item->attribute(QStringLiteral("row")).toInt();
        c.column = item->attribute(QStringLiteral("column")).toInt();
        c.text = textPropertiesOf(*item).value(0);
        cells << c;
    }
    return cells;
}

void FormWindow::setTableCells(QWidget *widget, const QList<TableCell> &cells) {
    if (!qobject_cast<QTableWidget *>(widget) || !nodeOf(widget))
        return;
    const QString name = widget->objectName();
    pushModelEdit(tr("Change Cells of %1").arg(name), [&](DomNode &ui, QStringList &selection) {
        DomNode *w = findWidget(ui, name);
        if (!w)
            return false;
        QList<DomPtr> old;
        qsizetype first = w->children.size();
        for (qsizetype i = 0; i < w->children.size(); ++i)
            if (w->children.at(i)->tag == QLatin1String("item")) {
                if (old.isEmpty())
                    first = i;
                old << w->children.at(i);
            }
        w->children.removeIf([](const DomPtr &c) { return c->tag == QLatin1String("item"); });
        qsizetype at = qMin(first, qsizetype(w->children.size()));
        for (const TableCell &c : cells) {
            DomPtr node;
            for (const DomPtr &o : old)
                if (o->attribute(QStringLiteral("row")).toInt() == c.row &&
                    o->attribute(QStringLiteral("column")).toInt() == c.column)
                    node = o;
            if (!node) {
                node = makeNode(QStringLiteral("item"));
                node->setAttribute(QStringLiteral("row"), QString::number(c.row));
                node->setAttribute(QStringLiteral("column"), QString::number(c.column));
            }
            setTextProperties(*node, {c.text});
            w->children.insert(at++, node);
        }
        selection = {name};
        return true;
    });
}

// ------------------------------------------------------------------------------------------------- laying out

bool FormWindow::resolveLayoutTarget(LayoutKind kind, QWidget **container, QList<QWidget *> *group) const {
    *container = nullptr;
    group->clear();
    const bool splitter = kind == LayoutKind::SplitterHorizontal || kind == LayoutKind::SplitterVertical;
    const QList<QWidget *> sel = topLevelSelection();
    if (sel.isEmpty())
        return false;
    auto hasChildren = [&](QWidget *w) {
        const DomNode *n = nodeOf(w);
        return n && !n->childrenNamed(QStringLiteral("widget")).isEmpty();
    };
    if (sel.size() == 1) {
        QWidget *w = sel.first();
        if (splitter)
            return false;
        if (isContainerWidget(w) && !w->layout() && hasChildren(w)) {
            *container = w;
            return true;
        }
        QWidget *p = formParent(w);
        if (p && isContainerWidget(p) && !p->layout() && !isLaidOut(w)) {
            *container = p;
            return true;
        }
        return false;
    }
    QWidget *parent = formParent(sel.first());
    if (!parent || parent->layout())
        return false;
    for (QWidget *w : sel)
        if (formParent(w) != parent || isLaidOut(w))
            return false;
    *group = sel;
    return true;
}

bool FormWindow::canLayOut() const {
    QWidget *c;
    QList<QWidget *> g;
    return resolveLayoutTarget(LayoutKind::Horizontal, &c, &g) ||
           resolveLayoutTarget(LayoutKind::SplitterHorizontal, &c, &g);
}

void FormWindow::layOut(LayoutKind kind) {
    QWidget *container = nullptr;
    QList<QWidget *> group;
    if (!resolveLayoutTarget(kind, &container, &group))
        return;
    const bool splitter = kind == LayoutKind::SplitterHorizontal || kind == LayoutKind::SplitterVertical;
    // The rectangles that the widgets have now.
    QHash<QString, QRect> rects;
    for (QWidget *w : formWidgets())
        rects.insert(w->objectName(), w->geometry());
    const QString containerName = container ? container->objectName() : QString();
    QStringList groupNames;
    QString parentName;
    for (QWidget *w : group)
        groupNames << w->objectName();
    if (!group.isEmpty())
        parentName = formParent(group.first())->objectName();
    const QSize containerSize = container ? container->size() : formParent(group.first())->size();
    const QString text = splitter ? tr("Lay Out in a Splitter") : tr("Lay Out");

    pushModelEdit(text, [&](DomNode &ui, QStringList &selection) {
        QSet<QString> used = allNames(ui);
        if (container) {
            DomNode *c = findWidget(ui, containerName);
            if (!c)
                return false;
            QList<Entry> entries;
            int first = -1;
            for (int i = 0; i < c->children.size(); ++i)
                if (c->children.at(i)->tag == QLatin1String("widget")) {
                    if (first < 0)
                        first = i;
                    const QString n = nameOf(*c->children.at(i));
                    entries.append({n, c->children.at(i), rects.value(n)});
                }
            if (entries.isEmpty())
                return false;
            QList<DomPtr> moved;
            for (const Entry &e : entries)
                moved << e.node;
            const QString cls = layoutClass(kind);
            DomPtr layout = buildLayout(kind, entries, freeName(layoutBaseName(cls), used), containerSize);
            removeNodes(*c, moved);
            c->children.insert(first, layout);
            selection = {containerName};
            return true;
        }
        DomNode *p = findWidget(ui, parentName);
        if (!p)
            return false;
        QList<Entry> entries;
        QRect bound;
        int first = -1;
        for (int i = 0; i < p->children.size(); ++i) {
            const DomPtr &child = p->children.at(i);
            if (child->tag == QLatin1String("widget") && groupNames.contains(nameOf(*child))) {
                if (first < 0)
                    first = i;
                const QRect r = rects.value(nameOf(*child));
                bound = bound.isNull() ? r : bound.united(r);
                entries.append({nameOf(*child), child, r});
            }
        }
        if (entries.isEmpty())
            return false;
        QList<DomPtr> moved;
        for (const Entry &e : entries)
            moved << e.node;
        DomPtr wrapper;
        if (splitter) {
            wrapper = widgetNode(QStringLiteral("QSplitter"), freeName(QStringLiteral("splitter"), used), &bound);
            DomPtr orientation = makeNode(QStringLiteral("property"));
            orientation->setAttribute(QStringLiteral("name"), QStringLiteral("orientation"));
            const bool horizontal = kind == LayoutKind::SplitterHorizontal;
            orientation->append(QStringLiteral("enum"), horizontal ? QStringLiteral("Qt::Orientation::Horizontal")
                                                                   : QStringLiteral("Qt::Orientation::Vertical"));
            wrapper->children.append(orientation);
            std::stable_sort(entries.begin(), entries.end(), [&](const Entry &a, const Entry &b) {
                return horizontal ? a.rect.x() < b.rect.x() : a.rect.y() < b.rect.y();
            });
            for (const Entry &e : entries) {
                removeGeometry(*e.node);
                wrapper->children.append(e.node);
            }
        } else {
            wrapper = widgetNode(QStringLiteral("QWidget"), freeName(QStringLiteral("layoutWidget"), used), &bound);
            const QString cls = layoutClass(kind);
            QSet<QString> withWrapper = used;
            withWrapper.insert(nameOf(*wrapper));
            DomPtr layout = buildLayout(kind, entries, freeName(layoutBaseName(cls), withWrapper), bound.size());
            // The layout of a layout widget has no margins.
            int at = 0;
            for (const char *margin : {"leftMargin", "topMargin", "rightMargin", "bottomMargin"})
                layout->children.insert(at++, numberProperty(QString::fromLatin1(margin), 0));
            wrapper->children.append(layout);
        }
        removeNodes(*p, moved);
        p->children.insert(std::min(first, int(p->children.size())), wrapper);
        selection = {nameOf(*wrapper)};
        return true;
    });
}

bool FormWindow::canBreakLayout() const {
    for (QWidget *w : topLevelSelection()) {
        if (w->layout() || qobject_cast<QSplitter *>(w))
            return true;
        if (QWidget *p = formParent(w); p && p->layout() && isLaidOut(w))
            return true;
    }
    return false;
}

void FormWindow::breakLayout() {
    QWidget *target = nullptr;
    for (QWidget *w : topLevelSelection()) {
        if (w->layout() || qobject_cast<QSplitter *>(w)) {
            target = w;
            break;
        }
        if (QWidget *p = formParent(w); p && p->layout() && isLaidOut(w)) {
            target = p;
            break;
        }
    }
    if (!target)
        return;
    // The widgets have the places that the layouts give them now.
    for (QWidget *w : formWidgets())
        if (w->layout())
            w->layout()->activate();
    QHash<QString, QRect> rects;
    for (QWidget *w : formWidgets())
        rects.insert(w->objectName(), w->geometry());
    const QString name = target->objectName();
    pushModelEdit(tr("Break Layout"), [&](DomNode &ui, QStringList &selection) {
        DomNode *c = findWidget(ui, name);
        if (!c)
            return false;
        const QString cls = classNameOf(*c);
        DomNode *parent = findParent(ui, c);
        const bool wrapper = parent && parent->tag == QLatin1String("widget") &&
                             (cls == QLatin1String("QSplitter") ||
                              (cls == QLatin1String("QWidget") && name.startsWith(QLatin1String("layoutWidget"))));
        const QPoint origin = wrapper ? geometryOf(*c).topLeft() : QPoint();
        QList<DomPtr> widgets;
        int at = int(c->children.size());
        if (cls == QLatin1String("QSplitter")) {
            for (int i = 0; i < c->children.size(); ++i)
                if (c->children.at(i)->tag == QLatin1String("widget")) {
                    at = std::min(at, i);
                    widgets.append(c->children.at(i));
                }
            removeNodes(*c, widgets);
        } else {
            DomPtr layout;
            for (int i = 0; i < c->children.size(); ++i)
                if (c->children.at(i)->tag == QLatin1String("layout")) {
                    layout = c->children.at(i);
                    at = i;
                    break;
                }
            if (!layout)
                return false;
            layoutWidgets(*layout, widgets);
            c->children.removeAt(at);
        }
        QStringList names;
        for (const DomPtr &w : widgets) {
            setGeometryNode(*w, rects.value(nameOf(*w)).translated(origin));
            names << nameOf(*w);
        }
        if (wrapper) {
            int index = 0;
            for (int i = 0; i < parent->children.size(); ++i)
                if (parent->children.at(i).get() == c)
                    index = i;
            parent->children.removeAt(index);
            for (int i = 0; i < widgets.size(); ++i)
                parent->children.insert(index + i, widgets.at(i));
            selection = names;
        } else {
            for (int i = 0; i < widgets.size(); ++i)
                c->children.insert(std::min(at + i, int(c->children.size())), widgets.at(i));
            selection = {name};
        }
        return true;
    });
}

void FormWindow::adjustSelectionSize() {
    QList<QWidget *> ws;
    QList<QRect> rs;
    for (QWidget *w : topLevelSelection()) {
        if (isLaidOut(w))
            continue;
        QSize hint = w->sizeHint().expandedTo(w->minimumSizeHint());
        if (!hint.isValid())
            continue;
        ws << w;
        rs << QRect(w->geometry().topLeft(), hint);
    }
    setGeometries(ws, rs, false);
}

bool FormWindow::canSimplifyGrid() const {
    for (QWidget *w : topLevelSelection())
        if (qobject_cast<QGridLayout *>(w->layout()))
            return true;
    return false;
}

void FormWindow::simplifyGrid() {
    QStringList names;
    for (QWidget *w : topLevelSelection())
        if (qobject_cast<QGridLayout *>(w->layout()))
            names << w->objectName();
    if (names.isEmpty())
        return;
    pushModelEdit(tr("Simplify Grid Layout"), [&](DomNode &ui, QStringList &selection) {
        bool changed = false;
        for (const QString &n : names) {
            DomNode *c = findWidget(ui, n);
            DomNode *layout = c ? c->child(QStringLiteral("layout")) : nullptr;
            if (!layout)
                continue;
            auto number = [](const DomNode &i, const char *a, int fallback) {
                return i.hasAttribute(QString::fromLatin1(a)) ? i.attribute(QString::fromLatin1(a)).toInt() : fallback;
            };
            QSet<int> usedRows, usedCols;
            for (const auto &item : layout->children)
                if (item->tag == QLatin1String("item")) {
                    for (int r = 0; r < number(*item, "rowspan", 1); ++r)
                        usedRows.insert(number(*item, "row", 0) + r);
                    for (int c2 = 0; c2 < number(*item, "colspan", 1); ++c2)
                        usedCols.insert(number(*item, "column", 0) + c2);
                }
            // The new number of a row is the count of rows used before it; a span counts the rows it covers.
            auto renumber = [](const QSet<int> &used, int start, int span, int *newStart, int *newSpan) {
                int before = 0, covered = 0;
                for (int i = 0; i < start; ++i)
                    before += used.contains(i);
                for (int i = start; i < start + span; ++i)
                    covered += used.contains(i);
                *newStart = before;
                *newSpan = std::max(1, covered);
            };
            for (const auto &item : layout->children)
                if (item->tag == QLatin1String("item")) {
                    int r, rs, c2, cs;
                    renumber(usedRows, number(*item, "row", 0), number(*item, "rowspan", 1), &r, &rs);
                    renumber(usedCols, number(*item, "column", 0), number(*item, "colspan", 1), &c2, &cs);
                    if (r != number(*item, "row", 0) || c2 != number(*item, "column", 0) ||
                        rs != number(*item, "rowspan", 1) || cs != number(*item, "colspan", 1))
                        changed = true;
                    item->setAttribute(QStringLiteral("row"), QString::number(r));
                    item->setAttribute(QStringLiteral("column"), QString::number(c2));
                    item->attributes.removeIf([](const auto &a) {
                        return a.first == QLatin1String("rowspan") || a.first == QLatin1String("colspan");
                    });
                    if (rs > 1)
                        item->setAttribute(QStringLiteral("rowspan"), QString::number(rs));
                    if (cs > 1)
                        item->setAttribute(QStringLiteral("colspan"), QString::number(cs));
                }
        }
        selection = names;
        return changed;
    });
}

void FormWindow::deleteInModel(const QList<QWidget *> &widgets) {
    QStringList names;
    for (QWidget *w : widgets)
        names << w->objectName();
    pushModelEdit(tr("Delete"), [&](DomNode &ui, QStringList &selection) {
        QSet<QString> gone;
        for (const QString &n : names) {
            DomNode *w = findWidget(ui, n);
            DomNode *parent = w ? findParent(ui, w) : nullptr;
            if (!parent)
                continue;
            collectNames(*w, gone);
            // A widget in a layout goes with the item that holds it.
            if (parent->tag == QLatin1String("item")) {
                if (DomNode *layout = findParent(ui, parent))
                    layout->children.removeIf([&](const DomPtr &c) { return c.get() == parent; });
            } else {
                parent->children.removeIf([&](const DomPtr &c) { return c.get() == w; });
            }
        }
        if (gone.isEmpty())
            return false;
        pruneReferences(ui, gone);
        selection.clear();
        return true;
    });
}

// ---------------------------------------------------------------------------------------- layout properties

namespace {
bool isLayoutAttribute(const QString &name) {
    return name == QLatin1String("stretch") || name == QLatin1String("rowstretch") ||
           name == QLatin1String("columnstretch") || name == QLatin1String("rowminimumheight") ||
           name == QLatin1String("columnminimumwidth");
}
} // namespace

bool FormWindow::isLayoutPropertyChanged(const QWidget *container, const QString &name) const {
    const DomNode *c = nodeOf(container);
    const DomNode *layout = c ? c->child(QStringLiteral("layout")) : nullptr;
    if (!layout)
        return false;
    return isLayoutAttribute(name) ? layout->hasAttribute(name) : propertyIndex(*layout, name) >= 0;
}

void FormWindow::setLayoutProperty(QWidget *container, const QString &name, const QVariant &value) {
    const QString cname = container->objectName();
    pushModelEdit(tr("Change Layout %1").arg(name), [&](DomNode &ui, QStringList &selection) {
        DomNode *c = findWidget(ui, cname);
        DomNode *layout = c ? c->child(QStringLiteral("layout")) : nullptr;
        if (!layout)
            return false;
        if (isLayoutAttribute(name)) {
            layout->attributes.removeIf([&](const auto &a) { return a.first == name; });
            if (!value.toString().isEmpty())
                layout->setAttribute(name, value.toString());
        } else {
            const int i = propertyIndex(*layout, name);
            if (i >= 0)
                layout->children.removeAt(i);
            layout->children.insert(i >= 0 ? i : propertyInsertPosition(*layout), numberProperty(name, value.toInt()));
        }
        selection = {cname};
        return true;
    });
}

void FormWindow::resetLayoutProperty(QWidget *container, const QString &name) {
    if (!isLayoutPropertyChanged(container, name))
        return;
    const QString cname = container->objectName();
    pushModelEdit(tr("Reset Layout %1").arg(name), [&](DomNode &ui, QStringList &selection) {
        DomNode *c = findWidget(ui, cname);
        DomNode *layout = c ? c->child(QStringLiteral("layout")) : nullptr;
        if (!layout)
            return false;
        if (isLayoutAttribute(name))
            layout->attributes.removeIf([&](const auto &a) { return a.first == name; });
        else if (const int i = propertyIndex(*layout, name); i >= 0)
            layout->children.removeAt(i);
        selection = {cname};
        return true;
    });
}

// ------------------------------------------------------------------------------------------ dropping in layouts

DropSlot FormWindow::dropSlotAt(QWidget *container, const QPoint &pos) const {
    DropSlot slot;
    if (!container || !container->layout() || !nodeOf(container))
        return slot;
    std::function<QLayout *(QLayout *)> innermost = [&](QLayout *l) -> QLayout * {
        for (int i = 0; i < l->count(); ++i)
            if (QLayout *sub = l->itemAt(i)->layout(); sub && sub->geometry().contains(pos))
                return innermost(sub);
        return l;
    };
    QLayout *l = innermost(container->layout());
    slot.layout = l->objectName();
    auto toForm = [&](const QRect &r) {
        return QRect(container->mapTo(const_cast<FormWindow *>(this), r.topLeft()), r.size());
    };
    const QRect lg = l->geometry().isValid() ? l->geometry() : container->rect();
    if (auto *box = qobject_cast<QBoxLayout *>(l)) {
        const bool horizontal =
            box->direction() == QBoxLayout::LeftToRight || box->direction() == QBoxLayout::RightToLeft;
        const int n = box->count();
        int index = 0;
        for (int i = 0; i < n; ++i) {
            const QRect g = box->itemAt(i)->geometry();
            if ((horizontal ? g.center().x() : g.center().y()) < (horizontal ? pos.x() : pos.y()))
                index = i + 1;
        }
        int at;
        if (n == 0)
            at = horizontal ? lg.center().x() : lg.center().y();
        else if (index == 0)
            at = horizontal ? box->itemAt(0)->geometry().left() - 2 : box->itemAt(0)->geometry().top() - 2;
        else if (index == n)
            at = horizontal ? box->itemAt(n - 1)->geometry().right() + 2 : box->itemAt(n - 1)->geometry().bottom() + 2;
        else {
            const QRect a = box->itemAt(index - 1)->geometry(), b = box->itemAt(index)->geometry();
            at = horizontal ? (a.right() + b.left()) / 2 : (a.bottom() + b.top()) / 2;
        }
        slot.kind = DropSlot::Box;
        slot.index = index;
        slot.indicator =
            toForm(horizontal ? QRect(at - 1, lg.top(), 3, lg.height()) : QRect(lg.left(), at - 1, lg.width(), 3));
    } else if (auto *grid = qobject_cast<QGridLayout *>(l)) {
        const int rows = grid->rowCount(), cols = grid->columnCount();
        slot.kind = DropSlot::Grid;
        if (rows == 0 || cols == 0 || grid->count() == 0) {
            slot.indicator = toForm(lg);
            return slot;
        }
        int r = -1, c = -1;
        for (int i = 0; i < rows && r < 0; ++i) {
            const QRect cell = grid->cellRect(i, 0);
            if (pos.y() >= cell.top() && pos.y() <= cell.bottom())
                r = i;
        }
        for (int j = 0; j < cols && c < 0; ++j) {
            const QRect cell = grid->cellRect(0, j);
            if (pos.x() >= cell.left() && pos.x() <= cell.right())
                c = j;
        }
        // Outside the cells: a new row or column at that side.
        bool beyondRow = false, beyondCol = false;
        if (r < 0) {
            r = pos.y() < grid->cellRect(0, 0).top() ? 0 : rows - 1;
            beyondRow = true;
        }
        if (c < 0) {
            c = pos.x() < grid->cellRect(0, 0).left() ? 0 : cols - 1;
            beyondCol = true;
        }
        const QRect cell = grid->cellRect(r, c);
        slot.row = r;
        slot.column = c;
        if (beyondRow || beyondCol) {
            if (beyondRow) {
                slot.newRow = true;
                slot.row = pos.y() < cell.top() ? r : r + 1;
            }
            if (beyondCol) {
                slot.newColumn = true;
                slot.column = pos.x() < cell.left() ? c : c + 1;
            }
            slot.indicator = toForm(
                beyondRow ? QRect(lg.left(), (slot.row == r ? cell.top() : cell.bottom()) - 1, lg.width(), 3)
                          : QRect((slot.column == c ? cell.left() : cell.right()) - 1, lg.top(), 3, lg.height()));
            return slot;
        }
        if (!grid->itemAtPosition(r, c)) {
            slot.indicator = toForm(cell);
            return slot;
        }
        // An occupied cell: a new row or column at the nearest edge.
        const int dl = pos.x() - cell.left(), dr = cell.right() - pos.x(), dt = pos.y() - cell.top(),
                  db = cell.bottom() - pos.y();
        const int nearest = std::min({dl, dr, dt, db});
        if (nearest > std::min(cell.width(), cell.height()) / 3) {
            slot = DropSlot();
            return slot;
        }
        if (nearest == dt || nearest == db) {
            slot.newRow = true;
            slot.row = nearest == dt ? r : r + 1;
            slot.indicator = toForm(QRect(lg.left(), (nearest == dt ? cell.top() : cell.bottom()) - 1, lg.width(), 3));
        } else {
            slot.newColumn = true;
            slot.column = nearest == dl ? c : c + 1;
            slot.indicator = toForm(QRect((nearest == dl ? cell.left() : cell.right()) - 1, lg.top(), 3, lg.height()));
        }
    } else if (auto *form = qobject_cast<QFormLayout *>(l)) {
        const int rows = form->rowCount();
        QList<int> centers(rows, -1);
        QList<QRect> extent(rows);
        for (int i = 0; i < form->count(); ++i) {
            int row;
            QFormLayout::ItemRole role;
            form->getItemPosition(i, &row, &role);
            if (row < 0 || row >= rows)
                continue;
            const QRect g = form->itemAt(i)->geometry();
            extent[row] = extent[row].isNull() ? g : extent[row].united(g);
        }
        int index = 0;
        for (int i = 0; i < rows; ++i)
            if (!extent.at(i).isNull() && extent.at(i).center().y() < pos.y())
                index = i + 1;
        int at = lg.top();
        if (rows > 0) {
            if (index == 0)
                at = extent.first().top() - 2;
            else if (index >= rows)
                at = extent.last().bottom() + 2;
            else
                at = (extent.at(index - 1).bottom() + extent.at(index).top()) / 2;
        }
        slot.kind = DropSlot::Form;
        slot.index = index;
        slot.indicator = toForm(QRect(lg.left(), at - 1, lg.width(), 3));
    }
    return slot;
}

QWidget *FormWindow::insertIntoLayout(const QString &className, const DropSlot &slot) {
    if (!slot.isValid())
        return nullptr;
    QString newName;
    pushModelEdit(tr("Insert %1").arg(className), [&](DomNode &ui, QStringList &selection) {
        DomNode *layout = findLayout(ui, slot.layout);
        if (!layout)
            return false;
        const QSet<QString> used = allNames(ui);
        DomPtr content;
        if (isSpacerClass(className)) {
            const bool horizontal = className == QLatin1String("@HorizontalSpacer");
            content = spacerNode(
                horizontal,
                freeName(horizontal ? QStringLiteral("horizontalSpacer") : QStringLiteral("verticalSpacer"), used));
        } else if (isLayoutClass(className)) {
            content = emptyLayout(className, freeName(layoutBaseName(className), used));
        } else {
            newName = uniqueName(className, used);
            content = widgetNode(className, newName, nullptr);
        }
        applySlot(*layout, slot, content);
        selection = newName.isEmpty() ? QStringList() : QStringList{newName};
        return true;
    });
    return newName.isEmpty() ? nullptr : widgetNamed(newName);
}

void FormWindow::moveWidgets(const QList<QWidget *> &widgets, QWidget *target, const QList<QRect> &rects,
                             const DropSlot &slot) {
    if (widgets.isEmpty() || !target)
        return;
    QStringList names;
    for (QWidget *w : widgets)
        names << w->objectName();
    const QString targetName = target->objectName();
    const bool intoLayout = slot.isValid();
    pushModelEdit(tr("Move %1").arg(names.size() == 1 ? names.first() : tr("widgets")),
                  [&](DomNode &ui, QStringList &selection) {
                      DomNode *t = findWidget(ui, targetName);
                      if (!t)
                          return false;
                      DropSlot s = slot;
                      QList<DomPtr> moved;
                      for (const QString &n : names) {
                          DomNode *w = findWidget(ui, n);
                          DomNode *parent = w ? findParent(ui, w) : nullptr;
                          if (!parent)
                              return false;
                          DomPtr keep;
                          for (const auto &c : parent->children)
                              if (c.get() == w)
                                  keep = c;
                          if (parent->tag == QLatin1String("item")) {
                              // Out of the layout that held it; a box layout may then shift the slot.
                              DomNode *layout = findParent(ui, parent);
                              if (layout) {
                                  int itemNumber = 0, found = -1;
                                  for (const auto &c : layout->children)
                                      if (c->tag == QLatin1String("item")) {
                                          if (c.get() == parent)
                                              found = itemNumber;
                                          ++itemNumber;
                                      }
                                  if (intoLayout && s.kind == DropSlot::Box && nameOf(*layout) == s.layout &&
                                      found >= 0 && found < s.index)
                                      --s.index;
                                  layout->children.removeIf([&](const DomPtr &c) { return c.get() == parent; });
                              }
                          } else {
                              parent->children.removeIf([&](const DomPtr &c) { return c.get() == w; });
                          }
                          moved << keep;
                      }
                      if (intoLayout) {
                          DomNode *layout = findLayout(ui, slot.layout);
                          if (!layout)
                              return false;
                          for (qsizetype i = 0; i < moved.size(); ++i) {
                              removeGeometry(*moved.at(i));
                              DropSlot si = s;
                              if (i > 0) {
                                  if (si.kind == DropSlot::Grid) {
                                      si.newRow = true;
                                      si.newColumn = false;
                                      si.row = s.row + int(i);
                                  } else {
                                      si.index += int(i);
                                  }
                              }
                              applySlot(*layout, si, moved.at(i));
                          }
                      } else {
                          for (qsizetype i = 0; i < moved.size(); ++i) {
                              setGeometryNode(*moved.at(i), rects.value(i));
                              t->children.append(moved.at(i));
                          }
                      }
                      selection = names;
                      return true;
                  });
}

QList<PromotedClass> FormWindow::promotedClassList() const {
    QList<PromotedClass> list;
    if (!m_ui)
        return list;
    const DomNode *custom = m_ui->child(QStringLiteral("customwidgets"));
    if (!custom)
        return list;
    std::function<int(const DomNode &, const QString &)> uses = [&](const DomNode &n, const QString &cls) {
        int count = n.tag == QLatin1String("widget") && n.attribute(QStringLiteral("class")) == cls ? 1 : 0;
        for (const auto &c : n.children)
            count += uses(*c, cls);
        return count;
    };
    for (const DomNode *c : custom->childrenNamed(QStringLiteral("customwidget"))) {
        const DomNode *cls = c->child(QStringLiteral("class"));
        const DomNode *ext = c->child(QStringLiteral("extends"));
        const DomNode *header = c->child(QStringLiteral("header"));
        if (!cls || !ext)
            continue;
        PromotedClass p;
        p.className = cls->text.trimmed();
        p.base = ext->text.trimmed();
        p.header = header ? header->text.trimmed() : QString();
        p.global = header && header->attribute(QStringLiteral("location")) == QLatin1String("global");
        p.users = uses(*m_ui, p.className);
        list << p;
    }
    return list;
}

bool FormWindow::addPromotedClass(const QString &base, const QString &className, const QString &header, bool global) {
    static const QRegularExpression identifier(QStringLiteral("^[A-Za-z_][A-Za-z0-9_:]*$"));
    if (!identifier.match(className).hasMatch() || QtUiPrivate::UiBuilder::widgetClasses().contains(className) ||
        !QtUiPrivate::UiBuilder::widgetClasses().contains(base) || header.trimmed().isEmpty())
        return false;
    for (const PromotedClass &p : promotedClassList())
        if (p.className == className)
            return false;
    pushModelEdit(tr("Add Promoted Class %1").arg(className), [&](DomNode &ui, QStringList &selection) {
        DomNode *custom = customWidgetsNode(ui);
        DomPtr entry = makeNode(QStringLiteral("customwidget"));
        entry->append(QStringLiteral("class"), className);
        entry->append(QStringLiteral("extends"), base);
        DomNode *h = entry->append(QStringLiteral("header"), header.trimmed());
        if (global)
            h->setAttribute(QStringLiteral("location"), QStringLiteral("global"));
        custom->children.append(entry);
        for (const QWidget *w : selectedWidgets())
            selection << w->objectName();
        return true;
    });
    return true;
}

bool FormWindow::removePromotedClass(const QString &className) {
    for (const PromotedClass &p : promotedClassList())
        if (p.className == className && p.users == 0) {
            pushModelEdit(tr("Remove Promoted Class %1").arg(className), [&](DomNode &ui, QStringList &selection) {
                DomNode *custom = ui.child(QStringLiteral("customwidgets"));
                if (!custom)
                    return false;
                custom->children.removeIf([&](const DomPtr &c) {
                    const DomNode *cls = c->child(QStringLiteral("class"));
                    return c->tag == QLatin1String("customwidget") && cls && cls->text.trimmed() == className;
                });
                if (custom->children.isEmpty())
                    ui.children.removeIf([&](const DomPtr &c) { return c.get() == custom; });
                for (const QWidget *w : selectedWidgets())
                    selection << w->objectName();
                return true;
            });
            return true;
        }
    return false;
}

} // namespace QtDesignerPrivate
