// MIT License - see LICENSE
#include "qquick3dmaterial_p.h"
#include "qquick3dviewport_p.h"
#include "qsgpainternode_p.h"

#include <QtCore/qhash.h>
#include <QtGltf/qgltfdocument.h>
#include <QtQuick/qquickwindow.h>

#include <cmath>

QQuick3DSceneEnvironment::QQuick3DSceneEnvironment(QQuick3DObject *parent) : QQuick3DObject(parent) {}

QQuick3DSceneEnvironment::~QQuick3DSceneEnvironment() = default;

QQuick3DPickResult::QQuick3DPickResult(QQuick3DModel *model, const QtQuick3DPrivate::Hit &hit)
    : m_objectHit(model), m_distance(hit.distance), m_uv(hit.uv), m_scenePosition(hit.scenePosition),
      m_position(hit.position), m_normal(hit.normal), m_sceneNormal(hit.sceneNormal) {}

QQuick3DViewport::QQuick3DViewport(QQuickItem *parent) : QQuickItem(parent) {
    setFlag(ItemHasContents);
    m_sceneRoot = new QQuick3DNode;
    m_sceneRoot->setParent(this);
    m_defaultEnvironment = new QQuick3DSceneEnvironment;
    m_defaultEnvironment->setParent(this);
    QtQuick3DPrivate::registerViewport(this);
}

QQuick3DViewport::~QQuick3DViewport() { QtQuick3DPrivate::unregisterViewport(this); }

QQmlListProperty<QObject> QQuick3DViewport::data() {
    return QQmlListProperty<QObject>(this, nullptr, dataAppend, dataCount, dataAt, dataClear);
}

void QQuick3DViewport::dataAppend(QQmlListProperty<QObject> *list, QObject *object) {
    auto *view = static_cast<QQuick3DViewport *>(list->object);
    if (!object)
        return;
    if (auto *object3d = qobject_cast<QQuick3DObject *>(object)) {
        QtQuick3DPrivate::adoptChild(view->m_sceneRoot, object3d);
    } else if (auto *item = qobject_cast<QQuickItem *>(object)) {
        item->setParentItem(view);
        if (!item->parent())
            item->setParent(view);
    } else if (!object->parent()) {
        object->setParent(view);
    }
    view->m_data.append(object);
    view->markDirty();
}

qsizetype QQuick3DViewport::dataCount(QQmlListProperty<QObject> *list) {
    return static_cast<QQuick3DViewport *>(list->object)->m_data.size();
}

QObject *QQuick3DViewport::dataAt(QQmlListProperty<QObject> *list, qsizetype index) {
    return static_cast<QQuick3DViewport *>(list->object)->m_data.value(index);
}

void QQuick3DViewport::dataClear(QQmlListProperty<QObject> *list) {
    auto *view = static_cast<QQuick3DViewport *>(list->object);
    for (QObject *object : std::as_const(view->m_data)) {
        if (auto *object3d = qobject_cast<QQuick3DObject *>(object))
            object3d->setParentItem(nullptr);
    }
    view->m_data.clear();
    view->markDirty();
}

QQuick3DCamera *QQuick3DViewport::camera() const { return m_camera; }

void QQuick3DViewport::setCamera(QQuick3DCamera *camera) {
    if (m_camera == camera)
        return;
    m_camera = camera;
    emit cameraChanged();
    markDirty();
}

QQuick3DSceneEnvironment *QQuick3DViewport::environment() const {
    return m_environment ? m_environment.data() : m_defaultEnvironment;
}

void QQuick3DViewport::setEnvironment(QQuick3DSceneEnvironment *environment) {
    if (m_environment == environment)
        return;
    m_environment = environment;
    if (environment && !environment->parent())
        environment->setParent(this);
    emit environmentChanged();
    markDirty();
}

void QQuick3DViewport::setImportScene(QQuick3DNode *scene) {
    if (m_importScene == scene)
        return;
    m_importScene = scene;
    emit importSceneChanged();
    markDirty();
}

