// MIT License - see LICENSE
#include "qremoteobjectnode_p.h"

#include <QtCore/qelapsedtimer.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qmetaobject.h>
#include <QtCore/qtimer.h>
#include <QtRemoteObjects/qremoteobjectdynamicreplica.h>
#include <QtRemoteObjects/qremoteobjectregistry.h>

#include <array>
#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <utility>

using namespace QtRemoteObjectsPrivate;

namespace {

// Runs the event loop until `done` holds or `timeout` milliseconds have passed; returns whether it holds.
template <typename Done> bool waitUntil(Done done, int timeout) {
    if (done())
        return true;
    QElapsedTimer timer;
    timer.start();
    while (!done()) {
        const qint64 left = static_cast<qint64>(timeout) - timer.elapsed();
        if (timeout >= 0 && left <= 0)
            return false;
        QEventLoop loop;
        QTimer::singleShot(static_cast<int>(std::min<qint64>(left > 0 ? left : 10, 10)), &loop,
                           [&loop] { loop.quit(); });
        loop.exec();
    }
    return true;
}

// The range of the replica's interface in its meta-object: the class with the remote object type when there is
// one, everything above QRemoteObjectReplica otherwise.
struct Range {
    int firstProperty;
    int lastProperty;
    int firstMethod;
    int lastMethod;
};

Range replicaRange(const QMetaObject *mo) {
    if (const QMetaObject *declaring = classDeclaring(mo, QCLASSINFO_REMOTEOBJECT_TYPE)) {
        return {declaring->propertyOffset(), declaring->propertyCount(), declaring->methodOffset(),
                declaring->methodCount()};
    }
    return {QRemoteObjectReplicaPrivate::propertyBase(), mo->propertyCount(), QRemoteObjectReplicaPrivate::methodBase(),
            mo->methodCount()};
}

// The name and parameter types of a signature, without the scopes of the types: two signatures match when these do.
QByteArray unscopedSignature(const QByteArray &signature) {
    const qsizetype open = signature.indexOf('(');
    QByteArray result = signature.left(open) + '(';
    const QList<QByteArray> types = signatureParameterTypes(signature);
    for (qsizetype i = 0; i < types.size(); ++i) {
        if (i)
            result += ',';
        result += unscopedTypeName(types.at(i));
    }
    return result + ')';
}

// Builds the argument vector of a signal or slot from `values`, as the types of `method` want them.
struct Arguments {
    QVariantList values;
    void *argv[11] = {nullptr};

    Arguments(const QMetaMethod &method, const QVariantList &args) {
        const int count = std::min(method.parameterCount(), 10);
        values.reserve(count);
        for (int i = 0; i < count; ++i) {
            const QMetaType type = method.parameterMetaType(i);
            QVariant v = fromWire(args.value(i), type);
            if (type.isValid() && type.id() != QMetaType::QVariant && v.metaType() != type)
                v = QVariant(type);
            values.append(v);
        }
        for (int i = 0; i < count; ++i) {
            QVariant &v = values[i];
            argv[i + 1] = method.parameterMetaType(i).id() == QMetaType::QVariant ? static_cast<void *>(&v) : v.data();
        }
    }
};

// ---------------------------------------------------------------------------------------------------------------
// The meta-objects of dynamic replicas.
//
// Nt identifies a signal by a SignalId, which for a class that ntmoc processed holds the bytes of the signal's
// member function pointer. The signals of a dynamic meta-object have no member functions, so each gets an id from
// this table: the n-th signal of a dynamic meta-object has the n-th id. Connections are kept per sender, so the ids
// need only differ within one replica.

constexpr std::size_t kMaxDynamicSignals = 256;

template <std::size_t N> QtPrivate::SignalId dynamicSignalId() {
    QtPrivate::SignalId id;
    static const char magic[] = "NtRemoteObjectsDynSignal";
    static_assert(sizeof(magic) - 1 == 24, "the magic fills 24 bytes");
    std::memcpy(id.bytes, magic, 24);
    const auto n = static_cast<quint32>(N);
    std::memcpy(id.bytes + 24, &n, sizeof n);
    return id;
}

template <std::size_t... I>
constexpr std::array<QtPrivate::SignalId (*)(), sizeof...(I)> makeSignalIds(std::index_sequence<I...>) {
    return {{&dynamicSignalId<I>...}};
}

constexpr auto kSignalIds = makeSignalIds(std::make_index_sequence<kMaxDynamicSignals>());

void dynamicMetacall(QObject *object, QMetaObject::Call call, int index, void **argv);

struct DynamicMeta {
    QMetaObject meta{};
    QtPrivate::MetaObjectData data{};
    std::deque<QByteArray> strings;
    std::deque<std::vector<const char *>> lists;
    std::vector<QtPrivate::MetaMethodData> methods;
    std::vector<QtPrivate::MetaPropertyData> properties;
    std::vector<QtPrivate::MetaClassInfoData> classInfos;
    QList<QByteArray> methodSignatures; // as the replica's meta-object spells them

