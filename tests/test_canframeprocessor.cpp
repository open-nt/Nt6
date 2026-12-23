// MIT License - see LICENSE
//
// Nt SerialBus: QCanSignalDescription, QCanMessageDescription and QCanFrameProcessor (bit layouts, conversions,
// multiplexing, errors), and QCanDbcFileParser on DBC text, checked against frames that a virtual CAN bus carries.
#include <QtCore>
#include <QtSerialBus>

#include <cmath>
#include <cstdio>
#include <memory>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

QCanSignalDescription makeSignal(const QString &name, quint16 start, quint16 length, QSysInfo::Endian endian,
                                 QtCanBus::DataFormat format = QtCanBus::DataFormat::UnsignedInteger) {
    QCanSignalDescription s;
    s.setName(name);
    s.setStartBit(start);
    s.setBitLength(length);
    s.setDataEndian(endian);
    s.setDataFormat(format);
    return s;
}

QCanUniqueIdDescription frameIdDescription() {
    QCanUniqueIdDescription id;
    id.setSource(QtCanBus::DataSource::FrameId);
    id.setStartBit(0);
    id.setBitLength(29);
    id.setEndian(QSysInfo::LittleEndian);
    return id;
}

QCanMessageDescription makeMessage(quint32 id, quint8 size, const QList<QCanSignalDescription> &list) {
    QCanMessageDescription m;
    m.setUniqueId(QtCanBus::UniqueId{id});
    m.setName(QStringLiteral("M%1").arg(id, 0, 16));
    m.setSize(size);
    m.setSignalDescriptions(list);
    return m;
}

void testDescriptions() {
    QCanSignalDescription s;
    CHECK(!s.isValid());
    CHECK(s.dataEndian() == QSysInfo::BigEndian);
    CHECK(s.dataSource() == QtCanBus::DataSource::Payload);
    CHECK(qIsNaN(s.factor()) && qIsNaN(s.offset()) && qIsNaN(s.scaling()));
    CHECK(qIsNaN(s.minimum()) && qIsNaN(s.maximum()));
    s.setName(QStringLiteral("x"));
    s.setBitLength(65);
    CHECK(!s.isValid());
    s.setBitLength(64);
    CHECK(s.isValid());
    s.setDataFormat(QtCanBus::DataFormat::Float);
    CHECK(!s.isValid());
    s.setBitLength(32);
    CHECK(s.isValid());
    s.setDataFormat(QtCanBus::DataFormat::AsciiString);
    s.setBitLength(12);
    CHECK(!s.isValid());
    s.setBitLength(16);
    CHECK(s.isValid());
    s.setFactor(0);
    CHECK(qIsNaN(s.factor()));
    s.setScaling(0.0);
    CHECK(qIsNaN(s.scaling()));
    s.setMultiplexState(QtCanBus::MultiplexState::MultiplexedSignal);
    CHECK(!s.isValid()); // a multiplexed signal names its switch
    s.addMultiplexSignal(QStringLiteral("sw"), 3);
    CHECK(s.isValid());
    CHECK(s.multiplexSignals().value(QStringLiteral("sw")).size() == 1);
    s.clearMultiplexSignals();
    CHECK(s.multiplexSignals().isEmpty());

    // Copies are independent.
    QCanSignalDescription copy = s;
    copy.setName(QStringLiteral("y"));
    CHECK(s.name() == QStringLiteral("x"));

    QCanMessageDescription m;
    CHECK(!m.isValid());
    m.addSignalDescription(makeSignal(QStringLiteral("a"), 0, 8, QSysInfo::LittleEndian));
    m.addSignalDescription(makeSignal(QStringLiteral("a"), 8, 8, QSysInfo::LittleEndian)); // replaces
    CHECK(m.isValid() && m.signalDescriptions().size() == 1);
    CHECK(m.signalDescriptionForName(QStringLiteral("a")).startBit() == 8);
    CHECK(!m.signalDescriptionForName(QStringLiteral("b")).isValid());

    QCanUniqueIdDescription id;
    CHECK(!id.isValid() && id.source() == QtCanBus::DataSource::FrameId && id.endian() == QSysInfo::LittleEndian);
    id.setBitLength(33);
    CHECK(!id.isValid());
    id.setBitLength(32);
    CHECK(id.isValid());
}

