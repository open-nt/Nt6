// MIT License - see LICENSE
//
// The JavaScript and QML extractor of ntlupdate: qsTr(), qsTranslate(), qsTrId() and the QT_TR_NOOP family in .js,
// .mjs, .qs and .qml files, with their //: //~ //% //= comments and TRANSLATOR comments.
//
// What it does was settled by running Qt's lupdate on test files: the file is parsed whole first, and a file with a
// syntax error adds nothing. Then the calls are taken in the order they end (an inner call before the one around
// it), each with the meta comments that come before it, and a statement or QML member that ends with meta comments
// before its end that no call took discards them with a warning. A function or class declaration is no statement
// for that, but a function in a QML object is a member.

#include "translator.h"

#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>

#include <vector>

namespace NtLinguist {

namespace {

enum class T : unsigned char { Ident, Punct, String, Template, Number, Regex, Error, Eof };

// Which part of a template literal a Template token is.
enum class Tpl : unsigned char { NoSubst, Head, Middle, Tail };

struct Tok {
    T type = T::Eof;
    Tpl tpl = Tpl::NoSubst;
    bool nlBefore = false; // a line ends between the previous token and this one
    bool glued = false;    // an identifier written right after a number (10n, 3px), which is an error
    QString error;         // for an Error token that has a message of its own
    QString text;          // an identifier, a punctuator or the spelling of a number
    QString value;         // a string, or the text of a template part, with its escapes decoded
    qsizetype start = 0;
    qsizetype end = 0;
    int line = 1;
    int col = 1;
};

struct Comment {
    qsizetype pos = 0;
    int line = 1;
    QString body; // after // or between /* and */
    bool lineComment = true;
};

bool isLineTerminator(QChar c) {
    return c == u'\n' || c == u'\r' || c == QChar(0x2028) || c == QChar(0x2029);
}

bool isIdentStart(QChar c) { return c.isLetter() || c == u'$' || c == u'_' || c == u'\\'; }

bool isIdentPart(QChar c) {
    return isIdentStart(c) || c.isDigit() || c.category() == QChar::Mark_NonSpacing ||
           c.category() == QChar::Mark_SpacingCombining || c.category() == QChar::Punctuation_Connector ||
           c == QChar(0x200c) || c == QChar(0x200d);
}

int hexDigit(QChar c) {
    if (c >= u'0' && c <= u'9')
        return c.unicode() - u'0';
    if (c >= u'a' && c <= u'f')
        return c.unicode() - u'a' + 10;
    if (c >= u'A' && c <= u'F')
        return c.unicode() - u'A' + 10;
    return -1;
}

// The words after which a '/' starts a regular expression rather than a division.
bool keywordBeforeExpression(const QString &w) {
    static const QStringList words{QStringLiteral("return"),     QStringLiteral("typeof"), QStringLiteral("case"),
                                   QStringLiteral("do"),         QStringLiteral("else"),   QStringLiteral("in"),
                                   QStringLiteral("instanceof"), QStringLiteral("new"),    QStringLiteral("delete"),
                                   QStringLiteral("void"),       QStringLiteral("throw"),  QStringLiteral("yield"),
                                   QStringLiteral("of")};
    return words.contains(w);
}

class Lexer {
public:
    Lexer(const QString &source, bool qmlFile) : s(source), qml(qmlFile) {}

    std::vector<Tok> tokens;
    std::vector<Comment> comments;

    void run() {
        // A hashbang line, and the .pragma and .import lines of a QML JavaScript file, are no tokens.
        if (s.startsWith(QLatin1String("#!")))
            skipLine();
        while (true) {
            const bool nl = skipSpace();
            if (pos >= s.size()) {
                Tok t = make(T::Eof, pos);
                t.nlBefore = nl;
                tokens.push_back(t);
                return;
            }
            const bool afterNumber =
                !nl && !tokens.empty() && tokens.back().type == T::Number && tokens.back().end == pos;
            Tok t = next();
            t.nlBefore = nl;
            t.glued = afterNumber && t.type == T::Ident;
            const bool stop = t.type == T::Error;
            tokens.push_back(std::move(t));
            if (stop) {
                Tok eof = make(T::Eof, s.size());
                tokens.push_back(eof);
                return;
            }
        }
    }

private:
    const QString &s;
    bool qml; // a QML file, whose strings may hold line breaks
    qsizetype pos = 0;
    int line = 1;
    qsizetype lineStart = 0;
    int braces = 0;
    std::vector<int> templateBraces; // the brace depth at each open ${ of a template literal

    Tok make(T type, qsizetype start) const {
        Tok t;
        t.type = type;
        t.start = start;
        t.end = start;
        t.line = line;
        t.col = int(start - lineStart) + 1;
        return t;
    }

    void newline() {
        // \r\n is one line end.
        if (s.at(pos) == u'\r' && pos + 1 < s.size() && s.at(pos + 1) == u'\n')
            ++pos;
        ++pos;
        ++line;
        lineStart = pos;
    }

    void skipLine() {
        while (pos < s.size() && !isLineTerminator(s.at(pos)))
            ++pos;
    }

    bool atLineStart() const {
        for (qsizetype i = lineStart; i < pos; ++i)
            if (!s.at(i).isSpace())
                return false;
        return true;
    }

    // Skips white space and comments; returns true if a line ended in them.
    bool skipSpace() {
        bool nl = false;
        while (pos < s.size()) {
            const QChar c = s.at(pos);
            if (isLineTerminator(c)) {
                newline();
                nl = true;
            } else if (c.isSpace() || c == QChar(0xfeff)) {
                ++pos;
            } else if (c == u'/' && pos + 1 < s.size() && s.at(pos + 1) == u'/') {
                const qsizetype start = pos;
                skipLine();
                comments.push_back({start, line, s.mid(start + 2, pos - start - 2), true});
            } else if (c == u'/' && pos + 1 < s.size() && s.at(pos + 1) == u'*') {
                // An unterminated comment runs to the end of the file.
                const qsizetype start = pos;
                const int startLine = line;
                pos += 2;
                qsizetype bodyEnd = s.size();
                while (pos < s.size()) {
                    if (s.at(pos) == u'*' && pos + 1 < s.size() && s.at(pos + 1) == u'/') {
                        bodyEnd = pos;
                        pos += 2;
                        break;
                    }
                    if (isLineTerminator(s.at(pos))) {
                        newline();
                        nl = true;
                    } else {
                        ++pos;
                    }
                }
                comments.push_back({start, startLine, s.mid(start + 2, bodyEnd - start - 2), false});
            } else if (c == u'.' && atLineStart() &&
                       (s.mid(pos, 7) == QLatin1String(".pragma") || s.mid(pos, 7) == QLatin1String(".import"))) {
                skipLine();
            } else {
                break;
            }
        }
        return nl;
    }

    bool regexAllowed() const {
        if (tokens.empty())
            return true;
        const Tok &p = tokens.back();
        switch (p.type) {
        case T::Number:
        case T::String:
        case T::Regex:
            return false;
        case T::Template:
            return p.tpl == Tpl::Head || p.tpl == Tpl::Middle;
        case T::Ident:
            return keywordBeforeExpression(p.text);
        case T::Punct:
            return p.text != QLatin1String(")") && p.text != QLatin1String("]") && p.text != QLatin1String("}") &&
                   p.text != QLatin1String("++") && p.text != QLatin1String("--");
        default:
            return true;
        }
    }

    Tok next() {
        const qsizetype start = pos;
        const QChar c = s.at(pos);
        if (c == u'"' || c == u'\'')
            return string(c);
        if (c == u'`') {
            ++pos;
            return templatePart(start, true);
        }
        if (c.isDigit() || (c == u'.' && pos + 1 < s.size() && s.at(pos + 1).isDigit()))
            return number();
        if (isIdentStart(c) || c.isHighSurrogate())
            return identifier();
        if (c == u'#' && pos + 1 < s.size() && isIdentStart(s.at(pos + 1))) {
            ++pos;
            Tok t = identifier();
            t.start = start;
            t.col = int(start - lineStart) + 1;
            t.text.prepend(u'#');
            return t;
        }
        if (c == u'/' && regexAllowed())
            return regex();
        if (c == u'}' && !templateBraces.empty() && templateBraces.back() == braces) {
            templateBraces.pop_back();
            ++pos;
            return templatePart(start, false);
        }
        return punctuator();
    }

