// MIT License - see LICENSE
#include "qdesignerformeditorinterface.h"

#include <QtDesigner/extension.h>
#include <QtUiPlugin/customwidget.h>

#include "formwindow_p.h"

/*!
    \module NtUiPlugin
    \title Nt UI Plugin
    \brief The interfaces of the custom widget plugins of Designer.

    A plugin that makes a widget class available in the widget box of Nt Designer (and to QUiLoader) implements
    QDesignerCustomWidgetInterface, or a collection of them with QDesignerCustomWidgetCollectionInterface, and is built
    against Nt as a module into a \c designer folder of a plugin path. Include \c{<QtUiPlugin/QDesignerCustomWidgetInterface>}.
*/

/*!
    \class QDesignerCustomWidgetInterface
    \inmodule NtUiPlugin
    \brief The QDesignerCustomWidgetInterface class is the interface that a custom widget plugin implements.
    \since 6.0

    The plugin class is a QObject with the usual meta-object macro, the plugin metadata and the interface:

    \code
    class MyWidgetPlugin : public QObject, public QDesignerCustomWidgetInterface {
        Q_PLUGIN_METADATA(IID QDesignerCustomWidgetInterface_iid)
        Q_INTERFACES(QDesignerCustomWidgetInterface)
    public:
        QString name() const override { return "MyWidget"; }
        QString group() const override { return "My Widgets"; }
        QWidget *createWidget(QWidget *parent) override { return new MyWidget(parent); }
        // ...
    };
    \endcode

    \differences
    From the \c domXml() text Nt Designer takes the properties and the size of the geometry of a dropped widget;
    child widgets, layouts and the other elements of it are not used. The plugin must be built against Nt; a plugin that was built against Qt does
    not load.
    \enddifferences

    \sa QDesignerCustomWidgetCollectionInterface
*/

/*!
    \fn QDesignerCustomWidgetInterface::~QDesignerCustomWidgetInterface()

    Destroys the interface.
*/

/*!
    \fn QString QDesignerCustomWidgetInterface::name() const

    Returns the class name of the widget.
*/

/*!
    \fn QString QDesignerCustomWidgetInterface::group() const

    Returns the name of the category of the widget box that the widget is listed in.
*/

/*!
    \fn QString QDesignerCustomWidgetInterface::toolTip() const

    Returns the tool tip of the widget in the widget box.
*/

/*!
    \fn QString QDesignerCustomWidgetInterface::whatsThis() const

    Returns the help text of the widget.
*/

/*!
    \fn QString QDesignerCustomWidgetInterface::includeFile() const

    Returns the header that code generated from a form includes for the class.
*/

/*!
    \fn QIcon QDesignerCustomWidgetInterface::icon() const

    Returns the icon of the widget in the widget box.
*/

/*!
    \fn bool QDesignerCustomWidgetInterface::isContainer() const

    Returns \c true if other widgets can be dropped into the widget; otherwise returns \c false.
*/

/*!
    \fn QWidget *QDesignerCustomWidgetInterface::createWidget(QWidget *parent)

    Creates a widget of the class with the given \a parent.
*/

/*!
    \fn bool QDesignerCustomWidgetInterface::isInitialized() const

    Returns \c true if initialize() has been called. The default implementation returns \c false.
*/

/*!
    \fn void QDesignerCustomWidgetInterface::initialize(QDesignerFormEditorInterface *core)

    Called once when Nt Designer loads the plugin, with the editor \a core. The default implementation does nothing.
*/

/*!
    \fn QString QDesignerCustomWidgetInterface::domXml() const

    Returns the \c widget element of a form that describes a new widget of the class, or an empty string.
*/

/*!
    \fn QString QDesignerCustomWidgetInterface::codeTemplate() const

    Returns the code template of the widget. The default implementation returns an empty string.
*/

