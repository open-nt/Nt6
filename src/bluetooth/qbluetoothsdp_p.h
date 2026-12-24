// MIT License - see LICENSE
#pragma once

// The Service Discovery Protocol (Bluetooth Core, Vol 3, Part B) as Nt Bluetooth uses it: data elements to and from
// QVariants (the types that QBluetoothServiceInfo keeps), the PDUs of ServiceSearchAttribute, a client that asks a
// remote device for its records over L2CAP (PSM 1), and the XML form of a record that BlueZ takes when a service is
// registered (ProfileManager1.RegisterProfile, option "ServiceRecord").

#include <QtBluetooth/qbluetoothaddress.h>
#include <QtBluetooth/qbluetoothdeviceinfo.h>
#include <QtBluetooth/qbluetoothserviceinfo.h>
#include <QtBluetooth/qbluetoothuuid.h>
#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qvariant.h>

#include <memory>

namespace NtSdp {

// One data element. The value types: quint8, quint16, quint32, quint64, qint8, qint16, qint32, qint64, bool,
// QString (text), QUrl, QBluetoothUuid, QBluetoothServiceInfo::Sequence and QBluetoothServiceInfo::Alternative.
QByteArray encodeDataElement(const QVariant &value);
// Reads the data element at *pos and moves *pos past it; an invalid QVariant and *ok false if it is malformed.
QVariant decodeDataElement(const QByteArray &data, qsizetype *pos, bool *ok);

// The attributes of a record (an AttributeList: a sequence of id, value pairs) and back.
QByteArray encodeAttributeList(const QBluetoothServiceInfo &info);
bool decodeAttributeList(const QByteArray &data, qsizetype *pos, QBluetoothServiceInfo *info);

// A ServiceSearchAttributeRequest PDU for the records that have all of `uuids` (or, for an empty list, the
// PublicBrowseGroup), asking for every attribute.
QByteArray serviceSearchAttributeRequest(quint16 transaction, const QList<QBluetoothUuid> &uuids,
                                         quint16 maximumByteCount, const QByteArray &continuation);
// Reads a ServiceSearchAttributeResponse: appends its bytes of the AttributeLists to *lists and gives its
// continuation state (empty when the answer is complete). False for an error response or malformed PDU.
bool parseServiceSearchAttributeResponse(const QByteArray &pdu, quint16 transaction, QByteArray *lists,
                                         QByteArray *continuation, QString *error);
// The records of a complete AttributeLists (a sequence of AttributeLists), each with `device` set.
QList<QBluetoothServiceInfo> parseAttributeLists(const QByteArray &lists, const QBluetoothDeviceInfo &device, bool *ok);

// The record as BlueZ's XML: <record><attribute id="0x0001"><sequence><uuid value="0x1101"/></sequence>...
QString recordXml(const QBluetoothServiceInfo &info);

// Asks one remote device for its records over L2CAP, without blocking: finished() or failed() comes from the event
// loop. Deleting it stops the query.
class Client : public QObject {
    Q_OBJECT

public:
    Client(const QBluetoothAddress &localAdapter, const QBluetoothDeviceInfo &remote, QObject *parent = nullptr);
    ~Client() override;

    // `uuids` narrows the search (all must be in a record); empty asks for every public record.
    void start(const QList<QBluetoothUuid> &uuids);

Q_SIGNALS:
    void finished(const QList<QBluetoothServiceInfo> &services);
    void failed(const QString &errorString);

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace NtSdp
