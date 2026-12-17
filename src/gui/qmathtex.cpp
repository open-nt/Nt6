// MIT License - see LICENSE
//
// TeX math, as Markdown has it between dollar signs ($x^2$, $$\sum_i x_i$$) and in ```math blocks: the LaTeX that
// GitHub, MathJax and KaTeX read (fractions, roots, scripts, big operators and their limits, \left and \right,
// matrices, cases and aligned equations, accents, fonts, colours, spaces and the symbols of TeX and AMS), read here
// into a tree, laid out with the rules of appendix G of The TeXbook (simplified), and painted with QPainter, each
// glyph as its outline, in an OpenType math font when the system has one.
#include "qdiagram_p.h"

#include <QtCore/qhash.h>
#include <QtCore/qregularexpression.h>
#include <QtGui/qfontdatabase.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpainterpath.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

namespace {

constexpr int MaxDepth = 60;      // groups in groups
constexpr int MaxNodes = 5000;    // atoms in a formula
constexpr qreal MaxSize = 16384;  // pixels a side
constexpr qreal MaxPixels = 40e6; // pixels in all (160 MB)

// ---- The tree ----

// The kinds of atoms, which set the spaces between them.
enum class Atom { Ord, Op, Bin, Rel, Open, Close, Punct, Inner };

// TeX's styles: the size of the text and how much room fractions and scripts take.
enum class MathStyle { Display = 0, Text = 1, Script = 2, ScriptScript = 3 };

enum class Font {
    Default, // letters italic, the rest upright
    Roman,
    Italic,
    Bold,
    BoldItalic,
    Blackboard,
    Calligraphic,
    Fraktur,
    Sans,
    Mono,
    Text, // the font of the text around, for \text
    TextBold,
    TextItalic
};

struct Node;
using List = std::vector<Node>;

struct Node {
    enum Kind {
        Char,      // text: one or more characters (a number), in `font`
        Group,     // a: the contents, with `font`, `style` and `color` if set
        Frac,      // a over b; `flag`: with a rule; text and right: delimiters around (a binomial); style
        Sqrt,      // a under a radical; b: the index
        Scripts,   // a: the base (empty or one node); b: superscript; c: subscript
        Accent,    // a under (or over) the accent named by text
        Text,      // text in the font of the text around
        Space,     // amount: em
        Delimited, // a between the delimiters text and right (\left and \right); middles: in a, as BigDelim
        BigDelim,  // text: a delimiter amount em tall (\big), or as tall as the group around (\middle)
        Matrix,    // rows of cells
        Operator,  // text: a big operator's glyph or a function's name; `flag`: a name; limits
        Boxed,     // a in a frame
        Phantom,   // a, not drawn; amount 1: no width, 2: no height
        Stack,     // a, with b over it and c under it (\overset, \underset, \stackrel)
        Not,       // a with a stroke through it
        XArrow,    // an arrow as long as b over it and c under it; text: the arrow
        Brace      // a with a brace over (text "over") or under it; the label comes as its script
    };
    Kind kind = Char;
    Atom atom = Atom::Ord;
    QString text;
    QString right;
    Font font = Font::Default;
    int style = -1; // a MathStyle, for Group and Frac
    QColor color;   // Group
    List a, b, c;
    bool flag = false;
    bool hasSup = false;
    bool hasSub = false;
    int limits = 0; // Operator: 1 \limits, -1 \nolimits, 0 its own way
    qreal amount = 0;
    std::vector<std::vector<List>> rows; // Matrix
    QString columns;                     // Matrix: l, c, r for each column, | between them
    QList<int> hlines;                   // Matrix: rows above which a line goes
    QString environment;                 // Matrix
};

struct Symbol {
    const char *name;
    char32_t code;
    Atom atom;
};

// clang-format off
const Symbol Symbols[] = {
    // Greek: the small letters are variables, italic; the capitals are upright.
    {"alpha", 0x3B1, Atom::Ord}, {"beta", 0x3B2, Atom::Ord}, {"gamma", 0x3B3, Atom::Ord}, {"delta", 0x3B4, Atom::Ord},
    {"epsilon", 0x3F5, Atom::Ord}, {"varepsilon", 0x3B5, Atom::Ord}, {"zeta", 0x3B6, Atom::Ord},
    {"eta", 0x3B7, Atom::Ord}, {"theta", 0x3B8, Atom::Ord}, {"vartheta", 0x3D1, Atom::Ord}, {"iota", 0x3B9, Atom::Ord},
    {"kappa", 0x3BA, Atom::Ord}, {"varkappa", 0x3F0, Atom::Ord}, {"lambda", 0x3BB, Atom::Ord}, {"mu", 0x3BC, Atom::Ord},
    {"nu", 0x3BD, Atom::Ord}, {"xi", 0x3BE, Atom::Ord}, {"omicron", 0x3BF, Atom::Ord}, {"pi", 0x3C0, Atom::Ord},
    {"varpi", 0x3D6, Atom::Ord}, {"rho", 0x3C1, Atom::Ord}, {"varrho", 0x3F1, Atom::Ord}, {"sigma", 0x3C3, Atom::Ord},
    {"varsigma", 0x3C2, Atom::Ord}, {"tau", 0x3C4, Atom::Ord}, {"upsilon", 0x3C5, Atom::Ord}, {"phi", 0x3D5, Atom::Ord},
    {"varphi", 0x3C6, Atom::Ord}, {"chi", 0x3C7, Atom::Ord}, {"psi", 0x3C8, Atom::Ord}, {"omega", 0x3C9, Atom::Ord},
    {"digamma", 0x3DD, Atom::Ord},
    {"Gamma", 0x393, Atom::Ord}, {"Delta", 0x394, Atom::Ord}, {"Theta", 0x398, Atom::Ord}, {"Lambda", 0x39B, Atom::Ord},
    {"Xi", 0x39E, Atom::Ord}, {"Pi", 0x3A0, Atom::Ord}, {"Sigma", 0x3A3, Atom::Ord}, {"Upsilon", 0x3A5, Atom::Ord},
    {"Phi", 0x3A6, Atom::Ord}, {"Psi", 0x3A8, Atom::Ord}, {"Omega", 0x3A9, Atom::Ord},
    // Ordinary symbols.
    {"infty", 0x221E, Atom::Ord}, {"partial", 0x2202, Atom::Ord}, {"nabla", 0x2207, Atom::Ord},
    {"forall", 0x2200, Atom::Ord}, {"exists", 0x2203, Atom::Ord}, {"nexists", 0x2204, Atom::Ord},
    {"emptyset", 0x2205, Atom::Ord}, {"varnothing", 0x2205, Atom::Ord}, {"neg", 0xAC, Atom::Ord},
    {"lnot", 0xAC, Atom::Ord}, {"angle", 0x2220, Atom::Ord}, {"measuredangle", 0x2221, Atom::Ord},
    {"triangle", 0x25B3, Atom::Ord}, {"hbar", 0x210F, Atom::Ord}, {"hslash", 0x210F, Atom::Ord},
    {"ell", 0x2113, Atom::Ord}, {"wp", 0x2118, Atom::Ord}, {"Re", 0x211C, Atom::Ord}, {"Im", 0x2111, Atom::Ord},
    {"aleph", 0x2135, Atom::Ord}, {"beth", 0x2136, Atom::Ord}, {"gimel", 0x2137, Atom::Ord},
    {"prime", 0x2032, Atom::Ord}, {"backprime", 0x2035, Atom::Ord}, {"top", 0x22A4, Atom::Ord},
    {"bot", 0x22A5, Atom::Ord}, {"flat", 0x266D, Atom::Ord}, {"natural", 0x266E, Atom::Ord},
    {"sharp", 0x266F, Atom::Ord}, {"clubsuit", 0x2663, Atom::Ord}, {"heartsuit", 0x2661, Atom::Ord},
    {"diamondsuit", 0x2662, Atom::Ord}, {"spadesuit", 0x2660, Atom::Ord}, {"degree", 0xB0, Atom::Ord},
    {"checkmark", 0x2713, Atom::Ord}, {"dagger", 0x2020, Atom::Ord}, {"ddagger", 0x2021, Atom::Ord},
    {"S", 0xA7, Atom::Ord}, {"P", 0xB6, Atom::Ord}, {"copyright", 0xA9, Atom::Ord}, {"pounds", 0xA3, Atom::Ord},
    {"imath", 0x131, Atom::Ord}, {"jmath", 0x237, Atom::Ord}, {"surd", 0x221A, Atom::Ord},
    {"Box", 0x25A1, Atom::Ord}, {"square", 0x25A1, Atom::Ord}, {"blacksquare", 0x25A0, Atom::Ord},
    {"Diamond", 0x25C7, Atom::Ord}, {"lozenge", 0x25CA, Atom::Ord}, {"mho", 0x2127, Atom::Ord},
    {"eth", 0xF0, Atom::Ord}, {"complement", 0x2201, Atom::Ord}, {"ldots", 0x2026, Atom::Inner},
    {"dots", 0x2026, Atom::Inner}, {"dotsc", 0x2026, Atom::Inner}, {"dotso", 0x2026, Atom::Inner},
    {"cdots", 0x22EF, Atom::Inner}, {"dotsb", 0x22EF, Atom::Inner}, {"dotsm", 0x22EF, Atom::Inner},
    {"dotsi", 0x22EF, Atom::Inner}, {"vdots", 0x22EE, Atom::Ord}, {"ddots", 0x22F1, Atom::Inner},
    {"colon", 0x3A, Atom::Punct}, {"vert", 0x7C, Atom::Ord}, {"Vert", 0x2016, Atom::Ord},
    {"|", 0x2016, Atom::Ord}, {"backslash", 0x5C, Atom::Ord}, {"%", 0x25, Atom::Ord}, {"$", 0x24, Atom::Ord},
    {"#", 0x23, Atom::Ord}, {"&", 0x26, Atom::Ord}, {"_", 0x5F, Atom::Ord}, {"{", 0x7B, Atom::Open},
    {"}", 0x7D, Atom::Close}, {"lbrace", 0x7B, Atom::Open}, {"rbrace", 0x7D, Atom::Close},
    {"langle", 0x27E8, Atom::Open}, {"rangle", 0x27E9, Atom::Close}, {"lvert", 0x7C, Atom::Open},
    {"rvert", 0x7C, Atom::Close}, {"lVert", 0x2016, Atom::Open}, {"rVert", 0x2016, Atom::Close},
    {"lfloor", 0x230A, Atom::Open}, {"rfloor", 0x230B, Atom::Close}, {"lceil", 0x2308, Atom::Open},
    {"rceil", 0x2309, Atom::Close}, {"lbrack", 0x5B, Atom::Open}, {"rbrack", 0x5D, Atom::Close},
    {"therefore", 0x2234, Atom::Rel}, {"because", 0x2235, Atom::Rel},
    // Binary operations.
    {"pm", 0xB1, Atom::Bin}, {"mp", 0x2213, Atom::Bin}, {"times", 0xD7, Atom::Bin}, {"div", 0xF7, Atom::Bin},
    {"cdot", 0x22C5, Atom::Bin}, {"ast", 0x2217, Atom::Bin}, {"star", 0x22C6, Atom::Bin}, {"circ", 0x2218, Atom::Bin},
    {"bullet", 0x2219, Atom::Bin}, {"cap", 0x2229, Atom::Bin}, {"cup", 0x222A, Atom::Bin},
    {"sqcap", 0x2293, Atom::Bin}, {"sqcup", 0x2294, Atom::Bin}, {"wedge", 0x2227, Atom::Bin},
    {"land", 0x2227, Atom::Bin}, {"vee", 0x2228, Atom::Bin}, {"lor", 0x2228, Atom::Bin},
    {"oplus", 0x2295, Atom::Bin}, {"ominus", 0x2296, Atom::Bin}, {"otimes", 0x2297, Atom::Bin},
    {"oslash", 0x2298, Atom::Bin}, {"odot", 0x2299, Atom::Bin}, {"setminus", 0x2216, Atom::Bin},
    {"smallsetminus", 0x2216, Atom::Bin}, {"amalg", 0x2A3F, Atom::Bin}, {"uplus", 0x228E, Atom::Bin},
    {"wr", 0x2240, Atom::Bin}, {"diamond", 0x22C4, Atom::Bin}, {"bigtriangleup", 0x25B3, Atom::Bin},
    {"bigtriangledown", 0x25BD, Atom::Bin}, {"triangleleft", 0x25C1, Atom::Bin},
    {"triangleright", 0x25B7, Atom::Bin}, {"lhd", 0x22B2, Atom::Bin}, {"rhd", 0x22B3, Atom::Bin},
    {"unlhd", 0x22B4, Atom::Bin}, {"unrhd", 0x22B5, Atom::Bin}, {"ltimes", 0x22C9, Atom::Bin},
    {"rtimes", 0x22CA, Atom::Bin}, {"dotplus", 0x2214, Atom::Bin}, {"boxplus", 0x229E, Atom::Bin},
    {"boxminus", 0x229F, Atom::Bin}, {"boxtimes", 0x22A0, Atom::Bin}, {"intercal", 0x22BA, Atom::Bin},
    {"barwedge", 0x22BC, Atom::Bin}, {"veebar", 0x22BB, Atom::Bin}, {"divideontimes", 0x22C7, Atom::Bin},
    {"centerdot", 0x22C5, Atom::Bin}, {"cdotp", 0x22C5, Atom::Punct},
    // Relations.
    {"leq", 0x2264, Atom::Rel}, {"le", 0x2264, Atom::Rel}, {"geq", 0x2265, Atom::Rel}, {"ge", 0x2265, Atom::Rel},
    {"neq", 0x2260, Atom::Rel}, {"ne", 0x2260, Atom::Rel}, {"equiv", 0x2261, Atom::Rel},
    {"approx", 0x2248, Atom::Rel}, {"approxeq", 0x224A, Atom::Rel}, {"sim", 0x223C, Atom::Rel},
    {"simeq", 0x2243, Atom::Rel}, {"cong", 0x2245, Atom::Rel}, {"ncong", 0x2247, Atom::Rel},
    {"propto", 0x221D, Atom::Rel}, {"in", 0x2208, Atom::Rel}, {"notin", 0x2209, Atom::Rel}, {"ni", 0x220B, Atom::Rel},
    {"owns", 0x220B, Atom::Rel}, {"subset", 0x2282, Atom::Rel}, {"supset", 0x2283, Atom::Rel},
    {"subseteq", 0x2286, Atom::Rel}, {"supseteq", 0x2287, Atom::Rel}, {"subsetneq", 0x228A, Atom::Rel},
    {"supsetneq", 0x228B, Atom::Rel}, {"nsubseteq", 0x2288, Atom::Rel}, {"nsupseteq", 0x2289, Atom::Rel},
    {"sqsubseteq", 0x2291, Atom::Rel}, {"sqsupseteq", 0x2292, Atom::Rel}, {"sqsubset", 0x228F, Atom::Rel},
    {"sqsupset", 0x2290, Atom::Rel}, {"ll", 0x226A, Atom::Rel}, {"gg", 0x226B, Atom::Rel}, {"lll", 0x22D8, Atom::Rel},
    {"ggg", 0x22D9, Atom::Rel}, {"prec", 0x227A, Atom::Rel}, {"succ", 0x227B, Atom::Rel},
    {"preceq", 0x2AAF, Atom::Rel}, {"succeq", 0x2AB0, Atom::Rel}, {"perp", 0x22A5, Atom::Rel},
    {"parallel", 0x2225, Atom::Rel}, {"nparallel", 0x2226, Atom::Rel}, {"mid", 0x2223, Atom::Rel},
    {"nmid", 0x2224, Atom::Rel}, {"models", 0x22A8, Atom::Rel}, {"vdash", 0x22A2, Atom::Rel},
    {"dashv", 0x22A3, Atom::Rel}, {"vDash", 0x22A8, Atom::Rel}, {"Vdash", 0x22A9, Atom::Rel},
    {"asymp", 0x224D, Atom::Rel}, {"doteq", 0x2250, Atom::Rel}, {"bowtie", 0x22C8, Atom::Rel},
    {"smile", 0x2323, Atom::Rel}, {"frown", 0x2322, Atom::Rel}, {"lesssim", 0x2272, Atom::Rel},
    {"gtrsim", 0x2273, Atom::Rel}, {"leqslant", 0x2A7D, Atom::Rel}, {"geqslant", 0x2A7E, Atom::Rel},
    {"lessgtr", 0x2276, Atom::Rel}, {"gtrless", 0x2277, Atom::Rel}, {"nless", 0x226E, Atom::Rel},
    {"ngtr", 0x226F, Atom::Rel}, {"nleq", 0x2270, Atom::Rel}, {"ngeq", 0x2271, Atom::Rel},
    {"coloneqq", 0x2254, Atom::Rel}, {"eqqcolon", 0x2255, Atom::Rel}, {"triangleq", 0x225C, Atom::Rel},
    // Arrows, which are relations.
    {"to", 0x2192, Atom::Rel}, {"rightarrow", 0x2192, Atom::Rel}, {"leftarrow", 0x2190, Atom::Rel},
    {"gets", 0x2190, Atom::Rel}, {"leftrightarrow", 0x2194, Atom::Rel}, {"Rightarrow", 0x21D2, Atom::Rel},
    {"Leftarrow", 0x21D0, Atom::Rel}, {"Leftrightarrow", 0x21D4, Atom::Rel}, {"implies", 0x27F9, Atom::Rel},
    {"impliedby", 0x27F8, Atom::Rel}, {"iff", 0x27FA, Atom::Rel}, {"longrightarrow", 0x27F6, Atom::Rel},
    {"longleftarrow", 0x27F5, Atom::Rel}, {"longleftrightarrow", 0x27F7, Atom::Rel},
    {"Longrightarrow", 0x27F9, Atom::Rel}, {"Longleftarrow", 0x27F8, Atom::Rel},
    {"Longleftrightarrow", 0x27FA, Atom::Rel}, {"mapsto", 0x21A6, Atom::Rel}, {"longmapsto", 0x27FC, Atom::Rel},
    {"hookrightarrow", 0x21AA, Atom::Rel}, {"hookleftarrow", 0x21A9, Atom::Rel}, {"uparrow", 0x2191, Atom::Rel},
    {"downarrow", 0x2193, Atom::Rel}, {"updownarrow", 0x2195, Atom::Rel}, {"Uparrow", 0x21D1, Atom::Rel},
    {"Downarrow", 0x21D3, Atom::Rel}, {"Updownarrow", 0x21D5, Atom::Rel}, {"nearrow", 0x2197, Atom::Rel},
    {"searrow", 0x2198, Atom::Rel}, {"swarrow", 0x2199, Atom::Rel}, {"nwarrow", 0x2196, Atom::Rel},
    {"rightleftharpoons", 0x21CC, Atom::Rel}, {"leftrightharpoons", 0x21CB, Atom::Rel},
    {"rightharpoonup", 0x21C0, Atom::Rel}, {"rightharpoondown", 0x21C1, Atom::Rel},
    {"leftharpoonup", 0x21BC, Atom::Rel}, {"leftharpoondown", 0x21BD, Atom::Rel},
    {"rightrightarrows", 0x21C9, Atom::Rel}, {"leftleftarrows", 0x21C7, Atom::Rel},
    {"twoheadrightarrow", 0x21A0, Atom::Rel}, {"twoheadleftarrow", 0x219E, Atom::Rel},
    {"rightsquigarrow", 0x21DD, Atom::Rel}, {"leadsto", 0x21DD, Atom::Rel}, {"circlearrowleft", 0x21BA, Atom::Rel},
    {"circlearrowright", 0x21BB, Atom::Rel}, {"curvearrowleft", 0x21B6, Atom::Rel},
    {"curvearrowright", 0x21B7, Atom::Rel}, {"Rrightarrow", 0x21DB, Atom::Rel}, {"Lleftarrow", 0x21DA, Atom::Rel},
    {"nrightarrow", 0x219B, Atom::Rel}, {"nleftarrow", 0x219A, Atom::Rel}, {"nRightarrow", 0x21CF, Atom::Rel},
    {"nLeftarrow", 0x21CD, Atom::Rel}, {"nleftrightarrow", 0x21AE, Atom::Rel}, {"nLeftrightarrow", 0x21CE, Atom::Rel},
};

// Big operators: their limits go over and under them in display style.
const Symbol BigOperators[] = {
    {"sum", 0x2211, Atom::Op}, {"prod", 0x220F, Atom::Op}, {"coprod", 0x2210, Atom::Op},
    {"bigcup", 0x22C3, Atom::Op}, {"bigcap", 0x22C2, Atom::Op}, {"bigvee", 0x22C1, Atom::Op},
    {"bigwedge", 0x22C0, Atom::Op}, {"bigoplus", 0x2A01, Atom::Op}, {"bigotimes", 0x2A02, Atom::Op},
    {"bigodot", 0x2A00, Atom::Op}, {"biguplus", 0x2A04, Atom::Op}, {"bigsqcup", 0x2A06, Atom::Op},
};

// Integrals: their limits go beside them.
const Symbol Integrals[] = {
    {"int", 0x222B, Atom::Op}, {"iint", 0x222C, Atom::Op}, {"iiint", 0x222D, Atom::Op}, {"iiiint", 0x2A0C, Atom::Op},
    {"oint", 0x222E, Atom::Op}, {"oiint", 0x222F, Atom::Op}, {"oiiint", 0x2230, Atom::Op}, {"intop", 0x222B, Atom::Op},
    {"smallint", 0x222B, Atom::Op},
};
// clang-format on

// Functions, set upright; the ones with limits take them over and under in display style.
const char *const Functions[] = {"arccos", "arcsin", "arctan", "arg",  "cos", "cosh",   "cot",    "coth",  "csc",
                                 "deg",    "dim",    "exp",    "hom",  "ker", "lg",     "ln",     "log",   "sec",
                                 "sin",    "sinh",   "tan",    "tanh", "sgn", "arccot", "arcsec", "arccsc"};
const char *const LimitFunctions[] = {"det", "gcd", "inf", "lim", "liminf", "limsup",
                                      "max", "min", "Pr",  "sup", "injlim", "projlim"};

const char *const Accents[] = {"hat",
                               "widehat",
                               "check",
                               "widecheck",
                               "tilde",
                               "widetilde",
                               "acute",
                               "grave",
                               "dot",
                               "ddot",
                               "dddot",
                               "breve",
                               "bar",
                               "vec",
                               "overline",
                               "underline",
                               "overrightarrow",
                               "overleftarrow",
                               "overleftrightarrow",
                               "mathring",
                               "utilde",
                               "underrightarrow",
                               "underleftarrow"};

QString fromCode(char32_t code) { return QString::fromUcs4(&code, 1); }

const QHash<QString, const Symbol *> &symbolTable() {
    static const QHash<QString, const Symbol *> table = [] {
        QHash<QString, const Symbol *> t;
        for (const Symbol &s : Symbols)
            t.insert(QString::fromLatin1(s.name), &s);
        return t;
    }();
    return table;
}

// The kind of atom of a character typed as it is: + is a binary operation, = a relation, ( an opening.
Atom atomOfCharacter(QChar c) {
    static const QHash<char32_t, Atom> byCode = [] {
        QHash<char32_t, Atom> t;
        for (const Symbol &s : Symbols)
            t.insert(s.code, s.atom);
        for (const char *chars : {"+-*", "=<>:", ",;", "([", ")]!?"}) {
            const Atom atom = chars[0] == '+'   ? Atom::Bin
                              : chars[0] == '=' ? Atom::Rel
                              : chars[0] == ',' ? Atom::Punct
                              : chars[0] == '(' ? Atom::Open
                                                : Atom::Close;
            for (const char *ch = chars; *ch; ++ch)
                t.insert(static_cast<char32_t>(*ch), atom);
        }
        t.insert(0x7C, Atom::Ord);
        t.insert(0x2212, Atom::Bin);
        return t;
    }();
    return byCode.value(c.unicode(), Atom::Ord);
}

bool isDelimiterName(const QString &name) {
    static const QStringList names{
        QStringLiteral("("),    QStringLiteral(")"),    QStringLiteral("["),    QStringLiteral("]"),
        QStringLiteral("{"),    QStringLiteral("}"),    QStringLiteral("|"),    QStringLiteral("."),
        QStringLiteral("/"),    QStringLiteral("<"),    QStringLiteral(">"),    QString(QChar(0x2016)),
        QString(QChar(0x27E8)), QString(QChar(0x27E9)), QString(QChar(0x230A)), QString(QChar(0x230B)),
        QString(QChar(0x2308)), QString(QChar(0x2309)), QStringLiteral("\\"),   QString(QChar(0x2191)),
        QString(QChar(0x2193)), QString(QChar(0x2195)), QString(QChar(0x21D1)), QString(QChar(0x21D3))};
    return names.contains(name);
}

// ---- Reading ----

class Parser {
public:
    explicit Parser(const QString &source) : s(source) {}
    // Reads the whole formula. Lines (\\) and columns (&) outside any environment make it an aligned group.
    bool parse(List *out);
    QString error;
    QString tag; // \tag{...}: the label at the right of a displayed formula

private:
    const QString &s;
    qsizetype p = 0;
    int depth = 0;
    int nodes = 0;

