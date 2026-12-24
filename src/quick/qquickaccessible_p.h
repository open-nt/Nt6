// MIT License - see LICENSE
#pragma once

// Accessibility of Nt Quick: the Accessible attached type of QML, and the interfaces of items and windows for
// assistive technologies.

#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtGui/qaccessible.h>

class QQuickItem;
class QQuickWindow;

// Accessible: the attached properties that say what an item is to assistive technologies.
class QQuickAccessibleAttached : public QObject {
    Q_OBJECT
    Q_PROPERTY(Role role READ role WRITE setRole NOTIFY roleChanged)
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(QString description READ description WRITE setDescription NOTIFY descriptionChanged)
    Q_PROPERTY(QString id READ id WRITE setId NOTIFY idChanged)
    Q_PROPERTY(bool ignored READ ignored WRITE setIgnored NOTIFY ignoredChanged)
    Q_PROPERTY(bool checkable READ checkable WRITE setCheckable NOTIFY checkableChanged)
    Q_PROPERTY(bool checked READ checked WRITE setChecked NOTIFY checkedChanged)
    Q_PROPERTY(bool editable READ editable WRITE setEditable NOTIFY editableChanged)
    Q_PROPERTY(bool focusable READ focusable WRITE setFocusable NOTIFY focusableChanged)
    Q_PROPERTY(bool focused READ focused WRITE setFocused NOTIFY focusedChanged)
    Q_PROPERTY(bool multiLine READ multiLine WRITE setMultiLine NOTIFY multiLineChanged)
    Q_PROPERTY(bool readOnly READ readOnly WRITE setReadOnly NOTIFY readOnlyChanged)
    Q_PROPERTY(bool selected READ selected WRITE setSelected NOTIFY selectedChanged)
    Q_PROPERTY(bool selectable READ selectable WRITE setSelectable NOTIFY selectableChanged)
    Q_PROPERTY(bool pressed READ pressed WRITE setPressed NOTIFY pressedChanged)
    Q_PROPERTY(bool checkStateMixed READ checkStateMixed WRITE setCheckStateMixed NOTIFY checkStateMixedChanged)
    Q_PROPERTY(bool defaultButton READ defaultButton WRITE setDefaultButton NOTIFY defaultButtonChanged)
    Q_PROPERTY(bool passwordEdit READ passwordEdit WRITE setPasswordEdit NOTIFY passwordEditChanged)
    Q_PROPERTY(bool selectableText READ selectableText WRITE setSelectableText NOTIFY selectableTextChanged)
    Q_PROPERTY(bool searchEdit READ searchEdit WRITE setSearchEdit NOTIFY searchEditChanged)

public:
    // The roles of QAccessible, for "Accessible.Button" and the like in QML.
    enum Role {
        NoRole = QAccessible::NoRole,
        TitleBar = QAccessible::TitleBar,
        MenuBar = QAccessible::MenuBar,
        ScrollBar = QAccessible::ScrollBar,
        Grip = QAccessible::Grip,
        Sound = QAccessible::Sound,
        Cursor = QAccessible::Cursor,
        Caret = QAccessible::Caret,
        AlertMessage = QAccessible::AlertMessage,
        Window = QAccessible::Window,
        Client = QAccessible::Client,
        PopupMenu = QAccessible::PopupMenu,
        MenuItem = QAccessible::MenuItem,
        ToolTip = QAccessible::ToolTip,
        Application = QAccessible::Application,
        Document = QAccessible::Document,
        Pane = QAccessible::Pane,
        Chart = QAccessible::Chart,
        Dialog = QAccessible::Dialog,
        Border = QAccessible::Border,
        Grouping = QAccessible::Grouping,
        Separator = QAccessible::Separator,
        ToolBar = QAccessible::ToolBar,
        StatusBar = QAccessible::StatusBar,
        Table = QAccessible::Table,
        ColumnHeader = QAccessible::ColumnHeader,
        RowHeader = QAccessible::RowHeader,
        Column = QAccessible::Column,
        Row = QAccessible::Row,
        Cell = QAccessible::Cell,
        Link = QAccessible::Link,
        HelpBalloon = QAccessible::HelpBalloon,
        Assistant = QAccessible::Assistant,
        List = QAccessible::List,
        ListItem = QAccessible::ListItem,
        Tree = QAccessible::Tree,
        TreeItem = QAccessible::TreeItem,
        PageTab = QAccessible::PageTab,
        PropertyPage = QAccessible::PropertyPage,
        Indicator = QAccessible::Indicator,
        Graphic = QAccessible::Graphic,
        StaticText = QAccessible::StaticText,
        EditableText = QAccessible::EditableText,
        Button = QAccessible::Button,
        CheckBox = QAccessible::CheckBox,
        RadioButton = QAccessible::RadioButton,
        ComboBox = QAccessible::ComboBox,
        ProgressBar = QAccessible::ProgressBar,
        Dial = QAccessible::Dial,
        HotkeyField = QAccessible::HotkeyField,
        Slider = QAccessible::Slider,
        SpinBox = QAccessible::SpinBox,
        Canvas = QAccessible::Canvas,
        Animation = QAccessible::Animation,
        Equation = QAccessible::Equation,
        ButtonDropDown = QAccessible::ButtonDropDown,
        ButtonMenu = QAccessible::ButtonMenu,
        ButtonDropGrid = QAccessible::ButtonDropGrid,
        Whitespace = QAccessible::Whitespace,
        PageTabList = QAccessible::PageTabList,
        Clock = QAccessible::Clock,
        Splitter = QAccessible::Splitter,
        LayeredPane = QAccessible::LayeredPane,
        Terminal = QAccessible::Terminal,
        Desktop = QAccessible::Desktop,
        Paragraph = QAccessible::Paragraph,
        WebDocument = QAccessible::WebDocument,
        Section = QAccessible::Section,
        Notification = QAccessible::Notification,
        ColorChooser = QAccessible::ColorChooser,
        Footer = QAccessible::Footer,
        Form = QAccessible::Form,
        Heading = QAccessible::Heading,
        Note = QAccessible::Note,
        ComplementaryContent = QAccessible::ComplementaryContent,
        BlockQuote = QAccessible::BlockQuote
    };
    Q_ENUM(Role)

