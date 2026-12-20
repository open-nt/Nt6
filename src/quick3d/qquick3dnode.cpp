// MIT License - see LICENSE
#include "qquick3dmaterial_p.h"
#include "qquick3dnode_p.h"

#include <QtCore/qmath.h>

#include <cmath>

QQuick3DNode::QQuick3DNode(QQuick3DNode *parent) : QQuick3DObject(parent) {
    connect(this, &QQuick3DObject::parentChanged, this, [this] { sceneTransformMoved(); });
}

QQuick3DNode::~QQuick3DNode() = default;

void QQuick3DNode::setX(float x) { setPosition(QVector3D(x, m_position.y(), m_position.z())); }

void QQuick3DNode::setY(float y) { setPosition(QVector3D(m_position.x(), y, m_position.z())); }

void QQuick3DNode::setZ(float z) { setPosition(QVector3D(m_position.x(), m_position.y(), z)); }

void QQuick3DNode::setPosition(const QVector3D &position) {
    if (m_position == position)
        return;
    const QVector3D old = m_position;
    m_position = position;
    if (old.x() != position.x())
        emit xChanged();
    if (old.y() != position.y())
        emit yChanged();
    if (old.z() != position.z())
        emit zChanged();
    emit positionChanged();
    sceneTransformMoved();
    update();
}

void QQuick3DNode::setRotation(const QQuaternion &rotation) {
    if (m_rotation == rotation)
        return;
    m_rotation = rotation;
    const QVector3D euler = rotation.toEulerAngles();
    if (euler != m_eulerRotation) {
        m_eulerRotation = euler;
        emit eulerRotationChanged();
    }
    emit rotationChanged();
    sceneTransformMoved();
    update();
}

void QQuick3DNode::setEulerRotation(const QVector3D &eulerRotation) {
    if (m_eulerRotation == eulerRotation)
        return;
    m_eulerRotation = eulerRotation;
    m_rotation = QQuaternion::fromEulerAngles(eulerRotation);
    emit eulerRotationChanged();
    emit rotationChanged();
    sceneTransformMoved();
    update();
}

void QQuick3DNode::setScale(const QVector3D &scale) {
    if (m_scale == scale)
        return;
    m_scale = scale;
    emit scaleChanged();
    sceneTransformMoved();
    update();
}

void QQuick3DNode::setPivot(const QVector3D &pivot) {
    if (m_pivot == pivot)
        return;
    m_pivot = pivot;
    emit pivotChanged();
    sceneTransformMoved();
    update();
}

void QQuick3DNode::setLocalOpacity(float opacity) {
    opacity = std::min(1.0f, std::max(0.0f, opacity));
    if (m_opacity == opacity)
        return;
    m_opacity = opacity;
    emit localOpacityChanged();
    update();
}

void QQuick3DNode::setVisible(bool visible) {
    if (m_visible == visible)
        return;
    m_visible = visible;
    emit visibleChanged();
    update();
}

QQuick3DNode *QQuick3DNode::parentNode() const {
    for (QQuick3DObject *p = parentItem(); p; p = p->parentItem()) {
        if (auto *node = qobject_cast<QQuick3DNode *>(p))
            return node;
    }
    return nullptr;
}

QMatrix4x4 QQuick3DNode::localTransform() const {
    QMatrix4x4 m;
    m.translate(m_position);
    m.rotate(m_rotation);
    m.scale(m_scale);
    m.translate(-m_pivot);
    return m;
}

QMatrix4x4 QQuick3DNode::sceneTransform() const {
    const QQuick3DNode *parent = parentNode();
    return parent ? parent->sceneTransform() * localTransform() : localTransform();
}

QQuaternion QQuick3DNode::sceneRotation() const {
    const QQuick3DNode *parent = parentNode();
    return parent ? parent->sceneRotation() * m_rotation : m_rotation;
}

QVector3D QQuick3DNode::sceneScale() const {
    const QQuick3DNode *parent = parentNode();
    return parent ? parent->sceneScale() * m_scale : m_scale;
}

QVector3D QQuick3DNode::scenePosition() const { return sceneTransform().map(QVector3D()); }

