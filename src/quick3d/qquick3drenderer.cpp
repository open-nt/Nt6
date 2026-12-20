// MIT License - see LICENSE
#include "qquick3drenderer_p.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace QtQuick3DPrivate {

namespace {

constexpr float Pi = 3.14159265358979f;

// The 256 values of an sRGB-encoded byte, decoded.
const std::array<float, 256> &srgbTable() {
    static const std::array<float, 256> table = [] {
        std::array<float, 256> t{};
        for (std::size_t i = 0; i < t.size(); ++i)
            t[i] = srgbToLinear(static_cast<float>(i) / 255.0f);
        return t;
    }();
    return table;
}

float clamp01(float v) { return std::min(1.0f, std::max(0.0f, v)); }

float smoothStep(float edge0, float edge1, float x) {
    if (edge1 <= edge0)
        return x >= edge1 ? 1.0f : 0.0f;
    const float t = clamp01((x - edge0) / (edge1 - edge0));
    return t * t * (3.0f - 2.0f * t);
}

QVector3D mix(const QVector3D &a, const QVector3D &b, float t) { return a + (b - a) * t; }

int wrapIndex(int i, int size, Texture::Wrap wrap) {
    switch (wrap) {
    case Texture::ClampToEdge:
        return std::min(size - 1, std::max(0, i));
    case Texture::MirroredRepeat: {
        const int period = 2 * size;
        int m = i % period;
        if (m < 0)
            m += period;
        return m < size ? m : period - 1 - m;
    }
    case Texture::Repeat:
        break;
    }
    int m = i % size;
    return m < 0 ? m + size : m;
}

// A 4x4 matrix as 16 floats, row major, for the inner loops.
struct Mat4 {
    float v[16];
    explicit Mat4(const QMatrix4x4 &m) {
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c)
                v[r * 4 + c] = m(r, c);
    }
    QVector4D map(const QVector3D &p) const {
        return QVector4D(
            v[0] * p.x() + v[1] * p.y() + v[2] * p.z() + v[3], v[4] * p.x() + v[5] * p.y() + v[6] * p.z() + v[7],
            v[8] * p.x() + v[9] * p.y() + v[10] * p.z() + v[11], v[12] * p.x() + v[13] * p.y() + v[14] * p.z() + v[15]);
    }
    QVector3D mapVector(const QVector3D &d) const {
        return QVector3D(v[0] * d.x() + v[1] * d.y() + v[2] * d.z(), v[4] * d.x() + v[5] * d.y() + v[6] * d.z(),
                         v[8] * d.x() + v[9] * d.y() + v[10] * d.z());
    }
};

// What the rasterizer interpolates across a triangle.
struct Vertex {
    QVector4D clip;
    QVector3D world;
    QVector3D normal;
    QVector2D uv;
    QVector4D color;
};

Vertex lerp(const Vertex &a, const Vertex &b, float t) {
    return {a.clip + (b.clip - a.clip) * t, a.world + (b.world - a.world) * t, a.normal + (b.normal - a.normal) * t,
            a.uv + (b.uv - a.uv) * t, a.color + (b.color - a.color) * t};
}

// The signed distance of a clip-space point to one of the six planes of the view volume, inside >= 0.
float planeDistance(const QVector4D &c, int plane) {
    switch (plane) {
    case 0:
        return c.w() + c.x();
    case 1:
        return c.w() - c.x();
    case 2:
        return c.w() + c.y();
    case 3:
        return c.w() - c.y();
    case 4:
        return c.w() + c.z();
    default:
        return c.w() - c.z();
    }
}

constexpr float MinW = 1e-5f;

// Clips a convex polygon against the view volume (Sutherland-Hodgman), in place.
void clipPolygon(std::vector<Vertex> *poly, std::vector<Vertex> *scratch) {
    for (int plane = -1; plane < 6 && !poly->empty(); ++plane) {
        scratch->clear();
        const std::size_t n = poly->size();
        for (std::size_t i = 0; i < n; ++i) {
            const Vertex &a = (*poly)[i];
            const Vertex &b = (*poly)[(i + 1) % n];
            const float da = plane < 0 ? a.clip.w() - MinW : planeDistance(a.clip, plane);
            const float db = plane < 0 ? b.clip.w() - MinW : planeDistance(b.clip, plane);
            if (da >= 0)
                scratch->push_back(a);
            if ((da >= 0) != (db >= 0))
                scratch->push_back(lerp(a, b, da / (da - db)));
        }
        poly->swap(*scratch);
    }
}

