// MIT License - see LICENSE
//
// PDF objects, the lexer, and the file: cross-reference tables and streams, object streams, the repair of
// damaged files, and the page tree (ISO 32000-2, clause 7).
#include "qpdfobject_p.h"

#include <QtCore/qbytearrayview.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace QtPdfPrivate {

namespace {

constexpr int MaxDepth = 64;
constexpr int MaxObjects = 8 * 1024 * 1024;

const Array &emptyArray() {
    static const Array a;
    return a;
}

int hexValue(char c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

bool isDigit(char c) { return c >= '0' && c <= '9'; }

// Parses a whole token as an integer; false if it is not one.
bool parseInteger(const char *p, const char *end, qint64 *out) {
    if (p == end)
        return false;
    bool negative = false;
    if (*p == '+' || *p == '-') {
        negative = *p == '-';
        ++p;
    }
    if (p == end)
        return false;
    qint64 v = 0;
    for (; p != end; ++p) {
        if (!isDigit(*p))
            return false;
        if (v < (Q_INT64_C(1) << 52))
            v = v * 10 + (*p - '0');
    }
    *out = negative ? -v : v;
    return true;
}

// Parses a whole token as a real number in PDF syntax (no exponent; repeated signs are tolerated).
bool parseReal(const char *p, const char *end, double *out) {
    bool negative = false;
    while (p != end && (*p == '+' || *p == '-')) {
        negative = negative != (*p == '-');
        ++p;
    }
    double v = 0.0;
    double scale = 0.0;
    bool digits = false;
    for (; p != end; ++p) {
        if (isDigit(*p)) {
            digits = true;
            if (scale == 0.0) {
                v = v * 10.0 + (*p - '0');
            } else {
                v += (*p - '0') * scale;
                scale /= 10.0;
            }
        } else if (*p == '.' && scale == 0.0) {
            scale = 0.1;
        } else if (*p == '-' && p != end) {
            // "0.00-12" happens in broken files; stop at the second number.
            break;
        } else {
            return false;
        }
    }
    if (!digits)
        return false;
    *out = negative ? -v : v;
    return true;
}

} // namespace

const Object &nullObject() {
    static const Object o;
    return o;
}

int Object::toInt(int fallback) const {
    if (type == Int)
        return static_cast<int>(qBound<qint64>(-2147483647, integer, 2147483647));
    if (type == Real && std::isfinite(real))
        return static_cast<int>(qBound(-2147483647.0, std::round(real), 2147483647.0));
    return fallback;
}

const Object &Object::operator[](const char *key) const {
    if (!isDict())
        return nullObject();
    const auto it = dict->find(QByteArray(key));
    return it == dict->end() ? nullObject() : it->second;
}

const Array &Object::items() const {
    if (isArray())
        return *array;
    return emptyArray();
}

const Object &Object::at(std::size_t i) const {
    if (!isArray() || i >= array->size())
        return nullObject();
    return (*array)[i];
}

// ---------------------------------------------------------------------------------------------------------------
// Lexer

bool Lexer::atEnd() {
    skipWhite();
    return m_pos >= m_size;
}

void Lexer::skipWhite() {
    while (m_pos < m_size) {
        const char c = m_data[m_pos];
        if (isWhite(c)) {
            ++m_pos;
        } else if (c == '%') {
            while (m_pos < m_size && m_data[m_pos] != '\n' && m_data[m_pos] != '\r')
                ++m_pos;
        } else {
            break;
        }
    }
}

QByteArray Lexer::readLiteralString() {
    QByteArray out;
    int nesting = 1;
    ++m_pos; // (
    while (m_pos < m_size) {
        char c = m_data[m_pos++];
        if (c == '(') {
            ++nesting;
        } else if (c == ')') {
            if (--nesting == 0)
                break;
        } else if (c == '\\') {
            if (m_pos >= m_size)
                break;
            c = m_data[m_pos++];
            switch (c) {
            case 'n':
                out += '\n';
                continue;
            case 'r':
                out += '\r';
                continue;
            case 't':
                out += '\t';
                continue;
            case 'b':
                out += '\b';
                continue;
            case 'f':
                out += '\f';
                continue;
            case '\r':
                if (m_pos < m_size && m_data[m_pos] == '\n')
                    ++m_pos;
                continue;
            case '\n':
                continue;
            default:
                break;
            }
            if (c >= '0' && c <= '7') {
                int v = c - '0';
                for (int i = 0; i < 2 && m_pos < m_size && m_data[m_pos] >= '0' && m_data[m_pos] <= '7'; ++i)
                    v = v * 8 + (m_data[m_pos++] - '0');
                out += static_cast<char>(v & 0xff);
                continue;
            }
            out += c; // \( \) \\ and unknown escapes
            continue;
        } else if (c == '\r') {
            if (m_pos < m_size && m_data[m_pos] == '\n')
                ++m_pos;
            c = '\n';
        }
        out += c;
    }
    return out;
}

QByteArray Lexer::readHexString() {
    QByteArray out;
    ++m_pos; // <
    int high = -1;
    while (m_pos < m_size) {
        const char c = m_data[m_pos++];
        if (c == '>')
            break;
        const int v = hexValue(c);
        if (v < 0)
            continue;
        if (high < 0) {
            high = v;
        } else {
            out += static_cast<char>((high << 4) | v);
            high = -1;
        }
    }
    if (high >= 0)
        out += static_cast<char>(high << 4);
    return out;
}

QByteArray Lexer::readName() {
    QByteArray out;
    ++m_pos; // /
    while (m_pos < m_size) {
        const char c = m_data[m_pos];
        if (isWhite(c) || isDelimiter(c))
            break;
        ++m_pos;
        if (c == '#' && m_pos + 1 < m_size && hexValue(m_data[m_pos]) >= 0 && hexValue(m_data[m_pos + 1]) >= 0) {
            out += static_cast<char>((hexValue(m_data[m_pos]) << 4) | hexValue(m_data[m_pos + 1]));
            m_pos += 2;
        } else {
            out += c;
        }
    }
    return out;
}

bool Lexer::readNumberOrKeyword(Object *out) {
    const qsizetype start = m_pos;
    while (m_pos < m_size && !isWhite(m_data[m_pos]) && !isDelimiter(m_data[m_pos]))
        ++m_pos;
    if (m_pos == start) {
        // A stray delimiter: ")", ">", "]" or "}".
        out->type = Object::Keyword;
        out->bytes = QByteArray(1, m_data[m_pos]);
        ++m_pos;
        return true;
    }
    const char *b = m_data + start;
    const char *e = m_data + m_pos;
    qint64 i = 0;
    double r = 0.0;
    if (parseInteger(b, e, &i)) {
        *out = Object::makeInt(i);
    } else if ((isDigit(*b) || *b == '-' || *b == '+' || *b == '.') && parseReal(b, e, &r)) {
        *out = Object::makeReal(r);
    } else {
        out->type = Object::Keyword;
        out->bytes = QByteArray(b, static_cast<qsizetype>(e - b));
        if (out->bytes == "true" || out->bytes == "false") {
            out->type = Object::Bool;
            out->boolean = out->bytes == "true";
            out->bytes.clear();
        } else if (out->bytes == "null") {
            out->type = Object::Null;
            out->bytes.clear();
        }
    }
    return true;
}

bool Lexer::read(Object *out, bool refs, int depth) {
    *out = Object();
    skipWhite();
    if (m_pos >= m_size || depth > MaxDepth)
        return false;
    const char c = m_data[m_pos];
    if (c == '/') {
        *out = Object::makeName(readName());
        return true;
    }
    if (c == '(') {
        *out = Object::makeString(readLiteralString());
        return true;
    }
    if (c == '<') {
        if (m_pos + 1 < m_size && m_data[m_pos + 1] == '<') {
            m_pos += 2;
            *out = Object::makeDict();
            for (;;) {
                skipWhite();
                if (m_pos >= m_size)
                    return true;
                if (m_data[m_pos] == '>') {
                    m_pos += (m_pos + 1 < m_size && m_data[m_pos + 1] == '>') ? 2 : 1;
                    return true;
                }
                Object key;
                if (!read(&key, refs, depth + 1))
                    return true;
                if (key.type != Object::Name) {
                    if (key.isKeyword("endobj") || key.isKeyword("stream")) {
                        m_pos -= key.bytes.size();
                        return true;
                    }
                    continue; // skip garbage in a damaged dictionary
                }
                Object value;
                skipWhite();
                if (m_pos < m_size && m_data[m_pos] == '>') {
                    (*out->dict)[key.bytes] = Object();
                    continue;
                }
                if (!read(&value, refs, depth + 1))
                    return true;
                if (value.isKeyword("endobj")) {
                    m_pos -= 6;
                    return true;
                }
                (*out->dict)[key.bytes] = value;
            }
        }
        *out = Object::makeString(readHexString());
        return true;
    }
    if (c == '[') {
        ++m_pos;
        *out = Object::makeArray();
        for (;;) {
            skipWhite();
            if (m_pos >= m_size)
                return true;
            if (m_data[m_pos] == ']') {
                ++m_pos;
                return true;
            }
            Object item;
            if (!read(&item, refs, depth + 1))
                return true;
            if (item.isKeyword("endobj")) {
                m_pos -= 6;
                return true;
            }
            out->array->push_back(item);
        }
    }
    if (!readNumberOrKeyword(out))
        return false;
    if (refs && out->type == Object::Int && out->integer >= 0) {
        // "n g R"
        const qsizetype save = m_pos;
        skipWhite();
        Object gen;
        if (m_pos < m_size && isDigit(m_data[m_pos]) && readNumberOrKeyword(&gen) && gen.type == Object::Int) {
            skipWhite();
            if (m_pos < m_size && m_data[m_pos] == 'R' &&
                (m_pos + 1 >= m_size || isWhite(m_data[m_pos + 1]) || isDelimiter(m_data[m_pos + 1]))) {
                ++m_pos;
                out->type = Object::Ref;
                out->gen = static_cast<int>(gen.integer);
                return true;
            }
        }
        m_pos = save;
    }
    return true;
}

QByteArray Lexer::readInlineImageData(qsizetype expected) {
    // One white-space character follows ID.
    if (m_pos < m_size && isWhite(m_data[m_pos]))
        ++m_pos;
    const qsizetype start = m_pos;
    if (expected >= 0 && start + expected <= m_size) {
        // Unfiltered data has a known length: take it if EI follows.
        qsizetype j = start + expected;
        while (j < m_size && isWhite(m_data[j]))
            ++j;
        if (j + 1 < m_size && m_data[j] == 'E' && m_data[j + 1] == 'I' &&
            (j + 2 >= m_size || isWhite(m_data[j + 2]) || isDelimiter(m_data[j + 2]))) {
            m_pos = j + 2;
            return QByteArray(m_data + start, expected);
        }
    }
    for (qsizetype i = start; i + 1 < m_size; ++i) {
        if (m_data[i] == 'E' && m_data[i + 1] == 'I' && i > start && isWhite(m_data[i - 1]) &&
            (i + 2 >= m_size || isWhite(m_data[i + 2]) || isDelimiter(m_data[i + 2]))) {
            // Accept the first EI that is followed by something that looks like content.
            qsizetype j = i + 2;
            while (j < m_size && isWhite(m_data[j]))
                ++j;
            bool plausible = true;
            for (qsizetype k = j; k < std::min(m_size, j + 32); ++k) {
                const auto u = static_cast<unsigned char>(m_data[k]);
                if (u > 0x7e || (u < 0x20 && !isWhite(m_data[k]))) {
                    plausible = false;
                    break;
                }
            }
            if (!plausible)
                continue;
            m_pos = i + 2;
            qsizetype end = i - 1;
            return QByteArray(m_data + start, end - start);
        }
    }
    m_pos = m_size;
    return QByteArray(m_data + start, m_size - start);
}

// ---------------------------------------------------------------------------------------------------------------
// Pages

double PageInfo::displayWidth() const {
    const double w = box[2] - box[0];
    const double h = box[3] - box[1];
    return (rotate == 90 || rotate == 270) ? h : w;
}

double PageInfo::displayHeight() const {
    const double w = box[2] - box[0];
    const double h = box[3] - box[1];
    return (rotate == 90 || rotate == 270) ? w : h;
}

// ---------------------------------------------------------------------------------------------------------------
// Text strings

QString File::textString(const QByteArray &bytes) {
    const auto *u = reinterpret_cast<const unsigned char *>(bytes.constData());
    const qsizetype n = bytes.size();
    QString out;
    if (n >= 2 && ((u[0] == 0xfe && u[1] == 0xff) || (u[0] == 0xff && u[1] == 0xfe))) {
        const bool big = u[0] == 0xfe;
        bool escape = false;
        for (qsizetype i = 2; i + 1 < n; i += 2) {
            const auto c = static_cast<char16_t>(big ? (u[i] << 8) | u[i + 1] : (u[i + 1] << 8) | u[i]);
            if (c == 0x1b) { // a language escape: U+001B, a language code, U+001B
                escape = !escape;
                continue;
            }
            if (!escape)
                out.append(QChar(c));
        }
        return out;
    }
    if (n >= 3 && u[0] == 0xef && u[1] == 0xbb && u[2] == 0xbf)
        return QString::fromUtf8(bytes.constData() + 3, n - 3);
    static const char16_t low[8] = {0x02d8, 0x02c7, 0x02c6, 0x02d9, 0x02dd, 0x02db, 0x02da, 0x02dc};
    static const char16_t high[33] = {0x2022, 0x2020, 0x2021, 0x2026, 0x2014, 0x2013, 0x0192, 0x2044, 0x2039,
                                      0x203a, 0x2212, 0x2030, 0x201e, 0x201c, 0x201d, 0x2018, 0x2019, 0x201a,
                                      0x2122, 0xfb01, 0xfb02, 0x0141, 0x0152, 0x0160, 0x0178, 0x017d, 0x0131,
                                      0x0142, 0x0153, 0x0161, 0x017e, 0xfffd, 0x20ac};
    out.reserve(n);
    for (qsizetype i = 0; i < n; ++i) {
        const unsigned char c = u[i];
        if (c >= 0x18 && c <= 0x1f)
            out.append(QChar(low[c - 0x18]));
        else if (c >= 0x80 && c <= 0xa0)
            out.append(QChar(high[c - 0x80]));
        else
            out.append(QChar(static_cast<char16_t>(c)));
    }
    return out;
}

// ---------------------------------------------------------------------------------------------------------------
// The file

void File::setEntry(int num, const Entry &e, bool overwrite) {
    if (num <= 0 || num >= MaxObjects)
        return;
    const auto index = static_cast<std::size_t>(num);
    if (index >= m_xref.size())
        m_xref.resize(index + 1);
    if (m_xref[index].used && !overwrite)
        return;
    m_xref[index] = e;
}

bool File::readXrefTable(Lexer &lexer) {
    // "xref" has been read: subsections of "first count" followed by 20-byte entries.
    for (;;) {
        Object first;
        Object count;
        const qsizetype save = lexer.pos();
        if (!lexer.read(&first, false) || first.type != Object::Int) {
            lexer.setPos(save);
            break;
        }
        if (!lexer.read(&count, false) || count.type != Object::Int)
            return false;
        const qint64 start = first.integer;
        for (qint64 i = 0; i < count.integer && i < MaxObjects; ++i) {
            Object offset;
            Object gen;
            Object kind;
            if (!lexer.read(&offset, false) || !lexer.read(&gen, false) || !lexer.read(&kind, false))
                return false;
            if (offset.type != Object::Int || kind.type != Object::Keyword)
                return false;
            if (start + i >= MaxObjects)
                continue;
            const int num = static_cast<int>(start + i);
            Entry e;
            e.used = true;
            if (kind.bytes == "n" && offset.integer > 0) {
                e.offset = offset.integer;
                e.gen = gen.toInt();
            }
            setEntry(num, e, false);
        }
    }
    return true;
}

bool File::readXrefStream(const Object &stream) {
    const QByteArray data = streamData(stream);
    const Object &w = stream["W"];
    if (w.size() < 3)
        return false;
    int widths[3];
    for (std::size_t i = 0; i < 3; ++i) {
        widths[i] = resolve(w.at(i)).toInt();
        if (widths[i] < 0 || widths[i] > 8)
            return false;
    }
    const int rowSize = widths[0] + widths[1] + widths[2];
    if (rowSize <= 0)
        return false;
    std::vector<std::pair<qint64, qint64>> ranges;
    const Object index = resolve(stream["Index"]);
    if (index.isArray()) {
        for (std::size_t i = 0; i + 1 < index.size(); i += 2)
            ranges.emplace_back(resolve(index.at(i)).integer, resolve(index.at(i + 1)).integer);
    } else {
        ranges.emplace_back(0, resolve(stream["Size"]).integer);
    }
    const auto *u = reinterpret_cast<const unsigned char *>(data.constData());
    qsizetype pos = 0;
    const auto field = [&](int width, qint64 fallback) {
        if (width == 0)
            return fallback;
        qint64 v = 0;
        for (int i = 0; i < width; ++i)
            v = (v << 8) | u[pos++];
        return v;
    };
    for (const auto &range : ranges) {
        for (qint64 i = 0; i < range.second && i < MaxObjects; ++i) {
            if (pos + rowSize > data.size())
                return true;
            const qint64 type = field(widths[0], 1);
            const qint64 a = field(widths[1], 0);
            const qint64 b = field(widths[2], 0);
            const qint64 num = range.first + i;
            if (num >= MaxObjects)
                continue;
            Entry e;
            e.used = true;
            if (type == 1) {
                e.offset = a;
                e.gen = static_cast<int>(b);
            } else if (type == 2) {
                e.stream = static_cast<int>(a);
                e.offset = b;
            } else if (type != 0) {
                continue;
            }
            setEntry(static_cast<int>(num), e, false);
        }
    }
    return true;
}

bool File::readXref(qint64 offset, int depth) {
    if (depth > 32 || offset < 0 || offset >= m_data.size())
        return false;
    Lexer lexer(m_data.constData(), m_data.size(), static_cast<qsizetype>(offset));
    Object first;
    if (!lexer.read(&first, false))
        return false;
    Object trailer;
    if (first.isKeyword("xref")) {
        if (!readXrefTable(lexer))
            return false;
        Object word;
        if (!lexer.read(&word, false) || !word.isKeyword("trailer"))
            return false;
        if (!lexer.read(&trailer) || !trailer.isDict())
            return false;
        // A hybrid file keeps the objects of its object streams in an extra cross-reference stream.
        const Object &stm = trailer["XRefStm"];
        if (stm.type == Object::Int)
            readXref(stm.integer, depth + 1);
    } else if (first.type == Object::Int) {
        int gen = 0;
        trailer = parseIndirect(offset, static_cast<int>(first.integer), &gen, 0);
        if (!trailer.isStream() || !trailer["Type"].isName("XRef"))
            return false;
        if (!readXrefStream(trailer))
            return false;
    } else {
        return false;
    }
    if (!m_trailer.isDict()) {
        m_trailer = Object::makeDict();
    }
    for (const auto &entry : *trailer.dict) {
        if (entry.first == "Prev" || entry.first == "XRefStm" || entry.first == "W" || entry.first == "Index" ||
            entry.first == "Filter" || entry.first == "DecodeParms" || entry.first == "Length" || entry.first == "Type")
            continue;
        if (m_trailer.dict->find(entry.first) == m_trailer.dict->end())
            (*m_trailer.dict)[entry.first] = entry.second;
    }
    const Object &prev = trailer["Prev"];
    if (prev.isNumber() && prev.integer != offset)
        readXref(static_cast<qint64>(prev.number()), depth + 1);
    return true;
}

bool File::reconstruct() {
    // Scan for "n g obj" and "trailer"; a later definition of an object replaces an earlier one.
    m_cache.clear();
    m_objectStreams.clear();
    std::vector<Entry> found;
    Object lastTrailer;
    const char *d = m_data.constData();
    const qsizetype n = m_data.size();
    std::vector<int> objectStreams;
    for (qsizetype i = 0; i + 3 <= n; ++i) {
        if (d[i] == 't' && i + 7 <= n && std::memcmp(d + i, "trailer", 7) == 0) {
            Lexer lexer(d, n, i + 7);
            Object t;
            if (lexer.read(&t) && t.isDict() && !t["Root"].isNull())
                lastTrailer = t;
            continue;
        }
        if (d[i] != 'o' || std::memcmp(d + i, "obj", 3) != 0)
            continue;
        if (i + 3 < n && !isWhite(d[i + 3]) && !isDelimiter(d[i + 3]))
            continue;
        // Walk back over "num gen ".
        qsizetype j = i - 1;
        while (j >= 0 && isWhite(d[j]))
            --j;
        const qsizetype genEnd = j + 1;
        while (j >= 0 && isDigit(d[j]))
            --j;
        const qsizetype genStart = j + 1;
        if (genStart == genEnd)
            continue;
        while (j >= 0 && isWhite(d[j]))
            --j;
        const qsizetype numEnd = j + 1;
        while (j >= 0 && isDigit(d[j]))
            --j;
        const qsizetype numStart = j + 1;
        if (numStart == numEnd || numEnd == genStart || numEnd - numStart > 8)
            continue;
        qint64 num = 0;
        qint64 gen = 0;
        parseInteger(d + numStart, d + numEnd, &num);
        parseInteger(d + genStart, d + genEnd, &gen);
        if (num <= 0 || num >= MaxObjects)
            continue;
        const auto index = static_cast<std::size_t>(num);
        if (index >= found.size())
            found.resize(index + 1);
        Entry e;
        e.used = true;
        e.offset = numStart;
        e.gen = static_cast<int>(gen);
        found[index] = e;
    }
    if (found.empty())
        return false;
    m_xref = found;
    // Objects kept in object streams.
    for (std::size_t num = 1; num < found.size(); ++num) {
        if (!found[num].used)
            continue;
        int gen = 0;
        const Object o = parseIndirect(found[num].offset, static_cast<int>(num), &gen, 0);
        if (o.isStream() && o["Type"].isName("ObjStm"))
            objectStreams.push_back(static_cast<int>(num));
        if (!lastTrailer.isDict() && o.isStream() && o["Type"].isName("XRef") && !o["Root"].isNull())
            lastTrailer = o;
        if (!lastTrailer.isDict() && o.isDict() && o["Type"].isName("Catalog")) {
            lastTrailer = Object::makeDict();
            Object ref;
            ref.type = Object::Ref;
            ref.integer = static_cast<qint64>(num);
            (*lastTrailer.dict)["Root"] = ref;
        }
    }
    for (int streamNum : objectStreams) {
        int gen = 0;
        const Object stream = parseIndirect(m_xref[static_cast<std::size_t>(streamNum)].offset, streamNum, &gen, 0);
        const QByteArray data = streamData(stream);
        Lexer lexer(data.constData(), data.size());
        const int count = resolve(stream["N"]).toInt();
        for (int k = 0; k < count && k < MaxObjects; ++k) {
            Object num;
            Object offset;
            if (!lexer.read(&num, false) || !lexer.read(&offset, false) || num.type != Object::Int)
                break;
            if (num.integer <= 0 || num.integer >= MaxObjects)
                continue;
            const auto index = static_cast<std::size_t>(num.integer);
            if (index < m_xref.size() && m_xref[index].used && m_xref[index].stream < 0)
                continue; // an object written out in the file is newer
            Entry e;
            e.used = true;
            e.stream = streamNum;
            e.offset = k;
            setEntry(static_cast<int>(num.integer), e, true);
        }
    }
    if (!lastTrailer.isDict())
        return false;
    Object trailer = Object::makeDict();
    for (const auto &entry : *lastTrailer.dict)
        (*trailer.dict)[entry.first] = entry.second;
    m_trailer = trailer;
    return true;
}

File::OpenError File::open(const QByteArray &data, const QByteArray &password) {
    std::lock_guard<std::recursive_mutex> lock(m_mutex);
    m_data = data;
    m_open = false;
    m_xref.clear();
    m_cache.clear();
    m_objectStreams.clear();
    m_pages.clear();
    m_pageByObject.clear();
    m_trailer = Object();
    m_security.reset();
    const qsizetype header = m_data.left(1024).indexOf("%PDF-");
    if (header < 0)
        return OpenError::Format;

    bool ok = false;
    const qsizetype startxref = m_data.lastIndexOf("startxref");
    if (startxref >= 0) {
        Lexer lexer(m_data.constData(), m_data.size(), startxref + 9);
        Object offset;
        if (lexer.read(&offset, false) && offset.type == Object::Int) {
            ok = readXref(offset.integer, 0);
            if (!ok && header > 0) {
                m_trailer = Object();
                m_xref.clear();
                ok = readXref(offset.integer + header, 0);
            }
        }
    }
    if (ok && !resolve(m_trailer["Root"]).isDict())
        ok = false;
    if (!ok) {
        m_trailer = Object();
        if (!reconstruct())
            return OpenError::Format;
    }

    const Object &encryptRef = m_trailer["Encrypt"];
    if (!encryptRef.isNull()) {
        if (encryptRef.isRef())
            m_encryptObject = static_cast<int>(encryptRef.integer);
        const Object encrypt = resolve(encryptRef);
        if (encrypt.isDict()) {
            QByteArray id;
            const Object ids = resolve(m_trailer["ID"]);
            if (ids.isArray() && ids.size() > 0)
                id = resolve(ids.at(0)).bytes;
            m_security = std::make_unique<Security>();
            const Security::Result r = m_security->open(*encrypt.dict, id, password);
            if (r != Security::Result::Ok) {
                m_security.reset();
                return r == Security::Result::WrongPassword ? OpenError::Password : OpenError::Security;
            }
            // Objects read before the key was known were not decrypted.
            m_cache.clear();
            m_objectStreams.clear();
        }
    }

    Object root = catalog();
    if (!root.isDict()) {
        if (!reconstruct())
            return OpenError::Format;
        root = catalog();
        if (!root.isDict())
            return OpenError::Format;
    }
    std::vector<int> visiting;
    collectPages(root["Pages"], Object(), nullptr, nullptr, 0, 0, visiting);
    if (m_pages.empty()) {
        // A damaged page tree: rebuild it from the objects of type Page.
        m_pages.clear();
        for (std::size_t num = 1; num < m_xref.size(); ++num) {
            if (!m_xref[num].used)
                continue;
            const Object o = object(static_cast<int>(num));
            if (o.isDict() && o["Type"].isName("Page")) {
                Object ref;
                ref.type = Object::Ref;
                ref.integer = static_cast<qint64>(num);
                collectPages(ref, Object(), nullptr, nullptr, 0, 0, visiting);
            }
        }
    }
    for (std::size_t i = 0; i < m_pages.size(); ++i)
        m_pageByObject[m_pages[i].objectNumber] = static_cast<int>(i);
    m_open = true;
    return OpenError::None;
}

int File::pageIndexOfObject(int num) const {
    const auto it = m_pageByObject.find(num);
    return it == m_pageByObject.end() ? -1 : it->second;
}

namespace {

bool readBox(const Object &box, double *out) {
    if (box.size() < 4)
        return false;
    double v[4];
    for (std::size_t i = 0; i < 4; ++i) {
        if (!box.at(i).isNumber())
            return false;
        v[i] = box.at(i).number();
    }
    out[0] = std::min(v[0], v[2]);
    out[1] = std::min(v[1], v[3]);
    out[2] = std::max(v[0], v[2]);
    out[3] = std::max(v[1], v[3]);
    return out[2] > out[0] && out[3] > out[1];
}

Object resolvedBox(const File &file, const Object &box) {
    Object b = file.resolve(box);
    if (!b.isArray())
        return b;
    Object out = Object::makeArray();
    for (const Object &item : b.items())
        out.array->push_back(file.resolve(item));
    return out;
}

} // namespace

void File::collectPages(const Object &nodeRef, const Object &resources, const double *media, const double *crop,
                        int rotate, int depth, std::vector<int> &visiting) {
    if (depth > MaxDepth || m_pages.size() > 1000000)
        return;
    const int num = nodeRef.isRef() ? static_cast<int>(nodeRef.integer) : 0;
    if (num && std::find(visiting.begin(), visiting.end(), num) != visiting.end())
        return;
    const Object node = resolve(nodeRef);
    if (!node.isDict())
        return;
    Object res = node["Resources"].isNull() ? resources : resolve(node["Resources"]);
    double mediaBox[4];
    double cropBox[4];
    const double *m = readBox(resolvedBox(*this, node["MediaBox"]), mediaBox) ? mediaBox : media;
    const double *c = readBox(resolvedBox(*this, node["CropBox"]), cropBox) ? cropBox : crop;
    const Object rot = resolve(node["Rotate"]);
    if (rot.isNumber())
        rotate = rot.toInt();
    const Object kids = resolve(node["Kids"]);
    const bool isTree = node["Type"].isName("Pages") || (kids.isArray() && !node["Type"].isName("Page"));
    if (isTree) {
        if (num)
            visiting.push_back(num);
        for (const Object &kid : kids.items())
            collectPages(kid, res, m, c, rotate, depth + 1, visiting);
        if (num)
            visiting.pop_back();
        return;
    }
    if (num && m_pageByObject.count(num))
        return;
    PageInfo page;
    page.dict = node;
    page.resources = res;
    page.objectNumber = num;
    if (m)
        std::copy(m, m + 4, page.box);
    if (c) {
        page.box[0] = std::max(page.box[0], c[0]);
        page.box[1] = std::max(page.box[1], c[1]);
        page.box[2] = std::min(page.box[2], c[2]);
        page.box[3] = std::min(page.box[3], c[3]);
        if (page.box[2] <= page.box[0] || page.box[3] <= page.box[1] || !m)
            std::copy(c, c + 4, page.box);
    }
    rotate %= 360;
    if (rotate < 0)
        rotate += 360;
    page.rotate = (rotate / 90) * 90;
    if (num)
        m_pageByObject[num] = static_cast<int>(m_pages.size());
    m_pages.push_back(page);
}

Object File::resolveDepth(const Object &o, int depth) const {
    if (!o.isRef())
        return o;
    if (depth > 32)
        return Object();
    const Object r = loadObject(static_cast<int>(o.integer), depth);
    return r.isRef() ? resolveDepth(r, depth + 1) : r;
}

Object File::resolve(const Object &o) const { return resolveDepth(o, 0); }

Object File::get(const Object &dict, const char *key) const { return resolve(dict[key]); }

Object File::object(int num) const { return loadObject(num, 0); }

Object File::loadObject(int num, int depth) const {
    std::lock_guard<std::recursive_mutex> lock(m_mutex);
    if (num <= 0 || static_cast<std::size_t>(num) >= m_xref.size() || depth > 32)
        return Object();
    const auto cached = m_cache.find(num);
    if (cached != m_cache.end())
        return cached->second;
    const Entry e = m_xref[static_cast<std::size_t>(num)];
    Object o;
    if (!e.used) {
        return o;
    } else if (e.stream >= 0) {
        o = fromObjectStream(e.stream, static_cast<int>(e.offset), num, depth + 1);
    } else if (e.offset >= 0) {
        int gen = 0;
        // Reserve the slot first: a stream whose /Length refers back to itself must not recurse forever.
        m_cache[num] = Object();
        o = parseIndirect(e.offset, num, &gen, depth + 1);
        if (m_security && num != m_encryptObject)
            decryptObject(&o, num, gen);
    }
    m_cache[num] = o;
    return o;
}

Object File::parseIndirect(qint64 offset, int expectedNum, int *gen, int depth) const {
    if (offset < 0 || offset >= m_data.size())
        return Object();
    Lexer lexer(m_data.constData(), m_data.size(), static_cast<qsizetype>(offset));
    Object num;
    Object g;
    Object word;
    if (!lexer.read(&num, false) || !lexer.read(&g, false) || !lexer.read(&word, false))
        return Object();
    if (num.type != Object::Int || g.type != Object::Int || !word.isKeyword("obj"))
        return Object();
    if (expectedNum > 0 && num.integer != expectedNum)
        return Object();
    *gen = g.toInt();
    Object o;
    if (!lexer.read(&o))
        return Object();
    if (!o.isDict())
        return o;
    lexer.skipWhite();
    const qsizetype save = lexer.pos();
    Object next;
    if (!lexer.read(&next, false) || !next.isKeyword("stream")) {
        lexer.setPos(save);
        return o;
    }
    // The data starts after the end of line that follows "stream".
    qsizetype start = lexer.pos();
    const char *d = m_data.constData();
    const qsizetype n = m_data.size();
    if (start < n && d[start] == '\r')
        ++start;
    if (start < n && d[start] == '\n')
        ++start;
    qint64 length = -1;
    const Object &len = o["Length"];
    if (len.type == Object::Int)
        length = len.integer;
    else if (len.isRef() && depth < 16)
        length = resolveDepth(len, depth + 1).integer;
    bool good = false;
    if (length >= 0 && start + length <= n) {
        qsizetype end = start + static_cast<qsizetype>(length);
        while (end < n && isWhite(d[end]))
            ++end;
        good = end + 9 <= n && std::memcmp(d + end, "endstream", 9) == 0;
    }
    if (!good) {
        const qsizetype end = m_data.indexOf("endstream", start);
        qsizetype stop = end < 0 ? n : end;
        if (stop > start && d[stop - 1] == '\n')
            --stop;
        if (stop > start && d[stop - 1] == '\r')
            --stop;
        length = stop - start;
    }
    o.type = Object::Stream;
    o.bytes = QByteArray(d + start, static_cast<qsizetype>(length));
    return o;
}

Object File::fromObjectStream(int streamNum, int index, int num, int depth) const {
    std::shared_ptr<ObjectStream> os;
    const auto it = m_objectStreams.find(streamNum);
    if (it != m_objectStreams.end()) {
        os = it->second;
    } else {
        os = std::make_shared<ObjectStream>();
        m_objectStreams[streamNum] = os;
        const Object stream = loadObject(streamNum, depth + 1);
        if (stream.isStream()) {
            os->data = streamData(stream);
            os->first = resolve(stream["First"]).integer;
            Lexer lexer(os->data.constData(), os->data.size());
            const int count = resolve(stream["N"]).toInt();
            for (int k = 0; k < count && k < MaxObjects; ++k) {
                Object n;
                Object off;
                if (!lexer.read(&n, false) || !lexer.read(&off, false) || n.type != Object::Int ||
                    off.type != Object::Int)
                    break;
                os->offsets.emplace_back(static_cast<int>(n.integer), off.integer);
            }
        }
    }
    qint64 offset = -1;
    if (index >= 0 && static_cast<std::size_t>(index) < os->offsets.size() &&
        os->offsets[static_cast<std::size_t>(index)].first == num) {
        offset = os->offsets[static_cast<std::size_t>(index)].second;
    } else {
        for (const auto &entry : os->offsets) {
            if (entry.first == num)
                offset = entry.second;
        }
    }
    if (offset < 0)
        return Object();
    Lexer lexer(os->data.constData(), os->data.size(), static_cast<qsizetype>(os->first + offset));
    Object o;
    lexer.read(&o);
    return o;
}

namespace {

void decryptStrings(Object *o, const Security &security, int num, int gen, int depth) {
    if (depth > MaxDepth)
        return;
    if (o->type == Object::String) {
        o->bytes = security.decrypt(o->bytes, num, gen, false);
    } else if (o->type == Object::ArrayType && o->array) {
        for (Object &item : *o->array)
            decryptStrings(&item, security, num, gen, depth + 1);
    } else if (o->isDict()) {
        for (auto &entry : *o->dict)
            decryptStrings(&entry.second, security, num, gen, depth + 1);
    }
}

} // namespace

void File::decryptObject(Object *o, int num, int gen) const {
    if (o->isStream() && (*o)["Type"].isName("XRef"))
        return;
    if ((o->isDict() && o->dict) || o->type == Object::String || o->type == Object::ArrayType)
        decryptStrings(o, *m_security, num, gen, 0);
    if (o->isStream()) {
        if ((*o)["Type"].isName("Metadata") && !m_security->encryptsMetadata())
            return;
        const Object &filter = (*o)["Filter"];
        if (filter.isName("Crypt") || (filter.isArray() && filter.at(0).isName("Crypt")))
            return; // an Identity crypt filter
        o->bytes = m_security->decrypt(o->bytes, num, gen, true);
    }
}

QByteArray File::streamData(const Object &stream, QByteArray *lastFilter, bool keepImage) const {
    if (!stream.isStream())
        return QByteArray();
    QByteArray data = stream.bytes;
    Object filters = resolve(stream["Filter"]);
    Object params = resolve(stream["DecodeParms"]);
    if (filters.isNull()) {
        filters = resolve(stream["F"]); // inline images
        params = resolve(stream["DP"]);
    }
    std::vector<QByteArray> names;
    std::vector<Object> parms;
    if (filters.isName()) {
        names.push_back(filters.bytes);
        parms.push_back(params.isArray() ? resolve(params.at(0)) : params);
    } else if (filters.isArray()) {
        for (std::size_t i = 0; i < filters.size(); ++i) {
            names.push_back(resolve(filters.at(i)).bytes);
            parms.push_back(params.isArray() ? resolve(params.at(i)) : (i == 0 ? params : Object()));
        }
    }
    for (std::size_t i = 0; i < names.size() && i < 8; ++i) {
        if (keepImage && isImageFilter(names[i])) {
            if (lastFilter)
                *lastFilter = names[i];
            return data;
        }
        Object p = parms[i];
        if (p.isDict()) {
            // Resolve the parameters that the filters read.
            Object copy = Object::makeDict();
            for (const auto &entry : *p.dict)
                (*copy.dict)[entry.first] = resolve(entry.second);
            p = copy;
        }
        QByteArray decoded;
        if (!decodeFilter(names[i], data, p, &decoded)) {
            if (lastFilter)
                *lastFilter = names[i];
            return decoded.isEmpty() ? data : decoded;
        }
        data = decoded;
    }
    if (lastFilter)
        lastFilter->clear();
    return data;
}

} // namespace QtPdfPrivate
