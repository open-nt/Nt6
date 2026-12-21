// MIT License - see LICENSE
#pragma once

#include <QtCore/qabstractitemmodel.h>
#include <QtCore/qlist.h>
#include <QtCore/qpointer.h>
#include <QtCore/qvariant.h>
#include <QtQml/qqmlcomponent.h>
#include <QtQml/qqmlcontext.h>
#include <QtQml/qqmllist.h>
#include <QtQml/qqmlparserstatus.h>

// The types of QtQml.Models other than ListModel: ObjectModel, DelegateModel and Instantiator, and the adaptor
// through which Repeater, ListView, GridView and Instantiator read a model of any kind.

namespace QtQuickPrivate {

// The model of a view as its delegates see it: a number of entries, an array (of values or of objects with
// roles), a string list, one QObject or a QAbstractItemModel, whose rows under the root are the entries.
class ModelAdaptor {
public:
    // Sets the model, unwrapping a QVariant held in a QVariant; returns false if it is the one already set.
    bool setModel(const QVariant &model);
    const QVariant &model() const { return m_model; }
    QAbstractItemModel *itemModel() const { return m_itemModel; }
    // The index of an item model whose children are the entries; invalid for the top level.
    QModelIndex rootIndex() const;
    bool setRootIndex(const QModelIndex &root);
    // True if `parent`, the parent of rows that changed, is the root: the change is to the entries.
    bool isRoot(const QModelIndex &parent) const { return parent == rootIndex(); }
    int count() const;
    // The context properties of the delegate of entry `index`: index, model, modelData and the roles.
    QVariantMap entry(int index) const;

private:
    QVariant m_model;
    QPointer<QAbstractItemModel> m_itemModel;
    QPersistentModelIndex m_root;
};

// The names of the properties an object declares with "required property".
QStringList requiredProperties(QObject *object);
// Sets the required properties of `object`, a delegate made by `delegate`, that `entry` (from
// ModelAdaptor::entry()) has a value for, as Qt does.
void setRequiredProperties(QQmlComponent *delegate, QObject *object, const QVariantMap &entry);

} // namespace QtQuickPrivate

class QQmlObjectModel;

// ObjectModel.index, on each object of an ObjectModel.
class QQmlObjectModelAttached : public QObject {
    Q_OBJECT
    Q_PROPERTY(int index READ index NOTIFY indexChanged)

public:
    explicit QQmlObjectModelAttached(QObject *parent = nullptr) : QObject(parent) {}

    int index() const { return m_index; }
    void setIndex(int index);

signals:
    void indexChanged() { emitSignal(&QQmlObjectModelAttached::indexChanged); }

private:
    int m_index = -1;
};

// ObjectModel: a list of items that a view shows as they are, with no delegate.
class QQmlObjectModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QQmlListProperty<QObject> children READ children NOTIFY childrenChanged)
    Q_CLASSINFO("DefaultProperty", "children")

public:
    explicit QQmlObjectModel(QObject *parent = nullptr);
    ~QQmlObjectModel() override;

    int count() const { return static_cast<int>(m_objects.size()); }
    QQmlListProperty<QObject> children();

    Q_INVOKABLE QObject *get(int index) const;
    Q_INVOKABLE void append(QObject *object);
    Q_INVOKABLE void insert(int index, QObject *object);
    Q_INVOKABLE void move(int from, int to, int n = 1);
    Q_INVOKABLE void remove(int index, int n = 1);
    Q_INVOKABLE void clear();

    static QQmlObjectModelAttached *qmlAttachedProperties(QObject *object);

signals:
    void countChanged() { emitSignal(&QQmlObjectModel::countChanged); }
    void childrenChanged() { emitSignal(&QQmlObjectModel::childrenChanged); }

private:
    static void childAppend(QQmlListProperty<QObject> *prop, QObject *object);
    static qsizetype childCount(QQmlListProperty<QObject> *prop);
    static QObject *childAt(QQmlListProperty<QObject> *prop, qsizetype index);
    static void childClear(QQmlListProperty<QObject> *prop);
    // Gives each object its index in ObjectModel.index and tells the views.
    void changed(int oldCount);

    QList<QPointer<QObject>> m_objects;
};