QVector3D QQuick3DNode::forward() const { return mapDirectionToScene(QVector3D(0, 0, -1)).normalized(); }

QVector3D QQuick3DNode::up() const { return mapDirectionToScene(QVector3D(0, 1, 0)).normalized(); }

QVector3D QQuick3DNode::right() const { return mapDirectionToScene(QVector3D(1, 0, 0)).normalized(); }

void QQuick3DNode::rotate(qreal degrees, const QVector3D &axis, QQuick3DNode::TransformSpace space) {
    const QQuaternion q = QQuaternion::fromAxisAndAngle(axis.normalized(), static_cast<float>(degrees));
    switch (space) {
    case LocalSpace:
        setRotation((m_rotation * q).normalized());
        break;
    case ParentSpace:
        setRotation((q * m_rotation).normalized());
        break;
    case SceneSpace: {
        const QQuick3DNode *parent = parentNode();
        const QQuaternion parentRotation = parent ? parent->sceneRotation() : QQuaternion();
        setRotation((parentRotation.inverted() * q * parentRotation * m_rotation).normalized());
        break;
    }
    }
}

QVector3D QQuick3DNode::mapPositionToScene(const QVector3D &localPosition) const {
    return sceneTransform().map(localPosition);
}

QVector3D QQuick3DNode::mapPositionFromScene(const QVector3D &scenePosition) const {
    return sceneTransform().inverted().map(scenePosition);
}

QVector3D QQuick3DNode::mapPositionToNode(const QQuick3DNode *node, const QVector3D &localPosition) const {
    const QVector3D scene = mapPositionToScene(localPosition);
    return node ? node->mapPositionFromScene(scene) : scene;
}

QVector3D QQuick3DNode::mapPositionFromNode(const QQuick3DNode *node, const QVector3D &localPosition) const {
    return mapPositionFromScene(node ? node->mapPositionToScene(localPosition) : localPosition);
}

QVector3D QQuick3DNode::mapDirectionToScene(const QVector3D &localDirection) const {
    return sceneRotation().rotatedVector(localDirection);
}

QVector3D QQuick3DNode::mapDirectionFromScene(const QVector3D &sceneDirection) const {
    return sceneRotation().inverted().rotatedVector(sceneDirection);
}

QVector3D QQuick3DNode::mapDirectionToNode(const QQuick3DNode *node, const QVector3D &localDirection) const {
    const QVector3D scene = mapDirectionToScene(localDirection);
    return node ? node->mapDirectionFromScene(scene) : scene;
}

QVector3D QQuick3DNode::mapDirectionFromNode(const QQuick3DNode *node, const QVector3D &localDirection) const {
    return mapDirectionFromScene(node ? node->mapDirectionToScene(localDirection) : localDirection);
}

void QQuick3DNode::sceneTransformMoved() {
    emit sceneTransformChanged();
    emit scenePositionChanged();
    emit sceneRotationChanged();
    emit sceneScaleChanged();
    emit forwardChanged();
    emit upChanged();
    emit rightChanged();
    for (QQuick3DObject *child : childItems()) {
        if (auto *node = qobject_cast<QQuick3DNode *>(child))
            node->sceneTransformMoved();
    }
}

QQuick3DModel::QQuick3DModel(QQuick3DNode *parent) : QQuick3DNode(parent) {}

QQuick3DModel::~QQuick3DModel() = default;

QQmlListProperty<QQuick3DMaterial> QQuick3DModel::materials() {
    return QQmlListProperty<QQuick3DMaterial>(this, nullptr, materialAppend, materialCount, materialAt, materialClear);
}

QList<QQuick3DMaterial *> QQuick3DModel::materialList() const {
    QList<QQuick3DMaterial *> list;
    for (const QPointer<QQuick3DMaterial> &m : m_materials)
        list.append(m.data());
    return list;
}

void QQuick3DModel::materialAppend(QQmlListProperty<QQuick3DMaterial> *list, QQuick3DMaterial *material) {
    auto *model = static_cast<QQuick3DModel *>(list->object);
    auto *m = qobject_cast<QQuick3DMaterial *>(static_cast<QObject *>(material));
    if (!m)
        return;
    if (!m->parent())
        m->setParent(model);
    model->m_materials.append(m);
    emit model->materialsChanged();
    model->update();
}

