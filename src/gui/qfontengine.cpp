// MIT License - see LICENSE
#include "qfontengine_p.h"
#include "qopentypekerning_p.h"

#ifdef NT_HAVE_FREETYPE
#if !defined(__ANDROID__) && !defined(_WIN32) && !defined(__EMSCRIPTEN__) && !defined(__APPLE__) && !defined(__ZEPHYR__)
#define NT_HAVE_FONTCONFIG 1
#include <fontconfig/fontconfig.h>
#endif
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H
#include FT_TRUETYPE_TABLES_H
#include FT_TRUETYPE_TAGS_H
#ifdef NT_HAVE_HARFBUZZ
#include <hb-ft.h>
#include <hb.h>
#endif
#endif

#include <QtGui/qpainterpath.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <map>
#include <string>
#include <tuple>
#include <vector>
#ifndef NT_HAVE_FONTCONFIG
#include <dirent.h>
#endif
#if defined(__ZEPHYR__) && defined(NT_HAVE_FREETYPE)
#include "platforms/zephyr/qzephyrfonts_p.h"
#endif

namespace {

// Engines are never freed: they hold FreeType faces, and the cache outlives static destruction.
struct EngineCache {
    std::mutex mutex;
    std::map<std::string, std::shared_ptr<QFontEngine>> engines;
};

EngineCache &cache() {
    static EngineCache *instance = new EngineCache;
    return *instance;
}

// Fonts the application added from files or memory, looked up by family ahead of fontconfig.
struct AppFont {
    int id;
    QByteArray data; // the face reads it; kept for as long as the font is registered
    QStringList families;
    int weight;
    bool italic;
};

struct AppFonts {
    std::mutex mutex;
    std::vector<AppFont> fonts;
    int nextId = 0;
};

AppFonts &appFonts() {
    static AppFonts *instance = new AppFonts;
    return *instance;
}

// Changes whenever the application fonts change, so that engines made before are not reused for a family that now
// resolves to another face.
std::atomic<int> g_appFontGeneration{0};

#ifdef NT_HAVE_FREETYPE

// The generic fontconfig family a style hint stands for, or an empty string.
const char *genericFamily(QFont::StyleHint hint) {
    switch (hint) {
    case QFont::Times:
        return "serif";
    case QFont::Courier:
    case QFont::Monospace:
        return "monospace";
    case QFont::Helvetica:
    case QFont::System:
        return "sans-serif";
    case QFont::Cursive:
        return "cursive";
    case QFont::OldEnglish:
    case QFont::Fantasy:
        return "fantasy";
    case QFont::AnyStyle:
        break;
    }
    return "";
}

// FreeType and fontconfig are not thread-safe; one lock covers every call into them.
std::mutex &libraryMutex() {
    static std::mutex *m = new std::mutex;
    return *m;
}

FT_Library library() {
    static FT_Library lib = [] {
        FT_Library l = nullptr;
        if (FT_Init_FreeType(&l) != 0)
            return static_cast<FT_Library>(nullptr);
        return l;
    }();
    return lib;
}

// The application font for one of `families` that comes closest to the weight and slant of `font`, or null. The
// app-font mutex must be held.
const AppFont *findAppFont(const QStringList &families, const QFont &font) {
    for (const QString &family : families) {
        const QString wanted = family.toLower();
        const AppFont *best = nullptr;
        int bestScore = 0;
        for (const AppFont &f : appFonts().fonts) {
            bool match = false;
            for (const QString &name : f.families)
                match = match || name.toLower() == wanted;
            if (!match)
                continue;
            const int score =
                std::abs(f.weight - static_cast<int>(font.weight())) + (f.italic != font.italic() ? 1000 : 0);
            if (!best || score < bestScore) {
                best = &f;
                bestScore = score;
            }
        }
        if (best)
            return best;
    }
    return nullptr;
}

#ifdef __ZEPHYR__
// The fonts that the build embeds (CONFIG_NT_GUI_FONTS) have the paths ":embedded/<number>/<file name>", and are read
// from the program's memory.
constexpr char kEmbeddedPrefix[] = ":embedded/";
#endif

// FT_New_Face(), which also opens the fonts embedded on Zephyr.
FT_Error newFace(FT_Library lib, const std::string &path, FT_Long index, FT_Face *face) {
#ifdef __ZEPHYR__
    if (path.rfind(kEmbeddedPrefix, 0) == 0) {
        const int number = std::atoi(path.c_str() + sizeof(kEmbeddedPrefix) - 1);
        if (number < 0 || number >= QtZephyrPrivate::embeddedFontCount)
            return FT_Err_Cannot_Open_Resource;
        const QtZephyrPrivate::EmbeddedFont &font = QtZephyrPrivate::embeddedFonts[number];
        return FT_New_Memory_Face(lib, font.data, static_cast<FT_Long>(font.size), index, face);
    }
#endif
    return FT_New_Face(lib, path.c_str(), index, face);
}

#ifndef NT_HAVE_FONTCONFIG
// Without fontconfig (Android, macOS, Windows, Zephyr and the web), the fonts of the system are the files in its font
// directories. On the web these are the fonts that Nt GUI embeds into the program, at /fonts (see third_party/noto-sans);
// on Zephyr the fonts that the build embeds, and those in the fonts directory of the home path (CONFIG_NT_HOME_PATH).
struct SystemFont {
    QString family;
    std::string path;
    int index;
    int weight;
    bool italic;
};

// The weight that the name of a font file, or of a style, tells.
int weightFromFileName(const std::string &name) {
    static const struct {
        const char *token;
        int weight;
    } tokens[] = {{"Thin", 100},      {"ExtraLight", 200}, {"Semilight", 350}, {"SemiLight", 350},
                  {"Light", 300},     {"Medium", 500},     {"SemiBold", 600},  {"Semibold", 600},
                  {"ExtraBold", 800}, {"Bold", 700},       {"Black", 900}};
    for (const auto &t : tokens)
        if (name.find(t.token) != std::string::npos)
            return t.weight;
    return 400;
}

const std::vector<SystemFont> &systemFonts() {
    static const std::vector<SystemFont> fonts = [] {
        std::vector<SystemFont> list;
        FT_Library lib = nullptr;
        if (FT_Init_FreeType(&lib) != 0)
            return list;
#ifdef _WIN32
        // The fonts of the system, and those that the user installed for themselves.
        std::vector<std::string> dirs;
        const char *windows = std::getenv("WINDIR");
        dirs.push_back(std::string(windows && *windows ? windows : "C:/Windows") + "/Fonts");
        if (const char *local = std::getenv("LOCALAPPDATA"); local && *local)
            dirs.push_back(std::string(local) + "/Microsoft/Windows/Fonts");
#elif defined(__EMSCRIPTEN__)
        const std::vector<std::string> dirs = {"/fonts"};
#elif defined(__ZEPHYR__)
        std::vector<std::string> dirs = {std::string(CONFIG_NT_HOME_PATH) + "/fonts"};
        for (int n = 0; n < QtZephyrPrivate::embeddedFontCount; ++n)
            dirs.push_back(kEmbeddedPrefix + std::to_string(n));
#elif defined(__APPLE__)
        // The fonts of macOS, those installed for every user, and the user's own.
        std::vector<std::string> dirs = {"/System/Library/Fonts", "/System/Library/Fonts/Supplemental",
                                         "/Library/Fonts"};
        if (const char *home = std::getenv("HOME"); home && *home)
            dirs.push_back(std::string(home) + "/Library/Fonts");
#else
        const std::vector<std::string> dirs = {"/system/fonts", "/system/product/fonts", "/product/fonts",
                                               "/data/fonts/files"};
#endif
        // The faces of one font file, with the weight that its name, or that of a style, tells.
        const auto addFile = [&](const std::string &path, const std::string &file) {
            FT_Face face = nullptr;
            if (newFace(lib, path, 0, &face) != 0 || !face)
                return;
            const long faces = face->num_faces;
            for (long i = 0; i < faces; ++i) {
                FT_Face f = face;
                if (i > 0 && newFace(lib, path, i, &f) != 0)
                    continue;
#if defined(_WIN32) || defined(__APPLE__)
                // The files of Windows have short names ("segoeuib.ttf"), and those of macOS hold every weight of a
                // family ("HelveticaNeue.ttc"): the style inside says the weight.
                const std::string weightName = f->style_name ? f->style_name : "";
#else
                const std::string &weightName = file;
#endif
                if (f->family_name)
                    list.push_back({QString::fromUtf8(f->family_name), path, static_cast<int>(i),
                                    weightFromFileName(weightName), (f->style_flags & FT_STYLE_FLAG_ITALIC) != 0});
                if (f != face)
                    FT_Done_Face(f);
            }
            FT_Done_Face(face);
        };
        for (const std::string &dir : dirs) {
#ifdef __ZEPHYR__
            if (dir.rfind(kEmbeddedPrefix, 0) == 0) {
                const int number = std::atoi(dir.c_str() + sizeof(kEmbeddedPrefix) - 1);
                const char *name = QtZephyrPrivate::embeddedFonts[number].name;
                addFile(dir + "/" + name, name);
                continue;
            }
#endif
            DIR *d = ::opendir(dir.c_str());
            if (!d)
                continue;
            while (const dirent *entry = ::readdir(d)) {
                const std::string file = entry->d_name;
                const auto dot = file.rfind('.');
                if (dot == std::string::npos)
                    continue;
                std::string ext = file.substr(dot);
                for (char &c : ext)
                    c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
                if (ext != ".ttf" && ext != ".otf" && ext != ".ttc")
                    continue;
                addFile(dir + "/" + file, file);
            }
            ::closedir(d);
        }
        FT_Done_FreeType(lib);
        return list;
    }();
    return fonts;
}

// The families that stand for the generic ones, the first one installed winning.
#ifdef _WIN32
constexpr const char *kSansFamilies[] = {"segoe ui", "arial", "tahoma"};
constexpr const char *kSerifFamilies[] = {"times new roman", "cambria", "georgia"};
constexpr const char *kMonoFamilies[] = {"consolas", "cascadia mono", "courier new"};
#elif defined(__APPLE__)
constexpr const char *kSansFamilies[] = {"helvetica neue", "helvetica", "arial"};
constexpr const char *kSerifFamilies[] = {"times", "new york", "georgia"};
constexpr const char *kMonoFamilies[] = {"menlo", "monaco", "courier new"};
#elif defined(__ZEPHYR__)
constexpr const char *kSansFamilies[] = {"noto sans", "dejavu sans", "roboto", "liberation sans"};
constexpr const char *kSerifFamilies[] = {"noto serif", "dejavu serif", "liberation serif"};
constexpr const char *kMonoFamilies[] = {"noto sans mono", "dejavu sans mono", "liberation mono"};
#elif defined(__EMSCRIPTEN__)
constexpr const char *kSansFamilies[] = {"noto sans"};
constexpr const char *kSerifFamilies[] = {"noto serif", "noto sans"};
constexpr const char *kMonoFamilies[] = {"noto sans mono"};
#else
constexpr const char *kSansFamilies[] = {"roboto", "noto sans"};
constexpr const char *kSerifFamilies[] = {"noto serif"};
constexpr const char *kMonoFamilies[] = {"droid sans mono", "cutive mono"};
#endif

template <std::size_t N> void addFamilies(QStringList &list, const char *const (&names)[N]) {
    for (const char *name : names)
        list << QString::fromLatin1(name);
}

// The system font that comes closest to one of `families`, or to the generic family of the font's style hint.
FT_Face openSystemFace(FT_Library lib, const QStringList &families, const QFont &font) {
    QStringList wanted;
    for (const QString &f : families) {
        const QString lower = f.toLower();
        if (lower == QString::fromLatin1("sans serif") || lower == QString::fromLatin1("sans-serif"))
            addFamilies(wanted, kSansFamilies);
        else if (lower == QString::fromLatin1("serif"))
            addFamilies(wanted, kSerifFamilies);
        else if (lower == QString::fromLatin1("monospace"))
            addFamilies(wanted, kMonoFamilies);
        else
            wanted << lower;
    }
    const std::string generic = genericFamily(font.styleHint());
    if (generic == "serif")
        addFamilies(wanted, kSerifFamilies);
    else if (generic == "monospace")
        addFamilies(wanted, kMonoFamilies);
    addFamilies(wanted, kSansFamilies);
    for (const QString &name : wanted) {
        const SystemFont *best = nullptr;
        int bestScore = 0;
        for (const SystemFont &f : systemFonts()) {
            if (f.family.toLower() != name)
                continue;
            const int score =
                std::abs(f.weight - static_cast<int>(font.weight())) + (f.italic != font.italic() ? 1000 : 0);
            if (!best || score < bestScore) {
                best = &f;
                bestScore = score;
            }
        }
        FT_Face face = nullptr;
        if (best && newFace(lib, best->path, best->index, &face) == 0)
            return face;
    }
    // None of those is installed: any font, a plain sans serif one for preference, rather than text that does not
    // show.
    const SystemFont *best = nullptr;
    int bestScore = 0;
    for (const SystemFont &f : systemFonts()) {
        const QString family = f.family.toLower();
        const int kind = !family.contains(QString::fromLatin1("sans"))  ? 2
                         : family.contains(QString::fromLatin1("mono")) ? 1
                                                                        : 0;
        const int score = kind * 10000 + std::abs(f.weight - static_cast<int>(font.weight())) +
                          (f.italic != font.italic() ? 1000 : 0);
        if (!best || score < bestScore) {
            best = &f;
            bestScore = score;
        }
    }
    FT_Face face = nullptr;
    if (best && newFace(lib, best->path, best->index, &face) == 0)
        return face;
    return nullptr;
}
#endif

FT_Face openFace(const QFont &font, double pixelSize) {
    std::lock_guard<std::mutex> lock(libraryMutex());
    FT_Library lib = library();
    if (!lib)
        return nullptr;
    QStringList families = font.families();
    FT_Face face = nullptr;
    {
        std::lock_guard<std::mutex> appLock(appFonts().mutex);
        if (const AppFont *app = findAppFont(families, font)) {
            if (FT_New_Memory_Face(lib, reinterpret_cast<const FT_Byte *>(app->data.constData()),
                                   static_cast<FT_Long>(app->data.size()), 0, &face) != 0)
                face = nullptr;
        }
    }
#ifdef NT_HAVE_FONTCONFIG
    if (!face && FcInit()) {
        FcPattern *pattern = FcPatternCreate();
        bool any = false;
        for (const QString &family : families) {
            if (family.isEmpty())
                continue;
            const QString name =
                family.toLower() == QString::fromLatin1("sans serif") ? QString::fromLatin1("sans-serif") : family;
            const QByteArray utf8 = name.toUtf8();
            FcPatternAddString(pattern, FC_FAMILY, reinterpret_cast<const FcChar8 *>(utf8.constData()));
            any = true;
        }
        const char *generic = genericFamily(font.styleHint());
        if (*generic != '\0') {
            FcPatternAddString(pattern, FC_FAMILY, reinterpret_cast<const FcChar8 *>(generic));
            any = true;
        }
        if (!any)
            FcPatternAddString(pattern, FC_FAMILY, reinterpret_cast<const FcChar8 *>("sans-serif"));
        FcPatternAddInteger(pattern, FC_WEIGHT, FcWeightFromOpenType(static_cast<int>(font.weight())));
        FcPatternAddInteger(pattern, FC_SLANT, font.italic() ? FC_SLANT_ITALIC : FC_SLANT_ROMAN);
        if (font.stretch() > 0)
            FcPatternAddInteger(pattern, FC_WIDTH, font.stretch());
        FcPatternAddDouble(pattern, FC_PIXEL_SIZE, pixelSize);
        FcConfigSubstitute(nullptr, pattern, FcMatchPattern);
        FcDefaultSubstitute(pattern);
        FcResult result;
        FcPattern *match = FcFontMatch(nullptr, pattern, &result);
        if (match) {
            FcChar8 *file = nullptr;
            int index = 0;
            if (FcPatternGetString(match, FC_FILE, 0, &file) == FcResultMatch) {
                FcPatternGetInteger(match, FC_INDEX, 0, &index);
                if (FT_New_Face(lib, reinterpret_cast<const char *>(file), index, &face) != 0)
                    face = nullptr;
            }
            FcPatternDestroy(match);
        }
        FcPatternDestroy(pattern);
    }
#else
    if (!face)
        face = openSystemFace(lib, families, font);
#endif
    if (face && FT_Set_Char_Size(face, 0, static_cast<FT_F26Dot6>(std::lround(pixelSize * 64.0)), 72, 72) != 0) {
        FT_Done_Face(face);
        face = nullptr;
    }
    return face;
}

// Where a fallback font is: a file and the number of the face in it. An empty path: there is none.
struct FaceFile {
    std::string path;
    int index = 0;
};

#ifdef NT_HAVE_FONTCONFIG
// The best scalable font of the system that has `codePoint`. The library mutex must be held.
FaceFile searchFallback(char32_t codePoint, int weight, bool italic, QFont::StyleHint hint) {
    FaceFile found;
    if (!FcInit())
        return found;
    FcPattern *pattern = FcPatternCreate();
    const char *generic = genericFamily(hint);
    FcPatternAddString(pattern, FC_FAMILY,
                       reinterpret_cast<const FcChar8 *>(*generic != '\0' ? generic : "sans-serif"));
    FcPatternAddInteger(pattern, FC_WEIGHT, FcWeightFromOpenType(weight));
    FcPatternAddInteger(pattern, FC_SLANT, italic ? FC_SLANT_ITALIC : FC_SLANT_ROMAN);
    FcPatternAddBool(pattern, FC_SCALABLE, FcTrue);
    FcCharSet *wanted = FcCharSetCreate();
    FcCharSetAddChar(wanted, codePoint);
    FcPatternAddCharSet(pattern, FC_CHARSET, wanted);
    FcConfigSubstitute(nullptr, pattern, FcMatchPattern);
    FcDefaultSubstitute(pattern);
    FcResult result;
    if (FcFontSet *fonts = FcFontSort(nullptr, pattern, FcFalse, nullptr, &result)) {
        for (int i = 0; i < fonts->nfont && found.path.empty(); ++i) {
            FcCharSet *has = nullptr;
            FcBool scalable = FcFalse;
            FcChar8 *file = nullptr;
            // A font of bitmaps, as color emoji fonts are, cannot be drawn.
            if (FcPatternGetCharSet(fonts->fonts[i], FC_CHARSET, 0, &has) != FcResultMatch ||
                !FcCharSetHasChar(has, codePoint) ||
                FcPatternGetBool(fonts->fonts[i], FC_SCALABLE, 0, &scalable) != FcResultMatch || !scalable ||
                FcPatternGetString(fonts->fonts[i], FC_FILE, 0, &file) != FcResultMatch)
                continue;
            found.path = reinterpret_cast<const char *>(file);
            FcPatternGetInteger(fonts->fonts[i], FC_INDEX, 0, &found.index);
        }
        FcFontSetDestroy(fonts);
    }
    FcCharSetDestroy(wanted);
    FcPatternDestroy(pattern);
    return found;
}
#else
// The scalable system font that has `codePoint`: of the families that a reader expects first, then of any, and of those
// the one closest in weight and slant. The library mutex must be held.
FaceFile searchFallback(char32_t codePoint, int weight, bool italic, QFont::StyleHint) {
    const auto rank = [&](const SystemFont &f) {
        const QString family = f.family.toLower();
#ifdef _WIN32
        const int first = family == QString::fromLatin1("segoe ui")             ? 0
                          : family.startsWith(QString::fromLatin1("segoe ui"))  ? 1
                          : family.startsWith(QString::fromLatin1("microsoft")) ? 2
                                                                                : 3;
#elif defined(__APPLE__)
        const int first = family == QString::fromLatin1("helvetica neue")           ? 0
                          : family.startsWith(QString::fromLatin1("apple symbols")) ? 1
                          : family.startsWith(QString::fromLatin1("arial unicode")) ? 2
                                                                                    : 3;
#else
        const int first = family == QString::fromLatin1("roboto")                       ? 0
                          : family.startsWith(QString::fromLatin1("noto sans symbols")) ? 1
                          : family.startsWith(QString::fromLatin1("noto sans"))         ? 2
                                                                                        : 3;
#endif
        return first * 10000 + std::abs(f.weight - weight) + (f.italic != italic ? 1000 : 0);
    };
    std::vector<const SystemFont *> order;
    for (const SystemFont &f : systemFonts())
        order.push_back(&f);
    std::stable_sort(order.begin(), order.end(),
                     [&](const SystemFont *a, const SystemFont *b) { return rank(*a) < rank(*b); });
    for (const SystemFont *f : order) {
        FT_Face face = nullptr;
        if (newFace(library(), f->path, f->index, &face) != 0)
            continue;
        const bool has = FT_IS_SCALABLE(face) && FT_Get_Char_Index(face, codePoint) != 0;
        FT_Done_Face(face);
        if (has)
            return {f->path, f->index};
    }
    return {};
}
#endif

// searchFallback(), asked once for each character and kind of font. The library mutex must be held.
FaceFile fallbackFile(char32_t codePoint, int weight, bool italic, QFont::StyleHint hint) {
    static auto *known = new std::map<std::tuple<char32_t, int, bool, int>, FaceFile>;
    const auto key = std::make_tuple(codePoint, weight, italic, static_cast<int>(hint));
    const auto it = known->find(key);
    if (it != known->end())
        return it->second;
    return known->emplace(key, searchFallback(codePoint, weight, italic, hint)).first->second;
}

// Whether a character is worth looking for in other fonts: not a control or a mark that only steers how text is laid
// out, which has nothing to show.
bool showsSomething(char32_t c) {
    return c > 0x20 && !(c >= 0x7f && c <= 0xa0) && !(c >= 0x200b && c <= 0x200f) && !(c >= 0x2028 && c <= 0x202e) &&
           !(c >= 0x2060 && c <= 0x206f) && !(c >= 0xfe00 && c <= 0xfe0f) && c != 0xfeff &&
           !(c >= 0xd800 && c <= 0xdfff) && c < 0xe0000;
}

// Renders the glyph `index` of `face` into `g`, which keeps its advance when the glyph cannot be loaded.
void renderGlyph(FT_Face face, FT_UInt index, QGlyph &g) {
    if (FT_Load_Glyph(face, index, FT_LOAD_TARGET_LIGHT | FT_LOAD_NO_BITMAP) != 0 ||
        FT_Render_Glyph(face->glyph, FT_RENDER_MODE_NORMAL) != 0)
        return;
    FT_GlyphSlot slot = face->glyph;
    // The unhinted advance (16.16 pixels, here in 26.6), so that text is as wide at every size and scale as the
    // font's design says, rather than rounded to whole pixels by the hinter.
    g.advance64 = static_cast<int>(slot->linearHoriAdvance >> 10);
    g.left = slot->bitmap_left;
    g.top = slot->bitmap_top;
    g.width = static_cast<int>(slot->bitmap.width);
    g.height = static_cast<int>(slot->bitmap.rows);
    g.stride = g.width;
    if (slot->bitmap.pixel_mode == FT_PIXEL_MODE_GRAY && g.width > 0 && g.height > 0) {
        g.bitmap.resize(static_cast<std::size_t>(g.stride) * static_cast<std::size_t>(g.height));
        const int pitch = slot->bitmap.pitch;
        for (int row = 0; row < g.height; ++row)
            std::copy_n(slot->bitmap.buffer + static_cast<std::ptrdiff_t>(row) * pitch, g.width,
                        g.bitmap.begin() + static_cast<std::ptrdiff_t>(row) * g.stride);
    } else {
        g.width = g.height = 0;
    }
}

// Collects an outline from FreeType into a QPainterPath.
struct OutlineSink {
    QPainterPath *path;
    double x;
    double y;
    bool open = false;
    QPointF point(const FT_Vector *v) const {
        return QPointF(x + static_cast<double>(v->x) / 64.0, y - static_cast<double>(v->y) / 64.0);
    }
};

int outlineMoveTo(const FT_Vector *to, void *user) {
    auto *sink = static_cast<OutlineSink *>(user);
    if (sink->open)
        sink->path->closeSubpath();
    sink->path->moveTo(sink->point(to));
    sink->open = true;
    return 0;
}

int outlineLineTo(const FT_Vector *to, void *user) {
    auto *sink = static_cast<OutlineSink *>(user);
    sink->path->lineTo(sink->point(to));
    return 0;
}

int outlineConicTo(const FT_Vector *control, const FT_Vector *to, void *user) {
    auto *sink = static_cast<OutlineSink *>(user);
    sink->path->quadTo(sink->point(control), sink->point(to));
    return 0;
}

int outlineCubicTo(const FT_Vector *c1, const FT_Vector *c2, const FT_Vector *to, void *user) {
    auto *sink = static_cast<OutlineSink *>(user);
    sink->path->cubicTo(sink->point(c1), sink->point(c2), sink->point(to));
    return 0;
}

#endif // NT_HAVE_FREETYPE

} // namespace

