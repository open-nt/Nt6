// MIT License - see LICENSE
#pragma once

#include "../gui/qglass_p.h"
#include "qfusionstyle_p.h"
#include "qglasstheme_p.h"
#include "qitemviewstyle_p.h"
#include "qstylemotion_p.h"

#include <QtCore/qhash.h>
#include <QtWidgets/qproxystyle.h>

#include <memory>

// Nt's Liquid Glass styles, in the manner of Apple's design of iOS 26 and macOS 26 (doc/internal/glass-style-plan.md,
// doc/glass.h): buttons, tool buttons, combo boxes, steppers, the selected tab, the thumbs of switches and sliders
// while held, menus and tool tips are glass that blurs, bends and tints what lies under it; text and marks on the
// glass turn dark or light with what shows through. The style keys are Qt's names, "macOS" (Qt's style for macOS) and
// "iOS" (the name of Qt Quick Controls' style for iOS; Qt Widgets has none there); "Glass" is a second name for "iOS".
// It is built on Fusion: what it does not draw looks as in Fusion.
//
// On iOS a QCheckBox is a switch (as UIKit has no check box), except a tristate one; on macOS it is a switch with the
// property "materialSwitch". A push button with "materialButton" "filled" is prominent (tinted with the accent), as
// the default button of a dialog is; "text" makes it plain. "ntDestructive", or the destructive role in a button box,
// draws its text red. A line edit with "materialTextField" "search" is a search field of glass.
class QFrame;

class QGlassStyle : public QFusionStyle, public QItemViewStyleHooks {
public:
    explicit QGlassStyle(QtPrivate::GlassPlatform platform);
    ~QGlassStyle() override;

    QtPrivate::GlassPlatform platform() const { return m_platform; }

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

    // QItemViewStyleHooks
    bool drawFrame(QPainter *painter, const QFrame *frame) const override;
    QColor drawSelectedRow(QPainter *painter, const QRect &rect, const QPalette &palette,
                           const QWidget *view) const override;
    int sidebarRowHeight(const QWidget *view) const override;
    int sidebarPadding(const QWidget *view) const override;
    QColor sidebarBackground(const QWidget *view, const QPalette &palette) const override;
    bool focusFromStyle() const override { return true; }
    bool drawCalendarDay(QPainter *painter, const QRect &rect, const QCalendarWidget *calendar, int day, bool selected,
                         bool today, bool usable, const QColor &foreground) const override;
    bool drawToolBar(QPainter *painter, const QToolBar *bar, const QWidget *separator) const override;
    bool drawSubWindow(QPainter *painter, const QWidget *window, const QRect &title, bool active) const override;
    bool subWindowButtonsLeading() const override { return true; }
    bool drawSizeGrip(QPainter *painter, const QWidget *grip) const override;
    bool drawTabLabel(QPainter *painter, const QTabBar *bar, const QStyleOptionTab &option) const override;
    QColor toolButtonInk(const QWidget *button) const override;

    // Whether `widget` is drawn as a switch, and where its thumb is on its way from off (0) to on (1); for tests.
    bool isSwitch(const QWidget *widget) const;
    double switchPosition(const QWidget *widget, bool on) const;
    // Whether the content of the glass of `widget` was last drawn dark (over a light backdrop); for tests.
    bool contentIsDark(const QWidget *widget) const { return m_darkContent.value(widget, true); }

private:
    enum class Glass { Regular, Prominent, Frosted, Lens };

    QtPrivate::GlassColors colorsOf(const QStyleOption *option) const;
    const QtPrivate::GlassMetrics &metrics() const { return m_metrics; }
    // Room around a shape of glass for its shadow and the focus ring.
    int inset() const;
    double animated(const QWidget *widget, int channel, double target, bool moves) const;
    bool showsFocus(const QStyleOption *option, const QWidget *widget) const;

    // Draws glass of `kind` in `rect`, and returns the color for text and marks on it.
    QColor drawGlassShape(QPainter *painter, const QRectF &rect, double radius, Glass kind, const QStyleOption *option,
                          const QWidget *widget, double hover = 0, double press = 0) const;
    void drawFocusRing(QPainter *painter, const QRectF &rect, double radius, const QStyleOption *option) const;

    void drawButtonPanel(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    void drawToolPanel(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    void drawCheck(const QStyleOption *option, QPainter *painter, const QWidget *widget, bool exclusive) const;
    void drawSwitch(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    void drawField(const QStyleOption *option, QPainter *painter, const QWidget *widget, const QRect &rect) const;
    void drawComboBox(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    void drawSpinBox(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    void drawSlider(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    void drawProgressBar(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    void drawScrollBar(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    void drawMenuPanel(const QStyleOption *option, QPainter *painter, const QWidget *widget, double radius) const;
    void drawMenuItem(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    void drawMenuBarItem(const QStyleOption *option, QPainter *painter) const;
    void drawTab(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    void drawGroupBox(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    void drawHeader(const QStyleOption *option, QPainter *painter) const;
    void drawDial(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    // A tool button of a title bar (the sub-windows of an MDI area, a dock widget), which the style draws whole: the
    // three colored dots of macOS, or a mark on a light circle. Returns whether `widget` is one.
    bool drawTitleBarButton(const QStyleOption *option, QPainter *painter, const QWidget *widget, bool label) const;
    // Whether a tab bar of `shape` is the tab bar of iOS: a capsule of glass at the bottom of the screen, its tabs an
    // icon over a small label.
    bool isTabBarAtBottom(int shape) const;

    QtPrivate::GlassPlatform m_platform;
    QtPrivate::GlassMetrics m_metrics;
    std::unique_ptr<QtPrivate::Animator> m_animator;
    mutable QHash<const QWidget *, bool> m_darkContent;
    bool m_keyboard = false;
    bool m_fontSet = false;
    QFont m_savedFont;
};

namespace QtPrivate {

// The QGlassStyle that `style` is, or that a QProxyStyle (or a chain of them) hands everything to; null for any
// other style.
inline const QGlassStyle *glassStyle(const QStyle *style) {
    while (style) {
        if (const auto *found = dynamic_cast<const QGlassStyle *>(style))
            return found;
        const auto *proxy = qobject_cast<const QProxyStyle *>(style);
        style = proxy ? proxy->baseStyle() : nullptr;
    }
    return nullptr;
}

} // namespace QtPrivate