qsizetype QQuick3DModel::materialCount(QQmlListProperty<QQuick3DMaterial> *list) {
    return static_cast<QQuick3DModel *>(list->object)->m_materials.size();
}

QQuick3DMaterial *QQuick3DModel::materialAt(QQmlListProperty<QQuick3DMaterial> *list, qsizetype index) {
    return static_cast<QQuick3DModel *>(list->object)->m_materials.value(index).data();
}

void QQuick3DModel::materialClear(QQmlListProperty<QQuick3DMaterial> *list) {
    auto *model = static_cast<QQuick3DModel *>(list->object);
    if (model->m_materials.isEmpty())
        return;
    model->m_materials.clear();
    emit model->materialsChanged();
    model->update();
}

QtQuick3DPrivate::MeshPtr QQuick3DModel::mesh() const {
    if (m_geometry)
        return QtQuick3DPrivate::geometryMesh(m_geometry);
    if (m_source.isEmpty())
        return QtQuick3DPrivate::MeshPtr();
    // "#Cube" comes resolved against the document ("file:///app/main.qml#Cube"): the fragment names the mesh.
    if (m_source.hasFragment())
        return QtQuick3DPrivate::builtinMesh(QLatin1Char('#') + m_source.fragment());
    return QtQuick3DPrivate::builtinMesh(m_source.toString());
}

QQuick3DCamera::QQuick3DCamera(QQuick3DNode *parent) : QQuick3DNode(parent) {}

QQuick3DCamera::~QQuick3DCamera() = default;

void QQuick3DCamera::lookAt(const QVector3D &scenePos) {
    const QVector3D direction = scenePos - scenePosition();
    if (direction.isNull())
        return;
    // The camera looks down its negative z axis.
    const QQuaternion sceneRot = QQuaternion::fromDirection(-direction.normalized(), QVector3D(0, 1, 0));
    const QQuick3DNode *parent = parentNode();
    const QQuaternion parentRotation = parent ? parent->sceneRotation() : QQuaternion();
    setRotation((parentRotation.inverted() * sceneRot).normalized());
}

void QQuick3DCamera::lookAt(QQuick3DNode *node) {
    if (node)
        lookAt(node->scenePosition());
}

QVector3D QQuick3DCamera::mapToViewport(const QVector3D &scenePos) const {
    const QSizeF size(m_viewSize.isEmpty() ? QSizeF(1, 1) : m_viewSize);
    const QMatrix4x4 viewProjection = projectionMatrix(size) * sceneTransform().inverted();
    const QVector4D clip = viewProjection.map(QVector4D(scenePos, 1));
    if (clip.w() == 0)
        return QVector3D();
    const QVector3D ndc = clip.toVector3D() / clip.w();
    const float distance = isOrthographic() ? QVector3D::dotProduct(scenePos - scenePosition(), forward())
                                            : (scenePos - scenePosition()).length();
    return QVector3D(ndc.x() * 0.5f + 0.5f, 0.5f - ndc.y() * 0.5f, distance);
}

QVector3D QQuick3DCamera::mapFromViewport(const QVector3D &viewportPos) const {
    const QSizeF size(m_viewSize.isEmpty() ? QSizeF(1, 1) : m_viewSize);
    const QMatrix4x4 inverse = (projectionMatrix(size) * sceneTransform().inverted()).inverted();
    const float x = viewportPos.x() * 2.0f - 1.0f;
    const float y = 1.0f - viewportPos.y() * 2.0f;
    const QVector4D nearPoint = inverse.map(QVector4D(x, y, -1, 1));
    const QVector4D farPoint = inverse.map(QVector4D(x, y, 1, 1));
    if (nearPoint.w() == 0 || farPoint.w() == 0)
        return QVector3D();
    const QVector3D n = nearPoint.toVector3D() / nearPoint.w();
    const QVector3D f = farPoint.toVector3D() / farPoint.w();
    const QVector3D direction = (f - n).normalized();
    if (isOrthographic())
        return n + direction * (viewportPos.z() - QVector3D::dotProduct(n - scenePosition(), forward()));
    const QVector3D fromEye = (n - scenePosition()).normalized();
    return scenePosition() + fromEye * viewportPos.z();
}

