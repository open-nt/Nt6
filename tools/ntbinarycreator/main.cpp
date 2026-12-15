// MIT License - see LICENSE
//
// ntbinarycreator: makes an installer from a configuration file and packages directories, as binarycreator of the
// Qt Installer Framework does. The installer is a copy of ntinstallerbase with the data behind it: the
// configuration, the meta data of the packages and their archives.
#include "archive_p.h"
#include "binarycontent_p.h"
#include "packageinfo_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qtemporarydir.h>
#include <QtInstaller/settings.h>

#include <cstdio>

using namespace QInstaller;

namespace {

void out(FILE *stream, const QString &text) { std::fputs((text + QLatin1Char('\n')).toUtf8().constData(), stream); }

int fail(const QString &text) {
    out(stderr, QStringLiteral("ntbinarycreator: ") + text);
    return 1;
}

void usage(FILE *stream) {
    out(stream,
        QStringLiteral("Usage: ntbinarycreator [options] <installer>\n\n"
                       "Options:\n"
                       "  -c, --config <file>            The configuration file, config.xml.\n"
                       "  -p, --packages <directory>     A packages directory; may be given several times.\n"
                       "  -t, --template <file>          The program to put the data behind (default: ntinstallerbase\n"
                       "                                 beside this program).\n"
                       "  -f, --offline-only             Make an offline installer (the only kind so far).\n"
                       "  -n, --online-only              Not supported yet: needs repositories.\n"
                       "  -i, --include <packages>       Take only these packages, separated by commas.\n"
                       "  -e, --exclude <packages>       Leave out these packages, separated by commas.\n"
                       "  --af, --archive-format <f>     ") +
            Archive::supportedFormats().join(QStringLiteral(", ")) + QStringLiteral(" (default: ") +
            Archive::suffix(Archive::defaultFormat()) +
            QStringLiteral(")\n"
                           "  --ac, --compression <level>    0 to 9 (default: that of the format)\n"
                           "  -v, --verbose                  Print what is done.\n"
                           "  -h, --help                     Print this help."));
}

QStringList commaList(const QString &text) {
    QStringList result;
    const QStringList parts = text.split(QLatin1Char(','));
    for (const QString &part : parts) {
        if (!part.trimmed().isEmpty())
            result.append(part.trimmed());
    }
    return result;
}

} // namespace