    // Reads an escape after the backslash at pos into out; returns false if it is malformed.
    bool escape(QString *out) {
        ++pos; // the backslash
        if (pos >= s.size())
            return false;
        const QChar c = s.at(pos);
        if (isLineTerminator(c)) {
            newline(); // a line continuation
            return true;
        }
        ++pos;
        switch (c.unicode()) {
        case 'n':
            out->append(u'\n');
            return true;
        case 't':
            out->append(u'\t');
            return true;
        case 'r':
            out->append(u'\r');
            return true;
        case 'b':
            out->append(u'\b');
            return true;
        case 'f':
            out->append(u'\f');
            return true;
        case 'v':
            out->append(u'\v');
            return true;
        case 'x': {
            if (pos + 2 > s.size() || hexDigit(s.at(pos)) < 0 || hexDigit(s.at(pos + 1)) < 0)
                return false;
            out->append(QChar(char16_t(hexDigit(s.at(pos)) * 16 + hexDigit(s.at(pos + 1)))));
            pos += 2;
            return true;
        }
        case 'u': {
            char32_t code = 0;
            if (pos < s.size() && s.at(pos) == u'{') {
                ++pos;
                int digits = 0;
                while (pos < s.size() && hexDigit(s.at(pos)) >= 0 && code <= 0x10ffff) {
                    code = code * 16 + char32_t(hexDigit(s.at(pos++)));
                    ++digits;
                }
                if (digits == 0 || pos >= s.size() || s.at(pos) != u'}' || code > 0x10ffff)
                    return false;
                ++pos;
            } else {
                for (int i = 0; i < 4; ++i) {
                    if (pos >= s.size() || hexDigit(s.at(pos)) < 0)
                        return false;
                    code = code * 16 + char32_t(hexDigit(s.at(pos++)));
                }
            }
            out->append(QString::fromUcs4(&code, 1));
            return true;
        }
        default:
            if (c >= u'0' && c <= u'7') {
                // \0 and the legacy octal escapes.
                int value = c.unicode() - u'0';
                for (int i = 0; i < 2 && pos < s.size() && s.at(pos) >= u'0' && s.at(pos) <= u'7' && value < 32; ++i)
                    value = value * 8 + (s.at(pos++).unicode() - u'0');
                out->append(QChar(char16_t(value)));
                return true;
            }
            out->append(c);
            return true;
        }
    }

    Tok string(QChar quote) {
        Tok t = make(T::String, pos);
        ++pos;
        while (pos < s.size() && s.at(pos) != quote) {
            const QChar c = s.at(pos);
            if (isLineTerminator(c) && c.unicode() < 0x2028) {
                if (!qml)
                    break;
                // \r\n is one line end, read as \n.
                t.value.append(u'\n');
                newline();
                continue;
            }
            if (c == u'\\') {
                if (!escape(&t.value))
                    break;
                continue;
            }
            t.value.append(c);
            ++pos;
        }
        if (pos >= s.size() || s.at(pos) != quote) {
            t.type = T::Error;
            return t;
        }
        ++pos;
        t.end = pos;
        return t;
    }

    // Reads a template part from pos, just after ` (first) or the } that closes a substitution.
    Tok templatePart(qsizetype start, bool first) {
        Tok t = make(T::Template, start);
        while (pos < s.size()) {
            const QChar c = s.at(pos);
            if (c == u'`') {
                ++pos;
                t.tpl = first ? Tpl::NoSubst : Tpl::Tail;
                t.end = pos;
                return t;
            }
            if (c == u'$' && pos + 1 < s.size() && s.at(pos + 1) == u'{') {
                pos += 2;
                t.tpl = first ? Tpl::Head : Tpl::Middle;
                templateBraces.push_back(braces);
                t.end = pos;
                return t;
            }
            if (c == u'\\') {
                if (!escape(&t.value)) {
                    t.type = T::Error;
                    return t;
                }
                continue;
            }
            if (isLineTerminator(c)) {
                // In the text, a line end is \n whatever it was written as.
                const bool crlf = c == u'\r';
                newline();
                t.value.append(crlf ? QChar(u'\n') : c);
                continue;
            }
            t.value.append(c);
            ++pos;
        }
        t.type = T::Error;
        return t;
    }

    Tok number() {
        Tok t = make(T::Number, pos);
        if (s.at(pos) == u'0' && pos + 1 < s.size() && QStringLiteral("xXoObB").contains(s.at(pos + 1))) {
            pos += 2;
            while (pos < s.size() && (hexDigit(s.at(pos)) >= 0 || s.at(pos) == u'_'))
                ++pos;
        } else {
            while (pos < s.size() && (s.at(pos).isDigit() || s.at(pos) == u'_'))
                ++pos;
            if (pos < s.size() && s.at(pos) == u'.') {
                ++pos;
                while (pos < s.size() && (s.at(pos).isDigit() || s.at(pos) == u'_'))
                    ++pos;
            }
            if (pos < s.size() && (s.at(pos) == u'e' || s.at(pos) == u'E')) {
                qsizetype p = pos + 1;
                if (p < s.size() && (s.at(p) == u'+' || s.at(p) == u'-'))
                    ++p;
                if (p < s.size() && s.at(p).isDigit()) {
                    pos = p;
                    while (pos < s.size() && s.at(pos).isDigit())
                        ++pos;
                }
            }
        }
        t.end = pos;
        t.text = s.mid(t.start, pos - t.start);
        return t;
    }

    Tok identifier() {
        Tok t = make(T::Ident, pos);
        while (pos < s.size()) {
            const QChar c = s.at(pos);
            if (c.isHighSurrogate() && pos + 1 < s.size()) {
                const char32_t u = QChar::surrogateToUcs4(c, s.at(pos + 1));
                if (!QChar::isLetterOrNumber(u))
                    break;
                t.text += c;
                t.text += s.at(pos + 1);
                pos += 2;
                continue;
            }
            if (c == u'\\') {
                // \uXXXX in an identifier.
                QString decoded;
                if (pos + 1 >= s.size() || s.at(pos + 1) != u'u' || !escape(&decoded))
                    break;
                t.text += decoded;
                continue;
            }
            if (!isIdentPart(c))
                break;
            t.text += c;
            ++pos;
        }
        if (t.text.isEmpty()) {
            t.type = T::Error;
            return t;
        }
        t.end = pos;
        return t;
    }

    Tok regex() {
        Tok t = make(T::Regex, pos);
        ++pos;
        bool inClass = false;
        while (pos < s.size()) {
            const QChar c = s.at(pos);
            if (isLineTerminator(c)) {
                t.type = T::Error;
                return t;
            }
            ++pos;
            if (c == u'\\') {
                if (pos < s.size() && !isLineTerminator(s.at(pos)))
                    ++pos;
            } else if (c == u'[') {
                inClass = true;
            } else if (c == u']') {
                inClass = false;
            } else if (c == u'/' && !inClass) {
                // The flags of ECMAScript 2015.
                while (pos < s.size() && isIdentPart(s.at(pos))) {
                    if (!QStringLiteral("gimuy").contains(s.at(pos))) {
                        t.type = T::Error;
                        t.error = QStringLiteral("Invalid regular expression flag '%1'").arg(s.at(pos));
                        return t;
                    }
                    ++pos;
                }
                t.end = pos;
                return t;
            }
        }
        t.type = T::Error;
        return t;
    }

