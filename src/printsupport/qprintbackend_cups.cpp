// MIT License - see LICENSE
//
// The print system of Unix: CUPS, through its command line tools lpstat, lpoptions and lp, so that Nt needs no
// library of CUPS to build or to run. Where the tools are missing there are no printers.
#include "qprintbackend_p.h"

#include <QtCore/qbytearray.h>
#include <QtCore/qmap.h>
#include <QtCore/qprocess.h>
#include <QtCore/qstandardpaths.h>
#include <QtCore/qtenvironmentvariables.h>

namespace QtPrivate {
namespace PrintBackend {

namespace {

// printer-type bits of CUPS.
constexpr unsigned kRemote = 0x0002;
constexpr unsigned kColor = 0x0004;
constexpr unsigned kDuplex = 0x0008;
constexpr unsigned kVariable = 0x8000;

// The standard output of `program` with `arguments`, or false if it could not run or failed.
bool run(const QString &program, const QStringList &arguments, QByteArray *output) {
    if (QStandardPaths::findExecutable(program).isEmpty())
        return false;
    QProcess process;
    // The tools translate their messages; the parsing below reads the English ones.
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    process.setProcessEnvironment(environment);
    process.start(program, arguments);
    if (!process.waitForStarted(5000))
        return false;
    process.closeWriteChannel();
    if (!process.waitForFinished(10000)) {
        process.kill();
        process.waitForFinished(1000);
        return false;
    }
    *output = process.readAllStandardOutput();
    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}

QStringList lines(const QByteArray &output) {
    return QString::fromUtf8(output).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
}

// The name=value pairs that `lpoptions -p` prints on one line, with values in single or double quotes, or with
// backslashes before spaces.
QMap<QString, QString> parseAttributes(const QString &text) {
    QMap<QString, QString> attributes;
    qsizetype i = 0;
    const qsizetype n = text.size();
    while (i < n) {
        while (i < n && text.at(i).isSpace())
            ++i;
        QString key;
        while (i < n && text.at(i) != QLatin1Char('=') && !text.at(i).isSpace())
            key += text.at(i++);
        QString value;
        if (i < n && text.at(i) == QLatin1Char('=')) {
            ++i;
            QChar quote;
            while (i < n) {
                const QChar c = text.at(i);
                if (!quote.isNull()) {
                    if (c == quote)
                        quote = QChar();
                    else if (c == QLatin1Char('\\') && i + 1 < n)
                        value += text.at(++i);
                    else
                        value += c;
                } else if (c == QLatin1Char('\'') || c == QLatin1Char('"')) {
                    quote = c;
                } else if (c == QLatin1Char('\\') && i + 1 < n) {
                    value += text.at(++i);
                } else if (c.isSpace()) {
                    break;
                } else {
                    value += c;
                }
                ++i;
            }
        }
        if (!key.isEmpty())
            attributes.insert(key, value);
    }
    return attributes;
}

// One option of `lpoptions -l`: "PageSize/Media Size: Letter *A4 Legal".
struct Option {
    QStringList choices;
    QString defaultChoice;
};

QMap<QString, Option> parseOptions(const QByteArray &output) {
    QMap<QString, Option> options;
    for (const QString &line : lines(output)) {
        const qsizetype colon = line.indexOf(QLatin1String(": "));
        if (colon <= 0)
            continue;
        QString key = line.left(colon);
        const qsizetype slash = key.indexOf(QLatin1Char('/'));
        if (slash >= 0)
            key.truncate(slash);
        Option option;
        for (QString choice : line.mid(colon + 2).split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
            if (choice.startsWith(QLatin1Char('*'))) {
                choice.remove(0, 1);
                option.defaultChoice = choice;
            }
            option.choices << choice;
        }
        options.insert(key.trimmed(), option);
    }
    return options;
}

QPrinter::ColorMode colorOf(const QString &choice) {
    const QString c = choice.toLower();
    return c.contains(QLatin1String("gray")) || c.contains(QLatin1String("grey")) || c == QLatin1String("black") ||
                   c == QLatin1String("monochrome") || c == QLatin1String("bi-level")
               ? QPrinter::GrayScale
               : QPrinter::Color;
}

QPrinter::DuplexMode duplexOf(const QString &choice) {
    const QString c = choice.toLower();
    if (c == QLatin1String("duplexnotumble") || c == QLatin1String("two-sided-long-edge"))
        return QPrinter::DuplexLongSide;
    if (c == QLatin1String("duplextumble") || c == QLatin1String("two-sided-short-edge"))
        return QPrinter::DuplexShortSide;
    return QPrinter::DuplexNone;
}

template <typename T> void addOnce(QList<T> &list, T value) {
    if (!list.contains(value))
        list << value;
}

} // namespace

QStringList printerNames() {
    QByteArray output;
    if (run(QStringLiteral("lpstat"), {QStringLiteral("-e")}, &output))
        return lines(output);
    // CUPS before 2.2 has no -e: "lpstat -a" starts each line with the name of a destination.
    QStringList names;
    if (run(QStringLiteral("lpstat"), {QStringLiteral("-a")}, &output)) {
        for (const QString &line : lines(output)) {
            const QString name = line.section(QLatin1Char(' '), 0, 0);
            if (!name.isEmpty())
                names << name;
        }
    }
    return names;
}

QString defaultPrinterName() {
    // As lp does: LPDEST, then PRINTER, then the default of the print system.
    for (const char *variable : {"LPDEST", "PRINTER"}) {
        const QString name = qEnvironmentVariable(variable);
        if (!name.isEmpty() && printerNames().contains(name))
            return name;
    }
    QByteArray output;
    if (!run(QStringLiteral("lpstat"), {QStringLiteral("-d")}, &output))
        return QString();
    const QString text = QString::fromUtf8(output).trimmed();
    const qsizetype colon = text.lastIndexOf(QLatin1Char(':'));
    if (colon < 0)
        return QString(); // "no system default destination"
    return text.mid(colon + 1).trimmed();
}

bool describe(const QString &name, PrinterDescription *description) {
    // lpoptions fails for a destination that CUPS does not have.
    QByteArray output;
    if (name.isEmpty() || !run(QStringLiteral("lpoptions"), {QStringLiteral("-p"), name}, &output))
        return false;
    PrinterDescription d;
    d.name = name;
    d.isDefault = defaultPrinterName() == name;

    unsigned type = 0;
    {
        const QMap<QString, QString> attributes = parseAttributes(QString::fromUtf8(output).trimmed());
        d.description = attributes.value(QStringLiteral("printer-info"));
        d.location = attributes.value(QStringLiteral("printer-location"));
        d.makeAndModel = attributes.value(QStringLiteral("printer-make-and-model"));
        type = attributes.value(QStringLiteral("printer-type")).toUInt();
        const int state = attributes.value(QStringLiteral("printer-state")).toInt();
        d.state = state == 4 ? QPrinter::Active : state == 5 ? QPrinter::Error : QPrinter::Idle;
        const QString uri = attributes.value(QStringLiteral("device-uri"));
        d.remote = (type & kRemote) != 0 || uri.startsWith(QLatin1String("ipp")) ||
                   uri.startsWith(QLatin1String("http")) || uri.startsWith(QLatin1String("lpd")) ||
                   uri.startsWith(QLatin1String("socket")) || uri.startsWith(QLatin1String("dnssd"));
    }
    if (d.description.isEmpty())
        d.description = name;

    if (run(QStringLiteral("lpoptions"), {QStringLiteral("-p"), name, QStringLiteral("-l")}, &output)) {
        const QMap<QString, Option> options = parseOptions(output);
        const Option sizes = options.value(QStringLiteral("PageSize"), options.value(QStringLiteral("media")));
        for (const QString &choice : sizes.choices) {
            if (choice.startsWith(QLatin1String("Custom"), Qt::CaseInsensitive) && !choice.contains(QLatin1Char('x'))) {
                d.customPageSizes = true;
                continue;
            }
            const QPageSize size = pageSizeFromMediaName(choice);
            if (!size.isValid())
                continue;
            bool known = false;
            for (const QPageSize &other : d.pageSizes)
                known = known || other.isEquivalentTo(size);
            if (!known)
                d.pageSizes << size;
            if (choice == sizes.defaultChoice)
                d.defaultPageSize = size;
        }
        for (const QString &choice : options.value(QStringLiteral("Resolution")).choices) {
            bool ok = false;
            qsizetype digits = 0;
            while (digits < choice.size() && choice.at(digits).isDigit())
                ++digits;
            const int dpi = choice.left(digits).toInt(&ok);
            if (ok && dpi > 0)
                addOnce(d.resolutions, dpi);
        }
        const Option duplex = options.value(QStringLiteral("Duplex"), options.value(QStringLiteral("sides")));
        for (const QString &choice : duplex.choices)
            addOnce(d.duplexModes, duplexOf(choice));
        if (!duplex.defaultChoice.isEmpty())
            d.defaultDuplex = duplexOf(duplex.defaultChoice);
        const Option color =
            options.value(QStringLiteral("ColorModel"), options.value(QStringLiteral("print-color-mode")));
        for (const QString &choice : color.choices)
            addOnce(d.colorModes, colorOf(choice));
        if (!color.defaultChoice.isEmpty())
            d.defaultColor = colorOf(color.defaultChoice);
    }
    // Without the options, the type bits of the printer say what it can do.
    if (d.colorModes.isEmpty()) {
        d.colorModes << QPrinter::GrayScale;
        if ((type & kColor) != 0) {
            d.colorModes << QPrinter::Color;
            d.defaultColor = QPrinter::Color;
        }
    }
    if (d.duplexModes.isEmpty()) {
        d.duplexModes << QPrinter::DuplexNone;
        if ((type & kDuplex) != 0)
            d.duplexModes << QPrinter::DuplexLongSide << QPrinter::DuplexShortSide;
    }
    if (d.duplexModes.contains(QPrinter::DuplexLongSide) || d.duplexModes.contains(QPrinter::DuplexShortSide))
        addOnce(d.duplexModes, QPrinter::DuplexAuto);
    if ((type & kVariable) != 0)
        d.customPageSizes = true;
    if (!d.defaultPageSize.isValid() && !d.pageSizes.isEmpty())
        d.defaultPageSize = d.pageSizes.constFirst();
    *description = d;
    return true;
}

bool submit(const QString &fileName, const PrintJob &job, QString *error) {
    QString program = job.program;
    if (program.isEmpty()) {
        program = QStandardPaths::findExecutable(QStringLiteral("lp"));
        if (program.isEmpty())
            program = QStandardPaths::findExecutable(QStringLiteral("lpr"));
    }
    if (program.isEmpty()) {
        *error = QStringLiteral("neither lp nor lpr was found; is CUPS installed?");
        return false;
    }
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(program, submitArguments(program, fileName, job));
    if (!process.waitForStarted(5000)) {
        *error = QStringLiteral("could not start ") + program;
        return false;
    }
    process.closeWriteChannel();
    if (!process.waitForFinished(60000)) {
        process.kill();
        process.waitForFinished(1000);
        *error = program + QStringLiteral(" did not finish");
        return false;
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        *error = QString::fromLocal8Bit(process.readAll()).trimmed();
        if (error->isEmpty())
            *error = program + QStringLiteral(" failed");
        return false;
    }
    return true;
}

} // namespace PrintBackend
} // namespace QtPrivate
