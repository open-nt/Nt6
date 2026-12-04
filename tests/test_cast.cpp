// MIT License - see LICENSE
//
// Nt Cast: the exact bytes of Cast messages and how a stream of them is read, the mDNS question and the reading of
// replies (compressed names, missing records, broken packets), Discovery against a responder inside the test, and
// Device and MediaController against a fake Cast device that speaks TLS: status, volume, heartbeat, launching,
// errors, loading media and the media commands.
//
// Nothing here needs a network or a Cast device: Discovery asks a responder on 127.0.0.1 (through
// QtCast::Private::setDiscoveryTarget(), which also keeps it off the multicast group and port 5353), and the device is
// a TLS server on 127.0.0.1 with certificates made when the test starts. Keep it that way: CI has no Cast devices.
#include <QtCast>
#include <QtCore>
#include <QtNetwork>

#include "qcastmdns_p.h"
#include "qcastmessage_p.h"
#include "test_certificates.h"

#include <cstdio>
#include <functional>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

using namespace QtCast;
namespace P = QtCast::Private;

namespace {

void spinEvents(int msecs) {
    QEventLoop loop;
    QTimer::singleShot(msecs, [&] { loop.quit(); });
    loop.exec();
}

template <typename F> bool waitFor(F cond, int timeoutMs = 5000) {
    QElapsedTimer timer;
    timer.start();
    while (!cond() && timer.elapsed() < timeoutMs)
        spinEvents(5);
    return cond();
}

QByteArray lengthPrefixed(char key, const QByteArray &value) {
    return QByteArray(1, key) + QByteArray(1, static_cast<char>(value.size())) + value;
}

void testMessages() {
    const P::Message connect =
        P::jsonMessage(QStringLiteral("sender-nt"), QStringLiteral("receiver-0"), QLatin1String(P::connectionNamespace),
                       {{QStringLiteral("type"), QStringLiteral("CONNECT")}});
    // protocol_version 0, source, destination, namespace, payload_type 0, payload_utf8.
    const QByteArray expected = QByteArray::fromHex("0800") + lengthPrefixed('\x12', "sender-nt") +
                                lengthPrefixed('\x1a', "receiver-0") +
                                lengthPrefixed('\x22', "urn:x-cast:com.google.cast.tp.connection") +
                                QByteArray::fromHex("2800") + lengthPrefixed('\x32', R"({"type":"CONNECT"})");
    CHECK(P::encode(connect) == expected);
    const QByteArray framed = P::frame(connect);
    CHECK(framed.size() == expected.size() + 4);
    CHECK(framed.left(4) == QByteArray::fromHex("000000") + QByteArray(1, static_cast<char>(expected.size())));

    const auto decoded = P::decode(expected);
    CHECK(decoded && decoded->source == QLatin1String("sender-nt") &&
          decoded->destination == QLatin1String("receiver-0") &&
          decoded->nameSpace == QLatin1String(P::connectionNamespace) && !decoded->binary);
    CHECK(decoded && decoded->json().value(QStringLiteral("type")).toString() == QLatin1String("CONNECT"));

    P::Message binary;
    binary.source = QStringLiteral("a");
    binary.destination = QStringLiteral("b");
    binary.nameSpace = QStringLiteral("urn:x-cast:test");
    binary.binary = true;
    binary.payload = QByteArray("\x00\x01\xff", 3);
    const auto back = P::decode(P::encode(binary));
    CHECK(back && back->binary && back->payload == binary.payload && back->json().isEmpty());
    // A field the reader does not know, of each wire type, is passed over.
    const QByteArray extended = P::encode(binary) + QByteArray::fromHex("4801") + QByteArray::fromHex("5501020304") +
                                QByteArray::fromHex("590102030405060708") + lengthPrefixed('\x62', "xyz");
    const auto skipped = P::decode(extended);
    CHECK(skipped && skipped->payload == binary.payload);
    // Broken or incomplete messages are not messages.
    CHECK(!P::decode(expected.left(expected.size() - 3)));
    CHECK(!P::decode(QByteArray::fromHex("0800") + lengthPrefixed('\x12', "only a source")));
    CHECK(!P::decode(QByteArray::fromHex("0f")));                     // wire type 7
    CHECK(!P::decode(QByteArray::fromHex("08ffffffffffffffffffff"))); // a varint that does not end

    // The reader takes a stream in any pieces.
    P::Reader reader;
    const QByteArray stream = framed + P::frame(binary);
    int got = 0;
    for (char byte : stream) {
        reader.append(QByteArray(1, byte));
        bool broken = true;
        while (const auto message = reader.next(&broken)) {
            ++got;
            CHECK(got != 1 || message->destination == QLatin1String("receiver-0"));
            CHECK(got != 2 || message->binary);
        }
        CHECK(!broken);
    }
    CHECK(got == 2);
    P::Reader huge;
    huge.append(QByteArray::fromHex("7fffffff"));
    bool broken = false;
    CHECK(!huge.next(&broken) && broken);
    P::Reader garbage;
    garbage.append(QByteArray::fromHex("00000002") + QByteArray::fromHex("0f00"));
    CHECK(!garbage.next(&broken) && broken);
}

// Writes the records of an mDNS reply, naming each name in full the first time and with a pointer after that.
class ReplyWriter {
public:
    ReplyWriter() { m_out = QByteArray::fromHex("000084000000") + QByteArray(6, '\0'); }

