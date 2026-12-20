// MIT License - see LICENSE
#include <QtWebChannel/qwebchannel.h>
#include <QtWebChannel/qwebchannelabstracttransport.h>

#include <QtCore/qcoreevent.h>
#include <QtCore/qdebug.h>
#include <QtCore/qjsonarray.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qmetaobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qset.h>
#include <QtCore/qtimer.h>
#include <QtCore/quuid.h>

#include <algorithm>
#include <functional>
#include <map>

/*!
    \module NtWebChannel
    \title Nt WebChannel
    \brief QObjects published to JavaScript clients, such as web pages, over any transport.
    \cmaketarget Nt::WebChannel

    Nt WebChannel lets a client written in JavaScript use QObjects of a program: read and write their properties,
    call their slots and invokable methods, and connect to their signals. The program publishes objects with a
    QWebChannel and talks to each client through a QWebChannelAbstractTransport, such as a WebSocket. The client
    loads \c qwebchannel.js, which the library holds as the resource \c{:/qtwebchannel/qwebchannel.js}, and speaks
    the protocol of Qt WebChannel, so pages written for Qt work unchanged.

    \sa {Using Nt WebChannel}
*/

/*!
    \class QWebChannel
    \inmodule NtWebChannel
    \brief The QWebChannel class publishes QObjects to JavaScript clients.

    Register the objects to publish, then connect the channel to a transport for each client:

    \code
    QWebChannel channel;
    channel.registerObject(QStringLiteral("backend"), &backend);
    channel.connectTo(transport); // a QWebChannelAbstractTransport, such as one over a QWebSocket
    \endcode

    The client then sees \c backend with its properties, methods, signals and enumerations:

    \code
    new QWebChannel(socket, function(channel) {
        var backend = channel.objects.backend;
        backend.valueChanged.connect(function() { console.log(backend.value); });
        backend.setValue(42);
        backend.compute(6, 7, function(result) { console.log(result); });
    });
    \endcode

    Property changes are sent to each client in batches, at most every propertyUpdateInterval() milliseconds and
    only once the client has handled the previous batch. A QObject that a property, a method or a signal hands to
    the client is published too, under an identifier of its own, for as long as it lives.

    \differences
    Objects must be registered before a client initializes, as in Qt; a client that initialized earlier does not see
    objects registered later. Arguments and results go through QJsonValue::fromVariant() and back, with QObjects as
    references. Dynamic properties are published too, after the meta-object's: that is how the properties declared
    in a QML document reach the client, since Nt QML keeps them as dynamic properties. Functions declared in QML are
    not published.
    \enddifferences

    \sa QWebChannelAbstractTransport
*/

namespace {

enum MessageType {
    TypeSignal = 1,
    TypePropertyUpdate = 2,
    TypeInit = 3,
    TypeIdle = 4,
    TypeDebug = 5,
    TypeInvokeMethod = 6,
    TypeConnectToSignal = 7,
    TypeDisconnectFromSignal = 8,
    TypeSetProperty = 9,
    TypeResponse = 10,
};

const QString kKeyType = QStringLiteral("type");
const QString kKeyId = QStringLiteral("id");
const QString kKeyObject = QStringLiteral("object");
const QString kKeyData = QStringLiteral("data");
const QString kKeyArgs = QStringLiteral("args");
const QString kKeySignal = QStringLiteral("signal");
const QString kKeyMethod = QStringLiteral("method");
const QString kKeyProperty = QStringLiteral("property");
const QString kKeyValue = QStringLiteral("value");
const QString kKeyQObject = QStringLiteral("__QObject*__");

// True for the methods a client may see: public signals, slots and invokable methods, but not the QObject methods
// that only matter to C++.
bool isPublishedMethod(const QMetaMethod &m) {
    if (m.access() != QMetaMethod::Public && m.methodType() != QMetaMethod::Signal)
        return false;
    const QByteArray name = m.name();
    return name != "deleteLater" && name != "_q_reregisterTimers" && !name.startsWith("_q_");
}

// Dynamic properties, such as the properties declared in QML documents, are published after the meta-object's
// properties: the property index propertyCount() + i is the dynamic property i, and the signal index -(i + 2) its
// change signal (-1 is destroyed() when QObject has no such signal).
int dynamicSignalIndex(qsizetype i) { return -static_cast<int>(i) - 2; }

class DynamicPropertyWatcher : public QObject {
public:
    std::function<void(QObject *, const QByteArray &)> changed;
    bool eventFilter(QObject *watched, QEvent *event) override {
        if (event->type() == QEvent::DynamicPropertyChange && changed)
            changed(watched, static_cast<QDynamicPropertyChangeEvent *>(event)->propertyName());
        return false;
    }
};

// The dynamic properties a client sees: not those of Qt's own, named "_q_...".
QList<QByteArray> dynamicProperties(const QObject *object) {
    QList<QByteArray> names = object->dynamicPropertyNames();
    names.removeIf([](const QByteArray &name) { return name.startsWith("_q_"); });
    return names;
}

} // namespace