class Rasterizer {
public:
    Rasterizer(const Scene &scene, int width, int height)
        : m_scene(scene), m_width(width), m_height(height),
          m_color(static_cast<std::size_t>(width) * static_cast<std::size_t>(height)),
          m_depth(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), 1.0f) {
        const QColor c = scene.clearColor;
        const float a = static_cast<float>(c.alphaF());
        const QVector3D lin = linearColor(c);
        std::fill(m_color.begin(), m_color.end(), QVector4D(lin * a, a));
        m_viewDir = -QVector3D(scene.camera.view(2, 0), scene.camera.view(2, 1), scene.camera.view(2, 2)).normalized();
    }

    void draw(const DrawItem &item, bool blend);
    // The image of the given size: the color buffer averaged down to it (box filter) and tone mapped.
    QImage resolve(const QSize &size) const;

private:
    void drawTriangles(const DrawItem &item, const std::vector<Vertex> &verts, bool blend);
    void drawLines(const DrawItem &item, const std::vector<Vertex> &verts, bool blend, bool points);
    void rasterize(const DrawItem &item, const Vertex &a, const Vertex &b, const Vertex &c, bool backFace, bool blend);
    QVector4D shade(const DrawItem &item, const Vertex &v, bool backFace, bool *discard) const;
    void plot(int x, int y, float depth, const QVector4D &color, bool blend);
    QPointF toScreen(const QVector4D &clip, float *depth) const {
        const float iw = 1.0f / clip.w();
        if (depth)
            *depth = clip.z() * iw * 0.5f + 0.5f;
        return QPointF(static_cast<qreal>((clip.x() * iw * 0.5f + 0.5f) * static_cast<float>(m_width)),
                       static_cast<qreal>((0.5f - clip.y() * iw * 0.5f) * static_cast<float>(m_height)));
    }

    const Scene &m_scene;
    int m_width;
    int m_height;
    std::vector<QVector4D> m_color; // linear, premultiplied
    std::vector<float> m_depth;
    QVector3D m_viewDir;
    std::vector<Vertex> m_poly;
    std::vector<Vertex> m_scratch;
};

void Rasterizer::draw(const DrawItem &item, bool blend) {
    const Mesh &mesh = *item.mesh;
    const QMatrix4x4 mvp = m_scene.camera.projection * m_scene.camera.view * item.world;
    const Mat4 clip(mvp);
    const Mat4 world(item.world);
    const Mat4 normal(item.world.inverted().transposed());
    std::vector<Vertex> verts(mesh.positions.size());
    const bool hasNormals = mesh.normals.size() == mesh.positions.size();
    const bool hasUv = mesh.texCoords.size() == mesh.positions.size();
    const bool hasColor = mesh.colors.size() == mesh.positions.size();
    for (std::size_t i = 0; i < verts.size(); ++i) {
        const QVector3D &p = mesh.positions[i];
        Vertex &v = verts[i];
        v.clip = clip.map(p);
        const QVector4D w = world.map(p);
        v.world = QVector3D(w.x(), w.y(), w.z());
        v.normal = hasNormals ? normal.mapVector(mesh.normals[i]) : QVector3D(0, 0, 1);
        v.uv = hasUv ? mesh.texCoords[i] : QVector2D();
        v.color = hasColor ? mesh.colors[i] : QVector4D(1, 1, 1, 1);
    }
    if (mesh.primitive == Mesh::Triangles)
        drawTriangles(item, verts, blend);
    else
        drawLines(item, verts, blend, mesh.primitive == Mesh::Points);
}

