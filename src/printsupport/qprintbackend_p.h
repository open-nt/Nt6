// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtGui/qpagelayout.h>
#include <QtGui/qpagesize.h>
#include <QtPrintSupport/qprinter.h>

namespace QtPrivate {

// What the print system says about one printer; QPrinterInfo shares it.
struct PrinterDescription {
    QString name;
    QString description;
    QString location;
    QString makeAndModel;
    bool isDefault = false;
    bool remote = false;
    QPrinter::PrinterState state = QPrinter::Idle;
    QList<QPageSize> pageSizes;
    QPageSize defaultPageSize;
    bool customPageSizes = false;
    QList<int> resolutions;
    QList<QPrinter::DuplexMode> duplexModes;
    QPrinter::DuplexMode defaultDuplex = QPrinter::DuplexNone;
    QList<QPrinter::ColorMode> colorModes;
    QPrinter::ColorMode defaultColor = QPrinter::GrayScale;
};

// A finished document on its way to a printer.
struct PrintJob {
    QString printer; // empty for the default destination of the print system
    QString title;
    QString program; // empty for lp, or lpr where there is no lp
    QString extraOptions;
    int copies = 1;
    bool collate = true;
    QPrinter::DuplexMode duplex = QPrinter::DuplexNone;
    QPrinter::ColorMode color = QPrinter::Color;
    QPrinter::PageOrder order = QPrinter::FirstPageFirst;
    QPageSize pageSize;
};

// The print system of the platform: CUPS through its command line tools on Unix, none elsewhere. Every function
// runs the tools and waits for them; none keeps anything between calls.
namespace PrintBackend {

QStringList printerNames();
QString defaultPrinterName();
// Fills `description` for the printer `name`; false if the print system has no such printer.
bool describe(const QString &name, PrinterDescription *description);
// Prints the PDF file `fileName`; false, with a message in `error`, if the print system refused it.
bool submit(const QString &fileName, const PrintJob &job, QString *error);

// The arguments that submit() gives `program` (lp or lpr) for `job` and `fileName`. Shared for the tests.
QStringList submitArguments(const QString &program, const QString &fileName, const PrintJob &job);
// The page size that a PPD or IPP media name (A4, Letter, iso_a4_210x297mm, Custom.200x300mm) stands for, or an
// invalid size.
QPageSize pageSizeFromMediaName(const QString &name);

} // namespace PrintBackend
} // namespace QtPrivate
