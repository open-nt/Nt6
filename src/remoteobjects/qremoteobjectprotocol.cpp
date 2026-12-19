// MIT License - see LICENSE
#include "qremoteobjectnode_p.h"

#include <QtCore/qcryptographichash.h>
#include <QtCore/qiodevice.h>
#include <QtCore/qmetaobject.h>
#include <QtNetwork/qabstractsocket.h>
#include <QtNetwork/qlocalsocket.h>

#include <cstring>

QDataStream &operator<<(QDataStream &stream, const QRemoteObjectSourceLocationInfo &info) {
    return stream << info.typeName << info.hostUrl;
}

QDataStream &operator>>(QDataStream &stream, QRemoteObjectSourceLocationInfo &info) {
    return stream >> info.typeName >> info.hostUrl;
}

QDataStream &operator<<(QDataStream &stream, const QRemoteObjectSourceLocation &location) {
    return stream << location.first << location.second;
}

QDataStream &operator>>(QDataStream &stream, QRemoteObjectSourceLocation &location) {
    return stream >> location.first >> location.second;
}

namespace QtRemoteObjectsPrivate {

QDataStream &operator<<(QDataStream &s, const ObjectEntry &e) { return s << e.name << e.typeName << e.signature; }

QDataStream &operator>>(QDataStream &s, ObjectEntry &e) { return s >> e.name >> e.typeName >> e.signature; }

QDataStream &operator<<(QDataStream &s, const ApiDefinition &d) {
    s << d.typeName << d.signature << d.declaredSignature << static_cast<quint32>(d.properties.size());
    for (const ApiProperty &p : d.properties)
        s << p.name << p.typeName << p.writable << p.constant << p.isEnum << static_cast<qint32>(p.notifyIndex);
    s << static_cast<quint32>(d.methods.size());
    for (const ApiMethod &m : d.methods)
        s << m.signature << m.returnType << m.parameterNames << m.parameterIsEnum << m.isSignal;
    return s;
}

QDataStream &operator>>(QDataStream &s, ApiDefinition &d) {
    quint32 count = 0;
    s >> d.typeName >> d.signature >> d.declaredSignature >> count;
    d.properties.clear();
    for (quint32 i = 0; i < count && s.status() == QDataStream::Ok; ++i) {
        ApiProperty p;
        qint32 notify = -1;
        s >> p.name >> p.typeName >> p.writable >> p.constant >> p.isEnum >> notify;
        p.notifyIndex = notify;
        d.properties.append(p);
    }
    s >> count;
    d.methods.clear();
    for (quint32 i = 0; i < count && s.status() == QDataStream::Ok; ++i) {
        ApiMethod m;
        s >> m.signature >> m.returnType >> m.parameterNames >> m.parameterIsEnum >> m.isSignal;
        d.methods.append(m);
    }
    return s;
}

namespace {

bool isEnumType(QMetaType type) { return type.isValid() && (type.flags() & QMetaType::IsEnumeration); }

qint64 enumValue(const void *data, qsizetype size) {
    switch (size) {
    case 1: {
        qint8 v = 0;
        std::memcpy(&v, data, 1);
        return v;
    }
    case 2: {
        qint16 v = 0;
        std::memcpy(&v, data, 2);
        return v;
    }
    case 8: {
        qint64 v = 0;
        std::memcpy(&v, data, 8);
        return v;
    }
    default: {
        qint32 v = 0;
        std::memcpy(&v, data, 4);
        return v;
    }
    }
}

void setEnumValue(void *data, qsizetype size, qint64 value) {
    switch (size) {
    case 1: {
        const auto v = static_cast<qint8>(value);
        std::memcpy(data, &v, 1);
        break;
    }
    case 2: {
        const auto v = static_cast<qint16>(value);
        std::memcpy(data, &v, 2);
        break;
    }
    case 8:
        std::memcpy(data, &value, 8);
        break;
    default: {
        const auto v = static_cast<qint32>(value);
        std::memcpy(data, &v, 4);
        break;
    }
    }
}

// The canonical description of an interface, from which its signature is computed when its class has none.
QByteArray describe(const ApiDefinition &d) {
    QByteArray text = d.typeName.toUtf8();
    for (const ApiProperty &p : d.properties)
        text += "|P:" + unscopedTypeName(p.typeName) + ' ' + p.name + (p.writable ? " w" : "");
    for (const ApiMethod &m : d.methods)
        text += QByteArray(m.isSignal ? "|S:" : "|M:") + m.signature;
    return text;
}

} // namespace

// The class in the chain of `mo` that declares the class information `name`, or nullptr.
const QMetaObject *classDeclaring(const QMetaObject *mo, const char *name) {
    const int index = mo->indexOfClassInfo(name);
    if (index < 0)
        return nullptr;
    for (const QMetaObject *m = mo; m; m = m->superClass()) {
        if (index >= m->classInfoOffset())
            return m;
    }
    return nullptr;
}

QVariant toWire(const QVariant &value) {
    const QMetaType type = value.metaType();
    if (isEnumType(type))
        return QVariant(enumValue(value.constData(), type.sizeOf()));
    return value;
}

QVariant fromWire(const QVariant &value, QMetaType type) {
    if (!type.isValid() || type.id() == QMetaType::QVariant || value.metaType() == type)
        return value;
    if (isEnumType(type)) {
        bool ok = false;
        const qint64 v = value.toLongLong(&ok);
        QVariant result(type);
        if (ok && result.isValid())
            setEnumValue(result.data(), type.sizeOf(), v);
        return result;
    }
    if (!value.isValid())
        return QVariant(type);
    QVariant converted = value;
    if (converted.convert(type))
        return converted;
    return value;
}

QByteArray unscopedTypeName(const QByteArray &typeName) {
    // Keep the scopes inside template arguments: only a top-level Scope:: prefix goes.
    int depth = 0;
    qsizetype start = 0;
    for (qsizetype i = 0; i + 1 < typeName.size(); ++i) {
        const char c = typeName.at(i);
        if (c == '<')
            ++depth;
        else if (c == '>')
            --depth;
        else if (c == ':' && typeName.at(i + 1) == ':' && depth == 0)
            start = i + 2;
    }
    return typeName.mid(start);
}

QList<QByteArray> signatureParameterTypes(const QByteArray &signature) {
    QList<QByteArray> types;
    const qsizetype open = signature.indexOf('(');
    const qsizetype close = signature.lastIndexOf(')');
    if (open < 0 || close <= open + 1)
        return types;
    int depth = 0;
    qsizetype start = open + 1;
    for (qsizetype i = open + 1; i < close; ++i) {
        const char c = signature.at(i);
        if (c == '<' || c == '(')
            ++depth;
        else if (c == '>' || c == ')')
            --depth;
        else if (c == ',' && depth == 0) {
            types.append(signature.mid(start, i - start));
            start = i + 1;
        }
    }
    types.append(signature.mid(start, close - start));
    return types;
}

void registerTypes() {
    static const bool done = [] {
        qRegisterMetaType<QRemoteObjectSourceLocationInfo>("QRemoteObjectSourceLocationInfo");
        qRegisterMetaType<QRemoteObjectSourceLocation>("QRemoteObjectSourceLocation");
        qRegisterMetaType<QRemoteObjectSourceLocations>("QRemoteObjectSourceLocations");
        qRegisterMetaType<QRemoteObjectPendingCall>("QRemoteObjectPendingCall");
        return true;
    }();
    (void)done;
}

SourceApi buildSourceApi(const QMetaObject *objectMeta, const QMetaObject *api) {
    SourceApi result;
    if (!objectMeta || !api)
        return result;
    // A class that ntrepc generated, or any class with a remote object type, gives its own interface; any other
    // object gives everything above QObject.
    const QMetaObject *declaring = classDeclaring(api, QCLASSINFO_REMOTEOBJECT_TYPE);
    int firstProperty = QObject::staticMetaObject.propertyCount();
    int firstMethod = QObject::staticMetaObject.methodCount();
    int lastProperty = api->propertyCount();
    int lastMethod = api->methodCount();
    if (declaring) {
        firstProperty = declaring->propertyOffset();
        firstMethod = declaring->methodOffset();
        lastProperty = declaring->propertyCount();
        lastMethod = declaring->methodCount();
    }
    const bool sameClass = objectMeta->inherits(api);
    ApiDefinition &def = result.definition;
    if (declaring) {
        def.typeName = QString::fromLatin1(api->classInfo(api->indexOfClassInfo(QCLASSINFO_REMOTEOBJECT_TYPE)).value());
    } else {
        def.typeName = QString::fromLatin1(api->className());
    }

    QHash<int, int> apiMethodIndex; // method index in `api` -> index in def.methods
    for (int i = firstMethod; i < lastMethod; ++i) {
        const QMetaMethod m = api->method(i);
        if (m.methodType() == QMetaMethod::Constructor)
            continue;
        if (m.methodType() != QMetaMethod::Signal && m.access() != QMetaMethod::Public)
            continue;
        int objectIndex = i;
        if (!sameClass) {
            objectIndex = objectMeta->indexOfMethod(m.methodSignature().constData());
            if (objectIndex < 0) {
                qWarning("QRemoteObjectHostBase::enableRemoting: %s has no method %s", objectMeta->className(),
                         m.methodSignature().constData());
                return result;
            }
        }
        ApiMethod method;
        method.signature = m.methodSignature();
        method.returnType = m.typeName();
        method.parameterNames = m.parameterNames();
        for (int p = 0; p < m.parameterCount(); ++p)
            method.parameterIsEnum.append(isEnumType(m.parameterMetaType(p)));
        method.isSignal = m.methodType() == QMetaMethod::Signal;
        apiMethodIndex.insert(i, static_cast<int>(def.methods.size()));
        def.methods.append(method);
        result.objectMethods.append(objectIndex);
    }
    for (int i = firstProperty; i < lastProperty; ++i) {
        const QMetaProperty p = api->property(i);
        int objectIndex = i;
        if (!sameClass) {
            objectIndex = objectMeta->indexOfProperty(p.name());
            if (objectIndex < 0) {
                qWarning("QRemoteObjectHostBase::enableRemoting: %s has no property %s", objectMeta->className(),
                         p.name());
                return result;
            }
        }
        ApiProperty prop;
        prop.name = p.name();
        prop.typeName = p.typeName();
        prop.writable = p.isWritable();
        prop.constant = p.isConstant();
        prop.isEnum = p.isEnumType() || isEnumType(p.metaType());
        prop.notifyIndex = p.hasNotifySignal() ? apiMethodIndex.value(p.notifySignalIndex(), -1) : -1;
        def.properties.append(prop);
        result.objectProperties.append(objectIndex);
    }
    if (declaring && declaring->indexOfClassInfo(QCLASSINFO_REMOTEOBJECT_SIGNATURE) >= 0) {
        def.signature = declaring->classInfo(declaring->indexOfClassInfo(QCLASSINFO_REMOTEOBJECT_SIGNATURE)).value();
        def.declaredSignature = true;
    } else {
        def.signature = QCryptographicHash::hash(describe(def), QCryptographicHash::Sha1).toHex();
    }
    result.valid = true;
    return result;
}

QByteArray encode(const std::function<void(QDataStream &)> &writer) {
    QByteArray payload;
    QDataStream out(&payload, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    writer(out);
    return payload;
}

Connection::Connection(QIODevice *device, bool ownsDevice) : m_device(device), m_ownsDevice(ownsDevice) {
    QObject::connect(device, &QIODevice::readyRead, this, [this] { readPackets(); });
    QObject::connect(device, &QIODevice::aboutToClose, this, [this] { closed(); });
    QObject::connect(device, &QIODevice::readChannelFinished, this, [this] { closed(); });
    QObject::connect(device, &QObject::destroyed, this, [this] {
        m_device = nullptr;
        closed();
    });
    if (auto *socket = qobject_cast<QAbstractSocket *>(device)) {
        QObject::connect(socket, &QAbstractSocket::disconnected, this, [this] { closed(); });
        QObject::connect(socket, &QAbstractSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
            if (m_device && static_cast<QAbstractSocket *>(m_device)->state() != QAbstractSocket::ConnectedState)
                closed();
        });
    } else if (auto *local = qobject_cast<QLocalSocket *>(device)) {
        QObject::connect(local, &QLocalSocket::disconnected, this, [this] { closed(); });
        QObject::connect(local, &QLocalSocket::errorOccurred, this, [this](QLocalSocket::LocalSocketError) {
            if (m_device && static_cast<QLocalSocket *>(m_device)->state() != QLocalSocket::ConnectedState)
                closed();
        });
    }
}

Connection::~Connection() {
    // Nothing is called back from here on: the owner is going away.
    onPacket = nullptr;
    onClosed = nullptr;
    if (m_device) {
        QObject::disconnect(m_device, nullptr, this, nullptr);
        if (m_ownsDevice) {
            m_device->close();
            delete m_device;
        }
    }
}

bool Connection::isOpen() const { return m_device && !m_closed && m_device->isOpen(); }

void Connection::abort() {
    if (!m_device)
        return;
    if (auto *socket = qobject_cast<QAbstractSocket *>(m_device))
        socket->abort();
    else if (auto *local = qobject_cast<QLocalSocket *>(m_device))
        local->abort();
    else
        m_device->close();
    closed();
}

void Connection::send(PacketType type, const QByteArray &payload) {
    if (!isOpen())
        return;
    QByteArray frame;
    QDataStream out(&frame, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << static_cast<quint32>(payload.size() + 2) << static_cast<quint16>(type);
    frame.append(payload);
    m_device->write(frame);
}

void Connection::readPackets() {
    if (!m_device)
        return;
    m_buffer.append(m_device->readAll());
    // A callback can destroy this connection, which is noticed through the guard.
    QPointer<Connection> guard(this);
    while (guard && !m_closed && m_buffer.size() >= 4) {
        quint32 size = 0;
        {
            QDataStream header(m_buffer.left(4));
            header >> size;
        }
        if (size < 2 || size > kMaxPacketSize) {
            qWarning("Nt Remote Objects: invalid packet of %u bytes, closing the connection", size);
            abort();
            return;
        }
        if (static_cast<quint64>(m_buffer.size()) < 4u + size)
            return;
        QByteArray packet = m_buffer.mid(4, static_cast<qsizetype>(size));
        m_buffer.remove(0, static_cast<qsizetype>(size) + 4);
        QDataStream in(packet);
        in.setVersion(QDataStream::Qt_6_0);
        quint16 type = 0;
        in >> type;
        if (onPacket)
            onPacket(static_cast<PacketType>(type), in);
    }
}

void Connection::closed() {
    if (m_closed)
        return;
    m_closed = true;
    if (onClosed) {
        // The callback may destroy this connection.
        auto callback = onClosed;
        callback();
    }
}

} // namespace QtRemoteObjectsPrivate
