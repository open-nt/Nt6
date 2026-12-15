// MIT License - see LICENSE
//
// The Latin text encodings of PDF (ISO 32000-2, Annex D) and the Unicode values of their glyph names. WinAnsiEncoding
// follows Windows code page 1252 and MacRomanEncoding the Mac OS Roman character set, so both are built from those
// character sets and one table of glyph names.
#include "qpdffont_p.h"

#include <algorithm>
#include <cstring>
#include <unordered_map>

namespace QtPdfPrivate {

namespace {

struct GlyphName {
    const char *name;
    char32_t unicode;
};

// Glyph names and their characters: ASCII, Latin-1, the rest of code page 1252 and Mac OS Roman, and the Latin
// Extended-A letters that fonts commonly name.
const GlyphName glyphNames[] = {
    {"space", 0x20},
    {"exclam", 0x21},
    {"quotedbl", 0x22},
    {"numbersign", 0x23},
    {"dollar", 0x24},
    {"percent", 0x25},
    {"ampersand", 0x26},
    {"quotesingle", 0x27},
    {"parenleft", 0x28},
    {"parenright", 0x29},
    {"asterisk", 0x2a},
    {"plus", 0x2b},
    {"comma", 0x2c},
    {"hyphen", 0x2d},
    {"period", 0x2e},
    {"slash", 0x2f},
    {"zero", 0x30},
    {"one", 0x31},
    {"two", 0x32},
    {"three", 0x33},
    {"four", 0x34},
    {"five", 0x35},
    {"six", 0x36},
    {"seven", 0x37},
    {"eight", 0x38},
    {"nine", 0x39},
    {"colon", 0x3a},
    {"semicolon", 0x3b},
    {"less", 0x3c},
    {"equal", 0x3d},
    {"greater", 0x3e},
    {"question", 0x3f},
    {"at", 0x40},
    {"bracketleft", 0x5b},
    {"backslash", 0x5c},
    {"bracketright", 0x5d},
    {"asciicircum", 0x5e},
    {"underscore", 0x5f},
    {"grave", 0x60},
    {"braceleft", 0x7b},
    {"bar", 0x7c},
    {"braceright", 0x7d},
    {"asciitilde", 0x7e},
    {"exclamdown", 0xa1},
    {"cent", 0xa2},
    {"sterling", 0xa3},
    {"currency", 0xa4},
    {"yen", 0xa5},
    {"brokenbar", 0xa6},
    {"section", 0xa7},
    {"dieresis", 0xa8},
    {"copyright", 0xa9},
    {"ordfeminine", 0xaa},
    {"guillemotleft", 0xab},
    {"logicalnot", 0xac},
    {"registered", 0xae},
    {"macron", 0xaf},
    {"degree", 0xb0},
    {"plusminus", 0xb1},
    {"twosuperior", 0xb2},
    {"threesuperior", 0xb3},
    {"acute", 0xb4},
    {"mu", 0xb5},
    {"paragraph", 0xb6},
    {"periodcentered", 0xb7},
    {"cedilla", 0xb8},
    {"onesuperior", 0xb9},
    {"ordmasculine", 0xba},
    {"guillemotright", 0xbb},
    {"onequarter", 0xbc},
    {"onehalf", 0xbd},
    {"threequarters", 0xbe},
    {"questiondown", 0xbf},
    {"Agrave", 0xc0},
    {"Aacute", 0xc1},
    {"Acircumflex", 0xc2},
    {"Atilde", 0xc3},
    {"Adieresis", 0xc4},
    {"Aring", 0xc5},
    {"AE", 0xc6},
    {"Ccedilla", 0xc7},
    {"Egrave", 0xc8},
    {"Eacute", 0xc9},
    {"Ecircumflex", 0xca},
    {"Edieresis", 0xcb},
    {"Igrave", 0xcc},
    {"Iacute", 0xcd},
    {"Icircumflex", 0xce},
    {"Idieresis", 0xcf},
    {"Eth", 0xd0},
    {"Ntilde", 0xd1},
    {"Ograve", 0xd2},
    {"Oacute", 0xd3},
    {"Ocircumflex", 0xd4},
    {"Otilde", 0xd5},
    {"Odieresis", 0xd6},
    {"multiply", 0xd7},
    {"Oslash", 0xd8},
    {"Ugrave", 0xd9},
    {"Uacute", 0xda},
    {"Ucircumflex", 0xdb},
    {"Udieresis", 0xdc},
    {"Yacute", 0xdd},
    {"Thorn", 0xde},
    {"germandbls", 0xdf},
    {"agrave", 0xe0},
    {"aacute", 0xe1},
    {"acircumflex", 0xe2},
    {"atilde", 0xe3},
    {"adieresis", 0xe4},
    {"aring", 0xe5},
    {"ae", 0xe6},
    {"ccedilla", 0xe7},
    {"egrave", 0xe8},
    {"eacute", 0xe9},
    {"ecircumflex", 0xea},
    {"edieresis", 0xeb},
    {"igrave", 0xec},
    {"iacute", 0xed},
    {"icircumflex", 0xee},
    {"idieresis", 0xef},
    {"eth", 0xf0},
    {"ntilde", 0xf1},
    {"ograve", 0xf2},
    {"oacute", 0xf3},
    {"ocircumflex", 0xf4},
    {"otilde", 0xf5},
    {"odieresis", 0xf6},
    {"divide", 0xf7},
    {"oslash", 0xf8},
    {"ugrave", 0xf9},
    {"uacute", 0xfa},
    {"ucircumflex", 0xfb},
    {"udieresis", 0xfc},
    {"yacute", 0xfd},
    {"thorn", 0xfe},
    {"ydieresis", 0xff},
    {"nbspace", 0xa0},
    {"sfthyphen", 0xad},
    {"Amacron", 0x100},
    {"amacron", 0x101},
    {"Abreve", 0x102},
    {"abreve", 0x103},
    {"Aogonek", 0x104},
    {"aogonek", 0x105},
    {"Cacute", 0x106},
    {"cacute", 0x107},
    {"Ccaron", 0x10c},
    {"ccaron", 0x10d},
    {"Dcaron", 0x10e},
    {"dcaron", 0x10f},
    {"Dcroat", 0x110},
    {"dcroat", 0x111},
    {"Emacron", 0x112},
    {"emacron", 0x113},
    {"Edotaccent", 0x116},
    {"edotaccent", 0x117},
    {"Eogonek", 0x118},
    {"eogonek", 0x119},
    {"Ecaron", 0x11a},
    {"ecaron", 0x11b},
    {"Gbreve", 0x11e},
    {"gbreve", 0x11f},
    {"Gcommaaccent", 0x122},
    {"gcommaaccent", 0x123},
    {"Imacron", 0x12a},
    {"imacron", 0x12b},
    {"Iogonek", 0x12e},
    {"iogonek", 0x12f},
    {"Idotaccent", 0x130},
    {"dotlessi", 0x131},
    {"Kcommaaccent", 0x136},
    {"kcommaaccent", 0x137},
    {"Lacute", 0x139},
    {"lacute", 0x13a},
    {"Lcommaaccent", 0x13b},
    {"lcommaaccent", 0x13c},
    {"Lcaron", 0x13d},
    {"lcaron", 0x13e},
    {"Lslash", 0x141},
    {"lslash", 0x142},
    {"Nacute", 0x143},
    {"nacute", 0x144},
    {"Ncommaaccent", 0x145},
    {"ncommaaccent", 0x146},
    {"Ncaron", 0x147},
    {"ncaron", 0x148},
    {"Omacron", 0x14c},
    {"omacron", 0x14d},
    {"Ohungarumlaut", 0x150},
    {"ohungarumlaut", 0x151},
    {"OE", 0x152},
    {"oe", 0x153},
    {"Racute", 0x154},
    {"racute", 0x155},
    {"Rcommaaccent", 0x156},
    {"rcommaaccent", 0x157},
    {"Rcaron", 0x158},
    {"rcaron", 0x159},
    {"Sacute", 0x15a},
    {"sacute", 0x15b},
    {"Scedilla", 0x15e},
    {"scedilla", 0x15f},
    {"Scaron", 0x160},
    {"scaron", 0x161},
    {"Tcommaaccent", 0x162},
    {"tcommaaccent", 0x163},
    {"Tcaron", 0x164},
    {"tcaron", 0x165},
    {"Umacron", 0x16a},
    {"umacron", 0x16b},
    {"Uring", 0x16e},
    {"uring", 0x16f},
    {"Uhungarumlaut", 0x170},
    {"uhungarumlaut", 0x171},
    {"Uogonek", 0x172},
    {"uogonek", 0x173},
    {"Ydieresis", 0x178},
    {"Zacute", 0x179},
    {"zacute", 0x17a},
    {"Zdotaccent", 0x17b},
    {"zdotaccent", 0x17c},
    {"Zcaron", 0x17d},
    {"zcaron", 0x17e},
    {"florin", 0x192},
    {"Scommaaccent", 0x218},
    {"scommaaccent", 0x219},
    {"circumflex", 0x2c6},
    {"caron", 0x2c7},
    {"breve", 0x2d8},
    {"dotaccent", 0x2d9},
    {"ring", 0x2da},
    {"ogonek", 0x2db},
    {"tilde", 0x2dc},
    {"hungarumlaut", 0x2dd},
    {"Omega", 0x2126},
    {"pi", 0x3c0},
    {"endash", 0x2013},
    {"emdash", 0x2014},
    {"quoteleft", 0x2018},
    {"quoteright", 0x2019},
    {"quotesinglbase", 0x201a},
    {"quotereversed", 0x201b},
    {"quotedblleft", 0x201c},
    {"quotedblright", 0x201d},
    {"quotedblbase", 0x201e},
    {"dagger", 0x2020},
    {"daggerdbl", 0x2021},
    {"bullet", 0x2022},
    {"ellipsis", 0x2026},
    {"perthousand", 0x2030},
    {"guilsinglleft", 0x2039},
    {"guilsinglright", 0x203a},
    {"fraction", 0x2044},
    {"Euro", 0x20ac},
    {"trademark", 0x2122},
    {"partialdiff", 0x2202},
    {"Delta", 0x2206},
    {"product", 0x220f},
    {"summation", 0x2211},
    {"minus", 0x2212},
    {"radical", 0x221a},
    {"infinity", 0x221e},
    {"integral", 0x222b},
    {"approxequal", 0x2248},
    {"notequal", 0x2260},
    {"lessequal", 0x2264},
    {"greaterequal", 0x2265},
    {"lozenge", 0x25ca},
    {"apple", 0xf8ff},
    {"ff", 0xfb00},
    {"fi", 0xfb01},
    {"fl", 0xfb02},
    {"ffi", 0xfb03},
    {"ffl", 0xfb04},
    {"dotlessj", 0x237},
    {"middot", 0xb7},
    {"overscore", 0xaf},
    {"Delta", 0x394},
    // Greek letters and mathematical symbols.
    {"Alpha", 0x391},
    {"Beta", 0x392},
    {"Gamma", 0x393},
    {"Epsilon", 0x395},
    {"Zeta", 0x396},
    {"Eta", 0x397},
    {"Theta", 0x398},
    {"Iota", 0x399},
    {"Kappa", 0x39a},
    {"Lambda", 0x39b},
    {"Mu", 0x39c},
    {"Nu", 0x39d},
    {"Xi", 0x39e},
    {"Omicron", 0x39f},
    {"Pi", 0x3a0},
    {"Rho", 0x3a1},
    {"Sigma", 0x3a3},
    {"Tau", 0x3a4},
    {"Upsilon", 0x3a5},
    {"Phi", 0x3a6},
    {"Chi", 0x3a7},
    {"Psi", 0x3a8},
    {"alpha", 0x3b1},
    {"beta", 0x3b2},
    {"gamma", 0x3b3},
    {"delta", 0x3b4},
    {"epsilon", 0x3b5},
    {"zeta", 0x3b6},
    {"eta", 0x3b7},
    {"theta", 0x3b8},
    {"iota", 0x3b9},
    {"kappa", 0x3ba},
    {"lambda", 0x3bb},
    {"nu", 0x3bd},
    {"xi", 0x3be},
    {"omicron", 0x3bf},
    {"rho", 0x3c1},
    {"sigma1", 0x3c2},
    {"sigma", 0x3c3},
    {"tau", 0x3c4},
    {"upsilon", 0x3c5},
    {"phi", 0x3c6},
    {"chi", 0x3c7},
    {"psi", 0x3c8},
    {"omega", 0x3c9},
    {"theta1", 0x3d1},
    {"phi1", 0x3d5},
    {"omega1", 0x3d6},
    {"Upsilon1", 0x3d2},
    {"epsilon1", 0x3f5},
    {"equivalence", 0x2261},
    {"circleplus", 0x2295},
    {"circlemultiply", 0x2297},
    {"element", 0x2208},
    {"notelement", 0x2209},
    {"nabla", 0x2207},
    {"gradient", 0x2207},
    {"proportional", 0x221d},
    {"angle", 0x2220},
    {"logicaland", 0x2227},
    {"logicalor", 0x2228},
    {"intersection", 0x2229},
    {"union", 0x222a},
    {"therefore", 0x2234},
    {"similar", 0x223c},
    {"congruent", 0x2245},
    {"propersubset", 0x2282},
    {"propersuperset", 0x2283},
    {"reflexsubset", 0x2286},
    {"reflexsuperset", 0x2287},
    {"arrowleft", 0x2190},
    {"arrowup", 0x2191},
    {"arrowright", 0x2192},
    {"arrowdown", 0x2193},
    {"arrowboth", 0x2194},
    {"arrowupdn", 0x2195},
    {"arrowdblleft", 0x21d0},
    {"arrowdblup", 0x21d1},
    {"arrowdblright", 0x21d2},
    {"arrowdbldown", 0x21d3},
    {"arrowdblboth", 0x21d4},
    {"universal", 0x2200},
    {"existential", 0x2203},
    {"emptyset", 0x2205},
    {"prime", 0x2032},
    {"dotmath", 0x22c5},
    {"perpendicular", 0x22a5},
    {"aleph", 0x2135},
    {"weierstrass", 0x2118},
    {"Ifraktur", 0x2111},
    {"Rfraktur", 0x211c},
    {"angleleft", 0x2329},
    {"angleright", 0x232a},
    {"club", 0x2663},
    {"diamond", 0x2666},
    {"heart", 0x2665},
    {"spade", 0x2660},
    {"carriagereturn", 0x21b5},
    {"asteriskmath", 0x2217},
    {"openbullet", 0x25e6},
    {"dagger", 0x2020},
    {"section", 0xa7},
    {"paragraph", 0xb6},
    {"suchthat", 0x220b},
    {"product", 0x220f},
    {"ellipsis", 0x2026},
    {"Euro", 0x20ac},
    {"afii61352", 0x2116},
    {"numero", 0x2116},
    {"estimated", 0x212e},
    {"minute", 0x2032},
    {"second", 0x2033},
    {"checkmark", 0x2713},
    {"a20", 0x2714},
    {"trademarkserif", 0x2122},
    {"copyrightserif", 0xa9},
    {"registerserif", 0xae},
};

// Code page 1252 at 0x80 to 0x9f (0 where it has no character).
const char16_t cp1252High[32] = {0x20ac, 0,      0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021, 0x02c6, 0x2030, 0x0160,
                                 0x2039, 0x0152, 0,      0x017d, 0,      0,      0x2018, 0x2019, 0x201c, 0x201d, 0x2022,
                                 0x2013, 0x2014, 0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0,      0x017e, 0x0178};

// Mac OS Roman at 0x80 to 0xff.
const char16_t macRomanHigh[128] = {
    0x00c4, 0x00c5, 0x00c7, 0x00c9, 0x00d1, 0x00d6, 0x00dc, 0x00e1, 0x00e0, 0x00e2, 0x00e4, 0x00e3, 0x00e5,
    0x00e7, 0x00e9, 0x00e8, 0x00ea, 0x00eb, 0x00ed, 0x00ec, 0x00ee, 0x00ef, 0x00f1, 0x00f3, 0x00f2, 0x00f4,
    0x00f6, 0x00f5, 0x00fa, 0x00f9, 0x00fb, 0x00fc, 0x2020, 0x00b0, 0x00a2, 0x00a3, 0x00a7, 0x2022, 0x00b6,
    0x00df, 0x00ae, 0x00a9, 0x2122, 0x00b4, 0x00a8, 0x2260, 0x00c6, 0x00d8, 0x221e, 0x00b1, 0x2264, 0x2265,
    0x00a5, 0x00b5, 0x2202, 0x2211, 0x220f, 0x03c0, 0x222b, 0x00aa, 0x00ba, 0x2126, 0x00e6, 0x00f8, 0x00bf,
    0x00a1, 0x00ac, 0x221a, 0x0192, 0x2248, 0x2206, 0x00ab, 0x00bb, 0x2026, 0x0020, 0x00c0, 0x00c3, 0x00d5,
    0x0152, 0x0153, 0x2013, 0x2014, 0x201c, 0x201d, 0x2018, 0x2019, 0x00f7, 0x25ca, 0x00ff, 0x0178, 0x2044,
    0x00a4, 0x2039, 0x203a, 0xfb01, 0xfb02, 0x2021, 0x00b7, 0x201a, 0x201e, 0x2030, 0x00c2, 0x00ca, 0x00c1,
    0x00cb, 0x00c8, 0x00cd, 0x00ce, 0x00cf, 0x00cc, 0x00d3, 0x00d4, 0xf8ff, 0x00d2, 0x00da, 0x00db, 0x00d9,
    0x0131, 0x02c6, 0x02dc, 0x00af, 0x02d8, 0x02d9, 0x02da, 0x00b8, 0x02dd, 0x02db, 0x02c7};

// The upper half of StandardEncoding.
const struct {
    unsigned char code;
    const char *name;
} standardHigh[] = {
    {0xa1, "exclamdown"},
    {0xa2, "cent"},
    {0xa3, "sterling"},
    {0xa4, "fraction"},
    {0xa5, "yen"},
    {0xa6, "florin"},
    {0xa7, "section"},
    {0xa8, "currency"},
    {0xa9, "quotesingle"},
    {0xaa, "quotedblleft"},
    {0xab, "guillemotleft"},
    {0xac, "guilsinglleft"},
    {0xad, "guilsinglright"},
    {0xae, "fi"},
    {0xaf, "fl"},
    {0xb1, "endash"},
    {0xb2, "dagger"},
    {0xb3, "daggerdbl"},
    {0xb4, "periodcentered"},
    {0xb6, "paragraph"},
    {0xb7, "bullet"},
    {0xb8, "quotesinglbase"},
    {0xb9, "quotedblbase"},
    {0xba, "quotedblright"},
    {0xbb, "guillemotright"},
    {0xbc, "ellipsis"},
    {0xbd, "perthousand"},
    {0xbf, "questiondown"},
    {0xc1, "grave"},
    {0xc2, "acute"},
    {0xc3, "circumflex"},
    {0xc4, "tilde"},
    {0xc5, "macron"},
    {0xc6, "breve"},
    {0xc7, "dotaccent"},
    {0xc8, "dieresis"},
    {0xca, "ring"},
    {0xcb, "cedilla"},
    {0xcd, "hungarumlaut"},
    {0xce, "ogonek"},
    {0xcf, "caron"},
    {0xd0, "emdash"},
    {0xe1, "AE"},
    {0xe3, "ordfeminine"},
    {0xe8, "Lslash"},
    {0xe9, "Oslash"},
    {0xea, "OE"},
    {0xeb, "ordmasculine"},
    {0xf1, "ae"},
    {0xf5, "dotlessi"},
    {0xf8, "lslash"},
    {0xf9, "oslash"},
    {0xfa, "oe"},
    {0xfb, "germandbls"},
};

struct Tables {
    std::unordered_map<QByteArray, char32_t> unicodeByName;
    std::unordered_map<char32_t, const char *> nameByUnicode;
    const char *standard[256] = {};
    const char *winAnsi[256] = {};
    const char *macRoman[256] = {};
    // Single letters and digits are their own names; these hold them as strings.
    char letters[128][2] = {};

