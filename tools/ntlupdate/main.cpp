// MIT License - see LICENSE
//
// ntlupdate: finds the translatable texts of C++ sources and Qt Designer forms and merges them into TS files, as Qt's
// lupdate does, with the same command line:
//
//   ntlupdate [options] [source-file|path|@lst-file]... -ts ts-files|@lst-file
//   ntlupdate [options] -project project-file -ts ts-files
//
// A TS file that exists keeps its translations: texts still in the sources are updated, texts that are gone become
// vanished (or are dropped with -no-obsolete), and new texts are added as unfinished, with the translation of the same
// or a similar text where one exists.

#include "translator.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qdiriterator.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qjsonarray.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qregularexpression.h>
#include <QtCore/qsavefile.h>
#include <QtCore/qset.h>
#include <QtCore/qxmlstream.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iterator>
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

const char *const kDefaultExtensions = "java,jui,ui,c,c++,cc,cpp,cxx,ch,h,h++,hh,hpp,hxx,js,mjs,qs,qml,qrc";

void usage() {
    out(QStringLiteral("Usage:\n"
                       "    ntlupdate [options] [project-file]...\n"
                       "    ntlupdate [options] [source-file|path|@lst-file]... -ts ts-files|@lst-file\n\n"
                       "ntlupdate is part of Nt's Linguist tool chain. It extracts translatable\n"
                       "messages from Qt UI files and C++ source code, as Qt's lupdate does.\n"
                       "Extracted messages are stored in textual translation source files (typically\n"
                       "Qt TS XML). New and modified messages can be merged into existing TS files.\n\n"
                       "Options:\n"
                       "    -help  Display this information and exit.\n"
                       "    -no-obsolete\n"
                       "           Drop all obsolete and vanished strings.\n"
                       "    -extensions <ext>[,<ext>]...\n"
                       "           Process files with the given extensions only.\n"
                       "           The extension list must be separated with commas, not with whitespace.\n"
                       "           Default: '%1'.\n"
                       "    -pluralonly\n"
                       "           Only include plural form messages.\n"
                       "    -silent\n"
                       "           Do not explain what is being done.\n"
                       "    -no-sort\n"
                       "           Do not sort contexts in TS files.\n"
                       "    -sort-messages\n"
                       "           Sort messages in a context alphabetically in TS files.\n"
                       "    -no-recursive\n"
                       "           Do not recursively scan directories.\n"
                       "    -recursive\n"
                       "           Recursively scan directories (default).\n"
                       "    -warnings-are-errors\n"
                       "           Treat warnings as errors.\n"
                       "    -I <includepath> or -I<includepath>\n"
                       "           Additional location to look for include files.\n"
                       "           May be specified multiple times.\n"
                       "    -locations {absolute|relative|none}\n"
                       "           Specify/override how source code references are saved in TS files.\n"
                       "           Guessed from existing TS files if not specified.\n"
                       "           Default is absolute for new files.\n"
                       "    -no-ui-lines\n"
                       "           Do not record line numbers in references to UI files.\n"
                       "    -disable-heuristic {sametext|similartext}\n"
                       "           Disable the named merge heuristic. Can be specified multiple times.\n"
                       "    -project <filename>\n"
                       "           Name of a file containing the project's description in JSON format.\n"
                       "    -source-language <language>[_<region>]\n"
                       "           Specify the language of the source strings for new files.\n"
                       "           Defaults to POSIX if not specified.\n"
                       "    -target-language <language>[_<region>]\n"
                       "           Specify the language of the translations for new files.\n"
                       "           Guessed from the file name if not specified.\n"
                       "    -ts <ts-file>...\n"
                       "           Specify the output file(s). This will override the TRANSLATIONS.\n"
                       "    -version\n"
                       "           Display the version of ntlupdate and exit.\n"
                       "    @lst-file\n"
                       "           Read additional file names (one per line) or includepaths (one per\n"
                       "           line, and prefixed with -I) from lst-file.\n")
            .arg(QLatin1String(kDefaultExtensions)));
}

struct Options {
    QStringList sources;
    QStringList tsFiles;
    CppOptions cpp;
    QStringList extensions;
    bool recursive = true;
    bool noObsolete = false;
    bool pluralOnly = false;
    bool silent = false;
    bool sortContexts = true;
    bool sortMessages = false;
    bool noUiLines = false;
    bool warningsAreErrors = false;
    bool sameText = true;
    bool similarText = true;
    bool locationsGiven = false;
    LocationMode locations = LocationMode::Absolute;
    QString sourceLanguage;
    QString targetLanguage;
};

