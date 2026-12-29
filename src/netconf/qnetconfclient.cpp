// MIT License - see LICENSE
#include "qnetconfprotocol_p.h"

#include <QtNetconf/qnetconfclient.h>
#include <QtNetconf/qnetconfreply.h>

#include <QtCore/qfile.h>
#include <QtCore/qtemporarydir.h>
#include <QtCore/qtimer.h>
#ifndef QT_NO_PROCESS
#include <QtCore/qprocess.h>
#endif
#include <QtNetwork/qabstractsocket.h>
#ifndef QT_NO_SSL
#include <QtNetwork/qsslsocket.h>
#endif

using namespace QtNetconfPrivate;

namespace {

const QLatin1String BaseNamespace("urn:ietf:params:xml:ns:netconf:base:1.0");
const QLatin1String Base10("urn:ietf:params:netconf:base:1.0");
const QLatin1String Base11("urn:ietf:params:netconf:base:1.1");
constexpr qsizetype MaximumDiagnostics = 4096;

QByteArray escaped(const QString &text) { return text.toHtmlEscaped().toUtf8(); }

// A prefix of a namespace, the NCName of XML (ASCII only), so that it cannot add attributes to an element.
bool isPrefix(const QString &text) {
    if (text.isEmpty())
        return false;
    for (qsizetype i = 0; i < text.size(); ++i) {
        const char16_t c = text.at(i).unicode();
        const bool letter = (c >= u'a' && c <= u'z') || (c >= u'A' && c <= u'Z') || c == u'_';
        if (!letter && (i == 0 || !((c >= u'0' && c <= u'9') || c == u'-' || c == u'.')))
            return false;
    }
    return true;
}

QByteArray element(const char *name, const QByteArray &content) {
    return content.isEmpty() ? '<' + QByteArray(name) + "/>"
                             : '<' + QByteArray(name) + '>' + content + "</" + name + '>';
}

QByteArray optional(const char *name, const QString &text) {
    return text.isEmpty() ? QByteArray() : element(name, escaped(text));
}

QByteArray datastore(const char *role, QtNetconf::Datastore store) {
    return element(role, store == QtNetconf::Datastore::Running     ? "<running/>"
                         : store == QtNetconf::Datastore::Candidate ? "<candidate/>"
                                                                    : "<startup/>");
}

QByteArray dateTime(const char *name, const QDateTime &time) {
    return time.isValid() ? element(name, time.toUTC().toString(Qt::ISODateWithMs).toUtf8()) : QByteArray();
}

} // namespace

/*!
    \module NtNetconf
    \title Nt Netconf C++ Classes
    \brief A client of NETCONF (RFC 6241), which configures network devices.
    \cmaketarget Nt::Netconf

    Nt Netconf reads and changes the configuration of switches, routers and other devices over SSH or TLS.
    QNetconfClient holds the session and sends the requests, and a QNetconfReply holds each answer. The data is XML; Nt
    Yang converts it from and to JSON.

    \code
    find_package(Nt6 REQUIRED COMPONENTS Netconf)
    target_link_libraries(app PRIVATE Nt::Netconf)
    \endcode

    See \l{Using Nt Netconf} for an introduction.
*/

/*!
    \class QNetconfFilter
    \inmodule NtNetconf
    \since 6.6
    \brief The QNetconfFilter class selects the part of the data that a NETCONF server returns.

    A subtree filter is XML with the nodes to return (RFC 6241, section 6). It converts from a QByteArray:

    \code
    client.get(QByteArray("<interfaces xmlns=\"urn:ietf:params:xml:ns:yang:ietf-interfaces\"/>"));
    \endcode

    Servers with the capability \c :xpath also take an XPath expression.

    \differences
    This class is part of Nt only; Qt has no NETCONF support.
    \enddifferences

    \sa QNetconfClient::get(), QNetconfClient::getConfig()
*/

/*!
    \fn QNetconfFilter::QNetconfFilter()

    Constructs a filter that lets everything through.
*/

/*!
    \fn QNetconfFilter::QNetconfFilter(const QByteArray &subtree)

    Constructs a filter from the XML elements in \a subtree.
*/

