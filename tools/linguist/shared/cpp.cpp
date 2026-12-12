// MIT License - see LICENSE
//
// The C++ extractor of ntlupdate. Like lupdate's own parser it does not preprocess or compile: it reads the tokens,
// follows the namespaces and classes it sees (in the file and in the files it includes) to name the context of each
// tr(), and records the calls that mark texts for translation. Every rule here was settled by running lupdate on test
// sources, including where lupdate does something a compiler would not (it reads both branches of #if, takes
// `p->tr()` for an error, gives a namespace's functions the namespace as context).

#include "translator.h"

#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qset.h>

#include <algorithm>
#include <memory>
#include <vector>

namespace NtLinguist {

void Extraction::add(Message message) {
    // A message repeats another with its id, or with its text when one of the two has no id.
    const QString text = message.context + QChar(0) + message.sourceText + QChar(0) + message.comment;
    qsizetype found = -1;
    if (!message.id.isEmpty())
        found = ids.value(message.id, -1);
    if (found < 0) {
        for (const qsizetype candidate : texts.value(text)) {
            if (message.id.isEmpty() || messages.at(candidate).id.isEmpty()) {
                found = candidate;
                break;
            }
        }
    }
    if (found < 0) {
        if (!message.id.isEmpty())
            ids.insert(message.id, messages.size());
        texts[text].append(messages.size());
        const auto context = fileContexts.constFind(message.context);
        const int rank = context != fileContexts.cend() ? *context : int(fileContexts.size());
        if (context == fileContexts.cend())
            fileContexts.insert(message.context, rank);
        groups.emplace_back(file, rank);
        messages.append(std::move(message));
        return;
    }
    // A repetition adds its location, and what the first lacks; one that contradicts the first is left out.
    Message &first = messages[found];
    const QString name = first.id.isEmpty()
                             ? QStringLiteral("message '%1//%2%3'")
                                   .arg(first.context, first.sourceText,
                                        first.comment.isEmpty() ? QString() : QStringLiteral("//") + first.comment)
                             : QStringLiteral("message with id '%1'").arg(first.id);
    if (!message.id.isEmpty() && !message.sourceText.isEmpty()) {
        if (first.sourceText.isEmpty()) {
            // The message is found by the repeat's text from now on too.
            first.sourceText = message.sourceText;
            texts[text].append(found);
        } else if (first.sourceText != message.sourceText) {
            conflicts.append(QStringLiteral("Contradicting source strings for %1.").arg(name));
            return;
        }
    }
    if (!message.extras.isEmpty()) {
        if (first.extras.isEmpty()) {
            first.extras = message.extras;
        } else if (first.extras != message.extras) {
            conflicts.append(QStringLiteral("Contradicting meta data for %1.").arg(name));
            return;
        }
    }
    static const QString separator = QStringLiteral("\n----------\n");
    if (!message.extraComment.isEmpty()) {
        if (first.extraComment.isEmpty())
            first.extraComment = message.extraComment;
        else if (!first.extraComment.split(separator).contains(message.extraComment))
            first.extraComment += separator + message.extraComment;
    }
    // The id of a repeat is forgotten when the first had none.
    for (const Location &location : std::as_const(message.locations)) {
        bool known = false;
        for (const Location &l : std::as_const(first.locations))
            known = known || (l.fileName == location.fileName && l.line == location.line);
        if (!known)
            first.locations.append(location);
    }
}

void Extraction::append(Message message) {
    const auto context = fileContexts.constFind(message.context);
    const int rank = context != fileContexts.cend() ? *context : int(fileContexts.size());
    if (context == fileContexts.cend())
        fileContexts.insert(message.context, rank);
    groups.emplace_back(file, rank);
    messages.append(std::move(message));
}

void Extraction::startFile() {
    ++file;
    fileContexts.clear();
}

void Extraction::groupByFile() {
    std::vector<qsizetype> order(static_cast<std::size_t>(messages.size()));
    for (std::size_t i = 0; i < order.size(); ++i)
        order[i] = qsizetype(i);
    std::stable_sort(order.begin(), order.end(), [this](qsizetype a, qsizetype b) {
        return groups[static_cast<std::size_t>(a)] < groups[static_cast<std::size_t>(b)];
    });
    QList<Message> sorted;
    sorted.reserve(messages.size());
    std::vector<std::pair<int, int>> sortedGroups;
    for (const qsizetype i : order) {
        sorted.append(std::move(messages[i]));
        sortedGroups.push_back(groups[static_cast<std::size_t>(i)]);
    }
    messages = std::move(sorted);
    groups = std::move(sortedGroups);
    ids.clear(); // the indexes no longer hold
    texts.clear();
}

namespace cpp { // not anonymous: CppExtractor::Private holds its types

enum class Tok { End, Ident, String, Char, Number, Punct, Include, If, Else, Endif, Meta, Translator, Warning };

struct Token {
    Tok type = Tok::End;
    QByteArray text;  // an identifier, a punctuator, an #include's file, a comment's text
    QByteArray value; // a string literal's bytes, escapes decoded
    int line = 0;
    char meta = 0;            // ':', '=', '~' or '%' for a Meta token
    bool angle = false;       // #include <...>
    bool spaced = false;      // white space before it
    bool lineComment = false; // a Meta token from a // comment
};

static bool isIdentStart(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || static_cast<unsigned char>(c) >= 0x80;
}
static bool isIdentChar(char c) { return isIdentStart(c) || (c >= '0' && c <= '9'); }
static bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; }
static int hexValue(char c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

// The bytes of a run of \u and \U escapes: their UTF-16 code units (\U is cut to 16 bits), a surrogate pair as one
// character, a lone surrogate dropped.
static void appendUnicode(QByteArray *out, std::vector<char16_t> *units) {
    for (std::size_t i = 0; i < units->size(); ++i) {
        const char16_t u = (*units)[i];
        if (QChar::isHighSurrogate(u) && i + 1 < units->size() && QChar::isLowSurrogate((*units)[i + 1])) {
            const QChar pair[2] = {QChar(u), QChar((*units)[i + 1])};
            out->append(QString(pair, 2).toUtf8());
            ++i;
        } else if (!QChar::isSurrogate(u)) {
            out->append(QString(QChar(u)).toUtf8());
        }
    }
    units->clear();
}

// The bytes of the body of a string literal (between the quotes), with its escapes: \x takes at most two digits and
// an octal escape three, an unknown escape is its character.
static QByteArray decodeEscapes(const QByteArray &body) {
    QByteArray out;
    std::vector<char16_t> units;
    for (qsizetype i = 0; i < body.size(); ++i) {
        const char c = body.at(i);
        if (c != '\\' || i + 1 >= body.size()) {
            appendUnicode(&out, &units);
            out.append(c);
            continue;
        }
        const char e = body.at(++i);
        if (e == 'u' || e == 'U') {
            const int digits = e == 'u' ? 4 : 8;
            uint value = 0;
            int n = 0;
            while (n < digits && i + 1 < body.size() && hexValue(body.at(i + 1)) >= 0) {
                value = value * 16 + static_cast<uint>(hexValue(body.at(++i)));
                ++n;
            }
            units.push_back(static_cast<char16_t>(value & 0xffff));
            continue;
        }
        appendUnicode(&out, &units);
        switch (e) {
        case 'a':
            out.append('\a');
            break;
        case 'b':
            out.append('\b');
            break;
        case 'f':
            out.append('\f');
            break;
        case 'n':
            out.append('\n');
            break;
        case 'r':
            out.append('\r');
            break;
        case 't':
            out.append('\t');
            break;
        case 'v':
            out.append('\v');
            break;
        case 'x': {
            int value = 0, n = 0;
            while (n < 2 && i + 1 < body.size() && hexValue(body.at(i + 1)) >= 0) {
                value = value * 16 + hexValue(body.at(++i));
                ++n;
            }
            if (n == 0)
                out.append('x');
            else
                out.append(static_cast<char>(value));
            break;
        }
        default:
            if (e >= '0' && e <= '7') {
                int value = e - '0', n = 1;
                while (n < 3 && i + 1 < body.size() && body.at(i + 1) >= '0' && body.at(i + 1) <= '7') {
                    value = value * 8 + (body.at(++i) - '0');
                    ++n;
                }
                out.append(static_cast<char>(value & 0xff));
            } else {
                out.append(e);
            }
        }
    }
    appendUnicode(&out, &units);
    return out;
}

// Splits a file into tokens. Line splices are removed first; each character keeps the line it came from.
class Lexer {
public:
    explicit Lexer(const QByteArray &data) {
        text.reserve(data.size());
        lines.reserve(static_cast<std::size_t>(data.size()) + 1);
        int line = 1;
        for (qsizetype i = 0; i < data.size(); ++i) {
            const char c = data.at(i);
            if (c == '\\' && i + 1 < data.size() && (data.at(i + 1) == '\n' || data.at(i + 1) == '\r')) {
                qsizetype j = i + 1;
                if (data.at(j) == '\r' && j + 1 < data.size() && data.at(j + 1) == '\n')
                    ++j;
                ++line;
                i = j;
                continue;
            }
            text.append(c);
            lines.push_back(line);
            if (c == '\n')
                ++line;
        }
        lines.push_back(line);
    }

    std::vector<Token> tokens() {
        std::vector<Token> out;
        sink = &out;
        bool lineStart = true;
        while (pos < text.size()) {
            const char c = text.at(pos);
            if (c == '\n') {
                lineStart = true;
                ++pos;
                continue;
            }
            if (isSpace(c)) {
                ++pos;
                continue;
            }
            if (c == '#' && lineStart) {
                directive(&out);
                continue;
            }
            lineStart = false;
            if (c == '/' && peek(1) == '/') {
                const qsizetype end = text.indexOf('\n', pos);
                const qsizetype stop = end < 0 ? text.size() : end;
                comment(&out, text.mid(pos + 2, stop - pos - 2), lineAt(pos), true);
                pos = stop;
                continue;
            }
            if (c == '/' && peek(1) == '*') {
                qsizetype end = text.indexOf("*/", pos + 2);
                if (end < 0) {
                    problem(lineAt(pos), "Unterminated C++ comment");
                    end = text.size();
                }
                comment(&out, text.mid(pos + 2, end - pos - 2), lineAt(pos), false);
                pos = std::min(end + 2, text.size());
                continue;
            }
            const int line = lineAt(pos);
            if (isIdentStart(c)) {
                const qsizetype start = pos;
                while (pos < text.size() && isIdentChar(text.at(pos)))
                    ++pos;
                const QByteArray word = text.mid(start, pos - start);
                if (pos < text.size() && text.at(pos) == '"' && isStringPrefix(word)) {
                    out.push_back(stringLiteral(word.endsWith('R'), line));
                    continue;
                }
                if (pos < text.size() && text.at(pos) == '\'' &&
                    (word == "L" || word == "u" || word == "U" || word == "u8")) {
                    skipQuoted('\'');
                    out.push_back({Tok::Char, {}, {}, line});
                    continue;
                }
                out.push_back({Tok::Ident, word, {}, line});
                continue;
            }
            if (c >= '0' && c <= '9') {
                const qsizetype start = pos;
                while (pos < text.size()) {
                    const char d = text.at(pos);
                    if (isIdentChar(d) || d == '.' ||
                        (d == '\'' && pos + 1 < text.size() && isIdentChar(text.at(pos + 1))))
                        ++pos;
                    else if ((d == '+' || d == '-') && (text.at(pos - 1) == 'e' || text.at(pos - 1) == 'E' ||
                                                        text.at(pos - 1) == 'p' || text.at(pos - 1) == 'P'))
                        ++pos;
                    else
                        break;
                }
                out.push_back({Tok::Number, text.mid(start, pos - start), {}, line});
                continue;
            }
            if (c == '"') {
                out.push_back(stringLiteral(false, line));
                continue;
            }
            if (c == '\'') {
                skipQuoted('\'');
                out.push_back({Tok::Char, {}, {}, line});
                continue;
            }
            if ((c == ':' && peek(1) == ':') || (c == '-' && peek(1) == '>')) {
                Token t{Tok::Punct, text.mid(pos, 2), {}, line};
                t.spaced = pos > 0 && isSpace(text.at(pos - 1));
                out.push_back(std::move(t));
                pos += 2;
                continue;
            }
            out.push_back({Tok::Punct, QByteArray(1, c), {}, line});
            ++pos;
        }
        return out;
    }

private:
    QByteArray text;
    std::vector<int> lines;
    qsizetype pos = 0;
    std::vector<Token> *sink = nullptr; // where tokens() puts them

    char peek(qsizetype ahead) const { return pos + ahead < text.size() ? text.at(pos + ahead) : '\0'; }
    int lineAt(qsizetype at) const { return lines[static_cast<std::size_t>(at)]; }

    static bool isStringPrefix(const QByteArray &w) {
        return w == "L" || w == "u" || w == "U" || w == "u8" || w == "R" || w == "LR" || w == "uR" || w == "UR" ||
               w == "u8R";
    }

    // A character literal; lupdate takes the character after the quote whatever it is, so '' runs on.
    void skipQuoted(char quote) {
        const int line = lineAt(pos);
        ++pos;
        bool first = true;
        while (pos < text.size() && (first || text.at(pos) != quote) && text.at(pos) != '\n') {
            if (text.at(pos) == '\\')
                ++pos;
            ++pos;
            first = false;
        }
        if (pos < text.size() && text.at(pos) == quote)
            ++pos;
        else
            problem(line, "Unterminated C++ character");
    }

    // A warning, in its place among the tokens.
    void problem(int line, const char *message) { sink->push_back({Tok::Warning, message, {}, line}); }

    // At the opening quote.
    Token stringLiteral(bool raw, int line) {
        Token t{Tok::String, {}, {}, line};
        if (raw) {
            const qsizetype open = text.indexOf('(', pos);
            if (open < 0) {
                problem(line, "Unterminated/mismatched C++ Raw string");
                pos = text.size();
                return t;
            }
            const QByteArray close = ')' + text.mid(pos + 1, open - pos - 1) + '"';
            qsizetype end = text.indexOf(close, open + 1);
            if (end < 0) {
                problem(line, "Unterminated/mismatched C++ Raw string");
                end = text.size();
            }
            t.value = text.mid(open + 1, end - open - 1);
            pos = std::min(end + close.size(), text.size());
            return t;
        }
        const qsizetype start = ++pos;
        while (pos < text.size() && text.at(pos) != '"' && text.at(pos) != '\n') {
            if (text.at(pos) == '\\')
                ++pos;
            ++pos;
        }
        t.value = decodeEscapes(text.mid(start, std::min(pos, text.size()) - start));
        if (pos < text.size() && text.at(pos) == '"')
            ++pos;
        else
            problem(line, "Unterminated C++ string");
        return t;
    }

    // A comment: a meta comment (//: //= //~ //% and their /* */ forms, the marker followed by a space) or a
    // TRANSLATOR comment; any other is dropped.
    static void comment(std::vector<Token> *out, const QByteArray &body, int line, bool lineComment) {
        if (!body.isEmpty() && QByteArray(":=~%").contains(body.at(0)) && (body.size() == 1 || isSpace(body.at(1)))) {
            Token t{Tok::Meta, body.mid(1), {}, line};
            t.meta = body.at(0);
            t.lineComment = lineComment;
            out->push_back(t);
            return;
        }
        const QByteArray trimmed = body.trimmed();
        if (trimmed.startsWith("TRANSLATOR") && trimmed.size() > 10 && isSpace(trimmed.at(10)))
            out->push_back({Tok::Translator, trimmed.mid(10), {}, line});
    }

    // At '#' at the start of a line: #include, the #if family; everything else (#define bodies) is skipped.
    void directive(std::vector<Token> *out) {
        const int line = lineAt(pos);
        qsizetype end = pos;
        // The directive ends at the end of the line, but a block comment may carry it on.
        while (end < text.size() && text.at(end) != '\n') {
            if (text.at(end) == '/' && end + 1 < text.size() && text.at(end + 1) == '*') {
                const qsizetype close = text.indexOf("*/", end + 2);
                end = close < 0 ? text.size() : close + 2;
                continue;
            }
            ++end;
        }
        const QByteArray d = text.mid(pos + 1, end - pos - 1).trimmed();
        pos = end;
        qsizetype n = 0;
        while (n < d.size() && isIdentChar(d.at(n)))
            ++n;
        const QByteArray name = d.left(n);
        const QByteArray rest = d.mid(n).trimmed();
        if (name == "include" || name == "include_next" || name == "import") {
            if (rest.startsWith('"') || rest.startsWith('<')) {
                const char close = rest.startsWith('"') ? '"' : '>';
                const qsizetype stop = rest.indexOf(close, 1);
                if (stop > 1) {
                    Token t{Tok::Include, rest.mid(1, stop - 1), {}, line};
                    t.angle = close == '>';
                    out->push_back(t);
                }
            }
        } else if (name == "if" || name == "ifdef" || name == "ifndef") {
            out->push_back({Tok::If, {}, {}, line});
        } else if (name == "else" || name == "elif" || name == "elifdef" || name == "elifndef") {
            out->push_back({Tok::Else, {}, {}, line});
        } else if (name == "endif") {
            out->push_back({Tok::Endif, {}, {}, line});
        }
    }
};

// A namespace or class the parser has seen.
struct Node {
    QString name; // empty for the global namespace
    bool isClass = false;
    bool qobject = false;    // has Q_OBJECT
    QString declaredContext; // from Q_DECLARE_TR_FUNCTIONS
    // The node of the file that declared it first. lupdate shares a header's declarations among the files that include
    // it, so what is said about one of them ("lacks Q_OBJECT") is said once for all.
    Node *origin = this;
    bool warnedLacks = false; // on the origin
    Node *parent = nullptr;
    // How many using directives the parent had when this was declared, -1 if not known: only those lead on from here.
    qsizetype parentUsings = -1;
    std::vector<std::unique_ptr<Node>> children;
    QHash<QString, Node *> named;   // children, namespace aliases and using declarations
    QHash<QString, Node *> aliases; // the namespace aliases and using declarations among them

    // A class that an included file declared keeps what lupdate learned there: a Q_OBJECT or
    // Q_DECLARE_TR_FUNCTIONS in the including file's own definition of it does not count.
    void markQObject() {
        if (origin == this)
            qobject = true;
    }
    void declareContext(const QString &context) {
        if (origin == this)
            declaredContext = context;
    }

    // The names from the global namespace down to this one.
    QStringList path() const {
        QStringList parts;
        for (const Node *n = this; n && n->parent; n = n->parent)
            parts.prepend(n->name);
        return parts;
    }

    Node *find(const QStringList &names) {
        Node *n = this;
        for (const QString &part : names) {
            Node *next = n->named.value(part);
            if (!next || next->parent != n)
                return nullptr;
            n = next;
        }
        return n;
    }

    // Adds the namespaces and classes of `other`, another file's, to this tree.
    void merge(const Node &other) {
        qobject = qobject || other.qobject;
        if (!other.declaredContext.isEmpty())
            declaredContext = other.declaredContext;
        for (const auto &c : other.children) {
            const bool known = find({c->name}) != nullptr;
            Node *mine = child(c->name, c->isClass);
            if (!known)
                mine->origin = c->origin;
            mine->merge(*c);
        }
    }
    // Then their aliases, once every node exists.
    void mergeAliases(const Node &other, Node *globalNamespace) {
        for (auto it = other.aliases.cbegin(); it != other.aliases.cend(); ++it) {
            if (Node *target = globalNamespace->find(it.value()->path())) {
                named.insert(it.key(), target);
                aliases.insert(it.key(), target);
            }
        }
        for (const auto &c : other.children)
            if (Node *mine = find({c->name}))
                mine->mergeAliases(*c, globalNamespace);
    }

    QString fullName() const {
        QStringList parts;
        for (const Node *n = this; n && n->parent; n = n->parent)
            parts.prepend(n->name);
        return parts.join(QLatin1String("::"));
    }

    Node *child(const QString &childName, bool cls) {
        if (Node *existing = named.value(childName))
            if (existing->parent == this) {
                existing->isClass = existing->isClass || cls;
                return existing;
            }
        auto node = std::make_unique<Node>();
        node->name = childName;
        node->isClass = cls;
        node->parent = this;
        Node *raw = node.get();
        children.push_back(std::move(node));
        named.insert(childName, raw);
        return raw;
    }
};

// What a tr() gets its context from: a namespace or class, or the qualification of a function whose class was not
// found, as written.
struct Target {
    Node *node = nullptr;
    QString unresolved;
    // All the classes or namespaces the name could mean, in the order tr() tries them for a context; `node`, which a
    // warning names when none has one, is among them. Empty for `node` alone.
    QList<Node *> candidates;
    bool valid() const { return node || !unresolved.isEmpty(); }
    // What a declaration means by the name: the innermost match.
    Node *innermost() const { return candidates.isEmpty() ? node : candidates.constFirst(); }
};

struct Scope {
    enum class Kind { Namespace, Class, Function, Block };
    Kind kind = Kind::Namespace;
    Node *node = nullptr;   // the namespace or class; for a function, its class if it is qualified
    bool noContext = false; // an anonymous namespace
    bool inBlock = false;   // a namespace opened inside a block (extern "C" { }): still read as a block
    Target target;          // a function's
    QStringList qualifier;  // a function's qualification, resolved when a tr() needs it
    bool qualifierGlobal = false;
    bool resolved = false;
    QList<Node *> usings; // using namespace
    int line = 0;         // of its opening brace
    int functionId = 0;   // a function's, to tell it from the others

    // The namespace or class that is current in this scope, if any.
    Node *namespaceNode() const { return kind == Kind::Namespace || kind == Kind::Class ? node : nullptr; }

    static Scope make(Kind kind, Node *node) {
        Scope s;
        s.kind = kind;
        s.node = node;
        return s;
    }
};

// A qualified name as written: "A::B::c", "::d".
struct Name {
    QStringList parts;
    bool global = false;
    int line = 0;
};

} // namespace cpp

using namespace cpp;

// What lupdate remembers of a file it has read: its namespaces and classes, and the namespaces it uses.
struct CppFileResult {
    std::unique_ptr<Node> root;
    QList<QStringList> usings;
};

struct CppExtractor::Private {
    CppOptions options;
    Extraction *extraction = nullptr;
    QHash<QString, std::shared_ptr<CppFileResult>> files; // by absolute path, for the whole run
    QSet<QString> reading;                                // files being read, against include loops
    std::vector<std::shared_ptr<CppFileResult>> kept;     // every result, for the nodes that point into them
};

namespace {

// Reads one file: a source file, whose messages are kept, or a header it includes, read on its own for its
// declarations.
class Parser {
public:
    explicit Parser(CppExtractor::Private *shared)
        : d(shared), options(shared->options), extraction(shared->extraction) {}

