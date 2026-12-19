// MIT License - see LICENSE
// Registers Path, its elements and Canvas with the QtQuick module, and the QtQuick.Shapes module, with every QML
// engine.
#include "qqmlengine_p.h"
#include "qquickcanvas_p.h"
#include "qquickpath_p.h"
#include "qquickshapes_p.h"

#include <QtQml/qqml.h>

namespace {

const char *const quickUri = "QtQuick";
const char *const shapesUri = "QtQuick.Shapes";

void registerPathTypes() {
    qmlRegisterType<QQuickPath>(quickUri, 2, 0, "Path");
    qmlRegisterUncreatableType<QQuickPathElement>(quickUri, 2, 0, "PathElement",
                                                  QStringLiteral("PathElement is the base of the path elements"));
    qmlRegisterType<QQuickPathMove>(quickUri, 2, 0, "PathMove");
    qmlRegisterType<QQuickPathLine>(quickUri, 2, 0, "PathLine");
    qmlRegisterType<QQuickPathQuad>(quickUri, 2, 0, "PathQuad");
    qmlRegisterType<QQuickPathCubic>(quickUri, 2, 0, "PathCubic");
    qmlRegisterType<QQuickPathArc>(quickUri, 2, 0, "PathArc");
    qmlRegisterType<QQuickPathAngleArc>(quickUri, 2, 0, "PathAngleArc");
    qmlRegisterType<QQuickPathCatmullRomCurve>(quickUri, 2, 0, "PathCurve");
    qmlRegisterType<QQuickPathSvg>(quickUri, 2, 0, "PathSvg");
    qmlRegisterType<QQuickPathPolyline>(quickUri, 2, 0, "PathPolyline");
    qmlRegisterType<QQuickPathMultiline>(quickUri, 2, 0, "PathMultiline");
    qmlRegisterType<QQuickPathRectangle>(quickUri, 2, 0, "PathRectangle");
    qmlRegisterType<QQuickPathText>(quickUri, 2, 0, "PathText");
    qmlRegisterType<QQuickPathAttribute>(quickUri, 2, 0, "PathAttribute");
    qmlRegisterType<QQuickPathPercent>(quickUri, 2, 0, "PathPercent");
}

void registerCanvasTypes() {
    qmlRegisterType<QQuickCanvasItem>(quickUri, 2, 0, "Canvas");
    qmlRegisterUncreatableType<QQuickContext2D>(quickUri, 2, 0, "Context2D",
                                                QStringLiteral("Canvas.getContext() makes the context"));
    qmlRegisterUncreatableType<QQuickCanvasGradient>(quickUri, 2, 0, "CanvasGradient",
                                                     QStringLiteral("Context2D makes gradients"));
    qmlRegisterUncreatableType<QQuickCanvasPattern>(quickUri, 2, 0, "CanvasPattern",
                                                    QStringLiteral("Context2D makes patterns"));
}

void registerShapesTypes() {
    qmlRegisterModule(shapesUri, 1, 15);
    qmlRegisterType<QQuickShape>(shapesUri, 1, 0, "Shape");
    qmlRegisterType<QQuickShapePath>(shapesUri, 1, 0, "ShapePath");
    qmlRegisterUncreatableType<QQuickShapeGradient>(shapesUri, 1, 0, "ShapeGradient",
                                                    QStringLiteral("ShapeGradient is the base of the gradients"));
    qmlRegisterType<QQuickShapeLinearGradient>(shapesUri, 1, 0, "LinearGradient");
    qmlRegisterType<QQuickShapeRadialGradient>(shapesUri, 1, 0, "RadialGradient");
    qmlRegisterType<QQuickShapeConicalGradient>(shapesUri, 1, 0, "ConicalGradient");
}

struct Installer {
    Installer() {
        QtQmlPrivate::addEngineInitializer([](QtQmlPrivate::EngineData *) {
            static const bool registered = [] {
                registerPathTypes();
                registerCanvasTypes();
                registerShapesTypes();
                return true;
            }();
            (void)registered;
        });
    }
};

const Installer installer;

} // namespace

// The symbol that makes the linker keep this file, and with it the installer, in a static link.
extern "C" int nt_quick_shapes_qml_types; // NOLINT(readability-identifier-naming)
int nt_quick_shapes_qml_types = 1;        // NOLINT(readability-identifier-naming)
