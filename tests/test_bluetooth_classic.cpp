// MIT License - see LICENSE
//
// Classic Bluetooth without a radio: the data elements and PDUs of SDP, the XML form of a record, QBluetoothSocket on
// socket pairs, the errors of sockets and servers where the kernel has no Bluetooth, and the registration of a record
// with a stand-in for BlueZ on a private bus.
#include <QtBluetooth/QtBluetooth>
#include <QtCore>
#include <QtDBus/QtDBus>
#include <QTest>

#include "qbluetoothnative_p.h"
#include "qbluetoothsdp_p.h"
#include "qbluez_p.h"

#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <functional>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

using Sequence = QBluetoothServiceInfo::Sequence;
using Alternative = QBluetoothServiceInfo::Alternative;

static bool waitFor(const std::function<bool()> &done, int ms = 5000) { return QTest::qWaitFor(done, ms); }

static QVariant uuidValue(quint16 uuid) { return QVariant::fromValue(QBluetoothUuid(uuid)); }

// Whether two attribute values are the same, of the same type, lists compared item by item.
static bool same(const QVariant &a, const QVariant &b) {
    if (a.userType() != b.userType())
        return false;
    const int type = a.userType();
    if (type == qMetaTypeId<Sequence>() || type == qMetaTypeId<Alternative>()) {
        const QList<QVariant> x = type == qMetaTypeId<Sequence>() ? QList<QVariant>(a.value<Sequence>())
                                                                  : QList<QVariant>(a.value<Alternative>());
        const QList<QVariant> y = type == qMetaTypeId<Sequence>() ? QList<QVariant>(b.value<Sequence>())
                                                                  : QList<QVariant>(b.value<Alternative>());
        if (x.size() != y.size())
            return false;
        for (qsizetype i = 0; i < x.size(); ++i)
            if (!same(x.at(i), y.at(i)))
                return false;
        return true;
    }
    if (type == qMetaTypeId<QBluetoothUuid>())
        return a.value<QBluetoothUuid>() == b.value<QBluetoothUuid>();
    switch (type) {
    case QMetaType::UnknownType:
        return true;
    case QMetaType::QString:
        return a.toString() == b.toString();
    case QMetaType::QByteArray:
        return a.toByteArray() == b.toByteArray();
    case QMetaType::QUrl:
        return a.toUrl() == b.toUrl();
    case QMetaType::Bool:
        return a.toBool() == b.toBool();
    case QMetaType::ULongLong:
    case QMetaType::UInt:
    case QMetaType::UShort:
    case QMetaType::UChar:
        return a.toULongLong() == b.toULongLong();
    default:
        return a.toLongLong() == b.toLongLong();
    }
}

// Encodes `value`, checks the bytes if `expected` is given, and decodes it back.
static bool roundTrip(const QVariant &value, const QByteArray &expectedHex = QByteArray()) {
    const QByteArray bytes = NtSdp::encodeDataElement(value);
    if (!expectedHex.isEmpty() && bytes.toHex() != expectedHex) {
        std::printf("  encoded %s, expected %s\n", bytes.toHex().constData(), expectedHex.constData());
        return false;
    }
    qsizetype pos = 0;
    bool ok = false;
    const QVariant back = NtSdp::decodeDataElement(bytes, &pos, &ok);
    return ok && pos == bytes.size() && same(value, back);
}

static bool decodes(const QByteArray &hex) {
    qsizetype pos = 0;
    bool ok = true;
    const QByteArray bytes = QByteArray::fromHex(hex);
    NtSdp::decodeDataElement(bytes, &pos, &ok);
    return ok && pos == bytes.size();
}

