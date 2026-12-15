// MIT License - see LICENSE
//
// ntlconvert: converts and filters translation files, as Qt's lconvert does, with the same command line:
//
//   ntlconvert [options] <infile> [<infile>...]
//
// It reads and writes the formats lconvert does (TS, PO, POT, XLIFF 1.2, QPH and QM), merges several inputs (a later
// file's message replaces an earlier one's in place; the header comes from the first file) and has lconvert's
// filters. As lconvert does, it drops duplicate messages from each input, fits the plural forms to the language, and
// keeps the way the first input gives locations unless -locations says otherwise. What it was seen to do is listed in
// the status of milestone 5 in doc/internal/linguist-plan.md.

#include "translator.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qfile.h>
#include <QtCore/qregularexpression.h>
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
                       "The following file formats are supported:\n\n"
                       "    pot   - GNU Gettext localization template files\n"
                       "    ts    - Qt translation sources\n"
                       "    qph   - Qt Linguist 'Phrase Book'\n"
                       "    xlf   - XLIFF localization files\n"
                       "    qm    - Compiled Qt translations\n"
                       "    po    - GNU Gettext localization files\n\n"
                       "If multiple input files are specified, they are merged with\n"
                       "translations from later files taking precedence.\n\n"
                       "Options:\n"
                       "    -h\n"
                       "    -help  Display this information and exit.\n\n"
                       "    -i <infile>\n"
                       "    -input-file <infile>\n"
                       "           Specify input file. Use if <infile> might start with a dash.\n"
                       "           This option can be used several times to merge inputs.\n"
                       "           May be '-' (standard input) for use in a pipe.\n\n"
                       "    -if <informat>\n"
                       "    -input-format <format>\n"
                       "           Specify input format for subsequent <infile>s.\n"
                       "           The format is auto-detected from the file name and defaults to 'ts'.\n\n"
                       "    -of <outformat>\n"
                       "    -output-format <outformat>\n"
                       "           Specify output format. See -if.\n\n"
                       "    -o <outfile>\n"
                       "    -output-file <outfile>\n"
                       "           Specify output file. Default is '-' (standard output).\n\n"
                       "    -drop-tags <regexp>\n"
                       "           Drop named extra tags when writing TS or XLIFF files.\n"
                       "           May be specified repeatedly.\n\n"
                       "    -drop-translations\n"
                       "           Drop existing translations and reset the status to 'unfinished'.\n"
                       "           Note: this implies --no-obsolete.\n\n"
                       "    -source-language <language>[_<region>]\n"
                       "           Specify/override the language of the source strings.\n\n"
                       "    -target-language <language>[_<region>]\n"
                       "           Specify/override the language of the translation.\n\n"
                       "    -no-obsolete\n"
                       "           Drop obsolete messages.\n\n"
                       "    -no-finished\n"
                       "           Drop finished messages.\n\n"
                       "    -no-untranslated\n"
                       "           Drop untranslated messages.\n\n"
                       "    -sort-contexts\n"
                       "           Sort contexts in output TS file alphabetically.\n\n"
                       "    -sort-messages\n"
                       "           Sort messages in a context alphabetically in TS files.\n\n"
                       "    -locations {absolute|relative|none}\n"
                       "           Override how source code references are saved in TS files.\n"
                       "           Default is absolute.\n\n"
                       "    -no-ui-lines\n"
                       "           Drop line numbers from references to UI files.\n\n"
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

const QStringList kFormats{QStringLiteral("ts"),  QStringLiteral("po"),  QStringLiteral("pot"),
                           QStringLiteral("xlf"), QStringLiteral("qph"), QStringLiteral("qm")};

// The format of a file: the one given with -if or -of, or else its suffix if that is a format, or else TS.
QString formatOf(const QString &fileName, const QString &given) {
    if (!given.isEmpty())
        return given;
    const qsizetype slash = fileName.lastIndexOf(QLatin1Char('/'));
    const qsizetype dot = fileName.lastIndexOf(QLatin1Char('.'));
    const QString suffix = dot > slash ? fileName.mid(dot + 1) : QString();
    return kFormats.contains(suffix) ? suffix : QStringLiteral("ts");
}

// Reads one input into *t and drops its duplicate messages, with lconvert's warnings. Returns 0, or the exit code.
int readInput(const QString &input, const QString &format, bool verbose, Translator *t) {
    QFile in;
    const bool opened = input == QLatin1String("-") ? in.open(stdin, QIODevice::ReadOnly)
                                                    : (in.setFileName(input), in.open(QIODevice::ReadOnly));
    if (!opened) {
        err(QStringLiteral("Cannot open %1: %2\n").arg(input, in.errorString()));
        return 2;
    }
    QString error;
    const QByteArray data = in.readAll();
    bool read = false;
    if (format == QLatin1String("ts"))
        read = readTs(data, t, &error);
    else if (format == QLatin1String("xlf"))
        read = readXliff(data, t, &error);
    else if (format == QLatin1String("qph"))
        read = readQph(data, t, &error);
    else if (format == QLatin1String("qm"))
        read = readQm(data, t, &error);
    else
        read = readPo(data, input == QLatin1String("-") ? QString() : input, t, &error);
    if (!read) {
        if (!error.isEmpty())
            err(error + QLatin1Char('\n'));
        return 2;
    }
    const QStringList duplicates = dropDuplicates(t);
    if (!duplicates.isEmpty()) {
        if (verbose)
            err(QStringLiteral("Warning: dropping duplicate messages in '%1':\n\n%2\n")
                    .arg(input, duplicates.join(QLatin1Char('\n'))));
        else
            err(QStringLiteral("Warning: dropping duplicate messages in '%1'\n(try -verbose for more info).\n")
                    .arg(input));
    }
    return 0;
}

