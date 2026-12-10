// MIT License - see LICENSE
#pragma once

// What QLocale::system() asks Windows. Declared without <windows.h>, so that qlocale.cpp stays free of its macros.

#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>

namespace QtPrivate {

// The regional settings of the user. A string is empty, and a number is -1, where Windows does not say; then the
// locale data of Nt for `name` is used.
struct WindowsLocale {
    QString name; // the locale name of Windows, such as "en-AU"
    QString decimal, group, minus;
    QString longDate, shortDate, longTime, shortTime; // already as Qt format strings
    QString am, pm;
    QString currencySymbol, currencyIso, currencyFormat; // the format has %1 for the amount and %2 for the symbol
    int currencyDigits = -1;
    int firstDay = -1;       // Qt::DayOfWeek
    int measurement = -1;    // QLocale::MeasurementSystem
    QStringList uiLanguages; // the display languages the user prefers, such as "en-AU", most preferred first
};

WindowsLocale windowsUserLocale();

// Turns a date or time picture of Windows, such as "d/MM/yyyy" or "h:mm tt", into a format string of Qt.
QString windowsPictureToQtFormat(const QString &picture, bool time);

} // namespace QtPrivate
