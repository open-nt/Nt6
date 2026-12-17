// MIT License - see LICENSE
//
// ntmacdeployqt makes an app bundle ready to give to other Macs, as Qt's macdeployqt does: it copies into the bundle's
// Contents/Frameworks the libraries that the program needs and that macOS does not have, points the program at those
// copies, signs the bundle, and with -dmg packs it into a compressed .dmg disk image that has a link to /Applications
// beside the app. Nt's libraries are static, so a program built against Nt needs only the libraries that Nt itself
// found outside the system (such as libjpeg from Homebrew); see doc/macos.h.
//
// It runs the tools of macOS and of the Xcode command line tools: otool, install_name_tool, codesign, plutil, ditto
// and hdiutil.
#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qprocess.h>
#include <QtCore/qstringlist.h>

#include <cstdio>

#include <limits.h>
#include <unistd.h>

#ifndef NT_VERSION_STRING
#define NT_VERSION_STRING QT_VERSION_STR
#endif

namespace {

int g_verbose = 1;

void say(int level, const QString &text) {
    if (g_verbose >= level)
        std::fprintf(stdout, "%s\n", text.toLocal8Bit().constData());
}

void warn(const QString &text) { std::fprintf(stderr, "ntmacdeployqt: %s\n", text.toLocal8Bit().constData()); }

// Runs a tool and returns its exit code; `output`, when given, receives what it printed on its standard output.
int run(const QString &program, const QStringList &arguments, QByteArray *output = nullptr) {
    say(3, QStringLiteral("  $ %1 %2").arg(program, arguments.join(QLatin1Char(' '))));
    QProcess process;
    process.start(program, arguments);
    if (!process.waitForStarted(-1)) {
        warn(QStringLiteral("cannot run %1").arg(program));
        return -1;
    }
    process.waitForFinished(-1);
    const QByteArray out = process.readAllStandardOutput();
    const QByteArray err = process.readAllStandardError();
    if (output)
        *output = out;
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        warn(QStringLiteral("%1 failed: %2").arg(program, QString::fromLocal8Bit(err).trimmed()));
        return process.exitCode() != 0 ? process.exitCode() : -1;
    }
    if (!err.isEmpty())
        say(2, QString::fromLocal8Bit(err).trimmed());
    return 0;
}

struct Options {
    QString bundle;
    QStringList executables;
    QStringList libraryPaths;
    QString identity; // empty: ad-hoc
    QString fileSystem = QStringLiteral("HFS+");
    bool dmg = false;
    bool hardenedRuntime = false;
    bool timestamp = false;
    bool alwaysOverwrite = false;
};

// The libraries of macOS itself, which every Mac has.
bool isSystemLibrary(const QString &path) {
    return path.startsWith(QLatin1String("/usr/lib/")) || path.startsWith(QLatin1String("/System/"));
}

// The install names that the Mach-O file `binary` links against, from otool -L. The first line names the file; a
// library's own install name (LC_ID_DYLIB) comes next and is left out.
QStringList dependencies(const QString &binary) {
    QByteArray out;
    if (run(QStringLiteral("otool"), {QStringLiteral("-L"), binary}, &out) != 0)
        return {};
    QString ownId;
    QByteArray idOut;
    if (run(QStringLiteral("otool"), {QStringLiteral("-D"), binary}, &idOut) == 0) {
        const QList<QByteArray> idLines = idOut.split('\n');
        if (idLines.size() > 1)
            ownId = QString::fromUtf8(idLines.at(1).trimmed());
    }
    QStringList names;
    const QList<QByteArray> lines = out.split('\n');
    for (qsizetype i = 1; i < lines.size(); ++i) {
        QString line = QString::fromUtf8(lines.at(i).trimmed());
        const qsizetype paren = line.indexOf(QLatin1String(" ("));
        if (paren > 0)
            line.truncate(paren);
        if (!line.isEmpty() && line != ownId && !names.contains(line))
            names.append(line);
    }
    return names;
}