double QFontEngine::pixelSizeOf(const QFont &font) {
    if (font.pixelSize() > 0)
        return font.pixelSize();
    // A point size becomes a whole number of pixels, rounded, as in Qt: 11 points at 96 dpi are 15 pixels.
    const double points = font.pointSizeF() > 0 ? font.pointSizeF() : 10.0;
    return std::max(1.0, std::round(points * 96.0 / 72.0));
}

std::shared_ptr<QFontEngine> QFontEngine::create(const QFont &font, double scale) {
    const double pixels = std::max(1.0, pixelSizeOf(font) * scale);
    const std::string key = font.families().join(QLatin1Char(',')).toUtf8().toStdString() + "|" +
                            std::to_string(static_cast<int>(font.weight())) + "|" + (font.italic() ? "i" : "r") + "|" +
                            std::to_string(std::lround(pixels * 64.0)) + "|" + std::to_string(font.stretch()) + "|" +
                            std::to_string(static_cast<int>(font.styleHint())) + "|" +
                            std::to_string(static_cast<int>(font.letterSpacingType())) + ":" +
                            std::to_string(font.letterSpacing()) + ":" + std::to_string(font.wordSpacing() * scale) +
                            (font.kerning() ? "|k|" : "|n|") + std::to_string(g_appFontGeneration.load());
    EngineCache &c = cache();
    {
        std::lock_guard<std::mutex> lock(c.mutex);
        const auto it = c.engines.find(key);
        if (it != c.engines.end())
            return it->second;
    }
    void *face = nullptr;
#ifdef NT_HAVE_FREETYPE
    face = openFace(font, pixels);
#endif
    std::shared_ptr<QFontEngine> engine(new QFontEngine(face, pixels));
    engine->m_weight = static_cast<int>(font.weight());
    engine->m_italic = font.italic();
    engine->m_styleHint = static_cast<int>(font.styleHint());
    engine->m_kerning = font.kerning();
    if (font.letterSpacingType() == QFont::AbsoluteSpacing)
        engine->m_letterExtra64 = static_cast<int>(std::lround(font.letterSpacing() * scale * 64.0));
    else
        engine->m_letterPercent = font.letterSpacing();
    engine->m_wordExtra64 = static_cast<int>(std::lround(font.wordSpacing() * scale * 64.0));
    std::lock_guard<std::mutex> lock(c.mutex);
    return c.engines.emplace(key, engine).first->second;
}