/*!
    Returns a filter that selects the nodes of the XPath \a expression. \a namespaces holds the XML namespaces of the
    prefixes in it.
*/
QNetconfFilter QNetconfFilter::xpath(const QString &expression, const QMap<QString, QString> &namespaces) {
    QNetconfFilter filter;
    filter.m_xpath = expression;
    filter.m_namespaces = namespaces;
    return filter;
}

/*!
    \fn bool QNetconfFilter::isEmpty() const

    Returns \c true if the filter lets everything through; otherwise returns \c false.
*/

/*!
    Returns the \c filter element of a request, or an empty byte array if the filter is empty.
*/
QByteArray QNetconfFilter::toXml() const {
    if (m_xpath.isEmpty())
        return m_subtree.isEmpty() ? QByteArray() : "<filter type=\"subtree\">" + m_subtree + "</filter>";
    QByteArray result = "<filter type=\"xpath\"";
    for (auto it = m_namespaces.constBegin(); it != m_namespaces.constEnd(); ++it)
        if (isPrefix(it.key()))
            result += " xmlns:" + it.key().toUtf8() + "=\"" + escaped(it.value()) + '"';
    return result + " select=\"" + escaped(m_xpath) + "\"/>";
}

/*!
    \class QNetconfClient
    \inmodule NtNetconf
    \since 6.6
    \brief The QNetconfClient class configures network devices with NETCONF.

    NETCONF (RFC 6241) is the protocol with which switches, routers and other devices that have YANG models are
    configured. A client has a session with one server. When connected() is emitted, requests can be sent; each
    returns a QNetconfReply:

    \code
    auto *client = new QNetconfClient(this);
    client->setUserName("admin");
    connect(client, &QNetconfClient::connected, this, [client] {
        QNetconfReply *reply = client->getConfig(QtNetconf::Datastore::Running);
        connect(reply, &QNetconfReply::finished, reply, [reply] {
            qDebug() << (reply->isSuccessful() ? reply->data() : reply->errorString().toUtf8());
            reply->deleteLater();
        });
    });
    connect(client, &QNetconfClient::errorOccurred, this, [client] { qWarning() << client->errorString(); });
    client->connectToHost("switch.example");
    \endcode

    Requests can be sent without waiting for the answers to earlier ones; the server carries them out in order.

    \section1 SSH and TLS

    connectToHost() uses SSH, which every server has, by running the \c ssh program of OpenSSH. The keys, the agent,
    \c ~/.ssh/config and the known hosts of the user apply as they do in a terminal. The host key must be known, since
    nobody can be asked: log in once with \c ssh, or decide otherwise with setSshArguments().

    connectToHostEncrypted() uses TLS (RFC 7589), where both sides have certificates, and needs no other program.
    connectToDevice() uses a connection that is made already.

    \differences
    This class is part of Nt only; Qt has no NETCONF support. Data is not checked against YANG modules; see
    QYangContext. SSH is not available on Windows, where Nt cannot run programs yet, and needs an \c ssh program
    elsewhere.
    \enddifferences

    \sa QNetconfReply, {Using Nt Netconf}
*/

/*!
    Constructs a client with the given \a parent and no session.
*/
QNetconfClient::QNetconfClient(QObject *parent)
    : QObject(parent), m_reader(std::make_unique<MessageReader>()), m_helloTimer(new QTimer(this)) {
    m_helloTimer->setSingleShot(true);
    connect(m_helloTimer, &QTimer::timeout, this,
            [this] { end(QtNetconf::Error::TimeoutError, QStringLiteral("The server did not answer in time")); });
}

/*!
    Destroys the client with its replies, and drops the session.
*/
QNetconfClient::~QNetconfClient() {
    for (QNetconfReply *reply : std::as_const(m_pending))
        reply->m_client = nullptr;
    dropDevice();
#ifndef QT_NO_PROCESS
    // ssh was told to end and does so at once; a program in its place may need more than that.
    const auto processes = findChildren<QProcess *>();
    for (QProcess *process : processes) {
        if (!process->waitForFinished(500)) {
            process->kill();
            process->waitForFinished(500);
        }
    }
#endif
}