// The lines of an @lst-file.
QStringList listFile(const QString &path) {
    QFile f(path);
    QStringList lines;
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return lines;
    for (const QByteArray &line : f.readAll().split('\n')) {
        const QString l = QString::fromLocal8Bit(line).trimmed();
        if (!l.isEmpty())
            lines.append(l);
    }
    return lines;
}

// The files of a directory with the given extensions, in a stable order.
void scanDirectory(const QString &dir, const Options &o, QStringList *files) {
    QStringList found;
    QDirIterator it(dir, QDir::Files, o.recursive ? QDirIterator::Subdirectories : QDirIterator::NoIteratorFlags);
    while (it.hasNext()) {
        const QString f = it.next();
        if (o.extensions.contains(QFileInfo(f).suffix(), Qt::CaseInsensitive))
            found.append(QFileInfo(f).absoluteFilePath());
    }
    found.sort();
    files->append(found);
}

// The files a .qrc file lists that lupdate reads from it, as absolute paths.
QStringList resourceFiles(const QString &qrc) {
    QFile f(qrc);
    QStringList result;
    if (!f.open(QIODevice::ReadOnly)) {
        err(QStringLiteral("Cannot open %1: %2\n").arg(qrc, f.errorString()));
        return result;
    }
    const QDir dir = QFileInfo(qrc).absoluteDir();
    QXmlStreamReader r(&f);
    while (!r.atEnd()) {
        if (r.readNext() != QXmlStreamReader::StartElement || r.name() != QLatin1String("file"))
            continue;
        const QString path = QDir::cleanPath(dir.absoluteFilePath(r.readElementText().trimmed()));
        if (QFileInfo(path).suffix().compare(QLatin1String("ui"), Qt::CaseInsensitive) == 0)
            result.append(path);
    }
    return result;
}

bool isCppFile(const QString &file) {
    static const QStringList suffixes{QStringLiteral("c"),   QStringLiteral("c++"), QStringLiteral("cc"),
                                      QStringLiteral("cpp"), QStringLiteral("cxx"), QStringLiteral("ch"),
                                      QStringLiteral("h"),   QStringLiteral("h++"), QStringLiteral("hh"),
                                      QStringLiteral("hpp"), QStringLiteral("hxx")};
    return suffixes.contains(QFileInfo(file).suffix().toLower());
}

struct LocaleName {
    const char *name;
    const char *language;
};

const LocaleName kLocaleNames[] = {
#include "locales.inc"
};

// The language lupdate writes for the locale name `name` ("de", "pt_BR", "sr_Latn", "de-AT.UTF-8"), or an empty
// string if it is none. As in QLocale, a territory or script that is not known for the language is ignored.
QString localeName(const QString &name) {
    QString n = name;
    const qsizetype cut = n.indexOf(QRegularExpression(QStringLiteral("[.@]")));
    if (cut >= 0)
        n.truncate(cut);
    const QStringList parts = n.split(QRegularExpression(QStringLiteral("[_-]")));
    const QString language = parts.constFirst().toLower();
    if (language.isEmpty())
        return QString();
    QString script;
    QString territory;
    for (qsizetype i = 1; i < parts.size() && i < 3; ++i) {
        const QString &p = parts.at(i);
        if (i == 1 && p.size() == 4)
            script = p.left(1).toUpper() + p.mid(1).toLower();
        else if (territory.isEmpty())
            territory = p.toUpper();
    }
    const auto find = [](const QString &key) {
        const QByteArray k = key.toLatin1();
        const auto end = std::end(kLocaleNames);
        const auto it =
            std::lower_bound(std::begin(kLocaleNames), end, k, [](const LocaleName &l, const QByteArray &b) {
                return std::strcmp(l.name, b.constData()) < 0;
            });
        return it != end && k == it->name ? QString::fromLatin1(it->language) : QString();
    };
    const QString underscore = QStringLiteral("_");
    for (const QString &key : {language + underscore + script + underscore + territory, language + underscore + script,
                               language + underscore + territory, language}) {
        if (key.contains(QLatin1String("__")) || key.endsWith(QLatin1Char('_')))
            continue;
        const QString found = find(key);
        if (!found.isEmpty())
            return found;
    }
    return QString();
}

