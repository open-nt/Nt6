// MIT License - see LICENSE
#pragma once

#include <QtGui/qimage.h>
#include <QtGui/qpagelayout.h>
#include <QtPrintSupport/qprinter.h>

#include <vector>

namespace QtPrivate {

// One page that a QPrinter painted in preview mode: the paint rectangle of `layout`, at `resolution`, white where
// nothing was painted.
struct PreviewPage {
    QImage image;
    QPageLayout layout;
    int resolution = 96;
};

// What QPrintPreviewWidget does with a QPrinter that applications do not: it paints in preview mode, where the
// pages are kept as images at a screen resolution instead of being printed.
struct PrinterAccess {
    // Switches `printer` to preview mode at `resolution`, or back to what it was. resolution() reports the preview
    // resolution meanwhile.
    static void setPreview(QPrinter &printer, bool preview, int resolution = 96);
    static bool isPreview(const QPrinter &printer);
    // The pages painted in preview mode since the painter last began.
    static std::vector<PreviewPage> takePages(QPrinter &printer);
};

} // namespace QtPrivate
