// MIT License - see LICENSE
#include "qvirtualkeyboardinputcontext_p.h"
#include "qvirtualkeyboardinputmethods_p.h"

#include <QtVirtualKeyboard/qvirtualkeyboardabstractinputmethod.h>
#include <QtVirtualKeyboard/qvirtualkeyboardinputcontext.h>
#include <QtVirtualKeyboard/qvirtualkeyboardinputengine.h>
#include <QtVirtualKeyboard/qvirtualkeyboardselectionlistmodel.h>

namespace {
constexpr int RepeatDelay = 600;
constexpr int RepeatInterval = 50;
} // namespace

/*!
    \class QVirtualKeyboardInputEngine
    \inmodule NtVirtualKeyboard
    \since 6.0
    \brief The QVirtualKeyboardInputEngine class takes the keys of the virtual keyboard and gives them to the input
    method.

    The keyboard presses and releases its keys with virtualKeyPress() and virtualKeyRelease(); a key that is held
    down repeats. Each key goes to keyEvent() of the input method, and a key that the input method leaves alone goes
    to the object with the focus as a key event.

    The input mode, as InputMode::Hangul or InputMode::Numeric, follows the language and the hints of the field;
    the keyboard has an input method of its own for each mode, which setInputMethod() can replace.

    \differences
    The keyboard makes the engine with its input context; Qt has no public constructor either. The input methods for
    Chinese, Japanese, Thai and handwriting, and word prediction, are not there: inputModes() has Latin, Numeric,
    Dialable, Greek, Cyrillic, Arabic, Hebrew and Hangul.
    \enddifferences
*/

/*!
    \enum QVirtualKeyboardInputEngine::TextCase

    The case of the letters that the keyboard types.

    \value Lower Small letters.
    \value Upper Capital letters.
*/

/*!
    \enum QVirtualKeyboardInputEngine::InputMode

    The kind of text that the keyboard types.

    \value Latin Latin letters.
    \value Numeric Digits.
    \value Dialable Digits and the other characters of a phone number.
    \value Pinyin Chinese by pinyin; Nt has no input method for it.
    \value Cangjie Chinese by Cangjie; Nt has no input method for it.
    \value Zhuyin Chinese by Zhuyin; Nt has no input method for it.
    \value Hangul Korean syllables composed of jamo.
    \value Hiragana Japanese hiragana; Nt has no input method for it.
    \value Katakana Japanese katakana; Nt has no input method for it.
    \value FullwidthLatin Full-width Latin letters; Nt has no input method for it.
    \value Greek Greek letters.
    \value Cyrillic Cyrillic letters.
    \value Arabic Arabic letters.
    \value Hebrew Hebrew letters.
    \value ChineseHandwriting Chinese handwriting; Nt has no input method for it.
    \value JapaneseHandwriting Japanese handwriting; Nt has no input method for it.
    \value KoreanHandwriting Korean handwriting; Nt has no input method for it.
    \value Thai Thai letters; Nt has no input method for it.
    \value Stroke Chinese by strokes; Nt has no input method for it.
    \value Romaji Japanese by romaji; Nt has no input method for it.
    \value HiraganaFlick Japanese hiragana by flicks; Nt has no input method for it.
*/

/*!
    \enum QVirtualKeyboardInputEngine::PatternRecognitionMode

    How the input method recognises what the user draws.

    \value None No recognition.
    \value PatternRecognitionDisabled The same as None.
    \value Handwriting Handwriting recognition.
    \value HandwritingRecoginition The same as Handwriting, with the spelling of Qt.
*/

/*!
    \enum QVirtualKeyboardInputEngine::ReselectFlag

    The word that QVirtualKeyboardAbstractInputMethod::reselect() takes back.

    \value WordBeforeCursor The word that ends at the cursor.
    \value WordAfterCursor The word that starts at the cursor.
    \value WordAtCursor The word that the cursor is in.
*/

