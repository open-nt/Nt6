// MIT License - see LICENSE
#pragma once

#include <QtGui/qcolor.h>
#include <QtGui/qpalette.h>
#include <QtCore/qrect.h>
#include <QtWidgets/qproxystyle.h>
#include <QtWidgets/qstyle.h>

class QCalendarWidget;
class QDialog;
class QFrame;
class QPainter;
class QStyleOptionTab;
class QTabBar;
class QToolBar;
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
    // Whether the list widget and the calendar ask the style (PE_FrameFocusRect) to draw the mark of keyboard focus, as
    // the other views do, and not draw a rectangle in the highlight color themselves. Off by default.
    virtual bool focusFromStyle() const { return false; }
    // Whether the names of the days at the top of a calendar are bold, as they are in every style but Material, whose own
    // type is used. A style with a different type says no.
    virtual bool calendarDayNamesBold() const { return true; }
    // Draws the cell of day `day` in `rect` of the month shown by `calendar`, whether it is the selected date or today,
    // and whether it can be chosen (it is in the month and in the range). `foreground` is the color that the format of the
    // date asks for, invalid for none. Returns whether it drew; if not, the calendar draws it as it does without a style
    // of its own. QCalendarWidget::paintCell() asks.
    virtual bool drawCalendarDay(QPainter *painter, const QRect &rect, const QCalendarWidget *calendar, int day,
                                 bool selected, bool today, bool usable, const QColor &foreground) const {
        (void)painter;
        (void)rect;
        (void)calendar;
        (void)day;
        (void)selected;
        (void)today;
        (void)usable;
        (void)foreground;
        return false;
    }
    // Draws the tool bar `bar` under its items, or, with `separator`, that separator of it. Returns whether it drew; if
    // not, the tool bar draws as it does without a style of its own. QToolBar asks.
    virtual bool drawToolBar(QPainter *painter, const QToolBar *bar, const QWidget *separator) const {
        (void)painter;
        (void)bar;
        (void)separator;
        return false;
    }
    // Draws the frame and the title bar (`title`) of the sub-window `window` of an MDI area, active or not. Returns
    // whether it drew. QMdiSubWindow asks, and puts the buttons of the title bar at its start when
    // subWindowButtonsLeading() says so, as macOS has them.
    virtual bool drawSubWindow(QPainter *painter, const QWidget *window, const QRect &title, bool active) const {
        (void)painter;
        (void)window;
        (void)title;
        (void)active;
        return false;
    }
    virtual bool subWindowButtonsLeading() const { return false; }
    // Draws the size grip `grip`, or nothing for a style that has none. Returns whether it did either. QSizeGrip asks.
    virtual bool drawSizeGrip(QPainter *painter, const QWidget *grip) const {
        (void)painter;
        (void)grip;
        return false;
    }
    // Draws the icon and the text of the tab that `option` describes, in `option.rect`, over its shape. Returns
    // whether it drew; if not, the tab bar draws them. QTabBar asks.
    virtual bool drawTabLabel(QPainter *painter, const QTabBar *bar, const QStyleOptionTab &option) const {
        (void)painter;
        (void)bar;
        (void)option;
        return false;
    }
    // The color of the label of `button`, a QToolButton, and of its icon, which is then drawn in that color alone;
    // invalid for the button's own. A transparent color draws no label: the style drew the button whole.
    virtual QColor toolButtonInk(const QWidget *button) const {
        (void)button;
        return QColor();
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
