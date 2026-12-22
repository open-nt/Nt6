// MIT License - see LICENSE
#include "qdeclarativepositioning_p.h"

#include <QtCore/qfile.h>
#include <QtCore/qpoint.h>
#include <QtPositioning/qnmeapositioninfosource.h>
#include <QtPositioning/qnmeasatelliteinfosource.h>

#ifdef NT_POSITIONINGQUICK_HAVE_NETWORK
#include <QtNetwork/qtcpsocket.h>
#endif
#ifdef NT_POSITIONINGQUICK_HAVE_SERIALPORT
#include <QtSerialPort/qserialport.h>
#endif

#include <cmath>

namespace {

constexpr double kPi = 3.14159265358979323846;

const QString kNmeaName = QStringLiteral("nmea");

} // namespace

// ---------------------------------------------------------------------------------------------------------------
// PluginParameter

QDeclarativePluginParameter::QDeclarativePluginParameter(QObject *parent) : QObject(parent) {}

void QDeclarativePluginParameter::setName(const QString &name) {
    if (name == m_name)
        return;
    m_name = name;
    emit nameChanged(name);
}

void QDeclarativePluginParameter::setValue(const QVariant &value) {
    if (value == m_value)
        return;
    m_value = value;
    emit valueChanged(value);
}

QVariantMap QDeclarativePluginParameter::toMap(const QList<QDeclarativePluginParameter *> &parameters) {
    QVariantMap map;
    for (const QDeclarativePluginParameter *p : parameters) {
        if (p && !p->name().isEmpty())
            map.insert(p->name(), p->value());
    }
    return map;
}

// ---------------------------------------------------------------------------------------------------------------
// Position

QDeclarativePosition::QDeclarativePosition(QObject *parent) : QObject(parent) {}