    // Reads `path` and remembers what it declares; keeps its messages if `extract`.
    // Parses `path`; `name` is the name of the file in warnings and locations, as it was given.
    std::shared_ptr<CppFileResult> parseFile(const QString &path, bool extract, const QString &name = QString()) {
        root = std::make_unique<Node>();
        scopes.clear();
        scopes.push_back(Scope::make(Scope::Kind::Namespace, root.get()));
        d->reading.insert(path);
        parse(path, extract, name.isEmpty() ? path : name);
        d->reading.remove(path);
        auto result = std::make_shared<CppFileResult>();
        for (Node *n : std::as_const(scopes.front().usings))
            result->usings.append(n->path());
        result->root = std::move(root);
        d->files.insert(path, result);
        d->kept.push_back(result);
        return result;
    }

private:
    CppExtractor::Private *d;
    const CppOptions &options;
    Extraction *extraction;
    std::unique_ptr<Node> root;
    std::vector<Scope> scopes;
    QString file; // the file being read
    bool extracting = false;
    std::vector<Token> toks;
    std::size_t at = 0;

    // The statement being read at namespace or class level.
    struct Statement {
        bool keywordNamespace = false, keywordClass = false, keywordEnum = false, keywordUnion = false;
        bool keywordExtern = false, keywordUsing = false, keywordTypedef = false, keywordTemplate = false;
        bool paren = false;  // a '(' at its top level
        bool equals = false; // a '=' at its top level
        bool baseClause = false;
        int parens = 0;
        Name declarator; // the name before the first top-level '(' or '='
        Name className;  // in a class head, the last name before the base clause
        bool haveDeclarator = false;
        bool namespaceName = false; // a name came after the namespace keyword
        bool accessOnly = true;     // only access specifiers so far
        Target target;
        bool resolved = false;
    } st;

