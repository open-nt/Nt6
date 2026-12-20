// MIT License - see LICENSE
//
// X11 pixmaps (XPM 3): C source with an array of strings holding the size, the color table and the pixels.
#include "qimagecodecs_p.h"

#include <cstring>
#include <unordered_map>
#include <vector>

namespace NtImageCodecs {

namespace {

bool isSpace(uchar c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f'; }

uchar toLower(uchar c) { return (c >= 'A' && c <= 'Z') ? static_cast<uchar>(c - 'A' + 'a') : c; }

// A string literal of the file, without its quotes; escapes are left as they are.
struct Text {
    const uchar *data = nullptr;
    std::size_t size = 0;
};

// Reads the string literals of the file one by one, skipping comments and the C around them.
struct StringReader {
    const uchar *data;
    std::size_t size;
    std::size_t pos;

    // Reads the next string into \a text; false at the end of the data or on an unterminated string or comment.
    bool next(Text *text) {
        while (pos < size) {
            const uchar c = data[pos];
            if (c == '/' && pos + 1 < size && data[pos + 1] == '*') {
                pos += 2;
                while (pos + 1 < size && !(data[pos] == '*' && data[pos + 1] == '/'))
                    ++pos;
                if (pos + 1 >= size)
                    return false;
                pos += 2;
            } else if (c == '/' && pos + 1 < size && data[pos + 1] == '/') {
                while (pos < size && data[pos] != '\n')
                    ++pos;
            } else if (c == '"') {
                const std::size_t start = ++pos;
                while (pos < size && data[pos] != '"') {
                    if (data[pos] == '\\')
                        ++pos;
                    ++pos;
                }
                if (pos >= size)
                    return false;
                text->data = data + start;
                text->size = pos - start;
                ++pos;
                return true;
            } else {
                ++pos;
            }
        }
        return false;
    }
};

// Reads the next white space separated word of \a text from \a pos into \a word; false if there is none.
bool nextWord(const Text &text, std::size_t *pos, Text *word) {
    std::size_t p = *pos;
    while (p < text.size && isSpace(text.data[p]))
        ++p;
    if (p >= text.size)
        return false;
    const std::size_t start = p;
    while (p < text.size && !isSpace(text.data[p]))
        ++p;
    word->data = text.data + start;
    word->size = p - start;
    *pos = p;
    return true;
}

// Reads a decimal number from the words of \a text; false if the next word is not one or exceeds \a max.
bool nextNumber(const Text &text, std::size_t *pos, quint32 max, quint32 *value) {
    Text word;
    if (!nextWord(text, pos, &word))
        return false;
    quint64 v = 0;
    for (std::size_t i = 0; i < word.size; ++i) {
        if (word.data[i] < '0' || word.data[i] > '9')
            return false;
        v = v * 10 + static_cast<quint64>(word.data[i] - '0');
        if (v > max)
            return false;
    }
    *value = static_cast<quint32>(v);
    return true;
}

int hexDigit(uchar c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    c = toLower(c);
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return -1;
}

struct NamedColor {
    const char *name;
    QRgb rgb;
};

// The common X11 color names, lower case and without spaces, with their X11 values.
const NamedColor kNamedColors[] = {
    {"black", 0xff000000},       {"white", 0xffffffff},     {"red", 0xffff0000},       {"green", 0xff00ff00},
    {"blue", 0xff0000ff},        {"yellow", 0xffffff00},    {"cyan", 0xff00ffff},      {"magenta", 0xffff00ff},
    {"gray", 0xffbebebe},        {"grey", 0xffbebebe},      {"darkgray", 0xffa9a9a9},  {"darkgrey", 0xffa9a9a9},
    {"lightgray", 0xffd3d3d3},   {"lightgrey", 0xffd3d3d3}, {"dimgray", 0xff696969},   {"dimgrey", 0xff696969},
    {"orange", 0xffffa500},      {"purple", 0xffa020f0},    {"brown", 0xffa52a2a},     {"pink", 0xffffc0cb},
    {"navy", 0xff000080},        {"navyblue", 0xff000080},  {"maroon", 0xffb03060},    {"gold", 0xffffd700},
    {"darkred", 0xff8b0000},     {"darkgreen", 0xff006400}, {"darkblue", 0xff00008b},  {"darkcyan", 0xff008b8b},
    {"darkmagenta", 0xff8b008b}, {"violet", 0xffee82ee},    {"orchid", 0xffda70d6},    {"salmon", 0xfffa8072},
    {"khaki", 0xfff0e68c},       {"beige", 0xfff5f5dc},     {"wheat", 0xfff5deb3},     {"tan", 0xffd2b48c},
    {"turquoise", 0xff40e0d0},   {"skyblue", 0xff87ceeb},   {"steelblue", 0xff4682b4}, {"gainsboro", 0xffdcdcdc},
};

// Parses the color \a value: "#RGB" with 1 to 4 hex digits a component, "None" (transparent), an X11 name or
// "grayNN" (NN percent). False if it is none of these.
bool parseColor(const QByteArray &value, QRgb *rgb) {
    if (value.isEmpty())
        return false;
    if (value[0] == '#') {
        const qsizetype digits = value.size() - 1;
        if (digits % 3 != 0 || digits < 3 || digits > 12)
            return false;
        const qsizetype n = digits / 3;
        const quint32 max = (1u << (4 * n)) - 1;
        int c[3] = {0, 0, 0};
        for (int i = 0; i < 3; ++i) {
            quint32 v = 0;
            for (qsizetype j = 0; j < n; ++j) {
                const int d = hexDigit(static_cast<uchar>(value[1 + i * n + j]));
                if (d < 0)
                    return false;
                v = (v << 4) | static_cast<quint32>(d);
            }
            c[i] = static_cast<int>((v * 255u + max / 2) / max);
        }
        *rgb = qRgb(c[0], c[1], c[2]);
        return true;
    }
    QByteArray name;
    for (const char ch : value) {
        if (!isSpace(static_cast<uchar>(ch)))
            name.append(static_cast<char>(toLower(static_cast<uchar>(ch))));
    }
    if (name == "none") {
        *rgb = 0;
        return true;
    }
    for (const NamedColor &named : kNamedColors) {
        if (name == named.name) {
            *rgb = named.rgb;
            return true;
        }
    }
    // gray0 ... gray100 and grey0 ... grey100.
    if (name.size() > 4 && name.size() <= 7 && (name.startsWith("gray") || name.startsWith("grey"))) {
        int percent = 0;
        for (qsizetype i = 4; i < name.size(); ++i) {
            if (name[i] < '0' || name[i] > '9')
                return false;
            percent = percent * 10 + (name[i] - '0');
        }
        if (percent > 100)
            return false;
        const int v = (percent * 255 + 50) / 100;
        *rgb = qRgb(v, v, v);
        return true;
    }
    return false;
}

// The key of the \a cpp characters at \a p, packed into a number.
quint32 packKey(const uchar *p, std::size_t cpp) {
    quint32 key = 0;
    for (std::size_t i = 0; i < cpp; ++i)
        key = (key << 8) | p[i];
    return key;
}

// Parses the color table entry \a text after its key into \a rgb: the color of the "c" key, or else of "g", "g4",
// "m" or "s", in that order. False if no key gives a color.
bool parseEntry(const Text &text, std::size_t pos, QRgb *rgb) {
    // The keys, best first; a value runs until the next key, so names may hold spaces.
    static const char *const keys[] = {"c", "g", "g4", "m", "s"};
    QByteArray values[5];
    int current = -1;
    Text word;
    while (nextWord(text, &pos, &word)) {
        int key = -1;
        for (int k = 0; k < 5; ++k) {
            if (word.size == std::strlen(keys[k]) && std::memcmp(word.data, keys[k], word.size) == 0)
                key = k;
        }
        if (key >= 0) {
            current = key;
            values[key].clear();
            continue;
        }
        if (current < 0)
            return false;
        if (!values[current].isEmpty())
            values[current].append(' ');
        values[current].append(reinterpret_cast<const char *>(word.data), static_cast<qsizetype>(word.size));
    }
    for (const QByteArray &value : values) {
        if (parseColor(value, rgb))
            return true;
    }
    return false;
}

// The characters of the keys the writer uses: printable ASCII but space, '"' and '\\'.
const char kKeyChars[] = "!#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[]^_`abcdefghijklmnopqrstuvwxyz{|}~";
constexpr std::size_t kKeyCharCount = sizeof(kKeyChars) - 1;

} // namespace

bool probeXpm(const uchar *data, std::size_t size) {
    static const char magic[] = "/* XPM */";
    std::size_t p = 0;
    while (p < size && p < 64 && isSpace(data[p]))
        ++p;
    return size - p >= sizeof(magic) - 1 && std::memcmp(data + p, magic, sizeof(magic) - 1) == 0;
}

QImage readXpm(const uchar *data, std::size_t size) {
    if (!probeXpm(data, size))
        return QImage();
    // The strings start after the array's opening brace.
    std::size_t start = 9;
    while (start < size && data[start] != '{')
        ++start;
    StringReader reader{data, size, start};
    Text text;
    if (!reader.next(&text))
        return QImage();
    std::size_t pos = 0;
    quint32 width = 0;
    quint32 height = 0;
    quint32 ncolors = 0;
    quint32 cpp = 0;
    if (!nextNumber(text, &pos, 0x7fffffff, &width) || !nextNumber(text, &pos, 0x7fffffff, &height) ||
        !nextNumber(text, &pos, 0x7fffffff, &ncolors) || !nextNumber(text, &pos, 4, &cpp))
        return QImage();
    if (!sizeAllowed(width, height) || ncolors == 0 || cpp == 0)
        return QImage();
    // Each color and each row needs a string of at least three characters, with its quotes.
    if ((size - reader.pos) / 3 < ncolors || (size - reader.pos) / 3 - ncolors < height)
        return QImage();

    std::unordered_map<quint32, QRgb> colors;
    colors.reserve(ncolors);
    bool transparent = false;
    for (quint32 i = 0; i < ncolors; ++i) {
        if (!reader.next(&text) || text.size < cpp)
            return QImage();
        QRgb rgb = 0;
        if (!parseEntry(text, cpp, &rgb))
            return QImage();
        if (qAlpha(rgb) == 0)
            transparent = true;
        colors[packKey(text.data, cpp)] = rgb;
    }

    const std::size_t w = width;
    // The rows need w * cpp characters each.
    if ((size - reader.pos) / cpp / w < height)
        return QImage();
    QImage image(static_cast<int>(width), static_cast<int>(height),
                 transparent ? QImage::Format_ARGB32 : QImage::Format_RGB32);
    if (image.isNull())
        return QImage();
    for (quint32 y = 0; y < height; ++y) {
        if (!reader.next(&text) || text.size / cpp < w)
            return QImage();
        QRgb *dst = reinterpret_cast<QRgb *>(image.scanLine(static_cast<int>(y)));
        for (std::size_t x = 0; x < w; ++x) {
            const auto it = colors.find(packKey(text.data + x * cpp, cpp));
            if (it == colors.end())
                return QImage();
            dst[x] = it->second;
        }
    }
    return image;
}

bool writeXpm(const QImage &image, QByteArray *out, int /*quality*/) {
    if (image.isNull())
        return false;
    // Collect the colors; every transparent pixel is "None", stored as 0.
    const std::size_t w = static_cast<std::size_t>(image.width());
    const std::size_t h = static_cast<std::size_t>(image.height());
    std::vector<QRgb> pixels(w * h);
    std::unordered_map<QRgb, std::size_t> index;
    std::vector<QRgb> palette;
    for (std::size_t y = 0; y < h; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(static_cast<int>(y)));
        for (std::size_t x = 0; x < w; ++x) {
            QRgb px = line[x];
            if (image.format() == QImage::Format_ARGB32_Premultiplied)
                px = qUnpremultiply(px);
            px = qAlpha(px) < 128 ? 0 : (px | 0xff000000);
            pixels[y * w + x] = px;
            if (index.emplace(px, palette.size()).second)
                palette.push_back(px);
        }
    }
    std::size_t cpp = 1;
    for (std::size_t capacity = kKeyCharCount; capacity < palette.size(); capacity *= kKeyCharCount)
        ++cpp;

