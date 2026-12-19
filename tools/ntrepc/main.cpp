// MIT License - see LICENSE
//
// ntrepc: the replica compiler of Nt Remote Objects. It reads a .rep file and writes the C++ header of its source
// classes, its replica classes, or both:
//
//     ntrepc [-i rep] -o source|replica|merged <input.rep> <output.h>
//
// A .rep file declares PODs and classes:
//
//     #include <QtCore/QString>
//
//     POD Reading(int sensor, double value)
//
//     class Lamp
//     {
//         ENUM Colour {Red, Green = 4, Blue}
//         PROP(int brightness = 50 READWRITE)
//         PROP(QString label = "lamp")
//         PROP(Colour colour READONLY)
//         SLOT(void toggle())
//         SLOT(int add(int a, int b))
//         SIGNAL(blinked(int times))
//     }
//
// For each class it writes <Name>Source (abstract), <Name>SimpleSource (with the properties stored),
// <Name>SourceAPI<T> (for QRemoteObjectHostBase::enableRemoting<>()) and <Name>Replica. The modifiers of PROP are
// READPUSH (the default), READWRITE, READONLY, CONSTANT, PERSISTED and SOURCEONLYSETTER, as in Qt's repc. ENUM at the
// top level, USE_ENUM, FLAG, CLASS and MODEL are not supported. Lines that start with # are copied to the output.

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#ifndef NT_VERSION_STRING
#define NT_VERSION_STRING "unknown"
#endif

namespace {

struct Param {
    std::string type;
    std::string name;
};

enum class Mode { ReadPush, ReadWrite, ReadOnly, Constant, SourceOnlySetter };

struct Property {
    std::string type;
    std::string name;
    std::string defaultValue;
    Mode mode = Mode::ReadPush;
    bool persisted = false;
};

struct Method {
    std::string returnType; // empty for a signal
    std::string name;
    std::vector<Param> params;
};

struct EnumDef {
    std::string name;
    std::vector<std::pair<std::string, std::string>> values; // name, value (may be empty)
};

struct ClassDef {
    std::string name;
    std::vector<EnumDef> enums;
    std::vector<Property> properties;
    std::vector<Method> slots;
    std::vector<Method> signals;
    std::string signature;
};

struct PodDef {
    std::string name;
    std::vector<Param> fields;
};

struct RepFile {
    std::vector<std::string> preprocessor;
    std::vector<PodDef> pods;
    std::vector<ClassDef> classes;
};

[[noreturn]] void fail(const std::string &file, int line, const std::string &message) {
    std::fprintf(stderr, "%s:%d: error: %s\n", file.c_str(), line, message.c_str());
    std::exit(1);
}

std::string trim(const std::string &s) {
    std::size_t b = 0;
    std::size_t e = s.size();
    while (b < e && std::isspace(static_cast<unsigned char>(s[b])))
        ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1])))
        --e;
    return s.substr(b, e - b);
}

bool isIdentChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

// Collapses the spaces of a type and drops those that C++ does not need: "QList< int >" is "QList<int>", and
// "const QString &" is "QString", as in a normalized signature.
std::string normalizeType(const std::string &raw) {
    std::string s = trim(raw);
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (std::isspace(static_cast<unsigned char>(c))) {
            if (!out.empty() && i + 1 < s.size() && isIdentChar(out.back()) && isIdentChar(s[i + 1]))
                out += ' ';
            continue;
        }
        out += c;
    }
    if (out.compare(0, 6, "const ") == 0 && !out.empty() && out.back() == '&') {
        out = out.substr(6, out.size() - 7);
        while (!out.empty() && out.back() == ' ')
            out.pop_back();
    }
    return out;
}

// Splits `s` at the commas that are not inside brackets, quotes or braces.
std::vector<std::string> splitTopLevel(const std::string &s, char separator) {
    std::vector<std::string> parts;
    int depth = 0;
    bool quoted = false;
    std::string current;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (quoted) {
            current += c;
            if (c == '\\' && i + 1 < s.size())
                current += s[++i];
            else if (c == '"')
                quoted = false;
            continue;
        }
        if (c == '"')
            quoted = true;
        else if (c == '<' || c == '(' || c == '[' || c == '{')
            ++depth;
        else if (c == '>' || c == ')' || c == ']' || c == '}')
            --depth;
        if (c == separator && depth == 0) {
            parts.push_back(trim(current));
            current.clear();
            continue;
        }
        current += c;
    }
    if (!trim(current).empty())
        parts.push_back(trim(current));
    return parts;
}

