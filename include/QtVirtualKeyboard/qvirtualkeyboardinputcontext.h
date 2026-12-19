// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qnamespace.h>
#include <QtCore/qobject.h>
#include <QtCore/qrect.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtGui/qevent.h>

#include <memory>

class QVirtualKeyboardInputEngine;
class QVirtualKeyboardInputContextPrivate;

class QVirtualKeyboardInputContext : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool shift READ isShift NOTIFY shiftChanged)
    Q_PROPERTY(bool shiftActive READ isShiftActive NOTIFY shiftActiveChanged)
    Q_PROPERTY(bool capsLock READ isCapsLock NOTIFY capsLockChanged)
    Q_PROPERTY(bool capsLockActive READ isCapsLockActive NOTIFY capsLockActiveChanged)
    Q_PROPERTY(bool uppercase READ isUppercase NOTIFY uppercaseChanged)
    Q_PROPERTY(int anchorPosition READ anchorPosition NOTIFY anchorPositionChanged)
    Q_PROPERTY(int cursorPosition READ cursorPosition NOTIFY cursorPositionChanged)
    Q_PROPERTY(Qt::InputMethodHints inputMethodHints READ inputMethodHints NOTIFY inputMethodHintsChanged)
    Q_PROPERTY(QString preeditText READ preeditText WRITE setPreeditText NOTIFY preeditTextChanged)
    Q_PROPERTY(QString surroundingText READ surroundingText NOTIFY surroundingTextChanged)
    Q_PROPERTY(QString selectedText READ selectedText NOTIFY selectedTextChanged)
    Q_PROPERTY(QRectF anchorRectangle READ anchorRectangle NOTIFY anchorRectangleChanged)
    Q_PROPERTY(QRectF cursorRectangle READ cursorRectangle NOTIFY cursorRectangleChanged)
    Q_PROPERTY(bool animating READ isAnimating WRITE setAnimating NOTIFY animatingChanged)
    Q_PROPERTY(QString locale READ locale NOTIFY localeChanged)
    Q_PROPERTY(QObject *inputItem READ inputItem NOTIFY inputItemChanged)
    Q_PROPERTY(QVirtualKeyboardInputEngine *inputEngine READ inputEngine CONSTANT)

public:
    explicit QVirtualKeyboardInputContext(QObject *parent = nullptr);
    ~QVirtualKeyboardInputContext() override;

    static QVirtualKeyboardInputContext *instance();

    bool isShift() const;
    bool isShiftActive() const;
    bool isCapsLock() const;
    bool isCapsLockActive() const;
    bool isUppercase() const;
    int anchorPosition() const;
    int cursorPosition() const;
    Qt::InputMethodHints inputMethodHints() const;
    QString preeditText() const;
    void setPreeditText(const QString &text, QList<QInputMethodEvent::Attribute> attributes = {}, int replaceFrom = 0,
                        int replaceLength = 0);
    QList<QInputMethodEvent::Attribute> preeditTextAttributes() const;
    QString surroundingText() const;
    QString selectedText() const;
    QRectF anchorRectangle() const;
    QRectF cursorRectangle() const;
    bool isAnimating() const;
    void setAnimating(bool animating);
    QString locale() const;
    QObject *inputItem() const;
    QVirtualKeyboardInputEngine *inputEngine() const;

    void setLocale(const QString &locale);
    QStringList activeLocales() const;
    void setActiveLocales(const QStringList &locales);
    static QStringList availableLocales();

    Q_INVOKABLE void sendKeyClick(int key, const QString &text, int modifiers = 0);
    Q_INVOKABLE void commit();
    Q_INVOKABLE void commit(const QString &text, int replaceFrom = 0, int replaceLength = 0);
    Q_INVOKABLE void clear();

signals:
    /*!
        This signal is emitted when the text that the input method composes changes.
    */
    void preeditTextChanged() { emitSignal(&QVirtualKeyboardInputContext::preeditTextChanged); }
    /*!
        This signal is emitted when the hints of the object with the focus change.
    */
    void inputMethodHintsChanged() { emitSignal(&QVirtualKeyboardInputContext::inputMethodHintsChanged); }
    /*!
        This signal is emitted when the text around the cursor changes.
    */
    void surroundingTextChanged() { emitSignal(&QVirtualKeyboardInputContext::surroundingTextChanged); }
    /*!
        This signal is emitted when the selected text changes.
    */
    void selectedTextChanged() { emitSignal(&QVirtualKeyboardInputContext::selectedTextChanged); }
    /*!
        This signal is emitted when the anchor of the selection moves.
    */
    void anchorPositionChanged() { emitSignal(&QVirtualKeyboardInputContext::anchorPositionChanged); }
    /*!
        This signal is emitted when the cursor moves.
    */
    void cursorPositionChanged() { emitSignal(&QVirtualKeyboardInputContext::cursorPositionChanged); }
    /*!
        This signal is emitted when the rectangle of the anchor of the selection changes.
    */
    void anchorRectangleChanged() { emitSignal(&QVirtualKeyboardInputContext::anchorRectangleChanged); }
    /*!
        This signal is emitted when the rectangle of the cursor changes.
    */
    void cursorRectangleChanged() { emitSignal(&QVirtualKeyboardInputContext::cursorRectangleChanged); }
    /*!
        This signal is emitted when the shift key is pressed or released.
    */
    void shiftChanged() { emitSignal(&QVirtualKeyboardInputContext::shiftChanged); }
    /*!
        This signal is emitted when the shift key becomes active or inactive.
    */
    void shiftActiveChanged() { emitSignal(&QVirtualKeyboardInputContext::shiftActiveChanged); }
    /*!
        This signal is emitted when caps lock is turned on or off.
    */
    void capsLockChanged() { emitSignal(&QVirtualKeyboardInputContext::capsLockChanged); }
    /*!
        This signal is emitted when caps lock becomes active or inactive.
    */
    void capsLockActiveChanged() { emitSignal(&QVirtualKeyboardInputContext::capsLockActiveChanged); }
    /*!
        This signal is emitted when the keyboard starts or stops typing capital letters.
    */
    void uppercaseChanged() { emitSignal(&QVirtualKeyboardInputContext::uppercaseChanged); }
    /*!
        This signal is emitted when the keyboard starts or stops moving.
    */
    void animatingChanged() { emitSignal(&QVirtualKeyboardInputContext::animatingChanged); }
    /*!
        This signal is emitted when the keyboard types in another language.
    */
    void localeChanged() { emitSignal(&QVirtualKeyboardInputContext::localeChanged); }
    /*!
        This signal is emitted when the languages that the language key goes through change.
    */
    void activeLocalesChanged() { emitSignal(&QVirtualKeyboardInputContext::activeLocalesChanged); }
    /*!
        This signal is emitted when the object that the keyboard types into changes.
    */
    void inputItemChanged() { emitSignal(&QVirtualKeyboardInputContext::inputItemChanged); }

private:
    friend class QVirtualKeyboardInputContextPrivate;
    std::unique_ptr<QVirtualKeyboardInputContextPrivate> d;
};
