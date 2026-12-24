// MIT License - see LICENSE
#include <QtQml/qqmllist.h>

#include <QtCore/qmetaobject.h>
#include <QtCore/qobject.h>

#include "qqmlengine_p.h"

/*!
    \class QQmlListReference
    \inmodule NtQml
    \since 5.0
    \brief The QQmlListReference class reads and changes a list property of an object from C++.

    A QQmlListReference refers to one property of type QQmlListProperty of one object, by name or as the value
    that QQmlProperty::read() returns for it, and gives the list's functions with checks: an object that is not
    of the list's element type is not appended, and an index outside the list reads as \c nullptr.

    \code
    QQmlListReference children(item, "data");
    for (qsizetype i = 0; i < children.count(); ++i)
        qDebug() << children.at(i);
    children.append(new QObject);
    \endcode

    A reference becomes invalid when its object is destroyed.

    \differences
    The element type is found from the property's type name: through the meta-type system, the types registered
    for QML, or, for any other class, the first object of the list or given to append() whose class or a base of
    it has that name, so listElementType() can be \c nullptr until then. When a list has no replace or remove-last function but can be counted, read, cleared and appended
    to, replace() and removeLast() rebuild it from those, as Qt does. The engine argument of the constructor is
    ignored.
    \enddifferences

    \sa QQmlListProperty
*/

/*!
    Constructs an invalid reference.
*/
QQmlListReference::QQmlListReference() = default;

/*!
    Constructs a reference to the list property held in \a variant, such as the value that QQmlProperty::read()
    returns for a list property, or a copy of another QQmlListReference. Any other value makes an invalid
    reference.
*/
QQmlListReference::QQmlListReference(const QVariant &variant) {
    const QMetaType type = variant.metaType();
    if (type == QMetaType::fromType<QQmlListReference>()) {
        *this = *static_cast<const QQmlListReference *>(variant.constData());
        return;
    }
    if (!type.name() || !QByteArray(type.name()).startsWith("QQmlListProperty<"))
        return;
    init(*static_cast<const QQmlListProperty<QObject> *>(variant.constData()), QByteArray(type.name()));
}

/*!
    Constructs a reference to the list property \a property of \a object. The reference is invalid if the object
    has no such property, or the property is not a list.
*/
QQmlListReference::QQmlListReference(QObject *object, const char *property) {
    if (!object || !property)
        return;
    const QMetaObject *mo = object->metaObject();
    const int index = mo->indexOfProperty(property);
    if (index < 0)
        return;
    const QMetaProperty prop = mo->property(index);
    const QByteArray typeName(prop.typeName());
    if (!typeName.startsWith("QQmlListProperty<"))
        return;
    const QVariant v = prop.read(object);
    if (!v.isValid() || !v.constData())
        return;
    init(*static_cast<const QQmlListProperty<QObject> *>(v.constData()), typeName);
}

/*!
    Constructs a reference to the list property \a property of \a object; \a engine is accepted for
    compatibility and ignored.
*/
QQmlListReference::QQmlListReference(QObject *object, const char *property, QQmlEngine *engine)
    : QQmlListReference(object, property) {
    (void)engine;
}

void QQmlListReference::init(const QQmlListProperty<QObject> &list, const QByteArray &typeName) {
    if (!list.object)
        return;
    m_list = list;
    m_object = list.object;
    m_valid = true;
    // "QQmlListProperty<Shape>": the element type is the class between the angle brackets.
    const qsizetype open = typeName.indexOf('<');
    const qsizetype close = typeName.lastIndexOf('>');
    if (open < 0 || close <= open)
        return;
    m_elementName = typeName.mid(open + 1, close - open - 1).trimmed();
    const QMetaType elementType = QMetaType::fromName(m_elementName + '*');
    if (elementType.isValid())
        m_elementType = elementType.metaObject();
    for (const QtQmlPrivate::TypeInfo &type : QtQmlPrivate::TypeRegistry::instance().types)
        if (!m_elementType && type.metaObject && m_elementName == type.metaObject->className())
            m_elementType = type.metaObject;
    // Otherwise, from an object of the list: the class of that name among its bases.
    const qsizetype n = m_elementType || !m_list.count || !m_list.at ? 0 : m_list.count(&m_list);
    for (qsizetype i = 0; i < n && !m_elementType; ++i)
        m_elementType = elementClassOf(m_list.at(&m_list, i));
}

const QMetaObject *QQmlListReference::elementClassOf(const QObject *object) const {
    for (const QMetaObject *mo = object ? object->metaObject() : nullptr; mo; mo = mo->superClass())
        if (m_elementName == mo->className())
            return mo;
    return nullptr;
}

/*!
    Returns \c true if the reference refers to a list property of an object that still exists.
*/
bool QQmlListReference::isValid() const { return m_valid && m_object; }

