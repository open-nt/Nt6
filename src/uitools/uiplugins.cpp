// MIT License - see LICENSE
#include "uiplugins_p.h"

#include <QtCore/qdir.h>
#include <QtCore/qpluginloader.h>
#include <QtUiPlugin/customwidget.h>

namespace QtUiPrivate {

UiPluginScanner::UiPluginScanner() = default;
UiPluginScanner::~UiPluginScanner() = default;

QList<UiPluginEntry> UiPluginScanner::scan(const QString &folder, QStringList *errors) {
    QList<UiPluginEntry> found;
    const QDir dir(folder);
    const QStringList files = dir.entryList(
        {QStringLiteral("*.so"), QStringLiteral("*.dll"), QStringLiteral("*.dylib")}, QDir::Files, QDir::Name);
    for (const QString &name : files) {
        const QString path = dir.filePath(name);
        auto loader = std::make_shared<QPluginLoader>(path);
        QObject *root = loader->instance();
        if (!root) {
            if (errors)
                errors->append(QStringLiteral("%1: %2").arg(path, loader->errorString()));
            continue;
        }
        m_loaders.append(loader);
        if (auto *collection = qobject_cast<QDesignerCustomWidgetCollectionInterface *>(root)) {
            for (QDesignerCustomWidgetInterface *w : collection->customWidgets())
                if (w)
                    found.append({path, w});
        } else if (auto *single = qobject_cast<QDesignerCustomWidgetInterface *>(root)) {
            found.append({path, single});
        } else if (errors) {
            errors->append(QStringLiteral("%1: not a custom widget plugin").arg(path));
        }
    }
    return found;
}

} // namespace QtUiPrivate
