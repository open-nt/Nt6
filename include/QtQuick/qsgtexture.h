// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qrect.h>
#include <QtCore/qsize.h>

class QSGTexture : public QObject {
    Q_OBJECT
public:
    enum WrapMode { Repeat, ClampToEdge, MirroredRepeat };
    enum Filtering { None, Nearest, Linear };
    enum AnisotropyLevel { AnisotropyNone, Anisotropy2x, Anisotropy4x, Anisotropy8x, Anisotropy16x };

    QSGTexture();
    ~QSGTexture() override;

    virtual qint64 comparisonKey() const = 0;
    virtual QSize textureSize() const = 0;
    virtual bool hasAlphaChannel() const = 0;
    virtual bool hasMipmaps() const = 0;
    virtual QRectF normalizedTextureSubRect() const;
    virtual bool isAtlasTexture() const;

    void setMipmapFiltering(Filtering filter) { m_mipmapFiltering = filter; }
    Filtering mipmapFiltering() const { return m_mipmapFiltering; }
    void setFiltering(Filtering filter) { m_filtering = filter; }
    Filtering filtering() const { return m_filtering; }
    void setAnisotropyLevel(AnisotropyLevel level) { m_anisotropy = level; }
    AnisotropyLevel anisotropyLevel() const { return m_anisotropy; }
    void setHorizontalWrapMode(WrapMode hwrap) { m_horizontalWrap = hwrap; }
    WrapMode horizontalWrapMode() const { return m_horizontalWrap; }
    void setVerticalWrapMode(WrapMode vwrap) { m_verticalWrap = vwrap; }
    WrapMode verticalWrapMode() const { return m_verticalWrap; }

    QRectF convertToNormalizedSourceRect(const QRectF &rect) const;

private:
    Filtering m_mipmapFiltering = None;
    Filtering m_filtering = Nearest;
    AnisotropyLevel m_anisotropy = AnisotropyNone;
    WrapMode m_horizontalWrap = ClampToEdge;
    WrapMode m_verticalWrap = ClampToEdge;
};
