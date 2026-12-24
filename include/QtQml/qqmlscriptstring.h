// MIT License - see LICENSE
#pragma once

#include <QtCore/qmetatype.h>
#include <QtCore/qpointer.h>
#include <QtCore/qshareddata.h>
#include <QtCore/qstring.h>
#include <QtCore/qurl.h>
#include <QtQml/qtqmlglobal.h>

class QObject;
class QQmlContext;
class QQmlExpression;

class QQmlScriptString {
public:
    QQmlScriptString();
    QQmlScriptString(const QQmlScriptString &other);
    QQmlScriptString &operator=(const QQmlScriptString &other);
    ~QQmlScriptString();

    bool isEmpty() const;
    bool isUndefinedLiteral() const;
    bool isNullLiteral() const;
    QString stringLiteral() const;
    qreal numberLiteral(bool *ok) const;
    bool booleanLiteral(bool *ok) const;

    bool operator==(const QQmlScriptString &other) const;
    /*!
        Returns \c true if this script string and \a other are not the same expression of the same binding.
    */
    bool operator!=(const QQmlScriptString &other) const { return !(*this == other); }

private:
    friend class QtQmlPrivate::Creator;
    friend class QQmlExpression;
    struct Data : QSharedData {
        QString source;
        QPointer<QQmlContext> context;
        QPointer<QObject> scope;
        QUrl url;
        int line = 0;
        int column = 0;
    };
    QQmlScriptString(const QString &source, QQmlContext *context, QObject *scope, const QUrl &url, int line);
    QString trimmed() const;

    QSharedDataPointer<Data> d;
};

Q_DECLARE_METATYPE(QQmlScriptString)
