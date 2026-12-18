// MIT License - see LICENSE
#include "qpa/qplatforminputcontext_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qjsonarray.h>
#include <QtCore/qjsonobject.h>
#include <QtGui/qevent.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qinputmethod.h>

#ifndef QT_NO_LIBRARY
#include <QtCore/qlibrary.h>
#include <QtCore/qpluginloader.h>
#endif

#include <vector>

QPlatformInputContext::QPlatformInputContext() = default;

QPlatformInputContext::~QPlatformInputContext() = default;

void QPlatformInputContext::invokeAction(QInputMethod::Action action, int cursorPosition) {
    // A click in the text being composed commits it, as most input methods do.
    (void)cursorPosition;
    if (action == QInputMethod::Click)
        commit();
}

void QPlatformInputContext::setInputItem(QWindow *window, int minimumHeight, const QRect &item) {
    (void)window;
    (void)minimumHeight;
    (void)item;
}

bool QPlatformInputContext::inputMethodAccepted() const {
    QObject *focus = QGuiApplication::focusObject();
    if (!focus)
        return false;
    QInputMethodQueryEvent query(Qt::ImEnabled);
    QCoreApplication::sendEvent(focus, &query);
    return query.value(Qt::ImEnabled).toBool();
}

void QPlatformInputContext::emitKeyboardRectChanged() {
    emit QGuiApplication::inputMethod() -> keyboardRectangleChanged();
}

void QPlatformInputContext::emitAnimatingChanged() { emit QGuiApplication::inputMethod() -> animatingChanged(); }

void QPlatformInputContext::emitInputPanelVisibleChanged() { emit QGuiApplication::inputMethod() -> visibleChanged(); }

void QPlatformInputContext::emitLocaleChanged() { emit QGuiApplication::inputMethod() -> localeChanged(); }

void QPlatformInputContext::emitInputDirectionChanged(Qt::LayoutDirection newDirection) {
    emit QGuiApplication::inputMethod() -> inputDirectionChanged(newDirection);
}

QPlatformInputContextPlugin::QPlatformInputContextPlugin(QObject *parent) : QObject(parent) {}

QPlatformInputContextPlugin::~QPlatformInputContextPlugin() = default;

namespace {

struct RegisteredInputContext {
    QString key;
    QtPrivate::PlatformInputContextFactory create;
};

std::vector<RegisteredInputContext> &registeredInputContexts() {
    static auto *list = new std::vector<RegisteredInputContext>;
    return *list;
}

// The input method that `create` makes, if it is valid.
QPlatformInputContext *keepValid(QPlatformInputContext *context) {
    if (context && context->isValid())
        return context;
    delete context;
    return nullptr;
}

#ifndef QT_NO_LIBRARY
// The input method `key` of the plugin `instance` with the metadata `meta`, if the plugin makes one.
QPlatformInputContext *fromPlugin(QObject *instance, const QJsonObject &meta, const QString &key,
                                  const QStringList &params) {
    if (!instance ||
        meta.value(QStringLiteral("IID")).toString() != QLatin1String(QPlatformInputContextFactoryInterface_iid))
        return nullptr;
    const QJsonArray keys = meta.value(QStringLiteral("MetaData")).toObject().value(QStringLiteral("Keys")).toArray();
    bool listed = false;
    for (const auto &k : keys)
        listed = listed || k.toString().compare(key, Qt::CaseInsensitive) == 0;
    if (!listed)
        return nullptr;
    // The IID says that the root object is a QPlatformInputContextPlugin.
    return keepValid(static_cast<QPlatformInputContextPlugin *>(instance)->create(key, params));
}
#endif

} // namespace

namespace QtPrivate {

void registerPlatformInputContext(const char *key, PlatformInputContextFactory create) {
    registeredInputContexts().push_back(RegisteredInputContext{QString::fromLatin1(key), create});
}

QPlatformInputContext *createPlatformInputContext(const QString &spec) {
    QStringList params = spec.split(QLatin1Char(':'));
    const QString key = params.takeFirst().trimmed();
    if (key.isEmpty() || key.compare(QLatin1String("none"), Qt::CaseInsensitive) == 0)
        return nullptr;
    const auto registered = [&key, &params]() -> QPlatformInputContext * {
        for (const RegisteredInputContext &entry : registeredInputContexts()) {
            if (entry.key.compare(key, Qt::CaseInsensitive) == 0) {
                if (QPlatformInputContext *context = keepValid(entry.create(params)))
                    return context;
            }
        }
        return nullptr;
    };
    if (QPlatformInputContext *context = registered())
        return context;
#ifndef QT_NO_LIBRARY
    for (const QStaticPlugin &plugin : QPluginLoader::staticPlugins()) {
        if (QPlatformInputContext *context = fromPlugin(plugin.instance(), plugin.metaData(), key, params))
            return context;
    }
    // In a shared build, the Nt module that has the input method of Qt's name registers it when it is loaded, though
    // the program does not link it. The library stays loaded for as long as the process runs.
    if (key.compare(QLatin1String("qtvirtualkeyboard"), Qt::CaseInsensitive) == 0) {
        QLibrary module(QStringLiteral("NtVirtualKeyboard"));
        if (module.load()) {
            if (QPlatformInputContext *context = registered())
                return context;
        }
    }
    QPluginLoader loader(key);
    if (QPlatformInputContext *context = fromPlugin(loader.instance(), loader.metaData(), key, params))
        return context;
#endif
    return nullptr;
}

} // namespace QtPrivate