    const char *keep(const QByteArray &text) {
        strings.push_back(text);
        return strings.back().constData();
    }
    const char *const *keepList(const QList<QByteArray> &texts) {
        std::vector<const char *> list;
        for (const QByteArray &t : texts)
            list.push_back(keep(t));
        list.push_back(nullptr);
        lists.push_back(std::move(list));
        return lists.back().data();
    }
};

// The type a dynamic replica gives a value of the source's type: the type itself when this program knows it, int for
// an enumeration and QVariant for anything else.
QByteArray dynamicTypeName(const QByteArray &typeName, bool isEnum) {
    if (isEnum)
        return QByteArrayLiteral("int");
    if (typeName.isEmpty() || typeName == "void")
        return typeName;
    return QMetaType::fromName(QByteArrayView(typeName)).isValid() ? typeName : QByteArrayLiteral("QVariant");
}

const QMetaObject *dynamicMetaObject(const ApiDefinition &def) {
    // The meta-objects live as long as the program: an object or a QMetaMethod may still point at one when its
    // replica is gone. There is one for each interface, freed when the program exits.
    static std::mutex mutex;
    static std::map<QByteArray, std::unique_ptr<DynamicMeta>> cache;
    QByteArray key = def.typeName.toUtf8() + '\n' + def.signature;
    for (const ApiProperty &p : def.properties)
        key += '\n' + p.name + ' ' + p.typeName + (p.writable ? " w" : "");
    for (const ApiMethod &m : def.methods)
        key += '\n' + m.signature + ' ' + m.returnType;
    std::lock_guard<std::mutex> lock(mutex);
    const auto existing = cache.find(key);
    if (existing != cache.end())
        return &existing->second->meta;

    auto owned = std::make_unique<DynamicMeta>();
    DynamicMeta *dm = owned.get();
    std::size_t signalCount = 0;
    dm->methods.reserve(static_cast<std::size_t>(def.methods.size()));
    for (const ApiMethod &m : def.methods) {
        const QList<QByteArray> sourceTypes = signatureParameterTypes(m.signature);
        QList<QByteArray> types;
        for (qsizetype i = 0; i < sourceTypes.size(); ++i)
            types.append(dynamicTypeName(sourceTypes.at(i), m.parameterIsEnum.value(i)));
        QList<QByteArray> names = m.parameterNames;
        while (names.size() < types.size())
            names.append(QByteArray());
        QtPrivate::MetaMethodData md{};
        const QByteArray methodName = m.signature.left(m.signature.indexOf('('));
        md.name = dm->keep(methodName);
        if (m.isSignal || m.returnType.isEmpty() || m.returnType == "void")
            md.returnType = dm->keep(QByteArrayLiteral("void"));
        else
            md.returnType = dm->keep(QByteArrayLiteral("QRemoteObjectPendingCall"));
        md.paramTypes = dm->keepList(types);
        md.paramNames = dm->keepList(names);
        md.paramCount = static_cast<unsigned char>(types.size());
        md.type = m.isSignal ? QMetaMethod::Signal : QMetaMethod::Slot;
        md.access = QMetaMethod::Public;
        md.flags = 0;
        md.revision = 0;
        md.tag = dm->keep(QByteArray());
        md.signalId = nullptr;
        if (m.isSignal) {
            if (signalCount < kMaxDynamicSignals)
                md.signalId = kSignalIds[signalCount];
            else
                qWarning("QRemoteObjectDynamicReplica: %s has more than %d signals; the rest cannot be connected",
                         qPrintable(def.typeName), static_cast<int>(kMaxDynamicSignals));
            ++signalCount;
        }
        dm->methods.push_back(md);
        dm->methodSignatures.append(methodName + '(' + types.join(',') + ')');
    }
    for (const ApiProperty &p : def.properties) {
        QtPrivate::MetaPropertyData pd{};
        pd.name = dm->keep(p.name);
        pd.typeName = dm->keep(dynamicTypeName(p.typeName, p.isEnum));
        unsigned flags = QtPrivate::PropReadable;
        if (p.writable)
            flags |= QtPrivate::PropWritable;
        if (p.constant)
            flags |= QtPrivate::PropConstant;
        flags |= 1u << QtPrivate::PropDesignableShift;
        flags |= 1u << QtPrivate::PropScriptableShift;
        flags |= 1u << QtPrivate::PropStoredShift;
        pd.flags = flags;
        pd.notifySignal = p.notifyIndex;
        pd.revision = 0;
        dm->properties.push_back(pd);
    }
    dm->classInfos.push_back(
        QtPrivate::MetaClassInfoData{QCLASSINFO_REMOTEOBJECT_TYPE, dm->keep(def.typeName.toUtf8())});
    dm->classInfos.push_back(QtPrivate::MetaClassInfoData{QCLASSINFO_REMOTEOBJECT_SIGNATURE, dm->keep(def.signature)});
    dm->data.className = dm->keep(def.typeName.toUtf8());
    dm->data.methods = dm->methods.data();
    dm->data.methodCount = static_cast<unsigned>(dm->methods.size());
    dm->data.constructors = nullptr;
    dm->data.constructorCount = 0;
    dm->data.properties = dm->properties.data();
    dm->data.propertyCount = static_cast<unsigned>(dm->properties.size());
    dm->data.enums = nullptr;
    dm->data.enumCount = 0;
    dm->data.classInfos = dm->classInfos.data();
    dm->data.classInfoCount = static_cast<unsigned>(dm->classInfos.size());
    dm->meta.d.superdata = &QRemoteObjectDynamicReplica::staticMetaObject;
    dm->meta.d.data = &dm->data;
    dm->meta.d.static_metacall = &dynamicMetacall;
    cache.emplace(key, std::move(owned));
    return &dm->meta;
}

void dynamicMetacall(QObject *object, QMetaObject::Call call, int index, void **argv) {
    // Without an object the call asks for a meta-type, which then comes from the type name.
    if (!object)
        return;
    auto *replica = static_cast<QRemoteObjectDynamicReplica *>(object);
    QRemoteObjectReplicaPrivate::get(replica)->dynamicMetacall(call, index, argv);
}

} // namespace