// The key a message is found by when merging: its text (context, source text and disambiguation, which an empty source
// text does not have), as dropDuplicates() matches them.
QString textKey(const Message &m) {
    return m.context + QChar(0) + m.sourceText + QChar(0) + (m.sourceText.isEmpty() ? QString() : m.comment);
}

// Merges the messages of `later` into *into: one that is already there (the same id, or the same text when one of the
// two has no id) is replaced where it is; the others are added at the end. The header of *into stays.
void merge(Translator *into, const Translator &later) {
    QHash<QString, qsizetype> ids;
    QHash<QString, QList<qsizetype>> texts;
    const auto index = [&](qsizetype i) {
        const Message &m = into->messages.at(i);
        if (!m.id.isEmpty())
            ids.insert(m.id, i);
        texts[textKey(m)].append(i);
    };
    for (qsizetype i = 0; i < into->messages.size(); ++i)
        index(i);
    for (const Message &m : later.messages) {
        qsizetype found = -1;
        if (!m.id.isEmpty())
            found = ids.value(m.id, -1);
        if (found < 0) {
            for (const qsizetype candidate : texts.value(textKey(m))) {
                if (m.id.isEmpty() || into->messages.at(candidate).id.isEmpty()) {
                    found = candidate;
                    break;
                }
            }
        }
        if (found >= 0) {
            into->messages[found] = m;
            if (!m.id.isEmpty())
                ids.insert(m.id, found);
        } else {
            into->messages.append(m);
            index(into->messages.size() - 1);
        }
    }
}

