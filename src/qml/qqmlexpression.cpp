// MIT License - see LICENSE
#include <QtQml/qqmlcontext.h>
#include <QtQml/qqmlengine.h>
#include <QtQml/qqmlexpression.h>

#include "qqmlengine_p.h"

using QtJSPrivate::Throw;
using QtQmlPrivate::EngineData;
using QtQmlPrivate::Function;
using QtQmlPrivate::Value;

/*!
    \class QQmlExpression
    \inmodule NtQml
    \since 4.7
    \brief The QQmlExpression class evaluates a JavaScript expression in a QML context from C++.

    An expression looks names up as a binding of the scope object does: the scope object's properties, then
    the ids, context properties and context object of its context and of the contexts above it.

    \code
    QQmlExpression expression(engine.rootContext(), item, QStringLiteral("width * 2 + offset"));
    const int value = expression.evaluate().toInt();
    if (expression.hasError())
        qWarning() << expression.error();
    \endcode

    With setNotifyOnValueChanged(), the expression watches what its last evaluation read, as a binding does, and
    emits valueChanged() when any of it changes. An expression can also be made from a QQmlScriptString, the
    unevaluated binding that a property of that type was given in a document.

    \differences
    The expression is a JavaScript expression, or a function body that returns its value. While
    notifyOnValueChanged() is \c true, the expression runs again when what it read changes, before valueChanged()
    is emitted; evaluate() then runs it once more. columnNumber() is kept but not used in error positions.
    \enddifferences

    \sa QQmlScriptString, QQmlContext
*/

/*!
    Constructs an empty expression, which has no context and evaluates to nothing.
*/
QQmlExpression::QQmlExpression() = default;

/*!
    Constructs an expression of \a expression with the parent \a parent, which looks names up in the scope object
    \a scope and the context \a ctxt.
*/
QQmlExpression::QQmlExpression(QQmlContext *ctxt, QObject *scope, const QString &expression, QObject *parent)
    : QObject(parent), m_engine(ctxt ? ctxt->engine() : nullptr), m_context(ctxt), m_scope(scope),
      m_expression(expression) {}

/*!
    Constructs an expression of the binding \a script with the parent \a parent. The expression looks names up in
    \a scope and \a ctxt, or, where they are \c nullptr, in the object and the context that the script was written
    for. The source location is the script's.
*/
QQmlExpression::QQmlExpression(const QQmlScriptString &script, QQmlContext *ctxt, QObject *scope, QObject *parent)
    : QObject(parent), m_context(ctxt ? ctxt : script.d->context.data()),
      m_scope(scope ? scope : script.d->scope.data()), m_expression(script.d->source), m_file(script.d->url.toString()),
      m_line(script.d->line > 0 ? script.d->line : 1) {
    m_engine = m_context ? m_context->engine() : nullptr;
}

/*!
    Destroys the expression.
*/
QQmlExpression::~QQmlExpression() { forget(); }

void QQmlExpression::forget() {
    if (EngineData *d = EngineData::live(m_engine.data()))
        d->removeWatcher(this);
    m_compiled = false;
}

/*!
    Returns the engine of the expression's context, or \c nullptr if it has none.
*/
QQmlEngine *QQmlExpression::engine() const { return m_engine.data(); }

/*!
    Returns the context of the expression, or \c nullptr if it has none or it was destroyed.
*/
QQmlContext *QQmlExpression::context() const { return m_context.data(); }

/*!
    Returns the text of the expression.
*/
QString QQmlExpression::expression() const { return m_expression; }

/*!
    Sets the text of the expression to \a expression. It is compiled again on the next evaluate().
*/
void QQmlExpression::setExpression(const QString &expression) {
    forget();
    m_expression = expression;
}

/*!
    Returns \c true if the expression emits valueChanged() when what it read changes. The default is \c false.
*/
bool QQmlExpression::notifyOnValueChanged() const { return m_notify; }

/*!
    Sets whether the expression watches what its evaluations read, and emits valueChanged() when it changes, to
    \a notify. The watching starts with the next evaluate().
*/
void QQmlExpression::setNotifyOnValueChanged(bool notify) {
    if (m_notify == notify)
        return;
    m_notify = notify;
    if (!notify)
        forget();
}

/*!
    Returns the file name given with setSourceLocation(), or the URL of the document of a script string; it is
    used in error messages.
*/
QString QQmlExpression::sourceFile() const { return m_file; }

