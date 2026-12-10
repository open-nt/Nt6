// MIT License - see LICENSE
#pragma once

#include "archive_p.h"
#include "binarycontent_p.h"
#include "packageinfo_p.h"

#include <QtInstaller/component.h>
#include <QtInstaller/operation.h>
#include <QtInstaller/packagemanagercore.h>

#include <QtCore/qhash.h>
#include <QtCore/qlist.h>
#include <QtCore/qtemporarydir.h>
#include <QtCore/qvariant.h>

#include <memory>

namespace QInstaller {

// Registers the operations of Nt Installer. Called before the first operation is made.
void registerBuiltinOperations();

// One <Package> of components.xml.
struct InstalledPackage {
    QString name;
    QString title;
    QString description;
    QString version;
    QString installDate;
    QString lastUpdateDate;
    QString dependencies;
    QString autoDependOn;
    QString size;
    bool isVirtual = false;
    bool checkable = true;
    bool forcedInstallation = false;
};

// One operation that was performed, as maintenancetool.dat keeps it.
struct LoggedOperation {
    QString component;
    QString name;
    QStringList arguments;
    QHash<QString, QVariant> values;
};

class ComponentPrivate {
public:
    struct PathToRemove {
        QString path;
        bool wipe = false;
    };

    PackageManagerCore *core = nullptr;
    PackageInfo info;
    Component *parent = nullptr;
    QList<Component *> children;
    QList<Operation *> operations; // owned
    QList<PathToRemove> pathsToRemove;
    bool selected = false;
    bool installed = false;
    bool enabled = true;
    bool operationsCreated = false;

    static ComponentPrivate *get(Component *component) { return component->d.get(); }
};

class PackageManagerCorePrivate {
public:
    enum Mode { Installer, Uninstaller, PackageManager, Updater };

    explicit PackageManagerCorePrivate(PackageManagerCore *core) : q(core) {}

    static PackageManagerCorePrivate *get(PackageManagerCore *core) { return core->d.get(); }

    void setStatus(PackageManagerCore::Status status);
    bool fail(const QString &message);
    void detail(const QString &text);

    void initVariables();
    bool loadPackages();
    bool loadInstallation(const QString &directory);
    Component *addComponent(const PackageInfo &info);

    // "installer://<component>/<version><archive>" or the path of a file
    bool openArchive(const QString &url, Archive::Source *source, QFile *file, QString *problem);
    QByteArray metaFile(const QString &component, const QString &file, QString *problem);
    // a file that config.xml names, such as its <Logo>; empty if the installer does not have it
    QByteArray configFile(const QString &name);
    QString nextBackupFile();

    bool addToInstall(Component *component, QList<Component *> *visiting);
    bool performOperations(Component *component, QList<LoggedOperation> *performed);
    void undoOperations(const QList<LoggedOperation> &operations);
    bool writeMaintenanceTool();
    bool writeInstallationFiles();
    bool confirm(const QString &question);
    PackageManagerCore::Status installChosen();
    bool removeMaintenanceFiles();
    void setSelected(Component *component, bool selected);
    bool acceptLicenses();
    QString installationPath(const QString &fileName) const;

    PackageManagerCore *q;
    BinaryContent content;
    mutable Settings settings;
    QHash<QString, QString> variables;
    QList<Component *> components;
    QHash<QString, Component *> byName;
    QList<InstalledPackage> installed;
    QList<LoggedOperation> log;
    QList<Component *> toInstall;
    QList<Component *> toUninstall;
    QStringList details;
    QString error;
    std::unique_ptr<QTemporaryDir> backupDirectory;
    QString stubPath; // the binary to copy the maintenance tool from
    int backupCounter = 0;
    Mode mode = Installer;
    PackageManagerCore::Status status = PackageManagerCore::Unfinished;
    bool loaded = false;
    bool autoAcceptLicenses = false;
    bool autoConfirm = false;
    bool purge = false;
};

} // namespace QInstaller
