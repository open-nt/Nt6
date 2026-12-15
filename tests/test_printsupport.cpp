// MIT License - see LICENSE
//
// Tests for Nt Print Support on the offscreen platform: QPrinter writing PDF, preview mode, the dialogs, and the
// CUPS backend against stand-ins for lpstat, lpoptions and lp written to a temporary directory.
#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qtemporarydir.h>
#include <QtCore/qtenvironmentvariables.h>
#include <QtGui/qpainter.h>
#include <QtGui/qstylehints.h>
#include <QtPrintSupport/QAbstractPrintDialog>
#include <QtPrintSupport/QPageSetupDialog>
#include <QtPrintSupport/QPrintDialog>
#include <QtPrintSupport/QPrintPreviewDialog>
#include <QtPrintSupport/QPrintPreviewWidget>
#include <QtPrintSupport/QPrinter>
#include <QtPrintSupport/QPrinterInfo>
#include <QtPrintSupport/QtPrintSupport>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qplaintextedit.h>

#include "qprintbackend_p.h"
#include "qprinter_p.h"

#include <cstdio>
#include <cstdlib>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

#if QT_CONFIG(printdialog) && QT_CONFIG(printpreviewdialog)
static constexpr bool kFeatures = true;
#else
static constexpr bool kFeatures = false;
#endif

using namespace QtPrivate;

