// MIT License - see LICENSE
#pragma once

#include <QtCore/qpointer.h>
#include <QtCore/qurl.h>
#include <QtCore/qvariant.h>
#include <QtQml/qqmlcomponent.h>
#include <QtQml/qqmlcontext.h>
#include <QtQuick/qquickitem.h>

#include "qqmlmodels_p.h"

class QAbstractItemModel;

// Repeater: makes one item from its delegate for each entry of its model, as siblings of itself.
class QQuickRepeater : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QVariant model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(QQmlComponent *delegate READ delegate WRITE setDelegate NOTIFY delegateChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_CLASSINFO("DefaultProperty", "delegate")

public:
    explicit QQuickRepeater(QQuickItem *parent = nullptr);
    ~QQuickRepeater() override;

    QVariant model() const { return m_model; }
    void setModel(const QVariant &model);
    QQmlComponent *delegate() const { return m_delegate; }
    void setDelegate(QQmlComponent *delegate);
    int count() const { return static_cast<int>(m_items.size()); }

    Q_INVOKABLE QQuickItem *itemAt(int index) const;

signals:
    void modelChanged() { emitSignal(&QQuickRepeater::modelChanged); }
    void delegateChanged() { emitSignal(&QQuickRepeater::delegateChanged); }
    void countChanged() { emitSignal(&QQuickRepeater::countChanged); }
    void itemAdded(int index, QQuickItem *item) { emitSignal(&QQuickRepeater::itemAdded, index, item); }
    void itemRemoved(int index, QQuickItem *item) { emitSignal(&QQuickRepeater::itemRemoved, index, item); }

protected:
    void componentComplete() override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;

private:
    int modelCount() const;
    // The context properties of entry `index`: index, modelData, model and the roles of an item model.
    QVariantMap entry(int index) const;
    // Reads the model through the adaptor: the model itself, or that of a DelegateModel; follows its rows.
    void connectItemModel();
    void regenerate();
    void clear();
    void updateRows(int first, int last);

    QVariant m_model;
    QPointer<QQmlComponent> m_delegate;
    QtQuickPrivate::ModelAdaptor m_adaptor;
    QPointer<QQmlObjectModel> m_objectModel;
    QPointer<QQmlDelegateModel> m_delegateModel;
    QList<QMetaObject::Connection> m_modelConnections;
    QList<QMetaObject::Connection> m_wrapperConnections;
    QList<QPointer<QQuickItem>> m_items;
    bool m_ownsItems = true; // false when the items are those of an ObjectModel
    QList<QPointer<QQmlContext>> m_contexts;
};

// Loader: makes an item from a component or a document when it is active, and sizes itself to it.
class QQuickLoader : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(QUrl source READ source WRITE setSourceUrl NOTIFY sourceChanged)
    Q_PROPERTY(QQmlComponent *sourceComponent READ sourceComponent WRITE setSourceComponent RESET resetSourceComponent
                   NOTIFY sourceComponentChanged)
    Q_PROPERTY(QObject *item READ item NOTIFY itemChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(qreal progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(bool asynchronous READ asynchronous WRITE setAsynchronous NOTIFY asynchronousChanged)

public:
    enum Status { Null, Ready, Loading, Error };
    Q_ENUM(Status)

    explicit QQuickLoader(QQuickItem *parent = nullptr);
    ~QQuickLoader() override;

    bool active() const { return m_active; }
    void setActive(bool active);
    QUrl source() const { return m_source; }
    void setSourceUrl(const QUrl &url);
    QQmlComponent *sourceComponent() const { return m_component; }
    void setSourceComponent(QQmlComponent *component);
    void resetSourceComponent() { setSourceComponent(nullptr); }
    QObject *item() const { return m_item; }
    Status status() const { return m_status; }
    qreal progress() const { return m_status == Ready ? 1.0 : 0.0; }
    bool asynchronous() const { return m_async; }
    void setAsynchronous(bool asynchronous);

    // Loads `source`, with the properties in `properties` set before its bindings run.
    Q_INVOKABLE void setSource(const QUrl &source, const QVariantMap &properties);

signals:
    void activeChanged() { emitSignal(&QQuickLoader::activeChanged); }
    void sourceChanged() { emitSignal(&QQuickLoader::sourceChanged); }
    void sourceComponentChanged() { emitSignal(&QQuickLoader::sourceComponentChanged); }
    void itemChanged() { emitSignal(&QQuickLoader::itemChanged); }
    void statusChanged() { emitSignal(&QQuickLoader::statusChanged); }
    void progressChanged() { emitSignal(&QQuickLoader::progressChanged); }
    void asynchronousChanged() { emitSignal(&QQuickLoader::asynchronousChanged); }
    void loaded() { emitSignal(&QQuickLoader::loaded); }

protected:
    void componentComplete() override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    void load();
    void unload();
    void setStatus(Status status);
    void updateSize();

    QUrl m_source;
    QVariantMap m_initialProperties;
    QPointer<QQmlComponent> m_component;
    QPointer<QQmlComponent> m_ownComponent;
    QPointer<QObject> m_item;
    QPointer<QQmlContext> m_context;
    QList<QMetaObject::Connection> m_itemConnections;
    Status m_status = Null;
    bool m_active = true;
    bool m_async = false;
    bool m_updatingSize = false;
};
