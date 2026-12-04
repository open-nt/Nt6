// MIT License - see LICENSE
#include <QtProtobufWellKnownTypes/qprotobufanysupport.h>

#include <QtCore/qjsonobject.h>
#include <QtCore/qjsonvalue.h>
#include <QtProtobuf/qprotobufcodec_p.h>
#include <QtProtobuf/qprotobufserializer.h>

/*!
    \module NtProtobufWellKnownTypes
    \title Nt Protobuf Well-Known Types C++ Classes
    \brief The well-known types of Protocol Buffers, such as Timestamp, Duration and Any.

    The library \c Nt::ProtobufWellKnownTypes (\c Qt6::ProtobufWellKnownTypes) holds the classes of
    the files in \c google/protobuf: \c google::protobuf::Timestamp, \c Duration,
    \c FieldMask, \c Struct, \c Value, \c ListValue, \c Empty, the wrappers such as
    \c Int32Value, and \c Type, \c Api and their parts, with QtProtobuf::Any for
    \c google.protobuf.Any. A \c .proto file that imports one of them needs no copy of it: the
    generator knows them, and the code it writes includes
    \c{<QtProtobufWellKnownTypes/timestamp.qpb.h>} and the like.

    See \l{Using Nt Protobuf} for a walk through.
*/

namespace QtProtobuf {

class AnyPrivate : public QSharedData {
public:
    QString typeUrl;
    QByteArray value;
};

} // namespace QtProtobuf

namespace {

QProtobufMessage *createAny() { return new QtProtobuf::Any; }

// The name of the message type in a type URL: what follows its last '/'.
QString typeNameOf(const QString &typeUrl) {
    const qsizetype slash = typeUrl.lastIndexOf(QLatin1Char('/'));
    return slash < 0 ? typeUrl : typeUrl.mid(slash + 1);
}

} // namespace

/*!
    \class QtProtobuf::Any
    \inmodule NtProtobufWellKnownTypes
    \brief The QtProtobuf::Any class holds a message of any type, with the URL that names its type.
    \since 6.0

    A field of type \c google.protobuf.Any is a QtProtobuf::Any in the generated code. Pack a
    message into it with fromMessage(), and take it out with unpack():

    \code
    QProtobufSerializer serializer;
    tutorial::Person person;
    person.setName(QStringLiteral("Ada"));

    QtProtobuf::Any any = QtProtobuf::Any::fromMessage(&serializer, person);
    // any.typeUrl() is "type.googleapis.com/tutorial.Person"

    if (std::optional<tutorial::Person> read = any.unpack<tutorial::Person>(&serializer))
        qDebug() << read->name();
    \endcode

    In JSON, QProtobufJsonSerializer writes the JSON of the message inside with an \c{"@type"}
    member, as the proto3 mapping has it; the class of that message must be linked in, so that
    QProtobufMessage::constructByName() finds it.

    \differences
    The properties are reached with QProtobufMessage::property(), not through a QMetaObject. A
    message whose class is not linked in is written to JSON with its bytes in base64 under
    \c{"value"}, rather than failing.
    \enddifferences

    \sa QProtobufJsonSerializer
*/

namespace QtProtobuf {

const QtProtobufPrivate::QProtobufPropertyOrdering Any::staticPropertyOrdering = {"google.protobuf.Any", &createAny};

} // namespace QtProtobuf

namespace {
const QtProtobufPrivate::MessageRegistration registrationOfAny(&QtProtobuf::Any::staticPropertyOrdering);
} // namespace

/*!
    Constructs an empty Any, with no type URL and no value.
*/
QtProtobuf::Any::Any() : d(new AnyPrivate) {}

/*!
    Destroys the Any.
*/
QtProtobuf::Any::~Any() = default;

/*!
    Constructs a copy of \a other.
*/
QtProtobuf::Any::Any(const Any &other) = default;

/*!
    Assigns \a other to this Any and returns a reference to it.
*/
QtProtobuf::Any &QtProtobuf::Any::operator=(const Any &other) = default;

/*!
    Constructs an Any that takes the contents of \a other.
*/
QtProtobuf::Any::Any(Any &&other) noexcept = default;

/*!
    Moves \a other into this Any and returns a reference to it.
*/
QtProtobuf::Any &QtProtobuf::Any::operator=(Any &&other) noexcept = default;

