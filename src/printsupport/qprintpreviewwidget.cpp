// MIT License - see LICENSE
#include <QtPrintSupport/qprintpreviewwidget.h>

#include "qprinter_p.h"

#include <QtGui/qevent.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpalette.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qscrollarea.h>
#include <QtWidgets/qscrollbar.h>

#include <algorithm>
#include <cmath>

namespace {

constexpr int kSpacing = 12;     // pixels between pages and around them
constexpr int kPreviewDpi = 96;  // the resolution pages are painted at
constexpr qreal kMinZoom = 0.05; // zoom factors are kept within these
constexpr qreal kMaxZoom = 16.0;

// The widget in the scroll area that draws the pages.
class PreviewCanvas : public QWidget {
public:
    explicit PreviewCanvas(const std::vector<QtPrivate::PreviewPage> *pages) : m_pages(pages) {}

    // Sets where each page goes, in pixels from the top left of the content, and the size of the content.
    void setGeometryOfPages(std::vector<QRect> rects, QSize content) {
        m_rects = std::move(rects);
        m_content = content;
        setMinimumSize(content);
        update();
    }
    // The left edge of the content, centered when the canvas is wider than it.
    int originX() const { return std::max(0, (width() - m_content.width()) / 2); }
    const std::vector<QRect> &rects() const { return m_rects; }

protected:
    void paintEvent(QPaintEvent *event) override {
        QPainter painter(this);
        painter.fillRect(event->rect(), palette().color(QPalette::Dark));
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        const int x0 = originX();
        for (std::size_t i = 0; i < m_rects.size() && i < m_pages->size(); ++i) {
            const QRect page = m_rects[i].translated(x0, 0);
            if (!page.adjusted(-4, -4, 4, 4).intersects(event->rect()))
                continue;
            painter.fillRect(page.translated(3, 3), QColor(0, 0, 0, 60));
            painter.fillRect(page, Qt::white);
            const QtPrivate::PreviewPage &p = (*m_pages)[i];
            const QRectF full = p.layout.fullRect(QPageLayout::Point);
            const QRectF paint = p.layout.paintRect(QPageLayout::Point);
            if (full.width() <= 0 || full.height() <= 0)
                continue;
            const qreal sx = page.width() / full.width();
            const qreal sy = page.height() / full.height();
            const QRectF target(page.x() + paint.x() * sx, page.y() + paint.y() * sy, paint.width() * sx,
                                paint.height() * sy);
            painter.drawImage(target, p.image);
            painter.setPen(QColor(0, 0, 0, 90));
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(page.adjusted(0, 0, -1, -1));
        }
    }

private:
    const std::vector<QtPrivate::PreviewPage> *m_pages;
    std::vector<QRect> m_rects;
    QSize m_content;
};

} // namespace

struct QPrintPreviewWidget::Data {
    QPrinter *printer = nullptr;
    std::unique_ptr<QPrinter> ownPrinter;
    std::vector<QtPrivate::PreviewPage> pages;
    QScrollArea *scroll = nullptr;
    PreviewCanvas *canvas = nullptr;
    ViewMode viewMode = SinglePageView;
    ZoomMode zoomMode = FitToWidth;
    qreal zoom = 1.0;
    int current = 1;
    bool generated = false;
    bool scrolling = false;
};

/*!
    \class QPrintPreviewWidget
    \inmodule NtPrintSupport
    \since 6.2
    \brief The QPrintPreviewWidget class provides a widget for previewing page layouts for printer output.

    The widget shows the pages of a document as they will be printed. It
    asks for them with paintRequested(), the first time it is shown and on
    updatePreview(); paint the document on the printer it passes, as for
    printing:

    \code
    QPrinter printer;
    auto *preview = new QPrintPreviewWidget(&printer, window);
    QObject::connect(preview, &QPrintPreviewWidget::paintRequested, editor,
                     [editor](QPrinter *printer) { editor->print(printer); });
    \endcode

    The pages are shown one under another, in pairs, or all at once (see
    ViewMode), at a zoom factor where 1.0 is their real size on the screen,
    or fitted to the width or to the view (see ZoomMode). print() paints the
    document on the printer again, for real.

    \differences
    While the preview asks for the pages, the printer is in a preview mode:
    resolution() reports 96 dots per inch and the pages are painted on
    images at that resolution, not recorded as pictures, so zooming far in
    shows their pixels. Facing pages start with page 1 on the left.
    \enddifferences

    \sa QPrintPreviewDialog, QPrinter
*/

