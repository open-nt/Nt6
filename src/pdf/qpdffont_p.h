// MIT License - see LICENSE
//
// Fonts of Nt PDF: the simple fonts (Type 1, TrueType, Type 3), composite fonts (Type 0 with CID fonts), their
// encodings and CMaps, the Unicode text of their codes, and glyph outlines, read with FreeType from the font
// programs that the file embeds or taken from a system font.
#pragma once

#include "qpdfobject_p.h"
#include "qrasterizer_p.h"

#include <QtCore/qstring.h>

#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

class QFontEngine;

namespace QtPdfPrivate {

// The names of the 256 codes of an encoding (nullptr where a code has none).
const char *const *standardEncoding();
const char *const *winAnsiEncoding();
const char *const *macRomanEncoding();
// The Unicode text of a glyph name: the names of the Latin encodings, "uniXXXX" and "uXXXX[XX]"; 0 if unknown.
char32_t unicodeOfGlyphName(const QByteArray &name);

// A CMap: how the bytes of a string split into codes, and what each code maps to (CIDs or Unicode).
class CMap {
public:
    // Parses an embedded CMap or ToUnicode stream.
    void parse(const QByteArray &data);
    void setIdentity(bool twoBytes);
    bool isEmpty() const { return m_codespace.empty() && m_cidRanges.empty() && m_unicode.empty() && !m_identity; }
    bool isVertical() const { return m_vertical; }
    // Reads the next code at `p`; returns the number of bytes it takes (at least 1).
    int next(const unsigned char *p, qsizetype n, quint32 *code) const;
    // The CID of `code`.
    quint32 cid(quint32 code) const;
    // The Unicode text of `code`, or an empty string.
    QString unicode(quint32 code) const;

private:
    struct Codespace {
        int bytes = 1;
        quint32 low = 0;
        quint32 high = 0;
    };
    struct Range {
        quint32 low = 0;
        quint32 high = 0;
        quint32 value = 0; // the first CID
    };
    struct UnicodeRange {
        quint32 low = 0;
        quint32 high = 0;
        QString first; // incremented in its last UTF-16 unit along the range
    };
    std::vector<Codespace> m_codespace;
    std::vector<Range> m_cidRanges;
    std::unordered_map<quint32, QString> m_unicode;
    std::vector<UnicodeRange> m_unicodeRanges;
    bool m_identity = false;
    bool m_vertical = false;
};

class Font {
public:
    enum class Kind { Type1, TrueType, Type3, Type0 };

    // Reads the font dictionary `dict`. Never fails: an unknown font draws nothing.
    static std::shared_ptr<Font> load(const File &file, const Object &dict);
    ~Font();
    Font(const Font &) = delete;
    Font &operator=(const Font &) = delete;

    Kind kind() const { return m_kind; }
    // Splits `text` into codes; `bytes` receives the length of each.
    void decode(const QByteArray &text, std::vector<quint32> *codes, std::vector<int> *bytes) const;
    // The horizontal advance of `code` in text space (thousandths of the font size for most fonts).
    double width(quint32 code) const;
    // The Unicode text of `code`, for text extraction; empty if it is not known.
    QString unicode(quint32 code) const;
    // The outline of `code` in text space units (1.0 is the font size), y up. Null if it has none.
    std::shared_ptr<const QtRasterPrivate::Path> outline(quint32 code);
    // The height above and below the baseline of the glyphs, in text space units, for selections.
    double ascent() const { return m_ascent; }
    double descent() const { return m_descent; }

    // Type 3 fonts: the glyph procedure of a code, the font matrix, and the resources of the procedures.
    Object charProc(quint32 code) const;
    const double *fontMatrix() const { return m_fontMatrix; }
    const Object &resources() const { return m_resources; }

private:
    Font() = default;
    void loadSimple(const File &file, const Object &dict);
    void loadComposite(const File &file, const Object &dict);
    void loadDescriptor(const File &file, const Object &descriptor);
    void loadProgram(const QByteArray &program);
    void loadSystemFont(const QByteArray &baseFont, int flags);
    quint32 glyphIndex(quint32 code);
    void buildReverseCmap();

    Kind m_kind = Kind::Type1;
    const File *m_file = nullptr;
    bool m_symbolic = false;
    bool m_embedded = false;
    bool m_cff = false;
    bool m_trueTypeProgram = false;
    double m_ascent = 0.75;
    double m_descent = -0.25;
    double m_defaultWidth = 0.0;
    double m_missingWidth = 0.0;
    std::unordered_map<quint32, double> m_widths;
    // Simple fonts: the glyph name of each code, from the encoding and its differences.
    std::vector<QByteArray> m_names = std::vector<QByteArray>(256);
    bool m_hasEncoding = false;
    CMap m_encodingCMap;
    CMap m_toUnicode;
    std::vector<quint16> m_cidToGid;
    bool m_identityCidToGid = true;
    double m_fontMatrix[6] = {0.001, 0, 0, 0.001, 0, 0};
    Object m_charProcs;
    Object m_resources;

    // The font program and its FreeType face.
    QByteArray m_program;
    void *m_face = nullptr; // FT_Face
    // A system font that stands in for a font that is not embedded.
    QByteArray m_systemFamily;
    bool m_systemBold = false;
    bool m_systemItalic = false;
    bool m_systemFixed = false;
    std::shared_ptr<QFontEngine> m_systemEngine;
    std::unordered_map<quint32, char32_t> m_gidToUnicode;
    bool m_reverseBuilt = false;

    std::mutex m_mutex;
    std::unordered_map<quint32, std::shared_ptr<const QtRasterPrivate::Path>> m_outlines;
};

} // namespace QtPdfPrivate
