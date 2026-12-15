// MIT License - see LICENSE
#include <QtPrintSupport/qprinter.h>
#include <QtPrintSupport/qprinterinfo.h>

#include "qprintbackend_p.h"
#include "qprinter_p.h"

#include "qpdfengine_p.h"
#include "qrasterpaintengine_p.h"

#include <QtCore/qbuffer.h>
#include <QtCore/qdebug.h>
#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qtemporaryfile.h>

#include <algorithm>

namespace {

// The engine of preview mode: each page is painted on an image of its paint rectangle by the raster engine, which
// this engine hands every call to.
class PreviewEngine : public QPaintEngine {
public:
    explicit PreviewEngine(const QPrinter *printer) : m_printer(printer) {}

    bool begin(QPaintDevice *device) override {
        if (isActive())
            return false;
        pages.clear();
        m_state = QPaintEngineState();
        setPaintDevice(device);
        setActive(true);
        startPage();
        return true;
    }
    bool end() override {
        if (!isActive())
            return false;
        finishPage();
        setActive(false);
        setPaintDevice(nullptr);
        return true;
    }
    bool newPage() {
        if (!isActive())
            return false;
        finishPage();
        startPage();
        return true;
    }
    void updateState(const QPaintEngineState &state) override {
        m_state = state;
        m_raster.updateState(state);
    }
    void drawRects(const QRect *rects, int rectCount) override { m_raster.drawRects(rects, rectCount); }
    void drawLines(const QLine *lines, int lineCount) override { m_raster.drawLines(lines, lineCount); }
    void drawPoints(const QPoint *points, int pointCount) override { m_raster.drawPoints(points, pointCount); }
    void drawEllipse(const QRect &rect) override { m_raster.drawEllipse(rect); }
    void drawImage(const QRect &rect, const QImage &image, const QRect &sourceRect) override {
        m_raster.drawImage(rect, image, sourceRect);
    }
    void drawTransformedImage(const QRectF &rect, const QImage &image, const QRectF &sourceRect) override {
        m_raster.drawTransformedImage(rect, image, sourceRect);
    }
    void drawAlphaMask(const QPoint &topLeft, const uchar *mask, int width, int height, qsizetype stride) override {
        m_raster.drawAlphaMask(topLeft, mask, width, height, stride);
    }
    void drawPath(const QPainterPath &path) override { m_raster.drawPath(path); }
    Type type() const override { return Raster; }

    std::vector<QtPrivate::PreviewPage> pages;

private:
    void startPage() {
        m_layout = m_printer->pageLayout();
        m_resolution = m_printer->resolution();
        const QSize size = m_layout.paintRectPixels(m_resolution).size().expandedTo(QSize(1, 1));
        m_image = QImage(size, QImage::Format_RGB32);
        m_image.fill(Qt::white);
        m_raster.begin(&m_image);
        m_raster.updateState(m_state);
    }
    void finishPage() {
        m_raster.end();
        pages.push_back({m_image, m_layout, m_resolution});
        m_image = QImage();
    }

    const QPrinter *m_printer;
    QRasterPaintEngine m_raster;
    QImage m_image;
    QPageLayout m_layout;
    int m_resolution = 96;
    QPaintEngineState m_state;
};

} // namespace

struct QPrinter::Data {
    QtPrivate::PdfSettings settings;
    QBuffer buffer;
    std::unique_ptr<QtPrivate::PdfEngine> pdf;
    std::unique_ptr<PreviewEngine> preview;

    QPrinter::OutputFormat format = QPrinter::NativeFormat;
    QString printerName;
    QString outputFileName;
    QString printProgram;
    QString selectionOption;
    QPrinter::PageOrder pageOrder = QPrinter::FirstPageFirst;
    QPrinter::ColorMode colorMode = QPrinter::Color;
    QPrinter::PaperSource paperSource = QPrinter::Auto;
    QPrinter::DuplexMode duplex = QPrinter::DuplexNone;
    QPrinter::PrinterState state = QPrinter::Idle;
    QPrinter::PrintRange printRange = QPrinter::AllPages;
    bool collate = true;
    bool fullPage = false;
    bool fontEmbedding = true;
    bool aborted = false;
    bool previewMode = false;
    int savedResolution = 0;
    int copies = 1;
    int fromPage = 0;
    int toPage = 0;