/*!
    \class QDesignerCustomWidgetCollectionInterface
    \inmodule NtUiPlugin
    \brief The QDesignerCustomWidgetCollectionInterface class is the interface of a plugin that holds several custom widgets.
    \since 6.0

    \differences
    None.
    \enddifferences

    \sa QDesignerCustomWidgetInterface
*/

/*!
    \fn QDesignerCustomWidgetCollectionInterface::~QDesignerCustomWidgetCollectionInterface()

    Destroys the interface.
*/

/*!
    \fn QList<QDesignerCustomWidgetInterface *> QDesignerCustomWidgetCollectionInterface::customWidgets() const

    Returns the custom widgets of the plugin.
*/

/*!
    \class QDesignerFormEditorInterface
    \inmodule NtDesigner
    \brief The QDesignerFormEditorInterface class is the editor that custom widget plugins are initialized with.
    \since 6.0

    \differences
    Only topLevel() and extensionManager() are declared: the form window manager, the widget box and the other parts
    of Qt's editor interface are not.
    \enddifferences
*/

/*!
    Constructs an editor with the given \a parent.
*/
QDesignerFormEditorInterface::QDesignerFormEditorInterface(QObject *parent) : QObject(parent) {}

/*!
    Destroys the editor.
*/
QDesignerFormEditorInterface::~QDesignerFormEditorInterface() {
    // The form windows must not keep asking a manager that is gone.
    if (m_extensions && QtDesignerPrivate::FormWindow::extensionManager() == m_extensions)
        QtDesignerPrivate::FormWindow::setExtensionManager(nullptr);
}

/*!
    \fn QWidget *QDesignerFormEditorInterface::topLevel() const

    Returns the main window of the editor, or \c nullptr.

    \sa setTopLevel()
*/

/*!
    \fn void QDesignerFormEditorInterface::setTopLevel(QWidget *topLevel)

    Sets the main window of the editor to \a topLevel.

    \sa topLevel()
*/

/*!
    \fn QExtensionManager *QDesignerFormEditorInterface::extensionManager() const

    Returns the extension manager of the editor, or \c nullptr.

    \sa setExtensionManager()
*/

/*!
    Sets the extension manager of the editor to \a manager. The form windows ask it for the task menu of a widget.

    \sa extensionManager()
*/
void QDesignerFormEditorInterface::setExtensionManager(QExtensionManager *manager) {
    m_extensions = manager;
    QtDesignerPrivate::FormWindow::setExtensionManager(manager);
}

/*!
    \class QAbstractExtensionFactory
    \inmodule NtDesigner
    \brief The QAbstractExtensionFactory class is the interface of the factories that make extensions.
    \since 6.0

    \differences
    Declared in \c{<QtDesigner/QAbstractExtensionFactory>} and implemented inline.
    \enddifferences
*/

/*!
    \fn QAbstractExtensionFactory::~QAbstractExtensionFactory()

    Destroys the factory.
*/

/*!
    \fn QObject *QAbstractExtensionFactory::extension(QObject *object, const QString &iid) const

    Returns the extension of \a object for the interface \a iid, or \c nullptr.
*/

/*!
    \class QAbstractExtensionManager
    \inmodule NtDesigner
    \brief The QAbstractExtensionManager class is the interface of the extension managers.
    \since 6.0
*/

/*!
    \fn QAbstractExtensionManager::~QAbstractExtensionManager()

    Destroys the manager.
*/

/*!
    \fn void QAbstractExtensionManager::registerExtensions(QAbstractExtensionFactory *factory, const QString &iid)

    Registers \a factory for the interface \a iid, or for every interface if \a iid is empty.
*/

/*!
    \fn void QAbstractExtensionManager::unregisterExtensions(QAbstractExtensionFactory *factory, const QString &iid)

    Removes \a factory from the factories for \a iid.
*/

/*!
    \fn QObject *QAbstractExtensionManager::extension(QObject *object, const QString &iid) const

    Returns the extension of \a object for the interface \a iid, or \c nullptr.
*/

