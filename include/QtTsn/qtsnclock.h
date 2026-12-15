// MIT License - see LICENSE
#pragma once

#include <QtCore/qglobal.h>
#include <QtCore/qstring.h>

#include <memory>

class QTsnClockData;

class QTsnClock {
public:
    QTsnClock();
    ~QTsnClock();
    QTsnClock(const QTsnClock &other);
    QTsnClock &operator=(const QTsnClock &other);
    QTsnClock(QTsnClock &&other) noexcept;
    QTsnClock &operator=(QTsnClock &&other) noexcept;

    static QTsnClock systemClock();
    static QTsnClock fromDevice(const QString &device);
    static QTsnClock fromInterface(const QString &interfaceName);

    bool isValid() const;
    bool isHardwareClock() const;
    QString deviceName() const;
    int nativeClockId() const;
    QString errorString() const;

    qint64 now() const;
    qint64 offsetFromSystemClock(qint64 *uncertainty = nullptr) const;

    friend bool operator==(const QTsnClock &a, const QTsnClock &b) noexcept;
    friend bool operator!=(const QTsnClock &a, const QTsnClock &b) noexcept { return !(a == b); }

private:
    friend class QTsnCycleTimer;
    friend class QTsnUdpSocket;
    explicit QTsnClock(std::shared_ptr<const QTsnClockData> data);
    std::shared_ptr<const QTsnClockData> d;
};
