// MIT License - see LICENSE
#pragma once

#include <QtCore/qflags.h>
#include <QtCore/qlist.h>
#include <QtCore/qnamespace.h>
#include <QtCore/qobject.h>
#include <QtCore/qpoint.h>
#include <QtCore/qrect.h>
#include <QtCore/qsize.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qvariant.h>
#include <QtGui/qcolor.h>

#include <cstring>
#include <utility>

class QAccessibleInterface;
class QAccessibleEvent;
class QAccessibleTextInterface;
class QAccessibleEditableTextInterface;
class QAccessibleValueInterface;
class QAccessibleActionInterface;
class QAccessibleImageInterface;
class QAccessibleTableInterface;
class QAccessibleTableCellInterface;
class QAccessibleTableModelChangeEvent;
class QAccessibleHyperlinkInterface;
class QAccessibleSelectionInterface;
class QAccessibleAttributesInterface;
class QWindow;

class QAccessible {
    Q_GADGET
public:
    enum Event {
        SoundPlayed = 0x0001,
        Alert = 0x0002,
        ForegroundChanged = 0x0003,
        MenuStart = 0x0004,
        MenuEnd = 0x0005,
        PopupMenuStart = 0x0006,
        PopupMenuEnd = 0x0007,
        ContextHelpStart = 0x000C,
        ContextHelpEnd = 0x000D,
        DragDropStart = 0x000E,
        DragDropEnd = 0x000F,
        DialogStart = 0x0010,
        DialogEnd = 0x0011,
        ScrollingStart = 0x0012,
        ScrollingEnd = 0x0013,
        MenuCommand = 0x0018,
        ActionChanged = 0x0101,
        ActiveDescendantChanged = 0x0102,
        AttributeChanged = 0x0103,
        DocumentContentChanged = 0x0104,
        DocumentLoadComplete = 0x0105,
        DocumentLoadStopped = 0x0106,
        DocumentReload = 0x0107,
        HyperlinkEndIndexChanged = 0x0108,
        HyperlinkNumberOfAnchorsChanged = 0x0109,
        HyperlinkSelectedLinkChanged = 0x010A,
        HypertextLinkActivated = 0x010B,
        HypertextLinkSelected = 0x010C,
        HyperlinkStartIndexChanged = 0x010D,
        HypertextChanged = 0x010E,
        HypertextNLinksChanged = 0x010F,
        ObjectAttributeChanged = 0x0110,
        PageChanged = 0x0111,
        SectionChanged = 0x0112,
        TableCaptionChanged = 0x0113,
        TableColumnDescriptionChanged = 0x0114,
        TableColumnHeaderChanged = 0x0115,
        TableModelChanged = 0x0116,
        TableRowDescriptionChanged = 0x0117,
        TableRowHeaderChanged = 0x0118,
        TableSummaryChanged = 0x0119,
        TextAttributeChanged = 0x011A,
        TextCaretMoved = 0x011B,
        TextColumnChanged = 0x011D,
        TextInserted = 0x011E,
        TextRemoved = 0x011F,
        TextUpdated = 0x0120,
        TextSelectionChanged = 0x0121,
        VisibleDataChanged = 0x0122,
        ObjectCreated = 0x8000,
        ObjectDestroyed = 0x8001,
        ObjectShow = 0x8002,
        ObjectHide = 0x8003,
        ObjectReorder = 0x8004,
        Focus = 0x8005,
        Selection = 0x8006,
        SelectionAdd = 0x8007,
        SelectionRemove = 0x8008,
        SelectionWithin = 0x8009,
        StateChanged = 0x800A,
        LocationChanged = 0x800B,
        NameChanged = 0x800C,
        DescriptionChanged = 0x800D,
        ValueChanged = 0x800E,
        ParentChanged = 0x800F,
        HelpChanged = 0x80A0,
        DefaultActionChanged = 0x80B0,
        AcceleratorChanged = 0x80C0,
        Announcement = 0x80D0,
        IdentifierChanged = 0x80E0,
        InvalidEvent
    };
    Q_ENUM(Event)