/*!
    \fn QString QNetconfClient::userName() const

    Returns the user name for SSH.

    \sa setUserName()
*/

/*!
    \fn void QNetconfClient::setUserName(const QString &userName)

    Sets the user name for SSH to \a userName. If it is empty, \c ssh takes the one of its configuration, or that of the
    user who runs the program.

    \sa userName()
*/

/*!
    \fn void QNetconfClient::setPassword(const QString &password)

    Sets the password for SSH to \a password. Without one, \c ssh logs in with the user's keys, which is preferable.
    With one, keys are not tried. The password goes to \c ssh in its environment, which other programs of the same
    user can read while it runs. OpenSSH 8.4 or later is needed.

    \sa setUserName()
*/

/*!
    \fn QString QNetconfClient::sshProgram() const

    Returns the program that connectToHost() runs. The default is \c ssh.

    \sa setSshProgram()
*/

/*!
    \fn void QNetconfClient::setSshProgram(const QString &program)

    Sets the program that connectToHost() runs to \a program. It must take the arguments of OpenSSH.

    \sa sshProgram()
*/

/*!
    \fn QStringList QNetconfClient::sshArguments() const

    Returns the further arguments for the \c ssh program.

    \sa setSshArguments()
*/

/*!
    \fn void QNetconfClient::setSshArguments(const QStringList &arguments)

    Sets further arguments for the \c ssh program to \a arguments. They come first and win over those that the client
    gives, for example \c{{"-o", "StrictHostKeyChecking=accept-new"}} to accept the key of a host that is seen for the
    first time, or \c{{"-i", "/etc/app/id_ed25519"}} for a key.

    \sa sshArguments()
*/

/*!
    \fn QSslConfiguration QNetconfClient::sslConfiguration() const

    Returns the TLS configuration of connectToHostEncrypted().

    \sa setSslConfiguration()
*/

/*!
    \fn void QNetconfClient::setSslConfiguration(const QSslConfiguration &configuration)

    Sets the TLS configuration of connectToHostEncrypted() to \a configuration. Servers tell users apart by the
    certificate in it.

    \sa sslConfiguration()
*/

/*!
    \fn int QNetconfClient::replyTimeout() const

    Returns how many milliseconds to wait for an answer. The default is 60000.

    \sa setReplyTimeout()
*/

/*!
    \fn void QNetconfClient::setReplyTimeout(int timeout)

    Sets how long to wait for the session to begin, and for the answer to each request, to \a timeout milliseconds; 0
    means for ever. After a request has failed for this reason the session goes on.

    \sa replyTimeout()
*/

bool QNetconfClient::begin() {
    if (m_state != QtNetconf::State::Unconnected) {
        qWarning("QNetconfClient: there is a session already");
        return false;
    }
    m_state = QtNetconf::State::Connecting;
    m_error = QtNetconf::Error::NoError;
    m_errorString.clear();
    m_capabilities.clear();
    m_diagnostics.clear();
    m_sessionId = 0;
    m_nextId = 1;
    m_reader = std::make_unique<MessageReader>();
    if (m_replyTimeout > 0)
        m_helloTimer->start(m_replyTimeout);
    return true;
}

void QNetconfClient::attach(QIODevice *device, bool owned) {
    m_device = device;
    m_deviceOwned = owned;
    connect(device, &QIODevice::readyRead, this, [this] { readMessages(); });
}

