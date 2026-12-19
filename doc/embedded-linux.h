// MIT License - see LICENSE
//
// Guide to the embedded Linux platforms of Nt GUI (linuxfb, eglfs, wayland) for the NDoc documentation. This file
// holds only a documentation comment and is not part of the library.

/*!
    \page nt-embedded-linux.html
    \title Nt GUI on Embedded Linux
    \ingroup guides
    \brief Running Nt GUI applications full screen on a device: linuxfb, eglfs and wayland.

    A device with a display and no desktop runs its one application full screen. Qt does this with three
    platforms, and Nt GUI has the same three, under the same names and with the same environment variables, so a
    device set up for Qt runs an Nt application the same way:

    \table
    \header \li Platform \li Draws through \li Use it for
    \row \li \c linuxfb \li The Linux framebuffer (\c /dev/fb0), or DRM dumb buffers \li Software rendering on any
        panel the kernel drives; the simplest setup
    \row \li \c eglfs \li DRM/KMS and EGL on GBM, page flipping \li Devices with a GPU; OpenGL straight to the screen
    \row \li \c wayland \li A Wayland compositor (Weston, cage, a desktop) \li Several applications on one screen,
        or a compositor the device already runs
    \endtable

    Pick one with \c{-platform} or \c QT_QPA_PLATFORM:

    \code
    QT_QPA_PLATFORM=linuxfb ./myapp
    ./myapp -platform eglfs
    QT_QPA_PLATFORM="wayland;linuxfb" ./myapp   # the first one that works
    \endcode

    Without \c{-platform} or \c QT_QPA_PLATFORM, and with neither \c DISPLAY nor \c WAYLAND_DISPLAY set, a
    program on Linux takes the device's display itself: \c eglfs when there is a DRM device
    (\c{/dev/dri/card*}), else \c linuxfb when there is a framebuffer and the console shows text, else
    \c offscreen. \c eglfs without working EGL or GBM still shows the windows through DRM, drawn in memory, so a
    GPU driver is not needed for it to start. Neither takes a display that a display server already shows:
    \c eglfs refuses a DRM device it cannot be master of, and \c linuxfb is only chosen when the console is in
    text mode and readable (\c{/dev/tty0}; name \c linuxfb yourself when the program may not read it).

    None of the three needs a library beyond the C library at build time: the framebuffer, DRM and input devices
    are read with their kernel interfaces, \c libgbm and EGL are loaded when the program starts, and the Wayland
    protocol is spoken directly. They are built on Linux unless \c NT_USE_LINUXFB, \c NT_USE_EGLFS or
    \c NT_USE_WAYLAND_CLIENT is off.

    \section1 linuxfb

    The \c linuxfb platform draws the windows into memory and copies what changed to the framebuffer, converted to
    its pixel format (16, 24 and 32 bits). Windows stay where the application puts them and are composed in the
    order they were raised; a maximized or full-screen window fills the screen. A mouse gets a cursor drawn by the
    platform.

    Options follow the name, separated by colons:

    \code
    ./myapp -platform linuxfb:fb=/dev/fb1:mmsize=154x86
    \endcode

    \table
    \header \li Option \li Meaning \li Default
    \row \li \c fb \li The framebuffer device. A plain file works too, sized for \c size \li \c /dev/fb0
    \row \li \c size \li The screen in pixels, \c{WIDTHxHEIGHT}: a part of the framebuffer, or the size of a file
        \li the framebuffer's
    \row \li \c depth \li The bits per pixel of a file \li 32
    \row \li \c offset \li Where the screen starts in the framebuffer, \c{XxY} \li \c 0x0
    \row \li \c mmsize \li The physical size in millimeters, \c{WIDTHxHEIGHT}, for the DPI \li what the driver says
    \row \li \c tty \li The virtual terminal to put in graphics mode \li the current one
    \row \li \c nographicsmodeswitch \li Leave the terminal in text mode (its cursor may blink over the screen)
        \li off
    \endtable

    With \c QT_QPA_FB_DRM=1, \c linuxfb draws into DRM dumb buffers instead of \c /dev/fb0, for kernels whose
    display driver has no framebuffer emulation. It then takes the output settings of \c eglfs (below).

    \section1 eglfs

    The \c eglfs platform sets the display mode with DRM/KMS and flips whole frames, so nothing tears. As in Qt,
    the first top-level window takes the whole screen. A window
    that fills the screen and draws with OpenGL (QOpenGLWindow, or QWindow with QOpenGLContext) is shown directly:
    its EGL surface is the frame that is scanned out, with no copy. Other windows, and several windows at once,
    are drawn in memory and composed as on \c linuxfb. When the GPU's EGL has no GBM support, OpenGL windows
    render off screen and their frames are read back.

    The DRM device and the outputs come from a JSON file named by \c QT_QPA_EGLFS_KMS_CONFIG, in Qt's format:

    \code
    {
      "device": "/dev/dri/card1",
      "outputs": [
        { "name": "HDMI-A-1", "mode": "1280x720", "physicalWidth": 154, "physicalHeight": 86 },
        { "name": "DSI-1", "mode": "off" }
      ]
    }
    \endcode

    An output's \c mode is \c preferred (the default), \c current (as the console left it), \c off, or
    \c{WIDTHxHEIGHT} with an optional \c{@RATE}. Without the file, the first DRM device with a connected output is
    used, at its preferred mode. The screen is the first output that is connected and not off.

    \section1 Input on linuxfb and eglfs

    Both platforms read the input devices in \c{/dev/input/event*} themselves: keyboards, mice and touch panels
    (multi-touch with slots, and single-touch panels) are found when the program starts and when they are plugged
    in. The user running the program needs read access to them, usually by being in the \c input group. Keys are
    turned into Qt keys and text with a US layout.

    \table
    \header \li Variable \li Meaning
    \row \li \c QT_QPA_EVDEV_KEYBOARD_PARAMETERS \li Keyboard devices and options, as below
    \row \li \c QT_QPA_EVDEV_MOUSE_PARAMETERS \li Mouse devices and options
    \row \li \c QT_QPA_EVDEV_TOUCHSCREEN_PARAMETERS \li Touch devices and options
    \row \li \c QT_QPA_FB_DISABLE_INPUT, \c QT_QPA_EGLFS_DISABLE_INPUT \li Read no input devices at all
    \row \li \c QT_QPA_FB_HIDECURSOR, \c QT_QPA_EGLFS_HIDECURSOR \li Draw no mouse cursor
    \row \li \c QT_QPA_EGLFS_PHYSICAL_WIDTH, \c QT_QPA_EGLFS_PHYSICAL_HEIGHT \li The physical size in millimeters
    \row \li \c QT_QPA_EGLFS_KMS_CONNECTOR_INDEX \li Use only the connector at this index
    \endtable

    The parameters are device paths and options, separated by colons. Naming devices turns autodetection off for
    that kind:

    \code
    QT_QPA_EVDEV_TOUCHSCREEN_PARAMETERS=/dev/input/event2:rotate=90:invertx ./myapp
    \endcode

    \table
    \header \li Option \li Meaning
    \row \li \c grab, \c{grab=1} \li Take the device for this program alone (\c EVIOCGRAB)
    \row \li \c{rotate=90}, \c 180, \c 270 \li Turn touch coordinates with a rotated panel
    \row \li \c invertx, \c inverty \li Mirror touch coordinates
    \row \li \c abs \li Treat a mouse device as absolute (a tablet)
    \endtable

    \section1 wayland

    The \c wayland platform makes each top-level window an \c xdg_toplevel of the compositor, each menu and tool tip
    an \c xdg_popup placed against its parent, and each child window a subsurface. Windows are drawn into shared
    memory. Input comes from the compositor's seat: pointer, wheel (with high-resolution scrolling), keyboard with
    key repeat, and touch. Screens follow the compositor's outputs and their scale.

    The compositor is found as in every Wayland client: \c WAYLAND_DISPLAY names its socket in \c XDG_RUNTIME_DIR
    (\c wayland-0 when unset), or \c WAYLAND_SOCKET hands over an open connection. When \c WAYLAND_DISPLAY is set
    and \c DISPLAY is not, \c wayland is the default platform; \c wayland-egl is another name for it.

    A window gets a title bar only from a compositor that draws decorations (\c xdg-decoration); Nt does not draw
    its own. A frameless window (Qt::FramelessWindowHint) asks for none.

    Nt Wayland Compositor is a compositor written with Nt, so a device can run both sides with Nt, and the tests do.

    \section1 What Is Not There Yet

    \list
    \li Keyboard layouts other than US; the keymap a Wayland compositor sends is not read. A touch screen
        has keys on the screen with \l{Using Nt Virtual Keyboard}{Nt Virtual Keyboard}.
    \li Switching virtual terminals with Ctrl+Alt+F keys while \c linuxfb or \c eglfs runs.
    \li On \c wayland: the clipboard, drag and drop, decorations drawn by the client, fractional scaling, and
        OpenGL without a read back (\c wayland-egl buffers).
    \li On \c eglfs and \c linuxfb: more than one screen; OpenGL windows on \c eglfs that do not fill the screen
        are composed from read back frames.
    \li Hardware cursor planes; the cursor is drawn into the frame.
    \endlist

    \sa {Using Nt GUI}, QGuiApplication, QScreen
*/
