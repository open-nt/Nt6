// MIT License - see LICENSE
#include <QtUiTools/quiloader.h>

#include "ui_dom_p.h"
#include "uiplugins_p.h"
#include "uibuilder_p.h"

#include <QtCore/qiodevice.h>
#include <QtUiPlugin/customwidget.h>
#include <QtGui/qaction.h>
#include <QtGui/qactiongroup.h>
#include <QtWidgets/qlayout.h>
#include <QtWidgets/qwidget.h>

namespace {

// The builder of one QUiLoader: its functions call those of the loader, which a program may have overridden.
class LoaderBuilder final : public QtUiPrivate::UiBuilder {
public:
    explicit LoaderBuilder(QUiLoader *loader) : m_loader(loader) {}

    QWidget *createWidget(const QString &className, QWidget *parent, const QString &name) override {
        return m_loader->createWidget(className, parent, name);
    }
    QLayout *createLayout(const QString &className, QObject *parent, const QString &name) override {
        return m_loader->createLayout(className, parent, name);
    }
    QActionGroup *createActionGroup(QObject *parent, const QString &name) override {
        return m_loader->createActionGroup(parent, name);
    }
    QAction *createAction(QObject *parent, const QString &name) override {
        return m_loader->createAction(parent, name);
    }

private:
    QUiLoader *m_loader;
};

// What the loader's own functions make: the same as the builder's.
class DefaultBuilder final : public QtUiPrivate::UiBuilder {};

} // namespace

struct QUiLoader::Private {
    QStringList pluginPaths;
    QtUiPrivate::UiPluginScanner scanner;
    QList<QtUiPrivate::UiPluginEntry> plugins;
    QDir workingDirectory;
    bool languageChange = false;
    bool translation = true;
    QString error;
};

/*!
    \module NtUiTools
    \title Nt UI Tools C++ Classes
    \brief Builds the widgets of a Qt Widgets Designer form while the program runs.
    \cmaketarget Nt::UiTools

    Nt UI Tools has QUiLoader, which reads a \c .ui file and makes the widgets, layouts and actions that it describes.

    Link with \c Nt::UiTools and include \c{<QtUiTools>}.
*/

/*!
    \class QUiLoader
    \inmodule NtUiTools
    \brief The QUiLoader class builds the widgets of a form from a \c .ui file while the program runs.

    A form that Qt Widgets Designer or Nt Designer has saved is read with load(), which returns the top-level widget.
    The widgets of the form are found by their object names:

    \code
    QUiLoader loader;
    QFile file(":/forms/settings.ui");
    file.open(QFile::ReadOnly);
    QWidget *form = loader.load(&file, this);
    auto *name = form->findChild<QLineEdit *>("nameEdit");
    QMetaObject::connectSlotsByName(form);
    \endcode

    The loader makes the widgets of Nt Widgets that the Designer's widget box has, and the layouts. A class that it
    does not make is made as the class it extends, if the form says so as a promoted widget; reimplement
    createWidget() to make others.

    \differences
    The custom widget plug-ins of Designer (\c QDesignerCustomWidgetInterface) in the folders that addPluginPath()
    lists are loaded, and createWidget() makes their widgets; \c initialize() is not called on them. The \c QOpenGLWidget, the multimedia and the chart widgets are not made. isLanguageChangeEnabled()
    is kept; the loader does not retranslate a form when the language changes. The \c locale property is not read.
    Resources named in the \c resources element are not registered: compile them in, or register them first.
    \enddifferences

    \sa QWidget, QFile
*/

/*!
    Creates a loader with the given \a parent.
*/
QUiLoader::QUiLoader(QObject *parent) : QObject(parent), d(new Private) {}

/*!
    Destroys the loader. The widgets it made are not deleted.
*/
QUiLoader::~QUiLoader() = default;

/*!
    Returns the directories searched for custom widget plug-ins.

    \sa addPluginPath()
*/
QStringList QUiLoader::pluginPaths() const { return d->pluginPaths; }

/*!
    Clears the list of plug-in directories.

    \sa pluginPaths()
*/
void QUiLoader::clearPluginPaths() {
    d->pluginPaths.clear();
    d->plugins.clear();
}

/*!
    Adds \a path to the list of plug-in directories.

    \sa pluginPaths()
*/
void QUiLoader::addPluginPath(const QString &path) {
    d->pluginPaths.append(path);
    d->plugins.append(d->scanner.scan(path));
}

