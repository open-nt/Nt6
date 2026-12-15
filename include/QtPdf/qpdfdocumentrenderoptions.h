// MIT License - see LICENSE
#pragma once

#include <QtCore/qflags.h>
#include <QtCore/qmetatype.h>
#include <QtCore/qobjectdefs.h>
#include <QtCore/qrect.h>
#include <QtCore/qsize.h>
#include <QtPdf/qtpdfglobal.h>

class QPdfDocumentRenderOptions {
    Q_GADGET
public:
    enum class Rotation { None, Clockwise90, Clockwise180, Clockwise270 };
    Q_ENUM(Rotation)

    enum class RenderFlag {
        None = 0x000,
        Annotations = 0x001,
        OptimizedForLcd = 0x002,
        Grayscale = 0x004,
        ForceHalftone = 0x008,
        TextAliased = 0x010,
        ImageAliased = 0x020,
        PathAliased = 0x040
    };
    Q_FLAG(RenderFlag)
    Q_DECLARE_FLAGS(RenderFlags, RenderFlag)

    constexpr QPdfDocumentRenderOptions() noexcept = default;

    constexpr Rotation rotation() const noexcept { return m_rotation; }
    constexpr void setRotation(Rotation r) noexcept { m_rotation = r; }

    constexpr RenderFlags renderFlags() const noexcept { return m_renderFlags; }
    constexpr void setRenderFlags(RenderFlags r) noexcept { m_renderFlags = r; }

    constexpr QRect scaledClipRect() const noexcept { return m_clipRect; }
    constexpr void setScaledClipRect(const QRect &r) noexcept { m_clipRect = r; }

    constexpr QSize scaledSize() const noexcept { return m_scaledSize; }
    constexpr void setScaledSize(const QSize &s) noexcept { m_scaledSize = s; }

    /*!
        Returns \c true if \a lhs and \a rhs are the same options.
    */
    friend constexpr bool operator==(const QPdfDocumentRenderOptions &lhs,
                                     const QPdfDocumentRenderOptions &rhs) noexcept {
        return lhs.m_rotation == rhs.m_rotation && lhs.m_renderFlags == rhs.m_renderFlags &&
               lhs.m_clipRect == rhs.m_clipRect && lhs.m_scaledSize == rhs.m_scaledSize;
    }
    /*!
        Returns \c true if \a lhs and \a rhs differ.
    */
    friend constexpr bool operator!=(const QPdfDocumentRenderOptions &lhs,
                                     const QPdfDocumentRenderOptions &rhs) noexcept {
        return !(lhs == rhs);
    }

private:
    QRect m_clipRect;
    QSize m_scaledSize;
    RenderFlags m_renderFlags;
    Rotation m_rotation = Rotation::None;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QPdfDocumentRenderOptions::RenderFlags)
Q_DECLARE_METATYPE(QPdfDocumentRenderOptions)
