// MIT License - see LICENSE
//
// ntarchivegen: packs files and directories into an archive that Nt Installer reads, as archivegen of the Qt
// Installer Framework does. The format is taken from --format, else from the name of the archive.
#include "archive_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qstringlist.h>

#include <cstdio>

using QInstaller::Archive;

namespace {
void out(FILE *stream, const QString &text) { std::fputs((text + QLatin1Char('\n')).toUtf8().constData(), stream); }
} // namespace

int main(int argc, char **argv) {
    const QCoreApplication app(argc, argv);
    const QStringList arguments = QCoreApplication::arguments();
    QString formatName;
    int level = -1;
    QStringList positional;
    for (qsizetype i = 1; i < arguments.size(); ++i) {
        const QString &a = arguments.at(i);
        if (a == QLatin1String("-h") || a == QLatin1String("--help")) {
            out(stdout, QStringLiteral("Usage: ntarchivegen [options] <archive> <file or directory> ...\n\n"
                                       "Options:\n"
                                       "  -f, --format <format>       ") +
                            Archive::supportedFormats().join(QStringLiteral(", ")) +
                            QStringLiteral(" (default: by the name of the archive)\n"
                                           "  -c, --compression <level>   0 to 9 (default: that of the format)\n"
                                           "  -h, --help                  Print this help."));
            return 0;
        }
        if (a == QLatin1String("-f") || a == QLatin1String("--format") || a == QLatin1String("-c") ||
            a == QLatin1String("--compression")) {
            if (++i >= arguments.size()) {
                out(stderr, a + QStringLiteral(" needs a value."));
                return 1;
            }
            if (a == QLatin1String("-f") || a == QLatin1String("--format"))
                formatName = arguments.at(i);
            else
                level = arguments.at(i).toInt();
        } else if (a.startsWith(QLatin1Char('-'))) {
            out(stderr, QStringLiteral("Unknown option ") + a);
            return 1;
        } else {
            positional.append(a);
        }
    }
    if (positional.size() < 2) {
        out(stderr, QStringLiteral("Usage: ntarchivegen [options] <archive> <file or directory> ..."));
        return 1;
    }
    const QString archive = positional.takeFirst();
    Archive::Format format =
        formatName.isEmpty() ? Archive::formatFromFileName(archive) : Archive::formatFromString(formatName);
    if (format == Archive::Unknown && formatName.isEmpty())
        format = Archive::defaultFormat();
    QString error;
    if (!Archive::create(archive, positional, format, level, &error)) {
        out(stderr, error);
        return 1;
    }
    return 0;
}
