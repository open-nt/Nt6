// MIT License - see LICENSE
#include <QtPdf/qpdfdocument.h>

#include "qpdfaccess_p.h"

#include <QtCore/qabstractitemmodel.h>
#include <QtCore/qdatetime.h>
#include <QtCore/qfile.h>
#include <QtCore/qiodevice.h>
#include <QtCore/qpointer.h>
#include <QtCore/qurl.h>
#include <QtGui/qguiapplication.h>

#include <algorithm>
#include <cstring>
#include <cmath>

using namespace QtPdfPrivate;

/*!
    \module NtPdf
    \title Nt PDF C++ Classes
    \brief Classes that read PDF documents, draw their pages, and find, select and search their text.
    \cmaketarget Nt::Pdf

    Nt PDF opens PDF files (QPdfDocument), draws their pages to images (QPdfDocument::render(),
    QPdfPageRenderer), extracts and searches their text (QPdfSelection, QPdfSearchModel), and reads their
    outline, links and page labels (QPdfBookmarkModel, QPdfLinkModel, QPdfPageNavigator). It is written from
    the PDF specification (ISO 32000-2) and needs nothing but Nt GUI, with FreeType for the fonts and zlib for
    compressed streams. See \l{Using Nt PDF}.

    Link with \c Nt::Pdf, or \c Nt::PdfWidgets for QPdfView, and include \c{<QPdfDocument>}.
*/

namespace QtPdfPrivate {

QList<QRectF> lineRectangles(const PageText &text, qsizetype start, qsizetype end) {
    QList<QRectF> out;
    QRectF line;
    bool open = false;
    end = std::min<qsizetype>(end, static_cast<qsizetype>(text.chars.size()));
    for (qsizetype i = std::max<qsizetype>(0, start); i < end; ++i) {
        const TextChar &c = text.chars[static_cast<std::size_t>(i)];
        if (c.ch == QChar(u'\n')) {
            if (open)
                out.append(line);
            open = false;
            continue;
        }
        if (c.box.isEmpty() && c.generated)
            continue;
        line = open ? line.united(c.box) : c.box;
        open = true;
    }
    if (open)
        out.append(line);
    return out;
}

} // namespace QtPdfPrivate

namespace {

// The rows of QPdfDocument::pageModel(): one per page.
class PageModel : public QAbstractListModel {
public:
    explicit PageModel(QPdfDocument *document) : QAbstractListModel(document), m_document(document) {}

    int rowCount(const QModelIndex &parent = QModelIndex()) const override {
        return parent.isValid() ? 0 : m_document->pageCount();
    }
    QVariant data(const QModelIndex &index, int role) const override {
        if (!index.isValid() || index.row() >= m_document->pageCount())
            return QVariant();
        if (role == static_cast<int>(QPdfDocument::PageModelRole::Label) || role == Qt::DisplayRole)
            return m_document->pageLabel(index.row());
        if (role == static_cast<int>(QPdfDocument::PageModelRole::PointSize))
            return m_document->pagePointSize(index.row());
        return QVariant();
    }
    QHash<int, QByteArray> roleNames() const override {
        QHash<int, QByteArray> names;
        names.insert(static_cast<int>(QPdfDocument::PageModelRole::Label), "label");
        names.insert(static_cast<int>(QPdfDocument::PageModelRole::PointSize), "pointSize");
        return names;
    }
    void reset() {
        beginResetModel();
        endResetModel();
    }

private:
    QPdfDocument *m_document;
};

// "D:YYYYMMDDHHmmSSOHH'mm'", with everything after the year optional.
QDateTime parseDate(const QString &text) {
    QString s = text.trimmed();
    if (s.startsWith(QLatin1String("D:")))
        s = s.mid(2);
    const auto field = [&s](qsizetype at, qsizetype length, int fallback) {
        if (s.size() < at + length)
            return fallback;
        bool ok = false;
        const int v = s.mid(at, length).toInt(&ok);
        return ok ? v : fallback;
    };
    const int year = field(0, 4, -1);
    if (year < 0)
        return QDateTime();
    const QDate date(year, field(4, 2, 1), field(6, 2, 1));
    const QTime time(field(8, 2, 0), field(10, 2, 0), field(12, 2, 0));
    if (!date.isValid() || !time.isValid())
        return QDateTime();
    if (s.size() > 14) {
        const QChar sign = s.at(14);
        if (sign == QChar(u'Z'))
            return QDateTime(date, time, Qt::UTC);
        if (sign == QChar(u'+') || sign == QChar(u'-')) {
            const int hours = field(15, 2, 0);
            const int minutes = field(18, 2, 0);
            const int offset = (hours * 3600 + minutes * 60) * (sign == QChar(u'-') ? -1 : 1);
            return QDateTime(date, time, Qt::OffsetFromUTC, offset);
        }
    }
    return QDateTime(date, time, Qt::LocalTime);
}

} // namespace

