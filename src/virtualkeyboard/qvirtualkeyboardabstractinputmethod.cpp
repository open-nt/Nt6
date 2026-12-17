// MIT License - see LICENSE
#include <QtVirtualKeyboard/qvirtualkeyboardabstractinputmethod.h>
#include <QtVirtualKeyboard/qvirtualkeyboardinputcontext.h>

/*!
    \class QVirtualKeyboardAbstractInputMethod
    \inmodule NtVirtualKeyboard
    \since 6.0
    \brief The QVirtualKeyboardAbstractInputMethod class is the base of the input methods, which turn the keys of the
    virtual keyboard into text.

    The input engine gives each key that the user clicks to keyEvent() of its input method. The input method types
    with the input context: QVirtualKeyboardInputContext::setPreeditText() for the text that it composes and
    QVirtualKeyboardInputContext::commit() for the text that it is done with. It returns \c false for a key that it
    leaves alone, and the engine then sends that key to the object with the focus as a key event.

    The keyboard has input methods of its own for the languages it has, as the one that composes Korean syllables.
    Set another one with QVirtualKeyboardInputEngine::setInputMethod().

    \code
    class ShoutingInputMethod : public QVirtualKeyboardAbstractInputMethod {
    public:
        QList<QVirtualKeyboardInputEngine::InputMode> inputModes(const QString &) override {
            return {QVirtualKeyboardInputEngine::InputMode::Latin};
        }
        bool setInputMode(const QString &, QVirtualKeyboardInputEngine::InputMode) override { return true; }
        bool setTextCase(QVirtualKeyboardInputEngine::TextCase) override { return true; }
        bool keyEvent(Qt::Key, const QString &text, Qt::KeyboardModifiers) override {
            if (text.isEmpty() || !text.front().isPrint())
                return false;
            inputContext()->commit(text.toUpper());
            return true;
        }
        void reset() override {}
        void update() override {}
    };
    \endcode

    \differences
    Qt also has input methods written in QML; Nt has these C++ ones only.
    \enddifferences
*/

/*!
    Constructs an input method with the given \a parent.
*/
QVirtualKeyboardAbstractInputMethod::QVirtualKeyboardAbstractInputMethod(QObject *parent) : QObject(parent) {}

/*!
    Destroys the input method.
*/
QVirtualKeyboardAbstractInputMethod::~QVirtualKeyboardAbstractInputMethod() = default;

/*!
    Returns the input context that the input method types with, or \c nullptr when there is no keyboard.
*/
QVirtualKeyboardInputContext *QVirtualKeyboardAbstractInputMethod::inputContext() const {
    QVirtualKeyboardInputEngine *engine = inputEngine();
    return engine ? engine->inputContext() : nullptr;
}

/*!
    Returns the input engine that gives the input method its keys, or \c nullptr when there is no keyboard.
*/
QVirtualKeyboardInputEngine *QVirtualKeyboardAbstractInputMethod::inputEngine() const {
    if (m_engine)
        return m_engine;
    QVirtualKeyboardInputContext *context = QVirtualKeyboardInputContext::instance();
    return context ? context->inputEngine() : nullptr;
}

/*!
    \fn QList<QVirtualKeyboardInputEngine::InputMode> QVirtualKeyboardAbstractInputMethod::inputModes(const QString &locale)

    Returns the input modes that the input method has for the language of \a locale.
*/

/*!
    \fn bool QVirtualKeyboardAbstractInputMethod::setInputMode(const QString &locale, QVirtualKeyboardInputEngine::InputMode inputMode)

    Makes the input method type in \a inputMode for the language of \a locale. Returns \c true if it can.
*/

/*!
    \fn bool QVirtualKeyboardAbstractInputMethod::setTextCase(QVirtualKeyboardInputEngine::TextCase textCase)

    Tells the input method that the keyboard types letters in \a textCase. Returns \c true if it takes it in.
*/

/*!
    \fn bool QVirtualKeyboardAbstractInputMethod::keyEvent(Qt::Key key, const QString &text, Qt::KeyboardModifiers modifiers)

    Takes the \a key that the user clicked, with its \a text and \a modifiers. Returns \c true when the input method
    used the key, and \c false to have the engine send it to the object with the focus.
*/

/*!
    \fn void QVirtualKeyboardAbstractInputMethod::reset()

    Makes the input method forget the text that it composes, as when the focus moves; the input context has taken
    the text away.
*/

/*!
    \fn void QVirtualKeyboardAbstractInputMethod::update()

    Tells the input method that the text or the cursor of the object with the focus changed without it. An input
    method that composes text usually commits it here.
*/

/*!
    Returns the selection lists that the input method has; by default none.
*/
QList<QVirtualKeyboardSelectionListModel::Type> QVirtualKeyboardAbstractInputMethod::selectionLists() { return {}; }

/*!
    Returns the number of items in the selection list \a type; by default 0.
*/
int QVirtualKeyboardAbstractInputMethod::selectionListItemCount(QVirtualKeyboardSelectionListModel::Type type) {
    Q_UNUSED(type);
    return 0;
}

/*!
    Returns the data for \a role of the item at \a index in the selection list \a type; by default nothing.
*/
QVariant QVirtualKeyboardAbstractInputMethod::selectionListData(QVirtualKeyboardSelectionListModel::Type type,
                                                                QVirtualKeyboardSelectionListModel::Role role,
                                                                int index) {
    Q_UNUSED(type);
    Q_UNUSED(role);
    Q_UNUSED(index);
    return {};
}

/*!
    Takes the item at \a index of the selection list \a type that the user selected; by default nothing.
*/
void QVirtualKeyboardAbstractInputMethod::selectionListItemSelected(QVirtualKeyboardSelectionListModel::Type type,
                                                                    int index) {
    Q_UNUSED(type);
    Q_UNUSED(index);
}

/*!
    Removes the item at \a index from the selection list \a type, as a word from a dictionary of the user. Returns
    \c true if it was removed; by default \c false.
*/
bool QVirtualKeyboardAbstractInputMethod::selectionListRemoveItem(QVirtualKeyboardSelectionListModel::Type type,
                                                                  int index) {
    Q_UNUSED(type);
    Q_UNUSED(index);
    return false;
}

/*!
    Returns the pattern recognition modes, as handwriting, that the input method has; by default none.
*/
QList<QVirtualKeyboardInputEngine::PatternRecognitionMode>
QVirtualKeyboardAbstractInputMethod::patternRecognitionModes() const {
    return {};
}

/*!
    Takes the word at \a cursorPosition back into the text that the input method composes, by \a reselectFlags.
    Returns \c true if it did; by default \c false.
*/
bool QVirtualKeyboardAbstractInputMethod::reselect(int cursorPosition,
                                                   const QVirtualKeyboardInputEngine::ReselectFlags &reselectFlags) {
    Q_UNUSED(cursorPosition);
    Q_UNUSED(reselectFlags);
    return false;
}

/*!
    Takes a click at \a cursorPosition in the text that the input method composes. Returns \c true if it used the
    click; by default \c false.
*/
bool QVirtualKeyboardAbstractInputMethod::clickPreeditText(int cursorPosition) {
    Q_UNUSED(cursorPosition);
    return false;
}