struct QWebChannel::Private {
    QWebChannel *q;
    QHash<QString, QPointer<QObject>> registered; // the objects registered by the program
    QHash<QString, QPointer<QObject>> published;  // every object a client knows: registered and handed over
    QHash<const QObject *, QString> ids;

    struct ObjectState {
        QList<QMetaObject::Connection> connections;  // notify signals and destroyed()
        std::map<int, QList<int>> propertiesOfSignal; // notify signal index -> property indexes
        std::map<int, QSet<QWebChannelAbstractTransport *>> subscribers; // signal index -> clients connected to it
        std::map<int, QMetaObject::Connection> signalConnections;        // signal index -> its relay
    };
    QHash<const QObject *, ObjectState> objects;

    struct Pending {
        QPointer<QObject> object;
        QJsonObject signalArgs; // signal index -> arguments
        QSet<int> properties;
    };
    struct Client {
        QPointer<QWebChannelAbstractTransport> transport;
        // The same pointer, only compared: while a transport is destroyed, QPointer would cast a half-gone object.
        QWebChannelAbstractTransport *key = nullptr;
        QMetaObject::Connection received;
        QMetaObject::Connection destroyed;
        bool idle = false;
        QHash<QString, Pending> pending; // object id -> what changed
    };
    std::vector<Client> clients;

    DynamicPropertyWatcher watcher;
    QTimer timer;
    bool blockUpdates = false;
    int interval = 50;

    Client *clientOf(QWebChannelAbstractTransport *transport) {
        for (Client &c : clients) {
            if (c.key == transport)
                return &c;
        }
        return nullptr;
    }

    // Starts following `object` under `id`: its notify signals, for property updates, and its destruction.
    void publish(const QString &id, QObject *object) {
        published.insert(id, object);
        ids.insert(object, id);
        ObjectState &state = objects[object];
        const QMetaObject *mo = object->metaObject();
        for (int i = 0; i < mo->propertyCount(); ++i) {
            const QMetaProperty p = mo->property(i);
            if (p.hasNotifySignal())
                state.propertiesOfSignal[p.notifySignalIndex()].append(i);
        }
        for (const auto &[signalIndex, properties] : state.propertiesOfSignal) {
            const QMetaMethod signal = mo->method(signalIndex);
            const int index = signalIndex;
            state.connections.append(QtPrivate::Access::connectFunction(
                object, signal, q, [this, object, index, signal](void *const *argv) {
                    propertyChanged(object, index, argsOf(signal, argv));
                }));
        }
        state.connections.append(QObject::connect(object, &QObject::destroyed, q, [this, object] { forget(object); }));
        object->installEventFilter(&watcher);
    }