struct QPdfDocument::Data {
    std::shared_ptr<DocumentData> document;
    Status status = Status::Null;
    Error error = Error::None;
    QString password;
    PageModel *pageModel = nullptr;
    QPointer<QIODevice> device;
    QByteArray buffer;
    QList<QMetaObject::Connection> connections;
};

std::shared_ptr<DocumentData> QtPdfPrivate::Access::data(const QPdfDocument *document) {
    return document ? document->d->document : nullptr;
}

/*!
    \class QPdfDocument
    \brief The QPdfDocument class loads a PDF document and renders pages from it.
    \since 6.3

    Load a file with load(), then draw its pages with render() and read their text with getAllText() or
    getSelection():

    \code
    QPdfDocument document;
    if (document.load("manual.pdf") != QPdfDocument::Error::None)
        return;
    for (int page = 0; page < document.pageCount(); ++page) {
        const QSizeF points = document.pagePointSize(page);
        const QImage image = document.render(page, (points * 2).toSize(), {}, QImage::Format_ARGB32,
                                             Qt::white); // 144 dpi, on white
        image.save(QString("page-%1.png").arg(page + 1));
    }
    \endcode

    Positions on a page, in pagePointSize(), getSelection() and the bounds of a QPdfSelection, are in points (1/72
    inch) from the top left corner of the page as it is shown, with the page's own rotation applied.

    A document that is encrypted with the standard security handler opens with the empty password if it has
    one; otherwise set the password with setPassword() and load it again. load() then returns
    Error::IncorrectPassword until the password is right.

    The document can be read from several threads at once: render() may be called from worker threads, which is
    what QPdfPageRenderer does.

    \differences
    Nt PDF is not based on PDFium. It reads PDF 1.0 to 2.0 files, including damaged ones, object and
    cross-reference streams, and the standard security handler (RC4, AES-128 and AES-256). It draws paths, text
    with embedded Type 1, CFF and TrueType fonts (non-embedded fonts are replaced by system fonts), Type 3
    fonts, images (with JPEG through Nt GUI), axial, radial and function shadings, tiling patterns, clipping,
    constant alpha and annotation appearances. It does not draw JPEG 2000, CCITT or JBIG2 images, mesh
    shadings, blend modes, soft masks of the graphics state or transparency groups, and it has no predefined
    CJK CMaps (only the identity CMaps); XFA forms are not supported. load(QIODevice *) reads the device to its
    end before the document is opened, so Error::DataNotYetAvailable is not used. Text is extracted in the order
    of the content stream, with the spaces and line breaks that the layout implies (line breaks are \c{"\n"}).
    \enddifferences

    \sa QPdfPageRenderer, QPdfView
*/

/*!
    \enum QPdfDocument::Status

    This enum describes the state of the document.

    \value Null No document is loaded.
    \value Loading The document is being loaded.
    \value Ready The document is loaded and its pages can be rendered.
    \value Unloading The document is being closed.
    \value Error Loading failed; error() tells why.
*/

