// MIT License - see LICENSE
#include <QtPdfWidgets/qpdfview.h>

#include <QtCore/qpointer.h>
#include <QtGui/qevent.h>
#include <QtGui/qpainter.h>
#include <QtPdf/qpdfdocument.h>
#include <QtPdf/qpdfpagenavigator.h>
#include <QtPdf/qpdfsearchmodel.h>
#include <QtWidgets/qscrollbar.h>

#include <algorithm>
#include <cmath>
#include <map>

/*!
    \module NtPdfWidgets
    \title Nt PDF Widgets C++ Classes
    \brief Widgets that show PDF documents.
    \cmaketarget Nt::PdfWidgets

    QPdfView shows the pages of a QPdfDocument in a scroll area; QPdfPageSelector picks a page by its label.
    See \l{Using Nt PDF}.
*/

/*!
    \class QPdfView
    \brief The QPdfView class is a widget that shows the pages of a PDF document.
    \since 6.4

    Give it a document; it shows one page at a time or all of them one below the other, at a zoom factor or
    fitted to the width or the whole of the view:

    \code
    auto *document = new QPdfDocument(this);
    document->load("manual.pdf");
    auto *view = new QPdfView(this);
    view->setDocument(document);
    view->setPageMode(QPdfView::PageMode::MultiPage);
    view->setZoomMode(QPdfView::ZoomMode::FitToWidth);
    \endcode

    pageNavigator() is where the view is in the document: jump to a page with it, and follow it to know which
    page is shown. With a search model, the results on the pages are highlighted, and the current one is
    scrolled into view.

    \differences
    Pages are rendered in the thread of the view when they are first shown at a size, and kept until the size
    changes.
    \enddifferences

    \sa QPdfDocument, QPdfPageNavigator, QPdfSearchModel
*/

/*!
    \enum QPdfView::PageMode

    This enum describes how many pages are shown.

    \value SinglePage The current page of the navigator only.
    \value MultiPage All of the pages, one below the other.
*/

/*!
    \enum QPdfView::ZoomMode

    This enum describes how big the pages are shown.

    \value Custom At zoomFactor(), where 1 shows a page at its size in points on the screen.
    \value FitToWidth As wide as the view, less the document margins.
    \value FitInView As big as the whole page fits in the view.
*/

struct QPdfView::Data {
    QPointer<QPdfDocument> document;
    QPdfPageNavigator *navigator = nullptr;
    QPointer<QPdfSearchModel> searchModel;
    int currentResult = -1;
    PageMode pageMode = PageMode::SinglePage;
    ZoomMode zoomMode = ZoomMode::Custom;
    qreal zoomFactor = 1.0;
    int pageSpacing = 3;
    QMargins margins = QMargins(6, 6, 6, 6);
    QList<QMetaObject::Connection> documentConnections;
    QList<QMetaObject::Connection> searchConnections;
    // Layout: the rectangle of each page in the contents, in pixels.
    std::vector<QRect> pageRects;
    QSize contentSize;
    qreal scale = 1.0; // pixels per point
    std::map<int, QImage> cache;
    QSize cacheKey;
    bool updatingNavigator = false;
};

/*!
    \fn QPdfView::QPdfView()

    Constructs a view without a parent.
*/

/*!
    Constructs a view with the given \a parent.
*/
QPdfView::QPdfView(QWidget *parent) : QAbstractScrollArea(parent), d(std::make_unique<Data>()) {
    d->navigator = new QPdfPageNavigator(this);
    connect(d->navigator, &QPdfPageNavigator::jumped, this, [this] { scrollToCurrent(); });
    connect(d->navigator, &QPdfPageNavigator::currentPageChanged, this, [this] {
        if (d->pageMode == PageMode::SinglePage && !d->updatingNavigator) {
            relayout();
            viewport()->update();
        }
    });
    verticalScrollBar()->setSingleStep(20);
    horizontalScrollBar()->setSingleStep(20);
}

/*!
    Destroys the view.
*/
QPdfView::~QPdfView() = default;

