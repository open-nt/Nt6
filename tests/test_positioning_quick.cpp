// MIT License - see LICENSE
//
// Tests for the QtPositioning and QtSensors QML modules: the value types (coordinate and the shapes) from scripts,
// in declarations and handed to C++; PositionSource against a source of the test's own, an NMEA log and the
// source named "nmea"; SatelliteSource; Address and Location; and the sensors against a fake backend. The test
// links Nt Positioning, Nt Sensors and Nt Quick only: the QML modules come with them.
#include <QtCore/qelapsedtimer.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qfile.h>
#include <QtCore/qtemporarydir.h>
#include <QtCore/qtimer.h>
#include <QtGui/qguiapplication.h>
#include <QtPositioning/qgeocircle.h>
#include <QtPositioning/qgeopath.h>
#include <QtPositioning/qgeopositioninfosource.h>
#include <QtPositioning/qgeorectangle.h>
#include <QtQml/qqmlcomponent.h>
#include <QtQml/qqmlengine.h>
#include <QtSensors/qaccelerometer.h>
#include <QtSensors/qsensorbackend.h>
#include <QtSensors/qsensormanager.h>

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

void spinEvents(int msecs) {
    QEventLoop loop;
    QTimer::singleShot(msecs, &loop, &QEventLoop::quit);
    loop.exec();
}

template <typename F> bool waitFor(F cond, int timeoutMs = 5000) {
    QElapsedTimer timer;
    timer.start();
    while (!cond() && timer.elapsed() < timeoutMs)
        spinEvents(5);
    return cond();
}

bool near(double a, double b, double tolerance) {
    const bool ok = std::fabs(a - b) <= tolerance;
    if (!ok)
        std::printf("  %.9f is not %.9f\n", a, b);
    return ok;
}

QByteArray nmea(const QByteArray &body) {
    quint8 sum = 0;
    for (char c : body)
        sum ^= static_cast<quint8>(c);
    return '$' + body + '*' + QByteArray::number(sum, 16).toUpper().rightJustified(2, '0') + "\r\n";
}

// One fix: GGA, GSA, RMC and VTG for the same second, and the satellites in view.
QByteArray epoch(int second) {
    const QByteArray t = "1230" + QByteArray::number(second).rightJustified(2, '0') + ".00";
    QByteArray out;
    out += nmea("GNGGA," + t + ",2728.1880,S,15301.5060,E,1,08,1.2,25.5,M,39.0,M,,");
    out += nmea("GPGSV,1,1,03,02,45,120,41,05,30,045,38,12,10,300,25");
    out += nmea("GNGSA,A,3,02,05,,,,,,,,,,,1.9,1.2,1.5,1");
    out += nmea("GNRMC," + t + ",A,2728.1880,S,15301.5060,E,10.0,045.0,221226,1.5,E,A");
    out += nmea("GNVTG,045.0,T,,M,10.0,N,18.52,K,A");
    return out;
}

std::unique_ptr<QObject> create(QQmlEngine &engine, const QByteArray &body, const QByteArray &imports) {
    QQmlComponent component(&engine);
    component.setData(imports + "\nQtObject {\n" + body + "\n}\n", QUrl(QStringLiteral("file:///positioning.qml")));
    std::unique_ptr<QObject> object(component.create());
    if (!object)
        std::printf("  %s\n", component.errorString().toUtf8().constData());
    return object;
}

// A position source that the test drives.
class FakeSource : public QGeoPositionInfoSource {
public:
    explicit FakeSource(QObject *parent) : QGeoPositionInfoSource(parent) { s_last = this; }
    ~FakeSource() override {
        if (s_last == this)
            s_last = nullptr;
    }

    QGeoPositionInfo lastKnownPosition(bool) const override { return m_last; }
    PositioningMethods supportedPositioningMethods() const override { return SatellitePositioningMethods; }
    int minimumUpdateInterval() const override { return 100; }
    Error error() const override { return m_error; }

    void startUpdates() override { running = true; }
    void stopUpdates() override { running = false; }
    void requestUpdate(int timeout) override {
        requested = true;
        requestTimeout = timeout;
    }

    void send(const QGeoPositionInfo &info) {
        m_last = info;
        emit positionUpdated(info);
    }
    void fail(Error error) {
        m_error = error;
        emit errorOccurred(error);
    }

