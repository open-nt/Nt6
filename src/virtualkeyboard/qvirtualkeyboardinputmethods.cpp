// MIT License - see LICENSE
#include "qvirtualkeyboardinputmethods_p.h"

#include <QtVirtualKeyboard/qvirtualkeyboardinputcontext.h>

#include <array>
#include <utility>

namespace QtVirtualKeyboardPrivate {

namespace {

constexpr char16_t SyllableBase = 0xAC00;
constexpr int VowelCount = 21;
constexpr int FinalCount = 28;
constexpr char16_t FirstConsonant = 0x3131;
constexpr char16_t LastConsonant = 0x314E;
constexpr char16_t FirstVowel = 0x314F;
constexpr char16_t LastVowel = 0x3163;

// Index of each compatibility consonant (from U+3131) as an initial and as a final; -1 when it cannot be one.
constexpr std::array<int, 30> InitialIndex = {0,  1, -1, 2, -1, -1, 3,  4,  5,  -1, -1, -1, -1, -1, -1,
                                              -1, 6, 7,  8, -1, 9,  10, 11, 12, 13, 14, 15, 16, 17, 18};
constexpr std::array<int, 30> FinalIndex = {1,  2,  3,  4,  5,  6,  7,  -1, 8,  9,  10, 11, 12, 13, 14,
                                            15, 16, 17, -1, 18, 19, 20, 21, 22, -1, 23, 24, 25, 26, 27};

struct Pair {
    char16_t first;
    char16_t second;
    char16_t joined;
};

constexpr std::array<Pair, 11> CompoundFinals = {{
    {u'ㄱ', u'ㅅ', u'ㄳ'},
    {u'ㄴ', u'ㅈ', u'ㄵ'},
    {u'ㄴ', u'ㅎ', u'ㄶ'},
    {u'ㄹ', u'ㄱ', u'ㄺ'},
    {u'ㄹ', u'ㅁ', u'ㄻ'},
    {u'ㄹ', u'ㅂ', u'ㄼ'},
    {u'ㄹ', u'ㅅ', u'ㄽ'},
    {u'ㄹ', u'ㅌ', u'ㄾ'},
    {u'ㄹ', u'ㅍ', u'ㄿ'},
    {u'ㄹ', u'ㅎ', u'ㅀ'},
    {u'ㅂ', u'ㅅ', u'ㅄ'},
}};

constexpr std::array<Pair, 7> CompoundVowels = {{
    {u'ㅗ', u'ㅏ', u'ㅘ'},
    {u'ㅗ', u'ㅐ', u'ㅙ'},
    {u'ㅗ', u'ㅣ', u'ㅚ'},
    {u'ㅜ', u'ㅓ', u'ㅝ'},
    {u'ㅜ', u'ㅔ', u'ㅞ'},
    {u'ㅜ', u'ㅣ', u'ㅟ'},
    {u'ㅡ', u'ㅣ', u'ㅢ'},
}};

template <std::size_t N> QChar join(const std::array<Pair, N> &pairs, QChar first, QChar second) {
    for (const Pair &pair : pairs) {
        if (pair.first == first.unicode() && pair.second == second.unicode())
            return QChar(pair.joined);
    }
    return {};
}

std::pair<QChar, QChar> splitFinal(QChar final) {
    for (const Pair &pair : CompoundFinals) {
        if (pair.joined == final.unicode())
            return {QChar(pair.first), QChar(pair.second)};
    }
    return {final, QChar()};
}

int initialIndex(QChar c) { return HangulComposer::isConsonant(c) ? InitialIndex[c.unicode() - FirstConsonant] : -1; }

int finalIndex(QChar c) { return HangulComposer::isConsonant(c) ? FinalIndex[c.unicode() - FirstConsonant] : -1; }

} // namespace

bool HangulComposer::isJamo(QChar c) { return isConsonant(c) || isVowel(c); }

bool HangulComposer::isConsonant(QChar c) { return c.unicode() >= FirstConsonant && c.unicode() <= LastConsonant; }

bool HangulComposer::isVowel(QChar c) { return c.unicode() >= FirstVowel && c.unicode() <= LastVowel; }

QString HangulComposer::text(const State &state) {
    if (!state.l.isNull() && !state.v.isNull()) {
        const int l = initialIndex(state.l);
        const int v = state.v.unicode() - FirstVowel;
        const int t = state.t.isNull() ? 0 : finalIndex(state.t);
        return QString(QChar(static_cast<char16_t>(SyllableBase + (l * VowelCount + v) * FinalCount + t)));
    }
    if (!state.l.isNull())
        return QString(state.l);
    if (!state.v.isNull())
        return QString(state.v);
    return {};
}

QString HangulComposer::preedit() const { return text(m_state); }

void HangulComposer::clear() {
    m_state = {};
    m_history.clear();
}

QString HangulComposer::take() {
    QString done = preedit();
    clear();
    return done;
}

QString HangulComposer::startNew(const State &state) {
    QString done = preedit();
    m_history.clear();
    if (!state.l.isNull() && !state.v.isNull())
        m_history.append(State{state.l, {}, {}}); // backspace from the new syllable leaves its consonant
    m_state = state;
    return done;
}

HangulComposer::Result HangulComposer::input(QChar jamo) {
    Result result;
    if (!isJamo(jamo)) {
        result.commit = take() + jamo;
        return result;
    }
    const State before = m_state;
    if (isConsonant(jamo)) {
        if (initialIndex(jamo) < 0 && finalIndex(jamo) < 0) {
            result.commit = take() + jamo;
            return result;
        }
        if (m_state.l.isNull() && m_state.v.isNull()) {
            if (initialIndex(jamo) < 0) {
                result.commit = QString(jamo);
                return result;
            }
            m_history.append(before);
            m_state.l = jamo;
        } else if (m_state.l.isNull() || m_state.v.isNull()) {
            result.commit = startNew(State{initialIndex(jamo) >= 0 ? jamo : QChar(), {}, {}});
            if (m_state.l.isNull()) {
                result.commit += jamo;
            } else {
                m_history.append(State{});
            }
        } else if (m_state.t.isNull()) {
            if (finalIndex(jamo) >= 0) {
                m_history.append(before);
                m_state.t = jamo;
            } else {
                result.commit = startNew(State{jamo, {}, {}});
                m_history.append(State{});
            }
        } else if (const QChar compound = join(CompoundFinals, m_state.t, jamo); !compound.isNull()) {
            m_history.append(before);
            m_state.t = compound;
        } else {
            result.commit = startNew(State{jamo, {}, {}});
            m_history.append(State{});
        }
    } else {
        if (m_state.v.isNull()) {
            m_history.append(before);
            m_state.v = jamo;
        } else if (m_state.t.isNull()) {
            if (const QChar compound = join(CompoundVowels, m_state.v, jamo); !compound.isNull()) {
                m_history.append(before);
                m_state.v = compound;
            } else {
                result.commit = startNew(State{{}, jamo, {}});
                m_history.append(State{});
            }
        } else {
            // The final consonant, or the second part of a compound one, starts the next syllable.
            const auto [kept, moved] = splitFinal(m_state.t);
            QChar initial = moved;
            m_state.t = moved.isNull() ? QChar() : kept;
            if (moved.isNull())
                initial = kept;
            result.commit = startNew(State{initial, jamo, {}});
        }
    }
    result.preedit = preedit();
    return result;
}

bool HangulComposer::backspace() {
    if (isEmpty())
        return false;
    if (m_history.isEmpty()) {
        m_state = {};
        return true;
    }
    m_state = m_history.takeLast();
    return true;
}

QList<QVirtualKeyboardInputEngine::InputMode> PlainInputMethod::inputModes(const QString &locale) {
    Q_UNUSED(locale);
    using Mode = QVirtualKeyboardInputEngine::InputMode;
    return {Mode::Latin, Mode::Numeric, Mode::Dialable, Mode::Greek, Mode::Cyrillic, Mode::Arabic, Mode::Hebrew};
}

bool PlainInputMethod::setInputMode(const QString &locale, QVirtualKeyboardInputEngine::InputMode inputMode) {
    Q_UNUSED(locale);
    return inputModes(QString()).contains(inputMode);
}

bool PlainInputMethod::setTextCase(QVirtualKeyboardInputEngine::TextCase textCase) {
    Q_UNUSED(textCase);
    return true;
}

bool PlainInputMethod::keyEvent(Qt::Key key, const QString &text, Qt::KeyboardModifiers modifiers) {
    Q_UNUSED(key);
    QVirtualKeyboardInputContext *context = inputContext();
    if (!context || text.isEmpty() || !text.front().isPrint() ||
        (modifiers & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)))
        return false;
    context->commit(text);
    return true;
}

