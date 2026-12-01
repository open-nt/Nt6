// MIT License - see LICENSE
#pragma once

#include "qfusionstyle_p.h"
#include "qntadwaitatheme_p.h"
#include "qstylemotion_p.h"

#include <QtCore/qobject.h>
#include <QtWidgets/qproxystyle.h>

#include <memory>

// NtAdwaita, Nt's style for GNOME: flat, rounded controls with calm motion. The plan is
// doc/internal/gnome-style-plan.md. It draws buttons, check boxes, radio buttons, switches, text fields, combo boxes,
// spin boxes, sliders, progress bars, scroll bars, menus, tool tips and tabs; what it does not draw yet looks as in
// Fusion, which it is built on. Menus and tool tips appear at once.
//
// A QCheckBox with the property "materialSwitch" is a switch. A push button with "materialButton" "filled" is the
// suggested one, as the default button of a dialog is, "text" makes it flat, and "ntDestructive" (or the destructive
// role in a dialog's button box) marks it as destructive. A line edit with "materialError" is in error. The
// application's property "ntMotion" can be "expressive".
class QFrame;

class QNtAdwaitaStyle : public QFusionStyle {
public:
    QNtAdwaitaStyle();
    ~QNtAdwaitaStyle() override;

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
    void polish(QApplication *application) override;
    void unpolish(QApplication *application) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

    // Draws a frame that the style has a look of its own for (a card with "materialCard", a line, a sidebar, a raised
    // or sunken box or panel), and tells whether it did. QFrame asks.
    bool drawFrame(QPainter *painter, const QFrame *frame) const;
    // Draws the background of a selected row or cell of the item view `view`, and returns the color of its text. The
    // views and the delegate ask, as they draw selections themselves.
    QColor drawSelectedRow(QPainter *painter, const QRect &rect, const QPalette &palette, const QWidget *view) const;

    // For a list marked as a sidebar ("materialList" "navigationDrawer"), which the list views ask about: how high
    // its rows are and how far in from their edges their text is (0 for any other widget), and the color behind them
    // (invalid for any other).
    int sidebarRowHeight(const QWidget *view) const;
    int sidebarPadding(const QWidget *view) const;
    QColor sidebarBackground(const QWidget *view, const QPalette &palette) const;

    // Where the thumb of a switch is on its way from off (0) to on (1), for tests.
    double switchPosition(const QWidget *widget, bool on) const;

private:
    QtPrivate::NtAdwaitaColors colorsOf(const QStyleOption *option) const;
    QtPrivate::NtAdwaitaMetrics metrics() const;
    // The value of `channel` of `widget` on its way to `target`. It is the target at once when there is no widget,
    // when the desktop has animations off, and, for something that `moves`, when the user asks for less motion.
    double animated(const QWidget *widget, int channel, double target, bool moves) const;
    bool showsFocus(const QStyleOption *option) const;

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
    void drawTab(const QStyleOption *option, QPainter *painter) const;
    void drawGroupBox(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    void drawHeader(const QStyleOption *option, QPainter *painter) const;

    std::unique_ptr<QtPrivate::Animator> m_animator;
    bool m_keyboard = false; // the user is moving about with the keyboard, so the focus shows
};

namespace QtPrivate {

// The QNtAdwaitaStyle that `style` is, or that a QProxyStyle (or a chain of them) hands everything to; null for any
// other style.
inline const QNtAdwaitaStyle *ntAdwaitaStyle(const QStyle *style) {
    while (style) {
        if (const auto *found = dynamic_cast<const QNtAdwaitaStyle *>(style))
            return found;
        const auto *proxy = qobject_cast<const QProxyStyle *>(style);
        style = proxy ? proxy->baseStyle() : nullptr;
    }
    return nullptr;
}

} // namespace QtPrivate
