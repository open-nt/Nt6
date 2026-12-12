// MIT License - see LICENSE
#include "formwindow_p.h"
#include <QtDesigner/extension.h>
#include <QtCore/qelapsedtimer.h>
#include <cstdio>

#include "formdom_p.h"
#include "propertysheet_p.h"
#include "uibuilder_p.h"

#include <QtCore/qbuffer.h>
#include <QtCore/qmimedata.h>
#include <QtCore/qpointer.h>
#include <QtCore/qsavefile.h>
#include <QtGui/qclipboard.h>
#include <QtGui/qdrag.h>
#include <QtGui/qevent.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qpainter.h>
#include <QtGui/qundostack.h>
#include <QtUiTools/quiloader.h>
#include <QtWidgets/qinputdialog.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qlineedit.h>
#include <QtWidgets/qstackedwidget.h>
#include <QtWidgets/qtoolbox.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qgroupbox.h>
#include <QtWidgets/qlayout.h>
#include <QtWidgets/qtreewidget.h>
#include <QtWidgets/qtablewidget.h>
#include <QtWidgets/qdialogbuttonbox.h>
#include <QtWidgets/qdialog.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qmenu.h>
#include <QtWidgets/qmenubar.h>
#include <QtWidgets/qtoolbar.h>
#include <QtWidgets/qwizard.h>
#include <QtWidgets/qmdiarea.h>
#include <QtWidgets/qtabbar.h>
#include <QtWidgets/qtabwidget.h>

#include <algorithm>
#include <functional>

using namespace QtUiPrivate;

namespace QtDesignerPrivate {

// NT_DESIGNER_PROFILE=1 prints, once a second, how often and how long the overlay painted and tracked drops.
struct ProfileScope {
    explicit ProfileScope(const char *what) : name(what) {
        if (enabled())
            timer.start();
    }
    ~ProfileScope() {
        if (!enabled())
            return;
        static QHash<QByteArray, QPair<int, qint64>> totals;
        static QElapsedTimer since;
        if (!since.isValid())
            since.start();
        auto &t = totals[name];
        ++t.first;
        t.second += timer.nsecsElapsed();
        if (since.elapsed() >= 1000) {
            for (auto it = totals.cbegin(); it != totals.cend(); ++it)
                std::fprintf(stderr, "profile %-10s %4d calls %8.2f ms\n", it.key().constData(), it.value().first,
                             double(it.value().second) / 1e6);
            std::fprintf(stderr, "--\n");
            totals.clear();
            since.restart();
        }
    }
    static bool enabled() {
        static const bool on = qEnvironmentVariableIsSet("NT_DESIGNER_PROFILE");
        return on;
    }
    QByteArray name;
    QElapsedTimer timer;
};

namespace {

const QString kFakeTopLevel = QStringLiteral("__qt_fake_top_level");

} // namespace

QString classNameOf(const DomNode &widgetNode) { return widgetNode.attribute(QStringLiteral("class")); }

// ------------------------------------------------------------------------------------------------ undo commands

namespace {

enum CommandId { GeometryId = 0x4e01, PropertyId = 0x4e02 };

// Adds or removes the widgets of one subtree. The removal remembers what the form said about the widgets that
// were in it (the tab order and the connections), so that undo gives it back.
class AddRemoveCommand : public QUndoCommand {
public:
    AddRemoveCommand(FormWindow *fw, bool add, DomNode *parent, int index, DomPtr node, const QString &text)
        : QUndoCommand(text), m_fw(fw), m_add(add),
          m_parentName(parent ? parent->attribute(QStringLiteral("name")) : QString()), m_index(index),
          m_node(std::move(node)) {
        if (!add) {
            DomNode *p = findParent(*fw->rootNode(), m_node.get());
            m_parentName = p ? p->attribute(QStringLiteral("name")) : QString();
            m_index = p ? int(std::find_if(p->children.begin(), p->children.end(),
                                           [&](const DomPtr &c) { return c == m_node; }) -
                              p->children.begin())
                        : 0;
            for (const char *tag : {"tabstops", "connections"})
                if (const DomNode *s = fw->rootNode()->child(QString::fromLatin1(tag)))
                    m_sections.append(cloneNode(*s));
        }
    }
    void redo() override { m_add ? attach() : detach(); }
    void undo() override { m_add ? detach() : attach(); }

private:
    DomNode *parentNode() const {
        // The form's own widget has the name of its class in <class>; look the parent up by name.
        QWidget *w = m_fw->widgetNamed(m_parentName);
        return w ? m_fw->nodeOf(w) : nullptr;
    }
    void attach() {
        DomNode *p = parentNode();
        if (!p)
            return;
        if (m_index < 0 || m_index > p->children.size())
            m_index = int(p->children.size());
        QWidget *w = m_fw->attach(p, m_index, m_node);
        if (!m_add) {
            // Undo of a deletion: the form's own references come back.
            DomNode *ui = m_fw->rootNode();
            for (const DomPtr &s : m_sections) {
                bool done = false;
                for (auto &c : ui->children)
                    if (c->tag == s->tag) {
                        c = cloneNode(*s);
                        done = true;
                    }
                if (!done)
                    ui->children.append(cloneNode(*s));
            }
            m_fw->noteStructureChanged();
        }
        if (w)
            m_fw->setSelection({w});
    }
    void detach() {
        QSet<QString> names;
        collectNames(*m_node, names);
        m_fw->detach(m_node.get());
        if (!m_add) {
            // The references to the widgets go with them.
            DomNode *ui = m_fw->rootNode();
            if (DomNode *stops = ui->child(QStringLiteral("tabstops")))
                stops->children.removeIf([&](const DomPtr &c) { return names.contains(c->text.trimmed()); });
            if (DomNode *connections = ui->child(QStringLiteral("connections")))
                connections->children.removeIf([&](const DomPtr &c) {
                    for (const char *tag : {"sender", "receiver"})
                        if (const DomNode *e = c->child(QString::fromLatin1(tag)))
                            if (names.contains(e->text.trimmed()))
                                return true;
                    return false;
                });
        }
        m_fw->setSelection({});
    }

    FormWindow *m_fw;
    bool m_add;
    QString m_parentName;
    int m_index;
    DomPtr m_node;
    QList<DomPtr> m_sections;
};

class GeometryCommand : public QUndoCommand {
public:
    GeometryCommand(FormWindow *fw, const QList<QWidget *> &widgets, const QList<QRect> &geometries, bool merge)
        : QUndoCommand(widgets.size() == 1 ? QStringLiteral("Move or resize %1").arg(widgets.first()->objectName())
                                           : QStringLiteral("Move or resize widgets")),
          m_fw(fw), m_merge(merge) {
        for (int i = 0; i < widgets.size(); ++i) {
            m_names << widgets.at(i)->objectName();
            m_old << widgets.at(i)->geometry();
            m_new << geometries.at(i);
        }
        // The previous geometry is the geometry that the form has: for the main container the saved one.
        for (int i = 0; i < widgets.size(); ++i)
            if (fw->isMainContainer(widgets.at(i))) {
                const QRect saved = geometryOf(*fw->nodeOf(widgets.at(i)));
                m_old[i] = QRect(saved.topLeft(), widgets.at(i)->size());
            }
    }
    int id() const override { return m_merge ? GeometryId : -1; }
    bool mergeWith(const QUndoCommand *other) override {
        const auto *o = dynamic_cast<const GeometryCommand *>(other);
        if (!o || !m_merge || !o->m_merge || o->m_names != m_names)
            return false;
        m_new = o->m_new;
        return true;
    }
    void redo() override { apply(m_new); }
    void undo() override { apply(m_old); }

private:
    void apply(const QList<QRect> &rects) {
        for (int i = 0; i < m_names.size(); ++i)
            if (QWidget *w = m_fw->widgetNamed(m_names.at(i)))
                m_fw->applyGeometry(w, rects.at(i));
        emit m_fw->geometryChanged();
    }
    FormWindow *m_fw;
    bool m_merge;
    QStringList m_names;
    QList<QRect> m_old, m_new;
};

class PropertyCommand : public QUndoCommand {
public:
    struct Entry {
        QString widget;
        DomPtr oldElement, newElement;
        QVariant oldValue, newValue;
    };
    PropertyCommand(FormWindow *fw, QString property, QList<Entry> entries, const QString &text, bool mergeable = true)
        : QUndoCommand(text), m_fw(fw), m_property(std::move(property)), m_entries(std::move(entries)),
          m_mergeable(mergeable) {}
    int id() const override { return m_mergeable ? PropertyId : -1; }
    bool mergeWith(const QUndoCommand *other) override {
        const auto *o = dynamic_cast<const PropertyCommand *>(other);
        if (!o || o->m_property != m_property || o->m_entries.size() != m_entries.size())
            return false;
        for (int i = 0; i < m_entries.size(); ++i)
            if (o->m_entries.at(i).widget != m_entries.at(i).widget)
                return false;
        for (int i = 0; i < m_entries.size(); ++i) {
            m_entries[i].newElement = o->m_entries.at(i).newElement;
            m_entries[i].newValue = o->m_entries.at(i).newValue;
        }
        return true;
    }
    void redo() override {
        for (const Entry &e : m_entries)
            if (QWidget *w = m_fw->widgetNamed(e.widget))
                m_fw->applyProperty(w, m_property, e.newValue, e.newElement);
    }
    void undo() override {
        for (const Entry &e : m_entries)
            if (QWidget *w = m_fw->widgetNamed(e.widget))
                m_fw->applyProperty(w, m_property, e.oldValue, e.oldElement);
    }

private:
    FormWindow *m_fw;
    QString m_property;
    QList<Entry> m_entries;
    bool m_mergeable;
};

class RenameCommand : public QUndoCommand {
public:
    RenameCommand(FormWindow *fw, QString from, QString to)
        : QUndoCommand(QStringLiteral("Rename %1").arg(from)), m_fw(fw), m_from(std::move(from)), m_to(std::move(to)) {}
    void redo() override { rename(m_from, m_to); }
    void undo() override { rename(m_to, m_from); }

private:
    void rename(const QString &from, const QString &to) {
        if (QWidget *w = m_fw->widgetNamed(from))
            m_fw->renameWidget(w, to);
    }
    FormWindow *m_fw;
    QString m_from, m_to;
};

// Moves a widget in the order of its siblings: the stacking order and the order of the file.
class ReorderCommand : public QUndoCommand {
public:
    ReorderCommand(FormWindow *fw, const QString &name, bool toFront)
        : QUndoCommand(toFront ? QStringLiteral("Raise %1").arg(name) : QStringLiteral("Lower %1").arg(name)), m_fw(fw),
          m_name(name), m_front(toFront) {
        DomNode *n = nodeFor();
        DomNode *p = n ? findParent(*fw->rootNode(), n) : nullptr;
        if (p)
            for (int i = 0; i < p->children.size(); ++i)
                if (p->children.at(i).get() == n)
                    m_old = i;
    }
    bool isNoop() const {
        DomNode *n = nodeFor();
        DomNode *p = n ? findParent(*m_fw->rootNode(), n) : nullptr;
        return !p || m_old < 0 || target(*p) == m_old;
    }
    void redo() override { move(true); }
    void undo() override { move(false); }

private:
    DomNode *nodeFor() const {
        QWidget *w = m_fw->widgetNamed(m_name);
        return w ? m_fw->nodeOf(w) : nullptr;
    }
    int target(const DomNode &parent) const {
        int first = -1, last = -1;
        for (int i = 0; i < parent.children.size(); ++i)
            if (parent.children.at(i)->tag == QLatin1String("widget")) {
                if (first < 0)
                    first = i;
                last = i;
            }
        return m_front ? last : first;
    }
    void move(bool forward) {
        QWidget *w = m_fw->widgetNamed(m_name);
        DomNode *n = nodeFor();
        DomNode *p = n ? findParent(*m_fw->rootNode(), n) : nullptr;
        if (!w || !p)
            return;
        int from = -1;
        for (int i = 0; i < p->children.size(); ++i)
            if (p->children.at(i).get() == n)
                from = i;
        const int to = forward ? target(*p) : m_old;
        DomPtr keep = p->children.at(from);
        p->children.removeAt(from);
        p->children.insert(to, keep);
        if (forward ? m_front : !m_front)
            w->raise();
        else
            w->lower();
        m_fw->noteStructureChanged();
        m_fw->update();
    }
    FormWindow *m_fw;
    QString m_name;
    bool m_front;
    int m_old = -1;
};

} // namespace

// ----------------------------------------------------------------------------------------------------- overlay

// The item editor of a tree widget: the items in place, a new item, a child, delete.
static void editTreeItems(FormWindow *fw, QWidget *w) {
    const QStringList columns = fw->headers(w, false);
    const int count = qMax(1, int(columns.size()));
    QDialog dialog(fw);
    dialog.setWindowTitle(QCoreApplication::translate("FormOverlay", "Edit Tree Items"));
    auto *tree = new QTreeWidget(&dialog);
    tree->setColumnCount(count);
    tree->setHeaderLabels(columns.isEmpty() ? QStringList{QString()} : columns);
    std::function<void(const QList<TreeItemData> &, QTreeWidgetItem *)> fill = [&](const QList<TreeItemData> &list,
                                                                                   QTreeWidgetItem *parent) {
        for (const TreeItemData &d : list) {
            auto *it = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(tree);
            for (int c = 0; c < count; ++c)
                it->setText(c, d.texts.value(c));
            it->setFlags(it->flags() | Qt::ItemIsEditable);
            fill(d.children, it);
        }
    };
    fill(fw->treeItems(w), nullptr);
    tree->expandAll();
    auto *add = new QPushButton(QCoreApplication::translate("FormOverlay", "&New Item"), &dialog);
    auto *child = new QPushButton(QCoreApplication::translate("FormOverlay", "New &Child"), &dialog);
    auto *remove = new QPushButton(QCoreApplication::translate("FormOverlay", "&Delete"), &dialog);
    auto make = [tree, count](QTreeWidgetItem *parent) {
        auto *it = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(tree);
        it->setText(0, QCoreApplication::translate("FormOverlay", "New Item"));
        it->setFlags(it->flags() | Qt::ItemIsEditable);
        if (parent)
            parent->setExpanded(true);
        tree->setCurrentItem(it);
        Q_UNUSED(count)
    };
    QObject::connect(add, &QPushButton::clicked, &dialog, [make, tree] {
        QTreeWidgetItem *cur = tree->currentItem();
        make(cur ? cur->parent() : nullptr);
    });
    QObject::connect(child, &QPushButton::clicked, &dialog, [make, tree] {
        if (QTreeWidgetItem *cur = tree->currentItem())
            make(cur);
    });
    QObject::connect(remove, &QPushButton::clicked, &dialog, [tree] { delete tree->currentItem(); });
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    auto *row = new QHBoxLayout;
    row->addWidget(add);
    row->addWidget(child);
    row->addWidget(remove);
    row->addStretch();
    auto *layout = new QVBoxLayout(&dialog);
    layout->addLayout(row);
    layout->addWidget(tree);
    layout->addWidget(buttons);
    dialog.resize(480, 360);
    if (dialog.exec() != QDialog::Accepted)
        return;
    std::function<QList<TreeItemData>(QTreeWidgetItem *)> read = [&](QTreeWidgetItem *parent) {
        QList<TreeItemData> list;
        const int n = parent ? parent->childCount() : tree->topLevelItemCount();
        for (int i = 0; i < n; ++i) {
            QTreeWidgetItem *it = parent ? parent->child(i) : tree->topLevelItem(i);
            TreeItemData d;
            for (int c = 0; c < count; ++c)
                d.texts << it->text(c);
            d.children = read(it);
            list << d;
        }
        return list;
    };
    fw->setTreeItems(w, read(nullptr));
}

// The item editor of a table widget: the cells that have an item, in a grid of the size the form gives it.
static void editTableCells(FormWindow *fw, QWidget *w) {
    const int columns = int(fw->headers(w, false).size()), rows = int(fw->headers(w, true).size());
    QDialog dialog(fw);
    dialog.setWindowTitle(QCoreApplication::translate("FormOverlay", "Edit Table Items"));
    auto *table = new QTableWidget(rows, columns, &dialog);
    table->setHorizontalHeaderLabels(fw->headers(w, false));
    table->setVerticalHeaderLabels(fw->headers(w, true));
    for (const TableCell &c : fw->tableCells(w))
        if (c.row < rows && c.column < columns)
            table->setItem(c.row, c.column, new QTableWidgetItem(c.text));
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(table);
    layout->addWidget(buttons);
    dialog.resize(520, 360);
    if (dialog.exec() != QDialog::Accepted)
        return;
    QList<TableCell> cells;
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < columns; ++c)
            if (const QTableWidgetItem *it = table->item(r, c); it && !it->text().isEmpty())
                cells.append({r, c, it->text()});
    fw->setTableCells(w, cells);
}