/*!
    Begins a session with \a host over SSH at \a port. connected() or errorOccurred() follows.

    \sa connectToHostEncrypted(), close()
*/
void QNetconfClient::connectToHost(const QString &host, quint16 port) {
    if (!begin())
        return;
#ifdef QT_NO_PROCESS
    Q_UNUSED(host)
    Q_UNUSED(port)
    QTimer::singleShot(0, this, [this] {
        end(QtNetconf::Error::ConnectionError, QStringLiteral("SSH is not available on this platform"));
    });
#else
    auto *process = new QProcess(this);
    QStringList arguments = m_sshArguments;
    arguments +=
        {QStringLiteral("-T"), QStringLiteral("-x"), QStringLiteral("-a"), QStringLiteral("-p"), QString::number(port)};
    if (!m_user.isEmpty())
        arguments += {QStringLiteral("-l"), m_user};
    const auto option = [&arguments](const char *text) {
        arguments += {QStringLiteral("-o"), QString::fromLatin1(text)};
    };
    option("ClearAllForwardings=yes");
    option("ServerAliveInterval=30");
    option("LogLevel=ERROR"); // what it writes becomes errorString(); banners and advice do not belong there
    if (m_password.isEmpty()) {
        option("BatchMode=yes");
    } else {
        // ssh takes a password only from a terminal or from a program; the program is a script that prints it. A
        // question about the host key would go to that script too, so there must be none.
        option("StrictHostKeyChecking=yes");
        option("PreferredAuthentications=password,keyboard-interactive");
        option("NumberOfPasswordPrompts=1");
        m_askPass = std::make_unique<QTemporaryDir>();
        const QString script = m_askPass->filePath(QStringLiteral("askpass"));
        QFile file(script);
        if (file.open(QIODevice::WriteOnly)) {
            file.write("#!/bin/sh\nprintf '%s\\n' \"$NT_NETCONF_PASSWORD\"\n");
            file.close();
        }
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert(QStringLiteral("SSH_ASKPASS"), script);
        environment.insert(QStringLiteral("SSH_ASKPASS_REQUIRE"), QStringLiteral("force"));
        environment.insert(QStringLiteral("NT_NETCONF_PASSWORD"), m_password);
        process->setProcessEnvironment(environment);
    }
    arguments += {QStringLiteral("-s"), QStringLiteral("--"), host, QStringLiteral("netconf")};

    attach(process, true);
    connect(process, &QProcess::readyReadStandardError, this, [this, process] {
        m_diagnostics = (m_diagnostics + process->readAllStandardError()).right(MaximumDiagnostics);
    });
    connect(process, &QProcess::started, this, [this] { sendHello(); });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            end(QtNetconf::Error::ConnectionError,
                QStringLiteral("%1 could not be started: %2").arg(process->program(), process->errorString()));
    });
    connect(process, &QProcess::finished, this, [this, process] {
        m_diagnostics += process->readAllStandardError();
        if (readMessages())
            end(QtNetconf::Error::ConnectionError, connectionError());
    });
    process->start(m_sshProgram, arguments);
#endif
}

#ifndef QT_NO_SSL
/*!
    Begins a session with \a host over TLS at \a port. connected() or errorOccurred() follows.

    \sa setSslConfiguration(), connectToHost(), close()
*/
void QNetconfClient::connectToHostEncrypted(const QString &host, quint16 port) {
    if (!begin())
        return;
    auto *socket = new QSslSocket(this);
    socket->setSslConfiguration(m_sslConfiguration);
    attach(socket, true);
    connect(socket, &QSslSocket::encrypted, this, [this] { sendHello(); });
    connect(socket, &QAbstractSocket::errorOccurred, this, [this, socket] {
        if (readMessages()) // what came before the end
            end(QtNetconf::Error::ConnectionError, socket->errorString());
    });
    connect(socket, &QAbstractSocket::disconnected, this, [this] {
        if (readMessages())
            end(QtNetconf::Error::ConnectionError, connectionError());
    });
    socket->connectToHostEncrypted(host, port);
}
#endif

/*!
    Begins a session over \a device, which is connected to a server already, such as a channel of an SSH library. The
    client does not own \a device and leaves it open at the end.

    \sa connectToHost()
*/
void QNetconfClient::connectToDevice(QIODevice *device) {
    if (!begin())
        return;
    attach(device, false);
    const auto ended = [this] {
        if (readMessages())
            end(QtNetconf::Error::ConnectionError, connectionError());
    };
    connect(device, &QIODevice::readChannelFinished, this, ended);
    connect(device, &QIODevice::aboutToClose, this, ended);
    connect(device, &QObject::destroyed, this, ended);
    const QPointer<QNetconfClient> guard(this);
    sendHello();
    if (guard) // a slot of messageSent() may have deleted the client
        QTimer::singleShot(0, this, [this] { readMessages(); }); // what has arrived before
}