    bool fail(const QString &message) {
        if (error.isEmpty())
            error = message;
        return false;
    }
    void skipSpaces() {
        while (p < s.size()) {
            if (s.at(p).isSpace()) {
                ++p;
            } else if (s.at(p) == QChar('%')) { // a comment, to the end of the line
                while (p < s.size() && s.at(p) != QChar('\n'))
                    ++p;
            } else {
                break;
            }
        }
    }
    bool atEnd() {
        skipSpaces();
        return p >= s.size();
    }
    // At a command (after its backslash), what it is: a word of letters, or one other character.
    QString peekCommand() const {
        if (p >= s.size() || s.at(p) != QChar('\\'))
            return QString();
        qsizetype e = p + 1;
        if (e < s.size() && s.at(e).isLetter()) {
            while (e < s.size() && s.at(e).isLetter())
                ++e;
        } else if (e < s.size()) {
            ++e;
        }
        return s.mid(p + 1, e - p - 1);
    }
    QString readCommand() {
        const QString name = peekCommand();
        p += name.size() + 1;
        // A star after some commands: \operatorname*, \tag*.
        if (p < s.size() && s.at(p) == QChar('*') &&
            (name == QStringLiteral("operatorname") || name == QStringLiteral("tag")))
            ++p;
        return name;
    }
    // Whether the list in progress stops here: at }, &, \\, \right, \middle, \end and \cr.
    bool atListEnd() {
        skipSpaces();
        if (p >= s.size())
            return true;
        const QChar c = s.at(p);
        if (c == QChar('}') || c == QChar('&'))
            return true;
        const QString command = peekCommand();
        return command == QStringLiteral("\\") || command == QStringLiteral("right") ||
               command == QStringLiteral("middle") || command == QStringLiteral("end") ||
               command == QStringLiteral("cr");
    }
    bool parseList(List *out);
    bool parseAtom(List *out);
    bool parseScripts(List *out);
    bool parseArgument(List *out);
    bool parseOptional(List *out, bool *given);
    bool parseRawArgument(QString *out);
    bool parseDelimiter(QString *delimiter);
    bool parseDimension(qreal *em);
    bool parseColor(QColor *color);
    bool parseRows(std::vector<std::vector<List>> *rows, QList<int> *hlines, bool environment);
    bool parseEnvironment(List *out);
    bool parseCommand(const QString &name, List *out);
    bool wrapRest(List *out, Node group);
    bool add(List *out, Node node) {
        if (++nodes > MaxNodes)
            return fail(QStringLiteral("the formula is too long"));
        out->push_back(std::move(node));
        return true;
    }
};

bool Parser::parse(List *out) {
    std::vector<std::vector<List>> rows;
    QList<int> hlines;
    if (!parseRows(&rows, &hlines, false))
        return false;
    if (!atEnd()) {
        const QChar c = s.at(p);
        if (c == QChar('}'))
            return fail(QStringLiteral("a } without its {"));
        const QString command = peekCommand();
        if (command == QStringLiteral("right"))
            return fail(QStringLiteral("a \\right without its \\left"));
        if (command == QStringLiteral("end"))
            return fail(QStringLiteral("an \\end without its \\begin"));
        return fail(QStringLiteral("\\%1 is not expected here").arg(command));
    }
    if (rows.size() == 1 && rows.front().size() == 1) {
        *out = std::move(rows.front().front());
        return true;
    }
    // Lines and columns of their own: aligned at the & signs, as in \begin{aligned}.
    Node matrix;
    matrix.kind = Node::Matrix;
    bool columns = false;
    for (const auto &row : rows)
        columns = columns || row.size() > 1;
    matrix.environment = columns ? QStringLiteral("aligned") : QStringLiteral("gathered");
    matrix.rows = std::move(rows);
    matrix.hlines = hlines;
    out->push_back(std::move(matrix));
    return true;
}

// Reads rows of cells: cells end at &, rows at \\ (or \cr), and the whole at }, \end or the end of the text.
bool Parser::parseRows(std::vector<std::vector<List>> *rows, QList<int> *hlines, bool environment) {
    rows->emplace_back();
    for (;;) {
        skipSpaces();
        // \hline (or \hdashline) at the start of a row draws a line above it.
        while (peekCommand() == QStringLiteral("hline") || peekCommand() == QStringLiteral("hdashline")) {
            readCommand();
            hlines->append(static_cast<int>(rows->size() - 1));
            skipSpaces();
        }
        List cell;
        if (!parseList(&cell))
            return false;
        rows->back().push_back(std::move(cell));
        skipSpaces();
        if (p < s.size() && s.at(p) == QChar('&')) {
            ++p;
            continue;
        }
        const QString command = peekCommand();
        if (command == QStringLiteral("\\") || command == QStringLiteral("cr")) {
            readCommand();
            // \\[4pt]: more room under the line, which is not kept.
            skipSpaces();
            if (p < s.size() && s.at(p) == QChar('[')) {
                const qsizetype close = s.indexOf(QChar(']'), p);
                if (close < 0)
                    return fail(QStringLiteral("a [ without its ]"));
                p = close + 1;
            }
            rows->emplace_back();
            continue;
        }
        break;
    }
    // A last row with nothing in it, after a final \\, is no row.
    if (rows->size() > 1 && rows->back().size() == 1 && rows->back().front().empty())
        rows->pop_back();
    (void)environment;
    return true;
}

// Reads atoms up to the end of the list; \over, \choose and \atop make what is before and after them a fraction.
bool Parser::parseList(List *out) {
    if (++depth > MaxDepth)
        return fail(QStringLiteral("the groups are nested too deeply"));
    List before;
    bool infix = false;
    Node fraction;
    while (!atListEnd()) {
        const QString command = peekCommand();
        if (command == QStringLiteral("over") || command == QStringLiteral("choose") ||
            command == QStringLiteral("atop") || command == QStringLiteral("brace") ||
            command == QStringLiteral("brack")) {
            if (infix)
                return fail(QStringLiteral("two \\over in one group"));
            readCommand();
            infix = true;
            fraction.kind = Node::Frac;
            fraction.atom = Atom::Inner;
            fraction.flag = command == QStringLiteral("over");
            if (command == QStringLiteral("choose")) {
                fraction.text = QStringLiteral("(");
                fraction.right = QStringLiteral(")");
            } else if (command == QStringLiteral("brace")) {
                fraction.text = QStringLiteral("{");
                fraction.right = QStringLiteral("}");
            } else if (command == QStringLiteral("brack")) {
                fraction.text = QStringLiteral("[");
                fraction.right = QStringLiteral("]");
            }
            before = std::move(*out);
            out->clear();
            continue;
        }
        if (!parseAtom(out))
            return false;
        if (!parseScripts(out))
            return false;
    }
    if (infix) {
        fraction.a = std::move(before);
        fraction.b = std::move(*out);
        out->clear();
        out->push_back(std::move(fraction));
    }
    --depth;
    return true;
}

// Superscripts, subscripts and primes after an atom.
bool Parser::parseScripts(List *out) {
    for (;;) {
        skipSpaces();
        if (p >= s.size())
            return true;
        const QChar c = s.at(p);
        if (c == QChar('\\') &&
            (peekCommand() == QStringLiteral("limits") || peekCommand() == QStringLiteral("nolimits"))) {
            const bool limits = readCommand() == QStringLiteral("limits");
            Node *target = out->empty() ? nullptr : &out->back();
            if (target && target->kind == Node::Scripts && !target->a.empty())
                target = &target->a.front();
            if (!target || target->kind != Node::Operator)
                return fail(QStringLiteral("\\limits must follow an operator"));
            target->limits = limits ? 1 : -1;
            continue;
        }
        if (c != QChar('^') && c != QChar('_') && c != QChar('\''))
            return true;
        // The atom gets a script node around it, unless it has one already; a second superscript or subscript
        // for it is an error.
        const bool superscript = c != QChar('_');
        Node *scripts = !out->empty() && out->back().kind == Node::Scripts ? &out->back() : nullptr;
        if (scripts && (superscript ? scripts->hasSup : scripts->hasSub))
            return fail(superscript ? QStringLiteral("a double superscript") : QStringLiteral("a double subscript"));
        if (!scripts) {
            Node wrap;
            wrap.kind = Node::Scripts;
            if (!out->empty()) {
                wrap.atom = out->back().atom;
                wrap.a.push_back(std::move(out->back()));
                out->pop_back();
            }
            if (!add(out, std::move(wrap)))
                return false;
            scripts = &out->back();
        }
        if (c == QChar('\'')) {
            // f' and f'': primes, as superscripts; f'^2 puts the 2 after them.
            while (p < s.size() && s.at(p) == QChar('\'')) {
                Node prime;
                prime.text = fromCode(0x2032);
                scripts->b.push_back(prime);
                ++p;
            }
            scripts->hasSup = true;
            skipSpaces();
            if (p < s.size() && s.at(p) == QChar('^')) {
                ++p;
                List more;
                if (!parseArgument(&more))
                    return false;
                for (Node &n : more)
                    scripts->b.push_back(std::move(n));
            }
            continue;
        }
        ++p;
        List script;
        if (!parseArgument(&script))
            return false;
        if (superscript) {
            for (Node &n : script)
                scripts->b.push_back(std::move(n));
            scripts->hasSup = true;
        } else {
            scripts->c = std::move(script);
            scripts->hasSub = true;
        }
    }
}

// An argument: a group in braces, or one character or command.
bool Parser::parseArgument(List *out) {
    skipSpaces();
    if (p >= s.size())
        return fail(QStringLiteral("an argument is missing at the end"));
    if (s.at(p) == QChar('{')) {
        ++p;
        if (!parseList(out))
            return false;
        skipSpaces();
        if (p >= s.size() || s.at(p) != QChar('}'))
            return fail(QStringLiteral("a { without its }"));
        ++p;
        return true;
    }
    if (s.at(p) == QChar('}') || s.at(p) == QChar('&') || s.at(p) == QChar('^') || s.at(p) == QChar('_'))
        return fail(QStringLiteral("an argument is missing before %1").arg(s.at(p)));
    return parseAtom(out);
}

// An optional argument in [ ].
bool Parser::parseOptional(List *out, bool *given) {
    skipSpaces();
    *given = false;
    if (p >= s.size() || s.at(p) != QChar('['))
        return true;
    // The text up to the ] that closes it, outside braces.
    int braces = 0;
    qsizetype e = p + 1;
    for (; e < s.size(); ++e) {
        if (s.at(e) == QChar('{'))
            ++braces;
        else if (s.at(e) == QChar('}'))
            --braces;
        else if (s.at(e) == QChar(']') && braces == 0)
            break;
    }
    if (e >= s.size())
        return fail(QStringLiteral("a [ without its ]"));
    const QString inner = s.mid(p + 1, e - p - 1);
    Parser sub(inner);
    sub.depth = depth;
    sub.nodes = nodes;
    if (!sub.parse(out))
        return fail(sub.error);
    nodes = sub.nodes;
    p = e + 1;
    *given = true;
    return true;
}

// The text of an argument in braces, as it is.
bool Parser::parseRawArgument(QString *out) {
    skipSpaces();
    if (p >= s.size())
        return fail(QStringLiteral("an argument is missing at the end"));
    if (s.at(p) != QChar('{')) {
        *out = s.at(p);
        ++p;
        return true;
    }
    int braces = 0;
    for (qsizetype e = p; e < s.size(); ++e) {
        if (s.at(e) == QChar('\\')) {
            ++e;
            continue;
        }
        if (s.at(e) == QChar('{')) {
            ++braces;
        } else if (s.at(e) == QChar('}') && --braces == 0) {
            *out = s.mid(p + 1, e - p - 1);
            p = e + 1;
            return true;
        }
    }
    return fail(QStringLiteral("a { without its }"));
}

// A delimiter after \left, \right, \middle or \big: a character, or a command that names one.
bool Parser::parseDelimiter(QString *delimiter) {
    skipSpaces();
    if (p >= s.size())
        return fail(QStringLiteral("a delimiter is missing at the end"));
    QString d;
    if (s.at(p) == QChar('\\')) {
        const QString name = readCommand();
        if (name == QStringLiteral("{") || name == QStringLiteral("lbrace"))
            d = QStringLiteral("{");
        else if (name == QStringLiteral("}") || name == QStringLiteral("rbrace"))
            d = QStringLiteral("}");
        else if (name == QStringLiteral("|") || name == QStringLiteral("Vert") || name == QStringLiteral("lVert") ||
                 name == QStringLiteral("rVert"))
            d = QString(QChar(0x2016));
        else if (name == QStringLiteral("vert") || name == QStringLiteral("lvert") || name == QStringLiteral("rvert"))
            d = QStringLiteral("|");
        else if (name == QStringLiteral("backslash"))
            d = QStringLiteral("\\");
        else if (const Symbol *symbol = symbolTable().value(name))
            d = fromCode(symbol->code);
        else
            return fail(QStringLiteral("\\%1 is not a delimiter").arg(name));
    } else {
        d = s.at(p);
        ++p;
    }
    if (d == QStringLiteral("<"))
        d = QString(QChar(0x27E8));
    else if (d == QStringLiteral(">"))
        d = QString(QChar(0x27E9));
    if (!isDelimiterName(d))
        return fail(QStringLiteral("\"%1\" is not a delimiter").arg(d));
    *delimiter = d;
    return true;
}

// A length: 1em, 0.5ex, 3mu, 10pt, 2px, 1cm, 4mm, 1in; in em.
bool Parser::parseDimension(qreal *em) {
    QString text;
    skipSpaces();
    if (p < s.size() && s.at(p) == QChar('{')) {
        if (!parseRawArgument(&text))
            return false;
    } else {
        const qsizetype start = p;
        while (p < s.size() && (s.at(p).isDigit() || s.at(p) == QChar('.') || s.at(p) == QChar('-') ||
                                s.at(p) == QChar('+') || s.at(p) == QChar(' ')))
            ++p;
        while (p < s.size() && s.at(p).isLetter() && p - start < 30)
            ++p;
        text = s.mid(start, p - start);
    }
    static const QRegularExpression length(
        QStringLiteral("^\\s*([-+]?\\s*\\d*\\.?\\d+)\\s*(em|ex|mu|pt|px|cm|mm|in|pc|bp)\\s*$"));
    const QRegularExpressionMatch m = length.match(text);
    if (!m.hasMatch())
        return fail(QStringLiteral("not a length: \"%1\"").arg(text.trimmed()));
    const qreal n = QString(m.captured(1)).remove(QChar(' ')).toDouble();
    const QString unit = m.captured(2);
    // TeX's units, for a ten point font: an em is ten points, an ex 4.3.
    static const QHash<QString, qreal> perEm{{QStringLiteral("em"), 1.0},      {QStringLiteral("ex"), 0.431},
                                             {QStringLiteral("mu"), 1.0 / 18}, {QStringLiteral("pt"), 0.1},
                                             {QStringLiteral("px"), 0.075},    {QStringLiteral("cm"), 2.845},
                                             {QStringLiteral("mm"), 0.2845},   {QStringLiteral("in"), 7.227},
                                             {QStringLiteral("pc"), 1.2},      {QStringLiteral("bp"), 0.1004}};
    *em = std::clamp(n * perEm.value(unit), -50.0, 50.0);
    return true;
}

bool Parser::parseColor(QColor *color) {
    QString name;
    if (!parseRawArgument(&name))
        return false;
    name = name.trimmed();
    // \color[RGB]{255,0,0} and \color[HTML]{FF0000} come with a model; most come by name or as #RRGGBB.
    QColor c(name);
    if (!c.isValid() && name.size() == 6)
        c = QColor(QChar('#') + name);
    if (!c.isValid())
        return fail(QStringLiteral("not a colour: \"%1\"").arg(name));
    *color = c;
    return true;
}

// Puts the rest of the list into `group`, as \displaystyle, \color and \rm do: they last to the end of the group.
bool Parser::wrapRest(List *out, Node group) {
    List rest;
    if (!parseList(&rest))
        return false;
    group.kind = Node::Group;
    group.flag = true; // no atom of its own: its contents are part of the list around
    group.a = std::move(rest);
    out->push_back(std::move(group));
    return true;
}

bool Parser::parseAtom(List *out) {
    skipSpaces();
    if (p >= s.size())
        return true;
    const QChar c = s.at(p);
    if (c == QChar('{')) {
        Node group;
        group.kind = Node::Group;
        if (!parseArgument(&group.a))
            return false;
        return add(out, std::move(group));
    }
    if (c == QChar('\\'))
        return parseCommand(readCommand(), out);
    // A script with nothing before it ({}^{14}C has an empty group): it goes on nothing.
    if (c == QChar('^') || c == QChar('_') || c == QChar('\''))
        return parseScripts(out);
    ++p;
    Node node;
    if (c.isDigit() || (c == QChar('.') && p < s.size() && s.at(p).isDigit())) {
        // A number, in one piece: 3.14.
        QString number(c);
        while (p < s.size() &&
               (s.at(p).isDigit() || (s.at(p) == QChar('.') && p + 1 < s.size() && s.at(p + 1).isDigit()))) {
            number += s.at(p);
            ++p;
        }
        node.text = number;
        return add(out, std::move(node));
    }
    if (c == QChar('~')) {
        node.kind = Node::Space;
        node.amount = 0.25;
        return add(out, std::move(node));
    }
    if (c == QChar('#') || c == QChar('$'))
        return fail(QStringLiteral("%1 is not allowed in math").arg(c));
    if (c.isHighSurrogate() && p < s.size()) {
        node.text = QString(c) + s.at(p);
        ++p;
        return add(out, std::move(node));
    }
    node.text = c == QChar('-') ? QString(QChar(0x2212)) : c == QChar('*') ? QString(QChar(0x2217)) : QString(c);
    node.atom = atomOfCharacter(c);
    return add(out, std::move(node));
}

bool Parser::parseCommand(const QString &name, List *out) {
    if (name.isEmpty())
        return fail(QStringLiteral("a \\ at the end"));
    // A command's arguments need no braces (\sqrt\sqrt x): they nest as deeply as groups do, and count the same.
    struct Nesting {
        int &depth;
        explicit Nesting(int &d) : depth(++d) {}
        Nesting(const Nesting &) = delete;
        Nesting &operator=(const Nesting &) = delete;
        ~Nesting() { --depth; }
    } nesting(depth);
    if (depth > MaxDepth)
        return fail(QStringLiteral("the groups are nested too deeply"));
    Node node;
    // Symbols.
    if (const Symbol *symbol = symbolTable().value(name)) {
        node.text = fromCode(symbol->code);
        node.atom = symbol->atom;
        return add(out, std::move(node));
    }
    for (const Symbol &op : BigOperators) {
        if (name == QString::fromLatin1(op.name)) {
            node.kind = Node::Operator;
            node.atom = Atom::Op;
            node.text = fromCode(op.code);
            node.limits = 0;
            node.flag = false;
            node.amount = 1; // limits in display style
            return add(out, std::move(node));
        }
    }
    for (const Symbol &op : Integrals) {
        if (name == QString::fromLatin1(op.name)) {
            node.kind = Node::Operator;
            node.atom = Atom::Op;
            node.text = fromCode(op.code);
            node.amount = 0;
            return add(out, std::move(node));
        }
    }
    for (const char *function : Functions) {
        if (name == QString::fromLatin1(function)) {
            node.kind = Node::Operator;
            node.atom = Atom::Op;
            node.text = name;
            node.flag = true;
            return add(out, std::move(node));
        }
    }
    for (const char *function : LimitFunctions) {
        if (name == QString::fromLatin1(function)) {
            node.kind = Node::Operator;
            node.atom = Atom::Op;
            node.text = name == QStringLiteral("liminf")    ? QStringLiteral("lim inf")
                        : name == QStringLiteral("limsup")  ? QStringLiteral("lim sup")
                        : name == QStringLiteral("injlim")  ? QStringLiteral("inj lim")
                        : name == QStringLiteral("projlim") ? QStringLiteral("proj lim")
                                                            : name;
            node.flag = true;
            node.amount = 1;
            return add(out, std::move(node));
        }
    }
    for (const char *accent : Accents) {
        if (name == QString::fromLatin1(accent)) {
            node.kind = Node::Accent;
            node.text = name;
            return parseArgument(&node.a) && add(out, std::move(node));
        }
    }
    // Spaces.
    static const QHash<QString, qreal> spaces{{QStringLiteral(","), 3.0 / 18},
                                              {QStringLiteral("thinspace"), 3.0 / 18},
                                              {QStringLiteral(":"), 4.0 / 18},
                                              {QStringLiteral(">"), 4.0 / 18},
                                              {QStringLiteral("medspace"), 4.0 / 18},
                                              {QStringLiteral(";"), 5.0 / 18},
                                              {QStringLiteral("thickspace"), 5.0 / 18},
                                              {QStringLiteral("!"), -3.0 / 18},
                                              {QStringLiteral("negthinspace"), -3.0 / 18},
                                              {QStringLiteral("negmedspace"), -4.0 / 18},
                                              {QStringLiteral("negthickspace"), -5.0 / 18},
                                              {QStringLiteral(" "), 0.25},
                                              {QStringLiteral("enspace"), 0.5},
                                              {QStringLiteral("quad"), 1.0},
                                              {QStringLiteral("qquad"), 2.0},
                                              {QStringLiteral("enskip"), 0.5},
                                              {QStringLiteral("space"), 0.25},
                                              {QStringLiteral("nobreakspace"), 0.25}};
    if (spaces.contains(name)) {
        node.kind = Node::Space;
        node.amount = spaces.value(name);
        return add(out, std::move(node));
    }
    if (name == QStringLiteral("hspace") || name == QStringLiteral("kern") || name == QStringLiteral("mkern") ||
        name == QStringLiteral("hskip") || name == QStringLiteral("mskip")) {
        skipSpaces();
        if (p < s.size() && s.at(p) == QChar('*'))
            ++p;
        node.kind = Node::Space;
        return parseDimension(&node.amount) && add(out, std::move(node));
    }
    // Fractions and binomials.
    if (name == QStringLiteral("frac") || name == QStringLiteral("dfrac") || name == QStringLiteral("tfrac") ||
        name == QStringLiteral("cfrac") || name == QStringLiteral("binom") || name == QStringLiteral("dbinom") ||
        name == QStringLiteral("tbinom") || name == QStringLiteral("genfrac")) {
        node.kind = Node::Frac;
        node.atom = Atom::Inner;
        node.flag = !name.endsWith(QStringLiteral("binom"));
        if (name.endsWith(QStringLiteral("binom"))) {
            node.text = QStringLiteral("(");
            node.right = QStringLiteral(")");
        }
        if (name.startsWith(QChar('d')) || name == QStringLiteral("cfrac"))
            node.style = static_cast<int>(MathStyle::Display);
        else if (name.startsWith(QChar('t')))
            node.style = static_cast<int>(MathStyle::Text);
        return parseArgument(&node.a) && parseArgument(&node.b) && add(out, std::move(node));
    }
    if (name == QStringLiteral("sqrt")) {
        node.kind = Node::Sqrt;
        bool index = false;
        return parseOptional(&node.b, &index) && parseArgument(&node.a) && add(out, std::move(node));
    }
    // Delimiters that grow: \left ... \middle ... \right.
    if (name == QStringLiteral("left")) {
        node.kind = Node::Delimited;
        node.atom = Atom::Inner;
        if (!parseDelimiter(&node.text))
            return false;
        for (;;) {
            List part;
            if (!parseList(&part))
                return false;
            for (Node &n : part)
                node.a.push_back(std::move(n));
            const QString command = peekCommand();
            if (command == QStringLiteral("middle")) {
                readCommand();
                Node middle;
                middle.kind = Node::BigDelim;
                middle.atom = Atom::Rel;
                middle.amount = -1; // as tall as the group
                if (!parseDelimiter(&middle.text))
                    return false;
                node.a.push_back(std::move(middle));
                continue;
            }
            if (command != QStringLiteral("right"))
                return fail(QStringLiteral("a \\left without its \\right"));
            readCommand();
            return parseDelimiter(&node.right) && add(out, std::move(node));
        }
    }
    if (name == QStringLiteral("right"))
        return fail(QStringLiteral("a \\right without its \\left"));
    // \big( and its kin: delimiters of fixed sizes.
    static const QRegularExpression big(QStringLiteral("^(big|Big|bigg|Bigg)([lmr]?)$"));
    const QRegularExpressionMatch bigMatch = big.match(name);
    if (bigMatch.hasMatch()) {
        static const QHash<QString, qreal> heights{{QStringLiteral("big"), 1.2},
                                                   {QStringLiteral("Big"), 1.8},
                                                   {QStringLiteral("bigg"), 2.4},
                                                   {QStringLiteral("Bigg"), 3.0}};
        node.kind = Node::BigDelim;
        node.amount = heights.value(bigMatch.captured(1));
        const QString side = bigMatch.captured(2);
        node.atom = side == QStringLiteral("l")   ? Atom::Open
                    : side == QStringLiteral("r") ? Atom::Close
                    : side == QStringLiteral("m") ? Atom::Rel
                                                  : Atom::Ord;
        return parseDelimiter(&node.text) && add(out, std::move(node));
    }
    if (name == QStringLiteral("begin"))
        return parseEnvironment(out);
    if (name == QStringLiteral("end"))
        return fail(QStringLiteral("an \\end without its \\begin"));
    // Fonts: \mathbf{x} for its argument, \bf for the rest of the group.
    static const QHash<QString, Font> fonts{{QStringLiteral("mathrm"), Font::Roman},
                                            {QStringLiteral("mathit"), Font::Italic},
                                            {QStringLiteral("mathnormal"), Font::Default},
                                            {QStringLiteral("mathbf"), Font::Bold},
                                            {QStringLiteral("boldsymbol"), Font::BoldItalic},
                                            {QStringLiteral("bm"), Font::BoldItalic},
                                            {QStringLiteral("mathbb"), Font::Blackboard},
                                            {QStringLiteral("Bbb"), Font::Blackboard},
                                            {QStringLiteral("mathcal"), Font::Calligraphic},
                                            {QStringLiteral("mathscr"), Font::Calligraphic},
                                            {QStringLiteral("mathfrak"), Font::Fraktur},
                                            {QStringLiteral("mathsf"), Font::Sans},
                                            {QStringLiteral("mathtt"), Font::Mono}};
    if (fonts.contains(name)) {
        node.kind = Node::Group;
        node.font = fonts.value(name);
        return parseArgument(&node.a) && add(out, std::move(node));
    }
    static const QHash<QString, Font> switches{
        {QStringLiteral("rm"), Font::Roman}, {QStringLiteral("it"), Font::Italic},
        {QStringLiteral("bf"), Font::Bold},  {QStringLiteral("cal"), Font::Calligraphic},
        {QStringLiteral("sf"), Font::Sans},  {QStringLiteral("tt"), Font::Mono}};
    if (switches.contains(name)) {
        node.font = switches.value(name);
        return wrapRest(out, std::move(node));
    }
    static const QHash<QString, MathStyle> styles{{QStringLiteral("displaystyle"), MathStyle::Display},
                                                  {QStringLiteral("textstyle"), MathStyle::Text},
                                                  {QStringLiteral("scriptstyle"), MathStyle::Script},
                                                  {QStringLiteral("scriptscriptstyle"), MathStyle::ScriptScript}};
    if (styles.contains(name)) {
        node.style = static_cast<int>(styles.value(name));
        return wrapRest(out, std::move(node));
    }
    // Text.
    static const QHash<QString, Font> texts{
        {QStringLiteral("text"), Font::Text},       {QStringLiteral("textrm"), Font::Text},
        {QStringLiteral("textnormal"), Font::Text}, {QStringLiteral("mbox"), Font::Text},
        {QStringLiteral("hbox"), Font::Text},       {QStringLiteral("textup"), Font::Text},
        {QStringLiteral("textbf"), Font::TextBold}, {QStringLiteral("textit"), Font::TextItalic},
        {QStringLiteral("emph"), Font::TextItalic}, {QStringLiteral("textsf"), Font::Text},
        {QStringLiteral("texttt"), Font::Mono}};
    if (texts.contains(name)) {
        QString text;
        if (!parseRawArgument(&text))
            return false;
        node.kind = Node::Text;
        node.font = texts.value(name);
        // \text{if $x > 0$}: math inside the text.
        static const QRegularExpression escapes(QStringLiteral("\\\\([{}$%&#_ ])"));
        const QStringList parts = text.split(QChar('$'));
        for (qsizetype i = 0; i < parts.size(); ++i) {
            if (i % 2 == 0) {
                Node piece = node;
                piece.text = QString(parts.at(i)).replace(escapes, QStringLiteral("\\1"));
                piece.text.replace(QStringLiteral("~"), QStringLiteral(" "));
                piece.text.replace(QStringLiteral("``"), QString(QChar(0x201C)));
                piece.text.replace(QStringLiteral("''"), QString(QChar(0x201D)));
                piece.text.replace(QStringLiteral("--"), QString(QChar(0x2013)));
                if (!piece.text.isEmpty() && !add(out, std::move(piece)))
                    return false;
                continue;
            }
            Parser inner(parts.at(i));
            inner.depth = depth + 1;
            List math;
            if (!inner.parse(&math))
                return fail(inner.error);
            Node group;
            group.kind = Node::Group;
            group.style = static_cast<int>(MathStyle::Text);
            group.a = std::move(math);
            if (!add(out, std::move(group)))
                return false;
        }
        return true;
    }
    if (name == QStringLiteral("operatorname") || name == QStringLiteral("mathop")) {
        node.kind = Node::Operator;
        node.atom = Atom::Op;
        node.flag = true;
        const bool star = p > 0 && s.at(p - 1) == QChar('*');
        node.amount = star ? 1 : 0;
        if (!parseRawArgument(&node.text))
            return false;
        node.text.remove(QChar('\\'));
        return add(out, std::move(node));
    }
    // Colours.
    if (name == QStringLiteral("color")) {
        skipSpaces();
        if (p < s.size() && s.at(p) == QChar('['))
            p = std::max(p, s.indexOf(QChar(']'), p) + 1);
        if (!parseColor(&node.color))
            return false;
        return wrapRest(out, std::move(node));
    }
    if (name == QStringLiteral("textcolor")) {
        node.kind = Node::Group;
        skipSpaces();
        if (p < s.size() && s.at(p) == QChar('['))
            p = std::max(p, s.indexOf(QChar(']'), p) + 1);
        return parseColor(&node.color) && parseArgument(&node.a) && add(out, std::move(node));
    }
    if (name == QStringLiteral("colorbox")) {
        // The background is not drawn: the text is, in a frame.
        QColor background;
        node.kind = Node::Boxed;
        node.color = QColor();
        if (!parseColor(&background))
            return false;
        QString text;
        if (!parseRawArgument(&text))
            return false;
        Node inner;
        inner.kind = Node::Text;
        inner.font = Font::Text;
        inner.text = text;
        node.a.push_back(inner);
        node.color = background;
        return add(out, std::move(node));
    }
    if (name == QStringLiteral("boxed") || name == QStringLiteral("fbox")) {
        node.kind = Node::Boxed;
        return parseArgument(&node.a) && add(out, std::move(node));
    }
    if (name == QStringLiteral("phantom") || name == QStringLiteral("vphantom") || name == QStringLiteral("hphantom")) {
        node.kind = Node::Phantom;
        node.amount = name == QStringLiteral("vphantom") ? 1 : name == QStringLiteral("hphantom") ? 2 : 0;
        return parseArgument(&node.a) && add(out, std::move(node));
    }
    if (name == QStringLiteral("smash") || name == QStringLiteral("mathstrut") || name == QStringLiteral("strut") ||
        name == QStringLiteral("ensuremath") || name == QStringLiteral("mathord") ||
        name == QStringLiteral("displaylimits")) {
        if (name == QStringLiteral("mathstrut") || name == QStringLiteral("strut")) {
            node.kind = Node::Phantom;
            node.amount = 1;
            Node paren;
            paren.text = QStringLiteral("(");
            node.a.push_back(paren);
            return add(out, std::move(node));
        }
        if (name == QStringLiteral("displaylimits"))
            return true;
        node.kind = Node::Group;
        return parseArgument(&node.a) && add(out, std::move(node));
    }
    static const QHash<QString, Atom> atomCommands{
        {QStringLiteral("mathbin"), Atom::Bin},     {QStringLiteral("mathrel"), Atom::Rel},
        {QStringLiteral("mathopen"), Atom::Open},   {QStringLiteral("mathclose"), Atom::Close},
        {QStringLiteral("mathpunct"), Atom::Punct}, {QStringLiteral("mathinner"), Atom::Inner}};
    if (atomCommands.contains(name)) {
        node.kind = Node::Group;
        node.atom = atomCommands.value(name);
        return parseArgument(&node.a) && add(out, std::move(node));
    }
    if (name == QStringLiteral("not")) {
        node.kind = Node::Not;
        node.atom = Atom::Rel;
        if (!parseArgument(&node.a))
            return false;
        if (node.a.size() == 1)
            node.atom = node.a.front().atom;
        // \not= and \not\in have glyphs of their own.
        if (node.a.size() == 1 && node.a.front().kind == Node::Char) {
            static const QHash<QString, char32_t> negated{
                {QStringLiteral("="), 0x2260}, {fromCode(0x2208), 0x2209},    {fromCode(0x2261), 0x2262},
                {QStringLiteral("<"), 0x226E}, {QStringLiteral(">"), 0x226F}, {fromCode(0x2264), 0x2270},
                {fromCode(0x2265), 0x2271},    {fromCode(0x2282), 0x2284},    {fromCode(0x2283), 0x2285},
                {fromCode(0x2286), 0x2288},    {fromCode(0x2287), 0x2289},    {fromCode(0x223C), 0x2241},
                {fromCode(0x2248), 0x2249},    {fromCode(0x2245), 0x2247}};
            const QString text = node.a.front().text;
            if (negated.contains(text)) {
                Node glyph;
                glyph.text = fromCode(negated.value(text));
                glyph.atom = Atom::Rel;
                return add(out, std::move(glyph));
            }
        }
        return add(out, std::move(node));
    }
    if (name == QStringLiteral("cancel") || name == QStringLiteral("bcancel") || name == QStringLiteral("xcancel")) {
        node.kind = Node::Not;
        node.text = name;
        return parseArgument(&node.a) && add(out, std::move(node));
    }
    if (name == QStringLiteral("overset") || name == QStringLiteral("underset") || name == QStringLiteral("stackrel")) {
        node.kind = Node::Stack;
        List mark;
        if (!parseArgument(&mark) || !parseArgument(&node.a))
            return false;
        (name == QStringLiteral("underset") ? node.c : node.b) = std::move(mark);
        node.atom = name == QStringLiteral("stackrel") ? Atom::Rel : Atom::Ord;
        if (node.a.size() == 1 && name != QStringLiteral("stackrel"))
            node.atom = node.a.front().atom;
        return add(out, std::move(node));
    }
    if (name == QStringLiteral("overbrace") || name == QStringLiteral("underbrace")) {
        node.kind = Node::Brace;
        node.text = name == QStringLiteral("overbrace") ? QStringLiteral("over") : QStringLiteral("under");
        node.amount = 1; // its script goes over or under it
        return parseArgument(&node.a) && add(out, std::move(node));
    }
    if (name == QStringLiteral("xrightarrow") || name == QStringLiteral("xleftarrow") ||
        name == QStringLiteral("xleftrightarrow") || name == QStringLiteral("xRightarrow") ||
        name == QStringLiteral("xLeftarrow") || name == QStringLiteral("xmapsto")) {
        node.kind = Node::XArrow;
        node.atom = Atom::Rel;
        node.text = name.mid(1);
        bool under = false;
        return parseOptional(&node.c, &under) && parseArgument(&node.b) && add(out, std::move(node));
    }
    if (name == QStringLiteral("substack")) {
        node.kind = Node::Matrix;
        node.environment = QStringLiteral("substack");
        skipSpaces();
        if (p >= s.size() || s.at(p) != QChar('{'))
            return fail(QStringLiteral("\\substack needs its lines in { }"));
        ++p;
        if (!parseRows(&node.rows, &node.hlines, true))
            return false;
        skipSpaces();
        if (p >= s.size() || s.at(p) != QChar('}'))
            return fail(QStringLiteral("a { without its }"));
        ++p;
        return add(out, std::move(node));
    }
    // mod: \bmod a binary operation, \pmod{n} and \pod{n} in parentheses, \mod with space before it.
    if (name == QStringLiteral("bmod") || name == QStringLiteral("mod") || name == QStringLiteral("pmod") ||
        name == QStringLiteral("pod")) {
        Node op;
        op.kind = Node::Operator;
        op.flag = true;
        op.atom = name == QStringLiteral("bmod") ? Atom::Bin : Atom::Ord;
        op.text = QStringLiteral("mod");
        if (name != QStringLiteral("bmod")) {
            Node space;
            space.kind = Node::Space;
            space.amount = name == QStringLiteral("mod") ? 1.0 : 0.5;
            if (!add(out, space))
                return false;
        }
        if (name == QStringLiteral("bmod") || name == QStringLiteral("mod")) {
            if (!add(out, op))
                return false;
            if (name == QStringLiteral("mod")) {
                Node thin;
                thin.kind = Node::Space;
                thin.amount = 6.0 / 18;
                return add(out, thin);
            }
            return true;
        }
        Node group;
        group.kind = Node::Group;
        Node open;
        open.text = QStringLiteral("(");
        open.atom = Atom::Open;
        group.a.push_back(open);
        if (name == QStringLiteral("pmod")) {
            group.a.push_back(op);
            Node thin;
            thin.kind = Node::Space;
            thin.amount = 6.0 / 18;
            group.a.push_back(thin);
        }
        List argument;
        if (!parseArgument(&argument))
            return false;
        for (Node &n : argument)
            group.a.push_back(std::move(n));
        Node close;
        close.text = QStringLiteral(")");
        close.atom = Atom::Close;
        group.a.push_back(close);
        return add(out, std::move(group));
    }
    if (name == QStringLiteral("tag")) {
        QString text;
        if (!parseRawArgument(&text))
            return false;
        const bool star = p > 0 && s.indexOf(QStringLiteral("\\tag*"), 0) >= 0;
        tag = star ? text : QStringLiteral("(") + text + QStringLiteral(")");
        return true;
    }
    if (name == QStringLiteral("label")) {
        QString ignored;
        return parseRawArgument(&ignored);
    }
    if (name == QStringLiteral("nonumber") || name == QStringLiteral("notag") || name == QStringLiteral("limits") ||
        name == QStringLiteral("nolimits") || name == QStringLiteral("allowbreak") ||
        name == QStringLiteral("nolinebreak") || name == QStringLiteral("relax") || name == QStringLiteral("newline"))
        return true;
    if (name.size() == 1 && !name.at(0).isLetter()) {
        // \{ and the other characters that a backslash makes plain.
        node.text = name;
        node.atom = atomOfCharacter(name.at(0));
        return add(out, std::move(node));
    }
    return fail(QStringLiteral("unknown command \\%1").arg(name));
}

// \begin{name} ... \end{name}: matrices, cases, aligned and gathered equations and arrays.
bool Parser::parseEnvironment(List *out) {
    QString name;
    if (!parseRawArgument(&name))
        return false;
    name = name.trimmed();
    static const QStringList known{
        QStringLiteral("matrix"),      QStringLiteral("pmatrix"),   QStringLiteral("bmatrix"),
        QStringLiteral("Bmatrix"),     QStringLiteral("vmatrix"),   QStringLiteral("Vmatrix"),
        QStringLiteral("smallmatrix"), QStringLiteral("cases"),     QStringLiteral("dcases"),
        QStringLiteral("rcases"),      QStringLiteral("aligned"),   QStringLiteral("align"),
        QStringLiteral("align*"),      QStringLiteral("alignat"),   QStringLiteral("alignat*"),
        QStringLiteral("alignedat"),   QStringLiteral("gathered"),  QStringLiteral("gather"),
        QStringLiteral("gather*"),     QStringLiteral("split"),     QStringLiteral("equation"),
        QStringLiteral("equation*"),   QStringLiteral("array"),     QStringLiteral("darray"),
        QStringLiteral("subarray"),    QStringLiteral("multline"),  QStringLiteral("multline*"),
        QStringLiteral("eqnarray"),    QStringLiteral("eqnarray*"), QStringLiteral("CD")};
    if (!known.contains(name))
        return fail(QStringLiteral("unknown environment %1").arg(name));
    if (name == QStringLiteral("CD"))
        return fail(QStringLiteral("commutative diagrams (CD) are not drawn"));
    Node node;
    node.kind = Node::Matrix;
    node.atom = Atom::Ord;
    node.environment = name;
    if (name.contains(QStringLiteral("array"))) {
        QString columns;
        if (!parseRawArgument(&columns))
            return false;
        node.columns = columns.remove(QChar(' '));
    } else if (name.startsWith(QStringLiteral("alignat")) || name == QStringLiteral("alignedat")) {
        QString count;
        if (!parseRawArgument(&count))
            return false;
    }
    if (!parseRows(&node.rows, &node.hlines, true))
        return false;
    if (peekCommand() != QStringLiteral("end"))
        return fail(QStringLiteral("\\begin{%1} without its \\end").arg(name));
    readCommand();
    QString end;
    if (!parseRawArgument(&end))
        return false;
    if (end.trimmed() != name)
        return fail(QStringLiteral("\\begin{%1} ends with \\end{%2}").arg(name, end.trimmed()));
    return add(out, std::move(node));
}

// ---- Laying out ----

constexpr qreal StyleScale[] = {1.0, 1.0, 0.7, 0.5};

qreal scaleOf(MathStyle style) { return StyleScale[static_cast<int>(style)]; }

bool isScriptStyle(MathStyle style) { return style == MathStyle::Script || style == MathStyle::ScriptScript; }

// The style of scripts in `style`.
MathStyle scriptStyle(MathStyle style) {
    return style == MathStyle::Display || style == MathStyle::Text ? MathStyle::Script : MathStyle::ScriptScript;
}

// The style of the numerator and the denominator of a fraction in `style`.
MathStyle fractionStyle(MathStyle style) {
    switch (style) {
    case MathStyle::Display:
        return MathStyle::Text;
    case MathStyle::Text:
        return MathStyle::Script;
    default:
        return MathStyle::ScriptScript;
    }
}

// A piece of the drawing, in the coordinates of its box: the origin is the left end of the baseline, y grows down.
struct Prim {
    QPainterPath path;
    qreal stroke = 0; // the width of the pen it is drawn with; 0: filled
    QColor color;     // invalid: the colour of the formula
};

struct Box {
    qreal width = 0;
    qreal ascent = 0;
    qreal descent = 0;
    qreal italic = 0; // how far the ink of a slanted glyph reaches past the width
    std::vector<Prim> prims;

