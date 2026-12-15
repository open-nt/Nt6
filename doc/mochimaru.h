// MIT License - see LICENSE
//
// Page about the Mochimaru no Daibouken example for the NDoc documentation. This file holds only a documentation
// comment and is not part of the library.

/*!
    \page example-mochimaru.html
    \title Mochimaru no Daibouken
    \ingroup examples
    \brief A platform game with gamepad controls and an FM soundtrack, drawn in an OpenGL window.

    \image examples/mochimaru.png Mochimaru no Daibouken: the bunny in 1-2 Bamboo Grove, with a pipe and enemies

    \c platformer/ is a small platform game. The controls come from Nt Gamepad, with the keyboard as a
    fallback, and the sound effects and soundtrack are played by the FM synthesizer of
    \l{nt-fm.html}{Nt FM}, drawn into an OpenGL window. Run \c{build/mochimaru}, or
    \c{build/mochimaru song.mid} to play with your own MIDI soundtrack (several files, or a directory of them,
    work too); \c{mochimaru --export-song tune.mid} writes the built-in tune as a starting point. The pixel art
    is text, in \c{platformer/sprites.h}, and \c sprite_sheet draws all of it on one sheet for review.

    \table
    \header \li Action \li Gamepad \li Keyboard
    \row \li Move \li D-pad or left stick \li Arrows or WASD
    \row \li Jump \li A \li Space, Z or Up
    \row \li Run \li X or B \li X or Shift
    \row \li Pause / start \li Start \li Esc or Enter
    \row \li Music on/off \li Select \li M
    \row \li Next song \li Y \li N
    \row \li Fullscreen \li \li Alt+Enter or F11
    \endtable

    \sa {Nt Examples}, {Using Nt FM}, {Using Nt OpenGL}, QGamepad
*/
