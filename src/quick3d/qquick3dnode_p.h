// MIT License - see LICENSE
#pragma once

// The scene types of Nt Quick 3D: Node, Model, the cameras and the lights, as QML sees them.

#include "qquick3dobject_p.h"

#include <QtCore/qpointer.h>
#include <QtCore/qurl.h>
#include <QtGui/qcolor.h>
#include <QtGui/qmatrix4x4.h>
#include <QtGui/qquaternion.h>
#include <QtGui/qvectornd.h>
#include <QtQml/qqmllist.h>
#include <QtQuick3D/qquick3dgeometry.h>
#include <QtQuick3D/qquick3dobject.h>

class QQuick3DMaterial;

class QQuick3DNode : public QQuick3DObject {
    Q_OBJECT
    Q_PROPERTY(float x READ x WRITE setX NOTIFY xChanged)
    Q_PROPERTY(float y READ y WRITE setY NOTIFY yChanged)
    Q_PROPERTY(float z READ z WRITE setZ NOTIFY zChanged)
    Q_PROPERTY(QQuaternion rotation READ rotation WRITE setRotation NOTIFY rotationChanged)
    Q_PROPERTY(QVector3D eulerRotation READ eulerRotation WRITE setEulerRotation NOTIFY eulerRotationChanged)
    Q_PROPERTY(QVector3D position READ position WRITE setPosition NOTIFY positionChanged)
    Q_PROPERTY(QVector3D scale READ scale WRITE setScale NOTIFY scaleChanged)
    Q_PROPERTY(QVector3D pivot READ pivot WRITE setPivot NOTIFY pivotChanged)
    Q_PROPERTY(float opacity READ localOpacity WRITE setLocalOpacity NOTIFY localOpacityChanged)
    Q_PROPERTY(bool visible READ visible WRITE setVisible NOTIFY visibleChanged)
    Q_PROPERTY(QVector3D forward READ forward NOTIFY forwardChanged)
    Q_PROPERTY(QVector3D up READ up NOTIFY upChanged)
    Q_PROPERTY(QVector3D right READ right NOTIFY rightChanged)
    Q_PROPERTY(QVector3D scenePosition READ scenePosition NOTIFY scenePositionChanged)
    Q_PROPERTY(QQuaternion sceneRotation READ sceneRotation NOTIFY sceneRotationChanged)
    Q_PROPERTY(QVector3D sceneScale READ sceneScale NOTIFY sceneScaleChanged)
    Q_PROPERTY(QMatrix4x4 sceneTransform READ sceneTransform NOTIFY sceneTransformChanged)

public:
    enum TransformSpace { LocalSpace, ParentSpace, SceneSpace };
    Q_ENUM(TransformSpace)

    explicit QQuick3DNode(QQuick3DNode *parent = nullptr);
    ~QQuick3DNode() override;

    float x() const { return m_position.x(); }
    float y() const { return m_position.y(); }
    float z() const { return m_position.z(); }
    QQuaternion rotation() const { return m_rotation; }
    QVector3D eulerRotation() const { return m_eulerRotation; }
    QVector3D position() const { return m_position; }
    QVector3D scale() const { return m_scale; }
    QVector3D pivot() const { return m_pivot; }
    float localOpacity() const { return m_opacity; }
    bool visible() const { return m_visible; }

    void setX(float x);
    void setY(float y);
    void setZ(float z);
    void setRotation(const QQuaternion &rotation);
    void setEulerRotation(const QVector3D &eulerRotation);
    void setPosition(const QVector3D &position);
    void setScale(const QVector3D &scale);
    void setPivot(const QVector3D &pivot);
    void setLocalOpacity(float opacity);
    void setVisible(bool visible);

    QVector3D forward() const;
    QVector3D up() const;
    QVector3D right() const;
    QVector3D scenePosition() const;
    QQuaternion sceneRotation() const;
    QVector3D sceneScale() const;
    QMatrix4x4 sceneTransform() const;

    // The transform from this node's coordinates to its parent's.
    QMatrix4x4 localTransform() const;
    // The nearest ancestor that is a node.
    QQuick3DNode *parentNode() const;

