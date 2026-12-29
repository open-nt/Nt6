// MIT License - see LICENSE
#pragma once

#include <QtCore/qjsonobject.h>
#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtRestconf/qrestconfnamespace.h>

class QYangContext;

class QRestconfYangPatch {
public:
    explicit QRestconfYangPatch(const QString &patchId = QStringLiteral("patch")) : m_id(patchId) {}

    QString patchId() const { return m_id; }
    QString comment() const { return m_comment; }
    void setComment(const QString &comment) { m_comment = comment; }
    bool isEmpty() const { return m_edits.isEmpty(); }

    void create(const QString &target, const QJsonObject &value);
    void merge(const QString &target, const QJsonObject &value);
    void replace(const QString &target, const QJsonObject &value);
    void deleteResource(const QString &target);
    void remove(const QString &target);
    void insert(const QString &target, const QJsonObject &value, QtRestconf::Insert where,
                const QString &point = QString());
    void move(const QString &target, QtRestconf::Insert where, const QString &point = QString());

    QJsonObject toJson() const;
    QByteArray toXml(const QYangContext &schema, const QString &path = QString(), QString *errorString = nullptr) const;

private:
    void add(const char *operation, const QString &target, const QJsonObject &value);
    void place(QtRestconf::Insert where, const QString &point);

    struct Edit {
        QString operation;
        QString target;
        QString where;
        QString point;
        QJsonObject value;
    };
    QString m_id;
    QString m_comment;
    QList<Edit> m_edits;
};
