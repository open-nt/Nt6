// MIT License - see LICENSE
//
// The regional settings of the user for QLocale::system(): the locale that is chosen in the Settings of Windows, and
// the formats that the user changed there.
#include "qlocale_windows_p.h"

#include <QtCore/qlocale.h>
#include <QtCore/qnamespace.h>

#include <windows.h>

namespace QtPrivate {

namespace {

QString fromWide(const wchar_t *text, int length) {
    return QString::fromUtf16(reinterpret_cast<const char16_t *>(text), static_cast<qsizetype>(length));
}

// The setting `type` of the user's locale as text; empty if Windows has none.
QString info(LCTYPE type) {
    wchar_t buffer[128];
    const int n = GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, type, buffer, static_cast<int>(std::size(buffer)));
    return n > 1 ? fromWide(buffer, n - 1) : QString();
}

// The setting `type` as a number; -1 if Windows has none.
int number(LCTYPE type) {
    DWORD value = 0;
    const int n =
        GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, type | LOCALE_RETURN_NUMBER, reinterpret_cast<wchar_t *>(&value),
                        static_cast<int>(sizeof(value) / sizeof(wchar_t)));
    return n > 0 ? static_cast<int>(value) : -1;
}

} // namespace

QString windowsPictureToQtFormat(const QString &picture, bool time) {
    // The two notations agree on d, M, h, H, m, s and on text in single quotes. Windows has the day period as "t"
    // or "tt" (in Qt "t" is the time zone), years of one or five digits and the era "g", which Qt does not have.
    QString out;
    const qsizetype n = picture.size();
    for (qsizetype i = 0; i < n;) {
        const QChar c = picture.at(i);
        if (c == u'\'') {
            // Quoted text is copied as it is, with the quotes; '' inside it stays an apostrophe in both notations.
            qsizetype end = i + 1;
            while (end < n) {
                if (picture.at(end) == u'\'') {
                    if (end + 1 < n && picture.at(end + 1) == u'\'') {
                        end += 2;
                        continue;
                    }
                    break;
                }
                ++end;
            }
            end = end < n ? end + 1 : n;
            out.append(picture.mid(i, end - i));
            if (end == n && (end - i < 2 || picture.at(n - 1) != u'\''))
                out.append(QChar(u'\'')); // Windows accepts a quote that is never closed
            i = end;
            continue;
        }
        qsizetype count = 1;
        while (i + count < n && picture.at(i + count) == c)
            ++count;
        if (c == u't') {
            if (time)
                out.append(QString(u"AP"));
        } else if (c == u'g') {
            // the era: left out, and the space before it too
            if (out.endsWith(QChar(u' ')))
                out.chop(1);
        } else if (c == u'y') {
            out.append(QString(count <= 2 ? u"yy" : u"yyyy"));
        } else if ((c == u'd' || c == u'M') && count > 4) {
            out.append(QString(4, c));
        } else if ((c == u'h' || c == u'H' || c == u'm' || c == u's') && count > 2) {
            out.append(QString(2, c));
        } else if (c.isLetter() && QString(u"dMhHmsyt").indexOf(c) < 0) {
            // A letter that means nothing to Windows is shown as it is; Qt might take it for a field.
            out.append(QChar(u'\''));
            out.append(QString(count, c));
            out.append(QChar(u'\''));
        } else {
            out.append(QString(count, c));
        }
        i += count;
    }
    return out.trimmed();
}

WindowsLocale windowsUserLocale() {
    WindowsLocale r;
    wchar_t name[LOCALE_NAME_MAX_LENGTH];
    const int length = GetUserDefaultLocaleName(name, LOCALE_NAME_MAX_LENGTH);
    if (length > 1)
        r.name = fromWide(name, length - 1);

    r.decimal = info(LOCALE_SDECIMAL);
    r.group = info(LOCALE_STHOUSAND);
    r.minus = info(LOCALE_SNEGATIVESIGN);
    r.longDate = windowsPictureToQtFormat(info(LOCALE_SLONGDATE), false);
    r.shortDate = windowsPictureToQtFormat(info(LOCALE_SSHORTDATE), false);
    r.longTime = windowsPictureToQtFormat(info(LOCALE_STIMEFORMAT), true);
    r.shortTime = windowsPictureToQtFormat(info(LOCALE_SSHORTTIME), true);
    r.am = info(LOCALE_S1159);
    r.pm = info(LOCALE_S2359);
    r.currencySymbol = info(LOCALE_SCURRENCY);
    r.currencyIso = info(LOCALE_SINTLSYMBOL);
    r.currencyDigits = number(LOCALE_ICURRDIGITS);
    // Where the symbol goes: 0 "$1", 1 "1$", 2 "$ 1", 3 "1 $".
    static const char16_t *const currencyFormats[] = {u"%2%1", u"%1%2", u"%2 %1", u"%1 %2"};
    const int position = number(LOCALE_ICURRENCY);
    if (position >= 0 && position <= 3)
        r.currencyFormat = QString(currencyFormats[position]);
    // Windows counts the days from Monday as 0.
    const int first = number(LOCALE_IFIRSTDAYOFWEEK);
    if (first >= 0 && first <= 6)
        r.firstDay = first + Qt::Monday;
    // 0 is metric and 1 is the system of the United States.
    const int measure = number(LOCALE_IMEASURE);
    if (measure == 0)
        r.measurement = QLocale::MetricSystem;
    else if (measure == 1)
        r.measurement = QLocale::ImperialUSSystem;

    // The display languages, as a list of names that each end in a null character.
    ULONG count = 0, size = 0;
    if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, nullptr, &size) && size > 1) {
        QList<wchar_t> buffer(static_cast<qsizetype>(size));
        if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, buffer.data(), &size)) {
            for (const wchar_t *p = buffer.constData(); *p; p += lstrlenW(p) + 1)
                r.uiLanguages.append(fromWide(p, lstrlenW(p)));
        }
    }
    return r;
}

} // namespace QtPrivate
