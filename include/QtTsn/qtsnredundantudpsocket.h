// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtNetwork/qhostaddress.h>
#include <QtTsn/qtsnsequencerecovery.h>
#include <QtTsn/qtsnudpsocket.h>

#include <memory>
#include <vector>

class QTsnRedundantUdpSocket {
public:
    static constexpr int HeaderSize = 6;
    static constexpr int MaximumPaths = 8;

    QTsnRedundantUdpSocket();
    ~QTsnRedundantUdpSocket();
    QTsnRedundantUdpSocket(const QTsnRedundantUdpSocket &) = delete;
    QTsnRedundantUdpSocket &operator=(const QTsnRedundantUdpSocket &) = delete;

    int addPath(const QHostAddress &bindAddress, quint16 localPort, const QString &interfaceName = QString());
    void setDestination(int path, const QHostAddress &address, quint16 port);
    int pathCount() const;
    QTsnUdpSocket *path(int index) const;
    void close();

    quint16 nextSequenceNumber() const;
    void setNextSequenceNumber(quint16 sequenceNumber);
    QTsnSequenceRecovery &recovery();
    const QTsnSequenceRecovery &recovery() const;

    qint64 writeDatagram(const char *data, qint64 size, qint64 launchTime = -1);
    qint64 readDatagram(char *data, qint64 maxSize, int *path = nullptr, qint64 *timestamp = nullptr,
                        quint16 *sequenceNumber = nullptr);
    bool waitForReadyRead(int msecs);

    quint64 failedPathWrites() const;
    quint64 malformedDatagrams() const;
    QString errorString() const;

private:
    struct Path {
        std::unique_ptr<QTsnUdpSocket> socket;
        QHostAddress destination;
        quint16 port = 0;
    };

    std::vector<Path> m_paths;
    QTsnSequenceRecovery m_recovery;
    QByteArray m_buffer;
    QString m_errorString;
    quint64 m_failedWrites = 0;
    quint64 m_malformed = 0;
    int m_nextRead = 0;
    quint16 m_sequence = 0;
};