QString QNetconfClient::connectionError() const {
    const QString said = QString::fromUtf8(m_diagnostics).trimmed();
    return said.isEmpty() ? QStringLiteral("The server closed the connection") : said;
}

void QNetconfClient::sendHello() {
    send("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<hello xmlns=\"" + QByteArray(BaseNamespace.latin1()) +
         "\"><capabilities><capability>" + Base10.latin1() + "</capability><capability>" + Base11.latin1() +
         "</capability></capabilities></hello>");
}

void QNetconfClient::send(const QByteArray &message) {
    if (!m_device)
        return;
    m_device->write(frame(message, m_reader->isChunked()));
    messageSent(message);
}

/*!
    Ends the session: asks the server to close it, which it does after answering the requests before, and emits
    disconnected(). Without a session, does what abort() does.

    \sa abort()
*/
void QNetconfClient::close() {
    if (m_state == QtNetconf::State::Closing)
        return;
    if (m_state != QtNetconf::State::Connected) {
        abort();
        return;
    }
    m_state = QtNetconf::State::Closing; // before sending, so that a slot of messageSent() sees it
    const QPointer<QNetconfClient> guard(this);
    QNetconfReply *reply = request("<close-session/>", {}, true);
    if (!guard)
        return;
    connect(reply, &QNetconfReply::finished, this, [this, reply] {
        reply->deleteLater();
        end(QtNetconf::Error::NoError, QString());
    });
}

/*!
    Drops the connection at once. Requests that are not answered fail. Emits disconnected() if there was a session.

    \sa close()
*/
void QNetconfClient::abort() { end(QtNetconf::Error::NoError, QString()); }

void QNetconfClient::dropDevice() {
    QIODevice *device = m_device;
    m_device = nullptr;
    m_askPass.reset();
    if (!device)
        return;
    device->disconnect(this);
    if (!m_deviceOwned)
        return;
#ifndef QT_NO_PROCESS
    if (auto *process = qobject_cast<QProcess *>(device)) {
        if (process->state() != QProcess::NotRunning) {
            // It goes when it has ended, so that nothing waits for it here.
            connect(process, &QProcess::finished, process, &QObject::deleteLater);
            process->closeWriteChannel();
            process->terminate();
            return;
        }
    }
#endif
    if (auto *socket = qobject_cast<QAbstractSocket *>(device))
        socket->abort();
    device->deleteLater();
}

void QNetconfClient::end(QtNetconf::Error error, const QString &text) {
    if (m_state == QtNetconf::State::Unconnected)
        return;
    const bool had = m_state != QtNetconf::State::Connecting;
    // A server may close the connection instead of answering the request to do so.
    if (m_state == QtNetconf::State::Closing)
        error = QtNetconf::Error::NoError;
    m_state = QtNetconf::State::Unconnected;
    m_helloTimer->stop();
    dropDevice();
    m_error = error;
    m_errorString = error == QtNetconf::Error::NoError ? QString() : text;

    const QPointer<QNetconfClient> guard(this);
    while (guard && !m_pending.isEmpty())
        m_pending.first()->finish(error == QtNetconf::Error::NoError ? QtNetconf::Error::ConnectionError : error,
                                  text.isEmpty() ? QStringLiteral("The session has ended") : text);
    if (guard && error != QtNetconf::Error::NoError)
        errorOccurred(error);
    if (guard && had)
        disconnected();
}

bool QNetconfClient::readMessages() {
    if (!m_device)
        return true;
    const QPointer<QNetconfClient> guard(this);
    const QPointer<QIODevice> device = m_device;
    m_reader->append(device->readAll());
    QByteArray message;
    while (m_reader->next(&message)) {
        messageReceived(message);
        if (!guard || !m_device || m_device != device)
            return !guard.isNull(); // a slot ended the session
        handle(Message::parse(message));
        if (!guard || !m_device || m_device != device)
            return !guard.isNull(); // a slot ended the session
    }
    if (!m_reader->error().isEmpty())
        end(QtNetconf::Error::ProtocolError, m_reader->error());
    return !guard.isNull();
}

