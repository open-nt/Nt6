// MIT License - see LICENSE
#include "qtsnptpmanagement_p.h"

namespace QtTsnPtp {

namespace {

constexpr quint8 MessageTypeManagement = 0x0D;
constexpr quint8 PtpVersion = 2;
constexpr quint8 ControlManagement = 0x04;
constexpr quint8 ActionGet = 0;
constexpr quint8 ActionResponse = 2;
constexpr quint16 TlvManagement = 0x0001;
constexpr quint16 TlvManagementErrorStatus = 0x0002;
constexpr int HeaderSize = 34;
constexpr int ManagementSize = HeaderSize + 14; // the target port identity, boundary hops and action
constexpr int ClockIdentitySize = 8;

void put16(QByteArray *out, quint16 value) {
    out->append(static_cast<char>(value >> 8));
    out->append(static_cast<char>(value & 0xFF));
}

quint16 get16(const QByteArray &in, qsizetype at) {
    return static_cast<quint16>((static_cast<quint8>(in.at(at)) << 8) | static_cast<quint8>(in.at(at + 1)));
}

quint32 get32(const QByteArray &in, qsizetype at) {
    return (static_cast<quint32>(get16(in, at)) << 16) | get16(in, at + 2);
}

qint64 get64(const QByteArray &in, qsizetype at) {
    return static_cast<qint64>((static_cast<quint64>(get32(in, at)) << 32) | get32(in, at + 4));
}

// A TimeInterval: nanoseconds times 2^16.
qint64 timeInterval(const QByteArray &in, qsizetype at) { return get64(in, at) / 65536; }

} // namespace

QList<quint16> sampleIds() { return {DefaultDataSet, CurrentDataSet, ParentDataSet, PortDataSet, TimeStatusNp}; }

QByteArray getMessage(quint16 id, quint16 sequence, int domain, int transportSpecific, const QByteArray &source,
                      quint16 port) {
    QByteArray m;
    m.reserve(ManagementSize + 6);
    m.append(static_cast<char>(((transportSpecific & 0x0F) << 4) | MessageTypeManagement));
    m.append(static_cast<char>(PtpVersion));
    put16(&m, static_cast<quint16>(ManagementSize + 6));
    m.append(static_cast<char>(domain & 0xFF));
    m.append(QByteArray(1 + 2 + 8 + 4, '\0')); // reserved, flags, correction, reserved
    m.append(source.left(ClockIdentitySize).leftJustified(ClockIdentitySize, '\0'));
    put16(&m, port);
    put16(&m, sequence);
    m.append(static_cast<char>(ControlManagement));
    m.append(static_cast<char>(0x7F)); // logMessageInterval
    m.append(QByteArray(ClockIdentitySize, '\xFF')); // every clock and port
    put16(&m, 0xFFFF);
    m.append('\0'); // startingBoundaryHops
    m.append('\0'); // boundaryHops: this clock only
    m.append(static_cast<char>(ActionGet));
    m.append('\0');
    put16(&m, TlvManagement);
    put16(&m, 2); // the management ID alone
    put16(&m, id);
    return m;
}

Response parseResponse(const QByteArray &message) {
    Response r;
    if (message.size() < ManagementSize + 6 || (static_cast<quint8>(message.at(0)) & 0x0F) != MessageTypeManagement ||
        (static_cast<quint8>(message.at(46)) & 0x0F) != ActionResponse)
        return r;
    const qsizetype length = std::min<qsizetype>(get16(message, 2), message.size());
    const quint16 type = get16(message, ManagementSize);
    const qsizetype tlvLength = get16(message, ManagementSize + 2);
    const qsizetype data = ManagementSize + 4;
    if (tlvLength < 2 || data + tlvLength > length)
        return r;
    r.sequence = get16(message, 30);
    if (type == TlvManagement) {
        r.id = get16(message, data);
        r.data = message.mid(data + 2, tlvLength - 2);
    } else if (type == TlvManagementErrorStatus && tlvLength >= 4) {
        // managementErrorId, then the managementId it is about
        r.error = true;
        r.id = get16(message, data + 2);
    } else {
        return r;
    }
    r.valid = true;
    return r;
}

QString clockIdentityString(const QByteArray &identity) {
    if (identity.size() != ClockIdentitySize)
        return {};
    const QByteArray hex = identity.toHex();
    return QString::fromLatin1(hex.left(6) + '.' + hex.mid(6, 4) + '.' + hex.mid(10, 6));
}

bool apply(const Response &response, QTsnMonitor::PtpStatus *status) {
    const QByteArray &d = response.data;
    switch (response.id) {
    case DefaultDataSet:
        // flags, reserved, numberPorts, priority1, clockQuality (4), priority2, clockIdentity
        if (d.size() < 18)
            return false;
        status->clockIdentity = clockIdentityString(d.mid(10, ClockIdentitySize));
        break;
    case CurrentDataSet:
        // stepsRemoved, offsetFromMaster, meanPathDelay
        if (d.size() < 18)
            return false;
        status->stepsRemoved = get16(d, 0);
        status->offsetFromGrandmaster = timeInterval(d, 2);
        status->meanPathDelay = timeInterval(d, 10);
        break;
    case ParentDataSet:
        // parentPortIdentity (10), parentStats, reserved, variance (2), phase change rate (4), priority1, quality
        // (4), priority2, grandmasterIdentity
        if (d.size() < 32)
            return false;
        status->grandmasterIdentity = clockIdentityString(d.mid(24, ClockIdentitySize));
        break;
    case PortDataSet: {
        // portIdentity (10), portState: of several ports, the one that receives the time tells the most.
        if (d.size() < 11)
            return false;
        const quint8 state = static_cast<quint8>(d.at(10));
        const auto portState = state >= QTsnMonitor::Initializing && state <= QTsnMonitor::TimeReceiver
                                   ? static_cast<QTsnMonitor::PtpPortState>(state)
                                   : QTsnMonitor::UnknownPortState;
        if (status->portState != QTsnMonitor::TimeReceiver)
            status->portState = portState;
        break;
    }
    case TimeStatusNp:
        // master_offset, ingress_time, cumulativeScaledRateOffset, scaledLastGmPhaseChange, gmTimeBaseIndicator,
        // lastGmPhaseChange (12), gmPresent, gmIdentity
        if (d.size() < 50)
            return false;
        status->grandmasterPresent = get32(d, 38) != 0;
        break;
    default:
        return false;
    }
    return true;
}

} // namespace QtTsnPtp