/*!
    Loads the form that \a device holds and returns its top-level widget, made as a child of \a parentWidget, or
    returns \c nullptr if it cannot be read; errorString() says why. The device must be open for reading.

    \sa errorString(), createWidget()
*/
QWidget *QUiLoader::load(QIODevice *device, QWidget *parentWidget) {
    d->error.clear();
    if (!device || !device->isReadable()) {
        d->error = QStringLiteral("the device cannot be read");
        return nullptr;
    }
    QString error;
    const QtUiPrivate::DomPtr ui = QtUiPrivate::readUi(device, &error);
    if (!ui) {
        d->error = error;
        return nullptr;
    }
    LoaderBuilder builder(this);
    builder.translationEnabled = d->translation;
    builder.workingDirectory = d->workingDirectory;
    QWidget *form = builder.build(*ui, parentWidget);
    if (!form)
        d->error = builder.errorText;
    return form;
}

/*!
    Returns the names of the widget classes that createWidget() makes.

    \sa availableLayouts()
*/
QStringList QUiLoader::availableWidgets() const {
    QStringList names = QtUiPrivate::UiBuilder::widgetClasses();
    for (const auto &p : d->plugins)
        if (!names.contains(p.widget->name()))
            names.append(p.widget->name());
    return names;
}

/*!
    Returns the names of the layout classes that createLayout() makes.

    \sa availableWidgets()
*/
QStringList QUiLoader::availableLayouts() const { return QtUiPrivate::UiBuilder::layoutClasses(); }

/*!
    Creates a widget of the class \a className as a child of \a parent, named \a name, and returns it, or returns
    \c nullptr if the class is not known. load() calls it for each widget of the form; reimplement it to make widgets
    of other classes.

    \sa availableWidgets()
*/
QWidget *QUiLoader::createWidget(const QString &className, QWidget *parent, const QString &name) {
    for (const auto &p : d->plugins)
        if (p.widget->name() == className) {
            QWidget *w = p.widget->createWidget(parent);
            if (w)
                w->setObjectName(name);
            return w;
        }
    DefaultBuilder builder;
    return builder.createWidget(className, parent, name);
}

/*!
    Creates a layout of the class \a className named \a name, and returns it, or returns \c nullptr if the class is
    not known. If \a parent is a widget the layout is its layout.

    \sa availableLayouts()
*/
QLayout *QUiLoader::createLayout(const QString &className, QObject *parent, const QString &name) {
    DefaultBuilder builder;
    return builder.createLayout(className, parent, name);
}

/*!
    Creates an action group as a child of \a parent, named \a name.

    \sa createAction()
*/
QActionGroup *QUiLoader::createActionGroup(QObject *parent, const QString &name) {
    DefaultBuilder builder;
    return builder.createActionGroup(parent, name);
}

/*!
    Creates an action as a child of \a parent, named \a name.

    \sa createActionGroup()
*/
QAction *QUiLoader::createAction(QObject *parent, const QString &name) {
    DefaultBuilder builder;
    return builder.createAction(parent, name);
}

/*!
    Sets the directory that the relative paths of icons and pixmaps in a form are relative to, to \a dir.

    \sa workingDirectory()
*/
void QUiLoader::setWorkingDirectory(const QDir &dir) { d->workingDirectory = dir; }

/*!
    Returns the directory that relative paths in a form are relative to. It is the current directory unless
    setWorkingDirectory() has set another.

    \sa setWorkingDirectory()
*/
QDir QUiLoader::workingDirectory() const { return d->workingDirectory; }

/*!
    Sets whether the widgets that load() makes retranslate when the language changes to \a enabled. Nt keeps the
    value and does nothing with it.

    \sa isLanguageChangeEnabled()
*/
void QUiLoader::setLanguageChangeEnabled(bool enabled) { d->languageChange = enabled; }

/*!
    Returns whether language change handling is enabled; it is off by default.

    \sa setLanguageChangeEnabled()
*/
bool QUiLoader::isLanguageChangeEnabled() const { return d->languageChange; }

/*!
    Sets whether the texts of a form are translated with QCoreApplication::translate() to \a enabled. It is on by
    default.

    \sa isTranslationEnabled()
*/
void QUiLoader::setTranslationEnabled(bool enabled) { d->translation = enabled; }

/*!
    Returns whether the texts of a form are translated.

    \sa setTranslationEnabled()
*/
bool QUiLoader::isTranslationEnabled() const { return d->translation; }

/*!
    Returns a description of why the last load() failed, or an empty string if it did not.
*/
QString QUiLoader::errorString() const { return d->error; }

#include "moc_quiloader.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