// The run paths (LC_RPATH) of a Mach-O file, with @loader_path and @executable_path put in.
QStringList runPaths(const QString &binary, const QString &executableDir) {
    QByteArray out;
    if (run(QStringLiteral("otool"), {QStringLiteral("-l"), binary}, &out) != 0)
        return {};
    QStringList paths;
    bool inRpath = false;
    for (const QByteArray &raw : out.split('\n')) {
        const QString line = QString::fromUtf8(raw.trimmed());
        if (line.startsWith(QLatin1String("cmd ")))
            inRpath = line == QLatin1String("cmd LC_RPATH");
        else if (inRpath && line.startsWith(QLatin1String("path "))) {
            QString path = line.mid(5);
            const qsizetype offset = path.indexOf(QLatin1String(" (offset"));
            if (offset > 0)
                path.truncate(offset);
            path.replace(QLatin1String("@loader_path"), QFileInfo(binary).absolutePath());
            path.replace(QLatin1String("@executable_path"), executableDir);
            paths.append(QDir::cleanPath(path));
            inRpath = false;
        }
    }
    return paths;
}

// Where the library that `name` stands for is on this Mac, or an empty string.
QString resolve(const QString &name, const QString &binary, const QString &executableDir, const QString &frameworksDir,
                const Options &options) {
    QStringList candidates;
    if (name.startsWith(QLatin1String("@rpath/"))) {
        const QString rest = name.mid(7);
        for (const QString &dir : QStringList{frameworksDir} + runPaths(binary, executableDir) + options.libraryPaths)
            candidates.append(dir + QLatin1Char('/') + rest);
    } else if (name.startsWith(QLatin1String("@loader_path/"))) {
        candidates.append(QFileInfo(binary).absolutePath() + name.mid(12));
    } else if (name.startsWith(QLatin1String("@executable_path/"))) {
        candidates.append(executableDir + name.mid(16));
    } else {
        candidates.append(name);
        for (const QString &dir : options.libraryPaths)
            candidates.append(dir + QLatin1Char('/') + QFileInfo(name).fileName());
    }
    for (const QString &candidate : candidates)
        if (QFileInfo::exists(candidate))
            return QDir::cleanPath(candidate);
    return {};
}

bool copyDirectory(const QString &from, const QString &to) {
    if (!QDir().mkpath(to))
        return false;
    const QDir source(from);
    const QDir::Filters all = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System;
    for (const QFileInfo &entry : source.entryInfoList(all)) {
        const QString target = to + QLatin1Char('/') + entry.fileName();
        if (entry.fileName() == QLatin1String("Headers"))
            continue; // a bundle has no use for a framework's headers
        if (entry.isSymLink()) {
            // The links of a framework (Versions/Current, and the library at its top) are relative, and stay so.
            char link[PATH_MAX];
            const ssize_t n = ::readlink(QFile::encodeName(entry.filePath()).constData(), link, sizeof link - 1);
            if (n < 0 || ::symlink(QByteArray(link, n).constData(), QFile::encodeName(target).constData()) != 0)
                return false;
        } else if (entry.isDir()) {
            if (!copyDirectory(entry.filePath(), target))
                return false;
        } else if (!QFile::copy(entry.filePath(), target)) {
            return false;
        }
    }
    return true;
}

struct Deployer {
    Options options;
    QString contents;
    QString executableDir;
    QString frameworksDir;
    QStringList done;
    bool ok = true;

    bool insideBundle(const QString &path) const {
        return QDir::cleanPath(path).startsWith(QDir::cleanPath(options.bundle) + QLatin1Char('/'));
    }