    Tables() {
        for (const GlyphName &g : glyphNames) {
            unicodeByName.emplace(QByteArray(g.name), g.unicode);
            nameByUnicode.emplace(g.unicode, g.name);
        }
        for (int c = 'A'; c <= 'Z'; ++c)
            addLetter(c);
        for (int c = 'a'; c <= 'z'; ++c)
            addLetter(c);
        const auto nameOf = [this](char32_t u) -> const char * {
            const auto it = nameByUnicode.find(u);
            return it == nameByUnicode.end() ? nullptr : it->second;
        };
        for (int c = 0x20; c < 0x7f; ++c) {
            standard[c] = nameOf(static_cast<char32_t>(c));
            winAnsi[c] = standard[c];
            macRoman[c] = standard[c];
        }
        standard[0x27] = "quoteright";
        standard[0x60] = "quoteleft";
        for (const auto &s : standardHigh)
            standard[s.code] = s.name;
        for (int c = 0x80; c < 0xa0; ++c)
            winAnsi[c] = cp1252High[c - 0x80] ? nameOf(cp1252High[c - 0x80]) : "bullet";
        for (int c = 0xa0; c < 0x100; ++c)
            winAnsi[c] = nameOf(static_cast<char32_t>(c));
        winAnsi[0xa0] = "space";
        winAnsi[0xad] = "hyphen";
        winAnsi[0x7f] = "bullet";
        for (int c = 0x80; c < 0x100; ++c)
            macRoman[c] = nameOf(macRomanHigh[c - 0x80]);
        macRoman[0xbd] = "Omega";
    }

