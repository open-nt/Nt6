// MIT License - see LICENSE
#include "qaccessible_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qhash.h>
#include <QtCore/qpointer.h>
#include <QtGui/qaccessibleobject.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qwindow.h>

#include <algorithm>
#include <cstdlib>
#include <memory>

/*!
    \class QAccessible
    \brief The QAccessible class holds the enumerations and static functions of accessibility, which make an
    application usable with assistive technologies such as screen readers.

    \since 4.0

    Assistive technologies see an application as a tree of objects that each implement QAccessibleInterface: a role
    (button, check box, editable text), names and descriptions, states (focused, checked, disabled), a position on
    the screen, and further interfaces for text, values and actions. queryAccessibleInterface() gives the interface of
    an object; Nt Widgets and Nt Quick provide interfaces for their standard widgets and items, and installFactory()
    adds interfaces for custom classes.

    When something changes, the object tells assistive technologies with updateAccessibility():

    \code
    if (QAccessible::isActive()) {
        QAccessibleValueChangeEvent event(this, m_value);
        QAccessible::updateAccessibility(&event);
    }
    \endcode

    On Linux the events and the tree reach assistive technologies such as Orca over AT-SPI2, the D-Bus protocol of the
    desktop's accessibility bus. Accessibility becomes active when the desktop says that an assistive technology is
    running (the \c IsEnabled or \c ScreenReaderEnabled property of \c org.a11y.Status), or always when the environment
    variable \c QT_LINUX_ACCESSIBILITY_ALWAYS_ON is set to \c 1. \c NO_AT_BRIDGE=1 turns the bridge off.

    \differences
    The platform bridge exists on Linux only (AT-SPI2 over D-Bus). On Windows (UI Automation), macOS (NSAccessibility),
    Android, the web and Zephyr there is none yet: the API works, and setActive() and installUpdateHandler() make the
    events reach a handler of the application, but no assistive technology sees them. There are no accessibility
    plugins (\c QAccessiblePlugin): interfaces come from installFactory() and from the modules.
    \c qAccessibleTextBoundaryHelper() and the QDebug operators are missing.
    \enddifferences

    \sa QAccessibleInterface, QAccessibleEvent, {Accessibility}
*/

/*!
    \enum QAccessible::Event
    \brief This enum type defines the events that updateAccessibility() reports.

    \value SoundPlayed A sound was played.
    \value Alert An alert was shown.
    \value ForegroundChanged A window came to the foreground.
    \value MenuStart A menu bar was entered.
    \value MenuEnd A menu bar was left.
    \value PopupMenuStart A popup menu was opened.
    \value PopupMenuEnd A popup menu was closed.
    \value ContextHelpStart Context help (What's This) began.
    \value ContextHelpEnd Context help ended.
    \value DragDropStart A drag and drop operation began.
    \value DragDropEnd A drag and drop operation ended.
    \value DialogStart A dialog was shown.
    \value DialogEnd A dialog was hidden.
    \value ScrollingStart Scrolling began.
    \value ScrollingEnd Scrolling ended.
    \value MenuCommand A menu item was triggered.
    \value ActionChanged An action changed.
    \value ActiveDescendantChanged The active descendant of the object changed.
    \value AttributeChanged An attribute changed.
    \value DocumentContentChanged The content of a document changed.
    \value DocumentLoadComplete A document finished loading.
    \value DocumentLoadStopped The loading of a document stopped.
    \value DocumentReload A document is reloaded.
    \value HyperlinkEndIndexChanged The end index of a link changed.
    \value HyperlinkNumberOfAnchorsChanged The number of anchors of a link changed.
    \value HyperlinkSelectedLinkChanged The selected link changed.
    \value HypertextLinkActivated A link was activated.
    \value HypertextLinkSelected A link was selected.
    \value HyperlinkStartIndexChanged The start index of a link changed.
    \value HypertextChanged The hypertext changed.
    \value HypertextNLinksChanged The number of links changed.
    \value ObjectAttributeChanged An attribute of the object changed.
    \value PageChanged The page changed.
    \value SectionChanged The section changed.
    \value TableCaptionChanged The caption of a table changed.
    \value TableColumnDescriptionChanged The description of a column changed.
    \value TableColumnHeaderChanged A column header changed.
    \value TableModelChanged The model of a table changed (QAccessibleTableModelChangeEvent).
    \value TableRowDescriptionChanged The description of a row changed.
    \value TableRowHeaderChanged A row header changed.
    \value TableSummaryChanged The summary of a table changed.
    \value TextAttributeChanged An attribute of text changed.
    \value TextCaretMoved The text cursor moved (QAccessibleTextCursorEvent).
    \value TextColumnChanged The column of the text cursor changed.
    \value TextInserted Text was inserted (QAccessibleTextInsertEvent).
    \value TextRemoved Text was removed (QAccessibleTextRemoveEvent).
    \value TextUpdated Text was replaced (QAccessibleTextUpdateEvent).
    \value TextSelectionChanged The text selection changed (QAccessibleTextSelectionEvent).
    \value VisibleDataChanged The visible data changed.
    \value ObjectCreated An object was created.
    \value ObjectDestroyed An object was destroyed.
    \value ObjectShow An object was shown.
    \value ObjectHide An object was hidden.
    \value ObjectReorder The children of an object were reordered.
    \value Focus An object got the keyboard focus.
    \value Selection The selection changed to one item.
    \value SelectionAdd An item was added to the selection.
    \value SelectionRemove An item was removed from the selection.
    \value SelectionWithin Several items of the selection changed.
    \value StateChanged The state of an object changed (QAccessibleStateChangeEvent).
    \value LocationChanged The position or size of an object changed.
    \value NameChanged The name of an object changed.
    \value DescriptionChanged The description of an object changed.
    \value ValueChanged The value of an object changed (QAccessibleValueChangeEvent).
    \value ParentChanged The parent of an object changed.
    \value HelpChanged The help text of an object changed.
    \value DefaultActionChanged The default action of an object changed.
    \value AcceleratorChanged The keyboard shortcut of an object changed.
    \value Announcement A message for the user to hear (QAccessibleAnnouncementEvent).
    \value IdentifierChanged The identifier of an object changed.
    \value InvalidEvent An invalid event.
*/

/*!
    \class QAccessible::State
    \brief The State struct holds the states of an accessible object, each in one bit.

    A default constructed State has every state cleared.

    \differences
    None.
    \enddifferences
*/

/*!
    \variable QAccessible::State::disabled
    \brief The object cannot be used.
*/
/*!
    \variable QAccessible::State::selected
    \brief The object is selected.
*/
/*!
    \variable QAccessible::State::focusable
    \brief The object can take the keyboard focus.
*/
/*!
    \variable QAccessible::State::focused
    \brief The object has the keyboard focus.
*/
/*!
    \variable QAccessible::State::pressed
    \brief The object is pressed.
*/
/*!
    \variable QAccessible::State::checkable
    \brief The object can be checked.
*/
/*!
    \variable QAccessible::State::checked
    \brief The object is checked.
*/
/*!
    \variable QAccessible::State::checkStateMixed
    \brief The object is partially checked.
*/
/*!
    \variable QAccessible::State::readOnly
    \brief The object cannot be changed.
*/
/*!
    \variable QAccessible::State::hotTracked
    \brief The object is under the mouse.
*/
/*!
    \variable QAccessible::State::defaultButton
    \brief The object is the default button.
*/
/*!
    \variable QAccessible::State::expanded
    \brief The object is expanded.
*/
/*!
    \variable QAccessible::State::collapsed
    \brief The object is collapsed.
*/
/*!
    \variable QAccessible::State::busy
    \brief The object is busy.
*/
/*!
    \variable QAccessible::State::expandable
    \brief The object can be expanded.
*/
/*!
    \variable QAccessible::State::marqueed
    \brief The object scrolls its content by itself.
*/
/*!
    \variable QAccessible::State::animated
    \brief The object changes its look by itself.
*/
/*!
    \variable QAccessible::State::invisible
    \brief The object is not visible.
*/
/*!
    \variable QAccessible::State::offscreen
    \brief The object is outside the visible area.
*/
/*!
    \variable QAccessible::State::sizeable
    \brief The object can be resized.
*/
/*!
    \variable QAccessible::State::movable
    \brief The object can be moved.
*/
/*!
    \variable QAccessible::State::selfVoicing
    \brief The object speaks for itself.
*/
/*!
    \variable QAccessible::State::selectable
    \brief The object can be selected.
*/
/*!
    \variable QAccessible::State::linked
    \brief The object is a link.
*/
/*!
    \variable QAccessible::State::traversed
    \brief The object is a visited link.
*/
/*!
    \variable QAccessible::State::multiSelectable
    \brief The object allows several of its children to be selected.
*/
/*!
    \variable QAccessible::State::extSelectable
    \brief The object allows ranges of its children to be selected.
*/
/*!
    \variable QAccessible::State::passwordEdit
    \brief The object takes a password and hides its text.
*/
/*!
    \variable QAccessible::State::hasPopup
    \brief The object opens a popup.
*/
/*!
    \variable QAccessible::State::modal
    \brief The object is modal.
*/
/*!
    \variable QAccessible::State::active
    \brief The object is active, as the active window is.
*/
/*!
    \variable QAccessible::State::invalid
    \brief The object is no longer valid.
*/
/*!
    \variable QAccessible::State::editable
    \brief The text of the object can be edited.
*/
/*!
    \variable QAccessible::State::multiLine
    \brief The object holds several lines of text.
*/
/*!
    \variable QAccessible::State::selectableText
    \brief The text of the object can be selected.
*/
/*!
    \variable QAccessible::State::supportsAutoCompletion
    \brief The object completes what is typed into it.
*/
/*!
    \variable QAccessible::State::searchEdit
    \brief The object is a search field.
*/
/*!
    \variable QAccessible::State::qt_reserved
    \internal
*/

