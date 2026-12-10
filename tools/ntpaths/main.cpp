// MIT License - see LICENSE
//
// ntpaths reports where an Nt installation keeps its files. It is Nt's counterpart of Qt's qtpaths: --query prints the
// QT_INSTALL_* properties in the qmake or JSON format that qtpaths uses, and the QStandardPaths options (--paths,
// --locate-file, ...) answer as qtpaths does. --describe prints, as one JSON object, what an editor or another tool
// needs to know about the installation: the version, the directories, the modules and the tools (see doc/ntpaths.h).
//
// The directories come from QLibraryInfo, which has those of the prefix Nt was built for. When ntpaths runs from
// another prefix, one that holds the CMake package of Nt (an installation that was copied or unpacked elsewhere, such
// as the one the Nt installer makes), the directories are moved to that prefix.
#include <QtCore/qcommandlineparser.h>
#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qjsonarray.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qlibraryinfo.h>
#include <QtCore/qstandardpaths.h>
#include <QtCore/qsysinfo.h>

#include <cstdio>
#include <utility>

#ifndef NT_VERSION_STRING
#define NT_VERSION_STRING QT_VERSION_STR
#endif
#ifndef NT_CMAKE_DIR
#define NT_CMAKE_DIR "lib/cmake/Nt6"
#endif

namespace {

void print(const QString &text) {
    const QByteArray bytes = text.toLocal8Bit();
    std::fwrite(bytes.constData(), 1, static_cast<std::size_t>(bytes.size()), stdout);
    std::fputc('\n', stdout);
}

void error(const QString &text) { std::fprintf(stderr, "%s\n", text.toLocal8Bit().constData()); }

// The installation: the directories of QLibraryInfo, moved to the prefix ntpaths runs from when that is another one.
class Installation {
public:
    Installation() {
        m_builtPrefix = QDir::cleanPath(QLibraryInfo::path(QLibraryInfo::PrefixPath));
        m_prefix = m_builtPrefix;
        // bin under the prefix, as in the built installation: <here>/<that many levels up> is the prefix ntpaths is in.
        const QString builtBin = QLibraryInfo::path(QLibraryInfo::BinariesPath);
        const QString here = QDir::cleanPath(QCoreApplication::applicationDirPath());
        const QString up = QDir(builtBin).relativeFilePath(m_builtPrefix);
        if (QFileInfo(here).canonicalFilePath() == QFileInfo(builtBin).canonicalFilePath() || up.isEmpty() ||
            !builtBin.startsWith(m_builtPrefix))
            return;
        const QString candidate = QDir::cleanPath(here + QLatin1Char('/') + up);
        if (QFileInfo::exists(candidate + QLatin1Char('/') + QString::fromUtf8(NT_CMAKE_DIR) +
                              QStringLiteral("/Nt6Config.cmake"))) {
            m_prefix = candidate;
        }
    }

    QString prefix() const { return m_prefix; }
    bool relocated() const { return m_prefix != m_builtPrefix; }

    QString path(QLibraryInfo::LibraryPath which) const { return move(QLibraryInfo::path(which)); }

    QString cmakeDir() const {
        const QString dir = QString::fromUtf8(NT_CMAKE_DIR);
        return QDir::isAbsolutePath(dir) ? move(dir) : m_prefix + QLatin1Char('/') + dir;
    }

    // The modules whose CMake files are installed (Nt6<Module>Targets.cmake), in alphabetical order.
    QStringList modules() const {
        QStringList names;
        const QStringList files =
            QDir(cmakeDir()).entryList({QStringLiteral("Nt6*Targets.cmake")}, QDir::Files, QDir::Name);
        for (const QString &file : files) {
            QString name = file.mid(3, file.size() - 3 - qsizetype(sizeof("Targets.cmake") - 1));
            if (!name.isEmpty() && !name.startsWith(QLatin1String("Tool")))
                names.append(name);
        }
        names.sort(); // by module name, not file name: FM before FMQml
        return names;
    }

