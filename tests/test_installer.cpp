// MIT License - see LICENSE
//
// Nt Installer: the archives (each format written, listed and read back, entries that try to leave the target
// directory, and the system's tar and unzip where they are installed), the data behind an installer binary, the
// settings, versions and variables, each operation performed and undone, and whole installations: an installer
// made by ntbinarycreator from packages written here is run from the command line and through PackageManagerCore,
// then its maintenance tool lists, removes components and removes everything.
//
// The tools are named by NT_NTBINARYCREATOR and NT_NTINSTALLERBASE; everything happens below a temporary directory.
#include <QtCore>
#include <QtInstaller>

#include "archive_p.h"
#include "binarycontent_p.h"

#include <cstdio>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

using namespace QInstaller;

namespace {

bool writeFile(const QString &path, const QByteArray &data, bool executable = false) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) || file.write(data) != data.size())
        return false;
    file.close();
    if (executable)
        QFile::setPermissions(path, QFile::permissions(path) | QFile::ExeOwner | QFile::ExeGroup | QFile::ExeOther);
    return true;
}

QByteArray readFile(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("<cannot read>");
}

struct Run {
    int exitCode = -1;
    QByteArray output;
};

Run run(const QString &program, const QStringList &arguments, const QByteArray &input = QByteArray()) {
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    // without a display, so that an installer given no command does not open its wizard
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.remove(QStringLiteral("DISPLAY"));
    environment.remove(QStringLiteral("WAYLAND_DISPLAY"));
    environment.remove(QStringLiteral("QT_QPA_PLATFORM"));
    process.setProcessEnvironment(environment);
    process.start(program, arguments);
    Run result;
    if (!process.waitForStarted(10000))
        return result;
    process.write(input);
    process.closeWriteChannel();
    process.waitForFinished(60000);
    result.output = process.readAllStandardOutput();
    result.exitCode = process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -2;
    return result;
}

QString findProgram(const QString &name) {
    for (const QString &dir : {QStringLiteral("/usr/bin"), QStringLiteral("/bin")}) {
        if (QFileInfo::exists(dir + QLatin1Char('/') + name))
            return dir + QLatin1Char('/') + name;
    }
    return QString();
}

// ---- Archives ------------------------------------------------------------------------------------------------------

const char *const kLongName = "a-directory-with-a-rather-long-name/and-another-one-inside-of-it/"
                              "a-file-whose-path-is-longer-than-the-hundred-bytes-of-a-tar-header.txt";

void makeTree(const QString &root) {
    writeFile(root + QStringLiteral("/tree/hello.txt"), "Hello\n");
    writeFile(root + QStringLiteral("/tree/bin/run.sh"), "#!/bin/sh\necho run\n", true);
    writeFile(root + QStringLiteral("/tree/empty"), "");
    writeFile(root + QStringLiteral("/tree/") + QLatin1String(kLongName), "long\n");
    QByteArray big;
    for (int i = 0; i < 40000; ++i)
        big += QByteArray::number(i * 7919) + '\n';
    writeFile(root + QStringLiteral("/tree/data/big.txt"), big);
    QDir().mkpath(root + QStringLiteral("/tree/nothing-in-here"));
    QFile::link(QStringLiteral("hello.txt"), root + QStringLiteral("/tree/link"));
    writeFile(root + QStringLiteral("/tree/umlaut-äö.txt"), "utf-8 name\n");
}

void checkTree(const QString &source, const QString &copy, bool times = true) {
    for (const char *name : {"hello.txt", "bin/run.sh", "empty", kLongName, "data/big.txt", "umlaut-äö.txt"}) {
        const QString relative = QString::fromUtf8(name);
        CHECK(QFileInfo(copy + QLatin1Char('/') + relative).isFile());
        CHECK(readFile(copy + QLatin1Char('/') + relative) == readFile(source + QLatin1Char('/') + relative));
    }
    CHECK(QFileInfo(copy + QStringLiteral("/bin/run.sh")).isExecutable());
    CHECK(!QFileInfo(copy + QStringLiteral("/hello.txt")).isExecutable());
    CHECK(QFileInfo(copy + QStringLiteral("/nothing-in-here")).isDir());
    CHECK(QFileInfo(copy + QStringLiteral("/link")).isSymLink());
    CHECK(QFileInfo(copy + QStringLiteral("/link")).readSymLink() == QLatin1String("hello.txt"));
    if (times)
        CHECK(QFileInfo(copy + QStringLiteral("/hello.txt")).lastModified().toSecsSinceEpoch() ==
              QFileInfo(source + QStringLiteral("/hello.txt")).lastModified().toSecsSinceEpoch());
}

QByteArray tarHeader(const QByteArray &name, char type, qint64 size, const QByteArray &link = QByteArray()) {
    QByteArray h(512, '\0');
    std::memcpy(h.data(), name.constData(), static_cast<size_t>(name.size()));
    std::memcpy(h.data() + 100, "0000644", 7);
    std::memcpy(h.data() + 124, QByteArray::number(size, 8).rightJustified(11, '0').constData(), 11);
    std::memcpy(h.data() + 136, "00000000000", 11);
    std::memset(h.data() + 148, ' ', 8);
    h[156] = type;
    std::memcpy(h.data() + 157, link.constData(), static_cast<size_t>(link.size()));
    std::memcpy(h.data() + 257, "ustar", 5);
    uint sum = 0;
    for (const char c : std::as_const(h))
        sum += static_cast<uchar>(c);
    std::memcpy(h.data() + 148, QByteArray::number(sum, 8).rightJustified(6, '0').constData(), 6);
    h[154] = '\0';
    return h;
}

