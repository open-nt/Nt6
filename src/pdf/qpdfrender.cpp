// MIT License - see LICENSE
//
// The content stream interpreter of Nt PDF (ISO 32000-2, clauses 8 and 9): paths, colours and colour spaces,
// functions, shadings and patterns, images, text, form XObjects and annotation appearances. It draws with the
// antialiased scanline rasterizer of Nt GUI onto a premultiplied ARGB surface, with soft clipping masks, and it
// collects the characters of a page for text extraction.
#include "qpdfrender_p.h"

#include <QtGui/qimage.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>

namespace QtPdfPrivate {

using QtRasterPrivate::Box;
using QtRasterPrivate::FillRule;
using QtRasterPrivate::LineCap;
using QtRasterPrivate::LineJoin;
using QtRasterPrivate::Mat;
using QtRasterPrivate::Path;
using QtRasterPrivate::Polygons;
using QtRasterPrivate::Pt;
using QtRasterPrivate::Shader;
using QtRasterPrivate::StrokeStyle;
using QtRasterPrivate::Surface;

namespace {

constexpr int MaxNesting = 12;
constexpr double kPi = 3.14159265358979323846;
constexpr qsizetype MaxImagePixels = qsizetype(1) << 26;

int clampInt(double v, int lo, int hi) {
    if (!(v > lo))
        return lo;
    if (v > hi)
        return hi;
    return static_cast<int>(v);
}

std::uint32_t premultiply(double r, double g, double b, double a) {
    const auto c = [](double v) { return static_cast<std::uint32_t>(clampInt(v * 255.0 + 0.5, 0, 255)); };
    const std::uint32_t alpha = c(a);
    const auto p = [&](double v) {
        return static_cast<std::uint32_t>(clampInt(qBound(0.0, v, 1.0) * a * 255.0 + 0.5, 0, 255));
    };
    return (alpha << 24) | (p(r) << 16) | (p(g) << 8) | p(b);
}

// Multiplies the four channels of a premultiplied pixel by factor / 255.
std::uint32_t scalePixel(std::uint32_t p, unsigned factor) {
    if (factor >= 255u)
        return p;
    std::uint32_t rb = (p & 0x00ff00ffu) * factor + 0x00800080u;
    rb = ((rb + ((rb >> 8u) & 0x00ff00ffu)) >> 8u) & 0x00ff00ffu;
    std::uint32_t ag = ((p >> 8u) & 0x00ff00ffu) * factor + 0x00800080u;
    ag = (ag + ((ag >> 8u) & 0x00ff00ffu)) & 0xff00ff00u;
    return rb | ag;
}

void blendPixel(std::uint32_t *dst, std::uint32_t src) {
    const unsigned alpha = src >> 24u;
    if (alpha == 255u) {
        *dst = src;
        return;
    }
    if (src == 0u)
        return;
    *dst = src + scalePixel(*dst, 255u - alpha);
}

// Blend modes (11.3.5).
enum Blend {
    BlendNormal,
    BlendMultiply,
    BlendScreen,
    BlendOverlay,
    BlendDarken,
    BlendLighten,
    BlendColorDodge,
    BlendColorBurn,
    BlendHardLight,
    BlendSoftLight,
    BlendDifference,
    BlendExclusion,
    BlendHue,
    BlendSaturation,
    BlendColor,
    BlendLuminosity
};

int blendModeOf(const Object &o) {
    static const char *const names[] = {"Normal",     "Multiply",   "Screen",    "Overlay",   "Darken",     "Lighten",
                                        "ColorDodge", "ColorBurn",  "HardLight", "SoftLight", "Difference", "Exclusion",
                                        "Hue",        "Saturation", "Color",     "Luminosity"};
    const auto find = [](const QByteArray &name) {
        for (int i = 0; i < static_cast<int>(sizeof names / sizeof names[0]); ++i) {
            if (name == names[i])
                return i;
        }
        return name == "Compatible" ? 0 : -1;
    };
    if (o.isName())
        return std::max(0, find(o.bytes));
    for (const Object &item : o.items()) {
        const int mode = item.isName() ? find(item.bytes) : -1;
        if (mode >= 0)
            return mode;
    }
    return BlendNormal;
}

double separable(int mode, double b, double s) {
    switch (mode) {
    case BlendMultiply:
        return b * s;
    case BlendScreen:
        return b + s - b * s;
    case BlendOverlay:
        return separable(BlendHardLight, s, b);
    case BlendDarken:
        return std::min(b, s);
    case BlendLighten:
        return std::max(b, s);
    case BlendColorDodge:
        return b == 0 ? 0 : (b >= 1 - s ? 1 : b / (1 - s));
    case BlendColorBurn:
        return b == 1 ? 1 : (1 - b >= s ? 0 : 1 - (1 - b) / s);
    case BlendHardLight:
        return s <= 0.5 ? b * 2 * s : separable(BlendScreen, b, 2 * s - 1);
    case BlendSoftLight: {
        if (s <= 0.5)
            return b - (1 - 2 * s) * b * (1 - b);
        const double d = b <= 0.25 ? ((16 * b - 12) * b + 4) * b : std::sqrt(b);
        return b + (2 * s - 1) * (d - b);
    }
    case BlendDifference:
        return std::fabs(b - s);
    case BlendExclusion:
        return b + s - 2 * b * s;
    default:
        return s;
    }
}

double lum(const double *c) { return 0.3 * c[0] + 0.59 * c[1] + 0.11 * c[2]; }

void clipColor(double *c) {
    const double l = lum(c);
    const double n = std::min({c[0], c[1], c[2]});
    const double x = std::max({c[0], c[1], c[2]});
    for (int i = 0; i < 3; ++i) {
        if (n < 0 && l - n > 1e-12)
            c[i] = l + (c[i] - l) * l / (l - n);
        if (x > 1 && x - l > 1e-12)
            c[i] = l + (c[i] - l) * (1 - l) / (x - l);
    }
}

void setLum(double *c, double l) {
    const double d = l - lum(c);
    for (int i = 0; i < 3; ++i)
        c[i] += d;
    clipColor(c);
}

double sat(const double *c) { return std::max({c[0], c[1], c[2]}) - std::min({c[0], c[1], c[2]}); }

void setSat(double *c, double s) {
    int maxI = 0, minI = 0;
    for (int i = 1; i < 3; ++i) {
        if (c[i] > c[maxI])
            maxI = i;
        if (c[i] < c[minI])
            minI = i;
    }
    if (maxI == minI) {
        c[0] = c[1] = c[2] = 0;
        return;
    }
    const int midI = 3 - maxI - minI;
    c[midI] = (c[midI] - c[minI]) * s / (c[maxI] - c[minI]);
    c[maxI] = s;
    c[minI] = 0;
}

// Composites the premultiplied pixel `src` over `dst` with a blend mode other than Normal.
void blendPixelMode(std::uint32_t *dst, std::uint32_t src, int mode) {
    const double as = (src >> 24) / 255.0;
    if (as <= 0)
        return;
    const double ab = (*dst >> 24) / 255.0;
    double cs[3], cb[3], db[3];
    for (int i = 0; i < 3; ++i) {
        const unsigned shift = static_cast<unsigned>(16 - 8 * i);
        cs[i] = ((src >> shift) & 0xffu) / 255.0 / as;
        db[i] = ((*dst >> shift) & 0xffu) / 255.0;
        cb[i] = ab > 0 ? db[i] / ab : 0.0;
    }
    double b[3];
    if (mode < BlendHue) {
        for (int i = 0; i < 3; ++i)
            b[i] = separable(mode, cb[i], cs[i]);
    } else {
        std::copy(cs, cs + 3, b);
        if (mode == BlendHue) {
            setSat(b, sat(cb));
            setLum(b, lum(cb));
        } else if (mode == BlendSaturation) {
            std::copy(cb, cb + 3, b);
            setSat(b, sat(cs));
            setLum(b, lum(cb));
        } else if (mode == BlendColor) {
            setLum(b, lum(cb));
        } else {
            std::copy(cb, cb + 3, b);
            setLum(b, lum(cs));
        }
    }
    const double ao = as + ab * (1 - as);
    std::uint32_t out = static_cast<std::uint32_t>(clampInt(ao * 255.0 + 0.5, 0, 255)) << 24;
    for (int i = 0; i < 3; ++i) {
        const double mixed = (1 - ab) * cs[i] + ab * qBound(0.0, b[i], 1.0);
        const double co = (1 - as) * db[i] + as * mixed;
        out |= static_cast<std::uint32_t>(clampInt(co * 255.0 + 0.5, 0, 255)) << static_cast<unsigned>(16 - 8 * i);
    }
    *dst = out;
}

void blendPixel(std::uint32_t *dst, std::uint32_t src, int mode) {
    if (mode == BlendNormal)
        blendPixel(dst, src);
    else
        blendPixelMode(dst, src, mode);
}

Mat matrixOf(const File &file, const Object &array, Mat fallback = Mat()) {
    const Object a = file.resolve(array);
    if (a.size() < 6)
        return fallback;
    double v[6];
    for (std::size_t i = 0; i < 6; ++i)
        v[i] = file.resolve(a.at(i)).number();
    return Mat{v[0], v[1], v[2], v[3], v[4], v[5]};
}

bool finiteMat(const Mat &m) {
    return std::isfinite(m.a) && std::isfinite(m.b) && std::isfinite(m.c) && std::isfinite(m.d) && std::isfinite(m.e) &&
           std::isfinite(m.f);
}

std::vector<double> numbers(const File &file, const Object &array) {
    std::vector<double> out;
    const Object a = file.resolve(array);
    for (const Object &item : a.items())
        out.push_back(file.resolve(item).number());
    return out;
}

// ---------------------------------------------------------------------------------------------------------------
// Functions (7.10)

class Function {
public:
    static std::shared_ptr<Function> load(const File &file, const Object &ref, int depth = 0);
    void eval(const double *in, int nin, double *out, int nout) const;
    int outputs() const { return m_outputs; }

private:
    struct PsOp {
        int op = 0; // 0: number; otherwise an operator
        double value = 0.0;
        int ifBlock = -1;
        int elseBlock = -1;
    };
    bool parsePostScript(const QByteArray &code);
    int parseBlock(Lexer &lexer, int depth);
    bool runBlock(int block, std::vector<double> &stack, int depth) const;