    // The Nt tools that are installed in the directory of the binaries, by name.
    QList<std::pair<QString, QString>> tools() const {
        static const char *const names[] = {
            "ndoc",         "ntarchivegen",  "ntbinarycreator", "ntcast",     "ntdesigner",
            "ntdisplayemu", "ntgltfview",    "ntinstallerbase", "ntlrelease", "ntmoc",
            "ntpaths",      "ntprotobufgen", "ntrcc",           "ntsb",       "ntuic"};
        QList<std::pair<QString, QString>> found;
        const QString bin = path(QLibraryInfo::BinariesPath);
        for (const char *name : names) {
            QString file = bin + QLatin1Char('/') + QString::fromUtf8(name);
#ifdef Q_OS_WIN
            file += QStringLiteral(".exe");
#endif
            if (QFileInfo(file).isExecutable())
                found.append({QString::fromUtf8(name), file});
        }
        return found;
    }

private:
    QString move(const QString &path) const {
        if (!relocated() || path.isEmpty())
            return path;
        const QString clean = QDir::cleanPath(path);
        if (clean == m_builtPrefix)
            return m_prefix;
        if (clean.startsWith(m_builtPrefix + QLatin1Char('/')))
            return m_prefix + clean.mid(m_builtPrefix.size());
        return clean; // outside the prefix, such as /etc/xdg: it does not move
    }

