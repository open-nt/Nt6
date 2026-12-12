// MIT License - see LICENSE
#pragma once

// The extension manager of Designer: a plugin gives a widget class extra behaviour (a task menu) through a factory.

#include <QtCore/qhash.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtCore/qvariant.h>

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

#define QDesignerContainerExtension_iid "org.qt-project.Qt.Designer.Container"

// An extension that lets a widget class of a plugin hold pages: the form window adds, removes and orders them
// through it, and writes the pages as child widgets of the widget.
class QDesignerContainerExtension {
public:
    virtual ~QDesignerContainerExtension() = default;
    // The number of pages.
    virtual int count() const = 0;
    // Returns the page at \a index.
    virtual QWidget *widget(int index) const = 0;
    virtual int currentIndex() const = 0;
    virtual void setCurrentIndex(int index) = 0;
    // Adds \a page after the last page, or at \a index.
    virtual void addWidget(QWidget *page) = 0;
    virtual void insertWidget(int index, QWidget *page) = 0;
    // Removes the page at \a index; the form window deletes it.
    virtual void remove(int index) = 0;
    virtual bool canAddWidget() const { return true; }
    virtual bool canRemove(int index) const {
        Q_UNUSED(index)
        return true;
    }
};

#define QDesignerPropertySheetExtension_iid "org.qt-project.Qt.Designer.PropertySheet"

// An extension that decides which properties of a widget the property editor lists, and in which group.
class QDesignerPropertySheetExtension {
public:
    virtual ~QDesignerPropertySheetExtension() = default;
    virtual int count() const = 0;
    virtual int indexOf(const QString &name) const = 0;
    virtual QString propertyName(int index) const = 0;
    virtual QString propertyGroup(int index) const = 0;
    virtual void setPropertyGroup(int index, const QString &group) = 0;
    virtual bool hasReset(int index) const = 0;
    virtual bool reset(int index) = 0;
    virtual bool isVisible(int index) const = 0;
    virtual void setVisible(int index, bool visible) = 0;
    virtual bool isAttribute(int index) const = 0;
    virtual void setAttribute(int index, bool attribute) = 0;
    virtual QVariant property(int index) const = 0;
    virtual void setProperty(int index, const QVariant &value) = 0;
    virtual bool isChanged(int index) const = 0;
    virtual void setChanged(int index, bool changed) = 0;
};

// The interface id of an extension class, for qt_extension().
template <typename T> struct QtExtensionIid;
template <> struct QtExtensionIid<QDesignerTaskMenuExtension> {
    static const char *value() { return QDesignerTaskMenuExtension_iid; }
};

template <> struct QtExtensionIid<QDesignerPropertySheetExtension> {
    static const char *value() { return QDesignerPropertySheetExtension_iid; }
};
template <> struct QtExtensionIid<QDesignerContainerExtension> {
    static const char *value() { return QDesignerContainerExtension_iid; }
};

// Returns the extension of the class \c T that \a manager has for \a object, or nullptr.
template <typename T> T *qt_extension(QAbstractExtensionManager *manager, QObject *object) {
    if (!manager || !object)
        return nullptr;
    QObject *e = manager->extension(object, QString::fromLatin1(QtExtensionIid<T>::value()));
    return e ? dynamic_cast<T *>(e) : nullptr;
}
