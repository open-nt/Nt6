// MIT License - see LICENSE
// The editing modes' model: connections, buddies and the tab order, as edits of the tree of the form.

#include "formdom_p.h"
#include "formwindow_p.h"
#include "qrcfile_p.h"
#include "signalsloteditor_p.h"

#include <QtCore/qdir.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qmetaobject.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qdialog.h>
#include <QtWidgets/qdialogbuttonbox.h>
#include <QtWidgets/qinputdialog.h>
#include <QtWidgets/qlineedit.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qlistwidget.h>
#include <QtWidgets/qpushbutton.h>

using namespace QtUiPrivate;

namespace QtDesignerPrivate {

namespace {

DomNode *findWidgetNode(DomNode &n, const QString &name) {
    if (n.tag == QLatin1String("widget") && n.attribute(QStringLiteral("name")) == name)
        return &n;
    for (const auto &c : n.children)
        if (DomNode *f = findWidgetNode(*c, name))
            return f;
    return nullptr;
}

DomNode *connectionsNode(DomNode &ui, bool create) {
    if (DomNode *n = ui.child(QStringLiteral("connections")))
        return n;
    if (!create)
        return nullptr;
    auto n = std::make_shared<DomNode>();
    n->tag = QStringLiteral("connections");
    qsizetype at = ui.children.size();
    for (qsizetype i = 0; i < ui.children.size(); ++i)
        if (ui.children.at(i)->tag == QLatin1String("designerdata")) {
            at = i;
            break;
        }
    ui.children.insert(at, n);
    return n.get();
}

QString childText(const DomNode &n, const char *tag) {
    const DomNode *c = n.child(QLatin1String(tag));
    return c ? c->text.trimmed() : QString();
}

DomPtr connectionNode(const Connection &c) {
    auto n = std::make_shared<DomNode>();
    n->tag = QStringLiteral("connection");
    n->append(QStringLiteral("sender"), c.sender);
    n->append(QStringLiteral("signal"), c.signal);
    n->append(QStringLiteral("receiver"), c.receiver);
    n->append(QStringLiteral("slot"), c.slot);
    return n;
}

QStringList methodsOf(const QObject *object, QMetaMethod::MethodType type, bool inherited) {
    QStringList list;
    if (!object)
        return list;
    const QMetaObject *mo = object->metaObject();
    const int first = inherited ? 0 : [&] {
        // The methods of the classes below QWidget: those of QObject and QWidget are not listed.
        const QMetaObject *m = mo;
        while (m && QByteArray(m->className()) != "QWidget" && QByteArray(m->className()) != "QObject")
            m = m->superClass();
        return m ? m->methodCount() : 0;
    }();
    for (int i = first; i < mo->methodCount(); ++i) {
        const QMetaMethod m = mo->method(i);
        if (m.methodType() != type || m.access() == QMetaMethod::Private)
            continue;
        const QString sig = QString::fromLatin1(m.methodSignature());
        if (!list.contains(sig))
            list << sig;
    }
    return list;
}

} // namespace

QList<Connection> FormWindow::connections() const {
    QList<Connection> list;
    if (!m_ui)
        return list;
    if (const DomNode *c = m_ui->child(QStringLiteral("connections")))
        for (const DomNode *n : c->childrenNamed(QStringLiteral("connection")))
            list.append(
                {childText(*n, "sender"), childText(*n, "signal"), childText(*n, "receiver"), childText(*n, "slot")});
    return list;
}

bool FormWindow::addConnection(const Connection &connection) {
    if (connection.sender.isEmpty() || connection.receiver.isEmpty() || connection.signal.isEmpty() ||
        connection.slot.isEmpty() || !widgetNamed(connection.sender) || !widgetNamed(connection.receiver) ||
        connections().contains(connection))
        return false;
    pushModelEdit(tr("Add Connection"), [&](DomNode &ui, QStringList &selection) {
        connectionsNode(ui, true)->children.append(connectionNode(connection));
        for (const QWidget *w : selectedWidgets())
            selection << w->objectName();
        return true;
    });
    return true;
}

void FormWindow::removeConnection(int index) {
    if (index < 0 || index >= connections().size())
        return;
    pushModelEdit(tr("Delete Connection"), [&](DomNode &ui, QStringList &selection) {
        DomNode *c = connectionsNode(ui, false);
        if (!c)
            return false;
        const QList<DomNode *> nodes = [&] {
            QList<DomNode *> out;
            for (const DomPtr &n : c->children)
                if (n->tag == QLatin1String("connection"))
                    out << n.get();
            return out;
        }();
        if (index >= nodes.size())
            return false;
        DomNode *victim = nodes.at(index);
        c->children.removeIf([&](const DomPtr &n) { return n.get() == victim; });
        for (const QWidget *w : selectedWidgets())
            selection << w->objectName();
        return true;
    });
}

namespace {

QStringList declaredOf(const DomNode *ui, const char *tag) {
    QStringList list;
    if (const DomNode *slotsNode = ui ? ui->child(QStringLiteral("slots")) : nullptr)
        for (const DomNode *n : slotsNode->childrenNamed(QLatin1String(tag)))
            list << n->text.trimmed();
    return list;
}

} // namespace

QStringList FormWindow::declaredSignals() const { return declaredOf(m_ui.get(), "signal"); }

QStringList FormWindow::declaredSlots() const { return declaredOf(m_ui.get(), "slot"); }

void FormWindow::setDeclared(const QStringList &signalList, const QStringList &slotList) {
    if (signalList == declaredSignals() && slotList == declaredSlots())
        return;
    pushModelEdit(tr("Change Signals and Slots of the Form"), [&](DomNode &ui, QStringList &selection) {
        ui.children.removeIf([](const DomPtr &c) { return c->tag == QLatin1String("slots"); });
        if (!signalList.isEmpty() || !slotList.isEmpty()) {
            auto node = std::make_shared<DomNode>();
            node->tag = QStringLiteral("slots");
            for (const QString &s : signalList)
                node->append(QStringLiteral("signal"), s);
            for (const QString &s : slotList)
                node->append(QStringLiteral("slot"), s);
            qsizetype at = ui.children.size();
            for (qsizetype i = 0; i < ui.children.size(); ++i) {
                const QString &tag = ui.children.at(i)->tag;
                if (tag == QLatin1String("buttongroups") || tag == QLatin1String("designerdata")) {
                    at = i;
                    break;
                }
            }
            ui.children.insert(at, node);
        }
        for (const QWidget *w : selectedWidgets())
            selection << w->objectName();
        return true;
    });
}

QStringList FormWindow::signalChoices(const QObject *object, bool inherited) const {
    QStringList list = signalsOf(object, inherited);
    if (object && object == m_main)
        list << declaredSignals();
    return list;
}

QStringList FormWindow::slotChoices(const QObject *object, bool inherited) const {
    QStringList list = slotsOf(object, inherited);
    if (object && object == m_main)
        list << declaredSlots();
    return list;
}

void FormWindow::editDeclared() {
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Signals and Slots of the Form"));
    auto *signalList = new QListWidget(&dialog);
    auto *slotList = new QListWidget(&dialog);
    signalList->addItems(declaredSignals());
    slotList->addItems(declaredSlots());
    auto column = [&](const QString &title, QListWidget *list) {
        auto *box = new QVBoxLayout;
        box->addWidget(new QLabel(title, &dialog));
        box->addWidget(list);
        auto *add = new QPushButton(tr("Add..."), &dialog);
        auto *del = new QPushButton(tr("Delete"), &dialog);
        auto *row = new QHBoxLayout;
        row->addWidget(add);
        row->addWidget(del);
        box->addLayout(row);
        QDialog *parentDialog = &dialog;
        connect(add, &QPushButton::clicked, parentDialog, [parentDialog, list] {
            bool ok = false;
            const QString sig =
                QInputDialog::getText(parentDialog, tr("Add"), tr("Signature, such as valueChanged(int):"),
                                      QLineEdit::Normal, QString(), &ok)
                    .simplified();
            if (ok && sig.contains(QLatin1Char('(')) && sig.endsWith(QLatin1Char(')')) &&
                list->findItems(sig, Qt::MatchExactly).isEmpty())
                list->addItem(sig);
        });
        connect(del, &QPushButton::clicked, parentDialog, [list] { delete list->takeItem(list->currentRow()); });
        return box;
    };
    auto *lists = new QHBoxLayout;
    lists->addLayout(column(tr("Signals"), signalList));
    lists->addLayout(column(tr("Slots"), slotList));
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    auto *box = new QVBoxLayout(&dialog);
    box->addLayout(lists);
    box->addWidget(buttons);
    if (dialog.exec() != QDialog::Accepted)
        return;
    auto texts = [](const QListWidget *l) {
        QStringList out;
        for (int i = 0; i < l->count(); ++i)
            out << l->item(i)->text();
        return out;
    };
    setDeclared(texts(signalList), texts(slotList));
}

QStringList FormWindow::resourceFiles() const {
    QStringList list;
    if (const DomNode *r = m_ui ? m_ui->child(QStringLiteral("resources")) : nullptr)
        for (const DomNode *n : r->childrenNamed(QStringLiteral("include")))
            list << n->attribute(QStringLiteral("location"));
    return list;
}

bool FormWindow::addResourceFile(const QString &location) {
    if (location.isEmpty() || resourceFiles().contains(location))
        return false;
    pushModelEdit(tr("Add Resource File"), [&](DomNode &ui, QStringList &selection) {
        DomNode *r = ui.child(QStringLiteral("resources"));
        if (!r) {
            auto created = std::make_shared<DomNode>();
            created->tag = QStringLiteral("resources");
            qsizetype at = ui.children.size();
            for (qsizetype i = 0; i < ui.children.size(); ++i) {
                const QString &tag = ui.children.at(i)->tag;
                if (tag == QLatin1String("connections") || tag == QLatin1String("designerdata") ||
                    tag == QLatin1String("slots")) {
                    at = i;
                    break;
                }
            }
            ui.children.insert(at, created);
            r = created.get();
        }
        DomNode *include = r->append(QStringLiteral("include"));
        include->setAttribute(QStringLiteral("location"), location);
        for (const QWidget *w : selectedWidgets())
            selection << w->objectName();
        return true;
    });
    return true;
}

void FormWindow::removeResourceFile(const QString &location) {
    if (!resourceFiles().contains(location))
        return;
    pushModelEdit(tr("Remove Resource File"), [&](DomNode &ui, QStringList &selection) {
        DomNode *r = ui.child(QStringLiteral("resources"));
        if (!r)
            return false;
        r->children.removeIf([&](const DomPtr &c) {
            return c->tag == QLatin1String("include") && c->attribute(QStringLiteral("location")) == location;
        });
        for (const QWidget *w : selectedWidgets())
            selection << w->objectName();
        return true;
    });
}

QString FormWindow::resourceFilePath(const QString &location) const {
    const QFileInfo info(location);
    if (info.isAbsolute() || m_fileName.isEmpty())
        return location;
    return QFileInfo(m_fileName).absoluteDir().filePath(location);
}

QString FormWindow::resolveResource(const QString &resourceName) const {
    for (const QString &location : resourceFiles()) {
        QrcFile qrc;
        const QString path = resourceFilePath(location);
        if (!QrcFile::load(path, &qrc))
            continue;
        for (const QrcEntry &e : std::as_const(qrc.entries))
            if (e.resourcePath() == resourceName)
                return QFileInfo(path).absoluteDir().filePath(e.file);
    }
    return {};
}

QStringList FormWindow::signalsOf(const QObject *object, bool inherited) {
    return methodsOf(object, QMetaMethod::Signal, inherited);
}

QStringList FormWindow::slotsOf(const QObject *object, bool inherited) {
    // A signal can be connected to another signal too, but Designer lists the slots.
    return methodsOf(object, QMetaMethod::Slot, inherited);
}

QString FormWindow::buddyOf(const QWidget *label) const {
    const DomNode *n = nodeOf(label);
    const int pi = n ? propertyIndex(*n, QStringLiteral("buddy")) : -1;
    return pi >= 0 && !n->children.at(pi)->children.isEmpty() ? n->children.at(pi)->children.first()->text.trimmed()
                                                              : QString();
}

bool FormWindow::setBuddy(QWidget *label, const QString &buddyName) {
    if (!qobject_cast<QLabel *>(label) || !nodeOf(label) || buddyOf(label) == buddyName)
        return false;
    if (!buddyName.isEmpty() && !widgetNamed(buddyName))
        return false;
    const QString name = label->objectName();
    pushModelEdit(tr("Change Buddy"), [&](DomNode &ui, QStringList &selection) {
        DomNode *w = findWidgetNode(ui, name);
        if (!w)
            return false;
        const int pi = propertyIndex(*w, QStringLiteral("buddy"));
        if (pi >= 0)
            w->children.removeAt(pi);
        if (!buddyName.isEmpty()) {
            auto p = std::make_shared<DomNode>();
            p->tag = QStringLiteral("property");
            p->setAttribute(QStringLiteral("name"), QStringLiteral("buddy"));
            p->append(QStringLiteral("cstring"), buddyName);
            w->children.insert(pi >= 0 ? pi : propertyInsertPosition(*w), p);
        }
        selection = {name};
        return true;
    });
    return true;
}

QStringList FormWindow::tabOrder() const {
    QStringList names;
    if (!m_ui)
        return names;
    if (const DomNode *stops = m_ui->child(QStringLiteral("tabstops")))
        for (const DomNode *s : stops->childrenNamed(QStringLiteral("tabstop")))
            names << s->text.trimmed();
    if (!names.isEmpty())
        return names;
    for (const QWidget *w : formWidgets())
        if (w != m_main && w->focusPolicy() != Qt::NoFocus)
            names << w->objectName();
    return names;
}

void FormWindow::setTabOrder(const QStringList &names) {
    if (names == tabOrder())
        return;
    for (const QString &n : names)
        if (!widgetNamed(n))
            return;
    pushModelEdit(tr("Change Tab Order"), [&](DomNode &ui, QStringList &selection) {
        ui.children.removeIf([](const DomPtr &c) { return c->tag == QLatin1String("tabstops"); });
        auto stops = std::make_shared<DomNode>();
        stops->tag = QStringLiteral("tabstops");
        for (const QString &n : names)
            stops->append(QStringLiteral("tabstop"), n);
        qsizetype at = ui.children.size();
        for (qsizetype i = 0; i < ui.children.size(); ++i) {
            const QString &tag = ui.children.at(i)->tag;
            if (tag == QLatin1String("connections") || tag == QLatin1String("designerdata") ||
                tag == QLatin1String("slots")) {
                at = i;
                break;
            }
        }
        ui.children.insert(at, stops);
        for (const QWidget *w : selectedWidgets())
            selection << w->objectName();
        return true;
    });
}

void FormWindow::editTabOrder() {
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Edit Tab Order"));
    auto *list = new QListWidget(&dialog);
    list->addItems(tabOrder());
    auto *up = new QPushButton(tr("Move Up"), &dialog);
    auto *down = new QPushButton(tr("Move Down"), &dialog);
    auto move = [list](int by) {
        const int row = list->currentRow();
        if (row < 0 || row + by < 0 || row + by >= list->count())
            return;
        list->insertItem(row + by, list->takeItem(row));
        list->setCurrentRow(row + by);
    };
    connect(up, &QPushButton::clicked, &dialog, [move] { move(-1); });
    connect(down, &QPushButton::clicked, &dialog, [move] { move(1); });
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    auto *side = new QVBoxLayout;
    side->addWidget(up);
    side->addWidget(down);
    side->addStretch();
    auto *row = new QHBoxLayout;
    row->addWidget(list);
    row->addLayout(side);
    auto *box = new QVBoxLayout(&dialog);
    box->addLayout(row);
    box->addWidget(buttons);
    if (dialog.exec() != QDialog::Accepted)
        return;
    QStringList names;
    for (int i = 0; i < list->count(); ++i)
        names << list->item(i)->text();
    setTabOrder(names);
}

} // namespace QtDesignerPrivate