QQuick3DPerspectiveCamera::QQuick3DPerspectiveCamera(QQuick3DNode *parent) : QQuick3DCamera(parent) {}

QQuick3DPerspectiveCamera::~QQuick3DPerspectiveCamera() = default;

QMatrix4x4 QQuick3DPerspectiveCamera::projectionMatrix(const QSizeF &viewSize) const {
    const float aspect = viewSize.height() > 0 ? static_cast<float>(viewSize.width() / viewSize.height()) : 1.0f;
    float fov = m_fieldOfView;
    if (m_fieldOfViewOrientation == Horizontal && aspect > 0) {
        const float half = qDegreesToRadians(m_fieldOfView) / 2.0f;
        fov = qRadiansToDegrees(2.0f * std::atan(std::tan(half) / aspect));
    }
    QMatrix4x4 m;
    m.perspective(fov, aspect, m_clipNear, m_clipFar);
    return m;
}

QQuick3DOrthographicCamera::QQuick3DOrthographicCamera(QQuick3DNode *parent) : QQuick3DCamera(parent) {}

QQuick3DOrthographicCamera::~QQuick3DOrthographicCamera() = default;

QMatrix4x4 QQuick3DOrthographicCamera::projectionMatrix(const QSizeF &viewSize) const {
    const float hm = m_horizontalMagnification > 0 ? m_horizontalMagnification : 1.0f;
    const float vm = m_verticalMagnification > 0 ? m_verticalMagnification : 1.0f;
    const float w = static_cast<float>(viewSize.width()) / 2.0f / hm;
    const float h = static_cast<float>(viewSize.height()) / 2.0f / vm;
    QMatrix4x4 m;
    m.ortho(-w, w, -h, h, m_clipNear, m_clipFar);
    return m;
}

QQuick3DCustomCamera::QQuick3DCustomCamera(QQuick3DNode *parent) : QQuick3DCamera(parent) {}

QQuick3DCustomCamera::~QQuick3DCustomCamera() = default;

QMatrix4x4 QQuick3DCustomCamera::projectionMatrix(const QSizeF &) const { return m_projection; }

QQuick3DAbstractLight::QQuick3DAbstractLight(QQuick3DNode *parent) : QQuick3DNode(parent) {}

QQuick3DAbstractLight::~QQuick3DAbstractLight() = default;

void QQuick3DAbstractLight::fillCommon(QtQuick3DPrivate::Light *light) const {
    light->color = QtQuick3DPrivate::linearColor(m_color) * std::max(0.0f, m_brightness);
    light->ambient = QtQuick3DPrivate::linearColor(m_ambientColor);
    light->position = scenePosition();
    light->direction = forward();
}

QQuick3DDirectionalLight::QQuick3DDirectionalLight(QQuick3DNode *parent) : QQuick3DAbstractLight(parent) {}

QQuick3DDirectionalLight::~QQuick3DDirectionalLight() = default;

bool QQuick3DDirectionalLight::toLight(QtQuick3DPrivate::Light *light) const {
    fillCommon(light);
    light->type = QtQuick3DPrivate::Light::Directional;
    return true;
}

QQuick3DPointLight::QQuick3DPointLight(QQuick3DNode *parent) : QQuick3DAbstractLight(parent) {}

QQuick3DPointLight::~QQuick3DPointLight() = default;

// Qt Quick 3D's fades are for scenes measured in centimetres.
bool QQuick3DPointLight::toLight(QtQuick3DPrivate::Light *light) const {
    fillCommon(light);
    light->type = QtQuick3DPrivate::Light::Point;
    light->constantFade = m_constantFade;
    light->linearFade = m_linearFade * 0.01f;
    light->quadraticFade = m_quadraticFade * 0.0001f;
    return true;
}

QQuick3DSpotLight::QQuick3DSpotLight(QQuick3DNode *parent) : QQuick3DAbstractLight(parent) {}