// The language lupdate gives a new TS file from its name: the first locale name that follows a '_' or a '.' in the
// name without its last extension ("app_de.ts", "app.pt_BR.ts", "my_app_de_AT.ts").
QString languageFromFileName(const QString &tsFile) {
    const QString base = QFileInfo(tsFile).completeBaseName();
    for (qsizetype i = 0; i < base.size(); ++i) {
        if (base.at(i) != QLatin1Char('_') && base.at(i) != QLatin1Char('.'))
            continue;
        const QString language = localeName(base.mid(i + 1));
        if (!language.isEmpty())
            return language;
    }
    return QString();
}

// The extracted messages as the messages of `tsFile`: file names relative to it.
QList<Message> relativeTo(const QList<Message> &messages, const QString &tsFile, const Options &o) {
    const QDir dir = QFileInfo(tsFile).absoluteDir();
    QList<Message> result;
    result.reserve(messages.size());
    for (Message m : messages) {
        for (Location &l : m.locations) {
            if (o.noUiLines && l.fileName.endsWith(QLatin1String(".ui")))
                l.line = -1;
            l.fileName = dir.relativeFilePath(QFileInfo(l.fileName).absoluteFilePath());
        }
        result.append(std::move(m));
    }
    return result;
}

struct UpdateStats {
    int found = 0;
    int added = 0;
    int existing = 0;
    int gone = 0;        // messages that were in use and are not any more
    int sameText = 0;    // new messages given the translation of the same text
    int similarText = 0; // new messages given the translation of a similar text at the same place
    bool removedPluralForms = false;
};

// The bigrams of `text`, case folded, as a set.
QSet<QString> bigrams(const QString &text) {
    const QString t = text.toLower();
    QSet<QString> set;
    for (qsizetype i = 0; i + 1 < t.size(); ++i)
        set.insert(t.mid(i, 2));
    return set;
}

// Whether `a` and `b` are similar enough for the similar-text heuristic. Qt's measure is not published; this one
// compares the bigrams of the two texts and their lengths, and agrees with lupdate on most pairs.
bool similar(const QString &a, const QString &b) {
    const QSet<QString> x = bigrams(a);
    const QSet<QString> y = bigrams(b);
    if (a.size() == b.size() && x.size() <= 1 && y.size() <= 1)
        return true;
    qsizetype common = 0;
    for (const QString &g : x)
        if (y.contains(g))
            ++common;
    const qsizetype different = (x.size() - common) + (y.size() - common);
    const qsizetype lengths = std::abs(a.size() - b.size());
    return 7 * common >= different + 3 * lengths - 3;
}

// What fitPluralForms() cut.
enum class Cut { None, Empty, Translated };

// Cuts or pads the plural forms of `m` to `forms`, or to one if it is not plural.
Cut fitPluralForms(Message *m, int forms) {
    const qsizetype n = m->plural ? std::max(forms, 1) : 1;
    Cut cut = Cut::None;
    for (qsizetype i = n; i < m->translations.size(); ++i)
        cut = m->translations.at(i).isEmpty() && cut != Cut::Translated ? Cut::Empty : Cut::Translated;
    m->translations.resize(n);
    return cut;
}

// The key of a message in a TS file: its id, or its context, source text and disambiguation.
QString messageKey(const Message &m) {
    return m.id.isEmpty() ? m.context + QChar(0) + m.sourceText + QChar(0) + m.comment : QChar(1) + m.id;
}