// "const QString &label" is type "const QString &" and name "label"; "int" alone has no name.
Param parseParam(const std::string &text, int index) {
    const std::string t = trim(text);
    std::size_t end = t.size();
    std::size_t start = end;
    while (start > 0 && isIdentChar(t[start - 1]))
        --start;
    std::string type = trim(t.substr(0, start));
    std::string name = t.substr(start, end - start);
    if (type.empty() || type == "const" || type == "unsigned" || type == "signed") {
        // Only a type: the parameter has no name.
        type = t;
        name = "arg" + std::to_string(index);
    }
    return Param{normalizeType(type), name};
}

std::vector<Param> parseParams(const std::string &text) {
    std::vector<Param> params;
    int index = 0;
    for (const std::string &part : splitTopLevel(text, ','))
        params.push_back(parseParam(part, index++));
    return params;
}

class Parser {
public:
    Parser(std::string file, std::string text) : m_file(std::move(file)), m_text(std::move(text)) {}

    RepFile parse() {
        RepFile rep;
        stripCommentsAndDirectives(rep);
        while (true) {
            skipSpace();
            if (atEnd())
                break;
            const std::string word = identifier();
            if (word == "POD") {
                rep.pods.push_back(parsePod());
            } else if (word == "class") {
                rep.classes.push_back(parseClass());
            } else if (word == "ENUM" || word == "USE_ENUM" || word == "FLAG") {
                fail(m_file, line(), word + " at the top level is not supported by ntrepc; declare the enum in a class");
            } else if (word.empty()) {
                fail(m_file, line(), std::string("unexpected '") + m_text[m_pos] + "'");
            } else {
                fail(m_file, line(), "unknown keyword '" + word + "'");
            }
        }
        return rep;
    }

private:
    void stripCommentsAndDirectives(RepFile &rep) {
        std::string out;
        bool lineStart = true;
        for (std::size_t i = 0; i < m_text.size(); ++i) {
            const char c = m_text[i];
            if (c == '/' && i + 1 < m_text.size() && m_text[i + 1] == '/') {
                while (i < m_text.size() && m_text[i] != '\n')
                    ++i;
                out += '\n';
                lineStart = true;
                continue;
            }
            if (c == '/' && i + 1 < m_text.size() && m_text[i + 1] == '*') {
                i += 2;
                while (i + 1 < m_text.size() && !(m_text[i] == '*' && m_text[i + 1] == '/')) {
                    if (m_text[i] == '\n')
                        out += '\n';
                    ++i;
                }
                ++i;
                out += ' ';
                continue;
            }
            if (c == '"') {
                out += c;
                for (++i; i < m_text.size() && m_text[i] != '"'; ++i) {
                    out += m_text[i];
                    if (m_text[i] == '\\' && i + 1 < m_text.size())
                        out += m_text[++i];
                }
                if (i < m_text.size())
                    out += '"';
                lineStart = false;
                continue;
            }
            if (lineStart && c == '#') {
                std::string directive;
                while (i < m_text.size() && m_text[i] != '\n')
                    directive += m_text[i++];
                rep.preprocessor.push_back(trim(directive));
                out += '\n';
                lineStart = true;
                continue;
            }
            if (c == '\n')
                lineStart = true;
            else if (!std::isspace(static_cast<unsigned char>(c)))
                lineStart = false;
            out += c;
        }
        m_text = out;
    }

    bool atEnd() const { return m_pos >= m_text.size(); }

    int line() const {
        int n = 1;
        for (std::size_t i = 0; i < m_pos && i < m_text.size(); ++i) {
            if (m_text[i] == '\n')
                ++n;
        }
        return n;
    }

    void skipSpace() {
        while (!atEnd() && std::isspace(static_cast<unsigned char>(m_text[m_pos])))
            ++m_pos;
    }

    std::string identifier() {
        skipSpace();
        const std::size_t start = m_pos;
        while (!atEnd() && isIdentChar(m_text[m_pos]))
            ++m_pos;
        return m_text.substr(start, m_pos - start);
    }

    void expect(char c) {
        skipSpace();
        if (atEnd() || m_text[m_pos] != c)
            fail(m_file, line(), std::string("expected '") + c + "'");
        ++m_pos;
    }

    bool accept(char c) {
        skipSpace();
        if (!atEnd() && m_text[m_pos] == c) {
            ++m_pos;
            return true;
        }
        return false;
    }

