// MIT License - see LICENSE
#include <QtInstaller/packagemanagercore.h>

#include "packagemanagercore_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdatastream.h>
#include <QtCore/qdatetime.h>
#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qregularexpression.h>
#include <QtCore/qsettings.h>
#include <QtCore/qstandardpaths.h>
#include <QtCore/qtenvironmentvariables.h>
#include <QtCore/qxmlstream.h>

#include <algorithm>
#include <cstdio>
#include <iostream>
#include <string>

namespace QInstaller {

namespace {

bool isTrue(const QString &text) { return text.trimmed().toLower() == QLatin1String("true"); }

int priorityOf(const Component *component) { return component->value(QStringLiteral("SortingPriority")).toInt(); }

bool before(const Component *a, const Component *b) {
    const int pa = priorityOf(a);
    const int pb = priorityOf(b);
    return pa != pb ? pa > pb : a->name() < b->name();
}

void print(const QString &text) {
    std::fputs(text.toUtf8().constData(), stdout);
    std::fflush(stdout);
}

QByteArray serializeLog(const QList<LoggedOperation> &log) {
    QByteArray data;
    QDataStream out(&data, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << static_cast<quint32>(log.size());
    for (const LoggedOperation &op : log) {
        out << op.component << op.name << op.arguments << static_cast<quint32>(op.values.size());
        for (auto it = op.values.constBegin(); it != op.values.constEnd(); ++it) {
            const bool list = it.value().typeId() == QMetaType::QStringList;
            out << it.key() << static_cast<quint8>(list ? 1 : 0);
            if (list)
                out << it.value().toStringList();
            else
                out << it.value().toString();
        }
    }
    return data;
}

bool deserializeLog(const QByteArray &data, QList<LoggedOperation> *log) {
    QDataStream in(data);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 count = 0;
    in >> count;
    for (quint32 i = 0; i < count && in.status() == QDataStream::Ok; ++i) {
        LoggedOperation op;
        quint32 values = 0;
        in >> op.component >> op.name >> op.arguments >> values;
        for (quint32 v = 0; v < values && in.status() == QDataStream::Ok; ++v) {
            QString key;
            quint8 type = 0;
            in >> key >> type;
            if (type == 1) {
                QStringList list;
                in >> list;
                op.values.insert(key, list);
            } else {
                QString text;
                in >> text;
                op.values.insert(key, text);
            }
        }
        log->append(op);
    }
    return in.status() == QDataStream::Ok;
}

QByteArray serializeVariables(const QHash<QString, QString> &variables) {
    QByteArray data;
    QDataStream out(&data, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << static_cast<quint32>(variables.size());
    for (auto it = variables.constBegin(); it != variables.constEnd(); ++it)
        out << it.key() << it.value();
    return data;
}

bool writeFile(const QString &path, const QByteArray &data) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(data) == data.size();
}

// The variables that describe this run and are not kept with the installation.
bool isRunVariable(const QString &key) {
    return key == QLatin1String("InstallerFilePath") || key == QLatin1String("InstallerDirPath") ||
           key == QLatin1String("HomeDir") || key == QLatin1String("DesktopDir");
}

} // namespace

// ---- PackageManagerCorePrivate -------------------------------------------------------------------------------------

void PackageManagerCorePrivate::setStatus(PackageManagerCore::Status newStatus) {
    if (status == newStatus)
        return;
    status = newStatus;
    Q_EMIT q->statusChanged(newStatus);
}

bool PackageManagerCorePrivate::fail(const QString &message) {
    error = message;
    detail(message);
    setStatus(PackageManagerCore::Failure);
    return false;
}

void PackageManagerCorePrivate::detail(const QString &text) {
    details.append(text);
    Q_EMIT q->detailTextChanged(text);
}

QString PackageManagerCorePrivate::installationPath(const QString &fileName) const {
    return q->value(QStringLiteral("TargetDir")) + QLatin1Char('/') + fileName;
}

void PackageManagerCorePrivate::initVariables() {
    variables.insert(QStringLiteral("ProductName"), settings.applicationName());
    variables.insert(QStringLiteral("ProductVersion"), settings.version());
    variables.insert(QStringLiteral("Title"), settings.title());
    variables.insert(QStringLiteral("Publisher"), settings.publisher());
    variables.insert(QStringLiteral("Url"), settings.url());
    variables.insert(QStringLiteral("StartMenuDir"), settings.startMenuDir());
    variables.insert(QStringLiteral("HomeDir"), QDir::homePath());
    variables.insert(QStringLiteral("RootDir"), QDir::rootPath());
    variables.insert(QStringLiteral("DesktopDir"), QStandardPaths::writableLocation(QStandardPaths::DesktopLocation));
#if defined(_WIN32)
    variables.insert(QStringLiteral("os"), QStringLiteral("win"));
    const QString programs = qEnvironmentVariable("ProgramFiles");
    variables.insert(QStringLiteral("ApplicationsDir"), QDir::fromNativeSeparators(programs));
    variables.insert(QStringLiteral("ApplicationsDirUser"),
                     QDir::fromNativeSeparators(qEnvironmentVariable("LOCALAPPDATA")) + QStringLiteral("/Programs"));
#elif defined(__APPLE__)
    variables.insert(QStringLiteral("os"), QStringLiteral("mac"));
    variables.insert(QStringLiteral("ApplicationsDir"), QStringLiteral("/Applications"));
    variables.insert(QStringLiteral("ApplicationsDirUser"), QDir::homePath() + QStringLiteral("/Applications"));
#else
    variables.insert(QStringLiteral("os"), QStringLiteral("x11"));
    variables.insert(QStringLiteral("ApplicationsDir"), QStringLiteral("/opt"));
    variables.insert(QStringLiteral("ApplicationsDirUser"), QStringLiteral("/opt"));
#endif
    variables.insert(QStringLiteral("InstallerFilePath"), stubPath);
    variables.insert(QStringLiteral("InstallerDirPath"), QFileInfo(stubPath).absolutePath());
    variables.insert(QStringLiteral("TargetDir"), QDir::cleanPath(q->replaceVariables(settings.targetDir())));
}

Component *PackageManagerCorePrivate::addComponent(const PackageInfo &info) {
    auto *component = new Component(q);
    ComponentPrivate::get(component)->info = info;
    components.append(component);
    byName.insert(info.name(), component);
    return component;
}

void PackageManagerCorePrivate::setSelected(Component *component, bool selected) {
    ComponentPrivate *cd = ComponentPrivate::get(component);
    if (cd->selected == selected)
        return;
    cd->selected = selected;
    Q_EMIT component->selectedChanged(selected);
}

bool PackageManagerCorePrivate::loadPackages() {
    QString problem;
    const QByteArray updates = content.read(QStringLiteral("metadata/Updates.xml"), &problem);
    if (!problem.isEmpty())
        return fail(problem);
    QList<PackageInfo> packages;
    if (!readUpdatesXml(updates, &packages, &problem))
        return fail(problem);
    for (const PackageInfo &info : std::as_const(packages)) {
        if (!byName.contains(info.name()))
            addComponent(info);
    }
    std::sort(components.begin(), components.end(), before);
    for (Component *component : std::as_const(components)) {
        ComponentPrivate *cd = ComponentPrivate::get(component);
        const QString name = component->name();
        const qsizetype dot = name.lastIndexOf(QLatin1Char('.'));
        Component *parent = dot > 0 ? byName.value(name.left(dot)) : nullptr;
        cd->parent = parent;
        if (parent != nullptr)
            ComponentPrivate::get(parent)->children.append(component);
        cd->installed = std::any_of(installed.constBegin(), installed.constEnd(),
                                    [&](const InstalledPackage &p) { return p.name == name; });
        if (mode == Installer)
            cd->selected = !component->isVirtual() &&
                           (component->isDefault() || component->forcedInstallation() || component->isEssential());
        else
            cd->selected = cd->installed;
    }
    for (Component *component : std::as_const(components)) {
        Q_EMIT q->componentAdded(component);
        Q_EMIT component->loaded();
    }
    return true;
}

bool PackageManagerCorePrivate::loadInstallation(const QString &directory) {
    QString problem;
    if (content.contains(QStringLiteral("variables"))) {
        const QByteArray data = content.read(QStringLiteral("variables"), &problem);
        QDataStream in(data);
        in.setVersion(QDataStream::Qt_6_0);
        quint32 count = 0;
        in >> count;
        for (quint32 i = 0; i < count && in.status() == QDataStream::Ok; ++i) {
            QString key;
            QString value;
            in >> key >> value;
            if (!isRunVariable(key))
                variables.insert(key, value);
        }
    }
    // The installation is where the maintenance tool is, also after the directory was moved.
    variables.insert(QStringLiteral("TargetDir"), QDir::cleanPath(directory));

    if (content.contains(QStringLiteral("operations"))) {
        const QByteArray data = content.read(QStringLiteral("operations"), &problem);
        if (!problem.isEmpty() || !deserializeLog(data, &log))
            return fail(QStringLiteral("The record of the installation is damaged."));
    }

    QFile file(directory + QStringLiteral("/components.xml"));
    if (!file.open(QIODevice::ReadOnly))
        return true; // nothing installed
    QXmlStreamReader xml(file.readAll());
    if (!xml.readNextStartElement() || xml.name() != QLatin1String("Packages"))
        return fail(QStringLiteral("components.xml is damaged."));
    while (xml.readNextStartElement()) {
        if (xml.name() != QLatin1String("Package")) {
            xml.skipCurrentElement();
            continue;
        }
        InstalledPackage package;
        while (xml.readNextStartElement()) {
            const QString element = xml.name().toString();
            const QString text = xml.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
            if (element == QLatin1String("Name"))
                package.name = text;
            else if (element == QLatin1String("Title"))
                package.title = text;
            else if (element == QLatin1String("Description"))
                package.description = text;
            else if (element == QLatin1String("Version"))
                package.version = text;
            else if (element == QLatin1String("InstallDate"))
                package.installDate = text;
            else if (element == QLatin1String("LastUpdateDate"))
                package.lastUpdateDate = text;
            else if (element == QLatin1String("Dependencies"))
                package.dependencies = text;
            else if (element == QLatin1String("AutoDependOn"))
                package.autoDependOn = text;
            else if (element == QLatin1String("Size"))
                package.size = text;
            else if (element == QLatin1String("Virtual"))
                package.isVirtual = isTrue(text);
            else if (element == QLatin1String("Checkable"))
                package.checkable = isTrue(text);
            else if (element == QLatin1String("ForcedInstallation"))
                package.forcedInstallation = isTrue(text);
        }
        if (!package.name.isEmpty())
            installed.append(package);
    }
    return true;
}

bool PackageManagerCorePrivate::openArchive(const QString &url, Archive::Source *source, QFile *file,
                                            QString *problem) {
    const QString scheme = QStringLiteral("installer://");
    if (url.startsWith(scheme)) {
        const QString name = QStringLiteral("archives/") + url.mid(scheme.size());
        if (!content.contains(name)) {
            *problem = QStringLiteral("the installer does not have this archive.");
            return false;
        }
        if (!content.verify(name, problem))
            return false;
        const BinaryContent::Segment segment = content.segment(name);
        *source = Archive::Source{content.device(), segment.offset, segment.size};
        return true;
    }
    file->setFileName(url);
    if (!file->open(QIODevice::ReadOnly)) {
        *problem = file->errorString();
        return false;
    }
    *source = Archive::Source{file, 0, -1};
    return true;
}

QByteArray PackageManagerCorePrivate::metaFile(const QString &component, const QString &file, QString *problem) {
    return content.read(QStringLiteral("metadata/") + component + QLatin1Char('/') + file, problem);
}

QByteArray PackageManagerCorePrivate::configFile(const QString &name) {
    QString problem;
    return name.isEmpty() ? QByteArray() : content.read(QStringLiteral("config/") + QDir::cleanPath(name), &problem);
}

QString PackageManagerCorePrivate::nextBackupFile() {
    if (!backupDirectory)
        backupDirectory = std::make_unique<QTemporaryDir>();
    return backupDirectory->path() + QLatin1Char('/') + QString::number(++backupCounter);
}

bool PackageManagerCorePrivate::addToInstall(Component *component, QList<Component *> *visiting) {
    if (toInstall.contains(component) || component->isInstalled())
        return true;
    if (visiting->contains(component))
        return fail(QStringLiteral("The components depend on each other in a circle: ") + component->name());
    visiting->append(component);
    if (component->parentComponent() != nullptr && !addToInstall(component->parentComponent(), visiting))
        return false;
    const QStringList dependencies = component->dependencies();
    for (const QString &dependency : dependencies) {
        const qsizetype dash = dependency.indexOf(QLatin1Char('-'));
        const QString name = dash < 0 ? dependency : dependency.left(dash);
        const QString requirement = dash < 0 ? QString() : dependency.mid(dash + 1);
        Component *other = byName.value(name);
        if (other == nullptr)
            return fail(QStringLiteral("Cannot find the component ") + name + QStringLiteral(", which ") +
                        component->name() + QStringLiteral(" depends on."));
        const QString version = other->value(QStringLiteral("Version"));
        if (!requirement.isEmpty() && !PackageManagerCore::versionMatches(version, requirement))
            return fail(component->name() + QStringLiteral(" needs ") + name + QLatin1Char(' ') + requirement +
                        QStringLiteral(", but the version is ") + version + QLatin1Char('.'));
        if (!addToInstall(other, visiting))
            return false;
    }
    visiting->removeLast();
    toInstall.append(component);
    return true;
}

bool PackageManagerCorePrivate::performOperations(Component *component, QList<LoggedOperation> *performed) {
    const QList<Operation *> operations = component->operations();
    const QString unknown = component->value(QStringLiteral("NtUnknownOperation"));
    if (!unknown.isEmpty())
        return fail(QStringLiteral("The component ") + component->name() + QStringLiteral(" asks for the operation ") +
                    unknown + QStringLiteral(", which does not exist."));
    for (Operation *operation : operations) {
        operation->setArguments(q->replaceVariables(operation->arguments()));
        operation->backup();
        const bool ok = operation->performOperation();
        // noted even when it failed: undoing it takes back what it did before it failed
        performed->append({component->name(), operation->name(), operation->arguments(), operation->values()});
        if (!ok)
            return fail(QStringLiteral("Error during the installation of ") + component->name() + QStringLiteral(": ") +
                        operation->errorString());
    }
    return true;
}

void PackageManagerCorePrivate::undoOperations(const QList<LoggedOperation> &operations) {
    for (qsizetype i = operations.size() - 1; i >= 0; --i) {
        const LoggedOperation &logged = operations.at(i);
        const std::unique_ptr<Operation> operation(Operation::create(logged.name, q));
        if (!operation) {
            detail(QStringLiteral("Cannot undo the unknown operation ") + logged.name);
            continue;
        }
        operation->setArguments(logged.arguments);
        for (auto it = logged.values.constBegin(); it != logged.values.constEnd(); ++it)
            operation->setValue(it.key(), it.value());
        if (!operation->undoOperation())
            detail(QStringLiteral("Cannot undo ") + logged.name + QStringLiteral(": ") + operation->errorString());
    }
}

bool PackageManagerCorePrivate::writeMaintenanceTool() {
    const QString toolPath = installationPath(settings.maintenanceToolName());
    QFile in(stubPath);
    QFile out(toolPath);
    if (!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return fail(QStringLiteral("Cannot write the maintenance tool ") + toolPath);
    qint64 left = content.stubSize();
    QByteArray buffer(64 * 1024, Qt::Uninitialized);
    while (left > 0) {
        const qint64 got = in.read(buffer.data(), std::min<qint64>(left, buffer.size()));
        if (got <= 0 || out.write(buffer.constData(), got) != got)
            return fail(QStringLiteral("Cannot write the maintenance tool ") + toolPath);
        left -= got;
    }
    out.close();
    QFile::setPermissions(toolPath, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadGroup |
                                        QFile::ExeGroup | QFile::ReadOther | QFile::ExeOther);
    return writeInstallationFiles();
}

bool PackageManagerCorePrivate::writeInstallationFiles() {
    const QString base = QFileInfo(settings.maintenanceToolName()).completeBaseName();
    const QString datPath = installationPath(base + QStringLiteral(".dat"));
    const QString newPath = datPath + QStringLiteral(".new");
    {
        QFile dat(newPath);
        if (!dat.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return fail(QStringLiteral("Cannot write ") + newPath);
        BinaryContent::Writer writer(&dat);
        const QStringList names = content.names();
        for (const QString &name : names) {
            if (!name.startsWith(QLatin1String("config/")) && !name.startsWith(QLatin1String("metadata/")))
                continue;
            QString problem;
            const QByteArray data = content.read(name, &problem);
            if (!problem.isEmpty() || !writer.addData(name, data))
                return fail(problem.isEmpty() ? writer.errorString() : problem);
        }
        QHash<QString, QString> kept;
        for (auto it = variables.constBegin(); it != variables.constEnd(); ++it) {
            if (!isRunVariable(it.key()))
                kept.insert(it.key(), it.value());
        }
        if (!writer.addData(QStringLiteral("variables"), serializeVariables(kept)) ||
            !writer.addData(QStringLiteral("operations"), serializeLog(log)) || !writer.finish())
            return fail(writer.errorString());
    }
    // The data being replaced may be the file that is open.
    const bool reopen = content.fileName() == datPath;
    if (reopen)
        content.close();
    QFile::remove(datPath);
    if (!QFile::rename(newPath, datPath))
        return fail(QStringLiteral("Cannot write ") + datPath);
    if (reopen) {
        QString problem;
        if (!content.open(datPath, &problem))
            return fail(problem);
    }

    QByteArray xmlData;
    {
        QXmlStreamWriter xml(&xmlData);
        xml.setAutoFormatting(true);
        xml.writeStartDocument();
        xml.writeStartElement(QStringLiteral("Packages"));
        xml.writeTextElement(QStringLiteral("ApplicationName"), settings.applicationName());
        xml.writeTextElement(QStringLiteral("ApplicationVersion"), settings.version());
        for (const InstalledPackage &package : std::as_const(installed)) {
            xml.writeStartElement(QStringLiteral("Package"));
            xml.writeTextElement(QStringLiteral("Name"), package.name);
            xml.writeTextElement(QStringLiteral("Title"), package.title);
            xml.writeTextElement(QStringLiteral("Description"), package.description);
            xml.writeTextElement(QStringLiteral("Version"), package.version);
            xml.writeTextElement(QStringLiteral("LastUpdateDate"), package.lastUpdateDate);
            xml.writeTextElement(QStringLiteral("InstallDate"), package.installDate);
            xml.writeTextElement(QStringLiteral("Size"), package.size);
            if (!package.dependencies.isEmpty())
                xml.writeTextElement(QStringLiteral("Dependencies"), package.dependencies);
            if (!package.autoDependOn.isEmpty())
                xml.writeTextElement(QStringLiteral("AutoDependOn"), package.autoDependOn);
            if (package.isVirtual)
                xml.writeTextElement(QStringLiteral("Virtual"), QStringLiteral("true"));
            if (package.forcedInstallation)
                xml.writeTextElement(QStringLiteral("ForcedInstallation"), QStringLiteral("true"));
            xml.writeTextElement(QStringLiteral("Checkable"),
                                 package.checkable ? QStringLiteral("true") : QStringLiteral("false"));
            xml.writeEndElement();
        }
        xml.writeEndElement();
        xml.writeEndDocument();
    }
    if (!writeFile(installationPath(QStringLiteral("components.xml")), xmlData))
        return fail(QStringLiteral("Cannot write components.xml"));

    {
        const QString iniPath = installationPath(settings.maintenanceToolIniFile());
        QFile::remove(iniPath);
        QSettings ini(iniPath, QSettings::IniFormat);
        ini.setValue(QStringLiteral("Variables/ProductName"), settings.applicationName());
        ini.setValue(QStringLiteral("Variables/ProductVersion"), settings.version());
        ini.setValue(QStringLiteral("Variables/TargetDir"), q->value(QStringLiteral("TargetDir")));
        ini.sync();
    }

    QFile logFile(installationPath(QStringLiteral("InstallationLog.txt")));
    if (logFile.open(QIODevice::WriteOnly | QIODevice::Append)) {
        logFile.write(QDateTime::currentDateTime().toString(Qt::ISODate).toUtf8() + '\n');
        for (const QString &line : std::as_const(details))
            logFile.write(line.toUtf8() + '\n');
    }
    details.clear();
    return true;
}

bool PackageManagerCorePrivate::removeMaintenanceFiles() {
    const QString base = QFileInfo(settings.maintenanceToolName()).completeBaseName();
    content.close();
    bool ok = true;
    for (const QString &name :
         {QStringLiteral("components.xml"), base + QStringLiteral(".dat"), settings.maintenanceToolIniFile(),
          QStringLiteral("InstallationLog.txt"), QStringLiteral("network.xml"), settings.maintenanceToolName()}) {
        const QString path = installationPath(name);
        if (QFileInfo::exists(path) && !QFile::remove(path))
            ok = false;
    }
    return ok;
}

bool PackageManagerCorePrivate::confirm(const QString &question) {
    if (autoConfirm)
        return true;
    print(question + QStringLiteral(" [y/N] "));
    std::string line;
    if (!std::getline(std::cin, line))
        return false;
    const QString answer = QString::fromStdString(line).trimmed().toLower();
    return answer == QLatin1String("y") || answer == QLatin1String("yes");
}

bool PackageManagerCorePrivate::acceptLicenses() {
    if (autoAcceptLicenses)
        return true;
    for (Component *component : std::as_const(toInstall)) {
        const QHash<QString, QVariantMap> licenses = component->licenses();
        QStringList names = licenses.keys();
        std::sort(names.begin(), names.end());
        for (const QString &name : std::as_const(names)) {
            print(QStringLiteral("\n") + name + QStringLiteral(" (") + component->displayName() +
                  QStringLiteral(")\n\n") + licenses.value(name).value(QStringLiteral("content")).toString() +
                  QStringLiteral("\n\n"));
            const bool saved = autoConfirm;
            autoConfirm = false;
            const bool accepted = confirm(QStringLiteral("Do you accept this license?"));
            autoConfirm = saved;
            if (!accepted)
                return false;
        }
    }
    return true;
}

PackageManagerCore::Status PackageManagerCorePrivate::installChosen() {
    if (!q->calculateComponentsToInstall())
        return status;
    if (toInstall.isEmpty()) {
        fail(QStringLiteral("There is nothing to install."));
        return status;
    }
    QStringList names;
    for (const Component *component : std::as_const(toInstall))
        names.append(component->name());
    print(QStringLiteral("Installing into ") + q->value(QStringLiteral("TargetDir")) + QStringLiteral(": ") +
          names.join(QStringLiteral(", ")) + QLatin1Char('\n'));
    if (!acceptLicenses() || !confirm(QStringLiteral("Do you want to continue?"))) {
        error = QStringLiteral("Canceled.");
        setStatus(PackageManagerCore::Canceled);
        return status;
    }
    q->runInstaller();
    return status;
}

// ---- PackageManagerCore --------------------------------------------------------------------------------------------

/*!
    \module NtInstaller
    \title Nt Installer C++ Classes
    \brief Classes that install, list and remove the components of an installer, after the Qt Installer Framework.
    \cmaketarget Nt::Installer

    Nt Installer is the engine of installers and of the maintenance tool that an installation keeps.
    QInstaller::PackageManagerCore reads the data of an installer and installs or removes its components, each a
    QInstaller::Component, by performing and undoing their QInstaller::Operation steps; QInstaller::Settings is the
    configuration. It needs only Nt Core. See \l{Using Nt Installer}.
*/

/*!
    \class QInstaller::PackageManagerCore
    \inmodule NtInstaller
    \since 6.3
    \brief The PackageManagerCore class installs, lists and removes the components of an installer.

    This is the engine behind an installer and behind the maintenance tool that an installation keeps. It reads
    the installer's data, which \c ntbinarycreator put behind the program, knows the components and what they
    depend on, performs their operations and takes them back.

    load() reads the data and decides what the program is: an installer, when the data is in the program itself,
    or the maintenance tool of an installation, when it lies beside the program. An installer then installs:

    \code
    QInstaller::PackageManagerCore core;
    if (!core.load())
        return 1;
    core.setValue("TargetDir", "/opt/product");
    core.selectComponent("com.vendor.product.docs");
    if (!core.runInstaller())
        qWarning() << core.error();
    \endcode

    Installing performs the operations of each chosen component, the components it depends on first. If one
    operation fails, everything done so far is undone and status() is \c Failure. At the end the target
    directory holds the maintenance tool with its data (\c{maintenancetool.dat}), \c components.xml with what is
    installed, and \c InstallationLog.txt. The maintenance tool removes components with runPackageUpdater() and
    everything with runUninstaller().

    Texts may name variables between \c{@} signs, such as \c{@TargetDir@} and \c{@HomeDir@}; replaceVariables()
    fills them in from value().

    \differences
    The constructor takes only a parent, and load() reads the data; Qt's constructors take the parts of the binary.
    The data has Nt's own layout, so an installer made by Qt's \c binarycreator cannot be read. There are no
    repositories yet: an installer installs what it carries (isOfflineOnly() is \c true), the maintenance tool
    cannot add components or update them, and isUpdater() is \c false. Scripts are not run, and there is no
    graphical interface, no \c gainAdminRights(), no \c execute(), no message boxes and no file queries.
    components() takes \c Root, \c Descendants and \c All and no regular expression. The functions that end in
    \c Silently ask their questions on the standard input unless setAutoAcceptLicenses() and
    setAutoConfirmCommand() were called. Removing an installation removes the target directory only when it is
    empty, unless setPurge() asks for all of it. load(), settings() as a non-const reference, setPurge(),
    compareVersions(), versionMatches() and detailTextChanged() are additions of Nt.
    \enddifferences

    \sa QInstaller::Component, QInstaller::Operation, QInstaller::Settings
*/

/*!
    \enum QInstaller::PackageManagerCore::Status

    What the package manager has done.

    \value Success The installation, update or removal succeeded.
    \value Failure It failed; error() says why.
    \value Running It is under way.
    \value Canceled The user said no to a question.
    \value Unfinished Nothing has been done yet.
    \value ForceUpdate The maintenance tool itself has to be updated first. Not set by Nt yet.
    \value EssentialUpdated An essential component was updated. Not set by Nt yet.
    \value NoPackagesFound A package that was asked for does not exist.
*/

/*!
    \enum QInstaller::PackageManagerCore::WizardPage

    The numbers of the pages of the wizard, as QWizard knows them.

    \value Introduction The first page.
    \value TargetDirectory The page that asks where to install.
    \value ComponentSelection The page with the tree of components.
    \value LicenseCheck The page with the licenses to accept.
    \value StartMenuSelection The page for the Start menu group on Windows. Nt has no such page yet.
    \value ReadyForInstallation The page before the installation starts.
    \value PerformInstallation The page that shows the installation going on.
    \value InstallationFinished The last page.
    \value End No page.
*/

/*!
    \enum QInstaller::PackageManagerCore::ComponentType

    Which components components() returns.

    \value Root The components at the top, which belong to no other.
    \value Descendants The components that belong to another one.
    \value All Both.
*/

/*!
    Constructs a package manager with the given \a parent. Call load() before anything else.
*/
PackageManagerCore::PackageManagerCore(QObject *parent)
    : QObject(parent), d(std::make_unique<PackageManagerCorePrivate>(this)) {}

/*!
    Destroys the package manager and its components.
*/
PackageManagerCore::~PackageManagerCore() = default;

/*!
    Reads the installer data of the program \a binaryPath, or of the running program when the path is empty.
    Data behind the program makes this an installer. Without it, the file with the program's name and the
    extension \c{.dat} beside it makes this the maintenance tool of the installation in that directory. Returns
    \c true if the data was read; otherwise returns \c false and error() says why.
*/
bool PackageManagerCore::load(const QString &binaryPath) {
    const QString path = binaryPath.isEmpty() ? QCoreApplication::applicationFilePath() : binaryPath;
    const QFileInfo info(path);
    d->stubPath = info.absoluteFilePath();
    QString problem;
    if (d->content.open(d->stubPath, &problem)) {
        d->mode = PackageManagerCorePrivate::Installer;
    } else {
        if (!problem.isEmpty())
            return d->fail(problem);
        const QString dat = info.absolutePath() + QLatin1Char('/') + info.completeBaseName() + QStringLiteral(".dat");
        if (!QFileInfo::exists(dat) || !d->content.open(dat, &problem))
            return d->fail(problem.isEmpty() ? path + QStringLiteral(" has no installer data.") : problem);
        d->mode = PackageManagerCorePrivate::Uninstaller;
    }
    const QByteArray config = d->content.read(QStringLiteral("config/config.xml"), &problem);
    if (!problem.isEmpty())
        return d->fail(problem);
    d->settings = Settings::fromData(config, QStringLiteral("installer://config"), &problem);
    if (!d->settings.isValid())
        return d->fail(QStringLiteral("config.xml: ") + problem);
    d->initVariables();
    if (d->mode != PackageManagerCorePrivate::Installer && !d->loadInstallation(info.absolutePath()))
        return false;
    if (!d->loadPackages())
        return false;
    d->loaded = true;
    return true;
}

/*!
    Returns \c true if this is an installer; otherwise returns \c false.
*/
bool PackageManagerCore::isInstaller() const { return d->mode == PackageManagerCorePrivate::Installer; }

/*!
    Returns \c true if the installer carries everything it installs; otherwise returns \c false.
*/
bool PackageManagerCore::isOfflineOnly() const { return true; }

/*!
    Returns \c true if this is a maintenance tool that removes the installation; otherwise returns \c false.

    \sa setUninstaller()
*/
bool PackageManagerCore::isUninstaller() const { return d->mode == PackageManagerCorePrivate::Uninstaller; }

/*!
    Returns \c true if this is a maintenance tool that adds and removes components; otherwise returns \c false.

    \sa setPackageManager()
*/
bool PackageManagerCore::isPackageManager() const { return d->mode == PackageManagerCorePrivate::PackageManager; }

/*!
    Returns \c true if this is a maintenance tool that updates components; otherwise returns \c false.
*/
bool PackageManagerCore::isUpdater() const { return d->mode == PackageManagerCorePrivate::Updater; }

/*!
    Returns \c true if this is a maintenance tool, whatever it is doing; otherwise returns \c false.
*/
bool PackageManagerCore::isMaintainer() const { return d->mode != PackageManagerCorePrivate::Installer; }

/*!
    Makes a maintenance tool remove the installation. Does nothing in an installer.
*/
void PackageManagerCore::setUninstaller() {
    if (isMaintainer())
        d->mode = PackageManagerCorePrivate::Uninstaller;
}

/*!
    Makes a maintenance tool add and remove components. Does nothing in an installer.
*/
void PackageManagerCore::setPackageManager() {
    if (isMaintainer())
        d->mode = PackageManagerCorePrivate::PackageManager;
}

/*!
    Returns the settings of the installer, read from its \c config.xml.
*/
Settings &PackageManagerCore::settings() const { return d->settings; }

/*!
    Returns the value of the variable \a key, such as \c TargetDir, \c HomeDir, \c ProductName or one that
    setValue() made. A key that is no variable is looked up in settings(). Returns \a defaultValue if there is
    neither.

    The variables are \c ProductName, \c ProductVersion, \c Title, \c Publisher, \c Url, \c StartMenuDir,
    \c TargetDir, \c HomeDir, \c RootDir, \c DesktopDir, \c ApplicationsDir, \c ApplicationsDirUser,
    \c InstallerFilePath, \c InstallerDirPath and \c os (\c x11, \c win or \c mac).

    \sa setValue(), containsValue(), replaceVariables()
*/
QString PackageManagerCore::value(const QString &key, const QString &defaultValue) const {
    const auto it = d->variables.constFind(key);
    if (it != d->variables.constEnd())
        return it.value();
    if (d->settings.containsValue(key)) {
        const QVariant value = d->settings.value(key);
        return value.typeId() == QMetaType::QStringList ? value.toStringList().join(QLatin1Char(' '))
                                                        : value.toString();
    }
    return defaultValue;
}

/*!
    Sets the variable \a key to \a value and emits valueChanged() if that changes it. Variables are kept with
    the installation and are there again in the maintenance tool.
*/
void PackageManagerCore::setValue(const QString &key, const QString &value) {
    const QString normalized = key == QLatin1String("TargetDir") ? QDir::cleanPath(replaceVariables(value)) : value;
    const auto it = d->variables.constFind(key);
    if (it != d->variables.constEnd() && it.value() == normalized)
        return;
    d->variables.insert(key, normalized);
    Q_EMIT valueChanged(key, normalized);
}

/*!
    Returns \c true if there is a variable or a setting called \a key; otherwise returns \c false.
*/
bool PackageManagerCore::containsValue(const QString &key) const {
    return d->variables.contains(key) || d->settings.containsValue(key);
}

/*!
    Returns \a text with each \c{@name@} replaced by the value of that variable. A name that is not known is left
    as it is.
*/
QString PackageManagerCore::replaceVariables(const QString &text) const {
    QString result;
    qsizetype pos = 0;
    for (;;) {
        const qsizetype start = text.indexOf(QLatin1Char('@'), pos);
        const qsizetype end = start < 0 ? -1 : text.indexOf(QLatin1Char('@'), start + 1);
        if (end < 0) {
            result += text.mid(pos);
            return result;
        }
        const QString key = text.mid(start + 1, end - start - 1);
        result += text.mid(pos, start - pos);
        if (!key.isEmpty() && containsValue(key)) {
            result += value(key);
            pos = end + 1;
        } else {
            result += QLatin1Char('@') + key; // the second @ may start the next name
            pos = end;
        }
    }
}

/*!
    \overload

    Returns \a texts with the variables replaced in each of them.
*/
QStringList PackageManagerCore::replaceVariables(const QStringList &texts) const {
    QStringList result;
    for (const QString &text : texts)
        result.append(replaceVariables(text));
    return result;
}

/*!
    Returns the components that \a mask asks for, by descending \c SortingPriority and then by name.
*/
QList<Component *> PackageManagerCore::components(ComponentTypes mask) const {
    QList<Component *> result;
    for (Component *component : std::as_const(d->components)) {
        const bool root = component->parentComponent() == nullptr;
        if ((root && mask.testFlag(Root)) || (!root && mask.testFlag(Descendants)))
            result.append(component);
    }
    return result;
}

/*!
    Returns the component called \a name, or \c nullptr.
*/
Component *PackageManagerCore::componentByName(const QString &name) const { return d->byName.value(name); }

/*!
    Selects the component called \a name, the components that belong to it, except virtual ones, and the
    components it belongs to. Does nothing if the component does not exist or is not enabled.

    \sa deselectComponent(), QInstaller::Component::isSelected()
*/
void PackageManagerCore::selectComponent(const QString &name) {
    Component *component = componentByName(name);
    if (component == nullptr || !component->isEnabled())
        return;
    QList<Component *> pending = {component};
    while (!pending.isEmpty()) {
        Component *c = pending.takeFirst();
        if (c != component && c->isVirtual())
            continue;
        d->setSelected(c, true);
        pending.append(c->childComponents());
    }
    for (Component *parent = component->parentComponent(); parent != nullptr; parent = parent->parentComponent())
        d->setSelected(parent, true);
}

/*!
    Deselects the component called \a name and the components that belong to it. A component that is always
    installed stays selected in an installer.

    \sa selectComponent()
*/
void PackageManagerCore::deselectComponent(const QString &name) {
    Component *component = componentByName(name);
    if (component == nullptr || !component->isEnabled())
        return;
    QList<Component *> pending = {component};
    while (!pending.isEmpty()) {
        Component *c = pending.takeFirst();
        if (!(isInstaller() && (c->forcedInstallation() || c->isEssential())))
            d->setSelected(c, false);
        pending.append(c->childComponents());
    }
}

/*!
    Works out which components have to be installed: the selected ones that are not installed, the components
    they belong to and depend on, and those whose automatic dependencies are then all met. Returns \c true if
    that worked; returns \c false, with error() set, if a dependency is missing, has the wrong version or leads
    back to its start.

    \sa orderedComponentsToInstall()
*/
bool PackageManagerCore::calculateComponentsToInstall() {
    d->toInstall.clear();
    QList<Component *> visiting;
    for (Component *component : std::as_const(d->components)) {
        const bool always = component->forcedInstallation() || component->isEssential();
        if ((component->installationRequested() || (always && !component->isInstalled())) &&
            !d->addToInstall(component, &visiting))
            return false;
    }
    bool changed = true;
    while (changed) {
        changed = false;
        QStringList names;
        for (const Component *component : std::as_const(d->toInstall))
            names.append(component->name());
        for (Component *component : std::as_const(d->components)) {
            if (component->isInstalled() || d->toInstall.contains(component) || !component->isAutoDependOn(names))
                continue;
            visiting.clear();
            if (!d->addToInstall(component, &visiting))
                return false;
            changed = true;
        }
    }
    return true;
}

/*!
    Returns the components that calculateComponentsToInstall() found, in the order in which they are installed:
    a component comes after the one it belongs to and after those it depends on.
*/
QList<Component *> PackageManagerCore::orderedComponentsToInstall() const { return d->toInstall; }

/*!
    Works out which components have to be removed: the installed ones that are no longer selected, and the
    installed ones that depend on them. Returns \c true if that worked; returns \c false, with error() set, if a
    component that is always installed would be removed.

    \sa componentsToUninstall()
*/
bool PackageManagerCore::calculateComponentsToUninstall() {
    d->toUninstall.clear();
    for (Component *component : std::as_const(d->components)) {
        if (component->uninstallationRequested())
            d->toUninstall.append(component);
    }
    bool changed = true;
    while (changed) {
        changed = false;
        for (Component *component : std::as_const(d->components)) {
            if (!component->isInstalled() || d->toUninstall.contains(component))
                continue;
            QStringList needs = component->dependencies() + component->autoDependencies();
            if (component->parentComponent() != nullptr)
                needs.append(component->parentComponent()->name());
            const bool hit = std::any_of(needs.constBegin(), needs.constEnd(), [&](const QString &dependency) {
                const qsizetype dash = dependency.indexOf(QLatin1Char('-'));
                Component *other = componentByName(dash < 0 ? dependency : dependency.left(dash));
                return other != nullptr && d->toUninstall.contains(other);
            });
            if (hit) {
                d->toUninstall.append(component);
                changed = true;
            }
        }
    }
    const bool everything = std::all_of(d->components.constBegin(), d->components.constEnd(),
                                        [&](Component *c) { return !c->isInstalled() || d->toUninstall.contains(c); });
    if (!everything) {
        for (const Component *component : std::as_const(d->toUninstall)) {
            if (component->forcedInstallation() || component->isEssential())
                return d->fail(component->name() + QStringLiteral(" cannot be removed while other components stay."));
        }
    }
    return true;
}

/*!
    Returns the components that calculateComponentsToUninstall() found.
*/
QList<Component *> PackageManagerCore::componentsToUninstall() const { return d->toUninstall; }

/*!
    Installs the selected components into the directory that the variable \c TargetDir names, and writes the
    maintenance tool there. Emits installationStarted() and, at the end, installationFinished(). If an operation
    fails, what was done is undone and installationInterrupted() is emitted before installationFinished().

    Returns \c true if the installation succeeded; otherwise returns \c false, and error() says why.

    \sa selectComponent(), calculateComponentsToInstall(), status()
*/
bool PackageManagerCore::runInstaller() {
    if (!d->loaded || !isInstaller())
        return d->fail(QStringLiteral("This is not an installer."));
    if (!calculateComponentsToInstall())
        return false;
    if (d->toInstall.isEmpty())
        return d->fail(QStringLiteral("There is nothing to install."));
    const QString target = value(QStringLiteral("TargetDir"));
    if (target.isEmpty() || !QDir::isAbsolutePath(target))
        return d->fail(QStringLiteral("The target directory is not an absolute path: ") + target);
    if (!d->settings.allowSpaceInPath() && target.contains(QLatin1Char(' ')))
        return d->fail(QStringLiteral("The target directory must not have spaces in its path."));
    if (!d->settings.allowNonAsciiCharacters() &&
        std::any_of(target.begin(), target.end(), [](QChar c) { return c.unicode() > 127; }))
        return d->fail(QStringLiteral("The target directory must have only ASCII characters in its path."));
    if (QFileInfo(target).exists() && !QFileInfo(target).isDir())
        return d->fail(target + QStringLiteral(" is not a directory."));
    if (QFileInfo::exists(d->installationPath(d->settings.maintenanceToolName())) ||
        QFileInfo::exists(d->installationPath(QStringLiteral("components.xml"))))
        return d->fail(target + QStringLiteral(" has an installation already."));

    d->error.clear();
    d->setStatus(Running);
    Q_EMIT installationStarted();
    QList<LoggedOperation> performed;
    bool ok = true;
    {
        const std::unique_ptr<Operation> mkdir(Operation::create(QStringLiteral("Mkdir"), this));
        mkdir->setArguments({target});
        ok = mkdir->performOperation();
        performed.append({QString(), mkdir->name(), mkdir->arguments(), mkdir->values()});
        if (!ok)
            d->fail(mkdir->errorString());
    }
    const QString today = QDate::currentDate().toString(Qt::ISODate);
    QList<InstalledPackage> packages;
    for (Component *component : std::as_const(d->toInstall)) {
        if (!ok)
            break;
        Q_EMIT titleMessageChanged(QStringLiteral("Installing component ") + component->displayName());
        d->detail(QStringLiteral("Installing component ") + component->displayName());
        ok = d->performOperations(component, &performed);
        InstalledPackage package;
        package.name = component->name();
        package.title = component->displayName();
        package.description = component->value(QStringLiteral("Description"));
        package.version = component->value(QStringLiteral("Version"));
        package.installDate = today;
        package.dependencies = component->value(QStringLiteral("Dependencies"));
        package.autoDependOn = component->value(QStringLiteral("AutoDependOn"));
        package.size = component->value(QStringLiteral("UncompressedSize"), QStringLiteral("0"));
        package.isVirtual = component->isVirtual();
        package.checkable = component->isCheckable();
        package.forcedInstallation = component->forcedInstallation();
        packages.append(package);
    }
    if (ok) {
        d->log = performed;
        d->installed = packages;
        ok = d->writeMaintenanceTool();
    }
    if (!ok) {
        const QString reason = d->error;
        d->detail(QStringLiteral("Rolling back the installation."));
        d->log.clear();
        d->installed.clear();
        const QString base = QFileInfo(d->settings.maintenanceToolName()).completeBaseName();
        for (const QString &name : {QStringLiteral("components.xml"), base + QStringLiteral(".dat"),
                                    base + QStringLiteral(".dat.new"), d->settings.maintenanceToolIniFile(),
                                    QStringLiteral("InstallationLog.txt"), d->settings.maintenanceToolName()})
            QFile::remove(d->installationPath(name));
        d->undoOperations(performed);
        d->error = reason;
        d->setStatus(Failure);
        Q_EMIT installationInterrupted();
        Q_EMIT installationFinished();
        return false;
    }
    for (Component *component : std::as_const(d->toInstall))
        ComponentPrivate::get(component)->installed = true;
    d->toInstall.clear();
    d->setStatus(Success);
    Q_EMIT installationFinished();
    return true;
}

/*!
    Removes the installation: undoes the operations of all installed components, the last first, and removes the
    maintenance tool and its files. The target directory is removed if it is empty then and the configuration
    does not say \c{<RemoveTargetDir>false</RemoveTargetDir>}, or with everything in it after setPurge(). Emits
    uninstallationStarted() and uninstallationFinished().

    Returns \c true if the installation was removed; otherwise returns \c false. Only a maintenance tool can do
    this.
*/
bool PackageManagerCore::runUninstaller() {
    if (!d->loaded || isInstaller())
        return d->fail(QStringLiteral("This is not the maintenance tool of an installation."));
    d->error.clear();
    d->setStatus(Running);
    Q_EMIT uninstallationStarted();
    const QString target = value(QStringLiteral("TargetDir"));
    // The operations of the installer itself (making the target directory) are undone last, when the files of
    // the maintenance tool are gone.
    QList<LoggedOperation> ofComponents;
    QList<LoggedOperation> ofInstaller;
    for (const LoggedOperation &operation : std::as_const(d->log))
        (operation.component.isEmpty() ? ofInstaller : ofComponents).append(operation);
    d->undoOperations(ofComponents);
    d->log.clear();
    d->installed.clear();
    for (Component *component : std::as_const(d->components)) {
        ComponentPrivate::get(component)->installed = false;
        ComponentPrivate::get(component)->selected = false;
    }
    bool ok = d->removeMaintenanceFiles();
    if (d->settings.removeTargetDir())
        d->undoOperations(ofInstaller);
    if (d->purge) {
        // never a root, a home directory or something right below the root
        const QString clean = QDir::cleanPath(target);
        const bool safe = QDir::isAbsolutePath(clean) && clean.count(QLatin1Char('/')) >= 2 &&
                          clean != QDir::cleanPath(QDir::homePath()) && !QFileInfo(clean).isSymLink();
        if (!safe) {
            d->fail(QStringLiteral("Refusing to remove the whole directory ") + target);
            ok = false;
        } else if (QFileInfo::exists(clean) && !QDir(clean).removeRecursively()) {
            ok = false;
        }
    } else if (d->settings.removeTargetDir()) {
        QDir().rmdir(target);
    }
    if (!ok && d->error.isEmpty())
        d->error = QStringLiteral("Some files of the installation could not be removed.");
    d->setStatus(ok ? Success : Failure);
    Q_EMIT uninstallationFinished();
    return ok;
}

/*!
    Applies the selection to an installation: removes the installed components that are no longer selected,
    with those that depend on them. Returns \c true if that succeeded; otherwise returns \c false, and error()
    says why. Only a maintenance tool can do this. Selecting a component that is not installed is an error,
    since there is no repository to take it from yet.

    \sa deselectComponent(), calculateComponentsToUninstall()
*/
bool PackageManagerCore::runPackageUpdater() {
    if (!d->loaded || isInstaller())
        return d->fail(QStringLiteral("This is not the maintenance tool of an installation."));
    if (!calculateComponentsToInstall() || !calculateComponentsToUninstall())
        return false;
    if (!d->toInstall.isEmpty())
        return d->fail(QStringLiteral("Components can be added only from a repository, which is not supported yet: ") +
                       d->toInstall.first()->name());
    d->error.clear();
    d->setStatus(Running);
    Q_EMIT uninstallationStarted();
    QStringList names;
    for (const Component *component : std::as_const(d->toUninstall))
        names.append(component->name());
    QList<LoggedOperation> undo;
    QList<LoggedOperation> keep;
    for (const LoggedOperation &operation : std::as_const(d->log))
        (names.contains(operation.component) ? undo : keep).append(operation);
    for (const QString &name : std::as_const(names))
        d->detail(QStringLiteral("Removing component ") + name);
    d->undoOperations(undo);
    d->log = keep;
    d->installed.erase(std::remove_if(d->installed.begin(), d->installed.end(),
                                      [&](const InstalledPackage &p) { return names.contains(p.name); }),
                       d->installed.end());
    for (Component *component : std::as_const(d->toUninstall))
        ComponentPrivate::get(component)->installed = false;
    d->toUninstall.clear();
    const bool ok = d->writeInstallationFiles();
    if (ok)
        d->setStatus(Success);
    Q_EMIT uninstallationFinished();
    return ok;
}

/*!
    Installs the components named in \a components, with what they need, and nothing else that is optional.
    Shows the licenses and asks whether to go on, on the standard output and input, unless
    setAutoAcceptLicenses() and setAutoConfirmCommand() were called. Returns status().

    \sa installDefaultComponentsSilently()
*/
PackageManagerCore::Status PackageManagerCore::installSelectedComponentsSilently(const QStringList &components) {
    if (!d->loaded || !isInstaller()) {
        d->fail(QStringLiteral("Components can be added only by an installer; repositories are not supported yet."));
        return d->status;
    }
    for (const QString &name : components) {
        if (componentByName(name) == nullptr) {
            d->error = QStringLiteral("There is no component called ") + name + QLatin1Char('.');
            d->setStatus(NoPackagesFound);
            return d->status;
        }
    }
    for (Component *component : std::as_const(d->components)) {
        if (!component->forcedInstallation() && !component->isEssential())
            d->setSelected(component, false);
    }
    for (const QString &name : components)
        selectComponent(name);
    return d->installChosen();
}

/*!
    Installs the components that are selected when the installer starts: those marked \c{<Default>} and those
    that are always installed. Asks as installSelectedComponentsSilently() does. Returns status().
*/
PackageManagerCore::Status PackageManagerCore::installDefaultComponentsSilently() {
    if (!d->loaded || !isInstaller()) {
        d->fail(QStringLiteral("Components can be added only by an installer; repositories are not supported yet."));
        return d->status;
    }
    return d->installChosen();
}

/*!
    Removes the installed components named in \a components, and those that depend on them, after asking whether
    to go on. Returns status(). Only a maintenance tool can do this.
*/
PackageManagerCore::Status PackageManagerCore::uninstallComponentsSilently(const QStringList &components) {
    if (!d->loaded || isInstaller()) {
        d->fail(QStringLiteral("This is not the maintenance tool of an installation."));
        return d->status;
    }
    if (components.isEmpty()) {
        d->fail(QStringLiteral("No components were named."));
        return d->status;
    }
    for (const QString &name : components) {
        const Component *component = componentByName(name);
        if (component == nullptr || !component->isInstalled()) {
            d->error = name + QStringLiteral(" is not installed.");
            d->setStatus(NoPackagesFound);
            return d->status;
        }
    }
    for (const QString &name : components)
        deselectComponent(name);
    if (!calculateComponentsToUninstall())
        return d->status;
    QStringList names;
    for (const Component *component : std::as_const(d->toUninstall))
        names.append(component->name());
    print(QStringLiteral("Removing: ") + names.join(QStringLiteral(", ")) + QLatin1Char('\n'));
    if (!d->confirm(QStringLiteral("Do you want to continue?"))) {
        d->error = QStringLiteral("Canceled.");
        d->setStatus(Canceled);
        return d->status;
    }
    runPackageUpdater();
    return d->status;
}

/*!
    Removes the installation with runUninstaller(), after asking whether to go on. Returns status().
*/
PackageManagerCore::Status PackageManagerCore::removeInstallationSilently() {
    if (!d->loaded || isInstaller()) {
        d->fail(QStringLiteral("This is not the maintenance tool of an installation."));
        return d->status;
    }
    print(QStringLiteral("Removing the installation in ") + value(QStringLiteral("TargetDir")) + QLatin1Char('\n'));
    if (!d->confirm(QStringLiteral("Do you want to continue?"))) {
        d->error = QStringLiteral("Canceled.");
        d->setStatus(Canceled);
        return d->status;
    }
    runUninstaller();
    return d->status;
}

/*!
    Prints the components that can be installed, except virtual ones, to the standard output as an
    \c{<availablepackages>} element with one \c{<package>} for each. With \a regexp only those whose name
    matches the regular expression are printed.
*/
void PackageManagerCore::listAvailablePackages(const QString &regexp) {
    const QRegularExpression pattern(regexp);
    QString out = QStringLiteral("<availablepackages>\n");
    for (const Component *component : std::as_const(d->components)) {
        if (component->isVirtual() || (!regexp.isEmpty() && !pattern.match(component->name()).hasMatch()))
            continue;
        out += QStringLiteral("    <package name=\"") + component->name().toHtmlEscaped() +
               QStringLiteral("\" displayname=\"") + component->displayName().toHtmlEscaped() +
               QStringLiteral("\" version=\"") + component->value(QStringLiteral("Version")).toHtmlEscaped() +
               QStringLiteral("\"/>\n");
    }
    print(out + QStringLiteral("</availablepackages>\n"));
}

/*!
    Prints the installed components to the standard output as a \c{<localpackages>} element with one
    \c{<package>} for each. With \a regexp only those whose name matches the regular expression are printed.
*/
void PackageManagerCore::listInstalledPackages(const QString &regexp) {
    const QRegularExpression pattern(regexp);
    QString out = QStringLiteral("<localpackages>\n");
    for (const InstalledPackage &package : std::as_const(d->installed)) {
        if (!regexp.isEmpty() && !pattern.match(package.name).hasMatch())
            continue;
        out += QStringLiteral("    <package name=\"") + package.name.toHtmlEscaped() +
               QStringLiteral("\" displayname=\"") + package.title.toHtmlEscaped() + QStringLiteral("\" version=\"") +
               package.version.toHtmlEscaped() + QStringLiteral("\"/>\n");
    }
    print(out + QStringLiteral("</localpackages>\n"));
}

/*!
    Takes the licenses as accepted, so that the functions that end in \c Silently do not ask.
*/
void PackageManagerCore::setAutoAcceptLicenses() { d->autoAcceptLicenses = true; }

/*!
    Returns \c true if setAutoAcceptLicenses() was called; otherwise returns \c false.
*/
bool PackageManagerCore::autoAcceptLicenses() const { return d->autoAcceptLicenses; }

/*!
    Takes the answer to "Do you want to continue?" as yes, so that the functions that end in \c Silently do not
    ask.
*/
void PackageManagerCore::setAutoConfirmCommand() { d->autoConfirm = true; }

/*!
    If \a purge is \c true, runUninstaller() removes the target directory with everything in it, also files that
    the installer did not put there. It refuses for a home directory and for a directory right below the root.
*/
void PackageManagerCore::setPurge(bool purge) { d->purge = purge; }

/*!
    Sets status() to \c Canceled: the user gave up.
*/
void PackageManagerCore::setCanceled() {
    d->error = QStringLiteral("Canceled.");
    d->setStatus(Canceled);
}

/*!
    Returns the directory of the installation, the variable \c TargetDir.
*/
QString PackageManagerCore::targetDir() const { return value(QStringLiteral("TargetDir")); }

/*!
    Returns the path of the maintenance tool in the target directory.
*/
QString PackageManagerCore::maintenanceToolName() const {
    return d->installationPath(d->settings.maintenanceToolName());
}

/*!
    Returns \c true if \a filePath exists; otherwise returns \c false.
*/
bool PackageManagerCore::fileExists(const QString &filePath) const { return QFileInfo::exists(filePath); }

/*!
    Returns the value of the environment variable \a name, or an empty string.
*/
QString PackageManagerCore::environmentVariable(const QString &name) const {
    return qEnvironmentVariable(name.toUtf8().constData());
}

/*!
    Returns what the package manager has done.

    \sa error()
*/
PackageManagerCore::Status PackageManagerCore::status() const { return d->status; }

/*!
    Returns a text that says why the last action failed, or an empty string.
*/
QString PackageManagerCore::error() const { return d->error; }

/*!
    Compares the versions \a left and \a right part by part, the parts separated by dots, dashes and
    underscores; parts that are numbers are compared as numbers. Returns a negative number if \a left is older,
    a positive one if it is newer, and 0 if they are the same. A version with more parts is newer than its start:
    1.0.1 is newer than 1.0.
*/
int PackageManagerCore::compareVersions(const QString &left, const QString &right) {
    static const QRegularExpression separator(QStringLiteral("[._-]"));
    const QStringList a = left.trimmed().split(separator);
    const QStringList b = right.trimmed().split(separator);
    for (qsizetype i = 0; i < std::max(a.size(), b.size()); ++i) {
        if (i >= a.size())
            return -1;
        if (i >= b.size())
            return 1;
        bool aNumber = false;
        bool bNumber = false;
        const qlonglong an = a.at(i).toLongLong(&aNumber);
        const qlonglong bn = b.at(i).toLongLong(&bNumber);
        if (aNumber && bNumber) {
            if (an != bn)
                return an < bn ? -1 : 1;
        } else {
            const int order = a.at(i).compare(b.at(i));
            if (order != 0)
                return order < 0 ? -1 : 1;
        }
    }
    return 0;
}

/*!
    Returns \c true if \a version meets \a requirement: a version that may start with \c{=}, \c{>}, \c{<},
    \c{>=} or \c{<=}, as in the \c{<Dependencies>} of a package. Without a sign the versions have to be the same.
*/
bool PackageManagerCore::versionMatches(const QString &version, const QString &requirement) {
    QString wanted = requirement.trimmed();
    QString sign = QStringLiteral("=");
    for (const char *candidate : {">=", "<=", "=", ">", "<"}) {
        if (wanted.startsWith(QLatin1String(candidate))) {
            sign = QLatin1String(candidate);
            wanted = wanted.mid(sign.size()).trimmed();
            break;
        }
    }
    const int order = compareVersions(version, wanted);
    if (sign == QLatin1String(">="))
        return order >= 0;
    if (sign == QLatin1String("<="))
        return order <= 0;
    if (sign == QLatin1String(">"))
        return order > 0;
    if (sign == QLatin1String("<"))
        return order < 0;
    return order == 0;
}

/*!
    \fn void QInstaller::PackageManagerCore::statusChanged(QInstaller::PackageManagerCore::Status status)

    This signal is emitted when status() changes to \a status.
*/

/*!
    \fn void QInstaller::PackageManagerCore::installationStarted()

    This signal is emitted when runInstaller() starts to install.
*/

/*!
    \fn void QInstaller::PackageManagerCore::installationFinished()

    This signal is emitted when runInstaller() is done, whether it succeeded or not.
*/

/*!
    \fn void QInstaller::PackageManagerCore::uninstallationStarted()

    This signal is emitted when components start to be removed.
*/

/*!
    \fn void QInstaller::PackageManagerCore::uninstallationFinished()

    This signal is emitted when the removal of components is done.
*/

/*!
    \fn void QInstaller::PackageManagerCore::installationInterrupted()

    This signal is emitted when an installation failed and was undone.
*/

/*!
    \fn void QInstaller::PackageManagerCore::componentAdded(QInstaller::Component *component)

    This signal is emitted when \a component has been read and added.
*/

/*!
    \fn void QInstaller::PackageManagerCore::valueChanged(const QString &key, const QString &value)

    This signal is emitted when setValue() changes the variable \a key to \a value.
*/

/*!
    \fn void QInstaller::PackageManagerCore::titleMessageChanged(const QString &title)

    This signal is emitted when the installer starts on another component; \a title says which.
*/

/*!
    \fn void QInstaller::PackageManagerCore::detailTextChanged(const QString &text)

    This signal is emitted for each step of an installation or removal, with a line of \a text that describes it,
    such as the file being extracted. The lines also go into \c InstallationLog.txt.
*/

} // namespace QInstaller

#include "moc_packagemanagercore.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
