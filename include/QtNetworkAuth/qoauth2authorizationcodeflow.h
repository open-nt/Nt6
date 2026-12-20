// MIT License - see LICENSE
#pragma once

#include <QtNetworkAuth/qabstractoauth2.h>

class QOAuth2AuthorizationCodeFlow : public QAbstractOAuth2 {
    Q_OBJECT
    Q_PROPERTY(QUrl accessTokenUrl READ accessTokenUrl WRITE setAccessTokenUrl NOTIFY accessTokenUrlChanged)

public:
    enum class PkceMethod : quint8 { S256, Plain, None = 255 };
    Q_ENUM(PkceMethod)

    explicit QOAuth2AuthorizationCodeFlow(QObject *parent = nullptr);
    explicit QOAuth2AuthorizationCodeFlow(QNetworkAccessManager *manager, QObject *parent = nullptr);
    QOAuth2AuthorizationCodeFlow(const QString &clientIdentifier, QNetworkAccessManager *manager,
                                 QObject *parent = nullptr);
    QOAuth2AuthorizationCodeFlow(const QUrl &authorizationUrl, const QUrl &accessTokenUrl,
                                 QNetworkAccessManager *manager, QObject *parent = nullptr);
    QOAuth2AuthorizationCodeFlow(const QString &clientIdentifier, const QUrl &authorizationUrl,
                                 const QUrl &accessTokenUrl, QNetworkAccessManager *manager, QObject *parent = nullptr);
    ~QOAuth2AuthorizationCodeFlow() override;

    QUrl accessTokenUrl() const;
    void setAccessTokenUrl(const QUrl &accessTokenUrl);
    void setPkceMethod(PkceMethod method, quint8 length = 43);
    PkceMethod pkceMethod() const;

public slots:
    void grant() override;
    void refreshAccessToken();

signals:
    /*!
        This signal is emitted when the access token URL changes to \a accessTokenUrl.
    */
    void accessTokenUrlChanged(const QUrl &accessTokenUrl) {
        emitSignal(&QOAuth2AuthorizationCodeFlow::accessTokenUrlChanged, accessTokenUrl);
    }

protected:
    QUrl buildAuthenticateUrl(const QMultiMap<QString, QVariant> &parameters = {});
    void requestAccessToken(const QString &code);
    void resourceOwnerAuthorization(const QUrl &url, const QMultiMap<QString, QVariant> &parameters = {}) override;
    void handleCallback(const QVariantMap &values) override;

private:
    PkceMethod m_pkceMethod = PkceMethod::S256;
    quint8 m_pkceLength = 43;
    QByteArray m_codeVerifier;
};