void QNetconfClient::handle(const Message &message) {
    const bool greeting = m_state == QtNetconf::State::Connecting;
    if (message.kind == Message::Invalid || greeting != (message.kind == Message::Hello)) {
        end(QtNetconf::Error::ProtocolError,
            message.error.isEmpty() ? QStringLiteral("The server sent a message out of turn")
                                    : QStringLiteral("The server sent a malformed message: %1").arg(message.error));
        return;
    }
    if (greeting) {
        m_helloTimer->stop();
        m_capabilities = message.capabilities;
        m_sessionId = message.sessionId;
        const bool chunked = m_capabilities.contains(Base11);
        if ((!chunked && !m_capabilities.contains(Base10)) || m_sessionId == 0) {
            end(QtNetconf::Error::ProtocolError, QStringLiteral("The server's greeting names no version or session"));
            return;
        }
        m_reader->setChunked(chunked);
        m_askPass.reset();
        m_state = QtNetconf::State::Connected;
        connected();
        return;
    }
    if (message.kind == Message::Notification) {
        notificationReceived(message.content, message.eventTime);
        return;
    }
    for (QNetconfReply *reply : std::as_const(m_pending)) {
        // An error about a request that the server could not read has no message ID; it is about the oldest one.
        if (message.hasMessageId && reply->m_id != message.messageId)
            continue;
        reply->m_errors = message.errors;
        reply->m_data = message.content;
        reply->m_text = message.text;
        for (const QNetconfError &error : message.errors) {
            if (error.isWarning())
                continue;
            reply->finish(QtNetconf::Error::ServerError, error.message().isEmpty() ? error.tag() : error.message());
            return;
        }
        reply->finish(QtNetconf::Error::NoError, QString());
        return;
    }
    // The answer to a request that was abandoned.
}

/*!
    \fn QtNetconf::State QNetconfClient::state() const

    Returns the state of the session.
*/

/*!
    \fn QtNetconf::Error QNetconfClient::error() const

    Returns why the last session failed, or QtNetconf::Error::NoError.

    \sa errorString()
*/

/*!
    \fn QString QNetconfClient::errorString() const

    Returns a message about the failure of the last session. If \c ssh ended it, this is what \c ssh said.

    \sa error()
*/

/*!
    \fn quint32 QNetconfClient::sessionId() const

    Returns the number that the server gave the session.
*/

/*!
    \fn QStringList QNetconfClient::capabilities() const

    Returns what the server can do, as URIs. Servers of YANG 1.0 list their modules here as well.

    \sa hasCapability()
*/

/*!
    Returns \c true if the server has \a capability; otherwise returns \c false. \a capability is a URI, or the short
    form of a capability of NETCONF, such as \c{:candidate:1.0}, or \c{:candidate} for any version. Parameters of the
    server's URI, after a question mark, do not matter.

    \sa capabilities()
*/
bool QNetconfClient::hasCapability(const QString &capability) const {
    const bool brief = capability.startsWith(QLatin1Char(':'));
    const QString wanted = brief ? QLatin1String("urn:ietf:params:netconf:capability") + capability : capability;
    for (const QString &own : m_capabilities) {
        if (own == wanted || own.startsWith(wanted + QLatin1Char('?')) ||
            (brief && own.startsWith(wanted + QLatin1Char(':'))))
            return true;
    }
    return false;
}

/*!
    Sends \a operation, the XML element of any operation, such as one of the device's own, and returns the reply. The
    functions below are shorthands for the operations of NETCONF.

    If there is no session or \a operation is not well formed, the reply fails with QtNetconf::Error::RequestError.
*/
QNetconfReply *QNetconfClient::rpc(const QByteArray &operation) { return request(operation, {}, false); }