/*!
    Sets the document that is shown to \a document.
*/
void QPdfView::setDocument(QPdfDocument *document) {
    if (d->document == document)
        return;
    for (const auto &c : d->documentConnections)
        QObject::disconnect(c);
    d->documentConnections.clear();
    d->document = document;
    if (document) {
        d->documentConnections.append(connect(document, &QPdfDocument::statusChanged, this, [this] {
            d->navigator->clear();
            d->cache.clear();
            relayout();
            viewport()->update();
        }));
    }
    d->navigator->clear();
    d->cache.clear();
    emit documentChanged(document);
    relayout();
    viewport()->update();
}

/*!
    Returns the document that is shown.
*/
QPdfDocument *QPdfView::document() const { return d->document; }

/*!
    Returns the search model whose results are highlighted.

    \since 6.6
*/
QPdfSearchModel *QPdfView::searchModel() const { return d->searchModel; }

/*!
    Sets the search model whose results are highlighted to \a searchModel.

    \since 6.6
*/
void QPdfView::setSearchModel(QPdfSearchModel *searchModel) {
    if (d->searchModel == searchModel)
        return;
    for (const auto &c : d->searchConnections)
        QObject::disconnect(c);
    d->searchConnections.clear();
    d->searchModel = searchModel;
    if (searchModel) {
        d->searchConnections.append(
            connect(searchModel, &QAbstractItemModel::modelReset, this, [this] { viewport()->update(); }));
    }
    emit searchModelChanged(searchModel);
    viewport()->update();
}

/*!
    Returns the search result that is highlighted as the current one, or -1.

    \since 6.6
*/
int QPdfView::currentSearchResultIndex() const { return d->currentResult; }

/*!
    Highlights the search result \a currentResult as the current one and scrolls it into view.

    \since 6.6
*/
void QPdfView::setCurrentSearchResultIndex(int currentResult) {
    if (d->currentResult == currentResult)
        return;
    d->currentResult = currentResult;
    emit currentSearchResultIndexChanged(currentResult);
    if (d->searchModel && currentResult >= 0) {
        const QPdfLink result = d->searchModel->resultAtIndex(currentResult);
        if (result.isValid())
            d->navigator->jump(result.page(), result.location(), d->navigator->currentZoom());
    }
    viewport()->update();
}

/*!
    Returns the navigator that holds the current page and the history of the view.
*/
QPdfPageNavigator *QPdfView::pageNavigator() const { return d->navigator; }

/*!
    Returns whether one page or all pages are shown.
*/
QPdfView::PageMode QPdfView::pageMode() const { return d->pageMode; }

/*!
    Shows one page or all pages, as \a mode says.
*/
void QPdfView::setPageMode(PageMode mode) {
    if (d->pageMode == mode)
        return;
    d->pageMode = mode;
    emit pageModeChanged(mode);
    relayout();
    scrollToCurrent();
    viewport()->update();
}

/*!
    Returns how the size of the pages is chosen.
*/
QPdfView::ZoomMode QPdfView::zoomMode() const { return d->zoomMode; }

/*!
    Chooses the size of the pages as \a mode says.
*/
void QPdfView::setZoomMode(ZoomMode mode) {
    if (d->zoomMode == mode)
        return;
    d->zoomMode = mode;
    emit zoomModeChanged(mode);
    relayout();
    viewport()->update();
}

/*!
    Returns the zoom factor of the Custom zoom mode.
*/
qreal QPdfView::zoomFactor() const { return d->zoomFactor; }

/*!
    Sets the zoom factor of the Custom zoom mode to \a factor.
*/
void QPdfView::setZoomFactor(qreal factor) {
    if (factor <= 0 || qFuzzyCompare(d->zoomFactor, factor))
        return;
    d->zoomFactor = factor;
    emit zoomFactorChanged(factor);
    relayout();
    viewport()->update();
}

/*!
    Returns the space between pages, in pixels.
*/
int QPdfView::pageSpacing() const { return d->pageSpacing; }

/*!
    Sets the space between pages to \a spacing pixels.
*/
void QPdfView::setPageSpacing(int spacing) {
    if (d->pageSpacing == spacing)
        return;
    d->pageSpacing = spacing;
    emit pageSpacingChanged(spacing);
    relayout();
    viewport()->update();
}

/*!
    Returns the margins around the pages, in pixels.
*/
QMargins QPdfView::documentMargins() const { return d->margins; }

/*!
    Sets the margins around the pages to \a margins, in pixels.
*/
void QPdfView::setDocumentMargins(QMargins margins) {
    if (d->margins == margins)
        return;
    d->margins = margins;
    emit documentMarginsChanged(margins);
    relayout();
    viewport()->update();
}