void PlainInputMethod::reset() {}

void PlainInputMethod::update() {}

QList<QVirtualKeyboardInputEngine::InputMode> HangulInputMethod::inputModes(const QString &locale) {
    Q_UNUSED(locale);
    return {QVirtualKeyboardInputEngine::InputMode::Hangul};
}

bool HangulInputMethod::setInputMode(const QString &locale, QVirtualKeyboardInputEngine::InputMode inputMode) {
    Q_UNUSED(locale);
    return inputMode == QVirtualKeyboardInputEngine::InputMode::Hangul;
}

bool HangulInputMethod::setTextCase(QVirtualKeyboardInputEngine::TextCase textCase) {
    Q_UNUSED(textCase);
    return true;
}

void HangulInputMethod::commitComposed() {
    QVirtualKeyboardInputContext *context = inputContext();
    const QString done = m_composer.take();
    if (context && !done.isEmpty())
        context->commit(done);
}

bool HangulInputMethod::keyEvent(Qt::Key key, const QString &text, Qt::KeyboardModifiers modifiers) {
    QVirtualKeyboardInputContext *context = inputContext();
    if (!context)
        return false;
    m_busy = true;
    bool used = false;
    if (key == Qt::Key_Backspace && m_composer.backspace()) {
        const QString preedit = m_composer.preedit();
        if (preedit.isEmpty())
            context->clear();
        else
            context->setPreeditText(preedit);
        used = true;
    } else if (text.size() == 1 && HangulComposer::isJamo(text.front()) &&
               !(modifiers & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
        const HangulComposer::Result result = m_composer.input(text.front());
        if (!result.commit.isEmpty())
            context->commit(result.commit);
        if (!result.preedit.isEmpty())
            context->setPreeditText(result.preedit);
        used = true;
    } else {
        commitComposed();
        if (!text.isEmpty() && text.front().isPrint() &&
            !(modifiers & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
            context->commit(text);
            used = true;
        }
    }
    m_busy = false;
    return used;
}

void HangulInputMethod::reset() { m_composer.clear(); }

void HangulInputMethod::update() {
    // The text or the cursor changed without the keyboard, as when the user taps elsewhere in the field: what is
    // composed is done.
    if (!m_busy && !m_composer.isEmpty())
        commitComposed();
}

} // namespace QtVirtualKeyboardPrivate
