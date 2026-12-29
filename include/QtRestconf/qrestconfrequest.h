// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtRestconf/qrestconfnamespace.h>

class QRestconfRequest {
public:
    QRestconfRequest() = default;
    QRestconfRequest(const QString &path) : m_path(path) {}

    static QString listEntry(const QString &list, const QStringList &keys);

    QString path() const { return m_path; }
    void setPath(const QString &path) { m_path = path; }

    QString datastore() const { return m_datastore; }
    void setDatastore(const QString &datastore) { m_datastore = datastore; }

    QtRestconf::Content content() const { return m_content; }
    void setContent(QtRestconf::Content content) { m_content = content; }
    int depth() const { return m_depth; }
    void setDepth(int depth);
    QString fields() const { return m_fields; }
    void setFields(const QString &fields) { m_fields = fields; }
    QtRestconf::WithDefaults withDefaults() const { return m_withDefaults; }
    void setWithDefaults(QtRestconf::WithDefaults mode) { m_withDefaults = mode; }

    QtRestconf::Insert insert() const { return m_insert; }
    QString insertPoint() const { return m_insertPoint; }
    void setInsert(QtRestconf::Insert insert, const QString &point = QString());

    QByteArray ifMatch() const { return m_ifMatch; }
    void setIfMatch(const QByteArray &entityTag) { m_ifMatch = entityTag; }
    QByteArray ifNoneMatch() const { return m_ifNoneMatch; }
    void setIfNoneMatch(const QByteArray &entityTag) { m_ifNoneMatch = entityTag; }

private:
    QString m_path;
    QString m_datastore;
    QString m_fields;
    QString m_insertPoint;
    QByteArray m_ifMatch;
    QByteArray m_ifNoneMatch;
    QtRestconf::Content m_content = QtRestconf::Content::All;
    QtRestconf::WithDefaults m_withDefaults = QtRestconf::WithDefaults::ServerDefault;
    QtRestconf::Insert m_insert = QtRestconf::Insert::Last;
    int m_depth = 0;
};