    // Copies the library at `path` into Contents/Frameworks and returns the name that the binaries use for it then,
    // and the copy.
    QString copyLibrary(const QString &path, QString *copied) {
        const qsizetype framework = path.indexOf(QLatin1String(".framework/"));
        if (framework > 0) {
            const QString root = path.left(framework + 10);
            const QString name = QFileInfo(root).fileName();
            const QString target = frameworksDir + QLatin1Char('/') + name;
            const QString inside = path.mid(framework + 11);
            if (!QFileInfo::exists(target) || options.alwaysOverwrite) {
                QDir(target).removeRecursively();
                say(1, QStringLiteral("Copying %1").arg(root));
                if (!copyDirectory(root, target)) {
                    warn(QStringLiteral("cannot copy %1").arg(root));
                    ok = false;
                }
            }
            *copied = target + QLatin1Char('/') + inside;
            return QStringLiteral("@rpath/") + name + QLatin1Char('/') + inside;
        }
        const QString real = QFileInfo(path).canonicalFilePath();
        const QString name = QFileInfo(path).fileName();
        const QString target = frameworksDir + QLatin1Char('/') + name;
        if (!QFileInfo::exists(target) || options.alwaysOverwrite) {
            QFile::remove(target);
            say(1, QStringLiteral("Copying %1").arg(real));
            if (!QFile::copy(real, target)) {
                warn(QStringLiteral("cannot copy %1").arg(real));
                ok = false;
            }
            QFile(target).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadGroup |
                                         QFile::ExeGroup | QFile::ReadOther | QFile::ExeOther);
        }
        *copied = target;
        return QStringLiteral("@rpath/") + name;
    }

    // Makes the Mach-O file `binary` load its libraries from the bundle, copying those that are not there yet.
    void deploy(const QString &binary) {
        if (done.contains(binary))
            return;
        done.append(binary);
        say(2, QStringLiteral("Looking at %1").arg(binary));
        QStringList next;
        for (const QString &name : dependencies(binary)) {
            if (isSystemLibrary(name))
                continue;
            const QString path = resolve(name, binary, executableDir, frameworksDir, options);
            if (path.isEmpty()) {
                warn(QStringLiteral("%1 needs %2, which was not found").arg(binary, name));
                ok = false;
                continue;
            }
            if (insideBundle(path)) {
                next.append(path);
                continue;
            }
            QDir().mkpath(frameworksDir);
            QString copied;
            const QString newName = copyLibrary(path, &copied);
            if (run(QStringLiteral("install_name_tool"), {QStringLiteral("-id"), newName, copied}) != 0)
                ok = false;
            if (name != newName &&
                run(QStringLiteral("install_name_tool"), {QStringLiteral("-change"), name, newName, binary}) != 0)
                ok = false;
            next.append(copied);
        }
        for (const QString &library : next)
            deploy(library);
    }

    // Adds @executable_path/../Frameworks to the run paths of a program that loads anything from the bundle.
    void addRunPath(const QString &program) {
        const QString wanted = QStringLiteral("@executable_path/../Frameworks");
        const QStringList existing = runPaths(program, executableDir);
        if (existing.contains(QDir::cleanPath(frameworksDir)))
            return;
        if (run(QStringLiteral("install_name_tool"), {QStringLiteral("-add_rpath"), wanted, program}) != 0)
            ok = false;
    }

    QStringList signArguments() const {
        QStringList args{QStringLiteral("--force"), QStringLiteral("--sign"),
                         options.identity.isEmpty() ? QStringLiteral("-") : options.identity};
        if (options.hardenedRuntime)
            args << QStringLiteral("--options") << QStringLiteral("runtime");
        if (options.timestamp)
            args << QStringLiteral("--timestamp");
        return args;
    }

    // Signs what is inside Contents/Frameworks first, then the bundle, as codesign wants the inside signed before the
    // outside. Without -codesign the signature is ad-hoc ("-"), which Macs with Apple silicon need to run a program at
    // all, and which install_name_tool's changes have made invalid.
    void sign() {
        const QDir frameworks(frameworksDir);
        for (const QFileInfo &entry : frameworks.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot)) {
            if (entry.isSymLink())
                continue;
            if (run(QStringLiteral("codesign"), signArguments() << entry.filePath()) != 0)
                ok = false;
        }
        for (const QString &program : options.executables)
            if (run(QStringLiteral("codesign"), signArguments() << program) != 0)
                ok = false;
        if (run(QStringLiteral("codesign"), signArguments() << options.bundle) != 0)
            ok = false;
        if (run(QStringLiteral("codesign"), {QStringLiteral("--verify"), QStringLiteral("--deep"),
                                             QStringLiteral("--strict"), options.bundle}) != 0)
            ok = false;
        else
            say(1, QStringLiteral("Signed %1 (%2)")
                       .arg(QFileInfo(options.bundle).fileName(),
                            options.identity.isEmpty() ? QStringLiteral("ad-hoc") : options.identity));
    }

    // Packs the bundle into <name>.dmg beside it: a compressed, read-only disk image whose window shows the app and a
    // link to /Applications, to drag it onto.
    void makeDiskImage() {
        const QFileInfo bundleInfo(options.bundle);
        const QString name = bundleInfo.completeBaseName();
        const QString image = bundleInfo.absolutePath() + QLatin1Char('/') + name + QStringLiteral(".dmg");
        const QString staging = bundleInfo.absolutePath() + QStringLiteral("/.ntmacdeployqt-") + name;
        QDir(staging).removeRecursively();
        if (!QDir().mkpath(staging) ||
            run(QStringLiteral("ditto"), {options.bundle, staging + QLatin1Char('/') + bundleInfo.fileName()}) != 0 ||
            !QFile::link(QStringLiteral("/Applications"), staging + QStringLiteral("/Applications"))) {
            warn(QStringLiteral("cannot lay out the disk image in %1").arg(staging));
            ok = false;
            return;
        }
        if (QFileInfo::exists(image))
            QFile::remove(image);
        say(1, QStringLiteral("Creating %1").arg(image));
        if (run(QStringLiteral("hdiutil"),
                {QStringLiteral("create"), QStringLiteral("-volname"), name, QStringLiteral("-srcfolder"), staging,
                 QStringLiteral("-fs"), options.fileSystem, QStringLiteral("-format"), QStringLiteral("UDZO"),
                 QStringLiteral("-ov"), image}) != 0)
            ok = false;
        QDir(staging).removeRecursively();
        // A disk image that is notarized must be signed too; an ad-hoc signature would add nothing.
        if (ok && !options.identity.isEmpty()) {
            QStringList args{QStringLiteral("--force"), QStringLiteral("--sign"), options.identity};
            if (options.timestamp)
                args << QStringLiteral("--timestamp");
            if (run(QStringLiteral("codesign"), args << image) != 0)
                ok = false;
        }
    }
};

