// MIT License - see LICENSE
//
// Tests of ntpaths: the qtpaths-style --query in both formats, --describe, an installation moved to another prefix,
// and the QStandardPaths options.

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qjsonarray.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qlibraryinfo.h>
#include <QtCore/qprocess.h>
#include <QtCore/qtemporarydir.h>

#include <cstdio>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

struct Run {
    int code = -1;
    QByteArray out;
    QByteArray err;
};

Run run(const QString &program, const QStringList &arguments) {
    QProcess process;
    process.start(program, arguments);
    Run result;
    if (!process.waitForFinished(30000))
        return result;
    result.code = process.exitCode();
    result.out = process.readAllStandardOutput();
    result.err = process.readAllStandardError();
    return result;
}

Run ntpaths(const QStringList &arguments) { return run(QStringLiteral(NT_NTPATHS), arguments); }

QJsonObject json(const QByteArray &text) { return QJsonDocument::fromJson(text).object(); }

QString prefix() { return QDir::cleanPath(QLibraryInfo::path(QLibraryInfo::PrefixPath)); }

void testVersion() {
    const Run r = ntpaths({QStringLiteral("--version")});
    CHECK(r.code == 0);
    CHECK(r.out.trimmed() == QByteArray("ntpaths " NT_VERSION_STRING));
}

void testQuery() {
    Run r = ntpaths({QStringLiteral("--query")});
    CHECK(r.code == 0);
    const QList<QByteArray> lines = r.out.trimmed().split('\n');
    CHECK(lines.size() == 24);
    CHECK(lines.value(0) == QByteArray("QT_SYSROOT:"));
    CHECK(lines.value(1) == "QT_INSTALL_PREFIX:" + prefix().toUtf8());
    CHECK(lines.contains("QT_INSTALL_BINS:" + QLibraryInfo::path(QLibraryInfo::BinariesPath).toUtf8()));
    CHECK(lines.contains("QT_INSTALL_PLUGINS:" + QLibraryInfo::path(QLibraryInfo::PluginsPath).toUtf8()));
    CHECK(lines.contains("QT_VERSION:" + QLibraryInfo::version().toString().toUtf8()));
    CHECK(lines.contains(QByteArray("NT_VERSION:" NT_VERSION_STRING)));

    // One property: its value alone. Several: name and value, in the order asked.
    r = ntpaths({QStringLiteral("--query"), QStringLiteral("QT_INSTALL_PREFIX")});
    CHECK(r.code == 0 && r.out == prefix().toUtf8() + '\n');
    r = ntpaths({QStringLiteral("--query"), QStringLiteral("QT_VERSION"), QStringLiteral("QT_INSTALL_PREFIX")});
    CHECK(r.code == 0);
    CHECK(r.out == "QT_VERSION:" + QLibraryInfo::version().toString().toUtf8() +
                       "\nQT_INSTALL_PREFIX:" + prefix().toUtf8() + '\n');

    // An unknown property, as qtpaths answers it.
    r = ntpaths({QStringLiteral("--query"), QStringLiteral("QT_INSTALL_NOTHING")});
    CHECK(r.code == 101 && r.out == "**Unknown**\n");

    r = ntpaths({QStringLiteral("--query"), QStringLiteral("--query-format"), QStringLiteral("json")});
    CHECK(r.code == 0);
    const QJsonObject all = json(r.out);
    CHECK(all.size() == 24);
    CHECK(all.value(QStringLiteral("QT_INSTALL_PREFIX")).toString() == prefix());
    CHECK(all.value(QStringLiteral("NT_INSTALL_CMAKE")).toString() == prefix() + QStringLiteral("/" NT_CMAKE_DIR));

    r = ntpaths({QStringLiteral("--query-format"), QStringLiteral("json"), QStringLiteral("--query"),
                 QStringLiteral("QT_VERSION")});
    const QJsonObject one = json(r.out);
    CHECK(r.code == 0 && one.size() == 1 && one.contains(QStringLiteral("QT_VERSION")));

    r = ntpaths({QStringLiteral("--query"), QStringLiteral("--query-format"), QStringLiteral("xml")});
    CHECK(r.code == 1 && r.out.isEmpty() && r.err.contains("xml"));
}

void testDescribe() {
    const Run r = ntpaths({QStringLiteral("--describe")});
    CHECK(r.code == 0);
    const QJsonObject d = json(r.out);
    CHECK(d.value(QStringLiteral("version")).toString() == QStringLiteral(NT_VERSION_STRING));
    CHECK(d.value(QStringLiteral("relocated")).toBool() == false);
    CHECK(d.value(QStringLiteral("platform")).toString() == QStringLiteral("linux"));
    CHECK(!d.value(QStringLiteral("arch")).toString().isEmpty());
    CHECK(d.value(QStringLiteral("build")).toString().startsWith(QStringLiteral("Nt ")));
    const QJsonObject paths = d.value(QStringLiteral("paths")).toObject();
    CHECK(paths.value(QStringLiteral("prefix")).toString() == prefix());
    CHECK(paths.value(QStringLiteral("include")).toString() == QLibraryInfo::path(QLibraryInfo::HeadersPath));
    CHECK(paths.value(QStringLiteral("cmake")).toString() == prefix() + QStringLiteral("/" NT_CMAKE_DIR));
    CHECK(paths.size() == 12);
    CHECK(d.value(QStringLiteral("modules")).isArray());
    CHECK(d.value(QStringLiteral("tools")).isObject());
}

