// MIT License - see LICENSE
#pragma once

#include <QtCore/qnamespace.h>
#include <QtCore/qpoint.h>
#include <QtCore/qrect.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtGui/qcolor.h>

class QPlatformBackingStore;
class QPlatformInputContext;

// How OpenGL reaches the window system of a platform through EGL.
struct QEglNativePlatform {
    unsigned platform = 0;       // an EGL_PLATFORM_* value; 0 if the platform has no OpenGL
    void *display = nullptr;     // the native display for eglGetPlatformDisplay()
    int screen = -1;             // the screen attribute of the X11 and XCB platforms, or -1
    bool windowSurfaces = false; // windows get EGL window surfaces; otherwise each renders into a framebuffer object
    unsigned visualId = 0;       // the native visual of the windows, which the EGL config must match; 0 for any
};
class QImage;
class QPlatformClipboard;
class QPlatformWindow;
class QPalette;
class QWindow;

// The types of vkGetInstanceProcAddr without the Vulkan headers, which this header does not include: a platform casts
// the pointer back to PFN_vkGetInstanceProcAddr before calling it.
using QVulkanVoidFunction = void (*)();
using QVulkanGetInstanceProcAddr = QVulkanVoidFunction (*)(void *instance, const char *name);

// What QFileDialog asks the file chooser of a platform for.
struct QPlatformFileDialogOptions {
    enum Mode { OpenFile, OpenFiles, SaveFile, Directory };
    Mode mode = OpenFile;
    QString title;
    QString acceptLabel;        // empty for the platform's own
    QStringList nameFilters;    // such as "Images (*.png *.jpg)"; never empty
    QString selectedNameFilter; // one of nameFilters
    QString directory;          // the absolute directory to start in
    QString fileName;           // the name to suggest when saving
    QWindow *parent = nullptr;  // the window that the chooser belongs to, or null
};

// What the user chose in the file chooser of a platform.
struct QPlatformFileDialogResult {
    bool accepted = false;
    QStringList files;          // local paths, or content: URIs on Android
    QString selectedNameFilter; // one of the options' nameFilters, or empty if the platform does not say
};

// The colors of a high contrast theme, as Windows names them (COLOR_WINDOW and so on): every program that is drawn in
// such a theme uses these and no others. Invalid (a default constructed QColor) where the platform has none.
struct QHighContrastColors {
    QColor window, text, disabledText; // the surface, the text on it and the text of what is disabled
    QColor hotlight;                   // links, and what the pointer is over
    QColor highlight, highlightedText; // a selection, and the text on it
    QColor buttonFace, buttonText;     // controls, and the text on them
    bool isValid() const { return window.isValid() && text.isValid() && highlight.isValid(); }
};

// Entry point of a platform plugin ("offscreen", "xcb"). QGuiApplication creates one and asks it
// for the pieces of the window system.
class QPlatformIntegration {
public:
    virtual ~QPlatformIntegration();

