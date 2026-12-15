// MIT License - see LICENSE
#pragma once

// Finds and loads the custom widget plugins of Designer in a folder. Shared by QUiLoader and Nt Designer.

#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>

#include <memory>

class QDesignerCustomWidgetInterface;
class QPluginLoader;

namespace QtUiPrivate {

struct UiPluginEntry {
    QString fileName;                       // the library that holds the widget
    QDesignerCustomWidgetInterface *widget; // owned by the plugin
};

// The libraries that were loaded stay loaded as long as the object lives.
class UiPluginScanner {
public:
    UiPluginScanner();
    ~UiPluginScanner();
    UiPluginScanner(const UiPluginScanner &) = delete;
    UiPluginScanner &operator=(const UiPluginScanner &) = delete;

    // Loads every library of the folder that is a custom widget plugin (a widget, or a collection of widgets) and
    // returns the widgets. Libraries that cannot be loaded or hold something else add a line to `errors`.
    QList<UiPluginEntry> scan(const QString &folder, QStringList *errors = nullptr);

private:
    QList<std::shared_ptr<QPluginLoader>> m_loaders;
};

} // namespace QtUiPrivate