    // A dynamic property of `object` changed: it goes with the next property update.
    void dynamicPropertyChanged(QObject *object, const QByteArray &name) {
        const qsizetype i = dynamicProperties(object).indexOf(name);
        if (i < 0)
            return;
        const int index = object->metaObject()->propertyCount() + static_cast<int>(i);
        propertyChanged(object, dynamicSignalIndex(i), QJsonArray{toJson(object->property(name.constData()))},
                        index);
    }

    // The value of the property `index`, of the meta-object or dynamic.
    QVariant readProperty(QObject *object, int index) {
        const QMetaObject *mo = object->metaObject();
        if (index < mo->propertyCount())
            return mo->property(index).read(object);
        return object->property(dynamicProperties(object).value(index - mo->propertyCount()).constData());
    }

    // Stops following `object`, which is being destroyed or was deregistered, and tells the clients.
    void forget(QObject *object) {
        const QString id = ids.value(object);
        if (id.isEmpty())
            return;
        object->removeEventFilter(&watcher);
        const auto it = objects.find(object);
        if (it != objects.end()) {
            for (const QMetaObject::Connection &c : it->connections)
                QObject::disconnect(c);
            for (const auto &[index, connection] : it->signalConnections)
                QObject::disconnect(connection);
            objects.erase(it);
        }
        const int destroyedIndex = QObject::staticMetaObject.indexOfSignal("destroyed(QObject*)");
        const int signalIndex = destroyedIndex >= 0 ? destroyedIndex : QObject::staticMetaObject.indexOfSignal("destroyed()");
        for (Client &c : clients) {
            c.pending.remove(id);
            if (c.transport)
                c.transport->sendMessage(QJsonObject{{kKeyType, TypeSignal},
                                                     {kKeyObject, id},
                                                     {kKeySignal, signalIndex},
                                                     {kKeyArgs, QJsonArray()}});
        }
        published.remove(id);
        registered.remove(id);
        ids.remove(object);
    }

    // The arguments of a signal as JSON.
    QJsonArray argsOf(const QMetaMethod &signal, void *const *argv) {
        QJsonArray args;
        for (int i = 0; i < signal.parameterCount(); ++i)
            args.append(toJson(QVariant(signal.parameterMetaType(i), argv[i])));
        return args;
    }

    void propertyChanged(QObject *object, int signalIndex, const QJsonArray &args, int dynamicIndex = -1) {
        const QString id = ids.value(object);
        const auto state = objects.constFind(object);
        if (id.isEmpty() || state == objects.constEnd())
            return;
        const auto props = state->propertiesOfSignal.find(signalIndex);
        for (Client &c : clients) {
            Pending &p = c.pending[id];
            p.object = object;
            p.signalArgs.insert(QString::number(signalIndex), args);
            if (props != state->propertiesOfSignal.end()) {
                for (int index : props->second)
                    p.properties.insert(index);
            }
            if (dynamicIndex >= 0)
                p.properties.insert(dynamicIndex);
        }
        if (!blockUpdates && !timer.isActive())
            timer.start(std::max(0, interval));
    }

    // Sends what changed to each client that has handled the previous batch.
    void flush() {
        if (blockUpdates)
            return;
        for (Client &c : clients) {
            if (!c.idle || c.pending.isEmpty() || !c.transport)
                continue;
            QJsonArray data;
            for (auto it = c.pending.cbegin(); it != c.pending.cend(); ++it) {
                QObject *object = it->object;
                if (!object)
                    continue;
                QJsonObject properties;
                for (int index : it->properties)
                    properties.insert(QString::number(index), toJson(readProperty(object, index)));
                data.append(QJsonObject{{kKeyObject, it.key()}, {QStringLiteral("signals"), it->signalArgs},
                                        {QStringLiteral("properties"), properties}});
            }
            c.pending.clear();
            if (data.isEmpty())
                continue;
            c.idle = false;
            c.transport->sendMessage(QJsonObject{{kKeyType, TypePropertyUpdate}, {kKeyData, data}});
        }
    }