// Sends operation, into which the caller's XML fragment has been put. The fragment must be well-formed on its own, so
// that it cannot end the elements around it and add operations of its own.
QNetconfReply *QNetconfClient::request(const QByteArray &operation, const QByteArray &fragment, bool closing) {
    auto *reply = new QNetconfReply(this);
    reply->m_id = QString::number(m_nextId++);
    const QByteArray message = "<rpc xmlns=\"" + QByteArray(BaseNamespace.latin1()) + "\" message-id=\"" +
                               reply->m_id.toLatin1() + "\">" + operation + "</rpc>";
    QString problem;
    const QByteArray wrapped = "<x xmlns=\"" + QByteArray(BaseNamespace.latin1()) + "\">" + fragment + "</x>";
    if (m_state != (closing ? QtNetconf::State::Closing : QtNetconf::State::Connected))
        problem = QStringLiteral("There is no session");
    else if (problem = fragment.isEmpty() ? QString() : wellFormedError(wrapped),
             problem = problem.isEmpty() ? wellFormedError(message) : problem;
             !problem.isEmpty())
        problem = QStringLiteral("The request is not well-formed XML: %1").arg(problem);
    else if (!m_reader->isChunked() && message.contains("]]>]]>"))
        problem = QStringLiteral("NETCONF 1.0 cannot carry the characters ]]>]]>");
    if (!problem.isEmpty()) {
        QTimer::singleShot(0, reply, [reply, problem] { reply->finish(QtNetconf::Error::RequestError, problem); });
        return reply;
    }
    reply->m_client = this;
    m_pending.append(reply);
    if (m_replyTimeout > 0) {
        reply->m_timer = new QTimer(reply);
        reply->m_timer->setSingleShot(true);
        connect(reply->m_timer, &QTimer::timeout, reply, [reply] {
            reply->m_timer->deleteLater(); // not from its own signal
            reply->m_timer = nullptr;
            reply->finish(QtNetconf::Error::TimeoutError, QStringLiteral("The server did not answer in time"));
        });
        reply->m_timer->start(m_replyTimeout);
    }
    send(message);
    return reply;
}

/*!
    Reads the running configuration and the state of the device, limited to \a filter.

    \sa getConfig()
*/
QNetconfReply *QNetconfClient::get(const QNetconfFilter &filter) {
    return request(element("get", filter.toXml()), filter.toXml(), false);
}

/*!
    Reads the configuration \a source, limited to \a filter.

    \sa get(), editConfig()
*/
QNetconfReply *QNetconfClient::getConfig(QtNetconf::Datastore source, const QNetconfFilter &filter) {
    return request(element("get-config", datastore("source", source) + filter.toXml()), filter.toXml(), false);
}

/*!
    Changes the configuration \a target with the XML elements in \a config. \a operation says what happens to nodes in
    it that have no \c operation attribute, and \a option what happens when a part fails.

    Many servers have the running configuration changed only through the candidate: edit QtNetconf::Datastore::Candidate
    and call commit().

    \sa commit(), QYangContext::toXml()
*/
QNetconfReply *QNetconfClient::editConfig(QtNetconf::Datastore target, const QByteArray &config,
                                          QtNetconf::DefaultOperation operation, QtNetconf::ErrorOption option) {
    QByteArray content = datastore("target", target);
    if (operation != QtNetconf::DefaultOperation::Merge)
        content += element("default-operation", operation == QtNetconf::DefaultOperation::Replace ? "replace" : "none");
    if (option != QtNetconf::ErrorOption::StopOnError)
        content += element("error-option", option == QtNetconf::ErrorOption::ContinueOnError ? "continue-on-error"
                                                                                             : "rollback-on-error");
    return request(element("edit-config", content + element("config", config)), config, false);
}

/*!
    Replaces the configuration \a target with the configuration \a source, for example the startup configuration with
    the running one.
*/
QNetconfReply *QNetconfClient::copyConfig(QtNetconf::Datastore source, QtNetconf::Datastore target) {
    return rpc(element("copy-config", datastore("target", target) + datastore("source", source)));
}