// A copy of ntpaths in <dir>/bin of a directory that holds the CMake package reports that directory as the prefix.
void testRelocated() {
    QTemporaryDir dir;
    CHECK(dir.isValid());
    const QString root = QDir::cleanPath(dir.path());
    const QString cmake = root + QStringLiteral("/" NT_CMAKE_DIR);
    CHECK(QDir().mkpath(root + QStringLiteral("/bin")) && QDir().mkpath(cmake));
    const QString copy = root + QStringLiteral("/bin/ntpaths");
    CHECK(QFile::copy(QStringLiteral(NT_NTPATHS), copy));
    CHECK(QFile::setPermissions(copy, QFile::permissions(copy) | QFile::ExeOwner));
    for (const char *name : {"Nt6Config.cmake", "Nt6CoreTargets.cmake", "Nt6FMQmlTargets.cmake", "Nt6FMTargets.cmake",
                             "Nt6CoreTargets-release.cmake", "Nt6ToolmocTargets.cmake"}) {
        QFile file(cmake + QLatin1Char('/') + QString::fromUtf8(name));
        CHECK(file.open(QIODevice::WriteOnly));
    }

    Run r = run(copy, {QStringLiteral("--describe")});
    CHECK(r.code == 0);
    const QJsonObject d = json(r.out);
    CHECK(d.value(QStringLiteral("relocated")).toBool());
    const QJsonObject paths = d.value(QStringLiteral("paths")).toObject();
    CHECK(paths.value(QStringLiteral("prefix")).toString() == root);
    CHECK(paths.value(QStringLiteral("bin")).toString() == root + QStringLiteral("/bin"));
    CHECK(paths.value(QStringLiteral("cmake")).toString() == cmake);
    CHECK(paths.value(QStringLiteral("include")).toString().startsWith(root + QLatin1Char('/')));
    const QJsonArray modules = d.value(QStringLiteral("modules")).toArray();
    CHECK(modules.size() == 3);
    CHECK(modules.at(0).toString() == QStringLiteral("Core") && modules.at(1).toString() == QStringLiteral("FM") &&
          modules.at(2).toString() == QStringLiteral("FMQml"));
    const QJsonObject tools = d.value(QStringLiteral("tools")).toObject();
    CHECK(tools.size() == 1 && tools.value(QStringLiteral("ntpaths")).toString() == copy);

    r = run(copy, {QStringLiteral("--query"), QStringLiteral("QT_INSTALL_PREFIX")});
    CHECK(r.code == 0 && r.out == root.toUtf8() + '\n');

    // Without the CMake package the copy is not an installation: it reports the one it was built for.
    CHECK(QFile::remove(cmake + QStringLiteral("/Nt6Config.cmake")));
    r = run(copy, {QStringLiteral("--query"), QStringLiteral("QT_INSTALL_PREFIX")});
    CHECK(r.code == 0 && r.out == prefix().toUtf8() + '\n');
}

void testStandardPaths() {
    Run r = ntpaths({QStringLiteral("--types")});
    CHECK(r.code == 0);
    const QList<QByteArray> types = r.out.trimmed().split('\n');
    CHECK(types.size() == 23 && types.first() == "AppConfigLocation" && types.contains("HomeLocation"));

    r = ntpaths({QStringLiteral("--writable-path"), QStringLiteral("HomeLocation")});
    CHECK(r.code == 0 && r.out == QDir::homePath().toUtf8() + '\n');

    r = ntpaths({QStringLiteral("--paths"), QStringLiteral("Home")});
    CHECK(r.code == 1 && r.err.trimmed() == "Unknown location: Home");

    r = ntpaths({QStringLiteral("--find-exe"), QStringLiteral("sh")});
    CHECK(r.code == 0 && r.out.trimmed().endsWith("/sh"));
    r = ntpaths({QStringLiteral("--find-exe"), QStringLiteral("no-such-program-for-ntpaths")});
    CHECK(r.code == 1 && r.out == "\n");

    r = ntpaths({QStringLiteral("--bogus")});
    CHECK(r.code != 0);
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    testVersion();
    testQuery();
    testDescribe();
    testRelocated();
    testStandardPaths();
    if (g_failures == 0)
        std::printf("ntpaths tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
