// MIT License - see LICENSE
#pragma once

#include "qpa/qplatformintegration_p.h"

#include <memory>

// The platform of Windows ("windows"): Win32 windows, software rendering into them, per-monitor DPI awareness. Declared
// without <windows.h>, which only the sources of this directory include.
class QWindowsContext;

class QWindowsIntegration : public QPlatformIntegration {
public:
    QWindowsIntegration();
    ~QWindowsIntegration() override;

    void initialize() override;
    QPlatformWindow *createPlatformWindow(QWindow *window) const override;
    QPlatformBackingStore *createPlatformBackingStore(QWindow *window) const override;
    Qt::ColorScheme colorScheme() const override;
    QColor accentColor() const override;
    QString interfaceFont() const override;
    bool highContrast() const override;
    QHighContrastColors highContrastColors() const override;
    bool animationsEnabled() const override;
    qreal textScaleFactor() const override;
    bool transparencyEnabled() const override;
    QPoint cursorPosition() const override;
    bool usesSizeLimits() const override { return true; }
    void setCursorPosition(const QPoint &pos) override;
    QPlatformClipboard *clipboard() const override;

private:
    std::unique_ptr<QWindowsContext> m_context;
};
