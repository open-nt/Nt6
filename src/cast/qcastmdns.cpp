// MIT License - see LICENSE
#include "qcastmdns_p.h"

namespace QtCast::Private {

namespace {

constexpr quint16 typeA = 1;
constexpr quint16 typePtr = 12;
constexpr quint16 typeTxt = 16;
constexpr quint16 typeAaaa = 28;
constexpr quint16 typeSrv = 33;

void put16(QByteArray &out, quint16 value) {
    out.append(static_cast<char>(value >> 8));
    out.append(static_cast<char>(value & 0xff));
}

class Cursor {
public:
    explicit Cursor(const QByteArray &packet) : m_packet(packet) {}

    bool atEnd() const { return m_at >= m_packet.size(); }
    qsizetype position() const { return m_at; }
    void seek(qsizetype at) { m_at = at; }
    bool failed() const { return m_failed; }

    quint8 u8() {
        if (m_at + 1 > m_packet.size())
            return fail();
        return static_cast<quint8>(m_packet.at(m_at++));
    }
    quint16 u16() {
        const quint16 high = u8();
        return static_cast<quint16>(high << 8 | u8());
    }
    quint32 u32() {
        const quint32 high = u16();
        return high << 16 | u16();
    }
    QByteArray bytes(qsizetype n) {
        if (n < 0 || m_at + n > m_packet.size()) {
            fail();
            return {};
        }
        const QByteArray out = m_packet.mid(m_at, n);
        m_at += n;
        return out;
    }

    // A name, following compression pointers (RFC 1035 4.1.4), as dot-separated labels.
    QString name() {
        QStringList labels;
        qsizetype resume = -1;
        int jumps = 0;
        while (!m_failed) {
            const quint8 length = u8();
            if (length == 0)
                break;
            if ((length & 0xc0) == 0xc0) {
                const qsizetype target = static_cast<qsizetype>((length & 0x3f) << 8 | u8());
                if (++jumps > 32 || target >= m_packet.size()) {
                    fail();
                    break;
                }
                if (resume < 0)
                    resume = m_at;
                m_at = target;
                continue;
            }
            if (length & 0xc0) {
                fail();
                break;
            }
            labels.append(QString::fromUtf8(bytes(length)));
        }
        if (resume >= 0)
            m_at = resume;
        return labels.join(QLatin1Char('.'));
    }

private:
    quint8 fail() {
        m_failed = true;
        m_at = m_packet.size();
        return 0;
    }

