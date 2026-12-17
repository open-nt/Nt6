// MIT License - see LICENSE
#pragma once

// The state of QVirtualKeyboardInputContext, which the keyboard and the input methods of Nt Virtual Keyboard share.
// Not part of the API.

#include <QtCore/qlist.h>
#include <QtCore/qpointer.h>
#include <QtCore/qrect.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtGui/qevent.h>
#include <QtVirtualKeyboard/qvirtualkeyboardinputcontext.h>
#include <QtVirtualKeyboard/qvirtualkeyboardinputengine.h>

class QVirtualKeyboardInputContextPrivate {
public:
    explicit QVirtualKeyboardInputContextPrivate(QVirtualKeyboardInputContext *owner);

    static QVirtualKeyboardInputContextPrivate *get(QVirtualKeyboardInputContext *context) { return context->d.get(); }

    // The object with the focus changed to `object`: what is composed goes to the one before.
    void setFocusObject(QObject *object);
    // Reads `queries` of the object with the focus, and tells what changed.
    void update(Qt::InputMethodQueries queries);
    // The text changed in a way that the input method did not do: what it composes is dropped.
    void reset();
    // Sends `event` to the object with the focus.
    void sendEvent(QEvent *event);

    void setShiftActive(bool active);
    void setCapsLockActive(bool active);
    // A key typed a character: shift is let go unless caps lock is on, and the case is worked out again.
    void typedCharacter();
    // Whether the text at the cursor starts a sentence, for the capital letter that starts one.
    bool atSentenceStart() const;
    // Works out the case again, after the text, the hints or the input mode changed.
    void updateCase();
    // The input modes for the hints and the language, and the one to type in.
    void updateInputMode();
    // The mode key: Latin letters in a language of another script, or its own letters again.
    void setLatinMode(bool latin);

    QVirtualKeyboardInputContext *q;
    QVirtualKeyboardInputEngine *engine = nullptr;
    QPointer<QObject> focus;
    bool enabled = false; // the object with the focus takes text

    QString preedit;
    QList<QInputMethodEvent::Attribute> preeditAttributes;

    Qt::InputMethodHints hints;
    QString surrounding;
    QString selected;
    int anchor = 0;
    int cursor = 0;
    QRectF anchorRect;
    QRectF cursorRect;

    bool shift = false;     // the shift key is on
    bool capsLock = false;  // caps lock is on
    bool autoShift = false; // shift was put on for the start of a sentence
    bool uppercase = false;
    bool animating = false;

    QString locale;
    QStringList activeLocales;
    QVirtualKeyboardInputEngine::InputMode scriptMode = QVirtualKeyboardInputEngine::InputMode::Latin;
    bool latinMode = false; // the mode key chose Latin letters in a language of another script

    static QVirtualKeyboardInputContext *instance;
};