void testArchives(const QString &root) {
    makeTree(root);
    const QString tree = root + QStringLiteral("/tree");
    CHECK(Archive::isSupported(Archive::Tar));
    CHECK(!Archive::isSupported(Archive::SevenZip));
    CHECK(Archive::formatFromFileName(QStringLiteral("x/1.0.0content.tar.gz")) == Archive::TarGz);
    CHECK(Archive::formatFromFileName(QStringLiteral("a.TXZ")) == Archive::TarXz);
    CHECK(Archive::formatFromFileName(QStringLiteral("a.7z")) == Archive::SevenZip);
    CHECK(Archive::formatFromFileName(QStringLiteral("a.txt")) == Archive::Unknown);
    CHECK(Archive::formatFromString(QStringLiteral("zip")) == Archive::Zip);

    for (const Archive::Format format : {Archive::Tar, Archive::TarGz, Archive::TarXz, Archive::TarZst, Archive::Zip}) {
        if (!Archive::isSupported(format)) {
            std::printf("skip: no %s archives in this build\n", Archive::suffix(format).toUtf8().constData());
            continue;
        }
        const QString suffix = Archive::suffix(format);
        const QString archive = root + QStringLiteral("/tree.") + suffix;
        QString error;
        CHECK(Archive::create(archive, {tree}, format, -1, &error));
        CHECK(error.isEmpty());
        QFile file(archive);
        CHECK(file.open(QIODevice::ReadOnly));
        CHECK(Archive::detect({&file, 0, -1}) == format);
        file.close();

        QList<Archive::Entry> entries;
        CHECK(Archive::list(archive, &entries, &error));
        QStringList paths;
        for (const Archive::Entry &entry : std::as_const(entries))
            paths.append(entry.path);
        CHECK(paths.contains(QStringLiteral("tree")));
        CHECK(paths.contains(QStringLiteral("tree/bin/run.sh")));
        CHECK(paths.contains(QStringLiteral("tree/") + QLatin1String(kLongName)));
        CHECK(paths.contains(QStringLiteral("tree/nothing-in-here")));
        for (const Archive::Entry &entry : std::as_const(entries)) {
            if (entry.path == QLatin1String("tree/bin/run.sh"))
                CHECK((entry.mode & 0100U) != 0 && entry.size == 19);
            if (entry.path == QLatin1String("tree/link"))
                CHECK(entry.isSymLink && entry.linkTarget == QLatin1String("hello.txt"));
        }

        const QString out = root + QStringLiteral("/out-") + suffix;
        QStringList created;
        CHECK(Archive::extract(archive, out, &created, &error));
        CHECK(error.isEmpty());
        checkTree(tree, out + QStringLiteral("/tree"));
        CHECK(created.contains(out + QStringLiteral("/tree/hello.txt")));
        CHECK(created.first() == out + QStringLiteral("/tree"));
        // what was written is what gets removed, and nothing else
        writeFile(out + QStringLiteral("/tree/mine.txt"), "kept\n");
        for (qsizetype i = created.size() - 1; i >= 0; --i) {
            if (QFileInfo(created.at(i)).isDir() && !QFileInfo(created.at(i)).isSymLink())
                QDir().rmdir(created.at(i));
            else
                QFile::remove(created.at(i));
        }
        CHECK(QDir(out + QStringLiteral("/tree")).entryList(QDir::AllEntries | QDir::NoDotAndDotDot) ==
              QStringList{QStringLiteral("mine.txt")});

        // an archive inside a larger file, as in an installer
        QFile padded(root + QStringLiteral("/padded"));
        CHECK(padded.open(QIODevice::ReadWrite | QIODevice::Truncate));
        padded.write(QByteArray(1000, 'x'));
        const QByteArray bytes = readFile(archive);
        padded.write(bytes);
        padded.write(QByteArray(777, 'y'));
        created.clear();
        CHECK(Archive::extract({&padded, 1000, bytes.size()}, root + QStringLiteral("/window-") + suffix, &created,
                               &error));
        checkTree(tree, root + QStringLiteral("/window-") + suffix + QStringLiteral("/tree"));

        // a damaged archive is an error and not a crash
        QByteArray broken = bytes;
        broken.truncate(broken.size() / 2);
        writeFile(root + QStringLiteral("/broken.") + suffix, broken);
        if (format != Archive::Tar)
            CHECK(!Archive::extract(root + QStringLiteral("/broken.") + suffix, root + QStringLiteral("/broken-out"),
                                    nullptr, &error));
        if (format != Archive::Tar)
            CHECK(!error.isEmpty());
    }

    // entries that would land outside the target directory
    QString error;
    writeFile(root + QStringLiteral("/escape.tar"), tarHeader("../escaped.txt", '0', 5) +
                                                        QByteArray("evil\n").leftJustified(512, '\0') +
                                                        QByteArray(1024, '\0'));
    CHECK(
        !Archive::extract(root + QStringLiteral("/escape.tar"), root + QStringLiteral("/escape/in"), nullptr, &error));
    CHECK(error.contains(QStringLiteral("outside")));
    CHECK(!QFileInfo::exists(root + QStringLiteral("/escape/escaped.txt")));
    writeFile(root + QStringLiteral("/absolute.tar"), tarHeader(root.toUtf8() + "/absolute.txt", '0', 5) +
                                                          QByteArray("evil\n").leftJustified(512, '\0') +
                                                          QByteArray(1024, '\0'));
    CHECK(!Archive::extract(root + QStringLiteral("/absolute.tar"), root + QStringLiteral("/escape/in"), nullptr,
                            &error));
    CHECK(!QFileInfo::exists(root + QStringLiteral("/absolute.txt")));
    // a link out of the directory, then a file through it
    QDir().mkpath(root + QStringLiteral("/victim"));
    writeFile(root + QStringLiteral("/through.tar"),
              tarHeader("door", '2', 0, (root + QStringLiteral("/victim")).toUtf8()) +
                  tarHeader("door/planted.txt", '0', 5) + QByteArray("evil\n").leftJustified(512, '\0') +
                  QByteArray(1024, '\0'));
    CHECK(!Archive::extract(root + QStringLiteral("/through.tar"), root + QStringLiteral("/escape/in2"), nullptr,
                            &error));
    CHECK(error.contains(QStringLiteral("symbolic link")));
    CHECK(!QFileInfo::exists(root + QStringLiteral("/victim/planted.txt")));
    // a wrong checksum
    QByteArray bad = tarHeader("fine.txt", '0', 0);
    bad[0] = 'F';
    writeFile(root + QStringLiteral("/bad.tar"), bad + QByteArray(1024, '\0'));
    CHECK(!Archive::extract(root + QStringLiteral("/bad.tar"), root + QStringLiteral("/escape/in3"), nullptr, &error));
    // 7z says what to use
    writeFile(root + QStringLiteral("/a.7z"), QByteArray("7z\xbc\xaf\x27\x1c\x00\x04", 8) + QByteArray(100, '\0'));
    CHECK(!Archive::extract(root + QStringLiteral("/a.7z"), root + QStringLiteral("/escape/in4"), nullptr, &error));
    CHECK(error.contains(QStringLiteral("7z")));

    // the system's tools read what Nt writes, and Nt reads what they write
    const QString tar = findProgram(QStringLiteral("tar"));
    if (!tar.isEmpty() && Archive::isSupported(Archive::TarGz)) {
        QDir().mkpath(root + QStringLiteral("/systar"));
        CHECK(run(tar, {QStringLiteral("-xzf"), root + QStringLiteral("/tree.tar.gz"), QStringLiteral("-C"),
                        root + QStringLiteral("/systar")})
                  .exitCode == 0);
        checkTree(tree, root + QStringLiteral("/systar/tree"));
        CHECK(run(tar, {QStringLiteral("-czf"), root + QStringLiteral("/bytar.tar.gz"), QStringLiteral("-C"), root,
                        QStringLiteral("tree")})
                  .exitCode == 0);
        CHECK(Archive::extract(root + QStringLiteral("/bytar.tar.gz"), root + QStringLiteral("/fromtar"), nullptr,
                               &error));
        checkTree(tree, root + QStringLiteral("/fromtar/tree"));
    } else {
        std::printf("skip: no tar to compare with\n");
    }
    const QString unzip = findProgram(QStringLiteral("unzip"));
    if (!unzip.isEmpty() && Archive::isSupported(Archive::Zip)) {
        CHECK(run(unzip, {QStringLiteral("-q"), root + QStringLiteral("/tree.zip"), QStringLiteral("-d"),
                          root + QStringLiteral("/sysunzip")})
                  .exitCode == 0);
        CHECK(readFile(root + QStringLiteral("/sysunzip/tree/data/big.txt")) ==
              readFile(tree + QStringLiteral("/data/big.txt")));
        CHECK(QFileInfo(root + QStringLiteral("/sysunzip/tree/bin/run.sh")).isExecutable());
        CHECK(QFileInfo(root + QStringLiteral("/sysunzip/tree/link")).isSymLink());
    } else {
        std::printf("skip: no unzip to compare with\n");
    }
    const QString zip = findProgram(QStringLiteral("zip"));
    if (!zip.isEmpty() && Archive::isSupported(Archive::Zip)) {
        QProcess process;
        process.setWorkingDirectory(root);
        process.start(zip, {QStringLiteral("-qry"), QStringLiteral("byzip.zip"), QStringLiteral("tree")});
        CHECK(process.waitForFinished(60000) && process.exitCode() == 0);
        CHECK(
            Archive::extract(root + QStringLiteral("/byzip.zip"), root + QStringLiteral("/fromzip"), nullptr, &error));
        checkTree(tree, root + QStringLiteral("/fromzip/tree"));
    } else {
        std::printf("skip: no zip to compare with\n");
    }
}

// ---- The data behind a binary --------------------------------------------------------------------------------------

void testBinaryContent(const QString &root) {
    const QString path = root + QStringLiteral("/binary");
    writeFile(root + QStringLiteral("/segment-file"), QByteArray(200000, 'f'));
    {
        QFile file(path);
        CHECK(file.open(QIODevice::WriteOnly));
        file.write(QByteArray(12345, 's')); // the stub
        BinaryContent::Writer writer(&file);
        CHECK(writer.addData(QStringLiteral("config/config.xml"), "<Installer/>"));
        CHECK(writer.addFile(QStringLiteral("archives/a/1.0content.tar"), root + QStringLiteral("/segment-file")));
        CHECK(writer.addData(QStringLiteral("empty"), QByteArray()));
        CHECK(writer.finish());
    }
    QString error;
    BinaryContent content;
    CHECK(content.open(path, &error));
    CHECK(content.stubSize() == 12345);
    CHECK(content.names() == QStringList({QStringLiteral("config/config.xml"),
                                          QStringLiteral("archives/a/1.0content.tar"), QStringLiteral("empty")}));
    CHECK(content.names(QStringLiteral("archives/")).size() == 1);
    CHECK(content.read(QStringLiteral("config/config.xml"), &error) == "<Installer/>");
    CHECK(content.read(QStringLiteral("empty"), &error).isEmpty() && error.isEmpty());
    CHECK(content.segment(QStringLiteral("archives/a/1.0content.tar")).size == 200000);
    CHECK(content.verify(QStringLiteral("archives/a/1.0content.tar"), &error));
    content.read(QStringLiteral("nothing"), &error);
    CHECK(!error.isEmpty());
    content.close();

    // a file without data is not an error, a damaged one is
    writeFile(root + QStringLiteral("/plain"), QByteArray(5000, 'p'));
    BinaryContent plain;
    CHECK(!plain.open(root + QStringLiteral("/plain"), &error));
    CHECK(error.isEmpty());
    QByteArray bytes = readFile(path);
    bytes[12345 + 20] = 'X'; // inside the second segment
    writeFile(root + QStringLiteral("/flipped"), bytes);
    BinaryContent flipped;
    CHECK(flipped.open(root + QStringLiteral("/flipped"), &error));
    CHECK(!flipped.verify(QStringLiteral("archives/a/1.0content.tar"), &error));
    CHECK(!error.isEmpty());
    bytes = readFile(path);
    bytes[bytes.size() - 60] = static_cast<char>(bytes[bytes.size() - 60] ^ 1); // inside the index
    writeFile(root + QStringLiteral("/badindex"), bytes);
    BinaryContent badIndex;
    CHECK(!badIndex.open(root + QStringLiteral("/badindex"), &error));
    CHECK(!error.isEmpty());
}

// ---- Settings, versions, variables ---------------------------------------------------------------------------------