void QPdfView::relayout() {
    d->pageRects.clear();
    QPdfDocument *document = d->document;
    const int count = document ? document->pageCount() : 0;
    const int dpi = logicalDpiY();
    const qreal pointToPixel = (dpi > 0 ? dpi : 96) / 72.0;
    const QSize area = viewport()->size();
    const int availableWidth = std::max(1, area.width() - d->margins.left() - d->margins.right());
    const int availableHeight = std::max(1, area.height() - d->margins.top() - d->margins.bottom());
    // The pages that decide the size: the current one, or all of them.
    QSizeF largest;
    const int current = std::clamp(d->navigator->currentPage(), 0, std::max(0, count - 1));
    for (int page = 0; page < count; ++page) {
        if (d->pageMode == PageMode::SinglePage && page != current)
            continue;
        const QSizeF size = document->pagePointSize(page);
        largest = QSizeF(std::max(largest.width(), size.width()), std::max(largest.height(), size.height()));
    }
    qreal zoom = d->zoomFactor;
    if (!largest.isEmpty()) {
        const qreal fitWidth = availableWidth / (largest.width() * pointToPixel);
        const qreal fitHeight = availableHeight / (largest.height() * pointToPixel);
        if (d->zoomMode == ZoomMode::FitToWidth)
            zoom = fitWidth;
        else if (d->zoomMode == ZoomMode::FitInView)
            zoom = std::min(fitWidth, fitHeight);
    }
    d->scale = zoom * pointToPixel;
    int y = d->margins.top();
    int widest = 0;
    d->pageRects.assign(static_cast<std::size_t>(count), QRect());
    for (int page = 0; page < count; ++page) {
        if (d->pageMode == PageMode::SinglePage && page != current)
            continue;
        const QSizeF size = document->pagePointSize(page) * d->scale;
        const QSize pixels(std::max(1, qRound(size.width())), std::max(1, qRound(size.height())));
        d->pageRects[static_cast<std::size_t>(page)] = QRect(QPoint(0, y), pixels);
        y += pixels.height() + d->pageSpacing;
        widest = std::max(widest, pixels.width());
    }
    if (count > 0)
        y -= d->pageSpacing;
    const int contentWidth = std::max(area.width(), widest + d->margins.left() + d->margins.right());
    for (QRect &r : d->pageRects) {
        if (!r.isNull())
            r.moveLeft((contentWidth - r.width()) / 2);
    }
    d->contentSize = QSize(contentWidth, y + d->margins.bottom());
    horizontalScrollBar()->setRange(0, std::max(0, d->contentSize.width() - area.width()));
    horizontalScrollBar()->setPageStep(area.width());
    verticalScrollBar()->setRange(0, std::max(0, d->contentSize.height() - area.height()));
    verticalScrollBar()->setPageStep(area.height());
}

void QPdfView::scrollToCurrent() {
    const int page = d->navigator->currentPage();
    if (page < 0 || static_cast<std::size_t>(page) >= d->pageRects.size())
        return;
    if (d->pageMode == PageMode::SinglePage)
        relayout();
    const QRect r = d->pageRects[static_cast<std::size_t>(page)];
    const QPointF location = d->navigator->currentLocation() * d->scale;
    d->updatingNavigator = true;
    verticalScrollBar()->setValue(r.top() + qRound(location.y()) - d->margins.top());
    if (location.x() > 0)
        horizontalScrollBar()->setValue(r.left() + qRound(location.x()));
    d->updatingNavigator = false;
    viewport()->update();
}

void QPdfView::currentPageFromScroll() {
    if (d->pageMode != PageMode::MultiPage || d->updatingNavigator || d->pageRects.empty())
        return;
    const int top = verticalScrollBar()->value();
    int page = 0;
    for (std::size_t i = 0; i < d->pageRects.size(); ++i) {
        if (d->pageRects[i].bottom() >= top + d->margins.top()) {
            page = static_cast<int>(i);
            break;
        }
    }
    const QRect r = d->pageRects[static_cast<std::size_t>(page)];
    const QPointF location(0, std::max(0.0, (top + d->margins.top() - r.top()) / d->scale));
    d->updatingNavigator = true;
    d->navigator->update(page, location, d->navigator->currentZoom());
    d->updatingNavigator = false;
}

