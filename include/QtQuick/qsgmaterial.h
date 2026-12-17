// MIT License - see LICENSE
#pragma once

#include <QtCore/qflags.h>
#include <QtGui/qcolor.h>
#include <QtQuick/qsgrendererinterface.h>
#include <QtQuick/qsgtexture.h>

class QSGMaterialShader;

class QSGMaterialType {};

class QSGMaterial {
public:
    enum Flag {
        Blending = 0x0001,
        RequiresDeterminant = 0x0002,
        RequiresFullMatrixExceptTranslate = 0x0004 | RequiresDeterminant,
        RequiresFullMatrix = 0x0008 | RequiresFullMatrixExceptTranslate,
        NoBatching = 0x0010,
        CustomCompileStep = 0x0010
    };
    Q_DECLARE_FLAGS(Flags, Flag)

    QSGMaterial();
    virtual ~QSGMaterial();
    Q_DISABLE_COPY(QSGMaterial)

    virtual QSGMaterialType *type() const = 0;
    virtual QSGMaterialShader *createShader(QSGRendererInterface::RenderMode renderMode) const;
    virtual int compare(const QSGMaterial *other) const;

    Flags flags() const { return m_flags; }
    void setFlag(Flags flags, bool on = true);

private:
    Flags m_flags;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QSGMaterial::Flags)

class QSGFlatColorMaterial : public QSGMaterial {
public:
    QSGFlatColorMaterial();
    QSGMaterialType *type() const override;
    int compare(const QSGMaterial *other) const override;

    void setColor(const QColor &color);
    const QColor &color() const { return m_color; }

private:
    QColor m_color;
};

class QSGVertexColorMaterial : public QSGMaterial {
public:
    QSGVertexColorMaterial();
    QSGMaterialType *type() const override;
    int compare(const QSGMaterial *other) const override;
};

class QSGOpaqueTextureMaterial : public QSGMaterial {
public:
    QSGOpaqueTextureMaterial();
    QSGMaterialType *type() const override;
    int compare(const QSGMaterial *other) const override;

    void setTexture(QSGTexture *texture);
    QSGTexture *texture() const { return m_texture; }

    void setMipmapFiltering(QSGTexture::Filtering filteringType) { m_mipmapFiltering = filteringType; }
    QSGTexture::Filtering mipmapFiltering() const { return m_mipmapFiltering; }
    void setFiltering(QSGTexture::Filtering filteringType) { m_filtering = filteringType; }
    QSGTexture::Filtering filtering() const { return m_filtering; }
    void setHorizontalWrapMode(QSGTexture::WrapMode mode) { m_horizontalWrap = mode; }
    QSGTexture::WrapMode horizontalWrapMode() const { return m_horizontalWrap; }
    void setVerticalWrapMode(QSGTexture::WrapMode mode) { m_verticalWrap = mode; }
    QSGTexture::WrapMode verticalWrapMode() const { return m_verticalWrap; }

protected:
    QSGTexture *m_texture = nullptr;
    QSGTexture::Filtering m_mipmapFiltering = QSGTexture::None;
    QSGTexture::Filtering m_filtering = QSGTexture::Nearest;
    QSGTexture::WrapMode m_horizontalWrap = QSGTexture::ClampToEdge;
    QSGTexture::WrapMode m_verticalWrap = QSGTexture::ClampToEdge;
};

class QSGTextureMaterial : public QSGOpaqueTextureMaterial {
public:
    QSGTextureMaterial();
    QSGMaterialType *type() const override;
};