    struct State {
        quint64 disabled : 1;
        quint64 selected : 1;
        quint64 focusable : 1;
        quint64 focused : 1;
        quint64 pressed : 1;
        quint64 checkable : 1;
        quint64 checked : 1;
        quint64 checkStateMixed : 1;
        quint64 readOnly : 1;
        quint64 hotTracked : 1;
        quint64 defaultButton : 1;
        quint64 expanded : 1;
        quint64 collapsed : 1;
        quint64 busy : 1;
        quint64 expandable : 1;
        quint64 marqueed : 1;
        quint64 animated : 1;
        quint64 invisible : 1;
        quint64 offscreen : 1;
        quint64 sizeable : 1;
        quint64 movable : 1;
        quint64 selfVoicing : 1;
        quint64 selectable : 1;
        quint64 linked : 1;
        quint64 traversed : 1;
        quint64 multiSelectable : 1;
        quint64 extSelectable : 1;
        quint64 passwordEdit : 1;
        quint64 hasPopup : 1;
        quint64 modal : 1;
        quint64 active : 1;
        quint64 invalid : 1;
        quint64 editable : 1;
        quint64 multiLine : 1;
        quint64 selectableText : 1;
        quint64 supportsAutoCompletion : 1;
        quint64 searchEdit : 1;
        quint64 qt_reserved : 27;

        State() { std::memset(static_cast<void *>(this), 0, sizeof(State)); }
        friend bool operator==(const State &first, const State &second) {
            return std::memcmp(&first, &second, sizeof(State)) == 0;
        }
        friend bool operator!=(const State &first, const State &second) { return !(first == second); }
    };

    enum Role {
        NoRole = 0x00000000,
        TitleBar = 0x00000001,
        MenuBar = 0x00000002,
        ScrollBar = 0x00000003,
        Grip = 0x00000004,
        Sound = 0x00000005,
        Cursor = 0x00000006,
        Caret = 0x00000007,
        AlertMessage = 0x00000008,
        Window = 0x00000009,
        Client = 0x0000000A,
        PopupMenu = 0x0000000B,
        MenuItem = 0x0000000C,
        ToolTip = 0x0000000D,
        Application = 0x0000000E,
        Document = 0x0000000F,
        Pane = 0x00000010,
        Chart = 0x00000011,
        Dialog = 0x00000012,
        Border = 0x00000013,
        Grouping = 0x00000014,
        Separator = 0x00000015,
        ToolBar = 0x00000016,
        StatusBar = 0x00000017,
        Table = 0x00000018,
        ColumnHeader = 0x00000019,
        RowHeader = 0x0000001A,
        Column = 0x0000001B,
        Row = 0x0000001C,
        Cell = 0x0000001D,
        Link = 0x0000001E,
        HelpBalloon = 0x0000001F,
        Assistant = 0x00000020,
        List = 0x00000021,
        ListItem = 0x00000022,
        Tree = 0x00000023,
        TreeItem = 0x00000024,
        PageTab = 0x00000025,
        PropertyPage = 0x00000026,
        Indicator = 0x00000027,
        Graphic = 0x00000028,
        StaticText = 0x00000029,
        EditableText = 0x0000002A,
        Button = 0x0000002B,
        PushButton = Button,
        CheckBox = 0x0000002C,
        RadioButton = 0x0000002D,
        ComboBox = 0x0000002E,
        ProgressBar = 0x00000030,
        Dial = 0x00000031,
        HotkeyField = 0x00000032,
        Slider = 0x00000033,
        SpinBox = 0x00000034,
        Canvas = 0x00000035,
        Animation = 0x00000036,
        Equation = 0x00000037,
        ButtonDropDown = 0x00000038,
        ButtonMenu = 0x00000039,
        ButtonDropGrid = 0x0000003A,
        Whitespace = 0x0000003B,
        PageTabList = 0x0000003C,
        Clock = 0x0000003D,
        Splitter = 0x0000003E,
        LayeredPane = 0x00000080,
        Terminal = 0x00000081,
        Desktop = 0x00000082,
        Paragraph = 0x00000083,
        WebDocument = 0x00000084,
        Section = 0x00000085,
        Notification = 0x00000086,
        ColorChooser = 0x00000404,
        Footer = 0x0000040E,
        Form = 0x00000410,
        Heading = 0x00000414,
        Note = 0x0000041B,
        ComplementaryContent = 0x0000042C,
        BlockQuote = 0x00000431,
        UserRole = 0x0000ffff
    };
    Q_ENUM(Role)

    enum Text { Name = 0, Description, Value, Help, Accelerator, DebugDescription, Identifier, UserText = 0x0000ffff };