    Tok punctuator() {
        static const char *const puncts[] = {
            ">>>=", "...", "===", "!==", "**=", "<<=", ">>=", ">>>", "=>", "==", "!=", "<=", ">=", "&&", "||",
            "??",   "?.",  "++",  "--",  "+=",  "-=",  "*=",  "/=",  "%=", "&=", "|=", "^=", "**", "<<", ">>"};
        Tok t = make(T::Punct, pos);
        for (const char *p : puncts) {
            const QLatin1StringView v(p);
            if (QStringView(s).mid(pos, v.size()) != v)
                continue;
            // ?. followed by a digit is ? and a number (a ? .5 : 1).
            if (v == QLatin1String("?.") && pos + 2 < s.size() && s.at(pos + 2).isDigit())
                continue;
            t.text = v;
            pos += v.size();
            t.end = pos;
            return t;
        }
        const QChar c = s.at(pos);
        if (!QStringLiteral("{}()[];,<>+-*/%&|^!~?:=.@").contains(c)) {
            t.type = T::Error;
            return t;
        }
        if (c == u'{')
            ++braces;
        else if (c == u'}')
            --braces;
        t.text = c;
        ++pos;
        t.end = pos;
        return t;
    }
};

// What an expression is, as far as a translation function's argument goes: a string literal, a template literal, or
// a '+' of them, counts as its text (a template with substitutions as the text before the first); anything else is
// no text.
struct Expr {
    bool text = false;
    bool substitutions = false; // a template literal with substitutions, alone
    QString value;
};

struct Event {
    enum class Kind { Call, End } kind = Kind::End;
    qsizetype pos = 0; // a call: the start of its name; an end: the end of the statement or member
    int line = 0;      // a call: the line of its name; an end: the line of the last token
    QString name;      // a call: the function's name as written
    TrFunction function = TrFunction::None;
    QList<Expr> args;
};

class Parser {
public:
    Parser(const std::vector<Tok> &tokens, const TrFunctions &functions, bool qmlFile, bool moduleFile)
        : t(tokens), trFunctions(functions), qml(qmlFile), module(moduleFile) {
        // The braces open before each token, for the ';' that a '}' stands for.
        int open = 0;
        braceDepth.reserve(t.size());
        for (const Tok &k : t) {
            braceDepth.push_back(open);
            if (k.type == T::Punct && k.text == QLatin1String("{"))
                ++open;
            else if (k.type == T::Punct && k.text == QLatin1String("}"))
                --open;
        }
    }

    std::vector<Event> events;
    bool failed = false;
    int errorLine = 0;
    int errorCol = 0;
    QString errorMessage;

    void parse() {
        if (qml)
            qmlDocument();
        else
            program();
    }

private:
    const std::vector<Tok> &t;
    const TrFunctions &trFunctions;
    bool qml;
    bool module; // an .mjs file, with import and export
    size_t p = 0;
    int depth = 0;
    std::vector<int> braceDepth;
    bool afterLabel = false; // the statement being read has a label

    const Tok &cur() const { return t[p]; }
    const Tok &peek(size_t n = 1) const { return t[std::min(p + n, t.size() - 1)]; }
    bool is(const char *punct) const { return cur().type == T::Punct && cur().text == QLatin1String(punct); }
    bool isWord(const char *word) const { return cur().type == T::Ident && cur().text == QLatin1String(word); }
    static bool tokIs(const Tok &k, const char *punct) {
        return k.type == T::Punct && k.text == QLatin1String(punct);
    }
    static bool tokWord(const Tok &k, const char *word) {
        return k.type == T::Ident && k.text == QLatin1String(word);
    }
    bool atEnd() const { return cur().type == T::Eof; }
    void advance() {
        if (p + 1 < t.size())
            ++p;
        if (t[p].glued)
            unexpected();
    }
    const Tok &previous() const { return t[p > 0 ? p - 1 : 0]; }

    static QString describe(const Tok &k) {
        switch (k.type) {
        case T::Ident:
            return isReserved(k.text) ? k.text : QStringLiteral("identifier");
        case T::String:
            return QStringLiteral("string literal");
        case T::Number:
            return QStringLiteral("numeric literal");
        case T::Template:
            return QStringLiteral("template literal");
        case T::Regex:
            return QStringLiteral("regular expression literal");
        case T::Eof:
            return QStringLiteral("end of file");
        default:
            return k.text;
        }
    }

    // Records the first syntax error, at the current token.
    void fail(const QString &message) {
        if (failed)
            return;
        failed = true;
        errorLine = cur().line;
        errorCol = cur().col;
        errorMessage = message;
    }
    void expected(const char *what) { fail(QStringLiteral("Expected token `%1'").arg(QLatin1String(what))); }
    void unexpected() { fail(QStringLiteral("Unexpected token `%1'").arg(describe(cur()))); }

    bool expect(const char *punct) {
        if (failed)
            return false;
        if (is(punct)) {
            advance();
            return true;
        }
        if (cur().type == T::Error)
            expected("numeric literal");
        else
            expected(punct);
        return false;
    }

    // A ';', or where one is inserted: before '}', at the end, or after a line end. What lupdate says is missing
    // when there is none: ';', but ',' after an expression statement.
    void semicolon(const char *missing = ";") {
        if (failed)
            return;
        if (is(";")) {
            advance();
            return;
        }
        if ((is("}") && braceDepth[p] > 0) || atEnd() || cur().nlBefore)
            return;
        if (cur().type == T::Error)
            expected("numeric literal");
        else
            expected(missing);
    }

    void endEvent() {
        if (failed)
            return;
        const Tok &last = previous();
        Event e;
        e.kind = Event::Kind::End;
        e.pos = last.end;
        e.line = last.line;
        events.push_back(std::move(e));
    }

    bool enter() {
        if (++depth > 1000) {
            fail(QStringLiteral("Maximum nesting depth exceeded"));
            return false;
        }
        return true;
    }
    void leave() { --depth; }

    // --- JavaScript -----------------------------------------------------------------------------------------------

    void program() {
        while (!failed && !atEnd())
            statementListItem();
    }

    void statementListItem() {
        if (isWord("function")) {
            function(true);
            return;
        }
        if (isWord("class")) {
            classDefinition(true);
            return;
        }
        if (isWord("import") && !tokIs(peek(), "(") && !tokIs(peek(), ".")) {
            if (!module)
                unexpected();
            else
                importDeclaration();
            return;
        }
        if (isWord("export")) {
            if (!module) {
                // lupdate drops the word when what follows can start a statement by itself.
                if (tokWord(peek(), "function") || tokWord(peek(), "var") || tokWord(peek(), "class") ||
                    tokIs(peek(), "{"))
                    unexpected();
                else
                    expected(";");
            } else {
                exportDeclaration();
            }
            return;
        }
        if ((isWord("let") && (peek().type == T::Ident || tokIs(peek(), "[") || tokIs(peek(), "{"))) ||
            isWord("const")) {
            advance();
            declarations(true);
            semicolon();
            endEvent();
            return;
        }
        statement();
    }

    void importDeclaration() {
        advance(); // import
        if (cur().type == T::String) {
            advance();
        } else {
            if (cur().type == T::Ident && !isWord("from")) {
                advance(); // the default binding
                if (is(","))
                    advance();
            }
            if (is("*")) {
                advance();
                if (!isWord("as")) {
                    expected("as");
                    return;
                }
                advance();
                bindingIdentifier();
            } else if (is("{")) {
                namedList();
            }
            if (!isWord("from")) {
                expected("from");
                return;
            }
            advance();
            if (cur().type != T::String) {
                unexpected();
                return;
            }
            advance();
        }
        semicolon();
        endEvent();
    }

    // { a, b as c, "s" as d }
    void namedList() {
        advance(); // {
        while (!failed && !is("}")) {
            if (cur().type != T::Ident && cur().type != T::String) {
                unexpected();
                return;
            }
            advance();
            if (isWord("as")) {
                advance();
                if (cur().type != T::Ident && cur().type != T::String) {
                    unexpected();
                    return;
                }
                advance();
            }
            if (is(","))
                advance();
            else if (!is("}"))
                expected(",");
        }
        expect("}");
    }

