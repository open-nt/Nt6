// MIT License - see LICENSE
#include "qrestconfprotocol_p.h"

#include <QtRestconf/qrestconfclient.h>
#include <QtRestconf/qrestconfeventstream.h>
#include <QtRestconf/qrestconfreply.h>
#include <QtRestconf/qrestconfyangpatch.h>

#include <QtCore/qjsondocument.h>
#include <QtCore/qtimer.h>
#include <QtCore/qxmlstream.h>
#include <QtNetwork/qauthenticator.h>
#include <QtNetwork/qnetworkaccessmanager.h>
#include <QtNetwork/qnetworkreply.h>
#include <QtNetwork/qnetworkrequest.h>
#include <QtYang/qyangcontext.h>

namespace {

QString withoutSlashes(QString path) {
    while (path.startsWith(QLatin1Char('/')))
        path.remove(0, 1);
    return path;
}

int effectivePort(const QUrl &url) { return url.port(url.scheme() == QLatin1String("https") ? 443 : 80); }

void addParameter(QString *query, const char *name, const QString &value) {
    if (!query->isEmpty())
        *query += QLatin1Char('&');
    *query += QString::fromLatin1(name) + QLatin1Char('=') + QString::fromLatin1(QUrl::toPercentEncoding(value));
}

QString readQuery(const QRestconfRequest &request) {
    QString query;
    if (request.content() != QtRestconf::Content::All)
        addParameter(&query, "content",
                     request.content() == QtRestconf::Content::Config ? QStringLiteral("config")
                                                                      : QStringLiteral("nonconfig"));
    if (request.depth() > 0)
        addParameter(&query, "depth", QString::number(request.depth()));
    if (!request.fields().isEmpty())
        addParameter(&query, "fields", request.fields());
    switch (request.withDefaults()) {
    case QtRestconf::WithDefaults::ServerDefault:
        break;
    case QtRestconf::WithDefaults::ReportAll:
        addParameter(&query, "with-defaults", QStringLiteral("report-all"));
        break;
    case QtRestconf::WithDefaults::Trim:
        addParameter(&query, "with-defaults", QStringLiteral("trim"));
        break;
    case QtRestconf::WithDefaults::Explicit:
        addParameter(&query, "with-defaults", QStringLiteral("explicit"));
        break;
    case QtRestconf::WithDefaults::ReportAllTagged:
        addParameter(&query, "with-defaults", QStringLiteral("report-all-tagged"));
        break;
    }
    return query;
}

QString insertQuery(const QRestconfRequest &request) {
    QString query;
    const QString point = QLatin1Char('/') + withoutSlashes(request.insertPoint());
    switch (request.insert()) {
    case QtRestconf::Insert::Last:
        break; // the default of the server
    case QtRestconf::Insert::First:
        addParameter(&query, "insert", QStringLiteral("first"));
        break;
    case QtRestconf::Insert::Before:
        addParameter(&query, "insert", QStringLiteral("before"));
        addParameter(&query, "point", point);
        break;
    case QtRestconf::Insert::After:
        addParameter(&query, "insert", QStringLiteral("after"));
        addParameter(&query, "point", point);
        break;
    }
    return query;
}

} // namespace

/*!
    \module NtRestconf
    \title Nt Restconf C++ Classes
    \brief A client of RESTCONF (RFC 8040), which configures network devices that have YANG models.
    \cmaketarget Nt::Restconf

    Nt Restconf reads and changes the configuration of switches, routers and other devices over HTTPS. QRestconfClient
    sends the requests, a QRestconfRequest names a resource and the options of a request, a QRestconfReply holds the
    answer, and a QRestconfEventStream receives notifications. The data is YANG instance data in JSON (RFC 7951).

    \code
    find_package(Nt6 REQUIRED COMPONENTS Restconf)
    target_link_libraries(app PRIVATE Nt::Restconf)
    \endcode

    See \l{Using Nt Restconf} for an introduction.
*/

