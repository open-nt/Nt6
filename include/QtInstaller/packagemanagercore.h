// MIT License - see LICENSE
#pragma once

#include <QtCore/qflags.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>

#include <QtInstaller/settings.h>

#include <memory>

namespace QInstaller {

class Component;
class PackageManagerCorePrivate;

class PackageManagerCore : public QObject {
    Q_OBJECT
    Q_PROPERTY(int status READ status NOTIFY statusChanged)

public:
    enum Status {
        Success = 0,
        Failure = 1,
        Running,
        Canceled,
        Unfinished,
        ForceUpdate,
        EssentialUpdated,
        NoPackagesFound
    };
    Q_ENUM(Status)

    enum WizardPage {
        Introduction = 0x1000,
        TargetDirectory = 0x2000,
        ComponentSelection = 0x3000,
        LicenseCheck = 0x4000,
        StartMenuSelection = 0x5000,
        ReadyForInstallation = 0x6000,
        PerformInstallation = 0x7000,
        InstallationFinished = 0x8000,
        End = 0xffff
    };
    Q_ENUM(WizardPage)

    enum ComponentType { Root = 0x1, Descendants = 0x2, All = Root | Descendants };
    Q_DECLARE_FLAGS(ComponentTypes, ComponentType)

    explicit PackageManagerCore(QObject *parent = nullptr);
    ~PackageManagerCore() override;

    bool load(const QString &binaryPath = QString());

    Q_INVOKABLE bool isInstaller() const;
    Q_INVOKABLE bool isOfflineOnly() const;
    Q_INVOKABLE bool isUninstaller() const;
    Q_INVOKABLE bool isPackageManager() const;
    Q_INVOKABLE bool isUpdater() const;
    Q_INVOKABLE bool isMaintainer() const;
    Q_INVOKABLE void setUninstaller();
    Q_INVOKABLE void setPackageManager();

    Settings &settings() const;

    Q_INVOKABLE QString value(const QString &key, const QString &defaultValue = QString()) const;
    Q_INVOKABLE void setValue(const QString &key, const QString &value);
    Q_INVOKABLE bool containsValue(const QString &key) const;
    QString replaceVariables(const QString &text) const;
    QStringList replaceVariables(const QStringList &texts) const;

    QList<Component *> components(ComponentTypes mask = All) const;
    Q_INVOKABLE QInstaller::Component *componentByName(const QString &name) const;
    Q_INVOKABLE void selectComponent(const QString &name);
    Q_INVOKABLE void deselectComponent(const QString &name);

    bool calculateComponentsToInstall();
    QList<Component *> orderedComponentsToInstall() const;
    bool calculateComponentsToUninstall();
    QList<Component *> componentsToUninstall() const;

    bool runInstaller();
    bool runUninstaller();
    bool runPackageUpdater();

    Status installSelectedComponentsSilently(const QStringList &components);
    Status installDefaultComponentsSilently();
    Status uninstallComponentsSilently(const QStringList &components);
    Status removeInstallationSilently();
    void listAvailablePackages(const QString &regexp = QString());
    void listInstalledPackages(const QString &regexp = QString());

    Q_INVOKABLE void setAutoAcceptLicenses();
    bool autoAcceptLicenses() const;
    Q_INVOKABLE void setAutoConfirmCommand();
    void setPurge(bool purge);
    Q_INVOKABLE void setCanceled();

    Q_INVOKABLE QString targetDir() const;
    Q_INVOKABLE QString maintenanceToolName() const;
    Q_INVOKABLE bool fileExists(const QString &filePath) const;
    Q_INVOKABLE QString environmentVariable(const QString &name) const;

    Status status() const;
    Q_INVOKABLE QString error() const;

    static int compareVersions(const QString &left, const QString &right);
    static bool versionMatches(const QString &version, const QString &requirement);

Q_SIGNALS:
    void statusChanged(QInstaller::PackageManagerCore::Status status);
    void installationStarted();
    void installationFinished();
    void uninstallationStarted();
    void uninstallationFinished();
    void installationInterrupted();
    void componentAdded(QInstaller::Component *component);
    void valueChanged(const QString &key, const QString &value);
    void titleMessageChanged(const QString &title);
    void detailTextChanged(const QString &text);

private:
    friend class Component;
    friend class ComponentPrivate;
    friend class PackageManagerCorePrivate;
    std::unique_ptr<PackageManagerCorePrivate> d;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(PackageManagerCore::ComponentTypes)

} // namespace QInstaller
