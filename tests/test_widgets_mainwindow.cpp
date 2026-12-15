// MIT License - see LICENSE
//
// Tests for the main window of Nt Widgets on the offscreen platform: QMainWindow, QToolBar, QToolButton with a default
// action, QDockWidget and QSizeGrip.
#include <QtCore>
#include <QtGui/qaction.h>
#include <QtGui/qactiongroup.h>
#include <QtGui/qevent.h>
#include <QtGui/qstylehints.h>
#include <QtGui/qwindow.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qcheckbox.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpixmap.h>
#include <QtWidgets/qcombobox.h>
#include <QtWidgets/qfocusframe.h>
#include <QtWidgets/qmdiarea.h>
#include <QtWidgets/qmdisubwindow.h>
#include <QtWidgets/qrubberband.h>
#include <QtWidgets/qslider.h>
#include <QtWidgets/qsplashscreen.h>
#include <QtWidgets/qtabbar.h>
#include <QtWidgets/qtextbrowser.h>
#include <QtWidgets/qwidgetaction.h>
#include "platforms/offscreen/qoffscreenintegration_p.h"
#include <QtWidgets/qdockwidget.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qmainwindow.h>
#include <QtWidgets/qlineedit.h>
#include <QtWidgets/qmenu.h>
#include <QtWidgets/qmenubar.h>
#include <QtWidgets/qplaintextedit.h>
#include <QtWidgets/qsizegrip.h>
#include <QtWidgets/qstatusbar.h>
#include <QtWidgets/qstyle.h>
#include <QtWidgets/qstylefactory.h>
#include <QtWidgets/qtoolbar.h>
#include <QtWidgets/qtoolbutton.h>

#include "qpa/qwindowsysteminterface_p.h"

#include <cstdio>
#include <cstdlib>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

void settle(QWidget *w) {
    for (int i = 0; i < 3; ++i) {
        QCoreApplication::sendPostedEvents();
        if (w->windowHandle())
            QCoreApplication::sendPostedEvents(w->windowHandle());
    }
}

void mouse(QWidget *w, QEvent::Type type, QPoint local, Qt::MouseButton button, Qt::MouseButtons buttons) {
    QWindow *win = w->window()->windowHandle();
    const QPoint inWindow = w->mapTo(w->window(), local);
    QWindowSystemInterface::handleMouseEvent(win, QPointF(inWindow), QPointF(inWindow + w->window()->pos()), buttons,
                                             button, type, Qt::NoModifier);
}

void click(QWidget *w, QPoint local) {
    mouse(w, QEvent::MouseButtonPress, local, Qt::LeftButton, Qt::LeftButton);
    mouse(w, QEvent::MouseButtonRelease, local, Qt::LeftButton, Qt::NoButton);
}

void testToolButtonAction() {
    QWidget top;
    QToolButton button(&top);
    QAction action("&Bold");
    action.setCheckable(true);
    action.setToolTip("Make it bold");
    int triggered = 0;
    QAction *reported = nullptr;
    QObject::connect(&action, &QAction::triggered, [&] { ++triggered; });
    QObject::connect(&button, &QToolButton::triggered, [&](QAction *a) { reported = a; });
    button.setDefaultAction(&action);
    CHECK(button.defaultAction() == &action && button.actions().contains(&action));
    CHECK(button.text() == QString("Bold") && button.toolTip() == QString("Make it bold") && button.isCheckable());
    top.show();
    settle(&top);

    // A click triggers the action, and the checked state follows it
    button.click();
    CHECK(triggered == 1 && reported == &action && action.isChecked() && button.isChecked());
    action.setChecked(false);
    CHECK(!button.isChecked());
    action.setText("Italic");
    action.setEnabled(false);
    CHECK(button.text() == QString("Italic") && !button.isEnabled());
    button.click();
    CHECK(triggered == 1);
    action.setEnabled(true);

    // The style is recorded
    CHECK(button.toolButtonStyle() == Qt::ToolButtonIconOnly);
    button.setToolButtonStyle(Qt::ToolButtonTextOnly);
    CHECK(button.toolButtonStyle() == Qt::ToolButtonTextOnly);

    // An action group makes checkable tool buttons exclusive
    QActionGroup group(nullptr);
    QAction left("Left"), right("Right");
    group.addAction(&left);
    group.addAction(&right);
    left.setCheckable(true);
    right.setCheckable(true);
    QToolButton a(&top), b(&top);
    a.setDefaultAction(&left);
    b.setDefaultAction(&right);
    a.click();
    b.click();
    CHECK(!left.isChecked() && right.isChecked() && !a.isChecked() && b.isChecked());

    button.setDefaultAction(nullptr);
    CHECK(button.defaultAction() == nullptr);
}

void testToolBar() {
    QWidget top;
    {
        // actions connected to a receiver: a slot by name, a member function, with or without an icon
        QToolBar other;
        QCheckBox box;
        QAction *byName = other.addAction("Toggle", &box, SLOT(toggle()));
        QAction *byMember = other.addAction(QIcon(), "Toggle too", &box, &QCheckBox::toggle);
        CHECK(byName->parent() == &other && byMember->text() == QString("Toggle too"));
        byName->trigger();
        CHECK(box.isChecked());
        byMember->trigger();
        CHECK(!box.isChecked());
        other.addAction("Again", &box, &QCheckBox::toggle)->trigger();
        other.addAction(QIcon(), "Named", &box, SLOT(toggle()))->trigger();
        CHECK(!box.isChecked() && other.actions().size() == 4);
    }
    QToolBar bar("Edit", &top);
    CHECK(bar.windowTitle() == QString("Edit") && bar.toggleViewAction()->text() == QString("Edit"));
    CHECK(bar.isMovable() && bar.allowedAreas() == Qt::AllToolBarAreas && bar.orientation() == Qt::Horizontal &&
          !bar.isFloating() && bar.isFloatable() && bar.isAreaAllowed(Qt::LeftToolBarArea));

    QList<QAction *> triggered;
    QObject::connect(&bar, &QToolBar::actionTriggered, [&](QAction *a) { triggered << a; });
    QAction *cut = bar.addAction("Cut");
    int copies = 0;
    QAction *copy = bar.addAction("Copy", [&] { ++copies; });
    QAction *separator = bar.addSeparator();
    auto *combo = new QComboBox;
    QAction *comboAction = bar.addWidget(combo);
    CHECK(bar.actions() == QList<QAction *>({cut, copy, separator, comboAction}));
    CHECK(cut->parent() == &bar && separator->isSeparator());
    auto *cutButton = dynamic_cast<QToolButton *>(bar.widgetForAction(cut));
    CHECK(cutButton && cutButton->defaultAction() == cut && cutButton->autoRaise() &&
          cutButton->text() == QString("Cut"));
    CHECK(bar.widgetForAction(comboAction) == combo && combo->parentWidget() == &bar);
    CHECK(bar.widgetForAction(separator) != nullptr && bar.widgetForAction(nullptr) == nullptr);

    bar.resize(bar.sizeHint());
    top.resize(400, 100);
    top.show();
    settle(&top);

    // In a row, after the grip
    const QRect cutRect = bar.actionGeometry(cut);
    const QRect copyRect = bar.actionGeometry(copy);
    CHECK(cutRect.isValid() && cutRect.left() >= 8 && copyRect.left() > cutRect.right() &&
          bar.actionGeometry(comboAction).left() > bar.actionGeometry(separator).right());
    CHECK(bar.actionAt(cutRect.center()) == cut && bar.actionAt(QPoint(1, 1)) == nullptr);
    bar.setMovable(false);
    settle(&top);
    CHECK(bar.actionGeometry(cut).left() < cutRect.left());

    // Clicking a button triggers its action
    click(cutButton, QPoint(3, 3));
    copy->trigger();
    CHECK(triggered == QList<QAction *>({cut, copy}) && copies == 1);

    // Invisible actions hide their widget; removed actions lose it
    copy->setVisible(false);
    CHECK(bar.widgetForAction(copy)->isHidden());
    copy->setVisible(true);
    CHECK(!bar.widgetForAction(copy)->isHidden());
    QPointer<QWidget> cutWidget(cutButton);
    bar.removeAction(cut);
    CHECK(cutWidget.isNull() && bar.widgetForAction(cut) == nullptr);
    bar.removeAction(comboAction);
    CHECK(combo->parentWidget() == nullptr);
    delete combo;

    // Vertical: a column
    bar.addAction("Paste");
    bar.setOrientation(Qt::Vertical);
    bar.resize(bar.sizeHint());
    settle(&top);
    const QList<QAction *> all = bar.actions();
    CHECK(bar.orientation() == Qt::Vertical &&
          bar.actionGeometry(all.last()).top() > bar.actionGeometry(all.first()).bottom());

    // The style goes to the buttons
    bar.setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    CHECK(dynamic_cast<QToolButton *>(bar.widgetForAction(all.last()))->toolButtonStyle() ==
          Qt::ToolButtonTextBesideIcon);

    // The toggle view action shows and hides the tool bar
    bar.toggleViewAction()->trigger();
    CHECK(bar.isHidden() && !bar.toggleViewAction()->isChecked());
    bar.toggleViewAction()->trigger();
    CHECK(!bar.isHidden() && bar.toggleViewAction()->isChecked());
    bar.setWindowTitle("Edit tools");
    CHECK(bar.toggleViewAction()->text() == QString("Edit tools"));

    bar.clear();
    CHECK(bar.actions().isEmpty());
}