    void ptr(const QString &service, const QString &instance, quint32 ttl = 120) {
        record(service, 12, ttl, [&](qsizetype at) { return name(instance, at); });
    }
    void srv(const QString &instance, const QString &target, quint16 port) {
        record(instance, 33, 120, [&](qsizetype at) {
            QByteArray data = QByteArray::fromHex("00000000");
            data.append(static_cast<char>(port >> 8));
            data.append(static_cast<char>(port & 0xff));
            return data + name(target, at + data.size());
        });
    }
    void txt(const QString &instance, const QList<QByteArray> &entries) {
        record(instance, 16, 4500, [&](qsizetype) {
            QByteArray data;
            for (const QByteArray &entry : entries) {
                data.append(static_cast<char>(entry.size()));
                data.append(entry);
            }
            return data;
        });
    }
    void a(const QString &host, const QHostAddress &address) {
        record(host, 1, 120, [&](qsizetype) {
            const quint32 ip = address.toIPv4Address();
            QByteArray data;
            for (int shift = 24; shift >= 0; shift -= 8)
                data.append(static_cast<char>((ip >> shift) & 0xff));
            return data;
        });
    }
    QByteArray packet() const {
        QByteArray out = m_out;
        out[7] = static_cast<char>(m_records); // all as answers
        return out;
    }

private:
    // `name` as it is written at `at`: with a pointer to where its end was written before, if it was.
    QByteArray name(const QString &name, qsizetype at) {
        QByteArray out;
        const QStringList labels = name.split(QLatin1Char('.'));
        for (int i = 0; i < labels.size(); ++i) {
            const QString rest = labels.mid(i).join(QLatin1Char('.')).toLower();
            if (const auto known = m_names.constFind(rest); known != m_names.cend()) {
                out.append(static_cast<char>(0xc0 | (*known >> 8)));
                out.append(static_cast<char>(*known & 0xff));
                return out;
            }
            m_names.insert(rest, at + out.size());
            const QByteArray label = labels.at(i).toUtf8();
            out.append(static_cast<char>(label.size()));
            out.append(label);
        }
        out.append('\0');
        return out;
    }
    void record(const QString &owner, quint16 type, quint32 ttl, const std::function<QByteArray(qsizetype)> &data) {
        m_out += name(owner, m_out.size());
        const auto put16 = [this](quint16 v) {
            m_out.append(static_cast<char>(v >> 8));
            m_out.append(static_cast<char>(v & 0xff));
        };
        put16(type);
        put16(0x8001);
        put16(static_cast<quint16>(ttl >> 16));
        put16(static_cast<quint16>(ttl & 0xffff));
        const QByteArray bytes = data(m_out.size() + 2);
        put16(static_cast<quint16>(bytes.size()));
        m_out += bytes;
        ++m_records;
    }

