// MIT License - see LICENSE
//
// Overview page about Nt Designer for the NDoc documentation. This file holds only a documentation comment and is not
// part of the library.

/*!
    \page nt-designer.html
    \title Using Nt Designer
    \ingroup tools
    \brief Editing Qt Widgets Designer forms with ntdesigner, and loading them with Nt UI Tools.

    \image tools/ntdesigner.svg The Nt Designer icon: a form window on the teal hexagon of the Nt logo

    Nt Designer is a form editor for the \c .ui files of Qt Widgets Designer. A form that it saves opens in Qt's
    Designer, and a form from Qt's Designer opens in it; what the editor does not know (layouts it did not touch, icons,
    palettes, actions, connections) is kept and written back as it was. The program is \c ntdesigner, the library under
    it is \c Nt::Designer (\c Qt6::Designer), and the forms are built by \c Nt::UiTools (\c QUiLoader and \c ntuic).

    Nt Designer is the \b{Nt Designer} entry of the installer, and the \c nt6-designer package of the Linux
    distributions (\c{sudo apt install nt6-designer} or \c{sudo dnf install nt6-designer}; see
    \l{install.html}{Installing Nt}).

    \image ntdesigner-light.png ntdesigner on a light desktop: a settings dialog open in the form window, with the widget box, the object inspector, the property editor and the signal/slot editor around it

    \section1 Starting

    \code
    ntdesigner                 # the New Form dialog
    ntdesigner dialog.ui       # opens the form
    \endcode

    The New Form dialog lists the templates (dialogs with buttons at the bottom or the right, a main window, a plain
    widget) and the container widgets, shows a preview of each, and has the Embedded Design options (a screen size for
    the new form). Forms are windows in an MDI area; the widget box, the object inspector, the property editor and the
    bottom docks (Signal/Slot Editor, Action Editor, Resource Browser) are docks around it, and the window keeps its
    layout between runs.

    \section1 Editing

    Drag a class from the widget box onto a form, or double click it. Select with the mouse or a rubber band, move and
    resize with the mouse, or with the arrow keys (by the grid; \c Ctrl by one pixel; \c Shift resizes). Cut, copy and
    paste use the text that Qt's Designer puts on the clipboard, so widgets move between the two programs. Everything
    goes through undo and redo, and \c Ctrl+R previews the form with \c QUiLoader.

    Layouts: lay out horizontally, vertically, in a grid, in a form layout or in a splitter, break layout, adjust size,
    simplify grid. Dropping a widget on a form that has a layout shows the insertion indicator; a spacer only lives in a
    layout. The property editor has the editors of strings, numbers, booleans, enumerations and flags, sizes,
    rectangles, size policies, fonts, palettes, icons and pixmaps (from the Resource Browser), style sheets, string
    lists, key sequences, cursors and dynamic properties; changed values are bold and each has a reset button.

    \section1 Modes

    \list
    \li \b{Edit Widgets} (\c F3) is the default.
    \li \b{Edit Signals/Slots} (\c F4): drag an arrow from one widget to another and choose the signal and the slot;
        the Signal/Slot Editor lists the connections, and "Slots..." declares signals and slots of the form itself.
    \li \b{Edit Buddies} (\c F5): drag from a label to the widget it is the buddy of.
    \li \b{Edit Tab Order} (\c F6): click the widgets in the order of the tab key.
    \endlist

    \section1 Containers, actions and resources

    Tab widgets, stacked widgets, tool boxes and wizards take pages (context menu: insert, delete, previous and next page); the
    item editors of combo boxes, list widgets, tree widgets and table widgets edit the items; "Change objectName",
    "Morph into" and "Promote to" are in the context menu, and \b{Form > Promoted Widgets} lists the promoted classes of the form, adds one for a base class and a header, and removes those that no widget uses. The Action Editor makes actions (text, tool tip, shortcut,
    icon, checkable) and adds them to a menu or a tool bar. The Resource Browser lists the \c .qrc files of the form and
    edits them.

    \section1 Settings

    \b{Form > Form Settings} edits the author, comment, export macro, pixmap function, layout default and layout
    function, and the include hints, which are written to the form in the order Designer uses. \b{Settings > Preferences}
    has the grid size, whether it is shown, and snapping. \b{Settings > Additional Fonts} loads font files
    (\c .ttf, \c .otf, \c .ttc) into the application's font database, so that forms can use their families; the list
    is loaded again at the next start. The window geometry, the docks and the grid are saved when the
    program closes. \b{Help > About Plugins} lists the custom widget plugins that were found and the errors of those
    that were not. A form that another program changes on disk is offered a reload, and forms with unsaved changes are
    backed up every half minute, so that after a crash they open again with their changes.

    \section1 Custom widgets

    A plugin makes a widget class of an application available in the widget box and to \c QUiLoader. It is a library
    built against Nt that implements QDesignerCustomWidgetInterface (or a collection of them), placed in a \c designer
    folder of a plugin path or of \c QT_PLUGIN_PATH:

    \code
    class MyWidgetPlugin : public QObject, public QDesignerCustomWidgetInterface {
        Q_OBJECT
        Q_PLUGIN_METADATA(IID QDesignerCustomWidgetInterface_iid)
        Q_INTERFACES(QDesignerCustomWidgetInterface)
    public:
        QString name() const override { return "MyWidget"; }
        QString group() const override { return "My Widgets"; }
        QString includeFile() const override { return "mywidget.h"; }
        bool isContainer() const override { return false; }
        QWidget *createWidget(QWidget *parent) override { return new MyWidget(parent); }
        QString domXml() const override {
            return "<ui language=\"c++\"><widget class=\"MyWidget\" name=\"myWidget\">"
                   "<property name=\"geometry\"><rect><x>0</x><y>0</y><width>120</width><height>40</height></rect>"
                   "</property></widget></ui>";
        }
    };
    \endcode

    The widget drops with the properties and the size of its \c domXml(). A QExtensionManager lets a plugin add actions
    to the context menu of a widget with a QDesignerTaskMenuExtension, and give it pages with a
    QDesignerContainerExtension and hide or regroup properties with a
    QDesignerPropertySheetExtension. See QDesignerCustomWidgetInterface and QExtensionManager.

    In CMake, link the plugin with \c Qt6::UiPlugin (or \c Nt::UiPlugin): it gives the include directory of the plugin
    headers and links Nt Widgets. The target comes with the \c UiTools component of \c find_package(Nt6).

    \section1 From a program

    \code
    #include <QtUiTools/QUiLoader>

    QUiLoader loader;
    QFile file("dialog.ui");
    file.open(QIODevice::ReadOnly);
    QWidget *dialog = loader.load(&file, parent);
    \endcode

    \c ntuic compiles a form to a header, and \c nt_wrap_ui() and \c nt_enable_autouic() run it from CMake.

    The \c designer/ directory of the \l{Nt Examples}{examples} does both with one form, \c contactdialog.ui:
    \c designer_form compiles it in and adds a check of the fields in a QDialog subclass, and \c designer_loader
    reads it from the program's resources with QUiLoader:

    \code
    add_executable(designer_form designer_form.cpp contactdialog.cpp contactdialog.h contactdialog.ui)
    target_link_libraries(designer_form PRIVATE Nt6::Widgets)
    nt_enable_automoc(designer_form)
    nt_enable_autouic(designer_form)   # contactdialog.h includes "ui_contactdialog.h"
    \endcode

    \section1 What is missing

    Compared with Qt's Designer: the member sheet extension, "Go to slot" (it belongs to an IDE).

    \sa QDesignerCustomWidgetInterface, QExtensionManager, {Using Nt Installer}
*/