/*!
    \fn QAccessible::State::State()
    Constructs a state with every state cleared.
*/

/*!
    \enum QAccessible::Role
    \brief This enum type defines the roles of accessible objects, which say what an object is.

    \value NoRole The object has no role.
    \value TitleBar The title bar of a window.
    \value MenuBar A menu bar.
    \value ScrollBar A scroll bar.
    \value Grip A grip to resize or move with.
    \value Sound An object that plays sound.
    \value Cursor The mouse pointer.
    \value Caret The text cursor.
    \value AlertMessage An alert.
    \value Window A top-level window.
    \value Client The area of a window that holds its widgets; the default role of widgets.
    \value PopupMenu A popup menu.
    \value MenuItem An item of a menu.
    \value ToolTip A tool tip.
    \value Application The application.
    \value Document A document.
    \value Pane A pane, such as a tab page or a scroll area.
    \value Chart A chart.
    \value Dialog A dialog.
    \value Border A border.
    \value Grouping A group of objects, such as a group box.
    \value Separator A separator.
    \value ToolBar A tool bar.
    \value StatusBar A status bar.
    \value Table A table.
    \value ColumnHeader The header of a column.
    \value RowHeader The header of a row.
    \value Column A column.
    \value Row A row.
    \value Cell A cell of a table.
    \value Link A link.
    \value HelpBalloon A balloon of help.
    \value Assistant An assistant.
    \value List A list.
    \value ListItem An item of a list.
    \value Tree A tree.
    \value TreeItem An item of a tree.
    \value PageTab A tab of a tab bar.
    \value PropertyPage A page of properties.
    \value Indicator An indicator.
    \value Graphic A picture.
    \value StaticText Text that cannot be edited, such as a label.
    \value EditableText Text that can be edited.
    \value Button A button.
    \value PushButton The same as Button.
    \value CheckBox A check box.
    \value RadioButton A radio button.
    \value ComboBox A combo box.
    \value ProgressBar A progress bar.
    \value Dial A dial.
    \value HotkeyField A field that takes a key sequence.
    \value Slider A slider.
    \value SpinBox A spin box.
    \value Canvas An area that is drawn on.
    \value Animation An animation.
    \value Equation An equation.
    \value ButtonDropDown A button that drops down a list.
    \value ButtonMenu A button that opens a menu.
    \value ButtonDropGrid A button that drops down a grid.
    \value Whitespace Blank space.
    \value PageTabList A list of tabs.
    \value Clock A clock.
    \value Splitter A splitter.
    \value LayeredPane A pane of layers.
    \value Terminal A terminal.
    \value Desktop The desktop.
    \value Paragraph A paragraph.
    \value WebDocument A web document.
    \value Section A section of a document.
    \value Notification A notification.
    \value ColorChooser A colour chooser.
    \value Footer A footer.
    \value Form A form.
    \value Heading A heading.
    \value Note A note.
    \value ComplementaryContent Content that complements the main content.
    \value BlockQuote A quotation.
    \value UserRole The first role of an application's own.
*/

/*!
    \enum QAccessible::Text
    \brief This enum type defines the texts of an accessible object.

    \value Name The name, which is what assistive technologies say first.
    \value Description A longer description.
    \value Value The value, such as the text of a line edit.
    \value Help Help on the object.
    \value Accelerator The keyboard shortcut.
    \value DebugDescription A description for debugging.
    \value Identifier An identifier that tests can find the object by.
    \value UserText The first text of an application's own.
*/

/*!
    \enum QAccessible::RelationFlag
    \brief This enum type defines the relations between accessible objects.

    \value Label The first object is the label of the second.
    \value Labelled The first object is labelled by the second.
    \value Controller The first object controls the second.
    \value Controlled The first object is controlled by the second.
    \value DescriptionFor The first object describes the second.
    \value Described The first object is described by the second.
    \value FlowsFrom The content of the first object comes after that of the second.
    \value FlowsTo The content of the first object goes on in the second.
    \value AllRelations Every relation.
*/

/*!
    \typedef QAccessible::Relation
    \brief A QFlags of QAccessible::RelationFlag values.
*/

/*!
    \enum QAccessible::InterfaceType
    \brief This enum type names the further interfaces that QAccessibleInterface::interface_cast() gives.

    \value TextInterface QAccessibleTextInterface.
    \value EditableTextInterface QAccessibleEditableTextInterface.
    \value ValueInterface QAccessibleValueInterface.
    \value ActionInterface QAccessibleActionInterface.
    \value ImageInterface QAccessibleImageInterface.
    \value TableInterface QAccessibleTableInterface.
    \value TableCellInterface QAccessibleTableCellInterface.
    \value HyperlinkInterface QAccessibleHyperlinkInterface.
    \value SelectionInterface QAccessibleSelectionInterface.
    \value AttributesInterface QAccessibleAttributesInterface.
*/

/*!
    \enum QAccessible::TextBoundaryType
    \brief This enum type defines the units of text that QAccessibleTextInterface::textAtOffset() and its kin give.

    \value CharBoundary One character.
    \value WordBoundary A word, or a run of white space, or one punctuation character.
    \value SentenceBoundary A sentence with the white space after it.
    \value ParagraphBoundary A paragraph with its line break.
    \value LineBoundary A line with its line break.
    \value NoBoundary The whole text.
*/

/*!
    \enum QAccessible::Attribute
    \brief This enum type defines the attributes of QAccessibleAttributesInterface.
    \since 6.8

    \value Custom Attributes of the application's own, as a QHash<QString, QString>.
    \value Level The level of a heading, as an \c int.
*/

/*!
    \enum QAccessible::AnnouncementPoliteness
    \brief This enum type defines how urgently an announcement is spoken.
    \since 6.8

    \value Polite The announcement waits until the assistive technology is done with what it says.
    \value Assertive The announcement interrupts what the assistive technology says.
*/

/*!
    \typedef QAccessible::InterfaceFactory
    \brief A function that makes the interface of an object: \c{QAccessibleInterface *factory(const QString &key,
    QObject *object)}. The key is the name of a class of the object; the factory returns \c nullptr for classes it
    does not know.
*/

/*!
    \typedef QAccessible::UpdateHandler
    \brief A function that gets the events of updateAccessibility(): \c{void handler(QAccessibleEvent *event)}.
*/

/*!
    \typedef QAccessible::RootObjectHandler
    \brief A function that gets the object of setRootObject(): \c{void handler(QObject *object)}.
*/

/*!
    \typedef QAccessible::Id
    \brief The unique number of an interface in the cache of interfaces.
*/

/*!
    \class QAccessible::ActivationObserver
    \brief The ActivationObserver class is told when accessibility becomes active or inactive.

    \differences
    None.
    \enddifferences

    \sa QAccessible::installActivationObserver()
*/

/*!
    Destroys the observer.
*/
QAccessible::ActivationObserver::~ActivationObserver() = default;

/*!
    \fn void QAccessible::ActivationObserver::accessibilityActiveChanged(bool active)
    Called when accessibility becomes active, \a active is \c true, or inactive.
*/

namespace {

struct Registry {
    QList<QAccessible::InterfaceFactory> factories; // installed, the latest first
    QList<QAccessible::InterfaceFactory> builtin;
    QList<QtPrivate::AccessibleWindowRoot> windowRoots;
    QList<QAccessible::ActivationObserver *> observers;
    QAccessible::UpdateHandler updateHandler = nullptr;
    QAccessible::RootObjectHandler rootObjectHandler = nullptr;
    bool active = false;

    QHash<QObject *, QAccessible::Id> objectToId;
    QHash<QAccessible::Id, QAccessibleInterface *> idToInterface;
    QHash<QAccessibleInterface *, QAccessible::Id> interfaceToId;
    QAccessible::Id lastId = 0;
    std::unique_ptr<QObject> guard; // the receiver of the destroyed() signals
    std::unique_ptr<QtPrivate::QPlatformAccessibility> platform;
    bool platformTried = false;
};

Registry &registry() {
    static Registry r;
    return r;
}

QAccessible::Id insert(QObject *object, QAccessibleInterface *iface) {
    Registry &r = registry();
    QAccessible::Id id = 0;
    do {
        id = ++r.lastId;
        if (id == 0)
            id = ++r.lastId;
    } while (r.idToInterface.contains(id));
    r.idToInterface.insert(id, iface);
    r.interfaceToId.insert(iface, id);
    if (object && !r.objectToId.contains(object)) {
        r.objectToId.insert(object, id);
        if (!r.guard)
            r.guard = std::make_unique<QObject>();
        QObject::connect(object, &QObject::destroyed, r.guard.get(), [object](QObject *) {
            Registry &reg = registry();
            const auto it = reg.objectToId.constFind(object);
            if (it == reg.objectToId.cend())
                return;
            const QAccessible::Id gone = it.value();
            reg.objectToId.erase(it);
            QAccessible::deleteAccessibleInterface(gone);
        });
    }
    return id;
}

} // namespace