    QByteArray m_out;
    QHash<QString, qsizetype> m_names;
    int m_records = 0;
};

const QString service = QLatin1String(P::castService);
const QString instanceName = QStringLiteral("Chromecast-Ultra-168667f0719b2984b7c6a236b04b9071._googlecast._tcp.local");

QByteArray castReply(const QString &friendly, quint32 ttl = 120,
                     const QHostAddress &address = QHostAddress(QStringLiteral("192.168.1.118"))) {
    ReplyWriter w;
    w.ptr(service, instanceName, ttl);
    w.txt(instanceName, {"id=168667f0719b2984b7c6a236b04b9071", "md=Chromecast Ultra", "fn=" + friendly.toUtf8(),
                         "rs=YouTube", "flag"});
    w.srv(instanceName, QStringLiteral("168667f0-719b-2984.local"), 8009);
    w.a(QStringLiteral("168667f0-719b-2984.local"), address);
    return w.packet();
}

void testMdns() {
    const QByteArray query = P::mdnsQuery(service);
    CHECK(query.left(12) == QByteArray::fromHex("000000000001000000000000"));
    CHECK(query.mid(12) == QByteArray("\x0b_googlecast\x04_tcp\x05local\x00\x00\x0c\x00\x01", 28));

    bool ok = false;
    const QByteArray packet = castReply(QStringLiteral("Living Room TV"));
    const P::MdnsReply reply = P::parseMdnsReply(packet, service, &ok);
    CHECK(ok && reply.instances.size() == 1);
    if (reply.instances.size() == 1) {
        const P::MdnsInstance &instance = reply.instances.first();
        CHECK(instance.name.compare(instanceName, Qt::CaseInsensitive) == 0);
        CHECK(instance.target == QLatin1String("168667f0-719b-2984.local") && instance.port == 8009);
        CHECK(instance.ttl == 120 && instance.text.contains("flag"));
        const DeviceInfo device = P::deviceFromInstance(instance, reply, QHostAddress(QStringLiteral("10.0.0.9")));
        CHECK(device.id == QLatin1String("168667f0719b2984b7c6a236b04b9071"));
        CHECK(device.name == QLatin1String("Living Room TV") && device.model == QLatin1String("Chromecast Ultra"));
        CHECK(device.statusText == QLatin1String("YouTube"));
        CHECK(device.address == QHostAddress(QStringLiteral("192.168.1.118")) && device.port == 8009);
        CHECK(device.isValid());
    }

    // An answer with only an SRV record still names the instance; with no TXT record the id comes from its name and
    // with no A record the address is the sender's.
    ReplyWriter bare;
    bare.srv(instanceName, QStringLiteral("host.local"), 8010);
    const P::MdnsReply onlySrv = P::parseMdnsReply(bare.packet(), service, &ok);
    CHECK(ok && onlySrv.instances.size() == 1);
    if (onlySrv.instances.size() == 1) {
        const DeviceInfo device =
            P::deviceFromInstance(onlySrv.instances.first(), onlySrv, QHostAddress(QStringLiteral("10.0.0.9")));
        CHECK(device.id == QLatin1String("168667f0719b2984b7c6a236b04b9071") && device.port == 8010);
        CHECK(device.address == QHostAddress(QStringLiteral("10.0.0.9")));
        CHECK(device.name == QLatin1String("Chromecast-Ultra-168667f0719b2984b7c6a236b04b9071"));
    }

    // Other services, questions and broken packets.
    ReplyWriter other;
    other.ptr(QStringLiteral("_airplay._tcp.local"), QStringLiteral("TV._airplay._tcp.local"));
    CHECK(P::parseMdnsReply(other.packet(), service, &ok).instances.isEmpty() && ok);
    CHECK(P::parseMdnsReply(query, service, &ok).instances.isEmpty() && ok); // a question, not a reply
    CHECK(P::parseMdnsReply(packet.left(packet.size() - 5), service, &ok).instances.isEmpty() && !ok);
    CHECK(P::parseMdnsReply(QByteArray::fromHex("0000"), service, &ok).instances.isEmpty() && !ok);
    // A name whose pointer points at itself.
    const QByteArray loop = QByteArray::fromHex("000084000000000100000000") + QByteArray::fromHex("c00c000c0001");
    CHECK(P::parseMdnsReply(loop, service, &ok).instances.isEmpty() && !ok);
}

// Answers the questions of a Discovery as a Cast device would.
class Responder : public QObject {
public:
    Responder() {
        socket.bind(QHostAddress(QHostAddress::LocalHost), 0);
        connect(&socket, &QUdpSocket::readyRead, this, [this] {
            while (socket.hasPendingDatagrams()) {
                QByteArray query(static_cast<qsizetype>(socket.pendingDatagramSize()), Qt::Uninitialized);
                QHostAddress from;
                quint16 port = 0;
                socket.readDatagram(query.data(), query.size(), &from, &port);
                ++questions;
                lastQuery = query;
                if (answer)
                    socket.writeDatagram(castReply(name, ttl), from, port);
            }
        });
    }
    QUdpSocket socket;
    QString name = QStringLiteral("Living Room TV");
    quint32 ttl = 120;
    bool answer = true;
    int questions = 0;
    QByteArray lastQuery;
};

void testDiscovery() {
    Responder responder;
    P::setDiscoveryTarget(QHostAddress(QHostAddress::LocalHost), responder.socket.localPort());
    Discovery discovery;
    CHECK(!discovery.isActive() && discovery.interval() == 10000);
    discovery.setInterval(10);
    CHECK(discovery.interval() == 250);
    QList<DeviceInfo> found, changed;
    QStringList lost;
    QList<bool> active;
    QObject::connect(&discovery, &Discovery::deviceFound, [&](const DeviceInfo &d) { found.append(d); });
    QObject::connect(&discovery, &Discovery::deviceChanged, [&](const DeviceInfo &d) { changed.append(d); });
    QObject::connect(&discovery, &Discovery::deviceLost, [&](const QString &id) { lost.append(id); });
    QObject::connect(&discovery, &Discovery::activeChanged, [&](bool on) { active.append(on); });
    discovery.start();
    CHECK(discovery.isActive() && active == QList<bool>{true});
    CHECK(waitFor([&] { return found.size() == 1; }));
    CHECK(responder.lastQuery == P::mdnsQuery(service));
    if (found.size() == 1) {
        CHECK(found.first().name == QLatin1String("Living Room TV"));
        CHECK(found.first().address == QHostAddress(QStringLiteral("192.168.1.118")));
    }
    CHECK(discovery.devices().size() == 1);
    CHECK(discovery.device(QStringLiteral("168667f0719b2984b7c6a236b04b9071")).model ==
          QLatin1String("Chromecast Ultra"));
    CHECK(!discovery.device(QStringLiteral("nothing")).isValid());
    // Asked again a second later and then every interval, the same answer is no news.
    CHECK(waitFor([&] { return responder.questions >= 3; }));
    CHECK(found.size() == 1 && changed.isEmpty());
    responder.name = QStringLiteral("Kitchen");
    discovery.refresh();
    CHECK(waitFor([&] { return changed.size() == 1; }));
    CHECK(!changed.isEmpty() && changed.first().name == QLatin1String("Kitchen"));
    CHECK(discovery.devices().value(0).name == QLatin1String("Kitchen"));
    // Its goodbye, a PTR record with no time to live, loses it at once.
    responder.ttl = 0;
    discovery.refresh();
    CHECK(waitFor([&] { return lost.size() == 1; }));
    CHECK(lost.value(0) == QLatin1String("168667f0719b2984b7c6a236b04b9071") && discovery.devices().isEmpty());
    discovery.stop();
    CHECK(!discovery.isActive() && active == (QList<bool>{true, false}));
    P::setDiscoveryTarget(QHostAddress(), 0);
}

// A Cast device inside the test: it speaks TLS, reads the messages it is sent and answers them as a device does.
class FakeDevice : public QTcpServer {
public:
    explicit FakeDevice(const TestPki &pki) : m_pki(pki) { listen(QHostAddress::LocalHost); }