    void exportDeclaration() {
        advance(); // export
        if (isWord("default")) {
            advance();
            if (isWord("function")) {
                function(true);
            } else if (isWord("class")) {
                classDefinition(true);
            } else {
                assignment(true);
                semicolon();
            }
        } else if (is("*")) {
            advance();
            if (isWord("as")) {
                advance();
                advance();
            }
            if (!isWord("from")) {
                expected("from");
                return;
            }
            advance();
            advance();
            semicolon();
        } else if (is("{")) {
            namedList();
            if (isWord("from")) {
                advance();
                advance();
            }
            semicolon();
        } else if (isWord("var") || isWord("let") || isWord("const")) {
            advance();
            declarations(true);
            semicolon();
        } else if (isWord("function")) {
            function(true);
        } else if (isWord("class")) {
            classDefinition(true);
        } else {
            unexpected();
            return;
        }
        endEvent();
    }

    void statement() {
        if (failed || !enter())
            return;
        statementBody();
        leave();
    }

    void statementBody() {
        const bool labelled = afterLabel;
        afterLabel = false;
        const Tok &k = cur();
        if (tokIs(k, "{")) {
            block();
            endEvent();
            return;
        }
        if (tokIs(k, ";")) {
            advance();
            endEvent();
            return;
        }
        if (k.type == T::Ident) {
            const QString &w = k.text;
            if (w == QLatin1String("var")) {
                advance();
                declarations(true);
                semicolon();
                endEvent();
                return;
            }
            if (w == QLatin1String("if")) {
                advance();
                parenthesized();
                statement();
                if (isWord("else")) {
                    advance();
                    statement();
                }
                endEvent();
                return;
            }
            if (w == QLatin1String("for")) {
                forStatement();
                endEvent();
                return;
            }
            if (w == QLatin1String("while") || w == QLatin1String("with")) {
                advance();
                parenthesized();
                statement();
                endEvent();
                return;
            }
            if (w == QLatin1String("do")) {
                advance();
                statement();
                if (!isWord("while")) {
                    expected("while");
                    return;
                }
                advance();
                parenthesized();
                if (is(";"))
                    advance();
                endEvent();
                return;
            }
            if (w == QLatin1String("continue") || w == QLatin1String("break")) {
                advance();
                if (cur().type == T::Ident && !cur().nlBefore)
                    advance();
                semicolon();
                endEvent();
                return;
            }
            if (w == QLatin1String("return")) {
                advance();
                if (!is(";") && !is("}") && !atEnd() && !cur().nlBefore)
                    expression(true);
                semicolon();
                endEvent();
                return;
            }
            if (w == QLatin1String("throw")) {
                advance();
                expression(true);
                semicolon();
                endEvent();
                return;
            }
            if (w == QLatin1String("switch")) {
                switchStatement();
                endEvent();
                return;
            }
            if (w == QLatin1String("try")) {
                tryStatement();
                endEvent();
                return;
            }
            if (w == QLatin1String("debugger")) {
                advance();
                semicolon();
                endEvent();
                return;
            }
            if (w == QLatin1String("function")) {
                // A function declaration is no statement here: lupdate gives up on the file, after a label with a
                // message and elsewhere without one.
                if (labelled)
                    fail(QStringLiteral("FunctionDeclarations are not allowed after a label."));
                else
                    fail(QString());
                return;
            }
            if (w == QLatin1String("class")) {
                classDefinition(true);
                return;
            }
            if ((w == QLatin1String("let") &&
                 (peek().type == T::Ident || tokIs(peek(), "[") || tokIs(peek(), "{"))) ||
                w == QLatin1String("const")) {
                advance();
                declarations(true);
                semicolon();
                endEvent();
                return;
            }
            if (tokIs(peek(), ":") && !isReserved(w)) {
                advance();
                advance();
                afterLabel = true;
                statement();
                endEvent();
                return;
            }
        }
        expression(true);
        semicolon(",");
        endEvent();
    }

    static bool isReserved(const QString &w) {
        static const QStringList words{
            QStringLiteral("break"),  QStringLiteral("case"),    QStringLiteral("catch"),  QStringLiteral("class"),
            QStringLiteral("const"),  QStringLiteral("continue"), QStringLiteral("debugger"), QStringLiteral("default"),
            QStringLiteral("delete"), QStringLiteral("do"),      QStringLiteral("else"),   QStringLiteral("export"),
            QStringLiteral("extends"), QStringLiteral("finally"), QStringLiteral("for"),   QStringLiteral("function"),
            QStringLiteral("if"),     QStringLiteral("import"),  QStringLiteral("in"),     QStringLiteral("instanceof"),
            QStringLiteral("new"),    QStringLiteral("return"),  QStringLiteral("super"),  QStringLiteral("switch"),
            QStringLiteral("this"),   QStringLiteral("throw"),   QStringLiteral("try"),    QStringLiteral("typeof"),
            QStringLiteral("var"),    QStringLiteral("void"),    QStringLiteral("while"),  QStringLiteral("with"),
            QStringLiteral("null"),   QStringLiteral("true"),    QStringLiteral("false"),  QStringLiteral("enum")};
        return words.contains(w);
    }

    void block() {
        advance(); // {
        while (!failed && !is("}") && !atEnd())
            statementListItem();
        expect("}");
    }

    void parenthesized() {
        if (!expect("("))
            return;
        expression(true);
        expect(")");
    }

    void forStatement() {
        advance(); // for
        if (!expect("("))
            return;
        if (is(";")) {
            // no initializer
        } else if (isWord("var") || isWord("const") ||
                   (isWord("let") && (peek().type == T::Ident || tokIs(peek(), "[") || tokIs(peek(), "{")))) {
            advance();
            declarations(false);
        } else {
            expression(false);
        }
        if (isWord("of") || isWord("in")) {
            advance();
            assignment(true);
            expect(")");
            statement();
            return;
        }
        if (!expect(";"))
            return;
        if (!is(";"))
            expression(true);
        if (!expect(";"))
            return;
        if (!is(")"))
            expression(true);
        expect(")");
        statement();
    }

    void switchStatement() {
        advance(); // switch
        parenthesized();
        if (!expect("{"))
            return;
        while (!failed && !is("}") && !atEnd()) {
            if (isWord("case")) {
                advance();
                expression(true);
            } else if (isWord("default")) {
                advance();
            } else {
                unexpected();
                return;
            }
            if (!expect(":"))
                return;
            while (!failed && !is("}") && !isWord("case") && !isWord("default") && !atEnd())
                statementListItem();
        }
        expect("}");
    }

    void tryStatement() {
        advance(); // try
        if (!is("{")) {
            expected("{");
            return;
        }
        block();
        if (isWord("catch")) {
            advance();
            if (!is("(")) { // the parameter is not optional
                fail(QStringLiteral("Syntax error"));
                return;
            }
            advance();
            bindingElement();
            if (!expect(")"))
                return;
            if (!is("{")) {
                expected("{");
                return;
            }
            block();
        }
        if (isWord("finally")) {
            advance();
            if (!is("{")) {
                expected("{");
                return;
            }
            block();
        }
    }

    // var/let/const declarators, after the keyword.
    void declarations(bool allowIn) {
        while (!failed) {
            bindingTarget();
            typeAnnotation();
            if (is("=")) {
                advance();
                assignment(allowIn);
            }
            if (!is(","))
                return;
            advance();
        }
    }

    void bindingIdentifier() {
        if (cur().type != T::Ident || isReserved(cur().text)) {
            unexpected();
            return;
        }
        advance();
    }