void testLayouts() {
    QCanFrameProcessor p;
    p.setUniqueIdDescription(frameIdDescription());
    // Two 12-bit values in three bytes, little endian at 0 and 12, big endian at 7 and 11.
    p.setMessageDescriptions({makeMessage(0x100, 3,
                                          {makeSignal(QStringLiteral("A"), 0, 12, QSysInfo::LittleEndian),
                                           makeSignal(QStringLiteral("B"), 12, 12, QSysInfo::LittleEndian)}),
                              makeMessage(0x101, 3,
                                          {makeSignal(QStringLiteral("A"), 7, 12, QSysInfo::BigEndian),
                                           makeSignal(QStringLiteral("B"), 11, 12, QSysInfo::BigEndian)})});
    const QVariantMap values{{QStringLiteral("A"), 0xABC}, {QStringLiteral("B"), 0x123}};
    QCanBusFrame le = p.prepareFrame(QtCanBus::UniqueId{0x100}, values);
    CHECK(p.error() == QCanFrameProcessor::Error::None);
    CHECK(le.frameId() == 0x100 && le.payload() == QByteArray::fromHex("bc3a12"));
    QCanBusFrame be = p.prepareFrame(QtCanBus::UniqueId{0x101}, values);
    CHECK(be.payload() == QByteArray::fromHex("abc123"));

    for (const QCanBusFrame &frame : {le, be}) {
        const QCanFrameProcessor::ParseResult r = p.parseFrame(frame);
        CHECK(p.error() == QCanFrameProcessor::Error::None && p.warnings().isEmpty());
        CHECK(r.uniqueId == QtCanBus::UniqueId{frame.frameId()});
        CHECK(r.signalValues.value(QStringLiteral("A")).toULongLong() == 0xABC);
        CHECK(r.signalValues.value(QStringLiteral("B")).toULongLong() == 0x123);
        CHECK(r.signalValues.value(QStringLiteral("A")).typeId() == QMetaType::ULongLong);
    }
    CHECK(p.messageDescriptions().size() == 2);
}

