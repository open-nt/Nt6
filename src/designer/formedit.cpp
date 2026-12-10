// MIT License - see LICENSE
// The editing modes' model: connections, buddies and the tab order, as edits of the tree of the form.

#include "formdom_p.h"
#include "formwindow_p.h"
#include "signalsloteditor_p.h"

#include <QtCore/qmetaobject.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qdialog.h>
#include <QtWidgets/qdialogbuttonbox.h>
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
    c.signal = signalsOf(sender).value(0);
    c.slot = slotsOf(receiver, true).value(0);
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

} // namespace QtDesignerPrivate
