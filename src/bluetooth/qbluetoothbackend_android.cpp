// MIT License - see LICENSE
//
// Nt Bluetooth on Android: android.bluetooth through the NtBle and NtRfcomm classes of org.nt.NtActivity, which
// pass what they do to nativeBleEvent() below. Events come on the main thread of Android, or a thread of NtRfcomm,
// and are handed to the thread of the backend's context with a queued call; backends are found by a number, so an
// event that comes after a backend was destroyed finds nothing. Attribute ids are NtBle's ("s3", "c12", "d4").

#include <QtCore/qcoreapplication.h>
#include <QtCore/qcoreapplication_platform.h>
#include <QtCore/qhash.h>
#include <QtCore/qjnienvironment.h>
#include <QtCore/qjniobject.h>
#include <QtCore/qmutex.h>
#include <QtCore/qpointer.h>
#include <QtCore/qtimer.h>

#include <jni.h>

#include <algorithm>

#include "qbluetoothbackend_p.h"

namespace QtBluetoothPrivate {
namespace {

constexpr const char *kActivityClass = "org/nt/NtActivity";

struct Event {
    int kind = 0;
    QString a;
    QString b;
    QString c;
    QByteArray value;
    int code = 0;
};

class Receiver {
public:
    virtual ~Receiver() = default;
    virtual void event(const Event &e) = 0;
};

struct Registry {
    QMutex mutex;
    QHash<jlong, std::pair<QPointer<QObject>, Receiver *>> byId;
    jlong nextId = 1;
    bool nativesRegistered = false;
};

Registry &registry() {
    static Registry r;
    return r;
}

bool registerNatives();

// One NtBle and its entry in the registry.
class Helper {
public:
    Helper(Receiver *receiver, QObject *context, const char *factory = "createNtBle") {
        Registry &r = registry();
        {
            const QMutexLocker locker(&r.mutex);
            m_id = r.nextId++;
            r.byId.insert(m_id, {QPointer<QObject>(context), receiver});
        }
        const QJniObject activity(QNativeInterface::QAndroidApplication::context());
        if (activity.isValid() && registerNatives())
            m_ble = activity.callObjectMethod(factory, "(J)Ljava/lang/Object;", m_id);
        QJniEnvironment env;
        env.checkAndClearExceptions();
    }
    ~Helper() {
        {
            Registry &r = registry();
            const QMutexLocker locker(&r.mutex);
            r.byId.remove(m_id);
        }
        if (m_ble.isValid())
            m_ble.callMethod<void>("destroy", "()V");
    }
    Helper(const Helper &) = delete;
    Helper &operator=(const Helper &) = delete;

    bool isValid() const { return m_ble.isValid(); }
    QJniObject &ble() { return m_ble; }

    static jbyteArray bytes(QJniEnvironment &env, const QByteArray &value) {
        jbyteArray array = env->NewByteArray(jsize(value.size()));
        env->SetByteArrayRegion(array, 0, jsize(value.size()), reinterpret_cast<const jbyte *>(value.constData()));
        return array;
    }
    void callWithBytes(const char *name, const QString &id, const QByteArray &value) {
        QJniEnvironment env;
        jbyteArray array = bytes(env, value);
        m_ble.callMethod<void>(name, "(Ljava/lang/String;[B)V", QJniObject::fromString(id).object<jstring>(), array);
        env->DeleteLocalRef(array);
    }
    void callWithId(const char *name, const QString &id) {
        m_ble.callMethod<void>(name, "(Ljava/lang/String;)V", QJniObject::fromString(id).object<jstring>());
    }

private:
    jlong m_id = 0;
    QJniObject m_ble;
};

QString noActivity() {
    return QCoreApplication::translate("QBluetooth", "Bluetooth needs the activity org.nt.NtActivity.");
}

class AndroidScan final : public ScanBackend, public Receiver {
public:
    explicit AndroidScan(Listener *listener) : ScanBackend(listener), m_helper(this, &m_context) {
        m_timer.setSingleShot(true);
        QObject::connect(&m_timer, &QTimer::timeout, &m_context, [this] {
            stop();
            this->listener()->scanFinished();
        });
    }
    ~AndroidScan() override { stop(); }