    // Called once the application object is ready. Platforms announce their screens here with
    // QWindowSystemInterface::handleScreenAdded().
    virtual void initialize() {}
    virtual QPlatformWindow *createPlatformWindow(QWindow *window) const = 0;
    virtual QPlatformBackingStore *createPlatformBackingStore(QWindow *window) const = 0;
    // The color scheme of the desktop when the application starts. Later changes go through
    // QWindowSystemInterface::handleColorSchemeChange().
    virtual Qt::ColorScheme colorScheme() const { return Qt::ColorScheme::Unknown; }
    // The accent color the user chose for the desktop, which styles highlight with. Invalid if there is none.
    // Changes to it and to the settings below go through QWindowSystemInterface::handleDesktopSettingsChange().
    virtual QColor accentColor() const { return QColor(); }
    // The font of the desktop's interface, as GTK describes one ("Ubuntu Sans 11"). Empty if there is none.
    virtual QString interfaceFont() const { return QString(); }
    // The name of the desktop's icon theme. Empty if there is none.
    virtual QString iconThemeName() const { return QString(); }
    // Whether the user asks for more contrast or less motion, and whether the desktop animates.
    virtual bool highContrast() const { return false; }
    // The colors of the theme while highContrast() is true; invalid if the platform does not say.
    virtual QHighContrastColors highContrastColors() const { return {}; }
    virtual bool reducedMotion() const { return false; }
    virtual bool animationsEnabled() const { return true; }
    // How much larger than usual the user asked text to be (1 is the usual size, 1.5 is 150 percent), which a style
    // with a type ramp applies to it. Windows' "Text size" setting; 1 where the platform has none.
    virtual qreal textScaleFactor() const { return 1.0; }
    // Whether the user allows translucent surfaces that show what is behind them (Windows' "Transparency effects").
    virtual bool transparencyEnabled() const { return true; }
    // Where the mouse cursor is on the desktop. The default is where the last mouse event or the last
    // setCursorPosition() put it.
    virtual QPoint cursorPosition() const;
    // Whether the windows of the platform follow QPlatformWindow::setSizeLimits(): the least size of a window is that of
    // its layout, which is not worth working out where nothing reads it.
    virtual bool usesSizeLimits() const { return false; }
    // Moves the mouse cursor. The default only remembers the position.
    virtual void setCursorPosition(const QPoint &pos);
    // How OpenGL contexts reach the window system. The default has no OpenGL.
    virtual QEglNativePlatform eglPlatform() const { return {}; }
    // Called on the thread of the application object after OpenGL used the connection to the window system, as a
    // swap of buffers does. The EGL library can read events from the connection into the platform's own queue,
    // where no socket notifier sees them; the platform makes sure that they are handled.
    virtual void checkQueuedEvents() {}
    // Called after eglSwapBuffers() on the EGL window surface of `window`, on the thread that swapped: eglfs puts
    // the new buffer on the screen here.
    virtual void windowSurfaceSwapped(QWindow *window) { (void)window; }
    // Whether the platform shows the frames of OpenGL windows that have no EGL window surface and render into a
    // framebuffer object (see QEglNativePlatform::windowSurfaces). QOpenGLContext::swapBuffers() then reads each frame
    // back and passes it to presentOpenGLFrame(), on the thread of the context. The default does neither, so a
    // platform that only keeps frames for tests (offscreen) pays nothing.
    virtual bool showsOpenGLFrames() const { return false; }
    // `frame` is the latest frame of `window`, ARGB32 premultiplied, with the device pixel ratio of the window.
    virtual void presentOpenGLFrame(QWindow *window, const QImage &frame) {
        (void)window;
        (void)frame;
    }
    // Whether the platform composes the frames of OpenGL windows on the GPU: each window renders into a framebuffer
    // object with a texture, which QOpenGLContext::swapBuffers() passes to presentOpenGLTexture(). The default does
    // not, and the frames are read back for presentOpenGLFrame() if showsOpenGLFrames() says so.
    virtual bool composesOpenGLTextures() const { return false; }
    // The EGL context that a new OpenGL context shares its objects with when it was given no share context of its
    // own: that of a platform that composes textures, so that it can draw them. Null by default.
    virtual void *openGLShareContext() const { return nullptr; }
    // `texture` (GL_TEXTURE_2D, RGBA, its first row at the bottom, `size` pixels) holds the latest frame of `window`,
    // finished with glFlush(); the window's context is current on the calling thread, and is made current again when
    // this returns. A texture of 0 says that the window's frame is gone (its context let go of it). Returns false if
    // the platform cannot show the frame now; it is then read back for presentOpenGLFrame(), if showsOpenGLFrames().
    virtual bool presentOpenGLTexture(QWindow *window, unsigned texture, const QSize &size) {
        (void)window;
        (void)texture;
        (void)size;
        return false;
    }
    // The clipboard of the platform: by default one that keeps the data in the process.
    virtual QPlatformClipboard *clipboard() const;
    // The input method that QInputMethod forwards to. The default is the one that QT_IM_MODULE names, made the first
    // time it is asked for (see QtPrivate::createPlatformInputContext()); null if there is none.
    virtual QPlatformInputContext *inputContext() const;
    // Whether the platform has an input panel (an on-screen keyboard), and shows or hides it. A widget that takes
    // text input asks for it when it gets the focus, and the panel goes away when the focus moves elsewhere. The
    // default is the panel of inputContext(), if it has one.
    virtual bool hasInputPanel() const;
    virtual void setInputPanelVisible(bool visible);
    // What the widget with the focus says it takes (digits, an e-mail address, a password), so that the panel can
    // show the keys for it. Told before the panel is shown, and again when it changes.
    virtual void setInputMethodHints(Qt::InputMethodHints hints);
    // The widest that the platform lets a dialog be, in logical pixels, for one that makes its dialogs fit a small
    // screen; 0 for a platform that leaves them as they are.
    virtual int maximumDialogWidth() const { return 0; }
    // Whether the platform shows the title of a dialog, as a title bar does. Where it does not, a style may draw the
    // title inside the dialog.
    virtual bool showsDialogTitles() const { return true; }
    // For a panel that covers part of the screen: how short the contents of `window` can be, and where in it, in its
    // coordinates, the item is that takes the text (null when none has the focus). Told when the focus moves, before
    // the panel is shown, and again when the window is resized.
    virtual void setInputItem(QWindow *window, int minimumHeight, const QRect &item);
    // The instance extension that Vulkan surfaces of the platform's windows need ("VK_KHR_xcb_surface"); null when the
    // platform cannot present with Vulkan.
    virtual const char *vulkanSurfaceExtension() const { return nullptr; }
    // Creates the VkSurfaceKHR of `window` in `instance` (a VkInstance) with the functions that `getInstanceProcAddr`
    // resolves, and stores it in the platform window, which destroys it as it goes away. Returns the handle as an
    // integer (see QtPrivate::Vulkan::handleFromU64()), or 0 when the platform cannot make one.
    virtual quint64 createVulkanSurface(QWindow *window, void *instance,
                                        QVulkanGetInstanceProcAddr getInstanceProcAddr) const;
    // Shows the file chooser of the platform for `options` and waits for the user, running the events of the
    // application meanwhile. Returns false, having shown nothing, when the platform has no file chooser it can show
    // now; QFileDialog then shows its own. The default has none.
    virtual bool runFileDialog(const QPlatformFileDialogOptions &options, QPlatformFileDialogResult *result) {
        (void)options;
        (void)result;
        return false;
    }
};

