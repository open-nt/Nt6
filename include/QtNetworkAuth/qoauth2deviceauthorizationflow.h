// MIT License - see LICENSE
#pragma once

#include <QtNetworkAuth/qabstractoauth2.h>

class QNetworkReply;

class QOAuth2DeviceAuthorizationFlow : public QAbstractOAuth2 {
    Q_OBJECT
    Q_PROPERTY(QString userCode READ userCode NOTIFY userCodeChanged)
    Q_PROPERTY(QUrl verificationUrl READ verificationUrl NOTIFY verificationUrlChanged)
    Q_PROPERTY(QUrl completeVerificationUrl READ completeVerificationUrl NOTIFY completeVerificationUrlChanged)
    Q_PROPERTY(bool polling READ isPolling NOTIFY pollingChanged)
    Q_PROPERTY(QDateTime userCodeExpirationAt READ userCodeExpirationAt NOTIFY userCodeExpirationAtChanged)

public:
    explicit QOAuth2DeviceAuthorizationFlow(QObject *parent = nullptr);
    explicit QOAuth2DeviceAuthorizationFlow(QNetworkAccessManager *manager, QObject *parent = nullptr);
    ~QOAuth2DeviceAuthorizationFlow() override;

    QString userCode() const;
    QUrl verificationUrl() const;
    QUrl completeVerificationUrl() const;
    bool isPolling() const;
    QDateTime userCodeExpirationAt() const;

public slots:
    void grant() override;
    bool startTokenPolling();
    void stopTokenPolling();

signals:
    /*!
        This signal is emitted when the user should go to \a verificationUrl and enter \a userCode, or open
        \a completeVerificationUrl, which holds the code, if the server gave one.
    */
    void authorizeWithUserCode(const QUrl &verificationUrl, const QString &userCode,
                               const QUrl &completeVerificationUrl) {
        emitSignal(&QOAuth2DeviceAuthorizationFlow::authorizeWithUserCode, verificationUrl, userCode,
                   completeVerificationUrl);
    }
    /*!
        This signal is emitted when the user code changes to \a userCode.
    */
    void userCodeChanged(const QString &userCode) {
        emitSignal(&QOAuth2DeviceAuthorizationFlow::userCodeChanged, userCode);
    }
    /*!
        This signal is emitted when the verification URL changes to \a verificationUrl.
    */
    void verificationUrlChanged(const QUrl &verificationUrl) {
        emitSignal(&QOAuth2DeviceAuthorizationFlow::verificationUrlChanged, verificationUrl);
    }
    /*!
        This signal is emitted when the complete verification URL changes to \a completeVerificationUrl.
    */
    void completeVerificationUrlChanged(const QUrl &completeVerificationUrl) {
        emitSignal(&QOAuth2DeviceAuthorizationFlow::completeVerificationUrlChanged, completeVerificationUrl);
    }
    /*!
        This signal is emitted when polling for the token starts or stops, as \a polling tells.
    */
    void pollingChanged(bool polling) { emitSignal(&QOAuth2DeviceAuthorizationFlow::pollingChanged, polling); }
    /*!
        This signal is emitted when the expiration of the user code changes to \a expiration.
    */
    void userCodeExpirationAtChanged(const QDateTime &expiration) {
        emitSignal(&QOAuth2DeviceAuthorizationFlow::userCodeExpirationAtChanged, expiration);
    }

protected:
    void handleTokens(const QVariantMap &tokens) override;

private:
    void authorizationReplyFinished(QNetworkReply *reply);
    void poll();
    void setPolling(bool polling);

    QString m_userCode;
    QByteArray m_deviceCode;
    QUrl m_verificationUrl;
    QUrl m_completeVerificationUrl;
    QDateTime m_userCodeExpiration;
    QTimer m_pollTimer;
    int m_interval = 5;
    bool m_polling = false;
};
