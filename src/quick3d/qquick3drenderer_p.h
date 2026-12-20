// MIT License - see LICENSE
#pragma once

// The software renderer of Nt Quick 3D. It knows nothing of QML: View3D turns its scene into the plain
// description below, and the renderer draws it into a QImage with a depth buffer, clipping in homogeneous
// space, perspective-correct interpolation and a metallic-roughness lighting model. The same description
// answers picking.

#include <QtCore/qlist.h>
#include <QtCore/qsharedpointer.h>
#include <QtCore/qsize.h>
#include <QtGui/qcolor.h>
#include <QtGui/qimage.h>
#include <QtGui/qmatrix4x4.h>
#include <QtGui/qvectornd.h>

#include <vector>

namespace QtQuick3DPrivate {

// A mesh in the coordinates of its model. Positions are required; normals, texture coordinates and colors
// are optional (empty, or one per position). Indices are optional (none means the positions in order).
struct Mesh {
    enum Primitive { Points, Lines, Triangles };

    Primitive primitive = Triangles;
    std::vector<QVector3D> positions;
    std::vector<QVector3D> normals;
    std::vector<QVector2D> texCoords;
    std::vector<QVector4D> colors;
    std::vector<quint32> indices;
    float pointSize = 1.0f;
    float lineWidth = 1.0f;
    QVector3D boundsMin;
    QVector3D boundsMax;

    // Computes the bounds from the positions.
    void updateBounds();
    // Computes smooth normals from the triangles, for meshes that come without them.
    void generateNormals();
    // The number of vertices the primitives use.
    std::size_t elementCount() const { return indices.empty() ? positions.size() : indices.size(); }
    quint32 vertexAt(std::size_t element) const {
        return indices.empty() ? static_cast<quint32>(element) : indices[element];
    }
};
using MeshPtr = QSharedPointer<const Mesh>;

// An image that materials sample, with the texture coordinate transform of a Texture.
struct Texture {
    enum Wrap { Repeat, ClampToEdge, MirroredRepeat };

    QImage image;     // Format_RGBA8888
    bool srgb = true; // false for data that is already linear
    bool smooth = true;
    Wrap wrapU = Repeat;
    Wrap wrapV = Repeat;
    // u' = m(0,0) u + m(0,1) v + m(0,2), v' = m(1,0) u + m(1,1) v + m(1,2); flips are already in it.
    float transform[6] = {1, 0, 0, 0, 1, 0};

    // The texel at the texture coordinate, as linear premultiplied RGBA.
    QVector4D sample(const QVector2D &uv) const;
};
using TexturePtr = QSharedPointer<const Texture>;

struct Material {
    enum Cull { CullBack, CullFront, CullNone };
    enum Alpha { AlphaDefault, AlphaMask, AlphaBlend, AlphaOpaque };

    bool lit = true;
    QVector3D baseColor = QVector3D(1, 1, 1); // linear
    float opacity = 1.0f;
    float metalness = 0.0f;
    float roughness = 0.0f;
    float specularAmount = 0.5f;
    QVector3D emissive; // linear
    Cull cull = CullBack;
    Alpha alphaMode = AlphaDefault;
    float alphaCutoff = 0.5f;
    bool vertexColors = false;
    TexturePtr baseColorMap;
    TexturePtr emissiveMap;
};

// One mesh with one material, placed in the scene.
struct DrawItem {
    MeshPtr mesh;
    Material material;
    QMatrix4x4 world;
    float opacity = 1.0f;
    bool pickable = false;
    int tag = -1; // the caller's index for picking
};

struct Light {
    enum Type { Directional, Point, Spot };

    Type type = Directional;
    QVector3D color = QVector3D(1, 1, 1); // linear, brightness included
    QVector3D ambient;                    // linear
    QVector3D position;
    QVector3D direction = QVector3D(0, 0, -1); // where the light shines
    float constantFade = 1.0f;
    float linearFade = 0.0f;
    float quadraticFade = 1.0f;
    float cosOuter = 0.0f;
    float cosInner = 0.0f;
};

struct Camera {
    QMatrix4x4 view;
    QMatrix4x4 projection;
    QVector3D position;
    bool orthographic = false;
};

struct Scene {
    enum Tonemap { TonemapNone, TonemapLinear, TonemapAces };

    std::vector<DrawItem> items;
    std::vector<Light> lights;
    Camera camera;
    QColor clearColor = Qt::transparent;
    Tonemap tonemap = TonemapLinear;
    float supersample = 1.0f;
};

struct Hit {
    int item = -1; // the index into Scene::items
    float distance = 0.0f;
    QVector3D scenePosition;
    QVector3D sceneNormal;
    QVector3D position; // in the model's coordinates
    QVector3D normal;
    QVector2D uv;
};

// Draws the scene into a premultiplied ARGB32 image of the given size.
QImage render(const Scene &scene, const QSize &size);

// The camera ray through the point of a view of the given size, in scene coordinates.
bool viewRay(const Camera &camera, const QSize &size, const QPointF &point, QVector3D *origin, QVector3D *direction);

// The pickable items that the ray crosses, nearest first (all of them, or only the nearest).
std::vector<Hit> pick(const Scene &scene, const QVector3D &origin, const QVector3D &direction, bool all);

// The built-in meshes of Model.source: "#Cube", "#Sphere", "#Cylinder", "#Cone" and "#Rectangle", in Qt Quick 3D's
// sizes (100 units across). Null for any other name.
MeshPtr builtinMesh(const QString &name);

// sRGB to linear and back, for one channel.
float srgbToLinear(float c);
float linearToSrgb(float c);
QVector3D linearColor(const QColor &color);

} // namespace QtQuick3DPrivate
