// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qflags.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>

#include <memory>

namespace QtYangPrivate {
struct Schema;
}

class QYangError {
public:
    QYangError() = default;
    QYangError(const QString &path, const QString &message) : m_path(path), m_message(message) {}

    QString path() const { return m_path; }
    QString message() const { return m_message; }
    QString toString() const;

private:
    QString m_path;
    QString m_message;
};

class QYangContext {
public:
    enum ValidationOption { FullData = 0x0, PartialData = 0x1, ConfigOnly = 0x2 };
    Q_DECLARE_FLAGS(ValidationOptions, ValidationOption)

    QYangContext();
    ~QYangContext();
    QYangContext(const QYangContext &) = delete;
    QYangContext &operator=(const QYangContext &) = delete;

    QStringList searchPaths() const;
    void addSearchPath(const QString &directory);
    void setFeatures(const QString &module, const QStringList &features);

    bool loadModule(const QString &name, const QString &revision = QString());
    bool addModule(const QByteArray &yang);
    bool resolve() const;
    QString errorString() const;

    QStringList modules() const;
    QStringList missingModules() const;
    QString revision(const QString &module) const;
    QString namespaceUri(const QString &module) const;
    bool contains(const QString &path) const;

    QList<QYangError> validate(const QJsonObject &data, ValidationOptions options = FullData,
                               const QString &path = QString()) const;
    QByteArray toXml(const QJsonObject &data, const QString &path = QString(), QString *errorString = nullptr) const;
    QJsonObject fromXml(const QByteArray &xml, const QString &path = QString(), QString *errorString = nullptr) const;

private:
    std::unique_ptr<QtYangPrivate::Schema> d;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QYangContext::ValidationOptions)
