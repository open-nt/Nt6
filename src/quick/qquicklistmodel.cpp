// MIT License - see LICENSE
#include "qquicklistmodel_p.h"

#include "qjsruntime_p.h"

#include <QtCore/qdebug.h>

using QtQmlPrivate::EngineData;

// QQuickListElement

QQuickListElement::QQuickListElement(QObject *parent) : QObject(parent) {}

QQuickListElement::~QQuickListElement() = default;

void QQuickListElement::setCustomBinding(const QString &name, const QtJSPrivate::Value &constant,
                                         QtJSPrivate::Function *function, const QString &location) {
    for (Entry &e : m_entries) {
        if (e.name == name) {
            e = Entry{name, constant, function, location};
            return;
        }
    }
    m_entries.append(Entry{name, constant, function, location});
}

QList<QPair<QString, QVariant>> QQuickListElement::values() const {
    QList<QPair<QString, QVariant>> out;
    EngineData *data = EngineData::of(this);
    if (!data)
        return out;
    for (const Entry &e : m_entries) {
        QVariant value;
        if (e.function) {
            try {
                value = data->rt->toVariant(
                    data->rt->call(QtJSPrivate::Value::object(e.function), QtJSPrivate::Value(), {}));
            } catch (...) {
                data->warn(e.location, QStringLiteral("ListElement: the value of \"%1\" failed").arg(e.name));
                continue;
            }
        } else {
            value = data->rt->toVariant(e.constant);
        }
        out.append({e.name, value});
    }
    return out;
}

// QQuickListModel

QQuickListModel::QQuickListModel(QObject *parent) : QAbstractListModel(parent) {}

QQuickListModel::~QQuickListModel() = default;

void QQuickListModel::setDynamicRoles(bool dynamicRoles) {
    if (m_dynamicRoles == dynamicRoles)
        return;
    m_dynamicRoles = dynamicRoles;
    emit dynamicRolesChanged();
}

int QQuickListModel::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : count(); }

QVariant QQuickListModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= count())
        return {};
    return m_rows.at(index.row()).value(role);
}

bool QQuickListModel::setData(const QModelIndex &index, const QVariant &value, int role) {
    if (!index.isValid() || index.row() < 0 || index.row() >= count())
        return false;
    const int k = role - Qt::UserRole;
    if (k < 0 || k >= m_roles.size())
        return false;
    m_rows[index.row()].insert(role, value);
    emit dataChanged(index, index, {role});
    return true;
}

QHash<int, QByteArray> QQuickListModel::roleNames() const {
    QHash<int, QByteArray> roles;
    for (qsizetype i = 0; i < m_roles.size(); ++i)
        roles.insert(Qt::UserRole + static_cast<int>(i), m_roles.at(i));
    return roles;
}

int QQuickListModel::roleFor(const QString &name, bool create) {
    const QByteArray key = name.toUtf8();
    const qsizetype i = m_roles.indexOf(key);
    if (i >= 0)
        return Qt::UserRole + static_cast<int>(i);
    if (!create)
        return -1;
    // A role added to a model that views already show reaches them as a reset.
    const bool reset = !m_rows.isEmpty();
    if (reset)
        beginResetModel();
    m_roles.append(key);
    if (reset)
        endResetModel();
    return Qt::UserRole + static_cast<int>(m_roles.size() - 1);
}

QQuickListModel::Row QQuickListModel::rowFrom(const QVariantMap &values) {
    Row row;
    for (auto it = values.cbegin(); it != values.cend(); ++it)
        row.insert(roleFor(it.key(), true), it.value());
    return row;
}

QList<QVariantMap> QQuickListModel::mapsFrom(const QVariant &value) const {
    QList<QVariantMap> maps;
    if (value.metaType().id() == QMetaType::QVariantMap) {
        maps.append(value.toMap());
    } else if (value.metaType().id() == QMetaType::QVariantList) {
        const QVariantList list = value.toList();
        for (const QVariant &v : list) {
            if (v.metaType().id() == QMetaType::QVariantMap)
                maps.append(v.toMap());
        }
    }
    return maps;
}

void QQuickListModel::insertEntries(int index, const QList<QVariantMap> &maps, const char *function) {
    if (maps.isEmpty()) {
        qWarning("ListModel.%s: the value must be an object or an array of objects", function);
        return;
    }
    if (index < 0 || index > count()) {
        qWarning("ListModel.%s: index %d out of range", function, index);
        return;
    }
    // Make the roles first, so a reset that new roles need does not fall inside the insertion.
    QList<Row> rows;
    rows.reserve(maps.size());
    for (const QVariantMap &map : maps)
        rows.append(rowFrom(map));
    beginInsertRows(QModelIndex(), index, index + static_cast<int>(rows.size()) - 1);
    for (qsizetype i = 0; i < rows.size(); ++i)
        m_rows.insert(index + i, rows.at(i));
    endInsertRows();
    emit countChanged();
}

