// MIT License - see LICENSE
//
// Tests for accessibility (QAccessible) with Nt Widgets on the offscreen platform: the tree of interfaces, the roles,
// names, states and further interfaces of the standard widgets, and the events they send, caught with an update
// handler in place of a platform bridge.
#include <QtCore>
#include <QtGui/qaccessible.h>
#include <QtGui/qaccessibleobject.h>
#include <QtGui/qstandarditemmodel.h>
#include <QtWidgets/qaccessiblewidget.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qcheckbox.h>
#include <QtWidgets/qcombobox.h>
#include <QtWidgets/qgroupbox.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qlineedit.h>
#include <QtWidgets/qlistwidget.h>
#include <QtWidgets/qmenu.h>
#include <QtWidgets/qplaintextedit.h>
#include <QtWidgets/qprogressbar.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qradiobutton.h>
#include <QtWidgets/qslider.h>
#include <QtWidgets/qspinbox.h>
#include <QtWidgets/qtabbar.h>
#include <QtWidgets/qtablewidget.h>
#include <QtWidgets/qtreewidget.h>
#include <QtWidgets/qwidget.h>

#include <cstdio>
#include <memory>
#include <vector>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

// What the update handler saw of an event: enough to check it after the event is gone.
struct Seen {
    QAccessible::Event type;
    QObject *object;
    int child;
    QAccessible::Role role;
    QString name;
    QAccessible::State changed;
    QVariant value;
    QString inserted;
    QString removed;
    int position = -1;
};

static std::vector<Seen> g_events;

static void record(QAccessibleEvent *event) {
    Seen s{event->type(), event->object(), event->child(), QAccessible::NoRole, QString(), {}, {}, {}, {}, -1};
    if (event->type() != QAccessible::ObjectDestroyed) {
        if (QAccessibleInterface *iface = event->accessibleInterface()) {
            s.role = iface->role();
            s.name = iface->text(QAccessible::Name);
        }
    }
    switch (event->type()) {
    case QAccessible::StateChanged:
        s.changed = static_cast<QAccessibleStateChangeEvent *>(event)->changedStates();
        break;
    case QAccessible::ValueChanged:
        s.value = static_cast<QAccessibleValueChangeEvent *>(event)->value();
        break;
    case QAccessible::TextInserted:
        s.inserted = static_cast<QAccessibleTextInsertEvent *>(event)->textInserted();
        s.position = static_cast<QAccessibleTextInsertEvent *>(event)->changePosition();
        break;
    case QAccessible::TextRemoved:
        s.removed = static_cast<QAccessibleTextRemoveEvent *>(event)->textRemoved();
        s.position = static_cast<QAccessibleTextRemoveEvent *>(event)->changePosition();
        break;
    case QAccessible::TextUpdated:
        s.inserted = static_cast<QAccessibleTextUpdateEvent *>(event)->textInserted();
        s.removed = static_cast<QAccessibleTextUpdateEvent *>(event)->textRemoved();
        s.position = static_cast<QAccessibleTextUpdateEvent *>(event)->changePosition();
        break;
    case QAccessible::TextCaretMoved:
        s.position = static_cast<QAccessibleTextCursorEvent *>(event)->cursorPosition();
        break;
    case QAccessible::Announcement:
        s.name = static_cast<QAccessibleAnnouncementEvent *>(event)->message();
        break;
    default:
        break;
    }
    g_events.push_back(s);
}

static const Seen *find(QAccessible::Event type, const QObject *object = nullptr) {
    for (const Seen &s : g_events)
        if (s.type == type && (!object || s.object == object))
            return &s;
    return nullptr;
}

static QAccessibleInterface *iface(QObject *o) { return QAccessible::queryAccessibleInterface(o); }

static void testCore() {
    // The role and event names, from the meta-object.
    CHECK(QString::fromLatin1(qAccessibleRoleString(QAccessible::Button)) == QLatin1String("Button"));
    CHECK(QString::fromLatin1(qAccessibleEventString(QAccessible::Focus)) == QLatin1String("Focus"));

    // The application is the root.
    QAccessibleInterface *app = iface(qApp);
    CHECK(app && app->role() == QAccessible::Application);
    CHECK(app && !app->parent());
    CHECK(app && QAccessible::queryAccessibleInterface(qApp) == app); // cached

    // Unique ids go both ways.
    const QAccessible::Id id = QAccessible::uniqueId(app);
    CHECK(id != 0);
    CHECK(QAccessible::accessibleInterface(id) == app);

    // Activation observers hear about changes, once each.
    struct Observer : QAccessible::ActivationObserver {
        QList<bool> heard;
        void accessibilityActiveChanged(bool active) override { heard.append(active); }
    } observer;
    QAccessible::installActivationObserver(&observer);
    QAccessible::setActive(false);
    QAccessible::setActive(true);
    QAccessible::setActive(true);
    CHECK(observer.heard == (QList<bool>{true}) || observer.heard == (QList<bool>{false, true}));
    QAccessible::removeActivationObserver(&observer);
    CHECK(QAccessible::isActive());

    // State compares bit by bit.
    QAccessible::State a;
    QAccessible::State b;
    CHECK(a == b);
    b.focused = true;
    CHECK(a != b);
}