/*!
    \enum QPdfDocument::Error

    This enum describes why a document could not be loaded.

    \value None No error.
    \value Unknown Something else went wrong.
    \value DataNotYetAvailable The data is still being read. Not used by Nt PDF.
    \value FileNotFound The file could not be opened.
    \value InvalidFileFormat The data is not a PDF document.
    \value IncorrectPassword The document is encrypted and the password is wrong.
    \value UnsupportedSecurityScheme The document is encrypted with a method that is not supported.
*/

/*!
    \enum QPdfDocument::MetaDataField

    This enum names the entries of the document information dictionary that metaData() reads.

    \value Title The title of the document.
    \value Subject The subject of the document.
    \value Author The person who wrote the document.
    \value Keywords Keywords of the document.
    \value Producer The program that converted the document to PDF.
    \value Creator The program that created the original document.
    \value CreationDate When the document was created, as a QDateTime.
    \value ModificationDate When the document was last changed, as a QDateTime.
*/

/*!
    \enum QPdfDocument::PageModelRole

    This enum lists the roles of pageModel().

    \value Label The label of the page (pageLabel()).
    \value PointSize The size of the page in points (pagePointSize()).
    \omitvalue NRoles
*/

/*!
    \fn QPdfDocument::QPdfDocument()

    Constructs a document without a parent.
*/

/*!
    Constructs a document with the given \a parent.
*/
QPdfDocument::QPdfDocument(QObject *parent) : QObject(parent), d(std::make_unique<Data>()) {
    d->pageModel = new PageModel(this);
}

/*!
    Destroys the document.
*/
QPdfDocument::~QPdfDocument() {
    for (const auto &c : d->connections)
        QObject::disconnect(c);
}

void QPdfDocument::setStatus(Status status) {
    if (d->status == status)
        return;
    d->status = status;
    emit statusChanged(status);
}

void QPdfDocument::finishLoading(const QByteArray &data) {
    auto document = std::make_shared<DocumentData>();
    const File::OpenError error = document->file.open(data, d->password.toUtf8());
    switch (error) {
    case File::OpenError::None:
        d->error = Error::None;
        break;
    case File::OpenError::Format:
        d->error = Error::InvalidFileFormat;
        break;
    case File::OpenError::Password:
        d->error = Error::IncorrectPassword;
        break;
    case File::OpenError::Security:
        d->error = Error::UnsupportedSecurityScheme;
        break;
    }
    if (d->error != Error::None) {
        setStatus(Status::Error);
        if (d->error == Error::IncorrectPassword)
            emit passwordRequired();
        return;
    }
    d->document = document;
    d->pageModel->reset();
    emit pageCountChanged(pageCount());
    emit pageModelChanged();
    setStatus(Status::Ready);
}

/*!
    Loads the document from the file \a fileName, which may also be a \c file: URL, and returns the error, or
    Error::None if the document is ready. A document that was loaded before is closed first.
*/
QPdfDocument::Error QPdfDocument::load(const QString &fileName) {
    close();
    QString path = fileName;
    if (path.startsWith(QLatin1String("file:")))
        path = QUrl(path).toLocalFile();
    setStatus(Status::Loading);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        d->error = Error::FileNotFound;
        setStatus(Status::Error);
        return d->error;
    }
    finishLoading(file.readAll());
    return d->error;
}

