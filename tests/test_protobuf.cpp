// MIT License - see LICENSE
//
// Nt Protobuf: the classes that ntprotobufgen generated from tests/protobuf, written and read with QProtobufSerializer
// (checked byte for byte against the wire format, and against protoc when it is installed) and
// QProtobufJsonSerializer.
#include <QtCore>
#include <QtProtobuf>

#include "nttest/common.qpb.h"
#include "nttest/everything.qpb.h"
#include "nttest/legacy.qpb.h"
#include "nttest/wellknown.qpb.h"

#include <QtProtobufWellKnownTypes/qprotobufanysupport.h>
#include <QtProtobufWellKnownTypes/struct.qpb.h>
#include <QtProtobufWellKnownTypes/timestamp.qpb.h>

#include <cmath>
#include <cstdio>
#include <limits>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

QByteArray hex(const char *text) { return QByteArray::fromHex(QByteArray(text)); }

template <typename T> T roundTrip(const T &message, QAbstractProtobufSerializer *serializer) {
    T copy;
    const QByteArray data = message.serialize(serializer);
    if (!copy.deserialize(serializer, data))
        std::printf("  deserialize failed: %s\n", qPrintable(serializer->lastErrorString()));
    return copy;
}

void testWireFormat() {
    QProtobufSerializer serializer;
    nttest::Scalars s;
    CHECK(s.serialize(&serializer).isEmpty()); // defaults are left out

    s.setAnInt32(150);
    CHECK(s.serialize(&serializer) == hex("189601"));
    s.setAnInt32(-1); // a negative int32 is ten bytes
    CHECK(s.serialize(&serializer) == hex("18ffffffffffffffffff01"));
    s = nttest::Scalars();
    s.setASint32(-1); // zig-zag
    CHECK(s.serialize(&serializer) == hex("3801"));
    s = nttest::Scalars();
    s.setASint64(-2);
    CHECK(s.serialize(&serializer) == hex("4003"));
    s = nttest::Scalars();
    s.setAFixed32(1);
    CHECK(s.serialize(&serializer) == hex("4d01000000"));
    s = nttest::Scalars();
    s.setASfixed64(-1);
    CHECK(s.serialize(&serializer) == hex("61ffffffffffffffff"));
    s = nttest::Scalars();
    s.setAFloat(1.0f);
    CHECK(s.serialize(&serializer) == hex("150000803f"));
    s = nttest::Scalars();
    s.setADouble(-0.0); // not the default
    CHECK(s.serialize(&serializer) == hex("090000000000000080"));
    s = nttest::Scalars();
    s.setAString(QStringLiteral("hi"));
    s.setABool(true);
    CHECK(s.serialize(&serializer) == hex("680172026869"));
    s.setAUint64(std::numeric_limits<quint64>::max());
    CHECK(s.serialize(&serializer) == hex("30ffffffffffffffffff01680172026869"));

    // Every scalar survives a round trip.
    nttest::Scalars all;
    all.setADouble(3.25);
    all.setAFloat(-1.5f);
    all.setAnInt32(std::numeric_limits<qint32>::min());
    all.setAnInt64(std::numeric_limits<qint64>::min());
    all.setAUint32(std::numeric_limits<quint32>::max());
    all.setAUint64(std::numeric_limits<quint64>::max());
    all.setASint32(std::numeric_limits<qint32>::min());
    all.setASint64(std::numeric_limits<qint64>::max());
    all.setAFixed32(0xdeadbeef);
    all.setAFixed64(0x0123456789abcdefULL);
    all.setASfixed32(-123456);
    all.setASfixed64(-1234567890123LL);
    all.setABool(true);
    all.setAString(QString::fromUtf8("h\xc3\xa9llo"));
    all.setSomeBytes(QByteArray("\x00\x01\xff", 3));
    const nttest::Scalars copy = roundTrip(all, &serializer);
    CHECK(copy == all);
    CHECK(copy.aSint32() == std::numeric_limits<qint32>::min());
    CHECK(copy.aUint64() == std::numeric_limits<quint64>::max());
    CHECK(copy.someBytes() == QByteArray("\x00\x01\xff", 3));
    CHECK(copy.aString() == QString::fromUtf8("h\xc3\xa9llo"));
}

