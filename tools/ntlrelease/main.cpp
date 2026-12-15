// MIT License - see LICENSE
//
// ntlrelease: turns the translations of TS files into the .qm files that QTranslator loads, as Qt's lrelease does,
// with the same command line:
//
//   ntlrelease [options] ts-files [-qm qm-file]
//   ntlrelease [options] -project project-file
//
// Without -qm each TS file gives a .qm file of the same name beside it; with -qm all of them go into one. The output
// is byte for byte what lrelease writes for the same input and options.

#include "translator.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qjsonarray.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>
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
    out(QStringLiteral(
        "Usage:\n"
        "    ntlrelease [options] -project project-file\n"
        "    ntlrelease [options] ts-files [-qm qm-file]\n\n"
        "ntlrelease is part of Nt's Linguist tool chain. It converts XML-based translations files in the TS\n"
        "format into the 'compiled' QM format used by QTranslator objects, as Qt's lrelease does.\n\n"
        "Options:\n"
        "    -help  Display this information and exit\n"
        "    -idbased\n"
        "           Deprecated, as in lrelease: messages with an id and no context are always id-based.\n"
        "    -compress\n"
        "           Compress the QM files\n"
        "    -nounfinished\n"
        "           Do not include unfinished translations\n"
        "    -fail-on-unfinished\n"
        "            Generate an error if unfinished translations are found\n"
        "    -removeidentical\n"
        "           If the translated text is the same as\n"
        "           the source text, do not include the message\n"
        "    -markuntranslated <prefix>\n"
        "           If a message has no real translation, use the source text\n"
        "           prefixed with the given string instead\n"
        "    -project <filename>\n"
        "           Name of a file containing the project's description in JSON format.\n"
        "    -silent\n"
        "           Do not explain what is being done\n"
        "    -verbose\n"
        "           Explain what is being done (default)\n"
        "    -version\n"
        "           Display the version of ntlrelease and exit\n"));
}

// The TS files of a project description: "translations" of each project and of its "subProjects".
void projectTranslations(const QJsonArray &projects, const QString &baseDir, QStringList *files) {
    for (const QJsonValue &v : projects) {
        const QJsonObject p = v.toObject();
        QString dir = baseDir;
        const QString projectFile = p.value(QStringLiteral("projectFile")).toString();
        if (!projectFile.isEmpty())
            dir = QFileInfo(QDir(baseDir), projectFile).absolutePath();
        for (const QJsonValue &t : p.value(QStringLiteral("translations")).toArray())
            files->append(QFileInfo(QDir(dir), t.toString()).filePath());
        projectTranslations(p.value(QStringLiteral("subProjects")).toArray(), dir, files);
    }
}

bool readFile(const QString &path, Translator *t) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        err(QStringLiteral("ntlrelease error: Cannot open %1: %2\n").arg(path, f.errorString()));
        return false;
    }
    QString error;
    if (!readTs(f.readAll(), t, &error)) {
        err(QStringLiteral("ntlrelease error: %1: %2\n").arg(path, error));
        return false;
    }
    return true;
}

void merge(Translator *into, const Translator &from) {
    if (into->language.isEmpty())
        into->language = from.language;
    if (into->sourceLanguage.isEmpty())
        into->sourceLanguage = from.sourceLanguage;
    for (const QString &d : from.dependencies)
        if (!into->dependencies.contains(d))
            into->dependencies.append(d);
    into->messages += from.messages;
}

struct Options {
    QmOptions qm;
    bool verbose = true;
    bool failOnUnfinished = false;
};