    // What a client needs to know of an object: its methods, signals, properties and enumerations.
    QJsonObject classInfo(QObject *object) {
        const QMetaObject *mo = object->metaObject();
        QJsonArray methods;
        QJsonArray signalList;
        QSet<QByteArray> names;
        for (int i = 0; i < mo->methodCount(); ++i) {
            const QMetaMethod m = mo->method(i);
            if (!isPublishedMethod(m))
                continue;
            const QByteArray name = m.name();
            const QByteArray signature = m.methodSignature();
            QJsonArray &list = m.methodType() == QMetaMethod::Signal ? signalList : methods;
            // The first overload takes the plain name; every one is reachable by its signature.
            if (!names.contains(name)) {
                names.insert(name);
                list.append(QJsonArray{QString::fromLatin1(name), i});
            }
            if (signature != name)
                list.append(QJsonArray{QString::fromLatin1(signature), i});
        }
        QJsonArray properties;
        for (int i = 0; i < mo->propertyCount(); ++i) {
            const QMetaProperty p = mo->property(i);
            if (!p.isReadable())
                continue;
            QJsonArray notify;
            if (p.hasNotifySignal()) {
                const QMetaMethod signal = p.notifySignal();
                // A signal named after the property, "<name>Changed", is sent as 1.
                if (signal.name() == QByteArray(p.name()) + "Changed")
                    notify = QJsonArray{1, p.notifySignalIndex()};
                else
                    notify = QJsonArray{QString::fromLatin1(signal.name()), p.notifySignalIndex()};
            }
            properties.append(QJsonArray{i, QString::fromLatin1(p.name()), notify, toJson(p.read(object))});
        }
        const QList<QByteArray> dynamic = dynamicProperties(object);
        for (qsizetype i = 0; i < dynamic.size(); ++i) {
            properties.append(QJsonArray{mo->propertyCount() + static_cast<int>(i), QString::fromUtf8(dynamic.at(i)),
                                         QJsonArray{1, dynamicSignalIndex(i)},
                                         toJson(object->property(dynamic.at(i).constData()))});
        }
        QJsonObject enums;
        for (int i = 0; i < mo->enumeratorCount(); ++i) {
            const QMetaEnum e = mo->enumerator(i);
            QJsonObject values;
            for (int k = 0; k < e.keyCount(); ++k)
                values.insert(QString::fromLatin1(e.key(k)), e.value(k));
            enums.insert(QString::fromLatin1(e.name()), values);
        }
        return QJsonObject{{QStringLiteral("methods"), methods},
                           {QStringLiteral("signals"), signalList},
                           {QStringLiteral("properties"), properties},
                           {QStringLiteral("enums"), enums}};
    }

    // A QObject as the client sees it: its identifier and, the first time, what it has.
    QJsonValue wrap(QObject *object) {
        if (!object)
            return QJsonValue(QJsonValue::Null);
        QString id = ids.value(object);
        if (id.isEmpty()) {
            id = QUuid::createUuid().toString(QUuid::WithoutBraces);
            publish(id, object);
        }
        return QJsonObject{{kKeyQObject, true}, {kKeyId, id}, {kKeyData, classInfo(object)}};
    }

    QJsonValue toJson(const QVariant &value) {
        const QMetaType type = value.metaType();
        if (type.flags() & QMetaType::PointerToQObject)
            return wrap(*static_cast<QObject *const *>(value.constData()));
        switch (type.id()) {
        case QMetaType::UnknownType:
        case QMetaType::Void:
        case QMetaType::Nullptr:
            return QJsonValue(QJsonValue::Null);
        case QMetaType::QVariantList: {
            QJsonArray array;
            for (const QVariant &item : value.toList())
                array.append(toJson(item));
            return array;
        }
        case QMetaType::QVariantMap: {
            QJsonObject object;
            const QVariantMap map = value.toMap();
            for (auto it = map.cbegin(); it != map.cend(); ++it)
                object.insert(it.key(), toJson(it.value()));
            return object;
        }
        case QMetaType::QVariantHash: {
            QJsonObject object;
            const QVariantHash hash = value.toHash();
            for (auto it = hash.cbegin(); it != hash.cend(); ++it)
                object.insert(it.key(), toJson(it.value()));
            return object;
        }
        default:
            break;
        }
        if (type.flags() & QMetaType::IsEnumeration)
            return value.toInt();
        return QJsonValue::fromVariant(value);
    }

