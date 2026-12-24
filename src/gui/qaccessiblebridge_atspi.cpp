// MIT License - see LICENSE
//
// The AT-SPI2 bridge. AT-SPI2 is the D-Bus protocol of accessibility on the Linux desktop: an application exports
// its objects on the accessibility bus (whose address org.a11y.Bus gives on the session bus), registers its root with
// the registry (org.a11y.atspi.Socket.Embed), answers calls on the interfaces org.a11y.atspi.Accessible, Component,
// Action, Text, EditableText, Value, Selection and Application, and emits signals on org.a11y.atspi.Event.*.
#include "qpa/qatspibridge_p.h"

#include "qaccessible_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qlocale.h>
#include <QtCore/qtimer.h>
#include <QtDBus/qdbusargument.h>
#include <QtDBus/qdbusmessage.h>
#include <QtDBus/qdbusmetatype.h>
#include <QtDBus/qdbuspendingcall.h>
#include <QtGui/qaccessibleobject.h>
#include <QtGui/qguiapplication.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace QtPrivate {

QDBusArgument &operator<<(QDBusArgument &argument, const AtSpiReference &reference) {
    argument.beginStructure();
    argument << reference.service << reference.path;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, AtSpiReference &reference) {
    argument.beginStructure();
    argument >> reference.service >> reference.path;
    argument.endStructure();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument, const AtSpiRelation &relation) {
    argument.beginStructure();
    argument << relation.type << relation.targets;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, AtSpiRelation &relation) {
    argument.beginStructure();
    argument >> relation.type >> relation.targets;
    argument.endStructure();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument, const AtSpiAction &action) {
    argument.beginStructure();
    argument << action.name << action.description << action.keyBinding;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, AtSpiAction &action) {
    argument.beginStructure();
    argument >> action.name >> action.description >> action.keyBinding;
    argument.endStructure();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument, const AtSpiRect &rect) {
    argument.beginStructure();
    argument << rect.x << rect.y << rect.width << rect.height;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, AtSpiRect &rect) {
    argument.beginStructure();
    argument >> rect.x >> rect.y >> rect.width >> rect.height;
    argument.endStructure();
    return argument;
}

namespace {

// AtspiRole of at-spi2-core, in order.
const char *const kRoleNames[] = {"invalid",
                                  "accelerator label",
                                  "alert",
                                  "animation",
                                  "arrow",
                                  "calendar",
                                  "canvas",
                                  "check box",
                                  "check menu item",
                                  "color chooser",
                                  "column header",
                                  "combo box",
                                  "date editor",
                                  "desktop icon",
                                  "desktop frame",
                                  "dial",
                                  "dialog",
                                  "directory pane",
                                  "drawing area",
                                  "file chooser",
                                  "filler",
                                  "focus traversable",
                                  "font chooser",
                                  "frame",
                                  "glass pane",
                                  "html container",
                                  "icon",
                                  "image",
                                  "internal frame",
                                  "label",
                                  "layered pane",
                                  "list",
                                  "list item",
                                  "menu",
                                  "menu bar",
                                  "menu item",
                                  "option pane",
                                  "page tab",
                                  "page tab list",
                                  "panel",
                                  "password text",
                                  "popup menu",
                                  "progress bar",
                                  "push button",
                                  "radio button",
                                  "radio menu item",
                                  "root pane",
                                  "row header",
                                  "scroll bar",
                                  "scroll pane",
                                  "separator",
                                  "slider",
                                  "spin button",
                                  "split pane",
                                  "status bar",
                                  "table",
                                  "table cell",
                                  "table column header",
                                  "table row header",
                                  "tearoff menu item",
                                  "terminal",
                                  "text",
                                  "toggle button",
                                  "tool bar",
                                  "tool tip",
                                  "tree",
                                  "tree table",
                                  "unknown",
                                  "viewport",
                                  "window",
                                  "extended",
                                  "header",
                                  "footer",
                                  "paragraph",
                                  "ruler",
                                  "application",
                                  "autocomplete",
                                  "editbar",
                                  "embedded",
                                  "entry",
                                  "chart",
                                  "caption",
                                  "document frame",
                                  "heading",
                                  "page",
                                  "section",
                                  "redundant object",
                                  "form",
                                  "link",
                                  "input method window",
                                  "table row",
                                  "tree item",
                                  "document spreadsheet",
                                  "document presentation",
                                  "document text",
                                  "document web",
                                  "document email",
                                  "comment",
                                  "list box",
                                  "grouping",
                                  "image map",
                                  "notification",
                                  "info bar",
                                  "level bar",
                                  "title bar",
                                  "block quote",
                                  "audio",
                                  "video",
                                  "definition",
                                  "article",
                                  "landmark",
                                  "log",
                                  "marquee",
                                  "math",
                                  "rating",
                                  "timer",
                                  "static"};

enum : uint {
    RoleInvalid = 0,
    RoleAlert = 2,
    RoleAnimation = 3,
    RoleArrow = 4,
    RoleCanvas = 6,
    RoleCheckBox = 7,
    RoleColorChooser = 9,
    RoleComboBox = 11,
    RoleDesktopFrame = 14,
    RoleDial = 15,
    RoleDialog = 16,
    RoleFiller = 20,
    RoleFrame = 23,
    RoleImage = 27,
    RoleLabel = 29,
    RoleLayeredPane = 30,
    RoleList = 31,
    RoleListItem = 32,
    RoleMenuBar = 34,
    RoleMenuItem = 35,
    RolePageTab = 37,
    RolePageTabList = 38,
    RolePanel = 39,
    RolePasswordText = 40,
    RolePopupMenu = 41,
    RoleProgressBar = 42,
    RolePushButton = 43,
    RoleRadioButton = 44,
    RoleScrollBar = 48,
    RoleScrollPane = 49,
    RoleSeparator = 50,
    RoleSlider = 51,
    RoleSpinButton = 52,
    RoleSplitPane = 53,
    RoleStatusBar = 54,
    RoleTable = 55,
    RoleTableCell = 56,
    RoleTableColumnHeader = 57,
    RoleTableRowHeader = 58,
    RoleTerminal = 60,
    RoleText = 61,
    RoleToggleButton = 62,
    RoleToolBar = 63,
    RoleToolTip = 64,
    RoleTree = 65,
    RoleUnknown = 67,
    RoleFooter = 72,
    RoleParagraph = 73,
    RoleApplication = 75,
    RoleEntry = 79,
    RoleChart = 80,
    RoleDocumentFrame = 82,
    RoleHeading = 83,
    RoleSection = 85,
    RoleForm = 87,
    RoleLink = 88,
    RoleTableRow = 90,
    RoleTreeItem = 91,
    RoleDocumentWeb = 95,
    RoleComment = 97,
    RoleNotification = 101,
    RoleTitleBar = 104,
    RoleBlockQuote = 105,
    RoleLandmark = 110,
    RoleMath = 113,
    RoleTimer = 115
};

// AtspiStateType.
enum : uint {
    StateActive = 1,
    StateBusy = 3,
    StateChecked = 4,
    StateCollapsed = 5,
    StateDefunct = 6,
    StateEditable = 7,
    StateEnabled = 8,
    StateExpandable = 9,
    StateExpanded = 10,
    StateFocusable = 11,
    StateFocused = 12,
    StateModal = 16,
    StateMultiLine = 17,
    StateMultiselectable = 18,
    StatePressed = 20,
    StateResizable = 21,
    StateSelectable = 22,
    StateSelected = 23,
    StateSensitive = 24,
    StateShowing = 25,
    StateSingleLine = 26,
    StateVisible = 30,
    StateIndeterminate = 32,
    StateAnimated = 35,
    StateSupportsAutocompletion = 37,
    StateSelectableText = 38,
    StateIsDefault = 39,
    StateVisited = 40,
    StateCheckable = 41,
    StateHasPopup = 42,
    StateReadOnly = 43
};

// AtspiRelationType.
enum : uint {
    RelationLabelFor = 1,
    RelationLabelledBy = 2,
    RelationControllerFor = 3,
    RelationControlledBy = 4,
    RelationFlowsTo = 10,
    RelationFlowsFrom = 11,
    RelationDescriptionFor = 17,
    RelationDescribedBy = 18
};

const char *const kAccessible = "org.a11y.atspi.Accessible";
const char *const kApplication = "org.a11y.atspi.Application";
const char *const kComponent = "org.a11y.atspi.Component";
const char *const kAction = "org.a11y.atspi.Action";
const char *const kText = "org.a11y.atspi.Text";
const char *const kEditableText = "org.a11y.atspi.EditableText";
const char *const kValue = "org.a11y.atspi.Value";
const char *const kSelection = "org.a11y.atspi.Selection";
const char *const kImage = "org.a11y.atspi.Image";
const char *const kProperties = "org.freedesktop.DBus.Properties";
const char *const kEventObject = "org.a11y.atspi.Event.Object";
const char *const kEventWindow = "org.a11y.atspi.Event.Window";
const char *const kEventFocus = "org.a11y.atspi.Event.Focus";
const char *const kBasePath = "/org/a11y/atspi/accessible";
const char *const kNullPath = "/org/a11y/atspi/null";
const char *const kConnectionName = "nt_atspi_bridge";

void registerTypes() {
    static const bool done = [] {
        qDBusRegisterMetaType<AtSpiReference>();
        qDBusRegisterMetaType<QList<AtSpiReference>>();
        qDBusRegisterMetaType<AtSpiRelation>();
        qDBusRegisterMetaType<QList<AtSpiRelation>>();
        qDBusRegisterMetaType<AtSpiAction>();
        qDBusRegisterMetaType<QList<AtSpiAction>>();
        qDBusRegisterMetaType<AtSpiRect>();
        qDBusRegisterMetaType<QMap<QString, QString>>();
        return true;
    }();
    (void)done;
}

bool envFlag(const char *name) {
    const char *value = std::getenv(name);
    return value && std::strcmp(value, "1") == 0;
}

uint relationType(QAccessible::Relation relation) {
    if (relation & QAccessible::Label)
        return RelationLabelledBy;
    if (relation & QAccessible::Labelled)
        return RelationLabelFor;
    if (relation & QAccessible::Controller)
        return RelationControlledBy;
    if (relation & QAccessible::Controlled)
        return RelationControllerFor;
    if (relation & QAccessible::DescriptionFor)
        return RelationDescribedBy;
    if (relation & QAccessible::Described)
        return RelationDescriptionFor;
    if (relation & QAccessible::FlowsFrom)
        return RelationFlowsFrom;
    if (relation & QAccessible::FlowsTo)
        return RelationFlowsTo;
    return 0;
}

// AtspiTextBoundaryType and AtspiTextGranularity to the units of QAccessibleTextInterface.
QAccessible::TextBoundaryType boundaryOf(uint type) {
    switch (type) {
    case 0:
        return QAccessible::CharBoundary;
    case 1:
    case 2:
        return QAccessible::WordBoundary;
    case 3:
    case 4:
        return QAccessible::SentenceBoundary;
    default:
        return QAccessible::LineBoundary;
    }
}

QAccessible::TextBoundaryType granularityOf(uint granularity) {
    switch (granularity) {
    case 0:
        return QAccessible::CharBoundary;
    case 1:
        return QAccessible::WordBoundary;
    case 2:
        return QAccessible::SentenceBoundary;
    case 3:
        return QAccessible::LineBoundary;
    default:
        return QAccessible::ParagraphBoundary;
    }
}

QAccessibleInterface *topLevelOf(QAccessibleInterface *iface) {
    QAccessibleInterface *current = iface;
    while (current) {
        QAccessibleInterface *p = current->parent();
        if (!p || p->role() == QAccessible::Application)
            return current;
        current = p;
    }
    return nullptr;
}

} // namespace

