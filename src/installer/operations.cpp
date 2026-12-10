// MIT License - see LICENSE
//
// The operations that come with Nt Installer. Their names and arguments are those the Qt Installer Framework
// documents; see the class comment of QInstaller::Operation.
#include "packagemanagercore_p.h"

#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qprocess.h>
#include <QtCore/qregularexpression.h>
#include <QtCore/qsettings.h>
#include <QtCore/qtemporarydir.h>

#include <algorithm>
#include <climits>

namespace QInstaller {

namespace {

QString nextBackup(PackageManagerCore *core) {
    if (core != nullptr)
        return PackageManagerCorePrivate::get(core)->nextBackupFile();
    // an operation without a package manager: a directory for this process, removed when it ends
    static QTemporaryDir directory;
    static int counter = 0;
    return directory.path() + QLatin1Char('/') + QString::number(++counter);
}

bool removeAny(const QString &path) {
    const QFileInfo info(path);
    if (!info.exists() && !info.isSymLink())
        return true;
    if (info.isDir() && !info.isSymLink())
        return QDir(path).removeRecursively();
    return QFile::remove(path);
}

// Removes what an operation wrote, the last first; a directory goes only when it is empty.
void removeCreated(const QStringList &paths) {
    for (qsizetype i = paths.size() - 1; i >= 0; --i) {
        const QFileInfo info(paths.at(i));
        if (info.isDir() && !info.isSymLink())
            QDir().rmdir(paths.at(i));
        else if (info.exists() || info.isSymLink())
            QFile::remove(paths.at(i));
    }
}

// An operation that changes one file and puts the old one back when it is undone.
class FileOperation : public Operation {
public:
    using Operation::Operation;

protected:
    // Keeps a copy of path, if it is there.
    void backupFile(const QString &path) {
        clearValue(QStringLiteral("backup"));
        setValue(QStringLiteral("existed"), QFileInfo::exists(path) ? QStringLiteral("true") : QStringLiteral("false"));
        if (!QFileInfo(path).isFile())
            return;
        const QString backup = nextBackup(packageManager());
        if (QFile::copy(path, backup))
            setValue(QStringLiteral("backup"), backup);
    }
    // Puts the copy back; without one, removes path if the operation made it.
    bool restoreFile(const QString &path) {
        const QString backup = value(QStringLiteral("backup")).toString();
        if (!backup.isEmpty() && QFileInfo::exists(backup)) {
            removeAny(path);
            const bool ok = QFile::copy(backup, path);
            QFile::remove(backup);
            return ok;
        }
        if (value(QStringLiteral("existed")).toString() == QLatin1String("false"))
            return removeAny(path);
        return true;
    }
    bool failed(const QString &text) {
        setError(UserDefinedError, text);
        return false;
    }
    static bool readAll(const QString &path, QByteArray *data) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            return false;
        *data = file.readAll();
        return true;
    }
    static bool writeAll(const QString &path, const QByteArray &data) {
        QFile file(path);
        return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(data) == data.size();
    }
};

class CopyOperation : public FileOperation {
public:
    explicit CopyOperation(PackageManagerCore *core) : FileOperation(core) { setName(QStringLiteral("Copy")); }
    void backup() override {
        if (arguments().size() == 2)
            backupFile(destination());
    }
    bool performOperation() override {
        if (!checkArgumentCount(2, 2, QStringLiteral("<source filename> <destination filename>")))
            return false;
        const QString target = destination();
        if (QFileInfo::exists(target) && !QFile::remove(target))
            return failed(QStringLiteral("Cannot replace ") + target);
        if (!QFile::copy(arguments().at(0), target))
            return failed(QStringLiteral("Cannot copy ") + arguments().at(0) + QStringLiteral(" to ") + target);
        return true;
    }
    bool undoOperation() override {
        if (arguments().size() != 2)
            return false;
        const QString target = destination();
        if (!removeAny(target))
            return failed(QStringLiteral("Cannot remove ") + target);
        return restoreFile(target);
    }

private:
    QString destination() const {
        const QFileInfo info(arguments().at(1));
        return info.isDir() ? info.absoluteFilePath() + QLatin1Char('/') + QFileInfo(arguments().at(0)).fileName()
                            : arguments().at(1);
    }
};

class MoveOperation : public FileOperation {
public:
    MoveOperation(PackageManagerCore *core, bool simple) : FileOperation(core), m_simple(simple) {
        setName(simple ? QStringLiteral("SimpleMoveFile") : QStringLiteral("Move"));
    }
    void backup() override {
        if (arguments().size() == 2 && !m_simple)
            backupFile(arguments().at(1));
    }
    bool performOperation() override {
        if (!checkArgumentCount(2, 2, QStringLiteral("<source filename> <destination filename>")))
            return false;
        return move(arguments().at(0), arguments().at(1));
    }
    bool undoOperation() override {
        if (arguments().size() != 2)
            return false;
        if (!move(arguments().at(1), arguments().at(0)))
            return false;
        if (!m_simple)
            restoreFile(arguments().at(1));
        return true;
    }

private:
    bool move(const QString &from, const QString &to) {
        if (QFileInfo::exists(to) && !QFile::remove(to))
            return failed(QStringLiteral("Cannot replace ") + to);
        if (QFile::rename(from, to))
            return true;
        if (QFile::copy(from, to) && QFile::remove(from))
            return true;
        return failed(QStringLiteral("Cannot move ") + from + QStringLiteral(" to ") + to);
    }
    bool m_simple;
};

class DeleteOperation : public FileOperation {
public:
    explicit DeleteOperation(PackageManagerCore *core) : FileOperation(core) { setName(QStringLiteral("Delete")); }
    void backup() override {
        if (arguments().size() == 1)
            backupFile(arguments().at(0));
    }
    bool performOperation() override {
        if (!checkArgumentCount(1, 1, QStringLiteral("<filename>")))
            return false;
        const QString path = arguments().at(0);
        if ((QFileInfo::exists(path) || QFileInfo(path).isSymLink()) && !QFile::remove(path))
            return failed(QStringLiteral("Cannot delete ") + path);
        return true;
    }
    bool undoOperation() override {
        const QString backup = value(QStringLiteral("backup")).toString();
        if (arguments().size() != 1 || backup.isEmpty() || !QFileInfo::exists(backup))
            return true;
        return restoreFile(arguments().at(0));
    }
};

class MkdirOperation : public Operation {
public:
    explicit MkdirOperation(PackageManagerCore *core) : Operation(core) { setName(QStringLiteral("Mkdir")); }
    bool performOperation() override {
        if (!checkArgumentCount(1, 1, QStringLiteral("<path>")))
            return false;
        // remember each directory that is made, so that undoing removes those and no other
        QStringList made;
        QString dir = QDir::cleanPath(QDir(arguments().at(0)).absolutePath());
        while (!dir.isEmpty() && !QFileInfo::exists(dir)) {
            made.prepend(dir);
            const QString parent = QFileInfo(dir).absolutePath();
            if (parent == dir)
                break;
            dir = parent;
        }
        if (!QDir().mkpath(arguments().at(0))) {
            setError(UserDefinedError, QStringLiteral("Cannot create the directory ") + arguments().at(0));
            return false;
        }
        setValue(QStringLiteral("made"), made);
        return true;
    }
    bool undoOperation() override {
        removeCreated(value(QStringLiteral("made")).toStringList());
        return true;
    }
};

class RmdirOperation : public Operation {
public:
    explicit RmdirOperation(PackageManagerCore *core) : Operation(core) { setName(QStringLiteral("Rmdir")); }
    bool performOperation() override {
        if (!checkArgumentCount(1, 1, QStringLiteral("<path>")))
            return false;
        const QString path = arguments().at(0);
        if (!QFileInfo(path).isDir()) {
            setError(UserDefinedError,
                     QStringLiteral("Cannot remove the directory ") + path + QStringLiteral(": it is not there."));
            return false;
        }
        if (!QDir().rmdir(path)) {
            setError(UserDefinedError,
                     QStringLiteral("Cannot remove the directory ") + path + QStringLiteral(": it is not empty."));
            return false;
        }
        return true;
    }
    bool undoOperation() override { return arguments().size() == 1 && QDir().mkpath(arguments().at(0)); }
};

// AppendFile, PrependFile, Replace and LineReplace: read a file, change the text, write it.
class EditOperation : public FileOperation {
public:
    enum Kind { Append, Prepend, Replace, LineReplace };
    EditOperation(PackageManagerCore *core, Kind kind) : FileOperation(core), m_kind(kind) {
        static const char *const names[] = {"AppendFile", "PrependFile", "Replace", "LineReplace"};
        setName(QLatin1String(names[kind]));
    }
    void backup() override {
        if (!arguments().isEmpty())
            backupFile(arguments().at(0));
    }
    bool performOperation() override {
        const bool counted =
            m_kind == Replace
                ? checkArgumentCount(3, 4, QStringLiteral("<file> <search> <replace> [mode=string|regex]"))
            : m_kind == LineReplace
                ? checkArgumentCount(3, 3, QStringLiteral("<file> <search string> <replace string>"))
                : checkArgumentCount(2, 2, QStringLiteral("<filename> <text>"));
        if (!counted)
            return false;
        const QString path = arguments().at(0);
        QByteArray data;
        const bool exists = readAll(path, &data);
        if (!exists && (m_kind == Replace || m_kind == LineReplace))
            return failed(QStringLiteral("Cannot read ") + path);
        QString text = QString::fromUtf8(data);
        switch (m_kind) {
        case Append:
            text += arguments().at(1);
            break;
        case Prepend:
            text.prepend(arguments().at(1));
            break;
        case Replace: {
            const QString mode = arguments().size() > 3 ? arguments().at(3) : QStringLiteral("string");
            if (mode == QLatin1String("regex") || mode == QLatin1String("mode=regex"))
                text.replace(QRegularExpression(arguments().at(1)), arguments().at(2));
            else
                text.replace(arguments().at(1), arguments().at(2));
            break;
        }
        case LineReplace: {
            QStringList lines = text.split(QLatin1Char('\n'));
            for (QString &line : lines) {
                if (line.trimmed().startsWith(arguments().at(1)))
                    line = arguments().at(2);
            }
            text = lines.join(QLatin1Char('\n'));
            break;
        }
        }
        if (!writeAll(path, text.toUtf8()))
            return failed(QStringLiteral("Cannot write ") + path);
        return true;
    }
    bool undoOperation() override { return !arguments().isEmpty() && restoreFile(arguments().at(0)); }

private:
    Kind m_kind;
};

// Execute and ConsumeOutput.
class ExecuteOperation : public Operation {
public:
    ExecuteOperation(PackageManagerCore *core, bool consume) : Operation(core), m_consume(consume) {
        setName(consume ? QStringLiteral("ConsumeOutput") : QStringLiteral("Execute"));
    }
    bool performOperation() override {
        QStringList command = arguments();
        if (m_consume) {
            if (!checkArgumentCount(
                    2, INT_MAX,
                    QStringLiteral("<to be saved installer key name> <executable> [argument1] [argument2] [...]")))
                return false;
            const QString key = command.takeFirst();
            QByteArray output;
            if (!run(command, &output))
                return false;
            if (packageManager() != nullptr)
                packageManager()->setValue(key, QString::fromUtf8(output));
            return true;
        }
        if (!checkArgumentCount(
                1, INT_MAX,
                QStringLiteral("[{exit codes}] <program> [arguments...] [UNDOEXECUTE <program> [arguments...]]")))
            return false;
        const qsizetype undo = command.indexOf(QStringLiteral("UNDOEXECUTE"));
        if (undo >= 0)
            command = command.mid(0, undo);
        return run(command, nullptr);
    }
    bool undoOperation() override {
        if (m_consume)
            return true;
        const qsizetype undo = arguments().indexOf(QStringLiteral("UNDOEXECUTE"));
        if (undo < 0)
            return true;
        QStringList command = arguments().mid(undo + 1);
        // the options of the operation stand before UNDOEXECUTE and hold for both commands
        for (const QString &argument : arguments().mid(0, undo)) {
            if (argument.startsWith(QLatin1String("workingdirectory=")))
                command.append(argument);
        }
        return command.isEmpty() || run(command, nullptr);
    }

private:
    bool run(QStringList command, QByteArray *output) {
        QList<int> codes = {0};
        QString workingDirectory;
        QString errorMessage;
        if (!command.isEmpty() && command.first().startsWith(QLatin1Char('{')) &&
            command.first().endsWith(QLatin1Char('}'))) {
            codes.clear();
            const QString list = command.takeFirst();
            const QStringList parts = list.mid(1, list.size() - 2).split(QLatin1Char(','));
            for (const QString &part : parts) {
                bool ok = false;
                const int code = part.trimmed().toInt(&ok);
                if (ok)
                    codes.append(code);
            }
        }
        for (qsizetype i = command.size() - 1; i >= 0; --i) {
            if (command.at(i).startsWith(QLatin1String("workingdirectory=")))
                workingDirectory = command.takeAt(i).mid(17);
            else if (command.at(i).startsWith(QLatin1String("errormessage=")))
                errorMessage = command.takeAt(i).mid(13);
        }
        if (command.isEmpty()) {
            setError(InvalidArguments,
                     QStringLiteral("Invalid arguments in ") + name() + QStringLiteral(": no program."));
            return false;
        }
        const QString program = command.takeFirst();
        QProcess process;
        if (!workingDirectory.isEmpty())
            process.setWorkingDirectory(workingDirectory);
        process.setProcessChannelMode(output != nullptr ? QProcess::SeparateChannels : QProcess::ForwardedChannels);
        process.start(program, command);
        if (!process.waitForStarted(-1)) {
            setError(UserDefinedError, errorMessage.isEmpty() ? QStringLiteral("Cannot start ") + program +
                                                                    QLatin1String(": ") + process.errorString()
                                                              : errorMessage);
            return false;
        }
        process.closeWriteChannel();
        process.waitForFinished(-1);
        if (output != nullptr)
            *output = process.readAllStandardOutput();
        if (process.exitStatus() != QProcess::NormalExit || !codes.contains(process.exitCode())) {
            setError(UserDefinedError,
                     errorMessage.isEmpty()
                         ? program + QStringLiteral(" failed with the exit code ") + QString::number(process.exitCode())
                         : errorMessage);
            return false;
        }
        return true;
    }
    bool m_consume;
};

class ExtractOperation : public Operation {
public:
    explicit ExtractOperation(PackageManagerCore *core) : Operation(core) { setName(QStringLiteral("Extract")); }
    bool performOperation() override {
        if (!checkArgumentCount(2, 2, QStringLiteral("<archive> <target directory>")))
            return false;
        Archive::Source source;
        QFile file;
        QString error;
        QStringList created;
        bool ok = false;
        if (packageManager() != nullptr) {
            ok = PackageManagerCorePrivate::get(packageManager())
                     ->openArchive(arguments().at(0), &source, &file, &error);
        } else {
            file.setFileName(arguments().at(0));
            ok = file.open(QIODevice::ReadOnly);
            source.device = &file;
            if (!ok)
                error = QStringLiteral("Cannot read ") + arguments().at(0);
        }
        PackageManagerCore *core = packageManager();
        ok = ok && Archive::extract(source, arguments().at(1), &created, &error, [core](const QString &path) {
                 if (core != nullptr)
                     PackageManagerCorePrivate::get(core)->detail(QStringLiteral("Extracting ") + path);
             });
        setValue(QStringLiteral("files"), created);
        if (!ok)
            setError(UserDefinedError,
                     QStringLiteral("Cannot extract ") + arguments().at(0) + QLatin1String(": ") + error);
        return ok;
    }
    bool undoOperation() override {
        removeCreated(value(QStringLiteral("files")).toStringList());
        return true;
    }
};

class CreateLinkOperation : public Operation {
public:
    explicit CreateLinkOperation(PackageManagerCore *core) : Operation(core) { setName(QStringLiteral("CreateLink")); }
    bool performOperation() override {
        if (!checkArgumentCount(2, 2, QStringLiteral("<link path> <target path>")))
            return false;
        const QString link = arguments().at(0);
        if (QFileInfo(link).isSymLink())
            QFile::remove(link);
        if (!QFile::link(arguments().at(1), link)) {
            setError(UserDefinedError, QStringLiteral("Cannot create the link ") + link);
            return false;
        }
        return true;
    }
    bool undoOperation() override {
        if (arguments().size() == 2 && QFileInfo(arguments().at(0)).isSymLink())
            QFile::remove(arguments().at(0));
        return true;
    }
};

class CopyDirectoryOperation : public Operation {
public:
    explicit CopyDirectoryOperation(PackageManagerCore *core) : Operation(core) {
        setName(QStringLiteral("CopyDirectory"));
    }
    bool performOperation() override {
        if (!checkArgumentCount(2, 3, QStringLiteral("<source path> <target path> [forceOverwrite]")))
            return false;
        const bool overwrite = arguments().size() > 2 && arguments().at(2) == QLatin1String("forceOverwrite");
        if (!QFileInfo(arguments().at(0)).isDir()) {
            setError(InvalidArguments, QStringLiteral("Invalid arguments in CopyDirectory: ") + arguments().at(0) +
                                           QStringLiteral(" is not a directory."));
            return false;
        }
        QStringList created;
        const bool ok = copy(arguments().at(0), arguments().at(1), overwrite, &created);
        setValue(QStringLiteral("files"), created);
        return ok;
    }
    bool undoOperation() override {
        removeCreated(value(QStringLiteral("files")).toStringList());
        return true;
    }

private:
    bool copy(const QString &from, const QString &to, bool overwrite, QStringList *created) {
        if (!QFileInfo::exists(to)) {
            if (!QDir().mkpath(to)) {
                setError(UserDefinedError, QStringLiteral("Cannot create the directory ") + to);
                return false;
            }
            created->append(to);
        }
        const QFileInfoList entries =
            QDir(from).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo &entry : entries) {
            const QString target = to + QLatin1Char('/') + entry.fileName();
            if (entry.isSymLink()) {
                if (QFileInfo(target).isSymLink() && overwrite)
                    QFile::remove(target);
                if (QFile::link(entry.readSymLink(), target))
                    created->append(target);
            } else if (entry.isDir()) {
                if (!copy(entry.absoluteFilePath(), target, overwrite, created))
                    return false;
            } else {
                if (QFileInfo::exists(target)) {
                    if (!overwrite) {
                        setError(UserDefinedError, target + QStringLiteral(" exists already."));
                        return false;
                    }
                    QFile::remove(target);
                }
                if (!QFile::copy(entry.absoluteFilePath(), target)) {
                    setError(UserDefinedError, QStringLiteral("Cannot copy ") + entry.absoluteFilePath() +
                                                   QStringLiteral(" to ") + target);
                    return false;
                }
                created->append(target);
            }
        }
        return true;
    }
};

