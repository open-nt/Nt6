// MIT License - see LICENSE
#include <QtPdf/qpdfpagerenderer.h>

#include "qpdfaccess_p.h"

#include <QtCore/qpointer.h>
#include <QtCore/qthreadpool.h>
#include <QtPdf/qpdfdocument.h>

#include <mutex>

using namespace QtPdfPrivate;

/*!
    \class QPdfPageRenderer
    \brief The QPdfPageRenderer class renders the pages of a PDF document in the background.
    \since 6.3

    requestPage() asks for a page at a size and returns at once with the number of the request; the image
    arrives later with pageRendered(). In the default MultiThreaded mode, pages are rendered in the threads of
    QThreadPool::globalInstance(), several at a time, and the signal is emitted in the thread of the renderer:

    \code
    auto *renderer = new QPdfPageRenderer(this);
    renderer->setDocument(document);
    connect(renderer, &QPdfPageRenderer::pageRendered, this,
            [this](int page, QSize, const QImage &image, QPdfDocumentRenderOptions, quint64) {
                thumbnails[page]->setPixmap(QPixmap::fromImage(image));
            });
    for (int page = 0; page < document->pageCount(); ++page)
        renderer->requestPage(page, QSize(120, 160));
    \endcode

    \differences
    In SingleThreaded mode the pages are rendered one after another in the thread of the renderer, from its
    event loop. Results of different requests may arrive in any order in MultiThreaded mode.
    \enddifferences
*/

/*!
    \enum QPdfPageRenderer::RenderMode

    This enum describes where pages are rendered.

    \value MultiThreaded In worker threads.
    \value SingleThreaded In the thread of the renderer, from its event loop.
*/

namespace {

// Lets worker threads deliver their images while the renderer lives, and drop them once it is gone.
struct Relay {
    std::mutex mutex;
    QPdfPageRenderer *target = nullptr;
};

} // namespace

struct QPdfPageRenderer::Data {
    QPointer<QPdfDocument> document;
    RenderMode mode = RenderMode::MultiThreaded;
    quint64 nextId = 0;
    std::shared_ptr<Relay> relay = std::make_shared<Relay>();
};

/*!
    \fn QPdfPageRenderer::QPdfPageRenderer()

    Constructs a renderer without a parent.
*/

/*!
    Constructs a renderer with the given \a parent.
*/
QPdfPageRenderer::QPdfPageRenderer(QObject *parent) : QObject(parent), d(std::make_unique<Data>()) {
    d->relay->target = this;
}

/*!
    Destroys the renderer. Pages that are still being rendered are discarded.
*/
QPdfPageRenderer::~QPdfPageRenderer() {
    std::lock_guard<std::mutex> lock(d->relay->mutex);
    d->relay->target = nullptr;
}

/*!
    Returns where pages are rendered.
*/
QPdfPageRenderer::RenderMode QPdfPageRenderer::renderMode() const { return d->mode; }

/*!
    Sets where pages are rendered to \a mode.
*/
void QPdfPageRenderer::setRenderMode(RenderMode mode) {
    if (d->mode == mode)
        return;
    d->mode = mode;
    emit renderModeChanged(mode);
}

/*!
    Returns the document whose pages are rendered.
*/
QPdfDocument *QPdfPageRenderer::document() const { return d->document; }

/*!
    Sets the document whose pages are rendered to \a document.
*/
void QPdfPageRenderer::setDocument(QPdfDocument *document) {
    if (d->document == document)
        return;
    d->document = document;
    emit documentChanged(document);
}

/*!
    Asks for page \a pageNumber rendered at \a imageSize with \a options, and returns the number of the request.
    pageRendered() delivers the image with that number. A request for a page that does not exist, or without a
    document, delivers nothing.
*/
quint64 QPdfPageRenderer::requestPage(int pageNumber, QSize imageSize, QPdfDocumentRenderOptions options) {
    const quint64 id = ++d->nextId;
    const std::shared_ptr<DocumentData> data = Access::data(d->document);
    if (!data || pageNumber < 0 || pageNumber >= data->file.pageCount() || imageSize.isEmpty())
        return id;
    if (d->mode == RenderMode::SingleThreaded) {
        QMetaObject::invokeMethod(
            this,
            [this, data, pageNumber, imageSize, options, id] {
                const QImage image = renderImage(*data, pageNumber, imageSize, options);
                emit pageRendered(pageNumber, imageSize, image, options, id);
            },
            Qt::QueuedConnection);
        return id;
    }
    const std::shared_ptr<Relay> relay = d->relay;
    QThreadPool::globalInstance()->start([relay, data, pageNumber, imageSize, options, id] {
        const QImage image = renderImage(*data, pageNumber, imageSize, options);
        std::lock_guard<std::mutex> lock(relay->mutex);
        QPdfPageRenderer *target = relay->target;
        if (!target)
            return;
        QMetaObject::invokeMethod(
            target,
            [target, pageNumber, imageSize, image, options, id] {
                emit target->pageRendered(pageNumber, imageSize, image, options, id);
            },
            Qt::QueuedConnection);
    });
    return id;
}

/*!
    \fn void QPdfPageRenderer::documentChanged(QPdfDocument *document)

    This signal is emitted when the document changes to \a document.
*/

/*!
    \fn void QPdfPageRenderer::renderModeChanged(QPdfPageRenderer::RenderMode renderMode)

    This signal is emitted when the render mode changes to \a renderMode.
*/

/*!
    \fn void QPdfPageRenderer::pageRendered(int pageNumber, QSize imageSize, const QImage &image, QPdfDocumentRenderOptions options, quint64 requestId)

    This signal is emitted when page \a pageNumber has been rendered into \a image, of \a imageSize, with
    \a options, for the request \a requestId.
*/

#include "moc_qpdfpagerenderer.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
