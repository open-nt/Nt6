// MIT License - see LICENSE
#include <QtNetconf/qnetconfclient.h>
#include <QtNetconf/qnetconfreply.h>
#include <QtNetconf/qnetconfschemaloader.h>

#include <QtCore/qxmlstream.h>
#include <QtYang/qyangcontext.h>

/*!
    \class QNetconfSchemaLoader
    \inmodule NtNetconf
    \since 6.6
    \brief The QNetconfSchemaLoader class gets YANG modules from a NETCONF server.

    Most devices give out the modules that describe them (RFC 6022). The loader puts them into a QYangContext,
    together with everything that they import, so that data of exactly this device can be checked and converted:

    \code
    auto *yang = new QYangContext;
    auto *loader = new QNetconfSchemaLoader(client, yang, this);
    connect(loader, &QNetconfSchemaLoader::finished, this, [=](bool complete) {
        if (!complete)
            qWarning() << loader->errorString();
        QByteArray config = yang->toXml(data);
    });
    loader->load({"ietf-interfaces", "iana-if-type"});
    \endcode

    Modules that are in the context already are not loaded again. If the server has several revisions of a module, the
    newest is taken. Many devices give out only their own modules and not the standard ones that these import; the
    loader takes those from QYangContext::searchPaths(). For the text of a single module, QNetconfClient::getSchema()
    is enough.

    \differences
    This class is part of Nt only; Qt has no NETCONF support. The features that the server supports are not looked up;
    see QYangContext::setFeatures().
    \enddifferences

    \sa QYangContext, QNetconfClient::getSchema()
*/

/*!
    Constructs a loader with the given \a parent that uses the session of \a client and fills \a context. It owns
    neither; \a context must exist while it is running.
*/
QNetconfSchemaLoader::QNetconfSchemaLoader(QNetconfClient *client, QYangContext *context, QObject *parent)
    : QObject(parent), m_client(client), m_context(context) {}

/*!
    Destroys the loader. Modules that have not arrived are not added to the context any more.
*/
QNetconfSchemaLoader::~QNetconfSchemaLoader() = default;

/*!
    Gets \a modules, and what they import, or all modules of the server if \a modules is empty. finished() follows. Does
    nothing if the loader is running.
*/
void QNetconfSchemaLoader::load(const QStringList &modules) {
    if (m_running || !m_client)
        return;
    m_running = true;
    m_available.clear();
    m_requested.clear();
    m_failed.clear();
    m_errorString.clear();
    QNetconfReply *reply = m_client->get(QByteArray("<netconf-state xmlns=\"urn:ietf:params:xml:ns:yang:"
                                                    "ietf-netconf-monitoring\"><schemas/></netconf-state>"));
    connect(reply, &QNetconfReply::finished, this, [this, reply, modules] { readList(reply, modules); });
}

/*!
    \fn bool QNetconfSchemaLoader::isRunning() const

    Returns \c true from load() until finished(); otherwise returns \c false.
*/

/*!
    \fn QMap<QString, QString> QNetconfSchemaLoader::availableModules() const

    Returns the newest revision of each module that the server lists, by name.
*/

/*!
    \fn QStringList QNetconfSchemaLoader::failedModules() const

    Returns the modules that neither the server nor the search paths have, or that are not valid YANG.
*/

/*!
    \fn QString QNetconfSchemaLoader::errorString() const

    Returns the first thing that went wrong, or an empty string.
*/

void QNetconfSchemaLoader::readList(QNetconfReply *reply, const QStringList &wanted) {
    reply->deleteLater();
    // <data><netconf-state><schemas><schema><identifier/><version/><format/>...
    QXmlStreamReader xml(reply->data());
    while (!xml.atEnd()) {
        if (xml.readNext() != QXmlStreamReader::StartElement || xml.name() != QLatin1String("schema"))
            continue;
        QString name, version, format;
        while (xml.readNextStartElement()) {
            const QString field = xml.name().toString();
            const QString text = xml.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
            if (field == QLatin1String("identifier"))
                name = text;
            else if (field == QLatin1String("version"))
                version = text;
            else if (field == QLatin1String("format"))
                format = text.mid(text.indexOf(QLatin1Char(':')) + 1); // an identity
        }
        if (format == QLatin1String("yang") && (!m_available.contains(name) || m_available.value(name) < version))
            m_available.insert(name, version);
    }
    // Without a list, modules can be asked for by name.
    if (m_available.isEmpty() && wanted.isEmpty())
        m_errorString = reply->isSuccessful() ? QStringLiteral("The server lists no modules") : reply->errorString();
    request(wanted.isEmpty() ? m_available.keys() : wanted);
}

void QNetconfSchemaLoader::request(const QStringList &names) {
    ++m_open; // until all are sent
    const QStringList present = m_context->modules();
    for (const QString &name : names) {
        if (m_requested.contains(name) || present.contains(name) || !m_context->revision(name).isNull() || !m_client)
            continue;
        m_requested.append(name);
        ++m_open;
        QNetconfReply *reply = m_client->getSchema(name, m_available.value(name));
        connect(reply, &QNetconfReply::finished, this, [this, reply, name] { readModule(reply, name); });
    }
    if (--m_open == 0)
        finish();
}

void QNetconfSchemaLoader::readModule(QNetconfReply *reply, const QString &name) {
    reply->deleteLater();
    const QByteArray yang = reply->text().toUtf8();
    QString problem;
    bool arrived = false;
    if (reply->isSuccessful()) {
        arrived = m_context->addModule(yang);
        if (!arrived)
            problem = m_context->errorString();
    } else if (!m_context->loadModule(name, m_available.value(name))) {
        // Devices often leave out the standard modules; the search paths of the context do not have this one either.
        problem = reply->errorString();
    }
    if (!problem.isEmpty()) {
        m_failed.append(name);
        if (m_errorString.isEmpty())
            m_errorString = QStringLiteral("%1: %2").arg(name, problem);
    } else if (arrived) {
        const QPointer<QNetconfSchemaLoader> guard(this);
        moduleReceived(name, m_context->revision(name), yang);
        if (!guard)
            return;
    }
    if (--m_open == 0)
        finish();
}

void QNetconfSchemaLoader::finish() {
    // What the modules need, as far as it was not asked for. The search paths of the context may have the rest.
    QStringList needed;
    const QStringList missing = m_context->missingModules();
    for (const QString &name : missing) {
        if (!m_requested.contains(name))
            needed.append(name);
    }
    if (!needed.isEmpty() && m_client && m_client->state() == QtNetconf::State::Connected) {
        request(needed);
        return;
    }
    if (!m_context->resolve() && m_errorString.isEmpty())
        m_errorString = m_context->errorString();
    m_running = false;
    finished(m_errorString.isEmpty());
}

#include "moc_qnetconfschemaloader.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
