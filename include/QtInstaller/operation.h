// MIT License - see LICENSE
#pragma once

#include <QtCore/qhash.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qvariant.h>

#include <functional>

namespace QInstaller {

class PackageManagerCore;

class Operation {
public:
    enum Error { NoError = 0, InvalidArguments = 1, UserDefinedError = 128 };
    enum OperationType { Backup, Perform, Undo };

    explicit Operation(PackageManagerCore *core = nullptr);
    virtual ~Operation();
    Operation(const Operation &) = delete;
    Operation &operator=(const Operation &) = delete;

    QString name() const { return m_name; }
    QStringList arguments() const { return m_arguments; }
    void setArguments(const QStringList &arguments) { m_arguments = arguments; }
    QString argumentKeyValue(const QString &key, const QString &defaultValue = QString()) const;

    virtual void backup();
    virtual bool performOperation() = 0;
    virtual bool undoOperation() = 0;
    virtual bool testOperation();

    int error() const { return m_error; }
    QString errorString() const { return m_errorString; }

    bool hasValue(const QString &name) const { return m_values.contains(name); }
    QVariant value(const QString &name) const { return m_values.value(name); }
    void setValue(const QString &name, const QVariant &value) { m_values.insert(name, value); }
    void clearValue(const QString &name) { m_values.remove(name); }
    QHash<QString, QVariant> values() const { return m_values; }

    PackageManagerCore *packageManager() const { return m_core; }

    static Operation *create(const QString &name, PackageManagerCore *core);
    static QStringList registeredOperations();
    static void registerOperation(const QString &name, const std::function<Operation *(PackageManagerCore *)> &factory);
    template <typename T> static void registerOperation(const QString &name) {
        registerOperation(name, [](PackageManagerCore *core) -> Operation * { return new T(core); });
    }

protected:
    void setName(const QString &name) { m_name = name; }
    void setError(int error, const QString &errorString = QString());
    bool checkArgumentCount(int minimum, int maximum, const QString &syntax = QString());

private:
    PackageManagerCore *m_core;
    QString m_name;
    QStringList m_arguments;
    QHash<QString, QVariant> m_values;
    QString m_errorString;
    int m_error = NoError;
};

} // namespace QInstaller