void QQuick3DViewport::setRenderMode(RenderMode mode) {
    if (m_renderMode == mode)
        return;
    m_renderMode = mode;
    emit renderModeChanged();
}

void QQuick3DViewport::markDirty() {
    m_dirty = true;
    update();
}

void QQuick3DViewport::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size())
        markDirty();
}

namespace {

QQuick3DCamera *findCamera(QQuick3DObject *object) {
    if (!object)
        return nullptr;
    if (auto *camera = qobject_cast<QQuick3DCamera *>(object))
        return camera;
    for (QQuick3DObject *child : object->childItems()) {
        if (QQuick3DCamera *camera = findCamera(child))
            return camera;
    }
    return nullptr;
}

QtQuick3DPrivate::Material defaultMaterial() {
    QtQuick3DPrivate::Material m;
    m.specularAmount = 0.0f;
    return m;
}

} // namespace

QQuick3DCamera *QQuick3DViewport::activeCamera() const {
    if (m_camera)
        return m_camera;
    if (QQuick3DCamera *camera = findCamera(m_sceneRoot))
        return camera;
    return findCamera(m_importScene);
}

QQuick3DViewport::Built QQuick3DViewport::build(const QSizeF &size) const {
    Built built;
    QtQuick3DPrivate::Scene &scene = built.scene;
    const QQuick3DSceneEnvironment *env = environment();
    if (env->backgroundMode() == QQuick3DSceneEnvironment::Color)
        scene.clearColor = env->clearColor();
    switch (env->tonemapMode()) {
    case QQuick3DSceneEnvironment::TonemapModeNone:
        scene.tonemap = QtQuick3DPrivate::Scene::TonemapNone;
        break;
    case QQuick3DSceneEnvironment::TonemapModeAces:
    case QQuick3DSceneEnvironment::TonemapModeHejlDawson:
    case QQuick3DSceneEnvironment::TonemapModeFilmic:
        scene.tonemap = QtQuick3DPrivate::Scene::TonemapAces;
        break;
    case QQuick3DSceneEnvironment::TonemapModeLinear:
        break;
    }
    if (env->antialiasingMode() != QQuick3DSceneEnvironment::NoAA) {
        switch (env->antialiasingQuality()) {
        case QQuick3DSceneEnvironment::Medium:
            scene.supersample = 1.5f;
            break;
        case QQuick3DSceneEnvironment::High:
            scene.supersample = 2.0f;
            break;
        case QQuick3DSceneEnvironment::VeryHigh:
            scene.supersample = 3.0f;
            break;
        }
    }
    QQuick3DCamera *camera = activeCamera();
    if (!camera || size.isEmpty())
        return built;
    camera->setViewSize(size);
    const QMatrix4x4 cameraTransform = camera->sceneTransform();
    scene.camera.view = cameraTransform.inverted();
    scene.camera.projection = camera->projectionMatrix(size);
    scene.camera.position = cameraTransform.map(QVector3D());
    scene.camera.orthographic = camera->isOrthographic();

    std::function<void(QQuick3DObject *, const QMatrix4x4 &, float)> visit;
    visit = [&](QQuick3DObject *object, const QMatrix4x4 &parentWorld, float parentOpacity) {
        QMatrix4x4 world = parentWorld;
        float opacity = parentOpacity;
        if (auto *node = qobject_cast<QQuick3DNode *>(object)) {
            if (!node->visible())
                return;
            world = parentWorld * node->localTransform();
            opacity *= node->localOpacity();
            if (auto *model = qobject_cast<QQuick3DModel *>(node)) {
                if (QtQuick3DPrivate::MeshPtr mesh = model->mesh()) {
                    QtQuick3DPrivate::DrawItem item;
                    item.mesh = mesh;
                    const QList<QQuick3DMaterial *> materials = model->materialList();
                    QQuick3DMaterial *material = materials.isEmpty() ? nullptr : materials.first();
                    item.material = material ? material->toMaterial() : defaultMaterial();
                    item.world = world;
                    item.opacity = opacity;
                    item.pickable = model->pickable();
                    item.tag = static_cast<int>(built.models.size());
                    built.models.append(model);
                    scene.items.push_back(std::move(item));
                }
            } else if (const auto *loader = qobject_cast<const QQuick3DRuntimeLoader *>(node)) {
                for (const QQuick3DRuntimeLoader::Part &part : loader->parts()) {
                    QtQuick3DPrivate::DrawItem item;
                    item.mesh = part.mesh;
                    item.material = part.material;
                    item.world = world * part.transform;
                    item.opacity = opacity;
                    scene.items.push_back(std::move(item));
                }
            } else if (const auto *light = qobject_cast<const QQuick3DAbstractLight *>(node)) {
                QtQuick3DPrivate::Light l;
                if (light->toLight(&l))
                    scene.lights.push_back(l);
            }
        }
        for (QQuick3DObject *child : object->childItems())
            visit(child, world, opacity);
    };
    visit(m_sceneRoot, QMatrix4x4(), 1.0f);
    if (m_importScene && m_importScene != m_sceneRoot) {
        const QQuick3DNode *parent = m_importScene->parentNode();
        visit(m_importScene.data(), parent ? parent->sceneTransform() : QMatrix4x4(), 1.0f);
    }
    return built;
}