/*!
    Returns the object that has the list, or \c nullptr if the reference is invalid.
*/
QObject *QQmlListReference::object() const { return isValid() ? m_object.data() : nullptr; }

/*!
    Returns the meta-object of the type of the list's elements, or \c nullptr if it is not known.
*/
const QMetaObject *QQmlListReference::listElementType() const { return isValid() ? m_elementType : nullptr; }

/*!
    Returns \c true if objects can be appended to the list.
*/
bool QQmlListReference::canAppend() const { return isValid() && m_list.append; }

/*!
    Returns \c true if the objects of the list can be read by index.
*/
bool QQmlListReference::canAt() const { return isValid() && m_list.at; }

/*!
    Returns \c true if the list can be emptied.
*/
bool QQmlListReference::canClear() const { return isValid() && m_list.clear; }

/*!
    Returns \c true if the objects of the list can be counted.
*/
bool QQmlListReference::canCount() const { return isValid() && m_list.count; }

/*!
    Returns \c true if an object of the list can be replaced, by the list's own function or by rebuilding it.
*/
bool QQmlListReference::canReplace() const {
    return isValid() && (m_list.replace || (m_list.append && m_list.count && m_list.at && m_list.clear));
}

/*!
    Returns \c true if the last object of the list can be removed, by the list's own function or by rebuilding it.
*/
bool QQmlListReference::canRemoveLast() const {
    return isValid() && (m_list.removeLast || (m_list.append && m_list.count && m_list.at && m_list.clear));
}

/*!
    Returns \c true if the list can be appended to, counted, read and emptied, so that it can be changed in every
    way.
*/
bool QQmlListReference::isManipulable() const { return canAppend() && canCount() && canAt() && canClear(); }

/*!
    Returns \c true if the objects of the list can be counted and read.
*/
bool QQmlListReference::isReadable() const { return canCount() && canAt(); }

bool QQmlListReference::accepts(QObject *object) const {
    if (!object || m_elementName.isEmpty())
        return true;
    if (m_elementType)
        return object->metaObject()->inherits(m_elementType);
    // An element type that is not registered is recognised by its class name, and remembered.
    m_elementType = elementClassOf(object);
    return m_elementType != nullptr;
}

/*!
    Appends \a object to the list and returns \c true, or returns \c false if the list cannot be appended to or
    \a object is not of its element type.
*/
bool QQmlListReference::append(QObject *object) const {
    if (!canAppend() || !accepts(object))
        return false;
    auto list = m_list;
    list.append(&list, object);
    return true;
}

/*!
    Returns the object at \a index, or \c nullptr if the list cannot be read or has no such index.
*/
QObject *QQmlListReference::at(qsizetype index) const {
    if (!canAt() || index < 0 || (canCount() && index >= count()))
        return nullptr;
    auto list = m_list;
    return list.at(&list, index);
}

/*!
    Empties the list and returns \c true, or returns \c false if it cannot be emptied.
*/
bool QQmlListReference::clear() const {
    if (!canClear())
        return false;
    auto list = m_list;
    list.clear(&list);
    return true;
}

/*!
    Returns the number of objects in the list, or 0 if it cannot be counted.
*/
qsizetype QQmlListReference::count() const {
    if (!canCount())
        return 0;
    auto list = m_list;
    return list.count(&list);
}

/*!
    \fn qsizetype QQmlListReference::size() const

    Returns the number of objects in the list, as count() does.
*/

/*!
    Replaces the object at \a index with \a object and returns \c true, or returns \c false if the list cannot do
    so, has no such index, or \a object is not of its element type.
*/
bool QQmlListReference::replace(qsizetype index, QObject *object) const {
    if (!canReplace() || !accepts(object) || index < 0 || index >= count())
        return false;
    auto list = m_list;
    if (list.replace) {
        list.replace(&list, index, object);
        return true;
    }
    QList<QObject *> items;
    const qsizetype n = list.count(&list);
    for (qsizetype i = 0; i < n; ++i)
        items.append(i == index ? object : list.at(&list, i));
    list.clear(&list);
    for (QObject *item : std::as_const(items))
        list.append(&list, item);
    return true;
}

/*!
    Removes the last object of the list and returns \c true, or returns \c false if the list is empty or cannot
    do so.
*/
bool QQmlListReference::removeLast() const {
    if (!canRemoveLast() || count() == 0)
        return false;
    auto list = m_list;
    if (list.removeLast) {
        list.removeLast(&list);
        return true;
    }
    QList<QObject *> items;
    const qsizetype n = list.count(&list);
    for (qsizetype i = 0; i + 1 < n; ++i)
        items.append(list.at(&list, i));
    list.clear(&list);
    for (QObject *item : std::as_const(items))
        list.append(&list, item);
    return true;
}