void Rasterizer::drawTriangles(const DrawItem &item, const std::vector<Vertex> &verts, bool blend) {
    const Mesh &mesh = *item.mesh;
    const std::size_t count = mesh.elementCount() / 3 * 3;
    const auto vertexCount = static_cast<quint32>(verts.size());
    for (std::size_t e = 0; e < count; e += 3) {
        const quint32 i0 = mesh.vertexAt(e);
        const quint32 i1 = mesh.vertexAt(e + 1);
        const quint32 i2 = mesh.vertexAt(e + 2);
        if (i0 >= vertexCount || i1 >= vertexCount || i2 >= vertexCount)
            continue;
        m_poly.assign({verts[i0], verts[i1], verts[i2]});
        const bool inside = std::all_of(m_poly.begin(), m_poly.end(), [](const Vertex &v) {
            for (int plane = 0; plane < 6; ++plane)
                if (planeDistance(v.clip, plane) < 0)
                    return false;
            return v.clip.w() > MinW;
        });
        if (!inside)
            clipPolygon(&m_poly, &m_scratch);
        if (m_poly.size() < 3)
            continue;
        // The facing, from the signed area in normalized device coordinates (counter-clockwise is the front).
        const auto ndc = [](const Vertex &v) { return QVector2D(v.clip.x() / v.clip.w(), v.clip.y() / v.clip.w()); };
        const QVector2D p0 = ndc(m_poly[0]);
        float area = 0;
        for (std::size_t i = 1; i + 1 < m_poly.size(); ++i) {
            const QVector2D p1 = ndc(m_poly[i]);
            const QVector2D p2 = ndc(m_poly[i + 1]);
            area += (p1.x() - p0.x()) * (p2.y() - p0.y()) - (p2.x() - p0.x()) * (p1.y() - p0.y());
        }
        if (area == 0.0f)
            continue;
        const bool backFace = area < 0;
        if ((backFace && item.material.cull == Material::CullBack) ||
            (!backFace && item.material.cull == Material::CullFront))
            continue;
        for (std::size_t i = 1; i + 1 < m_poly.size(); ++i)
            rasterize(item, m_poly[0], m_poly[i], m_poly[i + 1], backFace, blend);
    }
}

void Rasterizer::rasterize(const DrawItem &item, const Vertex &a, const Vertex &b, const Vertex &c, bool backFace,
                           bool blend) {
    float za = 0;
    float zb = 0;
    float zc = 0;
    const QPointF pa = toScreen(a.clip, &za);
    const QPointF pb = toScreen(b.clip, &zb);
    const QPointF pc = toScreen(c.clip, &zc);
    const auto ax = static_cast<float>(pa.x());
    const auto ay = static_cast<float>(pa.y());
    const auto bx = static_cast<float>(pb.x());
    const auto by = static_cast<float>(pb.y());
    const auto cx = static_cast<float>(pc.x());
    const auto cy = static_cast<float>(pc.y());
    const float area = (bx - ax) * (cy - ay) - (cx - ax) * (by - ay);
    if (std::abs(area) < 1e-12f)
        return;
    const int minX = std::max(0, static_cast<int>(std::floor(std::min({ax, bx, cx}))));
    const int maxX = std::min(m_width - 1, static_cast<int>(std::ceil(std::max({ax, bx, cx}))));
    const int minY = std::max(0, static_cast<int>(std::floor(std::min({ay, by, cy}))));
    const int maxY = std::min(m_height - 1, static_cast<int>(std::ceil(std::max({ay, by, cy}))));
    if (minX > maxX || minY > maxY)
        return;
    const float iwa = 1.0f / a.clip.w();
    const float iwb = 1.0f / b.clip.w();
    const float iwc = 1.0f / c.clip.w();
    const float invArea = 1.0f / area;
    // A pixel on an edge belongs to the triangle on its top or left side only, so that neighbours share
    // edges without drawing them twice.
    const auto topLeft = [area](float x0, float y0, float x1, float y1) {
        const float dx = x1 - x0;
        const float dy = y1 - y0;
        return area > 0 ? (dy < 0 || (dy == 0 && dx > 0)) : (dy > 0 || (dy == 0 && dx < 0));
    };
    const bool tlA = topLeft(bx, by, cx, cy);
    const bool tlB = topLeft(cx, cy, ax, ay);
    const bool tlC = topLeft(ax, ay, bx, by);
    Vertex v;
    for (int y = minY; y <= maxY; ++y) {
        const float py = static_cast<float>(y) + 0.5f;
        for (int x = minX; x <= maxX; ++x) {
            const float px = static_cast<float>(x) + 0.5f;
            float wa = ((cx - bx) * (py - by) - (cy - by) * (px - bx)) * invArea;
            float wb = ((ax - cx) * (py - cy) - (ay - cy) * (px - cx)) * invArea;
            float wc = ((bx - ax) * (py - ay) - (by - ay) * (px - ax)) * invArea;
            if (wa < 0 || wb < 0 || wc < 0)
                continue;
            if ((wa == 0 && !tlA) || (wb == 0 && !tlB) || (wc == 0 && !tlC))
                continue;
            const float depth = wa * za + wb * zb + wc * zc;
            const std::size_t index =
                static_cast<std::size_t>(y) * static_cast<std::size_t>(m_width) + static_cast<std::size_t>(x);
            if (depth >= m_depth[index] || depth < 0.0f)
                continue;
            // Perspective-correct weights.
            const float pa2 = wa * iwa;
            const float pb2 = wb * iwb;
            const float pc2 = wc * iwc;
            const float sum = pa2 + pb2 + pc2;
            wa = pa2 / sum;
            wb = pb2 / sum;
            wc = pc2 / sum;
            v.world = a.world * wa + b.world * wb + c.world * wc;
            v.normal = a.normal * wa + b.normal * wb + c.normal * wc;
            v.uv = a.uv * wa + b.uv * wb + c.uv * wc;
            v.color = a.color * wa + b.color * wb + c.color * wc;
            bool discard = false;
            const QVector4D color = shade(item, v, backFace, &discard);
            if (discard)
                continue;
            plot(x, y, depth, color, blend);
        }
    }
}