    enum RelationFlag {
        Label = 0x00000001,
        Labelled = 0x00000002,
        Controller = 0x00000004,
        Controlled = 0x00000008,
        DescriptionFor = 0x00000010,
        Described = 0x00000020,
        FlowsFrom = 0x00000040,
        FlowsTo = 0x00000080,
        AllRelations = 0xffffffff
    };
    Q_DECLARE_FLAGS(Relation, RelationFlag)

    enum InterfaceType {
        TextInterface,
        EditableTextInterface,
        ValueInterface,
        ActionInterface,
        ImageInterface,
        TableInterface,
        TableCellInterface,
        HyperlinkInterface,
        SelectionInterface,
        AttributesInterface
    };

    enum TextBoundaryType { CharBoundary, WordBoundary, SentenceBoundary, ParagraphBoundary, LineBoundary, NoBoundary };

    enum class Attribute { Custom, Level };
    Q_ENUM(Attribute)

    enum class AnnouncementPoliteness { Polite, Assertive };
    Q_ENUM(AnnouncementPoliteness)

    typedef QAccessibleInterface *(*InterfaceFactory)(const QString &key, QObject *object);
    typedef void (*UpdateHandler)(QAccessibleEvent *event);
    typedef void (*RootObjectHandler)(QObject *object);
    typedef unsigned Id;

    class ActivationObserver {
    public:
        virtual ~ActivationObserver();
        virtual void accessibilityActiveChanged(bool active) = 0;
    };

    static void installFactory(InterfaceFactory factory);
    static void removeFactory(InterfaceFactory factory);
    static UpdateHandler installUpdateHandler(UpdateHandler handler);
    static RootObjectHandler installRootObjectHandler(RootObjectHandler handler);
    static void installActivationObserver(ActivationObserver *observer);
    static void removeActivationObserver(ActivationObserver *observer);

    static QAccessibleInterface *queryAccessibleInterface(QObject *object);
    static Id uniqueId(QAccessibleInterface *iface);
    static QAccessibleInterface *accessibleInterface(Id uniqueId);
    static Id registerAccessibleInterface(QAccessibleInterface *iface);
    static void deleteAccessibleInterface(Id uniqueId);

    static void updateAccessibility(QAccessibleEvent *event);

    static bool isActive();
    static void setActive(bool active);
    static void setRootObject(QObject *object);

    static void cleanup();

private:
    QAccessible() = delete;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QAccessible::Relation)

class QAccessibleInterface {
protected:
    virtual ~QAccessibleInterface();

public:
    QAccessibleInterface() = default;
    QAccessibleInterface(const QAccessibleInterface &) = delete;
    QAccessibleInterface &operator=(const QAccessibleInterface &) = delete;

    virtual bool isValid() const = 0;
    virtual QObject *object() const = 0;
    virtual QWindow *window() const;

    virtual QList<std::pair<QAccessibleInterface *, QAccessible::Relation>>
    relations(QAccessible::Relation match = QAccessible::AllRelations) const;
    virtual QAccessibleInterface *focusChild() const;

    virtual QAccessibleInterface *childAt(int x, int y) const = 0;

    virtual QAccessibleInterface *parent() const = 0;
    virtual QAccessibleInterface *child(int index) const = 0;
    virtual int childCount() const = 0;
    virtual int indexOfChild(const QAccessibleInterface *child) const = 0;

    virtual QString text(QAccessible::Text t) const = 0;
    virtual void setText(QAccessible::Text t, const QString &text) = 0;
    virtual QRect rect() const = 0;
    virtual QAccessible::Role role() const = 0;
    virtual QAccessible::State state() const = 0;

    virtual QColor foregroundColor() const;
    virtual QColor backgroundColor() const;

    QAccessibleTextInterface *textInterface() {
        return static_cast<QAccessibleTextInterface *>(interface_cast(QAccessible::TextInterface));
    }
    QAccessibleEditableTextInterface *editableTextInterface() {
        return static_cast<QAccessibleEditableTextInterface *>(interface_cast(QAccessible::EditableTextInterface));
    }
    QAccessibleValueInterface *valueInterface() {
        return static_cast<QAccessibleValueInterface *>(interface_cast(QAccessible::ValueInterface));
    }
    QAccessibleActionInterface *actionInterface() {
        return static_cast<QAccessibleActionInterface *>(interface_cast(QAccessible::ActionInterface));
    }
    QAccessibleImageInterface *imageInterface() {
        return static_cast<QAccessibleImageInterface *>(interface_cast(QAccessible::ImageInterface));
    }
    QAccessibleTableInterface *tableInterface() {
        return static_cast<QAccessibleTableInterface *>(interface_cast(QAccessible::TableInterface));
    }
    QAccessibleTableCellInterface *tableCellInterface() {
        return static_cast<QAccessibleTableCellInterface *>(interface_cast(QAccessible::TableCellInterface));
    }
    QAccessibleHyperlinkInterface *hyperlinkInterface() {
        return static_cast<QAccessibleHyperlinkInterface *>(interface_cast(QAccessible::HyperlinkInterface));
    }
    QAccessibleSelectionInterface *selectionInterface() {
        return static_cast<QAccessibleSelectionInterface *>(interface_cast(QAccessible::SelectionInterface));
    }
    QAccessibleAttributesInterface *attributesInterface() {
        return static_cast<QAccessibleAttributesInterface *>(interface_cast(QAccessible::AttributesInterface));
    }