namespace QtPrivate {

QPlatformAccessibility::~QPlatformAccessibility() = default;

void registerBuiltinAccessibleFactory(QAccessible::InterfaceFactory factory) {
    Registry &r = registry();
    if (!r.builtin.contains(factory))
        r.builtin.append(factory);
}

void registerAccessibleWindowRoot(AccessibleWindowRoot hook) {
    Registry &r = registry();
    if (!r.windowRoots.contains(hook))
        r.windowRoots.append(hook);
}

QObject *accessibleRootOfWindow(QWindow *window) {
    if (!window)
        return nullptr;
    for (AccessibleWindowRoot hook : registry().windowRoots)
        if (QObject *root = hook(window))
            return root;
    return nullptr;
}

QList<QObject *> accessibleTopLevelObjects() {
    QList<QObject *> list;
    for (QWindow *window : QGuiApplication::topLevelWindows()) {
        if (!window->isVisible())
            continue;
        if (QObject *root = accessibleRootOfWindow(window))
            if (!list.contains(root))
                list.append(root);
    }
    return list;
}

QAccessibleInterface *existingAccessibleInterface(QObject *object) {
    Registry &r = registry();
    const auto it = r.objectToId.constFind(object);
    return it == r.objectToId.cend() ? nullptr : r.idToInterface.value(it.value());
}

void initializePlatformAccessibility() {
    Registry &r = registry();
    if (r.platformTried)
        return;
    r.platformTried = true;
#ifdef NT_HAVE_ATSPI
    r.platform.reset(createAtSpiBridge());
#endif
}

QPlatformAccessibility *platformAccessibility() { return registry().platform.get(); }

void notifyAccessible(QObject *object, QAccessible::Event type) {
    if (!object || !QAccessible::isActive())
        return;
    QAccessibleEvent event(object, type);
    QAccessible::updateAccessibility(&event);
}

} // namespace QtPrivate

/*!
    Installs \a factory, which is asked for the interfaces of objects before the factories installed earlier and the
    built-in interfaces of Nt Widgets and Nt Quick.

    \sa removeFactory()
*/
void QAccessible::installFactory(InterfaceFactory factory) {
    if (!factory)
        return;
    Registry &r = registry();
    if (!r.factories.contains(factory))
        r.factories.prepend(factory);
}

/*!
    Removes \a factory. The interfaces it made stay in the cache until their objects are destroyed.
*/
void QAccessible::removeFactory(InterfaceFactory factory) { registry().factories.removeAll(factory); }

/*!
    Installs \a handler, which gets the events of updateAccessibility() in place of the platform's bridge, and returns
    the handler installed before. Pass \c nullptr to give the events to the bridge again.
*/
QAccessible::UpdateHandler QAccessible::installUpdateHandler(UpdateHandler handler) {
    UpdateHandler old = registry().updateHandler;
    registry().updateHandler = handler;
    return old;
}

/*!
    Installs \a handler, which gets the object of setRootObject() in place of the platform's bridge, and returns the
    handler installed before.
*/
QAccessible::RootObjectHandler QAccessible::installRootObjectHandler(RootObjectHandler handler) {
    RootObjectHandler old = registry().rootObjectHandler;
    registry().rootObjectHandler = handler;
    return old;
}

/*!
    \since 5.13
    Installs \a observer, which is told when accessibility becomes active or inactive. The observer is not owned.

    \sa removeActivationObserver(), isActive()
*/
void QAccessible::installActivationObserver(ActivationObserver *observer) {
    if (observer && !registry().observers.contains(observer))
        registry().observers.append(observer);
}

/*!
    \since 5.13
    Removes \a observer.
*/
void QAccessible::removeActivationObserver(ActivationObserver *observer) { registry().observers.removeAll(observer); }

/*!
    Returns the interface of \a object, or \c nullptr if it has none. The interface is kept in a cache and deleted when
    the object is destroyed; do not delete it.

    The factories are asked with the name of each class of the object, from the most derived class up; the
    application object gets a QAccessibleApplication.
*/
QAccessibleInterface *QAccessible::queryAccessibleInterface(QObject *object) {
    if (!object)
        return nullptr;
    Registry &r = registry();
    if (QAccessibleInterface *cached = QtPrivate::existingAccessibleInterface(object))
        return cached;
    // The installed factories, then the modules', for each class from the most derived one up.
    auto ask = [object](const QList<InterfaceFactory> &factories, const QString &key) -> QAccessibleInterface * {
        for (InterfaceFactory factory : factories)
            if (QAccessibleInterface *made = factory(key, object))
                return made;
        return nullptr;
    };
    QAccessibleInterface *iface = nullptr;
    for (const QMetaObject *mo = object->metaObject(); mo && !iface; mo = mo->superClass()) {
        const QString key = QString::fromLatin1(mo->className());
        iface = ask(r.factories, key);
        if (!iface)
            iface = ask(r.builtin, key);
    }
    if (!iface && object == QCoreApplication::instance() && qobject_cast<QGuiApplication *>(object))
        iface = new QAccessibleApplication;
    if (!iface)
        return nullptr;
    insert(object, iface);
    return iface;
}

/*!
    \since 5.2
    Returns the unique number of \a iface, registering it in the cache if it is not there yet. Returns 0 for
    \c nullptr.
*/
QAccessible::Id QAccessible::uniqueId(QAccessibleInterface *iface) {
    if (!iface)
        return 0;
    const Id id = registry().interfaceToId.value(iface);
    return id ? id : registerAccessibleInterface(iface);
}

/*!
    \since 5.2
    Returns the interface whose unique number is \a uniqueId, or \c nullptr if there is none.
*/
QAccessibleInterface *QAccessible::accessibleInterface(Id uniqueId) { return registry().idToInterface.value(uniqueId); }

/*!
    \since 5.2
    Registers \a iface in the cache, which takes it over, and returns its unique number. Interfaces that stand for
    parts of an object, such as the tabs of a tab bar, return \c nullptr from object() and are deleted with
    deleteAccessibleInterface(); an interface with an object is deleted when the object is destroyed.
*/
QAccessible::Id QAccessible::registerAccessibleInterface(QAccessibleInterface *iface) {
    if (!iface)
        return 0;
    const Id id = registry().interfaceToId.value(iface);
    return id ? id : insert(iface->object(), iface);
}

/*!
    \since 5.2
    Removes the interface whose unique number is \a uniqueId from the cache and deletes it.
*/
void QAccessible::deleteAccessibleInterface(Id uniqueId) {
    Registry &r = registry();
    QAccessibleInterface *iface = r.idToInterface.take(uniqueId);
    if (!iface)
        return;
    r.interfaceToId.remove(iface);
    for (auto it = r.objectToId.begin(); it != r.objectToId.end(); ++it) {
        if (it.value() == uniqueId) {
            r.objectToId.erase(it);
            break;
        }
    }
    delete iface;
}

/*!
    Tells assistive technologies about \a event. Nothing happens unless accessibility is active; call isActive() first
    to save the cost of making the event.

    \sa installUpdateHandler()
*/
void QAccessible::updateAccessibility(QAccessibleEvent *event) {
    Registry &r = registry();
    if (!event || !r.active)
        return;
    if (event->type() == TableModelChanged) {
        if (QAccessibleInterface *iface = event->accessibleInterface())
            if (QAccessibleTableInterface *table = iface->tableInterface())
                table->modelChange(static_cast<QAccessibleTableModelChangeEvent *>(event));
    }
    if (r.updateHandler) {
        r.updateHandler(event);
        return;
    }
    if (r.platform)
        r.platform->notifyAccessibilityUpdate(event);
}

/*!
    Returns \c true if an assistive technology may be listening, so that events are worth sending.

    \sa setActive()
*/
bool QAccessible::isActive() { return registry().active; }

/*!
    \since 5.0
    Makes accessibility active, \a active is \c true, or inactive, and tells the activation observers. The platform's
    bridge calls it when an assistive technology starts or stops; tests call it to get events without one.
*/
void QAccessible::setActive(bool active) {
    Registry &r = registry();
    if (r.active == active)
        return;
    r.active = active;
    const QList<ActivationObserver *> observers = r.observers;
    for (ActivationObserver *observer : observers)
        observer->accessibilityActiveChanged(active);
}

/*!
    Gives \a object, normally the application, to the platform's bridge as the root of the tree, or to the handler of
    installRootObjectHandler().
*/
void QAccessible::setRootObject(QObject *object) {
    Registry &r = registry();
    if (r.rootObjectHandler) {
        r.rootObjectHandler(object);
        return;
    }
    if (r.platform)
        r.platform->setRootObject(object);
}

/*!
    \internal
    Stops the platform's bridge and deletes every interface in the cache. QGuiApplication calls it when it is
    destroyed.
*/
void QAccessible::cleanup() {
    Registry &r = registry();
    r.platform.reset();
    r.platformTried = false;
    const QList<Id> ids = r.idToInterface.keys();
    for (Id id : ids)
        deleteAccessibleInterface(id);
    r.objectToId.clear();
    r.guard.reset();
}

/*!
    \class QAccessibleInterface
    \brief The QAccessibleInterface class is the interface of an object for assistive technologies.

    \since 4.0

    An interface gives the role, the texts and the states of its object, its position, and its place in the tree:
    its parent and children. Further interfaces, for text, values and actions, come from interface_cast() and the
    functions that wrap it, such as textInterface().

    Interfaces are made by QAccessible::queryAccessibleInterface() and kept in a cache; they are deleted by it, which
    is why the destructor is protected.

    \differences
    None.
    \enddifferences

    \sa QAccessibleObject, QAccessible
*/

