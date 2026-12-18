// MIT License - see LICENSE
#pragma once

#include <QtCore/qlocale.h>
#include <QtCore/qnamespace.h>
#include <QtCore/qobject.h>
#include <QtCore/qrect.h>
#include <QtCore/qstringlist.h>
#include <QtGui/qinputmethod.h>

class QEvent;
class QWindow;

// The input method of the platform, which QInputMethod forwards to: an on-screen keyboard, or a composer of the text
// of a script (Korean, Chinese) that typed keys pass through first. QPlatformIntegration::inputContext() returns the
// one that QT_IM_MODULE names; the virtual functions say what an input method does, and the emit functions tell
// QInputMethod what changed.
class QPlatformInputContext {
public:
    enum Capability { HiddenTextCapability = 0x1 };

    QPlatformInputContext();
    virtual ~QPlatformInputContext();
    QPlatformInputContext(const QPlatformInputContext &) = delete;
    QPlatformInputContext &operator=(const QPlatformInputContext &) = delete;

    // Whether the input method works; one that does not is not used.
    virtual bool isValid() const { return false; }
    // Whether it can take text for a field that hides it (a password).
    virtual bool hasCapability(Capability capability) const {
        (void)capability;
        return true;
    }

    // Drops the text being composed, as when the user clicks elsewhere in the field.
    virtual void reset() {}
    // Commits the text being composed, as when the focus leaves the field.
    virtual void commit() {}
    // The focus object says that its `queries` changed (QInputMethod::update()).
    virtual void update(Qt::InputMethodQueries queries) { (void)queries; }
    virtual void invokeAction(QInputMethod::Action action, int cursorPosition);
    // A key event for the window with the focus, before it is delivered; true if the input method took it.
    virtual bool filterEvent(const QEvent *event) {
        (void)event;
        return false;
    }

    // Nt: whether the input method has an input panel (an on-screen keyboard), which widgets ask for.
    virtual bool hasInputPanel() const { return false; }
    // The input panel: where it is, in the coordinates of the screen, and whether it is shown.
    virtual QRectF keyboardRect() const { return QRectF(); }
    virtual bool isAnimating() const { return false; }
    virtual void showInputPanel() {}
    virtual void hideInputPanel() {}
    virtual bool isInputPanelVisible() const { return false; }
    // The language the input method types in, and the direction of its text.
    virtual QLocale locale() const { return QLocale(); }
    virtual Qt::LayoutDirection inputDirection() const { return locale().textDirection(); }

    // The object that takes the text now (QGuiApplication::focusObject()), or null.
    virtual void setFocusObject(QObject *object) { (void)object; }
    // Nt: what the focus object takes, and where it is in its window, for a panel that keeps it in view; as
    // QPlatformIntegration::setInputMethodHints() and setInputItem() say.
    virtual void setInputMethodHints(Qt::InputMethodHints hints) { (void)hints; }
    virtual void setInputItem(QWindow *window, int minimumHeight, const QRect &item);

    // Whether the focus object takes text from an input method (Qt::ImEnabled).
    bool inputMethodAccepted() const;

    void emitKeyboardRectChanged();
    void emitAnimatingChanged();
    void emitInputPanelVisibleChanged();
    void emitLocaleChanged();
    void emitInputDirectionChanged(Qt::LayoutDirection newDirection);
};

#define QPlatformInputContextFactoryInterface_iid "org.qt-project.Qt.QPlatformInputContextFactoryInterface.5.1"

// The root object of a plugin with an input method: its metadata lists the keys it makes ({"Keys": ["name"]}), and
// create() makes the input method for one.
class QPlatformInputContextPlugin : public QObject {
public:
    explicit QPlatformInputContextPlugin(QObject *parent = nullptr);
    ~QPlatformInputContextPlugin() override;

    virtual QPlatformInputContext *create(const QString &key, const QStringList &paramList) = 0;
};

namespace QtPrivate {
// Makes the input method of a module of Nt, with the parameters that followed its key in QT_IM_MODULE.
using PlatformInputContextFactory = QPlatformInputContext *(*)(const QStringList &paramList);
// Makes `create` the maker of the input method `key`: a module of Nt calls it as the program starts, from a file that
// its CMake target keeps in the program, so that linking the module is enough.
void registerPlatformInputContext(const char *key, PlatformInputContextFactory create);
// The input method that `key` names (as QT_IM_MODULE does, with parameters after a colon), from the modules that registered
// one, the plugins that the application imported and then a shared library named after it; null if none makes a valid one.
QPlatformInputContext *createPlatformInputContext(const QString &key);
} // namespace QtPrivate
