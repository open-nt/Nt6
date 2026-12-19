// MIT License - see LICENSE
#include "qvirtualkeyboardinputcontext.h"
#include "qvirtualkeyboardinputcontext_p.h"
#include "qvirtualkeyboardlayouts_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qlocale.h>

#include <QtVirtualKeyboard/qvirtualkeyboardabstractinputmethod.h>
#include <QtVirtualKeyboard/qvirtualkeyboardinputengine.h>

#include <algorithm>

using InputMode = QVirtualKeyboardInputEngine::InputMode;

/*!
    \module NtVirtualKeyboard
    \title Nt Virtual Keyboard C++ Classes
    \brief An on-screen keyboard for touch screens, with input methods for languages of other scripts.
    \cmaketarget Nt::VirtualKeyboard

    Nt Virtual Keyboard is Qt Virtual Keyboard for programs written with Nt Widgets or Nt GUI. Link the module and
    set the environment variable \c QT_IM_MODULE to \c qtvirtualkeyboard, as with Qt; the keyboard shows at the
    bottom of the screen when a field that takes text gets the focus.

    QVirtualKeyboardInputContext is the state of the keyboard and of the text it types into,
    QVirtualKeyboardInputEngine takes the keys, and a QVirtualKeyboardAbstractInputMethod turns them into text.

    See \l{Using Nt Virtual Keyboard} for an introduction.
*/

/*!
    \class QVirtualKeyboardInputContext
    \inmodule NtVirtualKeyboard
    \since 6.0
    \brief The QVirtualKeyboardInputContext class is the state of the virtual keyboard and of the text it types into.

    The keyboard has one input context, which instance() returns while the keyboard is the input method of the
    program. It reads what the object with the focus has (surroundingText(), cursorPosition(), inputMethodHints())
    and sends it what the keyboard types: commit() adds text, setPreeditText() shows text that an input method
    composes, and sendKeyClick() sends a key, as the backspace or the enter key do.

    \code
    qputenv("QT_IM_MODULE", "qtvirtualkeyboard");
    QApplication app(argc, argv);
    ...
    if (auto *context = QVirtualKeyboardInputContext::instance())
        context->setActiveLocales({QStringLiteral("en_US"), QStringLiteral("ko_KR")});
    \endcode

    \differences
    Qt makes the input context for its keyboard in QML (the \c InputContext type), and has no instance(). The
    languages are set with Nt extensions of this class, setLocale(), setActiveLocales() and availableLocales(), in
    place of the \c VirtualKeyboardSettings type of QML; the environment variable \c NT_VIRTUALKEYBOARD_LOCALES (as
    \c{en_US,ko_KR}) gives the active ones at the start. There are no handles to select text, and so no
    \c selectionControlVisible, \c setSelectionOnFocusObject() or \c keyboardObserver.
    \enddifferences
*/

QVirtualKeyboardInputContext *QVirtualKeyboardInputContextPrivate::instance = nullptr;

QVirtualKeyboardInputContextPrivate::QVirtualKeyboardInputContextPrivate(QVirtualKeyboardInputContext *owner)
    : q(owner) {}

void QVirtualKeyboardInputContextPrivate::sendEvent(QEvent *event) {
    if (QObject *target = focus.data())
        QCoreApplication::sendEvent(target, event);
}

void QVirtualKeyboardInputContextPrivate::setFocusObject(QObject *object) {
    if (focus.data() == object) {
        update(Qt::ImQueryAll);
        return;
    }
    if (!preedit.isEmpty()) {
        // What is composed goes into the field that the user leaves.
        QInputMethodEvent event;
        event.setCommitString(preedit);
        sendEvent(&event);
        preedit.clear();
        preeditAttributes.clear();
        emit q->preeditTextChanged();
    }
    engine->resetInputMethod();
    focus = object;
    update(Qt::ImQueryAll);
    emit q->inputItemChanged();
}