/*!
    Destroys the interface.
*/
QAccessibleInterface::~QAccessibleInterface() = default;

/*!
    \fn QAccessibleInterface::QAccessibleInterface()
    Constructs an interface.
*/

/*!
    \fn bool QAccessibleInterface::isValid() const
    Returns \c true if the interface may be used, which it may not once its object is destroyed.
*/

/*!
    \fn QObject *QAccessibleInterface::object() const
    Returns the object of the interface, or \c nullptr for an interface that stands for a part of an object.
*/

/*!
    Returns the window that the object is shown in, or \c nullptr.
*/
QWindow *QAccessibleInterface::window() const { return nullptr; }

/*!
    Returns the objects that this one is related to by a relation of \a match, with the relation. The default
    returns none.
*/
QList<std::pair<QAccessibleInterface *, QAccessible::Relation>>
QAccessibleInterface::relations(QAccessible::Relation match) const {
    (void)match;
    return {};
}

/*!
    Returns the child that has the keyboard focus, or a child that holds it, or \c nullptr. The default returns
    \c nullptr.
*/
QAccessibleInterface *QAccessibleInterface::focusChild() const { return nullptr; }

/*!
    \fn QAccessibleInterface *QAccessibleInterface::childAt(int x, int y) const
    Returns the child at the point (\a x, \a y) in screen coordinates, or \c nullptr.
*/

/*!
    \fn QAccessibleInterface *QAccessibleInterface::parent() const
    Returns the parent in the tree, or \c nullptr for the application.
*/

/*!
    \fn QAccessibleInterface *QAccessibleInterface::child(int index) const
    Returns the child at \a index, or \c nullptr.
*/

/*!
    \fn int QAccessibleInterface::childCount() const
    Returns the number of children.
*/

/*!
    \fn int QAccessibleInterface::indexOfChild(const QAccessibleInterface *child) const
    Returns the index of \a child among the children, or -1.
*/

/*!
    \fn QString QAccessibleInterface::text(QAccessible::Text t) const
    Returns the text \a t of the object, such as its name.
*/

/*!
    \fn void QAccessibleInterface::setText(QAccessible::Text t, const QString &text)
    Sets the text \a t of the object to \a text, if it can be set.
*/

/*!
    \fn QRect QAccessibleInterface::rect() const
    Returns the geometry of the object in screen coordinates.
*/

/*!
    \fn QAccessible::Role QAccessibleInterface::role() const
    Returns the role of the object.
*/

/*!
    \fn QAccessible::State QAccessibleInterface::state() const
    Returns the states of the object.
*/

/*!
    Returns the colour of the object's text, or an invalid colour. The default returns an invalid colour.
*/
QColor QAccessibleInterface::foregroundColor() const { return QColor(); }

/*!
    Returns the colour of the object's background, or an invalid colour. The default returns an invalid colour.
*/
QColor QAccessibleInterface::backgroundColor() const { return QColor(); }

/*!
    \fn QAccessibleTextInterface *QAccessibleInterface::textInterface()
    Returns the text interface of the object, or \c nullptr.
*/

/*!
    \fn QAccessibleEditableTextInterface *QAccessibleInterface::editableTextInterface()
    Returns the editable text interface of the object, or \c nullptr.
*/

/*!
    \fn QAccessibleValueInterface *QAccessibleInterface::valueInterface()
    Returns the value interface of the object, or \c nullptr.
*/

/*!
    \fn QAccessibleActionInterface *QAccessibleInterface::actionInterface()
    Returns the action interface of the object, or \c nullptr.
*/

/*!
    \fn QAccessibleImageInterface *QAccessibleInterface::imageInterface()
    Returns the image interface of the object, or \c nullptr.
*/

/*!
    \fn QAccessibleTableInterface *QAccessibleInterface::tableInterface()
    Returns the table interface of the object, or \c nullptr.
*/

/*!
    \fn QAccessibleTableCellInterface *QAccessibleInterface::tableCellInterface()
    Returns the table cell interface of the object, or \c nullptr.
*/

/*!
    \fn QAccessibleHyperlinkInterface *QAccessibleInterface::hyperlinkInterface()
    Returns the hyperlink interface of the object, or \c nullptr.
*/

/*!
    \fn QAccessibleSelectionInterface *QAccessibleInterface::selectionInterface()
    \since 6.5
    Returns the selection interface of the object, or \c nullptr.
*/

/*!
    \fn QAccessibleAttributesInterface *QAccessibleInterface::attributesInterface()
    \since 6.8
    Returns the attributes interface of the object, or \c nullptr.
*/

/*!
    \internal
    Reserved for later functions; \a id names the function and \a data holds its arguments.
*/
void QAccessibleInterface::virtual_hook(int id, void *data) {
    (void)id;
    (void)data;
}

/*!
    Returns the further interface \a type of the object, or \c nullptr if it has none. Reimplement it to give the
    interfaces that the class implements:

    \code
    void *MyInterface::interface_cast(QAccessible::InterfaceType type) {
        if (type == QAccessible::ValueInterface)
            return static_cast<QAccessibleValueInterface *>(this);
        return QAccessibleWidget::interface_cast(type);
    }
    \endcode
*/
void *QAccessibleInterface::interface_cast(QAccessible::InterfaceType type) {
    (void)type;
    return nullptr;
}

/*!
    \class QAccessibleTextInterface
    \brief The QAccessibleTextInterface class gives the text of an object, its cursor and its selections.

    Offsets count characters (UTF-16 code units) from the start of the text.

    \differences
    The default textAtOffset(), textBeforeOffset() and textAfterOffset() find words and sentences with simple rules
    (letters and digits make words; '.', '!' and '?' end sentences) rather than the Unicode text segmentation.
    \enddifferences
*/

/*!
    Destroys the interface.
*/
QAccessibleTextInterface::~QAccessibleTextInterface() = default;

/*!
    \fn void QAccessibleTextInterface::selection(int selectionIndex, int *startOffset, int *endOffset) const
    Sets \a startOffset and \a endOffset to the bounds of the selection at \a selectionIndex, or both to 0 if there is
    none.
*/

/*!
    \fn int QAccessibleTextInterface::selectionCount() const
    Returns the number of selections.
*/

/*!
    \fn void QAccessibleTextInterface::addSelection(int startOffset, int endOffset)
    Selects the text from \a startOffset to \a endOffset as a further selection.
*/

/*!
    \fn void QAccessibleTextInterface::removeSelection(int selectionIndex)
    Removes the selection at \a selectionIndex.
*/

/*!
    \fn void QAccessibleTextInterface::setSelection(int selectionIndex, int startOffset, int endOffset)
    Changes the selection at \a selectionIndex to the text from \a startOffset to \a endOffset.
*/

/*!
    \fn int QAccessibleTextInterface::cursorPosition() const
    Returns the offset of the text cursor.
*/

/*!
    \fn void QAccessibleTextInterface::setCursorPosition(int position)
    Moves the text cursor to \a position.
*/

/*!
    \fn QString QAccessibleTextInterface::text(int startOffset, int endOffset) const
    Returns the text from \a startOffset to \a endOffset.
*/

/*!
    \fn int QAccessibleTextInterface::characterCount() const
    Returns the number of characters.
*/

/*!
    \fn QRect QAccessibleTextInterface::characterRect(int offset) const
    Returns the geometry of the character at \a offset in screen coordinates.
*/

/*!
    \fn int QAccessibleTextInterface::offsetAtPoint(const QPoint &point) const
    Returns the offset of the character at \a point in screen coordinates, or -1.
*/

/*!
    \fn void QAccessibleTextInterface::scrollToSubstring(int startIndex, int endIndex)
    Scrolls so that the text from \a startIndex to \a endIndex is visible.
*/

/*!
    \fn QString QAccessibleTextInterface::attributes(int offset, int *startOffset, int *endOffset) const
    Returns the text attributes at \a offset, as \c{"name:value;"} pairs, and sets \a startOffset and \a endOffset to
    the bounds of the text that has them.
*/