const char *const kConfig = R"(<?xml version="1.0" encoding="UTF-8"?>
<Installer>
    <Name>Nt Product</Name>
    <Version>1.2.3</Version>
    <Title>Nt Product Installer</Title>
    <Publisher>Vendor &amp; Co</Publisher>
    <ProductUrl>https://example.org</ProductUrl>
    <StartMenuDir>Vendor</StartMenuDir>
    <TargetDir>@HomeDir@/nt-product</TargetDir>
    <MaintenanceToolName>maintain</MaintenanceToolName>
    <RunProgram>@TargetDir@/bin/app</RunProgram>
    <RunProgramArguments>
        <Argument>--first</Argument>
        <Argument>two words</Argument>
    </RunProgramArguments>
    <Logo>logo.png</Logo>
    <AllowSpaceInPath>false</AllowSpaceInPath>
    <RemoteRepositories>
        <Repository>
            <Url>https://example.org/repository</Url>
            <Enabled>1</Enabled>
        </Repository>
    </RemoteRepositories>
</Installer>
)";

void testSettings(const QString &root) {
    QString error;
    const Settings settings = Settings::fromData(kConfig, QStringLiteral("/prefix"), &error);
    CHECK(settings.isValid());
    CHECK(settings.applicationName() == QLatin1String("Nt Product"));
    CHECK(settings.version() == QLatin1String("1.2.3"));
    CHECK(settings.title() == QLatin1String("Nt Product Installer"));
    CHECK(settings.publisher() == QLatin1String("Vendor & Co"));
    CHECK(settings.url() == QLatin1String("https://example.org"));
    CHECK(settings.startMenuDir() == QLatin1String("Vendor"));
    CHECK(settings.targetDir() == QLatin1String("@HomeDir@/nt-product"));
    CHECK(settings.adminTargetDir() == settings.targetDir());
    CHECK(settings.maintenanceToolName() == QLatin1String("maintain"));
    CHECK(settings.maintenanceToolIniFile() == QLatin1String("maintain.ini"));
    CHECK(settings.removeTargetDir());
    CHECK(!settings.allowSpaceInPath());
    CHECK(!settings.allowNonAsciiCharacters());
    CHECK(settings.runProgram() == QLatin1String("@TargetDir@/bin/app"));
    CHECK(settings.runProgramArguments() == QStringList({QStringLiteral("--first"), QStringLiteral("two words")}));
    CHECK(settings.logo() == QLatin1String("/prefix/logo.png"));
    CHECK(settings.watermark().isEmpty());
    CHECK(settings.containsValue(QStringLiteral("Logo")) && !settings.containsValue(QStringLiteral("Banner")));
    CHECK(settings.value(QStringLiteral("Nothing"), 7).toInt() == 7);
    const QVariantList repositories = settings.value(QStringLiteral("RemoteRepositories")).toList();
    CHECK(repositories.size() == 1);
    CHECK(repositories.value(0).toMap().value(QStringLiteral("Url")).toString() ==
          QLatin1String("https://example.org/repository"));
    CHECK(Settings::fileKeys().contains(QStringLiteral("ControlScript")));

    const Settings defaults =
        Settings::fromData("<Installer><Name>N</Name><Version>1</Version></Installer>", QString());
    CHECK(defaults.isValid());
    CHECK(defaults.maintenanceToolName() == QLatin1String("maintenancetool"));
    CHECK(defaults.targetDir() == QLatin1String("@RootDir@InstallationDirectory"));
    CHECK(defaults.allowSpaceInPath());

    CHECK(!Settings().isValid());
    CHECK(!Settings::fromData("<Installer><Name>N</Name></Installer>", QString(), &error).isValid());
    CHECK(error.contains(QStringLiteral("Version")));
    CHECK(!Settings::fromData("<Other/>", QString(), &error).isValid());
    CHECK(!Settings::fromData("<Installer><Name>N</Name><Version>1</Installer>", QString(), &error).isValid());
    CHECK(!Settings::fromFileAndPrefix(root + QStringLiteral("/no-such-config.xml"), root, &error).isValid());
    CHECK(error.contains(QStringLiteral("no-such-config.xml")));
    writeFile(root + QStringLiteral("/config.xml"), kConfig);
    CHECK(Settings::fromFileAndPrefix(root + QStringLiteral("/config.xml"), root).logo() ==
          root + QStringLiteral("/logo.png"));
}

void testVersions() {
    CHECK(PackageManagerCore::compareVersions(QStringLiteral("1.0"), QStringLiteral("1.0")) == 0);
    CHECK(PackageManagerCore::compareVersions(QStringLiteral("1.0.1"), QStringLiteral("1.0")) > 0);
    CHECK(PackageManagerCore::compareVersions(QStringLiteral("1.9"), QStringLiteral("1.10")) < 0);
    CHECK(PackageManagerCore::compareVersions(QStringLiteral("2.0.0-1"), QStringLiteral("2.0.0-2")) < 0);
    CHECK(PackageManagerCore::compareVersions(QStringLiteral("1.0.0-beta"), QStringLiteral("1.0.0-alpha")) > 0);
    CHECK(PackageManagerCore::versionMatches(QStringLiteral("1.2"), QStringLiteral("1.2")));
    CHECK(!PackageManagerCore::versionMatches(QStringLiteral("1.3"), QStringLiteral("1.2")));
    CHECK(PackageManagerCore::versionMatches(QStringLiteral("1.3"), QStringLiteral(">=1.2")));
    CHECK(PackageManagerCore::versionMatches(QStringLiteral("1.2"), QStringLiteral(">=1.2")));
    CHECK(!PackageManagerCore::versionMatches(QStringLiteral("1.2"), QStringLiteral(">1.2")));
    CHECK(PackageManagerCore::versionMatches(QStringLiteral("1.1"), QStringLiteral("<1.2")));
    CHECK(PackageManagerCore::versionMatches(QStringLiteral("1.2"), QStringLiteral("<=1.2")));
    CHECK(PackageManagerCore::versionMatches(QStringLiteral("1.2"), QStringLiteral("=1.2")));
}

// ---- Operations ----------------------------------------------------------------------------------------------------

struct Performed {
    std::unique_ptr<Operation> operation;
    bool ok = false;
};

Performed perform(const QString &name, const QStringList &arguments) {
    Performed result;
    result.operation.reset(Operation::create(name, nullptr));
    if (!result.operation)
        return result;
    result.operation->setArguments(arguments);
    result.operation->backup();
    result.ok = result.operation->performOperation();
    return result;
}

class TouchOperation : public Operation {
public:
    explicit TouchOperation(PackageManagerCore *core) : Operation(core) { setName(QStringLiteral("Touch")); }
    bool performOperation() override {
        if (!checkArgumentCount(1, 1, QStringLiteral("<file>")))
            return false;
        QFile file(arguments().at(0));
        return file.open(QIODevice::WriteOnly | QIODevice::Append);
    }
    bool undoOperation() override { return QFile::remove(arguments().at(0)); }
};

