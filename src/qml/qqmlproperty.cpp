// MIT License - see LICENSE
//
// QQmlProperty, a property of an object as QML names it, and QQmlPropertyValueSource.
#include <QtQml/qqmlproperty.h>
#include <QtQml/qqmlpropertyvaluesource.h>

#include <QtQml/qqmlcontext.h>
#include <QtQml/qqmlengine.h>

#include "qqmlengine_p.h"

namespace {

bool isHandlerName(const QString &name) {
    return name.size() > 2 && name.startsWith(QLatin1String("on")) && name.at(2).isUpper();
}

} // namespace

/*!
    \class QQmlProperty
    \inmodule NtQml
    \since 5.0
    \brief The QQmlProperty class reads and writes a property of an object by the name QML gives it.

    A QQmlProperty names one property of one object. A grouped name reaches into the object that a property
    holds, as QML does: \c{QQmlProperty(item, "anchors.leftMargin")} is the \c leftMargin of the \c anchors of
    \c item. A name of the form \c onSomething names the signal \c something instead.

    \code
    QQmlProperty width(item, "width");
    width.write(120);
    qDebug() << width.read();
    \endcode

    Types that QML puts on a property with the \c on syntax, such as \c{NumberAnimation on x}, are given the
    property as a QQmlProperty; see QQmlPropertyValueSource.

    \differences
    Properties declared in QML documents are read and written through their dynamic properties. There is
    no \c propertyTypeCategory() of \c List for list properties declared in QML, the keys of a QQmlPropertyMap are
    not its properties here, and there is no \c{read()} of attached properties by name.
    \enddifferences

    \sa QQmlPropertyValueSource
*/

/*!
    \enum QQmlProperty::PropertyTypeCategory

    The kind of value a property holds.

    \value InvalidCategory The property is invalid, or a signal.
    \value List A list of objects.
    \value Object An object.
    \value Normal Any other value.
*/

/*!
    \enum QQmlProperty::Type

    What a QQmlProperty names.

    \value Invalid Nothing: the object or the name is not valid.
    \value Property A property.
    \value SignalProperty A signal, named as its handler (\c onClicked).
*/

/*!
    Constructs an invalid property.
*/
QQmlProperty::QQmlProperty() = default;

/*!
    Constructs the default property of \a object: the property its class names with
    \c{Q_CLASSINFO("DefaultProperty", ...)}, or an invalid property if it has none.
*/
QQmlProperty::QQmlProperty(QObject *object) {
    if (!object)
        return;
    const QMetaObject *mo = object->metaObject();
    const int i = mo->indexOfClassInfo("DefaultProperty");
    if (i >= 0)
        resolve(object, QString::fromLatin1(mo->classInfo(i).value()));
}

/*!
    Constructs the property \a name of \a object.
*/
QQmlProperty::QQmlProperty(QObject *object, const QString &name) { resolve(object, name); }

/*!
    Constructs the property \a name of \a object; \a context is accepted for compatibility.
*/
QQmlProperty::QQmlProperty(QObject *object, const QString &name, QQmlContext *context) {
    (void)context;
    resolve(object, name);
}

/*!
    Constructs the property \a name of \a object; \a engine is accepted for compatibility.
*/
QQmlProperty::QQmlProperty(QObject *object, const QString &name, QQmlEngine *engine) {
    (void)engine;
    resolve(object, name);
}

void QQmlProperty::resolve(QObject *object, const QString &name) {
    QObject *o = object;
    QString rest = name;
    // A grouped name: the leading names hold objects.
    qsizetype dot = rest.indexOf(u'.');
    while (o && dot > 0) {
        const QVariant v = o->property(rest.left(dot).toUtf8().constData());
        o = v.metaType().flags() & QMetaType::PointerToQObject ? *static_cast<QObject *const *>(v.constData())
                                                               : nullptr;
        rest = rest.mid(dot + 1);
        dot = rest.indexOf(u'.');
    }
    if (!o || rest.isEmpty())
        return;
    const QMetaObject *mo = o->metaObject();
    if (isHandlerName(rest)) {
        const QByteArray signal = (rest.at(2).toLower() + rest.mid(3)).toUtf8();
        for (int i = mo->methodCount() - 1; i >= 0; --i) {
            const QMetaMethod m = mo->method(i);
            if (m.methodType() == QMetaMethod::Signal && m.name() == signal) {
                m_object = o;
                m_name = rest;
                m_index = i;
                m_signal = true;
                return;
            }
        }
        return;
    }
    m_index = mo->indexOfProperty(rest.toUtf8().constData());
    if (m_index < 0 && !o->dynamicPropertyNames().contains(rest.toUtf8()))
        return;
    m_object = o;
    m_name = rest;
}

