// MIT License - see LICENSE
//
// The messages of a translation catalogue, as the Nt Linguist tools (ntlrelease, and later ntlupdate, ntlconvert and
// ntlinguist) read and write them: a TS file in memory. Not installed, not public: the tools share it.
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qhash.h>
#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>

#include <memory>
#include <utility>
#include <vector>

namespace NtLinguist {

// Separates the length variants of a translation, longest first, in a .qm file and in memory.
constexpr char16_t kVariantSeparator = 0x9c;

struct Location {
    QString fileName;
    int line = -1;
};

struct Message {
    enum class Type { Finished, Unfinished, Vanished, Obsolete };

    QString context;
    QString sourceText;
    QString oldSourceText;
    QString comment; // the disambiguation
    QString oldComment;
    QString extraComment; // for the translator, from //: comments
    QString translatorComment;
    QString id;
    QString userData;
    // One entry per plural form; a single one if the message is not plural. A translation with length variants has
    // them joined with kVariantSeparator.
    QStringList translations;
    QList<Location> locations;
    QList<std::pair<QString, QString>> extras; // <extra-name>value</extra-name>, without the "extra-"
    Type type = Type::Finished;
    bool plural = false;
    int lineNumber = -1; // of the <message> tag, when read from a TS file

    // True if every form is empty.
    bool isTranslationEmpty() const;
};

// How a TS file gives the lines of its <location>s: as numbers, as differences from the previous line of the same file
// ("+3", "-1"), or not at all.
enum class LocationMode { Absolute, Relative, None };

struct Translator {
    QString language;
    QString sourceLanguage;
    QStringList dependencies;
    QList<std::pair<QString, QString>> extras; // <extra-name> elements of <TS>, without the "extra-"
    QList<Message> messages;                   // in the order of the file, context by context
    // What the file read had: Relative if any line was relative, Absolute if it had locations, None if it had none.
    LocationMode locations = LocationMode::None;
};

struct TsOptions {
    LocationMode locations = LocationMode::Absolute;
    bool sortContexts = false; // by name; otherwise in the order their first message comes
    bool sortMessages = false; // by source text in each context; the same text keeps the order of the file
};

// Reads a TS file (TS 2.1, or the older 1.1). Returns false with a message in *error if it is not well formed.
bool readTs(const QByteArray &data, Translator *translator, QString *error);

// Writes `translator` as a TS 2.1 file, as lupdate and lconvert write it.
QByteArray writeTs(const Translator &translator, const TsOptions &options);

// Removes the messages that repeat an earlier one: the same id, or the same context, source text and disambiguation
// when one of the two has no id, whatever their type. An empty source text matches whatever its disambiguation. A
// message without a translation takes that of its repetition. Returns lrelease's description of each, in the order of the file: "* ID: ..." or "* Context: ...", "* Source: ..." and
// "* Comment: ...", then the line of the message and of each repetition.
QStringList dropDuplicates(Translator *translator);

// What writeQm() did, for the summary that lrelease prints.
struct QmStats {
    int finished = 0;
    int unfinished = 0;
    int untranslated = 0;            // unfinished messages whose first form is empty, left out
    int droppedComments = 0;         // id-based messages that had a context or disambiguation, which is dropped
    bool removedPluralForms = false; // a message had more plural forms than the language
    bool tooManyContexts = false;
};

struct QmOptions {
    bool compress = false;        // -compress: add the table of contexts
    bool noUnfinished = false;    // -nounfinished
    bool removeIdentical = false; // -removeidentical
    bool markUntranslated = false;
    QString untranslatedPrefix; // -markuntranslated <prefix>
};

// What the extractors of ntlupdate found in the sources.
struct Extraction {
    // One per text (context, source text and disambiguation, or id), in the order they were first found, with the
    // location of each place they were found at. Locations name files by their absolute paths.
    QList<Message> messages;
    QStringList warnings;          // "<file>:<line>: <text>", as lupdate prints them
    QStringList conflicts;         // repetitions that contradict the first, which lupdate reports after the files
    QHash<QString, qsizetype> ids; // message by id
    QHash<QString, QList<qsizetype>> texts; // messages by context, source text and disambiguation

    // Adds `message`, or a location to the message it repeats. The first of the repetitions decides the rest.
    void add(Message message);
    // Adds `message` as a message of its own, even if it repeats another, as lupdate does with the TRANSLATOR
    // comments of JavaScript and QML.
    void append(Message message);
    // Starts the messages of the next source file.
    void startFile();
    // Puts the messages in lupdate's order: file by file, and in each file context by context, in the order each
    // first came. The order of the contexts in a TS file shows it once -pluralonly has removed messages.
    void groupByFile();

    int file = 0;                            // the source file being read, counted from 1
    QHash<QString, int> fileContexts;        // its contexts, numbered in the order they came
    std::vector<std::pair<int, int>> groups; // per message: the file and context it came first in
};

// The functions whose spelling -tr-function-alias sets, in the order lupdate lists them.
enum class TrFunction {
    None = -1,
    DeclareTrFunctions, // Q_DECLARE_TR_FUNCTIONS
    TrNNoop,
    TrIdNNoop,
    TranslateNNoop,
    TranslateNNoop3,
    TrNoop,
    TrIdNoop,
    TranslateNoop,
    TranslateNoop3,
    TrNoopUtf8,
    TranslateNoopUtf8,
    TranslateNoop3Utf8,
    FindMessage,
    QtTrId,
    Tr,
    TrUtf8,
    Translate,
    QsTr,
    QsTrId,
    QsTranslate,
};

// The spellings of the translation functions: each function's own name, unless -tr-function-alias changed them.
class TrFunctions {
public:
    TrFunctions();