QFontEngine::QFontEngine(void *face, double pixelSize) : m_face(face), m_pixelSize(pixelSize) { measure(); }

QString QFontEngine::familyName() const {
#ifdef NT_HAVE_FREETYPE
    if (m_face) {
        std::lock_guard<std::mutex> lock(libraryMutex());
        if (const char *name = static_cast<FT_Face>(m_face)->family_name)
            return QString::fromUtf8(name);
    }
#endif
    return QString();
}

int QFontEngine::spacedAdvance64(char32_t codePoint, int glyphAdvance64) const {
    int advance = glyphAdvance64;
    if (m_letterPercent != 100.0)
        advance = static_cast<int>(std::lround(advance * m_letterPercent / 100.0));
    advance += m_letterExtra64;
    if (codePoint == ' ')
        advance += m_wordExtra64;
    return advance;
}

int QFontEngine::kerning64(char32_t left, char32_t right) {
#ifdef NT_HAVE_FREETYPE
    if (!m_kerning || !m_face)
        return 0;
    const std::uint64_t key = (static_cast<std::uint64_t>(left) << 32) | right;
    std::lock_guard<std::mutex> lock(m_mutex);
    const auto known = m_kerningPairs.find(key);
    if (known != m_kerningPairs.end())
        return known->second;
    int value = 0;
    {
        std::lock_guard<std::mutex> libLock(libraryMutex());
        auto face = static_cast<FT_Face>(m_face);
        if (!m_kerningRead) {
            m_kerningRead = true;
            FT_ULong length = 0;
            if (FT_Load_Sfnt_Table(face, TTAG_GPOS, 0, nullptr, &length) == 0 && length > 0) {
                std::vector<std::uint8_t> table(length);
                if (FT_Load_Sfnt_Table(face, TTAG_GPOS, 0, table.data(), &length) == 0)
                    m_gpos = std::make_unique<QtPrivate::OpenTypeKerning>(std::move(table));
            }
        }
        const FT_UInt a = FT_Get_Char_Index(face, left);
        const FT_UInt b = FT_Get_Char_Index(face, right);
        // A font with kerning in GPOS has it there; an older one may have a 'kern' table, which FreeType reads.
        if (a && b && m_gpos && !m_gpos->isEmpty()) {
            if (a <= 0xFFFF && b <= 0xFFFF && FT_IS_SCALABLE(face)) {
                const int units = m_gpos->adjustment(static_cast<std::uint16_t>(a), static_cast<std::uint16_t>(b));
                value = static_cast<int>(FT_MulFix(units, face->size->metrics.x_scale));
            }
        } else if (a && b && FT_HAS_KERNING(face)) {
            FT_Vector delta{};
            if (FT_Get_Kerning(face, a, b, FT_KERNING_UNFITTED, &delta) == 0)
                value = static_cast<int>(delta.x);
        }
    }
    m_kerningPairs.emplace(key, value);
    return value;
#else
    (void)left;
    (void)right;
    return 0;
#endif
}