    // The text up to the bracket that closes the one just read.
    std::string balanced(char open, char close) {
        int depth = 1;
        const std::size_t start = m_pos;
        bool quoted = false;
        while (!atEnd()) {
            const char c = m_text[m_pos];
            if (quoted) {
                if (c == '\\')
                    ++m_pos;
                else if (c == '"')
                    quoted = false;
            } else if (c == '"') {
                quoted = true;
            } else if (c == open) {
                ++depth;
            } else if (c == close && --depth == 0) {
                const std::string inner = m_text.substr(start, m_pos - start);
                ++m_pos;
                return inner;
            }
            ++m_pos;
        }
        fail(m_file, line(), std::string("missing '") + close + "'");
    }

    PodDef parsePod() {
        PodDef pod;
        pod.name = identifier();
        if (pod.name.empty())
            fail(m_file, line(), "POD needs a name");
        skipSpace();
        if (accept('(')) {
            pod.fields = parseParams(balanced('(', ')'));
        } else if (accept('{')) {
            for (const std::string &field : splitTopLevel(balanced('{', '}'), ';'))
                pod.fields.push_back(parseParam(field, static_cast<int>(pod.fields.size())));
            accept(';');
        } else {
            fail(m_file, line(), "POD " + pod.name + " needs its fields in ( ) or { }");
        }
        return pod;
    }

    EnumDef parseEnum() {
        EnumDef e;
        e.name = identifier();
        if (e.name == "class")
            e.name = identifier();
        if (e.name.empty())
            fail(m_file, line(), "ENUM needs a name");
        expect('{');
        for (const std::string &entry : splitTopLevel(balanced('{', '}'), ',')) {
            const std::size_t eq = entry.find('=');
            if (eq == std::string::npos)
                e.values.emplace_back(trim(entry), std::string());
            else
                e.values.emplace_back(trim(entry.substr(0, eq)), trim(entry.substr(eq + 1)));
        }
        accept(';');
        return e;
    }

    Property parseProperty(const std::string &text) {
        Property p;
        static const std::set<std::string> modifiers = {"READPUSH", "READWRITE", "READONLY",
                                                        "CONSTANT", "PERSISTED", "SOURCEONLYSETTER"};
        // Modifiers come last; strip them from the end of the text.
        std::string body = trim(text);
        while (true) {
            std::size_t end = body.size();
            std::size_t start = end;
            while (start > 0 && isIdentChar(body[start - 1]))
                --start;
            const std::string word = body.substr(start, end - start);
            if (!modifiers.count(word))
                break;
            if (word == "READWRITE")
                p.mode = Mode::ReadWrite;
            else if (word == "READONLY")
                p.mode = Mode::ReadOnly;
            else if (word == "CONSTANT")
                p.mode = Mode::Constant;
            else if (word == "SOURCEONLYSETTER")
                p.mode = Mode::SourceOnlySetter;
            else if (word == "PERSISTED")
                p.persisted = true;
            body = trim(body.substr(0, start));
        }
        std::string declaration = body;
        const std::size_t eq = [&] {
            int depth = 0;
            bool quoted = false;
            for (std::size_t i = 0; i < body.size(); ++i) {
                const char c = body[i];
                if (quoted) {
                    if (c == '\\')
                        ++i;
                    else if (c == '"')
                        quoted = false;
                } else if (c == '"') {
                    quoted = true;
                } else if (c == '<' || c == '(') {
                    ++depth;
                } else if (c == '>' || c == ')') {
                    --depth;
                } else if (c == '=' && depth == 0) {
                    return i;
                }
            }
            return std::string::npos;
        }();
        if (eq != std::string::npos) {
            declaration = trim(body.substr(0, eq));
            p.defaultValue = trim(body.substr(eq + 1));
        }
        const Param decl = parseParam(declaration, 0);
        if (decl.name.compare(0, 3, "arg") == 0 && declaration.find(' ') == std::string::npos)
            fail(m_file, line(), "PROP needs a type and a name");
        p.type = decl.type;
        p.name = decl.name;
        return p;
    }

    Method parseMethod(const std::string &text, bool isSignal) {
        Method m;
        const std::string t = trim(text);
        const std::size_t open = t.find('(');
        const std::size_t close = t.rfind(')');
        if (open == std::string::npos || close == std::string::npos || close < open)
            fail(m_file, line(), (isSignal ? "SIGNAL" : "SLOT") + std::string(" needs a parameter list"));
        const std::string head = trim(t.substr(0, open));
        std::size_t start = head.size();
        while (start > 0 && isIdentChar(head[start - 1]))
            --start;
        m.name = head.substr(start);
        const std::string returnType = normalizeType(head.substr(0, start));
        if (isSignal) {
            if (!returnType.empty() && returnType != "void")
                fail(m_file, line(), "a SIGNAL returns nothing");
        } else {
            m.returnType = returnType.empty() ? "void" : returnType;
        }
        if (m.name.empty())
            fail(m_file, line(), "the method needs a name");
        m.params = parseParams(t.substr(open + 1, close - open - 1));
        return m;
    }