    bool running = false;
    bool requested = false;
    int requestTimeout = -1;
    static inline FakeSource *s_last = nullptr;
    static inline QVariantMap s_parameters;

private:
    QGeoPositionInfo m_last;
    Error m_error = NoError;
};

void testValueTypes() {
    QQmlEngine engine;
    auto object = create(engine, R"(
    property var c: QtPositioning.coordinate(-27.4698, 153.0251, 30)
    property real lat: c.latitude
    property real alt: c.altitude
    property bool valid: c.isValid
    property bool invalid: QtPositioning.coordinate().isValid
    property real distance: QtPositioning.coordinate(0, 0).distanceTo(QtPositioning.coordinate(0, 1))
    property real azimuth: QtPositioning.coordinate(0, 0).azimuthTo(QtPositioning.coordinate(1, 0))
    property real movedLongitude: QtPositioning.coordinate(0, 0).atDistanceAndAzimuth(111319.49, 90).longitude
    property var r: QtPositioning.rectangle(QtPositioning.coordinate(10, 10), QtPositioning.coordinate(0, 20))
    property bool inside: r.contains(QtPositioning.coordinate(5, 15))
    property bool outside: r.contains(QtPositioning.coordinate(15, 15))
    property real rectWidth: r.width
    property real centerLongitude: r.center.longitude
    property int rectType: r.type
    property var circle: QtPositioning.circle(QtPositioning.coordinate(0, 0), 1000)
    property real radius: circle.radius
    property int circleType: circle.type
    property var path: QtPositioning.path([{latitude: 0, longitude: 0}, QtPositioning.coordinate(0, 1)], 5)
    property real pathLength: path.length()
    property int pathSize: path.size()
    property real pathWidth: path.width
    property var polygon: QtPositioning.polygon([QtPositioning.coordinate(0, 0), QtPositioning.coordinate(0, 10),
                                                 QtPositioning.coordinate(10, 10), QtPositioning.coordinate(10, 0)])
    property bool inPolygon: polygon.contains(QtPositioning.coordinate(5, 5))
    property real boxWidth: polygon.boundingGeoRectangle().width
    property var asRectangle: QtPositioning.shapeToRectangle(r)
    property bool rectangleValid: asRectangle.isValid && asRectangle.width === 10
    property bool circleAsRectangle: QtPositioning.shapeToRectangle(circle).isValid
    property var mercator: QtPositioning.coordToMercator(QtPositioning.coordinate(0, 0))
    property real mercatorX: mercator.x
    property real backLongitude: QtPositioning.mercatorToCoord(Qt.point(0.75, 0.5)).longitude
    property string json: JSON.stringify(QtPositioning.coordinate(1, 2))
    property string text: QtPositioning.coordinate(-27.5, 153).toString(QtPositioning.Degrees)
    function mutate() {
        var k = QtPositioning.coordinate(1, 2)
        k.latitude = 5
        k.longitude += 1
        var p = QtPositioning.path()
        p.addCoordinate(k)
        p.addCoordinate(QtPositioning.coordinate(6, 4))
        p.removeCoordinate(0)
        return [k.latitude, k.longitude, p.size(), p.coordinateAt(0).latitude]
    }
    property var mutated: mutate()
    )",
                         "import QtQml\nimport QtPositioning");
    CHECK(object);
    if (!object)
        return;
    CHECK(near(object->property("lat").toDouble(), -27.4698, 1e-9));
    CHECK(near(object->property("alt").toDouble(), 30, 1e-9));
    CHECK(object->property("valid").toBool());
    CHECK(!object->property("invalid").toBool());
    CHECK(near(object->property("distance").toDouble(), 111195, 100));
    CHECK(near(object->property("azimuth").toDouble(), 0, 1e-6));
    CHECK(near(object->property("movedLongitude").toDouble(), 1.0, 0.01));
    CHECK(object->property("inside").toBool());
    CHECK(!object->property("outside").toBool());
    CHECK(near(object->property("rectWidth").toDouble(), 10, 1e-9));
    CHECK(near(object->property("centerLongitude").toDouble(), 15, 1e-9));
    CHECK(object->property("rectType").toInt() == QGeoShape::RectangleType);
    CHECK(near(object->property("radius").toDouble(), 1000, 1e-9));
    CHECK(object->property("circleType").toInt() == QGeoShape::CircleType);
    CHECK(near(object->property("pathLength").toDouble(), 111195, 100));
    CHECK(object->property("pathSize").toInt() == 2);
    CHECK(near(object->property("pathWidth").toDouble(), 5, 1e-9));
    CHECK(object->property("inPolygon").toBool());
    CHECK(near(object->property("boxWidth").toDouble(), 10, 1e-9));
    CHECK(object->property("rectangleValid").toBool());
    CHECK(!object->property("circleAsRectangle").toBool()); // a circle is not a rectangle, as in Qt
    CHECK(near(object->property("mercatorX").toDouble(), 0.5, 1e-9));
    CHECK(near(object->property("backLongitude").toDouble(), 90, 1e-9));
    CHECK(object->property("json").toString().contains(QStringLiteral("\"latitude\":1")));
    CHECK(object->property("text").toString().contains(QStringLiteral("27.5")));
    const QVariantList mutated = object->property("mutated").toList();
    CHECK(mutated.size() == 4);
    if (mutated.size() == 4) {
        CHECK(mutated.at(0).toDouble() == 5.0);
        CHECK(mutated.at(1).toDouble() == 3.0);
        CHECK(mutated.at(2).toInt() == 1);
        CHECK(mutated.at(3).toDouble() == 6.0);
    }
    // The C++ value of a coordinate that a script made.
    const QGeoCoordinate cpp = object->property("c").value<QGeoCoordinate>();
    CHECK(near(cpp.longitude(), 153.0251, 1e-9));
    const QGeoRectangle rect = object->property("r").value<QGeoRectangle>();
    CHECK(rect.isValid() && near(rect.topLeft().latitude(), 10, 1e-9));
}