/*!
    \enum QPrintPreviewWidget::ViewMode

    \value SinglePageView One page beside another, under each other.
    \value FacingPagesView Pages in pairs, as in a book.
    \value AllPagesView All pages in a grid.
*/

/*!
    \enum QPrintPreviewWidget::ZoomMode

    \value CustomZoom The zoom factor of setZoomFactor().
    \value FitToWidth The pages fill the width of the view, the default.
    \value FitInView A whole page fits in the view.
*/

/*!
    Constructs a preview with the given \a parent and window \a flags of the
    document painted on \a printer.
*/
QPrintPreviewWidget::QPrintPreviewWidget(QPrinter *printer, QWidget *parent, Qt::WindowFlags flags)
    : QWidget(parent, flags), m_d(std::make_unique<Data>()) {
    init(printer);
}

/*!
    Constructs a preview with the given \a parent and window \a flags, with
    a printer of its own for the default printer.
*/
QPrintPreviewWidget::QPrintPreviewWidget(QWidget *parent, Qt::WindowFlags flags)
    : QWidget(parent, flags), m_d(std::make_unique<Data>()) {
    m_d->ownPrinter = std::make_unique<QPrinter>();
    init(m_d->ownPrinter.get());
}

/*!
    Destroys the preview.
*/
QPrintPreviewWidget::~QPrintPreviewWidget() = default;

void QPrintPreviewWidget::init(QPrinter *printer) {
    m_d->printer = printer;
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    m_d->scroll = new QScrollArea;
    m_d->scroll->setWidgetResizable(true);
    m_d->canvas = new PreviewCanvas(&m_d->pages);
    m_d->scroll->setWidget(m_d->canvas);
    layout->addWidget(m_d->scroll);
    connect(m_d->scroll->verticalScrollBar(), &QAbstractSlider::valueChanged, this, [this](int value) {
        if (m_d->scrolling)
            return;
        const std::vector<QRect> &rects = m_d->canvas->rects();
        const int middle = value + m_d->scroll->viewport()->height() / 2;
        int page = 1;
        for (std::size_t i = 0; i < rects.size(); ++i)
            if (rects[i].top() <= middle)
                page = static_cast<int>(i) + 1;
        if (page != m_d->current) {
            m_d->current = page;
            emit previewChanged();
        }
    });
}

/*!
    Returns the zoom factor: 1.0 shows the pages at their real size on the
    screen.
*/
qreal QPrintPreviewWidget::zoomFactor() const { return m_d->zoom; }

/*!
    Returns the orientation of the printer's pages.
*/
QPageLayout::Orientation QPrintPreviewWidget::orientation() const {
    return m_d->printer ? m_d->printer->pageLayout().orientation() : QPageLayout::Portrait;
}

/*!
    Returns how the pages are arranged. The default is SinglePageView.
*/
QPrintPreviewWidget::ViewMode QPrintPreviewWidget::viewMode() const { return m_d->viewMode; }

/*!
    Returns how the zoom factor is chosen. The default is FitToWidth.
*/
QPrintPreviewWidget::ZoomMode QPrintPreviewWidget::zoomMode() const { return m_d->zoomMode; }

/*!
    Returns the page at the middle of the view, counted from 1, or 0 if
    there are no pages.
*/
int QPrintPreviewWidget::currentPage() const { return m_d->pages.empty() ? 0 : m_d->current; }

/*!
    Returns the number of pages of the document.
*/
int QPrintPreviewWidget::pageCount() const { return static_cast<int>(m_d->pages.size()); }

