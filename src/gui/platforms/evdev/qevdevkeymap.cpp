// MIT License - see LICENSE
#include "qevdevkeymap_p.h"

#include <linux/input-event-codes.h>

namespace QtEvdevPrivate {

namespace {

KeyInfo text(int key, char plain, char shifted) {
    return KeyInfo{key, static_cast<char16_t>(plain), static_cast<char16_t>(shifted)};
}

KeyInfo noText(int key) { return KeyInfo{key, 0, 0}; }

// The keys of the keypad with Num Lock on: their digit or sign, and their key with it off.
struct KeypadKey {
    std::uint16_t code;
    int digit; // Qt key with Num Lock on
    char typed;
    int off; // Qt key with Num Lock off
};

constexpr KeypadKey keypad[] = {
    {KEY_KP0, Qt::Key_0, '0', Qt::Key_Insert},    {KEY_KP1, Qt::Key_1, '1', Qt::Key_End},
    {KEY_KP2, Qt::Key_2, '2', Qt::Key_Down},      {KEY_KP3, Qt::Key_3, '3', Qt::Key_PageDown},
    {KEY_KP4, Qt::Key_4, '4', Qt::Key_Left},      {KEY_KP5, Qt::Key_5, '5', Qt::Key_Clear},
    {KEY_KP6, Qt::Key_6, '6', Qt::Key_Right},     {KEY_KP7, Qt::Key_7, '7', Qt::Key_Home},
    {KEY_KP8, Qt::Key_8, '8', Qt::Key_Up},        {KEY_KP9, Qt::Key_9, '9', Qt::Key_PageUp},
    {KEY_KPDOT, Qt::Key_Period, '.', Qt::Key_Delete},
};

} // namespace

KeyInfo keyInfo(std::uint16_t code) {
    static const char letters[] = "qwertyuiopasdfghjklzxcvbnm";
    static const std::uint16_t letterCodes[] = {KEY_Q, KEY_W, KEY_E, KEY_R, KEY_T, KEY_Y, KEY_U, KEY_I, KEY_O,
                                                KEY_P, KEY_A, KEY_S, KEY_D, KEY_F, KEY_G, KEY_H, KEY_J, KEY_K,
                                                KEY_L, KEY_Z, KEY_X, KEY_C, KEY_V, KEY_B, KEY_N, KEY_M};
    for (int i = 0; i < 26; ++i) {
        if (letterCodes[i] == code) {
            const char c = letters[i];
            return text(Qt::Key_A + (c - 'a'), c, static_cast<char>(c - 'a' + 'A'));
        }
    }
    if (code >= KEY_1 && code <= KEY_9) {
        static const char shifted[] = "!@#$%^&*(";
        const int digit = code - KEY_1 + 1;
        return text(Qt::Key_0 + digit, static_cast<char>('0' + digit), shifted[digit - 1]);
    }
    if (code >= KEY_F1 && code <= KEY_F10)
        return noText(Qt::Key_F1 + (code - KEY_F1));
    if (code >= KEY_F13 && code <= KEY_F24)
        return noText(Qt::Key_F13 + (code - KEY_F13));
    switch (code) {
    case KEY_0:
        return text(Qt::Key_0, '0', ')');
    case KEY_MINUS:
        return text(Qt::Key_Minus, '-', '_');
    case KEY_EQUAL:
        return text(Qt::Key_Equal, '=', '+');
    case KEY_LEFTBRACE:
        return text(Qt::Key_BracketLeft, '[', '{');
    case KEY_RIGHTBRACE:
        return text(Qt::Key_BracketRight, ']', '}');
    case KEY_SEMICOLON:
        return text(Qt::Key_Semicolon, ';', ':');
    case KEY_APOSTROPHE:
        return text(Qt::Key_Apostrophe, '\'', '"');
    case KEY_GRAVE:
        return text(Qt::Key_QuoteLeft, '`', '~');
    case KEY_BACKSLASH:
        return text(Qt::Key_Backslash, '\\', '|');
    case KEY_102ND:
        return text(Qt::Key_Less, '<', '>');
    case KEY_COMMA:
        return text(Qt::Key_Comma, ',', '<');
    case KEY_DOT:
        return text(Qt::Key_Period, '.', '>');
    case KEY_SLASH:
        return text(Qt::Key_Slash, '/', '?');
    case KEY_SPACE:
        return text(Qt::Key_Space, ' ', ' ');
    case KEY_ENTER:
        return text(Qt::Key_Return, '\r', '\r');
    case KEY_KPENTER:
        return text(Qt::Key_Enter, '\r', '\r');
    case KEY_TAB:
        return text(Qt::Key_Tab, '\t', '\t');
    case KEY_BACKSPACE:
        return text(Qt::Key_Backspace, '\b', '\b');
    case KEY_ESC:
        return text(Qt::Key_Escape, '\x1b', '\x1b');
    case KEY_DELETE:
        return text(Qt::Key_Delete, '\x7f', '\x7f');
    case KEY_KPASTERISK:
        return text(Qt::Key_Asterisk, '*', '*');
    case KEY_KPMINUS:
        return text(Qt::Key_Minus, '-', '-');
    case KEY_KPPLUS:
        return text(Qt::Key_Plus, '+', '+');
    case KEY_KPSLASH:
        return text(Qt::Key_Slash, '/', '/');
    case KEY_KPEQUAL:
        return text(Qt::Key_Equal, '=', '=');
    case KEY_F11:
        return noText(Qt::Key_F11);
    case KEY_F12:
        return noText(Qt::Key_F12);
    case KEY_LEFTSHIFT:
    case KEY_RIGHTSHIFT:
        return noText(Qt::Key_Shift);
    case KEY_LEFTCTRL:
    case KEY_RIGHTCTRL:
        return noText(Qt::Key_Control);
    case KEY_LEFTALT:
        return noText(Qt::Key_Alt);
    case KEY_RIGHTALT:
        return noText(Qt::Key_AltGr);
    case KEY_LEFTMETA:
    case KEY_RIGHTMETA:
        return noText(Qt::Key_Meta);
    case KEY_CAPSLOCK:
        return noText(Qt::Key_CapsLock);
    case KEY_NUMLOCK:
        return noText(Qt::Key_NumLock);
    case KEY_SCROLLLOCK:
        return noText(Qt::Key_ScrollLock);
    case KEY_COMPOSE:
        return noText(Qt::Key_Menu);
    case KEY_SYSRQ:
        return noText(Qt::Key_Print);
    case KEY_PAUSE:
        return noText(Qt::Key_Pause);
    case KEY_INSERT:
        return noText(Qt::Key_Insert);
    case KEY_HOME:
        return noText(Qt::Key_Home);
    case KEY_END:
        return noText(Qt::Key_End);
    case KEY_PAGEUP:
        return noText(Qt::Key_PageUp);
    case KEY_PAGEDOWN:
        return noText(Qt::Key_PageDown);
    case KEY_UP:
        return noText(Qt::Key_Up);
    case KEY_DOWN:
        return noText(Qt::Key_Down);
    case KEY_LEFT:
        return noText(Qt::Key_Left);
    case KEY_RIGHT:
        return noText(Qt::Key_Right);
    case KEY_MUTE:
        return noText(Qt::Key_VolumeMute);
    case KEY_VOLUMEDOWN:
        return noText(Qt::Key_VolumeDown);
    case KEY_VOLUMEUP:
        return noText(Qt::Key_VolumeUp);
    case KEY_POWER:
        return noText(Qt::Key_PowerOff);
    case KEY_SLEEP:
        return noText(Qt::Key_Sleep);
    case KEY_PLAYPAUSE:
        return noText(Qt::Key_MediaTogglePlayPause);
    case KEY_NEXTSONG:
        return noText(Qt::Key_MediaNext);
    case KEY_PREVIOUSSONG:
        return noText(Qt::Key_MediaPrevious);
    case KEY_STOPCD:
        return noText(Qt::Key_MediaStop);
    case KEY_BACK:
        return noText(Qt::Key_Back);
    case KEY_FORWARD:
        return noText(Qt::Key_Forward);
    case KEY_HELP:
        return noText(Qt::Key_Help);
    case KEY_MENU:
        return noText(Qt::Key_Menu);
    case KEY_BRIGHTNESSDOWN:
        return noText(Qt::Key_MonBrightnessDown);
    case KEY_BRIGHTNESSUP:
        return noText(Qt::Key_MonBrightnessUp);
    default:
        break;
    }
    for (const KeypadKey &k : keypad)
        if (k.code == code)
            return text(k.digit, k.typed, k.typed);
    return {};
}

Qt::KeyboardModifiers KeyboardState::modifiers() const {
    if (m_external)
        return m_externalModifiers;
    Qt::KeyboardModifiers m;
    if (m_shiftLeft || m_shiftRight)
        m |= Qt::ShiftModifier;
    if (m_controlLeft || m_controlRight)
        m |= Qt::ControlModifier;
    if (m_alt)
        m |= Qt::AltModifier;
    if (m_metaLeft || m_metaRight)
        m |= Qt::MetaModifier;
    return m;
}

void KeyboardState::setWaylandModifiers(std::uint32_t depressed, std::uint32_t latched, std::uint32_t locked) {
    const std::uint32_t active = depressed | latched;
    Qt::KeyboardModifiers m;
    if (active & 1u)
        m |= Qt::ShiftModifier;
    if (active & 4u)
        m |= Qt::ControlModifier;
    if (active & 8u)
        m |= Qt::AltModifier;
    if (active & 64u)
        m |= Qt::MetaModifier;
    m_external = true;
    m_externalModifiers = m;
    m_capsLock = (locked & 2u) != 0;
    m_numLock = (locked & 16u) != 0;
}

KeyboardState::Result KeyboardState::key(std::uint16_t code, bool pressed, bool repeat) {
    Result r;
    KeyInfo info = keyInfo(code);
    r.key = info.key;
    // The modifiers before this key changes them: a modifier's press lacks its own, its release has it.
    r.modifiers = modifiers();
    if (!repeat) {
        switch (code) {
        case KEY_LEFTSHIFT:
            m_shiftLeft = pressed;
            break;
        case KEY_RIGHTSHIFT:
            m_shiftRight = pressed;
            break;
        case KEY_LEFTCTRL:
            m_controlLeft = pressed;
            break;
        case KEY_RIGHTCTRL:
            m_controlRight = pressed;
            break;
        case KEY_LEFTALT:
            m_alt = pressed;
            break;
        case KEY_RIGHTALT:
            m_altGr = pressed;
            break;
        case KEY_LEFTMETA:
            m_metaLeft = pressed;
            break;
        case KEY_RIGHTMETA:
            m_metaRight = pressed;
            break;
        case KEY_CAPSLOCK:
            if (pressed && !m_external)
                m_capsLock = !m_capsLock;
            break;
        case KEY_NUMLOCK:
            if (pressed && !m_external)
                m_numLock = !m_numLock;
            break;
        default:
            break;
        }
    }
    // The keypad: digits with Num Lock on, the movement keys with it off.
    for (const KeypadKey &k : keypad) {
        if (k.code == code) {
            r.modifiers |= Qt::KeypadModifier;
            if (!m_numLock) {
                r.key = k.off;
                info.plain = info.shifted = 0;
            }
        }
    }
    if (code == KEY_KPENTER || code == KEY_KPASTERISK || code == KEY_KPMINUS || code == KEY_KPPLUS ||
        code == KEY_KPSLASH || code == KEY_KPEQUAL)
        r.modifiers |= Qt::KeypadModifier;
    if (!pressed || !info.plain)
        return r;
    // Control turns the letters into their control characters, as a terminal does; Alt and Meta type nothing.
    const Qt::KeyboardModifiers held = modifiers();
    if (held & (Qt::AltModifier | Qt::MetaModifier))
        return r;
    const bool shift = held.testFlag(Qt::ShiftModifier);
    const bool letter = info.key >= Qt::Key_A && info.key <= Qt::Key_Z;
    if (held.testFlag(Qt::ControlModifier)) {
        if (letter)
            r.text = QString(QChar(static_cast<char16_t>(info.key - Qt::Key_A + 1)));
        return r;
    }
    const bool upper = letter ? (shift != m_capsLock) : shift;
    r.text = QString(QChar(upper ? info.shifted : info.plain));
    // As in Qt, a shifted digit or punctuation key is the key of what it types: Shift and 1 is Key_Exclam.
    if (!letter && upper && info.shifted >= 0x20 && info.shifted < 0x7f)
        r.key = info.shifted;
    return r;
}

} // namespace QtEvdevPrivate