QVirtualKeyboardInputEngine::QVirtualKeyboardInputEngine(QVirtualKeyboardInputContext *parent)
    : QObject(parent), m_context(parent) {
    m_defaultMethod = new QtVirtualKeyboardPrivate::PlainInputMethod(this);
    m_defaultMethod->m_engine = this;
    m_hangulMethod = new QtVirtualKeyboardPrivate::HangulInputMethod(this);
    m_hangulMethod->m_engine = this;
    m_candidates = new QVirtualKeyboardSelectionListModel(this);
    connect(m_candidates, &QVirtualKeyboardSelectionListModel::countChanged, this, [this] { updateCandidateHint(); });
    m_repeat.setSingleShot(true);
    connect(&m_repeat, &QTimer::timeout, this, [this] { repeatKey(); });
}

/*!
    Destroys the input engine.
*/
QVirtualKeyboardInputEngine::~QVirtualKeyboardInputEngine() = default;

/*!
    Returns the input context that the engine belongs to.
*/
QVirtualKeyboardInputContext *QVirtualKeyboardInputEngine::inputContext() const { return m_context; }

/*!
    Presses \a key with \a text and \a modifiers. With \a repeat, the key repeats while it is held down. Returns
    \c true if the key was pressed; \c false when another key is held down.
*/
bool QVirtualKeyboardInputEngine::virtualKeyPress(Qt::Key key, const QString &text, Qt::KeyboardModifiers modifiers,
                                                  bool repeat) {
    if (m_activeKey != Qt::Key_unknown && m_activeKey != key)
        return false;
    m_repeat.stop();
    m_activeText = text;
    m_activeModifiers = modifiers;
    m_repeated = false;
    if (m_activeKey != key) {
        m_activeKey = key;
        emit activeKeyChanged(key);
    }
    if (repeat)
        m_repeat.start(RepeatDelay);
    return true;
}

/*!
    Lets go of the key that is held down without clicking it, as when the finger slides off the keyboard.
*/
void QVirtualKeyboardInputEngine::virtualKeyCancel() {
    m_repeat.stop();
    if (m_activeKey == Qt::Key_unknown)
        return;
    m_activeKey = Qt::Key_unknown;
    emit activeKeyChanged(m_activeKey);
}

/*!
    Releases \a key, which clicks it with \a text and \a modifiers unless it has been repeating. Returns \c true if
    \a key was the key held down.
*/
bool QVirtualKeyboardInputEngine::virtualKeyRelease(Qt::Key key, const QString &text, Qt::KeyboardModifiers modifiers) {
    if (key != m_activeKey)
        return false;
    m_repeat.stop();
    m_activeKey = Qt::Key_unknown;
    emit activeKeyChanged(m_activeKey);
    if (!m_repeated)
        sendKey(key, text, modifiers, false);
    if (m_previousKey != key) {
        m_previousKey = key;
        emit previousKeyChanged(key);
    }
    return true;
}

/*!
    Clicks \a key with \a text and \a modifiers, as a press and a release. Returns \c true if the key was clicked;
    \c false when another key is held down.
*/
bool QVirtualKeyboardInputEngine::virtualKeyClick(Qt::Key key, const QString &text, Qt::KeyboardModifiers modifiers) {
    if (m_activeKey != Qt::Key_unknown)
        return false;
    sendKey(key, text, modifiers, false);
    if (m_previousKey != key) {
        m_previousKey = key;
        emit previousKeyChanged(key);
    }
    return true;
}

/*!
    Returns the key that is held down, or Qt::Key_unknown.
*/
Qt::Key QVirtualKeyboardInputEngine::activeKey() const { return m_activeKey; }

/*!
    Returns the key that was held down before, or Qt::Key_unknown.
*/
Qt::Key QVirtualKeyboardInputEngine::previousKey() const { return m_previousKey; }

/*!
    Returns the input method that takes the keys: the one that setInputMethod() set, or else the keyboard's own for
    the input mode.
*/
QVirtualKeyboardAbstractInputMethod *QVirtualKeyboardInputEngine::inputMethod() const {
    if (m_method)
        return m_method.data();
    return m_mode == InputMode::Hangul ? m_hangulMethod : m_defaultMethod;
}

/*!
    Makes \a inputMethod take the keys; \c nullptr goes back to the keyboard's own input methods. The engine does
    not take ownership of \a inputMethod.
*/
void QVirtualKeyboardInputEngine::setInputMethod(QVirtualKeyboardAbstractInputMethod *inputMethod) {
    if (m_method.data() == inputMethod)
        return;
    QVirtualKeyboardAbstractInputMethod *previous = this->inputMethod();
    m_method = inputMethod;
    if (inputMethod)
        inputMethod->m_engine = this;
    attachInputMethod(previous);
}

