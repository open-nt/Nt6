// MIT License - see LICENSE
//
// IEEE 1588 management messages as ptp4l (linuxptp) takes them on its UNIX domain socket: building a GET and reading
// the RESPONSE of the data sets QTsnTimeSync reports. Shared by every platform, so that the tests can check it.
#pragma once

#include <QtCore/qbytearray.h>
#include <QtTsn/qtsntimesync.h>

namespace QtTsnPrivate {
namespace Ptp {

constexpr quint8 ActionGet = 0;
constexpr quint8 ActionResponse = 2;
constexpr quint16 TlvManagement = 0x0001;
constexpr quint16 TlvManagementError = 0x0002;
constexpr quint16 CurrentDataSet = 0x2001;
constexpr quint16 ParentDataSet = 0x2002;
constexpr quint16 PortDataSet = 0x2004;
constexpr quint16 TimeStatusNp = 0xC000; // linuxptp's own
constexpr int HeaderSize = 34;
constexpr int ManagementSize = 48; // the header, the target port and the action
constexpr int TlvHeaderSize = 6;   // type, length and management id

struct Reply {
    quint16 managementId = 0;
    quint16 sequenceId = 0;
    quint16 errorId = 0; // a MANAGEMENT_ERROR_STATUS TLV
    bool error = false;
    QByteArray data;
};

// transportSpecific is 1 for 802.1AS (gPTP): ptp4l drops management messages whose value differs from its
// configuration's.
QByteArray managementMessage(quint16 managementId, quint8 action, quint16 sequenceId, quint8 domain,
                             const QByteArray &data = QByteArray(), quint8 transportSpecific = 0);
bool parseManagement(const QByteArray &message, Reply *reply);
// Fill in the part of `status` that a data set holds; false if the data is too short.
bool readDataSet(quint16 managementId, const QByteArray &data, QTsnTimeSync::Status *status);

} // namespace Ptp
} // namespace QtTsnPrivate
