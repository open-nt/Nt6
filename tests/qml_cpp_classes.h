// MIT License - see LICENSE
//
// C++ types for the tests of the QML classes for C++: a shelf with typed and untyped list properties, a rule
// with a script string, and a property map that refuses negative numbers.
#pragma once

#include <QtCore/qobject.h>
#include <QtQml/qqml.h>
#include <QtQml/qqmllist.h>
#include <QtQml/qqmlpropertymap.h>
#include <QtQml/qqmlscriptstring.h>

class Book : public QObject {
    Q_OBJECT
public:
    explicit Book(QObject *parent = nullptr) : QObject(parent) {}
};

class Shelf : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQmlListProperty<Book> books READ books)
    Q_PROPERTY(QQmlListProperty<QObject> things READ things)
    Q_PROPERTY(int count READ count)
public:
    explicit Shelf(QObject *parent = nullptr) : QObject(parent) {}
    QQmlListProperty<Book> books() { return QQmlListProperty<Book>(this, &m_books); }
    // A list with only append, count, at and clear: replace and removeLast are rebuilt from them.
    QQmlListProperty<QObject> things() {
        return QQmlListProperty<QObject>(
            this, &m_things, [](QQmlListProperty<QObject> *p, QObject *o) { list(p)->append(o); },
            [](QQmlListProperty<QObject> *p) { return list(p)->size(); },
            [](QQmlListProperty<QObject> *p, qsizetype i) { return list(p)->at(i); },
            [](QQmlListProperty<QObject> *p) { list(p)->clear(); });
    }
    int count() const { return 0; }
    QList<Book *> m_books;
    QList<QObject *> m_things;

private:
    static QList<QObject *> *list(QQmlListProperty<QObject> *p) { return static_cast<QList<QObject *> *>(p->data); }
};

class Rule : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQmlScriptString when READ when WRITE setWhen)
    Q_PROPERTY(int limit READ limit WRITE setLimit NOTIFY limitChanged)
public:
    explicit Rule(QObject *parent = nullptr) : QObject(parent) {}
    QQmlScriptString when() const { return m_when; }
    void setWhen(const QQmlScriptString &when) { m_when = when; }
    int limit() const { return m_limit; }
    void setLimit(int limit) {
        if (limit == m_limit)
            return;
        m_limit = limit;
        emit limitChanged();
    }
signals:
    void limitChanged() { emitSignal(&Rule::limitChanged); }

private:
    QQmlScriptString m_when;
    int m_limit = 0;
};

class PositiveMap : public QQmlPropertyMap {
    Q_OBJECT
public:
    explicit PositiveMap(QObject *parent = nullptr) : QQmlPropertyMap(this, parent) {}

protected:
    QVariant updateValue(const QString &key, const QVariant &input) override {
        if (input.toDouble() < 0)
            return value(key);
        return input;
    }
};
