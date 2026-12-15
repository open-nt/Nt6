// MIT License - see LICENSE
#pragma once

#include <QtCore/qflags.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtTsn/qtsnclock.h>
#include <QtTsn/qtsnconfiguration.h>

class QTsnInterface {
public:
    enum Capability {
        NoCapabilities = 0x0,
        SoftwareTimestamps = 0x1,
        HardwareTransmitTimestamps = 0x2,
        HardwareReceiveTimestamps = 0x4,
        HardwareClock = 0x8,
        MultipleQueues = 0x10,
        HardwareScheduling = 0x20,
        HardwareCreditShaping = 0x40,
        HardwareLaunchTime = 0x80
    };
    Q_DECLARE_FLAGS(Capabilities, Capability)

    explicit QTsnInterface(const QString &name = QString());

    static QStringList interfaceNames();

    QString name() const;
    bool exists() const;
    int index() const;
    int transmitQueueCount() const;
    int receiveQueueCount() const;
    qint64 linkSpeed() const;
    int clockIndex() const;
    Capabilities capabilities() const;
    QTsnClock clock() const;

    bool setHardwareTimestamping(bool transmit, bool receive);
    bool apply(const QTsnConfiguration &configuration);
    bool reset();
    static QStringList trafficControlCommands(const QTsnConfiguration &configuration);

    QString errorString() const;

private:
    QString m_name;
    QString m_errorString;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QTsnInterface::Capabilities)