/*!
    Loads the document from \a device, which must be open for reading. A device that has all of its data, like
    a file or a buffer, is read at once. A sequential device that is still receiving data, like a network
    reply, is read as its data arrives; the document is opened when the data ends with \c{%%EOF} or the device
    has no more to give, and status() stays Loading until then.
*/
void QPdfDocument::load(QIODevice *device) {
    close();
    if (!device || !device->isReadable()) {
        d->error = Error::FileNotFound;
        setStatus(Status::Error);
        return;
    }
    setStatus(Status::Loading);
    d->buffer = device->readAll();
    // A complete file ends with %%EOF, perhaps followed by an end of line.
    const auto complete = [this] { return d->buffer.right(32).contains("%%EOF"); };
    if (!device->isSequential() || complete()) {
        const QByteArray data = d->buffer;
        d->buffer.clear();
        finishLoading(data);
        return;
    }
    // A sequential device that is still receiving data: collect it until it ends.
    d->device = device;
    const auto finish = [this] {
        if (d->status != Status::Loading || !d->device)
            return;
        d->buffer += d->device->readAll();
        for (const auto &c : d->connections)
            QObject::disconnect(c);
        d->connections.clear();
        const QByteArray data = d->buffer;
        d->buffer.clear();
        d->device = nullptr;
        finishLoading(data);
    };
    d->connections.append(connect(device, &QIODevice::readyRead, this, [this, complete, finish] {
        if (!d->device)
            return;
        d->buffer += d->device->readAll();
        if (complete())
            finish();
    }));
    d->connections.append(connect(device, &QIODevice::readChannelFinished, this, finish));
    d->connections.append(connect(device, &QIODevice::aboutToClose, this, finish));
}

/*!
    Returns the state of the document.
*/
QPdfDocument::Status QPdfDocument::status() const { return d->status; }

/*!
    Sets the password that load() uses to decrypt an encrypted document to \a password.
*/
void QPdfDocument::setPassword(const QString &password) {
    if (d->password == password)
        return;
    d->password = password;
    emit passwordChanged();
}

/*!
    Returns the password that load() uses.
*/
QString QPdfDocument::password() const { return d->password; }

/*!
    Returns the entry \a field of the document information dictionary: a QString, or a QDateTime for the dates.
    Returns an invalid QVariant if no document is loaded.
*/
QVariant QPdfDocument::metaData(MetaDataField field) const {
    if (!d->document)
        return QVariant();
    const File &file = d->document->file;
    const Object info = file.get(file.trailer(), "Info");
    static const char *const keys[] = {"Title",    "Subject", "Author",       "Keywords",
                                       "Producer", "Creator", "CreationDate", "ModDate"};
    const QString value = File::textString(file.get(info, keys[static_cast<int>(field)]).bytes);
    if (field == MetaDataField::CreationDate || field == MetaDataField::ModificationDate)
        return parseDate(value);
    return value;
}

/*!
    Returns the error of the last load(), or Error::None.
*/
QPdfDocument::Error QPdfDocument::error() const { return d->error; }

/*!
    Closes the document: pageCount() becomes 0 and status() Null.
*/
void QPdfDocument::close() {
    for (const auto &c : d->connections)
        QObject::disconnect(c);
    d->connections.clear();
    d->device = nullptr;
    d->buffer.clear();
    if (d->status == Status::Null)
        return;
    const bool hadPages = d->document && d->document->file.pageCount() > 0;
    setStatus(Status::Unloading);
    d->document.reset();
    d->error = Error::None;
    d->pageModel->reset();
    if (hadPages) {
        emit pageCountChanged(0);
        emit pageModelChanged();
    }
    setStatus(Status::Null);
}

/*!
    Returns the number of pages, or 0 if no document is loaded.
*/
int QPdfDocument::pageCount() const { return d->document ? d->document->file.pageCount() : 0; }

/*!
    Returns the size of \a page in points, as it is shown: the crop box of the page, with its rotation applied.
    Returns an invalid size for a page that does not exist.
*/
QSizeF QPdfDocument::pagePointSize(int page) const {
    if (!d->document || page < 0 || page >= pageCount())
        return QSizeF();
    const PageInfo &info = d->document->file.page(page);
    return QSizeF(info.displayWidth(), info.displayHeight());
}

/*!
    Returns the label of \a page: what the document's page labels call it, like "iv" or "A-3", or else its
    number counted from 1. Returns an empty string for a page that does not exist.
*/
QString QPdfDocument::pageLabel(int page) {
    if (!d->document || page < 0 || page >= pageCount())
        return QString();
    return d->document->pageLabel(page);
}