/*!
    \class QRestconfClient
    \inmodule NtRestconf
    \since 6.6
    \brief The QRestconfClient class reads and changes the configuration of network devices with RESTCONF.

    RESTCONF (RFC 8040) gives HTTP access to the data that a device, such as a switch or a router, describes with
    YANG modules. The client sends requests to one server and returns a QRestconfReply for each:

    \code
    QRestconfClient client(QUrl("https://switch.example"));
    client.setCredentials("admin", password);
    QRestconfReply *reply = client.get(QRestconfRequest("ietf-interfaces:interfaces"));
    QObject::connect(reply, &QRestconfReply::finished, reply, [reply] {
        if (reply->isSuccessful())
            qDebug() << reply->data();
        else
            qWarning() << reply->errorString();
        reply->deleteLater();
    });
    \endcode

    get() reads a resource, post() creates one inside another, put() creates or replaces one, patch() merges data
    into one and deleteResource() deletes one. invoke() calls an operation, and subscribe() receives notifications.

    \section1 Security

    RESTCONF requires HTTPS. The certificate of the server is checked; for a device with a certificate of a private
    authority, add that authority to the configuration given to setSslConfiguration(), which also takes the
    certificate of a client that authenticates with one. An \c http URL is accepted, for a test network: everything
    then travels in clear text, the password too unless the server asks for Digest authentication.

    Only redirects to the same server are followed.

    \section1 JSON and XML

    The functions take and return data in JSON. A server may offer only XML: call setEncoding(), and give the client the
    YANG modules of the server with setSchema(). It then converts the data in both directions.

    \differences
    This class is part of Nt only; Qt has no RESTCONF support.
    \enddifferences

    \sa QRestconfRequest, QRestconfReply, QRestconfEventStream, {Using Nt Restconf}
*/

/*!
    Constructs a client with the given \a parent and no server.

    \sa setServerUrl()
*/
QRestconfClient::QRestconfClient(QObject *parent) : QObject(parent), m_manager(new QNetworkAccessManager(this)) {
    connect(m_manager, &QNetworkAccessManager::authenticationRequired, this,
            [this](QNetworkReply *reply, QAuthenticator *authenticator) {
                if (m_user.isEmpty() || !isOwnServer(reply->url()))
                    return;
                // The credentials went out already, as Basic, and were refused. Digest, which has a nonce, needs them
                // again; Basic does not: a second failure may lock the account.
                if (reply->request().hasRawHeader("Authorization") &&
                    !authenticator->option(QStringLiteral("nonce")).isValid())
                    return;
                authenticator->setUser(m_user);
                authenticator->setPassword(m_password);
            });
}

/*!
    Constructs a client for the server at \a serverUrl with the given \a parent.

    \sa setServerUrl()
*/
QRestconfClient::QRestconfClient(const QUrl &serverUrl, QObject *parent) : QRestconfClient(parent) {
    setServerUrl(serverUrl);
}

/*!
    Destroys the client with its replies and event streams.
*/
QRestconfClient::~QRestconfClient() = default;

/*!
    \fn QUrl QRestconfClient::serverUrl() const

    Returns the URL of the server: its scheme, host and port.

    \sa setServerUrl()
*/

/*!
    Sets the server to the scheme, host and port of \a url. A path in \a url becomes the rootPath(), and a user name
    and password the credentials. When the scheme, host or port changes, the credentials and the rootPath() of the
    server before, if there was one, are forgotten, so that they are not sent to the new one.

    \sa serverUrl(), setRootPath(), setCredentials()
*/
void QRestconfClient::setServerUrl(const QUrl &url) {
    if (!m_serverUrl.isEmpty() && (url.scheme() != m_serverUrl.scheme() || url.host() != m_serverUrl.host() || url.port() != m_serverUrl.port())) {
        m_user.clear();
        m_password.clear();
        m_rootPath = QStringLiteral("/restconf");
    }
    m_serverUrl = QUrl();
    m_serverUrl.setScheme(url.scheme());
    m_serverUrl.setHost(url.host());
    m_serverUrl.setPort(url.port());
    if (!withoutSlashes(url.path()).isEmpty())
        setRootPath(url.path(QUrl::FullyEncoded));
    if (!url.userName().isEmpty())
        setCredentials(url.userName(), url.password());
}

/*!
    \fn QString QRestconfClient::rootPath() const

    Returns the path of the RESTCONF root resource on the server. The default is \c /restconf.

    \sa setRootPath(), discover()
*/

