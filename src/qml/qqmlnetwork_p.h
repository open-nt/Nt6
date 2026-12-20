// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qstring.h>
#include <QtCore/qtimer.h>
#include <QtCore/qurl.h>
#include <QtCore/qvariant.h>

#include <utility>

class QNetworkReply;
class QQmlEngine;

namespace QtQmlPrivate {

class EngineData;
class TypeRegistry;

// Defines XMLHttpRequest in the global object of the engine's runtime.
void installXmlHttpRequest(EngineData *data);
// Registers the QtNetwork module ("import QtNetwork"): the NetworkInformation singleton.
void registerNetworkModule(TypeRegistry *registry);

} // namespace QtQmlPrivate

// The object behind "new XMLHttpRequest()": its properties and methods are those of the web's XMLHttpRequest;
// the handlers (onreadystatechange, onload...) are properties that scripts set on its wrapper.
class QQmlXMLHttpRequest : public QObject {
    Q_OBJECT
    Q_PROPERTY(int readyState READ readyState)
    Q_PROPERTY(int status READ status)
    Q_PROPERTY(QString statusText READ statusText)
    Q_PROPERTY(QString responseText READ responseText)
    Q_PROPERTY(QVariant response READ response)
    Q_PROPERTY(QVariant responseXML READ responseXML)
    Q_PROPERTY(QString responseURL READ responseURL)
    Q_PROPERTY(QString responseType READ responseType WRITE setResponseType)
    Q_PROPERTY(int timeout READ timeout WRITE setTimeout)
    Q_PROPERTY(bool withCredentials READ withCredentials WRITE setWithCredentials)
    Q_PROPERTY(int UNSENT READ unsent CONSTANT)
    Q_PROPERTY(int OPENED READ opened CONSTANT)
    Q_PROPERTY(int HEADERS_RECEIVED READ headersReceived CONSTANT)
    Q_PROPERTY(int LOADING READ loading CONSTANT)
    Q_PROPERTY(int DONE READ done CONSTANT)

public:
    enum State { Unsent = 0, Opened = 1, HeadersReceived = 2, Loading = 3, Done = 4 };

    QQmlXMLHttpRequest(QtQmlPrivate::EngineData *data, QObject *parent = nullptr);
    ~QQmlXMLHttpRequest() override;

    int readyState() const { return m_state; }
    int status() const { return m_status; }
    QString statusText() const { return m_statusText; }
    QString responseText() const;
    QVariant response() const;
    QVariant responseXML() const { return QVariant::fromValue(nullptr); }
    QString responseURL() const { return m_responseUrl.toString(); }
    QString responseType() const { return m_responseType; }
    void setResponseType(const QString &type);
    int timeout() const { return m_timeout; }
    void setTimeout(int ms) { m_timeout = ms > 0 ? ms : 0; }
    bool withCredentials() const { return m_withCredentials; }
    void setWithCredentials(bool on) { m_withCredentials = on; }
    int unsent() const { return Unsent; }
    int opened() const { return Opened; }
    int headersReceived() const { return HeadersReceived; }
    int loading() const { return Loading; }
    int done() const { return Done; }

    Q_INVOKABLE void open(const QString &method, const QString &url);
    Q_INVOKABLE void open(const QString &method, const QString &url, bool async);
    Q_INVOKABLE void open(const QString &method, const QString &url, bool async, const QString &user);
    Q_INVOKABLE void open(const QString &method, const QString &url, bool async, const QString &user,
                          const QString &password);
    Q_INVOKABLE void setRequestHeader(const QString &name, const QString &value);
    Q_INVOKABLE void send();
    Q_INVOKABLE void send(const QVariant &body);
    Q_INVOKABLE void abort();
    Q_INVOKABLE QVariant getResponseHeader(const QString &name) const;
    Q_INVOKABLE QString getAllResponseHeaders() const;
    Q_INVOKABLE void overrideMimeType(const QString &mime) { m_mimeOverride = mime; }

private:
    void reset();
    void setState(State state);
    void dispatch(const char *handler);
    void readReply();
    void finishReply();
    void fail(const char *handler, const QString &warning);
    void complete(const char *handler);
    void sendLocal();
    void keepAlive(bool on);

    QtQmlPrivate::EngineData *m_data;
    QPointer<QQmlEngine> m_engine;
    QString m_location; // the document that made it, for warnings
    QPointer<QNetworkReply> m_reply;
    QTimer m_timer;
    State m_state = Unsent;
    QString m_method;
    QUrl m_url;
    QString m_user;
    QString m_password;
    bool m_async = true;
    bool m_sent = false;
    bool m_kept = false;
    bool m_withCredentials = false;
    int m_timeout = 0;
    QList<std::pair<QByteArray, QByteArray>> m_requestHeaders;
    QList<std::pair<QByteArray, QByteArray>> m_responseHeaders;
    int m_status = 0;
    QString m_statusText;
    QUrl m_responseUrl;
    QByteArray m_body;
    QString m_responseType;
    QString m_mimeOverride;
};

// The NetworkInformation singleton of "import QtNetwork": QNetworkInformation for scripts, with its enumerations.
class QQmlNetworkInformation : public QObject {
    Q_OBJECT
    Q_PROPERTY(Reachability reachability READ reachability NOTIFY reachabilityChanged)
    Q_PROPERTY(bool isBehindCaptivePortal READ isBehindCaptivePortal NOTIFY isBehindCaptivePortalChanged)
    Q_PROPERTY(TransportMedium transportMedium READ transportMedium NOTIFY transportMediumChanged)
    Q_PROPERTY(bool isMetered READ isMetered NOTIFY isMeteredChanged)
    Q_PROPERTY(QString backendName READ backendName CONSTANT)

public:
    enum class Reachability { Unknown, Disconnected, Local, Site, Online };
    Q_ENUM(Reachability)
    enum class TransportMedium { Unknown, Ethernet, Cellular, WiFi, Bluetooth };
    Q_ENUM(TransportMedium)

    explicit QQmlNetworkInformation(QObject *parent = nullptr);
    ~QQmlNetworkInformation() override;

    Reachability reachability() const;
    bool isBehindCaptivePortal() const;
    TransportMedium transportMedium() const;
    bool isMetered() const;
    QString backendName() const;

signals:
    void reachabilityChanged() { emitSignal(&QQmlNetworkInformation::reachabilityChanged); }
    void isBehindCaptivePortalChanged() { emitSignal(&QQmlNetworkInformation::isBehindCaptivePortalChanged); }
    void transportMediumChanged() { emitSignal(&QQmlNetworkInformation::transportMediumChanged); }
    void isMeteredChanged() { emitSignal(&QQmlNetworkInformation::isMeteredChanged); }
};