QImage QQuick3DViewport::renderToImage(const QSize &size) const {
    const QSizeF logical = size.isEmpty() ? QSizeF(width(), height()) : QSizeF(size);
    const QSize pixels = size.isEmpty() ? logical.toSize() : size;
    if (pixels.isEmpty())
        return QImage();
    return QtQuick3DPrivate::render(build(logical).scene, pixels);
}

QSGNode *QQuick3DViewport::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) {
    if (width() <= 0 || height() <= 0) {
        delete oldNode;
        return nullptr;
    }
    const qreal dpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;
    const QSize pixels(static_cast<int>(std::lround(width() * dpr)), static_cast<int>(std::lround(height() * dpr)));
    if (m_dirty || m_image.size() != pixels) {
        m_dirty = false;
        m_image = QtQuick3DPrivate::render(build(QSizeF(width(), height())).scene, pixels);
    }
    auto *node = static_cast<QtQuickPrivate::FunctionNode *>(oldNode);
    if (!node)
        node = new QtQuickPrivate::FunctionNode(nullptr);
    const QImage image = m_image;
    const QRectF target(0, 0, width(), height());
    node->setFunction([image, target](QPainter *p) {
        p->setRenderHint(QPainter::SmoothPixmapTransform, true);
        p->drawImage(target, image);
    });
    return node;
}

QList<QQuick3DPickResult> QQuick3DViewport::pickRay(const QVector3D &origin, const QVector3D &direction,
                                                    bool all) const {
    QList<QQuick3DPickResult> results;
    const Built built = build(QSizeF(width(), height()));
    for (const QtQuick3DPrivate::Hit &hit : QtQuick3DPrivate::pick(built.scene, origin, direction, all)) {
        const int tag = built.scene.items[static_cast<std::size_t>(hit.item)].tag;
        results.append(QQuick3DPickResult(built.models.value(tag).data(), hit));
    }
    return results;
}

QQuick3DPickResult QQuick3DViewport::pick(float x, float y) const {
    const QList<QQuick3DPickResult> results = pickAll(x, y);
    return results.isEmpty() ? QQuick3DPickResult() : results.first();
}