// True for a file that Qt Designer writes: its line numbers change whenever the form is saved.
bool isUiFile(const QString &fileName) {
    return fileName.endsWith(QLatin1String(".ui")) || fileName.endsWith(QLatin1String(".jui"));
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QStringList args = QCoreApplication::arguments().mid(1);
    QStringList inputs, inputFormats;
    QString inputFormat, outputFormat;
    QString outputFile = QStringLiteral("-");
    QString targetLanguage, sourceLanguage;
    QList<QRegularExpression> dropTags;
    TsOptions ts;
    bool locationsGiven = false, pluralOnly = false, verbose = false, noObsolete = false, noFinished = false,
         noUntranslated = false, dropTranslations = false, noUiLines = false;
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
            if (!value(&file))
                return usage(), 1;
            inputs.append(file);
            inputFormats.append(inputFormat);
        } else if (a == QLatin1String("-o") || a == QLatin1String("-output-file")) {
            if (!value(&outputFile))
                return usage(), 1;
        } else if (a == QLatin1String("-if") || a == QLatin1String("-input-format")) {
            if (!value(&inputFormat))
                return usage(), 1;
        } else if (a == QLatin1String("-of") || a == QLatin1String("-output-format")) {
            if (!value(&outputFormat))
                return usage(), 1;
        } else if (a == QLatin1String("-target-language")) {
            if (!value(&targetLanguage))
                return usage(), 1;
        } else if (a == QLatin1String("-source-language")) {
            if (!value(&sourceLanguage))
                return usage(), 1;
        } else if (a == QLatin1String("-drop-tags")) {
            QString pattern;
            if (!value(&pattern))
                return usage(), 1;
            // The whole tag name must match. A pattern that does not compile is left out, with a warning.
            QRegularExpression re(QRegularExpression::anchoredPattern(pattern));
            if (re.isValid())
                dropTags.append(re);
            else
                err(QStringLiteral("ntlconvert: ignoring the -drop-tags pattern '%1': %2\n")
                        .arg(pattern, re.errorString()));
        } else if (a == QLatin1String("-pluralonly")) {
            pluralOnly = true;
        } else if (a == QLatin1String("-verbose")) {
            verbose = true;
        } else if (a == QLatin1String("-no-obsolete")) {
            noObsolete = true;
        } else if (a == QLatin1String("-no-finished")) {
            noFinished = true;
        } else if (a == QLatin1String("-no-untranslated")) {
            noUntranslated = true;
        } else if (a == QLatin1String("-drop-translations")) {
            dropTranslations = true;
        } else if (a == QLatin1String("-no-ui-lines")) {
            noUiLines = true;
        } else if (a == QLatin1String("-sort-contexts")) {
            ts.sortContexts = true;
        } else if (a == QLatin1String("-sort-messages")) {
            ts.sortMessages = true;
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
            usage();
            return 1;
        } else {
            inputs.append(args.at(i));
            inputFormats.append(inputFormat);
        }
    }
    if (inputs.isEmpty()) {
        usage();
        return 1;
    }
    // As lconvert does, a file named "-" in a message is left out.
    const auto shown = [](const QString &file) { return file == QLatin1String("-") ? QString() : file; };
    for (qsizetype i = 0; i < inputs.size(); ++i) {
        const QString format = formatOf(inputs.at(i), inputFormats.at(i));
        if (!kFormats.contains(format)) {
            err(QStringLiteral("Unknown format %1 for file %2\n").arg(format, shown(inputs.at(i))));
            return 2;
        }
    }
    outputFormat = formatOf(outputFile, outputFormat);
    if (!kFormats.contains(outputFormat)) {
        // lconvert has created the file, empty, by then.
        if (outputFile != QLatin1String("-")) {
            QFile empty(outputFile);
            if (empty.open(QIODevice::WriteOnly | QIODevice::Truncate))
                empty.close();
        }
        err(QStringLiteral("Unknown format %1 for file %2\n").arg(outputFormat, shown(outputFile)));
        return 3;
    }

    Translator t;
    for (qsizetype i = 0; i < inputs.size(); ++i) {
        Translator next;
        if (const int code =
                readInput(inputs.at(i), formatOf(inputs.at(i), inputFormats.at(i)), verbose, i == 0 ? &t : &next))
            return code;
        if (i > 0)
            merge(&t, next);
    }
    if (!targetLanguage.isEmpty())
        t.language = targetLanguage;
    if (!sourceLanguage.isEmpty())
        t.sourceLanguage = sourceLanguage;

    // The filters, before the plural forms are fitted: a message they drop is not counted as cut.
    const auto dropped = [&](const QString &name) {
        for (const QRegularExpression &re : dropTags) {
            if (re.match(name).hasMatch())
                return true;
        }
        return false;
    };
    if (!dropTags.isEmpty()) {
        t.extras.removeIf([&](const auto &extra) { return dropped(extra.first); });
        for (Message &m : t.messages)
            m.extras.removeIf([&](const auto &extra) { return dropped(extra.first); });
    }
    t.messages.removeIf([&](const Message &m) {
        const bool old = m.type == Message::Type::Obsolete || m.type == Message::Type::Vanished;
        return ((noObsolete || dropTranslations) && old) || (noFinished && m.type == Message::Type::Finished) ||
               (noUntranslated && m.isTranslationEmpty());
    });
    for (Message &m : t.messages) {
        if (dropTranslations) {
            m.translations.clear();
            m.type = Message::Type::Unfinished;
        }
        if (noUiLines) {
            for (Location &l : m.locations) {
                if (isUiFile(l.fileName))
                    l.line = -1;
            }
        }
    }

    // Every plural message gets as many forms as the language has (one if it has none): extra ones are cut, with a
    // warning, missing ones added empty. A message that is not plural has one.
    const qsizetype forms = numerusFormCount(t.language);
    bool cut = false;
    for (Message &m : t.messages) {
        const qsizetype want = m.plural ? forms : 1;
        if (m.translations.size() > want) {
            if (m.plural)
                cut = true;
            m.translations.resize(want);
        }
        while (m.translations.size() < want)
            m.translations.append(QString());
    }
    if (cut)
        err(QStringLiteral("Removed plural forms as the target language has less forms.\n"
                           "If this sounds wrong, possibly the target language is not set or recognized.\n"));
    if (pluralOnly)
        t.messages.removeIf([](const Message &m) { return !m.plural; });
    if (!locationsGiven)
        ts.locations = t.locations == LocationMode::Relative ? LocationMode::Relative : LocationMode::Absolute;

    QByteArray data;
    if (outputFormat == QLatin1String("ts")) {
        data = writeTs(t, ts);
    } else {
        // Only a TS file has relative locations or none: the others always have their lines.
        if (ts.locations == LocationMode::Relative)
            err(QStringLiteral("Warning: relative locations are not supported for non TS files. File %1 will be "
                               "generated with the default location type.\n")
                    .arg(shown(outputFile)));
        if (outputFormat == QLatin1String("qm")) {
            QmStats stats;
            data = writeQm(t, QmOptions(), &stats); // as lrelease without options, and silently
        } else if (outputFormat == QLatin1String("xlf")) {
            data = writeXliff(t);
        } else if (outputFormat == QLatin1String("qph")) {
            data = writeQph(t);
        } else {
            data = writePo(t, outputFormat == QLatin1String("pot"));
        }
    }
    if (outputFile == QLatin1String("-")) {
        QFile stdOut;
        if (!stdOut.open(stdout, QIODevice::WriteOnly) || stdOut.write(data) != data.size()) {
            err(QStringLiteral("Cannot create %1: %2\n").arg(outputFile, stdOut.errorString()));
            return 3;
        }
        return 0;
    }
    QSaveFile f(outputFile);
    f.setDirectWriteFallback(true); // for a file whose directory takes no new files, such as /dev/null
    if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
        err(QStringLiteral("Cannot create %1: %2\n").arg(outputFile, f.errorString()));
        return 3;
    }
    return 0;
}
