// MIT License - see LICENSE
//
// The parts of the print system that do not depend on the platform: the command line of lp and lpr, and media names.
#include "qprintbackend_p.h"

#include <QtCore/qfileinfo.h>
#include <QtCore/qprocess.h>
#include <QtCore/qregularexpression.h>

namespace QtPrivate {
namespace PrintBackend {

QStringList submitArguments(const QString &program, const QString &fileName, const PrintJob &job) {
    const bool lpr = QFileInfo(program).fileName() == QLatin1String("lpr");
    QStringList options;
    if (job.copies > 1 && job.collate)
        options << QStringLiteral("collate=true");
    switch (job.duplex) {
    case QPrinter::DuplexNone:
        options << QStringLiteral("sides=one-sided");
        break;
    case QPrinter::DuplexAuto:
    case QPrinter::DuplexLongSide:
        options << QStringLiteral("sides=two-sided-long-edge");
        break;
    case QPrinter::DuplexShortSide:
        options << QStringLiteral("sides=two-sided-short-edge");
        break;
    }
    if (job.color == QPrinter::GrayScale)
        options << QStringLiteral("print-color-mode=monochrome");
    if (job.order == QPrinter::LastPageFirst)
        options << QStringLiteral("outputorder=reverse");
    if (job.pageSize.isValid() && job.pageSize.id() != QPageSize::Custom)
        options << QStringLiteral("media=") + job.pageSize.key();

    QStringList arguments;
    if (!job.printer.isEmpty())
        arguments << (lpr ? QStringLiteral("-P") : QStringLiteral("-d")) << job.printer;
    if (job.copies > 1)
        arguments << (lpr ? QStringLiteral("-#") : QStringLiteral("-n")) << QString::number(job.copies);
    if (!job.title.isEmpty())
        arguments << (lpr ? QStringLiteral("-T") : QStringLiteral("-t")) << job.title;
    for (const QString &option : options)
        arguments << QStringLiteral("-o") << option;
    if (!job.extraOptions.trimmed().isEmpty())
        arguments << QProcess::splitCommand(job.extraOptions);
    arguments << fileName;
    return arguments;
}

QPageSize pageSizeFromMediaName(const QString &name) {
    QString media = name.trimmed();
    // PPD variants of a size print on the same paper: A4.Transverse, Letter.Fullbleed. A dot before digits is part
    // of a size instead (na_letter_8.5x11in).
    const qsizetype dot = media.indexOf(QLatin1Char('.'));
    if (dot > 0 && !media.startsWith(QLatin1String("Custom."))) {
        bool digits = false;
        for (qsizetype i = dot + 1; i < media.size(); ++i)
            digits = digits || media.at(i).isDigit();
        if (!digits)
            media.truncate(dot);
    }
    for (int id = 0; id <= QPageSize::LastPageSize; ++id) {
        const auto pageId = static_cast<QPageSize::PageSizeId>(id);
        if (pageId != QPageSize::Custom && QPageSize::key(pageId).compare(media, Qt::CaseInsensitive) == 0)
            return QPageSize(pageId);
    }
    // IPP self-describing names end with the size: iso_a4_210x297mm, na_letter_8.5x11in; PPD custom sizes say it
    // after "Custom.", in points unless a unit follows.
    static const QRegularExpression sized(
        QStringLiteral("(?:^Custom\\.|_)(\\d+(?:\\.\\d+)?)x(\\d+(?:\\.\\d+)?)(mm|in|cm|pt)?$"));
    const QRegularExpressionMatch match = sized.match(media);
    if (!match.hasMatch())
        return QPageSize();
    double width = match.captured(1).toDouble();
    double height = match.captured(2).toDouble();
    const QString unit = match.captured(3);
    if (width <= 0 || height <= 0)
        return QPageSize();
    if (unit == QLatin1String("cm")) {
        width *= 10;
        height *= 10;
    }
    const QPageSize::Unit units = unit == QLatin1String("in")                                  ? QPageSize::Inch
                                  : unit == QLatin1String("mm") || unit == QLatin1String("cm") ? QPageSize::Millimeter
                                                                                               : QPageSize::Point;
    // A size that matches a standard one, within a point, is that one, with its own name.
    const QPageSize::PageSizeId id = QPageSize::id(QSizeF(width, height), units, QPageSize::FuzzyMatch);
    if (id != QPageSize::Custom)
        return QPageSize(id);
    return QPageSize(QSizeF(width, height), units, media);
}

} // namespace PrintBackend
} // namespace QtPrivate
