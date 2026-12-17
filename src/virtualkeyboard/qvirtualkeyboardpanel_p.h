// MIT License - see LICENSE
#pragma once

// The window of the keys of Nt Virtual Keyboard, at the bottom of the screen. Not part of the API.

#include "qvirtualkeyboardlayouts_p.h"

#include <QtCore/qelapsedtimer.h>
#include <QtCore/qlist.h>
#include <QtCore/qrect.h>
#include <QtCore/qtimer.h>
#include <QtGui/qrasterwindow.h>

class QPainter;
class QScreen;
class QVirtualKeyboardInputContext;

namespace QtVirtualKeyboardPrivate {

class Panel : public QRasterWindow {
public:
    explicit Panel(QVirtualKeyboardInputContext *context);
    ~Panel() override;

    // Places the panel at the bottom of `screen` and shows it.
    void open(QScreen *screen);
    void close();
    // Where the panel is on the screen while it shows.
    QRect keyboardRect() const;
    // The page for the hints of the field that has the focus.
    void resetPage();

    // For the tests: the rectangle of the first key that types `text`, or that is of `kind`.
    QRectF keyRect(const QString &text) const;
    QRectF keyRect(KeyKind kind) const;

protected:
    void paintEvent(QPaintEvent *event) override;
    void touchEvent(QTouchEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    struct Placed {
        Key key;
        QRectF rect;
    };

    void rebuild();
    void place();
    int preferredHeight(const QRect &screen) const;
    QString textOf(const Key &key) const;
    static Qt::Key codeOf(const Key &key, const QString &text);
    int keyAt(const QPointF &point) const;
    int candidateAt(const QPointF &point) const;
    QRectF candidateStrip() const;

    void press(const QPointF &point);
    void move(const QPointF &point);
    void release(const QPointF &point);
    void cancel();
    void openAlternatives();
    void act(const Key &key);
    void tapShift();

    void drawKey(QPainter &painter, const Placed &placed, bool down) const;
    void drawIcon(QPainter &painter, KeyKind kind, const QRectF &rect, const QColor &color) const;
    void drawAlternatives(QPainter &painter) const;
    void drawCandidates(QPainter &painter) const;

    QVirtualKeyboardInputContext *m_context;
    Page m_page = Page::Letters;
    Layout m_layout;
    QList<Placed> m_keys;
    QRect m_screen;
    int m_rowHeight = 48;

    int m_down = -1;              // the key under the finger, or -1
    int m_touch = -1;             // the touch point that holds it, or -1 for the mouse
    bool m_downCharacter = false; // the engine has the key pressed
    int m_candidateDown = -1;
    QTimer m_hold;              // a key held down offers its alternatives
    QStringList m_alternatives; // shown over the row of the key, the first being its own text
    QRectF m_alternativesRect;
    int m_alternative = -1;
    QElapsedTimer m_shiftTapped; // a second tap on shift soon after the first is caps lock
};

} // namespace QtVirtualKeyboardPrivate
