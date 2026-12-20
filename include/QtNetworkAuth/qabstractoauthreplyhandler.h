// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtCore/qvariant.h>
#include <QtNetworkAuth/qabstractoauth.h>

class QNetworkReply;

class QAbstractOAuthReplyHandler : public QObject {
    Q_OBJECT

public:
    explicit QAbstractOAuthReplyHandler(QObject *parent = nullptr);
    ~QAbstractOAuthReplyHandler() override;

    virtual QString callback() const = 0;

public slots:
    virtual void networkReplyFinished(QNetworkReply *reply) = 0;

signals:
    /*!
        This signal is emitted with \a values, the parameters of the redirect that ended the authorization in
        the browser.
    */
    void callbackReceived(const QVariantMap &values) {
        emitSignal(&QAbstractOAuthReplyHandler::callbackReceived, values);
    }
    /*!
        This signal is emitted with \a tokens, the values of a reply of the token endpoint.
    */
    void tokensReceived(const QVariantMap &tokens) { emitSignal(&QAbstractOAuthReplyHandler::tokensReceived, tokens); }
    /*!
        This signal is emitted when a request to the token endpoint fails with \a error, described by
        \a errorString.
    */
    void tokenRequestErrorOccurred(QAbstractOAuth::Error error, const QString &errorString) {
        emitSignal(&QAbstractOAuthReplyHandler::tokenRequestErrorOccurred, error, errorString);
    }
    /*!
        This signal is emitted with \a data, the body of a reply of the token endpoint.
    */
    void replyDataReceived(const QByteArray &data) { emitSignal(&QAbstractOAuthReplyHandler::replyDataReceived, data); }
    /*!
        This signal is emitted with \a data, the raw query of the callback.
    */
    void callbackDataReceived(const QByteArray &data) {
        emitSignal(&QAbstractOAuthReplyHandler::callbackDataReceived, data);
    }
};