/*!
    Returns the URL that names the type of the message, such as
    \c{type.googleapis.com/tutorial.Person}.

    \sa setTypeUrl()
*/
QString QtProtobuf::Any::typeUrl() const { return d->typeUrl; }

/*!
    Sets the URL that names the type of the message to \a typeUrl.

    \sa typeUrl()
*/
void QtProtobuf::Any::setTypeUrl(const QString &typeUrl) { d->typeUrl = typeUrl; }

/*!
    Returns the message, serialized.

    \sa setValue()
*/
QByteArray QtProtobuf::Any::value() const { return d->value; }

/*!
    Sets the serialized message to \a value.

    \sa value()
*/
void QtProtobuf::Any::setValue(const QByteArray &value) { d->value = value; }

/*!
    \fn template <typename T> std::optional<T> QtProtobuf::Any::unpack(QAbstractProtobufSerializer *serializer) const

    Returns the message, read with \a serializer, if it is of the type \c T; otherwise returns
    \c std::nullopt. The type is told by the name at the end of typeUrl().
*/

/*!
    \fn template <typename T> static QtProtobuf::Any QtProtobuf::Any::fromMessage(QAbstractProtobufSerializer *serializer, const T &message, QAnyStringView typeUrlPrefix)

    Returns an Any that holds \a message, written with \a serializer, under the type URL made of
    \a typeUrlPrefix, a \c /, and the full name of the message type. The binary
    QProtobufSerializer is what other implementations read; a null \a serializer means it.
*/

bool QtProtobuf::Any::unpackTo(QAbstractProtobufSerializer *serializer, QProtobufMessage *message) const {
    const QtProtobufPrivate::QProtobufPropertyOrdering *ordering = message->propertyOrdering();
    if (!ordering || typeNameOf(d->typeUrl) != QString::fromUtf8(ordering->messageFullName))
        return false;
    if (serializer)
        return message->deserialize(serializer, d->value);
    QProtobufSerializer binary;
    return message->deserialize(&binary, d->value);
}

QtProtobuf::Any QtProtobuf::Any::fromMessageImpl(QAbstractProtobufSerializer *serializer,
                                                 const QProtobufMessage &message, QAnyStringView typeUrlPrefix) {
    Any any;
    const QtProtobufPrivate::QProtobufPropertyOrdering *ordering = message.propertyOrdering();
    QString prefix = typeUrlPrefix.toString();
    if (!prefix.isEmpty() && !prefix.endsWith(QLatin1Char('/')))
        prefix += QLatin1Char('/');
    any.setTypeUrl(prefix + (ordering ? QString::fromUtf8(ordering->messageFullName) : QString()));
    if (serializer) {
        any.setValue(message.serialize(serializer));
    } else {
        QProtobufSerializer binary;
        any.setValue(message.serialize(&binary));
    }
    return any;
}

/*!
    \enum QtProtobuf::Any::QtProtobufFieldEnum

    The numbers of the fields of \c google.protobuf.Any.

    \value TypeUrlProtoFieldNumber The number of \c type_url, 1.
    \value ValueProtoFieldNumber The number of \c value, 2.
*/

/*!
    \variable QtProtobuf::Any::staticPropertyOrdering

    What the class tells about itself: the name \c google.protobuf.Any and how to make one.

    \sa propertyOrdering()
*/

/*!
    \typedef QtProtobuf::AnyRepeated

    A list of QtProtobuf::Any, the type of a repeated field of \c google.protobuf.Any.
*/

/*!
    \reimp
*/
const QtProtobufPrivate::QProtobufPropertyOrdering *QtProtobuf::Any::propertyOrdering() const {
    return &staticPropertyOrdering;
}

/*!
    Does nothing: the class is registered when the library is loaded. It is there for code written
    for Qt.
*/
void QtProtobuf::Any::registerTypes() {}

bool QtProtobuf::Any::equals(const Any &other) const noexcept {
    return d == other.d || (d->typeUrl == other.d->typeUrl && d->value == other.d->value);
}

/*!
    \internal
*/
void QtProtobuf::Any::ntClear() {
    QProtobufMessage::ntClear();
    d = QSharedDataPointer<AnyPrivate>(new AnyPrivate);
}

/*!
    \internal
*/
void QtProtobuf::Any::ntEncode(QtProtobufPrivate::Writer &writer) const {
    writer.string(TypeUrlProtoFieldNumber, d->typeUrl);
    writer.bytes(ValueProtoFieldNumber, d->value);
}

