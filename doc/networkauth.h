// MIT License - see LICENSE
//
// Overview page about Nt Network Authorization for the NDoc documentation. This file holds only a documentation
// comment and is not part of the library.

/*!
    \page nt-networkauth.html
    \title Using Nt Network Authorization
    \ingroup guides
    \brief Signing a user in to a web service with OAuth 2.0: the authorization code flow with PKCE, and the device
    flow for devices without a browser.

    Nt Network Authorization is the OAuth 2.0 part of Qt Network Authorization. An application gets an access
    token for a user of a web service, without seeing the user's password, refreshes it before it expires, and
    adds it to its requests. It needs only Nt Network. Link with \c Nt::NetworkAuth (or \c Qt6::NetworkAuth).

    \section1 Signing in with a browser

    QOAuth2AuthorizationCodeFlow sends the user to the service's sign-in page and takes the code the service sends
    back. A QOAuthHttpServerReplyHandler listens on the loopback address for the redirect; register its callback(),
    such as \c{http://127.0.0.1:1234/}, as a redirect URI of the application at the service:

    \code
    auto *flow = new QOAuth2AuthorizationCodeFlow(this);
    flow->setAuthorizationUrl(QUrl("https://auth.example.com/authorize"));
    flow->setTokenUrl(QUrl("https://auth.example.com/token"));
    flow->setClientIdentifier("my-app");
    flow->setRequestedScopeTokens({"openid", "profile", "offline_access"});
    flow->setReplyHandler(new QOAuthHttpServerReplyHandler(1234, this));
    flow->setAutoRefresh(true);

    connect(flow, &QAbstractOAuth::authorizeWithBrowser, &QDesktopServices::openUrl);
    connect(flow, &QAbstractOAuth::granted, this, [flow] { qDebug() << "signed in, id token" << flow->idToken(); });
    connect(flow, &QAbstractOAuth::requestFailed, this, [](QAbstractOAuth::Error e) { qWarning() << e; });
    flow->grant();
    \endcode

    The flow sends a random state and checks it when the browser comes back, and uses PKCE with \c S256, so that
    a public client, which cannot keep a secret, needs none. When the scope holds \c openid, a nonce goes with
    the request; idToken() holds the ID token the service returns. The service's errors come with
    QAbstractOAuth2::serverReportedErrorOccurred().

    \section1 Signing in on a device without a browser

    A television, a panel or a command line tool uses QOAuth2DeviceAuthorizationFlow: it shows a short code, the
    user enters it on a phone, and the flow polls the service until the user has agreed:

    \code
    auto *flow = new QOAuth2DeviceAuthorizationFlow(this);
    flow->setAuthorizationUrl(QUrl("https://auth.example.com/device"));
    flow->setTokenUrl(QUrl("https://auth.example.com/token"));
    flow->setClientIdentifier("my-panel");
    connect(flow, &QOAuth2DeviceAuthorizationFlow::authorizeWithUserCode, this,
            [](const QUrl &url, const QString &code, const QUrl &complete) {
                showCode(url, code);   // or a QR code of complete, when the service gives one
            });
    flow->grant();
    \endcode

    \section1 Using the token

    prepareRequest() adds the \c{Authorization: Bearer} header to a request; createAuthenticatedUrl() puts the
    token in the query instead, for the services that want that:

    \code
    QNetworkRequest request(QUrl("https://api.example.com/me"));
    flow->prepareRequest(&request, "GET");
    manager->get(request);
    \endcode

    With autoRefresh(), the flow refreshes the token refreshLeadTime() before it expires; without it,
    accessTokenAboutToExpire() tells the application to call refreshTokens().

    \section1 Changing the requests

    setModifyParametersFunction() changes the parameters of each stage, such as adding \c prompt=consent to the
    sign-in page or an \c audience to the token request. setNetworkRequestModifier() changes the requests to the
    token endpoint, such as adding a header the service needs.

    \section1 Differences from Qt

    There is no OAuth 1 (QOAuth1 and QOAuth1Signature), no QOAuthUriSchemeReplyHandler for redirects to custom
    URL schemes, and no implicit grant, which OAuth 2.1 drops. The reply handler serves HTTP only.

    \sa QOAuth2AuthorizationCodeFlow, QOAuth2DeviceAuthorizationFlow, QOAuthHttpServerReplyHandler
*/