    // An identifier or a destructuring pattern.
    void bindingTarget() {
        if (failed || !enter())
            return;
        if (is("[")) {
            advance();
            while (!failed && !is("]")) {
                if (is(",")) {
                    advance();
                    continue;
                }
                if (is("..."))
                    advance();
                bindingElement();
                if (is(","))
                    advance();
                else if (!is("]"))
                    expected(",");
            }
            expect("]");
        } else if (is("{")) {
            advance();
            while (!failed && !is("}")) {
                if (is("...")) {
                    expected("}");
                    break;
                } else {
                    const bool shorthand = cur().type == T::Ident && !tokIs(peek(), ":");
                    propertyName();
                    if (!shorthand) {
                        if (!expect(":"))
                            break;
                        bindingElement();
                    } else if (is("=")) {
                        advance();
                        assignment(true);
                    }
                }
                if (is(","))
                    advance();
                else if (!is("}"))
                    expected(",");
            }
            expect("}");
        } else {
            bindingIdentifier();
        }
        leave();
    }

    void bindingElement() {
        bindingTarget();
        if (is("=")) {
            advance();
            assignment(true);
        }
    }

    // ': Type' after a parameter or a parameter list, as QML allows.
    void typeAnnotation() {
        if (!is(":"))
            return;
        advance();
        typeName();
    }

    void typeName() {
        if (cur().type != T::Ident) {
            unexpected();
            return;
        }
        advance();
        while (is(".") && peek().type == T::Ident) {
            advance();
            advance();
        }
        if (is("<")) {
            advance();
            typeName();
            if (is(">"))
                advance();
            else if (is(">>") || is(">>>")) // list<list<int>> is no QML type, but keep going
                advance();
            else
                expected(">");
        }
    }

    void propertyName() {
        if (is("[")) {
            advance();
            assignment(true);
            expect("]");
            return;
        }
        if (cur().type == T::Ident || cur().type == T::String || cur().type == T::Number) {
            advance();
            return;
        }
        expected("}");
    }

    // function [*] [name] (params) [: Type] { body }, at "function".
    void function(bool declaration) {
        advance(); // function
        if (is("*"))
            advance();
        if (cur().type == T::Ident && !is("("))
            advance();
        else if (declaration && !is("("))
            unexpected();
        functionRest();
    }

    // (params) [: Type] { body }
    void functionRest() {
        if (failed || !enter())
            return;
        parameters();
        typeAnnotation();
        functionBody();
        leave();
    }

    void parameters() {
        if (!expect("("))
            return;
        while (!failed && !is(")")) {
            if (atEnd()) {
                expected(")");
                return;
            }
            if (is("..."))
                advance();
            bindingTarget();
            typeAnnotation();
            if (is("=")) {
                advance();
                assignment(true);
            }
            if (is(","))
                advance();
            else if (!is(")"))
                expected(atEnd() ? ")" : ",");
        }
        expect(")");
    }

    void functionBody() {
        if (failed)
            return;
        if (!is("{")) {
            expected("{");
            return;
        }
        advance();
        while (!failed && !is("}") && !atEnd())
            statementListItem();
        expect("}");
    }

    void classDefinition(bool declaration) {
        advance(); // class
        if (cur().type == T::Ident && !isWord("extends") && !is("{"))
            advance();
        else if (declaration && !isWord("extends") && !is("{"))
            unexpected();
        if (isWord("extends")) {
            advance();
            leftHandSide();
        }
        if (!expect("{"))
            return;
        while (!failed && !is("}") && !atEnd()) {
            if (is(";")) {
                advance();
                continue;
            }
            // Modifiers, unless they are the name themselves. There are no fields, private names or static blocks.
            while (!failed && cur().type == T::Ident && (isWord("static") || isWord("get") || isWord("set")) &&
                   (peek().type == T::Ident || peek().type == T::String || peek().type == T::Number ||
                    tokIs(peek(), "[") || tokIs(peek(), "*")))
                advance();
            if (is("*"))
                advance();
            if (cur().type == T::Ident && cur().text.startsWith(u'#')) {
                expected("}");
                return;
            }
            propertyName();
            if (!is("(")) {
                expected("(");
                return;
            }
            functionRest();
        }
        expect("}");
    }

    // --- Expressions ----------------------------------------------------------------------------------------------

    Expr expression(bool allowIn) {
        Expr e = assignment(allowIn);
        while (!failed && is(",")) {
            advance();
            assignment(allowIn);
            e = Expr();
        }
        return e;
    }

    // The index just past the ')' that closes the '(' at p, or 0.
    size_t closingParen(size_t open) const {
        int level = 0;
        for (size_t i = open; i < t.size(); ++i) {
            const Tok &k = t[i];
            if (k.type == T::Eof || k.type == T::Error)
                return 0;
            if (k.type != T::Punct)
                continue;
            if (k.text == QLatin1String("(") || k.text == QLatin1String("[") || k.text == QLatin1String("{"))
                ++level;
            else if (k.text == QLatin1String(")") || k.text == QLatin1String("]") || k.text == QLatin1String("}"))
                if (--level == 0)
                    return i + 1;
        }
        return 0;
    }

    bool arrowAfter(size_t i) const {
        // (params) => or (params): Type =>
        if (i == 0 || i >= t.size())
            return false;
        if (tokIs(t[i], "=>") && !t[i].nlBefore)
            return true;
        return false;
    }

    void arrowBody() {
        if (!expect("=>"))
            return;
        if (is("{"))
            functionBody();
        else
            assignment(true);
    }

    Expr assignment(bool allowIn) {
        if (failed || !enter())
            return {};
        Expr e = assignmentBody(allowIn);
        leave();
        return e;
    }

    bool assignmentOperator() const {
        static const QStringList ops{QStringLiteral("="),    QStringLiteral("+="),  QStringLiteral("-="),
                                     QStringLiteral("*="),   QStringLiteral("/="),  QStringLiteral("%="),
                                     QStringLiteral("**="),  QStringLiteral("<<="), QStringLiteral(">>="),
                                     QStringLiteral(">>>="), QStringLiteral("&="),  QStringLiteral("|="),
                                     QStringLiteral("^=")};
        return cur().type == T::Punct && ops.contains(cur().text);
    }

    Expr assignmentBody(bool allowIn) {
        // Arrow functions.
        if (cur().type == T::Ident && tokIs(peek(), "=>") && !peek().nlBefore) {
            advance();
            arrowBody();
            return {};
        }
        if (is("(") && arrowAfter(closingParen(p))) {
            parameters();
            arrowBody();
            return {};
        }
        if (isWord("yield") && !peek().nlBefore && startsExpression(peek())) {
            advance();
            if (is("*"))
                advance();
            assignment(allowIn);
            return {};
        }
        Expr e = conditional(allowIn);
        if (!failed && assignmentOperator()) {
            advance();
            assignment(allowIn);
            return {};
        }
        return e;
    }

    static bool startsExpression(const Tok &k) {
        if (k.type == T::Eof || k.type == T::Error)
            return false;
        if (k.type != T::Punct)
            return true;
        static const QStringList starts{QStringLiteral("("), QStringLiteral("["), QStringLiteral("{"),
                                        QStringLiteral("+"), QStringLiteral("-"), QStringLiteral("!"),
                                        QStringLiteral("~"), QStringLiteral("++"), QStringLiteral("--"),
                                        QStringLiteral("*"), QStringLiteral("/")};
        return starts.contains(k.text);
    }

    Expr conditional(bool allowIn) {
        Expr e = binary(0, allowIn);
        if (!failed && is("?")) {
            advance();
            assignment(true);
            if (!expect(":"))
                return {};
            assignment(allowIn);
            return {};
        }
        return e;
    }

