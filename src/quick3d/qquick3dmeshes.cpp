// MIT License - see LICENSE
// The built-in meshes of Model.source.
#include "qquick3drenderer_p.h"

#include <QtCore/qhash.h>
#include <QtCore/qstring.h>

#include <cmath>

namespace QtQuick3DPrivate {

namespace {

constexpr float Pi = 3.14159265358979f;
constexpr float Radius = 50.0f;
constexpr quint32 Segments = 48;
constexpr quint32 Rings = 24;

void addQuad(Mesh *mesh, quint32 a, quint32 b, quint32 c, quint32 d) {
    mesh->indices.insert(mesh->indices.end(), {a, b, c, a, c, d});
}

quint32 addVertex(Mesh *mesh, const QVector3D &p, const QVector3D &n, const QVector2D &uv) {
    mesh->positions.push_back(p);
    mesh->normals.push_back(n);
    mesh->texCoords.push_back(uv);
    return static_cast<quint32>(mesh->positions.size() - 1);
}

Mesh cube() {
    Mesh m;
    // Each face: its normal and two axes along it, so that (u, v, normal) is right-handed.
    const struct {
        QVector3D n, u, v;
    } faces[] = {{{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},  {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}},
                 {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}}, {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}},
                 {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}}, {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}}};
    for (const auto &f : faces) {
        const QVector3D c = f.n * Radius;
        const quint32 a = addVertex(&m, c - f.u * Radius - f.v * Radius, f.n, {0, 0});
        const quint32 b = addVertex(&m, c + f.u * Radius - f.v * Radius, f.n, {1, 0});
        const quint32 cc = addVertex(&m, c + f.u * Radius + f.v * Radius, f.n, {1, 1});
        const quint32 d = addVertex(&m, c - f.u * Radius + f.v * Radius, f.n, {0, 1});
        addQuad(&m, a, b, cc, d);
    }
    return m;
}

Mesh sphere() {
    Mesh m;
    for (quint32 i = 0; i <= Rings; ++i) {
        const float theta = Pi * static_cast<float>(i) / static_cast<float>(Rings);
        for (quint32 j = 0; j <= Segments; ++j) {
            const float phi = 2.0f * Pi * static_cast<float>(j) / static_cast<float>(Segments);
            const QVector3D n(std::sin(theta) * std::sin(phi), std::cos(theta), std::sin(theta) * std::cos(phi));
            addVertex(&m, n * Radius, n,
                      {static_cast<float>(j) / static_cast<float>(Segments),
                       1.0f - static_cast<float>(i) / static_cast<float>(Rings)});
        }
    }
    const quint32 row = Segments + 1;
    for (quint32 i = 0; i < Rings; ++i)
        for (quint32 j = 0; j < Segments; ++j)
            addQuad(&m, i * row + j, (i + 1) * row + j, (i + 1) * row + j + 1, i * row + j + 1);
    return m;
}

// A cylinder, or a cone when the top radius is zero, with its caps.
Mesh lathe(float topRadius) {
    Mesh m;
    const float height = 2.0f * Radius;
    const float slope = (Radius - topRadius) / height;
    for (quint32 j = 0; j <= Segments; ++j) {
        const float phi = 2.0f * Pi * static_cast<float>(j) / static_cast<float>(Segments);
        const float s = std::sin(phi);
        const float c = std::cos(phi);
        const QVector3D n = QVector3D(s, slope, c).normalized();
        const float u = static_cast<float>(j) / static_cast<float>(Segments);
        addVertex(&m, {s * topRadius, Radius, c * topRadius}, n, {u, 1});
        addVertex(&m, {s * Radius, -Radius, c * Radius}, n, {u, 0});
    }
    for (quint32 j = 0; j < Segments; ++j)
        addQuad(&m, 2 * j, 2 * j + 1, 2 * j + 3, 2 * j + 2);
    const auto cap = [&](float y, float radius, bool up) {
        const QVector3D n(0, up ? 1.0f : -1.0f, 0);
        const quint32 center = addVertex(&m, {0, y, 0}, n, {0.5f, 0.5f});
        const quint32 first = static_cast<quint32>(m.positions.size());
        for (quint32 j = 0; j <= Segments; ++j) {
            const float phi = 2.0f * Pi * static_cast<float>(j) / static_cast<float>(Segments);
            addVertex(&m, {std::sin(phi) * radius, y, std::cos(phi) * radius}, n,
                      {0.5f + 0.5f * std::sin(phi), 0.5f + 0.5f * std::cos(phi)});
        }
        for (quint32 j = 0; j < Segments; ++j) {
            if (up)
                m.indices.insert(m.indices.end(), {center, first + j, first + j + 1});
            else
                m.indices.insert(m.indices.end(), {center, first + j + 1, first + j});
        }
    };
    if (topRadius > 0)
        cap(Radius, topRadius, true);
    cap(-Radius, Radius, false);
    return m;
}

Mesh rectangle() {
    Mesh m;
    const QVector3D n(0, 0, 1);
    addVertex(&m, {-Radius, -Radius, 0}, n, {0, 0});
    addVertex(&m, {Radius, -Radius, 0}, n, {1, 0});
    addVertex(&m, {Radius, Radius, 0}, n, {1, 1});
    addVertex(&m, {-Radius, Radius, 0}, n, {0, 1});
    addQuad(&m, 0, 1, 2, 3);
    return m;
}

} // namespace

MeshPtr builtinMesh(const QString &name) {
    // Made once, the first time any is asked for; shared by every model that shows them.
    static const QHash<QString, MeshPtr> meshes = [] {
        QHash<QString, MeshPtr> all;
        const auto add = [&all](const char *key, Mesh mesh) {
            mesh.updateBounds();
            all.insert(QLatin1String(key), MeshPtr(new Mesh(std::move(mesh))));
        };
        add("#Cube", cube());
        add("#Sphere", sphere());
        add("#Cylinder", lathe(Radius));
        add("#Cone", lathe(0.0f));
        add("#Rectangle", rectangle());
        return all;
    }();
    return meshes.value(name);
}

} // namespace QtQuick3DPrivate
