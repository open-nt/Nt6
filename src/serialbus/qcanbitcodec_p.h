// MIT License - see LICENSE
//
// Reads and writes runs of bits of CAN payloads and frame identifiers, numbered as QCanSignalDescription documents:
// bit 0 is the least significant bit of the first byte; a little-endian run starts at its least significant bit and
// goes up, a big-endian run starts at its most significant bit and goes down through the byte and on to bit 7 of the
// next byte (the "Motorola" numbering of DBC files). Not part of the API.
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qsysinfo.h>

namespace QtSerialBusPrivate {

// Reads count bits (at most 64) from start into value. Returns false if they reach past the end of data.
bool readCanBits(const QByteArray &data, quint32 start, quint32 count, QSysInfo::Endian endian, quint64 *value);

// Writes the count low bits of value at start. Returns false, writing nothing, if they reach past the end of data.
bool writeCanBits(QByteArray *data, quint32 start, quint32 count, QSysInfo::Endian endian, quint64 value);

// The four bytes of a little-endian quint32, so that its bit i is bit i of the run, and back.
QByteArray canFrameIdBytes(quint32 frameId);
quint32 canFrameIdFromBytes(const QByteArray &bytes);

} // namespace QtSerialBusPrivate
