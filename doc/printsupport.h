// MIT License - see LICENSE
//
// Overview page about Nt Print Support for the NDoc documentation. This file holds only a
// documentation comment and is not part of the library.

/*!
    \page nt-printsupport.html
    \title Using Nt Print Support
    \ingroup guides
    \brief How to print, write PDF files, list the printers and show the print dialogs.

    Nt Print Support is the Qt Print Support API: QPrinter is a paint device for printers, QPrinterInfo
    lists them, and QPrintDialog, QPageSetupDialog and QPrintPreviewDialog let the user choose. Code written
    for Qt's module builds against it unchanged:

    \code
    find_package(Nt6 REQUIRED)
    add_executable(editor main.cpp)
    target_link_libraries(editor PRIVATE Nt::PrintSupport)   # Qt6::PrintSupport is the same library
    \endcode

    \section1 Printing

    Paint on a QPrinter as on a widget or an image. newPage() ends a page and starts the next, and the
    document goes to the printer when the painter ends:

    \code
    void printReport(QWidget *window, const QStringList &lines) {
        QPrinter printer;
        QPrintDialog dialog(&printer, window);
        if (dialog.exec() != QDialog::Accepted)
            return;

        QPainter painter(&printer);
        const QRect page = printer.pageRect(QPrinter::DevicePixel).toRect();
        const int lineHeight = painter.fontMetrics().height();
        int y = 0;
        for (const QString &line : lines) {
            if (y + lineHeight > page.height()) {
                printer.newPage();
                y = 0;
            }
            painter.drawText(0, y + painter.fontMetrics().ascent(), line);
            y += lineHeight;
        }
    }
    \endcode

    Coordinates are pixels at QPrinter::resolution(), from the top left corner of the part of the page
    inside the margins. A QPrinter made with QPrinter::HighResolution paints at 1200 dots per inch; the
    default, QPrinter::ScreenResolution, at 96, where a widget's drawing code works unchanged.

    QPlainTextEdit::print() lays its text out for 96 dots per inch, so give it a printer at
    QPrinter::ScreenResolution.

    \section1 PDF Files

    A QPrinter whose output file name ends in \c .pdf writes a PDF file instead of printing; QPdfWriter
    does the same without the printer settings. The print dialog offers "Print to File (PDF)" too.

    \code
    QPrinter printer(QPrinter::HighResolution);
    printer.setOutputFileName("invoice.pdf");
    printer.setPageSize(QPageSize(QPageSize::A4));
    QPainter painter(&printer);
    renderInvoice(&painter, printer.pageRect(QPrinter::DevicePixel));
    \endcode

    \section1 Printers

    On Linux the printers are those of CUPS. Nt reads them with the CUPS command line tools, \c lpstat and
    \c lpoptions, and prints with \c lp, so it needs no CUPS library to build or run. A system without CUPS
    has no printers, and every QPrinter writes PDF files. The document is always PDF, which CUPS converts
    for the printer.

    \code
    for (const QPrinterInfo &info : QPrinterInfo::availablePrinters())
        qDebug() << info.printerName() << info.makeAndModel() << info.defaultPageSize().name();
    \endcode

    \section1 Preview

    QPrintPreviewDialog shows the pages before they are printed. It asks for them with its paintRequested()
    signal: connect it to the function that prints, which then paints on the preview's printer.

    \code
    QPrintPreviewDialog preview(&printer, window);
    QObject::connect(&preview, &QPrintPreviewDialog::paintRequested, editor,
                     [editor](QPrinter *p) { editor->print(p); });
    preview.exec();
    \endcode

    \section1 Platforms

    Printing works on Linux and the other Unix systems with CUPS. On macOS the library is built but lists no
    printers, and QPrinter writes PDF files only. It is not part of the Windows, web, Android or Zephyr
    builds yet.

    \sa QPrinter, QPrinterInfo, QPrintDialog, QPrintPreviewDialog, QPdfWriter
*/