static void testDataElements() {
    CHECK(roundTrip(QVariant(), "00"));
    CHECK(roundTrip(QVariant::fromValue(quint8(0x12)), "0812"));
    CHECK(roundTrip(QVariant::fromValue(quint16(0x1234)), "091234"));
    CHECK(roundTrip(QVariant::fromValue(quint32(0x12345678)), "0a12345678"));
    CHECK(roundTrip(QVariant::fromValue(quint64(0x0123456789abcdefULL)), "0b0123456789abcdef"));
    CHECK(roundTrip(QVariant::fromValue(qint8(-2)), "10fe"));
    CHECK(roundTrip(QVariant::fromValue(qint16(-2)), "11fffe"));
    CHECK(roundTrip(QVariant::fromValue(qint32(-2)), "12fffffffe"));
    CHECK(roundTrip(QVariant::fromValue(qint64(-2)), "13fffffffffffffffe"));
    CHECK(roundTrip(QVariant(true), "2801"));
    CHECK(roundTrip(QVariant(false), "2800"));
    CHECK(roundTrip(uuidValue(0x1101), "191101"));
    CHECK(roundTrip(QVariant::fromValue(QBluetoothUuid(quint32(0x12345678))), "1a12345678"));
    const QBluetoothUuid full(QStringLiteral("{e8e10f95-1a70-4b27-9ccf-02010264e9c8}"));
    CHECK(roundTrip(QVariant::fromValue(full), "1ce8e10f951a704b279ccf02010264e9c8"));
    CHECK(roundTrip(QVariant(QStringLiteral("abc")), "2503616263"));
    CHECK(roundTrip(QVariant(QStringLiteral("Grüße"))));
    CHECK(roundTrip(QVariant(QString())));
    CHECK(roundTrip(QVariant(QUrl(QStringLiteral("http://x/"))), "4509687474703a2f2f782f"));

    // Long text takes a 16-bit and then a 32-bit length.
    const QString medium(300, QLatin1Char('m'));
    CHECK(NtSdp::encodeDataElement(QVariant(medium)).left(3).toHex() == "26012c");
    CHECK(roundTrip(QVariant(medium)));
    const QString big(70000, QLatin1Char('b'));
    CHECK(NtSdp::encodeDataElement(QVariant(big)).left(5).toHex() == "2700011170");
    CHECK(roundTrip(QVariant(big)));
    // Bytes that are not UTF-8 come back as a QByteArray.
    CHECK(roundTrip(QVariant(QByteArray("\xff\x00\x80", 3)), "2503ff0080"));

    // Sequences and alternatives, nested, of every length class.
    Sequence inner;
    inner << uuidValue(0x0003) << QVariant::fromValue(quint8(5));
    Sequence outer;
    outer << QVariant::fromValue(inner) << QVariant::fromValue(Alternative({QVariant(true), QVariant()}));
    CHECK(roundTrip(QVariant::fromValue(outer), "350c"
                                                "3505190003"
                                                "0805"
                                                "3d03280100"));
    CHECK(roundTrip(QVariant::fromValue(Sequence()), "3500"));
    CHECK(roundTrip(QVariant::fromValue(Alternative()), "3d00"));
    Sequence many;
    for (int i = 0; i < 100; ++i)
        many << QVariant::fromValue(quint16(i)) << QVariant::fromValue(Sequence({QVariant(QStringLiteral("x"))}));
    const QByteArray manyBytes = NtSdp::encodeDataElement(QVariant::fromValue(many));
    CHECK(manyBytes.left(3).toHex() == "360320"); // 100 * (3 + 5) = 800 bytes
    CHECK(roundTrip(QVariant::fromValue(many)));
    Alternative huge;
    huge << QVariant::fromValue(Sequence({QVariant(big)}));
    CHECK(NtSdp::encodeDataElement(QVariant::fromValue(huge)).left(1).toHex() == "3f");
    CHECK(roundTrip(QVariant::fromValue(huge)));

    // Two elements in a row: *pos moves past each.
    const QByteArray two = QByteArray::fromHex("0812"
                                               "191101");
    qsizetype pos = 0;
    bool ok = false;
    CHECK(NtSdp::decodeDataElement(two, &pos, &ok).value<quint8>() == 0x12 && ok && pos == 2);
    CHECK(NtSdp::decodeDataElement(two, &pos, &ok).value<QBluetoothUuid>() == QBluetoothUuid(quint16(0x1101)));
    CHECK(ok && pos == 5);

    // A 128-bit integer is kept as its bytes.
    pos = 0;
    const QVariant wide =
        NtSdp::decodeDataElement(QByteArray::fromHex("0c000102030405060708090a0b0c0d0e0f"), &pos, &ok);
    CHECK(ok && wide.toByteArray().toHex() == "000102030405060708090a0b0c0d0e0f");

    // Malformed input.
    CHECK(!decodes(""));
    CHECK(!decodes("09"));                 // truncated number
    CHECK(!decodes("0d0112"));             // a number with a length field
    CHECK(!decodes("2901"));               // a boolean of two bytes
    CHECK(!decodes("2405616263"));         // text without a length field
    CHECK(!decodes("250561"));             // text shorter than its length
    CHECK(!decodes("1b0000000000000000")); // a 64-bit UUID
    CHECK(!decodes("3503"
                   "091234"
                   "00")); // a byte is left after the sequence
    CHECK(!decodes("3502"
                   "091234")); // an item that runs past the end of its sequence
    CHECK(!decodes("01"));     // nil with a size
    CHECK(!decodes("f800"));   // a reserved type
    QByteArray nested = QByteArray::fromHex("00");
    for (int i = 0; i < 60; ++i) {
        QByteArray wrapped = QByteArray::fromHex("36");
        wrapped.append(char((nested.size() >> 8) & 0xff));
        wrapped.append(char(nested.size() & 0xff));
        nested = wrapped + nested;
    }
    CHECK(!decodes(nested.toHex())); // nested deeper than is sensible
}

static QBluetoothServiceInfo sppRecord(quint8 channel) {
    QBluetoothServiceInfo info;
    info.setAttribute(QBluetoothServiceInfo::ServiceRecordHandle, QVariant::fromValue(quint32(0x00010001)));
    Sequence classes;
    classes << uuidValue(0x1101);
    info.setAttribute(QBluetoothServiceInfo::ServiceClassIds, classes);
    Sequence protocols;
    protocols << QVariant::fromValue(Sequence({uuidValue(0x0100)}));
    protocols << QVariant::fromValue(Sequence({uuidValue(0x0003), QVariant::fromValue(channel)}));
    info.setAttribute(QBluetoothServiceInfo::ProtocolDescriptorList, protocols);
    info.setAttribute(QBluetoothServiceInfo::BrowseGroupList, Sequence({uuidValue(0x1002)}));
    Sequence profile;
    profile << uuidValue(0x1101) << QVariant::fromValue(quint16(0x0102));
    info.setAttribute(QBluetoothServiceInfo::BluetoothProfileDescriptorList, Sequence({QVariant::fromValue(profile)}));
    info.setServiceName(QStringLiteral("Serial <port> & \"more\""));
    return info;
}

static void testAttributeLists() {
    const QBluetoothDeviceInfo device(QBluetoothAddress(QStringLiteral("00:11:22:33:44:55")), QStringLiteral("Phone"),
                                      0x5a020c);
    QBluetoothServiceInfo info = sppRecord(5);
    info.setAttribute(0x0200, QVariant::fromValue(qint16(-7)));
    const QByteArray bytes = NtSdp::encodeAttributeList(info);
    CHECK(bytes.left(1).toHex() == "35");
    CHECK(bytes.mid(2, 8).toHex() == "09000"
                                     "00a00010001"); // ServiceRecordHandle first, as attributes are sorted
    QBluetoothServiceInfo back;
    back.setDevice(device);
    qsizetype pos = 0;
    CHECK(NtSdp::decodeAttributeList(bytes, &pos, &back));
    CHECK(pos == bytes.size());
    CHECK(back.attributes() == info.attributes());
    for (quint16 id : info.attributes())
        CHECK(same(back.attribute(id), info.attribute(id)));
    CHECK(back.device().address() == device.address());
    CHECK(back.serverChannel() == 5 && back.socketProtocol() == QBluetoothServiceInfo::RfcommProtocol);
    CHECK(back.serviceName() == info.serviceName());

    // Not an attribute list: an odd number of items, an ID that is not a uint16, not a sequence.
    pos = 0;
    CHECK(!NtSdp::decodeAttributeList(QByteArray::fromHex("3503090001"), &pos, &back));
    CHECK(!NtSdp::decodeAttributeList(QByteArray::fromHex("35040800"
                                                          "0800"),
                                      &pos, &back));
    CHECK(!NtSdp::decodeAttributeList(QByteArray::fromHex("090001"), &pos, &back));
    CHECK(pos == 0);
}

