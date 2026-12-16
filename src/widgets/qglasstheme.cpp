// MIT License - see LICENSE
#include "qglasstheme_p.h"

#include <QtGui/qfontdatabase.h>

#include <initializer_list>

namespace QtPrivate {

namespace {

QColor rgb(QRgb value) { return QColor::fromRgb(0xFF000000U | value); }

QColor rgba(int r, int g, int b, double alpha) {
    QColor color(r, g, b);
    color.setAlphaF(alpha);
    return color;
}

} // namespace

// The system colors are those that Apple's Human Interface Guidelines list ("Color", "Specifications"), light and
// dark. The tints of the glass are not published: they were chosen to look like the clear and the frosted glass of
// iOS 26 and macOS 26 in Apple's screenshots, and are to be checked on a device.
QColor glassSystemBlue(bool dark) { return dark ? rgb(0x0A84FF) : rgb(0x007AFF); }

GlassColors glassColors(GlassPlatform platform, bool dark, const QColor &accent) {
    GlassColors c;
    c.dark = dark;
    c.accent = accent.isValid() ? QColor::fromRgb(accent.rgb()) : glassSystemBlue(dark);
    c.red = dark ? rgb(0xFF453A) : rgb(0xFF3B30);
    c.green = dark ? rgb(0x30D158) : rgb(0x34C759);
    c.orange = dark ? rgb(0xFF9F0A) : rgb(0xFF9500);
    c.gray = rgb(0x8E8E93);
    c.onAccent = rgb(0xFFFFFF);
    c.glassShadow = rgba(0, 0, 0, dark ? 0.45 : 0.18);
    if (platform == GlassPlatform::IOS) {
        // UIKit's semantic colors: systemGroupedBackground, secondarySystemGroupedBackground, label and so on.
        c.window = dark ? rgb(0x000000) : rgb(0xF2F2F7);
        c.content = dark ? rgb(0x1C1C1E) : rgb(0xFFFFFF);
        c.elevated = dark ? rgb(0x2C2C2E) : rgb(0xFFFFFF);
        c.label = dark ? rgb(0xFFFFFF) : rgb(0x000000);
        c.secondaryLabel = dark ? rgba(235, 235, 245, 0.6) : rgba(60, 60, 67, 0.6);
        c.tertiaryLabel = dark ? rgba(235, 235, 245, 0.3) : rgba(60, 60, 67, 0.3);
        c.separator = dark ? rgba(84, 84, 88, 0.65) : rgba(60, 60, 67, 0.29);
        c.fill = dark ? rgba(120, 120, 128, 0.36) : rgba(120, 120, 128, 0.2);
        c.secondaryFill = dark ? rgba(120, 120, 128, 0.32) : rgba(120, 120, 128, 0.16);
        c.tertiaryFill = dark ? rgba(118, 118, 128, 0.24) : rgba(118, 118, 128, 0.12);
        c.selection = dark ? rgb(0x3A3A3C) : rgb(0xD1D1D6); // systemGray4, as a table view's selected cell
        c.unfocusedSelection = c.selection;
    } else {
        // AppKit's semantic colors as macOS 26 draws them: windowBackgroundColor, controlBackgroundColor, labelColor
        // and so on.
        c.window = dark ? rgb(0x2B2B2D) : rgb(0xF2F2F4);
        c.content = dark ? rgb(0x1E1E1E) : rgb(0xFFFFFF);
        c.elevated = dark ? rgb(0x323234) : rgb(0xFFFFFF);
        c.label = dark ? rgba(255, 255, 255, 0.85) : rgba(0, 0, 0, 0.85);
        c.secondaryLabel = dark ? rgba(255, 255, 255, 0.55) : rgba(0, 0, 0, 0.5);
        c.tertiaryLabel = dark ? rgba(255, 255, 255, 0.25) : rgba(0, 0, 0, 0.26);
        c.separator = dark ? rgba(255, 255, 255, 0.1) : rgba(0, 0, 0, 0.1);
        c.fill = dark ? rgba(255, 255, 255, 0.1) : rgba(0, 0, 0, 0.1);
        c.secondaryFill = dark ? rgba(255, 255, 255, 0.08) : rgba(0, 0, 0, 0.08);
        c.tertiaryFill = dark ? rgba(255, 255, 255, 0.05) : rgba(0, 0, 0, 0.05);
        // selectedContentBackgroundColor follows the accent; unemphasizedSelectedContentBackgroundColor.
        c.selection = c.accent.darker(dark ? 125 : 112);
        c.unfocusedSelection = dark ? rgb(0x464646) : rgb(0xDCDCDC);
    }
    c.glassTint = dark ? rgba(30, 30, 32, 0.26) : rgba(255, 255, 255, 0.26);
    c.frostedTint = dark ? rgba(36, 36, 40, 0.72) : rgba(250, 250, 252, 0.74);
    c.focusRing = c.accent;
    c.focusRing.setAlphaF(0.5);
    return c;
}

QPalette glassPalette(GlassPlatform platform, const GlassColors &c) {
    QPalette p;
    const auto both = [&p](QPalette::ColorRole role, const QColor &color) {
        p.setColor(QPalette::Active, role, color);
        p.setColor(QPalette::Inactive, role, color);
    };
    // The palette holds opaque colors where widgets fill with them, the label colors over the window where they draw
    // text with them.
    const auto over = [&c](const QColor &top) {
        const double a = top.alphaF();
        return QColor::fromRgbF(top.redF() * a + c.window.redF() * (1 - a),
                                top.greenF() * a + c.window.greenF() * (1 - a),
                                top.blueF() * a + c.window.blueF() * (1 - a));
    };
    both(QPalette::Window, c.window);
    both(QPalette::WindowText, over(c.label));
    both(QPalette::Base, c.content);
    both(QPalette::AlternateBase,
         platform == GlassPlatform::MacOS ? (c.dark ? QColor(0x26, 0x26, 0x26) : QColor(0xF4, 0xF5, 0xF5)) : c.window);
    both(QPalette::Text, over(c.label));
    both(QPalette::Button, c.elevated);
    both(QPalette::ButtonText, over(c.label));
    both(QPalette::BrightText, c.red);
    both(QPalette::Highlight, c.selection);
    both(QPalette::HighlightedText, platform == GlassPlatform::MacOS ? c.onAccent : over(c.label));
    both(QPalette::Link, c.accent);
    both(QPalette::LinkVisited, c.accent.darker(120));
    both(QPalette::ToolTipBase, c.elevated);
    both(QPalette::ToolTipText, over(c.label));
    both(QPalette::PlaceholderText, over(c.tertiaryLabel));
    both(QPalette::Accent, c.accent);
    both(QPalette::Light, c.dark ? QColor(0x48, 0x48, 0x4A) : QColor(0xFF, 0xFF, 0xFF));
    both(QPalette::Midlight, c.dark ? QColor(0x3A, 0x3A, 0x3C) : QColor(0xE5, 0xE5, 0xEA));
    both(QPalette::Mid, c.dark ? QColor(0x2C, 0x2C, 0x2E) : QColor(0xC7, 0xC7, 0xCC));
    both(QPalette::Dark, c.dark ? QColor(0x1C, 0x1C, 0x1E) : QColor(0x8E, 0x8E, 0x93));
    both(QPalette::Shadow, QColor(0, 0, 0));
    if (platform == GlassPlatform::MacOS)
        p.setColor(QPalette::Inactive, QPalette::Highlight, c.unfocusedSelection);
    if (platform == GlassPlatform::MacOS)
        p.setColor(QPalette::Inactive, QPalette::HighlightedText, over(c.label));
    // Disabled: the tertiary label for text, as UIKit and AppKit draw disabled controls.
    const QColor disabledText = over(c.tertiaryLabel);
    for (int role = 0; role < QPalette::NColorRoles; ++role)
        p.setColor(QPalette::Disabled, static_cast<QPalette::ColorRole>(role),
                   p.color(QPalette::Active, static_cast<QPalette::ColorRole>(role)));
    for (QPalette::ColorRole role :
         {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::HighlightedText})
        p.setColor(QPalette::Disabled, role, disabledText);
    p.setColor(QPalette::Disabled, QPalette::Highlight, c.unfocusedSelection);
    return p;
}

// iOS: 17 point body text, 44 point targets (Human Interface Guidelines, "Typography" and "Accessibility"). The
// switch (63 by 28), the slider's thumb (38 by 24) and the radii are estimates of iOS 26's controls.
// macOS: 13 point body text ("Typography"); the regular size of controls is 24 high in macOS 26, and the radii and
// the switch (38 by 22) are estimates.
GlassMetrics glassMetrics(GlassPlatform platform) {
    GlassMetrics m;
    if (platform == GlassPlatform::IOS)
        return m;
    m.bodySize = 13;
    m.controlHeight = 24;
    m.minimumTarget = 0;
    m.fieldRadius = 7;
    m.cardRadius = 12;
    m.menuRadius = 12;
    m.menuRowHeight = 24;
    m.tooltipRadius = 8;
    m.switchWidth = 38;
    m.switchHeight = 22;
    m.switchThumbWidth = 24;
    m.switchThumbHeight = 18;
    m.sliderTrack = 4;
    m.sliderThumbWidth = 24;
    m.sliderThumbHeight = 16;
    m.progressTrack = 6;
    m.indicatorSize = 14;
    m.segmentHeight = 24;
    m.scrollBarWidth = 7;
    m.buttonPadding = 14;
    m.fieldPadding = 7;
    return m;
}

QFont glassFont(GlassPlatform platform, const QFont &base) {
    QFont font = base;
    static const char *const iosFamilies[] = {"SF Pro Text", "SF Pro", ".AppleSystemUIFont", "Inter"};
    static const char *const macFamilies[] = {"SF Pro", "SF Pro Text", ".AppleSystemUIFont", "Inter"};
    const auto &families = platform == GlassPlatform::IOS ? iosFamilies : macFamilies;
    for (const char *family : families) {
        const QString name = QString::fromLatin1(family);
        if (QFontDatabase::hasFamily(name)) {
            font.setFamily(name);
            break;
        }
    }
    font.setPixelSize(glassMetrics(platform).bodySize);
    return font;
}

} // namespace QtPrivate
