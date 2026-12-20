// MIT License - see LICENSE
#include <QtWebChannelQuick/qqmlwebchannel.h>

#include "qqmlwebchannelattached_p.h"

#include <QtQml/qqml.h>
#include <QtWebChannel/qwebchannelabstracttransport.h>

#include "qqmlengine_p.h"

/*!
    \module NtWebChannelQuick
    \title Nt WebChannel Quick
    \brief The QtWebChannel QML module: a WebChannel that publishes QML objects.
    \cmaketarget Nt::WebChannelQuick

    Linking Nt WebChannel Quick (\c Qt6::WebChannelQuick) makes \c{import QtWebChannel} available to every QML
    engine, with the WebChannel type and its attached property \c{WebChannel.id}.

    \sa {Using Nt WebChannel}
*/

/*!
    \class QQmlWebChannel
    \inmodule NtWebChannelQuick
    \brief The QQmlWebChannel class is the WebChannel type of QML: a QWebChannel filled from a document.

    Each object in registeredObjects is published under its attached \c{WebChannel.id}:

    \code
    import QtWebChannel

    QtObject {
        id: backend
        WebChannel.id: "backend"
        property int value: 0
        function compute(a, b) { return a * b }
    }

    WebChannel {
        registeredObjects: [backend]
        transports: [socketTransport]
    }
    \endcode

    \differences
    The transports are objects that derive from QWebChannelAbstractTransport, made in C++.
    \enddifferences

    \sa QWebChannel
*/

/*!
    Constructs a channel with the given \a parent.
*/
QQmlWebChannel::QQmlWebChannel(QObject *parent) : QWebChannel(parent) {}

/*!
    Destroys the channel.
*/
QQmlWebChannel::~QQmlWebChannel() = default;

/*!
    Registers each object of \a objects under its key, as QWebChannel::registerObject() does.
*/
void QQmlWebChannel::registerObjects(const QVariantMap &objects) {
    for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
        if (QObject *object = it.value().value<QObject *>())
            registerObject(it.key(), object);
    }
}

/*!
    Returns the objects to publish, each under its attached \c{WebChannel.id}.
*/
QQmlListProperty<QObject> QQmlWebChannel::registeredObjects() {
    return QQmlListProperty<QObject>(this, nullptr, registeredAppend, registeredCount, registeredAt, registeredClear);
}

/*!
    Returns the transports the channel serves, each a QWebChannelAbstractTransport.
*/
QQmlListProperty<QObject> QQmlWebChannel::transports() {
    return QQmlListProperty<QObject>(this, nullptr, transportAppend, transportCount, transportAt, transportClear);
}

/*!
    Returns the attached properties of \a object: \c{WebChannel.id}.
*/
QQmlWebChannelAttached *QQmlWebChannel::qmlAttachedProperties(QObject *object) {
    return new QQmlWebChannelAttached(object);
}

/*!
    Starts serving \a transport, which must be a QWebChannelAbstractTransport.
*/
void QQmlWebChannel::connectTo(QObject *transport) {
    if (auto *t = qobject_cast<QWebChannelAbstractTransport *>(transport)) {
        if (!m_transports.contains(transport))
            m_transports.append(transport);
        QWebChannel::connectTo(t);
    } else {
        qWarning("WebChannel: a transport must be a QWebChannelAbstractTransport");
    }
}

/*!
    Stops serving \a transport.
*/
void QQmlWebChannel::disconnectFrom(QObject *transport) {
    m_transports.removeAll(transport);
    if (auto *t = qobject_cast<QWebChannelAbstractTransport *>(transport))
        QWebChannel::disconnectFrom(t);
}

// Publishes `object` under its WebChannel.id, now and whenever the id changes.
void QQmlWebChannel::track(QObject *object) {
    auto *attached = static_cast<QQmlWebChannelAttached *>(qmlAttachedPropertiesObject<QQmlWebChannel>(object));
    if (!attached)
        return;
    connect(attached, &QQmlWebChannelAttached::idChanged, this,
            [this, object](const QString &id) { objectIdChanged(object, id); });
    if (!attached->id().isEmpty())
        registerObject(attached->id(), object);
}

void QQmlWebChannel::objectIdChanged(QObject *object, const QString &id) {
    if (!m_registered.contains(object))
        return;
    deregisterObject(object);
    if (!id.isEmpty())
        registerObject(id, object);
}

void QQmlWebChannel::registeredAppend(QQmlListProperty<QObject> *list, QObject *object) {
    auto *channel = static_cast<QQmlWebChannel *>(list->object);
    if (!object || channel->m_registered.contains(object))
        return;
    channel->m_registered.append(object);
    channel->track(object);
}

qsizetype QQmlWebChannel::registeredCount(QQmlListProperty<QObject> *list) {
    return static_cast<QQmlWebChannel *>(list->object)->m_registered.size();
}

QObject *QQmlWebChannel::registeredAt(QQmlListProperty<QObject> *list, qsizetype index) {
    return static_cast<QQmlWebChannel *>(list->object)->m_registered.value(index);
}

void QQmlWebChannel::registeredClear(QQmlListProperty<QObject> *list) {
    auto *channel = static_cast<QQmlWebChannel *>(list->object);
    for (QObject *object : channel->m_registered)
        channel->deregisterObject(object);
    channel->m_registered.clear();
}

void QQmlWebChannel::transportAppend(QQmlListProperty<QObject> *list, QObject *transport) {
    static_cast<QQmlWebChannel *>(list->object)->connectTo(transport);
}

qsizetype QQmlWebChannel::transportCount(QQmlListProperty<QObject> *list) {
    return static_cast<QQmlWebChannel *>(list->object)->m_transports.size();
}

QObject *QQmlWebChannel::transportAt(QQmlListProperty<QObject> *list, qsizetype index) {
    return static_cast<QQmlWebChannel *>(list->object)->m_transports.value(index);
}

void QQmlWebChannel::transportClear(QQmlListProperty<QObject> *list) {
    auto *channel = static_cast<QQmlWebChannel *>(list->object);
    const QList<QObject *> transports = channel->m_transports;
    for (QObject *transport : transports)
        channel->disconnectFrom(transport);
}

// Registers the QtWebChannel module with every QML engine.
namespace {

struct Installer {
    Installer() {
        QtQmlPrivate::addEngineInitializer([](QtQmlPrivate::EngineData *) {
            static const bool registered = [] {
                const char *uri = "QtWebChannel";
                qmlRegisterModule(uri, 6, 9);
                for (int major : {1, 6})
                    qmlRegisterType<QQmlWebChannel>(uri, major, 0, "WebChannel");
                return true;
            }();
            (void)registered;
        });
    }
};

const Installer installer;

} // namespace

// The symbol that makes the linker keep this file, and with it the installer, in a static link.
extern "C" int nt_webchannel_qml_types; // NOLINT(readability-identifier-naming)
int nt_webchannel_qml_types = 1;        // NOLINT(readability-identifier-naming)

#include "moc_qqmlwebchannel.cpp"          // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qqmlwebchannelattached_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
