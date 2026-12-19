// MIT License - see LICENSE
//
// HPACK (RFC 7541): integers, string literals, the Huffman code of Appendix B and the static table of Appendix A.

#include "qhpack_p.h"

#include <array>
#include <cstring>

namespace QtPrivate {
namespace Hpack {

namespace {

struct Code {
    quint32 bits; // the code, right aligned
    quint8 length;
};

// RFC 7541, Appendix B: the code of each byte value, and of EOS (256).
constexpr Code kHuffman[257] = {
    {0x1ff8, 13},    {0x7fffd8, 23},   {0xfffffe2, 28}, {0xfffffe3, 28}, {0xfffffe4, 28},  {0xfffffe5, 28},
    {0xfffffe6, 28}, {0xfffffe7, 28},  {0xfffffe8, 28}, {0xffffea, 24},  {0x3ffffffc, 30}, {0xfffffe9, 28},
    {0xfffffea, 28}, {0x3ffffffd, 30}, {0xfffffeb, 28}, {0xfffffec, 28}, {0xfffffed, 28},  {0xfffffee, 28},
    {0xfffffef, 28}, {0xffffff0, 28},  {0xffffff1, 28}, {0xffffff2, 28}, {0x3ffffffe, 30}, {0xffffff3, 28},
    {0xffffff4, 28}, {0xffffff5, 28},  {0xffffff6, 28}, {0xffffff7, 28}, {0xffffff8, 28},  {0xffffff9, 28},
    {0xffffffa, 28}, {0xffffffb, 28},  {0x14, 6},       {0x3f8, 10},     {0x3f9, 10},      {0xffa, 12},
    {0x1ff9, 13},    {0x15, 6},        {0xf8, 8},       {0x7fa, 11},     {0x3fa, 10},      {0x3fb, 10},
    {0xf9, 8},       {0x7fb, 11},      {0xfa, 8},       {0x16, 6},       {0x17, 6},        {0x18, 6},
    {0x0, 5},        {0x1, 5},         {0x2, 5},        {0x19, 6},       {0x1a, 6},        {0x1b, 6},
    {0x1c, 6},       {0x1d, 6},        {0x1e, 6},       {0x1f, 6},       {0x5c, 7},        {0xfb, 8},
    {0x7ffc, 15},    {0x20, 6},        {0xffb, 12},     {0x3fc, 10},     {0x1ffa, 13},     {0x21, 6},
    {0x5d, 7},       {0x5e, 7},        {0x5f, 7},       {0x60, 7},       {0x61, 7},        {0x62, 7},
    {0x63, 7},       {0x64, 7},        {0x65, 7},       {0x66, 7},       {0x67, 7},        {0x68, 7},
    {0x69, 7},       {0x6a, 7},        {0x6b, 7},       {0x6c, 7},       {0x6d, 7},        {0x6e, 7},
    {0x6f, 7},       {0x70, 7},        {0x71, 7},       {0x72, 7},       {0xfc, 8},        {0x73, 7},
    {0xfd, 8},       {0x1ffb, 13},     {0x7fff0, 19},   {0x1ffc, 13},    {0x3ffc, 14},     {0x22, 6},
    {0x7ffd, 15},    {0x3, 5},         {0x23, 6},       {0x4, 5},        {0x24, 6},        {0x5, 5},
    {0x25, 6},       {0x26, 6},        {0x27, 6},       {0x6, 5},        {0x74, 7},        {0x75, 7},
    {0x28, 6},       {0x29, 6},        {0x2a, 6},       {0x7, 5},        {0x2b, 6},        {0x76, 7},
    {0x2c, 6},       {0x8, 5},         {0x9, 5},        {0x2d, 6},       {0x77, 7},        {0x78, 7},
    {0x79, 7},       {0x7a, 7},        {0x7b, 7},       {0x7ffe, 15},    {0x7fc, 11},      {0x3ffd, 14},
    {0x1ffd, 13},    {0xffffffc, 28},  {0xfffe6, 20},   {0x3fffd2, 22},  {0xfffe7, 20},    {0xfffe8, 20},
    {0x3fffd3, 22},  {0x3fffd4, 22},   {0x3fffd5, 22},  {0x7fffd9, 23},  {0x3fffd6, 22},   {0x7fffda, 23},
    {0x7fffdb, 23},  {0x7fffdc, 23},   {0x7fffdd, 23},  {0x7fffde, 23},  {0xffffeb, 24},   {0x7fffdf, 23},
    {0xffffec, 24},  {0xffffed, 24},   {0x3fffd7, 22},  {0x7fffe0, 23},  {0xffffee, 24},   {0x7fffe1, 23},
    {0x7fffe2, 23},  {0x7fffe3, 23},   {0x7fffe4, 23},  {0x1fffdc, 21},  {0x3fffd8, 22},   {0x7fffe5, 23},
    {0x3fffd9, 22},  {0x7fffe6, 23},   {0x7fffe7, 23},  {0xffffef, 24},  {0x3fffda, 22},   {0x1fffdd, 21},
    {0xfffe9, 20},   {0x3fffdb, 22},   {0x3fffdc, 22},  {0x7fffe8, 23},  {0x7fffe9, 23},   {0x1fffde, 21},
    {0x7fffea, 23},  {0x3fffdd, 22},   {0x3fffde, 22},  {0xfffff0, 24},  {0x1fffdf, 21},   {0x3fffdf, 22},
    {0x7fffeb, 23},  {0x7fffec, 23},   {0x1fffe0, 21},  {0x1fffe1, 21},  {0x3fffe0, 22},   {0x1fffe2, 21},
    {0x7fffed, 23},  {0x3fffe1, 22},   {0x7fffee, 23},  {0x7fffef, 23},  {0xfffea, 20},    {0x3fffe2, 22},
    {0x3fffe3, 22},  {0x3fffe4, 22},   {0x7ffff0, 23},  {0x3fffe5, 22},  {0x3fffe6, 22},   {0x7ffff1, 23},
    {0x3ffffe0, 26}, {0x3ffffe1, 26},  {0xfffeb, 20},   {0x7fff1, 19},   {0x3fffe7, 22},   {0x7ffff2, 23},
    {0x3fffe8, 22},  {0x1ffffec, 25},  {0x3ffffe2, 26}, {0x3ffffe3, 26}, {0x3ffffe4, 26},  {0x7ffffde, 27},
    {0x7ffffdf, 27}, {0x3ffffe5, 26},  {0xfffff1, 24},  {0x1ffffed, 25}, {0x7fff2, 19},    {0x1fffe3, 21},
    {0x3ffffe6, 26}, {0x7ffffe0, 27},  {0x7ffffe1, 27}, {0x3ffffe7, 26}, {0x7ffffe2, 27},  {0xfffff2, 24},
    {0x1fffe4, 21},  {0x1fffe5, 21},   {0x3ffffe8, 26}, {0x3ffffe9, 26}, {0xffffffd, 28},  {0x7ffffe3, 27},
    {0x7ffffe4, 27}, {0x7ffffe5, 27},  {0xfffec, 20},   {0xfffff3, 24},  {0xfffed, 20},    {0x1fffe6, 21},
    {0x3fffe9, 22},  {0x1fffe7, 21},   {0x1fffe8, 21},  {0x7ffff3, 23},  {0x3fffea, 22},   {0x3fffeb, 22},
    {0x1ffffee, 25}, {0x1ffffef, 25},  {0xfffff4, 24},  {0xfffff5, 24},  {0x3ffffea, 26},  {0x7ffff4, 23},
    {0x3ffffeb, 26}, {0x7ffffe6, 27},  {0x3ffffec, 26}, {0x3ffffed, 26}, {0x7ffffe7, 27},  {0x7ffffe8, 27},
    {0x7ffffe9, 27}, {0x7ffffea, 27},  {0x7ffffeb, 27}, {0xffffffe, 28}, {0x7ffffec, 27},  {0x7ffffed, 27},
    {0x7ffffee, 27}, {0x7ffffef, 27},  {0x7fffff0, 27}, {0x3ffffee, 26}, {0x3fffffff, 30},
};

// RFC 7541, Appendix A.
constexpr const char *kStatic[61][2] = {
    {":authority", ""},
    {":method", "GET"},
    {":method", "POST"},
    {":path", "/"},
    {":path", "/index.html"},
    {":scheme", "http"},
    {":scheme", "https"},
    {":status", "200"},
    {":status", "204"},
    {":status", "206"},
    {":status", "304"},
    {":status", "400"},
    {":status", "404"},
    {":status", "500"},
    {"accept-charset", ""},
    {"accept-encoding", "gzip, deflate"},
    {"accept-language", ""},
    {"accept-ranges", ""},
    {"accept", ""},
    {"access-control-allow-origin", ""},
    {"age", ""},
    {"allow", ""},
    {"authorization", ""},
    {"cache-control", ""},
    {"content-disposition", ""},
    {"content-encoding", ""},
    {"content-language", ""},
    {"content-length", ""},
    {"content-location", ""},
    {"content-range", ""},
    {"content-type", ""},
    {"cookie", ""},
    {"date", ""},
    {"etag", ""},
    {"expect", ""},
    {"expires", ""},
    {"from", ""},
    {"host", ""},
    {"if-match", ""},
    {"if-modified-since", ""},
    {"if-none-match", ""},
    {"if-range", ""},
    {"if-unmodified-since", ""},
    {"last-modified", ""},
    {"link", ""},
    {"location", ""},
    {"max-forwards", ""},
    {"proxy-authenticate", ""},
    {"proxy-authorization", ""},
    {"range", ""},
    {"referer", ""},
    {"refresh", ""},
    {"retry-after", ""},
    {"server", ""},
    {"set-cookie", ""},
    {"strict-transport-security", ""},
    {"transfer-encoding", ""},
    {"user-agent", ""},
    {"vary", ""},
    {"via", ""},
    {"www-authenticate", ""},
};
constexpr quint64 kStaticSize = 61;

// The decoding tree of the Huffman code: node 0 is the root; a child below 0 is the leaf of symbol -child - 1.
struct Tree {
    std::array<std::array<qint16, 2>, 256> nodes{};
    Tree() {
        int used = 1;
        for (int symbol = 0; symbol < 257; ++symbol) {
            const Code c = kHuffman[symbol];
            int node = 0;
            for (int bit = c.length - 1; bit >= 0; --bit) {
                const int b = int((c.bits >> bit) & 1U);
                if (bit == 0) {
                    nodes[size_t(node)][size_t(b)] = qint16(-symbol - 1);
                } else {
                    if (nodes[size_t(node)][size_t(b)] == 0)
                        nodes[size_t(node)][size_t(b)] = qint16(used++);
                    node = nodes[size_t(node)][size_t(b)];
                }
            }
        }
    }
};

const Tree &tree() {
    static const Tree t;
    return t;
}

bool equals(const QByteArray &a, const char *b) {
    const size_t n = std::strlen(b);
    return size_t(a.size()) == n && std::memcmp(a.constData(), b, n) == 0;
}

void writeInteger(quint64 value, int prefixBits, quint8 firstByte, QByteArray *out) {
    const quint64 max = (quint64(1) << prefixBits) - 1;
    if (value < max) {
        out->append(char(firstByte | quint8(value)));
        return;
    }
    out->append(char(firstByte | quint8(max)));
    value -= max;
    while (value >= 128) {
        out->append(char(quint8(value % 128 + 128)));
        value /= 128;
    }
    out->append(char(quint8(value)));
}

// Reads an integer with an N-bit prefix at data[*pos]. Values above 2^32 are refused.
bool readInteger(QByteArrayView data, qsizetype *pos, int prefixBits, quint64 *value) {
    if (*pos >= data.size())
        return false;
    const quint64 max = (quint64(1) << prefixBits) - 1;
    quint64 v = quint8(data[*pos]) & max;
    ++*pos;
    if (v < max) {
        *value = v;
        return true;
    }
    int shift = 0;
    for (;;) {
        if (*pos >= data.size() || shift > 28)
            return false;
        const quint8 b = quint8(data[*pos]);
        ++*pos;
        v += quint64(b & 0x7f) << shift;
        shift += 7;
        if (!(b & 0x80))
            break;
    }
    if (v > 0xffffffffULL)
        return false;
    *value = v;
    return true;
}

bool readString(QByteArrayView data, qsizetype *pos, QByteArray *out) {
    if (*pos >= data.size())
        return false;
    const bool huffman = quint8(data[*pos]) & 0x80;
    quint64 length = 0;
    if (!readInteger(data, pos, 7, &length) || length > quint64(data.size() - *pos))
        return false;
    const QByteArrayView bytes = data.sliced(*pos, qsizetype(length));
    *pos += qsizetype(length);
    out->clear();
    if (huffman)
        return huffmanDecode(bytes, out);
    out->append(bytes.data(), bytes.size());
    return true;
}

} // namespace

qsizetype huffmanEncodedSize(QByteArrayView data) {
    quint64 bits = 0;
    for (const char c : data)
        bits += kHuffman[quint8(c)].length;
    return qsizetype((bits + 7) / 8);
}

void huffmanEncode(QByteArrayView data, QByteArray *out) {
    quint64 acc = 0;
    int pending = 0; // bits in acc
    for (const char c : data) {
        const Code code = kHuffman[quint8(c)];
        acc = (acc << code.length) | code.bits;
        pending += code.length;
        while (pending >= 8) {
            pending -= 8;
            out->append(char(quint8(acc >> pending)));
        }
        acc &= (quint64(1) << pending) - 1;
    }
    if (pending > 0) // pad with the most significant bits of EOS, all ones
        out->append(char(quint8((acc << (8 - pending)) | ((1U << (8 - pending)) - 1))));
}

bool huffmanDecode(QByteArrayView data, QByteArray *out) {
    const Tree &t = tree();
    int node = 0;
    int depth = 0;       // bits read since the last symbol
    bool allOnes = true; // and whether they were all ones
    for (const char c : data) {
        const quint8 byte = quint8(c);
        for (int bit = 7; bit >= 0; --bit) {
            const int b = (byte >> bit) & 1;
            const qint16 next = t.nodes[size_t(node)][size_t(b)];
            ++depth;
            allOnes = allOnes && b == 1;
            if (next < 0) {
                const int symbol = -next - 1;
                if (symbol == 256)
                    return false; // EOS must not appear in a string
                out->append(char(quint8(symbol)));
                node = 0;
                depth = 0;
                allOnes = true;
            } else if (next == 0) {
                return false;
            } else {
                node = next;
            }
        }
    }
    // What is left must be padding: fewer than eight bits, all ones.
    return depth == 0 || (depth < 8 && allOnes);
}

void Encoder::writeString(QByteArrayView data, QByteArray *out) const {
    const qsizetype coded = m_huffman ? huffmanEncodedSize(data) : data.size();
    if (m_huffman && coded < data.size()) {
        writeInteger(quint64(coded), 7, 0x80, out);
        huffmanEncode(data, out);
    } else {
        writeInteger(quint64(data.size()), 7, 0x00, out);
        out->append(data.data(), data.size());
    }
}

void Encoder::encode(const HeaderList &headers, QByteArray *out) const {
    for (const HeaderField &h : headers) {
        quint64 nameIndex = 0;
        quint64 fullIndex = 0;
        for (quint64 i = 0; i < kStaticSize; ++i) {
            if (!equals(h.first, kStatic[i][0]))
                continue;
            if (nameIndex == 0)
                nameIndex = i + 1;
            if (equals(h.second, kStatic[i][1])) {
                fullIndex = i + 1;
                break;
            }
        }
        if (fullIndex != 0) {
            writeInteger(fullIndex, 7, 0x80, out); // indexed field
            continue;
        }
        // A literal without indexing (0000xxxx); the never-indexed form (0001xxxx) for credentials.
        const bool sensitive = h.first == "authorization" || h.first == "proxy-authorization" || h.first == "cookie";
        const quint8 first = sensitive ? 0x10 : 0x00;
        writeInteger(nameIndex, 4, first, out);
        if (nameIndex == 0)
            writeString(h.first, out);
        writeString(h.second, out);
    }
}

bool Decoder::field(quint64 index, HeaderField *out) const {
    if (index == 0)
        return false;
    if (index <= kStaticSize) {
        *out = {QByteArray(kStatic[index - 1][0]), QByteArray(kStatic[index - 1][1])};
        return true;
    }
    const quint64 dynamic = index - kStaticSize - 1;
    if (dynamic >= quint64(m_table.size()))
        return false;
    *out = m_table.at(qsizetype(dynamic));
    return true;
}

void Decoder::evict(qsizetype limit) {
    while (m_size > limit && !m_table.isEmpty()) {
        m_size -= fieldSize(m_table.constLast());
        m_table.removeLast();
    }
}

void Decoder::insert(const HeaderField &f) {
    const qsizetype size = fieldSize(f);
    if (quint64(size) > m_maxSize) { // a field larger than the table empties it (RFC 7541, 4.4)
        m_table.clear();
        m_size = 0;
        return;
    }
    evict(qsizetype(m_maxSize) - size);
    m_table.prepend(f);
    m_size += size;
}

bool Decoder::decode(QByteArrayView block, HeaderList *out, qsizetype maxListSize) {
    qsizetype pos = 0;
    qsizetype listSize = 0;
    bool fieldSeen = false;
    while (pos < block.size()) {
        const quint8 b = quint8(block[pos]);
        HeaderField f;
        if (b & 0x80) { // indexed field
            quint64 index = 0;
            if (!readInteger(block, &pos, 7, &index) || !field(index, &f))
                return false;
        } else if ((b & 0xe0) == 0x20) { // dynamic table size update, only before the first field
            quint64 size = 0;
            if (fieldSeen || !readInteger(block, &pos, 5, &size) || size > m_maxAllowed)
                return false;
            m_maxSize = size;
            evict(qsizetype(size));
            continue;
        } else { // a literal: with incremental indexing (01), without (0000) or never indexed (0001)
            const bool indexing = (b & 0xc0) == 0x40;
            quint64 nameIndex = 0;
            if (!readInteger(block, &pos, indexing ? 6 : 4, &nameIndex))
                return false;
            if (nameIndex != 0) {
                HeaderField named;
                if (!field(nameIndex, &named))
                    return false;
                f.first = named.first;
            } else if (!readString(block, &pos, &f.first)) {
                return false;
            }
            if (!readString(block, &pos, &f.second))
                return false;
            if (indexing)
                insert(f);
        }
        fieldSeen = true;
        listSize += fieldSize(f);
        if (listSize > maxListSize)
            return false;
        out->append(std::move(f));
    }
    return true;
}

} // namespace Hpack
} // namespace QtPrivate