void QVirtualKeyboardInputContextPrivate::update(Qt::InputMethodQueries queries) {
    QObject *object = focus.data();
    bool nowEnabled = false;
    Qt::InputMethodHints newHints;
    QString newSurrounding;
    QString newSelected;
    int newAnchor = 0;
    int newCursor = 0;
    QRectF newAnchorRect;
    QRectF newCursorRect;
    if (object) {
        QInputMethodQueryEvent query(queries | Qt::ImEnabled);
        QCoreApplication::sendEvent(object, &query);
        nowEnabled = query.value(Qt::ImEnabled).toBool();
        const auto read = [&query, queries](Qt::InputMethodQuery which, const auto &current, auto convert) {
            return queries.testFlag(which) ? convert(query.value(which)) : current;
        };
        newHints = read(Qt::ImHints, hints, [](const QVariant &v) {
            return Qt::InputMethodHints(static_cast<Qt::InputMethodHint>(v.toInt()));
        });
        newSurrounding = read(Qt::ImSurroundingText, surrounding, [](const QVariant &v) { return v.toString(); });
        newSelected = read(Qt::ImCurrentSelection, selected, [](const QVariant &v) { return v.toString(); });
        newCursor = read(Qt::ImCursorPosition, cursor, [](const QVariant &v) { return v.toInt(); });
        newAnchor = read(Qt::ImAnchorPosition, anchor,
                         [&newCursor](const QVariant &v) { return v.isValid() ? v.toInt() : newCursor; });
        newCursorRect = read(Qt::ImCursorRectangle, cursorRect, [](const QVariant &v) { return v.toRectF(); });
        newAnchorRect = read(Qt::ImAnchorRectangle, anchorRect,
                             [&newCursorRect](const QVariant &v) { return v.isValid() ? v.toRectF() : newCursorRect; });
    }
    if (!nowEnabled) {
        newHints = Qt::ImhNone;
        newSurrounding.clear();
        newSelected.clear();
        newAnchor = newCursor = 0;
        newAnchorRect = newCursorRect = QRectF();
    }
    // A field that takes text after one that does not, both empty, differs in this alone: it starts a sentence.
    const bool enabledChanged = nowEnabled != enabled;
    enabled = nowEnabled;
    const bool hintsChanged = newHints != hints;
    const bool textChanged = newSurrounding != surrounding;
    const bool cursorChanged = newCursor != cursor;
    const bool anchorChanged = newAnchor != anchor;
    const bool selectedChanged = newSelected != selected;
    const bool cursorRectChanged = newCursorRect != cursorRect;
    const bool anchorRectChanged = newAnchorRect != anchorRect;
    hints = newHints;
    surrounding = newSurrounding;
    selected = newSelected;
    cursor = newCursor;
    anchor = newAnchor;
    cursorRect = newCursorRect;
    anchorRect = newAnchorRect;
    if (hintsChanged) {
        emit q->inputMethodHintsChanged();
        updateInputMode();
    }
    if (textChanged)
        emit q->surroundingTextChanged();
    if (selectedChanged)
        emit q->selectedTextChanged();
    if (anchorChanged)
        emit q->anchorPositionChanged();
    if (cursorChanged)
        emit q->cursorPositionChanged();
    if (anchorRectChanged)
        emit q->anchorRectangleChanged();
    if (cursorRectChanged)
        emit q->cursorRectangleChanged();
    if (enabledChanged || hintsChanged || textChanged || cursorChanged)
        updateCase();
    if (textChanged || cursorChanged)
        engine->updateInputMethod();
}

void QVirtualKeyboardInputContextPrivate::reset() {
    if (!preedit.isEmpty()) {
        preedit.clear();
        preeditAttributes.clear();
        emit q->preeditTextChanged();
    }
    engine->resetInputMethod();
}

void QVirtualKeyboardInputContextPrivate::setShiftActive(bool active) {
    autoShift = false;
    if (shift == active)
        return;
    shift = active;
    emit q->shiftChanged();
    emit q->shiftActiveChanged();
    updateCase();
}

void QVirtualKeyboardInputContextPrivate::setCapsLockActive(bool active) {
    if (capsLock == active)
        return;
    capsLock = active;
    if (!active)
        setShiftActive(false);
    emit q->capsLockChanged();
    emit q->capsLockActiveChanged();
    updateCase();
}

void QVirtualKeyboardInputContextPrivate::typedCharacter() {
    if (shift && !capsLock) {
        shift = false;
        autoShift = false;
        emit q->shiftChanged();
        emit q->shiftActiveChanged();
    }
    updateCase();
}

bool QVirtualKeyboardInputContextPrivate::atSentenceStart() const {
    if (!preedit.isEmpty())
        return false;
    const QString before = surrounding.left(std::clamp(cursor, 0, static_cast<int>(surrounding.size())));
    if (before.trimmed().isEmpty())
        return true;
    if (!before.back().isSpace())
        return false;
    if (before.back() == QLatin1Char('\n'))
        return true;
    const QString text = before.trimmed();
    const QChar last = text.back();
    return last == QLatin1Char('.') || last == QLatin1Char('!') || last == QLatin1Char('?') || last == u'¿' ||
           last == u'¡';
}