class FormOverlay : public QWidget {
public:
    explicit FormOverlay(FormWindow *fw) : QWidget(fw), m_fw(fw) {
        setFocusPolicy(Qt::StrongFocus);
        setMouseTracking(true);
        setAcceptDrops(true);
    }

    static constexpr int HandleSize = 7;
    enum Handle { None = -1, TopLeft, Top, TopRight, Right, BottomRight, Bottom, BottomLeft, Left };

    QRect handleRect(const QRect &r, int handle) const {
        QPoint c;
        switch (handle) {
        case TopLeft:
            c = r.topLeft();
            break;
        case Top:
            c = QPoint(r.center().x(), r.top());
            break;
        case TopRight:
            c = r.topRight();
            break;
        case Right:
            c = QPoint(r.right(), r.center().y());
            break;
        case BottomRight:
            c = r.bottomRight();
            break;
        case Bottom:
            c = QPoint(r.center().x(), r.bottom());
            break;
        case BottomLeft:
            c = r.bottomLeft();
            break;
        default:
            c = QPoint(r.left(), r.center().y());
            break;
        }
        return QRect(c.x() - HandleSize / 2, c.y() - HandleSize / 2, HandleSize, HandleSize);
    }

    // The handle of the one selected widget under pos.
    int handleAt(const QPoint &pos) const {
        QWidget *w = m_fw->currentWidget();
        if (!w || m_fw->selectedWidgets().size() != 1 || m_fw->isLaidOut(w))
            return None;
        const QRect r = m_fw->formRect(w);
        for (int h = TopLeft; h <= Left; ++h) {
            if (m_fw->isMainContainer(w) && h != Right && h != BottomRight && h != Bottom)
                continue;
            if (handleRect(r, h).adjusted(-2, -2, 2, 2).contains(pos))
                return h;
        }
        return None;
    }

    static Qt::CursorShape cursorFor(int handle) {
        switch (handle) {
        case TopLeft:
        case BottomRight:
            return Qt::SizeFDiagCursor;
        case TopRight:
        case BottomLeft:
            return Qt::SizeBDiagCursor;
        case Top:
        case Bottom:
            return Qt::SizeVerCursor;
        default:
            return Qt::SizeHorCursor;
        }
    }

    QWidget *dropContainer(const QPoint &pos) const {
        QWidget *w = m_fw->widgetAt(pos);
        while (w && !m_fw->isContainerWidget(w))
            w = m_fw->formParent(w);
        return w;
    }

    // The container under pos, not counting the widgets that are being moved, and not those inside them.
    QWidget *containerExcluding(const QPoint &pos, const QList<QWidget *> &moved) const {
        // Widgets are not hidden and shown again here: that would lay the form out and paint it on every move of
        // the mouse. The widget under the pointer is left through its parents until it is none of the moved ones.
        QWidget *w = m_fw->widgetAt(pos);
        for (QWidget *p = w; p; p = m_fw->formParent(p))
            if (moved.contains(p))
                w = m_fw->formParent(p);
        while (w && !m_fw->isContainerWidget(w))
            w = m_fw->formParent(w);
        return w;
    }

    // Where in the container, under the pointer, a drop goes: a slot of its layout, or just the container.
    // The part of the overlay that shows the drop: the frame of the target and the line of the slot.
    QRegion dropArea() const {
        QRegion r;
        if (m_dropTarget)
            r += m_fw->formRect(m_dropTarget).adjusted(-2, -2, 2, 2);
        if (m_slot.isValid())
            r += m_slot.indicator.adjusted(-2, -2, 2, 2);
        return r;
    }

    void trackDrop(const QPoint &pos, const QString &what, const QList<QWidget *> &excluded) {
        ProfileScope profile("trackDrop");
        const QRegion before = dropArea();
        m_slot = DropSlot();
        QWidget *c = excluded.isEmpty() ? dropContainer(pos) : containerExcluding(pos, excluded);
        // Not into one of the widgets that are moved, nor into what is inside them.
        for (QWidget *w : excluded)
            for (QWidget *p = c; p; p = m_fw->formParent(p))
                if (p == w)
                    c = nullptr;
        if (c && c->layout()) {
            m_slot = m_fw->dropSlotAt(c, c->mapFrom(m_fw, pos));
            if (!m_slot.isValid())
                c = nullptr;
        } else if (c && (FormWindow::isSpacerClass(what) || (excluded.isEmpty() && !m_fw->acceptsChildren(c)))) {
            c = nullptr; // a spacer only lives in a layout; a widget only in a container
        }
        if (c != m_dropTarget || m_slot.indicator != m_lastIndicator) {
            m_dropTarget = c;
            m_lastIndicator = m_slot.indicator;
            update(before + dropArea()); // not the whole form: the widgets under the overlay paint again with it
        }
    }

    // The dots of the grid for the main container, drawn once for its size, the grid and the pixel ratio.
    const QImage &gridImage() {
        const QSize g = m_fw->grid();
        const QSize size = m_fw->m_main->size();
        const qreal ratio = devicePixelRatioF();
        if (m_tile.isNull() || m_tileSize != g || m_tileMain != size || m_tileRatio != ratio) {
            m_tile = QImage((QSizeF(size) * ratio).toSize(), QImage::Format_ARGB32_Premultiplied);
            m_tile.setDevicePixelRatio(ratio);
            m_tile.fill(Qt::transparent);
            QPainter t(&m_tile);
            t.setPen(QColor(0, 0, 0, 110));
            for (int y = g.height(); y < size.height(); y += g.height())
                for (int x = g.width(); x < size.width(); x += g.width())
                    t.drawPoint(x, y);
            m_tileSize = g;
            m_tileMain = size;
            m_tileRatio = ratio;
        }
        return m_tile;
    }