    // Adds `box` with the left end of its baseline at (x, down).
    void add(const Box &box, qreal x, qreal down) {
        for (const Prim &prim : box.prims)
            prims.push_back(Prim{prim.path.translated(x, down), prim.stroke, prim.color});
        ascent = std::max(ascent, box.ascent - down);
        descent = std::max(descent, box.descent + down);
    }
    // Adds a shape, and makes the box tall and deep enough for it.
    void fill(const QPainterPath &path, const QColor &color) {
        prims.push_back(Prim{path, 0, color});
        cover(path.boundingRect());
    }
    void stroke(const QPainterPath &path, qreal pen, const QColor &color) {
        prims.push_back(Prim{path, pen, color});
        cover(path.boundingRect().adjusted(-pen / 2, -pen / 2, pen / 2, pen / 2));
    }
    void cover(const QRectF &r) {
        ascent = std::max(ascent, -r.top());
        descent = std::max(descent, r.bottom());
    }
};

QPainterPath rectPath(qreal x, qreal y, qreal w, qreal h) {
    QPainterPath path;
    path.addRect(QRectF(x, y, w, h));
    return path;
}

QPainterPath linePath(const QPointF &a, const QPointF &b) {
    QPainterPath path;
    path.moveTo(a);
    path.lineTo(b);
    return path;
}

// The letters of the alphabets of Unicode's mathematical symbols, which math fonts have: 𝑥 for an italic x, ℝ for a
// blackboard R. The letters of some alphabets were in Unicode before the others and are elsewhere.
char32_t styledCharacter(char32_t c, Font font) {
    const bool upper = c >= 'A' && c <= 'Z';
    const bool lower = c >= 'a' && c <= 'z';
    const bool digit = c >= '0' && c <= '9';
    const bool greekUpper = c >= 0x391 && c <= 0x3A9 && c != 0x3A2;
    const bool greekLower = c >= 0x3B1 && c <= 0x3C9;
    static const QHash<char32_t, char32_t> greekVariantsItalic{{0x3F5, 0x1D716}, {0x3D1, 0x1D717}, {0x3F0, 0x1D718},
                                                               {0x3D5, 0x1D719}, {0x3F1, 0x1D71A}, {0x3D6, 0x1D71B}};
    const auto from = [&](char32_t upperBase, char32_t lowerBase) -> char32_t {
        if (upper)
            return upperBase + (c - 'A');
        return lowerBase + (c - 'a');
    };
    switch (font) {
    case Font::Default:
    case Font::Italic:
        if (c == 'h')
            return 0x210E;
        if (upper || lower)
            return from(0x1D434, 0x1D44E);
        if (greekLower)
            return 0x1D6FC + (c - 0x3B1);
        if (greekUpper && font == Font::Italic)
            return 0x1D6E2 + (c - 0x391);
        return greekVariantsItalic.value(c, c);
    case Font::Bold:
        if (upper || lower)
            return from(0x1D400, 0x1D41A);
        if (digit)
            return 0x1D7CE + (c - '0');
        if (greekUpper)
            return 0x1D6A8 + (c - 0x391);
        if (greekLower)
            return 0x1D6C2 + (c - 0x3B1);
        return c;
    case Font::BoldItalic:
        if (upper || lower)
            return from(0x1D468, 0x1D482);
        if (digit)
            return 0x1D7CE + (c - '0');
        if (greekUpper)
            return 0x1D71C + (c - 0x391);
        if (greekLower)
            return 0x1D736 + (c - 0x3B1);
        return c;
    case Font::Blackboard: {
        static const QHash<char32_t, char32_t> held{{'C', 0x2102}, {'H', 0x210D}, {'N', 0x2115}, {'P', 0x2119},
                                                    {'Q', 0x211A}, {'R', 0x211D}, {'Z', 0x2124}};
        if (held.contains(c))
            return held.value(c);
        if (digit)
            return 0x1D7D8 + (c - '0');
        return upper || lower ? from(0x1D538, 0x1D552) : c;
    }
    case Font::Calligraphic: {
        static const QHash<char32_t, char32_t> held{{'B', 0x212C}, {'E', 0x2130}, {'F', 0x2131}, {'H', 0x210B},
                                                    {'I', 0x2110}, {'L', 0x2112}, {'M', 0x2133}, {'R', 0x211B},
                                                    {'e', 0x212F}, {'g', 0x210A}, {'o', 0x2134}};
        if (held.contains(c))
            return held.value(c);
        return upper || lower ? from(0x1D49C, 0x1D4B6) : c;
    }
    case Font::Fraktur: {
        static const QHash<char32_t, char32_t> held{
            {'C', 0x212D}, {'H', 0x210C}, {'I', 0x2111}, {'R', 0x211C}, {'Z', 0x2128}};
        if (held.contains(c))
            return held.value(c);
        return upper || lower ? from(0x1D504, 0x1D51E) : c;
    }
    case Font::Sans:
        if (digit)
            return 0x1D7E2 + (c - '0');
        return upper || lower ? from(0x1D5A0, 0x1D5BA) : c;
    case Font::Mono:
        if (digit)
            return 0x1D7F6 + (c - '0');
        return upper || lower ? from(0x1D670, 0x1D68A) : c;
    default:
        return c;
    }
}

// The family that formulas are drawn in: an OpenType math font if the system has one (it has the alphabets above),
// or a serif font.
struct MathFamily {
    QString name;
    bool math = false;
};

const MathFamily &mathFamily() {
    static const MathFamily family = [] {
        static const char *const maths[] = {"Latin Modern Math",    "STIX Two Math",         "Libertinus Math",
                                            "TeX Gyre Termes Math", "TeX Gyre Pagella Math", "DejaVu Math TeX Gyre",
                                            "Cambria Math",         "Noto Sans Math",        "STIX Math"};
        for (const char *name : maths) {
            if (QFontDatabase::hasFamily(QString::fromLatin1(name)))
                return MathFamily{QString::fromLatin1(name), true};
        }
        static const char *const serifs[] = {"DejaVu Serif", "Noto Serif", "Liberation Serif", "Times New Roman",
                                             "FreeSerif"};
        for (const char *name : serifs) {
            if (QFontDatabase::hasFamily(QString::fromLatin1(name)))
                return MathFamily{QString::fromLatin1(name), false};
        }
        return MathFamily{QStringLiteral("serif"), false};
    }();
    return family;
}

qreal pixelsOf(const QFont &font) {
    if (font.pixelSize() > 0)
        return font.pixelSize();
    return std::max<qreal>(1, std::round(font.pointSizeF() * 96.0 / 72.0));
}

class Typesetter {
public:
    explicit Typesetter(const QFont &text) : m_text(text), m_em(pixelsOf(text)) {}