// Actions that do not fit go to the menu of the extension button at the end of the tool bar.
void testToolBarExtension() {
    QWidget top;
    QToolBar bar("Edit", &top);
    QList<QAction *> actions;
    for (int i = 0; i < 12; ++i)
        actions << bar.addAction(QString("Action %1").arg(i));
    auto *extension = bar.findChild<QToolButton *>("qt_toolbar_ext_button");
    CHECK(extension && extension->autoRaise());
    // Room for the extension button is all that it needs.
    CHECK(bar.minimumSizeHint().width() < bar.sizeHint().width() / 3);
    top.resize(800, 100);
    bar.setGeometry(0, 0, bar.sizeHint().width(), bar.sizeHint().height());
    top.show();
    settle(&top);
    CHECK(extension->isHidden());
    const int full = bar.sizeHint().width();
    bar.resize(full / 2, bar.height());
    settle(&top);
    CHECK(!extension->isHidden() && !extension->icon().isNull());
    CHECK(bar.sizeHint().width() == full); // it still asks for room for all of them
    CHECK(extension->geometry().right() < bar.width());
    int shown = 0;
    for (QAction *action : actions) {
        QWidget *button = bar.widgetForAction(action);
        if (!button->isHidden()) {
            ++shown;
            CHECK(button->geometry().right() < extension->x());
        }
    }
    CHECK(shown > 0 && shown < 12 && bar.widgetForAction(actions.first())->isVisible() &&
          bar.widgetForAction(actions.last())->isHidden());
    // Its menu has the rest, in order; a choice triggers the action once.
    QList<QAction *> triggered;
    QObject::connect(&bar, &QToolBar::actionTriggered, [&](QAction *a) { triggered << a; });
    click(extension, QPoint(3, 3));
    QMenu *menu = top.findChild<QMenu *>();
    CHECK(menu && menu->isVisible());
    CHECK(menu && menu->actions() == actions.mid(shown));
    if (menu) {
        click(menu, menu->actionGeometry(actions.last()).center());
        CHECK(!menu->isVisible() && triggered == QList<QAction *>({actions.last()}));
    }
    // Wide again, all of them are shown.
    bar.resize(full + 20, bar.height());
    settle(&top);
    CHECK(extension->isHidden());
    for (QAction *action : actions)
        CHECK(!bar.widgetForAction(action)->isHidden());
    // A vertical one extends down.
    bar.setOrientation(Qt::Vertical);
    bar.resize(bar.sizeHint().width(), 60);
    settle(&top);
    CHECK(!extension->isHidden() && extension->geometry().bottom() < 60);
    CHECK(bar.widgetForAction(actions.last())->isHidden());
}

// In a main window the extension button expands the tool bar, with what did not fit (widgets too) in rows after the
// first, as Qt's QToolBarLayout does when it uses no popup menu; elsewhere a tool bar with a widget that did not fit
// expands as well.
void testToolBarExpansion() {
    const auto idle = [](int ms) {
        QElapsedTimer clock;
        clock.start();
        while (clock.elapsed() < ms)
            QCoreApplication::processEvents();
    };
    QMainWindow window;
    window.setCentralWidget(new QWidget);
    QToolBar *bar = window.addToolBar("Edit");
    QList<QAction *> actions;
    for (int i = 0; i < 4; ++i)
        actions << bar->addAction(QString("Action %1").arg(i));
    auto *edit = new QLineEdit;
    edit->setFixedWidth(120);
    QAction *editAction = bar->addWidget(edit);
    for (int i = 4; i < 12; ++i)
        actions << bar->addAction(QString("Action %1").arg(i));
    window.resize(360, 300);
    window.show();
    settle(&window);
    auto *extension = bar->findChild<QToolButton *>("qt_toolbar_ext_button");
    CHECK(extension && extension->isVisible());
    CHECK(edit->isHidden() && bar->widgetForAction(actions.last())->isHidden());
    const QRect collapsed = bar->geometry();
    // A click expands it down over the central widget: no menu, the edit and the other buttons in rows below.
    click(extension, QPoint(3, 3));
    CHECK(!window.findChild<QMenu *>() || !window.findChild<QMenu *>()->isVisible());
    CHECK(bar->geometry().topLeft() == collapsed.topLeft() && bar->width() == collapsed.width());
    CHECK(bar->height() > collapsed.height() && extension->isDown());
    CHECK(edit->isVisible() && edit->y() >= collapsed.height() && edit->geometry().bottom() < bar->height());
    CHECK(edit->width() == 120 && edit->geometry().right() < bar->width());
    for (QAction *action : actions) {
        QWidget *button = bar->widgetForAction(action);
        CHECK(button->isVisible() && button->geometry().right() < bar->width() &&
              button->geometry().bottom() < bar->height());
    }
    CHECK(bar->widgetForAction(actions.last())->y() >= edit->y()); // in order, row after row
    CHECK(extension->geometry().bottom() < collapsed.height());    // it stays in the first row
    // Its buttons work; a second click collapses it.
    QList<QAction *> triggered;
    QObject::connect(bar, &QToolBar::actionTriggered, [&](QAction *a) { triggered << a; });
    click(bar->widgetForAction(actions.last()), QPoint(3, 3));
    CHECK(triggered == QList<QAction *>({actions.last()}));
    click(extension, QPoint(3, 3));
    CHECK(bar->geometry() == collapsed && !extension->isDown());
    CHECK(edit->isHidden() && bar->widgetForAction(actions.last())->isHidden());
    // It collapses when the mouse leaves it.
    click(extension, QPoint(3, 3));
    CHECK(bar->height() > collapsed.height());
    QEvent leave(QEvent::Leave);
    QCoreApplication::sendEvent(bar, &leave);
    idle(700);
    CHECK(bar->geometry() == collapsed && edit->isHidden());
    // And when the window changes its size.
    click(extension, QPoint(3, 3));
    CHECK(bar->height() > collapsed.height());
    window.resize(380, 300);
    settle(&window);
    CHECK(bar->height() == collapsed.height() && bar->width() == 380 && !extension->isDown());
    // At the bottom of the window it expands up.
    window.addToolBar(Qt::BottomToolBarArea, bar);
    window.resize(360, 300);
    settle(&window);
    const QRect low = bar->geometry();
    CHECK(low.bottom() == 299 && extension->isVisible());
    click(extension, QPoint(3, 3));
    CHECK(bar->geometry().bottom() == low.bottom() && bar->y() < low.y());
    CHECK(edit->isVisible() && edit->geometry().bottom() < bar->height() - low.height());
    CHECK(extension->y() >= bar->height() - low.height()); // the first row stays at the bottom
    click(extension, QPoint(3, 3));
    CHECK(bar->geometry() == low);
    (void)editAction;

    // Outside a main window, a tool bar whose widget did not fit expands; one of actions only opens the menu.
    QWidget top;
    top.resize(400, 300);
    QToolBar plain("Plain", &top);
    for (int i = 0; i < 3; ++i)
        plain.addAction(QString("Action %1").arg(i));
    auto *combo = new QComboBox;
    combo->addItem("One");
    combo->setFixedWidth(100);
    plain.addWidget(combo);
    top.show();
    settle(&top);
    plain.setGeometry(0, 0, plain.sizeHint().width() / 2, plain.sizeHint().height());
    settle(&top);
    auto *more = plain.findChild<QToolButton *>("qt_toolbar_ext_button");
    CHECK(more && more->isVisible() && combo->isHidden());
    const int thin = plain.height();
    click(more, QPoint(3, 3));
    CHECK(plain.height() > thin && combo->isVisible() && !top.findChild<QMenu *>());
    click(more, QPoint(3, 3));
    CHECK(plain.height() == thin && combo->isHidden());
}