    void paintEvent(QPaintEvent *event) override {
        ProfileScope profile("paint");
        QPainter p(this);
        if (m_fw->gridVisible() && m_fw->m_main) {
            // The dots of the grid fill the part of the form that no child covers; they are copied from an
            // image, since drawing a point at a time through a clip was far too slow on a large screen.
            const QRect m = m_fw->m_main->geometry();
            QRegion free(m);
            for (QObject *c : m_fw->m_main->children())
                if (auto *cw = qobject_cast<QWidget *>(c); cw && cw->isVisible())
                    free = free.subtracted(QRegion(cw->geometry().translated(m_fw->m_main->pos())));
            free = free.intersected(event->region());
            const QImage &dots = gridImage();
            const qreal ratio = dots.devicePixelRatio();
            for (const QRect &r : free) {
                const QRect local = r.translated(-m.topLeft());
                p.drawImage(
                    QRectF(r), dots,
                    QRectF(local.x() * ratio, local.y() * ratio, local.width() * ratio, local.height() * ratio));
            }
        }
        // The layouts of the form: a red frame around the layout widgets, and around the layout of what is selected.
        p.setBrush(Qt::NoBrush);
        for (QWidget *w : m_fw->formWidgets()) {
            if (!w->layout())
                continue;
            const bool layoutWidget = w->objectName().startsWith(QLatin1String("layoutWidget"));
            if (!layoutWidget && !m_fw->isSelected(w))
                continue;
            p.setPen(QPen(QColor(0xcc, 0x22, 0x22), 1, layoutWidget ? Qt::SolidLine : Qt::DotLine));
            QRect r = m_fw->formRect(w);
            if (!layoutWidget)
                r = r.adjusted(2, 2, -3, -3);
            p.drawRect(r.adjusted(0, 0, -1, -1));
        }
        if (m_dropTarget) {
            p.setPen(QPen(QColor(0x2a, 0x82, 0xda), 2, Qt::DashLine));
            p.setBrush(Qt::NoBrush);
            p.drawRect(m_fw->formRect(m_dropTarget).adjusted(1, 1, -2, -2));
        }
        if (m_slot.isValid()) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0xdd, 0x22, 0x22, 150));
            p.drawRect(m_slot.indicator);
        }
        if (m_fw->editMode() != EditMode::Widgets) {
            paintMode(p);
            return;
        }
        for (QWidget *w : m_fw->formWidgets())
            if (auto *bar = qobject_cast<QMenuBar *>(w); bar && bar->isVisible()) {
                p.setPen(QColor(0x88, 0x88, 0x88));
                p.drawText(m_fw->formRect(bar).translated(QPoint(m_fw->typeHereRect(bar).x(), 0)).adjusted(4, 0, 0, 0),
                           Qt::AlignVCenter | Qt::AlignLeft, tr("Type Here"));
            }
        const auto selection = m_fw->selectedWidgets();
        for (QWidget *w : selection) {
            if (!w)
                continue;
            const bool current = w == m_fw->currentWidget();
            const QRect r = m_fw->formRect(w);
            p.setPen(QPen(current ? QColor(0x2a, 0x82, 0xda) : QColor(0x55, 0x55, 0x55), 1));
            p.setBrush(Qt::NoBrush);
            p.drawRect(r.adjusted(0, 0, -1, -1));
            for (int h = TopLeft; h <= Left; ++h) {
                if (m_fw->isMainContainer(w) && h != Right && h != BottomRight && h != Bottom)
                    continue;
                if (m_fw->isLaidOut(w))
                    break;
                p.setPen(QColor(0x22, 0x22, 0x22));
                p.setBrush(current ? QColor(0x2a, 0x82, 0xda) : Qt::white);
                p.drawRect(handleRect(r, h));
            }
        }
        if (m_band) {
            p.setPen(QPen(QColor(0x2a, 0x82, 0xda), 1, Qt::DashLine));
            p.setBrush(QColor(0x2a, 0x82, 0xda, 40));
            p.drawRect(QRect(m_bandStart, m_bandNow).normalized());
        }
    }

    void mousePressEvent(QMouseEvent *e) override {
        setFocus();
        if (e->button() != Qt::LeftButton)
            return;
        const QPoint pos = e->position().toPoint();
        if (m_fw->editMode() != EditMode::Widgets) {
            pressInMode(pos);
            return;
        }
        m_press = pos;
        m_moved = false;
        m_handle = handleAt(pos);
        if (m_handle != None) {
            m_resizing = true;
            m_target = m_fw->currentWidget();
            m_startRect = m_target->geometry();
            return;
        }
        QWidget *hit = m_fw->widgetAt(pos);
        if (!hit)
            return;
        // A click on the tabs of a tab widget changes the page.
        if (QWidget *inner = m_fw->m_main->childAt(m_fw->m_main->mapFrom(m_fw, pos)))
            if (auto *bar = qobject_cast<QTabBar *>(inner))
                if (auto *tabs = qobject_cast<QTabWidget *>(bar->parentWidget())) {
                    const int index = bar->tabAt(bar->mapFrom(m_fw, pos));
                    if (index >= 0)
                        tabs->setCurrentIndex(index);
                }
        const bool toggle = e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier);
        if (hit == m_fw->m_main && !toggle) {
            m_fw->clearSelection();
            m_band = true;
            m_bandStart = m_bandNow = pos;
            m_bandContainer = hit;
            update();
            return;
        }
        if (toggle) {
            m_fw->selectWidget(hit, !m_fw->isSelected(hit));
            return;
        }
        if (!m_fw->isSelected(hit))
            m_fw->setSelection({hit});
        else if (m_fw->currentWidget() != hit) {
            QList<QWidget *> s = m_fw->selectedWidgets();
            s.removeAll(hit);
            s.append(hit);
            m_fw->setSelection(s);
        }
        beginMove();
        m_dragOut = false;
        if (m_moveWidgets.isEmpty())
            for (QWidget *w : m_fw->topLevelSelection())
                if (!m_fw->isMainContainer(w) && m_fw->isLaidOut(w))
                    m_dragOut = true;
    }

    void beginMove() {
        m_moving = false;
        m_moveWidgets.clear();
        m_moveStart.clear();
        for (QWidget *w : m_fw->topLevelSelection())
            if (!m_fw->isMainContainer(w) && !m_fw->isLaidOut(w)) {
                m_moveWidgets << w;
                m_moveStart << w->geometry();
            }
        m_moving = !m_moveWidgets.isEmpty();
    }

    void mouseMoveEvent(QMouseEvent *e) override {
        const QPoint pos = e->position().toPoint();
        if (m_fw->editMode() != EditMode::Widgets) {
            if (m_link && (e->buttons() & Qt::LeftButton)) {
                m_linkNow = pos;
                m_linkTo = linkTarget(pos);
                update();
            }
            return;
        }
        if (!(e->buttons() & Qt::LeftButton)) {
            const int h = handleAt(pos);
            setCursor(h == None ? QCursor(Qt::ArrowCursor) : QCursor(cursorFor(h)));
            return;
        }
        if (m_band) {
            m_bandNow = pos;
            update();
            return;
        }
        if ((pos - m_press).manhattanLength() < QApplication::startDragDistance() && !m_moved)
            return;
        m_moved = true;
        if (m_dragOut) {
            m_dragOut = false;
            QStringList names;
            for (QWidget *w : m_fw->topLevelSelection())
                if (!m_fw->isMainContainer(w))
                    names << w->objectName();
            auto *mime = new QMimeData;
            mime->setData(QLatin1String(MoveMimeType), names.join(QLatin1Char('\n')).toUtf8());
            auto *drag = new QDrag(this);
            drag->setMimeData(mime);
            drag->exec(Qt::MoveAction);
            m_slot = DropSlot();
            m_dropTarget = nullptr;
            update();
            return;
        }
        const QSize g = m_fw->snapToGrid() ? m_fw->grid() : QSize(1, 1);
        if (m_resizing && m_target) {
            QRect r = m_startRect;
            const QPoint d = pos - m_press;
            if (m_handle == TopLeft || m_handle == Left || m_handle == BottomLeft)
                r.setLeft(snapValue(r.left() + d.x(), g.width()));
            if (m_handle == TopRight || m_handle == Right || m_handle == BottomRight)
                r.setRight(snapValue(r.right() + 1 + d.x(), g.width()) - 1);
            if (m_handle == TopLeft || m_handle == Top || m_handle == TopRight)
                r.setTop(snapValue(r.top() + d.y(), g.height()));
            if (m_handle == BottomLeft || m_handle == Bottom || m_handle == BottomRight)
                r.setBottom(snapValue(r.bottom() + 1 + d.y(), g.height()) - 1);
            if (r.width() < 1)
                r.setWidth(1);
            if (r.height() < 1)
                r.setHeight(1);
            if (m_fw->isMainContainer(m_target))
                m_fw->m_main->resize(r.size());
            else
                m_target->setGeometry(r);
            m_fw->fitToMain();
            update();
            return;
        }
        if (m_moving) {
            QPoint d = pos - m_press;
            // The first widget goes to a point of the grid and the others move with it.
            const QRect first = m_moveStart.first();
            d.setX(snapValue(first.x() + d.x(), g.width()) - first.x());
            d.setY(snapValue(first.y() + d.y(), g.height()) - first.y());
            for (int i = 0; i < m_moveWidgets.size(); ++i)
                m_moveWidgets.at(i)->move(m_moveStart.at(i).topLeft() + d);
            update();
        }
    }

    void mouseReleaseEvent(QMouseEvent *e) override {
        if (e->button() != Qt::LeftButton)
            return;
        if (m_fw->editMode() != EditMode::Widgets) {
            releaseInMode(e->position().toPoint());
            return;
        }
        if (m_band) {
            const QRect band = QRect(m_bandStart, m_bandNow).normalized();
            m_band = false;
            QList<QWidget *> picked;
            for (QWidget *w : m_fw->formWidgets())
                if (w != m_bandContainer && m_fw->formParent(w) == m_bandContainer &&
                    m_fw->formRect(w).intersects(band))
                    picked << w;
            m_fw->setSelection(picked);
            update();
            return;
        }
        if (m_resizing && m_target) {
            const QRect now =
                m_fw->isMainContainer(m_target) ? QRect(m_target->pos(), m_fw->m_main->size()) : m_target->geometry();
            QWidget *t = m_target;
            m_resizing = false;
            m_target = nullptr;
            if (m_moved) {
                if (m_fw->isMainContainer(t)) {
                    m_fw->m_main->resize(m_startRect.size());
                    m_fw->setGeometries(
                        {t}, {QRect(m_fw->nodeOf(t) ? geometryOf(*m_fw->nodeOf(t)).topLeft() : QPoint(), now.size())});
                } else {
                    t->setGeometry(m_startRect);
                    m_fw->setGeometries({t}, {now});
                }
            }
            update();
            return;
        }
        if (m_moving && m_moved) {
            QList<QRect> now;
            for (QWidget *w : m_moveWidgets)
                now << w->geometry();
            // Over another container: the widgets go into it.
            const QPoint at = e->position().toPoint();
            QWidget *target = containerExcluding(at, m_moveWidgets);
            for (QWidget *w : m_moveWidgets)
                for (QWidget *p = target; p; p = m_fw->formParent(p))
                    if (p == w)
                        target = nullptr;
            if (target && target != m_fw->formParent(m_moveWidgets.first())) {
                DropSlot slot;
                QList<QRect> rects;
                if (target->layout()) {
                    slot = m_fw->dropSlotAt(target, target->mapFrom(m_fw, at));
                    target = slot.isValid() ? target : nullptr;
                } else if (m_fw->acceptsChildren(target)) {
                    for (QWidget *w : m_moveWidgets)
                        rects << QRect(target->mapFrom(m_fw, m_fw->formRect(w).topLeft()), w->size());
                } else {
                    target = nullptr;
                }
                if (target) {
                    for (int i = 0; i < m_moveWidgets.size(); ++i)
                        m_moveWidgets.at(i)->setGeometry(m_moveStart.at(i));
                    m_fw->moveWidgets(m_moveWidgets, target, rects, slot);
                    m_moving = false;
                    update();
                    return;
                }
            }
            for (int i = 0; i < m_moveWidgets.size(); ++i)
                m_moveWidgets.at(i)->setGeometry(m_moveStart.at(i));
            m_fw->setGeometries(m_moveWidgets, now);
        }
        m_moving = false;
        update();
    }

    void mouseDoubleClickEvent(QMouseEvent *e) override {
        if (e->button() != Qt::LeftButton || m_fw->editMode() != EditMode::Widgets)
            return;
        QWidget *w = m_fw->widgetAt(e->position().toPoint());
        if (auto *bar = qobject_cast<QMenuBar *>(w)) {
            m_fw->editMenuTitle(bar, bar->mapFrom(m_fw, e->position().toPoint()));
            return;
        }
        if (w && w != m_fw->mainContainer())
            if (auto *task = qt_extension<QDesignerTaskMenuExtension>(FormWindow::extensionManager(), w))
                if (QAction *edit = task->preferredEditAction()) {
                    edit->trigger();
                    return;
                }
        m_fw->editText(w);
    }

    void keyPressEvent(QKeyEvent *e) override {
        if (m_fw->editMode() != EditMode::Widgets) {
            if (e->key() == Qt::Key_Escape) {
                if (m_link) {
                    m_link = nullptr;
                    m_linkTo = nullptr;
                    update();
                } else {
                    m_fw->setEditMode(EditMode::Widgets);
                }
            }
            return;
        }
        if (e->key() == Qt::Key_F2 && m_fw->currentWidget()) {
            m_fw->editText(m_fw->currentWidget());
            return;
        }
        const bool shift = e->modifiers() & Qt::ShiftModifier;
        const bool control = e->modifiers() & Qt::ControlModifier;
        const QSize g = m_fw->snapToGrid() && !control ? m_fw->grid() : QSize(1, 1);
        QPoint d;
        switch (e->key()) {
        case Qt::Key_Left:
            d = QPoint(-1, 0);
            break;
        case Qt::Key_Right:
            d = QPoint(1, 0);
            break;
        case Qt::Key_Up:
            d = QPoint(0, -1);
            break;
        case Qt::Key_Down:
            d = QPoint(0, 1);
            break;
        case Qt::Key_Delete:
        case Qt::Key_Backspace:
            m_fw->deleteSelection();
            return;
        case Qt::Key_Escape:
            if (QWidget *p = m_fw->currentWidget() ? m_fw->formParent(m_fw->currentWidget()) : nullptr)
                m_fw->setSelection({p});
            else
                m_fw->clearSelection();
            return;
        default:
            QWidget::keyPressEvent(e);
            return;
        }
        const QPoint step(d.x() * g.width(), d.y() * g.height());
        if (shift)
            m_fw->resizeSelection(QSize(step.x(), step.y()));
        else
            m_fw->moveSelection(step);
    }

    void contextMenuEvent(QContextMenuEvent *e) override {
        if (m_fw->editMode() != EditMode::Widgets)
            return;
        QWidget *hit = m_fw->widgetAt(e->pos());
        if (hit && !m_fw->isSelected(hit))
            m_fw->setSelection({hit});
        QMenu menu;
        const bool any = !m_fw->selectedWidgets().isEmpty();
        menu.addAction(tr("Cut"), m_fw, &FormWindow::cut)->setEnabled(any);
        menu.addAction(tr("Copy"), m_fw, &FormWindow::copy)->setEnabled(any);
        menu.addAction(tr("Paste"), m_fw, &FormWindow::paste);
        menu.addAction(tr("Delete"), m_fw, &FormWindow::deleteSelection)->setEnabled(any);
        menu.addSeparator();
        menu.addAction(tr("Bring to Front"), m_fw, &FormWindow::raiseSelection)->setEnabled(any);
        menu.addAction(tr("Send to Back"), m_fw, &FormWindow::lowerSelection)->setEnabled(any);
        menu.addSeparator();
        // The task menu of the widget, from the plugins that registered a factory.
        if (auto *task =
                qt_extension<QDesignerTaskMenuExtension>(FormWindow::extensionManager(), m_fw->currentWidget())) {
            const QList<QAction *> actions = task->taskActions();
            for (QAction *a : actions)
                menu.addAction(a);
            if (!actions.isEmpty())
                menu.addSeparator();
        }
        if (QWidget *owner = m_fw->pagesOwner(m_fw->currentWidget())) {
            // The page that the menu is for: the selected page, or the current one of the selected container.
            QWidget *page = m_fw->currentWidget();
            int at = owner == page ? -1 : m_fw->pageIndex(page);
            if (at < 0) {
                if (auto *tabs = qobject_cast<QTabWidget *>(owner))
                    at = tabs->currentIndex();
                else if (auto *stack = qobject_cast<QStackedWidget *>(owner))
                    at = stack->currentIndex();
                else if (auto *box = qobject_cast<QToolBox *>(owner))
                    at = box->currentIndex();
                else if (auto *wizard = qobject_cast<QWizard *>(owner))
                    at = int(wizard->pageIds().indexOf(wizard->currentId()));
                else if (auto *mdi = qobject_cast<QMdiArea *>(owner)) {
                    if (mdi->activeSubWindow())
                        at = int(mdi->subWindowList(QMdiArea::CreationOrder).indexOf(mdi->activeSubWindow()));
                } else if (auto *ext = qt_extension<QDesignerContainerExtension>(FormWindow::extensionManager(), owner))
                    at = ext->currentIndex();
            }
            const int count = [&] {
                if (auto *tabs = qobject_cast<QTabWidget *>(owner))
                    return tabs->count();
                if (auto *stack = qobject_cast<QStackedWidget *>(owner))
                    return stack->count();
                if (auto *wizard = qobject_cast<QWizard *>(owner))
                    return int(wizard->pageIds().size());
                if (auto *mdi = qobject_cast<QMdiArea *>(owner))
                    return int(mdi->subWindowList().size());
                if (auto *ext = qt_extension<QDesignerContainerExtension>(FormWindow::extensionManager(), owner))
                    return ext->count();
                return qobject_cast<QToolBox *>(owner)->count();
            }();
            menu.addAction(tr("Insert Page Before Current Page"), m_fw, [=] { m_fw->insertPage(owner, qMax(at, 0)); });
            menu.addAction(tr("Insert Page After Current Page"), m_fw,
                           [=] { m_fw->insertPage(owner, at < 0 ? -1 : at + 1); });
            menu.addAction(tr("Delete Page"), m_fw, [=] { m_fw->removePage(owner, at); })
                ->setEnabled(at >= 0 && count > 0);
            menu.addAction(tr("Move Page Left"), m_fw, [=] { m_fw->movePage(owner, at, at - 1); })->setEnabled(at > 0);
            menu.addAction(tr("Move Page Right"), m_fw, [=] { m_fw->movePage(owner, at, at + 1); })
                ->setEnabled(at >= 0 && at < count - 1);
            menu.addSeparator();
        }
        if (QWidget *w = m_fw->currentWidget(); w && m_fw->isMainWindow(w)) {
            QPointer<QWidget> mw(w);
            FormWindow *fw = m_fw;
            menu.addAction(m_fw->hasMenuBar(w) ? tr("Remove Menu Bar") : tr("Create Menu Bar"), m_fw,
                           [=] { fw->setMenuBar(mw, !fw->hasMenuBar(mw)); });
            menu.addAction(tr("Add Menu..."), m_fw, [=] {
                bool ok = false;
                const QString title =
                    QInputDialog::getText(fw, tr("Add Menu"), tr("Title:"), QLineEdit::Normal, tr("Menu"), &ok);
                if (ok && mw)
                    fw->addMenu(mw, title);
            });
            menu.addAction(tr("Add Tool Bar"), m_fw, [=] { fw->addToolBar(mw); });
            menu.addAction(tr("Add Dock Widget"), m_fw, [=] { fw->addDockWidget(mw); });
            menu.addAction(m_fw->hasStatusBar(w) ? tr("Remove Status Bar") : tr("Create Status Bar"), m_fw,
                           [=] { fw->setStatusBar(mw, !fw->hasStatusBar(mw)); });
            menu.addSeparator();
        }
        if (QWidget *w = m_fw->currentWidget(); w && !m_fw->morphTargets(w).isEmpty()) {
            QMenu *morph = menu.addMenu(tr("Morph into"));
            for (const QString &cls : m_fw->morphTargets(w))
                morph->addAction(cls, m_fw, [fw = m_fw, w = QPointer<QWidget>(w), cls] {
                    if (w)
                        fw->morph(w, cls);
                });
        }
        if (QWidget *w = m_fw->currentWidget(); w && w != m_fw->mainContainer()) {
            if (m_fw->promotedBase(w).isEmpty()) {
                menu.addAction(tr("Promote to..."), m_fw, [fw = m_fw, w = QPointer<QWidget>(w)] {
                    if (!w)
                        return;
                    bool ok = false;
                    const QString cls = QInputDialog::getText(fw, tr("Promote to"), tr("Promoted class name:"),
                                                              QLineEdit::Normal, QString(), &ok);
                    if (!ok || cls.isEmpty())
                        return;
                    const QString header =
                        QInputDialog::getText(fw, tr("Promote to"), tr("Header file:"), QLineEdit::Normal,
                                              cls.toLower() + QStringLiteral(".h"), &ok);
                    if (ok)
                        fw->promote(w, cls, header);
                });
            } else {
                menu.addAction(tr("Demote to %1").arg(m_fw->promotedBase(w)), m_fw,
                               [fw = m_fw, w = QPointer<QWidget>(w)] {
                                   if (w)
                                       fw->demote(w);
                               });
            }
            menu.addAction(tr("Change objectName..."), m_fw, [fw = m_fw, w = QPointer<QWidget>(w)] {
                if (!w)
                    return;
                bool ok = false;
                const QString name = QInputDialog::getText(fw, tr("Change Object Name"), tr("Object name:"),
                                                           QLineEdit::Normal, w->objectName(), &ok);
                if (ok)
                    fw->setPropertyValue({w}, QStringLiteral("objectName"), name);
            });
        }
        if (QWidget *w = m_fw->currentWidget(); w && m_fw->hasItems(w)) {
            menu.addAction(tr("Edit Items..."), m_fw, [fw = m_fw, w = QPointer<QWidget>(w)] {
                if (!w)
                    return;
                bool ok = false;
                const QString text = QInputDialog::getMultiLineText(fw, tr("Edit Items"), tr("One item on each line:"),
                                                                    fw->items(w).join(QLatin1Char('\n')), &ok);
                if (!ok)
                    return;
                QStringList list = text.split(QLatin1Char('\n'));
                if (list.size() == 1 && list.first().isEmpty())
                    list.clear();
                fw->setItems(w, list);
            });
            menu.addSeparator();
        }
        if (QWidget *w = m_fw->currentWidget();
            w && (qobject_cast<QTreeWidget *>(w) || qobject_cast<QTableWidget *>(w))) {
            menu.addAction(tr("Edit Items..."), m_fw, [fw = m_fw, w = QPointer<QWidget>(w)] {
                if (!w)
                    return;
                if (qobject_cast<QTreeWidget *>(w))
                    editTreeItems(fw, w);
                else
                    editTableCells(fw, w);
            });
        }
        if (QWidget *w = m_fw->currentWidget(); w && qobject_cast<QLabel *>(w)) {
            QMenu *buddy = menu.addMenu(tr("Set Buddy"));
            QPointer<QWidget> label(w);
            FormWindow *fw = m_fw;
            buddy->addAction(tr("(none)"), m_fw, [=] {
                if (label)
                    fw->setBuddy(label, QString());
            });
            for (const QWidget *c : m_fw->formWidgets())
                if (c != w && c != m_fw->mainContainer() && c->focusPolicy() != Qt::NoFocus)
                    buddy->addAction(c->objectName(), m_fw, [=] {
                        if (label)
                            fw->setBuddy(label, c->objectName());
                    });
        }
        menu.addAction(tr("Edit Tab Order..."), m_fw, &FormWindow::editTabOrder);
        for (bool rows : {false, true}) {
            QWidget *w = m_fw->currentWidget();
            if (!w || !m_fw->hasHeaders(w, rows))
                continue;
            menu.addAction(rows ? tr("Edit Rows...") : tr("Edit Columns..."), m_fw,
                           [fw = m_fw, w = QPointer<QWidget>(w), rows] {
                               if (!w)
                                   return;
                               bool ok = false;
                               const QString text = QInputDialog::getMultiLineText(
                                   fw, rows ? tr("Edit Rows") : tr("Edit Columns"), tr("One header on each line:"),
                                   fw->headers(w, rows).join(QLatin1Char('\n')), &ok);
                               if (!ok)
                                   return;
                               QStringList list = text.split(QLatin1Char('\n'));
                               if (list.size() == 1 && list.first().isEmpty())
                                   list.clear();
                               fw->setHeaders(w, rows, list);
                           });
        }
        menu.addAction(tr("Select All"), m_fw, &FormWindow::selectAll);
        menu.exec(e->globalPos());
    }

    static bool acceptsMime(const QMimeData *m) {
        return m->hasFormat(QLatin1String(WidgetMimeType)) || m->hasFormat(QLatin1String(MoveMimeType)) ||
               m->hasFormat(QLatin1String(ActionMimeType));
    }

    // The menu or tool bar of the form under pos that an action can be dropped on: a tool bar, a menu, or the menu
    // that the title under pos in a menu bar opens.
    QWidget *actionTarget(const QPoint &pos) const {
        QWidget *w = m_fw->widgetAt(pos);
        if (auto *bar = qobject_cast<QMenuBar *>(w)) {
            QAction *a = bar->actionAt(bar->mapFrom(m_fw, pos));
            QMenu *menu = a ? QMenu::menuInAction(a) : nullptr;
            return menu ? m_fw->widgetNamed(menu->objectName()) : nullptr;
        }
        return qobject_cast<QMenu *>(w) || qobject_cast<QToolBar *>(w) ? w : nullptr;
    }
    QList<QWidget *> movedBy(const QMimeData *m) const {
        QList<QWidget *> ws;
        if (m->hasFormat(QLatin1String(MoveMimeType)))
            for (const QString &n :
                 QString::fromUtf8(m->data(QLatin1String(MoveMimeType))).split(QLatin1Char('\n'), Qt::SkipEmptyParts))
                if (QWidget *w = m_fw->widgetNamed(n))
                    ws << w;
        return ws;
    }
    void dragEnterEvent(QDragEnterEvent *e) override {
        if (acceptsMime(e->mimeData()))
            e->acceptProposedAction();
    }
    void dragMoveEvent(QDragMoveEvent *e) override {
        ProfileScope profile("dragMove");
        const QMimeData *m = e->mimeData();
        if (m->hasFormat(QLatin1String(ActionMimeType))) {
            const QRegion before = dropArea();
            m_slot = DropSlot();
            m_dropTarget = actionTarget(e->position().toPoint());
            update(before + dropArea());
            if (m_dropTarget)
                e->acceptProposedAction();
            else
                e->ignore();
            return;
        }
        trackDrop(e->position().toPoint(), QString::fromUtf8(m->data(QLatin1String(WidgetMimeType))), movedBy(m));
        if (m_dropTarget)
            e->acceptProposedAction();
        else
            e->ignore();
    }
    void dragLeaveEvent(QDragLeaveEvent *) override {
        const QRegion before = dropArea();
        m_dropTarget = nullptr;
        m_slot = DropSlot();
        update(before);
    }
    void dropEvent(QDropEvent *e) override {
        const QMimeData *m = e->mimeData();
        const QPoint at = e->position().toPoint();
        if (m->hasFormat(QLatin1String(ActionMimeType))) {
            QWidget *target = actionTarget(at);
            const QString action = QString::fromUtf8(m->data(QLatin1String(ActionMimeType)));
            const QRegion before = dropArea();
            m_dropTarget = nullptr;
            update(before);
            if (target && !m_fw->actionUsers(action).contains(target->objectName()) &&
                m_fw->addActionTo(action, target->objectName()))
                e->acceptProposedAction();
            return;
        }
        const QList<QWidget *> moved = movedBy(m);
        const QString cls = QString::fromUtf8(m->data(QLatin1String(WidgetMimeType)));
        trackDrop(at, cls, moved);
        QWidget *c = m_dropTarget;
        const DropSlot slot = m_slot;
        m_dropTarget = nullptr;
        m_slot = DropSlot();
        if (!c) {
            update();
            return;
        }
        if (!moved.isEmpty()) {
            QList<QRect> rects;
            if (!c->layout())
                for (int i = 0; i < moved.size(); ++i)
                    rects << QRect(c->mapFrom(m_fw, at) + QPoint(10 * i, 10 * i), moved.at(i)->size());
            m_fw->moveWidgets(moved, c, rects, slot);
        } else if (c->layout()) {
            m_fw->insertIntoLayout(cls, slot);
        } else {
            m_fw->insertWidget(cls, c, c->mapFrom(m_fw, at));
        }
        e->acceptProposedAction();
        setFocus();
        update();
    }

    // The widget that a drag of the connection or buddy mode ends on, if it can: any widget for a connection, a
    // widget that is not the label for a buddy.
    QWidget *linkTarget(const QPoint &pos) const {
        QWidget *w = m_fw->widgetAt(pos);
        if (!w)
            return nullptr;
        if (m_fw->editMode() == EditMode::Buddies && (w == m_link || w == m_fw->m_main))
            return nullptr;
        return w;
    }

    void pressInMode(const QPoint &pos) {
        QWidget *w = m_fw->widgetAt(pos);
        switch (m_fw->editMode()) {
        case EditMode::TabOrder:
            if (w && w != m_fw->m_main)
                m_fw->tabOrderClick(w);
            update();
            break;
        case EditMode::Buddies:
            if (!qobject_cast<QLabel *>(w))
                return;
            [[fallthrough]];
        case EditMode::SignalsSlots:
            if (w) {
                m_link = w;
                m_linkNow = pos;
                m_linkTo = nullptr;
                update();
            }
            break;
        case EditMode::Widgets:
            break;
        }
    }

    void releaseInMode(const QPoint &pos) {
        QWidget *from = m_link;
        QWidget *to = from ? linkTarget(pos) : nullptr;
        m_link = nullptr;
        m_linkTo = nullptr;
        update();
        if (!from || !to)
            return;
        if (m_fw->editMode() == EditMode::Buddies)
            m_fw->setBuddy(from, to->objectName());
        else
            m_fw->connectWidgets(from, to);
    }

    static void drawArrow(QPainter &p, const QPointF &a, const QPointF &b) {
        p.drawLine(a, b);
        const QLineF l(b, a);
        if (l.length() < 1)
            return;
        for (const qreal turn : {25.0, -25.0}) {
            QLineF head(b, b + QPointF(1, 0));
            head.setLength(9);
            head.setAngle(l.angle() + turn);
            p.drawLine(head);
        }
    }

    void drawLink(QPainter &p, const QWidget *from, const QWidget *to, const QColor &color) {
        if (!from || !to)
            return;
        p.setPen(QPen(color, 2));
        const QPoint a = m_fw->formRect(from).center();
        if (from == to) {
            p.drawEllipse(a + QPoint(0, -m_fw->formRect(from).height() / 2 - 8), 8, 8);
            return;
        }
        drawArrow(p, a, m_fw->formRect(to).center());
    }

    void paintMode(QPainter &p) {
        p.setBrush(Qt::NoBrush);
        const EditMode mode = m_fw->editMode();
        if (mode == EditMode::SignalsSlots) {
            for (const Connection &c : m_fw->connections())
                drawLink(p, m_fw->widgetNamed(c.sender), m_fw->widgetNamed(c.receiver), QColor(0x2a, 0x82, 0xda));
        } else if (mode == EditMode::Buddies) {
            for (QWidget *w : m_fw->formWidgets())
                if (qobject_cast<QLabel *>(w)) {
                    const QString buddy = m_fw->buddyOf(w);
                    if (!buddy.isEmpty())
                        drawLink(p, w, m_fw->widgetNamed(buddy), QColor(0x22, 0x99, 0x44));
                }
        } else if (mode == EditMode::TabOrder) {
            const QStringList order = m_fw->tabOrder();
            for (int i = 0; i < order.size(); ++i) {
                const QWidget *w = m_fw->widgetNamed(order.at(i));
                if (!w)
                    continue;
                const QPoint c = m_fw->formRect(w).topLeft();
                const bool done = i < m_fw->nextTabOrderPlace();
                p.setPen(QPen(Qt::black, 1));
                p.setBrush(done ? QColor(0x2a, 0x82, 0xda) : QColor(0xf0, 0xd0, 0x40));
                const QRect r(c, QSize(18, 18));
                p.drawEllipse(r);
                p.setPen(done ? Qt::white : Qt::black);
                p.drawText(r, Qt::AlignCenter, QString::number(i + 1));
            }
        }
        if (m_link) {
            p.setPen(QPen(QColor(0xdd, 0x22, 0x22), 2));
            p.setBrush(Qt::NoBrush);
            p.drawRect(m_fw->formRect(m_link).adjusted(0, 0, -1, -1));
            if (m_linkTo)
                p.drawRect(m_fw->formRect(m_linkTo).adjusted(0, 0, -1, -1));
            drawArrow(p, m_fw->formRect(m_link).center(), m_linkTo ? m_fw->formRect(m_linkTo).center() : m_linkNow);
        }
    }