    ClassDef parseClass() {
        ClassDef c;
        c.name = identifier();
        if (c.name.empty())
            fail(m_file, line(), "class needs a name");
        expect('{');
        while (true) {
            skipSpace();
            if (accept('}'))
                break;
            if (atEnd())
                fail(m_file, line(), "missing '}' at the end of class " + c.name);
            const std::string word = identifier();
            if (word == "ENUM") {
                c.enums.push_back(parseEnum());
            } else if (word == "PROP") {
                expect('(');
                c.properties.push_back(parseProperty(balanced('(', ')')));
            } else if (word == "SLOT") {
                expect('(');
                c.slots.push_back(parseMethod(balanced('(', ')'), false));
            } else if (word == "SIGNAL") {
                expect('(');
                c.signals.push_back(parseMethod(balanced('(', ')'), true));
            } else if (word == "CLASS" || word == "MODEL" || word == "USE_ENUM" || word == "FLAG") {
                fail(m_file, line(), word + " is not supported by ntrepc");
            } else if (word.empty()) {
                fail(m_file, line(), std::string("unexpected '") + m_text[m_pos] + "' in class " + c.name);
            } else {
                fail(m_file, line(), "unknown keyword '" + word + "' in class " + c.name);
            }
            accept(';');
        }
        accept(';');
        return c;
    }

    std::string m_file;
    std::string m_text;
    std::size_t m_pos = 0;
};

// ---------------------------------------------------------------------------------------------------------------
// SHA-1, for the signatures of the classes.

std::string sha1Hex(const std::string &input) {
    std::uint32_t h[5] = {0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u};
    std::vector<unsigned char> data(input.begin(), input.end());
    const std::uint64_t bits = static_cast<std::uint64_t>(data.size()) * 8u;
    data.push_back(0x80);
    while (data.size() % 64 != 56)
        data.push_back(0);
    for (int i = 7; i >= 0; --i)
        data.push_back(static_cast<unsigned char>(bits >> (i * 8)));
    auto rol = [](std::uint32_t v, int n) { return (v << n) | (v >> (32 - n)); };
    for (std::size_t chunk = 0; chunk < data.size(); chunk += 64) {
        std::uint32_t w[80];
        for (int i = 0; i < 16; ++i) {
            const std::size_t o = chunk + static_cast<std::size_t>(i) * 4;
            w[i] = (static_cast<std::uint32_t>(data[o]) << 24) | (static_cast<std::uint32_t>(data[o + 1]) << 16) |
                   (static_cast<std::uint32_t>(data[o + 2]) << 8) | static_cast<std::uint32_t>(data[o + 3]);
        }
        for (int i = 16; i < 80; ++i)
            w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; ++i) {
            std::uint32_t f;
            std::uint32_t k;
            if (i < 20) {
                f = (b & c) | (~b & d);
                k = 0x5A827999u;
            } else if (i < 40) {
                f = b ^ c ^ d;
                k = 0x6ED9EBA1u;
            } else if (i < 60) {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8F1BBCDCu;
            } else {
                f = b ^ c ^ d;
                k = 0xCA62C1D6u;
            }
            const std::uint32_t temp = rol(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = rol(b, 30);
            b = a;
            a = temp;
        }
        h[0] += a;
        h[1] += b;
        h[2] += c;
        h[3] += d;
        h[4] += e;
    }
    char out[41];
    for (int i = 0; i < 5; ++i)
        std::snprintf(out + i * 8, 9, "%08x", h[i]);
    return std::string(out, 40);
}

std::string modeName(Mode m) {
    switch (m) {
    case Mode::ReadWrite:
        return "READWRITE";
    case Mode::ReadOnly:
        return "READONLY";
    case Mode::Constant:
        return "CONSTANT";
    case Mode::SourceOnlySetter:
        return "SOURCEONLYSETTER";
    case Mode::ReadPush:
        break;
    }
    return "READPUSH";
}