    void start(int timeoutMs, QBluetoothDeviceDiscoveryAgent::DiscoveryMethods) override {
        if (!m_helper.isValid()) {
            QTimer::singleShot(0, &m_context, [this] {
                listener()->scanFailed(QBluetoothDeviceDiscoveryAgent::UnsupportedPlatformError, noActivity());
            });
            return;
        }
        m_active = true;
        m_helper.ble().callMethod<void>("startScan", "()V");
        if (timeoutMs > 0)
            m_timer.start(timeoutMs);
    }

    void stop() override {
        m_timer.stop();
        if (!m_active)
            return;
        m_active = false;
        m_helper.ble().callMethod<void>("stopScan", "()V");
    }

    void event(const Event &e) override {
        if (!m_active)
            return;
        if (e.kind == 0) {
            QBluetoothDeviceInfo info(QBluetoothAddress(e.a), e.b, 0);
            info.setCoreConfigurations(QBluetoothDeviceInfo::LowEnergyCoreConfiguration);
            info.setRssi(qint16(e.code));
            QList<QBluetoothUuid> uuids;
            for (const QString &u : e.c.split(QLatin1Char(','), Qt::SkipEmptyParts))
                uuids.append(QBluetoothUuid(u));
            info.setServiceUuids(uuids);
            listener()->scanFound(info);
            return;
        }
        if (e.kind != 1)
            return;
        m_active = false;
        m_timer.stop();
        switch (e.code) {
        case -1:
            listener()->scanFailed(QBluetoothDeviceDiscoveryAgent::PoweredOffError,
                                   QCoreApplication::translate("QBluetooth", "Bluetooth is off."));
            break;
        case -2:
            listener()->scanFailed(QBluetoothDeviceDiscoveryAgent::InvalidBluetoothAdapterError,
                                   QCoreApplication::translate("QBluetooth", "There is no Bluetooth adapter."));
            break;
        case -3:
            listener()->scanFailed(QBluetoothDeviceDiscoveryAgent::MissingPermissionsError,
                                   QCoreApplication::translate("QBluetooth", "The application may not scan."));
            break;
        default:
            listener()->scanFailed(
                QBluetoothDeviceDiscoveryAgent::InputOutputError,
                QCoreApplication::translate("QBluetooth", "The scan failed (error %1).").arg(e.code));
            break;
        }
    }

private:
    QObject m_context;
    QTimer m_timer;
    Helper m_helper;
    bool m_active = false;
};

class AndroidCentral final : public CentralBackend, public Receiver {
public:
    AndroidCentral(const QBluetoothDeviceInfo &device, Listener *listener)
        : CentralBackend(listener), m_address(device.address()), m_helper(this, &m_context) {}

    void connectToDevice() override {
        if (!m_helper.isValid()) {
            QTimer::singleShot(0, &m_context, [this] {
                listener()->centralFailed(QLowEnergyController::InvalidBluetoothAdapterError, noActivity());
            });
            return;
        }
        m_helper.ble().callMethod<void>("connect", "(Ljava/lang/String;)V",
                                        QJniObject::fromString(m_address.toString()).object<jstring>());
    }
    void disconnectFromDevice() override { m_helper.ble().callMethod<void>("disconnect", "()V"); }
    void discoverServices() override { m_helper.ble().callMethod<void>("discoverServices", "()V"); }
    void discoverDetails(const QString &serviceId) override {
        const auto it = m_services.constFind(serviceId);
        const GattService service = it == m_services.constEnd() ? GattService{} : *it;
        QTimer::singleShot(0, &m_context, [this, serviceId, service] {
            if (service.id.isEmpty())
                listener()->centralDetailsFailed(serviceId);
            else
                listener()->centralDetails(service);
        });
    }
    void write(const QString &id, const QByteArray &value, bool withResponse) override {
        m_pendingWrites[id].append(value);
        QJniEnvironment env;
        jbyteArray array = Helper::bytes(env, value);
        m_helper.ble().callMethod<void>("write", "(Ljava/lang/String;[BZ)V",
                                        QJniObject::fromString(id).object<jstring>(), array, jboolean(withResponse));
        env->DeleteLocalRef(array);
    }
    void read(const QString &id) override { m_helper.callWithId("read", id); }
    void setNotify(const QString &id, const QByteArray &cccd) override {
        m_helper.callWithBytes("setNotify", id, cccd);
    }
    void writeDescriptor(const QString &id, const QByteArray &value) override {
        m_pendingDescriptorWrites[id].append(value);
        m_helper.callWithBytes("writeDescriptor", id, value);
    }
    void readDescriptor(const QString &id) override { m_helper.callWithId("readDescriptor", id); }