private:
    FormWindow *m_fw;
    QPointer<QWidget> m_link, m_linkTo;
    QPoint m_linkNow;
    QPoint m_press;
    bool m_moved = false;
    bool m_moving = false;
    bool m_resizing = false;
    int m_handle = None;
    QWidget *m_target = nullptr;
    QRect m_startRect;
    QList<QWidget *> m_moveWidgets;
    QList<QRect> m_moveStart;
    bool m_band = false;
    QPoint m_bandStart, m_bandNow;
    QWidget *m_bandContainer = nullptr;
    QWidget *m_dropTarget = nullptr;
    DropSlot m_slot;
    QRect m_lastIndicator;
    bool m_dragOut = false;
    QImage m_tile;
    QSize m_tileSize, m_tileMain;
    qreal m_tileRatio = 0;
};

// ------------------------------------------------------------------------------------------------- form window

FormWindow::FormWindow(QWidget *parent) : QDesignerFormWindowInterface(parent), m_stack(new QUndoStack(this)) {
    m_overlay = new FormOverlay(this);
    connect(m_stack, &QUndoStack::cleanChanged, this, [this] { updateModified(); });
    connect(m_stack, &QUndoStack::indexChanged, this, [this] { emit changed(); });
    setFocusProxy(m_overlay);
}

