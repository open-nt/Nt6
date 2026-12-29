// MIT License - see LICENSE
#include "qyangschema_p.h"

namespace QtYangPrivate {

const Statement *Statement::find(QLatin1String name) const {
    for (const auto &child : children) {
        if (child->keyword == name)
            return child.get();
    }
    return nullptr;
}

QString Statement::value(QLatin1String name) const {
    const Statement *child = find(name);
    return child ? child->argument : QString();
}

QStringList Statement::values(QLatin1String name) const {
    QStringList result;
    for (const auto &child : children) {
        if (child->keyword == name)
            result.append(child->argument);
    }
    return result;
}

namespace {

constexpr int MaximumDepth = 256;

class Parser {
public:
    explicit Parser(const QString &text) : m_text(text) {}

    std::unique_ptr<Statement> parse(QString *error) {
        std::unique_ptr<Statement> root = statement(0);
        if (root) {
            skipSpace();
            if (m_error.isEmpty() && m_pos < m_text.size())
                fail(QStringLiteral("text after the end of the module"));
        }
        if (!m_error.isEmpty()) {
            *error = QStringLiteral("line %1: %2").arg(QString::number(m_line), m_error);
            return nullptr;
        }
        return root;
    }

private:
    QChar at(qsizetype i) const { return i < m_text.size() ? m_text.at(i) : QChar(); }

    void advance() {
        if (at(m_pos) == QLatin1Char('\n'))
            ++m_line;
        ++m_pos;
    }

    void fail(const QString &message) {
        if (m_error.isEmpty())
            m_error = message;
    }

    // White space and comments.
    void skipSpace() {
        while (m_pos < m_text.size()) {
            if (at(m_pos).isSpace() || at(m_pos) == QChar(0xfeff)) {
                advance();
            } else if (at(m_pos) == QLatin1Char('/') && at(m_pos + 1) == QLatin1Char('/')) {
                while (m_pos < m_text.size() && at(m_pos) != QLatin1Char('\n'))
                    ++m_pos;
            } else if (at(m_pos) == QLatin1Char('/') && at(m_pos + 1) == QLatin1Char('*')) {
                const qsizetype end = m_text.indexOf(QLatin1String("*/"), m_pos + 2);
                if (end < 0) {
                    fail(QStringLiteral("a comment does not end"));
                    m_pos = m_text.size();
                    return;
                }
                while (m_pos < end + 2)
                    advance();
            } else {
                return;
            }
        }
    }

    QString word() {
        const qsizetype start = m_pos;
        while (m_pos < m_text.size()) {
            const QChar c = at(m_pos);
            if (c.isSpace() || c == QLatin1Char(';') || c == QLatin1Char('{') || c == QLatin1Char('}') ||
                c == QLatin1Char('"') || c == QLatin1Char('\'') ||
                (c == QLatin1Char('/') && (at(m_pos + 1) == QLatin1Char('/') || at(m_pos + 1) == QLatin1Char('*'))))
                break;
            ++m_pos;
        }
        return m_text.mid(start, m_pos - start);
    }

    QString quoted() {
        const QChar quote = at(m_pos);
        // The text of a further line starts below the character after the quote (RFC 7950, 6.1.3).
        const qsizetype indent = m_pos - (m_text.lastIndexOf(QLatin1Char('\n'), m_pos) + 1) + 1;
        ++m_pos;
        QString result;
        while (m_pos < m_text.size() && at(m_pos) != quote) {
            const QChar c = at(m_pos);
            if (quote == QLatin1Char('"') && c == QLatin1Char('\\')) {
                const QChar next = at(m_pos + 1);
                if (next == QLatin1Char('n'))
                    result += QLatin1Char('\n');
                else if (next == QLatin1Char('t'))
                    result += QLatin1Char('\t');
                else if (next == QLatin1Char('"') || next == QLatin1Char('\\'))
                    result += next;
                else // not allowed in YANG 1.1; YANG 1 leaves both characters
                    result += QString(c) + next;
                advance();
                advance();
                continue;
            }
            if (quote == QLatin1Char('"') && c == QLatin1Char('\n')) {
                while (result.endsWith(QLatin1Char(' ')) || result.endsWith(QLatin1Char('\t')))
                    result.chop(1);
                result += c;
                advance();
                for (qsizetype i = 0; i < indent && (at(m_pos) == QLatin1Char(' ') || at(m_pos) == QLatin1Char('\t'));
                     ++i)
                    ++m_pos;
                continue;
            }
            result += c;
            advance();
        }
        if (m_pos >= m_text.size())
            fail(QStringLiteral("a string does not end"));
        ++m_pos;
        return result;
    }

    QString argument() {
        if (at(m_pos) != QLatin1Char('"') && at(m_pos) != QLatin1Char('\''))
            return word();
        QString result = quoted();
        for (;;) {
            skipSpace();
            if (at(m_pos) != QLatin1Char('+'))
                return result;
            ++m_pos;
            skipSpace();
            if (at(m_pos) != QLatin1Char('"') && at(m_pos) != QLatin1Char('\'')) {
                fail(QStringLiteral("a string is expected after +"));
                return result;
            }
            result += quoted();
        }
    }

    std::unique_ptr<Statement> statement(int depth) {
        skipSpace();
        auto result = std::make_unique<Statement>();
        result->line = m_line;
        result->keyword = word();
        if (result->keyword.isEmpty() || depth > MaximumDepth)
            fail(QStringLiteral("a statement is expected"));
        skipSpace();
        if (at(m_pos) != QLatin1Char(';') && at(m_pos) != QLatin1Char('{'))
            result->argument = argument();
        skipSpace();
        if (!m_error.isEmpty())
            return nullptr;
        if (at(m_pos) == QLatin1Char(';')) {
            ++m_pos;
            return result;
        }
        if (at(m_pos) != QLatin1Char('{')) {
            fail(QStringLiteral("; or { is expected after \"%1\"").arg(result->keyword));
            return nullptr;
        }
        ++m_pos;
        for (;;) {
            skipSpace();
            if (at(m_pos) == QLatin1Char('}')) {
                ++m_pos;
                return result;
            }
            if (m_pos >= m_text.size())
                fail(QStringLiteral("\"%1\" does not end").arg(result->keyword));
            std::unique_ptr<Statement> child = m_error.isEmpty() ? statement(depth + 1) : nullptr;
            if (!child)
                return nullptr;
            child->parent = result.get();
            result->children.push_back(std::move(child));
        }
    }

    QString m_text;
    QString m_error;
    qsizetype m_pos = 0;
    int m_line = 1;
};

} // namespace

std::unique_ptr<Statement> parseStatements(const QString &text, QString *error) { return Parser(text).parse(error); }

} // namespace QtYangPrivate
