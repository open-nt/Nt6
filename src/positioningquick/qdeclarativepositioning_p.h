// MIT License - see LICENSE
//
// The object types of the QtPositioning QML module: PositionSource, Position, SatelliteSource, PluginParameter,
// Address and Location, and the QtPositioning singleton. Not part of the public API.
#pragma once

#include <QtCore/qdatetime.h>
#include <QtCore/qlist.h>
#include <QtCore/qnumeric.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qurl.h>
#include <QtCore/qvariant.h>
#include <QtPositioning/qgeoaddress.h>
#include <QtPositioning/qgeocircle.h>
#include <QtPositioning/qgeocoordinate.h>
#include <QtPositioning/qgeolocation.h>
#include <QtPositioning/qgeopath.h>
#include <QtPositioning/qgeopolygon.h>
#include <QtPositioning/qgeopositioninfo.h>
#include <QtPositioning/qgeopositioninfosource.h>
#include <QtPositioning/qgeorectangle.h>
#include <QtPositioning/qgeosatelliteinfo.h>
#include <QtPositioning/qgeosatelliteinfosource.h>
#include <QtPositioning/qgeoshape.h>
#include <QtQml/qqmllist.h>
#include <QtQml/qqmlparserstatus.h>

class QIODevice;

// PluginParameter: a name and a value that a PositionSource, SatelliteSource or (in QtLocation) Plugin passes to
// its backend.
class QDeclarativePluginParameter : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(QVariant value READ value WRITE setValue NOTIFY valueChanged)
public:
    explicit QDeclarativePluginParameter(QObject *parent = nullptr);

    QString name() const { return m_name; }
    void setName(const QString &name);
    QVariant value() const { return m_value; }
    void setValue(const QVariant &value);

    // The parameters of a list as the map that backends take.
    static QVariantMap toMap(const QList<QDeclarativePluginParameter *> &parameters);

signals:
    void nameChanged(const QString &name) { emitSignal(&QDeclarativePluginParameter::nameChanged, name); }
    void valueChanged(const QVariant &value) { emitSignal(&QDeclarativePluginParameter::valueChanged, value); }

private:
    QString m_name;
    QVariant m_value;
};

// Position: the last position that a PositionSource read.
class QDeclarativePosition : public QObject {
    Q_OBJECT
    Q_PROPERTY(QGeoCoordinate coordinate READ coordinate NOTIFY coordinateChanged)
    Q_PROPERTY(QDateTime timestamp READ timestamp NOTIFY timestampChanged)
    Q_PROPERTY(bool latitudeValid READ isLatitudeValid NOTIFY latitudeValidChanged)
    Q_PROPERTY(bool longitudeValid READ isLongitudeValid NOTIFY longitudeValidChanged)
    Q_PROPERTY(bool altitudeValid READ isAltitudeValid NOTIFY altitudeValidChanged)
    Q_PROPERTY(double speed READ speed NOTIFY speedChanged)
    Q_PROPERTY(bool speedValid READ isSpeedValid NOTIFY speedValidChanged)
    Q_PROPERTY(double horizontalAccuracy READ horizontalAccuracy NOTIFY horizontalAccuracyChanged)
    Q_PROPERTY(bool horizontalAccuracyValid READ isHorizontalAccuracyValid NOTIFY horizontalAccuracyValidChanged)
    Q_PROPERTY(double verticalAccuracy READ verticalAccuracy NOTIFY verticalAccuracyChanged)
    Q_PROPERTY(bool verticalAccuracyValid READ isVerticalAccuracyValid NOTIFY verticalAccuracyValidChanged)
    Q_PROPERTY(double direction READ direction NOTIFY directionChanged)
    Q_PROPERTY(bool directionValid READ isDirectionValid NOTIFY directionValidChanged)
    Q_PROPERTY(double verticalSpeed READ verticalSpeed NOTIFY verticalSpeedChanged)
    Q_PROPERTY(bool verticalSpeedValid READ isVerticalSpeedValid NOTIFY verticalSpeedValidChanged)
    Q_PROPERTY(double magneticVariation READ magneticVariation NOTIFY magneticVariationChanged)
    Q_PROPERTY(bool magneticVariationValid READ isMagneticVariationValid NOTIFY magneticVariationValidChanged)
    Q_PROPERTY(double directionAccuracy READ directionAccuracy NOTIFY directionAccuracyChanged)
    Q_PROPERTY(bool directionAccuracyValid READ isDirectionAccuracyValid NOTIFY directionAccuracyValidChanged)
public:
    explicit QDeclarativePosition(QObject *parent = nullptr);