    Q_INVOKABLE void rotate(qreal degrees, const QVector3D &axis, QQuick3DNode::TransformSpace space);
    Q_INVOKABLE QVector3D mapPositionToScene(const QVector3D &localPosition) const;
    Q_INVOKABLE QVector3D mapPositionFromScene(const QVector3D &scenePosition) const;
    Q_INVOKABLE QVector3D mapPositionToNode(const QQuick3DNode *node, const QVector3D &localPosition) const;
    Q_INVOKABLE QVector3D mapPositionFromNode(const QQuick3DNode *node, const QVector3D &localPosition) const;
    Q_INVOKABLE QVector3D mapDirectionToScene(const QVector3D &localDirection) const;
    Q_INVOKABLE QVector3D mapDirectionFromScene(const QVector3D &sceneDirection) const;
    Q_INVOKABLE QVector3D mapDirectionToNode(const QQuick3DNode *node, const QVector3D &localDirection) const;
    Q_INVOKABLE QVector3D mapDirectionFromNode(const QQuick3DNode *node, const QVector3D &localDirection) const;

signals:
    void xChanged() { emitSignal(&QQuick3DNode::xChanged); }
    void yChanged() { emitSignal(&QQuick3DNode::yChanged); }
    void zChanged() { emitSignal(&QQuick3DNode::zChanged); }
    void rotationChanged() { emitSignal(&QQuick3DNode::rotationChanged); }
    void eulerRotationChanged() { emitSignal(&QQuick3DNode::eulerRotationChanged); }
    void positionChanged() { emitSignal(&QQuick3DNode::positionChanged); }
    void scaleChanged() { emitSignal(&QQuick3DNode::scaleChanged); }
    void pivotChanged() { emitSignal(&QQuick3DNode::pivotChanged); }
    void localOpacityChanged() { emitSignal(&QQuick3DNode::localOpacityChanged); }
    void visibleChanged() { emitSignal(&QQuick3DNode::visibleChanged); }
    void forwardChanged() { emitSignal(&QQuick3DNode::forwardChanged); }
    void upChanged() { emitSignal(&QQuick3DNode::upChanged); }
    void rightChanged() { emitSignal(&QQuick3DNode::rightChanged); }
    void scenePositionChanged() { emitSignal(&QQuick3DNode::scenePositionChanged); }
    void sceneRotationChanged() { emitSignal(&QQuick3DNode::sceneRotationChanged); }
    void sceneScaleChanged() { emitSignal(&QQuick3DNode::sceneScaleChanged); }
    void sceneTransformChanged() { emitSignal(&QQuick3DNode::sceneTransformChanged); }

private:
    // Tells this node and the nodes under it that their place in the scene moved.
    void sceneTransformMoved();

    QVector3D m_position;
    QQuaternion m_rotation;
    QVector3D m_eulerRotation;
    QVector3D m_scale = QVector3D(1, 1, 1);
    QVector3D m_pivot;
    float m_opacity = 1.0f;
    bool m_visible = true;
};

class QQuick3DModel : public QQuick3DNode {
    Q_OBJECT
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(QQuick3DGeometry *geometry READ geometry WRITE setGeometry NOTIFY geometryChanged)
    Q_PROPERTY(bool pickable READ pickable WRITE setPickable NOTIFY pickableChanged)
    Q_PROPERTY(bool castsShadows READ castsShadows WRITE setCastsShadows NOTIFY castsShadowsChanged)
    Q_PROPERTY(bool receivesShadows READ receivesShadows WRITE setReceivesShadows NOTIFY receivesShadowsChanged)
    Q_PROPERTY(QQmlListProperty<QQuick3DMaterial> materials READ materials NOTIFY materialsChanged)

public:
    explicit QQuick3DModel(QQuick3DNode *parent = nullptr);
    ~QQuick3DModel() override;

    QUrl source() const { return m_source; }
    void setSource(const QUrl &source);
    QQuick3DGeometry *geometry() const { return m_geometry; }
    void setGeometry(QQuick3DGeometry *geometry);
    bool pickable() const { return m_pickable; }
    void setPickable(bool pickable);
    bool castsShadows() const { return m_castsShadows; }
    void setCastsShadows(bool castsShadows);
    bool receivesShadows() const { return m_receivesShadows; }
    void setReceivesShadows(bool receivesShadows);
    QQmlListProperty<QQuick3DMaterial> materials();
    QList<QQuick3DMaterial *> materialList() const;

