// MIT License - see LICENSE
#include "qvirtualkeyboardplatforminputcontext_p.h"

#include "qvirtualkeyboardinputcontext_p.h"
#include "qvirtualkeyboardpanel_p.h"

#include <QtGui/qguiapplication.h>
#include <QtGui/qscreen.h>
#include <QtVirtualKeyboard/qvirtualkeyboardinputcontext.h>
#include <QtVirtualKeyboard/qvirtualkeyboardinputengine.h>

#include <algorithm>

namespace QtVirtualKeyboardPrivate {

namespace {

constexpr int ItemMargin = 8; // between the item and the keys

Qt::LayoutDirection directionOf(QVirtualKeyboardInputEngine::InputMode mode) {
    using Mode = QVirtualKeyboardInputEngine::InputMode;
    return mode == Mode::Arabic || mode == Mode::Hebrew ? Qt::RightToLeft : Qt::LeftToRight;
}

} // namespace

PlatformInputContext::PlatformInputContext() : m_context(std::make_unique<QVirtualKeyboardInputContext>()) {
    QVirtualKeyboardInputContextPrivate::instance = m_context.get();
    QVirtualKeyboardInputEngine *engine = m_context->inputEngine();
    m_direction = directionOf(engine->inputMode());
    QObject::connect(m_context.get(), &QVirtualKeyboardInputContext::localeChanged, m_context.get(),
                     [this] { emitLocaleChanged(); });
    QObject::connect(engine, &QVirtualKeyboardInputEngine::inputModeChanged, m_context.get(), [this, engine] {
        const Qt::LayoutDirection direction = directionOf(engine->inputMode());
        if (direction != m_direction) {
            m_direction = direction;
            emitInputDirectionChanged(direction);
        }
    });
}

PlatformInputContext::~PlatformInputContext() {
    restore();
    m_panel.reset();
    if (QVirtualKeyboardInputContextPrivate::instance == m_context.get())
        QVirtualKeyboardInputContextPrivate::instance = nullptr;
}

bool PlatformInputContext::hasCapability(Capability capability) const { return capability == HiddenTextCapability; }

void PlatformInputContext::reset() { QVirtualKeyboardInputContextPrivate::get(m_context.get())->reset(); }

void PlatformInputContext::commit() { m_context->commit(); }

void PlatformInputContext::update(Qt::InputMethodQueries queries) {
    QVirtualKeyboardInputContextPrivate::get(m_context.get())->update(queries);
}

QRectF PlatformInputContext::keyboardRect() const { return m_panel ? QRectF(m_panel->keyboardRect()) : QRectF(); }

void PlatformInputContext::showInputPanel() {
    if (!inputMethodAccepted())
        return;
    const bool was = isInputPanelVisible();
    if (!m_panel)
        m_panel = std::make_unique<Panel>(m_context.get());
    QScreen *screen = m_window ? m_window->screen() : nullptr;
    if (!was)
        m_panel->resetPage();
    m_panel->open(screen);
    fit();
    if (!was) {
        emitInputPanelVisibleChanged();
        emitKeyboardRectChanged();
    }
}

void PlatformInputContext::hideInputPanel() {
    if (!isInputPanelVisible())
        return;
    m_panel->close();
    restore();
    emitInputPanelVisibleChanged();
    emitKeyboardRectChanged();
}

bool PlatformInputContext::isInputPanelVisible() const { return m_panel && m_panel->isVisible(); }

QLocale PlatformInputContext::locale() const { return QLocale(m_context->locale()); }

Qt::LayoutDirection PlatformInputContext::inputDirection() const { return m_direction; }

void PlatformInputContext::setFocusObject(QObject *object) {
    QVirtualKeyboardInputContextPrivate::get(m_context.get())->setFocusObject(object);
}

void PlatformInputContext::setInputMethodHints(Qt::InputMethodHints hints) {
    (void)hints; // read again from the object with the focus, with the rest of what it says
    update(Qt::ImHints);
}

void PlatformInputContext::setInputItem(QWindow *window, int minimumHeight, const QRect &item) {
    if (m_fitting)
        return; // the window that fit() changed lays itself out again
    if (m_fitted && m_fitted != window)
        restore();
    m_window = window;
    m_minimumHeight = minimumHeight;
    m_item = item;
    if (isInputPanelVisible())
        fit();
}

void PlatformInputContext::fit() {
    QWindow *window = m_window.data();
    if (!window || !m_panel || !m_panel->isVisible())
        return;
    const QRect from = m_fitted == window ? m_fittedFrom : window->geometry();
    const int keys = m_panel->keyboardRect().top();
    QRect to = from;
    if (from.bottom() >= keys) {
        const int room = keys - from.top();
        if (room > 0 && room >= m_minimumHeight) {
            to.setHeight(room); // shorter, with all of it above the keys
        } else {
            // Up, so that the item shows above the keys; no further than the bottom of the window needs.
            const int bottom = m_item.isValid() ? from.top() + m_item.bottom() + ItemMargin : from.bottom();
            const int up = std::clamp(bottom - keys + 1, 0, std::max(0, from.bottom() - keys + 1));
            to.translate(0, -up);
        }
    }
    if (to == from) {
        if (m_fitted == window)
            restore();
        return;
    }
    if (m_fitted == window && m_fittedTo == to)
        return;
    m_fitted = window;
    m_fittedFrom = from;
    m_fittedTo = to;
    m_fitting = true;
    // The embedded platforms place a window that fills the screen where this property says, while the keys show.
    window->setProperty("_nt_inputPanelGeometry", to);
    window->setGeometry(to);
    m_fitting = false;
}

void PlatformInputContext::restore() {
    QWindow *window = m_fitted.data();
    m_fitted = nullptr;
    if (!window)
        return;
    m_fitting = true;
    window->setProperty("_nt_inputPanelGeometry", QVariant());
    window->setGeometry(m_fittedFrom);
    m_fitting = false;
}

} // namespace QtVirtualKeyboardPrivate

// Linking Nt::VirtualKeyboard is enough for QT_IM_MODULE=qtvirtualkeyboard: the module's CMake target keeps this
// symbol in the program, and with it the object that registers the input method as the program starts.
extern "C" void nt_virtualkeyboard_register();
extern "C" void nt_virtualkeyboard_register() {}

namespace {

QPlatformInputContext *createVirtualKeyboard(const QStringList &paramList) {
    (void)paramList;
    return new QtVirtualKeyboardPrivate::PlatformInputContext;
}

const bool registered = [] {
    QtPrivate::registerPlatformInputContext("qtvirtualkeyboard", createVirtualKeyboard);
    return true;
}();

} // namespace
