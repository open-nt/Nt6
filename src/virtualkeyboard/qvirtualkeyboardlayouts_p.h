// MIT License - see LICENSE
#pragma once

// The keys of the virtual keyboard of Nt Virtual Keyboard, for each language and input mode. Not part of the API.

#include <QtCore/qlist.h>
#include <QtCore/qnamespace.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtVirtualKeyboard/qvirtualkeyboardinputengine.h>

namespace QtVirtualKeyboardPrivate {

enum class KeyKind {
    Character, // types its text
    Space,
    Backspace,
    Enter,
    Shift,
    Symbols,     // to the digits and symbols, from the letters
    Letters,     // back to the letters
    MoreSymbols, // to the other page of symbols
    Language,    // to the next language of the active ones
    Mode,        // between the script of the language and Latin letters
    Hide,
    Left,
    Right,
    Gap // room, with no key
};

struct Key {
    KeyKind kind = KeyKind::Character;
    QString text;             // what it types
    QString shifted;          // what it types with shift; empty if the same as text
    QStringList alternatives; // what holding the key down offers besides its text
    QString label;            // what it shows when it is not text, as the name of the language on space
    double width = 1;         // in the width of a letter key
};

struct Layout {
    QList<QList<Key>> rows;
    bool cased = false; // the shift key gives capitals (or, in Hangul, the double consonants)
    // The widest row, in the width of a letter key.
    double units() const;
};

// What a language types: its script, and the modes that the keyboard has for it.
struct Language {
    QString name;       // as QLocale names it, as "ko_KR"
    QString nativeName; // on the space bar, as "한국어"
    QString modeLabel;  // on the key that goes from Latin letters to the script, as "한"
    QVirtualKeyboardInputEngine::InputMode script = QVirtualKeyboardInputEngine::InputMode::Latin;
};

// The languages that Nt Virtual Keyboard has, English first.
const QList<Language> &languages();
// The language of `name`, as "ar" or "ar_EG", or of English.
const Language &language(const QString &name);
// The languages named in NT_VIRTUALKEYBOARD_LOCALES (as "en_US,ko_KR"), or all of them.
QStringList activeLanguagesFromEnvironment();

enum class Page { Letters, Symbols, MoreSymbols, Digits, Dial };

// The page that the keyboard opens on for the hints of the object with the focus.
Page pageForHints(Qt::InputMethodHints hints);
// The keys of `page`, of the letters of `mode` in `language` when the page is Letters. `languageKey` adds the key
// that goes through the languages.
Layout layout(Page page, QVirtualKeyboardInputEngine::InputMode mode, const QString &language,
              Qt::InputMethodHints hints, bool languageKey);

} // namespace QtVirtualKeyboardPrivate
