// MIT License - see LICENSE
#pragma once

// The materials and textures of Nt Quick 3D, as QML sees them.

#include "qquick3dobject_p.h"

#include <QtCore/qpointer.h>
#include <QtCore/qurl.h>
#include <QtGui/qcolor.h>
#include <QtGui/qvectornd.h>
#include <QtQuick3D/qquick3dobject.h>
#include <QtQuick3D/qquick3dtexturedata.h>

class QQuick3DTexture : public QQuick3DObject {
    Q_OBJECT
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(QQuick3DTextureData *textureData READ textureData WRITE setTextureData NOTIFY textureDataChanged)
    Q_PROPERTY(float scaleU READ scaleU WRITE setScaleU NOTIFY scaleUChanged)
    Q_PROPERTY(float scaleV READ scaleV WRITE setScaleV NOTIFY scaleVChanged)
    Q_PROPERTY(float positionU READ positionU WRITE setPositionU NOTIFY positionUChanged)
    Q_PROPERTY(float positionV READ positionV WRITE setPositionV NOTIFY positionVChanged)
    Q_PROPERTY(float rotationUV READ rotationUV WRITE setRotationUV NOTIFY rotationUVChanged)
    Q_PROPERTY(float pivotU READ pivotU WRITE setPivotU NOTIFY pivotUChanged)
    Q_PROPERTY(float pivotV READ pivotV WRITE setPivotV NOTIFY pivotVChanged)
    Q_PROPERTY(TilingMode tilingModeHorizontal READ tilingModeHorizontal WRITE setTilingModeHorizontal NOTIFY
                   tilingModeHorizontalChanged)
    Q_PROPERTY(TilingMode tilingModeVertical READ tilingModeVertical WRITE setTilingModeVertical NOTIFY
                   tilingModeVerticalChanged)
    Q_PROPERTY(bool flipU READ flipU WRITE setFlipU NOTIFY flipUChanged)
    Q_PROPERTY(bool flipV READ flipV WRITE setFlipV NOTIFY flipVChanged)
    Q_PROPERTY(MappingMode mappingMode READ mappingMode WRITE setMappingMode NOTIFY mappingModeChanged)
    Q_PROPERTY(Filter magFilter READ magFilter WRITE setMagFilter NOTIFY magFilterChanged)
    Q_PROPERTY(Filter minFilter READ minFilter WRITE setMinFilter NOTIFY minFilterChanged)
    Q_PROPERTY(Filter mipFilter READ mipFilter WRITE setMipFilter NOTIFY mipFilterChanged)
    Q_PROPERTY(bool generateMipmaps READ generateMipmaps WRITE setGenerateMipmaps NOTIFY generateMipmapsChanged)

public:
    enum MappingMode { UV, Environment, LightProbe };
    Q_ENUM(MappingMode)
    enum TilingMode { ClampToEdge = 1, MirroredRepeat, Repeat };
    Q_ENUM(TilingMode)
    enum Filter { None, Nearest, Linear };
    Q_ENUM(Filter)

    explicit QQuick3DTexture(QQuick3DObject *parent = nullptr);
    ~QQuick3DTexture() override;

    QUrl source() const { return m_source; }
    void setSource(const QUrl &source);
    QQuick3DTextureData *textureData() const { return m_textureData; }
    void setTextureData(QQuick3DTextureData *textureData);
    float scaleU() const { return m_scaleU; }
    void setScaleU(float scaleU);
    float scaleV() const { return m_scaleV; }
    void setScaleV(float scaleV);
    float positionU() const { return m_positionU; }
    void setPositionU(float positionU);
    float positionV() const { return m_positionV; }
    void setPositionV(float positionV);
    float rotationUV() const { return m_rotationUV; }
    void setRotationUV(float rotationUV);
    float pivotU() const { return m_pivotU; }
    void setPivotU(float pivotU);
    float pivotV() const { return m_pivotV; }
    void setPivotV(float pivotV);
    TilingMode tilingModeHorizontal() const { return m_tilingModeHorizontal; }
    void setTilingModeHorizontal(TilingMode tilingModeHorizontal);
    TilingMode tilingModeVertical() const { return m_tilingModeVertical; }
    void setTilingModeVertical(TilingMode tilingModeVertical);
    bool flipU() const { return m_flipU; }
    void setFlipU(bool flipU);
    bool flipV() const { return m_flipV; }
    void setFlipV(bool flipV);
    MappingMode mappingMode() const { return m_mappingMode; }
    void setMappingMode(MappingMode mappingMode);
    Filter magFilter() const { return m_magFilter; }
    void setMagFilter(Filter magFilter);
    Filter minFilter() const { return m_minFilter; }
    void setMinFilter(Filter minFilter);
    Filter mipFilter() const { return m_mipFilter; }
    void setMipFilter(Filter mipFilter);
    bool generateMipmaps() const { return m_generateMipmaps; }
    void setGenerateMipmaps(bool generateMipmaps);