QFontEngine::~QFontEngine() {
#ifdef NT_HAVE_FREETYPE
    if (m_face) {
        std::lock_guard<std::mutex> lock(libraryMutex());
#ifdef NT_HAVE_HARFBUZZ
        if (m_shaper)
            hb_font_destroy(static_cast<hb_font_t *>(m_shaper));
#endif
        FT_Done_Face(static_cast<FT_Face>(m_face));
    }
#endif
}

void QFontEngine::measure() {
#ifdef NT_HAVE_FREETYPE
    if (m_face) {
        std::lock_guard<std::mutex> lock(libraryMutex());
        auto face = static_cast<FT_Face>(m_face);
        const FT_Size_Metrics &sm = face->size->metrics;
        m_fixedPitch = FT_IS_FIXED_WIDTH(face);
        // Round the exact scaled metrics to the nearest pixel, which is what Qt does, rather than up as the
        // FreeType size metrics do.
        if (FT_IS_SCALABLE(face)) {
            m_ascent = static_cast<int>((FT_MulFix(face->ascender, sm.y_scale) + 32) >> 6);
            m_descent = static_cast<int>((FT_MulFix(-face->descender, sm.y_scale) + 32) >> 6);
        } else {
            m_ascent = static_cast<int>((sm.ascender + 63) >> 6);
            m_descent = static_cast<int>((-sm.descender + 63) >> 6);
        }
        const int line = static_cast<int>((sm.height + 32) >> 6);
        m_leading = std::max(0, line - m_ascent - m_descent);
        const FT_UInt x = FT_Get_Char_Index(face, 'x');
        m_xHeight = m_ascent / 2;
        // Like Qt, prefer the x-height the font declares (OS/2 sxHeight, from version 2), rounded, and measure the
        // glyph only when it declares none.
        const auto *os2 = static_cast<const TT_OS2 *>(FT_Get_Sfnt_Table(face, FT_SFNT_OS2));
        if (FT_IS_SCALABLE(face) && os2 && os2->version >= 2 && os2->sxHeight > 0)
            m_xHeight = static_cast<int>((FT_MulFix(os2->sxHeight, sm.y_scale) + 32) >> 6);
        else if (x && FT_Load_Glyph(face, x, FT_LOAD_NO_BITMAP) == 0)
            m_xHeight = static_cast<int>(face->glyph->metrics.height >> 6);
        const FT_UInt h = FT_Get_Char_Index(face, 'H');
        m_capHeight = m_ascent;
        if (h && FT_Load_Glyph(face, h, FT_LOAD_NO_BITMAP) == 0)
            m_capHeight = static_cast<int>(face->glyph->metrics.height >> 6);
        const FT_UInt n = FT_Get_Char_Index(face, '0');
        m_averageCharWidth = static_cast<int>(m_pixelSize / 2);
        if (FT_IS_SCALABLE(face) && os2 && os2->xAvgCharWidth > 0)
            m_averageCharWidth = static_cast<int>((FT_MulFix(os2->xAvgCharWidth, sm.x_scale) + 32) >> 6);
        else if (n && FT_Load_Glyph(face, n, FT_LOAD_NO_BITMAP) == 0)
            m_averageCharWidth = static_cast<int>((face->glyph->advance.x + 32) >> 6);
        return;
    }
#endif
    m_ascent = static_cast<int>(std::lround(m_pixelSize * 0.8));
    m_descent = static_cast<int>(std::lround(m_pixelSize * 0.2));
    m_leading = 0;
    m_xHeight = static_cast<int>(std::lround(m_pixelSize * 0.5));
    m_capHeight = static_cast<int>(std::lround(m_pixelSize * 0.7));
    m_averageCharWidth = static_cast<int>(std::lround(m_pixelSize * 0.5));
}