/*!
    Returns the index of the first page whose label is \a label, or -1 if there is none.

    \since 6.6
*/
int QPdfDocument::pageIndexForLabel(const QString &label) {
    for (int page = 0; page < pageCount(); ++page) {
        if (pageLabel(page) == label)
            return page;
    }
    return -1;
}

/*!
    Returns a list model with one row per page, with the roles of PageModelRole. The document owns it.
*/
QAbstractListModel *QPdfDocument::pageModel() { return d->pageModel; }

/*!
    Renders \a page into an image of \a imageSize pixels and returns it, or a null image if the page does not
    exist. The page is stretched over the whole image. The image has the given \a format and is filled with
    \a fillColor first: by default it is transparent where the page draws nothing, as in Qt, so fill it with white
    (or draw it on white) to show it as paper. \a options can rotate the page, draw annotations, render in grey,
    or render one part of the page scaled to a larger size: with a valid QPdfDocumentRenderOptions::scaledSize(),
    the page is scaled to that size and the part of it in QPdfDocumentRenderOptions::scaledClipRect() is drawn
    into the image.

    This function can be called from any thread.
*/
QImage QPdfDocument::render(int page, QSize imageSize, QPdfDocumentRenderOptions options, QImage::Format format,
                            QColor fillColor) {
    const std::shared_ptr<DocumentData> document = d->document;
    if (!document)
        return QImage();
    return renderImage(*document, page, imageSize, options, format, fillColor);
}

QImage QtPdfPrivate::renderImage(DocumentData &data, int page, QSize imageSize, QPdfDocumentRenderOptions options,
                                 QImage::Format format, QColor fillColor) {
    DocumentData *document = &data;
    if (page < 0 || page >= document->file.pageCount() || imageSize.isEmpty())
        return QImage();
    if (static_cast<qint64>(imageSize.width()) * imageSize.height() > (qint64(1) << 28))
        return QImage();
    const PageInfo &info = document->file.page(page);
    const double w = info.displayWidth();
    const double h = info.displayHeight();
    QtRasterPrivate::Mat rotation;
    double rw = w, rh = h;
    switch (options.rotation()) {
    case QPdfDocumentRenderOptions::Rotation::Clockwise90:
        rotation = QtRasterPrivate::Mat{0, 1, -1, 0, h, 0};
        rw = h;
        rh = w;
        break;
    case QPdfDocumentRenderOptions::Rotation::Clockwise180:
        rotation = QtRasterPrivate::Mat{-1, 0, 0, -1, w, h};
        break;
    case QPdfDocumentRenderOptions::Rotation::Clockwise270:
        rotation = QtRasterPrivate::Mat{0, -1, 1, 0, 0, w};
        rw = h;
        rh = w;
        break;
    case QPdfDocumentRenderOptions::Rotation::None:
        break;
    }
    QSize scaled = imageSize;
    QPoint offset;
    if (options.scaledSize().isValid() && !options.scaledSize().isEmpty()) {
        scaled = options.scaledSize();
        if (options.scaledClipRect().isValid())
            offset = options.scaledClipRect().topLeft();
    }
    const QtRasterPrivate::Mat toDevice = QtRasterPrivate::Mat::translate(-offset.x(), -offset.y()) *
                                          QtRasterPrivate::Mat::scaling(scaled.width() / rw, scaled.height() / rh) *
                                          rotation;
    QtRasterPrivate::Surface surface(imageSize.width(), imageSize.height());
    const QRgb fill = fillColor.isValid() ? fillColor.rgba() : 0u;
    const auto channel = [fill](int value) {
        return static_cast<std::uint32_t>(value) * static_cast<std::uint32_t>(qAlpha(fill)) / 255u;
    };
    const std::uint32_t background = (static_cast<std::uint32_t>(qAlpha(fill)) << 24) | (channel(qRed(fill)) << 16) |
                                     (channel(qGreen(fill)) << 8) | channel(qBlue(fill));
    std::fill(surface.pixels.begin(), surface.pixels.end(), background);
    RenderOptions renderOptions;
    const QPdfDocumentRenderOptions::RenderFlags flags = options.renderFlags();
    renderOptions.annotations = flags.testFlag(QPdfDocumentRenderOptions::RenderFlag::Annotations);
    renderOptions.grayscale = flags.testFlag(QPdfDocumentRenderOptions::RenderFlag::Grayscale);
    renderOptions.aliasedImages = flags.testFlag(QPdfDocumentRenderOptions::RenderFlag::ImageAliased);
    renderOptions.aliasedText = flags.testFlag(QPdfDocumentRenderOptions::RenderFlag::TextAliased);
    renderOptions.aliasedPaths = flags.testFlag(QPdfDocumentRenderOptions::RenderFlag::PathAliased);
    renderPage(*document, page, toDevice, &surface, renderOptions);
    QImage image(imageSize, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < imageSize.height(); ++y)
        std::memcpy(image.scanLine(y),
                    surface.pixels.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(imageSize.width()),
                    static_cast<std::size_t>(imageSize.width()) * 4);
    if (format != QImage::Format_ARGB32_Premultiplied && format != QImage::Format_Invalid)
        return image.convertToFormat(format);
    return image;
}