void QRemoteObjectPendingCallData::finish(const QVariant &result, QRemoteObjectPendingCall::Error e) {
    if (finished)
        return;
    value = result;
    error = e;
    finished = true;
    std::vector<std::function<void()>> callbacks;
    callbacks.swap(onFinished);
    for (const auto &callback : callbacks)
        callback();
}

// ---------------------------------------------------------------------------------------------------------------
// QRemoteObjectReplicaPrivate

QRemoteObjectReplicaPrivate::~QRemoteObjectReplicaPrivate() = default;

int QRemoteObjectReplicaPrivate::propertyBase() { return QRemoteObjectReplica::staticMetaObject.propertyCount(); }

int QRemoteObjectReplicaPrivate::methodBase() { return QRemoteObjectReplica::staticMetaObject.methodCount(); }

void QRemoteObjectReplicaPrivate::setState(QRemoteObjectReplica::State newState) {
    if (newState == state)
        return;
    const QRemoteObjectReplica::State old = state;
    state = newState;
    emit q->stateChanged(newState, old);
}

void QRemoteObjectReplicaPrivate::initialize(const ApiDefinition &def, const QVariantList &values) {
    QList<int> changed;
    if (dynamic) {
        const QMetaObject *meta = dynamicMetaObject(def);
        const bool sameMeta = meta == dynamicMeta;
        dynamicMeta = meta;
        propertyToSource.clear();
        methodToSource.clear();
        sourceToProperty.clear();
        sourceToMethod.clear();
        QVariantList newValues;
        for (int i = 0; i < def.properties.size(); ++i) {
            propertyToSource.append(i);
            sourceToProperty.insert(i, i);
            const QMetaType type = meta->property(meta->propertyOffset() + i).metaType();
            newValues.append(fromWire(values.value(i), type));
            if (sameMeta && i < properties.size() && properties.at(i) != newValues.last())
                changed.append(i);
        }
        for (int i = 0; i < def.methods.size(); ++i) {
            methodToSource.append(i);
            sourceToMethod.insert(i, i);
        }
        properties = newValues;
    } else {
        const QMetaObject *mo = q->metaObject();
        const Range range = replicaRange(mo);
        QList<int> props;
        QList<int> methods;
        QString problem;
        for (int i = range.firstProperty; i < range.lastProperty && problem.isEmpty(); ++i) {
            const QMetaProperty mp = mo->property(i);
            int found = -1;
            for (int s = 0; s < def.properties.size(); ++s) {
                if (def.properties.at(s).name == mp.name()) {
                    found = s;
                    break;
                }
            }
            if (found < 0)
                problem = QStringLiteral("the source has no property %1").arg(QString::fromLatin1(mp.name()));
            else if (unscopedTypeName(def.properties.at(found).typeName) != unscopedTypeName(mp.typeName()))
                problem = QStringLiteral("the property %1 has another type").arg(QString::fromLatin1(mp.name()));
            props.append(found);
        }
        for (int i = range.firstMethod; i < range.lastMethod && problem.isEmpty(); ++i) {
            const QMetaMethod mm = mo->method(i);
            const QByteArray wanted = unscopedSignature(mm.methodSignature());
            int found = -1;
            for (int s = 0; s < def.methods.size(); ++s) {
                if (unscopedSignature(def.methods.at(s).signature) == wanted &&
                    def.methods.at(s).isSignal == (mm.methodType() == QMetaMethod::Signal)) {
                    found = s;
                    break;
                }
            }
            if (found < 0)
                problem =
                    QStringLiteral("the source has no %1 %2")
                        .arg(mm.methodType() == QMetaMethod::Signal ? QStringLiteral("signal") : QStringLiteral("slot"),
                             QString::fromLatin1(mm.methodSignature()));
            methods.append(found);
        }
        if (problem.isEmpty() && def.declaredSignature) {
            const QMetaObject *declaring = classDeclaring(mo, QCLASSINFO_REMOTEOBJECT_SIGNATURE);
            if (declaring) {
                const QByteArray own =
                    declaring->classInfo(declaring->indexOfClassInfo(QCLASSINFO_REMOTEOBJECT_SIGNATURE)).value();
                if (own != def.signature)
                    problem = QStringLiteral("its .rep file differs from that of the source");
            }
        }
        if (!problem.isEmpty()) {
            qWarning("QRemoteObjectReplica: the replica of %s does not match its source: %s", qPrintable(name),
                     qPrintable(problem));
            setState(QRemoteObjectReplica::SignatureMismatch);
            return;
        }
        propertyToSource = props;
        methodToSource = methods;
        sourceToProperty.clear();
        sourceToMethod.clear();
        for (int i = 0; i < props.size(); ++i)
            sourceToProperty.insert(props.at(i), i);
        for (int i = 0; i < methods.size(); ++i)
            sourceToMethod.insert(methods.at(i), i);
        while (properties.size() < props.size())
            properties.append(QVariant());
        for (int i = 0; i < props.size(); ++i) {
            const QMetaType type = mo->property(range.firstProperty + i).metaType();
            const QVariant value = fromWire(values.value(props.at(i)), type);
            if (properties.at(i) != value) {
                properties[i] = value;
                changed.append(i);
            }
        }
    }
    definition = def;
    setState(QRemoteObjectReplica::Valid);
    if (!everValid) {
        everValid = true;
        emit q->initialized();
    }
    for (int i : changed)
        emitPropertyNotify(i);
}

