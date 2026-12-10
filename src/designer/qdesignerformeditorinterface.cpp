// MIT License - see LICENSE
#include "qdesignerformeditorinterface.h"

#include <QtUiPlugin/customwidget.h>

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
    Only topLevel() is declared: the form window manager, the widget box, the extension manager and the other parts of
    Qt's editor interface are not.
    \enddifferences
*/

/*!
    Constructs an editor with the given \a parent.
*/
QDesignerFormEditorInterface::QDesignerFormEditorInterface(QObject *parent) : QObject(parent) {}

/*!
    Destroys the editor.
*/
QDesignerFormEditorInterface::~QDesignerFormEditorInterface() = default;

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