    QGeoCoordinate coordinate() const { return m_info.coordinate(); }
    QDateTime timestamp() const { return m_info.timestamp(); }
    bool isLatitudeValid() const { return !qIsNaN(m_info.coordinate().latitude()); }
    bool isLongitudeValid() const { return !qIsNaN(m_info.coordinate().longitude()); }
    bool isAltitudeValid() const { return !qIsNaN(m_info.coordinate().altitude()); }
    double speed() const { return attribute(QGeoPositionInfo::GroundSpeed); }
    bool isSpeedValid() const { return m_info.hasAttribute(QGeoPositionInfo::GroundSpeed); }
    double horizontalAccuracy() const { return attribute(QGeoPositionInfo::HorizontalAccuracy); }
    bool isHorizontalAccuracyValid() const { return m_info.hasAttribute(QGeoPositionInfo::HorizontalAccuracy); }
    double verticalAccuracy() const { return attribute(QGeoPositionInfo::VerticalAccuracy); }
    bool isVerticalAccuracyValid() const { return m_info.hasAttribute(QGeoPositionInfo::VerticalAccuracy); }
    double direction() const { return attribute(QGeoPositionInfo::Direction); }
    bool isDirectionValid() const { return m_info.hasAttribute(QGeoPositionInfo::Direction); }
    double verticalSpeed() const { return attribute(QGeoPositionInfo::VerticalSpeed); }
    bool isVerticalSpeedValid() const { return m_info.hasAttribute(QGeoPositionInfo::VerticalSpeed); }
    double magneticVariation() const { return attribute(QGeoPositionInfo::MagneticVariation); }
    bool isMagneticVariationValid() const { return m_info.hasAttribute(QGeoPositionInfo::MagneticVariation); }
    double directionAccuracy() const { return attribute(QGeoPositionInfo::DirectionAccuracy); }
    bool isDirectionAccuracyValid() const { return m_info.hasAttribute(QGeoPositionInfo::DirectionAccuracy); }

    QGeoPositionInfo info() const { return m_info; }
    // Takes `info` and emits the signals of what changed.
    void setInfo(const QGeoPositionInfo &info);

signals:
    void coordinateChanged() { emitSignal(&QDeclarativePosition::coordinateChanged); }
    void timestampChanged() { emitSignal(&QDeclarativePosition::timestampChanged); }
    void latitudeValidChanged() { emitSignal(&QDeclarativePosition::latitudeValidChanged); }
    void longitudeValidChanged() { emitSignal(&QDeclarativePosition::longitudeValidChanged); }
    void altitudeValidChanged() { emitSignal(&QDeclarativePosition::altitudeValidChanged); }
    void speedChanged() { emitSignal(&QDeclarativePosition::speedChanged); }
    void speedValidChanged() { emitSignal(&QDeclarativePosition::speedValidChanged); }
    void horizontalAccuracyChanged() { emitSignal(&QDeclarativePosition::horizontalAccuracyChanged); }
    void horizontalAccuracyValidChanged() { emitSignal(&QDeclarativePosition::horizontalAccuracyValidChanged); }
    void verticalAccuracyChanged() { emitSignal(&QDeclarativePosition::verticalAccuracyChanged); }
    void verticalAccuracyValidChanged() { emitSignal(&QDeclarativePosition::verticalAccuracyValidChanged); }
    void directionChanged() { emitSignal(&QDeclarativePosition::directionChanged); }
    void directionValidChanged() { emitSignal(&QDeclarativePosition::directionValidChanged); }
    void verticalSpeedChanged() { emitSignal(&QDeclarativePosition::verticalSpeedChanged); }
    void verticalSpeedValidChanged() { emitSignal(&QDeclarativePosition::verticalSpeedValidChanged); }
    void magneticVariationChanged() { emitSignal(&QDeclarativePosition::magneticVariationChanged); }
    void magneticVariationValidChanged() { emitSignal(&QDeclarativePosition::magneticVariationValidChanged); }
    void directionAccuracyChanged() { emitSignal(&QDeclarativePosition::directionAccuracyChanged); }
    void directionAccuracyValidChanged() { emitSignal(&QDeclarativePosition::directionAccuracyValidChanged); }

private:
    double attribute(QGeoPositionInfo::Attribute a) const {
        return m_info.hasAttribute(a) ? m_info.attribute(a) : qQNaN();
    }

    QGeoPositionInfo m_info;
};