static QByteArray readFile(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

static void writeScript(const QString &path, const QByteArray &body) {
    QFile file(path);
    CHECK(file.open(QIODevice::WriteOnly));
    file.write("#!/bin/sh\n" + body);
    file.close();
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
}

// A directory with stand-ins for the CUPS tools: two printers, Office (the default, color, duplex, A4) and Lab
// (gray, Letter), and an lp that records its arguments and the document it was given.
static void writeFakeCups(const QString &dir) {
    writeScript(dir + QStringLiteral("/lpstat"),
                "case \"$1\" in\n"
                "  -e) echo Office; echo Lab ;;\n"
                "  -a) echo 'Office accepting requests'; echo 'Lab accepting requests' ;;\n"
                "  -d) echo 'system default destination: Office' ;;\n"
                "  *) exit 1 ;;\n"
                "esac\n");
    writeScript(dir + QStringLiteral("/lpoptions"),
                "if [ \"$3\" = \"-l\" ]; then\n"
                "  if [ \"$2\" = \"Office\" ]; then\n"
                "    echo 'PageSize/Media Size: Letter *A4 Legal A3 Custom.WIDTHxHEIGHT'\n"
                "    echo 'Duplex/2-Sided Printing: None *DuplexNoTumble DuplexTumble'\n"
                "    echo 'ColorModel/Color Mode: Gray *RGB'\n"
                "    echo 'Resolution/Resolution: 300dpi *600dpi 1200x600dpi'\n"
                "  else\n"
                "    echo 'PageSize/Media Size: *na_letter_8.5x11in iso_a4_210x297mm'\n"
                "  fi\n"
                "  exit 0\n"
                "fi\n"
                "if [ \"$2\" = \"Office\" ]; then\n"
                "  echo \"device-uri=usb://HP/LJ printer-info='Office laser' printer-location='Room 2\\ B' "
                "printer-make-and-model='HP LaserJet 4' printer-state=3 printer-type=36876\"\n"
                "elif [ \"$2\" = \"Lab\" ]; then\n"
                "  echo \"device-uri=ipp://lab.local/ipp printer-info=Lab printer-state=5 printer-type=2\"\n"
                "else\n"
                "  echo 'lpoptions: Unknown printer or class.' >&2; exit 1\n"
                "fi\n");
    writeScript(dir + QStringLiteral("/lp"), "echo \"$@\" > \"" + dir.toUtf8() +
                                                 "/args\"\n"
                                                 "for last; do :; done\n"
                                                 "/bin/cp \"$last\" \"" +
                                                 dir.toUtf8() + "/job.pdf\"\n");
}

static void testMediaNames() {
    CHECK(PrintBackend::pageSizeFromMediaName(QStringLiteral("A4")).id() == QPageSize::A4);
    CHECK(PrintBackend::pageSizeFromMediaName(QStringLiteral("letter")).id() == QPageSize::Letter);
    CHECK(PrintBackend::pageSizeFromMediaName(QStringLiteral("Letter.Fullbleed")).id() == QPageSize::Letter);
    CHECK(PrintBackend::pageSizeFromMediaName(QStringLiteral("iso_a4_210x297mm")).id() == QPageSize::A4);
    CHECK(PrintBackend::pageSizeFromMediaName(QStringLiteral("na_letter_8.5x11in")).id() == QPageSize::Letter);
    const QPageSize custom = PrintBackend::pageSizeFromMediaName(QStringLiteral("Custom.100x150mm"));
    CHECK(custom.isValid() && custom.id() == QPageSize::Custom);
    CHECK(qAbs(custom.size(QPageSize::Millimeter).width() - 100) < 0.5);
    CHECK(qAbs(custom.size(QPageSize::Millimeter).height() - 150) < 0.5);
    const QPageSize points = PrintBackend::pageSizeFromMediaName(QStringLiteral("Custom.288x432"));
    CHECK(points.isValid() && points.sizePoints() == QSize(288, 432));
    CHECK(!PrintBackend::pageSizeFromMediaName(QStringLiteral("Tray3")).isValid());
    CHECK(!PrintBackend::pageSizeFromMediaName(QString()).isValid());
}

static void testSubmitArguments() {
    PrintJob job;
    job.printer = QStringLiteral("Office");
    job.title = QStringLiteral("Report");
    job.copies = 3;
    job.collate = true;
    job.duplex = QPrinter::DuplexShortSide;
    job.color = QPrinter::GrayScale;
    job.order = QPrinter::LastPageFirst;
    job.pageSize = QPageSize(QPageSize::A4);
    job.extraOptions = QStringLiteral("-o fit-to-page");
    const QStringList lp =
        PrintBackend::submitArguments(QStringLiteral("/usr/bin/lp"), QStringLiteral("/tmp/f.pdf"), job);
    CHECK(lp == QStringList({"-d", "Office", "-n", "3", "-t", "Report", "-o", "collate=true", "-o",
                             "sides=two-sided-short-edge", "-o", "print-color-mode=monochrome", "-o",
                             "outputorder=reverse", "-o", "media=A4", "-o", "fit-to-page", "/tmp/f.pdf"}));
    const QStringList lpr = PrintBackend::submitArguments(QStringLiteral("lpr"), QStringLiteral("f.pdf"), job);
    CHECK(lpr.mid(0, 6) == QStringList({"-P", "Office", "-#", "3", "-T", "Report"}));
    PrintJob plain;
    CHECK(PrintBackend::submitArguments(QStringLiteral("lp"), QStringLiteral("f.pdf"), plain) ==
          QStringList({"-o", "sides=one-sided", "f.pdf"}));
}

static void testPdf(const QString &dir) {
    const QString path = dir + QStringLiteral("/out.pdf");
    QPrinter printer(QPrinter::HighResolution);
    CHECK(printer.resolution() == 1200);
    printer.setOutputFileName(path);
    CHECK(printer.outputFormat() == QPrinter::PdfFormat);
    CHECK(printer.isValid());
    CHECK(!printer.supportsMultipleCopies());
    printer.setDocName(QStringLiteral("Printed"));
    printer.setCreator(QStringLiteral("nt tests"));
    printer.setPageLayout(QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Portrait, QMarginsF(10, 20, 10, 20),
                                      QPageLayout::Millimeter));
    printer.setResolution(300);

    const QRectF paper = printer.paperRect(QPrinter::Millimeter);
    CHECK(qAbs(paper.width() - 210) < 0.5 && qAbs(paper.height() - 297) < 0.5 && paper.topLeft() == QPointF(0, 0));
    const QRectF page = printer.pageRect(QPrinter::Millimeter);
    CHECK(qAbs(page.left() - 10) < 0.5 && qAbs(page.top() - 20) < 0.5 && qAbs(page.width() - 190) < 0.5);
    const QRectF pixels = printer.pageRect(QPrinter::DevicePixel);
    CHECK(qAbs(pixels.width() - 190 / 25.4 * 300) < 2);
    CHECK(printer.width() == qRound(pixels.width()) || qAbs(printer.width() - pixels.width()) < 2);
    CHECK(printer.logicalDpiX() == 300 && printer.physicalDpiY() == 300);
    CHECK(qAbs(printer.paperRect(QPrinter::DevicePixel).width() - 210 / 25.4 * 300) < 2);

    printer.setFullPage(true);
    CHECK(printer.fullPage());
    CHECK(printer.pageRect(QPrinter::Millimeter).topLeft() == QPointF(0, 0));
    CHECK(qAbs(printer.width() - printer.paperRect(QPrinter::DevicePixel).width()) < 2);
    printer.setPageSize(QPageSize(QPageSize::A5));
    CHECK(printer.pageLayout().mode() == QPageLayout::FullPageMode);
    printer.setFullPage(false);
    printer.setPageSize(QPageSize(QPageSize::A4));
    CHECK(printer.pageLayout().mode() == QPageLayout::StandardMode);

    CHECK(printer.printerState() == QPrinter::Idle);
    {
        QPainter painter(&printer);
        CHECK(painter.isActive());
        CHECK(printer.printerState() == QPrinter::Active);
        painter.fillRect(QRect(0, 0, 300, 300), Qt::black);
        painter.drawText(QRect(0, 400, 2000, 200), Qt::AlignLeft, QStringLiteral("Hello, printer"));
        CHECK(printer.newPage());
        painter.drawEllipse(QRect(100, 100, 600, 600));
        CHECK(printer.newPage());
        painter.drawLine(0, 0, 500, 500);
    }
    CHECK(printer.printerState() == QPrinter::Idle);
    const QByteArray pdf = readFile(path);
    CHECK(pdf.startsWith("%PDF-1.4"));
    CHECK(pdf.contains("/Count 3"));
    CHECK(pdf.contains("/Title"));
    CHECK(pdf.trimmed().endsWith("%%EOF"));
    CHECK(!printer.newPage()); // not painting

    printer.setPdfVersion(QPagedPaintDevice::PdfVersion_1_6);
    CHECK(printer.pdfVersion() == QPagedPaintDevice::PdfVersion_1_6);
    {
        QPainter painter(&printer);
        painter.drawRect(10, 10, 100, 100);
    }
    CHECK(readFile(path).startsWith("%PDF-1.6"));

    // A plain text editor prints through QPagedPaintDevice.
    const QString textPath = dir + QStringLiteral("/text.pdf");
    QPrinter textPrinter;
    textPrinter.setOutputFileName(textPath);
    QPlainTextEdit edit;
    edit.setPlainText(QStringLiteral("line\n").repeated(200));
    edit.print(&textPrinter);
    const QByteArray text = readFile(textPath);
    CHECK(text.startsWith("%PDF") && !text.contains("/Count 1 "));
}

