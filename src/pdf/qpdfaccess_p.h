// MIT License - see LICENSE
//
// What the classes of Nt PDF share behind their public API: the data of links and selections, and the internal
// document of a QPdfDocument.
#pragma once

#include "qpdfrender_p.h"

#include <QtCore/qlist.h>
#include <QtCore/qpoint.h>
#include <QtCore/qrect.h>
#include <QtCore/qstring.h>
#include <QtCore/qurl.h>
#include <QtGui/qcolor.h>
#include <QtGui/qimage.h>
#include <QtGui/qpolygon.h>
#include <QtPdf/qpdfdocument.h>
#include <QtPdf/qpdflink.h>
#include <QtPdf/qpdfselection.h>

#include <memory>

struct QPdfLink::Data {
    int page = -1;
    QPointF location;
    qreal zoom = 0;
    QUrl url;
    QString contextBefore;
    QString contextAfter;
    QList<QRectF> rectangles;
};

struct QPdfSelection::Data {
    QString text;
    QList<QPolygonF> bounds;
    QRectF boundingRectangle;
    int startIndex = -1;
    int endIndex = -1;
};

namespace QtPdfPrivate {

struct Access {
    using LinkData = QPdfLink::Data;
    using SelectionData = QPdfSelection::Data;
    // The internal document, or null if nothing is loaded.
    static std::shared_ptr<DocumentData> data(const QPdfDocument *document);
    static QPdfLink link(const QPdfLink::Data &data) { return QPdfLink(std::make_shared<QPdfLink::Data>(data)); }
    static QPdfSelection selection(const QPdfSelection::Data &data) {
        return QPdfSelection(std::make_shared<QPdfSelection::Data>(data));
    }
};

// Renders a page as QPdfDocument::render() does; any thread may call it.
QImage renderImage(DocumentData &data, int page, QSize imageSize, QPdfDocumentRenderOptions options,
                   QImage::Format format = QImage::Format_ARGB32, QColor fillColor = Qt::transparent);

// The rectangles of characters `start` to `end` (exclusive) of a page's text, one per line.
QList<QRectF> lineRectangles(const PageText &text, qsizetype start, qsizetype end);

} // namespace QtPdfPrivate