nttest::Person makePerson() {
    nttest::Person p;
    p.setName(QStringLiteral("Ada"));
    p.setId(1815);
    nttest::Person::PhoneNumber home;
    home.setNumber(QStringLiteral("555-0100"));
    home.setType(nttest::Person::PhoneType::HOME);
    p.mutPhones().append(home);
    nttest::Person_QtProtobufNested::PhoneNumber work;
    work.setNumber(QStringLiteral("555-0199"));
    work.setType(nttest::Person::PhoneType::WORK);
    p.mutPhones().append(work);
    p.mutScores().insert(QStringLiteral("chess"), 1200);
    p.mutScores().insert(QStringLiteral("go"), -3);
    p.setFax(QStringLiteral("555-0111"));
    p.setBig(-9000000000LL);
    p.setBlob(QByteArray("blob"));
    p.setMood(nttest::Mood::SAD);
    nttest::common::Color color;
    color.setRgb(0x336699);
    color.setShade(nttest::common::Shade::DARK);
    p.setFavourite(color);
    p.setLucky({1, 2, 3});
    p.setUnlucky({4, 5});
    p.setTags({QStringLiteral("a"), QStringLiteral("b")});
    p.setMoods({nttest::Mood::HAPPY, nttest::Mood::SAD});
    p.mutBySlot().insert(7, home);
    p.mutFlags().insert(true, QStringLiteral("yes"));
    p.setWeights({0.5, 1.5});
    p.setShade(nttest::common::Shade::LIGHT);
    return p;
}

void testMessages() {
    QProtobufSerializer serializer;
    const nttest::Person p = makePerson();
    const nttest::Person copy = roundTrip(p, &serializer);
    CHECK(copy == p);
    CHECK(copy.phones().size() == 2 && copy.phones().at(1).number() == QStringLiteral("555-0199"));
    CHECK(copy.scores().value(QStringLiteral("go")) == -3);
    CHECK(copy.favourite().rgb() == 0x336699);
    CHECK(copy.bySlot().value(7).type() == nttest::Person::PhoneType::HOME);
    CHECK(copy.moods() == p.moods());
    CHECK(copy.mood() == nttest::Mood::SAD);

    // Packed and unpacked lists.
    nttest::Person lists;
    lists.setLucky({1, 2, 3});
    CHECK(lists.serialize(&serializer) == hex("6a03010203"));
    lists = nttest::Person();
    lists.setUnlucky({1, 2});
    CHECK(lists.serialize(&serializer) == hex("70017002"));
    // Either form is read for either field.
    nttest::Person read;
    CHECK(read.deserialize(&serializer, hex("680168026a020304")));
    CHECK((read.lucky() == QtProtobuf::int32List{1, 2, 3, 4}));
    CHECK(read.deserialize(&serializer, hex("72020506")));
    CHECK((read.unlucky() == QtProtobuf::int32List{5, 6}));

    // Presence: an optional field that is set is written even when it holds its default.
    nttest::Person optional;
    CHECK(!optional.hasEmail() && !optional.hasMaybe());
    optional.setMaybe(0);
    CHECK(optional.hasMaybe());
    CHECK(optional.serialize(&serializer) == hex("980100"));
    optional.clearMaybe();
    CHECK(!optional.hasMaybe() && optional.serialize(&serializer).isEmpty());
    optional.setEmail(QString());
    CHECK(optional.serialize(&serializer) == hex("1a00"));
    // A message field has presence too.
    nttest::Person withColor;
    CHECK(!withColor.hasFavourite());
    withColor.mutFavourite();
    CHECK(withColor.hasFavourite() && withColor.serialize(&serializer) == hex("6200"));

    // A oneof holds one field at a time.
    nttest::Person oneof;
    CHECK(oneof.contactField() == nttest::Person::ContactFields::UninitializedField);
    oneof.setPhone(QStringLiteral("1"));
    CHECK(oneof.hasPhone() && oneof.contactField() == nttest::Person::ContactFields::Phone);
    oneof.setFax(QStringLiteral("2"));
    CHECK(!oneof.hasPhone() && oneof.hasFax() && oneof.phone().isEmpty());
    oneof.mutPager().setNumber(QStringLiteral("3"));
    CHECK(oneof.contactField() == nttest::Person::ContactFields::Pager && oneof.fax().isEmpty());
    const nttest::Person oneofCopy = roundTrip(oneof, &serializer);
    CHECK(oneofCopy.hasPager() && oneofCopy.pager().number() == QStringLiteral("3"));
    oneof.clearContact();
    CHECK(oneof.contactField() == nttest::Person::ContactFields::UninitializedField);
    // An empty string in a oneof is still written.
    oneof.setPhone(QString());
    CHECK(oneof.serialize(&serializer) == hex("3200"));

    // A message that holds itself.
    nttest::Node root;
    root.setLabel(QStringLiteral("root"));
    nttest::Node child;
    child.setLabel(QStringLiteral("child"));
    child.mutChildren().append(nttest::Node());
    root.mutChildren().append(child);
    root.mutParent().setLabel(QStringLiteral("up"));
    const nttest::Node rootCopy = roundTrip(root, &serializer);
    CHECK(rootCopy == root && rootCopy.children().at(0).children().size() == 1);
    CHECK(rootCopy.parent().label() == QStringLiteral("up"));

    // Copies share their data until one changes.
    nttest::Person a = makePerson();
    nttest::Person b = a;
    b.setName(QStringLiteral("Grace"));
    CHECK(a.name() == QStringLiteral("Ada") && b.name() == QStringLiteral("Grace") && a != b);

    // Field numbers.
    CHECK(nttest::Person::BigProtoFieldNumber == 9);
    CHECK(nttest::Person::BySlotProtoFieldNumber == 17);
}