    // A JSON value as a value of `type`: a reference {"id": ...} becomes the QObject it names.
    QVariant fromJson(const QJsonValue &value, QMetaType type) {
        if (type.flags() & QMetaType::PointerToQObject) {
            QObject *object = value.isObject() ? published.value(value.toObject().value(kKeyId).toString()) : nullptr;
            if (object && type.metaObject() && !object->metaObject()->inherits(type.metaObject()))
                object = nullptr;
            return QVariant(type, static_cast<const void *>(&object));
        }
        if (type.id() == QMetaType::QJsonValue)
            return QVariant::fromValue(value);
        if (type.id() == QMetaType::QJsonObject)
            return QVariant::fromValue(value.toObject());
        if (type.id() == QMetaType::QJsonArray)
            return QVariant::fromValue(value.toArray());
        QVariant v = value.toVariant();
        if (!type.isValid() || type.id() == QMetaType::QVariant)
            return v;
        if (type.flags() & QMetaType::IsEnumeration) {
            const int n = value.toInt();
            return QVariant(type, &n);
        }
        if (v.metaType() != type && !v.convert(type))
            return QVariant(type);
        return v;
    }

    QObject *objectOf(const QJsonObject &message) { return published.value(message.value(kKeyObject).toString()); }

    // Calls the method `message` names, by index or by name, and returns its result.
    QJsonValue invoke(QObject *object, const QJsonObject &message, bool *ok) {
        *ok = false;
        const QMetaObject *mo = object->metaObject();
        const QJsonArray args = message.value(kKeyArgs).toArray();
        QMetaMethod method;
        const QJsonValue which = message.value(kKeyMethod);
        if (which.isDouble()) {
            method = mo->method(which.toInt(-1));
        } else {
            // By name or signature: the overload with as many parameters as there are arguments.
            const QByteArray name = which.toString().toLatin1();
            for (int i = 0; i < mo->methodCount(); ++i) {
                const QMetaMethod m = mo->method(i);
                if ((m.name() == name || m.methodSignature() == name) && m.parameterCount() == args.size()) {
                    method = m;
                    break;
                }
            }
        }
        if (!method.isValid() || !isPublishedMethod(method) || method.parameterCount() > 10) {
            qWarning("QWebChannel: the client called a method that does not exist");
            return QJsonValue(QJsonValue::Undefined);
        }
        const int count = method.parameterCount();
        const QList<QByteArray> typeNames = method.parameterTypes();
        QVariant values[10];
        QGenericArgument a[10];
        for (int i = 0; i < count; ++i) {
            const QMetaType type = method.parameterMetaType(i);
            values[i] = fromJson(args.at(i), type);
            a[i] = QGenericArgument(typeNames.at(i).constData(),
                                    type.id() == QMetaType::QVariant ? &values[i] : values[i].constData());
        }
        const QMetaType returnType = method.returnMetaType();
        QVariant result;
        QVariant variantResult;
        QGenericReturnArgument r;
        const QByteArray returnName = method.typeName();
        if (returnType.id() == QMetaType::QVariant) {
            r = QGenericReturnArgument(returnName.constData(), &variantResult);
        } else if (returnType.isValid() && returnType.id() != QMetaType::Void) {
            result = QVariant(returnType);
            r = QGenericReturnArgument(returnName.constData(), result.data());
        }
        if (!method.invoke(object, Qt::DirectConnection, r, a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9]))
            return QJsonValue(QJsonValue::Undefined);
        *ok = true;
        if (returnType.id() == QMetaType::QVariant)
            return toJson(variantResult);
        return result.isValid() ? toJson(result) : QJsonValue(QJsonValue::Undefined);
    }

    void connectSignal(QObject *object, int signalIndex, QWebChannelAbstractTransport *transport) {
        const QMetaMethod signal = object->metaObject()->method(signalIndex);
        if (signal.methodType() != QMetaMethod::Signal)
            return;
        ObjectState &state = objects[object];
        QSet<QWebChannelAbstractTransport *> &subscribers = state.subscribers[signalIndex];
        subscribers.insert(transport);
        if (state.signalConnections.count(signalIndex))
            return;
        state.signalConnections[signalIndex] = QtPrivate::Access::connectFunction(
            object, signal, q, [this, object, signalIndex, signal](void *const *argv) {
                const auto it = objects.constFind(object);
                if (it == objects.constEnd())
                    return;
                const auto subs = it->subscribers.find(signalIndex);
                if (subs == it->subscribers.end() || subs->second.isEmpty())
                    return;
                const QJsonObject message{{kKeyType, TypeSignal},
                                          {kKeyObject, ids.value(object)},
                                          {kKeySignal, signalIndex},
                                          {kKeyArgs, argsOf(signal, argv)}};
                // A copy: a client may disconnect while it handles the message.
                const QSet<QWebChannelAbstractTransport *> targets = subs->second;
                for (QWebChannelAbstractTransport *t : targets) {
                    if (clientOf(t))
                        t->sendMessage(message);
                }
            });
    }

    void disconnectSignal(QObject *object, int signalIndex, QWebChannelAbstractTransport *transport) {
        const auto it = objects.find(object);
        if (it == objects.end())
            return;
        const auto subs = it->subscribers.find(signalIndex);
        if (subs == it->subscribers.end())
            return;
        subs->second.remove(transport);
        if (subs->second.isEmpty()) {
            it->subscribers.erase(subs);
            const auto connection = it->signalConnections.find(signalIndex);
            if (connection != it->signalConnections.end()) {
                QObject::disconnect(connection->second);
                it->signalConnections.erase(connection);
            }
        }
    }

    void handle(const QJsonObject &message, QWebChannelAbstractTransport *transport) {
        Client *client = clientOf(transport);
        if (!client)
            return;
        const int type = message.value(kKeyType).toInt();
        const QJsonValue id = message.value(kKeyId);
        const auto respond = [&](const QJsonValue &data) {
            QJsonObject response{{kKeyType, TypeResponse}, {kKeyId, id}};
            if (!data.isUndefined())
                response.insert(kKeyData, data);
            transport->sendMessage(response);
        };
        switch (type) {
        case TypeInit: {
            QJsonObject data;
            for (auto it = registered.cbegin(); it != registered.cend(); ++it) {
                if (it.value())
                    data.insert(it.key(), classInfo(it.value()));
            }
            client->idle = false;
            respond(data);
            return;
        }
        case TypeIdle:
            client->idle = true;
            flush();
            return;
        case TypeDebug:
            qDebug().noquote() << "QWebChannel client:"
                               << QString::fromUtf8(QJsonDocument(QJsonArray{message.value(kKeyData)})
                                                        .toJson(QJsonDocument::Compact));
            return;
        default:
            break;
        }
        QObject *object = objectOf(message);
        if (!object) {
            qWarning() << "QWebChannel: the client named an unknown object" << message.value(kKeyObject).toString();
            if (type == TypeInvokeMethod)
                respond(QJsonValue(QJsonValue::Undefined));
            return;
        }
        switch (type) {
        case TypeInvokeMethod: {
            bool ok = false;
            const QJsonValue result = invoke(object, message, &ok);
            // The object may be gone now, and with it the client.
            if (clientOf(transport))
                respond(ok ? result : QJsonValue(QJsonValue::Undefined));
            return;
        }
        case TypeConnectToSignal:
            connectSignal(object, message.value(kKeySignal).toInt(-1), transport);
            return;
        case TypeDisconnectFromSignal:
            disconnectSignal(object, message.value(kKeySignal).toInt(-1), transport);
            return;
        case TypeSetProperty: {
            const int index = message.value(kKeyProperty).toInt(-1);
            const QMetaObject *mo = object->metaObject();
            if (index >= mo->propertyCount()) {
                const QByteArray name = dynamicProperties(object).value(index - mo->propertyCount());
                if (!name.isEmpty())
                    object->setProperty(name.constData(), fromJson(message.value(kKeyValue), QMetaType()));
                return;
            }
            const QMetaProperty p = mo->property(index);
            if (!p.isWritable() || !p.write(object, fromJson(message.value(kKeyValue), p.metaType())))
                qWarning() << "QWebChannel: the client could not set the property" << p.name();
            return;
        }
        default:
            qWarning() << "QWebChannel: a message of unknown type" << type;
        }
    }

    void removeClient(QWebChannelAbstractTransport *transport) {
        const auto it =
            std::find_if(clients.begin(), clients.end(), [transport](const Client &c) { return c.key == transport; });
        if (it == clients.end())
            return;
        QObject::disconnect(it->received);
        QObject::disconnect(it->destroyed);
        clients.erase(it);
        for (auto o = objects.begin(); o != objects.end(); ++o) {
            std::vector<int> emptied;
            for (auto &[index, subscribers] : o->subscribers) {
                subscribers.remove(transport);
                if (subscribers.isEmpty())
                    emptied.push_back(index);
            }
            for (int index : emptied) {
                o->subscribers.erase(index);
                const auto connection = o->signalConnections.find(index);
                if (connection != o->signalConnections.end()) {
                    QObject::disconnect(connection->second);
                    o->signalConnections.erase(connection);
                }
            }
        }
    }
};