void QRemoteObjectReplicaPrivate::emitPropertyNotify(int replicaProperty) {
    const QMetaObject *mo = q->metaObject();
    const QMetaProperty mp = mo->property(replicaRange(mo).firstProperty + replicaProperty);
    if (!mp.hasNotifySignal())
        return;
    const QMetaMethod signal = mp.notifySignal();
    Arguments args(signal, QVariantList{properties.value(replicaProperty)});
    QMetaObject::activate(q, signal.methodIndex(), args.argv);
}

void QRemoteObjectReplicaPrivate::propertyChanged(int sourceIndex, const QVariant &value) {
    const int i = sourceToProperty.value(sourceIndex, -1);
    if (i < 0 || state != QRemoteObjectReplica::Valid)
        return;
    const QMetaObject *mo = q->metaObject();
    const QMetaType type = mo->property(replicaRange(mo).firstProperty + i).metaType();
    properties[i] = fromWire(value, type);
    emitPropertyNotify(i);
    emit q->notified();
}

void QRemoteObjectReplicaPrivate::signalEmitted(int sourceIndex, const QVariantList &args) {
    const int j = sourceToMethod.value(sourceIndex, -1);
    if (j < 0 || state != QRemoteObjectReplica::Valid)
        return;
    const QMetaObject *mo = q->metaObject();
    const QMetaMethod method = mo->method(replicaRange(mo).firstMethod + j);
    if (method.methodType() != QMetaMethod::Signal)
        return;
    Arguments values(method, args);
    QMetaObject::activate(q, method.methodIndex(), values.argv);
}

void QRemoteObjectReplicaPrivate::sourceLost() {
    if (state == QRemoteObjectReplica::Valid)
        setState(QRemoteObjectReplica::Suspect);
}

int QRemoteObjectReplicaPrivate::sourceIndex(QMetaObject::Call call, int index) const {
    const Range range = replicaRange(q->metaObject());
    if (call == QMetaObject::WriteProperty)
        return propertyToSource.value(index - range.firstProperty, -1);
    return methodToSource.value(index - range.firstMethod, -1);
}

void QRemoteObjectReplicaPrivate::dynamicMetacall(QMetaObject::Call call, int index, void **argv) {
    if (!dynamicMeta)
        return;
    switch (call) {
    case QMetaObject::ReadProperty: {
        const QMetaType type = dynamicMeta->property(dynamicMeta->propertyOffset() + index).metaType();
        const QVariant value = properties.value(index);
        if (type.id() == QMetaType::QVariant) {
            *static_cast<QVariant *>(argv[0]) = value;
            return;
        }
        const QVariant converted = fromWire(value, type);
        if (type.isValid() && converted.metaType() == type) {
            type.destruct(argv[0]);
            type.construct(argv[0], converted.constData());
        }
        return;
    }
    case QMetaObject::WriteProperty: {
        const QMetaType type = dynamicMeta->property(dynamicMeta->propertyOffset() + index).metaType();
        const QVariant value =
            type.id() == QMetaType::QVariant ? *static_cast<QVariant *>(argv[0]) : QVariant(type, argv[0]);
        if (node)
            node->d_ptr->invoke(this, QMetaObject::WriteProperty, propertyToSource.value(index, -1), {value}, false);
        return;
    }
    case QMetaObject::InvokeMetaMethod: {
        const QMetaMethod method = dynamicMeta->method(dynamicMeta->methodOffset() + index);
        if (method.methodType() == QMetaMethod::Signal) {
            QMetaObject::activate(q, dynamicMeta, index, argv);
            return;
        }
        QVariantList args;
        for (int i = 0; i < method.parameterCount(); ++i) {
            const QMetaType type = method.parameterMetaType(i);
            args.append(type.id() == QMetaType::QVariant ? *static_cast<QVariant *>(argv[i + 1])
                                                         : QVariant(type, argv[i + 1]));
        }
        const bool wantsReply = qstrcmp(method.typeName(), "QRemoteObjectPendingCall") == 0;
        if (!node) {
            qWarning("QRemoteObjectDynamicReplica: the replica has no node; the call is dropped");
            return;
        }
        auto data =
            node->d_ptr->invoke(this, QMetaObject::InvokeMetaMethod, methodToSource.value(index, -1), args, wantsReply);
        if (wantsReply && argv[0])
            *static_cast<QRemoteObjectPendingCall *>(argv[0]) = QRemoteObjectPendingCall(data);
        return;
    }
    default:
        return;
    }
}

void QRemoteObjectReplicaPrivate::restorePersisted() {
    if (!node || !node->persistedStore())
        return;
    const QMetaObject *mo = q->metaObject();
    const int persisted = mo->indexOfClassInfo("RemoteObject Persisted");
    if (persisted < 0)
        return;
    const QMetaObject *typed = classDeclaring(mo, QCLASSINFO_REMOTEOBJECT_TYPE);
    if (!typed)
        return;
    const QString repName =
        QString::fromLatin1(typed->classInfo(typed->indexOfClassInfo(QCLASSINFO_REMOTEOBJECT_TYPE)).value());
    const int sig = typed->indexOfClassInfo(QCLASSINFO_REMOTEOBJECT_SIGNATURE);
    const QByteArray repSig = sig >= 0 ? QByteArray(typed->classInfo(sig).value()) : QByteArray();
    const QVariantList stored = node->persistedStore()->restoreProperties(repName, repSig);
    const QList<QByteArray> indexes = QByteArray(mo->classInfo(persisted).value()).split(',');
    for (qsizetype k = 0; k < indexes.size() && k < stored.size(); ++k) {
        bool ok = false;
        const int i = indexes.at(k).trimmed().toInt(&ok);
        if (ok && i >= 0 && i < properties.size() && stored.at(k).isValid())
            properties[i] = fromWire(stored.at(k), mo->property(replicaRange(mo).firstProperty + i).metaType());
    }
}