// Where a new message goes among the messages of its context. Like lupdate, ntlupdate looks at the runs of messages
// of the same source file with rising line numbers: the first run whose lines enclose the new one, or else the
// longest, gets the message at the place of its line. Without such messages it goes to the end of the file. lupdate's
// choice between runs is not published and differs in some orders of moved messages.
qsizetype insertionPoint(const QList<Message> &messages, const Message &m) {
    QList<qsizetype> context;
    for (qsizetype i = 0; i < messages.size(); ++i)
        if (messages.at(i).context == m.context)
            context.append(i);
    const qsizetype after = messages.size();
    if (context.isEmpty() || m.locations.isEmpty())
        return after;
    const Location &here = m.locations.constFirst();
    const auto lineOf = [&](qsizetype k) {
        const Message &o = messages.at(context.at(k));
        return !o.locations.isEmpty() && o.locations.constFirst().fileName == here.fileName
                   ? o.locations.constFirst().line
                   : -1;
    };
    struct Run {
        qsizetype begin;
        qsizetype end;
    };
    QList<Run> runs;
    for (qsizetype k = 0; k < context.size();) {
        if (lineOf(k) < 0) {
            ++k;
            continue;
        }
        qsizetype e = k + 1;
        while (e < context.size() && lineOf(e) >= 0 && lineOf(e) >= lineOf(e - 1))
            ++e;
        runs.append({k, e});
        k = e;
    }
    if (runs.isEmpty())
        return after;
    const Run *chosen = nullptr;
    for (const Run &r : std::as_const(runs)) {
        if (lineOf(r.begin) < here.line && here.line < lineOf(r.end - 1)) {
            chosen = &r;
            break;
        }
    }
    if (!chosen) {
        chosen = &runs.constFirst();
        for (const Run &r : std::as_const(runs))
            if (r.end - r.begin > chosen->end - chosen->begin)
                chosen = &r;
    }
    qsizetype k = chosen->begin;
    while (k < chosen->end && lineOf(k) <= here.line)
        ++k;
    return k < chosen->end ? context.at(k) : context.at(chosen->end - 1) + 1;
}

