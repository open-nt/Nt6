// MIT License - see LICENSE
#pragma once

#include <QtCore/qflags.h>
#include <QtCore/qlist.h>
#include <QtCore/qnamespace.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qstring.h>
#include <QtCore/qtimer.h>

class QVirtualKeyboardInputContext;
class QVirtualKeyboardAbstractInputMethod;
class QVirtualKeyboardSelectionListModel;

class QVirtualKeyboardInputEngine : public QObject {
    Q_OBJECT
    Q_PROPERTY(Qt::Key activeKey READ activeKey NOTIFY activeKeyChanged)
    Q_PROPERTY(Qt::Key previousKey READ previousKey NOTIFY previousKeyChanged)
    Q_PROPERTY(QVirtualKeyboardAbstractInputMethod *inputMethod READ inputMethod WRITE setInputMethod NOTIFY
                   inputMethodChanged)
    Q_PROPERTY(QList<int> inputModes READ inputModes NOTIFY inputModesChanged)
    Q_PROPERTY(InputMode inputMode READ inputMode WRITE setInputMode NOTIFY inputModeChanged)
    Q_PROPERTY(QList<int> patternRecognitionModes READ patternRecognitionModes NOTIFY patternRecognitionModesChanged)
    Q_PROPERTY(QVirtualKeyboardSelectionListModel *wordCandidateListModel READ wordCandidateListModel NOTIFY
                   wordCandidateListModelChanged)
    Q_PROPERTY(
        bool wordCandidateListVisibleHint READ wordCandidateListVisibleHint NOTIFY wordCandidateListVisibleHintChanged)

public:
    enum class TextCase { Lower, Upper };
    Q_ENUM(TextCase)

    enum class InputMode {
        Latin,
        Numeric,
        Dialable,
        Pinyin,
        Cangjie,
        Zhuyin,
        Hangul,
        Hiragana,
        Katakana,
        FullwidthLatin,
        Greek,
        Cyrillic,
        Arabic,
        Hebrew,
        ChineseHandwriting,
        JapaneseHandwriting,
        KoreanHandwriting,
        Thai,
        Stroke,
        Romaji,
        HiraganaFlick
    };
    Q_ENUM(InputMode)

    enum class PatternRecognitionMode {
        None,
        PatternRecognitionDisabled = None,
        Handwriting,
        HandwritingRecoginition = Handwriting
    };
    Q_ENUM(PatternRecognitionMode)

    enum class ReselectFlag { WordBeforeCursor = 0x1, WordAfterCursor = 0x2, WordAtCursor = 0x3 };
    Q_DECLARE_FLAGS(ReselectFlags, ReselectFlag)
    Q_FLAG(ReselectFlags)

    ~QVirtualKeyboardInputEngine() override;

    QVirtualKeyboardInputContext *inputContext() const;
    Q_INVOKABLE bool virtualKeyPress(Qt::Key key, const QString &text, Qt::KeyboardModifiers modifiers, bool repeat);
    Q_INVOKABLE void virtualKeyCancel();
    Q_INVOKABLE bool virtualKeyRelease(Qt::Key key, const QString &text, Qt::KeyboardModifiers modifiers);
    Q_INVOKABLE bool virtualKeyClick(Qt::Key key, const QString &text, Qt::KeyboardModifiers modifiers);

    Qt::Key activeKey() const;
    Qt::Key previousKey() const;

    QVirtualKeyboardAbstractInputMethod *inputMethod() const;
    void setInputMethod(QVirtualKeyboardAbstractInputMethod *inputMethod);

    QList<int> inputModes() const;
    InputMode inputMode() const;
    void setInputMode(InputMode inputMode);

    QVirtualKeyboardSelectionListModel *wordCandidateListModel() const;
    bool wordCandidateListVisibleHint() const;