    void event(const Event &e) override {
        const bool ok = e.code == 0;
        switch (e.kind) {
        case 10:
            listener()->centralConnected();
            break;
        case 11:
            listener()->centralDisconnected();
            break;
        case 12:
            failed(e.code);
            break;
        case 13:
            services(e);
            break;
        case 14:
            listener()->centralWritten(e.a, take(m_pendingWrites, e.a), ok);
            break;
        case 15:
            listener()->centralRead(e.a, e.value, ok);
            break;
        case 16:
            listener()->centralChanged(e.a, e.value);
            break;
        case 17:
            listener()->centralNotifySet(e.a, e.value, ok);
            break;
        case 18:
            listener()->centralDescriptorWritten(e.a, take(m_pendingDescriptorWrites, e.a), ok);
            break;
        case 19:
            listener()->centralDescriptorRead(e.a, e.value, ok);
            break;
        case 20:
            listener()->centralMtu(e.code);
            break;
        default:
            break;
        }
    }

private:
    static QByteArray take(QHash<QString, QList<QByteArray>> &pending, const QString &id) {
        auto it = pending.find(id);
        if (it == pending.end() || it->isEmpty())
            return {};
        QByteArray value = it->takeFirst();
        if (it->isEmpty())
            pending.erase(it);
        return value;
    }

    void failed(int code) {
        switch (code) {
        case -1:
            listener()->centralFailed(QLowEnergyController::InvalidBluetoothAdapterError,
                                      QCoreApplication::translate("QBluetooth", "Bluetooth is off."));
            break;
        case -2:
            listener()->centralFailed(QLowEnergyController::UnknownRemoteDeviceError,
                                      QCoreApplication::translate("QBluetooth", "The device is not known."));
            break;
        case -3:
            listener()->centralFailed(QLowEnergyController::MissingPermissionsError,
                                      QCoreApplication::translate("QBluetooth", "The application may not connect."));
            break;
        case 5:  // GATT_INSUFFICIENT_AUTHENTICATION
        case 15: // GATT_INSUFFICIENT_ENCRYPTION
            listener()->centralFailed(QLowEnergyController::AuthorizationError,
                                      QCoreApplication::translate("QBluetooth", "The device needs pairing."));
            break;
        default:
            listener()->centralFailed(
                QLowEnergyController::ConnectionError,
                QCoreApplication::translate("QBluetooth", "The connection failed (status %1).").arg(code));
            break;
        }
    }

    void services(const Event &e) {
        if (e.code != 0) {
            listener()->centralFailed(QLowEnergyController::UnknownError,
                                      QCoreApplication::translate("QBluetooth", "The services could not be found."));
            return;
        }
        m_services.clear();
        QList<GattService> list;
        GattService *service = nullptr;
        GattCharacteristic *characteristic = nullptr;
        // Lines "S uuid id primary", "C uuid id properties", "D uuid id", in order.
        QList<GattService> tree;
        for (const QString &line : e.a.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            const QStringList f = line.split(QLatin1Char(' '));
            if (f.size() < 3)
                continue;
            if (f.at(0) == QLatin1StringView("S")) {
                tree.append({QBluetoothUuid(f.at(1)), f.at(2), f.value(3) != QLatin1StringView("0"), {}, {}});
                service = &tree.last();
                characteristic = nullptr;
            } else if (f.at(0) == QLatin1StringView("C") && service) {
                service->characteristics.append(
                    {QBluetoothUuid(f.at(1)),
                     QLowEnergyCharacteristic::PropertyTypes::fromInt(f.value(3).toInt() & 0xff),
                     {},
                     f.at(2),
                     {}});
                characteristic = &service->characteristics.last();
            } else if (f.at(0) == QLatin1StringView("D") && characteristic) {
                characteristic->descriptors.append({QBluetoothUuid(f.at(1)), {}, f.at(2)});
            }
        }
        for (const GattService &s : tree) {
            m_services.insert(s.id, s);
            list.append({s.uuid, s.id, s.primary, {}, {}});
        }
        listener()->centralServices(list);
    }