void testUnknownFields() {
    QProtobufSerializer serializer;
    const QByteArray data = makePerson().serialize(&serializer);
    // A message that knows none of the fields keeps them all and writes them back as they were.
    nttest::Empty empty;
    CHECK(empty.deserialize(&serializer, data));
    CHECK(empty.unknownFieldNumbers().contains(1) && empty.unknownFieldNumbers().contains(17));
    CHECK(empty.unknownFieldData(4).size() == 2); // the two phone numbers
    CHECK(empty.serialize(&serializer) == data);
    nttest::Person back;
    CHECK(back.deserialize(&serializer, empty.serialize(&serializer)) && back == makePerson());
    // Unless told not to keep them.
    QProtobufSerializer forgetful;
    forgetful.shouldPreserveUnknownFields(false);
    CHECK(empty.deserialize(&forgetful, data));
    CHECK(empty.unknownFieldNumbers().isEmpty() && empty.serialize(&forgetful).isEmpty());
}

void testErrors() {
    QProtobufSerializer serializer;
    nttest::Person p;
    CHECK(!p.deserialize(&serializer, hex("0a05616263"))); // a string longer than the data
    CHECK(serializer.lastError() == QAbstractProtobufSerializer::Error::UnexpectedEndOfStream);
    CHECK(!serializer.lastErrorString().isEmpty());
    CHECK(!p.deserialize(&serializer, hex("1096"))); // a varint cut short
    CHECK(serializer.lastError() == QAbstractProtobufSerializer::Error::UnexpectedEndOfStream);
    CHECK(!p.deserialize(&serializer, hex("0b0c"))); // a group
    CHECK(serializer.lastError() == QAbstractProtobufSerializer::Error::InvalidHeader);
    CHECK(!p.deserialize(&serializer, hex("0001"))); // field number 0
    CHECK(serializer.lastError() == QAbstractProtobufSerializer::Error::InvalidHeader);
    CHECK(!p.deserialize(&serializer, hex("0d01000000"))); // name (a string) as fixed32
    CHECK(serializer.lastError() == QAbstractProtobufSerializer::Error::InvalidHeader);
    CHECK(!p.deserialize(&serializer, hex("10ffffffffffffffffffff01"))); // an eleven-byte varint
    CHECK(serializer.lastError() == QAbstractProtobufSerializer::Error::InvalidFormat);
    // A good message clears the error.
    CHECK(p.deserialize(&serializer, hex("1001")) && p.id() == 1);
    CHECK(serializer.lastError() == QAbstractProtobufSerializer::Error::None);
    // deserialize() replaces what the message held.
    CHECK(p.deserialize(&serializer, hex("0a017a")) && p.id() == 0 && p.name() == QStringLiteral("z"));
}

