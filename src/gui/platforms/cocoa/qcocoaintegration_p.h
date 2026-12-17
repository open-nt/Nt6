// MIT License - see LICENSE
#pragma once

#include "qpa/qplatformintegration_p.h"

#include <memory>

// The platform of macOS ("cocoa"): AppKit windows, software rendering into the layers of their views, and the event
// loop of Nt waiting in AppKit on the main thread. Declared without the Objective-C headers, which only the sources
// of this directory include.
class QCocoaContext;

class QCocoaIntegration : public QPlatformIntegration {
public:
    QCocoaIntegration();
    ~QCocoaIntegration() override;

    void initialize() override;
    QPlatformWindow *createPlatformWindow(QWindow *window) const override;
    QPlatformBackingStore *createPlatformBackingStore(QWindow *window) const override;
    Qt::ColorScheme colorScheme() const override;
    QColor accentColor() const override;
    QString interfaceFont() const override;
    bool highContrast() const override;
    bool reducedMotion() const override;
    bool transparencyEnabled() const override;
    QPoint cursorPosition() const override;
    void setCursorPosition(const QPoint &pos) override;
    QPlatformClipboard *clipboard() const override;

private:
    std::unique_ptr<QCocoaContext> m_context;
};
