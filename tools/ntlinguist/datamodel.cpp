// MIT License - see LICENSE
#include "datamodel.h"

#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qhash.h>
#include <QtCore/qlocale.h>
#include <QtCore/qset.h>

#include <algorithm>

namespace NtLinguistApp {

namespace {

QByteArray readFile(const QString &fileName, QString *error) {
    QFile f(fileName);
    if (!f.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("Cannot read from %1: %2").arg(QDir::toNativeSeparators(fileName), f.errorString());
        return {};
    }
    return f.readAll();
}

bool writeFile(const QString &fileName, const QByteArray &data, QString *error) {
    QFile f(fileName);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(data) != data.size()) {
        *error = QStringLiteral("Cannot write to %1: %2").arg(QDir::toNativeSeparators(fileName), f.errorString());
        return false;
    }
    return true;
}

} // namespace

bool DataModel::load(const QString &fileName, bool readOnly, QString *error) {
    const QByteArray data = readFile(fileName, error);
    if (!error->isEmpty())
        return false;
    NtLinguist::Translator t;
    if (!NtLinguist::readTs(data, &t, error)) {
        *error = QStringLiteral("Cannot read %1: %2").arg(QDir::toNativeSeparators(fileName), *error);
        return false;
    }
    m_translator = std::move(t);
    m_locations = m_translator.locations == NtLinguist::LocationMode::None ? NtLinguist::LocationMode::Absolute
                                                                           : m_translator.locations;
    m_fileName = QFileInfo(fileName).absoluteFilePath();
    m_readOnly = readOnly;
    m_modified = false;
    languageChanged();
    return true;
}

bool DataModel::save(const QString &fileName, QString *error) {
    const QString target = fileName.isEmpty() ? m_fileName : QFileInfo(fileName).absoluteFilePath();
    NtLinguist::TsOptions options;
    options.locations = m_locations;
    if (!writeFile(target, NtLinguist::writeTs(m_translator, options), error))
        return false;
    m_fileName = target;
    m_modified = false;
    return true;
}

bool DataModel::release(const QString &fileName, QString *error) const {
    NtLinguist::QmStats stats;
    return writeFile(fileName, NtLinguist::writeQm(m_translator, NtLinguist::QmOptions(), &stats), error);
}

void DataModel::setLanguages(const QString &language, const QString &sourceLanguage) {
    if (language == m_translator.language && sourceLanguage == m_translator.sourceLanguage)
        return;
    m_translator.language = language;
    m_translator.sourceLanguage = sourceLanguage;
    m_modified = true;
    languageChanged();
}

void DataModel::languageChanged() {
    m_forms = NtLinguist::numerusFormCount(language());
    m_singleForms = singleNumberForms(language());
    m_formNames = NtLinguist::numerusFormNames(language());
}

QString DataModel::languageName() const {
    const QLocale locale(language());
    if (language().isEmpty() || locale.language() == QLocale::C)
        return language();
    QString name = locale.nativeLanguageName();
    // The territory, for a language that more than one territory speaks.
    QSet<QLocale::Territory> territories;
    for (const QLocale &l : QLocale::matchingLocales(locale.language(), QLocale::AnyScript, QLocale::AnyTerritory))
        territories.insert(l.territory());
    if (territories.size() > 1)
        name += QStringLiteral(" (%1)").arg(locale.nativeTerritoryName());
    return name;
}

QString DataModel::englishLanguageName() const {
    const QLocale locale(language());
    return locale.language() == QLocale::C ? language() : QLocale::languageToString(locale.language());
}

State DataModel::state(const Message &m) {
    switch (m.type) {
    case Message::Type::Obsolete:
    case Message::Type::Vanished:
        return State::Obsolete;
    case Message::Type::Finished:
        return State::Finished;
    case Message::Type::Unfinished:
        break;
    }
    return m.isTranslationEmpty() ? State::Untranslated : State::Unfinished;
}

MultiDataModel::MultiDataModel(QObject *parent) : QObject(parent) {}

MultiDataModel::~MultiDataModel() { qDeleteAll(m_models); }

bool MultiDataModel::open(const QString &fileName, bool readOnly, QString *error) {
    const QString absolute = QFileInfo(fileName).absoluteFilePath();
    for (const DataModel *m : std::as_const(m_models)) {
        if (m->fileName() == absolute) {
            *error = QStringLiteral("File '%1' is already loaded.").arg(QDir::toNativeSeparators(fileName));
            return false;
        }
    }
    auto *model = new DataModel;
    error->clear();
    if (!model->load(fileName, readOnly, error)) {
        delete model;
        return false;
    }
    m_models.append(model);
    rebuild();
    emit modelsChanged();
    emit modifiedChanged();
    return true;
}