void testMainWindow() {
    QMainWindow window;
    window.setGeometry(50, 50, 600, 400);
    CHECK(window.isWindow() && window.menuWidget() == nullptr && window.centralWidget() == nullptr);
    QMenuBar *menu = window.menuBar();
    CHECK(menu && window.menuBar() == menu && window.menuWidget() == menu && menu->parentWidget() == &window);
    menu->addMenu("&File");
    QStatusBar *status = window.statusBar();
    CHECK(status && window.statusBar() == status);
    auto *central = new QPlainTextEdit;
    window.setCentralWidget(central);
    CHECK(window.centralWidget() == central && central->parentWidget() == &window);
    QToolBar *tools = window.addToolBar("Tools");
    tools->addAction("Run");
    CHECK(window.toolBarArea(tools) == Qt::TopToolBarArea && tools->parentWidget() == &window);
    window.show();
    settle(&window);

    // From the top: menu bar, tool bar, central widget, status bar
    CHECK(menu->geometry().top() == 0 && menu->width() == 600);
    CHECK(tools->geometry().top() == menu->geometry().bottom() + 1);
    CHECK(central->geometry().top() == tools->geometry().bottom() + 1 && central->width() == 600);
    CHECK(status->geometry().bottom() == 399 && central->geometry().bottom() == status->geometry().top() - 1);

    // A second tool bar goes on the same line, or a new one after a break
    auto *second = new QToolBar("Second");
    second->addAction("Go");
    window.addToolBar(second);
    settle(&window);
    CHECK(second->geometry().top() == tools->geometry().top() && second->geometry().left() > tools->geometry().right());
    auto *third = new QToolBar("Third");
    third->addAction("Stop");
    window.addToolBarBreak();
    window.addToolBar(Qt::TopToolBarArea, third);
    settle(&window);
    CHECK(window.toolBarBreak(third) && !window.toolBarBreak(second));
    CHECK(third->geometry().top() == tools->geometry().bottom() + 1 &&
          central->geometry().top() > third->geometry().bottom());
    window.removeToolBarBreak(third);
    settle(&window);
    CHECK(third->geometry().top() == tools->geometry().top());

    // Side and bottom tool bars
    auto *side = new QToolBar("Side");
    side->addAction("A");
    side->addAction("B");
    window.addToolBar(Qt::LeftToolBarArea, side);
    auto *low = new QToolBar("Low");
    low->addAction("C");
    window.addToolBar(Qt::BottomToolBarArea, low);
    settle(&window);
    CHECK(side->orientation() == Qt::Vertical && window.toolBarArea(side) == Qt::LeftToolBarArea);
    CHECK(side->geometry().left() == 0 && central->geometry().left() == side->geometry().right() + 1);
    CHECK(low->geometry().bottom() == status->geometry().top() - 1 &&
          central->geometry().bottom() < low->geometry().top());
    auto *inserted = new QToolBar("Inserted");
    window.insertToolBar(side, inserted);
    CHECK(window.toolBarArea(inserted) == Qt::LeftToolBarArea && inserted->orientation() == Qt::Vertical);
    window.removeToolBar(inserted);
    CHECK(window.toolBarArea(inserted) == Qt::NoToolBarArea && inserted->isHidden());
    delete inserted;

    // Hiding a tool bar gives its room to the central widget
    const int centralTop = central->geometry().top();
    second->hide();
    third->hide();
    tools->toggleViewAction()->trigger();
    settle(&window);
    CHECK(central->geometry().top() < centralTop && central->geometry().top() == menu->geometry().bottom() + 1);
    tools->show();
    second->show();
    third->show();

    // The style of the tool buttons
    QStringList styles;
    QObject::connect(&window, &QMainWindow::toolButtonStyleChanged, [&](Qt::ToolButtonStyle) { styles << "changed"; });
    window.setToolButtonStyle(Qt::ToolButtonTextOnly);
    CHECK(window.toolButtonStyle() == Qt::ToolButtonTextOnly && tools->toolButtonStyle() == Qt::ToolButtonTextOnly &&
          styles.size() == 1);

    // Dock widgets: left and right between the top and bottom ones
    auto *left = new QDockWidget("Left");
    left->setWidget(new QLabel("left side"));
    auto *right = new QDockWidget("Right");
    right->setWidget(new QLabel("right side"));
    auto *bottom = new QDockWidget("Bottom");
    bottom->setWidget(new QLabel("bottom"));
    QList<int> locations;
    QObject::connect(left, &QDockWidget::dockLocationChanged, [&](Qt::DockWidgetArea a) { locations << a; });
    window.addDockWidget(Qt::LeftDockWidgetArea, left);
    window.addDockWidget(Qt::RightDockWidgetArea, right);
    window.addDockWidget(Qt::BottomDockWidgetArea, bottom, Qt::Horizontal);
    settle(&window);
    // A gap of the separator extent lies between a dock area and the centre, and between the docks of an area: the
    // user drags it to resize them.
    const int gap = window.style()->pixelMetric(QStyle::PM_DockWidgetSeparatorExtent, nullptr, &window);
    CHECK(gap == 6); // Fusion's, as in Qt
    CHECK(locations == QList<int>({Qt::LeftDockWidgetArea}) && left->parentWidget() == &window);
    CHECK(window.dockWidgetArea(left) == Qt::LeftDockWidgetArea &&
          window.dockWidgetArea(bottom) == Qt::BottomDockWidgetArea);
    CHECK(left->geometry().left() == side->geometry().right() + 1 &&
          central->geometry().left() == left->geometry().right() + 1 + gap);
    CHECK(window.isSeparator(QPoint(left->geometry().right() + 3, left->geometry().center().y())));
    CHECK(!window.isSeparator(left->geometry().center()) && !window.isSeparator(central->geometry().center()));
    CHECK(right->geometry().left() == central->geometry().right() + 1 + gap && right->geometry().right() == 599);
    CHECK(bottom->geometry().left() == side->geometry().right() + 1 && bottom->geometry().right() == 599 &&
          bottom->geometry().bottom() == low->geometry().top() - 1);
    CHECK(left->geometry().bottom() == bottom->geometry().top() - 1 - gap);
    // Two docks in one area share it
    auto *left2 = new QDockWidget("Left 2");
    window.addDockWidget(Qt::LeftDockWidgetArea, left2);
    settle(&window);
    CHECK(left2->geometry().top() == left->geometry().bottom() + 1 + gap &&
          left2->geometry().left() == left->geometry().left());
    // A dock area is no wider than the maximum width of its dock: the central widget takes the rest
    right->setWidget(new QLabel("a right side with a long text that wants a wide dock"));
    right->setMaximumWidth(60);
    settle(&window);
    CHECK(right->geometry().width() == 60 && central->geometry().right() == right->geometry().left() - 1 - gap);
    right->setMaximumWidth(QWIDGETSIZE_MAX);
    // Moving a dock to another area
    window.addDockWidget(Qt::TopDockWidgetArea, left2);
    settle(&window);
    CHECK(window.dockWidgetArea(left2) == Qt::TopDockWidgetArea && left2->geometry().width() == 600 - side->width());

    // The popup menu has the toggle view actions
    QMenu *popup = window.createPopupMenu();
    CHECK(popup && popup->actions().contains(left->toggleViewAction()) &&
          popup->actions().contains(tools->toggleViewAction()));
    delete popup;

    // Removing a dock widget hides it; restoring shows it
    window.removeDockWidget(left2);
    CHECK(window.dockWidgetArea(left2) == Qt::NoDockWidgetArea && left2->isHidden() &&
          !window.restoreDockWidget(left2));
    delete left2;
    left->hide();
    CHECK(window.restoreDockWidget(left) && !left->isHidden());

    // The size hint has room for all the parts
    const QSize hint = window.sizeHint();
    CHECK(hint.height() >= menu->sizeHint().height() + tools->sizeHint().height() + status->sizeHint().height() +
                               central->minimumSizeHint().height());
    CHECK(window.minimumSizeHint().width() <= hint.width());

    // Replacing and taking the central widget, the menu bar and the status bar
    QPointer<QWidget> oldCentral(central);
    window.setCentralWidget(new QLabel("new"));
    CHECK(oldCentral.isNull());
    QWidget *taken = window.takeCentralWidget();
    CHECK(taken && taken->parentWidget() == nullptr && window.centralWidget() == nullptr);
    delete taken;
    QPointer<QStatusBar> oldStatus(status);
    window.setStatusBar(nullptr);
    CHECK(oldStatus.isNull());
    QPointer<QMenuBar> oldMenu(menu);
    window.setMenuWidget(new QLabel("menu"));
    CHECK(oldMenu.isNull() && dynamic_cast<QLabel *>(window.menuWidget()));

    // Deleting a tool bar or a dock widget forgets it
    delete low;
    delete right;
    CHECK(window.toolBarArea(nullptr) == Qt::NoToolBarArea);
    settle(&window);
}