void testAddressAndLocation() {
    QQmlEngine engine;
    auto object = create(engine, R"(
    property Location here: Location {
        coordinate: QtPositioning.coordinate(-27.4698, 153.0251)
        address: Address { city: "Brisbane"; country: "Australia"; postalCode: "4000" }
        boundingShape: QtPositioning.circle(QtPositioning.coordinate(-27.4698, 153.0251), 500)
    }
    property Location plain: Location { coordinate: ({ latitude: 1.5, longitude: 2.5 }) }
    property Location fields: Location { coordinate.latitude: 7; coordinate.longitude: 8 }
    property string city: here.address.city
    property real lat: here.coordinate.latitude
    property real radius: here.boundingShape.radius
    property real plainLongitude: plain.coordinate.longitude
    property real fieldsLatitude: fields.coordinate.latitude
    )",
                         "import QtQml\nimport QtPositioning");
    CHECK(object);
    if (!object)
        return;
    CHECK(object->property("city").toString() == QStringLiteral("Brisbane"));
    CHECK(near(object->property("lat").toDouble(), -27.4698, 1e-9));
    CHECK(near(object->property("radius").toDouble(), 500, 1e-9));
    CHECK(near(object->property("plainLongitude").toDouble(), 2.5, 1e-9));
    CHECK(near(object->property("fieldsLatitude").toDouble(), 7, 1e-9));
    auto *here = object->property("here").value<QObject *>();
    CHECK(here);
    if (here) {
        const QGeoCoordinate c = here->property("coordinate").value<QGeoCoordinate>();
        CHECK(near(c.longitude(), 153.0251, 1e-9));
        const QGeoShape shape = here->property("boundingShape").value<QGeoShape>();
        CHECK(shape.type() == QGeoShape::CircleType);
    }
}