// What PositionSource and SatelliteSource share: a backend found by name or from parameters, and the NMEA
// sources that Nt makes itself (nmeaSource, and the source named "nmea" with the parameter "nmea.source").
class QDeclarativeSourceBase : public QObject, public QQmlParserStatus {
    Q_OBJECT
public:
    explicit QDeclarativeSourceBase(QObject *parent = nullptr);
    ~QDeclarativeSourceBase() override;

    QQmlListProperty<QDeclarativePluginParameter> parameters();
    QList<QDeclarativePluginParameter *> parameterList() const { return m_parameters; }

    void classBegin() override { m_complete = false; }

protected:
    // Opens the device of an NMEA source: a file, "socket://host:port", or a serial port by name.
    QIODevice *openNmeaDevice(const QString &location, bool *realTime);
    QVariantMap parameterMap() const { return QDeclarativePluginParameter::toMap(m_parameters); }

    bool m_complete = true;
    QList<QDeclarativePluginParameter *> m_parameters;
};

// PositionSource: reads positions from a backend, or from an NMEA log or stream.
class QDeclarativePositionSource : public QDeclarativeSourceBase {
    Q_OBJECT
    Q_PROPERTY(QDeclarativePosition *position READ position NOTIFY positionChanged)
    Q_PROPERTY(bool active READ isActive WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(bool valid READ isValid NOTIFY validityChanged)
    Q_PROPERTY(int updateInterval READ updateInterval WRITE setUpdateInterval NOTIFY updateIntervalChanged)
    Q_PROPERTY(
        int supportedPositioningMethods READ supportedPositioningMethods NOTIFY supportedPositioningMethodsChanged)
    Q_PROPERTY(int preferredPositioningMethods READ preferredPositioningMethods WRITE setPreferredPositioningMethods
                   NOTIFY preferredPositioningMethodsChanged)
    Q_PROPERTY(SourceError sourceError READ sourceError NOTIFY sourceErrorChanged)
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(QUrl nmeaSource READ nmeaSource WRITE setNmeaSource NOTIFY nmeaSourceChanged)
    Q_PROPERTY(QQmlListProperty<QDeclarativePluginParameter> parameters READ parameters)
    Q_CLASSINFO("DefaultProperty", "parameters")
public:
    enum PositioningMethod {
        NoPositioningMethods = 0x00000000,
        SatellitePositioningMethods = 0x000000ff,
        NonSatellitePositioningMethods = 0xffffff00,
        AllPositioningMethods = 0xffffffff
    };
    Q_ENUM(PositioningMethod)

    enum SourceError { AccessError = 0, ClosedError = 1, UnknownSourceError = 2, NoError = 3, UpdateTimeoutError = 4 };
    Q_ENUM(SourceError)

    explicit QDeclarativePositionSource(QObject *parent = nullptr);
    ~QDeclarativePositionSource() override;

    QDeclarativePosition *position() { return &m_position; }
    bool isActive() const { return m_active; }
    void setActive(bool active);
    bool isValid() const { return m_source != nullptr; }
    int updateInterval() const { return m_updateInterval; }
    void setUpdateInterval(int msec);
    int supportedPositioningMethods() const;
    int preferredPositioningMethods() const { return m_preferredMethods; }
    void setPreferredPositioningMethods(int methods);
    SourceError sourceError() const { return m_error; }
    QString name() const;
    void setName(const QString &name);
    QUrl nmeaSource() const { return m_nmeaSource; }
    void setNmeaSource(const QUrl &url);

    Q_INVOKABLE bool setBackendProperty(const QString &name, const QVariant &value);
    Q_INVOKABLE QVariant backendProperty(const QString &name) const;

    // The backend, for tests and for Nt's own types.
    QGeoPositionInfoSource *source() const { return m_source; }

    void componentComplete() override;

public slots:
    void start();
    void stop();
    void update();
    void update(int timeout);

signals:
    void positionChanged() { emitSignal(&QDeclarativePositionSource::positionChanged); }
    void activeChanged() { emitSignal(&QDeclarativePositionSource::activeChanged); }
    void validityChanged() { emitSignal(&QDeclarativePositionSource::validityChanged); }
    void updateIntervalChanged() { emitSignal(&QDeclarativePositionSource::updateIntervalChanged); }
    void supportedPositioningMethodsChanged() {
        emitSignal(&QDeclarativePositionSource::supportedPositioningMethodsChanged);
    }
    void preferredPositioningMethodsChanged() {
        emitSignal(&QDeclarativePositionSource::preferredPositioningMethodsChanged);
    }
    void sourceErrorChanged() { emitSignal(&QDeclarativePositionSource::sourceErrorChanged); }
    void nameChanged() { emitSignal(&QDeclarativePositionSource::nameChanged); }
    void nmeaSourceChanged() { emitSignal(&QDeclarativePositionSource::nmeaSourceChanged); }

private:
    void createSource();
    void dropSource();
    void setError(SourceError error);
    void setActiveState(bool active);
    void positionUpdated(const QGeoPositionInfo &info);

    QDeclarativePosition m_position;
    QPointer<QGeoPositionInfoSource> m_source;
    QPointer<QIODevice> m_device;
    QString m_name;
    QUrl m_nmeaSource;
    SourceError m_error = NoError;
    int m_updateInterval = 0;
    int m_preferredMethods = -1; // AllPositioningMethods
    int m_supportedMethods = 0;
    bool m_active = false;
    bool m_wantActive = false;
    bool m_singleUpdate = false;
    bool m_regular = false;
};

// SatelliteSource: the satellites that a receiver sees and uses.
class QDeclarativeSatelliteSource : public QDeclarativeSourceBase {
    Q_OBJECT
    Q_PROPERTY(bool active READ isActive WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(bool valid READ isValid NOTIFY validityChanged)
    Q_PROPERTY(int updateInterval READ updateInterval WRITE setUpdateInterval NOTIFY updateIntervalChanged)
    Q_PROPERTY(SourceError sourceError READ sourceError NOTIFY sourceErrorChanged)
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(QList<QGeoSatelliteInfo> satellitesInUse READ satellitesInUse NOTIFY satellitesInUseChanged)
    Q_PROPERTY(QList<QGeoSatelliteInfo> satellitesInView READ satellitesInView NOTIFY satellitesInViewChanged)
    Q_PROPERTY(QQmlListProperty<QDeclarativePluginParameter> parameters READ parameters)
    Q_CLASSINFO("DefaultProperty", "parameters")
public:
    enum SourceError { AccessError = 0, ClosedError = 1, NoError = 2, UnknownSourceError = -1, UpdateTimeoutError = 3 };
    Q_ENUM(SourceError)

    explicit QDeclarativeSatelliteSource(QObject *parent = nullptr);
    ~QDeclarativeSatelliteSource() override;

    bool isActive() const { return m_active; }
    void setActive(bool active);
    bool isValid() const { return m_source != nullptr; }
    int updateInterval() const { return m_updateInterval; }
    void setUpdateInterval(int msec);
    SourceError sourceError() const { return m_error; }
    QString name() const;
    void setName(const QString &name);
    QList<QGeoSatelliteInfo> satellitesInUse() const { return m_inUse; }
    QList<QGeoSatelliteInfo> satellitesInView() const { return m_inView; }

    Q_INVOKABLE bool setBackendProperty(const QString &name, const QVariant &value);
    Q_INVOKABLE QVariant backendProperty(const QString &name) const;

    QGeoSatelliteInfoSource *source() const { return m_source; }

    void componentComplete() override;

public slots:
    void start();
    void stop();
    void update();
    void update(int timeout);

signals:
    void activeChanged() { emitSignal(&QDeclarativeSatelliteSource::activeChanged); }
    void validityChanged() { emitSignal(&QDeclarativeSatelliteSource::validityChanged); }
    void updateIntervalChanged() { emitSignal(&QDeclarativeSatelliteSource::updateIntervalChanged); }
    void sourceErrorChanged() { emitSignal(&QDeclarativeSatelliteSource::sourceErrorChanged); }
    void nameChanged() { emitSignal(&QDeclarativeSatelliteSource::nameChanged); }
    void satellitesInUseChanged() { emitSignal(&QDeclarativeSatelliteSource::satellitesInUseChanged); }
    void satellitesInViewChanged() { emitSignal(&QDeclarativeSatelliteSource::satellitesInViewChanged); }

private:
    void createSource();
    void dropSource();
    void setError(SourceError error);
    void setActiveState(bool active);

    QPointer<QGeoSatelliteInfoSource> m_source;
    QPointer<QIODevice> m_device;
    QString m_name;
    QList<QGeoSatelliteInfo> m_inUse;
    QList<QGeoSatelliteInfo> m_inView;
    SourceError m_error = NoError;
    int m_updateInterval = 0;
    bool m_active = false;
    bool m_wantActive = false;
    bool m_singleUpdate = false;
    bool m_regular = false;
};

// Address: a postal address.
class QDeclarativeGeoAddress : public QObject {
    Q_OBJECT
    Q_PROPERTY(QGeoAddress address READ address WRITE setAddress)
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(QString country READ country WRITE setCountry NOTIFY countryChanged)
    Q_PROPERTY(QString countryCode READ countryCode WRITE setCountryCode NOTIFY countryCodeChanged)
    Q_PROPERTY(QString state READ state WRITE setState NOTIFY stateChanged)
    Q_PROPERTY(QString county READ county WRITE setCounty NOTIFY countyChanged)
    Q_PROPERTY(QString city READ city WRITE setCity NOTIFY cityChanged)
    Q_PROPERTY(QString district READ district WRITE setDistrict NOTIFY districtChanged)
    Q_PROPERTY(QString street READ street WRITE setStreet NOTIFY streetChanged)
    Q_PROPERTY(QString streetNumber READ streetNumber WRITE setStreetNumber NOTIFY streetNumberChanged)
    Q_PROPERTY(QString postalCode READ postalCode WRITE setPostalCode NOTIFY postalCodeChanged)
    Q_PROPERTY(bool isTextGenerated READ isTextGenerated NOTIFY isTextGeneratedChanged)
public:
    explicit QDeclarativeGeoAddress(QObject *parent = nullptr);
    explicit QDeclarativeGeoAddress(const QGeoAddress &address, QObject *parent = nullptr);