/*!
    Sets the path of the RESTCONF root resource to \a path, percent-encoded.

    \sa rootPath(), discover()
*/
void QRestconfClient::setRootPath(const QString &path) {
    QString root = withoutSlashes(path);
    while (root.endsWith(QLatin1Char('/')))
        root.chop(1);
    m_rootPath = root.isEmpty() ? QString() : QLatin1Char('/') + root;
}

/*!
    \fn QString QRestconfClient::userName() const

    Returns the user name for the server.

    \sa setCredentials()
*/

/*!
    Sets the user name and password for the server to \a userName and \a password. Over HTTPS they go with each
    request (Basic authentication); a server that asks for Digest authentication gets that. Over HTTP they are sent
    only when the server asks. They are never sent to another server.

    \sa userName()
*/
void QRestconfClient::setCredentials(const QString &userName, const QString &password) {
    m_user = userName;
    m_password = password;
}

/*!
    \fn QSslConfiguration QRestconfClient::sslConfiguration() const

    Returns the TLS configuration of the requests.

    \sa setSslConfiguration()
*/

/*!
    \fn void QRestconfClient::setSslConfiguration(const QSslConfiguration &configuration)

    Sets the TLS configuration of the requests that follow to \a configuration, for example to trust a private
    certificate authority or to send a client certificate.

    \sa sslConfiguration()
*/

/*!
    \fn QtRestconf::Encoding QRestconfClient::encoding() const

    Returns the encoding of the data in requests and answers. The default is QtRestconf::Encoding::Json.

    \sa setEncoding()
*/

/*!
    \fn void QRestconfClient::setEncoding(QtRestconf::Encoding encoding)

    Sets the encoding of the data in requests and answers to \a encoding. With QtRestconf::Encoding::Xml, data given
    as a QJsonObject is converted with the schema(), and so are answers; data given as a QByteArray must be XML
    already, and QRestconfReply::body() has the answer as it came.

    \sa encoding(), setSchema()
*/

/*!
    \fn const QYangContext *QRestconfClient::schema() const

    Returns the YANG modules that XML is converted with, or a null pointer.

    \sa setSchema()
*/

/*!
    \fn void QRestconfClient::setSchema(const QYangContext *schema)

    Sets the YANG modules that XML is converted with to \a schema. The client does not take ownership: \a schema must
    exist as long as the client uses it. It is not needed for JSON.

    \sa schema(), setEncoding()
*/

/*!
    \fn int QRestconfClient::transferTimeout() const

    Returns after how many milliseconds without progress a request fails. The default is 30000.

    \sa setTransferTimeout()
*/

/*!
    \fn void QRestconfClient::setTransferTimeout(int timeout)

    Makes a request fail when nothing was sent or received for \a timeout milliseconds; 0 means never. It does not
    apply to event streams, which may be idle for long.

    \sa transferTimeout()
*/

/*!
    \fn QNetworkAccessManager *QRestconfClient::networkAccessManager() const

    Returns the network access manager that sends the requests, for example to set a proxy or to look at its
    \c sslErrors() signal. It belongs to the client.
*/

/*!
    Asks the server where its RESTCONF root resource is (RFC 8040, section 3.1), by reading
    \c /.well-known/host-meta. When the reply finishes without an error, rootPath() is set. Call it before the
    first request to a server whose root resource is not known; many use \c /restconf, the default.

    \sa rootPath()
*/
QRestconfReply *QRestconfClient::discover() {
    QUrl url = m_serverUrl;
    url.setPath(QStringLiteral("/.well-known/host-meta"));
    QNetworkRequest request = networkRequest(url, "application/xrd+xml");
    request.setTransferTimeout(m_transferTimeout);
    QNetworkReply *network = m_manager->get(request);
    auto *reply = new QRestconfReply(network, this);
    connect(network, &QNetworkReply::finished, reply, [this, reply] {
        reply->readResponse(QRestconfReply::Raw);
        if (reply->m_error == QtRestconf::Error::NoError) {
            const QString link = QtRestconfPrivate::restconfLink(reply->m_body);
            const QUrl root = m_serverUrl.resolved(QUrl(link));
            if (link.isNull())
                reply->fail(QtRestconf::Error::InvalidResponseError,
                            QStringLiteral("The host metadata names no RESTCONF resource"));
            else if (!isOwnServer(root))
                reply->fail(QtRestconf::Error::InvalidResponseError,
                            QStringLiteral("The RESTCONF resource is on another server: %1").arg(link));
            else
                setRootPath(root.path(QUrl::FullyEncoded));
        }
        reply->finish();
    });
    return reply;
}

