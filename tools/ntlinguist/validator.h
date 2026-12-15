// MIT License - see LICENSE
//
// The validations of ntlinguist, as Qt Linguist makes them: accelerators, surrounding whitespace, ending punctuation
// and place markers, with Qt Linguist's warnings, in its order; and the likeness of source texts, for guesses.
#pragma once

#include "translator.h"

#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>

namespace NtLinguistApp {

struct Checks {
    bool accelerators = true;
    bool surroundingWhitespace = true;
    bool endingPunctuation = true;
    bool placeMarkers = true;
    bool phraseMatches = true; // made with the phrase books (PhraseIndex::warning()), after the others
};

// For each plural form of `language`, whether exactly one count takes it (as n == 1 takes the German singular): such a
// form may leave out %n.
QList<bool> singleNumberForms(const QString &language);

// The warnings for the translation of `message`: none for a message without a translation, an obsolete or vanished one.
// Each non-empty plural form is checked; `singleForms` is singleNumberForms() of the file's language.
QStringList validate(const NtLinguist::Message &message, const Checks &checks, const QList<bool> &singleForms);

// How alike two source texts are, from 0 to 1: the Dice coefficient of their pairs of letters, ignoring case and
// runs of whitespace. Guesses are the translations whose source texts reach kGuessThreshold.
double similarity(const QString &a, const QString &b);
constexpr double kGuessThreshold = 0.3;

} // namespace NtLinguistApp