QList<QQuick3DPickResult> QQuick3DViewport::pickAll(float x, float y) const {
    QQuick3DCamera *camera = activeCamera();
    const QSizeF size(width(), height());
    if (!camera || size.isEmpty())
        return {};
    QtQuick3DPrivate::Camera c;
    c.view = camera->sceneTransform().inverted();
    c.projection = camera->projectionMatrix(size);
    QVector3D origin;
    QVector3D direction;
    if (!QtQuick3DPrivate::viewRay(c, size.toSize(), QPointF(static_cast<qreal>(x), static_cast<qreal>(y)), &origin,
                                   &direction))
        return {};
    // A perspective camera's rays start at the camera, so that distances are measured from it.
    if (!camera->isOrthographic())
        origin = camera->scenePosition();
    return pickRay(origin, direction, true);
}

QQuick3DPickResult QQuick3DViewport::rayPick(const QVector3D &origin, const QVector3D &direction) const {
    const QList<QQuick3DPickResult> results = pickRay(origin, direction.normalized(), false);
    return results.isEmpty() ? QQuick3DPickResult() : results.first();
}

QList<QQuick3DPickResult> QQuick3DViewport::rayPickAll(const QVector3D &origin, const QVector3D &direction) const {
    return pickRay(origin, direction.normalized(), true);
}

QVector3D QQuick3DViewport::mapFrom3DScene(const QVector3D &scenePos) const {
    QQuick3DCamera *camera = activeCamera();
    if (!camera)
        return QVector3D();
    camera->setViewSize(QSizeF(width(), height()));
    const QVector3D v = camera->mapToViewport(scenePos);
    return QVector3D(v.x() * static_cast<float>(width()), v.y() * static_cast<float>(height()), v.z());
}

QVector3D QQuick3DViewport::mapTo3DScene(const QVector3D &viewPos) const {
    QQuick3DCamera *camera = activeCamera();
    if (!camera || width() <= 0 || height() <= 0)
        return QVector3D();
    camera->setViewSize(QSizeF(width(), height()));
    return camera->mapFromViewport(
        QVector3D(viewPos.x() / static_cast<float>(width()), viewPos.y() / static_cast<float>(height()), viewPos.z()));
}

QQuick3DRuntimeLoader::QQuick3DRuntimeLoader(QQuick3DNode *parent) : QQuick3DNode(parent) {}

QQuick3DRuntimeLoader::~QQuick3DRuntimeLoader() = default;

void QQuick3DRuntimeLoader::setSource(const QUrl &source) {
    if (m_source == source)
        return;
    m_source = source;
    emit sourceChanged();
    if (isComponentComplete())
        load();
}

void QQuick3DRuntimeLoader::componentComplete() {
    QQuick3DNode::componentComplete();
    load();
}

namespace {

QtQuick3DPrivate::Texture::Wrap gltfWrap(QtGltf::Sampler::Wrap wrap) {
    switch (wrap) {
    case QtGltf::Sampler::ClampToEdge:
        return QtQuick3DPrivate::Texture::ClampToEdge;
    case QtGltf::Sampler::MirroredRepeat:
        return QtQuick3DPrivate::Texture::MirroredRepeat;
    case QtGltf::Sampler::Repeat:
        break;
    }
    return QtQuick3DPrivate::Texture::Repeat;
}

QtQuick3DPrivate::MeshPtr gltfMesh(const QtGltf::Primitive &primitive) {
    QtQuick3DPrivate::Mesh mesh;
    switch (primitive.mode) {
    case QtGltf::Primitive::Points:
        mesh.primitive = QtQuick3DPrivate::Mesh::Points;
        break;
    case QtGltf::Primitive::Lines:
        mesh.primitive = QtQuick3DPrivate::Mesh::Lines;
        break;
    case QtGltf::Primitive::Triangles:
        break;
    }
    mesh.positions.assign(primitive.positions.cbegin(), primitive.positions.cend());
    if (primitive.normals.size() == primitive.positions.size())
        mesh.normals.assign(primitive.normals.cbegin(), primitive.normals.cend());
    if (primitive.texCoords0.size() == primitive.positions.size())
        mesh.texCoords.assign(primitive.texCoords0.cbegin(), primitive.texCoords0.cend());
    if (primitive.colors.size() == primitive.positions.size())
        mesh.colors.assign(primitive.colors.cbegin(), primitive.colors.cend());
    mesh.indices.assign(primitive.indices.cbegin(), primitive.indices.cend());
    if (mesh.primitive == QtQuick3DPrivate::Mesh::Triangles && mesh.normals.empty())
        mesh.generateNormals();
    mesh.updateBounds();
    return QtQuick3DPrivate::MeshPtr(new QtQuick3DPrivate::Mesh(std::move(mesh)));
}

} // namespace