    Box list(const List &nodes, MathStyle style, Font font, const QColor &color);
    qreal em(MathStyle style) const { return m_em * scaleOf(style); }
    qreal axis(MathStyle style) const { return 0.25 * em(style); }
    // The thickness of a fraction's rule and of the lines of radicals and accents.
    qreal rule(MathStyle style) const { return std::max(0.05 * em(style), 0.6); }

private:
    struct Item {
        Box box;
        Atom atom = Atom::Ord;
        bool space = false; // a space, which no atom is next to
        MathStyle style = MathStyle::Text;
    };
    void collect(const List &nodes, MathStyle style, Font font, const QColor &color, std::vector<Item> *items);
    Box node(const Node &n, MathStyle style, Font font, const QColor &color);
    QFont fontAt(qreal pixels, Font font) const;
    Box glyphs(const QString &text, const QFont &font, const QColor &color) const;
    Box character(const Node &n, MathStyle style, Font font, const QColor &color) const;
    Box text(const Node &n, MathStyle style, const QColor &color) const;
    Box op(const Node &n, MathStyle style, const QColor &color) const;
    Box scripts(const Node &n, MathStyle style, Font font, const QColor &color);
    Box limits(const Box &base, const Box *over, const Box *under, MathStyle style) const;
    Box fraction(const Node &n, MathStyle style, Font font, const QColor &color);
    Box radical(const Node &n, MathStyle style, Font font, const QColor &color);
    Box accent(const Node &n, MathStyle style, Font font, const QColor &color);
    Box delimited(const Node &n, MathStyle style, Font font, const QColor &color);
    Box matrix(const Node &n, MathStyle style, Font font, const QColor &color);
    Box xarrow(const Node &n, MathStyle style, Font font, const QColor &color);
    Box brace(const Box &body, bool over, MathStyle style, const QColor &color) const;
    // A delimiter about `height` tall, centred on the axis: the glyph if that is tall enough, else drawn.
    Box delimiter(const QString &d, qreal height, MathStyle style, const QColor &color) const;
    Box around(const Box &inner, const QString &left, const QString &right, MathStyle style, const QColor &color) const;