// ---------------------------------------------------------------------------------------------------------------
// QRemoteObjectReplica

/*!
    \class QRemoteObjectReplica
    \inmodule NtRemoteObjects
    \since 5.9
    \brief The QRemoteObjectReplica class is the base of the replicas of remote objects.

    A replica is a local copy of a source object that a host node shares. The replica classes
    that \c ntrepc generates from a \c .rep file derive from it and have the properties, signals
    and slots of the interface; QRemoteObjectDynamicReplica learns them from the source at run
    time. Get a replica from QRemoteObjectNode::acquire() or QRemoteObjectNode::acquireDynamic().

    The properties of a replica have the values of the source's once the replica is valid, and
    its notify signals are emitted when they change. The source's other signals are emitted by
    the replica too. Calling a slot of the replica calls it on the source; a slot that returns a
    value returns a QRemoteObjectPendingReply.

    \code
    auto *lamp = node.acquire<LampReplica>();
    QObject::connect(lamp, &QRemoteObjectReplica::initialized, [lamp] {
        lamp->setBrightness(80);                       // a READWRITE property
        QRemoteObjectPendingReply<bool> reply = lamp->toggle();
    });
    \endcode

    \differences
    Calls made while the replica is not valid are dropped with a warning; they are not queued.
    There are no child replicas (\c CLASS in a \c .rep file), so setChild() only stores a value.
    \enddifferences

    \sa QRemoteObjectNode, QRemoteObjectDynamicReplica, {Using Nt Remote Objects}
*/

/*!
    \enum QRemoteObjectReplica::State

    The state of a replica.

    \value Uninitialized A dynamic replica that has not seen its source yet: it has no properties.
    \value Default A replica that \c ntrepc generated, before it has seen its source: its
    properties have the defaults of the \c .rep file.
    \value Valid The replica follows its source.
    \value Suspect The replica followed its source, but the connection or the source was lost;
    the properties keep their last values.
    \value SignatureMismatch The source's interface differs from that of the replica.
*/

/*!
    \enum QRemoteObjectReplica::ConstructorType

    How a generated replica class is constructed.

    \value DefaultConstructor The replica gets its node later, with setNode().
    \value ConstructWithNode The replica gets its node in its constructor, with initializeNode().
*/

/*!
    Constructs a replica. Generated classes pass \a t; a replica constructed with
    \c DefaultConstructor gets its node with setNode().
*/
QRemoteObjectReplica::QRemoteObjectReplica(ConstructorType t)
    : QObject(nullptr), d_ptr(std::make_unique<QRemoteObjectReplicaPrivate>(this)) {
    Q_UNUSED(t);
    registerTypes();
}

/*!
    Destroys the replica. A generated replica with persisted properties saves them in the node's
    store first.
*/
QRemoteObjectReplica::~QRemoteObjectReplica() {
    if (d_ptr->node)
        d_ptr->node->d_ptr->removeReplica(d_ptr.get());
}

QRemoteObjectReplicaPrivate *QRemoteObjectReplicaPrivate::get(QRemoteObjectReplica *replica) {
    return replica->d_ptr.get();
}

/*!
    Returns \c true if the replica follows its source, that is, if its state is \c Valid.
*/
bool QRemoteObjectReplica::isReplicaValid() const { return d_ptr->state == Valid; }

/*!
    Waits up to \a timeout milliseconds, running the event loop, for the replica to become valid,
    and returns \c true if it did. Returns \c false at once for a replica without a node or one
    whose source does not match.
*/
bool QRemoteObjectReplica::waitForSource(int timeout) {
    if (!d_ptr->node)
        return false;
    QPointer<QRemoteObjectReplica> guard(this);
    waitUntil([&] { return !guard || d_ptr->state == Valid || d_ptr->state == SignatureMismatch; }, timeout);
    return guard && d_ptr->state == Valid;
}

/*!
    Returns \c true if the replica has seen its source at least once.
*/
bool QRemoteObjectReplica::isInitialized() const { return d_ptr->everValid; }

/*!
    Returns the state of the replica.
*/
QRemoteObjectReplica::State QRemoteObjectReplica::state() const { return d_ptr->state; }

/*!
    Returns the node of the replica, or \c nullptr.
*/
QRemoteObjectNode *QRemoteObjectReplica::node() const { return d_ptr->node; }

/*!
    Gives a replica constructed without a node its \a node. The replica then looks for the source
    named by its type.
*/
void QRemoteObjectReplica::setNode(QRemoteObjectNode *node) {
    if (d_ptr->node) {
        qWarning("QRemoteObjectReplica::setNode: the replica has a node already");
        return;
    }
    initializeNode(node, d_ptr->name);
}

/*!
    Sets the default values of the properties of a generated replica. \c ntrepc's classes call it
    from their constructors, and the base implementation does nothing.
*/
void QRemoteObjectReplica::initialize() {}