namespace {

enum class CharClass { Word, Space, Other };

CharClass classOf(QChar c) {
    if (c.isLetterOrNumber() || c == QLatin1Char('_'))
        return CharClass::Word;
    if (c.isSpace())
        return CharClass::Space;
    return CharClass::Other;
}

// The bounds [start, end) of the unit of `type` that holds the character at `offset` (0 <= offset < size).
std::pair<int, int> unitAt(const QString &text, int offset, QAccessible::TextBoundaryType type) {
    const int size = static_cast<int>(text.size());
    switch (type) {
    case QAccessible::CharBoundary: {
        int end = offset + 1;
        if (text.at(offset).isHighSurrogate() && end < size && text.at(end).isLowSurrogate())
            ++end;
        return {offset, end};
    }
    case QAccessible::WordBoundary: {
        const CharClass c = classOf(text.at(offset));
        if (c == CharClass::Other)
            return {offset, offset + 1};
        int start = offset;
        while (start > 0 && classOf(text.at(start - 1)) == c)
            --start;
        int end = offset + 1;
        while (end < size && classOf(text.at(end)) == c)
            ++end;
        return {start, end};
    }
    case QAccessible::SentenceBoundary: {
        auto endsSentence = [&](int i) {
            const QChar c = text.at(i);
            return c == QLatin1Char('.') || c == QLatin1Char('!') || c == QLatin1Char('?') || c == QLatin1Char('\n');
        };
        // A sentence runs to its final punctuation and the white space after it.
        auto sentenceEnd = [&](int from) {
            int i = from;
            while (i < size && !endsSentence(i))
                ++i;
            while (i < size && endsSentence(i))
                ++i;
            while (i < size && text.at(i).isSpace())
                ++i;
            return i;
        };
        int start = 0;
        int end = sentenceEnd(0);
        while (end <= offset && end < size) {
            start = end;
            end = sentenceEnd(start);
        }
        return {start, end};
    }
    case QAccessible::ParagraphBoundary:
    case QAccessible::LineBoundary: {
        int start = offset;
        while (start > 0 && text.at(start - 1) != QLatin1Char('\n'))
            --start;
        int end = offset;
        while (end < size && text.at(end) != QLatin1Char('\n'))
            ++end;
        if (end < size)
            ++end;
        return {start, end};
    }
    case QAccessible::NoBoundary:
        break;
    }
    return {0, size};
}

void setBounds(int *startOffset, int *endOffset, int start, int end) {
    if (startOffset)
        *startOffset = start;
    if (endOffset)
        *endOffset = end;
}

} // namespace

/*!
    Returns the unit of text of \a boundaryType before the one at \a offset, and sets \a startOffset and \a endOffset
    to its bounds. Returns an empty string, with both offsets at the start, if there is none.
*/
QString QAccessibleTextInterface::textBeforeOffset(int offset, QAccessible::TextBoundaryType boundaryType,
                                                   int *startOffset, int *endOffset) const {
    const QString all = text(0, characterCount());
    const int size = static_cast<int>(all.size());
    setBounds(startOffset, endOffset, 0, 0);
    if (size == 0 || boundaryType == QAccessible::NoBoundary)
        return QString();
    offset = std::clamp(offset, 0, size);
    const int at = offset == size ? size : unitAt(all, offset, boundaryType).first;
    if (at <= 0)
        return QString();
    const auto unit = unitAt(all, at - 1, boundaryType);
    setBounds(startOffset, endOffset, unit.first, unit.second);
    return all.mid(unit.first, unit.second - unit.first);
}

/*!
    Returns the unit of text of \a boundaryType after the one at \a offset, and sets \a startOffset and \a endOffset to
    its bounds. Returns an empty string, with both offsets at the end, if there is none.
*/
QString QAccessibleTextInterface::textAfterOffset(int offset, QAccessible::TextBoundaryType boundaryType,
                                                  int *startOffset, int *endOffset) const {
    const QString all = text(0, characterCount());
    const int size = static_cast<int>(all.size());
    setBounds(startOffset, endOffset, size, size);
    if (size == 0 || boundaryType == QAccessible::NoBoundary)
        return QString();
    offset = std::clamp(offset, 0, size);
    if (offset == size)
        return QString();
    const int after = unitAt(all, offset, boundaryType).second;
    if (after >= size)
        return QString();
    const auto unit = unitAt(all, after, boundaryType);
    setBounds(startOffset, endOffset, unit.first, unit.second);
    return all.mid(unit.first, unit.second - unit.first);
}

/*!
    Returns the unit of text of \a boundaryType that holds the character at \a offset, and sets \a startOffset and
    \a endOffset to its bounds. At the end of the text, it returns the last unit, but no character for
    QAccessible::CharBoundary.
*/
QString QAccessibleTextInterface::textAtOffset(int offset, QAccessible::TextBoundaryType boundaryType, int *startOffset,
                                               int *endOffset) const {
    QString all = text(0, characterCount());
    const int size = static_cast<int>(all.size());
    if (boundaryType == QAccessible::NoBoundary) {
        setBounds(startOffset, endOffset, 0, size);
        return all;
    }
    offset = std::clamp(offset, 0, size);
    if (size == 0 || (offset == size && boundaryType == QAccessible::CharBoundary)) {
        setBounds(startOffset, endOffset, offset, offset);
        return QString();
    }
    const auto unit = unitAt(all, offset == size ? size - 1 : offset, boundaryType);
    setBounds(startOffset, endOffset, unit.first, unit.second);
    return all.mid(unit.first, unit.second - unit.first);
}

/*!
    \class QAccessibleEditableTextInterface
    \brief The QAccessibleEditableTextInterface class changes the text of an object.

    \differences
    None.
    \enddifferences
*/

/*!
    Destroys the interface.
*/
QAccessibleEditableTextInterface::~QAccessibleEditableTextInterface() = default;

/*!
    \fn void QAccessibleEditableTextInterface::deleteText(int startOffset, int endOffset)
    Deletes the text from \a startOffset to \a endOffset.
*/

/*!
    \fn void QAccessibleEditableTextInterface::insertText(int offset, const QString &text)
    Inserts \a text at \a offset.
*/

/*!
    \fn void QAccessibleEditableTextInterface::replaceText(int startOffset, int endOffset, const QString &text)
    Replaces the text from \a startOffset to \a endOffset with \a text.
*/

/*!
    \class QAccessibleValueInterface
    \brief The QAccessibleValueInterface class gives the value of an object such as a slider, and its range.

    \differences
    None.
    \enddifferences
*/

/*!
    Destroys the interface.
*/
QAccessibleValueInterface::~QAccessibleValueInterface() = default;

/*!
    \fn QVariant QAccessibleValueInterface::currentValue() const
    Returns the value.
*/

/*!
    \fn void QAccessibleValueInterface::setCurrentValue(const QVariant &value)
    Sets the value to \a value.
*/

/*!
    \fn QVariant QAccessibleValueInterface::maximumValue() const
    Returns the largest value.
*/

/*!
    \fn QVariant QAccessibleValueInterface::minimumValue() const
    Returns the smallest value.
*/

/*!
    \fn QVariant QAccessibleValueInterface::minimumStepSize() const
    Returns the smallest step the value changes by, or 0 if it changes continuously.
*/

/*!
    \class QAccessibleTableCellInterface
    \brief The QAccessibleTableCellInterface class gives the place of a cell in its table.

    \differences
    None.
    \enddifferences
*/

/*!
    Destroys the interface.
*/
QAccessibleTableCellInterface::~QAccessibleTableCellInterface() = default;

/*!
    \fn bool QAccessibleTableCellInterface::isSelected() const
    Returns \c true if the cell is selected.
*/

/*!
    \fn QList<QAccessibleInterface *> QAccessibleTableCellInterface::columnHeaderCells() const
    Returns the header cells of the cell's column.
*/

/*!
    \fn QList<QAccessibleInterface *> QAccessibleTableCellInterface::rowHeaderCells() const
    Returns the header cells of the cell's row.
*/

/*!
    \fn int QAccessibleTableCellInterface::columnIndex() const
    Returns the column of the cell.
*/

/*!
    \fn int QAccessibleTableCellInterface::rowIndex() const
    Returns the row of the cell.
*/

/*!
    \fn int QAccessibleTableCellInterface::columnExtent() const
    Returns the number of columns the cell spans.
*/

/*!
    \fn int QAccessibleTableCellInterface::rowExtent() const
    Returns the number of rows the cell spans.
*/

/*!
    \fn QAccessibleInterface *QAccessibleTableCellInterface::table() const
    Returns the interface of the table.
*/

/*!
    \class QAccessibleTableInterface
    \brief The QAccessibleTableInterface class gives the cells of a table and its selection.

    \differences
    None.
    \enddifferences
*/

/*!
    Destroys the interface.
*/
QAccessibleTableInterface::~QAccessibleTableInterface() = default;

/*!
    \fn QAccessibleInterface *QAccessibleTableInterface::caption() const
    Returns the caption of the table, or \c nullptr.
*/

/*!
    \fn QAccessibleInterface *QAccessibleTableInterface::summary() const
    Returns the summary of the table, or \c nullptr.
*/

/*!
    \fn QAccessibleInterface *QAccessibleTableInterface::cellAt(int row, int column) const
    Returns the cell at \a row and \a column, or \c nullptr.
*/

/*!
    \fn int QAccessibleTableInterface::selectedCellCount() const
    Returns the number of selected cells.
*/

/*!
    \fn QList<QAccessibleInterface *> QAccessibleTableInterface::selectedCells() const
    Returns the selected cells.
*/

/*!
    \fn QString QAccessibleTableInterface::columnDescription(int column) const
    Returns the description of \a column.
*/

/*!
    \fn QString QAccessibleTableInterface::rowDescription(int row) const
    Returns the description of \a row.
*/

/*!
    \fn int QAccessibleTableInterface::selectedColumnCount() const
    Returns the number of selected columns.
*/

/*!
    \fn int QAccessibleTableInterface::selectedRowCount() const
    Returns the number of selected rows.
*/

/*!
    \fn int QAccessibleTableInterface::columnCount() const
    Returns the number of columns.
*/

/*!
    \fn int QAccessibleTableInterface::rowCount() const
    Returns the number of rows.
*/

/*!
    \fn QList<int> QAccessibleTableInterface::selectedColumns() const
    Returns the selected columns.
*/

/*!
    \fn QList<int> QAccessibleTableInterface::selectedRows() const
    Returns the selected rows.
*/

/*!
    \fn bool QAccessibleTableInterface::isColumnSelected(int column) const
    Returns \c true if \a column is selected.
*/