static void testAbort(const QString &dir) {
    const QString path = dir + QStringLiteral("/aborted.pdf");
    QPrinter printer;
    printer.setOutputFileName(path);
    CHECK(!printer.abort()); // not painting
    {
        QPainter painter(&printer);
        painter.drawRect(0, 0, 10, 10);
        CHECK(printer.abort());
        CHECK(!printer.newPage());
    }
    CHECK(printer.printerState() == QPrinter::Aborted);
    CHECK(!QFile::exists(path));
    // The next document prints again.
    {
        QPainter painter(&printer);
        painter.drawRect(0, 0, 10, 10);
    }
    CHECK(printer.printerState() == QPrinter::Idle);
    CHECK(QFile::exists(path));

    // PdfFormat without a file name is an error.
    QPrinter noFile;
    noFile.setOutputFormat(QPrinter::PdfFormat);
    {
        QPainter painter(&noFile);
        painter.drawRect(0, 0, 10, 10);
    }
    CHECK(noFile.printerState() == QPrinter::Error);
}

static void testSettings() {
    QPrinter printer;
    CHECK(printer.resolution() == 96);
    CHECK(printer.copyCount() == 1);
    printer.setCopyCount(4);
    CHECK(printer.copyCount() == 4);
    printer.setCopyCount(0);
    CHECK(printer.copyCount() == 4);
    CHECK(printer.collateCopies());
    printer.setCollateCopies(false);
    CHECK(!printer.collateCopies());
    printer.setPageOrder(QPrinter::LastPageFirst);
    CHECK(printer.pageOrder() == QPrinter::LastPageFirst);
    printer.setColorMode(QPrinter::GrayScale);
    CHECK(printer.colorMode() == QPrinter::GrayScale);
    printer.setDuplex(QPrinter::DuplexLongSide);
    CHECK(printer.duplex() == QPrinter::DuplexLongSide);
    CHECK(printer.paperSource() == QPrinter::Auto);
    printer.setPaperSource(QPrinter::Manual);
    CHECK(printer.paperSource() == QPrinter::Manual);
    CHECK(printer.fontEmbeddingEnabled());
    printer.setFontEmbeddingEnabled(false);
    CHECK(!printer.fontEmbeddingEnabled());
    printer.setFromTo(2, 5);
    CHECK(printer.fromPage() == 2 && printer.toPage() == 5);
    printer.setFromTo(6, 5);
    CHECK(printer.fromPage() == 2);
    printer.setPrintRange(QPrinter::PageRange);
    CHECK(printer.printRange() == QPrinter::PageRange);
    printer.setPrintProgram(QStringLiteral("lpr"));
    CHECK(printer.printProgram() == QStringLiteral("lpr"));
    printer.setPrinterSelectionOption(QStringLiteral("-o fit-to-page"));
    CHECK(printer.printerSelectionOption() == QStringLiteral("-o fit-to-page"));
    printer.setResolution(-1);
    CHECK(printer.resolution() == 96);
    CHECK(printer.supportedResolutions().contains(300));
    printer.setPrinterName(QString());
    CHECK(printer.outputFormat() == QPrinter::PdfFormat && printer.printerName().isEmpty());
    printer.setPrinterName(QStringLiteral("NoSuchPrinter"));
    CHECK(printer.printerName().isEmpty());
}