// DelegateModel: a model and the delegate that shows its entries, given together to a view.
class QQmlDelegateModel : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(QVariant model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(QQmlComponent *delegate READ delegate WRITE setDelegate NOTIFY delegateChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QVariant rootIndex READ rootIndex WRITE setRootIndex NOTIFY rootIndexChanged)
    Q_CLASSINFO("DefaultProperty", "delegate")

public:
    explicit QQmlDelegateModel(QObject *parent = nullptr);
    ~QQmlDelegateModel() override;

    QVariant model() const { return m_adaptor.model(); }
    void setModel(const QVariant &model);
    QQmlComponent *delegate() const { return m_delegate; }
    void setDelegate(QQmlComponent *delegate);
    int count() const { return m_count; }
    QVariant rootIndex() const { return QVariant::fromValue(m_adaptor.rootIndex()); }
    void setRootIndex(const QVariant &root);
    QModelIndex rootModelIndex() const { return m_adaptor.rootIndex(); }

    // The index of the model's item at `index` under the root.
    Q_INVOKABLE QVariant modelIndex(int index) const;
    // The parent of the root, to go one level up.
    Q_INVOKABLE QVariant parentModelIndex() const;

    void classBegin() override {}
    void componentComplete() override { updateCount(); }

signals:
    void rootIndexChanged() { emitSignal(&QQmlDelegateModel::rootIndexChanged); }
    void modelChanged() { emitSignal(&QQmlDelegateModel::modelChanged); }
    void delegateChanged() { emitSignal(&QQmlDelegateModel::delegateChanged); }
    void countChanged() { emitSignal(&QQmlDelegateModel::countChanged); }

private:
    void updateCount();

    QtQuickPrivate::ModelAdaptor m_adaptor;
    QPointer<QQmlComponent> m_delegate;
    QList<QMetaObject::Connection> m_connections;
    int m_count = 0;
};

// Instantiator: makes an object from its delegate for each entry of its model, without a visual parent.
class QQmlInstantiator : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(bool active READ isActive WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(bool asynchronous READ isAsync WRITE setAsync NOTIFY asynchronousChanged)
    Q_PROPERTY(QVariant model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(QQmlComponent *delegate READ delegate WRITE setDelegate NOTIFY delegateChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QObject *object READ object NOTIFY objectChanged)
    Q_CLASSINFO("DefaultProperty", "delegate")

public:
    explicit QQmlInstantiator(QObject *parent = nullptr);
    ~QQmlInstantiator() override;

    bool isActive() const { return m_active; }
    void setActive(bool active);
    bool isAsync() const { return m_async; }
    void setAsync(bool async);
    QVariant model() const { return m_model; }
    void setModel(const QVariant &model);
    QQmlComponent *delegate() const { return m_delegate; }
    void setDelegate(QQmlComponent *delegate);
    int count() const { return static_cast<int>(m_objects.size()); }
    QObject *object() const { return m_objects.isEmpty() ? nullptr : m_objects.constFirst().data(); }

    Q_INVOKABLE QObject *objectAt(int index) const;

    void classBegin() override {}
    void componentComplete() override;

signals:
    void activeChanged() { emitSignal(&QQmlInstantiator::activeChanged); }
    void asynchronousChanged() { emitSignal(&QQmlInstantiator::asynchronousChanged); }
    void modelChanged() { emitSignal(&QQmlInstantiator::modelChanged); }
    void delegateChanged() { emitSignal(&QQmlInstantiator::delegateChanged); }
    void countChanged() { emitSignal(&QQmlInstantiator::countChanged); }
    void objectChanged() { emitSignal(&QQmlInstantiator::objectChanged); }
    void objectAdded(int index, QObject *object) { emitSignal(&QQmlInstantiator::objectAdded, index, object); }
    void objectRemoved(int index, QObject *object) { emitSignal(&QQmlInstantiator::objectRemoved, index, object); }

private:
    void regenerate();
    void clear();
    void updateRows(int first, int last);

    QVariant m_model;
    QtQuickPrivate::ModelAdaptor m_adaptor;
    QPointer<QQmlComponent> m_delegate;
    QList<QMetaObject::Connection> m_connections;
    QList<QPointer<QObject>> m_objects;
    QList<QPointer<QQmlContext>> m_contexts;
    bool m_active = true;
    bool m_async = false;
    bool m_complete = false;
};