/*!
    \fn bool QAccessibleTableInterface::isRowSelected(int row) const
    Returns \c true if \a row is selected.
*/

/*!
    \fn bool QAccessibleTableInterface::selectRow(int row)
    Selects \a row and returns \c true if it could.
*/

/*!
    \fn bool QAccessibleTableInterface::selectColumn(int column)
    Selects \a column and returns \c true if it could.
*/

/*!
    \fn bool QAccessibleTableInterface::unselectRow(int row)
    Unselects \a row and returns \c true if it could.
*/

/*!
    \fn bool QAccessibleTableInterface::unselectColumn(int column)
    Unselects \a column and returns \c true if it could.
*/

/*!
    \fn void QAccessibleTableInterface::modelChange(QAccessibleTableModelChangeEvent *event)
    Called with \a event before the event is sent, so that the interface can update what it keeps of the table.
*/

/*!
    \class QAccessibleActionInterface
    \brief The QAccessibleActionInterface class gives the actions that an assistive technology can trigger, such as
    pressing a button.

    The actions have names; the standard ones are returned by pressAction() and the other static functions.

    \differences
    None.
    \enddifferences
*/

/*!
    Destroys the interface.
*/
QAccessibleActionInterface::~QAccessibleActionInterface() = default;

/*!
    \fn QStringList QAccessibleActionInterface::actionNames() const
    Returns the names of the actions.
*/

/*!
    \fn void QAccessibleActionInterface::doAction(const QString &actionName)
    Triggers the action \a actionName.
*/

/*!
    \fn QStringList QAccessibleActionInterface::keyBindingsForAction(const QString &actionName) const
    Returns the keyboard shortcuts of the action \a actionName.
*/

namespace {

QString describeAction(const QString &name) {
    static const struct {
        const char *name;
        const char *description;
    } table[] = {{"Press", "Triggers the action"},
                 {"Increase", "Increase the value"},
                 {"Decrease", "Decrease the value"},
                 {"ShowMenu", "Shows the menu"},
                 {"SetFocus", "Sets the focus"},
                 {"Toggle", "Toggles the state"},
                 {"Scroll Left", "Scrolls to the left"},
                 {"Scroll Right", "Scrolls to the right"},
                 {"Scroll Up", "Scrolls up"},
                 {"Scroll Down", "Scrolls down"},
                 {"Next Page", "Goes to the next page"},
                 {"Previous Page", "Goes to the previous page"}};
    for (const auto &entry : table)
        if (name == QLatin1String(entry.name))
            return QString::fromLatin1(entry.description);
    return QString();
}

} // namespace

/*!
    Returns the name of the action \a name as the user sees it. The default returns the standard names as they are.
*/
QString QAccessibleActionInterface::localizedActionName(const QString &name) const { return name; }

/*!
    Returns a description of the action \a name, such as "Triggers the action" for pressAction(), or an empty string
    for other actions.
*/
QString QAccessibleActionInterface::localizedActionDescription(const QString &name) const {
    return describeAction(name);
}

/*!
    Returns the name of the action that presses a button: "Press".
*/
const QString &QAccessibleActionInterface::pressAction() {
    static const QString name = QStringLiteral("Press");
    return name;
}

/*!
    Returns the name of the action that increases a value: "Increase".
*/
const QString &QAccessibleActionInterface::increaseAction() {
    static const QString name = QStringLiteral("Increase");
    return name;
}

/*!
    Returns the name of the action that decreases a value: "Decrease".
*/
const QString &QAccessibleActionInterface::decreaseAction() {
    static const QString name = QStringLiteral("Decrease");
    return name;
}

/*!
    Returns the name of the action that shows a menu: "ShowMenu".
*/
const QString &QAccessibleActionInterface::showMenuAction() {
    static const QString name = QStringLiteral("ShowMenu");
    return name;
}

/*!
    Returns the name of the action that gives an object the focus: "SetFocus".
*/
const QString &QAccessibleActionInterface::setFocusAction() {
    static const QString name = QStringLiteral("SetFocus");
    return name;
}

/*!
    Returns the name of the action that toggles a state: "Toggle".
*/
const QString &QAccessibleActionInterface::toggleAction() {
    static const QString name = QStringLiteral("Toggle");
    return name;
}

/*!
    \since 5.12
    Returns the name of the action that scrolls to the left: "Scroll Left".
*/
QString QAccessibleActionInterface::scrollLeftAction() { return QStringLiteral("Scroll Left"); }

/*!
    \since 5.12
    Returns the name of the action that scrolls to the right: "Scroll Right".
*/
QString QAccessibleActionInterface::scrollRightAction() { return QStringLiteral("Scroll Right"); }

/*!
    \since 5.12
    Returns the name of the action that scrolls up: "Scroll Up".
*/
QString QAccessibleActionInterface::scrollUpAction() { return QStringLiteral("Scroll Up"); }

/*!
    \since 5.12
    Returns the name of the action that scrolls down: "Scroll Down".
*/
QString QAccessibleActionInterface::scrollDownAction() { return QStringLiteral("Scroll Down"); }

/*!
    \since 5.12
    Returns the name of the action that goes to the next page: "Next Page".
*/
QString QAccessibleActionInterface::nextPageAction() { return QStringLiteral("Next Page"); }

/*!
    \since 5.12
    Returns the name of the action that goes to the previous page: "Previous Page".
*/
QString QAccessibleActionInterface::previousPageAction() { return QStringLiteral("Previous Page"); }

/*!
    \class QAccessibleImageInterface
    \brief The QAccessibleImageInterface class describes a picture.

    \differences
    None.
    \enddifferences
*/

/*!
    Destroys the interface.
*/
QAccessibleImageInterface::~QAccessibleImageInterface() = default;

/*!
    \fn QString QAccessibleImageInterface::imageDescription() const
    Returns a description of the picture.
*/

/*!
    \fn QSize QAccessibleImageInterface::imageSize() const
    Returns the size of the picture.
*/

/*!
    \fn QPoint QAccessibleImageInterface::imagePosition() const
    Returns the position of the picture in screen coordinates.
*/

/*!
    \class QAccessibleHyperlinkInterface
    \brief The QAccessibleHyperlinkInterface class describes a link in text.

    \differences
    None.
    \enddifferences
*/

/*!
    Destroys the interface.
*/
QAccessibleHyperlinkInterface::~QAccessibleHyperlinkInterface() = default;

/*!
    \fn QString QAccessibleHyperlinkInterface::anchor() const
    Returns the text of the link.
*/

/*!
    \fn QString QAccessibleHyperlinkInterface::anchorTarget() const
    Returns where the link leads.
*/

/*!
    \fn int QAccessibleHyperlinkInterface::startIndex() const
    Returns the offset in the text where the link starts.
*/

/*!
    \fn int QAccessibleHyperlinkInterface::endIndex() const
    Returns the offset in the text where the link ends.
*/

/*!
    \fn bool QAccessibleHyperlinkInterface::isValid() const
    Returns \c true if the link may be used.
*/

/*!
    \class QAccessibleSelectionInterface
    \brief The QAccessibleSelectionInterface class gives and changes the selected children of an object, such as the
    selected items of a list.
    \since 6.5

    \differences
    None.
    \enddifferences
*/

/*!
    Destroys the interface.
*/
QAccessibleSelectionInterface::~QAccessibleSelectionInterface() = default;

/*!
    \fn int QAccessibleSelectionInterface::selectedItemCount() const
    Returns the number of selected children.
*/

/*!
    \fn QList<QAccessibleInterface *> QAccessibleSelectionInterface::selectedItems() const
    Returns the selected children.
*/

/*!
    Returns the selected child at \a selectionIndex, or \c nullptr.
*/
QAccessibleInterface *QAccessibleSelectionInterface::selectedItem(int selectionIndex) const {
    return selectedItems().value(selectionIndex);
}

/*!
    Returns \c true if \a childItem is selected.
*/
bool QAccessibleSelectionInterface::isSelected(QAccessibleInterface *childItem) const {
    return childItem && selectedItems().contains(childItem);
}

/*!
    \fn bool QAccessibleSelectionInterface::select(QAccessibleInterface *childItem)
    Selects \a childItem and returns \c true if it could.
*/

/*!
    \fn bool QAccessibleSelectionInterface::unselect(QAccessibleInterface *childItem)
    Unselects \a childItem and returns \c true if it could.
*/

/*!
    \fn bool QAccessibleSelectionInterface::selectAll()
    Selects every child and returns \c true if it could.
*/

/*!
    \fn bool QAccessibleSelectionInterface::clear()
    Unselects every child and returns \c true if it could.
*/

/*!
    \class QAccessibleAttributesInterface
    \brief The QAccessibleAttributesInterface class gives further attributes of an object, such as the level of a
    heading.
    \since 6.8

    \differences
    None.
    \enddifferences
*/

/*!
    Destroys the interface.
*/
QAccessibleAttributesInterface::~QAccessibleAttributesInterface() = default;

/*!
    \fn QList<QAccessible::Attribute> QAccessibleAttributesInterface::attributeKeys() const
    Returns the attributes that the object has.
*/

/*!
    \fn QVariant QAccessibleAttributesInterface::attributeValue(QAccessible::Attribute key) const
    Returns the value of the attribute \a key.
*/