/*!
    Reads the resource of \a request.

    What a server supports is data too: \c ietf-restconf-monitoring:restconf-state/capabilities lists its optional
    features, and \c ietf-yang-library:yang-library or, on older servers, \c ietf-yang-library:modules-state its YANG
    modules.
*/
QRestconfReply *QRestconfClient::get(const QRestconfRequest &request) { return send("GET", request); }

/*!
    Creates the resource in \a data inside the resource of \a request, and fails with the status 409 if it exists.
    \a data is an object with one member, the new resource. The URL of what was created is
    QRestconfReply::location().

    For the path of a YANG action, this calls the action, with its parameters in an \c input member.

    \sa put(), invoke()
*/
QRestconfReply *QRestconfClient::post(const QRestconfRequest &request, const QByteArray &data) {
    return send("POST", request, Body{data, QString(), mediaType()});
}

/*!
    \overload

    Creates the resource in \a data inside the resource of \a request.
*/
QRestconfReply *QRestconfClient::post(const QRestconfRequest &request, const QJsonObject &data) {
    return send("POST", request, encode(data, request.path()));
}

/*!
    Creates or replaces the resource of \a request with \a data, an object whose one member is the resource itself.
    Whatever the old resource held that \a data does not is gone.

    \sa patch(), post()
*/
QRestconfReply *QRestconfClient::put(const QRestconfRequest &request, const QByteArray &data) {
    return send("PUT", request, Body{data, QString(), mediaType()});
}

/*!
    \overload

    Creates or replaces the resource of \a request with \a data.
*/
QRestconfReply *QRestconfClient::put(const QRestconfRequest &request, const QJsonObject &data) {
    return send("PUT", request, encode(data, QtRestconfPrivate::parentPath(request.path())));
}

/*!
    Merges \a data into the resource of \a request, which must exist (a plain patch, RFC 8040, section 4.6.1).
    \a data is an object whose one member is the resource itself, with the nodes to change. Nodes that it leaves out
    stay as they are, entries of lists included.

    \sa put()
*/
QRestconfReply *QRestconfClient::patch(const QRestconfRequest &request, const QByteArray &data) {
    return send("PATCH", request, Body{data, QString(), mediaType()});
}

/*!
    \overload

    Merges \a data into the resource of \a request.
*/
QRestconfReply *QRestconfClient::patch(const QRestconfRequest &request, const QJsonObject &data) {
    return send("PATCH", request, encode(data, QtRestconfPrivate::parentPath(request.path())));
}

/*!
    \overload

    Carries out the edits of \a patch, whose targets are relative to the resource of \a request, all together or not
    at all (RFC 8072). If an edit fails, QRestconfReply::errors() has the reasons.
*/
QRestconfReply *QRestconfClient::patch(const QRestconfRequest &request, const QRestconfYangPatch &patch) {
    Body body;
    if (m_encoding == QtRestconf::Encoding::Json) {
        body.type = "application/yang-patch+json";
        body.bytes = QJsonDocument(patch.toJson()).toJson(QJsonDocument::Compact);
    } else if (!m_schema) {
        body.error = QStringLiteral("Data cannot be converted to XML without a schema");
    } else {
        body.type = "application/yang-patch+xml";
        body.bytes = patch.toXml(*m_schema, request.path(), &body.error);
    }
    return send("PATCH", request, body, m_encoding == QtRestconf::Encoding::Xml);
}

/*!
    Deletes the resource of \a request.
*/
QRestconfReply *QRestconfClient::deleteResource(const QRestconfRequest &request) { return send("DELETE", request); }