void testPositionSource() {
    QGeoPositionInfoSource::registerSource(
        QStringLiteral("test-fake"),
        [](const QVariantMap &parameters, QObject *parent) -> QGeoPositionInfoSource * {
            FakeSource::s_parameters = parameters;
            return new FakeSource(parent);
        },
        10);
    QQmlEngine engine;
    auto object = create(engine, R"(
    property PositionSource src: PositionSource {
        name: "test-fake"
        active: true
        updateInterval: 500
        preferredPositioningMethods: PositionSource.SatellitePositioningMethods
        PluginParameter { name: "accuracy"; value: 3 }
        property int updates: 0
        onPositionChanged: updates++
    }
    property real lat: src.position.coordinate.latitude
    property bool speedValid: src.position.speedValid
    property real speed: src.position.speed
    property bool latitudeValid: src.position.latitudeValid
    property bool satellites: (src.supportedPositioningMethods & PositionSource.SatellitePositioningMethods) != 0
    property PositionSource missing: PositionSource { name: "no-such-source" }
    )",
                         "import QtQml\nimport QtPositioning");
    CHECK(object);
    if (!object)
        return;
    QObject *src = object->property("src").value<QObject *>();
    CHECK(src);
    FakeSource *fake = FakeSource::s_last;
    CHECK(fake);
    if (!src || !fake)
        return;
    CHECK(src->property("valid").toBool());
    CHECK(src->property("active").toBool());
    CHECK(fake->running);
    CHECK(fake->updateInterval() == 500);
    CHECK(FakeSource::s_parameters.value(QStringLiteral("accuracy")).toInt() == 3);
    CHECK(src->property("name").toString() == QStringLiteral("test-fake"));
    CHECK(object->property("satellites").toBool());
    CHECK(!object->property("latitudeValid").toBool());

    QGeoPositionInfo info(QGeoCoordinate(-27.4698, 153.0251, 20), QDateTime::currentDateTimeUtc());
    info.setAttribute(QGeoPositionInfo::GroundSpeed, 12.5);
    fake->send(info);
    CHECK(near(object->property("lat").toDouble(), -27.4698, 1e-9));
    CHECK(object->property("speedValid").toBool());
    CHECK(near(object->property("speed").toDouble(), 12.5, 1e-9));
    CHECK(object->property("latitudeValid").toBool());
    CHECK(src->property("updates").toInt() == 1);

    // stop(), then a single update: active until it arrives.
    QMetaObject::invokeMethod(src, "stop");
    CHECK(!src->property("active").toBool() && !fake->running);
    QMetaObject::invokeMethod(src, "update", Q_ARG(int, 2000));
    CHECK(src->property("active").toBool());
    CHECK(fake->requested && fake->requestTimeout == 2000);
    info.setCoordinate(QGeoCoordinate(-27.5, 153.0));
    fake->send(info);
    CHECK(!src->property("active").toBool());
    CHECK(near(object->property("lat").toDouble(), -27.5, 1e-9));

    // An error that closes the source stops it.
    src->setProperty("active", true);
    CHECK(fake->running);
    fake->fail(QGeoPositionInfoSource::ClosedError);
    CHECK(src->property("sourceError").toInt() == 1);
    CHECK(!src->property("active").toBool());

    QObject *missing = object->property("missing").value<QObject *>();
    CHECK(missing && !missing->property("valid").toBool());

    // With no name, the source is the registered one of the highest priority.
    auto byDefault =
        create(engine, "property PositionSource src: PositionSource {}\n", "import QtQml\nimport QtPositioning");
    QObject *defaultSource = byDefault ? byDefault->property("src").value<QObject *>() : nullptr;
    CHECK(defaultSource && defaultSource->property("valid").toBool() &&
          defaultSource->property("name").toString() == QStringLiteral("test-fake"));
    byDefault.reset();
    object.reset();
    QGeoPositionInfoSource::registerSource(QStringLiteral("test-fake"), {});
}

void testNmea(const QTemporaryDir &dir) {
    const QString path = dir.filePath(QStringLiteral("drive.nmea"));
    {
        QFile file(path);
        CHECK(file.open(QIODevice::WriteOnly));
        file.write(epoch(0) + epoch(1));
    }
    const QByteArray url = QUrl::fromLocalFile(path).toString().toUtf8();
    QQmlEngine engine;
    auto object = create(engine,
                         R"(
    property PositionSource log: PositionSource { nmeaSource: ")" +
                             url + R"("; active: true }
    property PositionSource named: PositionSource {
        name: "nmea"
        PluginParameter { name: "nmea.source"; value: ")" +
                             url + R"(" }
    }
    property SatelliteSource sats: SatelliteSource {
        name: "nmea"
        active: true
        PluginParameter { name: "nmea.source"; value: ")" +
                             url + R"(" }
    }
    property real lat: log.position.coordinate.latitude
    property int inView: sats.satellitesInView.length
    property int inUse: sats.satellitesInUse.length
    property int firstId: sats.satellitesInView.length > 0 ? sats.satellitesInView[0].satelliteIdentifier : -1
    property int firstSignal: sats.satellitesInView.length > 0 ? sats.satellitesInView[0].signalStrength : -1
    property real elevation: sats.satellitesInView.length > 0 ? sats.satellitesInView[0].attribute(0) : -1
    )",
                         "import QtQml\nimport QtPositioning");
    CHECK(object);
    if (!object)
        return;
    QObject *log = object->property("log").value<QObject *>();
    CHECK(log && log->property("valid").toBool() && log->property("name").toString() == QStringLiteral("nmea"));
    CHECK(waitFor([&] { return std::isfinite(object->property("lat").toDouble()); }));
    CHECK(near(object->property("lat").toDouble(), -(27.0 + 28.1880 / 60.0), 1e-9));
    QObject *named = object->property("named").value<QObject *>();
    CHECK(named && named->property("valid").toBool());
    CHECK(waitFor([&] { return object->property("inView").toInt() == 3; }));
    CHECK(object->property("inUse").toInt() == 2);
    CHECK(object->property("firstId").toInt() == 2);
    CHECK(object->property("firstSignal").toInt() == 41);
    CHECK(near(object->property("elevation").toDouble(), 45, 1e-9));
}