void MultiDataModel::close(int model) {
    delete m_models.takeAt(model);
    rebuild();
    emit modelsChanged();
    emit modifiedChanged();
}

void MultiDataModel::closeAll() {
    qDeleteAll(m_models);
    m_models.clear();
    rebuild();
    emit modelsChanged();
    emit modifiedChanged();
}

bool MultiDataModel::isModified() const {
    for (const DataModel *m : m_models)
        if (m->isModified())
            return true;
    return false;
}

void MultiDataModel::rebuild() {
    m_contexts.clear();
    QHash<QString, int> contextIndex;
    QList<QHash<QString, int>> messageIndex; // per context: "source\x1fcomment" to message
    for (int mi = 0; mi < m_models.size(); ++mi) {
        const QList<Message> &messages = m_models.at(mi)->translator().messages;
        for (qsizetype i = 0; i < messages.size(); ++i) {
            const Message &m = messages.at(i);
            auto c = contextIndex.constFind(m.context);
            int ci;
            if (c == contextIndex.cend()) {
                ci = int(m_contexts.size());
                contextIndex.insert(m.context, ci);
                MultiContext context;
                context.name = m.context;
                m_contexts.append(context);
                messageIndex.append(QHash<QString, int>());
            } else {
                ci = *c;
            }
            const QString key = m.sourceText + QChar(0x1f) + m.comment;
            QHash<QString, int> &index = messageIndex[ci];
            auto found = index.constFind(key);
            int msg;
            if (found == index.cend()) {
                msg = int(m_contexts[ci].messages.size());
                index.insert(key, msg);
                MultiMessage multi;
                multi.sourceText = m.sourceText;
                multi.comment = m.comment;
                m_contexts[ci].messages.append(multi);
            } else {
                msg = *found;
            }
            QList<qsizetype> &indexes = m_contexts[ci].messages[msg].indexes;
            while (indexes.size() < m_models.size())
                indexes.append(-1);
            if (indexes.at(mi) < 0) // a repetition in the same file keeps the first
                indexes[mi] = i;
        }
    }
    for (MultiContext &c : m_contexts)
        for (MultiMessage &m : c.messages)
            while (m.indexes.size() < m_models.size())
                m.indexes.append(-1);
}

Message *MultiDataModel::message(int context, int message, int model) const {
    const qsizetype i = m_contexts.at(context).messages.at(message).indexes.at(model);
    return i < 0 ? nullptr : &m_models.at(model)->translator().messages[i];
}

const Message *MultiDataModel::anyMessage(int context, int message) const {
    for (int m = 0; m < m_models.size(); ++m)
        if (const Message *found = this->message(context, message, m))
            return found;
    return nullptr;
}

State MultiDataModel::state(int context, int message, int model) const {
    const Message *m = this->message(context, message, model);
    return m ? DataModel::state(*m) : State::Absent;
}

State MultiDataModel::contextState(int context, int model) const {
    bool any = false;
    bool allObsolete = true;
    bool unfinished = false;
    for (int i = 0; i < m_contexts.at(context).messages.size(); ++i) {
        const State s = state(context, i, model);
        if (s == State::Absent)
            continue;
        any = true;
        if (s != State::Obsolete)
            allObsolete = false;
        if (s == State::Unfinished || s == State::Untranslated)
            unfinished = true;
    }
    if (!any)
        return State::Absent;
    if (allObsolete)
        return State::Obsolete;
    return unfinished ? State::Unfinished : State::Finished;
}

void MultiDataModel::setChecks(const Checks &checks) {
    m_checks = checks;
    emit checksChanged();
}

void MultiDataModel::setPhrases(const PhraseIndex &phrases) {
    m_phrases = phrases;
    emit checksChanged();
}

QStringList MultiDataModel::warnings(int context, int message, int model) const {
    const Message *m = this->message(context, message, model);
    if (!m)
        return QStringList();
    QStringList all = validate(*m, m_checks, m_models.at(model)->singleForms());
    using Type = Message::Type;
    if (m_checks.phraseMatches && !m_phrases.isEmpty() && m->type != Type::Obsolete && m->type != Type::Vanished &&
        !m->isTranslationEmpty()) {
        if (const QString w = m_phrases.warning(m->sourceText, m->translations); !w.isEmpty())
            all.append(w);
    }
    return all;
}