void Rasterizer::plot(int x, int y, float depth, const QVector4D &color, bool blend) {
    if (x < 0 || y < 0 || x >= m_width || y >= m_height)
        return;
    const std::size_t index =
        static_cast<std::size_t>(y) * static_cast<std::size_t>(m_width) + static_cast<std::size_t>(x);
    if (depth >= m_depth[index] || depth < 0.0f)
        return;
    if (blend) {
        m_color[index] = color + m_color[index] * (1.0f - color.w());
    } else {
        m_color[index] = color;
        m_depth[index] = depth;
    }
}

QVector4D Rasterizer::shade(const DrawItem &item, const Vertex &v, bool backFace, bool *discard) const {
    const Material &m = item.material;
    QVector3D base = m.baseColor;
    float alpha = m.opacity * item.opacity;
    if (m.vertexColors) {
        base *= v.color.toVector3D();
        alpha *= v.color.w();
    }
    if (m.baseColorMap) {
        const QVector4D t = m.baseColorMap->sample(v.uv);
        if (t.w() > 0)
            base *= t.toVector3D() / t.w();
        alpha *= t.w();
    }
    if (m.alphaMode == Material::AlphaMask) {
        if (alpha < m.alphaCutoff) {
            *discard = true;
            return {};
        }
        alpha = 1.0f;
    } else if (m.alphaMode == Material::AlphaOpaque) {
        alpha = 1.0f;
    }
    QVector3D emissive = m.emissive;
    if (m.emissiveMap)
        emissive *= m.emissiveMap->sample(v.uv).toVector3D();
    if (!m.lit)
        return QVector4D((base + emissive) * alpha, alpha);

    QVector3D n = v.normal.normalized();
    if (backFace)
        n = -n;
    const QVector3D viewDir =
        m_scene.camera.orthographic ? -m_viewDir : (m_scene.camera.position - v.world).normalized();
    const float metal = clamp01(m.metalness);
    const float rough = std::max(0.05f, clamp01(m.roughness));
    const float a = rough * rough;
    const float a2 = a * a;
    const float k = (rough + 1.0f) * (rough + 1.0f) / 8.0f;
    const float f0s = 0.08f * clamp01(m.specularAmount);
    const QVector3D f0 = mix(QVector3D(f0s, f0s, f0s), base, metal);
    const QVector3D diffuse = base * (1.0f - metal);
    const float nDotV = std::max(QVector3D::dotProduct(n, viewDir), 1e-4f);
    QVector3D color;
    QVector3D ambient;
    for (const Light &light : m_scene.lights) {
        ambient += light.ambient;
        QVector3D l;
        float attenuation = 1.0f;
        if (light.type == Light::Directional) {
            l = -light.direction;
        } else {
            const QVector3D toLight = light.position - v.world;
            const float d = toLight.length();
            if (d <= 0)
                continue;
            l = toLight / d;
            attenuation =
                1.0f / std::max(1e-6f, light.constantFade + light.linearFade * d + light.quadraticFade * d * d);
            if (light.type == Light::Spot)
                attenuation *= smoothStep(light.cosOuter, light.cosInner, QVector3D::dotProduct(-l, light.direction));
        }
        const float nDotL = QVector3D::dotProduct(n, l);
        if (nDotL <= 0 || attenuation <= 0)
            continue;
        const QVector3D h = (l + viewDir).normalized();
        const float nDotH = std::max(QVector3D::dotProduct(n, h), 0.0f);
        const float vDotH = std::max(QVector3D::dotProduct(viewDir, h), 0.0f);
        const float dDenom = nDotH * nDotH * (a2 - 1.0f) + 1.0f;
        const float dTerm = a2 / (Pi * dDenom * dDenom);
        const float g = (nDotV / (nDotV * (1.0f - k) + k)) * (nDotL / (nDotL * (1.0f - k) + k));
        const float fw = std::pow(1.0f - vDotH, 5.0f);
        const QVector3D f = f0 + (QVector3D(1, 1, 1) - f0) * fw;
        const QVector3D specular = f * (dTerm * g / (4.0f * nDotV * nDotL) * Pi);
        const QVector3D kd = (QVector3D(1, 1, 1) - f) * diffuse;
        color += (kd + specular) * light.color * (nDotL * attenuation);
    }
    color += ambient * base + emissive;
    return QVector4D(color * alpha, alpha);
}

