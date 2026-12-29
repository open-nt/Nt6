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
struct Node;
struct Schema;
} // namespace QtYangPrivate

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

class QYangNode {
public:
    enum Kind {
        Invalid,
        Root,
        Container,
        List,
        Leaf,
        LeafList,
        Choice,
        Case,
        AnyData,
        AnyXml,
        Rpc,
        Input,
        Output,
        Notification
    };
    enum ValueType {
        NoValue,
        Binary,
        Bits,
        Boolean,
        Decimal64,
        Empty,
        Enumeration,
        IdentityRef,
        InstanceIdentifier,
        Int8,
        Int16,
        Int32,
        Int64,
        Uint8,
        Uint16,
        Uint32,
        Uint64,
        LeafRef,
        String,
        Union
    };

    QYangNode() = default;

    bool isValid() const { return d != nullptr; }
    Kind kind() const;
    QString name() const;
    QString module() const;
    QString path() const;
    QString description() const;
    QString units() const;

    bool isConfig() const;
    bool isMandatory() const;
    bool isPresence() const;
    bool isConditional() const;
    bool isKey() const;
    QStringList keys() const;
    quint64 minimumElements() const;
    quint64 maximumElements() const;

    ValueType valueType() const;
    QStringList valueNames() const;
    QStringList defaultValues() const;
    QString minimum() const;
    QString maximum() const;
    int fractionDigits() const;

    QYangNode parent() const;
    QList<QYangNode> children() const;
    QList<QYangNode> dataChildren() const;

    friend bool operator==(const QYangNode &a, const QYangNode &b) { return a.d == b.d; }
    friend bool operator!=(const QYangNode &a, const QYangNode &b) { return a.d != b.d; }

private:
    friend class QYangContext;
    explicit QYangNode(const std::shared_ptr<const QtYangPrivate::Node> &node) : d(node) {}
    QYangNode sibling(const QtYangPrivate::Node *node) const;

    std::shared_ptr<const QtYangPrivate::Node> d;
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
    QYangNode node(const QString &path = QString()) const;
    QStringList identities(const QYangNode &node) const;
    QYangNode leafrefTarget(const QYangNode &node) const;

    QList<QYangError> validate(const QJsonObject &data, ValidationOptions options = FullData,
                               const QString &path = QString()) const;
    QByteArray toXml(const QJsonObject &data, const QString &path = QString(), QString *errorString = nullptr) const;
    QJsonObject fromXml(const QByteArray &xml, const QString &path = QString(), QString *errorString = nullptr) const;

private:
    std::unique_ptr<QtYangPrivate::Schema> d;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QYangContext::ValidationOptions)