    int m_type = -1;
    int m_outputs = 1;
    std::vector<double> m_domain;
    std::vector<double> m_range;
    // Type 0
    std::vector<int> m_size;
    std::vector<double> m_encode;
    std::vector<double> m_decode;
    std::vector<double> m_samples; // 0 to 1
    // Type 2
    std::vector<double> m_c0;
    std::vector<double> m_c1;
    double m_n = 1.0;
    // Type 3
    std::vector<std::shared_ptr<Function>> m_functions;
    std::vector<double> m_bounds;
    // Type 4
    std::vector<std::vector<PsOp>> m_blocks;
};

enum PsOperator {
    PsAbs = 1,
    PsAdd,
    PsAtan,
    PsCeiling,
    PsCos,
    PsCvi,
    PsCvr,
    PsDiv,
    PsExp,
    PsFloor,
    PsIdiv,
    PsLn,
    PsLog,
    PsMod,
    PsMul,
    PsNeg,
    PsRound,
    PsSin,
    PsSqrt,
    PsSub,
    PsTruncate,
    PsAnd,
    PsBitshift,
    PsEq,
    PsFalse,
    PsGe,
    PsGt,
    PsLe,
    PsLt,
    PsNe,
    PsNot,
    PsOr,
    PsTrue,
    PsXor,
    PsIf,
    PsIfelse,
    PsCopy,
    PsDup,
    PsExch,
    PsIndex,
    PsPop,
    PsRoll
};

int psOperator(const QByteArray &w) {
    static const char *const names[] = {
        "abs",      "add", "atan",   "ceiling", "cos", "cvi",   "cvr",   "div",  "exp", "floor",    "idiv",
        "ln",       "log", "mod",    "mul",     "neg", "round", "sin",   "sqrt", "sub", "truncate", "and",
        "bitshift", "eq",  "false",  "ge",      "gt",  "le",    "lt",    "ne",   "not", "or",       "true",
        "xor",      "if",  "ifelse", "copy",    "dup", "exch",  "index", "pop",  "roll"};
    for (int i = 0; i < static_cast<int>(sizeof names / sizeof names[0]); ++i) {
        if (w == names[i])
            return i + 1;
    }
    return -1;
}

std::shared_ptr<Function> Function::load(const File &file, const Object &ref, int depth) {
    const Object o = file.resolve(ref);
    if (!o.isDict() || depth > 8)
        return nullptr;
    auto f = std::make_shared<Function>();
    f->m_type = file.get(o, "FunctionType").toInt(-1);
    f->m_domain = numbers(file, o["Domain"]);
    f->m_range = numbers(file, o["Range"]);
    if (f->m_domain.size() < 2)
        f->m_domain = {0.0, 1.0};
    if (!f->m_range.empty())
        f->m_outputs = static_cast<int>(f->m_range.size() / 2);
    switch (f->m_type) {
    case 0: {
        if (!o.isStream())
            return nullptr;
        for (double s : numbers(file, o["Size"]))
            f->m_size.push_back(std::max(1, static_cast<int>(s)));
        const int inputs = static_cast<int>(f->m_domain.size() / 2);
        if (static_cast<int>(f->m_size.size()) < inputs || f->m_outputs < 1)
            return nullptr;
        const int bps = file.get(o, "BitsPerSample").toInt(8);
        f->m_encode = numbers(file, o["Encode"]);
        if (f->m_encode.size() < 2 * static_cast<std::size_t>(inputs)) {
            f->m_encode.clear();
            for (int i = 0; i < inputs; ++i) {
                f->m_encode.push_back(0);
                f->m_encode.push_back(f->m_size[static_cast<std::size_t>(i)] - 1);
            }
        }
        f->m_decode = numbers(file, o["Decode"]);
        if (f->m_decode.size() < f->m_range.size())
            f->m_decode = f->m_range;
        qsizetype count = f->m_outputs;
        for (int i = 0; i < inputs; ++i) {
            count *= f->m_size[static_cast<std::size_t>(i)];
            if (count > (qsizetype(1) << 24))
                return nullptr;
        }
        const QByteArray data = file.streamData(o);
        const auto *u = reinterpret_cast<const unsigned char *>(data.constData());
        const double maxValue = std::pow(2.0, bps) - 1.0;
        f->m_samples.resize(static_cast<std::size_t>(count));
        qint64 bitPos = 0;
        for (qsizetype i = 0; i < count; ++i) {
            quint64 v = 0;
            for (int b = 0; b < bps; ++b, ++bitPos) {
                const qint64 byte = bitPos >> 3;
                const int bit = (byte < data.size()) ? (u[byte] >> (7 - (bitPos & 7))) & 1 : 0;
                v = (v << 1) | static_cast<quint64>(bit);
            }
            f->m_samples[static_cast<std::size_t>(i)] = static_cast<double>(v) / maxValue;
        }
        break;
    }
    case 2:
        f->m_c0 = numbers(file, o["C0"]);
        f->m_c1 = numbers(file, o["C1"]);
        if (f->m_c0.empty())
            f->m_c0 = {0.0};
        if (f->m_c1.empty())
            f->m_c1 = {1.0};
        f->m_n = file.get(o, "N").number(1.0);
        f->m_outputs = static_cast<int>(std::min(f->m_c0.size(), f->m_c1.size()));
        break;
    case 3: {
        const Object fns = file.get(o, "Functions");
        for (const Object &item : fns.items()) {
            auto sub = load(file, item, depth + 1);
            if (!sub)
                return nullptr;
            f->m_functions.push_back(sub);
        }
        if (f->m_functions.empty())
            return nullptr;
        f->m_bounds = numbers(file, o["Bounds"]);
        f->m_encode = numbers(file, o["Encode"]);
        f->m_outputs = f->m_functions.front()->outputs();
        break;
    }
    case 4:
        if (!o.isStream() || !f->parsePostScript(file.streamData(o)))
            return nullptr;
        break;
    default:
        return nullptr;
    }
    return f;
}

bool Function::parsePostScript(const QByteArray &code) {
    Lexer lexer(code.constData(), code.size());
    Object first;
    if (!lexer.read(&first, false) || !first.isKeyword("{"))
        return false;
    return parseBlock(lexer, 0) == 0;
}

int Function::parseBlock(Lexer &lexer, int depth) {
    if (depth > 32)
        return -1;
    const int index = static_cast<int>(m_blocks.size());
    m_blocks.emplace_back();
    std::vector<int> pending;
    Object o;
    while (lexer.read(&o, false)) {
        if (o.isNumber()) {
            PsOp op;
            op.value = o.number();
            m_blocks[static_cast<std::size_t>(index)].push_back(op);
        } else if (o.isKeyword("{")) {
            const int block = parseBlock(lexer, depth + 1);
            if (block < 0)
                return -1;
            pending.push_back(block);
        } else if (o.isKeyword("}")) {
            return index;
        } else if (o.type == Object::Keyword || o.type == Object::Bool) {
            PsOp op;
            op.op = o.type == Object::Bool ? (o.boolean ? PsTrue : PsFalse) : psOperator(o.bytes);
            if (op.op < 0)
                return -1;
            if (op.op == PsIf && !pending.empty()) {
                op.ifBlock = pending.back();
                pending.clear();
            } else if (op.op == PsIfelse && pending.size() >= 2) {
                op.ifBlock = pending[pending.size() - 2];
                op.elseBlock = pending.back();
                pending.clear();
            }
            m_blocks[static_cast<std::size_t>(index)].push_back(op);
        }
    }
    return index;
}

bool Function::runBlock(int block, std::vector<double> &s, int depth) const {
    if (depth > 64 || block < 0 || block >= static_cast<int>(m_blocks.size()))
        return false;
    const auto pop = [&s]() {
        if (s.empty())
            return 0.0;
        const double v = s.back();
        s.pop_back();
        return v;
    };
    for (const PsOp &op : m_blocks[static_cast<std::size_t>(block)]) {
        if (s.size() > 1000)
            return false;
        if (op.op == 0) {
            s.push_back(op.value);
            continue;
        }
        double b = 0.0;
        double a = 0.0;
        switch (op.op) {
        case PsAbs:
            s.push_back(std::fabs(pop()));
            break;
        case PsAdd:
            b = pop();
            a = pop();
            s.push_back(a + b);
            break;
        case PsAtan: {
            b = pop();
            a = pop();
            double deg = std::atan2(a, b) * 180.0 / kPi;
            if (deg < 0)
                deg += 360.0;
            s.push_back(deg);
            break;
        }
        case PsCeiling:
            s.push_back(std::ceil(pop()));
            break;
        case PsCos:
            s.push_back(std::cos(pop() * kPi / 180.0));
            break;
        case PsCvi:
            s.push_back(std::trunc(pop()));
            break;
        case PsCvr:
            break;
        case PsDiv:
            b = pop();
            a = pop();
            s.push_back(b != 0.0 ? a / b : 0.0);
            break;
        case PsExp:
            b = pop();
            a = pop();
            s.push_back(std::pow(a, b));
            break;
        case PsFloor:
            s.push_back(std::floor(pop()));
            break;
        case PsIdiv: {
            const auto bi = static_cast<qint64>(pop());
            const auto ai = static_cast<qint64>(pop());
            const qint64 quotient = bi != 0 ? ai / bi : 0;
            s.push_back(static_cast<double>(quotient));
            break;
        }
        case PsLn:
            s.push_back(std::log(std::max(1e-300, pop())));
            break;
        case PsLog:
            s.push_back(std::log10(std::max(1e-300, pop())));
            break;
        case PsMod: {
            const auto bi = static_cast<qint64>(pop());
            const auto ai = static_cast<qint64>(pop());
            s.push_back(bi != 0 ? static_cast<double>(ai % bi) : 0.0);
            break;
        }
        case PsMul:
            b = pop();
            a = pop();
            s.push_back(a * b);
            break;
        case PsNeg:
            s.push_back(-pop());
            break;
        case PsRound:
            s.push_back(std::floor(pop() + 0.5));
            break;
        case PsSin:
            s.push_back(std::sin(pop() * kPi / 180.0));
            break;
        case PsSqrt:
            s.push_back(std::sqrt(std::max(0.0, pop())));
            break;
        case PsSub:
            b = pop();
            a = pop();
            s.push_back(a - b);
            break;
        case PsTruncate:
            s.push_back(std::trunc(pop()));
            break;
        case PsAnd: {
            const auto bi = static_cast<qint64>(pop());
            const auto ai = static_cast<qint64>(pop());
            s.push_back(static_cast<double>(ai & bi));
            break;
        }
        case PsOr: {
            const auto bi = static_cast<qint64>(pop());
            const auto ai = static_cast<qint64>(pop());
            s.push_back(static_cast<double>(ai | bi));
            break;
        }
        case PsXor: {
            const auto bi = static_cast<qint64>(pop());
            const auto ai = static_cast<qint64>(pop());
            s.push_back(static_cast<double>(ai ^ bi));
            break;
        }
        case PsBitshift: {
            const auto shift = static_cast<int>(pop());
            const auto v = static_cast<qint64>(pop());
            if (shift >= 0 && shift < 63)
                s.push_back(static_cast<double>(v << shift));
            else if (shift < 0 && shift > -63)
                s.push_back(static_cast<double>(v >> -shift));
            else
                s.push_back(0.0);
            break;
        }
        case PsNot: {
            const double v = pop();
            s.push_back(v == 0.0 ? 1.0 : (v == 1.0 ? 0.0 : static_cast<double>(~static_cast<qint64>(v))));
            break;
        }
        case PsEq:
            b = pop();
            a = pop();
            s.push_back(a == b ? 1.0 : 0.0);
            break;
        case PsNe:
            b = pop();
            a = pop();
            s.push_back(a != b ? 1.0 : 0.0);
            break;
        case PsGe:
            b = pop();
            a = pop();
            s.push_back(a >= b ? 1.0 : 0.0);
            break;
        case PsGt:
            b = pop();
            a = pop();
            s.push_back(a > b ? 1.0 : 0.0);
            break;
        case PsLe:
            b = pop();
            a = pop();
            s.push_back(a <= b ? 1.0 : 0.0);
            break;
        case PsLt:
            b = pop();
            a = pop();
            s.push_back(a < b ? 1.0 : 0.0);
            break;
        case PsTrue:
            s.push_back(1.0);
            break;
        case PsFalse:
            s.push_back(0.0);
            break;
        case PsIf:
            if (pop() != 0.0 && !runBlock(op.ifBlock, s, depth + 1))
                return false;
            break;
        case PsIfelse:
            if (!runBlock(pop() != 0.0 ? op.ifBlock : op.elseBlock, s, depth + 1))
                return false;
            break;
        case PsCopy: {
            const int n = static_cast<int>(pop());
            if (n < 0 || n > static_cast<int>(s.size()))
                return false;
            const std::size_t start = s.size() - static_cast<std::size_t>(n);
            for (std::size_t i = 0; i < static_cast<std::size_t>(n); ++i)
                s.push_back(s[start + i]);
            break;
        }
        case PsDup:
            if (!s.empty())
                s.push_back(s.back());
            break;
        case PsExch:
            if (s.size() >= 2)
                std::swap(s[s.size() - 1], s[s.size() - 2]);
            break;
        case PsIndex: {
            const int n = static_cast<int>(pop());
            if (n < 0 || n >= static_cast<int>(s.size()))
                return false;
            s.push_back(s[s.size() - 1 - static_cast<std::size_t>(n)]);
            break;
        }
        case PsPop:
            pop();
            break;
        case PsRoll: {
            int j = static_cast<int>(pop());
            const int n = static_cast<int>(pop());
            if (n <= 0 || n > static_cast<int>(s.size()))
                break;
            j %= n;
            if (j < 0)
                j += n;
            std::rotate(s.end() - n, s.end() - j, s.end());
            break;
        }
        default:
            return false;
        }
    }
    return true;
}

void Function::eval(const double *in, int nin, double *out, int nout) const {
    double x = nin > 0 ? in[0] : 0.0;
    const auto clampDomain = [this](double v, int i) {
        const auto lo = 2 * static_cast<std::size_t>(i);
        if (lo + 1 >= m_domain.size())
            return v;
        return qBound(m_domain[lo], v, m_domain[lo + 1]);
    };
    x = clampDomain(x, 0);
    std::vector<double> result;
    switch (m_type) {
    case 0: {
        const int inputs = static_cast<int>(m_domain.size() / 2);
        // Linear interpolation along the first input; the others take the nearest sample.
        std::size_t offset = 0;
        std::size_t stride = static_cast<std::size_t>(m_outputs);
        double frac = 0.0;
        std::size_t next = 0;
        for (int i = 0; i < inputs; ++i) {
            const double xi = clampDomain(i < nin ? in[i] : 0.0, i);
            const auto ui = static_cast<std::size_t>(i);
            const double d0 = m_domain[2 * ui], d1 = m_domain[2 * ui + 1];
            const double e =
                m_encode[2 * ui] + (d1 != d0 ? (xi - d0) / (d1 - d0) : 0.0) * (m_encode[2 * ui + 1] - m_encode[2 * ui]);
            const double clamped = qBound(0.0, e, static_cast<double>(m_size[ui] - 1));
            const auto index = static_cast<std::size_t>(i == 0 ? std::floor(clamped) : std::floor(clamped + 0.5));
            if (i == 0) {
                frac = clamped - static_cast<double>(index);
                next = index + 1 < static_cast<std::size_t>(m_size[0]) ? stride : 0;
            }
            offset += index * stride;
            stride *= static_cast<std::size_t>(m_size[ui]);
        }
        for (int j = 0; j < m_outputs; ++j) {
            const auto uj = static_cast<std::size_t>(j);
            const std::size_t at = offset + uj;
            double v = at < m_samples.size() ? m_samples[at] : 0.0;
            if (frac > 0.0 && at + next < m_samples.size())
                v += frac * (m_samples[at + next] - v);
            const double lo = m_decode.size() > 2 * uj + 1 ? m_decode[2 * uj] : 0.0;
            const double hi = m_decode.size() > 2 * uj + 1 ? m_decode[2 * uj + 1] : 1.0;
            result.push_back(lo + v * (hi - lo));
        }
        break;
    }
    case 2: {
        const double p = (m_n == 1.0) ? x : std::pow(std::max(0.0, x), m_n);
        for (std::size_t j = 0; j < static_cast<std::size_t>(m_outputs); ++j)
            result.push_back(m_c0[j] + p * (m_c1[j] - m_c0[j]));
        break;
    }
    case 3: {
        std::size_t k = 0;
        while (k < m_bounds.size() && x >= m_bounds[k])
            ++k;
        k = std::min(k, m_functions.size() - 1);
        const double lo = k == 0 ? m_domain[0] : m_bounds[k - 1];
        const double hi = k < m_bounds.size() ? m_bounds[k] : m_domain[1];
        const double e0 = m_encode.size() > 2 * k + 1 ? m_encode[2 * k] : 0.0;
        const double e1 = m_encode.size() > 2 * k + 1 ? m_encode[2 * k + 1] : 1.0;
        const double t = e0 + (hi != lo ? (x - lo) / (hi - lo) : 0.0) * (e1 - e0);
        result.resize(static_cast<std::size_t>(m_outputs));
        m_functions[k]->eval(&t, 1, result.data(), m_outputs);
        break;
    }
    case 4: {
        std::vector<double> stack;
        stack.reserve(static_cast<std::size_t>(std::max(0, nin)));
        for (int i = 0; i < nin; ++i)
            stack.push_back(clampDomain(in[i], i));
        runBlock(0, stack, 0);
        const auto outputs = static_cast<std::size_t>(m_outputs);
        if (stack.size() >= outputs)
            result.assign(stack.end() - static_cast<std::ptrdiff_t>(outputs), stack.end());
        else
            result.assign(outputs, 0.0);
        break;
    }
    default:
        break;
    }
    for (int j = 0; j < nout; ++j) {
        const auto uj = static_cast<std::size_t>(j);
        double v = uj < result.size() ? result[uj] : 0.0;
        if (m_range.size() > 2 * uj + 1)
            v = qBound(m_range[2 * uj], v, m_range[2 * uj + 1]);
        out[j] = v;
    }
}

// One function with several outputs, or one function per output.
struct Functions {
    std::vector<std::shared_ptr<Function>> list;