    QObject m_context;
    QBluetoothAddress m_address;
    Helper m_helper;
    QHash<QString, GattService> m_services;
    QHash<QString, QList<QByteArray>> m_pendingWrites;
    QHash<QString, QList<QByteArray>> m_pendingDescriptorWrites;
};

QString toString(JNIEnv *env, jstring s) {
    if (!s)
        return {};
    const char *chars = env->GetStringUTFChars(s, nullptr);
    QString text = QString::fromUtf8(chars);
    env->ReleaseStringUTFChars(s, chars);
    return text;
}

// A QBluetoothSocket through NtRfcomm; events 30 to 35 (see NtActivity.java).
class AndroidSocket final : public SocketBackend, public Receiver {
public:
    explicit AndroidSocket(Listener *listener)
        : SocketBackend(listener), m_helper(this, &m_context, "createNtRfcomm") {}

    void connectToUuid(const QBluetoothAddress &address, const QBluetoothUuid &uuid) override {
        open(address, uuid.toString(QUuid::WithoutBraces), 0);
    }
    void connectToPort(const QBluetoothAddress &address, quint16 channel) override {
        open(address, QString(), channel);
    }

    void write(const QByteArray &data) override {
        if (!m_open || data.isEmpty())
            return;
        m_pending += data.size();
        QJniEnvironment env;
        jbyteArray array = Helper::bytes(env, data);
        m_helper.ble().callMethod<void>("write", "([B)V", array);
        env->DeleteLocalRef(array);
    }
    qint64 bytesToWrite() const override { return m_pending; }

    void close() override {
        m_open = false;
        m_closed = true;
        m_pending = 0;
        // The helper's destroy() closes the Android socket when the backend goes.
        if (m_helper.isValid())
            m_helper.ble().callMethod<void>("destroy", "()V");
    }

    void event(const Event &e) override {
        if (m_closed)
            return;
        switch (e.kind) {
        case 30:
            m_open = true;
            listener()->socketConnected(quint16(e.code));
            break;
        case 31:
            listener()->socketData(e.value);
            break;
        case 32:
            close();
            listener()->socketClosed();
            break;
        case 33:
            close();
            listener()->socketFailed(errorFor(e.code), textFor(e.code, e.a));
            break;
        case 34:
            m_pending = std::max<qint64>(0, m_pending - e.code);
            listener()->socketWritten(e.code);
            break;
        case 35:
            close();
            listener()->socketFailed(QBluetoothSocket::SocketError::NetworkError,
                                     e.a.isEmpty() ? QCoreApplication::translate("QBluetooth", "Writing failed.")
                                                   : e.a);
            break;
        default:
            break;
        }
    }

private:
    void open(const QBluetoothAddress &address, const QString &uuid, quint16 channel) {
        if (!m_helper.isValid()) {
            QTimer::singleShot(0, &m_context, [this] {
                if (!m_closed) {
                    m_closed = true;
                    listener()->socketFailed(QBluetoothSocket::SocketError::UnsupportedProtocolError, noActivity());
                }
            });
            return;
        }
        m_helper.ble().callMethod<void>("connect", "(Ljava/lang/String;Ljava/lang/String;I)V",
                                        QJniObject::fromString(address.toString()).object<jstring>(),
                                        uuid.isEmpty() ? nullptr : QJniObject::fromString(uuid).object<jstring>(),
                                        jint(channel));
        QJniEnvironment env;
        env.checkAndClearExceptions();
    }