    QList<int> patternRecognitionModes() const;

signals:
    /*!
        This signal is emitted when a key is clicked: \a key with its \a text and \a modifiers, and \a isAutoRepeat
        when the key is held down and repeats.
    */
    void virtualKeyClicked(Qt::Key key, const QString &text, Qt::KeyboardModifiers modifiers, bool isAutoRepeat) {
        emitSignal(&QVirtualKeyboardInputEngine::virtualKeyClicked, key, text, modifiers, isAutoRepeat);
    }
    /*!
        This signal is emitted when the key that is held down changes to \a key.
    */
    void activeKeyChanged(Qt::Key key) { emitSignal(&QVirtualKeyboardInputEngine::activeKeyChanged, key); }
    /*!
        This signal is emitted when the key that was held down before changes to \a key.
    */
    void previousKeyChanged(Qt::Key key) { emitSignal(&QVirtualKeyboardInputEngine::previousKeyChanged, key); }
    /*!
        This signal is emitted when the input method changes.
    */
    void inputMethodChanged() { emitSignal(&QVirtualKeyboardInputEngine::inputMethodChanged); }
    /*!
        This signal is emitted when the input method is to forget the text that it composes.
    */
    void inputMethodReset() { emitSignal(&QVirtualKeyboardInputEngine::inputMethodReset); }
    /*!
        This signal is emitted when the input method is to take in that the text or the cursor changed.
    */
    void inputMethodUpdate() { emitSignal(&QVirtualKeyboardInputEngine::inputMethodUpdate); }
    /*!
        This signal is emitted when the input modes that the input method has change.
    */
    void inputModesChanged() { emitSignal(&QVirtualKeyboardInputEngine::inputModesChanged); }
    /*!
        This signal is emitted when the input mode changes.
    */
    void inputModeChanged() { emitSignal(&QVirtualKeyboardInputEngine::inputModeChanged); }
    /*!
        This signal is emitted when the pattern recognition modes change.
    */
    void patternRecognitionModesChanged() { emitSignal(&QVirtualKeyboardInputEngine::patternRecognitionModesChanged); }
    /*!
        This signal is emitted when the model of the word candidates changes.
    */
    void wordCandidateListModelChanged() { emitSignal(&QVirtualKeyboardInputEngine::wordCandidateListModelChanged); }
    /*!
        This signal is emitted when the input method asks for the list of word candidates to show or to go.
    */
    void wordCandidateListVisibleHintChanged() {
        emitSignal(&QVirtualKeyboardInputEngine::wordCandidateListVisibleHintChanged);
    }

private:
    friend class QVirtualKeyboardInputContext;
    friend class QVirtualKeyboardInputContextPrivate;
    friend class QVirtualKeyboardAbstractInputMethod;
    explicit QVirtualKeyboardInputEngine(QVirtualKeyboardInputContext *parent);
    void repeatKey();
    void updateCandidateHint();
    void sendKey(Qt::Key key, const QString &text, Qt::KeyboardModifiers modifiers, bool repeat);
    void resetInputMethod();
    void updateInputMethod();
    void attachInputMethod(QVirtualKeyboardAbstractInputMethod *previous);

    QVirtualKeyboardInputContext *m_context;
    QPointer<QVirtualKeyboardAbstractInputMethod> m_method;
    QVirtualKeyboardAbstractInputMethod *m_defaultMethod = nullptr;
    QVirtualKeyboardAbstractInputMethod *m_hangulMethod = nullptr;
    QVirtualKeyboardSelectionListModel *m_candidates = nullptr;
    InputMode m_mode = InputMode::Latin;
    Qt::Key m_activeKey = Qt::Key_unknown;
    Qt::Key m_previousKey = Qt::Key_unknown;
    QString m_activeText;
    Qt::KeyboardModifiers m_activeModifiers;
    QTimer m_repeat;
    bool m_repeated = false;
    bool m_candidateHint = false;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QVirtualKeyboardInputEngine::ReselectFlags)