void testFormats() {
    QCanFrameProcessor p;
    p.setUniqueIdDescription(frameIdDescription());
    QCanSignalDescription temp =
        makeSignal(QStringLiteral("Temp"), 0, 8, QSysInfo::LittleEndian, QtCanBus::DataFormat::SignedInteger);
    temp.setFactor(0.5);
    temp.setOffset(-10);
    QCanSignalDescription count =
        makeSignal(QStringLiteral("Count"), 8, 8, QSysInfo::LittleEndian, QtCanBus::DataFormat::SignedInteger);
    QCanSignalDescription speed = makeSignal(QStringLiteral("Speed"), 16, 16, QSysInfo::LittleEndian);
    speed.setScaling(2.0);
    QCanSignalDescription f =
        makeSignal(QStringLiteral("F"), 32, 32, QSysInfo::LittleEndian, QtCanBus::DataFormat::Float);
    QCanSignalDescription d =
        makeSignal(QStringLiteral("D"), 0, 64, QSysInfo::LittleEndian, QtCanBus::DataFormat::Double);
    QCanSignalDescription text =
        makeSignal(QStringLiteral("Text"), 64, 32, QSysInfo::LittleEndian, QtCanBus::DataFormat::AsciiString);
    QCanSignalDescription bigFloat =
        makeSignal(QStringLiteral("BF"), 7, 32, QSysInfo::BigEndian, QtCanBus::DataFormat::Float);
    p.setMessageDescriptions({makeMessage(0x200, 8, {temp, count, speed, f}), makeMessage(0x201, 12, {d, text}),
                              makeMessage(0x202, 4, {bigFloat})});

    QCanBusFrame frame = p.prepareFrame(QtCanBus::UniqueId{0x200}, {{QStringLiteral("Temp"), 21.5},
                                                                    {QStringLiteral("Count"), -3},
                                                                    {QStringLiteral("Speed"), 100},
                                                                    {QStringLiteral("F"), 1.5}});
    CHECK(p.error() == QCanFrameProcessor::Error::None && p.warnings().isEmpty());
    // Temp: (21.5 + 10) / 0.5 = 63 = 0x3f; Count: -3 = 0xfd; Speed: 100 / 2 = 50 = 0x0032; F: 1.5f = 0x3fc00000.
    CHECK(frame.payload() == QByteArray::fromHex("3ffd32000000c03f"));
    QCanFrameProcessor::ParseResult r = p.parseFrame(frame);
    CHECK(qFuzzyCompare(r.signalValues.value(QStringLiteral("Temp")).toDouble(), 21.5));
    CHECK(r.signalValues.value(QStringLiteral("Count")).toLongLong() == -3);
    CHECK(r.signalValues.value(QStringLiteral("Count")).typeId() == QMetaType::LongLong);
    CHECK(qFuzzyCompare(r.signalValues.value(QStringLiteral("Speed")).toDouble(), 100.0));
    CHECK(r.signalValues.value(QStringLiteral("F")).toFloat() == 1.5f);

    // A value that does not fit is clamped, with a warning; an unknown name is a warning.
    frame = p.prepareFrame(QtCanBus::UniqueId{0x200}, {{QStringLiteral("Count"), 500}, {QStringLiteral("Nope"), 1}});
    CHECK(p.error() == QCanFrameProcessor::Error::None && p.warnings().size() == 2);
    CHECK(static_cast<quint8>(frame.payload().at(1)) == 0x7f);

    frame = p.prepareFrame(QtCanBus::UniqueId{0x201},
                           {{QStringLiteral("D"), -2.25}, {QStringLiteral("Text"), QByteArray("Nt")}});
    CHECK(frame.hasFlexibleDataRateFormat() && frame.payload().size() == 12);
    CHECK(frame.payload().mid(8) == QByteArray("Nt\0\0", 4));
    r = p.parseFrame(frame);
    CHECK(r.signalValues.value(QStringLiteral("D")).toDouble() == -2.25);
    CHECK(r.signalValues.value(QStringLiteral("Text")).toByteArray() == QByteArray("Nt\0\0", 4));

    frame = p.prepareFrame(QtCanBus::UniqueId{0x202}, {{QStringLiteral("BF"), 1.5}});
    CHECK(frame.payload() == QByteArray::fromHex("3fc00000"));
    CHECK(p.parseFrame(frame).signalValues.value(QStringLiteral("BF")).toFloat() == 1.5f);
}

void testMultiplexing() {
    QCanSignalDescription mode = makeSignal(QStringLiteral("Mode"), 0, 8, QSysInfo::LittleEndian);
    mode.setMultiplexState(QtCanBus::MultiplexState::MultiplexorSwitch);
    QCanSignalDescription temp = makeSignal(QStringLiteral("Temp"), 8, 16, QSysInfo::LittleEndian);
    temp.setMultiplexState(QtCanBus::MultiplexState::MultiplexedSignal);
    temp.addMultiplexSignal(QStringLiteral("Mode"), 1);
    QCanSignalDescription sub = makeSignal(QStringLiteral("Sub"), 8, 8, QSysInfo::LittleEndian);
    sub.setMultiplexState(QtCanBus::MultiplexState::SwitchAndSignal);
    sub.addMultiplexSignal(QStringLiteral("Mode"), QCanSignalDescription::MultiplexValues{{QVariant(2), QVariant(4)}});
    QCanSignalDescription deep = makeSignal(QStringLiteral("Deep"), 16, 8, QSysInfo::LittleEndian);
    deep.setMultiplexState(QtCanBus::MultiplexState::MultiplexedSignal);
    deep.addMultiplexSignal(QStringLiteral("Sub"), 7);

    QCanFrameProcessor p;
    p.setUniqueIdDescription(frameIdDescription());
    // The nested signal comes first, so that it must wait for its switch.
    p.setMessageDescriptions({makeMessage(0x300, 4, {deep, temp, sub, mode})});

    QCanBusFrame frame =
        p.prepareFrame(QtCanBus::UniqueId{0x300}, {{QStringLiteral("Mode"), 1}, {QStringLiteral("Temp"), 0x1234}});
    CHECK(frame.payload() == QByteArray::fromHex("01341200"));
    QCanFrameProcessor::ParseResult r = p.parseFrame(frame);
    CHECK(r.signalValues.size() == 2 && r.signalValues.value(QStringLiteral("Temp")).toUInt() == 0x1234);

    frame = p.prepareFrame(QtCanBus::UniqueId{0x300},
                           {{QStringLiteral("Mode"), 3}, {QStringLiteral("Sub"), 7}, {QStringLiteral("Deep"), 9}});
    CHECK(frame.payload() == QByteArray::fromHex("03070900"));
    r = p.parseFrame(frame);
    CHECK(r.signalValues.size() == 3 && r.signalValues.value(QStringLiteral("Deep")).toUInt() == 9);
    CHECK(!r.signalValues.contains(QStringLiteral("Temp")));

    // A multiplexed value whose switch does not select it is left out, with a warning.
    frame = p.prepareFrame(QtCanBus::UniqueId{0x300}, {{QStringLiteral("Mode"), 1}, {QStringLiteral("Sub"), 7}});
    CHECK(p.warnings().size() == 1 && frame.payload() == QByteArray::fromHex("01000000"));
}

