// MIT License - see LICENSE
#include "qntadwaitatheme_p.h"

#include "qmaterialcolor_p.h"

#include <QtCore/qobject.h>
#include <QtCore/qvariant.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <initializer_list>
#include <map>
#include <mutex>

namespace QtPrivate {

namespace {

// The colors that do not depend on the accent or on contrast, from the boards of the design.
struct Neutrals {
    QRgb window, sidebar, card, popover, segment, tooltip, tooltipText, text, secondaryText, destructive;
    QRgb veil; // black or white, which the translucent colors are made of
    double hairline, control, controlHover, field, selection;
};

constexpr Neutrals lightNeutrals{0xFAFAFB, 0xF1F1F3, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0x2A2A2E, 0xF2F2F4, 0x1F1F23,
                                 0x5C5C66, 0xC01C28, 0x000000, 0.09,     0.06,     0.10,     0.05,     0.12};
constexpr Neutrals darkNeutrals{0x232327, 0x1C1C1F, 0x2C2C31, 0x323238, 0x3A3A40, 0xF2F2F4, 0x1F1F23, 0xF2F2F4,
                                0xA8A8B2, 0xFF7B74, 0xFFFFFF, 0.08,     0.08,     0.14,     0.07,     0.24};

QColor opaque(QRgb rgb) { return QColor::fromRgb(0xFF000000U | rgb); }

QColor translucent(QRgb rgb, double alpha) {
    QColor color = opaque(rgb);
    color.setAlpha(static_cast<int>(std::lround(alpha * 255.0)));
    return color;
}

double luminance(const QColor &color) {
    const auto linear = [](double channel) {
        return channel <= 0.04045 ? channel / 12.92 : std::pow((channel + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF()) + 0.0722 * linear(color.blueF());
}

// `color`, or the nearest color of its hue that is darker (or lighter) and that `passes`.
template <typename Passes> QColor shaded(const QColor &color, bool darker, Passes passes) {
    if (passes(color))
        return color;
    const Hct hct = Hct::fromColor(color);
    const double step = darker ? -0.5 : 0.5;
    for (double tone = hct.tone + step; tone > 0 && tone < 100; tone += step) {
        const QColor candidate = Hct::toColor(hct.hue, hct.chroma, tone);
        if (passes(candidate))
            return candidate;
    }
    return darker ? QColor(0, 0, 0) : QColor(255, 255, 255);
}

// Whether `color` has at least the contrast `ratio` against each of `backgrounds`.
bool stands(const QColor &color, double ratio, std::initializer_list<QColor> backgrounds) {
    return std::all_of(backgrounds.begin(), backgrounds.end(),
                       [&](const QColor &background) { return ntAdwaitaContrast(color, background) >= ratio; });
}

} // namespace

double ntAdwaitaContrast(const QColor &a, const QColor &b) {
    const double first = luminance(a), second = luminance(b);
    return (std::max(first, second) + 0.05) / (std::min(first, second) + 0.05);
}

QColor ntAdwaitaOver(const QColor &top, const QColor &bottom) {
    const double alpha = top.alpha() / 255.0;
    const auto mix = [alpha](int above, int below) {
        return static_cast<int>(std::lround(above * alpha + below * (1.0 - alpha)));
    };
    return QColor(mix(top.red(), bottom.red()), mix(top.green(), bottom.green()), mix(top.blue(), bottom.blue()));
}

QColor ntAdwaitaDefaultAccent() { return opaque(0x2F6FD0); }

namespace {

NtAdwaitaColors workOutColors(bool dark, bool highContrast, const QColor &accent) {
    const Neutrals &n = dark ? darkNeutrals : lightNeutrals;
    NtAdwaitaColors c;
    c.window = opaque(n.window);
    c.sidebar = opaque(n.sidebar);
    c.card = opaque(n.card);
    c.popover = opaque(n.popover);
    c.segment = opaque(n.segment);
    c.tooltip = opaque(n.tooltip);
    c.tooltipText = opaque(n.tooltipText);
    c.text = opaque(n.text);
    c.secondaryText = highContrast ? c.text : opaque(n.secondaryText);
    c.destructive = opaque(n.destructive);
    c.hairline = translucent(n.veil, n.hairline);
    c.control = translucent(n.veil, n.control);
    c.controlHover = translucent(n.veil, n.controlHover);
    c.field = translucent(n.veil, n.field);
    c.disabledText = ntAdwaitaOver(translucent(n.text, 0.45), c.window);
    c.onAccent = QColor(255, 255, 255);

    const QColor wanted = accent.isValid() ? opaque(accent.rgb() & 0xFFFFFFU) : ntAdwaitaDefaultAccent();
    const double markRatio = highContrast ? 4.5 : 3.0;
    const double textRatio = highContrast ? 7.0 : 4.5;
    // Toward black on a light desktop and toward white on a dark one, away from the surfaces.
    c.accent = shaded(wanted, !dark, [&](const QColor &color) { return stands(color, markRatio, {c.window}); });
    c.accentFill = shaded(wanted, true, [&](const QColor &color) { return stands(color, textRatio, {c.onAccent}); });
    c.selection = translucent(c.accent.rgb() & 0xFFFFFFU, n.selection);
    c.accentText = shaded(wanted, !dark, [&](const QColor &color) {
        return stands(color, textRatio,
                      {c.window, c.card, c.sidebar, c.popover, ntAdwaitaOver(c.selection, c.window),
                       ntAdwaitaOver(c.selection, c.card), ntAdwaitaOver(c.selection, c.sidebar)});
    });

    c.border = QColor(0, 0, 0, 0);
    if (highContrast) {
        c.borderWidth = 2;
        c.border = c.text;
        c.hairline = opaque(n.secondaryText);
        c.control = ntAdwaitaOver(c.control, c.window);
        c.controlHover = ntAdwaitaOver(c.controlHover, c.window);
        c.field = c.card;
        c.selection = ntAdwaitaOver(c.selection, c.card);
    }
    return c;
}

} // namespace

// Shading an accent takes many conversions of color spaces, some 20 ms of them, and every widget asks for its palette
// again and again: so each appearance is worked out once.
NtAdwaitaColors ntAdwaitaColors(bool dark, bool highContrast, const QColor &accent) {
    const quint64 key = (accent.isValid() ? (quint64(1) << 24) | (accent.rgb() & 0xFFFFFFU) : 0U) |
                        (dark ? quint64(1) << 25 : 0U) | (highContrast ? quint64(1) << 26 : 0U);
    static std::mutex mutex;
    static std::map<quint64, NtAdwaitaColors> known;
    const std::lock_guard<std::mutex> lock(mutex);
    if (const auto it = known.find(key); it != known.end())
        return it->second;
    // Applications use a few. One that makes up highlight colors as it goes starts again now and then.
    if (known.size() >= 64)
        known.clear();
    return known.emplace(key, workOutColors(dark, highContrast, accent)).first->second;
}

QPalette ntAdwaitaPalette(const NtAdwaitaColors &c) {
    QPalette palette;
    const QColor button = ntAdwaitaOver(c.control, c.window);
    const QColor edge = ntAdwaitaOver(c.hairline, c.window);
    // Every other row of a list or table: half of the way from the surface to a control.
    QColor half = c.control;
    half.setAlpha(c.control.alpha() / 2);
    const QColor stripe = c.borderWidth ? c.sidebar : ntAdwaitaOver(half, c.card);
    const bool dark = luminance(c.window) < luminance(c.text);
    const std::initializer_list<std::pair<QPalette::ColorRole, QColor>> roles = {
        {QPalette::Window, c.window},
        {QPalette::WindowText, c.text},
        {QPalette::Base, c.card},
        {QPalette::AlternateBase, stripe},
        {QPalette::Text, c.text},
        {QPalette::Button, button},
        {QPalette::ButtonText, c.text},
        {QPalette::BrightText, c.onAccent},
        {QPalette::Highlight, c.accentFill},
        {QPalette::HighlightedText, c.onAccent},
        {QPalette::Link, c.accentText},
        {QPalette::LinkVisited, c.accentText},
        {QPalette::ToolTipBase, c.tooltip},
        {QPalette::ToolTipText, c.tooltipText},
        {QPalette::PlaceholderText, c.secondaryText},
        // The shades that widgets draw edges with, from the lightest to the darkest.
        {QPalette::Light, dark ? c.segment : c.card},
        {QPalette::Midlight, dark ? c.popover : c.sidebar},
        {QPalette::Mid, edge},
        {QPalette::Dark, dark ? c.sidebar : ntAdwaitaOver(c.controlHover, c.window)},
        {QPalette::Shadow, QColor(0, 0, 0)},
    };
    for (const auto &[role, color] : roles)
        palette.setColor(role, color);
    for (const QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        palette.setColor(QPalette::Disabled, role, c.disabledText);
    palette.setColor(QPalette::Disabled, QPalette::Highlight, button);
    palette.setColor(QPalette::Disabled, QPalette::HighlightedText, c.disabledText);
    return palette;
}

NtAdwaitaDensity ntAdwaitaDensityFromName(const QString &name, NtAdwaitaDensity fallback) {
    const QString wanted = name.trimmed().toLower();
    if (wanted == QLatin1String("compact"))
        return NtAdwaitaDensity::Compact;
    if (wanted == QLatin1String("default"))
        return NtAdwaitaDensity::Default;
    if (wanted == QLatin1String("touch"))
        return NtAdwaitaDensity::Touch;
    return fallback;
}

NtAdwaitaDensity ntAdwaitaDensity(const QObject *application) {
    const char *variable = std::getenv("NT_STYLE_DENSITY");
    const NtAdwaitaDensity user =
        variable ? ntAdwaitaDensityFromName(QString::fromLocal8Bit(variable)) : NtAdwaitaDensity::Default;
    if (!application)
        return user;
    return ntAdwaitaDensityFromName(application->property("ntDensity").toString(), user);
}

NtAdwaitaMetrics ntAdwaitaMetrics(NtAdwaitaDensity density) {
    NtAdwaitaMetrics metrics;
    if (density == NtAdwaitaDensity::Compact) {
        metrics.controlHeight = 28;
    } else if (density == NtAdwaitaDensity::Touch) {
        metrics.controlHeight = 44;
        metrics.controlRadius = 10;
    }
    metrics.rowHeight = metrics.controlHeight + 20;
    return metrics;
}

QFont ntAdwaitaFont(const QFont &base, NtAdwaitaTextRole role) {
    // The type of the design, in its pixels, where body text has 14.
    double pixels = 14;
    QFont::Weight weight = QFont::Medium;
    switch (role) {
    case NtAdwaitaTextRole::Title:
        pixels = 26;
        weight = QFont::Bold;
        break;
    case NtAdwaitaTextRole::Heading:
        pixels = 18;
        weight = QFont::DemiBold;
        break;
    case NtAdwaitaTextRole::Body:
        break;
    case NtAdwaitaTextRole::Caption:
        pixels = 12;
        weight = QFont::Normal;
        break;
    }
    QFont font = base;
    if (base.pointSizeF() > 0)
        font.setPointSizeF(base.pointSizeF() * pixels / 14);
    else if (base.pixelSize() > 0)
        font.setPixelSize(static_cast<int>(std::lround(base.pixelSize() * pixels / 14)));
    font.setWeight(weight);
    return font;
}

} // namespace QtPrivate
