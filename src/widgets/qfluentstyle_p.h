// MIT License - see LICENSE
#pragma once

#include "qfluenttheme_p.h"
#include "qfusionstyle_p.h"
#include "qitemviewstyle_p.h"
#include "qstylemotion_p.h"

#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtGui/qimage.h>

#include <memory>
#include <vector>

// The Fluent style ("windows11"), Nt's style for Windows 11. The plan is doc/internal/fluent-style-plan.md. It draws
// buttons, check boxes, radio buttons, switches, text fields, combo boxes, spin boxes, sliders, progress bars, scroll
// bars, menus, tool tips, tabs, group boxes and headers; what it does not draw yet looks as in Fusion, which it is
// built on. Mica and Acrylic are their solid colors. What moves: the fills of buttons, the marks of check boxes and radio
// buttons, switches, the thumb of a slider, scroll bars and progress bars, with springs that take as long as WinUI's
// durations; none of it when Windows has its animation effects off, and less when the user asks for less motion.
//
// A QCheckBox with the property "materialSwitch" is a toggle switch. A push button with "materialButton" "filled" is
// an accent button, as the default button of a dialog is, and "text" makes it a subtle one without a frame; "ntDestructive"
// makes it critical. A line edit with "materialError" is in error.
class QFluentStyle : public QFusionStyle, public QItemViewStyleHooks {
public:
    QFluentStyle();
    ~QFluentStyle() override;

    void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter,
                       const QWidget *widget = nullptr) const override;
    void drawControl(ControlElement element, const QStyleOption *option, QPainter *painter,
                     const QWidget *widget = nullptr) const override;
    QRect subElementRect(SubElement element, const QStyleOption *option,
                         const QWidget *widget = nullptr) const override;
    QRect subControlRect(ComplexControl control, const QStyleOptionComplex *option, SubControl subControl,
                         const QWidget *widget = nullptr) const override;
    int pixelMetric(PixelMetric metric, const QStyleOption *option = nullptr,
                    const QWidget *widget = nullptr) const override;
    QSize sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &contentsSize,
                           const QWidget *widget = nullptr) const override;
    int styleHint(StyleHint hint, const QStyleOption *option = nullptr, const QWidget *widget = nullptr,
                  QStyleHintReturn *returnData = nullptr) const override;
    QPalette standardPalette() const override;

    using QFusionStyle::polish;
    using QFusionStyle::unpolish;
    void polish(QWidget *widget) override;
    void unpolish(QWidget *widget) override;
    void polish(QApplication *application) override;
    void unpolish(QApplication *application) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

    // Where the knob of the switch `widget` is on its way from off (0) to on (1), for tests.
    double switchPosition(const QWidget *widget, bool on) const;

    // What the item views and QFrame ask (QItemViewStyleHooks). A selected row of a list is a subtle rounded fill with a
    // pill of the accent at its start, as in WinUI's ListView; in a table or a tree it is the fill alone. A list marked
    // "materialList" "navigationDrawer" is a navigation pane: rows of 40. No frame has a look of its own yet.
    bool drawFrame(QPainter *painter, const QFrame *frame) const override;
    QColor drawSelectedRow(QPainter *painter, const QRect &rect, const QPalette &palette,
                           const QWidget *view) const override;
    bool focusFromStyle() const override { return true; }
    bool calendarDayNamesBold() const override { return false; }
    void drawDialog(QPainter *painter, const QDialog *dialog) const override;
    bool drawCalendarDay(QPainter *painter, const QRect &rect, const QCalendarWidget *calendar, int day, bool selected,
                         bool today, bool usable, const QColor &foreground) const override;
    int sidebarRowHeight(const QWidget *view) const override;
    int sidebarPadding(const QWidget *view) const override;
    QColor sidebarBackground(const QWidget *view, const QPalette &palette) const override;

private:
    QtPrivate::FluentColors colorsOf(const QStyleOption *option) const;
    bool showsFocus(const QStyleOption *option) const;
    // The value of `channel` of `widget` on its way to `target`, which it is at once when there is no widget, when Windows has
    // its animation effects off, and, for something that `moves`, when the user asks for less motion.
    double animated(const QWidget *widget, int channel, double target, QtPrivate::SpringSpec spring, bool moves) const;

    void drawButtonPanel(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    void drawCheck(const QStyleOption *option, QPainter *painter, const QWidget *widget, bool exclusive) const;
    void drawSwitch(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    void drawField(const QStyleOption *option, QPainter *painter, const QRect &rect, bool focused, bool error) const;
    void drawComboBox(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    void drawSpinBox(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    void drawSlider(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    void drawProgressBar(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    void drawScrollBar(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    void drawMenuItem(const QStyleOption *option, QPainter *painter) const;
    void drawMenuBarItem(const QStyleOption *option, QPainter *painter) const;
    void drawTab(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    void drawGroupBox(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    void drawHeader(const QStyleOption *option, QPainter *painter) const;
    // The two lines of the mark of keyboard focus around `rect`.
    void drawFocus(const QStyleOption *option, QPainter *painter, const QRectF &rect, double radius) const;

    // The in-app Acrylic of a menu or a tool tip: a picture of the window behind it, blurred and tinted, taken as it was shown
    // (it is painted into the window, so the window itself cannot say what was there) and dropped as it hides.
    struct Backdrop {
        QPointer<QWidget> popup;
        QImage image;
    };
    void captureBackdrop(QWidget *popup) const;
    void fadeIn(QWidget *popup) const;
    void forgetBackdrop(const QWidget *popup) const;
    const QImage *backdropOf(const QWidget *popup) const;
    // Paints a popup's panel: its Acrylic where it has one, and `fallback` otherwise, clipped to the rounded `rect`.
    void paintPopover(QPainter *painter, const QRectF &rect, double radius, const QWidget *popup,
                      const QColor &fallback) const;

    mutable std::vector<Backdrop> m_backdrops;
    std::unique_ptr<QtPrivate::Animator> m_animator;
    bool m_keyboard = false; // the user is moving about with the keyboard, so the focus shows
};
