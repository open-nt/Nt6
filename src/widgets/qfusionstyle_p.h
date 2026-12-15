// MIT License - see LICENSE
#pragma once

#include <QtWidgets/qproxystyle.h>
#include <QtWidgets/qstyle.h>

#include <typeinfo>

namespace QtPrivate {

// Draws `text` with the character after the first '&' underlined; `flags` are the alignment flags.
void drawMnemonicText(QPainter *painter, const QRect &rect, int flags, const QString &text, bool underline = true);

} // namespace QtPrivate

// The default style: flat, light, with squared-off corners that are cut by a pixel.
class QFusionStyle : public QStyle {
public:
    QFusionStyle() = default;
    ~QFusionStyle() override;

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
    QIcon standardIcon(StandardPixmap standardIcon, const QStyleOption *option = nullptr,
                       const QWidget *widget = nullptr) const override;
    QPalette standardPalette() const override;
};

namespace QtPrivate {

// The QFusionStyle that `style` is, or that a QProxyStyle (or a chain of them) hands everything to; null for any
// other style, also for the styles built on Fusion (NtAdwaita, windows11), which have looks of their own. The tool bar
// and the dock widget lay themselves out as Qt's Fusion does through this.
inline const QFusionStyle *fusionStyle(const QStyle *style) {
    while (style) {
        if (typeid(*style) == typeid(QFusionStyle))
            return static_cast<const QFusionStyle *>(style);
        const auto *proxy = qobject_cast<const QProxyStyle *>(style);
        style = proxy ? proxy->baseStyle() : nullptr;
    }
    return nullptr;
}

} // namespace QtPrivate