// A custom widget with an interface of its own, through a factory.
class Gauge : public QWidget {
public:
    int level = 7;
};

class GaugeInterface : public QAccessibleWidget, public QAccessibleValueInterface {
public:
    explicit GaugeInterface(Gauge *gauge) : QAccessibleWidget(gauge, QAccessible::Indicator, QStringLiteral("Fuel")) {}
    void *interface_cast(QAccessible::InterfaceType type) override {
        if (type == QAccessible::ValueInterface)
            return static_cast<QAccessibleValueInterface *>(this);
        return QAccessibleWidget::interface_cast(type);
    }
    QVariant currentValue() const override { return static_cast<Gauge *>(widget())->level; }
    void setCurrentValue(const QVariant &value) override { static_cast<Gauge *>(widget())->level = value.toInt(); }
    QVariant maximumValue() const override { return 10; }
    QVariant minimumValue() const override { return 0; }
    QVariant minimumStepSize() const override { return 1; }
};

static QAccessibleInterface *gaugeFactory(const QString &key, QObject *object) {
    // Gauge has no meta-object of its own, so the factory is asked with "QWidget"; it picks out its objects itself.
    if (key == QLatin1String("QWidget") && object->property("gauge").toBool())
        return new GaugeInterface(static_cast<Gauge *>(object));
    return nullptr;
}

static void testFactory() {
    QAccessible::installFactory(gaugeFactory);
    auto gauge = std::make_unique<Gauge>();
    gauge->setProperty("gauge", true);
    QAccessibleInterface *i = iface(gauge.get());
    CHECK(i && i->role() == QAccessible::Indicator);
    CHECK(i && i->text(QAccessible::Name) == QLatin1String("Fuel"));
    CHECK(i && i->valueInterface() && i->valueInterface()->currentValue().toInt() == 7);
    if (i && i->valueInterface())
        i->valueInterface()->setCurrentValue(9);
    CHECK(gauge->level == 9);
    QAccessible::removeFactory(gaugeFactory);

    // Destroying the object deletes its interface.
    const QAccessible::Id id = QAccessible::uniqueId(i);
    gauge.reset();
    CHECK(!QAccessible::accessibleInterface(id));
}