namespace {

QPdfSelection makeSelection(const PageText &text, qsizetype start, qsizetype end) {
    Access::SelectionData data;
    start = qBound<qsizetype>(0, start, text.text.size());
    end = qBound<qsizetype>(start, end, text.text.size());
    data.text = text.text.mid(start, end - start);
    QRectF bounding;
    for (const QRectF &r : lineRectangles(text, start, end)) {
        data.bounds.append(QPolygonF(r));
        bounding = bounding.isNull() ? r : bounding.united(r);
    }
    data.boundingRectangle = bounding;
    data.startIndex = static_cast<int>(start);
    data.endIndex = static_cast<int>(end);
    return Access::selection(data);
}

// The index of the character at `point`, or of the nearest one; -1 if the page has no text.
qsizetype charAt(const PageText &text, QPointF point) {
    qsizetype best = -1;
    double bestDistance = 0.0;
    for (std::size_t i = 0; i < text.chars.size(); ++i) {
        const TextChar &c = text.chars[i];
        if (c.generated)
            continue;
        if (c.box.contains(point))
            return static_cast<qsizetype>(i);
        const double dx = std::max({c.box.left() - point.x(), 0.0, point.x() - c.box.right()});
        const double dy = std::max({c.box.top() - point.y(), 0.0, point.y() - c.box.bottom()});
        // Prefer characters on the same line: vertical distance counts more.
        const double distance = dx * dx + 4.0 * dy * dy;
        if (best < 0 || distance < bestDistance) {
            best = static_cast<qsizetype>(i);
            bestDistance = distance;
        }
    }
    return best;
}

QPdfSelection emptySelection() {
    Access::SelectionData data;
    return Access::selection(data);
}

} // namespace

/*!
    Returns the text of \a page from the character at \a start to the character at \a end, both in points, in the
    order of the text. A point between characters selects the nearest one. Returns an invalid selection if the
    page has no text.
*/
QPdfSelection QPdfDocument::getSelection(int page, QPointF start, QPointF end) {
    if (!d->document || page < 0 || page >= pageCount())
        return emptySelection();
    const std::shared_ptr<const PageText> text = d->document->text(page);
    const qsizetype a = charAt(*text, start);
    const qsizetype b = charAt(*text, end);
    if (a < 0 || b < 0)
        return emptySelection();
    return makeSelection(*text, std::min(a, b), std::max(a, b) + 1);
}

/*!
    Returns up to \a maxLength characters of the text of \a page, starting at the character with the index
    \a startIndex.
*/
QPdfSelection QPdfDocument::getSelectionAtIndex(int page, int startIndex, int maxLength) {
    if (!d->document || page < 0 || page >= pageCount() || startIndex < 0 || maxLength <= 0)
        return emptySelection();
    const std::shared_ptr<const PageText> text = d->document->text(page);
    if (startIndex >= text->text.size())
        return emptySelection();
    return makeSelection(*text, startIndex, static_cast<qsizetype>(startIndex) + maxLength);
}