    void addLetter(int c) {
        letters[c][0] = static_cast<char>(c);
        letters[c][1] = '\0';
        unicodeByName.emplace(QByteArray(letters[c]), static_cast<char32_t>(c));
        nameByUnicode.emplace(static_cast<char32_t>(c), letters[c]);
    }
};

const Tables &tables() {
    static const Tables t;
    return t;
}

bool parseHex(const char *p, qsizetype n, char32_t *out) {
    char32_t v = 0;
    for (qsizetype i = 0; i < n; ++i) {
        const char c = p[i];
        int d = -1;
        if (c >= '0' && c <= '9')
            d = c - '0';
        else if (c >= 'A' && c <= 'F')
            d = c - 'A' + 10;
        else if (c >= 'a' && c <= 'f')
            d = c - 'a' + 10;
        if (d < 0)
            return false;
        v = (v << 4) | static_cast<char32_t>(d);
    }
    *out = v;
    return true;
}

} // namespace

const char *const *standardEncoding() { return tables().standard; }
const char *const *winAnsiEncoding() { return tables().winAnsi; }
const char *const *macRomanEncoding() { return tables().macRoman; }

char32_t unicodeOfGlyphName(const QByteArray &name) {
    if (name.isEmpty())
        return 0;
    const Tables &t = tables();
    const auto it = t.unicodeByName.find(name);
    if (it != t.unicodeByName.end())
        return it->second;
    // "A.sc", "f_f": the part before the first period, and only the first component of a ligature.
    const qsizetype dot = name.indexOf('.');
    if (dot > 0)
        return unicodeOfGlyphName(name.left(dot));
    char32_t v = 0;
    if (name.startsWith("uni") && name.size() >= 7 && parseHex(name.constData() + 3, 4, &v))
        return v;
    if (name.startsWith("u") && name.size() >= 5 && name.size() <= 7 &&
        parseHex(name.constData() + 1, name.size() - 1, &v))
        return v <= 0x10ffff ? v : 0;
    return 0;
}

} // namespace QtPdfPrivate