/*!
    Returns \c true if this property and \a other name the same property of the same object.
*/
bool QQmlProperty::operator==(const QQmlProperty &other) const {
    return m_object == other.m_object && m_name == other.m_name && m_signal == other.m_signal;
}

/*!
    \fn bool QQmlProperty::operator!=(const QQmlProperty &other) const

    Returns \c true if this property and \a other name different properties.
*/

/*!
    Returns what the property names.
*/
QQmlProperty::Type QQmlProperty::type() const {
    if (!m_object)
        return Invalid;
    return m_signal ? SignalProperty : Property;
}

/*!
    \fn bool QQmlProperty::isValid() const

    Returns \c true if the property names a property or a signal of an object that still exists.
*/

/*!
    \fn bool QQmlProperty::isProperty() const

    Returns \c true if the property names a property.
*/

/*!
    \fn bool QQmlProperty::isSignalProperty() const

    Returns \c true if the property names a signal.
*/

/*!
    Returns the meta-type of the value of the property.
*/
QMetaType QQmlProperty::propertyMetaType() const {
    if (!m_object || m_signal)
        return QMetaType();
    if (m_index >= 0)
        return m_object->metaObject()->property(m_index).metaType();
    return m_object->property(m_name.toUtf8().constData()).metaType();
}

/*!
    Returns the id of the meta-type of the value of the property, or \c QMetaType::UnknownType.
*/
int QQmlProperty::propertyType() const { return propertyMetaType().id(); }

/*!
    Returns the kind of value the property holds.
*/
QQmlProperty::PropertyTypeCategory QQmlProperty::propertyTypeCategory() const {
    if (!m_object || m_signal)
        return InvalidCategory;
    const QMetaType t = propertyMetaType();
    if (t.flags() & QMetaType::PointerToQObject)
        return Object;
    if (m_index >= 0 && QByteArray(m_object->metaObject()->property(m_index).typeName()).startsWith("QQmlListProperty"))
        return List;
    return Normal;
}

/*!
    Returns the name of the type of the value of the property, or \c nullptr.
*/
const char *QQmlProperty::propertyTypeName() const {
    if (!m_object || m_signal)
        return nullptr;
    if (m_index >= 0)
        return m_object->metaObject()->property(m_index).typeName();
    return propertyMetaType().name();
}

/*!
    Returns the name of the property, the last part of a grouped name.
*/
QString QQmlProperty::name() const { return m_object ? m_name : QString(); }

/*!
    \fn QObject *QQmlProperty::object() const

    Returns the object whose property this is: for a grouped name, the object of its last group.
*/

/*!
    \fn int QQmlProperty::index() const

    Returns the index of the property, or of the signal, in the meta-object of object(), or -1.
*/

/*!
    Returns the meta-property, or an invalid one for a signal or a property declared in QML.
*/
QMetaProperty QQmlProperty::property() const {
    if (!m_object || m_signal || m_index < 0)
        return QMetaProperty();
    return m_object->metaObject()->property(m_index);
}

/*!
    Returns the signal of a signal property, or an invalid method.
*/
QMetaMethod QQmlProperty::method() const {
    if (!m_object || !m_signal)
        return QMetaMethod();
    return m_object->metaObject()->method(m_index);
}

/*!
    Returns the value of the property, or an invalid QVariant.
*/
QVariant QQmlProperty::read() const {
    if (!m_object || m_signal)
        return QVariant();
    if (m_index >= 0)
        return m_object->metaObject()->property(m_index).read(m_object.data());
    return m_object->property(m_name.toUtf8().constData());
}

/*!
    Returns the value of the property \a name of \a object.
*/
QVariant QQmlProperty::read(const QObject *object, const QString &name) {
    return QQmlProperty(const_cast<QObject *>(object), name).read();
}

