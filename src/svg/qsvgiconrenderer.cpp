// MIT License - see LICENSE
//
// Draws SVG files for QIcon, and SVG data for QImageReader and QImage::load(). Nt GUI cannot depend on Nt SVG, so Nt
// SVG installs these renderers when the program starts. The linker keeps this file in a static link through nt_svg_icon_renderer, which Nt::Svg asks for.

#include "qicon_p.h"
#include "qimagecodecs_p.h"

#include <QtGui/qpainter.h>
#include <QtSvg/qsvgrenderer.h>

namespace {

QImage renderSvgIcon(const QString &fileName, const QSize &size) {
    QSvgRenderer renderer(fileName);
    if (!renderer.isValid() || size.isEmpty())
        return QImage();
    // As large as fits in `size`, keeping the proportions of the document.
    const QSizeF natural = renderer.defaultSize().isEmpty() ? QSizeF(size) : QSizeF(renderer.defaultSize());
    const QSize fitted = natural.scaled(QSizeF(size), Qt::KeepAspectRatio).toSize().expandedTo(QSize(1, 1));
    QImage image(fitted, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    renderer.render(&painter, QRectF(QPointF(0, 0), QSizeF(fitted)));
    return image;
}

// For QImageReader and QImage::load(): the document drawn into exactly `size`, or at its own size if `size` is empty,
// as Qt's SVG image format plugin does.
QImage renderSvgImage(const QByteArray &data, const QSize &size) {
    QSvgRenderer renderer(data);
    if (!renderer.isValid())
        return QImage();
    const QSize out = size.isEmpty() ? renderer.defaultSize() : size;
    if (out.isEmpty())
        return QImage();
    QImage image(out, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    renderer.render(&painter, QRectF(QPointF(0, 0), QSizeF(out)));
    return image;
}

struct Installer {
    Installer() {
        QtPrivate::setScalableIconRenderer(renderSvgIcon);
        NtImageCodecs::setVectorImageRenderer(renderSvgImage);
    }
};

const Installer installer;

} // namespace

// The symbol that makes the linker keep this file, and with it the installer, in a static link.
extern "C" int nt_svg_icon_renderer; // NOLINT(readability-identifier-naming)
int nt_svg_icon_renderer = 1;        // NOLINT(readability-identifier-naming)
