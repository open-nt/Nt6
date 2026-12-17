// MIT License - see LICENSE
#include "qtsnptpmanagement_p.h"

#include <cstring>

namespace QtTsnPrivate {
namespace Ptp {

namespace {

void put16(QByteArray &b, qsizetype at, quint16 v) {
    b[at] = static_cast<char>(v >> 8);
    b[at + 1] = static_cast<char>(v & 0xff);
}

quint64 get(const QByteArray &b, qsizetype at, int bytes) {
    quint64 v = 0;
    for (int i = 0; i < bytes; ++i)
        v = (v << 8) | static_cast<quint8>(b.at(at + i));
    return v;
}

qint64 getSigned64(const QByteArray &b, qsizetype at) { return static_cast<qint64>(get(b, at, 8)); }

// A TimeInterval: nanoseconds multiplied by 2^16.
qint64 timeInterval(const QByteArray &b, qsizetype at) { return getSigned64(b, at) / 65536; }

} // namespace

QByteArray managementMessage(quint16 managementId, quint8 action, quint16 sequenceId, quint8 domain,
                             const QByteArray &data, quint8 transportSpecific) {
    const qsizetype length = ManagementSize + TlvHeaderSize + data.size();
    QByteArray m(length, '\0');
    m[0] = static_cast<char>((transportSpecific & 0x0f) << 4 | 0x0d); // transportSpecific, messageType MANAGEMENT
    m[1] = 0x02; // versionPTP 2
    put16(m, 2, static_cast<quint16>(length));
    m[4] = static_cast<char>(domain);
    // sourcePortIdentity stays zero; ptp4l answers on the socket the request came from.
    put16(m, 30, sequenceId);
    m[32] = 0x04;                                 // controlField: management
    m[33] = 0x7f;                                 // logMessageInterval
    std::memset(m.data() + HeaderSize, 0xff, 10); // targetPortIdentity: every clock and port
    m[44] = 0;                                    // startingBoundaryHops
    m[45] = 0;                                    // boundaryHops
    m[46] = static_cast<char>(action & 0x0f);     // actionField
    put16(m, ManagementSize, TlvManagement);
    put16(m, ManagementSize + 2, static_cast<quint16>(2 + data.size()));
    put16(m, ManagementSize + 4, managementId);
    if (!data.isEmpty())
        std::memcpy(m.data() + ManagementSize + TlvHeaderSize, data.constData(), static_cast<std::size_t>(data.size()));
    return m;
}

bool parseManagement(const QByteArray &message, Reply *reply) {
    *reply = Reply();
    if (message.size() < ManagementSize + 4)
        return false;
    if ((static_cast<quint8>(message.at(0)) & 0x0f) != 0x0d || (static_cast<quint8>(message.at(1)) & 0x0f) != 2)
        return false;
    reply->sequenceId = static_cast<quint16>(get(message, 30, 2));
    const auto type = static_cast<quint16>(get(message, ManagementSize, 2));
    const auto length = static_cast<qsizetype>(get(message, ManagementSize + 2, 2));
    if (length < 2 || message.size() < ManagementSize + 4 + length)
        return false;
    if (type == TlvManagementError) {
        reply->error = true;
        reply->errorId = static_cast<quint16>(get(message, ManagementSize + 4, 2));
        if (length >= 4)
            reply->managementId = static_cast<quint16>(get(message, ManagementSize + 6, 2));
        return true;
    }
    if (type != TlvManagement || (static_cast<quint8>(message.at(46)) & 0x0f) != ActionResponse)
        return false;
    reply->managementId = static_cast<quint16>(get(message, ManagementSize + 4, 2));
    reply->data = message.mid(ManagementSize + TlvHeaderSize, length - 2);
    return true;
}

bool readDataSet(quint16 managementId, const QByteArray &d, QTsnTimeSync::Status *s) {
    switch (managementId) {
    case TimeStatusNp:
        // master_offset, ingress_time, cumulativeScaledRateOffset, scaledLastGmPhaseChange, gmTimeBaseIndicator,
        // lastGmPhaseChange (12 bytes), gmPresent, gmIdentity.
        if (d.size() < 50)
            return false;
        s->offsetFromMaster = getSigned64(d, 0);
        s->ingressTime = getSigned64(d, 8);
        s->rateRatio = 1.0 + static_cast<double>(static_cast<qint32>(get(d, 16, 4))) / 1099511627776.0; // 2^41
        s->grandmasterPresent = static_cast<qint32>(get(d, 38, 4)) != 0;
        s->grandmasterIdentity = get(d, 42, 8);
        return true;
    case CurrentDataSet:
        if (d.size() < 18)
            return false;
        s->stepsRemoved = static_cast<int>(get(d, 0, 2));
        s->offsetFromMaster = timeInterval(d, 2);
        s->meanPathDelay = timeInterval(d, 10);
        return true;
    case ParentDataSet:
        if (d.size() < 32)
            return false;
        s->parentIdentity = get(d, 0, 8);
        s->grandmasterPriority1 = static_cast<quint8>(d.at(18));
        s->grandmasterClockClass = static_cast<quint8>(d.at(19));
        s->grandmasterPriority2 = static_cast<quint8>(d.at(23));
        s->grandmasterIdentity = get(d, 24, 8);
        return true;
    case PortDataSet: {
        if (d.size() < 22)
            return false;
        const int state = static_cast<quint8>(d.at(10));
        s->portState = state >= QTsnTimeSync::Initializing && state <= QTsnTimeSync::Slave
                           ? static_cast<QTsnTimeSync::PortState>(state)
                           : QTsnTimeSync::UnknownState;
        s->peerMeanPathDelay = timeInterval(d, 12);
        return true;
    }
    default:
        return false;
    }
}

} // namespace Ptp
} // namespace QtTsnPrivate