FormWindow::~FormWindow() = default;

QSize FormWindow::sizeHint() const { return m_main ? m_main->size() : QSize(400, 300); }

void FormWindow::updateModified() {
    emit windowModifiedChanged();
    emit changed();
}

void FormWindow::setEditMode(EditMode mode) {
    if (m_mode == mode)
        return;
    m_mode = mode;
    m_tabNext = 0;
    m_overlay->setCursor(mode == EditMode::Widgets ? Qt::ArrowCursor : Qt::CrossCursor);
    m_overlay->update();
    emit editModeChanged(mode);
}

void FormWindow::raiseOverlay() { m_overlay->raise(); }

namespace {

// The line edit of in-place editing: Escape gives it up, focus out and Enter commit.
class InPlaceEdit : public QLineEdit {
public:
    using QLineEdit::QLineEdit;
    bool cancelled = false;

protected:
    void keyPressEvent(QKeyEvent *e) override {
        if (e->key() == Qt::Key_Escape) {
            cancelled = true;
            deleteLater();
            hide();
            return;
        }
        QLineEdit::keyPressEvent(e);
    }
};

QString textPropertyOf(const QWidget *w) {
    if (!w)
        return QString();
    if (qobject_cast<const QGroupBox *>(w))
        return QStringLiteral("title");
    const int i = w->metaObject()->indexOfProperty("text");
    if (i >= 0 && w->metaObject()->property(i).metaType().id() == QMetaType::QString &&
        w->metaObject()->property(i).isWritable())
        return QStringLiteral("text");
    return QString();
}

} // namespace

QLineEdit *FormWindow::textEditor() const { return findChild<InPlaceEdit *>(QStringLiteral("ntdesigner_inplace")); }