static void testWidgets() {
    QWidget window;
    window.setWindowTitle(QStringLiteral("Settings"));
    auto *layout = new QVBoxLayout(&window);
    auto *label = new QLabel(QStringLiteral("&Name:"));
    auto *edit = new QLineEdit;
    label->setBuddy(edit);
    auto *save = new QPushButton(QStringLiteral("&Save"));
    auto *wifi = new QCheckBox(QStringLiteral("Wi-Fi"));
    auto *radio = new QRadioButton(QStringLiteral("Fast"));
    auto *slider = new QSlider(Qt::Horizontal);
    slider->setRange(0, 100);
    slider->setValue(30);
    auto *spin = new QSpinBox;
    spin->setRange(1, 9);
    spin->setValue(3);
    auto *progress = new QProgressBar;
    progress->setRange(0, 200);
    progress->setValue(50);
    auto *combo = new QComboBox;
    combo->addItems({QStringLiteral("Red"), QStringLiteral("Green"), QStringLiteral("Blue")});
    auto *group = new QGroupBox(QStringLiteral("&Options"));
    auto *password = new QLineEdit;
    password->setEchoMode(QLineEdit::Password);
    password->setText(QStringLiteral("secret"));
    auto *notes = new QPlainTextEdit;
    for (QWidget *w : std::initializer_list<QWidget *>{label, edit, save, wifi, radio, slider, spin, progress, combo,
                                                       group, password, notes})
        layout->addWidget(w);
    window.show();

    // The window is a child of the application, and the widgets are its children, in order.
    QAccessibleInterface *app = iface(qApp);
    QAccessibleInterface *win = iface(&window);
    CHECK(win && win->role() == QAccessible::Window);
    CHECK(win && win->text(QAccessible::Name) == QLatin1String("Settings"));
    CHECK(win && win->parent() == app);
    CHECK(app && app->indexOfChild(win) >= 0);
    CHECK(win && win->childCount() == 12);
    CHECK(win && win->child(2) == iface(save));
    CHECK(win && win->indexOfChild(iface(slider)) == 5);
    CHECK(iface(save) && iface(save)->parent() == win);
    CHECK(win && !win->rect().isEmpty());
    CHECK(win && win->rect().contains(iface(save)->rect()));
    CHECK(win && win->childAt(iface(save)->rect().center().x(), iface(save)->rect().center().y()) == iface(save));

    // Buttons: role, name without the mnemonic, the shortcut, and the press action.
    QAccessibleInterface *b = iface(save);
    CHECK(b->role() == QAccessible::Button);
    CHECK(b->text(QAccessible::Name) == QLatin1String("Save"));
    CHECK(b->text(QAccessible::Accelerator) == QLatin1String("Alt+S"));
    int clicks = 0;
    QObject::connect(save, &QPushButton::clicked, save, [&clicks] { ++clicks; });
    CHECK(b->actionInterface() &&
          b->actionInterface()->actionNames().contains(QAccessibleActionInterface::pressAction()));
    b->actionInterface()->doAction(QAccessibleActionInterface::pressAction());
    CHECK(clicks == 1);

    QAccessibleInterface *c = iface(wifi);
    CHECK(c->role() == QAccessible::CheckBox);
    CHECK(c->state().checkable && !c->state().checked);
    g_events.clear();
    c->actionInterface()->doAction(QAccessibleActionInterface::toggleAction());
    CHECK(wifi->isChecked());
    CHECK(c->state().checked);
    const Seen *changed = find(QAccessible::StateChanged, wifi);
    CHECK(changed && changed->changed.checked);
    CHECK(iface(radio)->role() == QAccessible::RadioButton);

    // A label names the field it is the buddy of, and the two are related.
    QAccessibleInterface *l = iface(label);
    QAccessibleInterface *e = iface(edit);
    CHECK(l->role() == QAccessible::StaticText);
    CHECK(l->text(QAccessible::Name) == QLatin1String("Name:"));
    CHECK(e->role() == QAccessible::EditableText);
    CHECK(e->text(QAccessible::Name) == QLatin1String("Name:"));
    CHECK(e->text(QAccessible::Accelerator) == QLatin1String("Alt+N"));
    bool labelled = false;
    for (const auto &r : e->relations(QAccessible::Label))
        labelled = labelled || (r.first == l && r.second == QAccessible::Label);
    CHECK(labelled);
    bool labels = false;
    for (const auto &r : l->relations(QAccessible::Labelled))
        labels = labels || (r.first == e && r.second == QAccessible::Labelled);
    CHECK(labels);

    // The text of a line edit, its cursor and selection, its changes as events, and editing through the interface.
    QAccessibleTextInterface *text = e->textInterface();
    CHECK(text != nullptr);
    CHECK(e->editableTextInterface() != nullptr);
    CHECK(e->state().editable && !e->state().readOnly && !e->state().multiLine);
    g_events.clear();
    edit->setText(QStringLiteral("hello world"));
    const Seen *inserted = find(QAccessible::TextInserted, edit);
    CHECK(inserted && inserted->inserted == QLatin1String("hello world") && inserted->position == 0);
    g_events.clear();
    edit->setText(QStringLiteral("help world"));
    const Seen *updated = find(QAccessible::TextUpdated, edit);
    CHECK(updated && updated->removed == QLatin1String("lo") && updated->inserted == QLatin1String("p") &&
          updated->position == 3);
    CHECK(text && text->characterCount() == 10);
    CHECK(text && text->text(5, 10) == QLatin1String("world"));
    int start = -1;
    int end = -1;
    CHECK(text && text->textAtOffset(6, QAccessible::WordBoundary, &start, &end) == QLatin1String("world"));
    CHECK(start == 5 && end == 10);
    CHECK(text && text->textAtOffset(4, QAccessible::WordBoundary, &start, &end) == QLatin1String(" "));
    CHECK(text && text->textBeforeOffset(6, QAccessible::WordBoundary, &start, &end) == QLatin1String(" "));
    CHECK(text && text->textAfterOffset(1, QAccessible::WordBoundary, &start, &end) == QLatin1String(" "));
    CHECK(text && text->textAtOffset(2, QAccessible::CharBoundary, &start, &end) == QLatin1String("l"));
    CHECK(text && text->textAtOffset(0, QAccessible::NoBoundary, &start, &end) == QLatin1String("help world"));
    g_events.clear();
    text->setCursorPosition(4);
    CHECK(edit->cursorPosition() == 4);
    const Seen *caret = find(QAccessible::TextCaretMoved, edit);
    CHECK(caret && caret->position == 4);
    text->setSelection(0, 0, 4);
    CHECK(edit->selectedText() == QLatin1String("help"));
    CHECK(text->selectionCount() == 1);
    text->selection(0, &start, &end);
    CHECK(start == 0 && end == 4);
    text->removeSelection(0);
    CHECK(!edit->hasSelectedText());
    e->editableTextInterface()->replaceText(0, 4, QStringLiteral("hello,"));
    CHECK(edit->text() == QLatin1String("hello, world"));
    e->editableTextInterface()->deleteText(5, 6);
    CHECK(edit->text() == QLatin1String("hello world"));

    // A password field never gives its text.
    QAccessibleInterface *p = iface(password);
    CHECK(p->state().passwordEdit);
    CHECK(p->text(QAccessible::Value) != QLatin1String("secret"));
    CHECK(p->textInterface() && !p->textInterface()->text(0, 6).contains(QLatin1String("secret")));

    // A plain text edit is multi-line.
    QAccessibleInterface *n = iface(notes);
    CHECK(n->role() == QAccessible::EditableText && n->state().multiLine);
    g_events.clear();
    notes->setPlainText(QStringLiteral("one\ntwo"));
    CHECK(find(QAccessible::TextInserted, notes));
    CHECK(n->textInterface()->textAtOffset(5, QAccessible::LineBoundary, &start, &end) == QLatin1String("two"));
    CHECK(start == 4 && end == 7);

    // Values of the range widgets.
    QAccessibleInterface *s = iface(slider);
    CHECK(s->role() == QAccessible::Slider);
    QAccessibleValueInterface *value = s->valueInterface();
    CHECK(value && value->currentValue().toInt() == 30 && value->maximumValue().toInt() == 100);
    g_events.clear();
    value->setCurrentValue(40);
    CHECK(slider->value() == 40);
    const Seen *valueChanged = find(QAccessible::ValueChanged, slider);
    CHECK(valueChanged && valueChanged->value.toInt() == 40);
    s->actionInterface()->doAction(QAccessibleActionInterface::increaseAction());
    CHECK(slider->value() == 41);

    QAccessibleInterface *sp = iface(spin);
    CHECK(sp->role() == QAccessible::SpinBox);
    CHECK(sp->valueInterface() && sp->valueInterface()->currentValue().toInt() == 3);
    CHECK(sp->valueInterface() && sp->valueInterface()->maximumValue().toInt() == 9);
    sp->actionInterface()->doAction(QAccessibleActionInterface::increaseAction());
    CHECK(spin->value() == 4);

    QAccessibleInterface *pr = iface(progress);
    CHECK(pr->role() == QAccessible::ProgressBar);
    CHECK(pr->valueInterface() && pr->valueInterface()->currentValue().toInt() == 50);

    QAccessibleInterface *co = iface(combo);
    CHECK(co->role() == QAccessible::ComboBox);
    CHECK(co->text(QAccessible::Value) == QLatin1String("Red"));
    CHECK(co->state().hasPopup);
    g_events.clear();
    combo->setCurrentIndex(2);
    const Seen *comboChanged = find(QAccessible::ValueChanged, combo);
    CHECK(comboChanged && comboChanged->value.toString() == QLatin1String("Blue"));

    QAccessibleInterface *g = iface(group);
    CHECK(g->role() == QAccessible::Grouping);
    CHECK(g->text(QAccessible::Name) == QLatin1String("Options"));

    // Focus, names and enabling are told as events.
    g_events.clear();
    window.activateWindow();
    slider->setFocus();
    edit->setFocus();
    const Seen *focus = find(QAccessible::Focus, edit);
    CHECK(focus && focus->role == QAccessible::EditableText);
    CHECK(e->state().focused);
    CHECK(win->focusChild() == e);
    g_events.clear();
    save->setAccessibleName(QStringLiteral("Store"));
    const Seen *renamed = find(QAccessible::NameChanged, save);
    CHECK(renamed && renamed->name == QLatin1String("Store"));
    save->setAccessibleDescription(QStringLiteral("Keeps the settings"));
    CHECK(find(QAccessible::DescriptionChanged, save));
    CHECK(b->text(QAccessible::Description) == QLatin1String("Keeps the settings"));
    save->setEnabled(false);
    const Seen *disabled = find(QAccessible::StateChanged, save);
    CHECK(disabled && disabled->changed.disabled);
    CHECK(b->state().disabled);
    CHECK(b->actionInterface()->actionNames().isEmpty());
    window.setWindowTitle(QStringLiteral("Preferences"));
    CHECK(find(QAccessible::NameChanged, &window));
    g_events.clear();
    wifi->hide();
    CHECK(find(QAccessible::ObjectHide, wifi));
    CHECK(c->state().invisible);
    wifi->show();
    CHECK(find(QAccessible::ObjectShow, wifi));

    // An announcement reaches the handler with its message.
    g_events.clear();
    QAccessibleAnnouncementEvent announcement(&window, QStringLiteral("Saved"));
    announcement.setPoliteness(QAccessible::AnnouncementPoliteness::Assertive);
    QAccessible::updateAccessibility(&announcement);
    const Seen *said = find(QAccessible::Announcement, &window);
    CHECK(said && said->name == QLatin1String("Saved"));

    // Destroying a widget says so, and its interface goes.
    const QAccessible::Id radioId = QAccessible::uniqueId(iface(radio));
    g_events.clear();
    delete radio;
    CHECK(find(QAccessible::ObjectDestroyed));
    CHECK(!QAccessible::accessibleInterface(radioId));
    CHECK(win->childCount() == 11);
}