    // Hands the finished document in the buffer to its destination: the output file, or the printer.
    bool deliver();

    // The engine of QPrinter outside preview mode: QPdfWriter's, writing to the printer's buffer, which it delivers
    // when painting ends.
    class Engine : public QtPrivate::PdfEngine {
    public:
        Engine(Data *d, const QPrinter *printer) : PdfEngine(&d->settings, printer), m_d(d) {}

        bool begin(QPaintDevice *device) override {
            if (isActive())
                return false;
            m_d->buffer.close();
            m_d->buffer.setData(QByteArray());
            if (!m_d->buffer.open(QIODevice::WriteOnly))
                return false;
            m_d->aborted = false;
            if (!PdfEngine::begin(device))
                return false;
            m_d->state = QPrinter::Active;
            return true;
        }
        bool end() override {
            if (!isActive())
                return false;
            const bool written = PdfEngine::end();
            m_d->buffer.close();
            if (m_d->aborted) {
                m_d->buffer.setData(QByteArray());
                m_d->state = QPrinter::Aborted;
                return true;
            }
            const bool delivered = written && m_d->deliver();
            m_d->buffer.setData(QByteArray());
            m_d->state = delivered ? QPrinter::Idle : QPrinter::Error;
            return delivered;
        }

    private:
        Data *m_d;
    };
};

namespace {

QPageLayout::Unit layoutUnit(QPrinter::Unit unit) {
    switch (unit) {
    case QPrinter::Millimeter:
        return QPageLayout::Millimeter;
    case QPrinter::Inch:
        return QPageLayout::Inch;
    case QPrinter::Pica:
        return QPageLayout::Pica;
    case QPrinter::Didot:
        return QPageLayout::Didot;
    case QPrinter::Cicero:
        return QPageLayout::Cicero;
    case QPrinter::Point:
    case QPrinter::DevicePixel:
        break;
    }
    return QPageLayout::Point;
}

} // namespace

bool QPrinter::Data::deliver() {
    const QByteArray &pdfData = buffer.data();
    if (!outputFileName.isEmpty()) {
        QFile file(outputFileName);
        if (!file.open(QIODevice::WriteOnly) || file.write(pdfData) != pdfData.size()) {
            qWarning() << "QPrinter: could not write" << outputFileName;
            return false;
        }
        return true;
    }
    if (format == QPrinter::PdfFormat) {
        qWarning("QPrinter: PdfFormat needs an output file name");
        return false;
    }
    QTemporaryFile file(QDir::tempPath() + QStringLiteral("/nt-print-XXXXXX.pdf"));
    if (!file.open() || file.write(pdfData) != pdfData.size() || !file.flush()) {
        qWarning("QPrinter: could not write the document for the printer");
        return false;
    }
    QtPrivate::PrintJob job;
    job.printer = printerName;
    job.title = settings.title;
    job.program = printProgram;
    job.extraOptions = selectionOption;
    job.copies = copies;
    job.collate = collate;
    job.duplex = duplex;
    job.color = colorMode;
    job.order = pageOrder;
    QString error;
    // lp copies the file into the spool before it returns, so the file can go when it has.
    if (!QtPrivate::PrintBackend::submit(file.fileName(), job, &error)) {
        qWarning() << "QPrinter: printing failed:" << error;
        return false;
    }
    return true;
}

/*!
    \module NtPrintSupport
    \title Nt Print Support C++ Classes
    \brief Printing, printer information and the print dialogs.
    \cmaketarget Nt::PrintSupport

    Nt Print Support has QPrinter, a paint device for printers and PDF files, QPrinterInfo, which lists the
    printers, and the dialogs that let the user choose a printer, set up the page and preview the document. See
    \l{Using Nt Print Support}.

    Link with \c Nt::PrintSupport and include \c{<QPrinter>}.
*/

