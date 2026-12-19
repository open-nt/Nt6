// MIT License - see LICENSE
#include "qvirtualkeyboardlayouts_p.h"

#include <QtCore/qhash.h>
#include <QtCore/qregularexpression.h>
#include <QtCore/qtenvironmentvariables.h>

#include <algorithm>

namespace QtVirtualKeyboardPrivate {

using InputMode = QVirtualKeyboardInputEngine::InputMode;

namespace {

Key special(KeyKind kind, double width, const QString &label = QString()) {
    Key key;
    key.kind = kind;
    key.width = width;
    key.label = label;
    return key;
}

Key gap(double width) { return special(KeyKind::Gap, width); }

Key character(const QString &text, double width = 1) {
    Key key;
    key.text = text;
    key.width = width;
    return key;
}

// What holding down the key of `c` offers, in `mode`.
QStringList alternativesOf(QChar c, InputMode mode, bool arabicDigits) {
    static const QHash<char16_t, QString> latin = {
        {u'a', QStringLiteral("àáâäãåāæ")}, {u'c', QStringLiteral("çćč")},  {u'd', QStringLiteral("ðď")},
        {u'e', QStringLiteral("èéêëēęě")},  {u'g', QStringLiteral("ğ")},    {u'i', QStringLiteral("ìíîïīı")},
        {u'l', QStringLiteral("łľ")},       {u'n', QStringLiteral("ñńň")},  {u'o', QStringLiteral("òóôöõøōœ")},
        {u'r', QStringLiteral("řŕ")},       {u's', QStringLiteral("ßśšş")}, {u't', QStringLiteral("ťþ")},
        {u'u', QStringLiteral("ùúûüūůű")},  {u'y', QStringLiteral("ýÿ")},   {u'z', QStringLiteral("žźż")},
        {u'-', QStringLiteral("–—_")},      {u'.', QStringLiteral("…")},    {u'$', QStringLiteral("€£¥¢")},
        {u'?', QStringLiteral("¿")},        {u'!', QStringLiteral("¡")},    {u'"', QStringLiteral("“”„«»")},
        {u'\'', QStringLiteral("‘’‚‹›")},   {u'0', QStringLiteral("°")},    {u'%', QStringLiteral("‰")},
        {u'*', QStringLiteral("★†")},       {u'&', QStringLiteral("§")},    {u'+', QStringLiteral("±")},
    };
    static const QHash<char16_t, QString> greek = {
        {u'α', QStringLiteral("ά")},   {u'ε', QStringLiteral("έ")}, {u'η', QStringLiteral("ή")},
        {u'ι', QStringLiteral("ίϊΐ")}, {u'ο', QStringLiteral("ό")}, {u'υ', QStringLiteral("ύϋΰ")},
        {u'ω', QStringLiteral("ώ")},
    };
    static const QHash<char16_t, QString> cyrillic = {
        {u'е', QStringLiteral("ё")},
        {u'ь', QStringLiteral("ъ")},
        {u'и', QStringLiteral("і")},
        {u'г', QStringLiteral("ґ")},
    };
    QStringList out;
    if (mode == InputMode::Arabic) {
        static const QHash<char16_t, QStringList> arabic = {
            {u'ا', {QStringLiteral("أ"), QStringLiteral("إ"), QStringLiteral("آ"), QStringLiteral("ٱ")}},
            {u'ي', {QStringLiteral("ئ"), QStringLiteral("ى")}},
            {u'و', {QStringLiteral("ؤ")}},
            {u'ه', {QStringLiteral("ة")}},
            {u'ل', {QStringLiteral("لا"), QStringLiteral("لأ"), QStringLiteral("لإ"), QStringLiteral("لآ")}},
            {u'ك', {QStringLiteral("گ")}},
            {u'ب', {QStringLiteral("پ")}},
            {u'ج', {QStringLiteral("چ")}},
            {u'ز', {QStringLiteral("ژ")}},
            {u'ف', {QStringLiteral("ڤ")}},
        };
        out = arabic.value(c.unicode());
    } else {
        const QHash<char16_t, QString> &table = mode == InputMode::Greek      ? greek
                                                : mode == InputMode::Cyrillic ? cyrillic
                                                                              : latin;
        for (QChar alternative : table.value(c.unicode()))
            out.append(QString(alternative));
    }
    if (arabicDigits && c >= u'0' && c <= u'9')
        out.prepend(QString(QChar(u'٠' + (c.unicode() - u'0'))));
    return out;
}

// A key for each character of `text`; `shifted` has what each types with shift, or is empty for the capitals.
QList<Key> keys(const QString &text, InputMode mode, const QString &shifted = QString(), bool arabicDigits = false) {
    QList<Key> row;
    for (qsizetype i = 0; i < text.size(); ++i) {
        Key key = character(QString(text.at(i)));
        if (!shifted.isEmpty())
            key.shifted = QString(shifted.at(i));
        key.alternatives = alternativesOf(text.at(i), mode, arabicDigits);
        row.append(key);
    }
    return row;
}

double widthOf(const QList<Key> &row) {
    double width = 0;
    for (const Key &key : row)
        width += key.width;
    return width;
}

// The bottom row of the letters and of the symbols, as wide as `units`.
QList<Key> bottomRow(Page page, const Language &language, InputMode mode, Qt::InputMethodHints hints, bool languageKey,
                     double units) {
    QList<Key> row;
    const bool letters = page == Page::Letters;
    row.append(letters ? special(KeyKind::Symbols, 1.5, QStringLiteral("?123"))
                       : special(KeyKind::Letters, 1.5, QStringLiteral("ABC")));
    if (languageKey)
        row.append(special(KeyKind::Language, 1));
    const bool latinOnly = hints & (Qt::ImhLatinOnly | Qt::ImhEmailCharactersOnly | Qt::ImhUrlCharactersOnly);
    if (letters && language.script != InputMode::Latin && !latinOnly)
        row.append(special(KeyKind::Mode, 1, mode == InputMode::Latin ? language.modeLabel : QStringLiteral("ABC")));
    QString comma = QStringLiteral(",");
    if (hints & Qt::ImhEmailCharactersOnly)
        comma = QStringLiteral("@");
    else if (hints & Qt::ImhUrlCharactersOnly)
        comma = QStringLiteral("/");
    else if (mode == InputMode::Arabic)
        comma = QStringLiteral("،");
    row.append(character(comma));
    Key space = special(KeyKind::Space, 1, letters ? language.nativeName : QString());
    space.text = QStringLiteral(" ");
    const int at = static_cast<int>(row.size());
    row.append(character(QStringLiteral(".")));
    row.last().alternatives = alternativesOf(u'.', InputMode::Latin, false);
    row.append(special(KeyKind::Enter, 1.5));
    row.append(special(KeyKind::Hide, 1));
    space.width = std::max(2.0, units - widthOf(row));
    row.insert(at, space);
    return row;
}

QList<Key> withBackspace(QList<Key> row, double width) {
    row.append(special(KeyKind::Backspace, width));
    return row;
}

} // namespace

double Layout::units() const {
    double widest = 0;
    for (const QList<Key> &row : rows)
        widest = std::max(widest, widthOf(row));
    return widest;
}

const QList<Language> &languages() {
    static const QList<Language> list = {
        {QStringLiteral("en_US"), QStringLiteral("English"), QStringLiteral("ABC"), InputMode::Latin},
        {QStringLiteral("ar_AR"), QStringLiteral("العربية"), QStringLiteral("أبج"), InputMode::Arabic},
        {QStringLiteral("el_GR"), QStringLiteral("Ελληνικά"), QStringLiteral("ΑΒΓ"), InputMode::Greek},
        {QStringLiteral("he_IL"), QStringLiteral("עברית"), QStringLiteral("אבג"), InputMode::Hebrew},
        {QStringLiteral("ko_KR"), QStringLiteral("한국어"), QStringLiteral("한"), InputMode::Hangul},
        {QStringLiteral("ru_RU"), QStringLiteral("Русский"), QStringLiteral("АБВ"), InputMode::Cyrillic},
    };
    return list;
}

const Language &language(const QString &name) {
    const QList<Language> &list = languages();
    const QString wanted = QString(name).replace(QLatin1Char('-'), QLatin1Char('_'));
    for (const Language &each : list) {
        if (each.name.compare(wanted, Qt::CaseInsensitive) == 0)
            return each;
    }
    const QString code = wanted.section(QLatin1Char('_'), 0, 0);
    for (const Language &each : list) {
        if (each.name.section(QLatin1Char('_'), 0, 0).compare(code, Qt::CaseInsensitive) == 0)
            return each;
    }
    return list.first();
}

QStringList activeLanguagesFromEnvironment() {
    QStringList active;
    const QString wanted = qEnvironmentVariable("NT_VIRTUALKEYBOARD_LOCALES");
    for (QString name : wanted.split(QRegularExpression(QStringLiteral("[,;:\\s]+")), Qt::SkipEmptyParts)) {
        name.replace(QLatin1Char('-'), QLatin1Char('_'));
        const QString code = name.section(QLatin1Char('_'), 0, 0);
        const Language &found = language(name);
        // language() falls back to English: only a name of English is English.
        if (found.name.section(QLatin1Char('_'), 0, 0).compare(code, Qt::CaseInsensitive) == 0 &&
            !active.contains(found.name))
            active.append(found.name);
    }
    if (active.isEmpty()) {
        for (const Language &each : languages())
            active.append(each.name);
    }
    return active;
}

Page pageForHints(Qt::InputMethodHints hints) {
    if (hints & Qt::ImhDialableCharactersOnly)
        return Page::Dial;
    if (hints & (Qt::ImhDigitsOnly | Qt::ImhFormattedNumbersOnly))
        return Page::Digits;
    if (hints & Qt::ImhPreferNumbers)
        return Page::Symbols;
    return Page::Letters;
}

Layout layout(Page page, InputMode mode, const QString &languageName, Qt::InputMethodHints hints, bool languageKey) {
    const Language &lang = language(languageName);
    const bool arabicDigits = lang.script == InputMode::Arabic;
    Layout out;
    switch (page) {
    case Page::Digits: {
        const bool formatted = hints & Qt::ImhFormattedNumbersOnly;
        out.rows = {
            withBackspace(keys(QStringLiteral("123"), InputMode::Numeric), 1),
            keys(QStringLiteral("456"), InputMode::Numeric) +
                QList<Key>{formatted ? character(QStringLiteral("-")) : gap(1)},
            keys(QStringLiteral("789"), InputMode::Numeric) + QList<Key>{special(KeyKind::Enter, 1)},
            QList<Key>{formatted ? character(QStringLiteral(".")) : gap(1), character(QStringLiteral("0")),
                       formatted ? character(QStringLiteral(",")) : gap(1), special(KeyKind::Hide, 1)},
        };
        return out;
    }
    case Page::Dial:
        out.rows = {
            withBackspace(keys(QStringLiteral("123"), InputMode::Dialable), 1),
            keys(QStringLiteral("456+"), InputMode::Dialable),
            keys(QStringLiteral("789"), InputMode::Dialable) + QList<Key>{special(KeyKind::Enter, 1)},
            keys(QStringLiteral("*0#"), InputMode::Dialable) + QList<Key>{special(KeyKind::Hide, 1)},
        };
        return out;
    case Page::Symbols:
        out.rows = {
            keys(QStringLiteral("1234567890"), InputMode::Latin, QString(), arabicDigits),
            keys(QStringLiteral("@#$%&-+()/"), InputMode::Latin),
            withBackspace(QList<Key>{special(KeyKind::MoreSymbols, 1.5, QStringLiteral("1/2"))} +
                              keys(QStringLiteral("*\"':;!?"), InputMode::Latin),
                          1.5),
        };
        break;
    case Page::MoreSymbols:
        out.rows = {
            keys(QStringLiteral("~`|•√π÷×¶∆"), InputMode::Latin),
            keys(QStringLiteral("£€¥^°={}\\_"), InputMode::Latin),
            withBackspace(QList<Key>{special(KeyKind::Symbols, 1.5, QStringLiteral("2/2"))} +
                              keys(QStringLiteral("©®™[]<>"), InputMode::Latin),
                          1.5),
        };
        break;
    case Page::Letters:
        out.cased = true;
        switch (mode) {
        case InputMode::Hangul:
            out.rows = {
                keys(QStringLiteral("ㅂㅈㄷㄱㅅㅛㅕㅑㅐㅔ"), mode, QStringLiteral("ㅃㅉㄸㄲㅆㅛㅕㅑㅒㅖ")),
                QList<Key>{gap(0.5)} + keys(QStringLiteral("ㅁㄴㅇㄹㅎㅗㅓㅏㅣ"), mode) + QList<Key>{gap(0.5)},
                withBackspace(QList<Key>{special(KeyKind::Shift, 1.5)} + keys(QStringLiteral("ㅋㅌㅊㅍㅠㅜㅡ"), mode),
                              1.5),
            };
            break;
        case InputMode::Arabic:
            out.cased = false;
            out.rows = {
                keys(QStringLiteral("ضصثقفغعهخحجد"), mode),
                keys(QStringLiteral("شسيبلاتنمكط"), mode),
                withBackspace(keys(QStringLiteral("ذئءؤرىةوزظ"), mode), 1.5),
            };
            break;
        case InputMode::Hebrew:
            out.cased = false;
            out.rows = {
                keys(QStringLiteral("/'קראטוןםפ"), mode),
                keys(QStringLiteral("שדגכעיחלךף"), mode),
                withBackspace(keys(QStringLiteral("זסבהנמצתץ"), mode), 1.5),
            };
            break;
        case InputMode::Cyrillic:
            out.rows = {
                keys(QStringLiteral("йцукенгшщзх"), mode),
                keys(QStringLiteral("фывапролджэ"), mode),
                withBackspace(QList<Key>{special(KeyKind::Shift, 1.5)} + keys(QStringLiteral("ячсмитьбю"), mode), 1.5),
            };
            break;
        case InputMode::Greek:
            out.rows = {
                QList<Key>{gap(0.5)} + keys(QStringLiteral("ςερτυθιοπ"), mode) + QList<Key>{gap(0.5)},
                QList<Key>{gap(0.5)} + keys(QStringLiteral("ασδφγηξκλ"), mode) + QList<Key>{gap(0.5)},
                withBackspace(QList<Key>{special(KeyKind::Shift, 1.5)} + keys(QStringLiteral("ζχψωβνμ"), mode), 1.5),
            };
            break;
        default:
            out.rows = {
                keys(QStringLiteral("qwertyuiop"), InputMode::Latin),
                QList<Key>{gap(0.5)} + keys(QStringLiteral("asdfghjkl"), InputMode::Latin) + QList<Key>{gap(0.5)},
                withBackspace(
                    QList<Key>{special(KeyKind::Shift, 1.5)} + keys(QStringLiteral("zxcvbnm"), InputMode::Latin), 1.5),
            };
            break;
        }
        break;
    }
    out.rows.append(bottomRow(page, lang, mode, hints, languageKey, out.units()));
    return out;
}

} // namespace QtVirtualKeyboardPrivate