class SettingsOperation : public Operation {
public:
    explicit SettingsOperation(PackageManagerCore *core) : Operation(core) { setName(QStringLiteral("Settings")); }
    bool performOperation() override {
        const QString path = argumentKeyValue(QStringLiteral("path"));
        const QString method = argumentKeyValue(QStringLiteral("method"));
        const QString key = argumentKeyValue(QStringLiteral("key"));
        const QString text = argumentKeyValue(QStringLiteral("value"));
        static const QStringList methods = {QStringLiteral("set"), QStringLiteral("remove"),
                                            QStringLiteral("add_array_value"), QStringLiteral("remove_array_value")};
        if (path.isEmpty() || key.isEmpty() || !methods.contains(method)) {
            setError(
                InvalidArguments,
                QStringLiteral(
                    "Invalid arguments in Settings: path=<file> method=<set|remove|add_array_value|remove_array_value> "
                    "key=<key> [value=<value>] expected."));
            return false;
        }
        QDir().mkpath(QFileInfo(path).absolutePath());
        QSettings settings(path, QSettings::IniFormat);
        if (settings.contains(key))
            setValue(QStringLiteral("old"), settings.value(key).toStringList());
        if (method == QLatin1String("set")) {
            settings.setValue(key, text);
        } else if (method == QLatin1String("remove")) {
            settings.remove(key);
        } else {
            QStringList array = settings.value(key).toStringList();
            if (method == QLatin1String("add_array_value")) {
                if (!array.contains(text))
                    array.append(text);
            } else {
                array.removeAll(text);
            }
            settings.setValue(key, array);
        }
        settings.sync();
        return true;
    }
    bool undoOperation() override {
        const QString path = argumentKeyValue(QStringLiteral("path"));
        const QString key = argumentKeyValue(QStringLiteral("key"));
        if (path.isEmpty() || key.isEmpty() || !QFileInfo::exists(path))
            return true;
        QSettings settings(path, QSettings::IniFormat);
        if (hasValue(QStringLiteral("old"))) {
            const QStringList old = value(QStringLiteral("old")).toStringList();
            if (old.size() == 1)
                settings.setValue(key, old.first());
            else
                settings.setValue(key, old);
        } else {
            settings.remove(key);
        }
        settings.sync();
        return true;
    }
};

