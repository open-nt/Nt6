// MIT License - see LICENSE
#pragma once

// The printf-style number formats of the label formats of Nt Charts and Nt Graphs, formatted by Nt itself: one
// conversion (%d, %i, %u, %o, %x, %X, %f, %F, %e, %E, %g, %G, %c, %s) with its flags, width and precision, and text
// around it. The format is data: anything else is copied as it is, and no locale is used.

#include <QtCore/qstring.h>

#include <algorithm>
#include <cmath>

namespace QtPrivate {

inline QString formatPrintfNumber(const QString &format, double value) {
    QString out;
    bool done = false;
    const qsizetype size = format.size();
    qsizetype i = 0;
    while (i < size) {
        const QChar c = format.at(i);
        if (c != u'%') {
            out += c;
            ++i;
            continue;
        }
        if (i + 1 < size && format.at(i + 1) == u'%') {
            out += u'%';
            i += 2;
            continue;
        }
        if (done) {
            out += c;
            ++i;
            continue;
        }
        qsizetype j = i + 1;
        bool left = false, plus = false, space = false, zero = false, alt = false;
        for (; j < size; ++j) {
            const char f = format.at(j).toLatin1();
            if (f == '-')
                left = true;
            else if (f == '+')
                plus = true;
            else if (f == ' ')
                space = true;
            else if (f == '0')
                zero = true;
            else if (f == '#')
                alt = true;
            else
                break;
        }
        int width = 0, precision = -1;
        for (; j < size && format.at(j).isDigit(); ++j)
            width = std::min(64, width * 10 + format.at(j).digitValue());
        if (j < size && format.at(j) == u'.') {
            precision = 0;
            for (++j; j < size && format.at(j).isDigit(); ++j)
                precision = std::min(32, precision * 10 + format.at(j).digitValue());
        }
        while (j < size && QStringLiteral("hlLqjzt").contains(format.at(j)))
            ++j;
        if (j >= size) {
            out += format.mid(i);
            break;
        }
        const char conv = format.at(j).toLatin1();
        QString digits, prefix;
        bool negative = false, numeric = true;
        switch (conv) {
        case 'd':
        case 'i':
        case 'u':
        case 'o':
        case 'x':
        case 'X': {
            const double r = std::isfinite(value) ? std::clamp(std::round(value), -9.2e18, 9.2e18) : 0.0;
            const auto n = static_cast<qlonglong>(r);
            negative = n < 0;
            const qulonglong magnitude = negative ? 0ULL - static_cast<qulonglong>(n) : static_cast<qulonglong>(n);
            const int base = conv == 'o' ? 8 : (conv == 'x' || conv == 'X') ? 16 : 10;
            digits = QString::number(magnitude, base);
            if (conv == 'X')
                digits = digits.toUpper();
            if (alt && base == 16 && magnitude != 0)
                prefix = conv == 'X' ? QStringLiteral("0X") : QStringLiteral("0x");
            if (alt && base == 8)
                prefix = QStringLiteral("0");
            if (precision >= 0 && digits.size() < precision)
                digits = QString(precision - digits.size(), u'0') + digits;
            break;
        }
        case 'f':
        case 'F':
        case 'e':
        case 'E':
        case 'g':
        case 'G': {
            negative = value < 0.0;
            const char lower = static_cast<char>(conv == 'F' ? 'f' : (conv | 0x20));
            if (std::isnan(value))
                digits = QStringLiteral("nan");
            else if (std::isinf(value))
                digits = QStringLiteral("inf");
            else
                digits = QString::number(std::fabs(value), lower, precision < 0 ? 6 : precision);
            if (conv == 'F' || conv == 'E' || conv == 'G')
                digits = digits.toUpper();
            break;
        }
        case 'c':
            numeric = false;
            if (std::isfinite(value) && value >= 32.0 && value < 0x10000)
                digits = QChar(static_cast<char16_t>(value));
            break;
        case 's':
            numeric = false;
            digits = QString::number(value, 'g', 6);
            break;
        default:
            out += format.mid(i, j - i + 1);
            i = j + 1;
            continue;
        }
        const QString sign = negative ? QStringLiteral("-")
                             : plus   ? QStringLiteral("+")
                             : space  ? QStringLiteral(" ")
                                      : QString();
        QString body = sign + prefix + digits;
        if (body.size() < width) {
            const qsizetype pad = width - body.size();
            if (left)
                body += QString(pad, u' ');
            else if (zero && numeric)
                body = sign + prefix + QString(pad, u'0') + digits;
            else
                body = QString(pad, u' ') + body;
        }
        out += body;
        done = true;
        i = j + 1;
    }
    return out;
}

} // namespace QtPrivate