void QQuick3DRuntimeLoader::load() {
    const Status oldStatus = m_status;
    const QString oldError = m_errorString;
    m_parts.clear();
    m_errorString.clear();
    if (m_source.isEmpty()) {
        m_status = Empty;
    } else {
        QtGltf::Document document;
        const QString path = QtQuick3DPrivate::localPath(m_source, this);
        if (path.isEmpty()) {
            m_status = Error;
            m_errorString =
                QStringLiteral("cannot read \"%1\": only files and resources are supported").arg(m_source.toString());
        } else if (!document.load(path)) {
            m_status = Error;
            m_errorString = document.errorString();
        } else {
            m_status = Success;
            QHash<int, QtQuick3DPrivate::TexturePtr> textures;
            const auto texture = [&](const QtGltf::TextureInfo &info) -> QtQuick3DPrivate::TexturePtr {
                if (!info.isValid() || info.index >= document.textures().size())
                    return {};
                const auto key = info.index;
                QtQuick3DPrivate::TexturePtr cached = textures.value(key);
                if (!cached) {
                    const QtGltf::Texture &t = document.textures().at(info.index);
                    if (t.source < 0 || t.source >= document.images().size())
                        return {};
                    const QImage image = document.images().at(t.source).toImage();
                    if (image.isNull())
                        return {};
                    auto *tex = new QtQuick3DPrivate::Texture;
                    tex->image = image.convertToFormat(QImage::Format_RGBA8888);
                    if (t.sampler >= 0 && t.sampler < document.samplers().size()) {
                        const QtGltf::Sampler &s = document.samplers().at(t.sampler);
                        tex->wrapU = gltfWrap(s.wrapS);
                        tex->wrapV = gltfWrap(s.wrapT);
                        tex->smooth = s.magFilter != QtGltf::Sampler::Nearest;
                    }
                    cached = QtQuick3DPrivate::TexturePtr(tex);
                    textures.insert(key, cached);
                }
                // glTF texture coordinates start at the top left, as image rows do; KHR_texture_transform on top.
                const float c = std::cos(info.uvRotation);
                const float s = std::sin(info.uvRotation);
                auto *placed = new QtQuick3DPrivate::Texture(*cached);
                placed->transform[0] = c * info.uvScale.x();
                placed->transform[1] = s * info.uvScale.y();
                placed->transform[2] = info.uvOffset.x();
                placed->transform[3] = -s * info.uvScale.x();
                placed->transform[4] = c * info.uvScale.y();
                placed->transform[5] = info.uvOffset.y();
                return QtQuick3DPrivate::TexturePtr(placed);
            };
            QList<QtQuick3DPrivate::Material> materials;
            for (const QtGltf::Material &gm : document.materials()) {
                QtQuick3DPrivate::Material m;
                m.lit = !gm.unlit;
                m.baseColor = gm.baseColorFactor.toVector3D();
                m.opacity = gm.baseColorFactor.w();
                m.metalness = gm.metallicFactor;
                m.roughness = gm.roughnessFactor;
                m.emissive = gm.emissiveFactor * gm.emissiveStrength;
                m.cull = gm.doubleSided ? QtQuick3DPrivate::Material::CullNone : QtQuick3DPrivate::Material::CullBack;
                switch (gm.alphaMode) {
                case QtGltf::Material::Opaque:
                    m.alphaMode = QtQuick3DPrivate::Material::AlphaOpaque;
                    break;
                case QtGltf::Material::Mask:
                    m.alphaMode = QtQuick3DPrivate::Material::AlphaMask;
                    break;
                case QtGltf::Material::Blend:
                    m.alphaMode = QtQuick3DPrivate::Material::AlphaBlend;
                    break;
                }
                m.alphaCutoff = gm.alphaCutoff;
                m.baseColorMap = texture(gm.baseColorTexture);
                m.emissiveMap = texture(gm.emissiveTexture);
                materials.append(m);
            }
            QHash<quint64, QtQuick3DPrivate::MeshPtr> meshes;
            for (const QtGltf::Instance &instance : document.instances()) {
                const QtGltf::Node &node = document.nodes().at(instance.node);
                if (node.mesh < 0 || node.mesh >= document.meshes().size())
                    continue;
                const QtGltf::Mesh &gmesh = document.meshes().at(node.mesh);
                for (qsizetype p = 0; p < gmesh.primitives.size(); ++p) {
                    const QtGltf::Primitive &primitive = gmesh.primitives.at(p);
                    if (primitive.positions.isEmpty())
                        continue;
                    const quint64 key = (static_cast<quint64>(node.mesh) << 32) | static_cast<quint64>(p);
                    QtQuick3DPrivate::MeshPtr mesh = meshes.value(key);
                    if (!mesh) {
                        mesh = gltfMesh(primitive);
                        meshes.insert(key, mesh);
                    }
                    Part part;
                    part.mesh = mesh;
                    if (primitive.material >= 0 && primitive.material < materials.size()) {
                        part.material = materials.at(primitive.material);
                    } else {
                        part.material.specularAmount = 0.5f;
                    }
                    part.material.vertexColors = !primitive.colors.isEmpty();
                    part.transform = instance.transform;
                    m_parts.append(part);
                }
            }
        }
    }
    if (m_status == Error)
        qWarning("RuntimeLoader: %s", qPrintable(m_errorString));
    if (oldStatus != m_status)
        emit statusChanged();
    if (oldError != m_errorString)
        emit errorStringChanged();
    update();
}

