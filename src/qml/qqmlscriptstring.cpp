// MIT License - see LICENSE
#include <QtQml/qqmlscriptstring.h>

#include <QtCore/qregularexpression.h>
#include <QtQml/qqmlcontext.h>

#include "qjsruntime_p.h"

/*!
    \class QQmlScriptString
    \inmodule NtQml
    \since 4.7
    \brief The QQmlScriptString class holds the text of a QML binding that is not evaluated.

    A C++ property of type QQmlScriptString takes the expression written for it in a document as it is, with the
    context and the object it was written in, instead of its value. The object can evaluate it later, as often as it
    needs, with a QQmlExpression:

    \code
    class Rule : public QObject {
        Q_OBJECT
        Q_PROPERTY(QQmlScriptString when READ when WRITE setWhen)
    public:
        QQmlScriptString when() const { return m_when; }
        void setWhen(const QQmlScriptString &when) { m_when = when; }
        bool holds() { return QQmlExpression(m_when).evaluate().toBool(); }
    private:
        QQmlScriptString m_when;
    };
    \endcode

    \badcode
    Rule { when: input.text.length > 3 }
    \endcode

    The literal functions tell whether the text is a plain literal, so that it can be used without evaluating.

    \differences
    The script keeps the text of the expression and evaluates it again from that text; a script string of an
    object made by a type written in QML evaluates in the scope that the object has in its own document.
    \enddifferences

    \sa QQmlExpression
*/

/*!
    Constructs an empty script string.
*/
QQmlScriptString::QQmlScriptString() : d(new Data) {}

/*!
    Constructs a copy of \a other.
*/
QQmlScriptString::QQmlScriptString(const QQmlScriptString &other) = default;

/*!
    Makes this script string a copy of \a other and returns a reference to it.
*/
QQmlScriptString &QQmlScriptString::operator=(const QQmlScriptString &other) = default;

/*!
    Destroys the script string.
*/
QQmlScriptString::~QQmlScriptString() = default;

QQmlScriptString::QQmlScriptString(const QString &source, QQmlContext *context, QObject *scope, const QUrl &url,
                                   int line)
    : d(new Data) {
    d->source = source;
    d->context = context;
    d->scope = scope;
    d->url = url;
    d->line = line;
}

QString QQmlScriptString::trimmed() const {
    QString s = d->source.trimmed();
    while (s.endsWith(u';'))
        s = s.chopped(1).trimmed();
    return s;
}

/*!
    Returns \c true if the script string has no text.
*/
bool QQmlScriptString::isEmpty() const { return d->source.trimmed().isEmpty(); }

/*!
    Returns \c true if the text is the literal \c undefined.
*/
bool QQmlScriptString::isUndefinedLiteral() const { return trimmed() == QLatin1String("undefined"); }

/*!
    Returns \c true if the text is the literal \c null.
*/
bool QQmlScriptString::isNullLiteral() const { return trimmed() == QLatin1String("null"); }

/*!
    Returns the string that the text is if it is a string literal, with its escapes resolved, or an empty string
    otherwise.
*/
QString QQmlScriptString::stringLiteral() const {
    const QString s = trimmed();
    if (s.size() < 2 || (s.front() != u'"' && s.front() != u'\'') || s.back() != s.front())
        return QString();
    const QChar quote = s.front();
    QString out;
    for (qsizetype i = 1; i < s.size() - 1; ++i) {
        const QChar c = s.at(i);
        if (c == quote)
            return QString(); // two literals, or an expression with strings
        if (c != u'\\') {
            out += c;
            continue;
        }
        if (++i >= s.size() - 1)
            return QString();
        const QChar e = s.at(i);
        switch (e.unicode()) {
        case 'n':
            out += u'\n';
            break;
        case 't':
            out += u'\t';
            break;
        case 'r':
            out += u'\r';
            break;
        case 'b':
            out += u'\b';
            break;
        case 'f':
            out += u'\f';
            break;
        case 'v':
            out += u'\v';
            break;
        case '0':
            out += QChar(0);
            break;
        case 'x':
        case 'u': {
            const qsizetype digits = e == u'x' ? 2 : 4;
            bool ok = false;
            const uint code = s.mid(i + 1, digits).toUInt(&ok, 16);
            if (!ok || i + digits >= s.size() - 1)
                return QString();
            out += QChar(static_cast<char16_t>(code));
            i += digits;
            break;
        }
        default:
            out += e;
            break;
        }
    }
    return out;
}

/*!
    Returns the number that the text is if it is a number literal, and sets \a ok to \c true; otherwise returns 0
    and sets \a ok to \c false. \a ok may be \c nullptr.
*/
qreal QQmlScriptString::numberLiteral(bool *ok) const {
    static const QRegularExpression number(
        QStringLiteral("^-?(?:0[xX][0-9a-fA-F]+|(?:[0-9]+\\.?[0-9]*|\\.[0-9]+)(?:[eE][+-]?[0-9]+)?)$"));
    const QString s = trimmed();
    const bool matches = number.match(s).hasMatch();
    if (ok)
        *ok = matches;
    if (!matches)
        return 0;
    if (s.startsWith(u'-'))
        return -QtJSPrivate::Runtime::stringToNumber(s.mid(1));
    return QtJSPrivate::Runtime::stringToNumber(s);
}

/*!
    Returns the boolean that the text is if it is \c true or \c false, and sets \a ok to \c true; otherwise
    returns \c false and sets \a ok to \c false. \a ok may be \c nullptr.
*/
bool QQmlScriptString::booleanLiteral(bool *ok) const {
    const QString s = trimmed();
    const bool isTrue = s == QLatin1String("true");
    const bool isFalse = s == QLatin1String("false");
    if (ok)
        *ok = isTrue || isFalse;
    return isTrue;
}

/*!
    Returns \c true if this script string and \a other hold the same expression of the same binding: the same
    text, written for the same object in the same context.
*/
bool QQmlScriptString::operator==(const QQmlScriptString &other) const {
    if (d.constData() == other.d.constData())
        return true;
    return d->source == other.d->source && d->context == other.d->context && d->scope == other.d->scope &&
           d->url == other.d->url && d->line == other.d->line;
}
