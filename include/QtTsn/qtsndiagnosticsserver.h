// MIT License - see LICENSE
#pragma once

#include <QtCore/qjsonobject.h>
#include <QtCore/qobject.h>
#include <QtNetwork/qhostaddress.h>

class QUdpSocket;

class QTsnDiagnosticsServer : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString interfaceName READ interfaceName WRITE setInterfaceName)
    Q_PROPERTY(int maximumCycles READ maximumCycles WRITE setMaximumCycles)
public:
    static constexpr quint16 DefaultPort = 47480;

    explicit QTsnDiagnosticsServer(QObject *parent = nullptr);
    ~QTsnDiagnosticsServer() override;

    bool listen(const QHostAddress &address = QHostAddress(QHostAddress::AnyIPv4), quint16 port = DefaultPort);
    void close();
    bool isListening() const;
    quint16 serverPort() const;

    QString interfaceName() const;
    void setInterfaceName(const QString &name);
    int maximumCycles() const;
    void setMaximumCycles(int cycles);

    QJsonObject handleRequest(const QJsonObject &request, const QHostAddress &sender = QHostAddress());
    QString errorString() const;

Q_SIGNALS:
    void requestHandled(const QString &request, bool ok);

private:
    void readPending();

    QUdpSocket *m_socket = nullptr;
    QString m_interfaceName;
    QString m_errorString;
    int m_maximumCycles = 100000;
};