    virtual void virtual_hook(int id, void *data);
    virtual void *interface_cast(QAccessible::InterfaceType type);

private:
    friend class QAccessible;
};

class QAccessibleTextInterface {
public:
    virtual ~QAccessibleTextInterface();

    virtual void selection(int selectionIndex, int *startOffset, int *endOffset) const = 0;
    virtual int selectionCount() const = 0;
    virtual void addSelection(int startOffset, int endOffset) = 0;
    virtual void removeSelection(int selectionIndex) = 0;
    virtual void setSelection(int selectionIndex, int startOffset, int endOffset) = 0;

    virtual int cursorPosition() const = 0;
    virtual void setCursorPosition(int position) = 0;

    virtual QString text(int startOffset, int endOffset) const = 0;
    virtual QString textBeforeOffset(int offset, QAccessible::TextBoundaryType boundaryType, int *startOffset,
                                     int *endOffset) const;
    virtual QString textAfterOffset(int offset, QAccessible::TextBoundaryType boundaryType, int *startOffset,
                                    int *endOffset) const;
    virtual QString textAtOffset(int offset, QAccessible::TextBoundaryType boundaryType, int *startOffset,
                                 int *endOffset) const;
    virtual int characterCount() const = 0;

    virtual QRect characterRect(int offset) const = 0;
    virtual int offsetAtPoint(const QPoint &point) const = 0;

    virtual void scrollToSubstring(int startIndex, int endIndex) = 0;
    virtual QString attributes(int offset, int *startOffset, int *endOffset) const = 0;
};

class QAccessibleEditableTextInterface {
public:
    virtual ~QAccessibleEditableTextInterface();

    virtual void deleteText(int startOffset, int endOffset) = 0;
    virtual void insertText(int offset, const QString &text) = 0;
    virtual void replaceText(int startOffset, int endOffset, const QString &text) = 0;
};

class QAccessibleValueInterface {
public:
    virtual ~QAccessibleValueInterface();

    virtual QVariant currentValue() const = 0;
    virtual void setCurrentValue(const QVariant &value) = 0;
    virtual QVariant maximumValue() const = 0;
    virtual QVariant minimumValue() const = 0;
    virtual QVariant minimumStepSize() const = 0;
};

class QAccessibleTableCellInterface {
public:
    virtual ~QAccessibleTableCellInterface();

    virtual bool isSelected() const = 0;
    virtual QList<QAccessibleInterface *> columnHeaderCells() const = 0;
    virtual QList<QAccessibleInterface *> rowHeaderCells() const = 0;
    virtual int columnIndex() const = 0;
    virtual int rowIndex() const = 0;
    virtual int columnExtent() const = 0;
    virtual int rowExtent() const = 0;
    virtual QAccessibleInterface *table() const = 0;
};

class QAccessibleTableInterface {
public:
    virtual ~QAccessibleTableInterface();

    virtual QAccessibleInterface *caption() const = 0;
    virtual QAccessibleInterface *summary() const = 0;

    virtual QAccessibleInterface *cellAt(int row, int column) const = 0;
    virtual int selectedCellCount() const = 0;
    virtual QList<QAccessibleInterface *> selectedCells() const = 0;

    virtual QString columnDescription(int column) const = 0;
    virtual QString rowDescription(int row) const = 0;
    virtual int selectedColumnCount() const = 0;
    virtual int selectedRowCount() const = 0;
    virtual int columnCount() const = 0;
    virtual int rowCount() const = 0;
    virtual QList<int> selectedColumns() const = 0;
    virtual QList<int> selectedRows() const = 0;
    virtual bool isColumnSelected(int column) const = 0;
    virtual bool isRowSelected(int row) const = 0;
    virtual bool selectRow(int row) = 0;
    virtual bool selectColumn(int column) = 0;
    virtual bool unselectRow(int row) = 0;
    virtual bool unselectColumn(int column) = 0;

