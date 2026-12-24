// MIT License - see LICENSE
#pragma once

#include <QtGui/qinputdevice.h>

class QEventPoint;
class QPointerEvent;

class QPointingDeviceUniqueId {
    Q_GADGET
    Q_PROPERTY(qint64 numericId READ numericId CONSTANT)
public:
    /*! Constructs an invalid identifier. */
    constexpr QPointingDeviceUniqueId() noexcept = default;

    static QPointingDeviceUniqueId fromNumericId(qint64 id);

    /*! Returns \c true if the identifier names a device, a pen or a token. */
    constexpr bool isValid() const noexcept { return m_numericId != -1; }
    /*! Returns the number that identifies the device, or -1 if the identifier is not valid. */
    qint64 numericId() const noexcept { return m_numericId; }

    /*! Returns \c true if \a lhs and \a rhs identify the same thing. */
    friend constexpr bool operator==(QPointingDeviceUniqueId lhs, QPointingDeviceUniqueId rhs) noexcept {
        return lhs.m_numericId == rhs.m_numericId;
    }
    /*! Returns \c true if \a lhs and \a rhs identify different things. */
    friend constexpr bool operator!=(QPointingDeviceUniqueId lhs, QPointingDeviceUniqueId rhs) noexcept {
        return lhs.m_numericId != rhs.m_numericId;
    }

private:
    qint64 m_numericId = -1;
};

class QPointingDevice : public QInputDevice {
    Q_OBJECT
    Q_PROPERTY(PointerType pointerType READ pointerType CONSTANT)
    Q_PROPERTY(int maximumPoints READ maximumPoints CONSTANT)
    Q_PROPERTY(int buttonCount READ buttonCount CONSTANT)
    Q_PROPERTY(QPointingDeviceUniqueId uniqueId READ uniqueId CONSTANT)
public:
    enum class PointerType {
        Unknown = 0,
        Generic = 0x0001,
        Finger = 0x0002,
        Pen = 0x0004,
        Eraser = 0x0008,
        Cursor = 0x0010,
        AllPointerTypes = 0x7FFF
    };
    Q_DECLARE_FLAGS(PointerTypes, PointerType)
    Q_FLAG(PointerTypes)
    Q_ENUM(PointerType)

    enum GrabTransition : quint8 {
        GrabPassive = 0x01,
        UngrabPassive = 0x02,
        CancelGrabPassive = 0x03,
        OverrideGrabPassive = 0x04,
        GrabExclusive = 0x10,
        UngrabExclusive = 0x20,
        CancelGrabExclusive = 0x30,
    };
    Q_ENUM(GrabTransition)

    explicit QPointingDevice(QObject *parent = nullptr);
    QPointingDevice(const QString &name, qint64 systemId, QInputDevice::DeviceType devType, PointerType pType,
                    Capabilities caps, int maxPoints, int buttonCount, const QString &seatName = QString(),
                    QPointingDeviceUniqueId uniqueId = QPointingDeviceUniqueId(), QObject *parent = nullptr);
    ~QPointingDevice() override;

    /*! Returns the kind of pointer that the device has: a finger, a pen, an eraser, or a generic pointer. */
    PointerType pointerType() const { return m_pointerType; }
    /*! Returns the largest number of points that the device reports at once: 1 for a mouse. */
    int maximumPoints() const { return m_maximumPoints; }
    /*! Returns the number of buttons of the device. */
    int buttonCount() const { return m_buttonCount; }
    /*! Returns the identifier of the device, such as the serial number of a pen; invalid if it has none. */
    QPointingDeviceUniqueId uniqueId() const { return m_uniqueId; }

    static const QPointingDevice *primaryPointingDevice(const QString &seatName = QString());

    bool operator==(const QPointingDevice &other) const;

signals:
    void grabChanged(QObject *grabber, QPointingDevice::GrabTransition transition, const QPointerEvent *event,
                     const QEventPoint &point);

private:
    PointerType m_pointerType = PointerType::Unknown;
    int m_maximumPoints = 0;
    int m_buttonCount = 0;
    QPointingDeviceUniqueId m_uniqueId;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QPointingDevice::PointerTypes)

QDebug operator<<(QDebug debug, const QPointingDevice *device);