    QGeoAddress address() const { return m_address; }
    void setAddress(const QGeoAddress &address);
    QString text() const { return m_address.text(); }
    void setText(const QString &text);
    QString country() const { return m_address.country(); }
    void setCountry(const QString &country);
    QString countryCode() const { return m_address.countryCode(); }
    void setCountryCode(const QString &countryCode);
    QString state() const { return m_address.state(); }
    void setState(const QString &state);
    QString county() const { return m_address.county(); }
    void setCounty(const QString &county);
    QString city() const { return m_address.city(); }
    void setCity(const QString &city);
    QString district() const { return m_address.district(); }
    void setDistrict(const QString &district);
    QString street() const { return m_address.street(); }
    void setStreet(const QString &street);
    QString streetNumber() const { return m_address.streetNumber(); }
    void setStreetNumber(const QString &streetNumber);
    QString postalCode() const { return m_address.postalCode(); }
    void setPostalCode(const QString &postalCode);
    bool isTextGenerated() const { return m_address.isTextGenerated(); }

signals:
    void textChanged() { emitSignal(&QDeclarativeGeoAddress::textChanged); }
    void countryChanged() { emitSignal(&QDeclarativeGeoAddress::countryChanged); }
    void countryCodeChanged() { emitSignal(&QDeclarativeGeoAddress::countryCodeChanged); }
    void stateChanged() { emitSignal(&QDeclarativeGeoAddress::stateChanged); }
    void countyChanged() { emitSignal(&QDeclarativeGeoAddress::countyChanged); }
    void cityChanged() { emitSignal(&QDeclarativeGeoAddress::cityChanged); }
    void districtChanged() { emitSignal(&QDeclarativeGeoAddress::districtChanged); }
    void streetChanged() { emitSignal(&QDeclarativeGeoAddress::streetChanged); }
    void streetNumberChanged() { emitSignal(&QDeclarativeGeoAddress::streetNumberChanged); }
    void postalCodeChanged() { emitSignal(&QDeclarativeGeoAddress::postalCodeChanged); }
    void isTextGeneratedChanged() { emitSignal(&QDeclarativeGeoAddress::isTextGeneratedChanged); }

private:
    void change(const QGeoAddress &address);

