// MIT License - see LICENSE
#pragma once

// View3D, its SceneEnvironment, the results of picking, and RuntimeLoader of QtQuick3D.AssetUtils.

#include "qquick3dnode_p.h"

#include <QtCore/qpointer.h>
#include <QtGui/qcolor.h>
#include <QtGui/qimage.h>
#include <QtQuick/qquickitem.h>

class QQuick3DSceneEnvironment : public QQuick3DObject {
    Q_OBJECT
    Q_PROPERTY(QQuick3DEnvironmentBackgroundTypes backgroundMode READ backgroundMode WRITE setBackgroundMode NOTIFY
                   backgroundModeChanged)
    Q_PROPERTY(QColor clearColor READ clearColor WRITE setClearColor NOTIFY clearColorChanged)
    Q_PROPERTY(QQuick3DEnvironmentAAModeValues antialiasingMode READ antialiasingMode WRITE setAntialiasingMode NOTIFY
                   antialiasingModeChanged)
    Q_PROPERTY(QQuick3DEnvironmentAAQualityValues antialiasingQuality READ antialiasingQuality WRITE
                   setAntialiasingQuality NOTIFY antialiasingQualityChanged)
    Q_PROPERTY(
        QQuick3DEnvironmentTonemapModes tonemapMode READ tonemapMode WRITE setTonemapMode NOTIFY tonemapModeChanged)
    Q_PROPERTY(bool temporalAAEnabled READ temporalAAEnabled WRITE setTemporalAAEnabled NOTIFY temporalAAEnabledChanged)

public:
    enum QQuick3DEnvironmentBackgroundTypes { Transparent, Unspecified, Color, SkyBox, SkyBoxCubeMap };
    Q_ENUM(QQuick3DEnvironmentBackgroundTypes)
    enum QQuick3DEnvironmentAAModeValues { NoAA, SSAA, MSAA, ProgressiveAA };
    Q_ENUM(QQuick3DEnvironmentAAModeValues)
    enum QQuick3DEnvironmentAAQualityValues { Medium, High, VeryHigh };
    Q_ENUM(QQuick3DEnvironmentAAQualityValues)
    enum QQuick3DEnvironmentTonemapModes {
        TonemapModeNone,
        TonemapModeLinear,
        TonemapModeAces,
        TonemapModeHejlDawson,
        TonemapModeFilmic
    };
    Q_ENUM(QQuick3DEnvironmentTonemapModes)

    explicit QQuick3DSceneEnvironment(QQuick3DObject *parent = nullptr);
    ~QQuick3DSceneEnvironment() override;

    QQuick3DEnvironmentBackgroundTypes backgroundMode() const { return m_backgroundMode; }
    void setBackgroundMode(QQuick3DEnvironmentBackgroundTypes backgroundMode);
    QColor clearColor() const { return m_clearColor; }
    void setClearColor(const QColor &clearColor);
    QQuick3DEnvironmentAAModeValues antialiasingMode() const { return m_antialiasingMode; }
    void setAntialiasingMode(QQuick3DEnvironmentAAModeValues antialiasingMode);
    QQuick3DEnvironmentAAQualityValues antialiasingQuality() const { return m_antialiasingQuality; }
    void setAntialiasingQuality(QQuick3DEnvironmentAAQualityValues antialiasingQuality);
    QQuick3DEnvironmentTonemapModes tonemapMode() const { return m_tonemapMode; }
    void setTonemapMode(QQuick3DEnvironmentTonemapModes tonemapMode);
    bool temporalAAEnabled() const { return m_temporalAAEnabled; }
    void setTemporalAAEnabled(bool temporalAAEnabled);

signals:
    void backgroundModeChanged() { emitSignal(&QQuick3DSceneEnvironment::backgroundModeChanged); }
    void clearColorChanged() { emitSignal(&QQuick3DSceneEnvironment::clearColorChanged); }
    void antialiasingModeChanged() { emitSignal(&QQuick3DSceneEnvironment::antialiasingModeChanged); }
    void antialiasingQualityChanged() { emitSignal(&QQuick3DSceneEnvironment::antialiasingQualityChanged); }
    void tonemapModeChanged() { emitSignal(&QQuick3DSceneEnvironment::tonemapModeChanged); }
    void temporalAAEnabledChanged() { emitSignal(&QQuick3DSceneEnvironment::temporalAAEnabledChanged); }

private:
    QQuick3DEnvironmentBackgroundTypes m_backgroundMode = Transparent;
    QColor m_clearColor = QColor(Qt::black);
    QQuick3DEnvironmentAAModeValues m_antialiasingMode = NoAA;
    QQuick3DEnvironmentAAQualityValues m_antialiasingQuality = High;
    QQuick3DEnvironmentTonemapModes m_tonemapMode = TonemapModeLinear;
    bool m_temporalAAEnabled = false;
};