static void testRequest() {
    // Hand-computed: PDU 0x06, transaction 1, 15 bytes of parameters: the pattern {0x1101}, 0xffff bytes at most,
    // the attribute range 0x0000-0xffff and no continuation state.
    CHECK(NtSdp::serviceSearchAttributeRequest(1, {QBluetoothUuid(quint16(0x1101))}, 0xffff, QByteArray()).toHex() ==
          "060001000f"
          "3503191101"
          "ffff"
          "35050a0000ffff"
          "00");
    // No UUID asks for the public browse group; a continuation state is copied.
    CHECK(NtSdp::serviceSearchAttributeRequest(0x0203, {}, 0x0280, QByteArray("\x01\x02", 2)).toHex() ==
          "0602030011"
          "3503191002"
          "0280"
          "35050a0000ffff"
          "020102");
    // A 128-bit UUID in the pattern.
    const QBluetoothUuid full(QStringLiteral("e8e10f95-1a70-4b27-9ccf-02010264e9c8"));
    CHECK(NtSdp::serviceSearchAttributeRequest(7, {full}, 100, QByteArray()).toHex() ==
          "060007001d"
          "35111ce8e10f951a704b279ccf02010264e9c8"
          "0064"
          "35050a0000ffff"
          "00");
}

static QByteArray response(quint16 transaction, const QByteArray &part, const QByteArray &continuation) {
    QByteArray parameters;
    parameters.append(char(part.size() >> 8)).append(char(part.size() & 0xff)).append(part);
    parameters.append(char(continuation.size())).append(continuation);
    QByteArray pdu;
    pdu.append('\x07').append(char(transaction >> 8)).append(char(transaction & 0xff));
    pdu.append(char(parameters.size() >> 8)).append(char(parameters.size() & 0xff)).append(parameters);
    return pdu;
}

static void testResponses() {
    const QBluetoothDeviceInfo device(QBluetoothAddress(QStringLiteral("00:11:22:33:44:55")), QStringLiteral("Phone"),
                                      0);
    QBluetoothServiceInfo second;
    second.setAttribute(QBluetoothServiceInfo::ServiceClassIds, Sequence({uuidValue(0x1105)}));
    second.setAttribute(
        QBluetoothServiceInfo::ProtocolDescriptorList,
        Sequence({QVariant::fromValue(Sequence({uuidValue(0x0100), QVariant::fromValue(quint16(0x1001))}))}));
    // AttributeLists: a sequence of the two attribute lists.
    QByteArray body = NtSdp::encodeAttributeList(sppRecord(3)) + NtSdp::encodeAttributeList(second);
    QByteArray lists;
    lists.append('\x36').append(char(body.size() >> 8)).append(char(body.size() & 0xff)).append(body);

    // Without continuation.
    QByteArray got, continuation;
    QString error;
    CHECK(NtSdp::parseServiceSearchAttributeResponse(response(9, lists, QByteArray()), 9, &got, &continuation, &error));
    CHECK(got == lists && continuation.isEmpty());

    // In two parts, with a continuation state between.
    got.clear();
    const QByteArray state("\xaa\xbb\xcc", 3);
    CHECK(
        NtSdp::parseServiceSearchAttributeResponse(response(1, lists.left(20), state), 1, &got, &continuation, &error));
    CHECK(continuation == state && got == lists.left(20));
    CHECK(NtSdp::parseServiceSearchAttributeResponse(response(2, lists.mid(20), QByteArray()), 2, &got, &continuation,
                                                     &error));
    CHECK(continuation.isEmpty() && got == lists);

    bool ok = false;
    const QList<QBluetoothServiceInfo> records = NtSdp::parseAttributeLists(got, device, &ok);
    CHECK(ok && records.size() == 2);
    if (records.size() == 2) {
        CHECK(records.at(0).serverChannel() == 3 && records.at(0).device().address() == device.address());
        CHECK(records.at(0).serviceName() == sppRecord(3).serviceName());
        CHECK(records.at(1).protocolServiceMultiplexer() == 0x1001 &&
              records.at(1).socketProtocol() == QBluetoothServiceInfo::L2capProtocol);
        CHECK(records.at(1).device().name() == QStringLiteral("Phone"));
    }
    CHECK(NtSdp::parseAttributeLists(QByteArray::fromHex("3500"), device, &ok).isEmpty() && ok);
    CHECK(NtSdp::parseAttributeLists(QByteArray(), device, &ok).isEmpty() && ok);
    NtSdp::parseAttributeLists(lists.left(lists.size() - 1), device, &ok);
    CHECK(!ok);
    NtSdp::parseAttributeLists(lists + '\0', device, &ok);
    CHECK(!ok);
    NtSdp::parseAttributeLists(QByteArray::fromHex("3502"
                                                   "0800"),
                               device, &ok); // not a list of attribute lists
    CHECK(!ok);

    // The error response, and broken responses.
    CHECK(!NtSdp::parseServiceSearchAttributeResponse(QByteArray::fromHex("0100010002"
                                                                          "0003"),
                                                      1, &got, &continuation, &error));
    CHECK(error == QStringLiteral("Invalid SDP request syntax"));
    CHECK(!NtSdp::parseServiceSearchAttributeResponse(QByteArray::fromHex("0100010002"
                                                                          "0042"),
                                                      1, &got, &continuation, &error));
    CHECK(error.contains(QStringLiteral("0042")));
    CHECK(
        !NtSdp::parseServiceSearchAttributeResponse(response(3, lists, QByteArray()), 4, &got, &continuation, &error));
    CHECK(!NtSdp::parseServiceSearchAttributeResponse(response(3, lists, QByteArray()).chopped(1), 3, &got,
                                                      &continuation, &error));
    CHECK(!NtSdp::parseServiceSearchAttributeResponse(response(3, lists, QByteArray(17, 'x')), 3, &got, &continuation,
                                                      &error));
    CHECK(!NtSdp::parseServiceSearchAttributeResponse(QByteArray::fromHex("0700030003"
                                                                          "0005"
                                                                          "00"),
                                                      3, &got, &continuation,
                                                      &error)); // more bytes counted than there are
    CHECK(!NtSdp::parseServiceSearchAttributeResponse(QByteArray::fromHex("05000300"), 3, &got, &continuation, &error));
    CHECK(!NtSdp::parseServiceSearchAttributeResponse(QByteArray::fromHex("0300030000"), 3, &got, &continuation,
                                                      &error)); // another PDU
}

