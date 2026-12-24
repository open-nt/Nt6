// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qstring.h>
#include <QtCore/qvariant.h>
#include <QtQml/qqmlerror.h>
#include <QtQml/qqmlscriptstring.h>

class QQmlContext;
class QQmlEngine;

class QQmlExpression : public QObject {
    Q_OBJECT
public:
    QQmlExpression();
    QQmlExpression(QQmlContext *ctxt, QObject *scope, const QString &expression, QObject *parent = nullptr);
    explicit QQmlExpression(const QQmlScriptString &script, QQmlContext *ctxt = nullptr, QObject *scope = nullptr,
                            QObject *parent = nullptr);
    ~QQmlExpression() override;

    QQmlEngine *engine() const;
    QQmlContext *context() const;

    QString expression() const;
    void setExpression(const QString &expression);

    bool notifyOnValueChanged() const;
    void setNotifyOnValueChanged(bool notify);

    QString sourceFile() const;
    int lineNumber() const;
    int columnNumber() const;
    void setSourceLocation(const QString &fileName, int line, int column = 0);

    QObject *scopeObject() const;

    bool hasError() const;
    void clearError();
    QQmlError error() const;

    QVariant evaluate(bool *valueIsUndefined = nullptr);

signals:
    /*!
        This signal is emitted when a value that the expression read changes, while notifyOnValueChanged() is
        \c true. Call evaluate() for the new value.
    */
    void valueChanged() { emitSignal(&QQmlExpression::valueChanged); }

private:
    void forget();
    bool compile();

    QPointer<QQmlEngine> m_engine;
    QPointer<QQmlContext> m_context;
    QPointer<QObject> m_scope;
    QString m_expression;
    QString m_file;
    int m_line = 1;
    int m_column = 0;
    bool m_notify = false;
    bool m_compiled = false;
    bool m_undefined = true;
    bool m_evaluating = false;
    QVariant m_value;
    QQmlError m_error;
};