    QFont m_text;
    qreal m_em;
    std::vector<qreal> m_middle; // the height of the \middle delimiters of the \left ... \right being laid out
};

QFont Typesetter::fontAt(qreal pixels, Font font) const {
    const MathFamily &family = mathFamily();
    QFont f(family.name);
    f.setPixelSize(std::max(1, static_cast<int>(std::lround(pixels))));
    switch (font) {
    case Font::Text:
        break;
    case Font::TextBold:
        f = m_text;
        f.setPixelSize(std::max(1, static_cast<int>(std::lround(pixels))));
        f.setBold(true);
        break;
    case Font::TextItalic:
        f = m_text;
        f.setPixelSize(std::max(1, static_cast<int>(std::lround(pixels))));
        f.setItalic(true);
        break;
    case Font::Mono:
        if (!family.math)
            f.setFamily(QStringLiteral("monospace"));
        break;
    case Font::Sans:
        if (!family.math)
            f.setFamily(QStringLiteral("sans-serif"));
        break;
    case Font::Default:
    case Font::Italic:
        // Without a math font, the italic of the serif.
        if (!family.math)
            f.setItalic(true);
        break;
    case Font::Bold:
        if (!family.math)
            f.setBold(true);
        break;
    case Font::BoldItalic:
        if (!family.math) {
            f.setBold(true);
            f.setItalic(true);
        }
        break;
    default:
        break;
    }
    return f;
}

// The glyphs of `text` as outlines, each from `font` or, if it has none for it, from the font of the text around.
Box Typesetter::glyphs(const QString &text, const QFont &font, const QColor &color) const {
    Box box;
    const QFontMetricsF metrics(font);
    QFont fallback = m_text;
    fallback.setPixelSize(font.pixelSize());
    fallback.setItalic(font.italic());
    fallback.setBold(font.bold());
    const QFontMetricsF fallbackMetrics(fallback);
    QPainterPath path;
    qreal x = 0;
    for (qsizetype i = 0; i < text.size(); ++i) {
        QString ch(text.at(i));
        if (text.at(i).isHighSurrogate() && i + 1 < text.size()) {
            ch += text.at(i + 1);
            ++i;
        }
        QPainterPath glyph;
        glyph.addText(QPointF(x, 0), font, ch);
        qreal advance = metrics.horizontalAdvance(ch);
        if (glyph.isEmpty() && !ch.at(0).isSpace()) {
            QPainterPath other;
            other.addText(QPointF(x, 0), fallback, ch);
            if (!other.isEmpty()) {
                glyph = other;
                advance = fallbackMetrics.horizontalAdvance(ch);
            }
        }
        path.addPath(glyph);
        x += advance;
    }
    box.width = x;
    if (!path.isEmpty()) {
        const QRectF ink = path.boundingRect();
        box.ascent = std::max<qreal>(0, -ink.top());
        box.descent = std::max<qreal>(0, ink.bottom());
        box.italic = std::max<qreal>(0, ink.right() - x);
        box.prims.push_back(Prim{path, 0, color});
    }
    return box;
}

Box Typesetter::character(const Node &n, MathStyle style, Font font, const QColor &color) const {
    QString text;
    const bool math = mathFamily().math;
    // Capital Greek letters are upright, as are digits and symbols, unless the font says otherwise.
    for (const char32_t c : n.text.toUcs4())
        text += fromCode(math ? styledCharacter(c, font) : c);
    Font shape = font;
    if (!math && font == Font::Default) {
        // Without a math font, only Latin and Greek letters are italic.
        const char32_t first = n.text.toUcs4().value(0);
        const bool letter =
            (first >= 'a' && first <= 'z') || (first >= 'A' && first <= 'Z') || (first >= 0x3B1 && first <= 0x3C9);
        if (!letter)
            shape = Font::Roman;
    }
    return glyphs(text, fontAt(em(style), shape), color);
}

Box Typesetter::text(const Node &n, MathStyle style, const QColor &color) const {
    return glyphs(n.text, fontAt(em(style), n.font), color);
}

// A big operator, larger in display style and centred on the axis, or the name of a function.
Box Typesetter::op(const Node &n, MathStyle style, const QColor &color) const {
    if (n.flag)
        return glyphs(n.text, fontAt(em(style), Font::Roman), color);
    const bool integral = n.amount == 0;
    const qreal size = style == MathStyle::Display ? (integral ? 2.0 : 1.6) : (integral ? 1.3 : 1.15);
    Box glyph = glyphs(n.text, fontAt(em(style) * size, Font::Roman), color);
    if (glyph.prims.empty())
        return glyph;
    // Centred on the axis.
    const qreal shift = (glyph.ascent - glyph.descent) / 2 - axis(style);
    Box box;
    box.width = glyph.width;
    box.italic = glyph.italic;
    box.add(glyph, 0, shift);
    return box;
}

// The spaces between atoms, from the table of The TeXbook: 0 none; a thin; b thin, c medium and d thick, but not in
// scripts.
qreal spaceBetween(Atom left, Atom right, MathStyle style, qreal em) {
    static const char *const table[] = {"0acd000b", "aa0d000b", "cc00c00c", "dd00d00d",
                                        "00000000", "0acd000b", "bb0bbbbb", "bacdb0bb"};
    const char code = table[static_cast<int>(left)][static_cast<int>(right)];
    const bool script = isScriptStyle(style);
    switch (code) {
    case 'a':
        return em * 3 / 18;
    case 'b':
        return script ? 0 : em * 3 / 18;
    case 'c':
        return script ? 0 : em * 4 / 18;
    case 'd':
        return script ? 0 : em * 5 / 18;
    default:
        return 0;
    }
}

void Typesetter::collect(const List &nodes, MathStyle style, Font font, const QColor &color, std::vector<Item> *items) {
    for (const Node &n : nodes) {
        // \color, \displaystyle and \rm change the rest of their group, and are no atoms themselves.
        if (n.kind == Node::Group && n.flag) {
            collect(n.a, n.style >= 0 ? static_cast<MathStyle>(n.style) : style,
                    n.font != Font::Default ? n.font : font, n.color.isValid() ? n.color : color, items);
            continue;
        }
        Item item;
        item.style = style;
        item.atom = n.atom;
        item.space = n.kind == Node::Space;
        item.box = node(n, style, font, color);
        items->push_back(std::move(item));
    }
}

Box Typesetter::list(const List &nodes, MathStyle style, Font font, const QColor &color) {
    std::vector<Item> items;
    collect(nodes, style, font, color, &items);
    // A binary operation with nothing to work on, at the start or after another operation, a relation, an opening
    // or punctuation, is an ordinary symbol: the minus of -1. So is one before a relation, a closing or
    // punctuation, or at the end.
    Item *previous = nullptr;
    for (Item &item : items) {
        if (item.space)
            continue;
        if (item.atom == Atom::Bin &&
            (!previous || previous->atom == Atom::Bin || previous->atom == Atom::Op || previous->atom == Atom::Rel ||
             previous->atom == Atom::Open || previous->atom == Atom::Punct))
            item.atom = Atom::Ord;
        if ((item.atom == Atom::Rel || item.atom == Atom::Close || item.atom == Atom::Punct) && previous &&
            previous->atom == Atom::Bin)
            previous->atom = Atom::Ord;
        previous = &item;
    }
    if (previous && previous->atom == Atom::Bin)
        previous->atom = Atom::Ord;
    Box box;
    qreal x = 0;
    previous = nullptr;
    for (Item &item : items) {
        if (!item.space && previous)
            x += spaceBetween(previous->atom, item.atom, item.style, em(item.style));
        box.add(item.box, x, 0);
        x += item.box.width;
        if (!item.space)
            previous = &item;
    }
    box.width = x;
    if (!items.empty())
        box.italic = items.back().box.italic;
    return box;
}

Box Typesetter::node(const Node &n, MathStyle style, Font font, const QColor &color) {
    switch (n.kind) {
    case Node::Char:
        return character(n, style, font, color);
    case Node::Text:
        return text(n, style, color);
    case Node::Space: {
        Box box;
        box.width = n.amount * em(style);
        return box;
    }
    case Node::Group:
        return list(n.a, n.style >= 0 ? static_cast<MathStyle>(n.style) : style,
                    n.font != Font::Default ? n.font : font, n.color.isValid() ? n.color : color);
    case Node::Operator:
        return op(n, style, color);
    case Node::Scripts:
        return scripts(n, style, font, color);
    case Node::Frac:
        return fraction(n, style, font, color);
    case Node::Sqrt:
        return radical(n, style, font, color);
    case Node::Accent:
        return accent(n, style, font, color);
    case Node::Delimited:
        return delimited(n, style, font, color);
    case Node::BigDelim: {
        const qreal height = n.amount < 0 ? (m_middle.empty() ? em(style) : m_middle.back()) : n.amount * em(style);
        return delimiter(n.text, height, style, color);
    }
    case Node::Matrix:
        return matrix(n, style, font, color);
    case Node::XArrow:
        return xarrow(n, style, font, color);
    case Node::Brace:
        return brace(list(n.a, style, font, color), n.text == QStringLiteral("over"), style, color);
    case Node::Boxed: {
        const Box inner = list(n.a, style, font, color);
        const qreal pad = 0.25 * em(style);
        const qreal t = rule(style);
        Box box;
        box.width = inner.width + 2 * pad + 2 * t;
        const QRectF frame(t / 2, -inner.ascent - pad - t / 2, inner.width + 2 * pad + t,
                           inner.ascent + inner.descent + 2 * pad + t);
        if (n.color.isValid()) {
            QPainterPath background;
            background.addRect(frame);
            box.fill(background, n.color);
        } else {
            QPainterPath outline;
            outline.addRect(frame);
            box.stroke(outline, t, color);
        }
        box.add(inner, pad + t, 0);
        return box;
    }
    case Node::Phantom: {
        Box box = list(n.a, style, font, color);
        box.prims.clear();
        if (n.amount == 1)
            box.width = 0;
        if (n.amount == 2)
            box.ascent = box.descent = 0;
        return box;
    }
    case Node::Stack: {
        const Box body = list(n.a, style, font, color);
        const Box over = list(n.b, scriptStyle(style), font, color);
        const Box under = list(n.c, scriptStyle(style), font, color);
        return limits(body, n.b.empty() ? nullptr : &over, n.c.empty() ? nullptr : &under, style);
    }
    case Node::Not: {
        Box box = list(n.a, style, font, color);
        const qreal t = rule(style) * 1.2;
        const qreal top = -std::max(box.ascent, 0.6 * em(style));
        const qreal bottom = std::max(box.descent, 0.15 * em(style));
        if (n.text.isEmpty()) {
            const qreal mid = box.width / 2;
            const qreal slant = 0.15 * em(style);
            box.stroke(linePath(QPointF(mid + slant, top), QPointF(mid - slant, bottom)), t, color);
            return box;
        }
        if (n.text != QStringLiteral("bcancel"))
            box.stroke(linePath(QPointF(0, bottom), QPointF(box.width, top)), t, color);
        if (n.text != QStringLiteral("cancel"))
            box.stroke(linePath(QPointF(0, top), QPointF(box.width, bottom)), t, color);
        return box;
    }
    }
    return Box();
}

// Limits over and under a base, centred on it (TeX's rule 13a).
Box Typesetter::limits(const Box &base, const Box *over, const Box *under, MathStyle style) const {
    const qreal e = em(style);
    qreal width = base.width;
    if (over)
        width = std::max(width, over->width);
    if (under)
        width = std::max(width, under->width);
    Box box;
    box.width = width;
    box.add(base, (width - base.width) / 2, 0);
    if (over) {
        const qreal gap = std::max(0.111 * e, 0.2 * e - over->descent);
        box.add(*over, (width - over->width) / 2 + base.italic / 2, -(base.ascent + gap + over->descent));
        box.ascent += 0.1 * e;
    }
    if (under) {
        const qreal gap = std::max(0.167 * e, 0.6 * e - under->ascent);
        box.add(*under, (width - under->width) / 2 - base.italic / 2, base.descent + gap + under->ascent);
        box.descent += 0.1 * e;
    }
    return box;
}

// Superscripts and subscripts (TeX's rule 18), or the limits of an operator in display style.
Box Typesetter::scripts(const Node &n, MathStyle style, Font font, const QColor &color) {
    const Node *baseNode = n.a.empty() ? nullptr : &n.a.front();
    const Box base = baseNode ? node(*baseNode, style, font, color) : Box();
    const MathStyle small = scriptStyle(style);
    const Box sup = list(n.b, small, font, color);
    const Box sub = list(n.c, small, font, color);
    if (baseNode && baseNode->kind == Node::Operator &&
        (baseNode->limits == 1 || (baseNode->limits == 0 && baseNode->amount == 1 && style == MathStyle::Display)))
        return limits(base, n.hasSup ? &sup : nullptr, n.hasSub ? &sub : nullptr, style);
    if (baseNode && baseNode->kind == Node::Brace) {
        // The label of a brace: over \overbrace, under \underbrace.
        const bool over = baseNode->text == QStringLiteral("over");
        const Box *label = over ? (n.hasSup ? &sup : nullptr) : (n.hasSub ? &sub : nullptr);
        Box box = over ? limits(base, label, nullptr, style) : limits(base, nullptr, label, style);
        const Box *other = over ? (n.hasSub ? &sub : nullptr) : (n.hasSup ? &sup : nullptr);
        if (other) {
            Box rest;
            rest.width = box.width;
            rest.add(box, 0, 0);
            rest.add(*other, box.width, over ? 0.2 * em(style) : -0.4 * em(style));
            rest.width += other->width;
            return rest;
        }
        return box;
    }
    const qreal e = em(style);
    const qreal es = em(small);
    const qreal xHeight = 0.43 * e;
    const qreal t = rule(style);
    // A single character's scripts go where they go for any character; a bigger base pushes them out.
    const bool character = baseNode && (baseNode->kind == Node::Char || baseNode->kind == Node::Text);
    const qreal supDrop = character ? 0 : base.ascent - 0.386 * es;
    const qreal subDrop = character ? 0 : base.descent + 0.05 * es;
    qreal up = std::max({supDrop, style == MathStyle::Display ? 0.413 * e : 0.363 * e, sup.descent + xHeight / 4});
    qreal down = 0;
    if (n.hasSub && !n.hasSup) {
        down = std::max({subDrop, 0.15 * e, sub.ascent - 0.8 * xHeight});
    } else if (n.hasSub) {
        down = std::max(subDrop, 0.247 * e);
        const qreal gap = (up - sup.descent) - (sub.ascent - down);
        if (gap < 4 * t) {
            down += 4 * t - gap;
            const qreal psi = 0.8 * xHeight - (up - sup.descent);
            if (psi > 0) {
                up += psi;
                down -= psi;
            }
        }
    }
    // An integral's subscript tucks in under its slant.
    const bool integral = baseNode && baseNode->kind == Node::Operator && !baseNode->flag && baseNode->amount == 0;
    const qreal supX = base.width + base.italic;
    const qreal subX = integral ? base.width - base.italic * 0.6 : base.width;
    Box box;
    box.add(base, 0, 0);
    qreal width = base.width;
    if (n.hasSup) {
        box.add(sup, supX, -up);
        width = std::max(width, supX + sup.width);
    }
    if (n.hasSub) {
        box.add(sub, subX, down);
        width = std::max(width, subX + sub.width);
    }
    box.width = width + 0.05 * e;
    return box;
}

// A fraction (TeX's rule 15), or a binomial without the rule and with delimiters around it.
Box Typesetter::fraction(const Node &n, MathStyle style, Font font, const QColor &color) {
    const MathStyle outer = n.style >= 0 ? static_cast<MathStyle>(n.style) : style;
    const MathStyle inner = fractionStyle(outer);
    const Box num = list(n.a, inner, font, color);
    const Box den = list(n.b, inner, font, color);
    const qreal e = em(outer);
    const qreal t = n.flag ? rule(outer) : 0;
    const qreal a = axis(outer);
    const bool display = outer == MathStyle::Display;
    qreal up = display ? 0.677 * e : 0.394 * e;
    qreal down = display ? 0.686 * e : 0.345 * e;
    if (n.flag) {
        const qreal clearance = display ? 3 * t : t;
        up = std::max(up, a + t / 2 + clearance + num.descent);
        down = std::max(down, den.ascent - a + t / 2 + clearance);
    } else {
        const qreal clearance = display ? 7 * rule(outer) : 3 * rule(outer);
        const qreal gap = (up - num.descent) - (den.ascent - down);
        if (gap < clearance) {
            up += (clearance - gap) / 2;
            down += (clearance - gap) / 2;
        }
    }
    const qreal pad = 0.12 * e;
    const qreal width = std::max(num.width, den.width) + 2 * pad;
    Box box;
    box.width = width;
    box.add(num, (width - num.width) / 2, -up);
    box.add(den, (width - den.width) / 2, down);
    if (n.flag)
        box.fill(rectPath(pad / 2, -a - t / 2, width - pad, t), color);
    if (n.text.isEmpty())
        return box;
    return around(box, n.text, n.right, outer, color);
}

// A radical over its body, with its index (TeX's rule 11).
Box Typesetter::radical(const Node &n, MathStyle style, Font font, const QColor &color) {
    const Box body = list(n.a, style, font, color);
    const qreal e = em(style);
    const qreal t = rule(style);
    const qreal gap = t + (style == MathStyle::Display ? 0.12 * e : t / 2 + 0.05 * e);
    const qreal top = -(std::max(body.ascent, 0.45 * e) + gap + t);
    const qreal bottom = std::max(body.descent, 0.05 * e) + 0.08 * e;
    const qreal height = bottom - top;
    const qreal signWidth = std::min(0.55 * e + 0.08 * height, 1.1 * e);
    // The index, small and up, in the crook of the sign.
    Box index;
    if (!n.b.empty())
        index = list(n.b, MathStyle::ScriptScript, font, color);
    const qreal indexShift = index.width > 0 ? std::max<qreal>(0, index.width - 0.5 * signWidth + 0.1 * e) : 0;
    Box box;
    const qreal x0 = indexShift;
    const qreal tick = std::min(0.5 * e, height * 0.45);
    QPainterPath thin;
    thin.moveTo(x0, bottom - tick * 0.62);
    thin.lineTo(x0 + 0.18 * signWidth, bottom - tick * 0.8);
    box.stroke(thin, t * 1.1, color);
    box.stroke(linePath(QPointF(x0 + 0.18 * signWidth, bottom - tick * 0.8), QPointF(x0 + 0.45 * signWidth, bottom)),
               t * 2.2, color);
    QPainterPath rise;
    rise.moveTo(x0 + 0.45 * signWidth, bottom);
    rise.lineTo(x0 + signWidth, top + t / 2);
    rise.lineTo(x0 + signWidth + body.width + 0.1 * e, top + t / 2);
    box.stroke(rise, t, color);
    box.add(body, x0 + signWidth + 0.05 * e, 0);
    if (index.width > 0)
        box.add(index, x0 + 0.5 * signWidth - index.width - 0.05 * e, bottom - tick - 0.15 * e - index.descent);
    box.width = x0 + signWidth + body.width + 0.15 * e;
    box.ascent = std::max(box.ascent, -top);
    box.descent = std::max(box.descent, bottom);
    return box;
}

// An accent over (or under) its body, drawn: a hat, a tilde, a bar, an arrow, dots. The wide ones and the lines are
// as wide as the body; the others are small, and over a slanted letter they lean right with it.
Box Typesetter::accent(const Node &n, MathStyle style, Font font, const QColor &color) {
    const Box body = list(n.a, style, font, color);
    const qreal e = em(style);
    const qreal t = rule(style);
    const QString &name = n.text;
    const bool single = n.a.size() == 1 && n.a.front().kind == Node::Char;
    const bool slanted = single && (font == Font::Default || font == Font::Italic) && n.a.front().text.at(0).isLetter();
    const bool under = name.startsWith(QStringLiteral("under")) || name == QStringLiteral("utilde");
    const bool wide = name.startsWith(QStringLiteral("wide")) || name.startsWith(QStringLiteral("over")) ||
                      name.startsWith(QStringLiteral("under")) || name == QStringLiteral("utilde") || !single;
    const qreal skew = slanted ? 0.08 * e : 0;
    const qreal width = wide ? std::max(body.width, 0.5 * e) : std::min(std::max(body.width, 0.3 * e), 0.5 * e);
    const qreal cx = body.width / 2 + skew;
    const qreal left = cx - width / 2;
    const qreal right = cx + width / 2;
    // The accent's lowest point, over the body (or its highest, under it).
    const qreal base = under ? body.descent + 0.12 * e : -(std::max(body.ascent, 0.43 * e) + 0.1 * e);
    const qreal h = std::min(0.22 * e, 0.12 * e + 0.03 * width); // the height of a hat or a tilde
    const qreal dir = under ? 1 : -1;                            // away from the body
    Box box;
    box.width = std::max(body.width, wide ? width : body.width);
    box.add(body, (box.width - body.width) / 2, 0);
    const qreal shift = (box.width - body.width) / 2;
    const qreal x0 = left + shift;
    const qreal x1 = right + shift;
    const qreal xc = cx + shift;
    const qreal pen = t * 1.1;
    const auto arrowHead = [&](qreal tipX, qreal y, qreal toward) {
        QPainterPath head;
        const qreal size = 0.12 * e;
        head.moveTo(tipX - toward * size * 1.4, y - size);
        head.lineTo(tipX, y);
        head.lineTo(tipX - toward * size * 1.4, y + size);
        box.stroke(head, pen, color);
    };
    if (name == QStringLiteral("hat") || name == QStringLiteral("widehat") || name == QStringLiteral("check") ||
        name == QStringLiteral("widecheck")) {
        const bool up = name.contains(QStringLiteral("hat"));
        QPainterPath path;
        path.moveTo(x0, base + (up ? 0 : dir * h));
        path.lineTo(xc, base + (up ? dir * h : 0));
        path.lineTo(x1, base + (up ? 0 : dir * h));
        box.stroke(path, pen, color);
    } else if (name.contains(QStringLiteral("tilde"))) {
        const qreal y = base + dir * h / 2;
        const qreal a = h / 2;
        QPainterPath path;
        path.moveTo(x0, y + a * 0.6);
        path.cubicTo(x0 + width * 0.3, y - a * 1.4, x0 + width * 0.7, y + a * 1.4, x1, y - a * 0.6);
        box.stroke(path, pen, color);
    } else if (name == QStringLiteral("bar") || name == QStringLiteral("overline") ||
               name == QStringLiteral("underline")) {
        const qreal y = name == QStringLiteral("bar") ? base + dir * 0.05 * e : base + dir * t;
        const qreal a = name == QStringLiteral("bar") ? x0 : shift;
        const qreal b = name == QStringLiteral("bar") ? x1 : shift + body.width;
        box.fill(rectPath(a, y - t / 2, b - a, t), color);
        box.cover(QRectF(a, y - t, b - a, 2 * t + 0.05 * e));
    } else if (name == QStringLiteral("vec") || name.contains(QStringLiteral("arrow"))) {
        const qreal y = base + dir * 0.12 * e;
        const qreal a = name == QStringLiteral("vec") ? x0 : shift;
        const qreal b = name == QStringLiteral("vec") ? x1 : shift + body.width;
        box.stroke(linePath(QPointF(a, y), QPointF(b, y)), pen, color);
        if (!name.contains(QStringLiteral("leftarrow")) || name.contains(QStringLiteral("leftright")))
            arrowHead(b, y, 1);
        if (name.contains(QStringLiteral("left")))
            arrowHead(a, y, -1);
        box.cover(QRectF(a, y - 0.15 * e, b - a, 0.3 * e));
    } else if (name == QStringLiteral("dot") || name == QStringLiteral("ddot") || name == QStringLiteral("dddot")) {
        const int dots = name == QStringLiteral("dot") ? 1 : name == QStringLiteral("ddot") ? 2 : 3;
        const qreal r = 0.055 * e;
        const qreal step = 0.2 * e;
        const qreal y = base + dir * (r + 0.02 * e);
        QPainterPath path;
        for (int i = 0; i < dots; ++i)
            path.addEllipse(QRectF(xc + (i - (dots - 1) / 2.0) * step - r, y - r, 2 * r, 2 * r));
        box.fill(path, color);
    } else if (name == QStringLiteral("acute") || name == QStringLiteral("grave")) {
        const qreal s = name == QStringLiteral("acute") ? 1 : -1;
        box.stroke(linePath(QPointF(xc - s * 0.06 * e, base), QPointF(xc + s * 0.1 * e, base + dir * h)), pen * 1.3,
                   color);
    } else if (name == QStringLiteral("breve")) {
        QPainterPath path;
        path.moveTo(xc - 0.16 * e, base + dir * h);
        path.quadTo(xc, base - dir * h * 0.4, xc + 0.16 * e, base + dir * h);
        box.stroke(path, pen, color);
    } else if (name == QStringLiteral("mathring")) {
        const qreal r = 0.09 * e;
        QPainterPath path;
        path.addEllipse(QRectF(xc - r, base + dir * r - r, 2 * r, 2 * r));
        box.stroke(path, pen, color);
    }
    return box;
}

// A delimiter `height` tall, centred on the axis. A glyph is enough for a short one; a taller one is drawn.
Box Typesetter::delimiter(const QString &d, qreal height, MathStyle style, const QColor &color) const {
    const qreal e = em(style);
    Box box;
    if (d == QStringLiteral(".")) {
        box.width = 0.12 * e;
        return box;
    }
    const Box glyph = glyphs(d, fontAt(e, Font::Roman), color);
    const qreal natural = glyph.ascent + glyph.descent;
    const qreal mid = -axis(style);
    if (height <= natural * 1.08 && !glyph.prims.empty()) {
        box.width = glyph.width;
        box.add(glyph, 0, -((glyph.descent - glyph.ascent) / 2 - mid));
        return box;
    }
    height = std::max(height, natural);
    const qreal top = mid - height / 2;
    const qreal bottom = mid + height / 2;
    const qreal t = std::min(0.06 * e + 0.012 * height, 0.14 * e);
    const qreal side = 0.08 * e;
    const QChar c = d.at(0);
    const bool mirrored = c == QChar(')') || c == QChar(']') || c == QChar('}') || c == QChar(0x27E9) ||
                          c == QChar(0x230B) || c == QChar(0x2309);
    qreal w = 0.3 * e;
    if (c == QChar('(') || c == QChar(')'))
        w = std::min(0.3 * e + 0.05 * height, 0.8 * e);
    else if (c == QChar('{') || c == QChar('}'))
        w = std::min(0.35 * e + 0.04 * height, 0.8 * e);
    else if (c == QChar(0x27E8) || c == QChar(0x27E9))
        w = std::min(0.3 * e + 0.08 * height, 0.9 * e);
    else if (c == QChar('/') || c == QChar('\\'))
        w = std::min(0.15 * e + 0.3 * height, 2 * e);
    else if (c == QChar(0x2016))
        w = 0.3 * e;
    else if (c == QChar('|'))
        w = 0.12 * e;
    // x for the left-hand form; a right-hand one is its mirror.
    const auto X = [&](qreal x) { return side + (mirrored ? w - x : x); };
    QPainterPath path;
    if (c == QChar('(') || c == QChar(')')) {
        const qreal thick = t * 1.6;
        path.moveTo(X(w), top);
        path.cubicTo(X(0), top + height * 0.28, X(0), bottom - height * 0.28, X(w), bottom);
        path.cubicTo(X(thick), bottom - height * 0.28, X(thick), top + height * 0.28, X(w), top);
        box.fill(path, color);
    } else if (c == QChar('[') || c == QChar(']') || c == QChar(0x230A) || c == QChar(0x230B) || c == QChar(0x2308) ||
               c == QChar(0x2309)) {
        const bool upper = c != QChar(0x230A) && c != QChar(0x230B);
        const bool lower = c != QChar(0x2308) && c != QChar(0x2309);
        const qreal thick = t * 1.3;
        box.fill(rectPath(std::min(X(0), X(thick)), top, thick, height), color);
        if (upper)
            box.fill(rectPath(std::min(X(0), X(w)), top, w, t), color);
        if (lower)
            box.fill(rectPath(std::min(X(0), X(w)), bottom - t, w, t), color);
    } else if (c == QChar('{') || c == QChar('}')) {
        const qreal m = w / 2;
        const qreal r = std::min(0.25 * e, height / 6);
        path.moveTo(X(w), top);
        path.quadTo(X(m), top, X(m), top + r);
        path.lineTo(X(m), mid - r);
        path.quadTo(X(m), mid, X(0), mid);
        path.quadTo(X(m), mid, X(m), mid + r);
        path.lineTo(X(m), bottom - r);
        path.quadTo(X(m), bottom, X(w), bottom);
        box.stroke(path, t * 1.3, color);
    } else if (c == QChar('|') || c == QChar(0x2016)) {
        if (c == QChar('|')) {
            box.fill(rectPath(side + w / 2 - t / 2, top, t, height), color);
        } else {
            box.fill(rectPath(side + w * 0.2, top, t, height), color);
            box.fill(rectPath(side + w * 0.8 - t, top, t, height), color);
        }
    } else if (c == QChar(0x27E8) || c == QChar(0x27E9)) {
        path.moveTo(X(w), top);
        path.lineTo(X(0), mid);
        path.lineTo(X(w), bottom);
        box.stroke(path, t * 1.1, color);
    } else if (c == QChar('/') || c == QChar('\\')) {
        const bool slash = c == QChar('/');
        box.stroke(linePath(QPointF(side + (slash ? w : 0), top), QPointF(side + (slash ? 0 : w), bottom)), t * 1.1,
                   color);
    } else {
        // An arrow or another delimiter with no drawing: its glyph, in a font as large as it needs.
        const qreal scale = natural > 0 ? height / natural : 1;
        const Box big = glyphs(d, fontAt(e * scale, Font::Roman), color);
        box.width = big.width;
        box.add(big, 0, -((big.descent - big.ascent) / 2 - mid));
        return box;
    }
    box.width = w + 2 * side;
    box.ascent = std::max(box.ascent, -top);
    box.descent = std::max(box.descent, bottom);
    return box;
}

// `inner` between delimiters as tall as it is, as \left and \right make them (TeX's rule 19).
Box Typesetter::around(const Box &inner, const QString &left, const QString &right, MathStyle style,
                       const QColor &color) const {
    const qreal a = axis(style);
    const qreal delta = std::max(inner.ascent - a, inner.descent + a);
    const qreal height = std::max(2 * delta * 0.901, 2 * delta - 0.5 * em(style));
    Box box;
    qreal x = 0;
    if (!left.isEmpty()) {
        const Box l = delimiter(left, height, style, color);
        box.add(l, 0, 0);
        x += l.width;
    }
    box.add(inner, x, 0);
    x += inner.width;
    if (!right.isEmpty()) {
        const Box r = delimiter(right, height, style, color);
        box.add(r, x, 0);
        x += r.width;
    }
    box.width = x;
    return box;
}

Box Typesetter::delimited(const Node &n, MathStyle style, Font font, const QColor &color) {
    // The \middle delimiters are as tall as the rest: the group is laid out without them first.
    List rest;
    bool middles = false;
    for (const Node &child : n.a) {
        if (child.kind == Node::BigDelim && child.amount < 0)
            middles = true;
        else
            rest.push_back(child);
    }
    if (middles) {
        const Box measure = list(rest, style, font, color);
        const qreal a = axis(style);
        const qreal delta = std::max(measure.ascent - a, measure.descent + a);
        m_middle.push_back(std::max(2 * delta * 0.901, 2 * delta - 0.5 * em(style)));
    }
    const Box inner = list(n.a, style, font, color);
    if (middles)
        m_middle.pop_back();
    return around(inner, n.text, n.right, style, color);
}

// Matrices, cases, arrays and aligned or gathered equations: cells in rows and columns, centred on the axis, with
// the delimiters of their environment around them.
Box Typesetter::matrix(const Node &n, MathStyle style, Font font, const QColor &color) {
    const QString &env = n.environment;
    const bool aligned = env.startsWith(QStringLiteral("align")) || env == QStringLiteral("split") ||
                         env.startsWith(QStringLiteral("eqnarray"));
    const bool gathered = env.startsWith(QStringLiteral("gather")) || env.startsWith(QStringLiteral("equation")) ||
                          env.startsWith(QStringLiteral("multline"));
    const bool cases = env.endsWith(QStringLiteral("cases"));
    MathStyle cellStyle = MathStyle::Text;
    if (aligned || gathered || env == QStringLiteral("dcases") || env == QStringLiteral("darray"))
        cellStyle = MathStyle::Display;
    else if (env == QStringLiteral("smallmatrix") || env == QStringLiteral("subarray"))
        cellStyle = MathStyle::Script;
    else if (env == QStringLiteral("substack"))
        cellStyle = style;
    if (isScriptStyle(style) && cellStyle != MathStyle::ScriptScript)
        cellStyle = env == QStringLiteral("substack") ? style : scriptStyle(style);
    const qreal e = em(cellStyle);
    std::size_t columns = 0;
    for (const auto &row : n.rows)
        columns = std::max(columns, row.size());
    // How each column is aligned, and the lines between columns.
    QString align;
    QList<std::size_t> vlines; // a line before the column at this index
    if (!n.columns.isEmpty()) {
        for (const QChar c : n.columns) {
            if (c == QChar('|'))
                vlines.append(static_cast<std::size_t>(align.size()));
            else if (c == QChar('l') || c == QChar('c') || c == QChar('r'))
                align += c;
        }
    }
    const auto alignmentOf = [&](std::size_t column) -> QChar {
        if (!n.columns.isEmpty())
            return column < static_cast<std::size_t>(align.size()) ? align.at(static_cast<qsizetype>(column))
                                                                   : QChar('c');
        if (aligned)
            return column % 2 == 0 ? QChar('r') : QChar('l');
        if (cases)
            return QChar('l');
        return QChar('c');
    };
    // The cells, laid out. In aligned equations the cell after an & starts with an empty atom, so that a relation
    // there has its space before it: a &= b.
    std::vector<std::vector<Box>> cells(n.rows.size());
    std::vector<qreal> widths(columns, 0);
    std::vector<qreal> ascents(n.rows.size(), 0);
    std::vector<qreal> descents(n.rows.size(), 0);
    for (std::size_t r = 0; r < n.rows.size(); ++r) {
        ascents[r] = 0.7 * e;
        descents[r] = 0.3 * e;
        for (std::size_t c = 0; c < n.rows[r].size(); ++c) {
            List cell = n.rows[r][c];
            if (aligned && c % 2 == 1) {
                Node empty;
                empty.kind = Node::Group;
                cell.insert(cell.begin(), empty);
            }
            Box box = list(cell, cellStyle, font, color);
            widths[c] = std::max(widths[c], box.width);
            ascents[r] = std::max(ascents[r], box.ascent);
            descents[r] = std::max(descents[r], box.descent);
            cells[r].push_back(std::move(box));
        }
    }
    // The room between columns: none inside a pair of aligned columns, more between the pairs.
    const auto gapAfter = [&](std::size_t column) -> qreal {
        if (aligned)
            return column % 2 == 0 ? 0 : 2 * e;
        if (env == QStringLiteral("smallmatrix") || env == QStringLiteral("subarray"))
            return 0.55 * e;
        return 1.0 * e;
    };
    std::vector<qreal> xs(columns, 0);
    qreal x = n.columns.isEmpty() ? 0 : 0.5 * e;
    for (std::size_t c = 0; c < columns; ++c) {
        xs[c] = x;
        x += widths[c] + (c + 1 < columns ? gapAfter(c) : 0);
    }
    const qreal width = x + (n.columns.isEmpty() ? 0 : 0.5 * e);
    // The rows: a line apart at least, more for tall ones.
    const qreal jot = aligned || gathered ? 0.3 * e : 0.15 * e;
    const qreal baselineSkip =
        env == QStringLiteral("substack") || env == QStringLiteral("smallmatrix") ? 1.0 * e : 1.2 * e;
    std::vector<qreal> baselines(n.rows.size(), 0);
    qreal y = 0;
    for (std::size_t r = 0; r < n.rows.size(); ++r) {
        if (r > 0)
            y += std::max(baselineSkip, descents[r - 1] + ascents[r] + jot);
        baselines[r] = y;
    }
    const qreal top = n.rows.empty() ? 0 : baselines.front() - ascents.front();
    const qreal bottom = n.rows.empty() ? 0 : baselines.back() + descents.back();
    // Centred on the axis.
    const qreal shift = -axis(style) - (top + bottom) / 2;
    Box grid;
    grid.width = width;
    for (std::size_t r = 0; r < n.rows.size(); ++r) {
        for (std::size_t c = 0; c < cells[r].size(); ++c) {
            const Box &cell = cells[r][c];
            const QChar a = alignmentOf(c);
            qreal cx = xs[c];
            if (a == QChar('r'))
                cx += widths[c] - cell.width;
            else if (a == QChar('c'))
                cx += (widths[c] - cell.width) / 2;
            grid.add(cell, cx, baselines[r] + shift);
        }
    }
    grid.ascent = std::max(grid.ascent, -(top + shift));
    grid.descent = std::max(grid.descent, bottom + shift);
    const qreal t = rule(cellStyle);
    for (const std::size_t v : vlines) {
        const qreal lx = v == 0 ? 0 : v >= columns ? width : xs[v] - gapAfter(v - 1) / 2;
        grid.fill(rectPath(lx - t / 2, top + shift - 0.1 * e, t, bottom - top + 0.2 * e), color);
    }
    for (const int h : n.hlines) {
        const std::size_t r = static_cast<std::size_t>(std::max(0, h));
        const qreal ly = r < baselines.size() ? baselines[r] - ascents[r] - jot / 2 : bottom + jot / 2;
        grid.fill(rectPath(0, ly + shift - t / 2, width, t), color);
    }
    // The delimiters of the environment.
    QString left;
    QString right;
    if (env == QStringLiteral("pmatrix")) {
        left = QStringLiteral("(");
        right = QStringLiteral(")");
    } else if (env == QStringLiteral("bmatrix")) {
        left = QStringLiteral("[");
        right = QStringLiteral("]");
    } else if (env == QStringLiteral("Bmatrix")) {
        left = QStringLiteral("{");
        right = QStringLiteral("}");
    } else if (env == QStringLiteral("vmatrix")) {
        left = right = QStringLiteral("|");
    } else if (env == QStringLiteral("Vmatrix")) {
        left = right = QString(QChar(0x2016));
    } else if (env == QStringLiteral("cases") || env == QStringLiteral("dcases")) {
        left = QStringLiteral("{");
    } else if (env == QStringLiteral("rcases")) {
        right = QStringLiteral("}");
    }
    if (left.isEmpty() && right.isEmpty())
        return grid;
    Box padded;
    const qreal pad = cases ? 0.15 * e : 0.05 * e;
    padded.width = grid.width + (left.isEmpty() ? 0 : pad) + (right.isEmpty() ? 0 : pad);
    padded.add(grid, left.isEmpty() ? 0 : pad, 0);
    return around(padded, left, right, style, color);
}

// An arrow as long as its labels, over and under it: \xrightarrow{f}.
Box Typesetter::xarrow(const Node &n, MathStyle style, Font font, const QColor &color) {
    const MathStyle small = scriptStyle(style);
    const Box over = list(n.b, small, font, color);
    const Box under = list(n.c, small, font, color);
    const qreal e = em(style);
    const qreal length = std::max({over.width, under.width, 0.8 * e}) + 0.9 * e;
    const qreal y = -axis(style);
    const qreal t = rule(style) * 1.1;
    const qreal head = 0.14 * e;
    const bool twoLines = n.text.contains(QStringLiteral("Right")) || n.text.contains(QStringLiteral("Left"));
    const bool leftHead = n.text.contains(QStringLiteral("left")) || n.text.contains(QStringLiteral("Left"));
    const bool rightHead = n.text.contains(QStringLiteral("right")) || n.text.contains(QStringLiteral("Right")) ||
                           n.text == QStringLiteral("mapsto");
    const qreal x0 = 0.1 * e;
    const qreal x1 = x0 + length;
    Box box;
    const qreal offsets[] = {-0.07 * e, 0.07 * e};
    if (twoLines) {
        for (const qreal o : offsets)
            box.stroke(
                linePath(QPointF(x0 + (leftHead ? head : 0), y + o), QPointF(x1 - (rightHead ? head : 0), y + o)), t,
                color);
    } else {
        box.stroke(linePath(QPointF(x0, y), QPointF(x1, y)), t, color);
    }
    const auto drawHead = [&](qreal tip, qreal toward) {
        QPainterPath path;
        const qreal size = twoLines ? 0.2 * e : head;
        path.moveTo(tip - toward * size * 1.3, y - size);
        path.lineTo(tip, y);
        path.lineTo(tip - toward * size * 1.3, y + size);
        box.stroke(path, t, color);
    };
    if (rightHead)
        drawHead(x1, 1);
    if (leftHead)
        drawHead(x0, -1);
    if (n.text == QStringLiteral("mapsto"))
        box.stroke(linePath(QPointF(x0, y - head), QPointF(x0, y + head)), t, color);
    const qreal centre = (x0 + x1) / 2;
    if (!n.b.empty())
        box.add(over, centre - over.width / 2, y - 0.2 * e - over.descent);
    if (!n.c.empty())
        box.add(under, centre - under.width / 2, y + 0.22 * e + under.ascent);
    box.width = x1 + 0.1 * e;
    return box;
}

// A horizontal brace over or under `body`.
Box Typesetter::brace(const Box &body, bool over, MathStyle style, const QColor &color) const {
    const qreal e = em(style);
    const qreal w = body.width;
    const qreal h = std::min(0.3 * e, 0.12 * e + w / 20);
    const qreal r = std::min(h, w / 6);
    // y of the brace's ends, nearest the body, and of its point, farthest.
    const qreal near = over ? -(body.ascent + 0.12 * e) : body.descent + 0.12 * e;
    const qreal dir = over ? -1 : 1;
    const qreal mid = near + dir * h / 2;
    const qreal far = near + dir * h;
    QPainterPath path;
    path.moveTo(0, near);
    path.quadTo(0, mid, r, mid);
    path.lineTo(w / 2 - r, mid);
    path.quadTo(w / 2, mid, w / 2, far);
    path.quadTo(w / 2, mid, w / 2 + r, mid);
    path.lineTo(w - r, mid);
    path.quadTo(w, mid, w, near);
    Box box;
    box.width = w;
    box.add(body, 0, 0);
    box.stroke(path, rule(style) * 1.3, color);
    return box;
}

std::unique_ptr<Box> typeset(const QString &source, const QFont &font, bool display, QString *error) {
    Parser parser(source);
    List nodes;
    if (!parser.parse(&nodes)) {
        *error = parser.error;
        return nullptr;
    }
    Typesetter typesetter(font);
    const MathStyle style = display ? MathStyle::Display : MathStyle::Text;
    auto box = std::make_unique<Box>(typesetter.list(nodes, style, Font::Default, QColor()));
    if (display && !parser.tag.isEmpty()) {
        // The tag, a quad or two to the right.
        Node tag;
        tag.kind = Node::Text;
        tag.font = Font::Text;
        tag.text = parser.tag;
        const Box label = typesetter.list(List{tag}, style, Font::Default, QColor());
        const qreal x = box->width + 2 * typesetter.em(style);
        box->add(label, x, 0);
        box->width = x + label.width;
    }
    return box;
}

} // namespace