void QVirtualKeyboardInputContextPrivate::updateCase() {
    const InputMode mode = engine->inputMode();
    const bool cased = mode == InputMode::Latin || mode == InputMode::Greek || mode == InputMode::Cyrillic;
    const bool wasShift = shift;
    const bool wasCaps = capsLock;
    if (hints & Qt::ImhUppercaseOnly) {
        capsLock = true;
        shift = true;
        autoShift = false;
    } else if (hints & Qt::ImhLowercaseOnly) {
        capsLock = false;
        shift = false;
        autoShift = false;
    } else if (!capsLock) {
        const Qt::InputMethodHints none = Qt::ImhNoAutoUppercase | Qt::ImhSensitiveData | Qt::ImhHiddenText |
                                          Qt::ImhEmailCharactersOnly | Qt::ImhUrlCharactersOnly | Qt::ImhDigitsOnly |
                                          Qt::ImhFormattedNumbersOnly | Qt::ImhDialableCharactersOnly;
        const bool wanted =
            cased && enabled && !(hints & none) && ((hints & Qt::ImhPreferUppercase) || atSentenceStart());
        if (wanted && !shift) {
            shift = true;
            autoShift = true;
        } else if (!wanted && autoShift) {
            shift = false;
            autoShift = false;
        }
    }
    if (shift != wasShift) {
        emit q->shiftChanged();
        emit q->shiftActiveChanged();
    }
    if (capsLock != wasCaps) {
        emit q->capsLockChanged();
        emit q->capsLockActiveChanged();
    }
    const bool upper = shift || capsLock;
    if (upper != uppercase) {
        uppercase = upper;
        emit q->uppercaseChanged();
    }
    if (QVirtualKeyboardAbstractInputMethod *method = engine->inputMethod())
        method->setTextCase(upper ? QVirtualKeyboardInputEngine::TextCase::Upper
                                  : QVirtualKeyboardInputEngine::TextCase::Lower);
}

void QVirtualKeyboardInputContextPrivate::updateInputMode() {
    const QtVirtualKeyboardPrivate::Language &language = QtVirtualKeyboardPrivate::language(locale);
    InputMode mode = latinMode ? InputMode::Latin : language.script;
    if (hints & (Qt::ImhLatinOnly | Qt::ImhEmailCharactersOnly | Qt::ImhUrlCharactersOnly))
        mode = InputMode::Latin;
    if (hints & Qt::ImhDialableCharactersOnly)
        mode = InputMode::Dialable;
    else if (hints & (Qt::ImhDigitsOnly | Qt::ImhFormattedNumbersOnly))
        mode = InputMode::Numeric;
    engine->setInputMode(mode);
}

void QVirtualKeyboardInputContextPrivate::setLatinMode(bool latin) {
    if (latinMode == latin)
        return;
    if (!preedit.isEmpty())
        q->commit();
    latinMode = latin;
    updateInputMode();
    updateCase();
}

/*!
    Constructs an input context with the given \a parent, with an input engine of its own. The keyboard of Nt
    Virtual Keyboard makes the one that it uses; instance() returns it.
*/
QVirtualKeyboardInputContext::QVirtualKeyboardInputContext(QObject *parent)
    : QObject(parent), d(std::make_unique<QVirtualKeyboardInputContextPrivate>(this)) {
    d->activeLocales = QtVirtualKeyboardPrivate::activeLanguagesFromEnvironment();
    const QString system = QtVirtualKeyboardPrivate::language(QLocale().name()).name;
    d->locale = d->activeLocales.contains(system) ? system : d->activeLocales.first();
    d->engine = new QVirtualKeyboardInputEngine(this);
    d->updateInputMode();
}

/*!
    Destroys the input context and its input engine.
*/
QVirtualKeyboardInputContext::~QVirtualKeyboardInputContext() {
    if (QVirtualKeyboardInputContextPrivate::instance == this)
        QVirtualKeyboardInputContextPrivate::instance = nullptr;
    delete d->engine;
    d->engine = nullptr;
}