// Merges the extracted messages into the messages of an existing TS file, as lupdate does: the messages of the file
// keep their order and their translations, gone ones become vanished or obsolete, and new ones are put among them.
Translator merge(const Translator &existing, const QList<Message> &extracted, const Options &o, int forms,
                 UpdateStats *stats) {
    Translator result = existing;
    QList<Message> &list = result.messages;
    const qsizetype oldCount = list.size();
    QHash<QString, qsizetype> old;
    for (qsizetype i = 0; i < oldCount; ++i)
        old.insert(messageKey(list.at(i)), i);
    QList<bool> used(oldCount, false);
    QList<bool> wasActive(oldCount, false);
    for (qsizetype i = 0; i < oldCount; ++i) {
        const Message::Type t = list.at(i).type;
        wasActive[i] = t == Message::Type::Finished || t == Message::Type::Unfinished;
    }
    const auto carry = [](const Message &from, Message *to) {
        to->translations = from.translations;
        to->translatorComment = from.translatorComment;
        to->userData = from.userData;
    };
    QList<bool> isFresh(extracted.size(), false);
    for (qsizetype k = 0; k < extracted.size(); ++k) {
        const Message &m = extracted.at(k);
        const auto it = old.constFind(messageKey(m));
        if (it == old.cend() || used.at(*it)) {
            isFresh[k] = true;
            continue;
        }
        const qsizetype i = *it;
        used[i] = true;
        const Message &before = list.at(i);
        Message merged = m;
        carry(before, &merged);
        merged.oldSourceText = before.oldSourceText;
        merged.oldComment = before.oldComment;
        switch (before.type) {
        case Message::Type::Finished:
        case Message::Type::Vanished:
            merged.type = Message::Type::Finished;
            break;
        case Message::Type::Unfinished:
        case Message::Type::Obsolete:
            merged.type = Message::Type::Unfinished;
            break;
        }
        if (wasActive.at(i))
            ++stats->existing;
        else
            ++stats->added;
        if (!m.id.isEmpty()) {
            if (before.sourceText != m.sourceText) {
                if (!before.sourceText.isEmpty())
                    merged.oldSourceText = before.sourceText;
                merged.type = Message::Type::Unfinished;
            }
            if (before.context != m.context)
                merged.type = Message::Type::Unfinished;
        }
        if (before.plural != m.plural)
            merged.type = Message::Type::Unfinished;
        if (fitPluralForms(&merged, forms) != Cut::None)
            stats->removedPluralForms = true;
        list[i] = std::move(merged);
    }
    for (qsizetype i = 0; i < oldCount; ++i)
        if (!used.at(i) && wasActive.at(i))
            ++stats->gone;

    // The similar-text heuristic: a gone message whose place in the sources now has a message with a similar text
    // and the same disambiguation becomes that message, keeping its translation. As in lupdate, the message found
    // there may also be one that was kept as it was; it is then in the file twice.
    QList<bool> takenBySimilar(extracted.size(), false);
    if (o.similarText) {
        for (qsizetype i = 0; i < oldCount; ++i) {
            const Message &before = list.at(i);
            if (used.at(i) || before.locations.isEmpty())
                continue;
            const Location &place = before.locations.constFirst();
            // lupdate finds no message at a place whose file name goes up from the TS file's directory ("../a.cpp"):
            // it compares the name joined to that directory, with the "..", to the sources' own names.
            const QStringList segments = place.fileName.split(QLatin1Char('/'));
            if (segments.contains(QLatin1String("..")) || segments.contains(QLatin1String(".")))
                continue;
            for (qsizetype k = 0; k < extracted.size(); ++k) {
                const Message &m = extracted.at(k);
                if (m.context != before.context || m.comment != before.comment || m.locations.isEmpty() ||
                    m.locations.constFirst().fileName != place.fileName ||
                    m.locations.constFirst().line != place.line || !similar(before.sourceText, m.sourceText))
                    continue;
                Message merged = m;
                carry(before, &merged);
                merged.oldSourceText = before.sourceText;
                merged.type = Message::Type::Unfinished;
                if (fitPluralForms(&merged, forms) == Cut::Translated) // lupdate reports no empty forms here
                    stats->removedPluralForms = true;
                used[i] = true;
                if (wasActive.at(i))
                    --stats->gone;
                list[i] = std::move(merged);
                takenBySimilar[k] = true;
                ++stats->similarText;
                ++stats->added;
                break;
            }
        }
    }
    for (qsizetype i = 0; i < oldCount; ++i) {
        if (used.at(i))
            continue;
        Message &gone = list[i];
        if (gone.type == Message::Type::Finished)
            gone.type = Message::Type::Vanished;
        else if (gone.type == Message::Type::Unfinished)
            gone.type = Message::Type::Obsolete;
        gone.locations.clear();
    }
    // Gone messages without a translation (of the first form) are not kept; they are dropped before the new messages
    // find their places, so that a context left without messages goes to the end.
    for (qsizetype i = oldCount - 1; i >= 0; --i) {
        const Message &m = list.at(i);
        if ((m.type == Message::Type::Vanished || m.type == Message::Type::Obsolete) &&
            m.translations.value(0).isEmpty())
            list.removeAt(i);
    }

    // The new messages, among the messages of their contexts.
    for (qsizetype k = 0; k < extracted.size(); ++k) {
        if (!isFresh.at(k) || takenBySimilar.at(k))
            continue;
        ++stats->added;
        Message m = extracted.at(k);
        fitPluralForms(&m, forms);
        list.insert(insertionPoint(list, m), std::move(m));
    }
    stats->found = stats->added + stats->existing;

    // The same-text heuristic: an unfinished message without a translation takes the translation of the messages
    // with the same text, in any context and of any type, if they agree.
    if (o.sameText) {
        for (Message &m : list) {
            if (m.type != Message::Type::Unfinished || !m.isTranslationEmpty())
                continue;
            QStringList translation;
            bool agree = true;
            for (const Message &other : std::as_const(list)) {
                if (&other == &m || other.sourceText != m.sourceText || other.isTranslationEmpty())
                    continue;
                if (!translation.isEmpty() && translation != other.translations) {
                    agree = false;
                    break;
                }
                translation = other.translations;
            }
            if (!agree || translation.isEmpty())
                continue;
            m.translations = translation;
            fitPluralForms(&m, forms);
            ++stats->sameText;
        }
    }
    return result;
}