/*!
    \class QAccessibleEvent
    \brief The QAccessibleEvent class is the base class of the events that tell assistive technologies about changes.

    An event names its object, or the interface of a part of an object, and its type:

    \code
    QAccessibleEvent event(button, QAccessible::NameChanged);
    QAccessible::updateAccessibility(&event);
    \endcode

    \differences
    None.
    \enddifferences

    \sa QAccessible::updateAccessibility()
*/

/*!
    Constructs an event of \a type for \a object.
*/
QAccessibleEvent::QAccessibleEvent(QObject *object, QAccessible::Event type) : m_type(type), m_object(object) {}

/*!
    Constructs an event of \a type for the interface \a iface, which may stand for a part of an object.
*/
QAccessibleEvent::QAccessibleEvent(QAccessibleInterface *iface, QAccessible::Event type) : m_type(type) {
    if (iface) {
        m_object = iface->object();
        m_uniqueId = QAccessible::uniqueId(iface);
    }
}

/*!
    Destroys the event.
*/
QAccessibleEvent::~QAccessibleEvent() = default;

/*!
    \fn QAccessible::Event QAccessibleEvent::type() const
    Returns the type of the event.
*/

/*!
    \fn QObject *QAccessibleEvent::object() const
    Returns the object of the event, or \c nullptr for an event of a part of an object.
*/

/*!
    \fn void QAccessibleEvent::setChild(int child)
    Makes the event one of the child at index \a child of the object's interface.
*/

/*!
    \fn int QAccessibleEvent::child() const
    Returns the index of the child the event is about, or -1 for the object itself.
*/

/*!
    \variable QAccessibleEvent::m_type
    \internal
*/
/*!
    \variable QAccessibleEvent::m_object
    \internal
*/
/*!
    \variable QAccessibleEvent::m_child
    \internal
*/
/*!
    \variable QAccessibleEvent::m_uniqueId
    \internal
*/

/*!
    \since 5.2
    Returns the unique number of the interface the event is about.
*/
QAccessible::Id QAccessibleEvent::uniqueId() const {
    if (!m_object)
        return m_uniqueId;
    QAccessibleInterface *iface = QAccessible::queryAccessibleInterface(m_object);
    if (!iface)
        return 0;
    if (m_child >= 0)
        iface = iface->child(m_child);
    return QAccessible::uniqueId(iface);
}

/*!
    Returns the interface the event is about: that of the object, or of its child(), or the interface the event was
    made with.
*/
QAccessibleInterface *QAccessibleEvent::accessibleInterface() const {
    if (!m_object)
        return QAccessible::accessibleInterface(m_uniqueId);
    QAccessibleInterface *iface = QAccessible::queryAccessibleInterface(m_object);
    if (!iface || !iface->isValid())
        return nullptr;
    if (m_child >= 0) {
        if (QAccessibleInterface *child = iface->child(m_child))
            return child;
    }
    return iface;
}

/*!
    \class QAccessibleStateChangeEvent
    \brief The QAccessibleStateChangeEvent class tells which states of an object changed.

    The states that changed are set in the event; the new values come from the interface.

    \differences
    None.
    \enddifferences
*/

/*!
    Constructs an event for \a object whose states set in \a state changed.
*/
QAccessibleStateChangeEvent::QAccessibleStateChangeEvent(QObject *object, QAccessible::State state)
    : QAccessibleEvent(object, QAccessible::StateChanged), m_changedStates(state) {}

/*!
    Constructs an event for \a iface whose states set in \a state changed.
*/
QAccessibleStateChangeEvent::QAccessibleStateChangeEvent(QAccessibleInterface *iface, QAccessible::State state)
    : QAccessibleEvent(iface, QAccessible::StateChanged), m_changedStates(state) {}

/*!
    Destroys the event.
*/
QAccessibleStateChangeEvent::~QAccessibleStateChangeEvent() = default;

/*!
    \fn QAccessible::State QAccessibleStateChangeEvent::changedStates() const
    Returns the states that changed.
*/

/*!
    \variable QAccessibleStateChangeEvent::m_changedStates
    \internal
*/

/*!
    \class QAccessibleTextCursorEvent
    \brief The QAccessibleTextCursorEvent class tells that the text cursor moved.

    \differences
    None.
    \enddifferences
*/

/*!
    Constructs an event for \a object whose cursor moved to \a cursorPosition.
*/
QAccessibleTextCursorEvent::QAccessibleTextCursorEvent(QObject *object, int cursorPosition)
    : QAccessibleEvent(object, QAccessible::TextCaretMoved), m_cursorPosition(cursorPosition) {}

/*!
    Constructs an event for \a iface whose cursor moved to \a cursorPosition.
*/
QAccessibleTextCursorEvent::QAccessibleTextCursorEvent(QAccessibleInterface *iface, int cursorPosition)
    : QAccessibleEvent(iface, QAccessible::TextCaretMoved), m_cursorPosition(cursorPosition) {}

/*!
    Destroys the event.
*/
QAccessibleTextCursorEvent::~QAccessibleTextCursorEvent() = default;

/*!
    \fn void QAccessibleTextCursorEvent::setCursorPosition(int position)
    Sets the cursor position of the event to \a position.
*/

/*!
    \fn int QAccessibleTextCursorEvent::cursorPosition() const
    Returns the new cursor position.
*/

/*!
    \variable QAccessibleTextCursorEvent::m_cursorPosition
    \internal
*/

/*!
    \class QAccessibleTextSelectionEvent
    \brief The QAccessibleTextSelectionEvent class tells that the text selection changed.

    \differences
    None.
    \enddifferences
*/

/*!
    Constructs an event for \a object whose selection now runs from \a start to \a end.
*/
QAccessibleTextSelectionEvent::QAccessibleTextSelectionEvent(QObject *object, int start, int end)
    : QAccessibleTextCursorEvent(object, (start == -1) ? 0 : end), m_selectionStart(start), m_selectionEnd(end) {
    m_type = QAccessible::TextSelectionChanged;
}

/*!
    Constructs an event for \a iface whose selection now runs from \a start to \a end.
*/
QAccessibleTextSelectionEvent::QAccessibleTextSelectionEvent(QAccessibleInterface *iface, int start, int end)
    : QAccessibleTextCursorEvent(iface, (start == -1) ? 0 : end), m_selectionStart(start), m_selectionEnd(end) {
    m_type = QAccessible::TextSelectionChanged;
}

/*!
    Destroys the event.
*/
QAccessibleTextSelectionEvent::~QAccessibleTextSelectionEvent() = default;

/*!
    \fn void QAccessibleTextSelectionEvent::setSelection(int start, int end)
    Sets the selection of the event to run from \a start to \a end.
*/

/*!
    \fn int QAccessibleTextSelectionEvent::selectionStart() const
    Returns where the selection starts, or -1 if nothing is selected.
*/

/*!
    \fn int QAccessibleTextSelectionEvent::selectionEnd() const
    Returns where the selection ends, or -1 if nothing is selected.
*/

/*!
    \variable QAccessibleTextSelectionEvent::m_selectionStart
    \internal
*/
/*!
    \variable QAccessibleTextSelectionEvent::m_selectionEnd
    \internal
*/

/*!
    \class QAccessibleTextInsertEvent
    \brief The QAccessibleTextInsertEvent class tells that text was inserted.

    \differences
    None.
    \enddifferences
*/

/*!
    Constructs an event for \a object into which \a text was inserted at \a position.
*/
QAccessibleTextInsertEvent::QAccessibleTextInsertEvent(QObject *object, int position, const QString &text)
    : QAccessibleTextCursorEvent(object, position + static_cast<int>(text.size())), m_position(position), m_text(text) {
    m_type = QAccessible::TextInserted;
}

/*!
    Constructs an event for \a iface into which \a text was inserted at \a position.
*/
QAccessibleTextInsertEvent::QAccessibleTextInsertEvent(QAccessibleInterface *iface, int position, const QString &text)
    : QAccessibleTextCursorEvent(iface, position + static_cast<int>(text.size())), m_position(position), m_text(text) {
    m_type = QAccessible::TextInserted;
}

/*!
    Destroys the event.
*/
QAccessibleTextInsertEvent::~QAccessibleTextInsertEvent() = default;

/*!
    \fn QString QAccessibleTextInsertEvent::textInserted() const
    Returns the text that was inserted.
*/

/*!
    \fn int QAccessibleTextInsertEvent::changePosition() const
    Returns where the text was inserted.
*/

/*!
    \variable QAccessibleTextInsertEvent::m_position
    \internal
*/
/*!
    \variable QAccessibleTextInsertEvent::m_text
    \internal
*/

/*!
    \class QAccessibleTextRemoveEvent
    \brief The QAccessibleTextRemoveEvent class tells that text was removed.

    \differences
    None.
    \enddifferences
*/

/*!
    Constructs an event for \a object from which \a text was removed at \a position.
*/
QAccessibleTextRemoveEvent::QAccessibleTextRemoveEvent(QObject *object, int position, const QString &text)
    : QAccessibleTextCursorEvent(object, position), m_position(position), m_text(text) {
    m_type = QAccessible::TextRemoved;
}

/*!
    Constructs an event for \a iface from which \a text was removed at \a position.
*/
QAccessibleTextRemoveEvent::QAccessibleTextRemoveEvent(QAccessibleInterface *iface, int position, const QString &text)
    : QAccessibleTextCursorEvent(iface, position), m_position(position), m_text(text) {
    m_type = QAccessible::TextRemoved;
}

/*!
    Destroys the event.
*/
QAccessibleTextRemoveEvent::~QAccessibleTextRemoveEvent() = default;