/*!
    Constructs a channel with the given \a parent, with no objects and no clients.
*/
QWebChannel::QWebChannel(QObject *parent) : QObject(parent), d(std::make_unique<Private>()) {
    Q_INIT_RESOURCE(ntwebchannel);
    d->q = this;
    d->watcher.changed = [this](QObject *object, const QByteArray &name) { d->dynamicPropertyChanged(object, name); };
    d->timer.setSingleShot(true);
    connect(&d->timer, &QTimer::timeout, this, [this] { d->flush(); });
}

/*!
    Destroys the channel. The clients are disconnected; the objects and the transports are not deleted.
*/
QWebChannel::~QWebChannel() {
    while (!d->clients.empty())
        d->removeClient(d->clients.front().key);
    for (auto it = d->published.cbegin(); it != d->published.cend(); ++it) {
        if (it.value())
            it.value()->removeEventFilter(&d->watcher);
    }
    for (auto it = d->objects.begin(); it != d->objects.end(); ++it) {
        for (const QMetaObject::Connection &c : it->connections)
            QObject::disconnect(c);
        for (const auto &[index, connection] : it->signalConnections)
            QObject::disconnect(connection);
    }
}

/*!
    Registers each object of \a objects under its key, as registerObject() does.
*/
void QWebChannel::registerObjects(const QHash<QString, QObject *> &objects) {
    for (auto it = objects.cbegin(); it != objects.cend(); ++it)
        registerObject(it.key(), it.value());
}

