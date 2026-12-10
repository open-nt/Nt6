// MIT License - see LICENSE
#pragma once

#include <QtCore/qhash.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qvariant.h>

#include <memory>

namespace QInstaller {

class ComponentPrivate;
class Operation;
class PackageManagerCore;

class Component : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString name READ name)
    Q_PROPERTY(QString displayName READ displayName)
    Q_PROPERTY(bool selected READ isSelected NOTIFY selectedChanged)
    Q_PROPERTY(bool installed READ isInstalled)
    Q_PROPERTY(bool enabled READ isEnabled WRITE setEnabled)
    Q_PROPERTY(bool default READ isDefault)

public:
    explicit Component(PackageManagerCore *core);
    ~Component() override;

    QString name() const;
    QString displayName() const;
    PackageManagerCore *packageManagerCore() const;

    Q_INVOKABLE QString value(const QString &key, const QString &defaultValue = QString()) const;
    Q_INVOKABLE void setValue(const QString &key, const QString &value);
    QHash<QString, QString> variables() const;

    Component *parentComponent() const;
    QList<Component *> childComponents() const;

    Q_INVOKABLE QStringList dependencies() const;
    Q_INVOKABLE QStringList autoDependencies() const;
    Q_INVOKABLE QStringList archives() const;
    QHash<QString, QVariantMap> licenses() const;

    Q_INVOKABLE bool isVirtual() const;
    Q_INVOKABLE bool isDefault() const;
    Q_INVOKABLE bool isInstalled() const;
    Q_INVOKABLE bool isSelected() const;
    Q_INVOKABLE bool isCheckable() const;
    Q_INVOKABLE bool isEnabled() const;
    Q_INVOKABLE void setEnabled(bool enabled);
    Q_INVOKABLE bool forcedInstallation() const;
    Q_INVOKABLE bool isEssential() const;
    Q_INVOKABLE bool isAutoDependOn(const QStringList &componentsToInstall) const;
    Q_INVOKABLE bool installationRequested() const;
    Q_INVOKABLE bool uninstallationRequested() const;

    Q_INVOKABLE bool addOperation(const QString &operation, const QStringList &parameters);
    Q_INVOKABLE bool addOperation(const QString &operation, const QString &parameter1 = QString(),
                                  const QString &parameter2 = QString(), const QString &parameter3 = QString(),
                                  const QString &parameter4 = QString(), const QString &parameter5 = QString(),
                                  const QString &parameter6 = QString(), const QString &parameter7 = QString(),
                                  const QString &parameter8 = QString(), const QString &parameter9 = QString(),
                                  const QString &parameter10 = QString());
    Q_INVOKABLE bool addElevatedOperation(const QString &operation, const QStringList &parameters);
    Q_INVOKABLE bool addElevatedOperation(const QString &operation, const QString &parameter1 = QString(),
                                          const QString &parameter2 = QString(), const QString &parameter3 = QString(),
                                          const QString &parameter4 = QString(), const QString &parameter5 = QString(),
                                          const QString &parameter6 = QString(), const QString &parameter7 = QString(),
                                          const QString &parameter8 = QString(), const QString &parameter9 = QString(),
                                          const QString &parameter10 = QString());
    void addOperation(Operation *operation);
    QList<Operation *> operations() const;
    bool operationsCreated() const;

    Q_INVOKABLE virtual void createOperations();
    Q_INVOKABLE virtual void createOperationsForArchive(const QString &archive);
    Q_INVOKABLE void registerPathForUninstallation(const QString &path, bool wipe = false);

Q_SIGNALS:
    void loaded();
    void valueChanged(const QString &key, const QString &value);
    void selectedChanged(bool selected);

private:
    friend class ComponentPrivate;
    friend class PackageManagerCore;
    friend class PackageManagerCorePrivate;
    std::unique_ptr<ComponentPrivate> d;
};

} // namespace QInstaller