void QQuickListModel::append(const QVariant &value) { insertEntries(count(), mapsFrom(value), "append"); }

void QQuickListModel::insert(int index, const QVariant &value) { insertEntries(index, mapsFrom(value), "insert"); }

void QQuickListModel::remove(int index, int count) {
    if (count <= 0 || index < 0 || index + count > this->count()) {
        qWarning("ListModel.remove: indices [%d, %d] out of range", index, index + count - 1);
        return;
    }
    beginRemoveRows(QModelIndex(), index, index + count - 1);
    m_rows.remove(index, count);
    endRemoveRows();
    emit countChanged();
}

void QQuickListModel::clear() {
    if (m_rows.isEmpty())
        return;
    beginResetModel();
    m_rows.clear();
    endResetModel();
    emit countChanged();
}

QVariantMap QQuickListModel::get(int index) const {
    QVariantMap map;
    if (index < 0 || index >= count())
        return map;
    const Row &row = m_rows.at(index);
    for (auto it = row.cbegin(); it != row.cend(); ++it) {
        const int k = it.key() - Qt::UserRole;
        if (k >= 0 && k < m_roles.size())
            map.insert(QString::fromUtf8(m_roles.at(k)), it.value());
    }
    return map;
}

void QQuickListModel::set(int index, const QVariantMap &values) {
    if (index == count()) {
        append(values);
        return;
    }
    if (index < 0 || index > count()) {
        qWarning("ListModel.set: index %d out of range", index);
        return;
    }
    QList<int> roles;
    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        const int role = roleFor(it.key(), true);
        m_rows[index].insert(role, it.value());
        roles.append(role);
    }
    const QModelIndex mi = this->index(index, 0);
    emit dataChanged(mi, mi, roles);
}

void QQuickListModel::setProperty(int index, const QString &property, const QVariant &value) {
    if (index < 0 || index >= count()) {
        qWarning("ListModel.setProperty: index %d out of range", index);
        return;
    }
    const int role = roleFor(property, true);
    m_rows[index].insert(role, value);
    const QModelIndex mi = this->index(index, 0);
    emit dataChanged(mi, mi, {role});
}

void QQuickListModel::move(int from, int to, int count) {
    if (count <= 0 || from < 0 || to < 0 || from + count > this->count() || to + count > this->count()) {
        qWarning("ListModel.move: out of range");
        return;
    }
    if (from == to)
        return;
    // beginMoveRows() takes the row before which the rows go, in the model as it is before the move.
    const int destination = to > from ? to + count : to;
    beginMoveRows(QModelIndex(), from, from + count - 1, QModelIndex(), destination);
    QList<Row> moved = m_rows.mid(from, count);
    m_rows.remove(from, count);
    for (qsizetype i = 0; i < moved.size(); ++i)
        m_rows.insert(to + i, moved.at(i));
    endMoveRows();
}

void QQuickListModel::componentComplete() {
    m_complete = true;
    QList<QVariantMap> maps;
    for (const QPointer<QQuickListElement> &e : std::as_const(m_elements)) {
        if (!e)
            continue;
        QVariantMap map;
        for (const auto &[name, value] : e->values()) {
            map.insert(name, value);
            roleFor(name, true); // the roles in the order the first rows write them
        }
        maps.append(map);
    }
    if (!maps.isEmpty())
        insertEntries(count(), maps, "append");
}

QQmlListProperty<QObject> QQuickListModel::elements() {
    return QQmlListProperty<QObject>(this, nullptr, elementsAppend, elementsCount, elementsAt, elementsClear);
}

void QQuickListModel::elementsAppend(QQmlListProperty<QObject> *prop, QObject *object) {
    auto *model = static_cast<QQuickListModel *>(prop->object);
    auto *element = qobject_cast<QQuickListElement *>(object);
    if (!element) {
        qWarning("ListModel: only ListElement can be a child of a ListModel");
        return;
    }
    if (!element->parent())
        element->setParent(model);
    model->m_elements.append(element);
    if (model->m_complete) {
        QVariantMap map;
        for (const auto &[name, value] : element->values())
            map.insert(name, value);
        model->insertEntries(model->count(), {map}, "append");
    }
}

qsizetype QQuickListModel::elementsCount(QQmlListProperty<QObject> *prop) {
    return static_cast<QQuickListModel *>(prop->object)->m_elements.size();
}

QObject *QQuickListModel::elementsAt(QQmlListProperty<QObject> *prop, qsizetype index) {
    return static_cast<QQuickListModel *>(prop->object)->m_elements.value(index).data();
}

void QQuickListModel::elementsClear(QQmlListProperty<QObject> *prop) {
    static_cast<QQuickListModel *>(prop->object)->m_elements.clear();
}

#include "moc_qquicklistmodel_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