    Name cur;  // the qualified name being read
    Name last; // the last one read
    // The qualification of a translate() or qtTrId(), which lupdate keeps for the next tr() or QT_TR_NOOP() of the
    // statement; another identifier or a ';' drops it.
    Name pending;

    // Meta data waiting for the next message.
    struct Meta {
        QStringList extra;
        QList<std::pair<QString, QString>> extras;
        QByteArray source;
        bool haveSource = false;
        QString id;
        bool empty() const { return extra.isEmpty() && extras.isEmpty() && !haveSource && id.isEmpty(); }
    } meta;

    // #if bookkeeping: the scopes at the #if and at the end of its first branch.
    int braces = 0;    // open; what an #else takes back
    int braceLine = 0; // of the outermost, which an #else leaves alone

    // The parentheses (or brackets) open anywhere, and the line of the outermost.
    struct Parens {
        int depth = 0;
        int line = 0;
    } parens, brackets;

    struct Conditional {
        std::vector<Scope> atIf;
        Statement statementAtIf;
        Parens parensAtIf;
        Parens bracketsAtIf;
        int bracesAtIf = 0;
        std::vector<Scope> afterFirst;
        Statement statementAfterFirst;
        Parens parensAfterFirst;
        Parens bracketsAfterFirst;
        int bracesAfterFirst = 0;
        Scope functionAfterFirst;
        bool inElse = false;
        int elseLine = 0; // of the #else that began the branch being read
    };
    std::vector<Conditional> conditionals;

    // The function whose body lupdate is in: the last one opened, until it closes. Unlike the braces, an #else does
    // not take it back.
    Scope function;
    int functions = 0;

    // Warnings are given for headers too, each time one is read.
    void warn(int line, const QString &text) {
        extraction->warnings.append(QStringLiteral("%1:%2: %3").arg(file).arg(line).arg(text));
    }