void testOperations(const QString &root) {
    const QString dir = root + QStringLiteral("/ops");
    QDir().mkpath(dir);
    const QStringList names = Operation::registeredOperations();
    for (const char *name : {"Copy", "Move", "SimpleMoveFile", "Delete", "Mkdir", "Rmdir", "AppendFile", "PrependFile",
                             "Replace", "LineReplace", "Execute", "ConsumeOutput", "Extract", "CreateLink",
                             "CopyDirectory", "Settings", "License", "MinimumProgress"})
        CHECK(names.contains(QLatin1String(name)));
    CHECK(Operation::create(QStringLiteral("NoSuchOperation"), nullptr) == nullptr);

    // Copy: onto nothing, and onto a file that comes back
    writeFile(dir + QStringLiteral("/source.txt"), "source\n");
    {
        Performed p =
            perform(QStringLiteral("Copy"), {dir + QStringLiteral("/source.txt"), dir + QStringLiteral("/copy.txt")});
        CHECK(p.ok && p.operation->name() == QLatin1String("Copy") && p.operation->error() == Operation::NoError);
        CHECK(readFile(dir + QStringLiteral("/copy.txt")) == "source\n");
        CHECK(p.operation->undoOperation());
        CHECK(!QFileInfo::exists(dir + QStringLiteral("/copy.txt")));
    }
    {
        writeFile(dir + QStringLiteral("/old.txt"), "old\n");
        Performed p =
            perform(QStringLiteral("Copy"), {dir + QStringLiteral("/source.txt"), dir + QStringLiteral("/old.txt")});
        CHECK(p.ok && readFile(dir + QStringLiteral("/old.txt")) == "source\n");
        CHECK(p.operation->undoOperation());
        CHECK(readFile(dir + QStringLiteral("/old.txt")) == "old\n");
    }
    {
        Performed p = perform(QStringLiteral("Copy"), {dir + QStringLiteral("/source.txt")});
        CHECK(!p.ok && p.operation->error() == Operation::InvalidArguments);
        CHECK(p.operation->errorString().contains(QStringLiteral("exactly 2")));
        Performed missing =
            perform(QStringLiteral("Copy"), {dir + QStringLiteral("/none.txt"), dir + QStringLiteral("/x.txt")});
        CHECK(!missing.ok && missing.operation->error() == Operation::UserDefinedError);
    }
    // Move and SimpleMoveFile
    for (const char *name : {"Move", "SimpleMoveFile"}) {
        writeFile(dir + QStringLiteral("/from.txt"), "moving\n");
        Performed p =
            perform(QLatin1String(name), {dir + QStringLiteral("/from.txt"), dir + QStringLiteral("/to.txt")});
        CHECK(p.ok && !QFileInfo::exists(dir + QStringLiteral("/from.txt")));
        CHECK(readFile(dir + QStringLiteral("/to.txt")) == "moving\n");
        CHECK(p.operation->undoOperation());
        CHECK(readFile(dir + QStringLiteral("/from.txt")) == "moving\n" &&
              !QFileInfo::exists(dir + QStringLiteral("/to.txt")));
    }
    // Delete
    {
        Performed p = perform(QStringLiteral("Delete"), {dir + QStringLiteral("/from.txt")});
        CHECK(p.ok && !QFileInfo::exists(dir + QStringLiteral("/from.txt")));
        CHECK(p.operation->undoOperation());
        CHECK(readFile(dir + QStringLiteral("/from.txt")) == "moving\n");
    }
    // Mkdir removes what it made and nothing above it; Rmdir wants an empty directory
    {
        Performed p = perform(QStringLiteral("Mkdir"), {dir + QStringLiteral("/a/b/c")});
        CHECK(p.ok && QFileInfo(dir + QStringLiteral("/a/b/c")).isDir());
        CHECK(p.operation->value(QStringLiteral("made")).toStringList().size() == 3);
        CHECK(p.operation->undoOperation());
        CHECK(!QFileInfo::exists(dir + QStringLiteral("/a")) && QFileInfo(dir).isDir());
        QDir().mkpath(dir + QStringLiteral("/kept"));
        Performed again = perform(QStringLiteral("Mkdir"), {dir + QStringLiteral("/kept/new")});
        writeFile(dir + QStringLiteral("/kept/new/user.txt"), "user\n");
        CHECK(again.operation->undoOperation());
        CHECK(QFileInfo::exists(dir + QStringLiteral("/kept/new/user.txt")));
        Performed full = perform(QStringLiteral("Rmdir"), {dir + QStringLiteral("/kept/new")});
        CHECK(!full.ok);
        QFile::remove(dir + QStringLiteral("/kept/new/user.txt"));
        Performed empty = perform(QStringLiteral("Rmdir"), {dir + QStringLiteral("/kept/new")});
        CHECK(empty.ok && !QFileInfo::exists(dir + QStringLiteral("/kept/new")));
        CHECK(empty.operation->undoOperation() && QFileInfo(dir + QStringLiteral("/kept/new")).isDir());
    }
    // the four that edit a file
    {
        writeFile(dir + QStringLiteral("/edit.txt"), "one\nkey=old\nthree\n");
        Performed append =
            perform(QStringLiteral("AppendFile"), {dir + QStringLiteral("/edit.txt"), QStringLiteral("four\n")});
        CHECK(append.ok && readFile(dir + QStringLiteral("/edit.txt")) == "one\nkey=old\nthree\nfour\n");
        Performed prepend =
            perform(QStringLiteral("PrependFile"), {dir + QStringLiteral("/edit.txt"), QStringLiteral("zero\n")});
        CHECK(prepend.ok && readFile(dir + QStringLiteral("/edit.txt")).startsWith("zero\none\n"));
        Performed replace = perform(QStringLiteral("Replace"),
                                    {dir + QStringLiteral("/edit.txt"), QStringLiteral("three"), QStringLiteral("3")});
        CHECK(replace.ok && readFile(dir + QStringLiteral("/edit.txt")).contains("\n3\n"));
        Performed regex = perform(QStringLiteral("Replace"), {dir + QStringLiteral("/edit.txt"), QStringLiteral("o+ne"),
                                                              QStringLiteral("1"), QStringLiteral("regex")});
        CHECK(regex.ok && readFile(dir + QStringLiteral("/edit.txt")).contains("\n1\n"));
        Performed line = perform(QStringLiteral("LineReplace"), {dir + QStringLiteral("/edit.txt"),
                                                                 QStringLiteral("key="), QStringLiteral("key=new")});
        CHECK(line.ok && readFile(dir + QStringLiteral("/edit.txt")) == "zero\n1\nkey=new\n3\nfour\n");
        CHECK(line.operation->undoOperation() && regex.operation->undoOperation() &&
              replace.operation->undoOperation());
        CHECK(prepend.operation->undoOperation() && append.operation->undoOperation());
        CHECK(readFile(dir + QStringLiteral("/edit.txt")) == "one\nkey=old\nthree\n");
        Performed fresh =
            perform(QStringLiteral("AppendFile"), {dir + QStringLiteral("/fresh.txt"), QStringLiteral("text")});
        CHECK(fresh.ok && readFile(dir + QStringLiteral("/fresh.txt")) == "text");
        CHECK(fresh.operation->undoOperation() && !QFileInfo::exists(dir + QStringLiteral("/fresh.txt")));
        CHECK(!perform(QStringLiteral("Replace"),
                       {dir + QStringLiteral("/none.txt"), QStringLiteral("a"), QStringLiteral("b")})
                   .ok);
    }
    // Execute: exit codes, the working directory, the command that undoes
    {
        CHECK(perform(QStringLiteral("Execute"),
                      {QStringLiteral("/bin/sh"), QStringLiteral("-c"), QStringLiteral("exit 0")})
                  .ok);
        Performed failing = perform(QStringLiteral("Execute"),
                                    {QStringLiteral("/bin/sh"), QStringLiteral("-c"), QStringLiteral("exit 3")});
        CHECK(!failing.ok && failing.operation->errorString().contains(QStringLiteral("3")));
        CHECK(perform(QStringLiteral("Execute"), {QStringLiteral("{0,3}"), QStringLiteral("/bin/sh"),
                                                  QStringLiteral("-c"), QStringLiteral("exit 3")})
                  .ok);
        Performed message = perform(QStringLiteral("Execute"),
                                    {QStringLiteral("/bin/sh"), QStringLiteral("-c"), QStringLiteral("exit 1"),
                                     QStringLiteral("errormessage=It went wrong.")});
        CHECK(!message.ok && message.operation->errorString() == QLatin1String("It went wrong."));
        CHECK(!perform(QStringLiteral("Execute"), {dir + QStringLiteral("/no-such-program")}).ok);
        Performed both =
            perform(QStringLiteral("Execute"),
                    {QStringLiteral("/bin/sh"), QStringLiteral("-c"), QStringLiteral("echo done > made.txt"),
                     QStringLiteral("workingdirectory=") + dir, QStringLiteral("UNDOEXECUTE"),
                     QStringLiteral("/bin/sh"), QStringLiteral("-c"), QStringLiteral("rm made.txt")});
        CHECK(both.ok && readFile(dir + QStringLiteral("/made.txt")) == "done\n");
        CHECK(both.operation->undoOperation() && !QFileInfo::exists(dir + QStringLiteral("/made.txt")));
    }
    // CreateLink
    {
        Performed p = perform(QStringLiteral("CreateLink"),
                              {dir + QStringLiteral("/alias"), dir + QStringLiteral("/source.txt")});
        CHECK(p.ok && QFileInfo(dir + QStringLiteral("/alias")).isSymLink());
        CHECK(readFile(dir + QStringLiteral("/alias")) == "source\n");
        CHECK(p.operation->undoOperation() && !QFileInfo(dir + QStringLiteral("/alias")).isSymLink());
        CHECK(QFileInfo::exists(dir + QStringLiteral("/source.txt")));
    }
    // CopyDirectory and Extract take away what they wrote and leave what was there
    {
        const QString tree = root + QStringLiteral("/tree");
        QDir().mkpath(dir + QStringLiteral("/copied"));
        writeFile(dir + QStringLiteral("/copied/user.txt"), "user\n");
        Performed p = perform(QStringLiteral("CopyDirectory"), {tree, dir + QStringLiteral("/copied")});
        CHECK(p.ok);
        checkTree(tree, dir + QStringLiteral("/copied"), false); // a copy is new
        CHECK(p.operation->undoOperation());
        CHECK(QDir(dir + QStringLiteral("/copied")).entryList(QDir::AllEntries | QDir::NoDotAndDotDot) ==
              QStringList{QStringLiteral("user.txt")});
        CHECK(
            !perform(QStringLiteral("CopyDirectory"), {tree + QStringLiteral("/hello.txt"), dir + QStringLiteral("/x")})
                 .ok);
        writeFile(dir + QStringLiteral("/clash/hello.txt"), "mine\n");
        CHECK(!perform(QStringLiteral("CopyDirectory"), {tree, dir + QStringLiteral("/clash")}).ok);
        Performed forced = perform(QStringLiteral("CopyDirectory"),
                                   {tree, dir + QStringLiteral("/clash"), QStringLiteral("forceOverwrite")});
        CHECK(forced.ok && readFile(dir + QStringLiteral("/clash/hello.txt")) == "Hello\n");

        const QString archive = root + QStringLiteral("/tree.tar");
        Performed extract = perform(QStringLiteral("Extract"), {archive, dir + QStringLiteral("/extracted")});
        CHECK(extract.ok);
        checkTree(tree, dir + QStringLiteral("/extracted/tree"));
        writeFile(dir + QStringLiteral("/extracted/tree/user.txt"), "user\n");
        CHECK(extract.operation->undoOperation());
        CHECK(QDir(dir + QStringLiteral("/extracted/tree")).entryList(QDir::AllEntries | QDir::NoDotAndDotDot) ==
              QStringList{QStringLiteral("user.txt")});
        Performed none =
            perform(QStringLiteral("Extract"), {root + QStringLiteral("/no.tar"), dir + QStringLiteral("/extracted")});
        CHECK(!none.ok && none.operation->errorString().contains(QStringLiteral("no.tar")));
    }
    // Settings
    {
        const QString ini = dir + QStringLiteral("/conf/app.ini");
        const QString path = QStringLiteral("path=") + ini;
        Performed set =
            perform(QStringLiteral("Settings"), {path, QStringLiteral("method=set"), QStringLiteral("key=group/name"),
                                                 QStringLiteral("value=first")});
        CHECK(set.ok && QSettings(ini, QSettings::IniFormat).value(QStringLiteral("group/name")).toString() ==
                            QLatin1String("first"));
        Performed again =
            perform(QStringLiteral("Settings"), {path, QStringLiteral("method=set"), QStringLiteral("key=group/name"),
                                                 QStringLiteral("value=second")});
        CHECK(again.ok && QSettings(ini, QSettings::IniFormat).value(QStringLiteral("group/name")).toString() ==
                              QLatin1String("second"));
        CHECK(again.operation->undoOperation());
        CHECK(QSettings(ini, QSettings::IniFormat).value(QStringLiteral("group/name")).toString() ==
              QLatin1String("first"));
        Performed add = perform(QStringLiteral("Settings"), {path, QStringLiteral("method=add_array_value"),
                                                             QStringLiteral("key=list"), QStringLiteral("value=one")});
        Performed two = perform(QStringLiteral("Settings"), {path, QStringLiteral("method=add_array_value"),
                                                             QStringLiteral("key=list"), QStringLiteral("value=two")});
        CHECK(add.ok && two.ok);
        CHECK(QSettings(ini, QSettings::IniFormat).value(QStringLiteral("list")).toStringList() ==
              QStringList({QStringLiteral("one"), QStringLiteral("two")}));
        Performed removed =
            perform(QStringLiteral("Settings"), {path, QStringLiteral("method=remove_array_value"),
                                                 QStringLiteral("key=list"), QStringLiteral("value=one")});
        CHECK(removed.ok && QSettings(ini, QSettings::IniFormat).value(QStringLiteral("list")).toStringList() ==
                                QStringList{QStringLiteral("two")});
        CHECK(set.operation->undoOperation());
        CHECK(!QSettings(ini, QSettings::IniFormat).contains(QStringLiteral("group/name")));
        Performed bad =
            perform(QStringLiteral("Settings"), {path, QStringLiteral("method=shout"), QStringLiteral("key=k")});
        CHECK(!bad.ok && bad.operation->error() == Operation::InvalidArguments);
    }
    // an operation of one's own
    Operation::registerOperation<TouchOperation>(QStringLiteral("Touch"));
    {
        Performed p = perform(QStringLiteral("Touch"), {dir + QStringLiteral("/touched")});
        CHECK(p.ok && QFileInfo::exists(dir + QStringLiteral("/touched")));
        CHECK(p.operation->argumentKeyValue(QStringLiteral("nothing"), QStringLiteral("default")) ==
              QLatin1String("default"));
        CHECK(p.operation->undoOperation() && !QFileInfo::exists(dir + QStringLiteral("/touched")));
        CHECK(Operation::registeredOperations().contains(QStringLiteral("Touch")));
    }
}

