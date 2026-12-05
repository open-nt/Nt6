// MIT License - see LICENSE
#pragma once

#include <QtCore/qmetatype.h>
#include <QtCore/qobjectdefs.h>
#include <QtCore/qstring.h>
#include <QtCore/qvariant.h>
#include <QtPositioning/qgeocoordinate.h>

#include <memory>

class QGeoManeuver {
    Q_GADGET
    Q_PROPERTY(bool valid READ isValid)
    Q_PROPERTY(QGeoCoordinate position READ position)
    Q_PROPERTY(QString instructionText READ instructionText)
    Q_PROPERTY(InstructionDirection direction READ direction)
    Q_PROPERTY(int timeToNextInstruction READ timeToNextInstruction)
    Q_PROPERTY(qreal distanceToNextInstruction READ distanceToNextInstruction)
    Q_PROPERTY(QGeoCoordinate waypoint READ waypoint)
    Q_PROPERTY(QVariantMap extendedAttributes READ extendedAttributes)

public:
    enum InstructionDirection {
        NoDirection,
        DirectionForward,
        DirectionBearRight,
        DirectionLightRight,
        DirectionRight,
        DirectionHardRight,
        DirectionUTurnRight,
        DirectionUTurnLeft,
        DirectionHardLeft,
        DirectionLeft,
        DirectionLightLeft,
        DirectionBearLeft
    };
    Q_ENUM(InstructionDirection)

    QGeoManeuver();
    QGeoManeuver(const QGeoManeuver &other) noexcept;
    QGeoManeuver(QGeoManeuver &&other) noexcept;
    ~QGeoManeuver();
    QGeoManeuver &operator=(const QGeoManeuver &other);
    QGeoManeuver &operator=(QGeoManeuver &&other) noexcept;
    void swap(QGeoManeuver &other) noexcept { d.swap(other.d); }

    /*! Returns \c true if \a lhs and \a rhs are the same maneuver. */
    friend bool operator==(const QGeoManeuver &lhs, const QGeoManeuver &rhs) { return lhs.equals(rhs); }
    /*! Returns \c true if \a lhs and \a rhs differ. */
    friend bool operator!=(const QGeoManeuver &lhs, const QGeoManeuver &rhs) { return !lhs.equals(rhs); }

    bool isValid() const;
    void setPosition(const QGeoCoordinate &position);
    QGeoCoordinate position() const;
    void setInstructionText(const QString &instructionText);
    QString instructionText() const;
    void setDirection(InstructionDirection direction);
    InstructionDirection direction() const;
    void setTimeToNextInstruction(int secs);
    int timeToNextInstruction() const;
    void setDistanceToNextInstruction(qreal distance);
    qreal distanceToNextInstruction() const;
    void setWaypoint(const QGeoCoordinate &coordinate);
    QGeoCoordinate waypoint() const;
    void setExtendedAttributes(const QVariantMap &extendedAttributes);
    QVariantMap extendedAttributes() const;

private:
    bool equals(const QGeoManeuver &other) const;
    struct Data;
    std::shared_ptr<Data> d;
    Data &detach();
};

Q_DECLARE_METATYPE(QGeoManeuver)
