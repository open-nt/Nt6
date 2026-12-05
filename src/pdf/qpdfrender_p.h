// MIT License - see LICENSE
//
// The page renderer of Nt PDF: it interprets content streams (ISO 32000-2, clauses 8 and 9) and draws them with
// the scanline rasterizer of Nt GUI, and it extracts the text of a page with the position of every character.
#pragma once

#include "qpdffont_p.h"
#include "qpdfobject_p.h"
#include "qrasterizer_p.h"

#include <QtCore/qlist.h>
#include <QtCore/qrect.h>
#include <QtCore/qstring.h>
#include <QtCore/qurl.h>

#include <map>
#include <memory>
#include <mutex>
#include <vector>

namespace QtPdfPrivate {

// One character of the text of a page, in display points: origin at the top left of the page as it is shown,
// y down, with the rotation of the page applied.
struct TextChar {
    QChar ch;
    QRectF box;
    bool generated = false; // a space or line break that the layout implies, not drawn
};

struct PageText {
    QString text;
    std::vector<TextChar> chars; // one per UTF-16 unit of text
};

// A destination in the document: a page and a position on it in display points.
struct Destination {
    int page = -1;
    QPointF location;
    double zoom = 0.0;
};

// A link annotation of a page.
struct PageLink {
    QRectF rect; // display points
    Destination destination;
    QUrl url;
};

// An entry of the outline (bookmarks).
struct OutlineItem {
    QString title;
    Destination destination;
    std::vector<OutlineItem> children;
};

// What QPdfDocument shares with renderers in other threads: the file, and caches of fonts and page text.
class DocumentData {
public:
    File file;

    std::shared_ptr<Font> font(const Object &ref);
    std::shared_ptr<const PageText> text(int page);
    std::vector<PageLink> links(int page);
    std::vector<OutlineItem> outline();
    Destination destination(const Object &dest);
    QString pageLabel(int page);
    // The transformation from the user space of `page` to display points.
    QtRasterPrivate::Mat displayMatrix(int page) const;

private:
    Object findNamedDestination(const QByteArray &name);
    void readOutline(const Object &first, int depth, std::vector<OutlineItem> *items, std::vector<int> &seen);

    std::mutex m_fontMutex;
    std::map<const void *, std::shared_ptr<Font>> m_fontsByDict;
    std::map<qint64, std::shared_ptr<Font>> m_fontsByRef;
    std::mutex m_textMutex;
    std::map<int, std::shared_ptr<const PageText>> m_text;
};

struct RenderOptions {
    bool annotations = false;
    bool grayscale = false;
    bool aliasedText = false;
    bool aliasedPaths = false;
    bool aliasedImages = false;
};

// Draws page `page` of `data` on `surface`, which must already hold the background. `toDevice` maps display
// points to the pixels of the surface.
void renderPage(DocumentData &data, int page, const QtRasterPrivate::Mat &toDevice, QtRasterPrivate::Surface *surface,
                const RenderOptions &options);
// Extracts the text of a page, in reading order, with generated spaces and line breaks.
PageText extractText(DocumentData &data, int page);

} // namespace QtPdfPrivate