    QString m_builtPrefix;
    QString m_prefix;
};

// The properties of --query, in the order qtpaths prints them, with the Nt ones last.
QList<std::pair<QString, QString>> properties(const Installation &nt) {
    const QString prefix = nt.prefix();
    const QString archData = nt.path(QLibraryInfo::ArchDataPath);
    const QString bins = nt.path(QLibraryInfo::BinariesPath);
    const QString libexecs = nt.path(QLibraryInfo::LibraryExecutablesPath);
    const QString libs = nt.path(QLibraryInfo::LibrariesPath);
    const QString examples = nt.path(QLibraryInfo::ExamplesPath);
    return {
        {QStringLiteral("QT_SYSROOT"), QString()},
        {QStringLiteral("QT_INSTALL_PREFIX"), prefix},
        {QStringLiteral("QT_INSTALL_ARCHDATA"), archData},
        {QStringLiteral("QT_INSTALL_DATA"), nt.path(QLibraryInfo::DataPath)},
        {QStringLiteral("QT_INSTALL_DOCS"), nt.path(QLibraryInfo::DocumentationPath)},
        {QStringLiteral("QT_INSTALL_HEADERS"), nt.path(QLibraryInfo::HeadersPath)},
        {QStringLiteral("QT_INSTALL_LIBS"), libs},
        {QStringLiteral("QT_INSTALL_LIBEXECS"), libexecs},
        {QStringLiteral("QT_INSTALL_BINS"), bins},
        {QStringLiteral("QT_INSTALL_TESTS"), nt.path(QLibraryInfo::TestsPath)},
        {QStringLiteral("QT_INSTALL_PLUGINS"), nt.path(QLibraryInfo::PluginsPath)},
        {QStringLiteral("QT_INSTALL_QML"), nt.path(QLibraryInfo::QmlImportsPath)},
        {QStringLiteral("QT_INSTALL_TRANSLATIONS"), nt.path(QLibraryInfo::TranslationsPath)},
        {QStringLiteral("QT_INSTALL_CONFIGURATION"), nt.path(QLibraryInfo::SettingsPath)},
        {QStringLiteral("QT_INSTALL_EXAMPLES"), examples},
        {QStringLiteral("QT_INSTALL_DEMOS"), examples},
        // ntpaths is built only for the machine it runs on, so the host tools are those of the installation.
        {QStringLiteral("QT_HOST_PREFIX"), prefix},
        {QStringLiteral("QT_HOST_DATA"), archData},
        {QStringLiteral("QT_HOST_BINS"), bins},
        {QStringLiteral("QT_HOST_LIBEXECS"), libexecs},
        {QStringLiteral("QT_HOST_LIBS"), libs},
        {QStringLiteral("QT_VERSION"), QLibraryInfo::version().toString()},
        {QStringLiteral("NT_VERSION"), QStringLiteral(NT_VERSION_STRING)},
        {QStringLiteral("NT_INSTALL_CMAKE"), nt.cmakeDir()},
    };
}

int query(const Installation &nt, const QStringList &wanted, const QString &format) {
    const QList<std::pair<QString, QString>> all = properties(nt);
    QList<std::pair<QString, QString>> chosen;
    if (wanted.isEmpty()) {
        chosen = all;
    } else {
        for (const QString &name : wanted) {
            bool known = false;
            for (const auto &property : all) {
                if (property.first == name) {
                    chosen.append(property);
                    known = true;
                    break;
                }
            }
            if (!known) {
                print(QStringLiteral("**Unknown**"));
                return 101;
            }
        }
    }
    if (format == QLatin1String("json")) {
        QJsonObject object;
        for (const auto &property : chosen)
            object.insert(property.first, property.second);
        std::fputs(QJsonDocument(object).toJson(QJsonDocument::Indented).constData(), stdout);
        return 0;
    }
    if (wanted.size() == 1) {
        print(chosen.first().second); // one property alone: its value, as qtpaths prints it
        return 0;
    }
    for (const auto &property : chosen)
        print(property.first + QLatin1Char(':') + property.second);
    return 0;
}

QString platformName() {
#if defined(Q_OS_ANDROID)
    return QStringLiteral("android");
#elif defined(Q_OS_LINUX)
    return QStringLiteral("linux");
#elif defined(Q_OS_WIN)
    return QStringLiteral("windows");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("macos");
#elif defined(Q_OS_WASM)
    return QStringLiteral("wasm");
#else
    return QSysInfo::kernelType();
#endif
}

int describe(const Installation &nt) {
    QJsonObject paths;
    paths.insert(QStringLiteral("prefix"), nt.prefix());
    paths.insert(QStringLiteral("bin"), nt.path(QLibraryInfo::BinariesPath));
    paths.insert(QStringLiteral("lib"), nt.path(QLibraryInfo::LibrariesPath));
    paths.insert(QStringLiteral("libexec"), nt.path(QLibraryInfo::LibraryExecutablesPath));
    paths.insert(QStringLiteral("include"), nt.path(QLibraryInfo::HeadersPath));
    paths.insert(QStringLiteral("cmake"), nt.cmakeDir());
    paths.insert(QStringLiteral("data"), nt.path(QLibraryInfo::DataPath));
    paths.insert(QStringLiteral("doc"), nt.path(QLibraryInfo::DocumentationPath));
    paths.insert(QStringLiteral("plugins"), nt.path(QLibraryInfo::PluginsPath));
    paths.insert(QStringLiteral("qml"), nt.path(QLibraryInfo::QmlImportsPath));
    paths.insert(QStringLiteral("translations"), nt.path(QLibraryInfo::TranslationsPath));
    paths.insert(QStringLiteral("examples"), nt.path(QLibraryInfo::ExamplesPath));

    QJsonArray modules;
    for (const QString &name : nt.modules())
        modules.append(name);
    QJsonObject tools;
    for (const auto &tool : nt.tools())
        tools.insert(tool.first, tool.second);

    QJsonObject object;
    object.insert(QStringLiteral("version"), QStringLiteral(NT_VERSION_STRING));
    object.insert(QStringLiteral("build"), QString::fromUtf8(QLibraryInfo::build()));
    object.insert(QStringLiteral("shared"), QLibraryInfo::isSharedBuild());
    object.insert(QStringLiteral("debug"), QLibraryInfo::isDebugBuild());
    object.insert(QStringLiteral("platform"), platformName());
    object.insert(QStringLiteral("arch"), QSysInfo::buildCpuArchitecture());
    object.insert(QStringLiteral("relocated"), nt.relocated());
    object.insert(QStringLiteral("paths"), paths);
    object.insert(QStringLiteral("modules"), modules);
    object.insert(QStringLiteral("tools"), tools);
    std::fputs(QJsonDocument(object).toJson(QJsonDocument::Indented).constData(), stdout);
    return 0;
}

// The QStandardPaths locations by name, as --types lists them.
const std::pair<const char *, QStandardPaths::StandardLocation> kLocations[] = {
    {"AppConfigLocation", QStandardPaths::AppConfigLocation},
    {"AppDataLocation", QStandardPaths::AppDataLocation},
    {"AppLocalDataLocation", QStandardPaths::AppLocalDataLocation},
    {"ApplicationsLocation", QStandardPaths::ApplicationsLocation},
    {"CacheLocation", QStandardPaths::CacheLocation},
    {"ConfigLocation", QStandardPaths::ConfigLocation},
    {"DesktopLocation", QStandardPaths::DesktopLocation},
    {"DocumentsLocation", QStandardPaths::DocumentsLocation},
    {"DownloadLocation", QStandardPaths::DownloadLocation},
    {"FontsLocation", QStandardPaths::FontsLocation},
    {"GenericCacheLocation", QStandardPaths::GenericCacheLocation},
    {"GenericConfigLocation", QStandardPaths::GenericConfigLocation},
    {"GenericDataLocation", QStandardPaths::GenericDataLocation},
    {"GenericStateLocation", QStandardPaths::GenericStateLocation},
    {"HomeLocation", QStandardPaths::HomeLocation},
    {"MoviesLocation", QStandardPaths::MoviesLocation},
    {"MusicLocation", QStandardPaths::MusicLocation},
    {"PicturesLocation", QStandardPaths::PicturesLocation},
    {"PublicShareLocation", QStandardPaths::PublicShareLocation},
    {"RuntimeLocation", QStandardPaths::RuntimeLocation},
    {"StateLocation", QStandardPaths::StateLocation},
    {"TempLocation", QStandardPaths::TempLocation},
    {"TemplatesLocation", QStandardPaths::TemplatesLocation},
};

bool location(const QString &name, QStandardPaths::StandardLocation *out) {
    for (const auto &entry : kLocations) {
        if (name == QLatin1String(entry.first)) {
            *out = entry.second;
            return true;
        }
    }
    error(QStringLiteral("Unknown location: ") + name);
    return false;
}

// Prints \a text, or fails when it is empty, as qtpaths does for a file or directory it does not find.
int printFound(const QString &text) {
    print(text);
    return text.isEmpty() ? 1 : 0;
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("ntpaths"));
    QCoreApplication::setApplicationVersion(QStringLiteral(NT_VERSION_STRING));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Command line client to QStandardPaths and QLibraryInfo of the Nt installation"));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption types(QStringLiteral("types"), QStringLiteral("Available location types."));
    const QCommandLineOption paths(QStringLiteral("paths"), QStringLiteral("Find paths for <type>."),
                                   QStringLiteral("type"));
    const QCommandLineOption writable(QStringLiteral("writable-path"), QStringLiteral("Find writable path for <type>."),
                                      QStringLiteral("type"));
    const QCommandLineOption locateDir({QStringLiteral("locate-dir"), QStringLiteral("locate-directory")},
                                       QStringLiteral("Locate directory [name] in <type>."), QStringLiteral("type"));
    const QCommandLineOption locateDirs({QStringLiteral("locate-dirs"), QStringLiteral("locate-directories")},
                                        QStringLiteral("Locate directories [name] in all paths for <type>."),
                                        QStringLiteral("type"));
    const QCommandLineOption locateFile(QStringLiteral("locate-file"), QStringLiteral("Locate file [name] for <type>."),
                                        QStringLiteral("type"));
    const QCommandLineOption locateFiles(QStringLiteral("locate-files"),
                                         QStringLiteral("Locate files [name] in all paths for <type>."),
                                         QStringLiteral("type"));
    const QCommandLineOption findExe({QStringLiteral("find-exe"), QStringLiteral("find-executable")},
                                     QStringLiteral("Find executable with [name]."));
    const QCommandLineOption display(QStringLiteral("display"), QStringLiteral("Prints user readable name for <type>."),
                                     QStringLiteral("type"));
    const QCommandLineOption testMode({QStringLiteral("testmode"), QStringLiteral("test-mode")},
                                      QStringLiteral("Use paths specific for unit testing."));
    const QCommandLineOption queryOption({QStringLiteral("qt-query"), QStringLiteral("query")},
                                         QStringLiteral("List of the properties of the installation (QT_INSTALL_PREFIX "
                                                        "and others). Can be used with --query-format."));
    const QCommandLineOption queryFormat(QStringLiteral("query-format"),
                                         QStringLiteral("Output format for --query: qmake (default) or json."),
                                         QStringLiteral("format"), QStringLiteral("qmake"));
    const QCommandLineOption describeOption(
        QStringLiteral("describe"),
        QStringLiteral("The version, directories, modules and tools of the installation, as JSON."));
    parser.addOptions({types, paths, writable, locateDir, locateDirs, locateFile, locateFiles, findExe, display,
                       testMode, queryOption, queryFormat, describeOption});
    parser.addPositionalArgument(QStringLiteral("name"), QStringLiteral("Name of file or directory"),
                                 QStringLiteral("[name]"));
    parser.addPositionalArgument(QStringLiteral("properties"),
                                 QStringLiteral("List of the properties to query with --query."),
                                 QStringLiteral("[properties]"));
    parser.process(app);