/*!
    \class QExtensionManager
    \inmodule NtDesigner
    \brief The QExtensionManager class keeps the extension factories of the editor.
    \since 6.0

    The free function \c qt_extension<T>(manager, object) returns the extension of the class \c T, or \c nullptr.
    The factory registered last is asked first; the factories that were registered for one interface come before
    those for every interface.

    \differences
    The four extension interfaces of Qt are not all there: QDesignerTaskMenuExtension, QDesignerContainerExtension and
    QDesignerPropertySheetExtension are consulted; the member sheet extension is not declared.
    \enddifferences
*/

/*!
    \fn QExtensionManager::QExtensionManager(QObject *parent)

    Constructs an extension manager with the given \a parent.
*/

/*!
    \fn void QExtensionManager::registerExtensions(QAbstractExtensionFactory *factory, const QString &iid)

    \reimp
*/

/*!
    \fn void QExtensionManager::unregisterExtensions(QAbstractExtensionFactory *factory, const QString &iid)

    \reimp
*/

/*!
    \fn QObject *QExtensionManager::extension(QObject *object, const QString &iid) const

    \reimp
*/

/*!
    \class QExtensionFactory
    \inmodule NtDesigner
    \brief The QExtensionFactory class is a factory of extensions that a subclass fills in.
    \since 6.0

    Reimplement createExtension() to return an object that implements the interface, or \c nullptr, and register the
    factory with the manager.
*/

/*!
    \fn QExtensionFactory::QExtensionFactory(QExtensionManager *parent)

    Constructs a factory for \a parent, which is also its manager.
*/

/*!
    \fn QObject *QExtensionFactory::extension(QObject *object, const QString &iid) const

    \reimp
*/

/*!
    \fn QExtensionManager *QExtensionFactory::extensionManager() const

    Returns the manager that the factory was made for.
*/

/*!
    \fn QObject *QExtensionFactory::createExtension(QObject *object, const QString &iid, QObject *parent) const

    Returns a new extension of \a object for the interface \a iid, owned by \a parent, or \c nullptr. The default
    implementation returns \c nullptr.
*/

/*!
    \class QDesignerContainerExtension
    \inmodule NtDesigner
    \brief The QDesignerContainerExtension class lets a widget class of a plugin hold pages.
    \since 6.0

    The extension object is made by a factory for the interface id \c QDesignerContainerExtension_iid. The form window
    inserts and deletes pages (plain child widgets, written to the form) through it, and the form builder adds the
    pages to the widget with addWidget() when the form is built.

    \differences
    The form is read back by \c QUiLoader only for the widgets that the builder knows as containers; a plugin
    widget needs the extension at run time too, which the loader does not use.
    \enddifferences
*/

/*!
    \fn QDesignerContainerExtension::~QDesignerContainerExtension()

    Destroys the extension.
*/

/*!
    \fn int QDesignerContainerExtension::count() const

    Returns the number of pages.
*/

/*!
    \fn QWidget *QDesignerContainerExtension::widget(int index) const

    Returns the page at \a index, or \c nullptr.
*/

/*!
    \fn int QDesignerContainerExtension::currentIndex() const

    Returns the index of the current page, or -1.
*/

/*!
    \fn void QDesignerContainerExtension::setCurrentIndex(int index)

    Makes the page at \a index the current one.
*/

/*!
    \fn void QDesignerContainerExtension::addWidget(QWidget *page)

    Adds \a page after the last page.
*/

/*!
    \fn void QDesignerContainerExtension::insertWidget(int index, QWidget *page)

    Inserts \a page at \a index.
*/

/*!
    \fn void QDesignerContainerExtension::remove(int index)

    Removes the page at \a index.
*/

/*!
    \fn bool QDesignerContainerExtension::canAddWidget() const

    Returns whether a page can be added. The default returns \c true.
*/

/*!
    \fn bool QDesignerContainerExtension::canRemove(int index) const

    Returns whether the page at \a index can be removed. The default returns \c true.
*/

