// MIT License - see LICENSE
//
// The print system of platforms that Nt does not print on yet: no printers. QPrinter still writes PDF files.
#include "qprintbackend_p.h"

namespace QtPrivate {
namespace PrintBackend {

QStringList printerNames() { return QStringList(); }

QString defaultPrinterName() { return QString(); }

bool describe(const QString &name, PrinterDescription *description) {
    (void)name;
    (void)description;
    return false;
}

bool submit(const QString &fileName, const PrintJob &job, QString *error) {
    (void)fileName;
    (void)job;
    *error = QStringLiteral("printing to a printer is not supported on this platform");
    return false;
}

} // namespace PrintBackend
} // namespace QtPrivate
