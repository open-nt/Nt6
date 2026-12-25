// MIT License - see LICENSE
#pragma once

#include <QtCore/qrect.h>
#include <QtCore/qsize.h>
#include <QtCore/qstring.h>
#include <QtGui/qpixmap.h>

class QScreen;

// What a platform plugin tells Nt about one screen. QGuiApplication wraps it in a QScreen.
class QPlatformScreen {
public:
    virtual ~QPlatformScreen();

    virtual QRect geometry() const = 0;
    virtual QRect availableGeometry() const { return geometry(); }
    virtual int depth() const { return 32; }
    virtual QString name() const { return QString(); }
    virtual QSizeF physicalSize() const;
    virtual qreal logicalDpiX() const { return 96.0; }
    virtual qreal logicalDpiY() const { return 96.0; }
    // Pixels per unit of window coordinates.
    virtual qreal devicePixelRatio() const { return 1.0; }
    // How many times a second the screen is redrawn. 60 where the platform does not say.
    virtual qreal refreshRate() const { return 60.0; }
    // What the screen shows of the native window `window` (its winId()), or of this whole screen when `window` is 0:
    // the rectangle at (x, y) of the given size in window coordinates, where a negative width or height reaches to
    // the right or bottom edge. The pixmap has the device pixel ratio of what was grabbed. Null where the platform
    // cannot read the screen, which is the default.
    virtual QPixmap grabWindow(quintptr window, int x, int y, int width, int height) const {
        (void)window;
        (void)x;
        (void)y;
        (void)width;
        (void)height;
        return QPixmap();
    }

    QScreen *screen() const { return m_screen; }

private:
    friend class QScreen;
    QScreen *m_screen = nullptr;
};