    // The mesh to draw: the geometry's, or the built-in one that source names. Null when there is none.
    QtQuick3DPrivate::MeshPtr mesh() const;

signals:
    void sourceChanged() { emitSignal(&QQuick3DModel::sourceChanged); }
    void geometryChanged() { emitSignal(&QQuick3DModel::geometryChanged); }
    void pickableChanged() { emitSignal(&QQuick3DModel::pickableChanged); }
    void castsShadowsChanged() { emitSignal(&QQuick3DModel::castsShadowsChanged); }
    void receivesShadowsChanged() { emitSignal(&QQuick3DModel::receivesShadowsChanged); }
    void materialsChanged() { emitSignal(&QQuick3DModel::materialsChanged); }

private:
    static void materialAppend(QQmlListProperty<QQuick3DMaterial> *list, QQuick3DMaterial *material);
    static qsizetype materialCount(QQmlListProperty<QQuick3DMaterial> *list);
    static QQuick3DMaterial *materialAt(QQmlListProperty<QQuick3DMaterial> *list, qsizetype index);
    static void materialClear(QQmlListProperty<QQuick3DMaterial> *list);

    QUrl m_source;
    QPointer<QQuick3DGeometry> m_geometry;
    bool m_pickable = false;
    bool m_castsShadows = true;
    bool m_receivesShadows = true;
    QList<QPointer<QQuick3DMaterial>> m_materials;
};

class QQuick3DCamera : public QQuick3DNode {
    Q_OBJECT
    Q_PROPERTY(bool frustumCullingEnabled READ frustumCullingEnabled WRITE setFrustumCullingEnabled NOTIFY
                   frustumCullingEnabledChanged)

public:
    explicit QQuick3DCamera(QQuick3DNode *parent = nullptr);
    ~QQuick3DCamera() override;

    bool frustumCullingEnabled() const { return m_frustumCullingEnabled; }
    void setFrustumCullingEnabled(bool frustumCullingEnabled);

    // The projection for a view of the given size, in pixels.
    virtual QMatrix4x4 projectionMatrix(const QSizeF &viewSize) const = 0;
    virtual bool isOrthographic() const { return false; }

    Q_INVOKABLE void lookAt(const QVector3D &scenePos);
    Q_INVOKABLE void lookAt(QQuick3DNode *node);
    Q_INVOKABLE QVector3D mapToViewport(const QVector3D &scenePos) const;
    Q_INVOKABLE QVector3D mapFromViewport(const QVector3D &viewportPos) const;

    // The size of the view that last drew with the camera, for mapToViewport() and mapFromViewport().
    void setViewSize(const QSizeF &size) const { m_viewSize = size; }

signals:
    void frustumCullingEnabledChanged() { emitSignal(&QQuick3DCamera::frustumCullingEnabledChanged); }

private:
    bool m_frustumCullingEnabled = false;
    mutable QSizeF m_viewSize;
};

class QQuick3DPerspectiveCamera : public QQuick3DCamera {
    Q_OBJECT
    Q_PROPERTY(float clipNear READ clipNear WRITE setClipNear NOTIFY clipNearChanged)
    Q_PROPERTY(float clipFar READ clipFar WRITE setClipFar NOTIFY clipFarChanged)
    Q_PROPERTY(float fieldOfView READ fieldOfView WRITE setFieldOfView NOTIFY fieldOfViewChanged)
    Q_PROPERTY(FieldOfViewOrientation fieldOfViewOrientation READ fieldOfViewOrientation WRITE setFieldOfViewOrientation
                   NOTIFY fieldOfViewOrientationChanged)

public:
    enum FieldOfViewOrientation { Vertical, Horizontal };
    Q_ENUM(FieldOfViewOrientation)

    explicit QQuick3DPerspectiveCamera(QQuick3DNode *parent = nullptr);
    ~QQuick3DPerspectiveCamera() override;