    // Applies the argument of one -tr-function-alias option ("tr+=myTr,qsTr=translateQml"); returns false with
    // lupdate's message (and nothing changed after the faulty mapping) if it is wrong.
    bool alias(const QString &mappings, QString *error);
    // The function `name` spells. A name given to several functions spells the one listed last.
    TrFunction function(const QString &name) const;
    TrFunction function(const QByteArray &name) const;
    // The lines of lupdate's -help that list the functions with their spellings.
    QString help() const;

private:
    void index();

    QList<QStringList> spellings; // per function
    QHash<QString, TrFunction> functions;
};

struct CppOptions {
    QStringList includePaths; // -I, searched for #include <...> and, after the file's own directory, "..."
    TrFunctions trFunctions;  // -tr-function-alias
};

// Finds the translatable texts of C++ source files as lupdate's C++ parser does: tr(), translate(), qtTrId(), the
// QT_TR_NOOP family, their //: //~ //% //= comments and TRANSLATOR comments. The headers a file includes are read
// for their namespaces and classes, once in the life of the extractor.
class CppExtractor {
public:
    CppExtractor(const CppOptions &options, Extraction *extraction);
    ~CppExtractor();
    CppExtractor(const CppExtractor &) = delete;
    CppExtractor &operator=(const CppExtractor &) = delete;

    // Adds the messages of `fileName`; returns false if it cannot be read.
    bool extract(const QString &fileName);

    struct Private;

private:
    std::unique_ptr<Private> d;
};

// Adds the translatable texts of the Qt Designer form `fileName` as lupdate does; returns false with `error` set (to
// what lupdate prints for a form that is not well-formed XML) and adds nothing if it cannot be read or parsed.
bool extractUi(const QString &fileName, Extraction *extraction, QString *error);

// Adds the translatable texts of the JavaScript (.js, .mjs, .qs) or QML (.qml) file `fileName` as lupdate does:
// qsTr(), qsTranslate(), qsTrId(), QT_TR_NOOP(), QT_TRANSLATE_NOOP() and QT_TRID_NOOP(), their //: //~ //% //=
// comments and TRANSLATOR comments. Returns false with `error` set if it cannot be read, or to what lupdate prints
// for a syntax error, and then adds nothing.
// `functions` gives the spellings of the six functions.
bool extractJs(const QString &fileName, const TrFunctions &functions, Extraction *extraction, QString *error);

// Writes the .qm form of `translator`, the bytes lrelease writes for the same file and options.
QByteArray writeQm(const Translator &translator, const QmOptions &options, QmStats *stats);

// Reads a .qm file, as lconvert does: every message finished, a plural one when it has more than one form.
bool readQm(const QByteArray &data, Translator *translator, QString *error);

// The numerus rules of `language` ("de", "pt_BR", "pt-PT"), as lrelease stores them in a .qm file; empty if the
// language has a single form or is unknown.
QByteArray numerusRules(const QString &language);

// Writes `translator` as a GNU gettext PO file, as lconvert writes it; with `pot`, as a template, without
// translations.
QByteArray writePo(const Translator &translator, bool pot);

// Reads a GNU gettext PO (or POT) file named `fileName`, as lconvert does. Returns false with lconvert's messages in
// *error if it is not well formed.
bool readPo(const QByteArray &data, const QString &fileName, Translator *translator, QString *error);

// Writes `translator` as an XLIFF 1.2 file, as lconvert writes it.
QByteArray writeXliff(const Translator &translator);

// Reads an XLIFF 1.2 file, as lconvert does. Returns false with a message in *error if it is not well formed.
bool readXliff(const QByteArray &data, Translator *translator, QString *error);

// Writes `translator` as a Qt Linguist phrase book, as lconvert writes it.
QByteArray writeQph(const Translator &translator);

// Reads a Qt Linguist phrase book, as lconvert does: every phrase an unfinished message without a context. An
// XML error ends it, silently, with the phrases before it.
bool readQph(const QByteArray &data, Translator *translator, QString *error);

// The language lupdate writes for the locale name `name` ("de" gives "de_DE"; also "pt_BR", "sr_Latn",
// "de-AT.UTF-8"), or an empty string if it is none. As in QLocale, a territory or script that is not known for the
// language is ignored.
QString localeName(const QString &name);

// The language of a file from its name, without its last extension: the first locale name that follows a '_' or a
// '.' ("app_de.ts", "app.pt_BR.ts", "my_app_de_AT.ts"), as lupdate gives a new TS file; with `wholeName`, as lconvert
// gives a PO file, the whole name first ("fr.po").
QString languageFromFileName(const QString &fileName, bool wholeName = false);

// The number of plural forms of `language`: one more than its numerus rules, 1 if it has none.
int numerusFormCount(const QString &language);

// The plural form a count of `n` takes under the numerus rules `rules` (as numerusRules() gives them): the first rule
// that matches, or the one after the last; 0 if there are none.
int numerusForm(const QByteArray &rules, int n);

// The names of the plural forms of `language`, as Qt Linguist shows them ("Singular", "Paucal", "Plural"); none for
// a language with a single form.
QStringList numerusFormNames(const QString &language);

// The ELF hash of `bytes` that .qm files index their messages with, never 0.
quint32 elfHash(const QByteArray &bytes);

} // namespace NtLinguist