QQuick3DSpotLight::~QQuick3DSpotLight() = default;

bool QQuick3DSpotLight::toLight(QtQuick3DPrivate::Light *light) const {
    fillCommon(light);
    light->type = QtQuick3DPrivate::Light::Spot;
    light->constantFade = m_constantFade;
    light->linearFade = m_linearFade * 0.01f;
    light->quadraticFade = m_quadraticFade * 0.0001f;
    const float outer = std::min(180.0f, std::max(0.0f, m_coneAngle));
    const float inner = std::min(outer, std::max(0.0f, m_innerConeAngle));
    light->cosOuter = std::cos(qDegreesToRadians(outer) / 2.0f);
    light->cosInner = std::cos(qDegreesToRadians(inner) / 2.0f);
    return true;
}
void QQuick3DModel::setSource(const QUrl &source) {
    if (m_source == source)
        return;
    m_source = source;
    emit sourceChanged();
    update();
}

void QQuick3DModel::setGeometry(QQuick3DGeometry *geometry) {
    if (m_geometry == geometry)
        return;
    m_geometry = geometry;
    emit geometryChanged();
    update();
}

void QQuick3DModel::setPickable(bool pickable) {
    if (m_pickable == pickable)
        return;
    m_pickable = pickable;
    emit pickableChanged();
    update();
}

void QQuick3DModel::setCastsShadows(bool castsShadows) {
    if (m_castsShadows == castsShadows)
        return;
    m_castsShadows = castsShadows;
    emit castsShadowsChanged();
    update();
}

void QQuick3DModel::setReceivesShadows(bool receivesShadows) {
    if (m_receivesShadows == receivesShadows)
        return;
    m_receivesShadows = receivesShadows;
    emit receivesShadowsChanged();
    update();
}

void QQuick3DCamera::setFrustumCullingEnabled(bool frustumCullingEnabled) {
    if (m_frustumCullingEnabled == frustumCullingEnabled)
        return;
    m_frustumCullingEnabled = frustumCullingEnabled;
    emit frustumCullingEnabledChanged();
    update();
}

void QQuick3DPerspectiveCamera::setClipNear(float clipNear) {
    if (m_clipNear == clipNear)
        return;
    m_clipNear = clipNear;
    emit clipNearChanged();
    update();
}

void QQuick3DPerspectiveCamera::setClipFar(float clipFar) {
    if (m_clipFar == clipFar)
        return;
    m_clipFar = clipFar;
    emit clipFarChanged();
    update();
}

void QQuick3DPerspectiveCamera::setFieldOfView(float fieldOfView) {
    if (m_fieldOfView == fieldOfView)
        return;
    m_fieldOfView = fieldOfView;
    emit fieldOfViewChanged();
    update();
}

void QQuick3DPerspectiveCamera::setFieldOfViewOrientation(FieldOfViewOrientation fieldOfViewOrientation) {
    if (m_fieldOfViewOrientation == fieldOfViewOrientation)
        return;
    m_fieldOfViewOrientation = fieldOfViewOrientation;
    emit fieldOfViewOrientationChanged();
    update();
}

void QQuick3DOrthographicCamera::setClipNear(float clipNear) {
    if (m_clipNear == clipNear)
        return;
    m_clipNear = clipNear;
    emit clipNearChanged();
    update();
}

void QQuick3DOrthographicCamera::setClipFar(float clipFar) {
    if (m_clipFar == clipFar)
        return;
    m_clipFar = clipFar;
    emit clipFarChanged();
    update();
}

void QQuick3DOrthographicCamera::setHorizontalMagnification(float horizontalMagnification) {
    if (m_horizontalMagnification == horizontalMagnification)
        return;
    m_horizontalMagnification = horizontalMagnification;
    emit horizontalMagnificationChanged();
    update();
}

void QQuick3DOrthographicCamera::setVerticalMagnification(float verticalMagnification) {
    if (m_verticalMagnification == verticalMagnification)
        return;
    m_verticalMagnification = verticalMagnification;
    emit verticalMagnificationChanged();
    update();
}

void QQuick3DCustomCamera::setProjection(const QMatrix4x4 &projection) {
    if (m_projection == projection)
        return;
    m_projection = projection;
    emit projectionChanged();
    update();
}