/*!
    \fn QString QAccessibleTextRemoveEvent::textRemoved() const
    Returns the text that was removed.
*/

/*!
    \fn int QAccessibleTextRemoveEvent::changePosition() const
    Returns where the text was removed.
*/

/*!
    \variable QAccessibleTextRemoveEvent::m_position
    \internal
*/
/*!
    \variable QAccessibleTextRemoveEvent::m_text
    \internal
*/

/*!
    \class QAccessibleTextUpdateEvent
    \brief The QAccessibleTextUpdateEvent class tells that text was replaced.

    \differences
    None.
    \enddifferences
*/

/*!
    Constructs an event for \a object whose text \a oldText at \a position was replaced with \a text.
*/
QAccessibleTextUpdateEvent::QAccessibleTextUpdateEvent(QObject *object, int position, const QString &oldText,
                                                       const QString &text)
    : QAccessibleTextCursorEvent(object, position + static_cast<int>(text.size())), m_position(position),
      m_oldText(oldText), m_text(text) {
    m_type = QAccessible::TextUpdated;
}

/*!
    Constructs an event for \a iface whose text \a oldText at \a position was replaced with \a text.
*/
QAccessibleTextUpdateEvent::QAccessibleTextUpdateEvent(QAccessibleInterface *iface, int position,
                                                       const QString &oldText, const QString &text)
    : QAccessibleTextCursorEvent(iface, position + static_cast<int>(text.size())), m_position(position),
      m_oldText(oldText), m_text(text) {
    m_type = QAccessible::TextUpdated;
}

/*!
    Destroys the event.
*/
QAccessibleTextUpdateEvent::~QAccessibleTextUpdateEvent() = default;

/*!
    \fn QString QAccessibleTextUpdateEvent::textRemoved() const
    Returns the text that was replaced.
*/

/*!
    \fn QString QAccessibleTextUpdateEvent::textInserted() const
    Returns the new text.
*/

/*!
    \fn int QAccessibleTextUpdateEvent::changePosition() const
    Returns where the text was replaced.
*/

/*!
    \variable QAccessibleTextUpdateEvent::m_position
    \internal
*/
/*!
    \variable QAccessibleTextUpdateEvent::m_oldText
    \internal
*/
/*!
    \variable QAccessibleTextUpdateEvent::m_text
    \internal
*/

/*!
    \class QAccessibleValueChangeEvent
    \brief The QAccessibleValueChangeEvent class tells that the value of an object changed.

    \differences
    None.
    \enddifferences
*/

/*!
    Constructs an event for \a object whose value changed to \a value.
*/
QAccessibleValueChangeEvent::QAccessibleValueChangeEvent(QObject *object, const QVariant &value)
    : QAccessibleEvent(object, QAccessible::ValueChanged), m_value(value) {}

/*!
    Constructs an event for \a iface whose value changed to \a value.
*/
QAccessibleValueChangeEvent::QAccessibleValueChangeEvent(QAccessibleInterface *iface, const QVariant &value)
    : QAccessibleEvent(iface, QAccessible::ValueChanged), m_value(value) {}

/*!
    Destroys the event.
*/
QAccessibleValueChangeEvent::~QAccessibleValueChangeEvent() = default;

/*!
    \fn void QAccessibleValueChangeEvent::setValue(const QVariant &value)
    Sets the value of the event to \a value.
*/

/*!
    \fn QVariant QAccessibleValueChangeEvent::value() const
    Returns the new value.
*/

/*!
    \variable QAccessibleValueChangeEvent::m_value
    \internal
*/

/*!
    \class QAccessibleTableModelChangeEvent
    \brief The QAccessibleTableModelChangeEvent class tells that rows or columns of a table changed.

    \differences
    None.
    \enddifferences
*/

/*!
    \enum QAccessibleTableModelChangeEvent::ModelChangeType
    \brief This enum type defines what changed in the table.

    \value ModelReset The whole table changed.
    \value DataChanged The data of cells changed.
    \value RowsInserted Rows were inserted.
    \value ColumnsInserted Columns were inserted.
    \value RowsRemoved Rows were removed.
    \value ColumnsRemoved Columns were removed.
*/

/*!
    Constructs an event of \a changeType for the table \a object.
*/
QAccessibleTableModelChangeEvent::QAccessibleTableModelChangeEvent(QObject *object, ModelChangeType changeType)
    : QAccessibleEvent(object, QAccessible::TableModelChanged), m_modelChangeType(changeType) {}

/*!
    Constructs an event of \a changeType for the table \a iface.
*/
QAccessibleTableModelChangeEvent::QAccessibleTableModelChangeEvent(QAccessibleInterface *iface,
                                                                   ModelChangeType changeType)
    : QAccessibleEvent(iface, QAccessible::TableModelChanged), m_modelChangeType(changeType) {}

/*!
    Destroys the event.
*/
QAccessibleTableModelChangeEvent::~QAccessibleTableModelChangeEvent() = default;

/*!
    \fn void QAccessibleTableModelChangeEvent::setModelChangeType(QAccessibleTableModelChangeEvent::ModelChangeType changeType)
    Sets what changed to \a changeType.
*/

/*!
    \fn QAccessibleTableModelChangeEvent::ModelChangeType QAccessibleTableModelChangeEvent::modelChangeType() const
    Returns what changed.
*/

/*!
    \fn void QAccessibleTableModelChangeEvent::setFirstRow(int row)
    Sets the first row that changed to \a row.
*/

/*!
    \fn void QAccessibleTableModelChangeEvent::setFirstColumn(int column)
    Sets the first column that changed to \a column.
*/

/*!
    \fn void QAccessibleTableModelChangeEvent::setLastRow(int row)
    Sets the last row that changed to \a row.
*/

/*!
    \fn void QAccessibleTableModelChangeEvent::setLastColumn(int column)
    Sets the last column that changed to \a column.
*/

/*!
    \fn int QAccessibleTableModelChangeEvent::firstRow() const
    Returns the first row that changed, or -1.
*/

/*!
    \fn int QAccessibleTableModelChangeEvent::firstColumn() const
    Returns the first column that changed, or -1.
*/

/*!
    \fn int QAccessibleTableModelChangeEvent::lastRow() const
    Returns the last row that changed, or -1.
*/

/*!
    \fn int QAccessibleTableModelChangeEvent::lastColumn() const
    Returns the last column that changed, or -1.
*/

/*!
    \variable QAccessibleTableModelChangeEvent::m_modelChangeType
    \internal
*/
/*!
    \variable QAccessibleTableModelChangeEvent::m_firstRow
    \internal
*/
/*!
    \variable QAccessibleTableModelChangeEvent::m_firstColumn
    \internal
*/
/*!
    \variable QAccessibleTableModelChangeEvent::m_lastRow
    \internal
*/
/*!
    \variable QAccessibleTableModelChangeEvent::m_lastColumn
    \internal
*/

/*!
    \class QAccessibleAnnouncementEvent
    \brief The QAccessibleAnnouncementEvent class asks assistive technologies to say a message.
    \since 6.8

    \code
    QAccessibleAnnouncementEvent event(window, tr("Saved"));
    QAccessible::updateAccessibility(&event);
    \endcode

    \differences
    None.
    \enddifferences
*/

/*!
    Constructs an event that has \a message said on behalf of \a object.
*/
QAccessibleAnnouncementEvent::QAccessibleAnnouncementEvent(QObject *object, const QString &message)
    : QAccessibleEvent(object, QAccessible::Announcement), m_message(message) {}

/*!
    Constructs an event that has \a message said on behalf of \a iface.
*/
QAccessibleAnnouncementEvent::QAccessibleAnnouncementEvent(QAccessibleInterface *iface, const QString &message)
    : QAccessibleEvent(iface, QAccessible::Announcement), m_message(message) {}

/*!
    Destroys the event.
*/
QAccessibleAnnouncementEvent::~QAccessibleAnnouncementEvent() = default;

/*!
    \fn QString QAccessibleAnnouncementEvent::message() const
    Returns the message.
*/

/*!
    \fn QAccessible::AnnouncementPoliteness QAccessibleAnnouncementEvent::politeness() const
    Returns how urgently the message is said; QAccessible::AnnouncementPoliteness::Polite by default.
*/

/*!
    \fn void QAccessibleAnnouncementEvent::setPoliteness(QAccessible::AnnouncementPoliteness politeness)
    Sets how urgently the message is said to \a politeness.
*/

/*!
    \variable QAccessibleAnnouncementEvent::m_message
    \internal
*/
/*!
    \variable QAccessibleAnnouncementEvent::m_politeness
    \internal
*/

// Returns the name of `role`, such as "Button", for debugging.
const char *qAccessibleRoleString(QAccessible::Role role) {
    const QMetaEnum e =
        QAccessible::staticMetaObject.enumerator(QAccessible::staticMetaObject.indexOfEnumerator("Role"));
    const char *key = e.valueToKey(static_cast<int>(role));
    return key ? key : "Unknown";
}

// Returns the name of `event`, such as "Focus", for debugging.
const char *qAccessibleEventString(QAccessible::Event event) {
    const QMetaEnum e =
        QAccessible::staticMetaObject.enumerator(QAccessible::staticMetaObject.indexOfEnumerator("Event"));
    const char *key = e.valueToKey(static_cast<int>(event));
    return key ? key : "Unknown";
}

#include "moc_qaccessible.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
