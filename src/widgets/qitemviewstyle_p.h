// MIT License - see LICENSE
#pragma once

#include <QtGui/qcolor.h>
#include <QtGui/qpalette.h>
#include <QtCore/qrect.h>
#include <QtWidgets/qproxystyle.h>
#include <QtWidgets/qstyle.h>

class QDialog;
class QFrame;
class QPainter;
class QWidget;

// What the item views, their delegate and QFrame ask a style that draws their selections, frames and sidebars itself:
// NtAdwaita and the Fluent style do. A view asks itemViewStyle() for its style, and draws as Qt does when that is null.
class QItemViewStyleHooks {
public:
    virtual ~QItemViewStyleHooks() = default;

    // Draws a frame that the style has a look of its own for (a card, a line, a sidebar, a raised or sunken box or
    // panel), and tells whether it did. QFrame asks.
    virtual bool drawFrame(QPainter *painter, const QFrame *frame) const = 0;
    // Draws the background of a selected row or cell of the item view `view`, and returns the color of its text. The
    // views and the delegate ask, as they draw selections themselves.
    virtual QColor drawSelectedRow(QPainter *painter, const QRect &rect, const QPalette &palette,
                                   const QWidget *view) const = 0;
    // For a list marked as a sidebar ("materialList" "navigationDrawer"), which the list views ask about: how high
    // its rows are and how far in from their edges their text is (0 for any other widget), and the color behind them
    // (invalid for any other).
    virtual int sidebarRowHeight(const QWidget *view) const = 0;
    virtual int sidebarPadding(const QWidget *view) const = 0;
    virtual QColor sidebarBackground(const QWidget *view, const QPalette &palette) const = 0;
    // Paints the dialog `dialog` under its children, over the fill of its window. QDialog asks. The default paints
    // nothing, which keeps the window color.
    virtual void drawDialog(QPainter *painter, const QDialog *dialog) const {
        (void)painter;
        (void)dialog;
    }
};

namespace QtPrivate {

// The QItemViewStyleHooks that `style` is, or that a QProxyStyle (or a chain of them) hands everything to; null for any
// other style.
inline const QItemViewStyleHooks *itemViewStyle(const QStyle *style) {
    while (style) {
        if (const auto *found = dynamic_cast<const QItemViewStyleHooks *>(style))
            return found;
        const auto *proxy = qobject_cast<const QProxyStyle *>(style);
        style = proxy ? proxy->baseStyle() : nullptr;
    }
    return nullptr;
}

} // namespace QtPrivate