void testErrors() {
    QCanFrameProcessor p;
    QCanBusFrame frame(0x123, QByteArray(8, '\0'));
    p.parseFrame(frame);
    CHECK(p.error() == QCanFrameProcessor::Error::Decoding); // no unique identifier description
    p.setUniqueIdDescription(frameIdDescription());
    QCanFrameProcessor::ParseResult r = p.parseFrame(frame);
    CHECK(p.error() == QCanFrameProcessor::Error::Decoding && r.signalValues.isEmpty() && !p.errorString().isEmpty());
    CHECK(!p.prepareFrame(QtCanBus::UniqueId{0x123}, {}).isValid());
    CHECK(p.error() == QCanFrameProcessor::Error::Encoding);

    QCanBusFrame remote(QCanBusFrame::RemoteRequestFrame);
    remote.setFrameId(0x123);
    p.parseFrame(remote);
    CHECK(p.error() == QCanFrameProcessor::Error::UnsupportedFrameFormat);
    QCanBusFrame bad(0x123, QByteArray(9, '\0'));
    p.parseFrame(bad);
    CHECK(p.error() == QCanFrameProcessor::Error::InvalidFrame);

    // A signal past the end of a short payload is a warning; the others are decoded.
    p.setMessageDescriptions({makeMessage(0x123, 8,
                                          {makeSignal(QStringLiteral("a"), 0, 8, QSysInfo::LittleEndian),
                                           makeSignal(QStringLiteral("b"), 56, 8, QSysInfo::LittleEndian)})});
    r = p.parseFrame(QCanBusFrame(0x123, QByteArray::fromHex("05")));
    CHECK(p.error() == QCanFrameProcessor::Error::None && p.warnings().size() == 2);
    CHECK(r.signalValues.size() == 1 && r.signalValues.value(QStringLiteral("a")).toUInt() == 5);

    // A unique identifier in the payload.
    QCanUniqueIdDescription inPayload;
    inPayload.setSource(QtCanBus::DataSource::Payload);
    inPayload.setStartBit(0);
    inPayload.setBitLength(8);
    p.setUniqueIdDescription(inPayload);
    p.setMessageDescriptions({makeMessage(0x42, 2, {makeSignal(QStringLiteral("v"), 8, 8, QSysInfo::LittleEndian)})});
    frame = p.prepareFrame(QtCanBus::UniqueId{0x42}, {{QStringLiteral("v"), 9}});
    CHECK(frame.frameId() == 0 && frame.payload() == QByteArray::fromHex("4209"));
    r = p.parseFrame(QCanBusFrame(0x7ff, QByteArray::fromHex("4211")));
    CHECK(r.uniqueId == QtCanBus::UniqueId{0x42} && r.signalValues.value(QStringLiteral("v")).toUInt() == 0x11);
    p.clearMessageDescriptions();
    CHECK(p.messageDescriptions().isEmpty());
}

const char *const kDbc = R"(VERSION "1.0"

NS_ :
    NS_DESC_
    CM_
    BA_DEF_
    VAL_

BS_:

BU_: ECU Gateway Dash

BO_ 291 Engine: 8 ECU
 SG_ Rpm : 0|16@1+ (0.25,0) [0|16383.75] "rpm" Dash,Gateway
 SG_ Coolant : 16|8@1- (1,-40) [-40|215] "degC" Dash
 SG_ Gear : 31|4@0+ (1,0) [0|0] "" Dash