void QQuick3DAbstractLight::setColor(const QColor &color) {
    if (m_color == color)
        return;
    m_color = color;
    emit colorChanged();
    update();
}

void QQuick3DAbstractLight::setAmbientColor(const QColor &ambientColor) {
    if (m_ambientColor == ambientColor)
        return;
    m_ambientColor = ambientColor;
    emit ambientColorChanged();
    update();
}

void QQuick3DAbstractLight::setBrightness(float brightness) {
    if (m_brightness == brightness)
        return;
    m_brightness = brightness;
    emit brightnessChanged();
    update();
}

void QQuick3DAbstractLight::setScope(QQuick3DNode *scope) {
    if (m_scope == scope)
        return;
    m_scope = scope;
    emit scopeChanged();
    update();
}

void QQuick3DAbstractLight::setCastsShadow(bool castsShadow) {
    if (m_castsShadow == castsShadow)
        return;
    m_castsShadow = castsShadow;
    emit castsShadowChanged();
    update();
}

void QQuick3DAbstractLight::setShadowBias(float shadowBias) {
    if (m_shadowBias == shadowBias)
        return;
    m_shadowBias = shadowBias;
    emit shadowBiasChanged();
    update();
}

void QQuick3DAbstractLight::setShadowFactor(float shadowFactor) {
    if (m_shadowFactor == shadowFactor)
        return;
    m_shadowFactor = shadowFactor;
    emit shadowFactorChanged();
    update();
}

void QQuick3DAbstractLight::setShadowMapQuality(QSSGShadowMapQuality shadowMapQuality) {
    if (m_shadowMapQuality == shadowMapQuality)
        return;
    m_shadowMapQuality = shadowMapQuality;
    emit shadowMapQualityChanged();
    update();
}

void QQuick3DAbstractLight::setShadowMapFar(float shadowMapFar) {
    if (m_shadowMapFar == shadowMapFar)
        return;
    m_shadowMapFar = shadowMapFar;
    emit shadowMapFarChanged();
    update();
}

void QQuick3DAbstractLight::setShadowFilter(float shadowFilter) {
    if (m_shadowFilter == shadowFilter)
        return;
    m_shadowFilter = shadowFilter;
    emit shadowFilterChanged();
    update();
}

void QQuick3DPointLight::setConstantFade(float constantFade) {
    if (m_constantFade == constantFade)
        return;
    m_constantFade = constantFade;
    emit constantFadeChanged();
    update();
}

void QQuick3DPointLight::setLinearFade(float linearFade) {
    if (m_linearFade == linearFade)
        return;
    m_linearFade = linearFade;
    emit linearFadeChanged();
    update();
}

void QQuick3DPointLight::setQuadraticFade(float quadraticFade) {
    if (m_quadraticFade == quadraticFade)
        return;
    m_quadraticFade = quadraticFade;
    emit quadraticFadeChanged();
    update();
}

void QQuick3DSpotLight::setConstantFade(float constantFade) {
    if (m_constantFade == constantFade)
        return;
    m_constantFade = constantFade;
    emit constantFadeChanged();
    update();
}

void QQuick3DSpotLight::setLinearFade(float linearFade) {
    if (m_linearFade == linearFade)
        return;
    m_linearFade = linearFade;
    emit linearFadeChanged();
    update();
}

void QQuick3DSpotLight::setQuadraticFade(float quadraticFade) {
    if (m_quadraticFade == quadraticFade)
        return;
    m_quadraticFade = quadraticFade;
    emit quadraticFadeChanged();
    update();
}

void QQuick3DSpotLight::setConeAngle(float coneAngle) {
    if (m_coneAngle == coneAngle)
        return;
    m_coneAngle = coneAngle;
    emit coneAngleChanged();
    update();
}

void QQuick3DSpotLight::setInnerConeAngle(float innerConeAngle) {
    if (m_innerConeAngle == innerConeAngle)
        return;
    m_innerConeAngle = innerConeAngle;
    emit innerConeAngleChanged();
    update();
}

#include "moc_qquick3dnode_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