/*!
    \class QPrinter
    \inmodule NtPrintSupport
    \since 6.2
    \brief The QPrinter class is a paint device that paints on a printer.

    Paint on a QPrinter as on any other paint device: begin a QPainter on it,
    call newPage() between pages, and end the painter. The document goes to
    the printer when the painter ends, or to a PDF file when the output format
    is PdfFormat or an output file name is set:

    \code
    QPrinter printer(QPrinter::HighResolution);
    QPrintDialog dialog(&printer, window);
    if (dialog.exec() != QDialog::Accepted)
        return;

    QPainter painter(&printer);
    const QRect page = printer.pageRect(QPrinter::DevicePixel).toRect();
    painter.drawText(QRect(0, 0, page.width(), page.height()), Qt::AlignCenter, "Hello, printer");
    printer.newPage();
    painter.drawRect(0, 0, page.width() / 2, page.height() / 2);
    \endcode

    Coordinates are pixels at resolution(), from the top left of the part of
    the page inside the margins, or of the whole page with setFullPage().
    ScreenResolution gives 96 dots per inch, PrinterResolution and
    HighResolution 1200. Text, shapes and images are drawn as QPdfWriter
    draws them: the document is PDF whatever the destination.

    On Linux and the other Unix systems the printers are those of CUPS. Nt
    talks to CUPS through its command line tools, \c lpstat, \c lpoptions and
    \c lp, so it needs no CUPS library to build or to run; without the tools
    there are no printers, and a QPrinter writes PDF files only. A document
    for a printer is handed to \c lp (or to \c lpr where there is no \c lp,
    or to printProgram()) with the copies, collation, duplex mode, color mode
    and page order as CUPS options, and printerSelectionOption() after them.

    \differences
    The document is always PDF; CUPS converts it for the printer, as it does
    for any PDF. GrayScale is passed to the printer but not applied to PDF
    files, the paper source is recorded only, and font embedding does not
    apply: text is drawn as glyph outlines (see QPdfWriter). The application
    prints the pages of fromPage() to toPage(), as in Qt; the printer is not
    told the range. There is no \c printEngine(), \c setEngines(),
    \c setPageRanges() or printing on Windows, macOS, Android or the web, where
    there are no printers yet. setResolution() takes effect when painting
    begins.
    \enddifferences

    \sa QPrinterInfo, QPrintDialog, QPrintPreviewDialog, QPdfWriter
*/

/*!
    \enum QPrinter::PrinterMode

    This enum gives the resolution a printer starts with.

    \value ScreenResolution 96 dots per inch, the resolution of a screen. Painting is fast and output is small.
    \value PrinterResolution 1200 dots per inch.
    \value HighResolution 1200 dots per inch.
*/

/*!
    \enum QPrinter::PageOrder

    This enum gives the order in which the printer puts the pages out.

    \value FirstPageFirst The first page comes out first.
    \value LastPageFirst The last page comes out first; CUPS reverses the output.
*/

/*!
    \enum QPrinter::ColorMode

    \value GrayScale Print in shades of gray.
    \value Color Print in color, if the printer can.
*/

/*!
    \enum QPrinter::PaperSource

    This enum names the trays a printer takes paper from. Nt records the
    choice but does not pass it to the printer.

    \value OnlyOne The only tray.
    \value Lower The lower tray.
    \value Middle The middle tray.
    \value Manual Manual feed.
    \value Envelope The envelope tray.
    \value EnvelopeManual Manual envelope feed.
    \value Auto The printer chooses, the default.
    \value Tractor A tractor feed.
    \value SmallFormat The small format tray.
    \value LargeFormat The large format tray.
    \value LargeCapacity The large capacity tray.
    \value Cassette A cassette.
    \value FormSource The form source.
    \value MaxPageSource Not a tray; kept for Qt.
    \value CustomSource A tray of the printer's own.
    \value LastPaperSource The same as CustomSource.
    \value Upper The same as OnlyOne.
*/

/*!
    \enum QPrinter::PrinterState

    \value Idle Not printing.
    \value Active A painter is painting on the printer.
    \value Aborted The document was abandoned with abort().
    \value Error The document could not be written or printed.
*/

/*!
    \enum QPrinter::OutputFormat

    \value NativeFormat Print on the printer printerName(), or write a PDF file if outputFileName() is set.
    \value PdfFormat Write a PDF file to outputFileName().
*/

/*!
    \enum QPrinter::PrintRange

    This enum says which pages the user chose to print. The application
    reads it and paints those pages.

    \value AllPages All pages.
    \value Selection The selection only.
    \value PageRange The pages from fromPage() to toPage().
    \value CurrentPage The current page only.
*/