/*!
    Gives the replica its \a node and makes it look for the source called \a name, or the source
    named by the replica's type if \a name is empty.
*/
void QRemoteObjectReplica::initializeNode(QRemoteObjectNode *node, const QString &name) {
    if (!node) {
        qWarning("QRemoteObjectReplica::initializeNode: no node");
        return;
    }
    if (d_ptr->node)
        d_ptr->node->d_ptr->removeReplica(d_ptr.get());
    QString objectName = name;
    if (objectName.isEmpty()) {
        const int info = metaObject()->indexOfClassInfo(QCLASSINFO_REMOTEOBJECT_TYPE);
        if (info >= 0)
            objectName = QString::fromLatin1(metaObject()->classInfo(info).value());
    }
    d_ptr->node = node;
    d_ptr->name = objectName;
    d_ptr->restorePersisted();
    node->d_ptr->addReplica(d_ptr.get());
}

/*!
    Returns the values that the node's store keeps for the replica type \a repName with the
    signature \a repSig, or an empty list.
*/
QVariantList QRemoteObjectReplica::retrieveProperties(const QString &repName, const QByteArray &repSig) const {
    if (!d_ptr->node || !d_ptr->node->persistedStore())
        return {};
    return d_ptr->node->persistedStore()->restoreProperties(repName, repSig);
}

/*!
    Saves \a props as the values of the persisted properties of the replica type \a repName with
    the signature \a repSig in the node's store.
*/
void QRemoteObjectReplica::persistProperties(const QString &repName, const QByteArray &repSig,
                                             const QVariantList &props) const {
    if (d_ptr->node && d_ptr->node->persistedStore())
        d_ptr->node->persistedStore()->saveProperties(repName, repSig, props);
}

/*!
    Sets the values of the replica's properties, in the order of its interface, to
    \a properties. The replica's state becomes \c Default if it was \c Uninitialized.
*/
void QRemoteObjectReplica::setProperties(QVariantList &&properties) {
    d_ptr->properties = std::move(properties);
    if (d_ptr->state == Uninitialized)
        d_ptr->state = Default;
}

/*!
    Sets the value of the property \a i to \a value.
*/
void QRemoteObjectReplica::setChild(int i, const QVariant &value) {
    if (i >= 0 && i < d_ptr->properties.size())
        d_ptr->properties[i] = value;
}

/*!
    Returns the value of the property \a i, counted from the first property of the replica's
    interface.
*/
QVariant QRemoteObjectReplica::propAsVariant(int i) const { return d_ptr->properties.value(i); }

/*!
    Sends a call to the source: with \a call \c QMetaObject::InvokeMetaMethod it calls the slot
    with the index \a index in the replica's meta-object with \a args, with
    \c QMetaObject::WriteProperty it writes the property \a index with the first of \a args.
*/
void QRemoteObjectReplica::send(QMetaObject::Call call, int index, const QVariantList &args) {
    if (!d_ptr->node) {
        qWarning("QRemoteObjectReplica: the replica has no node; the call is dropped");
        return;
    }
    d_ptr->node->d_ptr->invoke(d_ptr.get(), call, d_ptr->sourceIndex(call, index), args, false);
}

/*!
    Sends a call as send() does, with \a call, \a index and \a args, and returns the pending result.
*/
QRemoteObjectPendingCall QRemoteObjectReplica::sendWithReply(QMetaObject::Call call, int index,
                                                             const QVariantList &args) {
    if (!d_ptr->node) {
        qWarning("QRemoteObjectReplica: the replica has no node; the call is dropped");
        auto data = std::make_shared<QRemoteObjectPendingCallData>();
        data->finish(QVariant(), QRemoteObjectPendingCall::InvalidMessage);
        return QRemoteObjectPendingCall(data);
    }
    return QRemoteObjectPendingCall(
        d_ptr->node->d_ptr->invoke(d_ptr.get(), call, d_ptr->sourceIndex(call, index), args, true));
}

/*!
    \fn void QRemoteObjectReplica::initialized()

    This signal is emitted the first time the replica becomes valid.
*/

/*!
    \fn void QRemoteObjectReplica::notified()

    This signal is emitted after a property of the replica takes a new value from its source.
*/

/*!
    \fn void QRemoteObjectReplica::stateChanged(QRemoteObjectReplica::State state, QRemoteObjectReplica::State oldState)

    This signal is emitted when the replica's state changes from \a oldState to \a state.
*/

// ---------------------------------------------------------------------------------------------------------------
// QRemoteObjectDynamicReplica

/*!
    \class QRemoteObjectDynamicReplica
    \inmodule NtRemoteObjects
    \since 5.9
    \brief The QRemoteObjectDynamicReplica class is a replica whose interface comes from its
    source at run time.

    QRemoteObjectNode::acquireDynamic() gives one. Until the replica is initialized its
    meta-object is that of the class; then metaObject() describes the source's properties,
    signals and slots, which work through QObject::property(), QObject::setProperty(),
    QMetaObject::invokeMethod() and connections made with \c SIGNAL() or QMetaMethod:

    \code
    auto *r = node.acquireDynamic(QStringLiteral("Lamp"));
    QObject::connect(r, &QRemoteObjectReplica::initialized, [r, &receiver] {
        QObject::connect(r, SIGNAL(brightnessChanged(int)), &receiver, SLOT(show(int)));
        r->setProperty("brightness", 80);
    });
    \endcode

    A slot of the source that returns a value returns a QRemoteObjectPendingCall in the replica.

    \differences
    Enumerations of the source are \c int in the replica, and a value of a type that the
    replica's program does not know is a QVariant; a type that it cannot read at all must be
    registered there with qRegisterMetaType(). At most 256 signals of a source can be connected.
    \enddifferences

    \sa QRemoteObjectNode::acquireDynamic(), QRemoteObjectReplica
*/

