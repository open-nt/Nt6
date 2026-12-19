// MIT License - see LICENSE
#include <qul/private/generated.h>

#include <platforminterface/log.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>

namespace Qul {
namespace Private {

using PlatformInterface::Rgba32;

namespace {

// Writes value with the given number of significant digits, without a trailing zero or point.
std::string formatSignificant(double value, int digits) {
    char buffer[64];
    std::snprintf(buffer, sizeof buffer, "%.*g", digits, value);
    return std::string(buffer);
}

unsigned char toChannel(double value) {
    if (!(value > 0))
        return 0;
    if (value >= 1)
        return 255;
    return static_cast<unsigned char>(std::lround(value * 255.0));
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

struct NamedColor {
    const char *name;
    uint32_t rgb;
};

// The SVG color names that QML knows, sorted for a binary search.
const NamedColor s_namedColors[] = {
    {"aliceblue", 0xf0f8ff},
    {"antiquewhite", 0xfaebd7},
    {"aqua", 0x00ffff},
    {"aquamarine", 0x7fffd4},
    {"azure", 0xf0ffff},
    {"beige", 0xf5f5dc},
    {"bisque", 0xffe4c4},
    {"black", 0x000000},
    {"blanchedalmond", 0xffebcd},
    {"blue", 0x0000ff},
    {"blueviolet", 0x8a2be2},
    {"brown", 0xa52a2a},
    {"burlywood", 0xdeb887},
    {"cadetblue", 0x5f9ea0},
    {"chartreuse", 0x7fff00},
    {"chocolate", 0xd2691e},
    {"coral", 0xff7f50},
    {"cornflowerblue", 0x6495ed},
    {"cornsilk", 0xfff8dc},
    {"crimson", 0xdc143c},
    {"cyan", 0x00ffff},
    {"darkblue", 0x00008b},
    {"darkcyan", 0x008b8b},
    {"darkgoldenrod", 0xb8860b},
    {"darkgray", 0xa9a9a9},
    {"darkgreen", 0x006400},
    {"darkgrey", 0xa9a9a9},
    {"darkkhaki", 0xbdb76b},
    {"darkmagenta", 0x8b008b},
    {"darkolivegreen", 0x556b2f},
    {"darkorange", 0xff8c00},
    {"darkorchid", 0x9932cc},
    {"darkred", 0x8b0000},
    {"darksalmon", 0xe9967a},
    {"darkseagreen", 0x8fbc8f},
    {"darkslateblue", 0x483d8b},
    {"darkslategray", 0x2f4f4f},
    {"darkslategrey", 0x2f4f4f},
    {"darkturquoise", 0x00ced1},
    {"darkviolet", 0x9400d3},
    {"deeppink", 0xff1493},
    {"deepskyblue", 0x00bfff},
    {"dimgray", 0x696969},
    {"dimgrey", 0x696969},
    {"dodgerblue", 0x1e90ff},
    {"firebrick", 0xb22222},
    {"floralwhite", 0xfffaf0},
    {"forestgreen", 0x228b22},
    {"fuchsia", 0xff00ff},
    {"gainsboro", 0xdcdcdc},
    {"ghostwhite", 0xf8f8ff},
    {"gold", 0xffd700},
    {"goldenrod", 0xdaa520},
    {"gray", 0x808080},
    {"green", 0x008000},
    {"greenyellow", 0xadff2f},
    {"grey", 0x808080},
    {"honeydew", 0xf0fff0},
    {"hotpink", 0xff69b4},
    {"indianred", 0xcd5c5c},
    {"indigo", 0x4b0082},
    {"ivory", 0xfffff0},
    {"khaki", 0xf0e68c},
    {"lavender", 0xe6e6fa},
    {"lavenderblush", 0xfff0f5},
    {"lawngreen", 0x7cfc00},
    {"lemonchiffon", 0xfffacd},
    {"lightblue", 0xadd8e6},
    {"lightcoral", 0xf08080},
    {"lightcyan", 0xe0ffff},
    {"lightgoldenrodyellow", 0xfafad2},
    {"lightgray", 0xd3d3d3},
    {"lightgreen", 0x90ee90},
    {"lightgrey", 0xd3d3d3},
    {"lightpink", 0xffb6c1},
    {"lightsalmon", 0xffa07a},
    {"lightseagreen", 0x20b2aa},
    {"lightskyblue", 0x87cefa},
    {"lightslategray", 0x778899},
    {"lightslategrey", 0x778899},
    {"lightsteelblue", 0xb0c4de},
    {"lightyellow", 0xffffe0},
    {"lime", 0x00ff00},
    {"limegreen", 0x32cd32},
    {"linen", 0xfaf0e6},
    {"magenta", 0xff00ff},
    {"maroon", 0x800000},
    {"mediumaquamarine", 0x66cdaa},
    {"mediumblue", 0x0000cd},
    {"mediumorchid", 0xba55d3},
    {"mediumpurple", 0x9370db},
    {"mediumseagreen", 0x3cb371},
    {"mediumslateblue", 0x7b68ee},
    {"mediumspringgreen", 0x00fa9a},
    {"mediumturquoise", 0x48d1cc},
    {"mediumvioletred", 0xc71585},
    {"midnightblue", 0x191970},
    {"mintcream", 0xf5fffa},
    {"mistyrose", 0xffe4e1},
    {"moccasin", 0xffe4b5},
    {"navajowhite", 0xffdead},
    {"navy", 0x000080},
    {"oldlace", 0xfdf5e6},
    {"olive", 0x808000},
    {"olivedrab", 0x6b8e23},
    {"orange", 0xffa500},
    {"orangered", 0xff4500},
    {"orchid", 0xda70d6},
    {"palegoldenrod", 0xeee8aa},
    {"palegreen", 0x98fb98},
    {"paleturquoise", 0xafeeee},
    {"palevioletred", 0xdb7093},
    {"papayawhip", 0xffefd5},
    {"peachpuff", 0xffdab9},
    {"peru", 0xcd853f},
    {"pink", 0xffc0cb},
    {"plum", 0xdda0dd},
    {"powderblue", 0xb0e0e6},
    {"purple", 0x800080},
    {"red", 0xff0000},
    {"rosybrown", 0xbc8f8f},
    {"royalblue", 0x4169e1},
    {"saddlebrown", 0x8b4513},
    {"salmon", 0xfa8072},
    {"sandybrown", 0xf4a460},
    {"seagreen", 0x2e8b57},
    {"seashell", 0xfff5ee},
    {"sienna", 0xa0522d},
    {"silver", 0xc0c0c0},
    {"skyblue", 0x87ceeb},
    {"slateblue", 0x6a5acd},
    {"slategray", 0x708090},
    {"slategrey", 0x708090},
    {"snow", 0xfffafa},
    {"springgreen", 0x00ff7f},
    {"steelblue", 0x4682b4},
    {"tan", 0xd2b48c},
    {"teal", 0x008080},
    {"thistle", 0xd8bfd8},
    {"tomato", 0xff6347},
    {"turquoise", 0x40e0d0},
    {"violet", 0xee82ee},
    {"wheat", 0xf5deb3},
    {"white", 0xffffff},
    {"whitesmoke", 0xf5f5f5},
    {"yellow", 0xffff00},
    {"yellowgreen", 0x9acd32},
};

void toHsl(Rgba32 c, double &h, double &s, double &l) {
    const double r = c.red() / 255.0;
    const double g = c.green() / 255.0;
    const double b = c.blue() / 255.0;
    const double max = std::max(r, std::max(g, b));
    const double min = std::min(r, std::min(g, b));
    l = (max + min) / 2;
    if (max == min) {
        h = 0;
        s = 0;
        return;
    }
    const double d = max - min;
    s = l > 0.5 ? d / (2 - max - min) : d / (max + min);
    if (max == r)
        h = (g - b) / d + (g < b ? 6 : 0);
    else if (max == g)
        h = (b - r) / d + 2;
    else
        h = (r - g) / d + 4;
    h /= 6;
}

double hueToRgb(double p, double q, double t) {
    if (t < 0)
        t += 1;
    if (t > 1)
        t -= 1;
    if (t < 1.0 / 6)
        return p + (q - p) * 6 * t;
    if (t < 0.5)
        return q;
    if (t < 2.0 / 3)
        return p + (q - p) * (2.0 / 3 - t) * 6;
    return p;
}

} // namespace

std::string toString(double value) {
    if (std::isnan(value))
        return "NaN";
    if (std::isinf(value))
        return value > 0 ? "Infinity" : "-Infinity";
    if (value == 0)
        return "0";
    if (std::fabs(value) < 1e15 && value == std::floor(value))
        return formatSignificant(value, 16);
    std::string text = formatSignificant(value, 15);
    if (toNumber(text) != value)
        text = formatSignificant(value, 17);
    return text;
}

std::string toString(int value) { return std::to_string(value); }

std::string toString(bool value) { return value ? "true" : "false"; }

std::string toString(Rgba32 value) {
    static const char digits[] = "0123456789abcdef";
    std::string text = "#";
    auto put = [&](int channel) {
        text += digits[(channel >> 4) & 0xf];
        text += digits[channel & 0xf];
    };
    if (value.alpha() != 255)
        put(value.alpha());
    put(value.red());
    put(value.green());
    put(value.blue());
    return text;
}

std::string toFixed(double value, int digits) {
    if (std::isnan(value))
        return "NaN";
    if (digits < 0)
        digits = 0;
    if (digits > 100)
        digits = 100;
    char buffer[160];
    std::snprintf(buffer, sizeof buffer, "%.*f", digits, value);
    return std::string(buffer);
}

double toNumber(const std::string &value) {
    std::string text = trim(value);
    if (text.empty())
        return 0;
    if (text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
        return parseInt(text.substr(2), 16);
    char *end = nullptr;
    errno = 0;
    const double result = std::strtod(text.c_str(), &end);
    if (end != text.c_str() + text.size())
        return std::numeric_limits<double>::quiet_NaN();
    return result;
}

double parseInt(const std::string &value, int radix) {
    std::string text = trim(value);
    size_t i = 0;
    bool negative = false;
    if (i < text.size() && (text[i] == '+' || text[i] == '-')) {
        negative = text[i] == '-';
        ++i;
    }
    if (radix == 16 && i + 1 < text.size() && text[i] == '0' && (text[i + 1] == 'x' || text[i + 1] == 'X'))
        i += 2;
    double result = 0;
    bool any = false;
    for (; i < text.size(); ++i) {
        const int digit = hexValue(text[i]);
        if (digit < 0 || digit >= radix)
            break;
        result = result * radix + digit;
        any = true;
    }
    if (!any)
        return std::numeric_limits<double>::quiet_NaN();
    return negative ? -result : result;
}

double parseFloat(const std::string &value) {
    const std::string text = trim(value);
    char *end = nullptr;
    const double result = std::strtod(text.c_str(), &end);
    if (end == text.c_str())
        return std::numeric_limits<double>::quiet_NaN();
    return result;
}

int toInt(double value) {
    if (std::isnan(value) || std::isinf(value))
        return 0;
    if (value >= 2147483647.0)
        return 2147483647;
    if (value <= -2147483648.0)
        return -2147483647 - 1;
    return static_cast<int>(value);
}

Rgba32 colorFromString(const std::string &name) {
    if (!name.empty() && name[0] == '#') {
        const std::string hex = name.substr(1);
        for (char c : hex) {
            if (hexValue(c) < 0)
                return Rgba32(0, 0, 0, 0);
        }
        auto at = [&](size_t i) { return static_cast<unsigned int>(hexValue(hex[i])); };
        auto pair = [&](size_t i) { return static_cast<unsigned char>(at(i) * 16 + at(i + 1)); };
        if (hex.size() == 3)
            return Rgba32(static_cast<unsigned char>(at(0) * 17), static_cast<unsigned char>(at(1) * 17),
                          static_cast<unsigned char>(at(2) * 17), 255);
        if (hex.size() == 6)
            return Rgba32(pair(0), pair(2), pair(4), 255);
        if (hex.size() == 8)
            return Rgba32(pair(2), pair(4), pair(6), pair(0));
        return Rgba32(0, 0, 0, 0);
    }
    std::string lower = toLowerCase(name);
    if (lower == "transparent")
        return Rgba32(0, 0, 0, 0);
    const NamedColor *begin = s_namedColors;
    const NamedColor *end = s_namedColors + sizeof s_namedColors / sizeof s_namedColors[0];
    const NamedColor *found = std::lower_bound(begin, end, lower, [](const NamedColor &c, const std::string &key) {
        return std::strcmp(c.name, key.c_str()) < 0;
    });
    if (found == end || lower != found->name)
        return Rgba32(0, 0, 0, 0);
    return Rgba32(static_cast<unsigned char>(found->rgb >> 16), static_cast<unsigned char>(found->rgb >> 8),
                  static_cast<unsigned char>(found->rgb), 255);
}

Rgba32 rgba(double r, double g, double b, double a) {
    return Rgba32(toChannel(r), toChannel(g), toChannel(b), toChannel(a));
}

Rgba32 hsla(double h, double s, double l, double a) {
    if (s == 0)
        return rgba(l, l, l, a);
    const double q = l < 0.5 ? l * (1 + s) : l + s - l * s;
    const double p = 2 * l - q;
    return rgba(hueToRgb(p, q, h + 1.0 / 3), hueToRgb(p, q, h), hueToRgb(p, q, h - 1.0 / 3), a);
}

Rgba32 lighter(Rgba32 color, double factor) {
    if (factor <= 0)
        return color;
    if (factor < 1)
        return darker(color, 1 / factor);
    double h = 0;
    double s = 0;
    double l = 0;
    toHsl(color, h, s, l);
    // Qt scales the value (HSV); scaling the lightness keeps the hue and is close enough for a theme.
    l = std::min(1.0, l * factor);
    return hsla(h, s, l, color.alpha() / 255.0);
}

Rgba32 darker(Rgba32 color, double factor) {
    if (factor <= 0)
        return color;
    if (factor < 1)
        return lighter(color, 1 / factor);
    double h = 0;
    double s = 0;
    double l = 0;
    toHsl(color, h, s, l);
    return hsla(h, s, l / factor, color.alpha() / 255.0);
}

double random() {
    // A xorshift generator: Math.random() needs no quality beyond looking random on a screen.
    static uint32_t state = 2463534242u;
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return static_cast<double>(state) / 4294967296.0;
}

std::string toUpperCase(const std::string &value) {
    std::string result = value;
    for (char &c : result)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return result;
}

std::string toLowerCase(const std::string &value) {
    std::string result = value;
    for (char &c : result)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return result;
}

std::string trim(const std::string &value) {
    size_t begin = 0;
    size_t end = value.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(value[begin])))
        ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(value[end - 1])))
        --end;
    return value.substr(begin, end - begin);
}

std::string substring(const std::string &value, int start, int end) {
    const int size = static_cast<int>(value.size());
    start = std::max(0, std::min(start, size));
    end = std::max(0, std::min(end, size));
    if (start > end)
        std::swap(start, end);
    return value.substr(static_cast<size_t>(start), static_cast<size_t>(end - start));
}

std::string charAt(const std::string &value, int index) {
    if (index < 0 || index >= static_cast<int>(value.size()))
        return std::string();
    return value.substr(static_cast<size_t>(index), 1);
}

int indexOf(const std::string &value, const std::string &search) {
    const size_t found = value.find(search);
    return found == std::string::npos ? -1 : static_cast<int>(found);
}

int length(const std::string &value) {
    int units = 0;
    for (size_t i = 0; i < value.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(value[i]);
        if ((c & 0xc0) == 0x80)
            continue;
        units += (c >= 0xf0) ? 2 : 1;
    }
    return units;
}

void consoleLog(std::initializer_list<std::string> parts) {
    std::string line;
    for (const std::string &part : parts) {
        if (!line.empty())
            line += ' ';
        line += part;
    }
    qul_printf("%s\n", line.c_str());
}

} // namespace Private
} // namespace Qul
