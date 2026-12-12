// MIT License - see LICENSE
#include "validator.h"

#include <QtCore/qhash.h>
#include <QtCore/qmap.h>

#include <algorithm>
#include <utility>

namespace NtLinguistApp {

namespace {

// Whether `text` has an accelerator: a '&' before a character that is not one; "&&" is a literal '&'.
bool hasAccelerator(const QString &text) {
    for (qsizetype i = 0; i + 1 < text.size(); ++i) {
        if (text.at(i) != u'&')
            continue;
        if (text.at(i + 1) == u'&')
            ++i;
        else
            return true;
    }
    return false;
}

enum class Ending { None, Period, Colon, Exclamation, Ellipsis };

// The punctuation `text` ends with, after its trailing whitespace; '?' counts as '!', and the full-width forms as theirs.
Ending ending(const QString &text) {
    qsizetype end = text.size();
    while (end > 0 && text.at(end - 1).isSpace())
        --end;
    if (end == 0)
        return Ending::None;
    const QChar c = text.at(end - 1);
    if (c == QChar(0x2026) || (end >= 3 && QStringView(text).mid(end - 3, 3) == u"..."))
        return Ending::Ellipsis;
    switch (c.unicode()) {
    case u'.':
    case 0x3002: // 。
        return Ending::Period;
    case u':':
    case 0xff1a: // ：
        return Ending::Colon;
    case u'!':
    case u'?':
    case 0xff01: // ！
    case 0xff1f: // ？
        return Ending::Exclamation;
    default:
        return Ending::None;
    }
}

std::pair<QString, QString> surroundingWhitespace(const QString &text) {
    qsizetype start = 0;
    while (start < text.size() && text.at(start).isSpace())
        ++start;
    qsizetype end = text.size();
    while (end > start && text.at(end - 1).isSpace())
        --end;
    return {text.left(start), text.mid(end)};
}

// The numbered place markers of `text` and how often each comes: %1 to %99, %L1 apart from %1; %01 is %1.
QMap<std::pair<bool, int>, int> placeMarkers(const QString &text) {
    QMap<std::pair<bool, int>, int> markers;
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (text.at(i) != u'%')
            continue;
        qsizetype j = i + 1;
        const bool localized = j < text.size() && text.at(j) == u'L';
        if (localized)
            ++j;
        int number = 0;
        int digits = 0;
        while (j < text.size() && digits < 2 && text.at(j).isDigit()) {
            number = number * 10 + text.at(j).digitValue();
            ++digits;
            ++j;
        }
        if (digits == 0)
            continue;
        ++markers[{localized, number}];
        i = j - 1;
    }
    return markers;
}

bool hasNumerusMarker(const QString &text) {
    return text.contains(QLatin1String("%n")) || text.contains(QLatin1String("%Ln"));
}

const char *const kAccelMissing = "Accelerator possibly missing in translation.";
const char *const kAccelSuperfluous = "Accelerator possibly superfluous in translation.";
const char *const kPlaceMarkers = "Translation does not refer to the same place markers as in the source text.";
const char *const kNumerus = "Translation does not contain the necessary %n/%Ln place marker.";
const char *const kPunctuation = "Translation does not end with the same punctuation as the source text.";
const char *const kWhitespace = "Translation does not have same leading and trailing whitespace as the source text.";

} // namespace

QList<bool> singleNumberForms(const QString &language) {
    const QByteArray rules = NtLinguist::numerusRules(language);
    const int forms = NtLinguist::numerusFormCount(language);
    QList<int> counts(forms, 0);
    // The rules look at n, n % 10, n % 100 and the leading group of thousands: up to 10000 shows every pattern.
    for (int n = 0; n <= 10000; ++n) {
        const int form = NtLinguist::numerusForm(rules, n);
        if (form >= 0 && form < forms)
            ++counts[form];
    }
    QList<bool> single;
    for (int c : counts)
        single.append(c == 1);
    return single;
}

QStringList validate(const NtLinguist::Message &message, const Checks &checks, const QList<bool> &singleForms) {
    using Type = NtLinguist::Message::Type;
    if (message.type == Type::Obsolete || message.type == Type::Vanished || message.isTranslationEmpty())
        return {};
    const QString &source = message.sourceText;
    bool accelMissing = false;
    bool accelSuperfluous = false;
    bool markers = false;
    bool numerus = false;
    bool punctuation = false;
    bool whitespace = false;
    const bool sourceAccel = hasAccelerator(source);
    const auto sourceMarkers = placeMarkers(source);
    const Ending sourceEnding = ending(source);
    const auto sourceSpace = surroundingWhitespace(source);
    for (qsizetype form = 0; form < message.translations.size(); ++form) {
        const QString &whole = message.translations.at(form);
        if (whole.isEmpty())
            continue;
        if (message.plural && !hasNumerusMarker(whole) && !(form < singleForms.size() && singleForms.at(form)))
            numerus = true;
        for (const QString &t : whole.split(QChar(NtLinguist::kVariantSeparator))) {
            const bool accel = hasAccelerator(t);
            accelMissing = accelMissing || (sourceAccel && !accel);
            accelSuperfluous = accelSuperfluous || (!sourceAccel && accel);
            markers = markers || placeMarkers(t) != sourceMarkers;
            punctuation = punctuation || ending(t) != sourceEnding;
            whitespace = whitespace || surroundingWhitespace(t) != sourceSpace;
        }
    }
    QStringList warnings;
    if (checks.accelerators && accelMissing)
        warnings.append(QString::fromLatin1(kAccelMissing));
    if (checks.accelerators && accelSuperfluous)
        warnings.append(QString::fromLatin1(kAccelSuperfluous));
    if (checks.placeMarkers && markers)
        warnings.append(QString::fromLatin1(kPlaceMarkers));
    if (checks.placeMarkers && numerus)
        warnings.append(QString::fromLatin1(kNumerus));
    if (checks.endingPunctuation && punctuation)
        warnings.append(QString::fromLatin1(kPunctuation));
    if (checks.surroundingWhitespace && whitespace)
        warnings.append(QString::fromLatin1(kWhitespace));
    return warnings;
}

double similarity(const QString &a, const QString &b) {
    const QString x = a.simplified().toLower();
    const QString y = b.simplified().toLower();
    if (x == y)
        return 1.0;
    const auto pairs = [](const QString &s) {
        QHash<QString, int> counts;
        for (qsizetype i = 0; i + 1 < s.size(); ++i)
            ++counts[s.mid(i, 2)];
        return counts;
    };
    const QHash<QString, int> px = pairs(x);
    const QHash<QString, int> py = pairs(y);
    const qsizetype total = std::max<qsizetype>(0, x.size() - 1) + std::max<qsizetype>(0, y.size() - 1);
    if (total == 0)
        return 0.0;
    int common = 0;
    for (auto it = px.cbegin(); it != px.cend(); ++it)
        common += std::min(it.value(), py.value(it.key()));
    return 2.0 * common / static_cast<double>(total);
}

} // namespace NtLinguistApp
