// MIT License - see LICENSE
//
// The window icon of the Nt desktop tools (ntlinguist, ntdesigner, ntgltfview), which a desktop's dock and task bar
// show when no installed desktop entry names one: the tool's own icon, drawn like the Nt logo (assets/tool-icons), or
// the Nt logo (assets/nt-logo.svg). nt_add_tool_logo() in CMakeLists.txt compiles them in at :/nt/logo/ and names the
// tool's own one in NT_APP_ICON; the tool links with Nt SVG.
#pragma once

#include <QtGui/qicon.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpixmap.h>
#include <QtSvg/qsvgrenderer.h>

namespace NtTools {

// The tool's icon, or the logo, drawn \a size logical pixels square at the device pixel ratio \a ratio; a null pixmap
// without the resource.
inline QPixmap ntLogoPixmap(int size, qreal ratio = 1.0) {
#ifdef NT_APP_ICON
    QSvgRenderer renderer(QStringLiteral(NT_APP_ICON));
#else
    QSvgRenderer renderer(QStringLiteral(":/nt/logo/nt-logo.svg"));
#endif
    if (!renderer.isValid())
        return {};
    const int extent = qRound(size * ratio);
    QPixmap pixmap(extent, extent);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    renderer.render(&painter, QRectF(0, 0, extent, extent));
    painter.end();
    pixmap.setDevicePixelRatio(ratio);
    return pixmap;
}

// The tool's icon, or the logo, at the sizes of a title bar, a task bar, a dock and a launcher.
inline QIcon ntLogoIcon() {
    QIcon icon;
    for (int extent : {16, 22, 24, 32, 48, 64, 128, 256}) {
        const QPixmap pixmap = ntLogoPixmap(extent);
        if (pixmap.isNull())
            return {};
        icon.addPixmap(pixmap);
    }
    return icon;
}

} // namespace NtTools