/*!
    Deletes the configuration \a target. The running configuration cannot be deleted.
*/
QNetconfReply *QNetconfClient::deleteConfig(QtNetconf::Datastore target) {
    return rpc(element("delete-config", datastore("target", target)));
}

/*!
    Keeps other sessions from changing the configuration \a target until unlock() or the end of the session.

    \sa unlock()
*/
QNetconfReply *QNetconfClient::lock(QtNetconf::Datastore target) {
    return rpc(element("lock", datastore("target", target)));
}

/*!
    Gives the lock of the configuration \a target back.

    \sa lock()
*/
QNetconfReply *QNetconfClient::unlock(QtNetconf::Datastore target) {
    return rpc(element("unlock", datastore("target", target)));
}

/*!
    Has the server check the configuration \a source without using it. Needs the capability \c :validate.
*/
QNetconfReply *QNetconfClient::validate(QtNetconf::Datastore source) {
    return rpc(element("validate", datastore("source", source)));
}

/*!
    Puts the candidate configuration to use, and confirms an earlier confirmedCommit(). If that was made with a persist
    token, \a persistId must be the token.

    \sa confirmedCommit(), discardChanges()
*/
QNetconfReply *QNetconfClient::commit(const QString &persistId) {
    return rpc(element("commit", optional("persist-id", persistId)));
}

/*!
    Puts the candidate configuration to use, but only for \a timeout seconds unless commit() follows. In this way a
    change that cuts the device off undoes itself. The session must last until then, unless \a persist is a token,
    with which any session can confirm. \a persistId is the token of a confirmed commit that this one follows. Needs
    the capability \c :confirmed-commit.

    \sa commit(), cancelCommit()
*/
QNetconfReply *QNetconfClient::confirmedCommit(int timeout, const QString &persist, const QString &persistId) {
    return rpc(element("commit", "<confirmed/>" + element("confirm-timeout", QByteArray::number(timeout)) +
                                     optional("persist", persist) + optional("persist-id", persistId)));
}

/*!
    Undoes a confirmedCommit() that is not confirmed. \a persistId is its persist token, if it has one.

    \sa confirmedCommit()
*/
QNetconfReply *QNetconfClient::cancelCommit(const QString &persistId) {
    return rpc(element("cancel-commit", optional("persist-id", persistId)));
}

/*!
    Sets the candidate configuration back to the running one.

    \sa commit()
*/
QNetconfReply *QNetconfClient::discardChanges() { return rpc("<discard-changes/>"); }

/*!
    Ends the session \a sessionId of another client, for example one that holds a lock.
*/
QNetconfReply *QNetconfClient::killSession(quint32 sessionId) {
    return rpc(element("kill-session", element("session-id", QByteArray::number(sessionId))));
}

/*!
    Reads the YANG module \a module, in \a revision if it is not empty, from the server (RFC 6022).
    QNetconfReply::text() is its text, which QYangContext::addModule() takes.
*/
QNetconfReply *QNetconfClient::getSchema(const QString &module, const QString &revision) {
    return rpc("<get-schema xmlns=\"urn:ietf:params:xml:ns:yang:ietf-netconf-monitoring\">" +
               element("identifier", escaped(module)) + optional("version", revision) + "</get-schema>");
}

/*!
    Subscribes to the notifications of \a stream, or of the stream \c NETCONF if it is empty, limited to \a filter
    (RFC 5277). notificationReceived() is emitted for each. If the server can replay notifications, \a startTime asks
    for those since then, and \a stopTime ends the subscription. A session has one subscription, and not every server
    answers other requests in it.

    \sa notificationReceived()
*/
QNetconfReply *QNetconfClient::subscribe(const QString &stream, const QNetconfFilter &filter,
                                         const QDateTime &startTime, const QDateTime &stopTime) {
    return request("<create-subscription xmlns=\"urn:ietf:params:xml:ns:netconf:notification:1.0\">" +
                       optional("stream", stream) + filter.toXml() + dateTime("startTime", startTime) +
                       dateTime("stopTime", stopTime) + "</create-subscription>",
                   filter.toXml(), false);
}

#include "moc_qnetconfclient.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
