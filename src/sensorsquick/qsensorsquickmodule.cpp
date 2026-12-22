// MIT License - see LICENSE
// Registers the QtSensors QML module with every QML engine: the sensors of Nt Sensors under their QML names, their
// readings, and the QmlSensors singleton.
#include "qqmlengine_p.h"
#include "qquicksensors_p.h"

#include <QtQml/qqml.h>
#include <QtSensors/qsensor.h>
#include <QtSensors/qaccelerometer.h>
#include <QtSensors/qaltimeter.h>
#include <QtSensors/qambientlightsensor.h>
#include <QtSensors/qambienttemperaturesensor.h>
#include <QtSensors/qcompass.h>
#include <QtSensors/qgyroscope.h>
#include <QtSensors/qholstersensor.h>
#include <QtSensors/qhumiditysensor.h>
#include <QtSensors/qirproximitysensor.h>
#include <QtSensors/qlidsensor.h>
#include <QtSensors/qlightsensor.h>
#include <QtSensors/qmagnetometer.h>
#include <QtSensors/qorientationsensor.h>
#include <QtSensors/qpressuresensor.h>
#include <QtSensors/qproximitysensor.h>
#include <QtSensors/qrotationsensor.h>
#include <QtSensors/qtapsensor.h>
#include <QtSensors/qtiltsensor.h>

QStringList QQuickSensors::sensorTypes() const {
    QStringList out;
    for (const QByteArray &type : QSensor::sensorTypes())
        out.append(QString::fromLatin1(type));
    return out;
}

QStringList QQuickSensors::sensorsForType(const QString &type) const {
    QStringList out;
    for (const QByteArray &id : QSensor::sensorsForType(type.toLatin1()))
        out.append(QString::fromLatin1(id));
    return out;
}

QString QQuickSensors::defaultSensorForType(const QString &type) const {
    return QString::fromLatin1(QSensor::defaultSensorForType(type.toLatin1()));
}

namespace {

void registerTypes() {
    const char *uri = "QtSensors";
    qmlRegisterModule(uri, 6, 10);
    const QString reading = QStringLiteral("readings come from a sensor");
    qmlRegisterUncreatableType<QSensor>(uri, 6, 0, "Sensor", QStringLiteral("Sensor is the base of the sensors"));
    qmlRegisterUncreatableType<QSensorReading>(uri, 6, 0, "SensorReading", reading);
    qmlRegisterType<QAccelerometer>(uri, 6, 0, "Accelerometer");
    qmlRegisterType<QAltimeter>(uri, 6, 0, "Altimeter");
    qmlRegisterType<QAmbientLightSensor>(uri, 6, 0, "AmbientLightSensor");
    qmlRegisterType<QAmbientTemperatureSensor>(uri, 6, 0, "AmbientTemperatureSensor");
    qmlRegisterType<QCompass>(uri, 6, 0, "Compass");
    qmlRegisterType<QGyroscope>(uri, 6, 0, "Gyroscope");
    qmlRegisterType<QHolsterSensor>(uri, 6, 0, "HolsterSensor");
    qmlRegisterType<QHumiditySensor>(uri, 6, 0, "HumiditySensor");
    qmlRegisterType<QIRProximitySensor>(uri, 6, 0, "IRProximitySensor");
    qmlRegisterType<QLidSensor>(uri, 6, 0, "LidSensor");
    qmlRegisterType<QLightSensor>(uri, 6, 0, "LightSensor");
    qmlRegisterType<QMagnetometer>(uri, 6, 0, "Magnetometer");
    qmlRegisterType<QOrientationSensor>(uri, 6, 0, "OrientationSensor");
    qmlRegisterType<QPressureSensor>(uri, 6, 0, "PressureSensor");
    qmlRegisterType<QProximitySensor>(uri, 6, 0, "ProximitySensor");
    qmlRegisterType<QRotationSensor>(uri, 6, 0, "RotationSensor");
    qmlRegisterType<QTapSensor>(uri, 6, 0, "TapSensor");
    qmlRegisterType<QTiltSensor>(uri, 6, 0, "TiltSensor");
    qmlRegisterUncreatableType<QAccelerometerReading>(uri, 6, 0, "AccelerometerReading", reading);
    qmlRegisterUncreatableType<QAltimeterReading>(uri, 6, 0, "AltimeterReading", reading);
    qmlRegisterUncreatableType<QAmbientLightReading>(uri, 6, 0, "AmbientLightReading", reading);
    qmlRegisterUncreatableType<QAmbientTemperatureReading>(uri, 6, 0, "AmbientTemperatureReading", reading);
    qmlRegisterUncreatableType<QCompassReading>(uri, 6, 0, "CompassReading", reading);
    qmlRegisterUncreatableType<QGyroscopeReading>(uri, 6, 0, "GyroscopeReading", reading);
    qmlRegisterUncreatableType<QHolsterReading>(uri, 6, 0, "HolsterReading", reading);
    qmlRegisterUncreatableType<QHumidityReading>(uri, 6, 0, "HumidityReading", reading);
    qmlRegisterUncreatableType<QIRProximityReading>(uri, 6, 0, "IRProximityReading", reading);
    qmlRegisterUncreatableType<QLidReading>(uri, 6, 0, "LidReading", reading);
    qmlRegisterUncreatableType<QLightReading>(uri, 6, 0, "LightReading", reading);
    qmlRegisterUncreatableType<QMagnetometerReading>(uri, 6, 0, "MagnetometerReading", reading);
    qmlRegisterUncreatableType<QOrientationReading>(uri, 6, 0, "OrientationReading", reading);
    qmlRegisterUncreatableType<QPressureReading>(uri, 6, 0, "PressureReading", reading);
    qmlRegisterUncreatableType<QProximityReading>(uri, 6, 0, "ProximityReading", reading);
    qmlRegisterUncreatableType<QRotationReading>(uri, 6, 0, "RotationReading", reading);
    qmlRegisterUncreatableType<QTapReading>(uri, 6, 0, "TapReading", reading);
    qmlRegisterUncreatableType<QTiltReading>(uri, 6, 0, "TiltReading", reading);
    qmlRegisterSingletonType<QQuickSensors>(
        uri, 6, 0, "QmlSensors", [](QQmlEngine *, QJSEngine *) { return static_cast<QObject *>(new QQuickSensors); });
}

struct Installer {
    Installer() {
        QtQmlPrivate::addEngineInitializer([](QtQmlPrivate::EngineData *) {
            static const bool registered = [] {
                registerTypes();
                return true;
            }();
            (void)registered;
        });
    }
};

const Installer installer;

} // namespace

// The symbol that makes the linker keep this file, and with it the installer, in a static link.
extern "C" int nt_sensors_qml_types; // NOLINT(readability-identifier-naming)
int nt_sensors_qml_types = 1;        // NOLINT(readability-identifier-naming)

#include "moc_qquicksensors_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