bool QtPrivate::mathCheck(const QString &source, QString *error) {
    if (source.trimmed().isEmpty()) {
        if (error)
            *error = QStringLiteral("the formula is empty");
        return false;
    }
    Parser parser(source);
    List nodes;
    const bool ok = parser.parse(&nodes);
    if (error)
        *error = ok ? QString() : parser.error;
    return ok;
}

QImage QtPrivate::mathImage(const QString &source, const QFont &font, const QColor &color, qreal ratio, bool display,
                            QString *error) {
    QString message;
    if (source.trimmed().isEmpty())
        message = QStringLiteral("the formula is empty");
    const std::unique_ptr<Box> box = message.isEmpty() ? typeset(source, font, display, &message) : nullptr;
    if (!box) {
        if (error)
            *error = message;
        return QImage();
    }
    ratio = std::clamp<qreal>(ratio, 1, 4);
    // A formula on its own line has room around it. One in a line of text has its baseline where the text's is
    // when the image's middle is half the x-height over that baseline (QTextCharFormat::AlignMiddle): its image
    // reaches as far over the baseline as under it, and half the x-height more.
    const qreal side = display ? 4 : 1;
    qreal above = box->ascent + (display ? 6 : 1);
    qreal below = box->descent + (display ? 6 : 1);
    qreal height = above + below;
    if (!display) {
        const qreal halfX = QFontMetricsF(font).xHeight() / 2;
        height = std::ceil(ratio * std::max(2 * above - halfX, 2 * below + halfX)) / ratio;
        above = (height + halfX) / 2;
        below = height - above;
    }
    const qreal width = box->width + 2 * side;
    if (width * ratio > MaxSize || height * ratio > MaxSize || width * height * ratio * ratio > MaxPixels) {
        if (error)
            *error = QStringLiteral("the formula is too large to draw");
        return QImage();
    }
    QImage image(QSize(static_cast<int>(std::ceil(width * ratio)), static_cast<int>(std::ceil(height * ratio))),
                 QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(ratio, ratio);
    p.translate(side, above);
    for (const Prim &prim : box->prims) {
        const QColor c = prim.color.isValid() ? prim.color : color;
        if (prim.stroke > 0) {
            p.setPen(QPen(QBrush(c), prim.stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
        } else {
            p.setPen(Qt::NoPen);
            p.setBrush(c);
        }
        p.drawPath(prim.path);
    }
    p.end();
    image.setDevicePixelRatio(ratio);
    if (error)
        error->clear();
    return image;
}
