// MIT License - see LICENSE
#pragma once

// The keys of a Linux keyboard (the KEY_* codes of <linux/input-event-codes.h>) as Qt keys and the text they type,
// for the platforms that read the keyboard themselves: linuxfb and eglfs from evdev, and wayland, whose compositor
// sends the same codes. The layout is the US one, as in Qt's evdev keyboard without a keymap file.

#include <QtCore/qnamespace.h>
#include <QtCore/qstring.h>

#include <cstdint>

namespace QtEvdevPrivate {

// What one key does: its Qt key, and the text it types without and with Shift (empty for a key that types none).
struct KeyInfo {
    int key = 0;
    char16_t plain = 0;
    char16_t shifted = 0;
};

// The key that `code` is, or a KeyInfo with key 0 for a code that Nt does not know.
KeyInfo keyInfo(std::uint16_t code);

// The state of the modifier keys of one keyboard, which follows its presses and releases.
class KeyboardState {
public:
    // What one press, repeat or release turns into.
    struct Result {
        int key = 0;                                   // the Qt key; 0 if the code is not known
        Qt::KeyboardModifiers modifiers;               // the modifiers with the key, as QKeyEvent has them
        QString text;                                  // what the key types; empty on a release and for keys without text
    };

    // A key went down (`pressed`), repeated (`pressed` and `repeat`) or came up. Updates the modifiers and returns
    // the event for it. For a modifier key, the modifiers of the press do not have the key's own modifier yet and
    // those of the release still have it, as in Qt.
    Result key(std::uint16_t code, bool pressed, bool repeat = false);

    // The modifiers held now.
    Qt::KeyboardModifiers modifiers() const;
    // Sets the modifiers from the bits that a Wayland compositor sends in wl_keyboard.modifiers: Shift (1), Lock (2),
    // Control (4), Mod1 (8, Alt), Mod2 (16, Num Lock) and Mod4 (64, the logo key), as in the usual XKB keymaps.
    void setWaylandModifiers(std::uint32_t depressed, std::uint32_t latched, std::uint32_t locked);
    bool capsLock() const { return m_capsLock; }
    bool numLock() const { return m_numLock; }

private:
    bool m_shiftLeft = false, m_shiftRight = false;
    bool m_controlLeft = false, m_controlRight = false;
    bool m_alt = false, m_altGr = false;
    bool m_metaLeft = false, m_metaRight = false;
    bool m_capsLock = false, m_numLock = false;
    // Modifiers that a Wayland compositor reported, used in place of the keys' own state.
    bool m_external = false;
    Qt::KeyboardModifiers m_externalModifiers;
};

} // namespace QtEvdevPrivate