    virtual void modelChange(QAccessibleTableModelChangeEvent *event) = 0;
};

class QAccessibleActionInterface {
public:
    virtual ~QAccessibleActionInterface();

    virtual QStringList actionNames() const = 0;
    virtual QString localizedActionName(const QString &name) const;
    virtual QString localizedActionDescription(const QString &name) const;
    virtual void doAction(const QString &actionName) = 0;
    virtual QStringList keyBindingsForAction(const QString &actionName) const = 0;

    static const QString &pressAction();
    static const QString &increaseAction();
    static const QString &decreaseAction();
    static const QString &showMenuAction();
    static const QString &setFocusAction();
    static const QString &toggleAction();
    static QString scrollLeftAction();
    static QString scrollRightAction();
    static QString scrollUpAction();
    static QString scrollDownAction();
    static QString nextPageAction();
    static QString previousPageAction();
};

class QAccessibleImageInterface {
public:
    virtual ~QAccessibleImageInterface();

    virtual QString imageDescription() const = 0;
    virtual QSize imageSize() const = 0;
    virtual QPoint imagePosition() const = 0;
};

class QAccessibleHyperlinkInterface {
public:
    virtual ~QAccessibleHyperlinkInterface();

    virtual QString anchor() const = 0;
    virtual QString anchorTarget() const = 0;
    virtual int startIndex() const = 0;
    virtual int endIndex() const = 0;
    virtual bool isValid() const = 0;
};

class QAccessibleSelectionInterface {
public:
    virtual ~QAccessibleSelectionInterface();

    virtual int selectedItemCount() const = 0;
    virtual QList<QAccessibleInterface *> selectedItems() const = 0;
    virtual QAccessibleInterface *selectedItem(int selectionIndex) const;
    virtual bool isSelected(QAccessibleInterface *childItem) const;
    virtual bool select(QAccessibleInterface *childItem) = 0;
    virtual bool unselect(QAccessibleInterface *childItem) = 0;
    virtual bool selectAll() = 0;
    virtual bool clear() = 0;
};

class QAccessibleAttributesInterface {
public:
    virtual ~QAccessibleAttributesInterface();

    virtual QList<QAccessible::Attribute> attributeKeys() const = 0;
    virtual QVariant attributeValue(QAccessible::Attribute key) const = 0;
};

class QAccessibleEvent {
public:
    QAccessibleEvent(QObject *object, QAccessible::Event type);
    QAccessibleEvent(QAccessibleInterface *iface, QAccessible::Event type);
    virtual ~QAccessibleEvent();

    QAccessibleEvent(const QAccessibleEvent &) = delete;
    QAccessibleEvent &operator=(const QAccessibleEvent &) = delete;

    QAccessible::Event type() const { return m_type; }
    QObject *object() const { return m_object; }
    QAccessible::Id uniqueId() const;

    void setChild(int child) { m_child = child; }
    int child() const { return m_child; }

    virtual QAccessibleInterface *accessibleInterface() const;

protected:
    QAccessible::Event m_type;
    QObject *m_object = nullptr;
    int m_child = -1;
    QAccessible::Id m_uniqueId = 0;
};

class QAccessibleStateChangeEvent : public QAccessibleEvent {
public:
    QAccessibleStateChangeEvent(QObject *object, QAccessible::State state);
    QAccessibleStateChangeEvent(QAccessibleInterface *iface, QAccessible::State state);
    ~QAccessibleStateChangeEvent() override;

    QAccessible::State changedStates() const { return m_changedStates; }

protected:
    QAccessible::State m_changedStates;
};

class QAccessibleTextCursorEvent : public QAccessibleEvent {
public:
    QAccessibleTextCursorEvent(QObject *object, int cursorPosition);
    QAccessibleTextCursorEvent(QAccessibleInterface *iface, int cursorPosition);
    ~QAccessibleTextCursorEvent() override;

    void setCursorPosition(int position) { m_cursorPosition = position; }
    int cursorPosition() const { return m_cursorPosition; }

protected:
    int m_cursorPosition;
};

class QAccessibleTextSelectionEvent : public QAccessibleTextCursorEvent {
public:
    QAccessibleTextSelectionEvent(QObject *object, int start, int end);
    QAccessibleTextSelectionEvent(QAccessibleInterface *iface, int start, int end);
    ~QAccessibleTextSelectionEvent() override;

