// MIT License - see LICENSE
//
// ntlconvert: converts and filters translation files, as Qt's lconvert does, with the same command line:
//
//   ntlconvert [options] <infile> [<infile>...]
//
// This first version reads and writes TS files, one input at a time, with -pluralonly, -locations and -verbose: what the
// CMake commands of NtLinguist.cmake need. As lconvert does, it drops duplicate messages, fits the plural forms to the
// language, and keeps the way the input gives locations unless -locations says otherwise. The other formats and filters come with milestone 5 of
// doc/internal/linguist-plan.md; until then they are refused with a message instead of being ignored.

#include "translator.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qfile.h>
#include <QtCore/qsavefile.h>

#include <cstdio>

using namespace NtLinguist;

namespace {

void out(const QString &text) {
    std::fputs(text.toLocal8Bit().constData(), stdout);
    std::fflush(stdout);
}

void err(const QString &text) {
    std::fputs(text.toLocal8Bit().constData(), stderr);
    std::fflush(stderr);
}

void usage() {
    out(QStringLiteral("\n"
                       "Usage:\n"
                       "    ntlconvert [options] <infile> [<infile>...]\n\n"
                       "ntlconvert is part of Nt's Linguist tool chain. It can be used as a\n"
                       "stand-alone tool to convert and filter translation data files, as Qt's lconvert does.\n"
                       "This version reads and writes TS files (Qt translation sources) only.\n\n"
                       "Options:\n"
                       "    -h\n"
                       "    -help  Display this information and exit.\n\n"
                       "    -i <infile>\n"
                       "    -input-file <infile>\n"
                       "           Specify input file. Use if <infile> might start with a dash.\n"
                       "           May be '-' (standard input) for use in a pipe.\n\n"
                       "    -o <outfile>\n"
                       "    -output-file <outfile>\n"
                       "           Specify output file. Default is '-' (standard output).\n\n"
                       "    -locations {absolute|relative|none}\n"
                       "           Override how source code references are saved in TS files.\n"
                       "           Default is absolute.\n\n"
                       "    -pluralonly\n"
                       "           Drop non-plural form messages.\n\n"
                       "    -verbose\n"
                       "           be a bit more verbose\n\n"
                       "Long options can be specified with only one leading dash, too.\n\n"
                       "Return value:\n"
                       "    0 on success\n"
                       "    1 on command line parse failures\n"
                       "    2 on read failures\n"
                       "    3 on write failures\n"));
}

// A file name ending in ".ts" or without a suffix is a TS file; the other formats are not read yet.
bool isTs(const QString &fileName) {
    if (fileName == QLatin1String("-"))
        return true;
    const qsizetype slash = fileName.lastIndexOf(QLatin1Char('/'));
    const qsizetype dot = fileName.lastIndexOf(QLatin1Char('.'));
    return dot <= slash || fileName.mid(dot + 1).compare(QLatin1String("ts"), Qt::CaseInsensitive) == 0;
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QStringList args = QCoreApplication::arguments().mid(1);
    QStringList inputs;
    QString outputFile = QStringLiteral("-");
    TsOptions ts;
    bool locationsGiven = false;
    bool pluralOnly = false;
    bool verbose = false;
    for (qsizetype i = 0; i < args.size(); ++i) {
        QString a = args.at(i);
        if (a.startsWith(QLatin1String("--")))
            a.remove(0, 1);
        const auto value = [&](QString *into) {
            if (++i >= args.size())
                return false;
            *into = args.at(i);
            return true;
        };
        if (a == QLatin1String("-h") || a == QLatin1String("-help")) {
            usage();
            return 0;
        } else if (a == QLatin1String("-version")) {
            out(QStringLiteral("ntlconvert version %1\n").arg(QLatin1String(NT_VERSION_STRING)));
            return 0;
        } else if (a == QLatin1String("-i") || a == QLatin1String("-input-file")) {
            QString file;
            if (!value(&file)) {
                usage();
                return 1;
            }
            inputs.append(file);
        } else if (a == QLatin1String("-o") || a == QLatin1String("-output-file")) {
            if (!value(&outputFile)) {
                usage();
                return 1;
            }
        } else if (a == QLatin1String("-pluralonly")) {
            pluralOnly = true;
        } else if (a == QLatin1String("-verbose")) {
            verbose = true;
        } else if (a == QLatin1String("-locations")) {
            QString mode;
            if (!value(&mode))
                return usage(), 1;
            if (mode == QLatin1String("absolute"))
                ts.locations = LocationMode::Absolute;
            else if (mode == QLatin1String("relative"))
                ts.locations = LocationMode::Relative;
            else if (mode == QLatin1String("none"))
                ts.locations = LocationMode::None;
            else
                return usage(), 1;
            locationsGiven = true;
        } else if (a.startsWith(QLatin1Char('-')) && a != QLatin1String("-")) {
            if (a == QLatin1String("-if") || a == QLatin1String("-input-format") || a == QLatin1String("-of") ||
                a == QLatin1String("-output-format") || a == QLatin1String("-drop-tags") ||
                a == QLatin1String("-drop-translations") || a == QLatin1String("-source-language") ||
                a == QLatin1String("-target-language") || a == QLatin1String("-no-obsolete") ||
                a == QLatin1String("-no-finished") || a == QLatin1String("-no-untranslated") ||
                a == QLatin1String("-sort-contexts") || a == QLatin1String("-sort-messages") ||
                a == QLatin1String("-no-ui-lines")) {
                err(QStringLiteral("ntlconvert: %1 is not supported yet\n").arg(args.at(i)));
                return 1;
            }
            usage();
            return 1;
        } else {
            inputs.append(args.at(i));
        }
    }
    if (inputs.isEmpty()) {
        usage();
        return 1;
    }
    if (inputs.size() > 1) {
        err(QStringLiteral("ntlconvert: merging several input files is not supported yet\n"));
        return 1;
    }
    for (const QString &file : {inputs.constFirst(), outputFile}) {
        if (!isTs(file)) {
            err(QStringLiteral("ntlconvert: only TS files are supported yet: %1\n").arg(file));
            return 1;
        }
    }

    QFile in;
    const QString &input = inputs.constFirst();
    const bool opened = input == QLatin1String("-") ? in.open(stdin, QIODevice::ReadOnly)
                                                    : (in.setFileName(input), in.open(QIODevice::ReadOnly));
    if (!opened) {
        err(QStringLiteral("Cannot open %1: %2\n").arg(input, in.errorString()));
        return 2;
    }
    Translator t;
    QString error;
    if (!readTs(in.readAll(), &t, &error)) {
        err(error + QLatin1Char('\n'));
        return 2;
    }
    const QStringList duplicates = dropDuplicates(&t);
    if (!duplicates.isEmpty()) {
        if (verbose)
            err(QStringLiteral("Warning: dropping duplicate messages in '%1':\n\n%2\n")
                    .arg(input, duplicates.join(QLatin1Char('\n'))));
        else
            err(QStringLiteral("Warning: dropping duplicate messages in '%1'\n(try -verbose for more info).\n")
                    .arg(input));
    }
    // Every plural message gets as many forms as the language has (one if it has none): extra ones are cut, with a
    // warning, missing ones added empty.
    const qsizetype forms = numerusFormCount(t.language);
    bool cut = false;
    for (Message &m : t.messages) {
        if (!m.plural)
            continue;
        if (m.translations.size() > forms) {
            m.translations.resize(forms);
            cut = true;
        }
        while (m.translations.size() < forms)
            m.translations.append(QString());
    }
    if (cut)
        err(QStringLiteral("Removed plural forms as the target language has less forms.\n"
                           "If this sounds wrong, possibly the target language is not set or recognized.\n"));
    if (pluralOnly)
        t.messages.removeIf([](const Message &m) { return !m.plural; });
    if (!locationsGiven)
        ts.locations = t.locations == LocationMode::Relative ? LocationMode::Relative : LocationMode::Absolute;

    const QByteArray data = writeTs(t, ts);
    if (outputFile == QLatin1String("-")) {
        QFile stdOut;
        if (!stdOut.open(stdout, QIODevice::WriteOnly) || stdOut.write(data) != data.size()) {
            err(QStringLiteral("Cannot create %1: %2\n").arg(outputFile, stdOut.errorString()));
            return 3;
        }
        return 0;
    }
    QSaveFile f(outputFile);
    if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
        err(QStringLiteral("Cannot create %1: %2\n").arg(outputFile, f.errorString()));
        return 3;
    }
    return 0;
}