bool QFontEngine::hasGlyph(char32_t codePoint) {
#ifdef NT_HAVE_FREETYPE
    if (m_face) {
        std::lock_guard<std::mutex> lock(libraryMutex());
        return FT_Get_Char_Index(static_cast<FT_Face>(m_face), codePoint) != 0;
    }
#endif
    (void)codePoint;
    return false;
}

QFontEngine *QFontEngine::fallbackFor(char32_t codePoint) {
#ifdef NT_HAVE_FREETYPE
    if (!m_face || m_isFallback || !showsSomething(codePoint))
        return nullptr;
    std::lock_guard<std::mutex> lock(m_fallbackMutex);
    const auto known = m_fallbackByCodePoint.find(codePoint);
    if (known != m_fallbackByCodePoint.end())
        return known->second;
    QFontEngine *use = nullptr;
    FT_Face opened = nullptr;
    {
        std::lock_guard<std::mutex> libLock(libraryMutex());
        if (FT_Get_Char_Index(static_cast<FT_Face>(m_face), codePoint) == 0) {
            // A font that was found for another character may have this one too, as the rest of a script does.
            for (const auto &other : m_fallbacks) {
                if (FT_Get_Char_Index(static_cast<FT_Face>(other->m_face), codePoint) != 0) {
                    use = other.get();
                    break;
                }
            }
            // An application font comes before the system's: first one of the same family, as when two fonts of a
            // pack share a family name and each has its own characters, then any other.
            if (!use) {
                std::lock_guard<std::mutex> appLock(appFonts().mutex);
                const char *own = static_cast<FT_Face>(m_face)->family_name;
                const QString family = own ? QString::fromUtf8(own).toLower() : QString();
                for (int pass = 0; pass < 2 && !opened; ++pass) {
                    for (const AppFont &f : appFonts().fonts) {
                        bool same = false;
                        for (const QString &name : f.families)
                            same = same || (!family.isEmpty() && name.toLower() == family);
                        if (same != (pass == 0))
                            continue;
                        FT_Face candidate = nullptr;
                        if (FT_New_Memory_Face(library(), reinterpret_cast<const FT_Byte *>(f.data.constData()),
                                               static_cast<FT_Long>(f.data.size()), 0, &candidate) != 0)
                            continue;
                        if (FT_Get_Char_Index(candidate, codePoint) != 0 &&
                            FT_Set_Char_Size(candidate, 0, static_cast<FT_F26Dot6>(std::lround(m_pixelSize * 64.0)), 72,
                                             72) == 0) {
                            opened = candidate;
                            break;
                        }
                        FT_Done_Face(candidate);
                    }
                }
            }
            if (!use && !opened) {
                const FaceFile file =
                    fallbackFile(codePoint, m_weight, m_italic, static_cast<QFont::StyleHint>(m_styleHint));
                if (!file.path.empty() && newFace(library(), file.path, file.index, &opened) == 0 &&
                    (FT_Get_Char_Index(opened, codePoint) == 0 ||
                     FT_Set_Char_Size(opened, 0, static_cast<FT_F26Dot6>(std::lround(m_pixelSize * 64.0)), 72, 72) !=
                         0)) {
                    FT_Done_Face(opened);
                    opened = nullptr;
                }
            }
        }
    }
    if (opened) {
        // The constructor takes the library's lock itself.
        std::unique_ptr<QFontEngine> engine(new QFontEngine(opened, m_pixelSize));
        engine->m_isFallback = true;
        m_fallbacks.push_back(std::move(engine));
        use = m_fallbacks.back().get();
    }
    m_fallbackByCodePoint.emplace(codePoint, use);
    return use;
#else
    (void)codePoint;
    return nullptr;
#endif
}