uint atSpiRole(QAccessible::Role role, const QAccessible::State &state) {
    switch (role) {
    case QAccessible::NoRole:
        return RoleInvalid;
    case QAccessible::TitleBar:
        return RoleTitleBar;
    case QAccessible::MenuBar:
        return RoleMenuBar;
    case QAccessible::ScrollBar:
        return RoleScrollBar;
    case QAccessible::Cursor:
    case QAccessible::Indicator:
        return RoleArrow;
    case QAccessible::AlertMessage:
        return RoleAlert;
    case QAccessible::Window:
    case QAccessible::Border:
        return RoleFrame;
    case QAccessible::Client:
    case QAccessible::Whitespace:
        return RoleFiller;
    case QAccessible::PopupMenu:
        return RolePopupMenu;
    case QAccessible::MenuItem:
        return RoleMenuItem;
    case QAccessible::ToolTip:
        return RoleToolTip;
    case QAccessible::Application:
        return RoleApplication;
    case QAccessible::Document:
        return RoleDocumentFrame;
    case QAccessible::Pane:
    case QAccessible::Grouping:
        return RolePanel;
    case QAccessible::Chart:
        return RoleChart;
    case QAccessible::Dialog:
    case QAccessible::HelpBalloon:
    case QAccessible::Assistant:
        return RoleDialog;
    case QAccessible::Separator:
        return RoleSeparator;
    case QAccessible::ToolBar:
        return RoleToolBar;
    case QAccessible::StatusBar:
        return RoleStatusBar;
    case QAccessible::Table:
        return RoleTable;
    case QAccessible::ColumnHeader:
        return RoleTableColumnHeader;
    case QAccessible::RowHeader:
        return RoleTableRowHeader;
    case QAccessible::Column:
    case QAccessible::Cell:
        return RoleTableCell;
    case QAccessible::Row:
        return RoleTableRow;
    case QAccessible::Link:
        return RoleLink;
    case QAccessible::List:
        return RoleList;
    case QAccessible::ListItem:
        return RoleListItem;
    case QAccessible::Tree:
        return RoleTree;
    case QAccessible::TreeItem:
        return RoleTreeItem;
    case QAccessible::PageTab:
    case QAccessible::PropertyPage:
        return RolePageTab;
    case QAccessible::Graphic:
        return RoleImage;
    case QAccessible::StaticText:
        return RoleLabel;
    case QAccessible::EditableText:
    case QAccessible::HotkeyField:
        if (state.passwordEdit)
            return RolePasswordText;
        return state.multiLine ? RoleText : RoleEntry;
    case QAccessible::Button:
    case QAccessible::ButtonDropDown:
    case QAccessible::ButtonMenu:
    case QAccessible::ButtonDropGrid:
        return state.checkable ? RoleToggleButton : RolePushButton;
    case QAccessible::CheckBox:
        return RoleCheckBox;
    case QAccessible::RadioButton:
        return RoleRadioButton;
    case QAccessible::ComboBox:
        return RoleComboBox;
    case QAccessible::ProgressBar:
        return RoleProgressBar;
    case QAccessible::Dial:
        return RoleDial;
    case QAccessible::Slider:
        return RoleSlider;
    case QAccessible::SpinBox:
        return RoleSpinButton;
    case QAccessible::Canvas:
        return RoleCanvas;
    case QAccessible::Animation:
        return RoleAnimation;
    case QAccessible::Equation:
        return RoleMath;
    case QAccessible::PageTabList:
        return RolePageTabList;
    case QAccessible::Clock:
        return RoleTimer;
    case QAccessible::Splitter:
        return RoleSplitPane;
    case QAccessible::LayeredPane:
        return RoleLayeredPane;
    case QAccessible::Terminal:
        return RoleTerminal;
    case QAccessible::Desktop:
        return RoleDesktopFrame;
    case QAccessible::Paragraph:
        return RoleParagraph;
    case QAccessible::WebDocument:
        return RoleDocumentWeb;
    case QAccessible::Section:
        return RoleSection;
    case QAccessible::Notification:
        return RoleNotification;
    case QAccessible::ColorChooser:
        return RoleColorChooser;
    case QAccessible::Footer:
        return RoleFooter;
    case QAccessible::Form:
        return RoleForm;
    case QAccessible::Heading:
        return RoleHeading;
    case QAccessible::Note:
        return RoleComment;
    case QAccessible::ComplementaryContent:
        return RoleLandmark;
    case QAccessible::BlockQuote:
        return RoleBlockQuote;
    default:
        return RoleUnknown;
    }
}

