// MIT License - see LICENSE
#pragma once

#include "qquick3drenderer_p.h"

#include <QtCore/qpointer.h>
#include <QtQuick3D/qquick3dobject.h>

#include <functional>

class QQuick3DGeometry;
class QQuick3DTextureData;
class QQuick3DViewport;

class QQuick3DObjectPrivate {
public:
    QQuick3DObject *q = nullptr;
    QQuick3DObject *parentItem = nullptr;
    QList<QQuick3DObject *> childItems;
    bool componentComplete = true;

    static QQuick3DObjectPrivate *get(QQuick3DObject *object) { return object->d_ptr; }
    static void dataAppend(QQmlListProperty<QObject> *list, QObject *object);
    static qsizetype dataCount(QQmlListProperty<QObject> *list);
    static QObject *dataAt(QQmlListProperty<QObject> *list, qsizetype index);
    static void dataClear(QQmlListProperty<QObject> *list);
};

namespace QtQuick3DPrivate {

// Something in some scene changed: every View3D draws again at its next frame.
void sceneChanged();
// The views that are alive, which sceneChanged() tells.
void registerViewport(QQuick3DViewport *viewport);
void unregisterViewport(QQuick3DViewport *viewport);

// Adds an object declared inside a 3D object: a 3D object becomes a child in the scene, anything else is only
// owned.
void adoptChild(QQuick3DObject *parent, QObject *child);

// The mesh of a geometry, made again when the geometry changed. Null for one that has no positions.
MeshPtr geometryMesh(const QQuick3DGeometry *geometry);
// The image of texture data, as Format_RGBA8888; `srgb` tells whether its colors are sRGB encoded, and `generation`
// changes with the data.
QImage textureDataImage(const QQuick3DTextureData *data, bool *srgb, quint64 *generation);

// Loads an image from a URL (files and resources), resolved against the document of `context`.
QImage loadImage(const QUrl &url, const QObject *context, QString *error = nullptr);
// The local path of a URL (files and resources), resolved against the document of `context`.
QString localPath(const QUrl &url, const QObject *context);

} // namespace QtQuick3DPrivate