    // The texture as the renderer samples it, or null when it has no image.
    QtQuick3DPrivate::TexturePtr texture() const;

signals:
    void sourceChanged() { emitSignal(&QQuick3DTexture::sourceChanged); }
    void textureDataChanged() { emitSignal(&QQuick3DTexture::textureDataChanged); }
    void scaleUChanged() { emitSignal(&QQuick3DTexture::scaleUChanged); }
    void scaleVChanged() { emitSignal(&QQuick3DTexture::scaleVChanged); }
    void positionUChanged() { emitSignal(&QQuick3DTexture::positionUChanged); }
    void positionVChanged() { emitSignal(&QQuick3DTexture::positionVChanged); }
    void rotationUVChanged() { emitSignal(&QQuick3DTexture::rotationUVChanged); }
    void pivotUChanged() { emitSignal(&QQuick3DTexture::pivotUChanged); }
    void pivotVChanged() { emitSignal(&QQuick3DTexture::pivotVChanged); }
    void tilingModeHorizontalChanged() { emitSignal(&QQuick3DTexture::tilingModeHorizontalChanged); }
    void tilingModeVerticalChanged() { emitSignal(&QQuick3DTexture::tilingModeVerticalChanged); }
    void flipUChanged() { emitSignal(&QQuick3DTexture::flipUChanged); }
    void flipVChanged() { emitSignal(&QQuick3DTexture::flipVChanged); }
    void mappingModeChanged() { emitSignal(&QQuick3DTexture::mappingModeChanged); }
    void magFilterChanged() { emitSignal(&QQuick3DTexture::magFilterChanged); }
    void minFilterChanged() { emitSignal(&QQuick3DTexture::minFilterChanged); }
    void mipFilterChanged() { emitSignal(&QQuick3DTexture::mipFilterChanged); }
    void generateMipmapsChanged() { emitSignal(&QQuick3DTexture::generateMipmapsChanged); }

private:
    QUrl m_source;
    QPointer<QQuick3DTextureData> m_textureData;
    float m_scaleU = 1.0f;
    float m_scaleV = 1.0f;
    float m_positionU = 0.0f;
    float m_positionV = 0.0f;
    float m_rotationUV = 0.0f;
    float m_pivotU = 0.0f;
    float m_pivotV = 0.0f;
    TilingMode m_tilingModeHorizontal = Repeat;
    TilingMode m_tilingModeVertical = Repeat;
    bool m_flipU = false;
    bool m_flipV = false;
    MappingMode m_mappingMode = UV;
    Filter m_magFilter = Linear;
    Filter m_minFilter = Linear;
    Filter m_mipFilter = None;
    bool m_generateMipmaps = false;
    mutable QtQuick3DPrivate::TexturePtr m_cache;
    mutable bool m_dirty = true;
    mutable quint64 m_dataGeneration = 0;
};

class QQuick3DMaterial : public QQuick3DObject {
    Q_OBJECT
    Q_PROPERTY(CullMode cullMode READ cullMode WRITE setCullMode NOTIFY cullModeChanged)
    Q_PROPERTY(DepthDrawMode depthDrawMode READ depthDrawMode WRITE setDepthDrawMode NOTIFY depthDrawModeChanged)

public:
    enum CullMode { BackFaceCulling = 1, FrontFaceCulling = 2, NoCulling = 3 };
    Q_ENUM(CullMode)
    enum DepthDrawMode { OpaqueOnlyDepthDraw, AlwaysDepthDraw, NeverDepthDraw, OpaquePrePassDepthDraw };
    Q_ENUM(DepthDrawMode)