/*!
    Returns the input context of the virtual keyboard, or \c nullptr when the virtual keyboard is not the input
    method of the program (\c QT_IM_MODULE is not \c qtvirtualkeyboard) or has not been asked for yet; the first
    QGuiApplication::inputMethod() call asks for it.
*/
QVirtualKeyboardInputContext *QVirtualKeyboardInputContext::instance() {
    return QVirtualKeyboardInputContextPrivate::instance;
}

/*!
    Returns \c true while the shift key is on.

    \sa isShiftActive()
*/
bool QVirtualKeyboardInputContext::isShift() const { return d->shift; }

/*!
    Returns \c true while the shift key is on, put on by the user or for the start of a sentence.
*/
bool QVirtualKeyboardInputContext::isShiftActive() const { return d->shift; }

/*!
    Returns \c true while caps lock is on.

    \sa isCapsLockActive()
*/
bool QVirtualKeyboardInputContext::isCapsLock() const { return d->capsLock; }

/*!
    Returns \c true while caps lock is on: the shift key was pressed twice, or the field takes capitals only.
*/
bool QVirtualKeyboardInputContext::isCapsLockActive() const { return d->capsLock; }

/*!
    Returns \c true while the keyboard types capital letters.
*/
bool QVirtualKeyboardInputContext::isUppercase() const { return d->uppercase; }

/*!
    Returns the position in surroundingText() of the end of the selection that is not at the cursor; with no
    selection, the cursor position.
*/
int QVirtualKeyboardInputContext::anchorPosition() const { return d->anchor; }

/*!
    Returns the position of the cursor in surroundingText().
*/
int QVirtualKeyboardInputContext::cursorPosition() const { return d->cursor; }

/*!
    Returns the hints of the object with the focus, which choose the keys the keyboard shows.
*/
Qt::InputMethodHints QVirtualKeyboardInputContext::inputMethodHints() const { return d->hints; }

/*!
    Returns the text that the input method composes, which the object with the focus shows at its cursor until it
    is committed.
*/
QString QVirtualKeyboardInputContext::preeditText() const { return d->preedit; }

/*!
    Shows \a text as the text that the input method composes, with the \a attributes for it; without attributes,
    the cursor is put at its end. With \a replaceLength, the \a replaceLength characters at \a replaceFrom from the
    cursor are taken out of the text first.
*/
void QVirtualKeyboardInputContext::setPreeditText(const QString &text, QList<QInputMethodEvent::Attribute> attributes,
                                                  int replaceFrom, int replaceLength) {
    if (attributes.isEmpty())
        attributes.append(QInputMethodEvent::Attribute(QInputMethodEvent::Cursor, static_cast<int>(text.size()), 1));
    QInputMethodEvent event(text, attributes);
    if (replaceLength > 0)
        event.setCommitString(QString(), replaceFrom, replaceLength);
    const bool changed = text != d->preedit;
    d->preedit = text;
    d->preeditAttributes = attributes;
    d->sendEvent(&event);
    if (changed)
        emit preeditTextChanged();
}

/*!
    Returns the attributes of the text that the input method composes.
*/
QList<QInputMethodEvent::Attribute> QVirtualKeyboardInputContext::preeditTextAttributes() const {
    return d->preeditAttributes;
}

/*!
    Returns the text of the object with the focus around the cursor; for a field, all of its text.
*/
QString QVirtualKeyboardInputContext::surroundingText() const { return d->surrounding; }

/*!
    Returns the selected text of the object with the focus.
*/
QString QVirtualKeyboardInputContext::selectedText() const { return d->selected; }

/*!
    Returns the rectangle of the anchor of the selection, in the coordinates of the object with the focus.
*/
QRectF QVirtualKeyboardInputContext::anchorRectangle() const { return d->anchorRect; }

/*!
    Returns the rectangle of the cursor, in the coordinates of the object with the focus.
*/
QRectF QVirtualKeyboardInputContext::cursorRectangle() const { return d->cursorRect; }

/*!
    Returns \c true while the keyboard moves in or out.
*/
bool QVirtualKeyboardInputContext::isAnimating() const { return d->animating; }

/*!
    Sets whether the keyboard moves in or out to \a animating.
*/
void QVirtualKeyboardInputContext::setAnimating(bool animating) {
    if (d->animating == animating)
        return;
    d->animating = animating;
    emit animatingChanged();
}

/*!
    Returns the language that the keyboard types in, as QLocale names it, as \c ko_KR.
*/
QString QVirtualKeyboardInputContext::locale() const { return d->locale; }