const QGlyph &QFontEngine::glyph(char32_t codePoint) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const auto cached = m_glyphs.find(codePoint);
        if (cached != m_glyphs.end())
            return cached->second;
    }
    if (QFontEngine *other = fallbackFor(codePoint))
        return other->glyph(codePoint);
    std::lock_guard<std::mutex> lock(m_mutex);
    const auto it = m_glyphs.find(codePoint);
    if (it != m_glyphs.end())
        return it->second;
    QGlyph g;
    g.advance64 = static_cast<int>(std::lround(m_pixelSize * 0.5 * 64.0));
#ifdef NT_HAVE_FREETYPE
    if (m_face) {
        std::lock_guard<std::mutex> libLock(libraryMutex());
        auto face = static_cast<FT_Face>(m_face);
        renderGlyph(face, FT_Get_Char_Index(face, codePoint), g);
    }
#endif
    return m_glyphs.emplace(codePoint, std::move(g)).first->second;
}

QFontEngine *QFontEngine::engineFor(char32_t codePoint) {
    QFontEngine *other = fallbackFor(codePoint);
    return other ? other : this;
}

const QGlyph &QFontEngine::glyphByIndex(unsigned index) {
    std::lock_guard<std::mutex> lock(m_mutex);
    const auto it = m_indexGlyphs.find(index);
    if (it != m_indexGlyphs.end())
        return it->second;
    QGlyph g;
#ifdef NT_HAVE_FREETYPE
    if (m_face) {
        std::lock_guard<std::mutex> libLock(libraryMutex());
        renderGlyph(static_cast<FT_Face>(m_face), index, g);
    }
#endif
    return m_indexGlyphs.emplace(index, std::move(g)).first->second;
}