// Puts the license texts of a component into the Licenses directory of the installation. The arguments are the
// file names of the licenses in the component's meta data.
class LicenseOperation : public Operation {
public:
    explicit LicenseOperation(PackageManagerCore *core) : Operation(core) { setName(QStringLiteral("License")); }
    bool performOperation() override {
        PackageManagerCore *core = packageManager();
        if (core == nullptr || arguments().isEmpty())
            return true;
        const QString dir = core->value(QStringLiteral("TargetDir")) + QStringLiteral("/Licenses");
        QStringList created;
        if (!QFileInfo::exists(dir)) {
            if (!QDir().mkpath(dir)) {
                setError(UserDefinedError, QStringLiteral("Cannot create the directory ") + dir);
                return false;
            }
            created.append(dir);
        }
        for (const QString &file : arguments()) {
            QString error;
            const QByteArray text = PackageManagerCorePrivate::get(core)->metaFile(
                value(QStringLiteral("component")).toString(), file, &error);
            const QString path = dir + QLatin1Char('/') + QFileInfo(file).fileName();
            QFile out(path);
            if (!error.isEmpty() || !out.open(QIODevice::WriteOnly) || out.write(text) != text.size()) {
                setValue(QStringLiteral("files"), created);
                setError(UserDefinedError, error.isEmpty() ? QStringLiteral("Cannot write ") + path : error);
                return false;
            }
            created.append(path);
        }
        setValue(QStringLiteral("files"), created);
        return true;
    }
    bool undoOperation() override {
        removeCreated(value(QStringLiteral("files")).toStringList());
        return true;
    }
};