/*!
    \reimp
*/
void QPdfView::paintEvent(QPaintEvent *event) {
    Q_UNUSED(event);
    QPainter painter(viewport());
    painter.fillRect(viewport()->rect(), palette().brush(QPalette::Dark));
    QPdfDocument *document = d->document;
    if (!document || document->status() != QPdfDocument::Status::Ready)
        return;
    const QPoint offset(horizontalScrollBar()->value(), verticalScrollBar()->value());
    const QRect visible(offset, viewport()->size());
    const qreal ratio = devicePixelRatioF() > 0 ? devicePixelRatioF() : 1.0;
    const QSize key(qRound(d->scale * 1000), qRound(ratio * 100));
    if (key != d->cacheKey) {
        d->cache.clear();
        d->cacheKey = key;
    }
    std::vector<int> shown;
    for (std::size_t i = 0; i < d->pageRects.size(); ++i) {
        const QRect r = d->pageRects[i];
        if (r.isNull() || !r.intersects(visible))
            continue;
        const int page = static_cast<int>(i);
        shown.push_back(page);
        QImage &image = d->cache[page];
        if (image.isNull())
            image = document->render(page, QSize(qRound(r.width() * ratio), qRound(r.height() * ratio)));
        const QRectF target(r.translated(-offset));
        // The page is paper: white under what it draws.
        painter.fillRect(target, Qt::white);
        painter.drawImage(target, image);
        if (d->searchModel) {
            const QList<QPdfLink> results = d->searchModel->resultsOnPage(page);
            const QPdfLink current = d->searchModel->resultAtIndex(d->currentResult);
            for (const QPdfLink &result : results) {
                const bool isCurrent =
                    current.isValid() && current.page() == page && current.rectangles() == result.rectangles();
                for (const QRectF &rect : result.rectangles()) {
                    const QRectF highlight(target.left() + rect.left() * d->scale, target.top() + rect.top() * d->scale,
                                           rect.width() * d->scale, rect.height() * d->scale);
                    painter.fillRect(highlight, isCurrent ? QColor(255, 128, 0, 128) : QColor(255, 255, 0, 96));
                }
            }
        }
    }
    // Keep only the pages that are shown, and a few others.
    if (d->cache.size() > 8) {
        for (auto it = d->cache.begin(); it != d->cache.end();) {
            if (std::find(shown.begin(), shown.end(), it->first) == shown.end())
                it = d->cache.erase(it);
            else
                ++it;
        }
    }
}

/*!
    \reimp
*/
void QPdfView::resizeEvent(QResizeEvent *event) {
    QAbstractScrollArea::resizeEvent(event);
    relayout();
    viewport()->update();
}

/*!
    \reimp
*/
void QPdfView::scrollContentsBy(int dx, int dy) {
    Q_UNUSED(dx);
    Q_UNUSED(dy);
    currentPageFromScroll();
    viewport()->update();
}

/*!
    \fn void QPdfView::documentChanged(QPdfDocument *document)

    This signal is emitted when the document changes to \a document.
*/

/*!
    \fn void QPdfView::pageModeChanged(QPdfView::PageMode pageMode)

    This signal is emitted when the page mode changes to \a pageMode.
*/

/*!
    \fn void QPdfView::zoomModeChanged(QPdfView::ZoomMode zoomMode)

    This signal is emitted when the zoom mode changes to \a zoomMode.
*/

/*!
    \fn void QPdfView::zoomFactorChanged(qreal zoomFactor)

    This signal is emitted when the zoom factor changes to \a zoomFactor.
*/

/*!
    \fn void QPdfView::pageSpacingChanged(int pageSpacing)

    This signal is emitted when the spacing between pages changes to \a pageSpacing.
*/

/*!
    \fn void QPdfView::documentMarginsChanged(QMargins documentMargins)

    This signal is emitted when the margins change to \a documentMargins.
*/

/*!
    \fn void QPdfView::searchModelChanged(QPdfSearchModel *searchModel)

    This signal is emitted when the search model changes to \a searchModel.

    \since 6.6
*/

/*!
    \fn void QPdfView::currentSearchResultIndexChanged(int currentResult)

    This signal is emitted when the current search result changes to \a currentResult.

    \since 6.6
*/

#include "moc_qpdfview.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