/*!
    Returns the line number of the expression in sourceFile().
*/
int QQmlExpression::lineNumber() const { return m_line; }

/*!
    Returns the column number of the expression in sourceFile().
*/
int QQmlExpression::columnNumber() const { return m_column; }

/*!
    Sets the source location of the expression, for error messages, to the line \a line and column \a column of
    \a fileName.
*/
void QQmlExpression::setSourceLocation(const QString &fileName, int line, int column) {
    forget();
    m_file = fileName;
    m_line = line;
    m_column = column;
}

/*!
    Returns the scope object of the expression, or \c nullptr.
*/
QObject *QQmlExpression::scopeObject() const { return m_scope.data(); }

/*!
    Returns \c true if the last evaluation failed, until clearError().
*/
bool QQmlExpression::hasError() const { return m_error.isValid(); }

/*!
    Forgets the error of the last evaluation.
*/
void QQmlExpression::clearError() { m_error = QQmlError(); }

/*!
    Returns the error of the last evaluation, or an invalid error if it succeeded.
*/
QQmlError QQmlExpression::error() const { return m_error; }

namespace {

QQmlError errorFrom(EngineData *d, const Value &thrown, const QString &file, int line) {
    QQmlError error;
    error.setUrl(QUrl(file));
    error.setLine(line);
    try {
        QString message = d->rt->toString(thrown);
        if (thrown.isObject()) {
            const Value m = d->rt->getFromObject(thrown.asObject(), QStringLiteral("message"), thrown);
            if (m.isString())
                message = m.asString();
            const Value l = d->rt->getFromObject(thrown.asObject(), QStringLiteral("lineNumber"), thrown);
            if (l.isNumber() && l.asNumber() > 0)
                error.setLine(static_cast<int>(l.asNumber()));
        }
        error.setDescription(message);
    } catch (const Throw &) {
        error.setDescription(QStringLiteral("an error that cannot be shown"));
    }
    return error;
}

} // namespace

bool QQmlExpression::compile() {
    EngineData *d = EngineData::live(m_engine.data());
    if (!d)
        return false;
    if (m_compiled && d->hasWatcher(this))
        return true;
    QtQmlPrivate::Env *scope = d->expressionScope(m_context.data(), m_scope.data());
    // A function that returns the expression; a body of statements, if the text is not one expression.
    Value fn;
    try {
        fn = d->rt->evaluate(QStringLiteral("(function() { return (") + m_expression + QStringLiteral("\n); })"),
                             m_file, m_line, scope);
    } catch (const Throw &) {
        try {
            fn = d->rt->evaluate(QStringLiteral("(function() {") + m_expression + QStringLiteral("\n})"), m_file,
                                 m_line, scope);
        } catch (const Throw &t) {
            m_error = errorFrom(d, t.value, m_file, m_line);
            return false;
        }
    }
    Function *function = fn.asFunction();
    if (!function)
        return false;
    const Value self = m_scope ? d->rt->wrapQObject(m_scope.data()) : Value();
    const QString location = QStringLiteral("%1:%2").arg(m_file).arg(m_line);
    d->setWatcher(
        this, function, self, location,
        [this, d](const Value &v) {
            m_undefined = v.isUndefined();
            m_value = d->rt->toVariant(v);
            if (!m_evaluating)
                emit valueChanged();
        },
        [this, d](const Value &error) {
            m_error = errorFrom(d, error, m_file, m_line);
            m_undefined = true;
            m_value = QVariant();
            if (!m_evaluating)
                emit valueChanged();
        });
    m_compiled = true;
    return true;
}

/*!
    Evaluates the expression and returns its value. If \a valueIsUndefined is not \c nullptr, it is set to
    \c true when the value is \c undefined, including when the evaluation fails. A failure is reported by
    hasError() and error().
*/
QVariant QQmlExpression::evaluate(bool *valueIsUndefined) {
    m_error = QQmlError();
    m_value = QVariant();
    m_undefined = true;
    EngineData *d = EngineData::live(m_engine.data());
    if (!d || !m_context) {
        m_error.setUrl(QUrl(m_file));
        m_error.setLine(m_line);
        m_error.setDescription(QStringLiteral("the expression has no context, or its engine was destroyed"));
    } else if (compile()) {
        m_evaluating = true;
        d->runWatcher(this, m_notify);
        m_evaluating = false;
    }
    if (valueIsUndefined)
        *valueIsUndefined = m_undefined;
    return m_value;
}

#include "moc_qqmlexpression.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