static void testPreview() {
    QPrinter printer(QPrinter::HighResolution);
    printer.setPageLayout(QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Portrait, QMarginsF(10, 10, 10, 10),
                                      QPageLayout::Millimeter));
    QPrintPreviewWidget preview(&printer);
    preview.resize(600, 800);
    int requests = 0;
    int seenResolution = 0;
    QObject::connect(&preview, &QPrintPreviewWidget::paintRequested, [&](QPrinter *target) {
        ++requests;
        CHECK(target == &printer);
        seenResolution = target->resolution();
        QPainter painter(target);
        for (int i = 0; i < 3; ++i) {
            if (i > 0)
                target->newPage();
            painter.fillRect(QRect(0, 0, 20, 20), Qt::black);
        }
    });
    CHECK(preview.pageCount() == 0);
    CHECK(preview.currentPage() == 0);
    preview.show();
    CHECK(requests == 1);
    CHECK(seenResolution == 96);
    CHECK(printer.resolution() == 1200);
    CHECK(!PrinterAccess::isPreview(printer));
    CHECK(preview.pageCount() == 3);
    CHECK(preview.currentPage() == 1);
    CHECK(preview.zoomMode() == QPrintPreviewWidget::FitToWidth);
    CHECK(preview.zoomFactor() > 0);

    preview.setZoomFactor(2.0);
    CHECK(preview.zoomMode() == QPrintPreviewWidget::CustomZoom);
    CHECK(qAbs(preview.zoomFactor() - 2.0) < 1e-9);
    preview.zoomIn(2.0);
    CHECK(qAbs(preview.zoomFactor() - 4.0) < 1e-9);
    preview.zoomOut(4.0);
    CHECK(qAbs(preview.zoomFactor() - 1.0) < 1e-9);
    preview.setCurrentPage(3);
    CHECK(preview.currentPage() == 3);
    preview.setCurrentPage(9);
    CHECK(preview.currentPage() == 3);
    preview.setFacingPagesViewMode();
    CHECK(preview.viewMode() == QPrintPreviewWidget::FacingPagesView);
    preview.setAllPagesViewMode();
    CHECK(preview.viewMode() == QPrintPreviewWidget::AllPagesView);
    preview.fitInView();
    CHECK(preview.zoomMode() == QPrintPreviewWidget::FitInView);

    preview.setLandscapeOrientation();
    CHECK(requests == 2);
    CHECK(preview.orientation() == QPageLayout::Landscape);
    CHECK(printer.pageLayout().orientation() == QPageLayout::Landscape);
    preview.setPortraitOrientation();
    CHECK(requests == 3);

    // The pages that preview mode painted: the paint rectangle at 96 dpi, black where the square was.
    PrinterAccess::setPreview(printer, true, 96);
    {
        QPainter painter(&printer);
        painter.fillRect(QRect(0, 0, 20, 20), Qt::black);
        printer.newPage();
    }
    PrinterAccess::setPreview(printer, false);
    const std::vector<PreviewPage> pages = PrinterAccess::takePages(printer);
    CHECK(pages.size() == 2);
    if (pages.size() == 2) {
        CHECK(qAbs(pages[0].image.width() - qRound(190 / 25.4 * 96)) <= 1);
        CHECK(qGray(pages[0].image.pixel(5, 5)) < 40);
        CHECK(qGray(pages[0].image.pixel(50, 50)) > 220);
        CHECK(qGray(pages[1].image.pixel(5, 5)) > 220);
    }
    CHECK(printer.resolution() == 1200);

    // The grab of the widget shows white pages.
    const QImage grab = preview.grab().toImage();
    CHECK(!grab.isNull());
}