void Rasterizer::drawLines(const DrawItem &item, const std::vector<Vertex> &verts, bool blend, bool points) {
    const Mesh &mesh = *item.mesh;
    const Material &m = item.material;
    const float scale = m_scene.supersample;
    const int size = std::max(1, static_cast<int>(std::lround((points ? mesh.pointSize : mesh.lineWidth) * scale)));
    const auto vertexCount = static_cast<quint32>(verts.size());
    const auto colorOf = [&](const Vertex &v) {
        QVector3D base = m.baseColor + m.emissive;
        float alpha = m.opacity * item.opacity;
        if (m.vertexColors || !mesh.colors.empty()) {
            base *= v.color.toVector3D();
            alpha *= v.color.w();
        }
        return QVector4D(base * alpha, alpha);
    };
    const auto dot = [&](float x, float y, float depth, const QVector4D &color) {
        const int x0 = static_cast<int>(std::floor(x - static_cast<float>(size) / 2.0f + 0.5f));
        const int y0 = static_cast<int>(std::floor(y - static_cast<float>(size) / 2.0f + 0.5f));
        for (int dy = 0; dy < size; ++dy)
            for (int dx = 0; dx < size; ++dx)
                plot(x0 + dx, y0 + dy, depth, color, blend);
    };
    if (points) {
        for (std::size_t e = 0; e < mesh.elementCount(); ++e) {
            const quint32 i = mesh.vertexAt(e);
            if (i >= vertexCount)
                continue;
            const Vertex &v = verts[i];
            bool inside = v.clip.w() > MinW;
            for (int plane = 0; plane < 6 && inside; ++plane)
                inside = planeDistance(v.clip, plane) >= 0;
            if (!inside)
                continue;
            float depth = 0;
            const QPointF p = toScreen(v.clip, &depth);
            dot(static_cast<float>(p.x()), static_cast<float>(p.y()), depth, colorOf(v));
        }
        return;
    }
    const std::size_t count = mesh.elementCount() / 2 * 2;
    for (std::size_t e = 0; e < count; e += 2) {
        const quint32 i0 = mesh.vertexAt(e);
        const quint32 i1 = mesh.vertexAt(e + 1);
        if (i0 >= vertexCount || i1 >= vertexCount)
            continue;
        // Clip the segment (Liang-Barsky in clip space).
        float t0 = 0;
        float t1 = 1;
        const Vertex &a = verts[i0];
        const Vertex &b = verts[i1];
        bool visible = true;
        for (int plane = -1; plane < 6 && visible; ++plane) {
            const float da = plane < 0 ? a.clip.w() - MinW : planeDistance(a.clip, plane);
            const float db = plane < 0 ? b.clip.w() - MinW : planeDistance(b.clip, plane);
            if (da < 0 && db < 0) {
                visible = false;
            } else if (da < 0) {
                t0 = std::max(t0, da / (da - db));
            } else if (db < 0) {
                t1 = std::min(t1, da / (da - db));
            }
            if (t0 > t1)
                visible = false;
        }
        if (!visible)
            continue;
        const Vertex va = lerp(a, b, t0);
        const Vertex vb = lerp(a, b, t1);
        float za = 0;
        float zb = 0;
        const QPointF pa = toScreen(va.clip, &za);
        const QPointF pb = toScreen(vb.clip, &zb);
        const QVector4D ca = colorOf(va);
        const QVector4D cb = colorOf(vb);
        const auto dx = static_cast<float>(pb.x() - pa.x());
        const auto dy = static_cast<float>(pb.y() - pa.y());
        const int steps = std::max(1, static_cast<int>(std::ceil(std::max(std::abs(dx), std::abs(dy)))));
        for (int s = 0; s <= steps; ++s) {
            const float t = static_cast<float>(s) / static_cast<float>(steps);
            dot(static_cast<float>(pa.x()) + dx * t, static_cast<float>(pa.y()) + dy * t, za + (zb - za) * t,
                ca + (cb - ca) * t);
        }
    }
}

