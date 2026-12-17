// MIT License - see LICENSE
#pragma once

// The input method that QT_IM_MODULE=qtvirtualkeyboard makes: it shows the keys of Nt Virtual Keyboard and keeps the
// field with the focus in view above them. Not part of the API.

#include <qpa/qplatforminputcontext_p.h>

#include <QtCore/qpointer.h>
#include <QtCore/qrect.h>
#include <QtGui/qwindow.h>

#include <memory>

class QVirtualKeyboardInputContext;

namespace QtVirtualKeyboardPrivate {

class Panel;

class PlatformInputContext : public QPlatformInputContext {
public:
    PlatformInputContext();
    ~PlatformInputContext() override;

    bool isValid() const override { return true; }
    bool hasCapability(Capability capability) const override;
    void reset() override;
    void commit() override;
    void update(Qt::InputMethodQueries queries) override;

    bool hasInputPanel() const override { return true; }
    QRectF keyboardRect() const override;
    bool isAnimating() const override { return false; }
    void showInputPanel() override;
    void hideInputPanel() override;
    bool isInputPanelVisible() const override;

    QLocale locale() const override;
    Qt::LayoutDirection inputDirection() const override;

    void setFocusObject(QObject *object) override;
    void setInputMethodHints(Qt::InputMethodHints hints) override;
    void setInputItem(QWindow *window, int minimumHeight, const QRect &item) override;

    QVirtualKeyboardInputContext *context() const { return m_context.get(); }
    Panel *panel() const { return m_panel.get(); }

private:
    // Keeps the item of the window above the keys: the window gets shorter if it can, and slides up otherwise.
    void fit();
    // Puts back the window that fit() changed.
    void restore();

    std::unique_ptr<QVirtualKeyboardInputContext> m_context;
    std::unique_ptr<Panel> m_panel;
    QPointer<QWindow> m_window; // the window with the item
    int m_minimumHeight = 0;
    QRect m_item;
    QPointer<QWindow> m_fitted; // the window that fit() changed, and where it was
    QRect m_fittedFrom;
    QRect m_fittedTo;
    bool m_fitting = false;
    Qt::LayoutDirection m_direction = Qt::LeftToRight;
};

} // namespace QtVirtualKeyboardPrivate