/*!
    \class QDesignerPropertySheetExtension
    \inmodule NtDesigner
    \brief The QDesignerPropertySheetExtension class decides which properties of a widget the property editor lists.
    \since 6.0

    The extension object is made by a factory for the interface id \c QDesignerPropertySheetExtension_iid. The
    property editor asks it about the properties that the widget's meta-object declares: the ones with
    \c isVisible() false are left out, and the group of the others is \c propertyGroup().

    \differences
    Only isVisible() and propertyGroup() are used. A property that exists only in the extension (not declared by the
    meta-object) is not listed, and the values are kept in the form by the meta-object properties alone.
    \enddifferences
*/

/*!
    \fn QDesignerPropertySheetExtension::~QDesignerPropertySheetExtension()

    Destroys the extension.
*/

/*!
    \fn int QDesignerPropertySheetExtension::count() const

    Returns the number of properties the extension describes.
*/

/*!
    \fn int QDesignerPropertySheetExtension::indexOf(const QString &name) const

    Returns the index of the property \a name, or -1 if the extension does not describe it.
*/

/*!
    \fn QString QDesignerPropertySheetExtension::propertyName(int index) const

    Returns the name of the property at \a index.
*/

/*!
    \fn QString QDesignerPropertySheetExtension::propertyGroup(int index) const

    Returns the group that the property editor lists the property at \a index in; empty keeps the class that declares it.
*/

/*!
    \fn void QDesignerPropertySheetExtension::setPropertyGroup(int index, const QString &group)

    Sets the group of the property at \a index to \a group. The property editor does not call it.
*/

/*!
    \fn bool QDesignerPropertySheetExtension::hasReset(int index) const

    Returns whether the property at \a index has a reset. The property editor does not call it.
*/

/*!
    \fn bool QDesignerPropertySheetExtension::reset(int index)

    Resets the property at \a index. The property editor does not call it.
*/

/*!
    \fn bool QDesignerPropertySheetExtension::isVisible(int index) const

    Returns whether the property editor lists the property at \a index. \c objectName is always listed.
*/

/*!
    \fn void QDesignerPropertySheetExtension::setVisible(int index, bool visible)

    Shows or hides the property at \a index, according to \a visible. The property editor does not call it.
*/

/*!
    \fn bool QDesignerPropertySheetExtension::isAttribute(int index) const

    Returns whether the property at \a index is an attribute. The property editor does not call it.
*/

/*!
    \fn void QDesignerPropertySheetExtension::setAttribute(int index, bool attribute)

    Sets whether the property at \a index is an \a attribute. The property editor does not call it.
*/

/*!
    \fn QVariant QDesignerPropertySheetExtension::property(int index) const

    Returns the value of the property at \a index. The property editor does not call it.
*/

/*!
    \fn void QDesignerPropertySheetExtension::setProperty(int index, const QVariant &value)

    Sets the property at \a index to \a value. The property editor does not call it.
*/

/*!
    \fn bool QDesignerPropertySheetExtension::isChanged(int index) const

    Returns whether the property at \a index has a value other than the default. The property editor does not call it.
*/

/*!
    \fn void QDesignerPropertySheetExtension::setChanged(int index, bool changed)

    Sets whether the property at \a index is \a changed. The property editor does not call it.
*/

/*!
    \class QDesignerTaskMenuExtension
    \inmodule NtDesigner
    \brief The QDesignerTaskMenuExtension class adds actions to the context menu of a widget on a form.
    \since 6.0

    The extension object is made by a factory for the interface id \c QDesignerTaskMenuExtension_iid; it is a QObject
    that also derives from this class.
*/

/*!
    \fn QDesignerTaskMenuExtension::~QDesignerTaskMenuExtension()

    Destroys the extension.
*/

/*!
    \fn QList<QAction *> QDesignerTaskMenuExtension::taskActions() const

    Returns the actions that the context menu of the widget gets, in order.
*/

/*!
    \fn QAction *QDesignerTaskMenuExtension::preferredEditAction() const

    Returns the action that a double click on the widget runs, or \c nullptr. The default returns \c nullptr.
*/