class MinimumProgressOperation : public Operation {
public:
    explicit MinimumProgressOperation(PackageManagerCore *core) : Operation(core) {
        setName(QStringLiteral("MinimumProgress"));
    }
    bool performOperation() override { return true; }
    bool undoOperation() override { return true; }
};

// What Component::registerPathForUninstallation() leaves behind: nothing to perform, a path to remove when undone.
class RemovePathOperation : public Operation {
public:
    explicit RemovePathOperation(PackageManagerCore *core) : Operation(core) {
        setName(QStringLiteral("NtRemovePathOnUninstall"));
    }
    bool performOperation() override { return checkArgumentCount(1, 2, QStringLiteral("<path> [wipe]")); }
    bool undoOperation() override {
        if (arguments().isEmpty())
            return true;
        const QString path = arguments().at(0);
        const QFileInfo info(path);
        if (info.isDir() && !info.isSymLink()) {
            if (arguments().size() > 1 && arguments().at(1) == QLatin1String("wipe"))
                return QDir(path).removeRecursively();
            QDir().rmdir(path);
            return true;
        }
        return removeAny(path);
    }
};

} // namespace

void registerBuiltinOperations() {
    Operation::registerOperation<CopyOperation>(QStringLiteral("Copy"));
    Operation::registerOperation(
        QStringLiteral("Move"), [](PackageManagerCore *core) -> Operation * { return new MoveOperation(core, false); });
    Operation::registerOperation(QStringLiteral("SimpleMoveFile"),
                                 [](PackageManagerCore *core) -> Operation * { return new MoveOperation(core, true); });
    Operation::registerOperation<DeleteOperation>(QStringLiteral("Delete"));
    Operation::registerOperation<MkdirOperation>(QStringLiteral("Mkdir"));
    Operation::registerOperation<RmdirOperation>(QStringLiteral("Rmdir"));
    Operation::registerOperation(QStringLiteral("AppendFile"), [](PackageManagerCore *core) -> Operation * {
        return new EditOperation(core, EditOperation::Append);
    });
    Operation::registerOperation(QStringLiteral("PrependFile"), [](PackageManagerCore *core) -> Operation * {
        return new EditOperation(core, EditOperation::Prepend);
    });
    Operation::registerOperation(QStringLiteral("Replace"), [](PackageManagerCore *core) -> Operation * {
        return new EditOperation(core, EditOperation::Replace);
    });
    Operation::registerOperation(QStringLiteral("LineReplace"), [](PackageManagerCore *core) -> Operation * {
        return new EditOperation(core, EditOperation::LineReplace);
    });
    Operation::registerOperation(QStringLiteral("Execute"), [](PackageManagerCore *core) -> Operation * {
        return new ExecuteOperation(core, false);
    });
    Operation::registerOperation(QStringLiteral("ConsumeOutput"), [](PackageManagerCore *core) -> Operation * {
        return new ExecuteOperation(core, true);
    });
    Operation::registerOperation<ExtractOperation>(QStringLiteral("Extract"));
    Operation::registerOperation<CreateLinkOperation>(QStringLiteral("CreateLink"));
    Operation::registerOperation<CopyDirectoryOperation>(QStringLiteral("CopyDirectory"));
    Operation::registerOperation<SettingsOperation>(QStringLiteral("Settings"));
    Operation::registerOperation<LicenseOperation>(QStringLiteral("License"));
    Operation::registerOperation<MinimumProgressOperation>(QStringLiteral("MinimumProgress"));
    Operation::registerOperation<RemovePathOperation>(QStringLiteral("NtRemovePathOnUninstall"));
}

} // namespace QInstaller