/*!
    Returns the input modes that the input method has for the language of the keyboard, as values of InputMode.
*/
QList<int> QVirtualKeyboardInputEngine::inputModes() const {
    QList<int> modes;
    for (InputMode mode : inputMethod()->inputModes(m_context->locale()))
        modes.append(static_cast<int>(mode));
    return modes;
}

/*!
    Returns the input mode.
*/
QVirtualKeyboardInputEngine::InputMode QVirtualKeyboardInputEngine::inputMode() const { return m_mode; }

/*!
    Sets the input mode to \a inputMode. The keyboard sets it for its language and for the hints of the field.
*/
void QVirtualKeyboardInputEngine::setInputMode(InputMode inputMode) {
    if (m_mode == inputMode)
        return;
    QVirtualKeyboardAbstractInputMethod *previous = inputMethod();
    m_mode = inputMode;
    if (previous == inputMethod())
        previous->setInputMode(m_context->locale(), inputMode);
    else
        attachInputMethod(previous);
    emit inputModeChanged();
}

/*!
    Returns the model of the words that the input method offers.
*/
QVirtualKeyboardSelectionListModel *QVirtualKeyboardInputEngine::wordCandidateListModel() const { return m_candidates; }

/*!
    Returns \c true while the input method offers words, so that the keyboard shows them.
*/
bool QVirtualKeyboardInputEngine::wordCandidateListVisibleHint() const { return m_candidateHint; }

/*!
    Returns the pattern recognition modes of the input method, as values of PatternRecognitionMode.
*/
QList<int> QVirtualKeyboardInputEngine::patternRecognitionModes() const {
    QList<int> modes;
    for (PatternRecognitionMode mode : inputMethod()->patternRecognitionModes())
        modes.append(static_cast<int>(mode));
    return modes;
}

void QVirtualKeyboardInputEngine::repeatKey() {
    if (m_activeKey == Qt::Key_unknown)
        return;
    m_repeated = true;
    sendKey(m_activeKey, m_activeText, m_activeModifiers, true);
    m_repeat.start(RepeatInterval);
}

void QVirtualKeyboardInputEngine::updateCandidateHint() {
    const bool hint = m_candidates->count() > 0;
    if (hint == m_candidateHint)
        return;
    m_candidateHint = hint;
    emit wordCandidateListVisibleHintChanged();
}

void QVirtualKeyboardInputEngine::sendKey(Qt::Key key, const QString &text, Qt::KeyboardModifiers modifiers,
                                          bool repeat) {
    QVirtualKeyboardAbstractInputMethod *method = inputMethod();
    if (!method->keyEvent(key, text, modifiers))
        m_context->sendKeyClick(key, text, static_cast<int>(modifiers));
    emit virtualKeyClicked(key, text, modifiers, repeat);
    if (!text.isEmpty() && text.front().isPrint())
        QVirtualKeyboardInputContextPrivate::get(m_context)->typedCharacter();
}

void QVirtualKeyboardInputEngine::resetInputMethod() {
    inputMethod()->reset();
    emit inputMethodReset();
}

void QVirtualKeyboardInputEngine::updateInputMethod() {
    inputMethod()->update();
    emit inputMethodUpdate();
}

void QVirtualKeyboardInputEngine::attachInputMethod(QVirtualKeyboardAbstractInputMethod *previous) {
    QVirtualKeyboardAbstractInputMethod *current = inputMethod();
    if (current == previous)
        return;
    if (previous) {
        m_context->commit();
        previous->reset();
    }
    current->setInputMode(m_context->locale(), m_mode);
    current->setTextCase(m_context->isUppercase() ? TextCase::Upper : TextCase::Lower);
    const bool candidates =
        current->selectionLists().contains(QVirtualKeyboardSelectionListModel::Type::WordCandidateList);
    m_candidates->setDataSource(candidates ? current : nullptr,
                                QVirtualKeyboardSelectionListModel::Type::WordCandidateList);
    emit inputMethodChanged();
    emit inputModesChanged();
    emit patternRecognitionModesChanged();
}