/*!
    \reimp

    Asks for the pages the first time the preview is shown with \a visible
    \c true.
*/
void QPrintPreviewWidget::setVisible(bool visible) {
    QWidget::setVisible(visible);
    if (visible && !m_d->generated)
        updatePreview();
}

/*!
    Paints the document on the printer, for printing, by emitting
    paintRequested().
*/
void QPrintPreviewWidget::print() {
    if (m_d->printer)
        emit paintRequested(m_d->printer);
}

/*!
    Zooms in by \a factor, and sets the zoom mode to CustomZoom.
*/
void QPrintPreviewWidget::zoomIn(qreal factor) { setZoomFactor(m_d->zoom * factor); }

/*!
    Zooms out by \a factor, and sets the zoom mode to CustomZoom.
*/
void QPrintPreviewWidget::zoomOut(qreal factor) {
    if (factor > 0)
        setZoomFactor(m_d->zoom / factor);
}

/*!
    Sets the zoom factor to \a zoomFactor, and the zoom mode to CustomZoom.
*/
void QPrintPreviewWidget::setZoomFactor(qreal zoomFactor) {
    m_d->zoomMode = CustomZoom;
    m_d->zoom = std::clamp(zoomFactor, kMinZoom, kMaxZoom);
    layoutPages();
    emit previewChanged();
}

/*!
    Sets the orientation of the printer's pages to \a orientation and asks
    for the pages again.
*/
void QPrintPreviewWidget::setOrientation(QPageLayout::Orientation orientation) {
    if (!m_d->printer)
        return;
    m_d->printer->setPageOrientation(orientation);
    updatePreview();
}

/*!
    Sets how the pages are arranged to \a viewMode.
*/
void QPrintPreviewWidget::setViewMode(QPrintPreviewWidget::ViewMode viewMode) {
    m_d->viewMode = viewMode;
    if (viewMode == AllPagesView)
        m_d->zoomMode = FitInView;
    layoutPages();
    emit previewChanged();
}

/*!
    Sets how the zoom factor is chosen to \a zoomMode.
*/
void QPrintPreviewWidget::setZoomMode(QPrintPreviewWidget::ZoomMode zoomMode) {
    m_d->zoomMode = zoomMode;
    layoutPages();
    emit previewChanged();
}

/*!
    Scrolls to the page \a page, counted from 1.
*/
void QPrintPreviewWidget::setCurrentPage(int page) {
    if (page < 1 || page > pageCount())
        return;
    m_d->current = page;
    const QRect rect = m_d->canvas->rects()[static_cast<std::size_t>(page - 1)];
    m_d->scrolling = true;
    m_d->scroll->verticalScrollBar()->setValue(rect.top() - kSpacing);
    m_d->scrolling = false;
    emit previewChanged();
}

/*!
    Sets the zoom mode to FitToWidth.
*/
void QPrintPreviewWidget::fitToWidth() { setZoomMode(FitToWidth); }

/*!
    Sets the zoom mode to FitInView.
*/
void QPrintPreviewWidget::fitInView() { setZoomMode(FitInView); }

/*!
    Sets the orientation to landscape.
*/
void QPrintPreviewWidget::setLandscapeOrientation() { setOrientation(QPageLayout::Landscape); }

/*!
    Sets the orientation to portrait.
*/
void QPrintPreviewWidget::setPortraitOrientation() { setOrientation(QPageLayout::Portrait); }

/*!
    Sets the view mode to SinglePageView.
*/
void QPrintPreviewWidget::setSinglePageViewMode() { setViewMode(SinglePageView); }

/*!
    Sets the view mode to FacingPagesView.
*/
void QPrintPreviewWidget::setFacingPagesViewMode() { setViewMode(FacingPagesView); }

/*!
    Sets the view mode to AllPagesView.
*/
void QPrintPreviewWidget::setAllPagesViewMode() { setViewMode(AllPagesView); }

