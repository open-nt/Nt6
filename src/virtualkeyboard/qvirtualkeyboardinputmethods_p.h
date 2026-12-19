// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtVirtualKeyboard/qvirtualkeyboardabstractinputmethod.h>

namespace QtVirtualKeyboardPrivate {

// Composes Korean syllables from the jamo of the 2-set (dubeolsik) keyboard, as Unicode compatibility jamo
// (U+3131 to U+3163), into the precomposed syllables of U+AC00 to U+D7A3.
class HangulComposer {
public:
    struct Result {
        QString commit;  // text that is done, to commit before the preedit
        QString preedit; // the syllable that is composed
    };

    static bool isJamo(QChar c);
    static bool isConsonant(QChar c);
    static bool isVowel(QChar c);

    Result input(QChar jamo);
    // Takes back the last jamo; returns false when there was nothing to take back.
    bool backspace();
    QString preedit() const;
    bool isEmpty() const { return m_state.l.isNull() && m_state.v.isNull(); }
    void clear();
    // Returns the text that is composed and forgets it.
    QString take();

private:
    struct State {
        QChar l; // initial consonant
        QChar v; // vowel
        QChar t; // final consonant, which may be a compound one
    };
    static QString text(const State &state);
    QString startNew(const State &state);

    State m_state;
    QList<State> m_history;
};

// Commits the text of each key; leaves the keys without text to the engine.
class PlainInputMethod : public QVirtualKeyboardAbstractInputMethod {
public:
    using QVirtualKeyboardAbstractInputMethod::QVirtualKeyboardAbstractInputMethod;
    QList<QVirtualKeyboardInputEngine::InputMode> inputModes(const QString &locale) override;
    bool setInputMode(const QString &locale, QVirtualKeyboardInputEngine::InputMode inputMode) override;
    bool setTextCase(QVirtualKeyboardInputEngine::TextCase textCase) override;
    bool keyEvent(Qt::Key key, const QString &text, Qt::KeyboardModifiers modifiers) override;
    void reset() override;
    void update() override;
};

// Composes Korean syllables as the user types jamo.
class HangulInputMethod : public QVirtualKeyboardAbstractInputMethod {
public:
    using QVirtualKeyboardAbstractInputMethod::QVirtualKeyboardAbstractInputMethod;
    QList<QVirtualKeyboardInputEngine::InputMode> inputModes(const QString &locale) override;
    bool setInputMode(const QString &locale, QVirtualKeyboardInputEngine::InputMode inputMode) override;
    bool setTextCase(QVirtualKeyboardInputEngine::TextCase textCase) override;
    bool keyEvent(Qt::Key key, const QString &text, Qt::KeyboardModifiers modifiers) override;
    void reset() override;
    void update() override;

private:
    void commitComposed();
    HangulComposer m_composer;
    bool m_busy = false;
};

} // namespace QtVirtualKeyboardPrivate