    // AnnouncementPoliteness, for Accessible.announce().
    enum Politeness { Polite = 0, Assertive = 1 };
    Q_ENUM(Politeness)

    explicit QQuickAccessibleAttached(QObject *parent);
    ~QQuickAccessibleAttached() override;

    static QQuickAccessibleAttached *qmlAttachedProperties(QObject *object);
    // The attached object of `item`, or nullptr if QML never made one.
    static QQuickAccessibleAttached *attachedOf(const QObject *item);

    Role role() const { return m_role; }
    void setRole(Role role);
    bool roleSet() const { return m_roleSet; }
    QString name() const { return m_name; }
    void setName(const QString &name);
    bool nameSet() const { return m_nameSet; }
    QString description() const { return m_description; }
    void setDescription(const QString &description);
    QString id() const { return m_id; }
    void setId(const QString &id);
    bool ignored() const { return m_ignored; }
    void setIgnored(bool ignored);

    bool checkable() const { return m_state.checkable; }
    void setCheckable(bool on);
    bool checked() const { return m_state.checked; }
    void setChecked(bool on);
    bool editable() const { return m_state.editable; }
    void setEditable(bool on);
    bool focusable() const { return m_state.focusable; }
    void setFocusable(bool on);
    bool focused() const { return m_state.focused; }
    void setFocused(bool on);
    bool multiLine() const { return m_state.multiLine; }
    void setMultiLine(bool on);
    bool readOnly() const { return m_state.readOnly; }
    void setReadOnly(bool on);
    bool selected() const { return m_state.selected; }
    void setSelected(bool on);
    bool selectable() const { return m_state.selectable; }
    void setSelectable(bool on);
    bool pressed() const { return m_state.pressed; }
    void setPressed(bool on);
    bool checkStateMixed() const { return m_state.checkStateMixed; }
    void setCheckStateMixed(bool on);
    bool defaultButton() const { return m_state.defaultButton; }
    void setDefaultButton(bool on);
    bool passwordEdit() const { return m_state.passwordEdit; }
    void setPasswordEdit(bool on);
    bool selectableText() const { return m_state.selectableText; }
    void setSelectableText(bool on);
    bool searchEdit() const { return m_state.searchEdit; }
    void setSearchEdit(bool on);

    // The states set in QML.
    QAccessible::State state() const { return m_state; }

    // Emits the signal of the action `name`, if QML connected to it; returns whether it did.
    bool doAction(const QString &name);
    // Whether QML handles the action `name`.
    bool handles(const QString &name) const;

    Q_INVOKABLE void announce(const QString &message, int politeness = 0);

signals:
    void roleChanged();
    void nameChanged();
    void descriptionChanged();
    void idChanged();
    void ignoredChanged();
    void checkableChanged(bool value);
    void checkedChanged(bool value);
    void editableChanged(bool value);
    void focusableChanged(bool value);
    void focusedChanged(bool value);
    void multiLineChanged(bool value);
    void readOnlyChanged(bool value);
    void selectedChanged(bool value);
    void selectableChanged(bool value);
    void pressedChanged(bool value);
    void checkStateMixedChanged(bool value);
    void defaultButtonChanged(bool value);
    void passwordEditChanged(bool value);
    void selectableTextChanged(bool value);
    void searchEditChanged(bool value);

    void pressAction();
    void toggleAction();
    void increaseAction();
    void decreaseAction();
    void scrollUpAction();
    void scrollDownAction();
    void scrollLeftAction();
    void scrollRightAction();
    void previousPageAction();
    void nextPageAction();

private:
    void stateChanged(void (*mark)(QAccessible::State &));

    QAccessible::State m_state;
    QString m_name;
    QString m_description;
    QString m_id;
    Role m_role = NoRole;
    bool m_roleSet = false;
    bool m_nameSet = false;
    bool m_ignored = false;
};

// Turns the notify signals of items into accessibility events: the receiver of the connections that
// QAccessibleQuickItem makes, so that they go when the item does.
class QQuickAccessibleNotifier : public QObject {
    Q_OBJECT
public:
    static QQuickAccessibleNotifier *instance();
    // Connects the notify signals of `item` that assistive technologies care about, once.
    static void watch(QQuickItem *item);

public slots:
    void checkedChanged();
    void valueChanged();
    void textChanged();
    void nameChanged();
};

namespace QtPrivate {

// Registers the interfaces of items and windows with QAccessible; QQuickWindow calls it.
void registerQuickAccessibility();
// Tells assistive technologies that the item with the active focus of `window` changed.
void notifyQuickAccessibleFocus(QQuickWindow *window);
// Whether `item` is in the tree of interfaces itself (else its accessible children take its place).
bool isAccessibleQuickItem(const QQuickItem *item);

} // namespace QtPrivate
