// MIT License - see LICENSE
#pragma once

#include <QtNetwork/qhostaddress.h>
#include <QtNetworkAuth/qoauthoobreplyhandler.h>

class QTcpServer;
class QTcpSocket;

class QOAuthHttpServerReplyHandler : public QOAuthOobReplyHandler {
    Q_OBJECT

public:
    explicit QOAuthHttpServerReplyHandler(QObject *parent = nullptr);
    explicit QOAuthHttpServerReplyHandler(quint16 port, QObject *parent = nullptr);
    QOAuthHttpServerReplyHandler(const QHostAddress &address, quint16 port, QObject *parent = nullptr);
    ~QOAuthHttpServerReplyHandler() override;

    QString callback() const override;

    QString callbackPath() const;
    void setCallbackPath(const QString &path);
    QString callbackText() const;
    void setCallbackText(const QString &text);
    QString callbackHost() const;
    void setCallbackHost(const QString &host);
    quint16 port() const;

    bool listen(const QHostAddress &address = QHostAddress(QHostAddress::LocalHost), quint16 port = 0);
    void close();
    bool isListening() const;

private:
    void readRequest(QTcpSocket *socket);

    QTcpServer *m_server;
    QString m_path = QStringLiteral("/");
    QString m_text = QStringLiteral("Callback received. Feel free to close this page.");
    QString m_host;
};