    int precedence(bool allowIn) const {
        const Tok &k = cur();
        if (k.type == T::Ident) {
            if (k.text == QLatin1String("instanceof") || (allowIn && k.text == QLatin1String("in")))
                return 7;
            return -1;
        }
        if (k.type != T::Punct)
            return -1;
        static const QHash<QString, int> table{
            {QStringLiteral("??"), 1},  {QStringLiteral("||"), 1},  {QStringLiteral("&&"), 2},
            {QStringLiteral("|"), 3},   {QStringLiteral("^"), 4},   {QStringLiteral("&"), 5},
            {QStringLiteral("=="), 6},  {QStringLiteral("!="), 6},  {QStringLiteral("==="), 6},
            {QStringLiteral("!=="), 6}, {QStringLiteral("<"), 7},   {QStringLiteral(">"), 7},
            {QStringLiteral("<="), 7},  {QStringLiteral(">="), 7},  {QStringLiteral("<<"), 8},
            {QStringLiteral(">>"), 8},  {QStringLiteral(">>>"), 8}, {QStringLiteral("+"), 9},
            {QStringLiteral("-"), 9},   {QStringLiteral("*"), 10},  {QStringLiteral("/"), 10},
            {QStringLiteral("%"), 10},  {QStringLiteral("**"), 11}};
        return table.value(k.text, -1);
    }

    Expr binary(int min, bool allowIn) {
        if (failed || !enter())
            return {};
        Expr left = unary();
        while (!failed) {
            if (isWord("as") && !cur().nlBefore && min <= 7) { // QML: value as Type
                advance();
                typeName();
                left = Expr();
                continue;
            }
            const int prec = precedence(allowIn);
            if (prec < 0 || prec < min)
                break;
            const bool plus = is("+");
            const bool right = is("**");
            advance();
            const Expr r = binary(right ? prec : prec + 1, allowIn);
            if (plus && left.text && r.text) {
                left.value += r.value;
                left.substitutions = false;
            } else {
                left = Expr();
            }
        }
        leave();
        return left;
    }

    Expr unary() {
        if (failed || !enter())
            return {};
        Expr e;
        const Tok &k = cur();
        static const QStringList prefix{QStringLiteral("!"), QStringLiteral("~"), QStringLiteral("+"),
                                        QStringLiteral("-"), QStringLiteral("++"), QStringLiteral("--")};
        if ((k.type == T::Punct && prefix.contains(k.text)) ||
            (k.type == T::Ident && (k.text == QLatin1String("delete") || k.text == QLatin1String("void") ||
                                    k.text == QLatin1String("typeof")))) {
            advance();
            unary();
        } else {
            e = leftHandSide();
            if (!failed && (is("++") || is("--")) && !cur().nlBefore) {
                advance();
                e = Expr();
            }
        }
        leave();
        return e;
    }

    // Arguments of a call, at '('.
    QList<Expr> arguments() {
        QList<Expr> args;
        advance(); // (
        while (!failed && !is(")")) {
            if (atEnd() || cur().type == T::Error) {
                expected(")");
                break;
            }
            if (is("...")) {
                advance();
                assignment(true);
                args.append(Expr());
            } else {
                args.append(assignment(true));
            }
            if (is(","))
                advance();
            else if (!is(")"))
                expected(atEnd() ? ")" : ",");
        }
        expect(")");
        return args;
    }

    // The translation function `name` spells, or None for any other name (lupdate reads only these six in scripts).
    TrFunction translationFunction(const QString &name) const {
        const TrFunction f = trFunctions.function(name);
        switch (f) {
        case TrFunction::QsTr:
        case TrFunction::QsTranslate:
        case TrFunction::QsTrId:
        case TrFunction::TrNoop:
        case TrFunction::TranslateNoop:
        case TrFunction::TrIdNoop:
            return f;
        default:
            return TrFunction::None;
        }
    }

    Expr leftHandSide() {
        if (failed || !enter())
            return {};
        Expr e;
        size_t nameAt = 0;
        bool bare = false;
        if (isWord("new")) {
            advance();
            if (is(".")) {
                advance();
                advance(); // new.target
            } else {
                newCallee();
                if (is("("))
                    arguments();
            }
        } else {
            bare = cur().type == T::Ident && !isReserved(cur().text);
            nameAt = p;
            e = primary();
        }
        bool first = true;
        while (!failed) {
            if (is(".")) {
                advance();
                if (cur().type != T::Ident) {
                    unexpected();
                    break;
                }
                advance();
                e = Expr();
            } else if (is("?.")) {
                advance();
                if (is("("))
                    arguments();
                else if (is("["))
                    index();
                else if (cur().type == T::Ident)
                    advance();
                else
                    unexpected();
                e = Expr();
            } else if (is("[")) {
                index();
                e = Expr();
            } else if (is("(")) {
                const QList<Expr> args = arguments();
                const TrFunction function =
                    first && bare && !failed ? translationFunction(t[nameAt].text) : TrFunction::None;
                if (function != TrFunction::None) {
                    Event ev;
                    ev.function = function;
                    ev.kind = Event::Kind::Call;
                    ev.pos = t[nameAt].start;
                    ev.line = t[nameAt].line;
                    ev.name = t[nameAt].text;
                    ev.args = args;
                    events.push_back(std::move(ev));
                }
                e = Expr();
            } else if (templateStart()) {
                templateLiteral(); // a tagged template
                e = Expr();
            } else {
                break;
            }
            first = false;
        }
        leave();
        return e;
    }

    bool templateStart() const {
        return cur().type == T::Template && (cur().tpl == Tpl::NoSubst || cur().tpl == Tpl::Head);
    }

    void index() {
        advance(); // [
        expression(true);
        expect("]");
    }

    // The callee of new: a member expression without calls.
    void newCallee() {
        if (isWord("new")) {
            advance();
            newCallee();
            if (is("("))
                arguments();
            return;
        }
        primary();
        while (!failed) {
            if (is(".")) {
                advance();
                advance();
            } else if (is("[")) {
                index();
            } else if (templateStart()) {
                templateLiteral();
            } else {
                break;
            }
        }
    }

    Expr templateLiteral() {
        Expr e;
        e.text = true;
        e.value = cur().value;
        if (cur().tpl == Tpl::NoSubst) {
            advance();
            return e;
        }
        e.substitutions = true;
        advance(); // the head
        while (!failed) {
            expression(true);
            if (failed)
                break;
            if (cur().type != T::Template || (cur().tpl != Tpl::Middle && cur().tpl != Tpl::Tail)) {
                expected("}");
                break;
            }
            const bool tail = cur().tpl == Tpl::Tail;
            advance();
            if (tail)
                break;
        }
        return e;
    }

    Expr primary() {
        Expr e;
        const Tok &k = cur();
        switch (k.type) {
        case T::String:
            e.text = true;
            e.value = k.value;
            advance();
            return e;
        case T::Template:
            return templateLiteral();
        case T::Number:
        case T::Regex:
            advance();
            return e;
        case T::Ident:
            if (k.text == QLatin1String("function")) {
                function(false);
                return e;
            }
            if (k.text == QLatin1String("class")) {
                classDefinition(false);
                return e;
            }
            if (isReserved(k.text) && k.text != QLatin1String("this") && k.text != QLatin1String("super") &&
                k.text != QLatin1String("null") && k.text != QLatin1String("true") &&
                k.text != QLatin1String("false")) {
                // import() and import.meta are not there either.
                if (k.text == QLatin1String("import") && !tokIs(peek(), "("))
                    expected("numeric literal");
                else
                    unexpected();
                return e;
            }
            advance();
            return e;
        case T::Punct:
            if (k.text == QLatin1String("(")) {
                advance();
                if (!startsExpression(cur()) && cur().type != T::Error) {
                    expected(")");
                    return e;
                }
                expression(true);
                if (!failed && !is(")"))
                    expected(atEnd() ? ")" : ",");
                expect(")");
                return e; // a text in parentheses is no text for lupdate
            }
            if (k.text == QLatin1String("[")) {
                arrayLiteral();
                return e;
            }
            if (k.text == QLatin1String("{")) {
                objectLiteral();
                return e;
            }
            break;
        default:
            break;
        }
        if (k.type == T::Error && !k.error.isEmpty())
            fail(k.error);
        else if (k.type == T::Punct && k.text != QLatin1String(")") && k.text != QLatin1String("]") &&
                 k.text != QLatin1String("}") && k.text != QLatin1String(";") && k.text != QLatin1String(","))
            unexpected();
        else
            expected("numeric literal");
        return e;
    }