    float clipNear() const { return m_clipNear; }
    void setClipNear(float clipNear);
    float clipFar() const { return m_clipFar; }
    void setClipFar(float clipFar);
    float fieldOfView() const { return m_fieldOfView; }
    void setFieldOfView(float fieldOfView);
    FieldOfViewOrientation fieldOfViewOrientation() const { return m_fieldOfViewOrientation; }
    void setFieldOfViewOrientation(FieldOfViewOrientation fieldOfViewOrientation);
    QMatrix4x4 projectionMatrix(const QSizeF &viewSize) const override;

signals:
    void clipNearChanged() { emitSignal(&QQuick3DPerspectiveCamera::clipNearChanged); }
    void clipFarChanged() { emitSignal(&QQuick3DPerspectiveCamera::clipFarChanged); }
    void fieldOfViewChanged() { emitSignal(&QQuick3DPerspectiveCamera::fieldOfViewChanged); }
    void fieldOfViewOrientationChanged() { emitSignal(&QQuick3DPerspectiveCamera::fieldOfViewOrientationChanged); }

private:
    float m_clipNear = 10.0f;
    float m_clipFar = 10000.0f;
    float m_fieldOfView = 60.0f;
    FieldOfViewOrientation m_fieldOfViewOrientation = Vertical;
};

class QQuick3DOrthographicCamera : public QQuick3DCamera {
    Q_OBJECT
    Q_PROPERTY(float clipNear READ clipNear WRITE setClipNear NOTIFY clipNearChanged)
    Q_PROPERTY(float clipFar READ clipFar WRITE setClipFar NOTIFY clipFarChanged)
    Q_PROPERTY(float horizontalMagnification READ horizontalMagnification WRITE setHorizontalMagnification NOTIFY
                   horizontalMagnificationChanged)
    Q_PROPERTY(float verticalMagnification READ verticalMagnification WRITE setVerticalMagnification NOTIFY
                   verticalMagnificationChanged)

public:
    explicit QQuick3DOrthographicCamera(QQuick3DNode *parent = nullptr);
    ~QQuick3DOrthographicCamera() override;

    float clipNear() const { return m_clipNear; }
    void setClipNear(float clipNear);
    float clipFar() const { return m_clipFar; }
    void setClipFar(float clipFar);
    float horizontalMagnification() const { return m_horizontalMagnification; }
    void setHorizontalMagnification(float horizontalMagnification);
    float verticalMagnification() const { return m_verticalMagnification; }
    void setVerticalMagnification(float verticalMagnification);
    QMatrix4x4 projectionMatrix(const QSizeF &viewSize) const override;
    bool isOrthographic() const override { return true; }

signals:
    void clipNearChanged() { emitSignal(&QQuick3DOrthographicCamera::clipNearChanged); }
    void clipFarChanged() { emitSignal(&QQuick3DOrthographicCamera::clipFarChanged); }
    void horizontalMagnificationChanged() { emitSignal(&QQuick3DOrthographicCamera::horizontalMagnificationChanged); }
    void verticalMagnificationChanged() { emitSignal(&QQuick3DOrthographicCamera::verticalMagnificationChanged); }

private:
    float m_clipNear = 10.0f;
    float m_clipFar = 10000.0f;
    float m_horizontalMagnification = 1.0f;
    float m_verticalMagnification = 1.0f;
};

class QQuick3DCustomCamera : public QQuick3DCamera {
    Q_OBJECT
    Q_PROPERTY(QMatrix4x4 projection READ projection WRITE setProjection NOTIFY projectionChanged)

public:
    explicit QQuick3DCustomCamera(QQuick3DNode *parent = nullptr);
    ~QQuick3DCustomCamera() override;

    QMatrix4x4 projection() const { return m_projection; }
    void setProjection(const QMatrix4x4 &projection);
    QMatrix4x4 projectionMatrix(const QSizeF &viewSize) const override;

signals:
    void projectionChanged() { emitSignal(&QQuick3DCustomCamera::projectionChanged); }

private:
    QMatrix4x4 m_projection;
};