/*!
    \internal
*/
bool QtProtobuf::Any::ntDecode(QtProtobufPrivate::Reader &reader) {
    int field = 0;
    QtProtobuf::WireTypes wire = QtProtobuf::WireTypes::Unknown;
    while (reader.next(&field, &wire)) {
        if (field == TypeUrlProtoFieldNumber) {
            const QString url = reader.string();
            if (!reader.failed())
                d->typeUrl = url;
        } else if (field == ValueProtoFieldNumber) {
            const QByteArray value = reader.bytes();
            if (!reader.failed())
                d->value = value;
        } else {
            reader.unknown(this);
        }
        if (reader.failed())
            return false;
    }
    return !reader.failed();
}

/*!
    \internal
*/
void QtProtobuf::Any::ntToJson(QJsonObject &object) const {
    QJsonValue value;
    ntToJsonValue(&value);
    object = value.toObject();
}

/*!
    \internal
*/
bool QtProtobuf::Any::ntFromJson(const QJsonObject &object, QString *error) {
    bool handled = true;
    return ntFromJsonValue(object, error, &handled);
}

/*!
    \internal
*/
QVariant QtProtobuf::Any::ntProperty(QAnyStringView name) const {
    const QString n = name.toString();
    if (n == QLatin1String("typeUrl"))
        return QVariant(d->typeUrl);
    if (n == QLatin1String("value"))
        return QVariant(d->value);
    return QVariant();
}

/*!
    \internal
*/
bool QtProtobuf::Any::ntSetProperty(QAnyStringView name, const QVariant &value) {
    const QString n = name.toString();
    if (!value.isValid())
        return false;
    if (n == QLatin1String("typeUrl")) {
        setTypeUrl(value.toString());
        return true;
    }
    if (n == QLatin1String("value")) {
        setValue(value.toByteArray());
        return true;
    }
    return false;
}

/*!
    \internal
*/
bool QtProtobuf::Any::ntToJsonValue(QJsonValue *value) const {
    QJsonObject object;
    if (d->typeUrl.isEmpty() && d->value.isEmpty()) {
        *value = object;
        return true;
    }
    QProtobufMessagePointer message = QProtobufMessage::constructByName(typeNameOf(d->typeUrl));
    QProtobufSerializer binary;
    if (!message || !message->deserialize(&binary, d->value)) {
        object.insert(QLatin1String("@type"), d->typeUrl);
        object.insert(QLatin1String("value"), QtProtobufPrivate::Json::fromBytes(d->value));
        *value = object;
        return true;
    }
    QJsonValue inner;
    if (QtProtobufPrivate::MessageAccess::toJsonValue(*message, &inner)) {
        object.insert(QLatin1String("value"), inner); // a well-known type with a JSON form of its own
    } else {
        QtProtobufPrivate::MessageAccess::toJson(*message, object);
    }
    object.insert(QLatin1String("@type"), d->typeUrl);
    *value = object;
    return true;
}

/*!
    \internal
*/
bool QtProtobuf::Any::ntFromJsonValue(const QJsonValue &value, QString *error, bool *handled) {
    *handled = true;
    if (!value.isObject()) {
        *error = QStringLiteral("a google.protobuf.Any must be a JSON object");
        return false;
    }
    QJsonObject object = value.toObject();
    if (object.isEmpty()) {
        d = QSharedDataPointer<AnyPrivate>(new AnyPrivate);
        return true;
    }
    const QJsonValue type = object.value(QLatin1String("@type"));
    if (!type.isString()) {
        *error = QStringLiteral("a google.protobuf.Any needs an \"@type\"");
        return false;
    }
    const QString typeUrl = type.toString();
    QProtobufMessagePointer message = QProtobufMessage::constructByName(typeNameOf(typeUrl));
    if (!message) {
        *error = QStringLiteral("google.protobuf.Any: no class for the type ") + typeUrl;
        return false;
    }
    object.remove(QLatin1String("@type"));
    QJsonValue probe;
    bool ok = false;
    if (QtProtobufPrivate::MessageAccess::toJsonValue(*message, &probe)) // it has a JSON form of its own
        ok = QtProtobufPrivate::Json::toMessage(object.value(QLatin1String("value")), message.get(), error);
    else
        ok = QtProtobufPrivate::MessageAccess::fromJson(message.get(), object, error);
    if (!ok)
        return false;
    QProtobufSerializer binary;
    d->typeUrl = typeUrl;
    d->value = message->serialize(&binary);
    return true;
}