bool update(const QString &tsFile, const Extraction &extraction, const Options &o) {
    Translator existing;
    const bool exists = QFileInfo::exists(tsFile);
    if (exists) {
        QFile f(tsFile);
        QString error;
        if (!f.open(QIODevice::ReadOnly) || !readTs(f.readAll(), &existing, &error)) {
            err(QStringLiteral("lupdate error: %1: %2\n").arg(tsFile, error));
            return false;
        }
    }
    if (!o.silent)
        out(QStringLiteral("Updating '%1'...\n")
                .arg(QDir::current().relativeFilePath(QFileInfo(tsFile).absoluteFilePath())));
    if (!exists) {
        existing.language = o.targetLanguage.isEmpty() ? languageFromFileName(tsFile) : o.targetLanguage;
        existing.sourceLanguage = o.sourceLanguage;
    } else {
        if (!o.targetLanguage.isEmpty())
            existing.language = o.targetLanguage;
        if (!o.sourceLanguage.isEmpty())
            existing.sourceLanguage = o.sourceLanguage;
    }
    UpdateStats stats;
    Translator t =
        merge(existing, relativeTo(extraction.messages, tsFile, o), o, numerusFormCount(existing.language), &stats);
    if (!o.silent) {
        out(QStringLiteral("    Found %1 source text(s) (%2 new and %3 already existing)\n")
                .arg(stats.found)
                .arg(stats.added)
                .arg(stats.existing));
        if (stats.gone > 0)
            out(QStringLiteral("    %1 %2 obsolete entries\n")
                    .arg(o.noObsolete ? QLatin1String("Removed") : QLatin1String("Kept"))
                    .arg(stats.gone));
        if (stats.sameText > 0)
            out(QStringLiteral("    Same-text heuristic provided %1 translation(s)\n").arg(stats.sameText));
        if (stats.similarText > 0)
            out(QStringLiteral("    Similar-text heuristic provided %1 translation(s)\n").arg(stats.similarText));
    }
    if (o.pluralOnly) {
        if (!o.silent)
            out(QStringLiteral("Stripping non plural forms in '%1'...\n").arg(tsFile));
        t.messages.removeIf([](const Message &m) { return !m.plural; });
    }
    if (o.noObsolete) {
        t.messages.removeIf(
            [](const Message &m) { return m.type == Message::Type::Vanished || m.type == Message::Type::Obsolete; });
    }
    TsOptions ts;
    ts.sortContexts = o.sortContexts;
    ts.sortMessages = o.sortMessages;
    ts.locations = o.locationsGiven                                     ? o.locations
                   : exists && existing.locations != LocationMode::None ? existing.locations
                                                                        : LocationMode::Absolute;
    QSaveFile f(tsFile);
    if (!f.open(QIODevice::WriteOnly)) {
        err(QStringLiteral("lupdate error: cannot create '%1': %2\n").arg(tsFile, f.errorString()));
        return false;
    }
    f.write(writeTs(t, ts));
    if (!f.commit()) {
        err(QStringLiteral("lupdate error: cannot save '%1': %2\n").arg(tsFile, f.errorString()));
        return false;
    }
    if (stats.removedPluralForms)
        err(QStringLiteral("Removed plural forms as the target language has less forms.\n"
                           "If this sounds wrong, possibly the target language is not set or recognized.\n"));
    return true;
}

// A project of a -project file, as lprodump describes it.
struct Project {
    QString name; // its "projectFile"
    QStringList sources;
    QStringList includePaths;
    QStringList translations;
    bool hasTranslations = false;
    QList<Project> subProjects;
};

QList<Project> readProjects(const QJsonArray &array) {
    QList<Project> projects;
    const auto strings = [](const QJsonValue &v) {
        QStringList list;
        for (const QJsonValue &s : v.toArray())
            list.append(s.toString());
        return list;
    };
    for (const QJsonValue &v : array) {
        const QJsonObject o = v.toObject();
        Project p;
        p.name = o.value(QStringLiteral("projectFile")).toString();
        p.sources = strings(o.value(QStringLiteral("sources")));
        p.includePaths = strings(o.value(QStringLiteral("includePaths")));
        p.hasTranslations = o.contains(QStringLiteral("translations"));
        p.translations = strings(o.value(QStringLiteral("translations")));
        p.subProjects = readProjects(o.value(QStringLiteral("subProjects")).toArray());
        projects.append(std::move(p));
    }
    return projects;
}

// Sources read together, after warnings that come before them.
struct Group {
    QStringList notes;
    QStringList sources;
};