std::string computeSignature(const ClassDef &c, const std::vector<PodDef> &pods) {
    std::string text = c.name;
    for (const EnumDef &e : c.enums) {
        text += "|E:" + e.name;
        for (const auto &v : e.values)
            text += ' ' + v.first + '=' + v.second;
    }
    for (const Property &p : c.properties)
        text += "|P:" + p.type + ' ' + p.name + ' ' + modeName(p.mode) + (p.persisted ? " PERSISTED" : "");
    for (const Method &m : c.slots) {
        text += "|M:" + m.returnType + ' ' + m.name + '(';
        for (const Param &p : m.params)
            text += p.type + ',';
        text += ')';
    }
    for (const Method &m : c.signals) {
        text += "|S:" + m.name + '(';
        for (const Param &p : m.params)
            text += p.type + ',';
        text += ')';
    }
    for (const PodDef &pod : pods) {
        text += "|D:" + pod.name;
        for (const Param &f : pod.fields)
            text += ' ' + f.type + ' ' + f.name;
    }
    return sha1Hex(text);
}

// ---------------------------------------------------------------------------------------------------------------
// Output

std::string capitalized(const std::string &s) {
    std::string r = s;
    if (!r.empty())
        r[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(r[0])));
    return r;
}

bool passedByValue(const std::string &type, const ClassDef *c) {
    static const std::set<std::string> plain = {"bool",    "char",     "signed char", "unsigned char", "short",
                                                "ushort",  "int",      "uint",        "unsigned",      "unsigned int",
                                                "long",    "ulong",    "long long",   "qint8",         "quint8",
                                                "qint16",  "quint16",  "qint32",      "quint32",       "qint64",
                                                "quint64", "qlonglong", "qulonglong", "float",         "double",
                                                "qreal",   "qsizetype", "uchar"};
    if (plain.count(type) || (!type.empty() && type.back() == '*'))
        return true;
    if (c) {
        for (const EnumDef &e : c->enums) {
            if (e.name == type)
                return true;
        }
    }
    return false;
}

std::string paramDecl(const Param &p, const ClassDef *c) {
    return passedByValue(p.type, c) ? p.type + ' ' + p.name : "const " + p.type + " &" + p.name;
}

std::string paramList(const std::vector<Param> &params, const ClassDef *c) {
    std::string s;
    for (std::size_t i = 0; i < params.size(); ++i) {
        if (i)
            s += ", ";
        s += paramDecl(params[i], c);
    }
    return s;
}

std::string normalizedSignature(const Method &m) {
    std::string s = m.name + '(';
    for (std::size_t i = 0; i < m.params.size(); ++i) {
        if (i)
            s += ',';
        s += m.params[i].type;
    }
    return s + ')';
}

std::string escape(const std::string &s) {
    std::string r;
    for (char c : s) {
        if (c == '"' || c == '\\')
            r += '\\';
        r += c;
    }
    return r;
}

void writeEnums(std::ostream &out, const ClassDef &c) {
    for (const EnumDef &e : c.enums) {
        out << "    enum " << e.name << " {";
        for (std::size_t i = 0; i < e.values.size(); ++i) {
            out << (i ? ", " : " ") << e.values[i].first;
            if (!e.values[i].second.empty())
                out << " = " << e.values[i].second;
        }
        out << " };\n    Q_ENUM(" << e.name << ")\n";
    }
}

void writePods(std::ostream &out, const std::vector<PodDef> &pods) {
    for (const PodDef &pod : pods) {
        out << "#ifndef NTREPC_POD_" << pod.name << "_DEFINED\n#define NTREPC_POD_" << pod.name << "_DEFINED\n";
        out << "class " << pod.name << " {\n    Q_GADGET\n";
        for (const Param &f : pod.fields)
            out << "    Q_PROPERTY(" << f.type << ' ' << f.name << " READ " << f.name << " WRITE set" << capitalized(f.name)
                << ")\n";
        out << "public:\n    " << pod.name << "() = default;\n";
        if (!pod.fields.empty()) {
            out << "    explicit " << pod.name << '(' << paramList(pod.fields, nullptr) << ")\n        : ";
            for (std::size_t i = 0; i < pod.fields.size(); ++i)
                out << (i ? ", " : "") << "m_" << pod.fields[i].name << '(' << pod.fields[i].name << ')';
            out << " {}\n";
        }
        for (const Param &f : pod.fields) {
            out << "    " << f.type << ' ' << f.name << "() const { return m_" << f.name << "; }\n";
            out << "    void set" << capitalized(f.name) << '(' << paramDecl(f, nullptr) << ") { m_" << f.name << " = "
                << f.name << "; }\n";
        }
        out << "    bool operator==(const " << pod.name << " &other) const {\n        return true";
        for (const Param &f : pod.fields)
            out << " && m_" << f.name << " == other.m_" << f.name;
        out << ";\n    }\n";
        out << "    bool operator!=(const " << pod.name << " &other) const { return !(*this == other); }\n\n";
        out << "private:\n";
        for (const Param &f : pod.fields)
            out << "    " << f.type << " m_" << f.name << "{};\n";
        out << "};\n\n";
        out << "inline QDataStream &operator<<(QDataStream &ds, const " << pod.name << " &obj) {\n    ds";
        for (const Param &f : pod.fields)
            out << " << obj." << f.name << "()";
        out << ";\n    return ds;\n}\n\n";
        out << "inline QDataStream &operator>>(QDataStream &ds, " << pod.name << " &obj) {\n";
        for (const Param &f : pod.fields) {
            out << "    {\n        " << f.type << " value{};\n        ds >> value;\n        obj.set" << capitalized(f.name)
                << "(value);\n    }\n";
        }
        out << "    return ds;\n}\n#endif\n\n";
    }
}

