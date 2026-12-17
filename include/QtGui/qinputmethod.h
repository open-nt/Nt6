// MIT License - see LICENSE
#pragma once

#include <QtCore/qlocale.h>
#include <QtCore/qnamespace.h>
#include <QtCore/qobject.h>
#include <QtCore/qrect.h>
#include <QtCore/qvariant.h>

class QInputMethod : public QObject {
    Q_OBJECT
    Q_PROPERTY(QRectF cursorRectangle READ cursorRectangle NOTIFY cursorRectangleChanged)
    Q_PROPERTY(QRectF keyboardRectangle READ keyboardRectangle NOTIFY keyboardRectangleChanged)
    Q_PROPERTY(bool visible READ isVisible NOTIFY visibleChanged)
    Q_PROPERTY(bool animating READ isAnimating NOTIFY animatingChanged)
    Q_PROPERTY(QLocale locale READ locale NOTIFY localeChanged)
    Q_PROPERTY(Qt::LayoutDirection inputDirection READ inputDirection NOTIFY inputDirectionChanged)
public:
    enum Action { Click, ContextMenu };
    Q_ENUM(Action)

    QRectF cursorRectangle() const;
    QRectF keyboardRectangle() const;
    QRectF inputItemRectangle() const { return m_itemRect; }
    void setInputItemRectangle(const QRectF &rect) { m_itemRect = rect; }
    bool isVisible() const;
    void setVisible(bool visible);
    bool isAnimating() const;
    QLocale locale() const;
    Qt::LayoutDirection inputDirection() const;

    static QVariant queryFocusObject(Qt::InputMethodQuery query, const QVariant &argument);

public slots:
    void show() { setVisible(true); }
    void hide() { setVisible(false); }
    void update(Qt::InputMethodQueries queries);
    void reset();
    void commit();
    void invokeAction(QInputMethod::Action a, int cursorPosition);

signals:
    /*!
        This signal is emitted when the input panel is shown or hidden.
    */
    void visibleChanged() { emitSignal(&QInputMethod::visibleChanged); }
    /*!
        This signal is emitted when the cursor rectangle of the object with the focus changes, as update() tells.
    */
    void cursorRectangleChanged() { emitSignal(&QInputMethod::cursorRectangleChanged); }
    /*!
        This signal is emitted when the rectangle of the input panel changes.
    */
    void keyboardRectangleChanged() { emitSignal(&QInputMethod::keyboardRectangleChanged); }
    /*!
        This signal is emitted when the input panel starts or stops moving.
    */
    void animatingChanged() { emitSignal(&QInputMethod::animatingChanged); }
    /*!
        This signal is emitted when the input method types in another language.
    */
    void localeChanged() { emitSignal(&QInputMethod::localeChanged); }
    /*!
        This signal is emitted when the direction of the text the input method types changes to \a newDirection.
    */
    void inputDirectionChanged(Qt::LayoutDirection newDirection) {
        emitSignal(&QInputMethod::inputDirectionChanged, newDirection);
    }

private:
    friend class QGuiApplication;
    explicit QInputMethod(QObject *parent);
    QRectF m_itemRect;
    bool m_visible = false;
};
