// MIT License - see LICENSE
//
// Guide to Nt Virtual Keyboard for the NDoc documentation. This file holds only a documentation comment and is not
// part of the library.

/*!
    \page nt-virtualkeyboard.html
    \title Using Nt Virtual Keyboard
    \ingroup guides
    \brief An on-screen keyboard for devices with a touch screen and no keys, on embedded Linux and on Zephyr.

    A device with a touch screen and no keyboard needs keys on the screen to type with. Nt Virtual Keyboard is
    that keyboard, for Nt Widgets and for any QWindow that takes text through input method events. It is loaded
    as Qt Virtual Keyboard is, with the input method module \c qtvirtualkeyboard:

    \code
    QT_IM_MODULE=qtvirtualkeyboard ./myapp
    \endcode

    The application needs no change. When a widget that takes text gets the focus, the keys show at the bottom
    of the screen; the keyboard never takes the focus from the window. The window is made shorter so that the
    field stays above the keys, or, when that would make it smaller than its minimum height, moved up so that
    the field shows. It gets its place back when the keys hide: with the hide key, with the enter key in a line
    edit, or when the focus goes to something that takes no text.

    In CMake, link \c Nt::VirtualKeyboard (or \c Qt6::VirtualKeyboard) so that the keyboard is in the program
    when Nt is built as static libraries. A program linked with shared libraries loads \c NtVirtualKeyboard
    itself when \c QT_IM_MODULE names it.

    \code
    find_package(Nt6 REQUIRED COMPONENTS Widgets VirtualKeyboard)
    target_link_libraries(myapp PRIVATE Nt::Widgets Nt::VirtualKeyboard)
    \endcode

    \section1 The Keys

    \list
        \li Letters, with shift for one capital and shift twice for caps lock. A sentence, a field of names
            (Qt::ImhPreferUppercase) and an empty field start with a capital, as in Qt Virtual Keyboard;
            Qt::ImhNoAutoUppercase, and fields for passwords, mail addresses and web addresses, leave it out.
        \li Two pages of numbers and symbols, and a page of digits for Qt::ImhDigitsOnly,
            Qt::ImhFormattedNumbersOnly and Qt::ImhDialableCharactersOnly.
        \li Holding a key down shows its other letters, as é and è on e; the finger moves to one and lets go.
            Holding backspace down repeats it.
        \li \c{@} beside the space bar for Qt::ImhEmailCharactersOnly and \c{/} for Qt::ImhUrlCharactersOnly,
            with Latin letters only.
        \li A key for the next language, when more than one is active, and a key for Latin letters in a
            language with another script.
        \li A strip of word candidates above the keys when an input method offers some.
    \endlist

    Each key reacts to a touch and to a mouse button. A second finger on another key types the first key, so
    that quick typing with two thumbs works.

    \section1 Languages

    \table
    \header \li Locale \li Keys \li Input method
    \row \li \c en_US \li QWERTY \li Letters are typed as they are
    \row \li \c ko_KR \li Dubeolsik (2-set) \li Hangul: the jamo are composed into syllables as they are typed,
        with the syllable being written shown underlined until it is finished
    \row \li \c ar_AR \li Arabic \li Typed from right to left (QInputMethod::inputDirection() is Qt::RightToLeft)
    \row \li \c he_IL \li Hebrew \li Typed from right to left
    \row \li \c el_GR \li Greek \li Letters are typed as they are, with capitals
    \row \li \c ru_RU \li ЙЦУКЕН \li Letters are typed as they are, with capitals
    \endtable

    All of them are active unless \c NT_VIRTUALKEYBOARD_LOCALES names some, separated by commas:

    \code
    NT_VIRTUALKEYBOARD_LOCALES=en_US,ko_KR ./myapp
    \endcode

    The keyboard starts in the language of the system locale when it is active, else in the first one. A
    program changes it with QVirtualKeyboardInputContext::setLocale() and the active ones with
    QVirtualKeyboardInputContext::setActiveLocales(). The glyphs come from the fonts the program has; Noto Sans,
    which Nt embeds on Zephyr, has the Latin, Greek and Cyrillic letters but not the Hangul, Arabic or Hebrew
    ones, which need a font with them (on Zephyr, in \c CONFIG_NT_GUI_FONTS).

    \section1 An Input Method of Your Own

    A program can type differently, for a script that is not there or with word prediction, with a subclass of
    QVirtualKeyboardAbstractInputMethod given to QVirtualKeyboardInputEngine::setInputMethod(). It gets every key
    before the field does, composes text with QVirtualKeyboardInputContext::setPreeditText() and
    QVirtualKeyboardInputContext::commit(), and can offer word candidates through its selection lists, which the
    keyboard shows above the keys and which QVirtualKeyboardSelectionListModel gives to a program's own view.

    \section1 Platforms

    \table
    \header \li Platform \li The keys
    \row \li \c linuxfb, \c eglfs \li At the bottom of the screen, over every window; the window is made shorter
    \row \li \c zephyr \li The same. Nt Virtual Keyboard is built with \c CONFIG_NT_VIRTUALKEYBOARD, and is then
        the input method without \c QT_IM_MODULE being set
    \row \li \c offscreen \li As on \c linuxfb, for tests
    \row \li \c wayland \li In a window of their own, where the compositor places it; the application's window
        is not made shorter
    \row \li \c xcb, Windows, macOS \li In a window of their own, which the window manager may place elsewhere
    \endtable

    On Android and iOS the system's keyboard is used, as before; Nt Virtual Keyboard is for platforms that have
    none.

    \section1 What Is Not There Yet

    \list
        \li The QML types of Qt Virtual Keyboard (\c InputPanel, \c VirtualKeyboardSettings) and its styles.
        \li Handwriting, word prediction and spell checking.
        \li Chinese, Japanese, Thai and the Indic scripts.
        \li Handles to select text, and a keyboard that floats or is split.
    \endlist
*/