void testDockWidget() {
    QMainWindow window;
    window.setGeometry(100, 100, 500, 300);
    window.setCentralWidget(new QLabel("center"));
    auto *dock = new QDockWidget("Panel", &window);
    auto *content = new QLabel("content");
    dock->setWidget(content);
    window.addDockWidget(Qt::RightDockWidgetArea, dock);
    window.show();
    settle(&window);

    CHECK(dock->widget() == content && content->parentWidget() == dock && dock->windowTitle() == QString("Panel"));
    CHECK(dock->features() ==
          (QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable));
    CHECK(dock->allowedAreas() == Qt::AllDockWidgetAreas && dock->isAreaAllowed(Qt::TopDockWidgetArea) &&
          !dock->isFloating());
    CHECK(content->geometry().top() > 10 && content->geometry().left() >= 0);

    // The title bar has a close and a float button
    auto *closeButton = dock->findChild<QToolButton *>(QStringLiteral("qt_dockwidget_closebutton"));
    auto *floatButton = dock->findChild<QToolButton *>(QStringLiteral("qt_dockwidget_floatbutton"));
    CHECK(closeButton && floatButton && !closeButton->isHidden() && !floatButton->isHidden());

    // Closing hides it and unchecks its toggle view action
    QList<int> visibility;
    QObject::connect(dock, &QDockWidget::visibilityChanged, [&](bool v) { visibility << (v ? 1 : 0); });
    closeButton->click();
    CHECK(dock->isHidden() && !dock->toggleViewAction()->isChecked() && visibility == QList<int>({0}));
    dock->toggleViewAction()->trigger();
    CHECK(!dock->isHidden() && visibility.last() == 1);

    // Floating: a window of its own with the main window as its parent
    QList<int> topLevel;
    QObject::connect(dock, &QDockWidget::topLevelChanged, [&](bool t) { topLevel << (t ? 1 : 0); });
    const QRect docked = dock->geometry();
    floatButton->click();
    settle(dock);
    CHECK(dock->isFloating() && dock->isWindow() && dock->parentWidget() == &window && topLevel == QList<int>({1}));
    CHECK(dock->isVisible() && dock->windowHandle() &&
          dock->windowHandle()->transientParent() == window.windowHandle());
    CHECK(dock->size() == docked.size());
    CHECK(window.centralWidget()->width() == 500); // the room goes to the central widget
    dock->setFloating(false);
    settle(&window);
    CHECK(!dock->isFloating() && !dock->isWindow() && topLevel.last() == 0 && dock->geometry().right() == 499);

    // Double-clicking the title bar floats and docks it
    mouse(dock, QEvent::MouseButtonDblClick, QPoint(10, 5), Qt::LeftButton, Qt::LeftButton);
    CHECK(dock->isFloating());
    mouse(dock, QEvent::MouseButtonDblClick, QPoint(10, 5), Qt::LeftButton, Qt::LeftButton);
    CHECK(!dock->isFloating());

    // Features choose the buttons
    QList<int> features;
    QObject::connect(dock, &QDockWidget::featuresChanged,
                     [&](QDockWidget::DockWidgetFeatures f) { features << static_cast<int>(f); });
    dock->setFeatures(QDockWidget::NoDockWidgetFeatures);
    CHECK(closeButton->isHidden() && floatButton->isHidden() && features.size() == 1);
    dock->close(); // not closable: a child is hidden all the same by close()
    dock->show();
    mouse(dock, QEvent::MouseButtonDblClick, QPoint(10, 5), Qt::LeftButton, Qt::LeftButton);
    CHECK(!dock->isFloating());
    dock->setFeatures(QDockWidget::DockWidgetFeatureMask);

    // A widget can replace the title bar; with Fusion a docked dock widget has no frame
    auto *title = new QLabel("Custom");
    dock->setTitleBarWidget(title);
    settle(&window);
    CHECK(dock->titleBarWidget() == title && title->parentWidget() == dock && closeButton->isHidden() &&
          title->geometry().top() == 0 && content->geometry().top() == title->geometry().bottom() + 1);
    dock->setTitleBarWidget(nullptr);
    CHECK(!closeButton->isHidden());

    QList<int> areas;
    QObject::connect(dock, &QDockWidget::allowedAreasChanged,
                     [&](Qt::DockWidgetAreas a) { areas << static_cast<int>(a); });
    dock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    CHECK(!dock->isAreaAllowed(Qt::TopDockWidgetArea) && areas.size() == 1);

    // A floating dock widget added to a main window is docked
    dock->setFloating(true);
    window.addDockWidget(Qt::LeftDockWidgetArea, dock);
    CHECK(!dock->isFloating() && window.dockWidgetArea(dock) == Qt::LeftDockWidgetArea);

    // Replacing the widget hides the old one
    auto *other = new QLabel("other");
    dock->setWidget(other);
    CHECK(dock->widget() == other && content->isHidden());
}

// Laying out tabbed dock widgets shows their tab bar, which is shown already: that must not ask for another layout,
// or the window lays itself out and repaints without end (ntdesigner took half a core doing nothing).
void testDockLayoutSettles() {
    class Counter : public QObject {
    public:
        int layouts = 0;
        bool eventFilter(QObject *, QEvent *e) override {
            if (e->type() == QEvent::LayoutRequest)
                ++layouts;
            return false;
        }
    };
    QMainWindow window;
    window.setCentralWidget(new QWidget);
    auto *first = new QDockWidget(QStringLiteral("First"), &window);
    first->setWidget(new QWidget);
    auto *second = new QDockWidget(QStringLiteral("Second"), &window);
    second->setWidget(new QWidget);
    window.addDockWidget(Qt::RightDockWidgetArea, first);
    window.tabifyDockWidget(first, second);
    window.resize(400, 300);
    window.show();
    settle(&window);
    Counter counter;
    window.installEventFilter(&counter);
    for (int i = 0; i < 5; ++i)
        settle(&window);
    CHECK(counter.layouts == 0);

    // Showing a shown widget, or hiding a hidden one, leaves the layout of its parent alone.
    QWidget parent;
    auto *layout = new QVBoxLayout(&parent);
    auto *child = new QLabel(QStringLiteral("child"));
    layout->addWidget(child);
    parent.show();
    settle(&parent);
    Counter parentCounter;
    parent.installEventFilter(&parentCounter);
    child->show();
    settle(&parent);
    CHECK(parentCounter.layouts == 0);
    child->hide();
    settle(&parent);
    CHECK(parentCounter.layouts == 1 && child->isHidden());
    child->hide();
    settle(&parent);
    CHECK(parentCounter.layouts == 1);
    child->show();
    settle(&parent);
    CHECK(parentCounter.layouts == 2 && child->isVisible());
}