float tonemap(float v, Scene::Tonemap mode) {
    if (mode == Scene::TonemapAces) {
        v = v * 0.6f;
        v = (v * (2.51f * v + 0.03f)) / (v * (2.43f * v + 0.59f) + 0.14f);
    }
    return clamp01(v);
}

QImage Rasterizer::resolve(const QSize &size) const {
    const int outW = size.width();
    const int outH = size.height();
    const float sx = static_cast<float>(m_width) / static_cast<float>(outW);
    const float sy = static_cast<float>(m_height) / static_cast<float>(outH);
    // The weight of each source row or column in each target one: the part of it that the target covers.
    const auto spans = [](int out, float scale, int limit) {
        std::vector<std::vector<std::pair<int, float>>> result(static_cast<std::size_t>(out));
        for (int i = 0; i < out; ++i) {
            const float begin = static_cast<float>(i) * scale;
            const float end = begin + scale;
            for (int s = static_cast<int>(std::floor(begin)); s < static_cast<int>(std::ceil(end)) && s < limit; ++s) {
                const float w = std::min(end, static_cast<float>(s + 1)) - std::max(begin, static_cast<float>(s));
                if (w > 0)
                    result[static_cast<std::size_t>(i)].emplace_back(s, w);
            }
        }
        return result;
    };
    const auto columns = spans(outW, sx, m_width);
    const auto rows = spans(outH, sy, m_height);
    QImage image(outW, outH, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < outH; ++y) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < outW; ++x) {
            QVector4D c;
            float total = 0;
            for (const auto &[sy0, wy] : rows[static_cast<std::size_t>(y)]) {
                for (const auto &[sx0, wx] : columns[static_cast<std::size_t>(x)]) {
                    c += m_color[static_cast<std::size_t>(sy0) * static_cast<std::size_t>(m_width) +
                                 static_cast<std::size_t>(sx0)] *
                         (wx * wy);
                    total += wx * wy;
                }
            }
            if (total > 0)
                c /= total;
            const float a = clamp01(c.w());
            if (a <= 0) {
                line[x] = 0;
                continue;
            }
            const auto channel = [&](float premultiplied) {
                const float straight = linearToSrgb(tonemap(premultiplied / a, m_scene.tonemap));
                return static_cast<int>(std::lround(straight * a * 255.0f));
            };
            line[x] = qRgba(channel(c.x()), channel(c.y()), channel(c.z()), static_cast<int>(std::lround(a * 255.0f)));
        }
    }
    return image;
}

bool isBlended(const DrawItem &item) {
    const Material &m = item.material;
    switch (m.alphaMode) {
    case Material::AlphaBlend:
        return true;
    case Material::AlphaMask:
    case Material::AlphaOpaque:
        return false;
    case Material::AlphaDefault:
        break;
    }
    return m.opacity * item.opacity < 1.0f || (m.baseColorMap && m.baseColorMap->image.hasAlphaChannel());
}

QVector3D boundsCenter(const DrawItem &item) {
    return item.world.map((item.mesh->boundsMin + item.mesh->boundsMax) / 2.0f);
}

} // namespace

float srgbToLinear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }

float linearToSrgb(float c) { return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f; }

QVector3D linearColor(const QColor &color) {
    return QVector3D(srgbToLinear(static_cast<float>(color.redF())), srgbToLinear(static_cast<float>(color.greenF())),
                     srgbToLinear(static_cast<float>(color.blueF())));
}

void Mesh::updateBounds() {
    if (positions.empty()) {
        boundsMin = boundsMax = QVector3D();
        return;
    }
    boundsMin = boundsMax = positions.front();
    for (const QVector3D &p : positions) {
        boundsMin =
            QVector3D(std::min(boundsMin.x(), p.x()), std::min(boundsMin.y(), p.y()), std::min(boundsMin.z(), p.z()));
        boundsMax =
            QVector3D(std::max(boundsMax.x(), p.x()), std::max(boundsMax.y(), p.y()), std::max(boundsMax.z(), p.z()));
    }
}