    void parse(const QString &path, bool extract, const QString &name) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly))
            return;
        const QString savedFile = file;
        const bool savedExtracting = extracting;
        std::vector<Token> savedToks = std::move(toks);
        const std::size_t savedAt = at;
        const Statement savedStatement = st;
        const Meta savedMeta = meta;
        std::vector<Conditional> savedConditionals = std::move(conditionals);
        file = name;
        extracting = extract;
        toks = Lexer(f.readAll()).tokens();
        at = 0;
        st = Statement();
        meta = Meta();
        conditionals.clear();
        run();
        // What is still open at the end: the outermost brace, else parenthesis, else bracket.
        if (braces > 0)
            warn(braceLine, QStringLiteral("Unbalanced opening brace in C++ code (or abuse of the C++ preprocessor)"));
        else if (parens.depth > 0)
            warn(parens.line,
                 QStringLiteral("Unbalanced opening parenthesis in C++ code (or abuse of the C++ preprocessor)"));
        else if (brackets.depth > 0)
            warn(brackets.line,
                 QStringLiteral("Unbalanced opening bracket in C++ code (or abuse of the C++ preprocessor)"));
        file = savedFile;
        extracting = savedExtracting;
        toks = std::move(savedToks);
        at = savedAt;
        st = savedStatement;
        meta = savedMeta;
        conditionals = std::move(savedConditionals);
    }

    const Token &tok(std::size_t i) const {
        static const Token end;
        return i < toks.size() ? toks[i] : end;
    }
    bool isPunct(std::size_t i, const char *p) const { return tok(i).type == Tok::Punct && tok(i).text == p; }
    bool isIdent(std::size_t i, const char *w) const { return tok(i).type == Tok::Ident && tok(i).text == w; }

    Scope &top() { return scopes.back(); }
    bool atDeclarationLevel() {
        const Scope &s = top();
        return (s.kind == Scope::Kind::Namespace && !s.inBlock) || s.kind == Scope::Kind::Class;
    }

    void resetStatement() { st = Statement(); }

    void run() {
        while (at < toks.size()) {
            const Token &t = toks[at];
            switch (t.type) {
            case Tok::Include:
                include(t);
                ++at;
                break;
            case Tok::If:
                conditionals.push_back({scopes, st, parens, brackets, braces, {}, {}, {}, {}, 0, {}, false, 0});
                ++at;
                break;
            case Tok::Else:
                if (!conditionals.empty()) {
                    Conditional &c = conditionals.back();
                    if (!c.inElse) {
                        c.inElse = true;
                        c.afterFirst = scopes;
                        c.statementAfterFirst = st;
                        c.parensAfterFirst = parens;
                        c.bracketsAfterFirst = brackets;
                        c.bracesAfterFirst = braces;
                        c.functionAfterFirst = function;
                        c.elseLine = t.line;
                        keepResolution(c.atIf);
                    } else {
                        checkBranch(c, true);
                        c.elseLine = t.line; // a mismatch is reported at the #else that began the branch
                    }
                    keepUsings(c.atIf);
                    keepFunction(c.atIf);
                    keepNamespaces(c.atIf);
                    scopes = c.atIf;
                    st = c.statementAtIf;
                    parens.depth = c.parensAtIf.depth;
                    brackets.depth = c.bracketsAtIf.depth;
                    braces = c.bracesAtIf;
                }
                ++at;
                break;
            case Tok::Endif:
                if (!conditionals.empty()) {
                    Conditional c = std::move(conditionals.back());
                    conditionals.pop_back();
                    if (c.inElse) {
                        checkBranch(c, false);
                        // The end of the #if branch comes back whole, but for the using directives.
                        keepUsings(c.afterFirst);
                        scopes = std::move(c.afterFirst);
                        function = c.functionAfterFirst;
                        st = c.statementAfterFirst;
                        parens.depth = c.parensAfterFirst.depth;
                        brackets.depth = c.bracketsAfterFirst.depth;
                        braces = c.bracesAfterFirst;
                    }
                }
                ++at;
                break;
            case Tok::Meta:
                metaComment(t);
                ++at;
                break;
            case Tok::Translator:
                translatorComment(t);
                ++at;
                break;
            case Tok::Warning:
                warn(t.line, QString::fromUtf8(t.text));
                ++at;
                break;
            default:
                token();
            }
        }
    }

    // What the first branch of an #if learned about the qualification of a function stays for the later branches
    // (lupdate does not warn twice); what a later branch learns is dropped with the rest of its state.
    void keepResolution(std::vector<Scope> &into) const {
        const std::size_t n = std::min(into.size(), scopes.size());
        for (std::size_t i = 0; i < n; ++i) {
            const Scope &from = scopes[i];
            Scope &to = into[i];
            if (from.resolved && !to.resolved && from.kind == to.kind && from.qualifier == to.qualifier) {
                to.target = from.target;
                to.resolved = true;
            }
        }
    }

    // A using directive holds whatever branch of an #if it is in: lupdate does not take it back.
    void keepUsings(std::vector<Scope> &into) const {
        const std::size_t n = std::min(into.size(), scopes.size());
        for (std::size_t i = 0; i < n; ++i)
            if (into[i].kind == scopes[i].kind && into[i].node == scopes[i].node)
                into[i].usings = scopes[i].usings;
    }

    // At an #else lupdate takes back only the number of braces open: the namespaces and classes stay as the #if
    // branch left them.
    // When they differ, `into` gets them, then as many blocks as it needs for its braces, the first standing for the
    // function lupdate is in.
    void keepNamespaces(std::vector<Scope> &into) const {
        const auto named = [](const std::vector<Scope> &v) {
            std::vector<const Scope *> r;
            for (const Scope &s : v)
                if (s.kind == Scope::Kind::Namespace || s.kind == Scope::Kind::Class)
                    r.push_back(&s);
            return r;
        };
        const std::vector<const Scope *> now = named(scopes);
        const std::vector<const Scope *> then = named(into);
        const bool same =
            std::equal(now.begin(), now.end(), then.begin(), then.end(), [](const Scope *a, const Scope *b) {
                return a->kind == b->kind && a->node == b->node && a->noContext == b->noContext;
            });
        if (same)
            return;
        std::vector<Scope> rebuilt;
        for (const Scope *s : now) {
            rebuilt.push_back(*s);
            rebuilt.back().inBlock = false;
        }
        for (std::size_t i = rebuilt.size(); i < into.size(); ++i) {
            Scope block = Scope::make(Scope::Kind::Block, nullptr);
            if (i == rebuilt.size() && function.functionId != 0)
                block = function;
            rebuilt.push_back(block);
        }
        into = std::move(rebuilt);
    }

    // The innermost function of `into` becomes the one lupdate is in, or none.
    void keepFunction(std::vector<Scope> &into) const {
        for (auto it = into.rbegin(); it != into.rend(); ++it) {
            if (it->kind != Scope::Kind::Function)
                continue;
            if (it->functionId != function.functionId) {
                it->qualifier = function.qualifier;
                it->qualifierGlobal = function.qualifierGlobal;
                it->target = function.target;
                it->resolved = function.resolved;
                it->functionId = function.functionId;
            }
            return;
        }
    }

    // At the end of a later branch of an #if (at an #else if `more` follow, else at the #endif): its braces,
    // parentheses and brackets must leave things as the first did.
    void checkBranch(Conditional &c, bool more) {
        if (braces == c.bracesAfterFirst && parens.depth == c.parensAfterFirst.depth &&
            brackets.depth == c.bracketsAfterFirst.depth)
            return;
        warn(c.elseLine, more ? QStringLiteral("Parenthesis/bracket/brace mismatch between #if and #else branches; "
                                               "using #if branch")
                              : QStringLiteral("Parenthesis/brace mismatch between #if and #else branches; using #if "
                                               "branch"));
    }

    void include(const Token &t) {
        const QString name = QString::fromUtf8(t.text);
        QString found;
        if (!t.angle) {
            const QString local = QFileInfo(file).absoluteDir().filePath(name);
            if (QFileInfo(local).isFile())
                found = local;
        }
        for (qsizetype i = 0; found.isEmpty() && i < options.includePaths.size(); ++i) {
            const QString candidate = QDir(options.includePaths.at(i)).filePath(name);
            if (QFileInfo(candidate).isFile())
                found = candidate;
        }
        if (found.isEmpty())
            return;
        found = QFileInfo(found).absoluteFilePath();
        if (d->reading.contains(found))
            return;
        // A header is read once in a run, on its own; its declarations are added to those of each file that
        // includes it.
        std::shared_ptr<CppFileResult> result = d->files.value(found);
        if (!result)
            result = Parser(d).parseFile(found, false);
        root->merge(*result->root);
        root->mergeAliases(*result->root, root.get());
        for (const QStringList &using_ : std::as_const(result->usings))
            if (Node *n = root->find(using_))
                if (!scopes.front().usings.contains(n))
                    scopes.front().usings.append(n);
    }

    // //: //~ //% //=
    void metaComment(const Token &t) {
        const QByteArray body = t.text;
        switch (t.meta) {
        case ':':
            meta.extra.append(QString::fromUtf8(body));
            break;
        case '~': {
            const QString text = QString::fromUtf8(body).trimmed();
            qsizetype space = 0;
            while (space < text.size() && !text.at(space).isSpace())
                ++space;
            const QString key = text.left(space);
            const QString value = text.mid(space).trimmed();
            if (key.isEmpty() || value.isEmpty())
                break;
            bool replaced = false;
            for (auto &extra : meta.extras) {
                if (extra.first == key) {
                    extra.second = value;
                    replaced = true;
                }
            }
            if (!replaced)
                meta.extras.append({key, value});
            break;
        }
        case '%': {
            const std::vector<Token> strings = Lexer(body).tokens();
            bool unterminated = false;
            for (const Token &s : strings) {
                if (s.type == Tok::String)
                    meta.source += s.value;
                else if (s.type == Tok::Warning && s.text == "Unterminated C++ string")
                    unterminated = true;
            }
            if (unterminated) {
                // The last string runs to the end of the comment, the end of its line included.
                warn(t.line, QStringLiteral("Unterminated meta string"));
                if (t.lineComment)
                    meta.source += '\n';
            }
            meta.haveSource = !meta.source.isEmpty(); // an empty //% "" counts for nothing
            break;
        }
        case '=':
            meta.id = QString::fromUtf8(body).trimmed();
            warn(t.line, QStringLiteral("Setting translation IDs using //= or #= is deprecated and will be removed in "
                                        "the upcoming versions."));
            break;
        default:
            break;
        }
    }

    void translatorComment(const Token &t) {
        const QString text = QString::fromUtf8(t.text).trimmed();
        qsizetype space = 0;
        while (space < text.size() && !text.at(space).isSpace())
            ++space;
        const QString context = text.left(space);
        const QString comment = text.mid(space).simplified();
        if (context.isEmpty() || comment.isEmpty()) // lupdate ignores it, and the meta data goes on waiting
            return;
        Message m;
        m.context = context;
        m.comment = comment;
        meta.extras.clear(); // it takes the //: of the meta data that waits, and drops the rest
        addMessage(std::move(m), t.line, false, Message::Type::Finished);
    }

    // The innermost thing a tr() in the current position takes its context from.
    Target implicitTarget(int line) {
        if (atDeclarationLevel() && st.haveDeclarator && !st.declarator.parts.isEmpty() &&
            st.declarator.parts.size() > 1) {
            if (!st.resolved) {
                st.target = resolveDefinition(st.declarator, scopes.back(), line);
                st.resolved = true;
            }
            return st.target;
        }
        // An #else can take back the brace of the function lupdate is in, but not the function.
        const bool inFunction =
            std::any_of(scopes.begin(), scopes.end(), [](const Scope &s) { return s.kind == Scope::Kind::Function; });
        if (!inFunction && function.functionId != 0 && !function.qualifier.isEmpty()) {
            if (!function.resolved) {
                Name n{function.qualifier, function.qualifierGlobal, line};
                n.parts.append(QString());
                function.target = resolveDefinition(n, scopes.back(), line);
                function.resolved = true;
            }
            return function.target;
        }
        for (auto it = scopes.rbegin(); it != scopes.rend(); ++it) {
            Scope &s = *it;
            switch (s.kind) {
            case Scope::Kind::Block:
                continue;
            case Scope::Kind::Function:
                if (!s.qualifier.isEmpty()) {
                    if (!s.resolved) {
                        Name n{s.qualifier, s.qualifierGlobal, line};
                        n.parts.append(QString()); // the function's own name, dropped by resolveQualifier
                        s.target = resolveDefinition(n, *std::next(it), line);
                        s.resolved = true;
                        if (s.functionId == function.functionId) {
                            function.target = s.target;
                            function.resolved = true;
                        }
                    }
                    return s.target;
                }
                continue;
            case Scope::Kind::Class:
                return {s.node, {}, {}};
            case Scope::Kind::Namespace:
                if (s.noContext) // an anonymous namespace: its functions have the context of the one around it
                    continue;
                if (s.node == root.get())
                    return {};
                return {s.node, {}, {}};
            }
        }
        return {};
    }

    // Resolves the qualification of a function (or variable) defined in `scope`. When its first parts repeat the
    // last names of that scope ("namespace A { namespace B { void A::B::C::f()"), lupdate takes them for the scope
    // itself, the longest such match first, and looks up the rest in it; otherwise it looks the name up there.
    // A leading "::" changes nothing for lupdate.
    // What the plain lookup finds and every match are candidates; tr() takes the first that has a context.
    Target resolveDefinition(Name name, const Scope &scope, int line) {
        name.global = false;
        QList<Node *> candidates;
        if (scope.node && scope.node != root.get()) {
            QStringList path;
            for (const Node *n = scope.node; n && n != root.get(); n = n->parent)
                path.prepend(n->name);
            const QStringList parts = name.parts.mid(0, name.parts.size() - 1);
            for (qsizetype k = std::min(parts.size(), path.size()); k > 0; --k) {
                if (parts.mid(0, k) != path.mid(path.size() - k))
                    continue;
                // The rest is looked up there and in what the scope imports.
                Node *node = scope.node;
                if (k < parts.size()) {
                    const QList<Unit> units = definitionScope(scope);
                    Name rest{parts.mid(k), false, line};
                    rest.parts.append(QString());
                    node = resolveQualifier(rest, false, line, &units).node;
                }
                if (node && !candidates.contains(node))
                    candidates.append(node);
            }
        }
        const QList<Unit> units = definitionScope(scope);
        Target found = resolveQualifier(name, candidates.isEmpty(), line, &units);
        if (candidates.isEmpty())
            return found;
        // What the plain lookup finds is tried first, and the last match is what lupdate names when none has a context.
        if (found.node && !candidates.contains(found.node))
            candidates.prepend(found.node);
        return Target{candidates.constLast(), {}, candidates};
    }

    // Where a name is looked up: a class or namespace, then what it imports with using namespace.
    struct Unit {
        Node *node = nullptr;
        QList<Node *> usings;
    };

    // Where the qualification of a function defined in `scope` is looked up: only there, and in what it imports.
    static QList<Unit> definitionScope(const Scope &scope) { return {Unit{scope.node, scope.usings}}; }

    // The scopes a qualified name is looked up from, innermost first: the classes and namespaces around the current
    // position (for a function, its class and those around it), each with what it imports.
    QList<Unit> lookupChain() {
        QList<Unit> chain;
        for (auto it = scopes.rbegin(); it != scopes.rend(); ++it) {
            Node *start = nullptr;
            if (it->kind == Scope::Kind::Function && it->resolved && it->target.node)
                start = it->target.node;
            else
                start = it->namespaceNode();
            if (!start) {
                if (!it->usings.isEmpty())
                    chain.append(Unit{nullptr, it->usings});
                continue;
            }
            for (Node *n = start; n; n = n->parent) {
                // The outer namespaces of a function's class or of "namespace A::B" come in their own place.
                const bool lexical =
                    std::any_of(scopes.begin(), scopes.end(), [n](const Scope &s) { return s.namespaceNode() == n; });
                if (lexical && n != start)
                    break;
                chain.append(Unit{n, n == start ? it->usings : QList<Node *>()});
            }
        }
        return chain;
    }

    // The scopes whose using directives a qualified name has consulted, and the namespaces it found a part in
    // through them.
    struct UsingWalk {
        QList<Node *> consulted;
        QList<Node *> entered;
    };

    // Looks up a later part of a qualified name in `node`: among its members, then through the using directives of
    // it and of the namespaces around it, followed on to what those namespaces import. lupdate consults the
    // directives of each scope once per name, and does not enter again a namespace it found a part in through one.
    // Of a namespace around `node`, only the directives written before what it encloses was declared count.
    Node *memberOrUsed(Node *node, const QString &part, UsingWalk *walk) const {
        if (Node *n = node->named.value(part))
            return n;
        const Node *inner = nullptr;
        for (Node *scope = node; scope; inner = scope, scope = scope->parent) {
            if (Node *n = throughUsings(scope, part, walk, inner ? inner->parentUsings : -1))
                return n;
        }
        return nullptr;
    }

    Node *throughUsings(Node *scope, const QString &part, UsingWalk *walk, qsizetype count = -1) const {
        if (walk->consulted.contains(scope))
            return nullptr;
        walk->consulted.append(scope);
        QList<Node *> usings = usingsOf.value(scope);
        if (count >= 0 && count < usings.size())
            usings.resize(count);
        for (Node *u : usings) {
            if (walk->entered.contains(u))
                continue;
            if (Node *n = u->named.value(part)) {
                walk->entered.append(u);
                return n;
            }
            if (Node *n = throughUsings(u, part, walk))
                return n;
        }
        return nullptr;
    }

    // Resolves all but the last part of `name`: the class or namespace that qualifies a function or a tr(). Each
    // unit of lookupChain() is tried in turn: the first part is looked up in its class or namespace, then in what
    // that imports, and the rest in what the first one found names, with no second try in the same unit. If no unit
    // resolves it all, what is left (the parts from the first unknown one, which a warning names) stands for the
    // context: as the innermost unit has it, or the first that found the first part through a using directive.
    Target resolveQualifier(const Name &name, bool warnUnknown, int line, const QList<Unit> *from = nullptr) {
        const QStringList parts = name.parts.mid(0, name.parts.size() - 1);
        if (parts.isEmpty())
            return {};
        const QList<Unit> units = name.global ? QList<Unit>{Unit{root.get(), {}}} : from ? *from : lookupChain();
        qsizetype failed = -1; // where the reported failure stops
        bool failedThroughUsing = false;
        QList<Node *> found;
        for (const Unit &unit : units) {
            Node *node = unit.node ? unit.node->named.value(parts.constFirst()) : nullptr;
            bool throughUsing = false;
            UsingWalk walk;
            for (qsizetype u = 0; !node && u < unit.usings.size(); ++u) {
                node = unit.usings.at(u)->named.value(parts.constFirst());
                throughUsing = node != nullptr;
                if (throughUsing) {
                    walk.consulted.append(unit.node);
                    walk.entered.append(unit.usings.at(u));
                }
            }
            qsizetype i = 0;
            if (node) {
                for (i = 1; i < parts.size(); ++i) {
                    Node *next = memberOrUsed(node, parts.at(i), &walk);
                    if (!next)
                        break;
                    node = next;
                }
                if (i == parts.size()) {
                    if (!found.contains(node))
                        found.append(node);
                    continue;
                }
            }
            if (failed < 0 || (throughUsing && !failedThroughUsing)) {
                failed = i;
                failedThroughUsing = throughUsing;
            }
        }
        // Every scope that knows the name offers a candidate; tr() takes the innermost with a context, and names the
        // outermost.
        if (!found.isEmpty())
            return Target{found.constLast(), {}, found};
        failed = std::max<qsizetype>(failed, 0);
        const QString &unknown = parts.at(failed);
        if (warnUnknown && !unknown.isEmpty())
            warn(line, QStringLiteral("Qualifying with unknown namespace/class ::%1").arg(unknown));
        return {nullptr, parts.mid(failed).join(QLatin1String("::")), {}};
    }

    // The context lupdate gives a tr() whose class is `target`: the nearest class or namespace with Q_OBJECT or
    // Q_DECLARE_TR_FUNCTIONS, going out through the enclosing ones unless `walk` is false; else the class or
    // namespace itself, with a warning.
    QString trContext(const Target &target, int line, bool walk = true) {
        if (!target.node)
            return target.unresolved;
        const QList<Node *> candidates = target.candidates.isEmpty() ? QList<Node *>{target.node} : target.candidates;
        for (Node *candidate : std::as_const(candidates)) {
            for (Node *n = candidate; n; n = walk ? n->parent : nullptr) {
                if (!n->declaredContext.isEmpty())
                    return n->declaredContext;
                if (n->qobject) // a namespace too, when lupdate took a Q_OBJECT for its own
                    return n->fullName();
            }
        }
        if (!target.node->origin->warnedLacks) {
            target.node->origin->warnedLacks = true;
            warn(line, QStringLiteral("Class '%1' lacks Q_OBJECT macro").arg(target.node->fullName()));
        }
        return target.node->fullName();
    }

    struct Argument {
        bool text = false; // starts with a string literal
        bool pure = false; // is nothing but string literals
        QByteArray value;  // the bytes of the leading string literals
        int tokens = 0;
        QByteArray only;        // the text of its only token
        QList<QByteArray> head; // the texts of its first three tokens
        QList<int> headLines;   // and their lines
    };

    // The arguments of the call whose '(' is at `open`. Returns the index after the closing ')'.
    std::size_t arguments(std::size_t open, QList<Argument> *args) {
        std::size_t i = open + 1;
        int depth = 0;
        bool startOfArgument = true;
        bool any = false;
        Argument current;
        bool collecting = false;
        for (; i < toks.size(); ++i) {
            const Token &t = toks[i];
            if (t.type == Tok::Warning)
                warn(t.line, QString::fromUtf8(t.text));
            if (t.type == Tok::Meta || t.type == Tok::Translator || t.type == Tok::Include || t.type == Tok::If ||
                t.type == Tok::Else || t.type == Tok::Endif || t.type == Tok::Warning)
                continue;
            if (t.type == Tok::Punct) {
                const char c = t.text.at(0);
                if (t.text.size() == 1 && (c == '(' || c == '[' || c == '{')) {
                    ++depth;
                } else if (t.text.size() == 1 && (c == ')' || c == ']' || c == '}')) {
                    if (depth == 0) {
                        if (any)
                            args->append(current);
                        return i + 1;
                    }
                    --depth;
                } else if (c == ',' && depth == 0) {
                    args->append(current);
                    current = Argument();
                    startOfArgument = true;
                    collecting = false;
                    continue;
                } else if (c == ';') {
                    discardMeta(t.line);
                }
            }
            any = true;
            if (++current.tokens == 1)
                current.only = t.text;
            if (current.head.size() < 3) {
                current.head.append(t.text);
                current.headLines.append(t.line);
            }
            if (depth == 0 && t.type == Tok::String && (startOfArgument || collecting)) {
                current.text = true;
                current.pure = true;
                current.value += t.value;
                collecting = true;
            } else {
                collecting = false;
                current.pure = false;
            }
            startOfArgument = false;
        }
        if (any)
            args->append(current);
        return i;
    }

    void discardMeta(int line) {
        if (!meta.empty())
            warn(line, QStringLiteral("Discarding unconsumed meta data"));
        meta = Meta();
    }

    // Adds a message with the meta data that waits: //: //~ //= and, for qtTrId(), //%.
    void addMessage(Message m, int line, bool idBased, Message::Type type = Message::Type::Unfinished) {
        if (!extracting) {
            meta = Meta();
            return;
        }
        if (!meta.extra.isEmpty())
            m.extraComment = meta.extra.join(QLatin1Char(' ')).simplified();
        m.extras = meta.extras;
        if (meta.haveSource && idBased)
            m.sourceText = QString::fromUtf8(meta.source);
        if (!meta.id.isEmpty() && m.id.isEmpty() && type != Message::Type::Finished) // not for a TRANSLATOR comment
            m.id = meta.id;
        meta = Meta();
        m.type = type;
        m.locations.append({file, line});
        if (m.translations.isEmpty())
            m.translations.append(QString());
        extraction->add(std::move(m));
    }

    void translateMeta(int line) {
        if (meta.haveSource)
            warn(line, QStringLiteral("//% cannot be used with translate() / QT_TRANSLATE_NOOP(). Ignoring"));
    }

    // Handles a call of one of the translation functions at `at`, the identifier; returns false if it is not one.
    bool translationCall() {
        const Token &t = toks[at];
        const QByteArray &w = t.text;
        if (!isPunct(at + 1, "("))
            return false;
        const bool qualified = at > 0 && isPunct(at - 1, "::");
        const bool arrow = at > 0 && isPunct(at - 1, "->");
        const int line = t.line;
        enum class Kind { None, Tr, Translate, TrNoop, TranslateNoop, TrId, TrIdNoop } kind = Kind::None;
        bool plural = false; // the _N_ variants
        switch (options.trFunctions.function(w)) {
        case TrFunction::Tr:
        case TrFunction::TrUtf8:
            kind = Kind::Tr;
            break;
        case TrFunction::Translate:
        case TrFunction::FindMessage:
            kind = Kind::Translate;
            break;
        case TrFunction::TrNoop:
        case TrFunction::TrNoopUtf8:
            kind = Kind::TrNoop;
            break;
        case TrFunction::TrNNoop:
            kind = Kind::TrNoop;
            plural = true;
            break;
        case TrFunction::TranslateNoop:
        case TrFunction::TranslateNoopUtf8:
        case TrFunction::TranslateNoop3:
        case TrFunction::TranslateNoop3Utf8:
            kind = Kind::TranslateNoop;
            break;
        case TrFunction::TranslateNNoop:
        case TrFunction::TranslateNNoop3:
            kind = Kind::TranslateNoop;
            plural = true;
            break;
        case TrFunction::QtTrId:
            kind = Kind::TrId;
            break;
        case TrFunction::TrIdNoop:
            kind = Kind::TrIdNoop;
            break;
        case TrFunction::TrIdNNoop:
            kind = Kind::TrIdNoop;
            plural = true;
            break;
        default:
            break;
        }
        if (kind == Kind::None)
            return false;
        if (arrow && (kind == Kind::Tr || kind == Kind::Translate)) {
            if (kind == Kind::Tr)
                warn(line, QStringLiteral("Cannot invoke tr() like this"));
            QList<Argument> ignored;
            at = arguments(at + 1, &ignored);
            return true;
        }
        Name qualifier;
        const bool trLike = kind == Kind::Tr || kind == Kind::TrNoop;
        if (qualified && (!cur.parts.isEmpty() || cur.global)) {
            // A qualification left by a translate() or qtTrId() is a prefix of the next one.
            Name full = cur;
            if (!pending.parts.isEmpty()) {
                full = pending;
                if (cur.global)
                    full.parts.append(QString()); // "QApplication::::X", as lupdate has it
                full.parts.append(cur.parts);
            }
            full.global = false; // lupdate looks "::X::tr" up as "X::tr"
            if (trLike) {
                qualifier = full;
                qualifier.parts.append(QString()); // for tr itself
            } else {
                pending = full;
            }
        } else if (trLike && !pending.parts.isEmpty()) {
            qualifier = pending;
            qualifier.parts.append(QString());
        }
        if (trLike)
            pending = Name();
        QList<Argument> args;
        const std::size_t after = arguments(at + 1, &args);
        // What lupdate says about the context comes when it has read the call, at the line of its ')'.
        const int endLine = after > 0 ? tok(after - 1).line : line;
        const auto text = [&](qsizetype i) { return QString::fromUtf8(args.value(i).value); };
        const auto isText = [&](qsizetype i) { return i < args.size() && args.at(i).text; };
        const auto isPure = [&](qsizetype i) { return i < args.size() && args.at(i).pure; };
        const auto isNull = [&](qsizetype i) {
            if (i >= args.size() || args.at(i).tokens != 1)
                return false;
            const QByteArray &only = args.at(i).only;
            return only == "0" || only == "nullptr" || only == "NULL" || only == "Q_NULLPTR";
        };
        // The name at the start of Qt 4's encoding argument of translate() (UnicodeUTF8, Latin1...), alone or as a
        // member of QCoreApplication or QApplication.
        const auto encodingAt = [&](qsizetype i) -> qsizetype {
            if (i >= args.size())
                return -1;
            const QList<QByteArray> &h = args.at(i).head;
            const qsizetype name =
                h.size() == 3 && (h.at(0) == "QCoreApplication" || h.at(0) == "QApplication") && h.at(1) == "::" ? 2
                                                                                                                 : 0;
            return name < h.size() ? name : -1;
        };
        const auto encoding = [&](qsizetype i) {
            const qsizetype name = encodingAt(i);
            return name < 0 ? QByteArray() : args.at(i).head.at(name);
        };
        Message m;
        bool ok = true;
        switch (kind) {
        case Kind::Tr:
        case Kind::TrNoop: {
            if (!isText(0)) {
                ok = false;
                break;
            }
            m.sourceText = text(0);
            if (meta.haveSource)
                warn(line, QStringLiteral("//% cannot be used with tr() / QT_TR_NOOP(). Ignoring"));
            // The QT_TR_NOOP family takes the arguments of tr(). A count makes the message plural only after a
            // disambiguation that is a string or null.
            if (isText(1))
                m.comment = text(1);
            m.plural = plural || (args.size() >= 3 && (isPure(1) || isNull(1)));
            if (!qualifier.parts.isEmpty()) {
                implicitTarget(endLine); // the function's own qualification is looked up all the same
                m.context = trContext(resolveQualifier(qualifier, false, endLine), endLine, false); // "X::tr": X alone
            } else {
                const Target target = implicitTarget(endLine);
                if (!target.valid()) {
                    warn(endLine, QStringLiteral("tr() cannot be called without context"));
                    ok = false;
                    break;
                }
                m.context = trContext(target, endLine);
            }
            break;
        }
        case Kind::Translate:
        case Kind::TranslateNoop:
            // translate() and the QT_TRANSLATE_NOOP family take only arguments that are nothing but string literals,
            // or a null disambiguation.
            if (!isPure(0) || !isPure(1)) {
                ok = false;
                break;
            }
            translateMeta(line);
            if (args.value(1).value.isEmpty()) { // an empty text is dropped, with its meta data, whatever follows
                ok = false;
                meta = Meta();
                break;
            }
            if (args.size() >= 3 && !isPure(2) && !isNull(2)) {
                ok = false;
                break;
            }
            m.context = text(0);
            m.sourceText = text(1);
            if (isPure(2))
                m.comment = text(2);
            m.plural = plural || args.size() > 4 || (args.size() == 4 && encoding(3) != "UnicodeUTF8");
            if (const QByteArray e = encoding(3); e == "Latin1" || e == "DefaultCodec" || e == "CodecForTr")
                warn(args.at(3).headLines.at(encodingAt(3)),
                     QStringLiteral("Unsupported encoding Latin1/DefaultCodec/CodecForTr"));
            break;
        case Kind::TrId:
        case Kind::TrIdNoop:
            if (!isText(0)) {
                ok = false;
                break;
            }
            m.id = text(0);
            m.plural = plural || args.size() >= 2;
            if (!meta.id.isEmpty()) {
                warn(line, QStringLiteral("//= cannot be used with qtTrId() / QT_TRID_NOOP(). Ignoring"));
                meta.id.clear();
            }
            break;
        case Kind::None:
            break;
        }
        if (ok) // otherwise the meta data waits for the next message, or is discarded at the next ';'
            addMessage(std::move(m), line, kind == Kind::TrId || kind == Kind::TrIdNoop);
        at = after;
        return true;
    }

    // An identifier, number or punctuator.
    void token() {
        const Token &t = toks[at];
        if (t.type == Tok::Ident && translationCall()) {
            cur = Name();
            st.accessOnly = false;
            return;
        }
        if (t.type == Tok::Punct && (t.text == ";" || (t.text == "}" && braces > 0)))
            discardMeta(t.line);
        if (t.type == Tok::Punct && t.text == "(") {
            if (parens.depth++ == 0)
                parens.line = t.line;
        } else if (t.type == Tok::Punct && t.text == ")") {
            if (parens.depth == 0)
                warn(t.line,
                     QStringLiteral("Excess closing parenthesis in C++ code (or abuse of the C++ preprocessor)"));
            else
                --parens.depth;
        } else if (t.type == Tok::Punct && t.text == "[") {
            if (brackets.depth++ == 0)
                brackets.line = t.line;
        } else if (t.type == Tok::Punct && t.text == "]") {
            if (brackets.depth == 0)
                warn(t.line, QStringLiteral("Excess closing bracket in C++ code (or abuse of the C++ preprocessor)"));
            else
                --brackets.depth;
        }
        // A name that goes on with "::" may still be a qualification of the next tr().
        if ((t.type == Tok::Ident && !isPunct(at + 1, "::")) || (t.type == Tok::Punct && t.text == ";"))
            pending = Name();
        trackName(t);
        if (atDeclarationLevel())
            declarationToken();
        else
            bodyToken();
        ++at;
    }

    // Words after which "::" starts a name at global scope ("void ::f()").
    static bool isKeyword(const QByteArray &w) {
        static const char *const words[] = {
            "auto",      "bool",    "char",     "class",     "const",    "constexpr", "consteval", "constinit",
            "delete",    "double",  "else",     "enum",      "explicit", "extern",    "float",     "friend",
            "inline",    "int",     "long",     "mutable",   "new",      "noexcept",  "operator",  "private",
            "protected", "public",  "register", "return",    "short",    "signed",    "static",    "struct",
            "throw",     "typedef", "typename", "union",     "unsigned", "using",     "virtual",   "void",
            "volatile",  "wchar_t", "case",     "co_return", "co_yield", "co_await",  "goto",      "sizeof"};
        for (const char *word : words)
            if (w == word)
                return true;
        return false;
    }

    // Follows the qualified name being written: "A::B::c" or "::d".
    void trackName(const Token &t) {
        if (t.type == Tok::Ident) {
            if (at > 0 && isPunct(at - 1, "::") && (!cur.parts.isEmpty() || cur.global))
                cur.parts.append(QString::fromUtf8(t.text));
            else
                cur = Name{{QString::fromUtf8(t.text)}, false, t.line};
            last = cur;
        } else if (t.type == Tok::Punct && t.text == "::") {
            // "void ::f" and "Foo ::A::f" start a name; "Foo::A::f" goes on with one.
            if (at == 0 || tok(at - 1).type != Tok::Ident || isKeyword(tok(at - 1).text) || t.spaced)
                cur = Name{{}, true, t.line};
        } else {
            cur = Name();
        }
    }

    // In a function body or a block, only braces count, and "namespace N {", which lupdate also sees in an
    // extern "C" { } block.
    void bodyToken() {
        const Token &t = toks[at];
        if (t.type == Tok::Ident && t.text == "Q_OBJECT") {
            // A class lupdate does not see (in extern "C" { }) gives its Q_OBJECT to the namespace around it.
            for (auto it = scopes.rbegin(); it != scopes.rend(); ++it) {
                if (Node *n = it->namespaceNode()) {
                    if (n != root.get())
                        n->markQObject();
                    break;
                }
            }
            return;
        }
        if (t.type == Tok::Ident && isPunct(at + 1, "(") &&
            options.trFunctions.function(t.text) == TrFunction::DeclareTrFunctions) {
            // Likewise the context it declares, for the global namespace too.
            QString context;
            std::size_t i = at + 2;
            for (; i < toks.size() && !isPunct(i, ")"); ++i)
                context += QString::fromUtf8(toks[i].text);
            for (auto it = scopes.rbegin(); it != scopes.rend(); ++it) {
                if (Node *n = it->namespaceNode()) {
                    n->declareContext(context);
                    break;
                }
            }
            at = i;
            return;
        }
        if (t.type == Tok::Ident && t.text == "using" && isIdent(at + 1, "namespace")) {
            // A using directive in a block or a function body is lupdate's for the class or namespace it is written in.
            Name name;
            std::size_t i = at + 2;
            if (isPunct(i, "::")) {
                name.global = true;
                ++i;
            }
            for (; tok(i).type == Tok::Ident || isPunct(i, "::"); ++i)
                if (tok(i).type == Tok::Ident)
                    name.parts.append(QString::fromUtf8(tok(i).text));
            if (isPunct(i, ";") && !name.parts.isEmpty()) {
                name.line = t.line;
                if (Node *n = resolveName(name)) {
                    for (auto it = scopes.rbegin(); it != scopes.rend(); ++it) {
                        if (it->kind == Scope::Kind::Namespace || it->kind == Scope::Kind::Class) {
                            addUsing(&*it, n);
                            break;
                        }
                    }
                }
            }
            return;
        }
        if (t.type == Tok::Ident && t.text == "namespace") {
            Name name;
            std::size_t i = at + 1;
            for (; tok(i).type == Tok::Ident || isPunct(i, "::"); ++i)
                if (tok(i).type == Tok::Ident)
                    name.parts.append(QString::fromUtf8(tok(i).text));
            if (isPunct(i, "{")) {
                Node *node = nullptr;
                for (auto it = scopes.rbegin(); it != scopes.rend() && !node; ++it)
                    node = it->namespaceNode();
                Scope scope = Scope::make(Scope::Kind::Namespace, node);
                scope.inBlock = true;
                if (name.parts.isEmpty())
                    scope.noContext = true;
                for (const QString &part : std::as_const(name.parts))
                    scope.node = declare(scope.node, part, false);
                if (!name.parts.isEmpty())
                    scope.usings = usingsOf.value(scope.node);
                scope.line = tok(i).line;
                scopes.push_back(scope);
                if (braces++ == 0)
                    braceLine = scope.line;
                resetStatement();
                at = i;
            }
            return;
        }
        if (t.type != Tok::Punct)
            return;
        if (t.text == "{")
            pushBlock(t.line);
        else if (t.text == "}")
            closeBrace(t.line);
    }

    void closeBrace(int line) {
        if (braces == 0 || scopes.size() <= 1) {
            warn(line, QStringLiteral("Excess closing brace in C++ code (or abuse of the C++ preprocessor)"));
            discardMeta(line);
            resetStatement();
            return;
        }
        --braces;
        if (top().kind == Scope::Kind::Namespace && top().inBlock) {
            // lupdate counts braces and keeps its namespaces apart: the brace of a namespace opened in a block or a
            // function ends that block, and lupdate goes on in the namespace, at its level once no block is left.
            for (std::size_t i = scopes.size() - 1; i-- > 1;) {
                if (scopes[i].kind == Scope::Kind::Block || scopes[i].kind == Scope::Kind::Function) {
                    scopes.erase(scopes.begin() + static_cast<std::ptrdiff_t>(i));
                    break;
                }
            }
            bool inBlock = false;
            for (Scope &scope : scopes) {
                if (scope.kind == Scope::Kind::Block || scope.kind == Scope::Kind::Function)
                    inBlock = true;
                else if (scope.kind == Scope::Kind::Namespace)
                    scope.inBlock = inBlock;
            }
            resetStatement();
            return;
        }
        const bool block = top().kind == Scope::Kind::Block;
        if (top().kind == Scope::Kind::Function && top().functionId == function.functionId)
            function = Scope();
        scopes.pop_back();
        // After a function body, a class or a namespace a new declaration starts; after the braces of an initializer
        // or an enum the statement goes on to its ';'.
        if (!block)
            resetStatement();
    }

    // Adds the token at `at` to the statement at namespace or class level.
    void declarationToken() {
        const Token &t = toks[at];
        Statement &s = st;
        if (t.type == Tok::Ident) {
            const QByteArray &w = t.text;
            if (st.keywordNamespace && w != "namespace")
                st.namespaceName = true;
            // In a namespace too, where they make it the context of what is in it.
            if (s.parens == 0) {
                if (w == "Q_OBJECT") {
                    if (top().node != root.get())
                        top().node->markQObject();
                    resetStatement();
                    return;
                }
                if (isPunct(at + 1, "(") && options.trFunctions.function(w) == TrFunction::DeclareTrFunctions) {
                    QString context;
                    std::size_t i = at + 2;
                    for (; i < toks.size() && !isPunct(i, ")"); ++i)
                        context += QString::fromUtf8(toks[i].text);
                    top().node->declareContext(context);
                    at = i;
                    resetStatement();
                    return;
                }
            }
            const bool access = w == "public" || w == "protected" || w == "private" || w == "signals" || w == "slots" ||
                                w == "Q_SIGNALS" || w == "Q_SLOTS";
            if (!access)
                s.accessOnly = false;
            if (s.parens == 0) {
                if (w == "namespace") {
                    if (!s.keywordUsing)
                        resetStatement();
                    st.keywordNamespace = true;
                    st.accessOnly = false;
                } else if (w == "class" || w == "struct") {
                    // A class head starts a declaration of its own, whatever macro came before it.
                    if (!s.keywordEnum && !s.keywordClass) {
                        const bool typedefed = s.keywordTypedef;
                        resetStatement();
                        st.keywordTypedef = typedefed;
                    }
                    st.keywordClass = true;
                    st.accessOnly = false;
                } else if (w == "enum")
                    s.keywordEnum = true;
                else if (w == "union")
                    s.keywordUnion = true;
                else if (w == "extern")
                    s.keywordExtern = true;
                else if (w == "using")
                    s.keywordUsing = true;
                else if (w == "typedef")
                    s.keywordTypedef = true;
                else if (w == "template")
                    skipTemplateParameters();
            }
            if (w == "operator" && st.parens == 0 && !st.haveDeclarator) {
                st.declarator = cur; // the qualification, and "operator"
                st.haveDeclarator = true;
                return;
            }
            if (st.keywordClass && !st.baseClause && st.parens == 0 && w != "final" && w != "class" && w != "struct")
                st.className = cur;
            return;
        }
        if (t.type == Tok::Punct && t.text == "::")
            return;
        if (t.type != Tok::Punct) {
            s.accessOnly = false;
            return;
        }
        const QByteArray &p = t.text;
        if (p == "(") {
            if (s.parens == 0) {
                if (!s.haveDeclarator) {
                    s.declarator = last;
                    s.haveDeclarator = true;
                }
                s.paren = true;
            }
            ++s.parens;
            s.accessOnly = false;
            return;
        }
        if (p == ")") {
            if (s.parens > 0)
                --s.parens;
            return;
        }
        if (s.parens > 0) {
            if (p == "{") {
                pushBlock(t.line);
            } else if (p == "}") {
                closeBrace(t.line);
            }
            return;
        }
        if (p == "=") {
            if (!s.haveDeclarator) {
                s.declarator = last;
                s.haveDeclarator = true;
            }
            s.equals = true;
        } else if (p == ":") {
            if (s.accessOnly) {
                resetStatement();
                return;
            }
            if (s.keywordClass && !s.paren)
                s.baseClause = true;
        } else if (p == ";") {
            statementEnd();
            return;
        } else if (p == "{") {
            openBrace();
            return;
        } else if (p == "}") {
            closeBrace(t.line);
            return;
        }
        s.accessOnly = false;
    }

    void skipTemplateParameters() {
        if (!isPunct(at + 1, "<"))
            return;
        int depth = 0;
        std::size_t i = at + 1;
        for (; i < toks.size(); ++i) {
            if (isPunct(i, "<") || isPunct(i, "(")) {
                ++depth;
            } else if (isPunct(i, ">") || isPunct(i, ")")) {
                if (--depth == 0)
                    break;
            }
        }
        at = i;
    }

    // ';' at namespace or class level: using directives and namespace aliases take effect.
    void statementEnd() {
        Statement &s = st;
        if (s.keywordUsing && s.keywordNamespace) {
            if (Node *n = resolveName(last))
                addUsing(&top(), n);
        } else if (s.keywordNamespace && s.equals && !s.declarator.parts.isEmpty()) {
            if (Node *n = resolveName(last)) {
                Node *here = top().node;
                if (here) {
                    here->named.insert(s.declarator.parts.constLast(), n);
                    here->aliases.insert(s.declarator.parts.constLast(), n);
                }
            }
        } else if (s.keywordUsing && !s.equals && last.parts.size() > 1) {
            if (Node *n = resolveName(last)) {
                if (Node *here = top().node) {
                    here->named.insert(last.parts.constLast(), n);
                    here->aliases.insert(last.parts.constLast(), n);
                }
            }
        }
        resetStatement();
    }

    // The using directives of each namespace and class: lupdate keeps them with it, so that they hold again where it
    // is opened again.
    QHash<Node *, QList<Node *>> usingsOf;

    // The child of `parent` named `name`, declared now if it is new.
    Node *declare(Node *parent, const QString &name, bool cls) {
        const std::size_t before = parent->children.size();
        Node *node = parent->child(name, cls);
        if (parent->children.size() != before)
            node->parentUsings = usingsOf.value(parent).size();
        return node;
    }

    void addUsing(Scope *scope, Node *n) {
        if (!scope->usings.contains(n))
            scope->usings.append(n);
        QList<Node *> &kept = usingsOf[scope->node];
        if (!kept.contains(n))
            kept.append(n);
    }

    // The node a whole qualified name names, if it is known.
    Node *resolveName(const Name &name) {
        if (name.parts.isEmpty())
            return nullptr;
        Name n = name;
        n.parts.append(QString());
        return resolveQualifier(n, false, name.line).innermost();
    }

    void openBrace() {
        Statement &s = st;
        Scope scope;
        if (s.keywordNamespace && !s.paren) {
            Node *node = top().node;
            if (!s.namespaceName) {
                scope.kind = Scope::Kind::Namespace;
                scope.node = node;
                scope.noContext = true;
            } else {
                for (const QString &part : std::as_const(last.parts))
                    node = declare(node, part, false);
                scope.kind = Scope::Kind::Namespace;
                scope.node = node;
                scope.usings = usingsOf.value(node);
            }
        } else if (s.keywordClass && !s.keywordEnum && !s.paren && top().kind != Scope::Kind::Function) {
            if (s.className.parts.isEmpty()) {
                scope.kind = Scope::Kind::Block;
            } else {
                Node *parent = top().node;
                if (s.className.parts.size() > 1) {
                    Node *const found = resolveQualifier(s.className, false, s.className.line).innermost();
                    parent = found ? found : parent;
                }
                scope.kind = Scope::Kind::Class;
                scope.node = declare(parent, s.className.parts.constLast(), true);
            }
        } else if (s.keywordExtern && !s.paren) {
            scope.kind = Scope::Kind::Block; // extern "C" { }: lupdate sees no classes or functions in it
        } else if (s.paren && !s.keywordEnum && !s.keywordUnion && !s.keywordClass) {
            scope.kind = Scope::Kind::Function;
            if (s.declarator.parts.size() > 1) {
                scope.qualifier = s.declarator.parts.mid(0, s.declarator.parts.size() - 1);
                scope.qualifierGlobal = s.declarator.global;
                if (s.resolved) {
                    scope.target = s.target;
                    scope.resolved = true;
                }
            } else if (s.declarator.global && s.declarator.parts.size() == 1) {
                scope.qualifier = QStringList();
            }
            scope.node = nullptr;
            scope.functionId = ++functions;
        } else {
            scope.kind = Scope::Kind::Block;
        }
        scope.line = toks[at].line;
        scopes.push_back(scope);
        if (braces++ == 0)
            braceLine = scope.line;
        if (scope.kind == Scope::Kind::Function)
            function = scope;
        if (scope.kind != Scope::Kind::Block)
            resetStatement();
    }

    void pushBlock(int line) {
        Scope scope = Scope::make(Scope::Kind::Block, nullptr);
        scope.line = line;
        scopes.push_back(scope);
        if (braces++ == 0)
            braceLine = scope.line;
    }
};

} // namespace

CppExtractor::CppExtractor(const CppOptions &options, Extraction *extraction) : d(std::make_unique<Private>()) {
    d->options = options;
    d->extraction = extraction;
}

CppExtractor::~CppExtractor() = default;

bool CppExtractor::extract(const QString &fileName) {
    const QString path = QFileInfo(fileName).absoluteFilePath();
    if (!QFileInfo(path).isFile())
        return false;
    d->extraction->startFile();
    Parser(d.get()).parseFile(path, true, fileName);
    return true;
}

} // namespace NtLinguist