void testSizeGrip() {
    QWidget window;
    window.setGeometry(10, 10, 200, 150);
    window.setMinimumSize(120, 100);
    auto *grip = new QSizeGrip(&window);
    grip->setGeometry(window.width() - 13, window.height() - 13, 13, 13);
    window.show();
    settle(&window);
    CHECK(grip->sizeHint() == QSize(13, 13));

    // Dragging the grip resizes the window
    mouse(grip, QEvent::MouseButtonPress, QPoint(5, 5), Qt::LeftButton, Qt::LeftButton);
    const QPoint start = grip->mapTo(&window, QPoint(5, 5));
    QWindow *win = window.windowHandle();
    const auto moveTo = [&](QPoint inWindow) {
        QWindowSystemInterface::handleMouseEvent(win, QPointF(inWindow), QPointF(inWindow + window.pos()),
                                                 Qt::LeftButton, Qt::NoButton, QEvent::MouseMove, Qt::NoModifier);
    };
    moveTo(start + QPoint(30, 20));
    settle(&window);
    CHECK(window.size() == QSize(230, 170));
    // ... not below the minimum size
    moveTo(start + QPoint(-500, -500));
    settle(&window);
    CHECK(window.size() == QSize(120, 100));
    QWindowSystemInterface::handleMouseEvent(win, QPointF(start), QPointF(start + window.pos()), Qt::NoButton,
                                             Qt::LeftButton, QEvent::MouseButtonRelease, Qt::NoModifier);
}

// Counts the events of one type and can stop them.
class Filter : public QObject {
public:
    QEvent::Type type;
    bool stop = false;
    int seen = 0;
    explicit Filter(QEvent::Type t) : type(t) {}
    bool eventFilter(QObject *watched, QEvent *event) override {
        (void)watched;
        if (event->type() != type)
            return false;
        ++seen;
        return stop;
    }
};

QImage grab(QWidget *w) {
    settle(w->window());
    return QOffscreenBackingStore::imageOf(w->window()->windowHandle());
}

void testEventFiltersAndPixmaps() {
    // Event filters see the events first and can stop them
    QWidget top;
    auto *button = new QToolButton(&top);
    button->setText("B");
    button->setGeometry(0, 0, 40, 30);
    int clicks = 0;
    QObject::connect(button, &QToolButton::clicked, [&] { ++clicks; });
    top.resize(100, 60);
    top.show();
    settle(&top);
    Filter filter(QEvent::MouseButtonPress);
    button->installEventFilter(&filter);
    click(button, QPoint(5, 5));
    CHECK(filter.seen == 1 && clicks == 1);
    filter.stop = true;
    click(button, QPoint(5, 5));
    CHECK(filter.seen == 2 && clicks == 1);
    button->removeEventFilter(&filter);
    click(button, QPoint(5, 5));
    CHECK(filter.seen == 2 && clicks == 2);
    {
        Filter appFilter(QEvent::MouseButtonPress); // on the application: all objects
        qApp->installEventFilter(&appFilter);
        click(button, QPoint(5, 5));
        CHECK(appFilter.seen >= 1); // the window and the button
    } // a deleted filter is forgotten
    click(button, QPoint(5, 5));
    CHECK(clicks == 4);

    // A pixmap is painted on and shown by a label
    QPixmap pixmap(20, 10);
    CHECK(!pixmap.isNull() && pixmap.size() == QSize(20, 10) && pixmap.depth() == 32 && QPixmap().isNull());
    pixmap.fill(Qt::red);
    {
        QPainter painter(&pixmap);
        painter.fillRect(QRect(10, 0, 10, 10), Qt::blue);
    }
    QImage image = pixmap.toImage();
    CHECK(image.pixel(2, 2) == QColor(Qt::red).rgb() && image.pixel(15, 5) == QColor(Qt::blue).rgb());
    QPixmap shared = pixmap; // copies share until painted
    {
        QPainter painter(&shared);
        painter.fillRect(shared.rect(), Qt::green);
    }
    CHECK(pixmap.toImage().pixel(2, 2) == QColor(Qt::red).rgb() &&
          shared.toImage().pixel(2, 2) == QColor(Qt::green).rgb());
    CHECK(pixmap.copy(QRect(10, 0, 5, 5)).toImage().pixel(0, 0) == QColor(Qt::blue).rgb());
    CHECK(QPixmap::fromImage(image).size() == QSize(20, 10));
    auto *label = new QLabel("text", &top);
    label->setPixmap(pixmap);
    CHECK(label->text().isEmpty() && label->pixmap().size() == QSize(20, 10) && label->sizeHint() == QSize(20, 10));
    label->setGeometry(50, 10, 20, 10);
    label->show();
    QImage shown = grab(&top);
    CHECK(shown.pixel(52, 12) == QColor(Qt::red).rgb() && shown.pixel(65, 15) == QColor(Qt::blue).rgb());
    label->setScaledContents(true);
    CHECK(label->hasScaledContents());
    label->setText("again");
    CHECK(label->pixmap().isNull());
}

void testSmallDisplayWidgets() {
    // The splash screen: a frameless window in the middle of the screen
    QPixmap picture(120, 60);
    picture.fill(Qt::darkCyan);
    QSplashScreen splash(picture);
    CHECK(splash.isWindow() && splash.windowType() == Qt::SplashScreen && splash.size() == QSize(120, 60));
    CHECK(splash.windowFlags().testFlag(Qt::FramelessWindowHint) && splash.pixmap().size() == QSize(120, 60));
    splash.show();
    settle(&splash);
    QStringList messages;
    QObject::connect(&splash, &QSplashScreen::messageChanged, [&](const QString &m) { messages << m; });
    splash.showMessage("Loading", Qt::AlignBottom | Qt::AlignHCenter, Qt::white);
    CHECK(splash.message() == QString("Loading") && messages == QStringList({"Loading"}));
    splash.clearMessage();
    CHECK(splash.message().isEmpty());
    QWidget main;
    splash.finish(&main);
    CHECK(splash.isVisible()); // waits for the window
    main.show();
    CHECK(!splash.isVisible());

    // A rubber band and a focus frame let the mouse through
    QWidget canvas;
    canvas.resize(200, 150);
    auto *target = new QToolButton(&canvas);
    target->setGeometry(20, 20, 60, 30);
    int clicks = 0;
    QObject::connect(target, &QToolButton::clicked, [&] { ++clicks; });
    QRubberBand band(QRubberBand::Rectangle, &canvas);
    CHECK(band.shape() == QRubberBand::Rectangle && band.isHidden());
    band.setGeometry(10, 10, 100, 60);
    band.show();
    canvas.show();
    settle(&canvas);
    click(target, QPoint(5, 5));
    CHECK(clicks == 1);
    const QImage withBand = grab(&canvas);
    CHECK(withBand.pixel(10, 10) == canvas.palette().color(QPalette::Highlight).rgb());
    band.hide();

    QFocusFrame frame(&canvas);
    frame.setWidget(target);
    CHECK(frame.widget() == target && frame.geometry() == QRect(18, 18, 64, 34) && !frame.isHidden());
    target->move(40, 50);
    CHECK(frame.geometry() == QRect(38, 48, 64, 34));
    target->hide();
    CHECK(frame.isHidden());
    target->show();
    CHECK(!frame.isHidden());
    click(target, QPoint(1, 1));
    CHECK(clicks == 2);
    frame.setWidget(nullptr);
    CHECK(frame.isHidden());

    // A widget action puts its widget in a tool bar
    QToolBar bar;
    auto *action = new QWidgetAction(&bar);
    auto *slider = new QSlider(Qt::Horizontal);
    action->setDefaultWidget(slider);
    CHECK(action->defaultWidget() == slider);
    bar.addAction(action);
    CHECK(bar.widgetForAction(action) == slider && slider->parentWidget() == &bar);
    QToolBar other;
    other.addAction(action); // the default widget is in use
    CHECK(dynamic_cast<QToolButton *>(other.widgetForAction(action)) != nullptr);
    // The buttons of a tool bar, its extension button too, take no keyboard focus, as in Qt.
    CHECK(other.widgetForAction(action)->focusPolicy() == Qt::NoFocus);
    auto *extension = other.findChild<QToolButton *>(QStringLiteral("qt_toolbar_ext_button"));
    CHECK(extension && extension->focusPolicy() == Qt::NoFocus);
    QDockWidget focusDock(QStringLiteral("Dock"));
    for (const char *name : {"qt_dockwidget_closebutton", "qt_dockwidget_floatbutton"}) {
        auto *b = focusDock.findChild<QToolButton *>(QString::fromLatin1(name));
        CHECK(b && b->focusPolicy() == Qt::NoFocus);
    }
    bar.removeAction(action);
    CHECK(slider->parentWidget() == nullptr && action->defaultWidget() == slider);
    class MakingAction : public QWidgetAction {
    public:
        using QWidgetAction::QWidgetAction;
        int made = 0;
        int deleted = 0;
        QList<QWidget *> created() const { return createdWidgets(); }

    protected:
        QWidget *createWidget(QWidget *parent) override {
            ++made;
            return new QLabel("made", parent);
        }
        void deleteWidget(QWidget *widget) override {
            ++deleted;
            delete widget;
        }
    };
    MakingAction making(nullptr);
    bar.addAction(&making);
    other.addAction(&making);
    CHECK(making.made == 2 && making.created().size() == 2 && dynamic_cast<QLabel *>(bar.widgetForAction(&making)));
    bar.removeAction(&making);
    CHECK(making.deleted == 1 && making.created().size() == 1);
    other.removeAction(&making);
    other.removeAction(action);
}

