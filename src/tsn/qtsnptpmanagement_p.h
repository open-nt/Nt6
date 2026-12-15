// MIT License - see LICENSE
#pragma once

// The management messages of IEEE 1588 (PTP), as ptp4l of linuxptp answers them on its Unix socket and pmc asks:
// building a GET and reading the RESPONSE into QTsnMonitor::PtpStatus. The messages are the same on every platform;
// the socket that carries them is in qtsnptpclient_*.cpp.

#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtTsn/qtsnmonitor.h>

namespace QtTsnPtp {

// The management IDs QTsnMonitor asks for. TIME_STATUS_NP is linuxptp's own.
enum ManagementId : quint16 {
    DefaultDataSet = 0x2000,
    CurrentDataSet = 0x2001,
    ParentDataSet = 0x2002,
    PortDataSet = 0x2004,
    TimeStatusNp = 0xC000
};

// The IDs one sample asks for, in the order they are sent.
QList<quint16> sampleIds();

// A GET of id with the given sequence number, domain and transportSpecific (0 for PTP, 1 for gPTP: ptp4l drops a
// message whose transportSpecific is not that of its configuration). source is the 8-byte clock identity of the
// asker; port its port number.
QByteArray getMessage(quint16 id, quint16 sequence, int domain, int transportSpecific, const QByteArray &source,
                      quint16 port);

struct Response {
    bool valid = false;  // a management RESPONSE with a TLV
    quint16 sequence = 0;
    quint16 id = 0;
    bool error = false;  // a MANAGEMENT_ERROR_STATUS: ptp4l does not know the ID
    QByteArray data;     // the TLV's data, after the management ID
};
Response parseResponse(const QByteArray &message);

// Reads the data of a response into status; returns false if the data is too short for its ID.
bool apply(const Response &response, QTsnMonitor::PtpStatus *status);

// "001122.fffe.334455", as ptp4l prints a clock identity.
QString clockIdentityString(const QByteArray &identity);

} // namespace QtTsnPtp
