// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qrect.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>

class QDebug;

class QInputDevice : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(DeviceType type READ type CONSTANT)
    Q_PROPERTY(Capabilities capabilities READ capabilities CONSTANT)
    Q_PROPERTY(qint64 systemId READ systemId CONSTANT)
    Q_PROPERTY(QString seatName READ seatName CONSTANT)
    Q_PROPERTY(QRect availableVirtualGeometry READ availableVirtualGeometry NOTIFY availableVirtualGeometryChanged)
public:
    enum class DeviceType {
        Unknown = 0x0000,
        Mouse = 0x0001,
        TouchScreen = 0x0002,
        TouchPad = 0x0004,
        Puck = 0x0008,
        Stylus = 0x0010,
        Airbrush = 0x0020,
        Keyboard = 0x1000,
        AllDevices = 0x7FFFFFFF
    };
    Q_DECLARE_FLAGS(DeviceTypes, DeviceType)
    Q_FLAG(DeviceTypes)
    Q_ENUM(DeviceType)

    enum class Capability {
        None = 0,
        Position = 0x0001,
        Area = 0x0002,
        Pressure = 0x0004,
        Velocity = 0x0008,
        NormalizedPosition = 0x0020,
        MouseEmulation = 0x0040,
        PixelScroll = 0x0080,
        Scroll = 0x0100,
        Hover = 0x0200,
        Rotation = 0x0400,
        XTilt = 0x0800,
        YTilt = 0x1000,
        TangentialPressure = 0x2000,
        ZPosition = 0x4000,
        All = 0x7FFFFFFF
    };
    Q_DECLARE_FLAGS(Capabilities, Capability)
    Q_FLAG(Capabilities)
    Q_ENUM(Capability)

    explicit QInputDevice(QObject *parent = nullptr);
    QInputDevice(const QString &name, qint64 systemId, DeviceType type, const QString &seatName = QString(),
                 QObject *parent = nullptr);
    ~QInputDevice() override;

    QString name() const { return m_name; }
    DeviceType type() const { return m_type; }
    Capabilities capabilities() const { return m_capabilities; }
    bool hasCapability(Capability cap) const { return m_capabilities.testFlag(cap); }
    qint64 systemId() const { return m_systemId; }
    QString seatName() const { return m_seatName; }
    QRect availableVirtualGeometry() const;

    static QList<const QInputDevice *> devices();
    static QStringList seatNames();
    static const QInputDevice *primaryKeyboard(const QString &seatName = QString());

    bool operator==(const QInputDevice &other) const;

signals:
    /*!
        This signal is emitted when the area of the screens that the device can reach changes to \a area.
    */
    void availableVirtualGeometryChanged(QRect area) {
        emitSignal(&QInputDevice::availableVirtualGeometryChanged, area);
    }

protected:
    /*!
        \internal
        Sets the capabilities of the device to \a capabilities; used by the constructors of subclasses.
    */
    void setCapabilities(Capabilities capabilities) { m_capabilities = capabilities; }

private:
    friend struct QInputDevicePrivate;
    QString m_name;
    QString m_seatName;
    qint64 m_systemId = 0;
    DeviceType m_type = DeviceType::Unknown;
    Capabilities m_capabilities;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QInputDevice::DeviceTypes)
Q_DECLARE_OPERATORS_FOR_FLAGS(QInputDevice::Capabilities)

QDebug operator<<(QDebug debug, const QInputDevice *device);
