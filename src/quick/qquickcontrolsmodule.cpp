// MIT License - see LICENSE
// Registers the QtQuick.Controls module, and QtQuick.Controls.Basic beside it, with every QML engine.
#include "qqmlengine_p.h"
#include "qquickcalendar_p.h"
#include "qquickcontainer_p.h"
#include "qquickcontrol_p.h"
#include "qquickdelegates_p.h"
#include "qquickheaderview_p.h"
#include "qquickmenu_p.h"
#include "qquickpopup_p.h"
#include "qquickscrollbar_p.h"
#include "qquickswipedelegate_p.h"
#include "qquicktextarea_p.h"
#include "qquicktableviewdelegate_p.h"
#include "qquicktreeview_p.h"

#include <QtQml/qqml.h>

namespace {

void registerControls(const char *uri) {
    qmlRegisterModule(uri, 2, 15);
    qmlRegisterType<QQuickControl>(uri, 2, 0, "Control");
    qmlRegisterType<QQuickLabel>(uri, 2, 0, "Label");
    qmlRegisterType<QQuickPane>(uri, 2, 0, "Pane");
    qmlRegisterType<QQuickFrame>(uri, 2, 0, "Frame");
    qmlRegisterType<QQuickGroupBox>(uri, 2, 0, "GroupBox");
    qmlRegisterType<QQuickToolBar>(uri, 2, 0, "ToolBar");
    qmlRegisterType<QQuickPage>(uri, 2, 0, "Page");
    qmlRegisterType<QQuickButtonGroup>(uri, 2, 0, "ButtonGroup");
    qmlRegisterUncreatableType<QQuickAbstractButton>(uri, 2, 0, "AbstractButton",
                                                     QStringLiteral("AbstractButton is a base type"));
    qmlRegisterType<QQuickButton>(uri, 2, 0, "Button");
    qmlRegisterType<QQuickToolButton>(uri, 2, 0, "ToolButton");
    qmlRegisterType<QQuickRoundButton>(uri, 2, 0, "RoundButton");
    qmlRegisterType<QQuickCheckBox>(uri, 2, 0, "CheckBox");
    qmlRegisterType<QQuickRadioButton>(uri, 2, 0, "RadioButton");
    qmlRegisterType<QQuickSwitch>(uri, 2, 0, "Switch");
    qmlRegisterType<QQuickTabButton>(uri, 2, 0, "TabButton");
    qmlRegisterType<QQuickTabBar>(uri, 2, 0, "TabBar");
    qmlRegisterType<QQuickSlider>(uri, 2, 0, "Slider");
    qmlRegisterType<QQuickProgressBar>(uri, 2, 0, "ProgressBar");
    qmlRegisterType<QQuickBusyIndicator>(uri, 2, 0, "BusyIndicator");
    qmlRegisterAnonymousType<QQuickSpinButton>(uri, 2);
    qmlRegisterType<QQuickSpinBox>(uri, 2, 0, "SpinBox");
    qmlRegisterType<QQuickTextField>(uri, 2, 0, "TextField");
    qmlRegisterType<QQuickPopup>(uri, 2, 0, "Popup");
    qmlRegisterUncreatableType<QQuickOverlay>(uri, 2, 3, "Overlay",
                                              QStringLiteral("Overlay is only available as an attached object"));
    qmlRegisterType<QQuickDialog>(uri, 2, 0, "Dialog");
    qmlRegisterType<QQuickComboBox>(uri, 2, 0, "ComboBox");
    qmlRegisterType<QQuickStackView>(uri, 2, 0, "StackView");
    qmlRegisterType<QQuickApplicationWindow>(uri, 2, 0, "ApplicationWindow");
    qmlRegisterType<QQuickAction>(uri, 2, 3, "Action");
    qmlRegisterType<QQuickActionGroup>(uri, 2, 3, "ActionGroup");
    qmlRegisterType<QQuickScrollIndicator>(uri, 2, 0, "ScrollIndicator");
    qmlRegisterType<QQuickScrollBar>(uri, 2, 0, "ScrollBar");
    qmlRegisterType<QQuickScrollView>(uri, 2, 2, "ScrollView");
    qmlRegisterType<QQuickItemDelegate>(uri, 2, 0, "ItemDelegate");
    qmlRegisterType<QQuickCheckDelegate>(uri, 2, 0, "CheckDelegate");
    qmlRegisterType<QQuickRadioDelegate>(uri, 2, 0, "RadioDelegate");
    qmlRegisterType<QQuickSwitchDelegate>(uri, 2, 0, "SwitchDelegate");
    qmlRegisterType<QQuickDelayButton>(uri, 2, 2, "DelayButton");
    qmlRegisterType<QQuickToolSeparator>(uri, 2, 1, "ToolSeparator");
    qmlRegisterType<QQuickMenuSeparator>(uri, 2, 1, "MenuSeparator");
    qmlRegisterAnonymousType<QQuickRangeSliderNode>(uri, 2);
    qmlRegisterType<QQuickRangeSlider>(uri, 2, 0, "RangeSlider");
    qmlRegisterType<QQuickDial>(uri, 2, 0, "Dial");
    qmlRegisterType<QQuickTumbler>(uri, 2, 1, "Tumbler");
    qmlRegisterType<QQuickContainer>(uri, 2, 0, "Container");
    qmlRegisterType<QQuickSwipeView>(uri, 2, 0, "SwipeView");
    qmlRegisterType<QQuickPageIndicator>(uri, 2, 0, "PageIndicator");
    qmlRegisterType<QQuickDialogButtonBox>(uri, 2, 1, "DialogButtonBox");
    qmlRegisterType<QQuickSplitView>(uri, 2, 13, "SplitView");
    qmlRegisterType<QQuickMenuItem>(uri, 2, 0, "MenuItem");
    qmlRegisterType<QQuickMenu>(uri, 2, 0, "Menu");
    qmlRegisterType<QQuickMenuBarItem>(uri, 2, 3, "MenuBarItem");
    qmlRegisterType<QQuickMenuBar>(uri, 2, 3, "MenuBar");
    qmlRegisterType<QQuickToolTip>(uri, 2, 0, "ToolTip");
    qmlRegisterType<QQuickDrawer>(uri, 2, 0, "Drawer");
    qmlRegisterType<QQuickTextArea>(uri, 2, 0, "TextArea");
    qmlRegisterType<QQuickSwipeDelegate>(uri, 2, 0, "SwipeDelegate");
    qmlRegisterAnonymousType<QQuickSwipe>(uri, 2);
    // The calendar types came from Qt.labs.calendar in Qt 6.3.
    qmlRegisterType<QQuickMonthGrid>(uri, 6, 3, "MonthGrid");
    qmlRegisterType<QQuickDayOfWeekRow>(uri, 6, 3, "DayOfWeekRow");
    qmlRegisterType<QQuickWeekNumberColumn>(uri, 6, 3, "WeekNumberColumn");
    qmlRegisterType<QQuickCalendarModel>(uri, 6, 3, "CalendarModel");
    qmlRegisterUncreatableType<QQuickCalendar>(uri, 6, 3, "Calendar", QStringLiteral("Calendar holds enumerations"));
    qmlRegisterUncreatableType<QQuickHeaderViewBase>(uri, 2, 15, "HeaderView",
                                                     QStringLiteral("HeaderView is the base of the header views"));
    qmlRegisterType<QQuickHorizontalHeaderView>(uri, 2, 15, "HorizontalHeaderView");
    qmlRegisterType<QQuickVerticalHeaderView>(uri, 2, 15, "VerticalHeaderView");
    qmlRegisterType<QQuickHeaderViewDelegate>(uri, 6, 8, "HorizontalHeaderViewDelegate");
    qmlRegisterType<QQuickHeaderViewDelegate>(uri, 6, 8, "VerticalHeaderViewDelegate");
    qmlRegisterType<QQuickTableViewDelegate>(uri, 6, 9, "TableViewDelegate");
    qmlRegisterType<QQuickTreeViewDelegate>(uri, 6, 3, "TreeViewDelegate");
}

struct Installer {
    Installer() {
        QtQmlPrivate::addEngineInitializer([](QtQmlPrivate::EngineData *) {
            static const bool registered = [] {
                registerControls("QtQuick.Controls");
                registerControls("QtQuick.Controls.Basic");
                return true;
            }();
            (void)registered;
        });
    }
};

const Installer installer;

} // namespace

// The symbol that makes the linker keep this file, and with it the installer, in a static link.
extern "C" int nt_quick_controls_qml_types; // NOLINT(readability-identifier-naming)
int nt_quick_controls_qml_types = 1;        // NOLINT(readability-identifier-naming)