    bool load(const File &file, const Object &ref) {
        list.clear();
        const Object o = file.resolve(ref);
        if (o.isArray()) {
            for (const Object &item : o.items()) {
                auto f = Function::load(file, item);
                if (!f)
                    return false;
                list.push_back(f);
            }
        } else if (auto f = Function::load(file, o)) {
            list.push_back(f);
        }
        return !list.empty();
    }
    bool isEmpty() const { return list.empty(); }
    void eval(const double *in, int nin, double *out, int nout) const {
        if (list.size() == 1) {
            list[0]->eval(in, nin, out, nout);
            return;
        }
        for (int j = 0; j < nout; ++j) {
            if (static_cast<std::size_t>(j) < list.size())
                list[static_cast<std::size_t>(j)]->eval(in, nin, out + j, 1);
            else
                out[j] = 0.0;
        }
    }
};

// ---------------------------------------------------------------------------------------------------------------
// Colour spaces (8.6)

// DeviceCMYK to RGB: a polynomial of degree four in c, m, y and k, fitted to the colours that PDFium, the renderer of
// Qt PDF, shows for a grid of CMYK values, so that CMYK artwork looks the same as in Qt.
struct CmykTerm {
    int c, m, y, k;
    double rgb[3];
};

const CmykTerm cmykTerms[] = {
    {0, 0, 0, 0, {0.995979, 0.999548, 1.00017}},        {0, 0, 0, 1, {-1.02762, -1.05952, -1.0542}},
    {0, 0, 0, 2, {0.450821, 0.754614, 0.894932}},       {0, 0, 0, 3, {0.0733878, -0.447095, -0.746886}},
    {0, 0, 0, 4, {-0.352928, -0.133, 0.023151}},        {0, 0, 1, 0, {0.0965247, -0.0480332, -0.843467}},
    {0, 0, 1, 1, {-0.0829358, -0.025784, 1.2155}},      {0, 0, 1, 2, {-0.0188494, 0.0998719, -1.62174}},
    {0, 0, 1, 3, {-0.0184729, -0.0356215, 0.9662}},     {0, 0, 2, 0, {-0.169354, -0.0064379, 0.369534}},
    {0, 0, 2, 1, {0.0988699, -0.00935508, -0.343306}},  {0, 0, 2, 2, {-0.00342805, 0.00820187, 0.409507}},
    {0, 0, 3, 0, {0.149322, 0.0112665, -0.693216}},     {0, 0, 3, 1, {-0.0397696, -0.00812084, 0.17142}},
    {0, 0, 4, 0, {-0.049448, 0.00453262, 0.227755}},    {0, 1, 0, 0, {-0.0564229, -0.911057, -0.502824}},
    {0, 1, 0, 1, {0.0202056, 1.51698, 0.624995}},       {0, 1, 0, 2, {0.16324, -1.95099, -0.616571}},
    {0, 1, 0, 3, {-0.162759, 1.01246, 0.316794}},       {0, 1, 1, 0, {-0.0996672, 0.0206527, 0.45189}},
    {0, 1, 1, 1, {0.0461463, 0.102437, -0.561849}},     {0, 1, 1, 2, {0.0362755, -0.0876659, 0.289931}},
    {0, 1, 2, 0, {0.0346669, 0.000432891, 0.0495006}},  {0, 1, 2, 1, {-0.0233824, 0.0409719, -0.126063}},
    {0, 1, 3, 0, {-0.000773414, -0.0268747, 0.117253}}, {0, 2, 0, 0, {-0.0644732, 0.470499, 0.0511187}},
    {0, 2, 0, 1, {0.0780358, -1.00211, -0.0975347}},    {0, 2, 0, 2, {-0.0621667, 0.745764, 0.112127}},
    {0, 2, 1, 0, {0.0513583, 0.0537038, -0.0809876}},   {0, 2, 1, 1, {0.0203939, -0.154857, 0.0440248}},
    {0, 2, 2, 0, {0.0104502, 0.00560766, -0.00665775}}, {0, 3, 0, 0, {0.0730455, -0.391936, -0.00988225}},
    {0, 3, 0, 1, {-0.0111505, 0.514988, -0.00150231}},  {0, 3, 1, 0, {-0.0124163, 0.0494234, 0.00265965}},
    {0, 4, 0, 0, {-0.0178159, -0.117861, 0.00578455}},  {1, 0, 0, 0, {-1.07879, -0.411962, -0.0650107}},
    {1, 0, 0, 1, {1.57409, 0.454942, -0.0337867}},      {1, 0, 0, 2, {-1.85125, -0.273602, 0.229926}},
    {1, 0, 0, 3, {0.978672, 0.152855, -0.101033}},      {1, 0, 1, 0, {0.22083, 0.0344492, 0.123602}},
    {1, 0, 1, 1, {-0.23718, 0.0406394, -0.0353572}},    {1, 0, 1, 2, {0.0948631, -0.0486444, -0.175843}},
    {1, 0, 2, 0, {-0.0341477, -0.0172373, 0.264056}},   {1, 0, 2, 1, {-0.0104888, -0.010903, -0.271814}},
    {1, 0, 3, 0, {-0.0148868, 0.00471838, 0.11508}},    {1, 1, 0, 0, {0.542289, 0.365391, 0.0396238}},
    {1, 1, 0, 1, {-0.316118, -0.34163, 0.00303303}},    {1, 1, 0, 2, {0.0856695, 0.170208, -0.0463405}},
    {1, 1, 1, 0, {-0.203755, -0.00263894, -0.166994}},  {1, 1, 1, 1, {-0.0145085, 0.0623993, 0.240541}},
    {1, 1, 2, 0, {-0.0360985, -0.00555749, -0.20738}},  {1, 2, 0, 0, {-0.501672, -0.051155, 0.0495346}},
    {1, 2, 0, 1, {-0.0589175, -0.360265, -0.0433487}},  {1, 2, 1, 0, {-0.0936221, -0.0487233, 0.0236298}},
    {1, 3, 0, 0, {-0.0441152, 0.293664, -0.000965376}}, {2, 0, 0, 0, {0.149256, 0.110031, 0.00216762}},
    {2, 0, 0, 1, {-0.285611, -0.086862, 0.0139338}},    {2, 0, 0, 2, {0.526858, -0.0156798, -0.0125395}},
    {2, 0, 1, 0, {0.103916, -0.00967555, -0.134591}},   {2, 0, 1, 1, {0.12607, -0.00546145, 0.18181}},
    {2, 0, 2, 0, {0.0786515, 0.0133903, -0.0891896}},   {2, 1, 0, 0, {0.89045, -0.0867926, 0.0509436}},
    {2, 1, 0, 1, {-0.111664, 0.183282, -0.0404568}},    {2, 1, 1, 0, {0.338257, -0.00536434, 0.0889794}},
    {2, 2, 0, 0, {0.727676, -0.0670476, -0.014609}},    {3, 0, 0, 0, {-1.19801, -0.0252405, 0.010886}},
    {3, 0, 0, 1, {0.100555, -0.00786489, -0.0273783}},  {3, 0, 1, 0, {-0.33111, -0.00494929, 0.0209628}},
    {3, 1, 0, 0, {-1.28741, -0.0069802, -0.029718}},    {4, 0, 0, 0, {1.03984, 0.0189587, 0.00514254}},
};

void cmykToRgb(const double *cmyk, double *rgb) {
    double powers[4][5];
    for (int i = 0; i < 4; ++i) {
        const double v = qBound(0.0, cmyk[i], 1.0);
        powers[i][0] = 1.0;
        for (int e = 1; e < 5; ++e)
            powers[i][e] = powers[i][e - 1] * v;
    }
    rgb[0] = rgb[1] = rgb[2] = 0.0;
    for (const CmykTerm &t : cmykTerms) {
        const double f = powers[0][t.c] * powers[1][t.m] * powers[2][t.y] * powers[3][t.k];
        for (int j = 0; j < 3; ++j)
            rgb[j] += f * t.rgb[j];
    }
    for (int j = 0; j < 3; ++j)
        rgb[j] = qBound(0.0, rgb[j], 1.0);
}

struct ColorSpace {
    enum Kind { Gray, RGB, CMYK, Lab, Indexed, Pattern, Separation };
    Kind kind = Gray;
    int n = 1;
    std::shared_ptr<ColorSpace> base;
    QByteArray lookup;
    int hival = 0;
    Functions tint;
    bool none = false; // a Separation of None paints nothing
    double white[3] = {0.9505, 1.0, 1.089};
    double range[4] = {-100, 100, -100, 100};

    void toRgb(const double *c, double *rgb, int depth = 0) const {
        switch (kind) {
        case Gray:
            rgb[0] = rgb[1] = rgb[2] = qBound(0.0, c[0], 1.0);
            return;
        case RGB:
            for (int i = 0; i < 3; ++i)
                rgb[i] = qBound(0.0, c[i], 1.0);
            return;
        case CMYK:
            cmykToRgb(c, rgb);
            return;
        case Lab: {
            const double l = c[0];
            const double fy = (l + 16.0) / 116.0;
            const double fx = fy + c[1] / 500.0;
            const double fz = fy - c[2] / 200.0;
            const auto g = [](double t) { return t > 6.0 / 29.0 ? t * t * t : 3.0 * 36.0 / 841.0 * (t - 4.0 / 29.0); };
            const double x = white[0] * g(fx), y = white[1] * g(fy), z = white[2] * g(fz);
            const double lin[3] = {3.2406 * x - 1.5372 * y - 0.4986 * z, -0.9689 * x + 1.8758 * y + 0.0415 * z,
                                   0.0557 * x - 0.2040 * y + 1.0570 * z};
            for (int i = 0; i < 3; ++i) {
                const double v = qBound(0.0, lin[i], 1.0);
                rgb[i] = v <= 0.0031308 ? 12.92 * v : 1.055 * std::pow(v, 1.0 / 2.4) - 0.055;
            }
            return;
        }
        case Indexed: {
            if (!base || depth > 4) {
                rgb[0] = rgb[1] = rgb[2] = 0.0;
                return;
            }
            const int index = qBound(0, static_cast<int>(std::lround(c[0])), hival);
            double comps[32] = {};
            for (int i = 0; i < base->n && i < 32; ++i) {
                const qsizetype at = static_cast<qsizetype>(index) * base->n + i;
                comps[i] = at < lookup.size() ? static_cast<unsigned char>(lookup.at(at)) / 255.0 : 0.0;
            }
            if (base->kind == Lab) {
                comps[0] *= 100.0;
                comps[1] = base->range[0] + comps[1] * (base->range[1] - base->range[0]);
                comps[2] = base->range[2] + comps[2] * (base->range[3] - base->range[2]);
            }
            base->toRgb(comps, rgb, depth + 1);
            return;
        }
        case Separation: {
            if (!base || tint.isEmpty() || depth > 4) {
                // Without an alternate, show the tint as a shade of grey.
                const double v = 1.0 - qBound(0.0, c[0], 1.0);
                rgb[0] = rgb[1] = rgb[2] = v;
                return;
            }
            double comps[32] = {};
            tint.eval(c, n, comps, std::min(base->n, 32));
            base->toRgb(comps, rgb, depth + 1);
            return;
        }
        case Pattern:
            if (base) {
                base->toRgb(c, rgb, depth + 1);
                return;
            }
            rgb[0] = rgb[1] = rgb[2] = 0.0;
            return;
        }
    }

    void initial(double *c) const {
        for (int i = 0; i < 32; ++i)
            c[i] = 0.0;
        if (kind == CMYK)
            c[3] = 1.0;
        if (kind == Separation)
            for (int i = 0; i < n && i < 32; ++i)
                c[i] = 1.0;
    }
};

std::shared_ptr<ColorSpace> deviceSpace(ColorSpace::Kind kind) {
    auto cs = std::make_shared<ColorSpace>();
    cs->kind = kind;
    cs->n = kind == ColorSpace::RGB ? 3 : (kind == ColorSpace::CMYK ? 4 : 1);
    return cs;
}

std::shared_ptr<ColorSpace> loadColorSpace(const File &file, const Object &ref, const Object &resources,
                                           int depth = 0) {
    Object o = file.resolve(ref);
    if (depth > 8)
        return deviceSpace(ColorSpace::Gray);
    if (o.isName()) {
        const QByteArray &name = o.bytes;
        if (name == "DeviceGray" || name == "G" || name == "CalGray")
            return deviceSpace(ColorSpace::Gray);
        if (name == "DeviceRGB" || name == "RGB" || name == "CalRGB")
            return deviceSpace(ColorSpace::RGB);
        if (name == "DeviceCMYK" || name == "CMYK")
            return deviceSpace(ColorSpace::CMYK);
        if (name == "Pattern") {
            auto cs = std::make_shared<ColorSpace>();
            cs->kind = ColorSpace::Pattern;
            cs->n = 0;
            return cs;
        }
        const Object named = file.get(file.get(resources, "ColorSpace"), name.constData());
        if (!named.isNull())
            return loadColorSpace(file, named, resources, depth + 1);
        return nullptr;
    }
    if (!o.isArray() || o.size() == 0)
        return nullptr;
    const QByteArray family = file.resolve(o.at(0)).bytes;
    if (family == "DeviceGray" || family == "CalGray" || family == "G")
        return deviceSpace(ColorSpace::Gray);
    if (family == "DeviceRGB" || family == "CalRGB" || family == "RGB")
        return deviceSpace(ColorSpace::RGB);
    if (family == "DeviceCMYK" || family == "CMYK")
        return deviceSpace(ColorSpace::CMYK);
    if (family == "ICCBased") {
        const Object stream = file.resolve(o.at(1));
        const Object alternate = file.get(stream, "Alternate");
        if (!alternate.isNull()) {
            auto alt = loadColorSpace(file, alternate, resources, depth + 1);
            if (alt)
                return alt;
        }
        const int n = file.get(stream, "N").toInt(3);
        return deviceSpace(n == 1 ? ColorSpace::Gray : (n == 4 ? ColorSpace::CMYK : ColorSpace::RGB));
    }
    if (family == "Lab") {
        auto cs = std::make_shared<ColorSpace>();
        cs->kind = ColorSpace::Lab;
        cs->n = 3;
        const Object params = file.resolve(o.at(1));
        const std::vector<double> white = numbers(file, params["WhitePoint"]);
        if (white.size() >= 3)
            std::copy(white.begin(), white.begin() + 3, cs->white);
        const std::vector<double> range = numbers(file, params["Range"]);
        if (range.size() >= 4)
            std::copy(range.begin(), range.begin() + 4, cs->range);
        return cs;
    }
    if (family == "Indexed" || family == "I") {
        auto cs = std::make_shared<ColorSpace>();
        cs->kind = ColorSpace::Indexed;
        cs->base = loadColorSpace(file, o.at(1), resources, depth + 1);
        if (!cs->base)
            cs->base = deviceSpace(ColorSpace::RGB);
        cs->hival = qBound(0, file.resolve(o.at(2)).toInt(), 255);
        const Object lookup = file.resolve(o.at(3));
        cs->lookup = lookup.isStream() ? file.streamData(lookup) : lookup.bytes;
        return cs;
    }
    if (family == "Separation" || family == "DeviceN") {
        auto cs = std::make_shared<ColorSpace>();
        cs->kind = ColorSpace::Separation;
        const Object names = file.resolve(o.at(1));
        cs->n = family == "Separation" ? 1 : static_cast<int>(qBound<std::size_t>(1, names.size(), 32));
        cs->none = names.isName("None");
        cs->base = loadColorSpace(file, o.at(2), resources, depth + 1);
        cs->tint.load(file, o.at(3));
        return cs;
    }
    if (family == "Pattern") {
        auto cs = std::make_shared<ColorSpace>();
        cs->kind = ColorSpace::Pattern;
        cs->n = 0;
        if (o.size() > 1)
            cs->base = loadColorSpace(file, o.at(1), resources, depth + 1);
        if (cs->base)
            cs->n = cs->base->n;
        return cs;
    }
    return nullptr;
}

// ---------------------------------------------------------------------------------------------------------------
// Clipping masks: coverage within a rectangle of the device, zero outside it.

struct ClipMask {
    int x0 = 0, y0 = 0, w = 0, h = 0;
    std::vector<std::uint8_t> coverage;

    unsigned at(int x, int y) const {
        x -= x0;
        y -= y0;
        if (x < 0 || y < 0 || x >= w || y >= h)
            return 0;
        return coverage[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)];
    }
};

// A bitmap of premultiplied ARGB pixels.
struct Bitmap {
    int w = 0;
    int h = 0;
    std::vector<std::uint32_t> pixels;
    bool isNull() const { return w <= 0 || h <= 0; }