/*!
    Returns all of the text of \a page.
*/
QPdfSelection QPdfDocument::getAllText(int page) {
    if (!d->document || page < 0 || page >= pageCount())
        return emptySelection();
    const std::shared_ptr<const PageText> text = d->document->text(page);
    return makeSelection(*text, 0, text->text.size());
}

/*!
    \fn void QPdfDocument::passwordChanged()

    This signal is emitted when the password changes.
*/

/*!
    \fn void QPdfDocument::passwordRequired()

    This signal is emitted when load() fails because the document needs a password, or another one.
*/

/*!
    \fn void QPdfDocument::statusChanged(QPdfDocument::Status status)

    This signal is emitted when the state of the document changes to \a status.
*/

/*!
    \fn void QPdfDocument::pageCountChanged(int pageCount)

    This signal is emitted when the number of pages changes to \a pageCount: when a document is loaded or
    closed.
*/

/*!
    \fn void QPdfDocument::pageModelChanged()

    This signal is emitted when the rows of pageModel() change.
*/

// ---------------------------------------------------------------------------------------------------------------
// QPdfSelection

/*!
    \class QPdfSelection
    \brief The QPdfSelection class holds a range of the text of a page and where it is.
    \since 6.3

    QPdfDocument::getSelection(), QPdfDocument::getSelectionAtIndex() and QPdfDocument::getAllText() return
    selections. bounds() holds one rectangle per line of the text, in points from the top left of the page,
    to highlight it:

    \code
    const QPdfSelection selection = document.getAllText(0);
    QPainter painter(&image);
    for (const QPolygonF &line : selection.bounds())
        painter.fillRect(line.boundingRect(), QColor(255, 255, 0, 96));
    \endcode

    \differences
    Each line of the selection is one rectangle. endIndex() is the index after the last character.
    \enddifferences
*/

QPdfSelection::QPdfSelection() : d(std::make_shared<Data>()) {}

QPdfSelection::QPdfSelection(std::shared_ptr<Data> data) : d(std::move(data)) {}

/*!
    Destroys the selection.
*/
QPdfSelection::~QPdfSelection() = default;

/*!
    Constructs a copy of \a other.
*/
QPdfSelection::QPdfSelection(const QPdfSelection &other) = default;

/*!
    Assigns \a other to this selection and returns a reference to it.
*/
QPdfSelection &QPdfSelection::operator=(const QPdfSelection &other) = default;

/*!
    Constructs a selection by moving \a other.
*/
QPdfSelection::QPdfSelection(QPdfSelection &&other) noexcept : d(std::move(other.d)) {
    other.d = std::make_shared<Data>();
}

/*!
    Moves \a other into this selection and returns a reference to it.
*/
QPdfSelection &QPdfSelection::operator=(QPdfSelection &&other) noexcept {
    d.swap(other.d);
    return *this;
}

/*!
    \fn void QPdfSelection::swap(QPdfSelection &other)

    Swaps this selection with \a other.
*/

/*!
    Returns \c true if the selection holds any text.
*/
bool QPdfSelection::isValid() const { return !d->text.isEmpty(); }

/*!
    Returns the outlines of the text, one per line, in points.
*/
QList<QPolygonF> QPdfSelection::bounds() const { return d->bounds; }

/*!
    Returns the selected text.
*/
QString QPdfSelection::text() const { return d->text; }

/*!
    Returns the rectangle that holds all of bounds().
*/
QRectF QPdfSelection::boundingRectangle() const { return d->boundingRectangle; }

/*!
    Returns the index of the first character of the selection in the text of the page.
*/
int QPdfSelection::startIndex() const { return d->startIndex; }

/*!
    Returns the index after the last character of the selection in the text of the page.
*/
int QPdfSelection::endIndex() const { return d->endIndex; }