namespace QtDesignerPrivate {

bool FormWindow::connectWidgets(QWidget *sender, QWidget *receiver) {
    if (!sender || !receiver)
        return false;
    Connection c;
    c.sender = sender->objectName();
    c.receiver = receiver->objectName();
    c.signal = signalChoices(sender).value(0);
    c.slot = slotChoices(receiver, true).value(0);
    if (!SignalSlotEditor::editConnection(this, this, &c))
        return false;
    return addConnection(c);
}

void FormWindow::tabOrderClick(QWidget *widget) {
    if (!widget || !nodeOf(widget) || widget == m_main)
        return;
    QStringList order = tabOrder();
    const QString name = widget->objectName();
    const qsizetype at = order.indexOf(name);
    if (at < 0)
        return;
    order.removeAt(at);
    order.insert(qMin(m_tabNext, int(order.size())), name);
    ++m_tabNext;
    setTabOrder(order);
}

namespace {

// The order of the children of the ui element in a form file.
int uiRank(const QString &tag) {
    static const QStringList order{
        QStringLiteral("author"),         QStringLiteral("comment"),        QStringLiteral("exportmacro"),
        QStringLiteral("class"),          QStringLiteral("widget"),         QStringLiteral("layoutdefault"),
        QStringLiteral("layoutfunction"), QStringLiteral("pixmapfunction"), QStringLiteral("customwidgets"),
        QStringLiteral("tabstops"),       QStringLiteral("includes"),       QStringLiteral("resources"),
        QStringLiteral("slots"),          QStringLiteral("connections"),    QStringLiteral("designerdata")};
    const qsizetype i = order.indexOf(tag);
    return i < 0 ? int(order.size()) : int(i);
}

// Replaces the element of the ui node with the tag, or removes it if `node` is null; it keeps the file's order.
void putUiChild(DomNode &ui, const QString &tag, const DomPtr &node) {
    ui.children.removeIf([&](const DomPtr &c) { return c->tag == tag; });
    if (!node)
        return;
    qsizetype at = ui.children.size();
    for (qsizetype i = 0; i < ui.children.size(); ++i)
        if (uiRank(ui.children.at(i)->tag) > uiRank(tag)) {
            at = i;
            break;
        }
    ui.children.insert(at, node);
}

DomPtr textElement(const QString &tag, const QString &text) {
    if (text.isEmpty())
        return nullptr;
    auto n = std::make_shared<DomNode>();
    n->tag = tag;
    n->text = text;
    return n;
}

} // namespace

FormSettings FormWindow::formSettings() const {
    FormSettings f;
    if (!m_ui)
        return f;
    auto text = [&](const char *tag) {
        const DomNode *n = m_ui->child(QLatin1String(tag));
        return n ? n->text : QString();
    };
    f.author = text("author");
    f.comment = text("comment");
    f.exportMacro = text("exportmacro");
    f.pixmapFunction = text("pixmapfunction");
    if (const DomNode *d = m_ui->child(QStringLiteral("layoutdefault"))) {
        f.layoutDefault = true;
        f.margin = d->attribute(QStringLiteral("margin")).toInt();
        f.spacing = d->attribute(QStringLiteral("spacing")).toInt();
    }
    if (const DomNode *d = m_ui->child(QStringLiteral("layoutfunction"))) {
        f.layoutFunction = true;
        f.marginFunction = d->attribute(QStringLiteral("margin"));
        f.spacingFunction = d->attribute(QStringLiteral("spacing"));
    }
    if (const DomNode *inc = m_ui->child(QStringLiteral("includes")))
        for (const DomNode *i : inc->childrenNamed(QStringLiteral("include")))
            f.includes << (i->attribute(QStringLiteral("location")) == QLatin1String("global")
                               ? QLatin1Char('<') + i->text + QLatin1Char('>')
                               : i->text);
    f.idBasedTranslation = m_ui->attribute(QStringLiteral("idbasedtr")) == QLatin1String("true");
    f.connectSlotsByName = m_ui->attribute(QStringLiteral("connectslotsbyname")) != QLatin1String("false");
    return f;
}

void FormWindow::setFormSettings(const FormSettings &f) {
    if (f == formSettings())
        return;
    pushModelEdit(tr("Change Form Settings"), [&](DomNode &ui, QStringList &selection) {
        putUiChild(ui, QStringLiteral("author"), textElement(QStringLiteral("author"), f.author));
        putUiChild(ui, QStringLiteral("comment"), textElement(QStringLiteral("comment"), f.comment));
        putUiChild(ui, QStringLiteral("exportmacro"), textElement(QStringLiteral("exportmacro"), f.exportMacro));
        putUiChild(ui, QStringLiteral("pixmapfunction"),
                   textElement(QStringLiteral("pixmapfunction"), f.pixmapFunction));
        DomPtr layoutDefault, layoutFunction, includes;
        if (f.layoutDefault) {
            layoutDefault = std::make_shared<DomNode>();
            layoutDefault->tag = QStringLiteral("layoutdefault");
            layoutDefault->setAttribute(QStringLiteral("spacing"), QString::number(f.spacing));
            layoutDefault->setAttribute(QStringLiteral("margin"), QString::number(f.margin));
        }
        if (f.layoutFunction) {
            layoutFunction = std::make_shared<DomNode>();
            layoutFunction->tag = QStringLiteral("layoutfunction");
            layoutFunction->setAttribute(QStringLiteral("spacing"), f.spacingFunction);
            layoutFunction->setAttribute(QStringLiteral("margin"), f.marginFunction);
        }
        if (!f.includes.isEmpty()) {
            includes = std::make_shared<DomNode>();
            includes->tag = QStringLiteral("includes");
            for (const QString &h : f.includes) {
                const bool global = h.size() > 2 && h.startsWith(QLatin1Char('<')) && h.endsWith(QLatin1Char('>'));
                DomNode *i = includes->append(QStringLiteral("include"), global ? h.mid(1, h.size() - 2) : h);
                i->setAttribute(QStringLiteral("location"),
                                global ? QStringLiteral("global") : QStringLiteral("local"));
            }
        }
        putUiChild(ui, QStringLiteral("layoutdefault"), layoutDefault);
        putUiChild(ui, QStringLiteral("layoutfunction"), layoutFunction);
        putUiChild(ui, QStringLiteral("includes"), includes);
        ui.attributes.removeIf([](const auto &a) {
            return a.first == QLatin1String("idbasedtr") || a.first == QLatin1String("connectslotsbyname");
        });
        if (f.idBasedTranslation)
            ui.setAttribute(QStringLiteral("idbasedtr"), QStringLiteral("true"));
        if (!f.connectSlotsByName)
            ui.setAttribute(QStringLiteral("connectslotsbyname"), QStringLiteral("false"));
        for (const QWidget *w : selectedWidgets())
            selection << w->objectName();
        return true;
    });
}

} // namespace QtDesignerPrivate
