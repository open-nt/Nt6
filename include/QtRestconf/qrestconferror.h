// MIT License - see LICENSE
#pragma once

#include <QtCore/qjsonobject.h>
#include <QtCore/qstring.h>

class QRestconfError {
public:
    QRestconfError() = default;
    explicit QRestconfError(const QJsonObject &error);

    QString type() const { return m_type; }
    QString tag() const { return m_tag; }
    QString appTag() const { return m_appTag; }
    QString path() const { return m_path; }
    QString message() const { return m_message; }
    QJsonObject info() const { return m_info; }

private:
    QString m_type;
    QString m_tag;
    QString m_appTag;
    QString m_path;
    QString m_message;
    QJsonObject m_info;
};
