// MIT License - see LICENSE
#pragma once

// The plugin interfaces of Qt Widgets Designer: a plugin makes a widget class available in the widget box of
// Designer, and to QUiLoader. A plugin must be built against Nt.

#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtGui/qicon.h>
#include <QtWidgets/qwidget.h>

class QDesignerFormEditorInterface;

class QDesignerCustomWidgetInterface {
public:
    virtual ~QDesignerCustomWidgetInterface() = default;

    // The class name of the widget.
    virtual QString name() const = 0;
    // The category of the widget box that the widget is in.
    virtual QString group() const = 0;
    virtual QString toolTip() const = 0;
    virtual QString whatsThis() const = 0;
    // The header that the generated code includes for the class.
    virtual QString includeFile() const = 0;
    virtual QIcon icon() const = 0;
    // Whether other widgets can be dropped into the widget.
    virtual bool isContainer() const = 0;
    virtual QWidget *createWidget(QWidget *parent) = 0;
    virtual bool isInitialized() const { return false; }
    virtual void initialize(QDesignerFormEditorInterface *core) { Q_UNUSED(core); }
    // The form that a widget of the class is made from (the widget element of a .ui file), or an empty string.
    virtual QString domXml() const { return {}; }
    virtual QString codeTemplate() const { return {}; }
};

#define QDesignerCustomWidgetInterface_iid "org.qt-project.Qt.QDesignerCustomWidgetInterface"
Q_DECLARE_INTERFACE(QDesignerCustomWidgetInterface, QDesignerCustomWidgetInterface_iid)

class QDesignerCustomWidgetCollectionInterface {
public:
    virtual ~QDesignerCustomWidgetCollectionInterface() = default;
    virtual QList<QDesignerCustomWidgetInterface *> customWidgets() const = 0;
};

#define QDesignerCustomWidgetCollectionInterface_iid "org.qt-project.Qt.QDesignerCustomWidgetCollectionInterface"
Q_DECLARE_INTERFACE(QDesignerCustomWidgetCollectionInterface, QDesignerCustomWidgetCollectionInterface_iid)
