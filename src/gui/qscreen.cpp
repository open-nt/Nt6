// MIT License - see LICENSE
#include <QtGui/qscreen.h>

#include <QtGui/qguiapplication.h>

#include "qpa/qplatformscreen_p.h"

/*!
    \class QScreen
    \brief The QScreen class is used to query screen properties.

    A screen is a monitor. QGuiApplication::primaryScreen() returns the main one
    and QGuiApplication::screens() all of them. Windows are created on a screen.

    \differences
    The geometry, depth, resolution, device pixel ratio and refresh rate are available. There is no
    orientation, manufacturer or model. refreshRate() and grabWindow() are implemented by the windows
    platform only: elsewhere the rate is 60 and the grabbed pixmap is null. There is no
    \c refreshRateChanged() signal.
    \enddifferences

    \sa QGuiApplication, QWindow
*/

QScreen::QScreen(QPlatformScreen *screen) : m_platform(screen) { screen->m_screen = this; }

/*!
    Destroys the screen object.
*/
QScreen::~QScreen() {
    if (m_platform)
        m_platform->m_screen = nullptr;
}

/*!
    Returns the name of the screen, such as \c{"DP-1"}.
*/
QString QScreen::name() const { return m_platform->name(); }

/*!
    Returns the number of bits per pixel.
*/
int QScreen::depth() const { return m_platform->depth(); }

/*!
    Returns the size of the screen in pixels.

    \sa geometry()
*/
QSize QScreen::size() const { return m_platform->geometry().size(); }

/*!
    Returns the geometry of the screen in pixels.

    \sa size(), availableGeometry()
*/
QRect QScreen::geometry() const { return m_platform->geometry(); }

/*!
    Returns the part of the screen that windows can use, which excludes
    panels and docks when the platform reports them.

    \sa geometry()
*/
QRect QScreen::availableGeometry() const { return m_platform->availableGeometry(); }

/*!
    Returns the size of the screen in millimeters.
*/
QSizeF QScreen::physicalSize() const { return m_platform->physicalSize(); }

/*!
    Returns the number of logical dots per inch in the horizontal direction.

    \sa logicalDotsPerInch()
*/
qreal QScreen::logicalDotsPerInchX() const { return m_platform->logicalDpiX(); }

/*!
    Returns the number of logical dots per inch in the vertical direction.

    \sa logicalDotsPerInch()
*/
qreal QScreen::logicalDotsPerInchY() const { return m_platform->logicalDpiY(); }

/*!
    Returns the average of the horizontal and vertical logical dots per inch.
*/
qreal QScreen::logicalDotsPerInch() const { return (logicalDotsPerInchX() + logicalDotsPerInchY()) / 2.0; }

/*!
    Returns the number of physical dots per inch, computed from the size in
    pixels and in millimeters.
*/
qreal QScreen::physicalDotsPerInch() const {
    const QSizeF mm = physicalSize();
    if (mm.width() <= 0.0 || mm.height() <= 0.0)
        return logicalDotsPerInch();
    const QSize px = size();
    return (px.width() / mm.width() + px.height() / mm.height()) * 25.4 / 2.0;
}

/*!
    Returns the number of pixels of the screen that one unit of window coordinates covers. It is
    1 on an ordinary screen and 2 on one with twice the usual density. The xcb platform takes it
    from the \c Xft.dpi resource, or from the \c QT_SCALE_FACTOR environment variable.

    A QWindow, a QScreen and a QWidget measure in these units, whereas a QImage counts pixels.
*/
qreal QScreen::devicePixelRatio() const { return m_platform->devicePixelRatio(); }

/*!
    Returns the approximate vertical refresh rate of the screen in Hz: how many times a second it is redrawn.

    \differences
    Only the windows platform asks the system. Every other platform returns 60, as Qt does when a screen does
    not tell its rate.
    \enddifferences

    \sa grabWindow()
*/
qreal QScreen::refreshRate() const { return m_platform->refreshRate(); }

/*!
    Creates and returns a pixmap constructed by grabbing the contents of the given \a window restricted by
    QRect(\a x, \a y, \a width, \a height). If \a window is 0, then the entire screen will be grabbed.

    The arguments (\a{x}, \a{y}) specify the offset in the window, whereas (\a{width}, \a{height}) specify the
    area to be copied. If \a width is negative, the function copies everything to the right border of the window.
    If \a height is negative, the function copies everything to the bottom of the window.

    The offset and size arguments are specified in device independent pixels. The returned pixmap may be larger
    than the requested size when grabbing from a high-DPI screen. Call QPixmap::devicePixelRatio() to determine
    if this is the case.

    The window system identifier (\c WId) can be retrieved using the QWidget::winId() or QWindow::winId()
    function.

    The grab reads what is on the screen, not what the window would paint: windows that lie over the grabbed
    one are in the pixmap too, and the parts of the window that are off the screen are not. To get the
    contents of a widget whatever covers it, use QWidget::grab().

    \warning Grabbing the screen can be refused by the system, for privacy. The pixmap is then null.

    \differences
    Only the windows platform grabs. Every other platform returns a null pixmap.
    \enddifferences

    \sa QWidget::grab(), QPixmap::devicePixelRatio(), refreshRate()
*/
QPixmap QScreen::grabWindow(WId window, int x, int y, int width, int height) {
    return m_platform->grabWindow(window, x, y, width, height);
}

/*!
    \since 6.0

    Returns the screens of the virtual desktop that this screen is part of: all screens, this one among them.
*/
QList<QScreen *> QScreen::virtualSiblings() const { return QGuiApplication::screens(); }

/*!
    \since 6.0

    Returns the geometry of the virtual desktop: the rectangle around all screens.
*/
QRect QScreen::virtualGeometry() const {
    QRect all = geometry();
    for (const QScreen *screen : virtualSiblings())
        all = all.united(screen->geometry());
    return all;
}

/*!
    \fn QSize QScreen::virtualSize() const
    \since 6.0

    Returns the size of the virtual desktop.
*/

/*!
    \since 6.0

    Returns the rectangle around the available geometries of all screens.
*/
QRect QScreen::availableVirtualGeometry() const {
    QRect all = availableGeometry();
    for (const QScreen *screen : virtualSiblings())
        all = all.united(screen->availableGeometry());
    return all;
}

/*!
    \fn QSize QScreen::availableVirtualSize() const
    \since 6.0

    Returns the size of the available virtual desktop.
*/

#include "moc_qscreen.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