void Mesh::generateNormals() {
    normals.assign(positions.size(), QVector3D());
    if (primitive != Triangles)
        return;
    const std::size_t count = elementCount() / 3 * 3;
    const auto n = static_cast<quint32>(positions.size());
    for (std::size_t e = 0; e < count; e += 3) {
        const quint32 i0 = vertexAt(e);
        const quint32 i1 = vertexAt(e + 1);
        const quint32 i2 = vertexAt(e + 2);
        if (i0 >= n || i1 >= n || i2 >= n)
            continue;
        const QVector3D face = QVector3D::crossProduct(positions[i1] - positions[i0], positions[i2] - positions[i0]);
        normals[i0] += face;
        normals[i1] += face;
        normals[i2] += face;
    }
    for (QVector3D &normal : normals)
        normal.normalize();
}

QVector4D Texture::sample(const QVector2D &uvIn) const {
    if (image.isNull())
        return QVector4D(1, 1, 1, 1);
    const float u = transform[0] * uvIn.x() + transform[1] * uvIn.y() + transform[2];
    const float v = transform[3] * uvIn.x() + transform[4] * uvIn.y() + transform[5];
    const int w = image.width();
    const int h = image.height();
    const auto texel = [&](int x, int y) {
        x = wrapIndex(x, w, wrapU);
        y = wrapIndex(y, h, wrapV);
        const uchar *p = image.constScanLine(y) + 4 * x;
        const float a = static_cast<float>(p[3]) / 255.0f;
        if (srgb) {
            const auto &t = srgbTable();
            return QVector4D(t[p[0]] * a, t[p[1]] * a, t[p[2]] * a, a);
        }
        return QVector4D(static_cast<float>(p[0]) / 255.0f * a, static_cast<float>(p[1]) / 255.0f * a,
                         static_cast<float>(p[2]) / 255.0f * a, a);
    };
    const float fx = u * static_cast<float>(w) - 0.5f;
    const float fy = v * static_cast<float>(h) - 0.5f;
    if (!smooth)
        return texel(static_cast<int>(std::floor(fx + 0.5f)), static_cast<int>(std::floor(fy + 0.5f)));
    const float x0f = std::floor(fx);
    const float y0f = std::floor(fy);
    const float tx = fx - x0f;
    const float ty = fy - y0f;
    const int x0 = static_cast<int>(x0f);
    const int y0 = static_cast<int>(y0f);
    const QVector4D top = texel(x0, y0) * (1 - tx) + texel(x0 + 1, y0) * tx;
    const QVector4D bottom = texel(x0, y0 + 1) * (1 - tx) + texel(x0 + 1, y0 + 1) * tx;
    return top * (1 - ty) + bottom * ty;
}

QImage render(const Scene &scene, const QSize &size) {
    if (size.isEmpty())
        return QImage();
    const float ss = std::min(4.0f, std::max(1.0f, scene.supersample));
    const int width = std::max(1, static_cast<int>(std::lround(static_cast<float>(size.width()) * ss)));
    const int height = std::max(1, static_cast<int>(std::lround(static_cast<float>(size.height()) * ss)));
    Rasterizer raster(scene, width, height);
    std::vector<const DrawItem *> blended;
    for (const DrawItem &item : scene.items) {
        if (!item.mesh || item.mesh->positions.empty() || item.opacity <= 0.0f)
            continue;
        if (isBlended(item))
            blended.push_back(&item);
        else
            raster.draw(item, false);
    }
    // Transparent items last, the farthest first.
    const QVector3D eye = scene.camera.position;
    std::stable_sort(blended.begin(), blended.end(), [&](const DrawItem *a, const DrawItem *b) {
        return (boundsCenter(*a) - eye).lengthSquared() > (boundsCenter(*b) - eye).lengthSquared();
    });
    for (const DrawItem *item : blended)
        raster.draw(*item, true);
    return raster.resolve(size);
}

bool viewRay(const Camera &camera, const QSize &size, const QPointF &point, QVector3D *origin, QVector3D *direction) {
    if (size.isEmpty())
        return false;
    bool invertible = false;
    const QMatrix4x4 inverse = (camera.projection * camera.view).inverted(&invertible);
    if (!invertible)
        return false;
    const auto x = static_cast<float>(2.0 * point.x() / size.width() - 1.0);
    const auto y = static_cast<float>(1.0 - 2.0 * point.y() / size.height());
    const QVector4D nearPoint = inverse.map(QVector4D(x, y, -1, 1));
    const QVector4D farPoint = inverse.map(QVector4D(x, y, 1, 1));
    if (nearPoint.w() == 0 || farPoint.w() == 0)
        return false;
    const QVector3D n = nearPoint.toVector3D() / nearPoint.w();
    const QVector3D f = farPoint.toVector3D() / farPoint.w();
    *origin = n;
    *direction = (f - n).normalized();
    return !direction->isNull();
}