    // Halves the bitmap in each direction, averaging the pixels.
    Bitmap halved(bool x, bool y) const {
        Bitmap out;
        out.w = x ? std::max(1, w / 2) : w;
        out.h = y ? std::max(1, h / 2) : h;
        out.pixels.resize(static_cast<std::size_t>(out.w) * static_cast<std::size_t>(out.h));
        const int fx = x ? 2 : 1, fy = y ? 2 : 1;
        for (int j = 0; j < out.h; ++j) {
            for (int i = 0; i < out.w; ++i) {
                unsigned sum[4] = {0, 0, 0, 0};
                unsigned count = 0;
                for (int dy = 0; dy < fy; ++dy) {
                    const int sy = std::min(h - 1, j * fy + dy);
                    for (int dx = 0; dx < fx; ++dx) {
                        const int sx = std::min(w - 1, i * fx + dx);
                        const std::uint32_t p = pixels[static_cast<std::size_t>(sy) * static_cast<std::size_t>(w) +
                                                       static_cast<std::size_t>(sx)];
                        for (unsigned k = 0; k < 4; ++k)
                            sum[k] += (p >> (8 * k)) & 0xffu;
                        ++count;
                    }
                }
                std::uint32_t p = 0;
                for (unsigned k = 0; k < 4; ++k)
                    p |= ((sum[k] + count / 2) / count) << (8 * k);
                out.pixels[static_cast<std::size_t>(j) * static_cast<std::size_t>(out.w) +
                           static_cast<std::size_t>(i)] = p;
            }
        }
        return out;
    }
};

std::uint32_t lerpPixel(std::uint32_t a, std::uint32_t b, unsigned t) { // t in 0..256
    std::uint32_t out = 0;
    for (unsigned k = 0; k < 32; k += 8) {
        const unsigned ca = (a >> k) & 0xffu, cb = (b >> k) & 0xffu;
        out |= ((ca * (256u - t) + cb * t) >> 8) << k;
    }
    return out;
}

// What a shape is painted with.
struct Paint {
    enum Kind { None, Solid, Shading, Tiling };
    Kind kind = Solid;
    std::uint32_t color = 0xff000000u; // Solid, premultiplied
    // Shading: from device space to shading space, and a sampler there.
    Mat toShading;
    std::shared_ptr<std::function<std::uint32_t(double, double)>> sampler;
    double alpha = 1.0;
};

struct GState {
    Mat ctm;
    std::shared_ptr<ColorSpace> fillSpace = deviceSpace(ColorSpace::Gray);
    std::shared_ptr<ColorSpace> strokeSpace = deviceSpace(ColorSpace::Gray);
    std::array<double, 32> fill{};
    std::array<double, 32> stroke{};
    Object fillPattern;
    Object strokePattern;
    double fillAlpha = 1.0;
    double strokeAlpha = 1.0;
    StrokeStyle line;
    std::shared_ptr<const ClipMask> clip;
    std::shared_ptr<const ClipMask> softMask;
    int blend = BlendNormal;
    // The product of clip and softMask, made when it is first needed.
    mutable std::shared_ptr<const ClipMask> combined;
    mutable const ClipMask *combinedClip = nullptr;
    mutable const ClipMask *combinedMask = nullptr;
    std::shared_ptr<const ClipMask> coverage() const;
    // Text state
    std::shared_ptr<Font> font;
    double fontSize = 0.0;
    double charSpacing = 0.0;
    double wordSpacing = 0.0;
    double hscale = 1.0;
    double leading = 0.0;
    double rise = 0.0;
    int renderMode = 0;
};

std::shared_ptr<const ClipMask> GState::coverage() const {
    if (!softMask)
        return clip;
    if (!clip)
        return softMask;
    if (combined && combinedClip == clip.get() && combinedMask == softMask.get())
        return combined;
    auto mask = std::make_shared<ClipMask>();
    mask->x0 = std::max(clip->x0, softMask->x0);
    mask->y0 = std::max(clip->y0, softMask->y0);
    const int x1 = std::min(clip->x0 + clip->w, softMask->x0 + softMask->w);
    const int y1 = std::min(clip->y0 + clip->h, softMask->y0 + softMask->h);
    mask->w = std::max(0, x1 - mask->x0);
    mask->h = std::max(0, y1 - mask->y0);
    mask->coverage.resize(static_cast<std::size_t>(mask->w) * static_cast<std::size_t>(mask->h));
    for (int y = 0; y < mask->h; ++y)
        for (int x = 0; x < mask->w; ++x)
            mask->coverage[static_cast<std::size_t>(y) * static_cast<std::size_t>(mask->w) +
                           static_cast<std::size_t>(x)] =
                static_cast<std::uint8_t>(
                    (clip->at(x + mask->x0, y + mask->y0) * softMask->at(x + mask->x0, y + mask->y0) + 127u) / 255u);
    combined = mask;
    combinedClip = clip.get();
    combinedMask = softMask.get();
    return combined;
}

class Interpreter {
public:
    Interpreter(DocumentData &data, Surface *surface, const RenderOptions &options, PageText *text)
        : m_data(data), m_file(data.file), m_surface(surface), m_options(options), m_text(text) {}

    void run(const Object &resources, const QByteArray &content, const Mat &ctm, int depth);
    void drawAnnotations(int page, const Mat &base);
    std::vector<TextChar> chars;
    struct RawChar {
        QString text;
        QRectF box;
        double size = 0.0;    // the height of the font in display points
        Pt origin;            // on the baseline, in display points
        Pt direction{1, 0};   // of the baseline
        double advance = 0.0; // along the baseline
    };
    std::vector<RawChar> rawChars;

    void execute(const QByteArray &op, std::vector<Object> &operands, Lexer &lexer, int depth);
    GState &gs() { return m_stack.back(); }

    // Painting
    double tolerance(const Mat &m) const { return 0.2 / std::max(1e-9, m.scale()); }
    Mat device(const Mat &m) const { return m_toDevice * m; }
    void paintPath(bool fill, bool stroke, FillRule rule);
    void fillPolygons(const Polygons &polygons, FillRule rule, const Paint &paint);
    Paint makePaint(bool stroke);
    Paint shadingPaint(const Object &shading, const Mat &shadingToUser, double alpha);
    Paint tilingPaint(const Object &pattern, const Mat &patternToUser, bool stroke, double alpha);
    void clipTo(const Polygons &polygons, FillRule rule);
    void drawImage(const Object &image, int depth);
    Bitmap decodeImage(const Object &image, bool *isMask);
    void drawBitmap(Bitmap bitmap, const Mat &unitToDevice, double alpha);
    void showText(const QByteArray &text, int depth);
    void drawForm(const Object &form, int depth, bool asGroup = true);
    std::shared_ptr<const ClipMask> softMask(const Object &mask, int depth);
    // Draws into a layer of the size of the device box `x0`, `y0`, `w`, `h`; returns the layer.
    Surface drawIsolated(const Object &form, int x0, int y0, int w, int h, std::uint32_t background, int depth);
    void drawAppearance(const Object &annot, const Mat &base);

    DocumentData &m_data;
    const File &m_file;
    Surface *m_surface;
    RenderOptions m_options;
    PageText *m_text;
    Mat m_toDevice;
    Mat m_baseCtm; // the CTM at the start of the current content stream: the space of its patterns
    std::vector<GState> m_stack;
    Object m_resources;
    Path m_path;
    bool m_pendingClip = false;
    FillRule m_pendingRule = FillRule::NonZero;
    // Text objects
    Mat m_tm;
    Mat m_tlm;
    bool m_textClip = false;
    Polygons m_textClipPolygons;
    bool m_type3Stencil = false;
    int m_operations = 0;
};

// ---------------------------------------------------------------------------------------------------------------
// Painting

void translatePolygons(Polygons *p, double dx, double dy) {
    for (Pt &pt : p->points) {
        pt.x += dx;
        pt.y += dy;
    }
}

void Interpreter::fillPolygons(const Polygons &polygons, FillRule rule, const Paint &paint) {
    if (!m_surface || paint.kind == Paint::None || polygons.points.empty())
        return;
    const std::shared_ptr<const ClipMask> coverageMask = gs().coverage();
    const ClipMask *clip = coverageMask.get();
    const int blend = gs().blend;
    Box box;
    for (const Pt &p : polygons.points)
        box.add(p);
    if (!box.valid)
        return;
    int x0 = clampInt(std::floor(box.x0), 0, m_surface->width);
    int y0 = clampInt(std::floor(box.y0), 0, m_surface->height);
    int x1 = clampInt(std::ceil(box.x1), 0, m_surface->width);
    int y1 = clampInt(std::ceil(box.y1), 0, m_surface->height);
    if (clip) {
        x0 = std::max(x0, clip->x0);
        y0 = std::max(y0, clip->y0);
        x1 = std::min(x1, clip->x0 + clip->w);
        y1 = std::min(y1, clip->y0 + clip->h);
    }
    if (x1 <= x0 || y1 <= y0)
        return;
    if (paint.kind == Paint::Solid && !clip && blend == BlendNormal) {
        Shader shader;
        shader.color = paint.color;
        m_surface->fill(polygons, rule, shader);
        return;
    }
    const int w = x1 - x0, h = y1 - y0;
    Surface layer(w, h);
    Polygons shifted = polygons;
    translatePolygons(&shifted, -x0, -y0);
    Shader shader;
    shader.color = paint.kind == Paint::Solid ? paint.color : 0xffffffffu;
    layer.fill(shifted, rule, shader);
    const auto alphaFactor = static_cast<unsigned>(clampInt(paint.alpha * 255.0 + 0.5, 0, 255));
    for (int y = 0; y < h; ++y) {
        std::uint32_t *row = m_surface->pixels.data() +
                             static_cast<std::size_t>(y + y0) * static_cast<std::size_t>(m_surface->width) +
                             static_cast<std::size_t>(x0);
        const std::uint32_t *src = layer.pixels.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(w);
        for (int x = 0; x < w; ++x) {
            std::uint32_t p = src[x];
            if (!p)
                continue;
            unsigned coverage = p >> 24;
            if (clip) {
                coverage = (coverage * clip->at(x + x0, y + y0) + 127u) / 255u;
                if (!coverage)
                    continue;
            }
            if (paint.kind == Paint::Solid) {
                p = clip ? scalePixel(p, clip->at(x + x0, y + y0)) : p;
            } else {
                const std::uint32_t c = (*paint.sampler)(x + x0 + 0.5, y + y0 + 0.5);
                if (!c)
                    continue;
                p = scalePixel(c, (coverage * alphaFactor + 127u) / 255u);
            }
            blendPixel(row + x, p, blend);
        }
    }
}

void Interpreter::clipTo(const Polygons &polygons, FillRule rule) {
    if (!m_surface)
        return;
    const ClipMask *old = gs().clip.get();
    auto mask = std::make_shared<ClipMask>();
    Box box;
    for (const Pt &p : polygons.points)
        box.add(p);
    if (box.valid) {
        int x0 = clampInt(std::floor(box.x0), 0, m_surface->width);
        int y0 = clampInt(std::floor(box.y0), 0, m_surface->height);
        int x1 = clampInt(std::ceil(box.x1), 0, m_surface->width);
        int y1 = clampInt(std::ceil(box.y1), 0, m_surface->height);
        if (old) {
            x0 = std::max(x0, old->x0);
            y0 = std::max(y0, old->y0);
            x1 = std::min(x1, old->x0 + old->w);
            y1 = std::min(y1, old->y0 + old->h);
        }
        if (x1 > x0 && y1 > y0) {
            mask->x0 = x0;
            mask->y0 = y0;
            mask->w = x1 - x0;
            mask->h = y1 - y0;
            Surface layer(mask->w, mask->h);
            Polygons shifted = polygons;
            translatePolygons(&shifted, -x0, -y0);
            Shader white;
            white.color = 0xffffffffu;
            layer.fill(shifted, rule, white);
            mask->coverage.resize(layer.pixels.size());
            for (int y = 0; y < mask->h; ++y) {
                for (int x = 0; x < mask->w; ++x) {
                    const std::size_t i =
                        static_cast<std::size_t>(y) * static_cast<std::size_t>(mask->w) + static_cast<std::size_t>(x);
                    unsigned c = layer.pixels[i] >> 24;
                    if (old)
                        c = (c * old->at(x + x0, y + y0) + 127u) / 255u;
                    mask->coverage[i] = static_cast<std::uint8_t>(c);
                }
            }
        }
    }
    gs().clip = mask;
}

Paint Interpreter::makePaint(bool stroke) {
    GState &g = gs();
    Paint paint;
    const double alpha = stroke ? g.strokeAlpha : g.fillAlpha;
    const ColorSpace &cs = stroke ? *g.strokeSpace : *g.fillSpace;
    const std::array<double, 32> &comps = stroke ? g.stroke : g.fill;
    if (cs.none) {
        paint.kind = Paint::None;
        return paint;
    }
    if (cs.kind == ColorSpace::Pattern) {
        const Object pattern = m_file.resolve(stroke ? g.strokePattern : g.fillPattern);
        if (!pattern.isDict()) {
            paint.kind = Paint::None;
            return paint;
        }
        const Mat patternMatrix = matrixOf(m_file, pattern["Matrix"]);
        const Mat toUser = m_baseCtm * patternMatrix;
        if (m_file.get(pattern, "PatternType").toInt() == 2)
            return shadingPaint(m_file.get(pattern, "Shading"), toUser, alpha);
        return tilingPaint(pattern, toUser, stroke, alpha);
    }
    double rgb[3];
    cs.toRgb(comps.data(), rgb);
    if (m_options.grayscale) {
        const double y = 0.299 * rgb[0] + 0.587 * rgb[1] + 0.114 * rgb[2];
        rgb[0] = rgb[1] = rgb[2] = y;
    }
    paint.color = premultiply(rgb[0], rgb[1], rgb[2], alpha);
    paint.alpha = alpha;
    return paint;
}

Paint Interpreter::shadingPaint(const Object &shadingRef, const Mat &shadingToUser, double alpha) {
    Paint paint;
    paint.kind = Paint::None;
    const Object shading = m_file.resolve(shadingRef);
    if (!shading.isDict())
        return paint;
    const int type = m_file.get(shading, "ShadingType").toInt();
    auto cs = loadColorSpace(m_file, shading["ColorSpace"], m_resources);
    if (!cs)
        return paint;
    Functions functions;
    functions.load(m_file, shading["Function"]);
    const std::vector<double> coords = numbers(m_file, shading["Coords"]);
    std::vector<double> domain = numbers(m_file, shading["Domain"]);
    const Object extendArray = m_file.get(shading, "Extend");
    const bool extend0 = m_file.resolve(extendArray.at(0)).boolean;
    const bool extend1 = m_file.resolve(extendArray.at(1)).boolean;
    Mat toDevice = device(shadingToUser);
    Mat inverse;
    if (!toDevice.invert(&inverse))
        return paint;
    const bool gray = m_options.grayscale;
    const int n = cs->n;
    const auto colorAt = [cs, functions, n, alpha, gray](const double *in, int nin) {
        double comps[32] = {};
        if (!functions.isEmpty())
            functions.eval(in, nin, comps, std::min(n, 32));
        else
            for (int i = 0; i < nin && i < 32; ++i)
                comps[i] = in[i];
        double rgb[3];
        cs->toRgb(comps, rgb);
        if (gray)
            rgb[0] = rgb[1] = rgb[2] = 0.299 * rgb[0] + 0.587 * rgb[1] + 0.114 * rgb[2];
        return premultiply(rgb[0], rgb[1], rgb[2], 1.0);
    };
    paint.kind = Paint::Shading;
    paint.alpha = alpha;
    paint.toShading = inverse;
    if ((type == 2 || type == 3) && !functions.isEmpty()) {
        if (domain.size() < 2)
            domain = {0.0, 1.0};
        const double t0 = domain[0], t1 = domain[1];
        auto table = std::make_shared<std::vector<std::uint32_t>>(256);
        for (int i = 0; i < 256; ++i) {
            const double t = t0 + (t1 - t0) * i / 255.0;
            (*table)[static_cast<std::size_t>(i)] = colorAt(&t, 1);
        }
        const auto lookup = [table](double s) {
            return (*table)[static_cast<std::size_t>(clampInt(s * 255.0 + 0.5, 0, 255))];
        };
        if (type == 2 && coords.size() >= 4) {
            const double x0 = coords[0], y0 = coords[1], dx = coords[2] - x0, dy = coords[3] - y0;
            const double len2 = dx * dx + dy * dy;
            paint.sampler = std::make_shared<std::function<std::uint32_t(double, double)>>(
                [=](double x, double y) -> std::uint32_t {
                    const Pt p = inverse.map({x, y});
                    double s = len2 > 0 ? ((p.x - x0) * dx + (p.y - y0) * dy) / len2 : 0.0;
                    if (s < 0) {
                        if (!extend0)
                            return 0;
                        s = 0;
                    } else if (s > 1) {
                        if (!extend1)
                            return 0;
                        s = 1;
                    }
                    return lookup(s);
                });
            return paint;
        }
        if (type == 3 && coords.size() >= 6) {
            const double cx0 = coords[0], cy0 = coords[1], r0 = coords[2];
            const double cdx = coords[3] - cx0, cdy = coords[4] - cy0, dr = coords[5] - r0;
            const double a = cdx * cdx + cdy * cdy - dr * dr;
            paint.sampler = std::make_shared<std::function<std::uint32_t(double, double)>>(
                [=](double x, double y) -> std::uint32_t {
                    const Pt p = inverse.map({x, y});
                    const double pdx = p.x - cx0, pdy = p.y - cy0;
                    const double b = pdx * cdx + pdy * cdy + r0 * dr;
                    const double c = pdx * pdx + pdy * pdy - r0 * r0;
                    double roots[2];
                    int count = 0;
                    if (std::fabs(a) < 1e-12) {
                        if (std::fabs(b) > 1e-12)
                            roots[count++] = c / (2.0 * b);
                    } else {
                        const double disc = b * b - a * c;
                        if (disc >= 0) {
                            const double sq = std::sqrt(disc);
                            roots[count++] = (b + sq) / a;
                            roots[count++] = (b - sq) / a;
                            if (roots[1] > roots[0])
                                std::swap(roots[0], roots[1]);
                        }
                    }
                    for (int i = 0; i < count; ++i) {
                        double s = roots[i];
                        if (r0 + s * dr < 0)
                            continue;
                        if (s > 1) {
                            if (!extend1)
                                continue;
                            s = 1;
                        } else if (s < 0) {
                            if (!extend0)
                                continue;
                            s = 0;
                        }
                        return lookup(s);
                    }
                    return 0;
                });
            return paint;
        }
    }
    if (type == 1 && !functions.isEmpty()) {
        std::vector<double> d = domain.size() >= 4 ? domain : std::vector<double>{0, 1, 0, 1};
        const Mat matrix = matrixOf(m_file, shading["Matrix"]);
        Mat toDomain;
        if (!matrix.invert(&toDomain))
            return paint;
        const Mat full = toDomain * inverse;
        paint.sampler =
            std::make_shared<std::function<std::uint32_t(double, double)>>([=](double x, double y) -> std::uint32_t {
                const Pt p = full.map({x, y});
                if (p.x < d[0] || p.x > d[1] || p.y < d[2] || p.y > d[3])
                    return 0;
                const double in[2] = {p.x, p.y};
                return colorAt(in, 2);
            });
        return paint;
    }
    // Mesh shadings (types 4 to 7) are filled with the colour of their background, if they have one.
    const std::vector<double> background = numbers(m_file, shading["Background"]);
    if (!background.empty()) {
        double rgb[3];
        cs->toRgb(background.data(), rgb);
        paint.kind = Paint::Solid;
        paint.color = premultiply(rgb[0], rgb[1], rgb[2], alpha);
        return paint;
    }
    paint.kind = Paint::None;
    return paint;
}

Paint Interpreter::tilingPaint(const Object &pattern, const Mat &patternToUser, bool stroke, double alpha) {
    Paint paint;
    paint.kind = Paint::None;
    if (!pattern.isStream() || m_stack.size() > 64)
        return paint;
    const std::vector<double> bbox = numbers(m_file, pattern["BBox"]);
    double xstep = std::fabs(m_file.get(pattern, "XStep").number());
    double ystep = std::fabs(m_file.get(pattern, "YStep").number());
    if (bbox.size() < 4 || xstep <= 0 || ystep <= 0)
        return paint;
    const Mat toDevice = device(patternToUser);
    Mat inverse;
    if (!toDevice.invert(&inverse))
        return paint;
    // Render one cell at the resolution of the device, at most 1024 pixels on a side.
    const double sx = std::hypot(toDevice.a, toDevice.b);
    const double sy = std::hypot(toDevice.c, toDevice.d);
    const int tw = clampInt(std::ceil(xstep * sx), 1, 1024);
    const int th = clampInt(std::ceil(ystep * sy), 1, 1024);
    if (static_cast<double>(tw) * th > 1 << 20)
        return paint;
    auto tile = std::make_shared<Surface>(tw, th);
    {
        const double x0 = std::min(bbox[0], bbox[2]);
        const double y0 = std::min(bbox[1], bbox[3]);
        // Pattern space to the tile: y down, the cell's origin at the bottom left.
        const Mat toTile = Mat{tw / xstep, 0, 0, -th / ystep, -x0 * tw / xstep, th + y0 * th / ystep};
        Interpreter sub(m_data, tile.get(), m_options, nullptr);
        sub.m_toDevice = toTile;
        GState state;
        if (m_file.get(pattern, "PaintType").toInt(1) == 2) {
            // An uncoloured pattern: its cell is a stencil painted with the colour of the pattern space.
            const GState &g = gs();
            state.fillSpace = (stroke ? g.strokeSpace : g.fillSpace)->base;
            if (!state.fillSpace)
                state.fillSpace = deviceSpace(ColorSpace::Gray);
            state.fill = stroke ? g.stroke : g.fill;
            state.strokeSpace = state.fillSpace;
            state.stroke = state.fill;
            sub.m_type3Stencil = true;
        }
        sub.m_stack.push_back(state);
        Object resources = m_file.get(pattern, "Resources");
        if (resources.isNull())
            resources = m_resources;
        sub.run(resources, m_file.streamData(pattern), Mat(), static_cast<int>(m_stack.size()) + 1);
    }
    const double tws = tw / xstep, ths = th / ystep;
    const double x0 = std::min(bbox[0], bbox[2]);
    const double y0 = std::min(bbox[1], bbox[3]);
    paint.kind = Paint::Tiling;
    paint.alpha = alpha;
    paint.sampler = std::make_shared<std::function<std::uint32_t(double, double)>>([=](double x,
                                                                                       double y) -> std::uint32_t {
        const Pt p = inverse.map({x, y});
        double u = std::fmod(p.x - x0, xstep);
        double v = std::fmod(p.y - y0, ystep);
        if (u < 0)
            u += xstep;
        if (v < 0)
            v += ystep;
        const int px = clampInt(u * tws, 0, tw - 1);
        const int py = clampInt(th - v * ths, 0, th - 1);
        return tile->pixels[static_cast<std::size_t>(py) * static_cast<std::size_t>(tw) + static_cast<std::size_t>(px)];
    });
    return paint;
}

void Interpreter::paintPath(bool fill, bool stroke, FillRule rule) {
    if (m_surface && !m_path.isEmpty()) {
        const Mat m = device(gs().ctm);
        if (finiteMat(m)) {
            const auto contours = m_path.flatten(tolerance(m));
            if (fill) {
                Polygons polygons;
                QtRasterPrivate::fillContours(contours, m, &polygons);
                fillPolygons(polygons, rule, makePaint(false));
            }
            if (stroke) {
                StrokeStyle style = gs().line;
                const double scale = m.scale();
                // A line width of zero, or one thinner than a pixel, is drawn one pixel wide.
                if (style.width * scale < 1.0)
                    style.width = 1.0 / std::max(1e-9, scale);
                Polygons polygons;
                QtRasterPrivate::strokeContours(contours, style, m, tolerance(m), &polygons);
                fillPolygons(polygons, FillRule::NonZero, makePaint(true));
            }
            if (m_pendingClip) {
                Polygons polygons;
                QtRasterPrivate::fillContours(contours, m, &polygons);
                clipTo(polygons, m_pendingRule);
            }
        }
    } else if (m_pendingClip && m_surface) {
        clipTo(Polygons(), m_pendingRule);
    }
    m_pendingClip = false;
    m_path = Path();
}

// ---------------------------------------------------------------------------------------------------------------
// Images (8.9)

Bitmap Interpreter::decodeImage(const Object &image, bool *isMask) {
    Bitmap out;
    const Object &dict = image;
    const auto entry = [&](const char *full, const char *abbreviation) {
        Object v = m_file.get(dict, full);
        if (v.isNull() && abbreviation)
            v = m_file.get(dict, abbreviation);
        return v;
    };
    const int w = entry("Width", "W").toInt();
    const int h = entry("Height", "H").toInt();
    if (w <= 0 || h <= 0 || static_cast<qsizetype>(w) * h > MaxImagePixels)
        return out;
    const bool mask = entry("ImageMask", "IM").boolean;
    *isMask = mask;
    int bpc = mask ? 1 : entry("BitsPerComponent", "BPC").toInt(8);
    QByteArray filter;
    const QByteArray data = m_file.streamData(image, &filter, true);
    std::shared_ptr<ColorSpace> cs;
    if (!mask) {
        Object csObject = entry("ColorSpace", "CS");
        cs = loadColorSpace(m_file, csObject, m_resources);
        if (!cs)
            cs = deviceSpace(ColorSpace::RGB);
    }
    std::vector<double> decode = numbers(m_file, entry("Decode", "D"));
    out.w = w;
    out.h = h;
    out.pixels.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0);