const char *atSpiRoleName(uint role) {
    if (role < sizeof(kRoleNames) / sizeof(kRoleNames[0]))
        return kRoleNames[role];
    return "unknown";
}

QList<uint> atSpiStates(QAccessibleInterface *iface) {
    quint64 bits = 0;
    auto set = [&bits](uint state) { bits |= quint64(1) << state; };
    if (!iface || !iface->isValid()) {
        set(StateDefunct);
    } else {
        const QAccessible::State s = iface->state();
        const QAccessible::Role role = iface->role();
        if (s.active)
            set(StateActive);
        if (s.busy)
            set(StateBusy);
        if (s.checked)
            set(StateChecked);
        if (s.collapsed)
            set(StateCollapsed);
        if (!s.disabled) {
            set(StateEnabled);
            set(StateSensitive);
        }
        if (s.editable || (role == QAccessible::EditableText && !s.readOnly))
            set(StateEditable);
        if (s.expandable)
            set(StateExpandable);
        if (s.expanded)
            set(StateExpanded);
        if (s.focusable)
            set(StateFocusable);
        if (s.focused)
            set(StateFocused);
        if (s.modal)
            set(StateModal);
        if (s.multiLine)
            set(StateMultiLine);
        else if (role == QAccessible::EditableText)
            set(StateSingleLine);
        if (s.multiSelectable || s.extSelectable)
            set(StateMultiselectable);
        if (s.pressed)
            set(StatePressed);
        if (s.sizeable)
            set(StateResizable);
        if (s.selectable)
            set(StateSelectable);
        if (s.selected)
            set(StateSelected);
        if (!s.invisible) {
            set(StateVisible);
            if (!s.offscreen)
                set(StateShowing);
        }
        if (s.checkStateMixed)
            set(StateIndeterminate);
        if (s.animated)
            set(StateAnimated);
        if (s.supportsAutoCompletion)
            set(StateSupportsAutocompletion);
        if (s.selectableText)
            set(StateSelectableText);
        if (s.defaultButton)
            set(StateIsDefault);
        if (s.traversed)
            set(StateVisited);
        if (s.checkable)
            set(StateCheckable);
        if (s.hasPopup)
            set(StateHasPopup);
        if (s.readOnly)
            set(StateReadOnly);
    }
    return {static_cast<uint>(bits & 0xffffffffu), static_cast<uint>(bits >> 32)};
}

namespace {

// Owns the bridge for QAccessible.
class AtSpiPlatform : public QPlatformAccessibility {
public:
    explicit AtSpiPlatform(bool alwaysOn) : m_bridge(new QAtSpiBridge(alwaysOn)) {}
    ~AtSpiPlatform() override { delete m_bridge; }
    void notifyAccessibilityUpdate(QAccessibleEvent *event) override { m_bridge->notify(event); }

private:
    QAtSpiBridge *m_bridge;
};

} // namespace

QPlatformAccessibility *createAtSpiBridge() {
    if (envFlag("NO_AT_BRIDGE"))
        return nullptr;
    const bool alwaysOn = envFlag("QT_LINUX_ACCESSIBILITY_ALWAYS_ON");
    // No assistive technology looks at offscreen windows; only tests ask for the bridge there.
    if (QGuiApplication::platformName() == QLatin1String("offscreen") && !alwaysOn &&
        !envFlag("NT_ACCESSIBILITY_OFFSCREEN"))
        return nullptr;
    const char *address = std::getenv("DBUS_SESSION_BUS_ADDRESS");
    const char *atspi = std::getenv("AT_SPI_BUS_ADDRESS");
    const char *runtime = std::getenv("XDG_RUNTIME_DIR");
    const bool session =
        (address && *address) || (runtime && *runtime && QFileInfo::exists(QString::fromLocal8Bit(runtime) + "/bus"));
    if (!session && !(atspi && *atspi))
        return nullptr;
    return new AtSpiPlatform(alwaysOn);
}

} // namespace QtPrivate

using QtPrivate::AtSpiAction;
using QtPrivate::AtSpiRect;
using QtPrivate::AtSpiReference;
using QtPrivate::AtSpiRelation;

QAtSpiBridge::QAtSpiBridge(bool alwaysOn, QObject *parent)
    : QDBusVirtualObject(parent), m_session(QString()), m_bus(QString()), m_alwaysOn(alwaysOn) {
    QtPrivate::registerTypes();
    // Nothing is asked before the event loop runs, so that starting an application costs no round trip.
    const char *direct = std::getenv("AT_SPI_BUS_ADDRESS");
    if (direct && *direct) {
        m_wanted = true;
        const QString address = QString::fromLocal8Bit(direct);
        QTimer::singleShot(0, this, [this, address] { connectToBus(address); });
        return;
    }
    m_session = QDBusConnection::sessionBus();
    if (!m_session.isConnected())
        return;
    m_session.connect(QStringLiteral("org.a11y.Bus"), QStringLiteral("/org/a11y/bus"),
                      QString::fromLatin1(QtPrivate::kProperties), QStringLiteral("PropertiesChanged"), this,
                      SLOT(statusChanged(QString, QVariantMap, QStringList)));
    QTimer::singleShot(0, this, [this] { readStatus(); });
}

QAtSpiBridge::~QAtSpiBridge() {
    disconnectFromBus(true);
    QAccessible::setActive(false);
}

QString QAtSpiBridge::rootPath() { return QString::fromLatin1(QtPrivate::kBasePath) + QStringLiteral("/root"); }

QString QAtSpiBridge::pathOf(QAccessibleInterface *iface) {
    if (!iface)
        return QString::fromLatin1(QtPrivate::kNullPath);
    if (iface->role() == QAccessible::Application)
        return rootPath();
    return QString::fromLatin1(QtPrivate::kBasePath) + QLatin1Char('/') + QString::number(QAccessible::uniqueId(iface));
}

// Asks org.a11y.Bus whether an assistive technology runs.
void QAtSpiBridge::readStatus() {
    QDBusMessage call =
        QDBusMessage::createMethodCall(QStringLiteral("org.a11y.Bus"), QStringLiteral("/org/a11y/bus"),
                                       QString::fromLatin1(QtPrivate::kProperties), QStringLiteral("GetAll"));
    call.setArguments({QStringLiteral("org.a11y.Status")});
    auto *watcher = new QDBusPendingCallWatcher(m_session.asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *self) {
        const QDBusMessage answer = self->reply();
        self->deleteLater();
        QVariantMap properties;
        if (answer.type() == QDBusMessage::ReplyMessage && !answer.arguments().isEmpty()) {
            const QVariant first = answer.arguments().constFirst();
            properties = first.canConvert<QDBusArgument>() ? qdbus_cast<QVariantMap>(first.value<QDBusArgument>())
                                                           : first.toMap();
        }
        applyStatus(properties);
    });
}

void QAtSpiBridge::applyStatus(const QVariantMap &properties) {
    auto flag = [&properties](const char *name) {
        QVariant v = properties.value(QString::fromLatin1(name));
        while (v.canConvert<QDBusVariant>())
            v = v.value<QDBusVariant>().variant();
        return v.toBool();
    };
    setEnabled(m_alwaysOn || flag("IsEnabled") || flag("ScreenReaderEnabled"));
}