bool FormWindow::editText(QWidget *widget) {
    if (!widget || widget == m_main || !formWidgets().contains(widget))
        return false;
    const QString property = textPropertyOf(widget);
    if (property.isEmpty())
        return false;
    delete textEditor();
    auto *edit = new InPlaceEdit(widget->property(property.toUtf8().constData()).toString(), this);
    edit->setObjectName(QStringLiteral("ntdesigner_inplace"));
    QRect r(widget->mapTo(this, QPoint(0, 0)), widget->size());
    r.setHeight(qMax(r.height(), edit->sizeHint().height()));
    r.setWidth(qMax(r.width(), 60));
    edit->setGeometry(r);
    edit->show();
    edit->raise();
    edit->setFocus();
    edit->selectAll();
    const QString name = widget->objectName();
    connect(edit, &QLineEdit::editingFinished, this, [this, edit, name, property] {
        if (edit->cancelled)
            return;
        edit->cancelled = true;
        // The widgets are made again by some edits: the name finds the one.
        if (QWidget *w = widgetNamed(name))
            setPropertyValue({w}, property, edit->text());
        edit->deleteLater();
        edit->hide();
    });
    return true;
}

// The part of a menu bar after its last menu: where "Type Here" is drawn.
QRect FormWindow::typeHereRect(QMenuBar *bar) const {
    int x = 0;
    for (QAction *a : bar->actions())
        x = qMax(x, bar->actionGeometry(a).right() + 1);
    return QRect(x, 0, qMax(60, bar->width() - x), bar->height());
}

// Edits the title of the menu at \a pos in \a bar, or adds a menu when \a pos is after the last one.
bool FormWindow::editMenuTitle(QMenuBar *bar, const QPoint &pos) {
    if (!bar || !formWidgets().contains(bar))
        return false;
    QWidget *mainWindow = bar->parentWidget();
    QString menuName;
    QString title;
    if (QAction *a = bar->actionAt(pos)) {
        QMenu *menu = QMenu::menuInAction(a);
        if (!menu)
            return false;
        menuName = menu->objectName();
        title = menu->title();
    } else if (!typeHereRect(bar).contains(pos)) {
        return false;
    }
    delete textEditor();
    auto *edit = new InPlaceEdit(title, this);
    edit->setObjectName(QStringLiteral("ntdesigner_inplace"));
    QRect r = typeHereRect(bar);
    if (!menuName.isEmpty())
        r = bar->actionGeometry(bar->actionAt(pos));
    r.setWidth(qMax(r.width(), 80));
    edit->setGeometry(QRect(bar->mapTo(this, r.topLeft()), r.size()));
    edit->show();
    edit->raise();
    edit->setFocus();
    edit->selectAll();
    const QString mwName = mainWindow ? mainWindow->objectName() : QString();
    connect(edit, &QLineEdit::editingFinished, this, [this, edit, menuName, mwName] {
        if (edit->cancelled)
            return;
        edit->cancelled = true;
        const QString text = edit->text();
        if (!text.trimmed().isEmpty()) {
            if (menuName.isEmpty()) {
                if (QWidget *mw = widgetNamed(mwName))
                    addMenu(mw, text);
            } else if (QWidget *m = widgetNamed(menuName)) {
                setPropertyValue({m}, QStringLiteral("title"), text);
            }
        }
        edit->deleteLater();
        edit->hide();
    });
    return true;
}

bool FormWindow::isDirty() const { return !m_stack->isClean(); }

void FormWindow::setDirty(bool dirty) {
    if (dirty)
        m_stack->resetClean();
    else
        m_stack->setClean();
}

void FormWindow::setFileName(const QString &fileName) {
    if (m_fileName == fileName)
        return;
    m_fileName = fileName;
    emit fileNameChanged(fileName);
}

QString FormWindow::contents() const { return m_ui ? QString::fromUtf8(writeUi(*m_ui)) : QString(); }

bool FormWindow::setContents(const QString &contents) {
    QBuffer buffer;
    buffer.setData(contents.toUtf8());
    buffer.open(QIODevice::ReadOnly);
    return setContents(&buffer, nullptr);
}

QHash<QString, QString> FormWindow::promotedClasses() const {
    QHash<QString, QString> promoted;
    if (!m_ui)
        return promoted;
    if (const DomNode *custom = m_ui->child(QStringLiteral("customwidgets")))
        for (const DomNode *c : custom->childrenNamed(QStringLiteral("customwidget"))) {
            const DomNode *cls = c->child(QStringLiteral("class"));
            const DomNode *ext = c->child(QStringLiteral("extends"));
            if (cls && ext && !ext->text.trimmed().isEmpty())
                promoted.insert(cls->text.trimmed(), ext->text.trimmed());
        }
    return promoted;
}

bool FormWindow::setContents(QIODevice *device, QString *errorMessage) {
    QString error;
    DomPtr ui = readUi(device, &error);
    UiBuilder builder;
    builder.designMode = true;
    QWidget *main = nullptr;
    if (ui) {
        main = builder.build(*ui, this);
        if (!main)
            error = builder.errorText;
    }
    if (!main) {
        if (errorMessage)
            *errorMessage = error;
        return false;
    }
    clearSelection(false);
    m_stack->clear();
    m_nodeOf.clear();
    m_widgetOf.clear();
    delete m_main;
    m_ui = ui;
    m_main = main;
    main->setWindowFlags(Qt::Widget);
    main->move(0, 0);
    registerWidgets(builder.nodeWidgets);
    main->show();
    m_overlay->raise();
    fitToMain();
    m_stack->setClean();
    emit mainContainerChanged(m_main);
    emit structureChanged();
    emit changed();
    return true;
}

void FormWindow::registerWidgets(const QHash<const DomNode *, QWidget *> &made) {
    for (auto it = made.cbegin(); it != made.cend(); ++it) {
        m_widgetOf.insert(it.key(), it.value());
        m_nodeOf.insert(it.value(), const_cast<DomNode *>(it.key()));
    }
}

void FormWindow::fitToMain() {
    if (!m_main)
        return;
    setMinimumSize(m_main->size());
    resize(m_main->size().expandedTo(size()));
    updateGeometry();
    m_overlay->setGeometry(rect());
    update();
}

void FormWindow::resizeEvent(QResizeEvent *) { m_overlay->setGeometry(rect()); }

bool FormWindow::save(QString *errorMessage) { return saveAs(m_fileName, errorMessage); }

bool FormWindow::saveAs(const QString &fileName, QString *errorMessage) {
    if (!m_ui || fileName.isEmpty()) {
        if (errorMessage)
            *errorMessage = tr("There is no file name.");
        return false;
    }
    QSaveFile file(fileName);
    if (!file.open(QIODevice::WriteOnly) || !writeUi(*m_ui, &file) || !file.commit()) {
        if (errorMessage)
            *errorMessage = file.errorString();
        return false;
    }
    setFileName(fileName);
    m_stack->setClean();
    return true;
}

QWidget *FormWindow::widgetNamed(const QString &name) const {
    for (auto it = m_nodeOf.cbegin(); it != m_nodeOf.cend(); ++it)
        if (it.key()->objectName() == name)
            return const_cast<QWidget *>(it.key());
    return nullptr;
}

QWidget *FormWindow::formParent(const QWidget *widget) const {
    for (QWidget *p = widget ? widget->parentWidget() : nullptr; p; p = p->parentWidget())
        if (m_nodeOf.contains(p))
            return p;
    return nullptr;
}

QList<QWidget *> FormWindow::formWidgets() const {
    QList<QWidget *> result;
    if (!m_ui)
        return result;
    QList<const DomNode *> nodes;
    collectWidgetNodes(*m_ui, nodes);
    for (const DomNode *n : nodes)
        if (QWidget *w = m_widgetOf.value(n))
            result << w;
    return result;
}

QSet<QString> FormWindow::usedNames() const {
    QSet<QString> names;
    if (m_ui) {
        collectNames(*m_ui, names);
        if (const DomNode *cls = m_ui->child(QStringLiteral("class")))
            names.insert(cls->text.trimmed());
    }
    return names;
}

bool FormWindow::isLaidOut(const QWidget *widget) const {
    const QWidget *p = widget ? widget->parentWidget() : nullptr;
    if (!p || !p->layout())
        return false;
    std::function<bool(QLayout *)> contains = [&](QLayout *l) {
        for (int i = 0; i < l->count(); ++i) {
            QLayoutItem *item = l->itemAt(i);
            if (item->widget() == widget)
                return true;
            if (item->layout() && contains(item->layout()))
                return true;
        }
        return false;
    };
    return contains(p->layout());
}

bool FormWindow::acceptsChildren(const QWidget *widget) const { return isContainerWidget(widget) && !widget->layout(); }

static QSet<QString> &pluginContainers() {
    static QSet<QString> classes;
    return classes;
}

void FormWindow::setPluginContainerClasses(const QSet<QString> &classes) { pluginContainers() = classes; }

static QExtensionManager *&extensions() {
    static QExtensionManager *manager = nullptr;
    return manager;
}

void FormWindow::setExtensionManager(QExtensionManager *manager) {
    extensions() = manager;
    if (!manager) {
        QtUiPrivate::UiBuilder::setChildAdder(nullptr);
        return;
    }
    // The pages of a widget of a plugin are added through its container extension, when the form is built.
    QtUiPrivate::UiBuilder::setChildAdder([](QWidget *parent, QWidget *child) {
        auto *container = qt_extension<QDesignerContainerExtension>(extensions(), parent);
        if (!container)
            return false;
        container->addWidget(child);
        return true;
    });
}

QExtensionManager *FormWindow::extensionManager() { return extensions(); }

bool FormWindow::isContainerWidget(const QWidget *widget) const {
    const DomNode *n = nodeOf(widget);
    if (!n)
        return false;
    QString cls = classNameOf(*n);
    const auto promoted = promotedClasses();
    while (promoted.contains(cls))
        cls = promoted.value(cls);
    static const QSet<QString> containers{QStringLiteral("QWidget"), QStringLiteral("QFrame"),
                                          QStringLiteral("QGroupBox"), QStringLiteral("QDialog"),
                                          QStringLiteral("QWizardPage")};
    return containers.contains(cls) || pluginContainers().contains(cls);
}

QWidget *FormWindow::widgetAt(const QPoint &pos) const {
    if (!m_main || !m_main->geometry().contains(pos))
        return nullptr;
    QWidget *w = m_main->childAt(pos - m_main->pos());
    if (!w)
        w = m_main;
    while (w && !m_nodeOf.contains(w))
        w = w->parentWidget();
    return w;
}

QRect FormWindow::formRect(const QWidget *widget) const {
    return QRect(widget->mapTo(const_cast<FormWindow *>(this), QPoint(0, 0)), widget->size());
}

// -------------------------------------------------------------------------------------------------- selection

void FormWindow::setSelection(const QList<QWidget *> &widgets) {
    QList<QWidget *> next;
    for (QWidget *w : widgets)
        if (w && m_nodeOf.contains(w) && !next.contains(w))
            next << w;
    if (next == m_selection)
        return;
    m_selection = next;
    m_overlay->update();
    emit selectionChanged();
}

void FormWindow::selectWidget(QWidget *widget, bool select) {
    QList<QWidget *> s = m_selection;
    s.removeAll(widget);
    if (select)
        s.append(widget);
    setSelection(s);
}

void FormWindow::clearSelection(bool update) {
    setSelection({});
    if (update)
        m_overlay->update();
}

void FormWindow::selectAll() {
    QWidget *container = currentWidget() ? formParent(currentWidget()) : m_main;
    if (!container)
        container = m_main;
    QList<QWidget *> all;
    for (QWidget *w : formWidgets())
        if (w != m_main && formParent(w) == container)
            all << w;
    setSelection(all);
}

QList<QWidget *> FormWindow::topLevelSelection() const {
    QList<QWidget *> result;
    for (QWidget *w : m_selection) {
        bool inner = false;
        for (QWidget *p = formParent(w); p && !inner; p = formParent(p))
            inner = m_selection.contains(p);
        if (!inner)
            result << w;
    }
    return result;
}

// ----------------------------------------------------------------------------------------------------- tree