class QQuick3DAbstractLight : public QQuick3DNode {
    Q_OBJECT
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(QColor ambientColor READ ambientColor WRITE setAmbientColor NOTIFY ambientColorChanged)
    Q_PROPERTY(float brightness READ brightness WRITE setBrightness NOTIFY brightnessChanged)
    Q_PROPERTY(QQuick3DNode *scope READ scope WRITE setScope NOTIFY scopeChanged)
    Q_PROPERTY(bool castsShadow READ castsShadow WRITE setCastsShadow NOTIFY castsShadowChanged)
    Q_PROPERTY(float shadowBias READ shadowBias WRITE setShadowBias NOTIFY shadowBiasChanged)
    Q_PROPERTY(float shadowFactor READ shadowFactor WRITE setShadowFactor NOTIFY shadowFactorChanged)
    Q_PROPERTY(QSSGShadowMapQuality shadowMapQuality READ shadowMapQuality WRITE setShadowMapQuality NOTIFY
                   shadowMapQualityChanged)
    Q_PROPERTY(float shadowMapFar READ shadowMapFar WRITE setShadowMapFar NOTIFY shadowMapFarChanged)
    Q_PROPERTY(float shadowFilter READ shadowFilter WRITE setShadowFilter NOTIFY shadowFilterChanged)

public:
    enum QSSGShadowMapQuality {
        ShadowMapQualityLow,
        ShadowMapQualityMedium,
        ShadowMapQualityHigh,
        ShadowMapQualityVeryHigh,
        ShadowMapQualityUltra
    };
    Q_ENUM(QSSGShadowMapQuality)

    explicit QQuick3DAbstractLight(QQuick3DNode *parent = nullptr);
    ~QQuick3DAbstractLight() override;

    QColor color() const { return m_color; }
    void setColor(const QColor &color);
    QColor ambientColor() const { return m_ambientColor; }
    void setAmbientColor(const QColor &ambientColor);
    float brightness() const { return m_brightness; }
    void setBrightness(float brightness);
    QQuick3DNode *scope() const { return m_scope; }
    void setScope(QQuick3DNode *scope);
    bool castsShadow() const { return m_castsShadow; }
    void setCastsShadow(bool castsShadow);
    float shadowBias() const { return m_shadowBias; }
    void setShadowBias(float shadowBias);
    float shadowFactor() const { return m_shadowFactor; }
    void setShadowFactor(float shadowFactor);
    QSSGShadowMapQuality shadowMapQuality() const { return m_shadowMapQuality; }
    void setShadowMapQuality(QSSGShadowMapQuality shadowMapQuality);
    float shadowMapFar() const { return m_shadowMapFar; }
    void setShadowMapFar(float shadowMapFar);
    float shadowFilter() const { return m_shadowFilter; }
    void setShadowFilter(float shadowFilter);

    // The light as the renderer takes it, or false when it is off.
    virtual bool toLight(QtQuick3DPrivate::Light *light) const = 0;

signals:
    void colorChanged() { emitSignal(&QQuick3DAbstractLight::colorChanged); }
    void ambientColorChanged() { emitSignal(&QQuick3DAbstractLight::ambientColorChanged); }
    void brightnessChanged() { emitSignal(&QQuick3DAbstractLight::brightnessChanged); }
    void scopeChanged() { emitSignal(&QQuick3DAbstractLight::scopeChanged); }
    void castsShadowChanged() { emitSignal(&QQuick3DAbstractLight::castsShadowChanged); }
    void shadowBiasChanged() { emitSignal(&QQuick3DAbstractLight::shadowBiasChanged); }
    void shadowFactorChanged() { emitSignal(&QQuick3DAbstractLight::shadowFactorChanged); }
    void shadowMapQualityChanged() { emitSignal(&QQuick3DAbstractLight::shadowMapQualityChanged); }
    void shadowMapFarChanged() { emitSignal(&QQuick3DAbstractLight::shadowMapFarChanged); }
    void shadowFilterChanged() { emitSignal(&QQuick3DAbstractLight::shadowFilterChanged); }

protected:
    // Fills what all lights share.
    void fillCommon(QtQuick3DPrivate::Light *light) const;

private:
    QColor m_color = QColor(Qt::white);
    QColor m_ambientColor = QColor(Qt::black);
    float m_brightness = 1.0f;
    QPointer<QQuick3DNode> m_scope;
    bool m_castsShadow = false;
    float m_shadowBias = 10.0f;
    float m_shadowFactor = 75.0f;
    QSSGShadowMapQuality m_shadowMapQuality = ShadowMapQualityLow;
    float m_shadowMapFar = 5000.0f;
    float m_shadowFilter = 5.0f;
};

