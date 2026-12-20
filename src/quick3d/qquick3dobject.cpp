// MIT License - see LICENSE
#include "qquick3dobject_p.h"
#include "qquick3dviewport_p.h"

#include <QtCore/qfileinfo.h>
#include <QtQml/qqml.h>
#include <QtQml/qqmlcontext.h>
#include <QtQuick3D/qquick3d.h>

#include <algorithm>

/*!
    \module NtQuick3D
    \title Nt Quick 3D C++ Classes
    \brief 3D scenes in QML: the C++ side of the QtQuick3D module.
    \cmaketarget Nt::Quick3D

    Nt Quick 3D has the QML types of Qt Quick 3D (\c{import QtQuick3D} and \c{import QtQuick3D.AssetUtils}) and the
    C++ classes that programs extend them with: QQuick3DGeometry for meshes and QQuick3DTextureData for pixels, both
    QQuick3DObject subclasses, and QQuick3D for the surface format. The types are described in
    \l{Using Nt Quick 3D}.
*/

/*!
    \class QQuick3DObject
    \inmodule NtQuick3D
    \since 6.0
    \brief The QQuick3DObject class is the base of every object in a Qt Quick 3D scene.

    Nodes, models, cameras, lights, materials, textures and geometries all derive from QQuick3DObject. An object has
    a parent object in the scene (\l parentItem()), which is not always its QObject parent, and children (\l
    childItems()). In QML, objects declared inside a 3D object become its children.

    Subclasses that a C++ program writes, such as a QQuick3DGeometry, call update() when what they show changes,
    and the views that show the scene draw again.

    \differences
    Nt draws Qt Quick 3D scenes with a software renderer of its own. QQuick3DObject has no \c state or \c states
    properties, and no \c itemChange() notifications.
    \enddifferences

    \sa {Using Nt Quick 3D}, QQuick3DGeometry
*/

/*!
    Constructs an object whose parent in the scene is \a parent.
*/
QQuick3DObject::QQuick3DObject(QQuick3DObject *parent) : QObject(parent), d_ptr(new QQuick3DObjectPrivate) {
    d_ptr->q = this;
    if (parent)
        setParentItem(parent);
}

/*!
    Destroys the object and takes it out of the scene.
*/
QQuick3DObject::~QQuick3DObject() {
    for (QQuick3DObject *child : std::as_const(d_ptr->childItems))
        child->d_ptr->parentItem = nullptr;
    if (d_ptr->parentItem)
        d_ptr->parentItem->d_ptr->childItems.removeAll(this);
    delete d_ptr;
    d_ptr = nullptr;
    QtQuick3DPrivate::sceneChanged();
}

/*!
    Returns the parent of the object in the scene, or \c nullptr.
*/
QQuick3DObject *QQuick3DObject::parentItem() const { return d_ptr->parentItem; }

/*!
    Makes \a parentItem the parent of the object in the scene.
*/
void QQuick3DObject::setParentItem(QQuick3DObject *parentItem) {
    if (d_ptr->parentItem == parentItem)
        return;
    for (QQuick3DObject *p = parentItem; p; p = p->d_ptr->parentItem) {
        if (p == this) {
            qWarning("QQuick3DObject::setParentItem: an object cannot be its own ancestor");
            return;
        }
    }
    QQuick3DObject *old = d_ptr->parentItem;
    if (old) {
        old->d_ptr->childItems.removeAll(this);
        emit old->childrenChanged();
    }
    d_ptr->parentItem = parentItem;
    if (parentItem) {
        parentItem->d_ptr->childItems.append(this);
        emit parentItem->childrenChanged();
    }
    emit parentChanged();
    update();
}

/*!
    Returns the children of the object in the scene.
*/
QList<QQuick3DObject *> QQuick3DObject::childItems() const { return d_ptr->childItems; }

/*!
    Returns the list behind the \c data property: the children in the scene, and the other objects that the object
    holds.
*/
QQmlListProperty<QObject> QQuick3DObject::data() {
    return QQmlListProperty<QObject>(this, nullptr, QQuick3DObjectPrivate::dataAppend, QQuick3DObjectPrivate::dataCount,
                                     QQuick3DObjectPrivate::dataAt, QQuick3DObjectPrivate::dataClear);
}