void testJson() {
    QProtobufJsonSerializer json;
    nttest::Person p = makePerson();
    const QByteArray text = p.serialize(&json);
    const QJsonObject o = QJsonDocument::fromJson(text).object();
    CHECK(o.value(QStringLiteral("name")).toString() == QStringLiteral("Ada"));
    CHECK(o.value(QStringLiteral("id")).toInt() == 1815);
    CHECK(o.value(QStringLiteral("hugeNumber")).toString() ==
          QStringLiteral("-9000000000")); // json_name, int64 as text
    CHECK(o.value(QStringLiteral("mood")).toString() == QStringLiteral("SAD"));
    CHECK(o.value(QStringLiteral("blob")).toString() == QStringLiteral("YmxvYg=="));
    CHECK(o.value(QStringLiteral("phones")).toArray().size() == 2);
    CHECK(o.value(QStringLiteral("phones")).toArray().at(0).toObject().value(QStringLiteral("type")).toString() ==
          QStringLiteral("HOME"));
    CHECK(o.value(QStringLiteral("scores")).toObject().value(QStringLiteral("go")).toInt() == -3);
    CHECK(o.value(QStringLiteral("bySlot")).toObject().contains(QStringLiteral("7")));
    CHECK(o.value(QStringLiteral("flags")).toObject().value(QStringLiteral("true")).toString() ==
          QStringLiteral("yes"));
    CHECK(o.value(QStringLiteral("fax")).toString() == QStringLiteral("555-0111"));
    CHECK(!o.contains(QStringLiteral("phone")) && !o.contains(QStringLiteral("email")));
    CHECK(o.value(QStringLiteral("favourite")).toObject().value(QStringLiteral("shade")).toString() ==
          QStringLiteral("DARK"));
    const nttest::Person back = roundTrip(p, &json);
    CHECK(back == p);

    // Reading: proto names, numbers as strings, enum numbers, null and unknown names.
    nttest::Person read;
    CHECK(read.deserialize(&json, R"({"name":"Bo","id":"42","big":"7","mood":-2,"email":null,"whatever":[1,2],
                                      "by_slot":{"3":{"number":"x"}},"lucky":[1,"2"],"blob":"YmxvYg"})"));
    CHECK(read.name() == QStringLiteral("Bo") && read.id() == 42 && read.big() == 7);
    CHECK(read.mood() == nttest::Mood::SAD && !read.hasEmail());
    CHECK(read.bySlot().value(3).number() == QStringLiteral("x"));
    CHECK((read.lucky() == QtProtobuf::int32List{1, 2}));
    CHECK(read.blob() == QByteArray("blob"));

    // Floats.
    nttest::Scalars s;
    s.setADouble(std::numeric_limits<double>::quiet_NaN());
    s.setAFloat(-std::numeric_limits<float>::infinity());
    s.setAUint64(18446744073709551615ULL);
    const QJsonObject so = QJsonDocument::fromJson(s.serialize(&json)).object();
    CHECK(so.value(QStringLiteral("aDouble")).toString() == QStringLiteral("NaN"));
    CHECK(so.value(QStringLiteral("aFloat")).toString() == QStringLiteral("-Infinity"));
    CHECK(so.value(QStringLiteral("aUint64")).toString() == QStringLiteral("18446744073709551615"));
    nttest::Scalars sBack;
    CHECK(sBack.deserialize(&json, s.serialize(&json)));
    CHECK(std::isnan(sBack.aDouble()) && std::isinf(sBack.aFloat()) && sBack.aUint64() == s.aUint64());

    // Errors.
    CHECK(!read.deserialize(&json, "{not json"));
    CHECK(json.lastError() == QAbstractProtobufSerializer::Error::InvalidFormat);
    CHECK(!read.deserialize(&json, R"({"id":"twelve"})"));
    CHECK(json.lastError() == QAbstractProtobufSerializer::Error::InvalidFormat);
    CHECK(!read.deserialize(&json, R"({"id":3000000000})")); // out of the range of int32
    CHECK(!read.deserialize(&json, R"({"mood":"GRUMPY"})"));
    CHECK(!read.deserialize(&json, R"({"phones":{}})"));
    CHECK(read.deserialize(&json, "{}") && json.lastError() == QAbstractProtobufSerializer::Error::None);
}

void testProto2() {
    QProtobufSerializer serializer;
    nttest::legacy::Settings s;
    CHECK(s.title() == QStringLiteral("untitled") && s.retries() == 3 && s.ratio() == 0.5);
    CHECK(s.level() == nttest::legacy::Settings::Level::HIGH);
    CHECK(!s.hasTitle() && !s.hasVersion());
    CHECK(s.serialize(&serializer).isEmpty());
    s.setVersion(0); // set, so written although zero
    CHECK(s.serialize(&serializer) == hex("0800"));
    s.setCodes({1, 2});
    s.setPackedCodes({3, 4});
    CHECK(s.serialize(&serializer) == hex("0800300130023a020304"));
    s.setTitle(QStringLiteral("x"));
    s.clearTitle();
    CHECK(s.title() == QStringLiteral("untitled") && !s.hasTitle());
    nttest::legacy::Settings back = roundTrip(s, &serializer);
    CHECK(back == s && back.hasVersion() && back.version() == 0);
}