// The program that Info.plist names as the bundle's executable, or the only file in Contents/MacOS.
QString mainExecutable(const QString &bundle) {
    QByteArray out;
    const QString plist = bundle + QStringLiteral("/Contents/Info.plist");
    if (QFileInfo::exists(plist) && run(QStringLiteral("plutil"),
                                        {QStringLiteral("-extract"), QStringLiteral("CFBundleExecutable"),
                                         QStringLiteral("raw"), QStringLiteral("-o"), QStringLiteral("-"), plist},
                                        &out) == 0) {
        const QString name = QString::fromUtf8(out.trimmed());
        if (!name.isEmpty())
            return bundle + QStringLiteral("/Contents/MacOS/") + name;
    }
    const QStringList files = QDir(bundle + QStringLiteral("/Contents/MacOS")).entryList(QDir::Files);
    return files.size() == 1 ? bundle + QStringLiteral("/Contents/MacOS/") + files.first() : QString();
}

void usage() {
    std::printf(
        "Usage: ntmacdeployqt app-bundle [options]\n"
        "\n"
        "Copies the libraries that the app needs into the bundle, signs it, and with -dmg packs it into a\n"
        "disk image.\n"
        "\n"
        "Options:\n"
        "   -verbose=<0-3>                : 0 = no output, 1 = what is done (default), 2 = more, 3 = commands\n"
        "   -dmg                          : make a .dmg disk image beside the bundle\n"
        "   -fs=<filesystem>              : the file system of the disk image: HFS+ (default) or APFS\n"
        "   -executable=<path>            : another program in the bundle to deploy and sign\n"
        "   -libpath=<path>               : another directory to look for libraries in\n"
        "   -always-overwrite             : copy libraries even when the bundle has them already\n"
        "   -codesign=<identity>          : sign with this identity instead of ad-hoc\n"
        "   -hardened-runtime             : sign with the hardened runtime\n"
        "   -timestamp                    : ask Apple's server for a secure timestamp when signing\n"
        "   -sign-for-notarization=<id>   : sign for notarization: -codesign=<id> -hardened-runtime -timestamp\n"
        "   -no-strip, -no-plugins        : accepted for macdeployqt's sake; Nt neither strips nor has plugins\n"
        "   -version                      : print the version\n");
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QStringList args = app.arguments();
    args.removeFirst();
    Options options;
    for (const QString &arg : args) {
        if (arg == QLatin1String("-h") || arg == QLatin1String("-help") || arg == QLatin1String("--help")) {
            usage();
            return 0;
        } else if (arg == QLatin1String("-version") || arg == QLatin1String("--version")) {
            std::printf("ntmacdeployqt %s\n", NT_VERSION_STRING);
            return 0;
        } else if (arg.startsWith(QLatin1String("-verbose="))) {
            g_verbose = arg.mid(9).toInt();
        } else if (arg == QLatin1String("-dmg")) {
            options.dmg = true;
        } else if (arg.startsWith(QLatin1String("-fs="))) {
            options.fileSystem = arg.mid(4);
        } else if (arg.startsWith(QLatin1String("-executable="))) {
            options.executables.append(QFileInfo(arg.mid(12)).absoluteFilePath());
        } else if (arg.startsWith(QLatin1String("-libpath="))) {
            options.libraryPaths.append(QFileInfo(arg.mid(9)).absoluteFilePath());
        } else if (arg == QLatin1String("-always-overwrite")) {
            options.alwaysOverwrite = true;
        } else if (arg.startsWith(QLatin1String("-codesign="))) {
            options.identity = arg.mid(10);
        } else if (arg == QLatin1String("-hardened-runtime")) {
            options.hardenedRuntime = true;
        } else if (arg == QLatin1String("-timestamp")) {
            options.timestamp = true;
        } else if (arg.startsWith(QLatin1String("-sign-for-notarization="))) {
            options.identity = arg.mid(23);
            options.hardenedRuntime = true;
            options.timestamp = true;
        } else if (arg == QLatin1String("-no-strip") || arg == QLatin1String("-no-plugins") ||
                   arg == QLatin1String("-use-debug-libs")) {
            // Nothing to do: see usage().
        } else if (arg.startsWith(QLatin1Char('-'))) {
            warn(QStringLiteral("unknown option %1").arg(arg));
            usage();
            return 2;
        } else if (options.bundle.isEmpty()) {
            options.bundle = QDir::cleanPath(QFileInfo(arg).absoluteFilePath());
        } else {
            warn(QStringLiteral("only one app bundle can be given"));
            return 2;
        }
    }
    if (options.bundle.isEmpty()) {
        usage();
        return 2;
    }
    if (!options.bundle.endsWith(QLatin1String(".app")) || !QFileInfo(options.bundle).isDir()) {
        warn(QStringLiteral("%1 is not an app bundle").arg(options.bundle));
        return 1;
    }
    const QString program = mainExecutable(options.bundle);
    if (program.isEmpty() || !QFileInfo::exists(program)) {
        warn(QStringLiteral("%1 has no program in Contents/MacOS").arg(options.bundle));
        return 1;
    }

    Deployer deployer;
    deployer.contents = options.bundle + QStringLiteral("/Contents");
    deployer.executableDir = QFileInfo(program).absolutePath();
    deployer.frameworksDir = deployer.contents + QStringLiteral("/Frameworks");
    options.executables.prepend(program);
    deployer.options = options;
    for (const QString &executable : options.executables)
        deployer.deploy(executable);
    if (QFileInfo(deployer.frameworksDir).isDir())
        for (const QString &executable : options.executables)
            deployer.addRunPath(executable);
    deployer.sign();
    if (deployer.ok && options.dmg)
        deployer.makeDiskImage();
    if (!deployer.ok) {
        warn(QStringLiteral("the bundle is not ready; see the messages above"));
        return 1;
    }
    return 0;
}
