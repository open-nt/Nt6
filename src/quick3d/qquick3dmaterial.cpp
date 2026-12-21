// MIT License - see LICENSE
#include "qquick3dmaterial_p.h"

#include <QtCore/qmath.h>

#include <cmath>

QQuick3DTexture::QQuick3DTexture(QQuick3DObject *parent) : QQuick3DObject(parent) {}

QQuick3DTexture::~QQuick3DTexture() = default;

QtQuick3DPrivate::TexturePtr QQuick3DTexture::texture() const {
    quint64 generation = 0;
    bool srgb = true;
    QImage image;
    if (m_textureData) {
        image = QtQuick3DPrivate::textureDataImage(m_textureData, &srgb, &generation);
        if (generation != m_dataGeneration) {
            m_dataGeneration = generation;
            m_dirty = true;
        }
    }
    if (!m_dirty)
        return m_cache;
    m_dirty = false;
    m_cache.reset();
    if (!m_textureData && !m_source.isEmpty()) {
        QString error;
        image = QtQuick3DPrivate::loadImage(m_source, this, &error);
        if (image.isNull())
            qWarning("Texture: %s", qPrintable(error));
    }
    if (image.isNull())
        return m_cache;
    auto *t = new QtQuick3DPrivate::Texture;
    t->image = image.convertToFormat(QImage::Format_RGBA8888);
    t->srgb = srgb;
    t->smooth = m_magFilter != Nearest;
    const auto wrap = [](TilingMode mode) {
        switch (mode) {
        case ClampToEdge:
            return QtQuick3DPrivate::Texture::ClampToEdge;
        case MirroredRepeat:
            return QtQuick3DPrivate::Texture::MirroredRepeat;
        case Repeat:
            break;
        }
        return QtQuick3DPrivate::Texture::Repeat;
    };
    t->wrapU = wrap(m_tilingModeHorizontal);
    t->wrapV = wrap(m_tilingModeVertical);
    // Scale, rotate about the pivot, move, then flip into the rows of the image (texture coordinates start at the
    // bottom left, image rows at the top).
    const double angle = qDegreesToRadians(static_cast<double>(m_rotationUV));
    const double c = std::cos(angle);
    const double s = std::sin(angle);
    const auto su = static_cast<double>(m_scaleU);
    const auto sv = static_cast<double>(m_scaleV);
    const auto pu = static_cast<double>(m_pivotU);
    const auto pv = static_cast<double>(m_pivotV);
    double row0[3] = {c * su, -s * sv, -c * pu + s * pv + pu + static_cast<double>(m_positionU)};
    double row1[3] = {s * su, c * sv, -s * pu - c * pv + pv + static_cast<double>(m_positionV)};
    if (m_flipU) {
        row0[0] = -row0[0];
        row0[1] = -row0[1];
        row0[2] = 1.0 - row0[2];
    }
    if (!m_flipV) {
        row1[0] = -row1[0];
        row1[1] = -row1[1];
        row1[2] = 1.0 - row1[2];
    }
    for (int i = 0; i < 3; ++i) {
        t->transform[i] = static_cast<float>(row0[i]);
        t->transform[3 + i] = static_cast<float>(row1[i]);
    }
    m_cache = QtQuick3DPrivate::TexturePtr(t);
    return m_cache;
}

QQuick3DMaterial::QQuick3DMaterial(QQuick3DObject *parent) : QQuick3DObject(parent) {}

QQuick3DMaterial::~QQuick3DMaterial() = default;

QtQuick3DPrivate::Material::Cull QQuick3DMaterial::cull() const {
    switch (m_cullMode) {
    case FrontFaceCulling:
        return QtQuick3DPrivate::Material::CullFront;
    case NoCulling:
        return QtQuick3DPrivate::Material::CullNone;
    case BackFaceCulling:
        break;
    }
    return QtQuick3DPrivate::Material::CullBack;
}

QQuick3DPrincipledMaterial::QQuick3DPrincipledMaterial(QQuick3DObject *parent) : QQuick3DMaterial(parent) {}

QQuick3DPrincipledMaterial::~QQuick3DPrincipledMaterial() = default;

