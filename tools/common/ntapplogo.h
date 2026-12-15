// MIT License - see LICENSE
//
// The Nt logo (assets/nt-logo.svg) as the window icon of the Nt desktop tools (ntlinguist, ntdesigner, ntgltfview),
// which a desktop's dock and task bar show when no installed desktop entry names one. A tool compiles the logo in at
// :/nt/logo/nt-logo.svg with nt_add_resources() and links with Nt SVG.
#pragma once

#include <QtGui/qicon.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpixmap.h>
#include <QtSvg/qsvgrenderer.h>

namespace NtTools {

// The logo drawn \a size logical pixels square at the device pixel ratio \a ratio; a null pixmap without the resource.
inline QPixmap ntLogoPixmap(int size, qreal ratio = 1.0) {
    QSvgRenderer renderer(QStringLiteral(":/nt/logo/nt-logo.svg"));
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

// The logo at the sizes of a title bar, a task bar, a dock and a launcher.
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