/*!
    Returns the object that the keyboard types into: the object with the focus, as a QLineEdit, or \c nullptr.
*/
QObject *QVirtualKeyboardInputContext::inputItem() const { return d->focus.data(); }

/*!
    Returns the input engine, which takes the keys of the keyboard.
*/
QVirtualKeyboardInputEngine *QVirtualKeyboardInputContext::inputEngine() const { return d->engine; }

/*!
    Makes the keyboard type in the language of \a locale, as \c ar_AR or \c ar; one that availableLocales() does not
    have is English. It is added to activeLocales() if it is not in them. This is an Nt extension.
*/
void QVirtualKeyboardInputContext::setLocale(const QString &locale) {
    const QString name = QtVirtualKeyboardPrivate::language(locale).name;
    if (!d->activeLocales.contains(name)) {
        d->activeLocales.append(name);
        emit activeLocalesChanged();
    }
    if (name == d->locale)
        return;
    if (!d->preedit.isEmpty())
        commit();
    d->locale = name;
    d->latinMode = false;
    d->updateInputMode();
    d->updateCase();
    emit localeChanged();
}

/*!
    Returns the languages that the language key goes through, in that order. This is an Nt extension.
*/
QStringList QVirtualKeyboardInputContext::activeLocales() const { return d->activeLocales; }

/*!
    Makes the language key go through \a locales, in that order; those that availableLocales() does not have are
    left out, and with none left, it goes through them all. The keyboard keeps its language if it is one of them, and
    takes the first otherwise. This is an Nt extension.
*/
void QVirtualKeyboardInputContext::setActiveLocales(const QStringList &locales) {
    QStringList active;
    for (const QString &each : locales) {
        const QString name = QtVirtualKeyboardPrivate::language(each).name;
        const QString code = each.section(QLatin1Char('_'), 0, 0).section(QLatin1Char('-'), 0, 0);
        if (name.section(QLatin1Char('_'), 0, 0).compare(code, Qt::CaseInsensitive) == 0 && !active.contains(name))
            active.append(name);
    }
    if (active.isEmpty())
        active = availableLocales();
    if (active != d->activeLocales) {
        d->activeLocales = active;
        emit activeLocalesChanged();
    }
    if (!active.contains(d->locale))
        setLocale(active.first());
}

/*!
    Returns the languages that the keyboard has. This is an Nt extension.
*/
QStringList QVirtualKeyboardInputContext::availableLocales() {
    QStringList names;
    for (const QtVirtualKeyboardPrivate::Language &each : QtVirtualKeyboardPrivate::languages())
        names.append(each.name);
    return names;
}

/*!
    Sends the object with the focus a press and a release of \a key, with \a text and \a modifiers, as a key of a
    hardware keyboard would. The keyboard sends its backspace, enter and arrow keys this way.
*/
void QVirtualKeyboardInputContext::sendKeyClick(int key, const QString &text, int modifiers) {
    const auto mods = Qt::KeyboardModifiers(static_cast<Qt::KeyboardModifier>(modifiers));
    QKeyEvent press(QEvent::KeyPress, key, mods, text);
    d->sendEvent(&press);
    QKeyEvent release(QEvent::KeyRelease, key, mods, text);
    d->sendEvent(&release);
}

/*!
    Commits the text that the input method composes: the object with the focus takes it as typed text.
*/
void QVirtualKeyboardInputContext::commit() {
    if (d->preedit.isEmpty())
        return;
    commit(d->preedit);
}

/*!
    Commits \a text to the object with the focus, in place of the text that the input method composes. With
    \a replaceLength, the \a replaceLength characters at \a replaceFrom from the cursor are replaced by it.
*/
void QVirtualKeyboardInputContext::commit(const QString &text, int replaceFrom, int replaceLength) {
    QInputMethodEvent event;
    event.setCommitString(text, replaceFrom, replaceLength);
    const bool had = !d->preedit.isEmpty();
    d->preedit.clear();
    d->preeditAttributes.clear();
    d->sendEvent(&event);
    if (had)
        emit preeditTextChanged();
}

/*!
    Takes away the text that the input method composes, without committing it.
*/
void QVirtualKeyboardInputContext::clear() {
    if (d->preedit.isEmpty())
        return;
    setPreeditText(QString(), {QInputMethodEvent::Attribute(QInputMethodEvent::Cursor, 0, 1)});
}