int main(int argc, char **argv) {
    const QCoreApplication app(argc, argv);
    const QStringList arguments = QCoreApplication::arguments();
    QString config;
    QString stub = QCoreApplication::applicationDirPath() + QStringLiteral("/ntinstallerbase");
    QString target;
    QStringList packages;
    QStringList include;
    QStringList exclude;
    Archive::Format format = Archive::defaultFormat();
    int level = -1;
    bool verbose = false;
    for (qsizetype i = 1; i < arguments.size(); ++i) {
        const QString &a = arguments.at(i);
        const auto is = [&](const char *shortName, const char *longName) {
            return a == QLatin1String(shortName) || a == QLatin1String(longName);
        };
        if (is("-h", "--help")) {
            usage(stdout);
            return 0;
        }
        if (is("-f", "--offline-only")) {
            continue;
        }
        if (is("-n", "--online-only"))
            return fail(QStringLiteral("online installers need repositories, which are not supported yet."));
        if (is("-v", "--verbose")) {
            verbose = true;
            continue;
        }
        if (is("-c", "--config") || is("-p", "--packages") || is("-t", "--template") || is("-i", "--include") ||
            is("-e", "--exclude") || is("--af", "--archive-format") || is("--ac", "--compression")) {
            if (++i >= arguments.size())
                return fail(a + QStringLiteral(" needs a value."));
            const QString &value = arguments.at(i);
            if (is("-c", "--config")) {
                config = value;
            } else if (is("-p", "--packages")) {
                packages.append(value);
            } else if (is("-t", "--template")) {
                stub = value;
            } else if (is("-i", "--include")) {
                include += commaList(value);
            } else if (is("-e", "--exclude")) {
                exclude += commaList(value);
            } else if (is("--af", "--archive-format")) {
                format = Archive::formatFromString(value);
                if (format == Archive::SevenZip)
                    return fail(QStringLiteral("7z archives are not written; use ") +
                                Archive::supportedFormats().join(QStringLiteral(", ")) + QLatin1Char('.'));
                if (!Archive::isSupported(format))
                    return fail(QStringLiteral("unknown archive format ") + value + QStringLiteral("; there are ") +
                                Archive::supportedFormats().join(QStringLiteral(", ")) + QLatin1Char('.'));
            } else {
                level = value.toInt();
            }
            continue;
        }
        if (a.startsWith(QLatin1Char('-')))
            return fail(QStringLiteral("unknown option ") + a);
        if (!target.isEmpty())
            return fail(QStringLiteral("more than one installer was named."));
        target = a;
    }
    if (config.isEmpty() || packages.isEmpty() || target.isEmpty()) {
        usage(stderr);
        return 1;
    }

    QString error;
    const QString configDirectory = QFileInfo(config).absolutePath();
    const Settings settings = Settings::fromFileAndPrefix(config, configDirectory, &error);
    if (!settings.isValid())
        return fail(error);
    QList<PackageSource> sources;
    if (!readPackageSources(packages, include, exclude, &sources, &error))
        return fail(error);

    const QTemporaryDir work;
    if (!work.isValid())
        return fail(QStringLiteral("cannot make a temporary directory."));
    QList<PackageInfo> infos;
    for (PackageSource &source : sources) {
        if (verbose)
            out(stdout, QStringLiteral("Packing ") + source.info.name());
        if (!createPackageArchives(&source, format, level, work.path(), &error))
            return fail(error);
        infos.append(source.info);
    }

    // The stub may itself be an installer: only the program in front of its data is taken.
    qint64 stubSize = QFileInfo(stub).size();
    {
        BinaryContent existing;
        QString ignored;
        if (existing.open(stub, &ignored))
            stubSize = existing.stubSize();
    }
    QFile in(stub);
    if (!in.open(QIODevice::ReadOnly))
        return fail(QStringLiteral("cannot read the installer program ") + stub + QStringLiteral(" (see --template)."));
    const QString partial = target + QStringLiteral(".part");
    QFile file(partial);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return fail(QStringLiteral("cannot write ") + partial);
    const auto giveUp = [&](const QString &text) {
        file.close();
        QFile::remove(partial);
        return fail(text);
    };
    if (file.write(in.read(stubSize)) != stubSize)
        return giveUp(QStringLiteral("cannot write ") + partial);

    BinaryContent::Writer writer(&file);
    if (!writer.addFile(QStringLiteral("config/config.xml"), config))
        return giveUp(writer.errorString());
    const QStringList fileKeys = Settings::fileKeys();
    for (const QString &key : fileKeys) {
        const QString name = settings.value(key).toString();
        if (name.isEmpty())
            continue;
        if (QDir::isAbsolutePath(name) || QDir::cleanPath(name).startsWith(QLatin1String("..")))
            return giveUp(QStringLiteral("<") + key +
                          QStringLiteral("> must name a file below the directory of config.xml: ") + name);
        if (!writer.addFile(QStringLiteral("config/") + QDir::cleanPath(name),
                            configDirectory + QLatin1Char('/') + name))
            return giveUp(writer.errorString());
    }
    if (!writer.addData(QStringLiteral("metadata/Updates.xml"),
                        writeUpdatesXml(settings.applicationName(), settings.version(), infos)))
        return giveUp(writer.errorString());
    for (const PackageSource &source : std::as_const(sources)) {
        const QString name = source.info.name();
        const QStringList meta = metaFiles(source);
        for (const QString &metaFile : meta) {
            if (!writer.addFile(QStringLiteral("metadata/") + name + QLatin1Char('/') + metaFile,
                                source.directory + QStringLiteral("/meta/") + metaFile))
                return giveUp(writer.errorString());
        }
        for (const QString &archive : std::as_const(source.info.archives)) {
            const QString archiveName = name + QLatin1Char('/') + source.info.version() + archive;
            if (!writer.addFile(QStringLiteral("archives/") + archiveName,
                                work.path() + QLatin1Char('/') + archiveName))
                return giveUp(writer.errorString());
        }
    }
    if (!writer.finish())
        return giveUp(writer.errorString());
    file.close();
    QFile::setPermissions(partial, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadGroup |
                                       QFile::ExeGroup | QFile::ReadOther | QFile::ExeOther);
    QFile::remove(target);
    if (!QFile::rename(partial, target))
        return giveUp(QStringLiteral("cannot write ") + target);
    if (verbose)
        out(stdout, QStringLiteral("Wrote ") + target);
    return 0;
}