    QList<P::Message> received;
    QSslSocket *client = nullptr;
    double volume = 0.5;
    bool muted = false;
    bool appRunning = false;
    QString playerState;
    double currentTime = 0;
    int answers = 0; // how many answers it has sent

    QList<P::Message> receivedIn(const char *nameSpace) const {
        QList<P::Message> out;
        for (const P::Message &m : received)
            if (m.nameSpace == QLatin1String(nameSpace))
                out.append(m);
        return out;
    }
    QStringList typesIn(const char *nameSpace) const {
        QStringList out;
        for (const P::Message &m : receivedIn(nameSpace))
            out.append(m.json().value(QStringLiteral("type")).toString());
        return out;
    }
    void send(const QString &source, const char *nameSpace, const QJsonObject &payload) {
        if (client)
            client->write(P::frame(P::jsonMessage(source, QStringLiteral("*"), QLatin1String(nameSpace), payload)));
        ++answers;
    }
    void sendStatus(int requestId = 0) {
        QJsonArray apps;
        if (appRunning)
            apps.append(
                QJsonObject{{QStringLiteral("appId"), QStringLiteral("CC1AD845")},
                            {QStringLiteral("displayName"), QStringLiteral("Default Media Receiver")},
                            {QStringLiteral("sessionId"), QStringLiteral("session-1")},
                            {QStringLiteral("transportId"), QStringLiteral("web-7")},
                            {QStringLiteral("statusText"), QStringLiteral("Ready To Cast")},
                            {QStringLiteral("namespaces"),
                             QJsonArray{QJsonObject{{QStringLiteral("name"), QLatin1String(P::mediaNamespace)}}}}});
        const QJsonObject status{{QStringLiteral("applications"), apps},
                                 {QStringLiteral("volume"),
                                  QJsonObject{{QStringLiteral("level"), volume}, {QStringLiteral("muted"), muted}}}};
        send(QStringLiteral("receiver-0"), P::receiverNamespace,
             {{QStringLiteral("type"), QStringLiteral("RECEIVER_STATUS")},
              {QStringLiteral("requestId"), requestId},
              {QStringLiteral("status"), status}});
    }
    void sendMediaStatus(int requestId = 0, const QString &idleReason = QString()) {
        QJsonArray list;
        if (!playerState.isEmpty()) {
            QJsonObject status{{QStringLiteral("mediaSessionId"), 3},
                               {QStringLiteral("playerState"), playerState},
                               {QStringLiteral("currentTime"), currentTime},
                               {QStringLiteral("playbackRate"), 1},
                               {QStringLiteral("media"),
                                QJsonObject{{QStringLiteral("contentId"), QStringLiteral("http://media.local/a.mp4")},
                                            {QStringLiteral("duration"), 60.0}}}};
            if (!idleReason.isEmpty())
                status.insert(QStringLiteral("idleReason"), idleReason);
            list.append(status);
        }
        send(QStringLiteral("web-7"), P::mediaNamespace,
             {{QStringLiteral("type"), QStringLiteral("MEDIA_STATUS")},
              {QStringLiteral("requestId"), requestId},
              {QStringLiteral("status"), list}});
    }

protected:
    void incomingConnection(qintptr handle) override {
        client = new QSslSocket(this);
        client->setSocketDescriptor(handle);
        client->setSslConfiguration(m_pki.serverConfiguration());
        QSslSocket *socket = client;
        connect(socket, &QIODevice::readyRead, this, [this, socket] {
            m_reader.append(socket->readAll());
            bool broken = false;
            while (const auto message = m_reader.next(&broken)) {
                received.append(*message);
                answer(*message);
            }
        });
        client->startServerEncryption();
    }

private:
    void answer(const P::Message &m) {
        const QJsonObject payload = m.json();
        const QString type = payload.value(QStringLiteral("type")).toString();
        const int request = payload.value(QStringLiteral("requestId")).toInt();
        if (m.nameSpace == QLatin1String(P::heartbeatNamespace) && type == QLatin1String("PING")) {
            send(QStringLiteral("receiver-0"), P::heartbeatNamespace,
                 {{QStringLiteral("type"), QStringLiteral("PONG")}});
        } else if (m.nameSpace == QLatin1String(P::receiverNamespace)) {
            if (type == QLatin1String("GET_STATUS")) {
                sendStatus(request);
            } else if (type == QLatin1String("SET_VOLUME")) {
                const QJsonObject v = payload.value(QStringLiteral("volume")).toObject();
                if (v.contains(QStringLiteral("level")))
                    volume = v.value(QStringLiteral("level")).toDouble();
                if (v.contains(QStringLiteral("muted")))
                    muted = v.value(QStringLiteral("muted")).toBool();
                sendStatus(request);
            } else if (type == QLatin1String("LAUNCH")) {
                if (payload.value(QStringLiteral("appId")).toString() != QLatin1String("CC1AD845")) {
                    send(QStringLiteral("receiver-0"), P::receiverNamespace,
                         {{QStringLiteral("type"), QStringLiteral("LAUNCH_ERROR")},
                          {QStringLiteral("requestId"), request},
                          {QStringLiteral("reason"), QStringLiteral("NOT_FOUND")}});
                    return;
                }
                appRunning = true;
                sendStatus(request);
            } else if (type == QLatin1String("STOP")) {
                appRunning = false;
                playerState.clear();
                sendStatus(request);
            }
        } else if (m.nameSpace == QLatin1String(P::mediaNamespace) && m.destination == QLatin1String("web-7")) {
            if (type == QLatin1String("LOAD")) {
                const QJsonObject media = payload.value(QStringLiteral("media")).toObject();
                if (media.value(QStringLiteral("contentId")).toString().contains(QLatin1String("bad"))) {
                    send(QStringLiteral("web-7"), P::mediaNamespace,
                         {{QStringLiteral("type"), QStringLiteral("LOAD_FAILED")},
                          {QStringLiteral("requestId"), request}});
                    return;
                }
                playerState = payload.value(QStringLiteral("autoplay")).toBool() ? QStringLiteral("PLAYING")
                                                                                 : QStringLiteral("PAUSED");
                currentTime = payload.value(QStringLiteral("currentTime")).toDouble();
                sendMediaStatus(request);
            } else if (type == QLatin1String("PAUSE")) {
                playerState = QStringLiteral("PAUSED");
                sendMediaStatus(request);
            } else if (type == QLatin1String("PLAY")) {
                playerState = QStringLiteral("PLAYING");
                sendMediaStatus(request);
            } else if (type == QLatin1String("SEEK")) {
                currentTime = payload.value(QStringLiteral("currentTime")).toDouble();
                sendMediaStatus(request);
            } else if (type == QLatin1String("STOP")) {
                playerState = QStringLiteral("IDLE");
                sendMediaStatus(request, QStringLiteral("CANCELLED"));
            } else if (type == QLatin1String("GET_STATUS")) {
                sendMediaStatus(request);
            }
        }
    }