void QQuick3DSceneEnvironment::setBackgroundMode(QQuick3DEnvironmentBackgroundTypes backgroundMode) {
    if (m_backgroundMode == backgroundMode)
        return;
    m_backgroundMode = backgroundMode;
    emit backgroundModeChanged();
    update();
}

void QQuick3DSceneEnvironment::setClearColor(const QColor &clearColor) {
    if (m_clearColor == clearColor)
        return;
    m_clearColor = clearColor;
    emit clearColorChanged();
    update();
}

void QQuick3DSceneEnvironment::setAntialiasingMode(QQuick3DEnvironmentAAModeValues antialiasingMode) {
    if (m_antialiasingMode == antialiasingMode)
        return;
    m_antialiasingMode = antialiasingMode;
    emit antialiasingModeChanged();
    update();
}

void QQuick3DSceneEnvironment::setAntialiasingQuality(QQuick3DEnvironmentAAQualityValues antialiasingQuality) {
    if (m_antialiasingQuality == antialiasingQuality)
        return;
    m_antialiasingQuality = antialiasingQuality;
    emit antialiasingQualityChanged();
    update();
}

void QQuick3DSceneEnvironment::setTonemapMode(QQuick3DEnvironmentTonemapModes tonemapMode) {
    if (m_tonemapMode == tonemapMode)
        return;
    m_tonemapMode = tonemapMode;
    emit tonemapModeChanged();
    update();
}

void QQuick3DSceneEnvironment::setTemporalAAEnabled(bool temporalAAEnabled) {
    if (m_temporalAAEnabled == temporalAAEnabled)
        return;
    m_temporalAAEnabled = temporalAAEnabled;
    emit temporalAAEnabledChanged();
    update();
}

#include "moc_qquick3dviewport_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