/*!
    Puts text() on the clipboard of the given \a mode.
*/
void QPdfSelection::copyToClipboard(QClipboard::Mode mode) const {
    if (QClipboard *clipboard = QGuiApplication::clipboard())
        clipboard->setText(d->text, mode);
}

// ---------------------------------------------------------------------------------------------------------------
// QPdfDocumentRenderOptions

/*!
    \class QPdfDocumentRenderOptions
    \brief The QPdfDocumentRenderOptions class holds the options with which a page is rendered.
    \since 6.3

    Pass them to QPdfDocument::render() or QPdfPageRenderer::requestPage():

    \code
    QPdfDocumentRenderOptions options;
    options.setRotation(QPdfDocumentRenderOptions::Rotation::Clockwise90);
    options.setRenderFlags(QPdfDocumentRenderOptions::RenderFlag::Annotations);
    const QImage image = document.render(0, QSize(1100, 850), options);
    \endcode

    \differences
    OptimizedForLcd, ForceHalftone and the aliasing flags other than ImageAliased change nothing: shapes and text
    are always antialiased.
    \enddifferences
*/

/*!
    \enum QPdfDocumentRenderOptions::Rotation

    This enum describes how the page is rotated in the image.

    \value None Not rotated.
    \value Clockwise90 Rotated a quarter turn clockwise.
    \value Clockwise180 Rotated half a turn.
    \value Clockwise270 Rotated three quarters of a turn clockwise.
*/

/*!
    \enum QPdfDocumentRenderOptions::RenderFlag

    This enum describes what is rendered and how. The RenderFlags type is a typedef for \c{QFlags<RenderFlag>}.

    \value None The page contents only.
    \value Annotations Annotations are drawn too, with their appearance streams.
    \value OptimizedForLcd Text optimized for LCD screens; no effect.
    \value Grayscale The page is rendered in shades of grey.
    \value ForceHalftone Halftoning when images are scaled down; no effect.
    \value TextAliased Text without antialiasing; no effect.
    \value ImageAliased Images are scaled without interpolation.
    \value PathAliased Paths without antialiasing; no effect.
*/

/*!
    \fn QPdfDocumentRenderOptions::QPdfDocumentRenderOptions()

    Constructs options that render the page unrotated, without annotations, over the whole image.
*/

/*!
    \fn QPdfDocumentRenderOptions::Rotation QPdfDocumentRenderOptions::rotation() const

    Returns the rotation of the page in the image.
*/

/*!
    \fn void QPdfDocumentRenderOptions::setRotation(QPdfDocumentRenderOptions::Rotation r)

    Sets the rotation of the page to \a r.
*/

/*!
    \fn QPdfDocumentRenderOptions::RenderFlags QPdfDocumentRenderOptions::renderFlags() const

    Returns the flags of rendering.
*/

/*!
    \fn void QPdfDocumentRenderOptions::setRenderFlags(QPdfDocumentRenderOptions::RenderFlags r)

    Sets the flags of rendering to \a r.
*/

/*!
    \fn QRect QPdfDocumentRenderOptions::scaledClipRect() const

    Returns the part of the scaled page that is rendered, in the pixels of scaledSize().
*/

/*!
    \fn void QPdfDocumentRenderOptions::setScaledClipRect(const QRect &r)

    Sets the part of the scaled page that is rendered to \a r, in the pixels of scaledSize(). Its top left corner
    is drawn at the top left corner of the image.
*/

/*!
    \fn QSize QPdfDocumentRenderOptions::scaledSize() const

    Returns the size to which the page is scaled, or an invalid size to scale it to the size of the image.
*/

/*!
    \fn void QPdfDocumentRenderOptions::setScaledSize(const QSize &s)

    Sets the size to which the page is scaled to \a s. Together with setScaledClipRect(), it renders one part
    of a page at a large size.
*/

#include "moc_qpdfdocument.cpp"              // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qpdfdocumentrenderoptions.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qpdfselection.cpp"             // NOLINT(bugprone-suspicious-include): generated by ntmoc