static void testRecordXml() {
    QBluetoothServiceInfo info = sppRecord(5);
    info.setServiceUuid(QBluetoothUuid(QStringLiteral("e8e10f95-1a70-4b27-9ccf-02010264e9c8")));
    info.setAttribute(0x0300, QVariant::fromValue(Alternative({QVariant(true), QVariant::fromValue(qint16(-2))})));
    info.setAttribute(0x0301, QVariant(QUrl(QStringLiteral("http://example.com/a?b&c"))));
    info.setAttribute(0x0302, QVariant::fromValue(quint64(1)));
    info.setAttribute(0x0303, QVariant(QStringLiteral("bell\x07")));
    info.setAttribute(0x0304, QVariant::fromValue(QBluetoothUuid(quint32(0x12345678))));
    info.setAttribute(0x0305, QVariant());
    const QString xml = NtSdp::recordXml(info);
    const QString expected = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" ?>\n"
                                            "<record>\n"
                                            "    <attribute id=\"0x0000\">\n"
                                            "        <uint32 value=\"0x00010001\" />\n"
                                            "    </attribute>\n"
                                            "    <attribute id=\"0x0001\">\n"
                                            "        <sequence>\n"
                                            "            <uuid value=\"0x1101\" />\n"
                                            "        </sequence>\n"
                                            "    </attribute>\n"
                                            "    <attribute id=\"0x0003\">\n"
                                            "        <uuid value=\"e8e10f95-1a70-4b27-9ccf-02010264e9c8\" />\n"
                                            "    </attribute>\n"
                                            "    <attribute id=\"0x0004\">\n"
                                            "        <sequence>\n"
                                            "            <sequence>\n"
                                            "                <uuid value=\"0x0100\" />\n"
                                            "            </sequence>\n"
                                            "            <sequence>\n"
                                            "                <uuid value=\"0x0003\" />\n"
                                            "                <uint8 value=\"0x05\" />\n"
                                            "            </sequence>\n"
                                            "        </sequence>\n"
                                            "    </attribute>\n"
                                            "    <attribute id=\"0x0005\">\n"
                                            "        <sequence>\n"
                                            "            <uuid value=\"0x1002\" />\n"
                                            "        </sequence>\n"
                                            "    </attribute>\n"
                                            "    <attribute id=\"0x0009\">\n"
                                            "        <sequence>\n"
                                            "            <sequence>\n"
                                            "                <uuid value=\"0x1101\" />\n"
                                            "                <uint16 value=\"0x0102\" />\n"
                                            "            </sequence>\n"
                                            "        </sequence>\n"
                                            "    </attribute>\n"
                                            "    <attribute id=\"0x0100\">\n"
                                            "        <text value=\"Serial &lt;port&gt; &amp; &quot;more&quot;\" />\n"
                                            "    </attribute>\n"
                                            "    <attribute id=\"0x0300\">\n"
                                            "        <alternate>\n"
                                            "            <boolean value=\"true\" />\n"
                                            "            <int16 value=\"-2\" />\n"
                                            "        </alternate>\n"
                                            "    </attribute>\n"
                                            "    <attribute id=\"0x0301\">\n"
                                            "        <url value=\"http://example.com/a?b&amp;c\" />\n"
                                            "    </attribute>\n"
                                            "    <attribute id=\"0x0302\">\n"
                                            "        <uint64 value=\"0x0000000000000001\" />\n"
                                            "    </attribute>\n"
                                            "    <attribute id=\"0x0303\">\n"
                                            "        <text encoding=\"hex\" value=\"62656c6c07\" />\n"
                                            "    </attribute>\n"
                                            "    <attribute id=\"0x0304\">\n"
                                            "        <uuid value=\"0x12345678\" />\n"
                                            "    </attribute>\n"
                                            "    <attribute id=\"0x0305\">\n"
                                            "        <nil />\n"
                                            "    </attribute>\n"
                                            "</record>\n");
    CHECK(xml == expected);
    if (xml != expected)
        std::printf("%s\n", qPrintable(xml));
}

static void testNativeHelpers() {
    const QBluetoothAddress address(QStringLiteral("00:11:22:33:44:55"));
    const NtBluetoothNative::BdAddr raw = NtBluetoothNative::toBdAddr(address);
    CHECK(raw.b[0] == 0x55 && raw.b[1] == 0x44 && raw.b[5] == 0x00);
    CHECK(NtBluetoothNative::fromBdAddr(raw) == address);
    NtBluetoothNative::SockaddrBt sa;
    CHECK(NtBluetoothNative::makeAddress(QBluetoothServiceInfo::L2capProtocol, address, 0x1001, &sa) == 14);
    CHECK(sa.l2.l2_family == NtBluetoothNative::afBluetooth && qFromLittleEndian(sa.l2.l2_psm) == 0x1001);
    CHECK(NtBluetoothNative::makeAddress(QBluetoothServiceInfo::RfcommProtocol, address, 7, &sa) == 10);
    CHECK(sa.rc.rc_channel == 7 && NtBluetoothNative::fromBdAddr(sa.rc.rc_bdaddr) == address);
    using QBluetooth::Security;
    CHECK(NtBluetoothNative::securityLevel(Security::NoSecurity) == NtBluetoothNative::securityLow);
    CHECK(NtBluetoothNative::securityLevel(Security::Authorization) == NtBluetoothNative::securityLow);
    CHECK(NtBluetoothNative::securityLevel(Security::Authentication) == NtBluetoothNative::securityMedium);
    CHECK(NtBluetoothNative::securityLevel(Security::Encryption) == NtBluetoothNative::securityMedium);
    CHECK(NtBluetoothNative::securityLevel(Security::Secure | Security::Encryption) == NtBluetoothNative::securityHigh);
}