/*!
    Calls \a operation, a YANG \c rpc with the name of its module in front, such as \c ietf-system:system-restart.
    \a input holds its parameters, without the \c input member around them, which is added. QRestconfReply::output()
    returns the result.

    \sa post()
*/
QRestconfReply *QRestconfClient::invoke(const QString &operation, const QJsonObject &input) {
    const QString name = withoutSlashes(operation);
    // Without input there is no body, but some servers insist on its type all the same.
    Body body{QByteArray(), QString(), mediaType()};
    if (!input.isEmpty()) {
        const QString module = name.left(name.indexOf(QLatin1Char(':')) + 1);
        body = encode(QJsonObject{{module + QLatin1String("input"), input}}, name);
    }
    return track(networkRequest(resourceUrl(QLatin1String("operations/") + name), mediaType()), "POST", body, name,
                 false);
}

/*!
    Subscribes to the notifications of the event stream \a streamName; every server with notifications has one named
    \c NETCONF. The client first asks the server for the location of the stream in its encoding().

    If the server can replay notifications, \a startTime asks for those since then, and \a stopTime ends the stream
    when it is reached. \a stopTime needs a \a startTime.
*/
QRestconfEventStream *QRestconfClient::subscribe(const QString &streamName, const QDateTime &startTime,
                                                 const QDateTime &stopTime) {
    auto *stream = new QRestconfEventStream(this);
    const bool xml = m_encoding == QtRestconf::Encoding::Xml;
    const QRestconfRequest request(QLatin1String("ietf-restconf-monitoring:restconf-state/streams/") +
                                   QRestconfRequest::listEntry(QStringLiteral("stream"), {streamName}) +
                                   QLatin1String(xml ? "/access=xml/location" : "/access=json/location"));
    QRestconfReply *lookup = send("GET", request, Body(), xml);
    stream->setLookup(lookup);
    connect(lookup, &QRestconfReply::finished, stream, [this, stream, lookup, xml, startTime, stopTime] {
        stream->m_status = lookup->httpStatusCode();
        stream->m_errors = lookup->errors();
        if (!lookup->isSuccessful()) {
            stream->end(lookup->error(), lookup->errorString());
            return;
        }
        QString location = lookup->data().value(QLatin1String("ietf-restconf-monitoring:location")).toString();
        if (location.isEmpty())
            location = lookup->data().value(QLatin1String("location")).toString();
        if (xml) { // one element, for which no schema is needed
            QXmlStreamReader reader(lookup->body());
            if (reader.readNextStartElement())
                location = reader.readElementText().trimmed();
        }
        if (location.isEmpty()) {
            stream->end(QtRestconf::Error::InvalidResponseError,
                        QStringLiteral("The server gives no location for the event stream"));
            return;
        }
        stream->drop();
        openStream(stream, lookup->url().resolved(QUrl(location)), startTime, stopTime);
    });
    return stream;
}

/*!
    \overload

    Subscribes to the notifications of the event stream at \a location, as \c ietf-restconf-monitoring:restconf-state
    gives it for the encoding(), from \a startTime until \a stopTime if they are valid. The credentials go with
    the request only if \a location is on the serverUrl().
*/
QRestconfEventStream *QRestconfClient::subscribe(const QUrl &location, const QDateTime &startTime,
                                                 const QDateTime &stopTime) {
    auto *stream = new QRestconfEventStream(this);
    openStream(stream, location, startTime, stopTime);
    return stream;
}

void QRestconfClient::openStream(QRestconfEventStream *stream, const QUrl &location, const QDateTime &startTime,
                                 const QDateTime &stopTime) {
    QString query = location.query(QUrl::FullyEncoded);
    if (startTime.isValid())
        addParameter(&query, "start-time", startTime.toUTC().toString(Qt::ISODateWithMs));
    if (stopTime.isValid())
        addParameter(&query, "stop-time", stopTime.toUTC().toString(Qt::ISODateWithMs));
    QUrl url = location;
    if (!query.isEmpty())
        url.setQuery(query);
    QNetworkRequest request = networkRequest(url, "text/event-stream");
    request.setRawHeader("Cache-Control", "no-cache");
    stream->m_xml = m_encoding == QtRestconf::Encoding::Xml;
    stream->m_schema = m_schema;
    stream->setNetworkReply(m_manager->get(request));
}