bool MultiDataModel::hasWarnings(int context, int message, int model) const {
    return !warnings(context, message, model).isEmpty();
}

bool MultiDataModel::contextHasWarnings(int context, int model) const {
    for (int i = 0; i < m_contexts.at(context).messages.size(); ++i)
        if (hasWarnings(context, i, model))
            return true;
    return false;
}

QList<MultiDataModel::Guess> MultiDataModel::guesses(int context, int message, int model, int limit) const {
    const Message *target = anyMessage(context, message);
    const State own = state(context, message, model);
    if (!target || own == State::Obsolete || limit <= 0)
        return {};
    struct Scored {
        double score;
        Guess guess;
    };
    QList<Scored> found;
    for (int c = 0; c < m_contexts.size(); ++c) {
        for (int i = 0; i < m_contexts.at(c).messages.size(); ++i) {
            const Message *m = this->message(c, i, model);
            if (!m || m->type == Message::Type::Unfinished || m->translations.isEmpty() ||
                m->translations.first().isEmpty())
                continue;
            const double score = similarity(target->sourceText, m->sourceText);
            if (score < kGuessThreshold)
                continue;
            const QString translation = m->translations.first().section(QChar(NtLinguist::kVariantSeparator), 0, 0);
            found.append({score, {c, i, m->sourceText.simplified(), translation}});
        }
    }
    std::stable_sort(found.begin(), found.end(), [](const Scored &a, const Scored &b) { return a.score > b.score; });
    QList<Guess> result;
    for (const Scored &s : found) {
        if (result.size() >= limit)
            break;
        result.append(s.guess);
    }
    return result;
}

bool MultiDataModel::isObsolete(int context, int message) const {
    for (int m = 0; m < m_models.size(); ++m) {
        const State s = state(context, message, m);
        if (s != State::Absent && s != State::Obsolete)
            return false;
    }
    return true;
}

bool MultiDataModel::isFinished(int context, int message) const {
    for (int m = 0; m < m_models.size(); ++m) {
        const State s = state(context, message, m);
        if (s == State::Unfinished || s == State::Untranslated)
            return false;
    }
    return true;
}

int MultiDataModel::finishedCount(int context) const {
    int n = 0;
    for (int i = 0; i < m_contexts.at(context).messages.size(); ++i)
        if (!isObsolete(context, i) && isFinished(context, i))
            ++n;
    return n;
}

int MultiDataModel::messageCount(int context) const {
    int n = 0;
    for (int i = 0; i < m_contexts.at(context).messages.size(); ++i)
        if (!isObsolete(context, i))
            ++n;
    return n;
}

int MultiDataModel::finishedCount() const {
    int n = 0;
    for (int c = 0; c < m_contexts.size(); ++c)
        n += finishedCount(c);
    return n;
}

int MultiDataModel::messageCount() const {
    int n = 0;
    for (int c = 0; c < m_contexts.size(); ++c)
        n += messageCount(c);
    return n;
}

void MultiDataModel::setTranslation(int context, int message, int model, int form, const QString &text) {
    Message *m = this->message(context, message, model);
    if (!m || m_models.at(model)->isReadOnly())
        return;
    const int forms = m->plural ? std::max(m_models.at(model)->formCount(), form + 1) : 1;
    while (m->translations.size() < forms)
        m->translations.append(QString());
    if (m->translations.at(form) == text)
        return;
    m->translations[form] = text;
    if (m->type == Message::Type::Finished)
        m->type = Message::Type::Unfinished;
    changed(context, message, model);
}

void MultiDataModel::setTranslatorComment(int context, int message, int model, const QString &text) {
    Message *m = this->message(context, message, model);
    if (!m || m_models.at(model)->isReadOnly() || m->translatorComment == text)
        return;
    m->translatorComment = text;
    changed(context, message, model);
}

void MultiDataModel::setFinished(int context, int message, int model, bool finished) {
    Message *m = this->message(context, message, model);
    if (!m || m_models.at(model)->isReadOnly())
        return;
    if (m->type != Message::Type::Finished && m->type != Message::Type::Unfinished)
        return;
    const Message::Type type = finished ? Message::Type::Finished : Message::Type::Unfinished;
    if (m->type == type)
        return;
    m->type = type;
    changed(context, message, model);
}