bool release(Translator t, const QString &qmFile, const Options &o) {
    const QStringList duplicates = dropDuplicates(&t);
    if (!duplicates.isEmpty()) {
        if (o.verbose)
            err(QStringLiteral("Warning: dropping duplicate messages in '%1':\n\n%2\n")
                    .arg(qmFile, duplicates.join(QLatin1Char('\n'))));
        else
            err(QStringLiteral("Warning: dropping duplicate messages in '%1'\n(try -verbose for more info).\n")
                    .arg(qmFile));
    }
    if (o.verbose)
        out(QStringLiteral("Updating '%1'...\n").arg(qmFile));
    if (o.verbose && o.qm.removeIdentical)
        out(QStringLiteral("Removing translations equal to source text in '%1'...\n").arg(qmFile));
    QmStats stats;
    const QByteArray data = writeQm(t, o.qm, &stats);
    if (stats.tooManyContexts)
        err(QStringLiteral("Releaser::squeeze: Too many contexts\n"));
    if (stats.removedPluralForms)
        out(QStringLiteral("Removed plural forms as the target language has less forms.\n"
                           "If this sounds wrong, possibly the target language is not set or recognized.\n"));
    if (stats.droppedComments > 0)
        out(QStringLiteral("Excess context/disambiguation dropped from %1 message(s).\n").arg(stats.droppedComments));
    if (o.verbose) {
        out(QStringLiteral("    Generated %1 translation(s) (%2 finished and %3 unfinished)\n")
                .arg(stats.finished + stats.unfinished)
                .arg(stats.finished)
                .arg(stats.unfinished));
        if (stats.untranslated > 0)
            out(QStringLiteral("    Ignored %1 untranslated source text(s)\n").arg(stats.untranslated));
    }
    if (o.failOnUnfinished && stats.unfinished + stats.untranslated > 0) {
        err(QStringLiteral("ntlrelease error: cannot save '%1': %2 unfinished translation(s) found\n")
                .arg(qmFile)
                .arg(stats.unfinished + stats.untranslated));
        return false;
    }
    QSaveFile f(qmFile);
    if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
        err(QStringLiteral("ntlrelease error: cannot create '%1': %2\n").arg(qmFile, f.errorString()));
        return false;
    }
    return true;
}

// The .qm file beside a TS file: the same name with the last suffix replaced.
QString qmFileFor(const QString &ts) {
    const QFileInfo info(ts);
    const QString suffix = info.suffix();
    QString base = ts;
    if (!suffix.isEmpty())
        base.chop(suffix.size() + 1);
    return base + QStringLiteral(".qm");
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const QStringList args = QCoreApplication::arguments().mid(1);
    Options o;
    QStringList inputs;
    QString outputFile, projectFile;
    for (qsizetype i = 0; i < args.size(); ++i) {
        const QString &a = args.at(i);
        if (a == QLatin1String("-help") || a == QLatin1String("--help") || a == QLatin1String("-h")) {
            usage();
            return 0;
        } else if (a == QLatin1String("-version") || a == QLatin1String("--version")) {
            out(QStringLiteral("ntlrelease version %1\n").arg(QLatin1String(NT_VERSION_STRING)));
            return 0;
        } else if (a == QLatin1String("-idbased")) {
            err(QStringLiteral("The flag -idbased is deprecated and not required anymore. "
                               "It will be removed in a future version\n"));
        } else if (a == QLatin1String("-compress")) {
            o.qm.compress = true;
        } else if (a == QLatin1String("-nounfinished")) {
            o.qm.noUnfinished = true;
        } else if (a == QLatin1String("-fail-on-unfinished")) {
            o.failOnUnfinished = true;
        } else if (a == QLatin1String("-removeidentical")) {
            o.qm.removeIdentical = true;
        } else if (a == QLatin1String("-markuntranslated")) {
            if (++i >= args.size()) {
                usage();
                return 1;
            }
            o.qm.markUntranslated = true;
            o.qm.untranslatedPrefix = args.at(i);
        } else if (a == QLatin1String("-silent")) {
            o.verbose = false;
        } else if (a == QLatin1String("-verbose")) {
            o.verbose = true;
        } else if (a == QLatin1String("-qm")) {
            if (++i >= args.size()) {
                usage();
                return 1;
            }
            outputFile = args.at(i);
        } else if (a == QLatin1String("-project")) {
            if (++i >= args.size()) {
                usage();
                return 1;
            }
            projectFile = args.at(i);
        } else if (a.startsWith(QLatin1Char('-'))) {
            err(QStringLiteral("ntlrelease error: unknown option %1\n").arg(a));
            usage();
            return 1;
        } else {
            inputs.append(a);
        }
    }
    if (!projectFile.isEmpty()) {
        QFile f(projectFile);
        if (!f.open(QIODevice::ReadOnly)) {
            err(QStringLiteral("ntlrelease error: Cannot open %1: %2\n").arg(projectFile, f.errorString()));
            return 1;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        const QJsonArray projects = doc.isArray() ? doc.array() : QJsonArray{doc.object()};
        projectTranslations(projects, QFileInfo(projectFile).absolutePath(), &inputs);
    }
    if (inputs.isEmpty()) {
        usage();
        return 1;
    }

    if (!outputFile.isEmpty()) {
        Translator all;
        for (const QString &ts : std::as_const(inputs)) {
            Translator t;
            if (!readFile(ts, &t))
                return 1;
            merge(&all, t);
        }
        return release(all, outputFile, o) ? 0 : 1;
    }
    for (const QString &ts : std::as_const(inputs)) {
        Translator t;
        if (!readFile(ts, &t) || !release(t, qmFileFor(ts), o))
            return 1;
    }
    return 0;
}