QRemoteObjectDynamicReplica::QRemoteObjectDynamicReplica() : QRemoteObjectReplica(DefaultConstructor) {
    d_ptr->dynamic = true;
}

QRemoteObjectDynamicReplica::QRemoteObjectDynamicReplica(QRemoteObjectNode *node, const QString &name)
    : QRemoteObjectReplica(ConstructWithNode) {
    d_ptr->dynamic = true;
    initializeNode(node, name);
}

/*!
    Destroys the replica.
*/
QRemoteObjectDynamicReplica::~QRemoteObjectDynamicReplica() = default;

/*!
    \reimp
*/
const QMetaObject *QRemoteObjectDynamicReplica::metaObject() const {
    return d_ptr->dynamicMeta ? d_ptr->dynamicMeta : &staticMetaObject;
}

// ---------------------------------------------------------------------------------------------------------------
// QRemoteObjectRegistry

/*!
    \class QRemoteObjectRegistry
    \inmodule NtRemoteObjects
    \since 5.9
    \brief The QRemoteObjectRegistry class is the replica of the registry: the list of the sources
    of all the hosts that use it.

    A node created with a registry address has one, which QRemoteObjectNode::registry()
    returns. The node uses it to find the host of a source it acquires.

    \differences
    None.
    \enddifferences

    \sa QRemoteObjectRegistryHost, QRemoteObjectNode::registry()
*/

QRemoteObjectRegistry::QRemoteObjectRegistry(QRemoteObjectNode *node, const QString &name)
    : QRemoteObjectReplica(ConstructWithNode) {
    QRemoteObjectRegistry::initialize();
    initializeNode(node, name.isEmpty() ? QStringLiteral("Registry") : name);
}

/*!
    Destroys the registry replica.
*/
QRemoteObjectRegistry::~QRemoteObjectRegistry() = default;

void QRemoteObjectRegistry::initialize() {
    QVariantList values;
    values.append(QVariant::fromValue(QRemoteObjectSourceLocations()));
    setProperties(std::move(values));
}

/*!
    Returns the locations of the sources, by their names.
*/
QRemoteObjectSourceLocations QRemoteObjectRegistry::sourceLocations() const {
    return propAsVariant(0).value<QRemoteObjectSourceLocations>();
}

/*!
    Asks the registry to list the source \a entry.
*/
void QRemoteObjectRegistry::addSource(const QRemoteObjectSourceLocation &entry) {
    static const int index = staticMetaObject.indexOfSlot("addSource(QRemoteObjectSourceLocation)");
    send(QMetaObject::InvokeMetaMethod, index, {QVariant::fromValue(entry)});
}

/*!
    Asks the registry to remove the source \a entry.
*/
void QRemoteObjectRegistry::removeSource(const QRemoteObjectSourceLocation &entry) {
    static const int index = staticMetaObject.indexOfSlot("removeSource(QRemoteObjectSourceLocation)");
    send(QMetaObject::InvokeMetaMethod, index, {QVariant::fromValue(entry)});
}

/*!
    \fn void QRemoteObjectRegistry::remoteObjectAdded(const QRemoteObjectSourceLocation &entry)

    This signal is emitted when the source \a entry joins the registry.
*/

/*!
    \fn void QRemoteObjectRegistry::remoteObjectRemoved(const QRemoteObjectSourceLocation &entry)

    This signal is emitted when the source \a entry leaves the registry.
*/

// ---------------------------------------------------------------------------------------------------------------
// Pending calls

/*!
    \class QRemoteObjectPendingCall
    \inmodule NtRemoteObjects
    \since 5.8
    \brief The QRemoteObjectPendingCall class is the result of a call of a slot of a replica,
    which arrives later.

    \differences
    None.
    \enddifferences

    \sa QRemoteObjectPendingReply, QRemoteObjectPendingCallWatcher
*/

/*!
    \enum QRemoteObjectPendingCall::Error

    \value NoError The call returned a value.
    \value InvalidMessage The call could not be made, or the connection was lost before it
    returned.
*/

/*!
    Constructs a pending call that is not of any call: it is finished, with the error
    \c InvalidMessage.
*/
QRemoteObjectPendingCall::QRemoteObjectPendingCall() = default;

/*!
    Constructs a copy of \a other, which refers to the same call.
*/
QRemoteObjectPendingCall::QRemoteObjectPendingCall(const QRemoteObjectPendingCall &other) = default;

/*!
    Makes this refer to the call of \a other.
*/
QRemoteObjectPendingCall &QRemoteObjectPendingCall::operator=(const QRemoteObjectPendingCall &other) = default;

/*!
    \internal
    Constructs a pending call that refers to the state \a data.
*/
QRemoteObjectPendingCall::QRemoteObjectPendingCall(std::shared_ptr<QRemoteObjectPendingCallData> data)
    : d(std::move(data)) {}

/*!
    Destroys the pending call. The call goes on.
*/
QRemoteObjectPendingCall::~QRemoteObjectPendingCall() = default;

/*!
    Returns the value that the call returned, or an invalid QVariant until it has returned.
*/
QVariant QRemoteObjectPendingCall::returnValue() const { return d ? d->value : QVariant(); }