    static QBluetoothSocket::SocketError errorFor(int code) {
        switch (code) {
        case -1:
            return QBluetoothSocket::SocketError::NetworkError;
        case -2:
        case -5:
            return QBluetoothSocket::SocketError::HostNotFoundError;
        case -3:
            return QBluetoothSocket::SocketError::MissingPermissionsError;
        case -4:
            return QBluetoothSocket::SocketError::ServiceNotFoundError;
        default:
            return QBluetoothSocket::SocketError::UnknownSocketError;
        }
    }

    static QString textFor(int code, const QString &message) {
        switch (code) {
        case -1:
            return QCoreApplication::translate("QBluetooth", "Bluetooth is off.");
        case -2:
            return QCoreApplication::translate("QBluetooth", "That is not a Bluetooth address.");
        case -3:
            return QCoreApplication::translate("QBluetooth", "The application may not use Bluetooth.");
        case -4:
            return QCoreApplication::translate("QBluetooth",
                                               "The device did not offer the service: is it on, in range and paired?");
        case -5:
            return QCoreApplication::translate("QBluetooth",
                                               "The device did not answer: is it on, in range and paired?");
        default:
            return message;
        }
    }

    QObject m_context;
    Helper m_helper;
    qint64 m_pending = 0;
    bool m_open = false;
    bool m_closed = false;
};

// Called by NtBle on the main thread of Android.
void nativeBleEvent(JNIEnv *env, jclass, jlong id, jint kind, jstring a, jstring b, jstring c, jbyteArray value,
                    jint code) {
    QPointer<QObject> context;
    {
        Registry &r = registry();
        const QMutexLocker locker(&r.mutex);
        context = r.byId.value(id).first;
    }
    if (!context)
        return;
    Event e;
    e.kind = int(kind);
    e.a = toString(env, a);
    e.b = toString(env, b);
    e.c = toString(env, c);
    e.code = int(code);
    if (value) {
        const jsize size = env->GetArrayLength(value);
        e.value.resize(size);
        env->GetByteArrayRegion(value, 0, size, reinterpret_cast<jbyte *>(e.value.data()));
    }
    QMetaObject::invokeMethod(
        context.data(),
        [id, e] {
            Receiver *receiver = nullptr;
            {
                Registry &r = registry();
                const QMutexLocker locker(&r.mutex);
                receiver = r.byId.value(id).second;
            }
            if (receiver)
                receiver->event(e);
        },
        Qt::QueuedConnection);
}

bool registerNatives() {
    Registry &r = registry();
    {
        const QMutexLocker locker(&r.mutex);
        if (r.nativesRegistered)
            return true;
    }
    QJniEnvironment env;
    const JNINativeMethod methods[] = {{"nativeBleEvent",
                                        "(JILjava/lang/String;Ljava/lang/String;Ljava/lang/String;[BI)V",
                                        reinterpret_cast<void *>(&nativeBleEvent)}};
    // A plain NativeActivity (packaged without a JDK) has no org.nt.NtActivity to ask.
    if (!env.findClass(kActivityClass) || !env.registerNativeMethods(kActivityClass, methods, 1))
        return false;
    const QMutexLocker locker(&r.mutex);
    r.nativesRegistered = true;
    return true;
}

} // namespace

std::unique_ptr<ScanBackend> createScanBackend(ScanBackend::Listener *listener) {
    return std::make_unique<AndroidScan>(listener);
}

std::unique_ptr<SocketBackend> createSocketBackend(SocketBackend::Listener *listener) {
    return std::make_unique<AndroidSocket>(listener);
}

std::unique_ptr<CentralBackend> createCentralBackend(const QBluetoothDeviceInfo &device,
                                                     CentralBackend::Listener *listener) {
    return std::make_unique<AndroidCentral>(device, listener);
}

// The peripheral role is not there on Android yet.
std::unique_ptr<PeripheralBackend> createPeripheralBackend(const QBluetoothAddress &, PeripheralBackend::Listener *) {
    return nullptr;
}

QBluetoothDeviceDiscoveryAgent::DiscoveryMethods supportedDiscoveryMethods() {
    return QBluetoothDeviceDiscoveryAgent::LowEnergyMethod;
}

} // namespace QtBluetoothPrivate