// ---- Whole installations -------------------------------------------------------------------------------------------

QByteArray packageXml(const QByteArray &displayName, const QByteArray &version, const QByteArray &more) {
    return "<?xml version=\"1.0\"?>\n<Package>\n    <DisplayName>" + displayName +
           "</DisplayName>\n    <Description>The " + displayName + " of the test.</Description>\n    <Version>" +
           version + "</Version>\n    <ReleaseDate>2026-12-10</ReleaseDate>\n" + more + "</Package>\n";
}

void makePackages(const QString &root) {
    const QString config = root + QStringLiteral("/project/config");
    const QString packages = root + QStringLiteral("/project/packages");
    writeFile(config + QStringLiteral("/config.xml"),
              "<Installer>\n<Name>Nt Product</Name>\n<Version>1.2.3</Version>\n<Title>Nt Product Installer</Title>\n"
              "<Publisher>Vendor</Publisher>\n<TargetDir>@HomeDir@/nt-product-test</TargetDir>\n<Logo>logo.png</"
              "Logo>\n</Installer>\n");
    writeFile(config + QStringLiteral("/logo.png"), "not really a picture");

    // the product: a directory and loose files, a license, operations in package.xml
    const QString product = packages + QStringLiteral("/com.vendor.product");
    writeFile(product + QStringLiteral("/meta/package.xml"),
              packageXml("Product", "1.2.3-1",
                         "    <Default>true</Default>\n    <SortingPriority>10</SortingPriority>\n"
                         "    <Licenses><License name=\"Test License\" file=\"license.txt\"/></Licenses>\n"
                         "    <Operations>\n"
                         "        <Operation name=\"Mkdir\"><Argument>@TargetDir@/var/cache</Argument></Operation>\n"
                         "        <Operation name=\"AppendFile\"><Argument>@TargetDir@/var/info.txt</Argument>"
                         "<Argument>@ProductName@ @ProductVersion@ in @TargetDir@</Argument></Operation>\n"
                         "    </Operations>\n"));
    writeFile(product + QStringLiteral("/meta/license.txt"), "You may run this test.\n");
    writeFile(product + QStringLiteral("/data/bin/app"), "#!/bin/sh\necho app\n", true);
    writeFile(product + QStringLiteral("/data/lib/libapp.so.1"), QByteArray(50000, 'l'));
    QFile::link(QStringLiteral("libapp.so.1"), product + QStringLiteral("/data/lib/libapp.so"));
    writeFile(product + QStringLiteral("/data/README.txt"), "Read me.\n");
    writeFile(product + QStringLiteral("/data/CHANGES.txt"), "Nothing yet.\n");

    // documentation: a child, not default, needs the virtual tools in a version
    const QString docs = packages + QStringLiteral("/com.vendor.product.docs");
    writeFile(docs + QStringLiteral("/meta/package.xml"),
              packageXml("Documentation", "1.0", "    <Dependencies>com.vendor.tools-&gt;=2.0</Dependencies>\n"));
    writeFile(docs + QStringLiteral("/data/doc/index.html"), "<html/>\n");

    const QString tools = packages + QStringLiteral("/com.vendor.tools");
    writeFile(tools + QStringLiteral("/meta/package.xml"), packageXml("Tools", "2.1", "    <Virtual>true</Virtual>\n"));
    writeFile(tools + QStringLiteral("/data/tools/tool"), "#!/bin/sh\n", true);

    // comes by itself once the documentation is there
    const QString search = packages + QStringLiteral("/com.vendor.search");
    writeFile(search + QStringLiteral("/meta/package.xml"),
              packageXml("Search index", "1.0", "    <AutoDependOn>com.vendor.product.docs</AutoDependOn>\n"));
    writeFile(search + QStringLiteral("/data/doc/search.idx"), "index\n");

    // fails after it has done something
    const QString broken = packages + QStringLiteral("/com.vendor.broken");
    writeFile(broken + QStringLiteral("/meta/package.xml"),
              packageXml("Broken", "1.0",
                         "    <Operations>\n"
                         "        <Operation name=\"Execute\"><Argument>/bin/sh</Argument><Argument>-c</Argument>"
                         "<Argument>exit 9</Argument></Operation>\n"
                         "    </Operations>\n"));
    writeFile(broken + QStringLiteral("/data/broken/file.txt"), "should not stay\n");

    // needs a version that is not there
    const QString picky = packages + QStringLiteral("/com.vendor.picky");
    writeFile(picky + QStringLiteral("/meta/package.xml"),
              packageXml("Picky", "1.0", "    <Dependencies>com.vendor.tools-3.0</Dependencies>\n"));
}

QStringList listTree(const QString &dir, const QString &prefix = QString()) {
    QStringList result;
    const QFileInfoList entries =
        QDir(dir).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &entry : entries) {
        result.append(prefix + entry.fileName());
        if (entry.isDir() && !entry.isSymLink())
            result += listTree(entry.absoluteFilePath(), prefix + entry.fileName() + QLatin1Char('/'));
    }
    return result;
}