/*!
    Returns the error of the call.
*/
QRemoteObjectPendingCall::Error QRemoteObjectPendingCall::error() const { return d ? d->error : InvalidMessage; }

/*!
    Returns \c true if the call has returned or failed.
*/
bool QRemoteObjectPendingCall::isFinished() const { return !d || d->finished; }

/*!
    Waits up to \a timeout milliseconds, running the event loop, for the call to return, and
    returns \c true if it did.
*/
bool QRemoteObjectPendingCall::waitForFinished(int timeout) {
    if (!d)
        return false;
    std::shared_ptr<QRemoteObjectPendingCallData> data = d;
    waitUntil([&] { return data->finished; }, timeout);
    return data->finished;
}

/*!
    Returns a pending call that is finished already, with the value \a returnValue.
*/
QRemoteObjectPendingCall QRemoteObjectPendingCall::fromCompletedCall(const QVariant &returnValue) {
    auto data = std::make_shared<QRemoteObjectPendingCallData>();
    data->finish(returnValue, NoError);
    return QRemoteObjectPendingCall(data);
}

/*!
    \class QRemoteObjectPendingReply
    \inmodule NtRemoteObjects
    \since 5.8
    \brief The QRemoteObjectPendingReply class is a pending call whose value has the type \c T.

    The slots of a generated replica that return a value return one.

    \code
    QRemoteObjectPendingReply<int> reply = counter->add(2);
    if (reply.waitForFinished())
        qDebug() << reply.returnValue();
    \endcode

    \differences
    None.
    \enddifferences

    \sa QRemoteObjectPendingCall
*/

/*!
    \typedef QRemoteObjectPendingReply::Type

    The type of the value, \c T.
*/

/*!
    \fn template <typename T> QRemoteObjectPendingReply<T>::QRemoteObjectPendingReply()

    Constructs a pending reply that is not of any call.
*/

/*!
    \fn template <typename T> QRemoteObjectPendingReply<T>::QRemoteObjectPendingReply(const QRemoteObjectPendingReply &other)

    Constructs a copy of \a other.
*/

/*!
    \fn template <typename T> QRemoteObjectPendingReply<T>::QRemoteObjectPendingReply(const QRemoteObjectPendingCall &call)

    Constructs a pending reply of the call \a call.
*/

/*!
    \fn template <typename T> QRemoteObjectPendingReply &QRemoteObjectPendingReply<T>::operator=(const QRemoteObjectPendingReply &other)

    Makes this refer to the call of \a other.
*/

/*!
    \fn template <typename T> QRemoteObjectPendingReply &QRemoteObjectPendingReply<T>::operator=(const QRemoteObjectPendingCall &call)

    Makes this refer to \a call.
*/

/*!
    \fn template <typename T> T QRemoteObjectPendingReply<T>::returnValue() const

    Returns the value that the call returned, or a default-constructed \c T until it has returned.
*/

/*!
    \class QRemoteObjectPendingCallWatcher
    \inmodule NtRemoteObjects
    \since 5.8
    \brief The QRemoteObjectPendingCallWatcher class emits a signal when a pending call returns.

    \code
    auto *watcher = new QRemoteObjectPendingCallWatcher(replica->toggle(), this);
    connect(watcher, &QRemoteObjectPendingCallWatcher::finished, this, [](QRemoteObjectPendingCallWatcher *w) {
        qDebug() << w->returnValue();
        w->deleteLater();
    });
    \endcode

    \differences
    None.
    \enddifferences

    \sa QRemoteObjectPendingCall
*/

/*!
    Constructs a watcher of \a call with the given \a parent. If the call has returned already,
    finished() is emitted once control returns to the event loop.
*/
QRemoteObjectPendingCallWatcher::QRemoteObjectPendingCallWatcher(const QRemoteObjectPendingCall &call, QObject *parent)
    : QObject(parent), QRemoteObjectPendingCall(call), m_alive(std::make_shared<bool>(true)) {
    if (!d)
        return;
    std::weak_ptr<bool> alive = m_alive;
    if (d->finished) {
        QMetaObject::invokeMethod(
            this,
            [this, alive] {
                if (!alive.expired())
                    notify();
            },
            Qt::QueuedConnection);
        return;
    }
    d->onFinished.push_back([this, alive] {
        if (!alive.expired())
            notify();
    });
}

/*!
    Destroys the watcher.
*/
QRemoteObjectPendingCallWatcher::~QRemoteObjectPendingCallWatcher() = default;

/*!
    Returns \c true if the call has returned or failed.
*/
bool QRemoteObjectPendingCallWatcher::isFinished() const { return QRemoteObjectPendingCall::isFinished(); }

/*!
    Waits, running the event loop, until the call returns or fails.
*/
void QRemoteObjectPendingCallWatcher::waitForFinished() { QRemoteObjectPendingCall::waitForFinished(-1); }

void QRemoteObjectPendingCallWatcher::notify() { emit finished(this); }

/*!
    \fn void QRemoteObjectPendingCallWatcher::finished(QRemoteObjectPendingCallWatcher *self)

    This signal is emitted when the call returns or fails; \a self is the watcher.
*/

#include "moc_qremoteobjectdynamicreplica.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qremoteobjectpendingcall.cpp"    // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qremoteobjectregistry.cpp"       // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qremoteobjectreplica.cpp"        // NOLINT(bugprone-suspicious-include): generated by ntmoc