void writeRegisterPods(std::ostream &out, const std::vector<PodDef> &pods, const char *indent) {
    for (const PodDef &pod : pods)
        out << indent << "qRegisterMetaType<" << pod.name << ">(\"" << pod.name << "\");\n";
}

bool hasNotify(const Property &p) { return p.mode != Mode::Constant; }

void writeSource(std::ostream &out, const ClassDef &c, const std::vector<PodDef> &pods) {
    const std::string source = c.name + "Source";
    out << "class " << source << " : public QObject {\n    Q_OBJECT\n";
    out << "    Q_CLASSINFO(QCLASSINFO_REMOTEOBJECT_TYPE, \"" << c.name << "\")\n";
    out << "    Q_CLASSINFO(QCLASSINFO_REMOTEOBJECT_SIGNATURE, \"" << c.signature << "\")\n";
    for (const Property &p : c.properties) {
        out << "    Q_PROPERTY(" << p.type << ' ' << p.name << " READ " << p.name;
        if (p.mode == Mode::ReadWrite)
            out << " WRITE set" << capitalized(p.name);
        if (hasNotify(p))
            out << " NOTIFY " << p.name << "Changed";
        else
            out << " CONSTANT";
        out << ")\n";
    }
    out << "public:\n";
    writeEnums(out, c);
    out << "    explicit " << source << "(QObject *parent = nullptr) : QObject(parent) {\n";
    writeRegisterPods(out, pods, "        ");
    out << "    }\n    ~" << source << "() override = default;\n\n";
    for (const Property &p : c.properties) {
        out << "    virtual " << p.type << ' ' << p.name << "() const = 0;\n";
        if (p.mode != Mode::Constant)
            out << "    virtual void set" << capitalized(p.name) << '(' << paramDecl({p.type, p.name}, &c) << ") = 0;\n";
    }
    out << "\nQ_SIGNALS:\n";
    for (const Property &p : c.properties) {
        if (hasNotify(p))
            out << "    void " << p.name << "Changed(" << paramDecl({p.type, p.name}, &c) << ");\n";
    }
    for (const Method &m : c.signals)
        out << "    void " << m.name << '(' << paramList(m.params, &c) << ");\n";
    out << "\npublic Q_SLOTS:\n";
    for (const Property &p : c.properties) {
        if (p.mode == Mode::ReadPush) {
            out << "    virtual void push" << capitalized(p.name) << '(' << paramDecl({p.type, p.name}, &c) << ") { set"
                << capitalized(p.name) << '(' << p.name << "); }\n";
        }
    }
    for (const Method &m : c.slots)
        out << "    virtual " << m.returnType << ' ' << m.name << '(' << paramList(m.params, &c) << ") = 0;\n";
    out << "};\n\n";

    // The simple source keeps the properties in members.
    const std::string simple = c.name + "SimpleSource";
    out << "class " << simple << " : public " << source << " {\n    Q_OBJECT\npublic:\n";
    out << "    explicit " << simple << "(QObject *parent = nullptr) : " << source << "(parent)";
    for (const Property &p : c.properties) {
        if (!p.defaultValue.empty())
            out << ", m_" << p.name << '(' << p.defaultValue << ')';
    }
    out << " {}\n";
    // A constructor that takes every property, as Qt's repc writes it.
    if (!c.properties.empty()) {
        out << "    explicit " << simple << '(';
        for (std::size_t i = 0; i < c.properties.size(); ++i)
            out << (i ? ", " : "") << paramDecl({c.properties[i].type, c.properties[i].name}, &c);
        out << ", QObject *parent = nullptr)\n        : " << source << "(parent)";
        for (const Property &p : c.properties)
            out << ", m_" << p.name << '(' << p.name << ')';
        out << " {}\n";
    }
    out << "    ~" << simple << "() override = default;\n\n";
    for (const Property &p : c.properties) {
        out << "    " << p.type << ' ' << p.name << "() const override { return m_" << p.name << "; }\n";
        if (p.mode != Mode::Constant) {
            out << "    void set" << capitalized(p.name) << '(' << paramDecl({p.type, p.name}, &c) << ") override {\n";
            out << "        if (" << p.name << " == m_" << p.name << ")\n            return;\n";
            out << "        m_" << p.name << " = " << p.name << ";\n";
            out << "        emit " << p.name << "Changed(m_" << p.name << ");\n    }\n";
        }
    }
    out << "\nprivate:\n";
    for (const Property &p : c.properties)
        out << "    " << p.type << " m_" << p.name << (p.defaultValue.empty() ? "{}" : "") << ";\n";
    out << "};\n\n";

    out << "template <class ObjectType> struct " << c.name << "SourceAPI {\n";
    out << "    static const char *name() { return \"" << c.name << "\"; }\n";
    out << "    static const QMetaObject &apiMetaObject() { return " << source << "::staticMetaObject; }\n";
    out << "};\n\n";
}