    void arrayLiteral() {
        if (!enter())
            return;
        advance(); // [
        while (!failed && !is("]")) {
            if (atEnd()) {
                expected("]");
                break;
            }
            if (is(",")) {
                advance();
                continue;
            }
            if (is("..."))
                advance();
            assignment(true);
            if (is(","))
                advance();
            else if (!is("]"))
                expected(atEnd() ? "]" : ",");
        }
        expect("]");
        leave();
    }

    void objectLiteral() {
        if (!enter())
            return;
        advance(); // {
        bool first = true;
        while (!failed && !is("}")) {
            if (atEnd()) {
                expected("}");
                break;
            }
            if (is("...")) { // no spread
                if (first)
                    unexpected();
                else
                    expected("}");
                break;
            }
            first = false;
            {
                // get, set and * before a method name.
                while (cur().type == T::Ident && (isWord("get") || isWord("set")) && !tokIs(peek(), ":") &&
                       !tokIs(peek(), "(") && !tokIs(peek(), ",") && !tokIs(peek(), "}") && !tokIs(peek(), "="))
                    advance();
                if (is("*"))
                    advance();
                const bool name = cur().type == T::Ident;
                propertyName();
                if (failed)
                    break;
                if (is("(")) {
                    functionRest();
                } else if (is(":")) {
                    advance();
                    assignment(true);
                } else if (is("=") && name) {
                    advance();
                    assignment(true); // a default in a pattern written as an object
                } else if (!name) {
                    expected(":");
                }
            }
            if (is(","))
                advance();
            else if (!is("}"))
                expected("}");
        }
        expect("}");
        leave();
    }

    // --- QML ------------------------------------------------------------------------------------------------------

    void qmlDocument() {
        while (!failed && (isWord("import") || isWord("pragma"))) {
            if (isWord("pragma")) {
                advance();
                bindingIdentifierAny();
                if (is(":")) {
                    advance();
                    while (!failed) {
                        bindingIdentifierAny();
                        if (!is(","))
                            break;
                        advance();
                    }
                }
            } else {
                advance();
                if (cur().type == T::String) {
                    advance();
                } else {
                    qualifiedId();
                    if (cur().type == T::Number)
                        advance();
                }
                if (isWord("as")) {
                    advance();
                    bindingIdentifierAny();
                }
            }
            semicolon();
        }
        if (failed)
            return;
        annotations();
        if (cur().type != T::Ident) {
            unexpected();
            return;
        }
        qmlObject();
        endEvent();
        if (!failed && !atEnd())
            unexpected();
    }

    void bindingIdentifierAny() {
        if (cur().type != T::Ident) {
            unexpected();
            return;
        }
        advance();
    }

    void qualifiedId() {
        bindingIdentifierAny();
        while (!failed && is(".") && peek().type == T::Ident) {
            advance();
            advance();
        }
    }

    // Name { members }, at the name.
    void qmlObject() {
        qualifiedId();
        qmlObjectBody();
    }

    // { members }, at '{'.
    void qmlObjectBody() {
        if (failed || !enter())
            return;
        if (!expect("{")) {
            leave();
            return;
        }
        while (!failed && !is("}")) {
            if (atEnd()) {
                expected("}");
                break;
            }
            if (is(";")) {
                advance();
                continue;
            }
            annotations();
            qmlMember();
            endEvent();
        }
        expect("}");
        leave();
    }

    // @Name { bindings } before a member or an object: no member of the object, and no texts.
    void annotations() {
        while (!failed && is("@")) {
            const size_t before = events.size();
            advance();
            qualifiedId();
            qmlObjectBody();
            events.resize(before);
        }
    }

    // Is the token at i the start of an object: a qualified name and '{'?
    bool objectAt(size_t i) const {
        if (i >= t.size() || t[i].type != T::Ident)
            return false;
        ++i;
        while (i + 1 < t.size() && tokIs(t[i], ".") && t[i + 1].type == T::Ident)
            i += 2;
        return i < t.size() && tokIs(t[i], "{");
    }

    void qmlMember() {
        // Words that start a declaration, unless they are a property's name (signal: ..., property.x: ...).
        auto declaration = [this](const char *word) {
            return isWord(word) && !tokIs(peek(), ":") && !tokIs(peek(), ".") && !tokIs(peek(), "{");
        };
        if (declaration("default") || declaration("required") || declaration("readonly") || declaration("property")) {
            bool required = false;
            while (isWord("default") || isWord("required") || isWord("readonly")) {
                required = required || isWord("required");
                advance();
            }
            if (!isWord("property")) {
                if (required) { // required name: an existing property, required
                    bindingIdentifierAny();
                    semicolon();
                    return;
                }
                expected("property");
                return;
            }
            advance();
            typeName();
            bindingIdentifierAny();
            if (is(":")) {
                advance();
                qmlValue();
            } else {
                semicolon();
            }
            return;
        }
        if (declaration("signal")) {
            advance();
            bindingIdentifierAny();
            if (is("(")) {
                advance();
                while (!failed && !is(")")) {
                    if (atEnd()) {
                        expected(")");
                        return;
                    }
                    if (tokIs(peek(), ":")) { // name: Type
                        advance();
                        advance();
                        typeName();
                    } else { // Type name
                        typeName();
                        bindingIdentifierAny();
                    }
                    if (is(","))
                        advance();
                    else if (!is(")"))
                        expected(",");
                }
                expect(")");
            }
            semicolon();
            return;
        }
        if (declaration("enum")) {
            advance();
            bindingIdentifierAny();
            if (!expect("{"))
                return;
            while (!failed && !is("}")) {
                bindingIdentifierAny();
                if (is("=")) {
                    advance();
                    if (is("-"))
                        advance();
                    if (cur().type != T::Number) {
                        unexpected();
                        return;
                    }
                    advance();
                }
                if (is(","))
                    advance();
                else if (!is("}"))
                    expected(",");
            }
            expect("}");
            return;
        }
        if (declaration("component")) {
            advance();
            bindingIdentifierAny();
            if (!expect(":"))
                return;
            qmlObject();
            return;
        }
        if (declaration("function")) {
            function(true);
            return;
        }
        if (objectAt(p)) {
            qmlObject();
            return;
        }
        qualifiedId();
        if (failed)
            return;
        if (isWord("on")) { // Behavior on x { }
            advance();
            qualifiedId();
            qmlObjectBody();
            return;
        }
        if (!expect(":"))
            return;
        qmlValue();
    }

    // After ':': an object, a list of objects, or a script.
    void qmlValue() {
        if (objectAt(p)) {
            qmlObject();
            return;
        }
        if (is("[") && objectAt(p + 1)) {
            advance();
            while (!failed) {
                qmlObject();
                if (!is(","))
                    break;
                advance();
            }
            expect("]");
            return;
        }
        // { "key": value } is an object, where JavaScript would read a block.
        if (is("{") && (peek().type == T::String || peek().type == T::Number) && tokIs(peek(2), ":")) {
            expression(true);
            semicolon();
            endEvent();
            return;
        }
        statement();
    }
};

// The meta comments that wait for the next call.
struct Meta {
    QStringList extra;                         // //:
    QList<std::pair<QString, QString>> extras; // //~
    QString source;                            // //%
    bool haveSource = false;
    QString id; // //=
    bool empty() const { return extra.isEmpty() && extras.isEmpty() && !haveSource && id.isEmpty(); }
};

class Visitor {
public:
    Visitor(const QString &file, const QString &context, Extraction *x) : fileName(file), fileContext(context), ex(x) {}