namespace QtPrivate {

// The accentColor() of the platform in use; invalid without an application.
QColor platformAccentColor();
// The same of highContrast(), reducedMotion() and animationsEnabled(), for the styles.
bool platformHighContrast();
// highContrastColors() of the platform in use; invalid without an application.
QHighContrastColors platformHighContrastColors();
bool platformReducedMotion();
bool platformAnimationsEnabled();
// textScaleFactor() of the platform in use; 1 without an application.
qreal platformTextScaleFactor();
// transparencyEnabled() of the platform in use; true without an application.
bool platformTransparencyEnabled();
// Calls `handler` after the application took changed desktop settings, saying whether its font changed. Nt Widgets
// installs one, which tells the widgets; null removes it.
using DesktopSettingsHandler = void (*)(bool fontChanged);
void setDesktopSettingsHandler(DesktopSettingsHandler handler);
// QGuiApplication::palette() and setPalette() ask these when set: Nt Widgets installs QApplication's, so that both
// classes give the same palette; null removes them.
using PaletteGetter = QPalette (*)();
using PaletteSetter = void (*)(const QPalette &palette);
void setApplicationPaletteHandlers(PaletteGetter getter, PaletteSetter setter);
// `text` as it reads: without the '&' that marks a mnemonic, and with "&&" as one '&'.
QString withoutMnemonics(const QString &text);

// The patterns of a name filter such as "Images (*.png *.jpg)", or "*" for one without any.
QStringList nameFilterPatterns(const QString &filter);
// The MIME types of the patterns of a name filter, for a file chooser that filters by type: {"*/*"} when a pattern
// matches any file or has no MIME type, so that no file the filter allows is hidden.
QStringList nameFilterMimeTypes(const QString &filter);

// Names of the platforms built into this library.
QStringList availablePlatforms();
// Creates the platform called `name`; returns null if there is none or it cannot start (it
// prints why). `options` is what followed the name after a colon (`ssd1322:spi=spidev0.0:...`).
QPlatformIntegration *createPlatformIntegration(const QString &name, int &argc, char **argv,
                                                const QString &options = QString());

} // namespace QtPrivate