static void testContainers() {
    QWidget window;
    auto *layout = new QVBoxLayout(&window);
    auto *tabs = new QTabBar;
    tabs->addTab(QStringLiteral("&General"));
    tabs->addTab(QStringLiteral("Network"));
    auto *list = new QListWidget;
    list->addItems({QStringLiteral("Apple"), QStringLiteral("Pear"), QStringLiteral("Plum")});
    auto *tree = new QTreeWidget;
    auto *fruit = new QTreeWidgetItem(tree, {QStringLiteral("Fruit")});
    new QTreeWidgetItem(fruit, {QStringLiteral("Fig")});
    new QTreeWidgetItem(tree, {QStringLiteral("Nuts")});
    auto *table = new QTableWidget(2, 3);
    table->setItem(1, 2, new QTableWidgetItem(QStringLiteral("C2")));
    table->setHorizontalHeaderLabels({QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")});
    for (QWidget *w : std::initializer_list<QWidget *>{tabs, list, tree, table})
        layout->addWidget(w);
    window.show();

    // Tabs are children of the tab bar; pressing one selects it.
    QAccessibleInterface *t = iface(tabs);
    CHECK(t->role() == QAccessible::PageTabList);
    CHECK(t->childCount() == 2);
    QAccessibleInterface *tab = t->child(1);
    CHECK(tab && tab->role() == QAccessible::PageTab);
    CHECK(tab && tab->text(QAccessible::Name) == QLatin1String("Network"));
    CHECK(t->child(0)->text(QAccessible::Name) == QLatin1String("General"));
    CHECK(t->child(0)->state().selected && !tab->state().selected);
    CHECK(tab && tab->parent() == t);
    CHECK(t->indexOfChild(tab) == 1);
    CHECK(t->child(1) == tab); // the same interface each time
    g_events.clear();
    tab->actionInterface()->doAction(QAccessibleActionInterface::pressAction());
    CHECK(tabs->currentIndex() == 1);
    CHECK(tab->state().selected);
    const Seen *selection = find(QAccessible::Selection, tabs);
    CHECK(selection && selection->child == 1 && selection->name == QLatin1String("Network"));

    // A list's items, their selection, and selecting through the interface.
    QAccessibleInterface *l = iface(list);
    CHECK(l->role() == QAccessible::List);
    CHECK(l->childCount() == 3);
    QAccessibleInterface *pear = l->child(1);
    CHECK(pear && pear->role() == QAccessible::ListItem && pear->text(QAccessible::Name) == QLatin1String("Pear"));
    CHECK(pear && pear->state().selectable && !pear->state().selected);
    CHECK(l->selectionInterface() && l->selectionInterface()->select(pear));
    CHECK(list->currentRow() == 1 || list->item(1)->isSelected());
    CHECK(pear->state().selected);
    CHECK(l->selectionInterface()->selectedItemCount() == 1);
    CHECK(l->selectionInterface()->selectedItem(0) == pear);
    CHECK(l->indexOfChild(pear) == 1);
    CHECK(!pear->rect().isEmpty());
    // Focus on the view is focus on its current item.
    g_events.clear();
    window.activateWindow();
    list->setCurrentRow(2);
    list->setFocus();
    const Seen *focus = find(QAccessible::Focus);
    CHECK(focus && focus->role == QAccessible::ListItem && focus->name == QLatin1String("Plum"));

    // A tree's visible rows, and expanding.
    QAccessibleInterface *tr = iface(tree);
    CHECK(tr->role() == QAccessible::Tree);
    CHECK(tr->childCount() == 2);
    QAccessibleInterface *top = tr->child(0);
    CHECK(top && top->role() == QAccessible::TreeItem && top->state().expandable && top->state().collapsed);
    tree->expandItem(fruit);
    CHECK(tr->childCount() == 3);
    CHECK(tr->child(1) && tr->child(1)->text(QAccessible::Name) == QLatin1String("Fig"));
    CHECK(top->state().expanded);

    // A table's cells, through the table interfaces.
    QAccessibleInterface *ta = iface(table);
    CHECK(ta->role() == QAccessible::Table);
    QAccessibleTableInterface *ti = ta->tableInterface();
    CHECK(ti && ti->rowCount() == 2 && ti->columnCount() == 3);
    QAccessibleInterface *cell = ti ? ti->cellAt(1, 2) : nullptr;
    CHECK(cell && cell->role() == QAccessible::Cell && cell->text(QAccessible::Name) == QLatin1String("C2"));
    CHECK(cell && cell->tableCellInterface() && cell->tableCellInterface()->rowIndex() == 1 &&
          cell->tableCellInterface()->columnIndex() == 2);
    CHECK(ti && ti->columnDescription(1) == QLatin1String("B"));
    CHECK(ta->childCount() == 6);
    CHECK(ta->selectionInterface() && ta->selectionInterface()->select(cell));
    CHECK(cell && cell->state().selected);
    CHECK(ti && ti->selectedCellCount() == 1 && ti->selectedCells().value(0) == cell);
    // Nt's QTableWidget selects one cell at a time, so a row of three cannot be selected.
    CHECK(ti && !ti->selectRow(0));

    // Removing rows takes their items' interfaces away.
    const QAccessible::Id plumId = QAccessible::uniqueId(l->child(2));
    delete list->takeItem(2);
    CHECK(l->childCount() == 2);
    l->child(0); // the view looks again
    CHECK(!QAccessible::accessibleInterface(plumId));
}

static void testMenu() {
    QMenu menu(QStringLiteral("&File"));
    QAction *open = menu.addAction(QStringLiteral("&Open"));
    open->setShortcut(QKeySequence(QStringLiteral("Ctrl+O")));
    menu.addSeparator();
    QAction *quit = menu.addAction(QStringLiteral("Quit"));
    QAccessibleInterface *m = iface(&menu);
    CHECK(m->role() == QAccessible::PopupMenu);
    CHECK(m->text(QAccessible::Name) == QLatin1String("File"));
    CHECK(m->childCount() == 3);
    QAccessibleInterface *item = m->child(0);
    CHECK(item && item->role() == QAccessible::MenuItem && item->text(QAccessible::Name) == QLatin1String("Open"));
    CHECK(item && item->text(QAccessible::Accelerator) == QLatin1String("Alt+O"));
    CHECK(m->child(1) && m->child(1)->role() == QAccessible::Separator);
    int triggered = 0;
    QObject::connect(quit, &QAction::triggered, quit, [&triggered] { ++triggered; });
    m->child(2)->actionInterface()->doAction(QAccessibleActionInterface::pressAction());
    CHECK(triggered == 1);
    CHECK(m->indexOfChild(m->child(2)) == 2);
}

static void testInactive() {
    // Nothing is sent while accessibility is inactive.
    QAccessible::setActive(false);
    g_events.clear();
    QPushButton button(QStringLiteral("Off"));
    button.setText(QStringLiteral("Still off"));
    CHECK(g_events.empty());
    QAccessible::setActive(true);
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QAccessible::installUpdateHandler(record);
    QAccessible::setActive(true);
    testCore();
    testFactory();
    testWidgets();
    testContainers();
    testMenu();
    testInactive();
    QAccessible::installUpdateHandler(nullptr);
    if (g_failures == 0)
        std::printf("All accessibility tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