void testReflection() {
    nttest::Person p = makePerson();
    CHECK(p.property("name").toString() == QStringLiteral("Ada"));
    CHECK(p.property("id").toInt() == 1815);
    CHECK(p.property("big").toLongLong() == -9000000000LL);
    CHECK(p.property("mood").toInt() == -2);
    CHECK(!p.property("nothing").isValid());
    // Messages, lists and maps come as the types of their getters.
    const QVariant phones = p.property("phones");
    CHECK(phones.isValid() && phones.value<nttest::Person::PhoneNumberRepeated>() == p.phones());
    CHECK((p.property("scores").value<QHash<QString, QtProtobuf::int32>>() == p.scores()));
    nttest::Person::PhoneNumberRepeated more = p.phones();
    nttest::Person::PhoneNumber extra;
    extra.setNumber(QStringLiteral("555-0123"));
    more.append(extra);
    CHECK(p.setProperty("phones", QVariant::fromValue(more)) && p.phones() == more);
    CHECK(!p.setProperty("phones", QStringLiteral("not a list")));
    QVariant moved = QVariant::fromValue(QStringLiteral("Cy"));
    CHECK(p.setProperty("name", std::move(moved)) && p.name() == QStringLiteral("Cy"));
    CHECK(p.setProperty("name", QStringLiteral("Bea")) && p.name() == QStringLiteral("Bea"));
    CHECK(p.setProperty("id", 7) && p.id() == 7);
    CHECK(!p.setProperty("nothing", 1));
    CHECK(!p.setProperty("id", QVariant()));

    QProtobufMessagePointer made = QProtobufMessage::constructByName(QStringLiteral("nttest.Person"));
    CHECK(made && made->propertyOrdering());
    CHECK(made && made->propertyOrdering()->getMessageFullName() == QAnyStringView("nttest.Person"));
    CHECK(QProtobufMessage::constructByName(QStringLiteral("nttest.Person.PhoneNumber")) != nullptr);
    CHECK(QProtobufMessage::constructByName(QStringLiteral("nttest.Nobody")) == nullptr);
    if (made) {
        QProtobufSerializer serializer;
        CHECK(made->deserialize(&serializer, makePerson().serialize(&serializer)));
        CHECK(made->property("name").toString() == QStringLiteral("Ada"));
        CHECK(qprotobufmessage_cast<nttest::Person *>(made.get()) != nullptr);
        CHECK(qprotobufmessage_cast<const nttest::Scalars *>(static_cast<const QProtobufMessage *>(made.get())) ==
              nullptr);
    }
    CHECK(qprotobufmessage_cast<nttest::Person *>(static_cast<QProtobufMessage *>(nullptr)) == nullptr);
}

void testRepeatedIterator() {
    QProtobufRepeatedIterator none;
    CHECK(!none.isValid() && !none.hasNext() && none.next() == nullptr && none.addNext() == nullptr);

    nttest::Person p = makePerson();
    auto phones = p.property("phones").value<nttest::Person::PhoneNumberRepeated>();
    const qsizetype before = phones.size();
    QProtobufRepeatedIterator it = QProtobufRepeatedIterator::fromList(&phones);
    CHECK(it.isValid());
    qsizetype seen = 0;
    while (it.hasNext()) {
        QProtobufMessage *item = it.next();
        CHECK(item && item->property("number").toString() == phones.at(seen).number());
        ++seen;
    }
    CHECK(seen == before && it.next() == nullptr);
    QProtobufMessage *added = it.addNext();
    CHECK(added && added->setProperty("number", QStringLiteral("555-0999")));
    it.push();
    CHECK(phones.size() == before + 1 && phones.last().number() == QStringLiteral("555-0999"));
    CHECK(!it.hasNext()); // past the pushed item
    QProtobufRepeatedIterator taken = std::move(it);
    CHECK(taken.isValid() && !it.isValid()); // NOLINT(bugprone-use-after-move): checks the moved-from state
    CHECK(p.setProperty("phones", QVariant::fromValue(phones)) && p.phones().size() == before + 1);
}