    const QStringList positional = parser.positionalArguments();
    const Installation nt;

    if (parser.isSet(describeOption))
        return describe(nt);
    if (parser.isSet(queryOption)) {
        const QString format = parser.value(queryFormat);
        if (format != QLatin1String("qmake") && format != QLatin1String("json")) {
            error(QStringLiteral("Invalid output format ") + format +
                  QStringLiteral(". Supported formats: qmake, json"));
            return 1;
        }
        return query(nt, positional, format);
    }

    if (parser.isSet(testMode))
        QStandardPaths::setTestModeEnabled(true);
    // As qtpaths does: locations of the application are shown for a placeholder name.
    QCoreApplication::setApplicationName(QStringLiteral("<APPNAME>"));
    const QString name = positional.value(0);
    QStandardPaths::StandardLocation type = QStandardPaths::HomeLocation;

    if (parser.isSet(types)) {
        for (const auto &entry : kLocations)
            print(QString::fromUtf8(entry.first));
        return 0;
    }
    if (parser.isSet(paths)) {
        if (!location(parser.value(paths), &type))
            return 1;
        return printFound(QStandardPaths::standardLocations(type).join(QDir::listSeparator()));
    }
    if (parser.isSet(writable)) {
        if (!location(parser.value(writable), &type))
            return 1;
        return printFound(QStandardPaths::writableLocation(type));
    }
    if (parser.isSet(display)) {
        if (!location(parser.value(display), &type))
            return 1;
        return printFound(QStandardPaths::displayName(type));
    }
    const std::pair<const QCommandLineOption *, bool> locators[] = {
        {&locateDir, false}, {&locateDirs, true}, {&locateFile, false}, {&locateFiles, true}};
    for (const auto &locator : locators) {
        if (!parser.isSet(*locator.first))
            continue;
        if (name.isEmpty()) {
            error(QStringLiteral("No file or directory name given"));
            return 1;
        }
        if (!location(parser.value(*locator.first), &type))
            return 1;
        const QStandardPaths::LocateOptions options = locator.first == &locateDir || locator.first == &locateDirs
                                                          ? QStandardPaths::LocateDirectory
                                                          : QStandardPaths::LocateFile;
        if (locator.second)
            return printFound(QStandardPaths::locateAll(type, name, options).join(QDir::listSeparator()));
        return printFound(QStandardPaths::locate(type, name, options));
    }
    if (parser.isSet(findExe)) {
        if (name.isEmpty()) {
            error(QStringLiteral("No executable name given"));
            return 1;
        }
        return printFound(QStandardPaths::findExecutable(name));
    }
    parser.showHelp(0);
}