/*!
    Returns the registered objects, by their identifiers.
*/
QHash<QString, QObject *> QWebChannel::registeredObjects() const {
    QHash<QString, QObject *> objects;
    for (auto it = d->registered.cbegin(); it != d->registered.cend(); ++it) {
        if (it.value())
            objects.insert(it.key(), it.value());
    }
    return objects;
}

/*!
    Publishes \a object to the clients as \a id: \c{channel.objects.<id>} in JavaScript. An object already registered
    under \a id is replaced. Register objects before clients connect: a client sees the objects registered when it
    initializes.
*/
void QWebChannel::registerObject(const QString &id, QObject *object) {
    if (!object || id.isEmpty())
        return;
    if (QObject *previous = d->registered.value(id))
        d->forget(previous);
    if (const QString old = d->ids.value(object); !old.isEmpty())
        d->forget(object);
    d->registered.insert(id, object);
    d->publish(id, object);
}

/*!
    Stops publishing \a object. The clients are told, as if the object had been destroyed.
*/
void QWebChannel::deregisterObject(QObject *object) { d->forget(object); }

/*!
    Returns \c true if property changes are held back rather than sent to the clients; \c false by default.
*/
bool QWebChannel::blockUpdates() const { return d->blockUpdates; }

/*!
    Holds back property changes if \a block is \c true; when it becomes \c false, the changes held back are sent.
*/
void QWebChannel::setBlockUpdates(bool block) {
    if (d->blockUpdates == block)
        return;
    d->blockUpdates = block;
    if (!block)
        d->flush();
    emit blockUpdatesChanged(block);
}