nttest::wkt::Event makeEvent() {
    nttest::wkt::Event e;
    google::protobuf::Timestamp when;
    when.setSeconds(63108020); // 1972-01-01T10:00:20Z
    when.setNanos(21000000);
    e.setWhen(when);
    google::protobuf::Duration took;
    took.setSeconds(-1);
    took.setNanos(-500000000);
    e.setTook(took);
    nttest::common::Color color;
    color.setRgb(0x336699);
    QProtobufSerializer serializer;
    e.setPayload(QtProtobuf::Any::fromMessage(&serializer, color));
    google::protobuf::Value number;
    number.setNumberValue(2.5);
    google::protobuf::Value text;
    text.setStringValue(QStringLiteral("x"));
    google::protobuf::ListValue list;
    list.mutValues().append(number);
    list.mutValues().append(text);
    google::protobuf::Value listValue;
    listValue.setListValue(list);
    e.mutExtra().mutFields().insert(QStringLiteral("n"), number);
    e.mutExtra().mutFields().insert(QStringLiteral("l"), listValue);
    google::protobuf::Value null;
    null.setNullValue(google::protobuf::NullValue::NULL_VALUE);
    e.setAnything(null);
    google::protobuf::Int32Value count;
    count.setValue(0); // set, though zero: a wrapper is there to tell
    e.setCount(count);
    google::protobuf::StringValue label;
    label.setValue(QStringLiteral("hi"));
    e.setLabel(label);
    e.mutMask().setPaths({QStringLiteral("user.display_name"), QStringLiteral("photo")});
    e.mutNothing();
    google::protobuf::Duration inner;
    inner.setSeconds(3);
    e.mutAttachments().append(QtProtobuf::Any::fromMessage(&serializer, inner));
    google::protobuf::Int64Value big;
    big.setValue(-9000000000LL);
    e.setBig(big);
    return e;
}

void testWellKnownTypes() {
    QProtobufSerializer serializer;
    QProtobufJsonSerializer json;
    const nttest::wkt::Event e = makeEvent();
    CHECK(roundTrip(e, &serializer) == e);

    // The special JSON forms of the proto3 mapping.
    const QByteArray text = e.serialize(&json);
    QJsonParseError parseError;
    const QJsonObject o = QJsonDocument::fromJson(text, &parseError).object();
    CHECK(parseError.error == QJsonParseError::NoError);
    CHECK(o.value(QLatin1String("when")).toString() == QStringLiteral("1972-01-01T10:00:20.021Z"));
    CHECK(o.value(QLatin1String("took")).toString() == QStringLiteral("-1.500s"));
    const QJsonObject payload = o.value(QLatin1String("payload")).toObject();
    CHECK(payload.value(QLatin1String("@type")).toString() ==
          QStringLiteral("type.googleapis.com/nttest.common.Color"));
    CHECK(payload.value(QLatin1String("rgb")).toDouble() == double(0x336699));
    const QJsonObject extra = o.value(QLatin1String("extra")).toObject();
    CHECK(extra.value(QLatin1String("n")).toDouble() == 2.5);
    CHECK(extra.value(QLatin1String("l")).toArray().size() == 2);
    CHECK(extra.value(QLatin1String("l")).toArray().at(1).toString() == QStringLiteral("x"));
    CHECK(o.contains(QLatin1String("anything")) && o.value(QLatin1String("anything")).isNull());
    CHECK(o.value(QLatin1String("count")).isDouble() && o.value(QLatin1String("count")).toDouble() == 0);
    CHECK(o.value(QLatin1String("label")).toString() == QStringLiteral("hi"));
    CHECK(o.value(QLatin1String("mask")).toString() == QStringLiteral("user.displayName,photo"));
    CHECK(o.value(QLatin1String("nothing")).toObject().isEmpty());
    const QJsonObject attachment = o.value(QLatin1String("attachments")).toArray().at(0).toObject();
    CHECK(attachment.value(QLatin1String("@type")).toString() ==
          QStringLiteral("type.googleapis.com/google.protobuf.Duration"));
    CHECK(attachment.value(QLatin1String("value")).toString() == QStringLiteral("3s"));
    CHECK(o.value(QLatin1String("big")).toString() == QStringLiteral("-9000000000"));

    nttest::wkt::Event back;
    CHECK(back.deserialize(&json, text));
    if (!(back == e))
        std::printf("  JSON round trip differs: %s\n", text.constData());
    CHECK(back == e);
    CHECK(back.hasAnything() && back.anything().kindField() == google::protobuf::Value::KindFields::NullValue);

    // Parsing what other writers write: offsets, fractions of any length, the names of the .proto file.
    nttest::wkt::Event read;
    CHECK(read.deserialize(&json, R"({"when":"1972-01-01T12:00:20.5+02:00","took":"0.000000001s",)"
                                  R"("anything":{"a":[true,null]},"label":"","mask":""})"));
    CHECK(read.when().seconds() == 63108020 && read.when().nanos() == 500000000);
    CHECK(read.took().seconds() == 0 && read.took().nanos() == 1);
    CHECK(read.anything().kindField() == google::protobuf::Value::KindFields::StructValue);
    CHECK(read.anything().structValue().fields().value(QStringLiteral("a")).listValue().values().size() == 2);
    CHECK(read.hasLabel() && read.label().value().isEmpty());
    CHECK(read.hasMask() && read.mask().paths().isEmpty());
    for (const char *bad : {R"({"when":"1972-13-01T00:00:00Z"})", R"({"when":"1972-01-01 00:00:00Z"})",
                            R"({"when":"10000-01-01T00:00:00Z"})", R"({"took":"1.5"})", R"({"took":"1.0000000001s"})",
                            R"({"payload":{"@type":"type.googleapis.com/nttest.Nobody"}})", R"({"payload":{"rgb":1}})",
                            R"({"count":"x"})", R"({"extra":[1]})"}) {
        nttest::wkt::Event wrong;
        if (wrong.deserialize(&json, bad))
            std::printf("  accepted %s\n", bad);
        CHECK(!wrong.deserialize(&json, bad));
    }

    // A message of a well-known type may be the whole JSON document.
    google::protobuf::Timestamp epoch;
    CHECK(epoch.serialize(&json) == "\"1970-01-01T00:00:00Z\"");
    google::protobuf::Timestamp early;
    CHECK(early.deserialize(&json, "\"0001-01-01T00:00:00Z\"") && early.seconds() == -62135596800LL);
    CHECK(early.serialize(&json) == "\"0001-01-01T00:00:00Z\"");
    google::protobuf::Value v;
    CHECK(v.deserialize(&json, "[1, \"two\", {\"three\": 3}]"));
    CHECK(v.listValue().values().size() == 3);
    CHECK(v.serialize(&json) == "[1,\"two\",{\"three\":3}]");

    // Conversions to the time types of Nt Core.
    const QDateTime moment = QDateTime::fromMSecsSinceEpoch(-1500, Qt::UTC);
    const google::protobuf::Timestamp stamp = google::protobuf::Timestamp::fromDateTime(moment);
    CHECK(stamp.seconds() == -2 && stamp.nanos() == 500000000);
    CHECK(stamp.toDateTime() == moment);
    const google::protobuf::Duration d =
        google::protobuf::Duration::fromChronoDuration(std::chrono::milliseconds(-1500));
    CHECK(d.seconds() == -1 && d.nanos() == -500000000);
    CHECK(d.toChronoDuration() == std::chrono::milliseconds(-1500));
}