QWidget *FormWindow::attach(DomNode *parentNode, int index, const DomPtr &subtree) {
    QWidget *parentWidget = widgetOf(parentNode);
    if (!parentWidget)
        return nullptr;
    index = std::clamp(index, 0, int(parentNode->children.size()));
    parentNode->children.insert(index, subtree);
    UiBuilder builder;
    builder.designMode = true;
    QWidget *w = builder.buildWidget(*subtree, parentWidget, promotedClasses());
    if (!w) {
        parentNode->children.removeAt(index);
        return nullptr;
    }
    registerWidgets(builder.nodeWidgets);
    // Keep the stacking order of the file.
    for (int i = index + 1; i < parentNode->children.size(); ++i)
        if (QWidget *next = widgetOf(parentNode->children.at(i).get())) {
            w->stackUnder(next);
            break;
        }
    w->show();
    m_overlay->raise();
    noteStructureChanged();
    return w;
}

void FormWindow::forgetSubtree(const DomNode &node) {
    if (node.tag == QLatin1String("widget"))
        if (QWidget *w = m_widgetOf.value(&node)) {
            emit objectRemoved(w);
            m_selection.removeAll(w);
            m_nodeOf.remove(w);
            m_widgetOf.remove(&node);
        }
    for (const auto &c : node.children)
        forgetSubtree(*c);
}

void FormWindow::detach(DomNode *node) {
    QWidget *w = widgetOf(node);
    DomNode *parent = findParent(*m_ui, node);
    const QList<QWidget *> before = m_selection;
    forgetSubtree(*node);
    delete w;
    if (parent)
        for (int i = 0; i < parent->children.size(); ++i)
            if (parent->children.at(i).get() == node) {
                parent->children.removeAt(i);
                break;
            }
    if (before != m_selection)
        emit selectionChanged();
    m_overlay->update();
    noteStructureChanged();
}

void FormWindow::noteStructureChanged() {
    emit structureChanged();
    emit changed();
}

void FormWindow::notePropertyChanged(QObject *object, const QString &name) {
    emit propertyChanged(object, name);
    emit changed();
}

// ------------------------------------------------------------------------------------------------- editing

QWidget *FormWindow::insertWidget(const QString &className, QWidget *parent, const QPoint &pos) {
    if (!parent || !acceptsChildren(parent) || isSpacerClass(className))
        return nullptr;
    if (isLayoutClass(className))
        return insertLayoutWidget(className, parent, pos);
    const QString text = defaultText(className);
    QSize size = initialSize(className, text);
    const QSize g = m_snap ? m_grid : QSize(1, 1);
    const QPoint at(snapValue(pos.x(), g.width()), snapValue(pos.y(), g.height()));
    const QString name = uniqueName(className, usedNames());
    auto node = std::make_shared<DomNode>();
    node->tag = QStringLiteral("widget");
    node->setAttribute(QStringLiteral("class"), className);
    node->setAttribute(QStringLiteral("name"), name);
    if (!text.isEmpty()) {
        auto p = std::make_shared<DomNode>();
        p->tag = QStringLiteral("property");
        p->setAttribute(QStringLiteral("name"),
                        className == QLatin1String("QGroupBox") ? QStringLiteral("title") : QStringLiteral("text"));
        p->append(QStringLiteral("string"), text);
        node->children.append(p);
    }
    applyPluginDefaults(*node, className, &size);
    node->children.prepend(rectElement(QStringLiteral("geometry"), QRect(at, size)));
    DomNode *parentNode = nodeOf(parent);
    m_stack->push(new AddRemoveCommand(this, true, parentNode, int(parentNode->children.size()), node,
                                       tr("Insert %1").arg(name)));
    QWidget *w = widgetOf(node.get());
    if (w)
        setSelection({w});
    return w;
}

void FormWindow::deleteSelection() {
    QList<QWidget *> targets;
    for (QWidget *w : topLevelSelection())
        if (w != m_main)
            targets << w;
    if (targets.isEmpty())
        return;
    // Widgets in a layout leave their layout item; that is a change of the whole tree.
    for (QWidget *w : targets)
        if (isLaidOut(w)) {
            deleteInModel(targets);
            return;
        }
    if (targets.size() > 1)
        m_stack->beginMacro(tr("Delete %1 widgets").arg(targets.size()));
    for (QWidget *w : targets) {
        DomNode *n = nodeOf(w);
        m_stack->push(
            new AddRemoveCommand(this, false, nullptr, 0, sharedNode(n), tr("Delete %1").arg(w->objectName())));
    }
    if (targets.size() > 1)
        m_stack->endMacro();
}

DomPtr FormWindow::sharedNode(const DomNode *node) const { return sharedIn(m_ui, node); }

void FormWindow::raiseSelection() {
    const auto targets = topLevelSelection();
    if (targets.isEmpty())
        return;
    m_stack->beginMacro(tr("Bring to Front"));
    for (QWidget *w : targets)
        if (w != m_main) {
            auto *c = new ReorderCommand(this, w->objectName(), true);
            if (c->isNoop())
                delete c;
            else
                m_stack->push(c);
        }
    m_stack->endMacro();
}

void FormWindow::lowerSelection() {
    const auto targets = topLevelSelection();
    if (targets.isEmpty())
        return;
    m_stack->beginMacro(tr("Send to Back"));
    for (QWidget *w : targets)
        if (w != m_main) {
            auto *c = new ReorderCommand(this, w->objectName(), false);
            if (c->isNoop())
                delete c;
            else
                m_stack->push(c);
        }
    m_stack->endMacro();
}

void FormWindow::setGeometries(const QList<QWidget *> &widgets, const QList<QRect> &geometries, bool merge) {
    QList<QWidget *> ws;
    QList<QRect> rs;
    for (int i = 0; i < widgets.size(); ++i)
        if (!isLaidOut(widgets.at(i)) && widgets.at(i)->geometry() != geometries.at(i) &&
            !(isMainContainer(widgets.at(i)) && widgets.at(i)->size() == geometries.at(i).size())) {
            ws << widgets.at(i);
            rs << geometries.at(i);
        }
    if (ws.isEmpty())
        return;
    m_stack->push(new GeometryCommand(this, ws, rs, merge));
}

void FormWindow::moveSelection(const QPoint &delta, bool merge) {
    QList<QWidget *> ws;
    QList<QRect> rs;
    for (QWidget *w : topLevelSelection())
        if (w != m_main && !isLaidOut(w)) {
            ws << w;
            rs << w->geometry().translated(delta);
        }
    setGeometries(ws, rs, merge);
}

void FormWindow::resizeSelection(const QSize &delta, bool merge) {
    QList<QWidget *> ws;
    QList<QRect> rs;
    for (QWidget *w : topLevelSelection())
        if (!isLaidOut(w)) {
            QRect r = w->geometry();
            r.setSize((r.size() + delta).expandedTo(QSize(1, 1)));
            ws << w;
            rs << r;
        }
    setGeometries(ws, rs, merge);
}

void FormWindow::applyGeometry(QWidget *widget, const QRect &rect) {
    DomNode *n = nodeOf(widget);
    if (!n)
        return;
    QRect saved = rect;
    if (widget == m_main) {
        saved = QRect(geometryOf(*n).topLeft(), rect.size());
        m_main->resize(rect.size());
        fitToMain();
    } else {
        widget->setGeometry(rect);
    }
    const int i = propertyIndex(*n, QStringLiteral("geometry"));
    if (i >= 0)
        n->children[i] = rectElement(QStringLiteral("geometry"), saved);
    else
        n->children.insert(propertyInsertPosition(*n), rectElement(QStringLiteral("geometry"), saved));
    m_overlay->update();
    notePropertyChanged(widget, QStringLiteral("geometry"));
}

bool FormWindow::isPropertyChanged(const QObject *object, const QString &name) const {
    const auto *w = qobject_cast<const QWidget *>(object);
    const DomNode *n = w ? nodeOf(w) : nullptr;
    return n && propertyIndex(*n, name) >= 0;
}

void FormWindow::applyProperty(QWidget *widget, const QString &name, const QVariant &value, const DomPtr &element) {
    DomNode *n = nodeOf(widget);
    if (!n)
        return;
    if (value.isValid())
        widget->setProperty(name.toUtf8().constData(), value);
    else if (widget->metaObject()->indexOfProperty(name.toUtf8().constData()) < 0)
        widget->setProperty(name.toUtf8().constData(), QVariant()); // a dynamic property goes away
    const int i = propertyIndex(*n, name);
    if (i >= 0)
        n->children.removeAt(i);
    if (element)
        n->children.insert(i >= 0 ? i : propertyInsertPosition(*n), element);
    m_overlay->update();
    notePropertyChanged(widget, name);
}

void FormWindow::renameWidget(QWidget *widget, const QString &name) {
    DomNode *n = nodeOf(widget);
    if (!n)
        return;
    const QString old = widget->objectName();
    widget->setObjectName(name);
    n->setAttribute(QStringLiteral("name"), name);
    // What the form says about the widget by name follows it.
    std::function<void(DomNode &)> walk = [&](DomNode &d) {
        if ((d.tag == QLatin1String("tabstop") || d.tag == QLatin1String("sender") ||
             d.tag == QLatin1String("receiver") || d.tag == QLatin1String("buddy")) &&
            d.text.trimmed() == old)
            d.text = name;
        if (d.tag == QLatin1String("property") && d.attribute(QStringLiteral("name")) == QLatin1String("buddy"))
            for (const auto &c : d.children)
                if (c->text.trimmed() == old)
                    c->text = name;
        for (const auto &c : d.children)
            walk(*c);
    };
    walk(*m_ui);
    notePropertyChanged(widget, QStringLiteral("objectName"));
    emit structureChanged();
}

void FormWindow::setPropertyValue(const QList<QWidget *> &widgets, const QString &name, const QVariant &value) {
    if (widgets.isEmpty())
        return;
    if (name == QLatin1String("objectName")) {
        const QString to = value.toString();
        QWidget *w = widgets.first();
        if (to.isEmpty() || to == w->objectName() || usedNames().contains(to))
            return;
        m_stack->push(new RenameCommand(this, w->objectName(), to));
        return;
    }
    if (name == QLatin1String("geometry")) {
        QList<QRect> rs;
        for (int i = 0; i < widgets.size(); ++i)
            rs << value.toRect();
        setGeometries(widgets, rs, true);
        return;
    }
    if (widgets.first()->metaObject()->indexOfProperty(name.toUtf8().constData()) < 0) {
        for (QWidget *w : widgets)
            if (dynamicPropertyNames(w).contains(name))
                addDynamicProperty(w, name, value);
        return;
    }
    QList<PropertyCommand::Entry> entries;
    for (QWidget *w : widgets) {
        const int index = w->metaObject()->indexOfProperty(name.toUtf8().constData());
        if (index < 0)
            continue;
        const QMetaProperty meta = w->metaObject()->property(index);
        PropertyCommand::Entry e;
        e.widget = w->objectName();
        e.oldValue = meta.read(w);
        if (const DomNode *n = nodeOf(w)) {
            const int pi = propertyIndex(*n, name);
            if (pi >= 0)
                e.oldElement = n->children.at(pi);
        }
        e.newValue = propertyValueFor(meta, value);
        const QVariant def = defaultValue(classNameOf(*nodeOf(w)), name);
        if (def.isValid() && valuesEqual(meta, value, def))
            e.newElement = nullptr; // the default is not written
        else
            e.newElement = propertyElement(meta, value, e.oldElement.get());
        if (!e.newElement && !(def.isValid() && valuesEqual(meta, value, def)))
            continue; // a type that the form cannot store
        if (valuesEqual(meta, e.oldValue, value) && ((e.oldElement == nullptr) == (e.newElement == nullptr)))
            continue;
        entries << e;
    }
    if (entries.isEmpty())
        return;
    const QString text = tr("Change %1").arg(name);
    if (entries.size() > 1)
        m_stack->beginMacro(text);
    // One command per widget would not merge; one command holds them all.
    m_stack->push(new PropertyCommand(this, name, entries, text));
    if (entries.size() > 1)
        m_stack->endMacro();
}

