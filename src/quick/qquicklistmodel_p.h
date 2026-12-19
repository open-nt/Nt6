// MIT License - see LICENSE
#pragma once

#include <QtCore/qabstractitemmodel.h>
#include <QtCore/qlist.h>
#include <QtCore/qpointer.h>
#include <QtCore/qvariant.h>
#include <QtQml/qqmllist.h>
#include <QtQml/qqmlparserstatus.h>

#include "qqmlengine_p.h"

// ListElement: one row of a ListModel, written in QML. Its properties are not declared: each binding names a
// role of the model and gives its value.
class QQuickListElement : public QObject, public QtQmlPrivate::CustomBindings {
    Q_OBJECT

public:
    explicit QQuickListElement(QObject *parent = nullptr);
    ~QQuickListElement() override;

    void setCustomBinding(const QString &name, const QtJSPrivate::Value &constant, QtJSPrivate::Function *function,
                          const QString &location) override;
    // The roles and their values, in the order they were written; a value that is a script is run now.
    QList<QPair<QString, QVariant>> values() const;

private:
    struct Entry {
        QString name;
        QtJSPrivate::Value constant;
        QtJSPrivate::Function *function = nullptr;
        QString location;
    };
    QList<Entry> m_entries;
};

// ListModel: a list model whose rows are written in QML with ListElement, or added from scripts with append(),
// insert() and set(). Its roles are the names its rows use.
class QQuickListModel : public QAbstractListModel, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(bool dynamicRoles READ dynamicRoles WRITE setDynamicRoles NOTIFY dynamicRolesChanged)
    Q_PROPERTY(QQmlListProperty<QObject> elements READ elements)
    Q_CLASSINFO("DefaultProperty", "elements")

public:
    explicit QQuickListModel(QObject *parent = nullptr);
    ~QQuickListModel() override;

    int count() const { return static_cast<int>(m_rows.size()); }
    bool dynamicRoles() const { return m_dynamicRoles; }
    void setDynamicRoles(bool dynamicRoles);
    QQmlListProperty<QObject> elements();

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    bool setData(const QModelIndex &index, const QVariant &value, int role) override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void append(const QVariant &value);
    Q_INVOKABLE void insert(int index, const QVariant &value);
    Q_INVOKABLE void remove(int index, int count = 1);
    Q_INVOKABLE void clear();
    Q_INVOKABLE QVariantMap get(int index) const;
    Q_INVOKABLE void set(int index, const QVariantMap &values);
    Q_INVOKABLE void setProperty(int index, const QString &property, const QVariant &value);
    Q_INVOKABLE void move(int from, int to, int count);
    Q_INVOKABLE void sync() {}

    void classBegin() override {}
    void componentComplete() override;

signals:
    void countChanged() { emitSignal(&QQuickListModel::countChanged); }
    void dynamicRolesChanged() { emitSignal(&QQuickListModel::dynamicRolesChanged); }

private:
    using Row = QHash<int, QVariant>;

    // The role of `name`, made if the model has none yet; -1 if a new role cannot be made.
    int roleFor(const QString &name, bool create);
    Row rowFrom(const QVariantMap &values);
    QList<QVariantMap> mapsFrom(const QVariant &value) const;
    void insertEntries(int index, const QList<QVariantMap> &maps, const char *function);

    static void elementsAppend(QQmlListProperty<QObject> *prop, QObject *object);
    static qsizetype elementsCount(QQmlListProperty<QObject> *prop);
    static QObject *elementsAt(QQmlListProperty<QObject> *prop, qsizetype index);
    static void elementsClear(QQmlListProperty<QObject> *prop);

    QList<Row> m_rows;
    QList<QByteArray> m_roles; // role Qt::UserRole + i is m_roles[i]
    QList<QPointer<QQuickListElement>> m_elements;
    bool m_dynamicRoles = false;
    bool m_complete = false;
};