void testAny() {
    QProtobufSerializer serializer;
    nttest::Person person = makePerson();
    const QtProtobuf::Any any = QtProtobuf::Any::fromMessage(&serializer, person);
    CHECK(any.typeUrl() == QStringLiteral("type.googleapis.com/nttest.Person"));
    CHECK(any.value() == person.serialize(&serializer));
    const std::optional<nttest::Person> unpacked = any.unpack<nttest::Person>(&serializer);
    CHECK(unpacked && *unpacked == person);
    CHECK(!any.unpack<nttest::Scalars>(&serializer)); // another type
    const QtProtobuf::Any custom = QtProtobuf::Any::fromMessage(&serializer, person, QAnyStringView("example.com/"));
    CHECK(custom.typeUrl() == QStringLiteral("example.com/nttest.Person"));
    CHECK(custom.unpack<nttest::Person>(&serializer).has_value());
    CHECK(any.property("typeUrl").toString() == any.typeUrl());

    QtProtobuf::Any copy = roundTrip(any, &serializer);
    CHECK(copy == any && !(copy != any));
    QProtobufJsonSerializer json;
    QtProtobuf::Any fromJson = roundTrip(any, &json);
    CHECK(fromJson.typeUrl() == any.typeUrl());
    CHECK(fromJson.unpack<nttest::Person>(&serializer) == std::optional<nttest::Person>(person));
    QtProtobuf::Any empty;
    CHECK(empty.serialize(&json) == "{}");

    // An Any of a type that is not linked in is written as its bytes, and read back as an error.
    QtProtobuf::Any unknown;
    unknown.setTypeUrl(QStringLiteral("type.googleapis.com/nttest.Nobody"));
    unknown.setValue(QByteArray("\x08\x01", 2));
    CHECK(unknown.serialize(&json).contains("\"value\":\"CAE=\""));
}