    if (filter == "DCTDecode" || filter == "DCT") {
        QImage jpeg = QImage::fromData(data, "JPEG");
        if (jpeg.isNull())
            return Bitmap();
        jpeg = jpeg.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        out.w = jpeg.width();
        out.h = jpeg.height();
        out.pixels.resize(static_cast<std::size_t>(out.w) * static_cast<std::size_t>(out.h));
        for (int y = 0; y < out.h; ++y)
            std::memcpy(out.pixels.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(out.w),
                        jpeg.scanLine(y), static_cast<std::size_t>(out.w) * 4);
        const bool inverted = decode.size() >= 2 && decode[0] > decode[1];
        if (inverted)
            for (std::uint32_t &p : out.pixels)
                p = (p & 0xff000000u) | (~p & 0x00ffffffu);
    } else if (!filter.isEmpty()) {
        // JPEG 2000, CCITT and JBIG2 images are not decoded.
        return Bitmap();
    } else {
        if (bpc != 1 && bpc != 2 && bpc != 4 && bpc != 8 && bpc != 16)
            return Bitmap();
        const int n = mask ? 1 : std::max(1, cs->n);
        const qsizetype rowBytes = (static_cast<qsizetype>(w) * n * bpc + 7) / 8;
        const auto *u = reinterpret_cast<const unsigned char *>(data.constData());
        const int maxValue = (1 << std::min(bpc, 16)) - 1;
        if (decode.size() < 2 * static_cast<std::size_t>(n)) {
            decode.clear();
            for (int i = 0; i < n; ++i) {
                decode.push_back(0.0);
                decode.push_back(!mask && cs->kind == ColorSpace::Indexed ? maxValue : 1.0);
                if (!mask && cs->kind == ColorSpace::Lab && i > 0) {
                    decode[decode.size() - 2] = cs->range[2 * (i - 1)];
                    decode.back() = cs->range[2 * (i - 1) + 1];
                } else if (!mask && cs->kind == ColorSpace::Lab) {
                    decode.back() = 100.0;
                }
            }
        }
        const auto sample = [&](qsizetype row, qsizetype index) -> int {
            const qsizetype bit = index * bpc;
            const qsizetype byte = row * rowBytes + bit / 8;
            if (byte >= data.size())
                return 0;
            if (bpc == 8)
                return u[byte];
            if (bpc == 16)
                return byte + 1 < data.size() ? (u[byte] << 8) | u[byte + 1] : 0;
            const int shift = 8 - bpc - static_cast<int>(bit % 8);
            return (u[byte] >> shift) & maxValue;
        };
        // Colour keys of /Mask.
        const Object maskObject = m_file.get(dict, "Mask");
        std::vector<int> keys;
        if (maskObject.isArray())
            for (double v : numbers(m_file, maskObject))
                keys.push_back(static_cast<int>(v));
        const std::uint32_t fill = makePaint(false).color | 0xff000000u;
        // One-component images of up to eight bits go through a table.
        std::vector<std::uint32_t> table;
        if (n == 1 && bpc <= 8) {
            table.resize(static_cast<std::size_t>(maxValue) + 1);
            for (int s = 0; s <= maxValue; ++s) {
                const double v = decode[0] + s * (decode[1] - decode[0]) / maxValue;
                if (mask) {
                    table[static_cast<std::size_t>(s)] = v < 0.5 ? fill : 0u;
                } else {
                    double rgb[3];
                    cs->toRgb(&v, rgb);
                    table[static_cast<std::size_t>(s)] = premultiply(rgb[0], rgb[1], rgb[2], 1.0);
                }
            }
        }
        double comps[32] = {};
        int lastRaw[32] = {};
        std::uint32_t lastColor = 0;
        bool haveLast = false;
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                std::uint32_t &p =
                    out.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)];
                if (!table.empty()) {
                    const int s = sample(y, x);
                    p = table[static_cast<std::size_t>(s)];
                    if (keys.size() >= 2 && s >= keys[0] && s <= keys[1])
                        p = 0;
                    continue;
                }
                int raw[32];
                bool keyed = keys.size() >= 2 * static_cast<std::size_t>(n);
                bool same = haveLast;
                for (int i = 0; i < n && i < 32; ++i) {
                    raw[i] = sample(y, static_cast<qsizetype>(x) * n + i);
                    same = same && raw[i] == lastRaw[i];
                    if (keyed)
                        keyed = raw[i] >= keys[2 * static_cast<std::size_t>(i)] &&
                                raw[i] <= keys[2 * static_cast<std::size_t>(i) + 1];
                }
                if (keyed) {
                    p = 0;
                    continue;
                }
                if (!same) {
                    for (int i = 0; i < n && i < 32; ++i) {
                        const auto ui = static_cast<std::size_t>(i);
                        comps[i] = decode[2 * ui] + raw[i] * (decode[2 * ui + 1] - decode[2 * ui]) / maxValue;
                        lastRaw[i] = raw[i];
                    }
                    double rgb[3];
                    cs->toRgb(comps, rgb);
                    lastColor = premultiply(rgb[0], rgb[1], rgb[2], 1.0);
                    haveLast = true;
                }
                p = lastColor;
            }
        }
    }

    // Soft masks and stencil masks.
    Object smask = m_file.get(dict, "SMask");
    const Object maskStream = m_file.get(dict, "Mask");
    bool invert = false;
    if (!smask.isStream() && maskStream.isStream()) {
        smask = maskStream;
        invert = true; // a stencil: 1 masks the image out
    }
    if (smask.isStream()) {
        Interpreter maskReader(m_data, nullptr, m_options, nullptr);
        maskReader.m_resources = m_resources;
        maskReader.m_stack.push_back(GState());
        bool maskIsStencil = false;
        Bitmap alpha = maskReader.decodeImage(smask, &maskIsStencil);
        if (!alpha.isNull()) {
            for (int y = 0; y < out.h; ++y) {
                const int my = std::min(alpha.h - 1, y * alpha.h / out.h);
                for (int x = 0; x < out.w; ++x) {
                    const int mx = std::min(alpha.w - 1, x * alpha.w / out.w);
                    const std::uint32_t m =
                        alpha.pixels[static_cast<std::size_t>(my) * static_cast<std::size_t>(alpha.w) +
                                     static_cast<std::size_t>(mx)];
                    // A grey soft mask: its luminosity is the alpha. A stencil read as a mask paints where 0.
                    unsigned a = maskIsStencil ? (m >> 24) : (m & 0xffu);
                    if (invert && !maskIsStencil)
                        a = 255u - a;
                    std::uint32_t &p = out.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(out.w) +
                                                  static_cast<std::size_t>(x)];
                    p = scalePixel(p, a);
                }
            }
        }
    }
    return out;
}

