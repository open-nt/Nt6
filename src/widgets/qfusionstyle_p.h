// MIT License - see LICENSE
#pragma once

#include <QtWidgets/qstyle.h>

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
    QPalette standardPalette() const override;
};