static void testDialogs(const QString &dir) {
    QPrinter printer;
    printer.setOutputFileName(dir + QStringLiteral("/dialog.pdf"));
    printer.setCopyCount(3);
    printer.setDuplex(QPrinter::DuplexShortSide);
    printer.setColorMode(QPrinter::GrayScale);
    printer.setPageOrder(QPrinter::LastPageFirst);
    printer.setPageOrientation(QPageLayout::Landscape);

    QPrintDialog dialog(&printer);
    CHECK(dialog.printer() == &printer);
    CHECK(dialog.testOption(QAbstractPrintDialog::PrintToFile));
    CHECK(dialog.testOption(QAbstractPrintDialog::PrintPageRange));
    CHECK(!dialog.testOption(QAbstractPrintDialog::PrintSelection));
    dialog.setOption(QAbstractPrintDialog::PrintSelection);
    CHECK(dialog.testOption(QAbstractPrintDialog::PrintSelection));
    dialog.setOption(QAbstractPrintDialog::PrintSelection, false);
    CHECK(!dialog.options().testFlag(QAbstractPrintDialog::PrintSelection));
    dialog.setMinMax(1, 20);
    CHECK(dialog.minPage() == 1 && dialog.maxPage() == 20);
    dialog.setFromTo(3, 7);
    CHECK(dialog.fromPage() == 3 && printer.toPage() == 7);
    dialog.setPrintRange(QAbstractPrintDialog::PageRange);
    CHECK(printer.printRange() == QPrinter::PageRange);
    QPrinter *accepted = nullptr;
    QObject::connect(&dialog, &QPrintDialog::accepted, [&](QPrinter *p) { accepted = p; });
    dialog.show();
    dialog.accept();
    CHECK(accepted == &printer);
    CHECK(dialog.result() == QDialog::Accepted);
    // Accepting without changes writes back what the dialog read.
    CHECK(printer.outputFormat() == QPrinter::PdfFormat);
    CHECK(printer.outputFileName() == dir + QStringLiteral("/dialog.pdf"));
    CHECK(printer.copyCount() == 3);
    CHECK(printer.colorMode() == QPrinter::GrayScale);
    CHECK(printer.pageOrder() == QPrinter::LastPageFirst);
    CHECK(printer.pageLayout().orientation() == QPageLayout::Landscape);
    CHECK(printer.printRange() == QPrinter::PageRange);
    CHECK(printer.fromPage() == 3 && printer.toPage() == 7);

    QPrintDialog own;
    CHECK(own.printer() != nullptr);
    QWidget tab;
    tab.setWindowTitle(QStringLiteral("Extra"));
    own.setOptionTabs({&tab});
    own.reject();
    CHECK(own.result() == QDialog::Rejected);

    QPrinter layoutPrinter;
    layoutPrinter.setPageLayout(QPageLayout(QPageSize(QPageSize::A5), QPageLayout::Landscape, QMarginsF(15, 12, 15, 12),
                                            QPageLayout::Millimeter));
    QPageSetupDialog setup(&layoutPrinter);
    CHECK(setup.printer() == &layoutPrinter);
    setup.show();
    setup.accept();
    const QPageLayout layout = layoutPrinter.pageLayout();
    CHECK(layout.pageSize().id() == QPageSize::A5);
    CHECK(layout.orientation() == QPageLayout::Landscape);
    const QMarginsF margins = layout.margins(QPageLayout::Millimeter);
    CHECK(qAbs(margins.left() - 15) < 0.2 && qAbs(margins.top() - 12) < 0.2);

    QPrinter previewPrinter;
    QPrintPreviewDialog previewDialog(&previewPrinter);
    CHECK(previewDialog.printer() == &previewPrinter);
    int requests = 0;
    QObject::connect(&previewDialog, &QPrintPreviewDialog::paintRequested, [&](QPrinter *p) {
        ++requests;
        QPainter painter(p);
        painter.drawRect(0, 0, 50, 50);
    });
    previewDialog.show();
    CHECK(requests == 1);
    previewDialog.done(QDialog::Rejected);
    CHECK(previewDialog.result() == QDialog::Rejected);

    QPrintPreviewDialog ownPreview;
    CHECK(ownPreview.printer() != nullptr);
}