void testTextBrowser() {
    QTemporaryDir temp;
    const QString root = temp.path();
    QDir(root).mkdir("help");
    const auto write = [&](const QString &name, const char *text) {
        QFile file(root + "/" + name);
        file.open(QIODevice::WriteOnly);
        file.write(text);
    };
    write("help/index.txt", "Index");
    write("help/page.txt", "Page");
    write("other.txt", "Other");

    QTextBrowser browser;
    CHECK(browser.isReadOnly() && browser.source().isEmpty() && !browser.isBackwardAvailable());
    QList<int> back, forward;
    QList<QUrl> sources;
    QObject::connect(&browser, &QTextBrowser::backwardAvailable, [&](bool b) { back << (b ? 1 : 0); });
    QObject::connect(&browser, &QTextBrowser::forwardAvailable, [&](bool f) { forward << (f ? 1 : 0); });
    QObject::connect(&browser, &QTextBrowser::sourceChanged, [&](const QUrl &u) { sources << u; });
    browser.setSearchPaths({root});
    browser.setSource(QUrl::fromLocalFile(root + "/help/index.txt"));
    CHECK(browser.toPlainText() == QString("Index") && sources.size() == 1);
    browser.setSource(QUrl("page.txt")); // next to the current source
    CHECK(browser.toPlainText() == QString("Page") && browser.isBackwardAvailable() && back == QList<int>({1}));
    browser.setSource(QUrl("other.txt")); // in the search paths
    CHECK(browser.toPlainText() == QString("Other") && browser.backwardHistoryCount() == 2);
    CHECK(browser.historyTitle(-1) == QString("page.txt") && browser.historyUrl(0) == QUrl("other.txt"));
    browser.backward();
    CHECK(browser.toPlainText() == QString("Page") && browser.isForwardAvailable() && forward == QList<int>({1}));
    browser.backward();
    CHECK(browser.toPlainText() == QString("Index") && !browser.isBackwardAvailable());
    browser.forward();
    CHECK(browser.toPlainText() == QString("Page") && browser.forwardHistoryCount() == 1);
    browser.setSource(QUrl("missing.txt"));
    CHECK(browser.toPlainText().isEmpty() && !browser.isForwardAvailable());
    browser.home();
    CHECK(browser.toPlainText() == QString("Index"));
    write("help/index.txt", "Changed");
    browser.reload();
    CHECK(browser.toPlainText() == QString("Changed"));
    browser.clearHistory();
    CHECK(!browser.isBackwardAvailable() && !browser.isForwardAvailable() && browser.backwardHistoryCount() == 0);
}

void testMdiArea() {
    QMdiArea area;
    area.resize(600, 400);
    area.show();
    settle(&area);
    QList<QMdiSubWindow *> activated;
    QObject::connect(&area, &QMdiArea::subWindowActivated, [&](QMdiSubWindow *w) { activated << w; });

    auto *edit = new QLabel("first");
    edit->setWindowTitle("First");
    QMdiSubWindow *first = area.addSubWindow(edit);
    first->show();
    QMdiSubWindow *second = area.addSubWindow(new QLabel("second"));
    second->setWindowTitle("Second");
    second->show();
    settle(&area);
    CHECK(first->widget() == edit && first->windowTitle() == QString("First") && first->mdiArea() == &area);
    CHECK(area.subWindowList() == QList<QMdiSubWindow *>({first, second}));
    CHECK(area.activeSubWindow() == first && activated == QList<QMdiSubWindow *>({first}));
    edit->setWindowTitle("Renamed"); // the title follows the widget
    CHECK(first->windowTitle() == QString("Renamed"));

    // Activating and the orders
    area.setActiveSubWindow(second);
    CHECK(area.activeSubWindow() == second && second->windowState().testFlag(Qt::WindowActive) &&
          !first->windowState().testFlag(Qt::WindowActive));
    CHECK(area.subWindowList(QMdiArea::StackingOrder).last() == second);
    CHECK(area.subWindowList(QMdiArea::ActivationHistoryOrder) == QList<QMdiSubWindow *>({first, second}));
    area.activateNextSubWindow();
    CHECK(area.activeSubWindow() == first);
    area.activatePreviousSubWindow();
    CHECK(area.activeSubWindow() == second);
    click(first, QPoint(first->width() / 2, 8)); // a press on the title bar
    CHECK(area.activeSubWindow() == first);

    // Moving by the title bar and resizing by an edge
    const QRect before = first->geometry();
    mouse(first, QEvent::MouseButtonPress, QPoint(30, 8), Qt::LeftButton, Qt::LeftButton);
    mouse(first, QEvent::MouseMove, QPoint(80, 48), Qt::NoButton, Qt::LeftButton);
    mouse(first, QEvent::MouseButtonRelease, QPoint(80, 48), Qt::LeftButton, Qt::NoButton);
    CHECK(first->geometry() == before.translated(50, 40));
    const QRect moved = first->geometry();
    const QPoint edge(first->width() - 2, first->height() / 2);
    mouse(first, QEvent::MouseButtonPress, edge, Qt::LeftButton, Qt::LeftButton);
    mouse(first, QEvent::MouseMove, edge + QPoint(30, 0), Qt::NoButton, Qt::LeftButton);
    mouse(first, QEvent::MouseButtonRelease, edge + QPoint(30, 0), Qt::LeftButton, Qt::NoButton);
    CHECK(first->geometry() == moved.adjusted(0, 0, 30, 0));

    // States
    QList<int> states;
    QObject::connect(first, &QMdiSubWindow::windowStateChanged,
                     [&](Qt::WindowStates, Qt::WindowStates n) { states << static_cast<int>(n); });
    first->showMaximized();
    CHECK(first->isMaximized() && first->geometry() == area.viewport()->rect() && !states.isEmpty());
    area.resize(500, 300);
    settle(&area);
    CHECK(first->geometry() == area.viewport()->rect()); // follows the area
    first->showNormal();
    CHECK(!first->isMaximized() && first->geometry() == moved.adjusted(0, 0, 30, 0));
    first->showMinimized();
    CHECK(first->isMinimized() && edit->isHidden() && first->height() < 40);
    first->showNormal();
    CHECK(!edit->isHidden());
    mouse(first, QEvent::MouseButtonDblClick, QPoint(30, 8), Qt::LeftButton, Qt::LeftButton);
    CHECK(first->isMaximized());
    first->showNormal();

    // Tile and cascade
    area.tileSubWindows();
    CHECK(first->geometry().intersected(second->geometry()).isEmpty() && first->width() + second->width() <= 500);
    area.cascadeSubWindows();
    CHECK(second->pos().x() > first->pos().x() && second->pos().y() > first->pos().y());

    // The tabbed view
    area.setViewMode(QMdiArea::TabbedView);
    settle(&area);
    QTabBar *tabs = area.findChild<QTabBar *>();
    CHECK(tabs && tabs->count() == 2 && tabs->tabText(0) == QString("Renamed"));
    QMdiSubWindow *active = area.activeSubWindow();
    CHECK(active->geometry() == area.viewport()->rect() && (active == first ? second : first)->isHidden());
    tabs->setCurrentIndex(tabs->currentIndex() == 0 ? 1 : 0);
    CHECK(area.activeSubWindow() != active);
    area.setTabsClosable(true);
    area.setTabsMovable(true);
    CHECK(area.tabsClosable() && area.tabsMovable());
    area.setViewMode(QMdiArea::SubWindowView);
    CHECK(!first->isHidden() && !second->isHidden() && tabs->isHidden());

    // Closing: the widget may refuse
    class Stubborn : public QLabel {
    public:
        bool refuse = true;
        using QLabel::QLabel;

    protected:
        void closeEvent(QCloseEvent *event) override {
            if (refuse)
                event->ignore();
            else
                event->accept();
        }
    };
    auto *stubborn = new Stubborn("stubborn");
    QMdiSubWindow *third = area.addSubWindow(stubborn);
    third->show();
    area.setActiveSubWindow(third);
    area.closeActiveSubWindow();
    CHECK(area.subWindowList().contains(third) && third->isVisible());
    stubborn->refuse = false;
    QPointer<QMdiSubWindow> thirdGuard(third);
    area.closeActiveSubWindow();
    CHECK(!area.subWindowList().contains(third) && area.activeSubWindow() != third);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    CHECK(thirdGuard.isNull());

    // Removing
    area.removeSubWindow(second);
    CHECK(second->parentWidget() == nullptr && !area.subWindowList().contains(second));
    delete second;
    QWidget *taken = first->widget();
    area.removeSubWindow(taken);
    CHECK(first->widget() == nullptr && taken->parentWidget() == nullptr);
    delete taken;
    area.closeAllSubWindows();
    CHECK(area.subWindowList().isEmpty() && area.activeSubWindow() == nullptr);
    area.setBackground(QBrush(Qt::darkBlue));
    CHECK(area.background().color() == QColor(Qt::darkBlue));
}
} // namespace