    explicit QQuick3DMaterial(QQuick3DObject *parent = nullptr);
    ~QQuick3DMaterial() override;

    CullMode cullMode() const { return m_cullMode; }
    void setCullMode(CullMode cullMode);
    DepthDrawMode depthDrawMode() const { return m_depthDrawMode; }
    void setDepthDrawMode(DepthDrawMode depthDrawMode);

    // The material as the renderer takes it.
    virtual QtQuick3DPrivate::Material toMaterial() const = 0;

signals:
    void cullModeChanged() { emitSignal(&QQuick3DMaterial::cullModeChanged); }
    void depthDrawModeChanged() { emitSignal(&QQuick3DMaterial::depthDrawModeChanged); }

protected:
    QtQuick3DPrivate::Material::Cull cull() const;

private:
    CullMode m_cullMode = BackFaceCulling;
    DepthDrawMode m_depthDrawMode = OpaqueOnlyDepthDraw;
};

class QQuick3DPrincipledMaterial : public QQuick3DMaterial {
    Q_OBJECT
    Q_PROPERTY(Lighting lighting READ lighting WRITE setLighting NOTIFY lightingChanged)
    Q_PROPERTY(BlendMode blendMode READ blendMode WRITE setBlendMode NOTIFY blendModeChanged)
    Q_PROPERTY(QColor baseColor READ baseColor WRITE setBaseColor NOTIFY baseColorChanged)
    Q_PROPERTY(QQuick3DTexture *baseColorMap READ baseColorMap WRITE setBaseColorMap NOTIFY baseColorMapChanged)
    Q_PROPERTY(float metalness READ metalness WRITE setMetalness NOTIFY metalnessChanged)
    Q_PROPERTY(float roughness READ roughness WRITE setRoughness NOTIFY roughnessChanged)
    Q_PROPERTY(float specularAmount READ specularAmount WRITE setSpecularAmount NOTIFY specularAmountChanged)
    Q_PROPERTY(QVector3D emissiveFactor READ emissiveFactor WRITE setEmissiveFactor NOTIFY emissiveFactorChanged)
    Q_PROPERTY(QQuick3DTexture *emissiveMap READ emissiveMap WRITE setEmissiveMap NOTIFY emissiveMapChanged)
    Q_PROPERTY(float opacity READ opacity WRITE setOpacity NOTIFY opacityChanged)
    Q_PROPERTY(AlphaMode alphaMode READ alphaMode WRITE setAlphaMode NOTIFY alphaModeChanged)
    Q_PROPERTY(float alphaCutoff READ alphaCutoff WRITE setAlphaCutoff NOTIFY alphaCutoffChanged)
    Q_PROPERTY(bool vertexColorsEnabled READ vertexColorsEnabled WRITE setVertexColorsEnabled NOTIFY
                   vertexColorsEnabledChanged)

public:
    enum Lighting { NoLighting, FragmentLighting };
    Q_ENUM(Lighting)
    enum BlendMode { SourceOver, Screen, Multiply };
    Q_ENUM(BlendMode)
    enum AlphaMode { Default, Mask, Blend, Opaque };
    Q_ENUM(AlphaMode)

    explicit QQuick3DPrincipledMaterial(QQuick3DObject *parent = nullptr);
    ~QQuick3DPrincipledMaterial() override;