class QQuick3DDirectionalLight : public QQuick3DAbstractLight {
    Q_OBJECT

public:
    explicit QQuick3DDirectionalLight(QQuick3DNode *parent = nullptr);
    ~QQuick3DDirectionalLight() override;
    bool toLight(QtQuick3DPrivate::Light *light) const override;
};

class QQuick3DPointLight : public QQuick3DAbstractLight {
    Q_OBJECT
    Q_PROPERTY(float constantFade READ constantFade WRITE setConstantFade NOTIFY constantFadeChanged)
    Q_PROPERTY(float linearFade READ linearFade WRITE setLinearFade NOTIFY linearFadeChanged)
    Q_PROPERTY(float quadraticFade READ quadraticFade WRITE setQuadraticFade NOTIFY quadraticFadeChanged)

public:
    explicit QQuick3DPointLight(QQuick3DNode *parent = nullptr);
    ~QQuick3DPointLight() override;

    float constantFade() const { return m_constantFade; }
    void setConstantFade(float constantFade);
    float linearFade() const { return m_linearFade; }
    void setLinearFade(float linearFade);
    float quadraticFade() const { return m_quadraticFade; }
    void setQuadraticFade(float quadraticFade);
    bool toLight(QtQuick3DPrivate::Light *light) const override;

signals:
    void constantFadeChanged() { emitSignal(&QQuick3DPointLight::constantFadeChanged); }
    void linearFadeChanged() { emitSignal(&QQuick3DPointLight::linearFadeChanged); }
    void quadraticFadeChanged() { emitSignal(&QQuick3DPointLight::quadraticFadeChanged); }

private:
    float m_constantFade = 1.0f;
    float m_linearFade = 0.0f;
    float m_quadraticFade = 1.0f;
};

class QQuick3DSpotLight : public QQuick3DAbstractLight {
    Q_OBJECT
    Q_PROPERTY(float constantFade READ constantFade WRITE setConstantFade NOTIFY constantFadeChanged)
    Q_PROPERTY(float linearFade READ linearFade WRITE setLinearFade NOTIFY linearFadeChanged)
    Q_PROPERTY(float quadraticFade READ quadraticFade WRITE setQuadraticFade NOTIFY quadraticFadeChanged)
    Q_PROPERTY(float coneAngle READ coneAngle WRITE setConeAngle NOTIFY coneAngleChanged)
    Q_PROPERTY(float innerConeAngle READ innerConeAngle WRITE setInnerConeAngle NOTIFY innerConeAngleChanged)

public:
    explicit QQuick3DSpotLight(QQuick3DNode *parent = nullptr);
    ~QQuick3DSpotLight() override;

    float constantFade() const { return m_constantFade; }
    void setConstantFade(float constantFade);
    float linearFade() const { return m_linearFade; }
    void setLinearFade(float linearFade);
    float quadraticFade() const { return m_quadraticFade; }
    void setQuadraticFade(float quadraticFade);
    float coneAngle() const { return m_coneAngle; }
    void setConeAngle(float coneAngle);
    float innerConeAngle() const { return m_innerConeAngle; }
    void setInnerConeAngle(float innerConeAngle);
    bool toLight(QtQuick3DPrivate::Light *light) const override;

signals:
    void constantFadeChanged() { emitSignal(&QQuick3DSpotLight::constantFadeChanged); }
    void linearFadeChanged() { emitSignal(&QQuick3DSpotLight::linearFadeChanged); }
    void quadraticFadeChanged() { emitSignal(&QQuick3DSpotLight::quadraticFadeChanged); }
    void coneAngleChanged() { emitSignal(&QQuick3DSpotLight::coneAngleChanged); }
    void innerConeAngleChanged() { emitSignal(&QQuick3DSpotLight::innerConeAngleChanged); }

private:
    float m_constantFade = 1.0f;
    float m_linearFade = 0.0f;
    float m_quadraticFade = 1.0f;
    float m_coneAngle = 40.0f;
    float m_innerConeAngle = 30.0f;
};