void QAtSpiBridge::statusChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated) {
    (void)changed;
    (void)invalidated;
    if (interface == QLatin1String("org.a11y.Status"))
        readStatus();
}

void QAtSpiBridge::setEnabled(bool enabled) {
    if (enabled == m_wanted)
        return;
    m_wanted = enabled;
    if (!enabled) {
        disconnectFromBus(false);
        QAccessible::setActive(false);
        return;
    }
    const QDBusMessage call =
        QDBusMessage::createMethodCall(QStringLiteral("org.a11y.Bus"), QStringLiteral("/org/a11y/bus"),
                                       QStringLiteral("org.a11y.Bus"), QStringLiteral("GetAddress"));
    auto *watcher = new QDBusPendingCallWatcher(m_session.asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *self) {
        const QDBusMessage answer = self->reply();
        self->deleteLater();
        if (!m_wanted || answer.type() != QDBusMessage::ReplyMessage || answer.arguments().isEmpty())
            return;
        connectToBus(answer.arguments().constFirst().toString());
    });
}

void QAtSpiBridge::connectToBus(const QString &address) {
    if (m_connected || address.isEmpty())
        return;
    m_bus = QDBusConnection::connectToBus(address, QString::fromLatin1(QtPrivate::kConnectionName));
    m_open = true;
    if (!m_bus.isConnected()) {
        closeBus();
        return;
    }
    m_connected = true;
    m_busName = m_bus.baseService();
    m_bus.registerVirtualObject(QString::fromLatin1(QtPrivate::kBasePath), this, QDBusConnection::SubPath);
    m_registry = AtSpiReference{QStringLiteral("org.a11y.atspi.Registry"), QDBusObjectPath(rootPath())};
    QAccessible::setActive(true);
    QDBusMessage embed =
        QDBusMessage::createMethodCall(QStringLiteral("org.a11y.atspi.Registry"), rootPath(),
                                       QStringLiteral("org.a11y.atspi.Socket"), QStringLiteral("Embed"));
    embed.setArguments({QVariant::fromValue(AtSpiReference{m_busName, QDBusObjectPath(rootPath())})});
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(embed), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *self) {
        const QDBusMessage answer = self->reply();
        self->deleteLater();
        if (answer.type() == QDBusMessage::ReplyMessage && !answer.arguments().isEmpty()) {
            const QVariant first = answer.arguments().constFirst();
            if (first.canConvert<QDBusArgument>())
                m_registry = qdbus_cast<AtSpiReference>(first.value<QDBusArgument>());
        }
    });
}

// Leaves the accessibility bus. While the application runs, the connection is closed once the registry has answered
// Unembed, so that the call is not lost with the connection; when the bridge goes, it is sent and closed at once.
void QAtSpiBridge::disconnectFromBus(bool now) {
    if (!m_connected) {
        if (now)
            closeBus();
        return;
    }
    m_connected = false;
    m_activeWindow = 0;
    m_bus.unregisterObject(QString::fromLatin1(QtPrivate::kBasePath), QDBusConnection::UnregisterTree);
    QDBusMessage unembed =
        QDBusMessage::createMethodCall(QStringLiteral("org.a11y.atspi.Registry"), rootPath(),
                                       QStringLiteral("org.a11y.atspi.Socket"), QStringLiteral("Unembed"));
    unembed.setArguments({QVariant::fromValue(AtSpiReference{m_busName, QDBusObjectPath(rootPath())})});
    if (now) {
        m_bus.send(unembed);
        closeBus();
        return;
    }
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(unembed, 2000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *self) {
        self->deleteLater();
        if (!m_connected) // not connected again meanwhile
            closeBus();
    });
}

void QAtSpiBridge::closeBus() {
    if (!m_open)
        return;
    m_open = false;
    QDBusConnection::disconnectFromBus(QString::fromLatin1(QtPrivate::kConnectionName));
    m_bus = QDBusConnection(QString());
}

QAccessibleInterface *QAtSpiBridge::interfaceOf(const QString &path) const {
    const QString base = QString::fromLatin1(QtPrivate::kBasePath) + QLatin1Char('/');
    if (!path.startsWith(base))
        return nullptr;
    const QString rest = path.mid(base.size());
    if (rest == QLatin1String("root"))
        return QAccessible::queryAccessibleInterface(QCoreApplication::instance());
    bool ok = false;
    const QAccessible::Id id = rest.toUInt(&ok);
    return ok ? QAccessible::accessibleInterface(id) : nullptr;
}

AtSpiReference QAtSpiBridge::reference(QAccessibleInterface *iface) const {
    return AtSpiReference{m_busName, QDBusObjectPath(pathOf(iface))};
}

AtSpiReference QAtSpiBridge::parentReference(QAccessibleInterface *iface) const {
    if (!iface || iface->role() == QAccessible::Application)
        return m_registry;
    QAccessibleInterface *p = iface->parent();
    if (!p)
        return reference(QAccessible::queryAccessibleInterface(QCoreApplication::instance()));
    return reference(p);
}

QStringList QAtSpiBridge::interfaces(QAccessibleInterface *iface) const {
    QStringList list{QString::fromLatin1(QtPrivate::kAccessible)};
    if (iface->role() == QAccessible::Application) {
        list << QString::fromLatin1(QtPrivate::kApplication);
        return list;
    }
    list << QString::fromLatin1(QtPrivate::kComponent);
    if (iface->actionInterface())
        list << QString::fromLatin1(QtPrivate::kAction);
    if (iface->textInterface())
        list << QString::fromLatin1(QtPrivate::kText);
    if (iface->editableTextInterface())
        list << QString::fromLatin1(QtPrivate::kEditableText);
    if (iface->valueInterface())
        list << QString::fromLatin1(QtPrivate::kValue);
    if (iface->selectionInterface())
        list << QString::fromLatin1(QtPrivate::kSelection);
    if (iface->imageInterface())
        list << QString::fromLatin1(QtPrivate::kImage);
    return list;
}

QVariant QAtSpiBridge::property(QAccessibleInterface *iface, const QString &interface, const QString &name) const {
    if (interface == QLatin1String(QtPrivate::kAccessible)) {
        if (name == QLatin1String("Name"))
            return iface->text(QAccessible::Name);
        if (name == QLatin1String("Description"))
            return iface->text(QAccessible::Description);
        if (name == QLatin1String("HelpText"))
            return iface->text(QAccessible::Help);
        if (name == QLatin1String("Parent"))
            return QVariant::fromValue(parentReference(iface));
        if (name == QLatin1String("ChildCount"))
            return iface->childCount();
        if (name == QLatin1String("Locale"))
            return QLocale().name();
        if (name == QLatin1String("AccessibleId"))
            return iface->text(QAccessible::Identifier);
    } else if (interface == QLatin1String(QtPrivate::kApplication)) {
        if (name == QLatin1String("ToolkitName"))
            return QStringLiteral("Qt");
        if (name == QLatin1String("Version") || name == QLatin1String("ToolkitVersion"))
            return QString::fromLatin1(qVersion());
        if (name == QLatin1String("AtspiVersion"))
            return QStringLiteral("2.1");
        if (name == QLatin1String("Id"))
            return m_applicationId;
    } else if (interface == QLatin1String(QtPrivate::kValue)) {
        if (QAccessibleValueInterface *value = iface->valueInterface()) {
            if (name == QLatin1String("CurrentValue"))
                return value->currentValue().toDouble();
            if (name == QLatin1String("MinimumValue"))
                return value->minimumValue().toDouble();
            if (name == QLatin1String("MaximumValue"))
                return value->maximumValue().toDouble();
            if (name == QLatin1String("MinimumIncrement"))
                return value->minimumStepSize().toDouble();
            if (name == QLatin1String("Text"))
                return iface->text(QAccessible::Value);
        }
    } else if (interface == QLatin1String(QtPrivate::kText)) {
        if (QAccessibleTextInterface *text = iface->textInterface()) {
            if (name == QLatin1String("CharacterCount"))
                return text->characterCount();
            if (name == QLatin1String("CaretOffset"))
                return text->cursorPosition();
        }
    } else if (interface == QLatin1String(QtPrivate::kAction)) {
        if (QAccessibleActionInterface *action = iface->actionInterface())
            if (name == QLatin1String("NActions"))
                return static_cast<int>(action->actionNames().size());
    } else if (interface == QLatin1String(QtPrivate::kSelection)) {
        if (QAccessibleSelectionInterface *selection = iface->selectionInterface())
            if (name == QLatin1String("NSelectedChildren"))
                return selection->selectedItemCount();
    } else if (interface == QLatin1String(QtPrivate::kImage)) {
        if (QAccessibleImageInterface *image = iface->imageInterface()) {
            if (name == QLatin1String("ImageDescription"))
                return image->imageDescription();
            if (name == QLatin1String("ImageLocale"))
                return QLocale().name();
        }
    }
    return QVariant();
}