void writeReplica(std::ostream &out, const ClassDef &c, const std::vector<PodDef> &pods) {
    const std::string replica = c.name + "Replica";
    out << "class " << replica << " : public QRemoteObjectReplica {\n    Q_OBJECT\n";
    out << "    Q_CLASSINFO(QCLASSINFO_REMOTEOBJECT_TYPE, \"" << c.name << "\")\n";
    out << "    Q_CLASSINFO(QCLASSINFO_REMOTEOBJECT_SIGNATURE, \"" << c.signature << "\")\n";
    std::string persisted;
    for (std::size_t i = 0; i < c.properties.size(); ++i) {
        if (c.properties[i].persisted)
            persisted += (persisted.empty() ? "" : ",") + std::to_string(i);
    }
    if (!persisted.empty())
        out << "    Q_CLASSINFO(\"RemoteObject Persisted\", \"" << persisted << "\")\n";
    for (const Property &p : c.properties) {
        out << "    Q_PROPERTY(" << p.type << ' ' << p.name << " READ " << p.name;
        if (p.mode == Mode::ReadWrite)
            out << " WRITE set" << capitalized(p.name);
        if (hasNotify(p))
            out << " NOTIFY " << p.name << "Changed";
        else
            out << " CONSTANT";
        out << ")\n";
    }
    out << "public:\n";
    writeEnums(out, c);
    out << "    " << replica << "() : QRemoteObjectReplica() { initialize(); }\n";
    if (persisted.empty()) {
        out << "    ~" << replica << "() override = default;\n\n";
    } else {
        // The replica saves its persisted properties while it is still of its own class; the base class restores them
        // when the replica gets its node.
        out << "    ~" << replica << "() override {\n        QVariantList values;\n";
        for (std::size_t i = 0; i < c.properties.size(); ++i) {
            if (c.properties[i].persisted)
                out << "        values.append(propAsVariant(" << i << "));\n";
        }
        out << "        persistProperties(QString::fromLatin1(\"" << c.name << "\"), QByteArray(\"" << c.signature
            << "\"), values);\n    }\n\n";
    }
    for (std::size_t i = 0; i < c.properties.size(); ++i) {
        const Property &p = c.properties[i];
        out << "    " << p.type << ' ' << p.name << "() const { return propAsVariant(" << i << ").value<" << p.type
            << ">(); }\n";
        if (p.mode == Mode::ReadWrite) {
            out << "    void set" << capitalized(p.name) << '(' << paramDecl({p.type, p.name}, &c) << ") {\n";
            out << "        static const int index = staticMetaObject.indexOfProperty(\"" << p.name << "\");\n";
            out << "        send(QMetaObject::WriteProperty, index, QVariantList{QVariant::fromValue(" << p.name
                << ")});\n    }\n";
        }
    }
    out << "\nQ_SIGNALS:\n";
    for (const Property &p : c.properties) {
        if (hasNotify(p))
            out << "    void " << p.name << "Changed(" << paramDecl({p.type, p.name}, &c) << ");\n";
    }
    for (const Method &m : c.signals)
        out << "    void " << m.name << '(' << paramList(m.params, &c) << ");\n";
    out << "\npublic Q_SLOTS:\n";
    auto writeCall = [&](const Method &m, const std::string &returnType) {
        out << "    " << returnType << ' ' << m.name << '(' << paramList(m.params, &c) << ") {\n";
        out << "        static const int index = staticMetaObject.indexOfSlot(\"" << escape(normalizedSignature(m))
            << "\");\n";
        out << "        QVariantList args;\n";
        for (const Param &p : m.params)
            out << "        args.append(QVariant::fromValue(" << p.name << "));\n";
        if (returnType == "void")
            out << "        send(QMetaObject::InvokeMetaMethod, index, args);\n";
        else
            out << "        return " << returnType << "(sendWithReply(QMetaObject::InvokeMetaMethod, index, args));\n";
        out << "    }\n";
    };
    for (const Property &p : c.properties) {
        if (p.mode == Mode::ReadPush) {
            Method push;
            push.name = "push" + capitalized(p.name);
            push.params.push_back({p.type, p.name});
            writeCall(push, "void");
        }
    }
    for (const Method &m : c.slots)
        writeCall(m, m.returnType == "void" ? "void" : "QRemoteObjectPendingReply<" + m.returnType + ">");
    out << "\nprotected:\n    void initialize() override {\n";
    writeRegisterPods(out, pods, "        ");
    out << "        QVariantList properties;\n";
    for (const Property &p : c.properties) {
        out << "        properties.append(QVariant::fromValue(" << p.type << '(' << p.defaultValue << ")));\n";
    }
    out << "        setProperties(std::move(properties));\n    }\n\n";
    out << "private:\n";
    out << "    explicit " << replica << "(QRemoteObjectNode *node, const QString &name = QString())\n";
    out << "        : QRemoteObjectReplica(ConstructWithNode) {\n        initialize();\n        initializeNode(node, name);\n"
        << "    }\n";
    out << "    friend class QRemoteObjectNode;\n};\n\n";
}