// The corners: by default the top and bottom dock areas span the width; a corner given to a side area lets that area
// run into it, and the area above or below it starts beside it.
static void testDockCorners() {
    QMainWindow window;
    window.setCentralWidget(new QLabel(QStringLiteral("central")));
    auto *top = new QDockWidget(QStringLiteral("Top"));
    auto *bottom = new QDockWidget(QStringLiteral("Bottom"));
    auto *left = new QDockWidget(QStringLiteral("Left"));
    auto *right = new QDockWidget(QStringLiteral("Right"));
    for (QDockWidget *d : {top, bottom, left, right})
        d->setWidget(new QLabel(d->windowTitle()));
    window.addDockWidget(Qt::TopDockWidgetArea, top);
    window.addDockWidget(Qt::BottomDockWidgetArea, bottom);
    window.addDockWidget(Qt::LeftDockWidgetArea, left);
    window.addDockWidget(Qt::RightDockWidgetArea, right);
    window.resize(800, 600);
    window.show();
    QCoreApplication::processEvents();
    const int gap = window.style()->pixelMetric(QStyle::PM_DockWidgetSeparatorExtent, nullptr, &window);
    CHECK(top->x() == 0 && top->width() == 800);
    CHECK(bottom->x() == 0 && bottom->width() == 800);
    CHECK(left->y() == top->geometry().bottom() + 1 + gap && left->geometry().bottom() + 1 + gap == bottom->y());

    window.setCorner(Qt::TopLeftCorner, Qt::LeftDockWidgetArea);
    window.setCorner(Qt::BottomLeftCorner, Qt::LeftDockWidgetArea);
    window.setCorner(Qt::TopRightCorner, Qt::RightDockWidgetArea);
    window.resize(801, 600); // lays the window out again
    QCoreApplication::processEvents();
    CHECK(left->y() == 0 && left->geometry().bottom() == window.height() - 1);
    CHECK(top->x() == left->geometry().right() + 1 + gap && top->geometry().right() + 1 + gap == right->x());
    CHECK(bottom->x() == left->geometry().right() + 1 + gap && bottom->geometry().right() == window.width() - 1);
    CHECK(right->y() == 0 && right->geometry().bottom() + 1 + gap == bottom->y());
    QWidget *central = window.centralWidget();
    CHECK(central->x() == left->geometry().right() + 1 + gap && central->geometry().right() + 1 + gap == right->x());
    CHECK(central->y() == top->geometry().bottom() + 1 + gap && central->geometry().bottom() + 1 + gap == bottom->y());
}

// Dragging the separators: the edge of an area makes it wider, the line between two docks of an area moves.
static void testDockSeparators() {
    QMainWindow window;
    window.setCentralWidget(new QLabel(QStringLiteral("central")));
    auto *upper = new QDockWidget(QStringLiteral("Upper"));
    auto *lower = new QDockWidget(QStringLiteral("Lower"));
    upper->setObjectName(QStringLiteral("upper"));
    lower->setObjectName(QStringLiteral("lower"));
    upper->setWidget(new QLabel(QStringLiteral("upper")));
    lower->setWidget(new QLabel(QStringLiteral("lower")));
    window.addDockWidget(Qt::RightDockWidgetArea, upper);
    window.addDockWidget(Qt::RightDockWidgetArea, lower);
    window.resize(800, 600);
    window.show();
    QCoreApplication::processEvents();
    const auto send = [&](QEvent::Type type, QPoint at, Qt::MouseButtons buttons) {
        QMouseEvent e(type, QPointF(at), QPointF(window.mapToGlobal(at)),
                      type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, buttons, Qt::NoModifier);
        QCoreApplication::sendEvent(&window, &e);
    };
    // The edge between the right area and the centre: dragged 100 px to the left, the area is 100 px wider.
    const int width = upper->width();
    const QPoint edge(upper->x() - 3, upper->geometry().center().y());
    CHECK(window.isSeparator(edge));
    send(QEvent::MouseMove, edge, Qt::NoButton);
    CHECK(window.cursor().shape() == Qt::SplitHCursor);
    send(QEvent::MouseButtonPress, edge, Qt::LeftButton);
    send(QEvent::MouseMove, edge - QPoint(100, 0), Qt::LeftButton);
    send(QEvent::MouseButtonRelease, edge - QPoint(100, 0), Qt::NoButton);
    CHECK(upper->width() == width + 100 && lower->width() == width + 100);
    CHECK(window.centralWidget()->geometry().right() + 7 == upper->x());
    // The line between the two docks: dragged 80 px down, the upper one is 80 px taller and the lower one shorter.
    const int upperHeight = upper->height();
    const int lowerHeight = lower->height();
    const QPoint between(upper->geometry().center().x(), upper->geometry().bottom() + 3);
    CHECK(window.isSeparator(between));
    send(QEvent::MouseMove, between, Qt::NoButton);
    CHECK(window.cursor().shape() == Qt::SplitVCursor);
    send(QEvent::MouseButtonPress, between, Qt::LeftButton);
    send(QEvent::MouseMove, between + QPoint(0, 80), Qt::LeftButton);
    send(QEvent::MouseButtonRelease, between + QPoint(0, 80), Qt::NoButton);
    CHECK(upper->height() == upperHeight + 80 && lower->height() == lowerHeight - 80);
    // The sizes are in the state: another window of the same docks gets them back.
    const QByteArray state = window.saveState(1);
    QMainWindow other;
    other.setCentralWidget(new QLabel(QStringLiteral("central")));
    auto *upper2 = new QDockWidget(QStringLiteral("Upper"));
    auto *lower2 = new QDockWidget(QStringLiteral("Lower"));
    upper2->setObjectName(QStringLiteral("upper"));
    lower2->setObjectName(QStringLiteral("lower"));
    upper2->setWidget(new QLabel(QStringLiteral("upper")));
    lower2->setWidget(new QLabel(QStringLiteral("lower")));
    other.addDockWidget(Qt::RightDockWidgetArea, upper2);
    other.addDockWidget(Qt::RightDockWidgetArea, lower2);
    other.resize(800, 600);
    other.show();
    QCoreApplication::processEvents();
    CHECK(upper2->height() == lower2->height() && upper2->width() == width);
    CHECK(other.restoreState(state, 1));
    QCoreApplication::processEvents();
    CHECK(upper2->width() == width + 100 && upper2->height() == upper->height() && lower2->height() == lower->height());
    // A state saved before the shares were in it is still read.
    const QByteArray older = state.left(state.size() - 4 - 2 * 8);
    CHECK(other.restoreState(older, 1));
    // The split is kept, in proportion, when the window grows.
    window.resize(800, 900);
    QCoreApplication::processEvents();
    CHECK(upper->height() > lower->height());
}

