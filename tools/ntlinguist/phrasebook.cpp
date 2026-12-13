// MIT License - see LICENSE
#include "phrasebook.h"

#include "translator.h"

#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qsavefile.h>

namespace NtLinguistApp {

namespace {

QString escape(const QString &s) {
    QString out;
    out.reserve(s.size());
    for (const QChar c : s) {
        switch (c.unicode()) {
        case '&':
            out += QLatin1String("&amp;");
            break;
        case '<':
            out += QLatin1String("&lt;");
            break;
        case '>':
            out += QLatin1String("&gt;");
            break;
        case '"':
            out += QLatin1String("&quot;");
            break;
        case '\'':
            out += QLatin1String("&apos;");
            break;
        case '\t':
        case '\n':
        case '\r':
            out += c;
            break;
        default:
            if (c.unicode() < 0x20)
                out += QStringLiteral("&#%1;").arg(c.unicode());
            else
                out += c;
        }
    }
    return out;
}

// A locale name as Qt Linguist keeps it: what lupdate makes of it ("en" gives "en_US"), or the name as it is if that
// is none.
QString normalizedLocale(const QString &name) {
    const QString n = NtLinguist::localeName(name);
    return n.isEmpty() ? name : n;
}

// Whether `words` holds `part` one after the other somewhere.
bool containsRun(const QStringList &words, const QStringList &part) {
    if (part.isEmpty() || part.size() > words.size())
        return false;
    for (qsizetype i = 0; i + part.size() <= words.size(); ++i) {
        qsizetype k = 0;
        while (k < part.size() && words.at(i + k) == part.at(k))
            ++k;
        if (k == part.size())
            return true;
    }
    return false;
}

} // namespace

PhraseBook::PhraseBook(QObject *parent) : QObject(parent) {}

bool PhraseBook::load(const QString &fileName, QString *error) {
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("Cannot read from phrase book '%1'.").arg(fileName);
        return false;
    }
    NtLinguist::Translator t;
    NtLinguist::readQph(file.readAll(), &t, error);
    m_fileName = fileName;
    m_phrases.clear();
    for (const NtLinguist::Message &m : std::as_const(t.messages))
        m_phrases.append({m.sourceText, m.translations.value(0), m.comment});
    m_language = normalizedLocale(t.language);
    m_sourceLanguage = normalizedLocale(t.sourceLanguage);
    setModified(false);
    emit phrasesChanged();
    return true;
}

bool PhraseBook::save(const QString &fileName, QString *error) {
    const QString name = fileName.isEmpty() ? m_fileName : fileName;
    QString out = QStringLiteral("<!DOCTYPE QPH>\n<QPH");
    if (!m_sourceLanguage.isEmpty())
        out += QStringLiteral(" sourcelanguage=\"%1\"").arg(escape(m_sourceLanguage));
    if (!m_language.isEmpty())
        out += QStringLiteral(" language=\"%1\"").arg(escape(m_language));
    out += QLatin1String(">\n");
    for (const Phrase &p : std::as_const(m_phrases)) {
        out += QLatin1String("<phrase>\n    <source>") + escape(p.source) +
               QLatin1String("</source>\n    <target>") + escape(p.target) + QLatin1String("</target>\n");
        if (!p.definition.isEmpty())
            out += QLatin1String("    <definition>") + escape(p.definition) + QLatin1String("</definition>\n");
        out += QLatin1String("</phrase>\n");
    }
    out += QLatin1String("</QPH>\n");
    QSaveFile file(name);
    if (!file.open(QIODevice::WriteOnly) || file.write(out.toUtf8()) < 0 || !file.commit()) {
        if (error)
            *error = QStringLiteral("Cannot create phrase book '%1'.").arg(name);
        return false;
    }
    m_fileName = name;
    setModified(false);
    return true;
}

QString PhraseBook::friendlyName() const { return QFileInfo(m_fileName).fileName(); }

void PhraseBook::setLanguages(const QString &language, const QString &sourceLanguage) {
    if (language == m_language && sourceLanguage == m_sourceLanguage)
        return;
    m_language = language;
    m_sourceLanguage = sourceLanguage;
    setModified(true);
}

void PhraseBook::append(const Phrase &phrase) {
    m_phrases.append(phrase);
    setModified(true);
    emit phrasesChanged();
}

void PhraseBook::setPhrase(qsizetype index, const Phrase &phrase) {
    if (index < 0 || index >= m_phrases.size() || m_phrases.at(index) == phrase)
        return;
    m_phrases[index] = phrase;
    setModified(true);
    emit phrasesChanged();
}

void PhraseBook::remove(qsizetype index) {
    if (index < 0 || index >= m_phrases.size())
        return;
    m_phrases.removeAt(index);
    setModified(true);
    emit phrasesChanged();
}

void PhraseBook::setModified(bool modified) {
    if (modified == m_modified)
        return;
    m_modified = modified;
    emit modifiedChanged(modified);
}

QStringList phraseWords(const QString &text) {
    QStringList words;
    QString word;
    for (const QChar c : text) {
        if (c == u'&')
            continue;
        if (c.isLetterOrNumber() || c.isMark()) {
            word += c.toLower();
        } else if (!word.isEmpty()) {
            words.append(word);
            word.clear();
        }
    }
    if (!word.isEmpty())
        words.append(word);
    return words;
}

PhraseIndex::PhraseIndex(const QList<const PhraseBook *> &books) {
    for (const PhraseBook *book : books) {
        for (const Phrase &p : book->phrases()) {
            Entry e{phraseWords(p.source), p};
            if (e.words.isEmpty())
                continue;
            m_byFirstWord[e.words.first()].prepend(m_entries.size());
            m_entries.append(std::move(e));
        }
    }
}

QList<Phrase> PhraseIndex::matches(const QString &source) const {
    QList<Phrase> found;
    if (m_entries.isEmpty())
        return found;
    const QStringList words = phraseWords(source);
    for (const QString &w : words) {
        const auto it = m_byFirstWord.constFind(w);
        if (it == m_byFirstWord.constEnd())
            continue;
        for (qsizetype i : it.value())
            if (containsRun(words, m_entries.at(i).words))
                found.append(m_entries.at(i).phrase);
    }
    return found;
}

QString PhraseIndex::warning(const QString &source, const QStringList &translations) const {
    if (m_entries.isEmpty())
        return QString();
    const QStringList words = phraseWords(source);
    if (words.isEmpty())
        return QString();
    const auto it = m_byFirstWord.constFind(words.first());
    if (it == m_byFirstWord.constEnd())
        return QString();
    QStringList targets;
    for (qsizetype i : it.value())
        if (m_entries.at(i).words == words)
            targets.append(phraseWords(m_entries.at(i).phrase.target).join(QLatin1Char(' ')));
    if (targets.isEmpty())
        return QString();
    const QString translation = phraseWords(translations.join(QLatin1Char(' '))).join(QLatin1Char(' '));
    for (const QString &t : std::as_const(targets))
        if (translation.contains(t))
            return QString();
    return QStringLiteral("A phrase book suggestion for '%1' was ignored.").arg(words.first());
}

} // namespace NtLinguistApp