/*!
    Asks for the pages again, with paintRequested(), and shows them.
*/
void QPrintPreviewWidget::updatePreview() {
    generate();
    layoutPages();
    emit previewChanged();
}

void QPrintPreviewWidget::generate() {
    m_d->generated = true;
    m_d->pages.clear();
    if (!m_d->printer)
        return;
    QtPrivate::PrinterAccess::setPreview(*m_d->printer, true, kPreviewDpi);
    if (!QtPrivate::PrinterAccess::isPreview(*m_d->printer))
        return; // the printer is printing
    emit paintRequested(m_d->printer);
    QtPrivate::PrinterAccess::setPreview(*m_d->printer, false);
    m_d->pages = QtPrivate::PrinterAccess::takePages(*m_d->printer);
    m_d->current = std::clamp(m_d->current, 1, std::max(1, pageCount()));
}

// Works out the zoom factor of the fitting modes and where each page goes.
void QPrintPreviewWidget::layoutPages() {
    const std::vector<QtPrivate::PreviewPage> &pages = m_d->pages;
    const qreal dpi = logicalDpiX() > 0 ? logicalDpiX() : 96;
    // The size of each page at zoom 1, in screen pixels.
    std::vector<QSizeF> sizes;
    QSizeF largest(1, 1);
    for (const QtPrivate::PreviewPage &page : pages) {
        const QSizeF size = page.layout.fullRect(QPageLayout::Inch).size() * dpi;
        sizes.push_back(size);
        largest = largest.expandedTo(size);
    }
    const int count = static_cast<int>(pages.size());
    int columns = 1;
    if (m_d->viewMode == FacingPagesView)
        columns = 2;
    else if (m_d->viewMode == AllPagesView)
        columns = std::max(1, static_cast<int>(std::ceil(std::sqrt(static_cast<double>(std::max(1, count))))));

    // Leave room for the vertical scroll bar, which pages fitted to the width usually need.
    QSize view = m_d->scroll->viewport()->size();
    if (!m_d->scroll->verticalScrollBar()->isVisible())
        view.rwidth() -= m_d->scroll->verticalScrollBar()->sizeHint().width();
    const qreal fitWidth = (view.width() - kSpacing * (columns + 1)) / (columns * largest.width());
    int rows = 1;
    if (m_d->viewMode == AllPagesView)
        rows = std::max(1, (count + columns - 1) / columns);
    const qreal fitHeight = (view.height() - kSpacing * (rows + 1)) / (rows * largest.height());
    if (m_d->zoomMode == FitToWidth)
        m_d->zoom = std::clamp(fitWidth, kMinZoom, kMaxZoom);
    else if (m_d->zoomMode == FitInView)
        m_d->zoom = std::clamp(std::min(fitWidth, fitHeight), kMinZoom, kMaxZoom);

    const qreal zoom = m_d->zoom;
    const int cellWidth = qRound(largest.width() * zoom);
    std::vector<QRect> rects;
    int y = kSpacing;
    int rowHeight = 0;
    for (int i = 0; i < count; ++i) {
        const int column = i % columns;
        if (column == 0 && i > 0) {
            y += rowHeight + kSpacing;
            rowHeight = 0;
        }
        const QSize size(qRound(sizes[static_cast<std::size_t>(i)].width() * zoom),
                         qRound(sizes[static_cast<std::size_t>(i)].height() * zoom));
        const int x = kSpacing + column * (cellWidth + kSpacing) + (cellWidth - size.width()) / 2;
        rects.emplace_back(QPoint(x, y), size);
        rowHeight = std::max(rowHeight, size.height());
    }
    const QSize content(kSpacing + columns * (cellWidth + kSpacing), y + rowHeight + kSpacing);
    m_d->canvas->setGeometryOfPages(std::move(rects), content);
}

/*!
    \reimp

    Fits the pages to the new size of the widget in the fitting zoom modes,
    as \a event reports it.
*/
void QPrintPreviewWidget::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    if (m_d->zoomMode != CustomZoom)
        layoutPages();
}

#include "moc_qprintpreviewwidget.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