struct SocketLog {
    explicit SocketLog(QBluetoothSocket &s) {
        QObject::connect(&s, &QBluetoothSocket::connected, &s, [this] { ++connected; });
        QObject::connect(&s, &QBluetoothSocket::disconnected, &s, [this] { ++disconnected; });
        QObject::connect(&s, &QBluetoothSocket::readyRead, &s, [this] { ++readyRead; });
        QObject::connect(&s, &QIODevice::bytesWritten, &s, [this](qint64 n) { written += n; });
        QObject::connect(&s, &QBluetoothSocket::errorOccurred, &s,
                         [this](QBluetoothSocket::SocketError e) { errors.append(e); });
        QObject::connect(&s, &QBluetoothSocket::stateChanged, &s,
                         [this](QBluetoothSocket::SocketState st) { states.append(st); });
    }
    int connected = 0, disconnected = 0, readyRead = 0;
    qint64 written = 0;
    QList<QBluetoothSocket::SocketError> errors;
    QList<QBluetoothSocket::SocketState> states;
};

static void testSocketPair() {
    int sv[2];
    CHECK(::socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
    QBluetoothSocket a(QBluetoothServiceInfo::RfcommProtocol);
    QBluetoothSocket b;
    SocketLog la(a), lb(b);
    CHECK(a.state() == QBluetoothSocket::SocketState::UnconnectedState && a.socketDescriptor() == -1);
    CHECK(a.error() == QBluetoothSocket::SocketError::NoSocketError);
    CHECK(a.preferredSecurityFlags() == QBluetooth::SecurityFlags(QBluetooth::Security::Authorization));
    CHECK(a.setSocketDescriptor(sv[0], QBluetoothServiceInfo::RfcommProtocol));
    CHECK(b.setSocketDescriptor(sv[1], QBluetoothServiceInfo::RfcommProtocol,
                                QBluetoothSocket::SocketState::ConnectedState, QIODevice::ReadWrite));
    CHECK(a.state() == QBluetoothSocket::SocketState::ConnectedState && a.isOpen() && a.isSequential());
    CHECK(a.socketDescriptor() == sv[0] && b.socketType() == QBluetoothServiceInfo::RfcommProtocol);
    CHECK(la.connected == 1 &&
          la.states == QList<QBluetoothSocket::SocketState>{QBluetoothSocket::SocketState::ConnectedState});
    // Not Bluetooth sockets: no addresses, ports or names.
    CHECK(a.localAddress().isNull() && a.peerAddress().isNull() && a.localPort() == 0 && a.peerPort() == 0);
    CHECK(a.localName().isEmpty() && a.peerName().isEmpty());

    CHECK(a.write("hello") == 5);
    CHECK(a.bytesToWrite() == 5);
    CHECK(waitFor([&] { return b.bytesAvailable() == 5 && la.written == 5; }));
    CHECK(a.bytesToWrite() == 0 && lb.readyRead >= 1);
    CHECK(b.read(2) == "he" && b.bytesAvailable() == 3 && b.readAll() == "llo");
    CHECK(b.read(1).isEmpty());

    b.write("line one\nline");
    CHECK(waitFor([&] { return a.canReadLine(); }));
    CHECK(a.readLine() == "line one\n" && !a.canReadLine() && a.readAll() == "line");

    // A megabyte goes in pieces: the stream fills, and the rest follows as the reader empties it.
    QByteArray big(1 << 20, Qt::Uninitialized);
    for (qsizetype i = 0; i < big.size(); ++i)
        big[i] = char(i * 7 + (i >> 9));
    QByteArray received;
    const QMetaObject::Connection reader =
        QObject::connect(&b, &QBluetoothSocket::readyRead, &b, [&] { received += b.readAll(); });
    la.written = 0;
    a.write(big);
    CHECK(waitFor([&] { return received.size() == big.size(); }, 20000));
    CHECK(received == big && la.written == big.size() && a.bytesToWrite() == 0);
    QObject::disconnect(reader);
    b.readAll();

    // The peer writes its last words and closes: they are sent before it disconnects, and stay readable here after
    // the connection is gone.
    b.write("bye");
    b.disconnectFromService();
    CHECK(b.state() == QBluetoothSocket::SocketState::ClosingState ||
          b.state() == QBluetoothSocket::SocketState::UnconnectedState);
    CHECK(!b.isOpen());
    CHECK(waitFor([&] { return la.disconnected == 1; }));
    CHECK(lb.disconnected == 1 && b.state() == QBluetoothSocket::SocketState::UnconnectedState);
    CHECK(b.socketDescriptor() == -1);
    CHECK(la.errors == QList<QBluetoothSocket::SocketError>{QBluetoothSocket::SocketError::RemoteHostClosedError});
    CHECK(a.error() == QBluetoothSocket::SocketError::RemoteHostClosedError && !a.errorString().isEmpty());
    CHECK(a.state() == QBluetoothSocket::SocketState::UnconnectedState && a.socketDescriptor() == -1);
    CHECK(la.states.last() == QBluetoothSocket::SocketState::UnconnectedState);
    CHECK(a.readAll() == "bye");
    CHECK(a.read(1).isEmpty());
    // Writing to a socket that is not connected is an error.
    CHECK(a.write("x") == -1);
    CHECK(a.error() == QBluetoothSocket::SocketError::OperationError);
    a.close();
    CHECK(!a.isOpen() && la.disconnected == 1);

    // L2CAP sockets carry packets.
    CHECK(::socketpair(AF_UNIX, SOCK_SEQPACKET, 0, sv) == 0);
    QBluetoothSocket c(QBluetoothServiceInfo::L2capProtocol), e(QBluetoothServiceInfo::L2capProtocol);
    CHECK(c.setSocketDescriptor(sv[0], QBluetoothServiceInfo::L2capProtocol));
    CHECK(e.setSocketDescriptor(sv[1], QBluetoothServiceInfo::L2capProtocol));
    c.write("one");
    c.write("two");
    CHECK(waitFor([&] { return e.bytesAvailable() == 6; }));
    CHECK(e.readAll() == "onetwo");
    // abort() drops what is not sent, and the peer sees the connection end.
    SocketLog le(e);
    c.write("lost?");
    c.abort();
    CHECK(c.state() == QBluetoothSocket::SocketState::UnconnectedState && c.bytesToWrite() == 0);
    CHECK(waitFor([&] { return le.disconnected == 1; }));
    CHECK(e.readAll().isEmpty());

    // Descriptors that cannot be adopted.
    QBluetoothSocket f(QBluetoothServiceInfo::RfcommProtocol);
    CHECK(!f.setSocketDescriptor(-1, QBluetoothServiceInfo::RfcommProtocol));
    const int udp = ::socket(AF_INET, SOCK_DGRAM, 0);
    CHECK(!f.setSocketDescriptor(udp, QBluetoothServiceInfo::RfcommProtocol));
    ::close(udp);
    CHECK(::socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
    CHECK(!f.setSocketDescriptor(sv[0], QBluetoothServiceInfo::UnknownProtocol));
    ::close(sv[0]);
    ::close(sv[1]);
    CHECK(f.state() == QBluetoothSocket::SocketState::UnconnectedState);

    // A socket that is deleted by a slot of readyRead().
    CHECK(::socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
    auto *g = new QBluetoothSocket(QBluetoothServiceInfo::RfcommProtocol);
    QBluetoothSocket h(QBluetoothServiceInfo::RfcommProtocol);
    CHECK(g->setSocketDescriptor(sv[0], QBluetoothServiceInfo::RfcommProtocol));
    CHECK(h.setSocketDescriptor(sv[1], QBluetoothServiceInfo::RfcommProtocol));
    bool deleted = false;
    QObject::connect(g, &QBluetoothSocket::readyRead, [&] {
        delete g;
        deleted = true;
    });
    h.write("x");
    h.disconnectFromService(); // readyRead and the close arrive together
    CHECK(waitFor([&] { return deleted; }));
}

static bool haveBluetoothSockets() {
    const int fd = ::socket(NtBluetoothNative::afBluetooth, SOCK_STREAM, NtBluetoothNative::btprotoRfcomm);
    if (fd >= 0) {
        ::close(fd);
        return true;
    }
    return false;
}

static void testWithoutBluetooth() {
    const QBluetoothAddress remote(QStringLiteral("00:11:22:33:44:55"));
    {
        QBluetoothSocket s(QBluetoothServiceInfo::RfcommProtocol);
        SocketLog log(s);
        s.connectToService(remote, quint16(1));
        CHECK(s.state() == QBluetoothSocket::SocketState::ConnectingState && log.errors.isEmpty());
        // A second attempt while the first is on its way is refused.
        s.connectToService(remote, quint16(2));
        CHECK(log.errors == QList<QBluetoothSocket::SocketError>{QBluetoothSocket::SocketError::OperationError});
        CHECK(waitFor([&] { return log.errors.size() == 2; }));
        CHECK(log.errors.last() == QBluetoothSocket::SocketError::NetworkError);
        CHECK(s.state() == QBluetoothSocket::SocketState::UnconnectedState && !s.isOpen());
        CHECK(log.states == QList<QBluetoothSocket::SocketState>({QBluetoothSocket::SocketState::ConnectingState,
                                                                  QBluetoothSocket::SocketState::UnconnectedState}));
        CHECK(log.connected == 0 && log.disconnected == 0);
    }
    {
        // With a UUID, the service is looked up first, and that fails.
        QBluetoothSocket s;
        SocketLog log(s);
        s.connectToService(remote, QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::SerialPort));
        CHECK(s.state() == QBluetoothSocket::SocketState::ServiceLookupState);
        CHECK(waitFor([&] { return !log.errors.isEmpty(); }));
        CHECK(log.errors == QList<QBluetoothSocket::SocketError>{QBluetoothSocket::SocketError::NetworkError});
        CHECK(s.state() == QBluetoothSocket::SocketState::UnconnectedState);
    }
    {
        // A record with a channel: the socket takes its protocol.
        QBluetoothSocket s;
        SocketLog log(s);
        QBluetoothServiceInfo info = sppRecord(4);
        info.setDevice(QBluetoothDeviceInfo(remote, QString(), 0));
        s.connectToService(info);
        CHECK(s.socketType() == QBluetoothServiceInfo::RfcommProtocol);
        CHECK(waitFor([&] { return !log.errors.isEmpty(); }));
        CHECK(log.errors.value(0) == QBluetoothSocket::SocketError::NetworkError);

        // Closed while connecting: the attempt is given up without an error.
        log.errors.clear();
        s.connectToService(info);
        s.abort();
        QTest::qWait(20);
        CHECK(log.errors.isEmpty() && s.state() == QBluetoothSocket::SocketState::UnconnectedState);
    }
    {
        QBluetoothSocket s(QBluetoothServiceInfo::L2capProtocol);
        SocketLog log(s);
        s.connectToService(sppRecord(4)); // RFCOMM
        CHECK(log.errors ==
              QList<QBluetoothSocket::SocketError>{QBluetoothSocket::SocketError::UnsupportedProtocolError});
        QBluetoothSocket unknown;
        SocketLog unknownLog(unknown);
        unknown.connectToService(remote, quint16(3));
        CHECK(unknownLog.errors ==
              QList<QBluetoothSocket::SocketError>{QBluetoothSocket::SocketError::UnsupportedProtocolError});
        QBluetoothServiceInfo nothing;
        nothing.setServiceName(QStringLiteral("no channel, no UUID"));
        unknown.connectToService(nothing);
        CHECK(unknownLog.errors.last() == QBluetoothSocket::SocketError::ServiceNotFoundError);
        CHECK(unknown.state() == QBluetoothSocket::SocketState::UnconnectedState);
    }
    {
        QBluetoothServer server(QBluetoothServiceInfo::RfcommProtocol);
        QList<QBluetoothServer::Error> errors;
        QObject::connect(&server, &QBluetoothServer::errorOccurred, &server,
                         [&](QBluetoothServer::Error e) { errors.append(e); });
        CHECK(server.serverType() == QBluetoothServiceInfo::RfcommProtocol && server.maxPendingConnections() == 1);
        CHECK(!server.listen());
        CHECK(!server.isListening() && server.serverPort() == 0 && server.serverAddress().isNull());
        CHECK(errors == QList<QBluetoothServer::Error>{QBluetoothServer::UnsupportedProtocolError});
        CHECK(server.error() == QBluetoothServer::UnsupportedProtocolError);
        CHECK(!server.listen(QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::SerialPort), QStringLiteral("x"))
                   .isValid());
        CHECK(!server.hasPendingConnections() && server.nextPendingConnection() == nullptr);
        server.setMaxPendingConnections(3);
        CHECK(server.maxPendingConnections() == 3);
        server.setSecurityFlags(QBluetooth::Security::Secure);
        CHECK(server.securityFlags() == QBluetooth::SecurityFlags(QBluetooth::Security::Secure));
        server.close();
        QBluetoothServer none(QBluetoothServiceInfo::UnknownProtocol);
        CHECK(!none.listen() && none.error() == QBluetoothServer::UnsupportedProtocolError);
    }
}

#ifdef NT_DBUS_DAEMON
struct Bus {
    QProcess daemon;
    QTemporaryDir dir;

    QString start() {
        if (!dir.isValid())
            return QString();
        const QString config = dir.path() + "/bus.conf";
        QFile f(config);
        if (!f.open(QIODevice::WriteOnly))
            return QString();
        f.write(QStringLiteral("<busconfig><type>session</type><listen>unix:dir=%1</listen>"
                               "<auth>EXTERNAL</auth><policy context=\"default\">"
                               "<allow send_destination=\"*\" eavesdrop=\"true\"/><allow eavesdrop=\"true\"/>"
                               "<allow own=\"*\"/></policy></busconfig>")
                    .arg(dir.path())
                    .toUtf8());
        f.close();
        daemon.start(QStringLiteral(NT_DBUS_DAEMON), {QStringLiteral("--config-file=") + config,
                                                      QStringLiteral("--nofork"), QStringLiteral("--print-address=1")});
        if (!daemon.waitForStarted(5000))
            return QString();
        while (!daemon.canReadLine())
            if (!daemon.waitForReadyRead(5000))
                return QString();
        return QString::fromUtf8(daemon.readLine().trimmed());
    }
    ~Bus() {
        if (daemon.state() != QProcess::NotRunning) {
            daemon.kill();
            daemon.waitForFinished(5000);
        }
    }
};

// A stand-in for BlueZ: the object manager at "/" and the profile manager at /org/bluez. It lives in a thread of its
// own, since registerService() blocks the main thread until the answer comes.
class FakeBluez : public QDBusVirtualObject {
public:
    explicit FakeBluez(const QDBusConnection &connection) : bus(connection) {}

    QString introspect(const QString &) const override { return QString(); }

    bool handleMessage(const QDBusMessage &message, const QDBusConnection &) override {
        const QString member = message.member();
        const QVariantList args = message.arguments();
        QMutexLocker locker(&mutex);
        if (member == QLatin1String("GetManagedObjects"))
            return bus.send(message.createReply(QVariant::fromValue(NtBluez::ManagedObjects())));
        if (message.path() == QLatin1String("/org/bluez") && member == QLatin1String("RegisterProfile")) {
            client = message.service();
            signature = message.signature();
            registered.append(args.value(0).value<QDBusObjectPath>().path());
            uuid = args.value(1).toString();
            options = qdbus_cast<QVariantMap>(args.value(2));
            if (reject)
                return bus.send(message.createErrorReply(QStringLiteral("org.bluez.Error.AlreadyExists"),
                                                         QStringLiteral("Already Exists")));
            return bus.send(message.createReply());
        }
        if (message.path() == QLatin1String("/org/bluez") && member == QLatin1String("UnregisterProfile")) {
            unregistered.append(args.value(0).value<QDBusObjectPath>().path());
            return bus.send(message.createReply());
        }
        return bus.send(message.createErrorReply(QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod"), member));
    }

    template <typename T> T get(T FakeBluez::*field) {
        QMutexLocker locker(&mutex);
        return this->*field;
    }

    QDBusConnection bus;
    QMutex mutex;
    bool reject = false;
    QString client, signature, uuid;
    QStringList registered, unregistered;
    QVariantMap options;
};

static QDBusMessage callProfile(FakeBluez &bluez, const QString &path, const char *method, const QVariantList &args) {
    QDBusMessage call = QDBusMessage::createMethodCall(bluez.get(&FakeBluez::client), path,
                                                       QStringLiteral("org.bluez.Profile1"), QLatin1String(method));
    call.setArguments(args);
    QDBusPendingCall pending = bluez.bus.asyncCall(call, 5000);
    waitFor([&] { return pending.isFinished(); });
    return pending.reply();
}

static void testRegisterService(FakeBluez &bluez) {
    QBluetoothServiceInfo info = sppRecord(5);
    info.setServiceUuid(QBluetoothUuid(QStringLiteral("e8e10f95-1a70-4b27-9ccf-02010264e9c8")));
    CHECK(!info.isRegistered());
    CHECK(info.registerService());
    CHECK(info.isRegistered());
    const QBluetoothServiceInfo copy = info;
    CHECK(copy.isRegistered());
    const QString path = bluez.get(&FakeBluez::registered).value(0);
    CHECK(path.startsWith(QStringLiteral("/org/qtproject/nt/bluetooth/profile")));
    CHECK(bluez.get(&FakeBluez::signature) == QStringLiteral("osa{sv}"));
    CHECK(bluez.get(&FakeBluez::uuid) == QStringLiteral("e8e10f95-1a70-4b27-9ccf-02010264e9c8"));
    const QVariantMap options = bluez.get(&FakeBluez::options);
    CHECK(options.value(QStringLiteral("ServiceRecord")).toString() == NtSdp::recordXml(info));
    CHECK(options.value(QStringLiteral("Role")).toString() == QStringLiteral("server"));
    CHECK(options.value(QStringLiteral("RequireAuthentication")).userType() == QMetaType::Bool &&
          !options.value(QStringLiteral("RequireAuthentication")).toBool());
    CHECK(options.value(QStringLiteral("RequireAuthorization")).userType() == QMetaType::Bool &&
          !options.value(QStringLiteral("RequireAuthorization")).toBool());
    CHECK(options.value(QStringLiteral("Name")).toString() == info.serviceName());

    // The profile answers BlueZ; a descriptor that it is handed is closed.
    CHECK(callProfile(bluez, path, "Release", {}).type() == QDBusMessage::ReplyMessage);
    CHECK(callProfile(bluez, path, "Cancel", {}).type() == QDBusMessage::ReplyMessage);
    CHECK(callProfile(bluez, path, "RequestDisconnection",
                      {QVariant::fromValue(QDBusObjectPath("/org/bluez/hci0/dev_00_11_22_33_44_55"))})
              .type() == QDBusMessage::ReplyMessage);
    CHECK(callProfile(bluez, path, "Bogus", {}).type() == QDBusMessage::ErrorMessage);
    int sv[2];
    CHECK(::socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
    {
        const QDBusMessage reply =
            callProfile(bluez, path, "NewConnection",
                        {QVariant::fromValue(QDBusObjectPath("/org/bluez/hci0/dev_00_11_22_33_44_55")),
                         QVariant::fromValue(QDBusUnixFileDescriptor(sv[0])), QVariant(QVariantMap())});
        CHECK(reply.type() == QDBusMessage::ReplyMessage);
    }
    ::close(sv[0]);
    // Every copy of the descriptor is closed: the other end reads the end of the stream.
    CHECK(waitFor([&] {
        char c;
        return ::recv(sv[1], &c, 1, MSG_DONTWAIT) == 0;
    }));
    ::close(sv[1]);

    // Registered again: the old profile goes, a new one comes.
    CHECK(info.registerService());
    CHECK(bluez.get(&FakeBluez::unregistered) == QStringList{path});
    const QString second = bluez.get(&FakeBluez::registered).value(1);
    CHECK(!second.isEmpty() && second != path);
    CHECK(!copy.isRegistered()); // it shares the old registration
    QBluetoothServiceInfo copy2 = info;
    CHECK(callProfile(bluez, path, "Release", {}).type() == QDBusMessage::ErrorMessage);

    // Unregistered through a copy: every copy sees it.
    CHECK(copy2.unregisterService());
    CHECK(!copy2.isRegistered() && !info.isRegistered());
    CHECK(bluez.get(&FakeBluez::unregistered) == QStringList({path, second}));
    CHECK(!info.unregisterService());
    CHECK(waitFor([&] { return callProfile(bluez, second, "Release", {}).type() == QDBusMessage::ErrorMessage; }));

    // A service class is enough.
    QBluetoothServiceInfo classOnly = sppRecord(6);
    CHECK(classOnly.registerService());
    CHECK(bluez.get(&FakeBluez::uuid) == QStringLiteral("00001101-0000-1000-8000-00805f9b34fb"));
    CHECK(classOnly.unregisterService());

    // BlueZ refuses: nothing stays registered.
    {
        QMutexLocker locker(&bluez.mutex);
        bluez.reject = true;
    }
    QBluetoothServiceInfo refused = sppRecord(7);
    CHECK(!refused.registerService());
    CHECK(!refused.isRegistered());
    const QString refusedPath = bluez.get(&FakeBluez::registered).last();
    CHECK(waitFor([&] { return callProfile(bluez, refusedPath, "Release", {}).type() == QDBusMessage::ErrorMessage; }));
    {
        QMutexLocker locker(&bluez.mutex);
        bluez.reject = false;
    }

    // Nothing to register it by.
    QBluetoothServiceInfo anonymous;
    anonymous.setServiceName(QStringLiteral("anonymous"));
    CHECK(!anonymous.registerService());
}
#endif

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
#ifdef NT_DBUS_DAEMON
    // Nt Bluetooth talks to BlueZ on the system bus, which is this private one from here on, before anything uses it.
    Bus bus;
    const QString address = bus.start();
    if (!address.isEmpty())
        qputenv("DBUS_SYSTEM_BUS_ADDRESS", address.toUtf8());
#endif
    testDataElements();
    testAttributeLists();
    testRequest();
    testResponses();
    testRecordXml();
    testNativeHelpers();
    testSocketPair();
    if (haveBluetoothSockets())
        std::printf("SKIP the tests of sockets without Bluetooth: this kernel has Bluetooth sockets\n");
    else
        testWithoutBluetooth();
#ifdef NT_DBUS_DAEMON
    if (address.isEmpty()) {
        std::printf("SKIP the registration tests: they need dbus-daemon\n");
    } else {
        NtBluez::registerTypes();
        // Without BlueZ on the bus, registering fails cleanly.
        QBluetoothServiceInfo early = sppRecord(5);
        CHECK(!early.registerService() && !early.isRegistered());

        QThread thread;
        thread.start();
        FakeBluez bluez(QDBusConnection::connectToBus(address, QStringLiteral("bluez")));
        bluez.moveToThread(&thread);
        CHECK(bluez.bus.registerVirtualObject(QStringLiteral("/"), &bluez, QDBusConnection::SubPath));
        CHECK(bluez.bus.registerService(QLatin1String(NtBluez::service)));
        if (g_failures == 0)
            testRegisterService(bluez);
        bluez.bus.unregisterObject(QStringLiteral("/"));
        thread.quit();
        thread.wait();
    }
#else
    std::printf("SKIP the registration tests: built without dbus-daemon\n");
#endif
    if (g_failures == 0)
        std::printf("All Nt Bluetooth classic tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
