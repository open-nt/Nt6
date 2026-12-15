// MIT License - see LICENSE
#pragma once

#include <QtCore/qflags.h>
#include <QtCore/qstring.h>
#include <QtNetwork/qhostaddress.h>
#include <QtTsn/qtsnclock.h>

class QTsnUdpSocket {
public:
    enum SocketError {
        NoError,
        AddressInUseError,
        PermissionError,
        UnsupportedError,
        NotBoundError,
        WouldBlockError,
        MessageTooLargeError,
        NetworkError,
        UnknownError
    };

    enum LaunchTimeOption { NoLaunchTimeOption = 0x0, DeadlineMode = 0x1, ReportErrors = 0x2 };
    Q_DECLARE_FLAGS(LaunchTimeOptions, LaunchTimeOption)

    enum TimestampOption {
        NoTimestamps = 0x0,
        SoftwareReceiveTimestamps = 0x1,
        HardwareReceiveTimestamps = 0x2,
        SoftwareTransmitTimestamps = 0x4,
        HardwareTransmitTimestamps = 0x8
    };
    Q_DECLARE_FLAGS(TimestampOptions, TimestampOption)

    struct TransmitTimestamp {
        quint32 id = 0;
        qint64 time = -1;
        bool hardware = false;
    };

    static constexpr int MaximumPendingTimestamps = 64;

    QTsnUdpSocket();
    ~QTsnUdpSocket();
    QTsnUdpSocket(const QTsnUdpSocket &) = delete;
    QTsnUdpSocket &operator=(const QTsnUdpSocket &) = delete;

    bool bind(const QHostAddress &address = QHostAddress(QHostAddress::AnyIPv4), quint16 port = 0);
    void close();
    bool isValid() const;
    int socketDescriptor() const;
    quint16 localPort() const;

    bool bindToInterface(const QString &interfaceName);
    bool setPriority(int priority);
    int priority() const;
    bool setLaunchTime(const QTsnClock &clock, LaunchTimeOptions options = ReportErrors);
    bool isLaunchTimeEnabled() const;
    bool setTimestamping(TimestampOptions options);
    TimestampOptions timestamping() const;

    qint64 writeDatagram(const char *data, qint64 size, const QHostAddress &address, quint16 port,
                         qint64 launchTime = -1);
    qint64 readDatagram(char *data, qint64 maxSize, QHostAddress *address = nullptr, quint16 *port = nullptr,
                        qint64 *timestamp = nullptr);
    bool waitForReadyRead(int msecs);
    int takeLaunchTimeErrors();
    quint32 lastTransmitId() const;
    qsizetype takeTransmitTimestamps(TransmitTimestamp *timestamps, qsizetype maxCount);
    quint64 lostTransmitTimestamps() const;

    SocketError error() const;
    QString errorString() const;

private:
    bool fail(SocketError error, int code, const char *what);
    void drainErrorQueue();

    int m_fd = -1;
    int m_family = 0;
    int m_priority = 0;
    int m_clockId = -1;
    TimestampOptions m_timestamping;
    quint32 m_transmitCount = 0;
    int m_pendingLaunchTimeErrors = 0;
    int m_pendingCount = 0;
    quint64 m_lostTimestamps = 0;
    TransmitTimestamp m_pending[MaximumPendingTimestamps];
    SocketError m_error = NoError;
    QString m_errorString;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QTsnUdpSocket::LaunchTimeOptions)
Q_DECLARE_OPERATORS_FOR_FLAGS(QTsnUdpSocket::TimestampOptions)