    Lighting lighting() const { return m_lighting; }
    void setLighting(Lighting lighting);
    BlendMode blendMode() const { return m_blendMode; }
    void setBlendMode(BlendMode blendMode);
    QColor baseColor() const { return m_baseColor; }
    void setBaseColor(const QColor &baseColor);
    QQuick3DTexture *baseColorMap() const { return m_baseColorMap; }
    void setBaseColorMap(QQuick3DTexture *baseColorMap);
    float metalness() const { return m_metalness; }
    void setMetalness(float metalness);
    float roughness() const { return m_roughness; }
    void setRoughness(float roughness);
    float specularAmount() const { return m_specularAmount; }
    void setSpecularAmount(float specularAmount);
    QVector3D emissiveFactor() const { return m_emissiveFactor; }
    void setEmissiveFactor(const QVector3D &emissiveFactor);
    QQuick3DTexture *emissiveMap() const { return m_emissiveMap; }
    void setEmissiveMap(QQuick3DTexture *emissiveMap);
    float opacity() const { return m_opacity; }
    void setOpacity(float opacity);
    AlphaMode alphaMode() const { return m_alphaMode; }
    void setAlphaMode(AlphaMode alphaMode);
    float alphaCutoff() const { return m_alphaCutoff; }
    void setAlphaCutoff(float alphaCutoff);
    bool vertexColorsEnabled() const { return m_vertexColorsEnabled; }
    void setVertexColorsEnabled(bool vertexColorsEnabled);
    QtQuick3DPrivate::Material toMaterial() const override;

signals:
    void lightingChanged() { emitSignal(&QQuick3DPrincipledMaterial::lightingChanged); }
    void blendModeChanged() { emitSignal(&QQuick3DPrincipledMaterial::blendModeChanged); }
    void baseColorChanged() { emitSignal(&QQuick3DPrincipledMaterial::baseColorChanged); }
    void baseColorMapChanged() { emitSignal(&QQuick3DPrincipledMaterial::baseColorMapChanged); }
    void metalnessChanged() { emitSignal(&QQuick3DPrincipledMaterial::metalnessChanged); }
    void roughnessChanged() { emitSignal(&QQuick3DPrincipledMaterial::roughnessChanged); }
    void specularAmountChanged() { emitSignal(&QQuick3DPrincipledMaterial::specularAmountChanged); }
    void emissiveFactorChanged() { emitSignal(&QQuick3DPrincipledMaterial::emissiveFactorChanged); }
    void emissiveMapChanged() { emitSignal(&QQuick3DPrincipledMaterial::emissiveMapChanged); }
    void opacityChanged() { emitSignal(&QQuick3DPrincipledMaterial::opacityChanged); }
    void alphaModeChanged() { emitSignal(&QQuick3DPrincipledMaterial::alphaModeChanged); }
    void alphaCutoffChanged() { emitSignal(&QQuick3DPrincipledMaterial::alphaCutoffChanged); }
    void vertexColorsEnabledChanged() { emitSignal(&QQuick3DPrincipledMaterial::vertexColorsEnabledChanged); }

private:
    Lighting m_lighting = FragmentLighting;
    BlendMode m_blendMode = SourceOver;
    QColor m_baseColor = QColor(Qt::white);
    QPointer<QQuick3DTexture> m_baseColorMap;
    float m_metalness = 0.0f;
    float m_roughness = 0.0f;
    float m_specularAmount = 0.5f;
    QVector3D m_emissiveFactor;
    QPointer<QQuick3DTexture> m_emissiveMap;
    float m_opacity = 1.0f;
    AlphaMode m_alphaMode = Default;
    float m_alphaCutoff = 0.5f;
    bool m_vertexColorsEnabled = false;
};