QStringList FormWindow::dynamicPropertyNames(const QObject *object) const {
    QStringList names;
    const auto *w = qobject_cast<const QWidget *>(object);
    const DomNode *n = w ? nodeOf(w) : nullptr;
    if (n)
        for (const DomNode *p : n->childrenNamed(QStringLiteral("property")))
            if (p->attribute(QStringLiteral("stdset")) == QLatin1String("0"))
                names << p->attribute(QStringLiteral("name"));
    return names;
}

namespace {

DomPtr dynamicElement(const QString &name, const QVariant &value) {
    auto p = std::make_shared<DomNode>();
    p->tag = QStringLiteral("property");
    p->setAttribute(QStringLiteral("name"), name);
    p->setAttribute(QStringLiteral("stdset"), QStringLiteral("0"));
    auto v = std::make_shared<DomNode>();
    switch (value.metaType().id()) {
    case QMetaType::Bool:
        v->tag = QStringLiteral("bool");
        v->text = value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
        break;
    case QMetaType::Int:
        v->tag = QStringLiteral("number");
        v->text = QString::number(value.toInt());
        break;
    case QMetaType::Double:
        v->tag = QStringLiteral("double");
        v->text = QString::number(value.toDouble(), 'g', 15);
        break;
    case QMetaType::QColor: {
        const QColor c = value.value<QColor>();
        v->tag = QStringLiteral("color");
        for (const auto &part :
             {std::pair<const char *, int>{"red", c.red()}, {"green", c.green()}, {"blue", c.blue()}})
            v->append(QString::fromLatin1(part.first), QString::number(part.second));
        break;
    }
    default:
        v->tag = QStringLiteral("string");
        v->text = value.toString();
        break;
    }
    p->children.append(v);
    return p;
}

} // namespace

bool FormWindow::addDynamicProperty(QWidget *widget, const QString &name, const QVariant &value) {
    DomNode *n = widget ? nodeOf(widget) : nullptr;
    if (!n || name.isEmpty() || !value.isValid() ||
        widget->metaObject()->indexOfProperty(name.toUtf8().constData()) >= 0)
        return false;
    PropertyCommand::Entry e;
    e.widget = widget->objectName();
    const int pi = propertyIndex(*n, name);
    if (pi >= 0) {
        if (n->children.at(pi)->attribute(QStringLiteral("stdset")) != QLatin1String("0"))
            return false;
        e.oldElement = n->children.at(pi);
        e.oldValue = widget->property(name.toUtf8().constData());
    }
    e.newValue = value;
    e.newElement = dynamicElement(name, value);
    m_stack->push(new PropertyCommand(this, name, {e}, tr("Change %1").arg(name), pi < 0 ? false : true));
    return true;
}

void FormWindow::removeDynamicProperty(QWidget *widget, const QString &name) {
    DomNode *n = widget ? nodeOf(widget) : nullptr;
    const int pi = n ? propertyIndex(*n, name) : -1;
    if (pi < 0 || n->children.at(pi)->attribute(QStringLiteral("stdset")) != QLatin1String("0"))
        return;
    PropertyCommand::Entry e;
    e.widget = widget->objectName();
    e.oldElement = n->children.at(pi);
    e.oldValue = widget->property(name.toUtf8().constData());
    m_stack->push(new PropertyCommand(this, name, {e}, tr("Remove %1").arg(name), false));
}

bool FormWindow::isTranslatable(const QObject *object, const QString &name) const {
    const auto *w = qobject_cast<const QWidget *>(object);
    const DomNode *n = w ? nodeOf(w) : nullptr;
    const int pi = n ? propertyIndex(*n, name) : -1;
    const DomNode *str = pi >= 0 ? n->children.at(pi)->child(QStringLiteral("string")) : nullptr;
    return !str || str->attribute(QStringLiteral("notr")) != QLatin1String("true");
}

QString FormWindow::translationComment(const QObject *object, const QString &name) const {
    const auto *w = qobject_cast<const QWidget *>(object);
    const DomNode *n = w ? nodeOf(w) : nullptr;
    const int pi = n ? propertyIndex(*n, name) : -1;
    const DomNode *str = pi >= 0 ? n->children.at(pi)->child(QStringLiteral("string")) : nullptr;
    return str ? str->attribute(QStringLiteral("comment")) : QString();
}

QString FormWindow::translationAttribute(const QObject *object, const QString &name, const QString &attribute) const {
    const auto *w = qobject_cast<const QWidget *>(object);
    const DomNode *n = w ? nodeOf(w) : nullptr;
    const int pi = n ? propertyIndex(*n, name) : -1;
    const DomNode *str = pi >= 0 ? n->children.at(pi)->child(QStringLiteral("string")) : nullptr;
    return str ? str->attribute(attribute) : QString();
}

void FormWindow::setTranslationAttribute(QWidget *widget, const QString &name, const QString &attribute,
                                         const QString &value) {
    DomNode *n = widget ? nodeOf(widget) : nullptr;
    const int pi = n ? propertyIndex(*n, name) : -1;
    if (pi < 0 || !n->children.at(pi)->child(QStringLiteral("string")) ||
        translationAttribute(widget, name, attribute) == value)
        return;
    PropertyCommand::Entry e;
    e.widget = widget->objectName();
    e.oldElement = n->children.at(pi);
    e.newElement = cloneNode(*e.oldElement);
    DomNode *str = e.newElement->child(QStringLiteral("string"));
    str->attributes.removeIf([&](const auto &a) { return a.first == attribute; });
    if (!value.isEmpty())
        str->setAttribute(attribute, value);
    m_stack->push(new PropertyCommand(this, name, {e}, tr("Change Translation of %1").arg(name), false));
}

void FormWindow::setTranslation(QWidget *widget, const QString &name, bool translatable, const QString &comment) {
    DomNode *n = widget ? nodeOf(widget) : nullptr;
    const int pi = n ? propertyIndex(*n, name) : -1;
    if (pi < 0 || !n->children.at(pi)->child(QStringLiteral("string")))
        return;
    if (isTranslatable(widget, name) == translatable && translationComment(widget, name) == comment)
        return;
    PropertyCommand::Entry e;
    e.widget = widget->objectName();
    e.oldElement = n->children.at(pi);
    e.newElement = cloneNode(*e.oldElement);
    DomNode *str = e.newElement->child(QStringLiteral("string"));
    auto set = [&](const QString &attribute, const QString &value) {
        auto &attrs = str->attributes;
        attrs.removeIf([&](const auto &a) { return a.first == attribute; });
        if (!value.isEmpty())
            str->setAttribute(attribute, value);
    };
    set(QStringLiteral("notr"), translatable ? QString() : QStringLiteral("true"));
    set(QStringLiteral("comment"), comment);
    m_stack->push(new PropertyCommand(this, name, {e}, tr("Change Translation of %1").arg(name), false));
}

void FormWindow::resetProperty(const QList<QWidget *> &widgets, const QString &name) {
    QList<PropertyCommand::Entry> entries;
    for (QWidget *w : widgets) {
        const DomNode *n = nodeOf(w);
        if (!n)
            continue;
        const int pi = propertyIndex(*n, name);
        if (pi < 0)
            continue;
        const int index = w->metaObject()->indexOfProperty(name.toUtf8().constData());
        if (index < 0)
            continue;
        PropertyCommand::Entry e;
        e.widget = w->objectName();
        e.oldElement = n->children.at(pi);
        e.oldValue = w->metaObject()->property(index).read(w);
        e.newValue = defaultValue(classNameOf(*n), name);
        entries << e;
    }
    if (entries.isEmpty())
        return;
    m_stack->push(new PropertyCommand(this, name, entries, tr("Reset %1").arg(name)));
}

void FormWindow::setGrid(const QSize &grid) {
    m_grid = grid.expandedTo(QSize(1, 1));
    m_overlay->update();
}

void FormWindow::setSnapToGrid(bool snap) { m_snap = snap; }

void FormWindow::setGridVisible(bool visible) {
    m_gridVisible = visible;
    m_overlay->update();
}

// ---------------------------------------------------------------------------------------- clipboard and preview

void FormWindow::copy() {
    const auto targets = topLevelSelection();
    if (targets.isEmpty())
        return;
    DomNode ui;
    ui.tag = QStringLiteral("ui");
    ui.setAttribute(QStringLiteral("version"), QStringLiteral("4.0"));
    ui.setAttribute(QStringLiteral("language"), QStringLiteral("c++"));
    DomNode *top = ui.append(QStringLiteral("widget"));
    top->setAttribute(QStringLiteral("class"), QStringLiteral("QWidget"));
    top->setAttribute(QStringLiteral("name"), kFakeTopLevel);
    for (QWidget *w : targets)
        if (w != m_main)
            top->children.append(cloneNode(*nodeOf(w)));
    if (top->children.isEmpty())
        return;
    QGuiApplication::clipboard()->setText(QString::fromUtf8(writeUi(ui)));
}

void FormWindow::cut() {
    copy();
    deleteSelection();
}

void FormWindow::paste() {
    const QString text = QGuiApplication::clipboard()->text();
    if (!text.contains(kFakeTopLevel))
        return;
    QBuffer buffer;
    buffer.setData(text.toUtf8());
    buffer.open(QIODevice::ReadOnly);
    QString error;
    DomPtr ui = readUi(&buffer, &error);
    const DomNode *top = ui ? ui->child(QStringLiteral("widget")) : nullptr;
    if (!top)
        return;
    QWidget *target = currentWidget();
    while (target && !acceptsChildren(target))
        target = formParent(target);
    if (!target && acceptsChildren(m_main))
        target = m_main;
    if (!target)
        return;
    DomNode *parentNode = nodeOf(target);
    QSet<QString> used = usedNames();
    QList<QWidget *> pasted;
    const auto widgets = top->childrenNamed(QStringLiteral("widget"));
    if (widgets.size() > 1)
        m_stack->beginMacro(tr("Paste %1 widgets").arg(widgets.size()));
    for (const DomNode *source : widgets) {
        DomPtr copy = cloneNode(*source);
        // Names that the form has are made new, in the whole subtree.
        std::function<void(DomNode &)> rename = [&](DomNode &d) {
            if ((d.tag == QLatin1String("widget") || d.tag == QLatin1String("layout") ||
                 d.tag == QLatin1String("spacer")) &&
                d.hasAttribute(QStringLiteral("name"))) {
                QString name = d.attribute(QStringLiteral("name"));
                if (used.contains(name))
                    name = uniqueName(d.attribute(QStringLiteral("class"), d.tag == QLatin1String("spacer")
                                                                               ? QStringLiteral("spacer")
                                                                               : QStringLiteral("layout")),
                                      used);
                used.insert(name);
                d.setAttribute(QStringLiteral("name"), name);
            }
            for (const auto &c : d.children)
                rename(*c);
        };
        rename(*copy);
        const int gi = propertyIndex(*copy, QStringLiteral("geometry"));
        if (gi >= 0) {
            const QRect g = geometryOf(*copy).translated(m_grid.width(), m_grid.height());
            copy->children[gi] = rectElement(QStringLiteral("geometry"), g);
        }
        m_stack->push(new AddRemoveCommand(this, true, parentNode, int(parentNode->children.size()), copy,
                                           tr("Paste %1").arg(copy->attribute(QStringLiteral("name")))));
        if (QWidget *w = widgetOf(copy.get()))
            pasted << w;
    }
    if (widgets.size() > 1)
        m_stack->endMacro();
    setSelection(pasted);
}

QWidget *FormWindow::createPreview(QWidget *parent) const {
    QBuffer buffer;
    buffer.setData(contents().toUtf8());
    buffer.open(QIODevice::ReadOnly);
    QUiLoader loader;
    QWidget *w = loader.load(&buffer, nullptr);
    if (w && parent)
        w->setParent(parent, w->windowFlags() | Qt::Window);
    return w;
}

} // namespace QtDesignerPrivate

#include "moc_formwindow_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