/*!
    \enum QPrinter::Unit

    This enum gives the units of paperRect() and pageRect().

    \value Millimeter Millimeters.
    \value Point Points, 1/72 inch.
    \value Inch Inches.
    \value Pica Picas, 12 points.
    \value Didot Didot points, 0.375 mm.
    \value Cicero Ciceros, 12 Didot points.
    \value DevicePixel Pixels at resolution().
*/

/*!
    \enum QPrinter::DuplexMode

    \value DuplexNone Print on one side of the paper.
    \value DuplexAuto Print on both sides, turning the paper as the printer prefers (on the long side).
    \value DuplexLongSide Print on both sides, turning the paper on its long side.
    \value DuplexShortSide Print on both sides, turning the paper on its short side.
*/

/*!
    Constructs a printer in \a mode for the default printer. If the system
    has no printers, the output format is PdfFormat.
*/
QPrinter::QPrinter(QPrinter::PrinterMode mode) : m_d(std::make_unique<Data>()) {
    init(QPrinterInfo::defaultPrinter(), mode);
}

/*!
    Constructs a printer in \a mode for \a printer, with its default page
    size, duplex mode and color mode.
*/
QPrinter::QPrinter(const QPrinterInfo &printer, QPrinter::PrinterMode mode) : m_d(std::make_unique<Data>()) {
    init(printer, mode);
}

void QPrinter::init(const QPrinterInfo &printer, QPrinter::PrinterMode mode) {
    m_d->settings.device = &m_d->buffer;
    m_d->settings.resolution = mode == ScreenResolution ? 96 : 1200;
    m_d->pdf = std::make_unique<Data::Engine>(m_d.get(), this);
    m_d->preview = std::make_unique<PreviewEngine>(this);
    if (printer.isNull()) {
        if (QPrinterInfo::availablePrinterNames().isEmpty())
            m_d->format = PdfFormat;
        return;
    }
    m_d->printerName = printer.printerName();
    if (printer.defaultPageSize().isValid())
        setPageSize(printer.defaultPageSize());
    m_d->duplex = printer.defaultDuplexMode();
    m_d->colorMode = printer.defaultColorMode();
}

/*!
    Destroys the printer. A document still being painted is abandoned.
*/
QPrinter::~QPrinter() {
    if (m_d->pdf->isActive())
        m_d->aborted = true;
}

#define NT_ABORT_IF_ACTIVE(where)                                                                                      \
    do {                                                                                                               \
        if (m_d->state == Active) {                                                                                    \
            qWarning("%s: cannot be changed while printing", where);                                                   \
            return;                                                                                                    \
        }                                                                                                              \
    } while (0)

/*!
    Sets the output format to \a format. NativeFormat prints on
    printerName(), or on the default printer if no printer is chosen.

    \sa outputFormat(), setOutputFileName()
*/
void QPrinter::setOutputFormat(QPrinter::OutputFormat format) {
    NT_ABORT_IF_ACTIVE("QPrinter::setOutputFormat");
    m_d->format = format;
    if (format == NativeFormat && m_d->printerName.isEmpty())
        m_d->printerName = QPrinterInfo::defaultPrinterName();
}

/*!
    Returns the output format. The default is NativeFormat, or PdfFormat if
    the system has no printers.
*/
QPrinter::OutputFormat QPrinter::outputFormat() const { return m_d->format; }

/*!
    Sets the version of PDF that is written to \a version.
*/
void QPrinter::setPdfVersion(QPagedPaintDevice::PdfVersion version) { m_d->settings.version = version; }

/*!
    Returns the version of PDF that is written. The default is
    PdfVersion_1_4.
*/
QPagedPaintDevice::PdfVersion QPrinter::pdfVersion() const { return m_d->settings.version; }

/*!
    Sets the printer to print on to \a name and the output format to
    NativeFormat. An empty name sets the output format to PdfFormat; the name
    of a printer the system does not have is ignored.

    \sa printerName(), QPrinterInfo::availablePrinterNames()
*/
void QPrinter::setPrinterName(const QString &name) {
    NT_ABORT_IF_ACTIVE("QPrinter::setPrinterName");
    if (name.isEmpty()) {
        m_d->printerName.clear();
        m_d->format = PdfFormat;
        return;
    }
    if (!QPrinterInfo::availablePrinterNames().contains(name))
        return;
    m_d->printerName = name;
    m_d->format = NativeFormat;
}