QVariantMap QAtSpiBridge::properties(QAccessibleInterface *iface, const QString &interface) const {
    static const struct {
        const char *interface;
        const char *names[8];
    } table[] = {
        {QtPrivate::kAccessible,
         {"Name", "Description", "Parent", "ChildCount", "Locale", "AccessibleId", "HelpText", nullptr}},
        {QtPrivate::kApplication, {"ToolkitName", "Version", "ToolkitVersion", "AtspiVersion", "Id", nullptr}},
        {QtPrivate::kValue, {"CurrentValue", "MinimumValue", "MaximumValue", "MinimumIncrement", "Text", nullptr}},
        {QtPrivate::kText, {"CharacterCount", "CaretOffset", nullptr}},
        {QtPrivate::kAction, {"NActions", nullptr}},
        {QtPrivate::kSelection, {"NSelectedChildren", nullptr}},
        {QtPrivate::kImage, {"ImageDescription", "ImageLocale", nullptr}},
    };
    QVariantMap map;
    for (const auto &entry : table) {
        if (interface != QLatin1String(entry.interface))
            continue;
        for (const char *const *n = entry.names; *n; ++n) {
            const QString name = QString::fromLatin1(*n);
            const QVariant v = property(iface, interface, name);
            if (v.isValid())
                map.insert(name, QVariant::fromValue(QDBusVariant(v)));
        }
    }
    return map;
}

QRect QAtSpiBridge::toCoordinates(QAccessibleInterface *iface, const QRect &screen, uint coordType) const {
    QRect r = screen;
    if (coordType == 1) { // window
        if (QAccessibleInterface *top = QtPrivate::topLevelOf(iface))
            r.translate(-top->rect().topLeft());
    } else if (coordType == 2) { // parent
        if (QAccessibleInterface *p = iface->parent())
            r.translate(-p->rect().topLeft());
    }
    return r;
}

QPoint QAtSpiBridge::fromCoordinates(QAccessibleInterface *iface, const QPoint &point, uint coordType) const {
    QPoint p = point;
    if (coordType == 1) {
        if (QAccessibleInterface *top = QtPrivate::topLevelOf(iface))
            p += top->rect().topLeft();
    } else if (coordType == 2) {
        if (QAccessibleInterface *parent = iface->parent())
            p += parent->rect().topLeft();
    }
    return p;
}

bool QAtSpiBridge::reply(const QDBusMessage &message, const QVariantList &arguments) {
    return m_bus.send(message.createReply(arguments));
}

bool QAtSpiBridge::error(const QDBusMessage &message, const QString &name, const QString &text) {
    return m_bus.send(message.createErrorReply(name, text));
}

QString QAtSpiBridge::introspect(const QString &path) const {
    QAccessibleInterface *iface = interfaceOf(path);
    if (!iface)
        return QString();
    QString xml;
    for (const QString &name : interfaces(iface))
        xml += QStringLiteral("<interface name=\"%1\"/>").arg(name);
    return xml;
}

bool QAtSpiBridge::handleMessage(const QDBusMessage &message, const QDBusConnection &connection) {
    (void)connection;
    if (message.type() != QDBusMessage::MethodCallMessage)
        return false;
    const QString path = message.path();
    if (path == QLatin1String(QtPrivate::kNullPath))
        return error(message, QStringLiteral("org.freedesktop.DBus.Error.UnknownObject"), QStringLiteral("null"));
    QAccessibleInterface *iface = interfaceOf(path);
    if (!iface)
        return error(message, QStringLiteral("org.freedesktop.DBus.Error.UnknownObject"),
                     QStringLiteral("No accessible object at %1").arg(path));
    const QString interface = message.interface();
    if (interface == QLatin1String(QtPrivate::kProperties))
        return propertiesCall(iface, message);
    if (interface == QLatin1String(QtPrivate::kAccessible))
        return accessible(iface, message);
    if (interface == QLatin1String(QtPrivate::kApplication))
        return application(message);
    if (interface == QLatin1String(QtPrivate::kComponent))
        return component(iface, message);
    if (interface == QLatin1String(QtPrivate::kAction))
        return action(iface, message);
    if (interface == QLatin1String(QtPrivate::kText))
        return text(iface, message);
    if (interface == QLatin1String(QtPrivate::kEditableText))
        return editableText(iface, message);
    if (interface == QLatin1String(QtPrivate::kSelection))
        return selection(iface, message);
    return error(message, QStringLiteral("org.freedesktop.DBus.Error.UnknownInterface"),
                 QStringLiteral("Unknown interface %1").arg(interface));
}

