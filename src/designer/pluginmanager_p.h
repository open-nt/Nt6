// MIT License - see LICENSE
#pragma once

// The custom widget plugins of Designer: found in the plugin folders, initialized, and made known to the form builder
// (so that forms with their widgets can be built and edited) and to the widget box.

#include "widgetbox_p.h"

#include <QtCore/qobject.h>
#include <QtCore/qset.h>
#include <QtGui/qicon.h>
#include <QtUiPlugin/customwidget.h>

#include <memory>

namespace QtUiPrivate {
class UiPluginScanner;
}

namespace QtDesignerPrivate {

struct PluginInfo {
    QString fileName; // the library
    QString className;
    QString group;
    QString toolTip;
    QIcon icon;
    bool isContainer = false;
};

class PluginManager : public QObject {
    Q_OBJECT
public:
    explicit PluginManager(QDesignerFormEditorInterface *core, QObject *parent = nullptr);
    ~PluginManager() override;

    // The folders where plugins are looked for: "designer" in each library path and in each folder of QT_PLUGIN_PATH.
    static QStringList defaultPaths();
    // Loads the plugins of the folders; returns how many widgets were added.
    int load(const QStringList &folders);
    // Adds widgets that the program links itself, as if a plugin had given them; the classes that are known are skipped.
    int addBuiltIn(const QList<QDesignerCustomWidgetInterface *> &widgets);
    QList<PluginInfo> plugins() const { return m_plugins; }
    // What went wrong while loading: one line for each library.
    QStringList errors() const { return m_errors; }
    // The widget box categories of the plugin widgets: one for each group.
    QList<WidgetBoxCategory> categories() const;
    bool isContainerClass(const QString &className) const { return m_containers.contains(className); }

signals:
    void pluginsChanged();

private:
    bool add(const QString &fileName, QDesignerCustomWidgetInterface *widget);
    QDesignerFormEditorInterface *m_core;
    std::unique_ptr<QtUiPrivate::UiPluginScanner> m_scanner;
    QList<PluginInfo> m_plugins;
    QStringList m_errors;
    QSet<QString> m_containers;
};

} // namespace QtDesignerPrivate