/*!
    Writes \a value to the property. Returns \c true on success.

    The write does not remove a binding of the property, and is not intercepted by a \c Behavior.
*/
bool QQmlProperty::write(const QVariant &value) const {
    if (!m_object || m_signal)
        return false;
    if (m_index >= 0) {
        const QMetaProperty p = m_object->metaObject()->property(m_index);
        if (!p.isWritable())
            return false;
        QVariant v = value;
        if (v.isValid() && v.metaType() != p.metaType() && !(p.metaType().id() == QMetaType::QVariant))
            v.convert(p.metaType());
        return p.write(m_object.data(), v);
    }
    m_object->setProperty(m_name.toUtf8().constData(), value);
    return true;
}

/*!
    Writes \a value to the property \a name of \a object. Returns \c true on success.
*/
bool QQmlProperty::write(QObject *object, const QString &name, const QVariant &value) {
    return QQmlProperty(object, name).write(value);
}

/*!
    Resets the property with its reset function. Returns \c true if it has one.
*/
bool QQmlProperty::reset() const {
    const QMetaProperty p = property();
    return p.isValid() && p.isResettable() && p.reset(m_object.data());
}

/*!
    Returns \c true if the property has a notify signal.
*/
bool QQmlProperty::hasNotifySignal() const {
    const QMetaProperty p = property();
    return p.isValid() && p.hasNotifySignal();
}

/*!
    Returns \c true if the property should have a notify signal for bindings to follow it: it is writable and
    not constant.
*/
bool QQmlProperty::needsNotifySignal() const {
    const QMetaProperty p = property();
    return p.isValid() && !p.isConstant();
}

/*!
    Connects the notify signal of the property to the slot \a slot of \a dest, written with \c SLOT(). Returns
    \c true on success.
*/
bool QQmlProperty::connectNotifySignal(QObject *dest, const char *slot) const {
    if (!dest || !slot || !hasNotifySignal())
        return false;
    const QByteArray signature = QMetaObject::normalizedSignature(slot + 1);
    const int index = dest->metaObject()->indexOfMethod(signature.constData());
    return connectNotifySignal(dest, index);
}

/*!
    Connects the notify signal of the property to the method of \a dest with the index \a method. Returns
    \c true on success.
*/
bool QQmlProperty::connectNotifySignal(QObject *dest, int method) const {
    if (!dest || method < 0 || !hasNotifySignal())
        return false;
    return static_cast<bool>(
        QObject::connect(m_object.data(), property().notifySignal(), dest, dest->metaObject()->method(method)));
}

/*!
    Returns \c true if the property can be written.
*/
bool QQmlProperty::isWritable() const {
    if (!m_object || m_signal)
        return false;
    return m_index < 0 || m_object->metaObject()->property(m_index).isWritable();
}

/*!
    Returns \c true if the property is designable, as Q_PROPERTY declares it.
*/
bool QQmlProperty::isDesignable() const {
    const QMetaProperty p = property();
    return p.isValid() && p.isDesignable();
}

/*!
    Returns \c true if the property has a reset function.
*/
bool QQmlProperty::isResettable() const {
    const QMetaProperty p = property();
    return p.isValid() && p.isResettable();
}

// ================================================================================================================

/*!
    \class QQmlPropertyValueSource
    \inmodule NtQml
    \since 5.0
    \brief The QQmlPropertyValueSource class is the interface of types that give a property its values.

    QML puts a value source on a property with the \c on syntax: \c{NumberAnimation on x { ... }} makes the
    animation and calls its setTarget() with the property \c x of the object. A C++ type becomes a value
    source by inheriting the class as well as QObject:

    \code
    class Wobble : public QObject, public QQmlPropertyValueSource {
        Q_OBJECT
    public:
        void setTarget(const QQmlProperty &property) override { m_target = property; start(); }
        ...
    };
    \endcode

    \differences
    None; \c Q_INTERFACES is not needed in Nt, which finds the interface with \c dynamic_cast.
    \enddifferences

    \sa QQmlProperty
*/

/*!
    Constructs the interface.
*/
QQmlPropertyValueSource::QQmlPropertyValueSource() = default;

/*!
    Destroys the interface.
*/
QQmlPropertyValueSource::~QQmlPropertyValueSource() = default;

/*!
    \fn void QQmlPropertyValueSource::setTarget(const QQmlProperty &property)

    Called with the \a property that the value source is put on.
*/