void MultiDataModel::changed(int context, int message, int model) {
    const bool was = isModified();
    m_models.at(model)->setModified(true);
    emit messageChanged(context, message);
    if (!was)
        emit modifiedChanged();
}

QString MultiDataModel::title() const {
    QStringList names;
    for (const DataModel *m : m_models)
        names.append(QDir::current().relativeFilePath(m->fileName()));
    if (names.size() < 2)
        return names.value(0);
    // The common start and end, once, what differs in braces; each cut where a word ends, so that "app_de" and
    // "app_dk" share "app_", and "a1" and "a12" nothing.
    const QString &first = names.first();
    qsizetype shortest = first.size();
    for (const QString &n : std::as_const(names))
        shortest = std::min(shortest, n.size());
    qsizetype prefix = 0;
    while (prefix < shortest) {
        bool same = true;
        for (const QString &n : std::as_const(names))
            same = same && n.at(prefix) == first.at(prefix);
        if (!same)
            break;
        ++prefix;
    }
    const auto prefixEnds = [&](qsizetype len) {
        if (len == 0 || !first.at(len - 1).isLetterOrNumber())
            return true;
        for (const QString &n : std::as_const(names))
            if (len < n.size() && n.at(len).isLetterOrNumber())
                return false;
        return true;
    };
    while (!prefixEnds(prefix))
        --prefix;
    qsizetype suffix = 0;
    while (suffix < shortest - prefix) {
        bool same = true;
        for (const QString &n : std::as_const(names))
            same = same && n.at(n.size() - 1 - suffix) == first.at(first.size() - 1 - suffix);
        if (!same)
            break;
        ++suffix;
    }
    const auto suffixStarts = [&](qsizetype len) {
        if (len == 0 || !first.at(first.size() - len).isLetterOrNumber())
            return true;
        for (const QString &n : std::as_const(names))
            if (len < n.size() && n.at(n.size() - len - 1).isLetterOrNumber())
                return false;
        return true;
    };
    while (!suffixStarts(suffix))
        --suffix;
    QStringList middles;
    for (const QString &n : std::as_const(names))
        middles.append(n.mid(prefix, n.size() - prefix - suffix));
    return first.left(prefix) + QLatin1Char('{') + middles.join(QLatin1Char(',')) + QLatin1Char('}') +
           first.right(suffix);
}

namespace {

// Adds the figures of `text` to the three counters.
void count(const QString &text, int *chars, int *charsWithSpaces, int *words) {
    bool inWord = false;
    for (const QChar c : text) {
        *charsWithSpaces += 1;
        if (!c.isSpace())
            *chars += 1;
        const bool word = c.isLetterOrNumber() || c.isMark() || c == u'_';
        if (word && !inWord)
            *words += 1;
        inWord = word;
    }
}

} // namespace

MultiDataModel::Statistics MultiDataModel::statistics() const {
    Statistics s;
    for (int c = 0; c < int(m_contexts.size()); ++c) {
        for (int i = 0; i < int(m_contexts.at(c).messages.size()); ++i) {
            const bool obsolete = isObsolete(c, i);
            if (!obsolete)
                count(m_contexts.at(c).messages.at(i).sourceText, &s.sourceChars, &s.sourceCharsWithSpaces,
                      &s.sourceWords);
            for (int model = 0; model < int(m_models.size()); ++model) {
                const Message *m = message(c, i, model);
                if (!m)
                    continue;
                ++s.messagesWithObsolete;
                if (m->type == Message::Type::Obsolete || m->type == Message::Type::Vanished)
                    continue;
                ++s.messages;
                const bool finished = m->type == Message::Type::Finished;
                const bool warned = hasWarnings(c, i, model);
                if (finished) {
                    ++s.finished;
                    s.finishedWithWarnings += warned ? 1 : 0;
                } else {
                    ++s.unfinished;
                    s.unfinishedWithWarnings += warned ? 1 : 0;
                }
                for (const QString &t : m->translations) {
                    if (finished)
                        count(t, &s.finishedChars, &s.finishedCharsWithSpaces, &s.finishedWords);
                    else
                        count(t, &s.unfinishedChars, &s.unfinishedCharsWithSpaces, &s.unfinishedWords);
                }
            }
        }
    }
    return s;
}

} // namespace NtLinguistApp