/*!
    Returns the name of the printer that is printed on, or an empty string
    if there is none.
*/
QString QPrinter::printerName() const { return m_d->printerName; }

/*!
    Returns \c true if the printer can be painted on: the output format is
    PdfFormat, or the printer printerName() is installed.
*/
bool QPrinter::isValid() const {
    if (m_d->format == PdfFormat)
        return true;
    return !m_d->printerName.isEmpty() && QPrinterInfo::availablePrinterNames().contains(m_d->printerName);
}

/*!
    Sets the file that the document is written to, as PDF, to \a fileName. A
    name that ends in \c .pdf sets the output format to PdfFormat; an empty
    name prints on the printer again.

    \sa outputFileName(), setOutputFormat()
*/
void QPrinter::setOutputFileName(const QString &fileName) {
    NT_ABORT_IF_ACTIVE("QPrinter::setOutputFileName");
    m_d->outputFileName = fileName;
    if (QFileInfo(fileName).suffix().compare(QLatin1String("pdf"), Qt::CaseInsensitive) == 0)
        m_d->format = PdfFormat;
    else if (fileName.isEmpty() && !QPrinterInfo::availablePrinterNames().isEmpty())
        setOutputFormat(NativeFormat);
}

/*!
    Returns the file the document is written to, or an empty string if it
    goes to the printer.
*/
QString QPrinter::outputFileName() const { return m_d->outputFileName; }

/*!
    Sets the program that documents are printed with to \a printProgram. It
    is given the arguments of \c lpr if its name is \c lpr, and those of \c lp
    otherwise. By default \c lp is used, or \c lpr where there is no \c lp.
*/
void QPrinter::setPrintProgram(const QString &printProgram) { m_d->printProgram = printProgram; }

/*!
    Returns the program that documents are printed with, or an empty string
    for the default.
*/
QString QPrinter::printProgram() const { return m_d->printProgram; }

/*!
    Sets the name of the document to \a name. It is the title of the PDF and
    the name of the job in the printer's queue.
*/
void QPrinter::setDocName(const QString &name) { m_d->settings.title = name; }

/*!
    Returns the name of the document.
*/
QString QPrinter::docName() const { return m_d->settings.title; }

/*!
    Sets the creator of the document, the application that made it, to
    \a creator.
*/
void QPrinter::setCreator(const QString &creator) { m_d->settings.creator = creator; }

/*!
    Returns the creator of the document.
*/
QString QPrinter::creator() const { return m_d->settings.creator; }

/*!
    Sets the order in which the printer puts the pages out to \a pageOrder.
*/
void QPrinter::setPageOrder(QPrinter::PageOrder pageOrder) { m_d->pageOrder = pageOrder; }

/*!
    Returns the order in which the printer puts the pages out. The default
    is FirstPageFirst.
*/
QPrinter::PageOrder QPrinter::pageOrder() const { return m_d->pageOrder; }

/*!
    Sets the resolution, in dots per inch, of painter coordinates to \a dpi.

    \sa resolution(), supportedResolutions()
*/
void QPrinter::setResolution(int dpi) {
    NT_ABORT_IF_ACTIVE("QPrinter::setResolution");
    if (dpi <= 0) {
        qWarning("QPrinter::setResolution(): the resolution must be positive");
        return;
    }
    m_d->settings.resolution = dpi;
}

/*!
    Returns the resolution in dots per inch.
*/
int QPrinter::resolution() const { return m_d->settings.resolution; }

/*!
    Sets the color mode to \a colorMode.
*/
void QPrinter::setColorMode(QPrinter::ColorMode colorMode) { m_d->colorMode = colorMode; }

/*!
    Returns the color mode. The default is the printer's, or Color.
*/
QPrinter::ColorMode QPrinter::colorMode() const { return m_d->colorMode; }

/*!
    Sets whether copies are collated, each one printed whole before the
    next, to \a collate.
*/
void QPrinter::setCollateCopies(bool collate) { m_d->collate = collate; }

/*!
    Returns \c true if copies are collated. The default is \c true.
*/
bool QPrinter::collateCopies() const { return m_d->collate; }

