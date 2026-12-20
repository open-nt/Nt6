// MIT License - see LICENSE
// Registers the QtQuick3D and QtQuick3D.AssetUtils modules with every QML engine, and gives scripts the results of
// View3D.pick() as objects.
#include "qjsruntime_p.h"
#include "qqmlengine_p.h"
#include "qquick3dmaterial_p.h"
#include "qquick3dviewport_p.h"

#include <QtQml/qqml.h>

using QtJSPrivate::Object;
using QtJSPrivate::Runtime;
using QtJSPrivate::Value;

namespace {

const char *const quick3dUri = "QtQuick3D";
const char *const assetUtilsUri = "QtQuick3D.AssetUtils";

void registerTypes() {
    qRegisterMetaType<QQuick3DPickResult>();
    qRegisterMetaType<QList<QQuick3DPickResult>>();
    qmlRegisterModule(quick3dUri, 6, 8);
    qmlRegisterUncreatableType<QQuick3DObject>(quick3dUri, 6, 0, "Object3D",
                                               QStringLiteral("Object3D is the base of the 3D types"));
    qmlRegisterType<QQuick3DNode>(quick3dUri, 6, 0, "Node");
    qmlRegisterType<QQuick3DModel>(quick3dUri, 6, 0, "Model");
    qmlRegisterUncreatableType<QQuick3DCamera>(quick3dUri, 6, 0, "Camera",
                                               QStringLiteral("Camera is the base of the cameras"));
    qmlRegisterType<QQuick3DPerspectiveCamera>(quick3dUri, 6, 0, "PerspectiveCamera");
    qmlRegisterType<QQuick3DOrthographicCamera>(quick3dUri, 6, 0, "OrthographicCamera");
    qmlRegisterType<QQuick3DCustomCamera>(quick3dUri, 6, 0, "CustomCamera");
    qmlRegisterUncreatableType<QQuick3DAbstractLight>(quick3dUri, 6, 0, "Light",
                                                      QStringLiteral("Light is the base of the lights"));
    qmlRegisterType<QQuick3DDirectionalLight>(quick3dUri, 6, 0, "DirectionalLight");
    qmlRegisterType<QQuick3DPointLight>(quick3dUri, 6, 0, "PointLight");
    qmlRegisterType<QQuick3DSpotLight>(quick3dUri, 6, 0, "SpotLight");
    qmlRegisterUncreatableType<QQuick3DMaterial>(quick3dUri, 6, 0, "Material",
                                                 QStringLiteral("Material is the base of the materials"));
    qmlRegisterType<QQuick3DPrincipledMaterial>(quick3dUri, 6, 0, "PrincipledMaterial");
    qmlRegisterType<QQuick3DDefaultMaterial>(quick3dUri, 6, 0, "DefaultMaterial");
    qmlRegisterType<QQuick3DTexture>(quick3dUri, 6, 0, "Texture");
    qmlRegisterUncreatableType<QQuick3DGeometry>(quick3dUri, 6, 0, "Geometry",
                                                 QStringLiteral("Geometry is made by C++ subclasses"));
    qmlRegisterUncreatableType<QQuick3DTextureData>(quick3dUri, 6, 0, "TextureData",
                                                    QStringLiteral("TextureData is made by C++ subclasses"));
    qmlRegisterType<QQuick3DSceneEnvironment>(quick3dUri, 6, 0, "SceneEnvironment");
    qmlRegisterType<QQuick3DViewport>(quick3dUri, 6, 0, "View3D");

    qmlRegisterModule(assetUtilsUri, 6, 8);
    qmlRegisterType<QQuick3DRuntimeLoader>(assetUtilsUri, 6, 2, "RuntimeLoader");
}

Value pickResultValue(Runtime &rt, const QQuick3DPickResult &result) {
    Object *o = rt.newObject();
    o->setOwn(QStringLiteral("objectHit"),
              rt.fromVariant(QVariant::fromValue(static_cast<QObject *>(result.objectHit()))));
    o->setOwn(QStringLiteral("distance"), Value::number(static_cast<double>(result.distance())));
    o->setOwn(QStringLiteral("uvPosition"), rt.fromVariant(QVariant::fromValue(result.uvPosition())));
    o->setOwn(QStringLiteral("scenePosition"), rt.fromVariant(QVariant::fromValue(result.scenePosition())));
    o->setOwn(QStringLiteral("position"), rt.fromVariant(QVariant::fromValue(result.position())));
    o->setOwn(QStringLiteral("normal"), rt.fromVariant(QVariant::fromValue(result.normal())));
    o->setOwn(QStringLiteral("sceneNormal"), rt.fromVariant(QVariant::fromValue(result.sceneNormal())));
    o->setOwn(QStringLiteral("instanceIndex"), Value::number(result.instanceIndex()));
    o->setOwn(QStringLiteral("hitType"), Value::number(static_cast<int>(result.hitType())));
    return Value::object(o);
}

void installPickResults(Runtime *rt) {
    auto previous = rt->fromVariantHook;
    rt->fromVariantHook = [rt, previous](const QVariant &variant, Value *out) {
        if (variant.metaType() == QMetaType::fromType<QQuick3DPickResult>()) {
            *out = pickResultValue(*rt, variant.value<QQuick3DPickResult>());
            return true;
        }
        if (variant.metaType() == QMetaType::fromType<QList<QQuick3DPickResult>>()) {
            QtJSPrivate::Values elements;
            for (const QQuick3DPickResult &result : variant.value<QList<QQuick3DPickResult>>())
                elements.push_back(pickResultValue(*rt, result));
            *out = Value::object(rt->newArray(elements));
            return true;
        }
        return previous ? previous(variant, out) : false;
    };
}

struct Installer {
    Installer() {
        QtQmlPrivate::addEngineInitializer([](QtQmlPrivate::EngineData *data) {
            static const bool registered = [] {
                registerTypes();
                return true;
            }();
            (void)registered;
            installPickResults(data->rt);
        });
    }
};

const Installer installer;

} // namespace

// The symbol that makes the linker keep this file, and with it the installer, in a static link.
extern "C" int nt_quick3d_qml_types; // NOLINT(readability-identifier-naming)
int nt_quick3d_qml_types = 1;        // NOLINT(readability-identifier-naming)