// Tool bars and dock widgets with Fusion look as in Qt 6 on Linux: the sizes and colours here were read from pictures
// of a program built against Qt, offscreen, in Fusion's light palette.
static void testFusionToolBarAndDock() {
    std::unique_ptr<QStyle> fusion(QStyleFactory::create(QStringLiteral("Fusion")));
    QPalette palette = fusion->standardPalette();
    palette.setColor(QPalette::Window, QColor(0xef, 0xef, 0xef));
    QMainWindow window;
    window.setStyle(fusion.get());
    window.setPalette(palette);
    QPixmap red(16, 16);
    red.fill(Qt::red);
    QToolBar *first = window.addToolBar(QStringLiteral("First"));
    first->addAction(QIcon(red), QStringLiteral("One"));
    QToolBar *second = window.addToolBar(QStringLiteral("Second"));
    second->addAction(QIcon(red), QStringLiteral("Two"));
    auto *right = new QToolBar(QStringLiteral("Right"));
    right->addAction(QIcon(red), QStringLiteral("Three"));
    window.addToolBar(Qt::RightToolBarArea, right);
    auto *dock = new QDockWidget(QStringLiteral("Context"), &window);
    dock->setWidget(new QWidget);
    window.addDockWidget(Qt::LeftDockWidgetArea, dock);
    window.setCentralWidget(new QWidget);
    window.resize(400, 300);
    window.resizeDocks({dock}, {150}, Qt::Horizontal);
    for (QWidget *widget : window.findChildren<QWidget *>())
        widget->setStyle(fusion.get());
    window.show();
    settle(&window);

    // A bar is 4 pixels around its buttons and has the grip of 9 before them; the last bar of a line takes the rest.
    const auto buttonOf = [](QToolBar *bar) { return bar->widgetForAction(bar->actions().first()); };
    CHECK(first->geometry() == QRect(0, 0, 49, 39) && second->geometry() == QRect(49, 0, 351, 39));
    CHECK(buttonOf(first)->geometry() == QRect(13, 4, 32, 31) && buttonOf(second)->geometry() == QRect(13, 4, 32, 31));
    CHECK(right->width() == 40 && right->height() == 261 && buttonOf(right)->geometry() == QRect(4, 13, 32, 31));
    first->setMovable(false);
    settle(&window);
    CHECK(buttonOf(first)->geometry() == QRect(4, 4, 32, 31));
    first->setMovable(true);
    settle(&window);

    // A gradient a little lighter than the window to the window, a light first row, a dark and a light last two; the
    // grip's dots are a dark pixel with a light edge.
    const QImage bar = second->grab().toImage();
    const auto grey = [&bar](int x, int y) { return qRed(bar.pixel(x, y)); };
    const auto near = [](int value, int expected) { return std::abs(value - expected) <= 2; };
    CHECK(near(grey(200, 0), 0xfa) && near(grey(200, 1), 0xf8) && near(grey(200, 36), 0xef) &&
          near(grey(200, 37), 0xb7) && near(grey(200, 38), 0xf5));
    CHECK(near(grey(5, 11), 0xbe) && near(grey(6, 11), 0xf9) && near(grey(5, 12), 0xf9) && near(grey(4, 11), 0xf6) &&
          near(grey(5, 26), 0xbd) && near(grey(5, 29), 0xf1));
    const QImage column = right->grab().toImage();
    CHECK(near(qRed(column.pixel(0, 100)), 0xbe) && near(qRed(column.pixel(1, 100)), 0xfa) &&
          near(qRed(column.pixel(39, 100)), 0xef));

    // The dock widget has no frame while docked, a title a pixel above and below its text, and buttons of 18 by 14 with
    // the style's framed icons a pixel apart and from the right.
    auto *closeButton = dock->findChild<QToolButton *>(QStringLiteral("qt_dockwidget_closebutton"));
    auto *floatButton = dock->findChild<QToolButton *>(QStringLiteral("qt_dockwidget_floatbutton"));
    const int title = std::max(dock->fontMetrics().height(), 14) + 2;
    CHECK(closeButton && floatButton && closeButton->text().isEmpty() && !closeButton->icon().isNull());
    CHECK(closeButton->geometry() == QRect(131, (title - 15) / 2, 18, 14) &&
          floatButton->geometry() == QRect(112, (title - 15) / 2, 18, 14));
    CHECK(dock->widget()->geometry() == QRect(0, title, 150, dock->height() - title));
    // The dock widget leaves its background to the window.
    const QImage buttons = window.grab(QRect(dock->pos() + QPoint(112, (title - 15) / 2), QSize(37, 14))).toImage();
    CHECK(near(qRed(buttons.pixel(4, 2)), 0xe3) && near(qRed(buttons.pixel(5, 2)), 0xba) &&
          near(qRed(buttons.pixel(5, 3)), 0xbf) && near(qRed(buttons.pixel(26, 5)), 0x6c));

    // The icons themselves: one colour at Qt's opacities, at 10 and at 20 pixels.
    const QImage close = fusion->standardIcon(QStyle::SP_DockWidgetCloseButton).pixmap(10, 10).toImage();
    const QImage close2x = fusion->standardIcon(QStyle::SP_TitleBarCloseButton).pixmap(20, 20).toImage();
    const QImage restore = fusion->standardIcon(QStyle::SP_TitleBarNormalButton).pixmap(10, 10).toImage();
    CHECK(close.size() == QSize(10, 10) && qAlpha(close.pixel(0, 0)) == 25 && qAlpha(close.pixel(1, 0)) == 102 &&
          qAlpha(close.pixel(3, 3)) == 255 && qAlpha(close.pixel(4, 2)) == 0 && qRed(close.pixel(3, 3)) == 108);
    CHECK(close2x.size() == QSize(20, 20) && qAlpha(close2x.pixel(0, 0)) == 0 && qAlpha(close2x.pixel(1, 1)) == 99 &&
          qAlpha(close2x.pixel(2, 1)) == 187 && qAlpha(close2x.pixel(1, 2)) == 191 &&
          qAlpha(close2x.pixel(5, 5)) == 255);
    CHECK(qAlpha(restore.pixel(2, 2)) == 0 && qAlpha(restore.pixel(3, 3)) == 196 && qAlpha(restore.pixel(7, 7)) == 0);

    // Under another style the dock widget keeps its own frame and buttons.
    std::unique_ptr<QStyle> adwaita(QStyleFactory::create(QStringLiteral("NtAdwaita")));
    dock->setStyle(adwaita.get());
    settle(&window);
    CHECK(closeButton->text() == QString("x") && closeButton->icon().isNull() && dock->widget()->x() == 1 &&
          closeButton->height() > 14);
    dock->setStyle(fusion.get());
    settle(&window);
    CHECK(closeButton->text().isEmpty() && closeButton->size() == QSize(18, 14) && dock->widget()->x() == 0);

    // Tool buttons are 8 by 7 pixels larger than an icon, an arrow, or the room for an icon of an empty button.
    QToolButton icon, arrow, empty;
    for (QToolButton *button : {&icon, &arrow, &empty})
        button->setStyle(fusion.get());
    icon.setIcon(QIcon(red));
    arrow.setArrowType(Qt::DownArrow);
    CHECK(icon.sizeHint() == QSize(24, 23) && arrow.sizeHint() == QSize(24, 23) && empty.sizeHint() == QSize(24, 23));
}

int main(int argc, char **argv) {
    ::setenv("QT_QPA_PLATFORM", "offscreen", 1);
    ::setenv("QT_SCALE_FACTOR", "1", 1);
    QApplication app(argc, argv);
    app.styleHints()->setColorScheme(Qt::ColorScheme::Light);
    app.setQuitOnLastWindowClosed(false);
    testToolButtonAction();
    testToolBar();
    testToolBarExtension();
    testToolBarExpansion();
    testMainWindow();
    testDockWidget();
    testDockCorners();
    testDockSeparators();
    testDockLayoutSettles();
    testFusionToolBarAndDock();
    testSizeGrip();
    testEventFiltersAndPixmaps();
    testSmallDisplayWidgets();
    testTextBrowser();
    testMdiArea();
    if (g_failures == 0)
        std::puts("all main window tests passed");
    return g_failures == 0 ? 0 : 1;
}
