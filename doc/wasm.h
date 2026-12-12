// MIT License - see LICENSE
//
// Page about the WebAssembly port for the NDoc documentation. This file holds only a
// documentation comment and is not part of the library.

/*!
    \page nt-wasm.html
    \title Nt on the Web
    \ingroup platforms
    \brief Building Qt 6 GUI applications for the browser with Emscripten.

    Nt Core and Nt GUI build with Emscripten into WebAssembly. Nt GUI then has a \c wasm platform, which is the only
    one in such a build: one HTML canvas is the screen, the windows of the program are drawn into it by the raster
    paint engine, and the mouse, touch, wheel and keyboard events of the canvas become Qt events.

    The port is at its first stage. Network, Widgets and the other libraries are not built for the web yet, and the
    continuous integration builds the tests in \c tests/wasm and runs the Core test with Node.

    \section1 The event loop

    A program keeps its usual \c main(): \c{app.exec()}, QEventLoop::exec() and QDialog::exec() work unchanged.
    Nt is linked with Asyncify (\c{-s ASYNCIFY}): when the event loop has nothing to do it sleeps with
    \c emscripten_sleep(), which returns control to the browser, at most every 8 ms, so that the page stays live and
    its events arrive. Asyncify makes the code larger and a little slower; that is the price of keeping \c main().

    \section1 Building

    With the Emscripten SDK active:

    \code
    emcmake cmake -S Nt -B build-wasm
    cmake --build build-wasm
    \endcode

    Only \c NtCore and \c NtGui are built; the tests of Nt are off. An application adds Nt with
    \c add_subdirectory() and links \c Qt6::Gui; Nt's link options (Asyncify, memory growth, FreeType and the fonts)
    come with it. Give the executable the suffix \c .html, or write a page of its own with \c{--shell-file}:

    \code
    add_subdirectory(Nt nt)
    add_executable(hello main.cpp)
    target_link_libraries(hello PRIVATE Qt6::Gui)
    set_target_properties(hello PROPERTIES SUFFIX ".html")
    \endcode

    Serve the directory over HTTP (\c{python3 -m http.server}) and open the page; browsers do not load WebAssembly
    from \c file:// pages.

    \section1 The canvas

    The screen is \c Module.canvas when the page sets it before the script loads, and otherwise a canvas that Nt
    adds to cover the page. Its CSS size is the size of the screen, and the device pixel ratio of the browser is the
    screen's, so text and drawings are sharp on high density displays. When the browser window is resized the
    screen follows, and maximized and full-screen windows with it.

    Windows have no frames. A top-level window that is shown without a position is centred; clicking a window
    raises and activates it. The title of the active window is the title of the page, and the cursor of the window
    under the mouse is the canvas's CSS cursor. The keys of the browser itself (reload, full screen, zoom, the
    developer tools and the tab and window shortcuts) are left to the browser. The color scheme and reduced motion
    follow the browser's \c prefers-color-scheme and \c prefers-reduced-motion.

    \section1 Fonts

    The browser's fonts are not available to WebAssembly, so Nt GUI embeds Noto Sans, Noto Sans Bold and Noto Sans
    Mono (SIL Open Font License 1.1, in \c third_party/noto-sans) in the program at \c /fonts, and draws them with
    the FreeType port of Emscripten. They are the sans serif, serif and monospace families. A program that needs
    other fonts embeds them with \c{--embed-file} and adds them with QFontDatabase::addApplicationFont().

    \section1 Files

    Files live in the memory file system of Emscripten and go when the page is closed.
*/