class QQuick3DDefaultMaterial : public QQuick3DMaterial {
    Q_OBJECT
    Q_PROPERTY(Lighting lighting READ lighting WRITE setLighting NOTIFY lightingChanged)
    Q_PROPERTY(BlendMode blendMode READ blendMode WRITE setBlendMode NOTIFY blendModeChanged)
    Q_PROPERTY(QColor diffuseColor READ diffuseColor WRITE setDiffuseColor NOTIFY diffuseColorChanged)
    Q_PROPERTY(QQuick3DTexture *diffuseMap READ diffuseMap WRITE setDiffuseMap NOTIFY diffuseMapChanged)
    Q_PROPERTY(QVector3D emissiveFactor READ emissiveFactor WRITE setEmissiveFactor NOTIFY emissiveFactorChanged)
    Q_PROPERTY(QQuick3DTexture *emissiveMap READ emissiveMap WRITE setEmissiveMap NOTIFY emissiveMapChanged)
    Q_PROPERTY(float specularAmount READ specularAmount WRITE setSpecularAmount NOTIFY specularAmountChanged)
    Q_PROPERTY(
        float specularRoughness READ specularRoughness WRITE setSpecularRoughness NOTIFY specularRoughnessChanged)
    Q_PROPERTY(float opacity READ opacity WRITE setOpacity NOTIFY opacityChanged)
    Q_PROPERTY(bool vertexColorsEnabled READ vertexColorsEnabled WRITE setVertexColorsEnabled NOTIFY
                   vertexColorsEnabledChanged)

public:
    enum Lighting { NoLighting, FragmentLighting };
    Q_ENUM(Lighting)
    enum BlendMode { SourceOver, Screen, Multiply };
    Q_ENUM(BlendMode)

    explicit QQuick3DDefaultMaterial(QQuick3DObject *parent = nullptr);
    ~QQuick3DDefaultMaterial() override;

    Lighting lighting() const { return m_lighting; }
    void setLighting(Lighting lighting);
    BlendMode blendMode() const { return m_blendMode; }
    void setBlendMode(BlendMode blendMode);
    QColor diffuseColor() const { return m_diffuseColor; }
    void setDiffuseColor(const QColor &diffuseColor);
    QQuick3DTexture *diffuseMap() const { return m_diffuseMap; }
    void setDiffuseMap(QQuick3DTexture *diffuseMap);
    QVector3D emissiveFactor() const { return m_emissiveFactor; }
    void setEmissiveFactor(const QVector3D &emissiveFactor);
    QQuick3DTexture *emissiveMap() const { return m_emissiveMap; }
    void setEmissiveMap(QQuick3DTexture *emissiveMap);
    float specularAmount() const { return m_specularAmount; }
    void setSpecularAmount(float specularAmount);
    float specularRoughness() const { return m_specularRoughness; }
    void setSpecularRoughness(float specularRoughness);
    float opacity() const { return m_opacity; }
    void setOpacity(float opacity);
    bool vertexColorsEnabled() const { return m_vertexColorsEnabled; }
    void setVertexColorsEnabled(bool vertexColorsEnabled);
    QtQuick3DPrivate::Material toMaterial() const override;

signals:
    void lightingChanged() { emitSignal(&QQuick3DDefaultMaterial::lightingChanged); }
    void blendModeChanged() { emitSignal(&QQuick3DDefaultMaterial::blendModeChanged); }
    void diffuseColorChanged() { emitSignal(&QQuick3DDefaultMaterial::diffuseColorChanged); }
    void diffuseMapChanged() { emitSignal(&QQuick3DDefaultMaterial::diffuseMapChanged); }
    void emissiveFactorChanged() { emitSignal(&QQuick3DDefaultMaterial::emissiveFactorChanged); }
    void emissiveMapChanged() { emitSignal(&QQuick3DDefaultMaterial::emissiveMapChanged); }
    void specularAmountChanged() { emitSignal(&QQuick3DDefaultMaterial::specularAmountChanged); }
    void specularRoughnessChanged() { emitSignal(&QQuick3DDefaultMaterial::specularRoughnessChanged); }
    void opacityChanged() { emitSignal(&QQuick3DDefaultMaterial::opacityChanged); }
    void vertexColorsEnabledChanged() { emitSignal(&QQuick3DDefaultMaterial::vertexColorsEnabledChanged); }

private:
    Lighting m_lighting = FragmentLighting;
    BlendMode m_blendMode = SourceOver;
    QColor m_diffuseColor = QColor(Qt::white);
    QPointer<QQuick3DTexture> m_diffuseMap;
    QVector3D m_emissiveFactor;
    QPointer<QQuick3DTexture> m_emissiveMap;
    float m_specularAmount = 0.0f;
    float m_specularRoughness = 0.0f;
    float m_opacity = 1.0f;
    bool m_vertexColorsEnabled = false;
};