// Reads the sources of `groups` and updates `tsFiles` with what they hold. The files of a project are named as it
// writes them, relative to the working directory, and are not checked for first.
bool run(const QList<Group> &groups, const QStringList &tsFiles, const Options &o, bool fromProject) {
    Extraction extraction;
    CppExtractor cpp(o.cpp, &extraction);
    qsizetype printed = 0;
    for (const Group &group : groups) {
        for (const QString &note : group.notes)
            err(note);
        QStringList files;
        for (const QString &s : group.sources) {
            const QFileInfo info(s);
            if (info.isDir()) {
                if (!o.silent)
                    out(QStringLiteral("Scanning directory '%1'...\n").arg(s));
                scanDirectory(info.absoluteFilePath(), o, &files);
            } else if (fromProject) {
                files.append(s);
            } else if (info.exists()) {
                files.append(info.absoluteFilePath());
            } else {
                err(QStringLiteral("lupdate warning: File '%1' does not exist.\n").arg(s));
            }
        }
        // A resource file stands for the forms (and, later, scripts) it lists, which are read after the files given
        // themselves; its C++ files are not read.
        QStringList listed;
        files.removeIf([&listed](const QString &file) {
            if (QFileInfo(file).suffix().compare(QLatin1String("qrc"), Qt::CaseInsensitive) != 0)
                return false;
            listed.append(resourceFiles(file));
            return true;
        });
        files.append(listed);
        // As in lupdate, the forms are read first and the C++ files after them.
        for (const QString &file : std::as_const(files)) {
            if (QFileInfo(file).suffix().compare(QLatin1String("ui"), Qt::CaseInsensitive) != 0)
                continue;
            QString error;
            if (!extractUi(file, &extraction, &error))
                err(error + QLatin1Char('\n'));
        }
        for (const QString &file : std::as_const(files)) {
            if (isCppFile(file) && !cpp.extract(file)) {
                QFile f(file);
                f.open(QIODevice::ReadOnly);
                err(QStringLiteral("Cannot open %1: %2\n").arg(file, f.errorString()));
            }
        }
        for (; printed < extraction.warnings.size(); ++printed)
            err(extraction.warnings.at(printed) + QLatin1Char('\n'));
    }
    extraction.groupByFile();
    for (const QString &w : std::as_const(extraction.conflicts))
        err(w + QLatin1Char('\n'));
    for (const Message &m : std::as_const(extraction.messages))
        if (!m.id.isEmpty() && m.sourceText.isEmpty())
            err(QStringLiteral("lupdate warning: Message with id '%1' has no source.\n").arg(m.id));
    if (o.warningsAreErrors && !extraction.warnings.isEmpty())
        return false;
    bool ok = true;
    for (const QString &ts : tsFiles)
        ok = update(ts, extraction, o) && ok;
    return ok;
}

// The sources of `p` and of those of its subprojects that have no TS files of their own.
QStringList projectSources(const Project &p) {
    QStringList sources = p.sources;
    for (const Project &sub : p.subProjects)
        if (!sub.hasTranslations)
            sources.append(projectSources(sub));
    return sources;
}