// An accelerometer that the test drives.
class FakeAccelerometer : public QSensorBackend {
public:
    explicit FakeAccelerometer(QSensor *sensor) : QSensorBackend(sensor) {
        m_reading = setReading<QAccelerometerReading>(nullptr);
        setDescription(QStringLiteral("Test accelerometer"));
        addDataRate(1, 100);
        s_last = this;
    }
    ~FakeAccelerometer() override {
        if (s_last == this)
            s_last = nullptr;
    }
    FakeAccelerometer(const FakeAccelerometer &) = delete;
    FakeAccelerometer &operator=(const FakeAccelerometer &) = delete;

    void start() override { running = true; }
    void stop() override { running = false; }
    void push(double x, double y, double z) {
        m_reading->setX(x);
        m_reading->setY(y);
        m_reading->setZ(z);
        m_reading->setTimestamp(++m_time);
        newReadingAvailable();
    }

    bool running = false;
    static inline FakeAccelerometer *s_last = nullptr;

private:
    QAccelerometerReading *m_reading;
    quint64 m_time = 0;
};

class FakeAccelerometerFactory : public QSensorBackendFactory {
public:
    QSensorBackend *createBackend(QSensor *sensor) override { return new FakeAccelerometer(sensor); }
};

void testSensors() {
    static FakeAccelerometerFactory factory;
    QSensorManager::registerBackend(QAccelerometer::sensorType, "test-accel", &factory);
    QSensorManager::setDefaultBackend(QAccelerometer::sensorType, "test-accel");
    QQmlEngine engine;
    auto object = create(engine, R"(
    property Accelerometer accel: Accelerometer {
        active: true
        property int changes: 0
        onReadingChanged: changes++
    }
    property real x: accel.reading ? accel.reading.x : -1
    property real z: accel.reading ? accel.reading.z : -1
    property var types: QmlSensors.sensorTypes()
    property string defaultAccel: QmlSensors.defaultSensorForType("QAccelerometer")
    property Compass compass: Compass {}
    )",
                         "import QtQml\nimport QtSensors");
    CHECK(object);
    if (!object)
        return;
    QObject *accel = object->property("accel").value<QObject *>();
    CHECK(accel && accel->property("active").toBool());
    CHECK(FakeAccelerometer::s_last && FakeAccelerometer::s_last->running);
    if (FakeAccelerometer::s_last)
        FakeAccelerometer::s_last->push(1.5, 0, 9.81);
    CHECK(near(object->property("x").toDouble(), 1.5, 1e-9));
    CHECK(near(object->property("z").toDouble(), 9.81, 1e-9));
    CHECK(accel && accel->property("changes").toInt() == 1);
    if (FakeAccelerometer::s_last)
        FakeAccelerometer::s_last->push(-2, 0, 9.0);
    CHECK(near(object->property("x").toDouble(), -2, 1e-9));
    CHECK(object->property("types").toStringList().contains(QStringLiteral("QAccelerometer")));
    CHECK(object->property("defaultAccel").toString() == QStringLiteral("test-accel"));
    CHECK(object->property("compass").value<QObject *>() != nullptr);
    if (accel)
        accel->setProperty("active", false);
    CHECK(FakeAccelerometer::s_last && !FakeAccelerometer::s_last->running);
}

} // namespace

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    QTemporaryDir dir;
    testValueTypes();
    testAddressAndLocation();
    testPositionSource();
    testNmea(dir);
    testSensors();
    if (g_failures == 0)
        std::printf("All positioning QML tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