/*!
    Returns how many milliseconds property changes are collected before they are sent; 50 by default.
*/
int QWebChannel::propertyUpdateInterval() const { return d->interval; }

/*!
    Collects property changes for \a ms milliseconds before they are sent.
*/
void QWebChannel::setPropertyUpdateInterval(int ms) { d->interval = std::max(0, ms); }

/*!
    Starts serving the client on the other side of \a transport. The channel does not take ownership of the
    transport, and stops serving it when it is destroyed.
*/
void QWebChannel::connectTo(QWebChannelAbstractTransport *transport) {
    if (!transport || d->clientOf(transport))
        return;
    Private::Client client;
    client.transport = transport;
    client.key = transport;
    client.received = connect(transport, &QWebChannelAbstractTransport::messageReceived, this,
                              [this](const QJsonObject &message, QWebChannelAbstractTransport *from) {
                                  d->handle(message, from);
                              });
    client.destroyed = connect(transport, &QObject::destroyed, this, [this, transport] { d->removeClient(transport); });
    d->clients.push_back(client);
}

/*!
    Stops serving the client on the other side of \a transport.
*/
void QWebChannel::disconnectFrom(QWebChannelAbstractTransport *transport) { d->removeClient(transport); }

/*!
    \class QWebChannelAbstractTransport
    \inmodule NtWebChannel
    \brief The QWebChannelAbstractTransport class is the base of the links between a QWebChannel and its clients.

    A transport carries JSON messages both ways: sendMessage() sends one to the client, and messageReceived() is
    emitted with each one the client sends. A transport over a WebSocket is a few lines:

    \code
    class WebSocketTransport : public QWebChannelAbstractTransport {
    public:
        explicit WebSocketTransport(QWebSocket *socket) : QWebChannelAbstractTransport(socket), m_socket(socket) {
            connect(socket, &QWebSocket::textMessageReceived, this, [this](const QString &text) {
                emit messageReceived(QJsonDocument::fromJson(text.toUtf8()).object(), this);
            });
        }
        void sendMessage(const QJsonObject &message) override {
            m_socket->sendTextMessage(QString::fromUtf8(QJsonDocument(message).toJson(QJsonDocument::Compact)));
        }
    private:
        QWebSocket *m_socket;
    };
    \endcode

    \differences
    None.
    \enddifferences

    \sa QWebChannel
*/

/*!
    Constructs a transport with the given \a parent.
*/
QWebChannelAbstractTransport::QWebChannelAbstractTransport(QObject *parent) : QObject(parent) {}

/*!
    Destroys the transport.
*/
QWebChannelAbstractTransport::~QWebChannelAbstractTransport() = default;

/*!
    \fn void QWebChannelAbstractTransport::sendMessage(const QJsonObject &message)
    Sends \a message to the client.
*/

#include "moc_qwebchannel.cpp"                  // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qwebchannelabstracttransport.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