bool QAtSpiBridge::propertiesCall(QAccessibleInterface *iface, const QDBusMessage &message) {
    const QVariantList args = message.arguments();
    const QString member = message.member();
    const QString interface = args.value(0).toString();
    if (member == QLatin1String("Get")) {
        const QVariant v = property(iface, interface, args.value(1).toString());
        if (!v.isValid())
            return error(message, QStringLiteral("org.freedesktop.DBus.Error.UnknownProperty"),
                         args.value(1).toString());
        return reply(message, {QVariant::fromValue(QDBusVariant(v))});
    }
    if (member == QLatin1String("GetAll"))
        return reply(message, {properties(iface, interface)});
    if (member == QLatin1String("Set")) {
        const QString name = args.value(1).toString();
        QVariant value = args.value(2);
        while (value.canConvert<QDBusVariant>())
            value = value.value<QDBusVariant>().variant();
        if (interface == QLatin1String(QtPrivate::kApplication) && name == QLatin1String("Id")) {
            m_applicationId = value.toInt();
            return reply(message);
        }
        if (interface == QLatin1String(QtPrivate::kValue) && name == QLatin1String("CurrentValue")) {
            if (QAccessibleValueInterface *v = iface->valueInterface()) {
                v->setCurrentValue(value);
                return reply(message);
            }
        }
        return error(message, QStringLiteral("org.freedesktop.DBus.Error.PropertyReadOnly"), name);
    }
    return error(message, QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod"), member);
}

bool QAtSpiBridge::accessible(QAccessibleInterface *iface, const QDBusMessage &message) {
    const QString member = message.member();
    const QVariantList args = message.arguments();
    if (member == QLatin1String("GetChildAtIndex"))
        return reply(message, {QVariant::fromValue(reference(iface->child(args.value(0).toInt())))});
    if (member == QLatin1String("GetChildren")) {
        QList<AtSpiReference> children;
        const int count = iface->childCount();
        for (int i = 0; i < count; ++i)
            if (QAccessibleInterface *c = iface->child(i))
                children.append(reference(c));
        return reply(message, {QVariant::fromValue(children)});
    }
    if (member == QLatin1String("GetIndexInParent")) {
        int index = -1;
        if (iface->role() != QAccessible::Application) {
            QAccessibleInterface *p = iface->parent();
            index = p ? p->indexOfChild(iface) : -1;
        }
        return reply(message, {index});
    }
    if (member == QLatin1String("GetRelationSet")) {
        QList<AtSpiRelation> set;
        for (const auto &pair : iface->relations()) {
            const uint type = QtPrivate::relationType(pair.second);
            if (!type || !pair.first)
                continue;
            auto it = std::find_if(set.begin(), set.end(), [type](const AtSpiRelation &r) { return r.type == type; });
            if (it == set.end()) {
                set.append(AtSpiRelation{type, {}});
                it = set.end() - 1;
            }
            it->targets.append(reference(pair.first));
        }
        return reply(message, {QVariant::fromValue(set)});
    }
    if (member == QLatin1String("GetRole"))
        return reply(message, {QtPrivate::atSpiRole(iface->role(), iface->state())});
    if (member == QLatin1String("GetRoleName") || member == QLatin1String("GetLocalizedRoleName"))
        return reply(message, {QString::fromLatin1(
                                  QtPrivate::atSpiRoleName(QtPrivate::atSpiRole(iface->role(), iface->state())))});
    if (member == QLatin1String("GetState"))
        return reply(message, {QVariant::fromValue(QtPrivate::atSpiStates(iface))});
    if (member == QLatin1String("GetAttributes")) {
        QMap<QString, QString> attributes;
        const QString id = iface->text(QAccessible::Identifier);
        if (!id.isEmpty())
            attributes.insert(QStringLiteral("id"), id);
        if (QAccessibleAttributesInterface *attrs = iface->attributesInterface()) {
            if (attrs->attributeKeys().contains(QAccessible::Attribute::Level))
                attributes.insert(QStringLiteral("level"),
                                  QString::number(attrs->attributeValue(QAccessible::Attribute::Level).toInt()));
        }
        return reply(message, {QVariant::fromValue(attributes)});
    }
    if (member == QLatin1String("GetApplication"))
        return reply(message, {QVariant::fromValue(
                                  reference(QAccessible::queryAccessibleInterface(QCoreApplication::instance())))});
    if (member == QLatin1String("GetInterfaces"))
        return reply(message, {interfaces(iface)});
    return error(message, QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod"), member);
}

bool QAtSpiBridge::application(const QDBusMessage &message) {
    const QString member = message.member();
    if (member == QLatin1String("GetLocale"))
        return reply(message, {QLocale().name()});
    if (member == QLatin1String("RegisterEventListener") || member == QLatin1String("DeregisterEventListener"))
        return reply(message);
    return error(message, QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod"), member);
}

bool QAtSpiBridge::component(QAccessibleInterface *iface, const QDBusMessage &message) {
    const QString member = message.member();
    const QVariantList args = message.arguments();
    if (member == QLatin1String("GetExtents")) {
        const QRect r = toCoordinates(iface, iface->rect(), args.value(0).toUInt());
        return reply(message, {QVariant::fromValue(AtSpiRect{r.x(), r.y(), r.width(), r.height()})});
    }
    if (member == QLatin1String("GetPosition")) {
        const QRect r = toCoordinates(iface, iface->rect(), args.value(0).toUInt());
        return reply(message, {r.x(), r.y()});
    }
    if (member == QLatin1String("GetSize")) {
        const QRect r = iface->rect();
        return reply(message, {r.width(), r.height()});
    }
    if (member == QLatin1String("Contains")) {
        const QPoint p =
            fromCoordinates(iface, QPoint(args.value(0).toInt(), args.value(1).toInt()), args.value(2).toUInt());
        return reply(message, {iface->rect().contains(p)});
    }
    if (member == QLatin1String("GetAccessibleAtPoint")) {
        const QPoint p =
            fromCoordinates(iface, QPoint(args.value(0).toInt(), args.value(1).toInt()), args.value(2).toUInt());
        return reply(message, {QVariant::fromValue(reference(iface->childAt(p.x(), p.y())))});
    }
    if (member == QLatin1String("GetLayer")) {
        const QAccessible::Role role = iface->role();
        const uint layer = (role == QAccessible::Window || role == QAccessible::Dialog)       ? 7u
                           : (role == QAccessible::PopupMenu || role == QAccessible::ToolTip) ? 5u
                                                                                              : 3u;
        return reply(message, {layer});
    }
    if (member == QLatin1String("GetMDIZOrder"))
        return reply(message, {QVariant::fromValue(qint16(0))});
    if (member == QLatin1String("GetAlpha"))
        return reply(message, {1.0});
    if (member == QLatin1String("GrabFocus")) {
        QAccessibleActionInterface *a = iface->actionInterface();
        const bool can = a && a->actionNames().contains(QAccessibleActionInterface::setFocusAction());
        if (can)
            a->doAction(QAccessibleActionInterface::setFocusAction());
        return reply(message, {can});
    }
    if (member == QLatin1String("ScrollTo") || member == QLatin1String("ScrollToPoint") ||
        member == QLatin1String("SetExtents") || member == QLatin1String("SetPosition") ||
        member == QLatin1String("SetSize"))
        return reply(message, {false});
    return error(message, QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod"), member);
}

bool QAtSpiBridge::action(QAccessibleInterface *iface, const QDBusMessage &message) {
    QAccessibleActionInterface *a = iface->actionInterface();
    const QString member = message.member();
    if (!a)
        return error(message, QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod"), member);
    const QStringList names = a->actionNames();
    const int index = message.arguments().value(0).toInt();
    const QString name = names.value(index);
    if (member == QLatin1String("GetActions")) {
        QList<AtSpiAction> list;
        for (const QString &n : names)
            list.append(AtSpiAction{a->localizedActionName(n), a->localizedActionDescription(n),
                                    a->keyBindingsForAction(n).value(0)});
        return reply(message, {QVariant::fromValue(list)});
    }
    if (member == QLatin1String("GetName"))
        return reply(message, {name});
    if (member == QLatin1String("GetLocalizedName"))
        return reply(message, {a->localizedActionName(name)});
    if (member == QLatin1String("GetDescription"))
        return reply(message, {a->localizedActionDescription(name)});
    if (member == QLatin1String("GetKeyBinding"))
        return reply(message, {a->keyBindingsForAction(name).value(0)});
    if (member == QLatin1String("DoAction")) {
        if (name.isEmpty())
            return reply(message, {false});
        // Answer first: the action may open a modal dialog, which runs an event loop of its own.
        reply(message, {true});
        a->doAction(name);
        return true;
    }
    return error(message, QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod"), member);
}

bool QAtSpiBridge::text(QAccessibleInterface *iface, const QDBusMessage &message) {
    QAccessibleTextInterface *t = iface->textInterface();
    const QString member = message.member();
    if (!t)
        return error(message, QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod"), member);
    const QVariantList args = message.arguments();
    const int count = t->characterCount();
    if (member == QLatin1String("GetText")) {
        int start = std::clamp(args.value(0).toInt(), 0, count);
        int end = args.value(1).toInt();
        if (end < 0 || end > count)
            end = count;
        if (end < start)
            end = start;
        return reply(message, {t->text(start, end)});
    }
    if (member == QLatin1String("SetCaretOffset")) {
        t->setCursorPosition(args.value(0).toInt());
        return reply(message, {true});
    }
    if (member == QLatin1String("GetTextAtOffset") || member == QLatin1String("GetTextBeforeOffset") ||
        member == QLatin1String("GetTextAfterOffset") || member == QLatin1String("GetStringAtOffset")) {
        const int offset = args.value(0).toInt();
        const uint type = args.value(1).toUInt();
        int start = 0;
        int end = 0;
        QString s;
        if (member == QLatin1String("GetStringAtOffset"))
            s = t->textAtOffset(offset, QtPrivate::granularityOf(type), &start, &end);
        else if (member == QLatin1String("GetTextAtOffset"))
            s = t->textAtOffset(offset, QtPrivate::boundaryOf(type), &start, &end);
        else if (member == QLatin1String("GetTextBeforeOffset"))
            s = t->textBeforeOffset(offset, QtPrivate::boundaryOf(type), &start, &end);
        else
            s = t->textAfterOffset(offset, QtPrivate::boundaryOf(type), &start, &end);
        return reply(message, {s, start, end});
    }
    if (member == QLatin1String("GetCharacterAtOffset")) {
        const int offset = args.value(0).toInt();
        const QString c = (offset >= 0 && offset < count) ? t->text(offset, offset + 1) : QString();
        return reply(message, {c.isEmpty() ? 0 : static_cast<int>(c.at(0).unicode())});
    }
    if (member == QLatin1String("GetCharacterExtents")) {
        const QRect r = toCoordinates(iface, t->characterRect(args.value(0).toInt()), args.value(1).toUInt());
        return reply(message, {r.x(), r.y(), r.width(), r.height()});
    }
    if (member == QLatin1String("GetRangeExtents")) {
        QRect r;
        const int start = args.value(0).toInt();
        const int end = args.value(1).toInt();
        for (int i = start; i < end && i < count; ++i)
            r = r.united(t->characterRect(i));
        r = toCoordinates(iface, r, args.value(2).toUInt());
        return reply(message, {r.x(), r.y(), r.width(), r.height()});
    }
    if (member == QLatin1String("GetOffsetAtPoint")) {
        const QPoint p =
            fromCoordinates(iface, QPoint(args.value(0).toInt(), args.value(1).toInt()), args.value(2).toUInt());
        return reply(message, {t->offsetAtPoint(p)});
    }
    if (member == QLatin1String("GetNSelections"))
        return reply(message, {t->selectionCount()});
    if (member == QLatin1String("GetSelection")) {
        int start = 0;
        int end = 0;
        t->selection(args.value(0).toInt(), &start, &end);
        return reply(message, {start, end});
    }
    if (member == QLatin1String("AddSelection")) {
        t->addSelection(args.value(0).toInt(), args.value(1).toInt());
        return reply(message, {true});
    }
    if (member == QLatin1String("RemoveSelection")) {
        t->removeSelection(args.value(0).toInt());
        return reply(message, {true});
    }
    if (member == QLatin1String("SetSelection")) {
        t->setSelection(args.value(0).toInt(), args.value(1).toInt(), args.value(2).toInt());
        return reply(message, {true});
    }
    if (member == QLatin1String("GetAttributes") || member == QLatin1String("GetAttributeRun")) {
        int start = 0;
        int end = 0;
        const QString attrs = t->attributes(args.value(0).toInt(), &start, &end);
        QMap<QString, QString> map;
        for (const QString &pair : attrs.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
            const qsizetype colon = pair.indexOf(QLatin1Char(':'));
            if (colon > 0)
                map.insert(pair.left(colon).trimmed(), pair.mid(colon + 1).trimmed());
        }
        return reply(message, {QVariant::fromValue(map), start, end});
    }
    if (member == QLatin1String("GetDefaultAttributes") || member == QLatin1String("GetDefaultAttributeSet"))
        return reply(message, {QVariant::fromValue(QMap<QString, QString>())});
    if (member == QLatin1String("ScrollSubstringTo") || member == QLatin1String("ScrollSubstringToPoint")) {
        t->scrollToSubstring(args.value(0).toInt(), args.value(1).toInt());
        return reply(message, {true});
    }
    return error(message, QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod"), member);
}

bool QAtSpiBridge::editableText(QAccessibleInterface *iface, const QDBusMessage &message) {
    QAccessibleEditableTextInterface *e = iface->editableTextInterface();
    const QString member = message.member();
    if (!e)
        return error(message, QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod"), member);
    const QVariantList args = message.arguments();
    QAccessibleTextInterface *t = iface->textInterface();
    if (member == QLatin1String("SetTextContents")) {
        e->replaceText(0, t ? t->characterCount() : 0, args.value(0).toString());
        return reply(message, {true});
    }
    if (member == QLatin1String("InsertText")) {
        QString s = args.value(1).toString();
        const int length = args.value(2).toInt();
        if (length >= 0 && length < s.size())
            s.truncate(length);
        e->insertText(args.value(0).toInt(), s);
        return reply(message, {true});
    }
    if (member == QLatin1String("DeleteText")) {
        e->deleteText(args.value(0).toInt(), args.value(1).toInt());
        return reply(message, {true});
    }
    if (member == QLatin1String("CopyText") || member == QLatin1String("CutText") ||
        member == QLatin1String("PasteText"))
        return reply(message, member == QLatin1String("CopyText") ? QVariantList() : QVariantList{false});
    return error(message, QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod"), member);
}

bool QAtSpiBridge::selection(QAccessibleInterface *iface, const QDBusMessage &message) {
    QAccessibleSelectionInterface *s = iface->selectionInterface();
    const QString member = message.member();
    if (!s)
        return error(message, QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod"), member);
    const int index = message.arguments().value(0).toInt();
    if (member == QLatin1String("GetSelectedChild"))
        return reply(message, {QVariant::fromValue(reference(s->selectedItem(index)))});
    if (member == QLatin1String("SelectChild"))
        return reply(message, {s->select(iface->child(index))});
    if (member == QLatin1String("DeselectChild"))
        return reply(message, {s->unselect(iface->child(index))});
    if (member == QLatin1String("DeselectSelectedChild"))
        return reply(message, {s->unselect(s->selectedItem(index))});
    if (member == QLatin1String("IsChildSelected"))
        return reply(message, {s->isSelected(iface->child(index))});
    if (member == QLatin1String("SelectAll"))
        return reply(message, {s->selectAll()});
    if (member == QLatin1String("ClearSelection"))
        return reply(message, {s->clear()});
    return error(message, QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod"), member);
}

void QAtSpiBridge::emitEvent(QAccessibleInterface *iface, const char *interface, const char *name,
                             const QString &detail, int detail1, int detail2, const QVariant &value) {
    if (!m_connected)
        return;
    QDBusMessage signal =
        QDBusMessage::createSignal(pathOf(iface), QString::fromLatin1(interface), QString::fromLatin1(name));
    signal.setArguments(
        {detail, detail1, detail2, QVariant::fromValue(QDBusVariant(value.isValid() ? value : 0)), QVariantMap()});
    m_bus.send(signal);
}

void QAtSpiBridge::emitStateChanged(QAccessibleInterface *iface, const char *state, bool on) {
    emitEvent(iface, QtPrivate::kEventObject, "StateChanged", QString::fromLatin1(state), on ? 1 : 0, 0, 0);
}

// Tells when the window that holds the focus changes, as window:activate and window:deactivate.
void QAtSpiBridge::trackWindow(QAccessibleInterface *iface) {
    QAccessibleInterface *top = QtPrivate::topLevelOf(iface);
    const QAccessible::Id id = top ? QAccessible::uniqueId(top) : 0;
    if (id == m_activeWindow)
        return;
    if (QAccessibleInterface *old = QAccessible::accessibleInterface(m_activeWindow))
        emitEvent(old, QtPrivate::kEventWindow, "Deactivate", old->text(QAccessible::Name), 0, 0, 0);
    m_activeWindow = id;
    if (top)
        emitEvent(top, QtPrivate::kEventWindow, "Activate", top->text(QAccessible::Name), 0, 0, 0);
}

void QAtSpiBridge::notify(QAccessibleEvent *event) {
    if (!m_connected || !event)
        return;
    const QAccessible::Event type = event->type();
    if (type == QAccessible::ObjectDestroyed) {
        // The object is going: only say so for an interface that was handed out, and make no new ones.
        QAccessibleInterface *iface = event->object() ? QtPrivate::existingAccessibleInterface(event->object())
                                                      : QAccessible::accessibleInterface(event->uniqueId());
        if (iface)
            emitStateChanged(iface, "defunct", true);
        return;
    }
    QAccessibleInterface *iface = event->accessibleInterface();
    if (!iface)
        return;
    switch (type) {
    case QAccessible::Focus:
        trackWindow(iface);
        emitStateChanged(iface, "focused", true);
        emitEvent(iface, QtPrivate::kEventFocus, "Focus", QString(), 0, 0, 0);
        break;
    case QAccessible::StateChanged: {
        const QAccessible::State changed = static_cast<QAccessibleStateChangeEvent *>(event)->changedStates();
        const QAccessible::State now = iface->state();
        if (changed.checked || changed.checkStateMixed) {
            emitStateChanged(iface, "checked", now.checked);
            emitStateChanged(iface, "indeterminate", now.checkStateMixed);
        }
        if (changed.disabled) {
            emitStateChanged(iface, "enabled", !now.disabled);
            emitStateChanged(iface, "sensitive", !now.disabled);
        }
        if (changed.focused)
            emitStateChanged(iface, "focused", now.focused);
        if (changed.selected)
            emitStateChanged(iface, "selected", now.selected);
        if (changed.pressed)
            emitStateChanged(iface, "pressed", now.pressed);
        if (changed.expanded || changed.collapsed) {
            emitStateChanged(iface, "expanded", now.expanded);
            emitStateChanged(iface, "collapsed", now.collapsed);
        }
        if (changed.readOnly) {
            emitStateChanged(iface, "read-only", now.readOnly);
            emitStateChanged(iface, "editable", !now.readOnly);
        }
        if (changed.busy)
            emitStateChanged(iface, "busy", now.busy);
        if (changed.active)
            emitStateChanged(iface, "active", now.active);
        if (changed.invisible) {
            emitStateChanged(iface, "visible", !now.invisible);
            emitStateChanged(iface, "showing", !now.invisible);
        }
        if (changed.modal)
            emitStateChanged(iface, "modal", now.modal);
        break;
    }
    case QAccessible::NameChanged:
        emitEvent(iface, QtPrivate::kEventObject, "PropertyChange", QStringLiteral("accessible-name"), 0, 0,
                  iface->text(QAccessible::Name));
        break;
    case QAccessible::DescriptionChanged:
        emitEvent(iface, QtPrivate::kEventObject, "PropertyChange", QStringLiteral("accessible-description"), 0, 0,
                  iface->text(QAccessible::Description));
        break;
    case QAccessible::ValueChanged: {
        QVariant value;
        if (QAccessibleValueInterface *v = iface->valueInterface())
            value = v->currentValue().toDouble();
        else
            value = iface->text(QAccessible::Value);
        emitEvent(iface, QtPrivate::kEventObject, "PropertyChange", QStringLiteral("accessible-value"), 0, 0, value);
        break;
    }
    case QAccessible::ObjectShow:
    case QAccessible::ObjectHide: {
        const bool shown = type == QAccessible::ObjectShow;
        emitStateChanged(iface, "showing", shown);
        emitStateChanged(iface, "visible", shown);
        QAccessibleInterface *p = iface->parent();
        if (p && p->role() == QAccessible::Application) {
            emitEvent(p, QtPrivate::kEventObject, "ChildrenChanged",
                      shown ? QStringLiteral("add") : QStringLiteral("remove"), shown ? p->indexOfChild(iface) : -1, 0,
                      QVariant::fromValue(reference(iface)));
            emitEvent(iface, QtPrivate::kEventWindow, shown ? "Create" : "Destroy", iface->text(QAccessible::Name), 0,
                      0, 0);
        }
        break;
    }
    case QAccessible::ObjectCreated:
        if (QAccessibleInterface *p = iface->parent())
            emitEvent(p, QtPrivate::kEventObject, "ChildrenChanged", QStringLiteral("add"), p->indexOfChild(iface), 0,
                      QVariant::fromValue(reference(iface)));
        break;
    case QAccessible::ObjectReorder:
        emitEvent(iface, QtPrivate::kEventObject, "ChildrenChanged", QStringLiteral("add"), -1, 0,
                  QVariant::fromValue(reference(iface)));
        break;
    case QAccessible::TextInserted: {
        const auto *e = static_cast<QAccessibleTextInsertEvent *>(event);
        emitEvent(iface, QtPrivate::kEventObject, "TextChanged", QStringLiteral("insert"), e->changePosition(),
                  static_cast<int>(e->textInserted().size()), e->textInserted());
        break;
    }
    case QAccessible::TextRemoved: {
        const auto *e = static_cast<QAccessibleTextRemoveEvent *>(event);
        emitEvent(iface, QtPrivate::kEventObject, "TextChanged", QStringLiteral("delete"), e->changePosition(),
                  static_cast<int>(e->textRemoved().size()), e->textRemoved());
        break;
    }
    case QAccessible::TextUpdated: {
        const auto *e = static_cast<QAccessibleTextUpdateEvent *>(event);
        if (!e->textRemoved().isEmpty())
            emitEvent(iface, QtPrivate::kEventObject, "TextChanged", QStringLiteral("delete"), e->changePosition(),
                      static_cast<int>(e->textRemoved().size()), e->textRemoved());
        if (!e->textInserted().isEmpty())
            emitEvent(iface, QtPrivate::kEventObject, "TextChanged", QStringLiteral("insert"), e->changePosition(),
                      static_cast<int>(e->textInserted().size()), e->textInserted());
        break;
    }
    case QAccessible::TextCaretMoved:
        emitEvent(iface, QtPrivate::kEventObject, "TextCaretMoved", QString(),
                  static_cast<QAccessibleTextCursorEvent *>(event)->cursorPosition(), 0, QString());
        break;
    case QAccessible::TextSelectionChanged:
        emitEvent(iface, QtPrivate::kEventObject, "TextSelectionChanged", QString(), 0, 0, QString());
        break;
    case QAccessible::Selection:
    case QAccessible::SelectionAdd:
    case QAccessible::SelectionRemove:
    case QAccessible::SelectionWithin: {
        // The event is about the item; the container's selection changed.
        QAccessibleInterface *container =
            event->child() >= 0 ? QAccessible::queryAccessibleInterface(event->object()) : iface;
        if (container)
            emitEvent(container, QtPrivate::kEventObject, "SelectionChanged", QString(), 0, 0, QString());
        if (type != QAccessible::SelectionWithin)
            emitStateChanged(iface, "selected", iface->state().selected);
        break;
    }
    case QAccessible::ActiveDescendantChanged:
        if (QAccessibleInterface *focus = iface->focusChild())
            emitEvent(iface, QtPrivate::kEventObject, "ActiveDescendantChanged", QString(), iface->indexOfChild(focus),
                      0, QVariant::fromValue(reference(focus)));
        break;
    case QAccessible::Announcement: {
        const auto *e = static_cast<QAccessibleAnnouncementEvent *>(event);
        const int politeness = e->politeness() == QAccessible::AnnouncementPoliteness::Assertive ? 2 : 1;
        emitEvent(iface, QtPrivate::kEventObject, "Announcement", QString(), politeness, 0, e->message());
        break;
    }
    case QAccessible::PopupMenuStart:
    case QAccessible::DialogStart:
        emitStateChanged(iface, "showing", true);
        break;
    case QAccessible::PopupMenuEnd:
    case QAccessible::DialogEnd:
        emitStateChanged(iface, "showing", false);
        break;
    case QAccessible::LocationChanged:
        emitEvent(iface, QtPrivate::kEventObject, "BoundsChanged", QString(), 0, 0,
                  QVariant::fromValue(
                      AtSpiRect{iface->rect().x(), iface->rect().y(), iface->rect().width(), iface->rect().height()}));
        break;
    default:
        break;
    }
}

#include "moc_qatspibridge_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