void Interpreter::drawBitmap(Bitmap bitmap, const Mat &unitToDevice, double alpha) {
    if (!m_surface || bitmap.isNull() || !finiteMat(unitToDevice))
        return;
    Mat inverse;
    if (!unitToDevice.invert(&inverse))
        return;
    // Average the bitmap down while it has more than two pixels per pixel of the device.
    for (int i = 0; i < 16; ++i) {
        const double perPixelX = std::hypot(unitToDevice.a, unitToDevice.b) / bitmap.w;
        const double perPixelY = std::hypot(unitToDevice.c, unitToDevice.d) / bitmap.h;
        const bool x = perPixelX < 0.5 && bitmap.w > 1;
        const bool y = perPixelY < 0.5 && bitmap.h > 1;
        if (!x && !y)
            break;
        bitmap = bitmap.halved(x, y);
    }
    Box box;
    for (const Pt &corner : {Pt{0, 0}, Pt{1, 0}, Pt{0, 1}, Pt{1, 1}})
        box.add(unitToDevice.map(corner));
    const std::shared_ptr<const ClipMask> coverageMask = gs().coverage();
    const ClipMask *clip = coverageMask.get();
    const int blend = gs().blend;
    int x0 = clampInt(std::floor(box.x0), 0, m_surface->width);
    int y0 = clampInt(std::floor(box.y0), 0, m_surface->height);
    int x1 = clampInt(std::ceil(box.x1), 0, m_surface->width);
    int y1 = clampInt(std::ceil(box.y1), 0, m_surface->height);
    if (clip) {
        x0 = std::max(x0, clip->x0);
        y0 = std::max(y0, clip->y0);
        x1 = std::min(x1, clip->x0 + clip->w);
        y1 = std::min(y1, clip->y0 + clip->h);
    }
    const auto factor = static_cast<unsigned>(clampInt(alpha * 255.0 + 0.5, 0, 255));
    const bool smooth = !m_options.aliasedImages;
    const double bw = bitmap.w, bh = bitmap.h;
    for (int y = y0; y < y1; ++y) {
        std::uint32_t *row =
            m_surface->pixels.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(m_surface->width);
        for (int x = x0; x < x1; ++x) {
            const Pt p = inverse.map({x + 0.5, y + 0.5});
            if (p.x < 0 || p.x >= 1 || p.y <= 0 || p.y > 1)
                continue;
            const double fx = p.x * bw - 0.5;
            const double fy = (1.0 - p.y) * bh - 0.5;
            std::uint32_t c;
            if (smooth) {
                const int ix = clampInt(std::floor(fx), -1, bitmap.w - 1);
                const int iy = clampInt(std::floor(fy), -1, bitmap.h - 1);
                const auto at = [&](int i, int j) {
                    i = qBound(0, i, bitmap.w - 1);
                    j = qBound(0, j, bitmap.h - 1);
                    return bitmap.pixels[static_cast<std::size_t>(j) * static_cast<std::size_t>(bitmap.w) +
                                         static_cast<std::size_t>(i)];
                };
                const auto tx = static_cast<unsigned>(clampInt((fx - std::floor(fx)) * 256.0, 0, 256));
                const auto ty = static_cast<unsigned>(clampInt((fy - std::floor(fy)) * 256.0, 0, 256));
                c = lerpPixel(lerpPixel(at(ix, iy), at(ix + 1, iy), tx),
                              lerpPixel(at(ix, iy + 1), at(ix + 1, iy + 1), tx), ty);
            } else {
                const int ix = clampInt(p.x * bw, 0, bitmap.w - 1);
                const int iy = clampInt((1.0 - p.y) * bh, 0, bitmap.h - 1);
                c = bitmap.pixels[static_cast<std::size_t>(iy) * static_cast<std::size_t>(bitmap.w) +
                                  static_cast<std::size_t>(ix)];
            }
            unsigned f = factor;
            if (clip)
                f = (f * clip->at(x, y) + 127u) / 255u;
            if (!f || !c)
                continue;
            blendPixel(row + x, scalePixel(c, f), blend);
        }
    }
}

void Interpreter::drawImage(const Object &image, int depth) {
    Q_UNUSED(depth);
    if (!m_surface)
        return;
    bool isMask = false;
    Bitmap bitmap = decodeImage(image, &isMask);
    if (bitmap.isNull())
        return;
    if (m_options.grayscale) {
        for (std::uint32_t &p : bitmap.pixels) {
            const unsigned r = (p >> 16) & 0xffu, g = (p >> 8) & 0xffu, b = p & 0xffu;
            const unsigned yv = (r * 77u + g * 150u + b * 29u) >> 8;
            p = (p & 0xff000000u) | (yv << 16) | (yv << 8) | yv;
        }
    }
    drawBitmap(std::move(bitmap), device(gs().ctm), gs().fillAlpha);
}

// ---------------------------------------------------------------------------------------------------------------
// Text (9.4)

void Interpreter::showText(const QByteArray &text, int depth) {
    // The glyph procedures of Type 3 fonts push graphics states: hold no reference into the stack across them.
    const std::shared_ptr<Font> fontHolder = gs().font;
    if (!fontHolder)
        return;
    Font &font = *fontHolder;
    std::vector<quint32> codes;
    std::vector<int> lengths;
    font.decode(text, &codes, &lengths);
    const bool type3 = font.kind() == Font::Kind::Type3;
    const int mode = gs().renderMode;
    for (std::size_t i = 0; i < codes.size(); ++i) {
        const GState &g = gs();
        const quint32 code = codes[i];
        const double w0 = font.width(code);
        // Text space to user space: [Tfs*Th 0 0 Tfs 0 Trise] x Tm.
        const Mat textToUser = g.ctm * m_tm * Mat{g.fontSize * g.hscale, 0, 0, g.fontSize, 0, g.rise};
        double advance = w0 * g.fontSize + g.charSpacing;
        if (lengths[i] == 1 && code == 32)
            advance += g.wordSpacing;
        advance *= g.hscale;

        if (m_text) {
            const QString unicode = font.unicode(code);
            if (!unicode.isEmpty()) {
                const Mat toDisplay = device(textToUser);
                Box box;
                const double right = w0 > 0 ? w0 : 0.5;
                for (const Pt &corner :
                     {Pt{0, font.descent()}, Pt{right, font.descent()}, Pt{0, font.ascent()}, Pt{right, font.ascent()}})
                    box.add(toDisplay.map(corner));
                if (box.valid && std::isfinite(box.x0) && std::isfinite(box.y0)) {
                    RawChar rc;
                    rc.text = unicode;
                    rc.box = QRectF(box.x0, box.y0, box.width(), box.height());
                    rc.origin = toDisplay.map({0, 0});
                    const Pt end = toDisplay.map({1, 0});
                    const Pt up = toDisplay.map({0, 1});
                    const double length = std::hypot(end.x - rc.origin.x, end.y - rc.origin.y);
                    if (length > 1e-9)
                        rc.direction = {(end.x - rc.origin.x) / length, (end.y - rc.origin.y) / length};
                    rc.advance = std::max(0.0, w0) * length;
                    rc.size = std::hypot(up.x - rc.origin.x, up.y - rc.origin.y);
                    rawChars.push_back(rc);
                }
            }
        } else if (m_surface && type3) {
            const Object proc = font.charProc(code);
            if (proc.isStream() && depth < MaxNesting && mode != 3 && mode != 7) {
                const double *fm = font.fontMatrix();
                const Mat glyphToUser = textToUser * Mat{fm[0], fm[1], fm[2], fm[3], fm[4], fm[5]};
                m_stack.push_back(gs());
                gs().ctm = glyphToUser;
                gs().renderMode = 0;
                Object resources = font.resources();
                if (resources.isNull())
                    resources = m_resources;
                const Object savedResources = m_resources;
                const Mat savedTm = m_tm, savedTlm = m_tlm;
                const bool savedStencil = m_type3Stencil;
                m_resources = resources;
                const QByteArray content = m_file.streamData(proc);
                Lexer lexer(content.constData(), content.size());
                std::vector<Object> operands;
                Object o;
                while (lexer.read(&o, false)) {
                    if (o.type == Object::Keyword) {
                        execute(o.bytes, operands, lexer, depth + 1);
                        operands.clear();
                    } else {
                        operands.push_back(o);
                    }
                }
                m_resources = savedResources;
                m_tm = savedTm;
                m_tlm = savedTlm;
                m_type3Stencil = savedStencil;
                m_stack.pop_back();
            }
        } else if (m_surface && mode != 3) {
            const auto outline = font.outline(code);
            if (outline && !outline->isEmpty()) {
                const Mat m = device(textToUser);
                if (finiteMat(m)) {
                    const auto contours = outline->flatten(tolerance(m));
                    Polygons polygons;
                    QtRasterPrivate::fillContours(contours, m, &polygons);
                    if (mode == 0 || mode == 2 || mode == 4 || mode == 6)
                        fillPolygons(polygons, FillRule::NonZero, makePaint(false));
                    if (mode == 1 || mode == 2 || mode == 5 || mode == 6) {
                        StrokeStyle style = g.line;
                        const double scale = m.scale();
                        style.width =
                            std::max(style.width / std::max(1e-9, std::fabs(g.fontSize)), 1.0 / std::max(1e-9, scale));
                        Polygons stroke;
                        QtRasterPrivate::strokeContours(contours, style, m, tolerance(m), &stroke);
                        fillPolygons(stroke, FillRule::NonZero, makePaint(true));
                    }
                    if (mode >= 4) {
                        for (std::size_t k = 0, start = 0; k < polygons.ends.size(); ++k) {
                            m_textClipPolygons.add(polygons.points.data() + start, polygons.ends[k] - start);
                            start = polygons.ends[k];
                        }
                    }
                }
            }
        }
        m_tm = m_tm * Mat{1, 0, 0, 1, advance, 0};
    }
}

// ---------------------------------------------------------------------------------------------------------------
// XObjects and annotations

bool formDeviceBox(const File &file, const Object &form, const Mat &toDevice, int width, int height,
                   const ClipMask *clip, int *x0, int *y0, int *w, int *h) {
    const std::vector<double> bbox = numbers(file, form["BBox"]);
    int bx0 = 0, by0 = 0, bx1 = width, by1 = height;
    if (bbox.size() >= 4) {
        const Mat m = toDevice * matrixOf(file, form["Matrix"]);
        Box box;
        for (const Pt &corner :
             {Pt{bbox[0], bbox[1]}, Pt{bbox[2], bbox[1]}, Pt{bbox[0], bbox[3]}, Pt{bbox[2], bbox[3]}})
            box.add(m.map(corner));
        bx0 = clampInt(std::floor(box.x0), 0, width);
        by0 = clampInt(std::floor(box.y0), 0, height);
        bx1 = clampInt(std::ceil(box.x1), 0, width);
        by1 = clampInt(std::ceil(box.y1), 0, height);
    }
    if (clip) {
        bx0 = std::max(bx0, clip->x0);
        by0 = std::max(by0, clip->y0);
        bx1 = std::min(bx1, clip->x0 + clip->w);
        by1 = std::min(by1, clip->y0 + clip->h);
    }
    *x0 = bx0;
    *y0 = by0;
    *w = bx1 - bx0;
    *h = by1 - by0;
    return *w > 0 && *h > 0 && static_cast<qint64>(*w) * *h <= (qint64(1) << 26);
}

Surface Interpreter::drawIsolated(const Object &form, int x0, int y0, int w, int h, std::uint32_t background,
                                  int depth) {
    Surface layer(w, h);
    if (background)
        std::fill(layer.pixels.begin(), layer.pixels.end(), background);
    Interpreter sub(m_data, &layer, m_options, nullptr);
    sub.m_toDevice = Mat::translate(-x0, -y0) * m_toDevice;
    GState state;
    state.ctm = gs().ctm;
    sub.m_stack.push_back(state);
    sub.m_resources = m_resources;
    sub.m_baseCtm = m_baseCtm;
    sub.m_operations = m_operations;
    sub.drawForm(form, depth, false);
    m_operations = sub.m_operations;
    return layer;
}

std::shared_ptr<const ClipMask> Interpreter::softMask(const Object &mask, int depth) {
    if (!m_surface || depth >= MaxNesting)
        return nullptr;
    const Object group = m_file.get(mask, "G");
    if (!group.isStream())
        return nullptr;
    const bool luminosity = !m_file.get(mask, "S").isName("Alpha");
    int x0 = 0, y0 = 0, w = 0, h = 0;
    auto out = std::make_shared<ClipMask>();
    if (!formDeviceBox(m_file, group, device(gs().ctm), m_surface->width, m_surface->height, nullptr, &x0, &y0, &w, &h))
        return out; // nothing of the mask is on the page: everything is masked out
    std::uint32_t background = 0;
    if (luminosity) {
        // The backdrop, in the colour space of the group; black unless /BC says otherwise.
        double rgb[3] = {0, 0, 0};
        const std::vector<double> backdrop = numbers(m_file, mask["BC"]);
        auto cs = loadColorSpace(m_file, m_file.get(m_file.get(group, "Group"), "CS"), m_resources);
        if (cs && !backdrop.empty()) {
            double comps[32] = {};
            for (std::size_t i = 0; i < backdrop.size() && i < 32; ++i)
                comps[i] = backdrop[i];
            cs->toRgb(comps, rgb);
        }
        background = premultiply(rgb[0], rgb[1], rgb[2], 1.0);
    }
    const Surface layer = drawIsolated(group, x0, y0, w, h, background, depth + 1);
    Functions transfer;
    const Object tr = m_file.get(mask, "TR");
    if (!tr.isName())
        transfer.load(m_file, tr);
    out->x0 = x0;
    out->y0 = y0;
    out->w = w;
    out->h = h;
    out->coverage.resize(layer.pixels.size());
    for (std::size_t i = 0; i < layer.pixels.size(); ++i) {
        const std::uint32_t p = layer.pixels[i];
        unsigned v = 0;
        if (luminosity)
            v = (((p >> 16) & 0xffu) * 77u + ((p >> 8) & 0xffu) * 151u + (p & 0xffu) * 28u) >> 8;
        else
            v = p >> 24;
        if (!transfer.isEmpty()) {
            const double in = v / 255.0;
            double o = in;
            transfer.eval(&in, 1, &o, 1);
            v = static_cast<unsigned>(clampInt(o * 255.0 + 0.5, 0, 255));
        }
        out->coverage[i] = static_cast<std::uint8_t>(std::min(255u, v));
    }
    return out;
}

void Interpreter::drawForm(const Object &form, int depth, bool asGroup) {
    if (depth >= MaxNesting)
        return;
    // A transparency group that is drawn with an opacity, a blend mode or a soft mask is drawn alone first, and the
    // result is composited as one picture.
    const Object group = m_file.get(form, "Group");
    if (asGroup && m_surface && group.isDict() && m_file.get(group, "S").isName("Transparency") &&
        (gs().fillAlpha < 1.0 || gs().blend != BlendNormal || gs().softMask)) {
        const std::shared_ptr<const ClipMask> coverageMask = gs().coverage();
        const ClipMask *clip = coverageMask.get();
        int x0 = 0, y0 = 0, w = 0, h = 0;
        if (!formDeviceBox(m_file, form, device(gs().ctm), m_surface->width, m_surface->height, clip, &x0, &y0, &w, &h))
            return;
        const Surface layer = drawIsolated(form, x0, y0, w, h, 0, depth + 1);
        const auto alpha = static_cast<unsigned>(clampInt(gs().fillAlpha * 255.0 + 0.5, 0, 255));
        const int blend = gs().blend;
        for (int y = 0; y < h; ++y) {
            std::uint32_t *row = m_surface->pixels.data() +
                                 static_cast<std::size_t>(y + y0) * static_cast<std::size_t>(m_surface->width) +
                                 static_cast<std::size_t>(x0);
            for (int x = 0; x < w; ++x) {
                const std::uint32_t p = layer.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                                                     static_cast<std::size_t>(x)];
                if (!p)
                    continue;
                unsigned f = alpha;
                if (clip)
                    f = (f * clip->at(x + x0, y + y0) + 127u) / 255u;
                if (f)
                    blendPixel(row + x, scalePixel(p, f), blend);
            }
        }
        return;
    }
    const Mat matrix = matrixOf(m_file, form["Matrix"]);
    m_stack.push_back(gs());
    gs().ctm = gs().ctm * matrix;
    const std::vector<double> bbox = numbers(m_file, form["BBox"]);
    if (bbox.size() >= 4 && m_surface) {
        Path rect;
        rect.addRect(std::min(bbox[0], bbox[2]), std::min(bbox[1], bbox[3]), std::fabs(bbox[2] - bbox[0]),
                     std::fabs(bbox[3] - bbox[1]), 0, 0);
        const Mat m = device(gs().ctm);
        Polygons polygons;
        QtRasterPrivate::fillContours(rect.flatten(tolerance(m)), m, &polygons);
        clipTo(polygons, FillRule::NonZero);
    }
    Object resources = m_file.get(form, "Resources");
    if (resources.isNull())
        resources = m_resources;
    const Object savedResources = m_resources;
    const Mat savedBase = m_baseCtm;
    const Path savedPath = m_path;
    run(resources, m_file.streamData(form), gs().ctm, depth + 1);
    m_baseCtm = savedBase;
    m_resources = savedResources;
    m_path = savedPath;
    m_stack.pop_back();
}