std::vector<Hit> pick(const Scene &scene, const QVector3D &origin, const QVector3D &direction, bool all) {
    std::vector<Hit> hits;
    for (std::size_t index = 0; index < scene.items.size(); ++index) {
        const DrawItem &item = scene.items[index];
        if (!item.pickable || !item.mesh || item.mesh->primitive != Mesh::Triangles)
            continue;
        const Mesh &mesh = *item.mesh;
        bool invertible = false;
        const QMatrix4x4 inverse = item.world.inverted(&invertible);
        if (!invertible)
            continue;
        const QVector3D o = inverse.map(origin);
        const QVector3D d = inverse.mapVector(direction);
        // The bounds first (slab test).
        float tmin = -std::numeric_limits<float>::infinity();
        float tmax = std::numeric_limits<float>::infinity();
        bool crosses = true;
        for (int axis = 0; axis < 3 && crosses; ++axis) {
            const float lo = mesh.boundsMin[axis];
            const float hi = mesh.boundsMax[axis];
            if (std::abs(d[axis]) < 1e-12f) {
                crosses = o[axis] >= lo - 1e-4f && o[axis] <= hi + 1e-4f;
                continue;
            }
            float t1 = (lo - o[axis]) / d[axis];
            float t2 = (hi - o[axis]) / d[axis];
            if (t1 > t2)
                std::swap(t1, t2);
            tmin = std::max(tmin, t1);
            tmax = std::min(tmax, t2);
            crosses = tmax >= std::max(tmin, 0.0f) - 1e-4f;
        }
        if (!crosses)
            continue;
        float best = std::numeric_limits<float>::infinity();
        Hit hit;
        const std::size_t count = mesh.elementCount() / 3 * 3;
        const auto n = static_cast<quint32>(mesh.positions.size());
        for (std::size_t e = 0; e < count; e += 3) {
            const quint32 i0 = mesh.vertexAt(e);
            const quint32 i1 = mesh.vertexAt(e + 1);
            const quint32 i2 = mesh.vertexAt(e + 2);
            if (i0 >= n || i1 >= n || i2 >= n)
                continue;
            const QVector3D &p0 = mesh.positions[i0];
            const QVector3D e1 = mesh.positions[i1] - p0;
            const QVector3D e2 = mesh.positions[i2] - p0;
            const QVector3D pv = QVector3D::crossProduct(d, e2);
            const float det = QVector3D::dotProduct(e1, pv);
            if (std::abs(det) < 1e-12f)
                continue;
            const float inv = 1.0f / det;
            const QVector3D tv = o - p0;
            const float u = QVector3D::dotProduct(tv, pv) * inv;
            if (u < 0 || u > 1)
                continue;
            const QVector3D qv = QVector3D::crossProduct(tv, e1);
            const float v = QVector3D::dotProduct(d, qv) * inv;
            if (v < 0 || u + v > 1)
                continue;
            const float t = QVector3D::dotProduct(e2, qv) * inv;
            if (t < 0 || t >= best)
                continue;
            best = t;
            hit.item = static_cast<int>(index);
            hit.position = o + d * t;
            const float w = 1 - u - v;
            if (mesh.normals.size() == mesh.positions.size())
                hit.normal = (mesh.normals[i0] * w + mesh.normals[i1] * u + mesh.normals[i2] * v).normalized();
            else
                hit.normal = QVector3D::crossProduct(e1, e2).normalized();
            if (mesh.texCoords.size() == mesh.positions.size())
                hit.uv = mesh.texCoords[i0] * w + mesh.texCoords[i1] * u + mesh.texCoords[i2] * v;
        }
        if (hit.item < 0)
            continue;
        hit.scenePosition = item.world.map(hit.position);
        hit.sceneNormal = item.world.inverted().transposed().mapVector(hit.normal).normalized();
        hit.distance = (hit.scenePosition - origin).length();
        hits.push_back(hit);
    }
    std::sort(hits.begin(), hits.end(), [](const Hit &a, const Hit &b) { return a.distance < b.distance; });
    if (!all && hits.size() > 1)
        hits.resize(1);
    return hits;
}

} // namespace QtQuick3DPrivate