void QFontEngine::addOutlineByIndex(unsigned index, double originX, double originY, QPainterPath *path) {
#ifdef NT_HAVE_FREETYPE
    if (m_face && path) {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::lock_guard<std::mutex> libLock(libraryMutex());
        auto face = static_cast<FT_Face>(m_face);
        if (FT_Load_Glyph(face, index, FT_LOAD_NO_BITMAP | FT_LOAD_NO_HINTING) == 0 &&
            face->glyph->format == FT_GLYPH_FORMAT_OUTLINE) {
            OutlineSink sink{path, originX, originY};
            FT_Outline_Funcs funcs{};
            funcs.move_to = outlineMoveTo;
            funcs.line_to = outlineLineTo;
            funcs.conic_to = outlineConicTo;
            funcs.cubic_to = outlineCubicTo;
            FT_Outline_Decompose(&face->glyph->outline, &funcs, &sink);
            if (sink.open)
                path->closeSubpath();
        }
    }
#else
    (void)index;
    (void)originX;
    (void)originY;
    (void)path;
#endif
}

bool QFontEngine::canShape() {
#ifdef NT_HAVE_HARFBUZZ
    return true;
#else
    return false;
#endif
}

bool QFontEngine::shape(const QString &text, qsizetype start, qsizetype length, bool rightToLeft,
                        std::vector<ShapedGlyph> &out) {
#ifdef NT_HAVE_HARFBUZZ
    if (!m_face || length <= 0 || start < 0 || start + length > text.size())
        return false;
    std::lock_guard<std::mutex> lock(m_mutex);
    std::lock_guard<std::mutex> libLock(libraryMutex());
    auto face = static_cast<FT_Face>(m_face);
    if (!FT_IS_SCALABLE(face))
        return false;
    if (!m_shaper) {
        // HarfBuzz's own OpenType functions on the font's tables, scaled to 26.6 pixels: advances that match the
        // unhinted ones glyph() uses.
        hb_face_t *hbFace = hb_ft_face_create_referenced(face);
        hb_font_t *font = hb_font_create(hbFace);
        hb_face_destroy(hbFace);
        const int scale = static_cast<int>(std::lround(m_pixelSize * 64.0));
        hb_font_set_scale(font, scale, scale);
        const auto ppem = static_cast<unsigned>(std::lround(m_pixelSize));
        hb_font_set_ppem(font, ppem, ppem);
        m_shaper = font;
    }
    hb_buffer_t *buffer = hb_buffer_create();
    hb_buffer_add_utf16(buffer, reinterpret_cast<const uint16_t *>(text.utf16()), static_cast<int>(text.size()),
                        static_cast<unsigned>(start), static_cast<int>(length));
    hb_buffer_set_direction(buffer, rightToLeft ? HB_DIRECTION_RTL : HB_DIRECTION_LTR);
    hb_buffer_guess_segment_properties(buffer);
    hb_feature_t noKerning{};
    noKerning.tag = HB_TAG('k', 'e', 'r', 'n');
    noKerning.value = 0;
    noKerning.start = HB_FEATURE_GLOBAL_START;
    noKerning.end = HB_FEATURE_GLOBAL_END;
    hb_shape(static_cast<hb_font_t *>(m_shaper), buffer, m_kerning ? nullptr : &noKerning, m_kerning ? 0 : 1);
    unsigned count = 0;
    const hb_glyph_info_t *infos = hb_buffer_get_glyph_infos(buffer, &count);
    const hb_glyph_position_t *positions = hb_buffer_get_glyph_positions(buffer, &count);
    out.reserve(out.size() + count);
    for (unsigned i = 0; i < count; ++i)
        out.push_back({infos[i].codepoint, static_cast<qsizetype>(infos[i].cluster), positions[i].x_advance,
                       positions[i].x_offset, positions[i].y_offset});
    hb_buffer_destroy(buffer);
    return true;
#else
    (void)text;
    (void)start;
    (void)length;
    (void)rightToLeft;
    (void)out;
    return false;
#endif
}