void Interpreter::drawAppearance(const Object &annot, const Mat &base) {
    const int flags = m_file.get(annot, "F").toInt();
    if (flags & (2 | 32)) // Hidden, NoView
        return;
    Object appearance = m_file.get(m_file.get(annot, "AP"), "N");
    if (appearance.isDict() && !appearance.isStream()) {
        const Object state = m_file.get(annot, "AS");
        appearance = state.isName() ? m_file.get(appearance, state.bytes.constData()) : Object();
    }
    if (!appearance.isStream())
        return;
    const std::vector<double> rect = numbers(m_file, annot["Rect"]);
    const std::vector<double> bbox = numbers(m_file, appearance["BBox"]);
    if (rect.size() < 4 || bbox.size() < 4)
        return;
    const Mat matrix = matrixOf(m_file, appearance["Matrix"]);
    // The bounding box transformed by the matrix is fitted to the rectangle of the annotation (12.5.5).
    Box box;
    for (const Pt &corner : {Pt{bbox[0], bbox[1]}, Pt{bbox[2], bbox[1]}, Pt{bbox[0], bbox[3]}, Pt{bbox[2], bbox[3]}})
        box.add(matrix.map(corner));
    if (!box.valid || box.width() <= 0 || box.height() <= 0)
        return;
    const double rx0 = std::min(rect[0], rect[2]), ry0 = std::min(rect[1], rect[3]);
    const double rx1 = std::max(rect[0], rect[2]), ry1 = std::max(rect[1], rect[3]);
    const Mat fit = Mat{(rx1 - rx0) / box.width(), 0, 0, (ry1 - ry0) / box.height(), 0, 0};
    const Mat a = Mat::translate(rx0, ry0) * fit * Mat::translate(-box.x0, -box.y0);
    m_stack.clear();
    m_stack.push_back(GState());
    gs().ctm = base * a;
    drawForm(appearance, 0);
}

