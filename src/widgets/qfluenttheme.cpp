// MIT License - see LICENSE
#include "qfluenttheme_p.h"

#include "../gui/qpa/qplatformintegration_p.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace QtPrivate {

namespace {

double channel(int value) {
    const double v = value / 255.0;
    return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
}

double luminance(const QColor &c) {
    return 0.2126 * channel(c.red()) + 0.7152 * channel(c.green()) + 0.0722 * channel(c.blue());
}

// #AARRGGBB, as the theme resources of WinUI are written.
QColor argb(unsigned value) { return QColor::fromRgba(value); }

// The color with the lightness `lightness`, of the same hue and saturation.
QColor withLightness(const QColor &color, double lightness) {
    float h = 0, s = 0, l = 0, a = 0;
    color.getHslF(&h, &s, &l, &a);
    return QColor::fromHslF(h, s, static_cast<float>(std::clamp(lightness, 0.0, 1.0)), a);
}

double lightnessOf(const QColor &color) {
    float h = 0, s = 0, l = 0, a = 0;
    color.getHslF(&h, &s, &l, &a);
    return static_cast<double>(l);
}

// Moves `color` toward black or white, a step at a time, until `against` has the contrast `ratio` on it.
QColor legible(QColor color, const QColor &against, double ratio, bool towardsDark) {
    for (int i = 0; i < 40 && fluentContrast(color, against) < ratio; ++i)
        color = withLightness(color, lightnessOf(color) + (towardsDark ? -0.02 : 0.02));
    return color;
}

} // namespace

QColor fluentDefaultAccent() { return QColor(0x00, 0x78, 0xD4); } // SystemAccentColor of a new installation

