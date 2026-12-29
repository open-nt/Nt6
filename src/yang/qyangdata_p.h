// MIT License - see LICENSE
#pragma once

#include "qyangschema_p.h"

#include <QtCore/qjsonarray.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qjsonvalue.h>
#include <QtCore/qmap.h>
#include <QtYang/qyangcontext.h>

namespace QtYangPrivate {

// Walks instance data in JSON (RFC 7951) along the schema: checks it, and writes it as XML if asked to.
class JsonWalker {
public:
    JsonWalker(const Schema &schema, QYangContext::ValidationOptions options, QString *xml)
        : m_schema(schema), m_options(options), m_xml(xml) {}
    void walk(const Node *parent, const QJsonObject &object, const QString &path);
    QList<QYangError> errors;

private:
    struct Member {
        const Node *node;
        QString key;
        QJsonValue value;
    };
    void fail(const QString &path, const QString &message) { errors.append(QYangError(path, message)); }
    bool partial() const { return m_options.testFlag(QYangContext::PartialData); }
    void walkMembers(const Node *parent, const QJsonObject &object, const QString &path, const QString &outer,
                     bool whole = false);
    void walkMember(const Member &member, const QJsonValue &annotations, const QString &path, const QString &outer);
    void walkEntries(const Node *list, const QJsonArray &entries, const QString &path, const QString &outer);
    void walkScalar(const Node *node, const QJsonValue &value, const QJsonValue &annotation, const QString &path,
                    const QString &outer);
    void checkRequired(const Node *parent, const QList<Member> &members, const QString &path);
    void open(const Node *node, const QString &outer, const QString &attributes);
    void close(const Node *node);
    QString attributes(const QJsonValue &annotation, const QString &path);

    const Schema &m_schema;
    QYangContext::ValidationOptions m_options;
    QString *m_xml;
};

struct Element {
    QString name;
    QString namespaceUri;
    QMap<QString, QString> prefixes;                                   // the namespaces in scope
    QList<std::pair<std::pair<QString, QString>, QString>> attributes; // ((namespace, name), value)
    QString text;
    std::vector<Element> children;
};

// Parses XML with any number of top elements.
bool parseElements(const QByteArray &xml, std::vector<Element> *elements, QString *error);

class XmlWalker {
public:
    explicit XmlWalker(const Schema &schema) : m_schema(schema) {}
    // Returns the members for `elements`, whose names are qualified when they are not of the module `outer`.
    QJsonObject walkAnyData(const std::vector<Element> &elements, const QString &path);
    // Every value is a string, and what is there once is no list: `outer` is the namespace around the elements.
    QJsonObject untyped(const std::vector<Element> &elements, const QString &outer) const;
    QJsonObject walk(const Node *parent, const std::vector<Element> &elements, const QString &path,
                     const QString &outer);
    QString error;

private:
    void fail(const QString &path, const QString &message);
    QJsonObject annotations(const Element &element) const;

    const Schema &m_schema;
};

} // namespace QtYangPrivate
