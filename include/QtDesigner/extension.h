// MIT License - see LICENSE
#pragma once

// The extension manager of Designer: a plugin gives a widget class extra behaviour (a task menu) through a factory.

#include <QtCore/qhash.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>

class QAction;
class QWidget;

class QAbstractExtensionFactory {
public:
    virtual ~QAbstractExtensionFactory() = default;
    virtual QObject *extension(QObject *object, const QString &iid) const = 0;
};

class QAbstractExtensionManager {
public:
    virtual ~QAbstractExtensionManager() = default;
    virtual void registerExtensions(QAbstractExtensionFactory *factory, const QString &iid = QString()) = 0;
    virtual void unregisterExtensions(QAbstractExtensionFactory *factory, const QString &iid = QString()) = 0;
    virtual QObject *extension(QObject *object, const QString &iid) const = 0;
};

class QExtensionManager : public QObject, public QAbstractExtensionManager {
public:
    explicit QExtensionManager(QObject *parent = nullptr) : QObject(parent) {}

    void registerExtensions(QAbstractExtensionFactory *factory, const QString &iid = QString()) override {
        if (factory)
            m_factories[iid].prepend(factory);
    }
    void unregisterExtensions(QAbstractExtensionFactory *factory, const QString &iid = QString()) override {
        m_factories[iid].removeAll(factory);
    }
    // The factories of the interface are asked first, newest first, then those for any interface.
    QObject *extension(QObject *object, const QString &iid) const override {
        for (const QString &key : {iid, QString()})
            for (QAbstractExtensionFactory *f : m_factories.value(key))
                if (QObject *e = f->extension(object, iid))
                    return e;
        return nullptr;
    }

private:
    QHash<QString, QList<QAbstractExtensionFactory *>> m_factories;
};

class QExtensionFactory : public QObject, public QAbstractExtensionFactory {
public:
    explicit QExtensionFactory(QExtensionManager *parent = nullptr) : QObject(parent), m_manager(parent) {}

    QObject *extension(QObject *object, const QString &iid) const override {
        return createExtension(object, iid, m_manager);
    }
    QExtensionManager *extensionManager() const { return m_manager; }

protected:
    virtual QObject *createExtension(QObject *object, const QString &iid, QObject *parent) const {
        Q_UNUSED(object)
        Q_UNUSED(iid)
        Q_UNUSED(parent)
        return nullptr;
    }

private:
    QExtensionManager *m_manager;
};

#define QDesignerTaskMenuExtension_iid "org.qt-project.Qt.Designer.TaskMenu"

// An extension that adds actions to the context menu of a widget on a form (the task menu).
class QDesignerTaskMenuExtension {
public:
    virtual ~QDesignerTaskMenuExtension() = default;
    // The actions to add to the context menu, in order.
    virtual QList<QAction *> taskActions() const = 0;
    // The action that a double click on the widget runs, or nullptr.
    virtual QAction *preferredEditAction() const { return nullptr; }
};

// The interface id of an extension class, for qt_extension().
template <typename T> struct QtExtensionIid;
template <> struct QtExtensionIid<QDesignerTaskMenuExtension> {
    static const char *value() { return QDesignerTaskMenuExtension_iid; }
};

// Returns the extension of the class \c T that \a manager has for \a object, or nullptr.
template <typename T> T *qt_extension(QAbstractExtensionManager *manager, QObject *object) {
    if (!manager || !object)
        return nullptr;
    QObject *e = manager->extension(object, QString::fromLatin1(QtExtensionIid<T>::value()));
    return e ? dynamic_cast<T *>(e) : nullptr;
}