int usage() {
    std::fprintf(stderr, "Usage: ntrepc [-i rep] -o source|replica|merged <input.rep> <output.h>\n");
    return 2;
}

} // namespace

int main(int argc, char **argv) {
    std::string kind;
    std::vector<std::string> files;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "-o" && i + 1 < argc) {
            kind = argv[++i];
        } else if (arg == "-i" && i + 1 < argc) {
            const std::string input = argv[++i];
            if (input != "rep") {
                std::fprintf(stderr, "ntrepc: only .rep input is supported\n");
                return 2;
            }
        } else if (arg == "-v" || arg == "--version") {
            std::printf("ntrepc %s\n", NT_VERSION_STRING);
            return 0;
        } else if (arg == "-h" || arg == "--help") {
            usage();
            return 0;
        } else {
            files.push_back(arg);
        }
    }
    if (kind != "source" && kind != "replica" && kind != "merged")
        return usage();
    if (files.size() != 2)
        return usage();

    std::ifstream in(files[0], std::ios::binary);
    if (!in) {
        std::fprintf(stderr, "ntrepc: cannot read %s\n", files[0].c_str());
        return 1;
    }
    std::stringstream buffer;
    buffer << in.rdbuf();
    RepFile rep = Parser(files[0], buffer.str()).parse();
    for (ClassDef &c : rep.classes)
        c.signature = computeSignature(c, rep.pods);

    std::ostringstream out;
    out << "// Generated by ntrepc " << NT_VERSION_STRING << " from " << files[0] << ". Do not edit.\n";
    out << "#pragma once\n\n";
    out << "#include <QtCore/qdatastream.h>\n#include <QtCore/qmetatype.h>\n#include <QtCore/qobject.h>\n";
    out << "#include <QtCore/qvariant.h>\n";
    out << "#include <QtRemoteObjects/qremoteobjectnode.h>\n";
    if (kind != "source")
        out << "#include <QtRemoteObjects/qremoteobjectpendingcall.h>\n#include <QtRemoteObjects/qremoteobjectreplica.h>\n";
    out << "#include <QtRemoteObjects/qtremoteobjectglobal.h>\n";
    out << "\n#include <utility>\n\n";
    for (const std::string &line : rep.preprocessor)
        out << line << '\n';
    if (!rep.preprocessor.empty())
        out << '\n';
    writePods(out, rep.pods);
    for (const ClassDef &c : rep.classes) {
        if (kind != "replica")
            writeSource(out, c, rep.pods);
        if (kind != "source")
            writeReplica(out, c, rep.pods);
    }

    // Write only when the text changed, so that a rebuild does not recompile what includes it.
    const std::string text = out.str();
    {
        std::ifstream existing(files[1], std::ios::binary);
        if (existing) {
            std::stringstream old;
            old << existing.rdbuf();
            if (old.str() == text)
                return 0;
        }
    }
    std::ofstream file(files[1], std::ios::binary | std::ios::trunc);
    if (!file) {
        std::fprintf(stderr, "ntrepc: cannot write %s\n", files[1].c_str());
        return 1;
    }
    file << text;
    return file.good() ? 0 : 1;
}