void Interpreter::drawAnnotations(int page, const Mat &base) {
    const Object annots = m_file.get(m_file.page(page).dict, "Annots");
    for (const Object &ref : annots.items()) {
        const Object annot = m_file.resolve(ref);
        if (!annot.isDict() || annot["Subtype"].isName("Popup"))
            continue;
        drawAppearance(annot, base);
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The operators

void Interpreter::run(const Object &resources, const QByteArray &content, const Mat &ctm, int depth) {
    m_resources = resources;
    m_baseCtm = ctm;
    if (m_stack.empty())
        m_stack.push_back(GState());
    gs().ctm = ctm;
    const std::size_t baseDepth = m_stack.size();
    Lexer lexer(content.constData(), content.size());
    std::vector<Object> operands;
    Object o;
    while (lexer.read(&o, false)) {
        if (o.type == Object::Keyword) {
            if (++m_operations > 20000000)
                break;
            execute(o.bytes, operands, lexer, depth);
            operands.clear();
        } else {
            operands.push_back(o);
            if (operands.size() > 4096)
                operands.clear();
        }
    }
    // Unbalanced q operators of this stream end with it.
    while (m_stack.size() > baseDepth)
        m_stack.pop_back();
}

void Interpreter::execute(const QByteArray &op, std::vector<Object> &operands, Lexer &lexer, int depth) {
    const auto num = [&](std::size_t i) { return i < operands.size() ? operands[i].number() : 0.0; };
    const std::size_t n = operands.size();
    GState &g = gs();
    const char c0 = op.isEmpty() ? '\0' : op.at(0);
    const qsizetype length = op.size();

    if (length == 1) {
        switch (c0) {
        case 'q':
            if (m_stack.size() < 512)
                m_stack.push_back(g);
            return;
        case 'Q':
            if (m_stack.size() > 1)
                m_stack.pop_back();
            return;
        case 'w':
            g.line.width = num(0);
            return;
        case 'J':
            g.line.cap = static_cast<LineCap>(qBound(0, static_cast<int>(num(0)), 2));
            return;
        case 'j':
            g.line.join = static_cast<LineJoin>(qBound(0, static_cast<int>(num(0)), 2));
            return;
        case 'M':
            g.line.miterLimit = std::max(1.0, num(0));
            return;
        case 'd':
            g.line.dashes.clear();
            if (n >= 2) {
                bool positive = false;
                for (const Object &v : operands[0].items()) {
                    g.line.dashes.push_back(std::max(0.0, v.number()));
                    positive = positive || v.number() > 0;
                }
                if (!positive)
                    g.line.dashes.clear();
                g.line.dashOffset = num(1);
            }
            return;
        case 'i':
            return;
        case 'm':
            if (n >= 2)
                m_path.moveTo({num(0), num(1)});
            return;
        case 'l':
            if (n >= 2)
                m_path.lineTo({num(0), num(1)});
            return;
        case 'c':
            if (n >= 6)
                m_path.cubicTo({num(0), num(1)}, {num(2), num(3)}, {num(4), num(5)});
            return;
        case 'v':
            if (n >= 4)
                m_path.cubicTo(m_path.currentPoint(), {num(0), num(1)}, {num(2), num(3)});
            return;
        case 'y':
            if (n >= 4)
                m_path.cubicTo({num(0), num(1)}, {num(2), num(3)}, {num(2), num(3)});
            return;
        case 'h':
            m_path.close();
            return;
        case 'S':
            paintPath(false, true, FillRule::NonZero);
            return;
        case 's':
            m_path.close();
            paintPath(false, true, FillRule::NonZero);
            return;
        case 'f':
        case 'F':
            paintPath(true, false, FillRule::NonZero);
            return;
        case 'B':
            paintPath(true, true, FillRule::NonZero);
            return;
        case 'b':
            m_path.close();
            paintPath(true, true, FillRule::NonZero);
            return;
        case 'n':
            paintPath(false, false, FillRule::NonZero);
            return;
        case 'W':
            m_pendingClip = true;
            m_pendingRule = FillRule::NonZero;
            return;
        case 'G':
            g.strokeSpace = deviceSpace(ColorSpace::Gray);
            g.stroke[0] = num(0);
            return;
        case 'g':
            g.fillSpace = deviceSpace(ColorSpace::Gray);
            g.fill[0] = num(0);
            return;
        case 'K':
            g.strokeSpace = deviceSpace(ColorSpace::CMYK);
            for (std::size_t i = 0; i < 4; ++i)
                g.stroke[i] = num(i);
            return;
        case 'k':
            g.fillSpace = deviceSpace(ColorSpace::CMYK);
            for (std::size_t i = 0; i < 4; ++i)
                g.fill[i] = num(i);
            return;
        case '\'':
            m_tlm = m_tlm * Mat{1, 0, 0, 1, 0, -g.leading};
            m_tm = m_tlm;
            if (n >= 1)
                showText(operands[0].bytes, depth);
            return;
        case '"':
            if (n >= 3) {
                g.wordSpacing = num(0);
                g.charSpacing = num(1);
                m_tlm = m_tlm * Mat{1, 0, 0, 1, 0, -g.leading};
                m_tm = m_tlm;
                showText(operands[2].bytes, depth);
            }
            return;
        default:
            return;
        }
    }

    if (op == "cm") {
        if (n >= 6) {
            const Mat m{num(0), num(1), num(2), num(3), num(4), num(5)};
            if (finiteMat(m))
                g.ctm = g.ctm * m;
        }
    } else if (op == "re") {
        if (n >= 4)
            m_path.addRect(num(0), num(1), num(2), num(3), 0, 0);
        if (n >= 4 && (num(2) < 0) != (num(3) < 0)) {
            // addRect keeps the direction of positive sizes; nothing more to do for the non-zero rule.
        }
    } else if (op == "f*") {
        paintPath(true, false, FillRule::EvenOdd);
    } else if (op == "B*") {
        paintPath(true, true, FillRule::EvenOdd);
    } else if (op == "b*") {
        m_path.close();
        paintPath(true, true, FillRule::EvenOdd);
    } else if (op == "W*") {
        m_pendingClip = true;
        m_pendingRule = FillRule::EvenOdd;
    } else if (op == "gs") {
        if (n < 1)
            return;
        const Object ext = m_file.get(m_file.get(m_resources, "ExtGState"), operands[0].bytes.constData());
        if (!ext.isDict())
            return;
        for (const auto &entry : *ext.dict) {
            const Object v = m_file.resolve(entry.second);
            const QByteArray &key = entry.first;
            if (key == "LW")
                g.line.width = v.number();
            else if (key == "LC")
                g.line.cap = static_cast<LineCap>(qBound(0, v.toInt(), 2));
            else if (key == "LJ")
                g.line.join = static_cast<LineJoin>(qBound(0, v.toInt(), 2));
            else if (key == "ML")
                g.line.miterLimit = std::max(1.0, v.number());
            else if (key == "CA")
                g.strokeAlpha = qBound(0.0, v.number(1.0), 1.0);
            else if (key == "ca")
                g.fillAlpha = qBound(0.0, v.number(1.0), 1.0);
            else if (key == "BM")
                g.blend = blendModeOf(v);
            else if (key == "SMask")
                g.softMask = v.isDict() ? softMask(v, depth) : nullptr;
            else if (key == "Font" && v.size() >= 2) {
                g.font = m_data.font(v.at(0));
                g.fontSize = m_file.resolve(v.at(1)).number();
            } else if (key == "D" && v.size() >= 2) {
                g.line.dashes.clear();
                const Object dashArray = m_file.resolve(v.at(0));
                for (const Object &d : dashArray.items())
                    g.line.dashes.push_back(std::max(0.0, m_file.resolve(d).number()));
                g.line.dashOffset = m_file.resolve(v.at(1)).number();
            }
        }
    } else if (op == "BT") {
        m_tm = Mat();
        m_tlm = Mat();
        m_textClip = false;
        m_textClipPolygons.clear();
    } else if (op == "ET") {
        if (g.renderMode >= 4 && m_surface)
            clipTo(m_textClipPolygons, FillRule::NonZero);
        m_textClipPolygons.clear();
    } else if (op == "Tc") {
        g.charSpacing = num(0);
    } else if (op == "Tw") {
        g.wordSpacing = num(0);
    } else if (op == "Tz") {
        g.hscale = num(0) / 100.0;
    } else if (op == "TL") {
        g.leading = num(0);
    } else if (op == "Tf") {
        if (n >= 2) {
            const Object fonts = m_file.get(m_resources, "Font");
            const Object &ref = fonts[operands[0].bytes.constData()];
            g.font = ref.isNull() ? nullptr : m_data.font(ref);
            g.fontSize = num(1);
        }
    } else if (op == "Tr") {
        g.renderMode = qBound(0, static_cast<int>(num(0)), 7);
    } else if (op == "Ts") {
        g.rise = num(0);
    } else if (op == "Td") {
        m_tlm = m_tlm * Mat{1, 0, 0, 1, num(0), num(1)};
        m_tm = m_tlm;
    } else if (op == "TD") {
        g.leading = -num(1);
        m_tlm = m_tlm * Mat{1, 0, 0, 1, num(0), num(1)};
        m_tm = m_tlm;
    } else if (op == "Tm") {
        if (n >= 6) {
            m_tlm = Mat{num(0), num(1), num(2), num(3), num(4), num(5)};
            m_tm = m_tlm;
        }
    } else if (op == "T*") {
        m_tlm = m_tlm * Mat{1, 0, 0, 1, 0, -g.leading};
        m_tm = m_tlm;
    } else if (op == "Tj") {
        if (n >= 1)
            showText(operands[0].bytes, depth);
    } else if (op == "TJ") {
        if (n < 1)
            return;
        for (const Object &item : operands[0].items()) {
            if (item.isString()) {
                showText(item.bytes, depth);
            } else if (item.isNumber()) {
                const double tx = -item.number() / 1000.0 * gs().fontSize * gs().hscale;
                m_tm = m_tm * Mat{1, 0, 0, 1, tx, 0};
            }
        }
    } else if (op == "d1") {
        // d0 leaves the glyph its own colours; d1 makes it a stencil in the current one.
        m_type3Stencil = true;
    } else if (op == "CS" || op == "cs") {
        if (n < 1 || m_type3Stencil)
            return;
        auto cs = loadColorSpace(m_file, operands[0], m_resources);
        if (!cs)
            cs = deviceSpace(ColorSpace::Gray);
        if (op == "CS") {
            g.strokeSpace = cs;
            cs->initial(g.stroke.data());
        } else {
            g.fillSpace = cs;
            cs->initial(g.fill.data());
        }
    } else if (op == "SC" || op == "SCN" || op == "sc" || op == "scn") {
        if (m_type3Stencil)
            return;
        const bool stroke = op.at(0) == 'S';
        std::array<double, 32> &comps = stroke ? g.stroke : g.fill;
        std::size_t count = 0;
        for (std::size_t i = 0; i < n && count < 32; ++i) {
            if (operands[i].isNumber())
                comps[count++] = operands[i].number();
        }
        if (n >= 1 && operands[n - 1].isName()) {
            const Object pattern = m_file.get(m_resources, "Pattern")[operands[n - 1].bytes.constData()];
            (stroke ? g.strokePattern : g.fillPattern) = pattern;
        }
    } else if (op == "RG" || op == "rg") {
        if (m_type3Stencil)
            return;
        const bool stroke = op == "RG";
        (stroke ? g.strokeSpace : g.fillSpace) = deviceSpace(ColorSpace::RGB);
        for (std::size_t i = 0; i < 3; ++i)
            (stroke ? g.stroke : g.fill)[i] = num(i);
    } else if (op == "sh") {
        if (n < 1 || !m_surface)
            return;
        const Object shading = m_file.get(m_file.get(m_resources, "Shading"), operands[0].bytes.constData());
        Paint paint = shadingPaint(shading, g.ctm, g.fillAlpha);
        if (paint.kind == Paint::None)
            return;
        // The shading covers the clip, or the whole surface.
        const std::shared_ptr<const ClipMask> coverageMask = g.coverage();
        const ClipMask *clip = coverageMask.get();
        const double x0 = clip ? clip->x0 : 0, y0 = clip ? clip->y0 : 0;
        const double x1 = clip ? clip->x0 + clip->w : m_surface->width;
        const double y1 = clip ? clip->y0 + clip->h : m_surface->height;
        const Pt rect[4] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
        Polygons polygons;
        polygons.add(rect, 4);
        fillPolygons(polygons, FillRule::NonZero, paint);
    } else if (op == "Do") {
        if (n < 1)
            return;
        const Object xobject = m_file.get(m_file.get(m_resources, "XObject"), operands[0].bytes.constData());
        if (!xobject.isStream())
            return;
        const Object subtype = m_file.get(xobject, "Subtype");
        if (subtype.isName("Image")) {
            if (m_surface)
                drawImage(xobject, depth);
        } else if (subtype.isName("Form")) {
            drawForm(xobject, depth);
        }
    } else if (op == "BI") {
        // An inline image: a dictionary up to ID, then its data up to EI.
        Object image = Object::makeDict();
        Object key;
        while (lexer.read(&key, false)) {
            if (key.isKeyword("ID"))
                break;
            Object value;
            if (!key.isName() || !lexer.read(&value, false))
                break;
            (*image.dict)[key.bytes] = value;
        }
        image.type = Object::Stream;
        qsizetype expected = -1;
        if (image["F"].isNull() && image["Filter"].isNull()) {
            const auto entry = [&image](const char *a, const char *b) {
                return image[a].isNull() ? image[b] : image[a];
            };
            const int w = entry("W", "Width").toInt();
            const int h = entry("H", "Height").toInt();
            const bool mask = entry("IM", "ImageMask").boolean;
            const int bpc = mask ? 1 : entry("BPC", "BitsPerComponent").toInt(8);
            int components = 1;
            const Object cs = entry("CS", "ColorSpace");
            if (cs.isName("RGB") || cs.isName("DeviceRGB"))
                components = 3;
            else if (cs.isName("CMYK") || cs.isName("DeviceCMYK"))
                components = 4;
            else if (!mask && !cs.isName("G") && !cs.isName("DeviceGray") && !cs.isName("I") && !cs.isName("Indexed") &&
                     !(cs.isArray() && (cs.at(0).isName("I") || cs.at(0).isName("Indexed"))))
                components = 0; // a named colour space: the length is not known here
            if (w > 0 && h > 0 && components > 0)
                expected = (static_cast<qsizetype>(w) * components * bpc + 7) / 8 * h;
        }
        image.bytes = lexer.readInlineImageData(expected);
        if (m_surface)
            drawImage(image, depth);
    }
    // Marked content (BDC, BMC, EMC, MP, DP), compatibility sections (BX, EX) and ri change nothing that is drawn.
}

} // namespace

// ---------------------------------------------------------------------------------------------------------------
// Pages

static void renderPageInternal(DocumentData &data, int page, const Mat &toDevice, Surface *surface,
                               const RenderOptions &options, PageText *text) {
    const File &file = data.file;
    if (page < 0 || page >= file.pageCount())
        return;
    const PageInfo &info = file.page(page);
    Interpreter interpreter(data, surface, options, text);
    interpreter.m_toDevice = toDevice * data.displayMatrix(page);
    // Everything is clipped to the crop box.
    interpreter.m_stack.push_back(GState());
    if (surface) {
        Path box;
        box.addRect(info.box[0], info.box[1], info.box[2] - info.box[0], info.box[3] - info.box[1], 0, 0);
        Polygons polygons;
        QtRasterPrivate::fillContours(box.flatten(0.1), interpreter.m_toDevice, &polygons);
        interpreter.clipTo(polygons, FillRule::NonZero);
    }
    const Object contents = file.get(info.dict, "Contents");
    QByteArray content;
    if (contents.isStream()) {
        content = file.streamData(contents);
    } else if (contents.isArray()) {
        for (const Object &item : contents.items()) {
            content += file.streamData(file.resolve(item));
            content += '\n';
        }
    }
    interpreter.run(info.resources, content, Mat(), 0);
    if (options.annotations && surface)
        interpreter.drawAnnotations(page, Mat());
    if (text) {
        // Order the characters into lines, and add the spaces and line breaks that the gaps imply.
        const std::vector<Interpreter::RawChar> &raw = interpreter.rawChars;
        const Interpreter::RawChar *previous = nullptr;
        for (const Interpreter::RawChar &rc : raw) {
            const QRectF &box = rc.box;
            if (previous) {
                const QRectF &pb = previous->box;
                const double size = std::max(1e-6, std::max(rc.size, previous->size));
                const Pt d = previous->direction;
                // Where this character starts, relative to the end of the previous one, along and across its line.
                const double ex = previous->origin.x + d.x * previous->advance;
                const double ey = previous->origin.y + d.y * previous->advance;
                const double along = (rc.origin.x - ex) * d.x + (rc.origin.y - ey) * d.y;
                const double across =
                    -(rc.origin.x - previous->origin.x) * d.y + (rc.origin.y - previous->origin.y) * d.x;
                const bool sameDirection = rc.direction.x * d.x + rc.direction.y * d.y > 0.95;
                // Text drawn twice to look bold is dropped.
                if (rc.text == previous->text &&
                    std::hypot(rc.origin.x - previous->origin.x, rc.origin.y - previous->origin.y) < size * 0.1)
                    continue;
                const bool sameLine =
                    sameDirection && (std::fabs(across) < size * 0.5) && (along > -(previous->advance + size * 0.5));
                const bool previousBlank = !text->text.isEmpty() && text->text.back().isSpace();
                const bool blank = rc.text.at(0).isSpace();
                if (!sameLine) {
                    if (!text->text.isEmpty() && text->text.back() != QChar(u'\n')) {
                        TextChar t;
                        t.ch = QChar(u'\n');
                        t.box = QRectF(pb.right(), pb.top(), 0, pb.height());
                        t.generated = true;
                        text->chars.push_back(t);
                        text->text.append(t.ch);
                    }
                } else if (!previousBlank && !blank && along > size * 0.15) {
                    TextChar t;
                    t.ch = QChar(u' ');
                    const QRectF between = pb.united(box);
                    t.box = std::fabs(d.x) >= std::fabs(d.y)
                                ? QRectF(std::min(pb.right(), box.left()), between.top(),
                                         std::fabs(box.left() - pb.right()), between.height())
                                : QRectF(between.left(), std::min(pb.bottom(), box.top()), between.width(),
                                         std::fabs(box.top() - pb.bottom()));
                    t.generated = true;
                    text->chars.push_back(t);
                    text->text.append(t.ch);
                }
            }
            // Ligatures are extracted as their expanded, so that searches find them.
            QString expanded;
            for (QChar c : rc.text) {
                switch (c.unicode()) {
                case 0xfb00:
                    expanded += QLatin1String("ff");
                    break;
                case 0xfb01:
                    expanded += QLatin1String("fi");
                    break;
                case 0xfb02:
                    expanded += QLatin1String("fl");
                    break;
                case 0xfb03:
                    expanded += QLatin1String("ffi");
                    break;
                case 0xfb04:
                    expanded += QLatin1String("ffl");
                    break;
                case 0xfb05:
                case 0xfb06:
                    expanded += QLatin1String("st");
                    break;
                default:
                    expanded += c;
                    break;
                }
            }
            const qsizetype units = expanded.size();
            for (qsizetype i = 0; i < units; ++i) {
                TextChar t;
                t.ch = expanded.at(i);
                if (std::fabs(rc.direction.x) >= std::fabs(rc.direction.y)) {
                    const double w = box.width() / static_cast<double>(units);
                    t.box = QRectF(box.left() + w * static_cast<double>(i), box.top(), w, box.height());
                } else {
                    const double h = box.height() / static_cast<double>(units);
                    t.box = QRectF(box.left(), box.top() + h * static_cast<double>(i), box.width(), h);
                }
                text->chars.push_back(t);
                text->text.append(t.ch);
            }
            previous = &rc;
        }
    }
}

void renderPage(DocumentData &data, int page, const Mat &toDevice, Surface *surface, const RenderOptions &options) {
    renderPageInternal(data, page, toDevice, surface, options, nullptr);
}

PageText extractText(DocumentData &data, int page) {
    PageText text;
    renderPageInternal(data, page, Mat(), nullptr, RenderOptions(), &text);
    return text;
}

// ---------------------------------------------------------------------------------------------------------------
// The document data

Mat DocumentData::displayMatrix(int page) const {
    if (page < 0 || page >= file.pageCount())
        return Mat();
    const PageInfo &p = file.page(page);
    const double x0 = p.box[0], y0 = p.box[1], x1 = p.box[2], y1 = p.box[3];
    switch (p.rotate) {
    case 90:
        return Mat{0, 1, 1, 0, -y0, -x0};
    case 180:
        return Mat{-1, 0, 0, 1, x1, -y0};
    case 270:
        return Mat{0, -1, -1, 0, y1, x1};
    default:
        return Mat{1, 0, 0, -1, -x0, y1};
    }
}

std::shared_ptr<Font> DocumentData::font(const Object &ref) {
    std::lock_guard<std::mutex> lock(m_fontMutex);
    if (ref.isRef()) {
        auto &slot = m_fontsByRef[ref.integer];
        if (!slot)
            slot = Font::load(file, ref);
        return slot;
    }
    if (!ref.isDict())
        return nullptr;
    auto &slot = m_fontsByDict[ref.dict.get()];
    if (!slot)
        slot = Font::load(file, ref);
    return slot;
}

std::shared_ptr<const PageText> DocumentData::text(int page) {
    {
        std::lock_guard<std::mutex> lock(m_textMutex);
        const auto it = m_text.find(page);
        if (it != m_text.end())
            return it->second;
    }
    auto text = std::make_shared<const PageText>(extractText(*this, page));
    std::lock_guard<std::mutex> lock(m_textMutex);
    m_text[page] = text;
    return text;
}

Object DocumentData::findNamedDestination(const QByteArray &name) {
    const Object root = file.catalog();
    const Object dests = file.get(root, "Dests");
    if (dests.isDict()) {
        const Object d = file.get(dests, name.constData());
        if (!d.isNull())
            return d;
    }
    // The name tree of /Names /Dests.
    Object node = file.get(file.get(root, "Names"), "Dests");
    for (int depth = 0; depth < 32 && node.isDict(); ++depth) {
        const Object names = file.get(node, "Names");
        for (std::size_t i = 0; i + 1 < names.size(); i += 2) {
            if (file.resolve(names.at(i)).bytes == name)
                return file.resolve(names.at(i + 1));
        }
        const Object kids = file.get(node, "Kids");
        Object next;
        for (const Object &kidRef : kids.items()) {
            const Object kid = file.resolve(kidRef);
            const Object limits = file.get(kid, "Limits");
            if (limits.size() >= 2) {
                const QByteArray lo = file.resolve(limits.at(0)).bytes;
                const QByteArray hi = file.resolve(limits.at(1)).bytes;
                if (name < lo || hi < name)
                    continue;
            }
            next = kid;
            break;
        }
        node = next;
    }
    return Object();
}

Destination DocumentData::destination(const Object &destRef) {
    Destination out;
    Object dest = file.resolve(destRef);
    if (dest.isName() || dest.isString())
        dest = findNamedDestination(dest.bytes);
    if (dest.isDict())
        dest = file.get(dest, "D");
    if (!dest.isArray() || dest.size() < 1)
        return out;
    const Object &pageRef = dest.at(0);
    if (pageRef.isRef())
        out.page = file.pageIndexOfObject(static_cast<int>(pageRef.integer));
    else if (pageRef.type == Object::Int)
        out.page = pageRef.toInt();
    if (out.page < 0 || out.page >= file.pageCount()) {
        out.page = -1;
        return out;
    }
    const PageInfo &info = file.page(out.page);
    const QByteArray kind = file.resolve(dest.at(1)).bytes;
    double left = info.box[0];
    double top = info.box[3];
    const auto value = [&](std::size_t i, double fallback) {
        const Object v = file.resolve(dest.at(i));
        return v.isNumber() ? v.number() : fallback;
    };
    if (kind == "XYZ") {
        left = value(2, left);
        top = value(3, top);
        out.zoom = value(4, 0.0);
    } else if (kind == "FitH" || kind == "FitBH") {
        top = value(2, top);
    } else if (kind == "FitV" || kind == "FitBV") {
        left = value(2, left);
    } else if (kind == "FitR") {
        left = value(2, left);
        top = value(5, top);
    }
    const Pt p = displayMatrix(out.page).map({left, top});
    out.location = QPointF(qBound(0.0, p.x, info.displayWidth()), qBound(0.0, p.y, info.displayHeight()));
    return out;
}

std::vector<PageLink> DocumentData::links(int page) {
    std::vector<PageLink> out;
    if (page < 0 || page >= file.pageCount())
        return out;
    const Mat toDisplay = displayMatrix(page);
    const Object annots = file.get(file.page(page).dict, "Annots");
    for (const Object &ref : annots.items()) {
        const Object annot = file.resolve(ref);
        if (!annot.isDict() || !file.get(annot, "Subtype").isName("Link"))
            continue;
        const std::vector<double> r = numbers(file, annot["Rect"]);
        if (r.size() < 4)
            continue;
        PageLink link;
        Box box;
        box.add(toDisplay.map({r[0], r[1]}));
        box.add(toDisplay.map({r[2], r[3]}));
        link.rect = QRectF(box.x0, box.y0, box.width(), box.height());
        const Object action = file.get(annot, "A");
        if (action.isDict()) {
            const Object kind = file.get(action, "S");
            if (kind.isName("URI"))
                link.url = QUrl(QString::fromUtf8(file.get(action, "URI").bytes));
            else if (kind.isName("GoTo"))
                link.destination = destination(action["D"]);
        } else {
            link.destination = destination(annot["Dest"]);
        }
        if (link.destination.page >= 0 || !link.url.isEmpty())
            out.push_back(link);
    }
    return out;
}

void DocumentData::readOutline(const Object &firstRef, int depth, std::vector<OutlineItem> *items,
                               std::vector<int> &seen) {
    if (depth > 32)
        return;
    Object ref = firstRef;
    for (int guard = 0; guard < 100000 && !ref.isNull(); ++guard) {
        if (ref.isRef()) {
            const int num = static_cast<int>(ref.integer);
            if (std::find(seen.begin(), seen.end(), num) != seen.end())
                return;
            seen.push_back(num);
        }
        const Object item = file.resolve(ref);
        if (!item.isDict())
            return;
        OutlineItem out;
        out.title = File::textString(file.get(item, "Title").bytes);
        const Object action = file.get(item, "A");
        if (!item["Dest"].isNull())
            out.destination = destination(item["Dest"]);
        else if (action.isDict() && file.get(action, "S").isName("GoTo"))
            out.destination = destination(action["D"]);
        readOutline(item["First"], depth + 1, &out.children, seen);
        items->push_back(out);
        ref = item["Next"];
    }
}

std::vector<OutlineItem> DocumentData::outline() {
    std::vector<OutlineItem> items;
    std::vector<int> seen;
    const Object outlines = file.get(file.catalog(), "Outlines");
    if (outlines.isDict())
        readOutline(outlines["First"], 0, &items, seen);
    return items;
}

namespace {

QString roman(int value, bool upper) {
    static const struct {
        int value;
        const char *text;
    } numerals[] = {{1000, "m"}, {900, "cm"}, {500, "d"}, {400, "cd"}, {100, "c"}, {90, "xc"}, {50, "l"},
                    {40, "xl"},  {10, "x"},   {9, "ix"},  {5, "v"},    {4, "iv"},  {1, "i"}};
    QString out;
    for (const auto &numeral : numerals) {
        while (value >= numeral.value && out.size() < 64) {
            out += QString::fromLatin1(numeral.text);
            value -= numeral.value;
        }
    }
    return upper ? out.toUpper() : out;
}

QString letters(int value, bool upper) {
    if (value <= 0)
        return QString();
    const int repeat = (value - 1) / 26 + 1;
    const QChar letter(static_cast<char16_t>((upper ? u'A' : u'a') + (value - 1) % 26));
    return QString(std::min(repeat, 64), letter);
}

} // namespace

QString DocumentData::pageLabel(int page) {
    const Object labels = file.get(file.catalog(), "PageLabels");
    Object best;
    int bestStart = -1;
    Object node = labels;
    for (int depth = 0; depth < 32 && node.isDict(); ++depth) {
        const Object nums = file.get(node, "Nums");
        for (std::size_t i = 0; i + 1 < nums.size(); i += 2) {
            const int start = file.resolve(nums.at(i)).toInt(-1);
            if (start <= page && start > bestStart) {
                bestStart = start;
                best = file.resolve(nums.at(i + 1));
            }
        }
        const Object kids = file.get(node, "Kids");
        Object next;
        for (const Object &kidRef : kids.items()) {
            const Object kid = file.resolve(kidRef);
            const Object limits = file.get(kid, "Limits");
            if (limits.size() >= 2 &&
                (page < file.resolve(limits.at(0)).toInt() || page > file.resolve(limits.at(1)).toInt()))
                continue;
            next = kid;
            break;
        }
        node = next;
    }
    if (bestStart < 0)
        return QString::number(page + 1);
    const int value = file.get(best, "St").toInt(1) + (page - bestStart);
    const QString prefix = File::textString(file.get(best, "P").bytes);
    const Object style = file.get(best, "S");
    QString number;
    if (style.isName("D"))
        number = QString::number(value);
    else if (style.isName("R"))
        number = roman(value, true);
    else if (style.isName("r"))
        number = roman(value, false);
    else if (style.isName("A"))
        number = letters(value, true);
    else if (style.isName("a"))
        number = letters(value, false);
    return prefix + number;
}

} // namespace QtPdfPrivate