QtQuick3DPrivate::Material QQuick3DPrincipledMaterial::toMaterial() const {
    QtQuick3DPrivate::Material m;
    m.lit = m_lighting == FragmentLighting;
    m.baseColor = QtQuick3DPrivate::linearColor(m_baseColor);
    m.opacity = m_opacity * static_cast<float>(m_baseColor.alphaF());
    m.metalness = m_metalness;
    m.roughness = m_roughness;
    m.specularAmount = m_specularAmount;
    m.emissive = m_emissiveFactor;
    m.cull = cull();
    switch (m_alphaMode) {
    case Mask:
        m.alphaMode = QtQuick3DPrivate::Material::AlphaMask;
        break;
    case Blend:
        m.alphaMode = QtQuick3DPrivate::Material::AlphaBlend;
        break;
    case Opaque:
        m.alphaMode = QtQuick3DPrivate::Material::AlphaOpaque;
        break;
    case Default:
        break;
    }
    m.alphaCutoff = m_alphaCutoff;
    m.vertexColors = m_vertexColorsEnabled;
    if (m_baseColorMap)
        m.baseColorMap = m_baseColorMap->texture();
    if (m_emissiveMap)
        m.emissiveMap = m_emissiveMap->texture();
    return m;
}

QQuick3DDefaultMaterial::QQuick3DDefaultMaterial(QQuick3DObject *parent) : QQuick3DMaterial(parent) {}

QQuick3DDefaultMaterial::~QQuick3DDefaultMaterial() = default;

QtQuick3DPrivate::Material QQuick3DDefaultMaterial::toMaterial() const {
    QtQuick3DPrivate::Material m;
    m.lit = m_lighting == FragmentLighting;
    m.baseColor = QtQuick3DPrivate::linearColor(m_diffuseColor);
    m.opacity = m_opacity * static_cast<float>(m_diffuseColor.alphaF());
    m.metalness = 0.0f;
    m.roughness = m_specularRoughness;
    m.specularAmount = m_specularAmount;
    m.emissive = m_emissiveFactor;
    m.cull = cull();
    m.vertexColors = m_vertexColorsEnabled;
    if (m_diffuseMap)
        m.baseColorMap = m_diffuseMap->texture();
    if (m_emissiveMap)
        m.emissiveMap = m_emissiveMap->texture();
    return m;
}

void QQuick3DTexture::setSource(const QUrl &source) {
    if (m_source == source)
        return;
    m_source = source;
    emit sourceChanged();
    update();
}

void QQuick3DTexture::setTextureData(QQuick3DTextureData *textureData) {
    if (m_textureData == textureData)
        return;
    m_textureData = textureData;
    emit textureDataChanged();
    m_dirty = true;
    update();
}

void QQuick3DTexture::setScaleU(float scaleU) {
    if (m_scaleU == scaleU)
        return;
    m_scaleU = scaleU;
    emit scaleUChanged();
    m_dirty = true;
    update();
}

void QQuick3DTexture::setScaleV(float scaleV) {
    if (m_scaleV == scaleV)
        return;
    m_scaleV = scaleV;
    emit scaleVChanged();
    m_dirty = true;
    update();
}

void QQuick3DTexture::setPositionU(float positionU) {
    if (m_positionU == positionU)
        return;
    m_positionU = positionU;
    emit positionUChanged();
    m_dirty = true;
    update();
}

void QQuick3DTexture::setPositionV(float positionV) {
    if (m_positionV == positionV)
        return;
    m_positionV = positionV;
    emit positionVChanged();
    m_dirty = true;
    update();
}

void QQuick3DTexture::setRotationUV(float rotationUV) {
    if (m_rotationUV == rotationUV)
        return;
    m_rotationUV = rotationUV;
    emit rotationUVChanged();
    m_dirty = true;
    update();
}

void QQuick3DTexture::setPivotU(float pivotU) {
    if (m_pivotU == pivotU)
        return;
    m_pivotU = pivotU;
    emit pivotUChanged();
    m_dirty = true;
    update();
}

void QQuick3DTexture::setPivotV(float pivotV) {
    if (m_pivotV == pivotV)
        return;
    m_pivotV = pivotV;
    emit pivotVChanged();
    m_dirty = true;
    update();
}