    const TestPki &m_pki;
    P::Reader m_reader;
};

void testDevice(const TestPki &pki) {
    FakeDevice fake(pki);
    Device device;
    CHECK(device.state() == Device::Disconnected && device.error() == Device::NoError);
    QList<Device::State> states;
    int statuses = 0, connects = 0, disconnects = 0;
    QList<Device::Error> errors;
    QObject::connect(&device, &Device::stateChanged, [&](Device::State s) { states.append(s); });
    QObject::connect(&device, &Device::statusChanged, [&] { ++statuses; });
    QObject::connect(&device, &Device::connected, [&] { ++connects; });
    QObject::connect(&device, &Device::disconnected, [&] { ++disconnects; });
    QObject::connect(&device, &Device::errorOccurred, [&](Device::Error e, const QString &) { errors.append(e); });
    device.connectToHost(QStringLiteral("127.0.0.1"), fake.serverPort());
    CHECK(device.state() == Device::Connecting);
    CHECK(waitFor([&] { return device.state() == Device::Connected; }));
    CHECK(states == (QList<Device::State>{Device::Connecting, Device::Connected}) && connects == 1 && statuses == 1);
    CHECK(device.deviceInfo().port == fake.serverPort());
    // It opens the connection to the device and asks for its status, as itself.
    CHECK(fake.received.size() >= 2);
    if (fake.received.size() >= 2) {
        CHECK(fake.received.at(0).nameSpace == QLatin1String(P::connectionNamespace) &&
              fake.received.at(0).json().value(QStringLiteral("type")).toString() == QLatin1String("CONNECT"));
        CHECK(fake.received.at(1).json().value(QStringLiteral("type")).toString() == QLatin1String("GET_STATUS"));
        CHECK(fake.received.at(0).source == device.senderId() &&
              fake.received.at(0).destination == QLatin1String("receiver-0"));
    }
    CHECK(device.volume() == 0.5 && !device.isMuted() && device.applications().isEmpty());

    device.setVolume(0.25);
    CHECK(waitFor([&] { return device.volume() == 0.25; }));
    device.setVolume(7);
    CHECK(waitFor([&] { return device.volume() == 1.0; }));
    device.setMuted(true);
    CHECK(waitFor([&] { return device.isMuted(); }));
    CHECK(fake.typesIn(P::receiverNamespace).count(QStringLiteral("SET_VOLUME")) == 3);

    // The device's pings are answered.
    fake.send(QStringLiteral("receiver-0"), P::heartbeatNamespace, {{QStringLiteral("type"), QStringLiteral("PING")}});
    CHECK(waitFor([&] { return fake.typesIn(P::heartbeatNamespace).contains(QStringLiteral("PONG")); }));

    // Launching, a failed launch and stopping.
    device.launch(QStringLiteral("CC1AD845"));
    CHECK(waitFor([&] { return device.applications().size() == 1; }));
    const Application app = device.application(QStringLiteral("CC1AD845"));
    CHECK(app.displayName == QLatin1String("Default Media Receiver") && app.transportId == QLatin1String("web-7") &&
          app.sessionId == QLatin1String("session-1") &&
          app.namespaces == QStringList{QLatin1String(P::mediaNamespace)});
    CHECK(device.application(QStringLiteral("other")).sessionId.isEmpty());
    device.launch(QStringLiteral("NOPE"));
    CHECK(waitFor([&] { return errors.contains(Device::LaunchError); }));
    CHECK(device.state() == Device::Connected && device.errorString().isEmpty()); // the connection stays
    device.stopApplication();
    CHECK(waitFor([&] { return device.applications().isEmpty(); }));
    const auto stops = fake.receivedIn(P::receiverNamespace);
    CHECK(!stops.isEmpty() &&
          stops.last().json().value(QStringLiteral("sessionId")).toString() == QLatin1String("session-1"));

    // Messages of an application's own namespace go both ways.
    QStringList seen;
    QObject::connect(&device, &Device::messageReceived,
                     [&](const QString &source, const QString &ns, const QJsonObject &p) {
                         if (ns == QLatin1String("urn:x-cast:org.nt.test"))
                             seen.append(source + QLatin1Char(' ') + p.value(QStringLiteral("hello")).toString());
                     });
    device.connectToTransport(QStringLiteral("web-9"));
    device.connectToTransport(QStringLiteral("web-9")); // once only
    device.sendMessage(QStringLiteral("web-9"), QStringLiteral("urn:x-cast:org.nt.test"),
                       {{QStringLiteral("hello"), QStringLiteral("there")}});
    CHECK(waitFor([&] { return fake.received.last().nameSpace == QLatin1String("urn:x-cast:org.nt.test"); }));
    int connectsTo9 = 0;
    for (const P::Message &m : fake.receivedIn(P::connectionNamespace))
        connectsTo9 += m.destination == QLatin1String("web-9") ? 1 : 0;
    CHECK(connectsTo9 == 1);
    fake.client->write(
        P::frame(P::jsonMessage(QStringLiteral("web-9"), device.senderId(), QStringLiteral("urn:x-cast:org.nt.test"),
                                {{QStringLiteral("hello"), QStringLiteral("back")}})));
    CHECK(waitFor([&] { return seen == QStringList{QStringLiteral("web-9 back")}; }));

    // Closing tells the device.
    device.disconnectFromDevice();
    CHECK(device.state() == Device::Disconnected && disconnects == 1);
    CHECK(waitFor([&] {
        const QStringList types = fake.typesIn(P::connectionNamespace);
        return types.count(QStringLiteral("CLOSE")) >= 2; // to web-9 and to the device
    }));

    // The device closing the connection, and sending what is not a message.
    errors.clear();
    device.connectToHost(QStringLiteral("127.0.0.1"), fake.serverPort());
    CHECK(waitFor([&] { return device.state() == Device::Connected; }));
    fake.send(QStringLiteral("receiver-0"), P::connectionNamespace,
              {{QStringLiteral("type"), QStringLiteral("CLOSE")}});
    CHECK(waitFor([&] { return device.state() == Device::Disconnected; }));
    CHECK(errors == QList<Device::Error>{Device::ConnectionError} && !device.errorString().isEmpty());
    errors.clear();
    device.connectToHost(QStringLiteral("127.0.0.1"), fake.serverPort());
    CHECK(waitFor([&] { return device.state() == Device::Connected; }));
    fake.client->write(QByteArray::fromHex("00000003ffffff"));
    CHECK(waitFor([&] { return device.state() == Device::Disconnected; }));
    CHECK(errors == QList<Device::Error>{Device::ProtocolError});
    errors.clear();
    device.connectToHost(QStringLiteral("127.0.0.1"), fake.serverPort());
    CHECK(waitFor([&] { return device.state() == Device::Connected; }));
    fake.client->disconnectFromHost();
    CHECK(waitFor([&] { return device.state() == Device::Disconnected; }));
    CHECK(errors == QList<Device::Error>{Device::ConnectionError});

    // Nothing listens.
    QTcpServer closed;
    closed.listen(QHostAddress::LocalHost);
    const quint16 nobody = closed.serverPort();
    closed.close();
    errors.clear();
    device.connectToHost(QStringLiteral("127.0.0.1"), nobody);
    CHECK(waitFor([&] { return device.state() == Device::Disconnected; }));
    CHECK(errors == QList<Device::Error>{Device::ConnectionError});
}

void testMedia(const TestPki &pki) {
    FakeDevice fake(pki);
    Device device;
    MediaController player(&device);
    CHECK(player.device() == &device && player.appId() == QLatin1String("CC1AD845"));
    CHECK(player.playerState() == MediaController::Idle && player.mediaSessionId() == 0);
    QList<MediaController::PlayerState> states;
    QStringList errors;
    QObject::connect(&player, &MediaController::playerStateChanged,
                     [&](MediaController::PlayerState s) { states.append(s); });
    QObject::connect(&player, &MediaController::errorOccurred, [&](const QString &e) { errors.append(e); });
    // Commands with nothing loaded do nothing.
    player.play();
    player.seek(3);
    device.connectToHost(QStringLiteral("127.0.0.1"), fake.serverPort());
    CHECK(waitFor([&] { return device.state() == Device::Connected; }));

    // Loading with no receiver running launches it, connects to it and loads.
    MediaMetadata about;
    about.title = QStringLiteral("A Song");
    about.subtitle = QStringLiteral("A Band");
    about.image = QUrl(QStringLiteral("http://media.local/cover.jpg"));
    player.load(QUrl(QStringLiteral("http://media.local/a.mp4")), QStringLiteral("video/mp4"), about, true, 5);
    CHECK(waitFor([&] { return player.playerState() == MediaController::Playing; }));
    CHECK(states == QList<MediaController::PlayerState>{MediaController::Playing});
    CHECK(fake.typesIn(P::receiverNamespace).contains(QStringLiteral("LAUNCH")));
    bool connectedToApp = false;
    for (const P::Message &m : fake.receivedIn(P::connectionNamespace))
        connectedToApp = connectedToApp || m.destination == QLatin1String("web-7");
    CHECK(connectedToApp);
    const auto loads = fake.receivedIn(P::mediaNamespace);
    CHECK(!loads.isEmpty());
    if (!loads.isEmpty()) {
        const QJsonObject load = loads.first().json();
        const QJsonObject media = load.value(QStringLiteral("media")).toObject();
        const QJsonObject metadata = media.value(QStringLiteral("metadata")).toObject();
        CHECK(load.value(QStringLiteral("type")).toString() == QLatin1String("LOAD"));
        CHECK(media.value(QStringLiteral("contentId")).toString() == QLatin1String("http://media.local/a.mp4"));
        CHECK(media.value(QStringLiteral("contentType")).toString() == QLatin1String("video/mp4"));
        CHECK(media.value(QStringLiteral("streamType")).toString() == QLatin1String("BUFFERED"));
        CHECK(metadata.value(QStringLiteral("title")).toString() == QLatin1String("A Song"));
        CHECK(metadata.value(QStringLiteral("subtitle")).toString() == QLatin1String("A Band"));
        CHECK(metadata.value(QStringLiteral("images")).toArray().first().toObject().value(QStringLiteral("url")) ==
              QJsonValue(QStringLiteral("http://media.local/cover.jpg")));
        CHECK(load.value(QStringLiteral("autoplay")).toBool() &&
              load.value(QStringLiteral("currentTime")).toDouble() == 5);
        CHECK(loads.first().destination == QLatin1String("web-7") && loads.first().source == device.senderId());
    }
    CHECK(player.mediaSessionId() == 3 && player.duration() == 60.0);
    CHECK(player.source() == QUrl(QStringLiteral("http://media.local/a.mp4")));
    // While it plays, the position goes on from the last report.
    const double first = player.position();
    CHECK(first >= 5 && first < 6);
    spinEvents(150);
    CHECK(player.position() > first + 0.1);

    player.pause();
    CHECK(waitFor([&] { return player.playerState() == MediaController::Paused; }));
    const double paused = player.position();
    spinEvents(50);
    CHECK(player.position() == paused);
    player.seek(30);
    CHECK(waitFor([&] { return player.position() == 30; }));
    const auto seek = fake.receivedIn(P::mediaNamespace).last().json();
    CHECK(seek.value(QStringLiteral("type")).toString() == QLatin1String("SEEK") &&
          seek.value(QStringLiteral("mediaSessionId")).toInt() == 3);
    player.seek(1e9);
    CHECK(waitFor([&] { return fake.currentTime == 1e9; }));
    CHECK(waitFor([&] { return player.position() == 60; })); // no further than its length
    player.play();
    CHECK(waitFor([&] { return player.playerState() == MediaController::Playing; }));
    player.stop();
    CHECK(waitFor([&] { return player.playerState() == MediaController::Idle; }));
    CHECK(player.idleReason() == MediaController::Cancelled && player.mediaSessionId() == 0);
    CHECK(states == (QList<MediaController::PlayerState>{MediaController::Playing, MediaController::Paused,
                                                         MediaController::Playing, MediaController::Idle}));

    // With the receiver running, a load goes straight to it; one it cannot load is an error.
    const int launches = static_cast<int>(fake.typesIn(P::receiverNamespace).count(QStringLiteral("LAUNCH")));
    player.load(QUrl(QStringLiteral("http://media.local/b.mp3")), QStringLiteral("audio/mpeg"), MediaMetadata(), false);
    CHECK(waitFor([&] { return player.playerState() == MediaController::Paused; }));
    CHECK(fake.typesIn(P::receiverNamespace).count(QStringLiteral("LAUNCH")) == launches);
    player.load(QUrl(QStringLiteral("http://media.local/bad.mp4")), QStringLiteral("video/mp4"));
    CHECK(waitFor([&] { return !errors.isEmpty(); }));
    CHECK(errors.value(0) == QLatin1String("load failed"));

    // The receiver stopped from elsewhere: the player is idle.
    device.stopApplication();
    CHECK(waitFor([&] { return player.playerState() == MediaController::Idle; }));
    CHECK(player.mediaSessionId() == 0 && player.duration() == 0);

    // A receiver that cannot be launched.
    errors.clear();
    player.setAppId(QStringLiteral("NOPE"));
    player.load(QUrl(QStringLiteral("http://media.local/a.mp4")), QStringLiteral("video/mp4"));
    CHECK(waitFor([&] { return !errors.isEmpty(); }));
    CHECK(errors.value(0).contains(QLatin1String("NOT_FOUND")));
    player.setAppId(QString());
    CHECK(player.appId() == QLatin1String("CC1AD845"));

    // A player made for a receiver that already plays something asks what.
    fake.appRunning = true;
    fake.playerState = QStringLiteral("PLAYING");
    fake.currentTime = 12;
    MediaController late(&device);
    device.requestStatus();
    CHECK(waitFor([&] { return late.playerState() == MediaController::Playing; }));
    CHECK(late.mediaSessionId() == 3 && late.position() >= 12);
    // Disconnecting leaves the players idle.
    device.disconnectFromDevice();
    CHECK(late.playerState() == MediaController::Idle && player.playerState() == MediaController::Idle);
}

} // namespace

int main(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    testMessages();
    testMdns();
    testDiscovery();
    const TestPki pki;
    testDevice(pki);
    testMedia(pki);
    if (g_failures) {
        std::printf("%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("all cast tests passed\n");
    return 0;
}
