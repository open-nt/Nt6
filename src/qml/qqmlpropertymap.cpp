// MIT License - see LICENSE
#include <QtQml/qqmlpropertymap.h>

#include "qqmlengine_p.h"

#include <QtCore/qdebug.h>
#include <QtCore/qmetaobject.h>

using QtQmlPrivate::EngineData;

/*!
    \class QQmlPropertyMap
    \inmodule NtQml
    \since 4.7
    \brief The QQmlPropertyMap class is a set of keys and values that QML reads and writes as properties.

    A QQmlPropertyMap gives QML properties that are not declared in C++: each key that is inserted is a property
    of the map, and bindings that read it are evaluated again when insert() changes its value.

    \code
    QQmlPropertyMap settings;
    settings.insert(QStringLiteral("title"), QStringLiteral("Report"));
    settings.insert(QStringLiteral("pages"), 12);
    engine.rootContext()->setContextProperty(QStringLiteral("settings"), &settings);
    \endcode

    \badcode
    Text { text: settings.title + " (" + settings.pages + " pages)" }
    \endcode

    A write from QML to a key passes through updateValue(), which a subclass can reimplement to check or change the
    value, and is then announced with valueChanged(). Keys that are the names of the map's own properties, signals
    or slots cannot be inserted. freeze() stops the map from taking new keys.

    \differences
    The keys are not properties of the map's meta-object: QML reaches them, but QMetaObject, QObject::property()
    and QQmlProperty do not. A write from QML to a key that the map does not have does not make one. Changes made
    through the reference that operator[]() returns are not seen by bindings.
    \enddifferences

    \sa QQmlContext::setContextProperty()
*/

/*!
    Constructs an empty map with the parent \a parent.
*/
QQmlPropertyMap::QQmlPropertyMap(QObject *parent) : QObject(parent) {}

/*!
    Destroys the map.
*/
QQmlPropertyMap::~QQmlPropertyMap() = default;

/*!
    Returns the value of \a key, or an invalid QVariant if the map has no such key or its value was cleared.
*/
QVariant QQmlPropertyMap::value(const QString &key) const { return m_values.value(key); }

bool QQmlPropertyMap::acceptsKey(const QString &key) const {
    if (key.isEmpty())
        return false;
    const QMetaObject *mo = metaObject();
    const QByteArray name = key.toUtf8();
    if (mo->indexOfProperty(name.constData()) >= 0)
        return false;
    for (int i = 0; i < mo->methodCount(); ++i)
        if (mo->method(i).name() == name)
            return false;
    return true;
}

/*!
    Sets the value of \a key to \a value, adding the key if the map does not have it. Bindings that read the key
    are evaluated again.

    A key that is the name of a property, signal or slot of the map is refused with a warning, and so is a new
    key once the map is frozen.
*/
void QQmlPropertyMap::insert(const QString &key, const QVariant &value) {
    if (!m_values.contains(key)) {
        if (m_frozen) {
            qWarning().noquote() << "QQmlPropertyMap: cannot add" << key << "to a frozen map";
            return;
        }
        if (!acceptsKey(key)) {
            qWarning().noquote() << "QQmlPropertyMap: cannot use" << key
                                 << "as a key: it is empty or names a member of the map";
            return;
        }
        m_keys.append(key);
    }
    m_values.insert(key, value);
    EngineData::propertyMapChanged(this, key);
}

/*!
    Inserts every key of \a values with its value, as insert() does one by one.
*/
void QQmlPropertyMap::insert(const QVariantHash &values) {
    for (auto it = values.cbegin(); it != values.cend(); ++it)
        insert(it.key(), it.value());
}

/*!
    Clears the value of \a key. The key stays in the map, with an invalid value that QML reads as \c undefined.
*/
void QQmlPropertyMap::clear(const QString &key) {
    auto it = m_values.find(key);
    if (it == m_values.end())
        return;
    *it = QVariant();
    EngineData::propertyMapChanged(this, key);
}

/*!
    Stops the map from taking new keys. The values of the keys it has can still change.
*/
void QQmlPropertyMap::freeze() { m_frozen = true; }

/*!
    Returns the keys of the map, in the order in which they were inserted.
*/
QStringList QQmlPropertyMap::keys() const { return m_keys; }

/*!
    Returns the number of keys in the map.

    \sa size()
*/
qsizetype QQmlPropertyMap::count() const { return m_keys.size(); }

/*!
    Returns the number of keys in the map.

    \sa count()
*/
qsizetype QQmlPropertyMap::size() const { return m_keys.size(); }

/*!
    Returns \c true if the map has no keys.
*/
bool QQmlPropertyMap::isEmpty() const { return m_keys.isEmpty(); }

/*!
    Returns \c true if the map has the key \a key.
*/
bool QQmlPropertyMap::contains(const QString &key) const { return m_values.contains(key); }

/*!
    Returns a reference to the value of \a key, inserting the key with an invalid value if the map does not have
    it and can take it. Changes made through the reference do not notify bindings; use insert() for that.
*/
QVariant &QQmlPropertyMap::operator[](const QString &key) {
    if (!m_values.contains(key) && !m_frozen && acceptsKey(key)) {
        m_keys.append(key);
        EngineData::propertyMapChanged(this, key);
    }
    return m_values[key];
}

/*!
    Returns the value of \a key, as value() does.
*/
QVariant QQmlPropertyMap::operator[](const QString &key) const { return value(key); }

/*!
    Returns the value to store when QML writes \a input to \a key. The default returns \a input unchanged.
    Reimplement it to check, convert or refuse values; returning the current value leaves the key unchanged.
*/
QVariant QQmlPropertyMap::updateValue(const QString &key, const QVariant &input) {
    (void)key;
    return input;
}

void QQmlPropertyMap::writeFromQml(const QString &key, const QVariant &input) {
    const QVariant v = updateValue(key, input);
    if (!m_values.contains(key))
        return;
    const QVariant old = m_values.value(key);
    m_values.insert(key, v);
    EngineData::propertyMapChanged(this, key);
    if (old != v || old.metaType() != v.metaType())
        emit valueChanged(key, v);
}

#include "moc_qqmlpropertymap.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