void QQuick3DTexture::setTilingModeHorizontal(TilingMode tilingModeHorizontal) {
    if (m_tilingModeHorizontal == tilingModeHorizontal)
        return;
    m_tilingModeHorizontal = tilingModeHorizontal;
    emit tilingModeHorizontalChanged();
    m_dirty = true;
    update();
}

void QQuick3DTexture::setTilingModeVertical(TilingMode tilingModeVertical) {
    if (m_tilingModeVertical == tilingModeVertical)
        return;
    m_tilingModeVertical = tilingModeVertical;
    emit tilingModeVerticalChanged();
    m_dirty = true;
    update();
}

void QQuick3DTexture::setFlipU(bool flipU) {
    if (m_flipU == flipU)
        return;
    m_flipU = flipU;
    emit flipUChanged();
    m_dirty = true;
    update();
}

void QQuick3DTexture::setFlipV(bool flipV) {
    if (m_flipV == flipV)
        return;
    m_flipV = flipV;
    emit flipVChanged();
    m_dirty = true;
    update();
}

void QQuick3DTexture::setMappingMode(MappingMode mappingMode) {
    if (m_mappingMode == mappingMode)
        return;
    m_mappingMode = mappingMode;
    emit mappingModeChanged();
    m_dirty = true;
    update();
}

void QQuick3DTexture::setMagFilter(Filter magFilter) {
    if (m_magFilter == magFilter)
        return;
    m_magFilter = magFilter;
    emit magFilterChanged();
    m_dirty = true;
    update();
}

void QQuick3DTexture::setMinFilter(Filter minFilter) {
    if (m_minFilter == minFilter)
        return;
    m_minFilter = minFilter;
    emit minFilterChanged();
    m_dirty = true;
    update();
}

void QQuick3DTexture::setMipFilter(Filter mipFilter) {
    if (m_mipFilter == mipFilter)
        return;
    m_mipFilter = mipFilter;
    emit mipFilterChanged();
    m_dirty = true;
    update();
}

void QQuick3DTexture::setGenerateMipmaps(bool generateMipmaps) {
    if (m_generateMipmaps == generateMipmaps)
        return;
    m_generateMipmaps = generateMipmaps;
    emit generateMipmapsChanged();
    m_dirty = true;
    update();
}

void QQuick3DMaterial::setCullMode(CullMode cullMode) {
    if (m_cullMode == cullMode)
        return;
    m_cullMode = cullMode;
    emit cullModeChanged();
    update();
}

void QQuick3DMaterial::setDepthDrawMode(DepthDrawMode depthDrawMode) {
    if (m_depthDrawMode == depthDrawMode)
        return;
    m_depthDrawMode = depthDrawMode;
    emit depthDrawModeChanged();
    update();
}

void QQuick3DPrincipledMaterial::setLighting(Lighting lighting) {
    if (m_lighting == lighting)
        return;
    m_lighting = lighting;
    emit lightingChanged();
    update();
}

void QQuick3DPrincipledMaterial::setBlendMode(BlendMode blendMode) {
    if (m_blendMode == blendMode)
        return;
    m_blendMode = blendMode;
    emit blendModeChanged();
    update();
}

void QQuick3DPrincipledMaterial::setBaseColor(const QColor &baseColor) {
    if (m_baseColor == baseColor)
        return;
    m_baseColor = baseColor;
    emit baseColorChanged();
    update();
}

void QQuick3DPrincipledMaterial::setBaseColorMap(QQuick3DTexture *baseColorMap) {
    if (m_baseColorMap == baseColorMap)
        return;
    m_baseColorMap = baseColorMap;
    emit baseColorMapChanged();
    update();
}

void QQuick3DPrincipledMaterial::setMetalness(float metalness) {
    if (m_metalness == metalness)
        return;
    m_metalness = metalness;
    emit metalnessChanged();
    update();
}

void QQuick3DPrincipledMaterial::setRoughness(float roughness) {
    if (m_roughness == roughness)
        return;
    m_roughness = roughness;
    emit roughnessChanged();
    update();
}

void QQuick3DPrincipledMaterial::setSpecularAmount(float specularAmount) {
    if (m_specularAmount == specularAmount)
        return;
    m_specularAmount = specularAmount;
    emit specularAmountChanged();
    update();
}