    const QByteArray &m_packet;
    qsizetype m_at = 0;
    bool m_failed = false;
};

bool sameName(const QString &a, const QString &b) { return a.compare(b, Qt::CaseInsensitive) == 0; }

} // namespace

QByteArray mdnsQuery(const QString &service) {
    QByteArray out;
    put16(out, 0); // id: 0 for multicast DNS
    put16(out, 0); // flags: a standard query
    put16(out, 1); // one question
    put16(out, 0);
    put16(out, 0);
    put16(out, 0);
    for (const QString &label : service.split(QLatin1Char('.'), Qt::SkipEmptyParts)) {
        const QByteArray bytes = label.toUtf8().left(63);
        out.append(static_cast<char>(bytes.size()));
        out.append(bytes);
    }
    out.append('\0');
    put16(out, typePtr);
    put16(out, 1); // class IN, multicast answer
    return out;
}

MdnsReply parseMdnsReply(const QByteArray &packet, const QString &service, bool *ok) {
    MdnsReply reply;
    Cursor in(packet);
    in.u16(); // id
    const quint16 flags = in.u16();
    const quint16 questions = in.u16();
    const int records = in.u16() + in.u16() + in.u16();
    if (in.failed() || !(flags & 0x8000)) { // not a response
        *ok = !in.failed();
        return reply;
    }
    for (int i = 0; i < questions && !in.failed(); ++i) {
        in.name();
        in.u16();
        in.u16();
    }
    struct Srv {
        QString name; // as the reply spells it
        QString target;
        quint16 port = 0;
    };
    QHash<QString, Srv> services;
    QHash<QString, QHash<QByteArray, QByteArray>> texts;
    QList<QPair<QString, quint32>> pointers;
    for (int i = 0; i < records && !in.failed(); ++i) {
        const QString name = in.name();
        const quint16 type = in.u16();
        in.u16(); // class, with the cache-flush bit
        const quint32 ttl = in.u32();
        const quint16 length = in.u16();
        const qsizetype end = in.position() + length;
        if (in.failed() || end > packet.size()) {
            *ok = false;
            return reply;
        }
        switch (type) {
        case typePtr:
            if (sameName(name, service))
                pointers.append({in.name(), ttl});
            break;
        case typeSrv: {
            in.u16(); // priority
            in.u16(); // weight
            Srv srv;
            srv.name = name;
            srv.port = in.u16();
            srv.target = in.name();
            services.insert(name.toLower(), srv);
            break;
        }
        case typeTxt: {
            QHash<QByteArray, QByteArray> text;
            while (in.position() < end && !in.failed()) {
                const QByteArray entry = in.bytes(in.u8());
                const qsizetype equals = entry.indexOf('=');
                if (equals > 0)
                    text.insert(entry.left(equals).toLower(), entry.mid(equals + 1));
                else if (!entry.isEmpty())
                    text.insert(entry.toLower(), QByteArray());
            }
            texts.insert(name.toLower(), text);
            break;
        }
        case typeA:
            if (length == 4) {
                reply.hosts.insert(name.toLower(), QHostAddress(in.u32()));
            }
            break;
        case typeAaaa:
            if (length == 16) {
                const QByteArray bytes = in.bytes(16);
                Q_IPV6ADDR address;
                for (int b = 0; b < 16; ++b)
                    address.c[b] = static_cast<quint8>(bytes.at(b));
                if (!reply.hosts.contains(name.toLower())) // IPv4 is the one a device takes connections on
                    reply.hosts.insert(name.toLower(), QHostAddress(address));
            }
            break;
        default:
            break;
        }
        in.seek(end);
    }
    if (in.failed()) {
        *ok = false;
        return reply;
    }
    // Some devices leave out the PTR record when they answer with the rest; an SRV record of the service names the
    // instance as well.
    for (auto it = services.cbegin(); it != services.cend(); ++it) {
        const bool named = std::any_of(pointers.cbegin(), pointers.cend(),
                                       [&](const QPair<QString, quint32> &p) { return sameName(p.first, it.key()); });
        if (!named && it.key().endsWith(QLatin1Char('.') + service.toLower()))
            pointers.append({it->name, 120});
    }
    for (const auto &[instanceName, ttl] : pointers) {
        MdnsInstance instance;
        instance.name = instanceName;
        instance.ttl = ttl;
        const QString key = instanceName.toLower();
        if (const auto srv = services.constFind(key); srv != services.cend()) {
            instance.target = srv->target;
            instance.port = srv->port;
        }
        instance.text = texts.value(key);
        reply.instances.append(instance);
    }
    *ok = true;
    return reply;
}

DeviceInfo deviceFromInstance(const MdnsInstance &instance, const MdnsReply &reply, const QHostAddress &sender) {
    DeviceInfo device;
    device.id = QString::fromUtf8(instance.text.value("id"));
    if (device.id.isEmpty()) {
        // The instance name ends in the id too, after the last dash of its first label.
        const QString label = instance.name.section(QLatin1Char('.'), 0, 0);
        device.id = label.section(QLatin1Char('-'), -1);
    }
    device.name = QString::fromUtf8(instance.text.value("fn"));
    if (device.name.isEmpty())
        device.name = instance.name.section(QLatin1Char('.'), 0, 0);
    device.model = QString::fromUtf8(instance.text.value("md"));
    device.statusText = QString::fromUtf8(instance.text.value("rs"));
    device.address = reply.hosts.value(instance.target.toLower(), sender);
    device.port = instance.port ? instance.port : 8009;
    return device;
}

} // namespace QtCast::Private