/*!
    Sets whether the painter paints on the whole page, \a fullPage, or only
    inside the margins. With the whole page, the origin is the corner of the
    paper.

    \sa pageRect()
*/
void QPrinter::setFullPage(bool fullPage) {
    m_d->fullPage = fullPage;
    setPageLayout(pageLayout());
}

/*!
    Returns \c true if the painter paints on the whole page. The default is
    \c false.
*/
bool QPrinter::fullPage() const { return m_d->fullPage; }

/*!
    Sets the number of copies to print to \a count. The printer makes them
    if supportsMultipleCopies() is \c true; otherwise the application has to
    paint the document as many times.
*/
void QPrinter::setCopyCount(int count) {
    if (count < 1) {
        qWarning("QPrinter::setCopyCount(): the count must be at least 1");
        return;
    }
    m_d->copies = count;
}

/*!
    Returns the number of copies to print. The default is 1.
*/
int QPrinter::copyCount() const { return m_d->copies; }

/*!
    Returns \c true if the printer makes the copies of copyCount() itself:
    when printing on a printer, but not when writing a PDF file.
*/
bool QPrinter::supportsMultipleCopies() const { return m_d->format == NativeFormat && m_d->outputFileName.isEmpty(); }

/*!
    Sets the paper source to \a source. Nt records it only.
*/
void QPrinter::setPaperSource(QPrinter::PaperSource source) { m_d->paperSource = source; }

/*!
    Returns the paper source. The default is Auto.
*/
QPrinter::PaperSource QPrinter::paperSource() const { return m_d->paperSource; }

/*!
    Sets the duplex mode to \a duplex.
*/
void QPrinter::setDuplex(QPrinter::DuplexMode duplex) { m_d->duplex = duplex; }

/*!
    Returns the duplex mode. The default is the printer's, or DuplexNone.
*/
QPrinter::DuplexMode QPrinter::duplex() const { return m_d->duplex; }

/*!
    Returns the resolutions the printer offers. For PDF, and for printers
    that say nothing about it, any positive resolution works and the list has
    the usual ones.
*/
QList<int> QPrinter::supportedResolutions() const {
    if (m_d->format == NativeFormat) {
        const QList<int> resolutions = QPrinterInfo::printerInfo(m_d->printerName).supportedResolutions();
        if (!resolutions.isEmpty())
            return resolutions;
    }
    return {72, 96, 150, 300, 600, 1200};
}

/*!
    Sets whether fonts are embedded in the document to \a enable. Nt records
    it only: text is drawn as glyph outlines and needs no fonts.
*/
void QPrinter::setFontEmbeddingEnabled(bool enable) { m_d->fontEmbedding = enable; }

/*!
    Returns \c true if font embedding is enabled. The default is \c true.
*/
bool QPrinter::fontEmbeddingEnabled() const { return m_d->fontEmbedding; }

/*!
    Returns the rectangle of the paper in \a unit, with its top left corner
    at the origin.

    \sa pageRect()
*/
QRectF QPrinter::paperRect(QPrinter::Unit unit) const {
    const QPageLayout layout = pageLayout();
    if (unit == DevicePixel)
        return QRectF(layout.fullRectPixels(resolution()));
    return QRectF(QPointF(0, 0), layout.fullRect(layoutUnit(unit)).size());
}

/*!
    Returns the rectangle that is painted on, in \a unit, from the top left
    corner of the paper: the page inside the margins, or the whole paper with
    setFullPage(). Painter coordinates start at its top left corner.

    \sa paperRect(), setFullPage()
*/
QRectF QPrinter::pageRect(QPrinter::Unit unit) const {
    const QPageLayout layout = pageLayout();
    if (unit == DevicePixel)
        return QRectF(layout.paintRectPixels(resolution()));
    return layout.paintRect(layoutUnit(unit));
}

/*!
    Returns the options that are given to the print program after its own.
*/
QString QPrinter::printerSelectionOption() const { return m_d->selectionOption; }

/*!
    Sets the options that are given to the print program after its own to
    \a option, split like a command line, for instance
    \c{"-o fit-to-page"}.
*/
void QPrinter::setPrinterSelectionOption(const QString &option) { m_d->selectionOption = option; }