void QQuick3DPrincipledMaterial::setEmissiveFactor(const QVector3D &emissiveFactor) {
    if (m_emissiveFactor == emissiveFactor)
        return;
    m_emissiveFactor = emissiveFactor;
    emit emissiveFactorChanged();
    update();
}

void QQuick3DPrincipledMaterial::setEmissiveMap(QQuick3DTexture *emissiveMap) {
    if (m_emissiveMap == emissiveMap)
        return;
    m_emissiveMap = emissiveMap;
    emit emissiveMapChanged();
    update();
}

void QQuick3DPrincipledMaterial::setOpacity(float opacity) {
    if (m_opacity == opacity)
        return;
    m_opacity = opacity;
    emit opacityChanged();
    update();
}

void QQuick3DPrincipledMaterial::setAlphaMode(AlphaMode alphaMode) {
    if (m_alphaMode == alphaMode)
        return;
    m_alphaMode = alphaMode;
    emit alphaModeChanged();
    update();
}

void QQuick3DPrincipledMaterial::setAlphaCutoff(float alphaCutoff) {
    if (m_alphaCutoff == alphaCutoff)
        return;
    m_alphaCutoff = alphaCutoff;
    emit alphaCutoffChanged();
    update();
}

void QQuick3DPrincipledMaterial::setVertexColorsEnabled(bool vertexColorsEnabled) {
    if (m_vertexColorsEnabled == vertexColorsEnabled)
        return;
    m_vertexColorsEnabled = vertexColorsEnabled;
    emit vertexColorsEnabledChanged();
    update();
}

void QQuick3DDefaultMaterial::setLighting(Lighting lighting) {
    if (m_lighting == lighting)
        return;
    m_lighting = lighting;
    emit lightingChanged();
    update();
}

void QQuick3DDefaultMaterial::setBlendMode(BlendMode blendMode) {
    if (m_blendMode == blendMode)
        return;
    m_blendMode = blendMode;
    emit blendModeChanged();
    update();
}

void QQuick3DDefaultMaterial::setDiffuseColor(const QColor &diffuseColor) {
    if (m_diffuseColor == diffuseColor)
        return;
    m_diffuseColor = diffuseColor;
    emit diffuseColorChanged();
    update();
}

void QQuick3DDefaultMaterial::setDiffuseMap(QQuick3DTexture *diffuseMap) {
    if (m_diffuseMap == diffuseMap)
        return;
    m_diffuseMap = diffuseMap;
    emit diffuseMapChanged();
    update();
}

void QQuick3DDefaultMaterial::setEmissiveFactor(const QVector3D &emissiveFactor) {
    if (m_emissiveFactor == emissiveFactor)
        return;
    m_emissiveFactor = emissiveFactor;
    emit emissiveFactorChanged();
    update();
}

void QQuick3DDefaultMaterial::setEmissiveMap(QQuick3DTexture *emissiveMap) {
    if (m_emissiveMap == emissiveMap)
        return;
    m_emissiveMap = emissiveMap;
    emit emissiveMapChanged();
    update();
}

void QQuick3DDefaultMaterial::setSpecularAmount(float specularAmount) {
    if (m_specularAmount == specularAmount)
        return;
    m_specularAmount = specularAmount;
    emit specularAmountChanged();
    update();
}

void QQuick3DDefaultMaterial::setSpecularRoughness(float specularRoughness) {
    if (m_specularRoughness == specularRoughness)
        return;
    m_specularRoughness = specularRoughness;
    emit specularRoughnessChanged();
    update();
}

void QQuick3DDefaultMaterial::setOpacity(float opacity) {
    if (m_opacity == opacity)
        return;
    m_opacity = opacity;
    emit opacityChanged();
    update();
}

void QQuick3DDefaultMaterial::setVertexColorsEnabled(bool vertexColorsEnabled) {
    if (m_vertexColorsEnabled == vertexColorsEnabled)
        return;
    m_vertexColorsEnabled = vertexColorsEnabled;
    emit vertexColorsEnabledChanged();
    update();
}

#include "moc_qquick3dmaterial_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
