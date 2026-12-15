// MIT License - see LICENSE
//
// PDF fonts (ISO 32000-2, 9.5 to 9.10): widths, encodings, CMaps and ToUnicode maps, and glyph outlines.
// Embedded font programs (Type 1, CFF and TrueType) are read with FreeType; a font that is not embedded is drawn
// with the system font that fontconfig finds for its name.
#include "qpdffont_p.h"

#include "qfontengine_p.h"

#include <QtGui/qfont.h>
#include <QtGui/qpainterpath.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#ifdef NT_HAVE_FREETYPE
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H
#endif

namespace QtPdfPrivate {

using QtRasterPrivate::Path;
using QtRasterPrivate::Pt;

// ---------------------------------------------------------------------------------------------------------------
// CMaps

namespace {

quint32 bytesValue(const QByteArray &b) {
    quint32 v = 0;
    for (char c : b)
        v = (v << 8) | static_cast<unsigned char>(c);
    return v;
}

QString utf16be(const QByteArray &b) {
    QString s;
    for (qsizetype i = 0; i + 1 < b.size(); i += 2)
        s.append(QChar(static_cast<char16_t>((static_cast<unsigned char>(b.at(i)) << 8) |
                                             static_cast<unsigned char>(b.at(i + 1)))));
    if (b.size() == 1)
        s.append(QChar(static_cast<char16_t>(static_cast<unsigned char>(b.at(0)))));
    return s;
}

} // namespace

void CMap::setIdentity(bool twoBytes) {
    m_identity = true;
    m_codespace.clear();
    Codespace c;
    c.bytes = twoBytes ? 2 : 1;
    c.low = 0;
    c.high = twoBytes ? 0xffff : 0xff;
    m_codespace.push_back(c);
}

void CMap::parse(const QByteArray &data) {
    Lexer lexer(data.constData(), data.size());
    std::vector<Object> operands;
    Object o;
    int guard = 0;
    while (lexer.read(&o, false) && ++guard < 4000000) {
        if (o.type != Object::Keyword) {
            operands.push_back(o);
            if (operands.size() > 4096)
                operands.erase(operands.begin());
            continue;
        }
        const QByteArray &word = o.bytes;
        if (word == "begincodespacerange") {
            Object low;
            Object high;
            while (lexer.read(&low, false) && low.isString() && lexer.read(&high, false) && high.isString()) {
                Codespace c;
                c.bytes = static_cast<int>(qBound<qsizetype>(1, low.bytes.size(), 4));
                c.low = bytesValue(low.bytes);
                c.high = bytesValue(high.bytes);
                m_codespace.push_back(c);
            }
        } else if (word == "begincidrange") {
            Object low;
            Object high;
            Object cid;
            while (lexer.read(&low, false) && low.isString() && lexer.read(&high, false) && lexer.read(&cid, false)) {
                Range r;
                r.low = bytesValue(low.bytes);
                r.high = bytesValue(high.bytes);
                r.value = static_cast<quint32>(std::max<qint64>(0, cid.integer));
                if (r.high >= r.low)
                    m_cidRanges.push_back(r);
            }
        } else if (word == "begincidchar") {
            Object code;
            Object cid;
            while (lexer.read(&code, false) && code.isString() && lexer.read(&cid, false)) {
                Range r;
                r.low = r.high = bytesValue(code.bytes);
                r.value = static_cast<quint32>(std::max<qint64>(0, cid.integer));
                m_cidRanges.push_back(r);
            }
        } else if (word == "beginbfchar") {
            Object code;
            Object dst;
            while (lexer.read(&code, false) && code.isString() && lexer.read(&dst, false)) {
                if (dst.isString())
                    m_unicode[bytesValue(code.bytes)] = utf16be(dst.bytes);
                else if (dst.isName()) {
                    const char32_t u = unicodeOfGlyphName(dst.bytes);
                    if (u)
                        m_unicode[bytesValue(code.bytes)] = QString::fromUcs4(&u, 1);
                }
            }
        } else if (word == "beginbfrange") {
            Object low;
            Object high;
            Object dst;
            while (lexer.read(&low, false) && low.isString() && lexer.read(&high, false) && lexer.read(&dst, false)) {
                const quint32 lo = bytesValue(low.bytes);
                const quint32 hi = bytesValue(high.bytes);
                if (hi < lo || hi - lo > 0x10000)
                    continue;
                if (dst.isString()) {
                    UnicodeRange r;
                    r.low = lo;
                    r.high = hi;
                    r.first = utf16be(dst.bytes);
                    m_unicodeRanges.push_back(r);
                } else if (dst.isArray()) {
                    quint32 code = lo;
                    for (const Object &item : dst.items()) {
                        if (code > hi)
                            break;
                        if (item.isString())
                            m_unicode[code] = utf16be(item.bytes);
                        ++code;
                    }
                }
            }
        } else if (word == "usecmap") {
            if (!operands.empty() && operands.back().isName()) {
                const QByteArray &name = operands.back().bytes;
                if (name == "Identity-H" || name == "Identity-V")
                    setIdentity(true);
            }
        } else if (word == "def") {
            if (operands.size() >= 2 && operands[operands.size() - 2].isName("WMode"))
                m_vertical = operands.back().toInt() == 1;
        }
        operands.clear();
    }
}

int CMap::next(const unsigned char *p, qsizetype n, quint32 *code) const {
    if (n <= 0) {
        *code = 0;
        return 1;
    }
    if (!m_codespace.empty()) {
        quint32 v = 0;
        for (int length = 1; length <= 4 && length <= n; ++length) {
            v = (v << 8) | p[length - 1];
            for (const Codespace &c : m_codespace) {
                if (c.bytes != length)
                    continue;
                // Each byte of the code must lie between the bytes of the bounds.
                bool inside = true;
                for (int i = 0; i < length && inside; ++i) {
                    const int shift = 8 * (length - 1 - i);
                    const quint32 b = (v >> shift) & 0xff;
                    inside = b >= ((c.low >> shift) & 0xff) && b <= ((c.high >> shift) & 0xff);
                }
                if (inside) {
                    *code = v;
                    return length;
                }
            }
        }
        // No code space matches: take as many bytes as the shortest range.
        int shortest = 4;
        for (const Codespace &c : m_codespace)
            shortest = std::min(shortest, c.bytes);
        shortest = static_cast<int>(std::min<qsizetype>(shortest, n));
        v = 0;
        for (int i = 0; i < shortest; ++i)
            v = (v << 8) | p[i];
        *code = v;
        return shortest;
    }
    *code = p[0];
    return 1;
}

quint32 CMap::cid(quint32 code) const {
    for (auto it = m_cidRanges.rbegin(); it != m_cidRanges.rend(); ++it) {
        if (code >= it->low && code <= it->high)
            return it->value + (code - it->low);
    }
    return m_identity || m_cidRanges.empty() ? code : 0;
}

QString CMap::unicode(quint32 code) const {
    const auto it = m_unicode.find(code);
    if (it != m_unicode.end())
        return it->second;
    for (const UnicodeRange &r : m_unicodeRanges) {
        if (code >= r.low && code <= r.high && !r.first.isEmpty()) {
            QString s = r.first;
            const char16_t last = s.at(s.size() - 1).unicode();
            s[s.size() - 1] = QChar(static_cast<char16_t>(last + (code - r.low)));
            return s;
        }
    }
    return QString();
}

// ---------------------------------------------------------------------------------------------------------------
// FreeType

#ifdef NT_HAVE_FREETYPE
namespace {

std::mutex &freetypeMutex() {
    static std::mutex m;
    return m;
}

FT_Library freetype() {
    static FT_Library library = [] {
        FT_Library l = nullptr;
        if (FT_Init_FreeType(&l) != 0)
            l = nullptr;
        return l;
    }();
    return library;
}

struct OutlineSink {
    Path *path;
    double scale;
    bool open = false;
};

Pt toPt(const FT_Vector *v, double scale) {
    return {static_cast<double>(v->x) * scale, static_cast<double>(v->y) * scale};
}

int moveTo(const FT_Vector *to, void *user) {
    auto *s = static_cast<OutlineSink *>(user);
    if (s->open)
        s->path->close();
    s->path->moveTo(toPt(to, s->scale));
    s->open = true;
    return 0;
}

int lineTo(const FT_Vector *to, void *user) {
    auto *s = static_cast<OutlineSink *>(user);
    s->path->lineTo(toPt(to, s->scale));
    return 0;
}

int conicTo(const FT_Vector *control, const FT_Vector *to, void *user) {
    auto *s = static_cast<OutlineSink *>(user);
    s->path->quadTo(toPt(control, s->scale), toPt(to, s->scale));
    return 0;
}

int cubicTo(const FT_Vector *c1, const FT_Vector *c2, const FT_Vector *to, void *user) {
    auto *s = static_cast<OutlineSink *>(user);
    s->path->cubicTo(toPt(c1, s->scale), toPt(c2, s->scale), toPt(to, s->scale));
    return 0;
}

bool selectCharmap(FT_Face face, int platform, int encoding) {
    for (int i = 0; i < face->num_charmaps; ++i) {
        FT_CharMap map = face->charmaps[i];
        if (map->platform_id == platform && map->encoding_id == encoding)
            return FT_Set_Charmap(face, map) == 0;
    }
    return false;
}

bool selectEncoding(FT_Face face, FT_Encoding encoding) {
    for (int i = 0; i < face->num_charmaps; ++i) {
        if (face->charmaps[i]->encoding == encoding)
            return FT_Set_Charmap(face, face->charmaps[i]) == 0;
    }
    return false;
}

} // namespace
#endif

// ---------------------------------------------------------------------------------------------------------------
// Fonts

Font::~Font() {
#ifdef NT_HAVE_FREETYPE
    if (m_face) {
        std::lock_guard<std::mutex> lock(freetypeMutex());
        FT_Done_Face(static_cast<FT_Face>(m_face));
    }
#endif
}

std::shared_ptr<Font> Font::load(const File &file, const Object &dictIn) {
    std::shared_ptr<Font> font(new Font);
    font->m_file = &file;
    const Object dict = file.resolve(dictIn);
    if (!dict.isDict())
        return font;
    const Object &subtype = dict["Subtype"];
    if (subtype.isName("Type0"))
        font->loadComposite(file, dict);
    else
        font->loadSimple(file, dict);
    const Object toUnicode = file.get(dict, "ToUnicode");
    if (toUnicode.isStream())
        font->m_toUnicode.parse(file.streamData(toUnicode));
    return font;
}

void Font::loadDescriptor(const File &file, const Object &descriptor) {
    if (!descriptor.isDict())
        return;
    const int flags = file.get(descriptor, "Flags").toInt();
    m_symbolic = (flags & 4) != 0 && (flags & 32) == 0;
    m_systemFixed = (flags & 1) != 0;
    m_systemItalic = (flags & 64) != 0;
    const double ascent = file.get(descriptor, "Ascent").number();
    const double descent = file.get(descriptor, "Descent").number();
    if (ascent > 0 && ascent < 3000)
        m_ascent = ascent / 1000.0;
    if (descent < 0 && descent > -3000)
        m_descent = descent / 1000.0;
    m_missingWidth = file.get(descriptor, "MissingWidth").number() / 1000.0;
    m_systemBold = file.get(descriptor, "FontWeight").number() >= 600 || (flags & (1 << 18)) != 0;
    for (const char *key : {"FontFile", "FontFile2", "FontFile3"}) {
        const Object stream = file.get(descriptor, key);
        if (!stream.isStream())
            continue;
        m_trueTypeProgram = std::strcmp(key, "FontFile2") == 0;
        const Object sub = file.get(stream, "Subtype");
        m_cff = std::strcmp(key, "FontFile3") == 0 && !sub.isName("OpenType");
        loadProgram(file.streamData(stream));
        break;
    }
}

void Font::loadProgram(const QByteArray &program) {
#ifdef NT_HAVE_FREETYPE
    if (program.isEmpty() || !freetype())
        return;
    m_program = program;
    std::lock_guard<std::mutex> lock(freetypeMutex());
    FT_Face face = nullptr;
    if (FT_New_Memory_Face(freetype(), reinterpret_cast<const FT_Byte *>(m_program.constData()),
                           static_cast<FT_Long>(m_program.size()), 0, &face) == 0) {
        m_face = face;
        m_embedded = true;
        if (FT_IS_SFNT(face))
            m_trueTypeProgram = !(face->face_flags & FT_FACE_FLAG_CID_KEYED) && FT_IS_SFNT(face);
    } else {
        m_program.clear();
    }
#else
    Q_UNUSED(program);
#endif
}

void Font::loadSystemFont(const QByteArray &baseFont, int flags) {
    QByteArray name = baseFont;
    // A subset has a tag of six capital letters and a plus sign in front of its name.
    if (name.size() > 7 && name.at(6) == '+') {
        bool tag = true;
        for (int i = 0; i < 6; ++i)
            tag = tag && name.at(i) >= 'A' && name.at(i) <= 'Z';
        if (tag)
            name = name.mid(7);
    }
    QByteArray lower = name.toLower();
    if (lower.contains("bold") || lower.contains("black") || lower.contains("heavy"))
        m_systemBold = true;
    if (lower.contains("italic") || lower.contains("oblique"))
        m_systemItalic = true;
    // "Arial,Bold", "TimesNewRoman-BoldItalic": the family is what comes before the style.
    for (char separator : {',', '-'}) {
        const qsizetype at = name.indexOf(separator);
        if (at > 0)
            name = name.left(at);
    }
    lower = name.toLower();
    if (lower.startsWith("times"))
        name = "Times";
    else if (lower.startsWith("helvetica") || lower.startsWith("arial"))
        name = "Helvetica";
    else if (lower.startsWith("courier"))
        name = "Courier";
    if (name.isEmpty())
        name = (flags & 1) ? "monospace" : ((flags & 2) ? "serif" : "sans-serif");
    m_systemFamily = name;
}

void Font::loadSimple(const File &file, const Object &dict) {
    const Object &subtype = dict["Subtype"];
    if (subtype.isName("TrueType"))
        m_kind = Kind::TrueType;
    else if (subtype.isName("Type3"))
        m_kind = Kind::Type3;
    else
        m_kind = Kind::Type1;
    const Object descriptor = file.get(dict, "FontDescriptor");
    loadDescriptor(file, descriptor);
    const QByteArray baseFont = file.get(dict, "BaseFont").bytes;
    if (baseFont.startsWith("Symbol") || baseFont.startsWith("ZapfDingbats"))
        m_symbolic = true;

    if (m_kind == Kind::Type3) {
        const Object matrix = file.get(dict, "FontMatrix");
        if (matrix.size() >= 6) {
            for (std::size_t i = 0; i < 6; ++i)
                m_fontMatrix[i] = file.resolve(matrix.at(i)).number();
        }
        m_charProcs = file.get(dict, "CharProcs");
        m_resources = file.get(dict, "Resources");
        m_ascent = 0.8;
        m_descent = -0.2;
    }

    // Widths: in glyph space, which is a thousandth of text space except for Type 3 fonts.
    const int firstChar = file.get(dict, "FirstChar").toInt();
    const Object widths = file.get(dict, "Widths");
    const double scale = m_kind == Kind::Type3 ? m_fontMatrix[0] : 0.001;
    for (std::size_t i = 0; i < widths.size(); ++i) {
        const int code = firstChar + static_cast<int>(i);
        if (code >= 0 && code < 256)
            m_widths[static_cast<quint32>(code)] = file.resolve(widths.at(i)).number() * scale;
    }

    // The encoding: a base encoding and its differences.
    const char *const *base = nullptr;
    const Object encoding = file.get(dict, "Encoding");
    Object baseName = encoding;
    if (encoding.isDict())
        baseName = file.get(encoding, "BaseEncoding");
    if (baseName.isName("WinAnsiEncoding"))
        base = winAnsiEncoding();
    else if (baseName.isName("MacRomanEncoding"))
        base = macRomanEncoding();
    else if (baseName.isName("StandardEncoding"))
        base = standardEncoding();
    if (!base && !m_symbolic && (m_kind == Kind::TrueType || !m_face)) {
        // A nonsymbolic font without an encoding uses StandardEncoding.
        base = m_kind == Kind::TrueType ? winAnsiEncoding() : standardEncoding();
    }
    if (base) {
        m_hasEncoding = !encoding.isNull() || !m_face;
        for (int c = 0; c < 256; ++c)
            if (base[c])
                m_names[static_cast<std::size_t>(c)] = QByteArray(base[c]);
    }
    if (encoding.isDict()) {
        const Object differences = file.get(encoding, "Differences");
        int code = 0;
        for (const Object &item : differences.items()) {
            const Object v = file.resolve(item);
            if (v.isNumber()) {
                code = v.toInt();
            } else if (v.isName() && code >= 0 && code < 256) {
                m_names[static_cast<std::size_t>(code++)] = v.bytes;
                m_hasEncoding = true;
            }
        }
    }
    if (!m_face && m_kind != Kind::Type3)
        loadSystemFont(baseFont, file.get(descriptor, "Flags").toInt());
}

void Font::loadComposite(const File &file, const Object &dict) {
    m_kind = Kind::Type0;
    const Object encoding = file.get(dict, "Encoding");
    // Only the identity CMaps are predefined here; others are treated as two-byte identities.
    if (encoding.isStream())
        m_encodingCMap.parse(file.streamData(encoding));
    if (m_encodingCMap.isEmpty())
        m_encodingCMap.setIdentity(true);
    const Object descendants = file.get(dict, "DescendantFonts");
    const Object cidFont = file.resolve(descendants.at(0));
    if (!cidFont.isDict())
        return;
    const Object descriptor = file.get(cidFont, "FontDescriptor");
    loadDescriptor(file, descriptor);
    m_defaultWidth = file.get(cidFont, "DW").isNumber() ? file.get(cidFont, "DW").number() / 1000.0 : 1.0;
    const Object w = file.get(cidFont, "W");
    const Array &items = w.items();
    for (std::size_t i = 0; i + 1 < items.size();) {
        const Object first = file.resolve(items[i]);
        const Object second = file.resolve(items[i + 1]);
        if (second.isArray()) {
            auto cid = static_cast<quint32>(std::max(0, first.toInt()));
            for (const Object &v : second.items()) {
                if (m_widths.size() > 200000)
                    break;
                m_widths[cid++] = file.resolve(v).number() / 1000.0;
            }
            i += 2;
        } else if (i + 2 < items.size()) {
            const int lo = first.toInt();
            const int hi = second.toInt();
            const double width = file.resolve(items[i + 2]).number() / 1000.0;
            for (int cid = std::max(0, lo); cid <= hi && cid - lo < 65536; ++cid)
                m_widths[static_cast<quint32>(cid)] = width;
            i += 3;
        } else {
            break;
        }
    }
    const Object cidToGid = file.get(cidFont, "CIDToGIDMap");
    if (cidToGid.isStream()) {
        const QByteArray map = file.streamData(cidToGid);
        m_identityCidToGid = false;
        m_cidToGid.resize(static_cast<std::size_t>(map.size() / 2));
        for (std::size_t i = 0; i < m_cidToGid.size(); ++i)
            m_cidToGid[i] =
                static_cast<quint16>((static_cast<unsigned char>(map.at(2 * static_cast<qsizetype>(i))) << 8) |
                                     static_cast<unsigned char>(map.at(2 * static_cast<qsizetype>(i) + 1)));
    }
    if (!m_face)
        loadSystemFont(file.get(dict, "BaseFont").bytes, file.get(descriptor, "Flags").toInt());
}

void Font::decode(const QByteArray &text, std::vector<quint32> *codes, std::vector<int> *bytes) const {
    codes->clear();
    bytes->clear();
    const auto *u = reinterpret_cast<const unsigned char *>(text.constData());
    const qsizetype n = text.size();
    if (m_kind != Kind::Type0) {
        for (qsizetype i = 0; i < n; ++i) {
            codes->push_back(u[i]);
            bytes->push_back(1);
        }
        return;
    }
    qsizetype i = 0;
    while (i < n) {
        quint32 code = 0;
        const int length = m_encodingCMap.next(u + i, n - i, &code);
        codes->push_back(code);
        bytes->push_back(length);
        i += length;
    }
}

double Font::width(quint32 code) const {
    const quint32 key = m_kind == Kind::Type0 ? m_encodingCMap.cid(code) : code;
    const auto it = m_widths.find(key);
    if (it != m_widths.end())
        return it->second;
    if (m_kind == Kind::Type0)
        return m_defaultWidth;
    if (m_missingWidth > 0)
        return m_missingWidth;
    // No width in the file: ask the font program or the system font.
    auto *self = const_cast<Font *>(this);
#ifdef NT_HAVE_FREETYPE
    if (m_face) {
        std::lock_guard<std::mutex> lock(self->m_mutex);
        auto face = static_cast<FT_Face>(m_face);
        const FT_UInt gid = self->glyphIndex(code);
        if (gid && FT_Load_Glyph(face, gid, FT_LOAD_NO_SCALE | FT_LOAD_NO_HINTING) == 0 && face->units_per_EM)
            return static_cast<double>(face->glyph->metrics.horiAdvance) / face->units_per_EM;
        return 0.5;
    }
#endif
    if (!m_systemFamily.isEmpty()) {
        const QString text = unicode(code);
        if (!text.isEmpty()) {
            std::lock_guard<std::mutex> lock(self->m_mutex);
            if (!self->m_systemEngine) {
                QFont f(QString::fromLatin1(m_systemFamily));
                f.setPixelSize(1000);
                f.setBold(m_systemBold);
                f.setItalic(m_systemItalic);
                self->m_systemEngine = QFontEngine::create(f);
            }
            if (self->m_systemEngine) {
                QPainterPath scratch;
                const int advance =
                    self->m_systemEngine->addOutline(static_cast<char32_t>(text.at(0).unicode()), 0, 0, &scratch);
                if (advance > 0)
                    return advance / 64.0 / 1000.0;
            }
        }
    }
    return 0.5;
}

QString Font::unicode(quint32 code) const {
    QString s = m_toUnicode.unicode(code);
    if (!s.isEmpty())
        return s;
    if (m_kind == Kind::Type0) {
        auto *self = const_cast<Font *>(this);
        std::lock_guard<std::mutex> lock(self->m_mutex);
        self->buildReverseCmap();
        const quint32 cid = m_encodingCMap.cid(code);
        quint32 gid = cid;
        if (!m_identityCidToGid)
            gid = cid < m_cidToGid.size() ? m_cidToGid[cid] : 0;
        const auto it = m_gidToUnicode.find(gid);
        if (it != m_gidToUnicode.end()) {
            const char32_t u = it->second;
            return QString::fromUcs4(&u, 1);
        }
        return QString();
    }
    if (code < 256) {
        const QByteArray &name = m_names[code];
        char32_t u = unicodeOfGlyphName(name);
#ifdef NT_HAVE_FREETYPE
        if (!u && m_face && name.isEmpty()) {
            // The font's own encoding: ask the program for the glyph name.
            auto *self = const_cast<Font *>(this);
            std::lock_guard<std::mutex> lock(self->m_mutex);
            auto face = static_cast<FT_Face>(m_face);
            const FT_UInt gid = self->glyphIndex(code);
            char buffer[64];
            if (gid && FT_HAS_GLYPH_NAMES(face) && FT_Get_Glyph_Name(face, gid, buffer, sizeof buffer) == 0)
                u = unicodeOfGlyphName(QByteArray(buffer));
            if (!u) {
                self->buildReverseCmap();
                const auto it = m_gidToUnicode.find(gid);
                if (it != m_gidToUnicode.end())
                    u = it->second;
            }
        }
#endif
        // A name that says nothing ("a104", "g37", "summationdisplay") or none: the code itself, as ASCII.
        if (!u && code >= 0x20 && code < 0x7f && (!m_symbolic || !name.isEmpty()))
            u = code;
        if (u)
            return QString::fromUcs4(&u, 1);
    }
    return QString();
}

void Font::buildReverseCmap() {
    if (m_reverseBuilt)
        return;
    m_reverseBuilt = true;
#ifdef NT_HAVE_FREETYPE
    if (!m_face)
        return;
    auto face = static_cast<FT_Face>(m_face);
    FT_CharMap saved = face->charmap;
    if (selectEncoding(face, FT_ENCODING_UNICODE)) {
        FT_UInt gid = 0;
        FT_ULong c = FT_Get_First_Char(face, &gid);
        int guard = 0;
        while (gid != 0 && ++guard < 200000) {
            m_gidToUnicode.emplace(gid, static_cast<char32_t>(c));
            c = FT_Get_Next_Char(face, c, &gid);
        }
    }
    if (saved)
        FT_Set_Charmap(face, saved);
#endif
}

quint32 Font::glyphIndex(quint32 code) {
#ifdef NT_HAVE_FREETYPE
    auto face = static_cast<FT_Face>(m_face);
    if (!face)
        return 0;
    if (m_kind == Kind::Type0) {
        const quint32 cid = m_encodingCMap.cid(code);
        if (!m_identityCidToGid)
            return cid < m_cidToGid.size() ? m_cidToGid[cid] : 0;
        // A CID-keyed CFF font takes CIDs as glyph indices in FreeType; anything else maps CIDs to glyphs directly.
        return cid;
    }
    if (code >= 256)
        return 0;
    const QByteArray &name = m_names[code];
    if (m_trueTypeProgram) {
        // TrueType: through a Unicode (3,1) or Mac Roman (1,0) table, or the symbol table (3,0).
        if (!m_symbolic && !name.isEmpty()) {
            if (FT_HAS_GLYPH_NAMES(face)) {
                const FT_UInt g = FT_Get_Name_Index(face, name.constData());
                if (g)
                    return g;
            }
            const char32_t u = unicodeOfGlyphName(name);
            if (u && selectCharmap(face, 3, 1)) {
                const FT_UInt g = FT_Get_Char_Index(face, u);
                if (g)
                    return g;
            }
        }
        if (selectCharmap(face, 3, 0)) {
            for (quint32 offset : {0u, 0xf000u, 0xf100u, 0xf200u}) {
                const FT_UInt g = FT_Get_Char_Index(face, code + offset);
                if (g)
                    return g;
            }
        }
        if (selectCharmap(face, 1, 0)) {
            const FT_UInt g = FT_Get_Char_Index(face, code);
            if (g)
                return g;
        }
        if (selectCharmap(face, 3, 1)) {
            const FT_UInt g = FT_Get_Char_Index(face, code);
            if (g)
                return g;
        }
        return face->num_charmaps == 0 ? code : 0;
    }
    // Type 1 and CFF: by glyph name, or else through the font's own encoding.
    if (!name.isEmpty()) {
        const FT_UInt g = FT_Get_Name_Index(face, name.constData());
        if (g)
            return g;
    }
    if (selectEncoding(face, FT_ENCODING_ADOBE_CUSTOM) || selectEncoding(face, FT_ENCODING_ADOBE_STANDARD) ||
        selectEncoding(face, FT_ENCODING_ADOBE_EXPERT)) {
        const FT_UInt g = FT_Get_Char_Index(face, code);
        if (g)
            return g;
    }
    if (!name.isEmpty()) {
        const char32_t u = unicodeOfGlyphName(name);
        if (u && selectEncoding(face, FT_ENCODING_UNICODE)) {
            const FT_UInt g = FT_Get_Char_Index(face, u);
            if (g)
                return g;
        }
    }
    if (m_cff && !(face->face_flags & FT_FACE_FLAG_CID_KEYED))
        return 0;
    return 0;
#else
    Q_UNUSED(code);
    return 0;
#endif
}

std::shared_ptr<const Path> Font::outline(quint32 code) {
    std::lock_guard<std::mutex> lock(m_mutex);
    const auto cached = m_outlines.find(code);
    if (cached != m_outlines.end())
        return cached->second;
    std::shared_ptr<Path> path;
#ifdef NT_HAVE_FREETYPE
    if (m_face) {
        auto face = static_cast<FT_Face>(m_face);
        const FT_UInt gid = glyphIndex(code);
        if ((gid || m_kind == Kind::Type0) &&
            FT_Load_Glyph(face, gid, FT_LOAD_NO_SCALE | FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP) == 0 &&
            face->glyph->format == FT_GLYPH_FORMAT_OUTLINE) {
            path = std::make_shared<Path>();
            OutlineSink sink{path.get(), 1.0 / (face->units_per_EM ? face->units_per_EM : 1000)};
            FT_Outline_Funcs funcs;
            std::memset(&funcs, 0, sizeof funcs);
            funcs.move_to = moveTo;
            funcs.line_to = lineTo;
            funcs.conic_to = conicTo;
            funcs.cubic_to = cubicTo;
            FT_Outline_Decompose(&face->glyph->outline, &funcs, &sink);
            if (sink.open)
                path->close();
        }
    }
#endif
    if (!m_face && !m_systemFamily.isEmpty()) {
        const QString text = unicode(code);
        if (!text.isEmpty()) {
            if (!m_systemEngine) {
                QFont f(QString::fromLatin1(m_systemFamily));
                f.setPixelSize(1000);
                f.setBold(m_systemBold);
                f.setItalic(m_systemItalic);
                if (m_systemFixed)
                    f.setStyleHint(QFont::Monospace);
                m_systemEngine = QFontEngine::create(f);
            }
            if (m_systemEngine) {
                QPainterPath qpath;
                m_systemEngine->addOutline(static_cast<char32_t>(text.at(0).unicode()), 0, 0, &qpath);
                path = std::make_shared<Path>();
                // From pixels at 1000 pixels per em, y down, to text space, y up.
                const auto pt = [](const QPainterPath::Element &e) { return Pt{e.x / 1000.0, -e.y / 1000.0}; };
                bool open = false;
                for (int i = 0; i < qpath.elementCount(); ++i) {
                    const QPainterPath::Element e = qpath.elementAt(i);
                    if (e.isMoveTo()) {
                        if (open)
                            path->close();
                        path->moveTo(pt(e));
                        open = true;
                    } else if (e.isLineTo()) {
                        path->lineTo(pt(e));
                    } else if (e.isCurveTo() && i + 2 < qpath.elementCount()) {
                        path->cubicTo(pt(e), pt(qpath.elementAt(i + 1)), pt(qpath.elementAt(i + 2)));
                        i += 2;
                    }
                }
                if (open)
                    path->close();
            }
        }
    }
    m_outlines[code] = path;
    return path;
}

Object Font::charProc(quint32 code) const {
    if (code >= 256 || !m_file)
        return Object();
    const QByteArray &name = m_names[code];
    if (name.isEmpty())
        return Object();
    return m_file->get(m_charProcs, name.constData());
}

} // namespace QtPdfPrivate