void testInstallations(const QString &root, const QString &creator, const QString &base) {
    makePackages(root);
    const QString project = root + QStringLiteral("/project");
    const QString installer = root + QStringLiteral("/installer.run");
    const QStringList common = {QStringLiteral("-c"), project + QStringLiteral("/config/config.xml"),
                                QStringLiteral("-p"), project + QStringLiteral("/packages"),
                                QStringLiteral("-t"), base};

    // the creator and its complaints
    Run made = run(creator, common + QStringList{QStringLiteral("--offline-only"), installer});
    CHECK(made.exitCode == 0);
    if (made.exitCode != 0)
        std::printf("%s\n", made.output.constData());
    CHECK(QFileInfo(installer).isExecutable());
    CHECK(QFileInfo(installer).size() > QFileInfo(base).size());
    CHECK(run(creator, {QStringLiteral("-c"), project + QStringLiteral("/none.xml"), QStringLiteral("-p"),
                        project + QStringLiteral("/packages"), root + QStringLiteral("/x.run")})
              .exitCode == 1);
    CHECK(run(creator,
              common + QStringList{QStringLiteral("--af"), QStringLiteral("7z"), root + QStringLiteral("/x.run")})
              .output.contains("7z"));
    CHECK(run(creator, common + QStringList{QStringLiteral("-i"), QStringLiteral("com.vendor.nothing"),
                                            root + QStringLiteral("/x.run")})
              .exitCode == 1);
    CHECK(!QFileInfo::exists(root + QStringLiteral("/x.run")));
    CHECK(run(creator, {QStringLiteral("--help")}).output.contains("--packages"));
    // an installer as the template, and another archive format
    const QString second = root + QStringLiteral("/second.run");
    CHECK(run(creator, {QStringLiteral("-c"), project + QStringLiteral("/config/config.xml"), QStringLiteral("-p"),
                        project + QStringLiteral("/packages"), QStringLiteral("-t"), installer, QStringLiteral("--af"),
                        QStringLiteral("zip"), QStringLiteral("-e"),
                        QStringLiteral("com.vendor.broken,com.vendor.picky"), second})
              .exitCode == 0);
    {
        BinaryContent a;
        BinaryContent b;
        QString error;
        CHECK(a.open(installer, &error) && b.open(second, &error));
        CHECK(a.stubSize() == b.stubSize() && a.stubSize() == QFileInfo(base).size());
        CHECK(a.contains(QStringLiteral("config/config.xml")) && a.contains(QStringLiteral("config/logo.png")));
        CHECK(a.contains(QStringLiteral("metadata/Updates.xml")));
        CHECK(a.contains(QStringLiteral("metadata/com.vendor.product/license.txt")));
        const QString suffix = Archive::suffix(Archive::defaultFormat());
        CHECK(a.contains(QStringLiteral("archives/com.vendor.product/1.2.3-1bin.") + suffix));
        CHECK(a.contains(QStringLiteral("archives/com.vendor.product/1.2.3-1content.") + suffix));
        CHECK(b.contains(QStringLiteral("archives/com.vendor.product/1.2.3-1lib.zip")));
        CHECK(b.names(QStringLiteral("archives/com.vendor.broken")).isEmpty());
        const QByteArray updates = a.read(QStringLiteral("metadata/Updates.xml"), &error);
        CHECK(updates.contains("<Name>com.vendor.product.docs</Name>"));
        CHECK(updates.contains("com.vendor.tools-&gt;=2.0"));
        CHECK(updates.contains("<Operation name=\"Mkdir\">"));
    }

    // what the installer says about itself
    CHECK(run(base, {QStringLiteral("search")}).exitCode == 1); // the bare program has no data
    Run search = run(installer, {QStringLiteral("search")});
    CHECK(search.exitCode == 0);
    CHECK(search.output.contains("<package name=\"com.vendor.product\" displayname=\"Product\" version=\"1.2.3-1\"/>"));
    CHECK(search.output.contains("com.vendor.product.docs") && !search.output.contains("com.vendor.tools"));
    CHECK(!run(installer, {QStringLiteral("se"), QStringLiteral("docs$")}).output.contains("com.vendor.search"));
    CHECK(run(installer, {QStringLiteral("list")}).exitCode == 1);
    CHECK(run(installer, {QStringLiteral("--help")}).output.contains("install"));
    CHECK(run(installer, {}).exitCode == 1);
    CHECK(run(installer, {QStringLiteral("update")}).output.contains("repository"));

    // the default installation, asked about and refused, then accepted
    const QString target = root + QStringLiteral("/target one");
    const QStringList install = {QStringLiteral("install"), QStringLiteral("--root"), target};
    Run refused = run(installer, install, "n\n");
    CHECK(refused.exitCode == 1 && refused.output.contains("You may run this test."));
    CHECK(!QFileInfo::exists(target));
    Run noLicense = run(installer, install + QStringList{QStringLiteral("-c")}, "");
    CHECK(noLicense.exitCode == 1 && !QFileInfo::exists(target));
    Run accepted = run(installer, install, "y\ny\n");
    CHECK(accepted.exitCode == 0);
    if (accepted.exitCode != 0)
        std::printf("%s\n", accepted.output.constData());
    CHECK(readFile(target + QStringLiteral("/bin/app")) == "#!/bin/sh\necho app\n");
    CHECK(QFileInfo(target + QStringLiteral("/bin/app")).isExecutable());
    CHECK(QFileInfo(target + QStringLiteral("/lib/libapp.so")).isSymLink());
    CHECK(readFile(target + QStringLiteral("/README.txt")) == "Read me.\n");
    CHECK(readFile(target + QStringLiteral("/Licenses/license.txt")) == "You may run this test.\n");
    CHECK(QFileInfo(target + QStringLiteral("/var/cache")).isDir());
    CHECK(readFile(target + QStringLiteral("/var/info.txt")) == QByteArray("Nt Product 1.2.3 in ") + target.toUtf8());
    CHECK(!QFileInfo::exists(target + QStringLiteral("/doc")));
    CHECK(QFileInfo(target + QStringLiteral("/maintenancetool")).isExecutable());
    CHECK(QFileInfo(target + QStringLiteral("/maintenancetool")).size() == QFileInfo(base).size());
    CHECK(QFileInfo::exists(target + QStringLiteral("/maintenancetool.dat")));
    CHECK(QFileInfo::exists(target + QStringLiteral("/maintenancetool.ini")));
    CHECK(readFile(target + QStringLiteral("/InstallationLog.txt")).contains("Installing component Product"));
    const QByteArray componentsXml = readFile(target + QStringLiteral("/components.xml"));
    CHECK(componentsXml.contains("<ApplicationName>Nt Product</ApplicationName>"));
    CHECK(componentsXml.contains("<Name>com.vendor.product</Name>") &&
          componentsXml.contains("<Version>1.2.3-1</Version>"));
    CHECK(!componentsXml.contains("com.vendor.product.docs"));
    // a second installation into the same place is refused and changes nothing
    const QStringList before = listTree(target);
    Run twice = run(installer, install + QStringList{QStringLiteral("--al"), QStringLiteral("-c")});
    CHECK(twice.exitCode == 1 && twice.output.contains("already"));
    CHECK(listTree(target) == before);

    // the maintenance tool: lists, refuses what it cannot do, removes everything but what the user put there
    const QString tool = target + QStringLiteral("/maintenancetool");
    Run listed = run(tool, {QStringLiteral("list")});
    CHECK(listed.exitCode == 0 && listed.output.contains("<localpackages>"));
    CHECK(listed.output.contains("<package name=\"com.vendor.product\" displayname=\"Product\" version=\"1.2.3-1\"/>"));
    CHECK(run(tool, {QStringLiteral("install"), QStringLiteral("com.vendor.product.docs"), QStringLiteral("-c")})
              .exitCode == 1);
    CHECK(run(tool, {QStringLiteral("remove"), QStringLiteral("com.vendor.product.docs"), QStringLiteral("-c")})
              .exitCode == 1);
    writeFile(target + QStringLiteral("/var/cache/user.dat"), "the user's\n");
    CHECK(run(tool, {QStringLiteral("remove")}, "n\n").exitCode == 1);
    CHECK(QFileInfo::exists(target + QStringLiteral("/bin/app")));
    CHECK(run(tool, {QStringLiteral("remove"), QStringLiteral("--confirm-command")}).exitCode == 0);
    CHECK(listTree(target) ==
          QStringList({QStringLiteral("var"), QStringLiteral("var/cache"), QStringLiteral("var/cache/user.dat")}));

    // chosen components: the dependency with its version, the virtual one, the automatic one; then part of it goes
    const QString chosen = root + QStringLiteral("/nested/deeper/target");
    Run docs = run(installer, {QStringLiteral("in"), QStringLiteral("com.vendor.product.docs"), QStringLiteral("-t"),
                               chosen, QStringLiteral("--al"), QStringLiteral("-c"), QStringLiteral("-v"),
                               QStringLiteral("Extra=set by hand")});
    CHECK(docs.exitCode == 0);
    CHECK(docs.output.contains("Extracting"));
    CHECK(QFileInfo::exists(chosen + QStringLiteral("/doc/index.html")));
    CHECK(QFileInfo::exists(chosen + QStringLiteral("/doc/search.idx")));
    CHECK(QFileInfo::exists(chosen + QStringLiteral("/tools/tool")));
    CHECK(QFileInfo::exists(chosen + QStringLiteral("/bin/app"))); // the component it belongs to
    const QString chosenTool = chosen + QStringLiteral("/maintenancetool");
    Run all = run(chosenTool, {QStringLiteral("li")});
    for (const char *name :
         {"com.vendor.product\"", "com.vendor.product.docs", "com.vendor.tools", "com.vendor.search"})
        CHECK(all.output.contains(name));
    CHECK(!run(chosenTool, {QStringLiteral("li"), QStringLiteral("tools")}).output.contains("com.vendor.search"));
    CHECK(
        run(chosenTool, {QStringLiteral("rm"), QStringLiteral("com.vendor.nothing"), QStringLiteral("-c")}).exitCode ==
        1);
    Run partial =
        run(chosenTool, {QStringLiteral("rm"), QStringLiteral("com.vendor.product.docs"), QStringLiteral("-c")});
    CHECK(partial.exitCode == 0 && partial.output.contains("com.vendor.search"));
    CHECK(!QFileInfo::exists(chosen + QStringLiteral("/doc")));
    CHECK(QFileInfo::exists(chosen + QStringLiteral("/tools/tool")) &&
          QFileInfo::exists(chosen + QStringLiteral("/bin/app")));
    Run rest = run(chosenTool, {QStringLiteral("li")});
    CHECK(rest.output.contains("com.vendor.tools") && !rest.output.contains("docs") && !rest.output.contains("search"));
    {
        // the variables are there again in the maintenance tool
        PackageManagerCore core;
        CHECK(core.load(chosenTool));
        CHECK(core.isMaintainer() && core.isUninstaller() && !core.isInstaller());
        CHECK(core.value(QStringLiteral("Extra")) == QLatin1String("set by hand"));
        CHECK(core.targetDir() == chosen);
        CHECK(core.componentByName(QStringLiteral("com.vendor.product"))->isInstalled());
        CHECK(!core.componentByName(QStringLiteral("com.vendor.product.docs"))->isInstalled());
        core.setPackageManager();
        CHECK(core.isPackageManager());
        // a component that others belong to takes them along; all of it may go, the rest stays an installation
        core.deselectComponent(QStringLiteral("com.vendor.tools"));
        CHECK(core.calculateComponentsToUninstall());
        CHECK(core.componentsToUninstall().size() == 1);
        CHECK(core.runPackageUpdater());
        CHECK(core.status() == PackageManagerCore::Success);
        CHECK(!QFileInfo::exists(chosen + QStringLiteral("/tools")));
        CHECK(QFileInfo::exists(chosen + QStringLiteral("/bin/app")));
    }
    CHECK(run(chosenTool, {QStringLiteral("purge"), QStringLiteral("-c")}).exitCode == 0);
    CHECK(!QFileInfo::exists(chosen));
    CHECK(!QFileInfo::exists(
        root + QStringLiteral("/nested"))); // the empty directories that the installer made above it go too

    // an operation fails: everything is taken back, the directories that were made too
    const QString failed = root + QStringLiteral("/made-for-failure/target");
    Run broken = run(installer, {QStringLiteral("in"), QStringLiteral("com.vendor.broken"), QStringLiteral("-t"),
                                 failed, QStringLiteral("--al"), QStringLiteral("-c")});
    CHECK(broken.exitCode == 1 && broken.output.contains("exit code 9"));
    CHECK(!QFileInfo::exists(root + QStringLiteral("/made-for-failure")));
    // dependencies that cannot be met, names that do not exist
    Run picky = run(installer, {QStringLiteral("in"), QStringLiteral("com.vendor.picky"), QStringLiteral("-t"), failed,
                                QStringLiteral("--al"), QStringLiteral("-c")});
    CHECK(picky.exitCode == 1 && picky.output.contains("3.0") && !QFileInfo::exists(failed));
    CHECK(run(installer, {QStringLiteral("in"), QStringLiteral("com.vendor.nothing"), QStringLiteral("-t"), failed,
                          QStringLiteral("-c")})
              .exitCode == 1);

    // through the classes
    {
        PackageManagerCore core;
        CHECK(core.status() == PackageManagerCore::Unfinished);
        CHECK(!core.runInstaller());
        CHECK(core.load(second));
        CHECK(core.isInstaller() && core.isOfflineOnly() && !core.isMaintainer() && !core.isUpdater());
        CHECK(core.settings().applicationName() == QLatin1String("Nt Product"));
        CHECK(core.value(QStringLiteral("ProductName")) == QLatin1String("Nt Product"));
        CHECK(core.value(QStringLiteral("Publisher")) == QLatin1String("Vendor"));
        CHECK(core.value(QStringLiteral("TargetDir")) == QDir::homePath() + QStringLiteral("/nt-product-test"));
        CHECK(core.value(QStringLiteral("NoSuchKey"), QStringLiteral("fallback")) == QLatin1String("fallback"));
        CHECK(core.containsValue(QStringLiteral("HomeDir")) && core.containsValue(QStringLiteral("Title")));
        CHECK(core.replaceVariables(QStringLiteral("@HomeDir@/x @Nothing@ a@b @ProductVersion@")) ==
              QDir::homePath() + QStringLiteral("/x @Nothing@ a@b 1.2.3"));
        CHECK(core.replaceVariables(QStringList({QStringLiteral("@os@"), QStringLiteral("plain")})).value(1) ==
              QLatin1String("plain"));
        CHECK(core.fileExists(second) && !core.fileExists(root + QStringLiteral("/nothing")));
        CHECK(core.environmentVariable(QStringLiteral("NT_NTINSTALLERBASE")) == base);

        CHECK(core.components().size() == 4);
        CHECK(core.components(PackageManagerCore::Root).size() == 3);
        CHECK(core.components(PackageManagerCore::Descendants).size() == 1);
        CHECK(core.components().first()->name() == QLatin1String("com.vendor.product")); // the highest priority
        Component *product = core.componentByName(QStringLiteral("com.vendor.product"));
        Component *docs2 = core.componentByName(QStringLiteral("com.vendor.product.docs"));
        Component *tools = core.componentByName(QStringLiteral("com.vendor.tools"));
        Component *index = core.componentByName(QStringLiteral("com.vendor.search"));
        CHECK(core.componentByName(QStringLiteral("com.vendor.broken")) == nullptr);
        CHECK(product && docs2 && tools && index);
        CHECK(product->displayName() == QLatin1String("Product") && product->packageManagerCore() == &core);
        CHECK(product->value(QStringLiteral("Version")) == QLatin1String("1.2.3-1"));
        CHECK(product->value(QStringLiteral("Nothing"), QStringLiteral("d")) == QLatin1String("d"));
        CHECK(product->isDefault() && product->isSelected() && !product->isInstalled() &&
              product->installationRequested());
        CHECK(product->isCheckable() && product->isEnabled() && !product->forcedInstallation() &&
              !product->isEssential());
        CHECK(product->childComponents() == QList<Component *>{docs2} && docs2->parentComponent() == product);
        CHECK(product->parentComponent() == nullptr);
        CHECK(!docs2->isSelected() && !docs2->isDefault());
        CHECK(docs2->dependencies() == QStringList{QStringLiteral("com.vendor.tools->=2.0")});
        CHECK(tools->isVirtual() && !tools->isSelected());
        CHECK(index->autoDependencies() == QStringList{QStringLiteral("com.vendor.product.docs")});
        CHECK(index->isAutoDependOn({QStringLiteral("com.vendor.product.docs")}) && !index->isAutoDependOn({}));
        CHECK(product->archives().size() == 3);
        CHECK(product->archives().contains(QStringLiteral("installer://com.vendor.product/1.2.3-1content.zip")));
        CHECK(product->licenses().value(QStringLiteral("Test License")).value(QStringLiteral("content")).toString() ==
              QLatin1String("You may run this test.\n"));
        CHECK(product->variables().contains(QStringLiteral("DisplayName")));

        int valueChanges = 0;
        QObject::connect(product, &Component::valueChanged, [&](const QString &key, const QString &value) {
            if (key == QLatin1String("Description") && value == QLatin1String("changed"))
                ++valueChanges;
        });
        product->setValue(QStringLiteral("Description"), QStringLiteral("changed"));
        product->setValue(QStringLiteral("Description"), QStringLiteral("changed"));
        CHECK(valueChanges == 1);

        // selection and what follows from it
        CHECK(core.calculateComponentsToInstall());
        CHECK(core.orderedComponentsToInstall() == QList<Component *>{product});
        int selections = 0;
        QObject::connect(docs2, &Component::selectedChanged, [&](bool) { ++selections; });
        core.selectComponent(QStringLiteral("com.vendor.product.docs"));
        core.selectComponent(QStringLiteral("com.vendor.nothing"));
        CHECK(selections == 1 && docs2->isSelected());
        CHECK(core.calculateComponentsToInstall());
        const QList<Component *> order = core.orderedComponentsToInstall();
        CHECK(order.size() == 4);
        CHECK(order.indexOf(product) < order.indexOf(docs2) && order.indexOf(tools) < order.indexOf(docs2));
        CHECK(order.indexOf(docs2) < order.indexOf(index));
        core.deselectComponent(QStringLiteral("com.vendor.product"));
        CHECK(!product->isSelected() && !docs2->isSelected());
        CHECK(core.calculateComponentsToInstall() && core.orderedComponentsToInstall().isEmpty());
        CHECK(!core.runInstaller()); // nothing to install
        docs2->setEnabled(false);
        core.selectComponent(QStringLiteral("com.vendor.product.docs"));
        CHECK(!docs2->isSelected());
        docs2->setEnabled(true);
        core.selectComponent(QStringLiteral("com.vendor.product"));
        CHECK(product->isSelected() && docs2->isSelected() && !tools->isSelected());

        // operations: those of the package, one added by hand, one that is to be cleaned up
        product->registerPathForUninstallation(QStringLiteral("@TargetDir@/var"), true);
        CHECK(!product->operationsCreated());
        const QList<Operation *> operations = product->operations();
        CHECK(product->operationsCreated());
        QStringList operationNames;
        for (const Operation *operation : operations)
            operationNames.append(operation->name());
        CHECK(operationNames ==
              QStringList({QStringLiteral("Extract"), QStringLiteral("Extract"), QStringLiteral("Extract"),
                           QStringLiteral("License"), QStringLiteral("Mkdir"), QStringLiteral("AppendFile"),
                           QStringLiteral("NtRemovePathOnUninstall")}));
        CHECK(operations.first()->arguments().value(1) == QLatin1String("@TargetDir@"));
        CHECK(operations.first()->value(QStringLiteral("component")).toString() == product->name());
        CHECK(operations.first()->packageManager() == &core);
        CHECK(product->addOperation(QStringLiteral("Copy"), QStringLiteral("@TargetDir@/README.txt"),
                                    QStringLiteral("@TargetDir@/LIESMICH.txt")));
        CHECK(product->addElevatedOperation(QStringLiteral("Mkdir"),
                                            QStringList{QStringLiteral("@TargetDir@/elevated")}));
        CHECK(product->operations().last()->value(QStringLiteral("admin")).toString() == QLatin1String("true"));
        CHECK(!product->addOperation(QStringLiteral("NoSuchOperation"), QStringLiteral("x")));
        CHECK(product->operations().size() == 9);

        // the path has to be usable
        core.setValue(QStringLiteral("TargetDir"), QStringLiteral("relative/path"));
        CHECK(!core.runInstaller() && core.status() == PackageManagerCore::Failure && !core.error().isEmpty());
        core.setValue(QStringLiteral("TargetDir"), root + QStringLiteral("/umlaut-ä"));
        CHECK(!core.runInstaller() && core.error().contains(QStringLiteral("ASCII")));
        core.setValue(QStringLiteral("TargetDir"), installer); // a file
        CHECK(!core.runInstaller());

        const QString api = root + QStringLiteral("/api//target/");
        int valueSignals = 0;
        QObject::connect(&core, &PackageManagerCore::valueChanged, [&](const QString &key, const QString &) {
            if (key == QLatin1String("TargetDir"))
                ++valueSignals;
        });
        core.setValue(QStringLiteral("TargetDir"), api);
        CHECK(valueSignals == 1 && core.targetDir() == root + QStringLiteral("/api/target"));
        CHECK(core.maintenanceToolName() == root + QStringLiteral("/api/target/maintenancetool"));
        QStringList events;
        QStringList titles;
        QList<int> statuses;
        int detailLines = 0;
        QObject::connect(&core, &PackageManagerCore::installationStarted,
                         [&] { events.append(QStringLiteral("started")); });
        QObject::connect(&core, &PackageManagerCore::installationFinished,
                         [&] { events.append(QStringLiteral("finished")); });
        QObject::connect(&core, &PackageManagerCore::installationInterrupted,
                         [&] { events.append(QStringLiteral("interrupted")); });
        QObject::connect(&core, &PackageManagerCore::titleMessageChanged,
                         [&](const QString &title) { titles.append(title); });
        QObject::connect(&core, &PackageManagerCore::detailTextChanged, [&](const QString &) { ++detailLines; });
        QObject::connect(&core, &PackageManagerCore::statusChanged,
                         [&](PackageManagerCore::Status status) { statuses.append(static_cast<int>(status)); });
        CHECK(core.runInstaller());
        CHECK(core.status() == PackageManagerCore::Success && core.error().isEmpty());
        CHECK(events == QStringList({QStringLiteral("started"), QStringLiteral("finished")}));
        CHECK(titles.size() == 4 && titles.first() == QLatin1String("Installing component Product"));
        CHECK(statuses == QList<int>({PackageManagerCore::Running, PackageManagerCore::Success}));
        CHECK(detailLines > 8);
        CHECK(product->isInstalled() && tools->isInstalled() && !product->installationRequested());
        const QString apiTarget = root + QStringLiteral("/api/target");
        CHECK(readFile(apiTarget + QStringLiteral("/LIESMICH.txt")) == "Read me.\n");
        CHECK(QFileInfo(apiTarget + QStringLiteral("/elevated")).isDir());
        CHECK(QFileInfo::exists(apiTarget + QStringLiteral("/doc/search.idx")));
        CHECK(QFileInfo(apiTarget + QStringLiteral("/lib/libapp.so")).readSymLink() == QLatin1String("libapp.so.1"));
        CHECK(!core.runPackageUpdater() && !core.runUninstaller()); // an installer does neither
    }
    {
        const QString apiTarget = root + QStringLiteral("/api/target");
        writeFile(apiTarget + QStringLiteral("/var/cache/user.dat"), "wiped with var\n");
        writeFile(apiTarget + QStringLiteral("/doc/notes.txt"), "the user's\n");
        PackageManagerCore core;
        CHECK(core.load(apiTarget + QStringLiteral("/maintenancetool")));
        QStringList events;
        QObject::connect(&core, &PackageManagerCore::uninstallationStarted,
                         [&] { events.append(QStringLiteral("started")); });
        QObject::connect(&core, &PackageManagerCore::uninstallationFinished,
                         [&] { events.append(QStringLiteral("finished")); });
        CHECK(!core.runInstaller()); // a maintenance tool does not install
        CHECK(core.runUninstaller());
        CHECK(events == QStringList({QStringLiteral("started"), QStringLiteral("finished")}));
        CHECK(core.status() == PackageManagerCore::Success);
        // the registered path went with what was in it; the user's file elsewhere keeps the directory
        CHECK(listTree(apiTarget) == QStringList({QStringLiteral("doc"), QStringLiteral("doc/notes.txt")}));
        QFile::remove(apiTarget + QStringLiteral("/doc/notes.txt"));
    }

    // the functions for the command line, without questions
    {
        PackageManagerCore core;
        CHECK(core.load(second));
        CHECK(!core.autoAcceptLicenses());
        core.setAutoAcceptLicenses();
        core.setAutoConfirmCommand();
        CHECK(core.autoAcceptLicenses());
        core.setValue(QStringLiteral("TargetDir"), root + QStringLiteral("/silent"));
        CHECK(core.installSelectedComponentsSilently({QStringLiteral("com.vendor.nothing")}) ==
              PackageManagerCore::NoPackagesFound);
        CHECK(core.installSelectedComponentsSilently({QStringLiteral("com.vendor.tools")}) ==
              PackageManagerCore::Success);
        CHECK(listTree(root + QStringLiteral("/silent")).contains(QStringLiteral("tools/tool")));
        CHECK(!QFileInfo::exists(root + QStringLiteral("/silent/bin")));
        CHECK(core.uninstallComponentsSilently({QStringLiteral("com.vendor.tools")}) == PackageManagerCore::Failure);
        CHECK(core.removeInstallationSilently() == PackageManagerCore::Failure);
        PackageManagerCore maintainer;
        CHECK(maintainer.load(root + QStringLiteral("/silent/maintenancetool")));
        maintainer.setAutoConfirmCommand();
        CHECK(maintainer.installDefaultComponentsSilently() == PackageManagerCore::Failure);
        CHECK(maintainer.uninstallComponentsSilently({}) == PackageManagerCore::Failure);
        CHECK(maintainer.removeInstallationSilently() == PackageManagerCore::Success);
        CHECK(!QFileInfo::exists(root + QStringLiteral("/silent")));
    }
}

} // namespace

int main(int argc, char **argv) {
    const QCoreApplication app(argc, argv);
    const QString creator = qEnvironmentVariable("NT_NTBINARYCREATOR");
    const QString base = qEnvironmentVariable("NT_NTINSTALLERBASE");
    const QTemporaryDir temporary;
    if (!temporary.isValid()) {
        std::printf("FAIL cannot make a temporary directory\n");
        return 1;
    }
    const QString root = QDir(temporary.path()).canonicalPath();

    testArchives(root);
    testBinaryContent(root);
    testSettings(root);
    testVersions();
    testOperations(root);
    if (creator.isEmpty() || base.isEmpty()) {
        std::printf("FAIL NT_NTBINARYCREATOR and NT_NTINSTALLERBASE are not set\n");
        ++g_failures;
    } else {
        testInstallations(root, creator, base);
    }

    if (g_failures == 0)
        std::printf("installer tests: PASS\n");
    else
        std::printf("installer tests: %d FAILED\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