static void testCups(const QString &dir) {
    const QString bin = dir + QStringLiteral("/bin");
    QDir().mkpath(bin);
    writeFakeCups(bin);
    const QByteArray path = qgetenv("PATH");
    qputenv("PATH", bin.toUtf8() + ":/usr/bin:/bin");
    qunsetenv("LPDEST");
    qunsetenv("PRINTER");

    CHECK(QPrinterInfo::availablePrinterNames() == QStringList({"Office", "Lab"}));
    CHECK(QPrinterInfo::defaultPrinterName() == QStringLiteral("Office"));
    const QList<QPrinterInfo> printers = QPrinterInfo::availablePrinters();
    CHECK(printers.size() == 2);

    const QPrinterInfo office = QPrinterInfo::printerInfo(QStringLiteral("Office"));
    CHECK(!office.isNull());
    CHECK(office.printerName() == QStringLiteral("Office"));
    CHECK(office.description() == QStringLiteral("Office laser"));
    CHECK(office.location() == QStringLiteral("Room 2 B"));
    CHECK(office.makeAndModel() == QStringLiteral("HP LaserJet 4"));
    CHECK(office.isDefault());
    CHECK(!office.isRemote());
    CHECK(office.state() == QPrinter::Idle);
    CHECK(office.defaultPageSize().id() == QPageSize::A4);
    CHECK(office.supportedPageSizes().size() == 4);
    CHECK(office.supportsCustomPageSizes());
    CHECK(office.minimumPhysicalPageSize().id() == QPageSize::A4 ||
          office.minimumPhysicalPageSize().id() == QPageSize::Letter);
    CHECK(office.maximumPhysicalPageSize().id() == QPageSize::A3);
    CHECK(office.supportedResolutions() == QList<int>({300, 600, 1200}));
    CHECK(office.defaultDuplexMode() == QPrinter::DuplexLongSide);
    CHECK(office.supportedDuplexModes().contains(QPrinter::DuplexShortSide));
    CHECK(office.supportedDuplexModes().contains(QPrinter::DuplexAuto));
    CHECK(office.defaultColorMode() == QPrinter::Color);
    CHECK(office.supportedColorModes().size() == 2);

    const QPrinterInfo lab = QPrinterInfo::printerInfo(QStringLiteral("Lab"));
    CHECK(lab.description() == QStringLiteral("Lab"));
    CHECK(lab.isRemote());
    CHECK(!lab.isDefault());
    CHECK(lab.state() == QPrinter::Error);
    CHECK(lab.defaultPageSize().id() == QPageSize::Letter);
    CHECK(lab.supportedColorModes() == QList<QPrinter::ColorMode>({QPrinter::GrayScale}));
    CHECK(lab.supportedDuplexModes() == QList<QPrinter::DuplexMode>({QPrinter::DuplexNone}));
    CHECK(QPrinterInfo::printerInfo(QStringLiteral("Nope")).isNull());

    qputenv("PRINTER", "Lab");
    CHECK(QPrinterInfo::defaultPrinterName() == QStringLiteral("Lab"));
    qputenv("PRINTER", "Missing");
    CHECK(QPrinterInfo::defaultPrinterName() == QStringLiteral("Office"));
    qunsetenv("PRINTER");

    QPrinter printer;
    CHECK(printer.outputFormat() == QPrinter::NativeFormat);
    CHECK(printer.printerName() == QStringLiteral("Office"));
    CHECK(printer.isValid());
    CHECK(printer.supportsMultipleCopies());
    CHECK(printer.pageLayout().pageSize().id() == QPageSize::A4);
    CHECK(printer.duplex() == QPrinter::DuplexLongSide);
    CHECK(printer.supportedResolutions() == QList<int>({300, 600, 1200}));
    CHECK(QPrinterInfo(printer).printerName() == QStringLiteral("Office"));
    printer.setDocName(QStringLiteral("Job title"));
    printer.setCopyCount(2);
    {
        QPainter painter(&printer);
        painter.drawRect(0, 0, 100, 100);
    }
    CHECK(printer.printerState() == QPrinter::Idle);
    const QString args = QString::fromUtf8(readFile(bin + QStringLiteral("/args"))).trimmed();
    CHECK(args.startsWith(QStringLiteral("-d Office -n 2 -t Job title -o collate=true -o sides=two-sided-long-edge")));
    CHECK(readFile(bin + QStringLiteral("/job.pdf")).startsWith("%PDF"));

    printer.setPrinterName(QStringLiteral("Lab"));
    CHECK(printer.printerName() == QStringLiteral("Lab"));
    printer.setOutputFileName(dir + QStringLiteral("/file.pdf"));
    CHECK(printer.outputFormat() == QPrinter::PdfFormat);
    printer.setOutputFileName(QString());
    CHECK(printer.outputFormat() == QPrinter::NativeFormat);

    QPrinter lpr(QPrinterInfo::printerInfo(QStringLiteral("Lab")));
    CHECK(lpr.printerName() == QStringLiteral("Lab"));
    CHECK(lpr.pageLayout().pageSize().id() == QPageSize::Letter);
    CHECK(lpr.colorMode() == QPrinter::GrayScale);

    // The print dialog lists the printers and the file.
    QPrinter dialogPrinter;
    QPrintDialog dialog(&dialogPrinter);
    dialog.accept();
    CHECK(dialogPrinter.printerName() == QStringLiteral("Office"));
    CHECK(dialogPrinter.outputFormat() == QPrinter::NativeFormat);

    // Without CUPS there are no printers, and printers write PDF.
    const QString none = dir + QStringLiteral("/none");
    QDir().mkpath(none);
    writeScript(none + QStringLiteral("/lpstat"), "exit 1\n");
    qputenv("PATH", none.toUtf8());
    CHECK(QPrinterInfo::availablePrinterNames().isEmpty());
    CHECK(QPrinterInfo::defaultPrinter().isNull());
    QPrinter pdfOnly;
    CHECK(pdfOnly.outputFormat() == QPrinter::PdfFormat);
    CHECK(!QPrinterInfo().isDefault() && QPrinterInfo().printerName().isEmpty());
    qputenv("PATH", path);
}

int main(int argc, char **argv) {
    ::setenv("QT_QPA_PLATFORM", "offscreen", 1);
    ::setenv("QT_SCALE_FACTOR", "1", 1);
    QApplication app(argc, argv);
    app.styleHints()->setColorScheme(Qt::ColorScheme::Light);
    CHECK(kFeatures);
    QTemporaryDir dir;
    CHECK(dir.isValid());
    // Keep the printers of the machine out of the tests that do not want them.
    const QByteArray path = qgetenv("PATH");
    const QString empty = dir.path() + QStringLiteral("/empty");
    QDir().mkpath(empty);
    writeScript(empty + QStringLiteral("/lpstat"), "exit 1\n");
    qputenv("PATH", empty.toUtf8() + ":" + path);
    testMediaNames();
    testSubmitArguments();
    testPdf(dir.path());
    testAbort(dir.path());
    testSettings();
    testPreview();
    testDialogs(dir.path());
    qputenv("PATH", path);
    testCups(dir.path());
    if (g_failures == 0)
        std::puts("all print support tests passed");
    return g_failures == 0 ? 0 : 1;
}
