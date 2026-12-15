// MIT License - see LICENSE
//
// The translation files open in ntlinguist: one DataModel per TS file, and the MultiDataModel that lines their
// contexts and messages up side by side, one column per language.
#pragma once

#include "phrasebook.h"
#include "translator.h"
#include "validator.h"

#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>

namespace NtLinguistApp {

using NtLinguist::Message;

// The state of a message in one translation file, as the views show it.
enum class State {
    Absent,       // the file has no such message
    Untranslated, // unfinished, no translation yet
    Unfinished,   // unfinished, with a translation
    Finished,
    Obsolete, // obsolete or vanished
};

// One TS file.
class DataModel {
public:
    // Reads `fileName`; returns false with a message in *error if it cannot be read.
    bool load(const QString &fileName, bool readOnly, QString *error);
    // Writes the file to `fileName` (its own name if empty); returns false with a message in *error.
    bool save(const QString &fileName, QString *error);
    // Writes the .qm file `fileName`; returns false with a message in *error.
    bool release(const QString &fileName, QString *error) const;

    QString fileName() const { return m_fileName; }
    bool isReadOnly() const { return m_readOnly; }
    bool isModified() const { return m_modified; }
    void setModified(bool modified) { m_modified = modified; }

    // The language of the translations ("de_DE"), and its name as the editor shows it ("Deutsch (Deutschland)").
    QString language() const { return m_translator.language; }
    QString languageName() const;
    // The language's name in English ("German"), for tool tips.
    QString englishLanguageName() const;
    QString sourceLanguage() const { return m_translator.sourceLanguage; }
    void setLanguages(const QString &language, const QString &sourceLanguage);
    // The plural forms of the language, at least one, and their names ("Singular", "Plural"); none if it has one.
    int formCount() const { return m_forms; }
    QStringList formNames() const { return m_formNames; }
    // For each plural form, whether a single count takes it (see singleNumberForms()).
    const QList<bool> &singleForms() const { return m_singleForms; }

    NtLinguist::Translator &translator() { return m_translator; }
    const NtLinguist::Translator &translator() const { return m_translator; }

    static State state(const Message &m);

private:
    void languageChanged();

    QString m_fileName;
    NtLinguist::Translator m_translator;
    NtLinguist::LocationMode m_locations = NtLinguist::LocationMode::Absolute;
    bool m_readOnly = false;
    bool m_modified = false;
    int m_forms = 1;
    QStringList m_formNames;
    QList<bool> m_singleForms;
};

// The files side by side: the contexts of all of them, in the order they first come, each with the messages of all of
// them; a message is the same in two files when its context, source text and disambiguation are.
class MultiDataModel : public QObject {
    Q_OBJECT
public:
    struct MultiMessage {
        QString sourceText;
        QString comment;
        QList<qsizetype> indexes; // per model, into its translator's messages; -1 where the file has no such message
    };
    struct MultiContext {
        QString name;
        QList<MultiMessage> messages;
    };

    explicit MultiDataModel(QObject *parent = nullptr);
    ~MultiDataModel() override;

    // Opens `fileName` as the next language; returns false with a message in *error. A file already open, or one with
    // the language of an open one, is refused.
    bool open(const QString &fileName, bool readOnly, QString *error);
    // Closes the file at `model`.
    void close(int model);
    void closeAll();

    int modelCount() const { return int(m_models.size()); }
    DataModel *model(int i) const { return m_models.at(i); }
    bool isModified() const;
    bool isModified(int model) const { return m_models.at(model)->isModified(); }

    const QList<MultiContext> &contexts() const { return m_contexts; }
    // The message `message` of context `context` in `model`, or nullptr where that file has none.
    Message *message(int context, int message, int model) const;
    // The message of any file, for its source text, comments and locations: the first file that has it.
    const Message *anyMessage(int context, int message) const;
    State state(int context, int message, int model) const;
    // The state of a context in one file: the worst of its messages' (unfinished before finished), Obsolete if all of
    // them are, Absent if it has none.
    State contextState(int context, int model) const;
    // A message counts as finished when it is in every file that has it, and as one when it is not obsolete in all.
    bool isFinished(int context, int message) const;
    bool isObsolete(int context, int message) const;
    int finishedCount(int context) const;
    int messageCount(int context) const; // without the obsolete ones
    int finishedCount() const;
    int messageCount() const;

    // The validations that are on; setChecks() emits checksChanged().
    Checks checks() const { return m_checks; }
    void setChecks(const Checks &checks);
    // The phrases of the open phrase books, for the Phrase matches check; setPhrases() emits checksChanged().
    const PhraseIndex &phrases() const { return m_phrases; }
    void setPhrases(const PhraseIndex &phrases);
    // The warnings for a message in `model` (see validate(), and PhraseIndex::warning() last), and whether there are
    // any; for a context, whether any of its messages has one.
    QStringList warnings(int context, int message, int model) const;
    bool hasWarnings(int context, int message, int model) const;
    bool contextHasWarnings(int context, int model) const;

    // A translation of `model` whose source text is like that of the message: its context and message, the source
    // text simplified, and the translation (its first form).
    struct Guess {
        int context;
        int message;
        QString source;
        QString translation;
    };
    // The guesses for a message in `model`, the likest first, at most `limit`: every message of the file that is not
    // unfinished and has a translation, the message itself too; none for an obsolete message.
    QList<Guess> guesses(int context, int message, int model, int limit) const;

    // Sets the translation form `form` of a message in `model` (making it unfinished if it was finished), its
    // translator comment, or its type.
    void setTranslation(int context, int message, int model, int form, const QString &text);
    void setTranslatorComment(int context, int message, int model, const QString &text);
    void setFinished(int context, int message, int model, bool finished);

    // The figures of the Statistics dialog, as Qt Linguist counts them: characters without whitespace, characters,
    // and words (runs of letters, marks, digits and '_'), of the source texts of the messages that are not obsolete
    // and of their translations, finished and unfinished apart; and the messages of every file by state and warnings.
    struct Statistics {
        int sourceChars = 0;
        int sourceCharsWithSpaces = 0;
        int sourceWords = 0;
        int finishedChars = 0;
        int finishedCharsWithSpaces = 0;
        int finishedWords = 0;
        int unfinishedChars = 0;
        int unfinishedCharsWithSpaces = 0;
        int unfinishedWords = 0;
        int messages = 0; // not obsolete
        int finished = 0;
        int finishedWithWarnings = 0;
        int unfinished = 0;
        int unfinishedWithWarnings = 0;
        int messagesWithObsolete = 0;
    };
    Statistics statistics() const;

    // The title of the window: the files' names, their common start and end once ("app_{de,pl}.ts").
    QString title() const;

signals:
    void modelsChanged();
    void messageChanged(int context, int message);
    void modifiedChanged();
    void checksChanged();

private:
    void rebuild();
    void changed(int context, int message, int model);

    QList<DataModel *> m_models;
    QList<MultiContext> m_contexts;
    Checks m_checks;
    PhraseIndex m_phrases;
};

} // namespace NtLinguistApp