// Updates the TS files of `p`, after those of its subprojects.
bool runProject(const Project &p, Options o) {
    bool ok = true;
    for (const Project &sub : p.subProjects)
        if (sub.hasTranslations)
            ok = runProject(sub, o) && ok;
    if (p.translations.isEmpty())
        err(QStringLiteral("lupdate warning: no TS files specified. Only diagnostics will be produced for %1.\n")
                .arg(p.name));
    o.cpp.includePaths.append(p.includePaths);
    const QList<Group> groups{Group{{}, projectSources(p)}};
    return run(groups, p.translations, o, true) && ok;
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QStringList args = app.arguments().mid(1);
    Options o;
    o.extensions = QString::fromLatin1(kDefaultExtensions).split(QLatin1Char(','));
    bool readingTs = false;
    QString projectFile;
    for (qsizetype i = 0; i < args.size(); ++i) {
        const QString &a = args.at(i);
        const auto value = [&]() -> QString {
            if (i + 1 >= args.size()) {
                err(QStringLiteral("The option %1 requires a parameter.\n").arg(a));
                std::exit(1);
            }
            return args.at(++i);
        };
        if (a == QLatin1String("-help") || a == QLatin1String("--help") || a == QLatin1String("-h")) {
            usage();
            return 0;
        }
        if (a == QLatin1String("-version")) {
            out(QStringLiteral("ntlupdate version %1\n").arg(QLatin1String(NT_VERSION_STRING)));
            return 0;
        }
        if (a == QLatin1String("-ts")) {
            readingTs = true;
            continue;
        }
        if (a.startsWith(QLatin1Char('-')) && a != QLatin1String("-"))
            readingTs = false;
        if (a == QLatin1String("-no-obsolete") || a == QLatin1String("-noobsolete")) {
            o.noObsolete = true;
        } else if (a == QLatin1String("-extensions")) {
            o.extensions = value().split(QLatin1Char(','), Qt::SkipEmptyParts);
        } else if (a == QLatin1String("-pluralonly")) {
            o.pluralOnly = true;
        } else if (a == QLatin1String("-silent")) {
            o.silent = true;
        } else if (a == QLatin1String("-no-sort") || a == QLatin1String("-nosort")) {
            o.sortContexts = false;
        } else if (a == QLatin1String("-sort-messages")) {
            o.sortMessages = true;
        } else if (a == QLatin1String("-no-recursive")) {
            o.recursive = false;
        } else if (a == QLatin1String("-recursive")) {
            o.recursive = true;
        } else if (a == QLatin1String("-warnings-are-errors")) {
            o.warningsAreErrors = true;
        } else if (a == QLatin1String("-no-ui-lines")) {
            o.noUiLines = true;
        } else if (a == QLatin1String("-disable-heuristic")) {
            const QString h = value();
            if (h == QLatin1String("sametext"))
                o.sameText = false;
            else if (h == QLatin1String("similartext"))
                o.similarText = false;
        } else if (a == QLatin1String("-locations")) {
            const QString m = value();
            o.locationsGiven = true;
            if (m == QLatin1String("absolute"))
                o.locations = LocationMode::Absolute;
            else if (m == QLatin1String("relative"))
                o.locations = LocationMode::Relative;
            else if (m == QLatin1String("none"))
                o.locations = LocationMode::None;
            else {
                err(QStringLiteral("Invalid parameter passed to -locations.\n"));
                return 1;
            }
        } else if (a == QLatin1String("-source-language")) {
            o.sourceLanguage = value();
        } else if (a == QLatin1String("-target-language")) {
            o.targetLanguage = value();
        } else if (a == QLatin1String("-project")) {
            projectFile = value();
        } else if (a == QLatin1String("-I")) {
            o.cpp.includePaths.append(value());
        } else if (a.startsWith(QLatin1String("-I"))) {
            o.cpp.includePaths.append(a.mid(2));
        } else if (a.startsWith(QLatin1Char('@'))) {
            for (const QString &line : listFile(a.mid(1))) {
                if (line.startsWith(QLatin1String("-I")))
                    o.cpp.includePaths.append(line.mid(2).trimmed());
                else if (readingTs)
                    o.tsFiles.append(line);
                else
                    o.sources.append(line);
            }
        } else if (a.startsWith(QLatin1Char('-'))) {
            err(QStringLiteral("Unrecognized option '%1'.\n").arg(a));
            return 1;
        } else if (readingTs) {
            o.tsFiles.append(a);
        } else {
            o.sources.append(a);
        }
    }
    if (!projectFile.isEmpty()) {
        QFile f(projectFile);
        if (!f.open(QIODevice::ReadOnly)) {
            err(QStringLiteral("lupdate error: Cannot open project description file '%1'.\n\n").arg(projectFile));
            return 1;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        const QList<Project> projects = readProjects(doc.isArray() ? doc.array() : QJsonArray{doc.object()});
        if (!o.tsFiles.isEmpty()) {
            // The TS files of the command line take the place of those of the projects, which are read without
            // their subprojects.
            QList<Group> groups;
            for (const Project &p : projects) {
                Group g;
                if (p.hasTranslations)
                    g.notes.append(QStringLiteral("lupdate warning: Existing top level. TS files from command line "
                                                  "will override TRANSLATIONS in %1.\n")
                                       .arg(p.name));
                for (const Project &sub : p.subProjects)
                    g.notes.append(
                        QStringLiteral("lupdate warning: TS files from command line prevent recursing into %1.\n")
                            .arg(sub.name));
                g.sources = p.sources;
                o.cpp.includePaths.append(p.includePaths);
                groups.append(std::move(g));
            }
            return run(groups, o.tsFiles, o, true) ? 0 : 1;
        }
        bool ok = true;
        for (const Project &p : projects)
            ok = runProject(p, o) && ok;
        return ok ? 0 : 1;
    }
    if (o.tsFiles.isEmpty()) {
        err(QStringLiteral("lupdate error: no TS files specified. Specify TS files with -ts.\n"));
        return 1;
    }
    const QList<Group> groups{Group{{}, o.sources}};
    return run(groups, o.tsFiles, o, false) ? 0 : 1;
}