QStringList QFontEngine::families() {
    QStringList out;
#ifdef NT_HAVE_FREETYPE
    std::lock_guard<std::mutex> lock(libraryMutex());
#ifdef NT_HAVE_FONTCONFIG
    if (!FcInit())
        return out;
    FcPattern *pattern = FcPatternCreate();
    FcObjectSet *objects = FcObjectSetBuild(FC_FAMILY, static_cast<char *>(nullptr));
    FcFontSet *set = FcFontList(nullptr, pattern, objects);
    if (set) {
        for (int i = 0; i < set->nfont; ++i) {
            FcChar8 *family = nullptr;
            if (FcPatternGetString(set->fonts[i], FC_FAMILY, 0, &family) == FcResultMatch && family) {
                const QString name = QString::fromUtf8(reinterpret_cast<const char *>(family));
                if (!out.contains(name))
                    out.append(name);
            }
        }
        FcFontSetDestroy(set);
    }
    FcObjectSetDestroy(objects);
    FcPatternDestroy(pattern);
#else
    for (const SystemFont &f : systemFonts()) {
        if (!out.contains(f.family))
            out.append(f.family);
    }
#endif
    {
        std::lock_guard<std::mutex> appLock(appFonts().mutex);
        for (const AppFont &f : appFonts().fonts) {
            for (const QString &name : f.families) {
                if (!out.contains(name))
                    out.append(name);
            }
        }
    }
    std::sort(out.begin(), out.end(), [](const QString &a, const QString &b) { return a.toLower() < b.toLower(); });
#endif
    return out;
}

int QFontEngine::addApplicationFont(const QByteArray &data) {
#ifdef NT_HAVE_FREETYPE
    if (data.isEmpty())
        return -1;
    AppFont font{0, data, QStringList(), 400, false};
    {
        std::lock_guard<std::mutex> lock(libraryMutex());
        FT_Library lib = library();
        if (!lib)
            return -1;
        FT_Face face = nullptr;
        // Reads the faces of the file (a collection has several) for their family names.
        FT_Long faces = 1;
        for (FT_Long i = 0; i < faces; ++i) {
            if (FT_New_Memory_Face(lib, reinterpret_cast<const FT_Byte *>(font.data.constData()),
                                   static_cast<FT_Long>(font.data.size()), i, &face) != 0)
                break;
            faces = face->num_faces;
            if (face->family_name) {
                const QString name = QString::fromUtf8(face->family_name);
                if (!font.families.contains(name))
                    font.families.append(name);
            }
            if (i == 0) {
                // The weight class of the OS/2 table, which tells a Black or Light face of a family from a Regular one
                // (the style flags only know bold); a font without the table is regular, or bold if it says so.
                const auto *os2 = static_cast<const TT_OS2 *>(FT_Get_Sfnt_Table(face, FT_SFNT_OS2));
                if (os2 && os2->usWeightClass >= 1 && os2->usWeightClass <= 1000)
                    font.weight = os2->usWeightClass;
                else
                    font.weight = (face->style_flags & FT_STYLE_FLAG_BOLD) ? 700 : 400;
                font.italic = (face->style_flags & FT_STYLE_FLAG_ITALIC) != 0;
            }
            FT_Done_Face(face);
        }
    }
    if (font.families.isEmpty())
        return -1;
    std::lock_guard<std::mutex> lock(appFonts().mutex);
    font.id = appFonts().nextId++;
    appFonts().fonts.push_back(font);
    ++g_appFontGeneration;
    return font.id;
#else
    (void)data;
    return -1;
#endif
}

QStringList QFontEngine::applicationFontFamilies(int id) {
    std::lock_guard<std::mutex> lock(appFonts().mutex);
    for (const AppFont &f : appFonts().fonts) {
        if (f.id == id)
            return f.families;
    }
    return QStringList();
}

bool QFontEngine::removeApplicationFont(int id) {
    std::lock_guard<std::mutex> lock(appFonts().mutex);
    auto &fonts = appFonts().fonts;
    const auto it = std::find_if(fonts.begin(), fonts.end(), [id](const AppFont &f) { return f.id == id; });
    if (it == fonts.end())
        return false;
    fonts.erase(it);
    ++g_appFontGeneration;
    return true;
}

bool QFontEngine::removeAllApplicationFonts() {
    std::lock_guard<std::mutex> lock(appFonts().mutex);
    if (appFonts().fonts.empty())
        return false;
    appFonts().fonts.clear();
    ++g_appFontGeneration;
    return true;
}

int QFontEngine::addOutline(char32_t codePoint, double originX, double originY, QPainterPath *path) {
    if (QFontEngine *other = fallbackFor(codePoint))
        return other->addOutline(codePoint, originX, originY, path);
    const int advance = glyph(codePoint).advance64;
#ifdef NT_HAVE_FREETYPE
    if (m_face && path) {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::lock_guard<std::mutex> libLock(libraryMutex());
        auto face = static_cast<FT_Face>(m_face);
        const FT_UInt index = FT_Get_Char_Index(face, codePoint);
        if (FT_Load_Glyph(face, index, FT_LOAD_NO_BITMAP | FT_LOAD_NO_HINTING) == 0 &&
            face->glyph->format == FT_GLYPH_FORMAT_OUTLINE) {
            OutlineSink sink{path, originX, originY};
            FT_Outline_Funcs funcs{};
            funcs.move_to = outlineMoveTo;
            funcs.line_to = outlineLineTo;
            funcs.conic_to = outlineConicTo;
            funcs.cubic_to = outlineCubicTo;
            FT_Outline_Decompose(&face->glyph->outline, &funcs, &sink);
            if (sink.open)
                path->closeSubpath();
        }
    }
#else
    (void)originX;
    (void)originY;
    (void)path;
#endif
    return advance;
}