// What a ray crossed in a View3D.
class QQuick3DPickResult {
    Q_GADGET
    Q_PROPERTY(QQuick3DModel *objectHit READ objectHit CONSTANT)
    Q_PROPERTY(float distance READ distance CONSTANT)
    Q_PROPERTY(QVector2D uvPosition READ uvPosition CONSTANT)
    Q_PROPERTY(QVector3D scenePosition READ scenePosition CONSTANT)
    Q_PROPERTY(QVector3D position READ position CONSTANT)
    Q_PROPERTY(QVector3D normal READ normal CONSTANT)
    Q_PROPERTY(QVector3D sceneNormal READ sceneNormal CONSTANT)
    Q_PROPERTY(int instanceIndex READ instanceIndex CONSTANT)
    Q_PROPERTY(HitType hitType READ hitType CONSTANT)

public:
    enum class HitType { Null, Model, Item };
    Q_ENUM(HitType)

    QQuick3DPickResult() = default;
    QQuick3DPickResult(QQuick3DModel *model, const QtQuick3DPrivate::Hit &hit);

    QQuick3DModel *objectHit() const { return m_objectHit; }
    float distance() const { return m_distance; }
    QVector2D uvPosition() const { return m_uv; }
    QVector3D scenePosition() const { return m_scenePosition; }
    QVector3D position() const { return m_position; }
    QVector3D normal() const { return m_normal; }
    QVector3D sceneNormal() const { return m_sceneNormal; }
    int instanceIndex() const { return -1; }
    HitType hitType() const { return m_objectHit ? HitType::Model : HitType::Null; }

private:
    QPointer<QQuick3DModel> m_objectHit;
    float m_distance = 0.0f;
    QVector2D m_uv;
    QVector3D m_scenePosition;
    QVector3D m_position;
    QVector3D m_normal;
    QVector3D m_sceneNormal;
};
Q_DECLARE_METATYPE(QQuick3DPickResult)

class QQuick3DViewport : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QQmlListProperty<QObject> data READ data FINAL)
    Q_PROPERTY(QQuick3DCamera *camera READ camera WRITE setCamera NOTIFY cameraChanged FINAL)
    Q_PROPERTY(
        QQuick3DSceneEnvironment *environment READ environment WRITE setEnvironment NOTIFY environmentChanged FINAL)
    Q_PROPERTY(QQuick3DNode *scene READ scene NOTIFY sceneChanged)
    Q_PROPERTY(QQuick3DNode *importScene READ importScene WRITE setImportScene NOTIFY importSceneChanged FINAL)
    Q_PROPERTY(RenderMode renderMode READ renderMode WRITE setRenderMode NOTIFY renderModeChanged FINAL)
    Q_CLASSINFO("DefaultProperty", "data")