    void run(const std::vector<Event> &events, const std::vector<Comment> &all) {
        comments = &all;
        for (const Event &e : events) {
            take(e.pos);
            if (e.kind == Event::Kind::Call)
                call(e);
            else
                discard(e.line);
        }
        take(std::numeric_limits<qsizetype>::max());
        meta = Meta();
    }

private:
    QString fileName;
    QString fileContext;
    Extraction *ex;
    const std::vector<Comment> *comments = nullptr;
    size_t next = 0;
    Meta meta;

    void warn(int line, const QString &text) {
        ex->warnings.append(QStringLiteral("%1:%2: %3").arg(fileName).arg(line).arg(text));
    }

    // Takes the comments before pos into the meta data.
    void take(qsizetype pos) {
        while (next < comments->size() && comments->at(next).pos < pos)
            comment(comments->at(next++));
    }

    void discard(int line) {
        if (!meta.empty())
            warn(line, QStringLiteral("Discarding unconsumed meta data"));
        meta = Meta();
    }

    void comment(const Comment &c) {
        const QString &body = c.body;
        if (!body.isEmpty() && QStringLiteral(":=~%").contains(body.at(0)) && (body.size() == 1 || body.at(1).isSpace())) {
            metaComment(c, body.at(0).unicode(), body.mid(1));
            return;
        }
        const QString trimmed = body.trimmed();
        if (trimmed.startsWith(QLatin1String("TRANSLATOR")) && trimmed.size() > 10 && trimmed.at(10).isSpace())
            translatorComment(c, trimmed.mid(10));
    }

    void metaComment(const Comment &c, char16_t kind, const QString &body) {
        switch (kind) {
        case u':':
            meta.extra.append(body);
            break;
        case u'~': {
            const QString text = body.trimmed();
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
        case u'%':
            metaString(c, body);
            break;
        case u'=':
            meta.id = body.trimmed();
            warn(c.line, QStringLiteral("Setting translation IDs using //= or #= is deprecated and will be removed in "
                                        "the upcoming versions."));
            break;
        default:
            break;
        }
    }

    // //% "text" "more": strings in double quotes, with C escapes.
    void metaString(const Comment &c, const QString &body) {
        qsizetype i = 0;
        while (i < body.size()) {
            const QChar ch = body.at(i);
            if (ch.isSpace()) {
                ++i;
                continue;
            }
            if (ch != u'"') {
                warn(c.line, QStringLiteral("Unexpected character in meta string"));
                break;
            }
            ++i;
            bool closed = false;
            while (i < body.size()) {
                const QChar d = body.at(i);
                if (d == u'"') {
                    closed = true;
                    ++i;
                    break;
                }
                if (d == u'\\' && i + 1 < body.size()) {
                    const QChar e = body.at(i + 1);
                    i += 2;
                    switch (e.unicode()) {
                    case 'n':
                        meta.source += u'\n';
                        break;
                    case 't':
                        meta.source += u'\t';
                        break;
                    case 'r':
                        meta.source += u'\r';
                        break;
                    default:
                        meta.source += e;
                        break;
                    }
                    continue;
                }
                meta.source += d;
                ++i;
            }
            if (!closed) {
                warn(c.line, QStringLiteral("Unterminated meta string"));
                break;
            }
        }
        meta.haveSource = !meta.source.isEmpty();
    }

    void translatorComment(const Comment &c, const QString &rest) {
        const QString text = rest.trimmed();
        qsizetype space = 0;
        while (space < text.size() && !text.at(space).isSpace())
            ++space;
        const QString context = text.left(space);
        const QString comment = text.mid(space).simplified();
        if (context.isEmpty() || comment.isEmpty())
            return;
        Message m;
        m.context = context;
        m.comment = comment;
        if (!meta.extra.isEmpty())
            m.extraComment = meta.extra.join(QLatin1Char(' ')).simplified();
        meta = Meta(); // it takes the //: that waits and drops the rest
        m.type = Message::Type::Finished;
        m.locations.append({fileName, c.line});
        m.translations.append(QString());
        ex->append(std::move(m));
    }

    void call(const Event &e) {
        const QString &f = e.name;
        const auto &a = e.args;
        const bool tr = e.function == TrFunction::QsTr || e.function == TrFunction::TrNoop;
        const bool translate = e.function == TrFunction::QsTranslate || e.function == TrFunction::TranslateNoop;
        const bool trId = e.function == TrFunction::QsTrId || e.function == TrFunction::TrIdNoop;
        const int needed = translate ? 2 : 1;
        if (a.size() < needed) {
            warn(e.line, QStringLiteral("%1() requires at least %2 argument%3.")
                             .arg(f, needed == 1 ? QStringLiteral("one") : QStringLiteral("two"),
                                  needed == 1 ? QString() : QStringLiteral("s")));
            return;
        }
        Message m;
        if (tr) {
            if (a.at(0).substitutions) {
                warn(e.line, QStringLiteral("%1() template strings with arguments are not supported for translation.")
                                 .arg(f));
                return;
            }
            if (!a.at(0).text)
                return;
            m.context = fileContext;
            m.sourceText = a.at(0).value;
            if (a.size() > 1 && a.at(1).text)
                m.comment = a.at(1).value;
            m.plural = a.size() > 2;
        } else if (translate) {
            if (!a.at(0).text || !a.at(1).text)
                return;
            m.context = a.at(0).value;
            m.sourceText = a.at(1).value;
            if (a.size() > 2 && a.at(2).text)
                m.comment = a.at(2).value;
            m.plural = a.size() > 3;
        } else if (trId) {
            if (!a.at(0).text)
                return;
            if (!meta.id.isEmpty()) {
                warn(e.line, QStringLiteral("//= cannot be used with %1(). Ignoring").arg(f));
                return; // the meta data goes on waiting
            }
            m.id = a.at(0).value;
            m.plural = a.size() > 1;
        }
        if (!trId && meta.haveSource)
            warn(e.line, QStringLiteral("//% cannot be used with %1(). Ignoring").arg(f));
        if (!meta.extra.isEmpty())
            m.extraComment = meta.extra.join(QLatin1Char(' ')).simplified();
        m.extras = meta.extras;
        if (trId && meta.haveSource)
            m.sourceText = meta.source;
        if (!trId && !meta.id.isEmpty())
            m.id = meta.id;
        meta = Meta();
        m.type = Message::Type::Unfinished;
        m.locations.append({fileName, e.line});
        m.translations.append(QString());
        ex->add(std::move(m));
    }
};

} // namespace

bool extractJs(const QString &fileName, const TrFunctions &functions, Extraction *extraction, QString *error) {
    QFile f(fileName);
    if (!f.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("Cannot open %1: %2").arg(fileName, f.errorString());
        return false;
    }
    const QString source = QString::fromUtf8(f.readAll());
    const bool qml = QFileInfo(fileName).suffix().compare(QLatin1String("qml"), Qt::CaseInsensitive) == 0;
    Lexer lexer(source, qml);
    lexer.run();
    const bool module = QFileInfo(fileName).suffix().compare(QLatin1String("mjs"), Qt::CaseInsensitive) == 0;
    Parser parser(lexer.tokens, functions, qml, module);
    parser.parse();
    if (parser.failed && parser.errorMessage.isEmpty()) {
        error->clear();
        return false;
    }
    if (parser.failed) {
        // As lupdate prints it: the place, the line, and a caret under the column.
        const QStringList lines = source.split(QLatin1Char('\n'));
        const QString text = parser.errorLine - 1 < lines.size() ? lines.at(parser.errorLine - 1) : QString();
        *error = QStringLiteral("%1:%2:%3: error: %4\n%5\n%6^\n")
                     .arg(fileName)
                     .arg(parser.errorLine)
                     .arg(parser.errorCol)
                     .arg(parser.errorMessage, text, QString(parser.errorCol - 1, u' '));
        return false;
    }
    extraction->startFile();
    Visitor visitor(fileName, QFileInfo(fileName).completeBaseName(), extraction);
    visitor.run(parser.events, lexer.comments);
    return true;
}

} // namespace NtLinguist