    QGeoAddress m_address;
};

// Location: a place, with its coordinate, address and the area it covers.
class QDeclarativeGeoLocation : public QObject {
    Q_OBJECT
    Q_PROPERTY(QGeoLocation location READ location WRITE setLocation)
    Q_PROPERTY(QDeclarativeGeoAddress *address READ address WRITE setAddress NOTIFY addressChanged)
    Q_PROPERTY(QGeoCoordinate coordinate READ coordinate WRITE setCoordinate NOTIFY coordinateChanged)
    Q_PROPERTY(QGeoShape boundingShape READ boundingShape WRITE setBoundingShape NOTIFY boundingShapeChanged)
    Q_PROPERTY(QVariantMap extendedAttributes READ extendedAttributes WRITE setExtendedAttributes NOTIFY
                   extendedAttributesChanged)
public:
    explicit QDeclarativeGeoLocation(QObject *parent = nullptr);
    explicit QDeclarativeGeoLocation(const QGeoLocation &location, QObject *parent = nullptr);

    QGeoLocation location() const;
    void setLocation(const QGeoLocation &location);
    QDeclarativeGeoAddress *address() const { return m_address; }
    void setAddress(QDeclarativeGeoAddress *address);
    QGeoCoordinate coordinate() const { return m_coordinate; }
    void setCoordinate(const QGeoCoordinate &coordinate);
    QGeoShape boundingShape() const { return m_boundingShape; }
    void setBoundingShape(const QGeoShape &shape);
    QVariantMap extendedAttributes() const { return m_attributes; }
    void setExtendedAttributes(const QVariantMap &attributes);

signals:
    void addressChanged() { emitSignal(&QDeclarativeGeoLocation::addressChanged); }
    void coordinateChanged() { emitSignal(&QDeclarativeGeoLocation::coordinateChanged); }
    void boundingShapeChanged() { emitSignal(&QDeclarativeGeoLocation::boundingShapeChanged); }
    void extendedAttributesChanged() { emitSignal(&QDeclarativeGeoLocation::extendedAttributesChanged); }

private:
    QPointer<QDeclarativeGeoAddress> m_address;
    QDeclarativeGeoAddress *m_ownAddress = nullptr;
    QGeoCoordinate m_coordinate;
    QGeoShape m_boundingShape;
    QVariantMap m_attributes;
};

// The QtPositioning singleton: makes coordinates and shapes, converts between shapes, and between coordinates
// and Web Mercator.
class QQuickPositioning : public QObject {
    Q_OBJECT
public:
    enum CoordinateFormat {
        Degrees,
        DegreesWithHemisphere,
        DegreesMinutes,
        DegreesMinutesWithHemisphere,
        DegreesMinutesSeconds,
        DegreesMinutesSecondsWithHemisphere
    };
    Q_ENUM(CoordinateFormat)