double fluentContrast(const QColor &a, const QColor &b) {
    const double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

QColor fluentOver(const QColor &top, const QColor &bottom) {
    const double a = top.alphaF();
    const auto mix = [a](int t, int b) { return static_cast<int>(std::lround(t * a + b * (1 - a))); };
    return QColor(mix(top.red(), bottom.red()), mix(top.green(), bottom.green()), mix(top.blue(), bottom.blue()));
}

FluentColors fluentColors(bool dark, const QColor &accentIn) {
    const QColor base = accentIn.isValid() ? QColor(accentIn.rgb()) : fluentDefaultAccent();
    FluentColors c;
    if (!dark) {
        c.window = argb(0xFFF3F3F3); // SolidBackgroundFillColorBase
        c.card = argb(0xB3FFFFFF);   // CardBackgroundFillColorDefault
        c.popover = argb(0xFFFCFCFC);
        c.text = argb(0xE4000000);                // TextFillColorPrimary
        c.secondaryText = argb(0x9E000000);       // TextFillColorSecondary
        c.tertiaryText = argb(0x72000000);        // TextFillColorTertiary
        c.disabledText = argb(0x5C000000);        // TextFillColorDisabled
        c.control = argb(0xB3FFFFFF);             // ControlFillColorDefault
        c.controlHover = argb(0x80F9F9F9);        // ControlFillColorSecondary
        c.controlPressed = argb(0x4DF9F9F9);      // ControlFillColorTertiary
        c.controlDisabled = argb(0x4DF9F9F9);     // ControlFillColorDisabled
        c.controlStroke = argb(0x0F000000);       // ControlStrokeColorDefault
        c.controlStrokeBottom = argb(0x29000000); // ControlStrokeColorSecondary
        c.strongStroke = argb(0x72000000);        // ControlStrongStrokeColorDefault
        c.field = argb(0xB3FFFFFF);               // ControlFillColorInputActive's resting form
        c.fieldHover = argb(0x80F9F9F9);
        c.fieldFocus = argb(0xFFFFFFFF);
        c.subtle = argb(0x00000000);        // SubtleFillColorTransparent
        c.subtleHover = argb(0x09000000);   // SubtleFillColorSecondary
        c.subtlePressed = argb(0x06000000); // SubtleFillColorTertiary
        c.divider = argb(0x0F000000);       // DividerStrokeColorDefault
        c.onAccent = argb(0xFFFFFFFF);
        c.onAccentDisabled = argb(0xFFFFFFFF);
        c.accentDisabled = argb(0x37000000); // AccentFillColorDisabled
        c.focusOuter = argb(0xE4000000);
        c.focusInner = argb(0xFFFFFFFF);
        c.critical = argb(0xFFC42B1C);
        // AccentFillColorDefault is SystemAccentColorDark1.
        c.accent = legible(withLightness(base, lightnessOf(base) * 0.86), c.onAccent, 4.5, true);
        // AccentTextFillColorPrimary is SystemAccentColorDark2.
        c.accentText = legible(withLightness(base, lightnessOf(base) * 0.68), fluentOver(c.card, c.window), 4.5, true);
    } else {
        c.window = argb(0xFF202020);
        c.card = argb(0x0DFFFFFF);
        c.popover = argb(0xFF2C2C2C);
        c.text = argb(0xFFFFFFFF);
        c.secondaryText = argb(0xC5FFFFFF);
        c.tertiaryText = argb(0x87FFFFFF);
        c.disabledText = argb(0x5DFFFFFF);
        c.control = argb(0x0FFFFFFF);
        c.controlHover = argb(0x15FFFFFF);
        c.controlPressed = argb(0x08FFFFFF);
        c.controlDisabled = argb(0x0BFFFFFF);
        c.controlStroke = argb(0x12FFFFFF);
        c.controlStrokeBottom = argb(0x18FFFFFF);
        c.strongStroke = argb(0x8BFFFFFF);
        c.field = argb(0x0FFFFFFF);
        c.fieldHover = argb(0x15FFFFFF);
        c.fieldFocus = argb(0xFF1F1F1F);
        c.subtle = argb(0x00FFFFFF);
        c.subtleHover = argb(0x0FFFFFFF);
        c.subtlePressed = argb(0x0AFFFFFF);
        c.divider = argb(0x15FFFFFF);
        c.onAccent = argb(0xFF000000);
        c.onAccentDisabled = argb(0x87FFFFFF);
        c.accentDisabled = argb(0x28FFFFFF);
        c.focusOuter = argb(0xFFFFFFFF);
        c.focusInner = argb(0xB3000000);
        c.critical = argb(0xFFFF99A4);
        // SystemAccentColorLight2 for the fill and Light3 for text.
        c.accent =
            legible(withLightness(base, lightnessOf(base) + (1 - lightnessOf(base)) * 0.41), c.onAccent, 4.5, false);
        c.accentText = legible(withLightness(base, lightnessOf(base) + (1 - lightnessOf(base)) * 0.66),
                               fluentOver(c.card, c.window), 4.5, false);
    }
    c.onHover = c.text;
    // The pointer and a press change the accent fill by its opacity: 90% and 80%.
    c.accentHover = c.accent;
    c.accentHover.setAlphaF(0.9);
    c.accentPressed = c.accent;
    c.accentPressed.setAlphaF(0.8);
    return c;
}

namespace {

// A box blur of `radius` pixels along one line of `count` pixels, by a running sum; the pixels beyond the ends are the
// ones at the ends. The pixels are `step` apart in `from` and `outStep` apart in `to`.
void blurLine(const unsigned *from, std::ptrdiff_t step, unsigned *to, std::ptrdiff_t outStep, int count, int radius) {
    const int width = 2 * radius + 1;
    long long sum[4] = {0, 0, 0, 0};
    const auto add = [&](int index, int sign) {
        const unsigned px = from[static_cast<std::ptrdiff_t>(std::clamp(index, 0, count - 1)) * step];
        sum[0] += sign * static_cast<int>(px & 0xFF);
        sum[1] += sign * static_cast<int>((px >> 8) & 0xFF);
        sum[2] += sign * static_cast<int>((px >> 16) & 0xFF);
        sum[3] += sign * static_cast<int>((px >> 24) & 0xFF);
    };
    for (int i = -radius; i <= radius; ++i)
        add(i, 1);
    for (int i = 0; i < count; ++i) {
        unsigned out = 0;
        for (int channel = 0; channel < 4; ++channel)
            out |= static_cast<unsigned>((sum[channel] + width / 2) / width) << (8 * channel);
        to[static_cast<std::ptrdiff_t>(i) * outStep] = out;
        add(i + radius + 1, 1);
        add(i - radius, -1);
    }
}

} // namespace

QImage fluentAcrylic(const QImage &backdrop, const QColor &tint, double tintOpacity, int radius) {
    QImage image = backdrop.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (image.isNull())
        return image;
    const int w = image.width(), h = image.height();
    std::vector<unsigned> lineBuffer(static_cast<std::size_t>(std::max(w, h)));
    const int r = std::max(1, radius);
    for (int pass = 0; pass < 3; ++pass) {
        for (int y = 0; y < h; ++y) {
            auto *row = reinterpret_cast<unsigned *>(image.scanLine(y));
            blurLine(row, 1, lineBuffer.data(), 1, w, r);
            std::copy(lineBuffer.begin(), lineBuffer.begin() + w, row);
        }
        const auto stride = static_cast<std::ptrdiff_t>(image.bytesPerLine() / 4);
        auto *base = reinterpret_cast<unsigned *>(image.scanLine(0));
        for (int x = 0; x < w; ++x) {
            blurLine(base + x, stride, lineBuffer.data(), 1, h, r);
            for (int y = 0; y < h; ++y)
                base[static_cast<std::ptrdiff_t>(y) * stride + x] = lineBuffer[static_cast<std::size_t>(y)];
        }
    }
    // The tint over the blurred picture, and the noise: the same for every pixel of a channel, from the position alone.
    const double a = std::clamp(tintOpacity, 0.0, 1.0);
    for (int y = 0; y < h; ++y) {
        auto *row = reinterpret_cast<unsigned *>(image.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const unsigned noiseBits = (static_cast<unsigned>(x) * 73856093U) ^ (static_cast<unsigned>(y) * 19349663U);
            const int noise = static_cast<int>((noiseBits >> 4) & 0x7) - 3;
            const unsigned px = row[x];
            const auto mix = [&](int blurred, int tinted) {
                return std::clamp(static_cast<int>(std::lround(blurred * (1 - a) + tinted * a)) + noise, 0, 255);
            };
            row[x] = 0xFF000000U | (static_cast<unsigned>(mix(static_cast<int>((px >> 16) & 0xFF), tint.red())) << 16) |
                     (static_cast<unsigned>(mix(static_cast<int>((px >> 8) & 0xFF), tint.green())) << 8) |
                     static_cast<unsigned>(mix(static_cast<int>(px & 0xFF), tint.blue()));
        }
    }
    return image;
}

FluentColors fluentHighContrastColors(const QHighContrastColors &hc) {
    FluentColors c;
    c.window = c.card = c.popover = hc.window;
    c.text = c.secondaryText = c.tertiaryText = hc.text;
    c.disabledText = hc.disabledText;
    c.control = hc.buttonFace;
    c.controlHover = c.controlPressed = hc.highlight;
    c.controlDisabled = hc.window;
    c.controlStroke = c.controlStrokeBottom = c.strongStroke = hc.buttonText;
    c.field = c.fieldHover = c.fieldFocus = hc.window;
    c.subtle = QColor(0, 0, 0, 0);
    c.subtleHover = c.subtlePressed = hc.highlight;
    c.divider = hc.text;
    c.accent = hc.highlight;
    c.accentHover = c.accentPressed = hc.hotlight;
    c.accentDisabled = hc.window;
    c.onAccent = hc.highlightedText;
    c.onAccentDisabled = hc.disabledText;
    c.accentText = hc.hotlight;
    c.focusOuter = hc.hotlight;
    c.focusInner = hc.window;
    // The theme has no color for an error: it is the text, and the message says it.
    c.critical = hc.text;
    c.onHover = hc.highlightedText;
    c.border = hc.buttonText;
    c.borderWidth = 2;
    c.highContrast = true;
    return c;
}

QPalette fluentPalette(const FluentColors &c) {
    QPalette palette;
    const QColor window = c.window;
    const QColor card = fluentOver(c.card, window);
    const QColor button = fluentOver(c.control, window);
    const QColor edge = fluentOver(c.controlStroke, window);
    const bool dark = luminance(c.window) < luminance(c.text);
    // Every other row of a list: a hint of the hover fill.
    const QColor stripe = fluentOver(c.subtleHover, card);
    const std::initializer_list<std::pair<QPalette::ColorRole, QColor>> roles = {
        {QPalette::Window, window},
        {QPalette::WindowText, fluentOver(c.text, window)},
        {QPalette::Base, (dark || c.highContrast) ? card : QColor(0xFF, 0xFF, 0xFF)},
        {QPalette::AlternateBase, stripe},
        {QPalette::Text, fluentOver(c.text, card)},
        {QPalette::Button, button},
        {QPalette::ButtonText, fluentOver(c.text, window)},
        {QPalette::BrightText, c.onAccent},
        {QPalette::Highlight, c.accent},
        {QPalette::HighlightedText, c.onAccent},
        {QPalette::Link, c.accentText},
        {QPalette::LinkVisited, c.accentText},
        {QPalette::ToolTipBase, c.popover},
        {QPalette::ToolTipText, fluentOver(c.text, c.popover)},
        {QPalette::PlaceholderText, fluentOver(c.tertiaryText, card)},
        {QPalette::Light, dark ? fluentOver(QColor(255, 255, 255, 30), window) : QColor(0xFF, 0xFF, 0xFF)},
        {QPalette::Midlight, dark ? card : fluentOver(QColor(255, 255, 255, 200), window)},
        {QPalette::Mid, fluentOver(c.strongStroke, window)},
        {QPalette::Dark, edge},
        {QPalette::Shadow, QColor(0, 0, 0)},
    };
    for (const auto &[role, color] : roles)
        palette.setColor(role, color);
    const QColor disabled = fluentOver(c.disabledText, window);
    for (const QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        palette.setColor(QPalette::Disabled, role, disabled);
    palette.setColor(QPalette::Disabled, QPalette::Highlight, fluentOver(c.accentDisabled, window));
    palette.setColor(QPalette::Disabled, QPalette::HighlightedText, c.onAccentDisabled);
    return palette;
}

FluentMetrics fluentMetrics() { return FluentMetrics(); }

FluentTextRole fluentTextRoleFromName(const QString &name, bool *ok) {
    static const struct {
        const char *name;
        FluentTextRole role;
    } roles[] = {{"caption", FluentTextRole::Caption},       {"body", FluentTextRole::Body},
                 {"bodystrong", FluentTextRole::BodyStrong}, {"subtitle", FluentTextRole::Subtitle},
                 {"title", FluentTextRole::Title},           {"titlelarge", FluentTextRole::TitleLarge},
                 {"display", FluentTextRole::Display}};
    const QString wanted = name.trimmed().toLower();
    for (const auto &entry : roles) {
        if (wanted == QLatin1String(entry.name)) {
            if (ok)
                *ok = true;
            return entry.role;
        }
    }
    if (ok)
        *ok = false;
    return FluentTextRole::Body;
}

QFont fluentFont(const QFont &base, FluentTextRole role, qreal textScale) {
    // WinUI's sizes in pixels, and the weight of each.
    double size = 14;
    bool strong = false;
    switch (role) {
    case FluentTextRole::Caption:
        size = 12;
        break;
    case FluentTextRole::Body:
        break;
    case FluentTextRole::BodyStrong:
        strong = true;
        break;
    case FluentTextRole::Subtitle:
        size = 20;
        strong = true;
        break;
    case FluentTextRole::Title:
        size = 28;
        strong = true;
        break;
    case FluentTextRole::TitleLarge:
        size = 40;
        strong = true;
        break;
    case FluentTextRole::Display:
        size = 68;
        strong = true;
        break;
    }
    const double ratio = size / 14.0 * (textScale > 0 ? textScale : 1.0);
    QFont font = base;
    if (base.pixelSize() > 0)
        font.setPixelSize(std::max(1, static_cast<int>(std::lround(base.pixelSize() * ratio))));
    else
        font.setPointSizeF(base.pointSizeF() * ratio);
    font.setWeight(strong ? QFont::DemiBold : base.weight());
    return font;
}

} // namespace QtPrivate