    // Appends the key of color i to line.
    const auto putKey = [cpp](std::size_t i, QByteArray *line) {
        char key[4];
        for (std::size_t k = cpp; k-- > 0; i /= kKeyCharCount)
            key[k] = kKeyChars[i % kKeyCharCount];
        line->append(key, static_cast<qsizetype>(cpp));
    };

    static const char hex[] = "0123456789ABCDEF";
    out->clear();
    out->append("/* XPM */\nstatic const char *const image[] = {\n/* width height ncolors chars_per_pixel */\n\"");
    out->append(QByteArray::number(image.width()));
    out->append(' ');
    out->append(QByteArray::number(image.height()));
    out->append(' ');
    out->append(QByteArray::number(static_cast<qulonglong>(palette.size())));
    out->append(' ');
    out->append(QByteArray::number(static_cast<qulonglong>(cpp)));
    out->append("\",\n/* colors */\n");
    for (std::size_t i = 0; i < palette.size(); ++i) {
        out->append('"');
        putKey(i, out);
        if (palette[i] == 0) {
            out->append(" c None\",\n");
            continue;
        }
        out->append(" c #");
        const int components[3] = {qRed(palette[i]), qGreen(palette[i]), qBlue(palette[i])};
        for (const int c : components) {
            out->append(hex[c >> 4]);
            out->append(hex[c & 15]);
        }
        out->append("\",\n");
    }
    out->append("/* pixels */\n");
    for (std::size_t y = 0; y < h; ++y) {
        out->append('"');
        for (std::size_t x = 0; x < w; ++x)
            putKey(index[pixels[y * w + x]], out);
        out->append(y + 1 < h ? "\",\n" : "\"\n");
    }
    out->append("};\n");
    return true;
}

} // namespace NtImageCodecs