/*!
    Returns the list behind the \c children property: the children in the scene.
*/
QQmlListProperty<QQuick3DObject> QQuick3DObject::children() {
    return QQmlListProperty<QQuick3DObject>(
        this, nullptr, nullptr,
        [](QQmlListProperty<QQuick3DObject> *list) {
            return static_cast<QQuick3DObject *>(list->object)->d_ptr->childItems.size();
        },
        [](QQmlListProperty<QQuick3DObject> *list, qsizetype index) {
            return static_cast<QQuick3DObject *>(list->object)->d_ptr->childItems.value(index);
        },
        nullptr);
}

/*!
    Returns \c true once the QML document that creates the object has set all its properties.
*/
bool QQuick3DObject::isComponentComplete() const { return d_ptr->componentComplete; }

/*!
    Tells the views that show the object that it changed, so that they draw again.
*/
void QQuick3DObject::update() { QtQuick3DPrivate::sceneChanged(); }

/*!
    Called when a QML document starts to create the object.
*/
void QQuick3DObject::classBegin() { d_ptr->componentComplete = false; }

/*!
    Called when the QML document that creates the object has set all its properties.
*/
void QQuick3DObject::componentComplete() {
    d_ptr->componentComplete = true;
    update();
}

void QQuick3DObjectPrivate::dataAppend(QQmlListProperty<QObject> *list, QObject *object) {
    QtQuick3DPrivate::adoptChild(static_cast<QQuick3DObject *>(list->object), object);
}

qsizetype QQuick3DObjectPrivate::dataCount(QQmlListProperty<QObject> *list) {
    return static_cast<QObject *>(list->object)->children().size();
}

QObject *QQuick3DObjectPrivate::dataAt(QQmlListProperty<QObject> *list, qsizetype index) {
    const QObjectList &objects = static_cast<QObject *>(list->object)->children();
    return objects.value(index);
}

void QQuick3DObjectPrivate::dataClear(QQmlListProperty<QObject> *list) {
    auto *q = static_cast<QQuick3DObject *>(list->object);
    for (QQuick3DObject *child : q->childItems())
        child->setParentItem(nullptr);
}

/*!
    \class QQuick3D
    \inmodule NtQuick3D
    \since 6.0
    \brief The QQuick3D class gives the surface format that suits Qt Quick 3D.

    \differences
    Nt draws Qt Quick 3D scenes in software, so the format matters only to the OpenGL backend of the window.
    \enddifferences
*/

/*!
    Returns the default surface format with a depth and a stencil buffer, and \a samples samples for multisampling
    when it is 0 or more.
*/
QSurfaceFormat QQuick3D::idealSurfaceFormat(int samples) {
    QSurfaceFormat format = QSurfaceFormat::defaultFormat();
    format.setDepthBufferSize(24);
    format.setStencilBufferSize(8);
    if (samples >= 0)
        format.setSamples(samples);
    return format;
}

namespace QtQuick3DPrivate {

namespace {

QList<QQuick3DViewport *> &viewports() {
    static auto *list = new QList<QQuick3DViewport *>;
    return *list;
}

} // namespace

void sceneChanged() {
    for (QQuick3DViewport *viewport : std::as_const(viewports()))
        viewport->markDirty();
}

void registerViewport(QQuick3DViewport *viewport) { viewports().append(viewport); }

void unregisterViewport(QQuick3DViewport *viewport) { viewports().removeAll(viewport); }

void adoptChild(QQuick3DObject *parent, QObject *child) {
    if (!child)
        return;
    if (!child->parent())
        child->setParent(parent);
    if (auto *object = qobject_cast<QQuick3DObject *>(child))
        object->setParentItem(parent);
}

QString localPath(const QUrl &source, const QObject *context) {
    QUrl url = source;
    if (url.isRelative()) {
        if (QQmlContext *qml = context ? qmlContext(context) : nullptr)
            url = qml->resolvedUrl(url);
    }
    const QString scheme = url.scheme();
    if (scheme.isEmpty())
        return url.path();
    if (scheme == QLatin1String("file"))
        return url.toLocalFile();
    if (scheme == QLatin1String("qrc"))
        return QLatin1Char(':') + url.path();
    return QString();
}

QImage loadImage(const QUrl &url, const QObject *context, QString *error) {
    const QString path = localPath(url, context);
    if (path.isEmpty()) {
        if (error)
            *error = QStringLiteral("cannot read \"%1\": only files and resources are supported").arg(url.toString());
        return QImage();
    }
    QImage image;
    if (!image.load(path)) {
        if (error)
            *error = QStringLiteral("cannot open \"%1\"").arg(url.toString());
        return QImage();
    }
    return image;
}

} // namespace QtQuick3DPrivate

#include "moc_qquick3dobject.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