BO_ 2566844926 Extended: 8 Gateway
 SG_ Mode M : 0|8@1+ (1,0) [0|0] "" Dash
 SG_ Volts m1 : 8|16@1+ (0.01,0) [0|0] "V" Dash
 SG_ Amps m2 : 8|16@1- (0.1,0) [0|0] "A" Dash
 SG_ Ratio : 32|32@1- (1,0) [0|0] "" Dash
 SG_ Broken : 40 8@1+ (1,0) [0|0] "" Dash

BO_ 600 Muxed: 4 ECU
 SG_ Sel M : 0|8@1+ (1,0) [0|0] "" Dash
 SG_ Range m0 : 8|8@1+ (1,0) [0|0] "" Dash

BO_ 3221225472 VECTOR__INDEPENDENT_SIG_MSG: 0 Vector__XXX
 SG_ Orphan : 0|8@1+ (1,0) [0|0] "" Vector__XXX

CM_ BO_ 291 "Engine data,
sent every 10 ms";
CM_ SG_ 291 Rpm "Crankshaft speed";
CM_ BU_ ECU "The engine controller";
BA_DEF_ BO_ "GenMsgCycleTime" INT 0 10000;
VAL_ 291 Gear 0 "Neutral" 1 "First" 2 "Second" ;
SIG_VALTYPE_ 2566844926 Ratio : 1;
SG_MUL_VAL_ 600 Range Sel 2-4, 8-8;
)";