    void setSelection(int start, int end) {
        m_selectionStart = start;
        m_selectionEnd = end;
    }
    int selectionStart() const { return m_selectionStart; }
    int selectionEnd() const { return m_selectionEnd; }

protected:
    int m_selectionStart;
    int m_selectionEnd;
};

class QAccessibleTextInsertEvent : public QAccessibleTextCursorEvent {
public:
    QAccessibleTextInsertEvent(QObject *object, int position, const QString &text);
    QAccessibleTextInsertEvent(QAccessibleInterface *iface, int position, const QString &text);
    ~QAccessibleTextInsertEvent() override;

    QString textInserted() const { return m_text; }
    int changePosition() const { return m_position; }

protected:
    int m_position;
    QString m_text;
};

class QAccessibleTextRemoveEvent : public QAccessibleTextCursorEvent {
public:
    QAccessibleTextRemoveEvent(QObject *object, int position, const QString &text);
    QAccessibleTextRemoveEvent(QAccessibleInterface *iface, int position, const QString &text);
    ~QAccessibleTextRemoveEvent() override;

    QString textRemoved() const { return m_text; }
    int changePosition() const { return m_position; }

protected:
    int m_position;
    QString m_text;
};

class QAccessibleTextUpdateEvent : public QAccessibleTextCursorEvent {
public:
    QAccessibleTextUpdateEvent(QObject *object, int position, const QString &oldText, const QString &text);
    QAccessibleTextUpdateEvent(QAccessibleInterface *iface, int position, const QString &oldText, const QString &text);
    ~QAccessibleTextUpdateEvent() override;

    QString textRemoved() const { return m_oldText; }
    QString textInserted() const { return m_text; }
    int changePosition() const { return m_position; }

protected:
    int m_position;
    QString m_oldText;
    QString m_text;
};

class QAccessibleValueChangeEvent : public QAccessibleEvent {
public:
    QAccessibleValueChangeEvent(QObject *object, const QVariant &value);
    QAccessibleValueChangeEvent(QAccessibleInterface *iface, const QVariant &value);
    ~QAccessibleValueChangeEvent() override;

    void setValue(const QVariant &value) { m_value = value; }
    QVariant value() const { return m_value; }

protected:
    QVariant m_value;
};

class QAccessibleTableModelChangeEvent : public QAccessibleEvent {
public:
    enum ModelChangeType { ModelReset, DataChanged, RowsInserted, ColumnsInserted, RowsRemoved, ColumnsRemoved };

    QAccessibleTableModelChangeEvent(QObject *object, ModelChangeType changeType);
    QAccessibleTableModelChangeEvent(QAccessibleInterface *iface, ModelChangeType changeType);
    ~QAccessibleTableModelChangeEvent() override;

    void setModelChangeType(ModelChangeType changeType) { m_modelChangeType = changeType; }
    ModelChangeType modelChangeType() const { return m_modelChangeType; }

    void setFirstRow(int row) { m_firstRow = row; }
    void setFirstColumn(int column) { m_firstColumn = column; }
    void setLastRow(int row) { m_lastRow = row; }
    void setLastColumn(int column) { m_lastColumn = column; }
    int firstRow() const { return m_firstRow; }
    int firstColumn() const { return m_firstColumn; }
    int lastRow() const { return m_lastRow; }
    int lastColumn() const { return m_lastColumn; }

protected:
    ModelChangeType m_modelChangeType;
    int m_firstRow = -1;
    int m_firstColumn = -1;
    int m_lastRow = -1;
    int m_lastColumn = -1;
};

class QAccessibleAnnouncementEvent : public QAccessibleEvent {
public:
    QAccessibleAnnouncementEvent(QObject *object, const QString &message);
    QAccessibleAnnouncementEvent(QAccessibleInterface *iface, const QString &message);
    ~QAccessibleAnnouncementEvent() override;

    QString message() const { return m_message; }
    QAccessible::AnnouncementPoliteness politeness() const { return m_politeness; }
    void setPoliteness(QAccessible::AnnouncementPoliteness politeness) { m_politeness = politeness; }

protected:
    QString m_message;
    QAccessible::AnnouncementPoliteness m_politeness = QAccessible::AnnouncementPoliteness::Polite;
};

const char *qAccessibleRoleString(QAccessible::Role role);
const char *qAccessibleEventString(QAccessible::Event event);