public:
    enum RenderMode { Offscreen, Underlay, Overlay, Inline };
    Q_ENUM(RenderMode)

    explicit QQuick3DViewport(QQuickItem *parent = nullptr);
    ~QQuick3DViewport() override;

    QQmlListProperty<QObject> data();
    QQuick3DCamera *camera() const;
    void setCamera(QQuick3DCamera *camera);
    QQuick3DSceneEnvironment *environment() const;
    void setEnvironment(QQuick3DSceneEnvironment *environment);
    QQuick3DNode *scene() const { return m_sceneRoot; }
    QQuick3DNode *importScene() const { return m_importScene; }
    void setImportScene(QQuick3DNode *scene);
    RenderMode renderMode() const { return m_renderMode; }
    void setRenderMode(RenderMode mode);

    Q_INVOKABLE QVector3D mapFrom3DScene(const QVector3D &scenePos) const;
    Q_INVOKABLE QVector3D mapTo3DScene(const QVector3D &viewPos) const;
    Q_INVOKABLE QQuick3DPickResult pick(float x, float y) const;
    Q_INVOKABLE QList<QQuick3DPickResult> pickAll(float x, float y) const;
    Q_INVOKABLE QQuick3DPickResult rayPick(const QVector3D &origin, const QVector3D &direction) const;
    Q_INVOKABLE QList<QQuick3DPickResult> rayPickAll(const QVector3D &origin, const QVector3D &direction) const;

    // Draws the scene into an image of the given size (the item's size when empty), as the item shows it.
    QImage renderToImage(const QSize &size = QSize()) const;
    // Tells the view that something it shows changed.
    void markDirty();

signals:
    void cameraChanged() { emitSignal(&QQuick3DViewport::cameraChanged); }
    void environmentChanged() { emitSignal(&QQuick3DViewport::environmentChanged); }
    void sceneChanged() { emitSignal(&QQuick3DViewport::sceneChanged); }
    void importSceneChanged() { emitSignal(&QQuick3DViewport::importSceneChanged); }
    void renderModeChanged() { emitSignal(&QQuick3DViewport::renderModeChanged); }

protected:
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    struct Built {
        QtQuick3DPrivate::Scene scene;
        QList<QPointer<QQuick3DModel>> models; // by DrawItem::tag
    };
    // The scene as the renderer takes it, for a view of the given size.
    Built build(const QSizeF &size) const;
    QQuick3DCamera *activeCamera() const;
    QList<QQuick3DPickResult> pickRay(const QVector3D &origin, const QVector3D &direction, bool all) const;

    static void dataAppend(QQmlListProperty<QObject> *list, QObject *object);
    static qsizetype dataCount(QQmlListProperty<QObject> *list);
    static QObject *dataAt(QQmlListProperty<QObject> *list, qsizetype index);
    static void dataClear(QQmlListProperty<QObject> *list);

    QQuick3DNode *m_sceneRoot = nullptr;
    QQuick3DSceneEnvironment *m_defaultEnvironment = nullptr;
    QPointer<QQuick3DCamera> m_camera;
    QPointer<QQuick3DSceneEnvironment> m_environment;
    QPointer<QQuick3DNode> m_importScene;
    RenderMode m_renderMode = Offscreen;
    QList<QObject *> m_data;
    QImage m_image;
    bool m_dirty = true;
};

// RuntimeLoader (QtQuick3D.AssetUtils): a node that shows a glTF 2.0 file, loaded when the program runs.
class QQuick3DRuntimeLoader : public QQuick3DNode {
    Q_OBJECT
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)

public:
    enum Status { Empty, Success, Error };
    Q_ENUM(Status)

    struct Part {
        QtQuick3DPrivate::MeshPtr mesh;
        QtQuick3DPrivate::Material material;
        QMatrix4x4 transform; // in the loader's coordinates
    };

    explicit QQuick3DRuntimeLoader(QQuick3DNode *parent = nullptr);
    ~QQuick3DRuntimeLoader() override;

    QUrl source() const { return m_source; }
    void setSource(const QUrl &source);
    Status status() const { return m_status; }
    QString errorString() const { return m_errorString; }

    const QList<Part> &parts() const { return m_parts; }

signals:
    void sourceChanged() { emitSignal(&QQuick3DRuntimeLoader::sourceChanged); }
    void statusChanged() { emitSignal(&QQuick3DRuntimeLoader::statusChanged); }
    void errorStringChanged() { emitSignal(&QQuick3DRuntimeLoader::errorStringChanged); }

protected:
    void componentComplete() override;

private:
    void load();

    QUrl m_source;
    Status m_status = Empty;
    QString m_errorString;
    QList<Part> m_parts;
};