void QDeclarativePosition::setInfo(const QGeoPositionInfo &info) {
    const QGeoPositionInfo old = m_info;
    m_info = info;
    const auto changed = [&](QGeoPositionInfo::Attribute a) {
        if (old.hasAttribute(a) != info.hasAttribute(a))
            return 2;
        return info.hasAttribute(a) && !(old.attribute(a) == info.attribute(a)) ? 1 : 0;
    };
    const auto same = [](double a, double b) { return (qIsNaN(a) && qIsNaN(b)) || a == b; };
    const QGeoCoordinate a = old.coordinate(), b = info.coordinate();
    if (!same(a.latitude(), b.latitude()) || !same(a.longitude(), b.longitude()) || !same(a.altitude(), b.altitude()))
        emit coordinateChanged();
    if (old.timestamp() != info.timestamp())
        emit timestampChanged();
    if (qIsNaN(a.latitude()) != qIsNaN(b.latitude()))
        emit latitudeValidChanged();
    if (qIsNaN(a.longitude()) != qIsNaN(b.longitude()))
        emit longitudeValidChanged();
    if (qIsNaN(a.altitude()) != qIsNaN(b.altitude()))
        emit altitudeValidChanged();
    struct Signals {
        QGeoPositionInfo::Attribute attribute;
        void (QDeclarativePosition::*value)();
        void (QDeclarativePosition::*valid)();
    };
    const Signals table[] = {
        {QGeoPositionInfo::GroundSpeed, &QDeclarativePosition::speedChanged, &QDeclarativePosition::speedValidChanged},
        {QGeoPositionInfo::HorizontalAccuracy, &QDeclarativePosition::horizontalAccuracyChanged,
         &QDeclarativePosition::horizontalAccuracyValidChanged},
        {QGeoPositionInfo::VerticalAccuracy, &QDeclarativePosition::verticalAccuracyChanged,
         &QDeclarativePosition::verticalAccuracyValidChanged},
        {QGeoPositionInfo::Direction, &QDeclarativePosition::directionChanged,
         &QDeclarativePosition::directionValidChanged},
        {QGeoPositionInfo::VerticalSpeed, &QDeclarativePosition::verticalSpeedChanged,
         &QDeclarativePosition::verticalSpeedValidChanged},
        {QGeoPositionInfo::MagneticVariation, &QDeclarativePosition::magneticVariationChanged,
         &QDeclarativePosition::magneticVariationValidChanged},
        {QGeoPositionInfo::DirectionAccuracy, &QDeclarativePosition::directionAccuracyChanged,
         &QDeclarativePosition::directionAccuracyValidChanged},
    };
    for (const Signals &s : table) {
        const int c = changed(s.attribute);
        if (c == 2)
            (this->*s.valid)();
        if (c != 0)
            (this->*s.value)();
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The sources' common part

QDeclarativeSourceBase::QDeclarativeSourceBase(QObject *parent) : QObject(parent) {}

QDeclarativeSourceBase::~QDeclarativeSourceBase() = default;

QQmlListProperty<QDeclarativePluginParameter> QDeclarativeSourceBase::parameters() {
    return QQmlListProperty<QDeclarativePluginParameter>(this, &m_parameters);
}

QIODevice *QDeclarativeSourceBase::openNmeaDevice(const QString &location, bool *realTime) {
    *realTime = false;
    if (location.isEmpty())
        return nullptr;
    const QUrl url(location);
#ifdef NT_POSITIONINGQUICK_HAVE_NETWORK
    if (url.scheme() == QLatin1String("socket")) {
        *realTime = true;
        auto *socket = new QTcpSocket(this);
        socket->connectToHost(url.host(), static_cast<quint16>(url.port(10110)));
        return socket;
    }
#endif
#ifdef NT_POSITIONINGQUICK_HAVE_SERIALPORT
    if (url.scheme() == QLatin1String("serial")) {
        *realTime = true;
        auto *port = new QSerialPort(url.path().isEmpty() ? url.host() : url.path(), this);
        const QVariantMap params = parameterMap();
        port->setBaudRate(params.value(QStringLiteral("nmea.baudrate"), 4800).toInt());
        if (!port->open(QIODevice::ReadOnly)) {
            delete port;
            return nullptr;
        }
        return port;
    }
#endif
    QString path;
    if (url.isLocalFile())
        path = url.toLocalFile();
    else if (url.scheme() == QLatin1String("qrc"))
        path = QLatin1Char(':') + url.path();
    else if (url.scheme().isEmpty() || url.scheme().size() == 1) // a path, or a Windows drive letter
        path = location;
    else
        return nullptr;
    auto *file = new QFile(path, this);
    if (!file->open(QIODevice::ReadOnly)) {
        delete file;
        return nullptr;
    }
    return file;
}

// ---------------------------------------------------------------------------------------------------------------
// PositionSource

QDeclarativePositionSource::QDeclarativePositionSource(QObject *parent) : QDeclarativeSourceBase(parent) {}

QDeclarativePositionSource::~QDeclarativePositionSource() { dropSource(); }

void QDeclarativePositionSource::componentComplete() {
    m_complete = true;
    createSource();
    if (m_wantActive)
        start();
}

void QDeclarativePositionSource::dropSource() {
    if (m_source) {
        m_source->disconnect(this);
        m_source->stopUpdates();
        delete m_source.data();
    }
    m_source = nullptr;
    delete m_device.data();
    m_device = nullptr;
}

void QDeclarativePositionSource::createSource() {
    const bool wasValid = isValid();
    const QString oldName = name();
    const int oldMethods = supportedPositioningMethods();
    dropSource();
    const QVariantMap params = parameterMap();
    QString nmea;
    if (!m_nmeaSource.isEmpty())
        nmea = m_nmeaSource.toString();
    else if (m_name == kNmeaName)
        nmea = params.value(QStringLiteral("nmea.source")).toString();
    if (!nmea.isEmpty() || m_name == kNmeaName) {
        bool realTime = false;
        m_device = openNmeaDevice(nmea, &realTime);
        if (m_device) {
            auto *source = new QNmeaPositionInfoSource(
                realTime ? QNmeaPositionInfoSource::RealTimeMode : QNmeaPositionInfoSource::SimulationMode, this);
            source->setDevice(m_device);
            m_source = source;
        }
    } else if (!m_name.isEmpty()) {
        m_source = QGeoPositionInfoSource::createSource(m_name, params, this);
    } else {
        m_source = QGeoPositionInfoSource::createDefaultSource(params, this);
    }
    if (m_source) {
        if (m_updateInterval > 0)
            m_source->setUpdateInterval(m_updateInterval);
        m_source->setPreferredPositioningMethods(QGeoPositionInfoSource::PositioningMethods(
            static_cast<QGeoPositionInfoSource::PositioningMethod>(static_cast<uint>(m_preferredMethods))));
        connect(m_source, &QGeoPositionInfoSource::positionUpdated, this,
                [this](const QGeoPositionInfo &info) { positionUpdated(info); });
        connect(m_source, &QGeoPositionInfoSource::errorOccurred, this, [this](QGeoPositionInfoSource::Error error) {
            setError(static_cast<SourceError>(error));
            if (error == QGeoPositionInfoSource::UpdateTimeoutError && m_singleUpdate && !m_regular) {
                m_singleUpdate = false;
                setActiveState(false);
            } else if (error == QGeoPositionInfoSource::AccessError || error == QGeoPositionInfoSource::ClosedError) {
                m_regular = false;
                m_singleUpdate = false;
                setActiveState(false);
            }
        });
        connect(m_source, &QGeoPositionInfoSource::supportedPositioningMethodsChanged, this, [this] {
            const int methods = supportedPositioningMethods();
            if (methods != m_supportedMethods) {
                m_supportedMethods = methods;
                emit supportedPositioningMethodsChanged();
            }
        });
        const QGeoPositionInfo last = m_source->lastKnownPosition();
        if (last.isValid() && !m_position.info().isValid())
            m_position.setInfo(last);
    }
    m_supportedMethods = supportedPositioningMethods();
    if (wasValid != isValid())
        emit validityChanged();
    if (oldName != name())
        emit nameChanged();
    if (oldMethods != m_supportedMethods)
        emit supportedPositioningMethodsChanged();
    if (m_active) {
        m_regular = false;
        m_singleUpdate = false;
        setActiveState(false);
    }
}

void QDeclarativePositionSource::setActive(bool active) {
    if (!m_complete) {
        m_wantActive = active;
        return;
    }
    if (active)
        start();
    else
        stop();
}

void QDeclarativePositionSource::setActiveState(bool active) {
    if (active == m_active)
        return;
    m_active = active;
    emit activeChanged();
}

void QDeclarativePositionSource::setUpdateInterval(int msec) {
    if (msec == m_updateInterval)
        return;
    m_updateInterval = msec;
    if (m_source)
        m_source->setUpdateInterval(msec);
    emit updateIntervalChanged();
}

int QDeclarativePositionSource::supportedPositioningMethods() const {
    return m_source ? static_cast<int>(m_source->supportedPositioningMethods().toInt()) : 0;
}

void QDeclarativePositionSource::setPreferredPositioningMethods(int methods) {
    if (methods == m_preferredMethods)
        return;
    m_preferredMethods = methods;
    if (m_source)
        m_source->setPreferredPositioningMethods(QGeoPositionInfoSource::PositioningMethods(
            static_cast<QGeoPositionInfoSource::PositioningMethod>(static_cast<uint>(methods))));
    emit preferredPositioningMethodsChanged();
}

QString QDeclarativePositionSource::name() const {
    if (m_source) {
        if (qobject_cast<QNmeaPositionInfoSource *>(m_source.data()) && m_source->sourceName().isEmpty())
            return kNmeaName;
        return m_source->sourceName();
    }
    return m_name;
}

void QDeclarativePositionSource::setName(const QString &name) {
    if (name == m_name && (!m_complete || name == this->name()))
        return;
    m_name = name;
    if (!m_complete) {
        emit nameChanged();
        return;
    }
    const bool wasActive = m_wantActive || m_regular;
    const QString before = this->name();
    createSource();
    if (before == this->name())
        emit nameChanged(); // createSource() emitted it if the name changed
    if (wasActive && m_source)
        start();
}

void QDeclarativePositionSource::setNmeaSource(const QUrl &url) {
    if (url == m_nmeaSource)
        return;
    m_nmeaSource = url;
    emit nmeaSourceChanged();
    if (m_complete) {
        const bool wasActive = m_regular;
        createSource();
        if (wasActive && m_source)
            start();
    }
}

bool QDeclarativePositionSource::setBackendProperty(const QString &name, const QVariant &value) {
    return m_source && m_source->setBackendProperty(name, value);
}

QVariant QDeclarativePositionSource::backendProperty(const QString &name) const {
    return m_source ? m_source->backendProperty(name) : QVariant();
}

void QDeclarativePositionSource::setError(SourceError error) {
    if (error == m_error)
        return;
    m_error = error;
    emit sourceErrorChanged();
}

void QDeclarativePositionSource::start() {
    if (!m_complete) {
        m_wantActive = true;
        return;
    }
    if (!m_source)
        return;
    setError(NoError);
    m_regular = true;
    m_source->startUpdates();
    setActiveState(true);
}

void QDeclarativePositionSource::stop() {
    if (!m_complete) {
        m_wantActive = false;
        return;
    }
    m_regular = false;
    m_singleUpdate = false;
    if (m_source)
        m_source->stopUpdates();
    setActiveState(false);
}

void QDeclarativePositionSource::update() { update(0); }

void QDeclarativePositionSource::update(int timeout) {
    if (!m_source)
        return;
    setError(NoError);
    if (!m_active) {
        m_singleUpdate = true;
        setActiveState(true);
    }
    m_source->requestUpdate(timeout);
}

void QDeclarativePositionSource::positionUpdated(const QGeoPositionInfo &info) {
    m_position.setInfo(info);
    emit positionChanged();
    if (m_singleUpdate && !m_regular) {
        m_singleUpdate = false;
        setActiveState(false);
    }
}

// ---------------------------------------------------------------------------------------------------------------
// SatelliteSource

QDeclarativeSatelliteSource::QDeclarativeSatelliteSource(QObject *parent) : QDeclarativeSourceBase(parent) {}

QDeclarativeSatelliteSource::~QDeclarativeSatelliteSource() { dropSource(); }

void QDeclarativeSatelliteSource::componentComplete() {
    m_complete = true;
    createSource();
    if (m_wantActive)
        start();
}

void QDeclarativeSatelliteSource::dropSource() {
    if (m_source) {
        m_source->disconnect(this);
        m_source->stopUpdates();
        delete m_source.data();
    }
    m_source = nullptr;
    delete m_device.data();
    m_device = nullptr;
}

void QDeclarativeSatelliteSource::createSource() {
    const bool wasValid = isValid();
    const QString oldName = name();
    dropSource();
    const QVariantMap params = parameterMap();
    if (m_name == kNmeaName) {
        bool realTime = false;
        m_device = openNmeaDevice(params.value(QStringLiteral("nmea.source")).toString(), &realTime);
        if (m_device) {
            auto *source = new QNmeaSatelliteInfoSource(
                realTime ? QNmeaSatelliteInfoSource::RealTimeMode : QNmeaSatelliteInfoSource::SimulationMode, this);
            source->setDevice(m_device);
            m_source = source;
        }
    } else if (!m_name.isEmpty()) {
        m_source = QGeoSatelliteInfoSource::createSource(m_name, params, this);
    } else {
        m_source = QGeoSatelliteInfoSource::createDefaultSource(params, this);
    }
    if (m_source) {
        if (m_updateInterval > 0)
            m_source->setUpdateInterval(m_updateInterval);
        connect(m_source, &QGeoSatelliteInfoSource::satellitesInViewUpdated, this,
                [this](const QList<QGeoSatelliteInfo> &satellites) {
                    m_inView = satellites;
                    emit satellitesInViewChanged();
                    if (m_singleUpdate && !m_regular) {
                        m_singleUpdate = false;
                        setActiveState(false);
                    }
                });
        connect(m_source, &QGeoSatelliteInfoSource::satellitesInUseUpdated, this,
                [this](const QList<QGeoSatelliteInfo> &satellites) {
                    m_inUse = satellites;
                    emit satellitesInUseChanged();
                });
        connect(m_source, &QGeoSatelliteInfoSource::errorOccurred, this, [this](QGeoSatelliteInfoSource::Error error) {
            setError(static_cast<SourceError>(error));
            if (error != QGeoSatelliteInfoSource::UpdateTimeoutError || (m_singleUpdate && !m_regular)) {
                if (error != QGeoSatelliteInfoSource::UpdateTimeoutError)
                    m_regular = false;
                m_singleUpdate = false;
                setActiveState(m_regular);
            }
        });
    }
    if (wasValid != isValid())
        emit validityChanged();
    if (oldName != name())
        emit nameChanged();
    if (m_active) {
        m_regular = false;
        m_singleUpdate = false;
        setActiveState(false);
    }
}

void QDeclarativeSatelliteSource::setActive(bool active) {
    if (!m_complete) {
        m_wantActive = active;
        return;
    }
    if (active)
        start();
    else
        stop();
}

void QDeclarativeSatelliteSource::setActiveState(bool active) {
    if (active == m_active)
        return;
    m_active = active;
    emit activeChanged();
}

void QDeclarativeSatelliteSource::setUpdateInterval(int msec) {
    if (msec == m_updateInterval)
        return;
    m_updateInterval = msec;
    if (m_source)
        m_source->setUpdateInterval(msec);
    emit updateIntervalChanged();
}

QString QDeclarativeSatelliteSource::name() const {
    if (m_source) {
        if (qobject_cast<QNmeaSatelliteInfoSource *>(m_source.data()) && m_source->sourceName().isEmpty())
            return kNmeaName;
        return m_source->sourceName();
    }
    return m_name;
}

void QDeclarativeSatelliteSource::setName(const QString &name) {
    if (name == m_name && (!m_complete || name == this->name()))
        return;
    m_name = name;
    if (!m_complete) {
        emit nameChanged();
        return;
    }
    const bool wasActive = m_wantActive || m_regular;
    const QString before = this->name();
    createSource();
    if (before == this->name())
        emit nameChanged();
    if (wasActive && m_source)
        start();
}

bool QDeclarativeSatelliteSource::setBackendProperty(const QString &name, const QVariant &value) {
    return m_source && m_source->setBackendProperty(name, value);
}

QVariant QDeclarativeSatelliteSource::backendProperty(const QString &name) const {
    return m_source ? m_source->backendProperty(name) : QVariant();
}

void QDeclarativeSatelliteSource::setError(SourceError error) {
    if (error == m_error)
        return;
    m_error = error;
    emit sourceErrorChanged();
}

void QDeclarativeSatelliteSource::start() {
    if (!m_complete) {
        m_wantActive = true;
        return;
    }
    if (!m_source)
        return;
    setError(NoError);
    m_regular = true;
    m_source->startUpdates();
    setActiveState(true);
}

void QDeclarativeSatelliteSource::stop() {
    if (!m_complete) {
        m_wantActive = false;
        return;
    }
    m_regular = false;
    m_singleUpdate = false;
    if (m_source)
        m_source->stopUpdates();
    setActiveState(false);
}

void QDeclarativeSatelliteSource::update() { update(0); }

void QDeclarativeSatelliteSource::update(int timeout) {
    if (!m_source)
        return;
    setError(NoError);
    if (!m_active) {
        m_singleUpdate = true;
        setActiveState(true);
    }
    m_source->requestUpdate(timeout);
}

// ---------------------------------------------------------------------------------------------------------------
// Address

QDeclarativeGeoAddress::QDeclarativeGeoAddress(QObject *parent) : QObject(parent) {}

QDeclarativeGeoAddress::QDeclarativeGeoAddress(const QGeoAddress &address, QObject *parent)
    : QObject(parent), m_address(address) {}

void QDeclarativeGeoAddress::change(const QGeoAddress &address) {
    const QGeoAddress old = m_address;
    m_address = address;
    if (old.text() != address.text())
        emit textChanged();
    if (old.country() != address.country())
        emit countryChanged();
    if (old.countryCode() != address.countryCode())
        emit countryCodeChanged();
    if (old.state() != address.state())
        emit stateChanged();
    if (old.county() != address.county())
        emit countyChanged();
    if (old.city() != address.city())
        emit cityChanged();
    if (old.district() != address.district())
        emit districtChanged();
    if (old.street() != address.street())
        emit streetChanged();
    if (old.streetNumber() != address.streetNumber())
        emit streetNumberChanged();
    if (old.postalCode() != address.postalCode())
        emit postalCodeChanged();
    if (old.isTextGenerated() != address.isTextGenerated())
        emit isTextGeneratedChanged();
}

void QDeclarativeGeoAddress::setAddress(const QGeoAddress &address) { change(address); }

#define NT_ADDRESS_SETTER(Name, setter)                                                                                \
    void QDeclarativeGeoAddress::setter(const QString &value) {                                                        \
        QGeoAddress a = m_address;                                                                                     \
        a.setter(value);                                                                                               \
        change(a);                                                                                                     \
    }

NT_ADDRESS_SETTER(text, setText)
NT_ADDRESS_SETTER(country, setCountry)
NT_ADDRESS_SETTER(countryCode, setCountryCode)
NT_ADDRESS_SETTER(state, setState)
NT_ADDRESS_SETTER(county, setCounty)
NT_ADDRESS_SETTER(city, setCity)
NT_ADDRESS_SETTER(district, setDistrict)
NT_ADDRESS_SETTER(street, setStreet)
NT_ADDRESS_SETTER(streetNumber, setStreetNumber)
NT_ADDRESS_SETTER(postalCode, setPostalCode)

#undef NT_ADDRESS_SETTER

// ---------------------------------------------------------------------------------------------------------------
// Location

QDeclarativeGeoLocation::QDeclarativeGeoLocation(QObject *parent) : QObject(parent) {
    m_ownAddress = new QDeclarativeGeoAddress(this);
    m_address = m_ownAddress;
}

QDeclarativeGeoLocation::QDeclarativeGeoLocation(const QGeoLocation &location, QObject *parent)
    : QDeclarativeGeoLocation(parent) {
    setLocation(location);
}

QGeoLocation QDeclarativeGeoLocation::location() const {
    QGeoLocation l;
    if (m_address)
        l.setAddress(m_address->address());
    l.setCoordinate(m_coordinate);
    l.setBoundingShape(m_boundingShape);
    l.setExtendedAttributes(m_attributes);
    return l;
}

void QDeclarativeGeoLocation::setLocation(const QGeoLocation &location) {
    if (m_address != m_ownAddress) {
        m_address = m_ownAddress;
        emit addressChanged();
    }
    m_ownAddress->setAddress(location.address());
    setCoordinate(location.coordinate());
    setBoundingShape(location.boundingShape());
    setExtendedAttributes(location.extendedAttributes());
}

void QDeclarativeGeoLocation::setAddress(QDeclarativeGeoAddress *address) {
    if (!address)
        address = m_ownAddress;
    if (address == m_address)
        return;
    m_address = address;
    emit addressChanged();
}

void QDeclarativeGeoLocation::setCoordinate(const QGeoCoordinate &coordinate) {
    if (coordinate == m_coordinate)
        return;
    m_coordinate = coordinate;
    emit coordinateChanged();
}

void QDeclarativeGeoLocation::setBoundingShape(const QGeoShape &shape) {
    if (shape.type() == m_boundingShape.type() && shape.toString() == m_boundingShape.toString())
        return;
    m_boundingShape = shape;
    emit boundingShapeChanged();
}

void QDeclarativeGeoLocation::setExtendedAttributes(const QVariantMap &attributes) {
    if (attributes == m_attributes)
        return;
    m_attributes = attributes;
    emit extendedAttributesChanged();
}

// ---------------------------------------------------------------------------------------------------------------
// QtPositioning

QList<QGeoCoordinate> qtPositioningCoordinates(const QVariantList &list) {
    QList<QGeoCoordinate> out;
    for (const QVariant &v : list) {
        if (v.metaType() == QMetaType::fromType<QGeoCoordinate>()) {
            out.append(v.value<QGeoCoordinate>());
        } else if (v.metaType().id() == QMetaType::QVariantMap) {
            const QVariantMap m = v.toMap();
            if (m.contains(QStringLiteral("latitude")) && m.contains(QStringLiteral("longitude"))) {
                const double lat = m.value(QStringLiteral("latitude")).toDouble();
                const double lon = m.value(QStringLiteral("longitude")).toDouble();
                out.append(m.contains(QStringLiteral("altitude"))
                               ? QGeoCoordinate(lat, lon, m.value(QStringLiteral("altitude")).toDouble())
                               : QGeoCoordinate(lat, lon));
            }
        }
    }
    return out;
}

QQuickPositioning::QQuickPositioning(QObject *parent) : QObject(parent) {}

QGeoCoordinate QQuickPositioning::coordinate() const { return QGeoCoordinate(); }

QGeoCoordinate QQuickPositioning::coordinate(double latitude, double longitude) const {
    return QGeoCoordinate(latitude, longitude);
}

QGeoCoordinate QQuickPositioning::coordinate(double latitude, double longitude, double altitude) const {
    return QGeoCoordinate(latitude, longitude, altitude);
}

QGeoShape QQuickPositioning::shape() const { return QGeoShape(); }

QGeoRectangle QQuickPositioning::rectangle() const { return QGeoRectangle(); }

QGeoRectangle QQuickPositioning::rectangle(const QGeoCoordinate &center, double width, double height) const {
    return QGeoRectangle(center, width, height);
}

QGeoRectangle QQuickPositioning::rectangle(const QGeoCoordinate &topLeft, const QGeoCoordinate &bottomRight) const {
    return QGeoRectangle(topLeft, bottomRight);
}

QGeoRectangle QQuickPositioning::rectangle(const QVariantList &coordinates) const {
    return QGeoRectangle(qtPositioningCoordinates(coordinates));
}

QGeoCircle QQuickPositioning::circle() const { return QGeoCircle(); }

QGeoCircle QQuickPositioning::circle(const QGeoCoordinate &center, double radius) const {
    return QGeoCircle(center, radius);
}

QGeoPath QQuickPositioning::path() const { return QGeoPath(); }

QGeoPath QQuickPositioning::path(const QVariantList &coordinates) const {
    return QGeoPath(qtPositioningCoordinates(coordinates));
}

QGeoPath QQuickPositioning::path(const QVariantList &coordinates, double width) const {
    return QGeoPath(qtPositioningCoordinates(coordinates), width);
}

QGeoPolygon QQuickPositioning::polygon() const { return QGeoPolygon(); }

QGeoPolygon QQuickPositioning::polygon(const QVariantList &perimeter) const {
    return QGeoPolygon(qtPositioningCoordinates(perimeter));
}

QGeoPolygon QQuickPositioning::polygon(const QVariantList &perimeter, const QVariantList &holes) const {
    QGeoPolygon p(qtPositioningCoordinates(perimeter));
    for (const QVariant &hole : holes)
        p.addHole(qtPositioningCoordinates(hole.toList()));
    return p;
}

QGeoCircle QQuickPositioning::shapeToCircle(const QGeoShape &shape) const { return QGeoCircle(shape); }

QGeoRectangle QQuickPositioning::shapeToRectangle(const QGeoShape &shape) const { return QGeoRectangle(shape); }

QGeoPath QQuickPositioning::shapeToPath(const QGeoShape &shape) const { return QGeoPath(shape); }

QGeoPolygon QQuickPositioning::shapeToPolygon(const QGeoShape &shape) const { return QGeoPolygon(shape); }

QPointF QQuickPositioning::coordToMercator(const QGeoCoordinate &coordinate) const {
    const double lat = qBound(-89.999999, coordinate.latitude(), 89.999999) * kPi / 180.0;
    const double x = coordinate.longitude() / 360.0 + 0.5;
    double y = 0.5 - std::log(std::tan(kPi / 4.0 + lat / 2.0)) / (2.0 * kPi);
    y = qBound(0.0, y, 1.0);
    return QPointF(x, y);
}

QGeoCoordinate QQuickPositioning::mercatorToCoord(const QPointF &mercator) const {
    const double fx = mercator.x();
    const double fy = mercator.y();
    if (fy < 0.0 || fy > 1.0)
        return QGeoCoordinate();
    double lat = 0.0;
    if (fy == 0.0)
        lat = 90.0;
    else if (fy == 1.0)
        lat = -90.0;
    else
        lat = (180.0 / kPi) * (2.0 * std::atan(std::exp(kPi * (1.0 - 2.0 * fy))) - kPi / 2.0);
    double lon = 0.0;
    if (fx >= 0) {
        lon = std::fmod(fx, 1.0);
    } else {
        lon = std::fmod(1.0 - std::fmod(-1.0 * fx, 1.0), 1.0);
    }
    lon = lon * 360.0 - 180.0;
    return QGeoCoordinate(lat, lon);
}

#include "moc_qdeclarativepositioning_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