    enum ShapeType { UnknownType = 0, RectangleType = 1, PathType = 2, CircleType = 4, PolygonType = 8 };
    Q_ENUM(ShapeType)

    explicit QQuickPositioning(QObject *parent = nullptr);

    Q_INVOKABLE QGeoCoordinate coordinate() const;
    Q_INVOKABLE QGeoCoordinate coordinate(double latitude, double longitude) const;
    Q_INVOKABLE QGeoCoordinate coordinate(double latitude, double longitude, double altitude) const;
    Q_INVOKABLE QGeoShape shape() const;
    Q_INVOKABLE QGeoRectangle rectangle() const;
    Q_INVOKABLE QGeoRectangle rectangle(const QGeoCoordinate &center, double width, double height) const;
    Q_INVOKABLE QGeoRectangle rectangle(const QGeoCoordinate &topLeft, const QGeoCoordinate &bottomRight) const;
    Q_INVOKABLE QGeoRectangle rectangle(const QVariantList &coordinates) const;
    Q_INVOKABLE QGeoCircle circle() const;
    Q_INVOKABLE QGeoCircle circle(const QGeoCoordinate &center, double radius) const;
    Q_INVOKABLE QGeoPath path() const;
    Q_INVOKABLE QGeoPath path(const QVariantList &coordinates) const;
    Q_INVOKABLE QGeoPath path(const QVariantList &coordinates, double width) const;
    Q_INVOKABLE QGeoPolygon polygon() const;
    Q_INVOKABLE QGeoPolygon polygon(const QVariantList &perimeter) const;
    Q_INVOKABLE QGeoPolygon polygon(const QVariantList &perimeter, const QVariantList &holes) const;
    Q_INVOKABLE QGeoCircle shapeToCircle(const QGeoShape &shape) const;
    Q_INVOKABLE QGeoRectangle shapeToRectangle(const QGeoShape &shape) const;
    Q_INVOKABLE QGeoPath shapeToPath(const QGeoShape &shape) const;
    Q_INVOKABLE QGeoPolygon shapeToPolygon(const QGeoShape &shape) const;
    Q_INVOKABLE QPointF coordToMercator(const QGeoCoordinate &coordinate) const;
    Q_INVOKABLE QGeoCoordinate mercatorToCoord(const QPointF &mercator) const;
};

// The coordinates of a list that scripts pass: coordinates, or objects with a latitude and a longitude.
QList<QGeoCoordinate> qtPositioningCoordinates(const QVariantList &list);
