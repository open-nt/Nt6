// MIT License - see LICENSE
//
// Phrase books of ntlinguist (.qph files) and how their phrases are matched against source texts, as Qt Linguist
// matches them: by words, ignoring case, accelerators and punctuation.
#pragma once

#include <QtCore/qhash.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>

namespace NtLinguistApp {

struct Phrase {
    QString source;
    QString target;
    QString definition;
    friend bool operator==(const Phrase &a, const Phrase &b) {
        return a.source == b.source && a.target == b.target && a.definition == b.definition;
    }
};

// One phrase book.
class PhraseBook : public QObject {
    Q_OBJECT
public:
    explicit PhraseBook(QObject *parent = nullptr);

    // Reads `fileName`; returns false with a message in *error if it cannot be read. As in Qt Linguist, an XML error
    // ends the book silently, with the phrases before it.
    bool load(const QString &fileName, QString *error);
    // Writes the book as Qt Linguist does (its own name if `fileName` is empty); false with a message in *error.
    bool save(const QString &fileName, QString *error);

    QString fileName() const { return m_fileName; }
    void setFileName(const QString &fileName) { m_fileName = fileName; }
    // The name of the file without its folder, as the menus show it ("book.qph").
    QString friendlyName() const;
    bool isModified() const { return m_modified; }

    // The languages, as locale names ("de_DE"); empty for none ("POSIX").
    QString language() const { return m_language; }
    QString sourceLanguage() const { return m_sourceLanguage; }
    void setLanguages(const QString &language, const QString &sourceLanguage);

    const QList<Phrase> &phrases() const { return m_phrases; }
    void append(const Phrase &phrase);
    void setPhrase(qsizetype index, const Phrase &phrase);
    void remove(qsizetype index);

signals:
    // The phrases changed (not the languages).
    void phrasesChanged();
    void modifiedChanged(bool modified);

private:
    void setModified(bool modified);

    QString m_fileName;
    QList<Phrase> m_phrases;
    QString m_language;
    QString m_sourceLanguage;
    bool m_modified = false;
};

// The words of `text` as phrases are matched: lower case, without the '&' of accelerators, split at every character
// that is not a letter, a mark or a digit ("Open &File..." gives "open", "file").
QStringList phraseWords(const QString &text);

// The phrases of the open books, ready for matching.
class PhraseIndex {
public:
    PhraseIndex() = default;
    explicit PhraseIndex(const QList<const PhraseBook *> &books);

    bool isEmpty() const { return m_entries.isEmpty(); }

    // The phrases that `source` contains, as the Phrases and guesses dock lists them: for each word of the source text
    // in turn, the phrases that start with that word and whose words come one after the other somewhere in it, the
    // phrase added last first. A phrase can come more than once.
    QList<Phrase> matches(const QString &source) const;

    // The Phrase matches warning for a translation of `source`: when a phrase is the whole source text (by its words)
    // and the translation contains the target of no such phrase (ignoring case, accelerators and punctuation),
    // "A phrase book suggestion for '<first word>' was ignored."; otherwise an empty string.
    QString warning(const QString &source, const QStringList &translations) const;

private:
    struct Entry {
        QStringList words;
        Phrase phrase;
    };
    QList<Entry> m_entries;
    QHash<QString, QList<qsizetype>> m_byFirstWord; // the last added first
};

} // namespace NtLinguistApp