void testWellKnownProtoc() {
#ifdef NT_PROTOC
    // protoc reads the well-known types that Nt writes.
    QProtobufSerializer serializer;
    QProcess decode;
    decode.start(QStringLiteral(NT_PROTOC),
                 {QStringLiteral("--decode=nttest.wkt.Event"), QStringLiteral("-I") + QStringLiteral(NT_PROTO_DIR),
                  QStringLiteral(NT_PROTO_DIR "/nttest/wellknown.proto")});
    CHECK(decode.waitForStarted());
    decode.write(makeEvent().serialize(&serializer));
    decode.closeWriteChannel();
    CHECK(decode.waitForFinished());
    const QByteArray text = decode.readAllStandardOutput();
    if (decode.exitCode() != 0)
        std::printf("protoc said: %s\n", decode.readAllStandardError().constData());
    CHECK(decode.exitCode() == 0);
    CHECK(text.contains("seconds: 63108020") && text.contains("nanos: 21000000"));
    CHECK(text.contains("type_url: \"type.googleapis.com/nttest.common.Color\""));
    CHECK(text.contains("null_value: NULL_VALUE"));
    CHECK(text.contains("paths: \"user.display_name\""));
    CHECK(text.contains("value: -9000000000"));
#endif
}

void testProtoc() {
#ifdef NT_PROTOC
    // protoc decodes what Nt writes, and Nt reads what protoc encodes.
    QProtobufSerializer serializer;
    QProcess decode;
    decode.start(QStringLiteral(NT_PROTOC),
                 {QStringLiteral("--decode=nttest.Person"), QStringLiteral("-I") + QStringLiteral(NT_PROTO_DIR),
                  QStringLiteral(NT_PROTO_DIR "/nttest/everything.proto")});
    CHECK(decode.waitForStarted());
    decode.write(makePerson().serialize(&serializer));
    decode.closeWriteChannel();
    CHECK(decode.waitForFinished());
    const QByteArray text = decode.readAllStandardOutput();
    CHECK(decode.exitCode() == 0);
    CHECK(text.contains("name: \"Ada\""));
    CHECK(text.contains("big: -9000000000"));
    CHECK(text.contains("mood: SAD"));
    CHECK(text.contains("number: \"555-0199\""));
    CHECK(text.contains("lucky: 1") && text.contains("unlucky: 5"));
    CHECK(text.contains("fax: \"555-0111\""));
    if (decode.exitCode() != 0 || !text.contains("name: \"Ada\""))
        std::printf("protoc said:\n%s\n%s\n", text.constData(), decode.readAllStandardError().constData());

    QProcess encode;
    encode.start(QStringLiteral(NT_PROTOC),
                 {QStringLiteral("--encode=nttest.Person"), QStringLiteral("-I") + QStringLiteral(NT_PROTO_DIR),
                  QStringLiteral(NT_PROTO_DIR "/nttest/everything.proto")});
    CHECK(encode.waitForStarted());
    encode.write("name: \"Lin\" id: -5 phones { number: \"1\" type: WORK } scores { key: \"k\" value: 9 } "
                 "pager { number: \"p\" } big: 123456789012 lucky: [7, 8] moods: [HAPPY, SAD] "
                 "by_slot { key: 2 value { number: \"s\" } } maybe: 0 favourite { rgb: 255 }\n");
    encode.closeWriteChannel();
    CHECK(encode.waitForFinished());
    nttest::Person p;
    CHECK(encode.exitCode() == 0);
    CHECK(p.deserialize(&serializer, encode.readAllStandardOutput()));
    CHECK(p.name() == QStringLiteral("Lin") && p.id() == -5);
    CHECK(p.phones().size() == 1 && p.phones().at(0).type() == nttest::Person::PhoneType::WORK);
    CHECK(p.scores().value(QStringLiteral("k")) == 9);
    CHECK(p.hasPager() && p.pager().number() == QStringLiteral("p"));
    CHECK(p.big() == 123456789012LL);
    CHECK((p.lucky() == QtProtobuf::int32List{7, 8}));
    CHECK((p.moods() == nttest::MoodRepeated{nttest::Mood::HAPPY, nttest::Mood::SAD}));
    CHECK(p.bySlot().value(2).number() == QStringLiteral("s"));
    CHECK(p.hasMaybe() && p.maybe() == 0);
    CHECK(p.favourite().rgb() == 255);
    std::printf("checked against %s\n", NT_PROTOC);
#else
    std::printf("protoc not found: not checked against it\n");
#endif
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    testWireFormat();
    testMessages();
    testUnknownFields();
    testErrors();
    testJson();
    testProto2();
    testReflection();
    testRepeatedIterator();
    testWellKnownTypes();
    testAny();
    testProtoc();
    testWellKnownProtoc();
    if (g_failures) {
        std::printf("%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("all protobuf tests passed\n");
    return 0;
}