/*!
    \reimp

    Ends the current page and starts a new one. Returns \c false if no
    painter is active on the printer or the document was aborted.
*/
bool QPrinter::newPage() {
    if (m_d->aborted)
        return false;
    if (m_d->previewMode)
        return m_d->preview->newPage();
    return m_d->pdf->newPage();
}

/*!
    Abandons the document being painted: nothing is printed or written when
    the painter ends, and printerState() is Aborted. Returns \c true if a
    document was being painted.
*/
bool QPrinter::abort() {
    if (m_d->state != Active)
        return false;
    m_d->aborted = true;
    return true;
}

/*!
    Returns the state of the printer.
*/
QPrinter::PrinterState QPrinter::printerState() const { return m_d->state; }

/*!
    \reimp

    Sets the page layout to \a pageLayout, keeping the mode that
    setFullPage() chose, and returns \c true if it is valid.
*/
bool QPrinter::setPageLayout(const QPageLayout &pageLayout) {
    QPageLayout layout = pageLayout;
    layout.setMode(m_d->fullPage ? QPageLayout::FullPageMode : QPageLayout::StandardMode);
    return QPagedPaintDevice::setPageLayout(layout);
}

/*!
    Sets the range of pages to print to \a fromPage through \a toPage,
    counted from 1. 0 and 0 mean all pages.

    \sa fromPage(), toPage(), setPrintRange()
*/
void QPrinter::setFromTo(int fromPage, int toPage) {
    if (fromPage < 0 || toPage < 0 || (toPage > 0 && fromPage > toPage)) {
        qWarning("QPrinter::setFromTo(): invalid range");
        return;
    }
    m_d->fromPage = fromPage;
    m_d->toPage = toPage;
}

/*!
    Returns the first page to print, or 0 for all pages.
*/
int QPrinter::fromPage() const { return m_d->fromPage; }

/*!
    Returns the last page to print, or 0 for all pages.
*/
int QPrinter::toPage() const { return m_d->toPage; }

/*!
    Sets which pages the user chose to print to \a range.
*/
void QPrinter::setPrintRange(QPrinter::PrintRange range) { m_d->printRange = range; }

/*!
    Returns which pages the user chose to print. The default is AllPages.
*/
QPrinter::PrintRange QPrinter::printRange() const { return m_d->printRange; }

/*!
    \reimp
*/
QPaintEngine *QPrinter::paintEngine() const {
    if (m_d->previewMode)
        return m_d->preview.get();
    return m_d->pdf.get();
}

/*!
    \reimp

    Reports the paint rectangle in pixels at the resolution, the resolution
    as the logical and physical dots per inch, and the size of the paint
    rectangle in millimeters, for \a id.
*/
int QPrinter::metric(PaintDeviceMetric id) const {
    const int res = resolution();
    const QPageLayout layout = pageLayout();
    switch (id) {
    case PdmWidth:
        return layout.paintRectPixels(res).width();
    case PdmHeight:
        return layout.paintRectPixels(res).height();
    case PdmWidthMM:
        return qRound(layout.paintRect(QPageLayout::Millimeter).width());
    case PdmHeightMM:
        return qRound(layout.paintRect(QPageLayout::Millimeter).height());
    case PdmDpiX:
    case PdmDpiY:
    case PdmPhysicalDpiX:
    case PdmPhysicalDpiY:
        return res;
    case PdmDepth:
        return 32;
    case PdmDevicePixelRatio:
        return 1;
    case PdmDevicePixelRatioScaled:
        return 65536;
    default:
        return QPaintDevice::metric(id);
    }
}

namespace QtPrivate {

void PrinterAccess::setPreview(QPrinter &printer, bool preview, int resolution) {
    QPrinter::Data &d = *printer.m_d;
    if (preview == d.previewMode || d.state == QPrinter::Active || d.preview->isActive())
        return;
    d.previewMode = preview;
    if (preview) {
        d.savedResolution = d.settings.resolution;
        d.settings.resolution = std::max(1, resolution);
    } else {
        d.settings.resolution = d.savedResolution;
    }
}

bool PrinterAccess::isPreview(const QPrinter &printer) { return printer.m_d->previewMode; }

std::vector<PreviewPage> PrinterAccess::takePages(QPrinter &printer) {
    std::vector<PreviewPage> pages;
    pages.swap(printer.m_d->preview->pages);
    return pages;
}

} // namespace QtPrivate
