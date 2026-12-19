// MIT License - see LICENSE
#pragma once

// HPACK, the header compression of HTTP/2 (RFC 7541), for the HTTP/2 connection of Nt Network
// (qhttp2connection_p.h). The encoder never adds to the dynamic table of the peer: it writes each field as an index
// of the static table or as a literal that is not indexed, with Huffman coding where that is shorter. The decoder
// reads every representation, with a dynamic table of the size that the connection announced.

#include <QtCore/qbytearray.h>
#include <QtCore/qbytearrayview.h>
#include <QtCore/qlist.h>

#include <utility>

namespace QtPrivate {
namespace Hpack {

using HeaderField = std::pair<QByteArray, QByteArray>; // name (lower case), value
using HeaderList = QList<HeaderField>;

// The size that RFC 7541 counts for a field: the lengths of its name and value, and 32.
inline qsizetype fieldSize(const HeaderField &field) { return field.first.size() + field.second.size() + 32; }

// Appends the Huffman code of `data` to `out`.
void huffmanEncode(QByteArrayView data, QByteArray *out);
// The length in bytes of the Huffman code of `data`.
qsizetype huffmanEncodedSize(QByteArrayView data);
// Decodes the Huffman code `data` into `out`. Returns false if it is not a valid code (RFC 7541, 5.2).
bool huffmanDecode(QByteArrayView data, QByteArray *out);

class Encoder {
public:
    // Appends the header block of `headers` to `out`.
    void encode(const HeaderList &headers, QByteArray *out) const;

    bool huffman() const { return m_huffman; }
    void setHuffman(bool enabled) { m_huffman = enabled; }

private:
    void writeString(QByteArrayView data, QByteArray *out) const;

    bool m_huffman = true;
};

class Decoder {
public:
    // `maxTableSize` is the SETTINGS_HEADER_TABLE_SIZE that the connection announced.
    explicit Decoder(quint32 maxTableSize = 4096) : m_maxAllowed(maxTableSize), m_maxSize(maxTableSize) {}

    // Decodes one complete header block into `out`. Returns false on a compression error, after which the decoder
    // is unusable, as the connection must end. `maxListSize` limits the sum of fieldSize() of the fields.
    bool decode(QByteArrayView block, HeaderList *out, qsizetype maxListSize = 65536);

    qsizetype tableSize() const { return m_size; }
    qsizetype tableEntries() const { return m_table.size(); }

private:
    bool field(quint64 index, HeaderField *out) const;
    void insert(const HeaderField &field);
    void evict(qsizetype limit);

    HeaderList m_table; // newest first
    qsizetype m_size = 0;
    quint32 m_maxAllowed;
    quint64 m_maxSize;
};

} // namespace Hpack
} // namespace QtPrivate