// The URL of `path`, which is percent-encoded and below the root resource.
QUrl QRestconfClient::resourceUrl(const QString &path, const QString &query) const {
    QUrl url = m_serverUrl;
    url.setPath(m_rootPath + QLatin1Char('/') + path, QUrl::TolerantMode);
    if (!query.isEmpty())
        url.setQuery(query);
    return url;
}

bool QRestconfClient::isOwnServer(const QUrl &url) const {
    return url.scheme() == m_serverUrl.scheme() && url.host() == m_serverUrl.host() &&
           effectivePort(url) == effectivePort(m_serverUrl);
}

QNetworkRequest QRestconfClient::networkRequest(const QUrl &url, const QByteArray &accept) const {
    QNetworkRequest request(url);
    request.setRawHeader("Accept", accept);
    request.setRedirectPolicy(QNetworkRequest::SameOriginRedirectPolicy);
#ifndef QT_NO_SSL
    request.setSslConfiguration(m_sslConfiguration);
#endif
    if (!m_user.isEmpty() && url.scheme() == QLatin1String("https") && isOwnServer(url))
        request.setRawHeader("Authorization", "Basic " + (m_user + QLatin1Char(':') + m_password).toUtf8().toBase64());
    return request;
}

QByteArray QRestconfClient::mediaType() const {
    return m_encoding == QtRestconf::Encoding::Json ? "application/yang-data+json" : "application/yang-data+xml";
}

// The body for `data`, which is in the node at `path`.
QRestconfClient::Body QRestconfClient::encode(const QJsonObject &data, const QString &path) const {
    Body body;
    body.type = mediaType();
    if (m_encoding == QtRestconf::Encoding::Json)
        body.bytes = QJsonDocument(data).toJson(QJsonDocument::Compact);
    else if (!m_schema)
        body.error = QStringLiteral("Data cannot be converted to XML without a schema");
    else
        body.bytes = m_schema->toXml(data, path, &body.error);
    return body;
}

QRestconfReply *QRestconfClient::send(const QByteArray &verb, const QRestconfRequest &request, const Body &body,
                                      bool raw) {
    QString query;
    if (verb == "GET")
        query = readQuery(request);
    else if (verb == "POST" || verb == "PUT")
        query = insertQuery(request);
    const QString path = withoutSlashes(request.path());
    QString resource =
        request.datastore().isEmpty() ? QStringLiteral("data") : QLatin1String("ds/") + request.datastore();
    if (!path.isEmpty())
        resource += QLatin1Char('/') + path;
    QNetworkRequest message = networkRequest(resourceUrl(resource, query), mediaType());
    if (!request.ifMatch().isEmpty())
        message.setRawHeader("If-Match", request.ifMatch());
    if (!request.ifNoneMatch().isEmpty())
        message.setRawHeader("If-None-Match", request.ifNoneMatch());
    // An answer holds the resource itself, except that of an action, which is reached with POST.
    return track(message, verb, body, verb == "POST" ? path : QtRestconfPrivate::parentPath(path), raw);
}

QRestconfReply *QRestconfClient::track(QNetworkRequest request, const QByteArray &verb, const Body &body,
                                       const QString &path, bool raw) {
    if (!body.error.isEmpty()) {
        auto *failed = new QRestconfReply(nullptr, this);
        failed->m_url = request.url();
        failed->fail(QtRestconf::Error::InvalidRequestError, body.error);
        QTimer::singleShot(0, failed, [failed] { failed->finish(); });
        return failed;
    }
    request.setTransferTimeout(m_transferTimeout);
    if (!body.type.isEmpty())
        request.setRawHeader("Content-Type", body.type);
    QNetworkReply *network = m_manager->sendCustomRequest(request, verb, body.bytes);
    auto *reply = new QRestconfReply(network, this);
    const QRestconfReply::Decoding decoding = raw                                       ? QRestconfReply::Raw
                                              : m_encoding == QtRestconf::Encoding::Xml ? QRestconfReply::FromXml
                                                                                        : QRestconfReply::FromJson;
    connect(network, &QNetworkReply::finished, reply, [this, reply, decoding, path] {
        reply->readResponse(decoding, m_schema, path);
        reply->finish();
    });
    return reply;
}

#include "moc_qrestconfclient.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