void testDbc() {
    QCanDbcFileParser parser;
    CHECK(parser.parseData(QString::fromUtf8(kDbc)));
    CHECK(parser.error() == QCanDbcFileParser::Error::None);
    const QList<QCanMessageDescription> messages = parser.messageDescriptions();
    CHECK(messages.size() == 3);
    CHECK(parser.warnings().size() == 1); // the malformed signal Broken
    if (messages.size() != 3)
        return;

    const QCanMessageDescription &engine = messages[0];
    CHECK(engine.uniqueId() == QtCanBus::UniqueId{291} && engine.name() == QStringLiteral("Engine"));
    CHECK(engine.size() == 8 && engine.transmitter() == QStringLiteral("ECU"));
    CHECK(engine.comment() == QStringLiteral("Engine data,\nsent every 10 ms"));
    CHECK(engine.signalDescriptions().size() == 3);
    const QCanSignalDescription rpm = engine.signalDescriptionForName(QStringLiteral("Rpm"));
    CHECK(rpm.dataEndian() == QSysInfo::LittleEndian && rpm.dataFormat() == QtCanBus::DataFormat::UnsignedInteger);
    CHECK(rpm.factor() == 0.25 && rpm.offset() == 0.0 && rpm.maximum() == 16383.75);
    CHECK(rpm.physicalUnit() == QStringLiteral("rpm") && rpm.receiver() == QStringLiteral("Dash,Gateway"));
    CHECK(rpm.comment() == QStringLiteral("Crankshaft speed"));
    const QCanSignalDescription coolant = engine.signalDescriptionForName(QStringLiteral("Coolant"));
    CHECK(coolant.dataFormat() == QtCanBus::DataFormat::SignedInteger && coolant.offset() == -40);
    const QCanSignalDescription gear = engine.signalDescriptionForName(QStringLiteral("Gear"));
    CHECK(gear.dataEndian() == QSysInfo::BigEndian && qIsNaN(gear.minimum()));

    const QCanMessageDescription &extended = messages[1];
    CHECK(extended.uniqueId() == QtCanBus::UniqueId{2566844926u & 0x1fffffffu});
    CHECK(extended.signalDescriptions().size() == 4);
    const QCanSignalDescription volts = extended.signalDescriptionForName(QStringLiteral("Volts"));
    CHECK(volts.multiplexState() == QtCanBus::MultiplexState::MultiplexedSignal);
    CHECK(volts.multiplexSignals().value(QStringLiteral("Mode")).value(0).minimum.toInt() == 1);
    CHECK(extended.signalDescriptionForName(QStringLiteral("Ratio")).dataFormat() == QtCanBus::DataFormat::Float);

    const QCanSignalDescription range = messages[2].signalDescriptionForName(QStringLiteral("Range"));
    CHECK(range.multiplexSignals().value(QStringLiteral("Sel")).size() == 2);

    const QCanDbcFileParser::MessageValueDescriptions texts = parser.messageValueDescriptions();
    CHECK(texts.value(QtCanBus::UniqueId{291}).value(QStringLiteral("Gear")).value(1) == QStringLiteral("First"));

    // Through a virtual bus: encode, send, receive, decode.
    QCanFrameProcessor processor;
    processor.setUniqueIdDescription(QCanDbcFileParser::uniqueIdDescription());
    processor.setMessageDescriptions(messages);
    QString error;
    std::unique_ptr<QCanBusDevice> a(
        QCanBus::instance()->createDevice(QStringLiteral("virtualcan"), QStringLiteral("dbc"), &error));
    std::unique_ptr<QCanBusDevice> b(
        QCanBus::instance()->createDevice(QStringLiteral("virtualcan"), QStringLiteral("dbc"), &error));
    CHECK(a && b && a->connectDevice() && b->connectDevice());
    if (!a || !b)
        return;
    const QCanBusFrame sent = processor.prepareFrame(
        QtCanBus::UniqueId{291},
        {{QStringLiteral("Rpm"), 3000.5}, {QStringLiteral("Coolant"), 60}, {QStringLiteral("Gear"), 2}});
    CHECK(processor.error() == QCanFrameProcessor::Error::None);
    CHECK(a->writeFrame(sent));
    QEventLoop loop;
    QObject::connect(b.get(), &QCanBusDevice::framesReceived, &loop, &QEventLoop::quit);
    QTimer::singleShot(2000, &loop, &QEventLoop::quit);
    loop.exec();
    CHECK(b->framesAvailable() == 1);
    const QCanFrameProcessor::ParseResult r = processor.parseFrame(b->readFrame());
    CHECK(r.uniqueId == QtCanBus::UniqueId{291});
    CHECK(r.signalValues.value(QStringLiteral("Rpm")).toDouble() == 3000.5);
    CHECK(r.signalValues.value(QStringLiteral("Coolant")).toDouble() == 60.0);
    CHECK(r.signalValues.value(QStringLiteral("Gear")).toDouble() == 2.0);

    // The extended message keeps the 29-bit identifier and the extended format.
    const QCanBusFrame ext =
        processor.prepareFrame(extended.uniqueId(), {{QStringLiteral("Mode"), 2}, {QStringLiteral("Amps"), -1.5}});
    CHECK(ext.hasExtendedFrameFormat() && ext.frameId() == (2566844926u & 0x1fffffffu));
    const QCanFrameProcessor::ParseResult er = processor.parseFrame(ext);
    CHECK(er.signalValues.value(QStringLiteral("Amps")).toDouble() == -1.5);
    CHECK(!er.signalValues.contains(QStringLiteral("Volts")));

    // An unclosed string fails the parse; a missing file fails reading.
    CHECK(!parser.parseData(u"BO_ 1 A: 8 X\nCM_ BO_ 1 \"never closed;\n"));
    CHECK(parser.error() == QCanDbcFileParser::Error::Parsing && !parser.errorString().isEmpty());
    CHECK(!parser.parse(QStringLiteral("/nonexistent/file.dbc")));
    CHECK(parser.error() == QCanDbcFileParser::Error::FileReading);

    // Files are read from disk too, and several are combined.
    QTemporaryDir dir;
    const QString first = dir.filePath(QStringLiteral("a.dbc"));
    const QString second = dir.filePath(QStringLiteral("b.dbc"));
    QFile fa(first);
    QFile fb(second);
    CHECK(fa.open(QIODevice::WriteOnly) && fb.open(QIODevice::WriteOnly));
    fa.write("BO_ 1 One: 1 X\n SG_ s : 0|8@1+ (1,0) [0|0] \"\" X\n");
    fb.write("BO_ 2 Two: 1 X\n SG_ s : 0|8@1+ (1,0) [0|0] \"\" X\n");
    fa.close();
    fb.close();
    CHECK(parser.parse(QStringList{first, second}));
    CHECK(parser.messageDescriptions().size() == 2);
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    testDescriptions();
    testLayouts();
    testFormats();
    testMultiplexing();
    testErrors();
    testDbc();
    if (g_failures == 0)
        std::printf("All CAN frame processor tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
