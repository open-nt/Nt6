// MIT License - see LICENSE
#pragma once

#include <QtWidgets/qmaterialstyle.h>
#include <QtWidgets/qproxystyle.h>

#include <vector>

namespace QtPrivate {

// The QMaterialStyle that `style` is, or that a QProxyStyle (or a chain of them) hands everything to; null for any
// other style. The widgets and the style ask through this, so that an application that wraps the style in a
// QProxyStyle keeps all of Material.
inline QMaterialStyle *materialStyle(const QStyle *style) {
    while (style) {
        if (const auto *material = qobject_cast<const QMaterialStyle *>(style))
            return const_cast<QMaterialStyle *>(material); // NOLINT(cppcoreguidelines-pro-type-const-cast)
        const auto *proxy = qobject_cast<const QProxyStyle *>(style);
        style = proxy ? proxy->baseStyle() : nullptr;
    }
    return nullptr;
}

// The middle tones (500) of the system's five palettes of dynamic color, on Android 12 and later: the first, second
// and third accent and the first and second neutral, in that order; empty elsewhere. A test says what they are with
// setMaterialSystemPalettes() (null gives the system's again).
using MaterialSystemPalettes = std::vector<QColor> (*)();
void setMaterialSystemPalettes(MaterialSystemPalettes palettes);
std::vector<QColor> materialSystemPalettes();

} // namespace QtPrivate
